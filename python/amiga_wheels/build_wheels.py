#!/usr/bin/env python3
"""Build PEP-427 pure-Python wheels for AmI x64 (amiga_sys, amiga_gfx, amiga_sound, amiga)
and optionally install them into a target site-packages + wheelhouse directory."""

from __future__ import annotations

import argparse
import base64
import compileall
import hashlib
import os
import py_compile
import shutil
import zipfile
from pathlib import Path
from typing import Dict, List, Tuple

VERSION = "1.0.0"

PACKAGES: List[Tuple[str, str, str, List[str]]] = [
    ("amiga_sys", "amiga-sys", "AmI x64 MC68060 System, Exec, Clipboard, DataTypes & ARexx API", []),
    ("amiga_gfx", "amiga-gfx", "AmI x64 MC68060 Graphics, Windows, Screens, Sprites, BOBs & GPU API", ["amiga_sys"]),
    ("amiga_sound", "amiga-sound", "AmI x64 MC68060 AHI Audio, Paula 4-Channel Mixer, Synth & USB MIDI API", ["amiga_sys"]),
    ("amiga", "amiga", "Umbrella SDK for AmI x64 (amiga_sys, amiga_gfx, amiga_sound, arexx)", ["amiga_sys", "amiga_gfx", "amiga_sound"]),
]


def _sha256_record(data: bytes) -> str:
    digest = hashlib.sha256(data).digest()
    b64 = base64.urlsafe_b64encode(digest).rstrip(b"=").decode("ascii")
    return f"sha256={b64},{len(data)}"


def build_wheel(src_root: Path, pkg_name: str, dist_name: str, summary: str, deps: List[str], out_dir: Path) -> Path:
    pkg_dir = src_root / pkg_name
    if not pkg_dir.is_dir():
        raise FileNotFoundError(f"Package directory missing: {pkg_dir}")

    dist_info = f"{pkg_name}-{VERSION}.dist-info"
    whl_path = out_dir / f"{pkg_name}-{VERSION}-py3-none-any.whl"
    out_dir.mkdir(parents=True, exist_ok=True)

    meta_lines = [
        "Metadata-Version: 2.1",
        f"Name: {dist_name}",
        f"Version: {VERSION}",
        f"Summary: {summary}",
        "Author: AmI x64 Project",
        "License: GPL-3.0-or-later",
        "Requires-Python: >=3.10",
    ]
    for d in deps:
        meta_lines.append(f"Requires-Dist: {d.replace('_', '-')}>={VERSION}")
    metadata = ("\n".join(meta_lines) + "\n").encode("utf-8")

    wheel_txt = (
        "Wheel-Version: 1.0\n"
        "Generator: amix64-build-wheels\n"
        "Root-Is-Purelib: true\n"
        "Tag: py3-none-any\n"
    ).encode("utf-8")

    top_level = f"{pkg_name}\n".encode("utf-8")

    records: List[str] = []
    with zipfile.ZipFile(whl_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for py_file in sorted(pkg_dir.rglob("*.py")):
            rel = py_file.relative_to(src_root).as_posix()
            data = py_file.read_bytes()
            zf.writestr(rel, data)
            records.append(f"{rel},{_sha256_record(data)}")

        for meta_name, meta_bytes in (
            (f"{dist_info}/METADATA", metadata),
            (f"{dist_info}/WHEEL", wheel_txt),
            (f"{dist_info}/top_level.txt", top_level),
        ):
            zf.writestr(meta_name, meta_bytes)
            records.append(f"{meta_name},{_sha256_record(meta_bytes)}")

        rec_path = f"{dist_info}/RECORD"
        records.append(f"{rec_path},,")
        zf.writestr(rec_path, ("\n".join(records) + "\n").encode("utf-8"))

    return whl_path


def install_wheel(whl_path: Path, site_packages: Path) -> None:
    site_packages.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(whl_path, "r") as zf:
        for info in zf.infolist():
            dest = site_packages / info.filename
            # Remove stale folder/file cleanly before extracting
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(zf.read(info.filename))


def update_manifest(wheelhouse: Path, extra_wheels: List[str]) -> None:
    mf = wheelhouse / "MANIFEST.txt"
    existing: set[str] = set()
    if mf.is_file():
        for line in mf.read_text(encoding="utf-8", errors="ignore").splitlines():
            s = line.strip()
            if s:
                existing.add(s)
    existing.update(extra_wheels)
    mf.write_text("\n".join(sorted(existing, key=str.lower)) + "\n", encoding="utf-8")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--wheelhouse", required=True, help="Output directory for .whl files")
    ap.add_argument("--site-packages", default="", help="Optional site-packages dir to unpack wheels into")
    ap.add_argument("--install-arexx", action="store_true", help="Also copy updated arexx.py into site-packages")
    args = ap.parse_args()

    src_root = Path(__file__).resolve().parent
    wheelhouse = Path(args.wheelhouse)
    built: List[Path] = []
    for pkg, dist, summary, deps in PACKAGES:
        wp = build_wheel(src_root, pkg, dist, summary, deps, wheelhouse)
        built.append(wp)

    update_manifest(wheelhouse, [p.name for p in built])

    if args.site_packages:
        sp = Path(args.site_packages)
        for wp in built:
            install_wheel(wp, sp)
        if args.install_arexx and (src_root / "arexx.py").is_file():
            shutil.copy2(src_root / "arexx.py", sp / "arexx.py")
        inv_mode = py_compile.PycInvalidationMode.UNCHECKED_HASH
        for pkg, _, _, _ in PACKAGES:
            pkg_dir = sp / pkg
            if pkg_dir.is_dir():
                compileall.compile_dir(
                    str(pkg_dir),
                    ddir=f"/usr/lib/python3.12/site-packages/{pkg}",
                    force=True,
                    quiet=1,
                    invalidation_mode=inv_mode,
                )
        arexx_py = sp / "arexx.py"
        if arexx_py.is_file():
            compileall.compile_file(
                str(arexx_py),
                ddir="/usr/lib/python3.12/site-packages",
                force=True,
                quiet=1,
                invalidation_mode=inv_mode,
            )

    print(f"[build_wheels] Built {len(built)} Amiga 68060 wheels -> {wheelhouse}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
