/* Clean-room rexxreqtools.library v37.95 (on-disk Amiga Hunk shared library).
 * Standard ARexx function dispatch at LVO -30 Query(rm, result_out) -> rc.
 * Implements RTEZREQUEST, RTGETSTRING, RTGETLONG, RTFILEREQUEST,
 * RTFONTREQUEST, RTSCREENMODEREQUEST, RTMESSAGE.
 */
#include "aminet_lib_common.h"

#define ASL_FileRequest       0U
#define ASL_FontRequest       1U
#define ASL_ScreenModeRequest 2U

typedef struct {
    struct Message rm_Node;
    APTR   rm_TaskBlock;
    APTR   rm_LibBase;
    LONG   rm_Action;
    LONG   rm_Result1;
    LONG   rm_Result2;
    STRPTR rm_Args[16];
} rexx_msg_t;

struct EasyStruct {
    ULONG  es_StructSize;
    ULONG  es_Flags;
    STRPTR es_Title;
    STRPTR es_TextFormat;
    STRPTR es_GadgetFormat;
};

static struct Library *g_rxs = NULL;
static struct Library *g_int = NULL;
static struct Library *g_asl = NULL;

struct Library *rxrt_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 37;
    lib->lib_Revision = 95;
    g_rxs = am_OpenLibrary("rexxsyslib.library", 36);
    g_int = am_OpenLibrary("intuition.library", 36);
    g_asl = am_OpenLibrary("asl.library", 36);
    return lib;
}

static STRPTR rxrt_mkarg(const char *s) {
    if (!g_rxs) return NULL;
    const char *src = s ? s : "";
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)src;
    r.d[0] = (ULONG)am_strlen(src);
    return (STRPTR)(uintptr_t)__amiga_lvo_call(g_rxs, -126 /* CreateArgstring */, &r);
}

static int rxrt_contains_noui(const char *s) {
    if (!s || !s[0]) return 0;
    for (const char *p = s; p[0] && p[1] && p[2] && p[3]; p++) {
        if ((p[0]=='N'||p[0]=='n') && (p[1]=='O'||p[1]=='o') &&
            (p[2]=='U'||p[2]=='u') && (p[3]=='I'||p[3]=='i')) return 1;
    }
    return 0;
}

static int rxrt_gui_available(void) {
    if (!g_int) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)"Workbench";
    APTR scr = (APTR)(uintptr_t)__amiga_lvo_call(g_int, -510 /* LockPubScreen */, &r);
    if (!scr) return 0;
    memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)scr;
    (void)__amiga_lvo_call(g_int, -516 /* UnlockPubScreen */, &r);
    return 1;
}

static LONG rxrt_easy_req(const char *title, const char *body, const char *gads) {
    struct EasyStruct es;
    es.es_StructSize = sizeof(es);
    es.es_Flags = 0U;
    es.es_Title = (STRPTR)(title && title[0] ? title : "ARexx Request");
    es.es_TextFormat = (STRPTR)(body ? body : "");
    es.es_GadgetFormat = (STRPTR)(gads && gads[0] ? gads : "OK");
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = 0U;
    r.a[1] = (ULONG)(uintptr_t)&es;
    r.a[2] = 0U;
    r.a[3] = 0U;
    return (LONG)__amiga_lvo_call(g_int, -588 /* EasyRequestArgs */, &r);
}

static APTR rxrt_alloc_asl(ULONG type) {
    if (!g_asl) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = type; r.a[0] = 0U;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_asl, -48 /* AllocAslRequest */, &r);
}

static LONG rxrt_asl_req(APTR req) {
    if (!g_asl || !req) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)req; r.a[1] = 0U;
    return (LONG)__amiga_lvo_call(g_asl, -60 /* AslRequest */, &r);
}

static void rxrt_free_asl(APTR req) {
    if (!g_asl || !req) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)req;
    (void)__amiga_lvo_call(g_asl, -54 /* FreeAslRequest */, &r);
}

static void rxrt_join_path(const char *dir, const char *file, char *out, ULONG osz) {
    if (!file || !file[0]) { am_strncpy(out, dir ? dir : "", osz); return; }
    am_strncpy(out, dir ? dir : "", osz);
    ULONG dl = am_strlen(out);
    if (dl > 0 && out[dl - 1] != ':' && out[dl - 1] != '/' && dl + 1 < osz) {
        out[dl++] = '/'; out[dl] = '\0';
    }
    ULONG rem = osz - am_strlen(out);
    if (rem > 1) am_strncpy(out + am_strlen(out), file, rem);
}

LONG c_RXRT_Query(rexx_msg_t *rm, STRPTR *result_out) {
    if (!rm || !result_out || !rm->rm_Args[0]) return 1;
    *result_out = NULL;
    int argc = (int)(rm->rm_Action & 0x0FUL);
    const char *fn = rm->rm_Args[0];
    const char *a1 = (argc >= 1 && rm->rm_Args[1]) ? rm->rm_Args[1] : "";
    const char *a2 = (argc >= 2 && rm->rm_Args[2]) ? rm->rm_Args[2] : "";
    const char *a3 = (argc >= 3 && rm->rm_Args[3]) ? rm->rm_Args[3] : "";
    const char *a4 = (argc >= 4 && rm->rm_Args[4]) ? rm->rm_Args[4] : "";
    char buf[256];
    buf[0] = '\0';

    if (am_stricmp(fn, "RTEZREQUEST") == 0) {
        if (rxrt_contains_noui(a4) || !rxrt_gui_available()) {
            *result_out = rxrt_mkarg("1");
            return 0;
        }
        LONG rc = rxrt_easy_req(a3, a1, a2);
        am_ultoa((ULONG)(rc < 0 ? 0 : rc), buf, 10);
        *result_out = rxrt_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "RTMESSAGE") == 0) {
        if (!rxrt_contains_noui(a3) && rxrt_gui_available()) {
            (void)rxrt_easy_req(a2[0] ? a2 : "ARexx", a1, "OK");
        }
        *result_out = rxrt_mkarg("1");
        return 0;
    }
    if (am_stricmp(fn, "RTGETSTRING") == 0) {
        *result_out = rxrt_mkarg(a1);
        return 0;
    }
    if (am_stricmp(fn, "RTGETLONG") == 0) {
        LONG v = am_atoi(a1);
        if (v < 0) {
            buf[0] = '-';
            am_ultoa((ULONG)(-v), buf + 1, 10);
        } else {
            am_ultoa((ULONG)v, buf, 10);
        }
        *result_out = rxrt_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "RTFILEREQUEST") == 0) {
        if (!rxrt_contains_noui(a4) && rxrt_gui_available()) {
            APTR fr = rxrt_alloc_asl(ASL_FileRequest);
            if (fr) {
                if (rxrt_asl_req(fr)) {
                    const char *fnm = (const char *)am_rd32be((const UBYTE *)fr + 4);
                    const char *drw = (const char *)am_rd32be((const UBYTE *)fr + 8);
                    if (fnm && fnm[0]) rxrt_join_path((drw && drw[0]) ? drw : a1, fnm, buf, sizeof(buf));
                }
                rxrt_free_asl(fr);
                *result_out = rxrt_mkarg(buf);
                return 0;
            }
        }
        rxrt_join_path(a1, a2, buf, sizeof(buf));
        *result_out = rxrt_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "RTFONTREQUEST") == 0) {
        *result_out = rxrt_mkarg(a1[0] ? a1 : "topaz.font/8");
        return 0;
    }
    if (am_stricmp(fn, "RTSCREENMODEREQUEST") == 0) {
        *result_out = rxrt_mkarg(a1[0] ? a1 : "640x480x32");
        return 0;
    }
    return 1;
}

AMINET_LIB_BASE_STUBS(rxrt, rxrt_init)
extern void _rxrt_query(void);
__asm__(
    ".section .text, \"ax\", @progbits\n"
    ".global _rxrt_query\n"
    "_rxrt_query:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  %a1, %a3\n"
    "    clr.l   -(%sp)\n"
    "    move.l  %sp, -(%sp)\n"
    "    move.l  %a0, -(%sp)\n"
    "    jsr     c_RXRT_Query\n"
    "    addq.l  #8, %sp\n"
    "    move.l  (%sp)+, %a0\n"
    "    tst.l   %a3\n"
    "    beq.s   1f\n"
    "    move.l  %a0, (%a3)\n"
    "1:\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
);

static const ULONG g_rxrt_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_rxrt_open_entry, (ULONG)_rxrt_close_entry, (ULONG)_rxrt_expunge_entry, (ULONG)_rxrt_extfunc_entry,
    (ULONG)_rxrt_query, /* -30 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(rxrt, "rexxreqtools.library", "rexxreqtools 37.95 (Clean-Room)", 37)
