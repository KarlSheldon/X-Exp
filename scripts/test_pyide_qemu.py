#!/usr/bin/env python3
"""Live MC68060 QEMU verification for Python 3.12 + Wheels + ARexx + AmI x64 PyIDE."""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)


def wait_prompt(q, timeout_s=60):
    return q.read_until("1.SYS:>", timeout_s)


def run_cmd(q, cmd, expect=None, timeout_s=60):
    q.send(cmd)
    out, ok = wait_prompt(q, timeout_s)
    if not ok:
        print(f"FAIL [{cmd}]: timeout waiting for prompt")
        return out, 1
    if expect and expect not in out:
        print(f"FAIL [{cmd}]: missing {expect!r} in output: {out!r}")
        return out, 1
    return out, 0


def run_shot(q, args, shot_name, hold_wait=0.8, check_substrs=None):
    q.send(f"/usr/bin/aipyide {args}")
    out, ok = q.read_until("[PYIDE-READY]", 90)
    tail, _ = q.read_until("\n", 5)
    full = out + tail
    bad = 0
    if not ok:
        print(f"FAIL [{shot_name}]: missing [PYIDE-READY]: {full!r}")
        return full, 1
    if check_substrs:
        for s in check_substrs:
            if s not in full:
                print(f"FAIL [{shot_name}]: missing {s!r} in output: {full!r}")
                bad += 1
    time.sleep(hold_wait)
    if shot_name:
        q.screenshot(PNG_DIR, shot_name)
    wait_prompt(q, 45)
    return full, bad


def main():
    q = QemuSession(mem="2048M", tag=f"pyide_{os.getpid()}", smp=4, echo=True)
    failures = 0
    try:
        # Wait until splash is ready, then dismiss it cleanly and sync on final 1.SYS:>
        _, ok = q.read_until("[SPLASH] READY", 200)
        if ok:
            time.sleep(0.5)
            q.p.stdin.write(b"\n")
            q.p.stdin.flush()
            q.read_until("[SPLASH] DONE", 20)
        time.sleep(0.6)
        q.p.stdin.write(b"\n")
        q.p.stdin.flush()
        wait_prompt(q, 30)

        print("\n=== [1/8] Python 3.12 CLI, pip, git ===")
        _, f = run_cmd(q, "/usr/bin/python3 --version", "Python 3.12.16", 45); failures += f
        _, f = run_cmd(q, "/usr/bin/python --version", "Python 3.12.16", 45); failures += f
        _, f = run_cmd(q, "/usr/bin/git --version", "git version", 45); failures += f

        print("\n=== [2/8] C-extension modules import test ===")
        _, f = run_cmd(
            q,
            "/usr/bin/python3 -c \"import ssl,hashlib,sqlite3,ctypes,xml.etree.ElementTree,json,zlib,bz2,lzma,curses,readline,socket,arexx;print('EXT_OK',ssl.OPENSSL_VERSION,sqlite3.sqlite_version,len(arexx.ports()))\"",
            "EXT_OK",
            90,
        )
        failures += f

        print("\n=== [3/8] Pure-Python wheels import test ===")
        _, f = run_cmd(
            q,
            "/usr/bin/python3 -c \"import requests,httpx,flask,jinja2,markupsafe,yaml,bs4,rich,pygments,tabulate,click,tqdm,toml,markdown,sqlparse,defusedxml,dateutil,attrs,pyparsing,mpmath;print('WHEELS_OK')\"",
            "WHEELS_OK",
            120,
        )
        failures += f

        print("\n=== [4/8] Run SYS:Examples/Python/*.py ===")
        _, f = run_cmd(q, "/usr/bin/python3 /sys/Examples/Python/hello_amix64.py", "AmI x64 Python 3.12 Showcase", 60); failures += f
        _, f = run_cmd(q, "/usr/bin/python3 /sys/Examples/Python/sqlite_demo.py", "PYIDE.1", 60); failures += f
        _, f = run_cmd(q, "/usr/bin/python3 /sys/Examples/Python/arexx_workbench.py", "ARexx Bridge Demo", 90); failures += f

        print("\n=== [5/8] PyIDE ARexx CLI + REXX:pyide_demo.rexx ===")
        _, f = run_cmd(q, '/usr/bin/aipyide --rexx-cmd "STATUS"', "OK tab=", 45); failures += f
        _, f = run_cmd(q, "rx REXX:pyide_demo.rexx", "OK", 60); failures += f

        print("\n=== [6/8] PyIDE Editor (Syntax Highlighting + Run Output) ===")
        _, f = run_shot(q, "--run --tab editor --hold-ms 2800", "pyide_editor",
                        check_substrs=["port=PYIDE", "tab=Editor"])
        failures += f

        print("\n=== [7/8] PyIDE Interactive REPL & Help ===")
        _, f = run_shot(q, "--tab repl --hold-ms 2500", "pyide_repl",
                        check_substrs=["tab=REPL"])
        failures += f
        _, f = run_shot(q, "--tab help --hold-ms 2500", "pyide_help",
                        check_substrs=["tab=Help"])
        failures += f

        print("\n=== [8/8] PyIDE Pip/Wheels & GitHub/Git (Light Theme) ===")
        _, f = run_shot(q, "--tab pip --hold-ms 2500", "pyide_pip_wheels",
                        check_substrs=["tab=Pip/Wheels"])
        failures += f
        _, f = run_shot(q, "--tab git --theme light --hold-ms 2500", "pyide_github_light",
                        check_substrs=["tab=GitHub/Git"])
        failures += f

        mmu = q.mmu_faults()
        print(f"\n[pyide_qemu] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
