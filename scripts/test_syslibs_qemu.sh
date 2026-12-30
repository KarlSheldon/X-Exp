#!/usr/bin/env python3
"""Live QEMU verification for full-spec MC68060 system libraries:
  - /Tests/test_libstdcxx & /Tests/test_libcxx
  - /Tests/test_compression (zlib 1.3.1, zstd 1.5.6, liblzma 5.6.2)
  - /Tests/test_openssl, /Tests/test_libressl, /Tests/test_gnutls
  - /Tests/test_libxml2
  - CLI tools (zstd, xz, openssl, libressl-openssl, gnutls-cli, certtool, xmllint)
  - pkg-config metadata
  - Native on-target C++ compilation with /usr/bin/g++-libcxx
  - curl / wget regression sanity
  - MMU_FAULTS=0 failures=0
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

SUM_RE = re.compile(r"SUMMARY:\s*(\d+)\s*passed,\s*(\d+)\s*failed")


def main():
    q = QemuSession(mem="2048M", tag=f"syslibs_{os.getpid()}", smp=4, echo=True)
    failures = 0

    def check(cmd, expects=(), timeout_s=60, label=None):
        nonlocal failures
        assert len(cmd) < 350, f"cmd too long ({len(cmd)}): {cmd}"
        ok, msg, out = q.run(cmd, expects=expects, timeout_s=timeout_s)
        if not ok:
            print(f"FAIL [{label or cmd}]: {msg}")
            failures += 1
        return ok, out

    def check_suite(cmd, timeout_s=180):
        nonlocal failures
        ok, out = check(cmd, expects=("SUMMARY:",), timeout_s=timeout_s)
        if ok:
            m = SUM_RE.search(out)
            if not m:
                print(f"FAIL [{cmd}]: could not parse SUMMARY")
                failures += 1
            else:
                passed, failed = int(m.group(1)), int(m.group(2))
                if failed != 0 or passed == 0:
                    print(f"FAIL [{cmd}]: {passed} passed, {failed} failed")
                    failures += 1
                else:
                    print(f"OK [{cmd}]: {passed} passed, 0 failed")

    mode = sys.argv[1] if len(sys.argv) > 1 else "all"
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        # 1. Full-spec compliance suites
        print(f"\n=== [1/4] Compliance test suites (mode={mode}) ===")
        if mode in ("all", "core"):
            check_suite("/Tests/test_libstdcxx", timeout_s=180)
            check_suite("/Tests/test_libcxx", timeout_s=180)
            check_suite("/Tests/test_compression", timeout_s=180)
            check_suite("/Tests/test_libxml2", timeout_s=180)
        if mode in ("all", "tls"):
            check_suite("/Tests/test_openssl", timeout_s=480)
            check_suite("/Tests/test_libressl", timeout_s=360)
            check_suite("/Tests/test_gnutls", timeout_s=360)
        if mode == "gnutls":
            check_suite("/Tests/test_gnutls", timeout_s=360)

        if mode in ("all", "core"):
            # 2. CLI tools + pkg-config metadata
            print("\n=== [2/4] CLI tools and pkg-config ===")
            check("zstd --version", expects=("1.5.6",))
            check('Echo "zstd roundtrip ok" | zstd | zstdcat', expects=("zstd roundtrip ok",), label="zstd pipe")
            check("xz --version", expects=("5.6.2",))
            check('Echo "xz roundtrip ok" | xz | xzcat', expects=("xz roundtrip ok",), label="xz pipe")
            check("openssl version", expects=("OpenSSL 3.0.15",))
            check("Echo abc NOLINE | openssl dgst -sha256", expects=("ba7816bf8f01cfea",), timeout_s=90, label="openssl sha256")
            check("libressl-openssl version", expects=("LibreSSL 3.9.2",))
            check("gnutls-cli --version", expects=("3.8.7",))
            check("certtool --version", expects=("3.8.7",))
            check("xmllint --version", expects=("21305",))
            check('Echo "<root><item>OK</item></root>" | xmllint --xpath "string(/root/item)" -',
                  expects=("OK",), label="xmllint xpath")
            check("pkg-config --modversion zlib libzstd liblzma openssl libtls libressl gnutls libxml-2.0 libc++",
                  expects=("1.3.1", "1.5.6", "5.6.2", "3.0.15", "3.9.2", "3.8.7", "2.13.5", "18.1.8"),
                  timeout_s=45, label="pkg-config modversion")

            # 3. Native on-target C++ compilation with libc++
            print("\n=== [3/4] Native on-target g++-libcxx smoke check ===")
            check('Echo "#include <cstdio>" > /tmp/lcx.cpp', expects=())
            check('Echo "#ifndef _LIBCPP_VERSION" >> /tmp/lcx.cpp', expects=())
            check('Echo "#error not libcxx" >> /tmp/lcx.cpp', expects=())
            check('Echo "#endif" >> /tmp/lcx.cpp', expects=())
            check(r'Echo "int main(){auto p=new int(42);try{throw p[0];}catch(int v){std::printf(*"LCX=%d\n*",v);}delete p;}" >> /tmp/lcx.cpp', expects=())
            check("/usr/bin/g++-libcxx -std=c++20 -O0 /tmp/lcx.cpp -o /tmp/lcx", expects=(), timeout_s=240, label="compile g++-libcxx")
            check("/tmp/lcx", expects=("LCX=42",), timeout_s=60, label="run g++-libcxx")
            check("rm -f /tmp/lcx /tmp/lcx.cpp", expects=())

            # 4. Regression sanity check for curl & wget
            print("\n=== [4/4] curl / wget regression check ===")
            check("curl --version", expects=("curl",))
            check("wget --version", expects=("GNU Wget",))

        mmu = q.mmu_faults()
        print(f"\n[syslibs:{mode}] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
