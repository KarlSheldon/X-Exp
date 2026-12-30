/* Clean-room ptreplay.library v6.6 (on-disk Amiga Hunk shared library).
 * Parses authentic 4-channel ProTracker M.K./M!K!/FLT4 MOD files & manages playback state.
 * LVOs: -30..-168 (24 functions matching standard ptreplay.library v6.6 ABI).
 */
#include "aminet_lib_common.h"

typedef struct {
    char  name[22];
    UWORD len_words;
    UBYTE finetune;
    UBYTE volume;
    UWORD rep_start;
    UWORD rep_len;
} pt_sample_t;

typedef struct {
    char  title[21];
    UBYTE song_len;
    UBYTE num_patterns;
    UBYTE orders[128];
    pt_sample_t samples[31];
    UBYTE *raw;
    ULONG raw_len;
    UBYTE *pat_data;
    BOOL  own_raw;
    BOOL  playing;
    BOOL  paused;
    UBYTE volume;
    UBYTE song_pos;
    UBYTE pat_pos;
    UBYTE chan_mask;
    BYTE  pri;
    APTR  sig_task;
    BYTE  sig_restart;
    BYTE  sig_continue;
    BYTE  sig_pause;
    BYTE  sig_end;
} pt_mod_t;

static struct Library *g_dos = NULL;
static LONG g_pt_pri = 0;

struct Library *pt_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 6;
    lib->lib_Revision = 6;
    g_dos = am_OpenLibrary("dos.library", 36);
    return lib;
}

static pt_mod_t *pt_parse(UBYTE *data, ULONG len, BOOL own) {
    if (!data || len < 1084U) return NULL;
    /* Verify ProTracker 4-channel signature at offset 1080 */
    const UBYTE *sig = data + 1080;
    int is_mod = ((sig[0] == 'M' && sig[1] == '.' && sig[2] == 'K' && sig[3] == '.') ||
                  (sig[0] == 'M' && sig[1] == '!' && sig[2] == 'K' && sig[3] == '!') ||
                  (sig[0] == 'F' && sig[1] == 'L' && sig[2] == 'T' && sig[3] == '4'));
    if (!is_mod) return NULL;
    pt_mod_t *m = (pt_mod_t *)am_AllocMem(sizeof(*m), MEMF_PUBLIC | MEMF_CLEAR);
    if (!m) return NULL;
    memcpy(m->title, data, 20);
    m->title[20] = '\0';
    for (int i = 0; i < 31; i++) {
        const UBYTE *s = data + 20 + i * 30;
        memcpy(m->samples[i].name, s, 22);
        m->samples[i].len_words = am_rd16be(s + 22);
        m->samples[i].finetune = s[24];
        m->samples[i].volume = s[25];
        m->samples[i].rep_start = am_rd16be(s + 26);
        m->samples[i].rep_len = am_rd16be(s + 28);
    }
    m->song_len = data[950];
    if (m->song_len == 0) m->song_len = 1;
    memcpy(m->orders, data + 952, 128);
    UBYTE maxp = 0;
    for (int i = 0; i < 128; i++) if (m->orders[i] > maxp) maxp = m->orders[i];
    m->num_patterns = (UBYTE)(maxp + 1);
    m->raw = data;
    m->raw_len = len;
    m->pat_data = data + 1084;
    m->own_raw = own;
    m->volume = 64;
    m->chan_mask = 0x0F;
    return m;
}

pt_mod_t *c_PTLoadModule(CONST_STRPTR name) {
    if (!g_dos || !name) return NULL;
    BPTR fh = am_dos_Open(g_dos, name, 1005);
    if (!fh) return NULL;
    am_dos_Seek(g_dos, fh, 0, 1);
    LONG sz = am_dos_Seek(g_dos, fh, 0, -1);
    if (sz < 1084) { am_dos_Close(g_dos, fh); return NULL; }
    UBYTE *buf = (UBYTE *)am_AllocMem((ULONG)sz, MEMF_PUBLIC);
    if (!buf) { am_dos_Close(g_dos, fh); return NULL; }
    LONG got = am_dos_Read(g_dos, fh, buf, sz);
    am_dos_Close(g_dos, fh);
    if (got != sz) { am_FreeMem(buf, (ULONG)sz); return NULL; }
    pt_mod_t *m = pt_parse(buf, (ULONG)sz, TRUE);
    if (!m) am_FreeMem(buf, (ULONG)sz);
    return m;
}
void c_PTUnloadModule(pt_mod_t *m) {
    if (!m) return;
    if (m->own_raw && m->raw) am_FreeMem(m->raw, m->raw_len);
    am_FreeMem(m, sizeof(*m));
}
ULONG c_PTPlay(pt_mod_t *m) { if (!m) return 0; m->playing = TRUE; m->paused = FALSE; return 1; }
ULONG c_PTStop(pt_mod_t *m) { if (!m) return 0; m->playing = FALSE; m->paused = FALSE; return 1; }
ULONG c_PTPause(pt_mod_t *m) { if (!m) return 0; m->paused = TRUE; return 1; }
ULONG c_PTResume(pt_mod_t *m) { if (!m) return 0; m->paused = FALSE; return 1; }
void c_PTFade(pt_mod_t *m, LONG speed) { (void)speed; if (m) m->volume = 0; }
void c_PTSetVolume(pt_mod_t *m, LONG vol) { if (m) m->volume = (UBYTE)(vol < 0 ? 0 : (vol > 64 ? 64 : vol)); }
UBYTE c_PTSongPos(pt_mod_t *m) { return m ? m->song_pos : 0; }
UBYTE c_PTSongLen(pt_mod_t *m) { return m ? m->song_len : 0; }
UBYTE c_PTSongPattern(pt_mod_t *m, ULONG pos) { return (m && pos < 128) ? m->orders[pos] : 0; }
UBYTE c_PTPatternPos(pt_mod_t *m) { return m ? m->pat_pos : 0; }
APTR c_PTPatternData(pt_mod_t *m, ULONG pat, ULONG row) {
    if (!m || !m->pat_data || pat >= m->num_patterns || row >= 64) return NULL;
    ULONG off = pat * 1024U + row * 16U;
    if (1084U + off + 16U > m->raw_len) return NULL;
    return m->pat_data + off;
}
void c_PTInstallBits(pt_mod_t *m, LONG r, LONG c, LONG p, LONG d) {
    if (!m) return;
    if (g_sysbase) {
        am_regs_t rg; memset(&rg, 0, sizeof(rg));
        rg.a[1] = 0;
        m->sig_task = (APTR)(uintptr_t)__amiga_lvo_call(g_sysbase, -294 /* FindTask */, &rg);
    }
    m->sig_restart  = (BYTE)r;
    m->sig_continue = (BYTE)c;
    m->sig_pause    = (BYTE)p;
    m->sig_end      = (BYTE)d;
}
pt_mod_t *c_PTSetupMod(UBYTE *buf) {
    if (!buf) return NULL;
    UBYTE maxp = 0;
    for (int i = 0; i < 128; i++) if (buf[952 + i] > maxp) maxp = buf[952 + i];
    ULONG total = 1084U + (ULONG)(maxp + 1U) * 1024U;
    for (int i = 0; i < 31; i++) {
        total += (ULONG)am_rd16be(buf + 20 + i * 30 + 22) * 2U;
    }
    return pt_parse(buf, total, FALSE);
}
void c_PTFreeMod(pt_mod_t *m) { c_PTUnloadModule(m); }
void c_PTStartFade(pt_mod_t *m, LONG speed) { c_PTFade(m, speed); }
void c_PTOnChannel(pt_mod_t *m, LONG ch) { if (m && ch >= 0 && ch < 4) m->chan_mask |= (UBYTE)(1U << ch); }
void c_PTOffChannel(pt_mod_t *m, LONG ch) { if (m && ch >= 0 && ch < 4) m->chan_mask &= (UBYTE)~(1U << ch); }
void c_PTSetPos(pt_mod_t *m, LONG pos) { if (m && pos >= 0 && pos < (LONG)m->song_len) m->song_pos = (UBYTE)pos; }
void c_PTSetPri(LONG pri) {
    if (pri < -128) pri = -128;
    if (pri > 127) pri = 127;
    g_pt_pri = pri;
}
LONG c_PTGetPri(void) { return g_pt_pri; }
LONG c_PTGetChan(pt_mod_t *m) { return m ? (LONG)m->chan_mask : 0; }
APTR c_PTGetSample(pt_mod_t *m, LONG num) { return (m && num >= 1 && num <= 31) ? &m->samples[num - 1] : NULL; }

LONG c_PTMixPCM(pt_mod_t *m, WORD *out_s16, LONG frames) {
    if (!m || !out_s16 || frames <= 0 || !m->pat_data) return 0;
    if (frames > 8192) frames = 8192;
    /* Locate sample data offset after all patterns */
    ULONG smp_off = 1084U + (ULONG)m->num_patterns * 1024U;
    ULONG s_base[31];
    for (int i = 0; i < 31; i++) {
        s_base[i] = smp_off;
        smp_off += (ULONG)m->samples[i].len_words * 2U;
    }
    ULONG pat = m->orders[m->song_pos];
    if (pat >= m->num_patterns) pat = 0;
    const UBYTE *rowp = m->pat_data + pat * 1024U + (ULONG)m->pat_pos * 16U;
    LONG vol_master = (LONG)m->volume;
    ULONG pos_fp[4] = { 0, 0, 0, 0 };
    ULONG step_fp[4] = { 0, 0, 0, 0 };
    LONG  sidx[4] = { -1, -1, -1, -1 };
    LONG  cvol[4] = { 0, 0, 0, 0 };
    for (int ch = 0; ch < 4; ch++) {
        if (!(m->chan_mask & (UBYTE)(1U << ch))) continue;
        ULONG off = 1084U + pat * 1024U + (ULONG)m->pat_pos * 16U + (ULONG)ch * 4U;
        if (off + 4U > m->raw_len) continue;
        const UBYTE *cell = rowp + ch * 4;
        LONG sn = (LONG)((cell[0] & 0xF0U) | (cell[2] >> 4));
        LONG per = (LONG)(((UWORD)(cell[0] & 0x0FU) << 8) | cell[1]);
        if (sn >= 1 && sn <= 31 && m->samples[sn - 1].len_words > 0) {
            sidx[ch] = sn - 1;
            cvol[ch] = (LONG)m->samples[sn - 1].volume;
            if (per < 113) per = 428;
            /* Paula NTSC/PAL approx 3546895 / (per * 22050) in 8.8 fixed point */
            step_fp[ch] = 41177U / (ULONG)per;
            if (step_fp[ch] == 0U) step_fp[ch] = 1U;
        }
    }
    for (LONG f = 0; f < frames; f++) {
        LONG acc_l = 0, acc_r = 0;
        for (int ch = 0; ch < 4; ch++) {
            LONG si = sidx[ch];
            if (si < 0) continue;
            ULONG slen = (ULONG)m->samples[si].len_words * 2U;
            ULONG idx = pos_fp[ch] >> 8;
            if (idx >= slen) {
                ULONG rep_len = (ULONG)m->samples[si].rep_len * 2U;
                if (rep_len > 2U) {
                    ULONG rep_st = (ULONG)m->samples[si].rep_start * 2U;
                    pos_fp[ch] = rep_st << 8;
                    idx = rep_st;
                } else {
                    sidx[ch] = -1;
                    continue;
                }
            }
            if (s_base[si] + idx >= m->raw_len) continue;
            LONG sv = (LONG)(BYTE)m->raw[s_base[si] + idx];
            LONG amp = (sv * cvol[ch] * vol_master) >> 6;
            if (ch == 0 || ch == 3) acc_l += amp;
            else acc_r += amp;
            pos_fp[ch] += step_fp[ch];
        }
        acc_l = (acc_l < -32768) ? -32768 : ((acc_l > 32767) ? 32767 : acc_l);
        acc_r = (acc_r < -32768) ? -32768 : ((acc_r > 32767) ? 32767 : acc_r);
        out_s16[f * 2 + 0] = (WORD)acc_l;
        out_s16[f * 2 + 1] = (WORD)acc_r;
    }
    m->pat_pos = (UBYTE)((m->pat_pos + 1U) & 63U);
    if (m->pat_pos == 0U && m->song_len > 0U) {
        m->song_pos = (UBYTE)((m->song_pos + 1U) % m->song_len);
    }
    return frames;
}

AMINET_LIB_BASE_STUBS(pt, pt_init)
LVO_FN1(_pt_load,     c_PTLoadModule,  "%a0")
LVO_FN1(_pt_unload,   c_PTUnloadModule,"%a0")
LVO_FN1(_pt_play,     c_PTPlay,        "%a0")
LVO_FN1(_pt_stop,     c_PTStop,        "%a0")
LVO_FN1(_pt_pause,    c_PTPause,       "%a0")
LVO_FN1(_pt_resume,   c_PTResume,      "%a0")
LVO_FN2(_pt_fade,     c_PTFade,        "%a0", "%d0")
LVO_FN2(_pt_setvol,   c_PTSetVolume,   "%a0", "%d0")
LVO_FN1(_pt_songpos,  c_PTSongPos,     "%a0")
LVO_FN1(_pt_songlen,  c_PTSongLen,     "%a0")
LVO_FN2(_pt_songpat,  c_PTSongPattern, "%a0", "%d0")
LVO_FN1(_pt_patpos,   c_PTPatternPos,  "%a0")
LVO_FN3(_pt_patdata,  c_PTPatternData, "%a0", "%d0", "%d1")
LVO_FN5(_pt_bits,     c_PTInstallBits, "%a0", "%d0", "%d1", "%d2", "%d3")
LVO_FN1(_pt_setup,    c_PTSetupMod,    "%a0")
LVO_FN1(_pt_free,     c_PTFreeMod,     "%a0")
LVO_FN2(_pt_sfade,    c_PTStartFade,   "%a0", "%d0")
LVO_FN2(_pt_onch,     c_PTOnChannel,   "%a0", "%d0")
LVO_FN2(_pt_offch,    c_PTOffChannel,  "%a0", "%d0")
LVO_FN2(_pt_setpos,   c_PTSetPos,      "%a0", "%d0")
LVO_FN1(_pt_setpri,   c_PTSetPri,      "%d0")
LVO_FN0(_pt_getpri,   c_PTGetPri)
LVO_FN1(_pt_getchan,  c_PTGetChan,     "%a0")
LVO_FN2(_pt_getsmp,   c_PTGetSample,   "%a0", "%d0")
LVO_FN3(_pt_mixpcm,   c_PTMixPCM,      "%a0", "%a1", "%d0")

static const ULONG g_pt_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_pt_open_entry, (ULONG)_pt_close_entry, (ULONG)_pt_expunge_entry, (ULONG)_pt_extfunc_entry,
    (ULONG)_pt_load,    /* -30 */
    (ULONG)_pt_unload,  /* -36 */
    (ULONG)_pt_play,    /* -42 */
    (ULONG)_pt_stop,    /* -48 */
    (ULONG)_pt_pause,   /* -54 */
    (ULONG)_pt_resume,  /* -60 */
    (ULONG)_pt_fade,    /* -66 */
    (ULONG)_pt_setvol,  /* -72 */
    (ULONG)_pt_songpos, /* -78 */
    (ULONG)_pt_songlen, /* -84 */
    (ULONG)_pt_songpat, /* -90 */
    (ULONG)_pt_patpos,  /* -96 */
    (ULONG)_pt_patdata, /* -102 */
    (ULONG)_pt_bits,    /* -108 */
    (ULONG)_pt_setup,   /* -114 */
    (ULONG)_pt_free,    /* -120 */
    (ULONG)_pt_sfade,   /* -126 */
    (ULONG)_pt_onch,    /* -132 */
    (ULONG)_pt_offch,   /* -138 */
    (ULONG)_pt_setpos,  /* -144 */
    (ULONG)_pt_setpri,  /* -150 */
    (ULONG)_pt_getpri,  /* -156 */
    (ULONG)_pt_getchan, /* -162 */
    (ULONG)_pt_getsmp,  /* -168 */
    (ULONG)_pt_mixpcm,  /* -174 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(pt, "ptreplay.library", "ptreplay 6.6 (Clean-Room)", 6)
