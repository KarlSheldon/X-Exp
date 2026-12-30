#ifndef LIBRARIES_AMIGASOUNDFX_H
#define LIBRARIES_AMIGASOUNDFX_H

#include <stdint.h>

#define AMIGASOUNDFX_NAME "amigasoundfx.library"
#define AMIGASOUNDFX_VER  1

#define SFX_WAVE_SINE     0
#define SFX_WAVE_SQUARE   1
#define SFX_WAVE_SAW      2
#define SFX_WAVE_TRIANGLE 3
#define SFX_WAVE_NOISE    4

#define LVO_SFX_GEN_WAVE  (-30)
#define LVO_SFX_ECHO      (-36)
#define LVO_SFX_LPF       (-42)
#define LVO_SFX_MIX_INTO  (-48)
#define LVO_SFX_VERSION   (-54)

#endif /* LIBRARIES_AMIGASOUNDFX_H */
