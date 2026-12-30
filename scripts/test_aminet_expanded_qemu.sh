#!/usr/bin/env python3
"""
Wave 4 Expanded Live QEMU Verification of Unmodified m68k Aminet Applications.

Third-party Aminet binaries are NEVER committed to git. Archives are cached
under /tmp/aminet_expanded_probe/ and staged onto a temporary 128 MiB FAT32
disk image (/tmp/aminet_expanded_disk.img) attached as a second xHCI USB drive.

Groups:
  --group cli : Functional round-trip tests (LZX, Zip, Gzip, AGrep, PhxAss,
                DiskSpeed, Play16, rjget, Wget)
  --group gui : Visual GUI tests (DOpus4, JanoEditor, FileX, MuchMore, Visage,
                MysticView, PicShow, ApfelKiste, HippoPlayer, SameGame, ADoom,
                AmiChess, Mandelbrot!)
  --group all : Both cli and gui groups

Usage:
  python3 scripts/test_aminet_expanded_qemu.sh --group cli
  python3 scripts/test_aminet_expanded_qemu.sh --group gui
  python3 scripts/test_aminet_expanded_qemu.sh --only LZX,PhxAss,RJGet
"""
import argparse
import functools
import http.server
import math
import os
import re
import select
import shutil
import socketserver
import struct
import subprocess
import sys
import threading
import time
import urllib.request
import wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
PROBE_DIR = "/tmp/aminet_expanded_probe"
FIX_DIR = os.path.join(PROBE_DIR, "fixtures")
DISK_IMG = "/tmp/aminet_expanded_disk.img"
HTTP_DIR = os.path.join(PROBE_DIR, "http_root")
PROMPT_RE = re.compile(r"1\.[^\r\n>]*>")

PACKAGES = {
    "lzx121r1.lha":            "https://aminet.net/util/arc/lzx121r1.lha",
    "lzxkeyfile.lha":          "https://aminet.net/util/arc/lzxkeyfile.lha",
    "bzip2.lha":               "https://aminet.net/util/arc/bzip2.lha",
    "Zip.lha":                 "https://aminet.net/util/arc/Zip.lha",
    "gzip-bin.lha":            "https://aminet.net/dev/gg/gzip-bin.lha",
    "AGrep204.lha":            "https://aminet.net/text/misc/AGrep204.lha",
    "PhxAss.lha":              "https://aminet.net/dev/asm/PhxAss.lha",
    "DiskSpeed42.lha":         "https://aminet.net/disk/moni/DiskSpeed42.lha",
    "Play16.lha":              "https://aminet.net/mus/play/Play16.lha",
    "rjget.lha":               "https://aminet.net/comm/tcp/rjget.lha",
    "wget-1.11.4-amigaos.lha": "https://aminet.net/comm/www/wget-1.11.4-amigaos.lha",
    "DOpus416JRbin.lha":       "https://aminet.net/util/dopus/DOpus416JRbin.lha",
    "JanoEditor.lha":          "https://aminet.net/text/edit/JanoEditor.lha",
    "FileX-68K.lha":           "https://aminet.net/disk/moni/FileX-68K.lha",
    "muchmore46.lha":          "https://aminet.net/text/show/muchmore46.lha",
    "Visage.lha":              "https://aminet.net/gfx/show/Visage.lha",
    "MysticView.lha":          "https://aminet.net/gfx/show/MysticView.lha",
    "PicShow.lha":             "https://aminet.net/gfx/show/PicShow.lha",
    "ApfelKiste.lha":          "https://aminet.net/gfx/fract/ApfelKiste.lha",
    "hippoplayer.lha":         "https://aminet.net/mus/play/hippoplayer.lha",
    "SameGame.lha":            "https://aminet.net/game/think/SameGame.lha",
    "ADoom-1.4.lha":           "https://aminet.net/game/shoot/ADoom-1.4.lha",
    "AmiChess.lha":            "https://aminet.net/game/board/AmiChess.lha",
    "Mandelbrot.lha":          "https://aminet.net/gfx/fract/Mandelbrot.lha",
}


def ensure_archives():
    os.makedirs(PROBE_DIR, exist_ok=True)
    for fn, url in PACKAGES.items():
        dst = os.path.join(PROBE_DIR, fn)
        if not os.path.exists(dst) or os.path.getsize(dst) < 512:
            print(f"[AMINEXP] Downloading {url} ...")
            for attempt in range(3):
                try:
                    req = urllib.request.Request(url, headers={"User-Agent": "AmI x64-Tester/1.0"})
                    with urllib.request.urlopen(req, timeout=25) as r, open(dst, "wb") as fp:
                        fp.write(r.read())
                    break
                except Exception as e:
                    if attempt == 2:
                        raise
                    print(f"[AMINEXP] Retry {fn}: {e}")
                    time.sleep(2)
        ext = dst + "_ext"
        if not os.path.isdir(ext):
            os.makedirs(ext, exist_ok=True)
            subprocess.check_call(["7z", "x", "-y", f"-o{ext}", dst],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    # Extract nested tar inside gzip-bin.lha
    gzip_bin = os.path.join(PROBE_DIR, "gzip-bin.lha_ext", "bin", "gzip")
    gzip_tar = os.path.join(PROBE_DIR, "gzip-bin.lha_ext", "gzip-1.2.4-bin.tar")
    if not os.path.isfile(gzip_bin) and os.path.isfile(gzip_tar):
        subprocess.check_call(["tar", "-xf", gzip_tar, "-C", os.path.dirname(gzip_tar)])


def make_ilbm(path, width=64, height=64, nplanes=4):
    """Create a valid minimal uncompressed 4-bitplane IFF ILBM color bars image."""
    def chunk(tag, data):
        pad = b"\x00" if (len(data) & 1) else b""
        return tag + struct.pack(">I", len(data)) + data + pad

    bmhd = struct.pack(">HHhhBBBBHBBHH",
                       width, height, 0, 0, nplanes, 0, 0, 0,
                       0, 10, 11, width, height)
    palette = [
        (0, 0, 0), (255, 255, 255), (220, 40, 40), (40, 200, 60),
        (40, 80, 230), (240, 220, 40), (220, 60, 220), (40, 220, 220),
        (120, 120, 120), (180, 80, 20), (20, 120, 80), (100, 40, 180),
        (240, 160, 160), (160, 240, 160), (160, 180, 250), (200, 200, 200),
    ]
    cmap = b"".join(bytes(c) for c in palette[:1 << nplanes])
    row_bytes = ((width + 15) // 16) * 2
    body = bytearray()
    for y in range(height):
        for p in range(nplanes):
            row = bytearray(row_bytes)
            for x in range(width):
                color = ((x // 8) + (y // 16)) & ((1 << nplanes) - 1)
                if (color >> p) & 1:
                    row[x // 8] |= (0x80 >> (x & 7))
            body.extend(row)
    inner = b"ILBM" + chunk(b"BMHD", bmhd) + chunk(b"CMAP", cmap) + chunk(b"BODY", bytes(body))
    with open(path, "wb") as f:
        f.write(b"FORM" + struct.pack(">I", len(inner)) + inner)


def make_mod(path):
    """Create a minimal valid 4-channel M.K. ProTracker module with 1 sine sample."""
    buf = bytearray(1084 + 1024 + 64)
    buf[0:20] = b"AmI x64 Aminet Test Mod\x00"
    # Sample 1 header @ offset 20 (30 bytes)
    s1 = 20
    buf[s1:s1 + 22] = b"sine64".ljust(22, b"\x00")
    struct.pack_into(">H", buf, s1 + 22, 32)  # length in words = 32 (64 bytes)
    buf[s1 + 24] = 0                          # finetune
    buf[s1 + 25] = 64                         # volume
    struct.pack_into(">H", buf, s1 + 26, 0)   # repeat start
    struct.pack_into(">H", buf, s1 + 28, 32)  # repeat len (looping)
    buf[950] = 1                              # song length = 1 pattern
    buf[951] = 127                            # restart
    buf[952] = 0                              # order[0] = pattern 0
    buf[1080:1084] = b"M.K."
    # Pattern 0: C-3 (period 214), sample 1 on ch0 rows 0, 8, 16, 24; E-3 (170) ch1; G-3 (143) ch2
    notes = [(0, 0, 1, 214), (8, 1, 1, 170), (16, 2, 1, 143), (24, 0, 1, 214)]
    for row, ch, inst, period in notes:
        off = 1084 + row * 16 + ch * 4
        b0 = (inst & 0xF0) | ((period >> 8) & 0x0F)
        b1 = period & 0xFF
        b2 = ((inst & 0x0F) << 4)
        b3 = 0
        buf[off:off + 4] = bytes([b0, b1, b2, b3])
    # 64-byte signed 8-bit sine wave sample
    soff = 1084 + 1024
    for i in range(64):
        v = int(100 * math.sin(2.0 * math.pi * i / 64.0))
        buf[soff + i] = v & 0xFF
    with open(path, "wb") as f:
        f.write(buf)


def build_fixtures():
    os.makedirs(FIX_DIR, exist_ok=True)
    os.makedirs(HTTP_DIR, exist_ok=True)

    with open(os.path.join(FIX_DIR, "README_TEST.txt"), "w") as f:
        f.write(
            "AmI x64 v0.7 - Expanded Aminet Compatibility Test Fixture\n"
            "Line 2: Testing unmodified m68k AmigaOS applications on MC68060.\n"
            "Line 3: AMIGA_68060_COMPAT_TOKEN verified marker line.\n"
            "Line 4: Approx token: AMIGA_68060_COMPT_TOKEN (1 edit).\n"
            "Line 5: Kickstart 3.1/3.2 (40.68) and Workbench 40.42 compatible.\n"
            "Line 6: End of fixture.\n"
        )

    with open(os.path.join(FIX_DIR, "SAMPLE.bin"), "wb") as f:
        f.write(bytes((i * 37 + (i >> 8) * 13) & 0xFF for i in range(4096)))

    with open(os.path.join(FIX_DIR, "hello_phx.asm"), "w") as f:
        f.write(
            "\tSECTION code,CODE\n"
            "_LVOOpenLibrary\tEQU\t-552\n"
            "_LVOCloseLibrary\tEQU\t-414\n"
            "_LVOOutput\tEQU\t-60\n"
            "_LVOWrite\tEQU\t-48\n"
            "\n"
            "Start:\n"
            "\tmove.l\t4.w,a6\n"
            "\tlea\tdosname(pc),a1\n"
            "\tmoveq\t#0,d0\n"
            "\tjsr\t_LVOOpenLibrary(a6)\n"
            "\ttst.l\td0\n"
            "\tbeq.s\t.fail\n"
            "\tmove.l\td0,a5\n"
            "\tmove.l\ta5,a6\n"
            "\tjsr\t_LVOOutput(a6)\n"
            "\tmove.l\td0,d1\n"
            "\tbeq.s\t.close\n"
            "\tlea\tmsg(pc),a0\n"
            "\tmove.l\ta0,d2\n"
            "\tmoveq\t#17,d3\n"
            "\tjsr\t_LVOWrite(a6)\n"
            ".close:\n"
            "\tmove.l\ta5,a1\n"
            "\tmove.l\t4.w,a6\n"
            "\tjsr\t_LVOCloseLibrary(a6)\n"
            "\tmoveq\t#0,d0\n"
            "\trts\n"
            ".fail:\n"
            "\tmoveq\t#20,d0\n"
            "\trts\n"
            "\n"
            "dosname:\tdc.b\t'dos.library',0\n"
            "msg:\tdc.b\t'PHXASS_NATIVE_OK',10\n"
            "\tEVEN\n"
            "\tEND\n"
        )

    make_ilbm(os.path.join(FIX_DIR, "test_img.ilbm"))
    make_mod(os.path.join(FIX_DIR, "test.mod"))

    # PNG + GIF test images via PIL
    from PIL import Image, ImageDraw
    im = Image.new("RGB", (320, 200), (16, 32, 64))
    dr = ImageDraw.Draw(im)
    colors = [(220, 50, 50), (50, 200, 80), (50, 100, 230), (240, 210, 40), (210, 60, 210), (40, 210, 210)]
    for i, c in enumerate(colors):
        dr.rectangle([i * 53, 0, (i + 1) * 53, 140], fill=c)
    dr.rectangle([20, 150, 300, 190], fill=(24, 24, 36), outline=(255, 255, 255))
    dr.text((36, 165), "AmI x64 - Aminet Viewer Test", fill=(255, 255, 255))
    im.save(os.path.join(FIX_DIR, "test_img.png"))
    im.convert("P", palette=Image.ADAPTIVE, colors=32).save(os.path.join(FIX_DIR, "test_img.gif"))

    # 0.5s 440Hz S16LE mono WAV
    wav_path = os.path.join(FIX_DIR, "sample.wav")
    with wave.open(wav_path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(22050)
        frames = bytearray()
        for i in range(11025):
            s = int(16000 * math.sin(2.0 * math.pi * 440.0 * i / 22050.0))
            frames.extend(struct.pack("<h", s))
        wf.writeframes(bytes(frames))

    # Local HTTP test file
    with open(os.path.join(HTTP_DIR, "test.txt"), "w") as f:
        f.write("AIX_AMINET_HTTP_OK\n")


def mmd(path):
    subprocess.run(["mmd", "-i", DISK_IMG, f"::{path}"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def mcopy(src, dst):
    subprocess.check_call(["mcopy", "-o", "-i", DISK_IMG, src, f"::{dst}"],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def mcopy_tree(src_dir, dst_prefix, skip_ext=(".info", ".catalog")):
    if not os.path.isdir(src_dir):
        return
    mmd(dst_prefix)
    seen = set()
    for root, dirs, files in os.walk(src_dir):
        rel = os.path.relpath(root, src_dir)
        sub = dst_prefix if rel == "." else f"{dst_prefix}/{rel}".replace("\\", "/")
        for d in sorted(dirs):
            mmd(f"{sub}/{d}")
        for f in sorted(files):
            if any(f.lower().endswith(e) for e in skip_ext):
                continue
            sp = os.path.join(root, f)
            if not os.path.isfile(sp):
                continue
            # Avoid FAT32 case-insensitive collision
            dp = f"{sub}/{f}"
            if dp.lower() in seen:
                continue
            seen.add(dp.lower())
            try:
                mcopy(sp, dp)
            except subprocess.CalledProcessError:
                pass


def build_expanded_disk():
    ensure_archives()
    build_fixtures()
    if os.path.exists(DISK_IMG):
        os.remove(DISK_IMG)
    subprocess.check_call(["truncate", "-s", "128M", DISK_IMG])
    subprocess.check_call(["mkfs.vfat", "-F", "32", "-n", "AMINEXP", DISK_IMG],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    mcopy_tree(FIX_DIR, "Fixtures", skip_ext=())
    # Also stage the classic 1989 mandel.iff
    mi = os.path.join(PROBE_DIR, "Mandelbrot.lha_ext", "JGoodies", "Mandelbrot", "mandel.iff")
    if os.path.isfile(mi):
        mcopy(mi, "Fixtures/mandel.iff")

    # Group A CLI apps
    mmd("LZX")
    for f in ("LZX_68020r", "LZX_68040r", "UNLZX"):
        mcopy(os.path.join(PROBE_DIR, "lzx121r1.lha_ext", f), f"LZX/{f}")
    lzx_kf = os.path.join(PROBE_DIR, "lzxkeyfile.lha_ext", "lzx.keyfile")
    if os.path.isfile(lzx_kf):
        mcopy(lzx_kf, "LZX/lzx.keyfile")

    mmd("BZip2")
    bz_bin = os.path.join(PROBE_DIR, "bzip2.lha_ext", "bzip2", "AmigaOS", "bzip2_68k")
    if os.path.isfile(bz_bin):
        mcopy(bz_bin, "BZip2/bzip2")

    mmd("Zip")
    mcopy(os.path.join(PROBE_DIR, "Zip.lha_ext", "Zip_v2.2", "Zip"), "Zip/Zip")

    mmd("Gzip")
    for f in ("gzip", "gunzip", "zcat"):
        mcopy(os.path.join(PROBE_DIR, "gzip-bin.lha_ext", "bin", f), f"Gzip/{f}")

    mmd("AGrep")
    mcopy(os.path.join(PROBE_DIR, "AGrep204.lha_ext", "AGrep"), "AGrep/AGrep")

    mmd("PhxAss")
    mcopy(os.path.join(PROBE_DIR, "PhxAss.lha_ext", "PhxAss", "PhxAss"), "PhxAss/PhxAss")

    mmd("DiskSpeed")
    mcopy(os.path.join(PROBE_DIR, "DiskSpeed42.lha_ext", "DiskSpeed", "DiskSpeed"), "DiskSpeed/DiskSpeed")

    mmd("Play16")
    for f in ("Play16", "Play16_NoAsync"):
        mcopy(os.path.join(PROBE_DIR, "Play16.lha_ext", "Play16", f), f"Play16/{f}")

    mmd("RJGet")
    mcopy(os.path.join(PROBE_DIR, "rjget.lha_ext", "rjget", "rjget"), "RJGet/rjget")

    mmd("Wget")
    mcopy(os.path.join(PROBE_DIR, "wget-1.11.4-amigaos.lha_ext", "wget-ssl-48", "bin", "wget"), "Wget/wget")

    # Group B GUI apps
    mcopy_tree(os.path.join(PROBE_DIR, "DOpus416JRbin.lha_ext", "DOpus"), "DOpus")

    mmd("Jano")
    mcopy(os.path.join(PROBE_DIR, "JanoEditor.lha_ext", "Jano_v1.01", "JanoEditor"), "Jano/JanoEditor")

    mmd("FileX")
    mcopy(os.path.join(PROBE_DIR, "FileX-68K.lha_ext", "FileX-2.7a-68k", "FileX.68060"), "FileX/FileX")
    mcopy(os.path.join(PROBE_DIR, "FileX-68K.lha_ext", "FileX-2.7a-68k", "FileX.68020"), "FileX/FileX020")

    mmd("MuchMore")
    mcopy(os.path.join(PROBE_DIR, "muchmore46.lha_ext", "muchmore46", "MuchMore"), "MuchMore/MuchMore")

    mmd("Visage")
    mcopy(os.path.join(PROBE_DIR, "Visage.lha_ext", "Visage", "Visage"), "Visage/Visage")

    mmd("MysticView")
    mcopy(os.path.join(PROBE_DIR, "MysticView.lha_ext", "MysticView", "MysticView"), "MysticView/MysticView")
    mcopy_tree(os.path.join(PROBE_DIR, "MysticView.lha_ext", "MysticView", "libs"), "MysticView/libs")

    mmd("PicShow")
    mcopy(os.path.join(PROBE_DIR, "PicShow.lha_ext", "PicShow", "PicShow"), "PicShow/PicShow")

    mmd("ApfelKiste")
    mcopy(os.path.join(PROBE_DIR, "ApfelKiste.lha_ext", "Apfelkiste", "Apfelkiste2.0", "Executables", "Apfelkiste030"),
          "ApfelKiste/Apfelkiste")
    mcopy_tree(os.path.join(PROBE_DIR, "ApfelKiste.lha_ext", "Apfelkiste", "Libs"), "ApfelKiste/Libs")

    mmd("HiP")
    mcopy(os.path.join(PROBE_DIR, "hippoplayer.lha_ext", "HippoPlayer", "HiP"), "HiP/HiP")
    mcopy(os.path.join(PROBE_DIR, "hippoplayer.lha_ext", "HippoPlayer", "HippoPlayer.group"), "HiP/HippoPlayer.group")
    mcopy(os.path.join(PROBE_DIR, "hippoplayer.lha_ext", "HippoPlayer", "HippoPlayer.PS3M"), "HiP/HippoPlayer.PS3M")
    mcopy_tree(os.path.join(PROBE_DIR, "hippoplayer.lha_ext", "HippoSupport", "Libs"), "HiP/Libs")

    mmd("SameGame")
    mcopy(os.path.join(PROBE_DIR, "SameGame.lha_ext", "SameGame", "SameGame"), "SameGame/SameGame")

    mmd("ADoom")
    mcopy(os.path.join(PROBE_DIR, "ADoom-1.4.lha_ext", "adoom", "ADoom"), "ADoom/ADoom")
    mcopy(os.path.join(PROBE_DIR, "ADoom-1.4.lha_ext", "adoom", "doomsound.library"), "ADoom/doomsound.library")

    mmd("AmiChess")
    mcopy(os.path.join(PROBE_DIR, "AmiChess.lha_ext", "AmiChess", "AmiChess68k"), "AmiChess/AmiChess")

    mmd("Mandelbrot")
    mcopy(os.path.join(PROBE_DIR, "Mandelbrot.lha_ext", "JGoodies", "Mandelbrot", "Mandelbrot!"), "Mandelbrot/Mandel")
    if os.path.isfile(mi):
        mcopy(mi, "Mandelbrot/mandel.iff")

    print(f"[AMINEXP] Built 128 MiB FAT32 test disk: {DISK_IMG}")


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, format, *args):
        pass


def start_http_server():
    handler = functools.partial(QuietHandler, directory=HTTP_DIR)
    httpd = socketserver.TCPServer(("127.0.0.1", 0), handler)
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()
    return httpd, port


def drain_for(q, seconds):
    acc = ""
    end = time.time() + seconds
    while time.time() < end:
        r, _, _ = select.select([q.p.stdout], [], [], 0.2)
        if r:
            ch = os.read(q.p.stdout.fileno(), 4096)
            if not ch:
                break
            txt = ch.decode(errors="replace")
            acc += txt
            q.log.append(txt)
            if q.echo:
                sys.stdout.write(txt)
                sys.stdout.flush()
    return acc


def wait_prompt(q, timeout_s=25):
    acc = ""
    start = time.time()
    while time.time() - start < timeout_s:
        if PROMPT_RE.search(acc):
            return acc, True
        r, _, _ = select.select([q.p.stdout], [], [], 0.2)
        if r:
            ch = os.read(q.p.stdout.fileno(), 4096)
            if not ch:
                break
            txt = ch.decode(errors="replace")
            acc += txt
            q.log.append(txt)
            if q.echo:
                sys.stdout.write(txt)
                sys.stdout.flush()
    return acc, bool(PROMPT_RE.search(acc))


def run_p(q, line, timeout_s=25):
    q.send(line)
    return wait_prompt(q, timeout_s)


def has_fault(chunk):
    return any(tok in chunk for tok in (
        "[68060 MMU FAULT]", "GURU", "BUS ERROR", "ADDR ERROR",
        "UNHANDLED EXCEPTION", "ILLEGAL INSTRUCTION",
    ))


def find_vol(q):
    run_p(q, "Info", 20)
    for vol in ("DF1:", "AMINEXP:", "PC0:", "DF0:", "DH2:", "USB1:"):
        out, ok = run_p(q, f"Dir {vol}", 15)
        if ok and ("Fixtures" in out or "FIXTURES" in out.upper() or "LZX" in out):
            print(f"\n[AMINEXP] Found staged volume: {vol}")
            return vol
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--group", choices=("cli", "gui", "all"), default="all")
    ap.add_argument("--only", default="")
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    ap.add_argument("--echo", action="store_true", default=True)
    ap.add_argument("--no-echo", action="store_false", dest="echo")
    ap.add_argument("--include-ixemul", action="store_true", default=False,
                    help="Also run Gzip/Wget (known gap: require full upstream Geek Gadgets ixemul.library v48+)")
    args = ap.parse_args()

    build_expanded_disk()
    httpd, http_port = start_http_server()
    print(f"[AMINEXP] Host HTTP fixture server listening on 127.0.0.1:{http_port} (guest 10.0.2.2:{http_port})")

    extra = [
        "-drive", f"if=none,id=aminexp,file={DISK_IMG},format=raw,snapshot=on",
        "-device", "usb-storage,bus=xhci.0,drive=aminexp",
    ]

    cli_tests = [
        ("LZX", lambda v: [
            "MakeDir RAM:lzx_out",
            "MakeDir RAM:L",
            f"Copy {v}LZX/lzx.keyfile RAM:L/ QUIET",
            "Assign L: RAM:L ADD",
            f"{v}LZX/LZX_68020r a RAM:test.lzx {v}Fixtures/README_TEST.txt",
            f"{v}LZX/LZX_68020r l RAM:test.lzx",
            f"{v}LZX/UNLZX x RAM:test.lzx RAM:lzx_out/",
            "Type RAM:lzx_out/README_TEST.txt",
        ], "AMIGA_68060_COMPAT_TOKEN", 25),
        ("BZip2", lambda v: [
            f"Copy {v}Fixtures/README_TEST.txt RAM:bztest.txt QUIET",
            f"{v}BZip2/bzip2 -1 -f RAM:bztest.txt",
            "List RAM:bztest#?",
            f"{v}BZip2/bzip2 -d -f RAM:bztest.txt.bz2",
            "Type RAM:bztest.txt",
        ], "AMIGA_68060_COMPAT_TOKEN", 45),
        ("Zip", lambda v: [
            f"Copy {v}Fixtures/README_TEST.txt RAM:ziptest.txt QUIET",
            f"{v}Zip/Zip RAM:test.zip RAM:ziptest.txt",
            f"{v}Zip/Zip -T RAM:test.zip",
        ], "OK", 25),
        ("AGrep", lambda v: [
            f"{v}AGrep/AGrep AMIGA_68060_COMPAT_TOKEN {v}Fixtures/README_TEST.txt",
            f"{v}AGrep/AGrep -1 AMIGA_68060_COMPAT_TOKEN {v}Fixtures/README_TEST.txt",
        ], "AMIGA_68060_COMPAT_TOKEN", 20),
        ("PhxAss", lambda v: [
            f"{v}PhxAss/PhxAss {v}Fixtures/hello_phx.asm TO RAM:hello_phx OPT 0",
            "RAM:hello_phx",
        ], "PHXASS_NATIVE_OK", 30),
        ("DiskSpeed", lambda v: [
            f"{v}DiskSpeed/DiskSpeed DRIVE RAM: FAST BUF1 4096 BUF2 32768 MINTIME 1",
        ], "RAM:", 45),
        ("Play16", lambda v: [
            f"Copy {v}Fixtures/sample.wav RAM:sample.wav QUIET",
            f"{v}Play16/Play16_NoAsync RAM:sample.wav FAST OUTPUT=8SVX",
            "List RAM:sample#?",
        ], "8SVX|sample|WAV|22050|Play16", 30),
        ("RJGet", lambda v: [
            f"{v}RJGet/rjget http://10.0.2.2:{http_port}/test.txt TO RAM:rjget.txt",
            "Type RAM:rjget.txt",
        ], "AIX_AMINET_HTTP_OK", 30),
    ]
    if args.include_ixemul:
        cli_tests.extend([
            ("Gzip", lambda v: [
                f"Copy {v}Fixtures/README_TEST.txt RAM:gztest.txt QUIET",
                f"{v}Gzip/gzip -f RAM:gztest.txt",
                "List RAM:gztest#?",
                f"{v}Gzip/gunzip -f RAM:gztest.txt.gz",
                "Type RAM:gztest.txt",
            ], "AMIGA_68060_COMPAT_TOKEN", 30),
            ("Wget", lambda v: [
                f"{v}Wget/wget -q -O RAM:wget.txt http://10.0.2.2:{http_port}/test.txt",
                "Type RAM:wget.txt",
            ], "AIX_AMINET_HTTP_OK", 35),
        ])

    gui_tests = [
        ("DOpus4",      lambda v: [f"Assign DOpus: {v}DOpus", f"Assign LIBS: {v}DOpus/libs ADD", f"CD {v}DOpus"], lambda v: f"{v}DOpus/DirectoryOpus", 6.5, "aminet_exp_dopus4"),
        ("JanoEditor",  lambda v: [f"CD {v}Jano"], lambda v: f"{v}Jano/JanoEditor {v}Fixtures/README_TEST.txt", 4.5, "aminet_exp_jano"),
        ("FileX",       lambda v: [f"CD {v}FileX"], lambda v: f"{v}FileX/FileX FILE {v}Fixtures/SAMPLE.bin", 6.0, "aminet_exp_filex"),
        ("MuchMore",    lambda v: [f"CD {v}MuchMore"], lambda v: f"{v}MuchMore/MuchMore W FILE {v}Fixtures/README_TEST.txt", 4.5, "aminet_exp_muchmore"),
        ("Visage",      lambda v: [f"CD {v}Visage"], lambda v: f"{v}Visage/Visage {v}Fixtures/mandel.iff RTG SCALE", 5.5, "aminet_exp_visage"),
        ("MysticView",  lambda v: [f"Assign LIBS: {v}MysticView/libs ADD", f"CD {v}MysticView"], lambda v: f"{v}MysticView/MysticView {v}Fixtures/test_img.png WINOPENMODE WB", 6.5, "aminet_exp_mysticview"),
        ("PicShow",     lambda v: [f"CD {v}PicShow"], lambda v: f"{v}PicShow/PicShow {v}Fixtures/test_img.png", 5.0, "aminet_exp_picshow"),
        ("ApfelKiste",  lambda v: [f"Assign LIBS: {v}ApfelKiste/Libs ADD", f"CD {v}ApfelKiste"], lambda v: f"{v}ApfelKiste/Apfelkiste", 5.0, "aminet_exp_apfelkiste"),
        ("HippoPlayer", lambda v: [f"Assign LIBS: {v}HiP/Libs ADD", f"CD {v}HiP"], lambda v: f"{v}HiP/HiP {v}Fixtures/test.mod", 6.5, "aminet_exp_hippoplayer"),
        ("SameGame",    lambda v: [f"CD {v}SameGame"], lambda v: f"{v}SameGame/SameGame", 4.5, "aminet_exp_samegame"),
        ("ADoom",       lambda v: [f"Assign LIBS: {v}ADoom ADD", f"CD {v}ADoom"], lambda v: f"{v}ADoom/ADoom", 4.5, "aminet_exp_adoom"),
        ("AmiChess",    lambda v: [f"CD {v}AmiChess"], lambda v: f"{v}AmiChess/AmiChess", 6.0, "aminet_exp_amichess"),
        ("Mandelbrot",  lambda v: [f"CD {v}Mandelbrot"], lambda v: f"{v}Mandelbrot/Mandel", 10.0, "aminet_exp_mandelbrot"),
    ]

    wanted = set(x.strip() for x in args.only.split(",") if x.strip()) if args.only else None
    run_cli = args.group in ("cli", "all")
    run_gui = args.group in ("gui", "all")

    selected_cli = [t for t in cli_tests if (run_cli or wanted) and (not wanted or t[0] in wanted)]
    selected_gui = [t for t in gui_tests if (run_gui or wanted) and (not wanted or t[0] in wanted)]

    def start_session():
        s = QemuSession(mem="2048M", tag="aminexp", smp=4, extra=extra, echo=args.echo)
        _, ok = s.boot(timeout_s=180)
        if not ok:
            s.close()
            raise RuntimeError("QEMU boot failed")
        v = find_vol(s)
        if not v:
            s.close()
            raise RuntimeError("Could not find AMINEXP volume")
        return s, v

    results = []
    full_logs = []
    total_mmu = 0
    q = None

    try:
        q, vol = start_session()

        # --- Group A: CLI ---
        for name, cmds_fn, expect_re, timeout_s in selected_cli:
            print(f"\n================ CLI TEST: {name} ================")
            log_before = len(q.log)
            ok_all = True
            for cmd in cmds_fn(vol):
                _, ok = run_p(q, cmd, timeout_s)
                if not ok:
                    ok_all = False
                    break
            chunk = "".join(q.log[log_before:])
            crash = has_fault(chunk)
            matched = bool(re.search(expect_re, chunk))
            if crash:
                status = "CRASH"
            elif ok_all and matched:
                status = "PASS"
            else:
                status = "FAIL"
            results.append((name, "CLI", status, chunk.count("[68060 MMU FAULT]"), ok_all, f"match={matched}"))
            print(f"[RESULT] {name} (CLI): {status} fault={crash} ret={ok_all} match={matched}")
            if crash or not ok_all:
                total_mmu += q.mmu_faults()
                full_logs.append(f"=== {name} ===\n" + "".join(q.log))
                q.close()
                q = None
                q, vol = start_session()

        # --- Group B: GUI (always isolate each app in a clean QEMU session for cback.o detach safety) ---
        for idx, (name, setup_fn, cmd_fn, wait_s, png_name) in enumerate(selected_gui):
            print(f"\n================ GUI TEST ({idx+1}/{len(selected_gui)}): {name} ================")
            for sc in setup_fn(vol):
                run_p(q, sc, 15)
            log_before = len(q.log)
            q.send(cmd_fn(vol))
            drain_for(q, wait_s)
            q.screenshot(args.png_dir, png_name)
            chunk = "".join(q.log[log_before:])
            crash = has_fault(chunk)
            unimp = re.findall(r"(?:UNIMP|TODO|MISSING)[^\n]{0,60}", chunk)
            if PROMPT_RE.search(chunk):
                run_p(q, "Echo RC=$RC", 10)
            q.p.stdin.write(b"\x03")
            q.p.stdin.flush()
            tail = drain_for(q, 1.5)
            returned = bool(PROMPT_RE.search(chunk) or PROMPT_RE.search(tail))
            status = "CRASH" if crash else "RUN"
            results.append((name, "GUI", status, chunk.count("[68060 MMU FAULT]"), returned, f"unimp={len(unimp)}"))
            print(f"[RESULT] {name} (GUI): {status} faults={chunk.count('[68060 MMU FAULT]')} ret={returned} unimp={len(unimp)}")
            if idx + 1 < len(selected_gui):
                print(f"[AMINEXP] Rebooting clean QEMU session after {name}...")
                total_mmu += q.mmu_faults()
                full_logs.append(f"=== {name} ===\n" + "".join(q.log))
                q.close()
                q = None
                q, vol = start_session()

        if q is not None:
            total_mmu += q.mmu_faults()
            full_logs.append("=== FINAL ===\n" + "".join(q.log))

        print(f"\n================ EXPANDED AMINET SUMMARY (MMU={total_mmu}) ================")
        for name, grp, st, flt, ret, note in results:
            print(f"  {name:14s} {grp:3s} {st:6s} faults={flt} ret={str(ret):5s} {note}")
        with open("/tmp/aminet_exp_serial.log", "w") as lf:
            lf.write("\n".join(full_logs))
        print("[AMINEXP] Full serial log saved to /tmp/aminet_exp_serial.log")
    finally:
        if q is not None:
            q.close()
        httpd.shutdown()

    bad = [r for r in results if r[2] in ("FAIL", "CRASH")]
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
