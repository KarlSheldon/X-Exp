/* Clean-room AmigaOS 3.1/3.2 dos.library v47.3 (links into .extrom)
 * Implements authentic BPTR FileHandles, FileLocks, Examine/ExNext, IoErr/Fault,
 * AmigaDOS wildcard engine (ParsePatternNoCase/MatchPatternNoCase), ReadArgs/FreeArgs,
 * variables, assigns, path helpers, DateStamp/CompareDates/DateToStr/StrToDate, LoadSeg/Execute.
 */
#include "k68_kernel.h"
#include "utility/date.h"
#include "devices/narrator_synth.h"
#include "devices/amiga_devices.h"
#include "k68_net.h"
#include "../../m68k_kernel/dos/dos_aminet_handlers.h"

#define DOS_MAX_FHS     128
#define DOS_MAX_LOCKS   128
#define DOS_MAX_SEGS    16
#define DOS_MAX_RDARGS  16

/* Standard AmigaDOS error codes */
#define ERR_NO_FREE_STORE         103
#define ERR_BAD_TEMPLATE          114
#define ERR_BAD_NUMBER            115
#define ERR_REQUIRED_ARG_MISSING  116
#define ERR_KEY_NEEDS_ARG         117
#define ERR_TOO_MANY_ARGS         118
#define ERR_UNMATCHED_QUOTES      119
#define ERR_LINE_TOO_LONG         120
#define ERR_OBJECT_IN_USE         202
#define ERR_OBJECT_EXISTS         203
#define ERR_DIR_NOT_FOUND         204
#define ERR_OBJECT_NOT_FOUND      205
#define ERR_BAD_STREAM_NAME       206
#define ERR_OBJECT_TOO_LARGE      207
#define ERR_ACTION_NOT_KNOWN      209
#define ERR_INVALID_COMPONENT     210
#define ERR_INVALID_LOCK          211
#define ERR_OBJECT_WRONG_TYPE     212
#define ERR_DEVICE_NOT_MOUNTED    218
#define ERR_DISK_FULL             221
#define ERR_DELETE_PROTECTED      222
#define ERR_FILE_PROTECTED        223
#define ERR_READ_PROTECTED        224
#define ERR_NO_MORE_ENTRIES       232
#define ERR_BUFFER_OVERFLOW       303

#define MODE_OLDFILE    1005L
#define MODE_NEWFILE    1006L
#define MODE_READWRITE  1004L
#define OFFSET_BEGINNING (-1L)
#define OFFSET_CURRENT    0L
#define OFFSET_END        1L
#define ACCESS_READ     (-2L)
#define ACCESS_WRITE    (-1L)

typedef struct dos_fh {
    /* Exact 44-byte NDK struct FileHandle prefix */
    struct Message *fh_Link;     /*  0 */
    struct MsgPort *fh_Port;     /*  4: DOSTRUE (-1) if interactive/console, 0 otherwise */
    struct MsgPort *fh_Type;     /*  8: handler MsgPort (console or fs), NULL for NIL: */
    BPTR            fh_Buf;      /* 12 */
    LONG            fh_Pos;      /* 16 */
    LONG            fh_End;      /* 20 */
    LONG            fh_Func1;    /* 24 */
    LONG            fh_Func2;    /* 28 */
    LONG            fh_Func3;    /* 32 */
    LONG            fh_Arg1;     /* 36 */
    LONG            fh_Arg2;     /* 40 */
    /* Clean-room fields after 44-byte NDK prefix */
    uint32_t magic;
    int      in_use;
    int      is_console;
    int      is_raw;
    int      is_nil;
    int      is_pipe;
    int      is_queue;
    int      pipe_id;
    int      is_prt;
    int      is_par;
    int      is_ser;
    int      is_aux;
    int      is_speak;
    int      speak_female;
    int      speak_pitch;
    int      speak_speed;
    int      speak_direct;
    uint8_t *spool_buf;
    uint32_t spool_len;
    uint32_t spool_cap;
    int      mode;
    char     path[192];
    uint64_t pos;
    uint64_t size;
    int      unget_ch;
    int      eof;
    int      owns_close;
    uint8_t  dev_kind;     /* 1=ZERO, 2=RANDOM, 3=CLIP, 4=AUDIO, 5=TCP, 6=HTTP, 7=REDIR_DEV */
    uint8_t  clip_unit;
    uint8_t  aud_bits;
    uint8_t  aud_ch;
    uint32_t aud_rate;
    int      sock_fd;
    struct IOStdReq *dev_ior;
    int      ext_id;
} dos_fh_t;

static uint32_t g_dos_rng_state = 0xA5A55A5AU;
static uint32_t dos_rng_next(void) {
    if (g_dos_rng_state == 0U) g_dos_rng_state = k68_uptime_ms() ^ 0xA5A55A5AU;
    uint32_t x = g_dos_rng_state;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    g_dos_rng_state = x;
    return x;
}

#define DOS_MAX_PIPES 16
#define DOS_PIPE_CAP  8192U
typedef struct dos_pipe {
    int      in_use;
    char     name[48];
    uint8_t *buf;
    uint32_t rpos;
    uint32_t wpos;
    uint32_t count;
    int      writers;
    int      readers;
} dos_pipe_t;
static dos_pipe_t g_pipes[DOS_MAX_PIPES];
extern LONG trans_Translate(const char *in, LONG inlen, STRPTR out, LONG outlen);

typedef struct dos_lock {
    /* Exact 20-byte NDK struct FileLock prefix */
    BPTR            fl_Link;     /*  0 */
    LONG            fl_Key;      /*  4 */
    LONG            fl_Access;   /*  8 */
    struct MsgPort *fl_Task;     /* 12 */
    BPTR            fl_Volume;   /* 16 */
    /* Clean-room fields after 20-byte NDK prefix */
    uint32_t     magic;
    int          in_use;
    int          is_root;
    LONG         mode;
    char         path[192];
    fs_dirent_t *entries;
    int          ent_count;
    int          ent_idx;
} dos_lock_t;

#if defined(__m68k__)
_Static_assert(offsetof(dos_fh_t, fh_Type) == 8, "dos_fh_t.fh_Type != 8");
_Static_assert((sizeof(dos_fh_t) % 4) == 0, "sizeof(dos_fh_t) not 4-byte aligned");
_Static_assert(offsetof(dos_lock_t, fl_Task) == 12, "dos_lock_t.fl_Task != 12");
_Static_assert((sizeof(dos_lock_t) % 4) == 0, "sizeof(dos_lock_t) not 4-byte aligned");
#endif

typedef struct dos_seg {
    uint32_t magic;
    int      in_use;
    char     path[192];
    uint8_t *buf;
    uint32_t size;
} dos_seg_t;

typedef struct dos_rdargs_int {
    LONG   *array;
    int     nargs;
    char   *str_pool;
    size_t  pool_used;
    LONG   *num_pool;
    int     num_used;
    APTR   *multi_pool;
    int     multi_used;
} dos_rdargs_int_t;

static dos_fh_t   *g_fhs = NULL;
static dos_lock_t *g_locks = NULL;
static dos_seg_t  *g_segs = NULL;
static BPTR        g_stdin_fh = 0;
static BPTR        g_stdout_fh = 0;
static BPTR        g_stderr_fh = 0;
static LONG        g_dos_ioerr = 0;
static char        g_dos_progname[128] = "Shell";
static char        g_dos_argstr[512] = "";

/* External utility date helpers */
extern void  Amiga2Date(ULONG seconds, struct ClockData *result);
extern ULONG Date2Amiga(const struct ClockData *date);

void dos_set_ioerr(LONG err) { g_dos_ioerr = err; g_ioerr = (int)err; }
LONG dos_ioerr(void)         { return g_dos_ioerr; }

void dos_task_ctx_save(char *cwd_out, size_t cap, LONG *ioerr_out) {
    if (cwd_out && cap > 0) {
        k68_strncpy(cwd_out, g_cwd, cap - 1U);
        cwd_out[cap - 1U] = '\0';
    }
    if (ioerr_out) *ioerr_out = g_dos_ioerr;
}

void dos_task_ctx_restore(const char *cwd_in, LONG ioerr_in) {
    if (cwd_in && cwd_in[0]) {
        k68_strncpy(g_cwd, cwd_in, sizeof(g_cwd) - 1U);
        g_cwd[sizeof(g_cwd) - 1U] = '\0';
    }
    g_dos_ioerr = ioerr_in;
    g_ioerr = (int)ioerr_in;
}

APTR dos_GetConsoleTask(void);
APTR dos_GetFileSysTask(void);

void dos_lib_init(void) {
    if (g_fhs) return;
    g_fhs   = (dos_fh_t *)exec_alloc_mem(sizeof(dos_fh_t) * DOS_MAX_FHS, MEMF_PUBLIC | MEMF_CLEAR);
    g_locks = (dos_lock_t *)exec_alloc_mem(sizeof(dos_lock_t) * DOS_MAX_LOCKS, MEMF_PUBLIC | MEMF_CLEAR);
    g_segs  = (dos_seg_t *)exec_alloc_mem(sizeof(dos_seg_t) * DOS_MAX_SEGS, MEMF_PUBLIC | MEMF_CLEAR);
    if (g_fhs) {
        struct MsgPort *con = (struct MsgPort *)dos_GetConsoleTask();
        g_fhs[0].fh_Port = (struct MsgPort *)(uintptr_t)0xFFFFFFFFUL;
        g_fhs[0].fh_Type = con;
        g_fhs[0].magic = 0x44464831U; g_fhs[0].in_use = 1; g_fhs[0].is_console = 1; g_fhs[0].mode = MODE_OLDFILE;
        g_fhs[1].fh_Port = (struct MsgPort *)(uintptr_t)0xFFFFFFFFUL;
        g_fhs[1].fh_Type = con;
        g_fhs[1].magic = 0x44464831U; g_fhs[1].in_use = 1; g_fhs[1].is_console = 1; g_fhs[1].mode = MODE_NEWFILE;
        g_fhs[0].unget_ch = -1; g_fhs[1].unget_ch = -1;
        g_stdin_fh  = MKBADDR(&g_fhs[0]);
        g_stdout_fh = MKBADDR(&g_fhs[1]);
        g_stderr_fh = g_stdout_fh;
    }
}

static dos_fh_t *fh_from_bptr(BPTR b) {
    if (!b || !g_fhs) return NULL;
    dos_fh_t *fh = (dos_fh_t *)BADDR(b);
    if (fh < g_fhs || fh >= g_fhs + DOS_MAX_FHS) return NULL;
    if (fh->magic != 0x44464831U || !fh->in_use) return NULL;
    return fh;
}

static dos_lock_t *lock_from_bptr(BPTR b) {
    if (!b || !g_locks) return NULL;
    dos_lock_t *lk = (dos_lock_t *)BADDR(b);
    if (lk < g_locks || lk >= g_locks + DOS_MAX_LOCKS) return NULL;
    if (lk->magic != 0x444C4B31U || !lk->in_use) return NULL;
    return lk;
}

BPTR dos_GetProgramDir(void);

int dos_progdir_path(char *out, size_t sz) {
    if (!out || sz == 0) return -1;
    BPTR hd = dos_GetProgramDir();
    dos_lock_t *lk = lock_from_bptr(hd);
    if (lk && lk->path[0]) {
        k68_strncpy(out, lk->path, sz - 1);
        out[sz - 1] = '\0';
        return 0;
    }
    return -1;
}

static void resolve_dos_path(const char *in, char *out, size_t sz) {
    if (!out || sz == 0) return;
    if (!in || !in[0]) { vfs_translate_path(g_cwd, NULL, out, sz); return; }
    vfs_translate_path(in, g_cwd, out, sz);
}

void dos_resolve_path(const char *in, char *out, size_t sz) {
    resolve_dos_path(in, out, sz);
}

static void dos_posix_to_amiga(const char *px, char *out, size_t sz) {
    if (!out || sz == 0) return;
    if (!px || !px[0]) { k68_strncpy(out, "SYS:", sz - 1); out[sz - 1] = '\0'; return; }
    if (px[0] != '/') {
        k68_strncpy(out, px, sz - 1);
        out[sz - 1] = '\0';
        return;
    }
    if (k68_strnicmp(px, "/ram", 4) == 0 && (px[4] == '\0' || px[4] == '/')) {
        const char *rel = (px[4] == '/') ? px + 5 : "";
        k68_snprintf(out, sz, "RAM:%s", rel);
        return;
    }
    int mc = vfs_mount_count();
    char best_dev[24];
    size_t best_len = 0;
    best_dev[0] = '\0';
    for (int i = 0; i < mc; i++) {
        char dev[24], mp[40]; const char *fsn = NULL;
        if (vfs_get_mount_info(i, dev, mp, &fsn) != 0) continue;
        size_t ml = k68_strlen(mp);
        if (ml > 0 && k68_strnicmp(px, mp, ml) == 0 &&
            (px[ml] == '\0' || px[ml] == '/' || mp[ml - 1] == '/') && ml >= best_len) {
            size_t dl = k68_strlen(dev);
            if (dl > 0 && dev[dl - 1] == ':') dev[--dl] = '\0';
            k68_strncpy(best_dev, dev, sizeof(best_dev) - 1);
            best_dev[sizeof(best_dev) - 1] = '\0';
            best_len = ml;
        }
    }
    if (best_dev[0]) {
        const char *rel = px + best_len;
        while (*rel == '/') rel++;
        k68_snprintf(out, sz, "%s:%s", best_dev, rel);
    } else {
        const char *rel = px;
        while (*rel == '/') rel++;
        k68_snprintf(out, sz, "SYS:%s", rel);
    }
}

static int dos_pipe_find_or_alloc(const char *name, int create) {
    int free_i = -1;
    for (int i = 0; i < DOS_MAX_PIPES; i++) {
        if (g_pipes[i].in_use && k68_stricmp(g_pipes[i].name, name) == 0) return i;
        if (!g_pipes[i].in_use && free_i < 0) free_i = i;
    }
    if (!create || free_i < 0) return -1;
    dos_pipe_t *p = &g_pipes[free_i];
    k68_memset(p, 0, sizeof(*p));
    p->buf = (uint8_t *)exec_alloc_mem(DOS_PIPE_CAP, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p->buf) return -1;
    p->in_use = 1;
    k68_strncpy(p->name, name, sizeof(p->name) - 1);
    return free_i;
}

static void dos_spool_append(dos_fh_t *fh, const uint8_t *data, LONG len) {
    if (!fh || !data || len <= 0) return;
    if (fh->spool_len + (uint32_t)len > fh->spool_cap) {
        uint32_t ncap = fh->spool_cap ? fh->spool_cap * 2U : 4096U;
        while (ncap < fh->spool_len + (uint32_t)len && ncap < 65536U) ncap *= 2U;
        if (fh->spool_len + (uint32_t)len > ncap) len = (LONG)(ncap - fh->spool_len);
        if (len <= 0) return;
        uint8_t *nb = (uint8_t *)exec_alloc_mem(ncap, MEMF_PUBLIC | MEMF_CLEAR);
        if (!nb) return;
        if (fh->spool_buf && fh->spool_len) k68_memcpy(nb, fh->spool_buf, fh->spool_len);
        if (fh->spool_buf) exec_free_mem(fh->spool_buf, fh->spool_cap);
        fh->spool_buf = nb;
        fh->spool_cap = ncap;
    }
    k68_memcpy(fh->spool_buf + fh->spool_len, data, (size_t)len);
    fh->spool_len += (uint32_t)len;
}

/* ==================== File I/O ==================== */
#define DOS_MAX_NOTIFY 8
static APTR g_dos_notifies[DOS_MAX_NOTIFY];

static void dos_notify_fire(const char *px) {
    if (!px || !px[0]) return;
    for (int i = 0; i < DOS_MAX_NOTIFY; i++) {
        uint8_t *nr = (uint8_t *)g_dos_notifies[i];
        if (!nr) continue;
        const char *nm = (const char *)(uintptr_t)fs_rd32be(nr + 0);
        const char *fn = (const char *)(uintptr_t)fs_rd32be(nr + 4);
        if ((fn && k68_stricmp(fn, px) == 0) || (nm && k68_stricmp(nm, px) == 0)) {
            ULONG fl = fs_rd32be(nr + 12);
            if (fl & 0x02U /* NRF_SEND_SIGNAL */) {
                struct Task *tk = (struct Task *)(uintptr_t)fs_rd32be(nr + 16);
                UBYTE sb = nr[20];
                if (tk && sb < 32) exec_signal_task(tk, 1UL << sb);
            }
        }
    }
}

extern void exec_close_device(struct IORequest *ior);

static BPTR dos_open_redir_dev(dos_fh_t *fh, const char *dev_name, ULONG unit, const char *net_target) {
    struct IOStdReq *ior = (struct IOStdReq *)k68_malloc(84U);
    if (!ior) return 0;
    k68_memset(ior, 0, 84U);
    ior->io_Message.mn_Length = 84U;
    if (exec_open_device(dev_name, unit, (struct IORequest *)ior, 0U) != 0) {
        k68_free(ior);
        return 0;
    }
    if (net_target && net_target[0]) {
        ior->io_Command = 0x8004U; /* REDIRCMD_SETTARGET */
        ior->io_Data = (APTR)net_target;
        ior->io_Length = (ULONG)k68_strlen(net_target);
        if (exec_do_io((struct IORequest *)ior) != 0) {
            exec_close_device((struct IORequest *)ior);
            k68_free(ior);
            return 0;
        }
    }
    fh->dev_kind = 7U;
    fh->dev_ior = ior;
    fh->fh_Port = NULL;
    fh->fh_Type = (struct MsgPort *)dos_GetFileSysTask();
    dos_set_ioerr(0);
    return MKBADDR(fh);
}

static LONG dos_redir_io(dos_fh_t *fh, UWORD cmd, APTR buf, ULONG len) {
    struct IOStdReq *ior = fh->dev_ior;
    ior->io_Command = cmd;
    ior->io_Data = buf;
    ior->io_Length = len;
    if (exec_do_io((struct IORequest *)ior) != 0) return -1;
    dos_set_ioerr(0);
    return (LONG)ior->io_Actual;
}

BPTR dos_Open(const char *name, LONG mode) {
    LONG err = 0;
    if (!g_fhs) dos_lib_init();
    if (!name || !name[0]) { dos_set_ioerr(ERR_BAD_STREAM_NAME); return 0; }
    int slot = -1;
    for (int i = 2; i < DOS_MAX_FHS; i++) {
        if (!g_fhs[i].in_use) { slot = i; break; }
    }
    if (slot < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return 0; }
    dos_fh_t *fh = &g_fhs[slot];
    k68_memset(fh, 0, sizeof(*fh));
    fh->magic = 0x44464831U;
    fh->in_use = 1;
    fh->mode = (int)mode;
    fh->unget_ch = -1;
    fh->owns_close = 1;
    fh->ext_id = 0;

    if (k68_stricmp(name, "NIL:") == 0 || k68_stricmp(name, "NULL:") == 0) {
        fh->is_nil = 1;
        fh->fh_Port = NULL;
        fh->fh_Type = NULL;
        dos_set_ioerr(0);
        return MKBADDR(fh);
    }
    if (k68_stricmp(name, "*") == 0 || k68_strnicmp(name, "CON:", 4) == 0 || k68_stricmp(name, "CONSOLE:") == 0) {
        fh->is_console = 1;
        goto ok_con;
    }
    if (k68_strnicmp(name, "RAW:", 4) == 0) {
        fh->is_console = 1;
        fh->is_raw = 1;
        goto ok_con;
    }
    if (k68_strnicmp(name, "PIPE:", 5) == 0 || k68_strnicmp(name, "QUEUE:", 6) == 0 || k68_strnicmp(name, "FIFO:", 5) == 0) {
        int is_q = (k68_strnicmp(name, "QUEUE:", 6) == 0);
        int is_f = (k68_strnicmp(name, "FIFO:", 5) == 0);
        const char *raw_p = is_q ? (name + 6) : (name + 5);
        char pname[48];
        size_t pi = 0;
        if (is_q) { pname[pi++] = 'q'; pname[pi++] = ':'; }
        else if (is_f) { pname[pi++] = 'f'; pname[pi++] = ':'; }
        while (*raw_p && *raw_p != '/' && pi + 1 < sizeof(pname)) pname[pi++] = *raw_p++;
        pname[pi] = '\0';
        if ((is_q && pi == 2) || (is_f && pi == 2) || (!is_q && !is_f && pi == 0)) k68_strcat(pname, "default");
        int pid = dos_pipe_find_or_alloc(pname, 1);
        if (pid < 0) { err = ERR_NO_FREE_STORE; goto fail_err; }
        fh->is_pipe = is_q ? 0 : 1;
        fh->is_queue = is_q ? 1 : 0;
        fh->pipe_id = pid;
        if (mode == MODE_NEWFILE) {
            g_pipes[pid].writers++;
        } else if (mode == MODE_OLDFILE) {
            g_pipes[pid].readers++;
        } else {
            g_pipes[pid].writers++;
            g_pipes[pid].readers++;
        }
        k68_strncpy(fh->path, name, sizeof(fh->path) - 1);
        goto ok_fs;
    }
    if (k68_strnicmp(name, "ZERO:", 5) == 0 || k68_strnicmp(name, "RANDOM:", 7) == 0) {
        fh->dev_kind = (k68_strnicmp(name, "ZERO:", 5) == 0) ? 1U : 2U;
        if (fh->dev_kind == 2U && g_dos_rng_state == 0U) g_dos_rng_state = k68_uptime_ms() ^ 0xA5A55A5AU;
        fh->fh_Port = NULL;
        fh->fh_Type = NULL;
        dos_set_ioerr(0);
        return MKBADDR(fh);
    }
    if (k68_strnicmp(name, "CLIP:", 5) == 0) {
        const char *up = name + 5;
        if (k68_stricmp(up, "STATUS") == 0) {
            uint8_t *sb = (uint8_t *)exec_alloc_mem(1024U, MEMF_PUBLIC | MEMF_CLEAR);
            if (sb) {
                (void)sys_clip_format_status((char *)sb, 1024U);
                fh->spool_buf = sb;
                fh->spool_cap = 1024U;
                fh->spool_len = (uint32_t)k68_strlen((const char *)sb);
                fh->size = fh->spool_len;
            }
            fh->dev_kind = 6U;
            goto ok_fs;
        }
        if (k68_strnicmp(up, "CLEAR", 5) == 0) {
            const char *cp = up + 5;
            int clr_unit = -1;
            if (cp[0] >= '0' && cp[0] <= '9') {
                clr_unit = (int)(cp[0] - '0');
                if (cp[1] >= '0' && cp[1] <= '9') clr_unit = clr_unit * 10 + (int)(cp[1] - '0');
                if (clr_unit >= CLIP_MAX_UNITS) clr_unit = 0;
            }
            sys_clip_clear(clr_unit);
            uint8_t *sb = (uint8_t *)exec_alloc_mem(64U, MEMF_PUBLIC | MEMF_CLEAR);
            if (sb) {
                if (clr_unit < 0) k68_strcpy((char *)sb, "Cleared all clipboard units\n");
                else k68_snprintf((char *)sb, 64U, "Cleared CLIP:%d\n", clr_unit);
                fh->spool_buf = sb;
                fh->spool_cap = 64U;
                fh->spool_len = (uint32_t)k68_strlen((const char *)sb);
                fh->size = fh->spool_len;
            }
            fh->dev_kind = 6U;
            goto ok_fs;
        }
        fh->dev_kind = 3U;
        int unit = 0;
        if (up[0] >= '0' && up[0] <= '9') {
            unit = (int)(up[0] - '0');
            if (up[1] >= '0' && up[1] <= '9') unit = unit * 10 + (int)(up[1] - '0');
            if (unit < 0 || unit >= CLIP_MAX_UNITS) unit = 0;
        }
        fh->clip_unit = (uint8_t)unit;
        goto ok_fs;
    }
    if (k68_strnicmp(name, "AUDIO:", 6) == 0 || k68_strnicmp(name, "AHI:", 4) == 0) {
        fh->dev_kind = 4U;
        fh->aud_rate = NARRATOR_SAMPLE_RATE;
        fh->aud_bits = 16U;
        fh->aud_ch = 1U;
        const char *opt = (name[1] == 'H' || name[1] == 'h') ? (name + 4) : (name + 6);
        while (*opt) {
            if (k68_strnicmp(opt, "FREQUENCY/", 10) == 0 || k68_strnicmp(opt, "F/", 2) == 0) {
                opt += (opt[1] == '/') ? 2 : 10; uint32_t v = 0;
                while (*opt >= '0' && *opt <= '9') v = v * 10U + (uint32_t)(*opt++ - '0');
                if (v >= 4000U && v <= 48000U) fh->aud_rate = v;
            } else if (k68_strnicmp(opt, "BITS/", 5) == 0 || k68_strnicmp(opt, "B/", 2) == 0) {
                opt += (opt[1] == '/') ? 2 : 5;
                fh->aud_bits = (opt[0] == '8') ? 8U : 16U;
            } else if (k68_strnicmp(opt, "CHANNELS/", 9) == 0 || k68_strnicmp(opt, "C/", 2) == 0) {
                opt += (opt[1] == '/') ? 2 : 9;
                fh->aud_ch = (opt[0] == '2') ? 2U : 1U;
            } else opt++;
        }
        goto ok_fs;
    }
    if (k68_strnicmp(name, "TCP:", 4) == 0 || k68_strnicmp(name, "INET:", 5) == 0 || k68_strnicmp(name, "NET:", 4) == 0) {
        const char *hp = (name[0] == 'I' || name[0] == 'i') ? (name + 5) : (name + 4);
        char host[96]; size_t hi = 0;
        while (*hp && *hp != '/' && *hp != ':' && hi + 1 < sizeof(host)) host[hi++] = *hp++;
        host[hi] = '\0';
        char svc[32]; size_t si = 0;
        uint32_t port = 0U;
        if (*hp == '/' || *hp == ':') {
            hp++;
            while (*hp && *hp != '/' && si + 1 < sizeof(svc)) svc[si++] = *hp++;
            svc[si] = '\0';
            int all_dig = (si > 0);
            for (size_t k = 0; k < si; k++) {
                if (svc[k] < '0' || svc[k] > '9') { all_dig = 0; break; }
            }
            if (all_dig) {
                for (size_t k = 0; k < si; k++) port = port * 10U + (uint32_t)(svc[k] - '0');
            } else if (si > 0) {
                uint32_t *sv = (uint32_t *)bsd_getservbyname(svc, "tcp");
                if (sv) port = sv[2]; /* s_port at offset 8 */
            }
        }
        /* Options (/NOSIG, /BUFFER=n, /KEEPALIVE) are accepted cleanly */
        if (port == 0U || port > 65535U) { err = ERR_OBJECT_NOT_FOUND; goto fail_err; }
        int s = bsd_socket(2, 1, 0);
        if (s < 0) { err = ERR_NO_FREE_STORE; goto fail_err; }
        k68_sockaddr_in_t sa;
        k68_memset(&sa, 0, sizeof(sa));
        sa.sin_family = 2;
        sa.sin_port = (uint16_t)(((port & 0xFFU) << 8) | ((port >> 8) & 0xFFU));
        if (!host[0]) {
            /* Passive listening socket TCP:/<port> */
            sa.sin_addr = 0U;
            if (bsd_bind(s, &sa, sizeof(sa)) != 0 || bsd_listen(s, 4) != 0) {
                bsd_close_socket(s);
                err = ERR_OBJECT_NOT_FOUND; goto fail_err;
            }
        } else {
            uint32_t ip_be = 0U;
            if (net_dns_resolve(host, &ip_be) != 0) {
                bsd_close_socket(s);
                err = ERR_OBJECT_NOT_FOUND; goto fail_err;
            }
            sa.sin_addr = ip_be;
            if (bsd_connect(s, &sa, sizeof(sa)) != 0) {
                bsd_close_socket(s);
                err = ERR_OBJECT_NOT_FOUND; goto fail_err;
            }
        }
        fh->dev_kind = 5U;
        fh->sock_fd = s;
        goto ok_fs;
    }
    if (k68_strnicmp(name, "HTTP:", 5) == 0) {
        char url[224];
        const char *hp = name + 5;
        if (hp[0] == '/' && hp[1] == '/') hp += 2;
        k68_snprintf(url, sizeof(url), "http://%s", hp);
        uint32_t cap = 65536U;
        uint8_t *buf = (uint8_t *)exec_alloc_mem(cap, MEMF_PUBLIC | MEMF_CLEAR);
        if (!buf) { err = ERR_NO_FREE_STORE; goto fail_err; }
        uint32_t got_len = 0U;
        int status = 0;
        int hrc = net_http_get(url, (char *)buf, cap - 1U, &got_len, &status);
        if (hrc != 0 || got_len == 0U) {
            exec_free_mem(buf, cap);
            err = ERR_OBJECT_NOT_FOUND; goto fail_err;
        }
        fh->dev_kind = 6U;
        fh->spool_buf = buf;
        fh->spool_len = got_len;
        fh->spool_cap = cap;
        fh->size = got_len;
        goto ok_fs;
    }
    {
        static const struct { const char *pfx; uint8_t plen, kind, def_u; } k_ports[] = {
            { "USBPAR:", 7, 1, 0 }, { "PAR:",    4, 2, 0 }, { "PRT:",    4, 3, 0 },
            { "USBSER:", 7, 4, 0 }, { "SER:",    4, 5, 0 }, { "NETSER:", 7, 6, 0 },
        };
        for (int pi = 0; pi < 6; pi++) {
            if (k68_strnicmp(name, k_ports[pi].pfx, k_ports[pi].plen) != 0) continue;
            uint8_t k = k_ports[pi].kind;
            const char *opt = name + k_ports[pi].plen;
            BPTR r = 0;
            if (k <= 3) {
                int raw = (k68_strnicmp(opt, "RAW", 3) == 0);
                if (k != 3 || raw || k68_strnicmp(opt, "USB", 3) == 0) {
                    r = dos_open_redir_dev(fh, "usbparallel.device", (ULONG)raw, NULL);
                    if (r) return r;
                    if (k == 1) { err = ERR_DEVICE_NOT_MOUNTED; goto fail_err; }
                }
                fh->is_prt = (k == 3);
                fh->is_par = (k != 3);
            } else if (k == 6 || (k == 5 && (k68_strnicmp(opt, "TCP/", 4) == 0 || k68_strnicmp(opt, "NET/", 4) == 0))) {
                r = dos_open_redir_dev(fh, "netserial.device", 0U, (k == 6) ? opt : (opt + 4));
                if (r) return r;
                err = ERR_OBJECT_NOT_FOUND; goto fail_err;
            } else {
                if (k == 4 || k68_strnicmp(opt, "COM", 3) != 0) {
                    ULONG u = (k68_strnicmp(opt, "PRN", 3) == 0 || k68_strnicmp(opt, "PRT", 3) == 0 ||
                               k68_strnicmp(opt, "USBPRN", 6) == 0) ? 1U : 0U;
                    r = dos_open_redir_dev(fh, "usbserial.device", u, NULL);
                    if (r) return r;
                    if (k == 4) { err = ERR_DEVICE_NOT_MOUNTED; goto fail_err; }
                }
                fh->is_ser = 1;
            }
            goto ok_fs;
        }
    }
    if (k68_strnicmp(name, "AUX:", 4) == 0) {
        fh->is_aux = 1;
        goto ok_con;
    }
    if (k68_strnicmp(name, "SPEAK:", 6) == 0) {
        fh->is_speak = 1;
        fh->speak_pitch = 100;
        fh->speak_speed = 100;
        fh->speak_female = 0;
        fh->speak_direct = 0;
        const char *opt = name + 6;
        if (k68_strnicmp(opt, "OPT/", 4) == 0) opt += 4;
        while (*opt) {
            char c = *opt++;
            if (c == 'f' || c == 'F') fh->speak_female = 1;
            else if (c == 'm' || c == 'M') fh->speak_female = 0;
            else if (c == 'a' || c == 'A') fh->speak_direct = 1;
            else if (c == 'p' || c == 'P') {
                int v = 0;
                while (*opt >= '0' && *opt <= '9') { v = v * 10 + (*opt++ - '0'); }
                if (v >= 65 && v <= 320) fh->speak_pitch = (v * 100) / 110;
            } else if (c == 's' || c == 'S') {
                int v = 0;
                while (*opt >= '0' && *opt <= '9') { v = v * 10 + (*opt++ - '0'); }
                if (v >= 40 && v <= 400) fh->speak_speed = (v * 100) / 150;
            }
        }
        goto ok_fs;
    }
    {
        int ec = 0, er = 0, en = 0, ep = 0;
        uint64_t esz = 0;
        int eid = dos_ext_open(name, mode, &ec, &er, &en, &ep, &esz);
        if (eid == -3) { fh->in_use = 0; return 0; }
        if (eid == -2) {
            if (en) { fh->is_nil = 1; fh->fh_Port = NULL; fh->fh_Type = NULL; }
            else if (ec) { fh->is_console = 1; fh->is_raw = er; goto ok_con; }
            else if (ep) { fh->is_prt = 1; goto ok_fs; }
            dos_set_ioerr(0);
            return MKBADDR(fh);
        }
        if (eid >= 0) {
            fh->ext_id = eid + 1;
            fh->size = esz;
            fh->fh_Port = NULL;
            fh->fh_Type = (struct MsgPort *)dos_GetFileSysTask();
            return MKBADDR(fh);
        }
    }
    char px[192];
    resolve_dos_path(name, px, sizeof(px));
    k68_strncpy(fh->path, px, sizeof(fh->path) - 1);
    fs_stat_t st;
    int exists = (vfs_stat(px, &st) == 0);
    /* Lazy ENV: -> ENVARC: fallback */
    if (!exists && mode == MODE_OLDFILE && k68_strnicmp(name, "ENV:", 4) == 0) {
        char arc[192];
        k68_snprintf(arc, sizeof(arc), "/sys/Prefs/Env-Archive/%s", name + 4);
        fs_stat_t ast;
        if (vfs_stat(arc, &ast) == 0 && !(ast.mode & FS_MODE_IFDIR) && ast.size <= 65536U) {
            uint8_t *tmp = (uint8_t *)k68_malloc(ast.size ? ast.size : 1U);
            if (tmp) {
                uint32_t got_n = 0U;
                if (vfs_read_all(arc, tmp, ast.size, &got_n) == 0) {
                    /* Create parent directory under /ram/ENV/ if present */
                    char pdir[192];
                    k68_strncpy(pdir, px, sizeof(pdir) - 1);
                    char *sl = NULL;
                    for (char *q = pdir; *q; q++) if (*q == '/') sl = q;
                    if (sl && sl != pdir) { *sl = '\0'; (void)vfs_mkdir(pdir); }
                    (void)vfs_write_all(px, tmp, got_n);
                    exists = (vfs_stat(px, &st) == 0);
                }
                k68_free(tmp);
            }
        }
    }
    if (mode == MODE_OLDFILE) {
        if (!exists) { err = ERR_OBJECT_NOT_FOUND; goto fail_err; }
        if (st.mode & FS_MODE_IFDIR) { err = ERR_OBJECT_WRONG_TYPE; goto fail_err; }
        fh->size = st.size;
    } else if (mode == MODE_NEWFILE) {
        uint32_t wr = 0;
        if (exists) {
            if (vfs_truncate(px, 0) != 0) (void)vfs_write_all(px, "", 0);
        } else {
            if (vfs_write_at(px, 0, "", 0, &wr) != 0) { err = ERR_DIR_NOT_FOUND; goto fail_err; }
        }
        fh->size = 0;
        dos_notify_fire(px);
    } else {
        if (!exists) {
            uint32_t wr = 0;
            if (vfs_write_at(px, 0, "", 0, &wr) != 0) { err = ERR_DIR_NOT_FOUND; goto fail_err; }
            fh->size = 0;
        } else {
            fh->size = st.size;
        }
    }
ok_fs:
    fh->fh_Port = NULL;
    fh->fh_Type = (struct MsgPort *)dos_GetFileSysTask();
    dos_set_ioerr(0);
    return MKBADDR(fh);
ok_con:
    fh->fh_Port = (struct MsgPort *)(uintptr_t)0xFFFFFFFFUL;
    fh->fh_Type = (struct MsgPort *)dos_GetConsoleTask();
    dos_set_ioerr(0);
    return MKBADDR(fh);
fail_err:
    fh->in_use = 0;
    dos_set_ioerr(err);
    return 0;
}

BOOL dos_Close(BPTR fh_b) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh) { dos_set_ioerr(ERR_INVALID_LOCK); return FALSE; }
    if (fh->ext_id > 0) {
        dos_ext_close(fh->ext_id - 1);
        fh->ext_id = 0;
    } else if ((fh->is_pipe || fh->is_queue) && fh->pipe_id >= 0 && fh->pipe_id < DOS_MAX_PIPES) {
        dos_pipe_t *p = &g_pipes[fh->pipe_id];
        if (fh->mode == MODE_NEWFILE && p->writers > 0) p->writers--;
        else if (fh->mode == MODE_OLDFILE && p->readers > 0) p->readers--;
        else if (fh->mode == MODE_READWRITE) {
            if (p->writers > 0) p->writers--;
            if (p->readers > 0) p->readers--;
        }
        if (p->writers == 0 && p->readers == 0 && p->count == 0) {
            if (p->buf) exec_free_mem(p->buf, DOS_PIPE_CAP);
            k68_memset(p, 0, sizeof(*p));
        }
    } else if ((fh->is_prt || fh->is_par) && fh->spool_buf && fh->spool_len > 0) {
        char msg[128];
        (void)prn_write_job(NULL, fh->spool_buf, fh->spool_len, msg, sizeof(msg));
        exec_free_mem(fh->spool_buf, fh->spool_cap);
        fh->spool_buf = NULL; fh->spool_len = 0; fh->spool_cap = 0;
    } else if (fh->is_speak && fh->spool_buf && fh->spool_len > 0) {
        char ph[512];
        if (fh->speak_direct) {
            size_t nl = (fh->spool_len < sizeof(ph) - 1) ? fh->spool_len : (sizeof(ph) - 1);
            k68_memcpy(ph, fh->spool_buf, nl);
            ph[nl] = '\0';
        } else {
            (void)trans_Translate((const char *)fh->spool_buf, (LONG)fh->spool_len, ph, sizeof(ph));
        }
        /* Cap synthesis to 5.0 s (80000 samples @ 16 kHz) so normal sentences finish cleanly */
        int16_t *pcm = (int16_t *)k68_malloc(80000U * sizeof(int16_t));
        if (pcm) {
            ULONG n = narrator_synth_phonemes(ph, fh->speak_pitch ? fh->speak_pitch : 100,
                                              fh->speak_speed ? fh->speak_speed : 100,
                                              fh->speak_female ? TRUE : FALSE, pcm, 80000U);
            if (n > 0U) narrator_play_pcm16(pcm, n, NARRATOR_SAMPLE_RATE);
            k68_free(pcm);
        }
        kcon_printf("[SPEAK:] %s\n", ph);
        exec_free_mem(fh->spool_buf, fh->spool_cap);
        fh->spool_buf = NULL; fh->spool_len = 0; fh->spool_cap = 0;
    } else if (fh->dev_kind == 3U && fh->spool_buf && fh->spool_len > 0) {
        (void)sys_clip_write_ex((int)fh->clip_unit, 0, fh->spool_buf, fh->spool_len, 0U, "CLIP:");
    } else if (fh->dev_kind == 4U && fh->spool_buf && fh->spool_len > 0) {
        ULONG cap_s = 16000U;
        ULONG n_s = 0U;
        int16_t *pcm = (int16_t *)k68_malloc(cap_s * sizeof(int16_t));
        if (pcm) {
            ULONG step = (fh->aud_bits == 8U ? 1U : 2U) * (fh->aud_ch == 2U ? 2U : 1U);
            for (ULONG off = 0; off + step <= fh->spool_len && n_s < cap_s; off += step) {
                if (fh->aud_bits == 8U) {
                    pcm[n_s++] = (int16_t)(((int)fh->spool_buf[off] - 128) << 8);
                } else {
                    pcm[n_s++] = (int16_t)(((uint16_t)fh->spool_buf[off] << 8) | fh->spool_buf[off + 1]);
                }
            }
            if (n_s > 0U) narrator_play_pcm16(pcm, n_s, fh->aud_rate ? fh->aud_rate : NARRATOR_SAMPLE_RATE);
            k68_free(pcm);
        }
    } else if (fh->dev_kind == 5U && fh->sock_fd >= 0) {
        (void)bsd_close_socket(fh->sock_fd);
        fh->sock_fd = -1;
    } else if (fh->dev_kind == 7U && fh->dev_ior) {
        (void)dos_redir_io(fh, 8U, NULL, 0U);
        exec_close_device((struct IORequest *)fh->dev_ior);
        k68_free(fh->dev_ior);
        fh->dev_ior = NULL;
    }
    if (fh->spool_buf) {
        exec_free_mem(fh->spool_buf, fh->spool_cap);
        fh->spool_buf = NULL; fh->spool_cap = 0;
    }
    if (fh->owns_close) fh->in_use = 0;
    dos_set_ioerr(0);
    return TRUE;
}

LONG dos_Read(BPTR fh_b, APTR buf, LONG len) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh || !buf || len < 0) { dos_set_ioerr(ERR_OBJECT_WRONG_TYPE); return -1; }
    if (len == 0) return 0;
    if (fh->ext_id > 0) return dos_ext_read(fh->ext_id - 1, buf, len, &fh->pos, &fh->eof);
    if (fh->is_nil || fh->is_prt || fh->is_par || fh->is_speak || fh->dev_kind == 4U) { fh->eof = 1; return 0; }
    uint8_t *dst = (uint8_t *)buf;
    if (fh->dev_kind == 1U) { k68_memset(dst, 0, (size_t)len); dos_set_ioerr(0); return len; }
    if (fh->dev_kind == 2U) {
        for (LONG i = 0; i < len; i++) dst[i] = (uint8_t)(dos_rng_next() & 0xFFU);
        dos_set_ioerr(0); return len;
    }
    if (fh->dev_kind == 3U) {
        ULONG n = sys_clip_read((int)fh->clip_unit, (ULONG)fh->pos, dst, (ULONG)len);
        fh->pos += n;
        if (n == 0U) fh->eof = 1;
        dos_set_ioerr(0); return (LONG)n;
    }
    if (fh->dev_kind == 5U) {
        int r = bsd_recv(fh->sock_fd, dst, (uint32_t)len, 0);
        if (r <= 0) { fh->eof = 1; return (r < 0) ? -1 : 0; }
        dos_set_ioerr(0); return (LONG)r;
    }
    if (fh->dev_kind == 6U) {
        if (!fh->spool_buf || fh->pos >= fh->spool_len) { fh->eof = 1; return 0; }
        ULONG avail = fh->spool_len - (ULONG)fh->pos;
        ULONG take = ((ULONG)len < avail) ? (ULONG)len : avail;
        k68_memcpy(dst, fh->spool_buf + fh->pos, take);
        fh->pos += take;
        dos_set_ioerr(0); return (LONG)take;
    }
    if (fh->dev_kind == 7U && fh->dev_ior) {
        LONG got = dos_redir_io(fh, 2U, buf, (ULONG)len);
        if (got == 0) fh->eof = 1;
        return got;
    }
    LONG got = 0;
    if (fh->unget_ch >= 0) {
        dst[got++] = (uint8_t)fh->unget_ch;
        fh->unget_ch = -1;
        if (got == len) return got;
    }
    if ((fh->is_pipe || fh->is_queue) && fh->pipe_id >= 0 && fh->pipe_id < DOS_MAX_PIPES) {
        dos_pipe_t *p = &g_pipes[fh->pipe_id];
        while (got < len && p->count > 0) {
            dst[got++] = p->buf[p->rpos];
            p->rpos = (p->rpos + 1U) % DOS_PIPE_CAP;
            p->count--;
        }
        if (got == 0 && p->writers == 0) fh->eof = 1;
        dos_set_ioerr(0);
        return got;
    }
    if (fh->is_aux) {
        while (got < len) {
            int c = kcon_serial_try_getc();
            if (c < 0) break;
            if (!fh->is_raw && c == '\r') c = '\n';
            dst[got++] = (uint8_t)c;
            if (!fh->is_raw) {
                kcon_serial_putc_raw((char)c);
                if (c == '\n') break;
            }
        }
        dos_set_ioerr(0);
        return got;
    }
    if (fh->is_ser) {
        while (got < len) {
            int c = kcon_serial_try_getc();
            if (c < 0) break;
            dst[got++] = (uint8_t)c;
        }
        dos_set_ioerr(0);
        return got;
    }
    if (fh->is_console) {
        while (got < len) {
            int c = fh->is_raw ? kcon_try_getc() : kcon_getc();
            if (c < 0) break;
            dst[got++] = (uint8_t)c;
            if (!fh->is_raw && c == '\n') break;
        }
        return got;
    }
    uint32_t rd = 0;
    if (vfs_read_at(fh->path, fh->pos, dst + got, (uint32_t)(len - got), &rd) != 0) {
        dos_set_ioerr(ERR_READ_PROTECTED);
        return -1;
    }
    fh->pos += rd;
    got += (LONG)rd;
    if (got == 0) fh->eof = 1;
    dos_set_ioerr(0);
    return got;
}

LONG dos_Write(BPTR fh_b, CONST_APTR buf, LONG len) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh || !buf || len < 0) { dos_set_ioerr(ERR_OBJECT_WRONG_TYPE); return -1; }
    if (len == 0) return 0;
    if (fh->ext_id > 0) return dos_ext_write(fh->ext_id - 1, buf, len, &fh->pos);
    if (fh->is_nil || fh->dev_kind == 1U) return len;
    const uint8_t *src = (const uint8_t *)buf;
    if (fh->dev_kind == 2U) {
        for (LONG i = 0; i < len; i++) g_dos_rng_state = (g_dos_rng_state * 16777619U) ^ src[i];
        dos_set_ioerr(0); return len;
    }
    if (fh->dev_kind == 3U || fh->dev_kind == 4U) {
        if (fh->dev_kind == 4U && fh->spool_len >= 32768U) return len;
        dos_spool_append(fh, src, len);
        dos_set_ioerr(0); return len;
    }
    if (fh->dev_kind == 5U) {
        int s = bsd_send(fh->sock_fd, src, (uint32_t)len, 0);
        return (s < 0) ? -1 : (LONG)s;
    }
    if (fh->dev_kind == 6U) { dos_set_ioerr(ERR_FILE_PROTECTED); return -1; }
    if (fh->dev_kind == 7U && fh->dev_ior) {
        return dos_redir_io(fh, 3U, (APTR)src, (ULONG)len);
    }
    if ((fh->is_pipe || fh->is_queue) && fh->pipe_id >= 0 && fh->pipe_id < DOS_MAX_PIPES) {
        dos_pipe_t *p = &g_pipes[fh->pipe_id];
        LONG wr = 0;
        while (wr < len && p->count < DOS_PIPE_CAP) {
            p->buf[p->wpos] = src[wr++];
            p->wpos = (p->wpos + 1U) % DOS_PIPE_CAP;
            p->count++;
        }
        dos_set_ioerr(0);
        return wr;
    }
    if (fh->is_prt || fh->is_par || fh->is_speak) {
        dos_spool_append(fh, src, len);
        dos_set_ioerr(0);
        return len;
    }
    if (fh->is_aux) {
        for (LONG i = 0; i < len; i++) {
            if (!fh->is_raw && src[i] == '\n') kcon_serial_putc_raw('\r');
            kcon_serial_putc_raw((char)src[i]);
        }
        dos_set_ioerr(0);
        return len;
    }
    if (fh->is_ser) {
        for (LONG i = 0; i < len; i++) kcon_serial_putc_raw((char)src[i]);
        dos_set_ioerr(0);
        return len;
    }
    if (fh->is_console) {
        for (LONG i = 0; i < len; i++) kcon_putc((char)src[i]);
        return len;
    }
    uint32_t wr = 0;
    if (vfs_write_at(fh->path, fh->pos, src, (uint32_t)len, &wr) != 0) {
        dos_set_ioerr(ERR_DISK_FULL);
        return -1;
    }
    fh->pos += wr;
    if (fh->pos > fh->size) fh->size = fh->pos;
    dos_set_ioerr(0);
    return (LONG)wr;
}

LONG dos_Seek(BPTR fh_b, LONG pos, LONG mode) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh) { dos_set_ioerr(ERR_INVALID_LOCK); return -1; }
    if (fh->ext_id > 0) return dos_ext_seek(fh->ext_id - 1, pos, mode, &fh->pos, fh->size);
    if (fh->is_console || fh->is_nil || fh->is_pipe || fh->is_queue ||
        fh->is_ser || fh->is_aux || fh->is_prt || fh->is_par || fh->is_speak ||
        (fh->dev_kind >= 1U && fh->dev_kind <= 5U) || fh->dev_kind == 7U) return 0;
    LONG old = (LONG)fh->pos;
    int64_t np = old;
    if (mode == OFFSET_BEGINNING) np = pos;
    else if (mode == OFFSET_CURRENT) np = (int64_t)fh->pos + pos;
    else if (mode == OFFSET_END) np = (int64_t)fh->size + pos;
    if (np < 0) np = 0;
    if ((uint64_t)np > fh->size) np = (LONG)fh->size;
    fh->pos = (uint64_t)np;
    fh->unget_ch = -1;
    fh->eof = 0;
    dos_set_ioerr(0);
    return old;
}

BPTR dos_Input(void)  { if (!g_fhs) dos_lib_init(); return g_stdin_fh; }
BPTR dos_Output(void) { if (!g_fhs) dos_lib_init(); return g_stdout_fh; }
BPTR dos_SelectInput(BPTR fh)  { BPTR o = dos_Input();  g_stdin_fh = fh; return o; }
BPTR dos_SelectOutput(BPTR fh) { BPTR o = dos_Output(); g_stdout_fh = fh; return o; }

LONG dos_FGetC(BPTR fh_b) {
    unsigned char c = 0;
    LONG r = dos_Read(fh_b, &c, 1);
    return (r == 1) ? (LONG)c : -1;
}
LONG dos_FPutC(BPTR fh_b, LONG c) {
    unsigned char b = (unsigned char)c;
    return (dos_Write(fh_b, &b, 1) == 1) ? (LONG)b : -1;
}
LONG dos_UnGetC(BPTR fh_b, LONG c) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh) return 0;
    if (c == -1) {
        if (fh->pos > 0) fh->pos--;
        return 1;
    }
    fh->unget_ch = c & 0xFF;
    return 1;
}
LONG dos_FRead(BPTR fh_b, APTR buf, ULONG blocklen, ULONG blocks) {
    if (!blocklen || !blocks) return 0;
    LONG got = dos_Read(fh_b, buf, (LONG)(blocklen * blocks));
    return (got > 0) ? (got / (LONG)blocklen) : got;
}
LONG dos_FWrite(BPTR fh_b, CONST_APTR buf, ULONG blocklen, ULONG blocks) {
    if (!blocklen || !blocks) return 0;
    LONG wr = dos_Write(fh_b, buf, (LONG)(blocklen * blocks));
    return (wr > 0) ? (wr / (LONG)blocklen) : wr;
}
STRPTR dos_FGets(BPTR fh_b, STRPTR buf, ULONG buflen) {
    if (!buf || buflen < 2) return NULL;
    ULONG i = 0;
    while (i + 1 < buflen) {
        LONG c = dos_FGetC(fh_b);
        if (c < 0) break;
        buf[i++] = (char)c;
        if (c == '\n') break;
    }
    if (i == 0) return NULL;
    buf[i] = '\0';
    return buf;
}
LONG dos_FPuts(BPTR fh_b, const char *str) {
    if (!str) return 0;
    LONG len = (LONG)k68_strlen(str);
    return (dos_Write(fh_b, str, len) == len) ? 0 : -1;
}
BOOL dos_Flush(BPTR fh_b) { (void)fh_b; (void)vfs_sync_all(); return TRUE; }
LONG dos_WriteChars(const char *buf, ULONG len) { return dos_Write(dos_Output(), buf, (LONG)len); }
LONG dos_PutStr(const char *str) { return dos_FPuts(dos_Output(), str); }

/* RawDoFmt-style formatter for Amiga VPrintf/VFPrintf:
 * Per AmigaOS dos.library / exec.library RawDoFmt ABI, %d/%i/%u/%x/%X/%c consume
 * 16-bit big-endian WORDs unless 'l' is specified; %s/%b/%p and %l* consume 32-bit LONGs. */
static void fmt_dos_argarray(char *out, size_t out_sz, const char *fmt, const uint32_t *args) {
    size_t pos = 0;
    const uint8_t *ds = (const uint8_t *)args;
    for (const char *p = fmt ? fmt : ""; *p && pos + 1 < out_sz; ) {
        if (*p != '%') { out[pos++] = *p++; continue; }
        p++;
        if (*p == '%') { out[pos++] = '%'; p++; continue; }
        char pad = ' ';
        int left_align = 0, width = 0, prec = -1, is_long = 0;
        if (*p == '-') { left_align = 1; p++; }
        if (*p == '0' && !left_align) { pad = '0'; p++; }
        while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); p++; }
        if (*p == '.') {
            p++;
            prec = 0;
            while (*p >= '0' && *p <= '9') { prec = prec * 10 + (*p - '0'); p++; }
        }
        if (*p == 'l') { is_long = 1; p++; }
        char spec = *p ? *p++ : '\0';
        char tmp[64];
        tmp[0] = '\0';
        if (spec == 's' || spec == 'b') {
            uint32_t ptr = ds ? fs_rd32be(ds) : 0;
            if (ds) ds += 4;
            const char *s = "";
            int slen = 0;
            if (spec == 'b') {
                if (ptr) {
                    const uint8_t *b = (const uint8_t *)((uintptr_t)ptr << 2);
                    slen = (int)b[0];
                    s = (const char *)(b + 1);
                }
            } else {
                s = ptr ? (const char *)(uintptr_t)ptr : "(null)";
                while (s[slen]) slen++;
            }
            if (prec >= 0 && prec < slen) slen = prec;
            if (!left_align) {
                for (int i = slen; i < width && pos + 1 < out_sz; i++) out[pos++] = ' ';
            }
            for (int i = 0; i < slen && pos + 1 < out_sz; i++) out[pos++] = s[i];
            if (left_align) {
                for (int i = slen; i < width && pos + 1 < out_sz; i++) out[pos++] = ' ';
            }
            continue;
        } else if (spec == 'p') {
            uint32_t v = ds ? fs_rd32be(ds) : 0;
            if (ds) ds += 4;
            k68_snprintf(tmp, sizeof(tmp), "%x", v);
        } else if (spec == 'c') {
            uint32_t cv = 0;
            if (ds) {
                if (is_long) { cv = fs_rd32be(ds); ds += 4; }
                else { cv = (uint32_t)fs_rd16be(ds); ds += 2; }
            }
            tmp[0] = (char)(cv & 0xFFU); tmp[1] = '\0';
        } else if (spec == 'd' || spec == 'i' || spec == 'u' || spec == 'x' || spec == 'X') {
            uint32_t v = 0;
            if (ds) {
                if (is_long) { v = fs_rd32be(ds); ds += 4; }
                else {
                    uint16_t w = fs_rd16be(ds); ds += 2;
                    v = (spec == 'd' || spec == 'i') ? (uint32_t)(int32_t)(int16_t)w : (uint32_t)w;
                }
            }
            if (spec == 'd' || spec == 'i') k68_snprintf(tmp, sizeof(tmp), "%d", (int32_t)v);
            else if (spec == 'u') k68_snprintf(tmp, sizeof(tmp), "%u", v);
            else k68_snprintf(tmp, sizeof(tmp), (spec == 'X') ? "%X" : "%x", v);
            int tl0 = (int)k68_strlen(tmp);
            if (prec > 0 && tl0 < prec) {
                int nz = prec - tl0;
                if (nz > (int)sizeof(tmp) - tl0 - 1) nz = (int)sizeof(tmp) - tl0 - 1;
                if (nz > 0) {
                    for (int i = tl0; i >= 0; i--) tmp[i + nz] = tmp[i];
                    for (int i = 0; i < nz; i++) tmp[i] = '0';
                }
            }
        }
        int tl = (int)k68_strlen(tmp);
        if (!left_align) {
            for (int i = tl; i < width && pos + 1 < out_sz; i++) out[pos++] = pad;
        }
        for (int i = 0; i < tl && pos + 1 < out_sz; i++) out[pos++] = tmp[i];
        if (left_align) {
            for (int i = tl; i < width && pos + 1 < out_sz; i++) out[pos++] = ' ';
        }
    }
    out[pos] = '\0';
}

LONG dos_VFPrintf(BPTR fh_b, const char *fmt, const uint32_t *argarray) {
    char buf[512];
    fmt_dos_argarray(buf, sizeof(buf), fmt, argarray);
    return dos_Write(fh_b, buf, (LONG)k68_strlen(buf));
}
LONG dos_VPrintf(const char *fmt, const uint32_t *argarray) {
    return dos_VFPrintf(dos_Output(), fmt, argarray);
}

/* ==================== Locks & Filesystem ==================== */
static BPTR dos_volume_bptr_for_path(const char *px);

BPTR dos_Lock(const char *name, LONG mode) {
    if (!g_locks) dos_lib_init();
    int vdir_kind = dos_ext_is_vdir_path(name);
    char px[192];
    fs_stat_t st;
    if (vdir_kind) {
        k68_strncpy(px, (vdir_kind == 1) ? "ROOT:" : ((vdir_kind == 2) ? "PROC:" : name), sizeof(px) - 1);
        px[sizeof(px) - 1] = '\0';
        k68_memset(&st, 0, sizeof(st));
        st.mode = FS_MODE_IFDIR | 0555U;
        st.ino = (vdir_kind == 1) ? 0x726F6F74U : ((vdir_kind == 2) ? 0x70726F63U : 0x61726368U);
    } else {
        const char *target = name;
        char rvol[192];
        if (name && k68_strnicmp(name, "ROOT:", 5) == 0 && name[5] != '\0') {
            const char *s = name + 5;
            while (*s == '/') s++;
            const char *sl = k68_strchr(s, '/');
            if (sl) {
                size_t vl = (size_t)(sl - s);
                if (vl > 0 && vl + 1 < sizeof(rvol)) {
                    k68_memcpy(rvol, s, vl);
                    rvol[vl] = ':';
                    k68_strncpy(rvol + vl + 1, sl + 1, sizeof(rvol) - vl - 2);
                    rvol[sizeof(rvol) - 1] = '\0';
                    target = rvol;
                }
            } else if (*s) {
                k68_snprintf(rvol, sizeof(rvol), "%s:", s);
                target = rvol;
            }
        }
        resolve_dos_path(target, px, sizeof(px));
        if (vfs_stat(px, &st) != 0) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return 0; }
    }
    for (int i = 0; i < DOS_MAX_LOCKS; i++) {
        if (!g_locks[i].in_use) {
            dos_lock_t *lk = &g_locks[i];
            k68_memset(lk, 0, sizeof(*lk));
            lk->magic = 0x444C4B31U;
            lk->in_use = 1;
            lk->is_root = vdir_kind;
            lk->mode = mode;
            extern APTR dos_GetFileSysTask(void);
            lk->fl_Key = (LONG)(st.ino ? st.ino : (uint32_t)(i + 1));
            lk->fl_Access = mode;
            lk->fl_Task = (struct MsgPort *)dos_GetFileSysTask();
            lk->fl_Volume = vdir_kind ? 0 : dos_volume_bptr_for_path(px);
            k68_strncpy(lk->path, px, sizeof(lk->path) - 1);
            dos_set_ioerr(0);
            return MKBADDR(lk);
        }
    }
    dos_set_ioerr(ERR_NO_FREE_STORE);
    return 0;
}

void dos_UnLock(BPTR lock_b) {
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (!lk) return;
    if (lk->entries) { k68_free(lk->entries); lk->entries = NULL; }
    lk->in_use = 0;
}

BPTR dos_DupLock(BPTR lock_b) {
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (!lk) return 0;
    return dos_Lock(lk->path, lk->mode);
}

LONG dos_SameLock(BPTR l1, BPTR l2) {
    dos_lock_t *a = lock_from_bptr(l1);
    dos_lock_t *b = lock_from_bptr(l2);
    if (!a || !b) return -1;
    return (k68_stricmp(a->path, b->path) == 0) ? 0 : 1; /* LOCK_SAME=0, LOCK_DIFFERENT=1 */
}

BPTR dos_ParentDir(BPTR lock_b) {
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (!lk) return 0;
    if (k68_strcmp(lk->path, "/") == 0) return 0;
    char p[192];
    k68_strncpy(p, lk->path, sizeof(p) - 1);
    p[sizeof(p) - 1] = '\0';
    size_t l = k68_strlen(p);
    while (l > 1 && p[l - 1] == '/') p[--l] = '\0';
    char *sl = NULL;
    for (char *s = p; *s; s++) if (*s == '/') sl = s;
    if (!sl || sl == p) return dos_Lock("/", ACCESS_READ);
    *sl = '\0';
    return dos_Lock(p, ACCESS_READ);
}

BOOL dos_NameFromLock(BPTR lock_b, STRPTR buf, LONG len) {
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (!lk || !buf || len <= 1) { dos_set_ioerr(ERR_INVALID_LOCK); return FALSE; }
    dos_posix_to_amiga(lk->path, buf, (size_t)len);
    dos_set_ioerr(0);
    return TRUE;
}

static void fill_fib_from_stat(uint8_t *fib, const char *name, const fs_stat_t *st, uint32_t disk_key) {
    k68_memset(fib, 0, 260);
    uint32_t is_dir = (st->mode & FS_MODE_IFDIR) != 0;
    fs_wr32be(fib + 0, disk_key);
    fs_wr32be(fib + 4, is_dir ? 2U : 0xFFFFFFFDU); /* +2 dir, -3 file */
    size_t nl = k68_strlen(name);
    if (nl > 106) nl = 106;
    k68_memcpy(fib + 8, name, nl);
    fib[8 + nl] = '\0';
    fs_wr32be(fib + 116, st->amiga_prot);
    fs_wr32be(fib + 120, is_dir ? 2U : 0xFFFFFFFDU);
    fs_wr32be(fib + 124, (uint32_t)st->size);
    fs_wr32be(fib + 128, (uint32_t)((st->size + 511U) / 512U));
    /* DateStamp (days since 1978-01-01, minutes, ticks) */
    uint32_t am = (st->mtime > 252460800U) ? (uint32_t)(st->mtime - 252460800U) : 0U;
    fs_wr32be(fib + 132, am / 86400U);
    fs_wr32be(fib + 136, (am % 86400U) / 60U);
    fs_wr32be(fib + 140, (am % 60U) * 50U);
    if (st->comment[0]) {
        size_t cl = k68_strlen(st->comment);
        if (cl > 78) cl = 78;
        k68_memcpy(fib + 144, st->comment, cl);
    }
}

BOOL dos_Examine(BPTR lock_b, APTR fib_p) {
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (!lk || !fib_p) { dos_set_ioerr(ERR_INVALID_LOCK); return FALSE; }
    fs_stat_t st;
    if (lk->is_root) {
        const char *vn = (lk->is_root == 1) ? "ROOT" : ((lk->is_root == 2) ? "PROC" : "ARC");
        uint32_t vino = (lk->is_root == 1) ? 0x726F6F74U : ((lk->is_root == 2) ? 0x70726F63U : 0x61726368U);
        k68_memset(&st, 0, sizeof(st));
        st.mode = FS_MODE_IFDIR | 0555U;
        st.ino = vino;
        fill_fib_from_stat((uint8_t *)fib_p, vn, &st, vino);
        if (lk->entries) { k68_free(lk->entries); lk->entries = NULL; }
        lk->ent_count = 0; lk->ent_idx = 0;
        fs_dirent_t *ents = (fs_dirent_t *)k68_malloc(sizeof(fs_dirent_t) * 512);
        if (ents) {
            int n = dos_ext_vdir_fill_entries(lk->path, ents, 512);
            if (n > 0) { lk->entries = ents; lk->ent_count = n; }
            else k68_free(ents);
        }
        dos_set_ioerr(0);
        return TRUE;
    }
    if (vfs_stat(lk->path, &st) != 0) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return FALSE; }
    const char *base = lk->path;
    for (const char *s = lk->path; *s; s++) if (*s == '/' && s[1]) base = s + 1;
    fill_fib_from_stat((uint8_t *)fib_p, base[0] ? base : "SYS", &st, (uint32_t)st.ino);
    if (lk->entries) { k68_free(lk->entries); lk->entries = NULL; }
    lk->ent_count = 0; lk->ent_idx = 0;
    if (st.mode & FS_MODE_IFDIR) {
        fs_dirent_t *ents = (fs_dirent_t *)k68_malloc(sizeof(fs_dirent_t) * 512);
        if (ents) {
            int n = vfs_readdir(lk->path, ents, 512);
            if (n > 0) { lk->entries = ents; lk->ent_count = n; }
            else k68_free(ents);
        }
    }
    dos_set_ioerr(0);
    return TRUE;
}

BOOL dos_ExNext(BPTR lock_b, APTR fib_p) {
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (!lk || !fib_p) { dos_set_ioerr(ERR_INVALID_LOCK); return FALSE; }
    if (!lk->entries || lk->ent_idx >= lk->ent_count) {
        dos_set_ioerr(ERR_NO_MORE_ENTRIES);
        return FALSE;
    }
    fs_dirent_t *e = &lk->entries[lk->ent_idx++];
    fs_stat_t st;
    k68_memset(&st, 0, sizeof(st));
    if (lk->is_root) {
        st.mode = e->is_dir ? (FS_MODE_IFDIR | 0555U) : (FS_MODE_IFREG | 0444U);
        st.size = e->size;
        st.ino = e->ino;
        fill_fib_from_stat((uint8_t *)fib_p, e->name, &st, e->ino);
        dos_set_ioerr(0);
        return TRUE;
    }
    char full[256];
    k68_strcpy(full, lk->path);
    size_t pl = k68_strlen(full);
    if (pl > 0 && full[pl - 1] != '/' && pl + 1 < sizeof(full)) { full[pl++] = '/'; full[pl] = '\0'; }
    if (pl + k68_strlen(e->name) < sizeof(full)) k68_strcpy(full + pl, e->name);
    if (vfs_stat(full, &st) != 0) {
        st.mode = e->is_dir ? (FS_MODE_IFDIR | 0755U) : (e->is_symlink ? (FS_MODE_IFLNK | 0777U) : (FS_MODE_IFREG | 0644U));
        st.size = e->size;
        st.ino  = e->ino;
    }
    fill_fib_from_stat((uint8_t *)fib_p, e->name, &st, e->ino);
    dos_set_ioerr(0);
    return TRUE;
}

BOOL dos_ExamineFH(BPTR fh_b, APTR fib_p) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh || !fib_p || fh->is_console || fh->is_nil) { dos_set_ioerr(ERR_OBJECT_WRONG_TYPE); return FALSE; }
    fs_stat_t st;
    if (vfs_stat(fh->path, &st) != 0) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return FALSE; }
    const char *base = fh->path;
    for (const char *s = fh->path; *s; s++) if (*s == '/' && s[1]) base = s + 1;
    fill_fib_from_stat((uint8_t *)fib_p, base, &st, (uint32_t)st.ino);
    dos_set_ioerr(0);
    return TRUE;
}

LONG dos_DeleteFile(const char *name) {
    char px[192]; resolve_dos_path(name, px, sizeof(px));
    fs_stat_t st;
    if (vfs_stat(px, &st) != 0) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return FALSE; }
    int rc = (st.mode & FS_MODE_IFDIR) ? vfs_rmdir(px) : vfs_unlink(px);
    if (rc != 0) { dos_set_ioerr(ERR_DELETE_PROTECTED); return FALSE; }
    dos_notify_fire(px);
    dos_set_ioerr(0);
    return TRUE;
}

LONG dos_Rename(const char *oldname, const char *newname) {
    char a[192], b[192];
    resolve_dos_path(oldname, a, sizeof(a));
    resolve_dos_path(newname, b, sizeof(b));
    if (vfs_rename(a, b) != 0) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return FALSE; }
    dos_set_ioerr(0);
    return TRUE;
}

BPTR dos_CreateDir(const char *name) {
    char px[192]; resolve_dos_path(name, px, sizeof(px));
    if (vfs_mkdir(px) != 0) { dos_set_ioerr(ERR_OBJECT_EXISTS); return 0; }
    return dos_Lock(px, ACCESS_READ);
}

static struct Process *dos_current_proc(void);

BPTR dos_CurrentDir(BPTR lock_b) {
    struct Process *pr = dos_current_proc();
    BPTR old = 0;
    if (pr && pr->pr_CurrentDir) {
        dos_lock_t *olk = lock_from_bptr(pr->pr_CurrentDir);
        char cur_px[192];
        resolve_dos_path(g_cwd, cur_px, sizeof(cur_px));
        if (olk && k68_stricmp(olk->path, cur_px) == 0) {
            old = pr->pr_CurrentDir;
        }
    }
    if (!old) {
        old = dos_Lock(g_cwd, ACCESS_READ);
    }
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (lk) {
        dos_posix_to_amiga(lk->path, g_cwd, sizeof(g_cwd));
        if (pr) pr->pr_CurrentDir = lock_b;
    }
    return old;
}

BOOL dos_SetProtection(const char *name, LONG prot) {
    char px[192]; resolve_dos_path(name, px, sizeof(px));
    if (vfs_set_prot(px, (uint32_t)prot) != 0) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return FALSE; }
    dos_set_ioerr(0); return TRUE;
}

BOOL dos_SetComment(const char *name, const char *comment) {
    char px[192]; resolve_dos_path(name, px, sizeof(px));
    if (vfs_set_comment(px, comment ? comment : "") != 0) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return FALSE; }
    dos_set_ioerr(0); return TRUE;
}

BOOL dos_SetFileDate(const char *name, const ULONG *ds) {
    if (!ds) return FALSE;
    char px[192]; resolve_dos_path(name, px, sizeof(px));
    uint64_t mtime = 252460800ULL + (uint64_t)ds[0] * 86400ULL + (uint64_t)ds[1] * 60ULL + (uint64_t)(ds[2] / 50U);
    if (vfs_set_mtime(px, mtime) != 0) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return FALSE; }
    dos_set_ioerr(0); return TRUE;
}

BOOL dos_Info(BPTR lock_b, APTR info_data) {
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (!lk || !info_data) { dos_set_ioerr(ERR_INVALID_LOCK); return FALSE; }
    uint64_t tot = 64ULL * 1024ULL * 1024ULL, fr = 32ULL * 1024ULL * 1024ULL;
    (void)vfs_statfs(lk->path, &tot, &fr);
    uint8_t *id = (uint8_t *)info_data;
    k68_memset(id, 0, 36);
    uint32_t blks = (uint32_t)(tot / 512ULL);
    uint32_t used = (uint32_t)((tot >= fr ? tot - fr : 0) / 512ULL);
    fs_wr32be(id + 8,  2U);          /* ID_VALIDATED */
    fs_wr32be(id + 12, blks);        /* id_NumBlocks */
    fs_wr32be(id + 16, used);        /* id_NumBlocksUsed */
    fs_wr32be(id + 20, 512U);        /* id_BytesPerBlock */
    fs_wr32be(id + 24, 0x50465303U); /* 'PFS\3' */
    dos_set_ioerr(0);
    return TRUE;
}

BOOL dos_GetCurrentDirName(STRPTR buf, LONG len) {
    if (!buf || len <= 1) return FALSE;
    dos_posix_to_amiga(g_cwd, buf, (size_t)len);
    return TRUE;
}

/* ==================== Errors & Fault ==================== */
static const char *dos_err_text(LONG code) {
    switch (code) {
        case 0:                        return "no error";
        case ERR_NO_FREE_STORE:        return "not enough memory available";
        case ERR_BAD_TEMPLATE:         return "bad template";
        case ERR_BAD_NUMBER:           return "bad number";
        case ERR_REQUIRED_ARG_MISSING: return "required argument missing";
        case ERR_KEY_NEEDS_ARG:        return "value after keyword missing";
        case ERR_TOO_MANY_ARGS:        return "wrong number of arguments";
        case ERR_UNMATCHED_QUOTES:     return "unmatched quotes";
        case ERR_LINE_TOO_LONG:        return "argument line invalid or too long";
        case ERR_OBJECT_IN_USE:        return "object is in use";
        case ERR_OBJECT_EXISTS:        return "object already exists";
        case ERR_DIR_NOT_FOUND:        return "directory not found";
        case ERR_OBJECT_NOT_FOUND:     return "object not found";
        case ERR_BAD_STREAM_NAME:      return "invalid stream component name";
        case ERR_OBJECT_TOO_LARGE:     return "object too large";
        case ERR_ACTION_NOT_KNOWN:     return "packet request type unknown";
        case ERR_INVALID_COMPONENT:    return "invalid component name";
        case ERR_INVALID_LOCK:         return "invalid lock";
        case ERR_OBJECT_WRONG_TYPE:    return "object is not of required type";
        case ERR_DISK_FULL:            return "disk is full";
        case ERR_DELETE_PROTECTED:     return "object is protected from deletion";
        case ERR_FILE_PROTECTED:       return "file is write protected";
        case ERR_READ_PROTECTED:       return "file is read protected";
        case ERR_NO_MORE_ENTRIES:      return "no more entries in directory";
        case ERR_BUFFER_OVERFLOW:      return "buffer overflow";
        default:                       return "unknown DOS error";
    }
}

LONG dos_Fault(LONG code, const char *hdr, STRPTR buf, LONG len) {
    if (!buf || len <= 1) return 0;
    const char *msg = dos_err_text(code);
    if (hdr && hdr[0]) k68_snprintf(buf, (size_t)len, "%s: %s", hdr, msg);
    else k68_snprintf(buf, (size_t)len, "%s", msg);
    return (LONG)k68_strlen(buf);
}

BOOL dos_PrintFault(LONG code, const char *hdr) {
    char buf[160];
    dos_Fault(code, hdr, buf, sizeof(buf));
    dos_PutStr(buf);
    dos_PutStr("\n");
    return TRUE;
}

/* ==================== Dates & Time ==================== */
ULONG *dos_DateStamp(ULONG *ds) {
    if (!ds) return NULL;
    uint32_t unix_s = k68_rtc_now_sec();
    uint32_t am = (unix_s > 252460800U) ? (unix_s - 252460800U) : 0U;
    ds[0] = am / 86400U;
    ds[1] = (am % 86400U) / 60U;
    ds[2] = (am % 60U) * 50U;
    return ds;
}

LONG dos_CompareDates(const ULONG *d1, const ULONG *d2) {
    if (!d1 || !d2) return 0;
    for (int i = 0; i < 3; i++) {
        if (d1[i] < d2[i]) return 1;  /* Amiga spec: <0 if d1 newer than d2, >0 if d1 older */
        if (d1[i] > d2[i]) return -1;
    }
    return 0;
}

BOOL dos_DateToStr(APTR dt_ptr) {
    if (!dt_ptr) return FALSE;
    uint8_t *dt = (uint8_t *)dt_ptr;
    uint32_t days = fs_rd32be(dt + 0);
    uint32_t mins = fs_rd32be(dt + 4);
    uint32_t tick = fs_rd32be(dt + 8);
    char *sday  = (char *)(uintptr_t)fs_rd32be(dt + 14);
    char *sdate = (char *)(uintptr_t)fs_rd32be(dt + 18);
    char *stime = (char *)(uintptr_t)fs_rd32be(dt + 22);
    static const char *const wdays[7] = { "Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday" };
    static const char *const mons[12] = { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
    struct ClockData cd;
    Amiga2Date(days * 86400U + mins * 60U + (tick / 50U), &cd);
    if (sday)  k68_strcpy(sday, wdays[cd.wday % 7]);
    if (sdate) k68_snprintf(sdate, 16, "%02u-%s-%02u", (unsigned)cd.mday, mons[(cd.month - 1) % 12], (unsigned)(cd.year % 100));
    if (stime) k68_snprintf(stime, 16, "%02u:%02u:%02u", (unsigned)cd.hour, (unsigned)cd.min, (unsigned)cd.sec);
    return TRUE;
}

BOOL dos_StrToDate(APTR dt_ptr) {
    if (!dt_ptr) return FALSE;
    uint8_t *dt = (uint8_t *)dt_ptr;
    const char *sdate = (const char *)(uintptr_t)fs_rd32be(dt + 18);
    if (!sdate) return FALSE;
    struct ClockData cd;
    k68_memset(&cd, 0, sizeof(cd));
    cd.year = 2026; cd.month = 1; cd.mday = 1;
    if (k68_strlen(sdate) >= 10 && sdate[4] == '-') {
        cd.year  = (UWORD)k68_atoi(sdate);
        cd.month = (UWORD)k68_atoi(sdate + 5);
        cd.mday  = (UWORD)k68_atoi(sdate + 8);
    }
    ULONG am = Date2Amiga(&cd);
    fs_wr32be(dt + 0, am / 86400U);
    fs_wr32be(dt + 4, (am % 86400U) / 60U);
    fs_wr32be(dt + 8, (am % 60U) * 50U);
    return TRUE;
}

void dos_Delay(ULONG ticks) {
    exec_delay_ms(ticks * 20U);
}

/* ==================== Path & Number Helpers ==================== */
STRPTR dos_FilePart(const char *path) {
    if (!path) return (STRPTR)"";
    const char *p = path;
    for (const char *s = path; *s; s++) {
        if (*s == '/' || *s == ':') p = s + 1;
    }
    return (STRPTR)p;
}

STRPTR dos_PathPart(const char *path) {
    if (!path) return (STRPTR)"";
    const char *last = NULL;
    const char *colon = NULL;
    for (const char *s = path; *s; s++) {
        if (*s == ':') colon = s + 1;
        else if (*s == '/') last = s;
    }
    if (last && (!colon || last >= colon)) return (STRPTR)last;
    if (colon) return (STRPTR)colon;
    return (STRPTR)path;
}

BOOL dos_AddPart(STRPTR dirname, const char *filename, ULONG size) {
    if (!dirname || !filename || size == 0) return FALSE;
    if (k68_strchr(filename, ':')) {
        k68_strncpy(dirname, filename, size - 1);
        dirname[size - 1] = '\0';
        return TRUE;
    }
    size_t dl = k68_strlen(dirname);
    size_t fl = k68_strlen(filename);
    int need_slash = (dl > 0 && dirname[dl - 1] != '/' && dirname[dl - 1] != ':' && fl > 0);
    if (dl + (size_t)need_slash + fl + 1 > size) { dos_set_ioerr(ERR_BUFFER_OVERFLOW); return FALSE; }
    if (need_slash) { dirname[dl++] = '/'; dirname[dl] = '\0'; }
    k68_strcpy(dirname + dl, filename);
    return TRUE;
}

LONG dos_SplitName(const char *name, UBYTE separator, STRPTR buf, WORD oldpos, LONG size) {
    if (!name || !buf || size <= 1) return -1;
    int len = (int)k68_strlen(name);
    if (oldpos >= len) return -1;
    const char *s = name + oldpos;
    int i = 0;
    while (*s && (UBYTE)*s != separator) {
        if (i + 1 < size) buf[i++] = *s;
        s++;
    }
    buf[i] = '\0';
    return (*s == (char)separator) ? (LONG)(s - name + 1) : -1;
}

LONG dos_StrToLong(const char *str, LONG *val) {
    if (!str || !val) return -1;
    char *end = NULL;
    long v = k68_strtol(str, &end, 10);
    if (!end || end == str) return -1;
    *val = (LONG)v;
    return (LONG)(end - str);
}

/* ==================== AmigaDOS Wildcard Engine ====================
 * Internal tokenized pattern encoding:
 *   0x01 = any single char (?)
 *   0x02 = any sequence (#? / *)
 *   0x03 <len> <literal...> = literal segment (or just literal byte)
 * Direct recursive matcher handles full AmigaDOS grammar cleanly with zero dynamic alloc:
 *   #, #?, ?, *, (a|b|c), ~(...), [a-z], 'escape, %
 */
static int dos_ch_eq(char a, char b, BOOL nocase) {
    if (!nocase) return a == b;
    if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
    if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
    return a == b;
}

LONG dos_parse_pattern(const char *pat, char *buf, LONG buflen, BOOL nocase) {
    if (!pat || !buf || buflen < 2) return -1;
    BOOL has_wild = FALSE;
    LONG o = 0;
    for (const char *p = pat; *p && o + 2 < buflen; p++) {
        char c = *p;
        if (c == '?' || c == '*' || c == '#' || c == '(' || c == ')' || c == '|' || c == '~' || c == '[' || c == '%' || c == '\'') {
            has_wild = TRUE;
        }
        if (nocase && c >= 'A' && c <= 'Z') c = (char)(c + 32);
        buf[o++] = c;
    }
    buf[o] = '\0';
    return has_wild ? 1 : 0;
}

static const char *find_group_end(const char *p) {
    int depth = 0;
    for (; *p; p++) {
        if (*p == '\'' && p[1]) { p++; continue; }
        if (*p == '(') depth++;
        else if (*p == ')') {
            depth--;
            if (depth == 0) return p;
        }
    }
    return NULL;
}

static BOOL match_rec(const char *p, const char *s, BOOL nocase) {
    while (*p) {
        if (*p == '\'') {
            p++;
            if (!*p) return *s == '\0';
            if (!*s || !dos_ch_eq(*p, *s, nocase)) return FALSE;
            p++; s++;
            continue;
        }
        if (*p == '%') { p++; continue; }
        if (*p == '*') {
            while (*p == '*') p++;
            for (const char *t = s; ; t++) {
                if (match_rec(p, t, nocase)) return TRUE;
                if (!*t) return FALSE;
            }
        }
        if (*p == '#') {
            p++;
            if (*p == '?') {
                p++;
                for (const char *t = s; ; t++) {
                    if (match_rec(p, t, nocase)) return TRUE;
                    if (!*t) return FALSE;
                }
            }
            if (*p == '(') {
                const char *end = find_group_end(p);
                if (!end) return FALSE;
                char grp[128];
                size_t gl = (size_t)(end - (p + 1));
                if (gl >= sizeof(grp)) gl = sizeof(grp) - 1;
                k68_memcpy(grp, p + 1, gl); grp[gl] = '\0';
                const char *rest = end + 1;
                if (match_rec(rest, s, nocase)) return TRUE;
                for (int k = 1; s[k - 1]; k++) {
                    char tmp[128];
                    if ((size_t)k >= sizeof(tmp)) break;
                    k68_memcpy(tmp, s, (size_t)k); tmp[k] = '\0';
                    if (match_rec(grp, tmp, nocase) && match_rec(rest, s + k, nocase)) return TRUE;
                }
                return FALSE;
            }
            char rep = *p++;
            if (!rep) return TRUE;
            for (const char *t = s; ; t++) {
                if (match_rec(p, t, nocase)) return TRUE;
                if (!*t || !dos_ch_eq(rep, *t, nocase)) return FALSE;
            }
        }
        if (*p == '~') {
            p++;
            if (*p == '(') {
                const char *end = find_group_end(p);
                if (!end) return FALSE;
                char grp[128];
                size_t gl = (size_t)(end - (p + 1));
                if (gl >= sizeof(grp)) gl = sizeof(grp) - 1;
                k68_memcpy(grp, p + 1, gl); grp[gl] = '\0';
                const char *rest = end + 1;
                for (size_t k = 0; ; k++) {
                    if (match_rec(rest, s + k, nocase)) {
                        char pref[128];
                        size_t pl = k < sizeof(pref) - 1 ? k : sizeof(pref) - 1;
                        k68_memcpy(pref, s, pl); pref[pl] = '\0';
                        if (!match_rec(grp, pref, nocase)) return TRUE;
                    }
                    if (!s[k]) return FALSE;
                }
            }
            return !match_rec(p, s, nocase);
        }
        if (*p == '(') {
            const char *end = find_group_end(p);
            if (!end) return FALSE;
            const char *rest = end + 1;
            const char *alt = p + 1;
            while (alt <= end) {
                int depth = 0;
                const char *bar = alt;
                while (bar < end) {
                    if (*bar == '\'' && bar[1]) { bar += 2; continue; }
                    if (*bar == '(') depth++;
                    else if (*bar == ')') depth--;
                    else if (*bar == '|' && depth == 0) break;
                    bar++;
                }
                char sub[192];
                size_t al = (size_t)(bar - alt);
                size_t rl = k68_strlen(rest);
                if (al + rl < sizeof(sub)) {
                    k68_memcpy(sub, alt, al);
                    k68_strcpy(sub + al, rest);
                    if (match_rec(sub, s, nocase)) return TRUE;
                }
                if (bar >= end) break;
                alt = bar + 1;
            }
            return FALSE;
        }
        if (*p == '[') {
            p++;
            BOOL inv = FALSE;
            if (*p == '~' || *p == '!') { inv = TRUE; p++; }
            BOOL hit = FALSE;
            if (!*s) return FALSE;
            while (*p && *p != ']') {
                char lo = *p++;
                if (*p == '-' && p[1] && p[1] != ']') {
                    p++;
                    char hi = *p++;
                    char sc = *s;
                    if (nocase) {
                        if (sc >= 'A' && sc <= 'Z') sc = (char)(sc + 32);
                        if (lo >= 'A' && lo <= 'Z') lo = (char)(lo + 32);
                        if (hi >= 'A' && hi <= 'Z') hi = (char)(hi + 32);
                    }
                    if (sc >= lo && sc <= hi) hit = TRUE;
                } else {
                    if (dos_ch_eq(lo, *s, nocase)) hit = TRUE;
                }
            }
            if (*p == ']') p++;
            if (inv ? hit : !hit) return FALSE;
            s++;
            continue;
        }
        if (*p == '?') {
            if (!*s) return FALSE;
            p++; s++;
            continue;
        }
        if (!*s || !dos_ch_eq(*p, *s, nocase)) return FALSE;
        p++; s++;
    }
    return *s == '\0';
}

BOOL dos_match_pattern(const char *parsed, const char *str, BOOL nocase) {
    if (!parsed || !str) return FALSE;
    return match_rec(parsed, str, nocase);
}

/* ==================== ReadArgs / FreeArgs / FindArg ==================== */
typedef struct {
    char names[4][24];
    int  nnames;
    int  is_a, is_k, is_s, is_n, is_m, is_f, is_t;
} tmpl_opt_t;

static int parse_template(const char *tmpl, tmpl_opt_t *opts, int max_opts) {
    if (!tmpl) return 0;
    int n = 0;
    const char *p = tmpl;
    while (*p && n < max_opts) {
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        if (!*p) break;
        tmpl_opt_t *o = &opts[n];
        k68_memset(o, 0, sizeof(*o));
        while (*p && *p != ',' && *p != '/' && *p != ' ') {
            if (o->nnames < 4) {
                int i = 0;
                while (*p && *p != '=' && *p != ',' && *p != '/' && *p != ' ' && i < 23) {
                    o->names[o->nnames][i++] = *p++;
                }
                o->names[o->nnames][i] = '\0';
                if (i > 0) o->nnames++;
            } else {
                while (*p && *p != '=' && *p != ',' && *p != '/' && *p != ' ') p++;
            }
            if (*p == '=') p++;
            else break;
        }
        while (*p && *p != ',') {
            if (*p == '/') {
                p++;
                char sw = *p++;
                if (sw >= 'a' && sw <= 'z') sw = (char)(sw - 32);
                if (sw == 'A') o->is_a = 1;
                else if (sw == 'K') o->is_k = 1;
                else if (sw == 'S') o->is_s = 1;
                else if (sw == 'N') o->is_n = 1;
                else if (sw == 'M') o->is_m = 1;
                else if (sw == 'F') o->is_f = 1;
                else if (sw == 'T') o->is_t = 1;
            } else p++;
        }
        if (*p == ',') p++;
        n++;
    }
    return n;
}

static int opt_match(const tmpl_opt_t *o, const char *tok) {
    for (int i = 0; i < o->nnames; i++) {
        if (k68_stricmp(o->names[i], tok) == 0) return 1;
    }
    return 0;
}

static const char *ra_next_tok(const char **p, char *out, size_t sz, int *err) {
    const char *s = *p;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    if (!*s) { *p = s; return NULL; }
    size_t i = 0;
    if (*s == '"') {
        s++;
        while (*s && *s != '"') {
            if (*s == '*' && s[1]) {
                s++;
                char c = *s++;
                if (c == 'n' || c == 'N') c = '\n';
                else if (c == 'e' || c == 'E') c = 0x1B;
                if (i + 1 < sz) out[i++] = c;
            } else {
                if (i + 1 < sz) out[i++] = *s;
                s++;
            }
        }
        if (*s != '"') { if (err) *err = ERR_UNMATCHED_QUOTES; return NULL; }
        s++;
    } else {
        while (*s && *s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') {
            if (i + 1 < sz) out[i++] = *s;
            if (*s == '=' && s[1] == '"') { s++; break; }
            s++;
        }
    }
    out[i] = '\0';
    *p = s;
    return out;
}

#define DOS_MAX_TMPL_OPTS 64

LONG dos_FindArg(const char *keyword, const char *tmpl) {
    if (!keyword || !tmpl) return -1;
    tmpl_opt_t *opts = (tmpl_opt_t *)exec_alloc_mem(sizeof(tmpl_opt_t) * DOS_MAX_TMPL_OPTS, MEMF_PUBLIC | MEMF_CLEAR);
    if (!opts) return -1;
    int n = parse_template(tmpl, opts, DOS_MAX_TMPL_OPTS);
    LONG found = -1;
    for (int i = 0; i < n; i++) {
        if (opt_match(&opts[i], keyword)) { found = i; break; }
    }
    exec_free_mem(opts, sizeof(tmpl_opt_t) * DOS_MAX_TMPL_OPTS);
    return found;
}

APTR dos_read_args(const char *tmpl, LONG *array, const char *cmdline) {
    if (!tmpl || !array) { dos_set_ioerr(ERR_BAD_TEMPLATE); return NULL; }
    tmpl_opt_t *opts = (tmpl_opt_t *)exec_alloc_mem(sizeof(tmpl_opt_t) * DOS_MAX_TMPL_OPTS, MEMF_PUBLIC | MEMF_CLEAR);
    int *filled = (int *)exec_alloc_mem(sizeof(int) * DOS_MAX_TMPL_OPTS, MEMF_PUBLIC | MEMF_CLEAR);
    if (!opts || !filled) {
        if (opts) exec_free_mem(opts, sizeof(tmpl_opt_t) * DOS_MAX_TMPL_OPTS);
        if (filled) exec_free_mem(filled, sizeof(int) * DOS_MAX_TMPL_OPTS);
        dos_set_ioerr(ERR_NO_FREE_STORE);
        return NULL;
    }
    int n = parse_template(tmpl, opts, DOS_MAX_TMPL_OPTS);
    dos_rdargs_int_t *ra = (dos_rdargs_int_t *)exec_alloc_mem(sizeof(*ra), MEMF_PUBLIC | MEMF_CLEAR);
    if (!ra) {
        exec_free_mem(opts, sizeof(tmpl_opt_t) * DOS_MAX_TMPL_OPTS);
        exec_free_mem(filled, sizeof(int) * DOS_MAX_TMPL_OPTS);
        dos_set_ioerr(ERR_NO_FREE_STORE);
        return NULL;
    }
    ra->str_pool   = (char *)exec_alloc_mem(2048, MEMF_PUBLIC | MEMF_CLEAR);
    ra->num_pool   = (LONG *)exec_alloc_mem(sizeof(LONG) * 64, MEMF_PUBLIC | MEMF_CLEAR);
    ra->multi_pool = (APTR *)exec_alloc_mem(sizeof(APTR) * 64, MEMF_PUBLIC | MEMF_CLEAR);
    ra->array = array;
    ra->nargs = n;
    if (!ra->str_pool || !ra->num_pool || !ra->multi_pool) {
        exec_free_mem(opts, sizeof(tmpl_opt_t) * DOS_MAX_TMPL_OPTS);
        exec_free_mem(filled, sizeof(int) * DOS_MAX_TMPL_OPTS);
        dos_free_args(ra);
        dos_set_ioerr(ERR_NO_FREE_STORE);
        return NULL;
    }
    const char *p = cmdline ? cmdline : "";
    char tok[192];
    int terr = 0;

    dos_rdargs_int_t *ret = NULL;
    while (1) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p || *p == '\n' || *p == '\r') break;
        const char *tok_start = p;
        int was_quoted = (*p == '"');
        if (!ra_next_tok(&p, tok, sizeof(tok), &terr)) {
            if (terr) { dos_set_ioerr(terr); dos_free_args(ra); goto done; }
            break;
        }
        /* Keyword check (including unquoted KEYWORD=VALUE) */
        char *eq = NULL;
        const char *inline_val = NULL;
        int kw = -1;
        if (!was_quoted) {
            eq = (char *)k68_strchr(tok, '=');
            if (eq && eq > tok) *eq = '\0';
            else eq = NULL;
            for (int i = 0; i < n; i++) {
                if (opt_match(&opts[i], tok)) { kw = i; break; }
            }
            if (eq) {
                if (kw >= 0 && !opts[kw].is_s && !opts[kw].is_t) {
                    inline_val = (eq[1] != '\0') ? (eq + 1) : NULL;
                } else {
                    *eq = '='; /* Restore so filenames/values containing '=' stay intact */
                    kw = -1;
                }
            }
        }
        if (kw >= 0) {
            if (opts[kw].is_t) {
                array[kw] = array[kw] ? 0L : -1L;
                filled[kw] = 1;
                continue;
            }
            if (opts[kw].is_s) {
                array[kw] = -1L; /* DOSTRUE */
                filled[kw] = 1;
                continue;
            }
            if (opts[kw].is_f) {
                const char *src_f = inline_val ? inline_val : p;
                if (!inline_val) { while (*src_f == ' ' || *src_f == '\t') src_f++; }
                size_t l = k68_strlen(src_f);
                char *dst = ra->str_pool + ra->pool_used;
                if (ra->pool_used + l + 1 < 2048) {
                    k68_strcpy(dst, src_f);
                    ra->pool_used += l + 1;
                    array[kw] = (LONG)(uintptr_t)dst;
                    filled[kw] = 1;
                }
                if (inline_val) continue;
                break;
            }
            char val[192];
            if (inline_val) {
                k68_strncpy(val, inline_val, sizeof(val) - 1);
                val[sizeof(val) - 1] = '\0';
            } else if (!ra_next_tok(&p, val, sizeof(val), &terr)) {
                dos_set_ioerr(terr ? terr : ERR_KEY_NEEDS_ARG);
                dos_free_args(ra);
                goto done;
            }
            if (opts[kw].is_n && ra->num_used < 64) {
                char *end = NULL;
                LONG num = (LONG)k68_strtol(val, &end, 10);
                if (!end || end == val || *end != '\0') {
                    dos_set_ioerr(ERR_BAD_NUMBER);
                    dos_free_args(ra);
                    goto done;
                }
                ra->num_pool[ra->num_used] = num;
                array[kw] = (LONG)(uintptr_t)&ra->num_pool[ra->num_used++];
            } else if (opts[kw].is_m && ra->multi_used + 2 < 64) {
                size_t l = k68_strlen(val);
                if (ra->pool_used + l + 1 < 2048) {
                    char *dst = ra->str_pool + ra->pool_used;
                    k68_strcpy(dst, val);
                    ra->pool_used += l + 1;
                    if (!filled[kw]) array[kw] = (LONG)(uintptr_t)&ra->multi_pool[ra->multi_used];
                    ra->multi_pool[ra->multi_used++] = dst;
                    ra->multi_pool[ra->multi_used] = NULL;
                }
            } else {
                size_t l = k68_strlen(val);
                if (ra->pool_used + l + 1 < 2048) {
                    char *dst = ra->str_pool + ra->pool_used;
                    k68_strcpy(dst, val);
                    ra->pool_used += l + 1;
                    array[kw] = (LONG)(uintptr_t)dst;
                }
            }
            filled[kw] = 1;
            continue;
        }
        /* Positional slot */
        int pos_slot = -1;
        for (int i = 0; i < n; i++) {
            if (!opts[i].is_k && !opts[i].is_s && !opts[i].is_t && !filled[i]) { pos_slot = i; break; }
            if (opts[i].is_m && !opts[i].is_k) { pos_slot = i; break; }
        }
        if (pos_slot < 0) {
            dos_set_ioerr(ERR_TOO_MANY_ARGS);
            dos_free_args(ra);
            goto done;
        }
        if (opts[pos_slot].is_f) {
            size_t l = k68_strlen(tok_start);
            if (ra->pool_used + l + 1 < 2048) {
                char *dst = ra->str_pool + ra->pool_used;
                k68_strcpy(dst, tok_start);
                ra->pool_used += l + 1;
                array[pos_slot] = (LONG)(uintptr_t)dst;
                filled[pos_slot] = 1;
            }
            break;
        } else if (opts[pos_slot].is_m) {
            size_t l = k68_strlen(tok);
            if (ra->pool_used + l + 1 < 2048 && ra->multi_used + 2 < 64) {
                char *dst = ra->str_pool + ra->pool_used;
                k68_strcpy(dst, tok);
                ra->pool_used += l + 1;
                if (!filled[pos_slot]) array[pos_slot] = (LONG)(uintptr_t)&ra->multi_pool[ra->multi_used];
                ra->multi_pool[ra->multi_used++] = dst;
                ra->multi_pool[ra->multi_used] = NULL;
                filled[pos_slot] = 1;
            }
        } else if (opts[pos_slot].is_n && ra->num_used < 64) {
            char *end = NULL;
            LONG num = (LONG)k68_strtol(tok, &end, 10);
            if (!end || end == tok || *end != '\0') {
                dos_set_ioerr(ERR_BAD_NUMBER);
                dos_free_args(ra);
                goto done;
            }
            ra->num_pool[ra->num_used] = num;
            array[pos_slot] = (LONG)(uintptr_t)&ra->num_pool[ra->num_used++];
            filled[pos_slot] = 1;
        } else {
            size_t l = k68_strlen(tok);
            if (ra->pool_used + l + 1 < 2048) {
                char *dst = ra->str_pool + ra->pool_used;
                k68_strcpy(dst, tok);
                ra->pool_used += l + 1;
                array[pos_slot] = (LONG)(uintptr_t)dst;
                filled[pos_slot] = 1;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        if (opts[i].is_a && !filled[i]) {
            dos_set_ioerr(ERR_REQUIRED_ARG_MISSING);
            dos_free_args(ra);
            goto done;
        }
    }
    dos_set_ioerr(0);
    ret = ra;
done:
    exec_free_mem(opts, sizeof(tmpl_opt_t) * DOS_MAX_TMPL_OPTS);
    exec_free_mem(filled, sizeof(int) * DOS_MAX_TMPL_OPTS);
    return ret;
}

void dos_free_args(APTR rdargs) {
    if (!rdargs) return;
    dos_rdargs_int_t *ra = (dos_rdargs_int_t *)rdargs;
    if (ra->str_pool)   exec_free_mem(ra->str_pool, 2048);
    if (ra->num_pool)   exec_free_mem(ra->num_pool, sizeof(LONG) * 64);
    if (ra->multi_pool) exec_free_mem(ra->multi_pool, sizeof(APTR) * 64);
    exec_free_mem(ra, sizeof(*ra));
}

APTR dos_ReadArgs_lvo(const char *tmpl, LONG *array, APTR custom_rdargs) {
    const char *line = "";
    if (custom_rdargs) {
        uint8_t *cs = (uint8_t *)custom_rdargs;
        const char *buf = (const char *)(uintptr_t)fs_rd32be(cs + 0);
        if (buf) line = buf;
    } else {
        struct Process *pr = exec_root_process();
        if (pr && pr->pr_Arguments) line = pr->pr_Arguments;
        else if (g_dos_argstr[0]) line = g_dos_argstr;
    }
    return dos_read_args(tmpl, array, line);
}

static LONG ri_getc(APTR csrc, BPTR fh_in) {
    if (csrc) {
        UBYTE *cs = (UBYTE *)csrc;
        const UBYTE *buf = (const UBYTE *)(uintptr_t)fs_rd32be(cs + 0);
        LONG len = (LONG)fs_rd32be(cs + 4);
        LONG cur = (LONG)fs_rd32be(cs + 8);
        if (!buf || cur < 0 || (ULONG)cur >= (ULONG)len) return -1;
        UBYTE ch = buf[cur];
        if (ch == '\0') return -1;
        fs_wr32be(cs + 8, (uint32_t)(cur + 1));
        return (LONG)ch;
    }
    return fh_in ? dos_FGetC(fh_in) : -1;
}

static void ri_ungetc(APTR csrc, BPTR fh_in, LONG ch) {
    if (ch < 0) return;
    if (csrc) {
        UBYTE *cs = (UBYTE *)csrc;
        LONG cur = (LONG)fs_rd32be(cs + 8);
        if (cur > 0) fs_wr32be(cs + 8, (uint32_t)(cur - 1));
    } else if (fh_in) {
        (void)dos_UnGetC(fh_in, ch);
    }
}

LONG dos_ReadItem(STRPTR buf, LONG maxchars, APTR csrc) {
    /* NDK 3.1/3.2 dos/rdargs.h return values */
    enum { ITEM_EQUAL = -2, ITEM_ERROR = -1, ITEM_NOTHING = 0, ITEM_UNQUOTED = 1, ITEM_QUOTED = 2 };
    if (!buf || maxchars <= 0) return ITEM_ERROR;
    buf[0] = '\0';
    BPTR fh_in = csrc ? 0 : dos_Input();
    LONG ch;
    do {
        ch = ri_getc(csrc, fh_in);
    } while (ch == ' ' || ch == '\t');
    if (ch < 0 || ch == '\n' || ch == '\r' || ch == ';') {
        if (ch == '\n' || ch == '\r' || ch == ';') ri_ungetc(csrc, fh_in, ch);
        return ITEM_NOTHING;
    }
    if (ch == '=') return ITEM_EQUAL;
    LONG pos = 0;
    if (ch == '"') {
        while (1) {
            ch = ri_getc(csrc, fh_in);
            if (ch < 0 || ch == '\n' || ch == '\r') {
                buf[pos] = '\0';
                return ITEM_ERROR;
            }
            if (ch == '"') {
                buf[pos] = '\0';
                return ITEM_QUOTED;
            }
            if (ch == '*') {
                LONG esc = ri_getc(csrc, fh_in);
                if (esc < 0) { buf[pos] = '\0'; return ITEM_ERROR; }
                if (esc == 'n' || esc == 'N') ch = '\n';
                else if (esc == 'e' || esc == 'E') ch = '\x1b';
                else if (esc == 't' || esc == 'T') ch = '\t';
                else ch = esc;
            }
            if (pos + 1 >= maxchars) {
                buf[pos] = '\0';
                return ITEM_ERROR;
            }
            buf[pos++] = (char)ch;
        }
    }
    /* Unquoted item */
    while (ch >= 0 && ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r' && ch != '=' && ch != ';') {
        if (pos + 1 >= maxchars) {
            buf[pos] = '\0';
            return ITEM_ERROR;
        }
        buf[pos++] = (char)ch;
        ch = ri_getc(csrc, fh_in);
    }
    if (ch == '=' || ch == ';' || ch == '\n' || ch == '\r') {
        ri_ungetc(csrc, fh_in, ch);
    }
    buf[pos] = '\0';
    return ITEM_UNQUOTED;
}

/* ==================== Variables, Assigns, LoadSeg, Execute ==================== */
LONG dos_GetVar(const char *name, STRPTR buf, LONG size, ULONG flags) {
    if (!name || !buf || size <= 0) return -1;
    int global = (flags & 0x0100U) ? 1 : 0; /* GVF_GLOBAL_ONLY */
    char tmp[256];
    if (dos_get_var(name, tmp, sizeof(tmp), global) != 0 &&
        dos_get_var(name, tmp, sizeof(tmp), global ? 0 : 1) != 0) {
        dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
        return -1;
    }
    k68_strncpy(buf, tmp, (size_t)size - 1);
    buf[size - 1] = '\0';
    dos_set_ioerr(0);
    return (LONG)k68_strlen(buf);
}

BOOL dos_SetVar(const char *name, const char *buf, LONG size, ULONG flags) {
    if (!name) return FALSE;
    (void)size;
    int global = (flags & 0x0100U) ? 1 : 0;
    if (dos_set_var(name, buf ? buf : "", global) != 0) {
        dos_set_ioerr(ERR_NO_FREE_STORE);
        return FALSE;
    }
    dos_set_ioerr(0);
    return TRUE;
}

BOOL dos_DeleteVar(const char *name, ULONG flags) {
    if (!name) return FALSE;
    int global = (flags & 0x0100U) ? 1 : 0;
    return dos_unset_var(name, global) == 0;
}

BOOL dos_AssignLock(const char *name, BPTR lock_b) {
    if (!name) return FALSE;
    if (lock_b == 0) return vfs_assign_remove(name) == 0;
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (!lk) return FALSE;
    return vfs_assign_set(name, lk->path, g_cwd) == 0;
}

BOOL dos_AssignPath(const char *name, const char *path) {
    if (!name || !path) return FALSE;
    return vfs_assign_set(name, path, g_cwd) == 0;
}

BOOL dos_AssignLate(const char *name, const char *path) {
    if (!name || !path) return FALSE;
    return vfs_assign_set_flags(name, path, g_cwd, true, false) == 0;
}

BPTR dos_LoadSeg(const char *name) {
    if (!g_segs) dos_lib_init();
    if (!name || !name[0]) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return 0; }
    char px[192]; resolve_dos_path(name, px, sizeof(px));
    BPTR seg = hunk_load_seglist(px);
    if (seg) {
        dos_set_ioerr(0);
        return seg;
    }
    dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
    return 0;
}

BOOL dos_UnLoadSeg(BPTR seg_b) {
    if (!seg_b) return FALSE;
    hunk_free_seglist(seg_b);
    dos_set_ioerr(0);
    return TRUE;
}

BPTR dos_NewLoadSeg(const char *name, const struct TagItem *tags) {
    (void)tags;
    return dos_LoadSeg(name);
}

extern int k68_exec_hunk_entry(void *entry, const char *arg_ptr, uint32_t arg_len);

LONG dos_RunCommand(BPTR seg_b, LONG stack, const char *paramptr, LONG paramlen) {
    (void)stack;
    if (!seg_b) return -1;
    uint32_t *nextp = (uint32_t *)BADDR(seg_b);
    if (!nextp) return -1;
    void *entry = (void *)(nextp + 1);
    const char *ap = paramptr ? paramptr : "\n";
    uint32_t al = (paramptr && paramlen > 0) ? (uint32_t)paramlen : 1U;
    return (LONG)k68_exec_hunk_entry(entry, ap, al);
}

BOOL dos_Execute(const char *cmd, BPTR in_fh, BPTR out_fh) {
    (void)in_fh; (void)out_fh;
    if (!cmd) return FALSE;
    return dos_run_command_line(cmd) == 0;
}

LONG dos_SystemTagList(const char *cmd, const struct TagItem *tags) {
    (void)tags;
    if (!cmd) return -1;
    return (LONG)dos_run_command_line(cmd);
}

LONG dos_GetFileSize(BPTR fh_b) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh) return -1;
    return (LONG)fh->size;
}

LONG dos_ChangeFilePosition(BPTR fh_b, LONG pos, LONG mode) {
    return (dos_Seek(fh_b, pos, mode) >= 0) ? 0 : -1;
}

BOOL dos_IsInteractive(BPTR fh_b) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    return (fh && (fh->is_console || fh->is_raw || fh->is_aux)) ? TRUE : FALSE;
}

extern void k68_hunk_unwind(LONG rc);
void dos_Exit(LONG rc) {
    g_last_rc = (int)rc;
    if (!exec_is_root_task()) {
        exec_task_finish(rc);
        return;
    }
    k68_hunk_unwind(rc);
}

BOOL dos_WaitForChar(BPTR fh_b, LONG timeout_us) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh) return FALSE;
    if (fh->unget_ch >= 0) return TRUE;
    if ((fh->is_pipe || fh->is_queue) && fh->pipe_id >= 0 && fh->pipe_id < DOS_MAX_PIPES) {
        return g_pipes[fh->pipe_id].count > 0 ? TRUE : FALSE;
    }
    if (fh->is_ser || fh->is_aux) return FALSE;
    if (fh->is_console) {
        if (kcon_has_key()) return TRUE;
        uint32_t wait_ms = (timeout_us > 0) ? (uint32_t)(timeout_us / 1000L) : 0U;
        if (wait_ms > 2000U) wait_ms = 2000U;
        uint32_t st = pv_r32(KPV_RTC_BASE + 0x08);
        while ((pv_r32(KPV_RTC_BASE + 0x08) - st) < wait_ms) {
            if (kcon_has_key()) return TRUE;
        }
        return kcon_has_key() ? TRUE : FALSE;
    }
    return (fh->pos < fh->size) ? TRUE : FALSE;
}

APTR dos_AllocDosObject(ULONG type, const struct TagItem *tags) {
    (void)tags;
    ULONG sz = 0;
    if (type == 0) sz = 44U;              /* DOS_FILEHANDLE */
    else if (type == 1) sz = 28U;         /* DOS_EXALLCONTROL */
    else if (type == 2) sz = 260U;        /* DOS_FIB */
    else if (type == 3) sz = 68U;         /* DOS_STDPKT */
    else if (type == 4) sz = (ULONG)sizeof(struct CommandLineInterface); /* DOS_CLI */
    else if (type == 5) sz = 32U;         /* DOS_RDARGS */
    else return NULL;
    return exec_alloc_mem(sz, MEMF_PUBLIC | MEMF_CLEAR);
}

void dos_FreeDosObject(ULONG type, APTR ptr) {
    if (!ptr) return;
    ULONG sz = 0;
    if (type == 0) sz = 44U;
    else if (type == 1) sz = 28U;
    else if (type == 2) sz = 260U;
    else if (type == 3) sz = 68U;
    else if (type == 4) sz = (ULONG)sizeof(struct CommandLineInterface);
    else if (type == 5) sz = 32U;
    if (sz) exec_free_mem(ptr, sz);
}

BPTR dos_DupLockFromFH(BPTR fh_b) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh || !fh->path[0]) return 0;
    return dos_Lock(fh->path, ACCESS_READ);
}

BPTR dos_OpenFromLock(BPTR lock_b) {
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (!lk) return 0;
    BPTR fh = dos_Open(lk->path, MODE_OLDFILE);
    if (fh) dos_UnLock(lock_b);
    return fh;
}

BPTR dos_ParentOfFH(BPTR fh_b) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh || !fh->path[0]) return 0;
    BPTR lk = dos_Lock(fh->path, ACCESS_READ);
    if (!lk) return 0;
    BPTR plk = dos_ParentDir(lk);
    dos_UnLock(lk);
    return plk;
}

BOOL dos_NameFromFH(BPTR fh_b, STRPTR buf, LONG len) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh || !buf || len <= 0) return FALSE;
    k68_strncpy(buf, fh->path, (size_t)len - 1);
    buf[len - 1] = '\0';
    return TRUE;
}

BOOL dos_SetMode(BPTR fh_b, LONG mode) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh) return FALSE;
    fh->is_raw = mode ? 1 : 0;
    return TRUE;
}

LONG dos_ReadLink(APTR port, BPTR lock_b, const char *path, STRPTR buf, ULONG size) {
    (void)port; (void)lock_b;
    if (!path || !buf || size == 0) return -1;
    char px[192]; resolve_dos_path(path, px, sizeof(px));
    return vfs_readlink(px, buf, size);
}

BOOL dos_MakeLink(const char *name, IPTR dest, LONG soft) {
    (void)soft;
    if (!name || !dest) return FALSE;
    char px[192]; resolve_dos_path(name, px, sizeof(px));
    return vfs_symlink((const char *)dest, px) == 0;
}

LONG dos_SetFileSize(BPTR fh_b, LONG pos, LONG mode) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh || fh->is_console || fh->is_nil || fh->is_pipe) return -1;
    int64_t np = pos;
    if (mode == OFFSET_CURRENT) np = (int64_t)fh->pos + pos;
    else if (mode == OFFSET_END) np = (int64_t)fh->size + pos;
    if (np < 0) np = 0;
    if (vfs_truncate(fh->path, (uint64_t)np) != 0) return -1;
    fh->size = (uint64_t)np;
    if (fh->pos > fh->size) fh->pos = fh->size;
    return (LONG)np;
}

BOOL dos_ErrorReport(LONG code, LONG type, ULONG arg1, APTR dev) {
    (void)type; (void)arg1; (void)dev;
    dos_set_ioerr(code);
    return FALSE;
}

static struct Process *dos_current_proc(void) {
    if (g_sysbase && g_sysbase->ThisTask &&
        g_sysbase->ThisTask->tc_Node.ln_Type == NT_PROCESS) {
        return (struct Process *)g_sysbase->ThisTask;
    }
    return exec_root_process();
}

APTR dos_Cli(void) {
    struct Process *pr = dos_current_proc();
    return (pr && pr->pr_CLI) ? BADDR(pr->pr_CLI) : NULL;
}

static struct Process *dos_spawn_proc_common(const char *name, LONG pri, BPTR segList,
                                             void *entry_override, LONG stackSize,
                                             BPTR cur_dir, BPTR cis, BPTR cos,
                                             const char *args, BOOL free_seg,
                                             BPTR home_dir, APTR console_task,
                                             APTR window_ptr, BOOL window_ptr_set) {
    void *entry = entry_override ? entry_override : (segList ? (void *)((uint8_t *)BADDR(segList) + 4U) : NULL);
    if (!entry) return NULL;

    struct Process *child = (struct Process *)exec_alloc_mem(sizeof(struct Process),
                                                             MEMF_PUBLIC | MEMF_CLEAR);
    if (!child) return NULL;
    uint32_t *segarr = (uint32_t *)exec_alloc_mem(16U, MEMF_PUBLIC | MEMF_CLEAR);
    if (!segarr) {
        exec_free_mem(child, sizeof(struct Process));
        return NULL;
    }
    ULONG ssz = (stackSize >= 65536L) ? (ULONG)stackSize : 65536U;
    uint8_t *stk = (uint8_t *)exec_alloc_mem(ssz, MEMF_PUBLIC);
    if (!stk) {
        exec_free_mem(segarr, 16U);
        exec_free_mem(child, sizeof(struct Process));
        return NULL;
    }

    const char *src_name = name ? name : "Process";
    size_t nl = k68_strlen(src_name);
    char *nc = (char *)exec_alloc_mem((ULONG)(nl + 1U), MEMF_PUBLIC);
    if (nc) k68_memcpy(nc, src_name, nl + 1U);

    segarr[0] = 3U;
    segarr[1] = 0U;
    segarr[2] = 0U;
    segarr[3] = (uint32_t)segList;

    child->pr_Task.tc_Node.ln_Type = NT_PROCESS;
    child->pr_Task.tc_Node.ln_Pri  = (BYTE)pri;
    child->pr_Task.tc_Node.ln_Name = nc ? nc : (char *)"Process";
    child->pr_Task.tc_SigAlloc     = 0x0000FFFFU;
    child->pr_Task.tc_SPLower      = stk;
    child->pr_Task.tc_SPUpper      = stk + ssz;
    child->pr_StackSize            = ssz;
    exec_new_list(&child->pr_Task.tc_MemEntry, 10 /* NT_MEMORY */);

    child->pr_MsgPort.mp_Node.ln_Type = NT_MSGPORT;
    child->pr_MsgPort.mp_Flags        = 0; /* PA_SIGNAL */
    child->pr_MsgPort.mp_SigBit       = 8;
    child->pr_MsgPort.mp_SigTask      = &child->pr_Task;
    exec_new_list(&child->pr_MsgPort.mp_MsgList, NT_MESSAGE);

    struct Process *cur = dos_current_proc();
    child->pr_SegList        = MKBADDR(segarr);
    child->pr_CIS            = cis ? cis : dos_Input();
    child->pr_COS            = cos ? cos : dos_Output();
    child->pr_ConsoleTask    = console_task ? console_task : dos_GetConsoleTask();
    child->pr_FileSystemTask = dos_GetFileSysTask();
    child->pr_HomeDir        = home_dir ? home_dir : dos_GetProgramDir();
    if (window_ptr_set) child->pr_WindowPtr = window_ptr;
    child->pr_CLI            = 0;
    child->pr_CurrentDir     = cur_dir ? cur_dir : (cur ? cur->pr_CurrentDir : 0);

    uint32_t alen = args ? (uint32_t)k68_strlen(args) : 1U;
    const char *aptr = args ? args : "\n";

    char saved_cwd[192];
    LONG saved_ioerr = 0;
    dos_task_ctx_save(saved_cwd, sizeof(saved_cwd), &saved_ioerr);
    if (cur_dir) {
        dos_lock_t *dlk = lock_from_bptr(cur_dir);
        if (dlk && dlk->path[0]) dos_task_ctx_restore(dlk->path, 0);
    }

    int rc = exec_sched_spawn_process(child, entry, stk, ssz, segarr, aptr, alen,
                                      free_seg ? segList : 0);
    dos_task_ctx_restore(saved_cwd, saved_ioerr);
    if (rc != 0) {
        if (nc) exec_free_mem(nc, (ULONG)(nl + 1U));
        exec_free_mem(stk, ssz);
        exec_free_mem(segarr, 16U);
        exec_free_mem(child, sizeof(struct Process));
        return NULL;
    }
    return child;
}

APTR dos_CreateNewProc(const struct TagItem *tags) {
    BPTR np_seg = 0, np_in = 0, np_out = 0, np_curdir = 0, np_homedir = 0;
    void *np_entry = NULL;
    APTR np_console = NULL, np_winptr = NULL;
    const char *np_name = "NewProcess";
    const char *np_args = NULL;
    LONG np_pri = 0, np_stack = 65536L;
    BOOL np_freeseg = FALSE, np_freeseg_set = FALSE, np_winptr_set = FALSE;

    const struct TagItem *ti = tags;
    int guard = 0;
    while (ti && guard++ < 128) {
        ULONG tag = ti->ti_Tag;
        IPTR  val = ti->ti_Data;
        if (tag == 0U /* TAG_DONE */) break;
        if (tag == 1U /* TAG_IGNORE */) { ti++; continue; }
        if (tag == 2U /* TAG_MORE */) { ti = (const struct TagItem *)(uintptr_t)val; continue; }
        if (tag == 3U /* TAG_SKIP */) { ti += (1U + (ULONG)val); continue; }
        switch (tag) {
            /* Exact AmigaOS 3.1/3.2 NDK <dos/dostags.h> values (NP_Dummy = TAG_USER + 1000 = 0x800003E8) */
            case 0x800003E9U: np_seg     = (BPTR)val; break;                         /* NP_Seglist */
            case 0x800003EAU: np_freeseg = (val != 0); np_freeseg_set = TRUE; break; /* NP_FreeSeglist */
            case 0x800003EBU: np_entry   = (void *)(uintptr_t)val; break;            /* NP_Entry */
            case 0x800003ECU: np_in      = (BPTR)val; break;                         /* NP_Input */
            case 0x800003EDU: np_out     = (BPTR)val; break;                         /* NP_Output */
            case 0x800003EEU: break;                                                 /* NP_CloseInput */
            case 0x800003EFU: break;                                                 /* NP_CloseOutput */
            case 0x800003F0U: break;                                                 /* NP_Error */
            case 0x800003F1U: break;                                                 /* NP_CloseError */
            case 0x800003F2U: np_curdir  = (BPTR)val; break;                         /* NP_CurrentDir */
            case 0x800003F3U: np_stack   = (LONG)val; break;                         /* NP_StackSize */
            case 0x800003F4U: np_name    = (const char *)(uintptr_t)val; break;      /* NP_Name */
            case 0x800003F5U: np_pri     = (LONG)val; break;                         /* NP_Priority */
            case 0x800003F6U: np_console = (APTR)(uintptr_t)val; break;              /* NP_ConsoleTask */
            case 0x800003F7U: np_winptr  = (APTR)(uintptr_t)val; np_winptr_set = TRUE; break; /* NP_WindowPtr */
            case 0x800003F8U: np_homedir = (BPTR)val; break;                         /* NP_HomeDir */
            case 0x800003F9U: break;                                                 /* NP_CopyVars */
            case 0x800003FAU: break;                                                 /* NP_Cli */
            case 0x800003FBU: break;                                                 /* NP_Path */
            case 0x800003FCU: break;                                                 /* NP_CommandName */
            case 0x800003FDU: np_args    = (const char *)(uintptr_t)val; break;      /* NP_Arguments */
            case 0x800003FEU: break;                                                 /* NP_NotifyOnDeath */
            case 0x800003FFU: break;                                                 /* NP_Synchronous */
            case 0x80000400U: break;                                                 /* NP_ExitCode */
            case 0x80000401U: break;                                                 /* NP_ExitData */
            default: break;
        }
        ti++;
    }
    if (!np_freeseg_set) np_freeseg = (np_seg != 0 && np_entry == NULL);
    return dos_spawn_proc_common(np_name, np_pri, np_seg, np_entry, np_stack,
                                 np_curdir, np_in, np_out, np_args, np_freeseg,
                                 np_homedir, np_console, np_winptr, np_winptr_set);
}

APTR dos_CreateProc(const char *name, LONG pri, BPTR segList, LONG stackSize) {
    struct Process *child = dos_spawn_proc_common(name, pri, segList, NULL, stackSize,
                                                  0, 0, 0, NULL, FALSE,
                                                  0, NULL, NULL, FALSE);
    return child ? (APTR)&child->pr_MsgPort : NULL;
}

STRPTR dos_GetArgStr(void) {
    struct Process *pr = dos_current_proc();
    if (pr && pr->pr_Arguments) return pr->pr_Arguments;
    return g_dos_argstr;
}

STRPTR dos_SetArgStr(const char *str) {
    STRPTR old = dos_GetArgStr();
    if (str) { k68_strncpy(g_dos_argstr, str, sizeof(g_dos_argstr) - 1); g_dos_argstr[sizeof(g_dos_argstr) - 1] = '\0'; }
    else g_dos_argstr[0] = '\0';
    struct Process *pr = dos_current_proc();
    if (pr) pr->pr_Arguments = g_dos_argstr;
    return old;
}

APTR dos_FindCliProc(LONG num) { return (num == 1) ? exec_root_process() : NULL; }
LONG dos_MaxCli(void) { return 1; }

BOOL dos_SetCurrentDirName(const char *name) {
    if (!name || !name[0]) return FALSE;
    k68_strncpy(g_cwd, name, sizeof(g_cwd) - 1);
    g_cwd[sizeof(g_cwd) - 1] = '\0';
    return TRUE;
}

void dos_SetProgramName(const char *name) {
    if (name && name[0]) {
        k68_strncpy(g_dos_progname, name, sizeof(g_dos_progname) - 1);
        g_dos_progname[sizeof(g_dos_progname) - 1] = '\0';
        struct Process *pr = dos_current_proc();
        if (pr && pr->pr_CLI) {
            struct CommandLineInterface *cli = (struct CommandLineInterface *)BADDR(pr->pr_CLI);
            if (cli && cli->cli_CommandName) {
                uint8_t *bs = (uint8_t *)BADDR(cli->cli_CommandName);
                size_t l = k68_strlen(g_dos_progname);
                if (l > 62U) l = 62U;
                bs[0] = (uint8_t)l;
                k68_memcpy(bs + 1, g_dos_progname, l);
                bs[1 + l] = '\0';
            }
        }
    }
}

BOOL dos_GetProgramName(STRPTR buf, LONG len) {
    if (!buf || len <= 0) return FALSE;
    k68_strncpy(buf, g_dos_progname, (size_t)len - 1);
    buf[len - 1] = '\0';
    return TRUE;
}

BOOL dos_SetPrompt(const char *name) {
    if (!name) return FALSE;
    k68_strncpy(g_prompt, name, sizeof(g_prompt) - 1);
    g_prompt[sizeof(g_prompt) - 1] = '\0';
    return TRUE;
}

BOOL dos_GetPrompt(STRPTR buf, LONG len) {
    if (!buf || len <= 0) return FALSE;
    k68_strncpy(buf, g_prompt, (size_t)len - 1);
    buf[len - 1] = '\0';
    return TRUE;
}

BPTR dos_SetProgramDir(BPTR lock) {
    struct Process *pr = dos_current_proc();
    BPTR old = pr ? pr->pr_HomeDir : 0;
    if (pr) pr->pr_HomeDir = lock;
    return old;
}

BPTR dos_GetProgramDir(void) {
    struct Process *pr = dos_current_proc();
    return pr ? pr->pr_HomeDir : 0;
}

/* ==================== Mounted DOSDriver Registry (FileSysStartupMsg + DosEnvec) ==================== */
#define DOS_MAX_MOUNTED_DEVS 32
typedef struct dos_mounted_rec {
    int              in_use;
    dos_mount_spec_t spec;
    uint32_t        *startup_mem; /* 4-byte aligned: FSSM(16) + DosEnvec(80) + dev BSTR(64) */
} dos_mounted_rec_t;

static dos_mounted_rec_t *g_mounted_devs = NULL;

static void dos_ensure_mounted_devs(void) {
    if (!g_mounted_devs) {
        g_mounted_devs = (dos_mounted_rec_t *)exec_alloc_mem(
            sizeof(dos_mounted_rec_t) * DOS_MAX_MOUNTED_DEVS, MEMF_PUBLIC | MEMF_CLEAR);
    }
}

static void dos_strip_colon(const char *in, char *out, size_t osz) {
    if (!in || !out || osz == 0) return;
    size_t l = k68_strlen(in);
    if (l > 0 && in[l - 1] == ':') l--;
    if (l >= osz) l = osz - 1;
    k68_memcpy(out, in, l);
    out[l] = '\0';
}

int dos_register_mount_entry(const dos_mount_spec_t *spec) {
    if (!spec || !spec->dev_name[0]) return -1;
    dos_ensure_mounted_devs();
    if (!g_mounted_devs) return -1;
    char clean[24];
    dos_strip_colon(spec->dev_name, clean, sizeof(clean));
    if (!clean[0]) return -1;
    int slot = -1;
    for (int i = 0; i < DOS_MAX_MOUNTED_DEVS; i++) {
        if (g_mounted_devs[i].in_use && k68_stricmp(g_mounted_devs[i].spec.dev_name, clean) == 0) {
            slot = i;
            break;
        }
        if (!g_mounted_devs[i].in_use && slot < 0) slot = i;
    }
    if (slot < 0) return -1;
    dos_mounted_rec_t *r = &g_mounted_devs[slot];
    r->in_use = 1;
    r->spec = *spec;
    k68_strncpy(r->spec.dev_name, clean, sizeof(r->spec.dev_name) - 1);
    r->spec.dev_name[sizeof(r->spec.dev_name) - 1] = '\0';
    if (r->spec.device[0]) {
        if (!r->startup_mem) {
            r->startup_mem = (uint32_t *)exec_alloc_mem(160U, MEMF_PUBLIC | MEMF_CLEAR);
        } else {
            k68_memset(r->startup_mem, 0, 160U);
        }
        if (r->startup_mem) {
            uint8_t *fssm = (uint8_t *)r->startup_mem;      /* offset 0..15 */
            uint8_t *de   = fssm + 16;                      /* offset 16..95 (80 B) */
            uint8_t *bs   = fssm + 96;                      /* offset 96..159 (64 B BSTR) */
            size_t dl = k68_strlen(r->spec.device);
            if (dl > 60) dl = 60;
            bs[0] = (uint8_t)dl;
            k68_memcpy(bs + 1, r->spec.device, dl);
            bs[1 + dl] = '\0';
            ULONG blk_sz = r->spec.block_size ? r->spec.block_size : 512U;
            fs_wr32be(de + 0,  19U);                        /* de_TableSize */
            fs_wr32be(de + 4,  blk_sz / 4U);                /* de_SizeBlock (longwords) */
            fs_wr32be(de + 12, r->spec.surfaces ? r->spec.surfaces : 1U);
            fs_wr32be(de + 16, 1U);                         /* de_SectorPerBlock */
            fs_wr32be(de + 20, r->spec.blocks_per_track ? r->spec.blocks_per_track : 11U);
            fs_wr32be(de + 24, r->spec.reserved);
            fs_wr32be(de + 28, r->spec.prealloc);
            fs_wr32be(de + 36, r->spec.low_cyl);
            fs_wr32be(de + 40, r->spec.high_cyl);
            fs_wr32be(de + 44, r->spec.buffers ? r->spec.buffers : 10U);
            fs_wr32be(de + 48, r->spec.buf_mem_type ? r->spec.buf_mem_type : MEMF_PUBLIC);
            fs_wr32be(de + 52, r->spec.max_transfer ? r->spec.max_transfer : 0x001FE000U);
            fs_wr32be(de + 56, r->spec.mask ? r->spec.mask : 0x7FFFFFFEU);
            fs_wr32be(de + 60, (ULONG)r->spec.boot_pri);
            fs_wr32be(de + 64, r->spec.dos_type ? r->spec.dos_type : 0x444F5303U);
            fs_wr32be(fssm + 0,  r->spec.unit);             /* fssm_Unit */
            fs_wr32be(fssm + 4,  MKBADDR(bs));              /* fssm_Device */
            fs_wr32be(fssm + 8,  MKBADDR(de));              /* fssm_Environ */
            fs_wr32be(fssm + 12, r->spec.flags);            /* fssm_Flags */
        }
    }
    return 0;
}

int dos_unmount_dev_entry(const char *dev_name) {
    if (!dev_name || !g_mounted_devs) return -1;
    char clean[24];
    dos_strip_colon(dev_name, clean, sizeof(clean));
    for (int i = 0; i < DOS_MAX_MOUNTED_DEVS; i++) {
        if (g_mounted_devs[i].in_use && k68_stricmp(g_mounted_devs[i].spec.dev_name, clean) == 0) {
            g_mounted_devs[i].in_use = 0;
            return 0;
        }
    }
    return -1;
}

int dos_mounted_dev_count(void) {
    if (!g_mounted_devs) return 0;
    int c = 0;
    for (int i = 0; i < DOS_MAX_MOUNTED_DEVS; i++) if (g_mounted_devs[i].in_use) c++;
    return c;
}

int dos_mounted_dev_get(int idx, dos_mount_spec_t *out) {
    if (!g_mounted_devs || idx < 0) return -1;
    int cur = 0;
    for (int i = 0; i < DOS_MAX_MOUNTED_DEVS; i++) {
        if (!g_mounted_devs[i].in_use) continue;
        if (cur == idx) {
            if (out) *out = g_mounted_devs[i].spec;
            return 0;
        }
        cur++;
    }
    return -1;
}

int dos_find_mounted_dev(const char *dev_name, dos_mount_spec_t *out) {
    if (!dev_name || !g_mounted_devs) return -1;
    char clean[24];
    dos_strip_colon(dev_name, clean, sizeof(clean));
    for (int i = 0; i < DOS_MAX_MOUNTED_DEVS; i++) {
        if (g_mounted_devs[i].in_use && k68_stricmp(g_mounted_devs[i].spec.dev_name, clean) == 0) {
            if (out) *out = g_mounted_devs[i].spec;
            return 0;
        }
    }
    return -1;
}

/* ==================== DosList (Devices / Volumes / Assigns) ==================== */
#define DOS_MAX_DL_ENTRIES 112
typedef struct dos_list_ent {
    BPTR   dol_Next;     /*  0 */
    LONG   dol_Type;     /*  4: 0=DLT_DEVICE, 1=DLT_DIRECTORY, 2=DLT_VOLUME */
    APTR   dol_Task;     /*  8 */
    BPTR   dol_Lock;     /* 12 */
    ULONG  dol_Misc[6];  /* 16..39: dol_VolumeDate[3], dol_LockList, dol_DiskType@32, dol_Unused@36 */
    BSTR   dol_Name;     /* 40 */
} dos_list_ent_t;

#ifdef __m68k__
_Static_assert(offsetof(dos_list_ent_t, dol_Name) == 40, "dos_list_ent_t.dol_Name != 40");
#endif

static dos_list_ent_t *g_dl_ents = NULL;
static uint32_t       *g_dl_names = NULL; /* 4-byte aligned BSTR slots (64 bytes each) */
static int             g_dl_cnt = 0;

/* Persistent DLT_VOLUME table referenced by FileLock.fl_Volume (never invalidated by dos_rebuild_doslist) */
#define DOS_MAX_PERSIST_VOLS 16
static dos_list_ent_t *g_vol_ents = NULL;
static uint32_t       *g_vol_names = NULL;
static int             g_vol_cnt = 0;

static BPTR dos_get_or_add_persist_vol(const char *vol_name) {
    if (!vol_name || !vol_name[0]) vol_name = "AmigaSys";
    if (!g_vol_ents) {
        g_vol_ents  = (dos_list_ent_t *)exec_alloc_mem(sizeof(dos_list_ent_t) * DOS_MAX_PERSIST_VOLS, MEMF_PUBLIC | MEMF_CLEAR);
        g_vol_names = (uint32_t *)exec_alloc_mem(64U * DOS_MAX_PERSIST_VOLS, MEMF_PUBLIC | MEMF_CLEAR);
    }
    if (!g_vol_ents || !g_vol_names) return 0;
    for (int i = 0; i < g_vol_cnt; i++) {
        const uint8_t *bs = (const uint8_t *)BADDR(g_vol_ents[i].dol_Name);
        if (bs && k68_stricmp((const char *)(bs + 1), vol_name) == 0) {
            return MKBADDR(&g_vol_ents[i]);
        }
    }
    if (g_vol_cnt >= DOS_MAX_PERSIST_VOLS) return MKBADDR(&g_vol_ents[0]);
    dos_list_ent_t *e = &g_vol_ents[g_vol_cnt];
    uint8_t *bs = ((uint8_t *)g_vol_names) + (size_t)g_vol_cnt * 64U;
    size_t nl = k68_strlen(vol_name);
    if (nl > 60) nl = 60;
    bs[0] = (uint8_t)nl;
    k68_memcpy(bs + 1, vol_name, nl);
    bs[1 + nl] = '\0';
    e->dol_Type = 2L; /* DLT_VOLUME */
    e->dol_Task = dos_GetFileSysTask();
    e->dol_Misc[4] = 0x444F5303U; /* ID_FFS_DISK / DOS\3 at offset 32 */
    e->dol_Name = MKBADDR(bs);
    g_vol_cnt++;
    return MKBADDR(e);
}

static BPTR dos_volume_bptr_for_path(const char *px) {
    if (!px || !px[0]) return dos_get_or_add_persist_vol("AmigaSys");
    if (k68_strnicmp(px, "/ram", 4) == 0 && (px[4] == '\0' || px[4] == '/')) {
        return dos_get_or_add_persist_vol("RAM");
    }
    int mc = vfs_mount_count();
    char best_dev[24];
    size_t best_len = 0;
    best_dev[0] = '\0';
    for (int i = 0; i < mc; i++) {
        char dev[24], mp[40]; const char *fsn = NULL;
        if (vfs_get_mount_info(i, dev, mp, &fsn) != 0) continue;
        size_t ml = k68_strlen(mp);
        if (ml > 0 && k68_strnicmp(px, mp, ml) == 0 &&
            (px[ml] == '\0' || px[ml] == '/' || mp[ml - 1] == '/') && ml >= best_len) {
            size_t dl = k68_strlen(dev);
            if (dl > 0 && dev[dl - 1] == ':') dev[--dl] = '\0';
            k68_strncpy(best_dev, dev, sizeof(best_dev) - 1);
            best_len = ml;
        }
    }
    return dos_get_or_add_persist_vol(best_dev[0] ? best_dev : "AmigaSys");
}

static int dos_dl_has_dev(const char *name) {
    for (int i = 0; i < g_dl_cnt; i++) {
        if (g_dl_ents[i].dol_Type != 0L) continue;
        const uint8_t *bs = (const uint8_t *)BADDR(g_dl_ents[i].dol_Name);
        if (bs && k68_stricmp((const char *)(bs + 1), name) == 0) return 1;
    }
    return 0;
}

static void dos_dl_push(const char *name, LONG type, APTR task, BPTR startup_bptr) {
    if (!name || !name[0] || g_dl_cnt >= DOS_MAX_DL_ENTRIES) return;
    dos_list_ent_t *e = &g_dl_ents[g_dl_cnt];
    uint8_t *bs = ((uint8_t *)g_dl_names) + (size_t)g_dl_cnt * 64U;
    size_t nl = k68_strlen(name);
    if (nl > 60) nl = 60;
    bs[0] = (uint8_t)nl;
    k68_memcpy(bs + 1, name, nl);
    bs[1 + nl] = '\0';
    e->dol_Type = type;
    e->dol_Task = task;
    if (type == 2L) e->dol_Misc[4] = 0x444F5303U; /* ID_FFS_DISK at NDK offset 32 */
    else e->dol_Misc[0] = (ULONG)startup_bptr;
    e->dol_Name = MKBADDR(bs);
    if (g_dl_cnt > 0) g_dl_ents[g_dl_cnt - 1].dol_Next = MKBADDR(e);
    g_dl_cnt++;
}

static void dos_rebuild_doslist(void) {
    if (!g_dl_ents) {
        g_dl_ents  = (dos_list_ent_t *)exec_alloc_mem(sizeof(dos_list_ent_t) * DOS_MAX_DL_ENTRIES, MEMF_PUBLIC | MEMF_CLEAR);
        g_dl_names = (uint32_t *)exec_alloc_mem(64U * DOS_MAX_DL_ENTRIES, MEMF_PUBLIC | MEMF_CLEAR);
    }
    if (!g_dl_ents || !g_dl_names) return;
    k68_memset(g_dl_ents, 0, sizeof(dos_list_ent_t) * DOS_MAX_DL_ENTRIES);
    g_dl_cnt = 0;

    APTR fs_t = dos_GetFileSysTask();
    APTR con_t = dos_GetConsoleTask();

    /* 1. VFS mounted volumes (DLT_DEVICE + DLT_VOLUME) */
    int mc = vfs_mount_count();
    for (int i = 0; i < mc && g_dl_cnt + 2 <= DOS_MAX_DL_ENTRIES; i++) {
        char dev[24], mp[40]; const char *fsn = NULL;
        if (vfs_get_mount_info(i, dev, mp, &fsn) != 0) continue;
        size_t dl = k68_strlen(dev);
        if (dl > 0 && dev[dl - 1] == ':') dev[--dl] = '\0';
        dos_dl_push(dev, 0L, fs_t, 0);
        dos_dl_push(dev, 2L, fs_t, 0);
    }

    /* 2. Built-in RAM: device/volume + all 11 standard AmigaOS DOS handlers */
    if (!dos_dl_has_dev("RAM")) {
        dos_dl_push("RAM", 0L, fs_t, 0);
        dos_dl_push("RAM", 2L, fs_t, 0);
    }
    static const struct { const char *name; int is_con; int is_nil; } k_handlers[11] = {
        { "CON",   1, 0 }, { "RAW",   1, 0 }, { "AUX",   1, 0 },
        { "NIL",   0, 1 }, { "NULL",  0, 1 },
        { "PIPE",  0, 0 }, { "QUEUE", 0, 0 }, { "SER",   0, 0 },
        { "PRT",   0, 0 }, { "PAR",   0, 0 }, { "SPEAK", 0, 0 },
    };
    for (int i = 0; i < 11; i++) {
        if (!dos_dl_has_dev(k_handlers[i].name)) {
            APTR t = k_handlers[i].is_nil ? NULL : (k_handlers[i].is_con ? con_t : fs_t);
            dos_dl_push(k_handlers[i].name, 0L, t, 0);
        }
    }
    dos_ext_push_doslist(dos_dl_push, dos_dl_has_dev, con_t, fs_t);

    /* 3. Dynamically mounted DOSDrivers / MountList entries */
    if (g_mounted_devs) {
        for (int i = 0; i < DOS_MAX_MOUNTED_DEVS; i++) {
            if (!g_mounted_devs[i].in_use) continue;
            if (!dos_dl_has_dev(g_mounted_devs[i].spec.dev_name)) {
                BPTR fssm_b = g_mounted_devs[i].startup_mem ? MKBADDR(g_mounted_devs[i].startup_mem) : 0;
                dos_dl_push(g_mounted_devs[i].spec.dev_name, 0L, fs_t, fssm_b);
            }
        }
    }

    /* 4. Assigns (DLT_DIRECTORY) */
    int ac = vfs_assign_count();
    for (int i = 0; i < ac && g_dl_cnt < DOS_MAX_DL_ENTRIES; i++) {
        k68_assign_t one;
        if (vfs_assign_get(i, &one) != 0) continue;
        char clean[24];
        dos_strip_colon(one.name, clean, sizeof(clean));
        dos_dl_push(clean, 1L, fs_t, 0);
    }
}

static int dos_dl_match_flags(const dos_list_ent_t *e, ULONG flags) {
    if (!e) return 0;
    if (flags == 0) return 1;
    if (e->dol_Type == 0 && (flags & (1U << 2))) return 1; /* LDF_DEVICES */
    if (e->dol_Type == 2 && (flags & (1U << 3))) return 1; /* LDF_VOLUMES */
    if (e->dol_Type == 1 && (flags & (1U << 4))) return 1; /* LDF_ASSIGNS */
    return 0;
}

static LONG g_doslist_lock_cnt = 0;
APTR dos_LockDosList(ULONG flags) {
    (void)flags;
    g_doslist_lock_cnt++;
    dos_rebuild_doslist();
    return (g_dl_ents && g_dl_cnt > 0) ? (APTR)&g_dl_ents[0] : NULL;
}
void dos_UnLockDosList(ULONG flags) { (void)flags; if (g_doslist_lock_cnt > 0) g_doslist_lock_cnt--; }
APTR dos_AttemptLockDosList(ULONG flags) { return dos_LockDosList(flags); }

APTR dos_NextDosEntry(APTR dlist, ULONG flags) {
    if (!dlist || !g_dl_ents) return NULL;
    dos_list_ent_t *cur = (dos_list_ent_t *)dlist;
    BPTR nxt = cur->dol_Next;
    while (nxt) {
        dos_list_ent_t *e = (dos_list_ent_t *)BADDR(nxt);
        if (!e) break;
        if (dos_dl_match_flags(e, flags)) return e;
        nxt = e->dol_Next;
    }
    return NULL;
}

APTR dos_FindDosEntry(APTR dlist, const char *name, ULONG flags) {
    if (!name || !g_dl_ents) return NULL;
    dos_list_ent_t *e = dlist ? (dos_list_ent_t *)dlist : &g_dl_ents[0];
    while (e) {
        if (dos_dl_match_flags(e, flags) && e->dol_Name) {
            const uint8_t *bs = (const uint8_t *)BADDR(e->dol_Name);
            if (bs && k68_stricmp((const char *)(bs + 1), name) == 0) return e;
        }
        e = e->dol_Next ? (dos_list_ent_t *)BADDR(e->dol_Next) : NULL;
    }
    return NULL;
}

APTR dos_MakeDosEntry(const char *name, LONG type) {
    dos_list_ent_t *e = (dos_list_ent_t *)exec_alloc_mem(sizeof(dos_list_ent_t) + 64U, MEMF_PUBLIC | MEMF_CLEAR);
    if (!e) return NULL;
    e->dol_Type = type;
    uint8_t *bs = (uint8_t *)(e + 1);
    if (name) {
        size_t nl = k68_strlen(name);
        if (nl > 60) nl = 60;
        bs[0] = (uint8_t)nl;
        k68_memcpy(bs + 1, name, nl);
    }
    e->dol_Name = MKBADDR(bs);
    return e;
}
void dos_FreeDosEntry(APTR dlist) {
    if (dlist) exec_free_mem(dlist, sizeof(dos_list_ent_t) + 64U);
}

BOOL dos_IsFileSystem(const char *name) {
    if (!name) return FALSE;
    if (dos_ext_is_nonfs(name)) return FALSE;
    if (k68_strnicmp(name, "CON:", 4) == 0 || k68_strnicmp(name, "RAW:", 4) == 0 ||
        k68_strnicmp(name, "CONSOLE:", 8) == 0 ||
        k68_strnicmp(name, "NIL:", 4) == 0 || k68_strnicmp(name, "NULL:", 5) == 0 ||
        k68_strnicmp(name, "PIPE:", 5) == 0 || k68_strnicmp(name, "QUEUE:", 6) == 0 ||
        k68_strnicmp(name, "SER:", 4) == 0 || k68_strnicmp(name, "PRT:", 4) == 0 ||
        k68_strnicmp(name, "PAR:", 4) == 0 || k68_strnicmp(name, "AUX:", 4) == 0 ||
        k68_strnicmp(name, "SPEAK:", 6) == 0 || k68_strnicmp(name, "FIFO:", 5) == 0 ||
        k68_strnicmp(name, "ZERO:", 5) == 0 || k68_strnicmp(name, "RANDOM:", 7) == 0 ||
        k68_strnicmp(name, "CLIP:", 5) == 0 || k68_strnicmp(name, "AUDIO:", 6) == 0 ||
        k68_strnicmp(name, "TCP:", 4) == 0 || k68_strnicmp(name, "HTTP:", 5) == 0) {
        return FALSE;
    }
    return TRUE;
}

BOOL dos_Relabel(const char *drive, const char *newname) {
    if (!drive || !newname) return FALSE;
    return vfs_relabel(drive, newname) == 0;
}
BOOL dos_Inhibit(const char *name, LONG onoff) {
    if (!name) return FALSE;
    return vfs_set_lock(name, onoff != 0, "") == 0;
}
LONG dos_AddBuffers(const char *name, LONG number) {
    uint32_t out = 0;
    if (!name || vfs_set_buffers(name, (int)number, &out) != 0) return -1;
    return (LONG)out;
}

ULONG dos_CheckSignal(ULONG mask) {
    struct Task *t = g_sysbase->ThisTask;
    if (!t) return 0;
    if (kcon_try_getc() == 0x03) t->tc_SigRecvd |= (1UL << 12);
    ULONG got = t->tc_SigRecvd & mask;
    t->tc_SigRecvd &= ~got;
    return got;
}

BOOL dos_SameDevice(BPTR l1, BPTR l2) {
    dos_lock_t *a = lock_from_bptr(l1);
    dos_lock_t *b = lock_from_bptr(l2);
    if (!a || !b) return FALSE;
    return (a->path[0] == b->path[0] && k68_strncmp(a->path, b->path, 4) == 0) ? TRUE : FALSE;
}

BPTR dos_GetCurrentDir(void) {
    struct Process *pr = exec_root_process();
    return pr ? pr->pr_CurrentDir : 0;
}
LONG dos_PutErrStr(const char *str) { return dos_FPuts(g_stderr_fh ? g_stderr_fh : dos_Output(), str); }
BPTR dos_ErrorOutput(void) { if (!g_fhs) dos_lib_init(); return g_stderr_fh; }
BPTR dos_SelectError(BPTR fh) { BPTR o = dos_ErrorOutput(); g_stderr_fh = fh; return o; }

LONG dos_ParsePattern(const char *pat, char *buf, LONG buflen) {
    return dos_parse_pattern(pat, buf, buflen, FALSE);
}
LONG dos_ParsePatternNoCase(const char *pat, char *buf, LONG buflen) {
    return dos_parse_pattern(pat, buf, buflen, TRUE);
}
BOOL dos_MatchPattern(const char *parsed, const char *str) {
    return dos_match_pattern(parsed, str, FALSE);
}
BOOL dos_MatchPatternNoCase(const char *parsed, const char *str) {
    return dos_match_pattern(parsed, str, TRUE);
}

typedef struct dos_anchor_state {
    uint8_t      achain[280];    /* NDK struct AChain at offset 0: Child@0, Parent@4, Lock@8, Info@12, Flags@272 */
    fs_dirent_t *ents;
    int          cnt;
    int          idx;
    BPTR         dir_lock;
    int          dir_cnt;
    int          dir_idx;
    char         dirs[13][192];
    char         orig_prefix[128];
    char         pat[128];
} dos_anchor_state_t;

static void dos_anchor_open_dir(dos_anchor_state_t *st, int idx) {
    if (st->ents) { k68_free(st->ents); st->ents = NULL; }
    st->cnt = 0;
    st->idx = 0;
    if (st->dir_lock) { dos_UnLock(st->dir_lock); st->dir_lock = 0; }
    st->dir_idx = idx;
    if (idx < 0 || idx >= st->dir_cnt || !st->dirs[idx][0]) {
        fs_wr32be(st->achain + 8, 0);
        return;
    }
    st->dir_lock = dos_Lock(st->dirs[idx], ACCESS_READ);
    fs_wr32be(st->achain + 8, (uint32_t)st->dir_lock);
    st->ents = (fs_dirent_t *)k68_malloc(sizeof(fs_dirent_t) * 128);
    if (st->ents) {
        int n = vfs_readdir(st->dirs[idx], st->ents, 128);
        st->cnt = (n > 0) ? n : 0;
    }
}

LONG dos_MatchNext(APTR anchor_p);

LONG dos_MatchFirst(const char *pat, APTR anchor_p) {
    if (!pat || !anchor_p) return ERR_OBJECT_NOT_FOUND;
    uint8_t *ua = (uint8_t *)anchor_p;
    dos_anchor_state_t *st = (dos_anchor_state_t *)exec_alloc_mem(sizeof(*st), MEMF_PUBLIC | MEMF_CLEAR);
    if (!st) return ERR_NO_FREE_STORE;
    const char *base = dos_FilePart(pat);
    size_t dl = (size_t)(base - pat);
    char dpart[192];
    if (dl == 0) {
        k68_strcpy(dpart, g_cwd);
        st->orig_prefix[0] = '\0';
    } else {
        if (dl >= sizeof(dpart)) dl = sizeof(dpart) - 1;
        k68_memcpy(dpart, pat, dl);
        dpart[dl] = '\0';
        size_t pl = (dl < sizeof(st->orig_prefix) - 1) ? dl : (sizeof(st->orig_prefix) - 1);
        k68_memcpy(st->orig_prefix, pat, pl);
        st->orig_prefix[pl] = '\0';
    }

    st->dir_cnt = 0;
    if (dl > 0 && dpart[dl - 1] == ':') {
        char clean[24];
        dos_strip_colon(dpart, clean, sizeof(clean));
        int ac = vfs_assign_count();
        for (int i = 0; i < ac; i++) {
            k68_assign_t one;
            if (vfs_assign_get(i, &one) != 0) continue;
            if (k68_stricmp(one.name, clean) == 0 && one.extra_cnt > 0) {
                if (one.target[0] && st->dir_cnt < 13) {
                    k68_strncpy(st->dirs[st->dir_cnt++], one.target, sizeof(st->dirs[0]) - 1);
                }
                for (int e = 0; e < one.extra_cnt && st->dir_cnt < 13; e++) {
                    if (one.extra[e][0]) {
                        k68_strncpy(st->dirs[st->dir_cnt++], one.extra[e], sizeof(st->dirs[0]) - 1);
                    }
                }
                break;
            }
        }
    }
    if (st->dir_cnt == 0) {
        resolve_dos_path(dpart, st->dirs[0], sizeof(st->dirs[0]));
        st->dir_cnt = 1;
    }

    LONG wild = dos_parse_pattern(base, st->pat, sizeof(st->pat), TRUE);
    fs_wr32be(ua + 0, (uint32_t)(uintptr_t)st);   /* ap_Base */
    fs_wr32be(ua + 4, (uint32_t)(uintptr_t)st);   /* ap_Last */
    fs_wr32be(ua + 12, 0);                        /* ap_FoundBreak */
    if (wild > 0) ua[16] |= 0x02U;                /* APF_ITSWILD */
    else          ua[16] &= (uint8_t)~0x02U;

    dos_anchor_open_dir(st, 0);
    return dos_MatchNext(anchor_p);
}

LONG dos_MatchNext(APTR anchor_p) {
    if (!anchor_p) return ERR_NO_MORE_ENTRIES;
    uint8_t *ua = (uint8_t *)anchor_p;
    dos_anchor_state_t *st = (dos_anchor_state_t *)(uintptr_t)fs_rd32be(ua + 0);
    if (!st) return ERR_NO_MORE_ENTRIES;
    for (;;) {
        while (st->ents && st->idx < st->cnt) {
            fs_dirent_t *e = &st->ents[st->idx++];
            if (dos_match_pattern(st->pat, e->name, TRUE)) {
                fs_stat_t fst;
                k68_memset(&fst, 0, sizeof(fst));
                char full[256];
                k68_strcpy(full, st->dirs[st->dir_idx]);
                size_t pl = k68_strlen(full);
                if (pl > 0 && full[pl - 1] != '/' && pl + 1 < sizeof(full)) { full[pl++] = '/'; full[pl] = '\0'; }
                if (pl + k68_strlen(e->name) < sizeof(full)) k68_strcpy(full + pl, e->name);
                if (vfs_stat(full, &fst) != 0) {
                    fst.mode = e->is_dir ? (FS_MODE_IFDIR | 0755U) : (e->is_symlink ? (FS_MODE_IFLNK | 0777U) : (FS_MODE_IFREG | 0644U));
                    fst.size = e->size; fst.ino = e->ino;
                }
                fill_fib_from_stat(ua + 20, e->name, &fst, e->ino); /* ap_Info @ 20 */
                k68_memcpy(st->achain + 12, ua + 20, 260);          /* an_Info @ 12 */
                uint16_t buflen = fs_rd16be(ua + 18);               /* ap_Strlen @ 18 */
                if (buflen > 0) {
                    char *dst = (char *)(ua + 280);                 /* ap_Buf @ 280 */
                    size_t cap = (size_t)buflen;
                    k68_snprintf(dst, cap, "%s%s", st->orig_prefix, e->name);
                    dst[cap - 1] = '\0';
                }
                dos_set_ioerr(0);
                return 0;
            }
        }
        if (st->dir_idx + 1 < st->dir_cnt) {
            ua[16] |= 0x40U; /* APF_DirChanged */
            dos_anchor_open_dir(st, st->dir_idx + 1);
            continue;
        }
        break;
    }
    dos_set_ioerr(ERR_NO_MORE_ENTRIES);
    return ERR_NO_MORE_ENTRIES;
}

void dos_MatchEnd(APTR anchor_p) {
    if (!anchor_p) return;
    uint8_t *ua = (uint8_t *)anchor_p;
    dos_anchor_state_t *st = (dos_anchor_state_t *)(uintptr_t)fs_rd32be(ua + 0);
    if (st) {
        if (st->dir_lock) { dos_UnLock(st->dir_lock); st->dir_lock = 0; }
        if (st->ents) { k68_free(st->ents); st->ents = NULL; }
        exec_free_mem(st, sizeof(*st));
        fs_wr32be(ua + 0, 0); /* ap_Base */
        fs_wr32be(ua + 4, 0); /* ap_Last */
    }
}

BOOL dos_AssignAdd(const char *name, BPTR lock_b) {
    if (!name || !lock_b) return FALSE;
    dos_lock_t *lk = lock_from_bptr(lock_b);
    if (!lk) return FALSE;
    return vfs_assign_add(name, lk->path, g_cwd) == 0;
}
BOOL dos_RemAssignList(const char *name, BPTR lock_b) { (void)lock_b; return name ? (vfs_assign_remove(name) == 0) : FALSE; }
APTR dos_FindVar(const char *name, ULONG type) {
    (void)type;
    static char fv_val[256];
    static uint8_t lv_buf[64];
    if (!name) return NULL;
    if (dos_GetVar(name, fv_val, sizeof(fv_val), 0) < 0) return NULL;
    k68_memset(lv_buf, 0, sizeof(lv_buf));
    fs_wr32be(lv_buf + 16, (uint32_t)(uintptr_t)fv_val);
    fs_wr32be(lv_buf + 20, (uint32_t)k68_strlen(fv_val));
    return lv_buf;
}

static APTR g_dos_con_task = NULL;
static APTR g_dos_fs_task = NULL;

static int dos_is_stream_handler(const char *dev) {
    return (k68_stricmp(dev, "CON") == 0 || k68_stricmp(dev, "RAW") == 0 ||
            k68_stricmp(dev, "CONSOLE") == 0 || k68_stricmp(dev, "NIL") == 0 ||
            k68_stricmp(dev, "NULL") == 0 || k68_stricmp(dev, "PIPE") == 0 ||
            k68_stricmp(dev, "QUEUE") == 0 || k68_stricmp(dev, "AUX") == 0 ||
            k68_stricmp(dev, "SER") == 0 || k68_stricmp(dev, "PRT") == 0 ||
            k68_stricmp(dev, "PAR") == 0 || k68_stricmp(dev, "SPEAK") == 0);
}

APTR dos_DeviceProc(const char *name) {
    if (!name || !name[0]) { dos_set_ioerr(0); return dos_GetFileSysTask(); }
    if (k68_strcmp(name, "*") == 0) { dos_set_ioerr(0); return dos_GetConsoleTask(); }
    const char *colon = k68_strchr(name, ':');
    if (!colon) { dos_set_ioerr(0); return dos_GetFileSysTask(); }
    size_t dl = (size_t)(colon - name);
    if (dl == 0) { dos_set_ioerr(0); return dos_GetFileSysTask(); }
    if (dl >= 32) dl = 31;
    char dev[32];
    k68_memcpy(dev, name, dl);
    dev[dl] = '\0';
    if (k68_stricmp(dev, "NIL") == 0 || k68_stricmp(dev, "NULL") == 0) {
        dos_set_ioerr(0);
        return NULL;
    }
    int ext_cls = dos_ext_device_class(dev);
    if (ext_cls == 1) { dos_set_ioerr(0); return NULL; }
    if (ext_cls == 2) { dos_set_ioerr(0); return dos_GetConsoleTask(); }
    if (ext_cls == 3) { dos_set_ioerr(0); return dos_GetFileSysTask(); }
    if (k68_stricmp(dev, "CON") == 0 || k68_stricmp(dev, "RAW") == 0 ||
        k68_stricmp(dev, "CONSOLE") == 0 || k68_stricmp(dev, "AUX") == 0) {
        dos_set_ioerr(0);
        return dos_GetConsoleTask();
    }
    if (k68_stricmp(dev, "SYS") == 0 || k68_stricmp(dev, "RAM") == 0 ||
        dos_is_stream_handler(dev) || dos_find_mounted_dev(dev, NULL) == 0) {
        dos_set_ioerr(0);
        return dos_GetFileSysTask();
    }
    int mc = vfs_mount_count();
    for (int i = 0; i < mc; i++) {
        char md[24], mp[40]; const char *fsn = NULL;
        if (vfs_get_mount_info(i, md, mp, &fsn) != 0) continue;
        size_t ml = k68_strlen(md);
        if (ml > 0 && md[ml - 1] == ':') md[--ml] = '\0';
        if (k68_stricmp(md, dev) == 0) { dos_set_ioerr(0); return dos_GetFileSysTask(); }
        k68_mount_t *m = vfs_get_mount(i);
        if (m && m->mnt && k68_stricmp(m->mnt->label, dev) == 0) {
            dos_set_ioerr(0); return dos_GetFileSysTask();
        }
    }
    int ac = vfs_assign_count();
    for (int i = 0; i < ac; i++) {
        k68_assign_t one;
        if (vfs_assign_get(i, &one) != 0) continue;
        size_t al = k68_strlen(one.name);
        if (al > 0 && one.name[al - 1] == ':') al--;
        if (al == dl && k68_strnicmp(one.name, dev, dl) == 0) {
            dos_set_ioerr(0); return dos_GetFileSysTask();
        }
    }
    dos_set_ioerr(218); /* ERR_DEVICE_NOT_MOUNTED */
    return NULL;
}

int dos_try_dispatch_packet(struct MsgPort *mp, struct Message *msg) {
    if (!mp || !msg) return 0;
    int is_fs  = (g_dos_fs_task  && mp == (struct MsgPort *)g_dos_fs_task);
    int is_con = (g_dos_con_task && mp == (struct MsgPort *)g_dos_con_task);
    if (!is_fs && !is_con) return 0;
    uint8_t *dp = (uint8_t *)msg->mn_Node.ln_Name;
    if (!dp) return 0;
    uint32_t dp_link = fs_rd32be(dp + 0);
    if (dp_link != (uint32_t)(uintptr_t)msg) return 0;
    struct MsgPort *reply = (struct MsgPort *)(uintptr_t)fs_rd32be(dp + 4);
    int32_t dp_type = (int32_t)fs_rd32be(dp + 8);
    if (dp_type == 20) { /* ACTION_WAIT_CHAR */
        fs_wr32be(dp + 12, (is_con && kcon_has_key()) ? 0xFFFFFFFFU : 0U);
        fs_wr32be(dp + 16, 0U);
    } else if (dp_type == 1027) { /* ACTION_IS_FILESYSTEM */
        fs_wr32be(dp + 12, is_fs ? 0xFFFFFFFFU : 0U);
        fs_wr32be(dp + 16, 0U);
    } else if (dp_type == 25 || dp_type == 26) { /* ACTION_DISK_INFO / ACTION_INFO */
        BPTR id_b = (dp_type == 25) ? (BPTR)fs_rd32be(dp + 20) : (BPTR)fs_rd32be(dp + 24);
        APTR id_p = id_b ? BADDR(id_b) : NULL;
        if (id_p && is_fs) {
            uint64_t tot = 64ULL * 1024ULL * 1024ULL, fr = 32ULL * 1024ULL * 1024ULL;
            (void)vfs_statfs("/", &tot, &fr);
            uint8_t *id = (uint8_t *)id_p;
            k68_memset(id, 0, 36);
            uint32_t blks = (uint32_t)(tot / 512ULL);
            uint32_t used = (uint32_t)((tot >= fr ? tot - fr : 0) / 512ULL);
            fs_wr32be(id + 8,  2U);          /* ID_VALIDATED */
            fs_wr32be(id + 12, blks);        /* id_NumBlocks */
            fs_wr32be(id + 16, used);        /* id_NumBlocksUsed */
            fs_wr32be(id + 20, 512U);        /* id_BytesPerBlock */
            fs_wr32be(id + 24, 0x444F5303U); /* ID_FFS_DISK */
            fs_wr32be(dp + 12, 0xFFFFFFFFU);
            fs_wr32be(dp + 16, 0U);
        } else {
            fs_wr32be(dp + 12, is_fs ? 0xFFFFFFFFU : 0U);
            fs_wr32be(dp + 16, 0U);
        }
    } else if (dp_type == 18) { /* ACTION_MORE_CACHE */
        int32_t delta = (int32_t)fs_rd32be(dp + 20);
        uint32_t out = 60U;
        (void)vfs_set_buffers("DH0", (int)delta, &out);
        fs_wr32be(dp + 12, out);
        fs_wr32be(dp + 16, 0U);
    } else if (dp_type == 34 || dp_type == 21 || dp_type == 28 || dp_type == 27 ||
               dp_type == 31 || dp_type == 994 || dp_type == 1023 || dp_type == 5) {
        /* SET_DATE, SET_PROTECT, SET_COMMENT, FLUSH, INHIBIT, SCREEN_MODE, WRITE_PROTECT, DIE */
        fs_wr32be(dp + 12, 0xFFFFFFFFU); /* DOSTRUE */
        fs_wr32be(dp + 16, 0U);
    } else {
        fs_wr32be(dp + 12, 0U);
        fs_wr32be(dp + 16, 209U); /* ERROR_ACTION_NOT_KNOWN */
    }
    if (reply && reply != mp) {
        fs_wr32be(dp + 4, (uint32_t)(uintptr_t)mp);
        exec_put_msg(reply, msg);
    }
    return 1;
}

LONG dos_VFWritef(BPTR fh, const char *fmt, const LONG *argv) {
    if (!fh || !fmt) return -1;
    LONG n = 0;
    int ai = 0;
    for (const char *p = fmt; *p; p++) {
        if (*p != '%') { dos_FPutC(fh, (LONG)(unsigned char)*p); n++; continue; }
        p++;
        if (!*p) break;
        if (*p == '%') { dos_FPutC(fh, '%'); n++; continue; }
        char c = *p;
        LONG v = argv ? argv[ai++] : 0;
        if (c == 'S' || c == 's') {
            const char *s = (const char *)(uintptr_t)v;
            if (s) { dos_FPuts(fh, s); n += (LONG)k68_strlen(s); }
        } else if (c == 'C' || c == 'c') {
            dos_FPutC(fh, v & 0xFFL); n++;
        } else if (c == 'N' || c == 'n' || c == 'I' || c == 'i') {
            char b[24]; k68_snprintf(b, sizeof(b), "%ld", (long)v);
            dos_FPuts(fh, b); n += (LONG)k68_strlen(b);
        } else if (c == 'X' || c == 'x') {
            char b[24]; k68_snprintf(b, sizeof(b), "%lX", (unsigned long)v);
            dos_FPuts(fh, b); n += (LONG)k68_strlen(b);
        }
    }
    return n;
}

LONG dos_SetVBuf(BPTR fh_b, STRPTR buf, LONG type, LONG size) {
    dos_fh_t *fh = fh_from_bptr(fh_b);
    if (!fh) { dos_set_ioerr(206); return -1; }
    if (type != 0 && type != 1 && type != 2) return -1;
    if (buf) fh->fh_Buf = MKBADDR(buf);
    fh->fh_Arg2 = size;
    return 0;
}

LONG dos_ExAll(BPTR lock_b, APTR buf, LONG size, LONG data, APTR ctrl) {
    (void)lock_b; (void)buf; (void)size; (void)data; (void)ctrl;
    dos_set_ioerr(209 /* ERROR_ACTION_NOT_KNOWN */);
    return 0;
}

void dos_ExAllEnd(BPTR lock_b, APTR buf, LONG size, LONG data, APTR ctrl) {
    (void)lock_b; (void)buf; (void)size; (void)data; (void)ctrl;
}

BOOL dos_ChangeMode(LONG type, BPTR obj, LONG newmode) {
    if (type == 0 /* CHANGE_LOCK */) {
        dos_lock_t *lk = lock_from_bptr(obj);
        if (!lk) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return FALSE; }
        lk->fl_Access = newmode;
        dos_set_ioerr(0);
        return TRUE;
    }
    dos_set_ioerr(ERR_ACTION_NOT_KNOWN);
    return FALSE;
}

APTR dos_GetConsoleTask(void) {
    if (!g_dos_con_task) {
        g_dos_con_task = exec_create_sys_port(NULL, 0);
    }
    return g_dos_con_task;
}

APTR dos_SetConsoleTask(APTR task) {
    APTR old = g_dos_con_task;
    g_dos_con_task = task;
    if (g_sysbase && g_sysbase->ThisTask) {
        ((struct Process *)g_sysbase->ThisTask)->pr_ConsoleTask = task;
    }
    return old;
}

APTR dos_GetFileSysTask(void) {
    if (!g_dos_fs_task) {
        g_dos_fs_task = exec_create_sys_port(NULL, 0);
    }
    return g_dos_fs_task;
}

APTR dos_SetFileSysTask(APTR task) {
    APTR old = g_dos_fs_task;
    g_dos_fs_task = task;
    if (g_sysbase && g_sysbase->ThisTask) {
        ((struct Process *)g_sysbase->ThisTask)->pr_FileSystemTask = task;
    }
    return old;
}

APTR dos_GetDeviceProc(const char *name, APTR dp) {
    (void)dp;
    uint8_t *ndp = (uint8_t *)exec_alloc_mem(16, MEMF_PUBLIC | MEMF_CLEAR);
    if (!ndp) return NULL;
    APTR mp = dos_DeviceProc(name);
    fs_wr32be(ndp + 0, (uint32_t)(uintptr_t)mp);
    return ndp;
}

void dos_FreeDeviceProc(APTR dp) {
    if (dp) exec_free_mem(dp, 16);
}

BOOL dos_StartNotify(APTR nr) {
    if (!nr) return FALSE;
    for (int i = 0; i < DOS_MAX_NOTIFY; i++) {
        if (g_dos_notifies[i] == nr) return TRUE;
    }
    for (int i = 0; i < DOS_MAX_NOTIFY; i++) {
        if (!g_dos_notifies[i]) {
            g_dos_notifies[i] = nr;
            return TRUE;
        }
    }
    return FALSE;
}
void dos_EndNotify(APTR nr) {
    if (!nr) return;
    for (int i = 0; i < DOS_MAX_NOTIFY; i++) {
        if (g_dos_notifies[i] == nr) g_dos_notifies[i] = NULL;
    }
}

BOOL dos_SetOwner(const char *name, LONG owner_info) {
    (void)owner_info;
    char px[192];
    resolve_dos_path(name, px, sizeof(px));
    fs_stat_t st;
    if (vfs_stat(px, &st) != 0) {
        dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
        return FALSE;
    }
    dos_set_ioerr(0);
    return TRUE;
}

/* ==================== AmigaOS 3.1/3.2 dos.library Remaining Public LVOs ==================== */

LONG dos_DoPkt(APTR port_p, LONG action, LONG arg1, LONG arg2, LONG arg3, LONG arg4, LONG arg5) {
    struct MsgPort *port = (struct MsgPort *)port_p;
    if (!port) { dos_set_ioerr(ERR_ACTION_NOT_KNOWN); return 0; }
    uint8_t sp_mem[128];
    k68_memset(sp_mem, 0, sizeof(sp_mem));
    struct Message *msg = (struct Message *)sp_mem;
    uint8_t *dp = sp_mem + sizeof(struct Message);
    msg->mn_Node.ln_Type = NT_MESSAGE;
    msg->mn_Node.ln_Name = (char *)dp;
    msg->mn_ReplyPort = NULL;
    msg->mn_Length = (UWORD)sizeof(sp_mem);
    fs_wr32be(dp + 0,  (uint32_t)(uintptr_t)msg);
    fs_wr32be(dp + 4,  0U);
    fs_wr32be(dp + 8,  (uint32_t)action);
    fs_wr32be(dp + 20, (uint32_t)arg1);
    fs_wr32be(dp + 24, (uint32_t)arg2);
    fs_wr32be(dp + 28, (uint32_t)arg3);
    fs_wr32be(dp + 32, (uint32_t)arg4);
    fs_wr32be(dp + 36, (uint32_t)arg5);
    if (!dos_try_dispatch_packet(port, msg)) {
        /* Fallback: queue on target port and handle action locally if unsupported */
        fs_wr32be(dp + 12, 0U);
        fs_wr32be(dp + 16, ERR_ACTION_NOT_KNOWN);
    }
    LONG res1 = (LONG)fs_rd32be(dp + 12);
    LONG res2 = (LONG)fs_rd32be(dp + 16);
    dos_set_ioerr(res2);
    return res1;
}

void dos_SendPkt(APTR dp_p, APTR port_p, APTR replyport_p) {
    uint8_t *dp = (uint8_t *)dp_p;
    struct MsgPort *port = (struct MsgPort *)port_p;
    struct MsgPort *reply = (struct MsgPort *)replyport_p;
    if (!dp || !port) return;
    struct Message *msg = (struct Message *)(uintptr_t)fs_rd32be(dp + 0);
    fs_wr32be(dp + 4, (uint32_t)(uintptr_t)reply);
    if (msg) {
        msg->mn_Node.ln_Name = (char *)dp;
        msg->mn_ReplyPort = reply;
        if (!dos_try_dispatch_packet(port, msg)) {
            exec_put_msg(port, msg);
        }
    }
}

APTR dos_WaitPkt(void) {
    if (!g_sysbase || !g_sysbase->ThisTask) return NULL;
    struct MsgPort *mp = &((struct Process *)g_sysbase->ThisTask)->pr_MsgPort;
    struct Message *msg = exec_wait_port(mp);
    if (msg) {
        msg = exec_get_msg(mp);
        if (msg) return (APTR)msg->mn_Node.ln_Name;
    }
    return NULL;
}

void dos_ReplyPkt(APTR dp_p, LONG res1, LONG res2) {
    uint8_t *dp = (uint8_t *)dp_p;
    if (!dp) return;
    struct Message *msg = (struct Message *)(uintptr_t)fs_rd32be(dp + 0);
    struct MsgPort *reply = (struct MsgPort *)(uintptr_t)fs_rd32be(dp + 4);
    fs_wr32be(dp + 12, (uint32_t)res1);
    fs_wr32be(dp + 16, (uint32_t)res2);
    if (reply && msg) exec_put_msg(reply, msg);
}

void dos_AbortPkt(APTR port_p, APTR pkt_p) {
    (void)port_p;
    if (!pkt_p) return;
    uint8_t *dp = (uint8_t *)pkt_p;
    struct MsgPort *reply = (struct MsgPort *)(uintptr_t)fs_rd32be(dp + 4);
    struct Message *msg = (struct Message *)(uintptr_t)fs_rd32be(dp + 0);
    fs_wr32be(dp + 12, 0U);
    fs_wr32be(dp + 16, 304U /* ERROR_BREAK */);
    if (reply && msg) exec_put_msg(reply, msg);
}

/* 64-slot DOS record locking table */
#define DOS_MAX_RECLOCKS 64
typedef struct dos_reclock {
    int   in_use;
    BPTR  fh;
    ULONG offset;
    ULONG length;
    ULONG mode; /* 0/1 = REC_EXCLUSIVE/EX_IMMED, 2/3 = REC_SHARED/SH_IMMED */
} dos_reclock_t;
static dos_reclock_t g_dos_reclocks[DOS_MAX_RECLOCKS];

static int reclock_overlaps(ULONG off1, ULONG len1, ULONG off2, ULONG len2) {
    ULONG end1 = off1 + len1;
    ULONG end2 = off2 + len2;
    if (len1 == 0 || end1 < off1) end1 = 0xFFFFFFFFU;
    if (len2 == 0 || end2 < off2) end2 = 0xFFFFFFFFU;
    return (off1 < end2 && off2 < end1);
}

BOOL dos_LockRecord(BPTR fh, ULONG offset, ULONG length, ULONG mode, ULONG timeout) {
    (void)timeout;
    if (!fh) { dos_set_ioerr(ERR_INVALID_LOCK); return FALSE; }
    int wants_excl = (mode == 0U || mode == 1U);
    int free_idx = -1;
    for (int i = 0; i < DOS_MAX_RECLOCKS; i++) {
        if (!g_dos_reclocks[i].in_use) {
            if (free_idx < 0) free_idx = i;
            continue;
        }
        if (g_dos_reclocks[i].fh == fh &&
            reclock_overlaps(g_dos_reclocks[i].offset, g_dos_reclocks[i].length, offset, length)) {
            int held_excl = (g_dos_reclocks[i].mode == 0U || g_dos_reclocks[i].mode == 1U);
            if (wants_excl || held_excl) {
                dos_set_ioerr(220 /* ERROR_LOCK_COLLISION */);
                return FALSE;
            }
        }
    }
    if (free_idx < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return FALSE; }
    g_dos_reclocks[free_idx].in_use = 1;
    g_dos_reclocks[free_idx].fh = fh;
    g_dos_reclocks[free_idx].offset = offset;
    g_dos_reclocks[free_idx].length = length;
    g_dos_reclocks[free_idx].mode = mode;
    return TRUE;
}

BOOL dos_UnLockRecord(BPTR fh, ULONG offset, ULONG length) {
    if (!fh) return FALSE;
    for (int i = 0; i < DOS_MAX_RECLOCKS; i++) {
        if (g_dos_reclocks[i].in_use && g_dos_reclocks[i].fh == fh &&
            g_dos_reclocks[i].offset == offset && g_dos_reclocks[i].length == length) {
            g_dos_reclocks[i].in_use = 0;
            return TRUE;
        }
    }
    return FALSE;
}

BOOL dos_LockRecords(APTR recArray_p, ULONG timeout) {
    if (!recArray_p) return FALSE;
    uint8_t *p = (uint8_t *)recArray_p;
    int count = 0;
    while (count < DOS_MAX_RECLOCKS) {
        BPTR fh = (BPTR)fs_rd32be(p + 0);
        if (!fh) break;
        ULONG off = fs_rd32be(p + 4);
        ULONG len = fs_rd32be(p + 8);
        ULONG mode = fs_rd32be(p + 12);
        if (!dos_LockRecord(fh, off, len, mode, timeout)) {
            /* Roll back already-acquired records */
            uint8_t *rb = (uint8_t *)recArray_p;
            for (int j = 0; j < count; j++) {
                dos_UnLockRecord((BPTR)fs_rd32be(rb + 0), fs_rd32be(rb + 4), fs_rd32be(rb + 8));
                rb += 20;
            }
            return FALSE;
        }
        count++;
        p += 20;
    }
    return TRUE;
}

BOOL dos_UnLockRecords(APTR recArray_p) {
    if (!recArray_p) return FALSE;
    uint8_t *p = (uint8_t *)recArray_p;
    for (int i = 0; i < DOS_MAX_RECLOCKS; i++) {
        BPTR fh = (BPTR)fs_rd32be(p + 0);
        if (!fh) break;
        dos_UnLockRecord(fh, fs_rd32be(p + 4), fs_rd32be(p + 8));
        p += 20;
    }
    return TRUE;
}

BOOL dos_AddDosEntry(APTR dlist) {
    return dlist ? TRUE : FALSE;
}

BOOL dos_RemDosEntry(APTR dlist) {
    return dlist ? TRUE : FALSE;
}

BOOL dos_Format(const char *filesystem, const char *volumename, ULONG dostype) {
    (void)dostype;
    if (!filesystem || !volumename) { dos_set_ioerr(ERR_INVALID_COMPONENT); return FALSE; }
    return (k68_stricmp(filesystem, "RAM:") == 0 || k68_stricmp(filesystem, "RAM") == 0);
}

BPTR dos_InternalLoadSeg(BPTR fh, BPTR table, LONG *funcarray, LONG *stack) {
    (void)funcarray;
    if (stack) *stack = 16384;
    if (!fh) return 0;
    dos_fh_t *f = NULL;
    if (g_fhs) {
        dos_fh_t *cand = (dos_fh_t *)BADDR(fh);
        if (cand >= g_fhs && cand < g_fhs + DOS_MAX_FHS && cand->in_use) f = cand;
    }
    if (!f || !f->path[0]) return 0;
    if (f->pos > 0U || table != 0) {
        return hunk_load_seglist_at(f->path, (uint32_t)f->pos, table);
    }
    return dos_LoadSeg(f->path);
}

BOOL dos_InternalUnLoadSeg(BPTR seglist, APTR freefunc) {
    (void)freefunc;
    dos_UnLoadSeg(seglist);
    return TRUE;
}

/* Resident Segment List (AddSegment / FindSegment / RemSegment) */
#define DOS_MAX_RES_SEGS 64
typedef struct dos_res_seg {
    /* NDK struct Segment prefix: seg_Next(0), seg_UC(4), seg_Seg(8), seg_Name(12..) */
    BPTR  seg_Next;
    LONG  seg_UC;
    BPTR  seg_Seg;
    char  seg_Name[68];
    int   in_use;
    LONG  system;
} dos_res_seg_t;
static dos_res_seg_t g_dos_res_segs[DOS_MAX_RES_SEGS];

BOOL dos_AddSegment(const char *name, BPTR seg, LONG system) {
    if (!name || !name[0] || !seg) return FALSE;
    for (int i = 0; i < DOS_MAX_RES_SEGS; i++) {
        if (!g_dos_res_segs[i].in_use) {
            k68_memset(&g_dos_res_segs[i], 0, sizeof(g_dos_res_segs[i]));
            g_dos_res_segs[i].in_use = 1;
            g_dos_res_segs[i].seg_UC = (system < 0) ? -1 : 0;
            g_dos_res_segs[i].seg_Seg = seg;
            g_dos_res_segs[i].system = system;
            size_t l = k68_strlen(name);
            if (l > 63) l = 63;
            g_dos_res_segs[i].seg_Name[0] = (char)l;
            k68_memcpy(g_dos_res_segs[i].seg_Name + 1, name, l);
            g_dos_res_segs[i].seg_Name[1 + l] = '\0';
            return TRUE;
        }
    }
    return FALSE;
}

APTR dos_FindSegment(const char *name, APTR start, LONG system) {
    if (!name) return NULL;
    int begin = 0;
    if (start) {
        dos_res_seg_t *s = (dos_res_seg_t *)start;
        if (s >= g_dos_res_segs && s < g_dos_res_segs + DOS_MAX_RES_SEGS) {
            begin = (int)(s - g_dos_res_segs) + 1;
        }
    }
    for (int i = begin; i < DOS_MAX_RES_SEGS; i++) {
        if (!g_dos_res_segs[i].in_use) continue;
        if (system != 0 && (g_dos_res_segs[i].system < 0) != (system < 0)) continue;
        if (k68_stricmp(g_dos_res_segs[i].seg_Name + 1, name) == 0) {
            return &g_dos_res_segs[i];
        }
    }
    return NULL;
}

BOOL dos_RemSegment(APTR seg_p) {
    if (!seg_p) return FALSE;
    dos_res_seg_t *s = (dos_res_seg_t *)seg_p;
    if (s >= g_dos_res_segs && s < g_dos_res_segs + DOS_MAX_RES_SEGS && s->in_use) {
        s->in_use = 0;
        return TRUE;
    }
    return FALSE;
}

APTR dos_CliInitNewcli(APTR dp) {
    (void)dp;
    return dos_Cli();
}

APTR dos_CliInitRun(APTR dp) {
    (void)dp;
    return dos_Cli();
}

static APTR g_dos_volreq_hook = NULL;
APTR dos_VolumeRequestHook(APTR vol) {
    APTR prev = g_dos_volreq_hook;
    if (vol) g_dos_volreq_hook = vol;
    return prev;
}

LONG dos_DoShellMethodTagList(ULONG method, const struct TagItem *tags) {
    (void)method; (void)tags;
    return 0;
}

/* ScanStackToken (-1158, d1/d2): OS 3.2 v47 scanner for "$STACK:<bytes>" in hunk seglist */
LONG dos_ScanStackToken(BPTR seg_b, LONG defaultstack) {
    LONG best = (defaultstack > 0) ? defaultstack : 4096;
    if (!seg_b || !g_segs) return best;
    dos_seg_t *s = NULL;
    uint32_t raw_addr = (uint32_t)((uintptr_t)seg_b << 2);
    for (int i = 0; i < DOS_MAX_SEGS; i++) {
        if (g_segs[i].in_use && ((uint32_t)(uintptr_t)g_segs[i].buf == raw_addr ||
                                 (uint32_t)(uintptr_t)&g_segs[i] == raw_addr)) {
            s = &g_segs[i];
            break;
        }
    }
    const uint8_t *buf = s ? s->buf : (const uint8_t *)(uintptr_t)raw_addr;
    uint32_t sz = s ? s->size : 0U;
    if (!buf || sz < 8U) return best;
    if (sz > 262144U) sz = 262144U;
    for (uint32_t i = 0; i + 8U < sz; i++) {
        if (buf[i] == '$' && buf[i+1] == 'S' && buf[i+2] == 'T' &&
            buf[i+3] == 'A' && buf[i+4] == 'C' && buf[i+5] == 'K' && buf[i+6] == ':') {
            uint32_t j = i + 7U;
            while (j < sz && (buf[j] == ' ' || buf[j] == '\t')) j++;
            LONG val = 0;
            int got = 0;
            while (j < sz && buf[j] >= '0' && buf[j] <= '9') {
                val = val * 10L + (LONG)(buf[j] - '0');
                got = 1;
                j++;
            }
            if (got && val > best && val <= (16 * 1024 * 1024)) {
                best = val;
            }
        }
    }
    return best;
}
