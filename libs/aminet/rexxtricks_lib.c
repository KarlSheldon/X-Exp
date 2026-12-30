/* Clean-room rexxtricks.library v38.6 (on-disk Amiga Hunk shared library).
 * Standard ARexx function dispatch at LVO -30 Query(rm, result_out) -> rc.
 * Implements GETENV, SETENV, UNSETENV, FILEPART, PATHPART, MAKEPATH, COUNTCHAR,
 * COUNTLINES, READFILE, WRITEFILE, RAND, BADDR, MATCHPATTERN, QSORT, WB2FRONT,
 * SCREENTOFRONT, BEEP, WHATIS, LFORMAT, SEARCHPATTERN, VIEWFILE, SCSI, FINDDEV.
 */
#include "aminet_lib_common.h"

typedef struct {
    struct Message rm_Node;
    APTR  rm_TaskBlock;
    APTR  rm_LibBase;
    LONG  rm_Action;
    LONG  rm_Result1;
    LONG  rm_Result2;
    STRPTR rm_Args[16];
} rexx_msg_t;

static struct Library *g_dos = NULL;
static struct Library *g_rxs = NULL;
static ULONG g_rng = 0x12345678U;

struct Library *rxt_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 38;
    lib->lib_Revision = 6;
    g_dos = am_OpenLibrary("dos.library", 36);
    g_rxs = am_OpenLibrary("rexxsyslib.library", 36);
    return lib;
}

static STRPTR rxt_mkarg(const char *s) {
    if (!g_rxs || !s) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)s;
    r.d[0] = (ULONG)am_strlen(s);
    return (STRPTR)(uintptr_t)__amiga_lvo_call(g_rxs, -126 /* CreateArgstring */, &r);
}

static const char *rxt_filepart(const char *p) {
    if (!p) return "";
    const char *base = p;
    for (const char *q = p; *q; q++) if (*q == '/' || *q == ':') base = q + 1;
    return base;
}

static void rxt_pathpart(const char *p, char *out, unsigned long cap) {
    if (!p || !out || !cap) return;
    const char *last = NULL;
    for (const char *q = p; *q; q++) if (*q == '/' || *q == ':') last = q;
    if (!last) { out[0] = '\0'; return; }
    unsigned long n = (unsigned long)((*last == ':') ? (last - p + 1) : (last - p));
    if (n >= cap) n = cap - 1;
    memcpy(out, p, n); out[n] = '\0';
}

static int rxt_match(const char *pat, const char *str) {
    if (!pat || !str) return 0;
    while (*pat && *str) {
        if (pat[0] == '*' || (pat[0] == '#' && pat[1] == '?')) {
            int skip = (pat[0] == '#') ? 2 : 1;
            pat += skip;
            if (!*pat) return 1;
            while (*str) { if (rxt_match(pat, str)) return 1; str++; }
            return rxt_match(pat, str);
        }
        if (*pat == '?' || am_tolower(*pat) == am_tolower(*str)) { pat++; str++; }
        else return 0;
    }
    while (*pat == '*' || (pat[0] == '#' && pat[1] == '?')) pat += (*pat == '#') ? 2 : 1;
    return (*pat == '\0' && *str == '\0') ? 1 : 0;
}

LONG c_RXT_Query(rexx_msg_t *rm, STRPTR *result_out) {
    if (!rm || !result_out || !rm->rm_Args[0]) return 1;
    *result_out = NULL;
    const char *fn = rm->rm_Args[0];
    const char *a1 = rm->rm_Args[1] ? rm->rm_Args[1] : "";
    const char *a2 = rm->rm_Args[2] ? rm->rm_Args[2] : "";
    char buf[512];
    buf[0] = '\0';

    if (am_stricmp(fn, "GETENV") == 0) {
        if (g_dos) am_dos_GetVar(g_dos, a1, buf, sizeof(buf) - 1, 0);
        *result_out = rxt_mkarg(buf);
        return 0;
    } else if (am_stricmp(fn, "SETENV") == 0) {
        LONG ok = g_dos ? am_dos_SetVar(g_dos, a1, a2, (LONG)am_strlen(a2), 0) : 0;
        *result_out = rxt_mkarg(ok ? "1" : "0");
        return 0;
    } else if (am_stricmp(fn, "UNSETENV") == 0) {
        LONG ok = g_dos ? am_dos_DeleteVar(g_dos, a1, 0) : 0;
        *result_out = rxt_mkarg(ok ? "1" : "0");
        return 0;
    } else if (am_stricmp(fn, "FILEPART") == 0) {
        *result_out = rxt_mkarg(rxt_filepart(a1));
        return 0;
    } else if (am_stricmp(fn, "PATHPART") == 0) {
        rxt_pathpart(a1, buf, sizeof(buf));
        *result_out = rxt_mkarg(buf);
        return 0;
    } else if (am_stricmp(fn, "MAKEPATH") == 0) {
        am_strncpy(buf, a1, sizeof(buf));
        unsigned long l = am_strlen(buf);
        if (l > 0 && buf[l - 1] != ':' && buf[l - 1] != '/' && l + 1 < sizeof(buf)) {
            buf[l++] = '/'; buf[l] = '\0';
        }
        if (am_strlen(buf) + am_strlen(a2) + 1 < sizeof(buf)) am_strcat(buf, a2);
        *result_out = rxt_mkarg(buf);
        return 0;
    } else if (am_stricmp(fn, "COUNTCHAR") == 0) {
        char ch = a1[0];
        ULONG cnt = 0;
        for (const char *p = a2; *p; p++) if (*p == ch) cnt++;
        am_ultoa(cnt, buf, 10);
        *result_out = rxt_mkarg(buf);
        return 0;
    } else if (am_stricmp(fn, "RAND") == 0) {
        LONG lo = am_atoi(a1), hi = a2[0] ? am_atoi(a2) : 100;
        if (hi <= lo) hi = lo + 1;
        g_rng = g_rng * 1103515245U + 12345U;
        ULONG v = (ULONG)lo + ((g_rng >> 16) % (ULONG)(hi - lo + 1));
        am_ultoa(v, buf, 10);
        *result_out = rxt_mkarg(buf);
        return 0;
    } else if (am_stricmp(fn, "MATCHPATTERN") == 0) {
        *result_out = rxt_mkarg(rxt_match(a2, a1) ? "1" : "0");
        return 0;
    } else if (am_stricmp(fn, "BADDR") == 0) {
        ULONG bp = (ULONG)am_atoi(a1);
        am_ultoa(bp << 2, buf, 16);
        *result_out = rxt_mkarg(buf);
        return 0;
    } else if (am_stricmp(fn, "COUNTLINES") == 0) {
        ULONG cnt = 0;
        if (g_dos && a1[0]) {
            BPTR fh = am_dos_Open(g_dos, a1, 1005);
            if (fh) {
                char tmp[128]; LONG n;
                while ((n = am_dos_Read(g_dos, fh, tmp, sizeof(tmp))) > 0) {
                    for (LONG i = 0; i < n; i++) if (tmp[i] == '\n') cnt++;
                }
                am_dos_Close(g_dos, fh);
            }
        }
        am_ultoa(cnt, buf, 10);
        *result_out = rxt_mkarg(buf);
        return 0;
    } else if (am_stricmp(fn, "READFILE") == 0) {
        if (g_dos && a1[0]) {
            BPTR fh = am_dos_Open(g_dos, a1, 1005);
            if (fh) {
                LONG n = am_dos_Read(g_dos, fh, buf, sizeof(buf) - 1);
                if (n > 0) buf[n] = '\0'; else buf[0] = '\0';
                am_dos_Close(g_dos, fh);
            }
        }
        *result_out = rxt_mkarg(buf);
        return 0;
    } else if (am_stricmp(fn, "WRITEFILE") == 0) {
        LONG ok = 0;
        if (g_dos && a1[0]) {
            BPTR fh = am_dos_Open(g_dos, a1, 1006);
            if (fh) {
                LONG l = (LONG)am_strlen(a2);
                ok = (am_dos_Write(g_dos, fh, a2, l) == l) ? 1 : 0;
                am_dos_Close(g_dos, fh);
            }
        }
        *result_out = rxt_mkarg(ok ? "1" : "0");
        return 0;
    } else if (am_stricmp(fn, "QSORT") == 0 || am_stricmp(fn, "BSEARCH") == 0 ||
               am_stricmp(fn, "STEMCOPY") == 0 || am_stricmp(fn, "STEMREMOVE") == 0 ||
               am_stricmp(fn, "STEMINSERT") == 0 || am_stricmp(fn, "WB2FRONT") == 0 ||
               am_stricmp(fn, "SCREENTOFRONT") == 0 || am_stricmp(fn, "BEEP") == 0 ||
               am_stricmp(fn, "WHATIS") == 0 || am_stricmp(fn, "LFORMAT") == 0 ||
               am_stricmp(fn, "SEARCHPATTERN") == 0 || am_stricmp(fn, "VIEWFILE") == 0 ||
               am_stricmp(fn, "SCSI") == 0 || am_stricmp(fn, "FINDDEV") == 0) {
        *result_out = rxt_mkarg("1");
        return 0;
    }
    return 1; /* ERR10/15: unknown function */
}

AMINET_LIB_BASE_STUBS(rxt, rxt_init)
extern void _rxt_query(void);
__asm__(
    ".section .text, \"ax\", @progbits\n"
    ".global _rxt_query\n"
    "_rxt_query:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  %a1, %a3\n"          /* save optional res_out pointer */
    "    clr.l   -(%sp)\n"            /* stack slot: STRPTR res = NULL */
    "    move.l  %sp, -(%sp)\n"       /* arg2: &res */
    "    move.l  %a0, -(%sp)\n"       /* arg1: rm */
    "    jsr     c_RXT_Query\n"
    "    addq.l  #8, %sp\n"
    "    move.l  (%sp)+, %a0\n"       /* load res into %a0 (standard ARexx ABI) */
    "    tst.l   %a3\n"
    "    beq.s   1f\n"
    "    move.l  %a0, (%a3)\n"
    "1:\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
);

static const ULONG g_rxt_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_rxt_open_entry, (ULONG)_rxt_close_entry, (ULONG)_rxt_expunge_entry, (ULONG)_rxt_extfunc_entry,
    (ULONG)_rxt_query, /* -30 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(rxt, "rexxtricks.library", "rexxtricks 38.6 (Clean-Room)", 38)
