/* Example 13: Clean-room AmigaOS 3.2 ReAction + WBStartup + Completeness Demo (Hunk executable).
 * Exercises:
 *   - CLI (--selftest [--hold N]) AND Workbench (WBStartup via pr_CLI == 0)
 *   - PIPE:w1test write/read round-trip via dos.library
 *   - OpenResource("FileSystem.resource")
 *   - utility.library: AllocateTagItems, CloneTagItems, FreeTagItems, GetUniqueID
 *   - keymap.library: MapRawKey (0x20 -> 'a')
 *   - reqtools.library: rtAllocRequestA / rtFreeRequest
 *   - input.device: PeekQualifier()
 *   - scsi.device: TD_GETGEOMETRY
 *   - amiganet.device: S2_DEVICEQUERY
 *   - Genuine ReAction window: window.class + layout + label + string + checkbox + fuelgauge + button
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <utility/tagitem.h>
#include <intuition/classes.h>
#include <intuition/intuition.h>
#include <workbench/startup.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>

extern unsigned long __amiga_lvo_call(void *base, long neg_lvo, const unsigned long *regs14);
extern unsigned long DoMethodA(void *obj, void *msg);

struct IntuitionBase *IntuitionBase = NULL;
struct Library *UtilityBase = NULL;
struct Library *KeymapBase = NULL;
struct Library *ReqToolsBase = NULL;

/* NDK 3.2 ReAction ABI constants */
#define RX_TAG_USER           0x80000000UL
#define RX_REACTION_Dummy     (RX_TAG_USER + 0x05000000UL)
#define RX_GA_Dummy           (RX_TAG_USER + 0x00030000UL)
#define RX_GA_Text            (RX_GA_Dummy + 9UL)
#define RX_GA_ID              (RX_GA_Dummy + 16UL)
#define RX_GA_Selected        (RX_GA_Dummy + 19UL)
#define RX_STRINGA_TextVal    (RX_TAG_USER + 0x00032012UL)
#define RX_WINDOW_Window      (RX_REACTION_Dummy + 0x25001UL)
#define RX_WINDOW_SigMask     (RX_REACTION_Dummy + 0x25002UL)
#define RX_WINDOW_Layout      (RX_REACTION_Dummy + 0x25005UL)
#define RX_LAYOUT_Orientation (RX_REACTION_Dummy + 0x07001UL)
#define RX_LAYOUT_Label       (RX_REACTION_Dummy + 0x07010UL)
#define RX_LAYOUT_AddChild    (RX_REACTION_Dummy + 0x07014UL)
#define RX_LAYOUT_AddImage    (RX_REACTION_Dummy + 0x07015UL)
#define RX_LAYOUT_SpaceInner  (RX_REACTION_Dummy + 0x07025UL)
#define RX_LAYOUT_SpaceOuter  (RX_REACTION_Dummy + 0x07026UL)
#define RX_LABEL_Text         (RX_REACTION_Dummy + 0x06001UL)
#define RX_FUELGAUGE_Min      (RX_REACTION_Dummy + 0x12001UL)
#define RX_FUELGAUGE_Max      (RX_REACTION_Dummy + 0x12002UL)
#define RX_FUELGAUGE_Level    (RX_REACTION_Dummy + 0x12003UL)
#define RX_FUELGAUGE_Percent  (RX_REACTION_Dummy + 0x12005UL)
#define RX_WM_HANDLEINPUT     0x00570001UL
#define RX_WM_OPEN            0x00570002UL
#define RX_WM_CLOSE           0x00570003UL
#define RX_WM_RETHINK         0x00570006UL
#define RX_WMHI_LASTMSG       0UL
#define RX_WMHI_CLOSEWINDOW   (1UL << 16)
#define RX_WMHI_GADGETUP      (2UL << 16)
#define RX_WMHI_VANILLAKEY    (12UL << 16)
#define RX_WMHI_CLASSMASK     0xFFFF0000UL
#define RX_WMHI_GADGETMASK    0x0000FFFFUL
#define RX_SIGBREAKF_CTRL_C   0x00001000UL

static unsigned long call_lvo(void *base, long off, unsigned long d0, unsigned long d1,
                              unsigned long a0, unsigned long a1, unsigned long a2) {
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[0] = d0; r[1] = d1; r[8] = a0; r[9] = a1; r[10] = a2;
    return __amiga_lvo_call(base, off, r);
}

static void put_u32(ULONG v) {
    char buf[16]; int i = 0;
    if (v == 0) { PutStr("0"); return; }
    while (v > 0 && i < 15) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) { char c[2]; c[0] = buf[--i]; c[1] = '\0'; PutStr(c); }
}

static int str_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) { if (*a != *b) return 0; a++; b++; }
    return (*a == *b);
}

static int parse_int(const char *s) {
    int v = 0;
    if (!s) return 0;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return v;
}

static void write_u32be(UBYTE *p, ULONG v) {
    p[0] = (UBYTE)(v >> 24); p[1] = (UBYTE)(v >> 16);
    p[2] = (UBYTE)(v >> 8);  p[3] = (UBYTE)v;
}

static ULONG read_u32be(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3];
}

static UWORD read_u16be(const UBYTE *p) {
    return (UWORD)(((UWORD)p[0] << 8) | (UWORD)p[1]);
}

static int run_reaction_window(int selftest_mode, int hold_sec, int is_wb) {
    struct Library *win_lib = OpenLibrary("window.class", 0);
    struct Library *lay_lib = OpenLibrary("gadgets/layout.gadget", 0);
    struct Library *lbl_lib = OpenLibrary("images/label.image", 0);
    struct Library *str_lib = OpenLibrary("gadgets/string.gadget", 0);
    struct Library *chk_lib = OpenLibrary("gadgets/checkbox.gadget", 0);
    struct Library *fg_lib  = OpenLibrary("gadgets/fuelgauge.gadget", 0);
    struct Library *btn_lib = OpenLibrary("gadgets/button.gadget", 0);

    if (!win_lib || !lay_lib || !lbl_lib || !str_lib || !chk_lib || !fg_lib || !btn_lib) {
        PutStr("[REACTION-WB-APP] FAIL: could not open ReAction class libs\n");
        return 10;
    }

    Class *win_cl = (Class *)call_lvo(win_lib, -30, 0, 0, 0, 0, 0);
    Class *lay_cl = (Class *)call_lvo(lay_lib, -30, 0, 0, 0, 0, 0);
    Class *lbl_cl = (Class *)call_lvo(lbl_lib, -30, 0, 0, 0, 0, 0);
    Class *str_cl = (Class *)call_lvo(str_lib, -30, 0, 0, 0, 0, 0);
    Class *chk_cl = (Class *)call_lvo(chk_lib, -30, 0, 0, 0, 0, 0);
    Class *fg_cl  = (Class *)call_lvo(fg_lib,  -30, 0, 0, 0, 0, 0);
    Class *btn_cl = (Class *)call_lvo(btn_lib, -30, 0, 0, 0, 0, 0);

    struct TagItem lbl_t[] = { { RX_LABEL_Text, (IPTR)(is_wb ? "Launched via WBStartup (pr_CLI == 0)" : "AmigaOS 3.2 ReAction Completeness Demo") }, { TAG_DONE, 0 } };
    Object *lbl = NewObjectA(lbl_cl, NULL, lbl_t);

    struct TagItem str_t[] = { { RX_GA_ID, 1 }, { RX_STRINGA_TextVal, (IPTR)"MC68060 / Kickstart 40.68 / WB 47.10" }, { TAG_DONE, 0 } };
    Object *str = NewObjectA(str_cl, NULL, str_t);

    struct TagItem chk_t[] = { { RX_GA_ID, 2 }, { RX_GA_Text, (IPTR)"Hunk + ReAction + SANA-II Verified" }, { RX_GA_Selected, 1 }, { TAG_DONE, 0 } };
    Object *chk = NewObjectA(chk_cl, NULL, chk_t);

    struct TagItem fg_t[] = { { RX_GA_ID, 3 }, { RX_FUELGAUGE_Min, 0 }, { RX_FUELGAUGE_Max, 100 }, { RX_FUELGAUGE_Level, 88 }, { RX_FUELGAUGE_Percent, 1 }, { TAG_DONE, 0 } };
    Object *fg = NewObjectA(fg_cl, NULL, fg_t);

    struct TagItem b1_t[] = { { RX_GA_ID, 10 }, { RX_GA_Text, (IPTR)"OK" }, { TAG_DONE, 0 } };
    Object *b_ok = NewObjectA(btn_cl, NULL, b1_t);
    struct TagItem b2_t[] = { { RX_GA_ID, 11 }, { RX_GA_Text, (IPTR)"Close" }, { TAG_DONE, 0 } };
    Object *b_cl = NewObjectA(btn_cl, NULL, b2_t);

    struct TagItem hlay_t[] = {
        { RX_LAYOUT_Orientation, 0 }, /* HORIZONTAL */
        { RX_LAYOUT_SpaceInner, 1 },
        { RX_LAYOUT_AddChild, (IPTR)b_ok },
        { RX_LAYOUT_AddChild, (IPTR)b_cl },
        { TAG_DONE, 0 }
    };
    Object *hlay = NewObjectA(lay_cl, NULL, hlay_t);

    struct TagItem vlay_t[] = {
        { RX_LAYOUT_Orientation, 1 }, /* VERTICAL */
        { RX_LAYOUT_SpaceOuter, 1 },
        { RX_LAYOUT_SpaceInner, 1 },
        { RX_LAYOUT_Label, (IPTR)"System Verification" },
        { RX_LAYOUT_AddImage, (IPTR)lbl },
        { RX_LAYOUT_AddChild, (IPTR)str },
        { RX_LAYOUT_AddChild, (IPTR)chk },
        { RX_LAYOUT_AddChild, (IPTR)fg },
        { RX_LAYOUT_AddChild, (IPTR)hlay },
        { TAG_DONE, 0 }
    };
    Object *vlay = NewObjectA(lay_cl, NULL, vlay_t);

    struct TagItem win_t[] = {
        { WA_Title, (IPTR)"ReAction Demo (NDK 13)" },
        { WA_Width, 440 },
        { WA_Height, 230 },
        { RX_WINDOW_Layout, (IPTR)vlay },
        { TAG_DONE, 0 }
    };
    Object *wobj = NewObjectA(win_cl, NULL, win_t);
    if (!wobj) {
        PutStr("[REACTION-WB-APP] FAIL: NewObjectA(window.class) returned NULL\n");
        return 10;
    }

    ULONG open_msg[1] = { RX_WM_OPEN };
    struct Window *win = (struct Window *)DoMethodA(wobj, open_msg);
    if (win) {
        PutStr("  [9] ReAction WM_OPEN OK\n");
    } else {
        PutStr("[REACTION-WB-APP] FAIL: WM_OPEN returned NULL\n");
    }

    IPTR sel_v = 0, lvl_v = 0;
    (void)GetAttr(RX_GA_Selected, chk, &sel_v);
    (void)GetAttr(RX_FUELGAUGE_Level, fg, &lvl_v);

    int ok = (win != NULL && sel_v == 1 && lvl_v == 88);
    if (win) {
        if (selftest_mode) {
            if (hold_sec > 0) Delay((LONG)(hold_sec * 50));
        } else {
            IPTR sigmask = 0;
            (void)GetAttr(RX_WINDOW_SigMask, wobj, &sigmask);
            int running = 1;
            ULONG rethink_msg[1] = { RX_WM_RETHINK };
            while (running) {
                ULONG sigs = Wait((ULONG)sigmask | RX_SIGBREAKF_CTRL_C);
                if (sigs & RX_SIGBREAKF_CTRL_C) {
                    running = 0;
                    break;
                }
                ULONG code = 0;
                ULONG hmsg[2] = { RX_WM_HANDLEINPUT, (ULONG)(uintptr_t)&code };
                ULONG res;
                while ((res = DoMethodA(wobj, hmsg)) != RX_WMHI_LASTMSG) {
                    ULONG cls = res & RX_WMHI_CLASSMASK;
                    ULONG id  = res & RX_WMHI_GADGETMASK;
                    if (cls == RX_WMHI_CLOSEWINDOW) {
                        running = 0;
                        break;
                    } else if (cls == RX_WMHI_VANILLAKEY && id == 27UL) {
                        running = 0;
                        break;
                    } else if (cls == RX_WMHI_GADGETUP) {
                        if (id == 11UL) {
                            running = 0;
                            break;
                        } else if (id == 10UL) {
                            (void)GetAttr(RX_FUELGAUGE_Level, fg, &lvl_v);
                            lvl_v = (lvl_v + 12UL) % 101UL;
                            struct TagItem fsu[] = { { RX_FUELGAUGE_Level, lvl_v }, { TAG_DONE, 0 } };
                            SetAttrsA(fg, fsu);
                            (void)GetAttr(RX_GA_Selected, chk, &sel_v);
                            static char st_msg[64];
                            const char *p1 = sel_v ? "Verified: ON  | Level: " : "Verified: OFF | Level: ";
                            int k = 0; while (p1[k] && k < 48) { st_msg[k] = p1[k]; k++; }
                            char nb[16]; int ni = 0; ULONG v = (ULONG)lvl_v;
                            if (v == 0) nb[ni++] = '0';
                            while (v > 0 && ni < 12) { nb[ni++] = (char)('0' + (v % 10)); v /= 10; }
                            while (ni > 0) st_msg[k++] = nb[--ni];
                            st_msg[k++] = '%'; st_msg[k] = '\0';
                            struct TagItem lsu[] = { { RX_LABEL_Text, (IPTR)st_msg }, { TAG_DONE, 0 } };
                            SetAttrsA(lbl, lsu);
                            (void)DoMethodA(wobj, rethink_msg);
                        } else if (id == 2UL) {
                            (void)GetAttr(RX_GA_Selected, chk, &sel_v);
                            struct TagItem lsu[] = {
                                { RX_LABEL_Text, (IPTR)(sel_v ? "Verification flag ENABLED" : "Verification flag DISABLED") },
                                { TAG_DONE, 0 }
                            };
                            SetAttrsA(lbl, lsu);
                            (void)DoMethodA(wobj, rethink_msg);
                        }
                    }
                }
            }
        }
    }

    ULONG close_msg[1] = { RX_WM_CLOSE };
    (void)DoMethodA(wobj, close_msg);
    DisposeObject(wobj);
    DisposeObject(vlay);
    DisposeObject(hlay);
    DisposeObject(b_cl);
    DisposeObject(b_ok);
    DisposeObject(fg);
    DisposeObject(chk);
    DisposeObject(str);
    DisposeObject(lbl);

    CloseLibrary(btn_lib); CloseLibrary(fg_lib); CloseLibrary(chk_lib);
    CloseLibrary(str_lib); CloseLibrary(lbl_lib); CloseLibrary(lay_lib);
    CloseLibrary(win_lib);
    return ok ? 0 : 10;
}

static int run_selftests(void) {
    int fails = 0;

    /* 1. PIPE:w1test round-trip */
    BPTR pf = Open("PIPE:w1test", MODE_NEWFILE);
    if (pf) {
        const char msg[] = "PIPEOK";
        Write(pf, (APTR)msg, 6);
        Close(pf);
        BPTR pr = Open("PIPE:w1test", MODE_OLDFILE);
        char rbuf[16]; for (int i = 0; i < 16; i++) rbuf[i] = 0;
        LONG got = pr ? Read(pr, rbuf, 6) : 0;
        if (pr) Close(pr);
        if (got == 6 && rbuf[0] == 'P' && rbuf[5] == 'K') PutStr("  [1] PIPE:w1test OK\n");
        else { PutStr("  [1] PIPE:w1test FAIL\n"); fails++; }
    } else {
        PutStr("  [1] PIPE:w1test open FAIL\n"); fails++;
    }

    /* 2. FileSystem.resource */
    APTR fsr = OpenResource("FileSystem.resource");
    if (fsr) PutStr("  [2] FileSystem.resource OK\n");
    else { PutStr("  [2] FileSystem.resource FAIL\n"); fails++; }

    /* 3. utility.library: AllocateTagItems / CloneTagItems / FreeTagItems / GetUniqueID */
    UtilityBase = OpenLibrary("utility.library", 37);
    if (UtilityBase) {
        struct TagItem *tl = (struct TagItem *)call_lvo(UtilityBase, -66, 4, 0, 0, 0, 0);
        if (tl) {
            tl[0].ti_Tag = RX_GA_ID; tl[0].ti_Data = 42;
            tl[1].ti_Tag = TAG_DONE; tl[1].ti_Data = 0;
            struct TagItem *cl = (struct TagItem *)call_lvo(UtilityBase, -72, 0, 0, (ULONG)(uintptr_t)tl, 0, 0);
            ULONG u1 = call_lvo(UtilityBase, -270, 0, 0, 0, 0, 0);
            ULONG u2 = call_lvo(UtilityBase, -270, 0, 0, 0, 0, 0);
            int uok = (cl && cl[0].ti_Data == 42 && u2 > u1);
            if (cl) call_lvo(UtilityBase, -78, 0, 0, (ULONG)(uintptr_t)cl, 0, 0);
            call_lvo(UtilityBase, -78, 0, 0, (ULONG)(uintptr_t)tl, 0, 0);
            if (uok) PutStr("  [3] utility.library Tag/ID OK\n");
            else { PutStr("  [3] utility.library FAIL\n"); fails++; }
        } else { PutStr("  [3] AllocateTagItems FAIL\n"); fails++; }
        CloseLibrary(UtilityBase);
    } else { PutStr("  [3] utility.library open FAIL\n"); fails++; }

    /* 4. keymap.library: MapRawKey(0x20 -> 'a') */
    KeymapBase = OpenLibrary("keymap.library", 37);
    if (KeymapBase) {
        UBYTE ie[22]; for (int i = 0; i < 22; i++) ie[i] = 0;
        ie[4] = 1;    /* IECLASS_RAWKEY */
        ie[7] = 0x20; /* rawkey 'a' */
        char kbuf[8]; kbuf[0] = 0;
        LONG kn = (LONG)call_lvo(KeymapBase, -42, 0, 8, (ULONG)(uintptr_t)ie, (ULONG)(uintptr_t)kbuf, 0);
        if (kn >= 1 && kbuf[0] == 'a') PutStr("  [4] keymap.library MapRawKey OK\n");
        else { PutStr("  [4] keymap.library MapRawKey FAIL\n"); fails++; }
        CloseLibrary(KeymapBase);
    } else { PutStr("  [4] keymap.library open FAIL\n"); fails++; }

    /* 5. reqtools.library: rtAllocRequestA / rtFreeRequest */
    ReqToolsBase = OpenLibrary("reqtools.library", 38);
    if (ReqToolsBase) {
        APTR req = (APTR)(uintptr_t)call_lvo(ReqToolsBase, -30, 0, 0, 0, 0, 0);
        if (req) {
            call_lvo(ReqToolsBase, -36, 0, 0, 0, (ULONG)(uintptr_t)req, 0);
            PutStr("  [5] reqtools.library OK\n");
        } else { PutStr("  [5] reqtools.library alloc FAIL\n"); fails++; }
        CloseLibrary(ReqToolsBase);
    } else { PutStr("  [5] reqtools.library open FAIL\n"); fails++; }

    /* 6. input.device: PeekQualifier */
    struct MsgPort *imp = CreateMsgPort();
    struct IOStdReq *iio = imp ? (struct IOStdReq *)CreateIORequest(imp, sizeof(struct IOStdReq)) : NULL;
    if (iio && OpenDevice("input.device", 0, (struct IORequest *)iio, 0) == 0) {
        (void)call_lvo(iio->io_Device, -42, 0, 0, 0, 0, 0);
        CloseDevice((struct IORequest *)iio);
        PutStr("  [6] input.device PeekQualifier OK\n");
    } else { PutStr("  [6] input.device FAIL\n"); fails++; }
    if (iio) DeleteIORequest((struct IORequest *)iio);
    if (imp) DeleteMsgPort(imp);

    /* 7. scsi.device: TD_GETGEOMETRY (cmd 22) */
    struct MsgPort *smp = CreateMsgPort();
    struct IOStdReq *sio = smp ? (struct IOStdReq *)CreateIORequest(smp, sizeof(struct IOStdReq)) : NULL;
    if (sio && OpenDevice("scsi.device", 0, (struct IORequest *)sio, 0) == 0) {
        UBYTE geom[32]; for (int i = 0; i < 32; i++) geom[i] = 0;
        sio->io_Command = 22; /* TD_GETGEOMETRY */
        sio->io_Data = geom;
        sio->io_Length = 32;
        BYTE err = DoIO((struct IORequest *)sio);
        ULONG ssz = read_u32be(geom + 0);
        ULONG tot = read_u32be(geom + 4);
        CloseDevice((struct IORequest *)sio);
        if (err == 0 && ssz == 512 && tot > 0) {
            PutStr("  [7] scsi.device TD_GETGEOMETRY OK sectors=");
            put_u32(tot); PutStr("\n");
        } else { PutStr("  [7] scsi.device FAIL\n"); fails++; }
    } else { PutStr("  [7] scsi.device open FAIL\n"); fails++; }
    if (sio) DeleteIORequest((struct IORequest *)sio);
    if (smp) DeleteMsgPort(smp);

    /* 8. amiganet.device: S2_DEVICEQUERY (cmd 9) */
    struct MsgPort *nmp = CreateMsgPort();
    struct IOStdReq *nio = nmp ? (struct IOStdReq *)CreateIORequest(nmp, sizeof(struct IOStdReq)) : NULL;
    if (nio && OpenDevice("amiganet.device", 0, (struct IORequest *)nio, 0) == 0) {
        UBYTE dq[32]; for (int i = 0; i < 32; i++) dq[i] = 0;
        write_u32be(dq + 0, 30); /* SizeAvailable */
        nio->io_Command = 9; /* S2_DEVICEQUERY */
        nio->io_Data = dq;
        nio->io_Length = 30;
        BYTE err = DoIO((struct IORequest *)nio);
        UWORD af = read_u16be(dq + 16);
        ULONG mtu = read_u32be(dq + 18);
        CloseDevice((struct IORequest *)nio);
        if (err == 0 && af == 48 && mtu == 1500) PutStr("  [8] amiganet.device S2_DEVICEQUERY OK\n");
        else { PutStr("  [8] amiganet.device FAIL\n"); fails++; }
    } else { PutStr("  [8] amiganet.device open FAIL\n"); fails++; }
    if (nio) DeleteIORequest((struct IORequest *)nio);
    if (nmp) DeleteMsgPort(nmp);

    return fails;
}

int main(int argc, char **argv) {
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37);
    if (!IntuitionBase) {
        PutStr("[REACTION-WB-APP] FAIL: no intuition.library\n");
        return 20;
    }

    if (argc == 0) {
        struct WBStartup *wbs = (struct WBStartup *)argv;
        int ok = (wbs && wbs->sm_NumArgs >= 1 && wbs->sm_ArgList && wbs->sm_ArgList[0].wa_Name);
        int wb_selftest = 0;
        if (wbs && wbs->sm_NumArgs >= 2 && wbs->sm_ArgList && wbs->sm_ArgList[1].wa_Name) {
            const char *a2 = (const char *)wbs->sm_ArgList[1].wa_Name;
            if (str_eq(a2, "--selftest") || str_eq(a2, "SELFTEST") || str_eq(a2, "selftest")) {
                wb_selftest = 1;
            }
        }
        int wrc = run_reaction_window(wb_selftest, 2, 1);
        CloseLibrary((struct Library *)IntuitionBase);
        if (ok && wrc == 0) {
            PutStr("[REACTION-WB-APP] WBSTARTUP PASS\n");
            return 0;
        }
        PutStr("[REACTION-WB-APP] WBSTARTUP FAIL\n");
        return 10;
    }

    int selftest = 0, hold_sec = 0;
    for (int i = 1; i < argc; i++) {
        if (str_eq(argv[i], "--selftest")) selftest = 1;
        else if (str_eq(argv[i], "--hold") && i + 1 < argc) hold_sec = parse_int(argv[++i]);
    }

    int fails = 0;
    if (selftest) {
        PutStr("[REACTION-WB-APP] Running Wave 1 selftests...\n");
        fails += run_selftests();
    }
    if (run_reaction_window(selftest, hold_sec, 0) != 0) fails++;

    CloseLibrary((struct Library *)IntuitionBase);
    if (fails == 0) {
        PutStr("[REACTION-WB-APP] PASS\n");
        return 0;
    }
    PutStr("[REACTION-WB-APP] FAIL\n");
    return 10;
}
