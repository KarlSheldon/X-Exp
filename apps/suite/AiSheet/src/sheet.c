#include "aisheet.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Utility Helpers ==================== */

void as_strlcpy(char *dst, const char *src, size_t cap)
{
    size_t n;
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

int as_strcasecmp(const char *a, const char *b)
{
    if (!a) a = "";
    if (!b) b = "";
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++; b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

int as_strncasecmp(const char *a, const char *b, size_t n)
{
    if (!a) a = "";
    if (!b) b = "";
    while (n > 0 && *a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++; b++; n--;
    }
    if (n == 0) return 0;
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

char *as_strdup(const char *s)
{
    size_t n;
    char *p;
    if (!s) return NULL;
    n = strlen(s);
    p = (char *)malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n + 1);
    return p;
}

void as_col_to_name(uint32_t col, char *buf, size_t cap)
{
    char tmp[16];
    int len = 0;
    uint32_t v = col + 1;
    while (v > 0 && len < 15) {
        v--;
        tmp[len++] = (char)('A' + (v % 26));
        v /= 26;
    }
    if (cap == 0) return;
    if ((size_t)len >= cap) len = (int)cap - 1;
    for (int i = 0; i < len; i++) {
        buf[i] = tmp[len - 1 - i];
    }
    buf[len] = '\0';
}

int as_parse_cell_ref(const char *s, uint32_t *col, uint32_t *row, const char **endp)
{
    const char *p = s;
    uint32_t c = 0, r = 0;
    int col_digits = 0, row_digits = 0;
    if (!p) return 0;
    if (*p == '$') p++;
    while (isalpha((unsigned char)*p) && col_digits < 4) {
        c = c * 26U + (uint32_t)(toupper((unsigned char)*p) - 'A' + 1);
        p++;
        col_digits++;
    }
    if (col_digits == 0 || c == 0 || c > AS_MAX_COLS) return 0;
    if (*p == '$') p++;
    while (isdigit((unsigned char)*p) && row_digits < 8) {
        r = r * 10U + (uint32_t)(*p - '0');
        p++;
        row_digits++;
    }
    if (row_digits == 0 || r == 0 || r > AS_MAX_ROWS) return 0;
    if (col) *col = c - 1U;
    if (row) *row = r - 1U;
    if (endp) *endp = p;
    return 1;
}

size_t as_cell_mem_limit(void)
{
    size_t avail = as_plat_avail_mem();
    size_t lim = avail / 8U;
    if (lim > AS_MAX_CELL_BYTES) lim = AS_MAX_CELL_BYTES;
    if (lim < 1024U) lim = 1024U;
    return lim;
}

/* ==================== Style & Hash Table ==================== */

AsCellStyle as_default_style(void)
{
    AsCellStyle st;
    memset(&st, 0, sizeof(st));
    st.font_id   = 0;
    st.font_size = 11;
    st.flags     = 0;
    st.align     = AS_ALIGN_AUTO;
    st.num_fmt   = AS_NFMT_GENERAL;
    st.decimals  = 2;
    st.border    = 0;
    st.fg_argb   = 0xFF101820U;
    st.bg_argb   = 0x00000000U;
    return st;
}

static size_t cell_hash(uint32_t col, uint32_t row, size_t nbuckets)
{
    uint64_t k = ((uint64_t)row * 2654435761ULL) ^ ((uint64_t)col * 40503ULL);
    k ^= (k >> 16);
    return (size_t)(k & (nbuckets - 1U));
}

static void sheet_rehash(AsSheet *sh, size_t new_cap)
{
    AsCell **nb = (AsCell **)calloc(new_cap, sizeof(AsCell *));
    if (!nb) return;
    for (size_t i = 0; i < sh->bucket_count; i++) {
        AsCell *c = sh->buckets[i];
        while (c) {
            AsCell *nx = c->next;
            size_t h = cell_hash(c->col, c->row, new_cap);
            c->next = nb[h];
            nb[h] = c;
            c = nx;
        }
    }
    free(sh->buckets);
    sh->buckets = nb;
    sh->bucket_count = new_cap;
}

static void cell_free(AsCell *c)
{
    if (!c) return;
    free(c->raw);
    free(c->cached_str);
    free(c);
}

static void obj_free_payload(AsObject *o)
{
    if (!o) return;
    free(o->argb);
    o->argb = NULL;
    free(o->text);
    o->text = NULL;
    o->text_len = 0;
    o->text_cap = 0;
}

static AsSheet *sheet_create(const char *name)
{
    AsSheet *sh = (AsSheet *)calloc(1, sizeof(AsSheet));
    if (!sh) return NULL;
    as_strlcpy(sh->name, name ? name : "Sheet1", sizeof(sh->name));
    sh->bucket_count = 256;
    sh->buckets = (AsCell **)calloc(sh->bucket_count, sizeof(AsCell *));
    if (!sh->buckets) {
        free(sh);
        return NULL;
    }
    sh->next_obj_id = 1;
    return sh;
}

static void sheet_destroy(AsSheet *sh)
{
    if (!sh) return;
    for (size_t i = 0; i < sh->bucket_count; i++) {
        AsCell *c = sh->buckets[i];
        while (c) {
            AsCell *nx = c->next;
            cell_free(c);
            c = nx;
        }
    }
    free(sh->buckets);
    free(sh->col_widths);
    free(sh->row_heights);
    for (int i = 0; i < sh->obj_count; i++) {
        obj_free_payload(&sh->objects[i]);
    }
    free(sh->objects);
    free(sh);
}

/* ==================== Workbook Lifecycle ==================== */

static void clip_slot_free(AsClipSlot *sl)
{
    if (!sl) return;
    size_t n = (size_t)sl->cols * (size_t)sl->rows;
    if (sl->raws) { for (size_t i = 0; i < n; i++) free(sl->raws[i]); free(sl->raws); sl->raws = NULL; }
    if (sl->vals) { for (size_t i = 0; i < n; i++) free(sl->vals[i]); free(sl->vals); sl->vals = NULL; }
    free(sl->styles); sl->styles = NULL;
    sl->cols = sl->rows = 0;
}

static void wb_free_clip(AsWorkbook *wb)
{
    size_t n = (size_t)wb->clip_cols * (size_t)wb->clip_rows;
    if (wb->clip_raws) {
        for (size_t i = 0; i < n; i++) free(wb->clip_raws[i]);
        free(wb->clip_raws);
        wb->clip_raws = NULL;
    }
    if (wb->clip_vals) {
        for (size_t i = 0; i < n; i++) free(wb->clip_vals[i]);
        free(wb->clip_vals);
        wb->clip_vals = NULL;
    }
    free(wb->clip_styles);
    wb->clip_styles = NULL;
    wb->clip_cols = 0;
    wb->clip_rows = 0;
}

static void wb_clear_undo(AsWorkbook *wb)
{
    for (int i = 0; i < wb->undo_count; i++) {
        free(wb->undo_ring[i].old_raw);
        free(wb->undo_ring[i].new_raw);
        wb->undo_ring[i].old_raw = NULL;
        wb->undo_ring[i].new_raw = NULL;
    }
    wb->undo_count = 0;
    wb->undo_pos = 0;
}

AsWorkbook *as_wb_create(void)
{
    AsWorkbook *wb = (AsWorkbook *)calloc(1, sizeof(AsWorkbook));
    if (!wb) return NULL;
    wb->auto_calc = 1;
    wb->show_grid = 1;
    wb->show_formulas = 0;
    as_strlcpy(wb->currency_sym, "\xA3", sizeof(wb->currency_sym)); /* UK Pound sign (Latin-1 0xA3) */
    as_wb_add_sheet(wb, "Sheet1");
    as_wb_add_sheet(wb, "Sheet2");
    as_wb_add_sheet(wb, "Sheet3");
    wb->active_sheet = 0;
    wb->dirty = 0;
    return wb;
}

void as_wb_destroy(AsWorkbook *wb)
{
    if (!wb) return;
    for (int i = 0; i < wb->sheet_count; i++) {
        sheet_destroy(wb->sheets[i]);
    }
    wb_clear_undo(wb);
    wb_free_clip(wb);
    for (int i = 0; i < wb->clip_hist_count; i++) clip_slot_free(&wb->clip_hist[i]);
    wb->clip_hist_count = 0;
    free(wb);
}

AsSheet *as_wb_active(AsWorkbook *wb)
{
    if (!wb || wb->sheet_count <= 0) return NULL;
    if (wb->active_sheet < 0 || wb->active_sheet >= wb->sheet_count) wb->active_sheet = 0;
    return wb->sheets[wb->active_sheet];
}

int as_wb_add_sheet(AsWorkbook *wb, const char *name)
{
    char auto_name[48];
    if (!wb || wb->sheet_count >= AS_MAX_SHEETS) return -1;
    if (!name || !*name) {
        snprintf(auto_name, sizeof(auto_name), "Sheet%d", wb->sheet_count + 1);
        name = auto_name;
    }
    AsSheet *sh = sheet_create(name);
    if (!sh) return -1;
    wb->sheets[wb->sheet_count] = sh;
    wb->active_sheet = wb->sheet_count;
    wb->sheet_count++;
    wb->dirty = 1;
    return wb->active_sheet;
}

int as_wb_delete_sheet(AsWorkbook *wb, int idx)
{
    if (!wb || wb->sheet_count <= 1 || idx < 0 || idx >= wb->sheet_count) return 0;
    sheet_destroy(wb->sheets[idx]);
    for (int i = idx; i < wb->sheet_count - 1; i++) {
        wb->sheets[i] = wb->sheets[i + 1];
    }
    wb->sheet_count--;
    wb->sheets[wb->sheet_count] = NULL;
    if (wb->active_sheet >= wb->sheet_count) wb->active_sheet = wb->sheet_count - 1;
    wb_clear_undo(wb);
    wb->dirty = 1;
    return 1;
}

int as_wb_find_sheet(AsWorkbook *wb, const char *name)
{
    if (!wb || !name) return -1;
    for (int i = 0; i < wb->sheet_count; i++) {
        if (as_strcasecmp(wb->sheets[i]->name, name) == 0) return i;
    }
    return -1;
}

/* ==================== Cell Access & Editing ==================== */

AsCell *as_sheet_get(const AsSheet *sh, uint32_t col, uint32_t row)
{
    if (!sh || col >= AS_MAX_COLS || row >= AS_MAX_ROWS) return NULL;
    size_t h = cell_hash(col, row, sh->bucket_count);
    AsCell *c = sh->buckets[h];
    while (c) {
        if (c->col == col && c->row == row) return c;
        c = c->next;
    }
    return NULL;
}

AsCell *as_sheet_get_or_create(AsSheet *sh, uint32_t col, uint32_t row)
{
    if (!sh || col >= AS_MAX_COLS || row >= AS_MAX_ROWS) return NULL;
    AsCell *c = as_sheet_get(sh, col, row);
    if (c) return c;
    if ((sh->cell_count + 1U) * 10U > sh->bucket_count * 7U) {
        sheet_rehash(sh, sh->bucket_count * 2U);
    }
    c = (AsCell *)calloc(1, sizeof(AsCell));
    if (!c) return NULL;
    c->col = col;
    c->row = row;
    c->type = AS_CELL_EMPTY;
    c->style = as_default_style();
    size_t h = cell_hash(col, row, sh->bucket_count);
    c->next = sh->buckets[h];
    sh->buckets[h] = c;
    sh->cell_count++;
    if (col > sh->max_col) sh->max_col = col;
    if (row > sh->max_row) sh->max_row = row;
    return c;
}

static void wb_push_undo(AsWorkbook *wb, int sheet_idx, uint32_t col, uint32_t row,
                         const char *old_raw, AsCellStyle old_st,
                         const char *new_raw, AsCellStyle new_st)
{
    /* Discard redo tail */
    for (int i = wb->undo_pos; i < wb->undo_count; i++) {
        free(wb->undo_ring[i].old_raw);
        free(wb->undo_ring[i].new_raw);
        wb->undo_ring[i].old_raw = NULL;
        wb->undo_ring[i].new_raw = NULL;
    }
    wb->undo_count = wb->undo_pos;

    if (wb->undo_count >= AS_UNDO_MAX) {
        free(wb->undo_ring[0].old_raw);
        free(wb->undo_ring[0].new_raw);
        memmove(&wb->undo_ring[0], &wb->undo_ring[1],
                sizeof(AsUndoEntry) * (AS_UNDO_MAX - 1));
        wb->undo_count = AS_UNDO_MAX - 1;
        wb->undo_pos = wb->undo_count;
    }

    AsUndoEntry *e = &wb->undo_ring[wb->undo_count++];
    e->sheet_idx = sheet_idx;
    e->col = col;
    e->row = row;
    e->old_raw = old_raw ? as_strdup(old_raw) : NULL;
    e->old_style = old_st;
    e->new_raw = new_raw ? as_strdup(new_raw) : NULL;
    e->new_style = new_st;
    wb->undo_pos = wb->undo_count;
}

static void classify_cell_raw(AsCell *c)
{
    free(c->cached_str);
    c->cached_str = NULL;
    c->is_str_res = 0;
    c->err = AS_ERR_NONE;
    c->num_val = 0.0;

    if (!c->raw || c->raw[0] == '\0') {
        c->type = AS_CELL_EMPTY;
        return;
    }
    /* Formula: Excel '=', Lotus 1-2-3 '@' or '+' followed by cell/func/paren, or SuperCalc '(' */
    if (c->raw[0] == '=' || c->raw[0] == '@' ||
        (c->raw[0] == '+' && (isalpha((unsigned char)c->raw[1]) || c->raw[1] == '@' ||
                              c->raw[1] == '(' || c->raw[1] == '$'))) {
        c->type = AS_CELL_FORMULA;
        return;
    }
    /* Explicit text prefix (Lotus 1-2-3 / Excel leading apostrophe, caret, or quote) */
    if (c->raw[0] == '\'') {
        c->type = AS_CELL_TEXT;
        return;
    }
    /* Try numeric parse (including trailing '%' percentage literal) */
    {
        char *ep = NULL;
        const char *p = c->raw;
        while (*p == ' ' || *p == '\t') p++;
        if (*p != '\0') {
            double v = strtod(p, &ep);
            if (ep && ep != p) {
                int is_pct = 0;
                if (*ep == '%') { is_pct = 1; ep++; }
                while (*ep == ' ' || *ep == '\t') ep++;
                if (*ep == '\0' && isfinite(v)) {
                    c->type = AS_CELL_NUMBER;
                    c->num_val = is_pct ? (v / 100.0) : v;
                    if (is_pct && c->style.num_fmt == AS_NFMT_GENERAL) {
                        c->style.num_fmt = AS_NFMT_PERCENT;
                    }
                    return;
                }
            }
        }
    }
    c->type = AS_CELL_TEXT;
}

int as_sheet_set_cell(AsWorkbook *wb, int sheet_idx, uint32_t col, uint32_t row,
                      const char *raw, int record_undo)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return 0;
    if (col >= AS_MAX_COLS || row >= AS_MAX_ROWS) return 0;
    AsSheet *sh = wb->sheets[sheet_idx];
    AsCell *c = as_sheet_get_or_create(sh, col, row);
    if (!c) return 0;

    size_t max_bytes = as_cell_mem_limit();
    size_t len = raw ? strlen(raw) : 0;
    if (len > max_bytes) len = max_bytes;

    char *copy = NULL;
    if (len > 0) {
        copy = (char *)malloc(len + 1);
        if (!copy) return 0;
        memcpy(copy, raw, len);
        copy[len] = '\0';
    }

    if (record_undo) {
        wb_push_undo(wb, sheet_idx, col, row, c->raw, c->style, copy, c->style);
    }

    free(c->raw);
    c->raw = copy;
    c->raw_len = len;
    classify_cell_raw(c);
    wb->dirty = 1;
    if (wb->auto_calc) as_wb_recalc(wb);
    return 1;
}

void as_sheet_clear_cell(AsWorkbook *wb, int sheet_idx, uint32_t col, uint32_t row, int record_undo)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    AsCell *c = as_sheet_get(sh, col, row);
    if (!c) return;
    if (record_undo) {
        wb_push_undo(wb, sheet_idx, col, row, c->raw, c->style, NULL, c->style);
    }
    free(c->raw);
    c->raw = NULL;
    c->raw_len = 0;
    free(c->cached_str);
    c->cached_str = NULL;
    c->type = AS_CELL_EMPTY;
    c->err = AS_ERR_NONE;
    c->num_val = 0.0;
    c->is_str_res = 0;
    wb->dirty = 1;
    if (wb->auto_calc) as_wb_recalc(wb);
}

void as_sheet_set_style(AsWorkbook *wb, int sheet_idx, uint32_t col, uint32_t row, const AsCellStyle *st)
{
    if (!wb || !st || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    AsCell *c = as_sheet_get_or_create(sh, col, row);
    if (!c) return;
    c->style = *st;
    wb->dirty = 1;
}

int as_wb_undo(AsWorkbook *wb)
{
    if (!wb || wb->undo_pos <= 0) return 0;
    wb->undo_pos--;
    AsUndoEntry *e = &wb->undo_ring[wb->undo_pos];
    if (e->sheet_idx >= 0 && e->sheet_idx < wb->sheet_count) {
        AsSheet *sh = wb->sheets[e->sheet_idx];
        AsCell *c = as_sheet_get_or_create(sh, e->col, e->row);
        if (c) {
            free(c->raw);
            c->raw = e->old_raw ? as_strdup(e->old_raw) : NULL;
            c->raw_len = c->raw ? strlen(c->raw) : 0;
            c->style = e->old_style;
            classify_cell_raw(c);
            wb->active_sheet = e->sheet_idx;
            sh->cur_col = e->col;
            sh->cur_row = e->row;
            sh->sel_c0 = sh->sel_c1 = e->col;
            sh->sel_r0 = sh->sel_r1 = e->row;
        }
    }
    as_wb_recalc(wb);
    return 1;
}

int as_wb_redo(AsWorkbook *wb)
{
    if (!wb || wb->undo_pos >= wb->undo_count) return 0;
    AsUndoEntry *e = &wb->undo_ring[wb->undo_pos++];
    if (e->sheet_idx >= 0 && e->sheet_idx < wb->sheet_count) {
        AsSheet *sh = wb->sheets[e->sheet_idx];
        AsCell *c = as_sheet_get_or_create(sh, e->col, e->row);
        if (c) {
            free(c->raw);
            c->raw = e->new_raw ? as_strdup(e->new_raw) : NULL;
            c->raw_len = c->raw ? strlen(c->raw) : 0;
            c->style = e->new_style;
            classify_cell_raw(c);
            wb->active_sheet = e->sheet_idx;
            sh->cur_col = e->col;
            sh->cur_row = e->row;
            sh->sel_c0 = sh->sel_c1 = e->col;
            sh->sel_r0 = sh->sel_r1 = e->row;
        }
    }
    as_wb_recalc(wb);
    return 1;
}

/* ==================== Column Widths & Row Heights ==================== */

int as_sheet_col_width(const AsSheet *sh, uint32_t col)
{
    if (!sh) return AS_DEFAULT_COL_W;
    for (size_t i = 0; i < sh->col_w_count; i++) {
        if (sh->col_widths[i].index == col) return sh->col_widths[i].size;
    }
    return AS_DEFAULT_COL_W;
}

void as_sheet_set_col_width(AsSheet *sh, uint32_t col, int width)
{
    if (!sh || col >= AS_MAX_COLS) return;
    if (width < AS_MIN_COL_W) width = AS_MIN_COL_W;
    if (width > AS_MAX_COL_W) width = AS_MAX_COL_W;
    for (size_t i = 0; i < sh->col_w_count; i++) {
        if (sh->col_widths[i].index == col) {
            sh->col_widths[i].size = (int16_t)width;
            return;
        }
    }
    if (sh->col_w_count >= sh->col_w_cap) {
        size_t nc = sh->col_w_cap ? sh->col_w_cap * 2 : 32;
        AsDimOverride *np = (AsDimOverride *)realloc(sh->col_widths, nc * sizeof(AsDimOverride));
        if (!np) return;
        sh->col_widths = np;
        sh->col_w_cap = nc;
    }
    sh->col_widths[sh->col_w_count].index = col;
    sh->col_widths[sh->col_w_count].size = (int16_t)width;
    sh->col_w_count++;
}

int as_sheet_row_height(const AsSheet *sh, uint32_t row)
{
    if (!sh) return AS_DEFAULT_ROW_H;
    for (size_t i = 0; i < sh->row_h_count; i++) {
        if (sh->row_heights[i].index == row) return sh->row_heights[i].size;
    }
    return AS_DEFAULT_ROW_H;
}

void as_sheet_set_row_height(AsSheet *sh, uint32_t row, int height)
{
    if (!sh || row >= AS_MAX_ROWS) return;
    if (height < AS_MIN_ROW_H) height = AS_MIN_ROW_H;
    if (height > AS_MAX_ROW_H) height = AS_MAX_ROW_H;
    for (size_t i = 0; i < sh->row_h_count; i++) {
        if (sh->row_heights[i].index == row) {
            sh->row_heights[i].size = (int16_t)height;
            return;
        }
    }
    if (sh->row_h_count >= sh->row_h_cap) {
        size_t nc = sh->row_h_cap ? sh->row_h_cap * 2 : 32;
        AsDimOverride *np = (AsDimOverride *)realloc(sh->row_heights, nc * sizeof(AsDimOverride));
        if (!np) return;
        sh->row_heights = np;
        sh->row_h_cap = nc;
    }
    sh->row_heights[sh->row_h_count].index = row;
    sh->row_heights[sh->row_h_count].size = (int16_t)height;
    sh->row_h_count++;
}

/* ==================== Number Formatting ==================== */

static void fmt_with_commas(double val, int dec, char *out, size_t cap)
{
    char raw[64];
    int neg = val < 0.0;
    if (neg) val = -val;
    snprintf(raw, sizeof(raw), "%.*f", dec, val);
    char *dot = strchr(raw, '.');
    size_t int_len = dot ? (size_t)(dot - raw) : strlen(raw);
    char tmp[80];
    size_t o = 0;
    if (neg && o + 1 < sizeof(tmp)) tmp[o++] = '-';
    for (size_t i = 0; i < int_len && o + 2 < sizeof(tmp); i++) {
        if (i > 0 && ((int_len - i) % 3 == 0)) tmp[o++] = ',';
        tmp[o++] = raw[i];
    }
    if (dot) {
        while (*dot && o + 1 < sizeof(tmp)) tmp[o++] = *dot++;
    }
    tmp[o] = '\0';
    as_strlcpy(out, tmp, cap);
}

void as_sheet_format_cell(const AsWorkbook *wb, const AsCell *c, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!c || c->type == AS_CELL_EMPTY) return;

    if (wb && wb->show_formulas && c->raw && c->type == AS_CELL_FORMULA) {
        as_strlcpy(out, c->raw, cap);
        return;
    }
    if (c->type == AS_CELL_ERROR || c->err != AS_ERR_NONE) {
        as_strlcpy(out, as_err_string(c->err), cap);
        return;
    }
    if (c->type == AS_CELL_TEXT) {
        if (c->raw) {
            const char *s = (c->raw[0] == '\'') ? c->raw + 1 : c->raw;
            as_strlcpy(out, s, cap);
        }
        return;
    }
    if (c->type == AS_CELL_FORMULA && c->is_str_res) {
        as_strlcpy(out, c->cached_str ? c->cached_str : "", cap);
        return;
    }

    double v = c->num_val;
    int dec = c->style.decimals;
    if (dec > 6) dec = 6;
    const char *cur = (wb && wb->currency_sym[0]) ? wb->currency_sym : "$";

    switch (c->style.num_fmt) {
        case AS_NFMT_FIXED:
            snprintf(out, cap, "%.*f", dec, v);
            break;
        case AS_NFMT_CURRENCY: {
            char num[64];
            fmt_with_commas(fabs(v), dec, num, sizeof(num));
            if (v < 0.0) snprintf(out, cap, "-%s%s", cur, num);
            else snprintf(out, cap, "%s%s", cur, num);
            break;
        }
        case AS_NFMT_PERCENT:
            snprintf(out, cap, "%.*f%%", dec, v * 100.0);
            break;
        case AS_NFMT_SCIENTIFIC:
            snprintf(out, cap, "%.*E", dec, v);
            break;
        case AS_NFMT_COMMA:
            fmt_with_commas(v, dec, out, cap);
            break;
        case AS_NFMT_DATE: {
            /* Excel serial date: days since 1900-01-01 (simplified) */
            long days = (long)v;
            int y = 1900 + (int)(days / 365);
            int rem = (int)(days % 365);
            if (rem < 0) rem = 0;
            int m = (rem / 30) + 1; if (m > 12) m = 12;
            int d = (rem % 30) + 1; if (d > 31) d = 31;
            snprintf(out, cap, "%04d-%02d-%02d", y, m, d);
            break;
        }
        case AS_NFMT_GENERAL:
        default:
            if (fabs(v - floor(v + 0.5)) < 1e-9 && fabs(v) < 1e12) {
                snprintf(out, cap, "%.0f", v);
            } else {
                snprintf(out, cap, "%.10g", v);
            }
            break;
    }
}

void as_sheet_selection_norm(const AsSheet *sh, uint32_t *c0, uint32_t *r0, uint32_t *c1, uint32_t *r1)
{
    uint32_t a = sh->sel_c0, b = sh->sel_c1;
    uint32_t x = sh->sel_r0, y = sh->sel_r1;
    if (a > b) { uint32_t t = a; a = b; b = t; }
    if (x > y) { uint32_t t = x; x = y; y = t; }
    if (c0) *c0 = a;
    if (r0) *r0 = x;
    if (c1) *c1 = b;
    if (r1) *r1 = y;
}

/* ==================== Row/Column Insert & Delete ==================== */

static void sheet_rebuild_hash(AsSheet *sh, AsCell *list)
{
    memset(sh->buckets, 0, sh->bucket_count * sizeof(AsCell *));
    sh->cell_count = 0;
    sh->max_col = 0;
    sh->max_row = 0;
    while (list) {
        AsCell *nx = list->next;
        size_t h = cell_hash(list->col, list->row, sh->bucket_count);
        list->next = sh->buckets[h];
        sh->buckets[h] = list;
        sh->cell_count++;
        if (list->col > sh->max_col) sh->max_col = list->col;
        if (list->row > sh->max_row) sh->max_row = list->row;
        list = nx;
    }
}

void as_sheet_insert_row(AsWorkbook *wb, int sheet_idx, uint32_t at_row)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    AsCell *all = NULL;
    for (size_t i = 0; i < sh->bucket_count; i++) {
        AsCell *c = sh->buckets[i];
        while (c) {
            AsCell *nx = c->next;
            if (c->row >= at_row && c->row + 1 < AS_MAX_ROWS) c->row++;
            c->next = all;
            all = c;
            c = nx;
        }
    }
    sheet_rebuild_hash(sh, all);
    wb->dirty = 1;
    if (wb->auto_calc) as_wb_recalc(wb);
}

void as_sheet_delete_row(AsWorkbook *wb, int sheet_idx, uint32_t at_row)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    AsCell *all = NULL;
    for (size_t i = 0; i < sh->bucket_count; i++) {
        AsCell *c = sh->buckets[i];
        while (c) {
            AsCell *nx = c->next;
            if (c->row == at_row) {
                cell_free(c);
            } else {
                if (c->row > at_row) c->row--;
                c->next = all;
                all = c;
            }
            c = nx;
        }
    }
    sheet_rebuild_hash(sh, all);
    wb->dirty = 1;
    if (wb->auto_calc) as_wb_recalc(wb);
}

void as_sheet_insert_col(AsWorkbook *wb, int sheet_idx, uint32_t at_col)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    AsCell *all = NULL;
    for (size_t i = 0; i < sh->bucket_count; i++) {
        AsCell *c = sh->buckets[i];
        while (c) {
            AsCell *nx = c->next;
            if (c->col >= at_col && c->col + 1 < AS_MAX_COLS) c->col++;
            c->next = all;
            all = c;
            c = nx;
        }
    }
    sheet_rebuild_hash(sh, all);
    wb->dirty = 1;
    if (wb->auto_calc) as_wb_recalc(wb);
}

void as_sheet_delete_col(AsWorkbook *wb, int sheet_idx, uint32_t at_col)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    AsCell *all = NULL;
    for (size_t i = 0; i < sh->bucket_count; i++) {
        AsCell *c = sh->buckets[i];
        while (c) {
            AsCell *nx = c->next;
            if (c->col == at_col) {
                cell_free(c);
            } else {
                if (c->col > at_col) c->col--;
                c->next = all;
                all = c;
            }
            c = nx;
        }
    }
    sheet_rebuild_hash(sh, all);
    wb->dirty = 1;
    if (wb->auto_calc) as_wb_recalc(wb);
}

/* ==================== Sort Selection ==================== */

typedef struct SortRow {
    uint32_t orig_row;
    int      is_num;
    double   num;
    char     key[128];
} SortRow;

static int g_sort_asc = 1;
static int sort_row_cmp(const void *a, const void *b)
{
    const SortRow *ra = (const SortRow *)a;
    const SortRow *rb = (const SortRow *)b;
    int cmp = 0;
    if (ra->is_num && rb->is_num) {
        if (ra->num < rb->num) cmp = -1;
        else if (ra->num > rb->num) cmp = 1;
    } else if (ra->is_num != rb->is_num) {
        cmp = ra->is_num ? -1 : 1;
    } else {
        cmp = as_strcasecmp(ra->key, rb->key);
    }
    return g_sort_asc ? cmp : -cmp;
}

void as_sheet_sort_selection(AsWorkbook *wb, int sheet_idx, int ascending)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    uint32_t c0, r0, c1, r1;
    as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    if (r1 <= r0 || r1 - r0 > 10000U) return;

    uint32_t nrows = r1 - r0 + 1U;
    uint32_t ncols = c1 - c0 + 1U;
    SortRow *rows = (SortRow *)calloc(nrows, sizeof(SortRow));
    char **snap_raw = (char **)calloc((size_t)nrows * ncols, sizeof(char *));
    AsCellStyle *snap_st = (AsCellStyle *)calloc((size_t)nrows * ncols, sizeof(AsCellStyle));
    if (!rows || !snap_raw || !snap_st) {
        free(rows); free(snap_raw); free(snap_st);
        return;
    }

    for (uint32_t i = 0; i < nrows; i++) {
        uint32_t r = r0 + i;
        rows[i].orig_row = i;
        AsCell *kc = as_sheet_get(sh, c0, r);
        if (kc && (kc->type == AS_CELL_NUMBER || (kc->type == AS_CELL_FORMULA && !kc->is_str_res))) {
            rows[i].is_num = 1;
            rows[i].num = kc->num_val;
        } else if (kc) {
            as_sheet_format_cell(wb, kc, rows[i].key, sizeof(rows[i].key));
        }
        for (uint32_t j = 0; j < ncols; j++) {
            AsCell *c = as_sheet_get(sh, c0 + j, r);
            size_t idx = (size_t)i * ncols + j;
            if (c) {
                snap_raw[idx] = c->raw ? as_strdup(c->raw) : NULL;
                snap_st[idx] = c->style;
            } else {
                snap_st[idx] = as_default_style();
            }
        }
    }

    g_sort_asc = ascending ? 1 : 0;
    qsort(rows, nrows, sizeof(SortRow), sort_row_cmp);

    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    for (uint32_t i = 0; i < nrows; i++) {
        uint32_t src_i = rows[i].orig_row;
        for (uint32_t j = 0; j < ncols; j++) {
            size_t idx = (size_t)src_i * ncols + j;
            if (snap_raw[idx]) {
                as_sheet_set_cell(wb, sheet_idx, c0 + j, r0 + i, snap_raw[idx], 0);
                as_sheet_set_style(wb, sheet_idx, c0 + j, r0 + i, &snap_st[idx]);
            } else {
                as_sheet_clear_cell(wb, sheet_idx, c0 + j, r0 + i, 0);
            }
        }
    }
    wb->auto_calc = saved_auto;
    if (wb->auto_calc) as_wb_recalc(wb);

    for (size_t k = 0; k < (size_t)nrows * ncols; k++) free(snap_raw[k]);
    free(snap_raw);
    free(snap_st);
    free(rows);
}

/* ==================== Enhanced Copy / Paste & 8-Slot History ==================== */

static void wb_push_clip_history(AsWorkbook *wb, uint32_t c0, uint32_t r0, uint32_t nc, uint32_t nr)
{
    size_t n = (size_t)nc * (size_t)nr;
    if (n == 0 || n > 4096) return;

    /* Shift history down (index 0 = most recent) */
    if (wb->clip_hist_count >= AS_CLIP_HIST_MAX) {
        clip_slot_free(&wb->clip_hist[AS_CLIP_HIST_MAX - 1]);
        wb->clip_hist_count = AS_CLIP_HIST_MAX - 1;
    }
    if (wb->clip_hist_count > 0) {
        memmove(&wb->clip_hist[1], &wb->clip_hist[0],
                sizeof(AsClipSlot) * (size_t)wb->clip_hist_count);
    }
    AsClipSlot *sl = &wb->clip_hist[0];
    memset(sl, 0, sizeof(*sl));
    sl->src_c0 = c0; sl->src_r0 = r0;
    sl->cols = nc; sl->rows = nr;
    sl->raws = (char **)calloc(n, sizeof(char *));
    sl->vals = (char **)calloc(n, sizeof(char *));
    sl->styles = (AsCellStyle *)calloc(n, sizeof(AsCellStyle));
    if (!sl->raws || !sl->vals || !sl->styles) {
        clip_slot_free(sl);
        return;
    }
    for (size_t i = 0; i < n; i++) {
        sl->raws[i] = wb->clip_raws[i] ? as_strdup(wb->clip_raws[i]) : NULL;
        sl->vals[i] = wb->clip_vals[i] ? as_strdup(wb->clip_vals[i]) : NULL;
        sl->styles[i] = wb->clip_styles[i];
    }
    char n0[16], n1[16];
    as_col_to_name(c0, n0, sizeof(n0));
    as_col_to_name(c0 + nc - 1U, n1, sizeof(n1));
    const char *pv = (sl->vals[0] && sl->vals[0][0]) ? sl->vals[0] : "(empty)";
    snprintf(sl->label, sizeof(sl->label), "%s%u:%s%u (%ux%u) %.22s",
             n0, (unsigned)(r0 + 1U), n1, (unsigned)(r0 + nr),
             (unsigned)nr, (unsigned)nc, pv);
    wb->clip_hist_count++;
}

int as_wb_clip_history_select(AsWorkbook *wb, int hist_idx)
{
    if (!wb || hist_idx < 0 || hist_idx >= wb->clip_hist_count) return 0;
    AsClipSlot *sl = &wb->clip_hist[hist_idx];
    size_t n = (size_t)sl->cols * (size_t)sl->rows;
    if (n == 0) return 0;

    wb_free_clip(wb);
    wb->clip_src_c0 = sl->src_c0;
    wb->clip_src_r0 = sl->src_r0;
    wb->clip_cols = sl->cols;
    wb->clip_rows = sl->rows;
    wb->clip_raws = (char **)calloc(n, sizeof(char *));
    wb->clip_vals = (char **)calloc(n, sizeof(char *));
    wb->clip_styles = (AsCellStyle *)calloc(n, sizeof(AsCellStyle));
    if (!wb->clip_raws || !wb->clip_vals || !wb->clip_styles) { wb_free_clip(wb); return 0; }
    for (size_t i = 0; i < n; i++) {
        wb->clip_raws[i] = sl->raws[i] ? as_strdup(sl->raws[i]) : NULL;
        wb->clip_vals[i] = sl->vals[i] ? as_strdup(sl->vals[i]) : NULL;
        wb->clip_styles[i] = sl->styles[i];
    }
    return 1;
}

void as_sheet_copy_selection(AsWorkbook *wb, int sheet_idx, char **tsv_out)
{
    if (tsv_out) *tsv_out = NULL;
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    uint32_t c0, r0, c1, r1;
    as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    uint32_t nc = c1 - c0 + 1U;
    uint32_t nr = r1 - r0 + 1U;
    if ((uint64_t)nc * nr > 65536ULL) return;

    wb_free_clip(wb);
    wb->clip_src_c0 = c0;
    wb->clip_src_r0 = r0;
    wb->clip_cols = nc;
    wb->clip_rows = nr;
    wb->clip_raws = (char **)calloc((size_t)nc * nr, sizeof(char *));
    wb->clip_vals = (char **)calloc((size_t)nc * nr, sizeof(char *));
    wb->clip_styles = (AsCellStyle *)calloc((size_t)nc * nr, sizeof(AsCellStyle));
    if (!wb->clip_raws || !wb->clip_vals || !wb->clip_styles) { wb_free_clip(wb); return; }

    size_t tsv_cap = 256, tsv_len = 0;
    char *tsv = tsv_out ? (char *)malloc(tsv_cap) : NULL;
    if (tsv) tsv[0] = '\0';

    for (uint32_t r = 0; r < nr; r++) {
        for (uint32_t c = 0; c < nc; c++) {
            size_t idx = (size_t)r * nc + c;
            AsCell *cell = as_sheet_get(sh, c0 + c, r0 + r);
            char fmt[512];
            as_sheet_format_cell(wb, cell, fmt, sizeof(fmt));
            if (cell) {
                wb->clip_raws[idx] = cell->raw ? as_strdup(cell->raw) : NULL;
                if (cell->type == AS_CELL_NUMBER || (cell->type == AS_CELL_FORMULA && !cell->is_str_res && cell->err == AS_ERR_NONE)) {
                    char nv[64]; snprintf(nv, sizeof(nv), "%.12g", cell->num_val);
                    wb->clip_vals[idx] = as_strdup(nv);
                } else {
                    wb->clip_vals[idx] = fmt[0] ? as_strdup(fmt) : NULL;
                }
                wb->clip_styles[idx] = cell->style;
            } else {
                wb->clip_styles[idx] = as_default_style();
            }
            if (tsv) {
                size_t fl = strlen(fmt);
                while (tsv_len + fl + 4 >= tsv_cap) {
                    tsv_cap *= 2;
                    char *nt = (char *)realloc(tsv, tsv_cap);
                    if (!nt) { free(tsv); tsv = NULL; break; }
                    tsv = nt;
                }
                if (tsv) {
                    memcpy(tsv + tsv_len, fmt, fl);
                    tsv_len += fl;
                    if (c + 1 < nc) tsv[tsv_len++] = '\t';
                    else if (r + 1 < nr) tsv[tsv_len++] = '\n';
                    tsv[tsv_len] = '\0';
                }
            }
        }
    }
    wb_push_clip_history(wb, c0, r0, nc, nr);
    if (tsv_out) *tsv_out = tsv;
}

void as_sheet_copy_csv(AsWorkbook *wb, int sheet_idx, char **csv_out)
{
    if (csv_out) *csv_out = NULL;
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !csv_out) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    uint32_t c0, r0, c1, r1;
    as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    size_t cap = 256, len = 0;
    char *out = (char *)malloc(cap);
    if (!out) return;
    out[0] = '\0';
    for (uint32_t r = r0; r <= r1; r++) {
        for (uint32_t c = c0; c <= c1; c++) {
            char fmt[512];
            as_sheet_format_cell(wb, as_sheet_get(sh, c, r), fmt, sizeof(fmt));
            int need_q = (strchr(fmt, ',') != NULL || strchr(fmt, '"') != NULL || strchr(fmt, '\n') != NULL);
            size_t fl = strlen(fmt);
            while (len + fl * 2 + 8 >= cap) {
                cap *= 2;
                char *no = (char *)realloc(out, cap);
                if (!no) { free(out); return; }
                out = no;
            }
            if (need_q) out[len++] = '"';
            for (size_t i = 0; i < fl; i++) {
                if (fmt[i] == '"' && need_q) out[len++] = '"';
                out[len++] = fmt[i];
            }
            if (need_q) out[len++] = '"';
            if (c < c1) out[len++] = ',';
            else if (r < r1) out[len++] = '\n';
            out[len] = '\0';
        }
    }
    *csv_out = out;
}

void as_sheet_paste_special(AsWorkbook *wb, int sheet_idx, uint32_t dst_c, uint32_t dst_r, int paste_mode)
{
    if (!wb || !wb->clip_raws || wb->clip_cols == 0 || wb->clip_rows == 0) return;
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    int dcol = (int)dst_c - (int)wb->clip_src_c0;
    int drow = (int)dst_r - (int)wb->clip_src_r0;

    for (uint32_t r = 0; r < wb->clip_rows; r++) {
        for (uint32_t c = 0; c < wb->clip_cols; c++) {
            size_t idx = (size_t)r * wb->clip_cols + c;
            uint32_t tc = (paste_mode == AS_PASTE_TRANSPOSE) ? (dst_c + r) : (dst_c + c);
            uint32_t tr = (paste_mode == AS_PASTE_TRANSPOSE) ? (dst_r + c) : (dst_r + r);
            if (tc >= AS_MAX_COLS || tr >= AS_MAX_ROWS) continue;

            if (paste_mode == AS_PASTE_FORMATS) {
                as_sheet_set_style(wb, sheet_idx, tc, tr, &wb->clip_styles[idx]);
                continue;
            }
            if (paste_mode == AS_PASTE_VALUES) {
                const char *val = (wb->clip_vals && wb->clip_vals[idx]) ? wb->clip_vals[idx] : NULL;
                if (val && val[0]) as_sheet_set_cell(wb, sheet_idx, tc, tr, val, 1);
                else as_sheet_clear_cell(wb, sheet_idx, tc, tr, 1);
                continue;
            }

            const char *raw = wb->clip_raws[idx];
            if (raw && raw[0]) {
                int is_formula = (raw[0] == '=' || raw[0] == '@' ||
                                  (raw[0] == '+' && (isalpha((unsigned char)raw[1]) || raw[1] == '@' || raw[1] == '(' || raw[1] == '$')));
                if (is_formula && paste_mode != AS_PASTE_TRANSPOSE && (dcol != 0 || drow != 0)) {
                    char shifted[1024];
                    as_formula_shift_refs(raw, dcol, drow, shifted, sizeof(shifted));
                    as_sheet_set_cell(wb, sheet_idx, tc, tr, shifted, 1);
                } else {
                    as_sheet_set_cell(wb, sheet_idx, tc, tr, raw, 1);
                }
                if (paste_mode == AS_PASTE_ALL || paste_mode == AS_PASTE_TRANSPOSE) {
                    as_sheet_set_style(wb, sheet_idx, tc, tr, &wb->clip_styles[idx]);
                }
            } else {
                as_sheet_clear_cell(wb, sheet_idx, tc, tr, 1);
            }
        }
    }
    wb->auto_calc = saved_auto;
    if (wb->auto_calc) as_wb_recalc(wb);
}

void as_sheet_paste_internal(AsWorkbook *wb, int sheet_idx, uint32_t dst_c, uint32_t dst_r, int values_only)
{
    as_sheet_paste_special(wb, sheet_idx, dst_c, dst_r, values_only ? AS_PASTE_VALUES : AS_PASTE_ALL);
}

void as_sheet_paste_tsv(AsWorkbook *wb, int sheet_idx, uint32_t dst_c, uint32_t dst_r, const char *tsv)
{
    if (!wb || !tsv) return;
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    uint32_t r = dst_r, c = dst_c;
    const char *p = tsv;
    size_t cap = 256;
    char *buf = (char *)malloc(cap);
    if (!buf) { wb->auto_calc = saved_auto; return; }
    size_t len = 0;

    while (*p) {
        if (*p == '\r') { p++; continue; }
        if (*p == '\t' || *p == '\n') {
            buf[len] = '\0';
            if (len > 0) as_sheet_set_cell(wb, sheet_idx, c, r, buf, 1);
            len = 0;
            if (*p == '\t') c++;
            else { r++; c = dst_c; }
            p++;
            continue;
        }
        if (len + 2 >= cap) {
            cap *= 2;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) break;
            buf = nb;
        }
        buf[len++] = *p++;
    }
    if (len > 0) {
        buf[len] = '\0';
        as_sheet_set_cell(wb, sheet_idx, c, r, buf, 1);
    }
    free(buf);
    wb->auto_calc = saved_auto;
    if (wb->auto_calc) as_wb_recalc(wb);
}

/* Auto-detect TSV vs RFC 4180 CSV when pasting external text from Amiga Clipboard */
void as_sheet_paste_delimited(AsWorkbook *wb, int sheet_idx, uint32_t dst_c, uint32_t dst_r, const char *text)
{
    if (!wb || !text || !*text) return;
    if (strchr(text, '\t') != NULL || strchr(text, ',') == NULL) {
        as_sheet_paste_tsv(wb, sheet_idx, dst_c, dst_r, text);
        return;
    }
    /* Parse RFC 4180 CSV into grid */
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    uint32_t r = dst_r, c = dst_c;
    size_t cap = 256, len = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) { wb->auto_calc = saved_auto; return; }
    int in_q = 0;
    for (const char *p = text; *p; p++) {
        if (in_q) {
            if (*p == '"') {
                if (p[1] == '"') {
                    if (len + 2 >= cap) { cap *= 2; char *nb = (char *)realloc(buf, cap); if (nb) buf = nb; }
                    if (len + 1 < cap) buf[len++] = '"';
                    p++;
                } else in_q = 0;
            } else {
                if (len + 2 >= cap) { cap *= 2; char *nb = (char *)realloc(buf, cap); if (nb) buf = nb; }
                if (len + 1 < cap) buf[len++] = *p;
            }
        } else {
            if (*p == '"' && len == 0) { in_q = 1; }
            else if (*p == '\r') continue;
            else if (*p == ',' || *p == '\n') {
                buf[len] = '\0';
                if (len > 0) as_sheet_set_cell(wb, sheet_idx, c, r, buf, 1);
                len = 0;
                if (*p == ',') c++;
                else { r++; c = dst_c; }
            } else {
                if (len + 2 >= cap) { cap *= 2; char *nb = (char *)realloc(buf, cap); if (nb) buf = nb; }
                if (len + 1 < cap) buf[len++] = *p;
            }
        }
    }
    if (len > 0) { buf[len] = '\0'; as_sheet_set_cell(wb, sheet_idx, c, r, buf, 1); }
    free(buf);
    wb->auto_calc = saved_auto;
    if (wb->auto_calc) as_wb_recalc(wb);
}

/* ==================== Embedded Sheet Objects ==================== */

static AsObject *sheet_alloc_obj(AsSheet *sh)
{
    if (!sh) return NULL;
    if (sh->obj_count >= sh->obj_cap) {
        int nc = sh->obj_cap ? sh->obj_cap * 2 : 8;
        AsObject *np = (AsObject *)realloc(sh->objects, (size_t)nc * sizeof(AsObject));
        if (!np) return NULL;
        sh->objects = np;
        sh->obj_cap = nc;
    }
    AsObject *o = &sh->objects[sh->obj_count++];
    memset(o, 0, sizeof(*o));
    o->id = sh->next_obj_id++;
    o->z_order = sh->obj_count;
    return o;
}

int as_sheet_add_image(AsSheet *sh, const uint32_t *argb, int iw, int ih,
                       int x, int y, int w, int h, const char *src_path)
{
    if (!sh || !argb || iw <= 0 || ih <= 0) return -1;
    AsObject *o = sheet_alloc_obj(sh);
    if (!o) return -1;
    size_t nbytes = (size_t)iw * (size_t)ih * sizeof(uint32_t);
    o->argb = (uint32_t *)malloc(nbytes);
    if (!o->argb) { sh->obj_count--; return -1; }
    memcpy(o->argb, argb, nbytes);
    o->type = AS_OBJ_IMAGE;
    o->img_w = iw;
    o->img_h = ih;
    o->x = x;
    o->y = y;
    o->w = (w > 0) ? w : iw;
    o->h = (h > 0) ? h : ih;
    if (src_path) as_strlcpy(o->src_path, src_path, sizeof(o->src_path));
    return o->id;
}

int as_sheet_add_textblock(AsSheet *sh, const char *text, int x, int y, int w, int h)
{
    if (!sh) return -1;
    AsObject *o = sheet_alloc_obj(sh);
    if (!o) return -1;
    o->type = AS_OBJ_TEXTBLOCK;
    o->x = x;
    o->y = y;
    o->w = (w > 40) ? w : 220;
    o->h = (h > 24) ? h : 90;
    o->font_id = 0;
    o->font_size = 12;
    o->style_flags = 0;
    o->fg_argb = 0xFF101820U;
    o->bg_argb = 0xFFFFFCE8U;
    o->border_argb = 0xFF335588U;
    o->has_border = 1;
    o->has_bg = 1;
    as_sheet_obj_set_text(o, text ? text : "Editable Text Block");
    return o->id;
}

int as_sheet_add_chart(AsSheet *sh, int kind, uint32_t c0, uint32_t r0,
                       uint32_t c1, uint32_t r1, const char *title, int x, int y, int w, int h)
{
    if (!sh) return -1;
    AsObject *o = sheet_alloc_obj(sh);
    if (!o) return -1;
    o->type = AS_OBJ_CHART;
    o->chart_kind = kind;
    o->c0 = c0; o->r0 = r0; o->c1 = c1; o->r1 = r1;
    o->x = x; o->y = y;
    o->w = (w > 80) ? w : 300;
    o->h = (h > 60) ? h : 180;
    as_strlcpy(o->chart_title, (title && *title) ? title : "Chart", sizeof(o->chart_title));
    return o->id;
}

AsObject *as_sheet_find_object(AsSheet *sh, int id)
{
    if (!sh || id <= 0) return NULL;
    for (int i = 0; i < sh->obj_count; i++) {
        if (sh->objects[i].id == id) return &sh->objects[i];
    }
    return NULL;
}

void as_sheet_delete_object(AsSheet *sh, int id)
{
    if (!sh || id <= 0) return;
    for (int i = 0; i < sh->obj_count; i++) {
        if (sh->objects[i].id == id) {
            obj_free_payload(&sh->objects[i]);
            for (int j = i; j < sh->obj_count - 1; j++) {
                sh->objects[j] = sh->objects[j + 1];
            }
            sh->obj_count--;
            return;
        }
    }
}

void as_sheet_obj_set_text(AsObject *obj, const char *text)
{
    if (!obj || obj->type != AS_OBJ_TEXTBLOCK) return;
    if (!text) text = "";
    size_t len = strlen(text);
    size_t lim = as_cell_mem_limit();
    if (lim < AS_MAX_TEXTBLK && as_plat_avail_mem() > AS_MAX_TEXTBLK * 4U) lim = AS_MAX_TEXTBLK;
    if (len > lim) len = lim;
    if (len + 1 > obj->text_cap) {
        size_t nc = len + 64;
        char *nb = (char *)realloc(obj->text, nc);
        if (!nb) return;
        obj->text = nb;
        obj->text_cap = nc;
    }
    memcpy(obj->text, text, len);
    obj->text[len] = '\0';
    obj->text_len = len;
}

void as_sheet_obj_bring_front(AsSheet *sh, int id)
{
    if (!sh || sh->obj_count < 2) return;
    for (int i = 0; i < sh->obj_count - 1; i++) {
        if (sh->objects[i].id == id) {
            AsObject tmp = sh->objects[i];
            memmove(&sh->objects[i], &sh->objects[i + 1],
                    sizeof(AsObject) * (size_t)(sh->obj_count - 1 - i));
            sh->objects[sh->obj_count - 1] = tmp;
            return;
        }
    }
}

void as_sheet_obj_send_back(AsSheet *sh, int id)
{
    if (!sh || sh->obj_count < 2) return;
    for (int i = 1; i < sh->obj_count; i++) {
        if (sh->objects[i].id == id) {
            AsObject tmp = sh->objects[i];
            memmove(&sh->objects[1], &sh->objects[0], sizeof(AsObject) * (size_t)i);
            sh->objects[0] = tmp;
            return;
        }
    }
}

/* ==================== Named Ranges & Data Handling ==================== */

int as_wb_define_name(AsWorkbook *wb, const char *name, int sheet_idx,
                      uint32_t c0, uint32_t r0, uint32_t c1, uint32_t r1)
{
    if (!wb || !name || !*name || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return 0;
    if (c1 < c0) { uint32_t t = c0; c0 = c1; c1 = t; }
    if (r1 < r0) { uint32_t t = r0; r0 = r1; r1 = t; }
    for (int i = 0; i < wb->name_count; i++) {
        if (as_strcasecmp(wb->names[i].name, name) == 0) {
            wb->names[i].sheet_idx = sheet_idx;
            wb->names[i].c0 = c0; wb->names[i].r0 = r0;
            wb->names[i].c1 = c1; wb->names[i].r1 = r1;
            wb->dirty = 1;
            if (wb->auto_calc) as_wb_recalc(wb);
            return 1;
        }
    }
    if (wb->name_count >= AS_MAX_NAMES) return 0;
    AsNamedRange *nr = &wb->names[wb->name_count++];
    as_strlcpy(nr->name, name, sizeof(nr->name));
    nr->sheet_idx = sheet_idx;
    nr->c0 = c0; nr->r0 = r0; nr->c1 = c1; nr->r1 = r1;
    wb->dirty = 1;
    if (wb->auto_calc) as_wb_recalc(wb);
    return 1;
}

const AsNamedRange *as_wb_find_name(const AsWorkbook *wb, const char *name)
{
    if (!wb || !name || !*name) return NULL;
    for (int i = 0; i < wb->name_count; i++) {
        if (as_strcasecmp(wb->names[i].name, name) == 0) return &wb->names[i];
    }
    return NULL;
}

/* Shift relative cell references in a formula by (dcol, drow), preserving $ anchors */
void as_formula_shift_refs(const char *src, int dcol, int drow, char *dst, size_t cap)
{
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    if (!src) return;
    size_t o = 0;
    int in_str = 0;
    const char *p = src;
    while (*p && o + 1 < cap) {
        if (*p == '"') {
            in_str = !in_str;
            dst[o++] = *p++;
            continue;
        }
        if (!in_str && (*p == '$' || isalpha((unsigned char)*p))) {
            /* Only treat as cell ref if preceded by non-alphanumeric (or start) */
            int prev_ok = (p == src) || (!isalnum((unsigned char)p[-1]) && p[-1] != '_');
            if (prev_ok) {
                const char *q = p;
                int abs_c = 0, abs_r = 0;
                if (*q == '$') { abs_c = 1; q++; }
                uint32_t col = 0; int cd = 0;
                while (isalpha((unsigned char)*q) && cd < 4) {
                    col = col * 26U + (uint32_t)(toupper((unsigned char)*q) - 'A' + 1);
                    q++; cd++;
                }
                if (cd > 0 && col > 0 && col <= AS_MAX_COLS) {
                    if (*q == '$') { abs_r = 1; q++; }
                    uint32_t row = 0; int rd = 0;
                    while (isdigit((unsigned char)*q) && rd < 8) {
                        row = row * 10U + (uint32_t)(*q - '0');
                        q++; rd++;
                    }
                    /* Not followed by '(' or letter/underscore (function or sheet name) */
                    if (rd > 0 && row > 0 && row <= AS_MAX_ROWS &&
                        *q != '(' && !isalpha((unsigned char)*q) && *q != '_') {
                        int nc = (int)(col - 1U) + (abs_c ? 0 : dcol);
                        int nr = (int)(row - 1U) + (abs_r ? 0 : drow);
                        if (nc < 0) nc = 0;
                        if (nr < 0) nr = 0;
                        char cname[16], ref[40];
                        as_col_to_name((uint32_t)nc, cname, sizeof(cname));
                        snprintf(ref, sizeof(ref), "%s%s%s%d",
                                 abs_c ? "$" : "", cname, abs_r ? "$" : "", nr + 1);
                        size_t rl = strlen(ref);
                        if (o + rl < cap) {
                            memcpy(dst + o, ref, rl);
                            o += rl;
                        }
                        p = q;
                        continue;
                    }
                }
            }
        }
        dst[o++] = *p++;
    }
    dst[o] = '\0';
}

void as_sheet_fill_down(AsWorkbook *wb, int sheet_idx)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    uint32_t c0, r0, c1, r1;
    as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    if (r1 <= r0) return;
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    for (uint32_t c = c0; c <= c1; c++) {
        AsCell *src = as_sheet_get(sh, c, r0);
        if (!src || !src->raw) continue;
        for (uint32_t r = r0 + 1; r <= r1; r++) {
            if (src->type == AS_CELL_FORMULA) {
                char shifted[1024];
                as_formula_shift_refs(src->raw, 0, (int)(r - r0), shifted, sizeof(shifted));
                as_sheet_set_cell(wb, sheet_idx, c, r, shifted, 1);
            } else {
                as_sheet_set_cell(wb, sheet_idx, c, r, src->raw, 1);
            }
            as_sheet_set_style(wb, sheet_idx, c, r, &src->style);
        }
    }
    wb->auto_calc = saved_auto;
    if (wb->auto_calc) as_wb_recalc(wb);
}

void as_sheet_fill_right(AsWorkbook *wb, int sheet_idx)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    uint32_t c0, r0, c1, r1;
    as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    if (c1 <= c0) return;
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    for (uint32_t r = r0; r <= r1; r++) {
        AsCell *src = as_sheet_get(sh, c0, r);
        if (!src || !src->raw) continue;
        for (uint32_t c = c0 + 1; c <= c1; c++) {
            if (src->type == AS_CELL_FORMULA) {
                char shifted[1024];
                as_formula_shift_refs(src->raw, (int)(c - c0), 0, shifted, sizeof(shifted));
                as_sheet_set_cell(wb, sheet_idx, c, r, shifted, 1);
            } else {
                as_sheet_set_cell(wb, sheet_idx, c, r, src->raw, 1);
            }
            as_sheet_set_style(wb, sheet_idx, c, r, &src->style);
        }
    }
    wb->auto_calc = saved_auto;
    if (wb->auto_calc) as_wb_recalc(wb);
}

int as_sheet_remove_duplicates(AsWorkbook *wb, int sheet_idx)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return 0;
    AsSheet *sh = wb->sheets[sheet_idx];
    uint32_t c0, r0, c1, r1;
    as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    if (r1 <= r0 || r1 - r0 > 4096) return 0;

    uint32_t nr = r1 - r0 + 1U, nc = c1 - c0 + 1U;
    char **keys = (char **)calloc(nr, sizeof(char *));
    uint8_t *dup = (uint8_t *)calloc(nr, 1);
    if (!keys || !dup) { free(keys); free(dup); return 0; }

    for (uint32_t i = 0; i < nr; i++) {
        char buf[512]; buf[0] = '\0';
        size_t pos = 0;
        for (uint32_t j = 0; j < nc && pos + 2 < sizeof(buf); j++) {
            char v[128];
            as_sheet_format_cell(wb, as_sheet_get(sh, c0 + j, r0 + i), v, sizeof(v));
            size_t vl = strlen(v);
            if (pos + vl + 2 >= sizeof(buf)) vl = sizeof(buf) - pos - 2;
            memcpy(buf + pos, v, vl); pos += vl;
            buf[pos++] = '\x1F';
            buf[pos] = '\0';
        }
        keys[i] = as_strdup(buf);
        for (uint32_t k = 0; k < i; k++) {
            if (!dup[k] && keys[k] && keys[i] && strcmp(keys[k], keys[i]) == 0) {
                dup[i] = 1;
                break;
            }
        }
    }

    int removed = 0;
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    uint32_t dst_r = r0;
    for (uint32_t i = 0; i < nr; i++) {
        if (dup[i]) { removed++; continue; }
        if (dst_r != r0 + i) {
            for (uint32_t j = 0; j < nc; j++) {
                AsCell *src = as_sheet_get(sh, c0 + j, r0 + i);
                if (src && src->raw) {
                    as_sheet_set_cell(wb, sheet_idx, c0 + j, dst_r, src->raw, 0);
                    as_sheet_set_style(wb, sheet_idx, c0 + j, dst_r, &src->style);
                } else {
                    as_sheet_clear_cell(wb, sheet_idx, c0 + j, dst_r, 0);
                }
            }
        }
        dst_r++;
    }
    for (uint32_t r = dst_r; r <= r1; r++) {
        for (uint32_t j = 0; j < nc; j++) as_sheet_clear_cell(wb, sheet_idx, c0 + j, r, 0);
    }
    for (uint32_t i = 0; i < nr; i++) free(keys[i]);
    free(keys); free(dup);

    wb->auto_calc = saved_auto;
    if (wb->auto_calc) as_wb_recalc(wb);
    return removed;
}

int as_sheet_text_to_columns(AsWorkbook *wb, int sheet_idx, char delim)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return 0;
    AsSheet *sh = wb->sheets[sheet_idx];
    uint32_t c0, r0, c1, r1;
    as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    int split_rows = 0;
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    for (uint32_t r = r0; r <= r1; r++) {
        AsCell *src = as_sheet_get(sh, c0, r);
        if (!src || !src->raw || !strchr(src->raw, delim)) continue;
        char *copy = as_strdup(src->raw);
        if (!copy) continue;
        uint32_t dc = c0;
        char *p = copy;
        while (*p && dc < AS_MAX_COLS) {
            char *sep = strchr(p, delim);
            if (sep) *sep = '\0';
            while (*p == ' ') p++;
            as_sheet_set_cell(wb, sheet_idx, dc++, r, p, 1);
            if (!sep) break;
            p = sep + 1;
        }
        free(copy);
        split_rows++;
    }
    wb->auto_calc = saved_auto;
    if (wb->auto_calc) as_wb_recalc(wb);
    return split_rows;
}

void as_sheet_transpose_selection(AsWorkbook *wb, int sheet_idx)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count) return;
    AsSheet *sh = wb->sheets[sheet_idx];
    uint32_t c0, r0, c1, r1;
    as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    uint32_t nc = c1 - c0 + 1U, nr = r1 - r0 + 1U;
    if (nc * nr > 4096U) return;
    char **snap = (char **)calloc((size_t)nc * nr, sizeof(char *));
    AsCellStyle *sts = (AsCellStyle *)calloc((size_t)nc * nr, sizeof(AsCellStyle));
    if (!snap || !sts) { free(snap); free(sts); return; }

    for (uint32_t r = 0; r < nr; r++) {
        for (uint32_t c = 0; c < nc; c++) {
            AsCell *cl = as_sheet_get(sh, c0 + c, r0 + r);
            size_t idx = (size_t)r * nc + c;
            if (cl) { snap[idx] = cl->raw ? as_strdup(cl->raw) : NULL; sts[idx] = cl->style; }
            else sts[idx] = as_default_style();
        }
    }
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    for (uint32_t r = 0; r < nr; r++)
        for (uint32_t c = 0; c < nc; c++)
            as_sheet_clear_cell(wb, sheet_idx, c0 + c, r0 + r, 0);
    for (uint32_t r = 0; r < nr; r++) {
        for (uint32_t c = 0; c < nc; c++) {
            size_t idx = (size_t)r * nc + c;
            if (snap[idx]) {
                as_sheet_set_cell(wb, sheet_idx, c0 + r, r0 + c, snap[idx], 0);
                as_sheet_set_style(wb, sheet_idx, c0 + r, r0 + c, &sts[idx]);
            }
            free(snap[idx]);
        }
    }
    free(snap); free(sts);
    sh->sel_c1 = c0 + nr - 1U; sh->sel_r1 = r0 + nc - 1U;
    wb->auto_calc = saved_auto;
    if (wb->auto_calc) as_wb_recalc(wb);
}

