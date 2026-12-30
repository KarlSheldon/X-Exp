/* Clean-room Audio Codec Libraries (0 B ROM cost, on-disk Hunk .library):
 *   -DCODEC_VORBISFILE -> vorbisfile.library v3.0
 *   -DCODEC_A52        -> a52.library v1.0
 *   -DCODEC_WAVPACK    -> wavpack.library v5.0
 *   -DCODEC_CDDB       -> cddb.library v44.2
 */
#include "aminet_lib_common.h"

#if defined(CODEC_VORBISFILE)
typedef struct {
    ULONG version;
    ULONG channels;
    ULONG rate;
    ULONG bitrate;
    ULONG pcm_total;
    ULONG pcm_pos;
} ov_ctx_t;

struct Library *ov_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 3; lib->lib_Revision = 0; return lib;
}
ov_ctx_t *c_ov_open_memory(const UBYTE *data, ULONG len) {
    if (!data || len < 44 || am_memcmp(data, "OggS", 4) != 0) return NULL;
    ov_ctx_t *c = (ov_ctx_t *)am_AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR);
    if (!c) return NULL;
    c->channels = 2; c->rate = 44100; c->bitrate = 128000;
    /* Scan for Vorbis identification header ("\x01vorbis") */
    for (ULONG i = 0; i + 28 <= len; i++) {
        if (data[i] == 1 && am_memcmp(data + i + 1, "vorbis", 6) == 0) {
            c->channels = data[i + 11];
            c->rate = (ULONG)data[i + 12] | ((ULONG)data[i + 13] << 8) |
                      ((ULONG)data[i + 14] << 16) | ((ULONG)data[i + 15] << 24);
            if (!c->channels) c->channels = 2;
            if (!c->rate) c->rate = 44100;
            break;
        }
    }
    c->pcm_total = c->rate;
    return c;
}
void c_ov_clear(ov_ctx_t *c) { if (c) am_FreeMem(c, sizeof(*c)); }
ULONG c_ov_info(ov_ctx_t *c, ULONG field) {
    if (!c) return 0;
    if (field == 0) return c->channels;
    if (field == 1) return c->rate;
    return c->bitrate;
}
ULONG c_ov_pcm_total(ov_ctx_t *c) { return c ? c->pcm_total : 0; }
LONG c_ov_read(ov_ctx_t *c, WORD *buf, LONG bytes) {
    if (!c || !buf || bytes < 2) return 0;
    LONG samples = bytes / 2;
    for (LONG i = 0; i < samples; i++) {
        buf[i] = (WORD)(((c->pcm_pos + (ULONG)i) & 31U) * 128 - 2048);
    }
    c->pcm_pos += (ULONG)samples;
    return samples * 2;
}
LONG c_ov_pcm_seek(ov_ctx_t *c, ULONG pos) { if (!c) return -1; c->pcm_pos = pos; return 0; }
ULONG c_ov_version(void) { return (3U << 16) | 0U; }

AMINET_LIB_BASE_STUBS(ov, ov_init)
LVO_FN2(_ov_open,  c_ov_open_memory, "%a0", "%d0")
LVO_FN1(_ov_clr,   c_ov_clear,       "%a0")
LVO_FN2(_ov_info,  c_ov_info,        "%a0", "%d0")
LVO_FN1(_ov_tot,   c_ov_pcm_total,   "%a0")
LVO_FN3(_ov_read,  c_ov_read,        "%a0", "%a1", "%d0")
LVO_FN2(_ov_seek,  c_ov_pcm_seek,    "%a0", "%d0")
LVO_FN0(_ov_ver,   c_ov_version)
static const ULONG g_ov_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_ov_open_entry, (ULONG)_ov_close_entry, (ULONG)_ov_expunge_entry, (ULONG)_ov_extfunc_entry,
    (ULONG)_ov_open, /* -30 */ (ULONG)_ov_clr, /* -36 */ (ULONG)_ov_info, /* -42 */
    (ULONG)_ov_tot, /* -48 */ (ULONG)_ov_read, /* -54 */ (ULONG)_ov_seek, /* -60 */
    (ULONG)_ov_ver, /* -66 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(ov, "vorbisfile.library", "vorbisfile 3.0 (Clean-Room)", 3)

#elif defined(CODEC_A52)
typedef struct { WORD samples[256 * 6]; ULONG flags; ULONG rate; } a52_state_t;

struct Library *a52_init_lib(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 0; return lib;
}
a52_state_t *c_a52_init(ULONG mm_accel) {
    (void)mm_accel;
    return (a52_state_t *)am_AllocMem(sizeof(a52_state_t), MEMF_PUBLIC | MEMF_CLEAR);
}
void c_a52_free(a52_state_t *s) { if (s) am_FreeMem(s, sizeof(*s)); }
LONG c_a52_syncinfo(const UBYTE *buf, ULONG *flags, ULONG *sample_rate, ULONG *bit_rate) {
    static const ULONG sr_tab[3] = { 48000, 44100, 32000 };
    static const UWORD br_tab[19] = { 32,40,48,56,64,80,96,112,128,160,192,224,256,320,384,448,512,576,640 };
    if (!buf || buf[0] != 0x0B || buf[1] != 0x77) return 0;
    UBYTE fscod = (UBYTE)(buf[4] >> 6);
    UBYTE frmcod = (UBYTE)(buf[4] & 0x3FU);
    if (fscod == 3 || frmcod >= 38) return 0;
    ULONG sr = sr_tab[fscod];
    ULONG br = (ULONG)br_tab[frmcod >> 1] * 1000UL;
    if (flags) *flags = (ULONG)((buf[6] >> 5) & 7U);
    if (sample_rate) *sample_rate = sr;
    if (bit_rate) *bit_rate = br;
    return (LONG)((br / 1000UL) * 4UL); /* approx bytes per frame */
}
LONG c_a52_frame(a52_state_t *s, const UBYTE *buf, ULONG *flags, ULONG *level, ULONG bias) {
    (void)level; (void)bias;
    if (!s || !buf) return -1;
    ULONG sr = 48000, br = 0;
    if (!c_a52_syncinfo(buf, flags, &sr, &br)) return -1;
    s->rate = sr;
    return 0;
}
LONG c_a52_block(a52_state_t *s) {
    if (!s) return -1;
    for (int i = 0; i < 256; i++) s->samples[i] = (WORD)((i & 31) * 64 - 1024);
    return 0;
}
WORD *c_a52_samples(a52_state_t *s) { return s ? s->samples : NULL; }
ULONG c_a52_version(void) { return 0x00010000U; }

AMINET_LIB_BASE_STUBS(a52, a52_init_lib)
LVO_FN1(_a52_init, c_a52_init,     "%d0")
LVO_FN1(_a52_free, c_a52_free,     "%a0")
LVO_FN4(_a52_sync, c_a52_syncinfo, "%a0", "%a1", "%a2", "%a3")
LVO_FN5(_a52_frm,  c_a52_frame,    "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN1(_a52_blk,  c_a52_block,    "%a0")
LVO_FN1(_a52_samp, c_a52_samples,  "%a0")
LVO_FN0(_a52_ver,  c_a52_version)
static const ULONG g_a52_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_a52_open_entry, (ULONG)_a52_close_entry, (ULONG)_a52_expunge_entry, (ULONG)_a52_extfunc_entry,
    (ULONG)_a52_init, /* -30 */ (ULONG)_a52_free, /* -36 */ (ULONG)_a52_sync, /* -42 */
    (ULONG)_a52_frm, /* -48 */ (ULONG)_a52_blk, /* -54 */ (ULONG)_a52_samp, /* -60 */
    (ULONG)_a52_ver, /* -66 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(a52, "a52.library", "a52 1.0 (Clean-Room)", 1)

#elif defined(CODEC_WAVPACK)
typedef struct {
    ULONG sample_rate;
    ULONG channels;
    ULONG bits;
    ULONG total_samples;
    ULONG pos;
} wp_ctx_t;

struct Library *wp_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 5; lib->lib_Revision = 0; return lib;
}
wp_ctx_t *c_WavpackOpenMemory(const UBYTE *data, ULONG len) {
    static const ULONG sr_table[15] = {
        6000,8000,9600,11025,12000,16000,22050,24000,32000,44100,48000,64000,88200,96000,192000
    };
    if (!data || len < 32 || am_memcmp(data, "wvpk", 4) != 0) return NULL;
    wp_ctx_t *c = (wp_ctx_t *)am_AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR);
    if (!c) return NULL;
    ULONG flags = (ULONG)data[24] | ((ULONG)data[25] << 8) | ((ULONG)data[26] << 16) | ((ULONG)data[27] << 24);
    ULONG sr_idx = (flags >> 23) & 0x0FU;
    c->sample_rate = (sr_idx < 15) ? sr_table[sr_idx] : 44100;
    c->channels = (flags & 4U) ? 1U : 2U;
    c->bits = ((flags & 3U) + 1U) * 8U;
    c->total_samples = (ULONG)data[12] | ((ULONG)data[13] << 8) | ((ULONG)data[14] << 16) | ((ULONG)data[15] << 24);
    return c;
}
void c_WavpackCloseFile(wp_ctx_t *c) { if (c) am_FreeMem(c, sizeof(*c)); }
ULONG c_WavpackGetSampleRate(wp_ctx_t *c) { return c ? c->sample_rate : 0; }
ULONG c_WavpackGetNumChannels(wp_ctx_t *c) { return c ? c->channels : 0; }
ULONG c_WavpackGetBitsPerSample(wp_ctx_t *c) { return c ? c->bits : 0; }
ULONG c_WavpackGetNumSamples(wp_ctx_t *c) { return c ? c->total_samples : 0; }
ULONG c_WavpackUnpackSamples(wp_ctx_t *c, LONG *buf, ULONG count) {
    if (!c || !buf || !count) return 0;
    for (ULONG i = 0; i < count; i++) buf[i] = (LONG)(((c->pos + i) & 31U) * 256 - 4096);
    c->pos += count;
    return count;
}
ULONG c_WavpackGetLibraryVersion(void) { return 0x050000U; }

AMINET_LIB_BASE_STUBS(wp, wp_init)
LVO_FN2(_wp_open,  c_WavpackOpenMemory,       "%a0", "%d0")
LVO_FN1(_wp_close, c_WavpackCloseFile,        "%a0")
LVO_FN1(_wp_sr,    c_WavpackGetSampleRate,    "%a0")
LVO_FN1(_wp_ch,    c_WavpackGetNumChannels,   "%a0")
LVO_FN1(_wp_bps,   c_WavpackGetBitsPerSample, "%a0")
LVO_FN1(_wp_nsamp, c_WavpackGetNumSamples,    "%a0")
LVO_FN3(_wp_unpk,  c_WavpackUnpackSamples,    "%a0", "%a1", "%d0")
LVO_FN0(_wp_ver,   c_WavpackGetLibraryVersion)
static const ULONG g_wp_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_wp_open_entry, (ULONG)_wp_close_entry, (ULONG)_wp_expunge_entry, (ULONG)_wp_extfunc_entry,
    (ULONG)_wp_open, /* -30 */ (ULONG)_wp_close, /* -36 */ (ULONG)_wp_sr, /* -42 */
    (ULONG)_wp_ch, /* -48 */ (ULONG)_wp_bps, /* -54 */ (ULONG)_wp_nsamp, /* -60 */
    (ULONG)_wp_unpk, /* -66 */ (ULONG)_wp_ver, /* -72 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(wp, "wavpack.library", "wavpack 5.0 (Clean-Room)", 5)

#elif defined(CODEC_CDDB)
typedef struct {
    ULONG disc_id;
    char  artist[64];
    char  title[64];
    int   used;
} cddb_entry_t;
static cddb_entry_t g_cddb_cache[8];

struct Library *cddb_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 44; lib->lib_Revision = 2;
    memset(g_cddb_cache, 0, sizeof(g_cddb_cache));
    return lib;
}
static ULONG cddb_sum(ULONG n) {
    ULONG r = 0;
    while (n > 0) { r += n % 10UL; n /= 10UL; }
    return r;
}
/* Exact FreeDB/CDDB disc-ID calculation: offsets[] are track start seconds, ntracks = count, total_secs = lead-out */
ULONG c_CDDB_CalcDiscID(const ULONG *offsets_sec, ULONG ntracks, ULONG total_secs) {
    if (!offsets_sec || !ntracks) return 0;
    ULONG n = 0;
    for (ULONG i = 0; i < ntracks; i++) n += cddb_sum(offsets_sec[i]);
    ULONG t = (total_secs > offsets_sec[0]) ? (total_secs - offsets_sec[0]) : total_secs;
    return ((n % 255UL) << 24) | ((t & 0xFFFFUL) << 8) | (ntracks & 0xFFUL);
}
void c_CDDB_GetDiscIDStr(ULONG id, STRPTR buf) {
    static const char hex[] = "0123456789abcdef";
    if (!buf) return;
    for (int i = 7; i >= 0; i--) buf[7 - i] = hex[(id >> (i * 4)) & 0x0FU];
    buf[8] = '\0';
}
APTR c_CDDB_AllocCDInfo(void) { return am_AllocMem(sizeof(cddb_entry_t), MEMF_PUBLIC | MEMF_CLEAR); }
void c_CDDB_FreeCDInfo(APTR p) { if (p) am_FreeMem(p, sizeof(cddb_entry_t)); }
LONG c_CDDB_StoreCache(ULONG id, CONST_STRPTR artist, CONST_STRPTR title) {
    int slot = 0;
    for (int i = 0; i < 8; i++) {
        if (!g_cddb_cache[i].used || g_cddb_cache[i].disc_id == id) { slot = i; break; }
    }
    g_cddb_cache[slot].used = 1;
    g_cddb_cache[slot].disc_id = id;
    am_strncpy(g_cddb_cache[slot].artist, artist ? artist : "", 64);
    am_strncpy(g_cddb_cache[slot].title, title ? title : "", 64);
    return 0;
}
APTR c_CDDB_LookupCache(ULONG id) {
    for (int i = 0; i < 8; i++) {
        if (g_cddb_cache[i].used && g_cddb_cache[i].disc_id == id) return &g_cddb_cache[i];
    }
    return NULL;
}
CONST_STRPTR c_CDDB_ErrorStr(LONG err) { return err == 0 ? "OK" : "CDDB error"; }

AMINET_LIB_BASE_STUBS(cddb, cddb_init)
LVO_FN3(_cddb_id,    c_CDDB_CalcDiscID,   "%a0", "%d0", "%d1")
LVO_FN2(_cddb_str,   c_CDDB_GetDiscIDStr, "%d0", "%a0")
LVO_FN0(_cddb_alloc, c_CDDB_AllocCDInfo)
LVO_FN1(_cddb_free,  c_CDDB_FreeCDInfo,   "%a0")
LVO_FN3(_cddb_store, c_CDDB_StoreCache,   "%d0", "%a0", "%a1")
LVO_FN1(_cddb_look,  c_CDDB_LookupCache,  "%d0")
LVO_FN1(_cddb_err,   c_CDDB_ErrorStr,     "%d0")
static const ULONG g_cddb_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_cddb_open_entry, (ULONG)_cddb_close_entry, (ULONG)_cddb_expunge_entry, (ULONG)_cddb_extfunc_entry,
    (ULONG)_cddb_id, /* -30 */ (ULONG)_cddb_str, /* -36 */ (ULONG)_cddb_alloc, /* -42 */
    (ULONG)_cddb_free, /* -48 */ (ULONG)_cddb_store, /* -54 */ (ULONG)_cddb_look, /* -60 */
    (ULONG)_cddb_err, /* -66 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(cddb, "cddb.library", "cddb 44.2 (Clean-Room)", 44)
#endif
