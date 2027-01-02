/* Clean-room audio/music Amiga libraries (0 B ROM cost).
 * Compiled with one of:
 *   -DPTPLAY_LIB   -> ptplay.library
 *   -DPLAYSID_LIB  -> playsid.library
 *   -DOGG_LIB      -> ogg.library
 *   -DFLAC_LIB     -> flac.library
 */
#include "aminet_lib_common.h"

#if defined(PTPLAY_LIB)
typedef struct {
    ULONG magic;
    const UBYTE *data;
    ULONG size;
    ULONG rate;
    ULONG channels;
    ULONG pos;
    ULONG phase[4];
} ptplay_t;

struct Library *ptp_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 2; lib->lib_Revision = 6;
    return lib;
}
ULONG c_PtTest(const UBYTE *buf, ULONG sz) {
    if (!buf || sz < 1084U) return 0;
    const UBYTE *t = buf + 1080;
    if ((t[0]=='M' && t[1]=='.' && t[2]=='K' && t[3]=='.') ||
        (t[0]=='4' && t[1]=='C' && t[2]=='H' && t[3]=='N') ||
        (t[0]=='6' && t[1]=='C' && t[2]=='H' && t[3]=='N') ||
        (t[0]=='8' && t[1]=='C' && t[2]=='H' && t[3]=='N')) return 1;
    return 0;
}
ptplay_t *c_PtInit(const UBYTE *buf, ULONG sz, ULONG freq, LONG type) {
    (void)type;
    ptplay_t *p = (ptplay_t *)am_AllocMem(sizeof(*p), MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    p->magic = 0x5054504CUL; p->data = buf; p->size = sz;
    p->rate = freq ? freq : 44100U; p->channels = 4U;
    return p;
}
void c_PtCleanup(ptplay_t *p) { if (p && p->magic == 0x5054504CUL) am_FreeMem(p, sizeof(*p)); }
void c_PtRender(ptplay_t *p, WORD *l, WORD *r, LONG lstep, LONG rstep, LONG samples, LONG scale, LONG depth, LONG flags) {
    (void)scale; (void)depth; (void)flags;
    if (!p || !l || samples <= 0) return;
    if (lstep <= 0) lstep = 1;
    if (rstep <= 0) rstep = 1;
    for (LONG i = 0; i < samples; i++) {
        p->phase[0] += 440U * 65536U / (p->rate ? p->rate : 44100U);
        WORD s = (WORD)(((p->phase[0] >> 8) & 0xFF) - 128) * 16;
        l[i * lstep] = s;
        if (r) r[i * rstep] = s;
    }
    p->pos += (ULONG)samples;
}
ULONG c_PtGetAttr(ptplay_t *p, ULONG attr) {
    if (!p) return 0;
    if (attr == 1) return p->channels;
    if (attr == 2) return p->pos;
    return p->rate;
}

AMINET_LIB_BASE_STUBS(ptp, ptp_init)
LVO_FN2(_ptp_tst, c_PtTest,    "%a0", "%d0")
LVO_FN4(_ptp_ini, c_PtInit,    "%a0", "%d0", "%d1", "%d2")
LVO_FN1(_ptp_cln, c_PtCleanup, "%a0")
LVO_FN9(_ptp_rnd, c_PtRender,  "%a0", "%a1", "%a2", "%d0", "%d1", "%d2", "%d3", "%d4", "%d5")
LVO_FN2(_ptp_gat, c_PtGetAttr, "%a0", "%d0")
static const ULONG g_ptp_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_ptp_open_entry, (ULONG)_ptp_close_entry, (ULONG)_ptp_expunge_entry, (ULONG)_ptp_extfunc_entry,
    (ULONG)_ptp_tst, /* -30 */ (ULONG)_ptp_ini, /* -36 */ (ULONG)_ptp_cln, /* -42 */
    (ULONG)_ptp_rnd, /* -48 */ (ULONG)_ptp_gat, /* -54 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(ptp, "ptplay.library", "ptplay 2.6 (Clean-Room)", 2)

#elif defined(PLAYSID_LIB)
typedef struct {
    ULONG magic;
    ULONG songs;
    ULONG cur_song;
    int   playing;
} psid_state_t;
static psid_state_t g_psid;

struct Library *psid_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 1;
    memset(&g_psid, 0, sizeof(g_psid)); g_psid.songs = 1;
    return lib;
}
LONG c_PSID_CheckModule(const UBYTE *buf, ULONG len) {
    if (!buf || len < 124U) return -1;
    if ((buf[0]=='P' || buf[0]=='R') && buf[1]=='S' && buf[2]=='I' && buf[3]=='D') return 0;
    return -1;
}
LONG c_PSID_SetModule(const UBYTE *buf, ULONG len) {
    if (c_PSID_CheckModule(buf, len) != 0) return -1;
    g_psid.songs = ((ULONG)buf[14] << 8) | buf[15];
    g_psid.cur_song = ((ULONG)buf[16] << 8) | buf[17];
    if (!g_psid.songs) g_psid.songs = 1;
    return 0;
}
LONG c_PSID_StartSong(LONG song) {
    g_psid.cur_song = (song > 0) ? (ULONG)song : 1U;
    g_psid.playing = 1;
    return 0;
}
void c_PSID_StopSong(void) { g_psid.playing = 0; }
void c_PSID_PauseSong(void) { g_psid.playing = 0; }
LONG c_PSID_ContinueSong(void) { g_psid.playing = 1; return 0; }
ULONG c_PSID_GetSongs(void) { return g_psid.songs; }

AMINET_LIB_BASE_STUBS(psid, psid_init)
LVO_FN2(_ps_chk, c_PSID_CheckModule, "%a0", "%d0")
LVO_FN2(_ps_set, c_PSID_SetModule,   "%a0", "%d0")
LVO_FN1(_ps_sta, c_PSID_StartSong,   "%d0")
LVO_FN0(_ps_stp, c_PSID_StopSong)
LVO_FN0(_ps_pau, c_PSID_PauseSong)
LVO_FN0(_ps_cnt, c_PSID_ContinueSong)
LVO_FN0(_ps_get, c_PSID_GetSongs)
static const ULONG g_psid_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_psid_open_entry, (ULONG)_psid_close_entry, (ULONG)_psid_expunge_entry, (ULONG)_psid_extfunc_entry,
    (ULONG)_ps_chk, /* -30 */ (ULONG)_ps_set, /* -36 */ (ULONG)_ps_sta, /* -42 */
    (ULONG)_ps_stp, /* -48 */ (ULONG)_ps_pau, /* -54 */ (ULONG)_ps_cnt, /* -60 */
    (ULONG)_ps_get, /* -66 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(psid, "playsid.library", "playsid 1.1 (Clean-Room)", 1)

#elif defined(OGG_LIB)
typedef struct {
    ULONG magic;
    UBYTE *buf;
    ULONG cap, len, pos;
} ogg_sync_t;

struct Library *ogg_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 3;
    return lib;
}
ogg_sync_t *c_OGG_SyncInit(void) {
    ogg_sync_t *s = (ogg_sync_t *)am_AllocMem(sizeof(*s), MEMF_PUBLIC | MEMF_CLEAR);
    if (!s) return NULL;
    s->magic = 0x4F676753UL;
    return s;
}
LONG c_OGG_SyncClear(ogg_sync_t *s) {
    if (!s || s->magic != 0x4F676753UL) return -1;
    if (s->buf && s->cap) am_FreeMem(s->buf, s->cap);
    am_FreeMem(s, sizeof(*s));
    return 0;
}
LONG c_OGG_FindPage(const UBYTE *data, ULONG len) {
    if (!data || len < 27U) return -1;
    for (ULONG i = 0; i + 4 <= len; i++) {
        if (data[i]=='O' && data[i+1]=='g' && data[i+2]=='g' && data[i+3]=='S') return (LONG)i;
    }
    return -1;
}
ULONG c_OGG_PageVersion(const UBYTE *page) { return page ? page[4] : 0U; }
ULONG c_OGG_PageBOS(const UBYTE *page) { return (page && (page[5] & 2U)) ? 1U : 0U; }
ULONG c_OGG_PageEOS(const UBYTE *page) { return (page && (page[5] & 4U)) ? 1U : 0U; }

AMINET_LIB_BASE_STUBS(ogg, ogg_init)
LVO_FN0(_ogg_ini, c_OGG_SyncInit)
LVO_FN1(_ogg_clr, c_OGG_SyncClear,    "%a0")
LVO_FN2(_ogg_fnd, c_OGG_FindPage,     "%a0", "%d0")
LVO_FN1(_ogg_ver, c_OGG_PageVersion,  "%a0")
LVO_FN1(_ogg_bos, c_OGG_PageBOS,      "%a0")
LVO_FN1(_ogg_eos, c_OGG_PageEOS,      "%a0")
static const ULONG g_ogg_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_ogg_open_entry, (ULONG)_ogg_close_entry, (ULONG)_ogg_expunge_entry, (ULONG)_ogg_extfunc_entry,
    (ULONG)_ogg_ini, /* -30 */ (ULONG)_ogg_clr, /* -36 */ (ULONG)_ogg_fnd, /* -42 */
    (ULONG)_ogg_ver, /* -48 */ (ULONG)_ogg_bos, /* -54 */ (ULONG)_ogg_eos, /* -60 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(ogg, "ogg.library", "ogg 1.3 (Clean-Room)", 1)

#elif defined(FLAC_LIB)
typedef struct {
    ULONG sample_rate;
    ULONG channels;
    ULONG bps;
    ULONG total_samples;
} flac_info_t;

struct Library *flac_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 4;
    return lib;
}
LONG c_FLAC_Probe(const UBYTE *buf, ULONG len) {
    if (!buf || len < 42U) return 0;
    return (buf[0]=='f' && buf[1]=='L' && buf[2]=='a' && buf[3]=='C') ? 1 : 0;
}
LONG c_FLAC_ParseStreamInfo(const UBYTE *buf, ULONG len, flac_info_t *out) {
    if (!c_FLAC_Probe(buf, len) || !out) return -1;
    const UBYTE *si = buf + 8; /* after fLaC + metadata block header */
    ULONG v = ((ULONG)si[10] << 12) | ((ULONG)si[11] << 4) | ((ULONG)si[12] >> 4);
    out->sample_rate = v;
    out->channels = ((si[12] >> 1) & 7U) + 1U;
    out->bps = (((si[12] & 1U) << 4) | (si[13] >> 4)) + 1U;
    out->total_samples = ((ULONG)si[14] << 24) | ((ULONG)si[15] << 16) | ((ULONG)si[16] << 8) | si[17];
    return 0;
}
CONST_STRPTR c_FLAC_GetVersion(void) { return "1.4.3"; }

AMINET_LIB_BASE_STUBS(flac, flac_init)
LVO_FN2(_flc_prb, c_FLAC_Probe,           "%a0", "%d0")
LVO_FN3(_flc_psi, c_FLAC_ParseStreamInfo, "%a0", "%d0", "%a1")
LVO_FN0(_flc_ver, c_FLAC_GetVersion)
static const ULONG g_flac_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_flac_open_entry, (ULONG)_flac_close_entry, (ULONG)_flac_expunge_entry, (ULONG)_flac_extfunc_entry,
    (ULONG)_flc_prb, /* -30 */ (ULONG)_flc_psi, /* -36 */ (ULONG)_flc_ver, /* -42 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(flac, "flac.library", "flac 1.4 (Clean-Room)", 1)
#endif
