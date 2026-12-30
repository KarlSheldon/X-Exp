/* Example 07: AHI v6.6 Device-level (CMD_WRITE) & Low-level library + IFF FORM AHIM demo. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/ahi.h>
#include <devices/ahi.h>
#include <utility/tagitem.h>

struct Library *AHIBase = NULL;

static void zero_mem(void *p, unsigned long n) {
    unsigned char *b = (unsigned char *)p;
    for (unsigned long i = 0; i < n; i++) b[i] = 0;
}

static void put_u32(ULONG v) {
    char buf[16];
    int i = 0;
    if (v == 0) { PutStr("0"); return; }
    while (v > 0 && i < 15) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) { char s[2] = { buf[--i], 0 }; PutStr(s); }
}

/* Simple integer triangle/sine-like wave without libm */
static WORD synth_tri(ULONG phase) {
    ULONG p = phase & 0xFFFFUL;
    LONG v;
    if (p < 16384UL)      v = (LONG)(p * 2UL);
    else if (p < 49152UL) v = (LONG)(65535UL - p * 2UL);
    else                  v = (LONG)(p * 2UL - 131071UL);
    return (WORD)(v >> 1);
}

#define DEV_FRAMES 8820UL   /* 0.2s @ 44100 Hz */
#define LL_FRAMES  13230UL  /* 0.3s @ 44100 Hz */
static WORD g_dev_pcm[DEV_FRAMES * 2];
static WORD g_snd_c5[LL_FRAMES];
static WORD g_snd_e5[LL_FRAMES];

int main(void) {
    int fails = 0;

    /* Prepare 440 Hz + 554 Hz stereo 16-bit PCM chord for device-level CMD_WRITE */
    ULONG p1 = 0, p2 = 0;
    ULONG s1 = (440UL * 65536UL) / 44100UL;
    ULONG s2 = (554UL * 65536UL) / 44100UL;
    for (ULONG i = 0; i < DEV_FRAMES; i++) {
        WORD l = synth_tri(p1);
        WORD r = synth_tri(p2);
        p1 += s1; p2 += s2;
        g_dev_pcm[i * 2 + 0] = (WORD)((l * 3) / 4);
        g_dev_pcm[i * 2 + 1] = (WORD)((r * 3) / 4);
    }

    struct MsgPort *mp = CreateMsgPort();
    struct AHIRequest *req = mp ? (struct AHIRequest *)CreateIORequest(mp, sizeof(struct AHIRequest)) : NULL;
    if (!mp || !req) {
        PutStr("[NDK-07] FAIL: CreateMsgPort/CreateIORequest\n");
        return 10;
    }

    /* 1. Device-level API: Unit 0 CMD_WRITE */
    req->ahir_Version = 4;
    if (OpenDevice("ahi.device", 0, (struct IORequest *)req, 0) != 0) {
        PutStr("[NDK-07] FAIL: OpenDevice ahi.device unit 0\n");
        DeleteIORequest((struct IORequest *)req);
        DeleteMsgPort(mp);
        return 10;
    }
    req->ahir_Std.io_Command = CMD_WRITE;
    req->ahir_Std.io_Data    = g_dev_pcm;
    req->ahir_Std.io_Length  = DEV_FRAMES * 2UL * sizeof(WORD);
    req->ahir_Type           = AHIST_S16S;
    req->ahir_Frequency      = 44100UL;
    req->ahir_Volume         = 0x10000L;
    req->ahir_Position       = 0x8000L;
    req->ahir_Link           = NULL;
    if (DoIO((struct IORequest *)req) != 0 || req->ahir_Std.io_Error != 0) {
        PutStr("[NDK-07] FAIL: AHI CMD_WRITE\n");
        fails++;
    } else {
        PutStr("[NDK-07] Device CMD_WRITE 440Hz/554Hz stereo 16-bit OK\n");
    }
    CloseDevice((struct IORequest *)req);

    /* 2. Low-level API: OpenDevice AHI_NO_UNIT -> AHIBase */
    zero_mem(req, sizeof(*req));
    req->ahir_Std.io_Message.mn_ReplyPort = mp;
    req->ahir_Std.io_Message.mn_Length = sizeof(*req);
    req->ahir_Version = 4;
    if (OpenDevice("ahi.device", AHI_NO_UNIT, (struct IORequest *)req, 0) != 0) {
        PutStr("[NDK-07] FAIL: OpenDevice ahi.device AHI_NO_UNIT\n");
        DeleteIORequest((struct IORequest *)req);
        DeleteMsgPort(mp);
        return 10;
    }
    AHIBase = (struct Library *)req->ahir_Std.io_Device;

    ULONG loaded = AHI_LoadModeFile((STRPTR)"DEVS:AudioModes/INTELHDA");
    PutStr("[NDK-07] Loaded mode file entries=");
    put_u32(loaded);
    PutStr("\n");

    ULONG first_id = AHI_NextAudioID(AHI_INVALID_ID);
    ULONG best_id = AHI_BestAudioID(AHIDB_Stereo, TRUE, AHIDB_HiFi, TRUE, AHIDB_Bits, 16, TAG_DONE);
    char mname[48];
    mname[0] = 0;
    BOOL got_attr = AHI_GetAudioAttrs(best_id, NULL, AHIDB_Name, (ULONG)mname, AHIDB_BufferLen, sizeof(mname), TAG_DONE);
    if (first_id == AHI_INVALID_ID || best_id == AHI_INVALID_ID || !got_attr ||
        AHI_SampleFrameSize(AHIST_S16S) != 4 || AHI_SampleFrameSize(AHIST_M32S) != 4) {
        PutStr("[NDK-07] FAIL: AHI mode DB queries\n");
        fails++;
    } else {
        PutStr("[NDK-07] Best mode: ");
        PutStr(mname);
        PutStr("\n");
    }

    /* Prepare 523 Hz (C5) and 659 Hz (E5) mono 16-bit sounds */
    ULONG pc = 0, pe = 0;
    ULONG sc = (523UL * 65536UL) / 44100UL;
    ULONG se = (659UL * 65536UL) / 44100UL;
    for (ULONG i = 0; i < LL_FRAMES; i++) {
        g_snd_c5[i] = (WORD)((synth_tri(pc) * 2) / 3);
        g_snd_e5[i] = (WORD)((synth_tri(pe) * 2) / 3);
        pc += sc; pe += se;
    }

    struct AHIAudioCtrl *actrl = AHI_AllocAudio(
        AHIA_AudioID, best_id,
        AHIA_MixFreq, 44100UL,
        AHIA_Channels, 4UL,
        AHIA_Sounds, 4UL,
        TAG_DONE);
    if (!actrl) {
        PutStr("[NDK-07] FAIL: AHI_AllocAudio\n");
        fails++;
    } else {
        struct AHISampleInfo si0 = { AHIST_M16S, g_snd_c5, LL_FRAMES };
        struct AHISampleInfo si1 = { AHIST_M16S, g_snd_e5, LL_FRAMES };
        if (AHI_LoadSound(0, AHIST_SAMPLE, &si0, actrl) != AHIE_OK ||
            AHI_LoadSound(1, AHIST_SAMPLE, &si1, actrl) != AHIE_OK) {
            PutStr("[NDK-07] FAIL: AHI_LoadSound\n");
            fails++;
        }
        struct AHIEffMasterVolume mv = { AHIET_MASTERVOLUME, 0x10000L };
        struct AHIEffDSPEcho echo;
        zero_mem(&echo, sizeof(echo));
        echo.ahie_Effect = AHIET_DSPECHO;
        echo.ahiede_Delay = 80;
        echo.ahiede_Feedback = 0x4000L;
        echo.ahiede_Mix = 0x3000L;
        echo.ahiede_Cross = 0x2000L;
        (void)AHI_SetEffect(&mv, actrl);
        (void)AHI_SetEffect(&echo, actrl);

        AHI_Play(actrl,
                 AHIP_BeginChannel, 0,
                 AHIP_Freq, 44100UL,
                 AHIP_Vol, 0x0C000L,
                 AHIP_Pan, 0x4000L,
                 AHIP_Sound, 0,
                 AHIP_EndChannel, 0,
                 AHIP_BeginChannel, 1,
                 AHIP_Freq, 44100UL,
                 AHIP_Vol, 0x0C000L,
                 AHIP_Pan, 0xC000L,
                 AHIP_Sound, 1,
                 AHIP_EndChannel, 0,
                 TAG_DONE);

        (void)AHI_ControlAudio(actrl, AHIC_Play, TRUE, TAG_DONE);
        Delay(25);
        (void)AHI_ControlAudio(actrl, AHIC_Play, FALSE, TAG_DONE);

        AHI_UnloadSound(0, actrl);
        AHI_UnloadSound(1, actrl);
        AHI_FreeAudio(actrl);
    }

    CloseDevice((struct IORequest *)req);
    DeleteIORequest((struct IORequest *)req);
    DeleteMsgPort(mp);

    if (fails == 0) {
        PutStr("[NDK-07] AHI DEVICE + LOWLEVEL PASS!\n");
        return 0;
    }
    PutStr("[NDK-07] FAIL count=");
    put_u32((ULONG)fails);
    PutStr("\n");
    return 10;
}
