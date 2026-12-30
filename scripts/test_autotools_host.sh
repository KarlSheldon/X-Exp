#!/usr/bin/env python3
"""
Fast native MC68060 JIT end-to-end verification for GNU extras & autotools:
  - /etc/nsswitch.conf and /lib/libgcc_s.so.2
  - bzip2 / bunzip2, xz / unxz
  - perl
  - flex + gcc + run
  - bison + gcc + run
  - libtool compile + link + run
  - full aclocal + autoconf + automake + ./configure + make + ./hello

Uses build/linux-full/run_68060_host on a temporary copy of the USB image
so the master AmigaOS68k-AmigaDOS-USB.img is never modified.
"""
import base64
import os
import shutil
import subprocess
import sys

REPO_ROOT = "/home/antigravity/AmigaDev"
BUILD_DIR = os.path.join(REPO_ROOT, "build", "linux-full")
RUNNER = os.path.join(BUILD_DIR, "run_68060_host")
ROM = os.path.join(BUILD_DIR, "kickstart31.rom")
EXT = os.path.join(BUILD_DIR, "kickstart31_ext.rom")
USB_SRC = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
USB_TMP = "/tmp/amiga_usb_host_at.img"

GUEST_SCRIPT = r"""#!/bin/bash
set -euo pipefail
export PATH="/usr/bin:/bin:/usr/sbin:/sbin"

grep -q "passwd:[[:space:]]*files" /etc/nsswitch.conf
[ -x /lib/libgcc_s.so.2 ]
echo "[ETC-LIBGCC] PASS"

WORK=/tmp/gnu_host_extras
rm -rf "$WORK"
mkdir -p "$WORK"

echo "amiga68060_bz2_ok" > "$WORK/a.txt"
bzip2 "$WORK/a.txt"
bunzip2 "$WORK/a.txt.bz2"
grep -q "amiga68060_bz2_ok" "$WORK/a.txt"
echo "[BZIP2] PASS"

echo "amiga68060_xz_ok" > "$WORK/x.txt"
xz "$WORK/x.txt"
unxz "$WORK/x.txt.xz"
grep -q "amiga68060_xz_ok" "$WORK/x.txt"
echo "[XZ] PASS"

echo "[STEP] perl"
perl -e 'print "[PERL] ", (68000 + 60), " PASS\n"'

echo "[STEP] flex"
mkdir -p "$WORK/flex"
cat > "$WORK/flex/tok.l" <<'LEOF'
%option noyywrap noinput nounput nounistd batch never-interactive
%{
#include <stdio.h>
#include <stdlib.h>
static int vals[3];
static int nvals = 0;
%}
%%
[0-9]+  { if (nvals < 3) vals[nvals++] = atoi(yytext); }
[ \t\n]+ ;
.       ;
%%
int main(void) {
    yylex();
    int r = (nvals == 3) ? (vals[0] * vals[1] + vals[2]) : -1;
    if (r == 68060) { printf("[FLEX] val=%d PASS\n", r); return 0; }
    printf("[FLEX] FAIL val=%d\n", r);
    return 1;
}
LEOF
flex -L -o "$WORK/flex/lex.yy.c" "$WORK/flex/tok.l"
gcc -O0 -pipe "$WORK/flex/lex.yy.c" -o "$WORK/flex/tok"
echo "68 1000 60" | "$WORK/flex/tok"

echo "[STEP] bison"
mkdir -p "$WORK/bison"
cat > "$WORK/bison/calc.y" <<'YEOF'
%{
#include <stdio.h>
#include <ctype.h>
static int result = 0;
int yylex(void) {
    int c;
    while ((c = getchar()) == ' ' || c == '\t' || c == '\n') {}
    if (c == EOF) return 0;
    if (isdigit(c)) {
        int v = c - '0';
        while (isdigit(c = getchar())) v = v * 10 + (c - '0');
        ungetc(c, stdin);
        extern int yylval;
        yylval = v;
        return 258;
    }
    return c;
}
void yyerror(const char *s) { fprintf(stderr, "yyerror: %s\n", s); }
%}
%token NUM
%left '+'
%left '*'
%%
line: expr { result = $1; } ;
expr: NUM          { $$ = $1; }
    | expr '+' expr { $$ = $1 + $3; }
    | expr '*' expr { $$ = $1 * $3; }
    ;
%%
int main(void) {
    if (yyparse() == 0 && result == 68060) {
        printf("[BISON] val=%d PASS\n", result);
        return 0;
    }
    printf("[BISON] FAIL val=%d\n", result);
    return 1;
}
YEOF
bison -d "$WORK/bison/calc.y" -o "$WORK/bison/calc.tab.c"
gcc -O0 "$WORK/bison/calc.tab.c" -o "$WORK/bison/calc"
echo "68 * 1000 + 60" | "$WORK/bison/calc"

echo "[STEP] libtool"
mkdir -p "$WORK/lt"
cat > "$WORK/lt/hello.c" <<'CEOF'
int puts(const char *);
int main(void) { puts("[LIBTOOL] PASS"); return 0; }
CEOF
libtool --mode=compile --tag=CC /usr/bin/gcc -O0 -c "$WORK/lt/hello.c" -o "$WORK/lt/hello.lo" -static
grep -q "non_pic_object='hello.o'" "$WORK/lt/hello.lo"
/usr/bin/gcc "$WORK/lt/hello.o" -o "$WORK/lt/hello_lt"
"$WORK/lt/hello_lt"

echo "[STEP] autotools"
AT=/tmp/gnu_at_check
rm -rf "$AT"
mkdir -p "$AT/empty"
cat > "$AT/configure.ac" <<'ACEOF'
AC_INIT([hello],[1.0])
AM_INIT_AUTOMAKE([foreign no-dependencies])
AC_PROG_CC
AC_CONFIG_FILES([Makefile])
AC_OUTPUT
ACEOF
cat > "$AT/Makefile.am" <<'AMEOF'
bin_PROGRAMS = hello
hello_SOURCES = hello.c
AMEOF
cat > "$AT/hello.c" <<'CEOF'
int puts(const char *);
int main(void) { puts("[AUTOTOOLS] PASS"); return 0; }
CEOF
(
    cd "$AT"
    echo "[STEP] aclocal"
    aclocal --verbose --system-acdir="$AT/empty"
    echo "[STEP] autoconf"
    autoconf
    echo "[STEP] automake"
    automake --add-missing --foreign --copy
    echo "[STEP] configure"
    ./configure CC=/usr/bin/gcc CFLAGS="-O0"
    echo "[STEP] make"
    make
    ./hello
)
rm -rf "$AT" "$WORK"
echo "[HOST-EXTRAS-ALL] PASS"
"""

MARKERS = [
    "[ETC-LIBGCC] PASS",
    "[BZIP2] PASS",
    "[XZ] PASS",
    "[PERL] 68060 PASS",
    "[FLEX] val=68060 PASS",
    "[BISON] val=68060 PASS",
    "[LIBTOOL] PASS",
    "[AUTOTOOLS] PASS",
    "[HOST-EXTRAS-ALL] PASS",
]


def main() -> int:
    max_insns = os.environ.get("MAX_INSNS", "200000000000")
    b64 = base64.b64encode(GUEST_SCRIPT.encode("utf-8")).decode("ascii")
    chunks = [b64[i:i + 100] for i in range(0, len(b64), 100)]

    cmds = []
    for idx, ch in enumerate(chunks):
        redir = ">" if idx == 0 else ">>"
        cmds.extend(["--cmd", f"/bin/bash -c 'printf \"%s\" \"{ch}\" {redir} /tmp/at.b64'"])
    cmds.extend(["--cmd", "/bin/bash -c 'base64 -d /tmp/at.b64 > /tmp/at.sh && /bin/bash /tmp/at.sh'"])
    cmds.extend(["--cmd", "Shutdown"])

    if os.path.exists(USB_TMP):
        os.unlink(USB_TMP)
    shutil.copy2(USB_SRC, USB_TMP)

    full_out = []
    try:
        cmd = [
            RUNNER,
            "--rom", ROM,
            "--ext", EXT,
            "--disk", USB_TMP,
            "--ram-mb", "256",
            "--max-insns", max_insns,
            *cmds,
        ]
        print(f"[test_autotools_host] Running with {len(chunks)} b64 chunks, max_insns={max_insns}")
        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            errors="replace",
            bufsize=1,
        )
        try:
            assert proc.stdout is not None
            for line in proc.stdout:
                full_out.append(line)
                sys.stdout.write(line)
                sys.stdout.flush()
            rc = proc.wait(timeout=300)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
            print("\nFAIL: run_68060_host timed out after 300s")
            return 1
    finally:
        if os.path.exists(USB_TMP):
            os.unlink(USB_TMP)

    text = "".join(full_out)
    if "[68060 MMU FAULT]" in text:
        print("\nFAIL: detected [68060 MMU FAULT]!")
        return 1
    if rc != 0:
        print(f"\nFAIL: run_68060_host exited with rc={rc}")
        return rc
    missing = [m for m in MARKERS if m not in text]
    if missing:
        print(f"\nFAIL: missing markers: {missing}")
        return 1
    print("\nALL HOST EXTRAS & AUTOTOOLS CHECKS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
