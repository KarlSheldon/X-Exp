#include "audio.h"
#include "math68060.h"

#define AB_SINE_LEN 256
#define AB_TWO_PI   6.28318530717958647692

static int16_t ab_sine_tbl[AB_SINE_LEN];
static int ab_sine_ready = 0;

static void init_sine_table(void)
{
    int i;
    if (ab_sine_ready) return;
    for (i = 0; i < AB_SINE_LEN; ++i) {
        double a = (AB_TWO_PI * (double)i) / (double)AB_SINE_LEN;
        double s = ab_sin(a) * 28000.0;
        if (s > 32767.0) s = 32767.0;
        if (s < -32767.0) s = -32767.0;
        ab_sine_tbl[i] = (int16_t)s;
    }
    ab_sine_ready = 1;
}

size_t ab_audio_calc_samples(double dur_ticks)
{
    double secs, samples;
    if (dur_ticks <= 0.0) return 0;
    secs = dur_ticks / 18.2;
    samples = secs * (double)AB_AUDIO_RATE;
    if (samples < 220.0) samples = 220.0;
    if (samples > (double)AB_AUDIO_MAX_SAMPLES) samples = (double)AB_AUDIO_MAX_SAMPLES;
    return (size_t)samples;
}

void ab_audio_synth_tone(int16_t *pcm, size_t num_samples, double freq_hz,
                         const int16_t *wave, int wave_len, int mix_add)
{
    size_t i;
    size_t ramp = 110; /* ~5 ms click-free fade in/out at 22050 Hz */
    int use_custom = (wave != NULL && wave_len > 0);
    int tbl_len;
    double phase = 0.0;
    double step;

    if (!pcm || num_samples == 0) return;

    if (freq_hz < 20.0) {
        if (!mix_add) {
            for (i = 0; i < num_samples; ++i) pcm[i] = 0;
        }
        return;
    }

    if (!use_custom) {
        init_sine_table();
        tbl_len = AB_SINE_LEN;
    } else {
        tbl_len = wave_len;
    }

    if (ramp * 2 > num_samples) ramp = num_samples / 2;
    step = freq_hz * (double)tbl_len / (double)AB_AUDIO_RATE;

    for (i = 0; i < num_samples; ++i) {
        int idx0 = (int)phase;
        double frac = phase - (double)idx0;
        int idx1;
        double s0, s1, sample;

        while (idx0 >= tbl_len) idx0 -= tbl_len;
        if (idx0 < 0) idx0 = 0;
        idx1 = idx0 + 1;
        if (idx1 >= tbl_len) idx1 = 0;

        if (use_custom) {
            s0 = (double)wave[idx0] * 256.0;
            s1 = (double)wave[idx1] * 256.0;
        } else {
            s0 = (double)ab_sine_tbl[idx0];
            s1 = (double)ab_sine_tbl[idx1];
        }
        sample = s0 + (s1 - s0) * frac;

        if (ramp > 0) {
            if (i < ramp) {
                sample *= (double)i / (double)ramp;
            } else if (i >= num_samples - ramp) {
                sample *= (double)(num_samples - 1 - i) / (double)ramp;
            }
        }

        if (mix_add) {
            int32_t mixed = (int32_t)pcm[i] + (int32_t)sample;
            if (mixed > 32767) mixed = 32767;
            if (mixed < -32767) mixed = -32767;
            pcm[i] = (int16_t)mixed;
        } else {
            if (sample > 32767.0) sample = 32767.0;
            if (sample < -32767.0) sample = -32767.0;
            pcm[i] = (int16_t)sample;
        }

        phase += step;
        while (phase >= (double)tbl_len) phase -= (double)tbl_len;
    }
}
