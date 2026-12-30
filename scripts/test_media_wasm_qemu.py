#!/usr/bin/env python3
"""Live QEMU verification for DataTypes (GIF, SVG/SVGZ, TIFF, ICO, MP3, MP4, OGG, FLAC)
and AmigaWeb native 68k WebP (static + anim), WebM (EBML + VP8), and WebAssembly (Wasm3)."""
import functools
import gzip
import http.server
import io
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)


def uleb(n):
    out = bytearray()
    while True:
        b = n & 0x7F
        n >>= 7
        if n:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)


def sec(sid, payload):
    return bytes([sid]) + uleb(len(payload)) + payload


def wasm_str(s):
    b = s.encode("utf-8")
    return uleb(len(b)) + b


def build_calc_wasm():
    """Minimal valid WebAssembly v1 module exporting:
       - add(i32, i32) -> i32
       - mul(i32, i32) -> i32
       - memory (1 page)
    """
    # Type section: type 0 = (i32, i32) -> i32
    t0 = b"\x60\x02\x7f\x7f\x01\x7f"
    types = sec(1, uleb(1) + t0)
    # Function section: func 0 -> type 0, func 1 -> type 0
    funcs = sec(3, uleb(2) + b"\x00\x00")
    # Memory section: 1 memory, min=1 page
    mems = sec(5, uleb(1) + b"\x00\x01")
    # Export section: add, mul, memory
    exps = sec(
        7,
        uleb(3)
        + wasm_str("add") + b"\x00\x00"
        + wasm_str("mul") + b"\x00\x01"
        + wasm_str("memory") + b"\x02\x00",
    )
    # Code section
    body_add = b"\x00\x20\x00\x20\x01\x6a\x0b"  # local.get 0; local.get 1; i32.add; end
    body_mul = b"\x00\x20\x00\x20\x01\x6c\x0b"  # local.get 0; local.get 1; i32.mul; end
    code = sec(
        10,
        uleb(2)
        + uleb(len(body_add)) + body_add
        + uleb(len(body_mul)) + body_mul,
    )
    return b"\x00asm\x01\x00\x00\x00" + types + funcs + mems + exps + code


def build_multistrip_tiff(path, w=64, h=48, rows_per_strip=12):
    """Build a valid multi-strip 24-bit RGB uncompressed little-endian TIFF."""
    # Generate colorful gradient RGB pixels
    strips = []
    for y0 in range(0, h, rows_per_strip):
        y1 = min(h, y0 + rows_per_strip)
        buf = bytearray()
        for y in range(y0, y1):
            for x in range(w):
                r = int((x / max(1, w - 1)) * 255)
                g = int((y / max(1, h - 1)) * 220)
                b = int(255 - ((x + y) / max(1, w + h - 2)) * 200)
                buf.extend((r, g, b))
        strips.append(bytes(buf))
    nstrips = len(strips)

    # Layout:
    # 0..8: header (II, 42, ifd_off=8)
    # 8..: IFD (11 entries = 2 + 11*12 + 4 = 138 bytes)
    ifd_off = 8
    n_entries = 11
    data_off = ifd_off + 2 + n_entries * 12 + 4
    bps_off = data_off
    bps_data = struct.pack("<HHH", 8, 8, 8)
    data_off += len(bps_data)
    offsets_off = data_off
    data_off += nstrips * 4
    counts_off = data_off
    data_off += nstrips * 4

    strip_offs = []
    strip_cnts = []
    pixel_blob = bytearray()
    for st in strips:
        strip_offs.append(data_off + len(pixel_blob))
        strip_cnts.append(len(st))
        pixel_blob.extend(st)

    def entry(tag, typ, cnt, val):
        return struct.pack("<HHII", tag, typ, cnt, val)

    entries = [
        entry(256, 4, 1, w),               # ImageWidth
        entry(257, 4, 1, h),               # ImageLength
        entry(258, 3, 3, bps_off),         # BitsPerSample
        entry(259, 3, 1, 1),               # Compression = None
        entry(262, 3, 1, 2),               # Photometric = RGB
        entry(273, 4, nstrips, offsets_off),  # StripOffsets
        entry(277, 3, 1, 3),               # SamplesPerPixel
        entry(278, 4, 1, rows_per_strip),  # RowsPerStrip
        entry(279, 4, nstrips, counts_off),   # StripByteCounts
        entry(282, 5, 1, 0),               # placeholder skipped below
    ]
    # Replace with clean sorted 11 entries (PlanarConfiguration=1 instead of XRes)
    entries = [
        entry(256, 4, 1, w),
        entry(257, 4, 1, h),
        entry(258, 3, 3, bps_off),
        entry(259, 3, 1, 1),
        entry(262, 3, 1, 2),
        entry(273, 4, nstrips, offsets_off),
        entry(277, 3, 1, 3),
        entry(278, 4, 1, rows_per_strip),
        entry(279, 4, nstrips, counts_off),
        entry(284, 3, 1, 1),               # PlanarConfig = Chunky
        entry(296, 3, 1, 1),               # ResolutionUnit = None
    ]

    out = bytearray()
    out.extend(b"II" + struct.pack("<HI", 42, ifd_off))
    out.extend(struct.pack("<H", len(entries)))
    for e in entries:
        out.extend(e)
    out.extend(struct.pack("<I", 0))  # next IFD
    out.extend(bps_data)
    for o in strip_offs:
        out.extend(struct.pack("<I", o))
    for c in strip_cnts:
        out.extend(struct.pack("<I", c))
    out.extend(pixel_blob)

    with open(path, "wb") as f:
        f.write(out)


def build_bmp_ico(path, size=32):
    """Build a valid 32x32 32-bit BGRA BMP/DIB ICO with 1-bit AND mask."""
    xor_buf = bytearray()
    and_row_bytes = ((size + 31) // 32) * 4
    and_buf = bytearray()
    cx = cy = (size - 1) / 2.0
    r_outer = size * 0.44
    for y in range(size - 1, -1, -1):  # bottom-up BMP
        row_mask = bytearray(and_row_bytes)
        for x in range(size):
            dx, dy = x - cx, y - cy
            d2 = dx * dx + dy * dy
            if d2 <= r_outer * r_outer:
                # Golden-amber badge with dark border and bright highlight
                if d2 > (r_outer - 2.2) ** 2:
                    b, g, r, a = 15, 80, 180, 255
                elif dx < -2 and dy < -2:
                    b, g, r, a = 140, 235, 255, 255
                else:
                    b, g, r, a = 30, 190, 250, 255
            else:
                b, g, r, a = 0, 0, 0, 0
                row_mask[x >> 3] |= 1 << (7 - (x & 7))
            xor_buf.extend((b, g, r, a))
        and_buf.extend(row_mask)

    bih = struct.pack(
        "<IIIHHIIIIII",
        40, size, size * 2, 1, 32, 0,
        len(xor_buf) + len(and_buf), 0, 0, 0, 0,
    )
    dib = bih + bytes(xor_buf) + bytes(and_buf)
    header = struct.pack("<HHH", 0, 1, 1)
    dir_entry = struct.pack("<BBBBHHII", size, size, 0, 0, 1, 32, len(dib), 22)
    with open(path, "wb") as f:
        f.write(header + dir_entry + dib)


def build_png_ico(path, size=32):
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    dr.rounded_rectangle([2, 2, size - 3, size - 3], radius=8, fill=(14, 165, 233, 255), outline=(255, 255, 255, 255), width=2)
    dr.ellipse([9, 9, size - 10, size - 10], fill=(244, 63, 94, 255))
    bio = io.BytesIO()
    img.save(bio, format="PNG")
    png_data = bio.getvalue()
    header = struct.pack("<HHH", 0, 1, 1)
    dir_entry = struct.pack("<BBBBHHII", size, size, 0, 0, 1, 32, len(png_data), 22)
    with open(path, "wb") as f:
        f.write(header + dir_entry + png_data)


def make_anim_frames(w=64, h=48):
    frames = []
    colors = [(239, 68, 68), (245, 158, 11), (34, 197, 94), (59, 130, 246)]
    for i, col in enumerate(colors):
        im = Image.new("RGBA", (w, h), (15, 23, 42, 255))
        dr = ImageDraw.Draw(im)
        dr.rectangle([1, 1, w - 2, h - 2], outline=(100, 116, 139, 255))
        bx = 10 + i * 12
        by = 12 + (i % 2) * 10
        dr.ellipse([bx, by, bx + 20, by + 20], fill=col + (255,), outline=(255, 255, 255, 255), width=2)
        frames.append(im)
    return frames


def generate_assets(tmpdir):
    # 1. Animated GIF89a
    frames = make_anim_frames(64, 48)
    frames[0].save(
        os.path.join(tmpdir, "anim.gif"),
        save_all=True,
        append_images=frames[1:],
        duration=180,
        loop=0,
    )

    # 2. Static & Animated WebP
    sw = Image.new("RGBA", (64, 48), (15, 23, 42, 255))
    dr = ImageDraw.Draw(sw)
    dr.rounded_rectangle([3, 3, 60, 44], radius=10, fill=(16, 185, 129, 255), outline=(255, 255, 255, 255), width=2)
    dr.polygon([(20, 34), (32, 12), (44, 34)], fill=(254, 240, 138, 255))
    sw.save(os.path.join(tmpdir, "static.webp"), format="WEBP", quality=90)
    frames[0].save(
        os.path.join(tmpdir, "anim.webp"),
        format="WEBP",
        save_all=True,
        append_images=frames[1:],
        duration=180,
        loop=0,
    )

    # 3. SVG & SVGZ
    svg_text = (
        '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="48" viewBox="0 0 64 48">'
        '<rect x="1" y="1" width="62" height="46" rx="8" fill="#4f46e5" stroke="#c7d2fe" stroke-width="2"/>'
        '<circle cx="24" cy="24" r="12" fill="#38bdf8"/>'
        '<rect x="34" y="14" width="18" height="20" rx="4" fill="#fbbf24"/>'
        '</svg>'
    )
    with open(os.path.join(tmpdir, "vector.svg"), "w", encoding="utf-8") as f:
        f.write(svg_text)
    with gzip.open(os.path.join(tmpdir, "vector.svgz"), "wb") as f:
        f.write(svg_text.encode("utf-8"))

    # 4. Multi-strip TIFF (uncompressed)
    build_multistrip_tiff(os.path.join(tmpdir, "multistrip.tif"), 64, 48, 12)

    # 5. BMP-in-ICO & PNG-in-ICO
    build_bmp_ico(os.path.join(tmpdir, "icon_bmp.ico"), 32)
    build_png_ico(os.path.join(tmpdir, "icon_png.ico"), 32)

    # 6. Audio via ffmpeg: MP3 (with ID3v2), FLAC, OGG Vorbis, OGG-FLAC
    ffmpeg = shutil.which("ffmpeg")
    def run_ff(args):
        subprocess.run([ffmpeg, "-y", "-loglevel", "error"] + args, check=True)

    run_ff([
        "-f", "lavfi", "-i", "sine=frequency=440:duration=1.2",
        "-metadata", "title=AmI x64 Synth", "-metadata", "artist=AmigaWeb",
        "-ar", "22050", "-ac", "1", "-c:a", "libmp3lame", "-b:a", "64k",
        os.path.join(tmpdir, "tone.mp3"),
    ])
    run_ff([
        "-f", "lavfi", "-i", "sine=frequency=523:duration=1.0",
        "-metadata", "title=Lossless Tone", "-metadata", "artist=FLAC DT",
        "-ar", "22050", "-ac", "1", "-c:a", "flac",
        os.path.join(tmpdir, "tone.flac"),
    ])
    run_ff([
        "-f", "lavfi", "-i", "sine=frequency=330:duration=1.0",
        "-ar", "22050", "-ac", "1", "-c:a", "libvorbis", "-q:a", "2",
        os.path.join(tmpdir, "tone.ogg"),
    ])

    # 7. Video via ffmpeg: H.264 MP4 and VP8+Vorbis WebM
    run_ff([
        "-f", "lavfi", "-i", "testsrc=duration=1.0:size=160x96:rate=8",
        "-c:v", "libx264", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
        os.path.join(tmpdir, "clip.mp4"),
    ])
    run_ff([
        "-f", "lavfi", "-i", "testsrc=duration=1.0:size=160x96:rate=8",
        "-f", "lavfi", "-i", "sine=frequency=660:duration=1.0",
        "-c:v", "libvpx", "-profile:v", "0", "-g", "4", "-b:v", "200k",
        "-c:a", "libvorbis", "-ar", "22050", "-ac", "1",
        os.path.join(tmpdir, "clip.webm"),
    ])

    # 8. WebAssembly module
    wasm_bytes = build_calc_wasm()
    with open(os.path.join(tmpdir, "calc.wasm"), "wb") as f:
        f.write(wasm_bytes)
    return list(wasm_bytes)


def build_html(wasm_bytes_list):
    wasm_arr = ",".join(str(b) for b in wasm_bytes_list)
    return f"""<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<title>AmigaWeb Media + DataTypes + Wasm</title>
<style>
  * {{ box-sizing: border-box; }}
  body {{ margin: 0; padding: 6px; background: #0f172a; color: #e2e8f0; font-family: sans-serif; font-size: 10px; }}
  .hero {{ background: linear-gradient(135deg, #0284c7, #6d28d9); border-radius: 8px; padding: 6px 12px; margin-bottom: 5px; }}
  .hero h1 {{ margin: 0; font-size: 14px; color: #fff; }}
  .hero p {{ margin: 1px 0 0 0; font-size: 9px; color: #e0f2fe; }}
  .img-grid {{ display: grid; grid-template-columns: repeat(4, 1fr); gap: 5px; margin-bottom: 5px; }}
  .card {{ background: #1e293b; border: 1px solid #334155; border-radius: 6px; padding: 4px; text-align: center; }}
  .lbl {{ font-size: 8px; color: #94a3b8; margin-top: 2px; font-weight: bold; }}
  .media-grid {{ display: grid; grid-template-columns: 1fr 1fr; gap: 6px; margin-bottom: 5px; }}
  .aud-grid {{ display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 5px; margin-bottom: 5px; }}
  .wasm-box {{ background: #052e16; border: 1px solid #16a34a; border-radius: 6px; padding: 5px 8px; }}
  .wasm-title {{ color: #4ade80; font-weight: bold; font-size: 10px; margin-bottom: 1px; }}
  #wasm-out {{ font-family: monospace; color: #bbf7d0; font-size: 9px; }}
</style>
</head>
<body>
  <div class="hero">
    <h1>AmI x64 DataTypes &amp; Modern Web Media Suite</h1>
    <p>GIF89a anim | SVG/SVGZ | Multi-strip TIFF | ICO (BMP+PNG) | WebP | WebM (VP8) | MP4 | MP3/FLAC/OGG | Wasm3</p>
  </div>

  <div class="img-grid">
    <div class="card"><img src="anim.gif" width="52" height="38"><div class="lbl">GIF89a Anim</div></div>
    <div class="card"><img src="vector.svg" width="52" height="38"><div class="lbl">SVG Vector</div></div>
    <div class="card"><img src="vector.svgz" width="52" height="38"><div class="lbl">SVGZ Gzip</div></div>
    <div class="card"><img src="multistrip.tif" width="52" height="38"><div class="lbl">TIFF Multi-Strip</div></div>
    <div class="card"><img src="icon_bmp.ico" width="36" height="36"><div class="lbl">ICO (BMP+AND)</div></div>
    <div class="card"><img src="icon_png.ico" width="36" height="36"><div class="lbl">ICO (PNG)</div></div>
    <div class="card"><picture><source srcset="static.webp" type="image/webp"><img src="vector.svg" width="52" height="38"></picture><div class="lbl">WebP &lt;picture&gt;</div></div>
    <div class="card"><img src="anim.webp" width="52" height="38"><div class="lbl">WebP Anim</div></div>
  </div>

  <div class="media-grid">
    <div class="card"><video src="clip.webm" width="240" height="106" controls></video><div class="lbl">WebM (EBML + VP8 Keyframe)</div></div>
    <div class="card"><video src="clip.mp4" width="240" height="106" controls></video><div class="lbl">MP4 (H.264 Container)</div></div>
  </div>

  <div class="aud-grid">
    <div class="card"><audio src="tone.mp3" width="180" height="58" controls></audio><div class="lbl">MP3 (ID3v2)</div></div>
    <div class="card"><audio src="tone.flac" width="180" height="58" controls></audio><div class="lbl">FLAC (Lossless)</div></div>
    <div class="card"><audio src="tone.ogg" width="180" height="58" controls></audio><div class="lbl">OGG (Vorbis)</div></div>
  </div>

  <div class="wasm-box">
    <div class="wasm-title">WebAssembly (Wasm3 68k Native Runtime)</div>
    <div id="wasm-out">Pending Wasm3 execution...</div>
  </div>

  <script>
    (function() {{
      var bytes = new Uint8Array([{wasm_arr}]);
      var valid = WebAssembly.validate(bytes);
      var out = "validate=" + valid;
      WebAssembly.compile(bytes).then(function(mod) {{
        var exps = mod.exports();
        out += " | exports=" + exps.map(function(e){{return e.name;}}).join(",");
        return WebAssembly.instantiate(mod);
      }}).then(function(res) {{
        var a = res.instance.exports.add(19, 23);
        var m = res.instance.exports.mul(6, 7);
        var mem = new Uint8Array(res.instance.exports.memory.buffer);
        mem[0] = a;
        out += " | add(19,23)=" + a + " mul(6,7)=" + m + " memBytes=" + mem.length;
        document.getElementById("wasm-out").textContent = out;
        console.log("WASM_OK " + out);
      }});
    }})();
  </script>
</body>
</html>
"""


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".svgz": "image/svg+xml",
        ".webp": "image/webp",
        ".webm": "video/webm",
        ".flac": "audio/flac",
        ".ogg": "audio/ogg",
        ".wasm": "application/wasm",
        ".ico": "image/x-icon",
        ".tif": "image/tiff",
    }

    def log_message(self, format, *args):
        print(f"[HTTP {time.strftime('%H:%M:%S')}] {format % args}", flush=True)


def main():
    tmpdir = tempfile.mkdtemp(prefix="aw_media_")
    wasm_list = generate_assets(tmpdir)
    html = build_html(wasm_list)
    with open(os.path.join(tmpdir, "media_wasm.html"), "w", encoding="utf-8") as f:
        f.write(html)

    handler = functools.partial(QuietHandler, directory=tmpdir)
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()

    q = QemuSession(mem="2048M", tag=f"media_{os.getpid()}", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        url = f"http://10.0.2.2:{port}/media_wasm.html"
        print(f"\n=== [1/2] Loading Media + DataTypes + Wasm Showcase: {url} ===")
        q.send(f"/usr/bin/amigaweb --perf-stats --hold-ms 4000 {url}")
        out_r, ok_r = q.read_until("[AMIGAWEB-READY]", 240)
        if not ok_r:
            print(f"FAIL [media showcase]: missing [AMIGAWEB-READY]: {out_r!r}")
            failures += 1
        time.sleep(1.5)
        q.screenshot(PNG_DIR, "amigaweb_media_wasm_showcase")
        out_q, ok_q = q.read_until("1.SYS:>", 45)
        if not ok_q:
            print("FAIL [media showcase]: did not return to 1.SYS:>")
            failures += 1

        print("\n=== [2/2] Direct DataTypes asset check via AmigaWeb (SYS:Samples/CrossPlatform/win_photo.tif) ===")
        q.send("/usr/bin/amigaweb --perf-stats --hold-ms 1800 file:///SYS:Samples/CrossPlatform/win_photo.tif")
        out_t, ok_t = q.read_until("[AMIGAWEB-READY]", 60)
        if not ok_t:
            print(f"FAIL [TIFF file]: missing [AMIGAWEB-READY]: {out_t!r}")
            failures += 1
        out_tq, ok_tq = q.read_until("1.SYS:>", 35)
        if not ok_tq:
            print("FAIL [TIFF file]: did not return to 1.SYS:>")
            failures += 1

        mmu = q.mmu_faults()
        print(f"\n[media_wasm_qemu] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()
        httpd.shutdown()
        shutil.rmtree(tmpdir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
