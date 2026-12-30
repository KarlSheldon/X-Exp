#!/usr/bin/env python3
r"""
Live QEMU Q35 + OVMF verification for Milestone 2:
  - NSLookup localhost -> 127.0.0.1
  - WGet test_posix_conc.c & test_cpp17.cpp over SLIRP HTTP
  - Native /usr/bin/gcc -O0 -pthread compilation & execution:
      * 4 pthreads + pthread_mutex_t + pthread_cond_t barrier + pthread_join (sum == 800)
      * sigaction(SIGUSR1) + raise(SIGUSR1) + real rt_sigreturn trampoline
      * fork() + kill(SIGTERM) + waitpid() (WIFSIGNALED && WTERMSIG == SIGTERM)
  - Native /usr/bin/g++ -std=c++17 -O0 compilation & execution:
      * <cstdio>, <type_traits>, <utility>, structured bindings, generic lambdas, new/delete
  - /usr/bin/glibc_compliance_test_dyn (30/30 regression)
"""
import ctypes, http.server, os, select, signal, socketserver, subprocess, sys, threading, time

def set_pdeathsig():
    try:
        ctypes.CDLL("libc.so.6").prctl(1, signal.SIGKILL)
    except Exception:
        pass

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")

CONC_TEST_C = r"""#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>

#define NTHREADS 4
#define ITERS    200

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_cv = PTHREAD_COND_INITIALIZER;
static int g_ready = 0;
static int g_sum = 0;
static volatile sig_atomic_t g_sig_got = 0;

static void sigusr1_handler(int sig) {
    if (sig == SIGUSR1) g_sig_got = 1;
}

static void *worker(void *arg) {
    (void)arg;
    pthread_mutex_lock(&g_mu);
    g_ready++;
    if (g_ready == NTHREADS) {
        pthread_cond_broadcast(&g_cv);
    } else {
        while (g_ready < NTHREADS) {
            pthread_cond_wait(&g_cv, &g_mu);
        }
    }
    pthread_mutex_unlock(&g_mu);

    for (int i = 0; i < ITERS; i++) {
        pthread_mutex_lock(&g_mu);
        g_sum++;
        pthread_mutex_unlock(&g_mu);
    }
    return (void *)0x1234;
}

int main(void) {
    /* 1. pthreads + mutex + cond barrier + join */
    pthread_t th[NTHREADS];
    for (int i = 0; i < NTHREADS; i++) {
        if (pthread_create(&th[i], NULL, worker, NULL) != 0) {
            printf("FAIL: pthread_create %d\n", i);
            return 1;
        }
    }
    for (int i = 0; i < NTHREADS; i++) {
        void *ret = NULL;
        if (pthread_join(th[i], &ret) != 0 || ret != (void *)0x1234) {
            printf("FAIL: pthread_join %d ret=%p\n", i, ret);
            return 2;
        }
    }
    if (g_sum != NTHREADS * ITERS) {
        printf("FAIL: sum=%d expected=%d\n", g_sum, NTHREADS * ITERS);
        return 3;
    }
    printf("[PTHREAD] sum=%d ready=%d OK\n", g_sum, g_ready);

    /* 2. sigaction(SIGUSR1) + raise() + rt_sigreturn */
    struct sigaction sa;
    sa.sa_handler = sigusr1_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    if (sigaction(SIGUSR1, &sa, NULL) != 0) {
        printf("FAIL: sigaction\n");
        return 4;
    }
    raise(SIGUSR1);
    if (!g_sig_got) {
        printf("FAIL: SIGUSR1 handler not invoked\n");
        return 5;
    }
    printf("[SIGNAL] SIGUSR1 delivered & returned OK\n");

    /* 3. fork() + kill(SIGTERM) + waitpid() */
    pid_t pid = fork();
    if (pid < 0) {
        printf("FAIL: fork\n");
        return 6;
    }
    if (pid == 0) {
        for (;;) { usleep(10000); }
        _exit(99);
    }
    usleep(30000);
    if (kill(pid, SIGTERM) != 0) {
        printf("FAIL: kill SIGTERM\n");
        return 7;
    }
    int st = 0;
    pid_t wp = waitpid(pid, &st, 0);
    if (wp != pid || !WIFSIGNALED(st) || WTERMSIG(st) != SIGTERM) {
        printf("FAIL: waitpid wp=%d st=0x%x sig=%d\n", wp, st, WTERMSIG(st));
        return 8;
    }
    printf("[KILL] child terminated by SIGTERM OK\n");
    printf("[POSIX-CONC] PASS\n");
    return 0;
}
"""

CPP17_TEST_CPP = r"""#include <cstdio>
#include <type_traits>
#include <utility>

static std::pair<const char *, int> summarize(int a, int b) {
    auto add = [](auto x, auto y) { return x + y; };
    return { "sum", add(a, b) };
}

int main() {
    auto [label, total] = summarize(40, 60);
    int *heap_v = new int(total);
    constexpr bool ok = std::is_same_v<decltype(total), int>;
    if (ok && *heap_v == 100 && label[0] == 's') {
        std::printf("[CPP17] %s=%d PASS\n", label, *heap_v);
        delete heap_v;
        return 0;
    }
    std::printf("[CPP17] FAIL\n");
    delete heap_v;
    return 1;
}
"""

class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/test_posix_conc.c":
            body = CONC_TEST_C.encode()
        elif self.path == "/test_cpp17.cpp":
            body = CPP17_TEST_CPP.encode()
        else:
            self.send_response(404)
            self.end_headers()
            return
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
            if not ch: break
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
    mode = "all"
    if len(sys.argv) >= 3 and sys.argv[1] == "--only":
        mode = sys.argv[2]
    httpd, port = start_http()
    vars_path = os.path.join(BUILD_DIR, f"OVMF_VARS_CONC_{mode}.fd")
    subprocess.check_call(["cp", "/usr/share/OVMF/OVMF_VARS_4M.fd", vars_path])
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1024M", "-smp", "2",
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

        cmds = [("NSLookup localhost", "127.0.0.1", 20)]
        if mode in ("all", "posix"):
            cmds += [
                (f"WGet http://10.0.2.2:{port}/test_posix_conc.c OUT /tmp/test_posix_conc.c", "HTTP 200", 30),
                ("/usr/bin/gcc -O0 -pthread /tmp/test_posix_conc.c -o /tmp/test_posix_conc", "1.SYS:>", 480),
                ("/tmp/test_posix_conc", "[POSIX-CONC] PASS", 90),
            ]
        if mode in ("all", "cpp17"):
            cmds += [
                (f"WGet http://10.0.2.2:{port}/test_cpp17.cpp OUT /tmp/test_cpp17.cpp", "HTTP 200", 30),
                ("/usr/bin/g++ -std=c++17 -O0 /tmp/test_cpp17.cpp -o /tmp/test_cpp17", "1.SYS:>", 900),
                ("/tmp/test_cpp17", "[CPP17] sum=100 PASS", 90),
            ]
        cmds.append(("SYS:Tests/glibc_compliance_test_dyn", "passed, 0 failed", 120))
        full_log = log
        for c, expect, tmo in cmds:
            send_line(p, c)
            out, hit = read_until(p, expect, tmo)
            full_log += out
            if not hit:
                print(f"\nFAIL: command '{c}' did not produce '{expect}'")
                return 1
            if expect != "1.SYS:>":
                tail, _ = read_until(p, "1.SYS:>", 30)
                full_log += tail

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
        print(f"\n=== MILESTONE 2 POSIX CONCURRENCY & C++17 QEMU TEST ({mode}): PASS (0 MMU faults) ===")
        return 0
    return 1

if __name__ == "__main__":
    sys.exit(main())
