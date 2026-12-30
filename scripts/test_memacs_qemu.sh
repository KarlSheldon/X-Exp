#!/usr/bin/env python3
"""Live QEMU verification for native MC68060 MicroEMACS 4.0 (MEmacs):
- Runs /usr/bin/memacs --self-test (11/11 suites)
- Verifies /usr/bin/MEmacs, /usr/bin/emacs, /usr/bin/uemacs symlinks
- Creates a valid C sample file (/tmp/demo.c) using Amiga Echo '**' escaping
- Runs GUI with repeatable --rexx-cmd commands:
  SPLIT, OPEN /sys/Samples/readme.txt, OTHER, GOTO 5, GETINFO, VERSION
- Captures split-window screendump PNG to artifacts directory
- Verifies Workbench async launcher (`MEmacs /tmp/demo.c --hold-ms 1200`)
- Verifies clean exit with 0 MMU faults
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)


def main():
    q = QemuSession(mem="2048M", tag="memacs", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        # 1. Self-test and symlinks
        checks = [
            ("/usr/bin/memacs --self-test", ("[MEMACS-SELFTEST] PASS",), 30),
            ("/usr/bin/MEmacs --version", ("MicroEMACS",), 15),
            ("/usr/bin/emacs --version", ("MicroEMACS",), 15),
            ("/usr/bin/uemacs --version", ("MicroEMACS",), 15),
        ]
        for cmd, exps, to in checks:
            ok_c, msg_c, _ = q.run(cmd, expects=exps, timeout_s=to)
            if not ok_c:
                print(f"FAIL: {cmd} -> {msg_c}")
                failures += 1

        # 2. Create sample C file so syntax highlighting is clearly visible
        demo_lines = [
            "#include <stdio.h>",
            "/* MicroEMACS 4.0 for AmI x64 68060 */",
            "static int fib(int n) {",
            "    if (n <= 1) return n;",
            "    return fib(n - 1) + fib(n - 2);",
            "}",
            "",
            "int main(int argc, char **argv) {",
            '    const char *msg = "Hello, Amiga 68060!";',
            "    for (int i = 0; i < 8; i++) {",
            '        printf("%s fib(%d) = %d\\n", msg, i, fib(i));',
            "    }",
            "    return 0;",
            "}",
        ]
        q.run("Delete /tmp/demo.c", expects=(), timeout_s=10)
        for i, line in enumerate(demo_lines):
            esc = line.replace("*", "**").replace('"', '*"')
            redir = ">" if i == 0 else ">>"
            q.run(f'Echo "{esc}" {redir} /tmp/demo.c', expects=(), timeout_s=10)

        ok_d, _, _ = q.run("Type /tmp/demo.c", expects=("fib(",), timeout_s=10)
        start_file = "/tmp/demo.c" if ok_d else "/sys/Samples/readme.txt"
        print(f"[memacs] opening start_file={start_file}")

        # 3. Launch GUI directly with --rexx-cmd suite + split-window screenshot
        launch_cmd = (
            f'/usr/bin/memacs {start_file}'
            ' --rexx-cmd "SPLIT"'
            ' --rexx-cmd "OPEN /sys/Samples/readme.txt"'
            ' --rexx-cmd "OTHER"'
            ' --rexx-cmd "GOTO 5"'
            ' --rexx-cmd "GETINFO"'
            ' --rexx-cmd "VERSION"'
            ' --hold-ms 3000'
        )
        q.send(launch_cmd)
        out_r, ok_r = q.read_until("[MEMACS-READY]", 45)
        if not ok_r:
            print(f"FAIL: MicroEMACS GUI did not emit [MEMACS-READY]: {out_r!r}")
            failures += 1
        time.sleep(0.8)
        q.screenshot(PNG_DIR, "memacs_workbench")
        out_p, ok_p = q.read_until("1.SYS:>", 25)
        if not ok_p:
            print("FAIL: MicroEMACS GUI did not return to 1.SYS:> after --hold-ms")
            failures += 1

        combined = out_r + out_p
        must_have = (
            "port=MEMACS.1",
            "[MEMACS-RX] SPLIT => rc=0 res=2",
            "[MEMACS-RX] OPEN /sys/Samples/readme.txt => rc=0 res=OK",
            "[MEMACS-RX] OTHER => rc=0 res=",
            "[MEMACS-RX] GOTO 5 => rc=0 res=5",
            "line=5",
            "wins=2",
            "[MEMACS-RX] VERSION => rc=0 res=MEmacs 4.0",
        )
        for tok in must_have:
            if tok not in combined:
                print(f"FAIL: missing expected token {tok!r}")
                failures += 1

        # 4. Verify Workbench g_wb_apps async launcher (`MEmacs <file>`)
        # Note: wb_launch_aw_app() quotes its single arg as a file path, so pass start_file only.
        q.send(f"MEmacs {start_file}")
        out_w, ok_w = q.read_until("[MEMACS-READY]", 30)
        out_w2, _ = q.read_until("cmds=", 10)
        out_w_full = out_w + out_w2
        if not ok_w or "port=MEMACS.1" not in out_w_full or "buf=demo.c lines=15" not in out_w_full:
            print(f"FAIL: async MEmacs launcher unexpected READY line: {out_w_full!r}")
            failures += 1
        time.sleep(0.5)

        mmu = q.mmu_faults()
        print(f"\n[memacs] MMU_FAULTS={mmu} failures={failures}")
        return 1 if (mmu > 0 or failures > 0) else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
