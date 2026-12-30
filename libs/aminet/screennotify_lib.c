/* Clean-room screennotify.library v1.0 (on-disk Amiga Hunk shared library).
 * Replaces placeholder in SYS:Libs/screennotify.library with a genuine
 * Exec client notification registry.
 * LVOs:
 *   -30 AddCloseScreenClient  -36 RemCloseScreenClient
 *   -42 AddPubScreenClient    -48 RemPubScreenClient
 *   -54 AddWorkbenchClient    -60 RemWorkbenchClient
 */
#include "aminet_lib_common.h"

#define MAX_SN_CLIENTS 32

typedef struct {
    struct MsgPort *port;
    APTR target;
    BYTE pri;
    UBYTE kind; /* 1=close, 2=pub, 3=wb */
    UBYTE used;
    UBYTE pad;
} sn_client_t;

typedef struct {
    struct Message msg;
    ULONG snm_Type;
    APTR  snm_Object;
} sn_message_t;

static sn_client_t g_clients[MAX_SN_CLIENTS];

struct Library *sn_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    memset(g_clients, 0, sizeof(g_clients));
    return lib;
}

static APTR sn_add(UBYTE kind, APTR target, struct MsgPort *port, BYTE pri) {
    if (!port) return NULL;
    int slot = -1;
    for (int i = 0; i < MAX_SN_CLIENTS; i++) {
        if (!g_clients[i].used) { slot = i; break; }
    }
    if (slot < 0) return NULL;
    /* Keep active entries packed by descending priority where safe */
    int pos = 0;
    while (pos < slot && g_clients[pos].used && g_clients[pos].pri >= pri) pos++;
    if (pos < slot) {
        for (int i = slot; i > pos; i--) g_clients[i] = g_clients[i - 1];
    } else {
        pos = slot;
    }
    g_clients[pos].used = 1;
    g_clients[pos].kind = kind;
    g_clients[pos].target = target;
    g_clients[pos].port = port;
    g_clients[pos].pri = pri;
    return &g_clients[pos];
}

static BOOL sn_rem(APTR handle) {
    for (int i = 0; i < MAX_SN_CLIENTS; i++) {
        if (&g_clients[i] == handle && g_clients[i].used) {
            g_clients[i].used = 0;
            g_clients[i].port = NULL;
            return TRUE;
        }
    }
    return FALSE;
}

static ULONG sn_notify(UBYTE kind, APTR target, ULONG ev_type) {
    ULONG sent = 0;
    for (int i = 0; i < MAX_SN_CLIENTS; i++) {
        if (!g_clients[i].used || g_clients[i].kind != kind) continue;
        if (kind == 1 && g_clients[i].target && g_clients[i].target != target) continue;
        if (!g_clients[i].port) continue;
        sn_message_t *m = (sn_message_t *)am_AllocMem(sizeof(*m), MEMF_PUBLIC | MEMF_CLEAR);
        if (!m) break;
        m->msg.mn_Length = (UWORD)sizeof(*m);
        m->snm_Type = ev_type;
        m->snm_Object = target;
        am_PutMsg(g_clients[i].port, &m->msg);
        sent++;
    }
    return sent;
}

APTR c_AddCloseScreenClient(APTR scr, struct MsgPort *port, LONG pri) { return sn_add(1, scr, port, (BYTE)pri); }
BOOL c_RemCloseScreenClient(APTR h) { return sn_rem(h); }
APTR c_AddPubScreenClient(struct MsgPort *port, LONG pri) { return sn_add(2, NULL, port, (BYTE)pri); }
BOOL c_RemPubScreenClient(APTR h) { return sn_rem(h); }
APTR c_AddWorkbenchClient(struct MsgPort *port, LONG pri) { return sn_add(3, NULL, port, (BYTE)pri); }
BOOL c_RemWorkbenchClient(APTR h) { return sn_rem(h); }
ULONG c_NotifyCloseScreen(APTR scr) { return sn_notify(1, scr, 1UL); }
ULONG c_NotifyPubScreen(APTR scr, ULONG open_flag) { return sn_notify(2, scr, open_flag ? 2UL : 3UL); }
ULONG c_NotifyWorkbench(ULONG open_flag) { return sn_notify(3, NULL, open_flag ? 4UL : 5UL); }

AMINET_LIB_BASE_STUBS(sn, sn_init)
LVO_FN3(_sn_addclose, c_AddCloseScreenClient, "%a0", "%a1", "%d0")
LVO_FN1(_sn_remclose, c_RemCloseScreenClient, "%a0")
LVO_FN2(_sn_addpub,   c_AddPubScreenClient,   "%a0", "%d0")
LVO_FN1(_sn_rempub,   c_RemPubScreenClient,   "%a0")
LVO_FN2(_sn_addwb,    c_AddWorkbenchClient,   "%a0", "%d0")
LVO_FN1(_sn_remwb,    c_RemWorkbenchClient,   "%a0")
LVO_FN1(_sn_nclose,   c_NotifyCloseScreen,    "%a0")
LVO_FN2(_sn_npub,     c_NotifyPubScreen,      "%a0", "%d0")
LVO_FN1(_sn_nwb,      c_NotifyWorkbench,      "%d0")

static const ULONG g_sn_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_sn_open_entry, (ULONG)_sn_close_entry, (ULONG)_sn_expunge_entry, (ULONG)_sn_extfunc_entry,
    (ULONG)_sn_addclose, /* -30 */
    (ULONG)_sn_remclose, /* -36 */
    (ULONG)_sn_addpub,   /* -42 */
    (ULONG)_sn_rempub,   /* -48 */
    (ULONG)_sn_addwb,    /* -54 */
    (ULONG)_sn_remwb,    /* -60 */
    (ULONG)_sn_nclose,   /* -66 NotifyCloseScreen */
    (ULONG)_sn_npub,     /* -72 NotifyPubScreen */
    (ULONG)_sn_nwb,      /* -78 NotifyWorkbench */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(sn, "screennotify.library", "screennotify 1.0 (Clean-Room)", 1)
