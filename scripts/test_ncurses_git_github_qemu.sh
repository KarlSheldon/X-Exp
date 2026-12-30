#!/usr/bin/env python3
"""Live QEMU verification for:
  1. Full GNU ncurses 6.5 (panel/menu/form/widec/terminfo/progs/pkg-config/gcc)
  2. Full upstream git 2.47.1 (init/config/add/commit/branch/merge/tag/stash/
     diff/log/archive/fsck/file:// clone/push/pull + curl/HTTPS helper check)
  3. Native MC68060 AmI x64 GitHub 1.0 GUI (toolbar + window pull-down menus,
     --self-test, ARexx AMIGITHUB.1, Workbench async launcher, screenshots)
"""
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
SUM_RE = re.compile(r"SUMMARY\s+pass=(\d+)\s+fail=(\d+)")


def main():
    q = QemuSession(mem="2048M", tag=f"nc_git_gh_{os.getpid()}", smp=4, echo=True)
    failures = 0

    def check(cmd, expects=(), timeout_s=60, label=None):
        nonlocal failures
        assert len(cmd) < 350, f"cmd too long ({len(cmd)}): {cmd}"
        ok, msg, out = q.run(cmd, expects=expects, timeout_s=timeout_s)
        if not ok:
            print(f"FAIL [{label or cmd}]: {msg}")
            failures += 1
        return ok, out

    def write_lines(path, lines):
        check(f"rm -f {path}", expects=(), timeout_s=15)
        for i, line in enumerate(lines):
            esc = line.replace("*", "**").replace('"', '*"')
            redir = ">" if i == 0 else ">>"
            check(f'Echo "{esc}" {redir} {path}', expects=(), timeout_s=15)

    mode = sys.argv[1] if len(sys.argv) > 1 else "all"
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        # ------------------------------------------------------------------
        # 1. Full GNU ncurses 6.5 verification
        # ------------------------------------------------------------------
        if mode in ("all", "ncurses"):
            print("\n=== [1/3] GNU ncurses 6.5 ===")
            ok_nc, out_nc = check("/Tests/test_ncurses", expects=("SUMMARY",), timeout_s=120)
            if ok_nc:
                m = SUM_RE.search(out_nc)
                if not m:
                    print("FAIL [test_ncurses]: could not parse SUMMARY")
                    failures += 1
                else:
                    passed, failed = int(m.group(1)), int(m.group(2))
                    if failed != 0 or passed == 0:
                        print(f"FAIL [test_ncurses]: {passed} passed, {failed} failed")
                        failures += 1
                    else:
                        print(f"OK [test_ncurses]: {passed} passed, 0 failed")

            check("/usr/bin/tput -Tvt100 cols", expects=("80",), label="tput cols")
            check("/usr/bin/infocmp vt100", expects=("vt100", "am"), label="infocmp vt100")
            check("/usr/bin/infocmp amiga-aix", expects=("amiga-aix",), label="infocmp amiga-aix")
            check("/usr/bin/toe > /tmp/toe.txt", expects=(), timeout_s=240, label="toe dump")
            check("grep -m 3 vt100 /tmp/toe.txt", expects=("vt100",), label="toe grep vt100")
            check("wc -l /tmp/toe.txt", expects=(), label="toe count")
            check("rm -f /tmp/toe.txt", expects=())
            check("/usr/bin/clear", expects=(), label="clear")
            check("/usr/bin/tic -V", expects=("ncurses 6.5",), label="tic -V")
            check(
                "pkg-config --modversion ncursesw panelw menuw formw ncurses tinfo termcap",
                expects=("6.5",),
                timeout_s=60,
                label="pkg-config ncurses",
            )
            check(
                "pkg-config --libs ncursesw panelw menuw formw",
                expects=("-lncursesw", "-lpanelw", "-lmenuw", "-lformw"),
                timeout_s=60,
                label="pkg-config libs",
            )

            # On-target gcc compile + link + run against shared libncursesw
            write_lines("/tmp/nc_smoke.c", [
                "#include <stdio.h>",
                "#include <ncurses.h>",
                "int main(void) {",
                '    printf("NCVER=%s\\n", curses_version());',
                "    return 0;",
                "}",
            ])
            check(
                "/usr/bin/gcc -O0 /tmp/nc_smoke.c -lncursesw -o /tmp/nc_smoke",
                expects=(),
                timeout_s=360,
                label="on-target gcc -lncursesw",
            )
            check("/tmp/nc_smoke", expects=("NCVER=ncurses 6.5",), timeout_s=60, label="run nc_smoke")
            check("rm -f /tmp/nc_smoke /tmp/nc_smoke.c", expects=())

        # ------------------------------------------------------------------
        # 2. Upstream git 2.47.1 verification
        # ------------------------------------------------------------------
        if mode in ("all", "git", "git_gui"):
            print("\n=== [2/3] Git 2.47.1 ===")
            check("/usr/bin/git --version", expects=("git version 2.47.1",), timeout_s=60, label="git --version")
            check("SYS:C/git --version", expects=("git version 2.47.1",), timeout_s=60, label="SYS:C/git --version")
            check("/usr/bin/git --exec-path", expects=("/usr/libexec/git-core",), timeout_s=60, label="git --exec-path")
            check("ls -l /usr/libexec/git-core/git-remote-https", expects=("git-remote-http",), timeout_s=30, label="git-remote-https")
            check("git --no-pager config --system --list", expects=("defaultbranch=main",), timeout_s=60, label="system gitconfig")

            # Create bare remote + demo repo for both CLI tests and AmI x64 GitHub GUI screenshots
            check("rm -rf /tmp/gh_remote.git /tmp/gh_demo /tmp/gh_clone /tmp/gh_arch.tar", expects=(), timeout_s=30)
            check("git init --bare -b main /tmp/gh_remote.git", expects=("Initialized empty Git repository",), timeout_s=120)
            check("mkdir -p /tmp/gh_demo", expects=(), timeout_s=30)
            check("git -C /tmp/gh_demo init -b main", expects=("Initialized empty Git repository",), timeout_s=120)
            check('git -C /tmp/gh_demo config user.name "AmI x64 Developer"', expects=(), timeout_s=60)
            check('git -C /tmp/gh_demo config user.email "dev@aix.local"', expects=(), timeout_s=60)
            check("git -C /tmp/gh_demo remote add origin file:///tmp/gh_remote.git", expects=(), timeout_s=60)

            write_lines("/tmp/gh_demo/README.md", [
                "# AmI x64 68060 Demo",
                "Native MC68060 Git 2.47.1 + ncurses 6.5 + AmI x64 GitHub 1.0.",
                "Built with toolbar.library and window pull-down menus.",
            ])
            write_lines("/tmp/gh_demo/hello.c", [
                "#include <stdio.h>",
                "int main(void) {",
                '    puts("Hello from Amiga 68060!");',
                "    return 0;",
                "}",
            ])
            check("git -C /tmp/gh_demo add README.md hello.c", expects=(), timeout_s=120)
            check('git -C /tmp/gh_demo commit -m "Initial commit: AmI x64 demo project"', expects=("Initial commit",), timeout_s=120)

            # Branch + commit + merge + tag for graph history visualization
            check("git -C /tmp/gh_demo checkout -b feature/toolbar", expects=("Switched to a new branch",), timeout_s=120)
            write_lines("/tmp/gh_demo/toolbar.txt", [
                "GlowIcon docked top toolbar (14 buttons)",
                "Window-attached pull-down menu bar (6 menus)",
            ])
            check("git -C /tmp/gh_demo add toolbar.txt", expects=(), timeout_s=120)
            check('git -C /tmp/gh_demo commit -m "Add toolbar and menu notes"', expects=("toolbar",), timeout_s=120)
            check("git -C /tmp/gh_demo checkout main", expects=("Switched to branch",), timeout_s=120)
            write_lines("/tmp/gh_demo/CHANGELOG.md", [
                "## 1.0.0",
                "- Full GNU ncurses 6.5 widec + panel/menu/form",
                "- Full upstream Git 2.47.1 + libcurl HTTPS",
            ])
            check("git -C /tmp/gh_demo add CHANGELOG.md", expects=(), timeout_s=120)
            check('git -C /tmp/gh_demo commit -m "Add CHANGELOG for v1.0.0"', expects=("CHANGELOG",), timeout_s=120)
            check('git -C /tmp/gh_demo merge --no-ff feature/toolbar -m "Merge feature/toolbar into main"',
                  expects=("Merge made",), timeout_s=120)
            check("git -C /tmp/gh_demo tag -a v1.0.0 -m v1.0.0", expects=(), timeout_s=120)

            # Push/clone/pull via file:// bare remote
            check("git -C /tmp/gh_demo push -u origin main --tags", expects=("new branch",), timeout_s=180)
            check("git clone file:///tmp/gh_remote.git /tmp/gh_clone", expects=("Cloning into",), timeout_s=180)
            check("git --no-pager -c color.ui=false -C /tmp/gh_clone log --oneline -n 5",
                  expects=("Merge feature/toolbar", "Initial commit"), timeout_s=90)
            check("git -C /tmp/gh_clone pull origin main", expects=("Already up to date",), timeout_s=120)

            # Plumbing, archive, fsck, stash
            check("git -C /tmp/gh_demo rev-parse --short HEAD", expects=(), timeout_s=60)
            check("git -C /tmp/gh_demo ls-files", expects=("README.md", "hello.c", "toolbar.txt"), timeout_s=60)
            check("git -C /tmp/gh_demo cat-file -t HEAD", expects=("commit",), timeout_s=60)
            check("git -C /tmp/gh_demo archive --format=tar -o /tmp/gh_arch.tar HEAD", expects=(), timeout_s=90)
            check("git -C /tmp/gh_demo fsck --full", expects=(), timeout_s=120)

            # Stash roundtrip + leave unstaged diff for AmI x64 GitHub Changes view
            write_lines("/tmp/gh_demo/hello.c", [
                "#include <stdio.h>",
                "int main(void) {",
                '    puts("Hello from Amiga 68060 + Git 2.47.1!");',
                '    puts("Unstaged diff visible in AmI x64 GitHub Changes view.");',
                "    return 0;",
                "}",
            ])
            check("git -C /tmp/gh_demo stash push -m temp_stash", expects=("Saved working directory",), timeout_s=120)
            check("git -C /tmp/gh_demo stash pop", expects=("Dropped refs/stash",), timeout_s=120)
            check("git -C /tmp/gh_demo status --short", expects=("M hello.c",), timeout_s=90)
            check("git --no-pager -c color.ui=false -C /tmp/gh_demo diff",
                  expects=("+    puts(\"Hello from Amiga 68060 + Git 2.47.1!\");",), timeout_s=90)

        # ------------------------------------------------------------------
        # 3. AmI x64 GitHub 1.0 GUI verification + screenshots
        # ------------------------------------------------------------------
        if mode in ("all", "gui", "git_gui"):
            print("\n=== [3/3] AmI x64 GitHub 1.0 GUI ===")
            check("/usr/bin/amigithub --self-test", expects=("[AMIGITHUB-SELFTEST] PASS",), timeout_s=60)
            check("/usr/bin/GitHub --version", expects=("AmI x64 GitHub 1.0",), timeout_s=30)
            check("/usr/bin/AiXGitHub --version", expects=("AmI x64 GitHub 1.0",), timeout_s=30)
            check("/usr/bin/ghgui --version", expects=("AmI x64 GitHub 1.0",), timeout_s=30)

            if mode == "gui":
                check("mkdir -p /tmp/gh_demo", expects=(), timeout_s=20)
                check("git -C /tmp/gh_demo init -b main", expects=("Initialized empty Git repository",), timeout_s=90)
                check('git -C /tmp/gh_demo config user.name "AmI x64 Developer"', expects=(), timeout_s=60)
                check('git -C /tmp/gh_demo config user.email "dev@aix.local"', expects=(), timeout_s=60)
                write_lines("/tmp/gh_demo/hello.c", [
                    "#include <stdio.h>",
                    "int main(void) {",
                    '    puts("Hello from Amiga 68060!");',
                    "    return 0;",
                    "}",
                ])
                check("git -C /tmp/gh_demo add hello.c", expects=(), timeout_s=90)
                check('git -C /tmp/gh_demo commit -m "Initial commit: AmI x64 demo"', expects=("Initial commit",), timeout_s=90)
                write_lines("/tmp/gh_demo/hello.c", [
                    "#include <stdio.h>",
                    "int main(void) {",
                    '    puts("Hello from Amiga 68060 + Git 2.47.1!");',
                    '    puts("Unstaged diff in AmI x64 GitHub Changes view.");',
                    "    return 0;",
                    "}",
                ])
                check("git -c color.ui=false -C /tmp/gh_demo status --short", expects=("M hello.c",), timeout_s=60)

            def snap_gui(name, extra_args, must_tokens=()):
                nonlocal failures
                cmd = f"/usr/bin/amigithub --repo /tmp/gh_demo {extra_args} --hold-ms 3200"
                q.send(cmd)
                out_r, ok_r = q.read_until("[AMIGITHUB-READY]", 180)
                if not ok_r:
                    print(f"FAIL [{name}]: did not emit [AMIGITHUB-READY]: {out_r!r}")
                    failures += 1
                time.sleep(1.0)
                q.screenshot(PNG_DIR, name)
                out_p, ok_p = q.read_until("1.SYS:>", 45)
                if not ok_p:
                    print(f"FAIL [{name}]: did not return to 1.SYS:> after --hold-ms")
                    failures += 1
                full = out_r + out_p
                for tok in must_tokens:
                    if tok not in full:
                        print(f"FAIL [{name}]: missing token {tok!r} in output")
                        failures += 1

            snap_gui(
                "amigithub_dashboard",
                '--rexx-cmd "STATUS"',
                ("port=AMIGITHUB.1", "[AMIGITHUB-RX] STATUS => rc=0"),
            )
            snap_gui(
                "amigithub_history_light",
                '--rexx-cmd "VIEW history" --rexx-cmd "THEME GitHub Light"',
                ("port=AMIGITHUB.1", "[AMIGITHUB-RX] VIEW history => rc=0", "GitHub Light"),
            )
            if mode != "gui":
                snap_gui(
                    "amigithub_changes",
                    '--rexx-cmd "VIEW changes"',
                    ("port=AMIGITHUB.1", "[AMIGITHUB-RX] VIEW changes => rc=0"),
                )
                snap_gui(
                    "amigithub_branches",
                    '--rexx-cmd "VIEW branches" --rexx-cmd "THEME GitHub Dark"',
                    ("port=AMIGITHUB.1", "[AMIGITHUB-RX] VIEW branches => rc=0", "GitHub Dark"),
                )

            # Verify async Workbench launcher (`GitHub /tmp/gh_demo`)
            q.send("GitHub /tmp/gh_demo")
            out_w, ok_w = q.read_until("[AMIGITHUB-READY]", 180)
            out_w2, _ = q.read_until("git=", 15) if ok_w else ("", False)
            out_w_full = out_w + out_w2
            if not ok_w or "port=AMIGITHUB.1" not in out_w_full:
                print(f"FAIL: async GitHub launcher unexpected READY: {out_w_full!r}")
                failures += 1
            time.sleep(0.5)

        mmu = q.mmu_faults()
        print(f"\n[nc_git_gh:{mode}] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
