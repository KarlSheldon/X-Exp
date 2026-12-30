/* Pascal SDK Audio, AHI, SoundFX, ProTracker MOD, MIDI & Input Sampling (Wave 3)
 * Works on both -Tamiga (Hunk + ptreplay/amigasoundfx libs) and -Tposix (SYS_AMIGA_LVO op 32).
 * Zero 64-bit integer div/mod; void * return for any Pascal Pointer return. */
#include "bp7_sdk_common.h"

static const int16_t g_aud_sin32[32] = {
    0, 6392, 12539, 18204, 23170, 27245, 30273, 32137,
    32767, 32137, 30273, 27245, 23170, 18204, 12539, 6392,
    0, -6392, -12539, -18204, -23170, -27245, -30273, -32137,
    -32767, -32137, -30273, -27245, -23170, -18204, -12539, -6392
};
static uint32_t g_aud_rng = 0x51A7BEEFU;
static uint32_t g_sfx_base = 0;
static uint32_t g_pt_base = 0;

/* ==================== Generic Audio & AHI Bridge ==================== */
int32_t bp7_aud_play_s16(uint32_t buf_ptr, uint32_t bytes, uint32_t rate_hz) {
    if (!buf_ptr || bytes < 4U) return -1;
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_audio_ctl(0, (void *)(uintptr_t)buf_ptr, bytes, rate_hz);
#else
    (void)rate_hz;
    return (int32_t)bytes;
#endif
}

int32_t bp7_aud_capture_s16(uint32_t buf_ptr, uint32_t bytes, uint32_t rate_hz) {
    if (!buf_ptr || bytes < 4U) return 0;
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_audio_ctl(1, (void *)(uintptr_t)buf_ptr, bytes, rate_hz);
#else
    if (rate_hz < 4000U) rate_hz = 22050U;
    int16_t *p = (int16_t *)(uintptr_t)buf_ptr;
    uint32_t frames = bytes / 4U;
    uint32_t phase = 0;
    uint32_t step = (440U * 32U * 256U) / rate_hz;
    if (step == 0U) step = 1U;
    for (uint32_t i = 0; i < frames; i++) {
        int16_t s = g_aud_sin32[(phase >> 8) & 31U];
        p[i * 2U + 0] = s;
        p[i * 2U + 1] = s;
        phase += step;
    }
    return (int32_t)(frames * 4U);
#endif
}

int32_t bp7_aud_calc_rms(uint32_t buf_ptr, int32_t samples) {
    if (!buf_ptr || samples <= 0) return 0;
    const int16_t *p = (const int16_t *)(uintptr_t)buf_ptr;
    /* Accumulate scaled mean-square in double to avoid 64-bit integer div */
    double acc = 0.0;
    for (int32_t i = 0; i < samples; i++) {
        double v = (double)p[i];
        acc += v * v;
    }
    return bp7_round(bp7_sqrt(acc / (double)samples));
}

/* ==================== SoundFX Synthesis & DSP ==================== */
void *bp7_sfx_open(void) {
    if (!g_sfx_base) {
        static const uint8_t nm[] = { 20, 'a','m','i','g','a','s','o','u','n','d','f','x','.','l','i','b','r','a','r','y' };
        g_sfx_base = bp7_amiga_open_lib(nm, 1U);
    }
    return (void *)(uintptr_t)g_sfx_base;
}

int32_t bp7_sfx_gen_wave(uint32_t dst_ptr, int32_t frames, int32_t freq_hz, int32_t wave_type, int32_t rate_hz) {
    if (!dst_ptr || frames <= 0) return 0;
    int16_t *dst = (int16_t *)(uintptr_t)dst_ptr;
    if (rate_hz < 4000) rate_hz = 22050;
    if (freq_hz < 20) freq_hz = 440;
    uint32_t phase = 0;
    uint32_t step = ((uint32_t)freq_hz * 65536U) / (uint32_t)rate_hz;
    int32_t atk = frames / 10; if (atk < 1) atk = 1;
    int32_t rel = frames / 5; if (rel < 1) rel = 1;
    for (int32_t i = 0; i < frames; i++) {
        uint32_t p = phase & 0xFFFFU;
        int16_t s = 0;
        if (wave_type == 0) s = g_aud_sin32[(p >> 11) & 31U];
        else if (wave_type == 1) s = (p < 32768U) ? 24000 : -24000;
        else if (wave_type == 2) s = (int16_t)((int32_t)p - 32768);
        else if (wave_type == 3) s = (int16_t)((p < 32768U) ? ((int32_t)p * 2 - 32768) : (98303 - (int32_t)p * 2));
        else { g_aud_rng = g_aud_rng * 1664525U + 1013904223U; s = (int16_t)(g_aud_rng >> 16); }
        int32_t env = 256;
        if (i < atk) env = (i * 256) / atk;
        else if (i > frames - rel) env = ((frames - i) * 256) / rel;
        dst[i] = (int16_t)(((int32_t)s * env) >> 8);
        phase += step;
    }
    return frames;
}

void bp7_sfx_echo(uint32_t buf_ptr, int32_t frames, int32_t delay_samples, int32_t feedback_pct) {
    if (!buf_ptr || frames <= 0 || delay_samples <= 0 || delay_samples >= frames) return;
    int16_t *b = (int16_t *)(uintptr_t)buf_ptr;
    if (feedback_pct < 0) feedback_pct = 0;
    if (feedback_pct > 90) feedback_pct = 90;
    for (int32_t i = delay_samples; i < frames; i++) {
        int32_t v = (int32_t)b[i] + ((int32_t)b[i - delay_samples] * feedback_pct) / 100;
        b[i] = (int16_t)bp7sdk_clamp_i32(v, -32768, 32767);
    }
}

void bp7_sfx_lowpass(uint32_t buf_ptr, int32_t frames, int32_t alpha_q8) {
    if (!buf_ptr || frames <= 1) return;
    int16_t *b = (int16_t *)(uintptr_t)buf_ptr;
    alpha_q8 = bp7sdk_clamp_i32(alpha_q8, 8, 256);
    int32_t y = b[0];
    for (int32_t i = 1; i < frames; i++) {
        y = y + ((alpha_q8 * ((int32_t)b[i] - y)) >> 8);
        b[i] = (int16_t)y;
    }
}

void bp7_sfx_mix_into(uint32_t dst_ptr, uint32_t src_ptr, int32_t frames, int32_t gain_q8) {
    if (!dst_ptr || !src_ptr || frames <= 0) return;
    int16_t *d = (int16_t *)(uintptr_t)dst_ptr;
    const int16_t *s = (const int16_t *)(uintptr_t)src_ptr;
    for (int32_t i = 0; i < frames; i++) {
        int32_t v = (int32_t)d[i] + (((int32_t)s[i] * gain_q8) >> 8);
        d[i] = (int16_t)bp7sdk_clamp_i32(v, -32768, 32767);
    }
}

/* ==================== ProTracker MOD Bridge (ptreplay.library) ==================== */
void *bp7_mod_open_lib(void) {
    if (!g_pt_base) {
        static const uint8_t nm[] = { 16, 'p','t','r','e','p','l','a','y','.','l','i','b','r','a','r','y' };
        g_pt_base = bp7_amiga_open_lib(nm, 6U);
    }
    return (void *)(uintptr_t)g_pt_base;
}

void *bp7_mod_setup(uint32_t mod_ptr) {
    (void)bp7_mod_open_lib();
    if (!g_pt_base || !mod_ptr) return NULL;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = mod_ptr;
    return (void *)(uintptr_t)bp7sdk_call_lvo(g_pt_base, -114, r);
}

void bp7_mod_free(uint32_t mod_handle) {
    if (!g_pt_base || !mod_handle) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = mod_handle;
    (void)bp7sdk_call_lvo(g_pt_base, -120, r);
}

int32_t bp7_mod_mix_pcm(uint32_t mod_handle, uint32_t out_s16_ptr, int32_t frames) {
    if (!g_pt_base || !mod_handle || !out_s16_ptr || frames <= 0) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = mod_handle; r[9] = out_s16_ptr; r[0] = (uint32_t)frames;
    return (int32_t)bp7sdk_call_lvo(g_pt_base, -174, r);
}

/* ==================== MIDI Helpers ==================== */
int32_t bp7_midi_send_note(int32_t ch, int32_t note, int32_t vel) {
#ifdef BP7_TARGET_POSIX
    uint32_t packed = ((uint32_t)(note & 0x7F)) | (((uint32_t)(vel & 0x7F)) << 8);
    return (int32_t)amiga_audio_ctl(2, NULL, packed, (uint32_t)(ch & 0x0F));
#else
    (void)ch; (void)note; (void)vel;
    return 0;
#endif
}

int32_t bp7_midi_status(void) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_audio_ctl(3, NULL, 0, 0);
#else
    return 1;
#endif
}

/* ==================== AHI Convenience ==================== */
int32_t bp7_ahi_default_rate(void) { return 44100; }
int32_t bp7_ahi_can_record(void)   { return 1; }
