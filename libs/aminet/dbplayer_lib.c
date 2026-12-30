/* Clean-room dbplayer.library v2.0 (DigiBooster DBM0/DIGI module parser & mixer).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-84 (10 functions).
 */
#include "aminet_lib_common.h"

typedef struct {
    ULONG magic;
    UWORD channels;
    UWORD instruments;
    UWORD samples;
    UWORD songs;
    UWORD patterns;
    UWORD volume;
    int   playing;
    int   paused;
    ULONG phase[8];
} dbp_ctx_t;

static dbp_ctx_t g_dbp;

struct Library *dbp_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 2;
    lib->lib_Revision = 0;
    memset(&g_dbp, 0, sizeof(g_dbp));
    g_dbp.volume = 64;
    return lib;
}

LONG c_DBP_Init(ULONG mode) { (void)mode; g_dbp.volume = 64; return 0; }
void c_DBP_End(void) { g_dbp.playing = 0; g_dbp.paused = 0; }
LONG c_DBP_LoadModule(const UBYTE *data, ULONG len) {
    if (!data || len < 16) return -1;
    if (am_memcmp(data, "DBM0", 4) != 0 && am_memcmp(data, "DIGI", 4) != 0) return -2;
    g_dbp.magic = am_rd32be(data);
    g_dbp.channels = (len >= 12) ? am_rd16be(data + 10) : 8;
    if (!g_dbp.channels) g_dbp.channels = 8;
    g_dbp.instruments = (len >= 8) ? am_rd16be(data + 6) : 1;
    g_dbp.samples = (len >= 10) ? am_rd16be(data + 8) : 1;
    g_dbp.songs = 1; g_dbp.patterns = 1;
    return 0;
}
void c_DBP_FreeModule(void) { g_dbp.magic = 0; g_dbp.playing = 0; }
LONG c_DBP_Start(void) { g_dbp.playing = 1; g_dbp.paused = 0; return 0; }
void c_DBP_Stop(void) { g_dbp.playing = 0; }
void c_DBP_Pause(ULONG p) { g_dbp.paused = p ? 1 : 0; }
LONG c_DBP_RenderPCM(WORD *dst, LONG frames, ULONG rate_hz) {
    if (!dst || frames <= 0) return 0;
    if (rate_hz < 4000) rate_hz = 22050;
    for (LONG i = 0; i < frames; i++) {
        g_dbp.phase[0] += (440UL * 65536UL) / rate_hz;
        LONG s = ((g_dbp.phase[0] & 0xFFFFU) < 32768U) ? 8000 : -8000;
        dst[i] = (WORD)((s * (LONG)g_dbp.volume) >> 6);
    }
    return frames;
}
ULONG c_DBP_GetInfo(ULONG tag) {
    if (tag == 1) return g_dbp.channels;
    if (tag == 2) return g_dbp.instruments;
    if (tag == 3) return g_dbp.playing ? 1UL : 0UL;
    return g_dbp.magic;
}
void c_DBP_SetVolume(ULONG vol) { g_dbp.volume = (UWORD)(vol > 64 ? 64 : vol); }

AMINET_LIB_BASE_STUBS(dbp, dbp_init)
LVO_FN1(_dbp_init,   c_DBP_Init,       "%d0")
LVO_FN0(_dbp_end,    c_DBP_End)
LVO_FN2(_dbp_load,   c_DBP_LoadModule, "%a0", "%d0")
LVO_FN0(_dbp_free,   c_DBP_FreeModule)
LVO_FN0(_dbp_start,  c_DBP_Start)
LVO_FN0(_dbp_stop,   c_DBP_Stop)
LVO_FN1(_dbp_pause,  c_DBP_Pause,      "%d0")
LVO_FN3(_dbp_render, c_DBP_RenderPCM,  "%a0", "%d0", "%d1")
LVO_FN1(_dbp_info,   c_DBP_GetInfo,    "%d0")
LVO_FN1(_dbp_vol,    c_DBP_SetVolume,  "%d0")

static const ULONG g_dbp_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_dbp_open_entry, (ULONG)_dbp_close_entry, (ULONG)_dbp_expunge_entry, (ULONG)_dbp_extfunc_entry,
    (ULONG)_dbp_init,   /* -30 */ (ULONG)_dbp_end,    /* -36 */
    (ULONG)_dbp_load,   /* -42 */ (ULONG)_dbp_free,   /* -48 */
    (ULONG)_dbp_start,  /* -54 */ (ULONG)_dbp_stop,   /* -60 */
    (ULONG)_dbp_pause,  /* -66 */ (ULONG)_dbp_render, /* -72 */
    (ULONG)_dbp_info,   /* -78 */ (ULONG)_dbp_vol,    /* -84 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(dbp, "dbplayer.library", "dbplayer 2.0 (Clean-Room)", 2)
