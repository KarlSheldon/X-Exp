/* Clean-room fifo.library v38.4 (on-disk Amiga Hunk shared library).
 * Compatible with Matt Dillon's public fifo.library ABI (6 LVOs: -30..-60):
 *   -30 OpenFifo(d0=name, d1=bytes, a0=flags)
 *   -36 CloseFifo(d0=fifo, d1=flags)
 *   -42 ReadFifo(d0=fifo, d1=buf_ptr_out, a0=bytes_consumed)
 *   -48 WriteFifo(d0=fifo, d1=buf, a0=bytes)
 *   -54 RequestFifo(d0=fifo, d1=msg, a0=req)
 *   -60 BufSizeFifo(d0=fifo)
 * 0 B ROM cost — staged into SYS:Libs/fifo.library.
 */
#include "aminet_lib_common.h"

#define FIFOF_READ      0x00000100UL
#define FIFOF_WRITE     0x00000200UL
#define FIFOF_NORMAL    0x00000400UL
#define FIFOF_NBIO      0x00000800UL
#define FIFOF_KEEPIFD   0x00002000UL
#define FIFOF_EOF       0x00004000UL
#define FIFOF_RREQUIRED 0x00008000UL

#define FREQ_RPEND  1L
#define FREQ_WAVAIL 2L
#define FREQ_ABORT  3L

#define FIFO_MAX_PIPES   16
#define FIFO_MAX_HANDLES 32
#define FIFO_DEFAULT_CAP 8192U
#define FIFO_MAX_CAP     65536U

typedef struct fifo_pipe {
    int    in_use;
    char   name[48];
    UBYTE *buf;
    ULONG  cap;
    ULONG  rpos;
    ULONG  wpos;
    ULONG  count;
    LONG   readers;
    LONG   writers;
    struct Message *pend_r;
    struct Message *pend_w;
} fifo_pipe_t;

typedef struct fifo_han {
    ULONG magic; /* 'FFOH' */
    int   in_use;
    int   pipe_id;
    ULONG flags;
    UBYTE *peek_buf;
    ULONG  peek_cap;
} fifo_han_t;

#define FFOH_MAGIC 0x46464F48UL

static fifo_pipe_t g_pipes[FIFO_MAX_PIPES];
static fifo_han_t  g_hans[FIFO_MAX_HANDLES];

static void fifo_reply(struct Message *msg) {
    if (!msg || !msg->mn_ReplyPort) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)msg;
    (void)__amiga_lvo_call(g_sysbase, -378 /* ReplyMsg */, &r);
}

struct Library *fifo_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 38;
    lib->lib_Revision = 4;
    memset(g_pipes, 0, sizeof(g_pipes));
    memset(g_hans, 0, sizeof(g_hans));
    return lib;
}

static int fifo_find_or_alloc_pipe(CONST_STRPTR name, ULONG bytes) {
    int free_idx = -1;
    for (int i = 0; i < FIFO_MAX_PIPES; i++) {
        if (g_pipes[i].in_use && am_stricmp(g_pipes[i].name, name) == 0) return i;
        if (!g_pipes[i].in_use && free_idx < 0) free_idx = i;
    }
    if (free_idx < 0) return -1;
    ULONG cap = bytes ? bytes : FIFO_DEFAULT_CAP;
    if (cap < 256U) cap = 256U;
    if (cap > FIFO_MAX_CAP) cap = FIFO_MAX_CAP;
    UBYTE *buf = (UBYTE *)am_AllocMem(cap, MEMF_PUBLIC | MEMF_CLEAR);
    if (!buf) return -1;
    memset(&g_pipes[free_idx], 0, sizeof(g_pipes[free_idx]));
    g_pipes[free_idx].in_use = 1;
    am_strncpy(g_pipes[free_idx].name, name, sizeof(g_pipes[free_idx].name));
    g_pipes[free_idx].buf = buf;
    g_pipes[free_idx].cap = cap;
    return free_idx;
}

/* LVO -30: OpenFifo(d0=name, d1=bytes, a0=flags) -> FifoHan */
APTR c_OpenFifo(CONST_STRPTR name, LONG bytes, ULONG flags) {
    if (!name || !name[0]) return NULL;
    int pid = fifo_find_or_alloc_pipe(name, bytes > 0 ? (ULONG)bytes : FIFO_DEFAULT_CAP);
    if (pid < 0) return NULL;
    if ((flags & FIFOF_RREQUIRED) && g_pipes[pid].readers == 0 && !(flags & FIFOF_READ)) {
        return NULL;
    }
    for (int i = 0; i < FIFO_MAX_HANDLES; i++) {
        if (!g_hans[i].in_use) {
            fifo_han_t *h = &g_hans[i];
            memset(h, 0, sizeof(*h));
            h->magic = FFOH_MAGIC;
            h->in_use = 1;
            h->pipe_id = pid;
            h->flags = flags;
            if (flags & FIFOF_READ) g_pipes[pid].readers++;
            if (flags & FIFOF_WRITE) g_pipes[pid].writers++;
            return h;
        }
    }
    return NULL;
}

/* LVO -36: CloseFifo(d0=fifo, d1=flags) */
void c_CloseFifo(APTR fifo, ULONG flags) {
    fifo_han_t *h = (fifo_han_t *)fifo;
    if (!h || h->magic != FFOH_MAGIC || !h->in_use) return;
    int pid = h->pipe_id;
    if (pid >= 0 && pid < FIFO_MAX_PIPES && g_pipes[pid].in_use) {
        fifo_pipe_t *p = &g_pipes[pid];
        if ((h->flags & FIFOF_READ) && p->readers > 0) p->readers--;
        if ((h->flags & FIFOF_WRITE) && p->writers > 0) p->writers--;
        if (p->pend_r) { struct Message *m = p->pend_r; p->pend_r = NULL; fifo_reply(m); }
        if (p->pend_w) { struct Message *m = p->pend_w; p->pend_w = NULL; fifo_reply(m); }
        if (p->readers == 0 && p->writers == 0 && (p->count == 0 || !(flags & FIFOF_KEEPIFD))) {
            if (p->buf && p->cap) am_FreeMem(p->buf, p->cap);
            memset(p, 0, sizeof(*p));
        }
    }
    if (h->peek_buf && h->peek_cap) am_FreeMem(h->peek_buf, h->peek_cap);
    h->magic = 0;
    h->in_use = 0;
}

/* LVO -42: ReadFifo(d0=fifo, d1=char **buf_out, a0=bytes_consumed) -> available */
LONG c_ReadFifo(APTR fifo, UBYTE **buf_out, LONG consumed) {
    fifo_han_t *h = (fifo_han_t *)fifo;
    if (!h || h->magic != FFOH_MAGIC || !h->in_use) return -1;
    fifo_pipe_t *p = &g_pipes[h->pipe_id];
    if (!p->in_use || !p->buf) return -1;

    if (consumed > 0) {
        ULONG c = ((ULONG)consumed > p->count) ? p->count : (ULONG)consumed;
        p->rpos = (p->rpos + c) % p->cap;
        p->count -= c;
        if (p->pend_w && p->count < p->cap) {
            struct Message *m = p->pend_w; p->pend_w = NULL; fifo_reply(m);
        }
    }
    if (p->count == 0) {
        if (buf_out) *buf_out = NULL;
        return (p->writers == 0) ? 0 : 0;
    }
    if (!buf_out) return (LONG)p->count;

    /* Return contiguous slice directly if not wrapped; otherwise linearize */
    ULONG contig = p->cap - p->rpos;
    if (contig >= p->count) {
        *buf_out = p->buf + p->rpos;
        return (LONG)p->count;
    }
    if (!h->peek_buf || h->peek_cap < p->count) {
        if (h->peek_buf && h->peek_cap) am_FreeMem(h->peek_buf, h->peek_cap);
        h->peek_cap = p->cap;
        h->peek_buf = (UBYTE *)am_AllocMem(h->peek_cap, MEMF_PUBLIC);
        if (!h->peek_buf) {
            *buf_out = p->buf + p->rpos;
            return (LONG)contig;
        }
    }
    memcpy(h->peek_buf, p->buf + p->rpos, contig);
    memcpy(h->peek_buf + contig, p->buf, p->count - contig);
    *buf_out = h->peek_buf;
    return (LONG)p->count;
}

/* LVO -48: WriteFifo(d0=fifo, d1=buf, a0=bytes) -> bytes written */
LONG c_WriteFifo(APTR fifo, const UBYTE *buf, LONG bytes) {
    fifo_han_t *h = (fifo_han_t *)fifo;
    if (!h || h->magic != FFOH_MAGIC || !h->in_use) return -1;
    fifo_pipe_t *p = &g_pipes[h->pipe_id];
    if (!p->in_use || !p->buf) return -1;
    if (!buf || bytes <= 0) return 0;

    LONG wr = 0;
    while (wr < bytes && p->count < p->cap) {
        p->buf[p->wpos] = buf[wr++];
        p->wpos = (p->wpos + 1U) % p->cap;
        p->count++;
    }
    if (wr > 0 && p->pend_r) {
        struct Message *m = p->pend_r; p->pend_r = NULL; fifo_reply(m);
    }
    return wr;
}

/* LVO -54: RequestFifo(d0=fifo, d1=msg, a0=req) */
void c_RequestFifo(APTR fifo, struct Message *msg, LONG req) {
    fifo_han_t *h = (fifo_han_t *)fifo;
    if (!h || h->magic != FFOH_MAGIC || !h->in_use || !msg) return;
    fifo_pipe_t *p = &g_pipes[h->pipe_id];
    if (!p->in_use) { fifo_reply(msg); return; }

    if (req == FREQ_ABORT) {
        if (p->pend_r) { struct Message *m = p->pend_r; p->pend_r = NULL; fifo_reply(m); }
        if (p->pend_w) { struct Message *m = p->pend_w; p->pend_w = NULL; fifo_reply(m); }
        fifo_reply(msg);
    } else if (req == FREQ_RPEND) {
        if (p->count > 0 || p->writers == 0) fifo_reply(msg);
        else p->pend_r = msg;
    } else if (req == FREQ_WAVAIL) {
        if (p->count < p->cap) fifo_reply(msg);
        else p->pend_w = msg;
    } else {
        fifo_reply(msg);
    }
}

/* LVO -60: BufSizeFifo(d0=fifo) -> cap */
LONG c_BufSizeFifo(APTR fifo) {
    fifo_han_t *h = (fifo_han_t *)fifo;
    if (!h || h->magic != FFOH_MAGIC || !h->in_use) return 0;
    fifo_pipe_t *p = &g_pipes[h->pipe_id];
    return p->in_use ? (LONG)p->cap : 0;
}

AMINET_LIB_BASE_STUBS(fifo, fifo_init)
LVO_FN3(_fifo_open,    c_OpenFifo,    "%d0", "%d1", "%a0")
LVO_FN2(_fifo_close,   c_CloseFifo,   "%d0", "%d1")
LVO_FN3(_fifo_read,    c_ReadFifo,    "%d0", "%d1", "%a0")
LVO_FN3(_fifo_write,   c_WriteFifo,   "%d0", "%d1", "%a0")
LVO_FN3(_fifo_request, c_RequestFifo, "%d0", "%d1", "%a0")
LVO_FN1(_fifo_bufsize, c_BufSizeFifo, "%d0")

static const ULONG g_fifo_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_fifo_open_entry, (ULONG)_fifo_close_entry, (ULONG)_fifo_expunge_entry, (ULONG)_fifo_extfunc_entry,
    (ULONG)_fifo_open,    /* -30 */
    (ULONG)_fifo_close,   /* -36 */
    (ULONG)_fifo_read,    /* -42 */
    (ULONG)_fifo_write,   /* -48 */
    (ULONG)_fifo_request, /* -54 */
    (ULONG)_fifo_bufsize, /* -60 */
    0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG(fifo, "fifo.library",
                  "fifo 38.4 (28.12.2026) AmI x64 Clean-Room\r\n", 38)
