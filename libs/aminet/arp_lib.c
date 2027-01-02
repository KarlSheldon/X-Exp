/* Clean-room arp.library v40.2 (AmigaDOS Replacement Project).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-276 (42 functions).
 */
#include "aminet_lib_common.h"

static struct Library *g_dos = NULL;
static struct Library *g_int = NULL;
static struct Library *g_asl = NULL;

struct Library *arp_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 40;
    lib->lib_Revision = 2;
    g_dos = am_OpenLibrary("dos.library", 36);
    return lib;
}

static int arp_is_ws(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static LONG arp_fmt(char *dst, LONG max, CONST_STRPTR fmt, const ULONG *args) {
    if (!dst || !fmt || max <= 0) return 0;
    LONG o = 0, ai = 0;
    while (*fmt && o + 1 < max) {
        if (*fmt != '%') { dst[o++] = *fmt++; continue; }
        fmt++;
        if (*fmt == '%') { dst[o++] = '%'; fmt++; continue; }
        if (*fmt == 'l') fmt++;
        char spec = *fmt ? *fmt++ : '\0';
        char tmp[32];
        const char *s = tmp;
        if (spec == 's') {
            s = args ? (const char *)(uintptr_t)args[ai++] : "";
            if (!s) s = "(null)";
        } else if (spec == 'c') {
            tmp[0] = (char)(args ? args[ai++] : 0);
            tmp[1] = '\0';
        } else if (spec == 'd' || spec == 'i') {
            LONG v = (LONG)(args ? args[ai++] : 0);
            int p = 0;
            if (v < 0) { tmp[p++] = '-'; v = -v; }
            am_ultoa((ULONG)v, tmp + p, 10);
        } else if (spec == 'u') {
            am_ultoa(args ? args[ai++] : 0, tmp, 10);
        } else if (spec == 'x' || spec == 'X' || spec == 'p') {
            am_ultoa(args ? args[ai++] : 0, tmp, 16);
        } else {
            tmp[0] = spec; tmp[1] = '\0';
        }
        while (*s && o + 1 < max) dst[o++] = *s++;
    }
    dst[o] = '\0';
    return o;
}

LONG c_ARP_Printf(CONST_STRPTR fmt, const ULONG *args) {
    char buf[512];
    LONG n = arp_fmt(buf, sizeof(buf), fmt, args);
    if (g_dos && n > 0) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        BPTR out = (BPTR)__amiga_lvo_call(g_dos, -60 /* Output */, &r);
        if (out) am_dos_Write(g_dos, out, buf, n);
    }
    return n;
}

LONG c_ARP_FPrintf(BPTR fh, CONST_STRPTR fmt, const ULONG *args) {
    char buf[512];
    LONG n = arp_fmt(buf, sizeof(buf), fmt, args);
    if (g_dos && fh && n > 0) return am_dos_Write(g_dos, fh, buf, n);
    return n;
}

LONG c_ARP_Puts(CONST_STRPTR s) {
    if (!s) return 0;
    LONG n = (LONG)am_strlen(s);
    if (g_dos) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        BPTR out = (BPTR)__amiga_lvo_call(g_dos, -60 /* Output */, &r);
        if (out) { am_dos_Write(g_dos, out, s, n); am_dos_Write(g_dos, out, "\n", 1); }
    }
    return n + 1;
}

LONG c_ARP_ReadLine(STRPTR buf) {
    if (!buf || !g_dos) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    BPTR in = (BPTR)__amiga_lvo_call(g_dos, -54 /* Input */, &r);
    if (!in) { buf[0] = '\0'; return 0; }
    LONG n = 0;
    char ch = 0;
    while (n < 255 && am_dos_Read(g_dos, in, &ch, 1) == 1) {
        if (ch == '\n') break;
        if (ch != '\r') buf[n++] = ch;
    }
    buf[n] = '\0';
    return n;
}

LONG c_ARP_GADS(STRPTR line, LONG len, CONST_STRPTR help, LONG *argv, CONST_STRPTR tmpl) {
    (void)help; (void)tmpl;
    if (!line || !argv) return -1;
    LONG i = 0, ac = 0;
    while (i < len && line[i] && ac < 16) {
        while (i < len && line[i] && arp_is_ws(line[i])) i++;
        if (i >= len || !line[i]) break;
        argv[ac++] = (LONG)(uintptr_t)&line[i];
        while (i < len && line[i] && !arp_is_ws(line[i])) i++;
        if (i < len && line[i]) line[i++] = '\0';
    }
    return ac;
}

LONG c_ARP_Atol(CONST_STRPTR s) { return am_atoi(s); }

ULONG c_ARP_EscapeString(STRPTR s) {
    if (!s) return 0;
    char *r = s, *w = s;
    while (*r) {
        if (*r == '*' && r[1]) {
            r++;
            if (*r == 'n' || *r == 'N') *w++ = '\n';
            else if (*r == 't' || *r == 'T') *w++ = '\t';
            else if (*r == 'e' || *r == 'E') *w++ = 0x1B;
            else *w++ = *r;
            r++;
        } else *w++ = *r++;
    }
    *w = '\0';
    return (ULONG)(w - s);
}

LONG c_ARP_CheckAbort(APTR func) {
    (void)func;
    if (!g_sysbase) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = 0; r.d[1] = 0x1000U; /* SIGBREAKF_CTRL_C */
    ULONG sigs = __amiga_lvo_call(g_sysbase, -306 /* SetSignal */, &r);
    return (sigs & 0x1000U) ? 1 : 0;
}
LONG c_ARP_CheckBreak(LONG mask, APTR func) {
    (void)func;
    if (!g_sysbase || !mask) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = 0; r.d[1] = (ULONG)mask;
    ULONG sigs = __amiga_lvo_call(g_sysbase, -306 /* SetSignal */, &r);
    return (LONG)(sigs & (ULONG)mask);
}

STRPTR c_ARP_Getenv(CONST_STRPTR var, STRPTR buf, LONG len) {
    if (!g_dos || !var || !buf || len <= 0) return NULL;
    LONG got = am_dos_GetVar(g_dos, var, buf, len, 0);
    return (got >= 0) ? buf : NULL;
}
BOOL c_ARP_Setenv(CONST_STRPTR var, CONST_STRPTR val) {
    if (!g_dos || !var) return FALSE;
    if (!val) { am_dos_DeleteVar(g_dos, var, 0); return TRUE; }
    return am_dos_SetVar(g_dos, var, val, (LONG)am_strlen(val), 0) ? TRUE : FALSE;
}

STRPTR c_ARP_FileRequest(APTR fr) {
    if (!fr) return NULL;
    if (!g_asl) g_asl = am_OpenLibrary("asl.library", 36);
    if (!g_asl) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = 0; r.a[0] = 0;
    APTR req = (APTR)(uintptr_t)__amiga_lvo_call(g_asl, -48 /* AllocAslRequest */, &r);
    if (!req) return NULL;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)req; r.a[1] = 0;
    BOOL ok = (BOOL)__amiga_lvo_call(g_asl, -60 /* AslRequest */, &r);
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)req;
    (void)__amiga_lvo_call(g_asl, -54 /* FreeAslRequest */, &r);
    return ok ? (STRPTR)fr : NULL;
}

void c_ARP_CloseWindowSafely(APTR win) {
    if (!win) return;
    if (!g_int) g_int = am_OpenLibrary("intuition.library", 36);
    if (!g_int) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    (void)__amiga_lvo_call(g_int, -72 /* CloseWindow */, &r);
}

APTR c_ARP_CreatePort(CONST_STRPTR name, LONG pri) {
    struct MsgPort *mp = (struct MsgPort *)am_AllocMem(sizeof(*mp), MEMF_PUBLIC | MEMF_CLEAR);
    if (!mp) return NULL;
    mp->mp_Node.ln_Type = 4 /* NT_MSGPORT */;
    mp->mp_Node.ln_Pri = (BYTE)pri;
    mp->mp_Node.ln_Name = (STRPTR)name;
    am_NewList(&mp->mp_MsgList);
    return mp;
}
void c_ARP_DeletePort(APTR mp) {
    if (mp) am_FreeMem(mp, sizeof(struct MsgPort));
}

BOOL c_ARP_PathName(BPTR lock, STRPTR buf, LONG comps) {
    (void)comps;
    if (!g_dos || !buf) return FALSE;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lock; r.d[2] = (ULONG)(uintptr_t)buf; r.d[3] = 256;
    return (BOOL)__amiga_lvo_call(g_dos, -402 /* NameFromLock */, &r);
}
LONG c_ARP_Assign(CONST_STRPTR name, CONST_STRPTR path) {
    if (!g_dos || !name) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r));
    if (!path) {
        r.d[1] = (ULONG)(uintptr_t)name; r.d[2] = 0;
        return __amiga_lvo_call(g_dos, -612 /* AssignLock */, &r) ? 0 : -1;
    }
    BPTR lk = am_dos_Lock(g_dos, path, -2);
    if (!lk) return -1;
    r.d[1] = (ULONG)(uintptr_t)name; r.d[2] = lk;
    return __amiga_lvo_call(g_dos, -612 /* AssignLock */, &r) ? 0 : -1;
}
APTR c_ARP_DosAllocMem(ULONG sz) {
    if (!sz) sz = 1;
    ULONG *p = (ULONG *)am_AllocMem(sz + 8, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    p[0] = sz + 8;
    return p + 2;
}
void c_ARP_DosFreeMem(APTR p) {
    if (!p) return;
    ULONG *b = ((ULONG *)p) - 2;
    if (b[0] >= 8) am_FreeMem(b, b[0]);
}
ULONG c_ARP_BtoCStr(STRPTR dst, ULONG bstr, LONG max) {
    if (!dst || max <= 0) return 0;
    const UBYTE *p = (const UBYTE *)(uintptr_t)(bstr << 2);
    if (!p) { dst[0] = '\0'; return 0; }
    LONG n = (LONG)p[0];
    if (n >= max) n = max - 1;
    memcpy(dst, p + 1, (unsigned long)n);
    dst[n] = '\0';
    return (ULONG)n;
}

static int arp_match_rec(const char *p, const char *s) {
    while (*p) {
        if (p[0] == '#' && p[1] == '?') {
            p += 2;
            while (*s) { if (arp_match_rec(p, s)) return 1; s++; }
            return arp_match_rec(p, s);
        }
        if (*p == '*') {
            p++;
            while (*s) { if (arp_match_rec(p, s)) return 1; s++; }
            return arp_match_rec(p, s);
        }
        if (*p == '?') {
            if (!*s) return 0;
            p++; s++; continue;
        }
        if (*p == '(') {
            const char *end = p + 1;
            int depth = 1;
            while (*end && depth > 0) {
                if (*end == '(') depth++;
                else if (*end == ')') depth--;
                if (depth > 0) end++;
            }
            if (!*end) return 0;
            const char *alt = p + 1;
            const char *rest = end + 1;
            while (alt <= end) {
                const char *bar = alt;
                int d2 = 0;
                while (bar < end && (*bar != '|' || d2 > 0)) {
                    if (*bar == '(') d2++;
                    else if (*bar == ')') d2--;
                    bar++;
                }
                char tmp[64];
                ULONG al = (ULONG)(bar - alt);
                if (al > 40) al = 40;
                memcpy(tmp, alt, al);
                am_strncpy(tmp + al, rest, sizeof(tmp) - al);
                if (arp_match_rec(tmp, s)) return 1;
                alt = bar + 1;
            }
            return 0;
        }
        if (am_tolower(*p) != am_tolower(*s)) return 0;
        p++; s++;
    }
    return (*s == '\0');
}

BOOL c_ARP_PreParse(CONST_STRPTR pat, STRPTR buf) {
    if (!pat || !buf) return FALSE;
    int wild = 0;
    while (*pat) {
        if (*pat == '?' || *pat == '*' || *pat == '#' || *pat == '(' || *pat == '~') wild = 1;
        *buf++ = *pat++;
    }
    *buf = '\0';
    return wild ? TRUE : FALSE;
}
BOOL c_ARP_PatternMatch(CONST_STRPTR pat, CONST_STRPTR str) {
    if (!pat || !str) return FALSE;
    return arp_match_rec(pat, str) ? TRUE : FALSE;
}
LONG c_ARP_FindFirst(CONST_STRPTR pat, APTR ap) { (void)pat; (void)ap; return -1; }
LONG c_ARP_FindNext(APTR ap) { (void)ap; return -1; }
void c_ARP_FreeAnchorChain(APTR ap) { (void)ap; }
LONG c_ARP_CompareLock(BPTR l1, BPTR l2) {
    if (!g_dos) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = l1; r.d[2] = l2;
    return (LONG)__amiga_lvo_call(g_dos, -240 /* SameLock */, &r);
}
APTR c_ARP_ArpAlloc(ULONG sz) { return c_ARP_DosAllocMem(sz); }
APTR c_ARP_ArpAllocMem(ULONG sz, ULONG flags) { (void)flags; return c_ARP_DosAllocMem(sz); }
BPTR c_ARP_ArpOpen(CONST_STRPTR name, LONG mode) { return g_dos ? am_dos_Open(g_dos, name, mode) : 0; }
BPTR c_ARP_ArpDupLock(BPTR lk) {
    if (!g_dos) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[1] = lk;
    return (BPTR)__amiga_lvo_call(g_dos, -96 /* DupLock */, &r);
}
BPTR c_ARP_ArpLock(CONST_STRPTR name, LONG mode) { return g_dos ? am_dos_Lock(g_dos, name, mode) : 0; }

STRPTR c_ARP_BaseName(CONST_STRPTR path) {
    if (!path) return "";
    const char *b = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == ':' || *p == '\\') b = p + 1;
    }
    return (STRPTR)b;
}
BOOL c_ARP_TackOn(STRPTR path, CONST_STRPTR file) {
    if (!path || !file) return FALSE;
    ULONG l = am_strlen(path);
    if (l > 0 && path[l - 1] != '/' && path[l - 1] != ':') {
        path[l++] = '/'; path[l] = '\0';
    }
    am_strcpy(path + l, file);
    return TRUE;
}
LONG c_ARP_SyncRun(CONST_STRPTR name, CONST_STRPTR args, BPTR in, BPTR out) {
    if (!g_dos || !name) return -1;
    char cmd[256];
    am_strncpy(cmd, name, sizeof(cmd));
    if (args && args[0]) { am_strcat(cmd, " "); am_strcat(cmd, args); }
    return am_dos_Execute(g_dos, cmd, in, out);
}
BOOL c_ARP_StamptoStr(APTR dt) { (void)dt; return TRUE; }
BOOL c_ARP_StrtoStamp(APTR dt) { (void)dt; return TRUE; }
LONG c_ARP_LMult(LONG a, LONG b) { return a * b; }
LONG c_ARP_LDiv(LONG a, LONG b) { return b ? (a / b) : 0; }
LONG c_ARP_LMod(LONG a, LONG b) { return b ? (a % b) : 0; }
LONG c_ARP_SPrintf(STRPTR dst, CONST_STRPTR fmt, const ULONG *args) {
    return arp_fmt(dst, 512, fmt, args);
}
LONG c_ARP_GetKeywordIndex(CONST_STRPTR kw, CONST_STRPTR tmpl) {
    if (!kw || !tmpl) return -1;
    LONG idx = 0;
    const char *p = tmpl;
    while (*p) {
        char tok[64]; int ti = 0;
        while (*p && *p != ',' && *p != '/' && ti < 63) tok[ti++] = *p++;
        tok[ti] = '\0';
        if (am_stricmp(kw, tok) == 0) return idx;
        while (*p && *p != ',') p++;
        if (*p == ',') p++;
        idx++;
    }
    return -1;
}
struct Library *c_ARP_OpenLibrary(CONST_STRPTR name, ULONG ver) {
    return am_OpenLibrary(name, ver);
}

AMINET_LIB_BASE_STUBS(arp, arp_init)
LVO_FN2(_arp_printf,  c_ARP_Printf,            "%a0", "%a1")
LVO_FN3(_arp_fprintf, c_ARP_FPrintf,           "%d0", "%a0", "%a1")
LVO_FN1(_arp_puts,    c_ARP_Puts,              "%a0")
LVO_FN1(_arp_readln,  c_ARP_ReadLine,          "%a0")
LVO_FN5(_arp_gads,    c_ARP_GADS,              "%a0", "%d0", "%a1", "%a2", "%a3")
LVO_FN1(_arp_atol,    c_ARP_Atol,              "%a0")
LVO_FN1(_arp_esc,     c_ARP_EscapeString,      "%a0")
LVO_FN1(_arp_chkabt,  c_ARP_CheckAbort,        "%a1")
LVO_FN2(_arp_chkbrk,  c_ARP_CheckBreak,        "%d1", "%a1")
LVO_FN3(_arp_getenv,  c_ARP_Getenv,            "%a0", "%a1", "%d0")
LVO_FN2(_arp_setenv,  c_ARP_Setenv,            "%a0", "%a1")
LVO_FN1(_arp_freq,    c_ARP_FileRequest,       "%a0")
LVO_FN1(_arp_cwin,    c_ARP_CloseWindowSafely, "%a0")
LVO_FN2(_arp_cport,   c_ARP_CreatePort,        "%a0", "%d0")
LVO_FN1(_arp_dport,   c_ARP_DeletePort,        "%a0")
LVO_FN3(_arp_pname,   c_ARP_PathName,          "%d0", "%a0", "%d1")
LVO_FN2(_arp_assign,  c_ARP_Assign,            "%a0", "%a1")
LVO_FN1(_arp_dalloc,  c_ARP_DosAllocMem,       "%d0")
LVO_FN1(_arp_dfree,   c_ARP_DosFreeMem,        "%a1")
LVO_FN3(_arp_b2c,     c_ARP_BtoCStr,           "%a0", "%d0", "%d1")
LVO_FN2(_arp_pre,     c_ARP_PreParse,          "%a0", "%a1")
LVO_FN2(_arp_pmatch,  c_ARP_PatternMatch,      "%a0", "%a1")
LVO_FN2(_arp_ffirst,  c_ARP_FindFirst,         "%a0", "%a1")
LVO_FN1(_arp_fnext,   c_ARP_FindNext,          "%a0")
LVO_FN1(_arp_fanchor, c_ARP_FreeAnchorChain,   "%a0")
LVO_FN2(_arp_cmplk,   c_ARP_CompareLock,       "%d0", "%d1")
LVO_FN1(_arp_aalloc,  c_ARP_ArpAlloc,          "%d0")
LVO_FN2(_arp_aamem,   c_ARP_ArpAllocMem,       "%d0", "%d1")
LVO_FN2(_arp_open,    c_ARP_ArpOpen,           "%d1", "%d2")
LVO_FN1(_arp_duplk,   c_ARP_ArpDupLock,        "%d1")
LVO_FN2(_arp_lock,    c_ARP_ArpLock,           "%d1", "%d2")
LVO_FN1(_arp_bname,   c_ARP_BaseName,          "%a0")
LVO_FN2(_arp_tack,    c_ARP_TackOn,            "%a0", "%a1")
LVO_FN4(_arp_srun,    c_ARP_SyncRun,           "%a0", "%a1", "%d0", "%d1")
LVO_FN1(_arp_st2s,    c_ARP_StamptoStr,        "%a0")
LVO_FN1(_arp_s2st,    c_ARP_StrtoStamp,        "%a0")
LVO_FN2(_arp_lmult,   c_ARP_LMult,             "%d0", "%d1")
LVO_FN2(_arp_ldiv,    c_ARP_LDiv,              "%d0", "%d1")
LVO_FN2(_arp_lmod,    c_ARP_LMod,              "%d0", "%d1")
LVO_FN3(_arp_sprintf, c_ARP_SPrintf,           "%a0", "%a1", "%a2")
LVO_FN2(_arp_kwidx,   c_ARP_GetKeywordIndex,   "%a0", "%a1")
LVO_FN2(_arp_oplib,   c_ARP_OpenLibrary,       "%a1", "%d0")

static const ULONG g_arp_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_arp_open_entry, (ULONG)_arp_close_entry, (ULONG)_arp_expunge_entry, (ULONG)_arp_extfunc_entry,
    (ULONG)_arp_printf,  /* -30 */  (ULONG)_arp_fprintf, /* -36 */
    (ULONG)_arp_puts,    /* -42 */  (ULONG)_arp_readln,  /* -48 */
    (ULONG)_arp_gads,    /* -54 */  (ULONG)_arp_atol,    /* -60 */
    (ULONG)_arp_esc,     /* -66 */  (ULONG)_arp_chkabt,  /* -72 */
    (ULONG)_arp_chkbrk,  /* -78 */  (ULONG)_arp_getenv,  /* -84 */
    (ULONG)_arp_setenv,  /* -90 */  (ULONG)_arp_freq,    /* -96 */
    (ULONG)_arp_cwin,    /* -102 */ (ULONG)_arp_cport,   /* -108 */
    (ULONG)_arp_dport,   /* -114 */ (ULONG)_arp_pname,   /* -120 */
    (ULONG)_arp_assign,  /* -126 */ (ULONG)_arp_dalloc,  /* -132 */
    (ULONG)_arp_dfree,   /* -138 */ (ULONG)_arp_b2c,     /* -144 */
    (ULONG)_arp_pre,     /* -150 */ (ULONG)_arp_pmatch,  /* -156 */
    (ULONG)_arp_ffirst,  /* -162 */ (ULONG)_arp_fnext,   /* -168 */
    (ULONG)_arp_fanchor, /* -174 */ (ULONG)_arp_cmplk,   /* -180 */
    (ULONG)_arp_aalloc,  /* -186 */ (ULONG)_arp_aamem,   /* -192 */
    (ULONG)_arp_open,    /* -198 */ (ULONG)_arp_duplk,   /* -204 */
    (ULONG)_arp_lock,    /* -210 */ (ULONG)_arp_bname,   /* -216 */
    (ULONG)_arp_tack,    /* -222 */ (ULONG)_arp_srun,    /* -228 */
    (ULONG)_arp_st2s,    /* -234 */ (ULONG)_arp_s2st,    /* -240 */
    (ULONG)_arp_lmult,   /* -246 */ (ULONG)_arp_ldiv,    /* -252 */
    (ULONG)_arp_lmod,    /* -258 */ (ULONG)_arp_sprintf, /* -264 */
    (ULONG)_arp_kwidx,   /* -270 */ (ULONG)_arp_oplib,   /* -276 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(arp, "arp.library", "arp 40.2 (Clean-Room)", 40)
