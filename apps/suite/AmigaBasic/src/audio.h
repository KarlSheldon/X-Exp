#ifndef AMIGABASIC_AUDIO_H
#define AMIGABASIC_AUDIO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AB_AUDIO_RATE        22050
#define AB_AUDIO_MAX_SAMPLES (AB_AUDIO_RATE * 5) /* 5 seconds cap */

size_t ab_audio_calc_samples(double dur_ticks);
void   ab_audio_synth_tone(int16_t *pcm, size_t num_samples, double freq_hz,
                           const int16_t *wave, int wave_len, int mix_add);

#ifdef __cplusplus
}
#endif

#endif /* AMIGABASIC_AUDIO_H */
