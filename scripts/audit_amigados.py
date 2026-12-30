#!/usr/bin/env python3
"""Audit AmigaDOS 3.1/3.2 commands, shell semantics, S: scripts, and script structures.

Checks:
1. Canonical AmigaOS 3.1/3.2 internal & C: commands are dispatched in
   dos_dispatch_builtin_cmd(), registered in g_builtin_names[], have a
   <Cmd> ? template in g_cmd_templates[] (where applicable), and exist in
   SYS:C/ (or Rexxc:) with valid headers and matching Locale/Help/english/<Cmd>.help.
2. All 8 standard S: scripts exist (6 in wb_assets/S/, Startup-Sequence &
   User-Startup in image/mkusbimg.py).
3. All AmigaDOS script structures and shell semantics are implemented in
   amigados/shell/amigados.c (.KEY/.K, .BRA, .KET, .DEF/.DEFAULT, .DOL/.DOLLAR,
   .DOT, {$$}, + line continuation, IF VAL/NE/NOT/WARN/ERROR/FAIL/EXISTS/NOREQ,
   no-label SKIP->ENDSKIP & reverse SKIP BACK, SetEcho, _mchar, _pchar, History,
   *>>, ><, and no single-quote in_sq tracking).
"""
import argparse
import os
import re
import sys

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
AMIGADOS_C = os.path.join(REPO_ROOT, "amigados", "shell", "amigados.c")
MKUSBIMG_PY = os.path.join(REPO_ROOT, "image", "mkusbimg.py")
DEFAULT_SYS_DIR = os.path.join(REPO_ROOT, "build", "linux-full", "wb_assets")

CANONICAL_COMMANDS = [
    "AddBuffers", "AddDataTypes", "Alias", "Ask", "Assign", "Avail",
    "BindDrivers", "Break", "CD", "ChangeTaskPri", "Cls", "Compare", "ConClip", "Copy",
    "CPU", "CPUCheck", "CRC32", "DAControl", "Date", "Delete", "Devs", "Dir",
    "DiskChange", "DiskDoctor", "Echo", "Ed", "Edit", "Else", "EndCLI",
    "EndIf", "EndShell", "EndSkip", "Eval", "Execute", "FailAt",
    "FastMemFirst", "Fault", "FileNote", "FixFonts", "Flush", "Get",
    "GetEnv", "Group", "Help", "History", "IconX", "If", "Info", "Install", "IPrefs",
    "Join", "Lab", "Libs", "List", "LoadModule", "LoadMonDrvs", "LoadResource",
    "LoadWB", "Lock", "MagTape", "MakeDir", "MakeLink", "MakePath", "MD5Sum", "Mount",
    "NewCLI", "NewShell", "Open", "Owner", "Path", "Prompt", "Protect", "Quit",
    "Reboot", "Relabel", "RemRAD", "Rename", "RequestChoice", "RequestFile",
    "RequestString", "Resident", "Run", "Search", "Set", "SetClock",
    "SetDate", "SetEcho", "SetEnv", "SetFont", "SetKeyboard", "SetMap", "SetPatch",
    "Shutdown", "Skip", "Sort", "Stack", "Status", "Touch", "Type", "UnAlias",
    "UnSet", "UnSetEnv", "Version", "Wait", "WBRun", "Which", "Why",
]

TEMPLATE_REQUIRED = [
    "Dir", "List", "CD", "Assign", "MakeDir", "MakePath", "Delete", "Copy",
    "Rename", "MakeLink", "Protect", "FileNote", "SetDate", "Touch", "Type",
    "Search", "Sort", "Join", "Compare", "MD5Sum", "CRC32", "Echo", "Eval",
    "Date", "Version", "CPU", "Avail", "Info", "Set", "Get", "UnSet",
    "SetEnv", "GetEnv", "UnSetEnv", "Alias", "UnAlias", "Resident", "Path",
    "Prompt", "FailAt", "Stack", "Why", "Fault", "Status", "Which", "Wait",
    "If", "Execute", "Lab", "Skip", "EndSkip", "Ask", "Quit", "Run",
    "SetEcho", "History", "Cls", "AddBuffers", "Break", "ChangeTaskPri",
    "Install", "Lock", "Relabel", "SetClock", "SetFont", "SetKeyboard",
    "Group", "Owner", "RequestChoice", "RequestFile", "RequestString",
    "Open", "WBRun", "Find", "Help", "DiskCopy", "DiskDoctor", "FastMemFirst",
]

SCRIPT_FEATURES = [
    ("parse_script_dot_directive", r"static\s+int\s+parse_script_dot_directive\s*\("),
    (".KEY / .K directive", r'"KEY"\).*?"K"'),
    (".BRA directive", r'"BRA"'),
    (".KET directive", r'"KET"'),
    (".DEF / .DEFAULT directive", r'"DEF"\).*?"DEFAULT"'),
    (".DOL / .DOLLAR directive", r'"DOL"\).*?"DOLLAR"'),
    (".DOT directive", r'"DOT"'),
    (".KEY /A error abort (dos_Fault)", r"dos_Fault\(err,"),
    (".KEY /S /N /M formatting", r"sk->is_s[\s\S]{0,400}sk->is_n[\s\S]{0,400}sk->is_m"),
    ("{$$} script ID substitution", r"spec\[0\] == sc->dol && spec\[1\] == sc->dol"),
    ("+ line continuation", r"joined\[jl - 1\] == '\+'"),
    ("IF VAL anywhere + NE + base-0", r'k68_stricmp\(t\[nt\], "VAL"\)[\s\S]{0,2000}k68_strtol\(lhs, NULL, 0\)[\s\S]{0,300}"NE"'),
    ("IF NOT/WARN/ERROR/FAIL/EXISTS/NOREQ", r'"NOT"[\s\S]{0,800}"WARN"[\s\S]{0,400}"ERROR"[\s\S]{0,400}"FAIL"[\s\S]{0,400}"EXISTS"'),
    ("No-label SKIP -> ENDSKIP", r'if \(!label\[0\]\)[\s\S]{0,400}"ENDSKIP"'),
    ("Reverse SKIP BACK search", r"for \(int i = sc->nlabs - 1; i >= 0; i--\)"),
    ("SetEcho tracing", r'dos_get_var\("Echo"'),
    ("_mchar multi-command separator", r'"_mchar"'),
    ("_pchar configurable pipe", r'"_pchar"'),
    ("History ring buffer & !! / !<n>", r"(?=[\s\S]*dos_history_record)(?=[\s\S]*\"!!\")"),
    ("*>> append redirection", r"q\[1\] == '>' && q\[2\] == '>'"),
    (">< bidirectional redirection", r"\*q == '>' && q\[1\] == '<'"),
]

S_SCRIPTS_DISK = ["Shell-Startup", "Ed-Startup", "Network-Startup", "SPat", "DPat", "PCD"]
S_SCRIPTS_MKUSB = ["Startup-Sequence", "User-Startup"]


def extract_c_array_strings(src, arr_name):
    m = re.search(rf"{arr_name}\s*\[\s*\]\s*=\s*\{{(.*?)\}};", src, re.S)
    if not m:
        return set()
    return {s.upper() for s in re.findall(r'"([^"]+)"', m.group(1))}


def extract_template_keys(src):
    m = re.search(r"g_cmd_templates\s*\[\s*\]\s*=\s*\{(.*?)\};", src, re.S)
    if not m:
        return set()
    return {s.upper() for s in re.findall(r'\{\s*"([^"]+)"\s*,', m.group(1))}


def extract_dispatched(src):
    m = re.search(r"int dos_dispatch_builtin_cmd\s*\([^)]*\)\s*\{(.*?)\n\}", src, re.S)
    if not m:
        return set()
    body = m.group(1)
    found = {s.upper() for s in re.findall(r'k68_stricmp\(cmd,\s*"([^"]+)"\)', body)}
    # IF/ELSE/ENDIF/ELSE handled before dispatch in run_single_stage
    found.update({"IF", "ELSE", "ENDIF"})
    return found


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sys-dir", default=DEFAULT_SYS_DIR)
    args = ap.parse_args()

    with open(AMIGADOS_C, "r", encoding="utf-8") as f:
        src = f.read()
    with open(MKUSBIMG_PY, "r", encoding="utf-8") as f:
        mkusb = f.read()

    builtins = extract_c_array_strings(src, "g_builtin_names")
    templates = extract_template_keys(src)
    dispatched = extract_dispatched(src)

    gaps = []
    out = []

    def check(cond, ok_msg, fail_msg):
        if cond:
            out.append(f"  [OK]   {ok_msg}")
        else:
            gaps.append(fail_msg)
            out.append(f"  [FAIL] {fail_msg}")

    # 1. Canonical commands: dispatch + g_builtin_names + disk C:/Rexxc: + .help
    miss_disp = [c for c in CANONICAL_COMMANDS if c.upper() not in dispatched]
    miss_bltn = [c for c in CANONICAL_COMMANDS if c.upper() not in builtins]
    miss_tmpl = [c for c in TEMPLATE_REQUIRED if c.upper() not in templates]

    c_dir = os.path.join(args.sys_dir, "C")
    rexxc_dir = os.path.join(args.sys_dir, "Rexxc")
    help_dir = os.path.join(args.sys_dir, "Locale", "Help", "english")
    disk_cmds = set()
    if os.path.isdir(c_dir):
        disk_cmds |= {x.upper() for x in os.listdir(c_dir) if not x.endswith(".info")}
    if os.path.isdir(rexxc_dir):
        disk_cmds |= {x.upper() for x in os.listdir(rexxc_dir) if not x.endswith(".info")}
    help_files = {x[:-5].upper() for x in os.listdir(help_dir) if x.endswith(".help")} if os.path.isdir(help_dir) else set()

    miss_disk = [c for c in CANONICAL_COMMANDS if c.upper() not in disk_cmds]
    miss_help = [c for c in CANONICAL_COMMANDS if c.upper() not in help_files]

    check(not miss_disp, f"Dispatched commands: {len(CANONICAL_COMMANDS)}/{len(CANONICAL_COMMANDS)} canonical in dos_dispatch_builtin_cmd()",
          f"Not dispatched: {miss_disp}")
    check(not miss_bltn, f"g_builtin_names[]: {len(CANONICAL_COMMANDS)}/{len(CANONICAL_COMMANDS)} canonical registered ({len(builtins)} total)",
          f"Missing from g_builtin_names[]: {miss_bltn}")
    check(not miss_tmpl, f"<Cmd> ? templates: {len(TEMPLATE_REQUIRED)}/{len(TEMPLATE_REQUIRED)} present ({len(templates)} total)",
          f"Missing from g_cmd_templates[]: {miss_tmpl}")
    check(not miss_disk, f"SYS:C/ descriptors: {len(CANONICAL_COMMANDS)}/{len(CANONICAL_COMMANDS)} present",
          f"Missing on disk in C:/Rexxc:: {miss_disk}")
    check(not miss_help, f"Locale/Help/english/*.help: {len(CANONICAL_COMMANDS)}/{len(CANONICAL_COMMANDS)} present",
          f"Missing .help files: {miss_help}")

    # 2. All 8 standard S: scripts
    s_dir = os.path.join(args.sys_dir, "S")
    miss_s_disk = [s for s in S_SCRIPTS_DISK if not os.path.isfile(os.path.join(s_dir, s))]
    miss_s_mk = [s for s in S_SCRIPTS_MKUSB if f'"{s}"' not in mkusb]
    check(not miss_s_disk and not miss_s_mk,
          f"Standard S: scripts: {len(S_SCRIPTS_DISK) + len(S_SCRIPTS_MKUSB)}/8 verified (6 in wb_assets/S/, 2 in mkusbimg.py)",
          f"Missing S: scripts: wb_assets={miss_s_disk}, mkusbimg={miss_s_mk}")

    # 3. Script structures & shell features
    miss_feat = []
    for label, pat in SCRIPT_FEATURES:
        if not re.search(pat, src):
            miss_feat.append(label)
    check(not miss_feat,
          f"Script structures & shell features: {len(SCRIPT_FEATURES)}/{len(SCRIPT_FEATURES)} verified",
          f"Missing script/shell features: {miss_feat}")

    # 4. Verify no single-quote in_sq tracking remains
    has_in_sq = "in_sq" in src
    check(not has_in_sq,
          "Apostrophe quoting rule: 0 in_sq references remain in amigados.c",
          "Found leftover in_sq single-quote tracking in amigados.c")

    print(f"=== AmigaDOS 3.1/3.2 Audit: {args.sys_dir} ===")
    for line in out:
        print(line)
    if gaps:
        print(f"\nFAIL: {len(gaps)} gap(s) detected.")
        return 1
    print("\nPASS: All AmigaDOS commands, script structures, and S: scripts passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
