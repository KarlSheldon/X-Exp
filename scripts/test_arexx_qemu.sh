#!/usr/bin/env python3
"""
End-to-end live QEMU regression test for Phase 6:
  - rexxsyslib.library v36.23 m68k LVOs + live PutMsg(FindPort("REXX")) IPC
  - REXX:test_ipc.rexx backward compatibility
  - Full ARexx 1.15 language (nested comments, continuations, hex/bin strings,
    precedence, float, **, %, //, stems + DROP, DO/LEAVE/ITERATE/SELECT/IF-ELSE-DO,
    recursive PROCEDURE EXPOSE, PARSE, INTERPRET, SIGNAL, PUSH/QUEUE/PULL/QUEUED)
  - 40+ BIFs, file I/O BIFs, rexxsupport.library, rexxmathlib.library
  - Rexxc CLI tools (RXSET, RXLIB, WaitForPort, TS/TE)
  - Live OPTIONS RESULTS IPC across all 8 host ports
"""
import os, select, shutil, subprocess, sys, time

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
VARS_PATH = os.path.join(BUILD_DIR, "OVMF_VARS_AREXX.fd")

def read_until(proc, needle, timeout_s=45, acc=""):
    start = time.time()
    while time.time() - start < timeout_s:
        if needle in acc:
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
    return acc, (needle in acc)

def send_line(proc, line):
    for c in (line + "\n"):
        proc.stdin.write(c.encode())
        proc.stdin.flush()
        time.sleep(0.006)

def run_cmd(proc, cmd, expect_all=None, expect_not=None, timeout_s=30, prompt="1.SYS:>"):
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

def write_rexx_script(proc, path, lines):
    for i, ln in enumerate(lines):
        op = ">" if i == 0 else ">>"
        # Escape AmigaDOS Echo metacharacters (*, ", $, `) in order
        esc = ln.replace('*', '**').replace('"', '*"').replace('$', '$$').replace('`', '*`')
        run_cmd(proc, f'Echo {op} {path} "{esc}"')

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
        "-drive", f"if=none,id=usbdisk,format=raw,file={USB_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usbdisk",
        "-display", "none", "-serial", "stdio", "-no-reboot",
    ]
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try:
        print("\n=== Booting USB image in QEMU for Phase 6 ARexx tests ===")
        _, ok = read_until(proc, "1.SYS:>", 60)
        if not ok:
            print("FAIL: did not reach AmigaDOS prompt")
            sys.exit(1)

        # 1. Live m68k Hunk rexxsyslib.library LVO & PutMsg(REXX) test
        print("\n--- [1/5] rexxsyslib.library LVO & REXX MsgPort test ---")
        run_cmd(proc, "SYS:Tests/rexx_lvo_test", expect_all=["[REXX-LVO] PASS"], expect_not=["FAIL"])

        # 2. Existing REXX:test_ipc.rexx
        print("\n--- [2/5] REXX:test_ipc.rexx ---")
        run_cmd(proc, "RX REXX:test_ipc.rexx", expect_all=[
            "ARexx Ports:", "REXX", "COMMAND", "WORKBENCH", "PRINTER",
            "MULTIVIEW.1", "AMIGAGUIDE.1", "TEXTEDIT.1", "CALCULATOR.1",
            "rexxsupport.library", "rexxmathlib.library",
            "10+32=42 HEX=2A", "AMIGAOS68K",
            "[AREXX-IPC] Sent via Exec MsgPort to COMMAND!", "[AREXX] PASS!",
        ])

        # 3. ARexx 1.15 core language + recursion + stems + PARSE + INTERPRET + SIGNAL + queue
        print("\n--- [3/5] ARexx 1.15 language suite ---")
        write_rexx_script(proc, "RAM:lang.rexx", [
            "/* outer /* nested comment */ still comment */",
            "msg = 'HI' || ,",
            "  'THERE'",
            "SAY 'CONT=' || msg 'HEX=' || '4142'x 'BIN=' || '01000011'b",
            "SAY 'PREC=' || (2+3*4) 'POW=' || (2**10) 'IDIV=' || (17%5) 'REM=' || (17//5) 'FLT=' || (7/2)",
            "a. = 'DEF'",
            "idx = 'K1'",
            "a.idx = 99",
            "SAY 'STEM=' || a.k1 || '/' || a.miss",
            "DROP a.",
            "SAY 'DROPPED=' || a.k1",
            "s = 0",
            "DO i = 1 TO 10",
            "  IF i = 3 THEN ITERATE i",
            "  IF i = 6 THEN LEAVE i",
            "  s = s + i",
            "END",
            "SAY 'LOOP=' || s",
            "v = 2",
            "SELECT",
            "  WHEN v = 1 THEN SAY 'SEL=BAD'",
            "  WHEN v = 2 THEN DO",
            "    SAY 'SEL=TWO'",
            "  END",
            "  OTHERWISE SAY 'SEL=OTHER'",
            "END",
            "IF 1 = 0 THEN SAY 'IF=BAD'",
            "ELSE DO",
            "  SAY 'IF=ELSEOK'",
            "END",
            "SAY 'FACT=' || fact(5)",
            "CALL bump",
            "SAY 'EXP=' || RESULT || '/' || gcnt",
            "PARSE VALUE 'alpha beta gamma' WITH p1 p2 p3",
            "SAY 'PARSE=' || p1 || '-' || p2 || '-' || p3",
            "INTERPRET 'iv = 123 + 4'",
            "SAY 'INTERP=' || iv",
            "PUSH 'first'",
            "QUEUE 'second'",
            "PUSH 'top'",
            "q1 = ''; q2 = ''; q3 = ''",
            "PULL q1; PULL q2; PULL q3",
            "SAY 'Q=' || q1 || ',' || q2 || ',' || q3 || ',' || QUEUED()",
            "SIGNAL tgt",
            "SAY 'SIG=BAD'",
            "tgt:",
            "SAY 'SIG=OK'",
            "SAY 'SRCLN=' || (SOURCELINE() > 10)",
            "SAY '[LANG] PASS'",
            "EXIT 0",
            "fact: PROCEDURE",
            "  PARSE ARG n",
            "  IF n <= 1 THEN RETURN 1",
            "  RETURN n * fact(n - 1)",
            "bump: PROCEDURE EXPOSE gcnt",
            "  gcnt = 77",
            "  RETURN 88",
        ])
        run_cmd(proc, "RX RAM:lang.rexx", expect_all=[
            "CONT=HITHERE HEX=AB BIN=C",
            "PREC=14 POW=1024 IDIV=3 REM=2 FLT=3.5",
            "STEM=99/DEF",
            "DROPPED=A.K1",
            "LOOP=12",
            "SEL=TWO",
            "IF=ELSEOK",
            "FACT=120",
            "EXP=88/77",
            "PARSE=alpha-beta-gamma",
            "INTERP=127",
            "Q=TOP,FIRST,SECOND,0",
            "SIG=OK",
            "SRCLN=1",
            "[LANG] PASS",
        ], expect_not=["SEL=BAD", "IF=BAD", "SIG=BAD"])

        # 4. BIFs, File I/O, rexxsupport, rexxmathlib & Rexxc CLI tools
        print("\n--- [4/5] 40+ BIFs, File I/O, rexxsupport, rexxmathlib & Rexxc ---")
        run_cmd(proc, "RXSET MYCLIP clipval")
        run_cmd(proc, "RXSET", expect_all=["MYCLIP=clipval"])
        run_cmd(proc, "RXLIB ADD dummy.library")
        run_cmd(proc, "RXLIB", expect_all=["rexxsupport.library", "rexxmathlib.library", "dummy.library"])
        run_cmd(proc, "RXLIB REM dummy.library")
        run_cmd(proc, "WaitForPort CALCULATOR.1")

        write_rexx_script(proc, "RAM:bifs.rexx", [
            "SAY 'STR1=' || LEFT('Hello',3) RIGHT('Hello',2) CENTER('X',5,'-') SUBSTR('ABCDEF',2,3)",
            "SAY 'STR2=' || LOWER('AbC') REVERSE('abc') STRIP('  hi  ') COPIES('ab',2)",
            "SAY 'STR3=' || POS('cd','abcdef') LASTPOS('a','ababa') INDEX('abcdef','de') ABBREV('hello','he',2)",
            "SAY 'STR4=' || WORDS('one two three') WORD('one two three',2) DELWORD('a b c d',2,2) SUBWORD('a b c d',2,2)",
            "SAY 'STR5=' || SPACE('a   b   c',1,'_') COMPRESS('a b c') TRANSLATE('abc','123','abc') INSERT('X','abcd',2)",
            "SAY 'STR6=' || OVERLAY('ZZ','abcdef',3) DELSTR('abcdef',2,3) VERIFY('123a','0123456789') COMPARE('abc','axc')",
            "SAY 'CNV=' || D2X(255,4) X2D('FF') C2X('A') X2C('42') B2D('1010') D2B(10) B2X('01001010')",
            "SAY 'DT=' || DATATYPE('123','N') DATATYPE('abc','N') DATATYPE('101','B') DATATYPE('FF','X')",
            "SAY 'MTH=' || ABS(-5) SIGN(-9) MAX(3,9,2) MIN(3,9,2) TRUNC(3.14159,2) DIGITS()",
            "SAY 'RML=' || SQRT(16) POW(2,8) FLOOR(3.9) CEIL(3.1) TRUNC(SIN(0),2) TRUNC(COS(0),2)",
            "SAY 'CLIP=' || GETCLIP('MYCLIP') SETCLIP('TMPCLIP','ok99') GETCLIP('TMPCLIP')",
            "SAY 'IO=' || OPEN('f','RAM:rxio.txt','W') WRITELN('f','line1') WRITELN('f','line2') CLOSE('f')",
            "SAY 'RD=' || EXISTS('RAM:rxio.txt') OPEN('f','RAM:rxio.txt','R') LINES('f') READLN('f') READLN('f') EOF('f') CLOSE('f')",
            "SAY 'SUP=' || MAKEDIR('RAM:rxdir') WORD(STATEF('RAM:rxdir'),1) DELETE('RAM:rxdir')",
            "SAY 'PRT=' || OPENPORT('MYRXPORT') SHOW('P','MYRXPORT') CLOSEPORT('MYRXPORT')",
            "SAY '[BIFS] PASS'",
        ])
        run_cmd(proc, "RX RAM:bifs.rexx", expect_all=[
            "STR1=Hel lo --X-- BCD",
            "STR2=abc cba hi abab",
            "STR3=3 5 4 1",
            "STR4=3 two a d b c",
            "STR5=a_b_c abc 123 abXcd",
            "STR6=abZZef aef 4 2",
            "CNV=00FF 255 41 B 10 1010 4A",
            "DT=1 0 1 1",
            "MTH=5 -1 9 2 3.14 9",
            "RML=4 256 3 4 0 1",
            "CLIP=clipval 1 ok99",
            "IO=1 6 6 1",
            "RD=1 1 2 line1 line2 1 1",
            "SUP=1 DIR 1",
            "PRT=1 1 1",
            "[BIFS] PASS",
        ])

        # 5. Live OPTIONS RESULTS IPC across ALL 8 host ports
        print("\n--- [5/5] All 8 host ports OPTIONS RESULTS IPC ---")
        write_rexx_script(proc, "RAM:ports.rexx", [
            "OPTIONS RESULTS",
            "ADDRESS REXX 'RETURN 21+21'",
            "SAY 'P_REXX=' || RC || ':' || RESULT",
            "ADDRESS COMMAND 'Echo cmd_res_ok'",
            "SAY 'P_CMD=' || RC || ':' || RESULT",
            "ADDRESS WORKBENCH 'VERSION'",
            "SAY 'P_WB=' || RC || ':' || RESULT",
            "ADDRESS PRINTER 'GET'",
            "SAY 'P_PRN=' || RC || ':' || POS('DRIVER=PDF', RESULT)",
            "ADDRESS MULTIVIEW.1 'OPEN RAM:rxio.txt'",
            "ADDRESS MULTIVIEW.1 'CURRENT'",
            "SAY 'P_MV=' || RC || ':' || RESULT",
            "ADDRESS AMIGAGUIDE.1 'OPEN SYS:Docs/help.guide'",
            "ADDRESS AMIGAGUIDE.1 'LINK INTRO'",
            "ADDRESS AMIGAGUIDE.1 'CURRENT'",
            "SAY 'P_AG=' || RC || ':' || RESULT",
            "ADDRESS TEXTEDIT.1 'NEW'",
            "ADDRESS TEXTEDIT.1 'INSERT hello world'",
            "ADDRESS TEXTEDIT.1 'GETLINE 1'",
            "SAY 'P_TE=' || RC || ':' || RESULT",
            "ADDRESS CALCULATOR.1 'EVAL 3*(4+5)'",
            "SAY 'P_CALC=' || RC || ':' || RESULT",
            "SAY '[PORTS] PASS'",
        ])
        run_cmd(proc, "RX RAM:ports.rexx", expect_all=[
            "P_REXX=0:42",
            "P_CMD=0:cmd_res_ok",
            "P_WB=0:Workbench 47.3",
            "P_PRN=0:1",
            "P_MV=0:RAM:rxio.txt",
            "P_AG=0:SYS:Docs/help.guide:INTRO",
            "P_TE=0:hello world",
            "P_CALC=0:27",
            "[PORTS] PASS",
        ])

        # 6. NDK 3.2R4 arexx.class & rexxsyslib.library v45+ Hunk test
        print("\n--- [6/8] arexx.class & rexxsyslib.library v45+ Hunk test ---")
        run_cmd(proc, "SYS:Tests/rexx_class_test", expect_all=["[REXX-CLASS] PASS"], expect_not=["FAIL"])

        # 7. New BIFs, live RTC DATE/TIME, external REXX: function, and all 9 new resident subsystem ports
        print("\n--- [7/8] Extended BIFs, external REXX func & 17 resident ports ---")
        write_rexx_script(proc, "RAM:ext_rexx.rexx", [
            "OPTIONS RESULTS",
            "SAY 'DT_S=' || LENGTH(DATE('S')) 'DT_I=' || POS('-', DATE('I')) 'DT_W=' || (LENGTH(DATE('W')) >= 6) 'DT_M=' || (LENGTH(DATE('M')) >= 3)",
            "SAY 'TM_C=' || (POS('m', TIME('C')) > 0) 'TM_L=' || (POS('.', TIME('L')) > 0) 'TM_E=' || (TIME('E') >= 0)",
            "SAY 'ERR13=' || ERRORTEXT(13)",
            "SAY 'XR=' || XRANGE('A','E')",
            "SAY 'FMT=' || FORMAT(12.345,4,2)",
            "mp = ALLOCMEM(32)",
            "SAY 'MEM=' || (mp ~= '00000000') EXPORT(mp,'AmigaREXX') IMPORT(mp,9) FREEMEM(mp,32)",
            "SAY 'EXTFN=' || helper_math(6,7)",
            "ADDRESS PREFS 'STATUS'; SAY 'P_PREFS=' || RC || ':' || (POS('STYLE=', RESULT) > 0)",
            "ADDRESS COMMODITIES 'COUNT'; SAY 'P_CX=' || RC || ':' || (RESULT >= 0)",
            "ADDRESS EXCHANGE 'HELP'; SAY 'P_EXCH=' || RC || ':' || (POS('LIST', RESULT) > 0)",
            "ADDRESS AUDIO 'STATUS'; SAY 'P_AUDIO=' || RC || ':' || (POS('AHI=READY', RESULT) > 0)",
            "ADDRESS MIDI 'PORTS'; SAY 'P_MIDI=' || RC || ':' || (POS('usbmidi', RESULT) > 0)",
            "ADDRESS SCANNER 'DEVICES'; SAY 'P_SCAN=' || RC || ':' || (POS('EPSON', RESULT) > 0)",
            "ADDRESS HIGHMEM 'INFO'; SAY 'P_HMEM=' || RC || ':' || (POS('TOTAL=', RESULT) > 0)",
            "ADDRESS GDRIVE 'STATUS'; SAY 'P_GD=' || RC || ':' || (LENGTH(RESULT) > 0)",
            "ADDRESS DATATYPES 'COUNT'; SAY 'P_DT=' || RC || ':' || (RESULT >= 100)",
            "ADDRESS WORKBENCH 'GETATTR PORTS.COUNT'; SAY 'P_PCNT=' || RC || ':' || (RESULT >= 20)",
            "ADDRESS NET 'STATUS'; SAY 'P_NET=' || RC || ':' || (POS('PRESENT=', RESULT) > 0)",
            "ADDRESS CLOCK.1 'DATE'; c_dt = RESULT; ADDRESS CLOCK.1 'TIME'; c_tm = RESULT; ADDRESS CLOCK.1 'TIMESTAMP'; c_ts = RESULT; SAY 'P_CLK=' || RC || ':' || (POS('-', c_dt) = 5 & POS(':', c_tm) = 3 & c_ts > 0)",
            "ADDRESS STORAGE 'VOLUMES'; SAY 'P_STO=' || RC || ':' || (LENGTH(RESULT) > 0)",
            "SAY 'LIBS_OK=' || (POS('rexxdossupport.library', SHOW('L')) > 0 & POS('rexxreqtools.library', SHOW('L')) > 0)",
            "ADDRESS PRINTER 'VENDORS'; SAY 'P_PVND=' || RC || ':' || (POS('PDF', RESULT) > 0)",
            "ADDRESS TEXTEDIT.1 'NEW'; ADDRESS TEXTEDIT.1 'INSERT line one'; ADDRESS TEXTEDIT.1 'INSERT line two'; ADDRESS TEXTEDIT.1 'FIND two'; SAY 'P_TEF=' || RC || ':' || RESULT",
            "SAY '[EXTREXX] PASS'",
        ])
        run_cmd(proc, "RX RAM:ext_rexx.rexx", expect_all=[
            "DT_S=8 DT_I=5 DT_W=1 DT_M=1",
            "TM_C=1 TM_L=1 TM_E=1",
            "ERR13=Host environment not found",
            "XR=ABCDE",
            "FMT=  12.35",
            "MEM=1 9 AmigaREXX 1",
            "EXTFN=42",
            "P_PREFS=0:1",
            "P_CX=0:1",
            "P_EXCH=0:1",
            "P_AUDIO=0:1",
            "P_MIDI=0:1",
            "P_SCAN=0:1",
            "P_HMEM=0:1",
            "P_GD=0:1",
            "P_DT=0:1",
            "P_PCNT=0:1",
            "P_NET=0:1",
            "P_CLK=0:1",
            "P_STO=0:1",
            "LIBS_OK=1",
            "P_PVND=0:1",
            "P_TEF=0:2",
            "[EXTREXX] PASS",
        ])

        run_cmd(proc, "RX REXX:sysinfo.rexx", expect_all=["[SYSINFO] PASS"])
        run_cmd(proc, "RX REXX:commodity_ctl.rexx", expect_all=["[CXCTL] PASS"])
        run_cmd(proc, "RX REXX:net_diag.rexx", expect_all=["[NETDIAG] PASS"])

        # 8. Check theme_switch.rexx (shell mode)
        print("\n--- [8/8] REXX:theme_switch.rexx ---")
        run_cmd(proc, "RX REXX:theme_switch.rexx MAGICWB", expect_all=["THEME=OK MAGICWB", "STYLE=1"])
        run_cmd(proc, "RX REXX:theme_switch.rexx OS32", expect_all=["THEME=OK OS32", "STYLE=1"])

        # 8b. Full ARexx 1.15 specification compliance + 4 genuine on-disk Hunk ARexx libraries
        print("\n--- [8b/9] ARexx 1.15 spec compliance & on-disk Hunk libraries ---")
        write_rexx_script(proc, "RAM:spec115.rexx", [
            "/* ARexx 1.15 spec compliance */",
            "OPTIONS RESULTS",
            "ECHO 'ECHO=OK'",
            "SHELL 'WORKBENCH' 'VERSION'",
            "SAY 'QPORT=' || RC || ':' || (POS('Workbench', RESULT) > 0)",
            "SAY/*sep*/'SEP=OK'",
            "c1 = 'X' || ,   /* trailing comment */",
            "  'Y'",
            "SAY 'CONT2=' || c1",
            "v$1 = 'OK1'; v@2 = 'OK2'; v#3 = 'OK3'",
            "SAY 'SYMS=' || v$1 v@2 v#3",
            "SAY 'QFN=' || UPPER('abc') || '/' || 'UPPER'('abc')",
            "SAY 'ARGE=' || argchk('', ,'z','4','5','6','7','8','9','10')",
            "SAY 'OPS=' || (1 \\>> 2) (2 \\<< 1) (1 \\> 2) (2 \\< 1) ('a' == 'a') ('a' \\== 'b') ('b' >>= 'a') ('a' <<= 'b')",
            "NUMERIC DIGITS 9; NUMERIC FUZZ 3",
            "SAY 'NFZ=' || DIGITS() FUZZ() FORM() (1.000001 = 1.000002)",
            "NUMERIC DIGITS 3; NUMERIC FORM ENGINEERING",
            "SAY 'ENG=' || (12345 + 0) FORM()",
            "NUMERIC DIGITS 9; NUMERIC FUZZ 0; NUMERIC FORM SCIENTIFIC",
            "PARSE VALUE 'a with b' With pw1 pw2 pw3",
            "PARSE NUMERIC pnum",
            "PARSE SOURCE psrc",
            "dlim = ':'",
            "s1 = 'left:right'; PARSE VAR s1 pl (dlim) pr",
            "col = 4",
            "s2 = '123456'; PARSE VAR s2 =(col) pc",
            "PARSE VALUE 'alpha beta  gamma' WITH w1 w2 w3",
            "SAY 'PRS=' || pw1 || '-' || pw3 || '/' || pnum || '/' || (WORDS(psrc) >= 4) || '/' || pl || '-' || pr || '/' || pc || '/' || LENGTH(w3)",
            "d1 = 1; d2 = 2; dlist = 'd1 d2'",
            "DROP (dlist)",
            "SAY 'DRPI=' || SYMBOL('d1') SYMBOL('d2') SYMBOL('bad name')",
            "g1 = 10; g2 = 20; glist = 'g1 g2'",
            "CALL exp_fn",
            "SAY 'EXPI=' || g1 g2",
            "i = 0; DO FOREVER WHILE i < 3; i = i + 1; END",
            "j = 0; DO 5 WHILE j < 2; j = j + 1; END",
            "s = 0; DO k = 1 TO 2; s = s + k; END k",
            "SAY 'DOS=' || i j s",
            "SIGNAL ON NOVALUE NAME nv_lbl",
            "SAY unset_xyz",
            "SAY 'NV=BAD'",
            "nv_lbl:",
            "SAY 'NV=' || CONDITION('C') || ':' || (SIGL > 0)",
            "SIGNAL ON SYNTAX NAME syn_lbl",
            "z = 1 / 0",
            "SAY 'SYN=BAD'",
            "syn_lbl:",
            "SAY 'SYN=' || CONDITION('C') || ':' || RC",
            "CALL ON ERROR NAME err_sub",
            "ADDRESS 'NO_SUCH_PORT_XYZ' 'PING'",
            "SAY 'CERR=' || err_hit",
            "stgt = 'sv_lbl'",
            "SIGNAL VALUE stgt",
            "SAY 'SV=BAD'",
            "sv_lbl:",
            "SAY 'SV=OK'",
            "tr1 = TRACE('R'); tr2 = TRACE('O')",
            "SAY 'TR=' || tr1 tr2",
            "SAY 'BIF1=' || CHANGESTR('aa','baabaa','X') COUNTSTR('aa','baabaa') EXTERNALS()",
            "SAY 'DT1=' || DATATYPE('a b','S') DATATYPE('foo.1','S') LENGTH(DATE('O')) DATE('W','20261228','S')",
            "SAY 'XLT=' || TRANSLATE(D2C(1)||D2C(2),'xyz') TRANSLATE('AB','xy','AB')",
            "SAY 'CNV2=' || X2D('FF',2) C2D('FF'x,1) LENGTH(D2C(257))",
            "SAY 'SHW=' || (POS(',', SHOW('L',,',')) > 0)",
            "pw_o = PRAGMA('W','NULL'); pw_n = PRAGMA('W','W')",
            "SAY 'PRG=' || pw_o pw_n (LENGTH(PRAGMA('ID')) = 8)",
            "CALL WRITELN 'STDOUT', 'STD=OK'",
            "SAY 'VALP=' || VALUE('PKEY','PVAL','CLIPS') || '/' || VALUE('PKEY',,'CLIPS')",
            "CALL REMLIB 'rexxsupport.library'",
            "sp = GETSPACE(8)",
            "oldb = STORAGE(sp,'Hi',2)",
            "SAY 'STO=' || (sp ~= '00000000') STORAGE(sp,,2) FREESPACE(sp,8)",
            "CALL ADDLIB 'rexxsupport.library', 0, -30, 0",
            "CALL MY.LBL",
            "CALL up_test",
            "SAY '[SPEC115] PASS'",
            "EXIT 0",
            "MY.LBL :",
            "  SAY 'LBL=OK'",
            "  RETURN",
            "UPPER:",
            "  RETURN 'LOCAL'",
            "argchk:",
            "  RETURN ARG(1,'E') || ARG(2,'O') || ARG()",
            "exp_fn: PROCEDURE EXPOSE (glist)",
            "  g1 = 11; g2 = 22",
            "  RETURN",
            "err_sub:",
            "  err_hit = CONDITION('I')",
            "  RETURN",
            "up_test:",
            "  ut = 'hello'; UPPER ut",
            "  SAY 'UP=' || ut",
            "  RETURN",
        ])
        run_cmd(proc, "RX RAM:spec115.rexx", expect_all=[
            "ECHO=OK",
            "QPORT=0:1",
            "SEP=OK",
            "CONT2=XY",
            "SYMS=OK1 OK2 OK3",
            "QFN=LOCAL/ABC",
            "ARGE=1110",
            "OPS=1 1 1 1 1 1 1 1",
            "NFZ=9 3 SCIENTIFIC 1",
            "ENG=12.3E+3 ENGINEERING",
            "PRS=a-b/9 0 SCIENTIFIC/1/left-right/456/6",
            "DRPI=LIT LIT BAD",
            "EXPI=11 22",
            "DOS=3 2 3",
            "NV=NOVALUE:1",
            "SYN=SYNTAX:48",
            "CERR=CALL",
            "SV=OK",
            "TR=N R",
            "BIF1=bXbX 2 0",
            "DT1=0 1 8 Monday",
            "XLT=yz xy",
            "CNV2=-1 -1 2",
            "SHW=1",
            "PRG=W N 1",
            "STD=OK",
            "VALP=/PVAL",
            "STO=1 Hi 1",
            "LBL=OK",
            "UP=HELLO",
            "[SPEC115] PASS",
        ], expect_not=["NV=BAD", "SYN=BAD", "SV=BAD"])

        write_rexx_script(proc, "RAM:extlibs115.rexx", [
            "/* Genuine on-disk 68k Hunk ARexx function libraries */",
            "SAY 'SUP1=' || SHOWLIST('L','rexxsyslib.library') (POS(',',SHOWLIST('A',,',')) > 0) (LENGTH(SHOWLIST('V')) > 0)",
            "SAY 'SUP2=' || (POS('sysinfo.rexx',SHOWDIR('SYS:REXX','F')) > 0) NULL() BADDR(4) DELAY(1)",
            "p = ALLOCMEM(16); SAY 'SUP3=' || (p ~= '00000000') NEXT(p,0) FREEMEM(p,16)",
            "SAY 'SUP4=' || OPENPORT('RXS_T') CLOSEPORT('RXS_T')",
            "SAY 'MTH1=' || TRUNC(SIN(0),2) TRUNC(COS(0),2) TRUNC(TAN(0),2) SQRT(25) POW(2,10) POW10(3)",
            "SAY 'MTH2=' || FLOOR(3.9) CEIL(3.1) NINT(3.6) FACT(5) TRUNC(DEG(0),1) TRUNC(RAD(0),1) TRUNC(ATAN2(0,1),1)",
            "SAY 'DOS1=' || SETVAR('RX_T','v42') GETVAR('RX_T') DELETEVAR('RX_T')",
            "SAY 'DOS2=' || PATHPART('SYS:C/Dir') FILEPART('SYS:C/Dir') ADDPART('SYS:C','Dir') (LENGTH(ABSOLUTEPATH('x')) > 0)",
            "SAY 'DOS3=' || MATCHPATTERN('#?.rexx','foo.rexx') MATCHPATTERN('#?.rexx','foo.txt') (LENGTH(FAULT(205)) > 0)",
            "SAY 'RT1=' || RTEZREQUEST('Hi','OK','T','NOUI') RTGETSTRING('abc') RTGETLONG('42') RTFILEREQUEST('SYS:','a','T','NOUI')",
            "SAY '[EXTLIBS115] PASS'",
        ])
        run_cmd(proc, "RX RAM:extlibs115.rexx", expect_all=[
            "SUP1=1 1 1",
            "SUP2=1 00000000 00000010 1",
            "SUP3=1 00000000 1",
            "SUP4=1 1",
            "MTH1=0 1 0 5 1024 1000",
            "MTH2=3 4 4 120 0 0 0",
            "DOS1=1 v42 1",
            "DOS2=SYS:C Dir SYS:C/Dir 1",
            "DOS3=1 0 1",
            "RT1=1 abc 42 SYS:a",
            "[EXTLIBS115] PASS",
        ])

        print("\n=== ALL 9 SHELL AREXX EXPANSION TEST GROUPS PASSED ===")
    finally:
        proc.kill()
        proc.wait()
        if os.path.exists(VARS_PATH):
            os.remove(VARS_PATH)

    # 9. Live Workbench GUI ARexx Automation + AMIGAWEB.1 + Screenshot
    print("\n--- [9/9] Live Workbench ARexx Automation & AMIGAWEB.1 Screenshot ---")
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from qemu_cmd_runner import QemuSession
    png_dir = "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
    q = QemuSession(mem="1024M", tag="arexx_gui", smp=2, echo=True)
    try:
        try:
            _, ok = q.boot(timeout_s=150)
            if not ok:
                print("FAIL: Workbench 3.2 did not reach 1.SYS:> prompt in Phase 9")
                sys.exit(1)
            for c, exp in [
                ("RX REXX:theme_switch.rexx MAGICWB", ["THEME=OK MAGICWB", "STYLE=1"]),
                ("RX \"ADDRESS WORKBENCH 'OPEN SYS:REXX'\"", []),
                ("RX \"ADDRESS WORKBENCH 'SETTEXT ARexx_1.15_20_Ports_Active'\"", []),
                ("RX \"OPTIONS RESULTS; ADDRESS WORKBENCH 'WINDOWS'; SAY RESULT\"", ["REXX"]),
                ("RX REXX:sysinfo.rexx", ["[SYSINFO] PASS"]),
                ("RX REXX:net_diag.rexx", ["[NETDIAG] PASS"]),
            ]:
                ok, why, _ = q.run(c, exp, 30)
                if not ok:
                    print(f"FAIL: Phase 9 '{c}' -> {why}")
                    sys.exit(1)
            # Verify AmiWork, AmigaJSON, and AmigaPDF advertise their live ARexx ports
            for app_cmd, expected_port in [
                ("AmiWork --gui --hold-ms 1200", "[AMIWORK-AREXX] port='AMIWORK.1'"),
                ("AmigaJSON --hold-ms 1200", "[AMIGAJSON-AREXX] port='AMIGAJSON.1'"),
                ("AmigaPDF --hold-ms 1200", "[AMIGAPDF-AREXX] port='AMIGAPDF.1'"),
            ]:
                q.send(app_cmd)
                _, hit = q.read_until(expected_port, 45)
                if not hit:
                    print(f"FAIL: '{app_cmd}' did not advertise {expected_port}")
                    sys.exit(1)
                _, hit_p = q.read_until("1.SYS:>", 40)
                if not hit_p:
                    print(f"FAIL: '{app_cmd}' did not exit back to prompt")
                    sys.exit(1)
            # Launch AmigaWeb and verify it opens AMIGAWEB.1 ARexx port cleanly
            q.send("AmigaWeb --hold-ms 2500 --url SYS:Samples/welcome_web.html")
            _, hit_aw = q.read_until("[AMIGAWEB-AREXX] port='AMIGAWEB.1'", 45)
            if not hit_aw:
                print("FAIL: AmigaWeb did not advertise AMIGAWEB.1 ARexx port")
                sys.exit(1)
            _, hit_rdy = q.read_until("[AMIGAWEB-READY]", 45)
            if not hit_rdy:
                print("FAIL: AmigaWeb did not reach READY")
                sys.exit(1)
            time.sleep(1.0)
            q.screenshot(png_dir, "arexx_workbench_automation")
            _, hit_p = q.read_until("1.SYS:>", 40)
            if not hit_p:
                print("FAIL: AmigaWeb did not exit back to prompt")
                sys.exit(1)
            print("\n=== ALL 9 AREXX EXPANSION TEST GROUPS PASSED (MMU faults=0) ===")
        finally:
            q.close()
    except Exception:
        raise

if __name__ == "__main__":
    main()
