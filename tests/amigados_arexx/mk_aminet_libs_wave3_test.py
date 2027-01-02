#!/usr/bin/env python3
"""
Builds SYS:Tests/aminet_libs_wave3_test (genuine Amiga Hunk executable) verifying:
  - All 13 enhanced existing Aminet libraries (new/un-stubbed LVOs)
  - All 6 new XPK sub-libraries (RDCN, BLZW, GZIP, LZ4 , IDEA, BLFH)
  - All 34 new clean-room Aminet libraries (functional round-trips)
"""
import os, subprocess, sys, tempfile

C_SRC = r'''
#include "aminet_lib_common.h"

static struct Library *g_dos = NULL;
static int g_pass = 0;
static int g_fail = 0;

static void puts_dos(const char *s) {
    if (!g_dos || !s) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    BPTR out = (BPTR)__amiga_lvo_call(g_dos, -60 /* Output */, &r);
    if (out) am_dos_Write(g_dos, out, s, (LONG)am_strlen(s));
}

static void ok(const char *name) {
    g_pass++;
    puts_dos("[W3LIB] OK   ");
    puts_dos(name);
    puts_dos("\n");
}

static void fail(const char *name) {
    g_fail++;
    puts_dos("[W3LIB] FAIL ");
    puts_dos(name);
    puts_dos("\n");
}

static void check(int cond, const char *name) {
    if (cond) ok(name); else fail(name);
}

static ULONG call_r(APTR lib, LONG lvo, am_regs_t *r) {
    return __amiga_lvo_call(lib, lvo, r);
}

/* Expat SAX callback state */
typedef struct {
    int starts, ends, cdata_ok, attr_ok;
} xml_state_t;

static void my_xml_start(void *ud, const char *name, const char **atts) {
    xml_state_t *st = (xml_state_t *)ud;
    st->starts++;
    if (am_strcmp(name, "root") == 0 && atts && atts[0] && atts[1]) {
        if (am_strcmp(atts[0], "id") == 0 && am_strcmp(atts[1], "7") == 0) st->attr_ok = 1;
    }
}
static void my_xml_end(void *ud, const char *name) {
    (void)name;
    ((xml_state_t *)ud)->ends++;
}
static void my_xml_cdata(void *ud, const char *s, LONG len) {
    (void)len;
    if (am_strcmp(s, "Hello & World") == 0) ((xml_state_t *)ud)->cdata_ok = 1;
}

int test_main(void) {
    g_sysbase = *(struct Library *const *)(uintptr_t)4U;
    g_dos = am_OpenLibrary("dos.library", 36);
    if (!g_dos) return 20;

    puts_dos("[W3LIB] Starting Wave 3 Aminet Libraries Verification\n");

    /* === PART A: 13 ENHANCED EXISTING LIBRARIES === */

    /* 1. zlib.library PPCGZ_* slots */
    {
        struct Library *lib = am_OpenLibrary("zlib.library", 3);
        int good = 0;
        if (lib) {
            const char msg[] = "Hello PPCGZ zlib roundtrip Hello PPCGZ zlib roundtrip!";
            ULONG slen = (ULONG)sizeof(msg) - 1;
            UBYTE cbuf[128], dbuf[128];
            ULONG clen = 0;
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)msg; r.d[0] = slen;
            r.a[1] = (ULONG)(uintptr_t)cbuf; r.d[1] = sizeof(cbuf);
            r.d[2] = 0; r.d[3] = 6; r.a[2] = (ULONG)(uintptr_t)&clen;
            LONG rc = (LONG)call_r(lib, -126 /* PPCGZ_CompressMem */, &r);
            if (rc == 0 && clen > 0) {
                memset(&r, 0, sizeof(r));
                r.a[0] = (ULONG)(uintptr_t)cbuf; r.d[0] = clen;
                r.a[1] = (ULONG)(uintptr_t)dbuf; r.d[1] = sizeof(dbuf);
                LONG dl = (LONG)call_r(lib, -132 /* PPCGZ_DecompressMem */, &r);
                if (dl == (LONG)slen && am_memcmp(dbuf, msg, slen) == 0) good = 1;
            }
            am_CloseLibrary(lib);
        }
        check(good, "zlib.library PPCGZ_CompressMem/DecompressMem");
    }

    /* 2. xadmaster.library enhanced slots */
    {
        struct Library *lib = am_OpenLibrary("xadmaster.library", 13);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            ULONG *si = (ULONG *)call_r(lib, -138 /* xadGetSystemInfo */, &r);
            ULONG out_am = 0;
            struct TagItem pt[3] = {
                { TAG_USER + 201U, 0644U }, /* XAD_PROTUNIX */
                { TAG_USER + 210U, (ULONG)(uintptr_t)&out_am }, /* XAD_GETPROTAMIGA */
                { TAG_DONE, 0 }
            };
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)pt;
            LONG prc = (LONG)call_r(lib, -126 /* xadConvertProtectionA */, &r);
            struct TagItem nt[2] = {
                { TAG_USER + 302U, (ULONG)(uintptr_t)"foo\\bar" }, /* XAD_CSTRING */
                { TAG_DONE, 0 }
            };
            memset(&r, 0, sizeof(r)); r.d[0] = 0; r.a[0] = (ULONG)(uintptr_t)nt;
            STRPTR cn = (STRPTR)(uintptr_t)call_r(lib, -144 /* xadConvertNameA */, &r);
            if (si && prc == 0 && out_am == 0x0402U && cn && am_strcmp(cn, "foo/bar") == 0) good = 1;
            if (cn) am_FreeMem(cn, 8);
            am_CloseLibrary(lib);
        }
        check(good, "xadmaster.library SysInfo/Prot/ConvertName");
    }

    /* 3. bgui.library prefs/tags */
    {
        struct Library *lib = am_OpenLibrary("bgui.library", 41);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            APTR dt = (APTR)(uintptr_t)call_r(lib, -168 /* GetDefaultTags */, &r);
            ULONG pbuf[8]; memset(pbuf, 0, sizeof(pbuf));
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)pbuf;
            (void)call_r(lib, -174 /* DefaultPrefs */, &r);
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)"ENV:bgui.prefs";
            ULONG lr = call_r(lib, -180 /* LoadPrefs */, &r);
            if (dt && pbuf[0] == 41 && lr) good = 1;
            am_CloseLibrary(lib);
        }
        check(good, "bgui.library DefaultTags/DefaultPrefs/LoadPrefs");
    }

    /* 4. poseidon.library v4.5 extended API */
    {
        struct Library *lib = am_OpenLibrary("poseidon.library", 4);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = 32;
            APTR m = (APTR)(uintptr_t)call_r(lib, -60 /* psdAllocVec */, &r);
            memset(&r, 0, sizeof(r)); r.a[0] = 0;
            APTR d0 = (APTR)(uintptr_t)call_r(lib, -108 /* psdGetNextDevice */, &r);
            memset(&r, 0, sizeof(r)); r.d[0] = 1; r.d[1] = 0x03; r.a[0] = (ULONG)(uintptr_t)"?";
            CONST_STRPTR cls = (CONST_STRPTR)(uintptr_t)call_r(lib, -156 /* psdNumToStr */, &r);
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)d0;
            APTR pipe = (APTR)(uintptr_t)call_r(lib, -120 /* psdAllocPipe */, &r);
            if (m && d0 && cls && am_strcmp(cls, "HID") == 0 && pipe) good = 1;
            if (pipe) { memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)pipe; call_r(lib, -126, &r); }
            if (m) { memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)m; call_r(lib, -66, &r); }
            am_CloseLibrary(lib);
        }
        check(good, "poseidon.library v4.5 AllocVec/NextDev/NumToStr/Pipe");
    }

    /* 5. warp3d.library v4.3 extended API */
    {
        struct Library *lib = am_OpenLibrary("warp3d.library", 4);
        int good = 0;
        if (lib) {
            ULONG fb[16 * 16]; memset(fb, 0, sizeof(fb));
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)fb; r.d[0] = 16; r.d[1] = 16; r.d[2] = 7;
            APTR ctx = (APTR)(uintptr_t)call_r(lib, -30, &r);
            if (ctx) {
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)ctx; r.d[0] = 1234;
                call_r(lib, -150 /* ClearZBuffer */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)ctx; r.d[0] = 4; r.d[1] = 4;
                LONG zv = (LONG)call_r(lib, -156 /* ReadZPixel */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)ctx; r.d[0] = 3; r.d[1] = 3; r.d[2] = 0xFFAA5500U;
                call_r(lib, -102 /* DrawPoint */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)ctx; r.d[0] = 4; r.d[1] = 4; r.a[1] = (ULONG)(uintptr_t)fb;
                APTR tx = (APTR)(uintptr_t)call_r(lib, -120 /* AllocTexObj */, &r);
                if (zv == 1234 && fb[3 * 16 + 3] == 0xFFAA5500U && tx) good = 1;
                if (tx) { memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)ctx; r.a[1] = (ULONG)(uintptr_t)tx; call_r(lib, -126, &r); }
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)ctx; call_r(lib, -36, &r);
            }
            am_CloseLibrary(lib);
        }
        check(good, "warp3d.library v4.3 ZBuf/DrawPoint/TexObj");
    }

    /* 6. miamipanel.library live stats + async ring */
    {
        struct Library *lib = am_OpenLibrary("miamipanel.library", 1);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            call_r(lib, -30 /* Init */, &r);
            memset(&r, 0, sizeof(r)); r.d[0] = 0; r.a[0] = (ULONG)(uintptr_t)"eth0"; r.d[1] = 1; r.d[2] = 100; r.d[3] = 0;
            call_r(lib, -48 /* AddInterface */, &r);
            memset(&r, 0, sizeof(r)); r.d[0] = 0; r.d[1] = 500; r.d[2] = 10; r.d[3] = 12345; r.d[4] = 6789;
            call_r(lib, -66 /* Report */, &r);
            memset(&r, 0, sizeof(r));
            ULONG ev = call_r(lib, -42 /* GetAsyncMsg */, &r);
            ULONG st[8]; memset(st, 0, sizeof(st));
            memset(&r, 0, sizeof(r)); r.d[0] = 0; r.a[0] = (ULONG)(uintptr_t)st;
            LONG rc = (LONG)call_r(lib, -84 /* GetInterfaceStats */, &r);
            if (ev != 0 && rc == 0 && st[6] == 12345 && st[7] == 6789) good = 1;
            am_CloseLibrary(lib);
        }
        check(good, "miamipanel.library Report/AsyncMsg/Stats");
    }

    /* 7. screennotify.library priority + NotifyWorkbench */
    {
        struct Library *lib = am_OpenLibrary("screennotify.library", 1);
        int good = 0;
        if (lib) {
            struct MsgPort mp; memset(&mp, 0, sizeof(mp)); am_NewList(&mp.mp_MsgList);
            am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)&mp; r.d[0] = 5;
            APTR h = (APTR)(uintptr_t)call_r(lib, -54 /* AddWorkbenchClient */, &r);
            memset(&r, 0, sizeof(r)); r.d[0] = 1;
            ULONG cnt = call_r(lib, -78 /* NotifyWorkbench */, &r);
            if (h && cnt == 1) good = 1;
            if (h) { memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)h; call_r(lib, -60, &r); }
            am_CloseLibrary(lib);
        }
        check(good, "screennotify.library NotifyWorkbench");
    }

    /* 8. xpkmaster.library + 6 new XPK sub-libraries */
    {
        struct Library *xm = am_OpenLibrary("xpkmaster.library", 5);
        int qok = 0;
        if (xm) {
            struct { ULONG n; char p[16][6]; } ql; memset(&ql, 0, sizeof(ql));
            struct TagItem qt[2] = { { TAG_USER + 0x58504B30U, (ULONG)(uintptr_t)&ql }, { TAG_DONE, 0 } };
            am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)qt;
            call_r(xm, -78 /* XpkQuery */, &r);
            memset(&r, 0, sizeof(r)); r.d[0] = 2; r.a[0] = 0;
            APTR xo = (APTR)(uintptr_t)call_r(xm, -96 /* XpkAllocObject */, &r);
            if (xo) { memset(&r, 0, sizeof(r)); r.d[0] = 2; r.a[0] = (ULONG)(uintptr_t)xo; call_r(xm, -102, &r); }
            if (ql.n == 9 && xo) qok = 1;
            am_CloseLibrary(xm);
        }
        check(qok, "xpkmaster.library Query(9)/AllocObject");

        static const char *const subs[6] = {
            "Compressors/xpkRDCN.library",
            "Compressors/xpkBLZW.library",
            "Compressors/xpkGZIP.library",
            "Compressors/xpkLZ4 .library",
            "Compressors/xpkIDEA.library",
            "Compressors/xpkBLFH.library"
        };
        const char data[] = "AMIGA_XPK_ROUNDTRIP_AAAAABBBBBCCCCCDDDDDEEEEE_123456!";
        LONG dlen = (LONG)sizeof(data) - 1;
        for (int s = 0; s < 6; s++) {
            struct Library *sl = am_OpenLibrary(subs[s], 0);
            int sg = 0;
            if (sl) {
                UBYTE cbuf[256], obuf[256];
                struct { APTR ib; LONG il; APTR ob; LONG obl; LONG ol; ULONG fl; LONG md; APTR sub[4]; } sp;
                memset(&sp, 0, sizeof(sp));
                sp.ib = (APTR)data; sp.il = dlen; sp.ob = cbuf; sp.obl = sizeof(cbuf);
                am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)&sp;
                LONG rc1 = (LONG)call_r(sl, -36 /* Pack */, &r);
                LONG clen = sp.ol;
                if (rc1 == 0 && clen > 0) {
                    memset(&sp, 0, sizeof(sp));
                    sp.ib = cbuf; sp.il = clen; sp.ob = obuf; sp.obl = sizeof(obuf);
                    memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)&sp;
                    LONG rc2 = (LONG)call_r(sl, -54 /* Unpack */, &r);
                    if (rc2 == 0 && sp.ol == dlen && am_memcmp(obuf, data, (ULONG)dlen) == 0) sg = 1;
                }
                am_CloseLibrary(sl);
            }
            check(sg, subs[s]);
        }
    }

    /* 9. popupmenu.library v10 extras */
    {
        struct Library *lib = am_OpenLibrary("popupmenu.library", 10);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            ULONG v = call_r(lib, -120 /* PM_GetVersion */, &r);
            if ((v >> 16) == 10) good = 1;
            am_CloseLibrary(lib);
        }
        check(good, "popupmenu.library PM_GetVersion");
    }

    /* 10. amigasoundfx.library DSP FX */
    {
        struct Library *lib = am_OpenLibrary("amigasoundfx.library", 1);
        int good = 0;
        if (lib) {
            WORD buf[32], out[16];
            for (int i = 0; i < 32; i++) buf[i] = (WORD)(i * 100);
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)buf; r.d[0] = 32; r.d[1] = 31000;
            call_r(lib, -78 /* SFXNormalize */, &r);
            memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)buf; r.d[0] = 32; r.a[1] = (ULONG)(uintptr_t)out; r.d[1] = 16;
            LONG rl = (LONG)call_r(lib, -90 /* SFXResample */, &r);
            if (buf[31] == 31000 && rl == 16) good = 1;
            am_CloseLibrary(lib);
        }
        check(good, "amigasoundfx.library Normalize/Resample");
    }

    /* 11. ixemul.library extended POSIX */
    {
        struct Library *lib = am_OpenLibrary("ixemul.library", 48);
        int good = 0;
        if (lib) {
            char rp[256];
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)"SYS:Libs"; r.a[1] = (ULONG)(uintptr_t)rp;
            STRPTR p = (STRPTR)(uintptr_t)call_r(lib, -234 /* ix_realpath */, &r);
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)"SYS:Libs"; r.d[0] = 0;
            LONG ac = (LONG)call_r(lib, -186 /* ix_access */, &r);
            if (p && (am_strcmp(rp, "SYS:Libs") == 0 || am_strcmp(rp, "DH0:Libs") == 0 || am_strcmp(rp, "AmigaSys:Libs") == 0) && ac == 0) good = 1;
            am_CloseLibrary(lib);
        }
        check(good, "ixemul.library access/realpath");
    }

    /* 12. render.library v40 extras */
    {
        struct Library *lib = am_OpenLibrary("render.library", 40);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = 0; r.d[0] = 64;
            APTR v = (APTR)(uintptr_t)call_r(lib, -150 /* AllocRenderVec */, &r);
            ULONG src[2] = { 0xFF000000U, 0xFFFFFFFFU }, dst[2] = { 0, 0 };
            memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)src; r.d[0] = 2; r.d[1] = 1;
            r.d[2] = 0x00FF0000U; r.d[3] = 256; r.a[1] = (ULONG)(uintptr_t)dst; r.a[2] = 0;
            call_r(lib, -222 /* TintRGBArrayA */, &r);
            if (v && (dst[0] & 0x00FFFFFFU) == 0x00FF0000U) good = 1;
            if (v) { memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)v; call_r(lib, -156, &r); }
            am_CloseLibrary(lib);
        }
        check(good, "render.library AllocRenderVec/TintRGBArrayA");
    }

    /* 13. guigfx.library v20 extras */
    {
        struct Library *lib = am_OpenLibrary("guigfx.library", 20);
        int good = 0;
        if (lib) {
            ULONG pix[4] = { 0xFF000000U, 0xFF112233U, 0xFF445566U, 0xFFFFFFFFU };
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)pix; r.d[0] = 2; r.d[1] = 2; r.a[1] = 0;
            APTR pic = (APTR)(uintptr_t)call_r(lib, -30 /* MakePictureA */, &r);
            if (pic) {
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)pic; r.d[0] = 5 /* NEGATIVE */; r.a[1] = 0;
                call_r(lib, -138 /* DoPictureMethodA */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)pic; r.d[0] = 0; r.a[1] = 0;
                ULONG *p = (ULONG *)(uintptr_t)call_r(lib, -150 /* LockPictureA */, &r);
                if (p && p[0] == 0xFFFFFFFFU && p[3] == 0xFF000000U) good = 1;
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)pic; call_r(lib, -54, &r);
            }
            am_CloseLibrary(lib);
        }
        check(good, "guigfx.library DoPictureMethodA(NEGATIVE)");
    }

    /* === PART B: ALL 34 NEW AMINET LIBRARIES === */

    /* 14. arp.library */
    {
        struct Library *lib = am_OpenLibrary("arp.library", 40);
        int good = 0;
        if (lib) {
            am_regs_t r;
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)"-42";
            LONG v = (LONG)call_r(lib, -60 /* Atol */, &r);
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)"#?.library"; r.a[1] = (ULONG)(uintptr_t)"arp.library";
            BOOL pm = (BOOL)call_r(lib, -156 /* PatternMatch */, &r);
            char pbuf[64]; am_strcpy(pbuf, "SYS:Libs");
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)pbuf; r.a[1] = (ULONG)(uintptr_t)"arp.library";
            call_r(lib, -222 /* TackOn */, &r);
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)pbuf;
            STRPTR bn = (STRPTR)(uintptr_t)call_r(lib, -216 /* BaseName */, &r);
            if (v == -42 && pm && bn && am_strcmp(bn, "arp.library") == 0 && am_strcmp(pbuf, "SYS:Libs/arp.library") == 0) good = 1;
            am_CloseLibrary(lib);
        }
        check(good, "arp.library Atol/PatternMatch/TackOn/BaseName");
    }

    /* 15. req.library */
    {
        struct Library *lib = am_OpenLibrary("req.library", 2);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = 0x20 /* 'a' */; r.d[1] = 1 /* shift */;
            ULONG ch = call_r(lib, -72 /* RawKeyToAscii */, &r);
            if (ch == 'A') good = 1;
            am_CloseLibrary(lib);
        }
        check(good, "req.library RawKeyToAscii");
    }

    /* 16. wizard.library */
    {
        struct Library *lib = am_OpenLibrary("wizard.library", 42);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)"test.wizard";
            APTR s = (APTR)(uintptr_t)call_r(lib, -30 /* OpenSurfaceA */, &r);
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)s;
            APTR wh = (APTR)(uintptr_t)call_r(lib, -42 /* AllocWindowHandle */, &r);
            if (s && wh) good = 1;
            if (wh) { memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)wh; call_r(lib, -66, &r); }
            if (s) { memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)s; call_r(lib, -36, &r); }
            am_CloseLibrary(lib);
        }
        check(good, "wizard.library Surface/WindowHandle");
    }

    /* 17. chunky.library */
    {
        struct Library *lib = am_OpenLibrary("chunky.library", 4);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = 16; r.d[1] = 16;
            APTR bm = (APTR)(uintptr_t)call_r(lib, -30, &r);
            if (bm) {
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)bm; r.d[0] = 2; r.d[1] = 2; r.d[2] = 4; r.d[3] = 4; r.d[4] = 99;
                call_r(lib, -72 /* FillRect */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)bm; r.d[0] = 3; r.d[1] = 3;
                ULONG px = call_r(lib, -54 /* ReadPixel */, &r);
                if (px == 99) good = 1;
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)bm; call_r(lib, -36, &r);
            }
            am_CloseLibrary(lib);
        }
        check(good, "chunky.library Alloc/FillRect/ReadPixel");
    }

    /* 18. amf.library */
    {
        struct Library *lib = am_OpenLibrary("amf.library", 10);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = 0; r.a[1] = 0;
            APTR a = (APTR)(uintptr_t)call_r(lib, -30 /* AmfOpen */, &r);
            if (a) {
                ULONG arr[4] = { 0, 0, 10, 10 };
                memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a; r.a[0] = (ULONG)(uintptr_t)arr; r.d[1] = 4; r.d[0] = 4;
                ULONG rc = call_r(lib, -42 /* AmfFunction */, &r);
                if (rc == 0) good = 1;
                memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a; call_r(lib, -36, &r);
            }
            am_CloseLibrary(lib);
        }
        check(good, "amf.library Open/Function/Close");
    }

    /* 19 & 20. png.library + pngalpha.library */
    {
        struct Library *png = am_OpenLibrary("png.library", 16);
        struct Library *pa  = am_OpenLibrary("pngalpha.library", 2);
        int good = 0;
        if (png && pa) {
            UBYTE img[4 * 4 * 4], out_png[512], dec[4 * 4 * 4];
            for (int i = 0; i < 64; i++) img[i] = (UBYTE)(i * 3);
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)img; r.d[0] = 4; r.d[1] = 4;
            r.a[1] = (ULONG)(uintptr_t)out_png; r.d[2] = sizeof(out_png);
            LONG plen = (LONG)call_r(png, -66 /* encode */, &r);
            if (plen > 33) {
                ULONG w = 0, h = 0;
                memset(&r, 0, sizeof(r));
                r.a[0] = (ULONG)(uintptr_t)out_png; r.d[0] = (ULONG)plen;
                r.a[1] = (ULONG)(uintptr_t)dec; r.d[1] = sizeof(dec);
                r.a[2] = (ULONG)(uintptr_t)&w; r.a[3] = (ULONG)(uintptr_t)&h;
                LONG drc = (LONG)call_r(png, -60 /* decode */, &r);
                UBYTE alpha[16];
                memset(&r, 0, sizeof(r));
                r.a[0] = (ULONG)(uintptr_t)dec; r.a[1] = (ULONG)(uintptr_t)alpha; r.d[0] = 16;
                call_r(pa, -42 /* ExtractAlpha */, &r);
                if (drc == 0 && w == 4 && h == 4 && am_memcmp(img, dec, 64) == 0 && alpha[0] == img[3]) good = 1;
            }
        }
        if (pa) am_CloseLibrary(pa);
        if (png) am_CloseLibrary(png);
        check(good, "png.library + pngalpha.library encode/decode/alpha");
    }

    /* 21. freetype2.library */
    {
        struct Library *lib = am_OpenLibrary("freetype2.library", 2);
        int good = 0;
        if (lib) {
            APTR ft = NULL, face = NULL;
            am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)&ft;
            call_r(lib, -30 /* Init */, &r);
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)ft; r.a[1] = 0; r.d[0] = 0; r.d[1] = 0; r.a[2] = (ULONG)(uintptr_t)&face;
            call_r(lib, -42 /* New_Memory_Face */, &r);
            if (ft && face) {
                UBYTE *bm = NULL; ULONG w = 0, h = 0;
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)face; r.d[0] = 'A'; r.d[1] = 0;
                call_r(lib, -78 /* Load_Glyph */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)face; r.a[1] = (ULONG)(uintptr_t)&bm; r.a[2] = (ULONG)(uintptr_t)&w; r.a[3] = (ULONG)(uintptr_t)&h;
                call_r(lib, -84 /* Render_Glyph */, &r);
                if (bm && w > 0 && h > 0) good = 1;
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)face; call_r(lib, -54, &r);
            }
            if (ft) { memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)ft; call_r(lib, -36, &r); }
            am_CloseLibrary(lib);
        }
        check(good, "freetype2.library Init/Face/RenderGlyph('A')");
    }

    /* 22. cairo.library */
    {
        struct Library *lib = am_OpenLibrary("cairo.library", 1);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = 0; r.d[1] = 16; r.d[2] = 16;
            APTR surf = (APTR)(uintptr_t)call_r(lib, -30 /* surface_create */, &r);
            if (surf) {
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)surf;
                APTR cr = (APTR)(uintptr_t)call_r(lib, -72 /* create */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)cr; r.d[0] = 255; r.d[1] = 128; r.d[2] = 64; r.d[3] = 255;
                call_r(lib, -84 /* set_source_rgba */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)cr; r.d[0] = 2; r.d[1] = 2; r.d[2] = 8; r.d[3] = 8;
                call_r(lib, -108 /* rectangle */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)cr; call_r(lib, -120 /* fill */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)surf;
                ULONG *px = (ULONG *)(uintptr_t)call_r(lib, -48 /* get_data */, &r);
                if (px && px[4 * 16 + 4] == 0xFFFF8040UL) good = 1;
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)cr; call_r(lib, -78, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)surf; call_r(lib, -42, &r);
            }
            am_CloseLibrary(lib);
        }
        check(good, "cairo.library Surface/Rect/Fill");
    }

    /* 23 & 24. medplayer.library + octaplayer.library */
    {
        struct Library *mp = am_OpenLibrary("medplayer.library", 7);
        struct Library *op = am_OpenLibrary("octaplayer.library", 7);
        int good = (mp != NULL && op != NULL);
        if (mp) { am_regs_t r; memset(&r, 0, sizeof(r)); call_r(mp, -30, &r); call_r(mp, -36, &r); am_CloseLibrary(mp); }
        if (op) { am_regs_t r; memset(&r, 0, sizeof(r)); call_r(op, -30, &r); call_r(op, -36, &r); am_CloseLibrary(op); }
        check(good, "medplayer.library + octaplayer.library");
    }

    /* 25. 6581sid.library */
    {
        struct Library *lib = am_OpenLibrary("6581sid.library", 1);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            APTR s = (APTR)(uintptr_t)call_r(lib, -30 /* SID_Alloc */, &r);
            if (s) {
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)s; r.d[0] = 0; r.d[1] = 0x50; call_r(lib, -48, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)s; r.d[0] = 1; r.d[1] = 0x10; call_r(lib, -48, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)s; r.d[0] = 4; r.d[1] = 0x21; call_r(lib, -48, &r); /* saw */
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)s; r.d[0] = 24; r.d[1] = 15; call_r(lib, -48, &r);
                WORD pcm[32]; memset(pcm, 0, sizeof(pcm));
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)s; r.a[1] = (ULONG)(uintptr_t)pcm; r.d[0] = 32; r.d[1] = 22050;
                LONG got = (LONG)call_r(lib, -66 /* RenderPCM */, &r);
                int nz = 0; for (int i = 0; i < 32; i++) if (pcm[i] != 0) nz = 1;
                if (got == 32 && nz) good = 1;
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)s; call_r(lib, -36, &r);
            }
            am_CloseLibrary(lib);
        }
        check(good, "6581sid.library WriteReg/RenderPCM");
    }

    /* 26 & 27. dbplayer.library + mhi.library */
    {
        struct Library *db = am_OpenLibrary("dbplayer.library", 2);
        struct Library *mh = am_OpenLibrary("mhi.library", 1);
        int good = 0;
        if (db && mh) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            call_r(db, -30, &r);
            memset(&r, 0, sizeof(r)); r.a[0] = 0; r.d[0] = 0;
            APTR md = (APTR)(uintptr_t)call_r(mh, -30, &r);
            if (md) {
                memset(&r, 0, sizeof(r)); r.a[3] = (ULONG)(uintptr_t)md; call_r(mh, -60 /* Play */, &r);
                ULONG st = call_r(mh, -54 /* GetStatus */, &r);
                if (st == 1) good = 1;
                call_r(mh, -36, &r);
            }
        }
        if (mh) am_CloseLibrary(mh);
        if (db) am_CloseLibrary(db);
        check(good, "dbplayer.library + mhi.library");
    }

    /* 28-31. vorbisfile, a52, wavpack, cddb */
    {
        struct Library *ov = am_OpenLibrary("vorbisfile.library", 3);
        struct Library *a5 = am_OpenLibrary("a52.library", 1);
        struct Library *wp = am_OpenLibrary("wavpack.library", 5);
        struct Library *cd = am_OpenLibrary("cddb.library", 44);
        int good = 0;
        if (ov && a5 && wp && cd) {
            ULONG offs[2] = { 2, 182 };
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)offs; r.d[0] = 2; r.d[1] = 302;
            ULONG id = call_r(cd, -30 /* CDDB_CalcDiscID */, &r);
            /* sum(2)+sum(182)=2+11=13 -> (13<<24)|((300)<<8)|2 = 0x0D012C02 */
            if (id == 0x0D012C02UL) good = 1;
        }
        if (cd) am_CloseLibrary(cd);
        if (wp) am_CloseLibrary(wp);
        if (a5) am_CloseLibrary(a5);
        if (ov) am_CloseLibrary(ov);
        check(good, "vorbisfile/a52/wavpack/cddb (CDDB discID exact)");
    }

    /* 32. lz4.library */
    {
        struct Library *lib = am_OpenLibrary("lz4.library", 1);
        int good = 0;
        if (lib) {
            const char msg[] = "LZ4_TEST_BLOCK_REPEATED_REPEATED_REPEATED_REPEATED_DATA!";
            LONG slen = (LONG)sizeof(msg) - 1;
            UBYTE cb[128], db[128];
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)msg; r.a[1] = (ULONG)(uintptr_t)cb; r.d[0] = (ULONG)slen; r.d[1] = sizeof(cb);
            LONG cl = (LONG)call_r(lib, -48 /* compress_default */, &r);
            if (cl > 0 && cl < slen) {
                memset(&r, 0, sizeof(r));
                r.a[0] = (ULONG)(uintptr_t)cb; r.a[1] = (ULONG)(uintptr_t)db; r.d[0] = (ULONG)cl; r.d[1] = sizeof(db);
                LONG dl = (LONG)call_r(lib, -54 /* decompress_safe */, &r);
                if (dl == slen && am_memcmp(db, msg, (ULONG)slen) == 0) good = 1;
            }
            am_CloseLibrary(lib);
        }
        check(good, "lz4.library compress/decompress");
    }

    /* 33-36. lzma, bz2, zstd, brotli */
    {
        const char msg[] = "COMPRESS_ROUNDTRIP_PAYLOAD_1234567890_1234567890!";
        ULONG slen = (ULONG)sizeof(msg) - 1;
        UBYTE cb[256], db[256];
        int ok_all = 1;

        struct Library *lm = am_OpenLibrary("lzma.library", 5);
        if (lm) {
            ULONG opos = 0, ipos = 0, dop = 0, meml = 0x1000000;
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.d[0] = 6; r.d[1] = 0; r.a[0] = 0; r.a[1] = (ULONG)(uintptr_t)msg; r.d[2] = slen;
            r.a[2] = (ULONG)(uintptr_t)cb; r.a[3] = (ULONG)(uintptr_t)&opos; r.d[3] = sizeof(cb);
            LONG rc1 = (LONG)call_r(lm, -48, &r);
            memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)&meml; r.d[0] = 0; r.a[1] = 0;
            r.a[2] = (ULONG)(uintptr_t)cb; r.a[3] = (ULONG)(uintptr_t)&ipos; r.d[1] = opos;
            r.a[4] = (ULONG)(uintptr_t)db; r.a[5] = (ULONG)(uintptr_t)&dop; r.d[2] = sizeof(db);
            LONG rc2 = (LONG)call_r(lm, -54, &r);
            if (rc1 != 0 || rc2 != 0 || dop != slen || am_memcmp(db, msg, slen) != 0) ok_all = 0;
            am_CloseLibrary(lm);
        } else ok_all = 0;

        struct Library *bz = am_OpenLibrary("bz2.library", 1);
        if (bz) {
            ULONG cl = sizeof(cb), dl = sizeof(db);
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)cb; r.a[1] = (ULONG)(uintptr_t)&cl; r.a[2] = (ULONG)(uintptr_t)msg; r.d[0] = slen; r.d[1] = 6;
            LONG rc1 = (LONG)call_r(bz, -36, &r);
            memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)db; r.a[1] = (ULONG)(uintptr_t)&dl; r.a[2] = (ULONG)(uintptr_t)cb; r.d[0] = cl;
            LONG rc2 = (LONG)call_r(bz, -42, &r);
            if (rc1 != 0 || rc2 != 0 || dl != slen || am_memcmp(db, msg, slen) != 0) ok_all = 0;
            am_CloseLibrary(bz);
        } else ok_all = 0;

        struct Library *zs = am_OpenLibrary("zstd.library", 1);
        if (zs) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)cb; r.d[0] = sizeof(cb); r.a[1] = (ULONG)(uintptr_t)msg; r.d[1] = slen; r.d[2] = 3;
            ULONG cl = call_r(zs, -48, &r);
            memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)db; r.d[0] = sizeof(db); r.a[1] = (ULONG)(uintptr_t)cb; r.d[1] = cl;
            ULONG dl = call_r(zs, -54, &r);
            if (dl != slen || am_memcmp(db, msg, slen) != 0) ok_all = 0;
            am_CloseLibrary(zs);
        } else ok_all = 0;

        struct Library *br = am_OpenLibrary("brotli.library", 1);
        if (br) {
            ULONG cl = sizeof(cb), dl = sizeof(db);
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.d[0] = 4; r.d[3] = slen; r.a[0] = (ULONG)(uintptr_t)msg; r.a[1] = (ULONG)(uintptr_t)&cl; r.a[2] = (ULONG)(uintptr_t)cb;
            LONG rc1 = (LONG)call_r(br, -48, &r);
            memset(&r, 0, sizeof(r));
            r.d[0] = cl; r.a[0] = (ULONG)(uintptr_t)cb; r.a[1] = (ULONG)(uintptr_t)&dl; r.a[2] = (ULONG)(uintptr_t)db;
            LONG rc2 = (LONG)call_r(br, -54, &r);
            if (rc1 != 1 || rc2 != 1 || dl != slen || am_memcmp(db, msg, slen) != 0) ok_all = 0;
            am_CloseLibrary(br);
        } else ok_all = 0;

        check(ok_all, "lzma/bz2/zstd/brotli round-trips");
    }

    /* 37. zip.library */
    {
        struct Library *lib = am_OpenLibrary("zip.library", 1);
        int good = 0;
        if (lib) {
            UBYTE zbuf[512], out[64];
            am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)zbuf; r.d[0] = sizeof(zbuf);
            APTR z = (APTR)(uintptr_t)call_r(lib, -36 /* create */, &r);
            if (z) {
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)z; r.a[1] = (ULONG)(uintptr_t)"hi.txt"; r.a[2] = (ULONG)(uintptr_t)"AmigaZIP!"; r.d[0] = 9;
                call_r(lib, -42 /* add */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)z;
                ULONG zlen = call_r(lib, -66 /* finalize */, &r);
                call_r(lib, -72 /* close */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)zbuf; r.d[0] = zlen;
                APTR zr = (APTR)(uintptr_t)call_r(lib, -30 /* open */, &r);
                if (zr) {
                    memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)zr; r.d[0] = 0; r.a[1] = (ULONG)(uintptr_t)out; r.d[1] = sizeof(out);
                    LONG el = (LONG)call_r(lib, -60 /* extract */, &r);
                    if (el == 9 && am_memcmp(out, "AmigaZIP!", 9) == 0) good = 1;
                    memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)zr; call_r(lib, -72, &r);
                }
            }
            am_CloseLibrary(lib);
        }
        check(good, "zip.library create/add/finalize/extract");
    }

    /* 38. expat.library */
    {
        struct Library *lib = am_OpenLibrary("expat.library", 4);
        int good = 0;
        if (lib) {
            xml_state_t st; memset(&st, 0, sizeof(st));
            am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = 0;
            APTR p = (APTR)(uintptr_t)call_r(lib, -30 /* ParserCreate */, &r);
            if (p) {
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)p; r.a[1] = (ULONG)(uintptr_t)&st;
                call_r(lib, -48 /* SetUserData */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)p; r.a[1] = (ULONG)(uintptr_t)my_xml_start; r.a[2] = (ULONG)(uintptr_t)my_xml_end;
                call_r(lib, -54 /* SetElementHandler */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)p; r.a[1] = (ULONG)(uintptr_t)my_xml_cdata;
                call_r(lib, -60 /* SetCharacterDataHandler */, &r);
                const char xml[] = "<root id=\"7\"><item>Hello &amp; World</item></root>";
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)p; r.a[1] = (ULONG)(uintptr_t)xml; r.d[0] = sizeof(xml) - 1; r.d[1] = 1;
                LONG okp = (LONG)call_r(lib, -72 /* Parse */, &r);
                if (okp && st.starts == 2 && st.ends == 2 && st.attr_ok && st.cdata_ok) good = 1;
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)p; call_r(lib, -42, &r);
            }
            am_CloseLibrary(lib);
        }
        check(good, "expat.library SAX parse + entities");
    }

    /* 39. sqlite3.library */
    {
        struct Library *lib = am_OpenLibrary("sqlite3.library", 3);
        int good = 0;
        if (lib) {
            APTR db = NULL;
            am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)":memory:"; r.a[1] = (ULONG)(uintptr_t)&db;
            call_r(lib, -42 /* open */, &r);
            if (db) {
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)db;
                r.a[1] = (ULONG)(uintptr_t)"CREATE TABLE t (id, name); INSERT INTO t VALUES (1, 'Amiga');";
                call_r(lib, -54 /* exec */, &r);
                APTR st = NULL;
                const char *sel = "SELECT name FROM t WHERE id = 1";
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)db; r.a[1] = (ULONG)(uintptr_t)sel;
                r.d[0] = (ULONG)am_strlen(sel); r.a[2] = (ULONG)(uintptr_t)&st; r.a[3] = 0;
                call_r(lib, -60 /* prepare_v2 */, &r);
                if (st) {
                    memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)st;
                    LONG sr = (LONG)call_r(lib, -66 /* step */, &r);
                    memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)st; r.d[0] = 0;
                    CONST_STRPTR txt = (CONST_STRPTR)(uintptr_t)call_r(lib, -90 /* column_text */, &r);
                    if (sr == 100 && txt && am_strcmp(txt, "Amiga") == 0) good = 1;
                    memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)st; call_r(lib, -72, &r);
                }
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)db; call_r(lib, -48, &r);
            }
            am_CloseLibrary(lib);
        }
        check(good, "sqlite3.library CREATE/INSERT/SELECT");
    }

    /* 40. crc.library (IEEE CRC32, MD5("abc"), SHA256("abc")) */
    {
        struct Library *lib = am_OpenLibrary("crc.library", 2);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)"123456789"; r.d[0] = 9; r.d[1] = 0;
            ULONG c32 = call_r(lib, -42 /* CRC32 */, &r);
            UBYTE md5[16], sha[32];
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)"abc"; r.d[0] = 3; r.a[1] = (ULONG)(uintptr_t)md5;
            call_r(lib, -60 /* MD5 */, &r);
            memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)"abc"; r.d[0] = 3; r.a[1] = (ULONG)(uintptr_t)sha;
            call_r(lib, -72 /* SHA256 */, &r);
            /* MD5("abc") starts 90 01 50 98; SHA256("abc") starts ba 78 16 bf */
            if (c32 == 0xCBF43926UL &&
                md5[0] == 0x90 && md5[1] == 0x01 && md5[2] == 0x50 && md5[3] == 0x98 &&
                sha[0] == 0xBA && sha[1] == 0x78 && sha[2] == 0x16 && sha[3] == 0xBF) good = 1;
            am_CloseLibrary(lib);
        }
        check(good, "crc.library CRC32/MD5/SHA256 exact vectors");
    }

    /* 41. bignum.library */
    {
        struct Library *lib = am_OpenLibrary("bignum.library", 37);
        int good = 0;
        if (lib) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            APTR a = (APTR)(uintptr_t)call_r(lib, -30, &r);
            APTR b = (APTR)(uintptr_t)call_r(lib, -30, &r);
            APTR c = (APTR)(uintptr_t)call_r(lib, -30, &r);
            APTR res = (APTR)(uintptr_t)call_r(lib, -30, &r);
            if (a && b && c && res) {
                char hx[64];
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)a; r.a[1] = (ULONG)(uintptr_t)"100000000"; call_r(lib, -48, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)res; r.a[1] = (ULONG)(uintptr_t)a; r.a[2] = (ULONG)(uintptr_t)a; call_r(lib, -90 /* Mul */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)res; r.a[1] = (ULONG)(uintptr_t)hx; r.d[0] = sizeof(hx); call_r(lib, -54, &r);
                int mul_ok = (am_strcmp(hx, "10000000000000000") == 0);
                /* ModExp(2, 100, 997) = 907 */
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)a; r.d[0] = 2; call_r(lib, -42, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)b; r.d[0] = 100; call_r(lib, -42, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)c; r.d[0] = 997; call_r(lib, -42, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)res; r.a[1] = (ULONG)(uintptr_t)a; r.a[2] = (ULONG)(uintptr_t)b; r.a[3] = (ULONG)(uintptr_t)c;
                call_r(lib, -102 /* ModExp */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)res; r.a[1] = (ULONG)(uintptr_t)hx; r.d[0] = sizeof(hx); call_r(lib, -66 /* ToDec */, &r);
                if (mul_ok && am_strcmp(hx, "907") == 0) good = 1;
            }
            if (a) { memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)a; call_r(lib, -36, &r); }
            if (b) { memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)b; call_r(lib, -36, &r); }
            if (c) { memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)c; call_r(lib, -36, &r); }
            if (res) { memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)res; call_r(lib, -36, &r); }
            am_CloseLibrary(lib);
        }
        check(good, "bignum.library Mul/ModExp exact");
    }

    /* 42 & 43. openpci.library + prometheus.library */
    {
        struct Library *op = am_OpenLibrary("openpci.library", 2);
        struct Library *pr = am_OpenLibrary("prometheus.library", 2);
        int good = 0;
        if (op && pr) {
            am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = 0x1234; r.d[1] = 0x1111; r.a[0] = 0;
            APTR dev = (APTR)(uintptr_t)call_r(op, -36 /* pci_find_device */, &r);
            memset(&r, 0, sizeof(r)); r.d[0] = 0; r.a[0] = (ULONG)(uintptr_t)dev;
            ULONG vid = call_r(op, -60 /* read_config_word */, &r);
            struct TagItem pt[2] = { { TAG_USER + 1U, 0x8086 }, { TAG_DONE, 0 } };
            memset(&r, 0, sizeof(r)); r.a[0] = 0; r.a[1] = (ULONG)(uintptr_t)pt;
            APTR bd = (APTR)(uintptr_t)call_r(pr, -30 /* FindBoard */, &r);
            if (dev && vid == 0x1234 && bd) good = 1;
        }
        if (pr) am_CloseLibrary(pr);
        if (op) am_CloseLibrary(op);
        check(good, "openpci.library + prometheus.library");
    }

    /* 44-47. muitoolkit, configio, containers, minigl */
    {
        struct Library *mt = am_OpenLibrary("muitoolkit.library", 2);
        struct Library *cf = am_OpenLibrary("configio.library", 1);
        struct Library *cn = am_OpenLibrary("containers.library", 1);
        struct Library *mg = am_OpenLibrary("minigl.library", 2);
        int good = 0;
        if (mt && cf && cn && mg) {
            int ok_c = 0, ok_n = 0, ok_m = 0;
            am_regs_t r;
            /* configio */
            memset(&r, 0, sizeof(r)); r.a[0] = 0;
            APTR c = (APTR)(uintptr_t)call_r(cf, -30, &r);
            if (c) {
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)c; r.a[1] = (ULONG)(uintptr_t)"k"; r.d[0] = 777;
                call_r(cf, -66 /* SetInt */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)c; r.a[1] = (ULONG)(uintptr_t)"k"; r.d[0] = 0;
                if ((LONG)call_r(cf, -60 /* GetInt */, &r) == 777) ok_c = 1;
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)c; call_r(cf, -36, &r);
            }
            /* containers */
            memset(&r, 0, sizeof(r)); r.d[0] = 8;
            APTR a = (APTR)(uintptr_t)call_r(cn, -30, &r);
            if (a) {
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)a; r.d[0] = 30; call_r(cn, -42, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)a; r.d[0] = 10; call_r(cn, -42, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)a; r.d[0] = 20; call_r(cn, -42, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)a; call_r(cn, -66 /* Sort */, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)a; r.d[0] = 0;
                ULONG f0 = call_r(cn, -48, &r);
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)a; r.d[0] = 2;
                ULONG f2 = call_r(cn, -48, &r);
                if (f0 == 10 && f2 == 30) ok_n = 1;
                memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)a; call_r(cn, -36, &r);
            }
            /* minigl */
            memset(&r, 0, sizeof(r)); r.d[0] = 0x1F00;
            CONST_STRPTR v = (CONST_STRPTR)(uintptr_t)call_r(mg, -84 /* GetString */, &r);
            if (v && v[0]) ok_m = 1;
            if (ok_c && ok_n && ok_m) good = 1;
        }
        if (mg) am_CloseLibrary(mg);
        if (cn) am_CloseLibrary(cn);
        if (cf) am_CloseLibrary(cf);
        if (mt) am_CloseLibrary(mt);
        check(good, "muitoolkit/configio/containers/minigl");
    }

    /* 26. Newly added clean-room Amiga libraries (23 libs) */
    {
        static const char *const new_libs[23] = {
            "mysticview.library", "cgxsystem.library", "cgxvideo.library",
            "dopus.library", "accounts.library", "services.library", "ixnet.library",
            "mpega020.library", "mpega040.library", "mpega060.library",
            "octamixplayer.library", "playsid.library", "ptplay.library",
            "ogg.library", "flac.library",
            "explode.library", "crm.library", "lh.library", "xvs.library",
            "uni.library", "iconv.library", "regex.library", "amigainput.library"
        };
        int opened = 0;
        for (int i = 0; i < 23; i++) {
            struct Library *l = am_OpenLibrary(new_libs[i], 0);
            if (l) {
                opened++;
                am_CloseLibrary(l);
            }
        }
        check(opened == 23, "23 new clean-room libs OpenLibrary");

        /* Functional checks: regex, uni, dopus, explode, xvs */
        int fg = 1;
        struct Library *rgx = am_OpenLibrary("regex.library", 1);
        if (rgx) {
            UBYTE re[140]; memset(re, 0, sizeof(re));
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)re; r.a[1] = (ULONG)(uintptr_t)"^Amiga.*60$"; r.d[0] = 0;
            if ((LONG)call_r(rgx, -30, &r) != 0) fg = 0;
            memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)re; r.a[1] = (ULONG)(uintptr_t)"AmigaOS68060";
            if ((LONG)call_r(rgx, -36, &r) != 0) fg = 0;
            am_CloseLibrary(rgx);
        } else fg = 0;

        struct Library *uni = am_OpenLibrary("uni.library", 5);
        if (uni) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)"A\xC3\xA9Z"; /* 3 code points */
            if (call_r(uni, -54, &r) != 3U) fg = 0;
            am_CloseLibrary(uni);
        } else fg = 0;

        struct Library *dp = am_OpenLibrary("dopus.library", 22);
        if (dp) {
            char up[16];
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)"amiga"; r.a[1] = (ULONG)(uintptr_t)up;
            call_r(dp, -48, &r);
            if (am_strcmp(up, "AMIGA") != 0) fg = 0;
            am_CloseLibrary(dp);
        } else fg = 0;

        struct Library *ex = am_OpenLibrary("explode.library", 5);
        if (ex) {
            UBYTE src[16] = {'I','M','P','!',0,0,0,4,0,0,0,4,'T','E','S','T'};
            UBYTE dst[8]; memset(dst, 0, sizeof(dst));
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)src; r.d[0] = 16; r.a[1] = (ULONG)(uintptr_t)dst; r.d[1] = 8;
            if ((LONG)call_r(ex, -42, &r) != 4 || am_memcmp(dst, "TEST", 4) != 0) fg = 0;
            am_CloseLibrary(ex);
        } else fg = 0;

        struct Library *xv = am_OpenLibrary("xvs.library", 33);
        if (xv) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)"CLEAN"; r.d[0] = 5;
            if ((LONG)call_r(xv, -48, &r) != 0) fg = 0;
            am_CloseLibrary(xv);
        } else fg = 0;

        check(fg, "new libs functional (regex/uni/dopus/explode/xvs)");
    }

    char summary[64], n1[12], n2[12];
    am_ultoa((ULONG)g_pass, n1, 10);
    am_ultoa((ULONG)(g_pass + g_fail), n2, 10);
    am_strcpy(summary, g_fail == 0 ? "AMINET_LIBS_WAVE3_TEST: PASS (" : "AMINET_LIBS_WAVE3_TEST: FAIL (");
    am_strcat(summary, n1);
    am_strcat(summary, "/");
    am_strcat(summary, n2);
    am_strcat(summary, " checks)\n");
    puts_dos(summary);
    am_CloseLibrary(g_dos);
    return g_fail == 0 ? 0 : 20;
}

__asm__(
    ".section .text._start, \"ax\", @progbits\n"
    ".global _start\n"
    "_start:\n"
    "    jsr     test_main\n"
    "    rts\n"
    ".section .text, \"ax\", @progbits\n"
    ".global __amiga_lvo_call\n"
    "__amiga_lvo_call:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  48(%sp), %a6\n"
    "    move.l  %a6, %a0\n"
    "    add.l   52(%sp), %a0\n"
    "    move.l  56(%sp), %a1\n"
    "    pea     .Lw3_ret(%pc)\n"
    "    move.l  %a0, -(%sp)\n"
    "    movem.l (%a1), %d0-%d7/%a0-%a5\n"
    "    rts\n"
    ".Lw3_ret:\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
);
'''

def main():
    out = sys.argv[1]
    elf2hunk = sys.argv[2]
    repo = sys.argv[3]
    ld = os.path.join(repo, "ndk", "libamiga", "amiga_hunk.ld")
    inc = os.path.join(repo, "libs", "aminet")
    with tempfile.TemporaryDirectory() as td:
        c_path = os.path.join(td, "aminet_libs_wave3_test.c")
        e_path = os.path.join(td, "aminet_libs_wave3_test.elf")
        with open(c_path, "w") as f:
            f.write(C_SRC)
        subprocess.check_call([
            "m68k-linux-gnu-gcc", "-m68060", "-Os", "-ffreestanding",
            "-fno-pic", "-fno-pie", "-fno-common", "-fno-stack-protector",
            "-fno-jump-tables", "-nostdlib", "-Wl,-q", f"-T{ld}",
            f"-I{inc}", c_path, "-lgcc", "-o", e_path
        ])
        subprocess.check_call([elf2hunk, e_path, out])
    print(f"Generated {out}: {os.path.getsize(out)} bytes")

if __name__ == "__main__":
    main()
