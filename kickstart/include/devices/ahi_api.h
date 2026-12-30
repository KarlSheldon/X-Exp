#ifndef AMIGAOS68K_AHI_API_H
#define AMIGAOS68K_AHI_API_H

/* Clean-room AHI v6.6 (ahi.device + DEVS:AHI/intelhda.audio AHIsub) API definitions.
 * Matches canonical AmigaOS 68k ABI tags, structs, offsets, and error codes. */

#include "exec/types.h"
#include "utility/tagitem.h"
#include "utility/hooks.h"

#ifndef AHI_FIXED_DEFINED
#define AHI_FIXED_DEFINED
typedef LONG Fixed;
typedef Fixed sposition;
#endif

#define AHINAME          "ahi.device"
#define AHI_DEFAULT_UNIT 0U
#define AHI_NO_UNIT      255U
#define AHI_INVALID_ID   0xFFFFFFFFUL
#define AHI_DEFAULT_ID   0x00000000UL
#define AHI_LOOPBACK_ID  0x00000001UL
#define AHI_DEFAULT_FREQ 0UL
#define AHI_MIXFREQ      0xFFFFFFFFUL
#define AHI_NOSOUND      0xFFFFU

#define AHISF_NONE    0UL
#define AHISF_IMM     (1UL << 0)
#define AHISF_NODELAY (1UL << 1)
#define AHISF_PLAY    (1UL << 0)
#define AHISF_RECORD  (1UL << 1)

/* AHIsub_AllocAudio return flags */
#define AHISF_ERROR            (1UL << 0)
#define AHISF_MIXING           (1UL << 1)
#define AHISF_TIMING           (1UL << 2)
#define AHISF_KNOWSTEREO       (1UL << 3)
#define AHISF_KNOWHIFI         (1UL << 4)
#define AHISF_CANRECORD        (1UL << 5)
#define AHISF_CANPOSTPROCESS   (1UL << 6)
#define AHISF_KNOWMULTICHANNEL (1UL << 7)

/* AudioCtrl flags (ahiac_Flags) */
#define AHIACF_VOL          (1UL << 0)
#define AHIACF_PAN          (1UL << 1)
#define AHIACF_STEREO       (1UL << 2)
#define AHIACF_HIFI         (1UL << 3)
#define AHIACF_PINGPONG     (1UL << 4)
#define AHIACF_RECORD       (1UL << 5)
#define AHIACF_MULTTAB      (1UL << 6)
#define AHIACF_MULTICHANNEL (1UL << 7)

#define AHIS_UNKNOWN 0xFFFFFFFFUL

/* Effect Types */
#define AHIET_CANCEL       (1UL << 31)
#define AHIET_MASTERVOLUME 1UL
#define AHIET_OUTPUTBUFFER 2UL
#define AHIET_DSPMASK      3UL
#define AHIET_DSPECHO      4UL
#define AHIET_CHANNELINFO  5UL

/* Sound Types */
#define AHIST_NOTYPE        0xFFFFFFFFUL
#define AHIST_SAMPLE        0UL
#define AHIST_DYNAMICSAMPLE 1UL

/* Sample Types */
#define AHIST_M8S  0UL
#define AHIST_M16S 1UL
#define AHIST_S8S  2UL
#define AHIST_S16S 3UL
#define AHIST_M8U  4UL
#define AHIST_M32S 8UL
#define AHIST_S32S 10UL
#define AHIST_L7_1 0x00C3000AUL

/* Errors */
#define AHIE_OK            0UL
#define AHIE_NOMEM         1UL
#define AHIE_BADSOUNDTYPE  2UL
#define AHIE_BADSAMPLETYPE 3UL
#define AHIE_ABORTED       4UL
#define AHIE_UNKNOWN       5UL
#define AHIE_HALFDUPLEX    6UL

/* Tags */
#define AHI_TagBase  (TAG_USER)
#define AHI_TagBaseR (AHI_TagBase | 0x8000UL)

#define AHIA_AudioID          (AHI_TagBase + 1UL)
#define AHIA_MixFreq          (AHI_TagBase + 2UL)
#define AHIA_Channels         (AHI_TagBase + 3UL)
#define AHIA_Sounds           (AHI_TagBase + 4UL)
#define AHIA_SoundFunc        (AHI_TagBase + 5UL)
#define AHIA_PlayerFunc       (AHI_TagBase + 6UL)
#define AHIA_PlayerFreq       (AHI_TagBase + 7UL)
#define AHIA_MinPlayerFreq    (AHI_TagBase + 8UL)
#define AHIA_MaxPlayerFreq    (AHI_TagBase + 9UL)
#define AHIA_RecordFunc       (AHI_TagBase + 10UL)
#define AHIA_UserData         (AHI_TagBase + 11UL)
#define AHIA_AntiClickSamples (AHI_TagBase + 13UL)

#define AHIP_BeginChannel (AHI_TagBase + 40UL)
#define AHIP_EndChannel   (AHI_TagBase + 41UL)
#define AHIP_Freq         (AHI_TagBase + 50UL)
#define AHIP_Vol          (AHI_TagBase + 51UL)
#define AHIP_Pan          (AHI_TagBase + 52UL)
#define AHIP_Sound        (AHI_TagBase + 53UL)
#define AHIP_Offset       (AHI_TagBase + 54UL)
#define AHIP_Length       (AHI_TagBase + 55UL)
#define AHIP_LoopFreq     (AHI_TagBase + 60UL)
#define AHIP_LoopVol      (AHI_TagBase + 61UL)
#define AHIP_LoopPan      (AHI_TagBase + 62UL)
#define AHIP_LoopSound    (AHI_TagBase + 63UL)
#define AHIP_LoopOffset   (AHI_TagBase + 64UL)
#define AHIP_LoopLength   (AHI_TagBase + 65UL)

#define AHIC_Play                (AHI_TagBase + 80UL)
#define AHIC_Record              (AHI_TagBase + 81UL)
#define AHIC_MonitorVolume       (AHI_TagBase + 82UL)
#define AHIC_MonitorVolume_Query (AHI_TagBase + 83UL)
#define AHIC_MixFreq_Query       (AHI_TagBase + 84UL)
#define AHIC_InputGain           (AHI_TagBase + 85UL)
#define AHIC_InputGain_Query     (AHI_TagBase + 86UL)
#define AHIC_OutputVolume        (AHI_TagBase + 87UL)
#define AHIC_OutputVolume_Query  (AHI_TagBase + 88UL)
#define AHIC_Input               (AHI_TagBase + 89UL)
#define AHIC_Input_Query         (AHI_TagBase + 90UL)
#define AHIC_Output              (AHI_TagBase + 91UL)
#define AHIC_Output_Query        (AHI_TagBase + 92UL)

#define AHIDB_AudioID          (AHI_TagBase + 100UL)
#define AHIDB_Driver           (AHI_TagBaseR + 101UL)
#define AHIDB_Flags            (AHI_TagBase + 102UL)
#define AHIDB_Volume           (AHI_TagBase + 103UL)
#define AHIDB_Panning          (AHI_TagBase + 104UL)
#define AHIDB_Stereo           (AHI_TagBase + 105UL)
#define AHIDB_HiFi             (AHI_TagBase + 106UL)
#define AHIDB_PingPong         (AHI_TagBase + 107UL)
#define AHIDB_Name             (AHI_TagBaseR + 109UL)
#define AHIDB_Bits             (AHI_TagBase + 110UL)
#define AHIDB_MaxChannels      (AHI_TagBase + 111UL)
#define AHIDB_MinMixFreq       (AHI_TagBase + 112UL)
#define AHIDB_MaxMixFreq       (AHI_TagBase + 113UL)
#define AHIDB_Record           (AHI_TagBase + 114UL)
#define AHIDB_Frequencies      (AHI_TagBase + 115UL)
#define AHIDB_FrequencyArg     (AHI_TagBase + 116UL)
#define AHIDB_Frequency        (AHI_TagBase + 117UL)
#define AHIDB_Author           (AHI_TagBase + 118UL)
#define AHIDB_Copyright        (AHI_TagBase + 119UL)
#define AHIDB_Version          (AHI_TagBase + 120UL)
#define AHIDB_Annotation       (AHI_TagBase + 121UL)
#define AHIDB_BufferLen        (AHI_TagBase + 122UL)
#define AHIDB_IndexArg         (AHI_TagBase + 123UL)
#define AHIDB_Index            (AHI_TagBase + 124UL)
#define AHIDB_Realtime         (AHI_TagBase + 125UL)
#define AHIDB_MaxPlaySamples   (AHI_TagBase + 126UL)
#define AHIDB_MaxRecordSamples (AHI_TagBase + 127UL)
#define AHIDB_FullDuplex       (AHI_TagBase + 129UL)
#define AHIDB_MinMonitorVolume (AHI_TagBase + 130UL)
#define AHIDB_MaxMonitorVolume (AHI_TagBase + 131UL)
#define AHIDB_MinInputGain     (AHI_TagBase + 132UL)
#define AHIDB_MaxInputGain     (AHI_TagBase + 133UL)
#define AHIDB_MinOutputVolume  (AHI_TagBase + 134UL)
#define AHIDB_MaxOutputVolume  (AHI_TagBase + 135UL)
#define AHIDB_Inputs           (AHI_TagBase + 136UL)
#define AHIDB_InputArg         (AHI_TagBase + 137UL)
#define AHIDB_Input            (AHI_TagBase + 138UL)
#define AHIDB_Outputs          (AHI_TagBase + 139UL)
#define AHIDB_OutputArg        (AHI_TagBase + 140UL)
#define AHIDB_Output           (AHI_TagBase + 141UL)
#define AHIDB_MultiChannel     (AHI_TagBase + 144UL)

#define AHIB_Dizzy (AHI_TagBase + 190UL)

#define AHIR_TitleText       (AHI_TagBase + 222UL)
#define AHIR_InitialAudioID  (AHI_TagBase + 244UL)
#define AHIR_InitialMixFreq  (AHI_TagBase + 245UL)
#define AHIR_DoMixFreq       (AHI_TagBase + 260UL)
#define AHIR_DoDefaultMode   (AHI_TagBase + 261UL)

#define ID_AHIU MAKE_ID('A','H','I','U')
#define ID_AHIG MAKE_ID('A','H','I','G')
#define ID_AHIM MAKE_ID('A','H','I','M')
#define ID_AUDN MAKE_ID('A','U','D','N')
#define ID_AUDD MAKE_ID('A','U','D','D')
#define ID_AUDM MAKE_ID('A','U','D','M')

#define AHI_INTELHDA_MODE_ID 0x001E0001UL

/* Structures matching exact m68k NDK AHI v6 layouts */
struct AHIAudioCtrl {
    APTR ahiac_UserData;
};

struct AHIAudioCtrlDrv {
    struct AHIAudioCtrl ahiac_AudioCtrl;
    ULONG        ahiac_Flags;
    struct Hook *ahiac_SoundFunc;
    struct Hook *ahiac_PlayerFunc;
    Fixed        ahiac_PlayerFreq;
    Fixed        ahiac_MinPlayerFreq;
    Fixed        ahiac_MaxPlayerFreq;
    ULONG        ahiac_MixFreq;
    UWORD        ahiac_Channels;
    UWORD        ahiac_Sounds;
    APTR         ahiac_DriverData;
    struct Hook *ahiac_MixerFunc;
    struct Hook *ahiac_SamplerFunc;
    ULONG        ahiac_Obsolete;
    ULONG        ahiac_BuffSamples;
    ULONG        ahiac_MinBuffSamples;
    ULONG        ahiac_MaxBuffSamples;
    ULONG        ahiac_BuffSize;
    ULONG        ahiac_BuffType;
    BOOL       (*ahiac_PreTimer)(void);
    void       (*ahiac_PostTimer)(void);
    ULONG        ahiac_AntiClickSamples;
    struct Hook *ahiac_PreTimerFunc;
    struct Hook *ahiac_PostTimerFunc;
};

struct AHISoundMessage {
    UWORD ahism_Channel;
};

struct AHISampleInfo {
    ULONG ahisi_Type;
    APTR  ahisi_Address;
    ULONG ahisi_Length;
};

struct AHIAudioModeRequester {
    ULONG ahiam_AudioID;
    ULONG ahiam_MixFreq;
    WORD  ahiam_LeftEdge;
    WORD  ahiam_TopEdge;
    WORD  ahiam_Width;
    WORD  ahiam_Height;
    BOOL  ahiam_InfoOpened;
    WORD  ahiam_InfoLeftEdge;
    WORD  ahiam_InfoTopEdge;
    WORD  ahiam_InfoWidth;
    WORD  ahiam_InfoHeight;
    UWORD ahiam_ObsoleteUserData[2];
    UWORD ahiam_Pad;
    APTR  ahiam_UserData;
};

struct AHIEffMasterVolume {
    ULONG ahie_Effect;
    Fixed ahiemv_Volume;
};

struct AHIEffOutputBuffer {
    ULONG        ahie_Effect;
    struct Hook *ahieob_Func;
    ULONG        ahieob_Type;
    APTR         ahieob_Buffer;
    ULONG        ahieob_Length;
};

struct AHIEffDSPEcho {
    ULONG ahie_Effect;
    ULONG ahiede_Delay;
    Fixed ahiede_Feedback;
    Fixed ahiede_Mix;
    Fixed ahiede_Cross;
};

struct AHIUnitPrefs {
    UBYTE ahiup_Unit;
    UBYTE ahiup_Obsolete;
    UWORD ahiup_Channels;
    ULONG ahiup_AudioMode;
    ULONG ahiup_Frequency;
    Fixed ahiup_MonitorVolume;
    Fixed ahiup_InputGain;
    Fixed ahiup_OutputVolume;
    ULONG ahiup_Input;
    ULONG ahiup_Output;
};

struct AHIGlobalPrefs {
    UWORD ahigp_DebugLevel;
    BOOL  ahigp_DisableSurround;
    BOOL  ahigp_DisableEcho;
    BOOL  ahigp_FastEcho;
    Fixed ahigp_MaxCPU;
    BOOL  ahigp_ClipMasterVolume;
    UWORD ahigp_Pad;
    Fixed ahigp_AntiClickTime;
    UWORD ahigp_ScaleMode;
};

struct AHIRequest {
    struct IOStdReq   ahir_Std;
    UWORD             ahir_Version;
    UWORD             ahir_Pad1;
    ULONG             ahir_Private[2];
    ULONG             ahir_Type;
    ULONG             ahir_Frequency;
    Fixed             ahir_Volume;
    Fixed             ahir_Position;
    struct AHIRequest *ahir_Link;
};

/* Device-level entry points */
LONG ahi_dev_open(ULONG unit, struct IORequest *ior, ULONG flags);
void ahi_dev_close(struct IORequest *ior);
LONG ahi_dev_dispatch(struct IORequest *ior);
LONG ahi_dev_abort(struct IORequest *ior);

/* Low-level AHI v6.6 library API (20 LVOs) */
struct AHIAudioCtrl          *AHI_AllocAudioA(const struct TagItem *tags);
void                          AHI_FreeAudio(struct AHIAudioCtrl *ctrl);
ULONG                         AHI_ControlAudioA(struct AHIAudioCtrl *ctrl, const struct TagItem *tags);
void                          AHI_SetVol(UWORD ch, Fixed vol, sposition pan, struct AHIAudioCtrl *ctrl, ULONG flags);
void                          AHI_SetFreq(UWORD ch, ULONG freq, struct AHIAudioCtrl *ctrl, ULONG flags);
void                          AHI_SetSound(UWORD ch, UWORD sound, ULONG offset, LONG length, struct AHIAudioCtrl *ctrl, ULONG flags);
ULONG                         AHI_SetEffect(APTR effect, struct AHIAudioCtrl *ctrl);
ULONG                         AHI_LoadSound(UWORD sound, ULONG type, APTR info, struct AHIAudioCtrl *ctrl);
void                          AHI_UnloadSound(UWORD sound, struct AHIAudioCtrl *ctrl);
ULONG                         AHI_NextAudioID(ULONG last_id);
BOOL                          AHI_GetAudioAttrsA(ULONG id, struct AHIAudioCtrl *ctrl, const struct TagItem *tags);
ULONG                         AHI_BestAudioIDA(const struct TagItem *tags);
struct AHIAudioModeRequester *AHI_AllocAudioRequestA(const struct TagItem *tags);
BOOL                          AHI_AudioRequestA(struct AHIAudioModeRequester *req, const struct TagItem *tags);
void                          AHI_FreeAudioRequest(struct AHIAudioModeRequester *req);
void                          AHI_PlayA(struct AHIAudioCtrl *ctrl, const struct TagItem *tags);
ULONG                         AHI_SampleFrameSize(ULONG sample_type);
ULONG                         AHI_AddAudioMode(const struct TagItem *tags);
ULONG                         AHI_RemoveAudioMode(ULONG id);
ULONG                         AHI_LoadModeFile(const char *path);

/* AHIsub driver interface (DEVS:AHI/intelhda.audio, 15 LVOs) */
ULONG AHIsub_AllocAudio(struct TagItem *tags, struct AHIAudioCtrlDrv *ctrl);
void  AHIsub_FreeAudio(struct AHIAudioCtrlDrv *ctrl);
void  AHIsub_Disable(struct AHIAudioCtrlDrv *ctrl);
void  AHIsub_Enable(struct AHIAudioCtrlDrv *ctrl);
ULONG AHIsub_Start(ULONG flags, struct AHIAudioCtrlDrv *ctrl);
ULONG AHIsub_Update(ULONG flags, struct AHIAudioCtrlDrv *ctrl);
ULONG AHIsub_Stop(ULONG flags, struct AHIAudioCtrlDrv *ctrl);
ULONG AHIsub_SetVol(UWORD ch, Fixed vol, sposition pan, struct AHIAudioCtrlDrv *ctrl, ULONG flags);
ULONG AHIsub_SetFreq(UWORD ch, ULONG freq, struct AHIAudioCtrlDrv *ctrl, ULONG flags);
ULONG AHIsub_SetSound(UWORD ch, UWORD sound, ULONG offset, LONG length, struct AHIAudioCtrlDrv *ctrl, ULONG flags);
ULONG AHIsub_SetEffect(APTR effect, struct AHIAudioCtrlDrv *ctrl);
ULONG AHIsub_LoadSound(UWORD sound, ULONG type, APTR info, struct AHIAudioCtrlDrv *ctrl);
ULONG AHIsub_UnloadSound(UWORD sound, struct AHIAudioCtrlDrv *ctrl);
LONG  AHIsub_GetAttr(ULONG attr, LONG arg, LONG def, struct TagItem *tags, struct AHIAudioCtrlDrv *ctrl);
LONG  AHIsub_HardwareControl(ULONG attr, LONG arg, struct AHIAudioCtrlDrv *ctrl);

/* Prefs & host test helpers */
void ahi_get_unit_prefs(int unit, struct AHIUnitPrefs *out);
void ahi_set_unit_prefs(int unit, const struct AHIUnitPrefs *in);
void ahi_get_global_prefs(struct AHIGlobalPrefs *out);
void ahi_set_global_prefs(const struct AHIGlobalPrefs *in);
int  ahi_load_prefs(void);
int  ahi_save_prefs(BOOL save_envarc);
int  ahi_mode_count(void);
BOOL ahi_mode_get_by_index(int idx, ULONG *id, char *name, char *driver, ULONG *bits, ULONG *max_ch, BOOL *stereo, BOOL *hifi);
void ahi_play_test_chord(ULONG mode_id, ULONG freq, Fixed out_vol);

#ifndef PFS3_FREESTANDING
/* Host test capture inspection */
void         ahi_host_reset_capture(void);
const short *ahi_host_get_capture(ULONG *out_frames, ULONG *out_rate);
#endif

#endif /* AMIGAOS68K_AHI_API_H */
