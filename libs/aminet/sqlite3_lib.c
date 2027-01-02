/* Clean-room sqlite3.library v3.55 (in-memory relational SQL engine).
 * Supports CREATE TABLE, INSERT INTO, SELECT [WHERE], UPDATE [WHERE], DELETE [WHERE], DROP TABLE.
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-120 (16 functions).
 */
#include "aminet_lib_common.h"

#define SQL_MAX_TABLES 8
#define SQL_MAX_COLS   8
#define SQL_MAX_ROWS   64
#define SQL_CELL_LEN   32

#define SQLITE_OK   0
#define SQLITE_ERR  1
#define SQLITE_ROW  100
#define SQLITE_DONE 101

typedef struct {
    int  used;
    char name[24];
    int  ncols;
    char cols[SQL_MAX_COLS][20];
    int  nrows;
    char data[SQL_MAX_ROWS][SQL_MAX_COLS][SQL_CELL_LEN];
} sql_table_t;

typedef struct {
    sql_table_t tables[SQL_MAX_TABLES];
    LONG changes;
    char errmsg[64];
    char path[64];
} sqlite3_t;

typedef struct {
    sqlite3_t *db;
    int table_idx;
    int cur_row;
    int started;
    int proj_cnt;
    int proj_cols[SQL_MAX_COLS];
    int where_col;
    char where_val[SQL_CELL_LEN];
} sql_stmt_t;

struct Library *sq3_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 3;
    lib->lib_Revision = 55;
    return lib;
}

static int sq_ws(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static void sq_skip_ws(const char **p) { while (**p && sq_ws(**p)) (*p)++; }

static int sq_tok(const char **p, char *out, int cap) {
    sq_skip_ws(p);
    if (!**p) { out[0] = '\0'; return 0; }
    if (**p == '\'' || **p == '"') {
        char q = *(*p)++;
        int i = 0;
        while (**p && **p != q && i + 1 < cap) out[i++] = *(*p)++;
        out[i] = '\0';
        if (**p == q) (*p)++;
        return 1;
    }
    if (**p == '(' || **p == ')' || **p == ',' || **p == ';' || **p == '=' || **p == '*') {
        out[0] = *(*p)++; out[1] = '\0';
        return 1;
    }
    int i = 0;
    while (**p && !sq_ws(**p) && **p != '(' && **p != ')' && **p != ',' && **p != ';' && **p != '=' && i + 1 < cap) {
        out[i++] = *(*p)++;
    }
    out[i] = '\0';
    return i > 0;
}

static int sq_find_table(sqlite3_t *db, const char *name) {
    for (int i = 0; i < SQL_MAX_TABLES; i++) {
        if (db->tables[i].used && am_stricmp(db->tables[i].name, name) == 0) return i;
    }
    return -1;
}

static int sq_find_col(const sql_table_t *t, const char *col) {
    for (int i = 0; i < t->ncols; i++) {
        if (am_stricmp(t->cols[i], col) == 0) return i;
    }
    return -1;
}

CONST_STRPTR c_sqlite3_libversion(void) { return "3.55.0"; }
LONG c_sqlite3_libversion_number(void) { return 3055000L; }

LONG c_sqlite3_open(CONST_STRPTR filename, sqlite3_t **ppDb) {
    if (!ppDb) return SQLITE_ERR;
    sqlite3_t *db = (sqlite3_t *)am_AllocMem(sizeof(*db), MEMF_PUBLIC | MEMF_CLEAR);
    if (!db) { *ppDb = NULL; return SQLITE_ERR; }
    am_strncpy(db->path, filename ? filename : ":memory:", sizeof(db->path));
    am_strcpy(db->errmsg, "not an error");
    *ppDb = db;
    return SQLITE_OK;
}
LONG c_sqlite3_close(sqlite3_t *db) {
    if (db) am_FreeMem(db, sizeof(*db));
    return SQLITE_OK;
}

static int sq_prepare_select(sqlite3_t *db, const char *sql, sql_stmt_t *st) {
    const char *p = sql;
    char tok[48];
    sq_tok(&p, tok, sizeof(tok)); /* SELECT */
    char want_cols[SQL_MAX_COLS][20];
    int nw = 0;
    while (sq_tok(&p, tok, sizeof(tok))) {
        if (am_stricmp(tok, "FROM") == 0) break;
        if (am_strcmp(tok, ",") == 0) continue;
        if (nw < SQL_MAX_COLS) am_strncpy(want_cols[nw++], tok, 20);
    }
    if (!sq_tok(&p, tok, sizeof(tok))) { am_strcpy(db->errmsg, "missing table name"); return SQLITE_ERR; }
    int ti = sq_find_table(db, tok);
    if (ti < 0) { am_strcpy(db->errmsg, "no such table"); return SQLITE_ERR; }
    sql_table_t *t = &db->tables[ti];
    st->db = db; st->table_idx = ti; st->cur_row = -1; st->started = 1; st->where_col = -1;
    st->proj_cnt = 0;
    if (nw == 1 && am_strcmp(want_cols[0], "*") == 0) {
        for (int i = 0; i < t->ncols; i++) st->proj_cols[st->proj_cnt++] = i;
    } else {
        for (int i = 0; i < nw; i++) {
            int ci = sq_find_col(t, want_cols[i]);
            if (ci >= 0) st->proj_cols[st->proj_cnt++] = ci;
        }
    }
    if (sq_tok(&p, tok, sizeof(tok)) && am_stricmp(tok, "WHERE") == 0) {
        char wcol[32], op[8], wval[SQL_CELL_LEN];
        if (sq_tok(&p, wcol, sizeof(wcol)) && sq_tok(&p, op, sizeof(op)) && sq_tok(&p, wval, sizeof(wval))) {
            st->where_col = sq_find_col(t, wcol);
            am_strncpy(st->where_val, wval, SQL_CELL_LEN);
        }
    }
    return SQLITE_OK;
}

LONG c_sqlite3_prepare_v2(sqlite3_t *db, CONST_STRPTR sql, LONG nbyte, sql_stmt_t **ppStmt, CONST_STRPTR *pzTail) {
    (void)nbyte; (void)pzTail;
    if (!db || !sql || !ppStmt) return SQLITE_ERR;
    sql_stmt_t *st = (sql_stmt_t *)am_AllocMem(sizeof(*st), MEMF_PUBLIC | MEMF_CLEAR);
    if (!st) return SQLITE_ERR;
    st->db = db; st->table_idx = -1; st->where_col = -1;
    const char *p = sql;
    char cmd[32];
    if (!sq_tok(&p, cmd, sizeof(cmd))) { am_FreeMem(st, sizeof(*st)); return SQLITE_ERR; }
    if (am_stricmp(cmd, "SELECT") == 0) {
        if (sq_prepare_select(db, sql, st) != SQLITE_OK) { am_FreeMem(st, sizeof(*st)); return SQLITE_ERR; }
        *ppStmt = st;
        return SQLITE_OK;
    }
    /* Execute DDL/DML immediately during prepare/step convenience */
    db->changes = 0;
    if (am_stricmp(cmd, "CREATE") == 0) {
        char t1[32], tname[32], tok[32];
        sq_tok(&p, t1, sizeof(t1)); /* TABLE */
        if (!sq_tok(&p, tname, sizeof(tname))) { am_FreeMem(st, sizeof(*st)); return SQLITE_ERR; }
        int slot = sq_find_table(db, tname);
        if (slot < 0) {
            for (int i = 0; i < SQL_MAX_TABLES; i++) if (!db->tables[i].used) { slot = i; break; }
        }
        if (slot < 0) { am_strcpy(db->errmsg, "too many tables"); am_FreeMem(st, sizeof(*st)); return SQLITE_ERR; }
        sql_table_t *t = &db->tables[slot];
        memset(t, 0, sizeof(*t));
        t->used = 1;
        am_strncpy(t->name, tname, sizeof(t->name));
        while (sq_tok(&p, tok, sizeof(tok))) {
            if (am_strcmp(tok, "(") == 0 || am_strcmp(tok, ",") == 0 || am_strcmp(tok, ";") == 0) continue;
            if (am_strcmp(tok, ")") == 0) break;
            if (t->ncols < SQL_MAX_COLS) am_strncpy(t->cols[t->ncols++], tok, 20);
        }
    } else if (am_stricmp(cmd, "DROP") == 0) {
        char t1[32], tname[32];
        sq_tok(&p, t1, sizeof(t1));
        if (sq_tok(&p, tname, sizeof(tname))) {
            int ti = sq_find_table(db, tname);
            if (ti >= 0) db->tables[ti].used = 0;
        }
    } else if (am_stricmp(cmd, "INSERT") == 0) {
        char tok[48], tname[32];
        sq_tok(&p, tok, sizeof(tok)); /* INTO */
        if (!sq_tok(&p, tname, sizeof(tname))) { am_FreeMem(st, sizeof(*st)); return SQLITE_ERR; }
        int ti = sq_find_table(db, tname);
        if (ti < 0) { am_strcpy(db->errmsg, "no such table"); am_FreeMem(st, sizeof(*st)); return SQLITE_ERR; }
        sql_table_t *t = &db->tables[ti];
        while (sq_tok(&p, tok, sizeof(tok))) {
            if (am_stricmp(tok, "VALUES") == 0) break;
        }
        if (t->nrows < SQL_MAX_ROWS) {
            int r = t->nrows++;
            int c = 0;
            while (sq_tok(&p, tok, sizeof(tok))) {
                if (am_strcmp(tok, "(") == 0 || am_strcmp(tok, ",") == 0 || am_strcmp(tok, ";") == 0) continue;
                if (am_strcmp(tok, ")") == 0) break;
                if (c < t->ncols) am_strncpy(t->data[r][c++], tok, SQL_CELL_LEN);
            }
            db->changes = 1;
        }
    } else if (am_stricmp(cmd, "DELETE") == 0) {
        char tok[48], tname[32];
        sq_tok(&p, tok, sizeof(tok)); /* FROM */
        if (sq_tok(&p, tname, sizeof(tname))) {
            int ti = sq_find_table(db, tname);
            if (ti >= 0) {
                sql_table_t *t = &db->tables[ti];
                int wc = -1; char wv[SQL_CELL_LEN]; wv[0] = '\0';
                if (sq_tok(&p, tok, sizeof(tok)) && am_stricmp(tok, "WHERE") == 0) {
                    char wcol[32], op[8];
                    if (sq_tok(&p, wcol, sizeof(wcol)) && sq_tok(&p, op, sizeof(op)) && sq_tok(&p, wv, sizeof(wv)))
                        wc = sq_find_col(t, wcol);
                }
                int nw = 0;
                for (int r = 0; r < t->nrows; r++) {
                    int match = (wc < 0) || (am_strcmp(t->data[r][wc], wv) == 0);
                    if (match) { db->changes++; continue; }
                    if (nw != r) memcpy(t->data[nw], t->data[r], sizeof(t->data[0]));
                    nw++;
                }
                t->nrows = nw;
            }
        }
    } else if (am_stricmp(cmd, "UPDATE") == 0) {
        char tname[32], tok[48], scol[32], op[8], sval[SQL_CELL_LEN];
        if (sq_tok(&p, tname, sizeof(tname))) {
            int ti = sq_find_table(db, tname);
            if (ti >= 0) {
                sql_table_t *t = &db->tables[ti];
                sq_tok(&p, tok, sizeof(tok)); /* SET */
                sq_tok(&p, scol, sizeof(scol));
                sq_tok(&p, op, sizeof(op));
                sq_tok(&p, sval, sizeof(sval));
                int sc = sq_find_col(t, scol);
                int wc = -1; char wv[SQL_CELL_LEN]; wv[0] = '\0';
                if (sq_tok(&p, tok, sizeof(tok)) && am_stricmp(tok, "WHERE") == 0) {
                    char wcol[32];
                    if (sq_tok(&p, wcol, sizeof(wcol)) && sq_tok(&p, op, sizeof(op)) && sq_tok(&p, wv, sizeof(wv)))
                        wc = sq_find_col(t, wcol);
                }
                if (sc >= 0) {
                    for (int r = 0; r < t->nrows; r++) {
                        if (wc < 0 || am_strcmp(t->data[r][wc], wv) == 0) {
                            am_strncpy(t->data[r][sc], sval, SQL_CELL_LEN);
                            db->changes++;
                        }
                    }
                }
            }
        }
    }
    *ppStmt = st;
    return SQLITE_OK;
}

LONG c_sqlite3_step(sql_stmt_t *st) {
    if (!st || !st->db || !st->started || st->table_idx < 0) return SQLITE_DONE;
    sql_table_t *t = &st->db->tables[st->table_idx];
    while (++st->cur_row < t->nrows) {
        if (st->where_col >= 0 && am_strcmp(t->data[st->cur_row][st->where_col], st->where_val) != 0)
            continue;
        return SQLITE_ROW;
    }
    return SQLITE_DONE;
}
LONG c_sqlite3_finalize(sql_stmt_t *st) {
    if (st) am_FreeMem(st, sizeof(*st));
    return SQLITE_OK;
}
LONG c_sqlite3_column_count(sql_stmt_t *st) { return st ? st->proj_cnt : 0; }
CONST_STRPTR c_sqlite3_column_name(sql_stmt_t *st, LONG col) {
    if (!st || !st->db || st->table_idx < 0 || col < 0 || col >= st->proj_cnt) return NULL;
    return st->db->tables[st->table_idx].cols[st->proj_cols[col]];
}
CONST_STRPTR c_sqlite3_column_text(sql_stmt_t *st, LONG col) {
    if (!st || !st->db || st->table_idx < 0 || col < 0 || col >= st->proj_cnt) return NULL;
    sql_table_t *t = &st->db->tables[st->table_idx];
    if (st->cur_row < 0 || st->cur_row >= t->nrows) return NULL;
    return t->data[st->cur_row][st->proj_cols[col]];
}
LONG c_sqlite3_column_int(sql_stmt_t *st, LONG col) {
    CONST_STRPTR s = c_sqlite3_column_text(st, col);
    return s ? am_atoi(s) : 0;
}
LONG c_sqlite3_column_type(sql_stmt_t *st, LONG col) {
    CONST_STRPTR s = c_sqlite3_column_text(st, col);
    if (!s) return 5 /* NULL */;
    return (s[0] >= '0' && s[0] <= '9') ? 1 /* INT */ : 3 /* TEXT */;
}
LONG c_sqlite3_changes(sqlite3_t *db) { return db ? db->changes : 0; }
CONST_STRPTR c_sqlite3_errmsg(sqlite3_t *db) { return db ? db->errmsg : "invalid db"; }
#define SQL3_MAGIC 0x53514C33U
static char *sq_alloc_str(const char *s) {
    if (!s || !g_sysbase) return NULL;
    ULONG len = (ULONG)am_strlen(s) + 1U;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = len + 8U;
    r.d[1] = MEMF_PUBLIC | MEMF_CLEAR;
    ULONG *hdr = (ULONG *)(uintptr_t)__amiga_lvo_call(g_sysbase, -684 /* AllocVec */, &r);
    if (!hdr) return NULL;
    hdr[0] = SQL3_MAGIC;
    hdr[1] = len;
    char *out = (char *)(hdr + 2);
    memcpy(out, s, len);
    return out;
}
void c_sqlite3_free(APTR p) {
    if (!p || !g_sysbase) return;
    ULONG *hdr = ((ULONG *)p) - 2;
    if (hdr[0] != SQL3_MAGIC) return;
    hdr[0] = 0U;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)hdr;
    (void)__amiga_lvo_call(g_sysbase, -690 /* FreeVec */, &r);
}

typedef int (*sq_exec_cb)(void *arg, int ncols, char **vals, char **names);
LONG c_sqlite3_exec(sqlite3_t *db, CONST_STRPTR sql, sq_exec_cb cb, void *arg, char **errmsg) {
    if (errmsg) *errmsg = NULL;
    if (!db || !sql) return SQLITE_ERR;
    const char *p = sql;
    char single[256];
    while (*p) {
        sq_skip_ws(&p);
        if (!*p) break;
        int sl = 0;
        while (*p && *p != ';' && sl < 255) single[sl++] = *p++;
        single[sl] = '\0';
        if (*p == ';') p++;
        if (sl == 0) continue;
        sql_stmt_t *st = NULL;
        if (c_sqlite3_prepare_v2(db, single, sl, &st, NULL) != SQLITE_OK) {
            if (errmsg) *errmsg = sq_alloc_str(db->errmsg);
            return SQLITE_ERR;
        }
        if (cb && st->started) {
            while (c_sqlite3_step(st) == SQLITE_ROW) {
                char *vals[SQL_MAX_COLS]; char *names[SQL_MAX_COLS];
                int nc = st->proj_cnt;
                for (int i = 0; i < nc; i++) {
                    vals[i] = (char *)c_sqlite3_column_text(st, i);
                    names[i] = (char *)c_sqlite3_column_name(st, i);
                }
                if (cb(arg, nc, vals, names) != 0) break;
            }
        }
        c_sqlite3_finalize(st);
    }
    return SQLITE_OK;
}

AMINET_LIB_BASE_STUBS(sq3, sq3_init)
LVO_FN0(_sq_ver,    c_sqlite3_libversion)
LVO_FN0(_sq_vnum,   c_sqlite3_libversion_number)
LVO_FN2(_sq_open,   c_sqlite3_open,              "%a0", "%a1")
LVO_FN1(_sq_close,  c_sqlite3_close,             "%a0")
LVO_FN5(_sq_exec,   c_sqlite3_exec,              "%a0", "%a1", "%a2", "%a3", "%a4")
LVO_FN5(_sq_prep,   c_sqlite3_prepare_v2,        "%a0", "%a1", "%d0", "%a2", "%a3")
LVO_FN1(_sq_step,   c_sqlite3_step,              "%a0")
LVO_FN1(_sq_fin,    c_sqlite3_finalize,          "%a0")
LVO_FN1(_sq_ccnt,   c_sqlite3_column_count,      "%a0")
LVO_FN2(_sq_cname,  c_sqlite3_column_name,       "%a0", "%d0")
LVO_FN2(_sq_ctext,  c_sqlite3_column_text,       "%a0", "%d0")
LVO_FN2(_sq_cint,   c_sqlite3_column_int,        "%a0", "%d0")
LVO_FN2(_sq_ctype,  c_sqlite3_column_type,       "%a0", "%d0")
LVO_FN1(_sq_chg,    c_sqlite3_changes,           "%a0")
LVO_FN1(_sq_err,    c_sqlite3_errmsg,            "%a0")
LVO_FN1(_sq_free,   c_sqlite3_free,              "%a0")

static const ULONG g_sq3_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_sq3_open_entry, (ULONG)_sq3_close_entry, (ULONG)_sq3_expunge_entry, (ULONG)_sq3_extfunc_entry,
    (ULONG)_sq_ver,   /* -30 */  (ULONG)_sq_vnum,  /* -36 */
    (ULONG)_sq_open,  /* -42 */  (ULONG)_sq_close, /* -48 */
    (ULONG)_sq_exec,  /* -54 */  (ULONG)_sq_prep,  /* -60 */
    (ULONG)_sq_step,  /* -66 */  (ULONG)_sq_fin,   /* -72 */
    (ULONG)_sq_ccnt,  /* -78 */  (ULONG)_sq_cname, /* -84 */
    (ULONG)_sq_ctext, /* -90 */  (ULONG)_sq_cint,  /* -96 */
    (ULONG)_sq_ctype, /* -102 */ (ULONG)_sq_chg,   /* -108 */
    (ULONG)_sq_err,   /* -114 */ (ULONG)_sq_free,  /* -120 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(sq3, "sqlite3.library", "sqlite3 3.55 (Clean-Room)", 3)
