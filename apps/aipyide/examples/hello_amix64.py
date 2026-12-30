#!/usr/bin/env python3
"""AmI x64 Python 3.12 showcase: runtime, TLS, SQLite, compression, ctypes."""

import bz2
import ctypes
import hashlib
import json
import lzma
import os
import platform
import sqlite3
import ssl
import sys
import zlib


def main() -> None:
    print("=== AmI x64 Python 3.12 Showcase ===")
    print(f"Python  : {sys.version.split()[0]} ({platform.machine()})")
    print(f"OS      : {platform.system()} {platform.release()}")
    print(f"OpenSSL : {ssl.OPENSSL_VERSION}")
    print(f"SQLite  : {sqlite3.sqlite_version}")

    payload = b"AmI x64 MC68060 Python 3.12 works great!" * 4
    z_len = len(zlib.compress(payload))
    bz_len = len(bz2.compress(payload))
    xz_len = len(lzma.compress(payload))
    digest = hashlib.sha256(payload).hexdigest()[:16]
    print(f"Compress: raw={len(payload)} zlib={z_len} bz2={bz_len} lzma={xz_len}")
    print(f"SHA-256 : {digest}...")
    print(f"ctypes  : sizeof(void*) = {ctypes.sizeof(ctypes.c_void_p)}")

    info = {"host": "AmI x64", "cpu": "MC68060", "python": sys.version.split()[0]}
    print("JSON    :", json.dumps(info))
    print("CA File :", os.environ.get("SSL_CERT_FILE", "(unset)"))


if __name__ == "__main__":
    main()
