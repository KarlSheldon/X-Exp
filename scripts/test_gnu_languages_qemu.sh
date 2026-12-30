#!/usr/bin/env python3
"""
Wave F Live QEMU verification for native MC68060 GNU 13.3.0 compilers & Pascal.
Uses host HTTP + guest WGet (zero shell-quoting hazards) and lightweight -O0
sources so C, C++, Fortran, Pascal, Objective-C, and Objective-C++ (+ libobjc)
all build and execute swiftly under TCG with MMU_FAULTS=0.
"""
import http.server
import os
import socketserver
import sys
import tempfile
import threading

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

SAMPLES = {
    "t.c": '#include <stdio.h>\nint main(void) { puts("OK_C"); return 0; }\n',
    "t.cpp": (
        '#include <cstdio>\n'
        'struct Box { int v; Box(int x) : v(x) {} };\n'
        'int main(void) { Box *b = new Box(42); std::printf("OK_CPP %d\\n", b->v); delete b; return 0; }\n'
    ),
    "t.f90": 'program t\n  print "(A)", "OK_FTN"\nend program t\n',
    "t.pas": "program T;\nbegin\n  writeln('OK_PAS');\nend.\n",
    "t.m": (
        '#include <stdio.h>\n'
        '#include <objc/objc.h>\n'
        '#include <objc/runtime.h>\n'
        'int main(void) {\n'
        '    Class cls = objc_lookUpClass("Object");\n'
        '    printf("OK_OBJC cls=%p\\n", (void *)cls);\n'
        '    return 0;\n'
        '}\n'
    ),
    "t.mm": (
        '#include <cstdio>\n'
        '#include <objc/objc.h>\n'
        'struct S { int x; };\n'
        'int main(void) {\n'
        '    id o = nil; S s{7};\n'
        '    std::printf("OK_OBJCXX nil=%d x=%d\\n", (o == nil), s.x);\n'
        '    return 0;\n'
        '}\n'
    ),
}


def start_http(root_dir):
    class QuietHandler(http.server.SimpleHTTPRequestHandler):
        def __init__(self, *args, **kwargs):
            super().__init__(*args, directory=root_dir, **kwargs)

        def log_message(self, format, *args):
            pass

    httpd = socketserver.TCPServer(("127.0.0.1", 0), QuietHandler)
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()
    return httpd, port


def main():
    tmp = tempfile.mkdtemp(prefix="gnulang_")
    for fname, body in SAMPLES.items():
        with open(os.path.join(tmp, fname), "w") as f:
            f.write(body)
    httpd, port = start_http(tmp)

    q = QemuSession(mem="2048M", tag="gnulang", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        for fname in SAMPLES:
            ok_w, msg_w, _ = q.run(
                f"WGet http://10.0.2.2:{port}/{fname} OUT /tmp/{fname}",
                expects=("HTTP 200",),
                timeout_s=30,
            )
            if not ok_w:
                print(f"[GNULANG] WGet {fname}: FAIL {msg_w}")
                failures += 1

        # Always run all 6 native MC68060 languages (C, C++, Fortran, Pascal, Obj-C, Obj-C++)
        checks = [
            ("C (gcc)", "/usr/bin/gcc -O0 /tmp/t.c -o /tmp/tc", "/tmp/tc", "OK_C", 180),
            ("C++ (g++)", "/usr/bin/g++ -O0 /tmp/t.cpp -o /tmp/tcpp", "/tmp/tcpp", "OK_CPP 42", 240),
            ("Fortran (gfortran)", "/usr/bin/gfortran -O0 /tmp/t.f90 -o /tmp/tftn", "/tmp/tftn", "OK_FTN", 240),
            ("Pascal (bpc)", "bpc /tmp/t.pas -o /tmp/tpas", "/tmp/tpas", "OK_PAS", 120),
            ("Obj-C (gcc+libobjc)", "/usr/bin/gcc -O0 -x objective-c /tmp/t.m -lobjc -o /tmp/tobjc", "/tmp/tobjc", "OK_OBJC", 240),
            ("Obj-C++ (g+++libobjc)", "/usr/bin/g++ -O0 -x objective-c++ /tmp/t.mm -lobjc -o /tmp/tobjcxx", "/tmp/tobjcxx", "OK_OBJCXX nil=1 x=7", 240),
        ]

        for label, build_cmd, run_cmd, expect, tmo in checks:
            ok_b, msg_b, _ = q.run(build_cmd, expects=("1.SYS:>",), timeout_s=tmo)
            if not ok_b:
                print(f"[GNULANG] {label:22s}: BUILD FAIL {msg_b}")
                failures += 1
                continue
            ok_r, msg_r, _ = q.run(run_cmd, expects=(expect,), timeout_s=60)
            print(f"[GNULANG] {label:22s}: {'PASS' if ok_r else 'FAIL'} {msg_r}")
            if not ok_r:
                failures += 1

        mmu = q.mmu_faults()
        print(f"\n[gnulang] MMU_FAULTS={mmu} failures={failures}")
        return 1 if (mmu > 0 or failures > 0) else 0
    finally:
        q.close()
        httpd.shutdown()


if __name__ == "__main__":
    sys.exit(main())
