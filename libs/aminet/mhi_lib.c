/* Clean-room mhi.library v1.5 (MPEG Hardware Interface decoder API).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-84 (10 functions).
 */
#include "aminet_lib_common.h"

#define MHIF_STOPPED 0UL
#define MHIF_PLAYING 1UL
#define MHIF_PAUSED  2UL
#define MHIF_OUT_OF_DATA 3UL

typedef struct {
    APTR  q_buf[8];
    ULONG q_len[8];
    int   q_head, q_tail;
    ULONG status;
    ULONG volume, panning, bass, treble;
    APTR  task;
    ULONG sigmask;
} mhi_handle_t;

struct Library *mhi_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 1;
    lib->lib_Revision = 5;
    return lib;
}

mhi_handle_t *c_MHIAllocDecoder(APTR task, ULONG sigmask) {
    mhi_handle_t *h = (mhi_handle_t *)am_AllocMem(sizeof(*h), MEMF_PUBLIC | MEMF_CLEAR);
    if (!h) return NULL;
    h->task = task; h->sigmask = sigmask;
    h->volume = 100; h->panning = 50; h->bass = 50; h->treble = 50;
    h->status = MHIF_STOPPED;
    return h;
}
void c_MHIFreeDecoder(mhi_handle_t *h) {
    if (h) am_FreeMem(h, sizeof(*h));
}
BOOL c_MHIQueueBuffer(mhi_handle_t *h, APTR buf, ULONG size) {
    if (!h || !buf || !size) return FALSE;
    int next = (h->q_head + 1) & 7;
    if (next == h->q_tail) return FALSE;
    h->q_buf[h->q_head] = buf;
    h->q_len[h->q_head] = size;
    h->q_head = next;
    return TRUE;
}
APTR c_MHIGetEmpty(mhi_handle_t *h) {
    if (!h || h->q_tail == h->q_head) return NULL;
    APTR b = h->q_buf[h->q_tail];
    h->q_tail = (h->q_tail + 1) & 7;
    return b;
}
ULONG c_MHIGetStatus(mhi_handle_t *h) {
    return h ? h->status : MHIF_STOPPED;
}
void c_MHIPlay(mhi_handle_t *h) { if (h) h->status = MHIF_PLAYING; }
void c_MHIStop(mhi_handle_t *h) { if (h) h->status = MHIF_STOPPED; }
void c_MHIPause(mhi_handle_t *h) {
    if (!h) return;
    h->status = (h->status == MHIF_PAUSED) ? MHIF_PLAYING : MHIF_PAUSED;
}
ULONG c_MHIQuery(ULONG query) {
    if (query == 0) return 1; /* MPEG1 */
    if (query == 1) return 1; /* Layer 3 */
    if (query == 2) return 1; /* Volume */
    if (query == 3) return 1; /* Panning */
    if (query == 4) return 1; /* Bass/Treble */
    return 0;
}
void c_MHISetParam(mhi_handle_t *h, ULONG param, ULONG val) {
    if (!h) return;
    if (param == 0) h->volume = val;
    else if (param == 1) h->panning = val;
    else if (param == 2) h->bass = val;
    else if (param == 3) h->treble = val;
}

AMINET_LIB_BASE_STUBS(mhi, mhi_init)
LVO_FN2(_mhi_alloc,  c_MHIAllocDecoder, "%a0", "%d0")
LVO_FN1(_mhi_free,   c_MHIFreeDecoder,  "%a3")
LVO_FN3(_mhi_queue,  c_MHIQueueBuffer,  "%a3", "%a0", "%d0")
LVO_FN1(_mhi_empty,  c_MHIGetEmpty,     "%a3")
LVO_FN1(_mhi_stat,   c_MHIGetStatus,    "%a3")
LVO_FN1(_mhi_play,   c_MHIPlay,         "%a3")
LVO_FN1(_mhi_stop,   c_MHIStop,         "%a3")
LVO_FN1(_mhi_pause,  c_MHIPause,        "%a3")
LVO_FN1(_mhi_query,  c_MHIQuery,        "%d1")
LVO_FN3(_mhi_setp,   c_MHISetParam,     "%a3", "%d0", "%d1")

static const ULONG g_mhi_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_mhi_open_entry, (ULONG)_mhi_close_entry, (ULONG)_mhi_expunge_entry, (ULONG)_mhi_extfunc_entry,
    (ULONG)_mhi_alloc, /* -30 */ (ULONG)_mhi_free,  /* -36 */
    (ULONG)_mhi_queue, /* -42 */ (ULONG)_mhi_empty, /* -48 */
    (ULONG)_mhi_stat,  /* -54 */ (ULONG)_mhi_play,  /* -60 */
    (ULONG)_mhi_stop,  /* -66 */ (ULONG)_mhi_pause, /* -72 */
    (ULONG)_mhi_query, /* -78 */ (ULONG)_mhi_setp,  /* -84 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(mhi, "mhi.library", "mhi 1.5 (Clean-Room)", 1)
