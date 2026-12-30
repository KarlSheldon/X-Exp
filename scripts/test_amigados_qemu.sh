#!/usr/bin/env python3
"""
End-to-end live QEMU regression test for Phase 5:
  AmigaDOS 3.1/3.2 commands, variables, backticks, redirection, pipes,
  wildcards, protection bits, Execute scripting (.KEY/.BRA/.KET/.DEF,
  LAB/SKIP BACK, nested IF/ELSE/ENDIF), +s auto-exec, ASK, and FAILAT.
"""
import os, select, shutil, subprocess, sys, time

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
VARS_PATH = os.path.join(BUILD_DIR, "OVMF_VARS_AMIGADOS.fd")

MMU_FAULTS = 0

def read_until(proc, needle, timeout_s=45, acc=""):
    global MMU_FAULTS
    start = time.time()
    while time.time() - start < timeout_s:
        if needle in acc:
            MMU_FAULTS += acc.count("[68060 MMU FAULT]")
            return acc, True
        r, _, _ = select.select([proc.stdout], [], [], 0.2)
        if r:
            ch = os.read(proc.stdout.fileno(), 4096)
            if not ch:
                break
            txt = ch.decode(errors="replace")
            acc += txt
            sys.stdout.write(txt)
            sys.stdout.flush()
    MMU_FAULTS += acc.count("[68060 MMU FAULT]")
    return acc, (needle in acc)

def send_line(proc, line):
    for c in (line + "\n"):
        proc.stdin.write(c.encode())
        proc.stdin.flush()
        time.sleep(0.008)

def run_cmd(proc, cmd, expect_all=None, expect_not=None, timeout_s=30, prompt=">"):
    send_line(proc, cmd)
    out, hit = read_until(proc, prompt, timeout_s)
    if not hit:
        print(f"\nFAIL: '{cmd}' timed out waiting for prompt '{prompt}'")
        sys.exit(1)
    body = out.split("\n", 1)[1] if "\n" in out else out
    if expect_all:
        for s in expect_all:
            if s not in body:
                print(f"\nFAIL: '{cmd}' missing expected substring: {s!r}")
                sys.exit(1)
    if expect_not:
        for s in expect_not:
            if s in body:
                print(f"\nFAIL: '{cmd}' unexpectedly contained: {s!r}")
                sys.exit(1)
    return out

def main():
    if not os.path.isfile(USB_IMG):
        print(f"FAIL: missing {USB_IMG}")
        sys.exit(1)
    shutil.copyfile("/usr/share/OVMF/OVMF_VARS_4M.fd", VARS_PATH)
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={VARS_PATH}",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={USB_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    try:
        _, ok = read_until(p, "1.SYS:>", 150)
        if not ok:
            print("\nFAIL: timed out waiting for initial 1.SYS:> prompt")
            sys.exit(1)

        # 1. Variables, escapes, Echo NOLINE/FIRST/LEN, backticks
        print("\n=== [1] Variables, Escapes, Echo, Backticks ===")
        run_cmd(p, "Set MYVAR Amiga68k", prompt="1.SYS:>")
        run_cmd(p, "Echo $MYVAR ${MYVAR} $UNDEF_XYZ", ["Amiga68k Amiga68k $UNDEF_XYZ"], prompt="1.SYS:>")
        run_cmd(p, "Echo FIRST=2 LEN=4 AmigaOS", ["miga"], prompt="1.SYS:>")
        run_cmd(p, 'Echo "L1*NL2" NOLINE', ["L1", "L2"], prompt="1.SYS:>")
        run_cmd(p, "Set res `Eval 6 * 7`", prompt="1.SYS:>")
        run_cmd(p, "Get res", ["42"], prompt="1.SYS:>")
        run_cmd(p, "UnSet MYVAR", prompt="1.SYS:>")
        run_cmd(p, "SetEnv GVAR GlobalOK SAVE", prompt="1.SYS:>")
        run_cmd(p, "GetEnv GVAR", ["GlobalOK"], prompt="1.SYS:>")
        run_cmd(p, "If EXISTS ENVARC:GVAR", prompt="1.SYS:>")
        run_cmd(p, "Echo ENV_SAVED", ["ENV_SAVED"], prompt="1.SYS:>")
        run_cmd(p, "EndIf", prompt="1.SYS:>")
        run_cmd(p, "UnSetEnv GVAR SAVE", prompt="1.SYS:>")

        # 2. Full Eval
        print("\n=== [2] Eval ===")
        run_cmd(p, "Eval 0x10 + 5", ["21"], prompt="1.SYS:>")
        run_cmd(p, "Eval 2 + 3 * 4", ["14"], prompt="1.SYS:>")
        run_cmd(p, "Eval (2 + 3) * 4", ["20"], prompt="1.SYS:>")
        run_cmd(p, "Eval 17 MOD 5", ["2"], prompt="1.SYS:>")
        run_cmd(p, "Eval 5 XOR 3", ["6"], prompt="1.SYS:>")
        run_cmd(p, "Eval 1 LSHIFT 4", ["16"], prompt="1.SYS:>")
        run_cmd(p, "Eval 16 RSHIFT 2", ["4"], prompt="1.SYS:>")
        run_cmd(p, 'Eval 255 LFORMAT="HEX=%X4"', ["HEX=00FF"], prompt="1.SYS:>")

        # 3. Universal Redirection, Pipes, Type, Sort, Join, Search
        print("\n=== [3] Redirection, Pipes, Type, Sort, Join, Search ===")
        run_cmd(p, "Echo >RAM:a.txt alpha", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:a.txt beta", prompt="1.SYS:>")
        run_cmd(p, "Echo >NIL: should_not_appear", expect_not=["should_not_appear"], prompt="1.SYS:>")
        run_cmd(p, "Type RAM:a.txt NUMBER", ["1: alpha", "2: beta"], prompt="1.SYS:>")
        run_cmd(p, "Type RAM:a.txt HEX", ["00000000:", "616C7068"], prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:nums.txt 10", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:nums.txt 2", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:nums.txt 30", prompt="1.SYS:>")
        run_cmd(p, "Sort RAM:nums.txt RAM:nsort.txt NUMERIC", prompt="1.SYS:>")
        run_cmd(p, "Type RAM:nsort.txt NUMBER", ["1: 2", "2: 10", "3: 30"], prompt="1.SYS:>")
        run_cmd(p, "Join RAM:a.txt RAM:nsort.txt AS RAM:joined.txt", prompt="1.SYS:>")
        run_cmd(p, "Search RAM:joined.txt beta", ["beta"], prompt="1.SYS:>")
        run_cmd(p, "Search RAM:joined.txt NO_SUCH_TOKEN QUIET", prompt="1.SYS:>")
        run_cmd(p, "Echo RC=$RC", ["RC=5"], prompt="1.SYS:>")
        run_cmd(p, "List RAM: | Search STDIN joined.txt", ["joined.txt"], prompt="1.SYS:>")

        # 4. Wildcards, MakeDir, Copy ALL CLONE, List LFORMAT, Dir ALL, Rename, MakeLink, Protect, FileNote, SetDate, Delete
        print("\n=== [4] File/Dir Commands, Wildcards, Metadata ===")
        run_cmd(p, "MakeDir RAM:dtest RAM:dtest/sub", prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:dtest/one.txt hello", prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:dtest/sub/two.doc world", prompt="1.SYS:>")
        run_cmd(p, "FileNote RAM:dtest/one.txt MyNote", prompt="1.SYS:>")
        run_cmd(p, "SetDate RAM:dtest/one.txt 20-Dec-26 12:34:56", prompt="1.SYS:>")
        run_cmd(p, "Protect RAM:dtest/one.txt -d", prompt="1.SYS:>")
        run_cmd(p, "Delete RAM:dtest/one.txt", ["protected from deletion"], prompt="1.SYS:>")
        run_cmd(p, "List RAM:dtest/one.txt", [": MyNote", "20-Dec-26"], prompt="1.SYS:>")
        run_cmd(p, 'List RAM:dtest ALL LFORMAT="%N|%A|%C"', ["one.txt|", "MyNote", "two.doc|"], prompt="1.SYS:>")
        run_cmd(p, "Dir ?", ["DIR,OPT/K,ALL/S,DIRS/S,FILES/S,INTER/S,WIDE/S"], prompt="1.SYS:>")
        run_cmd(p, "Dir ROOT:", ["DH0 (dir)", "RAM (dir)", "SYS (dir)"], expect_not=["Disk.info", "Startup-Sequence"], prompt="1.SYS:>")
        run_cmd(p, "Dir ROOT:RAM", ["dtest (dir)"], prompt="1.SYS:>")
        run_cmd(p, "Dir S:Startup-Sequence", ["Startup-Sequence"], prompt="1.SYS:>")
        run_cmd(p, "Dir SYS:C", ["Which", "Why"], prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:dtest/sub/sub.txt nested", prompt="1.SYS:>")
        run_cmd(p, "Dir RAM:dtest ALL", ["sub (dir)", "one.txt", "two.doc", "sub.txt"], prompt="1.SYS:>")
        run_cmd(p, "Dir RAM:dtest/#?.txt ALL", ["one.txt", "sub.txt"], expect_not=["two.doc"], prompt="1.SYS:>")
        run_cmd(p, "Dir RAM:dtest DIRS", ["sub (dir)"], expect_not=["one.txt"], prompt="1.SYS:>")
        run_cmd(p, "Dir RAM:dtest OPT D", ["sub (dir)"], expect_not=["one.txt"], prompt="1.SYS:>")
        run_cmd(p, "Dir RAM:dtest FILES", ["one.txt"], expect_not=["sub (dir)"], prompt="1.SYS:>")
        run_cmd(p, "Dir RAM:dtest OPT F", ["one.txt"], expect_not=["sub (dir)"], prompt="1.SYS:>")
        run_cmd(p, "Dir RAM:dtest /W", ["[sub]", "one.txt"], prompt="1.SYS:>")
        run_cmd(p, "LS RAM:dtest", ["sub (dir)", "one.txt"], prompt="1.SYS:>")
        run_cmd(p, "Dir RAM:NoSuchDir999", ["Could not get information", "object not found"], prompt="1.SYS:>")
        run_cmd(p, "Echo DR=$RC", ["DR=10"], prompt="1.SYS:>")
        run_cmd(p, "Copy RAM:dtest RAM:dcopy ALL CLONE QUIET", prompt="1.SYS:>")
        run_cmd(p, "List RAM:dcopy/#?.txt", ["one.txt", ": MyNote"], prompt="1.SYS:>")
        run_cmd(p, "Rename RAM:dcopy/one.txt RAM:dcopy/renamed.txt", prompt="1.SYS:>")
        run_cmd(p, "MakeLink RAM:dcopy/link.txt RAM:dcopy/renamed.txt SOFT", prompt="1.SYS:>")
        run_cmd(p, "Type RAM:dcopy/link.txt", ["hello"], prompt="1.SYS:>")
        run_cmd(p, "Delete RAM:dtest RAM:dcopy ALL FORCE QUIET", prompt="1.SYS:>")

        # 5. CD, Assign, Alias [], Resident, Path, Which, Fault, Why, Date, Version, CPU, Avail, Info, Status
        print("\n=== [5] Shell Built-ins & System Queries ===")
        run_cmd(p, "CD Tests", prompt="1.SYS:Tests>")
        run_cmd(p, "CD /", prompt="1.SYS:>")
        run_cmd(p, "CD SYS:Tests", prompt="1.SYS:Tests>")
        run_cmd(p, "CD :", prompt="1.SYS:>")
        run_cmd(p, "Assign SYS: EXISTS", ["SYS:"], prompt="1.SYS:>")
        run_cmd(p, "Assign NOSUCHDEV: EXISTS", prompt="1.SYS:>")
        run_cmd(p, "Echo AR=$RC", ["AR=5"], prompt="1.SYS:>")
        run_cmd(p, "Alias greet Echo Hello []!", prompt="1.SYS:>")
        run_cmd(p, "greet Amiga", ["Hello Amiga!"], prompt="1.SYS:>")
        run_cmd(p, "UnAlias greet", prompt="1.SYS:>")
        run_cmd(p, "Resident Dir", prompt="1.SYS:>")
        run_cmd(p, "Resident", ["Dir"], prompt="1.SYS:>")
        run_cmd(p, "Which Dir", ["Dir"], prompt="1.SYS:>")
        run_cmd(p, "Which NoSuchCmd999", prompt="1.SYS:>")
        run_cmd(p, "Echo WR=$RC", ["WR=5"], prompt="1.SYS:>")
        run_cmd(p, "Fault 205", ["object not found"], prompt="1.SYS:>")
        run_cmd(p, "Why", ["returncode"], prompt="1.SYS:>")
        run_cmd(p, "Date", ["-"], prompt="1.SYS:>")
        run_cmd(p, "Version dos.library 47", ["dos.library 47."], prompt="1.SYS:>")
        run_cmd(p, "Echo VR=$RC", ["VR=0"], prompt="1.SYS:>")
        run_cmd(p, "CPU CHECK 68060", prompt="1.SYS:>")
        run_cmd(p, "Echo CR=$RC", ["CR=0"], prompt="1.SYS:>")
        run_cmd(p, "Avail TOTAL", prompt="1.SYS:>")
        run_cmd(p, "Info", ["AmigaSys"], prompt="1.SYS:>")
        run_cmd(p, "Status", ["Shell", "RexxMast"], prompt="1.SYS:>")

        # 6. Full Execute Script (.KEY/.BRA/.KET/.DEF, LAB/SKIP BACK, nested IF/ELSE/ENDIF), +s auto-exec, Ask, FailAt
        print("\n=== [6] Scripting Engine (Execute, LAB/SKIP BACK, Nested IF, +s, Ask, FailAt) ===")
        run_cmd(p, "Echo >RAM:t.scr .KEY who", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr .DEF who World", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr Set cnt 0", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr LAB top", prompt="1.SYS:>")
        run_cmd(p, 'Echo >>RAM:t.scr "Set cnt *`Eval $$cnt + 1*`"', prompt="1.SYS:>")
        run_cmd(p, 'Echo >>RAM:t.scr "If 3 GT $$cnt VAL"', prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr Skip BACK top", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr EndIf", prompt="1.SYS:>")
        run_cmd(p, 'Echo >>RAM:t.scr "If NOT <who> EQ Nobody"', prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr If 1 EQ 1", prompt="1.SYS:>")
        run_cmd(p, 'Echo >>RAM:t.scr "Echo LOOP_DONE_<who>_$$cnt"', prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr Else", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr Echo BAD_INNER", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr EndIf", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr Else", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr Echo BAD_OUTER", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr EndIf", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:t.scr Quit 0", prompt="1.SYS:>")
        run_cmd(p, "Execute RAM:t.scr Amiga", ["LOOP_DONE_Amiga_3"], expect_not=["BAD_INNER", "BAD_OUTER"], prompt="1.SYS:>")

        # +s script auto-execution without Execute
        run_cmd(p, "Echo >RAM:autoscr Echo AUTO_S_OK", prompt="1.SYS:>")
        run_cmd(p, "Protect RAM:autoscr +s", prompt="1.SYS:>")
        run_cmd(p, "RAM:autoscr", ["AUTO_S_OK"], prompt="1.SYS:>")

        # Ask <file + If WARN
        run_cmd(p, "Echo >RAM:yes.in y", prompt="1.SYS:>")
        run_cmd(p, "Ask <RAM:yes.in Continue?", prompt="1.SYS:>")
        run_cmd(p, "Echo ASK_RC=$RC", ["ASK_RC=5"], prompt="1.SYS:>")

        # FailAt abort inside script
        run_cmd(p, "Echo >RAM:fa.scr FailAt 5", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:fa.scr Search RAM:a.txt MISSING_ZZ QUIET", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:fa.scr Echo SHOULD_ABORT", prompt="1.SYS:>")
        run_cmd(p, "Execute RAM:fa.scr", expect_not=["SHOULD_ABORT"], prompt="1.SYS:>")
        run_cmd(p, "Echo FA_DONE=OK", ["FA_DONE=OK"], prompt="1.SYS:>")

        # 7. Templates (?), MakePath, Touch, MD5Sum, Compare, CRC32, Status COMMAND, History, Cls, SetEcho, Which
        print("\n=== [7] Templates (?), New Commands, Checksums & Shell State ===")
        import hashlib
        run_cmd(p, "Copy ?", ["FROM/M,TO"], prompt="1.SYS:>")
        run_cmd(p, "List ?", ["DIR/M", "LFORMAT/K"], prompt="1.SYS:>")
        run_cmd(p, "MakePath ?", ["PATH/M/A"], prompt="1.SYS:>")
        run_cmd(p, "Compare ?", ["FILE1/A,FILE2/A,QUIET/S"], prompt="1.SYS:>")
        run_cmd(p, "MD5Sum ?", ["FILE/M/A"], prompt="1.SYS:>")
        run_cmd(p, "If ?", ["VAL/S", "NE/K"], prompt="1.SYS:>")
        run_cmd(p, "Skip ?", ["LABEL,BACK/S"], prompt="1.SYS:>")
        run_cmd(p, "MakePath RAM:mp/a/b/c", prompt="1.SYS:>")
        run_cmd(p, "Touch RAM:mp/a/b/c/empty.txt", prompt="1.SYS:>")
        run_cmd(p, "If EXISTS RAM:mp/a/b/c/empty.txt", prompt="1.SYS:>")
        run_cmd(p, "Echo TOUCH_OK", ["TOUCH_OK"], prompt="1.SYS:>")
        run_cmd(p, "EndIf", prompt="1.SYS:>")
        exp_md5 = hashlib.md5(b"alpha\nbeta\n").hexdigest()
        run_cmd(p, "MD5Sum RAM:a.txt", [exp_md5], prompt="1.SYS:>")
        run_cmd(p, "Compare RAM:a.txt RAM:a.txt", prompt="1.SYS:>")
        run_cmd(p, "Echo CMP_EQ=$RC", ["CMP_EQ=0"], prompt="1.SYS:>")
        run_cmd(p, "Compare RAM:a.txt RAM:nsort.txt", ["differ"], prompt="1.SYS:>")
        run_cmd(p, "Echo CMP_NE=$RC", ["CMP_NE=5"], prompt="1.SYS:>")
        run_cmd(p, "CRC32 RAM:a.txt", ["0x"], prompt="1.SYS:>")
        run_cmd(p, "Status COMMAND Shell", ["1"], prompt="1.SYS:>")
        run_cmd(p, "History", ["1:", "Status COMMAND Shell"], prompt="1.SYS:>")
        run_cmd(p, "Cls", prompt="1.SYS:>")
        run_cmd(p, "SetEcho ON", prompt="1.SYS:>")
        run_cmd(p, "SetEcho", ["ON"], prompt="1.SYS:>")
        run_cmd(p, "SetEcho OFF", prompt="1.SYS:>")
        run_cmd(p, "Which MakePath", ["MakePath"], prompt="1.SYS:>")
        run_cmd(p, "Which MD5Sum", ["MD5Sum"], prompt="1.SYS:>")
        run_cmd(p, "Which Compare", ["Compare"], prompt="1.SYS:>")
        run_cmd(p, "Which Touch", ["Touch"], prompt="1.SYS:>")

        # 8. Advanced Script Structures (.KEY /A /N /S =alias, .DOL/.DOT, {$$}, +, SKIP->ENDSKIP, IF VAL/NE, ', *>>, _mchar, $Prompt/$FailAt, SetEcho)
        print("\n=== [8] Advanced Script Structures & Quoting ===")
        run_cmd(p, "Echo >RAM:req.scr .KEY name/A", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:req.scr Echo SHOULD_NOT_RUN", prompt="1.SYS:>")
        run_cmd(p, "Execute RAM:req.scr", ["Execute:"], expect_not=["SHOULD_NOT_RUN"], prompt="1.SYS:>")
        run_cmd(p, "Echo REQ_RC=$RC", ["REQ_RC=10"], prompt="1.SYS:>")

        run_cmd(p, "Echo >RAM:adv.scr .DOT !", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:adv.scr !KEY SRC=FROM/A,NUM/N,ALL/S", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:adv.scr !BRA {", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:adv.scr !KET }", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:adv.scr !DOL %", prompt="1.SYS:>")
        run_cmd(p, 'Echo >>RAM:adv.scr "Echo ADV_{SRC}_{FROM}_{NUM}_{ALL}_{%%}"', prompt="1.SYS:>")
        run_cmd(p, "Execute RAM:adv.scr foo NUM=42 ALL", ["ADV_foo_foo_42_ALL_2"], prompt="1.SYS:>")

        # + line continuation inside script
        run_cmd(p, "Echo >RAM:cont.scr Echo CONT_A +", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:cont.scr CONT_B", prompt="1.SYS:>")
        run_cmd(p, "Execute RAM:cont.scr", ["CONT_A CONT_B"], prompt="1.SYS:>")

        # No-label SKIP jumping to ENDSKIP (RC=0) and falling through to ENDSKIP (RC=5)
        run_cmd(p, "Echo >RAM:sk.scr Skip", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:sk.scr Echo SKIPPED_LINE", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:sk.scr EndSkip", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:sk.scr Echo AFTER_ENDSKIP", prompt="1.SYS:>")
        run_cmd(p, "Execute RAM:sk.scr", ["AFTER_ENDSKIP"], expect_not=["SKIPPED_LINE"], prompt="1.SYS:>")

        run_cmd(p, "Echo >RAM:ft.scr EndSkip", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:ft.scr Echo FT_RC=$$RC", prompt="1.SYS:>")
        run_cmd(p, "Execute RAM:ft.scr", ["FT_RC=5"], prompt="1.SYS:>")

        # IF VAL prefix, NOT VAL, NE, hex 0x10
        run_cmd(p, "If VAL 10 GT 2", prompt="1.SYS:>")
        run_cmd(p, "Echo IFVAL_OK", ["IFVAL_OK"], prompt="1.SYS:>")
        run_cmd(p, "EndIf", prompt="1.SYS:>")
        run_cmd(p, "If NOT VAL 2 GT 10", prompt="1.SYS:>")
        run_cmd(p, "Echo IFNOTVAL_OK", ["IFNOTVAL_OK"], prompt="1.SYS:>")
        run_cmd(p, "EndIf", prompt="1.SYS:>")
        run_cmd(p, "If 5 NE 6 VAL", prompt="1.SYS:>")
        run_cmd(p, "Echo IFNE_OK", ["IFNE_OK"], prompt="1.SYS:>")
        run_cmd(p, "EndIf", prompt="1.SYS:>")
        run_cmd(p, "If 0x10 EQ 16 VAL", prompt="1.SYS:>")
        run_cmd(p, "Echo IFHEX_OK", ["IFHEX_OK"], prompt="1.SYS:>")
        run_cmd(p, "EndIf", prompt="1.SYS:>")

        # Apostrophe + comment rule, *>> append redirection, <in >out inside .KEY script
        run_cmd(p, "Echo Don't panic ; ignored_comment", ["Don't panic"], expect_not=["ignored_comment"], prompt="1.SYS:>")
        run_cmd(p, "Echo *>>RAM:a.txt gamma", prompt="1.SYS:>")
        run_cmd(p, "Type RAM:a.txt", ["alpha", "beta", "gamma"], prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:rk.scr .KEY tag", prompt="1.SYS:>")
        run_cmd(p, 'Echo >>RAM:rk.scr "Ask <RAM:yes.in >RAM:rk.out ?<tag>"', prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:rk.scr Echo RK_RC=$$RC", prompt="1.SYS:>")
        run_cmd(p, "Execute RAM:rk.scr OK", ["RK_RC=5"], prompt="1.SYS:>")

        # _mchar multi-command separator, $Prompt / $FailAt, SetEcho tracing
        run_cmd(p, 'Set _mchar "||"', prompt="1.SYS:>")
        run_cmd(p, "Echo M1 || Echo M2", ["M1", "M2"], prompt="1.SYS:>")
        run_cmd(p, "UnSet _mchar", prompt="1.SYS:>")
        run_cmd(p, 'Echo "P=$Prompt F=$FailAt"', ["%N.%S>", "F=10"], prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:tr.scr Echo TRACE_BODY", prompt="1.SYS:>")
        run_cmd(p, "SetEcho ON", prompt="1.SYS:>")
        run_cmd(p, "Execute RAM:tr.scr", ["Echo TRACE_BODY", "TRACE_BODY"], prompt="1.SYS:>")
        run_cmd(p, "SetEcho OFF", prompt="1.SYS:>")

        # 9. List LFORMAT %P/%S, S:SPat / S:DPat / S:PCD auto-execution via +s
        print("\n=== [9] List %P/%S & S: Script Auto-Exec (SPat, DPat, PCD) ===")
        run_cmd(p, 'List RAM:mp/a/b/c LFORMAT="%P%N"', ["RAM:mp/a/b/c/empty.txt"], prompt="1.SYS:>")
        run_cmd(p, 'List RAM:mp/a/b/c LFORMAT="%s%s"', ["RAM:mp/a/b/c/empty.txt"], prompt="1.SYS:>")
        run_cmd(p, "SPat Echo RAM:mp/a/b/c/#?", ["empty.txt"], prompt="1.SYS:>")
        run_cmd(p, "DPat Echo RAM:mp/a/#?", ["b"], prompt="1.SYS:>")
        run_cmd(p, "PCD RAM:mp/a/b", prompt="1.RAM:mp/a/b>")
        run_cmd(p, "PCD", prompt="1.SYS:>")

        # 10. Full AmigaDOS 3.1/3.2 Audit Regression Suite
        print("\n=== [10] Full AmigaDOS 3.1/3.2 Audit Regression Suite ===")
        # ReadArgs: quoted keywords stay literal; bad /N returns RC=10
        run_cmd(p, 'Echo "ALL" "TO"', ["ALL TO"], prompt="1.SYS:>")
        run_cmd(p, "Wait abc", prompt="1.SYS:>")
        run_cmd(p, "Echo W_RC=$RC", ["W_RC=10"], prompt="1.SYS:>")

        # Alias query without overwriting + UnAlias no-args clear
        run_cmd(p, "Alias myal Echo ALIAS_OK", prompt="1.SYS:>")
        run_cmd(p, "Alias myal", ["Echo ALIAS_OK"], prompt="1.SYS:>")
        run_cmd(p, "UnAlias", prompt="1.SYS:>")
        run_cmd(p, "Alias", expect_not=["myal"], prompt="1.SYS:>")

        # Assign multi-target REMOVE, DH0: EXISTS, VOLS DIRS
        run_cmd(p, "Assign T1: RAM:mp", prompt="1.SYS:>")
        run_cmd(p, "Assign T1: RAM: ADD", prompt="1.SYS:>")
        run_cmd(p, "Assign T1: RAM: REMOVE", prompt="1.SYS:>")
        run_cmd(p, "Assign T1: LIST", ["/ram/mp"], prompt="1.SYS:>")
        run_cmd(p, "Assign T1: REMOVE", prompt="1.SYS:>")
        run_cmd(p, "Assign DH0: EXISTS", prompt="1.SYS:>")
        run_cmd(p, "Echo A_RC=$RC", ["A_RC=0"], prompt="1.SYS:>")
        run_cmd(p, "Assign VOLS DIRS", ["Volumes:", "Directories:"], prompt="1.SYS:>")

        # List: SORT=DATE, SORT=REVERSE,NAME, wildcard+ALL, symlink ->, missing RC=10, LFORMAT width
        run_cmd(p, "MakeDir RAM:ldir", prompt="1.SYS:>")
        run_cmd(p, "MakeDir RAM:ldir/sub", prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:ldir/alpha.txt one", prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:ldir/zeta.txt two2", prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:ldir/sub/deep.txt three", prompt="1.SYS:>")
        run_cmd(p, "List RAM:ldir SORT=DATE", ["alpha.txt", "zeta.txt"], expect_not=["<Link>"], prompt="1.SYS:>")
        run_cmd(p, "List RAM:ldir SORT=REVERSE,NAME", ["zeta.txt", "alpha.txt"], prompt="1.SYS:>")
        run_cmd(p, "List RAM:ldir/#?.txt ALL", ["alpha.txt", "deep.txt"], prompt="1.SYS:>")
        run_cmd(p, "MakeLink RAM:sl.txt RAM:a.txt SOFT", prompt="1.SYS:>")
        run_cmd(p, "List RAM:sl.txt", ["->", "a.txt"], prompt="1.SYS:>")
        run_cmd(p, "List RAM:no_such_dir_xyz", prompt="1.SYS:>")
        run_cmd(p, "Echo L_RC=$RC", ["L_RC=10"], prompt="1.SYS:>")
        run_cmd(p, 'List RAM:ldir/zeta.txt LFORMAT="%-8N|%4L"', ["zeta.txt|"], prompt="1.SYS:>")

        # Copy self-copy RC=10, UPDATE, wildcard+ALL
        run_cmd(p, "Copy RAM:a.txt RAM:a.txt", prompt="1.SYS:>")
        run_cmd(p, "Echo CS_RC=$RC", ["CS_RC=10"], prompt="1.SYS:>")
        run_cmd(p, "MakeDir RAM:cdst", prompt="1.SYS:>")
        run_cmd(p, "Copy RAM:ldir/#?.txt RAM:cdst ALL QUIET", prompt="1.SYS:>")
        run_cmd(p, "List RAM:cdst ALL", ["alpha.txt", "deep.txt"], prompt="1.SYS:>")
        run_cmd(p, "Copy RAM:ldir/alpha.txt RAM:cdst/alpha.txt UPDATE QUIET", prompt="1.SYS:>")
        run_cmd(p, "Echo CU_RC=$RC", ["CU_RC=0"], prompt="1.SYS:>")

        # Rename wildcard & multi-file to non-dir RC=10
        run_cmd(p, "MakeDir RAM:rdir", prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:rdir/r1.txt 1", prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:rdir/r2.txt 2", prompt="1.SYS:>")
        run_cmd(p, "Rename RAM:rdir/#?.txt RAM:a.txt", prompt="1.SYS:>")
        run_cmd(p, "Echo RN_RC=$RC", ["RN_RC=10"], prompt="1.SYS:>")
        run_cmd(p, "MakeDir RAM:rdir2", prompt="1.SYS:>")
        run_cmd(p, "Rename RAM:rdir/#?.txt RAM:rdir2 QUIET", prompt="1.SYS:>")
        run_cmd(p, "List RAM:rdir2", ["r1.txt", "r2.txt"], prompt="1.SYS:>")

        # MakeLink HARD to missing target RC=10
        run_cmd(p, "MakeLink RAM:badlink RAM:missing_tgt_xyz HARD", prompt="1.SYS:>")
        run_cmd(p, "Echo ML_RC=$RC", ["ML_RC=10"], prompt="1.SYS:>")

        # Protect invalid flag RC=10 + wildcard ALL; Group/Owner ALL QUIET
        run_cmd(p, "Protect RAM:a.txt +z", prompt="1.SYS:>")
        run_cmd(p, "Echo PR_RC=$RC", ["PR_RC=10"], prompt="1.SYS:>")
        run_cmd(p, "Protect RAM:ldir/#?.txt +r ALL QUIET", prompt="1.SYS:>")
        run_cmd(p, "Group RAM:ldir 1 ALL QUIET", prompt="1.SYS:>")
        run_cmd(p, "Owner RAM:ldir 1 ALL QUIET", prompt="1.SYS:>")

        # Type OPT HN
        run_cmd(p, "Type RAM:ldir/alpha.txt OPT HN", ["0000"], prompt="1.SYS:>")

        # Sort UNIQUE
        run_cmd(p, "Echo >RAM:su.in b", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:su.in a", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:su.in b", prompt="1.SYS:>")
        run_cmd(p, "Sort RAM:su.in RAM:su.out UNIQUE", prompt="1.SYS:>")
        run_cmd(p, "Type RAM:su.out", ["a", "b"], prompt="1.SYS:>")
        run_cmd(p, 'List RAM:su.out LFORMAT="%L"', ["4"], prompt="1.SYS:>")

        # Join wildcard & self-overwrite RC=10
        run_cmd(p, "Echo >RAM:j1.txt hello", prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:j2.txt world", prompt="1.SYS:>")
        run_cmd(p, "Join RAM:j#?.txt AS=RAM:jout.txt", prompt="1.SYS:>")
        run_cmd(p, "Type RAM:jout.txt", ["hello", "world"], prompt="1.SYS:>")
        run_cmd(p, "Join RAM:jout.txt AS=RAM:jout.txt", prompt="1.SYS:>")
        run_cmd(p, "Echo JN_RC=$RC", ["JN_RC=10"], prompt="1.SYS:>")

        # Edit batch WITH script
        run_cmd(p, "Echo >RAM:ed.in foo_1", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:ed.in drop_me", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:ed.in foo_3", prompt="1.SYS:>")
        run_cmd(p, "Echo >RAM:ed.cmd GE/foo/bar/", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:ed.cmd M 2", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:ed.cmd D", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:ed.cmd W", prompt="1.SYS:>")
        run_cmd(p, "Edit RAM:ed.in RAM:ed.out WITH=RAM:ed.cmd", prompt="1.SYS:>")
        run_cmd(p, "Type RAM:ed.out", ["bar_1", "bar_3"], expect_not=["drop_me", "foo_"], prompt="1.SYS:>")

        # Eval div-by-zero RC=10 & LFORMAT %% %O4
        run_cmd(p, "Eval 1 / 0", ["division by zero"], prompt="1.SYS:>")
        run_cmd(p, "Echo EV_RC=$RC", ["EV_RC=10"], prompt="1.SYS:>")
        run_cmd(p, 'Eval 10 LFORMAT="%% %O4*N"', ["% 0012"], prompt="1.SYS:>")

        # Version numeric Kickstart & auto-disk $VER:
        run_cmd(p, "Version 40 68", ["Kickstart version 40.68"], prompt="1.SYS:>")
        run_cmd(p, "Echo V1_RC=$RC", ["V1_RC=0"], prompt="1.SYS:>")
        run_cmd(p, "Version 99 0", prompt="1.SYS:>")
        run_cmd(p, "Echo V2_RC=$RC", ["V2_RC=5"], prompt="1.SYS:>")
        run_cmd(p, 'Echo >RAM:vertest "$VER: VerTest 2.3"', prompt="1.SYS:>")
        run_cmd(p, "Version RAM:vertest", ["VerTest 2.3"], prompt="1.SYS:>")

        # CPU CHECK, Avail FLUSH, Info BLOCKS
        run_cmd(p, "CPU CHECK FPU", prompt="1.SYS:>")
        run_cmd(p, "Echo CF_RC=$RC", ["CF_RC=0"], prompt="1.SYS:>")
        run_cmd(p, "CPU CHECK MMU", prompt="1.SYS:>")
        run_cmd(p, "Echo CM_RC=$RC", ["CM_RC=0"], prompt="1.SYS:>")
        run_cmd(p, "CPU CHECK 68060", prompt="1.SYS:>")
        run_cmd(p, "Echo C6_RC=$RC", ["C6_RC=0"], prompt="1.SYS:>")
        run_cmd(p, "Avail FLUSH", ["Flushed"], prompt="1.SYS:>")
        run_cmd(p, "Info BLOCKS", ["32768"], prompt="1.SYS:>")

        # Get local-only RC=5 on ENV: var; UnSetEnv wildcard
        run_cmd(p, "SetEnv GONLY_VAR hello", prompt="1.SYS:>")
        run_cmd(p, "Get GONLY_VAR", prompt="1.SYS:>")
        run_cmd(p, "Echo GL_RC=$RC", ["GL_RC=5"], prompt="1.SYS:>")
        run_cmd(p, "GetEnv GONLY_VAR", ["hello"], prompt="1.SYS:>")
        run_cmd(p, "SetEnv UW_1 a", prompt="1.SYS:>")
        run_cmd(p, "SetEnv UW_2 b", prompt="1.SYS:>")
        run_cmd(p, "UnSetEnv UW_#?", prompt="1.SYS:>")
        run_cmd(p, "GetEnv UW_1", prompt="1.SYS:>")
        run_cmd(p, "Echo UW_RC=$RC", ["UW_RC=5"], prompt="1.SYS:>")

        # Path ADD SHOW; Resident missing RC=10; Wait 0 SECS; Install/Relabel errors
        run_cmd(p, "Path RAM: ADD SHOW", ["Current directory", "RAM:"], prompt="1.SYS:>")
        run_cmd(p, "Path RAM: REMOVE", prompt="1.SYS:>")
        run_cmd(p, "Resident NOSUCH_CMD RAM:no_such_bin", prompt="1.SYS:>")
        run_cmd(p, "Echo RS_RC=$RC", ["RS_RC=10"], prompt="1.SYS:>")
        run_cmd(p, "Wait 0 SECS", prompt="1.SYS:>")
        run_cmd(p, "Echo W0_RC=$RC", ["W0_RC=0"], prompt="1.SYS:>")
        run_cmd(p, "Install NOSUCH:", prompt="1.SYS:>")
        run_cmd(p, "Echo IN_RC=$RC", ["IN_RC=10"], prompt="1.SYS:>")
        run_cmd(p, "Relabel DH0: Bad:Name", prompt="1.SYS:>")
        run_cmd(p, "Echo RL_RC=$RC", ["RL_RC=10"], prompt="1.SYS:>")

        # Find NAME= FILES; CRC32 & MD5Sum wildcards
        run_cmd(p, "Find RAM:mp NAME=#?.txt FILES", ["empty.txt"], prompt="1.SYS:>")
        run_cmd(p, "CRC32 RAM:a.txt", ["0x", "a.txt"], prompt="1.SYS:>")
        run_cmd(p, "MD5Sum RAM:j#?.txt", ["j1.txt", "j2.txt"], prompt="1.SYS:>")

        # Skip BACK without label jumps to line 1 (guarded by local var)
        run_cmd(p, "Echo >RAM:sb.scr Echo SB_PASS", prompt="1.SYS:>")
        run_cmd(p, 'Echo >>RAM:sb.scr "If EXISTS RAM:sb_done"', prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:sb.scr Echo SB_DONE", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:sb.scr Quit 0", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:sb.scr EndIf", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:sb.scr Echo >RAM:sb_done 1", prompt="1.SYS:>")
        run_cmd(p, "Echo >>RAM:sb.scr Skip BACK", prompt="1.SYS:>")
        run_cmd(p, "Execute RAM:sb.scr", ["SB_PASS", "SB_DONE"], prompt="1.SYS:>")

        send_line(p, "Shutdown")
        try:
            p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            p.kill()
        print(f"\n[SUMMARY] AmigaDOS QEMU suite finished. MMU faults={MMU_FAULTS}")
        if MMU_FAULTS != 0:
            print("FAIL: unexpected MMU faults detected!")
            sys.exit(1)
        print("=====================================================================")
        print("  ALL AMIGADOS 3.1/3.2 COMMANDS, SCRIPTING & +s CHECKS PASSED!")
        print("=====================================================================")
    finally:
        if p.poll() is None:
            p.kill()
            try:
                p.wait(timeout=5)
            except Exception:
                pass
        if os.path.exists(VARS_PATH):
            try:
                os.remove(VARS_PATH)
            except OSError:
                pass

if __name__ == "__main__":
    main()
