#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <signal.h>
#include <setjmp.h>
#include <spawn.h>
#include <poll.h>
#include <sched.h>
#include <time.h>
#include <pthread.h>
#include <regex.h>
#include <dlfcn.h>
#include <iconv.h>
#include <locale.h>
#include <wchar.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <sys/utsname.h>
#include <sys/random.h>
#include <sys/sysinfo.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/timerfd.h>
#include <sys/time.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/statfs.h>
#include <sys/uio.h>
#include <sys/sendfile.h>
#include <sys/ioctl.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <sys/msg.h>
#include <sys/signalfd.h>
#include <sys/ucontext.h>
#include <termios.h>
#include <ifaddrs.h>
#include <sys/syscall.h>
#include <sys/inotify.h>
#include <mqueue.h>
#include <sys/xattr.h>
#include <sys/prctl.h>
#include <sys/personality.h>
#include <linux/futex.h>
#include <linux/capability.h>
#include <pwd.h>
#include <shadow.h>
#include <mntent.h>
#include <utmpx.h>
#include <paths.h>
#include <pty.h>
#include <semaphore.h>
#include <fenv.h>
#include <ucontext.h>
#include <glob.h>
#include <fnmatch.h>
#include <ftw.h>
#include <wordexp.h>
#include <malloc.h>
#include <aio.h>
#include <link.h>
#include <sys/auxv.h>
#include <sys/statvfs.h>
#include <sys/timex.h>
#include <sys/pidfd.h>
#include <stddef.h>
#include <grp.h>

extern char **environ;

static volatile sig_atomic_t g_usr1_got = 0;
static volatile sig_atomic_t g_uc_ok = 0;

static void usr1_sa_handler(int sig, siginfo_t *si, void *uap) {
    (void)sig; (void)si;
    g_usr1_got++;
    if (uap) {
        ucontext_t *uc = (ucontext_t *)uap;
        if (uc->uc_mcontext.version == 2 && uc->uc_mcontext.gregs[R_PC] != 0) {
            g_uc_ok = 1;
        }
    }
}

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, name) do { \
    errno = 0; \
    int _ok = (cond); \
    int _e = errno; \
    if (_ok) { g_pass++; printf("  PASS: %s\n", name); } \
    else { g_fail++; printf("  FAIL: %s (errno=%d)\n", name, _e); } \
    fflush(stdout); \
} while (0)

#define CHECK_MSG(cond, name, e_save) do { \
    if (cond) { g_pass++; printf("  PASS: %s\n", name); } \
    else { g_fail++; printf("  FAIL: %s (errno=%d)\n", name, (e_save)); } \
    fflush(stdout); \
} while (0)

static _Thread_local int tls_val = 42;
static pthread_mutex_t g_mtx = PTHREAD_MUTEX_INITIALIZER;

static int cmp_int(const void *a, const void *b) {
    return (*(const int *)a - *(const int *)b);
}

static volatile int g_coro_val = 0;
static ucontext_t g_uctx_main, g_uctx_coro;
static void coro_fn(void) {
    g_coro_val = 1234;
    swapcontext(&g_uctx_coro, &g_uctx_main);
}
static int g_nftw_cnt = 0;
static int nftw_cb(const char *fpath, const struct stat *sb, int typeflag, struct FTW *ftwbuf) {
    (void)fpath; (void)sb; (void)typeflag; (void)ftwbuf;
    g_nftw_cnt++;
    return 0;
}
static int phdr_cb(struct dl_phdr_info *info, size_t size, void *data) {
    (void)info; (void)size;
    (*(int *)data)++;
    return 0;
}
static int g_tn_ready_fd = -1;
static int g_tn_go_fd = -1;
static void *thr_name_fn(void *arg) {
    (void)arg;
    pthread_setname_np(pthread_self(), "selfwrk");
    char b = 'R';
    if (g_tn_ready_fd >= 0) (void)write(g_tn_ready_fd, &b, 1);
    if (g_tn_go_fd >= 0) (void)read(g_tn_go_fd, &b, 1);
    return NULL;
}

static uint64_t now_ns_mono(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) return 0;
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}

static sigjmp_buf g_segv_jmp;
static volatile sig_atomic_t g_segv_got = 0;
static volatile uintptr_t g_segv_addr = 0;
static volatile int g_segv_on_alt = 0;
static void *g_alt_base = NULL;
static size_t g_alt_sz = 0;

static void segv_handler(int sig, siginfo_t *info, void *uctx) {
    (void)uctx;
    int local = 0;
    uintptr_t sp = (uintptr_t)&local;
    if (sig == SIGSEGV) {
        g_segv_got = 1;
        g_segv_addr = info ? (uintptr_t)info->si_addr : 0;
        g_segv_on_alt = (g_alt_base != NULL &&
                         sp >= (uintptr_t)g_alt_base &&
                         sp < (uintptr_t)g_alt_base + g_alt_sz);
        siglongjmp(g_segv_jmp, 1);
    }
}

static volatile sig_atomic_t g_alrm_got = 0;
static void alrm_handler(int sig) {
    if (sig == SIGALRM) g_alrm_got = 1;
}

static void dummy_usr2_handler(int sig) {
    (void)sig;
}

static ssize_t write_all(int fd, const void *buf, size_t len) {
    const unsigned char *p = (const unsigned char *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = write(fd, p + done, len - done);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        done += (size_t)n;
    }
    return (ssize_t)done;
}

static ssize_t read_all(int fd, void *buf, size_t len) {
    unsigned char *p = (unsigned char *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = read(fd, p + done, len - done);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) break;
        done += (size_t)n;
    }
    return (ssize_t)done;
}

static volatile sig_atomic_t g_usr2_code = 0;
static volatile sig_atomic_t g_usr2_val = 0;
static void usr2_si_handler(int sig, siginfo_t *si, void *uap) {
    (void)sig; (void)uap;
    if (si) { g_usr2_code = si->si_code; g_usr2_val = si->si_value.sival_int; }
}

struct sigwait_arg { pthread_t target; int sig; };
static void *sigwait_sender_fn(void *arg) {
    struct sigwait_arg *sa = (struct sigwait_arg *)arg;
    struct timespec ts = { 0, 20000000L };
    nanosleep(&ts, NULL);
    pthread_kill(sa->target, sa->sig);
    return NULL;
}

static void *robust_owner_fn(void *arg) {
    pthread_mutex_t *rm = (pthread_mutex_t *)arg;
    if (pthread_mutex_lock(rm) == 0) {
        return (void *)1; /* exit while holding lock */
    }
    return NULL;
}

int main(int argc, char **argv) {
    /* Helper mode for execve() signal handler reset verification */
    if (argc >= 2 && strcmp(argv[1], "--check-sig-reset") == 0) {
        struct sigaction old;
        if (sigaction(SIGUSR2, NULL, &old) == 0 && old.sa_handler == SIG_DFL) {
            return 42;
        }
        return 99;
    }
    if (argc >= 2 && strcmp(argv[1], "--fexecve-child") == 0) {
        return 42;
    }

    printf("[GLIBC-TEST] argc=%d argv0=%s\n", argc, argc > 0 ? argv[0] : "(null)");
    fflush(stdout);

    /* 1. uname */
    struct utsname uts;
    CHECK(uname(&uts) == 0 && strcmp(uts.machine, "m68k") == 0, "uname m68k");

    /* 2. printf/snprintf float + double + long double */
    char fbuf[128];
    double dval = 3.14159265358979;
    long double ldval = 2.718281828459L;
    snprintf(fbuf, sizeof(fbuf), "%.4f %.4Lf", dval, ldval);
    CHECK(strcmp(fbuf, "3.1416 2.7183") == 0, "snprintf double & long double");

    /* 3. malloc/realloc/calloc/free */
    int *arr = (int *)calloc(64, sizeof(int));
    CHECK(arr != NULL && arr[0] == 0 && arr[63] == 0, "calloc zero-initialized");
    for (int i = 0; i < 64; i++) arr[i] = 64 - i;
    arr = (int *)realloc(arr, 128 * sizeof(int));
    CHECK(arr != NULL && arr[0] == 64 && arr[63] == 1, "realloc preserves data");
    qsort(arr, 64, sizeof(int), cmp_int);
    CHECK(arr[0] == 1 && arr[63] == 64, "qsort");
    free(arr);

    /* 4. math.h (68060 FPU + libm) */
    int m_ok = fabs(sin(0.0)) < 1e-6 &&
               fabs(cos(0.0) - 1.0) < 1e-6 &&
               fabs(sqrt(144.0) - 12.0) < 1e-6 &&
               fabs(exp(1.0) - 2.7182818) < 1e-4 &&
               fabs(log(exp(2.0)) - 2.0) < 1e-4 &&
               fabs(pow(2.0, 10.0) - 1024.0) < 1e-3 &&
               fabs(atan2(1.0, 1.0) - 0.785398) < 1e-4 &&
               floor(3.9) == 3.0 && ceil(3.1) == 4.0;
    CHECK(m_ok, "math.h sin/cos/sqrt/exp/log/pow/atan2/floor/ceil");

    /* 5. stdio + file I/O + stat/lstat/symlink/readlink/chmod/rename/opendir/readdir */
    const char *dirp = "/tmp/glt_dir";
    mkdir(dirp, 0755);
    const char *fp = "/tmp/glt_dir/test.txt";
    FILE *f = fopen(fp, "w+");
    CHECK(f != NULL, "fopen write");
    if (f) {
        fprintf(f, "HELLO_GLIBC_%d\n", 239);
        fseek(f, 0, SEEK_SET);
        char rb[64] = {0};
        if (fgets(rb, sizeof(rb), f) == NULL) rb[0] = '\0';
        fclose(f);
        CHECK(strcmp(rb, "HELLO_GLIBC_239\n") == 0, "stdio fprintf/fseek/fgets");
    }
    struct stat st;
    CHECK(stat(fp, &st) == 0 && S_ISREG(st.st_mode) && st.st_size == 16, "stat regular file");
    CHECK(chmod(fp, 0751) == 0, "chmod");
    const char *lp = "/tmp/glt_dir/test_link";
    unlink(lp);
    CHECK(symlink(fp, lp) == 0, "symlink");
    struct stat lst;
    CHECK(lstat(lp, &lst) == 0 && S_ISLNK(lst.st_mode), "lstat symlink");
    char lbuf[128] = {0};
    ssize_t rl = readlink(lp, lbuf, sizeof(lbuf) - 1);
    CHECK(rl > 0 && strcmp(lbuf, fp) == 0, "readlink");
    DIR *d = opendir(dirp);
    int found = 0;
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, "test.txt") == 0) found++;
            if (strcmp(de->d_name, "test_link") == 0) found++;
        }
        closedir(d);
    }
    CHECK(found == 2, "opendir/readdir");
    const char *fp2 = "/tmp/glt_dir/test2.txt";
    CHECK(rename(fp, fp2) == 0 && access(fp2, F_OK) == 0, "rename + access");
    unlink(lp); unlink(fp2); rmdir(dirp);

    /* 6. mmap / mprotect / munmap */
    void *mp = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(mp != MAP_FAILED, "mmap anon 8K");
    if (mp != MAP_FAILED) {
        memset(mp, 0x5A, 8192);
        CHECK(((unsigned char *)mp)[4096] == 0x5A, "mmap write/read");
        CHECK(mprotect(mp, 4096, PROT_READ) == 0, "mprotect PROT_READ");
        CHECK(munmap(mp, 8192) == 0, "munmap");
    }

    /* 7. TLS + pthread_mutex */
    tls_val += 58;
    pthread_mutex_lock(&g_mtx);
    int mtx_ok = (tls_val == 100);
    pthread_mutex_unlock(&g_mtx);
    CHECK(mtx_ok, "TLS + pthread_mutex_lock/unlock");

    /* 8. regex.h */
    regex_t re;
    int reg_ok = (regcomp(&re, "^Amiga[0-9]+$", REG_EXTENDED) == 0);
    if (reg_ok) {
        reg_ok = (regexec(&re, "Amiga68060", 0, NULL, 0) == 0 &&
                  regexec(&re, "Other", 0, NULL, 0) != 0);
        regfree(&re);
    }
    CHECK(reg_ok, "regex regcomp/regexec");

    /* 9. clock_gettime + getrandom + env + getcwd/chdir */
    struct timespec ts;
    CHECK(clock_gettime(CLOCK_REALTIME, &ts) == 0 && ts.tv_sec > 0, "clock_gettime REALTIME");
    struct timespec tm;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &tm) == 0, "clock_gettime MONOTONIC");
    unsigned char rnd[16] = {0};
    CHECK(getrandom(rnd, sizeof(rnd), 0) == 16, "getrandom 16B");
    setenv("AMIGA_TEST_VAR", "OK68060", 1);
    CHECK(getenv("AMIGA_TEST_VAR") && strcmp(getenv("AMIGA_TEST_VAR"), "OK68060") == 0, "setenv/getenv");
    char cwd[256] = {0};
    CHECK(getcwd(cwd, sizeof(cwd)) != NULL && chdir("/tmp") == 0, "getcwd/chdir");
    char cwd2[256] = {0};
    CHECK(getcwd(cwd2, sizeof(cwd2)) != NULL && strcmp(cwd2, "/tmp") == 0, "chdir persisted /tmp");
    if (cwd[0] && chdir(cwd) != 0) {}

    /* 10. fork + pipe + dup2 + waitpid */
    int pfd[2];
    CHECK(pipe(pfd) == 0, "pipe");
    pid_t pid = fork();
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], 10);
        close(pfd[1]);
        const char *msg = "CHILD_PIPE_OK";
        write_all(10, msg, strlen(msg));
        close(10);
        _exit(7);
    }
    close(pfd[1]);
    char pbuf[32] = {0};
    int status = 0;
    pid_t wp = waitpid(pid, &status, 0);
    ssize_t pn = read(pfd[0], pbuf, sizeof(pbuf) - 1);
    close(pfd[0]);
    CHECK(pid > 0 && wp == pid && WIFEXITED(status) && WEXITSTATUS(status) == 7 &&
          pn == 13 && strcmp(pbuf, "CHILD_PIPE_OK") == 0, "fork/pipe/dup2/waitpid");

    /* 11. dlopen(NULL) */
    void *dl = dlopen(NULL, RTLD_LAZY);
    CHECK(dl != NULL, "dlopen(NULL)");
    if (dl) dlclose(dl);

    /* ================================================================
     * Phase 2 Extended POSIX & glibc 2.39 Compliance Suite
     * ================================================================ */

    /* 12. sysinfo */
    struct sysinfo si;
    CHECK(sysinfo(&si) == 0 && si.totalram > 0 && si.procs >= 1, "sysinfo totalram & procs");

    /* 13. sched_getaffinity */
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CHECK(sched_getaffinity(0, sizeof(cpuset), &cpuset) == 0 && CPU_ISSET(0, &cpuset), "sched_getaffinity cpu0");

    /* 14. prlimit64 / getrlimit */
    struct rlimit rlim;
    CHECK(getrlimit(RLIMIT_NOFILE, &rlim) == 0 && rlim.rlim_cur > 0, "getrlimit RLIMIT_NOFILE");

    /* 15. clock_getres */
    struct timespec cres;
    CHECK(clock_getres(CLOCK_MONOTONIC, &cres) == 0 && (cres.tv_sec > 0 || cres.tv_nsec > 0), "clock_getres MONOTONIC");

    /* 16. nanosleep >= 20 ms */
    uint64_t t0 = now_ns_mono();
    struct timespec nreq = { 0, 30 * 1000 * 1000 };
    int nrc = nanosleep(&nreq, NULL);
    uint64_t t1 = now_ns_mono();
    CHECK(nrc == 0 && (t1 - t0) >= 20ULL * 1000000ULL, "nanosleep >= 20ms");

    /* 17. pthread_cond_timedwait ETIMEDOUT */
    {
        pthread_mutex_t cm = PTHREAD_MUTEX_INITIALIZER;
        pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
        struct timespec dl_ts;
        clock_gettime(CLOCK_REALTIME, &dl_ts);
        dl_ts.tv_nsec += 30 * 1000 * 1000;
        if (dl_ts.tv_nsec >= 1000000000L) { dl_ts.tv_sec += 1; dl_ts.tv_nsec -= 1000000000L; }
        pthread_mutex_lock(&cm);
        int crc = pthread_cond_timedwait(&cv, &cm, &dl_ts);
        pthread_mutex_unlock(&cm);
        CHECK_MSG(crc == ETIMEDOUT, "pthread_cond_timedwait ETIMEDOUT", crc);
    }

    /* 18. poll / ppoll / select / pselect */
    {
        int pf[2];
        int ok_p = 0, ok_pp = 0, ok_s = 0, ok_ps = 0;
        if (pipe(pf) == 0) {
            struct pollfd pfd_ev = { pf[0], POLLIN, 0 };
            int r0 = poll(&pfd_ev, 1, 0);
            if (write(pf[1], "X", 1) == 1) {
                pfd_ev.revents = 0;
                int r1 = poll(&pfd_ev, 1, 50);
                ok_p = (r0 == 0 && r1 == 1 && (pfd_ev.revents & POLLIN));

                struct timespec zts = { 0, 50 * 1000 * 1000 };
                pfd_ev.revents = 0;
                int rp = ppoll(&pfd_ev, 1, &zts, NULL);
                ok_pp = (rp == 1 && (pfd_ev.revents & POLLIN));

                fd_set rfds;
                FD_ZERO(&rfds);
                FD_SET(pf[0], &rfds);
                struct timeval tv = { 0, 50000 };
                int rs = select(pf[0] + 1, &rfds, NULL, NULL, &tv);
                ok_s = (rs == 1 && FD_ISSET(pf[0], &rfds));

                FD_ZERO(&rfds);
                FD_SET(pf[0], &rfds);
                int rps = pselect(pf[0] + 1, &rfds, NULL, NULL, &zts, NULL);
                ok_ps = (rps == 1 && FD_ISSET(pf[0], &rfds));

                char ch;
                if (read(pf[0], &ch, 1) < 0) {}
            }
            close(pf[0]);
            close(pf[1]);
        }
        CHECK(ok_p, "poll pipe ready & timeout");
        CHECK(ok_pp, "ppoll pipe ready");
        CHECK(ok_s, "select pipe ready");
        CHECK(ok_ps, "pselect pipe ready");
    }

    /* 19. epoll */
    {
        int pf[2];
        int ep = epoll_create1(EPOLL_CLOEXEC);
        int ok_ep = 0;
        if (ep >= 0 && pipe(pf) == 0) {
            struct epoll_event ev, out;
            memset(&ev, 0, sizeof(ev));
            memset(&out, 0, sizeof(out));
            ev.events = EPOLLIN;
            ev.data.u32 = 0x12345678U;
            if (epoll_ctl(ep, EPOLL_CTL_ADD, pf[0], &ev) == 0) {
                int w0 = epoll_wait(ep, &out, 1, 0);
                if (write(pf[1], "E", 1) == 1) {
                    int w1 = epoll_wait(ep, &out, 1, 100);
                    ok_ep = (w0 == 0 && w1 == 1 && (out.events & EPOLLIN) && out.data.u32 == 0x12345678U);
                }
            }
            close(pf[0]);
            close(pf[1]);
        }
        if (ep >= 0) close(ep);
        CHECK(ok_ep, "epoll_create1/ctl/wait");
    }

    /* 20. eventfd normal + EFD_SEMAPHORE */
    {
        int efd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        int ok_e1 = 0, ok_e2 = 0;
        if (efd >= 0) {
            uint64_t v1 = 1, v2 = 2, vr = 0;
            if (write(efd, &v1, 8) == 8 && write(efd, &v2, 8) == 8 && read(efd, &vr, 8) == 8) {
                ok_e1 = (vr == 3);
            }
            close(efd);
        }
        int sfd = eventfd(0, EFD_SEMAPHORE | EFD_NONBLOCK | EFD_CLOEXEC);
        if (sfd >= 0) {
            uint64_t v = 2, r1 = 0, r2 = 0;
            if (write(sfd, &v, 8) == 8 && read(sfd, &r1, 8) == 8 && read(sfd, &r2, 8) == 8) {
                ok_e2 = (r1 == 1 && r2 == 1);
            }
            close(sfd);
        }
        CHECK(ok_e1, "eventfd normal accumulate");
        CHECK(ok_e2, "eventfd EFD_SEMAPHORE");
    }

    /* 21. timerfd */
    {
        int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        int ok_t = 0;
        if (tfd >= 0) {
            struct itimerspec its;
            memset(&its, 0, sizeof(its));
            its.it_value.tv_nsec = 20 * 1000 * 1000;
            if (timerfd_settime(tfd, 0, &its, NULL) == 0) {
                struct timespec sl = { 0, 50 * 1000 * 1000 };
                nanosleep(&sl, NULL);
                uint64_t exp = 0;
                if (read(tfd, &exp, 8) == 8 && exp >= 1) ok_t = 1;
            }
            close(tfd);
        }
        CHECK(ok_t, "timerfd_create/settime/read");
    }

    /* 22. posix_spawn /usr/bin/true + ENOENT */
    {
        pid_t sp = -1;
        char *sargv[] = { (char *)"/usr/bin/true", NULL };
        int src = posix_spawn(&sp, "/usr/bin/true", NULL, NULL, sargv, environ);
        int sst = -1;
        int ok_sp = 0;
        if (src == 0 && sp > 0) {
            ok_sp = (waitpid(sp, &sst, 0) == sp && WIFEXITED(sst) && WEXITSTATUS(sst) == 0);
        }
        CHECK_MSG(ok_sp, "posix_spawn /usr/bin/true", src);

        pid_t sp2 = -1;
        char *sargv2[] = { (char *)"/nonexistent_amiga_bin", NULL };
        int src2 = posix_spawn(&sp2, "/nonexistent_amiga_bin", NULL, NULL, sargv2, environ);
        int ok_enoent = (src2 == ENOENT);
        if (src2 == 0 && sp2 > 0) {
            int st2 = 0;
            waitpid(sp2, &st2, 0);
            ok_enoent = (WIFEXITED(st2) && WEXITSTATUS(st2) == 127);
        }
        CHECK_MSG(ok_enoent, "posix_spawn ENOENT", src2);
    }

    /* 23. popen & system */
    {
        FILE *pp = popen("echo POPEN_OK_68060", "r");
        char pb[64] = {0};
        int prc = -1;
        if (pp) {
            if (fgets(pb, sizeof(pb), pp) == NULL) pb[0] = '\0';
            prc = pclose(pp);
        }
        CHECK(prc == 0 && strncmp(pb, "POPEN_OK_68060", 14) == 0, "popen echo");
        int syrc = system("true");
        CHECK(syrc != -1 && WIFEXITED(syrc) && WEXITSTATUS(syrc) == 0, "system(true)");
    }

    /* 24. tmpfile() + unlink-while-open */
    {
        FILE *tf = tmpfile();
        int ok_tf = 0;
        if (tf) {
            fputs("TMPFILE_DATA", tf);
            fflush(tf);
            fseek(tf, 0, SEEK_SET);
            char tb[32] = {0};
            if (fgets(tb, sizeof(tb), tf) && strcmp(tb, "TMPFILE_DATA") == 0) ok_tf = 1;
            fclose(tf);
        }
        CHECK(ok_tf, "tmpfile() write/read");

        const char *up = "/tmp/glt_unlink_open";
        unlink(up);
        int ufd = open(up, O_CREAT | O_RDWR | O_TRUNC, 0644);
        int ok_uo = 0;
        if (ufd >= 0) {
            write_all(ufd, "UNLINKED_OK", 11);
            if (unlink(up) == 0 && access(up, F_OK) != 0) {
                lseek(ufd, 0, SEEK_SET);
                char ub[32] = {0};
                if (read_all(ufd, ub, 11) == 11 && strcmp(ub, "UNLINKED_OK") == 0) ok_uo = 1;
            }
            close(ufd);
        }
        CHECK(ok_uo, "unlink-while-open preserves data");
    }

    /* 25. utimensat */
    {
        const char *utp = "/tmp/glt_utime";
        unlink(utp);
        int fd = open(utp, O_CREAT | O_RDWR | O_TRUNC, 0644);
        int ok_ut = 0;
        if (fd >= 0) {
            close(fd);
            struct timespec uts2[2] = { { 1700000000, 0 }, { 1700000123, 0 } };
            struct stat ust;
            if (utimensat(AT_FDCWD, utp, uts2, 0) == 0 && stat(utp, &ust) == 0) {
                ok_ut = (ust.st_mtime == 1700000123);
            }
            unlink(utp);
        }
        CHECK(ok_ut, "utimensat sets mtime");
    }

    /* 26. truncate / ftruncate (shrink + zero-extend) */
    {
        const char *trp = "/tmp/glt_trunc";
        unlink(trp);
        int fd = open(trp, O_CREAT | O_RDWR | O_TRUNC, 0644);
        int ok_tr = 0;
        if (fd >= 0) {
            write_all(fd, "0123456789ABCDEF", 16);
            struct stat tst1, tst2, tst3;
            int s1 = (ftruncate(fd, 6) == 0 && fstat(fd, &tst1) == 0 && tst1.st_size == 6);
            int s2 = (ftruncate(fd, 20) == 0 && fstat(fd, &tst2) == 0 && tst2.st_size == 20);
            unsigned char tb[20];
            memset(tb, 0xFF, sizeof(tb));
            lseek(fd, 0, SEEK_SET);
            ssize_t rn = read_all(fd, tb, 20);
            int z_ok = (rn == 20 && memcmp(tb, "012345", 6) == 0);
            for (int i = 6; i < 20; i++) if (tb[i] != 0) z_ok = 0;
            close(fd);
            int s3 = (truncate(trp, 4) == 0 && stat(trp, &tst3) == 0 && tst3.st_size == 4);
            ok_tr = (s1 && s2 && z_ok && s3);
            unlink(trp);
        }
        CHECK(ok_tr, "truncate/ftruncate shrink & zero-extend");
    }

    /* 27. /dev/* distinct st_ino + /dev/full ENOSPC */
    {
        struct stat s_n, s_z, s_f, s_u;
        int ok_ino = (stat("/dev/null", &s_n) == 0 &&
                      stat("/dev/zero", &s_z) == 0 &&
                      stat("/dev/full", &s_f) == 0 &&
                      stat("/dev/urandom", &s_u) == 0 &&
                      s_n.st_ino != s_z.st_ino &&
                      s_n.st_ino != s_f.st_ino &&
                      s_n.st_ino != s_u.st_ino &&
                      s_z.st_ino != s_f.st_ino &&
                      s_z.st_ino != s_u.st_ino &&
                      s_f.st_ino != s_u.st_ino);
        CHECK(ok_ino, "/dev/* distinct st_ino");

        int ffd = open("/dev/full", O_WRONLY);
        int fe = 0, fw = 0;
        if (ffd >= 0) {
            errno = 0;
            fw = (int)write(ffd, "X", 1);
            fe = errno;
            close(ffd);
        }
        CHECK_MSG(ffd >= 0 && fw == -1 && fe == ENOSPC, "/dev/full write ENOSPC", fe);
    }

    /* 28. opendir(/dev), opendir(/proc), /proc/self/maps */
    {
        DIR *dd = opendir("/dev");
        int d_null = 0, d_zero = 0;
        if (dd) {
            struct dirent *de;
            while ((de = readdir(dd)) != NULL) {
                if (strcmp(de->d_name, "null") == 0) d_null = 1;
                if (strcmp(de->d_name, "zero") == 0) d_zero = 1;
            }
            closedir(dd);
        }
        CHECK(d_null && d_zero, "opendir(/dev) lists null & zero");

        DIR *pd = opendir("/proc");
        int p_self = 0;
        if (pd) {
            struct dirent *de;
            while ((de = readdir(pd)) != NULL) {
                if (strcmp(de->d_name, "self") == 0) p_self = 1;
            }
            closedir(pd);
        }
        CHECK(p_self, "opendir(/proc) lists self");

        int mfd = open("/proc/self/maps", O_RDONLY);
        char mbuf[256] = {0};
        ssize_t mn = (mfd >= 0) ? read(mfd, mbuf, sizeof(mbuf) - 1) : -1;
        if (mfd >= 0) close(mfd);
        CHECK(mn > 0 && strchr(mbuf, '-') != NULL, "/proc/self/maps non-empty");
    }

    /* 29. shm_open + ftruncate + mmap(MAP_SHARED) across fork + shm_unlink */
    {
        const char *sname = "/glt_shm_test";
        shm_unlink(sname);
        int shfd = shm_open(sname, O_CREAT | O_RDWR, 0600);
        int ok_shm = 0;
        if (shfd >= 0 && ftruncate(shfd, 4096) == 0) {
            volatile uint32_t *sm = (volatile uint32_t *)mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, shfd, 0);
            if (sm != MAP_FAILED) {
                *sm = 0x11223344U;
                pid_t cp = fork();
                if (cp == 0) {
                    *sm = 0xCAFEBABEU;
                    _exit(0);
                }
                if (cp > 0) {
                    int cst = 0;
                    waitpid(cp, &cst, 0);
                    ok_shm = (*sm == 0xCAFEBABEU);
                }
                munmap((void *)sm, 4096);
            }
        }
        if (shfd >= 0) close(shfd);
        int ul = shm_unlink(sname);
        CHECK(ok_shm && ul == 0, "shm_open/MAP_SHARED fork/shm_unlink");
    }

    /* 30. Exact errnos: ENOTEMPTY, EISDIR, ELOOP, EEXIST dangling symlink, EXDEV */
    {
        const char *ne_dir = "/tmp/glt_ne_dir";
        const char *ne_file = "/tmp/glt_ne_dir/f";
        unlink(ne_file); rmdir(ne_dir);
        mkdir(ne_dir, 0755);
        int f = open(ne_file, O_CREAT | O_RDWR, 0644);
        if (f >= 0) close(f);
        errno = 0;
        int rr = rmdir(ne_dir);
        int re_ne = errno;
        CHECK_MSG(rr == -1 && re_ne == ENOTEMPTY, "rmdir non-empty ENOTEMPTY", re_ne);

        errno = 0;
        int dfd = open(ne_dir, O_WRONLY);
        int re_dir = errno;
        if (dfd >= 0) close(dfd);
        CHECK_MSG(dfd == -1 && re_dir == EISDIR, "open dir O_WRONLY EISDIR", re_dir);
        unlink(ne_file); rmdir(ne_dir);

        const char *loop_p = "/tmp/glt_loop_sym";
        unlink(loop_p);
        if (symlink(loop_p, loop_p) != 0) {}
        errno = 0;
        int lfd = open(loop_p, O_RDONLY);
        int re_loop = errno;
        if (lfd >= 0) close(lfd);
        unlink(loop_p);
        CHECK_MSG(lfd == -1 && re_loop == ELOOP, "open symlink loop ELOOP", re_loop);

        const char *dang_p = "/tmp/glt_dangling";
        unlink(dang_p);
        if (symlink("/tmp/glt_does_not_exist_99", dang_p) != 0) {}
        errno = 0;
        int exfd = open(dang_p, O_CREAT | O_EXCL | O_RDWR, 0644);
        int re_ex = errno;
        if (exfd >= 0) close(exfd);
        unlink(dang_p);
        CHECK_MSG(exfd == -1 && re_ex == EEXIST, "open dangling symlink O_CREAT|O_EXCL EEXIST", re_ex);

        const char *xsrc = "/tmp/glt_exdev_src";
        const char *xdst = "/ram/glt_exdev_dst";
        unlink(xsrc); unlink(xdst);
        int xf = open(xsrc, O_CREAT | O_RDWR, 0644);
        if (xf >= 0) close(xf);
        errno = 0;
        int xrc = rename(xsrc, xdst);
        int re_x = errno;
        unlink(xsrc); unlink(xdst);
        CHECK_MSG(xrc == -1 && re_x == EXDEV, "cross-fs rename EXDEV", re_x);
    }

    /* 31. Case-sensitive PFS3 stat */
    {
        const char *c1 = "/tmp/glt_CaseTest";
        const char *c2 = "/tmp/glt_casetest";
        unlink(c1);
        int cf = open(c1, O_CREAT | O_RDWR, 0644);
        int ok_cs = 0;
        int ce = 0;
        if (cf >= 0) {
            close(cf);
            struct stat s1, s2;
            int r1 = stat(c1, &s1);
            errno = 0;
            int r2 = stat(c2, &s2);
            ce = errno;
            ok_cs = (r1 == 0 && r2 == -1 && ce == ENOENT);
            unlink(c1);
        }
        CHECK_MSG(ok_cs, "case-sensitive PFS3 stat", ce);
    }

    /* 32. mprotect COW isolation after fork */
    {
        volatile unsigned char *cm = (volatile unsigned char *)mmap(
            NULL, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        int ok_cow = 0;
        if (cm != MAP_FAILED) {
            cm[0] = 0x11;
            cm[4096] = 0x33;
            pid_t cp = fork();
            if (cp == 0) {
                cm[0] = 0x22;
                cm[4096] = 0x44;
                _exit(0);
            }
            if (cp > 0) {
                int cst = 0;
                waitpid(cp, &cst, 0);
                int prot_ok = (mprotect((void *)cm, 4096, PROT_READ) == 0 &&
                               mprotect((void *)cm, 4096, PROT_READ | PROT_WRITE) == 0);
                ok_cow = (cm[0] == 0x11 && cm[4096] == 0x33 && prot_ok);
            }
            munmap((void *)cm, 8192);
        }
        CHECK(ok_cow, "mprotect COW isolation after fork");
    }

    /* 33. mremap > 1 MiB */
    {
        size_t old_sz = 65536;
        size_t new_sz = 1536 * 1024;
        unsigned char *mr = (unsigned char *)mmap(
            NULL, old_sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        int ok_mr = 0;
        if (mr != MAP_FAILED) {
            for (size_t i = 0; i < old_sz; i += 4096) mr[i] = (unsigned char)(0xA0 + (i >> 12));
            unsigned char *mr2 = (unsigned char *)mremap(mr, old_sz, new_sz, MREMAP_MAYMOVE);
            if (mr2 != MAP_FAILED) {
                ok_mr = 1;
                for (size_t i = 0; i < old_sz; i += 4096) {
                    if (mr2[i] != (unsigned char)(0xA0 + (i >> 12))) ok_mr = 0;
                }
                mr2[1024 * 1024] = 0x7E;
                if (mr2[1024 * 1024] != 0x7E) ok_mr = 0;
                munmap(mr2, new_sz);
            } else {
                munmap(mr, old_sz);
            }
        }
        CHECK(ok_mr, "mremap > 1 MiB preserves & extends");
    }

    /* 34. PROT_NONE SIGSEGV SA_SIGINFO si_addr + sigaltstack + siglongjmp */
    {
        g_alt_sz = (size_t)(SIGSTKSZ > 16384 ? SIGSTKSZ : 16384);
        g_alt_base = malloc(g_alt_sz);
        int ok_segv = 0;
        if (g_alt_base) {
            stack_t ss, oss;
            ss.ss_sp = g_alt_base;
            ss.ss_size = g_alt_sz;
            ss.ss_flags = 0;
            if (sigaltstack(&ss, &oss) == 0) {
                struct sigaction sa, osa;
                memset(&sa, 0, sizeof(sa));
                sa.sa_sigaction = segv_handler;
                sigemptyset(&sa.sa_mask);
                sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
                if (sigaction(SIGSEGV, &sa, &osa) == 0) {
                    volatile char *np = (volatile char *)mmap(
                        NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
                    if (np != MAP_FAILED) {
                        g_segv_got = 0;
                        g_segv_addr = 0;
                        g_segv_on_alt = 0;
                        if (sigsetjmp(g_segv_jmp, 1) == 0) {
                            volatile char sink = *np;
                            (void)sink;
                        }
                        ok_segv = (g_segv_got == 1 &&
                                   g_segv_addr == (uintptr_t)np &&
                                   g_segv_on_alt == 1);
                        munmap((void *)np, 4096);
                    }
                    sigaction(SIGSEGV, &osa, NULL);
                }
                stack_t dis = { NULL, SS_DISABLE, 0 };
                sigaltstack(&dis, NULL);
            }
            free(g_alt_base);
            g_alt_base = NULL;
        }
        CHECK(ok_segv, "PROT_NONE SIGSEGV SA_SIGINFO si_addr + sigaltstack + siglongjmp");
    }

    /* 35. sigprocmask + sigpending */
    {
        sigset_t blk, old, pend;
        sigemptyset(&blk);
        sigaddset(&blk, SIGUSR1);
        int ok_sp = 0;
        if (sigprocmask(SIG_BLOCK, &blk, &old) == 0) {
            kill(getpid(), SIGUSR1);
            sigemptyset(&pend);
            int p_ok = (sigpending(&pend) == 0 && sigismember(&pend, SIGUSR1));
            struct sigaction sa, osa;
            memset(&sa, 0, sizeof(sa));
            sa.sa_handler = SIG_IGN;
            sigemptyset(&sa.sa_mask);
            sigaction(SIGUSR1, &sa, &osa);
            sigprocmask(SIG_SETMASK, &old, NULL);
            sigaction(SIGUSR1, &osa, NULL);
            ok_sp = p_ok;
        }
        CHECK(ok_sp, "sigprocmask + sigpending");
    }

    /* 36. setitimer / SIGALRM */
    {
        struct sigaction sa, osa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = alrm_handler;
        sigemptyset(&sa.sa_mask);
        g_alrm_got = 0;
        int ok_al = 0;
        if (sigaction(SIGALRM, &sa, &osa) == 0) {
            struct itimerval it;
            memset(&it, 0, sizeof(it));
            it.it_value.tv_usec = 40000;
            if (setitimer(ITIMER_REAL, &it, NULL) == 0) {
                for (int i = 0; i < 40 && !g_alrm_got; i++) {
                    struct timespec sl = { 0, 15 * 1000 * 1000 };
                    nanosleep(&sl, NULL);
                }
                ok_al = (g_alrm_got == 1);
            }
            memset(&it, 0, sizeof(it));
            setitimer(ITIMER_REAL, &it, NULL);
            sigaction(SIGALRM, &osa, NULL);
        }
        CHECK(ok_al, "setitimer ITIMER_REAL SIGALRM");
    }

    /* 37. execve resets caught signal handlers to SIG_DFL */
    {
        const char *self_path = (argc > 0 && argv[0] && access(argv[0], X_OK) == 0)
            ? argv[0]
#ifdef STATIC_BUILD
            : "/sys/Tests/glibc_compliance_test_static";
#else
            : "/sys/Tests/glibc_compliance_test_dyn";
#endif
        pid_t cp = fork();
        if (cp == 0) {
            struct sigaction sa;
            memset(&sa, 0, sizeof(sa));
            sa.sa_handler = dummy_usr2_handler;
            sigemptyset(&sa.sa_mask);
            sigaction(SIGUSR2, &sa, NULL);
            char *ea[] = { (char *)self_path, (char *)"--check-sig-reset", NULL };
            execve(self_path, ea, environ);
            _exit(98);
        }
        int cst = 0;
        pid_t wp2 = (cp > 0) ? waitpid(cp, &cst, 0) : -1;
        CHECK(wp2 == cp && WIFEXITED(cst) && WEXITSTATUS(cst) == 42, "execve resets signal handler");
    }

    /* 38. AF_UNIX socketpair + sendmsg/recvmsg + SCM_RIGHTS */
    {
        int sv[2];
        int ok_ux = 0, ok_scm = 0;
        if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0) {
            int pf[2];
            if (pipe(pf) == 0) {
                write_all(pf[1], "SCM_OK", 6);
                close(pf[1]);

                pid_t cp = fork();
                if (cp == 0) {
                    close(sv[0]);
                    char byte = 'R';
                    struct iovec iov = { &byte, 1 };
                    union {
                        char buf[CMSG_SPACE(sizeof(int))];
                        struct cmsghdr align;
                    } u;
                    memset(&u, 0, sizeof(u));
                    struct msghdr msg;
                    memset(&msg, 0, sizeof(msg));
                    msg.msg_iov = &iov;
                    msg.msg_iovlen = 1;
                    msg.msg_control = u.buf;
                    msg.msg_controllen = sizeof(u.buf);
                    struct cmsghdr *cm = CMSG_FIRSTHDR(&msg);
                    cm->cmsg_level = SOL_SOCKET;
                    cm->cmsg_type = SCM_RIGHTS;
                    cm->cmsg_len = CMSG_LEN(sizeof(int));
                    memcpy(CMSG_DATA(cm), &pf[0], sizeof(int));
                    ssize_t sn = sendmsg(sv[1], &msg, 0);
                    close(pf[0]);
                    close(sv[1]);
                    _exit(sn == 1 ? 0 : 1);
                }
                close(sv[1]);
                close(pf[0]);
                char rbyte = 0;
                struct iovec iov = { &rbyte, 1 };
                union {
                    char buf[CMSG_SPACE(sizeof(int))];
                    struct cmsghdr align;
                } u;
                memset(&u, 0, sizeof(u));
                struct msghdr msg;
                memset(&msg, 0, sizeof(msg));
                msg.msg_iov = &iov;
                msg.msg_iovlen = 1;
                msg.msg_control = u.buf;
                msg.msg_controllen = sizeof(u.buf);
                ssize_t rn = recvmsg(sv[0], &msg, 0);
                ok_ux = (rn == 1 && rbyte == 'R');
                struct cmsghdr *cm = CMSG_FIRSTHDR(&msg);
                if (cm && cm->cmsg_level == SOL_SOCKET && cm->cmsg_type == SCM_RIGHTS) {
                    int rfd = -1;
                    memcpy(&rfd, CMSG_DATA(cm), sizeof(int));
                    if (rfd >= 0) {
                        char sb[16] = {0};
                        if (read_all(rfd, sb, 6) == 6 && strcmp(sb, "SCM_OK") == 0) ok_scm = 1;
                        close(rfd);
                    }
                }
                close(sv[0]);
                int cst = 0;
                if (cp > 0) waitpid(cp, &cst, 0);
            } else {
                close(sv[0]); close(sv[1]);
            }
        }
        CHECK(ok_ux, "AF_UNIX socketpair sendmsg/recvmsg");
        CHECK(ok_scm, "AF_UNIX SCM_RIGHTS FD passing");
    }

    /* 39. Loopback TCP across fork + SO_REUSEADDR + EADDRINUSE + shutdown */
    {
        int ls = socket(AF_INET, SOCK_STREAM, 0);
        int one = 1;
        int ok_reuse = 0, ok_eaddr = 0, ok_tcp = 0, ok_shut = 0;
        int ae = 0;
        if (ls >= 0) {
            ok_reuse = (setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)) == 0);
            struct sockaddr_in sin;
            memset(&sin, 0, sizeof(sin));
            sin.sin_family = AF_INET;
            sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            sin.sin_port = htons(34567);
            if (bind(ls, (struct sockaddr *)&sin, sizeof(sin)) == 0 && listen(ls, 4) == 0) {
                int ls2 = socket(AF_INET, SOCK_STREAM, 0);
                if (ls2 >= 0) {
                    errno = 0;
                    int br = bind(ls2, (struct sockaddr *)&sin, sizeof(sin));
                    ae = errno;
                    ok_eaddr = (br == -1 && ae == EADDRINUSE);
                    close(ls2);
                }
                pid_t cp = fork();
                if (cp == 0) {
                    close(ls);
                    int cs = socket(AF_INET, SOCK_STREAM, 0);
                    if (cs < 0) _exit(1);
                    if (connect(cs, (struct sockaddr *)&sin, sizeof(sin)) != 0) _exit(2);
                    const char *m = "TCP_PING";
                    if (send(cs, m, 8, 0) != 8) _exit(3);
                    shutdown(cs, SHUT_WR);
                    char rb[16] = {0};
                    ssize_t n = recv(cs, rb, sizeof(rb) - 1, 0);
                    close(cs);
                    _exit((n == 8 && strcmp(rb, "TCP_PONG") == 0) ? 0 : 4);
                }
                struct sockaddr_in cli;
                socklen_t clen = sizeof(cli);
                int as = accept(ls, (struct sockaddr *)&cli, &clen);
                if (as >= 0) {
                    char rb[16] = {0};
                    ssize_t n = recv(as, rb, sizeof(rb) - 1, 0);
                    char eofb[4];
                    ssize_t eofn = recv(as, eofb, sizeof(eofb), 0);
                    ok_shut = (eofn == 0);
                    send(as, "TCP_PONG", 8, 0);
                    close(as);
                    int cst = 0;
                    if (cp > 0) waitpid(cp, &cst, 0);
                    ok_tcp = (n == 8 && strcmp(rb, "TCP_PING") == 0 && WIFEXITED(cst) && WEXITSTATUS(cst) == 0);
                }
            }
            close(ls);
        }
        CHECK(ok_reuse, "setsockopt SO_REUSEADDR");
        CHECK_MSG(ok_eaddr, "TCP bind duplicate EADDRINUSE", ae);
        CHECK(ok_tcp, "loopback TCP across fork");
        CHECK(ok_shut, "TCP shutdown(SHUT_WR) delivers EOF");
    }

    /* 40. Framed loopback UDP MSG_PEEK + 2 datagrams */
    {
        int rx = socket(AF_INET, SOCK_DGRAM, 0);
        int tx = socket(AF_INET, SOCK_DGRAM, 0);
        int ok_udp = 0;
        if (rx >= 0 && tx >= 0) {
            struct sockaddr_in sin;
            memset(&sin, 0, sizeof(sin));
            sin.sin_family = AF_INET;
            sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            sin.sin_port = htons(34568);
            if (bind(rx, (struct sockaddr *)&sin, sizeof(sin)) == 0) {
                sendto(tx, "DG1", 3, 0, (struct sockaddr *)&sin, sizeof(sin));
                sendto(tx, "DG222", 5, 0, (struct sockaddr *)&sin, sizeof(sin));
                char b0[16] = {0}, b1[16] = {0}, b2[16] = {0};
                ssize_t n0 = recv(rx, b0, sizeof(b0), MSG_PEEK);
                ssize_t n1 = recv(rx, b1, sizeof(b1), 0);
                ssize_t n2 = recv(rx, b2, sizeof(b2), 0);
                ok_udp = (n0 == 3 && strcmp(b0, "DG1") == 0 &&
                          n1 == 3 && strcmp(b1, "DG1") == 0 &&
                          n2 == 5 && strcmp(b2, "DG222") == 0);
            }
        }
        if (rx >= 0) close(rx);
        if (tx >= 0) close(tx);
        CHECK(ok_udp, "framed loopback UDP MSG_PEEK + 2 datagrams");
    }

    /* 41. getaddrinfo / getservbyname / getprotobyname */
    {
        struct addrinfo hints, *res = NULL;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        int gai = getaddrinfo("localhost", "http", &hints, &res);
        int ok_gai = 0;
        if (gai == 0 && res && res->ai_addr) {
            struct sockaddr_in *sa = (struct sockaddr_in *)res->ai_addr;
            ok_gai = (ntohl(sa->sin_addr.s_addr) == INADDR_LOOPBACK && ntohs(sa->sin_port) == 80);
        }
        if (res) freeaddrinfo(res);
        CHECK_MSG(ok_gai, "getaddrinfo(localhost, http)", gai);

        struct servent *sv = getservbyname("http", "tcp");
        CHECK(sv != NULL && ntohs((uint16_t)sv->s_port) == 80, "getservbyname(http, tcp)");

        struct protoent *pr = getprotobyname("tcp");
        CHECK(pr != NULL && pr->p_proto == 6, "getprotobyname(tcp)");
    }

    /* 42. fcntl(F_SETLK/F_GETLK) + flock */
    {
        const char *lfp = "/tmp/glt_lockfile";
        unlink(lfp);
        int lfd = open(lfp, O_CREAT | O_RDWR | O_TRUNC, 0644);
        int ok_flk = 0, ok_flock = 0;
        if (lfd >= 0) {
            struct flock fl;
            memset(&fl, 0, sizeof(fl));
            fl.l_type = F_WRLCK;
            fl.l_whence = SEEK_SET;
            fl.l_start = 0;
            fl.l_len = 16;
            pid_t ppid = getpid();
            if (fcntl(lfd, F_SETLK, &fl) == 0) {
                pid_t cp = fork();
                if (cp == 0) {
                    int cfd = open(lfp, O_RDWR);
                    if (cfd < 0) _exit(1);
                    struct flock q;
                    memset(&q, 0, sizeof(q));
                    q.l_type = F_WRLCK;
                    q.l_whence = SEEK_SET;
                    q.l_start = 0;
                    q.l_len = 16;
                    if (fcntl(cfd, F_GETLK, &q) != 0) _exit(2);
                    if (q.l_type != F_WRLCK || q.l_pid != ppid) _exit(3);
                    struct flock t;
                    memset(&t, 0, sizeof(t));
                    t.l_type = F_WRLCK;
                    t.l_whence = SEEK_SET;
                    t.l_start = 0;
                    t.l_len = 16;
                    errno = 0;
                    if (fcntl(cfd, F_SETLK, &t) != -1 || (errno != EAGAIN && errno != EACCES)) _exit(4);
                    close(cfd);
                    _exit(0);
                }
                int cst = 0;
                if (cp > 0 && waitpid(cp, &cst, 0) == cp && WIFEXITED(cst) && WEXITSTATUS(cst) == 0) {
                    ok_flk = 1;
                }
            }
            ok_flock = (flock(lfd, LOCK_EX | LOCK_NB) == 0 && flock(lfd, LOCK_UN) == 0);
            close(lfd);
            unlink(lfp);
        }
        CHECK(ok_flk, "fcntl F_SETLK/F_GETLK across fork");
        CHECK(ok_flock, "flock LOCK_EX/LOCK_UN");
    }

    /* 43. mkfifo across fork */
    {
        const char *ffp = "/tmp/glt_fifo";
        unlink(ffp);
        int ok_ff = 0;
        if (mkfifo(ffp, 0644) == 0) {
            pid_t cp = fork();
            if (cp == 0) {
                int wfd = open(ffp, O_WRONLY);
                if (wfd < 0) _exit(1);
                write_all(wfd, "FIFO_OK", 7);
                close(wfd);
                _exit(0);
            }
            int rfd = open(ffp, O_RDONLY);
            char fb[16] = {0};
            ssize_t rn = (rfd >= 0) ? read_all(rfd, fb, 7) : -1;
            if (rfd >= 0) close(rfd);
            int cst = 0;
            if (cp > 0) waitpid(cp, &cst, 0);
            ok_ff = (rn == 7 && strcmp(fb, "FIFO_OK") == 0 && WIFEXITED(cst) && WEXITSTATUS(cst) == 0);
            unlink(ffp);
        }
        CHECK(ok_ff, "mkfifo across fork");
    }

    /* 44. iconv UTF-8 -> UTF-16LE + setlocale C.UTF-8 + mbrtowc */
    {
        int ok_ic = 0;
        iconv_t cd = iconv_open("UTF-16LE", "UTF-8");
        if (cd != (iconv_t)-1) {
            char in_b[] = "\xE2\x82\xAC"; /* U+20AC Euro sign */
            char *ip = in_b;
            size_t il = 3;
            unsigned char out_b[8] = {0};
            char *op = (char *)out_b;
            size_t ol = sizeof(out_b);
            size_t ir = iconv(cd, &ip, &il, &op, &ol);
            if (ir != (size_t)-1 && (sizeof(out_b) - ol) == 2 &&
                out_b[0] == 0xAC && out_b[1] == 0x20) {
                ok_ic = 1;
            }
            iconv_close(cd);
        }
        CHECK(ok_ic, "iconv UTF-8 -> UTF-16LE (Euro)");

        const char *loc = setlocale(LC_CTYPE, "C.UTF-8");
        if (!loc) loc = setlocale(LC_CTYPE, "C.utf8");
        wchar_t wc = 0;
        mbstate_t mbs;
        memset(&mbs, 0, sizeof(mbs));
        size_t ml = mbrtowc(&wc, "\xE2\x82\xAC", 3, &mbs);
        CHECK(loc != NULL && ml == 3 && wc == 0x20AC, "setlocale(C.UTF-8) + mbrtowc(Euro)");
        setlocale(LC_CTYPE, "C");
    }

#ifndef STATIC_BUILD
    /* 45. dlopen/dlsym real shared plugin */
    {
        void *h = dlopen("/sys/Tests/libglt_plugin.so", RTLD_NOW);
        int ok_so = 0;
        if (h) {
            typedef int (*add_fn)(int, int);
            add_fn fn = (add_fn)dlsym(h, "glt_plugin_add");
            if (fn && fn(10, 20) == 68090) ok_so = 1;
            dlclose(h);
        } else {
            printf("  dlerror: %s\n", dlerror());
        }
        CHECK(ok_so, "dlopen/dlsym libglt_plugin.so");
    }
#endif

    /* 46. ChaCha20 getrandom() */
    {
        unsigned char b1[32] = {0}, b2[32] = {0};
        ssize_t r1 = getrandom(b1, sizeof(b1), 0);
        ssize_t r2 = getrandom(b2, sizeof(b2), 0);
        unsigned char nz = 0;
        for (size_t i = 0; i < sizeof(b1); i++) nz |= b1[i];
        CHECK(r1 == 32 && r2 == 32 && nz != 0 && memcmp(b1, b2, 32) != 0,
              "getrandom() ChaCha20 distinct non-zero 32B");
    }

    /* 47. statfs() + statfs64() */
    {
        struct statfs sf;
        struct statfs64 sf64;
        memset(&sf, 0, sizeof(sf));
        memset(&sf64, 0, sizeof(sf64));
        CHECK(statfs("/", &sf) == 0 && sf.f_bsize == 4096 && sf.f_blocks > 0, "statfs('/')");
        CHECK(statfs64("/", &sf64) == 0 && sf64.f_bsize == 4096 && sf64.f_blocks > 0, "statfs64('/')");
    }

    /* 48. pwritev2() / preadv2() (explicit offset + offset -1) */
    {
        const char *pvpath = "/tmp/glt_pwritev2";
        unlink(pvpath);
        int fd = open(pvpath, O_CREAT | O_RDWR | O_TRUNC, 0644);
        int ok_exp = 0, ok_cur = 0;
        if (fd >= 0) {
            struct iovec wv[2] = { { "AMIGA", 5 }, { "68060", 5 } };
            ssize_t wn = pwritev2(fd, wv, 2, 16, 0);
            char ra[6] = {0}, rb[6] = {0};
            struct iovec rv[2] = { { ra, 5 }, { rb, 5 } };
            ssize_t rn = preadv2(fd, rv, 2, 16, 0);
            ok_exp = (wn == 10 && rn == 10 && memcmp(ra, "AMIGA", 5) == 0 && memcmp(rb, "68060", 5) == 0);

            lseek(fd, 32, SEEK_SET);
            struct iovec wv2[1] = { { "POSCUR", 6 } };
            ssize_t wn2 = pwritev2(fd, wv2, 1, -1, 0);
            char rc[8] = {0};
            struct iovec rv2[1] = { { rc, 6 } };
            lseek(fd, 32, SEEK_SET);
            ssize_t rn2 = preadv2(fd, rv2, 1, -1, 0);
            ok_cur = (wn2 == 6 && rn2 == 6 && memcmp(rc, "POSCUR", 6) == 0);
            close(fd);
            unlink(pvpath);
        }
        CHECK(ok_exp, "pwritev2/preadv2 explicit offset");
        CHECK(ok_cur, "pwritev2/preadv2 offset -1 (current pos)");
    }

    /* 49. sendfile() from file to AF_UNIX socketpair */
    {
        const char *sfpath = "/tmp/glt_sendfile";
        unlink(sfpath);
        int ok_sf = 0;
        int fd = open(sfpath, O_CREAT | O_RDWR | O_TRUNC, 0644);
        int sv[2] = { -1, -1 };
        if (fd >= 0 && socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0) {
            const char *msg = "SENDFILE_68060";
            if (write(fd, msg, 14) == 14) {
                off_t off = 0;
                ssize_t sn = sendfile(sv[0], fd, &off, 14);
                char buf[20] = {0};
                ssize_t rn = read(sv[1], buf, 14);
                ok_sf = (sn == 14 && off == 14 && rn == 14 && memcmp(buf, msg, 14) == 0);
            }
        }
        if (sv[0] >= 0) close(sv[0]);
        if (sv[1] >= 0) close(sv[1]);
        if (fd >= 0) close(fd);
        unlink(sfpath);
        CHECK(ok_sf, "sendfile() to AF_UNIX socketpair");
    }

    /* 50. Infinite-timeout poll(-1) and epoll_wait(-1) > 250ms */
    {
        int pfd[2];
        int ok_poll = 0, ok_ep = 0;
        if (pipe(pfd) == 0) {
            pid_t cp = fork();
            if (cp == 0) {
                close(pfd[0]);
                struct timespec ts = { 0, 260000000L };
                nanosleep(&ts, NULL);
                (void)write(pfd[1], "W", 1);
                close(pfd[1]);
                _exit(0);
            }
            close(pfd[1]);
            uint64_t t0 = now_ns_mono();
            struct pollfd pf = { pfd[0], POLLIN, 0 };
            int pr = poll(&pf, 1, -1);
            uint64_t dt_ms = (now_ns_mono() - t0) / 1000000ULL;
            char ch = 0;
            ssize_t rn = read(pfd[0], &ch, 1);
            close(pfd[0]);
            int cst = 0; if (cp > 0) waitpid(cp, &cst, 0);
            ok_poll = (pr == 1 && (pf.revents & POLLIN) && rn == 1 && ch == 'W' && dt_ms >= 200ULL);
        }
        CHECK(ok_poll, "poll(-1) waits >200ms without early timeout");

        if (pipe(pfd) == 0) {
            int ep = epoll_create1(EPOLL_CLOEXEC);
            struct epoll_event ev;
            memset(&ev, 0, sizeof(ev));
            ev.events = EPOLLIN;
            ev.data.fd = pfd[0];
            if (ep >= 0 && epoll_ctl(ep, EPOLL_CTL_ADD, pfd[0], &ev) == 0) {
                pid_t cp = fork();
                if (cp == 0) {
                    close(ep);
                    close(pfd[0]);
                    struct timespec ts = { 0, 260000000L };
                    nanosleep(&ts, NULL);
                    (void)write(pfd[1], "E", 1);
                    close(pfd[1]);
                    _exit(0);
                }
                close(pfd[1]);
                uint64_t t0 = now_ns_mono();
                struct epoll_event out;
                int er = epoll_wait(ep, &out, 1, -1);
                uint64_t dt_ms = (now_ns_mono() - t0) / 1000000ULL;
                char ch = 0;
                ssize_t rn = read(pfd[0], &ch, 1);
                int cst = 0; if (cp > 0) waitpid(cp, &cst, 0);
                ok_ep = (er == 1 && out.data.fd == pfd[0] && rn == 1 && ch == 'E' && dt_ms >= 200ULL);
            }
            if (ep >= 0) close(ep);
            close(pfd[0]);
        }
        CHECK(ok_ep, "epoll_wait(-1) waits >200ms without early timeout");
    }

    /* 51. SA_RESTART + sigsuspend + ucontext_t */
    {
        struct sigaction sa, oldsa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_sigaction = usr1_sa_handler;
        sa.sa_flags = SA_SIGINFO | SA_RESTART;
        sigemptyset(&sa.sa_mask);
        g_usr1_got = 0;
        g_uc_ok = 0;
        sigaction(SIGUSR1, &sa, &oldsa);

        int pfd[2];
        int ok_rst = 0;
        if (pipe(pfd) == 0) {
            pid_t ppid = getpid();
            pid_t cp = fork();
            if (cp == 0) {
                close(pfd[0]);
                struct timespec ts = { 0, 40000000L };
                nanosleep(&ts, NULL);
                kill(ppid, SIGUSR1);
                nanosleep(&ts, NULL);
                (void)write(pfd[1], "RST", 3);
                close(pfd[1]);
                _exit(0);
            }
            close(pfd[1]);
            char buf[8] = {0};
            ssize_t rn = read(pfd[0], buf, 3);
            close(pfd[0]);
            int cst = 0; if (cp > 0) waitpid(cp, &cst, 0);
            ok_rst = (rn == 3 && memcmp(buf, "RST", 3) == 0 && g_usr1_got >= 1);
        }
        CHECK(ok_rst, "SA_RESTART restarts interrupted pipe read()");
        CHECK(g_uc_ok == 1, "ucontext_t version==2 and R_PC!=0 in SA_SIGINFO");

        /* sigsuspend preserves & restores original signal mask */
        int ok_ss = 0;
        sigset_t blk, empty, cur;
        sigemptyset(&blk); sigaddset(&blk, SIGUSR1);
        sigemptyset(&empty);
        if (sigprocmask(SIG_BLOCK, &blk, NULL) == 0) {
            g_usr1_got = 0;
            pid_t ppid = getpid();
            pid_t cp = fork();
            if (cp == 0) {
                struct timespec ts = { 0, 30000000L };
                nanosleep(&ts, NULL);
                kill(ppid, SIGUSR1);
                _exit(0);
            }
            errno = 0;
            int sr = sigsuspend(&empty);
            int se = errno;
            memset(&cur, 0, sizeof(cur));
            sigprocmask(SIG_SETMASK, NULL, &cur);
            int cst = 0; if (cp > 0) waitpid(cp, &cst, 0);
            ok_ss = (sr == -1 && se == EINTR && g_usr1_got >= 1 && sigismember(&cur, SIGUSR1) == 1);
            sigprocmask(SIG_UNBLOCK, &blk, NULL);
        }
        CHECK(ok_ss, "sigsuspend() delivers SIGUSR1 and restores mask");
        sigaction(SIGUSR1, &oldsa, NULL);
    }

    /* 52. PTY (/dev/ptmx + /dev/pts/N) */
    {
        int ok_pty = 0, ok_ws = 0;
        int mfd = posix_openpt(O_RDWR | O_NOCTTY);
        if (mfd >= 0 && grantpt(mfd) == 0 && unlockpt(mfd) == 0) {
            const char *sname = ptsname(mfd);
            if (sname && strncmp(sname, "/dev/pts/", 9) == 0) {
                int sfd = open(sname, O_RDWR | O_NOCTTY);
                if (sfd >= 0) {
                    struct termios tio;
                    if (tcgetattr(sfd, &tio) == 0) {
                        tio.c_lflag &= (tcflag_t)~ECHO;
                        tio.c_oflag &= (tcflag_t)~OPOST;
                        tio.c_iflag &= (tcflag_t)~ICRNL;
                        tcsetattr(sfd, TCSANOW, &tio);
                    }
                    char rb[16] = {0};
                    ssize_t w1 = write(mfd, "PING", 4);
                    ssize_t r1 = read(sfd, rb, 4);
                    char rb2[16] = {0};
                    ssize_t w2 = write(sfd, "PONG", 4);
                    ssize_t r2 = read(mfd, rb2, 4);
                    ok_pty = (w1 == 4 && r1 == 4 && memcmp(rb, "PING", 4) == 0 &&
                              w2 == 4 && r2 == 4 && memcmp(rb2, "PONG", 4) == 0);
                    struct winsize ws = { 40, 120, 800, 600 }, ws2 = {0};
                    ok_ws = (ioctl(mfd, TIOCSWINSZ, &ws) == 0 &&
                             ioctl(sfd, TIOCGWINSZ, &ws2) == 0 &&
                             ws2.ws_row == 40 && ws2.ws_col == 120);
                    close(sfd);
                }
            }
        }
        if (mfd >= 0) close(mfd);
        CHECK(ok_pty, "PTY /dev/ptmx <-> /dev/pts/N bidirectional I/O");
        CHECK(ok_ws, "PTY TIOCSWINSZ / TIOCGWINSZ");
    }

    /* 53. getifaddrs() via AF_NETLINK */
    {
        struct ifaddrs *ifap = NULL;
        int got_lo = 0, got_eth0 = 0;
        if (getifaddrs(&ifap) == 0 && ifap) {
            for (struct ifaddrs *it = ifap; it; it = it->ifa_next) {
                if (!it->ifa_name) continue;
                if (strcmp(it->ifa_name, "lo") == 0 && it->ifa_addr && it->ifa_addr->sa_family == AF_INET) {
                    struct sockaddr_in *sin = (struct sockaddr_in *)it->ifa_addr;
                    if (ntohl(sin->sin_addr.s_addr) == 0x7F000001U) got_lo = 1;
                }
                if (strcmp(it->ifa_name, "eth0") == 0) got_eth0 = 1;
            }
            freeifaddrs(ifap);
        }
        CHECK(got_lo && got_eth0, "getifaddrs() via AF_NETLINK (lo=127.0.0.1 + eth0)");
    }

    /* 54. SysV IPC (shm, sem, msg) */
    {
        /* SHM across fork */
        int ok_shm = 0;
        int shmid = shmget(IPC_PRIVATE, 4096, IPC_CREAT | 0600);
        if (shmid >= 0) {
            uint32_t *ptr = (uint32_t *)shmat(shmid, NULL, 0);
            if (ptr != (void *)-1) {
                *ptr = 0;
                pid_t cp = fork();
                if (cp == 0) {
                    uint32_t *cp_ptr = (uint32_t *)shmat(shmid, NULL, 0);
                    if (cp_ptr == (void *)-1) _exit(1);
                    *cp_ptr = 0x68060512U;
                    shmdt(cp_ptr);
                    _exit(0);
                }
                int cst = 0;
                if (cp > 0) waitpid(cp, &cst, 0);
                ok_shm = (WIFEXITED(cst) && WEXITSTATUS(cst) == 0 && *ptr == 0x68060512U);
                shmdt(ptr);
            }
            shmctl(shmid, IPC_RMID, NULL);
        }
        CHECK(ok_shm, "SysV shmget/shmat/shmdt/shmctl across fork");

        /* SEM */
        int ok_sem = 0;
        union semun_local { int val; struct semid_ds *buf; unsigned short *array; } su;
        int semid = semget(IPC_PRIVATE, 1, IPC_CREAT | 0600);
        if (semid >= 0) {
            su.val = 5;
            if (semctl(semid, 0, SETVAL, su) == 0) {
                struct sembuf sb = { 0, -2, 0 };
                if (semop(semid, &sb, 1) == 0 && semctl(semid, 0, GETVAL) == 3) {
                    ok_sem = 1;
                }
            }
            semctl(semid, 0, IPC_RMID);
        }
        CHECK(ok_sem, "SysV semget/SETVAL/semop/GETVAL/IPC_RMID");

        /* MSG */
        int ok_msg = 0;
        int msqid = msgget(IPC_PRIVATE, IPC_CREAT | 0600);
        if (msqid >= 0) {
            struct { long mtype; char mtext[16]; } sbuf, rbuf;
            sbuf.mtype = 7;
            strcpy(sbuf.mtext, "MSG68060");
            memset(&rbuf, 0, sizeof(rbuf));
            if (msgsnd(msqid, &sbuf, 9, 0) == 0) {
                ssize_t rn = msgrcv(msqid, &rbuf, sizeof(rbuf.mtext), 7, 0);
                ok_msg = (rn == 9 && rbuf.mtype == 7 && strcmp(rbuf.mtext, "MSG68060") == 0);
            }
            msgctl(msqid, IPC_RMID, NULL);
        }
        CHECK(ok_msg, "SysV msgget/msgsnd/msgrcv/msgctl");
    }

    /* 55. signalfd + fallocate + sched_getaffinity + getgroups + getresuid + 320 concurrent VMAs */
    {
        /* signalfd */
        int ok_sfd = 0;
        sigset_t s2;
        sigemptyset(&s2); sigaddset(&s2, SIGUSR2);
        if (sigprocmask(SIG_BLOCK, &s2, NULL) == 0) {
            int sfd = signalfd(-1, &s2, SFD_NONBLOCK | SFD_CLOEXEC);
            if (sfd >= 0) {
                raise(SIGUSR2);
                struct pollfd pf = { sfd, POLLIN, 0 };
                struct signalfd_siginfo ssi;
                memset(&ssi, 0, sizeof(ssi));
                if (poll(&pf, 1, 100) == 1 && (pf.revents & POLLIN) &&
                    read(sfd, &ssi, sizeof(ssi)) == (ssize_t)sizeof(ssi) &&
                    ssi.ssi_signo == SIGUSR2) {
                    ok_sfd = 1;
                }
                close(sfd);
            }
            sigprocmask(SIG_UNBLOCK, &s2, NULL);
        }
        CHECK(ok_sfd, "signalfd4(SIGUSR2) + poll + read");

        /* fallocate */
        const char *fapath = "/tmp/glt_falloc";
        unlink(fapath);
        int ok_fa = 0;
        int fafd = open(fapath, O_CREAT | O_RDWR | O_TRUNC, 0644);
        if (fafd >= 0) {
            struct stat st;
            if (fallocate(fafd, 0, 0, 8192) == 0 && fstat(fafd, &st) == 0 && st.st_size >= 8192) {
                ok_fa = 1;
            }
            close(fafd);
            unlink(fapath);
        }
        CHECK(ok_fa, "fallocate(8192)");

        /* sched_getaffinity + getgroups + getresuid */
        cpu_set_t cs;
        CPU_ZERO(&cs);
        uid_t ru = 1, eu = 1, su = 1;
        CHECK(sched_getaffinity(0, sizeof(cs), &cs) == 0 && CPU_ISSET(0, &cs), "sched_getaffinity(CPU0)");
        CHECK(getgroups(0, NULL) >= 0 && getresuid(&ru, &eu, &su) == 0, "getgroups() + getresuid()");

        /* 320 concurrent anonymous mmap VMAs */
        void *ptrs[320];
        int ok_vma = 1;
        for (int i = 0; i < 320; i++) {
            ptrs[i] = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (ptrs[i] == MAP_FAILED) { ok_vma = 0; break; }
            *(volatile uint32_t *)ptrs[i] = (uint32_t)(0x564D0000U + i);
        }
        if (ok_vma) {
            for (int i = 0; i < 320; i++) {
                if (*(volatile uint32_t *)ptrs[i] != (uint32_t)(0x564D0000U + i)) { ok_vma = 0; break; }
            }
        }
        for (int i = 0; i < 320; i++) {
            if (ptrs[i] && ptrs[i] != MAP_FAILED) munmap(ptrs[i], 4096);
        }
        CHECK(ok_vma, "320 concurrent mmap() VMAs + munmap()");
    }

    /* ==================== POSIX & glibc 2.39 Audit Regression Suite ==================== */
    {
        /* 1. clock_nanosleep TIMER_ABSTIME (CLOCK_REALTIME + CLOCK_MONOTONIC) */
        struct timespec trt, tmo, t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        clock_gettime(CLOCK_REALTIME, &trt);
        trt.tv_nsec += 30000000L;
        if (trt.tv_nsec >= 1000000000L) { trt.tv_sec++; trt.tv_nsec -= 1000000000L; }
        int rc_rt = clock_nanosleep(CLOCK_REALTIME, TIMER_ABSTIME, &trt, NULL);
        clock_gettime(CLOCK_MONOTONIC, &tmo);
        tmo.tv_nsec += 20000000L;
        if (tmo.tv_nsec >= 1000000000L) { tmo.tv_sec++; tmo.tv_nsec -= 1000000000L; }
        int rc_mo = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &tmo, NULL);
        clock_gettime(CLOCK_MONOTONIC, &t1);
        long el_ms = (long)((t1.tv_sec - t0.tv_sec) * 1000L + (t1.tv_nsec - t0.tv_nsec) / 1000000L);
        CHECK(rc_rt == 0 && rc_mo == 0 && el_ms >= 15 && el_ms < 2000, "clock_nanosleep TIMER_ABSTIME REALTIME+MONOTONIC");

        /* 2. pthread_cond_timedwait with CLOCK_MONOTONIC (FUTEX_WAIT_BITSET) */
        pthread_condattr_t cat;
        pthread_cond_t cv;
        pthread_mutex_t cm = PTHREAD_MUTEX_INITIALIZER;
        int ok_cv = 0;
        if (pthread_condattr_init(&cat) == 0 &&
            pthread_condattr_setclock(&cat, CLOCK_MONOTONIC) == 0 &&
            pthread_cond_init(&cv, &cat) == 0) {
            clock_gettime(CLOCK_MONOTONIC, &t0);
            struct timespec dl = t0;
            dl.tv_nsec += 30000000L;
            if (dl.tv_nsec >= 1000000000L) { dl.tv_sec++; dl.tv_nsec -= 1000000000L; }
            pthread_mutex_lock(&cm);
            int wrc = pthread_cond_timedwait(&cv, &cm, &dl);
            pthread_mutex_unlock(&cm);
            clock_gettime(CLOCK_MONOTONIC, &t1);
            el_ms = (long)((t1.tv_sec - t0.tv_sec) * 1000L + (t1.tv_nsec - t0.tv_nsec) / 1000000L);
            ok_cv = (wrc == ETIMEDOUT && el_ms >= 15 && el_ms < 2000);
            pthread_cond_destroy(&cv);
            pthread_condattr_destroy(&cat);
        }
        pthread_mutex_destroy(&cm);
        CHECK(ok_cv, "pthread_cond_timedwait(CLOCK_MONOTONIC) abstime");

        /* 3. timerfd CLOCK_MONOTONIC + TFD_TIMER_ABSTIME */
        int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        int ok_tfd = 0;
        if (tfd >= 0) {
            struct itimerspec its;
            memset(&its, 0, sizeof(its));
            clock_gettime(CLOCK_MONOTONIC, &its.it_value);
            its.it_value.tv_nsec += 25000000L;
            if (its.it_value.tv_nsec >= 1000000000L) { its.it_value.tv_sec++; its.it_value.tv_nsec -= 1000000000L; }
            if (timerfd_settime(tfd, TFD_TIMER_ABSTIME, &its, NULL) == 0) {
                struct timespec sl = { 0, 60000000L };
                nanosleep(&sl, NULL);
                uint64_t exp = 0;
                if (read(tfd, &exp, sizeof(exp)) == 8 && exp >= 1) ok_tfd = 1;
            }
            close(tfd);
        }
        CHECK(ok_tfd, "timerfd(CLOCK_MONOTONIC, TFD_TIMER_ABSTIME)");

        /* 4. SysV IPC big-endian ABI (mode@+20, shm_nattch@+72, msg_qbytes@+68) + blocking + SEM_UNDO */
        int shmid = shmget(IPC_PRIVATE, 4096, IPC_CREAT | 0640);
        struct shmid_ds sds;
        int ok_shmabi = 0;
        if (shmid >= 0) {
            void *p = shmat(shmid, NULL, 0);
            if (p != (void *)-1) {
                memset(&sds, 0, sizeof(sds));
                if (shmctl(shmid, IPC_STAT, &sds) == 0 &&
                    (sds.shm_perm.mode & 0777) == 0640 && sds.shm_nattch == 1) {
                    shmdt(p);
                    memset(&sds, 0, sizeof(sds));
                    if (shmctl(shmid, IPC_STAT, &sds) == 0 && sds.shm_nattch == 0) ok_shmabi = 1;
                } else shmdt(p);
            }
            shmctl(shmid, IPC_RMID, NULL);
        }
        CHECK(ok_shmabi, "SysV shmctl(IPC_STAT) mode & shm_nattch ABI");

        int qid = msgget(IPC_PRIVATE, IPC_CREAT | 0640);
        int ok_msgabi = 0, ok_msgblk = 0;
        if (qid >= 0) {
            struct { long mtype; char text[16]; } mb = { 7, "hi-sysv" };
            struct msqid_ds mds;
            if (msgsnd(qid, &mb, 7, 0) == 0 && msgctl(qid, IPC_STAT, &mds) == 0 &&
                (mds.msg_perm.mode & 0777) == 0640 && mds.msg_qbytes > 0 &&
                mds.msg_qnum == 1 && mds.msg_cbytes == 7) {
                ok_msgabi = 1;
            }
            memset(&mb, 0, sizeof(mb));
            msgrcv(qid, &mb, sizeof(mb.text), 0, IPC_NOWAIT);
            pid_t mp = fork();
            if (mp == 0) {
                struct { long mtype; char text[16]; } rb;
                ssize_t n = msgrcv(qid, &rb, sizeof(rb.text), 9, 0);
                _exit((n == 4 && memcmp(rb.text, "wake", 4) == 0) ? 0 : 1);
            } else if (mp > 0) {
                struct timespec sl = { 0, 20000000L };
                nanosleep(&sl, NULL);
                struct { long mtype; char text[16]; } sb = { 9, "wake" };
                msgsnd(qid, &sb, 4, 0);
                int st = 0;
                waitpid(mp, &st, 0);
                ok_msgblk = (WIFEXITED(st) && WEXITSTATUS(st) == 0);
            }
            msgctl(qid, IPC_RMID, NULL);
        }
        CHECK(ok_msgabi && ok_msgblk, "SysV msgctl ABI & blocking msgrcv across fork");

        int semid = semget(IPC_PRIVATE, 1, IPC_CREAT | 0640);
        int ok_sem = 0;
        if (semid >= 0) {
            semctl(semid, 0, SETVAL, 1);
            pid_t sp = fork();
            if (sp == 0) {
                struct sembuf sb = { 0, -1, SEM_UNDO };
                if (semop(semid, &sb, 1) != 0) _exit(2);
                _exit(0); /* exit without releasing: SEM_UNDO must restore to 1 */
            } else if (sp > 0) {
                int st = 0; waitpid(sp, &st, 0);
                int v_after_undo = semctl(semid, 0, GETVAL);
                semctl(semid, 0, SETVAL, 0);
                pid_t sp2 = fork();
                if (sp2 == 0) {
                    struct sembuf sb = { 0, -1, 0 };
                    _exit(semop(semid, &sb, 1) == 0 ? 0 : 3);
                } else if (sp2 > 0) {
                    struct timespec sl = { 0, 20000000L };
                    nanosleep(&sl, NULL);
                    struct sembuf post = { 0, 1, 0 };
                    semop(semid, &post, 1);
                    int st2 = 0; waitpid(sp2, &st2, 0);
                    ok_sem = (WIFEXITED(st) && WEXITSTATUS(st) == 0 && v_after_undo == 1 &&
                              WIFEXITED(st2) && WEXITSTATUS(st2) == 0);
                }
            }
            semctl(semid, 0, IPC_RMID);
        }
        CHECK(ok_sem, "SysV semop SEM_UNDO + blocking wait across fork");

        /* 5. POSIX timer_create / timer_settime / timer_gettime / timer_delete */
        struct sigaction nsa, osa;
        memset(&nsa, 0, sizeof(nsa));
        nsa.sa_sigaction = usr2_si_handler;
        nsa.sa_flags = SA_SIGINFO;
        sigaction(SIGUSR2, &nsa, &osa);
        g_usr2_code = 0; g_usr2_val = 0;
        struct sigevent sev;
        memset(&sev, 0, sizeof(sev));
        sev.sigev_notify = SIGEV_SIGNAL;
        sev.sigev_signo = SIGUSR2;
        sev.sigev_value.sival_int = 0x1234;
        timer_t ptim;
        int ok_ptim = 0;
        if (timer_create(CLOCK_MONOTONIC, &sev, &ptim) == 0) {
            struct itimerspec its, cur;
            memset(&its, 0, sizeof(its));
            its.it_value.tv_nsec = 25000000L;
            if (timer_settime(ptim, 0, &its, NULL) == 0 && timer_gettime(ptim, &cur) == 0) {
                struct timespec sl = { 0, 80000000L };
                nanosleep(&sl, NULL);
                ok_ptim = (g_usr2_code == SI_TIMER && g_usr2_val == 0x1234);
            }
            timer_delete(ptim);
        }
        CHECK(ok_ptim, "POSIX timer_create/settime/gettime/delete (SI_TIMER)");

        /* 6. sigqueue() delivers SI_QUEUE + si_value */
        g_usr2_code = 0; g_usr2_val = 0;
        union sigval sv = { .sival_int = 0x5678 };
        int sq_rc = sigqueue(getpid(), SIGUSR2, sv);
        CHECK(sq_rc == 0 && g_usr2_code == SI_QUEUE && g_usr2_val == 0x5678, "sigqueue() SI_QUEUE + sival_int");
        sigaction(SIGUSR2, &osa, NULL);

        /* 7. sigwait() across worker pthread */
        sigset_t sws, old_sws;
        sigemptyset(&sws);
        sigaddset(&sws, SIGUSR2);
        pthread_sigmask(SIG_BLOCK, &sws, &old_sws);
        pthread_t swt;
        struct sigwait_arg swa = { pthread_self(), SIGUSR2 };
        int got_sw = 0;
        if (pthread_create(&swt, NULL, sigwait_sender_fn, &swa) == 0) {
            sigwait(&sws, &got_sw);
            pthread_join(swt, NULL);
        }
        pthread_sigmask(SIG_SETMASK, &old_sws, NULL);
        CHECK(got_sw == SIGUSR2, "sigwait() across pthread_kill");

        /* 8. waitid(WSTOPPED|WCONTINUED) + SA_NOCLDWAIT auto-reap */
        int ok_wid = 0;
        pid_t wp = fork();
        if (wp == 0) {
            for (;;) pause();
        } else if (wp > 0) {
            siginfo_t wi;
            kill(wp, SIGSTOP);
            memset(&wi, 0, sizeof(wi));
            int r1 = waitid(P_PID, (id_t)wp, &wi, WSTOPPED);
            int s1 = (r1 == 0 && wi.si_code == CLD_STOPPED && wi.si_pid == wp);
            kill(wp, SIGCONT);
            memset(&wi, 0, sizeof(wi));
            int r2 = waitid(P_PID, (id_t)wp, &wi, WCONTINUED);
            int s2 = (r2 == 0 && wi.si_code == CLD_CONTINUED && wi.si_pid == wp);
            kill(wp, SIGKILL);
            int wst = 0; waitpid(wp, &wst, 0);
            ok_wid = s1 && s2;
        }
        struct sigaction nca, oca;
        memset(&nca, 0, sizeof(nca));
        nca.sa_handler = SIG_DFL;
        nca.sa_flags = SA_NOCLDWAIT;
        sigaction(SIGCHLD, &nca, &oca);
        int ok_ncw = 0;
        pid_t np = fork();
        if (np == 0) _exit(0);
        else if (np > 0) {
            errno = 0;
            pid_t wrc = waitpid(np, NULL, 0);
            ok_ncw = (wrc == -1 && errno == ECHILD);
        }
        sigaction(SIGCHLD, &oca, NULL);
        CHECK(ok_wid && ok_ncw, "waitid(WSTOPPED|WCONTINUED) + SA_NOCLDWAIT");

        /* 9. PTHREAD_MUTEX_ROBUST EOWNERDEAD + get_robust_list syscall */
        pthread_mutexattr_t rma;
        pthread_mutex_t rmtx;
        int ok_rob = 0;
        if (pthread_mutexattr_init(&rma) == 0 &&
            pthread_mutexattr_setrobust(&rma, PTHREAD_MUTEX_ROBUST) == 0 &&
            pthread_mutex_init(&rmtx, &rma) == 0) {
            pthread_t rt;
            if (pthread_create(&rt, NULL, robust_owner_fn, &rmtx) == 0) {
                pthread_join(rt, NULL);
                int lrc = pthread_mutex_lock(&rmtx);
                if (lrc == EOWNERDEAD && pthread_mutex_consistent(&rmtx) == 0 &&
                    pthread_mutex_unlock(&rmtx) == 0) {
                    ok_rob = 1;
                }
            }
            pthread_mutex_destroy(&rmtx);
            pthread_mutexattr_destroy(&rma);
        }
        void *rl_head = NULL; size_t rl_len = 0;
        int grl_rc = (int)syscall(SYS_get_robust_list, 0, &rl_head, &rl_len);
        CHECK(ok_rob && grl_rc == 0 && rl_len == 12, "PTHREAD_MUTEX_ROBUST EOWNERDEAD + get_robust_list");

        /* 10. setrlimit/getrlimit/prlimit persistence */
        struct rlimit rlo, rln, rlc;
        int ok_rl = 0;
        if (getrlimit(RLIMIT_NOFILE, &rlo) == 0 && rlo.rlim_cur >= 64) {
            rln = rlo;
            rln.rlim_cur = 64;
            if (setrlimit(RLIMIT_NOFILE, &rln) == 0 &&
                prlimit(0, RLIMIT_NOFILE, NULL, &rlc) == 0 && rlc.rlim_cur == 64) {
                ok_rl = 1;
            }
            setrlimit(RLIMIT_NOFILE, &rlo);
        }
        CHECK(ok_rl, "setrlimit()/prlimit() RLIMIT_NOFILE persistence");

        /* 11. setresuid/getresuid suid + setgroups/getgroups */
        uid_t oru = 0, oeu = 0, osu = 0, ru = 0, eu = 0, su = 0;
        int ok_cred = 0;
        if (getresuid(&oru, &oeu, &osu) == 0 &&
            setresuid(-1, -1, 1234) == 0 &&
            getresuid(&ru, &eu, &su) == 0 && su == 1234) {
            setresuid(oru, oeu, osu);
            ok_cred = 1;
        }
        gid_t og[16]; int ogn = getgroups(16, og);
        gid_t ng[2] = { 42, 99 }, rg[4] = { 0 };
        int ok_grp = 0;
        if (setgroups(2, ng) == 0 && getgroups(0, NULL) == 2 &&
            getgroups(4, rg) == 2 && rg[0] == 42 && rg[1] == 99) {
            ok_grp = 1;
        }
        if (ogn >= 0) setgroups((size_t)ogn, og);
        CHECK(ok_cred && ok_grp, "setresuid(suid) + setgroups()/getgroups()");

        /* 12. fexecve() self-test via --fexecve-child */
        int ok_fex = 0;
        if (argc > 0 && argv[0]) {
            int efd = open(argv[0], O_RDONLY);
            if (efd >= 0) {
                pid_t fp = fork();
                if (fp == 0) {
                    char *nargv[] = { argv[0], "--fexecve-child", NULL };
                    fexecve(efd, nargv, environ);
                    _exit(98);
                } else if (fp > 0) {
                    int fst = 0; waitpid(fp, &fst, 0);
                    ok_fex = (WIFEXITED(fst) && WEXITSTATUS(fst) == 42);
                }
                close(efd);
            }
        }
        CHECK(ok_fex, "fexecve() via open fd");

        /* 13. readlink("/proc/self/fd/N") + ttyname_r on PTY slave */
        int ok_pfd = 0;
        const char *tfile = "/tmp/glt_proc_fd.txt";
        int rfd = open(tfile, O_CREAT | O_RDWR | O_TRUNC, 0644);
        if (rfd >= 0) {
            char lp[64], rb[256];
            snprintf(lp, sizeof(lp), "/proc/self/fd/%d", rfd);
            ssize_t rn = readlink(lp, rb, sizeof(rb) - 1);
            if (rn > 0) { rb[rn] = '\0'; ok_pfd = (strstr(rb, "glt_proc_fd.txt") != NULL); }
            close(rfd);
            unlink(tfile);
        }
        int ok_tty = 0;
        int ptm = posix_openpt(O_RDWR | O_NOCTTY);
        if (ptm >= 0) {
            if (grantpt(ptm) == 0 && unlockpt(ptm) == 0) {
                char ptn[64];
                if (ptsname_r(ptm, ptn, sizeof(ptn)) == 0) {
                    int pts = open(ptn, O_RDWR | O_NOCTTY);
                    if (pts >= 0) {
                        char tnb[64];
                        if (ttyname_r(pts, tnb, sizeof(tnb)) == 0 && strcmp(tnb, ptn) == 0) ok_tty = 1;
                        close(pts);
                    }
                }
            }
            close(ptm);
        }
        CHECK(ok_pfd && ok_tty, "readlink(/proc/self/fd/N) + ttyname_r(PTY)");

        /* 14. fchmodat(AT_SYMLINK_NOFOLLOW) + statfs ENOENT + sched_getcpu() */
        const char *slf = "/tmp/glt_sym_chk";
        unlink(slf);
        symlink("/tmp/glt_no_target", slf);
        errno = 0;
        int fc_rc = fchmodat(AT_FDCWD, slf, 0600, AT_SYMLINK_NOFOLLOW);
        int fc_err = errno;
        unlink(slf);
        struct statfs sfs;
        errno = 0;
        int sf_rc = statfs("/tmp/definitely_missing_dir_xyz", &sfs);
        int sf_err = errno;
        CHECK(fc_rc == -1 && fc_err == EOPNOTSUPP && sf_rc == -1 && sf_err == ENOENT && sched_getcpu() >= 0,
              "fchmodat(NOFOLLOW) + statfs(ENOENT) + sched_getcpu()");

        /* 15. EPOLLET edge-triggered epoll */
        int ep = epoll_create1(0), epp[2];
        int ok_et = 0;
        if (ep >= 0 && pipe(epp) == 0) {
            struct epoll_event ev = { .events = EPOLLIN | EPOLLET, .data.u32 = 1 };
            struct epoll_event out;
            if (epoll_ctl(ep, EPOLL_CTL_ADD, epp[0], &ev) == 0) {
                char b = 'X';
                write(epp[1], &b, 1);
                int r1 = epoll_wait(ep, &out, 1, 0);
                int r2 = epoll_wait(ep, &out, 1, 0);
                read(epp[0], &b, 1);
                write(epp[1], &b, 1);
                int r3 = epoll_wait(ep, &out, 1, 0);
                ok_et = (r1 == 1 && r2 == 0 && r3 == 1);
            }
            close(epp[0]); close(epp[1]); close(ep);
        }
        CHECK(ok_et, "EPOLLET edge-triggered epoll");

        /* 16. madvise(MADV_DONTNEED) + mincore() + MAP_FIXED_NOREPLACE */
        void *mp = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        int ok_vm = 0;
        if (mp != MAP_FAILED) {
            memset(mp, 0x5A, 4096);
            unsigned char vec = 0;
            int mc1 = mincore(mp, 4096, &vec);
            errno = 0;
            void *dup = mmap(mp, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
            int dup_e = errno;
            int md = madvise(mp, 4096, MADV_DONTNEED);
            unsigned char z = ((volatile unsigned char *)mp)[0];
            ok_vm = (mc1 == 0 && (vec & 1) && dup == MAP_FAILED && dup_e == EEXIST && md == 0 && z == 0);
            munmap(mp, 4096);
        }
        CHECK(ok_vm, "madvise(DONTNEED) + mincore() + MAP_FIXED_NOREPLACE");

        /* 17. AF_UNIX abstract socket + SOCK_SEQPACKET socketpair */
        int srv = socket(AF_UNIX, SOCK_STREAM, 0);
        int cli = socket(AF_UNIX, SOCK_STREAM, 0);
        int ok_abs = 0;
        if (srv >= 0 && cli >= 0) {
            struct sockaddr_un au, gn;
            memset(&au, 0, sizeof(au));
            au.sun_family = AF_UNIX;
            const char *aname = "aix_abs_test";
            size_t alen = offsetof(struct sockaddr_un, sun_path) + 1 + strlen(aname);
            memcpy(au.sun_path + 1, aname, strlen(aname));
            if (bind(srv, (struct sockaddr *)&au, (socklen_t)alen) == 0 && listen(srv, 4) == 0 &&
                connect(cli, (struct sockaddr *)&au, (socklen_t)alen) == 0) {
                int acc = accept(srv, NULL, NULL);
                socklen_t gl = sizeof(gn);
                memset(&gn, 0, sizeof(gn));
                if (acc >= 0 && getsockname(srv, (struct sockaddr *)&gn, &gl) == 0 &&
                    gl == (socklen_t)alen && gn.sun_path[0] == '\0' &&
                    memcmp(gn.sun_path + 1, aname, strlen(aname)) == 0) {
                    char sb = 'Q', rb = 0;
                    if (send(cli, &sb, 1, 0) == 1 && recv(acc, &rb, 1, 0) == 1 && rb == 'Q') ok_abs = 1;
                }
                if (acc >= 0) close(acc);
            }
        }
        if (srv >= 0) close(srv);
        if (cli >= 0) close(cli);
        int sqv[2] = { -1, -1 }, ok_sq = 0;
        if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sqv) == 0) {
            char b1[4] = "AB", b2[4] = "CD", r1[8] = {0}, r2[8] = {0};
            if (send(sqv[0], b1, 2, 0) == 2 && send(sqv[0], b2, 2, 0) == 2 &&
                recv(sqv[1], r1, sizeof(r1), 0) == 2 && recv(sqv[1], r2, sizeof(r2), 0) == 2 &&
                memcmp(r1, "AB", 2) == 0 && memcmp(r2, "CD", 2) == 0) {
                ok_sq = 1;
            }
            close(sqv[0]); close(sqv[1]);
        }
        CHECK(ok_abs && ok_sq, "AF_UNIX abstract socket + SOCK_SEQPACKET");

        /* 18. fcntl F_OFD_SETLK/F_OFD_GETLK + F_GETPIPE_SZ */
        const char *lpath = "/tmp/glt_ofd.lck";
        int fd1 = open(lpath, O_CREAT | O_RDWR | O_TRUNC, 0644);
        int fd2 = open(lpath, O_RDWR);
        int ok_ofd = 0;
        if (fd1 >= 0 && fd2 >= 0) {
            struct flock64 fl = { .l_type = F_WRLCK, .l_whence = SEEK_SET, .l_start = 0, .l_len = 16, .l_pid = 0 };
            struct flock64 q = { .l_type = F_WRLCK, .l_whence = SEEK_SET, .l_start = 0, .l_len = 16, .l_pid = 0 };
            if (syscall(SYS_fcntl64, fd1, F_OFD_SETLK, &fl) == 0 &&
                syscall(SYS_fcntl64, fd2, F_OFD_GETLK, &q) == 0 &&
                q.l_type == F_WRLCK) {
                ok_ofd = 1;
            }
        }
        if (fd1 >= 0) close(fd1);
        if (fd2 >= 0) close(fd2);
        unlink(lpath);
        int pf[2] = { -1, -1 }, psz = 0;
        if (pipe(pf) == 0) {
            psz = fcntl(pf[0], F_GETPIPE_SZ);
            close(pf[0]); close(pf[1]);
        }
        CHECK(ok_ofd && psz > 0, "fcntl(F_OFD_SETLK/GETLK) + F_GETPIPE_SZ");
    }

    /* ==================== POSIX Audit Regression Suite ==================== */
    {
        /* 19. Real inotify events + poll + FIONREAD + rm_watch IN_IGNORED */
        int ok_in = 0;
        int infd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        if (infd >= 0) {
            errno = 0;
            int badw = inotify_add_watch(infd, "/tmp/no_such_dir_glt_999", IN_CREATE);
            int bad_e = errno;
            int wd = inotify_add_watch(infd, "/tmp",
                IN_CREATE | IN_MODIFY | IN_CLOSE_WRITE | IN_MOVED_FROM | IN_MOVED_TO | IN_DELETE);
            if (badw == -1 && bad_e == ENOENT && wd >= 1) {
                const char *p1 = "/tmp/glt_inotify_a";
                const char *p2 = "/tmp/glt_inotify_b";
                unlink(p1); unlink(p2);
                int f = open(p1, O_CREAT | O_RDWR | O_TRUNC, 0644);
                if (f >= 0) {
                    write(f, "hi", 2);
                    close(f);
                }
                rename(p1, p2);
                unlink(p2);
                int avail = 0;
                ioctl(infd, FIONREAD, &avail);
                struct pollfd pfd = { .fd = infd, .events = POLLIN, .revents = 0 };
                int pr = poll(&pfd, 1, 0);
                uint32_t seen = 0, mv_from_ck = 0, mv_to_ck = 0;
                unsigned char evbuf[2048];
                ssize_t nr = read(infd, evbuf, sizeof(evbuf));
                if (nr > 0) {
                    ssize_t off = 0;
                    while (off + (ssize_t)sizeof(struct inotify_event) <= nr) {
                        const struct inotify_event *ev = (const struct inotify_event *)(evbuf + off);
                        seen |= ev->mask;
                        if (ev->mask & IN_MOVED_FROM) mv_from_ck = ev->cookie;
                        if (ev->mask & IN_MOVED_TO)   mv_to_ck   = ev->cookie;
                        off += (ssize_t)sizeof(struct inotify_event) + (ssize_t)ev->len;
                    }
                }
                int rmrc = inotify_rm_watch(infd, wd);
                uint32_t seen_ign = 0;
                nr = read(infd, evbuf, sizeof(evbuf));
                if (nr > 0) {
                    const struct inotify_event *ev = (const struct inotify_event *)evbuf;
                    seen_ign = ev->mask;
                }
                uint32_t need = IN_CREATE | IN_MODIFY | IN_CLOSE_WRITE | IN_MOVED_FROM | IN_MOVED_TO | IN_DELETE;
                ok_in = (avail > 0 && pr == 1 && (pfd.revents & POLLIN) &&
                         (seen & need) == need &&
                         mv_from_ck != 0 && mv_from_ck == mv_to_ck &&
                         rmrc == 0 && (seen_ign & IN_IGNORED));
            }
            close(infd);
        }
        CHECK(ok_in, "inotify real events + poll + FIONREAD + IN_IGNORED");

        /* 20. POSIX Message Queues (priority ordering, timedreceive ETIMEDOUT, unlink) */
        int ok_mq = 0;
        const char *mqname = "/glt_audit_mq";
        mq_unlink(mqname);
        struct mq_attr attr;
        memset(&attr, 0, sizeof(attr));
        attr.mq_maxmsg = 4;
        attr.mq_msgsize = 64;
        mqd_t mq = mq_open(mqname, O_CREAT | O_EXCL | O_RDWR, 0644, &attr);
        if (mq != (mqd_t)-1) {
            int s1 = mq_send(mq, "low", 4, 1);
            int s2 = mq_send(mq, "high", 5, 10);
            int s3 = mq_send(mq, "mid", 4, 5);
            struct mq_attr ga;
            memset(&ga, 0, sizeof(ga));
            int gr = mq_getattr(mq, &ga);
            struct pollfd mpfd = { .fd = (int)mq, .events = POLLIN, .revents = 0 };
            int mpr = poll(&mpfd, 1, 0);
            char b1[64] = {0}, b2[64] = {0}, b3[64] = {0};
            unsigned int pr1 = 0, pr2 = 0, pr3 = 0;
            ssize_t r1 = mq_receive(mq, b1, sizeof(b1), &pr1);
            ssize_t r2 = mq_receive(mq, b2, sizeof(b2), &pr2);
            ssize_t r3 = mq_receive(mq, b3, sizeof(b3), &pr3);
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += 50000000L;
            if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
            errno = 0;
            ssize_t rt = mq_timedreceive(mq, b1, sizeof(b1), &pr1, &ts);
            int te = errno;
            ok_mq = (s1 == 0 && s2 == 0 && s3 == 0 && gr == 0 && ga.mq_curmsgs == 3 &&
                     mpr == 1 && (mpfd.revents & POLLIN) &&
                     r1 == 5 && pr1 == 10 && strcmp(b1, "high") == 0 &&
                     r2 == 4 && pr2 == 5  && strcmp(b2, "mid") == 0 &&
                     r3 == 4 && pr3 == 1  && strcmp(b3, "low") == 0 &&
                     rt == -1 && te == ETIMEDOUT);
            mq_close(mq);
            mq_unlink(mqname);
        }
        CHECK(ok_mq, "POSIX mqueue priority + poll + timedreceive ETIMEDOUT");

        /* 21. Extended Attributes (set/get/list/fset/fget/remove + XATTR_CREATE/REPLACE) */
        int ok_xa = 0;
        const char *xp = "/tmp/glt_xattr_test";
        int xfd = open(xp, O_CREAT | O_RDWR | O_TRUNC, 0644);
        if (xfd >= 0) {
            int r_c1 = setxattr(xp, "user.alpha", "v1", 2, XATTR_CREATE);
            errno = 0;
            int r_c2 = setxattr(xp, "user.alpha", "v2", 2, XATTR_CREATE);
            int e_c2 = errno;
            int r_rp = setxattr(xp, "user.alpha", "val2", 4, XATTR_REPLACE);
            int r_fs = fsetxattr(xfd, "user.beta", "b9", 2, 0);
            char gv[32] = {0};
            ssize_t gl0 = getxattr(xp, "user.alpha", NULL, 0);
            ssize_t gl1 = getxattr(xp, "user.alpha", gv, sizeof(gv));
            char fv[32] = {0};
            ssize_t fl1 = fgetxattr(xfd, "user.beta", fv, sizeof(fv));
            char lb[128] = {0};
            ssize_t ll = listxattr(xp, lb, sizeof(lb));
            int rm1 = removexattr(xp, "user.alpha");
            errno = 0;
            ssize_t gl2 = getxattr(xp, "user.alpha", gv, sizeof(gv));
            int e_rm = errno;
            ok_xa = (r_c1 == 0 && r_c2 == -1 && e_c2 == EEXIST &&
                     r_rp == 0 && r_fs == 0 && gl0 == 4 && gl1 == 4 &&
                     memcmp(gv, "val2", 4) == 0 && fl1 == 2 && memcmp(fv, "b9", 2) == 0 &&
                     ll >= 20 && rm1 == 0 && gl2 == -1 && e_rm == ENODATA);
            close(xfd);
            unlink(xp);
        }
        CHECK(ok_xa, "xattr set/get/list/fset/fget/remove + CREATE/REPLACE");

        /* 22. flock(2) OFD semantics + fcntl(F_SETOWN/F_GETOWN) + memfd seals */
        int ok_fls = 0;
        const char *fp = "/tmp/glt_flock_ofd";
        int f1 = open(fp, O_CREAT | O_RDWR | O_TRUNC, 0644);
        int f2 = open(fp, O_RDWR);
        if (f1 >= 0 && f2 >= 0) {
            int l1 = flock(f1, LOCK_EX | LOCK_NB);
            errno = 0;
            int l2 = flock(f2, LOCK_EX | LOCK_NB);
            int le = errno;
            int u1 = flock(f1, LOCK_UN);
            int l3 = flock(f2, LOCK_EX | LOCK_NB);
            int stw = fcntl(f1, F_SETOWN, getpid());
            int gtw = fcntl(f1, F_GETOWN);
            ok_fls = (l1 == 0 && l2 == -1 && (le == EWOULDBLOCK || le == EAGAIN) &&
                      u1 == 0 && l3 == 0 && stw == 0 && gtw == getpid());
        }
        if (f1 >= 0) close(f1);
        if (f2 >= 0) close(f2);
        unlink(fp);

        int ok_seal = 0;
        int mfd = (int)syscall(SYS_memfd_create, "glt_seal", 2U /* MFD_ALLOW_SEALING */);
        if (mfd >= 0) {
            ssize_t w1 = write(mfd, "abcd", 4);
            int s_add = fcntl(mfd, 1033 /* F_ADD_SEALS */, 0x000CU /* GROW | WRITE */);
            int s_get = fcntl(mfd, 1034 /* F_GET_SEALS */);
            errno = 0;
            ssize_t w2 = write(mfd, "efgh", 4);
            int we = errno;
            errno = 0;
            int tr = ftruncate(mfd, 64);
            int te = errno;
            ok_seal = (w1 == 4 && s_add == 0 && (s_get & 0x000C) == 0x000C &&
                       w2 == -1 && we == EPERM && tr == -1 && te == EPERM);
            close(mfd);
        }
        CHECK(ok_fls && ok_seal, "flock OFD + F_SETOWN/GETOWN + memfd seals");

        /* 23. prctl state + PR_SET_PDEATHSIG + sched/priority/domainname/clock/rusage/chroot */
        int ok_pr = 0;
        int pd = 0, sr = 0;
        if (prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) == 0 && prctl(PR_GET_DUMPABLE, 0, 0, 0, 0) == 0 &&
            prctl(PR_SET_DUMPABLE, 1, 0, 0, 0) == 0 &&
            prctl(PR_SET_TIMERSLACK, 12345UL, 0, 0, 0) == 0 &&
            prctl(PR_GET_TIMERSLACK, 0, 0, 0, 0) == 12345 &&
            prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) == 0 &&
            prctl(PR_GET_CHILD_SUBREAPER, &sr, 0, 0, 0) == 0 && sr == 1 &&
            prctl(PR_SET_CHILD_SUBREAPER, 0, 0, 0, 0) == 0 &&
            prctl(PR_SET_PDEATHSIG, SIGUSR1, 0, 0, 0) == 0 &&
            prctl(PR_GET_PDEATHSIG, &pd, 0, 0, 0) == 0 && pd == SIGUSR1 &&
            prctl(PR_SET_PDEATHSIG, 0, 0, 0, 0) == 0 &&
            prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0 &&
            prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == 1) {
            ok_pr = 1;
        }
        CHECK(ok_pr, "prctl dumpable/timerslack/subreaper/pdeathsig/no_new_privs");

        int ok_sc = 0;
        struct sched_param sp = { .sched_priority = 12 }, gsp = { .sched_priority = 0 };
        cpu_set_t cs;
        CPU_ZERO(&cs); CPU_SET(0, &cs);
        if (sched_setscheduler(0, SCHED_FIFO, &sp) == 0 &&
            sched_getscheduler(0) == SCHED_FIFO &&
            sched_getparam(0, &gsp) == 0 && gsp.sched_priority == 12) {
            sp.sched_priority = 0;
            sched_setscheduler(0, SCHED_OTHER, &sp);
            if (sched_setaffinity(0, sizeof(cs), &cs) == 0 &&
                sched_getaffinity(0, sizeof(cs), &cs) == 0 && CPU_ISSET(0, &cs)) {
                errno = 0;
                int sp_ok = (setpriority(PRIO_PROCESS, 0, 5) == 0 && getpriority(PRIO_PROCESS, 0) == 5);
                setpriority(PRIO_PROCESS, 0, 0);
                ok_sc = sp_ok;
            }
        }
        struct utsname un;
        int ok_dn = 0;
        if (setdomainname("aix.local", 9) == 0 && uname(&un) == 0 && strcmp(un.domainname, "aix.local") == 0) {
            setdomainname("(none)", 6);
            ok_dn = 1;
        }
        struct timespec rt0, rt1, rt2;
        int ok_clk = 0;
        if (clock_gettime(CLOCK_REALTIME, &rt0) == 0) {
            rt1 = rt0; rt1.tv_sec += 100;
            if (clock_settime(CLOCK_REALTIME, &rt1) == 0 &&
                clock_gettime(CLOCK_REALTIME, &rt2) == 0 &&
                rt2.tv_sec >= rt0.tv_sec + 99) {
                clock_settime(CLOCK_REALTIME, &rt0);
                ok_clk = 1;
            }
        }
        errno = 0;
        int ch_bad = chroot("/tmp/no_such_chroot_glt_999");
        int ch_e = errno;
        struct rusage ruc;
        int rurc = getrusage(RUSAGE_CHILDREN, &ruc);
        CHECK(ok_sc && ok_dn && ok_clk && ch_bad == -1 && ch_e == ENOENT && rurc == 0,
              "sched/priority/domainname/clock_settime/chroot/getrusage");

        /* 24. Futex PI (LOCK_PI / EDEADLK / UNLOCK_PI) */
        uint32_t pi_word = 0;
        long p1 = syscall(SYS_futex, &pi_word, FUTEX_LOCK_PI | FUTEX_PRIVATE_FLAG, 0, NULL, NULL, 0);
        errno = 0;
        long p2 = syscall(SYS_futex, &pi_word, FUTEX_LOCK_PI | FUTEX_PRIVATE_FLAG, 0, NULL, NULL, 0);
        int pe = errno;
        long p3 = syscall(SYS_futex, &pi_word, FUTEX_UNLOCK_PI | FUTEX_PRIVATE_FLAG, 0, NULL, NULL, 0);
        CHECK(p1 == 0 && p2 == -1 && pe == EDEADLK && p3 == 0 && pi_word == 0,
              "futex PI (LOCK_PI / EDEADLK / UNLOCK_PI)");

        /* 25. openat2(RESOLVE_BENEATH) */
        struct { uint64_t flags, mode, resolve; } how = { O_RDONLY, 0, 0x08ULL /* RESOLVE_BENEATH */ };
        int dfd = open("/tmp", O_RDONLY | O_DIRECTORY);
        int ok_oa2 = 0;
        if (dfd >= 0) {
            errno = 0;
            int esc = (int)syscall(437 /* SYS_openat2 */, dfd, "../etc/hostname", &how, sizeof(how));
            int ee = errno;
            const char *leaf = "/tmp/glt_oa2_ok";
            int cf = open(leaf, O_CREAT | O_RDWR | O_TRUNC, 0644);
            if (cf >= 0) close(cf);
            int sub = (int)syscall(437 /* SYS_openat2 */, dfd, "glt_oa2_ok", &how, sizeof(how));
            ok_oa2 = (esc == -1 && ee == EXDEV && sub >= 0);
            if (sub >= 0) close(sub);
            unlink(leaf);
            close(dfd);
        }
        CHECK(ok_oa2, "openat2(RESOLVE_BENEATH)");

        /* 26. pidfd_open + pidfd_send_signal + poll + waitid(P_PIDFD) + pidfd_getfd */
        int ok_pidfd = 0;
        int self_pfd = (int)syscall(434 /* SYS_pidfd_open */, getpid(), 0);
        int dup_stdout = (self_pfd >= 0) ? (int)syscall(438 /* SYS_pidfd_getfd */, self_pfd, 1, 0) : -1;
        if (self_pfd >= 0) close(self_pfd);
        pid_t cp = fork();
        if (cp == 0) { sleep(10); _exit(0); }
        if (cp > 0) {
            int pfd = (int)syscall(434 /* SYS_pidfd_open */, cp, 0);
            int ss = (pfd >= 0) ? (int)syscall(424 /* SYS_pidfd_send_signal */, pfd, SIGTERM, NULL, 0) : -1;
            struct pollfd pp = { .fd = pfd, .events = POLLIN, .revents = 0 };
            int pr = (pfd >= 0) ? poll(&pp, 1, 2000) : -1;
            siginfo_t si;
            memset(&si, 0, sizeof(si));
            int wi = (pfd >= 0) ? waitid((idtype_t)3 /* P_PIDFD */, (id_t)pfd, &si, WEXITED) : -1;
            if (pfd >= 0) close(pfd);
            ok_pidfd = (dup_stdout >= 0 && pfd >= 0 && ss == 0 && pr == 1 && (pp.revents & POLLIN) && wi == 0 && si.si_pid == cp);
        }
        if (dup_stdout >= 0) close(dup_stdout);
        CHECK(ok_pidfd, "pidfd_open + send_signal + poll + waitid(P_PIDFD) + getfd");

        /* 27. process_vm_readv/writev + vmsplice + clone3 + personality + capget */
        char src_b[16] = "HelloVM12345678", dst_b[16] = {0}, wr_b[16] = "PATCHED!";
        struct iovec lv = { dst_b, 15 }, rv = { src_b, 15 };
        ssize_t pvr = syscall(345 /* SYS_process_vm_readv */, getpid(), &lv, 1, &rv, 1, 0);
        struct iovec lv2 = { wr_b, 8 }, rv2 = { dst_b, 8 };
        ssize_t pvw = syscall(346 /* SYS_process_vm_writev */, getpid(), &lv2, 1, &rv2, 1, 0);
        int vpf[2] = { -1, -1 };
        ssize_t vsz = -1, vrd = -1;
        char vbuf[16] = {0};
        if (pipe(vpf) == 0) {
            struct iovec vi = { "VMSPLICE!", 9 };
            vsz = syscall(309 /* SYS_vmsplice */, vpf[1], &vi, 1, 0);
            vrd = read(vpf[0], vbuf, sizeof(vbuf));
            close(vpf[0]); close(vpf[1]);
        }
        struct { uint64_t flags, pidfd, child_tid, parent_tid, exit_signal, stack, stack_size, tls, set_tid, set_tid_size, cgroup; } c3a;
        memset(&c3a, 0, sizeof(c3a));
        c3a.exit_signal = SIGCHLD;
        long c3pid = syscall(435 /* SYS_clone3 */, &c3a, sizeof(c3a));
        int ok_c3 = 0;
        if (c3pid == 0) { _exit(77); }
        else if (c3pid > 0) {
            int cst = 0;
            if (waitpid((pid_t)c3pid, &cst, 0) == (pid_t)c3pid && WIFEXITED(cst) && WEXITSTATUS(cst) == 77) ok_c3 = 1;
        }
        int pers_old = personality(0xFFFFFFFFUL);
        struct __user_cap_header_struct chdr = { _LINUX_CAPABILITY_VERSION_3, 0 };
        struct __user_cap_data_struct cdat[2];
        memset(cdat, 0, sizeof(cdat));
        int cap_rc = (int)syscall(SYS_capget, &chdr, cdat);
        CHECK(pvr == 15 && pvw == 8 && memcmp(dst_b, "PATCHED!", 8) == 0 &&
              vsz == 9 && vrd == 9 && memcmp(vbuf, "VMSPLICE!", 9) == 0 &&
              ok_c3 && pers_old >= 0 && cap_rc == 0 && cdat[0].effective != 0,
              "process_vm_readv/writev + vmsplice + clone3 + personality + capget");
    }

    /* ==================== glibc 2.39 Deep Compliance Suite ==================== */
    {
        /* 28. pthread_setname_np/getname_np + pthread_getattr_np (via /proc/self/task + maps) */
        int ok_ptn = 0;
        char tnm[32] = {0}, wnm[32] = {0};
        if (pthread_setname_np(pthread_self(), "mainthr") == 0 &&
            pthread_getname_np(pthread_self(), tnm, sizeof(tnm)) == 0 &&
            strcmp(tnm, "mainthr") == 0) {
            int p_rdy[2], p_go[2];
            if (pipe(p_rdy) == 0 && pipe(p_go) == 0) {
                g_tn_ready_fd = p_rdy[1];
                g_tn_go_fd = p_go[0];
                pthread_t wt;
                if (pthread_create(&wt, NULL, thr_name_fn, NULL) == 0) {
                    char hb = 0;
                    int r_ok = (read(p_rdy[0], &hb, 1) == 1);
                    char wself[32] = {0};
                    int g0 = pthread_getname_np(wt, wself, sizeof(wself));
                    int s1 = pthread_setname_np(wt, "bossname");
                    int g1 = pthread_getname_np(wt, wnm, sizeof(wnm));
                    hb = 'G';
                    (void)write(p_go[1], &hb, 1);
                    pthread_join(wt, NULL);
                    pthread_attr_t pa;
                    void *sa = NULL; size_t ss = 0;
                    int ok_ga = (pthread_getattr_np(pthread_self(), &pa) == 0 &&
                                 pthread_attr_getstack(&pa, &sa, &ss) == 0 && ss > 0);
                    if (ok_ga) pthread_attr_destroy(&pa);
                    ok_ptn = (r_ok && g0 == 0 && strcmp(wself, "selfwrk") == 0 &&
                              s1 == 0 && g1 == 0 && strcmp(wnm, "bossname") == 0 && ok_ga);
                }
                close(p_rdy[0]); close(p_rdy[1]);
                close(p_go[0]); close(p_go[1]);
                g_tn_ready_fd = g_tn_go_fd = -1;
            }
        }
        CHECK(ok_ptn, "pthread_setname_np/getname_np + pthread_getattr_np");

        /* 29. pidfd_getpid() (/proc/self/fdinfo/N) + getlogin_r() (/proc/self/loginuid) */
        int ok_pfg = 0;
        int spfd = (int)syscall(434 /* SYS_pidfd_open */, getpid(), 0);
        pid_t gpid = (spfd >= 0) ? pidfd_getpid(spfd) : -1;
        if (spfd >= 0) close(spfd);
        char lgn[64] = {0};
        int lrc = getlogin_r(lgn, sizeof(lgn));
        ok_pfg = (gpid == getpid() && lrc == 0 && strcmp(lgn, "root") == 0);
        CHECK(ok_pfg, "pidfd_getpid() + getlogin_r()");

        /* 30. getloadavg() + get_nprocs() + get_nprocs_conf() + sysconf(_SC_NGROUPS_MAX) + /proc/loadavg */
        double ld[3] = {0, 0, 0};
        int nld = getloadavg(ld, 3);
        int np = get_nprocs();
        int npc = get_nprocs_conf();
        long ngm = sysconf(_SC_NGROUPS_MAX);
        char la_buf[64] = {0};
        int lfd = open("/proc/loadavg", O_RDONLY);
        ssize_t lrd = (lfd >= 0) ? read(lfd, la_buf, sizeof(la_buf) - 1) : -1;
        if (lfd >= 0) close(lfd);
        CHECK(nld == 3 && ld[0] > 0.0 && np == 1 && npc == 1 && ngm == 16 && lrd > 5,
              "getloadavg() + get_nprocs() + sysconf(NGROUPS_MAX) + /proc/loadavg");

        /* 31. IANA Timezones (tzset / localtime_r) on 2024-01-01 00:00:00 UTC */
        time_t fixed = (time_t)1704067200;
        struct tm t_utc, t_ny, t_tyo, t_lon;
        setenv("TZ", "UTC", 1); tzset(); localtime_r(&fixed, &t_utc);
        setenv("TZ", "America/New_York", 1); tzset(); localtime_r(&fixed, &t_ny);
        setenv("TZ", "Asia/Tokyo", 1); tzset(); localtime_r(&fixed, &t_tyo);
        setenv("TZ", "Europe/London", 1); tzset(); localtime_r(&fixed, &t_lon);
        setenv("TZ", "UTC", 1); tzset();
        CHECK(t_utc.tm_hour == 0 && t_ny.tm_hour == 19 && t_tyo.tm_hour == 9 && t_lon.tm_hour == 0,
              "IANA tzset/localtime_r (UTC, New_York, Tokyo, London)");

        /* 32. Locales (en_US.UTF-8, en_GB.UTF-8, newlocale/strcoll_l) + expanded gconv iconv */
        const char *l_us = setlocale(LC_ALL, "en_US.UTF-8");
        const char *l_gb = setlocale(LC_ALL, "en_GB.UTF-8");
        setlocale(LC_ALL, "C");
        locale_t nl = newlocale(LC_COLLATE_MASK, "en_US.UTF-8", (locale_t)0);
        int sc_ok = 0;
        if (nl != (locale_t)0) {
            locale_t ol = uselocale(nl);
            sc_ok = (strcoll_l("apple", "banana", nl) < 0);
            uselocale(ol);
            freelocale(nl);
        }
        const char *gconv_sets[] = { "ISO-8859-2", "CP1251", "IBM437", "UNICODE", "UTF-7", "CP1252", NULL };
        int gc_ok = 1;
        for (int i = 0; gconv_sets[i]; i++) {
            iconv_t cd = iconv_open(gconv_sets[i], "UTF-8");
            if (cd == (iconv_t)-1) { gc_ok = 0; break; }
            char inb[] = "Hello", outb[32] = {0};
            char *ip = inb, *op = outb;
            size_t il = 5, ol = sizeof(outb);
            size_t ir = iconv(cd, &ip, &il, &op, &ol);
            iconv_close(cd);
            if (ir == (size_t)-1 || ol == sizeof(outb)) { gc_ok = 0; break; }
        }
        CHECK(l_us != NULL && l_gb != NULL && sc_ok && gc_ok,
              "locales (en_US/en_GB.UTF-8, strcoll_l) + iconv gconv suite");

        /* 33. /etc & /var glibc database APIs */
        struct passwd *pw = getpwuid(0);
        struct group *gr = getgrgid(0);
        struct spwd *spw = getspnam("root");
        int shell_ok = 0;
        setusershell();
        char *sh;
        while ((sh = getusershell()) != NULL) {
            if (strcmp(sh, "/bin/bash") == 0) shell_ok = 1;
        }
        endusershell();
        struct netent *ne = getnetbyname("loopback");
        int mnt_ok = 0;
        FILE *mf = setmntent(_PATH_MOUNTED, "r");
        if (mf) {
            struct mntent *me;
            while ((me = getmntent(mf)) != NULL) {
                if (strcmp(me->mnt_dir, "/") == 0) mnt_ok = 1;
            }
            endmntent(mf);
        }
        struct utmpx ux;
        memset(&ux, 0, sizeof(ux));
        ux.ut_type = USER_PROCESS;
        ux.ut_pid = getpid();
        strcpy(ux.ut_line, "tty0");
        strcpy(ux.ut_id, "t0");
        strcpy(ux.ut_user, "root");
        setutxent();
        struct utmpx *up = pututxline(&ux);
        setutxent();
        struct utmpx *ug = getutxent();
        endutxent();
        struct servent *sv = getservbyname("https", "tcp");
        struct protoent *pe_v6 = getprotobyname("icmpv6");
        CHECK(pw && strcmp(pw->pw_name, "root") == 0 &&
              gr && strcmp(gr->gr_name, "root") == 0 &&
              spw && strcmp(spw->sp_namp, "root") == 0 &&
              shell_ok && ne != NULL && mnt_ok &&
              up != NULL && ug != NULL &&
              sv && ntohs(sv->s_port) == 443 &&
              pe_v6 && pe_v6->p_proto == 58,
              "/etc & /var DBs (passwd/group/shadow/shells/networks/mtab/utmpx/services)");

        /* 34. openpty/grantpt/unlockpt/ptsname_r + statvfs + named sem_open */
        int pm = -1, ps = -1, ok_pty = 0;
        char pnm[64] = {0};
        if (openpty(&pm, &ps, pnm, NULL, NULL) == 0 && pm >= 0 && ps >= 0) {
            char prn[64] = {0};
            if (ptsname_r(pm, prn, sizeof(prn)) == 0 && strncmp(prn, "/dev/pts/", 9) == 0) {
                char sb = 'Z', rb = 0;
                if (write(pm, &sb, 1) == 1 && read(ps, &rb, 1) == 1 && rb == 'Z') ok_pty = 1;
            }
            close(ps); close(pm);
        }
        struct statvfs svfs;
        int ok_svfs = (statvfs("/", &svfs) == 0 && svfs.f_bsize > 0 && svfs.f_blocks > 0);
        sem_unlink("/glt_sem_test");
        sem_t *sem = sem_open("/glt_sem_test", O_CREAT | O_EXCL, 0644, 1);
        int ok_sem = 0;
        if (sem != SEM_FAILED) {
            if (sem_wait(sem) == 0 && sem_post(sem) == 0) ok_sem = 1;
            sem_close(sem);
            sem_unlink("/glt_sem_test");
        }
        CHECK(ok_pty && ok_svfs && ok_sem, "openpty/ptsname_r + statvfs + POSIX sem_open");

        /* 35. <fenv.h> rounding modes + <ucontext.h> makecontext/swapcontext */
        int r_old = fegetround();
        int ok_fe = (fesetround(FE_TOWARDZERO) == 0 && fegetround() == FE_TOWARDZERO &&
                     fesetround(FE_TONEAREST) == 0 && fegetround() == FE_TONEAREST);
        fesetround(r_old);
        char cstk[16384];
        int ok_uc = 0;
        g_coro_val = 0;
        if (getcontext(&g_uctx_coro) == 0) {
            g_uctx_coro.uc_stack.ss_sp = cstk;
            g_uctx_coro.uc_stack.ss_size = sizeof(cstk);
            g_uctx_coro.uc_link = &g_uctx_main;
            makecontext(&g_uctx_coro, coro_fn, 0);
            if (swapcontext(&g_uctx_main, &g_uctx_coro) == 0 && g_coro_val == 1234) ok_uc = 1;
        }
        CHECK(ok_fe && ok_uc, "fenv rounding modes + makecontext/swapcontext");

        /* 36. fmemopen + open_memstream + glob/fnmatch/nftw/scandir/realpath/wordexp + introspection + aio */
        char mbuf[32] = "hello";
        FILE *fm = fmemopen(mbuf, sizeof(mbuf), "r");
        char mrb[16] = {0};
        size_t fmr = fm ? fread(mrb, 1, 5, fm) : 0;
        if (fm) fclose(fm);
        char *ms_ptr = NULL; size_t ms_sz = 0;
        FILE *oms = open_memstream(&ms_ptr, &ms_sz);
        if (oms) { fprintf(oms, "A=%d", 42); fclose(oms); }
        int ok_ms = (fmr == 5 && strcmp(mrb, "hello") == 0 && ms_ptr && strcmp(ms_ptr, "A=42") == 0);
        free(ms_ptr);

        glob_t gl;
        int ok_gl = (glob("/etc/host*", 0, NULL, &gl) == 0 && gl.gl_pathc >= 1);
        globfree(&gl);
        int ok_fn = (fnmatch("*.conf", "nsswitch.conf", 0) == 0);
        g_nftw_cnt = 0;
        int ok_tw = (nftw("/etc/ssl", nftw_cb, 8, 0) == 0 || nftw("/tmp", nftw_cb, 8, 0) == 0) && g_nftw_cnt > 0;
        struct dirent **nl_sc = NULL;
        int nsc = scandir("/etc", &nl_sc, NULL, alphasort);
        if (nsc > 0) { for (int i = 0; i < nsc; i++) free(nl_sc[i]); free(nl_sc); }
        char rpb[PATH_MAX] = {0};
        int ok_rp = (realpath("/etc/../etc/hosts", rpb) != NULL && strcmp(rpb, "/etc/hosts") == 0);
        wordexp_t we;
        int ok_we = (wordexp("one two three", &we, 0) == 0 && we.we_wordc == 3);
        if (ok_we) wordfree(&we);
        uint32_t ar = arc4random();
        uint8_t ent[8] = {0};
        int ok_ent = (getentropy(ent, sizeof(ent)) == 0 && (ar != 0 || ent[0] != ent[1]));
        struct mallinfo2 mi2 = mallinfo2();
        unsigned long pg_ax = getauxval(AT_PAGESZ);
        int phdr_n = 0;
        dl_iterate_phdr(phdr_cb, &phdr_n);
        int ok_dla = 1;
#ifndef STATIC_BUILD
        Dl_info dli;
        ok_dla = (dladdr((void *)printf, &dli) != 0 && dli.dli_fname != NULL);
#endif
        const char *afp = "/tmp/glt_aio";
        int afd = open(afp, O_CREAT | O_RDWR | O_TRUNC, 0644);
        int ok_aio = 0;
        if (afd >= 0) {
            char aw[] = "AIO_DATA", ar_b[16] = {0};
            struct aiocb cb;
            memset(&cb, 0, sizeof(cb));
            cb.aio_fildes = afd; cb.aio_buf = aw; cb.aio_nbytes = 8;
            if (aio_write(&cb) == 0) {
                while (aio_error(&cb) == EINPROGRESS) usleep(1000);
                if (aio_return(&cb) == 8) {
                    memset(&cb, 0, sizeof(cb));
                    cb.aio_fildes = afd; cb.aio_buf = ar_b; cb.aio_nbytes = 8;
                    if (aio_read(&cb) == 0) {
                        while (aio_error(&cb) == EINPROGRESS) usleep(1000);
                        if (aio_return(&cb) == 8 && memcmp(ar_b, "AIO_DATA", 8) == 0) ok_aio = 1;
                    }
                }
            }
            close(afd);
            unlink(afp);
        }
        CHECK(ok_ms && ok_gl && ok_fn && ok_tw && nsc > 0 && ok_rp && ok_we &&
              ok_ent && mi2.arena > 0 && pg_ax == 4096UL && phdr_n > 0 && ok_dla && ok_aio,
              "fmemopen/open_memstream/glob/nftw/scandir/realpath/wordexp/auxv/dladdr/aio");

        /* 37. clock_adjtime + pkey_alloc/pkey_mprotect/pkey_free + SYS_rseq */
        struct timex tx;
        memset(&tx, 0, sizeof(tx));
        int ca_rc = clock_adjtime(CLOCK_REALTIME, &tx);
        int pk = (int)syscall(382 /* SYS_pkey_alloc */, 0, 0);
        void *pmem = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        int pkm = (pk > 0 && pmem != MAP_FAILED) ? (int)syscall(381 /* SYS_pkey_mprotect */, pmem, 4096, PROT_READ, pk) : -1;
        int pkf = (pk > 0) ? (int)syscall(383 /* SYS_pkey_free */, pk) : -1;
        if (pmem != MAP_FAILED) munmap(pmem, 4096);
        struct { uint32_t cpu_id_start, cpu_id; uint64_t rseq_cs; uint32_t flags, pad[3]; } __attribute__((aligned(32))) rsq;
        memset(&rsq, 0, sizeof(rsq));
        long rq_reg = syscall(384 /* SYS_rseq */, &rsq, 32, 0, 0x53053053U);
        long rq_unr = (rq_reg == 0) ? syscall(384 /* SYS_rseq */, &rsq, 32, 1, 0x53053053U) : -1;
        /* If glibc already registered rseq for this thread, -EBUSY is also valid! */
        int ok_rseq = ((rq_reg == 0 && rq_unr == 0) || (rq_reg == -1 && errno == EBUSY));
        CHECK(ca_rc == 0 && pk > 0 && pkm == 0 && pkf == 0 && ok_rseq,
              "clock_adjtime + pkey_alloc/mprotect/free + rseq");

        /* 38. Phase 3 complete syscall coverage smoke tests */
        uint8_t okstat[32]; memset(okstat, 0, sizeof(okstat));
        long rc_ostat = syscall(18 /* oldstat */, "/", okstat);
        long rc_sysfs = syscall(135 /* sysfs */, 3, 0, 0);
        long rc_klog  = syscall(103 /* syslog */, 10, 0, 0);
        long rc_adj   = syscall(124 /* adjtimex */, &tx);
        long rc_ios   = syscall(282 /* ioprio_set */, 1, 0, (2 << 13) | 5);
        long rc_iog   = syscall(283 /* ioprio_get */, 1, 0);
        long rc_kcmp  = syscall(347 /* kcmp */, getpid(), getpid(), 1 /* KCMP_VM */, 0, 0);
        long kid      = syscall(279 /* add_key */, "user", "tkey", "hello", 5, 0);
        char kbuf[16]; memset(kbuf, 0, sizeof(kbuf));
        long rc_krd   = (kid > 0) ? syscall(281 /* keyctl */, 11 /* READ */, kid, kbuf, 16, 0) : -1;
        long rc_krv   = (kid > 0) ? syscall(281 /* keyctl */, 3 /* REVOKE */, kid, 0, 0, 0) : -1;
        uint32_t aio_ctx = 0;
        long rc_aioc  = syscall(241 /* io_setup */, 4, &aio_ctx);
        long rc_aiod  = (rc_aioc == 0) ? syscall(242 /* io_destroy */, aio_ctx) : -1;
        uint64_t mid = 0;
        long rc_lmnt  = syscall(458 /* listmount */, NULL, &mid, 1, 0);
        uint8_t smbuf[160]; memset(smbuf, 0, sizeof(smbuf));
        long rc_smnt  = syscall(457 /* statmount */, NULL, smbuf, sizeof(smbuf), 0);
        long rc_fwk   = syscall(454 /* futex_wake */, &aio_ctx, 0xFFFFFFFFU, 1, 0);
        long rc_llv   = syscall(444 /* landlock_create_ruleset */, 0, 0, 1 /* VERSION */);
        int ur_fd     = (int)syscall(425 /* io_uring_setup */, 8, smbuf);
        if (ur_fd >= 0) close(ur_fd);
        CHECK(rc_ostat == 0 && rc_sysfs == 6 && rc_klog >= 512 && rc_adj == 0 &&
              rc_ios == 0 && rc_iog == ((2 << 13) | 5) && rc_kcmp == 0 &&
              kid > 0 && rc_krd == 5 && memcmp(kbuf, "hello", 5) == 0 && rc_krv == 0 &&
              rc_aioc == 0 && rc_aiod == 0 && rc_lmnt == 1 && mid == 1ULL &&
              rc_smnt == 0 && rc_fwk == 0 && rc_llv == 4 && ur_fd >= 0,
              "Phase3 syscalls (oldstat/sysfs/syslog/adjtimex/ioprio/kcmp/keyctl/aio/mount/futex/landlock/io_uring)");
    }

    printf("[GLIBC-TEST] SUMMARY: %d passed, %d failed\n", g_pass, g_fail);
    fflush(stdout);
    return g_fail ? 1 : 0;
}
