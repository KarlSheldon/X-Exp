#include <stdint.h>

/* Standalone m68k POSIX ELF32 test binary executed on our clean-room MC68060 OS
 * directly from AmigaDOS 3.1 shell (via TRAP #0 Linux/m68k POSIX syscall ABI!). */

static inline uint32_t sc0(uint32_t nr) {
    register uint32_t d0 __asm__("d0") = nr;
    __asm__ volatile("trap #0" : "+r"(d0) : : "memory");
    return d0;
}
static inline uint32_t sc1(uint32_t nr, uint32_t a1) {
    register uint32_t d0 __asm__("d0") = nr;
    register uint32_t d1 __asm__("d1") = a1;
    __asm__ volatile("trap #0" : "+r"(d0) : "r"(d1) : "memory");
    return d0;
}
static inline uint32_t sc2(uint32_t nr, uint32_t a1, uint32_t a2) {
    register uint32_t d0 __asm__("d0") = nr;
    register uint32_t d1 __asm__("d1") = a1;
    register uint32_t d2 __asm__("d2") = a2;
    __asm__ volatile("trap #0" : "+r"(d0) : "r"(d1), "r"(d2) : "memory");
    return d0;
}
static inline uint32_t sc3(uint32_t nr, uint32_t a1, uint32_t a2, uint32_t a3) {
    register uint32_t d0 __asm__("d0") = nr;
    register uint32_t d1 __asm__("d1") = a1;
    register uint32_t d2 __asm__("d2") = a2;
    register uint32_t d3 __asm__("d3") = a3;
    __asm__ volatile("trap #0" : "+r"(d0) : "r"(d1), "r"(d2), "r"(d3) : "memory");
    return d0;
}

static uint32_t slen(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }
static void pstr(const char *s) { sc3(4 /* write */, 1, (uint32_t)s, slen(s)); }

__attribute__((section(".text.start")))
void _start(void) {
    pstr("[POSIX-ELF] Executing genuine m68k ELF32 via TRAP #0...\n");

    uint32_t pid = sc0(20 /* getpid */);
    uint32_t ppid = sc0(64 /* getppid */);
    char uts[390];
    sc1(122 /* uname */, (uint32_t)uts);
    pstr("[POSIX-ELF] uname: "); pstr(uts); pstr(" "); pstr(uts + 260); pstr("\n");

    /* mmap2 allocate 4 KiB page, write, verify */
    uint32_t mem = sc3(192 /* mmap2 */, 0, 4096, 3);
    int mmap_ok = 0;
    if (mem >= 0x01000000U && mem < 0xC0000000U) {
        *(volatile uint32_t *)mem = 0xCAFE6806U;
        mmap_ok = (*(volatile uint32_t *)mem == 0xCAFE6806U);
        sc2(91 /* munmap */, mem, 4096);
    }

    /* pipe write + read round-trip */
    int pfd[2] = {0, 0};
    sc1(42 /* pipe */, (uint32_t)pfd);
    sc3(4, (uint32_t)pfd[1], (uint32_t)"PIPE_OK", 7);
    char pb[16] = {0};
    uint32_t got = sc3(3, (uint32_t)pfd[0], (uint32_t)pb, 7);
    int pipe_ok = (got == 7 && pb[0] == 'P' && pb[6] == 'K');
    sc1(6, (uint32_t)pfd[0]); sc1(6, (uint32_t)pfd[1]);

    /* VFS write/read via POSIX open/write/read on /tmp */
    int fd = (int)sc3(5 /* open */, (uint32_t)"/tmp/posix_vfs.txt", 0x242 /* O_CREAT|O_TRUNC|O_RDWR */, 0644);
    sc3(4, (uint32_t)fd, (uint32_t)"VFS_POSIX_OK", 12);
    sc1(6, (uint32_t)fd);
    fd = (int)sc3(5, (uint32_t)"/tmp/posix_vfs.txt", 0, 0);
    char vb[20] = {0};
    uint32_t vg = sc3(3, (uint32_t)fd, (uint32_t)vb, 12);
    sc1(6, (uint32_t)fd);
    int vfs_ok = (vg == 12 && vb[0] == 'V' && vb[11] == 'K');

    /* Real COW fork() + waitpid() verification */
    static volatile uint32_t shared_var = 0x11223344U;
    uint32_t cpid = sc0(2 /* fork */);
    if (cpid == 0) {
        shared_var = 0x55667788U;
        sc1(247 /* exit_group */, (shared_var == 0x55667788U) ? 42 : 1);
    }
    int status = 0;
    uint32_t wp = sc3(7 /* waitpid */, cpid, (uint32_t)&status, 0);
    int cow_ok = (wp == cpid && ((status >> 8) & 0xFF) == 42 && shared_var == 0x11223344U);

    if (pid > 0 && ppid > 0 && mmap_ok && pipe_ok && vfs_ok && cpid > pid && cow_ok) {
        pstr("[POSIX-ELF] PASS: getpid/uname/mmap2/pipe/VFS/COW-fork/waitpid all verified!\n");
        sc1(247 /* exit_group */, 0);
    } else {
        pstr("[POSIX-ELF] FAIL!\n");
        sc1(247, 1);
    }
}
