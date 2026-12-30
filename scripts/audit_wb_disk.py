#!/usr/bin/env python3
"""Audit AmigaOS 3.1/3.2 Workbench disk contents (build/linux-full/wb_assets).

Verifies canonical drawers, .info GlowIcons, fonts (10/10 bitmap + xen +
3 Intellifonts + TTF/OTF/WOFF), 39/39 ReAction/BOOPSI classes cross-checked
against g_rx_names[39] in m68k_kernel/sched/exec_core.c, datatypes,
System/Utilities/Tools/Commodities/Prefs/WBStartup headers, C: & Rexxc:
headers and matching Locale/Help/english/<Cmd>.help files, Prefs/Presets
(ILBM/8SVX/palettes), ENVARC:Sys/def_*.info + deficons.prefs, Locale
(countries, languages, FORM CTLG catalogs, AmigaGuide manuals), Libs:,
Devs:, L/ (+ FileSystem_Trans), Expansion/, Modules/, and Storage/.

Exit 0 on full PASS, non-zero listing gaps.
"""
import argparse
import os
import re
import struct
import sys


REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_SYS_DIR = os.path.join(REPO_ROOT, "build", "linux-full", "wb_assets")
EXEC_CORE_C = os.path.join(REPO_ROOT, "m68k_kernel", "sched", "exec_core.c")

CANONICAL_DRAWERS = [
    "C", "S", "L", "Libs", "Rexxc", "Expansion",
    "Fonts", "Prefs", "System", "Tools", "Utilities", "WBStartup",
    "Devs", "Storage", "Classes", "Modules", "Locale", "Samples", "Trashcan",
]

REQUIRED_SUBDRAWERS = [
    "L/FileSystem_Trans",
    "Libs/Picasso96",
    "Fonts/_Bullet", "Fonts/_TrueType", "Fonts/_OpenType",
    "Prefs/Presets", "Prefs/Presets/Backdrops", "Prefs/Presets/Pointers",
    "Prefs/Presets/Sounds", "Prefs/Presets/Palettes",
    "Prefs/Env-Archive/Sys",
    "Tools/Commodities",
    "Devs/DataTypes", "Devs/Monitors", "Devs/DOSDrivers", "Devs/Keymaps",
    "Devs/Printers", "Devs/AHI", "Devs/AudioModes", "Devs/MIDI", "Devs/Scanners",
    "Storage/Monitors", "Storage/DOSDrivers", "Storage/Keymaps",
    "Storage/Printers", "Storage/DataTypes",
    "Classes/DataTypes", "Classes/Gadgets", "Classes/Images",
    "Locale/Catalogs", "Locale/Countries", "Locale/Languages", "Locale/Help/english",
    "Samples/Web",
]

STANDARD_BITMAP_FONTS = [
    "topaz", "courier", "diamond", "emerald", "garnet",
    "helvetica", "opal", "ruby", "sapphire", "times",
]
EXTRA_BITMAP_FONTS = ["xen"]
INTELLIFONT_FAMILIES = ["CGTimes", "CGTriumvirate", "LetterGothic"]


def is_valid_info(path):
    """Validate classic DiskObject header (0xE310, version 1) and check FORM ICON if present."""
    if not os.path.isfile(path):
        return False, "missing"
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 78:
        return False, f"too small ({len(data)}B)"
    magic, ver = struct.unpack_from(">HH", data, 0)
    if magic != 0xE310 or ver != 1:
        return False, f"bad magic/ver (0x{magic:04X}/v{ver})"
    idx = data.find(b"FORM")
    if idx != -1 and idx + 12 <= len(data):
        if data[idx + 8:idx + 12] == b"ICON":
            return True, "GlowIcon"
    return True, "DiskObject"


def is_valid_app_or_cmd(path):
    """Check WBAPP=, #!AMIGACMD, Amiga Hunk (0x000003F3), or script header."""
    if not os.path.isfile(path):
        return False, "missing"
    with open(path, "rb") as f:
        head = f.read(128)
    if not head:
        return False, "empty"
    if head.startswith(b"WBAPP="):
        return True, "WBAPP"
    if head.startswith(b"#!AMIGACMD"):
        return True, "AMIGACMD"
    if len(head) >= 4 and struct.unpack_from(">I", head, 0)[0] == 0x000003F3:
        return True, "HUNK"
    if head.startswith(b".key") or head.startswith(b";"):
        return True, "SCRIPT"
    return False, f"unrecognized header {head[:24]!r}"


def is_valid_iff(path, form_type):
    if not os.path.isfile(path):
        return False, "missing"
    with open(path, "rb") as f:
        hdr = f.read(16)
    if len(hdr) < 12 or hdr[:4] != b"FORM" or hdr[8:12] != form_type:
        return False, f"not FORM {form_type.decode('ascii', 'replace')}"
    return True, f"FORM {form_type.decode('ascii')}"


def parse_g_rx_names(exec_core_path):
    """Extract g_rx_names[39] from m68k_kernel/sched/exec_core.c."""
    if not os.path.isfile(exec_core_path):
        return []
    with open(exec_core_path, "r", encoding="utf-8", errors="replace") as f:
        txt = f.read()
    m = re.search(r"static\s+const\s+char\s+\*const\s+g_rx_names\s*\[\s*\d+\s*\]\s*=\s*\{(.*?)\};", txt, re.S)
    if not m:
        return []
    return re.findall(r'"([^"]+)"', m.group(1))


def map_rx_name_to_disk_path(sys_dir, rx_name):
    """Map exec_core.c class name (lowercase) to case-preserving path under SYS:Classes/."""
    rel_parts = rx_name.split("/")
    cur = os.path.join(sys_dir, "Classes")
    for part in rel_parts:
        if not os.path.isdir(cur):
            return None
        found = None
        for entry in os.listdir(cur):
            if entry.lower() == part.lower():
                found = entry
                break
        if found is None:
            return None
        cur = os.path.join(cur, found)
    return cur if os.path.isfile(cur) else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sys-dir", default=DEFAULT_SYS_DIR)
    ap.add_argument("--exec-core", default=EXEC_CORE_C)
    args = ap.parse_args()

    sys_dir = args.sys_dir
    if not os.path.isdir(sys_dir):
        print(f"FAIL: sys-dir does not exist: {sys_dir}")
        return 1

    gaps = []
    summary = []

    def check(cond, ok_msg, fail_msg):
        if cond:
            summary.append(f"  [OK]   {ok_msg}")
        else:
            gaps.append(fail_msg)
            summary.append(f"  [FAIL] {fail_msg}")

    # 1. Canonical drawers & subdrawers + .info icons
    missing_drawers = []
    bad_drawer_icons = []
    for d in CANONICAL_DRAWERS + REQUIRED_SUBDRAWERS:
        dp = os.path.join(sys_dir, d)
        if not os.path.isdir(dp):
            missing_drawers.append(d)
            continue
        ok, why = is_valid_info(dp + ".info")
        if not ok:
            bad_drawer_icons.append(f"{d}.info ({why})")
    check(not missing_drawers, f"Canonical drawers: {len(CANONICAL_DRAWERS)} + {len(REQUIRED_SUBDRAWERS)} subdrawers present",
          f"Missing drawers: {missing_drawers}")
    check(not bad_drawer_icons, f"Drawer icons: {len(CANONICAL_DRAWERS) + len(REQUIRED_SUBDRAWERS)} valid .info files",
          f"Invalid/missing drawer .info icons: {bad_drawer_icons}")

    # 2. Fonts
    fonts_dir = os.path.join(sys_dir, "Fonts")
    missing_bm = []
    for fam in STANDARD_BITMAP_FONTS + EXTRA_BITMAP_FONTS:
        f_hdr = os.path.join(fonts_dir, fam + ".font")
        f_dir = os.path.join(fonts_dir, fam)
        if not os.path.isfile(f_hdr) or not os.path.isdir(f_dir) or not os.listdir(f_dir):
            missing_bm.append(fam)
    check(not missing_bm, f"Bitmap fonts: {len(STANDARD_BITMAP_FONTS)}/10 standard + {len(EXTRA_BITMAP_FONTS)} extra (xen) complete",
          f"Missing/empty bitmap fonts: {missing_bm}")

    missing_if = []
    for fam in INTELLIFONT_FAMILIES:
        if not (os.path.isfile(os.path.join(fonts_dir, fam + ".font")) and
                os.path.isfile(os.path.join(fonts_dir, fam + ".otag")) and
                os.path.isfile(os.path.join(fonts_dir, "_Bullet", fam + ".type"))):
            missing_if.append(fam)
    check(not missing_if, f"Intellifonts: {len(INTELLIFONT_FAMILIES)}/3 (.font + .otag + _Bullet/*.type) complete",
          f"Incomplete Intellifonts: {missing_if}")

    ttf_cnt = len([x for x in os.listdir(os.path.join(fonts_dir, "_TrueType")) if x.lower().endswith(".ttf")]) if os.path.isdir(os.path.join(fonts_dir, "_TrueType")) else 0
    ot_files = os.listdir(os.path.join(fonts_dir, "_OpenType")) if os.path.isdir(os.path.join(fonts_dir, "_OpenType")) else []
    otf_cnt = len([x for x in ot_files if x.lower().endswith(".otf")])
    woff_cnt = len([x for x in ot_files if x.lower().endswith(".woff")])
    check(ttf_cnt >= 1 and otf_cnt >= 1 and woff_cnt >= 1,
          f"Outline fonts: {ttf_cnt} TTF, {otf_cnt} OTF, {woff_cnt} WOFF",
          f"Missing outline font types: TTF={ttf_cnt}, OTF={otf_cnt}, WOFF={woff_cnt}")

    # 3. ReAction/BOOPSI classes cross-checked against g_rx_names[39]
    rx_names = parse_g_rx_names(args.exec_core)
    missing_rx = []
    for rn in rx_names:
        if map_rx_name_to_disk_path(sys_dir, rn) is None:
            missing_rx.append(rn)
    check(len(rx_names) == 39 and not missing_rx,
          f"ReAction/BOOPSI classes: {len(rx_names)}/39 match g_rx_names[39] in exec_core.c",
          f"ReAction mismatch (found {len(rx_names)} in exec_core.c), missing on disk: {missing_rx}")

    # 4. DataTypes
    dt_dir = os.path.join(sys_dir, "Classes", "DataTypes")
    dt_files = [x for x in os.listdir(dt_dir) if x.lower().endswith(".datatype")] if os.path.isdir(dt_dir) else []
    has_anim_dt = any(x.lower() == "animation.datatype" for x in dt_files)
    check(len(dt_files) >= 65 and has_anim_dt,
          f"DataTypes: {len(dt_files)} .datatype files (includes animation.datatype)",
          f"DataTypes incomplete: count={len(dt_files)} (need >=65), animation.datatype={has_anim_dt}")

    # 5. System / Utilities / Tools / Tools/Commodities / Prefs / WBStartup items
    app_dirs = ["System", "Utilities", "Tools", "Tools/Commodities", "Prefs", "WBStartup"]
    total_apps = 0
    bad_apps = []
    for ad in app_dirs:
        full_ad = os.path.join(sys_dir, ad)
        if not os.path.isdir(full_ad):
            continue
        for entry in sorted(os.listdir(full_ad)):
            if entry.endswith(".info"):
                continue
            ep = os.path.join(full_ad, entry)
            if os.path.isdir(ep):
                continue
            total_apps += 1
            ok_h, why_h = is_valid_app_or_cmd(ep)
            ok_i, why_i = is_valid_info(ep + ".info")
            if not ok_h:
                bad_apps.append(f"{ad}/{entry} header ({why_h})")
            if not ok_i:
                bad_apps.append(f"{ad}/{entry}.info ({why_i})")
    required_new_apps = [
        "System/DiskDoctor", "System/FastMemFirst",
        "Tools/HDBackup", "Tools/DiskImage",
        "Tools/Commodities/IHelp", "WBStartup/IHelp",
    ]
    missing_new_apps = [p for p in required_new_apps if not os.path.isfile(os.path.join(sys_dir, p))]
    check(not bad_apps and not missing_new_apps,
          f"WB apps/prefs/commodities: {total_apps} items verified with valid headers & .info icons",
          f"WB app gaps: bad={bad_apps}, missing_new={missing_new_apps}")

    # 6. C: and Rexxc: commands + Locale/Help/english/<Cmd>.help
    help_en = os.path.join(sys_dir, "Locale", "Help", "english")
    bad_cmds = []
    missing_helps = []
    cmd_count = 0
    for cd in ["C", "Rexxc"]:
        full_cd = os.path.join(sys_dir, cd)
        for entry in sorted(os.listdir(full_cd)):
            if entry.endswith(".info"):
                continue
            ep = os.path.join(full_cd, entry)
            if not os.path.isfile(ep):
                continue
            cmd_count += 1
            ok_h, why_h = is_valid_app_or_cmd(ep)
            if not ok_h:
                bad_cmds.append(f"{cd}/{entry} ({why_h})")
            if not os.path.isfile(os.path.join(help_en, entry + ".help")):
                missing_helps.append(f"{cd}/{entry}")
    check(not bad_cmds and not missing_helps,
          f"CLI commands: {cmd_count} C:/Rexxc: commands with valid headers & .help files",
          f"CLI command gaps: bad_headers={bad_cmds}, missing_helps={missing_helps}")

    # 7. Prefs/Presets
    bd_dir = os.path.join(sys_dir, "Prefs", "Presets", "Backdrops")
    pt_dir = os.path.join(sys_dir, "Prefs", "Presets", "Pointers")
    sd_dir = os.path.join(sys_dir, "Prefs", "Presets", "Sounds")
    pl_dir = os.path.join(sys_dir, "Prefs", "Presets", "Palettes")
    bd_files = [x for x in sorted(os.listdir(bd_dir)) if not x.endswith(".info")] if os.path.isdir(bd_dir) else []
    pt_files = [x for x in sorted(os.listdir(pt_dir)) if not x.endswith(".info")] if os.path.isdir(pt_dir) else []
    sd_files = [x for x in sorted(os.listdir(sd_dir)) if not x.endswith(".info")] if os.path.isdir(sd_dir) else []
    pl_files = [x for x in sorted(os.listdir(pl_dir)) if not x.endswith(".info")] if os.path.isdir(pl_dir) else []
    bad_presets = []
    for x in bd_files:
        ok, why = is_valid_iff(os.path.join(bd_dir, x), b"ILBM")
        if not ok:
            bad_presets.append(f"Backdrops/{x} ({why})")
    for x in pt_files:
        ok, why = is_valid_iff(os.path.join(pt_dir, x), b"ILBM")
        if not ok:
            bad_presets.append(f"Pointers/{x} ({why})")
    for x in sd_files:
        ok, why = is_valid_iff(os.path.join(sd_dir, x), b"8SVX")
        if not ok:
            bad_presets.append(f"Sounds/{x} ({why})")
    check(len(bd_files) >= 6 and len(pt_files) >= 3 and len(sd_files) >= 3 and len(pl_files) >= 4 and not bad_presets,
          f"Prefs/Presets: {len(bd_files)} ILBM backdrops, {len(pt_files)} ILBM pointers, {len(sd_files)} 8SVX sounds, {len(pl_files)} palettes",
          f"Prefs/Presets gaps: bd={len(bd_files)}, pt={len(pt_files)}, sd={len(sd_files)}, pl={len(pl_files)}, bad={bad_presets}")

    # 8. ENVARC:Sys/def_*.info + deficons.prefs
    envarc_sys = os.path.join(sys_dir, "Prefs", "Env-Archive", "Sys")
    def_infos = [x for x in os.listdir(envarc_sys) if x.startswith("def_") and x.endswith(".info")] if os.path.isdir(envarc_sys) else []
    bad_def = []
    for di in def_infos:
        ok, why = is_valid_info(os.path.join(envarc_sys, di))
        if not ok:
            bad_def.append(f"{di} ({why})")
    has_defprefs = os.path.isfile(os.path.join(envarc_sys, "deficons.prefs"))
    check(len(def_infos) >= 50 and has_defprefs and not bad_def,
          f"DefIcons: {len(def_infos)} valid def_*.info GlowIcons + deficons.prefs",
          f"DefIcons gaps: count={len(def_infos)}, deficons.prefs={has_defprefs}, bad={bad_def}")

    # 8b. ENVARC:Sys/*.prefs (17 canonical NDK 3.2R4 FORM PREF + PRHD)
    req_prefs = [
        "font.prefs", "palette.prefs", "wbpattern.prefs", "screenmode.prefs",
        "overscan.prefs", "pointer.prefs", "input.prefs", "locale.prefs",
        "icontrol.prefs", "workbench.prefs", "printer.prefs", "printergfx.prefs",
        "printerps.prefs", "sound.prefs", "serial.prefs", "asl.prefs", "reaction.prefs",
    ]
    bad_envarc_prefs = []
    for pf in req_prefs:
        pp = os.path.join(envarc_sys, pf)
        ok, why = is_valid_iff(pp, b"PREF")
        if not ok:
            bad_envarc_prefs.append(f"{pf} ({why})")
        else:
            raw = open(pp, "rb").read()
            if len(raw) < 26 or raw[12:16] != b"PRHD" or int.from_bytes(raw[16:20], "big") != 6:
                bad_envarc_prefs.append(f"{pf} (missing 6B PRHD)")
    check(not bad_envarc_prefs,
          f"ENVARC:Sys Prefs: all {len(req_prefs)} canonical FORM PREF + PRHD files valid",
          f"ENVARC:Sys Prefs gaps: {bad_envarc_prefs}")

    # 9. Locale (Countries, Languages, FORM CTLG Catalogs, AmigaGuide manuals)
    ctry_cnt = len([x for x in os.listdir(os.path.join(sys_dir, "Locale", "Countries")) if x.endswith(".country")])
    lang_cnt = len([x for x in os.listdir(os.path.join(sys_dir, "Locale", "Languages")) if x.endswith(".language")])
    cat_root = os.path.join(sys_dir, "Locale", "Catalogs")
    cat_files = []
    bad_cats = []
    for root, _, files in os.walk(cat_root):
        for fn in files:
            if fn.endswith(".catalog"):
                fp = os.path.join(root, fn)
                cat_files.append(fp)
                ok, why = is_valid_iff(fp, b"CTLG")
                if not ok:
                    bad_cats.append(f"{os.path.relpath(fp, sys_dir)} ({why})")
    guide_files = [x for x in os.listdir(help_en) if x.endswith(".guide")]
    check(ctry_cnt >= 25 and lang_cnt >= 15 and len(cat_files) >= 60 and not bad_cats and len(guide_files) >= 9,
          f"Locale: {ctry_cnt} countries, {lang_cnt} languages, {len(cat_files)} FORM CTLG catalogs, {len(guide_files)} AmigaGuide manuals",
          f"Locale gaps: countries={ctry_cnt}, languages={lang_cnt}, catalogs={len(cat_files)}, bad_cats={bad_cats}, guides={len(guide_files)}")

    # 10. Libs:, Devs:, L/, Expansion/, Modules/, Storage/
    libs_cnt = len([x for x in os.listdir(os.path.join(sys_dir, "Libs")) if x.endswith(".library")])
    devs_cnt = len([x for x in os.listdir(os.path.join(sys_dir, "Devs")) if x.endswith(".device")])
    l_entries = [x for x in os.listdir(os.path.join(sys_dir, "L")) if os.path.isfile(os.path.join(sys_dir, "L", x)) and not x.endswith(".info")]
    xlat_cnt = len([x for x in os.listdir(os.path.join(sys_dir, "L", "FileSystem_Trans")) if not x.endswith(".info")])
    exp_cnt = len([x for x in os.listdir(os.path.join(sys_dir, "Expansion")) if os.path.isfile(os.path.join(sys_dir, "Expansion", x)) and not x.endswith(".info")])
    has_mod_readme = os.path.isfile(os.path.join(sys_dir, "Modules", "README.txt"))
    stor_subs = ["Monitors", "DOSDrivers", "Keymaps", "Printers", "DataTypes"]
    stor_counts = {
        s: len([x for x in os.listdir(os.path.join(sys_dir, "Storage", s)) if os.path.isfile(os.path.join(sys_dir, "Storage", s, x)) and not x.endswith(".info")])
        for s in stor_subs
    }
    stor_empty = [s for s, c in stor_counts.items() if c == 0]

    check(libs_cnt >= 40, f"Libs: {libs_cnt} .library files", f"Libs count too low: {libs_cnt} (<40)")
    check(devs_cnt >= 12, f"Devs: {devs_cnt} .device files", f"Devs count too low: {devs_cnt} (<12)")
    check(len(l_entries) >= 13 and xlat_cnt >= 2,
          f"L: {len(l_entries)} handlers + {xlat_cnt} FileSystem_Trans tables",
          f"L gaps: handlers={len(l_entries)} (<13), FileSystem_Trans={xlat_cnt} (<2)")
    check(exp_cnt >= 4, f"Expansion: {exp_cnt} AutoConfig descriptors", f"Expansion count too low: {exp_cnt} (<4)")
    check(has_mod_readme, "Modules: README.txt present", "Modules/README.txt missing")
    check(not stor_empty, f"Storage: all 5 subdrawers populated {stor_counts}", f"Empty Storage subdrawers: {stor_empty}")

    print(f"=== Workbench Disk Audit: {sys_dir} ===")
    for line in summary:
        print(line)
    if gaps:
        print(f"\nFAIL: {len(gaps)} gap(s) detected.")
        return 1
    print("\nPASS: All AmigaOS 3.1/3.2 Workbench disk audit checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
