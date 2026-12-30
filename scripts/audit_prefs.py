#!/usr/bin/env python3
"""Audit AmigaOS 3.2 / NDK 3.2R4 SYS:Prefs/ programs and ENVARC:Sys/*.prefs IFF FORM PREF files."""
import os
import struct
import sys

STD_PREFS_APPS = [
    "ASL", "DefIcons", "Font", "IControl", "Input", "Locale", "Overscan",
    "Palette", "Pointer", "Printer", "PrinterGfx", "PrinterPS", "ReAction",
    "ScreenMode", "Serial", "Sound", "Time", "WBPattern", "Workbench",
]

# Exact canonical NDK 3.2R4 FORM PREF files: (filename, [(chunk_id, min_exact_size, exact_match)])
ENVARC_PREFS_SPEC = [
    ("font.prefs",       [(b"FONT", 156, True)]),
    ("palette.prefs",    [(b"PALT", 400, True)]),
    ("wbpattern.prefs",  [(b"PTRN", 24,  False)]),
    ("screenmode.prefs", [(b"SCRM", 28,  True)]),
    ("overscan.prefs",   [(b"OSCN", 36,  True)]),
    ("pointer.prefs",    [(b"PNTR", 32,  True)]),
    ("input.prefs",      [(b"INPT", 44,  True)]),
    ("locale.prefs",     [(b"LCLE", 860, True)]),
    ("icontrol.prefs",   [(b"ICTL", 38,  True)]),
    ("workbench.prefs",  [(b"WBNC", 50,  True), (b"WBTF", 1, False)]),
    ("printer.prefs",    [(b"PTXT", 64,  True), (b"PUNT", 56, True), (b"PDEV", 52, True), (b"PRNT", 140, False)]),
    ("printergfx.prefs", [(b"PGFX", 38,  True)]),
    ("printerps.prefs",  [(b"PSPD", 124, True)]),
    ("sound.prefs",      [(b"SOND", 284, True)]),
    ("serial.prefs",     [(b"SERL", 34,  True)]),
    ("asl.prefs",        [(b"ASL ", 26,  True)]),
    ("reaction.prefs",   [(b"RACT", 546, True)]),
]

def parse_iff_pref(path):
    raw = open(path, "rb").read()
    if len(raw) < 12:
        return None, f"too short ({len(raw)} B)"
    if raw[0:4] != b"FORM" or raw[8:12] != b"PREF":
        return None, f"not FORM PREF (hdr={raw[0:4]!r}/{raw[8:12]!r})"
    flen = struct.unpack_from(">I", raw, 4)[0]
    if flen + 8 > len(raw):
        return None, f"truncated FORM len={flen} file={len(raw)}"
    pos = 12
    end = 8 + flen
    chunks = []
    while pos + 8 <= end:
        cid = raw[pos:pos + 4]
        csz = struct.unpack_from(">I", raw, pos + 4)[0]
        pos += 8
        if pos + csz > end:
            return None, f"chunk {cid!r} truncated ({csz})"
        chunks.append((cid, raw[pos:pos + csz]))
        pos += csz + (csz & 1)
    return chunks, None

def main():
    wb_root = sys.argv[1] if len(sys.argv) > 1 else "build/linux-full/wb_assets"
    prefs_dir = os.path.join(wb_root, "Prefs")
    envarc_sys = os.path.join(prefs_dir, "Env-Archive", "Sys")
    if not os.path.isdir(prefs_dir):
        print(f"FAIL: missing {prefs_dir}")
        sys.exit(1)

    fails = 0
    # 1. Standard 19 SYS:Prefs/ apps + .info
    missing_apps = []
    for name in STD_PREFS_APPS:
        fp = os.path.join(prefs_dir, name)
        ip = fp + ".info"
        if not os.path.isfile(fp) or not os.path.isfile(ip):
            missing_apps.append(name)
    if missing_apps:
        print(f"FAIL: missing SYS:Prefs apps/icons: {missing_apps}")
        fails += 1
    else:
        print(f"PASS: All {len(STD_PREFS_APPS)} standard OS 3.2 SYS:Prefs/ apps + .info present")

    # 2. All 17 canonical ENVARC:Sys/*.prefs IFF FORM PREF + PRHD + exact m68k struct sizes
    bad_prefs = []
    for fname, reqs in ENVARC_PREFS_SPEC:
        fp = os.path.join(envarc_sys, fname)
        if not os.path.isfile(fp):
            bad_prefs.append(f"{fname}: missing")
            continue
        chunks, err = parse_iff_pref(fp)
        if err:
            bad_prefs.append(f"{fname}: {err}")
            continue
        if not chunks or chunks[0][0] != b"PRHD" or len(chunks[0][1]) != 6:
            bad_prefs.append(f"{fname}: first chunk must be 6-byte PRHD (got {chunks[0][0] if chunks else None} len={len(chunks[0][1]) if chunks else 0})")
            continue
        cmap = {}
        for cid, data in chunks:
            cmap.setdefault(cid, []).append(len(data))
        for cid, req_sz, exact in reqs:
            if cid not in cmap:
                bad_prefs.append(f"{fname}: missing chunk {cid.decode('ascii')}")
                continue
            for actual_sz in cmap[cid]:
                if exact and actual_sz != req_sz:
                    bad_prefs.append(f"{fname}: chunk {cid.decode('ascii')} size {actual_sz} != {req_sz}")
                elif not exact and actual_sz < req_sz:
                    bad_prefs.append(f"{fname}: chunk {cid.decode('ascii')} size {actual_sz} < {req_sz}")
        if fname == "font.prefs" and len(cmap.get(b"FONT", [])) < 3:
            bad_prefs.append(f"font.prefs: expected 3 FONT chunks, got {len(cmap.get(b'FONT', []))}")
        if fname == "overscan.prefs" and b"OSCN" in cmap:
            oscn_data = [d for c, d in chunks if c == b"OSCN"][0]
            magic = struct.unpack_from(">I", oscn_data, 4)[0]
            if magic != 0xFEDCBA89:
                bad_prefs.append(f"overscan.prefs: bad os_Magic 0x{magic:08X}")
        if fname == "screenmode.prefs" and b"SCRM" in cmap:
            scrm_data = [d for c, d in chunks if c == b"SCRM"][0]
            mid, w, h, d, _ = struct.unpack_from(">IHHHH", scrm_data, 16)
            if w != 1024 or h != 768 or d != 32 or mid != 0x50001300:
                bad_prefs.append(f"screenmode.prefs: unexpected default {w}x{h}x{d} 0x{mid:08X}")

    if bad_prefs:
        for bp in bad_prefs:
            print(f"FAIL: {bp}")
        fails += 1
    else:
        print(f"PASS: All {len(ENVARC_PREFS_SPEC)} canonical ENVARC:Sys/*.prefs valid (FORM PREF + 6B PRHD + exact NDK 3.2R4 sizes)")

    # 3. Verify WB 3.2 defaults in input.prefs / serial.prefs
    extra_ok = True
    inp_c, _ = parse_iff_pref(os.path.join(envarc_sys, "input.prefs"))
    if inp_c:
        inpt = [d for c, d in inp_c if c == b"INPT"][0]
        km = inpt[0:16].split(b"\x00")[0].decode("ascii", "replace")
        if km != "usa1":
            print(f"FAIL: input.prefs default keymap={km!r} != 'usa1'")
            extra_ok = False
    ser_c, _ = parse_iff_pref(os.path.join(envarc_sys, "serial.prefs"))
    if ser_c:
        serl = [d for c, d in ser_c if c == b"SERL"][0]
        baud = struct.unpack_from(">I", serl, 16)[0]
        if baud != 115200:
            print(f"FAIL: serial.prefs default baud={baud} != 115200")
            extra_ok = False
    if extra_ok:
        print("PASS: Default WB 3.2 Prefs values verified (1024x768x32 0x50001300, usa1, 115200 baud)")
    else:
        fails += 1

    print(f"[PREFS AUDIT] {0 if fails else 'PASS' if not fails else 'FAIL'} ({fails} failures)" if fails else "[PREFS AUDIT] 3/3 checks PASS")
    sys.exit(1 if fails else 0)

if __name__ == "__main__":
    main()
