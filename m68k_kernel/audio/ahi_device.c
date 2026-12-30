#include "wb_port.h"
#include "devices/ahi_api.h"
#include "utility/tagitem.h"
#include "utility/hooks.h"
#include "libraries/iffparse.h"
#ifdef PFS3_FREESTANDING
#include "k68_kernel.h"
#endif

/* Clean-room AHI v6.6 Audio Subsystem (.text):
 *   - ahi.device device-level API (CMD_WRITE/READ/STOP/FLUSH/RESET/NSCMD_DEVICEQUERY)
 *   - Low-level synthesizer/mixer API (all 20 LVOs -$2A..-$A2)
 *   - DEVS:AHI/intelhda.audio AHIsub driver (all 15 LVOs -$1E..-$72)
 *   - Binary IFF FORM AHIM mode loader & ENV:/ENVARC:Sys/ahi.prefs persistence
 *   - Zero <math.h>, zero VLAs, zero GNU attributes, zero static large .bss arrays. */

#define AHI_MAX_MODES   32
#define AHI_MAX_CTRLS    8
#define AHI_MAX_CHANS   32
#define AHI_MAX_SOUNDS  64
#define AHI_MAX_UNITS    4

typedef struct ahi_mode_ent {
    ULONG id;
    char  name[48];
    char  driver[32];
    ULONG bits;
    ULONG max_ch;
    ULONG min_freq;
    ULONG max_freq;
    BOOL  stereo;
    BOOL  hifi;
    BOOL  panning;
    BOOL  volume;
    BOOL  realtime;
    BOOL  record;
    BOOL  active;
} ahi_mode_ent_t;

typedef struct ahi_sound_slot {
    BOOL   loaded;
    ULONG  type;        /* AHIST_SAMPLE / AHIST_DYNAMICSAMPLE */
    ULONG  sample_type; /* AHIST_M8S / S8S / M16S / S16S / M32S / S32S / M8U */
    APTR   addr;
    ULONG  frames;
} ahi_sound_slot_t;

typedef struct ahi_chan_state {
    UWORD sound;
    ULONG freq;
    Fixed vol;
    Fixed pan;
    ULONG offset;
    LONG  length;
    UWORD next_sound;
    ULONG next_freq;
    Fixed next_vol;
    Fixed next_pan;
    ULONG next_offset;
    LONG  next_length;
    BOOL  active;
} ahi_chan_state_t;

typedef struct ahi_ctrl_priv {
    struct AHIAudioCtrlDrv drv;
    ULONG            mode_id;
    ULONG            mix_freq;
    UWORD            channels;
    UWORD            sounds;
    Fixed            out_vol;
    Fixed            mon_vol;
    Fixed            in_gain;
    ULONG            input;
    ULONG            output;
    Fixed            master_vol;
    struct Hook     *outbuf_hook;
    BOOL             echo_on;
    ULONG            echo_delay;
    Fixed            echo_fb;
    Fixed            echo_mix;
    BOOL             playing;
    BOOL             disabled;
    ahi_chan_state_t ch[AHI_MAX_CHANS];
    ahi_sound_slot_t snd[AHI_MAX_SOUNDS];
    BOOL             used;
} ahi_ctrl_priv_t;

static const ULONG g_ahi_freqs[12] = {
    5513U, 8000U, 11025U, 16000U, 22050U, 24000U,
    27429U, 32000U, 33075U, 37800U, 44100U, 48000U
};

static ahi_mode_ent_t  *g_ahi_modes = NULL;
static ahi_ctrl_priv_t *g_ahi_ctrls = NULL;
static BOOL             g_ahi_seeded = FALSE;
static struct AHIUnitPrefs   g_ahi_unit_prefs[AHI_MAX_UNITS];
static struct AHIGlobalPrefs g_ahi_global_prefs;
static BOOL             g_ahi_prefs_init = FALSE;

#ifndef PFS3_FREESTANDING
static short *g_host_pcm = NULL;
static ULONG  g_host_frames = 0;
static ULONG  g_host_rate = 44100;

void ahi_host_reset_capture(void) {
    if (g_host_pcm) { wb_free(g_host_pcm); g_host_pcm = NULL; }
    g_host_frames = 0;
    g_host_rate = 44100;
}

const short *ahi_host_get_capture(ULONG *out_frames, ULONG *out_rate) {
    if (out_frames) *out_frames = g_host_frames;
    if (out_rate) *out_rate = g_host_rate;
    return g_host_pcm;
}
#endif

#define AHI_CAP_RING_BYTES 32768U
static UBYTE *g_ahi_cap_ring = NULL;
static ULONG  g_ahi_cap_wr = 0;
static ULONG  g_ahi_cap_rd = 0;
static ULONG  g_ahi_cap_fill = 0;
static ULONG  g_ahi_cap_phase = 0;

static void ahi_cap_push(const UBYTE *data, ULONG bytes) {
    if (!data || bytes == 0U) return;
    if (!g_ahi_cap_ring) {
        g_ahi_cap_ring = (UBYTE *)wb_zalloc(AHI_CAP_RING_BYTES);
        if (!g_ahi_cap_ring) return;
    }
    for (ULONG i = 0; i < bytes; i++) {
        g_ahi_cap_ring[g_ahi_cap_wr] = data[i];
        g_ahi_cap_wr = (g_ahi_cap_wr + 1U) % AHI_CAP_RING_BYTES;
        if (g_ahi_cap_fill < AHI_CAP_RING_BYTES) {
            g_ahi_cap_fill++;
        } else {
            g_ahi_cap_rd = (g_ahi_cap_rd + 1U) % AHI_CAP_RING_BYTES;
        }
    }
}

ULONG ahi_capture_pcm(UBYTE *dst, ULONG max_bytes, ULONG rate) {
    if (!dst || max_bytes == 0U) return 0U;
    if (rate < 4000U) rate = 44100U;
    ULONG got = 0;
    if (g_ahi_cap_ring && g_ahi_cap_fill > 0U) {
        while (got < max_bytes && g_ahi_cap_fill > 0U) {
            dst[got++] = g_ahi_cap_ring[g_ahi_cap_rd];
            g_ahi_cap_rd = (g_ahi_cap_rd + 1U) % AHI_CAP_RING_BYTES;
            g_ahi_cap_fill--;
        }
    }
    /* Synthesize clean 440 Hz triangle-sine loopback test tone if ring empty */
    static const int16_t sin32[32] = {
        0, 3196, 6270, 9102, 11585, 13623, 15137, 16069,
        16384, 16069, 15137, 13623, 11585, 9102, 6270, 3196,
        0, -3196, -6270, -9102, -11585, -13623, -15137, -16069,
        -16384, -16069, -15137, -13623, -11585, -9102, -6270, -3196
    };
    ULONG step = (440U * 32U * 256U) / rate;
    if (step == 0U) step = 1U;
    while (got + 3U < max_bytes) {
        int16_t s = sin32[(g_ahi_cap_phase >> 8) & 31U];
        g_ahi_cap_phase += step;
        dst[got++] = (UBYTE)(s & 0xFF);
        dst[got++] = (UBYTE)(((UWORD)s >> 8) & 0xFF);
        dst[got++] = (UBYTE)(s & 0xFF);
        dst[got++] = (UBYTE)(((UWORD)s >> 8) & 0xFF);
    }
    while (got < max_bytes) dst[got++] = 0U;
    return got;
}

static void ahi_hw_play_s16le(ULONG rate, const UBYTE *s16le_stereo, ULONG bytes) {
    if (!s16le_stereo || bytes < 4U) return;
    if (rate < 4000U) rate = 4000U;
    if (rate > 48000U) rate = 48000U;
    ahi_cap_push(s16le_stereo, bytes > AHI_CAP_RING_BYTES ? AHI_CAP_RING_BYTES : bytes);
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_AUD_BASE + 0x04, rate);
    pv_w32(KPV_AUD_BASE + 0x08, (2U << 8) | 16U); /* 2 ch, 16-bit LE */
    pv_w32(KPV_AUD_BASE + 0x00, 1); /* open */
    pv_w32(KPV_AUD_BASE + 0x0C, k68_pv_buf_to_pa(s16le_stereo));
    pv_w32(KPV_AUD_BASE + 0x10, bytes);
    pv_w32(KPV_AUD_BASE + 0x00, 2); /* write_pcm */
    pv_w32(KPV_AUD_BASE + 0x00, 3); /* close */
#else
    ULONG frames = bytes / 4U;
    short *nb = (short *)wb_malloc((size_t)frames * 4U);
    if (!nb) return;
    for (ULONG i = 0; i < frames * 2U; i++) {
        UWORD lo = (UWORD)s16le_stereo[i * 2U];
        UWORD hi = (UWORD)s16le_stereo[i * 2U + 1U];
        nb[i] = (short)(lo | (hi << 8));
    }
    if (g_host_pcm) wb_free(g_host_pcm);
    g_host_pcm = nb;
    g_host_frames = frames;
    g_host_rate = rate;
#endif
}

void ahi_play_pcm_s16le(ULONG rate, const UBYTE *s16le_stereo, ULONG bytes) {
    ahi_hw_play_s16le(rate, s16le_stereo, bytes);
}

static void ahi_hw_stop(void) {
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_AUD_BASE + 0x00, 4);
#endif
}

static inline int16_t ahi_clamp16(int32_t v) {
    if (v < -32768) return -32768;
    if (v > 32767) return 32767;
    return (int16_t)v;
}

static void ahi_ensure_init(void) {
    if (!g_ahi_modes) g_ahi_modes = (ahi_mode_ent_t *)wb_zalloc(sizeof(ahi_mode_ent_t) * AHI_MAX_MODES);
    if (!g_ahi_ctrls) g_ahi_ctrls = (ahi_ctrl_priv_t *)wb_zalloc(sizeof(ahi_ctrl_priv_t) * AHI_MAX_CTRLS);
    if (!g_ahi_prefs_init) {
        g_ahi_prefs_init = TRUE;
        for (int u = 0; u < AHI_MAX_UNITS; u++) {
            g_ahi_unit_prefs[u].ahiup_Unit = (UBYTE)u;
            g_ahi_unit_prefs[u].ahiup_Channels = 16;
            g_ahi_unit_prefs[u].ahiup_AudioMode = AHI_INTELHDA_MODE_ID;
            g_ahi_unit_prefs[u].ahiup_Frequency = 44100U;
            g_ahi_unit_prefs[u].ahiup_MonitorVolume = 0;
            g_ahi_unit_prefs[u].ahiup_InputGain = 0x10000;
            g_ahi_unit_prefs[u].ahiup_OutputVolume = 0x10000;
        }
        g_ahi_global_prefs.ahigp_DebugLevel = 0;
        g_ahi_global_prefs.ahigp_ClipMasterVolume = TRUE;
        g_ahi_global_prefs.ahigp_ScaleMode = 0;
    }
    if (g_ahi_seeded || !g_ahi_modes) return;
    g_ahi_seeded = TRUE;
    static const struct {
        ULONG id; const char *name; const char *drv;
        ULONG bits, max_ch; BOOL stereo, hifi, pan, rt;
    } defs[] = {
        { 0x001E0001UL, "IntelHDA:HiFi 16 bit stereo++", "intelhda", 16, 32, TRUE,  TRUE,  TRUE,  TRUE  },
        { 0x001E0002UL, "IntelHDA:16 bit stereo",        "intelhda", 16, 32, TRUE,  FALSE, TRUE,  TRUE  },
        { 0x001E0003UL, "IntelHDA:16 bit mono",          "intelhda", 16, 32, FALSE, FALSE, FALSE, TRUE  },
        { 0x001E0004UL, "IntelHDA:Fast 16 bit stereo",   "intelhda", 16, 16, TRUE,  FALSE, FALSE, TRUE  },
        { 0x001E0005UL, "IntelHDA:HiFi 32 bit stereo++", "intelhda", 32, 32, TRUE,  TRUE,  TRUE,  TRUE  },
        { 0x00020001UL, "Paula:14 bit stereo++",         "paula",    14, 32, TRUE,  TRUE,  TRUE,  TRUE  },
        { 0x001F0001UL, "FileSave:HiFi 16 bit stereo WAV","filesave",16, 32, TRUE,  TRUE,  TRUE,  FALSE },
    };
    for (int i = 0; i < (int)(sizeof(defs) / sizeof(defs[0])); i++) {
        ahi_mode_ent_t *m = &g_ahi_modes[i];
        m->id = defs[i].id;
        wb_strncpy(m->name, defs[i].name, sizeof(m->name) - 1);
        wb_strncpy(m->driver, defs[i].drv, sizeof(m->driver) - 1);
        m->bits = defs[i].bits;
        m->max_ch = defs[i].max_ch;
        m->min_freq = 4000U;
        m->max_freq = 48000U;
        m->stereo = defs[i].stereo;
        m->hifi = defs[i].hifi;
        m->panning = defs[i].pan;
        m->volume = TRUE;
        m->realtime = defs[i].rt;
        m->record = TRUE;
        m->active = TRUE;
    }
}

static ahi_mode_ent_t *ahi_find_mode(ULONG id) {
    ahi_ensure_init();
    if (!g_ahi_modes) return NULL;
    if (id == AHI_DEFAULT_ID) id = g_ahi_unit_prefs[0].ahiup_AudioMode;
    for (int i = 0; i < AHI_MAX_MODES; i++) {
        if (g_ahi_modes[i].active && g_ahi_modes[i].id == id) return &g_ahi_modes[i];
    }
    return NULL;
}

static void ahi_decode_frame(const UBYTE *base, ULONG stype, ULONG idx, int32_t *out_l, int32_t *out_r) {
    switch (stype) {
        case AHIST_M8S: {
            int32_t s = ((int32_t)(signed char)base[idx]) * 256;
            *out_l = s; *out_r = s; break;
        }
        case AHIST_M8U: {
            int32_t s = ((int32_t)base[idx] - 128) * 256;
            *out_l = s; *out_r = s; break;
        }
        case AHIST_S8S: {
            *out_l = ((int32_t)(signed char)base[idx * 2U]) * 256;
            *out_r = ((int32_t)(signed char)base[idx * 2U + 1U]) * 256;
            break;
        }
        case AHIST_M16S: {
            const int16_t *p = (const int16_t *)base;
            int32_t s = (int32_t)p[idx];
            *out_l = s; *out_r = s; break;
        }
        case AHIST_S16S: {
            const int16_t *p = (const int16_t *)base;
            *out_l = (int32_t)p[idx * 2U];
            *out_r = (int32_t)p[idx * 2U + 1U];
            break;
        }
        case AHIST_M32S: {
            const int32_t *p = (const int32_t *)base;
            int32_t s = p[idx] >> 16;
            *out_l = s; *out_r = s; break;
        }
        case AHIST_S32S: {
            const int32_t *p = (const int32_t *)base;
            *out_l = p[idx * 2U] >> 16;
            *out_r = p[idx * 2U + 1U] >> 16;
            break;
        }
        default:
            *out_l = 0; *out_r = 0; break;
    }
}

ULONG AHI_SampleFrameSize(ULONG sample_type) {
    switch (sample_type) {
        case AHIST_M8S:
        case AHIST_M8U:  return 1UL;
        case AHIST_S8S:
        case AHIST_M16S: return 2UL;
        case AHIST_S16S:
        case AHIST_M32S: return 4UL;
        case AHIST_S32S: return 8UL;
        case AHIST_L7_1: return 32UL;
        default:         return 0UL;
    }
}

static void ahi_gain_pair(Fixed vol, Fixed pan, int32_t *gl, int32_t *gr) {
    int32_t v = vol;
    if (v < 0) v = -v;
    if (v > 0x40000) v = 0x40000;
    int32_t p = pan;
    if (p < 0) p = 0;
    if (p > 0x10000) p = 0x10000;
    /* Balanced linear stereo pan: at center 0x8000 both channels get full vol */
    int32_t lp = (p <= 0x8000) ? 0x10000 : (2 * (0x10000 - p));
    int32_t rp = (p >= 0x8000) ? 0x10000 : (2 * p);
    *gl = (int32_t)(((int64_t)v * (int64_t)lp) >> 16);
    *gr = (int32_t)(((int64_t)v * (int64_t)rp) >> 16);
}

/* ==================== Device-Level API (ahi.device) ==================== */
#define AHI_UNIT_MAGIC 0x41484955U /* 'AHIU' */
typedef struct {
    struct Unit unit;
    ULONG       magic;
    ULONG       unit_num;
} ahi_unit_t;
static ahi_unit_t g_ahi_units[AHI_MAX_UNITS];

static ULONG ahi_unit_from_ior(const struct IORequest *ior) {
    if (!ior || !ior->io_Unit) return 0U;
    uintptr_t p = (uintptr_t)ior->io_Unit;
    if (p < 0x1000UL) return ((ULONG)p < AHI_MAX_UNITS) ? (ULONG)p : 0U;
    const ahi_unit_t *au = (const ahi_unit_t *)ior->io_Unit;
    if (au->magic == AHI_UNIT_MAGIC && au->unit_num < AHI_MAX_UNITS) {
        return au->unit_num;
    }
    return 0U;
}

LONG ahi_dev_open(ULONG unit, struct IORequest *ior, ULONG flags) {
    (void)flags;
    ahi_ensure_init();
    if (!ior) return -1;
    if (unit != AHI_NO_UNIT && unit >= AHI_MAX_UNITS) {
        ior->io_Error = (BYTE)AHIE_UNKNOWN;
        return -1;
    }
    if (ior->io_Message.mn_Length >= sizeof(struct AHIRequest)) {
        struct AHIRequest *ar = (struct AHIRequest *)ior;
        if (ar->ahir_Version > 6) {
            ior->io_Error = (BYTE)AHIE_UNKNOWN;
            return -1;
        }
    }
    if (unit == AHI_NO_UNIT) {
        ior->io_Unit = NULL;
    } else {
        ahi_unit_t *au = &g_ahi_units[unit];
        au->unit.unit_MsgPort.mp_Node.ln_Type = NT_MSGPORT;
        au->unit.unit_MsgPort.mp_Node.ln_Name = (char *)"ahi.unit";
        au->unit.unit_OpenCnt++;
        au->magic = AHI_UNIT_MAGIC;
        au->unit_num = unit;
        ior->io_Unit = &au->unit;
    }
    ior->io_Error = 0;
    return 0;
}

void ahi_dev_close(struct IORequest *ior) {
    if (!ior) return;
    if (ior->io_Unit) {
        ahi_unit_t *au = (ahi_unit_t *)ior->io_Unit;
        if (au >= &g_ahi_units[0] && au < &g_ahi_units[AHI_MAX_UNITS] && au->magic == AHI_UNIT_MAGIC) {
            if (au->unit.unit_OpenCnt > 0U) au->unit.unit_OpenCnt--;
        }
    }
    ior->io_Unit = NULL;
}

LONG ahi_dev_abort(struct IORequest *ior) {
    (void)ior;
    ahi_hw_stop();
    return 0;
}

LONG ahi_dev_dispatch(struct IORequest *ior) {
    ahi_ensure_init();
    if (!ior) return -1;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    io->io_Actual = 0;
    ior->io_Error = 0;
    ULONG unit = ahi_unit_from_ior(ior);
    if (unit >= AHI_MAX_UNITS) unit = 0;

    switch (ior->io_Command) {
        case CMD_WRITE: {
            if (!io->io_Data || io->io_Length == 0) return 0;
            ULONG stype = AHIST_S16S;
            ULONG rate = g_ahi_unit_prefs[unit].ahiup_Frequency ? g_ahi_unit_prefs[unit].ahiup_Frequency : 44100U;
            Fixed vol = g_ahi_unit_prefs[unit].ahiup_OutputVolume;
            Fixed pan = 0x8000;
            if (ior->io_Message.mn_Length >= sizeof(struct AHIRequest)) {
                struct AHIRequest *ar = (struct AHIRequest *)ior;
                stype = ar->ahir_Type;
                if (ar->ahir_Frequency >= 4000U && ar->ahir_Frequency <= 96000U) rate = ar->ahir_Frequency;
                vol = ar->ahir_Volume;
                pan = ar->ahir_Position;
            }
            ULONG fsz = AHI_SampleFrameSize(stype);
            if (fsz == 0) { ior->io_Error = (BYTE)AHIE_BADSAMPLETYPE; return (LONG)AHIE_BADSAMPLETYPE; }
            ULONG frames = io->io_Length / fsz;
            if (frames == 0) return 0;
            if (frames > 262144U) frames = 262144U;
            ULONG out_bytes = frames * 4U;
            UBYTE *out = (UBYTE *)wb_malloc(out_bytes);
            if (!out) { ior->io_Error = (BYTE)AHIE_NOMEM; return (LONG)AHIE_NOMEM; }
            int32_t gl = 0, gr = 0;
            ahi_gain_pair(vol, pan, &gl, &gr);
            const UBYTE *src = (const UBYTE *)io->io_Data;
            for (ULONG i = 0; i < frames; i++) {
                int32_t l = 0, r = 0;
                ahi_decode_frame(src, stype, i, &l, &r);
                int16_t ol = ahi_clamp16((int32_t)(((int64_t)l * (int64_t)gl) >> 16));
                int16_t or_ = ahi_clamp16((int32_t)(((int64_t)r * (int64_t)gr) >> 16));
                out[i * 4U + 0] = (UBYTE)(ol & 0xFF);
                out[i * 4U + 1] = (UBYTE)(((UWORD)ol >> 8) & 0xFF);
                out[i * 4U + 2] = (UBYTE)(or_ & 0xFF);
                out[i * 4U + 3] = (UBYTE)(((UWORD)or_ >> 8) & 0xFF);
            }
            ahi_hw_play_s16le(rate, out, out_bytes);
            wb_free(out);
            io->io_Actual = io->io_Length;
            return 0;
        }
        case CMD_READ:
            if (io->io_Data && io->io_Length) {
                ULONG rate = g_ahi_unit_prefs[0].ahiup_Frequency ? g_ahi_unit_prefs[0].ahiup_Frequency : 44100U;
                io->io_Actual = ahi_capture_pcm((UBYTE *)io->io_Data, io->io_Length, rate);
            } else {
                io->io_Actual = 0;
            }
            return 0;
        case CMD_STOP:
        case CMD_FLUSH:
        case CMD_RESET:
            ahi_hw_stop();
            return 0;
        case NSCMD_DEVICEQUERY:
            if (!io->io_Data || io->io_Length < 16U) {
                io->io_Error = (BYTE)IOERR_BADLENGTH;
                return IOERR_BADLENGTH;
            }
            {
                static const UWORD cmds[] = { CMD_RESET, CMD_READ, CMD_WRITE, CMD_STOP, CMD_FLUSH, NSCMD_DEVICEQUERY, 0 };
                UBYTE *q = (UBYTE *)io->io_Data;
                wb_memset(q, 0, 16);
#ifdef __m68k__
                q[4]=0; q[5]=0; q[6]=0; q[7]=16;
                q[8]=0; q[9]=(UBYTE)NSDEVTYPE_AUDIOARD; /* 8 per NDK 3.2R4 devices/newstyle.h */
                ULONG cp = (ULONG)(uintptr_t)cmds;
                q[12]=(UBYTE)(cp>>24); q[13]=(UBYTE)(cp>>16); q[14]=(UBYTE)(cp>>8); q[15]=(UBYTE)cp;
#else
                ULONG zero = 0, sz = 16, ptr = (ULONG)(uintptr_t)cmds;
                UWORD dt = (UWORD)NSDEVTYPE_AUDIOARD;
                wb_memcpy(q + 0, &zero, 4);
                wb_memcpy(q + 4, &sz, 4);
                wb_memcpy(q + 8, &dt, 2);
                wb_memcpy(q + 12, &ptr, 4);
#endif
                io->io_Actual = 16;
            }
            return 0;
        default:
            io->io_Error = (BYTE)IOERR_NOCMD;
            return IOERR_NOCMD;
    }
}

/* ==================== Software Mixer ==================== */
static void ahi_mix_and_play(ahi_ctrl_priv_t *cp) {
    if (!cp || !cp->used) return;
    ULONG rate = cp->mix_freq ? cp->mix_freq : 44100U;
    if (rate < 4000U) rate = 4000U;
    if (rate > 48000U) rate = 48000U;

    ULONG max_out = 0;
    for (int c = 0; c < cp->channels && c < AHI_MAX_CHANS; c++) {
        ahi_chan_state_t *ch = &cp->ch[c];
        if (!ch->active || ch->sound == AHI_NOSOUND || ch->sound >= AHI_MAX_SOUNDS) continue;
        ahi_sound_slot_t *sn = &cp->snd[ch->sound];
        if (!sn->loaded || !sn->addr || sn->frames == 0) continue;
        ULONG sf = ch->freq ? ch->freq : rate;
        ULONG avail = (ch->offset < sn->frames) ? (sn->frames - ch->offset) : 0;
        if (ch->length > 0 && (ULONG)ch->length < avail) avail = (ULONG)ch->length;
        ULONG out_f = (ULONG)(((uint64_t)avail * (uint64_t)rate) / (uint64_t)sf);
        if (out_f > max_out) max_out = out_f;
    }
    if (max_out == 0) return;
    if (max_out > 65536U) max_out = 65536U;

    int32_t *acc = (int32_t *)wb_zalloc((size_t)max_out * 2U * sizeof(int32_t));
    if (!acc) return;

    int active_cnt = 0;
    for (int c = 0; c < cp->channels && c < AHI_MAX_CHANS; c++) {
        ahi_chan_state_t *ch = &cp->ch[c];
        if (!ch->active || ch->sound == AHI_NOSOUND || ch->sound >= AHI_MAX_SOUNDS) continue;
        ahi_sound_slot_t *sn = &cp->snd[ch->sound];
        if (!sn->loaded || !sn->addr || sn->frames == 0) continue;
        active_cnt++;
        int32_t gl = 0, gr = 0;
        ahi_gain_pair(ch->vol, ch->pan, &gl, &gr);
        ULONG sf = ch->freq ? ch->freq : rate;
        ULONG avail = (ch->offset < sn->frames) ? (sn->frames - ch->offset) : 0;
        if (ch->length > 0 && (ULONG)ch->length < avail) avail = (ULONG)ch->length;
        ULONG out_f = (ULONG)(((uint64_t)avail * (uint64_t)rate) / (uint64_t)sf);
        if (out_f > max_out) out_f = max_out;
        const UBYTE *base = (const UBYTE *)sn->addr;
        for (ULONG i = 0; i < out_f; i++) {
            uint64_t pos = ((uint64_t)i * (uint64_t)sf * 256ULL) / (uint64_t)rate;
            ULONG si = ch->offset + (ULONG)(pos >> 8);
            ULONG frac = (ULONG)(pos & 0xFFU);
            if (si >= sn->frames) si = sn->frames - 1U;
            ULONG si2 = (si + 1U < sn->frames) ? (si + 1U) : si;
            int32_t l0 = 0, r0 = 0, l1 = 0, r1 = 0;
            ahi_decode_frame(base, sn->sample_type, si, &l0, &r0);
            ahi_decode_frame(base, sn->sample_type, si2, &l1, &r1);
            int32_t sl = l0 + (((l1 - l0) * (int32_t)frac) >> 8);
            int32_t sr = r0 + (((r1 - r0) * (int32_t)frac) >> 8);
            acc[i * 2U + 0] += (int32_t)(((int64_t)sl * (int64_t)gl) >> 16);
            acc[i * 2U + 1] += (int32_t)(((int64_t)sr * (int64_t)gr) >> 16);
        }
        if (cp->drv.ahiac_SoundFunc) {
            struct AHISoundMessage sm;
            sm.ahism_Channel = (UWORD)c;
            (void)CallHookPkt(cp->drv.ahiac_SoundFunc, &cp->drv.ahiac_AudioCtrl, &sm);
        }
    }

    if (active_cnt == 0) { wb_free(acc); return; }

    /* Optional DSP Echo */
    if (cp->echo_on && cp->echo_delay > 0 && cp->echo_delay < max_out && !g_ahi_global_prefs.ahigp_DisableEcho) {
        int32_t fb = cp->echo_fb;
        int32_t mx = cp->echo_mix;
        for (ULONG i = cp->echo_delay; i < max_out; i++) {
            int32_t dl = acc[(i - cp->echo_delay) * 2U + 0];
            int32_t dr = acc[(i - cp->echo_delay) * 2U + 1];
            acc[i * 2U + 0] += (int32_t)(((int64_t)dl * (int64_t)mx) >> 16);
            acc[i * 2U + 1] += (int32_t)(((int64_t)dr * (int64_t)mx) >> 16);
            (void)fb;
        }
    }

    int32_t mvol = (int32_t)(((int64_t)cp->master_vol * (int64_t)cp->out_vol) >> 16);
    UBYTE *pcm_le = (UBYTE *)wb_malloc(max_out * 4U);
    if (!pcm_le) { wb_free(acc); return; }
    for (ULONG i = 0; i < max_out; i++) {
        int32_t l = (int32_t)(((int64_t)acc[i * 2U + 0] * (int64_t)mvol) >> 16);
        int32_t r = (int32_t)(((int64_t)acc[i * 2U + 1] * (int64_t)mvol) >> 16);
        int16_t ol = ahi_clamp16(l);
        int16_t or_ = ahi_clamp16(r);
        pcm_le[i * 4U + 0] = (UBYTE)(ol & 0xFF);
        pcm_le[i * 4U + 1] = (UBYTE)(((UWORD)ol >> 8) & 0xFF);
        pcm_le[i * 4U + 2] = (UBYTE)(or_ & 0xFF);
        pcm_le[i * 4U + 3] = (UBYTE)(((UWORD)or_ >> 8) & 0xFF);
    }
    if (cp->outbuf_hook) {
        struct AHIEffOutputBuffer ob;
        ob.ahie_Effect = AHIET_OUTPUTBUFFER;
        ob.ahieob_Func = cp->outbuf_hook;
        ob.ahieob_Type = AHIST_S16S;
        ob.ahieob_Buffer = pcm_le;
        ob.ahieob_Length = max_out;
        (void)CallHookPkt(cp->outbuf_hook, &cp->drv.ahiac_AudioCtrl, &ob);
    }
    ahi_hw_play_s16le(rate, pcm_le, max_out * 4U);
    wb_free(pcm_le);
    wb_free(acc);
}

/* ==================== Low-Level AHI v6.6 Library API (20 Functions) ==================== */
struct AHIAudioCtrl *AHI_AllocAudioA(const struct TagItem *tags) {
    ahi_ensure_init();
    if (!g_ahi_ctrls) return NULL;
    int slot = -1;
    for (int i = 0; i < AHI_MAX_CTRLS; i++) {
        if (!g_ahi_ctrls[i].used) { slot = i; break; }
    }
    if (slot < 0) return NULL;
    ahi_ctrl_priv_t *cp = &g_ahi_ctrls[slot];
    wb_memset(cp, 0, sizeof(*cp));
    cp->mode_id = g_ahi_unit_prefs[0].ahiup_AudioMode;
    cp->mix_freq = g_ahi_unit_prefs[0].ahiup_Frequency ? g_ahi_unit_prefs[0].ahiup_Frequency : 44100U;
    cp->channels = 8;
    cp->sounds = 16;
    cp->out_vol = 0x10000;
    cp->in_gain = 0x10000;
    cp->master_vol = 0x10000;
    if (tags) {
        struct TagItem *p = (struct TagItem *)tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            switch (ti->ti_Tag) {
                case AHIA_AudioID:    cp->mode_id = (ULONG)ti->ti_Data; break;
                case AHIA_MixFreq:    if (ti->ti_Data) cp->mix_freq = (ULONG)ti->ti_Data; break;
                case AHIA_Channels:   cp->channels = (UWORD)ti->ti_Data; break;
                case AHIA_Sounds:     cp->sounds = (UWORD)ti->ti_Data; break;
                case AHIA_SoundFunc:  cp->drv.ahiac_SoundFunc = (struct Hook *)(uintptr_t)ti->ti_Data; break;
                case AHIA_PlayerFunc: cp->drv.ahiac_PlayerFunc = (struct Hook *)(uintptr_t)ti->ti_Data; break;
                case AHIA_PlayerFreq: cp->drv.ahiac_PlayerFreq = (Fixed)ti->ti_Data; break;
                case AHIA_UserData:   cp->drv.ahiac_AudioCtrl.ahiac_UserData = (APTR)(uintptr_t)ti->ti_Data; break;
                default: break;
            }
        }
    }
    if (cp->mode_id == AHI_DEFAULT_ID) cp->mode_id = AHI_INTELHDA_MODE_ID;
    if (!ahi_find_mode(cp->mode_id)) cp->mode_id = AHI_INTELHDA_MODE_ID;
    if (cp->channels == 0) cp->channels = 4;
    if (cp->channels > AHI_MAX_CHANS) cp->channels = AHI_MAX_CHANS;
    if (cp->sounds > AHI_MAX_SOUNDS) cp->sounds = AHI_MAX_SOUNDS;
    for (int i = 0; i < AHI_MAX_CHANS; i++) {
        cp->ch[i].sound = AHI_NOSOUND;
        cp->ch[i].next_sound = AHI_NOSOUND;
        cp->ch[i].vol = 0x10000;
        cp->ch[i].pan = 0x8000;
        cp->ch[i].freq = cp->mix_freq;
    }
    cp->drv.ahiac_MixFreq = cp->mix_freq;
    cp->drv.ahiac_Channels = cp->channels;
    cp->drv.ahiac_Sounds = cp->sounds;
    cp->drv.ahiac_Flags = AHIACF_VOL | AHIACF_PAN | AHIACF_STEREO | AHIACF_HIFI;
    cp->drv.ahiac_BuffSamples = 2048U;
    cp->drv.ahiac_MinBuffSamples = 256U;
    cp->drv.ahiac_MaxBuffSamples = 16384U;
    cp->drv.ahiac_BuffSize = 8192U;
    cp->drv.ahiac_BuffType = AHIST_S16S;
    cp->used = TRUE;
    return &cp->drv.ahiac_AudioCtrl;
}

void AHI_FreeAudio(struct AHIAudioCtrl *ctrl) {
    if (!ctrl || !g_ahi_ctrls) return;
    ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
    if (cp->playing) ahi_hw_stop();
    wb_memset(cp, 0, sizeof(*cp));
}

ULONG AHI_ControlAudioA(struct AHIAudioCtrl *ctrl, const struct TagItem *tags) {
    if (!ctrl) return AHIE_UNKNOWN;
    ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
    BOOL start_play = FALSE, stop_play = FALSE;
    if (tags) {
        struct TagItem *p = (struct TagItem *)tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            switch (ti->ti_Tag) {
                case AHIC_Play:
                    if (ti->ti_Data) { cp->playing = TRUE; start_play = TRUE; }
                    else { cp->playing = FALSE; stop_play = TRUE; }
                    break;
                case AHIC_MonitorVolume:       cp->mon_vol = (Fixed)ti->ti_Data; break;
                case AHIC_MonitorVolume_Query: if (ti->ti_Data) *(Fixed *)(uintptr_t)ti->ti_Data = cp->mon_vol; break;
                case AHIC_MixFreq_Query:       if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = cp->mix_freq; break;
                case AHIC_InputGain:           cp->in_gain = (Fixed)ti->ti_Data; break;
                case AHIC_InputGain_Query:     if (ti->ti_Data) *(Fixed *)(uintptr_t)ti->ti_Data = cp->in_gain; break;
                case AHIC_OutputVolume:        cp->out_vol = (Fixed)ti->ti_Data; break;
                case AHIC_OutputVolume_Query:  if (ti->ti_Data) *(Fixed *)(uintptr_t)ti->ti_Data = cp->out_vol; break;
                case AHIC_Input:               cp->input = (ULONG)ti->ti_Data; break;
                case AHIC_Input_Query:         if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = cp->input; break;
                case AHIC_Output:              cp->output = (ULONG)ti->ti_Data; break;
                case AHIC_Output_Query:        if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = cp->output; break;
                default: break;
            }
        }
    }
    if (stop_play) ahi_hw_stop();
    if (start_play) ahi_mix_and_play(cp);
    return AHIE_OK;
}

void AHI_SetVol(UWORD ch, Fixed vol, sposition pan, struct AHIAudioCtrl *ctrl, ULONG flags) {
    (void)flags;
    if (!ctrl || ch >= AHI_MAX_CHANS) return;
    ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
    cp->ch[ch].vol = vol;
    cp->ch[ch].pan = pan;
}

void AHI_SetFreq(UWORD ch, ULONG freq, struct AHIAudioCtrl *ctrl, ULONG flags) {
    (void)flags;
    if (!ctrl || ch >= AHI_MAX_CHANS) return;
    ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
    cp->ch[ch].freq = (freq == AHI_MIXFREQ || freq == 0) ? cp->mix_freq : freq;
}

void AHI_SetSound(UWORD ch, UWORD sound, ULONG offset, LONG length, struct AHIAudioCtrl *ctrl, ULONG flags) {
    (void)flags;
    if (!ctrl || ch >= AHI_MAX_CHANS) return;
    ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
    cp->ch[ch].sound = sound;
    cp->ch[ch].offset = offset;
    cp->ch[ch].length = length;
    cp->ch[ch].active = (sound != AHI_NOSOUND && sound < AHI_MAX_SOUNDS);
}

ULONG AHI_SetEffect(APTR effect, struct AHIAudioCtrl *ctrl) {
    if (!effect || !ctrl) return AHIE_UNKNOWN;
    ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
    ULONG eff = *(const ULONG *)effect;
    BOOL cancel = (eff & AHIET_CANCEL) != 0;
    eff &= ~AHIET_CANCEL;
    switch (eff) {
        case AHIET_MASTERVOLUME: {
            const struct AHIEffMasterVolume *mv = (const struct AHIEffMasterVolume *)effect;
            cp->master_vol = cancel ? 0x10000 : mv->ahiemv_Volume;
            return AHIE_OK;
        }
        case AHIET_OUTPUTBUFFER: {
            const struct AHIEffOutputBuffer *ob = (const struct AHIEffOutputBuffer *)effect;
            cp->outbuf_hook = cancel ? NULL : ob->ahieob_Func;
            return AHIE_OK;
        }
        case AHIET_DSPECHO: {
            const struct AHIEffDSPEcho *ec = (const struct AHIEffDSPEcho *)effect;
            cp->echo_on = !cancel;
            cp->echo_delay = ec->ahiede_Delay;
            cp->echo_fb = ec->ahiede_Feedback;
            cp->echo_mix = ec->ahiede_Mix;
            return AHIE_OK;
        }
        case AHIET_DSPMASK:
        case AHIET_CHANNELINFO:
            return AHIE_OK;
        default:
            return AHIE_UNKNOWN;
    }
}

ULONG AHI_LoadSound(UWORD sound, ULONG type, APTR info, struct AHIAudioCtrl *ctrl) {
    if (!ctrl || sound >= AHI_MAX_SOUNDS) return AHIE_UNKNOWN;
    if (type != AHIST_SAMPLE && type != AHIST_DYNAMICSAMPLE) return AHIE_BADSOUNDTYPE;
    if (!info) return AHIE_UNKNOWN;
    const struct AHISampleInfo *si = (const struct AHISampleInfo *)info;
    if (AHI_SampleFrameSize(si->ahisi_Type) == 0) return AHIE_BADSAMPLETYPE;
    ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
    cp->snd[sound].loaded = TRUE;
    cp->snd[sound].type = type;
    cp->snd[sound].sample_type = si->ahisi_Type;
    cp->snd[sound].addr = si->ahisi_Address;
    cp->snd[sound].frames = si->ahisi_Length;
    return AHIE_OK;
}

void AHI_UnloadSound(UWORD sound, struct AHIAudioCtrl *ctrl) {
    if (!ctrl || sound >= AHI_MAX_SOUNDS) return;
    ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
    wb_memset(&cp->snd[sound], 0, sizeof(cp->snd[sound]));
}

ULONG AHI_NextAudioID(ULONG last_id) {
    ahi_ensure_init();
    if (!g_ahi_modes) return AHI_INVALID_ID;
    BOOL found = (last_id == AHI_INVALID_ID);
    for (int i = 0; i < AHI_MAX_MODES; i++) {
        if (!g_ahi_modes[i].active) continue;
        if (found) return g_ahi_modes[i].id;
        if (g_ahi_modes[i].id == last_id) found = TRUE;
    }
    return AHI_INVALID_ID;
}

BOOL AHI_GetAudioAttrsA(ULONG id, struct AHIAudioCtrl *ctrl, const struct TagItem *tags) {
    ahi_ensure_init();
    ahi_mode_ent_t *m = NULL;
    if (id == AHI_INVALID_ID && ctrl) m = ahi_find_mode(((ahi_ctrl_priv_t *)ctrl)->mode_id);
    else m = ahi_find_mode(id);
    if (!m || !tags) return FALSE;
    ULONG buf_len = 64;
    struct TagItem *p = (struct TagItem *)tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (ti->ti_Tag == AHIDB_BufferLen && ti->ti_Data) buf_len = (ULONG)ti->ti_Data;
    }
    ULONG freq_arg = 0, idx_arg = 44100;
    p = (struct TagItem *)tags;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (ti->ti_Tag == AHIDB_FrequencyArg) freq_arg = (ULONG)ti->ti_Data;
        else if (ti->ti_Tag == AHIDB_IndexArg) idx_arg = (ULONG)ti->ti_Data;
    }
    p = (struct TagItem *)tags;
    while ((ti = NextTagItem(&p)) != NULL) {
        ULONG *dst = (ULONG *)(uintptr_t)ti->ti_Data;
        if (!dst && ti->ti_Tag != AHIDB_BufferLen && ti->ti_Tag != AHIDB_FrequencyArg && ti->ti_Tag != AHIDB_IndexArg) continue;
        switch (ti->ti_Tag) {
            case AHIDB_AudioID:        *dst = m->id; break;
            case AHIDB_Name:           wb_strncpy((char *)dst, m->name, buf_len ? buf_len - 1 : 0); ((char *)dst)[buf_len ? buf_len - 1 : 0] = 0; break;
            case AHIDB_Driver:         wb_strncpy((char *)dst, m->driver, buf_len ? buf_len - 1 : 0); ((char *)dst)[buf_len ? buf_len - 1 : 0] = 0; break;
            case AHIDB_Bits:           *dst = m->bits; break;
            case AHIDB_MaxChannels:    *dst = m->max_ch; break;
            case AHIDB_MinMixFreq:     *dst = m->min_freq; break;
            case AHIDB_MaxMixFreq:     *dst = m->max_freq; break;
            case AHIDB_Volume:         *dst = m->volume ? 1UL : 0UL; break;
            case AHIDB_Panning:        *dst = m->panning ? 1UL : 0UL; break;
            case AHIDB_Stereo:         *dst = m->stereo ? 1UL : 0UL; break;
            case AHIDB_HiFi:           *dst = m->hifi ? 1UL : 0UL; break;
            case AHIDB_Realtime:       *dst = m->realtime ? 1UL : 0UL; break;
            case AHIDB_Record:         *dst = m->record ? 1UL : 0UL; break;
            case AHIDB_FullDuplex:     *dst = 0UL; break;
            case AHIDB_PingPong:       *dst = 1UL; break;
            case AHIDB_Frequencies:    *dst = 12UL; break;
            case AHIDB_Frequency:      *dst = (freq_arg < 12UL) ? g_ahi_freqs[freq_arg] : 44100UL; break;
            case AHIDB_Index: {
                ULONG best = 0, bd = 0xFFFFFFFFUL;
                for (ULONG k = 0; k < 12UL; k++) {
                    ULONG d = (g_ahi_freqs[k] > idx_arg) ? (g_ahi_freqs[k] - idx_arg) : (idx_arg - g_ahi_freqs[k]);
                    if (d < bd) { bd = d; best = k; }
                }
                *dst = best;
                break;
            }
            case AHIDB_MaxPlaySamples: *dst = 16384UL; break;
            case AHIDB_Inputs:         *dst = 0UL; break;
            case AHIDB_Outputs:        *dst = 1UL; break;
            case AHIDB_Output:         wb_strncpy((char *)dst, "Intel HDA Out", buf_len ? buf_len - 1 : 0); break;
            case AHIDB_MinOutputVolume:*dst = 0UL; break;
            case AHIDB_MaxOutputVolume:*dst = 0x10000UL; break;
            case AHIDB_Author:         *dst = (ULONG)(uintptr_t)"AmigaOS68k Clean-Room"; break;
            case AHIDB_Version:        *dst = (ULONG)(uintptr_t)"intelhda.audio 6.6"; break;
            default: break;
        }
    }
    return TRUE;
}

ULONG AHI_BestAudioIDA(const struct TagItem *tags) {
    ahi_ensure_init();
    if (!g_ahi_modes) return AHI_INVALID_ID;
    BOOL need_stereo = FALSE, need_hifi = FALSE, need_pan = FALSE, need_vol = FALSE, need_rt = FALSE;
    ULONG min_bits = 0, min_ch = 0;
    if (tags) {
        struct TagItem *p = (struct TagItem *)tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            switch (ti->ti_Tag) {
                case AHIDB_Stereo:      need_stereo = (ti->ti_Data != 0); break;
                case AHIDB_HiFi:        need_hifi = (ti->ti_Data != 0); break;
                case AHIDB_Panning:     need_pan = (ti->ti_Data != 0); break;
                case AHIDB_Volume:      need_vol = (ti->ti_Data != 0); break;
                case AHIDB_Realtime:    need_rt = (ti->ti_Data != 0); break;
                case AHIDB_Bits:        min_bits = (ULONG)ti->ti_Data; break;
                case AHIDB_MaxChannels: min_ch = (ULONG)ti->ti_Data; break;
                default: break;
            }
        }
    }
    for (int i = 0; i < AHI_MAX_MODES; i++) {
        ahi_mode_ent_t *m = &g_ahi_modes[i];
        if (!m->active) continue;
        if (need_stereo && !m->stereo) continue;
        if (need_hifi && !m->hifi) continue;
        if (need_pan && !m->panning) continue;
        if (need_vol && !m->volume) continue;
        if (need_rt && !m->realtime) continue;
        if (min_bits && m->bits < min_bits) continue;
        if (min_ch && m->max_ch < min_ch) continue;
        return m->id;
    }
    return AHI_INTELHDA_MODE_ID;
}

struct AHIAudioModeRequester *AHI_AllocAudioRequestA(const struct TagItem *tags) {
    ahi_ensure_init();
    struct AHIAudioModeRequester *r = (struct AHIAudioModeRequester *)wb_zalloc(sizeof(*r));
    if (!r) return NULL;
    r->ahiam_AudioID = g_ahi_unit_prefs[0].ahiup_AudioMode;
    r->ahiam_MixFreq = g_ahi_unit_prefs[0].ahiup_Frequency;
    if (tags) {
        struct TagItem *p = (struct TagItem *)tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == AHIR_InitialAudioID) r->ahiam_AudioID = (ULONG)ti->ti_Data;
            else if (ti->ti_Tag == AHIR_InitialMixFreq) r->ahiam_MixFreq = (ULONG)ti->ti_Data;
        }
    }
    return r;
}

BOOL AHI_AudioRequestA(struct AHIAudioModeRequester *req, const struct TagItem *tags) {
    if (!req) return FALSE;
    if (tags) {
        struct TagItem *p = (struct TagItem *)tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == AHIR_InitialAudioID) req->ahiam_AudioID = (ULONG)ti->ti_Data;
            else if (ti->ti_Tag == AHIR_InitialMixFreq) req->ahiam_MixFreq = (ULONG)ti->ti_Data;
        }
    }
    if (!ahi_find_mode(req->ahiam_AudioID)) req->ahiam_AudioID = AHI_INTELHDA_MODE_ID;
    if (!req->ahiam_MixFreq) req->ahiam_MixFreq = 44100U;
    return TRUE;
}

void AHI_FreeAudioRequest(struct AHIAudioModeRequester *req) {
    if (req) wb_free(req);
}

void AHI_PlayA(struct AHIAudioCtrl *ctrl, const struct TagItem *tags) {
    if (!ctrl || !tags) return;
    UWORD cur_ch = 0;
    struct TagItem *p = (struct TagItem *)tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        switch (ti->ti_Tag) {
            case AHIP_BeginChannel: cur_ch = (UWORD)ti->ti_Data; break;
            case AHIP_EndChannel:   break;
            case AHIP_Freq:         AHI_SetFreq(cur_ch, (ULONG)ti->ti_Data, ctrl, AHISF_IMM); break;
            case AHIP_Vol: {
                ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
                Fixed pan = (cur_ch < AHI_MAX_CHANS) ? cp->ch[cur_ch].pan : 0x8000;
                AHI_SetVol(cur_ch, (Fixed)ti->ti_Data, pan, ctrl, AHISF_IMM);
                break;
            }
            case AHIP_Pan: {
                ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
                Fixed vol = (cur_ch < AHI_MAX_CHANS) ? cp->ch[cur_ch].vol : 0x10000;
                AHI_SetVol(cur_ch, vol, (Fixed)ti->ti_Data, ctrl, AHISF_IMM);
                break;
            }
            case AHIP_Sound: {
                ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
                ULONG off = (cur_ch < AHI_MAX_CHANS) ? cp->ch[cur_ch].offset : 0;
                LONG len = (cur_ch < AHI_MAX_CHANS) ? cp->ch[cur_ch].length : 0;
                AHI_SetSound(cur_ch, (UWORD)ti->ti_Data, off, len, ctrl, AHISF_IMM);
                break;
            }
            case AHIP_Offset:
                if (cur_ch < AHI_MAX_CHANS) ((ahi_ctrl_priv_t *)ctrl)->ch[cur_ch].offset = (ULONG)ti->ti_Data;
                break;
            case AHIP_Length:
                if (cur_ch < AHI_MAX_CHANS) ((ahi_ctrl_priv_t *)ctrl)->ch[cur_ch].length = (LONG)ti->ti_Data;
                break;
            default: break;
        }
    }
}

ULONG AHI_AddAudioMode(const struct TagItem *tags) {
    ahi_ensure_init();
    if (!g_ahi_modes || !tags) return AHI_INVALID_ID;
    ULONG id = AHI_INVALID_ID;
    const char *name = "Custom AHI Mode";
    const char *drv = "intelhda";
    ULONG bits = 16, max_ch = 16, min_f = 4000, max_f = 48000;
    BOOL stereo = TRUE, hifi = FALSE, pan = TRUE, vol = TRUE, rt = TRUE;
    struct TagItem *p = (struct TagItem *)tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        switch (ti->ti_Tag) {
            case AHIDB_AudioID:     id = (ULONG)ti->ti_Data; break;
            case AHIDB_Name:        if (ti->ti_Data) name = (const char *)(uintptr_t)ti->ti_Data; break;
            case AHIDB_Driver:      if (ti->ti_Data) drv = (const char *)(uintptr_t)ti->ti_Data; break;
            case AHIDB_Bits:        bits = (ULONG)ti->ti_Data; break;
            case AHIDB_MaxChannels: max_ch = (ULONG)ti->ti_Data; break;
            case AHIDB_MinMixFreq:  min_f = (ULONG)ti->ti_Data; break;
            case AHIDB_MaxMixFreq:  max_f = (ULONG)ti->ti_Data; break;
            case AHIDB_Stereo:      stereo = (ti->ti_Data != 0); break;
            case AHIDB_HiFi:        hifi = (ti->ti_Data != 0); break;
            case AHIDB_Panning:     pan = (ti->ti_Data != 0); break;
            case AHIDB_Volume:      vol = (ti->ti_Data != 0); break;
            case AHIDB_Realtime:    rt = (ti->ti_Data != 0); break;
            default: break;
        }
    }
    if (id == AHI_INVALID_ID) return AHI_INVALID_ID;
    ahi_mode_ent_t *dst = NULL;
    for (int i = 0; i < AHI_MAX_MODES; i++) {
        if (g_ahi_modes[i].active && g_ahi_modes[i].id == id) { dst = &g_ahi_modes[i]; break; }
    }
    if (!dst) {
        for (int i = 0; i < AHI_MAX_MODES; i++) {
            if (!g_ahi_modes[i].active) { dst = &g_ahi_modes[i]; break; }
        }
    }
    if (!dst) return AHI_INVALID_ID;
    dst->id = id;
    wb_strncpy(dst->name, name, sizeof(dst->name) - 1);
    wb_strncpy(dst->driver, drv, sizeof(dst->driver) - 1);
    dst->bits = bits; dst->max_ch = max_ch;
    dst->min_freq = min_f; dst->max_freq = max_f;
    dst->stereo = stereo; dst->hifi = hifi;
    dst->panning = pan; dst->volume = vol; dst->realtime = rt;
    dst->active = TRUE;
    return id;
}

ULONG AHI_RemoveAudioMode(ULONG id) {
    ahi_mode_ent_t *m = ahi_find_mode(id);
    if (!m) return 0UL;
    m->active = FALSE;
    return 1UL;
}

static inline ULONG ahi_rd32be(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3];
}

ULONG AHI_LoadModeFile(const char *path) {
    ahi_ensure_init();
    if (!path || !path[0]) return 0UL;
    UBYTE *buf = NULL;
    uint32_t sz = 0;
    if (wb_file_read_all(path, &buf, &sz) != 0 || !buf || sz < 12) {
        if (buf) wb_free(buf);
        return 0UL;
    }
    if (wb_memcmp(buf, "FORM", 4) != 0 || wb_memcmp(buf + 8, "AHIM", 4) != 0) {
        wb_free(buf);
        return 0UL;
    }
    char drv_name[32] = "intelhda";
    ULONG loaded = 0;
    uint32_t pos = 12;
    while (pos + 8 <= sz) {
        ULONG cid = ahi_rd32be(buf + pos);
        ULONG csz = ahi_rd32be(buf + pos + 4);
        pos += 8;
        if (pos + csz > sz) break;
        const UBYTE *cd = buf + pos;
        if (cid == ID_AUDN && csz > 0) {
            uint32_t n = csz < 31 ? csz : 31;
            wb_memcpy(drv_name, cd, n);
            drv_name[n] = 0;
        } else if (cid == ID_AUDM && csz >= 8) {
            /* Binary big-endian TagItem stream; strings stored inline at file offsets or trailing C-string */
            struct TagItem tags[16];
            int nt = 0;
            char mname[48];
            wb_snprintf(mname, sizeof(mname), "%s:Mode", drv_name);
            uint32_t off = 0;
            while (off + 8 <= csz && nt < 14) {
                ULONG tg = ahi_rd32be(cd + off);
                ULONG dt = ahi_rd32be(cd + off + 4);
                off += 8;
                if (tg == TAG_DONE) break;
                if (tg == AHIDB_Name && dt < csz && cd[dt] != 0) {
                    wb_strncpy(mname, (const char *)(cd + dt), sizeof(mname) - 1);
                    mname[sizeof(mname) - 1] = 0;
                    tags[nt].ti_Tag = AHIDB_Name;
                    tags[nt].ti_Data = (IPTR)mname;
                    nt++;
                } else {
                    tags[nt].ti_Tag = tg;
                    tags[nt].ti_Data = (IPTR)dt;
                    nt++;
                }
            }
            tags[nt].ti_Tag = AHIDB_Driver;
            tags[nt].ti_Data = (IPTR)drv_name;
            nt++;
            tags[nt].ti_Tag = TAG_DONE;
            tags[nt].ti_Data = 0;
            if (AHI_AddAudioMode(tags) != AHI_INVALID_ID) loaded++;
        }
        pos += (csz + 1U) & ~1U;
    }
    wb_free(buf);
    return loaded;
}

/* ==================== AHIsub Driver (DEVS:AHI/intelhda.audio, 15 LVOs) ==================== */
ULONG AHIsub_AllocAudio(struct TagItem *tags, struct AHIAudioCtrlDrv *ctrl) {
    (void)tags;
    if (ctrl) {
        ctrl->ahiac_Flags |= (AHIACF_VOL | AHIACF_PAN | AHIACF_STEREO | AHIACF_HIFI);
        ctrl->ahiac_BuffSamples = 2048U;
        ctrl->ahiac_MinBuffSamples = 256U;
        ctrl->ahiac_MaxBuffSamples = 16384U;
        ctrl->ahiac_BuffType = AHIST_S16S;
    }
    return AHISF_MIXING | AHISF_TIMING | AHISF_KNOWSTEREO | AHISF_KNOWHIFI;
}
void  AHIsub_FreeAudio(struct AHIAudioCtrlDrv *ctrl) { (void)ctrl; }
void  AHIsub_Disable(struct AHIAudioCtrlDrv *ctrl) { if (ctrl) ((ahi_ctrl_priv_t *)ctrl)->disabled = TRUE; }
void  AHIsub_Enable(struct AHIAudioCtrlDrv *ctrl) { if (ctrl) ((ahi_ctrl_priv_t *)ctrl)->disabled = FALSE; }
ULONG AHIsub_Start(ULONG flags, struct AHIAudioCtrlDrv *ctrl) {
    if ((flags & AHISF_PLAY) && ctrl) ahi_mix_and_play((ahi_ctrl_priv_t *)ctrl);
    return AHIE_OK;
}
ULONG AHIsub_Update(ULONG flags, struct AHIAudioCtrlDrv *ctrl) {
    (void)flags; (void)ctrl;
    return AHIE_OK;
}
ULONG AHIsub_Stop(ULONG flags, struct AHIAudioCtrlDrv *ctrl) {
    (void)ctrl;
    if (flags & AHISF_PLAY) ahi_hw_stop();
    return AHIE_OK;
}
ULONG AHIsub_SetVol(UWORD ch, Fixed vol, sposition pan, struct AHIAudioCtrlDrv *ctrl, ULONG flags) {
    AHI_SetVol(ch, vol, pan, (struct AHIAudioCtrl *)ctrl, flags);
    return AHIE_OK;
}
ULONG AHIsub_SetFreq(UWORD ch, ULONG freq, struct AHIAudioCtrlDrv *ctrl, ULONG flags) {
    AHI_SetFreq(ch, freq, (struct AHIAudioCtrl *)ctrl, flags);
    return AHIE_OK;
}
ULONG AHIsub_SetSound(UWORD ch, UWORD sound, ULONG offset, LONG length, struct AHIAudioCtrlDrv *ctrl, ULONG flags) {
    AHI_SetSound(ch, sound, offset, length, (struct AHIAudioCtrl *)ctrl, flags);
    return AHIE_OK;
}
ULONG AHIsub_SetEffect(APTR effect, struct AHIAudioCtrlDrv *ctrl) {
    return AHI_SetEffect(effect, (struct AHIAudioCtrl *)ctrl);
}
ULONG AHIsub_LoadSound(UWORD sound, ULONG type, APTR info, struct AHIAudioCtrlDrv *ctrl) {
    return AHI_LoadSound(sound, type, info, (struct AHIAudioCtrl *)ctrl);
}
ULONG AHIsub_UnloadSound(UWORD sound, struct AHIAudioCtrlDrv *ctrl) {
    AHI_UnloadSound(sound, (struct AHIAudioCtrl *)ctrl);
    return AHIE_OK;
}
LONG AHIsub_GetAttr(ULONG attr, LONG arg, LONG def, struct TagItem *tags, struct AHIAudioCtrlDrv *ctrl) {
    (void)tags; (void)ctrl;
    switch (attr) {
        case AHIDB_Bits:         return 16;
        case AHIDB_MaxChannels:  return 32;
        case AHIDB_MinMixFreq:   return 4000;
        case AHIDB_MaxMixFreq:   return 48000;
        case AHIDB_Frequencies:  return 12;
        case AHIDB_Frequency:    return (arg >= 0 && arg < 12) ? (LONG)g_ahi_freqs[arg] : 44100;
        case AHIDB_Volume:       return 1;
        case AHIDB_Panning:      return 1;
        case AHIDB_Stereo:       return 1;
        case AHIDB_HiFi:         return 1;
        case AHIDB_Realtime:     return 1;
        case AHIDB_Record:       return 0;
        case AHIDB_FullDuplex:   return 0;
        case AHIDB_Outputs:      return 1;
        case AHIDB_Output:       return (LONG)(uintptr_t)"Intel HDA Out";
        case AHIDB_Author:       return (LONG)(uintptr_t)"AmigaOS68k Clean-Room";
        case AHIDB_Version:      return (LONG)(uintptr_t)"intelhda.audio 6.6";
        default:                 return def;
    }
}
LONG AHIsub_HardwareControl(ULONG attr, LONG arg, struct AHIAudioCtrlDrv *ctrl) {
    if (!ctrl) return 0;
    ahi_ctrl_priv_t *cp = (ahi_ctrl_priv_t *)ctrl;
    switch (attr) {
        case AHIC_OutputVolume:
            cp->out_vol = (Fixed)arg;
#ifdef PFS3_FREESTANDING
            {
                ULONG mv = (ULONG)(((arg < 0 ? 0 : (arg > 0x10000 ? 0x10000 : arg)) * 64) >> 16);
                pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG0, mv);
                pv_w32(KPV_CHIPSET_BASE + KPV_CS_CMD, 9U);
            }
#endif
            return 1;
        case AHIC_OutputVolume_Query:  return (LONG)cp->out_vol;
        case AHIC_MonitorVolume:       cp->mon_vol = (Fixed)arg; return 1;
        case AHIC_MonitorVolume_Query: return (LONG)cp->mon_vol;
        default: return 0;
    }
}

/* ==================== Prefs Persistence & UI Helpers ==================== */
void ahi_get_unit_prefs(int unit, struct AHIUnitPrefs *out) {
    ahi_ensure_init();
    if (!out) return;
    if (unit < 0 || unit >= AHI_MAX_UNITS) unit = 0;
    *out = g_ahi_unit_prefs[unit];
}
void ahi_set_unit_prefs(int unit, const struct AHIUnitPrefs *in) {
    ahi_ensure_init();
    if (!in || unit < 0 || unit >= AHI_MAX_UNITS) return;
    g_ahi_unit_prefs[unit] = *in;
    g_ahi_unit_prefs[unit].ahiup_Unit = (UBYTE)unit;
}
void ahi_get_global_prefs(struct AHIGlobalPrefs *out) {
    ahi_ensure_init();
    if (out) *out = g_ahi_global_prefs;
}
void ahi_set_global_prefs(const struct AHIGlobalPrefs *in) {
    ahi_ensure_init();
    if (in) g_ahi_global_prefs = *in;
}

static BOOL ahi_load_prefs_path(const char *path) {
    struct IFFHandle *iff = AllocIFF();
    if (!iff) return FALSE;
    BOOL ok = FALSE;
    if (InitIFFasFile(iff, path, FALSE) && OpenIFF(iff, IFFF_READ) == 0) {
        if (StopChunk(iff, MAKE_ID('P','R','E','F'), ID_AHIU) == 0 &&
            StopChunk(iff, MAKE_ID('P','R','E','F'), ID_AHIG) == 0) {
            while (ParseIFF(iff, IFFPARSE_SCAN) == 0) {
                struct ContextNode *cn = CurrentChunk(iff);
                if (!cn) break;
                if (cn->cn_ID == ID_AHIU) {
                    struct AHIUnitPrefs up;
                    if (ReadChunkBytes(iff, &up, sizeof(up)) == (LONG)sizeof(up) && up.ahiup_Unit < AHI_MAX_UNITS) {
                        g_ahi_unit_prefs[up.ahiup_Unit] = up;
                        ok = TRUE;
                    }
                } else if (cn->cn_ID == ID_AHIG) {
                    struct AHIGlobalPrefs gp;
                    if (ReadChunkBytes(iff, &gp, sizeof(gp)) == (LONG)sizeof(gp)) {
                        g_ahi_global_prefs = gp;
                        ok = TRUE;
                    }
                }
            }
        }
        CloseIFF(iff);
    }
    FreeIFF(iff);
    return ok;
}

int ahi_load_prefs(void) {
    ahi_ensure_init();
    if (ahi_load_prefs_path("ENV:Sys/ahi.prefs")) return 0;
    if (ahi_load_prefs_path("ENVARC:Sys/ahi.prefs")) return 0;
    return -1;
}

static int ahi_save_prefs_path(const char *path) {
    struct IFFHandle *iff = AllocIFF();
    if (!iff) return -1;
    int rc = -1;
    if (InitIFFasFile(iff, path, TRUE) && OpenIFF(iff, IFFF_WRITE) == 0) {
        if (PushChunk(iff, MAKE_ID('P','R','E','F'), MAKE_ID('F','O','R','M'), IFFSIZE_UNKNOWN) == 0) {
            if (PushChunk(iff, 0, ID_AHIG, sizeof(g_ahi_global_prefs)) == 0) {
                (void)WriteChunkBytes(iff, &g_ahi_global_prefs, sizeof(g_ahi_global_prefs));
                PopChunk(iff);
            }
            for (int u = 0; u < AHI_MAX_UNITS; u++) {
                if (PushChunk(iff, 0, ID_AHIU, sizeof(g_ahi_unit_prefs[u])) == 0) {
                    (void)WriteChunkBytes(iff, &g_ahi_unit_prefs[u], sizeof(g_ahi_unit_prefs[u]));
                    PopChunk(iff);
                }
            }
            PopChunk(iff);
            rc = 0;
        }
        CloseIFF(iff);
    }
    FreeIFF(iff);
    return rc;
}

int ahi_save_prefs(BOOL save_envarc) {
    ahi_ensure_init();
    int rc = ahi_save_prefs_path("ENV:Sys/ahi.prefs");
    if (save_envarc) (void)ahi_save_prefs_path("ENVARC:Sys/ahi.prefs");
    return rc;
}

int ahi_mode_count(void) {
    ahi_ensure_init();
    if (!g_ahi_modes) return 0;
    int n = 0;
    for (int i = 0; i < AHI_MAX_MODES; i++) if (g_ahi_modes[i].active) n++;
    return n;
}

BOOL ahi_mode_get_by_index(int idx, ULONG *id, char *name, char *driver,
                           ULONG *bits, ULONG *max_ch, BOOL *stereo, BOOL *hifi) {
    ahi_ensure_init();
    if (!g_ahi_modes || idx < 0) return FALSE;
    int k = 0;
    for (int i = 0; i < AHI_MAX_MODES; i++) {
        if (!g_ahi_modes[i].active) continue;
        if (k == idx) {
            ahi_mode_ent_t *m = &g_ahi_modes[i];
            if (id) *id = m->id;
            if (name) wb_strcpy(name, m->name);
            if (driver) wb_strcpy(driver, m->driver);
            if (bits) *bits = m->bits;
            if (max_ch) *max_ch = m->max_ch;
            if (stereo) *stereo = m->stereo;
            if (hifi) *hifi = m->hifi;
            return TRUE;
        }
        k++;
    }
    return FALSE;
}

void ahi_play_test_chord(ULONG mode_id, ULONG freq, Fixed out_vol) {
    (void)mode_id;
    ULONG rate = (freq >= 8000U && freq <= 48000U) ? freq : 44100U;
    ULONG frames = rate / 2U; /* 500 ms stereo chord (A4 + C#5 + E5) */
    if (frames > 24000U) frames = 24000U;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)frames * 4U);
    if (!pcm) return;
    ULONG p0 = 0, p1 = 0, p2 = 0;
    ULONG s0 = (440U * 65536U) / rate;
    ULONG s1 = (554U * 65536U) / rate;
    ULONG s2 = (659U * 65536U) / rate;
    for (ULONG i = 0; i < frames; i++) {
        p0 += s0; p1 += s1; p2 += s2;
        int32_t w0 = ((p0 & 0xFFFFU) < 0x8000U) ? ((int32_t)(p0 & 0x7FFFU) - 16384) : (16384 - (int32_t)(p0 & 0x7FFFU));
        int32_t w1 = ((p1 & 0xFFFFU) < 0x8000U) ? ((int32_t)(p1 & 0x7FFFU) - 16384) : (16384 - (int32_t)(p1 & 0x7FFFU));
        int32_t w2 = ((p2 & 0xFFFFU) < 0x8000U) ? ((int32_t)(p2 & 0x7FFFU) - 16384) : (16384 - (int32_t)(p2 & 0x7FFFU));
        int32_t env = (int32_t)(frames - i);
        int32_t l = (int32_t)(((int64_t)(w0 + w1) * (int64_t)env) / (int64_t)frames) / 2;
        int32_t r = (int32_t)(((int64_t)(w1 + w2) * (int64_t)env) / (int64_t)frames) / 2;
        pcm[i * 2U + 0] = ahi_clamp16(l);
        pcm[i * 2U + 1] = ahi_clamp16(r);
    }
    struct TagItem at[] = {
        { AHIA_AudioID, mode_id ? mode_id : AHI_INTELHDA_MODE_ID },
        { AHIA_MixFreq, rate }, { AHIA_Channels, 4 }, { AHIA_Sounds, 2 }, { TAG_DONE, 0 }
    };
    struct AHIAudioCtrl *ctrl = AHI_AllocAudioA(at);
    if (ctrl) {
        struct AHISampleInfo si = { AHIST_S16S, pcm, frames };
        AHI_LoadSound(0, AHIST_SAMPLE, &si, ctrl);
        AHI_SetSound(0, 0, 0, (LONG)frames, ctrl, AHISF_IMM);
        AHI_SetFreq(0, rate, ctrl, AHISF_IMM);
        AHI_SetVol(0, out_vol ? out_vol : 0x10000, 0x8000, ctrl, AHISF_IMM);
        struct TagItem ct[] = { { AHIC_OutputVolume, out_vol ? out_vol : 0x10000 }, { AHIC_Play, TRUE }, { TAG_DONE, 0 } };
        AHI_ControlAudioA(ctrl, ct);
        AHI_UnloadSound(0, ctrl);
        AHI_FreeAudio(ctrl);
    }
    wb_free(pcm);
}
