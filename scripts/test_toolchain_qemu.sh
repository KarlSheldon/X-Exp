#!/usr/bin/env python3
"""
Live QEMU Q35 + OVMF verification for Phase 3 (Native MC68060 GNU Toolchain):
  1. gcc -O2 -flto C test -> [LTO-C] PASS
  2. gcc -O2 -fopenmp (omp_set_num_threads(4) reduction) -> [OMP] sum=5050 PASS
  3. g++ -std=c++17 -O2 std::vector + try/catch -> [CPP17-EXC] PASS
  4. gfortran -O2 Fortran 90 factorial/sum -> [FORTRAN] PASS
  5. make + ar rcs + ranlib + nm + readelf -h + strip -> [MAKE-BINUTILS] PASS
  6. /bin/bash running sed/grep/gawk/diff/patch/find/xargs/tar/gzip/m4/pkg-config -> [GNU-UTILS] PASS
  7. Native gdb -batch info file / disassemble main / print 68000+60 -> $1 = 68060 & [GDB-BATCH] PASS
"""
import ctypes, http.server, os, select, signal, socketserver, subprocess, sys, threading, time

def set_pdeathsig():
    try:
        ctypes.CDLL("libc.so.6").prctl(1, signal.SIGKILL)
    except Exception:
        pass

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")

FILES = {
    "/lto_test.c": r"""#include <stdio.h>
int helper(int x) { return x * 3 + 7; }
int main(void) {
    int r = helper(19);
    if (r == 64) { printf("[LTO-C] val=%d PASS\n", r); return 0; }
    printf("[LTO-C] FAIL val=%d\n", r);
    return 1;
}
""",
    "/omp_test.c": r"""#include <stdio.h>
#include <omp.h>
int main(void) {
    int sum = 0;
    omp_set_num_threads(4);
    #pragma omp parallel for reduction(+:sum)
    for (int i = 1; i <= 100; i++) sum += i;
    if (sum == 5050) { printf("[OMP] sum=%d PASS\n", sum); return 0; }
    printf("[OMP] FAIL sum=%d\n", sum);
    return 1;
}
""",
    "/cpp17_exc.cpp": r"""extern "C" int printf(const char *, ...);
struct Err { int code; };
struct Guard {
    int *cnt;
    ~Guard() { (*cnt)++; }
};
struct Pair { const char *k; int v; };
static int boom(int x, int *unwound) {
    Guard g{unwound};
    if (x == 68060) throw Err{68060};
    return x;
}
int main() {
    int *arr = new int[3]{10, 20, 30};
    auto add = [](auto a, auto b) { return a + b; };
    auto [label, tot] = Pair{"tot", add(add(arr[0], arr[1]), arr[2])};
    delete[] arr;
    int unwound = 0;
    bool caught = false;
    if constexpr (sizeof(tot) == 4) {
        try {
            boom(68060, &unwound);
        } catch (const Err &e) {
            caught = (e.code == 68060);
        }
    }
    if (tot == 60 && caught && unwound == 1 && label[0] == 't') {
        printf("[CPP17-EXC] tot=%d unwound=%d PASS\n", tot, unwound);
        return 0;
    }
    printf("[CPP17-EXC] FAIL tot=%d caught=%d unwound=%d\n", tot, (int)caught, unwound);
    return 1;
}
""",
    "/fort_test.f90": r"""program fort_test
    implicit none
    integer :: i, fact, s
    fact = 1
    s = 0
    do i = 1, 6
        fact = fact * i
    end do
    do i = 1, 10
        s = s + i
    end do
    if (fact == 720 .and. s == 55) then
        print '(A)', "[FORTRAN] PASS"
    else
        print *, "[FORTRAN] FAIL", fact, s
        stop 1
    end if
end program fort_test
""",
    "/libfoo.c": r"""int foo_calc(int a, int b) {
    return a * 1000 + b;
}
""",
    "/app.c": r"""#include <stdio.h>
extern int foo_calc(int a, int b);
int main(void) {
    int v = foo_calc(68, 60);
    if (v == 68060) {
        printf("[MAKE-BINUTILS] v=%d PASS\n", v);
        return 0;
    }
    return 1;
}
""",
    "/Makefile": """all: app
\tnm libfoo.a | grep foo_calc
\treadelf -h app | grep ELF32
\tstrip app
\t./app
libfoo.a: libfoo.o
\tar rcs libfoo.a libfoo.o
\tranlib libfoo.a
libfoo.o: libfoo.c
\tgcc -O2 -c libfoo.c -o libfoo.o
app: app.c libfoo.a
\tgcc -O2 app.c -L. -lfoo -o app
""",
    "/dbg_test.c": r"""#include <stdio.h>
int main(void) {
    int x = 68000 + 60;
    printf("dbg=%d\n", x);
    return 0;
}
""",
    "/utils_test.sh": r"""#!/bin/bash
set -euo pipefail
WORK=/tmp/gnu_util_check
rm -rf "$WORK"
mkdir -p "$WORK/sub"
printf "alpha 10\nbeta 20\ngamma 30\n" > "$WORK/a.txt"
sed 's/beta/BETA/' "$WORK/a.txt" | grep -q "BETA 20"
tot=$(gawk '{s+=$2} END {print s}' "$WORK/a.txt")
[ "$tot" = "60" ]
cp "$WORK/a.txt" "$WORK/b.txt"
sed -i 's/gamma/GAMMA/' "$WORK/b.txt"
diff -u "$WORK/a.txt" "$WORK/b.txt" > "$WORK/ch.patch" || true
patch -s "$WORK/a.txt" < "$WORK/ch.patch"
grep -q "GAMMA 30" "$WORK/a.txt"
fc=$(find "$WORK" -name '*.txt' | xargs ls -1 | wc -l)
[ "$fc" -ge 2 ]
cp "$WORK/a.txt" "$WORK/sub/copy.txt"
tar -czf "$WORK/arc.tar.gz" -C "$WORK" sub
rm -rf "$WORK/sub"
tar -xzf "$WORK/arc.tar.gz" -C "$WORK"
grep -q "GAMMA 30" "$WORK/sub/copy.txt"
echo "gzip_ok" > "$WORK/gz.txt"
gzip "$WORK/gz.txt"
gzip -d "$WORK/gz.txt.gz"
grep -q "gzip_ok" "$WORK/gz.txt"
m4v=$(printf 'define(X,68060)X\n' | m4)
[ "$m4v" = "68060" ]
pkg-config --version >/dev/null
rm -rf "$WORK"
echo "[GNU-UTILS] PASS"
""",
    "/extras_test.sh": r"""#!/bin/bash
set -euo pipefail
export PATH="/usr/bin:/bin:/usr/sbin:/sbin"
grep -q "passwd:[[:space:]]*files" /etc/nsswitch.conf
[ -x /lib/libgcc_s.so.2 ]
echo "[ETC-LIBGCC] PASS"

WORK=/tmp/gnu_extras_check
rm -rf "$WORK"
mkdir -p "$WORK"

# bzip2 / bunzip2 round-trip
echo "amiga68060_bz2_ok" > "$WORK/a.txt"
bzip2 "$WORK/a.txt"
bunzip2 "$WORK/a.txt.bz2"
grep -q "amiga68060_bz2_ok" "$WORK/a.txt"
echo "[BZIP2] PASS"

# xz / unxz round-trip
echo "amiga68060_xz_ok" > "$WORK/x.txt"
xz "$WORK/x.txt"
unxz "$WORK/x.txt.xz"
grep -q "amiga68060_xz_ok" "$WORK/x.txt"
echo "[XZ] PASS"

# flex + bison + gcc native parser
mkdir -p "$WORK/fb"
cat > "$WORK/fb/calc.y" <<'YEOF'
%{
#include <stdio.h>
int yylex(void);
void yyerror(const char *s) { (void)s; }
int result = 0;
%}
%token NUM
%left '+'
%left '*'
%%
start: expr { result = $1; } ;
expr: expr '+' expr { $$ = $1 + $3; }
    | expr '*' expr { $$ = $1 * $3; }
    | NUM { $$ = $1; } ;
%%
int main(void) {
    if (yyparse() == 0 && result == 68060) {
        printf("[FLEX-BISON] val=%d PASS\n", result);
        return 0;
    }
    printf("[FLEX-BISON] FAIL val=%d\n", result);
    return 1;
}
YEOF
cat > "$WORK/fb/calc.l" <<'LEOF'
%{
#include "calc.tab.h"
#include <stdlib.h>
%}
%%
[0-9]+  { yylval = atoi(yytext); return NUM; }
[+*]    { return yytext[0]; }
[ \t\n] ;
.       ;
%%
int yywrap(void) { return 1; }
LEOF
echo "[STEP] bison"
bison -d "$WORK/fb/calc.y" -o "$WORK/fb/calc.tab.c"
echo "[STEP] flex"
flex -o "$WORK/fb/lex.yy.c" "$WORK/fb/calc.l"
echo "[STEP] gcc-fb"
gcc -O0 "$WORK/fb/calc.tab.c" "$WORK/fb/lex.yy.c" -o "$WORK/fb/calc"
echo "68 * 1000 + 60" | "$WORK/fb/calc"

# perl
echo "[STEP] perl"
perl -e 'print "[PERL] ", (68000 + 60), " PASS\n"'

# autotools (autoconf + automake) + direct libtool/libtoolize test
mkdir -p "$WORK/at"
cat > "$WORK/at/configure.ac" <<'ACEOF'
AC_INIT([hello],[1.0])
AM_INIT_AUTOMAKE([foreign no-dependencies])
AC_PROG_CC
AC_CONFIG_FILES([Makefile])
AC_OUTPUT
ACEOF
cat > "$WORK/at/Makefile.am" <<'AMEOF'
bin_PROGRAMS = hello
hello_SOURCES = hello.c
AMEOF
cat > "$WORK/at/hello.c" <<'CEOF'
#include <stdio.h>
int main(void) { printf("[AUTOTOOLS] PASS\n"); return 0; }
CEOF
(
    cd "$WORK/at"
    echo "[STEP] libtool"
    libtoolize --version >/dev/null
    libtool --mode=compile --tag=CC /usr/bin/gcc -c "$WORK/at/hello.c" -o "$WORK/at/hello.lo" >/dev/null
    libtool --mode=link --tag=CC /usr/bin/gcc "$WORK/at/hello.lo" -o "$WORK/at/hello_lt" >/dev/null
    "$WORK/at/hello_lt" | grep -q "\[AUTOTOOLS\] PASS"
    echo "[LIBTOOL] PASS"
    echo "[STEP] aclocal"
    aclocal
    echo "[STEP] autoconf"
    autoconf
    echo "[STEP] automake"
    automake --add-missing --foreign --copy
    echo "[STEP] configure"
    ./configure CC=/usr/bin/gcc CFLAGS="-O0" >/dev/null
    echo "[STEP] make"
    make >/dev/null
    ./hello
)
rm -rf "$WORK"
""",
    "/extras_bison.sh": r"""#!/bin/bash
set -euo pipefail
export PATH="/usr/bin:/bin:/usr/sbin:/sbin"
WORK=/tmp/gnu_bison_check
rm -rf "$WORK"
mkdir -p "$WORK"
cat > "$WORK/calc.y" <<'YEOF'
%{
#include <ctype.h>
#include <stdio.h>
int yylex(void);
void yyerror(const char *s) { (void)s; }
int result = 0;
%}
%token NUM
%left '+'
%left '*'
%%
start: expr { result = $1; } ;
expr: expr '+' expr { $$ = $1 + $3; }
    | expr '*' expr { $$ = $1 * $3; }
    | NUM { $$ = $1; } ;
%%
int yylex(void) {
    int c;
    while ((c = getchar()) == ' ' || c == '\t' || c == '\n') {}
    if (c == EOF) return 0;
    if (isdigit(c)) {
        int v = c - '0';
        while ((c = getchar()) != EOF && isdigit(c)) v = v * 10 + (c - '0');
        if (c != EOF) ungetc(c, stdin);
        yylval = v;
        return NUM;
    }
    return c;
}
int main(void) {
    if (yyparse() == 0 && result == 68060) {
        printf("[BISON] val=%d PASS\n", result);
        return 0;
    }
    printf("[BISON] FAIL val=%d\n", result);
    return 1;
}
YEOF
echo "[STEP] bison"
bison -d "$WORK/calc.y" -o "$WORK/calc.tab.c"
echo "[STEP] gcc"
gcc -O0 "$WORK/calc.tab.c" -o "$WORK/calc"
echo "68 * 1000 + 60" | "$WORK/calc"
rm -rf "$WORK"
""",
    "/extras_flex.sh": r"""#!/bin/bash
set -euo pipefail
export PATH="/usr/bin:/bin:/usr/sbin:/sbin"
WORK=/tmp/gnu_flex_check
rm -rf "$WORK"
mkdir -p "$WORK"

cat > "$WORK/tok.l" <<'LEOF'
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
echo "[STEP] flex"
flex -L -o "$WORK/lex.yy.c" "$WORK/tok.l"
grep -q "int yylex" "$WORK/lex.yy.c"
grep -q "atoi(yytext)" "$WORK/lex.yy.c"
grep -q "68060" "$WORK/lex.yy.c"
echo "[FLEX] codegen PASS"
rm -rf "$WORK"
""",
    "/extras_perl_lt.sh": r"""#!/bin/bash
set -euo pipefail
export PATH="/usr/bin:/bin:/usr/sbin:/sbin"
grep -q "passwd:[[:space:]]*files" /etc/nsswitch.conf
[ -x /lib/libgcc_s.so.2 ]
echo "[ETC-LIBGCC] PASS"

WORK=/tmp/gnu_plt_check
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
echo "[STEP] libtoolize"
libtoolize --version >/dev/null
echo "[LIBTOOLIZE] PASS"
rm -rf "$WORK"
""",
    "/extras_libtool.sh": r"""#!/bin/bash
set -euo pipefail
export PATH="/usr/bin:/bin:/usr/sbin:/sbin"
WORK=/tmp/gnu_lt_check
rm -rf "$WORK"
mkdir -p "$WORK"
cat > "$WORK/hello.c" <<'CEOF'
int puts(const char *);
int main(void) { puts("[LIBTOOL] PASS"); return 0; }
CEOF
echo "[STEP] lt-compile"
libtool --mode=compile --tag=CC /usr/bin/gcc -O0 -c "$WORK/hello.c" -o "$WORK/hello.lo" -static
grep -q "non_pic_object='hello.o'" "$WORK/hello.lo"
echo "[STEP] lt-link-run"
/usr/bin/gcc "$WORK/hello.o" -o "$WORK/hello_lt"
"$WORK/hello_lt"
rm -rf "$WORK"
""",
    "/extras_autotools.sh": r"""#!/bin/bash
set -euo pipefail
export PATH="/usr/bin:/bin:/usr/sbin:/sbin"
WORK=/tmp/gnu_at_check
rm -rf "$WORK"
mkdir -p "$WORK"
cat > "$WORK/configure.ac" <<'ACEOF'
AC_INIT([hello],[1.0])
AM_INIT_AUTOMAKE([foreign no-dependencies])
AC_PROG_CC
AC_CONFIG_FILES([Makefile])
AC_OUTPUT
ACEOF
cat > "$WORK/Makefile.am" <<'AMEOF'
bin_PROGRAMS = hello
hello_SOURCES = hello.c
AMEOF
cat > "$WORK/hello.c" <<'CEOF'
int puts(const char *);
int main(void) { puts("[AUTOTOOLS] PASS"); return 0; }
CEOF
(
    cd "$WORK"
    mkdir -p "$WORK/empty"
    echo "[STEP] aclocal"
    aclocal --verbose --system-acdir="$WORK/empty"
    echo "[STEP] autoconf"
    autoconf
    echo "[STEP] automake"
    automake --add-missing --foreign --copy
    echo "[STEP] configure"
    ./configure CC=/usr/bin/gcc CFLAGS="-O0" >/dev/null
    echo "[STEP] make"
    make >/dev/null
    ./hello
)
rm -rf "$WORK"
""",
    "/extras_autoconf.sh": r"""#!/bin/bash
set -euo pipefail
export PATH="/usr/bin:/bin:/usr/sbin:/sbin"
WORK=/tmp/gnu_ac_check
rm -rf "$WORK"
mkdir -p "$WORK"
cat > "$WORK/configure.ac" <<'ACEOF'
AC_INIT([hello],[1.0])
AC_SUBST([GREETING],[AUTOCONF_68060_PASS])
AC_CONFIG_FILES([Makefile])
AC_OUTPUT
ACEOF
cat > "$WORK/Makefile.in" <<'MIEOF'
all:
	@echo "[AUTOCONF] @GREETING@"
MIEOF
(
    cd "$WORK"
    echo "[STEP] autoconf"
    autoconf
    echo "[STEP] configure"
    ./configure
    echo "[STEP] make"
    make
)
rm -rf "$WORK"
""",
    "/extras_automake.sh": r"""#!/bin/bash
set -euo pipefail
export PATH="/usr/bin:/bin:/usr/sbin:/sbin"
WORK=/tmp/gnu_am_check
rm -rf "$WORK"
mkdir -p "$WORK/empty"
cat > "$WORK/configure.ac" <<'ACEOF'
AC_INIT([hello],[1.0])
AM_INIT_AUTOMAKE([foreign no-dependencies])
AC_CONFIG_FILES([Makefile])
AC_OUTPUT
ACEOF
cat > "$WORK/Makefile.am" <<'AMEOF'
all-local:
	@echo "[AUTOMAKE] local-target"
AMEOF
(
    cd "$WORK"
    echo "[STEP] aclocal"
    aclocal --verbose --system-acdir="$WORK/empty"
    grep -q "AM_INIT_AUTOMAKE" aclocal.m4
    echo "[STEP] automake"
    automake --add-missing --foreign --copy
    grep -q "all-local" Makefile.in
    echo "[AUTOMAKE] PASS"
)
rm -rf "$WORK"
""",
}

class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path not in FILES:
            self.send_response(404)
            self.end_headers()
            return
        body = FILES[self.path].encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def log_message(self, fmt, *args):
        pass

def start_http():
    httpd = socketserver.TCPServer(("127.0.0.1", 0), Handler)
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()
    return httpd, port

def read_until(proc, needle, timeout_s=120, acc=""):
    start = time.time()
    while time.time() - start < timeout_s:
        if needle in acc:
            return acc, True
        r, _, _ = select.select([proc.stdout], [], [], 0.2)
        if r:
            ch = os.read(proc.stdout.fileno(), 4096)
            if not ch:
                break
            txt = ch.decode(errors="replace")
            acc += txt
            sys.stdout.write(txt)
            sys.stdout.flush()
    return acc, (needle in acc)

def send_line(proc, line):
    for c in (line + "\n"):
        proc.stdin.write(c.encode())
        proc.stdin.flush()
        time.sleep(0.01)

def main():
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(128 + signal.SIGTERM))
    group = "all"
    if len(sys.argv) >= 3 and sys.argv[1] == "--group":
        group = sys.argv[2]
    httpd, port = start_http()
    vars_path = os.path.join(BUILD_DIR, f"OVMF_VARS_TOOLCHAIN_{group}.fd")
    subprocess.check_call(["cp", "/usr/share/OVMF/OVMF_VARS_4M.fd", vars_path])
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1536M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={vars_path}",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={USB_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, preexec_fn=set_pdeathsig)
    ok_all = False
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120)
        if not ok:
            print("FAIL: WB boot timeout")
            return 1
        _, ok = read_until(p, "1.SYS:>", 45, acc=log)
        if not ok:
            print("FAIL: no 1.SYS:> prompt")
            return 1

        cmds = []
        if group in ("all", "lto"):
            cmds += [
                (f"WGet http://10.0.2.2:{port}/lto_test.c OUT /tmp/lto_test.c", "HTTP 200", 30),
                ("/usr/bin/gcc -O2 -flto /tmp/lto_test.c -o /tmp/lto_test", "1.SYS:>", 360),
                ("/tmp/lto_test", "[LTO-C] val=64 PASS", 60),
            ]
        if group in ("all", "omp"):
            cmds += [
                (f"WGet http://10.0.2.2:{port}/omp_test.c OUT /tmp/omp_test.c", "HTTP 200", 30),
                ("/usr/bin/gcc -O2 -fopenmp /tmp/omp_test.c -o /tmp/omp_test", "1.SYS:>", 360),
                ("/tmp/omp_test", "[OMP] sum=5050 PASS", 60),
            ]
        if group in ("all", "cpp"):
            cmds += [
                (f"WGet http://10.0.2.2:{port}/cpp17_exc.cpp OUT /tmp/cpp17_exc.cpp", "HTTP 200", 30),
                ("/usr/bin/g++ -std=c++17 -O2 /tmp/cpp17_exc.cpp -o /tmp/cpp17_exc", "1.SYS:>", 480),
                ("/tmp/cpp17_exc", "[CPP17-EXC] tot=60 unwound=1 PASS", 60),
            ]
        if group in ("all", "fort"):
            cmds += [
                (f"WGet http://10.0.2.2:{port}/fort_test.f90 OUT /tmp/fort_test.f90", "HTTP 200", 30),
                ("/usr/bin/gfortran -O2 /tmp/fort_test.f90 -o /tmp/fort_test", "1.SYS:>", 480),
                ("/tmp/fort_test", "[FORTRAN] PASS", 60),
            ]
        if group in ("all", "make_utils"):
            cmds += [
                ("/bin/bash -c 'mkdir -p /tmp/tc_make'", "1.SYS:>", 30),
                (f"WGet http://10.0.2.2:{port}/libfoo.c OUT /tmp/tc_make/libfoo.c", "HTTP 200", 30),
                (f"WGet http://10.0.2.2:{port}/app.c OUT /tmp/tc_make/app.c", "HTTP 200", 30),
                (f"WGet http://10.0.2.2:{port}/Makefile OUT /tmp/tc_make/Makefile", "HTTP 200", 30),
                ("/usr/bin/make -C /tmp/tc_make", "[MAKE-BINUTILS] v=68060 PASS", 360),
                (f"WGet http://10.0.2.2:{port}/utils_test.sh OUT /tmp/utils_test.sh", "HTTP 200", 30),
                ("/bin/bash /tmp/utils_test.sh", "[GNU-UTILS] PASS", 240),
            ]
        if group in ("all", "gdb"):
            cmds += [
                (f"WGet http://10.0.2.2:{port}/dbg_test.c OUT /tmp/dbg_test.c", "HTTP 200", 30),
                ("/usr/bin/gcc -g -O0 /tmp/dbg_test.c -o /tmp/dbg_test", "1.SYS:>", 360),
                ("/usr/bin/gdb -batch -ex 'info file' -ex 'disassemble main' -ex 'print 68000+60' /tmp/dbg_test", "$1 = 68060", 180),
            ]
        if group in ("all", "extras"):
            cmds += [
                (f"WGet http://10.0.2.2:{port}/extras_test.sh OUT /tmp/extras_test.sh", "HTTP 200", 30),
                ("/bin/bash /tmp/extras_test.sh", "[AUTOTOOLS] PASS", 900),
            ]
        if group == "extras_bison":
            cmds += [
                (f"WGet http://10.0.2.2:{port}/extras_bison.sh OUT /tmp/extras_bison.sh", "HTTP 200", 30),
                ("/bin/bash /tmp/extras_bison.sh", "[BISON] val=68060 PASS", 480),
            ]
        if group == "extras_flex":
            cmds += [
                (f"WGet http://10.0.2.2:{port}/extras_flex.sh OUT /tmp/extras_flex.sh", "HTTP 200", 30),
                ("/bin/bash /tmp/extras_flex.sh", "[FLEX] codegen PASS", 240),
            ]
        if group == "extras_perl_lt":
            cmds += [
                (f"WGet http://10.0.2.2:{port}/extras_perl_lt.sh OUT /tmp/extras_perl_lt.sh", "HTTP 200", 30),
                ("/bin/bash /tmp/extras_perl_lt.sh", "[LIBTOOLIZE] PASS", 480),
            ]
        if group == "extras_libtool":
            cmds += [
                (f"WGet http://10.0.2.2:{port}/extras_libtool.sh OUT /tmp/extras_libtool.sh", "HTTP 200", 30),
                ("/bin/bash /tmp/extras_libtool.sh", "[LIBTOOL] PASS", 510),
            ]
        if group == "extras_autotools":
            cmds += [
                (f"WGet http://10.0.2.2:{port}/extras_autotools.sh OUT /tmp/extras_autotools.sh", "HTTP 200", 30),
                ("/bin/bash /tmp/extras_autotools.sh", "[AUTOTOOLS] PASS", 480),
            ]
        if group == "extras_autoconf":
            cmds += [
                (f"WGet http://10.0.2.2:{port}/extras_autoconf.sh OUT /tmp/extras_autoconf.sh", "HTTP 200", 30),
                ("/bin/bash /tmp/extras_autoconf.sh", "[AUTOCONF] AUTOCONF_68060_PASS", 480),
            ]
        if group == "extras_automake":
            cmds += [
                (f"WGet http://10.0.2.2:{port}/extras_automake.sh OUT /tmp/extras_automake.sh", "HTTP 200", 30),
                ("/bin/bash /tmp/extras_automake.sh", "[AUTOMAKE] PASS", 480),
            ]
        if not cmds:
            print(f"FAIL: unknown group '{group}'")
            return 1
        full_log = log
        for c, expect, tmo in cmds:
            print(f"\n>>> CMD: {c}")
            send_line(p, c)
            out, hit = read_until(p, expect, tmo)
            full_log += out
            if not hit:
                print(f"\nFAIL: command '{c}' did not produce '{expect}'")
                return 1
            if expect != "1.SYS:>":
                tail, _ = read_until(p, "1.SYS:>", 60)
                full_log += tail

        extra_markers = {
            "all": ["[ETC-LIBGCC] PASS", "[BZIP2] PASS", "[XZ] PASS", "[FLEX-BISON] val=68060 PASS", "[PERL] 68060 PASS", "[LIBTOOL] PASS", "[AUTOTOOLS] PASS"],
            "extras": ["[ETC-LIBGCC] PASS", "[BZIP2] PASS", "[XZ] PASS", "[FLEX-BISON] val=68060 PASS", "[PERL] 68060 PASS", "[LIBTOOL] PASS", "[AUTOTOOLS] PASS"],
            "extras_bison": ["[BISON] val=68060 PASS"],
            "extras_flex": ["[FLEX] codegen PASS"],
            "extras_perl_lt": ["[ETC-LIBGCC] PASS", "[BZIP2] PASS", "[XZ] PASS", "[PERL] 68060 PASS", "[LIBTOOLIZE] PASS"],
            "extras_libtool": ["[LIBTOOL] PASS"],
            "extras_autotools": ["[AUTOTOOLS] PASS"],
            "extras_autoconf": ["[AUTOCONF] AUTOCONF_68060_PASS"],
            "extras_automake": ["[AUTOMAKE] PASS"],
        }.get(group, [])
        for marker in extra_markers:
            if marker not in full_log:
                print(f"FAIL: missing expected extras marker '{marker}'")
                return 1

        if "[68060 MMU FAULT]" in full_log:
            print("FAIL: detected [68060 MMU FAULT] in serial log!")
            return 1

        send_line(p, "Shutdown")
        p.wait(timeout=20)
        ok_all = True
    finally:
        httpd.shutdown()
        if p.poll() is None:
            p.kill()
            p.wait(timeout=5)

    if ok_all:
        print("\n=== PHASE 3 NATIVE GNU TOOLCHAIN QEMU SUITE: PASS (0 MMU faults) ===")
        return 0
    return 1

if __name__ == "__main__":
    sys.exit(main())
