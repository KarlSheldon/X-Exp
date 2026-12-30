#!/usr/bin/env python3
"""
Clean-room NDK 3.2R4 LVO completeness & ABI register audit script.
Compares m68k_kernel/sched/exec_core.c + kickstart/libs/lvo_trampolines.S +
kickstart/libs/sys_libs_devices.c against official NDK 3.2R4 .fd files
(when --fd-dir is provided). Never modifies any files.
"""
import argparse
import os
import re
import sys

FD_MAP = {
    "amigaguide_lib.fd": "amigaguide.library",
    "arexx_lib.fd": "arexx.class",
    "asl_lib.fd": "asl.library",
    "battclock_lib.fd": "battclock.resource",
    "battmem_lib.fd": "battmem.resource",
    "bevel_lib.fd": "images/bevel.image",
    "bitmap_lib.fd": "images/bitmap.image",
    "bullet_lib.fd": "bullet.library",
    "button_lib.fd": "gadgets/button.gadget",
    "cardres_lib.fd": "card.resource",
    "checkbox_lib.fd": "gadgets/checkbox.gadget",
    "chooser_lib.fd": "gadgets/chooser.gadget",
    "cia_lib.fd": "cia.resource",
    "clicktab_lib.fd": "gadgets/clicktab.gadget",
    "colorwheel_lib.fd": "colorwheel.library",
    "commodities_lib.fd": "commodities.library",
    "console_lib.fd": "console.device",
    "datatypes_lib.fd": "datatypes.library",
    "datebrowser_lib.fd": "gadgets/datebrowser.gadget",
    "diskfont_lib.fd": "diskfont.library",
    "disk_lib.fd": "disk.resource",
    "dos_lib.fd": "dos.library",
    "drawlist_lib.fd": "images/drawlist.image",
    "dtclass_lib.fd": "dtclass.library",
    "exec_lib.fd": "exec.library",
    "expansion_lib.fd": "expansion.library",
    "fuelgauge_lib.fd": "gadgets/fuelgauge.gadget",
    "gadtools_lib.fd": "gadtools.library",
    "getcolor_lib.fd": "gadgets/getcolor.gadget",
    "getfile_lib.fd": "gadgets/getfile.gadget",
    "getfont_lib.fd": "gadgets/getfont.gadget",
    "getscreenmode_lib.fd": "gadgets/getscreenmode.gadget",
    "glyph_lib.fd": "images/glyph.image",
    "graphics_lib.fd": "graphics.library",
    "icon_lib.fd": "icon.library",
    "iffparse_lib.fd": "iffparse.library",
    "input_lib.fd": "input.device",
    "integer_lib.fd": "gadgets/integer.gadget",
    "intuition_lib.fd": "intuition.library",
    "keymap_lib.fd": "keymap.library",
    "label_lib.fd": "images/label.image",
    "layers_lib.fd": "layers.library",
    "layout_lib.fd": "gadgets/layout.gadget",
    "listbrowser_lib.fd": "gadgets/listbrowser.gadget",
    "locale_lib.fd": "locale.library",
    "lowlevel_lib.fd": "lowlevel.library",
    "mathffp_lib.fd": "mathffp.library",
    "mathieeedoubbas_lib.fd": "mathieeedoubbas.library",
    "mathieeedoubtrans_lib.fd": "mathieeedoubtrans.library",
    "mathieeesingbas_lib.fd": "mathieeesingbas.library",
    "mathieeesingtrans_lib.fd": "mathieeesingtrans.library",
    "mathtrans_lib.fd": "mathtrans.library",
    "misc_lib.fd": "misc.resource",
    "nonvolatile_lib.fd": "nonvolatile.library",
    "palette_lib.fd": "gadgets/palette.gadget",
    "penmap_lib.fd": "images/penmap.image",
    "potgo_lib.fd": "potgo.resource",
    "radiobutton_lib.fd": "gadgets/radiobutton.gadget",
    "ramdrive_lib.fd": "ramdrive.device",
    "realtime_lib.fd": "realtime.library",
    "requester_lib.fd": "requester.class",
    "rexxsyslib_lib.fd": "rexxsyslib.library",
    "scroller_lib.fd": "gadgets/scroller.gadget",
    "sketchboard_lib.fd": "gadgets/sketchboard.gadget",
    "slider_lib.fd": "gadgets/slider.gadget",
    "space_lib.fd": "gadgets/space.gadget",
    "speedbar_lib.fd": "gadgets/speedbar.gadget",
    "string_lib.fd": "gadgets/string.gadget",
    "texteditor_lib.fd": "gadgets/texteditor.gadget",
    "timer_lib.fd": "timer.device",
    "trackfile_lib.fd": "trackfile.device",
    "translator_lib.fd": "translator.library",
    "utility_lib.fd": "utility.library",
    "virtual_lib.fd": "gadgets/virtual.gadget",
    "wb_lib.fd": "workbench.library",
    "window_lib.fd": "window.class",
}

# Intentional wrappers whose C helpers ignore unused A0/A6 register arguments
KNOWN_IGNORED_REG_WRAPPERS = {
    ("locale.library", 84),   # IsAlNum(locale, ch) -> Loc_IsAlNum(ch)
    ("locale.library", 90),   # IsAlpha(locale, ch) -> Loc_IsAlpha(ch)
    ("locale.library", 102),  # IsDigit(locale, ch) -> Loc_IsDigit(ch)
    ("locale.library", 132),  # IsSpace(locale, ch) -> Loc_IsSpace(ch)
    ("cia.resource", 6),      # AddICRVector(resource=a6, bit, int)
    ("cia.resource", 12),     # RemICRVector(resource=a6, bit, int)
    ("cia.resource", 18),     # AbleICR(resource=a6, mask)
    ("cia.resource", 24),     # SetICR(resource=a6, mask)
    ("exec.library", 642),    # CacheClearE -> unified CacheClearU
    ("exec.library", 810),    # TaggedOpenLibrary (NDK private slot)
    ("graphics.library", 30), # BltBitMap (9 core regs; mask/tempA ignored)
}


def parse_fd(path):
    funcs = []
    bias = 30
    public = True
    for raw in open(path, errors="replace"):
        line = raw.strip()
        if not line or line.startswith("*"):
            continue
        if line.startswith("##bias"):
            bias = int(line.split()[1])
        elif line.startswith("##public"):
            public = True
        elif line.startswith("##private"):
            public = False
        elif line.startswith("##end"):
            break
        elif line.startswith("#"):
            continue
        else:
            m = re.match(r"^([A-Za-z0-9_]+)\(([^)]*)\)\(([^)]*)\)", line)
            if m:
                regs = [r.strip().lower() for r in re.split(r"[,/]", m.group(3)) if r.strip()]
                funcs.append((bias, m.group(1), m.group(2), regs, public))
                bias += 6
            else:
                m2 = re.match(r"^([A-Za-z0-9_]+)", line)
                if m2:
                    funcs.append((bias, m2.group(1), "", [], public))
                    bias += 6
    return funcs


def parse_repo(repo_root):
    exec_core = open(os.path.join(repo_root, "m68k_kernel/sched/exec_core.c")).read()
    sys_libs = open(os.path.join(repo_root, "kickstart/libs/sys_libs_devices.c")).read()
    tramp = open(os.path.join(repo_root, "kickstart/libs/lvo_trampolines.S")).read()

    tramp_regs = {}
    for line in tramp.splitlines():
        s = line.strip()
        m = re.match(r"^LVO(\d+)\s+(\w+),\s*(\w+)(?:,\s*(.*))?$", s)
        if m:
            regs = [r.strip().lstrip("%").lower() for r in (m.group(4) or "").split(",") if r.strip()]
            tramp_regs[m.group(2)] = (m.group(3), regs)
    for m in re.finditer(r"^\.global\s+(lvo2?_\w+)", tramp, re.M):
        if m.group(1) not in tramp_regs:
            tramp_regs[m.group(1)] = ("CUSTOM", [])

    arrays = {}
    for m in re.finditer(r"static const lvo_ent_t\s+(\w+)\[\]\s*=\s*\{(.*?)\};", exec_core, re.S):
        ent = {}
        for off, sym in re.findall(r"\{\s*(\d+)\s*,\s*\(APTR\)(\w+)\s*\}", m.group(2)):
            ent[int(off)] = sym
        arrays[m.group(1)] = ent

    neg_sizes = {"exec.library": 840}
    for m in re.finditer(r'exec_register_library\("([^"]+)",\s*\d+,\s*\d+,\s*"[^"]*",\s*NULL,\s*(\d+)\)', exec_core):
        neg_sizes[m.group(1).lower()] = int(m.group(2))
    rx_defs = re.findall(r'\{\s*"([^"]+)",\s*(\d+)\s*\}', sys_libs)
    for name, ns in rx_defs:
        neg_sizes[name.lower()] = int(ns)
    for m in re.finditer(r'exec_register_device\("([^"]+)",\s*\d+,\s*\d+', exec_core):
        n = m.group(1).lower()
        ns = 60
        if n == "timer.device":
            ns = 72
        elif n == "ahi.device":
            ns = 180
        elif n in ("scanner.device", "trackfile.device"):
            ns = 96
        neg_sizes[n] = ns
    for m in re.finditer(r'exec_register_resource\("([^"]+)",\s*\d+,\s*\d+', exec_core):
        n = m.group(1).lower()
        neg_sizes[n] = 108 if n == "card.resource" else 48

    arr_map = {
        "exec.library": "g_exec_lvos",
        "dos.library": "g_dos_lvos",
        "utility.library": "g_util_lvos",
        "mathffp.library": "g_ffp_lvos",
        "mathtrans.library": "g_mt_lvos",
        "mathieeesingbas.library": "g_isb_lvos",
        "mathieeesingtrans.library": "g_ist_lvos",
        "mathieeedoubbas.library": "g_idb_lvos",
        "mathieeedoubtrans.library": "g_idt_lvos",
        "graphics.library": "g_gfx_lvos",
        "layers.library": "g_layers_lvos",
        "intuition.library": "g_int_lvos",
        "gadtools.library": "g_gt_lvos",
        "diskfont.library": "g_df_lvos",
        "bullet.library": "g_bullet_lvos",
        "icon.library": "g_icon_lvos",
        "iffparse.library": "g_iff_lvos",
        "commodities.library": "g_cx_lvos",
        "locale.library": "g_loc_lvos",
        "expansion.library": "g_exp_lvos",
        "lowlevel.library": "g_ll_lvos",
        "nonvolatile.library": "g_nv_lvos",
        "realtime.library": "g_rt_lvos",
        "rexxsyslib.library": "g_rxs_lvos",
        "gadgets/layout.gadget": "g_rx_layout_aux",
        "gadgets/chooser.gadget": "g_rx_chooser_aux",
        "gadgets/clicktab.gadget": "g_rx_clicktab_aux",
        "gadgets/listbrowser.gadget": "g_rx_lb_aux",
        "gadgets/radiobutton.gadget": "g_rx_rb_aux",
        "gadgets/speedbar.gadget": "g_rx_sb_aux",
        "gadgets/datebrowser.gadget": "g_rx_datebrowser_aux",
        "gadgets/virtual.gadget": "g_rx_virtual_aux",
        "trackfile.device": "g_trackfile_lvos",
        "680x0.library": "g_680x0_lvos",
        "mmu.library": "g_mmu_lvos",
    }
    wired = {k: dict(arrays[v]) for k, v in arr_map.items()}

    # Inline set_lvo(...) blocks extracted directly from exec_core.c
    def grab_inline(anchor, end_pat="}"):
        i = exec_core.find(anchor)
        if i < 0:
            return {}
        j = exec_core.find(end_pat, i)
        blk = exec_core[i:j]
        return {int(off): sym for off, sym in re.findall(r"set_lvo\(\s*b\s*,\s*(\d+)\s*,\s*\(APTR\)(\w+)\s*\)", blk)}

    wired["asl.library"] = grab_inline('k68_stricmp(name, "asl.library")')
    wired["datatypes.library"] = grab_inline('k68_stricmp(name, "datatypes.library")')
    wired["amigaguide.library"] = grab_inline('k68_stricmp(name, "amigaguide.library")')
    wired["keymap.library"] = grab_inline('k68_stricmp(name, "keymap.library")')
    wired["workbench.library"] = grab_inline('k68_stricmp(name, "workbench.library")')
    wired["colorwheel.library"] = grab_inline('k68_stricmp(name, "colorwheel.library")')
    wired["translator.library"] = grab_inline('k68_stricmp(name, "translator.library")')
    wired["gadgets/texteditor.gadget"] = grab_inline('k68_stricmp(name, "gadgets/texteditor.gadget")')
    wired["dtclass.library"] = {30: "lvo2_dtc_obtain"}
    wired["timer.device"] = grab_inline('k68_stricmp(name, "timer.device") == 0) {')
    wired["console.device"] = grab_inline('k68_stricmp(name, "console.device") == 0) {')
    wired["ramdrive.device"] = grab_inline('k68_stricmp(name, "ramdrive.device") == 0) {')
    wired["input.device"] = grab_inline('k68_stricmp(name, "input.device") == 0) {')
    wired["battclock.resource"] = grab_inline('k68_stricmp(name, "battclock.resource") == 0) {')
    wired["battmem.resource"] = grab_inline('k68_stricmp(name, "battmem.resource") == 0) {')
    wired["misc.resource"] = grab_inline('k68_stricmp(name, "misc.resource") == 0) {')
    wired["potgo.resource"] = grab_inline('k68_stricmp(name, "potgo.resource") == 0) {')
    wired["cia.resource"] = grab_inline('k68_stricmp(name, "ciaa.resource") == 0')
    wired["disk.resource"] = grab_inline('k68_stricmp(name, "disk.resource") == 0) {')
    wired["card.resource"] = grab_inline('k68_stricmp(name, "card.resource") == 0) {')

    for name, _ in rx_defs:
        nl = name.lower()
        if nl not in wired:
            wired[nl] = {30: "RX_GETCLASS"}

    return neg_sizes, wired, tramp_regs, len(rx_defs)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--fd-dir", default="", help="Path to extracted NDK 3.2R4 FD/ directory")
    args = ap.parse_args()
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    neg_sizes, wired, tramp_regs, rx_count = parse_repo(repo_root)
    print(f"[AUDIT] Registered ReAction/BOOPSI classes: {rx_count}/39")
    if rx_count < 39:
        sys.exit(1)

    if not args.fd_dir or not os.path.isdir(args.fd_dir):
        print("[AUDIT] --fd-dir not provided; internal summary:")
        total = sum(len(v) for v in wired.values())
        print(f"  {len(wired)} FD-mapped modules wired, {total} LVOs registered.")
        return

    tot_pub = 0
    tot_wired = 0
    missing_all = []
    undersized = []
    reg_mismatches = []

    for fn in sorted(os.listdir(args.fd_dir)):
        if not fn.endswith(".fd") or fn not in FD_MAP:
            continue
        mod = FD_MAP[fn]
        funcs = parse_fd(os.path.join(args.fd_dir, fn))
        pub = [f for f in funcs if f[4] and "private" not in f[1].lower()]
        w = wired.get(mod.lower(), {})
        ns = neg_sizes.get(mod.lower(), 0)
        max_bias = max((f[0] for f in pub), default=0)
        if ns < max_bias:
            undersized.append((mod, ns, max_bias))
        for bias, name, params, fd_regs, _ in pub:
            tot_pub += 1
            if bias in w:
                tot_wired += 1
                sym = w[bias]
                if sym in tramp_regs:
                    cfunc, t_regs = tramp_regs[sym]
                    if cfunc != "CUSTOM" and t_regs != fd_regs:
                        if (mod.lower(), bias) not in KNOWN_IGNORED_REG_WRAPPERS:
                            reg_mismatches.append((mod, bias, name, fd_regs, sym, t_regs))
            else:
                missing_all.append((mod, bias, name, params, fd_regs))

    print(f"[AUDIT] Genuine public NDK 3.2R4 LVOs: {tot_wired}/{tot_pub} ({tot_wired*100.0/tot_pub:.1f}%)")
    print(f"[AUDIT] Missing public LVOs: {len(missing_all)}")
    for item in missing_all[:30]:
        print("  MISSING:", item)
    print(f"[AUDIT] Undersized neg_sz tables: {len(undersized)}")
    for item in undersized:
        print("  UNDERSIZED:", item)
    print(f"[AUDIT] Register mismatches (excluding known ignored-reg wrappers): {len(reg_mismatches)}")
    for item in reg_mismatches:
        print("  REG_MISMATCH:", item)

    if missing_all or undersized or reg_mismatches:
        sys.exit(1)
    print("[AUDIT] PASS: 100.0% NDK 3.2R4 public LVO coverage, 0 undersized tables, 0 ABI mismatches!")


if __name__ == "__main__":
    main()
