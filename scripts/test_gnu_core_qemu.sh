#!/usr/bin/env python3
"""Live QEMU verification for GNU core commands, POSIX console stdin pipeline
bridge, AmigaDOS <-> GNU aliases, smart GNU flag/pipeline delegation, and
case-insensitive /usr/bin lookup.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

EXPECTED_ALIASES = [
    ("ls", "Dir"),
    ("ll", "List ALL"),
    ("vdir", "List"),
    ("cp", "Copy"),
    ("mv", "Rename"),
    ("rm", "Delete"),
    ("rmdir", "Delete"),
    ("unlink", "Delete"),
    ("mkdir", "MakeDir"),
    ("cat", "Type"),
    ("ln", "MakeLink"),
    ("link", "MakeLink"),
    ("chmod", "Protect"),
    ("chown", "Owner"),
    ("chgrp", "Group"),
    ("pwd", "CD"),
    ("clear", "CLS"),
    ("df", "Info"),
    ("free", "Avail"),
    ("ps", "Status"),
    ("kill", "Break"),
    ("sleep", "Wait"),
    ("grep", "Search"),
    ("diff", "Compare"),
    ("cmp", "Compare"),
    ("expr", "Eval"),
    ("printenv", "GetEnv"),
    ("renice", "ChangeTaskPri"),
    ("umount", "Unmount"),
    ("man", "Help"),
]


def main():
    q = QemuSession(mem="2048M", tag=f"gnucore_{os.getpid()}", smp=4, echo=True)
    failures = 0

    def check(cmd, expects=(), timeout_s=30, label=None):
        nonlocal failures
        assert len(cmd) < 350, f"cmd too long ({len(cmd)}): {cmd}"
        ok, msg, out = q.run(cmd, expects=expects, timeout_s=timeout_s)
        if not ok:
            print(f"FAIL [{label or cmd}]: {msg}")
            failures += 1
        return ok, out

    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        # 1. Coreutils 9.5 completeness
        print("\n=== [1/7] Coreutils 9.5 completeness ===")
        core_checks = [
            ("coreutils --version", ("GNU coreutils", "9.5")),
            ("arch", ("m68k",)),
            ("hostname", ("amiga060",)),
            ("uname -a", ("6.6.0-amiga060", "m68k")),
            ("nproc", ("1",)),
            ("uptime", ("up",)),
            ("whoami", ("root",)),
            ("id", ("uid=0",)),
            ("groups", ("root",)),
            ("basename /usr/bin/coreutils", ("coreutils",)),
            ("dirname /usr/bin/coreutils", ("/usr/bin",)),
            ("realpath /bin/ls", ("/usr/bin/coreutils",)),
            ("seq 1 4", ("1", "2", "3", "4")),
            ("factor 42", ("42: 2 3 7",)),
            ('printf "PF_%d_%s\\n" 7 OK', ("PF_7_OK",)),
            ("numfmt --to=iec 2048", ("2.0K",)),
            ("Echo hello > /tmp/b64.txt", ()),
            ("base64 /tmp/b64.txt", ("aGVsbG8K",)),
            ("sha256sum /etc/hostname", ()),
            ("sha1sum /etc/hostname", ()),
            ("b2sum /etc/hostname", ()),
            ("cksum /etc/hostname", ()),
            ("stat /etc/hostname", ("File:", "/etc/hostname")),
            ("df -h", ("Size",)),
            ("du -s /etc", ("/etc",)),
            ("true", ()),
            ("test 3 -gt 2", ()),
            ("[ 5 -eq 5 ]", ()),
        ]
        for cmd, exps in core_checks:
            check(cmd, expects=exps)
        # Verify false returns non-zero (rc=1) without hanging
        check("false", expects=(), label="false")

        # 2. Companion GNU core tools
        print("\n=== [2/7] Companion GNU core tools ===")
        check("bc --version", expects=("bc 1.07.1",))
        check('Echo "6**7" | bc', expects=("42",), label="pipe bc 6*7")
        check("dc --version", expects=("GNU bc",))
        check('Echo "6 7 ** p" | dc', expects=("42",), label="pipe dc 6*7")
        check("ed --version", expects=("GNU ed",))
        check("which --version", expects=("GNU which",))
        check("/usr/bin/which sed", expects=("/usr/bin/sed",))
        check("which sed", expects=("/usr/bin/sed",))
        check("time --version", expects=("GNU Time",))
        check("time -p true", expects=("real",), label="time -p true")
        check("less --version", expects=("less 661",))
        check("clear -V", expects=("ncurses 6.5",))
        check("tput -V", expects=("ncurses 6.5",))

        # 3. Case-insensitive AmigaDOS execution
        print("\n=== [3/7] Case-insensitive AmigaDOS execution ===")
        check("ARCH", expects=("m68k",))
        check("HOSTNAME", expects=("amiga060",))
        check("UNAME -m", expects=("m68k",))
        check("SEQ 1 3", expects=("1", "2", "3"))

        # 4. AmigaDOS pipelines & redirection
        print("\n=== [4/7] AmigaDOS pipelines & redirection ===")
        check('Echo "one two three" | wc -w', expects=("3",), label="pipe wc -w")
        check('Echo "hello amiga" | tr a-z A-Z', expects=("HELLO AMIGA",), label="pipe tr upper")
        check("Type S:Startup-Sequence | head -n 2", expects=(), label="pipe head -n 2")
        check("Echo b > /ram/s.txt", expects=())
        check("Echo a >> /ram/s.txt", expects=())
        check("Echo b >> /ram/s.txt", expects=())
        _, sort_out = check("sort -u /ram/s.txt", expects=("a", "b"), label="sort -u")
        if sort_out.count("\nb\n") > 1:
            print("FAIL [sort -u]: duplicate 'b' found")
            failures += 1

        # 5. All 30 aliases + AmigaDOS mode + smart GNU delegation
        print("\n=== [5/7] Aliases, AmigaDOS mode, and smart GNU delegation ===")
        ok_al, alias_out = check("Alias", expects=(), label="Alias list")
        if ok_al:
            missing_aliases = []
            for gnu_name, dos_target in EXPECTED_ALIASES:
                pat = rf"(?im)^\s*{re.escape(gnu_name)}\s+{re.escape(dos_target)}\s*$"
                if not re.search(pat, alias_out):
                    # Fallback substring match in case formatting uses = or ->
                    if gnu_name not in alias_out or dos_target not in alias_out:
                        missing_aliases.append(f"{gnu_name} -> {dos_target}")
            if missing_aliases:
                print(f"FAIL [Alias completeness]: missing {missing_aliases}")
                failures += 1
            else:
                print(f"OK: all {len(EXPECTED_ALIASES)} GNU aliases present")

        # AmigaDOS mode
        check("Which cp", expects=("ALIAS cp -> Copy",), label="Which cp")
        check("pwd", expects=("SYS:",), label="pwd AmigaDOS")
        check("free", expects=("Available",), label="free AmigaDOS")
        check("ps", expects=(), label="ps AmigaDOS")
        check("df", expects=(), label="df AmigaDOS")
        check("ls /w", expects=(), label="ls /w AmigaDOS")
        check("mkdir RAM:g_ad_dir", expects=(), label="mkdir AmigaDOS")
        check("cp /etc/hostname RAM:g_ad_dir/h.txt", expects=(), label="cp AmigaDOS")
        check("cat RAM:g_ad_dir/h.txt", expects=("amiga060",), label="cat AmigaDOS")
        check("mv RAM:g_ad_dir/h.txt RAM:g_ad_dir/h2.txt", expects=(), label="mv AmigaDOS")
        check("rm RAM:g_ad_dir/h2.txt", expects=(), label="rm AmigaDOS")
        check("rmdir RAM:g_ad_dir", expects=(), label="rmdir AmigaDOS")

        # Smart GNU delegation
        check("ls -l /usr/bin/coreutils", expects=("coreutils",), label="ls -l GNU")
        check("cat -n /etc/hostname", expects=("1", "amiga060"), label="cat -n GNU")
        check("mkdir -p /tmp/gnu_a/b", expects=(), label="mkdir -p GNU")
        check("cp -a /etc/hostname /tmp/gnu_a/b/h", expects=(), label="cp -a GNU")
        check("cat /tmp/gnu_a/b/h", expects=("amiga060",), label="verify cp -a")
        check("rm -rf /tmp/gnu_a", expects=(), label="rm -rf GNU")
        check("grep -c LoadWB /sys/S/Startup-Sequence", expects=(), label="grep -c GNU")
        check("date +%Y", expects=("20",), label="date +%Y GNU")
        check("sleep 0.1", expects=(), label="sleep 0.1 GNU")
        check("Echo test > /tmp/ch_t", expects=())
        check("chmod +x /tmp/ch_t", expects=(), label="chmod +x GNU")
        check("rm -f /tmp/ch_t /tmp/b64.txt", expects=(), label="cleanup tmp")

        # 6. Bash smoke check
        print("\n=== [6/7] Bash smoke check ===")
        check(
            "/bin/bash -c \"arch && hostname && echo 21+21 | bc && which grep && ls /usr/bin/coreutils | wc -l\"",
            expects=("m68k", "amiga060", "42", "/usr/bin/grep", "1"),
            timeout_s=45,
            label="bash smoke",
        )

        # 7. Summary & MMU fault check
        print("\n=== [7/7] Checking MMU faults ===")
        mmu = q.mmu_faults()
        print(f"\n[gnu_core] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
