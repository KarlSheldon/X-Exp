#!/usr/bin/env python3
"""
Permanent live MC68060 QEMU verification for commodities.library v47.2 and all 16 Workbench commodities:
  1. Cross-compiles an NDK 3.2R4 m68k Hunk binary (cxv47test) testing all 28 commodities.library LVOs
     including private controller LVOs -186 CopyBrokerList, -192 FreeBrokerList, -198 BrokerCommand.
  2. Stages cxv47test onto a temporary FAT32 test disk (DF1:) and boots live MC68060 QEMU.
  3. Runs DF1:cxv47test + List SYS:Tools/Commodities (verifies all 16 items).
  4. Opens Exchange -> captures commodities_exchange_v47.png.
  5. Opens EdgeSnap, WinSwitcher, ClipHistory, TitleClock -> captures commodities_aminet_suite.png.
  6. Asserts 0 [68060 MMU FAULT] and cleans up temp disk/vars.
"""
import argparse
import os
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BUILD = os.path.join(REPO, "build", "linux-full")
NDK_DIR = os.path.join(BUILD, "ndk_stage")
NDK_GCC = os.path.join(REPO, "ndk", "tools", "ndk-gcc")
ELF2HUNK = os.path.join(BUILD, "elf2hunk")
TEST_DISK = "/tmp/cx_v47_test.img"
DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)

HUNK_TEST_C = r"""
#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/lists.h>
#include <exec/nodes.h>
#include <libraries/commodities.h>
#include <devices/inputevent.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/commodities.h>
#include <amigaos68k/commodities_ext.h>

struct Library *CxBase = NULL;
static int g_fails = 0;

static void say(const char *s) {
    if (DOSBase) PutStr((STRPTR)s);
}
static void check(int cond, const char *msg) {
    if (cond) {
        say("  [OK]   ");
        say(msg);
        say("\n");
    } else {
        say("  [FAIL] ");
        say(msg);
        say("\n");
        g_fails++;
    }
}
static int streq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (*a != *b) return 0;
        a++; b++;
    }
    return *a == *b;
}

int main(void) {
    DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 0);
    CxBase = OpenLibrary((STRPTR)"commodities.library", 47);
    if (!DOSBase || !CxBase) {
        if (DOSBase) say("[CXV47] FAIL: OpenLibrary(commodities.library, 47) returned NULL\n");
        if (CxBase) CloseLibrary(CxBase);
        if (DOSBase) CloseLibrary((struct Library *)DOSBase);
        return 20;
    }

    say("[CXV47] Testing commodities.library v47.2 (all 28 LVOs on MC68060)...\n");
    check(CxBase->lib_Version >= 47 && CxBase->lib_Revision >= 2, "commodities.library >= 47.2");

    LONG err = 0;
    struct NewBroker nb_bad;
    nb_bad.nb_Version = 4;
    nb_bad.nb_Name = (STRPTR)"OldVer"; nb_bad.nb_Title = (STRPTR)"Old"; nb_bad.nb_Descr = (STRPTR)"Old";
    nb_bad.nb_Unique = 0; nb_bad.nb_Flags = 0; nb_bad.nb_Pri = 0;
    nb_bad.nb_Port = NULL; nb_bad.nb_ReservedChannel = 0;
    check(CxBroker(&nb_bad, &err) == NULL && err == CBERR_VERSION, "CxBroker rejects bad version");

    struct NewBroker nb;
    nb.nb_Version = NB_VERSION;
    nb.nb_Name = (STRPTR)"HunkCxTest"; nb.nb_Title = (STRPTR)"HunkCxTest v47"; nb.nb_Descr = (STRPTR)"MC68060 Hunk test";
    nb.nb_Unique = NBU_UNIQUE; nb.nb_Flags = COF_SHOW_HIDE; nb.nb_Pri = 12;
    nb.nb_Port = NULL; nb.nb_ReservedChannel = 0;
    CxObj *br = CxBroker(&nb, &err);
    check(br != NULL && err == CBERR_OK, "CxBroker registers HunkCxTest");
    check(CxObjType(br) == CX_BROKER, "CxObjType CX_BROKER");
    check(ActivateCxObj(br, 1) == 0 && ActivateCxObj(br, 1) == 1, "ActivateCxObj toggle & prior state");

    struct NewBroker nb_dup = nb;
    check(CxBroker(&nb_dup, &err) == NULL && err == CBERR_DUP, "CxBroker NBU_UNIQUE returns CBERR_DUP");

    CxObj *flt = CreateCxObj(CX_FILTER, (LONG)"rawkey ctrl alt f1", 0);
    CxObj *dbg = CreateCxObj(CX_DEBUG, 7, 0);
    CxObj *xl  = CreateCxObj(CX_TRANSLATE, 0, 0);
    CxObj *zr  = CreateCxObj(CX_ZERO, 0, 0);
    check(flt != NULL && CxObjType(flt) == CX_FILTER, "CreateCxObj CX_FILTER");
    check(dbg != NULL && CxObjType(dbg) == CX_DEBUG, "CreateCxObj CX_DEBUG");
    check(xl  != NULL && CxObjType(xl)  == CX_TRANSLATE, "CreateCxObj CX_TRANSLATE");
    check(zr  != NULL && CxObjType(zr)  == CX_ZERO, "CreateCxObj CX_ZERO");

    check((CxObjError(NULL) & COERR_ISNULL) != 0, "CxObjError(NULL) COERR_ISNULL");
    AttachCxObj(flt, NULL);
    check((CxObjError(flt) & COERR_NULLATTACH) != 0, "AttachCxObj(NULL) COERR_NULLATTACH");
    ClearCxObjError(flt);
    check(CxObjError(flt) == 0, "ClearCxObjError clears flags");
    SetFilter(flt, "rawkey shift f2");
    check(CxObjError(flt) == 0, "SetFilter valid expression");

    SetCxObjPri(dbg, 5);
    EnqueueCxObj(flt, dbg);
    InsertCxObj(flt, xl, dbg);
    RemoveCxObj(xl);
    AttachCxObj(flt, xl);
    SetTranslate(xl, NULL);
    AttachCxObj(br, flt);
    AttachCxObj(br, zr);

    IX ix;
    check(ParseIX((STRPTR)"rawkey shift f2", &ix) == 0, "ParseIX shift f2");
    struct InputEvent ev;
    ev.ie_NextEvent = NULL; ev.ie_Class = IECLASS_RAWKEY; ev.ie_SubClass = 0;
    ev.ie_Code = 0x51; ev.ie_Qualifier = IEQUALIFIER_LSHIFT;
    ev.ie_X = 0; ev.ie_Y = 0;
    check(MatchIX(&ev, &ix) != 0, "MatchIX shift f2 matches LSHIFT");
    SetFilterIX(flt, &ix);

    struct InputEvent inv;
    inv.ie_NextEvent = NULL; inv.ie_Class = 0; inv.ie_SubClass = 0;
    inv.ie_Code = 0; inv.ie_Qualifier = 0; inv.ie_X = 0; inv.ie_Y = 0;
    check(InvertKeyMap('A', &inv, NULL) != 0 && (inv.ie_Qualifier & IEQUALIFIER_LSHIFT) != 0, "InvertKeyMap 'A'");
    inv.ie_NextEvent = NULL;
    AddIEvents(&inv);

    /* Private controller LVOs -186 / -192 / -198 */
    struct List blist;
    blist.lh_Head = (struct Node *)&blist.lh_Tail;
    blist.lh_Tail = NULL;
    blist.lh_TailPred = (struct Node *)&blist.lh_Head;
    LONG bcnt = CopyBrokerList(&blist);
    int found_hunk = 0, found_es = 0, found_ws = 0, found_ch = 0, found_tm = 0, found_tc = 0, found_ma = 0;
    for (struct Node *nd = blist.lh_Head; nd && nd->ln_Succ; nd = nd->ln_Succ) {
        struct BrokerCopy *bc = (struct BrokerCopy *)nd;
        if (streq(bc->bc_Name, "HunkCxTest")) found_hunk = 1;
        else if (streq(bc->bc_Name, "EdgeSnap")) found_es = 1;
        else if (streq(bc->bc_Name, "WinSwitcher")) found_ws = 1;
        else if (streq(bc->bc_Name, "ClipHistory")) found_ch = 1;
        else if (streq(bc->bc_Name, "ToolsMenu")) found_tm = 1;
        else if (streq(bc->bc_Name, "TitleClock")) found_tc = 1;
        else if (streq(bc->bc_Name, "MouseAccel")) found_ma = 1;
    }
    check(bcnt >= 16 && found_hunk && found_es && found_ws && found_ch && found_tm && found_tc && found_ma,
          "CopyBrokerList (-186) sees >=16 brokers incl. Aminet suite");
    FreeBrokerList(&blist);
    check(blist.lh_Head == NULL || blist.lh_Head == (struct Node *)&blist.lh_Tail,
          "FreeBrokerList (-192) empties list");

    check(BrokerCommand((STRPTR)"HunkCxTest", CXCMD_DISABLE) == CBERR_OK, "BrokerCommand (-198) CXCMD_DISABLE");
    check(BrokerCommand((STRPTR)"HunkCxTest", CXCMD_ENABLE) == CBERR_OK, "BrokerCommand (-198) CXCMD_ENABLE");

    /* CxMsg query/routing no-crash sanity */
    check(CxMsgType(NULL) == 0 && CxMsgData(NULL) == NULL && CxMsgID(NULL) == 0, "CxMsgType/Data/ID(NULL)");
    DivertCxMsg(NULL, NULL, NULL);
    RouteCxMsg(NULL, NULL);
    DisposeCxMsg(NULL);

    DeleteCxObjAll(br);

    if (g_fails == 0) {
        say("[CXV47] PASS: ALL MC68060 COMMODITIES v47.2 LVO CHECKS PASSED!\n");
    } else {
        say("[CXV47] FAIL: errors detected!\n");
    }
    CloseLibrary(CxBase);
    CloseLibrary((struct Library *)DOSBase);
    return g_fails ? 10 : 0;
}
"""


def build_hunk_test():
    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "cx_v47_test.c")
        exe = os.path.join(td, "cx_v47_test")
        with open(src, "w") as f:
            f.write(HUNK_TEST_C)
        subprocess.check_call([
            NDK_GCC, f"--ndk={NDK_DIR}", "--cc=m68k-linux-gnu-gcc",
            f"--elf2hunk={ELF2HUNK}", "-fomit-frame-pointer", "-o", exe, src,
        ])
        if os.path.exists(TEST_DISK):
            os.remove(TEST_DISK)
        subprocess.check_call(["truncate", "-s", "64M", TEST_DISK])
        subprocess.check_call(["mkfs.vfat", "-F", "32", "-n", "CXTEST", TEST_DISK],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.check_call(["mcopy", "-o", "-i", TEST_DISK, exe, "::cxv47test"])
        print(f"[CXV47] Built & staged Hunk binary ({os.path.getsize(exe)} B) -> {TEST_DISK} (::cxv47test)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    args = ap.parse_args()

    build_hunk_test()
    extra = [
        "-drive", f"id=usb1,if=none,format=raw,snapshot=on,file={TEST_DISK}",
        "-device", "usb-storage,bus=xhci.0,drive=usb1",
    ]
    q = QemuSession(mem="1024M", tag="cxv47", smp=2, extra=extra, echo=True)
    try:
        _, ok = q.boot(timeout_s=150)
        if not ok:
            print("FAIL: Workbench 3.2 did not reach 1.SYS:> prompt")
            sys.exit(1)

        ok, why, _ = q.run("List SYS:Tools/Commodities", [
            "Exchange", "AutoPoint", "ClickToFront", "Blanker", "MouseBlanker",
            "NoCapsLock", "FKey", "CrossDOS", "DefIcons", "IHelp",
            "EdgeSnap", "WinSwitcher", "ClipHistory", "ToolsMenu", "TitleClock", "MouseAccel",
        ], 30)
        if not ok:
            print(f"FAIL: {why}")
            sys.exit(1)

        ok, why, _ = q.run("DF1:cxv47test", [
            "[CXV47] PASS: ALL MC68060 COMMODITIES v47.2 LVO CHECKS PASSED!",
        ], 60)
        if not ok:
            print(f"FAIL: {why}")
            sys.exit(1)

        # Capture Exchange v47.2 GUI showing all 16 commodities
        ok, why, _ = q.run("Open SYS:Tools/Commodities/Exchange", [], 25)
        if not ok:
            print(f"FAIL: {why}")
            sys.exit(1)
        time.sleep(1.2)
        q.screenshot(args.png_dir, "commodities_exchange_v47")

        # Open Aminet-inspired suite windows together
        for app in ("EdgeSnap", "WinSwitcher", "ClipHistory", "TitleClock"):
            ok, why, _ = q.run(f"Open SYS:Tools/Commodities/{app}", [], 25)
            if not ok:
                print(f"FAIL: {why}")
                sys.exit(1)
            time.sleep(0.5)
        time.sleep(1.0)
        q.screenshot(args.png_dir, "commodities_aminet_suite")

        q.send("Shutdown")
        try:
            q.p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            q.p.kill()

        faults = q.mmu_faults()
        print(f"\n[SUMMARY] Commodities v47.2 QEMU test finished. MMU faults={faults}")
        if faults != 0:
            print("FAIL: unexpected [68060 MMU FAULT] detected!")
            sys.exit(1)
        print("[PASS] ALL COMMODITIES v47.2 LIVE MC68060 CHECKS PASSED!")
    finally:
        q.close()
        if os.path.exists(TEST_DISK):
            try:
                os.remove(TEST_DISK)
            except OSError:
                pass


if __name__ == "__main__":
    main()
