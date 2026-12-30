/* Clean-room rexxdossupport.library v3.5 (on-disk Amiga Hunk shared library).
 * Standard ARexx function dispatch at LVO -30 Query(rm, result_out) -> rc.
 * Implements GETVAR, SETVAR, DELETEVAR, PATHPART, FILEPART, ADDPART,
 * ABSOLUTEPATH, PARSEPATTERN, MATCHPATTERN, MAKEDIR, DELETE, RENAME,
 * SETCOMMENT, SETPROTECTION, FAULT, READARGS.
 */
#include "aminet_lib_common.h"

#define GVF_GLOBAL_ONLY 0x0100L
#define GVF_LOCAL_ONLY  0x0200L
#define GVF_SAVE_VAR    0x0200L
#define ACCESS_READ_M   (-2)

typedef struct {
    struct Message rm_Node;
    APTR   rm_TaskBlock;
    APTR   rm_LibBase;
    LONG   rm_Action;
    LONG   rm_Result1;
    LONG   rm_Result2;
    STRPTR rm_Args[16];
} rexx_msg_t;

static struct Library *g_dos = NULL;
static struct Library *g_rxs = NULL;

struct Library *rxds_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 3;
    lib->lib_Revision = 5;
    g_dos = am_OpenLibrary("dos.library", 36);
    g_rxs = am_OpenLibrary("rexxsyslib.library", 36);
    return lib;
}

static char rxds_up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }

static STRPTR rxds_mkarg(const char *s) {
    if (!g_rxs) return NULL;
    const char *src = s ? s : "";
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)src;
    r.d[0] = (ULONG)am_strlen(src);
    return (STRPTR)(uintptr_t)__amiga_lvo_call(g_rxs, -126 /* CreateArgstring */, &r);
}

static LONG rxds_set_rexx_var(rexx_msg_t *rm, const char *name, const char *val) {
    if (!g_rxs || !name || !name[0]) return 10;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    r.a[2] = (ULONG)(uintptr_t)rm;
    r.a[1] = (ULONG)(uintptr_t)(val ? val : "");
    return (LONG)__amiga_lvo_call(g_rxs, -498 /* SetRexxVarFromMsg */, &r);
}

static LONG rxds_name_from_lock(BPTR lock, char *buf, LONG sz) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lock;
    r.d[2] = (ULONG)(uintptr_t)buf;
    r.d[3] = (ULONG)sz;
    return (LONG)__amiga_lvo_call(g_dos, -402 /* NameFromLock */, &r);
}

static LONG rxds_set_comment(const char *name, const char *cmt) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name;
    r.d[2] = (ULONG)(uintptr_t)cmt;
    return (LONG)__amiga_lvo_call(g_dos, -180 /* SetComment */, &r);
}

static LONG rxds_set_protection(const char *name, ULONG prot) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name;
    r.d[2] = prot;
    return (LONG)__amiga_lvo_call(g_dos, -186 /* SetProtection */, &r);
}

static LONG rxds_fault(LONG code, const char *hdr, char *buf, LONG sz) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)code;
    r.d[2] = (ULONG)(uintptr_t)hdr;
    r.d[3] = (ULONG)(uintptr_t)buf;
    r.d[4] = (ULONG)sz;
    return (LONG)__amiga_lvo_call(g_dos, -468 /* Fault */, &r);
}

static void rxds_norm_pat(const char *in, char *out, ULONG osz, int nocase) {
    ULONG oi = 0;
    for (ULONG i = 0; in[i] && oi + 1U < osz; i++) {
        if (in[i] == '#' && in[i + 1U] == '?') { out[oi++] = '*'; i++; }
        else out[oi++] = nocase ? rxds_up(in[i]) : in[i];
    }
    out[oi] = '\0';
}

static int rxds_match(const char *pat, const char *str, int nocase) {
    char np[128];
    rxds_norm_pat(pat, np, sizeof(np), nocase);
    const char *p = np, *s = str;
    const char *star_p = NULL, *star_s = NULL;
    while (*s) {
        char sc = nocase ? rxds_up(*s) : *s;
        if (*p == '*') { star_p = p++; star_s = s; }
        else if (*p == '?' || *p == sc) { p++; s++; }
        else if (star_p) { p = star_p + 1; s = ++star_s; }
        else return 0;
    }
    while (*p == '*') p++;
    return (*p == '\0') ? 1 : 0;
}

static ULONG rxds_parse_prot(const char *s) {
    if (!s || !s[0]) return 0U;
    if (s[0] >= '0' && s[0] <= '9') return (ULONG)am_atoi(s);
    /* Active-low RWED bits 0..3, active-high HSPA bits 4..7 */
    ULONG prot = 0x0FU;
    for (; *s; s++) {
        char c = rxds_up(*s);
        if (c == 'H') prot |= 0x80U;
        else if (c == 'S') prot |= 0x40U;
        else if (c == 'P') prot |= 0x20U;
        else if (c == 'A') prot |= 0x10U;
        else if (c == 'R') prot &= ~0x08U;
        else if (c == 'W') prot &= ~0x04U;
        else if (c == 'E') prot &= ~0x02U;
        else if (c == 'D') prot &= ~0x01U;
    }
    return prot;
}

static int rxds_readargs(rexx_msg_t *rm, const char *args, const char *tmpl, const char *stem) {
    /* Split template into up to 16 comma-separated entries */
    typedef struct {
        char name[32];
        int  is_req, is_kw, is_sw, is_num, is_rest, is_multi;
        int  assigned;
        char val[128];
    } ra_spec_t;
    ra_spec_t sp[16];
    int nsp = 0;
    memset(sp, 0, sizeof(sp));

    const char *t = tmpl;
    while (*t && nsp < 16) {
        while (*t == ' ' || *t == '\t' || *t == ',') t++;
        if (!*t) break;
        ra_spec_t *e = &sp[nsp];
        ULONG ni = 0;
        while (*t && *t != ',' && *t != '/' && *t != '=' && ni + 1 < sizeof(e->name)) {
            e->name[ni++] = *t++;
        }
        e->name[ni] = '\0';
        while (*t && *t != ',') {
            if (*t == '=') {
                t++;
                while (*t && *t != ',' && *t != '/') t++;
            } else if (*t == '/') {
                t++;
                char sw = rxds_up(*t);
                if (sw == 'A') e->is_req = 1;
                else if (sw == 'K') e->is_kw = 1;
                else if (sw == 'S') e->is_sw = 1;
                else if (sw == 'N') e->is_num = 1;
                else if (sw == 'F') e->is_rest = 1;
                else if (sw == 'M') e->is_multi = 1;
                if (*t) t++;
            } else {
                t++;
            }
        }
        if (e->name[0]) nsp++;
    }

    /* Parse args tokens */
    const char *p = args ? args : "";
    int pos_idx = 0;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        char tok[128]; ULONG ti = 0;
        if (*p == '"') {
            p++;
            while (*p && *p != '"' && ti + 1 < sizeof(tok)) tok[ti++] = *p++;
            if (*p == '"') p++;
        } else {
            while (*p && *p != ' ' && *p != '\t' && ti + 1 < sizeof(tok)) tok[ti++] = *p++;
        }
        tok[ti] = '\0';
        int matched = 0;
        for (int i = 0; i < nsp; i++) {
            if (am_stricmp(tok, sp[i].name) == 0) {
                if (sp[i].is_sw) {
                    am_strcpy(sp[i].val, "1");
                    sp[i].assigned = 1;
                    matched = 1;
                    break;
                }
                if (sp[i].is_kw) {
                    while (*p == ' ' || *p == '\t') p++;
                    ULONG vi = 0;
                    if (*p == '"') {
                        p++;
                        while (*p && *p != '"' && vi + 1 < sizeof(sp[i].val)) sp[i].val[vi++] = *p++;
                        if (*p == '"') p++;
                    } else {
                        while (*p && *p != ' ' && *p != '\t' && vi + 1 < sizeof(sp[i].val)) sp[i].val[vi++] = *p++;
                    }
                    sp[i].val[vi] = '\0';
                    sp[i].assigned = 1;
                    matched = 1;
                    break;
                }
            }
        }
        if (matched) continue;
        while (pos_idx < nsp && (sp[pos_idx].is_sw || sp[pos_idx].is_kw || sp[pos_idx].assigned)) pos_idx++;
        if (pos_idx >= nsp) break;
        ra_spec_t *e = &sp[pos_idx];
        if (e->is_rest) {
            am_strcpy(e->val, tok);
            ULONG cur = am_strlen(e->val);
            if (*p && cur + 1 < sizeof(e->val)) {
                am_strncpy(e->val + cur, p, sizeof(e->val) - cur);
            }
            e->assigned = 1;
            break;
        }
        am_strncpy(e->val, tok, sizeof(e->val));
        e->assigned = 1;
        if (!e->is_multi) pos_idx++;
    }

    for (int i = 0; i < nsp; i++) {
        if (sp[i].is_req && !sp[i].assigned) return 0;
        if (sp[i].is_sw && !sp[i].assigned) am_strcpy(sp[i].val, "0");
        char vname[80];
        if (stem && stem[0]) {
            am_strncpy(vname, stem, sizeof(vname));
            ULONG sl = am_strlen(vname);
            if (sl > 0 && vname[sl - 1] != '.' && sl + 1 < sizeof(vname)) { vname[sl++] = '.'; vname[sl] = '\0'; }
            if (sl + am_strlen(sp[i].name) + 1 < sizeof(vname)) am_strcat(vname, sp[i].name);
        } else {
            am_strncpy(vname, sp[i].name, sizeof(vname));
        }
        rxds_set_rexx_var(rm, vname, sp[i].val);
    }
    return 1;
}

LONG c_RXDS_Query(rexx_msg_t *rm, STRPTR *result_out) {
    if (!rm || !result_out || !rm->rm_Args[0]) return 1;
    *result_out = NULL;
    int argc = (int)(rm->rm_Action & 0x0FUL);
    const char *fn = rm->rm_Args[0];
    const char *a1 = (argc >= 1 && rm->rm_Args[1]) ? rm->rm_Args[1] : "";
    const char *a2 = (argc >= 2 && rm->rm_Args[2]) ? rm->rm_Args[2] : "";
    const char *a3 = (argc >= 3 && rm->rm_Args[3]) ? rm->rm_Args[3] : "";
    char buf[512];
    buf[0] = '\0';

    if (am_stricmp(fn, "GETVAR") == 0) {
        if (g_dos && a1[0]) {
            char mode = a2[0] ? rxds_up(a2[0]) : 'A';
            LONG fl = (mode == 'G') ? GVF_GLOBAL_ONLY : (mode == 'L') ? GVF_LOCAL_ONLY : 0;
            LONG got = am_dos_GetVar(g_dos, a1, buf, (LONG)(sizeof(buf) - 1U), fl);
            if (got < 0 && mode == 'A') {
                got = am_dos_GetVar(g_dos, a1, buf, (LONG)(sizeof(buf) - 1U), GVF_GLOBAL_ONLY);
            }
            if (got >= 0) {
                ULONG l = am_strlen(buf);
                while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) buf[--l] = '\0';
            } else {
                buf[0] = '\0';
            }
        }
        *result_out = rxds_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "SETVAR") == 0) {
        LONG ok = 0;
        if (g_dos && a1[0]) {
            LONG fl = 0;
            for (const char *p = a3; *p; p++) {
                char mc = rxds_up(*p);
                if (mc == 'G' || mc == 'S') fl |= GVF_GLOBAL_ONLY;
                if (mc == 'S') fl |= GVF_SAVE_VAR;
                if (mc == 'L') fl |= GVF_LOCAL_ONLY;
            }
            ok = am_dos_SetVar(g_dos, a1, a2, (LONG)am_strlen(a2), fl);
            if (fl & GVF_SAVE_VAR) {
                char ep[160];
                am_strcpy(ep, "ENVARC:");
                ULONG el = am_strlen(ep);
                am_strncpy(ep + el, a1, sizeof(ep) - el);
                BPTR fh = am_dos_Open(g_dos, ep, 1006);
                if (fh) {
                    (void)am_dos_Write(g_dos, fh, a2, (LONG)am_strlen(a2));
                    am_dos_Close(g_dos, fh);
                }
            }
        }
        *result_out = rxds_mkarg(ok ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "DELETEVAR") == 0) {
        LONG ok = 0;
        if (g_dos && a1[0]) {
            LONG fl = 0;
            int save = 0;
            for (const char *p = a2; *p; p++) {
                char mc = rxds_up(*p);
                if (mc == 'G' || mc == 'S') { fl |= GVF_GLOBAL_ONLY; save = 1; }
                if (mc == 'L') fl |= GVF_LOCAL_ONLY;
            }
            ok = am_dos_DeleteVar(g_dos, a1, fl);
            if (save) {
                char ep[160];
                am_strcpy(ep, "ENVARC:");
                ULONG el = am_strlen(ep);
                am_strncpy(ep + el, a1, sizeof(ep) - el);
                (void)am_dos_DeleteFile(g_dos, ep);
            }
        }
        *result_out = rxds_mkarg(ok ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "PATHPART") == 0) {
        LONG last_sep = -1;
        for (LONG i = 0; a1[i]; i++) {
            if (a1[i] == '/' || a1[i] == ':') last_sep = i;
        }
        if (last_sep >= 0) {
            ULONG n = (ULONG)((a1[last_sep] == ':') ? (last_sep + 1) : last_sep);
            if (n >= sizeof(buf)) n = sizeof(buf) - 1U;
            memcpy(buf, a1, n);
            buf[n] = '\0';
        }
        *result_out = rxds_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "FILEPART") == 0) {
        const char *base = a1;
        for (const char *p = a1; *p; p++) {
            if (*p == '/' || *p == ':') base = p + 1;
        }
        *result_out = rxds_mkarg(base);
        return 0;
    }
    if (am_stricmp(fn, "ADDPART") == 0) {
        if (!a1[0]) am_strncpy(buf, a2, sizeof(buf));
        else if (!a2[0]) am_strncpy(buf, a1, sizeof(buf));
        else {
            int has_colon = 0;
            for (const char *p = a2; *p; p++) if (*p == ':') { has_colon = 1; break; }
            if (has_colon) am_strncpy(buf, a2, sizeof(buf));
            else {
                am_strncpy(buf, a1, sizeof(buf));
                ULONG dl = am_strlen(buf);
                if (dl > 0 && buf[dl - 1] != ':' && buf[dl - 1] != '/' && dl + 1 < sizeof(buf)) {
                    buf[dl++] = '/'; buf[dl] = '\0';
                }
                ULONG rem = sizeof(buf) - am_strlen(buf);
                if (rem > 1) am_strncpy(buf + am_strlen(buf), a2, rem);
            }
        }
        *result_out = rxds_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "ABSOLUTEPATH") == 0) {
        int has_colon = 0;
        for (const char *p = a1; *p; p++) if (*p == ':') { has_colon = 1; break; }
        if (has_colon) {
            am_strncpy(buf, a1, sizeof(buf));
        } else if (g_dos) {
            char cwd[256]; cwd[0] = '\0';
            BPTR lk = am_dos_Lock(g_dos, "", ACCESS_READ_M);
            if (lk) {
                (void)rxds_name_from_lock(lk, cwd, sizeof(cwd));
                am_dos_UnLock(g_dos, lk);
            }
            if (!a1[0]) am_strncpy(buf, cwd, sizeof(buf));
            else {
                am_strncpy(buf, cwd, sizeof(buf));
                ULONG cl = am_strlen(buf);
                if (cl > 0 && buf[cl - 1] != ':' && buf[cl - 1] != '/' && cl + 1 < sizeof(buf)) {
                    buf[cl++] = '/'; buf[cl] = '\0';
                }
                ULONG rem = sizeof(buf) - am_strlen(buf);
                if (rem > 1) am_strncpy(buf + am_strlen(buf), a1, rem);
            }
        }
        *result_out = rxds_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "PARSEPATTERN") == 0) {
        int nocase = (argc >= 2 && a2[0]) ? (am_atoi(a2) != 0) : 1;
        rxds_norm_pat(a1, buf, sizeof(buf), nocase);
        *result_out = rxds_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "MATCHPATTERN") == 0) {
        int nocase = (argc >= 3 && a3[0]) ? (am_atoi(a3) != 0) : 1;
        *result_out = rxds_mkarg(rxds_match(a1, a2, nocase) ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "MAKEDIR") == 0) {
        BPTR lk = (g_dos && a1[0]) ? am_dos_CreateDir(g_dos, a1) : 0;
        if (lk) am_dos_UnLock(g_dos, lk);
        *result_out = rxds_mkarg(lk ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "DELETE") == 0) {
        LONG ok = (g_dos && a1[0]) ? am_dos_DeleteFile(g_dos, a1) : 0;
        *result_out = rxds_mkarg(ok ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "RENAME") == 0) {
        LONG ok = (g_dos && a1[0] && a2[0]) ? am_dos_Rename(g_dos, a1, a2) : 0;
        *result_out = rxds_mkarg(ok ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "SETCOMMENT") == 0) {
        LONG ok = (g_dos && a1[0]) ? rxds_set_comment(a1, a2) : 0;
        *result_out = rxds_mkarg(ok ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "SETPROTECTION") == 0) {
        LONG ok = (g_dos && a1[0]) ? rxds_set_protection(a1, rxds_parse_prot(a2)) : 0;
        *result_out = rxds_mkarg(ok ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "FAULT") == 0) {
        if (g_dos) (void)rxds_fault(am_atoi(a1), (argc >= 2 && a2[0]) ? a2 : NULL, buf, (LONG)sizeof(buf));
        *result_out = rxds_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "READARGS") == 0) {
        int ok = rxds_readargs(rm, a1, a2, (argc >= 3) ? a3 : "");
        *result_out = rxds_mkarg(ok ? "1" : "0");
        return 0;
    }
    return 1;
}

AMINET_LIB_BASE_STUBS(rxds, rxds_init)
extern void _rxds_query(void);
__asm__(
    ".section .text, \"ax\", @progbits\n"
    ".global _rxds_query\n"
    "_rxds_query:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  %a1, %a3\n"
    "    clr.l   -(%sp)\n"
    "    move.l  %sp, -(%sp)\n"
    "    move.l  %a0, -(%sp)\n"
    "    jsr     c_RXDS_Query\n"
    "    addq.l  #8, %sp\n"
    "    move.l  (%sp)+, %a0\n"
    "    tst.l   %a3\n"
    "    beq.s   1f\n"
    "    move.l  %a0, (%a3)\n"
    "1:\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
);

static const ULONG g_rxds_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_rxds_open_entry, (ULONG)_rxds_close_entry, (ULONG)_rxds_expunge_entry, (ULONG)_rxds_extfunc_entry,
    (ULONG)_rxds_query, /* -30 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(rxds, "rexxdossupport.library", "rexxdossupport 3.5 (Clean-Room)", 3)
