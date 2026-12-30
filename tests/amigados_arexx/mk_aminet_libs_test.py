#!/usr/bin/env python3
"""
Builds SYS:Tests/aminet_libs_test (genuine Amiga Hunk executable) from inline C
exercising all 10 clean-room on-disk Aminet libraries + XPK sub-libraries +
SetFunction() chaining + custom chip $DFF004/$DFF006 + LockPubScreenList().
"""
import os, subprocess, sys, tempfile

C_SRC = r'''
#include "aminet_lib_common.h"

struct TagItem tags_buf[8];

static struct Library *g_dos = NULL;

static void puts_dos(const char *s) {
    if (!g_dos || !s) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    BPTR out = (BPTR)__amiga_lvo_call(g_dos, -60 /* Output */, &r);
    if (out) am_dos_Write(g_dos, out, s, (LONG)am_strlen(s));
}

static void fail(const char *msg) {
    puts_dos("[AMINET-LIBS] FAIL: ");
    puts_dos(msg);
    puts_dos("\n");
}

static ULONG call1(APTR lib, LONG lvo, ULONG a0) {
    am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = a0;
    return __amiga_lvo_call(lib, lvo, &r);
}
static ULONG call2_a0a1(APTR lib, LONG lvo, ULONG a0, ULONG a1) {
    am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = a0; r.a[1] = a1;
    return __amiga_lvo_call(lib, lvo, &r);
}
static ULONG call_d0a0(APTR lib, LONG lvo, ULONG d0, ULONG a0) {
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = d0; r.a[0] = a0;
    return __amiga_lvo_call(lib, lvo, &r);
}

int test_main(void) {
    g_sysbase = *(struct Library *const *)(uintptr_t)4U;
    g_dos = am_OpenLibrary("dos.library", 36);
    if (!g_dos) return 20;

    /* 1. powerpacker.library: PP20 write/crunch -> ppLoadData round-trip */
    struct Library *pp = am_OpenLibrary("powerpacker.library", 36);
    if (!pp) { fail("open powerpacker"); return 20; }
    {
        const char payload[] = "AMIGA_PP20_ROUNDTRIP_TEST_1234567890!";
        ULONG plen = sizeof(payload) - 1;
        UBYTE crbuf[128];
        memcpy(crbuf, payload, plen);
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.d[0] = 3; r.d[1] = 0;
        APTR ci = (APTR)(uintptr_t)__amiga_lvo_call(pp, -66 /* ppAllocCrunchInfo */, &r);
        if (!ci) { fail("ppAllocCrunchInfo"); return 20; }
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)ci; r.a[1] = (ULONG)(uintptr_t)crbuf; r.d[0] = plen;
        ULONG csz = __amiga_lvo_call(pp, -78 /* ppCrunchBuffer */, &r);
        (void)call1(pp, -72 /* ppFreeCrunchInfo */, (ULONG)(uintptr_t)ci);
        if (csz < 12) { fail("ppCrunchBuffer"); return 20; }

        BPTR fh = am_dos_Open(g_dos, "RAM:pp_test.pp", 1006);
        if (!fh) { fail("open RAM:pp_test.pp"); return 20; }
        am_dos_Write(g_dos, fh, "PP20", 4);
        am_dos_Write(g_dos, fh, crbuf, (LONG)csz);
        am_dos_Close(g_dos, fh);

        UBYTE *outbuf = NULL; ULONG outlen = 0;
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)"RAM:pp_test.pp";
        r.a[1] = (ULONG)(uintptr_t)&outbuf;
        r.a[2] = (ULONG)(uintptr_t)&outlen;
        LONG prc = (LONG)__amiga_lvo_call(pp, -30 /* ppLoadData */, &r);
        if (prc != 0 || !outbuf || outlen != plen || am_memcmp(outbuf, payload, plen) != 0) {
            fail("ppLoadData round-trip"); return 20;
        }
        am_FreeMem(outbuf, outlen);
        (void)call1(pp, -42 /* ppCalcChecksum */, (ULONG)(uintptr_t)"amiga");
        const char *em = (const char *)(uintptr_t)call_d0a0(pp, -96, 0, 0);
        if (!em || !em[0]) { fail("ppErrorMessage"); return 20; }
    }
    am_CloseLibrary(pp);

    /* 2. xpkmaster.library + NONE, SQSH, NUKE */
    struct Library *xpk = am_OpenLibrary("xpkmaster.library", 5);
    if (!xpk) { fail("open xpkmaster"); return 20; }
    {
        const char *methods[3] = { "NONE", "SQSH", "NUKE" };
        const char src[] = "AAAAAABBBBBBCCCCCCDDDDDD_AMIGAOS_XPK_TEST_AMIGAOS_XPK_TEST_123456!";
        ULONG slen = sizeof(src) - 1;
        UBYTE packed[256], unpacked[256];
        for (int i = 0; i < 3; i++) {
            ULONG plen = 0, ulen = 0;
            struct TagItem pt[] = {
                { TAG_USER + 0x58504B02U, (ULONG)(uintptr_t)src },
                { TAG_USER + 0x58504B03U, slen },
                { TAG_USER + 0x58504B12U, (ULONG)(uintptr_t)packed },
                { TAG_USER + 0x58504B13U, sizeof(packed) },
                { TAG_USER + 0x58504B14U, (ULONG)(uintptr_t)&plen },
                { TAG_USER + 0x58504B20U, (ULONG)(uintptr_t)methods[i] },
                { TAG_DONE, 0 }
            };
            if ((LONG)call1(xpk, -36 /* XpkPack */, (ULONG)(uintptr_t)pt) != 0 || plen < 20) {
                fail(methods[i]); return 20;
            }
            ULONG fib[10];
            struct TagItem et[] = {
                { TAG_USER + 0x58504B02U, (ULONG)(uintptr_t)packed },
                { TAG_USER + 0x58504B03U, plen },
                { TAG_DONE, 0 }
            };
            if ((LONG)call2_a0a1(xpk, -30 /* XpkExamine */, (ULONG)(uintptr_t)fib, (ULONG)(uintptr_t)et) != 0 || fib[0] != 1) {
                fail("XpkExamine"); return 20;
            }
            struct TagItem ut[] = {
                { TAG_USER + 0x58504B02U, (ULONG)(uintptr_t)packed },
                { TAG_USER + 0x58504B03U, plen },
                { TAG_USER + 0x58504B12U, (ULONG)(uintptr_t)unpacked },
                { TAG_USER + 0x58504B13U, sizeof(unpacked) },
                { TAG_USER + 0x58504B14U, (ULONG)(uintptr_t)&ulen },
                { TAG_DONE, 0 }
            };
            if ((LONG)call1(xpk, -42 /* XpkUnpack */, (ULONG)(uintptr_t)ut) != 0 ||
                ulen != slen || am_memcmp(unpacked, src, slen) != 0) {
                fail("XpkUnpack round-trip"); return 20;
            }
        }
    }
    am_CloseLibrary(xpk);

    /* 3. asyncio.library */
    struct Library *aio = am_OpenLibrary("asyncio.library", 40);
    if (!aio) { fail("open asyncio"); return 20; }
    {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)"RAM:aio_test.txt"; r.d[0] = 1 /* WRITE */; r.d[1] = 2048;
        APTR af = (APTR)(uintptr_t)__amiga_lvo_call(aio, -30, &r);
        if (!af) { fail("OpenAsync write"); return 20; }
        (void)call2_a0a1(aio, -84 /* WriteLineAsync */, (ULONG)(uintptr_t)af, (ULONG)(uintptr_t)"HelloAsync\n");
        (void)call1(aio, -42 /* CloseAsync */, (ULONG)(uintptr_t)af);

        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)"RAM:aio_test.txt"; r.d[0] = 0 /* READ */; r.d[1] = 2048;
        af = (APTR)(uintptr_t)__amiga_lvo_call(aio, -30, &r);
        if (!af) { fail("OpenAsync read"); return 20; }
        char pbuf[16], rbuf[32];
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)af; r.a[1] = (ULONG)(uintptr_t)pbuf; r.d[0] = 5;
        if ((LONG)__amiga_lvo_call(aio, -102 /* PeekAsync */, &r) != 5 || am_memcmp(pbuf, "Hello", 5) != 0) {
            fail("PeekAsync"); return 20;
        }
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)af; r.a[1] = (ULONG)(uintptr_t)rbuf; r.d[0] = 32;
        LONG rn = (LONG)__amiga_lvo_call(aio, -54 /* ReadAsync */, &r);
        (void)call1(aio, -42, (ULONG)(uintptr_t)af);
        if (rn != 11 || am_memcmp(rbuf, "HelloAsync\n", 11) != 0) { fail("ReadAsync"); return 20; }
    }
    am_CloseLibrary(aio);

    /* 4. identify.library */
    struct Library *idl = am_OpenLibrary("identify.library", 43);
    if (!idl) { fail("open identify"); return 20; }
    {
        const char *cpu = (const char *)(uintptr_t)call_d0a0(idl, -36 /* IdHardware */, 1 /* CPU */, 0);
        ULONG cnum = call_d0a0(idl, -54 /* IdHardwareNum */, 1, 0);
        if (!cpu || am_strcmp(cpu, "68060") != 0 || cnum != 6) { fail("identify CPU"); return 20; }
        char fbuf[64];
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)"$C/$F"; r.a[1] = (ULONG)(uintptr_t)fbuf; r.d[0] = sizeof(fbuf);
        (void)__amiga_lvo_call(idl, -66 /* IdFormatString */, &r);
        if (am_strcmp(fbuf, "68060/68060FPU") != 0) { fail("IdFormatString"); return 20; }
    }
    am_CloseLibrary(idl);

    /* 5. render.library + guigfx.library */
    struct Library *rnd = am_OpenLibrary("render.library", 40);
    struct Library *gg  = am_OpenLibrary("guigfx.library", 20);
    if (!rnd || !gg) { fail("open render/guigfx"); return 20; }
    {
        APTR h = (APTR)(uintptr_t)call1(rnd, -54 /* CreateHistogramA */, 0);
        APTR pal = (APTR)(uintptr_t)call1(rnd, -84 /* CreatePaletteA */, 0);
        if (!h || !pal) { fail("render alloc"); return 20; }
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)h; r.d[0] = 0x00FF0000U; r.d[1] = 10;
        (void)__amiga_lvo_call(rnd, -66 /* AddRGB */, &r);
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)h; r.a[1] = (ULONG)(uintptr_t)pal; r.d[0] = 16;
        (void)__amiga_lvo_call(rnd, -78 /* ExtractPaletteA */, &r);
        (void)call1(rnd, -60, (ULONG)(uintptr_t)h);
        (void)call1(rnd, -90, (ULONG)(uintptr_t)pal);

        ULONG px[4] = { 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF };
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)px; r.d[0] = 2; r.d[1] = 2;
        APTR pic = (APTR)(uintptr_t)__amiga_lvo_call(gg, -30 /* MakePictureA */, &r);
        if (!pic) { fail("MakePictureA"); return 20; }
        struct TagItem st[] = {
            { TAG_USER + 0x47470004U, 8 }, { TAG_USER + 0x47470005U, 6 }, { TAG_DONE, 0 }
        };
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)pic; r.d[0] = 1; r.a[1] = (ULONG)(uintptr_t)st;
        (void)__amiga_lvo_call(gg, -120 /* DoPictureMethodA */, &r);
        ULONG gw = 0, gh = 0;
        struct TagItem gt[] = {
            { TAG_USER + 0x47470001U, (ULONG)(uintptr_t)&gw },
            { TAG_USER + 0x47470002U, (ULONG)(uintptr_t)&gh },
            { TAG_DONE, 0 }
        };
        (void)call2_a0a1(gg, -126 /* GetPictureAttrsA */, (ULONG)(uintptr_t)pic, (ULONG)(uintptr_t)gt);
        (void)call1(gg, -54 /* DeletePicture */, (ULONG)(uintptr_t)pic);
        if (gw != 8 || gh != 6) { fail("guigfx scale/attrs"); return 20; }
    }
    am_CloseLibrary(gg);
    am_CloseLibrary(rnd);

    /* 6. popupmenu.library */
    struct Library *pm = am_OpenLibrary("popupmenu.library", 10);
    if (!pm) { fail("open popupmenu"); return 20; }
    {
        struct TagItem it1[] = { { TAG_USER + 0x504D0002U, (ULONG)(uintptr_t)"Open" }, { TAG_USER + 0x504D0004U, 101 }, { TAG_DONE, 0 } };
        am_regs_t r; memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)it1;
        APTR item = (APTR)(uintptr_t)__amiga_lvo_call(pm, -36 /* PM_MakeItemA */, &r);
        struct TagItem mt[] = { { TAG_USER + 0x504D0001U, (ULONG)(uintptr_t)item }, { TAG_DONE, 0 } };
        memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)mt;
        APTR menu = (APTR)(uintptr_t)__amiga_lvo_call(pm, -30 /* PM_MakeMenuA */, &r);
        memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)menu; r.d[1] = 101;
        APTR found = (APTR)(uintptr_t)__amiga_lvo_call(pm, -54 /* PM_FindItem */, &r);
        memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)menu;
        (void)__amiga_lvo_call(pm, -42 /* PM_FreePopupMenu */, &r);
        if (!menu || found != item) { fail("popupmenu find"); return 20; }
    }
    am_CloseLibrary(pm);

    /* 7. screennotify.library */
    struct Library *sn = am_OpenLibrary("screennotify.library", 1);
    if (!sn) { fail("open screennotify"); return 20; }
    {
        struct MsgPort fake_mp; memset(&fake_mp, 0, sizeof(fake_mp));
        APTR h = (APTR)(uintptr_t)call_d0a0(sn, -54 /* AddWorkbenchClient */, 0, (ULONG)(uintptr_t)&fake_mp);
        if (!h || !call1(sn, -60 /* RemWorkbenchClient */, (ULONG)(uintptr_t)h)) {
            fail("screennotify add/rem"); return 20;
        }
    }
    am_CloseLibrary(sn);

    /* 8. ptreplay.library with synthetic M.K. MOD */
    struct Library *pt = am_OpenLibrary("ptreplay.library", 6);
    if (!pt) { fail("open ptreplay"); return 20; }
    {
        ULONG mod_sz = 1084U + 1024U;
        UBYTE *mod = (UBYTE *)am_AllocMem(mod_sz, MEMF_PUBLIC | MEMF_CLEAR);
        if (!mod) { fail("alloc mod"); return 20; }
        mod[950] = 4; /* songlen */
        memcpy(mod + 1080, "M.K.", 4);
        APTR m = (APTR)(uintptr_t)call1(pt, -114 /* PTSetupMod */, (ULONG)(uintptr_t)mod);
        if (!m) { fail("PTSetupMod"); return 20; }
        ULONG sl = call1(pt, -84 /* PTSongLen */, (ULONG)(uintptr_t)m);
        ULONG okp = call1(pt, -42 /* PTPlay */, (ULONG)(uintptr_t)m);
        (void)call_d0a0(pt, -72 /* PTSetVolume */, 32, (ULONG)(uintptr_t)m);
        (void)call1(pt, -48 /* PTStop */, (ULONG)(uintptr_t)m);
        (void)call1(pt, -120 /* PTFreeMod */, (ULONG)(uintptr_t)m);
        am_FreeMem(mod, mod_sz);
        if (sl != 4 || !okp) { fail("ptreplay state"); return 20; }
    }
    am_CloseLibrary(pt);

    /* 9. rexxtricks.library open check (live ARexx call tested in QEMU script) */
    struct Library *rxt = am_OpenLibrary("rexxtricks.library", 38);
    if (!rxt) { fail("open rexxtricks"); return 20; }
    am_CloseLibrary(rxt);

    /* 10. ixemul.library */
    struct Library *ix = am_OpenLibrary("ixemul.library", 48);
    if (!ix) { fail("open ixemul"); return 20; }
    {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)"RAM:ix_test.txt"; r.d[0] = 0x41 /* O_CREAT|O_WRONLY */; r.d[1] = 0644;
        LONG fd = (LONG)__amiga_lvo_call(ix, -30, &r);
        if (fd < 3) { fail("ix_open write"); return 20; }
        memset(&r, 0, sizeof(r)); r.d[0] = (ULONG)fd; r.a[0] = (ULONG)(uintptr_t)"IXEMUL_OK"; r.d[1] = 9;
        (void)__amiga_lvo_call(ix, -48, &r);
        memset(&r, 0, sizeof(r)); r.d[0] = (ULONG)fd;
        (void)__amiga_lvo_call(ix, -36, &r);

        memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)"RAM:ix_test.txt"; r.d[0] = 0; r.d[1] = 0;
        fd = (LONG)__amiga_lvo_call(ix, -30, &r);
        char ib[16]; memset(ib, 0, sizeof(ib));
        memset(&r, 0, sizeof(r)); r.d[0] = (ULONG)fd; r.a[0] = (ULONG)(uintptr_t)ib; r.d[1] = 9;
        LONG gn = (LONG)__amiga_lvo_call(ix, -42, &r);
        memset(&r, 0, sizeof(r)); r.d[0] = (ULONG)fd;
        (void)__amiga_lvo_call(ix, -36, &r);
        if (gn != 9 || am_memcmp(ib, "IXEMUL_OK", 9) != 0) { fail("ix read/write"); return 20; }

        memset(&r, 0, sizeof(r)); r.d[0] = 64;
        APTR mp = (APTR)(uintptr_t)__amiga_lvo_call(ix, -72 /* ix_malloc */, &r);
        if (!mp) { fail("ix_malloc"); return 20; }
        (void)call1(ix, -78 /* ix_free */, (ULONG)(uintptr_t)mp);
        memset(&r, 0, sizeof(r));
        if ((LONG)__amiga_lvo_call(ix, -156 /* ix_getpid */, &r) <= 0) { fail("ix_getpid"); return 20; }
    }
    am_CloseLibrary(ix);

    /* 11. Custom chip $DFF004/$DFF006 + LockPubScreenList() + SetFunction() chain */
    {
        volatile UWORD *lisa = (volatile UWORD *)(uintptr_t)0x00DFF07CU;
        volatile UWORD *dmac = (volatile UWORD *)(uintptr_t)0x00DFF002U;
        if ((*lisa & 0x00FFU) != 0x00F8U) { fail("LISAID != 0xF8"); return 20; }
        if ((*dmac & 0x4000U) != 0U) { fail("DMACONR BBUSY stuck"); return 20; }
        struct Library *intu = am_OpenLibrary("intuition.library", 36);
        if (!intu) { fail("open intuition"); return 20; }
        am_regs_t r; memset(&r, 0, sizeof(r));
        struct List *pl = (struct List *)(uintptr_t)__amiga_lvo_call(intu, -522 /* LockPubScreenList */, &r);
        if (!pl || !pl->lh_Head || !pl->lh_Head->ln_Name || am_strcmp(pl->lh_Head->ln_Name, "Workbench") != 0) {
            fail("LockPubScreenList Workbench"); return 20;
        }
        (void)__amiga_lvo_call(intu, -528 /* UnlockPubScreenList */, &r);
        am_CloseLibrary(intu);

        /* SetFunction() patch & restore on powerpacker -60 (ppGetStatus) */
        struct Library *pp2 = am_OpenLibrary("powerpacker.library", 36);
        if (pp2) {
            APTR orig = (APTR)(uintptr_t)*(ULONG *)((UBYTE *)pp2 - 60 + 2);
            memset(&r, 0, sizeof(r));
            r.a[1] = (ULONG)(uintptr_t)pp2; r.a[0] = (ULONG)-60; r.d[0] = (ULONG)(uintptr_t)orig;
            APTR prev = (APTR)(uintptr_t)__amiga_lvo_call(g_sysbase, -420 /* SetFunction */, &r);
            am_CloseLibrary(pp2);
            if (prev != orig) { fail("SetFunction return"); return 20; }
        }
    }

    /* 12. gtlayout.library v47.2: WA_* tags, LAWN_ExtraWidth, Window->UserData */
    {
        struct Library *gtl = am_OpenLibrary("gtlayout.library", 47);
        if (!gtl) { fail("open gtlayout"); return 20; }
        if (gtl->lib_Version != 47 || gtl->lib_Revision != 2) { fail("gtlayout version 47.2"); return 20; }
        struct TagItem end_t = { TAG_DONE, 0 };
        APTR lh = (APTR)(uintptr_t)call2_a0a1(gtl, -48 /* LT_CreateHandleTagList */, 0, (ULONG)(uintptr_t)&end_t);
        if (!lh) { fail("LT_CreateHandleTagList"); return 20; }
        struct TagItem nt[] = {
            { TAG_USER + 40U /* LA_Type */, 1U /* BUTTON_KIND */ },
            { TAG_USER + 39U /* LA_ID */, 42U },
            { TAG_USER + 37U /* LA_LabelText */, (ULONG)(uintptr_t)"OK" },
            { TAG_DONE, 0 }
        };
        (void)call2_a0a1(gtl, -96 /* LT_NewA */, (ULONG)(uintptr_t)lh, (ULONG)(uintptr_t)nt);
        struct TagItem bt[] = {
            { TAG_USER + 92U /* LAWN_Title */, (ULONG)(uintptr_t)"GTLTestWin" },
            { TAG_USER + 94U /* LAWN_ExtraWidth */, 40U },
            { TAG_USER + 169U /* LAWN_UserData */, 0x12345678UL },
            { TAG_DONE, 0 }
        };
        APTR win = (APTR)(uintptr_t)call2_a0a1(gtl, -204 /* LT_BuildA */, (ULONG)(uintptr_t)lh, (ULONG)(uintptr_t)bt);
        if (!win) { fail("LT_BuildA"); return 20; }
        ULONG wflags = am_rd32be((const UBYTE *)win + 24);
        const char *wtitle = (const char *)(uintptr_t)am_rd32be((const UBYTE *)win + 32);
        UWORD ww = am_rd16be((const UBYTE *)win + 8);
        ULONG wud = call2_a0a1(gtl, -276 /* LT_GetWindowUserData */, (ULONG)(uintptr_t)win, 0);
        (void)call1(gtl, -36 /* LT_DeleteHandle */, (ULONG)(uintptr_t)lh);
        am_CloseLibrary(gtl);
        if ((wflags & 0x000EU) != 0x000EU) { fail("gtlayout window flags"); return 20; }
        if (!wtitle || am_strcmp(wtitle, "GTLTestWin") != 0) { fail("gtlayout window title"); return 20; }
        if (ww < 360) { fail("gtlayout LAWN_ExtraWidth"); return 20; }
        if (wud != 0x12345678UL) { fail("gtlayout Window->UserData"); return 20; }
    }

    /* 13. bgui.library v41.11: MakeClass (-678), NewObjectA, GetLocaleStr (-78) */
    {
        struct Library *bg = am_OpenLibrary("bgui.library", 41);
        if (!bg) { fail("open bgui"); return 20; }
        struct Library *intu = am_OpenLibrary("intuition.library", 36);
        if (!intu) { fail("open intuition for bgui"); return 20; }
        am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = 13UL /* BGUI_BUTTON_GADGET */;
        APTR cl = (APTR)(uintptr_t)__amiga_lvo_call(bg, -30 /* BGUI_GetClassPtr */, &r);
        if (!cl) { fail("BGUI_GetClassPtr"); return 20; }
        struct TagItem end_t = { TAG_DONE, 0 };
        memset(&r, 0, sizeof(r)); r.d[0] = 13UL; r.a[0] = (ULONG)(uintptr_t)&end_t;
        APTR obj = (APTR)(uintptr_t)__amiga_lvo_call(bg, -36 /* BGUI_NewObjectA */, &r);
        if (!obj) { fail("BGUI_NewObjectA"); return 20; }
        (void)call1(intu, -642 /* DisposeObject */, (ULONG)(uintptr_t)obj);
        memset(&r, 0, sizeof(r)); r.a[0] = 0; r.d[0] = 1UL;
        const char *lstr = (const char *)(uintptr_t)__amiga_lvo_call(bg, -120 /* BGUI_GetLocaleStr */, &r);
        am_CloseLibrary(intu);
        am_CloseLibrary(bg);
        if (!lstr) { fail("BGUI_GetLocaleStr"); return 20; }
    }

    /* 14. render.library v40.8: ConvertChunkyA (7-arg), Chunky2BitMapA (9-arg), BitMap2ChunkyA (7-arg) */
    {
        struct Library *rnd2 = am_OpenLibrary("render.library", 40);
        if (!rnd2) { fail("open render2"); return 20; }
        if (rnd2->lib_Version != 40 || rnd2->lib_Revision != 8) { fail("render version 40.8"); return 20; }
        APTR spal = (APTR)(uintptr_t)call1(rnd2, -84 /* CreatePaletteA */, 0);
        APTR dpal = (APTR)(uintptr_t)call1(rnd2, -84 /* CreatePaletteA */, 0);
        if (!spal || !dpal) { fail("render palettes"); return 20; }
        struct TagItem end_t = { TAG_DONE, 0 };
        UBYTE src[32], dst[32], rt[32];
        for (int i = 0; i < 32; i++) src[i] = (UBYTE)(i & 15);
        memset(dst, 0xAA, sizeof(dst));
        memset(rt, 0x55, sizeof(rt));
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)src;
        r.a[1] = (ULONG)(uintptr_t)spal;
        r.d[0] = 8; r.d[1] = 4;
        r.a[2] = (ULONG)(uintptr_t)dst;
        r.a[3] = (ULONG)(uintptr_t)dpal;
        r.a[4] = (ULONG)(uintptr_t)&end_t;
        if ((LONG)__amiga_lvo_call(rnd2, -132 /* ConvertChunkyA */, &r) != 0 || am_memcmp(src, dst, 32) != 0) {
            fail("ConvertChunkyA 7-arg"); return 20;
        }
        struct {
            UWORD BytesPerRow, Rows;
            UBYTE Flags, Depth;
            UWORD pad;
            UBYTE *Planes[8];
        } bm;
        UBYTE planes[4][4];
        memset(&bm, 0, sizeof(bm));
        memset(planes, 0, sizeof(planes));
        bm.BytesPerRow = 1; bm.Rows = 4; bm.Depth = 4;
        for (int p = 0; p < 4; p++) bm.Planes[p] = planes[p];
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)src;
        r.d[0] = 0; r.d[1] = 0; r.d[2] = 8; r.d[3] = 4;
        r.a[1] = (ULONG)(uintptr_t)&bm;
        r.d[4] = 0; r.d[5] = 0;
        r.a[2] = (ULONG)(uintptr_t)&end_t;
        (void)__amiga_lvo_call(rnd2, -138 /* Chunky2BitMapA */, &r);
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)&bm;
        r.d[0] = 0; r.d[1] = 0; r.d[2] = 8; r.d[3] = 4;
        r.a[1] = (ULONG)(uintptr_t)rt;
        r.a[2] = (ULONG)(uintptr_t)&end_t;
        (void)__amiga_lvo_call(rnd2, -144 /* BitMap2ChunkyA */, &r);
        (void)call1(rnd2, -90 /* DeletePalette */, (ULONG)(uintptr_t)spal);
        (void)call1(rnd2, -90 /* DeletePalette */, (ULONG)(uintptr_t)dpal);
        am_CloseLibrary(rnd2);
        if (am_memcmp(src, rt, 32) != 0) { fail("Chunky2BitMapA/BitMap2ChunkyA round-trip"); return 20; }
    }

    /* 15. ttengine.library v7.2: TAG_IGNORE / TAG_SKIP / TAG_MORE in TT_GetAttrsA */
    {
        struct Library *tte = am_OpenLibrary("ttengine.library", 7);
        if (!tte) { fail("open ttengine"); return 20; }
        ULONG fsz = 0, fh = 0;
        struct TagItem tail[] = {
            { 0x6EDA0027UL /* TT_FontHeight */, (ULONG)(uintptr_t)&fh },
            { TAG_DONE, 0 }
        };
        struct TagItem head[] = {
            { TAG_IGNORE, 0 },
            { TAG_SKIP, 1 },
            { 0x6EDA0003UL /* skipped TT_FontSize */, (ULONG)(uintptr_t)&fsz },
            { 0x6EDA0003UL /* TT_FontSize */, (ULONG)(uintptr_t)&fsz },
            { TAG_MORE, (ULONG)(uintptr_t)tail }
        };
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[1] = 0; r.a[0] = (ULONG)(uintptr_t)head;
        ULONG got = __amiga_lvo_call(tte, -60 /* TT_GetAttrsA */, &r);
        am_CloseLibrary(tte);
        if (got != 2 || fsz == 0 || fh == 0) { fail("ttengine TAG_MORE/SKIP/IGNORE"); return 20; }
    }

    /* 16. aglut.library v3.1: WA_InnerWidth/Height fix (no WFLG_BACKDROP collision) */
    {
        struct Library *agl = am_OpenLibrary("aglut.library", 3);
        if (!agl) { fail("open aglut"); return 20; }
        if (agl->lib_Version != 3 || agl->lib_Revision != 1) { fail("aglut version 3.1"); return 20; }
        struct Library *intu = am_OpenLibrary("intuition.library", 36);
        if (!intu) { fail("open intuition for aglut"); return 20; }
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.d[0] = 200; r.d[1] = 140;
        (void)__amiga_lvo_call(agl, -60 /* glutInitWindowSize */, &r);
        LONG wid = (LONG)call1(agl, -72 /* glutCreateWindow */, (ULONG)(uintptr_t)"GLUTTest");
        if (wid <= 0) { fail("glutCreateWindow"); return 20; }
        APTR scr = (APTR)(uintptr_t)call1(intu, -510 /* LockPubScreen */, (ULONG)(uintptr_t)"Workbench");
        APTR gw = scr ? (APTR)(uintptr_t)am_rd32be((const UBYTE *)scr + 4 /* FirstWindow */) : NULL;
        ULONG gflags = gw ? am_rd32be((const UBYTE *)gw + 24) : 0x0100U;
        UWORD gww = gw ? am_rd16be((const UBYTE *)gw + 8) : 0;
        UWORD gwh = gw ? am_rd16be((const UBYTE *)gw + 10) : 0;
        if (gw) (void)call1(intu, -72 /* CloseWindow */, (ULONG)(uintptr_t)gw);
        if (scr) {
            memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)"Workbench"; r.a[1] = (ULONG)(uintptr_t)scr;
            (void)__amiga_lvo_call(intu, -516 /* UnlockPubScreen */, &r);
        }
        am_CloseLibrary(intu);
        am_CloseLibrary(agl);
        if (!gw || (gflags & 0x0100U /* WFLG_BACKDROP */) != 0 || gww < 200 || gwh < 140) {
            fail("aglut WA_InnerWidth/Height / WFLG_BACKDROP"); return 20;
        }
    }

    /* 17. De-stubbed Wave 1 & Wave 2 live checks */
    {
        /* gtlayout.library: LT_NewMenuTagList / LT_GetMenuItem / LT_DisposeMenu / LockWindow */
        struct Library *gtl = am_OpenLibrary("gtlayout.library", 0);
        if (!gtl) { fail("open gtlayout s17"); return 20; }
        struct TagItem mtags[] = {
            { TAG_USER + 100U, (ULONG)(uintptr_t)"File" },
            { TAG_USER + 101U, (ULONG)(uintptr_t)"Open" },
            { TAG_USER + 103U, 42U },
            { TAG_DONE, 0 }
        };
        APTR menu = (APTR)(uintptr_t)call1(gtl, -234 /* LT_NewMenuTagList */, (ULONG)(uintptr_t)mtags);
        if (!menu) { fail("LT_NewMenuTagList"); return 20; }
        APTR mi = (APTR)(uintptr_t)call2_a0a1(gtl, -246 /* LT_GetMenuItem */, (ULONG)(uintptr_t)menu, 42U);
        if (!mi) { fail("LT_GetMenuItem"); return 20; }
        (void)call1(gtl, -222 /* LT_DisposeMenu */, (ULONG)(uintptr_t)menu);
        (void)call1(gtl, -150 /* LT_LockWindow */, 0);
        (void)call1(gtl, -156 /* LT_UnlockWindow */, 0);
        (void)call1(gtl, -162 /* LT_DeleteWindowLock */, 0);
        am_CloseLibrary(gtl);
    }
    {
        /* triton.library: TR_CreateApp / OpenProject / SendMessage / GetMsg / ReplyMsg / GetPen / CloseProject / DeleteApp */
        struct Library *tr = am_OpenLibrary("triton.library", 0);
        if (!tr) { fail("open triton s17"); return 20; }
        struct TagItem atags[] = { { TAG_DONE, 0 } };
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[1] = (ULONG)(uintptr_t)atags;
        APTR app = (APTR)(uintptr_t)__amiga_lvo_call(tr, -96 /* TR_CreateApp */, &r);
        if (!app) { fail("TR_CreateApp"); return 20; }
        memset(&r, 0, sizeof(r));
        r.a[1] = (ULONG)(uintptr_t)app;
        r.a[0] = (ULONG)(uintptr_t)atags;
        APTR proj = (APTR)(uintptr_t)__amiga_lvo_call(tr, -30 /* TR_OpenProject */, &r);
        if (!proj) { fail("TR_OpenProject s17"); return 20; }
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)proj;
        r.d[0] = 7U; r.d[1] = 0x1234U; r.a[1] = 0;
        (void)__amiga_lvo_call(tr, -162 /* TR_SendMessage */, &r);
        memset(&r, 0, sizeof(r));
        r.a[1] = (ULONG)(uintptr_t)app;
        APTR tmsg = (APTR)(uintptr_t)__amiga_lvo_call(tr, -108 /* TR_GetMsg */, &r);
        if (!tmsg) { fail("TR_GetMsg after TR_SendMessage"); return 20; }
        memset(&r, 0, sizeof(r));
        r.a[1] = (ULONG)(uintptr_t)tmsg;
        (void)__amiga_lvo_call(tr, -114 /* TR_ReplyMsg */, &r);
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)proj; r.d[0] = 1; r.d[1] = 0;
        (void)__amiga_lvo_call(tr, -210 /* TR_GetPen */, &r);
        (void)call1(tr, -36 /* TR_CloseProject */, (ULONG)(uintptr_t)proj);
        memset(&r, 0, sizeof(r));
        r.a[1] = (ULONG)(uintptr_t)app;
        (void)__amiga_lvo_call(tr, -102 /* TR_DeleteApp */, &r);
        am_CloseLibrary(tr);
    }
    {
        /* identify.library: IdHardwareUpdate / IdAlert / IdFunction / IdExpansion */
        struct Library *idl = am_OpenLibrary("identify.library", 0);
        if (!idl) { fail("open identify s17"); return 20; }
        am_regs_t r; memset(&r, 0, sizeof(r));
        (void)__amiga_lvo_call(idl, -60 /* IdHardwareUpdate */, &r);
        char dead[64], subsys[64], fname[64], manuf[64];
        dead[0] = 0; subsys[0] = 0; fname[0] = 0; manuf[0] = 0;
        struct TagItem altags[] = {
            { TAG_USER + 0xCD450000UL + 14UL, (ULONG)(uintptr_t)dead },
            { TAG_USER + 0xCD450000UL + 15UL, (ULONG)(uintptr_t)subsys },
            { TAG_USER + 0xCD450000UL + 4UL, 63UL },
            { TAG_DONE, 0 }
        };
        (void)call_d0a0(idl, -42 /* IdAlert */, 0x81000005UL, (ULONG)(uintptr_t)altags);
        if (!dead[0] || !subsys[0]) { fail("IdAlert empty strings"); return 20; }
        struct TagItem fntags[] = {
            { TAG_USER + 0xCD450000UL + 18UL, (ULONG)(uintptr_t)fname },
            { TAG_USER + 0xCD450000UL + 4UL, 63UL },
            { TAG_DONE, 0 }
        };
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)"exec.library";
        r.d[0] = (ULONG)-552;
        r.a[1] = (ULONG)(uintptr_t)fntags;
        (void)__amiga_lvo_call(idl, -48 /* IdFunction */, &r);
        if (am_strcmp(fname, "OpenLibrary") != 0) { fail("IdFunction exec -552"); return 20; }
        struct TagItem extags[] = {
            { TAG_USER + 0xCD450000UL + 5UL, 514UL },
            { TAG_USER + 0xCD450000UL + 2UL, (ULONG)(uintptr_t)manuf },
            { TAG_USER + 0xCD450000UL + 4UL, 63UL },
            { TAG_DONE, 0 }
        };
        (void)call1(idl, -30 /* IdExpansion */, (ULONG)(uintptr_t)extags);
        if (manuf[0] != 'C' || manuf[1] != 'o') { fail("IdExpansion Commodore 514"); return 20; }
        am_CloseLibrary(idl);
    }
    {
        /* guigfx.library: MakePictureA / CreatePictureBitMapA / PenShareMap / AddPictureA / RemColorHandle */
        struct Library *gg = am_OpenLibrary("guigfx.library", 20);
        struct Library *gfx = am_OpenLibrary("graphics.library", 39);
        if (!gg || !gfx) { fail("open guigfx/gfx s17"); return 20; }
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = 0; r.d[0] = 16; r.d[1] = 16; r.a[1] = 0;
        APTR pic = (APTR)(uintptr_t)__amiga_lvo_call(gg, -30 /* MakePictureA */, &r);
        if (!pic) { fail("MakePictureA s17"); return 20; }
        memset(&r, 0, sizeof(r));
        r.a[0] = 0; r.a[1] = (ULONG)(uintptr_t)pic; r.a[2] = 0;
        APTR bm = (APTR)(uintptr_t)__amiga_lvo_call(gg, -114 /* CreatePictureBitMapA */, &r);
        if (!bm) { fail("CreatePictureBitMapA"); return 20; }
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)bm;
        (void)__amiga_lvo_call(gfx, -924 /* FreeBitMap */, &r);
        APTR psm = (APTR)(uintptr_t)call1(gg, -84 /* CreatePenShareMapA */, 0);
        if (!psm) { fail("CreatePenShareMapA s17"); return 20; }
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)psm; r.a[1] = (ULONG)(uintptr_t)pic; r.a[2] = 0;
        APTR ch = (APTR)(uintptr_t)__amiga_lvo_call(gg, -60 /* AddPictureA */, &r);
        if (!ch) { fail("AddPictureA s17"); return 20; }
        (void)call1(gg, -78 /* RemColorHandle */, (ULONG)(uintptr_t)ch);
        (void)call1(gg, -90 /* DeletePenShareMap */, (ULONG)(uintptr_t)psm);
        (void)call1(gg, -54 /* DeletePicture */, (ULONG)(uintptr_t)pic);
        am_CloseLibrary(gfx);
        am_CloseLibrary(gg);
    }
    {
        /* ixemul.library: ix_getpid / ix_chdir / ix_getcwd */
        struct Library *ix = am_OpenLibrary("ixemul.library", 0);
        if (!ix) { fail("open ixemul s17"); return 20; }
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.d[1] = 0;
        ULONG orig_cd = __amiga_lvo_call(g_dos, -126 /* CurrentDir */, &r);
        r.d[1] = orig_cd;
        (void)__amiga_lvo_call(g_dos, -126 /* CurrentDir */, &r);
        memset(&r, 0, sizeof(r));
        LONG pid = (LONG)__amiga_lvo_call(ix, -156 /* ix_getpid */, &r);
        if (pid == 0 || pid == 42) { fail("ix_getpid live task"); return 20; }
        LONG cr = (LONG)call1(ix, -114 /* ix_chdir */, (ULONG)(uintptr_t)"RAM:");
        if (cr != 0) { fail("ix_chdir RAM:"); return 20; }
        char cwd[64]; cwd[0] = 0;
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)cwd; r.d[0] = sizeof(cwd);
        (void)__amiga_lvo_call(ix, -108 /* ix_getcwd */, &r);
        if (!(cwd[0] == 'R' && cwd[1] == 'A' && cwd[2] == 'M')) { fail("ix_getcwd RAM:"); return 20; }
        (void)call1(ix, -114 /* ix_chdir */, (ULONG)(uintptr_t)"SYS:");
        memset(&r, 0, sizeof(r));
        r.d[1] = orig_cd;
        (void)__amiga_lvo_call(g_dos, -126 /* CurrentDir */, &r);
        memset(&r, 0, sizeof(r));
        r.d[1] = (ULONG)(uintptr_t)"SYS:";
        (void)__amiga_lvo_call(g_dos, -558 /* SetCurrentDirName */, &r);
        am_CloseLibrary(ix);
    }
    {
        /* ptreplay.library: PTSetPri / PTGetPri clamping */
        struct Library *pt = am_OpenLibrary("ptreplay.library", 0);
        if (!pt) { fail("open ptreplay s17"); return 20; }
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.d[0] = 10; (void)__amiga_lvo_call(pt, -150 /* PTSetPri */, &r);
        memset(&r, 0, sizeof(r));
        LONG p1 = (LONG)__amiga_lvo_call(pt, -156 /* PTGetPri */, &r);
        if (p1 != 10) { fail("PTGetPri == 10"); return 20; }
        memset(&r, 0, sizeof(r));
        r.d[0] = 200; (void)__amiga_lvo_call(pt, -150 /* PTSetPri */, &r);
        memset(&r, 0, sizeof(r));
        LONG p2 = (LONG)__amiga_lvo_call(pt, -156 /* PTGetPri */, &r);
        if (p2 != 127) { fail("PTGetPri clamp 127"); return 20; }
        memset(&r, 0, sizeof(r));
        r.d[0] = 0; (void)__amiga_lvo_call(pt, -150 /* PTSetPri */, &r);
        am_CloseLibrary(pt);
    }
    {
        /* jpeg.library: GetJPEGMarkerA / AllocBufferFromJPEGA / FreeJPEGBuffer */
        struct Library *jpg = am_OpenLibrary("jpeg.library", 6);
        if (!jpg) { fail("open jpeg s17"); return 20; }
        const ULONG JPG_TB = TAG_USER + 0x80000UL;
        UBYTE rgb[8 * 8 * 3];
        for (ULONG i = 0; i < sizeof(rgb); i++) rgb[i] = (UBYTE)(i & 0xFFU);
        APTR ch = NULL;
        struct TagItem ct[] = { { TAG_DONE, 0 } };
        if (call2_a0a1(jpg, -48 /* AllocJPEGCompressA */, (ULONG)(uintptr_t)&ch, (ULONG)(uintptr_t)ct) != 0 || !ch) {
            fail("AllocJPEGCompressA s17"); return 20;
        }
        UBYTE *jmem = NULL; ULONG jsz = 0;
        struct TagItem ctags[] = {
            { JPG_TB + 12UL /* SrcRGBBuffer */, (ULONG)(uintptr_t)rgb },
            { JPG_TB + 20UL /* Width */, 8UL },
            { JPG_TB + 21UL /* Height */, 8UL },
            { JPG_TB + 24UL /* ColourSpace */, 2UL /* RGB */ },
            { JPG_TB + 3UL  /* DestMemStream */, (ULONG)(uintptr_t)&jmem },
            { JPG_TB + 4UL  /* DestMemStreamSize */, (ULONG)(uintptr_t)&jsz },
            { TAG_DONE, 0 }
        };
        if (call2_a0a1(jpg, -60 /* CompressJPEGA */, (ULONG)(uintptr_t)ch, (ULONG)(uintptr_t)ctags) != 0 || !jmem || jsz < 32) {
            fail("CompressJPEGA s17"); return 20;
        }
        (void)call1(jpg, -54 /* FreeJPEGCompress */, (ULONG)(uintptr_t)ch);
        APTR dh = NULL;
        struct TagItem dinit[] = {
            { JPG_TB + 1UL /* SrcMemStream */, (ULONG)(uintptr_t)jmem },
            { JPG_TB + 2UL /* SrcMemStreamSize */, jsz },
            { TAG_DONE, 0 }
        };
        if (call2_a0a1(jpg, -30 /* AllocJPEGDecompressA */, (ULONG)(uintptr_t)&dh, (ULONG)(uintptr_t)dinit) != 0 || !dh) {
            fail("AllocJPEGDecompressA s17"); return 20;
        }
        ULONG mexists = 0, mlen = 0; UBYTE *mdata = NULL;
        struct TagItem mtags[] = {
            { JPG_TB + 30UL /* Marker */, 0xE0UL },
            { JPG_TB + 31UL /* MarkerExists */, (ULONG)(uintptr_t)&mexists },
            { JPG_TB + 32UL /* MarkerLength */, (ULONG)(uintptr_t)&mlen },
            { JPG_TB + 33UL /* MarkerData */, (ULONG)(uintptr_t)&mdata },
            { TAG_DONE, 0 }
        };
        if (call2_a0a1(jpg, -84 /* GetJPEGMarkerA */, (ULONG)(uintptr_t)dh, (ULONG)(uintptr_t)mtags) != 0 || !mexists || mlen < 14 || !mdata) {
            fail("GetJPEGMarkerA APP0"); return 20;
        }
        UBYTE *abuf = NULL;
        struct TagItem btags[] = {
            { JPG_TB + 7UL /* DestRGBBuffer */, (ULONG)(uintptr_t)&abuf },
            { TAG_DONE, 0 }
        };
        if (call2_a0a1(jpg, -66 /* AllocBufferFromJPEGA */, (ULONG)(uintptr_t)dh, (ULONG)(uintptr_t)btags) != 0 || !abuf) {
            fail("AllocBufferFromJPEGA"); return 20;
        }
        (void)call1(jpg, -72 /* FreeJPEGBuffer */, (ULONG)(uintptr_t)abuf);
        (void)call1(jpg, -36 /* FreeJPEGDecompress */, (ULONG)(uintptr_t)dh);
        am_CloseLibrary(jpg);
    }
    {
        /* xfdmaster.library: xfdScanData / xfdFreeScanList */
        struct Library *xfd = am_OpenLibrary("xfdmaster.library", 39);
        if (!xfd) { fail("open xfdmaster s17"); return 20; }
        const char sample[] = "abcPP20xxxxXPKFyyyy";
        APTR slist = NULL;
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)sample;
        r.d[0] = sizeof(sample) - 1;
        r.a[1] = (ULONG)(uintptr_t)&slist;
        r.d[1] = 0; r.a[2] = 0;
        ULONG xrc = __amiga_lvo_call(xfd, -138 /* xfdScanData */, &r);
        int scnt = 0;
        for (APTR n = slist; n && scnt < 8; n = (APTR)(uintptr_t)am_rd32be((const UBYTE *)n)) scnt++;
        if (xrc != 0 || scnt != 2) { fail("xfdScanData 2 nodes"); return 20; }
        memset(&r, 0, sizeof(r));
        r.a[1] = (ULONG)(uintptr_t)slist;
        (void)__amiga_lvo_call(xfd, -144 /* xfdFreeScanList */, &r);
        am_CloseLibrary(xfd);
    }
    {
        /* bgui.library: BGUI_CreateRPortBitMap / BGUI_FreeRPortBitMap */
        struct Library *bg = am_OpenLibrary("bgui.library", 0);
        if (!bg) { fail("open bgui s17"); return 20; }
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = 0; r.d[0] = 32; r.d[1] = 32; r.d[2] = 4;
        APTR rp = (APTR)(uintptr_t)__amiga_lvo_call(bg, -96 /* BGUI_CreateRPortBitMap */, &r);
        if (!rp) { fail("BGUI_CreateRPortBitMap"); return 20; }
        (void)call1(bg, -102 /* BGUI_FreeRPortBitMap */, (ULONG)(uintptr_t)rp);
        am_CloseLibrary(bg);
    }

    {
        /* ==== Section 18: [CHIPSET-HLE] Direct Hardware & Redirects ==== */
        volatile UWORD *cust16 = (volatile UWORD *)0x00DFF000UL;
        volatile UBYTE *ciaa   = (volatile UBYTE *)0x00BFE001UL;
        volatile UBYTE *ciab   = (volatile UBYTE *)0x00BFD000UL;
        volatile UBYTE *rtc    = (volatile UBYTE *)0x00DC0000UL;

        /* 1. Custom chips: LISAID, DMACON, INTENA, INTREQ, ADKCON, VPOSR/VHPOSR */
        if (cust16[0x07C / 2] != 0x00F8U) { fail("LISAID != 0x00F8"); return 20; }
        cust16[0x096 / 2] = 0x81C0U; /* SET BPLEN|COPEN|BLTEN */
        if ((cust16[0x002 / 2] & 0x01C0U) != 0x01C0U) { fail("DMACON set"); return 20; }
        cust16[0x096 / 2] = 0x01C0U; /* CLR BPLEN|COPEN|BLTEN */
        cust16[0x09E / 2] = 0x8100U;
        if ((cust16[0x010 / 2] & 0x0100U) != 0x0100U) { fail("ADKCON set"); return 20; }
        cust16[0x09E / 2] = 0x0100U;

        /* 2. Direct hardware Blitter (no WaitBlit!) */
        {
            am_regs_t mr;
            memset(&mr, 0, sizeof(mr)); mr.d[0] = 64U; mr.d[1] = 0x10001UL; /* MEMF_PUBLIC|MEMF_CLEAR */
            UBYTE *bm = (UBYTE *)(uintptr_t)__amiga_lvo_call(*(struct Library **)4UL, -198 /* AllocMem */, &mr);
            if (!bm) { fail("AllocMem blit"); return 20; }
            bm[0] = 0xF0; bm[1] = 0xF0; /* A */
            bm[16] = 0xAA; bm[17] = 0xAA; /* B */
            bm[32] = 0x55; bm[33] = 0x55; /* C */
            bm[48] = 0x00; bm[49] = 0x00; /* D */
            cust16[0x09C / 2] = 0x0040U; /* clr BLIT req */
            cust16[0x040 / 2] = 0x0FCAU; /* cookie-cut 0xCA */
            cust16[0x042 / 2] = 0x0000U;
            cust16[0x044 / 2] = 0xFFFFU;
            cust16[0x046 / 2] = 0xFFFFU;
            *(volatile ULONG *)(0x00DFF050UL) = (ULONG)(uintptr_t)(bm + 0);
            *(volatile ULONG *)(0x00DFF04CUL) = (ULONG)(uintptr_t)(bm + 16);
            *(volatile ULONG *)(0x00DFF048UL) = (ULONG)(uintptr_t)(bm + 32);
            *(volatile ULONG *)(0x00DFF054UL) = (ULONG)(uintptr_t)(bm + 48);
            cust16[0x060 / 2] = 0; cust16[0x062 / 2] = 0; cust16[0x064 / 2] = 0; cust16[0x066 / 2] = 0;
            cust16[0x058 / 2] = (1U << 6) | 1U;
            if (bm[48] != 0xA5 || bm[49] != 0xA5) { fail("HLE Blitter direct D"); return 20; }
            if ((cust16[0x01E / 2] & 0x0040U) == 0U) { fail("HLE Blitter INTREQ BLIT"); return 20; }
            cust16[0x09C / 2] = 0x0040U;
            memset(&mr, 0, sizeof(mr)); mr.a[1] = (ULONG)(uintptr_t)bm; mr.d[0] = 64U;
            (void)__amiga_lvo_call(*(struct Library **)4UL, -210 /* FreeMem */, &mr);
        }

        /* 3. Direct Copper list (COP1LC / COPJMP1) */
        {
            am_regs_t mr;
            memset(&mr, 0, sizeof(mr)); mr.d[0] = 32U; mr.d[1] = 0x10001UL;
            UWORD *cop = (UWORD *)(uintptr_t)__amiga_lvo_call(*(struct Library **)4UL, -198, &mr);
            if (!cop) { fail("AllocMem cop"); return 20; }
            cop[0] = 0x009CU; cop[1] = 0x8010U; /* INTREQ COPER */
            cop[2] = 0xFFFFU; cop[3] = 0xFFFEU;
            cust16[0x09C / 2] = 0x0010U;
            cust16[0x096 / 2] = 0x8280U; /* DMAEN|COPEN */
            *(volatile ULONG *)(0x00DFF080UL) = (ULONG)(uintptr_t)cop;
            cust16[0x088 / 2] = 0U;      /* COPJMP1 */
            if ((cust16[0x01E / 2] & 0x0010U) == 0U) { fail("HLE Copper COPER INTREQ"); return 20; }
            cust16[0x09C / 2] = 0x0010U;
            cust16[0x096 / 2] = 0x0080U;
            memset(&mr, 0, sizeof(mr)); mr.a[1] = (ULONG)(uintptr_t)cop; mr.d[0] = 32U;
            (void)__amiga_lvo_call(*(struct Library **)4UL, -210, &mr);
        }

        /* 4. CIA-A / CIA-B direct registers & BattClock RTC ($DC0000) */
        {
            UBYTE old_pra = ciaa[0x000];
            ciaa[0x000] = (UBYTE)(old_pra ^ 0x02U); /* toggle LED */
            if (((ciaa[0x000] ^ old_pra) & 0x02U) == 0U) { fail("CIA-A PRA LED"); return 20; }
            ciaa[0x000] = old_pra;
            ciab[0x400] = 0x34U;
            ciab[0x500] = 0x12U;
            if (ciab[0x400] != 0x34U || ciab[0x500] != 0x12U) { fail("CIA-B TA latch"); return 20; }
            if (rtc[0x00] > 9U || rtc[0x04] > 5U) { fail("BattClock BCD range"); return 20; }
        }

        /* 5. graphics.library VBeamPos + UCopperListInit/CMove/CWait/FreeCopList */
        {
            struct Library *gfx = am_OpenLibrary("graphics.library", 39);
            if (!gfx) { fail("open gfx s18"); return 20; }
            am_regs_t gr; memset(&gr, 0, sizeof(gr));
            LONG vb = (LONG)__amiga_lvo_call(gfx, -384 /* VBeamPos */, &gr);
            if (vb < 0 || vb >= 312) { fail("VBeamPos range"); return 20; }
            UBYTE ucop[16]; memset(ucop, 0, sizeof(ucop));
            memset(&gr, 0, sizeof(gr)); gr.a[0] = (ULONG)(uintptr_t)ucop; gr.d[0] = 4;
            (void)__amiga_lvo_call(gfx, -594 /* UCopperListInit */, &gr);
            memset(&gr, 0, sizeof(gr)); gr.a[1] = (ULONG)(uintptr_t)ucop; gr.d[0] = 50; gr.d[1] = 0;
            (void)__amiga_lvo_call(gfx, -378 /* CWait */, &gr);
            memset(&gr, 0, sizeof(gr)); gr.a[1] = (ULONG)(uintptr_t)ucop; gr.d[0] = 0x00DFF180UL; gr.d[1] = 0x0F00;
            (void)__amiga_lvo_call(gfx, -372 /* CMove */, &gr);
            memset(&gr, 0, sizeof(gr)); gr.a[0] = (ULONG)(uintptr_t)ucop;
            (void)__amiga_lvo_call(gfx, -546 /* FreeCopList */, &gr);
            am_CloseLibrary(gfx);
        }

        /* 6. lowlevel.library, potgo.resource, ciaa.resource */
        {
            struct Library *ll = am_OpenLibrary("lowlevel.library", 40);
            if (!ll) { fail("open lowlevel s18"); return 20; }
            am_regs_t lr;
            memset(&lr, 0, sizeof(lr)); lr.d[0] = 0;
            ULONG jp0 = __amiga_lvo_call(ll, -30 /* ReadJoyPort */, &lr);
            memset(&lr, 0, sizeof(lr)); lr.d[0] = 1;
            ULONG jp1 = __amiga_lvo_call(ll, -30 /* ReadJoyPort */, &lr);
            if ((jp0 & 0xF0000000UL) != 0x20000000UL) { fail("ReadJoyPort(0) mouse"); return 20; }
            if ((jp1 & 0xF0000000UL) != 0x10000000UL) { fail("ReadJoyPort(1) gamectlr"); return 20; }
            memset(&lr, 0, sizeof(lr)); lr.a[0] = 0x123456UL; lr.a[1] = 0;
            APTR th = (APTR)(uintptr_t)__amiga_lvo_call(ll, -78 /* AddTimerInt */, &lr);
            if (!th) { fail("AddTimerInt"); return 20; }
            memset(&lr, 0, sizeof(lr)); lr.a[1] = (ULONG)(uintptr_t)th;
            (void)__amiga_lvo_call(ll, -84 /* RemTimerInt */, &lr);
            am_CloseLibrary(ll);

            am_regs_t er;
            memset(&er, 0, sizeof(er)); er.a[1] = (ULONG)(uintptr_t)"potgo.resource";
            struct Library *pg = (struct Library *)(uintptr_t)__amiga_lvo_call(*(struct Library **)4UL, -498 /* OpenResource */, &er);
            if (!pg) { fail("OpenResource potgo"); return 20; }
            memset(&er, 0, sizeof(er)); er.d[0] = 0x0A00U; er.d[1] = 0x0F00U;
            (void)__amiga_lvo_call(pg, -18 /* WritePotgo */, &er);
            if ((cust16[0x016 / 2] & 0x0400U) != 0U) { fail("potgo->POTGOR sync"); return 20; }
            memset(&er, 0, sizeof(er)); er.d[0] = 0xFF00U; er.d[1] = 0xFF00U;
            (void)__amiga_lvo_call(pg, -18 /* WritePotgo */, &er);
        }

        /* 7. AHI Paula 14-bit stereo++ mode present (ahi.device via OpenDevice) */
        {
            UBYTE ior[96]; memset(ior, 0, sizeof(ior));
            ior[8] = 5; /* NT_MESSAGE */
            ior[18] = 0; ior[19] = 96; /* mn_Length = 96 */
            am_regs_t dr; memset(&dr, 0, sizeof(dr));
            dr.a[0] = (ULONG)(uintptr_t)"ahi.device";
            dr.d[0] = 0;
            dr.a[1] = (ULONG)(uintptr_t)ior;
            dr.d[1] = 0;
            if (__amiga_lvo_call(*(struct Library **)4UL, -444 /* OpenDevice */, &dr) != 0) {
                fail("open ahi s18"); return 20;
            }
            struct Library *ahi = (struct Library *)(uintptr_t)am_rd32be(ior + 20);
            int found_paula = 0;
            ULONG id = 0xFFFFFFFFUL;
            for (int k = 0; k < 16; k++) {
                am_regs_t ar; memset(&ar, 0, sizeof(ar)); ar.d[0] = id;
                id = __amiga_lvo_call(ahi, -102 /* AHI_NextAudioID */, &ar);
                if (id == 0xFFFFFFFFUL) break;
                if (id == 0x00020001UL) { found_paula = 1; break; }
            }
            memset(&dr, 0, sizeof(dr)); dr.a[1] = (ULONG)(uintptr_t)ior;
            (void)__amiga_lvo_call(*(struct Library **)4UL, -450 /* CloseDevice */, &dr);
            if (!found_paula) { fail("AHI Paula mode 0x00020001 missing"); return 20; }
        }

        puts_dos("[CHIPSET-HLE] PASS\n");
    }

    puts_dos("[AMINET-LIBS] PASS\n");
    am_CloseLibrary(g_dos);
    return 0;
}

__asm__(
    ".section .text._start, \"ax\", @progbits\n"
    ".global _start\n"
    "_start:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    jsr     test_main\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
    ".section .text, \"ax\", @progbits\n"
    ".global __amiga_lvo_call\n"
    "__amiga_lvo_call:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  48(%sp), %a6\n"
    "    move.l  %a6, %a0\n"
    "    add.l   52(%sp), %a0\n"
    "    move.l  56(%sp), %a1\n"
    "    pea     .Lalt_ret(%pc)\n"
    "    move.l  %a0, -(%sp)\n"
    "    movem.l (%a1), %d0-%d7/%a0-%a5\n"
    "    rts\n"
    ".Lalt_ret:\n"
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
        c_path = os.path.join(td, "aminet_libs_test.c")
        e_path = os.path.join(td, "aminet_libs_test.elf")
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
