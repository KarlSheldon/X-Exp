/* Clean-room miamipanel.library v1.2 (on-disk Amiga Hunk shared library).
 * Tracks MiamiDX/Roadshow interface panel state. 0 B ROM cost.
 */
#include "aminet_lib_common.h"

struct PanelIf {
    int   used;
    LONG  unit;
    LONG  state;
    ULONG speed;
    ULONG flags;
    ULONG rate;
    ULONG now;
    ULONG total_in;
    ULONG total_out;
    char  name[32];
};

struct PanelStats {
    LONG  unit;
    LONG  state;
    ULONG speed;
    ULONG flags;
    ULONG rate;
    ULONG now;
    ULONG total_in;
    ULONG total_out;
};

static struct PanelIf g_pifs[8];
static LONG g_panel_inited = 0;
static ULONG g_ev_ring[16];
static int g_ev_head = 0, g_ev_tail = 0;
static struct Library *g_int = NULL;

static void mp_push_ev(ULONG code) {
    int next = (g_ev_head + 1) & 15;
    if (next == g_ev_tail) return;
    g_ev_ring[g_ev_head] = code;
    g_ev_head = next;
}

static void mp_copy(char *d, const char *s, int cap) {
    int i = 0;
    if (!d || cap <= 0) return;
    if (s) { while (i + 1 < cap && s[i]) { d[i] = s[i]; i++; } }
    d[i] = '\0';
}

LONG c_mp_init(APTR synch_fn, APTR asynch_fn, ULONG flags, APTR tags) {
    (void)synch_fn; (void)asynch_fn; (void)flags; (void)tags;
    g_panel_inited = 1;
    g_ev_head = g_ev_tail = 0;
    mp_push_ev(0x1001UL); /* init event */
    return 0;
}
void c_mp_cleanup(void) {
    g_panel_inited = 0;
    mp_push_ev(0x1002UL);
}
ULONG c_mp_get_async(void) {
    if (g_ev_tail == g_ev_head) return 0UL;
    ULONG v = g_ev_ring[g_ev_tail];
    g_ev_tail = (g_ev_tail + 1) & 15;
    return v;
}
LONG c_mp_add_if(LONG unit, const char *name, LONG state, ULONG speed, ULONG flags) {
    for (int i = 0; i < 8; i++) {
        if (!g_pifs[i].used || g_pifs[i].unit == unit) {
            memset(&g_pifs[i], 0, sizeof(g_pifs[i]));
            g_pifs[i].used = 1; g_pifs[i].unit = unit; g_pifs[i].state = state;
            g_pifs[i].speed = speed; g_pifs[i].flags = flags;
            mp_copy(g_pifs[i].name, name ? name : "eth0", 32);
            mp_push_ev(0x2000UL | ((ULONG)unit & 0xFFUL));
            return 0;
        }
    }
    return -1;
}
void c_mp_del_if(LONG unit) {
    for (int i = 0; i < 8; i++) {
        if (g_pifs[i].used && g_pifs[i].unit == unit) {
            g_pifs[i].used = 0;
            mp_push_ev(0x2100UL | ((ULONG)unit & 0xFFUL));
        }
    }
}
void c_mp_set_state(LONG unit, LONG state, ULONG speed) {
    for (int i = 0; i < 8; i++) {
        if (g_pifs[i].used && g_pifs[i].unit == unit) {
            g_pifs[i].state = state;
            g_pifs[i].speed = speed;
            mp_push_ev(0x2200UL | ((ULONG)unit & 0xFFUL));
        }
    }
}
void c_mp_report(LONG unit, ULONG rate, ULONG now, ULONG total_in, ULONG total_out) {
    for (int i = 0; i < 8; i++) {
        if (g_pifs[i].used && g_pifs[i].unit == unit) {
            g_pifs[i].rate = rate;
            g_pifs[i].now = now;
            g_pifs[i].total_in = total_in;
            g_pifs[i].total_out = total_out;
            mp_push_ev(0x2300UL | ((ULONG)unit & 0xFFUL));
            return;
        }
    }
}
void c_mp_to_front(void) {
    if (!g_sysbase) return;
    if (!g_int) g_int = am_OpenLibrary("intuition.library", 36);
    if (!g_int) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    (void)__amiga_lvo_call(g_int, -342 /* WBenchToFront */, &r);
}
ULONG c_mp_version(void) { return (1U << 16) | 2U; }
LONG c_mp_get_stats(LONG unit, struct PanelStats *out) {
    if (!out) return -1;
    for (int i = 0; i < 8; i++) {
        if (g_pifs[i].used && g_pifs[i].unit == unit) {
            out->unit = g_pifs[i].unit;
            out->state = g_pifs[i].state;
            out->speed = g_pifs[i].speed;
            out->flags = g_pifs[i].flags;
            out->rate = g_pifs[i].rate;
            out->now = g_pifs[i].now;
            out->total_in = g_pifs[i].total_in;
            out->total_out = g_pifs[i].total_out;
            return 0;
        }
    }
    return -1;
}

struct Library *miamipanel_init(struct Library *lib, APTR seglist, struct Library *sysbase) {
    (void)seglist;
    g_sysbase = sysbase;
    memset(g_pifs, 0, sizeof(g_pifs));
    g_ev_head = g_ev_tail = 0;
    lib->lib_Version = 1;
    lib->lib_Revision = 2;
    return lib;
}

AMINET_LIB_BASE_STUBS(miamipanel, miamipanel_init)
LVO_FN4(_mp_init,    c_mp_init,      "%a0", "%a1", "%d0", "%a2")
LVO_FN0(_mp_cleanup, c_mp_cleanup)
LVO_FN0(_mp_async,   c_mp_get_async)
LVO_FN5(_mp_addif,   c_mp_add_if,    "%d0", "%a0", "%d1", "%d2", "%d3")
LVO_FN1(_mp_delif,   c_mp_del_if,    "%d0")
LVO_FN3(_mp_state,   c_mp_set_state, "%d0", "%d1", "%d2")
LVO_FN5(_mp_report,  c_mp_report,    "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN0(_mp_front,   c_mp_to_front)
LVO_FN0(_mp_ver,     c_mp_version)
LVO_FN2(_mp_stats,   c_mp_get_stats, "%d0", "%a0")

static const APTR g_miamipanel_functable[] __attribute__((section(".rodata"))) = {
    (APTR)_miamipanel_open_entry,
    (APTR)_miamipanel_close_entry,
    (APTR)_miamipanel_expunge_entry,
    (APTR)_miamipanel_extfunc_entry,
    (APTR)_mp_init,    /* -30 MiamiPanelInit */
    (APTR)_mp_cleanup, /* -36 MiamiPanelCleanup */
    (APTR)_mp_async,   /* -42 MiamiPanelGetAsyncMsg */
    (APTR)_mp_addif,   /* -48 MiamiPanelAddInterface */
    (APTR)_mp_delif,   /* -54 MiamiPanelDelInterface */
    (APTR)_mp_state,   /* -60 MiamiPanelSetInterfaceState */
    (APTR)_mp_report,  /* -66 MiamiPanelInterfaceReport */
    (APTR)_mp_front,   /* -72 MiamiPanelToFront */
    (APTR)_mp_ver,     /* -78 MiamiPanelGetVersion */
    (APTR)_mp_stats,   /* -84 MiamiPanelGetInterfaceStats */
    (APTR)0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG(miamipanel, "miamipanel.library", "miamipanel 1.2 (AmI x64 MiamiDX compat)", 1)
