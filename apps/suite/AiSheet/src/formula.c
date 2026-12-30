#include "aisheet.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Comprehensive Formula Engine supporting:
 *   - Microsoft Excel (=FUNC, A1:C10, $A$1, Sheet2!A1, %, &, IFERROR/XLOOKUP/D*)
 *   - Lotus 1-2-3 (@FUNC, +A1+B1, A1..C10, #AND#/#OR#/#NOT#, @TERM/@CTERM/@STRING/@S/@D*)
 *   - SuperCalc (AVG/STD/VAR/LOOKUP/CHOOSE/IRR/NPV/ISNUM/ISTEXT/ERROR/NA/etc.)
 *   - Named Ranges (single cell or rectangular range)
 */

const char *as_err_string(AsErrCode err)
{
    switch (err) {
        case AS_ERR_DIV0:   return "#DIV/0!";
        case AS_ERR_REF:    return "#REF!";
        case AS_ERR_NAME:   return "#NAME?";
        case AS_ERR_VALUE:  return "#VALUE!";
        case AS_ERR_CIRC:   return "#CIRC!";
        case AS_ERR_SYNTAX: return "#ERR!";
        case AS_ERR_NUM:    return "#NUM!";
        case AS_ERR_NA:     return "#N/A";
        default:            return "";
    }
}

typedef struct FVal {
    int       is_str;
    int       is_blank;
    AsErrCode err;
    double    num;
    char      str[512];
} FVal;

typedef struct FParser {
    AsWorkbook *wb;
    int         sheet_idx;
    uint32_t    cur_col;
    uint32_t    cur_row;
    const char *p;
} FParser;

static FVal fv_num(double v)
{
    FVal r;
    memset(&r, 0, sizeof(r));
    if (!isfinite(v)) { r.err = AS_ERR_NUM; return r; }
    r.num = v;
    return r;
}

static FVal fv_str(const char *s)
{
    FVal r;
    memset(&r, 0, sizeof(r));
    r.is_str = 1;
    as_strlcpy(r.str, s ? s : "", sizeof(r.str));
    return r;
}

static FVal fv_err(AsErrCode e)
{
    FVal r;
    memset(&r, 0, sizeof(r));
    r.err = e;
    return r;
}

static void skip_ws(FParser *fp)
{
    while (*fp->p == ' ' || *fp->p == '\t' || *fp->p == '\r' || *fp->p == '\n') fp->p++;
}

static void eval_cell(AsWorkbook *wb, int sheet_idx, AsCell *c);
static FVal parse_expr(FParser *fp);

static FVal read_cell_val(AsWorkbook *wb, int sidx, uint32_t col, uint32_t row)
{
    if (sidx < 0 || sidx >= wb->sheet_count || col >= AS_MAX_COLS || row >= AS_MAX_ROWS)
        return fv_err(AS_ERR_REF);
    AsCell *c = as_sheet_get(wb->sheets[sidx], col, row);
    if (!c || c->type == AS_CELL_EMPTY) {
        FVal r = fv_num(0.0);
        r.is_blank = 1;
        return r;
    }
    if (c->type == AS_CELL_FORMULA) {
        if (c->eval_state == 1) return fv_err(AS_ERR_CIRC);
        if (c->eval_state == 0) eval_cell(wb, sidx, c);
    }
    if (c->err != AS_ERR_NONE) return fv_err(c->err);
    if (c->type == AS_CELL_TEXT) {
        const char *s = (c->raw && c->raw[0] == '\'') ? c->raw + 1 : (c->raw ? c->raw : "");
        return fv_str(s);
    }
    if (c->type == AS_CELL_FORMULA && c->is_str_res) {
        return fv_str(c->cached_str ? c->cached_str : "");
    }
    return fv_num(c->num_val);
}

/* ==================== Gregorian <-> Excel/1-2-3 Serial Date Helpers ==================== */

static int is_leap_year(int y) { return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0); }

static int days_in_month(int y, int m)
{
    static const int md[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (m < 1) m = 1;
    if (m > 12) m = 12;
    return (m == 2 && is_leap_year(y)) ? 29 : md[m - 1];
}

static long ymd_to_serial(int y, int m, int d)
{
    /* Normalize month overflow/underflow (for EDATE / DATE(2026,15,1)) */
    while (m > 12) { m -= 12; y++; }
    while (m < 1)  { m += 12; y--; }
    long days = 0;
    if (y >= 1900) {
        for (int yy = 1900; yy < y; yy++) days += is_leap_year(yy) ? 366 : 365;
    } else {
        for (int yy = y; yy < 1900; yy++) days -= is_leap_year(yy) ? 366 : 365;
    }
    for (int mm = 1; mm < m; mm++) days += days_in_month(y, mm);
    days += d;
    if (days >= 60) days++; /* Excel 1900 leap-year compatibility offset */
    return days;
}

static void serial_to_ymd(long serial, int *yo, int *mo, int *do_)
{
    long days = serial;
    if (days > 60) days--;
    if (days < 1) days = 1;
    int y = 1900;
    for (;;) {
        int dy = is_leap_year(y) ? 366 : 365;
        if (days <= dy) break;
        days -= dy;
        y++;
    }
    int m = 1;
    for (; m <= 12; m++) {
        int dm = days_in_month(y, m);
        if (days <= dm) break;
        days -= dm;
    }
    if (yo) *yo = y;
    if (mo) *mo = m;
    if (do_) *do_ = (int)days;
}

/* ==================== Range & Named-Range Parsing ==================== */

static int parse_sheet_prefix(FParser *fp, int *sheet_out)
{
    const char *save = fp->p;
    char sname[64];
    int n = 0;
    if (*fp->p == '\'') {
        fp->p++;
        while (*fp->p && *fp->p != '\'' && n < 63) sname[n++] = *fp->p++;
        if (*fp->p != '\'') { fp->p = save; return 0; }
        fp->p++;
    } else {
        while ((isalnum((unsigned char)*fp->p) || *fp->p == '_') && n < 63) sname[n++] = *fp->p++;
    }
    sname[n] = '\0';
    if (n > 0 && *fp->p == '!') {
        fp->p++;
        *sheet_out = as_wb_find_sheet(fp->wb, sname);
        return 1;
    }
    fp->p = save;
    return 0;
}

typedef struct RangeSpec {
    int      sheet_idx;
    uint32_t c0, r0, c1, r1;
    int      is_range;
} RangeSpec;

static int try_parse_range(FParser *fp, RangeSpec *rs)
{
    const char *save = fp->p;
    skip_ws(fp);
    int sidx = fp->sheet_idx;
    if (parse_sheet_prefix(fp, &sidx)) {
        if (sidx < 0) { fp->p = save; return 0; }
    }
    uint32_t c0, r0, c1, r1;
    const char *ep = NULL;
    if (as_parse_cell_ref(fp->p, &c0, &r0, &ep) && *ep != '(') {
        fp->p = ep;
        rs->sheet_idx = sidx;
        rs->c0 = rs->c1 = c0;
        rs->r0 = rs->r1 = r0;
        rs->is_range = 0;

        if (*fp->p == ':' || (*fp->p == '.' && fp->p[1] == '.')) {
            fp->p += (*fp->p == ':') ? 1 : 2;
            if (as_parse_cell_ref(fp->p, &c1, &r1, &ep)) {
                fp->p = ep;
                if (c1 < c0) { uint32_t t = c0; c0 = c1; c1 = t; }
                if (r1 < r0) { uint32_t t = r0; r0 = r1; r1 = t; }
                rs->c0 = c0; rs->r0 = r0; rs->c1 = c1; rs->r1 = r1;
                rs->is_range = 1;
            }
        }
        return 1;
    }
    /* Check Named Range */
    fp->p = save;
    skip_ws(fp);
    if (isalpha((unsigned char)*fp->p) || *fp->p == '_') {
        char ident[64];
        int n = 0;
        const char *q = fp->p;
        while ((isalnum((unsigned char)*q) || *q == '_' || *q == '.') && n < 63) ident[n++] = *q++;
        ident[n] = '\0';
        if (*q != '(') {
            const AsNamedRange *nr = as_wb_find_name(fp->wb, ident);
            if (nr) {
                fp->p = q;
                rs->sheet_idx = nr->sheet_idx;
                rs->c0 = nr->c0; rs->r0 = nr->r0;
                rs->c1 = nr->c1; rs->r1 = nr->r1;
                rs->is_range = (nr->c1 > nr->c0 || nr->r1 > nr->r0);
                return 1;
            }
        }
    }
    fp->p = save;
    return 0;
}

static int dbl_cmp(const void *a, const void *b)
{
    double da = *(const double *)a, db = *(const double *)b;
    return (da < db) ? -1 : (da > db ? 1 : 0);
}

static int match_criteria(const FVal *v, const char *crit)
{
    if (!crit || !*crit) return 1;
    if (crit[0] == '>' && crit[1] == '=') return !v->is_str && !v->is_blank && v->num >= strtod(crit + 2, NULL);
    if (crit[0] == '<' && crit[1] == '=') return !v->is_str && !v->is_blank && v->num <= strtod(crit + 2, NULL);
    if ((crit[0] == '<' && crit[1] == '>') || (crit[0] == '!' && crit[1] == '=')) {
        char *ep = NULL;
        double tv = strtod(crit + 2, &ep);
        if (ep && ep != crit + 2 && *ep == '\0' && !v->is_str) return fabs(v->num - tv) > 1e-9;
        return as_strcasecmp(v->str, crit + 2) != 0;
    }
    if (crit[0] == '>') return !v->is_str && !v->is_blank && v->num > strtod(crit + 1, NULL);
    if (crit[0] == '<') return !v->is_str && !v->is_blank && v->num < strtod(crit + 1, NULL);
    if (crit[0] == '=') crit++;
    char *ep = NULL;
    double tv = strtod(crit, &ep);
    if (ep && ep != crit && *ep == '\0') {
        return !v->is_str && !v->is_blank && fabs(v->num - tv) < 1e-9;
    }
    return v->is_str && as_strcasecmp(v->str, crit) == 0;
}

/* ==================== Database Functions (DSUM, DAVG, DCOUNT, DMIN, DMAX, DSTDEV, DVAR, DGET) ==================== */

static FVal eval_dfunc(FParser *fp, const char *name)
{
    RangeSpec db_rs, crit_rs;
    if (!try_parse_range(fp, &db_rs)) return fv_err(AS_ERR_VALUE);
    skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
    FVal field = parse_expr(fp);
    skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
    if (!try_parse_range(fp, &crit_rs)) return fv_err(AS_ERR_VALUE);
    skip_ws(fp); if (*fp->p == ')') fp->p++;

    if (db_rs.r1 <= db_rs.r0 || crit_rs.r1 <= crit_rs.r0) return fv_err(AS_ERR_VALUE);

    /* Resolve target column index in database */
    int target_col = -1;
    if (field.is_str) {
        for (uint32_t c = db_rs.c0; c <= db_rs.c1; c++) {
            FVal hdr = read_cell_val(fp->wb, db_rs.sheet_idx, c, db_rs.r0);
            if (hdr.is_str && as_strcasecmp(hdr.str, field.str) == 0) {
                target_col = (int)c;
                break;
            }
        }
    } else {
        int off = (int)field.num;
        /* Excel uses 1-based field index; Lotus 1-2-3 uses 0-based if 0 is passed */
        if (off == 0) target_col = (int)db_rs.c0;
        else if (off >= 1 && db_rs.c0 + (uint32_t)(off - 1) <= db_rs.c1)
            target_col = (int)(db_rs.c0 + (uint32_t)(off - 1));
    }
    if (target_col < 0) return fv_err(AS_ERR_VALUE);

    /* Map criteria columns to database columns */
    int crit_cols[32];
    int ncrit_cols = (int)(crit_rs.c1 - crit_rs.c0 + 1U);
    if (ncrit_cols > 32) ncrit_cols = 32;
    for (int j = 0; j < ncrit_cols; j++) {
        crit_cols[j] = -1;
        FVal ch = read_cell_val(fp->wb, crit_rs.sheet_idx, crit_rs.c0 + (uint32_t)j, crit_rs.r0);
        if (ch.is_str) {
            for (uint32_t c = db_rs.c0; c <= db_rs.c1; c++) {
                FVal dh = read_cell_val(fp->wb, db_rs.sheet_idx, c, db_rs.r0);
                if (dh.is_str && as_strcasecmp(dh.str, ch.str) == 0) {
                    crit_cols[j] = (int)c;
                    break;
                }
            }
        }
    }

    double sum = 0.0, mn = 1e300, mx = -1e300;
    double *vals = NULL; int vcap = 0;
    int cnt = 0, cnta = 0;
    FVal last_val = fv_err(AS_ERR_VALUE);

    for (uint32_t r = db_rs.r0 + 1; r <= db_rs.r1; r++) {
        /* Row matches if ANY criteria row matches ALL non-empty criteria cells (OR across rows, AND across cols) */
        int row_match = 0;
        for (uint32_t cr = crit_rs.r0 + 1; cr <= crit_rs.r1 && !row_match; cr++) {
            int all_ok = 1;
            for (int j = 0; j < ncrit_cols; j++) {
                if (crit_cols[j] < 0) continue;
                FVal cv = read_cell_val(fp->wb, crit_rs.sheet_idx, crit_rs.c0 + (uint32_t)j, cr);
                if (cv.is_blank) continue;
                char cs[128];
                if (cv.is_str) as_strlcpy(cs, cv.str, sizeof(cs));
                else snprintf(cs, sizeof(cs), "%.10g", cv.num);
                FVal dv = read_cell_val(fp->wb, db_rs.sheet_idx, (uint32_t)crit_cols[j], r);
                if (!match_criteria(&dv, cs)) { all_ok = 0; break; }
            }
            if (all_ok) row_match = 1;
        }
        if (!row_match) continue;

        FVal tv = read_cell_val(fp->wb, db_rs.sheet_idx, (uint32_t)target_col, r);
        if (!tv.is_blank) {
            cnta++;
            last_val = tv;
            if (!tv.is_str) {
                sum += tv.num;
                if (tv.num < mn) mn = tv.num;
                if (tv.num > mx) mx = tv.num;
                if (cnt >= vcap) {
                    vcap = vcap ? vcap * 2 : 32;
                    double *nv = (double *)realloc(vals, (size_t)vcap * sizeof(double));
                    if (nv) vals = nv;
                }
                if (vals && cnt < vcap) vals[cnt] = tv.num;
                cnt++;
            }
        }
    }

    FVal res = fv_num(0.0);
    if (as_strcasecmp(name, "DSUM") == 0) res = fv_num(sum);
    else if (as_strcasecmp(name, "DAVERAGE") == 0 || as_strcasecmp(name, "DAVG") == 0)
        res = (cnt > 0) ? fv_num(sum / cnt) : fv_err(AS_ERR_DIV0);
    else if (as_strcasecmp(name, "DCOUNT") == 0) res = fv_num((double)cnt);
    else if (as_strcasecmp(name, "DCOUNTA") == 0) res = fv_num((double)cnta);
    else if (as_strcasecmp(name, "DMIN") == 0) res = fv_num(cnt > 0 ? mn : 0.0);
    else if (as_strcasecmp(name, "DMAX") == 0) res = fv_num(cnt > 0 ? mx : 0.0);
    else if (as_strcasecmp(name, "DGET") == 0) res = (cnta == 1) ? last_val : fv_err(cnta == 0 ? AS_ERR_VALUE : AS_ERR_NUM);
    else if (as_strcasecmp(name, "DVAR") == 0 || as_strcasecmp(name, "DSTDEV") == 0 || as_strcasecmp(name, "DSTD") == 0) {
        if (cnt < 2 || !vals) res = fv_err(AS_ERR_DIV0);
        else {
            double mean = sum / cnt, sq = 0.0;
            for (int i = 0; i < cnt; i++) { double d = vals[i] - mean; sq += d * d; }
            double var = sq / (cnt - 1);
            res = (as_strcasecmp(name, "DVAR") == 0) ? fv_num(var) : fv_num(sqrt(var));
        }
    }
    free(vals);
    return res;
}

/* ==================== Helper to collect numeric values from a range ==================== */

static int collect_range_nums(AsWorkbook *wb, const RangeSpec *rs, double **out_arr, int *out_n, int *out_blanks, int *out_nonempty)
{
    double *arr = NULL;
    int n = 0, cap = 0, blanks = 0, nonempty = 0;
    for (uint32_t r = rs->r0; r <= rs->r1; r++) {
        for (uint32_t c = rs->c0; c <= rs->c1; c++) {
            FVal v = read_cell_val(wb, rs->sheet_idx, c, r);
            if (v.err != AS_ERR_NONE) { free(arr); return 0; }
            if (v.is_blank) { blanks++; continue; }
            nonempty++;
            if (!v.is_str) {
                if (n >= cap) {
                    cap = cap ? cap * 2 : 32;
                    double *na = (double *)realloc(arr, (size_t)cap * sizeof(double));
                    if (!na) { free(arr); return 0; }
                    arr = na;
                }
                arr[n++] = v.num;
            }
        }
    }
    if (out_arr) *out_arr = arr; else free(arr);
    if (out_n) *out_n = n;
    if (out_blanks) *out_blanks = blanks;
    if (out_nonempty) *out_nonempty = nonempty;
    return 1;
}

/* ==================== Built-in Function Dispatcher (120+ Functions) ==================== */

static FVal eval_function(FParser *fp, const char *name)
{
    /* 1. Database Functions (Lotus 1-2-3 @D* / Excel D*) */
    if (as_strcasecmp(name, "DSUM") == 0 || as_strcasecmp(name, "DAVERAGE") == 0 ||
        as_strcasecmp(name, "DAVG") == 0 || as_strcasecmp(name, "DCOUNT") == 0 ||
        as_strcasecmp(name, "DCOUNTA") == 0 || as_strcasecmp(name, "DMIN") == 0 ||
        as_strcasecmp(name, "DMAX") == 0 || as_strcasecmp(name, "DSTDEV") == 0 ||
        as_strcasecmp(name, "DSTD") == 0 || as_strcasecmp(name, "DVAR") == 0 ||
        as_strcasecmp(name, "DGET") == 0) {
        return eval_dfunc(fp, name);
    }

    /* 2. Multi-range / Aggregate Statistical Functions */
    if (as_strcasecmp(name, "SUM") == 0 || as_strcasecmp(name, "AVERAGE") == 0 ||
        as_strcasecmp(name, "AVG") == 0 || as_strcasecmp(name, "MIN") == 0 ||
        as_strcasecmp(name, "MAX") == 0 || as_strcasecmp(name, "COUNT") == 0 ||
        as_strcasecmp(name, "COUNTA") == 0 || as_strcasecmp(name, "COUNTBLANK") == 0 ||
        as_strcasecmp(name, "PRODUCT") == 0 || as_strcasecmp(name, "SUMSQ") == 0 ||
        as_strcasecmp(name, "STDEV") == 0 || as_strcasecmp(name, "STDEV.S") == 0 ||
        as_strcasecmp(name, "STD") == 0 || as_strcasecmp(name, "STDEVP") == 0 ||
        as_strcasecmp(name, "STDEV.P") == 0 || as_strcasecmp(name, "VAR") == 0 ||
        as_strcasecmp(name, "VAR.S") == 0 || as_strcasecmp(name, "VARP") == 0 ||
        as_strcasecmp(name, "VAR.P") == 0 || as_strcasecmp(name, "MEDIAN") == 0 ||
        as_strcasecmp(name, "MODE") == 0 || as_strcasecmp(name, "AVEDEV") == 0 ||
        as_strcasecmp(name, "GEOMEAN") == 0 || as_strcasecmp(name, "HARMEAN") == 0) {
        double sum = 0.0, prod = 1.0, sumsq = 0.0, mn = 1e300, mx = -1e300;
        int cnt = 0, cnta = 0, blanks = 0;
        double *vals = NULL; int vcap = 0;

        skip_ws(fp);
        while (*fp->p && *fp->p != ')') {
            RangeSpec rs;
            if (try_parse_range(fp, &rs) && rs.is_range) {
                for (uint32_t r = rs.r0; r <= rs.r1; r++) {
                    for (uint32_t c = rs.c0; c <= rs.c1; c++) {
                        FVal v = read_cell_val(fp->wb, rs.sheet_idx, c, r);
                        if (v.err != AS_ERR_NONE) { free(vals); return v; }
                        if (v.is_blank) { blanks++; continue; }
                        cnta++;
                        if (!v.is_str) {
                            sum += v.num; prod *= v.num; sumsq += v.num * v.num;
                            if (v.num < mn) mn = v.num;
                            if (v.num > mx) mx = v.num;
                            if (cnt >= vcap) {
                                vcap = vcap ? vcap * 2 : 32;
                                double *nv = (double *)realloc(vals, (size_t)vcap * sizeof(double));
                                if (nv) vals = nv;
                            }
                            if (vals && cnt < vcap) vals[cnt] = v.num;
                            cnt++;
                        }
                    }
                }
            } else {
                FVal v = parse_expr(fp);
                if (v.err != AS_ERR_NONE) { free(vals); return v; }
                if (v.is_blank) { blanks++; }
                else {
                    cnta++;
                    if (!v.is_str) {
                        sum += v.num; prod *= v.num; sumsq += v.num * v.num;
                        if (v.num < mn) mn = v.num;
                        if (v.num > mx) mx = v.num;
                        if (cnt >= vcap) {
                            vcap = vcap ? vcap * 2 : 32;
                            double *nv = (double *)realloc(vals, (size_t)vcap * sizeof(double));
                            if (nv) vals = nv;
                        }
                        if (vals && cnt < vcap) vals[cnt] = v.num;
                        cnt++;
                    }
                }
            }
            skip_ws(fp);
            if (*fp->p == ',' || *fp->p == ';') { fp->p++; skip_ws(fp); }
            else break;
        }
        if (*fp->p == ')') fp->p++;

        FVal res = fv_num(0.0);
        if (as_strcasecmp(name, "SUM") == 0) res = fv_num(sum);
        else if (as_strcasecmp(name, "SUMSQ") == 0) res = fv_num(sumsq);
        else if (as_strcasecmp(name, "PRODUCT") == 0) res = fv_num(cnt > 0 ? prod : 0.0);
        else if (as_strcasecmp(name, "COUNT") == 0) res = fv_num((double)cnt);
        else if (as_strcasecmp(name, "COUNTA") == 0) res = fv_num((double)cnta);
        else if (as_strcasecmp(name, "COUNTBLANK") == 0) res = fv_num((double)blanks);
        else if (as_strcasecmp(name, "AVERAGE") == 0 || as_strcasecmp(name, "AVG") == 0)
            res = (cnt > 0) ? fv_num(sum / cnt) : fv_err(AS_ERR_DIV0);
        else if (as_strcasecmp(name, "MIN") == 0) res = fv_num(cnt > 0 ? mn : 0.0);
        else if (as_strcasecmp(name, "MAX") == 0) res = fv_num(cnt > 0 ? mx : 0.0);
        else if (as_strcasecmp(name, "MEDIAN") == 0) {
            if (cnt == 0 || !vals) res = fv_err(AS_ERR_NUM);
            else {
                qsort(vals, (size_t)cnt, sizeof(double), dbl_cmp);
                res = (cnt & 1) ? fv_num(vals[cnt / 2]) : fv_num(0.5 * (vals[cnt / 2 - 1] + vals[cnt / 2]));
            }
        } else if (as_strcasecmp(name, "MODE") == 0) {
            if (cnt == 0 || !vals) res = fv_err(AS_ERR_NA);
            else {
                qsort(vals, (size_t)cnt, sizeof(double), dbl_cmp);
                double best_v = vals[0]; int best_c = 1, cur_c = 1;
                for (int i = 1; i < cnt; i++) {
                    if (fabs(vals[i] - vals[i - 1]) < 1e-9) {
                        cur_c++;
                        if (cur_c > best_c) { best_c = cur_c; best_v = vals[i]; }
                    } else cur_c = 1;
                }
                res = (best_c > 1) ? fv_num(best_v) : fv_err(AS_ERR_NA);
            }
        } else if (as_strcasecmp(name, "AVEDEV") == 0) {
            if (cnt == 0 || !vals) res = fv_err(AS_ERR_DIV0);
            else {
                double mean = sum / cnt, s = 0.0;
                for (int i = 0; i < cnt; i++) s += fabs(vals[i] - mean);
                res = fv_num(s / cnt);
            }
        } else if (as_strcasecmp(name, "GEOMEAN") == 0) {
            if (cnt == 0 || !vals) res = fv_err(AS_ERR_NUM);
            else {
                double lsum = 0.0; int ok = 1;
                for (int i = 0; i < cnt; i++) { if (vals[i] <= 0.0) { ok = 0; break; } lsum += log(vals[i]); }
                res = ok ? fv_num(exp(lsum / cnt)) : fv_err(AS_ERR_NUM);
            }
        } else if (as_strcasecmp(name, "HARMEAN") == 0) {
            if (cnt == 0 || !vals) res = fv_err(AS_ERR_NUM);
            else {
                double rsum = 0.0; int ok = 1;
                for (int i = 0; i < cnt; i++) { if (vals[i] <= 0.0) { ok = 0; break; } rsum += 1.0 / vals[i]; }
                res = ok ? fv_num((double)cnt / rsum) : fv_err(AS_ERR_NUM);
            }
        } else {
            /* STDEV / STDEVP / VAR / VARP */
            int is_pop = (as_strcasecmp(name, "STDEVP") == 0 || as_strcasecmp(name, "STDEV.P") == 0 ||
                          as_strcasecmp(name, "VARP") == 0 || as_strcasecmp(name, "VAR.P") == 0);
            int is_var = (as_strncasecmp(name, "VAR", 3) == 0);
            int denom = is_pop ? cnt : (cnt - 1);
            if (denom <= 0 || !vals) res = fv_err(AS_ERR_DIV0);
            else {
                double mean = sum / cnt, sq = 0.0;
                for (int i = 0; i < cnt; i++) { double d = vals[i] - mean; sq += d * d; }
                double v = sq / denom;
                res = is_var ? fv_num(v) : fv_num(sqrt(v));
            }
        }
        free(vals);
        return res;
    }

    /* 3. Conditional & Paired Range Stats */
    if (as_strcasecmp(name, "COUNTIF") == 0 || as_strcasecmp(name, "SUMIF") == 0 ||
        as_strcasecmp(name, "AVERAGEIF") == 0) {
        RangeSpec rs, sum_rs; int has_sum_rs = 0;
        if (!try_parse_range(fp, &rs)) return fv_err(AS_ERR_VALUE);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        FVal crit = parse_expr(fp);
        char crit_s[128];
        if (crit.is_str) as_strlcpy(crit_s, crit.str, sizeof(crit_s));
        else snprintf(crit_s, sizeof(crit_s), "%.10g", crit.num);
        skip_ws(fp);
        if (*fp->p == ',' || *fp->p == ';') { fp->p++; has_sum_rs = try_parse_range(fp, &sum_rs); }
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        double total = 0.0; int cnt = 0;
        for (uint32_t r = rs.r0; r <= rs.r1; r++) {
            for (uint32_t c = rs.c0; c <= rs.c1; c++) {
                FVal v = read_cell_val(fp->wb, rs.sheet_idx, c, r);
                if (match_criteria(&v, crit_s)) {
                    cnt++;
                    if (has_sum_rs) {
                        FVal sv = read_cell_val(fp->wb, sum_rs.sheet_idx,
                                                sum_rs.c0 + (c - rs.c0), sum_rs.r0 + (r - rs.r0));
                        if (!sv.is_str && sv.err == AS_ERR_NONE) total += sv.num;
                    } else if (!v.is_str) total += v.num;
                }
            }
        }
        if (as_strcasecmp(name, "COUNTIF") == 0) return fv_num((double)cnt);
        if (as_strcasecmp(name, "AVERAGEIF") == 0) return cnt > 0 ? fv_num(total / cnt) : fv_err(AS_ERR_DIV0);
        return fv_num(total);
    }

    if (as_strcasecmp(name, "SUMPRODUCT") == 0) {
        RangeSpec r1, r2;
        if (!try_parse_range(fp, &r1)) return fv_err(AS_ERR_VALUE);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        if (!try_parse_range(fp, &r2)) return fv_err(AS_ERR_VALUE);
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        uint32_t nr = r1.r1 - r1.r0 + 1U, nc = r1.c1 - r1.c0 + 1U;
        if (nr != (r2.r1 - r2.r0 + 1U) || nc != (r2.c1 - r2.c0 + 1U)) return fv_err(AS_ERR_VALUE);
        double sp = 0.0;
        for (uint32_t r = 0; r < nr; r++) {
            for (uint32_t c = 0; c < nc; c++) {
                FVal a = read_cell_val(fp->wb, r1.sheet_idx, r1.c0 + c, r1.r0 + r);
                FVal b = read_cell_val(fp->wb, r2.sheet_idx, r2.c0 + c, r2.r0 + r);
                if (!a.is_str && !b.is_str) sp += a.num * b.num;
            }
        }
        return fv_num(sp);
    }

    if (as_strcasecmp(name, "LARGE") == 0 || as_strcasecmp(name, "SMALL") == 0 ||
        as_strcasecmp(name, "PERCENTILE") == 0 || as_strcasecmp(name, "QUARTILE") == 0) {
        RangeSpec rs;
        if (!try_parse_range(fp, &rs)) return fv_err(AS_ERR_VALUE);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        FVal kv = parse_expr(fp);
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        double *arr = NULL; int n = 0;
        if (!collect_range_nums(fp->wb, &rs, &arr, &n, NULL, NULL) || n == 0) { free(arr); return fv_err(AS_ERR_NUM); }
        qsort(arr, (size_t)n, sizeof(double), dbl_cmp);
        FVal res = fv_err(AS_ERR_NUM);
        if (as_strcasecmp(name, "SMALL") == 0) {
            int k = (int)kv.num;
            if (k >= 1 && k <= n) res = fv_num(arr[k - 1]);
        } else if (as_strcasecmp(name, "LARGE") == 0) {
            int k = (int)kv.num;
            if (k >= 1 && k <= n) res = fv_num(arr[n - k]);
        } else {
            double p = (as_strcasecmp(name, "QUARTILE") == 0) ? (kv.num * 0.25) : kv.num;
            if (p >= 0.0 && p <= 1.0) {
                double idx = p * (n - 1);
                int lo = (int)floor(idx), hi = (int)ceil(idx);
                res = fv_num(arr[lo] + (arr[hi] - arr[lo]) * (idx - lo));
            }
        }
        free(arr);
        return res;
    }

    if (as_strcasecmp(name, "RANK") == 0) {
        FVal num = parse_expr(fp);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        RangeSpec rs;
        if (!try_parse_range(fp, &rs)) return fv_err(AS_ERR_VALUE);
        int asc = 0;
        skip_ws(fp);
        if (*fp->p == ',' || *fp->p == ';') { fp->p++; asc = (parse_expr(fp).num != 0.0); }
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        double *arr = NULL; int n = 0;
        if (!collect_range_nums(fp->wb, &rs, &arr, &n, NULL, NULL) || n == 0) { free(arr); return fv_err(AS_ERR_NA); }
        int rank = 1, found = 0;
        for (int i = 0; i < n; i++) {
            if (fabs(arr[i] - num.num) < 1e-9) found = 1;
            if (asc ? (arr[i] < num.num) : (arr[i] > num.num)) rank++;
        }
        free(arr);
        return found ? fv_num((double)rank) : fv_err(AS_ERR_NA);
    }

    if (as_strcasecmp(name, "SLOPE") == 0 || as_strcasecmp(name, "INTERCEPT") == 0 ||
        as_strcasecmp(name, "CORREL") == 0) {
        RangeSpec ry, rx;
        if (!try_parse_range(fp, &ry)) return fv_err(AS_ERR_VALUE);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        if (!try_parse_range(fp, &rx)) return fv_err(AS_ERR_VALUE);
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        double *ys = NULL, *xs = NULL; int ny = 0, nx = 0;
        if (!collect_range_nums(fp->wb, &ry, &ys, &ny, NULL, NULL) ||
            !collect_range_nums(fp->wb, &rx, &xs, &nx, NULL, NULL) || ny != nx || ny < 2) {
            free(ys); free(xs); return fv_err(AS_ERR_DIV0);
        }
        double mx = 0, my = 0;
        for (int i = 0; i < ny; i++) { mx += xs[i]; my += ys[i]; }
        mx /= ny; my /= ny;
        double sxx = 0, syy = 0, sxy = 0;
        for (int i = 0; i < ny; i++) {
            double dx = xs[i] - mx, dy = ys[i] - my;
            sxx += dx * dx; syy += dy * dy; sxy += dx * dy;
        }
        free(ys); free(xs);
        if (sxx == 0.0) return fv_err(AS_ERR_DIV0);
        double slope = sxy / sxx;
        if (as_strcasecmp(name, "SLOPE") == 0) return fv_num(slope);
        if (as_strcasecmp(name, "INTERCEPT") == 0) return fv_num(my - slope * mx);
        return (syy > 0.0) ? fv_num(sxy / sqrt(sxx * syy)) : fv_err(AS_ERR_DIV0);
    }

    /* 4. Financial Range Functions (NPV, IRR) */
    if (as_strcasecmp(name, "NPV") == 0) {
        FVal rate = parse_expr(fp);
        double r = rate.num, npv = 0.0;
        int t = 1;
        skip_ws(fp);
        while (*fp->p == ',' || *fp->p == ';') {
            fp->p++;
            RangeSpec rs;
            if (try_parse_range(fp, &rs) && rs.is_range) {
                for (uint32_t row = rs.r0; row <= rs.r1; row++)
                    for (uint32_t col = rs.c0; col <= rs.c1; col++)
                        npv += read_cell_val(fp->wb, rs.sheet_idx, col, row).num / pow(1.0 + r, (double)t++);
            } else {
                npv += parse_expr(fp).num / pow(1.0 + r, (double)t++);
            }
            skip_ws(fp);
        }
        if (*fp->p == ')') fp->p++;
        return fv_num(npv);
    }

    if (as_strcasecmp(name, "IRR") == 0) {
        /* Excel IRR(values, [guess]) OR Lotus 1-2-3 @IRR(guess, range) */
        RangeSpec rs;
        double guess = 0.1;
        if (try_parse_range(fp, &rs) && rs.is_range) {
            skip_ws(fp);
            if (*fp->p == ',' || *fp->p == ';') { fp->p++; guess = parse_expr(fp).num; }
        } else {
            guess = parse_expr(fp).num;
            skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
            if (!try_parse_range(fp, &rs)) return fv_err(AS_ERR_VALUE);
        }
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        double *cf = NULL; int n = 0;
        if (!collect_range_nums(fp->wb, &rs, &cf, &n, NULL, NULL) || n < 2) { free(cf); return fv_err(AS_ERR_NUM); }
        double r = guess;
        for (int iter = 0; iter < 100; iter++) {
            double f = 0.0, df = 0.0;
            for (int t = 0; t < n; t++) {
                double p = pow(1.0 + r, (double)t);
                f += cf[t] / p;
                if (t > 0) df -= (double)t * cf[t] / (p * (1.0 + r));
            }
            if (fabs(f) < 1e-8) { free(cf); return fv_num(r); }
            if (fabs(df) < 1e-12) break;
            r -= f / df;
            if (r <= -0.9999) r = -0.9999;
        }
        free(cf);
        return fv_num(r);
    }

    /* 5. Lookup & Reference Functions */
    if (as_strcasecmp(name, "VLOOKUP") == 0 || as_strcasecmp(name, "HLOOKUP") == 0) {
        int is_v = (as_strcasecmp(name, "VLOOKUP") == 0);
        FVal key = parse_expr(fp);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        RangeSpec rs;
        if (!try_parse_range(fp, &rs)) return fv_err(AS_ERR_REF);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        int idx = (int)parse_expr(fp).num;
        int exact = 0;
        skip_ws(fp);
        if (*fp->p == ',' || *fp->p == ';') { fp->p++; exact = (parse_expr(fp).num == 0.0); }
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        if (idx < 1) return fv_err(AS_ERR_VALUE);
        if (is_v) {
            if (rs.c0 + (uint32_t)(idx - 1) > rs.c1) return fv_err(AS_ERR_REF);
            int last_le = -1;
            for (uint32_t r = rs.r0; r <= rs.r1; r++) {
                FVal cv = read_cell_val(fp->wb, rs.sheet_idx, rs.c0, r);
                int eq = (key.is_str && cv.is_str) ? (as_strcasecmp(key.str, cv.str) == 0)
                                                   : (!key.is_str && !cv.is_str && fabs(key.num - cv.num) < 1e-9);
                if (eq) return read_cell_val(fp->wb, rs.sheet_idx, rs.c0 + (uint32_t)(idx - 1), r);
                if (!exact && !key.is_str && !cv.is_str && cv.num <= key.num) last_le = (int)r;
            }
            if (last_le >= 0) return read_cell_val(fp->wb, rs.sheet_idx, rs.c0 + (uint32_t)(idx - 1), (uint32_t)last_le);
        } else {
            if (rs.r0 + (uint32_t)(idx - 1) > rs.r1) return fv_err(AS_ERR_REF);
            for (uint32_t c = rs.c0; c <= rs.c1; c++) {
                FVal cv = read_cell_val(fp->wb, rs.sheet_idx, c, rs.r0);
                int eq = (key.is_str && cv.is_str) ? (as_strcasecmp(key.str, cv.str) == 0)
                                                   : (!key.is_str && !cv.is_str && fabs(key.num - cv.num) < 1e-9);
                if (eq) return read_cell_val(fp->wb, rs.sheet_idx, c, rs.r0 + (uint32_t)(idx - 1));
            }
        }
        return fv_err(AS_ERR_NA);
    }

    if (as_strcasecmp(name, "XLOOKUP") == 0 || as_strcasecmp(name, "LOOKUP") == 0) {
        int is_x = (as_strcasecmp(name, "XLOOKUP") == 0);
        FVal key = parse_expr(fp);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        RangeSpec r_lu, r_ret;
        if (!try_parse_range(fp, &r_lu)) return fv_err(AS_ERR_REF);
        r_ret = r_lu;
        skip_ws(fp);
        if (*fp->p == ',' || *fp->p == ';') { fp->p++; try_parse_range(fp, &r_ret); }
        FVal not_found = fv_err(AS_ERR_NA);
        skip_ws(fp);
        if (*fp->p == ',' || *fp->p == ';') { fp->p++; not_found = parse_expr(fp); }
        skip_ws(fp); if (*fp->p == ')') fp->p++;

        int vertical = (r_lu.r1 - r_lu.r0 >= r_lu.c1 - r_lu.c0);
        uint32_t len = vertical ? (r_lu.r1 - r_lu.r0 + 1U) : (r_lu.c1 - r_lu.c0 + 1U);
        int last_le = -1;
        for (uint32_t i = 0; i < len; i++) {
            FVal cv = vertical ? read_cell_val(fp->wb, r_lu.sheet_idx, r_lu.c0, r_lu.r0 + i)
                               : read_cell_val(fp->wb, r_lu.sheet_idx, r_lu.c0 + i, r_lu.r0);
            int eq = (key.is_str && cv.is_str) ? (as_strcasecmp(key.str, cv.str) == 0)
                                               : (!key.is_str && !cv.is_str && fabs(key.num - cv.num) < 1e-9);
            if (eq) {
                return vertical ? read_cell_val(fp->wb, r_ret.sheet_idx, r_ret.c0, r_ret.r0 + i)
                                : read_cell_val(fp->wb, r_ret.sheet_idx, r_ret.c0 + i, r_ret.r0);
            }
            if (!is_x && !key.is_str && !cv.is_str && cv.num <= key.num) last_le = (int)i;
        }
        if (last_le >= 0) {
            return vertical ? read_cell_val(fp->wb, r_ret.sheet_idx, r_ret.c0, r_ret.r0 + (uint32_t)last_le)
                            : read_cell_val(fp->wb, r_ret.sheet_idx, r_ret.c0 + (uint32_t)last_le, r_ret.r0);
        }
        return not_found;
    }

    if (as_strcasecmp(name, "INDEX") == 0) {
        RangeSpec rs;
        if (!try_parse_range(fp, &rs)) return fv_err(AS_ERR_REF);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        int r_off = (int)parse_expr(fp).num - 1;
        int c_off = 0;
        skip_ws(fp);
        if (*fp->p == ',' || *fp->p == ';') { fp->p++; c_off = (int)parse_expr(fp).num - 1; }
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        if (r_off < 0 || c_off < 0 || rs.r0 + (uint32_t)r_off > rs.r1 || rs.c0 + (uint32_t)c_off > rs.c1)
            return fv_err(AS_ERR_REF);
        return read_cell_val(fp->wb, rs.sheet_idx, rs.c0 + (uint32_t)c_off, rs.r0 + (uint32_t)r_off);
    }

    if (as_strcasecmp(name, "MATCH") == 0) {
        FVal key = parse_expr(fp);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        RangeSpec rs;
        if (!try_parse_range(fp, &rs)) return fv_err(AS_ERR_REF);
        skip_ws(fp);
        if (*fp->p == ',' || *fp->p == ';') { fp->p++; (void)parse_expr(fp); }
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        int pos = 1;
        for (uint32_t r = rs.r0; r <= rs.r1; r++) {
            for (uint32_t c = rs.c0; c <= rs.c1; c++, pos++) {
                FVal cv = read_cell_val(fp->wb, rs.sheet_idx, c, r);
                int eq = (key.is_str && cv.is_str) ? (as_strcasecmp(key.str, cv.str) == 0)
                                                   : (!key.is_str && !cv.is_str && fabs(key.num - cv.num) < 1e-9);
                if (eq) return fv_num((double)pos);
            }
        }
        return fv_err(AS_ERR_NA);
    }

    if (as_strcasecmp(name, "ROW") == 0 || as_strcasecmp(name, "COLUMN") == 0 ||
        as_strcasecmp(name, "ROWS") == 0 || as_strcasecmp(name, "COLUMNS") == 0) {
        RangeSpec rs;
        skip_ws(fp);
        int has_ref = (*fp->p != ')') && try_parse_range(fp, &rs);
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        if (as_strcasecmp(name, "ROW") == 0) return fv_num((double)((has_ref ? rs.r0 : fp->cur_row) + 1U));
        if (as_strcasecmp(name, "COLUMN") == 0) return fv_num((double)((has_ref ? rs.c0 : fp->cur_col) + 1U));
        if (!has_ref) return fv_err(AS_ERR_VALUE);
        if (as_strcasecmp(name, "ROWS") == 0) return fv_num((double)(rs.r1 - rs.r0 + 1U));
        return fv_num((double)(rs.c1 - rs.c0 + 1U));
    }

    if (as_strcasecmp(name, "OFFSET") == 0) {
        RangeSpec rs;
        if (!try_parse_range(fp, &rs)) return fv_err(AS_ERR_REF);
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        int dr = (int)parse_expr(fp).num;
        skip_ws(fp); if (*fp->p == ',' || *fp->p == ';') fp->p++;
        int dc = (int)parse_expr(fp).num;
        skip_ws(fp); if (*fp->p == ')') fp->p++;
        int nr = (int)rs.r0 + dr, nc = (int)rs.c0 + dc;
        if (nr < 0 || nc < 0) return fv_err(AS_ERR_REF);
        return read_cell_val(fp->wb, rs.sheet_idx, (uint32_t)nc, (uint32_t)nr);
    }

    /* 6. Generic Argument Evaluation (up to 32 args) */
    FVal args[32];
    int nargs = 0;
    skip_ws(fp);
    while (*fp->p && *fp->p != ')' && nargs < 32) {
        args[nargs++] = parse_expr(fp);
        skip_ws(fp);
        if (*fp->p == ',' || *fp->p == ';') { fp->p++; skip_ws(fp); }
        else break;
    }
    if (*fp->p == ')') fp->p++;

    /* Error-handling & Info functions that inspect errors directly */
    if (as_strcasecmp(name, "IFERROR") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        return (args[0].err != AS_ERR_NONE) ? args[1] : args[0];
    }
    if (as_strcasecmp(name, "IFNA") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        return (args[0].err == AS_ERR_NA) ? args[1] : args[0];
    }
    if (as_strcasecmp(name, "ISERROR") == 0 || as_strcasecmp(name, "ISERR") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        if (as_strcasecmp(name, "ISERR") == 0)
            return fv_num((args[0].err != AS_ERR_NONE && args[0].err != AS_ERR_NA) ? 1.0 : 0.0);
        return fv_num(args[0].err != AS_ERR_NONE ? 1.0 : 0.0);
    }
    if (as_strcasecmp(name, "ISNA") == 0) return fv_num((nargs >= 1 && args[0].err == AS_ERR_NA) ? 1.0 : 0.0);
    if (as_strcasecmp(name, "ISBLANK") == 0) return fv_num((nargs >= 1 && args[0].is_blank) ? 1.0 : 0.0);
    if (as_strcasecmp(name, "ISNUMBER") == 0 || as_strcasecmp(name, "ISNUM") == 0)
        return fv_num((nargs >= 1 && !args[0].is_str && !args[0].is_blank && args[0].err == AS_ERR_NONE) ? 1.0 : 0.0);
    if (as_strcasecmp(name, "ISTEXT") == 0 || as_strcasecmp(name, "ISSTRING") == 0)
        return fv_num((nargs >= 1 && args[0].is_str && args[0].err == AS_ERR_NONE) ? 1.0 : 0.0);
    if (as_strcasecmp(name, "NA") == 0) return fv_err(AS_ERR_NA);
    if (as_strcasecmp(name, "ERR") == 0 || as_strcasecmp(name, "ERROR") == 0) return fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "TYPE") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        if (args[0].err != AS_ERR_NONE) return fv_num(16.0);
        return fv_num(args[0].is_str ? 2.0 : 1.0);
    }
    if (as_strcasecmp(name, "N") == 0) return (nargs >= 1 && !args[0].is_str && args[0].err == AS_ERR_NONE) ? fv_num(args[0].num) : fv_num(0.0);
    if (as_strcasecmp(name, "T") == 0 || as_strcasecmp(name, "S") == 0)
        return (nargs >= 1 && args[0].is_str) ? fv_str(args[0].str) : fv_str("");

    /* Propagate errors for normal functions (except IF/IFS/SWITCH) */
    if (as_strcasecmp(name, "IF") != 0 && as_strcasecmp(name, "IFS") != 0 && as_strcasecmp(name, "SWITCH") != 0) {
        for (int i = 0; i < nargs; i++) if (args[i].err != AS_ERR_NONE) return args[i];
    }

    /* Logical */
    if (as_strcasecmp(name, "IF") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        if (args[0].err != AS_ERR_NONE) return args[0];
        return (args[0].num != 0.0) ? args[1] : (nargs >= 3 ? args[2] : fv_num(0.0));
    }
    if (as_strcasecmp(name, "IFS") == 0) {
        for (int i = 0; i + 1 < nargs; i += 2) {
            if (args[i].err != AS_ERR_NONE) return args[i];
            if (args[i].num != 0.0) return args[i + 1];
        }
        return fv_err(AS_ERR_NA);
    }
    if (as_strcasecmp(name, "SWITCH") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        for (int i = 1; i + 1 < nargs; i += 2) {
            int eq = (args[0].is_str && args[i].is_str) ? (as_strcasecmp(args[0].str, args[i].str) == 0)
                                                        : (!args[0].is_str && !args[i].is_str && fabs(args[0].num - args[i].num) < 1e-9);
            if (eq) return args[i + 1];
        }
        return (nargs % 2 == 0) ? args[nargs - 1] : fv_err(AS_ERR_NA);
    }
    if (as_strcasecmp(name, "CHOOSE") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        int idx = (int)args[0].num;
        if (idx < 1 || idx >= nargs) return fv_err(AS_ERR_VALUE);
        return args[idx];
    }
    if (as_strcasecmp(name, "AND") == 0) {
        for (int i = 0; i < nargs; i++) if (args[i].num == 0.0) return fv_num(0.0);
        return fv_num(1.0);
    }
    if (as_strcasecmp(name, "OR") == 0) {
        for (int i = 0; i < nargs; i++) if (args[i].num != 0.0) return fv_num(1.0);
        return fv_num(0.0);
    }
    if (as_strcasecmp(name, "XOR") == 0) {
        int odd = 0;
        for (int i = 0; i < nargs; i++) if (args[i].num != 0.0) odd ^= 1;
        return fv_num((double)odd);
    }
    if (as_strcasecmp(name, "NOT") == 0) return fv_num((nargs >= 1 && args[0].num == 0.0) ? 1.0 : 0.0);
    if (as_strcasecmp(name, "TRUE") == 0) return fv_num(1.0);
    if (as_strcasecmp(name, "FALSE") == 0) return fv_num(0.0);

    /* Indirect & Address */
    if (as_strcasecmp(name, "INDIRECT") == 0) {
        if (nargs < 1 || !args[0].is_str) return fv_err(AS_ERR_REF);
        uint32_t c, r;
        if (as_parse_cell_ref(args[0].str, &c, &r, NULL)) return read_cell_val(fp->wb, fp->sheet_idx, c, r);
        return fv_err(AS_ERR_REF);
    }
    if (as_strcasecmp(name, "ADDRESS") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        int r = (int)args[0].num, c = (int)args[1].num;
        if (r < 1 || c < 1) return fv_err(AS_ERR_VALUE);
        char cn[16], out[32];
        as_col_to_name((uint32_t)(c - 1), cn, sizeof(cn));
        snprintf(out, sizeof(out), "$%s$%d", cn, r);
        return fv_str(out);
    }

    /* Math & Trig */
    if (as_strcasecmp(name, "ABS") == 0) return (nargs >= 1) ? fv_num(fabs(args[0].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "SIGN") == 0) return (nargs >= 1) ? fv_num(args[0].num > 0 ? 1.0 : (args[0].num < 0 ? -1.0 : 0.0)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "SQRT") == 0) return (nargs >= 1 && args[0].num >= 0.0) ? fv_num(sqrt(args[0].num)) : fv_err(AS_ERR_NUM);
    if (as_strcasecmp(name, "INT") == 0) return (nargs >= 1) ? fv_num(floor(args[0].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "TRUNC") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        double f = pow(10.0, nargs >= 2 ? args[1].num : 0.0);
        double v = args[0].num * f;
        return fv_num((v >= 0 ? floor(v) : ceil(v)) / f);
    }
    if (as_strcasecmp(name, "ROUND") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        double f = pow(10.0, nargs >= 2 ? args[1].num : 0.0);
        return fv_num(floor(args[0].num * f + 0.5) / f);
    }
    if (as_strcasecmp(name, "ROUNDUP") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        double f = pow(10.0, nargs >= 2 ? args[1].num : 0.0);
        double v = args[0].num * f;
        return fv_num((v >= 0 ? ceil(v) : floor(v)) / f);
    }
    if (as_strcasecmp(name, "ROUNDDOWN") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        double f = pow(10.0, nargs >= 2 ? args[1].num : 0.0);
        double v = args[0].num * f;
        return fv_num((v >= 0 ? floor(v) : ceil(v)) / f);
    }
    if (as_strcasecmp(name, "MROUND") == 0) {
        if (nargs < 2 || args[1].num == 0.0) return fv_num(0.0);
        return fv_num(floor(args[0].num / args[1].num + 0.5) * args[1].num);
    }
    if (as_strcasecmp(name, "FLOOR") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        double s = (nargs >= 2 && args[1].num != 0.0) ? args[1].num : 1.0;
        return fv_num(floor(args[0].num / s) * s);
    }
    if (as_strcasecmp(name, "CEIL") == 0 || as_strcasecmp(name, "CEILING") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        double s = (nargs >= 2 && args[1].num != 0.0) ? args[1].num : 1.0;
        return fv_num(ceil(args[0].num / s) * s);
    }
    if (as_strcasecmp(name, "MOD") == 0) {
        if (nargs < 2 || args[1].num == 0.0) return fv_err(AS_ERR_DIV0);
        return fv_num(fmod(args[0].num, args[1].num));
    }
    if (as_strcasecmp(name, "QUOTIENT") == 0) {
        if (nargs < 2 || args[1].num == 0.0) return fv_err(AS_ERR_DIV0);
        double q = args[0].num / args[1].num;
        return fv_num(q >= 0 ? floor(q) : ceil(q));
    }
    if (as_strcasecmp(name, "POW") == 0 || as_strcasecmp(name, "POWER") == 0)
        return (nargs >= 2) ? fv_num(pow(args[0].num, args[1].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "EXP") == 0) return (nargs >= 1) ? fv_num(exp(args[0].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "LN") == 0) return (nargs >= 1 && args[0].num > 0) ? fv_num(log(args[0].num)) : fv_err(AS_ERR_NUM);
    if (as_strcasecmp(name, "LOG10") == 0 || as_strcasecmp(name, "LOG") == 0) {
        if (nargs < 1 || args[0].num <= 0.0) return fv_err(AS_ERR_NUM);
        if (nargs >= 2 && args[1].num > 0.0 && args[1].num != 1.0)
            return fv_num(log(args[0].num) / log(args[1].num));
        return fv_num(log10(args[0].num));
    }
    if (as_strcasecmp(name, "FACT") == 0) {
        if (nargs < 1 || args[0].num < 0 || args[0].num > 170) return fv_err(AS_ERR_NUM);
        double r = 1.0;
        for (int i = 2; i <= (int)args[0].num; i++) r *= (double)i;
        return fv_num(r);
    }
    if (as_strcasecmp(name, "COMBIN") == 0 || as_strcasecmp(name, "PERMUT") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        int n = (int)args[0].num, k = (int)args[1].num;
        if (n < 0 || k < 0 || k > n) return fv_err(AS_ERR_NUM);
        double r = 1.0;
        if (as_strcasecmp(name, "PERMUT") == 0) {
            for (int i = 0; i < k; i++) r *= (double)(n - i);
        } else {
            if (k > n - k) k = n - k;
            for (int i = 1; i <= k; i++) r = r * (double)(n - k + i) / (double)i;
        }
        return fv_num(r);
    }
    if (as_strcasecmp(name, "GCD") == 0 || as_strcasecmp(name, "LCM") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        long a = labs((long)args[0].num), b = labs((long)args[1].num);
        long x = a, y = b;
        while (y != 0) { long t = x % y; x = y; y = t; }
        if (as_strcasecmp(name, "GCD") == 0) return fv_num((double)x);
        return (x > 0) ? fv_num((double)((a / x) * b)) : fv_num(0.0);
    }
    if (as_strcasecmp(name, "ISEVEN") == 0) return (nargs >= 1) ? fv_num((((long)args[0].num) & 1L) == 0 ? 1.0 : 0.0) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "ISODD") == 0)  return (nargs >= 1) ? fv_num((((long)args[0].num) & 1L) != 0 ? 1.0 : 0.0) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "EVEN") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        double v = args[0].num >= 0 ? ceil(args[0].num) : floor(args[0].num);
        if (((long)v) & 1L) v += (v >= 0 ? 1.0 : -1.0);
        return fv_num(v);
    }
    if (as_strcasecmp(name, "ODD") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        double v = args[0].num >= 0 ? ceil(args[0].num) : floor(args[0].num);
        if ((((long)v) & 1L) == 0) v += (v >= 0 ? 1.0 : -1.0);
        return fv_num(v);
    }
    if (as_strcasecmp(name, "RAND") == 0) return fv_num((double)rand() / ((double)RAND_MAX + 1.0));
    if (as_strcasecmp(name, "RANDBETWEEN") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        long lo = (long)ceil(args[0].num), hi = (long)floor(args[1].num);
        if (hi < lo) return fv_err(AS_ERR_NUM);
        return fv_num((double)(lo + (rand() % (int)(hi - lo + 1))));
    }
    if (as_strcasecmp(name, "PI") == 0) return fv_num(3.14159265358979323846);
    if (as_strcasecmp(name, "DEGREES") == 0) return (nargs >= 1) ? fv_num(args[0].num * 180.0 / 3.14159265358979323846) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "RADIANS") == 0) return (nargs >= 1) ? fv_num(args[0].num * 3.14159265358979323846 / 180.0) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "SIN") == 0)  return (nargs >= 1) ? fv_num(sin(args[0].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "COS") == 0)  return (nargs >= 1) ? fv_num(cos(args[0].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "TAN") == 0)  return (nargs >= 1) ? fv_num(tan(args[0].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "ASIN") == 0) return (nargs >= 1 && fabs(args[0].num) <= 1.0) ? fv_num(asin(args[0].num)) : fv_err(AS_ERR_NUM);
    if (as_strcasecmp(name, "ACOS") == 0) return (nargs >= 1 && fabs(args[0].num) <= 1.0) ? fv_num(acos(args[0].num)) : fv_err(AS_ERR_NUM);
    if (as_strcasecmp(name, "ATAN") == 0) return (nargs >= 1) ? fv_num(atan(args[0].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "ATAN2") == 0) return (nargs >= 2) ? fv_num(atan2(args[1].num, args[0].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "SINH") == 0) return (nargs >= 1) ? fv_num(sinh(args[0].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "COSH") == 0) return (nargs >= 1) ? fv_num(cosh(args[0].num)) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "TANH") == 0) return (nargs >= 1) ? fv_num(tanh(args[0].num)) : fv_err(AS_ERR_SYNTAX);

    /* Financial (Excel + Lotus 1-2-3 + SuperCalc) */
    if (as_strcasecmp(name, "PMT") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        double r = args[0].num, n = args[1].num, pv = args[2].num;
        if (n == 0.0) return fv_err(AS_ERR_DIV0);
        if (fabs(r) < 1e-12) return fv_num(-pv / n);
        double p = pow(1.0 + r, n);
        return fv_num(-(pv * r * p) / (p - 1.0));
    }
    if (as_strcasecmp(name, "FV") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        double r = args[0].num, n = args[1].num, pmt = args[2].num;
        double pv = (nargs >= 4) ? args[3].num : 0.0;
        if (fabs(r) < 1e-12) return fv_num(-(pv + pmt * n));
        double p = pow(1.0 + r, n);
        return fv_num(-(pv * p + pmt * (p - 1.0) / r));
    }
    if (as_strcasecmp(name, "PV") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        double r = args[0].num, n = args[1].num, pmt = args[2].num;
        if (fabs(r) < 1e-12) return fv_num(-pmt * n);
        double p = pow(1.0 + r, n);
        return fv_num(-pmt * (1.0 - 1.0 / p) / r);
    }
    if (as_strcasecmp(name, "NPER") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        double r = args[0].num, pmt = args[1].num, pv = args[2].num, fv = (nargs >= 4 ? args[3].num : 0.0);
        if (fabs(r) < 1e-12) return (pmt != 0.0) ? fv_num(-(pv + fv) / pmt) : fv_err(AS_ERR_DIV0);
        double num = pmt - fv * r, den = pmt + pv * r;
        if (num / den <= 0.0) return fv_err(AS_ERR_NUM);
        return fv_num(log(num / den) / log(1.0 + r));
    }
    if (as_strcasecmp(name, "TERM") == 0) {
        /* Lotus 1-2-3 @TERM(pmt, interest, fv) */
        if (nargs < 3 || args[0].num == 0.0 || args[1].num <= 0.0) return fv_err(AS_ERR_NUM);
        return fv_num(log(1.0 + args[2].num * args[1].num / args[0].num) / log(1.0 + args[1].num));
    }
    if (as_strcasecmp(name, "CTERM") == 0) {
        /* Lotus 1-2-3 @CTERM(interest, fv, pv) */
        if (nargs < 3 || args[0].num <= 0.0 || args[2].num <= 0.0 || args[1].num <= 0.0) return fv_err(AS_ERR_NUM);
        return fv_num(log(args[1].num / args[2].num) / log(1.0 + args[0].num));
    }
    if (as_strcasecmp(name, "RATE") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        double n = args[0].num, pmt = args[1].num, pv = args[2].num, fv = (nargs >= 4 ? args[3].num : 0.0);
        double r = (nargs >= 6) ? args[5].num : 0.1;
        for (int i = 0; i < 80; i++) {
            double p = pow(1.0 + r, n);
            double f = pv * p + pmt * (p - 1.0) / r + fv;
            double dp = n * pow(1.0 + r, n - 1.0);
            double df = pv * dp + pmt * (dp * r - (p - 1.0)) / (r * r);
            if (fabs(f) < 1e-8) return fv_num(r);
            if (fabs(df) < 1e-12) break;
            r -= f / df;
        }
        return fv_num(r);
    }
    if (as_strcasecmp(name, "SLN") == 0) {
        if (nargs < 3 || args[2].num == 0.0) return fv_err(AS_ERR_DIV0);
        return fv_num((args[0].num - args[1].num) / args[2].num);
    }
    if (as_strcasecmp(name, "SYD") == 0) {
        if (nargs < 4 || args[2].num <= 0.0) return fv_err(AS_ERR_NUM);
        double cost = args[0].num, salv = args[1].num, life = args[2].num, per = args[3].num;
        return fv_num((cost - salv) * (life - per + 1.0) * 2.0 / (life * (life + 1.0)));
    }
    if (as_strcasecmp(name, "DDB") == 0) {
        if (nargs < 4 || args[2].num <= 0.0) return fv_err(AS_ERR_NUM);
        double cost = args[0].num, salv = args[1].num, life = args[2].num, per = args[3].num;
        double factor = (nargs >= 5) ? args[4].num : 2.0;
        double book = cost, dep = 0.0;
        for (int p = 1; p <= (int)per; p++) {
            dep = book * factor / life;
            if (book - dep < salv) dep = book - salv;
            if (dep < 0.0) dep = 0.0;
            book -= dep;
        }
        return fv_num(dep);
    }
    if (as_strcasecmp(name, "EFFECT") == 0) {
        if (nargs < 2 || args[1].num < 1.0) return fv_err(AS_ERR_NUM);
        double m = floor(args[1].num);
        return fv_num(pow(1.0 + args[0].num / m, m) - 1.0);
    }
    if (as_strcasecmp(name, "NOMINAL") == 0) {
        if (nargs < 2 || args[1].num < 1.0) return fv_err(AS_ERR_NUM);
        double m = floor(args[1].num);
        return fv_num(m * (pow(1.0 + args[0].num, 1.0 / m) - 1.0));
    }

    /* Text & String Functions (Excel + Lotus 1-2-3 + SuperCalc) */
    if (as_strcasecmp(name, "LEN") == 0 || as_strcasecmp(name, "LENGTH") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        if (args[0].is_str) return fv_num((double)strlen(args[0].str));
        char tmp[64]; snprintf(tmp, sizeof(tmp), "%.10g", args[0].num);
        return fv_num((double)strlen(tmp));
    }
    if (as_strcasecmp(name, "LEFT") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        int k = (nargs >= 2) ? (int)args[1].num : 1; if (k < 0) k = 0;
        char buf[512]; as_strlcpy(buf, args[0].str, sizeof(buf));
        if ((size_t)k < strlen(buf)) buf[k] = '\0';
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "RIGHT") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        int k = (nargs >= 2) ? (int)args[1].num : 1; if (k < 0) k = 0;
        size_t sl = strlen(args[0].str);
        return fv_str(((size_t)k >= sl) ? args[0].str : args[0].str + (sl - (size_t)k));
    }
    if (as_strcasecmp(name, "MID") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        int st = (int)args[1].num - 1; if (st < 0) st = 0;
        int ln = (int)args[2].num; if (ln < 0) ln = 0;
        size_t sl = strlen(args[0].str);
        if ((size_t)st >= sl) return fv_str("");
        char buf[512]; as_strlcpy(buf, args[0].str + st, sizeof(buf));
        if ((size_t)ln < strlen(buf)) buf[ln] = '\0';
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "UPPER") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        char buf[512]; as_strlcpy(buf, args[0].str, sizeof(buf));
        for (size_t i = 0; buf[i]; i++) buf[i] = (char)toupper((unsigned char)buf[i]);
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "LOWER") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        char buf[512]; as_strlcpy(buf, args[0].str, sizeof(buf));
        for (size_t i = 0; buf[i]; i++) buf[i] = (char)tolower((unsigned char)buf[i]);
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "PROPER") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        char buf[512]; as_strlcpy(buf, args[0].str, sizeof(buf));
        int cap_next = 1;
        for (size_t i = 0; buf[i]; i++) {
            if (isalpha((unsigned char)buf[i])) {
                buf[i] = cap_next ? (char)toupper((unsigned char)buf[i]) : (char)tolower((unsigned char)buf[i]);
                cap_next = 0;
            } else cap_next = 1;
        }
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "TRIM") == 0 || as_strcasecmp(name, "CLEAN") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        const char *s = args[0].str;
        while (*s == ' ') s++;
        char buf[512]; size_t o = 0; int prev_sp = 0;
        for (; *s && o + 1 < sizeof(buf); s++) {
            if (as_strcasecmp(name, "CLEAN") == 0 && (unsigned char)*s < 32) continue;
            if (*s == ' ') { if (!prev_sp) buf[o++] = ' '; prev_sp = 1; }
            else { buf[o++] = *s; prev_sp = 0; }
        }
        while (o > 0 && buf[o - 1] == ' ') o--;
        buf[o] = '\0';
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "CONCAT") == 0 || as_strcasecmp(name, "CONCATENATE") == 0 ||
        as_strcasecmp(name, "TEXTJOIN") == 0) {
        int is_tj = (as_strcasecmp(name, "TEXTJOIN") == 0);
        const char *delim = (is_tj && nargs >= 1) ? args[0].str : "";
        int ignore_empty = (is_tj && nargs >= 2) ? (args[1].num != 0.0) : 0;
        int start = is_tj ? 2 : 0;
        char buf[512]; buf[0] = '\0'; size_t pos = 0; int first = 1;
        for (int i = start; i < nargs; i++) {
            char piece[128];
            if (args[i].is_str) as_strlcpy(piece, args[i].str, sizeof(piece));
            else if (args[i].is_blank) piece[0] = '\0';
            else snprintf(piece, sizeof(piece), "%.10g", args[i].num);
            if (is_tj && ignore_empty && piece[0] == '\0') continue;
            if (is_tj && !first && delim[0]) {
                size_t dl = strlen(delim);
                if (pos + dl < sizeof(buf)) { memcpy(buf + pos, delim, dl); pos += dl; }
            }
            size_t pl = strlen(piece);
            if (pos + pl >= sizeof(buf)) pl = sizeof(buf) - 1 - pos;
            memcpy(buf + pos, piece, pl); pos += pl; buf[pos] = '\0';
            first = 0;
        }
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "FIND") == 0 || as_strcasecmp(name, "SEARCH") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        int ci = (as_strcasecmp(name, "SEARCH") == 0);
        int start = (nargs >= 3) ? (int)args[2].num - 1 : 0;
        if (start < 0 || (size_t)start > strlen(args[1].str)) return fv_err(AS_ERR_VALUE);
        const char *hay = args[1].str + start;
        const char *ndl = args[0].str;
        size_t nl = strlen(ndl);
        if (nl == 0) return fv_num((double)(start + 1));
        for (size_t i = 0; hay[i]; i++) {
            int ok = ci ? (as_strncasecmp(hay + i, ndl, nl) == 0) : (strncmp(hay + i, ndl, nl) == 0);
            if (ok) return fv_num((double)(start + (int)i + 1));
        }
        return fv_err(AS_ERR_VALUE);
    }
    if (as_strcasecmp(name, "SUBSTITUTE") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        const char *s = args[0].str, *old = args[1].str, *nw = args[2].str;
        size_t ol = strlen(old), nl = strlen(nw);
        if (ol == 0) return fv_str(s);
        char buf[512]; size_t o = 0;
        while (*s && o + 1 < sizeof(buf)) {
            if (strncmp(s, old, ol) == 0) {
                size_t cp = (o + nl < sizeof(buf)) ? nl : (sizeof(buf) - 1 - o);
                memcpy(buf + o, nw, cp); o += cp; s += ol;
            } else buf[o++] = *s++;
        }
        buf[o] = '\0';
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "REPLACE") == 0) {
        if (nargs < 4) return fv_err(AS_ERR_SYNTAX);
        const char *s = args[0].str, *nw = args[3].str;
        int st = (int)args[1].num - 1, cnt = (int)args[2].num;
        if (st < 0) st = 0; if (cnt < 0) cnt = 0;
        size_t sl = strlen(s);
        if ((size_t)st > sl) st = (int)sl;
        char buf[512]; size_t o = 0;
        for (int i = 0; i < st && o + 1 < sizeof(buf); i++) buf[o++] = s[i];
        for (const char *p = nw; *p && o + 1 < sizeof(buf); p++) buf[o++] = *p;
        size_t tail = (size_t)st + (size_t)cnt;
        if (tail < sl) for (const char *p = s + tail; *p && o + 1 < sizeof(buf); p++) buf[o++] = *p;
        buf[o] = '\0';
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "REPT") == 0 || as_strcasecmp(name, "REPEAT") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        int cnt = (int)args[1].num; if (cnt < 0) return fv_err(AS_ERR_VALUE);
        char buf[512]; size_t o = 0, sl = strlen(args[0].str);
        for (int i = 0; i < cnt && o + sl < sizeof(buf); i++) {
            memcpy(buf + o, args[0].str, sl); o += sl;
        }
        buf[o] = '\0';
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "EXACT") == 0) return (nargs >= 2) ? fv_num(strcmp(args[0].str, args[1].str) == 0 ? 1.0 : 0.0) : fv_err(AS_ERR_SYNTAX);
    if (as_strcasecmp(name, "VALUE") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        if (!args[0].is_str) return fv_num(args[0].num);
        char *ep = NULL; double v = strtod(args[0].str, &ep);
        return (ep && ep != args[0].str) ? fv_num(v) : fv_err(AS_ERR_VALUE);
    }
    if (as_strcasecmp(name, "STRING") == 0 || as_strcasecmp(name, "FIXED") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        int dec = (nargs >= 2) ? (int)args[1].num : 2;
        if (dec < 0) dec = 0; if (dec > 8) dec = 8;
        char buf[64]; snprintf(buf, sizeof(buf), "%.*f", dec, args[0].num);
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "TEXT") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        char buf[64];
        if (strchr(args[1].str, '%')) snprintf(buf, sizeof(buf), "%.2f%%", args[0].num * 100.0);
        else if (strstr(args[1].str, "0.00")) snprintf(buf, sizeof(buf), "%.2f", args[0].num);
        else snprintf(buf, sizeof(buf), "%.10g", args[0].num);
        return fv_str(buf);
    }
    if (as_strcasecmp(name, "CHAR") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        int c = (int)args[0].num;
        if (c < 1 || c > 255) return fv_err(AS_ERR_VALUE);
        char s[2] = { (char)c, '\0' };
        return fv_str(s);
    }
    if (as_strcasecmp(name, "CODE") == 0) {
        if (nargs < 1 || !args[0].str[0]) return fv_err(AS_ERR_VALUE);
        return fv_num((double)(unsigned char)args[0].str[0]);
    }

    /* Date & Time Functions (Excel + Lotus 1-2-3 + SuperCalc) */
    if (as_strcasecmp(name, "TODAY") == 0 || as_strcasecmp(name, "NOW") == 0) {
        int y, m, d;
        as_plat_get_date(&y, &m, &d);
        return fv_num((double)ymd_to_serial(y, m, d));
    }
    if (as_strcasecmp(name, "DATE") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        int y = (int)args[0].num;
        if (y >= 0 && y < 1900) y += 1900; /* Lotus 1-2-3 @DATE(95,12,25) compatibility */
        return fv_num((double)ymd_to_serial(y, (int)args[1].num, (int)args[2].num));
    }
    if (as_strcasecmp(name, "TIME") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        double sec = args[0].num * 3600.0 + args[1].num * 60.0 + args[2].num;
        return fv_num(fmod(sec, 86400.0) / 86400.0);
    }
    if (as_strcasecmp(name, "YEAR") == 0 || as_strcasecmp(name, "MONTH") == 0 || as_strcasecmp(name, "DAY") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        int y, m, d;
        serial_to_ymd((long)args[0].num, &y, &m, &d);
        if (as_strcasecmp(name, "YEAR") == 0) return fv_num((double)y);
        if (as_strcasecmp(name, "MONTH") == 0) return fv_num((double)m);
        return fv_num((double)d);
    }
    if (as_strcasecmp(name, "HOUR") == 0 || as_strcasecmp(name, "MINUTE") == 0 || as_strcasecmp(name, "SECOND") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        double frac = args[0].num - floor(args[0].num);
        long tot = (long)floor(frac * 86400.0 + 0.5);
        if (as_strcasecmp(name, "HOUR") == 0) return fv_num((double)((tot / 3600) % 24));
        if (as_strcasecmp(name, "MINUTE") == 0) return fv_num((double)((tot / 60) % 60));
        return fv_num((double)(tot % 60));
    }
    if (as_strcasecmp(name, "WEEKDAY") == 0) {
        if (nargs < 1) return fv_err(AS_ERR_SYNTAX);
        /* Serial 1 = 1900-01-01 = Sunday -> 1 */
        int wd = (int)(((long)args[0].num - 1) % 7) + 1;
        if (wd < 1) wd += 7;
        return fv_num((double)wd);
    }
    if (as_strcasecmp(name, "DAYS") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        return fv_num(floor(args[0].num) - floor(args[1].num));
    }
    if (as_strcasecmp(name, "DATEDIF") == 0) {
        if (nargs < 3) return fv_err(AS_ERR_SYNTAX);
        int y1, m1, d1, y2, m2, d2;
        serial_to_ymd((long)args[0].num, &y1, &m1, &d1);
        serial_to_ymd((long)args[1].num, &y2, &m2, &d2);
        if (as_strcasecmp(args[2].str, "Y") == 0) {
            int dy = y2 - y1 - ((m2 < m1 || (m2 == m1 && d2 < d1)) ? 1 : 0);
            return fv_num((double)dy);
        }
        if (as_strcasecmp(args[2].str, "M") == 0) {
            int dm = (y2 - y1) * 12 + (m2 - m1) - (d2 < d1 ? 1 : 0);
            return fv_num((double)dm);
        }
        return fv_num(floor(args[1].num) - floor(args[0].num));
    }
    if (as_strcasecmp(name, "EDATE") == 0 || as_strcasecmp(name, "EOMONTH") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        int y, m, d;
        serial_to_ymd((long)args[0].num, &y, &m, &d);
        m += (int)args[1].num;
        while (m > 12) { m -= 12; y++; }
        while (m < 1)  { m += 12; y--; }
        int dm = days_in_month(y, m);
        if (as_strcasecmp(name, "EOMONTH") == 0) d = dm;
        else if (d > dm) d = dm;
        return fv_num((double)ymd_to_serial(y, m, d));
    }
    if (as_strcasecmp(name, "NETWORKDAYS") == 0) {
        if (nargs < 2) return fv_err(AS_ERR_SYNTAX);
        long s0 = (long)floor(args[0].num), s1 = (long)floor(args[1].num);
        int sign = 1;
        if (s1 < s0) { long t = s0; s0 = s1; s1 = t; sign = -1; }
        long cnt = 0;
        for (long d = s0; d <= s1 && (d - s0) < 100000; d++) {
            int wd = (int)((d - 1) % 7) + 1; /* 1=Sun, 7=Sat */
            if (wd != 1 && wd != 7) cnt++;
        }
        return fv_num((double)(cnt * sign));
    }

    return fv_err(AS_ERR_NAME);
}

/* ==================== Expression Parser (Excel + Lotus 1-2-3 + SuperCalc) ==================== */

static FVal parse_primary(FParser *fp)
{
    skip_ws(fp);
    if (*fp->p == '(') {
        fp->p++;
        FVal v = parse_expr(fp);
        skip_ws(fp);
        if (*fp->p == ')') fp->p++;
        return v;
    }
    if (*fp->p == '"') {
        fp->p++;
        char buf[512]; int n = 0;
        while (*fp->p && n < 511) {
            if (*fp->p == '"') {
                if (fp->p[1] == '"') { buf[n++] = '"'; fp->p += 2; continue; }
                fp->p++; break;
            }
            buf[n++] = *fp->p++;
        }
        buf[n] = '\0';
        return fv_str(buf);
    }
    if (isdigit((unsigned char)*fp->p) || (*fp->p == '.' && isdigit((unsigned char)fp->p[1]))) {
        char *ep = NULL;
        double v = strtod(fp->p, &ep);
        if (ep && ep != fp->p) {
            fp->p = ep;
            return fv_num(v);
        }
    }
    /* Lotus 1-2-3 @FUNCTION(...) prefix anywhere in expression */
    if (*fp->p == '@') fp->p++;

    /* Cell reference or single-cell Named Range */
    {
        RangeSpec rs;
        if (try_parse_range(fp, &rs) && !rs.is_range) {
            return read_cell_val(fp->wb, rs.sheet_idx, rs.c0, rs.r0);
        }
    }

    /* Identifier: function call (including dotted Excel names like STDEV.S) or TRUE/FALSE */
    if (isalpha((unsigned char)*fp->p) || *fp->p == '_') {
        char ident[64]; int n = 0;
        while ((isalnum((unsigned char)*fp->p) || *fp->p == '_' || *fp->p == '.') && n < 63) {
            ident[n++] = *fp->p++;
        }
        ident[n] = '\0';
        skip_ws(fp);
        if (*fp->p == '(') {
            fp->p++;
            return eval_function(fp, ident);
        }
        if (as_strcasecmp(ident, "TRUE") == 0) return fv_num(1.0);
        if (as_strcasecmp(ident, "FALSE") == 0) return fv_num(0.0);
        return fv_err(AS_ERR_NAME);
    }

    return fv_err(AS_ERR_SYNTAX);
}

static FVal parse_postfix(FParser *fp)
{
    FVal v = parse_primary(fp);
    skip_ws(fp);
    while (*fp->p == '%') {
        fp->p++;
        if (v.err == AS_ERR_NONE && !v.is_str) v.num /= 100.0;
        skip_ws(fp);
    }
    return v;
}

static FVal parse_unary(FParser *fp)
{
    skip_ws(fp);
    if (as_strncasecmp(fp->p, "#NOT#", 5) == 0) {
        fp->p += 5;
        FVal v = parse_unary(fp);
        if (v.err != AS_ERR_NONE) return v;
        return fv_num(v.num == 0.0 ? 1.0 : 0.0);
    }
    if (*fp->p == '+') { fp->p++; return parse_unary(fp); }
    if (*fp->p == '-') {
        fp->p++;
        FVal v = parse_unary(fp);
        if (v.err != AS_ERR_NONE) return v;
        if (v.is_str) return fv_err(AS_ERR_VALUE);
        return fv_num(-v.num);
    }
    return parse_postfix(fp);
}

static FVal parse_power(FParser *fp)
{
    FVal left = parse_unary(fp);
    skip_ws(fp);
    if (*fp->p == '^') {
        fp->p++;
        FVal right = parse_power(fp);
        if (left.err != AS_ERR_NONE) return left;
        if (right.err != AS_ERR_NONE) return right;
        return fv_num(pow(left.num, right.num));
    }
    return left;
}

static FVal parse_mul(FParser *fp)
{
    FVal left = parse_power(fp);
    for (;;) {
        skip_ws(fp);
        char op = *fp->p;
        if (op != '*' && op != '/') break;
        fp->p++;
        FVal right = parse_power(fp);
        if (left.err != AS_ERR_NONE) return left;
        if (right.err != AS_ERR_NONE) return right;
        if (op == '*') left = fv_num(left.num * right.num);
        else {
            if (fabs(right.num) < 1e-15) return fv_err(AS_ERR_DIV0);
            left = fv_num(left.num / right.num);
        }
    }
    return left;
}

static FVal parse_add(FParser *fp)
{
    FVal left = parse_mul(fp);
    for (;;) {
        skip_ws(fp);
        char op = *fp->p;
        if (op != '+' && op != '-') break;
        fp->p++;
        FVal right = parse_mul(fp);
        if (left.err != AS_ERR_NONE) return left;
        if (right.err != AS_ERR_NONE) return right;
        left = (op == '+') ? fv_num(left.num + right.num) : fv_num(left.num - right.num);
    }
    return left;
}

static FVal parse_concat(FParser *fp)
{
    FVal left = parse_add(fp);
    for (;;) {
        skip_ws(fp);
        if (*fp->p != '&') break;
        fp->p++;
        FVal right = parse_add(fp);
        if (left.err != AS_ERR_NONE) return left;
        if (right.err != AS_ERR_NONE) return right;
        char a[256], b[256], out[512];
        if (left.is_str) as_strlcpy(a, left.str, sizeof(a));
        else snprintf(a, sizeof(a), "%.10g", left.num);
        if (right.is_str) as_strlcpy(b, right.str, sizeof(b));
        else snprintf(b, sizeof(b), "%.10g", right.num);
        snprintf(out, sizeof(out), "%s%s", a, b);
        left = fv_str(out);
    }
    return left;
}

static FVal parse_cmp(FParser *fp)
{
    FVal left = parse_concat(fp);
    skip_ws(fp);
    int op = 0;
    if (fp->p[0] == '<' && fp->p[1] == '=') { op = 1; fp->p += 2; }
    else if (fp->p[0] == '>' && fp->p[1] == '=') { op = 2; fp->p += 2; }
    else if ((fp->p[0] == '<' && fp->p[1] == '>') || (fp->p[0] == '!' && fp->p[1] == '=')) { op = 3; fp->p += 2; }
    else if (fp->p[0] == '=') { op = 4; fp->p++; }
    else if (fp->p[0] == '<') { op = 5; fp->p++; }
    else if (fp->p[0] == '>') { op = 6; fp->p++; }
    if (op == 0) return left;

    FVal right = parse_concat(fp);
    if (left.err != AS_ERR_NONE) return left;
    if (right.err != AS_ERR_NONE) return right;

    int cmp = 0;
    if (left.is_str && right.is_str) cmp = as_strcasecmp(left.str, right.str);
    else {
        double d = left.num - right.num;
        cmp = (fabs(d) < 1e-12) ? 0 : (d < 0 ? -1 : 1);
    }
    int res = 0;
    switch (op) {
        case 1: res = (cmp <= 0); break;
        case 2: res = (cmp >= 0); break;
        case 3: res = (cmp != 0); break;
        case 4: res = (cmp == 0); break;
        case 5: res = (cmp < 0);  break;
        case 6: res = (cmp > 0);  break;
    }
    return fv_num(res ? 1.0 : 0.0);
}

/* Lotus 1-2-3 #AND# / #OR# infix logical operators */
static FVal parse_expr(FParser *fp)
{
    FVal left = parse_cmp(fp);
    for (;;) {
        skip_ws(fp);
        int is_and = (as_strncasecmp(fp->p, "#AND#", 5) == 0);
        int is_or  = (!is_and && as_strncasecmp(fp->p, "#OR#", 4) == 0);
        if (!is_and && !is_or) break;
        fp->p += is_and ? 5 : 4;
        FVal right = parse_cmp(fp);
        if (left.err != AS_ERR_NONE) return left;
        if (right.err != AS_ERR_NONE) return right;
        left = fv_num(is_and ? ((left.num != 0.0 && right.num != 0.0) ? 1.0 : 0.0)
                             : ((left.num != 0.0 || right.num != 0.0) ? 1.0 : 0.0));
    }
    return left;
}

static void eval_cell(AsWorkbook *wb, int sheet_idx, AsCell *c)
{
    if (!c || c->type != AS_CELL_FORMULA || !c->raw) return;
    if (c->eval_state == 2) return;
    if (c->eval_state == 1) { c->err = AS_ERR_CIRC; return; }
    c->eval_state = 1;
    FParser fp;
    fp.wb = wb;
    fp.sheet_idx = sheet_idx;
    fp.cur_col = c->col;
    fp.cur_row = c->row;
    fp.p = (c->raw[0] == '=') ? c->raw + 1 : c->raw;

    FVal v = parse_expr(&fp);
    free(c->cached_str);
    c->cached_str = NULL;
    c->is_str_res = 0;
    c->err = v.err;
    if (v.err == AS_ERR_NONE) {
        if (v.is_str) {
            c->is_str_res = 1;
            c->cached_str = as_strdup(v.str);
            c->num_val = 0.0;
        } else {
            c->num_val = v.num;
        }
    }
    c->eval_state = 2;
}

void as_wb_recalc(AsWorkbook *wb)
{
    if (!wb) return;
    for (int s = 0; s < wb->sheet_count; s++) {
        AsSheet *sh = wb->sheets[s];
        for (size_t i = 0; i < sh->bucket_count; i++)
            for (AsCell *c = sh->buckets[i]; c; c = c->next) c->eval_state = 0;
    }
    for (int s = 0; s < wb->sheet_count; s++) {
        AsSheet *sh = wb->sheets[s];
        for (size_t i = 0; i < sh->bucket_count; i++)
            for (AsCell *c = sh->buckets[i]; c; c = c->next)
                if (c->type == AS_CELL_FORMULA && c->eval_state == 0) eval_cell(wb, s, c);
    }
}
