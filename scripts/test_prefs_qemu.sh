#!/usr/bin/env python3
"""
Permanent live MC68060 QEMU verification for all 19 SYS:Prefs/ programs and
all 17 canonical NDK 3.2R4 ENVARC:Sys/*.prefs / ENV:Sys/*.prefs FORM PREF files:
  1. Cross-compiles an NDK 3.2R4 m68k Hunk binary (prefstest) using <prefs/*.h>
     and ROM iffparse.library via InitIFFasDOS (real DOS BPTR streaming).
  2. Verifies PRHD (6B) + exact m68k struct sizes + WB 3.2 default values across
     all 17 canonical ENV:Sys/*.prefs files.
  3. Tests C:IPrefs and Prefs CLI (PrinterGfx USE, IControl USE, Workbench USE).
  4. Captures prefs_os32_suite.png (IControl, Workbench, PrinterGfx) and
     prefs_io_editors.png (Sound, Serial, Locale, ASL) cleanly with zero clutter.
  5. Asserts 0 [68060 MMU FAULT] and cleans up temporary test disk.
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
TEST_DISK = "/tmp/prefs_os32_test.img"
DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)

HUNK_TEST_C = r"""
#include <exec/types.h>
#include <exec/libraries.h>
#include <dos/dos.h>
#include <libraries/iffparse.h>
#include <prefs/prefhdr.h>
#include <prefs/asl.h>
#include <prefs/font.h>
#include <prefs/icontrol.h>
#include <prefs/input.h>
#include <prefs/locale.h>
#include <prefs/overscan.h>
#include <prefs/palette.h>
#include <prefs/pointer.h>
#include <prefs/printergfx.h>
#include <prefs/printerps.h>
#include <prefs/printertxt.h>
#include <prefs/reaction.h>
#include <prefs/screenmode.h>
#include <prefs/serial.h>
#include <prefs/sound.h>
#include <prefs/wbpattern.h>
#include <prefs/workbench.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/iffparse.h>

struct Library *IFFParseBase = NULL;
static int g_fails = 0;
static int g_ok = 0;

static void say(const char *s) {
    if (DOSBase) PutStr((STRPTR)s);
}
static void check(int cond, const char *msg) {
    if (cond) {
        say("  [OK]   "); say(msg); say("\n");
        g_ok++;
    } else {
        say("  [FAIL] "); say(msg); say("\n");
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

static UWORD rd_be16(const UBYTE *p) { return (UWORD)(((UWORD)p[0] << 8) | (UWORD)p[1]); }
static ULONG rd_be32(const UBYTE *p) { return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3]; }

/* Opens ENV:Sys/<file> via InitIFFasDOS, checks 6B PRHD + reads first matching chunk */
static LONG read_pref_chunk(const char *path, LONG cid, UBYTE *out, LONG cap, LONG *out_count) {
    BPTR fh = Open((STRPTR)path, MODE_OLDFILE);
    struct IFFHandle *iff;
    LONG ret = -1;
    if (out_count) *out_count = 0;
    if (!fh) return -1;
    iff = AllocIFF();
    if (!iff) { Close(fh); return -1; }
    iff->iff_Stream = (ULONG)fh;
    InitIFFasDOS(iff);
    if (OpenIFF(iff, IFFF_READ) == 0) {
        if (PropChunk(iff, ID_PREF, ID_PRHD) == 0 &&
            CollectionChunk(iff, ID_PREF, cid) == 0) {
            (void)ParseIFF(iff, IFFPARSE_SCAN);
            struct StoredProperty *prhd = FindProp(iff, ID_PREF, ID_PRHD);
            if (prhd && prhd->sp_Size == (LONG)sizeof(struct PrefHeader)) {
                struct CollectionItem *ci = FindCollection(iff, ID_PREF, cid);
                LONG cnt = 0;
                while (ci) {
                    if (cnt == 0 && out && cap > 0) {
                        LONG cp = ci->ci_Size < cap ? ci->ci_Size : cap;
                        const UBYTE *src = (const UBYTE *)ci->ci_Data;
                        LONG i;
                        for (i = 0; i < cp; i++) out[i] = src[i];
                        ret = ci->ci_Size;
                    }
                    cnt++;
                    ci = ci->ci_Next;
                }
                if (out_count) *out_count = cnt;
            }
        }
        CloseIFF(iff);
    }
    FreeIFF(iff);
    Close(fh);
    return ret;
}

int main(void) {
    static UBYTE buf[1024];
    LONG sz, cnt;

    DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 0);
    IFFParseBase = OpenLibrary((STRPTR)"iffparse.library", 0);
    if (!DOSBase || !IFFParseBase) {
        if (DOSBase) say("[PREFSTEST] FAIL: OpenLibrary(iffparse.library) returned NULL\n");
        if (IFFParseBase) CloseLibrary(IFFParseBase);
        if (DOSBase) CloseLibrary((struct Library *)DOSBase);
        return 20;
    }

    say("[PREFSTEST] Verifying all 17 canonical ENV:Sys/*.prefs via ROM iffparse.library (InitIFFasDOS)...\n");

    sz = read_pref_chunk("ENV:Sys/font.prefs", ID_FONT, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct FontPrefs) && cnt == 3, "font.prefs: PRHD + 3x FONT (156B)");

    sz = read_pref_chunk("ENV:Sys/palette.prefs", ID_PALT, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct PalettePrefs), "palette.prefs: PRHD + PALT (400B)");

    sz = read_pref_chunk("ENV:Sys/wbpattern.prefs", ID_PTRN, buf, sizeof(buf), &cnt);
    check(sz >= (LONG)sizeof(struct WBPatternPrefs) && cnt == 3, "wbpattern.prefs: PRHD + 3x PTRN (>=24B)");

    sz = read_pref_chunk("ENV:Sys/screenmode.prefs", ID_SCRM, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct ScreenModePrefs) &&
          rd_be32(buf + 16) == 0x50001300UL &&
          rd_be16(buf + 20) == 1024 && rd_be16(buf + 22) == 768 && rd_be16(buf + 24) == 32,
          "screenmode.prefs: PRHD + SCRM (28B) 1024x768x32 0x50001300");

    sz = read_pref_chunk("ENV:Sys/overscan.prefs", ID_OSCN, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct OverscanPrefs) && rd_be32(buf + 4) == 0xFEDCBA89UL,
          "overscan.prefs: PRHD + OSCN (36B) magic 0xFEDCBA89");

    sz = read_pref_chunk("ENV:Sys/pointer.prefs", ID_PNTR, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct PointerPrefs), "pointer.prefs: PRHD + PNTR (32B)");

    sz = read_pref_chunk("ENV:Sys/input.prefs", ID_INPT, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct InputPrefs) && streq((const char *)buf, "usa1"),
          "input.prefs: PRHD + INPT (44B) keymap=usa1");

    sz = read_pref_chunk("ENV:Sys/locale.prefs", ID_LCLE, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct LocalePrefs) && streq((const char *)(buf + 48), "english"),
          "locale.prefs: PRHD + LCLE (860B) lang=english");

    sz = read_pref_chunk("ENV:Sys/icontrol.prefs", ID_ICTL, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct IControlPrefs) && rd_be16(buf + 16) == 50,
          "icontrol.prefs: PRHD + ICTL (38B) timeout=50");

    sz = read_pref_chunk("ENV:Sys/workbench.prefs", ID_WBNC, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct WorkbenchExtendedPrefs) && rd_be32(buf + 0) == 8192UL,
          "workbench.prefs: PRHD + WBNC (50B) stack=8192");

    sz = read_pref_chunk("ENV:Sys/workbench.prefs", ID_WBTF, buf, sizeof(buf), &cnt);
    check(sz > 0, "workbench.prefs: WBTF title format string present");

    sz = read_pref_chunk("ENV:Sys/printer.prefs", ID_PTXT, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct PrinterTxtPrefs), "printer.prefs: PRHD + PTXT (64B)");

    sz = read_pref_chunk("ENV:Sys/printer.prefs", ID_PUNT, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct PrinterUnitPrefs), "printer.prefs: PUNT (56B)");

    sz = read_pref_chunk("ENV:Sys/printer.prefs", ID_PDEV, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct PrinterDeviceUnitPrefs), "printer.prefs: PDEV (52B)");

    sz = read_pref_chunk("ENV:Sys/printergfx.prefs", ID_PGFX, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct PrinterGfxPrefs) && buf[30] == 4,
          "printergfx.prefs: PRHD + PGFX (38B) density=4");

    sz = read_pref_chunk("ENV:Sys/printerps.prefs", ID_PSPD, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct PrinterPSPrefs) && rd_be32(buf + 32) == 300UL,
          "printerps.prefs: PRHD + PSPD (124B) 300 DPI");

    sz = read_pref_chunk("ENV:Sys/sound.prefs", ID_SOND, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct SoundPrefs) && rd_be16(buf + 22) == 48,
          "sound.prefs: PRHD + SOND (284B) vol=48");

    sz = read_pref_chunk("ENV:Sys/serial.prefs", ID_SERL, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct SerialPrefs) && rd_be32(buf + 16) == 115200UL,
          "serial.prefs: PRHD + SERL (34B) baud=115200");

    sz = read_pref_chunk("ENV:Sys/asl.prefs", ID_ASL, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct AslPrefs), "asl.prefs: PRHD + ASL  (26B)");

    sz = read_pref_chunk("ENV:Sys/reaction.prefs", ID_RACT, buf, sizeof(buf), &cnt);
    check(sz == (LONG)sizeof(struct ReactionPrefs), "reaction.prefs: PRHD + RACT (546B)");

    if (g_fails == 0) {
        say("[PREFSTEST] PASS: ALL 17 CANONICAL FORM PREF FILES VERIFIED ON MC68060!\n");
    } else {
        say("[PREFSTEST] FAIL: errors detected!\n");
    }
    CloseLibrary(IFFParseBase);
    CloseLibrary((struct Library *)DOSBase);
    return g_fails ? 10 : 0;
}
"""


def build_hunk_test():
    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "prefstest.c")
        exe = os.path.join(td, "prefstest")
        with open(src, "w") as f:
            f.write(HUNK_TEST_C)
        subprocess.check_call([
            NDK_GCC, f"--ndk={NDK_DIR}", "--cc=m68k-linux-gnu-gcc",
            f"--elf2hunk={ELF2HUNK}", "-fomit-frame-pointer", "-o", exe, src,
        ])
        if os.path.exists(TEST_DISK):
            os.remove(TEST_DISK)
        subprocess.check_call(["truncate", "-s", "64M", TEST_DISK])
        subprocess.check_call(["mkfs.vfat", "-F", "32", "-n", "PREFTEST", TEST_DISK],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.check_call(["mcopy", "-o", "-i", TEST_DISK, exe, "::prefstest"])
        print(f"[PREFSTEST] Built & staged Hunk binary ({os.path.getsize(exe)} B) -> {TEST_DISK} (::prefstest)")


def boot_and_verify(png_dir):
    extra = [
        "-drive", f"id=usb1,if=none,format=raw,snapshot=on,file={TEST_DISK}",
        "-device", "usb-storage,bus=xhci.0,drive=usb1",
    ]
    total_faults = 0

    # Session 1: CLI checks, Hunk prefstest, IPrefs, and prefs_os32_suite.png
    q = QemuSession(mem="1024M", tag="prefs1", smp=2, extra=extra, echo=True)
    try:
        _, ok = q.boot(timeout_s=150)
        if not ok:
            print("FAIL: Workbench 3.2 did not reach 1.SYS:> prompt (session 1)")
            sys.exit(1)

        ok, why, _ = q.run("List SYS:Prefs", [
            "ASL", "DefIcons", "Font", "IControl", "Input", "Locale", "Overscan",
            "Palette", "Pointer", "Printer", "PrinterGfx", "PrinterPS", "ReAction",
            "ScreenMode", "Serial", "Sound", "Time", "WBPattern", "Workbench",
        ], 30)
        if not ok:
            print(f"FAIL: {why}")
            sys.exit(1)

        ok, why, _ = q.run("IPrefs", [], 20)
        if not ok:
            print(f"FAIL: {why}")
            sys.exit(1)

        ok, why, _ = q.run("DF1:prefstest", [
            "[PREFSTEST] PASS: ALL 17 CANONICAL FORM PREF FILES VERIFIED ON MC68060!",
        ], 60)
        if not ok:
            print(f"FAIL: {why}")
            sys.exit(1)

        for cmd in ("PrinterGfx USE", "IControl USE", "Workbench USE"):
            ok, why, _ = q.run(cmd, ["OK (ENV:Sys/"], 20)
            if not ok:
                print(f"FAIL: {cmd} -> {why}")
                sys.exit(1)

        for app in ("IControl", "Workbench", "PrinterGfx"):
            ok, why, _ = q.run(f"Open SYS:Prefs/{app}", [], 25)
            if not ok:
                print(f"FAIL: Open {app} -> {why}")
                sys.exit(1)
            time.sleep(0.6)
        time.sleep(1.0)
        q.screenshot(png_dir, "prefs_os32_suite")

        q.send("Shutdown")
        try:
            q.p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            q.p.kill()
        total_faults += q.mmu_faults()
    finally:
        q.close()

    # Session 2: Clean screenshot of Sound, Serial, Locale, ASL tiled cleanly
    q2 = QemuSession(mem="1024M", tag="prefs2", smp=2, extra=extra, echo=True)
    try:
        _, ok = q2.boot(timeout_s=150)
        if not ok:
            print("FAIL: Workbench 3.2 did not reach 1.SYS:> prompt (session 2)")
            sys.exit(1)

        for app in ("Sound", "Serial", "Locale", "ASL"):
            ok, why, _ = q2.run(f"Open SYS:Prefs/{app}", [], 25)
            if not ok:
                print(f"FAIL: Open {app} -> {why}")
                sys.exit(1)
            time.sleep(0.6)
        time.sleep(1.0)
        q2.screenshot(png_dir, "prefs_io_editors")

        q2.send("Shutdown")
        try:
            q2.p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            q2.p.kill()
        total_faults += q2.mmu_faults()
    finally:
        q2.close()

    return total_faults


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    args = ap.parse_args()
    build_hunk_test()
    try:
        faults = boot_and_verify(args.png_dir)
        print(f"\n[SUMMARY] SYS:Prefs / ENVARC:Sys QEMU test finished. MMU faults={faults}")
        if faults != 0:
            print("FAIL: unexpected [68060 MMU FAULT] detected!")
            sys.exit(1)
        print("[PASS] ALL SYS:PREFS & ENVARC:SYS FORM PREF LIVE MC68060 CHECKS PASSED!")
    finally:
        if os.path.exists(TEST_DISK):
            try:
                os.remove(TEST_DISK)
            except OSError:
                pass


if __name__ == "__main__":
    main()
