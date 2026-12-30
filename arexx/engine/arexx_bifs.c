#include "arexx_int.h"

/* Clean-room ARexx 1.15 Core Built-in Functions (BIFs).
 * External ARexx function libraries (rexxsupport.library, rexxmathlib.library,
 * rexxdossupport.library, rexxreqtools.library, rexxtricks.library) live as
 * genuine on-disk 68k Hunk shared libraries in SYS:Libs/ (0 B ROM cost).
 */

static char to_up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }
static char to_lo(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
static int  is_ws(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static int  hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}
static const char HEX_DIGITS[] = "0123456789ABCDEF";

static double arg_num(int argc, char **argv, int idx, double def) {
    if (idx >= argc || !argv[idx][0]) return def;
    double v = def;
    return rx_is_num(argv[idx], &v) ? v : def;
}
static long arg_int(int argc, char **argv, int idx, long def) {
    if (idx >= argc || !argv[idx][0]) return def;
    double v = (double)def;
    return rx_is_num(argv[idx], &v) ? (long)v : def;
}
static const char *arg_str(int argc, char **argv, int idx) {
    return (idx < argc && argv[idx]) ? argv[idx] : "";
}

/* ==================== Error Text Lookup ==================== */
const char *rx_errortext_lookup(int code) {
    static const struct { int c; const char *m; } et[] = {
        {0,"No error"},{1,"Program not found"},{2,"Execution halted"},
        {3,"Insufficient memory"},{4,"Invalid character"},{5,"Unmatched quote"},
        {6,"Unterminated comment"},{7,"Clause too long"},{8,"Invalid token"},
        {9,"Symbol or string too long"},{10,"Invalid message packet"},{11,"Command string error"},
        {12,"Error return from function"},{13,"Host environment not found"},
        {14,"Requested library not found"},{15,"Function not found"},
        {16,"No return value"},{17,"Wrong number of arguments"},
        {18,"Invalid argument to function"},{19,"Invalid PROCEDURE"},
        {20,"Unexpected THEN/WHEN"},{21,"Unexpected ELSE/OTHERWISE"},
        {22,"Unexpected BREAK/LEAVE/ITERATE"},{23,"Invalid statement in SELECT"},
        {24,"Missing or multiple THEN"},{25,"Missing OTHERWISE"},
        {26,"Missing or unexpected END"},{27,"Symbol mismatch on END"},
        {28,"Invalid DO syntax"},{29,"Incomplete DO/IF/SELECT"},
        {30,"Label not found"},{31,"Symbol expected"},{32,"String or symbol expected"},
        {33,"Invalid sub-keyword"},{34,"Required keyword missing"},
        {35,"Extraneous characters"},{36,"Sub-keyword conflict"},
        {37,"Invalid template"},{38,"Invalid TRACE request"},
        {39,"Uninitialized variable"},{40,"Invalid variable name"},
        {41,"Invalid expression"},{42,"Unbalanced parentheses"},
        {43,"Expression nesting limit exceeded"},{44,"Invalid expression result"},
        {45,"Expression required"},{46,"Boolean value not 0 or 1"},
        {47,"Arithmetic conversion error"},{48,"Invalid operand"}
    };
    for (size_t i = 0; i < sizeof(et) / sizeof(et[0]); i++) {
        if (et[i].c == code) return et[i].m;
    }
    return NULL;
}

/* ==================== Data Stack (PUSH/QUEUE/PULL/QUEUED) ==================== */
static char *g_queue[RX_MAX_QUEUE];
static int   g_qcount = 0;

void rx_queue_push(const char *s) {
    char *copy = (char *)k68_malloc(k68_strlen(s) + 1);
    if (!copy) return;
    k68_strcpy(copy, s);
    if (g_qcount >= RX_MAX_QUEUE) { k68_free(g_queue[g_qcount - 1]); g_qcount--; }
    for (int i = g_qcount; i > 0; i--) g_queue[i] = g_queue[i - 1];
    g_queue[0] = copy;
    g_qcount++;
}
void rx_queue_append(const char *s) {
    if (g_qcount >= RX_MAX_QUEUE) return;
    char *copy = (char *)k68_malloc(k68_strlen(s) + 1);
    if (!copy) return;
    k68_strcpy(copy, s);
    g_queue[g_qcount++] = copy;
}
int rx_queue_pull(char *out, size_t osz) {
    if (g_qcount <= 0) { if (out && osz) out[0] = '\0'; return 0; }
    if (out && osz) k68_strncpy(out, g_queue[0], osz);
    k68_free(g_queue[0]);
    for (int i = 0; i + 1 < g_qcount; i++) g_queue[i] = g_queue[i + 1];
    g_qcount--;
    return 1;
}
int rx_queue_count(void) { return g_qcount; }

/* ==================== Logical File Table (OPEN/CLOSE/READLN/...) ==================== */
#define RX_FILE_CAP 32768
typedef struct {
    int   used;
    char  logical[24];
    char  path[128];
    char  mode; /* 'R','W','A' */
    char *buf;
    int   len;
    int   pos;
    int   dirty;
} rx_file_t;
static rx_file_t g_rx_files[RX_MAX_FILES];

static rx_file_t *find_rx_file(const char *logical) {
    for (int i = 0; i < RX_MAX_FILES; i++) {
        if (g_rx_files[i].used && k68_stricmp(g_rx_files[i].logical, logical) == 0) return &g_rx_files[i];
    }
    return NULL;
}
static int flush_rx_file(rx_file_t *f) {
    if (!f || !f->dirty || !f->buf) return 0;
    int rc = vfs_write_all(f->path, f->buf, (uint32_t)f->len);
    if (rc == 0) f->dirty = 0;
    return rc;
}
void rx_files_reset(void) {
    for (int i = 0; i < RX_MAX_FILES; i++) {
        if (g_rx_files[i].used) {
            flush_rx_file(&g_rx_files[i]);
            if (g_rx_files[i].buf) k68_free(g_rx_files[i].buf);
            g_rx_files[i].buf = NULL;
            g_rx_files[i].used = 0;
        }
    }
}

static uint32_t g_rng_state = 0x12345678U;
static uint32_t rx_rand_next(void) {
    g_rng_state = g_rng_state * 1103515245U + 12345U;
    return (g_rng_state >> 1) & 0x7FFFFFFFU;
}

static uint32_t g_pragma_stack = 65536U;

/* Word helpers */
static int word_locate(const char *s, int target, const char **start, int *wlen) {
    int idx = 0;
    const char *p = s;
    while (*p) {
        while (*p && is_ws(*p)) p++;
        if (!*p) break;
        idx++;
        const char *ws = p;
        while (*p && !is_ws(*p)) p++;
        if (idx == target) {
            if (start) *start = ws;
            if (wlen)  *wlen = (int)(p - ws);
            return 1;
        }
    }
    return 0;
}
static int word_count(const char *s) {
    int c = 0;
    const char *p = s;
    while (*p) {
        while (*p && is_ws(*p)) p++;
        if (!*p) break;
        c++;
        while (*p && !is_ws(*p)) p++;
    }
    return c;
}
static int word_pos(const char *phrase, const char *str, int start_w) {
    int pw = word_count(phrase);
    int sw = word_count(str);
    if (pw == 0 || sw < pw) return 0;
    if (start_w < 1) start_w = 1;
    for (int i = start_w; i + pw - 1 <= sw; i++) {
        int ok = 1;
        for (int k = 0; k < pw; k++) {
            const char *ps = NULL, *ss = NULL; int pl = 0, sl = 0;
            word_locate(phrase, 1 + k, &ps, &pl);
            word_locate(str, i + k, &ss, &sl);
            if (pl != sl || k68_memcmp(ps, ss, (size_t)pl) != 0) { ok = 0; break; }
        }
        if (ok) return i;
    }
    return 0;
}

static void put_pad(char *out, size_t osz, int n, char pad) {
    int cur = (int)k68_strlen(out);
    while (n > 0 && cur + 1 < (int)osz) { out[cur++] = pad; n--; }
    out[cur] = '\0';
}
static void put_ch(char *out, size_t osz, int *oi, char c) {
    if (*oi + 1 < (int)osz) out[(*oi)++] = c;
    out[*oi] = '\0';
}

/* ==================== String BIFs ==================== */
static int bif_string(const char *fn, int argc, char **argv, char *out, size_t osz) {
    const char *a0 = arg_str(argc, argv, 0);
    const char *a1 = arg_str(argc, argv, 1);
    const char *a2 = arg_str(argc, argv, 2);
    const char *a3 = arg_str(argc, argv, 3);
    int l0 = (int)k68_strlen(a0), l1 = (int)k68_strlen(a1);

    if (k68_strcmp(fn, "LENGTH") == 0) { k68_snprintf(out, osz, "%d", l0); return 1; }
    if (k68_strcmp(fn, "UPPER") == 0) {
        k68_strncpy(out, a0, osz); rx_str_upper(out); return 1;
    }
    if (k68_strcmp(fn, "LOWER") == 0) {
        size_t i = 0; for (; a0[i] && i + 1 < osz; i++) out[i] = to_lo(a0[i]);
        out[i] = '\0'; return 1;
    }
    if (k68_strcmp(fn, "REVERSE") == 0) {
        int n = l0 < (int)osz - 1 ? l0 : (int)osz - 1;
        for (int i = 0; i < n; i++) out[i] = a0[l0 - 1 - i];
        out[n] = '\0'; return 1;
    }
    if (k68_strcmp(fn, "TRIM") == 0) {
        k68_strncpy(out, a0, osz);
        size_t n = k68_strlen(out);
        while (n > 0 && out[n - 1] == ' ') out[--n] = '\0';
        return 1;
    }
    if (k68_strcmp(fn, "STRIP") == 0) {
        char opt = (argc >= 2 && a1[0]) ? to_up(a1[0]) : 'B';
        char pch = (argc >= 3 && a2[0]) ? a2[0] : ' ';
        const char *s = a0, *e = a0 + l0;
        if (opt == 'B' || opt == 'L') while (s < e && *s == pch) s++;
        if (opt == 'B' || opt == 'T') while (e > s && *(e - 1) == pch) e--;
        int n = (int)(e - s); if (n >= (int)osz) n = (int)osz - 1;
        k68_memcpy(out, s, (size_t)n); out[n] = '\0'; return 1;
    }
    if (k68_strcmp(fn, "LEFT") == 0) {
        int n = (int)arg_int(argc, argv, 1, 0); if (n < 0) n = 0;
        char pad = (argc >= 3 && a2[0]) ? a2[0] : ' ';
        int cp = l0 < n ? l0 : n; if (cp >= (int)osz) cp = (int)osz - 1;
        k68_memcpy(out, a0, (size_t)cp); out[cp] = '\0';
        if (n > cp) put_pad(out, osz, n - cp, pad);
        return 1;
    }
    if (k68_strcmp(fn, "RIGHT") == 0) {
        int n = (int)arg_int(argc, argv, 1, 0); if (n < 0) n = 0;
        char pad = (argc >= 3 && a2[0]) ? a2[0] : ' ';
        out[0] = '\0';
        if (n > l0) { put_pad(out, osz, n - l0, pad); k68_strncpy(out + k68_strlen(out), a0, osz - k68_strlen(out)); }
        else { int off = l0 - n; int cp = n < (int)osz - 1 ? n : (int)osz - 1; k68_memcpy(out, a0 + off, (size_t)cp); out[cp] = '\0'; }
        return 1;
    }
    if (k68_strcmp(fn, "CENTER") == 0 || k68_strcmp(fn, "CENTRE") == 0) {
        int n = (int)arg_int(argc, argv, 1, 0); if (n < 0) n = 0;
        char pad = (argc >= 3 && a2[0]) ? a2[0] : ' ';
        out[0] = '\0';
        if (n <= l0) { int off = (l0 - n) / 2; int cp = n < (int)osz - 1 ? n : (int)osz - 1; k68_memcpy(out, a0 + off, (size_t)cp); out[cp] = '\0'; }
        else { int left = (n - l0) / 2, right = n - l0 - left; put_pad(out, osz, left, pad); size_t cur = k68_strlen(out); int cp = l0 < (int)(osz - 1 - cur) ? l0 : (int)(osz - 1 - cur); k68_memcpy(out + cur, a0, (size_t)cp); out[cur + cp] = '\0'; put_pad(out, osz, right, pad); }
        return 1;
    }
    if (k68_strcmp(fn, "SUBSTR") == 0) {
        int pos = (int)arg_int(argc, argv, 1, 1); if (pos < 1) pos = 1;
        int n = (argc >= 3 && a2[0]) ? (int)arg_int(argc, argv, 2, l0) : (l0 - pos + 1);
        if (n < 0) n = 0;
        char pad = (argc >= 4 && a3[0]) ? a3[0] : ' ';
        int oi = 0; out[0] = '\0';
        for (int i = 0; i < n; i++) {
            int idx = pos - 1 + i;
            put_ch(out, osz, &oi, (idx >= 0 && idx < l0) ? a0[idx] : pad);
        }
        return 1;
    }
    if (k68_strcmp(fn, "COPIES") == 0) {
        int n = (int)arg_int(argc, argv, 1, 0); out[0] = '\0';
        size_t cur = 0;
        for (int i = 0; i < n && l0 > 0 && cur + (size_t)l0 < osz; i++) {
            k68_memcpy(out + cur, a0, (size_t)l0); cur += (size_t)l0; out[cur] = '\0';
        }
        return 1;
    }
    if (k68_strcmp(fn, "ABBREV") == 0) {
        int minl = (argc >= 3 && a2[0]) ? (int)arg_int(argc, argv, 2, l1) : l1;
        int ok = (l1 >= minl && l1 <= l0 && k68_memcmp(a0, a1, (size_t)l1) == 0);
        k68_strcpy(out, ok ? "1" : "0"); return 1;
    }
    if (k68_strcmp(fn, "COMPARE") == 0) {
        char pad = (argc >= 3 && a2[0]) ? a2[0] : ' ';
        int mx = l0 > l1 ? l0 : l1;
        for (int i = 0; i < mx; i++) {
            char c0 = i < l0 ? a0[i] : pad;
            char c1 = i < l1 ? a1[i] : pad;
            if (c0 != c1) { k68_snprintf(out, osz, "%d", i + 1); return 1; }
        }
        k68_strcpy(out, "0"); return 1;
    }
    if (k68_strcmp(fn, "COMPRESS") == 0) {
        const char *rm = (argc >= 2) ? a1 : " ";
        int oi = 0; out[0] = '\0';
        for (int i = 0; i < l0; i++) {
            if (!k68_strchr(rm, a0[i])) put_ch(out, osz, &oi, a0[i]);
        }
        return 1;
    }
    if (k68_strcmp(fn, "CHANGESTR") == 0) {
        if (l0 == 0) { k68_strncpy(out, a1, osz); return 1; }
        int l2 = (int)k68_strlen(a2);
        int oi = 0; out[0] = '\0';
        for (int i = 0; i < l1; ) {
            if (i + l0 <= l1 && k68_memcmp(a1 + i, a0, (size_t)l0) == 0) {
                for (int k = 0; k < l2; k++) put_ch(out, osz, &oi, a2[k]);
                i += l0;
            } else {
                put_ch(out, osz, &oi, a1[i++]);
            }
        }
        return 1;
    }
    if (k68_strcmp(fn, "COUNTSTR") == 0) {
        int cnt = 0;
        if (l0 > 0) {
            for (int i = 0; i + l0 <= l1; ) {
                if (k68_memcmp(a1 + i, a0, (size_t)l0) == 0) { cnt++; i += l0; }
                else i++;
            }
        }
        k68_snprintf(out, osz, "%d", cnt);
        return 1;
    }
    if (k68_strcmp(fn, "POS") == 0) {
        int start = (int)arg_int(argc, argv, 2, 1); if (start < 1) start = 1;
        if (start - 1 >= l1 || l0 == 0) { k68_strcpy(out, "0"); return 1; }
        const char *f = k68_strstr(a1 + (start - 1), a0);
        k68_snprintf(out, osz, "%d", f ? (int)(f - a1) + 1 : 0); return 1;
    }
    if (k68_strcmp(fn, "INDEX") == 0) {
        int start = (int)arg_int(argc, argv, 2, 1); if (start < 1) start = 1;
        if (start - 1 >= l0 || l1 == 0) { k68_strcpy(out, "0"); return 1; }
        const char *f = k68_strstr(a0 + (start - 1), a1);
        k68_snprintf(out, osz, "%d", f ? (int)(f - a0) + 1 : 0); return 1;
    }
    if (k68_strcmp(fn, "LASTPOS") == 0) {
        int start = (argc >= 3 && a2[0]) ? (int)arg_int(argc, argv, 2, l1) : l1;
        if (l0 == 0 || start < 1) { k68_strcpy(out, "0"); return 1; }
        if (start > l1) start = l1;
        for (int i = start - l0; i >= 0; i--) {
            if (k68_memcmp(a1 + i, a0, (size_t)l0) == 0) { k68_snprintf(out, osz, "%d", i + 1); return 1; }
        }
        k68_strcpy(out, "0"); return 1;
    }
    if (k68_strcmp(fn, "INSERT") == 0) {
        int n = (int)arg_int(argc, argv, 2, 0); if (n < 0) n = 0;
        int len = (argc >= 4 && a3[0]) ? (int)arg_int(argc, argv, 3, l0) : l0;
        char pad = (argc >= 5 && argv[4][0]) ? argv[4][0] : ' ';
        int oi = 0; out[0] = '\0';
        for (int i = 0; i < n; i++) put_ch(out, osz, &oi, i < l1 ? a1[i] : pad);
        for (int i = 0; i < len; i++) put_ch(out, osz, &oi, i < l0 ? a0[i] : pad);
        for (int i = n; i < l1; i++) put_ch(out, osz, &oi, a1[i]);
        return 1;
    }
    if (k68_strcmp(fn, "OVERLAY") == 0) {
        int n = (int)arg_int(argc, argv, 2, 1); if (n < 1) n = 1;
        int len = (argc >= 4 && a3[0]) ? (int)arg_int(argc, argv, 3, l0) : l0;
        char pad = (argc >= 5 && argv[4][0]) ? argv[4][0] : ' ';
        int total = l1 > (n - 1 + len) ? l1 : (n - 1 + len);
        int oi = 0; out[0] = '\0';
        for (int i = 0; i < total; i++) {
            if (i >= n - 1 && i < n - 1 + len) {
                int j = i - (n - 1);
                put_ch(out, osz, &oi, j < l0 ? a0[j] : pad);
            } else {
                put_ch(out, osz, &oi, i < l1 ? a1[i] : pad);
            }
        }
        return 1;
    }
    if (k68_strcmp(fn, "DELSTR") == 0) {
        int n = (int)arg_int(argc, argv, 1, 1); if (n < 1) n = 1;
        int len = (argc >= 3 && a2[0]) ? (int)arg_int(argc, argv, 2, l0) : (l0 - n + 1);
        int oi = 0; out[0] = '\0';
        for (int i = 0; i < l0; i++) {
            if (i >= n - 1 && i < n - 1 + len) continue;
            put_ch(out, osz, &oi, a0[i]);
        }
        return 1;
    }
    if (k68_strcmp(fn, "SPACE") == 0) {
        int gap = (argc >= 2 && a1[0]) ? (int)arg_int(argc, argv, 1, 1) : 1;
        if (gap < 0) gap = 0;
        char pad = (argc >= 3 && a2[0]) ? a2[0] : ' ';
        int wc = word_count(a0), oi = 0; out[0] = '\0';
        for (int w = 1; w <= wc; w++) {
            if (w > 1) for (int g = 0; g < gap; g++) put_ch(out, osz, &oi, pad);
            const char *ws = NULL; int wl = 0;
            word_locate(a0, w, &ws, &wl);
            for (int k = 0; k < wl; k++) put_ch(out, osz, &oi, ws[k]);
        }
        return 1;
    }
    if (k68_strcmp(fn, "TRANSLATE") == 0) {
        if (argc == 1) { k68_strncpy(out, a0, osz); rx_str_upper(out); return 1; }
        char pad = (argc >= 4 && a3[0]) ? a3[0] : ' ';
        int oi = 0; out[0] = '\0';
        if (argc == 2) {
            /* Default in_tbl is 0x00..0xFF */
            for (int i = 0; i < l0; i++) {
                int idx = (int)(uint8_t)a0[i];
                put_ch(out, osz, &oi, idx < l1 ? a1[idx] : pad);
            }
            return 1;
        }
        int l2 = (int)k68_strlen(a2);
        for (int i = 0; i < l0; i++) {
            const char *f = l2 ? k68_strchr(a2, a0[i]) : NULL;
            if (f) { int idx = (int)(f - a2); put_ch(out, osz, &oi, idx < l1 ? a1[idx] : pad); }
            else put_ch(out, osz, &oi, a0[i]);
        }
        return 1;
    }
    if (k68_strcmp(fn, "VERIFY") == 0) {
        int match = (argc >= 3 && to_up(a2[0]) == 'M') ? 1 : 0;
        int start = (int)arg_int(argc, argv, 3, 1); if (start < 1) start = 1;
        for (int i = start - 1; i < l0; i++) {
            int in = (k68_strchr(a1, a0[i]) != NULL);
            if ((match && in) || (!match && !in)) { k68_snprintf(out, osz, "%d", i + 1); return 1; }
        }
        k68_strcpy(out, "0"); return 1;
    }
    if (k68_strcmp(fn, "WORDS") == 0) { k68_snprintf(out, osz, "%d", word_count(a0)); return 1; }
    if (k68_strcmp(fn, "WORD") == 0) {
        int n = (int)arg_int(argc, argv, 1, 1);
        const char *ws = NULL; int wl = 0;
        if (!word_locate(a0, n, &ws, &wl)) { out[0] = '\0'; return 1; }
        if (wl >= (int)osz) wl = (int)osz - 1;
        k68_memcpy(out, ws, (size_t)wl); out[wl] = '\0'; return 1;
    }
    if (k68_strcmp(fn, "WORDINDEX") == 0) {
        int n = (int)arg_int(argc, argv, 1, 1);
        const char *ws = NULL; int wl = 0;
        k68_snprintf(out, osz, "%d", word_locate(a0, n, &ws, &wl) ? (int)(ws - a0) + 1 : 0); return 1;
    }
    if (k68_strcmp(fn, "WORDLENGTH") == 0) {
        int n = (int)arg_int(argc, argv, 1, 1);
        const char *ws = NULL; int wl = 0;
        k68_snprintf(out, osz, "%d", word_locate(a0, n, &ws, &wl) ? wl : 0); return 1;
    }
    if (k68_strcmp(fn, "SUBWORD") == 0) {
        int n = (int)arg_int(argc, argv, 1, 1);
        int wc = word_count(a0);
        int cnt = (argc >= 3 && a2[0]) ? (int)arg_int(argc, argv, 2, wc) : (wc - n + 1);
        out[0] = '\0'; int oi = 0;
        for (int i = 0; i < cnt && n + i <= wc; i++) {
            const char *ws = NULL; int wl = 0;
            if (!word_locate(a0, n + i, &ws, &wl)) break;
            if (i > 0) put_ch(out, osz, &oi, ' ');
            for (int k = 0; k < wl; k++) put_ch(out, osz, &oi, ws[k]);
        }
        return 1;
    }
    if (k68_strcmp(fn, "DELWORD") == 0) {
        int n = (int)arg_int(argc, argv, 1, 1);
        int wc = word_count(a0);
        int cnt = (argc >= 3 && a2[0]) ? (int)arg_int(argc, argv, 2, wc) : (wc - n + 1);
        out[0] = '\0'; int oi = 0, first = 1;
        for (int i = 1; i <= wc; i++) {
            if (i >= n && i < n + cnt) continue;
            const char *ws = NULL; int wl = 0;
            word_locate(a0, i, &ws, &wl);
            if (!first) put_ch(out, osz, &oi, ' ');
            first = 0;
            for (int k = 0; k < wl; k++) put_ch(out, osz, &oi, ws[k]);
        }
        return 1;
    }
    if (k68_strcmp(fn, "FIND") == 0) {
        k68_snprintf(out, osz, "%d", word_pos(a1, a0, 1)); return 1;
    }
    if (k68_strcmp(fn, "WORDPOS") == 0) {
        int st = (int)arg_int(argc, argv, 2, 1);
        k68_snprintf(out, osz, "%d", word_pos(a0, a1, st)); return 1;
    }
    if (k68_strcmp(fn, "HASH") == 0) {
        uint8_t h = 0; for (int i = 0; i < l0; i++) h = (uint8_t)(h + (uint8_t)a0[i]);
        k68_snprintf(out, osz, "%u", (unsigned)h); return 1;
    }
    return 0;
}

/* ==================== Conversion & Bitwise BIFs ==================== */
static int c2x_buf(const char *s, int slen, char *out, size_t osz) {
    int oi = 0; out[0] = '\0';
    for (int i = 0; i < slen && oi + 2 < (int)osz; i++) {
        uint8_t b = (uint8_t)s[i];
        out[oi++] = HEX_DIGITS[b >> 4];
        out[oi++] = HEX_DIGITS[b & 15];
    }
    out[oi] = '\0'; return oi;
}
static int x2c_buf(const char *s, uint8_t *out, int cap) {
    char clean[256]; int cl = 0;
    for (int i = 0; s[i] && cl < 255; i++) if (!is_ws(s[i])) clean[cl++] = s[i];
    clean[cl] = '\0';
    int oi = 0, i = 0;
    if (cl & 1) { int v = hex_val(clean[0]); if (v >= 0 && oi < cap) out[oi++] = (uint8_t)v; i = 1; }
    while (i + 1 < cl && oi < cap) {
        int hi = hex_val(clean[i]), lo = hex_val(clean[i + 1]);
        if (hi < 0 || lo < 0) break;
        out[oi++] = (uint8_t)((hi << 4) | lo); i += 2;
    }
    return oi;
}
static int b2c_buf(const char *s, uint8_t *out, int cap) {
    char clean[512]; int cl = 0;
    for (int i = 0; s[i] && cl < 511; i++) if (!is_ws(s[i])) clean[cl++] = s[i];
    int pad = (8 - (cl % 8)) % 8;
    int oi = 0, bit = 0, acc = 0;
    for (int i = 0; i < pad; i++) { acc <<= 1; bit++; }
    for (int i = 0; i < cl; i++) {
        if (clean[i] != '0' && clean[i] != '1') break;
        acc = (acc << 1) | (clean[i] - '0'); bit++;
        if (bit == 8) { if (oi < cap) out[oi++] = (uint8_t)acc; acc = 0; bit = 0; }
    }
    return oi;
}

static int bif_conv_bit(const char *fn, int argc, char **argv, char *out, size_t osz) {
    const char *a0 = arg_str(argc, argv, 0);
    const char *a1 = arg_str(argc, argv, 1);
    const char *a2 = arg_str(argc, argv, 2);
    int l0 = (int)k68_strlen(a0);

    if (k68_strcmp(fn, "D2X") == 0) {
        long v = arg_int(argc, argv, 0, 0);
        if (argc >= 2 && a1[0]) {
            int n = (int)arg_int(argc, argv, 1, 0);
            char tmp[20]; k68_snprintf(tmp, sizeof(tmp), "%X", (uint32_t)v);
            int tl = (int)k68_strlen(tmp), oi = 0; out[0] = '\0';
            if (n > tl) for (int i = 0; i < n - tl; i++) put_ch(out, osz, &oi, v < 0 ? 'F' : '0');
            int st = (tl > n) ? (tl - n) : 0;
            for (int i = st; i < tl; i++) put_ch(out, osz, &oi, tmp[i]);
        } else {
            k68_snprintf(out, osz, "%X", (uint32_t)v);
        }
        return 1;
    }
    if (k68_strcmp(fn, "X2D") == 0) {
        if (argc >= 2 && a1[0]) {
            int n = (int)arg_int(argc, argv, 1, 0);
            if (n <= 0) { k68_strcpy(out, "0"); return 1; }
            if (n > 8) n = 8;
            uint32_t v = (uint32_t)k68_strtol(a0, NULL, 16);
            int bits = n * 4;
            if (bits < 32) {
                uint32_t mask = (1U << bits) - 1U;
                v &= mask;
                if (v & (1U << (bits - 1))) {
                    int32_t sv = (int32_t)(v | ~mask);
                    k68_snprintf(out, osz, "%d", (int)sv);
                    return 1;
                }
            }
            k68_snprintf(out, osz, "%d", (int)(int32_t)v);
            return 1;
        }
        long v = k68_strtol(a0, NULL, 16);
        k68_snprintf(out, osz, "%d", (int)v); return 1;
    }
    if (k68_strcmp(fn, "C2X") == 0) { c2x_buf(a0, l0, out, osz); return 1; }
    if (k68_strcmp(fn, "X2C") == 0) {
        uint8_t buf[128]; int n = x2c_buf(a0, buf, (int)(osz - 1 < 127 ? osz - 1 : 127));
        k68_memcpy(out, buf, (size_t)n); out[n] = '\0'; return 1;
    }
    if (k68_strcmp(fn, "C2D") == 0) {
        int n = (argc >= 2 && a1[0]) ? (int)arg_int(argc, argv, 1, l0) : l0;
        if (n <= 0) { k68_strcpy(out, "0"); return 1; }
        if (n > 4) n = 4;
        uint32_t v = 0;
        int start = (l0 > n) ? (l0 - n) : 0;
        int take = l0 - start;
        for (int i = 0; i < take; i++) v = (v << 8) | (uint8_t)a0[start + i];
        if (argc >= 2 && a1[0]) {
            int bits = n * 8;
            if (bits < 32 && (v & (1U << (bits - 1)))) {
                uint32_t mask = (1U << bits) - 1U;
                k68_snprintf(out, osz, "%d", (int)(int32_t)(v | ~mask));
                return 1;
            }
            k68_snprintf(out, osz, "%d", (int)(int32_t)v);
            return 1;
        }
        k68_snprintf(out, osz, "%u", (unsigned)v); return 1;
    }
    if (k68_strcmp(fn, "D2C") == 0) {
        uint32_t v = (uint32_t)arg_int(argc, argv, 0, 0);
        int n;
        if (argc >= 2 && a1[0]) {
            n = (int)arg_int(argc, argv, 1, 1);
        } else {
            if (v <= 0xFFU) n = 1;
            else if (v <= 0xFFFFU) n = 2;
            else if (v <= 0xFFFFFFU) n = 3;
            else n = 4;
        }
        if (n < 0) n = 0;
        if (n > 4) n = 4;
        for (int i = 0; i < n && i + 1 < (int)osz; i++) out[i] = (char)((v >> (8 * (n - 1 - i))) & 0xFF);
        out[n] = '\0'; return 1;
    }
    if (k68_strcmp(fn, "C2B") == 0) {
        int oi = 0; out[0] = '\0';
        for (int i = 0; i < l0; i++) {
            uint8_t b = (uint8_t)a0[i];
            for (int k = 7; k >= 0; k--) put_ch(out, osz, &oi, (b & (1U << k)) ? '1' : '0');
        }
        return 1;
    }
    if (k68_strcmp(fn, "B2C") == 0) {
        uint8_t buf[128]; int n = b2c_buf(a0, buf, (int)(osz - 1 < 127 ? osz - 1 : 127));
        k68_memcpy(out, buf, (size_t)n); out[n] = '\0'; return 1;
    }
    if (k68_strcmp(fn, "X2B") == 0) {
        uint8_t buf[64]; int n = x2c_buf(a0, buf, 64), oi = 0; out[0] = '\0';
        for (int i = 0; i < n; i++) for (int k = 7; k >= 0; k--) put_ch(out, osz, &oi, (buf[i] & (1U << k)) ? '1' : '0');
        return 1;
    }
    if (k68_strcmp(fn, "B2X") == 0) {
        uint8_t buf[64]; int n = b2c_buf(a0, buf, 64);
        c2x_buf((const char *)buf, n, out, osz); return 1;
    }
    if (k68_strcmp(fn, "B2D") == 0) {
        uint32_t v = 0;
        for (int i = 0; a0[i]; i++) if (a0[i] == '0' || a0[i] == '1') v = (v << 1) | (uint32_t)(a0[i] - '0');
        k68_snprintf(out, osz, "%u", (unsigned)v); return 1;
    }
    if (k68_strcmp(fn, "D2B") == 0) {
        uint32_t v = (uint32_t)arg_int(argc, argv, 0, 0);
        int started = 0, oi = 0; out[0] = '\0';
        for (int k = 31; k >= 0; k--) {
            int bit = (v >> k) & 1;
            if (bit || started || k == 0) { started = 1; put_ch(out, osz, &oi, bit ? '1' : '0'); }
        }
        return 1;
    }
    if (k68_strcmp(fn, "BITAND") == 0 || k68_strcmp(fn, "BITOR") == 0 || k68_strcmp(fn, "BITXOR") == 0) {
        int l1 = (int)k68_strlen(a1);
        int mx = l0 > l1 ? l0 : l1;
        char pad = (argc >= 3 && a2[0]) ? a2[0] : (fn[3] == 'A' ? (char)0xFF : (char)0x00);
        int oi = 0; out[0] = '\0';
        for (int i = 0; i < mx; i++) {
            uint8_t b0 = (uint8_t)(i < l0 ? a0[i] : pad);
            uint8_t b1 = (uint8_t)(i < l1 ? a1[i] : pad);
            uint8_t r = (fn[3] == 'A') ? (uint8_t)(b0 & b1) : (fn[3] == 'O') ? (uint8_t)(b0 | b1) : (uint8_t)(b0 ^ b1);
            put_ch(out, osz, &oi, (char)r);
        }
        return 1;
    }
    if (k68_strcmp(fn, "BITCHG") == 0 || k68_strcmp(fn, "BITCLR") == 0 || k68_strcmp(fn, "BITSET") == 0) {
        int bit = (int)arg_int(argc, argv, 1, 0);
        int byte_i = bit / 8, mask = 1 << (bit % 8);
        k68_strncpy(out, a0, osz);
        if (byte_i >= 0 && byte_i < l0 && byte_i + 1 < (int)osz) {
            if (fn[3] == 'C' && fn[4] == 'H') out[byte_i] = (char)(out[byte_i] ^ mask);
            else if (fn[3] == 'C') out[byte_i] = (char)(out[byte_i] & ~mask);
            else out[byte_i] = (char)(out[byte_i] | mask);
        }
        return 1;
    }
    if (k68_strcmp(fn, "BITTST") == 0) {
        int bit = (int)arg_int(argc, argv, 1, 0);
        int byte_i = bit / 8, mask = 1 << (bit % 8);
        k68_strcpy(out, (byte_i >= 0 && byte_i < l0 && ((uint8_t)a0[byte_i] & mask)) ? "1" : "0"); return 1;
    }
    if (k68_strcmp(fn, "BITCOMP") == 0) {
        int l1 = (int)k68_strlen(a1);
        int mx = l0 > l1 ? l0 : l1;
        char pad = (argc >= 3 && a2[0]) ? a2[0] : 0;
        for (int i = 0; i < mx; i++) {
            uint8_t b0 = (uint8_t)(i < l0 ? a0[i] : pad);
            uint8_t b1 = (uint8_t)(i < l1 ? a1[i] : pad);
            if (b0 != b1) {
                for (int k = 0; k < 8; k++) if (((b0 ^ b1) >> k) & 1) { k68_snprintf(out, osz, "%d", i * 8 + k); return 1; }
            }
        }
        k68_strcpy(out, "-1"); return 1;
    }
    if (k68_strcmp(fn, "DATATYPE") == 0) {
        double dv = 0.0;
        if (argc >= 2 && a1[0]) {
            char opt = to_up(a1[0]);
            int ok = 0;
            if (opt == 'N') ok = rx_is_num(a0, &dv);
            else if (opt == 'W') ok = rx_is_num(a0, &dv) && (dv == (double)(int64_t)dv);
            else if (opt == 'A') { ok = (l0 > 0); for (int i = 0; i < l0; i++) if (!((a0[i]>='0'&&a0[i]<='9')||(a0[i]>='A'&&a0[i]<='Z')||(a0[i]>='a'&&a0[i]<='z'))) ok = 0; }
            else if (opt == 'B') { ok = (l0 > 0); for (int i = 0; i < l0; i++) if (a0[i]!='0'&&a0[i]!='1'&&a0[i]!=' ') ok = 0; }
            else if (opt == 'X') { ok = (l0 > 0); for (int i = 0; i < l0; i++) if (hex_val(a0[i]) < 0 && a0[i] != ' ') ok = 0; }
            else if (opt == 'L') { ok = (l0 > 0); for (int i = 0; i < l0; i++) if (!(a0[i]>='a'&&a0[i]<='z')) ok = 0; }
            else if (opt == 'U') { ok = (l0 > 0); for (int i = 0; i < l0; i++) if (!(a0[i]>='A'&&a0[i]<='Z')) ok = 0; }
            else if (opt == 'M') { ok = (l0 > 0); for (int i = 0; i < l0; i++) if (!((a0[i]>='A'&&a0[i]<='Z')||(a0[i]>='a'&&a0[i]<='z'))) ok = 0; }
            else if (opt == 'S') {
                ok = (l0 > 0);
                for (int i = 0; i < l0; i++) if (!rx_is_symch_pub(a0[i])) { ok = 0; break; }
            }
            k68_strcpy(out, ok ? "1" : "0"); return 1;
        }
        k68_strcpy(out, rx_is_num(a0, &dv) ? "NUM" : "CHAR"); return 1;
    }
    return 0;
}

/* ==================== Math / Numeric BIFs ==================== */
static int bif_math(rx_ctx_t *ctx, const char *fn, int argc, char **argv, char *out, size_t osz) {
    int dig = ctx ? ctx->digits : 9;
    int feng = ctx ? ctx->form_eng : 0;
    if (k68_strcmp(fn, "ABS") == 0) { double v = arg_num(argc, argv, 0, 0.0); rx_fmt_num_ex(v < 0 ? -v : v, dig, feng, out, osz); return 1; }
    if (k68_strcmp(fn, "SIGN") == 0) { double v = arg_num(argc, argv, 0, 0.0); k68_strcpy(out, v < 0 ? "-1" : v > 0 ? "1" : "0"); return 1; }
    if (k68_strcmp(fn, "MAX") == 0) {
        double m = arg_num(argc, argv, 0, 0.0);
        for (int i = 1; i < argc; i++) { double v = arg_num(argc, argv, i, m); if (v > m) m = v; }
        rx_fmt_num_ex(m, dig, feng, out, osz); return 1;
    }
    if (k68_strcmp(fn, "MIN") == 0) {
        double m = arg_num(argc, argv, 0, 0.0);
        for (int i = 1; i < argc; i++) { double v = arg_num(argc, argv, i, m); if (v < m) m = v; }
        rx_fmt_num_ex(m, dig, feng, out, osz); return 1;
    }
    if (k68_strcmp(fn, "TRUNC") == 0) {
        double v = arg_num(argc, argv, 0, 0.0);
        int places = (argc >= 2 && argv[1][0]) ? (int)arg_int(argc, argv, 1, 0) : 0;
        if (places <= 0) { rx_fmt_num((double)(int64_t)v, dig, out, osz); return 1; }
        double p = 1.0; for (int i = 0; i < places && i < 9; i++) p *= 10.0;
        rx_fmt_num((double)(int64_t)(v * p) / p, dig, out, osz); return 1;
    }
    if (k68_strcmp(fn, "DIGITS") == 0) { k68_snprintf(out, osz, "%d", dig); return 1; }
    if (k68_strcmp(fn, "FORM") == 0)   { k68_strcpy(out, feng ? "ENGINEERING" : "SCIENTIFIC"); return 1; }
    if (k68_strcmp(fn, "FUZZ") == 0)   { k68_snprintf(out, osz, "%d", ctx ? ctx->fuzz : 0); return 1; }
    if (k68_strcmp(fn, "RANDOM") == 0) {
        long lo = 0, hi = 999;
        if (argc == 1) hi = arg_int(argc, argv, 0, 999);
        else if (argc >= 2) { lo = arg_int(argc, argv, 0, 0); hi = arg_int(argc, argv, 1, 999); }
        if (argc >= 3 && argv[2][0]) g_rng_state = (uint32_t)arg_int(argc, argv, 2, 1);
        long span = (hi >= lo) ? (hi - lo + 1) : 1;
        k68_snprintf(out, osz, "%d", (int)(lo + (long)(rx_rand_next() % (uint32_t)span)));
        return 1;
    }
    if (k68_strcmp(fn, "RANDU") == 0) {
        if (argc >= 1 && argv[0][0]) g_rng_state = (uint32_t)arg_int(argc, argv, 0, 1);
        double u = (double)(rx_rand_next() % 1000000U) / 1000000.0;
        rx_fmt_num(u, dig, out, osz); return 1;
    }
    return 0;
}

/* ==================== VFS File I/O BIFs ==================== */
static int bif_io(rx_ctx_t *ctx, const char *fn, int argc, char **argv, char *out, size_t osz) {
    const char *a0 = arg_str(argc, argv, 0);
    const char *a1 = arg_str(argc, argv, 1);
    const char *a2 = arg_str(argc, argv, 2);

    if (k68_strcmp(fn, "EXISTS") == 0) {
        fs_stat_t st;
        k68_strcpy(out, vfs_stat(a0, &st) == 0 ? "1" : "0"); return 1;
    }
    if (k68_strcmp(fn, "OPEN") == 0) {
        if (!a0[0] || !a1[0]) { rx_raise_cond(ctx, RX_COND_IOERR, 0, a1); k68_strcpy(out, "0"); return 1; }
        char mode = (argc >= 3 && a2[0]) ? to_up(a2[0]) : 'R';
        rx_file_t *old = find_rx_file(a0);
        if (old) { flush_rx_file(old); if (old->buf) k68_free(old->buf); old->used = 0; }
        rx_file_t *slot = NULL;
        for (int i = 0; i < RX_MAX_FILES; i++) if (!g_rx_files[i].used) { slot = &g_rx_files[i]; break; }
        if (!slot) { rx_raise_cond(ctx, RX_COND_IOERR, 0, a1); k68_strcpy(out, "0"); return 1; }
        slot->buf = (char *)k68_zalloc(RX_FILE_CAP);
        if (!slot->buf) { rx_raise_cond(ctx, RX_COND_IOERR, 0, a1); k68_strcpy(out, "0"); return 1; }
        uint32_t sz = 0;
        if (mode == 'R') {
            if (vfs_read_all(a1, slot->buf, RX_FILE_CAP - 1, &sz) != 0) {
                k68_free(slot->buf); slot->buf = NULL;
                rx_raise_cond(ctx, RX_COND_IOERR, 0, a1);
                k68_strcpy(out, "0"); return 1;
            }
            slot->len = (int)sz; slot->pos = 0; slot->dirty = 0;
        } else if (mode == 'A') {
            if (vfs_read_all(a1, slot->buf, RX_FILE_CAP - 1, &sz) == 0) slot->len = (int)sz;
            else slot->len = 0;
            slot->pos = slot->len; slot->dirty = 0;
        } else {
            mode = 'W'; slot->len = 0; slot->pos = 0; slot->dirty = 1;
        }
        slot->used = 1; slot->mode = mode;
        k68_strncpy(slot->logical, a0, sizeof(slot->logical));
        k68_strncpy(slot->path, a1, sizeof(slot->path));
        k68_strcpy(out, "1"); return 1;
    }
    if (k68_strcmp(fn, "CLOSE") == 0) {
        rx_file_t *f = find_rx_file(a0);
        if (!f) { k68_strcpy(out, "0"); return 1; }
        int rc = flush_rx_file(f);
        if (f->buf) k68_free(f->buf);
        f->buf = NULL; f->used = 0;
        k68_strcpy(out, rc == 0 ? "1" : "0"); return 1;
    }
    if (k68_strcmp(fn, "READLN") == 0) {
        if (k68_stricmp(a0, "STDIN") == 0) {
            kcon_readline(out, (int)(osz - 1));
            return 1;
        }
        rx_file_t *f = find_rx_file(a0);
        if (!f || !f->buf || f->pos >= f->len) { out[0] = '\0'; return 1; }
        int oi = 0; out[0] = '\0';
        while (f->pos < f->len) {
            char c = f->buf[f->pos++];
            if (c == '\n') break;
            if (c != '\r') put_ch(out, osz, &oi, c);
        }
        return 1;
    }
    if (k68_strcmp(fn, "WRITELN") == 0) {
        if (k68_stricmp(a0, "STDOUT") == 0) {
            kcon_printf("%s\n", a1);
            k68_snprintf(out, osz, "%d", (int)k68_strlen(a1) + 1);
            return 1;
        }
        rx_file_t *f = find_rx_file(a0);
        if (!f || !f->buf || f->mode == 'R') { k68_strcpy(out, "0"); return 1; }
        int wl = (int)k68_strlen(a1);
        int wrote = 0;
        for (int i = 0; i < wl && f->pos < RX_FILE_CAP - 2; i++) { f->buf[f->pos++] = a1[i]; wrote++; }
        if (f->pos < RX_FILE_CAP - 1) { f->buf[f->pos++] = '\n'; wrote++; }
        if (f->pos > f->len) f->len = f->pos;
        f->buf[f->len] = '\0'; f->dirty = 1;
        flush_rx_file(f);
        k68_snprintf(out, osz, "%d", wrote); return 1;
    }
    if (k68_strcmp(fn, "READCH") == 0) {
        int n = (argc >= 2 && a1[0]) ? (int)arg_int(argc, argv, 1, 1) : 1;
        if (k68_stricmp(a0, "STDIN") == 0) {
            int oi = 0; out[0] = '\0';
            for (int i = 0; i < n; i++) {
                int ch = kcon_try_getc();
                if (ch < 0) break;
                put_ch(out, osz, &oi, (char)ch);
            }
            return 1;
        }
        rx_file_t *f = find_rx_file(a0);
        if (!f || !f->buf || f->pos >= f->len || n <= 0) { out[0] = '\0'; return 1; }
        int oi = 0; out[0] = '\0';
        while (f->pos < f->len && oi < n) put_ch(out, osz, &oi, f->buf[f->pos++]);
        return 1;
    }
    if (k68_strcmp(fn, "WRITECH") == 0) {
        if (k68_stricmp(a0, "STDOUT") == 0) {
            kcon_puts(a1);
            k68_snprintf(out, osz, "%d", (int)k68_strlen(a1));
            return 1;
        }
        rx_file_t *f = find_rx_file(a0);
        if (!f || !f->buf || f->mode == 'R') { k68_strcpy(out, "0"); return 1; }
        int wl = (int)k68_strlen(a1), wrote = 0;
        for (int i = 0; i < wl && f->pos < RX_FILE_CAP - 1; i++) { f->buf[f->pos++] = a1[i]; wrote++; }
        if (f->pos > f->len) f->len = f->pos;
        f->buf[f->len] = '\0'; f->dirty = 1;
        flush_rx_file(f);
        k68_snprintf(out, osz, "%d", wrote); return 1;
    }
    if (k68_strcmp(fn, "SEEK") == 0) {
        rx_file_t *f = find_rx_file(a0);
        if (!f) { k68_strcpy(out, "0"); return 1; }
        long off = arg_int(argc, argv, 1, 0);
        char anc = (argc >= 3 && a2[0]) ? to_up(a2[0]) : 'C';
        long np = (anc == 'B') ? off : (anc == 'E') ? ((long)f->len + off) : ((long)f->pos + off);
        if (np < 0) np = 0;
        if (np > f->len) np = f->len;
        f->pos = (int)np;
        k68_snprintf(out, osz, "%d", f->pos); return 1;
    }
    if (k68_strcmp(fn, "EOF") == 0) {
        rx_file_t *f = find_rx_file(a0);
        k68_strcpy(out, (!f || f->pos >= f->len) ? "1" : "0"); return 1;
    }
    if (k68_strcmp(fn, "LINES") == 0) {
        rx_file_t *f = find_rx_file(a0);
        if (!f || !f->buf || f->pos >= f->len) { k68_strcpy(out, "0"); return 1; }
        int lc = 0;
        for (int i = f->pos; i < f->len; i++) if (f->buf[i] == '\n') lc++;
        if (f->len > f->pos && f->buf[f->len - 1] != '\n') lc++;
        k68_snprintf(out, osz, "%d", lc); return 1;
    }
    return 0;
}

/* ==================== Date Conversion Helper ==================== */
static int32_t ymd_to_days(int32_t y, uint32_t m, uint32_t d) {
    y -= (m <= 2U) ? 1 : 0;
    int32_t era = (y >= 0 ? y : y - 399) / 400;
    uint32_t yoe = (uint32_t)(y - era * 400);
    uint32_t doy = (153U * (m + (m > 2U ? (uint32_t)-3 : 9U)) + 2U) / 5U + d - 1U;
    uint32_t doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return era * 146097 + (int32_t)doe - 719468; /* days since 1970-01-01 */
}

static int parse_indate_to_sec(const char *s, char fmt, uint32_t *out_sec) {
    if (!s || !s[0]) return 0;
    fmt = to_up(fmt ? fmt : 'N');
    int32_t y = 0; uint32_t m = 0, d = 0;
    if (fmt == 'S' && k68_strlen(s) >= 8) {
        y = (s[0]-'0')*1000 + (s[1]-'0')*100 + (s[2]-'0')*10 + (s[3]-'0');
        m = (uint32_t)((s[4]-'0')*10 + (s[5]-'0'));
        d = (uint32_t)((s[6]-'0')*10 + (s[7]-'0'));
    } else if (fmt == 'I' && k68_strlen(s) >= 10) {
        y = (s[0]-'0')*1000 + (s[1]-'0')*100 + (s[2]-'0')*10 + (s[3]-'0');
        m = (uint32_t)((s[5]-'0')*10 + (s[6]-'0'));
        d = (uint32_t)((s[8]-'0')*10 + (s[9]-'0'));
    } else if (fmt == 'B') {
        int32_t bd = (int32_t)k68_atoi(s);
        int32_t unix_d = bd - 719162;
        if (unix_d < 0) return 0;
        *out_sec = (uint32_t)unix_d * 86400U;
        return 1;
    } else if (fmt == 'C') {
        uint32_t ad = (uint32_t)k68_atoi(s);
        *out_sec = 252460800U + ad * 86400U;
        return 1;
    } else if (fmt == 'N') {
        static const char *const ms[12] = {"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};
        const char *ws = NULL; int wl = 0;
        if (!word_locate(s, 1, &ws, &wl)) return 0;
        d = (uint32_t)k68_atoi(ws);
        if (!word_locate(s, 2, &ws, &wl) || wl < 3) return 0;
        for (int i = 0; i < 12; i++) if (k68_strnicmp(ws, ms[i], 3) == 0) { m = (uint32_t)(i + 1); break; }
        if (!word_locate(s, 3, &ws, &wl)) return 0;
        y = k68_atoi(ws);
    } else {
        return 0;
    }
    if (m < 1U || m > 12U || d < 1U || d > 31U) return 0;
    int32_t unix_d = ymd_to_days(y, m, d);
    if (unix_d < 0) return 0;
    *out_sec = (uint32_t)unix_d * 86400U;
    return 1;
}

/* ==================== System / Environment / Core ARexx BIFs ==================== */
static int bif_sys(rx_ctx_t *ctx, const char *fn, int argc, char **argv, const uint8_t *present, char *out, size_t osz) {
    const char *a0 = arg_str(argc, argv, 0);
    const char *a1 = arg_str(argc, argv, 1);
    const char *a2 = arg_str(argc, argv, 2);
    const char *a3 = arg_str(argc, argv, 3);

    if (k68_strcmp(fn, "ADDRESS") == 0) {
        k68_strncpy(out, ctx ? ctx->address : "COMMAND", osz); return 1;
    }
    if (k68_strcmp(fn, "EXTERNALS") == 0) {
        k68_strcpy(out, "0"); return 1;
    }
    if (k68_strcmp(fn, "CONDITION") == 0) {
        if (!ctx) { out[0] = '\0'; return 1; }
        char opt = (argc >= 1 && a0[0]) ? to_up(a0[0]) : 'I';
        if (opt == 'C') k68_strncpy(out, ctx->last_cond_name, osz);
        else if (opt == 'D') k68_strncpy(out, ctx->last_cond_desc, osz);
        else if (opt == 'S') k68_strncpy(out, ctx->last_cond_stat, osz);
        else k68_strncpy(out, ctx->last_cond_inst, osz);
        return 1;
    }
    if (k68_strcmp(fn, "ARG") == 0) {
        rx_frame_t *fr = (ctx && ctx->fp >= 0) ? ctx->frames[ctx->fp] : NULL;
        if (!fr) { out[0] = '\0'; return 1; }
        if (argc == 0 || !a0[0]) { k68_snprintf(out, osz, "%d", fr->nargs); return 1; }
        int idx = (int)arg_int(argc, argv, 0, 1);
        int has = (idx >= 1 && idx <= fr->nargs && fr->arg_present[idx - 1]);
        if (argc >= 2 && a1[0]) {
            char opt = to_up(a1[0]);
            if (opt == 'E') { k68_strcpy(out, has ? "1" : "0"); return 1; }
            if (opt == 'O') { k68_strcpy(out, has ? "0" : "1"); return 1; }
        }
        k68_strncpy(out, (idx >= 1 && idx <= fr->nargs) ? fr->arg_strs[idx - 1] : "", osz); return 1;
    }
    if (k68_strcmp(fn, "DATE") == 0) {
        static const char *const mon_short[12] = {
            "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"
        };
        static const char *const mon_full[12] = {
            "January","February","March","April","May","June",
            "July","August","September","October","November","December"
        };
        static const char *const wdays[7] = {
            "Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"
        };
        static const uint16_t mdays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
        uint32_t sec = k68_rtc_now_sec();
        if (argc >= 2 && a1[0]) {
            char inf = (argc >= 3 && a2[0]) ? a2[0] : 'N';
            if (!parse_indate_to_sec(a1, inf, &sec)) { out[0] = '\0'; return 1; }
        }
        int32_t z = (int32_t)(sec / 86400U) + 719468;
        int32_t era = (z >= 0 ? z : z - 146096) / 146097;
        uint32_t doe = (uint32_t)(z - era * 146097);
        uint32_t yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
        int32_t yr = (int32_t)yoe + era * 400;
        uint32_t doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
        uint32_t mp = (5U * doy + 2U) / 153U;
        uint32_t dd = doy - (153U * mp + 2U) / 5U + 1U;
        uint32_t mm = (mp < 10U) ? (mp + 3U) : (mp - 9U);
        if (mm <= 2U) yr += 1;
        uint32_t wday = (uint32_t)(((sec / 86400U) + 4U) % 7U);
        uint32_t leap = ((yr % 400 == 0) || ((yr % 4 == 0) && (yr % 100 != 0))) ? 1U : 0U;
        uint32_t jday = dd;
        for (uint32_t k = 0; k + 1U < mm; k++) jday += mdays[k] + (k == 1U ? leap : 0U);
        uint32_t bdays = (uint32_t)(sec / 86400U) + 719162U;
        uint32_t adays = (sec >= 252460800U) ? ((sec - 252460800U) / 86400U) : 0U;
        char opt = (argc >= 1 && a0[0]) ? to_up(a0[0]) : 'N';
        if (opt == 'S') k68_snprintf(out, osz, "%04d%02u%02u", yr, (unsigned)mm, (unsigned)dd);
        else if (opt == 'U') k68_snprintf(out, osz, "%02u/%02u/%02d", (unsigned)mm, (unsigned)dd, yr % 100);
        else if (opt == 'E') k68_snprintf(out, osz, "%02u/%02u/%02d", (unsigned)dd, (unsigned)mm, yr % 100);
        else if (opt == 'O') k68_snprintf(out, osz, "%02d/%02u/%02u", yr % 100, (unsigned)mm, (unsigned)dd);
        else if (opt == 'I') k68_snprintf(out, osz, "%04d-%02u-%02u", yr, (unsigned)mm, (unsigned)dd);
        else if (opt == 'B') k68_snprintf(out, osz, "%u", (unsigned)bdays);
        else if (opt == 'C') k68_snprintf(out, osz, "%u", (unsigned)adays);
        else if (opt == 'D') k68_snprintf(out, osz, "%u", (unsigned)jday);
        else if (opt == 'M') k68_snprintf(out, osz, "%s", mon_full[mm - 1U]);
        else if (opt == 'W') k68_snprintf(out, osz, "%s", wdays[wday]);
        else k68_snprintf(out, osz, "%u %s %04d", (unsigned)dd, mon_short[mm - 1U], yr);
        return 1;
    }
    if (k68_strcmp(fn, "TIME") == 0) {
        uint32_t sec = k68_rtc_now_sec();
        uint64_t up_ms = k68_uptime_ms();
        uint32_t tod = sec % 86400U;
        uint32_t hh = tod / 3600U, mm = (tod % 3600U) / 60U, ss = tod % 60U;
        char opt = (argc >= 1 && a0[0]) ? to_up(a0[0]) : 'N';
        if (opt == 'S') k68_snprintf(out, osz, "%u", (unsigned)tod);
        else if (opt == 'M') k68_snprintf(out, osz, "%u", (unsigned)(tod / 60U));
        else if (opt == 'H') k68_snprintf(out, osz, "%u", (unsigned)hh);
        else if (opt == 'C') {
            uint32_t ch = hh % 12U; if (ch == 0U) ch = 12U;
            k68_snprintf(out, osz, "%u:%02u%s", (unsigned)ch, (unsigned)mm, hh >= 12U ? "pm" : "am");
        } else if (opt == 'L') {
            k68_snprintf(out, osz, "%02u:%02u:%02u.%03u000", (unsigned)hh, (unsigned)mm, (unsigned)ss, (unsigned)(up_ms % 1000U));
        } else if (opt == 'E' || opt == 'R') {
            uint32_t cur = (uint32_t)up_ms;
            uint32_t t0 = ctx ? ctx->elapsed_t0_ms : 0U;
            uint32_t dms = cur - t0;
            if (opt == 'R' && ctx) ctx->elapsed_t0_ms = cur;
            k68_snprintf(out, osz, "%u.%03u", (unsigned)(dms / 1000U), (unsigned)(dms % 1000U));
        } else {
            k68_snprintf(out, osz, "%02u:%02u:%02u", (unsigned)hh, (unsigned)mm, (unsigned)ss);
        }
        return 1;
    }
    if (k68_strcmp(fn, "ERRORTEXT") == 0) {
        int code = (int)arg_int(argc, argv, 0, 0);
        const char *msg = rx_errortext_lookup(code);
        if (msg) k68_strncpy(out, msg, osz);
        else k68_snprintf(out, osz, "ARexx error %d", code);
        return 1;
    }
    if (k68_strcmp(fn, "GETCLIP") == 0) { rx_clip_get(a0, out, osz); return 1; }
    if (k68_strcmp(fn, "SETCLIP") == 0) {
        k68_strcpy(out, rx_clip_set(a0, argc >= 2 ? a1 : NULL) ? "1" : "0"); return 1;
    }
    if (k68_strcmp(fn, "SHOW") == 0) {
        out[0] = '\0';
        char opt = a0[0] ? to_up(a0[0]) : 'P';
        char pad = (argc >= 3 && a2[0]) ? a2[0] : ' ';
        char sbuf[2]; sbuf[0] = pad; sbuf[1] = '\0';
        if (opt == 'P') {
            if (argc >= 2 && a1[0]) {
                k68_strcpy(out, exec_find_port(a1) ? "1" : "0");
                return 1;
            }
            for (struct Node *n = g_sysbase->PortList.lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
                const char *nm = n->ln_Name ? n->ln_Name : "";
                if (!nm[0]) continue;
                if (out[0] && k68_strlen(out) + 1 < osz) k68_strcat(out, sbuf);
                if (k68_strlen(out) + k68_strlen(nm) + 1 < osz) k68_strcat(out, nm);
            }
        } else if (opt == 'L') {
            if (argc >= 2 && a1[0]) k68_strcpy(out, rx_lib_exists(a1) ? "1" : "0");
            else rx_lib_list_sep(out, osz, pad);
        } else if (opt == 'C') {
            if (argc >= 2 && a1[0]) { char tmp[16]; k68_strcpy(out, rx_clip_get(a1, tmp, sizeof(tmp)) ? "1" : "0"); }
            else {
                rx_clip_list(out, osz);
                if (pad != ' ') {
                    for (char *q = out; *q; q++) if (*q == ' ') *q = pad;
                }
            }
        } else if (opt == 'F') {
            if (argc >= 2 && a1[0]) {
                k68_strcpy(out, find_rx_file(a1) ? "1" : "0");
                return 1;
            }
            for (int i = 0; i < RX_MAX_FILES; i++) {
                if (!g_rx_files[i].used) continue;
                if (out[0] && k68_strlen(out) + 1 < osz) k68_strcat(out, sbuf);
                if (k68_strlen(out) + k68_strlen(g_rx_files[i].logical) + 1 < osz) k68_strcat(out, g_rx_files[i].logical);
            }
        }
        return 1;
    }
    if (k68_strcmp(fn, "ADDLIB") == 0) {
        int prio   = (argc >= 2 && a1[0]) ? (int)arg_int(argc, argv, 1, 0) : 0;
        int offset = (argc >= 3 && a2[0]) ? (int)arg_int(argc, argv, 2, -30) : -30;
        int ver    = (argc >= 4 && a3[0]) ? (int)arg_int(argc, argv, 3, 0) : 0;
        k68_strcpy(out, rx_lib_add_ex(a0, prio, offset, ver) ? "1" : "0");
        return 1;
    }
    if (k68_strcmp(fn, "REMLIB") == 0) { k68_strcpy(out, rx_lib_rem(a0) ? "1" : "0"); return 1; }
    if (k68_strcmp(fn, "PRAGMA") == 0) {
        char k = a0[0] ? to_up(a0[0]) : 0;
        if (k == 'D') {
            k68_strncpy(out, g_cwd, osz);
            if (argc >= 2 && a1[0]) k68_strncpy(g_cwd, a1, 255);
            return 1;
        }
        if (k == 'I') {
            k68_snprintf(out, osz, "%08X", (unsigned)(uintptr_t)(g_sysbase ? g_sysbase->ThisTask : NULL));
            return 1;
        }
        if (k == 'S') {
            k68_snprintf(out, osz, "%u", (unsigned)g_pragma_stack);
            if (argc >= 2 && a1[0]) {
                long ns = arg_int(argc, argv, 1, (long)g_pragma_stack);
                if (ns >= 4096) g_pragma_stack = (uint32_t)ns;
            }
            return 1;
        }
        if (k == 'P') {
            int old_pri = (g_sysbase && g_sysbase->ThisTask) ? (int)g_sysbase->ThisTask->tc_Node.ln_Pri : 0;
            k68_snprintf(out, osz, "%d", old_pri);
            if (argc >= 2 && a1[0] && g_sysbase && g_sysbase->ThisTask) {
                long np = arg_int(argc, argv, 1, old_pri);
                if (np < -128) np = -128;
                if (np > 127) np = 127;
                g_sysbase->ThisTask->tc_Node.ln_Pri = (BYTE)np;
            }
            return 1;
        }
        if (k == 'W') {
            k68_strcpy(out, (ctx && ctx->pragma_win) ? "N" : "W");
            if (ctx && argc >= 2 && a1[0]) {
                ctx->pragma_win = (to_up(a1[0]) == 'N') ? 1U : 0U;
            }
            return 1;
        }
        out[0] = '\0'; return 1;
    }
    if (k68_strcmp(fn, "QUEUED") == 0) { k68_snprintf(out, osz, "%d", rx_queue_count()); return 1; }
    if (k68_strcmp(fn, "SOURCELINE") == 0) {
        if (!ctx) { out[0] = '\0'; return 1; }
        if (argc == 0 || !a0[0]) { k68_snprintf(out, osz, "%d", ctx->nsrc_lines); return 1; }
        int ln = (int)arg_int(argc, argv, 0, 1);
        k68_strncpy(out, (ln >= 1 && ln <= ctx->nsrc_lines && ctx->src_lines[ln - 1]) ? ctx->src_lines[ln - 1] : "", osz);
        return 1;
    }
    if (k68_strcmp(fn, "TRACE") == 0) {
        if (!ctx) { k68_strcpy(out, "N"); return 1; }
        size_t oi = 0;
        if (ctx->trace_inter && oi + 1 < osz) out[oi++] = '?';
        if (ctx->trace_inhibit && oi + 1 < osz) out[oi++] = '!';
        if (oi + 1 < osz) out[oi++] = ctx->trace_mode ? ctx->trace_mode : 'N';
        out[oi] = '\0';
        if (argc >= 1 && a0[0]) {
            const char *p = a0;
            while (*p == '?' || *p == '!') {
                if (*p == '?') ctx->trace_inter = (uint8_t)!ctx->trace_inter;
                else ctx->trace_inhibit = (uint8_t)!ctx->trace_inhibit;
                p++;
            }
            char c = to_up(*p);
            if (c == 'A' || c == 'C' || c == 'E' || c == 'F' || c == 'I' ||
                c == 'L' || c == 'N' || c == 'O' || c == 'R' || c == 'S') {
                ctx->trace_mode = c;
            }
        }
        return 1;
    }
    if (k68_strcmp(fn, "SYMBOL") == 0) {
        if (!a0[0]) { k68_strcpy(out, "BAD"); return 1; }
        for (const char *p = a0; *p; p++) {
            if (!rx_is_symch_pub(*p)) { k68_strcpy(out, "BAD"); return 1; }
        }
        if (!rx_is_alpha_pub(a0[0])) { k68_strcpy(out, "LIT"); return 1; }
        k68_strcpy(out, (ctx && rx_var_exists(ctx, a0)) ? "VAR" : "LIT");
        return 1;
    }
    if (k68_strcmp(fn, "VALUE") == 0) {
        if (argc >= 3 && a2[0]) {
            if (k68_stricmp(a2, "CLIPS") == 0) {
                rx_clip_get(a0, out, osz);
                if (argc >= 2 && (!present || present[1])) rx_clip_set(a0, a1);
                return 1;
            }
            if (k68_stricmp(a2, "ENVIRONMENT") == 0 || k68_stricmp(a2, "SYSTEM") == 0 || k68_stricmp(a2, "ENV") == 0) {
                char vp[128]; uint32_t got = 0;
                k68_snprintf(vp, sizeof(vp), "ENV:%s", a0);
                if (vfs_read_all(vp, out, (uint32_t)(osz - 1U), &got) == 0) {
                    out[got] = '\0';
                    while (got > 0 && (out[got - 1] == '\n' || out[got - 1] == '\r')) out[--got] = '\0';
                } else out[0] = '\0';
                if (argc >= 2 && (!present || present[1])) {
                    vfs_write_all(vp, a1, (uint32_t)k68_strlen(a1));
                }
                return 1;
            }
        }
        if (ctx) {
            int saved_nv = ctx->no_novalue_trap;
            ctx->no_novalue_trap = 1;
            char tmp[RX_VAL_SZ];
            k68_strncpy(out, rx_get_var(ctx, a0, tmp, sizeof(tmp)), osz);
            ctx->no_novalue_trap = saved_nv;
            if (argc >= 2 && (!present || present[1])) rx_set_var(ctx, a0, a1);
        } else {
            out[0] = '\0';
        }
        return 1;
    }
    if (k68_strcmp(fn, "STORAGE") == 0) {
        if (argc == 0 || !a0[0]) {
            k68_snprintf(out, osz, "%u", (unsigned)exec_avail_mem(MEMF_ANY));
            return 1;
        }
        uintptr_t addr = (uintptr_t)k68_strtol(a0, NULL, 16);
        int len = (argc >= 3 && a2[0]) ? (int)arg_int(argc, argv, 2, 0) : (argc >= 2 ? (int)k68_strlen(a1) : 1);
        char pad = (argc >= 4 && a3[0]) ? a3[0] : ' ';
        if (addr < 0x1000U || len < 0) { out[0] = '\0'; return 1; }
        int rlim = len < (int)osz - 1 ? len : (int)osz - 1;
        uint8_t *mem = (uint8_t *)addr;
        for (int i = 0; i < rlim; i++) out[i] = (char)mem[i];
        out[rlim] = '\0';
        if (argc >= 2) {
            int sl = (int)k68_strlen(a1);
            for (int i = 0; i < len; i++) mem[i] = (uint8_t)(i < sl ? a1[i] : pad);
        }
        return 1;
    }
    if (k68_strcmp(fn, "GETSPACE") == 0) {
        long sz = arg_int(argc, argv, 0, 0);
        if (sz <= 0 || sz > 16777216) { k68_strcpy(out, "00000000"); return 1; }
        APTR mem = exec_alloc_mem((ULONG)sz, MEMF_CLEAR);
        k68_snprintf(out, osz, "%08X", (unsigned)(uintptr_t)mem);
        return 1;
    }
    if (k68_strcmp(fn, "FREESPACE") == 0) {
        uintptr_t p = (uintptr_t)k68_strtol(a0, NULL, 16);
        long sz = arg_int(argc, argv, 1, 0);
        if (p && sz > 0) exec_free_mem((APTR)p, (ULONG)sz);
        k68_strcpy(out, "1");
        return 1;
    }
    if (k68_strcmp(fn, "EXPORT") == 0) {
        uintptr_t addr = (uintptr_t)k68_strtol(a0, NULL, 16);
        int len = (argc >= 3 && a2[0]) ? (int)arg_int(argc, argv, 2, 0) : (int)k68_strlen(a1);
        char pad = (argc >= 4 && a3[0]) ? a3[0] : ' ';
        if (!addr || len < 0 || len >= RX_VAL_SZ) { k68_strcpy(out, "0"); return 1; }
        uint8_t *dst = (uint8_t *)addr;
        int sl = (int)k68_strlen(a1);
        for (int i = 0; i < len; i++) dst[i] = (uint8_t)(i < sl ? a1[i] : pad);
        k68_snprintf(out, osz, "%d", len);
        return 1;
    }
    if (k68_strcmp(fn, "IMPORT") == 0) {
        uintptr_t addr = (uintptr_t)k68_strtol(a0, NULL, 16);
        int len = (argc >= 2 && a1[0]) ? (int)arg_int(argc, argv, 1, 0) : -1;
        if (!addr || addr < 0x1000U) { out[0] = '\0'; return 1; }
        const char *src = (const char *)addr;
        size_t i = 0;
        if (len < 0) {
            while (i + 1U < osz && src[i]) { out[i] = src[i]; i++; }
        } else {
            size_t lim = (size_t)len; if (lim >= osz) lim = osz - 1U;
            while (i < lim) { out[i] = src[i]; i++; }
        }
        out[i] = '\0';
        return 1;
    }
    if (k68_strcmp(fn, "XRANGE") == 0) {
        unsigned start = (argc >= 1 && a0[0]) ? (unsigned)(uint8_t)a0[0] : 0U;
        unsigned end   = (argc >= 2 && a1[0]) ? (unsigned)(uint8_t)a1[0] : 255U;
        size_t oi = 0;
        unsigned cur = start;
        while (oi + 1U < osz) {
            out[oi++] = (char)cur;
            if (cur == end) break;
            cur = (cur + 1U) & 0xFFU;
        }
        out[oi] = '\0';
        return 1;
    }
    if (k68_strcmp(fn, "FORMAT") == 0) {
        double v = arg_num(argc, argv, 0, 0.0);
        int before = (argc >= 2 && a1[0]) ? (int)arg_int(argc, argv, 1, 0) : 0;
        int after  = (argc >= 3 && a2[0]) ? (int)arg_int(argc, argv, 2, -1) : -1;
        if (after < 0) {
            char tmp[RX_VAL_SZ];
            rx_fmt_num_ex(v, ctx ? ctx->digits : 9, ctx ? ctx->form_eng : 0, tmp, sizeof(tmp));
            int tl = (int)k68_strlen(tmp);
            const char *dot = k68_strchr(tmp, '.');
            int ilen = dot ? (int)(dot - tmp) : tl;
            size_t oi = 0;
            for (int p = ilen; p < before && oi + 1U < osz; p++) out[oi++] = ' ';
            for (int i = 0; i < tl && oi + 1U < osz; i++) out[oi++] = tmp[i];
            out[oi] = '\0';
        } else {
            if (after > 9) after = 9;
            int neg = (v < 0.0) ? 1 : 0;
            if (neg) v = -v;
            uint32_t scale = 1U;
            for (int i = 0; i < after; i++) scale *= 10U;
            int64_t scaled = (int64_t)(v * (double)scale + 0.5);
            uint64_t ip = (uint64_t)scaled / scale;
            uint64_t fp = (uint64_t)scaled % scale;
            char ibuf[48];
            k68_snprintf(ibuf, sizeof(ibuf), "%s%u", neg ? "-" : "", (unsigned)ip);
            int ilen = (int)k68_strlen(ibuf);
            size_t oi = 0;
            for (int p = ilen; p < before && oi + 1U < osz; p++) out[oi++] = ' ';
            for (int i = 0; i < ilen && oi + 1U < osz; i++) out[oi++] = ibuf[i];
            if (after > 0 && oi + 2U < osz) {
                out[oi++] = '.';
                char tmp[16];
                uint64_t f = fp;
                for (int i = after - 1; i >= 0; i--) {
                    tmp[i] = (char)('0' + (f % 10U));
                    f /= 10U;
                }
                for (int i = 0; i < after && oi + 1U < osz; i++) out[oi++] = tmp[i];
            }
            out[oi] = '\0';
        }
        return 1;
    }
    return 0;
}

int rx_call_bif(rx_ctx_t *ctx, const char *fn, int argc, char **argv, const uint8_t *present, char *out, size_t osz) {
    if (out && osz) out[0] = '\0';
    if (bif_string(fn, argc, argv, out, osz)) return 1;
    if (bif_conv_bit(fn, argc, argv, out, osz)) return 1;
    if (bif_math(ctx, fn, argc, argv, out, osz)) return 1;
    if (bif_io(ctx, fn, argc, argv, out, osz)) return 1;
    if (bif_sys(ctx, fn, argc, argv, present, out, osz)) return 1;
    if (rx_lib_call_external(fn, argc, argv, out, osz)) return 1;
    return 0;
}
