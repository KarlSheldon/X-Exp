#ifndef AMIGAOS68K_NARRATOR_SYNTH_H
#define AMIGAOS68K_NARRATOR_SYNTH_H

/* Clean-room English-to-ARPAbet translator & Klatt-80 5-formant cascade/parallel
 * speech synthesizer for translator.library, narrator.device, and Workbench Say.
 * Pure C11, host-clean & MSVC-clean (zero math.h/libm, zero VLAs, zero extensions).
 */
#include "wb_port.h"

#define NARRATOR_SAMPLE_RATE 16000U
#define NARRATOR_MAX_SAMPLES 160000U /* 10 seconds at 16 kHz mono 16-bit */

#define NARRATOR_MODE_NATURAL 0
#define NARRATOR_MODE_ROBOTIC 1
#define NARRATOR_MODE_MANUAL  2

LONG  narrator_translate_english(const char *in, LONG inlen, char *out, LONG outlen);
ULONG narrator_synth_phonemes_ex(const char *phonemes, int pitch_pct, int speed_pct,
                                 BOOL female, int mode, int volume_64,
                                 int16_t *pcm_out, ULONG max_samples);
ULONG narrator_synth_phonemes(const char *phonemes, int pitch_pct, int speed_pct,
                              BOOL female, int16_t *pcm_out, ULONG max_samples);
ULONG narrator_synth_text(const char *text, int pitch_pct, int speed_pct,
                          BOOL female, int16_t *pcm_out, ULONG max_samples);
void  narrator_play_pcm16(const int16_t *pcm, ULONG count, ULONG rate);

#endif
