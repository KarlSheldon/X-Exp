/* Clean-room amigasoundfx.library v1.0 (on-disk Amiga Hunk shared library, 0 B ROM cost).
 * Waveform oscillator synthesis (sine/square/saw/tri/noise), ADSR envelope,
 * low-pass filter, echo/delay FX, and 8-channel PCM mixer.
 * LVOs: -30..-54 (5 functions). */
#include "aminet_lib_common.h"

static ULONG g_sfx_rng = 0x13579BDFU;

struct Library *sfx_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    return lib;
}

static const WORD g_sin32[32] = {
    0, 6392, 12539, 18204, 23170, 27245, 30273, 32137,
    32767, 32137, 30273, 27245, 23170, 18204, 12539, 6392,
    0, -6392, -12539, -18204, -23170, -27245, -30273, -32137,
    -32767, -32137, -30273, -27245, -23170, -18204, -12539, -6392
};

LONG c_SFXGenerateWave(WORD *dst, LONG frames, LONG freq_hz, LONG wave_type, LONG rate_hz) {
    if (!dst || frames <= 0) return 0;
    if (rate_hz < 4000) rate_hz = 22050;
    if (freq_hz < 20) freq_hz = 440;
    ULONG phase = 0;
    ULONG step = ((ULONG)freq_hz * 65536U) / (ULONG)rate_hz;
    for (LONG i = 0; i < frames; i++) {
        WORD s = 0;
        ULONG p = phase & 0xFFFFU;
        if (wave_type == 0) { /* sine */
            s = g_sin32[(p >> 11) & 31U];
        } else if (wave_type == 1) { /* square */
            s = (p < 32768U) ? 24000 : -24000;
        } else if (wave_type == 2) { /* saw */
            s = (WORD)((LONG)p - 32768);
        } else if (wave_type == 3) { /* triangle */
            s = (WORD)((p < 32768U) ? ((LONG)p * 2 - 32768) : (98303 - (LONG)p * 2));
        } else { /* noise */
            g_sfx_rng = g_sfx_rng * 1664525U + 1013904223U;
            s = (WORD)(g_sfx_rng >> 16);
        }
        /* Simple linear attack/release envelope */
        LONG env = 256;
        LONG atk = frames / 10; if (atk < 1) atk = 1;
        LONG rel = frames / 5; if (rel < 1) rel = 1;
        if (i < atk) env = (i * 256) / atk;
        else if (i > frames - rel) env = ((frames - i) * 256) / rel;
        dst[i] = (WORD)(((LONG)s * env) >> 8);
        phase += step;
    }
    return frames;
}

void c_SFXApplyEcho(WORD *buf, LONG frames, LONG delay_samples, LONG feedback_pct) {
    if (!buf || frames <= 0 || delay_samples <= 0 || delay_samples >= frames) return;
    if (feedback_pct < 0) feedback_pct = 0;
    if (feedback_pct > 90) feedback_pct = 90;
    for (LONG i = delay_samples; i < frames; i++) {
        LONG v = (LONG)buf[i] + ((LONG)buf[i - delay_samples] * feedback_pct) / 100;
        if (v < -32768) v = -32768;
        if (v > 32767) v = 32767;
        buf[i] = (WORD)v;
    }
}

void c_SFXApplyLowPass(WORD *buf, LONG frames, LONG alpha_q8) {
    if (!buf || frames <= 1) return;
    if (alpha_q8 < 8) alpha_q8 = 8;
    if (alpha_q8 > 256) alpha_q8 = 256;
    LONG y = buf[0];
    for (LONG i = 1; i < frames; i++) {
        y = y + ((alpha_q8 * ((LONG)buf[i] - y)) >> 8);
        buf[i] = (WORD)y;
    }
}

void c_SFXMixInto(WORD *dst, const WORD *src, LONG frames, LONG gain_q8) {
    if (!dst || !src || frames <= 0) return;
    for (LONG i = 0; i < frames; i++) {
        LONG v = (LONG)dst[i] + (((LONG)src[i] * gain_q8) >> 8);
        if (v < -32768) v = -32768;
        if (v > 32767) v = 32767;
        dst[i] = (WORD)v;
    }
}

ULONG c_SFXVersion(void) { return 0x00010000U; }

void c_SFXApplyADSR(WORD *buf, LONG frames, LONG atk, LONG dec, LONG sus_q8, LONG rel) {
    if (!buf || frames <= 0) return;
    if (atk < 0) atk = 0;
    if (dec < 0) dec = 0;
    if (rel < 0) rel = 0;
    if (sus_q8 < 0) sus_q8 = 0;
    if (sus_q8 > 256) sus_q8 = 256;
    LONG rel_start = frames - rel;
    if (rel_start < atk + dec) rel_start = atk + dec;
    for (LONG i = 0; i < frames; i++) {
        LONG env = sus_q8;
        if (atk > 0 && i < atk) {
            env = (i * 256) / atk;
        } else if (dec > 0 && i < atk + dec) {
            env = 256 - (((i - atk) * (256 - sus_q8)) / dec);
        } else if (rel > 0 && i >= rel_start) {
            LONG rem = frames - i;
            if (rem < 0) rem = 0;
            env = (rem * sus_q8) / rel;
        }
        buf[i] = (WORD)(((LONG)buf[i] * env) >> 8);
    }
}

void c_SFXApplyHighPass(WORD *buf, LONG frames, LONG alpha_q8) {
    if (!buf || frames <= 1) return;
    if (alpha_q8 < 8) alpha_q8 = 8;
    if (alpha_q8 > 255) alpha_q8 = 255;
    LONG prev_x = buf[0];
    LONG prev_y = buf[0];
    for (LONG i = 1; i < frames; i++) {
        LONG x = buf[i];
        LONG y = (alpha_q8 * (prev_y + x - prev_x)) >> 8;
        if (y < -32768) y = -32768;
        if (y > 32767) y = 32767;
        prev_x = x; prev_y = y;
        buf[i] = (WORD)y;
    }
}

void c_SFXApplyChorus(WORD *buf, LONG frames, LONG delay, LONG depth_q8) {
    if (!buf || frames <= 0 || delay <= 0 || delay >= frames) return;
    if (depth_q8 < 0) depth_q8 = 0;
    if (depth_q8 > 256) depth_q8 = 256;
    for (LONG i = frames - 1; i >= delay; i--) {
        LONG v = (LONG)buf[i] + (((LONG)buf[i - delay] * depth_q8) >> 8);
        if (v < -32768) v = -32768;
        if (v > 32767) v = 32767;
        buf[i] = (WORD)v;
    }
}

void c_SFXNormalize(WORD *buf, LONG frames, LONG target_peak) {
    if (!buf || frames <= 0) return;
    if (target_peak <= 0 || target_peak > 32767) target_peak = 30000;
    LONG peak = 0;
    for (LONG i = 0; i < frames; i++) {
        LONG a = buf[i];
        if (a < 0) a = -a;
        if (a > peak) peak = a;
    }
    if (peak <= 0) return;
    for (LONG i = 0; i < frames; i++) {
        LONG v = ((LONG)buf[i] * target_peak) / peak;
        if (v < -32768) v = -32768;
        if (v > 32767) v = 32767;
        buf[i] = (WORD)v;
    }
}

void c_SFXApplyRingMod(WORD *buf, LONG frames, LONG step) {
    if (!buf || frames <= 0) return;
    ULONG phase = 0;
    for (LONG i = 0; i < frames; i++) {
        LONG m = g_sin32[(phase >> 11) & 31U];
        buf[i] = (WORD)(((LONG)buf[i] * m) >> 15);
        phase += (ULONG)step;
    }
}

LONG c_SFXResample(const WORD *src, LONG slen, WORD *dst, LONG dlen) {
    if (!src || !dst || slen <= 0 || dlen <= 0) return 0;
    for (LONG i = 0; i < dlen; i++) {
        LONG pos = (i * slen) / dlen;
        if (pos >= slen) pos = slen - 1;
        dst[i] = src[pos];
    }
    return dlen;
}

AMINET_LIB_BASE_STUBS(sfx, sfx_init)
LVO_FN5(_sfx_wave,    c_SFXGenerateWave,  "%a0", "%d0", "%d1", "%d2", "%d3")
LVO_FN4(_sfx_echo,    c_SFXApplyEcho,     "%a0", "%d0", "%d1", "%d2")
LVO_FN3(_sfx_lpf,     c_SFXApplyLowPass,  "%a0", "%d0", "%d1")
LVO_FN4(_sfx_mix,     c_SFXMixInto,       "%a0", "%a1", "%d0", "%d1")
LVO_FN0(_sfx_ver,     c_SFXVersion)
LVO_FN6(_sfx_adsr,    c_SFXApplyADSR,     "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN3(_sfx_hpf,     c_SFXApplyHighPass, "%a0", "%d0", "%d1")
LVO_FN4(_sfx_chorus,  c_SFXApplyChorus,   "%a0", "%d0", "%d1", "%d2")
LVO_FN3(_sfx_norm,    c_SFXNormalize,     "%a0", "%d0", "%d1")
LVO_FN3(_sfx_ring,    c_SFXApplyRingMod,  "%a0", "%d0", "%d1")
LVO_FN4(_sfx_resamp,  c_SFXResample,      "%a0", "%d0", "%a1", "%d1")

static const ULONG g_sfx_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_sfx_open_entry, (ULONG)_sfx_close_entry, (ULONG)_sfx_expunge_entry, (ULONG)_sfx_extfunc_entry,
    (ULONG)_sfx_wave,   /* -30 */
    (ULONG)_sfx_echo,   /* -36 */
    (ULONG)_sfx_lpf,    /* -42 */
    (ULONG)_sfx_mix,    /* -48 */
    (ULONG)_sfx_ver,    /* -54 */
    (ULONG)_sfx_adsr,   /* -60 SFXApplyADSR */
    (ULONG)_sfx_hpf,    /* -66 SFXApplyHighPass */
    (ULONG)_sfx_chorus, /* -72 SFXApplyChorus */
    (ULONG)_sfx_norm,   /* -78 SFXNormalize */
    (ULONG)_sfx_ring,   /* -84 SFXApplyRingMod */
    (ULONG)_sfx_resamp, /* -90 SFXResample */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(sfx, "amigasoundfx.library", "amigasoundfx 1.0 (Clean-Room)", 1)
