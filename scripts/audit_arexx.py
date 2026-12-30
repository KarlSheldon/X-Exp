#!/usr/bin/env python3
"""Permanent ARexx 1.15 system-wide completeness auditor for AmigaDev."""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(rel):
    with open(os.path.join(ROOT, rel), "r", encoding="utf-8", errors="replace") as f:
        return f.read()


def main():
    fails = []
    checks = 0

    def check(label, ok, detail=""):
        nonlocal checks
        checks += 1
        tag = "PASS" if ok else "FAIL"
        print(f"  [{tag}] {label}" + (f" ({detail})" if detail else ""))
        if not ok:
            fails.append(f"{label}: {detail}")

    print("=== AmigaDev ARexx 1.15 Completeness Audit ===")

    # 1. All 20 resident system ARexx ports
    rxs = read("arexx/engine/rexxsyslib.c")
    ports_c = read("arexx/engine/arexx_ports.c")
    combined_ports = rxs + "\n" + ports_c
    expected_ports = [
        "REXX", "COMMAND", "WORKBENCH", "PRINTER", "MULTIVIEW.1",
        "AMIGAGUIDE.1", "TEXTEDIT.1", "CALCULATOR.1", "PREFS", "COMMODITIES",
        "EXCHANGE", "AUDIO", "MIDI", "SCANNER", "HIGHMEM", "GDRIVE",
        "DATATYPES", "NET", "CLOCK.1", "STORAGE",
    ]
    missing_ports = [p for p in expected_ports if not re.search(rf'arexx_register_port\("{re.escape(p)}"', combined_ports)]
    check(f"Resident system ports ({len(expected_ports) - len(missing_ports)}/{len(expected_ports)})",
          not missing_ports, f"missing={missing_ports}" if missing_ports else "all 20 registered")

    # 2. All 11 POSIX ELF app ports
    elf_apps = [
        ("AMIGAWEB", "browser/amigaweb/aw_main.c"),
        ("BPIDE", "pascal/ide/bp_ide.c"),
        ("AMIGAPDF", "apps/amigawork/amigapdf/amigapdf.c"),
        ("AMIGAJSON", "apps/amigawork/amigajson/amigajson.c"),
        ("AMIGAMD", "apps/amigawork/amigamarkdown/amigamarkdown.c"),
        ("AMIWORK", "apps/amigawork/amiwork/amiwork.c"),
        ("AMITELNET", "apps/amigawork/amitelnet/main.c"),
        ("AMIGAWEBIRC", "apps/amigawork/amigawebirc/amigawebirc.c"),
        ("AMIGAFTP", "apps/amigawork/amigaftp60/src/ftp_gui.cpp"),
        ("AMIDOCK", "apps/amidock/amidock.c"),
        ("SYSSPEED", "apps/sysspeed/sysspeed.c"),
        ("AMINETSEARCH", "apps/aminetsearch/aminetsearch.c"),
        ("AIXDEV", "apps/aixdev/aixdev_main.c"),
        ("AIXASM", "apps/aixasm/aixasm_main.c"),
        ("AIXHELP", "apps/aixhelp/aixhelp.c"),
    ]
    bad_apps = []
    for port, rel in elf_apps:
        src = read(rel)
        for tok in (f'"{port}"', "amiga_rexx_port_open", "amiga_rexx_port_poll",
                    "amiga_rexx_port_reply", "amiga_rexx_port_close"):
            if tok not in src:
                bad_apps.append(f"{port}:{tok}")
    check(f"POSIX ELF app ARexx ports ({len(elf_apps)}/15)", not bad_apps,
          f"missing={bad_apps}" if bad_apps else "all 15 wired")

    # 3. All 4 ARexx function libraries (registered in rexxsyslib.c + genuine on-disk Hunk .library)
    bifs = read("arexx/engine/arexx_bifs.c")
    cmake = read("CMakeLists.txt")
    libs = [
        ("rexxsupport.library", "rexxsupport_lib.c"),
        ("rexxmathlib.library", "rexxmathlib_lib.c"),
        ("rexxdossupport.library", "rexxdossupport_lib.c"),
        ("rexxreqtools.library", "rexxreqtools_lib.c"),
    ]
    missing_libs = [
        l for l, src in libs
        if f'rx_lib_add("{l}")' not in rxs
        or f'"{l}:{src}:"' not in cmake
        or not os.path.isfile(os.path.join(ROOT, "libs", "aminet", src))
    ]
    check(f"ARexx on-disk Hunk libraries ({len(libs) - len(missing_libs)}/{len(libs)})",
          not missing_libs, f"missing={missing_libs}" if missing_libs else "all 4 registered & built as Hunk .library")

    # 4. rexxsyslib.library v36 + v45 LVOs & arexx.class
    os32 = read("kickstart/libs/os32_libs_ext.c")
    rxcls = read("kickstart/libs/reaction_classes.c")
    req_lvos = [
        (rxs, "rxs_CreateArgstring"), (rxs, "rxs_DeleteArgstring"),
        (rxs, "rxs_LengthArgstring"), (rxs, "rxs_CreateRexxMsg"),
        (rxs, "rxs_DeleteRexxMsg"), (rxs, "rxs_ClearRexxMsg"),
        (rxs, "rxs_FillRexxMsg"), (rxs, "rxs_IsRexxMsg"),
        (rxs, "rxs_LockRexxBase"), (rxs, "rxs_UnlockRexxBase"),
        (os32, "CreateRexxHostPort"), (os32, "DeleteRexxHostPort"),
        (os32, "GetRexxVarFromMsg"), (os32, "SetRexxVarFromMsg"),
        (os32, "LaunchRexxScript"), (os32, "GetRexxBufferFromMsg"),
        (rxcls, "AM_HANDLEEVENT"), (rxcls, "AM_EXECUTE"), (rxcls, "AM_FLUSH"),
    ]
    missing_lvos = [sym for txt, sym in req_lvos if sym not in txt]
    check(f"rexxsyslib v36/v45 LVOs & arexx.class ({len(req_lvos) - len(missing_lvos)}/{len(req_lvos)})",
          not missing_lvos, f"missing={missing_lvos}" if missing_lvos else "all present")

    # 5. All 11 SYS:Rexxc/ CLI commands
    dos = read("amigados/shell/amigados.c")
    cmds = ["REXXMAST", "RX", "RXC", "RXLIB", "RXSET", "TS", "TE", "HI", "TCO", "TCC", "WAITFORPORT"]
    missing_cmds = [c for c in cmds if f'"{c}"' not in dos]
    check(f"SYS:Rexxc/ CLI tools ({len(cmds) - len(missing_cmds)}/{len(cmds)})",
          not missing_cmds, f"missing={missing_cmds}" if missing_cmds else "all 11 registered")

    # 6. Workbench .rexx double-click & top-level ARexx menu
    wb = read("workbench/desktop/workbench_desktop.c")
    wb_ok = (
        '".rexx"' in wb and '".rx"' in wb
        and '(STRPTR)"ARexx"' in wb and "open_arexx_dialog" in wb
        and "else if (m == 5)" in wb
    )
    check("Workbench .rexx double-click & ARexx menu", wb_ok,
          "present" if wb_ok else "missing .rexx handler or ARexx menu")

    # 7. Staged SYS:REXX/ scripts & ARexx.guide
    mkusb = read("image/mkusbimg.py")
    wb_assets = read("image/build_wb_assets.py")
    scripts = [
        "test_ipc.rexx", "sysinfo.rexx", "theme_switch.rexx", "commodity_ctl.rexx",
        "browser_open.rexx", "helper_math.rexx", "net_diag.rexx", "amigawork_ctl.rexx",
    ]
    missing_scripts = [s for s in scripts if s not in mkusb]
    guide_ok = all(tok in wb_assets for tok in (
        "Resident System Ports (20)", "rexxdossupport.library", "rexxreqtools.library",
        "AMIGAFTP.1", "AMIGAPDF.1", "AMIGAJSON.1", "net_diag", "amigawork_ctl",
    ))
    check(f"SYS:REXX scripts ({len(scripts) - len(missing_scripts)}/{len(scripts)}) & ARexx.guide",
          not missing_scripts and guide_ok,
          f"missing_scripts={missing_scripts} guide_ok={guide_ok}")

    # 8. ARexx 1.15 language & BIF spec coverage
    eng = read("arexx/engine/arexx.c")
    spec_items = [
        (eng, 'kw_match(stmt, "ARG")', "ARG"),
        (eng, 'kw_match(stmt, "UPPER")', "UPPER"),
        (eng, 'kw_match(stmt, "ECHO")', "ECHO"),
        (eng, 'kw_match(stmt, "SHELL")', "SHELL"),
        (eng, 'kw_match(p, "FUZZ")', "NUMERIC FUZZ"),
        (eng, 'kw_match(p, "FORM")', "NUMERIC FORM"),
        (eng, 'kw_match(p, "ON") || kw_match(p, "OFF")', "CALL/SIGNAL ON/OFF"),
        (eng, 'kw_match(p, "VALUE")', "SIGNAL VALUE"),
        (eng, 'kw_match(p, "EXTERNAL") || kw_match(p, "LINEIN")', "PARSE LINEIN"),
        (eng, 'kw_match(p, "NUMERIC")', "PARSE NUMERIC"),
        (eng, 'parse_read_paren_val', "PARSE (var)"),
        (bifs, '"CONDITION"', "CONDITION()"),
        (bifs, '"CHANGESTR"', "CHANGESTR()"),
        (bifs, '"COUNTSTR"', "COUNTSTR()"),
        (bifs, '"EXTERNALS"', "EXTERNALS()"),
    ]
    missing_spec = [label for txt, tok, label in spec_items if tok not in txt]
    check(f"ARexx 1.15 language & BIF spec ({len(spec_items) - len(missing_spec)}/{len(spec_items)})",
          not missing_spec, f"missing={missing_spec}" if missing_spec else "all 15 spec items present")

    print(f"\nARexx Audit Result: {checks - len(fails)}/{checks} PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
