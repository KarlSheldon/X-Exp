/* Clean-room public header for inovamusic.library v3.1 */
#ifndef LIBRARIES_INOVAMUSIC_H
#define LIBRARIES_INOVAMUSIC_H

#include <exec/types.h>
#include <exec/libraries.h>

struct MusicBase {
    struct Library  MLib;
    BPTR            ml_SegList;
    APTR            ml_Module;
    LONG            ml_Len;
    WORD            ml_Playing;
    WORD            ml_ModType;
    WORD            ml_Volume;
    WORD            ml_Tempo;
    WORD            ml_Tracks;
    WORD            ml_SongPos;
    struct Library *ml_DOSBase;
    struct Library *ml_PPBase;
    char           *ml_SongName;
    ULONG           ml_ExtFlags;
};

/* Recognized module types */
#define MOD_STNTPT  1   /* Sound/Noise/ProTracker */
#define MOD_MED     2   /* MED / OctaMED (MMD0..MMD3) */
#define MOD_OKTA    3   /* Oktalyzer */
#define MOD_OLDST   4   /* 15-instrument SoundTracker */

/* Error codes returned by PlayModule (negative = powerpacker.library error) */
#define ML_NOMEM        101
#define ML_BADMOD       102
#define ML_NOMOD        103
#define ML_NOPLAYER     104
#define ML_LIBLOCKED    105
#define ML_INVALIDFNAME 106
#define ML_NOAUDIO      107

#ifdef __cplusplus
extern "C" {
#endif

WORD PlayModule(char *name, BOOL cont);
VOID StopModule(void);
WORD IsModule(char *name);
VOID FlushModule(void);
VOID ContModule(void);
VOID SetVolume(WORD vol);
VOID PlayFaster(void);
VOID PlaySlower(void);
VOID TempoReset(void);

#ifdef __cplusplus
}
#endif

#endif /* LIBRARIES_INOVAMUSIC_H */
