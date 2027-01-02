/* Clean-room ixemul.library v48.0 (on-disk Amiga Hunk POSIX bridge library).
 * Forwards core Geek Gadgets POSIX calls to dos.library & exec.library.
 * LVOs: -30..-174 (25 functions).
 */
#include "aminet_lib_common.h"

#define O_WRONLY 1
#define O_RDWR   2
#define O_CREAT  0x40
#define O_TRUNC  0x200
#define MAX_IX_FDS 32

typedef struct {
    ULONG alloc_sz;
} ix_hdr_t;

static struct Library *g_dos = NULL;
static BPTR g_fds[MAX_IX_FDS];
static LONG g_errno = 0;

struct Library *ix_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    g_dos = am_OpenLibrary("dos.library", 36);
    memset(g_fds, 0, sizeof(g_fds));
    return lib;
}

LONG c_ix_open(CONST_STRPTR path, LONG flags, LONG mode) {
    (void)mode;
    if (!g_dos || !path) { g_errno = 22; return -1; }
    int slot = -1;
    for (int i = 3; i < MAX_IX_FDS; i++) if (!g_fds[i]) { slot = i; break; }
    if (slot < 0) { g_errno = 24; return -1; }
    LONG dm = ((flags & (O_CREAT | O_TRUNC)) || (flags & O_WRONLY)) ? 1006 : 1005;
    if ((flags & O_RDWR) && !(flags & O_TRUNC) && !(flags & O_CREAT)) dm = 1004;
    BPTR fh = am_dos_Open(g_dos, path, dm);
    if (!fh) { g_errno = 2; return -1; }
    g_fds[slot] = fh;
    g_errno = 0;
    return slot;
}
LONG c_ix_close(LONG fd) {
    if (fd < 3 || fd >= MAX_IX_FDS || !g_fds[fd]) { g_errno = 9; return -1; }
    if (g_dos) am_dos_Close(g_dos, g_fds[fd]);
    g_fds[fd] = 0;
    return 0;
}
LONG c_ix_read(LONG fd, APTR buf, LONG len) {
    if (fd < 3 || fd >= MAX_IX_FDS || !g_fds[fd] || !g_dos) { g_errno = 9; return -1; }
    return am_dos_Read(g_dos, g_fds[fd], buf, len);
}
LONG c_ix_write(LONG fd, const void *buf, LONG len) {
    if (fd < 3 || fd >= MAX_IX_FDS || !g_fds[fd] || !g_dos) { g_errno = 9; return -1; }
    return am_dos_Write(g_dos, g_fds[fd], buf, len);
}
LONG c_ix_lseek(LONG fd, LONG off, LONG whence) {
    if (fd < 3 || fd >= MAX_IX_FDS || !g_fds[fd] || !g_dos) { g_errno = 9; return -1; }
    LONG dm = (whence == 0) ? -1 : (whence == 1 ? 0 : 1);
    (void)am_dos_Seek(g_dos, g_fds[fd], off, dm);
    return am_dos_Seek(g_dos, g_fds[fd], 0, 0);
}
LONG c_ix_stat(CONST_STRPTR path, ULONG *st_out) {
    if (!g_dos || !path || !st_out) { g_errno = 2; return -1; }
    BPTR lk = am_dos_Lock(g_dos, path, -2 /* ACCESS_READ */);
    if (!lk) { g_errno = 2; return -1; }
    UBYTE fib[260]; memset(fib, 0, sizeof(fib));
    LONG ok = am_dos_Examine(g_dos, lk, fib);
    am_dos_UnLock(g_dos, lk);
    if (!ok) { g_errno = 2; return -1; }
    st_out[0] = (ULONG)am_rd32be(fib + 124); /* size */
    st_out[1] = (am_rd32be(fib + 4) > 0) ? 0x41ED : 0x81A4; /* dir / file */
    return 0;
}
LONG c_ix_fstat(LONG fd, ULONG *st_out) {
    if (fd < 3 || fd >= MAX_IX_FDS || !g_fds[fd] || !g_dos || !st_out) { g_errno = 9; return -1; }
    LONG cur = am_dos_Seek(g_dos, g_fds[fd], 0, 0);
    am_dos_Seek(g_dos, g_fds[fd], 0, 1);
    LONG sz = am_dos_Seek(g_dos, g_fds[fd], cur, -1);
    st_out[0] = (ULONG)(sz >= 0 ? sz : 0);
    st_out[1] = 0x81A4;
    return 0;
}
APTR c_ix_malloc(ULONG sz) {
    if (!sz) sz = 1;
    ULONG total = sz + sizeof(ix_hdr_t);
    ix_hdr_t *h = (ix_hdr_t *)am_AllocMem(total, MEMF_PUBLIC);
    if (!h) { g_errno = 12; return NULL; }
    h->alloc_sz = total;
    return h + 1;
}
void c_ix_free(APTR p) {
    if (!p) return;
    ix_hdr_t *h = ((ix_hdr_t *)p) - 1;
    am_FreeMem(h, h->alloc_sz);
}
APTR c_ix_realloc(APTR p, ULONG sz) {
    if (!p) return c_ix_malloc(sz);
    ix_hdr_t *h = ((ix_hdr_t *)p) - 1;
    ULONG oldsz = h->alloc_sz - sizeof(ix_hdr_t);
    APTR np = c_ix_malloc(sz);
    if (!np) return NULL;
    memcpy(np, p, (oldsz < sz ? oldsz : sz));
    c_ix_free(p);
    return np;
}
APTR c_ix_calloc(ULONG n, ULONG sz) {
    ULONG total = n * sz;
    APTR p = c_ix_malloc(total);
    if (p) memset(p, 0, total);
    return p;
}
static char g_env_buf[256];
STRPTR c_ix_getenv(CONST_STRPTR name) {
    if (!g_dos || !name) return NULL;
    LONG n = am_dos_GetVar(g_dos, name, g_env_buf, sizeof(g_env_buf) - 1, 0);
    return (n > 0) ? g_env_buf : NULL;
}
LONG c_ix_setenv(CONST_STRPTR name, CONST_STRPTR val, LONG ov) {
    (void)ov;
    return (g_dos && name && val && am_dos_SetVar(g_dos, name, val, (LONG)am_strlen(val), 0)) ? 0 : -1;
}
static BPTR g_owned_cd_lock = 0;

STRPTR c_ix_getcwd(STRPTR buf, ULONG sz) {
    if (!buf || sz == 0) { g_errno = 22; return NULL; }
    if (g_dos) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.d[1] = (ULONG)(uintptr_t)buf;
        r.d[2] = sz;
        if ((LONG)__amiga_lvo_call(g_dos, -564 /* GetCurrentDirName */, &r)) {
            g_errno = 0;
            return buf;
        }
    }
    if (sz >= 5) am_strncpy(buf, "SYS:", sz);
    else buf[0] = '\0';
    return buf;
}
LONG c_ix_chdir(CONST_STRPTR path) {
    if (!g_dos || !path || !path[0]) { g_errno = 2; return -1; }
    BPTR lk = am_dos_Lock(g_dos, path, -2 /* ACCESS_READ */);
    if (!lk) { g_errno = 2; return -1; }
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lk;
    (void)__amiga_lvo_call(g_dos, -126 /* CurrentDir */, &r);
    if (g_owned_cd_lock) am_dos_UnLock(g_dos, g_owned_cd_lock);
    g_owned_cd_lock = lk;
    g_errno = 0;
    return 0;
}
LONG c_ix_mkdir(CONST_STRPTR path, LONG mode) {
    (void)mode;
    if (!g_dos || !path) return -1;
    BPTR lk = am_dos_CreateDir(g_dos, path);
    if (!lk) return -1;
    am_dos_UnLock(g_dos, lk);
    return 0;
}
LONG c_ix_unlink(CONST_STRPTR path) { return (g_dos && path && am_dos_DeleteFile(g_dos, path)) ? 0 : -1; }
LONG c_ix_rename(CONST_STRPTR o, CONST_STRPTR n) { return (g_dos && o && n && am_dos_Rename(g_dos, o, n)) ? 0 : -1; }
ULONG c_ix_time(ULONG *out) {
    ULONG ds[3] = {0, 0, 0};
    if (g_dos) am_dos_DateStamp(g_dos, ds);
    ULONG secs = 252460800U + ds[0] * 86400U + ds[1] * 60U + ds[2] / 50U;
    if (out) *out = secs;
    return secs;
}
LONG c_ix_gettimeofday(ULONG *tv, APTR tz) {
    (void)tz;
    if (!tv) return -1;
    ULONG ds[3] = {0, 0, 0};
    if (g_dos) am_dos_DateStamp(g_dos, ds);
    tv[0] = 252460800U + ds[0] * 86400U + ds[1] * 60U + ds[2] / 50U;
    tv[1] = (ds[2] % 50U) * 20000U;
    return 0;
}
LONG c_ix_usleep(ULONG usec) {
    if (g_dos) am_dos_Delay(g_dos, (LONG)(usec / 20000U));
    return 0;
}
LONG c_ix_getpid(void) {
    if (g_sysbase) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[1] = 0;
        ULONG t = __amiga_lvo_call(g_sysbase, -294 /* FindTask */, &r);
        if (t) return (LONG)(t & 0x7FFFFFFFUL);
    }
    return 42;
}
LONG c_ix_errno(void) { return g_errno; }
CONST_STRPTR c_ix_strerror(LONG e) {
    switch (e) {
        case 0: return "Success";
        case 2: return "No such file or directory";
        case 9: return "Bad file descriptor";
        case 12: return "Out of memory";
        case 22: return "Invalid argument";
        case 24: return "Too many open files";
        default: return "Error";
    }
}
LONG c_ix_sys_exec(CONST_STRPTR cmd) { return (g_dos && cmd) ? am_dos_Execute(g_dos, cmd, 0, 0) : -1; }

LONG c_ix_rmdir(CONST_STRPTR path) {
    if (!g_dos || !path) { g_errno = 22; return -1; }
    LONG ok = am_dos_DeleteFile(g_dos, path);
    if (!ok) { g_errno = 2; return -1; }
    g_errno = 0; return 0;
}
LONG c_ix_access(CONST_STRPTR path, LONG mode) {
    (void)mode;
    if (!g_dos || !path) { g_errno = 22; return -1; }
    BPTR lk = am_dos_Lock(g_dos, path, -2);
    if (!lk) { g_errno = 2; return -1; }
    am_dos_UnLock(g_dos, lk);
    g_errno = 0; return 0;
}
LONG c_ix_isatty(LONG fd) { return (fd >= 0 && fd <= 2) ? 1 : 0; }
LONG c_ix_dup(LONG fd) {
    if (fd < 3 || fd >= MAX_IX_FDS || !g_fds[fd]) { g_errno = 9; return -1; }
    for (int i = 3; i < MAX_IX_FDS; i++) {
        if (!g_fds[i]) { g_fds[i] = g_fds[fd]; return i; }
    }
    g_errno = 24; return -1;
}
LONG c_ix_dup2(LONG oldfd, LONG newfd) {
    if (oldfd < 3 || oldfd >= MAX_IX_FDS || !g_fds[oldfd] || newfd < 3 || newfd >= MAX_IX_FDS) {
        g_errno = 9; return -1;
    }
    g_fds[newfd] = g_fds[oldfd];
    return newfd;
}
LONG c_ix_sleep(ULONG secs) {
    if (g_dos && secs) am_dos_Delay(g_dos, (LONG)(secs * 50U));
    return 0;
}
static struct Library *g_ug = NULL;
ULONG c_ix_getuid(void) {
    if (!g_ug) g_ug = am_OpenLibrary("usergroup.library", 0);
    if (g_ug) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        return __amiga_lvo_call(g_ug, -36 /* getuid */, &r);
    }
    return 0U;
}
ULONG c_ix_getgid(void) {
    if (!g_ug) g_ug = am_OpenLibrary("usergroup.library", 0);
    if (g_ug) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        return __amiga_lvo_call(g_ug, -54 /* getgid */, &r);
    }
    return 0U;
}
LONG c_ix_unsetenv(CONST_STRPTR name) {
    if (!g_dos || !name) { g_errno = 22; return -1; }
    (void)am_dos_DeleteVar(g_dos, name, 0x0100 /* GVF_LOCAL_ONLY */);
    return 0;
}
STRPTR c_ix_realpath(CONST_STRPTR path, STRPTR out) {
    if (!path || !out) { g_errno = 22; return NULL; }
    if (g_dos) {
        BPTR lk = am_dos_Lock(g_dos, path, -2 /* ACCESS_READ */);
        if (lk) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.d[1] = lk; r.d[2] = (ULONG)(uintptr_t)out; r.d[3] = 256;
            LONG ok = (LONG)__amiga_lvo_call(g_dos, -402 /* NameFromLock */, &r);
            am_dos_UnLock(g_dos, lk);
            if (ok) { g_errno = 0; return out; }
        }
    }
    am_strncpy(out, path, 256);
    g_errno = 0;
    return out;
}

AMINET_LIB_BASE_STUBS(ix, ix_init)
LVO_FN3(_ix_open,    c_ix_open,         "%a0", "%d0", "%d1")
LVO_FN1(_ix_close,   c_ix_close,        "%d0")
LVO_FN3(_ix_read,    c_ix_read,         "%d0", "%a0", "%d1")
LVO_FN3(_ix_write,   c_ix_write,        "%d0", "%a0", "%d1")
LVO_FN3(_ix_lseek,   c_ix_lseek,        "%d0", "%d1", "%d2")
LVO_FN2(_ix_stat,    c_ix_stat,         "%a0", "%a1")
LVO_FN2(_ix_fstat,   c_ix_fstat,        "%d0", "%a0")
LVO_FN1(_ix_malloc,  c_ix_malloc,       "%d0")
LVO_FN1(_ix_free,    c_ix_free,         "%a0")
LVO_FN2(_ix_realloc, c_ix_realloc,      "%a0", "%d0")
LVO_FN2(_ix_calloc,  c_ix_calloc,       "%d0", "%d1")
LVO_FN1(_ix_getenv,  c_ix_getenv,       "%a0")
LVO_FN3(_ix_setenv,  c_ix_setenv,       "%a0", "%a1", "%d0")
LVO_FN2(_ix_getcwd,  c_ix_getcwd,       "%a0", "%d0")
LVO_FN1(_ix_chdir,   c_ix_chdir,        "%a0")
LVO_FN2(_ix_mkdir,   c_ix_mkdir,        "%a0", "%d0")
LVO_FN1(_ix_unlink,  c_ix_unlink,       "%a0")
LVO_FN2(_ix_rename,  c_ix_rename,       "%a0", "%a1")
LVO_FN1(_ix_time,    c_ix_time,         "%a0")
LVO_FN2(_ix_gtod,    c_ix_gettimeofday, "%a0", "%a1")
LVO_FN1(_ix_usleep,  c_ix_usleep,       "%d0")
LVO_FN0(_ix_getpid,  c_ix_getpid)
LVO_FN0(_ix_errno,   c_ix_errno)
LVO_FN1(_ix_strerr,  c_ix_strerror,     "%d0")
LVO_FN1(_ix_exec,    c_ix_sys_exec,     "%a0")
LVO_FN1(_ix_rmdir,   c_ix_rmdir,        "%a0")
LVO_FN2(_ix_access,  c_ix_access,       "%a0", "%d0")
LVO_FN1(_ix_isatty,  c_ix_isatty,       "%d0")
LVO_FN1(_ix_dup,     c_ix_dup,          "%d0")
LVO_FN2(_ix_dup2,    c_ix_dup2,         "%d0", "%d1")
LVO_FN1(_ix_sleep,   c_ix_sleep,        "%d0")
LVO_FN0(_ix_getuid,  c_ix_getuid)
LVO_FN0(_ix_getgid,  c_ix_getgid)
LVO_FN1(_ix_unset,   c_ix_unsetenv,     "%a0")
LVO_FN2(_ix_rpath,   c_ix_realpath,     "%a0", "%a1")

static const ULONG g_ix_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_ix_open_entry, (ULONG)_ix_close_entry, (ULONG)_ix_expunge_entry, (ULONG)_ix_extfunc_entry,
    (ULONG)_ix_open,    /* -30 */
    (ULONG)_ix_close,   /* -36 */
    (ULONG)_ix_read,    /* -42 */
    (ULONG)_ix_write,   /* -48 */
    (ULONG)_ix_lseek,   /* -54 */
    (ULONG)_ix_stat,    /* -60 */
    (ULONG)_ix_fstat,   /* -66 */
    (ULONG)_ix_malloc,  /* -72 */
    (ULONG)_ix_free,    /* -78 */
    (ULONG)_ix_realloc, /* -84 */
    (ULONG)_ix_calloc,  /* -90 */
    (ULONG)_ix_getenv,  /* -96 */
    (ULONG)_ix_setenv,  /* -102 */
    (ULONG)_ix_getcwd,  /* -108 */
    (ULONG)_ix_chdir,   /* -114 */
    (ULONG)_ix_mkdir,   /* -120 */
    (ULONG)_ix_unlink,  /* -126 */
    (ULONG)_ix_rename,  /* -132 */
    (ULONG)_ix_time,    /* -138 */
    (ULONG)_ix_gtod,    /* -144 */
    (ULONG)_ix_usleep,  /* -150 */
    (ULONG)_ix_getpid,  /* -156 */
    (ULONG)_ix_errno,   /* -162 */
    (ULONG)_ix_strerr,  /* -168 */
    (ULONG)_ix_exec,    /* -174 */
    (ULONG)_ix_rmdir,   /* -180 ix_rmdir */
    (ULONG)_ix_access,  /* -186 ix_access */
    (ULONG)_ix_isatty,  /* -192 ix_isatty */
    (ULONG)_ix_dup,     /* -198 ix_dup */
    (ULONG)_ix_dup2,    /* -204 ix_dup2 */
    (ULONG)_ix_sleep,   /* -210 ix_sleep */
    (ULONG)_ix_getuid,  /* -216 ix_getuid */
    (ULONG)_ix_getgid,  /* -222 ix_getgid */
    (ULONG)_ix_unset,   /* -228 ix_unsetenv */
    (ULONG)_ix_rpath,   /* -234 ix_realpath */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(ix, "ixemul.library", "ixemul 48.0 (Clean-Room)", 48)
