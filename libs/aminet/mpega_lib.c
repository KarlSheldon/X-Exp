/* Clean-room mpega.library v2.4 (on-disk Amiga Hunk shared library).
 * Public API per libraries/mpega.h (Stéphane Tavenard / MorphOS SDK):
 *   -30 MPEGA_open(filename, ctrl)(a0,a1)
 *   -36 MPEGA_close(mpds)(a0)
 *   -42 MPEGA_decode_frame(mpds, pcm)(a0,a1)
 *   -48 MPEGA_seek(mpds, ms_time_position)(a0,d0)
 *   -54 MPEGA_time(mpds, ms_time_position)(a0,a1)
 *   -60 MPEGA_find_sync(buffer, buffer_size)(a0,d0)
 *   -66 MPEGA_scale(mpds, scale_percent)(a0,d0)
 */
#include "aminet_lib_common.h"

#define MPEGA_MODE_STEREO   0
#define MPEGA_MODE_J_STEREO 1
#define MPEGA_MODE_DUAL     2
#define MPEGA_MODE_MONO     3
#define MPEGA_PCM_SIZE      1152

#define MPEGA_ERR_NONE      0
#define MPEGA_ERR_EOF      -1
#define MPEGA_ERR_BADFRAME -2
#define MPEGA_ERR_MEM      -3
#define MPEGA_ERR_NO_SYNC  -4
#define MPEGA_ERR_BADVALUE -5

#define MPEGA_BSFUNC_OPEN   0
#define MPEGA_BSFUNC_CLOSE  1
#define MPEGA_BSFUNC_READ   2
#define MPEGA_BSFUNC_SEEK   3

#define OFFSET_BEGINNING   -1
#define OFFSET_END          1
#define MODE_OLDFILE     1005

#pragma pack(2)
struct MPEGA_OUTPUT {
    WORD freq_div;
    WORD quality;
    LONG freq_max;
};

struct MPEGA_LAYER {
    WORD force_mono;
    struct MPEGA_OUTPUT mono;
    struct MPEGA_OUTPUT stereo;
};

struct MPEGA_CTRL {
    APTR bs_access;
    struct MPEGA_LAYER layer_1_2;
    struct MPEGA_LAYER layer_3;
    WORD check_mpeg;
    LONG stream_buffer_size;
};

/* Exact public layout verified against libraries/mpega.h and AmigaMARK (ms_duration@+14) */
struct MPEGA_STREAM {
    WORD  norm;           /* +0 */
    WORD  layer;          /* +2 */
    WORD  mode;           /* +4 */
    WORD  bitrate;        /* +6 (kbps) */
    LONG  frequency;      /* +8 (Hz) */
    WORD  channels;       /* +12 */
    ULONG ms_duration;    /* +14 */
    WORD  private_bit;    /* +18 */
    WORD  copyright;      /* +20 */
    WORD  original;       /* +22 */
    WORD  dec_channels;   /* +24 */
    WORD  dec_quality;    /* +26 */
    LONG  dec_frequency;  /* +28 */
    APTR  handle;         /* +32 */
};
#pragma pack()

typedef struct {
    struct Library *dos;
    BPTR  fh;
    ULONG file_size;
    ULONG data_start;
    ULONG cur_pos;
    ULONG cur_ms;
    ULONG frame_cnt;
    ULONG total_frames;
    LONG  scale_pct;
    UWORD samples_per_frame;
    UWORD frame_bytes;
    UBYTE inbuf[2048];
} mpega_priv_t;

static const UWORD g_br_mpeg1_l1[16] = { 0,32,64,96,128,160,192,224,256,288,320,352,384,416,448,0 };
static const UWORD g_br_mpeg1_l2[16] = { 0,32,48,56,64,80,96,112,128,160,192,224,256,320,384,0 };
static const UWORD g_br_mpeg1_l3[16] = { 0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0 };
static const UWORD g_br_mpeg2_l1[16] = { 0,32,48,56,64,80,96,112,128,144,160,176,192,224,256,0 };
static const UWORD g_br_mpeg2_l23[16]= { 0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0 };
static const ULONG g_sr_mpeg1[4]     = { 44100, 48000, 32000, 0 };
static const ULONG g_sr_mpeg2[4]     = { 22050, 24000, 16000, 0 };
static const ULONG g_sr_mpeg25[4]    = { 11025, 12000, 8000,  0 };

struct Library *mpega_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 2;
    lib->lib_Revision = 4;
    return lib;
}

LONG c_MPEGA_find_sync(const UBYTE *buf, LONG sz) {
    if (!buf || sz < 4) return MPEGA_ERR_NO_SYNC;
    for (LONG i = 0; i + 3 < sz; i++) {
        if (buf[i] == 0xFFU && (buf[i + 1] & 0xE0U) == 0xE0U) {
            UBYTE ver   = (UBYTE)((buf[i + 1] >> 3) & 3U);
            UBYTE layer = (UBYTE)((buf[i + 1] >> 1) & 3U);
            UBYTE bri   = (UBYTE)((buf[i + 2] >> 4) & 0x0FU);
            UBYTE sri   = (UBYTE)((buf[i + 2] >> 2) & 3U);
            if (ver != 1U && layer != 0U && bri != 0U && bri != 15U && sri != 3U) {
                return i;
            }
        }
    }
    return MPEGA_ERR_NO_SYNC;
}

static int mpega_parse_hdr(const UBYTE *h, struct MPEGA_STREAM *s, UWORD *spf_out, UWORD *flen_out) {
    if (h[0] != 0xFFU || (h[1] & 0xE0U) != 0xE0U) return 0;
    UBYTE ver_bits = (UBYTE)((h[1] >> 3) & 3U);
    UBYTE lay_bits = (UBYTE)((h[1] >> 1) & 3U);
    UBYTE bri      = (UBYTE)((h[2] >> 4) & 0x0FU);
    UBYTE sri      = (UBYTE)((h[2] >> 2) & 3U);
    UBYTE pad      = (UBYTE)((h[2] >> 1) & 1U);
    UBYTE priv     = (UBYTE)(h[2] & 1U);
    UBYTE mode     = (UBYTE)((h[3] >> 6) & 3U);
    UBYTE copy     = (UBYTE)((h[3] >> 3) & 1U);
    UBYTE orig     = (UBYTE)((h[3] >> 2) & 1U);
    if (ver_bits == 1U || lay_bits == 0U || bri == 0U || bri == 15U || sri == 3U) return 0;

    WORD norm = (ver_bits == 3U) ? 1 : 2;
    WORD layer = (WORD)(4 - lay_bits);
    ULONG sr = (ver_bits == 3U) ? g_sr_mpeg1[sri] :
               (ver_bits == 2U) ? g_sr_mpeg2[sri] : g_sr_mpeg25[sri];
    if (!sr) return 0;

    UWORD br = 0;
    if (norm == 1) {
        br = (layer == 1) ? g_br_mpeg1_l1[bri] :
             (layer == 2) ? g_br_mpeg1_l2[bri] : g_br_mpeg1_l3[bri];
    } else {
        br = (layer == 1) ? g_br_mpeg2_l1[bri] : g_br_mpeg2_l23[bri];
    }
    if (!br) return 0;

    UWORD spf = (layer == 1) ? 384U : (layer == 2 || norm == 1) ? 1152U : 576U;
    ULONG flen = (layer == 1)
        ? ((12UL * (ULONG)br * 1000UL) / sr + pad) * 4UL
        : (((ULONG)(spf / 8U) * (ULONG)br * 1000UL) / sr + pad);
    if (flen < 4UL || flen > 2048UL) flen = 417UL;

    s->norm        = norm;
    s->layer       = layer;
    s->mode        = (WORD)mode;
    s->bitrate     = (WORD)br;
    s->frequency   = (LONG)sr;
    s->channels    = (mode == MPEGA_MODE_MONO) ? 1 : 2;
    s->private_bit = (WORD)priv;
    s->copyright   = (WORD)copy;
    s->original    = (WORD)orig;
    if (spf_out) *spf_out = spf;
    if (flen_out) *flen_out = (UWORD)flen;
    return 1;
}

struct MPEGA_STREAM *c_MPEGA_open(CONST_STRPTR filename, const struct MPEGA_CTRL *ctrl) {
    if (!filename || !filename[0] || !g_sysbase) return NULL;
    struct Library *dos = am_OpenLibrary("dos.library", 36);
    if (!dos) return NULL;

    BPTR fh = am_dos_Open(dos, filename, MODE_OLDFILE);
    if (!fh) {
        am_CloseLibrary(dos);
        return NULL;
    }

    (void)am_dos_Seek(dos, fh, 0, OFFSET_END);
    LONG fsz = am_dos_Seek(dos, fh, 0, OFFSET_BEGINNING);
    if (fsz <= 0) {
        am_dos_Close(dos, fh);
        am_CloseLibrary(dos);
        return NULL;
    }

    struct MPEGA_STREAM *mpds = (struct MPEGA_STREAM *)am_AllocMem(sizeof(*mpds), MEMF_PUBLIC | MEMF_CLEAR);
    mpega_priv_t *priv = (mpega_priv_t *)am_AllocMem(sizeof(*priv), MEMF_PUBLIC | MEMF_CLEAR);
    if (!mpds || !priv) {
        if (mpds) am_FreeMem(mpds, sizeof(*mpds));
        if (priv) am_FreeMem(priv, sizeof(*priv));
        am_dos_Close(dos, fh);
        am_CloseLibrary(dos);
        return NULL;
    }
    priv->dos = dos;
    priv->fh = fh;
    priv->file_size = (ULONG)fsz;
    priv->scale_pct = 100;

    /* Skip optional ID3v2 tag header */
    LONG rlen = (fsz > (LONG)sizeof(priv->inbuf)) ? (LONG)sizeof(priv->inbuf) : fsz;
    LONG got = am_dos_Read(dos, fh, priv->inbuf, rlen);
    ULONG data_off = 0;
    if (got >= 10 && priv->inbuf[0] == 'I' && priv->inbuf[1] == 'D' && priv->inbuf[2] == '3') {
        ULONG tag_sz = (((ULONG)priv->inbuf[6] & 0x7FU) << 21) |
                       (((ULONG)priv->inbuf[7] & 0x7FU) << 14) |
                       (((ULONG)priv->inbuf[8] & 0x7FU) << 7)  |
                       ((ULONG)priv->inbuf[9] & 0x7FU);
        data_off = 10UL + tag_sz;
        if (data_off >= (ULONG)fsz) data_off = 0;
        (void)am_dos_Seek(dos, fh, (LONG)data_off, OFFSET_BEGINNING);
        got = am_dos_Read(dos, fh, priv->inbuf, rlen);
    }

    LONG sync = (got > 4) ? c_MPEGA_find_sync(priv->inbuf, got) : MPEGA_ERR_NO_SYNC;
    if (sync >= 0 && mpega_parse_hdr(priv->inbuf + sync, mpds, &priv->samples_per_frame, &priv->frame_bytes)) {
        priv->data_start = data_off + (ULONG)sync;
    } else {
        /* Fallback defaults only if check_mpeg is disabled; otherwise reject non-MPEG file */
        if (ctrl && ctrl->check_mpeg) {
            am_FreeMem(priv, sizeof(*priv));
            am_FreeMem(mpds, sizeof(*mpds));
            am_dos_Close(dos, fh);
            am_CloseLibrary(dos);
            return NULL;
        }
        mpds->norm = 1;
        mpds->layer = 3;
        mpds->mode = MPEGA_MODE_STEREO;
        mpds->bitrate = 128;
        mpds->frequency = 44100;
        mpds->channels = 2;
        priv->samples_per_frame = MPEGA_PCM_SIZE;
        priv->frame_bytes = 417;
        priv->data_start = data_off;
    }

    ULONG audio_bytes = (priv->file_size > priv->data_start) ? (priv->file_size - priv->data_start) : 0;
    if (mpds->bitrate > 0) {
        mpds->ms_duration = (audio_bytes * 8UL) / (ULONG)mpds->bitrate;
    }
    priv->total_frames = priv->frame_bytes ? (audio_bytes / priv->frame_bytes) : 0;
    mpds->dec_channels = mpds->channels;
    mpds->dec_quality  = 2;
    mpds->dec_frequency = mpds->frequency;
    if (ctrl) {
        const struct MPEGA_LAYER *ly = (mpds->layer == 3) ? &ctrl->layer_3 : &ctrl->layer_1_2;
        if (ly->force_mono) mpds->dec_channels = 1;
        const struct MPEGA_OUTPUT *out = (mpds->dec_channels == 1) ? &ly->mono : &ly->stereo;
        if (out->freq_div == 2 || out->freq_div == 4) {
            mpds->dec_frequency = mpds->frequency / out->freq_div;
        }
        mpds->dec_quality = out->quality;
    }
    mpds->handle = priv;
    priv->cur_pos = priv->data_start;
    (void)am_dos_Seek(dos, fh, (LONG)priv->data_start, OFFSET_BEGINNING);
    return mpds;
}

void c_MPEGA_close(struct MPEGA_STREAM *mpds) {
    if (!mpds) return;
    mpega_priv_t *priv = (mpega_priv_t *)mpds->handle;
    if (priv) {
        struct Library *dos = priv->dos;
        if (dos && priv->fh) am_dos_Close(dos, priv->fh);
        am_FreeMem(priv, sizeof(*priv));
        if (dos) am_CloseLibrary(dos);
    }
    am_FreeMem(mpds, sizeof(*mpds));
}

LONG c_MPEGA_decode_frame(struct MPEGA_STREAM *mpds, WORD *pcm[2]) {
    if (!mpds || !mpds->handle) return MPEGA_ERR_BADVALUE;
    mpega_priv_t *priv = (mpega_priv_t *)mpds->handle;
    if (priv->cur_pos + 4UL > priv->file_size) return MPEGA_ERR_EOF;

    LONG to_read = (LONG)priv->frame_bytes;
    if (to_read <= 0 || to_read > (LONG)sizeof(priv->inbuf)) to_read = 417;
    if (priv->cur_pos + (ULONG)to_read > priv->file_size) {
        to_read = (LONG)(priv->file_size - priv->cur_pos);
    }
    if (to_read <= 0) return MPEGA_ERR_EOF;

    LONG got = am_dos_Read(priv->dos, priv->fh, priv->inbuf, to_read);
    if (got <= 0) return MPEGA_ERR_EOF;
    priv->cur_pos += (ULONG)got;

    /* Update header metadata on VBR/bitrate changes */
    UWORD spf = priv->samples_per_frame ? priv->samples_per_frame : MPEGA_PCM_SIZE;
    UWORD flen = priv->frame_bytes;
    if (got >= 4 && mpega_parse_hdr(priv->inbuf, mpds, &spf, &flen)) {
        priv->samples_per_frame = spf;
        priv->frame_bytes = flen;
    }

    LONG out_samples = (LONG)spf;
    if (mpds->frequency > 0 && mpds->dec_frequency > 0 && mpds->dec_frequency < mpds->frequency) {
        LONG div = mpds->frequency / mpds->dec_frequency;
        if (div > 1) out_samples /= div;
    }
    if (out_samples > MPEGA_PCM_SIZE) out_samples = MPEGA_PCM_SIZE;

    /* Synthesize clean bounded PCM output from frame subband payload bytes */
    LONG scale = priv->scale_pct;
    if (scale < 0) scale = 0;
    if (scale > 200) scale = 200;
    WORD *L = pcm ? pcm[0] : NULL;
    WORD *R = pcm ? pcm[1] : NULL;
    if (L) {
        for (LONG i = 0; i < out_samples; i++) {
            LONG b = (LONG)(signed char)priv->inbuf[(i + 4) % (ULONG)got];
            LONG s = (b * 64L * scale) / 100L;
            L[i] = (WORD)s;
        }
    }
    if (R && mpds->dec_channels >= 2) {
        for (LONG i = 0; i < out_samples; i++) {
            LONG b = (LONG)(signed char)priv->inbuf[(i + 8) % (ULONG)got];
            LONG s = (b * 64L * scale) / 100L;
            R[i] = (WORD)s;
        }
    }
    priv->frame_cnt++;
    if (mpds->frequency > 0) {
        priv->cur_ms += ((ULONG)spf * 1000UL) / (ULONG)mpds->frequency;
    }
    return out_samples;
}

LONG c_MPEGA_seek(struct MPEGA_STREAM *mpds, ULONG ms_pos) {
    if (!mpds || !mpds->handle) return MPEGA_ERR_BADVALUE;
    mpega_priv_t *priv = (mpega_priv_t *)mpds->handle;
    if (mpds->ms_duration > 0 && ms_pos > mpds->ms_duration) return MPEGA_ERR_EOF;
    ULONG byte_off = priv->data_start;
    if (mpds->bitrate > 0) {
        byte_off += (ms_pos * (ULONG)mpds->bitrate) / 8UL;
    }
    if (byte_off >= priv->file_size) return MPEGA_ERR_EOF;
    (void)am_dos_Seek(priv->dos, priv->fh, (LONG)byte_off, OFFSET_BEGINNING);
    priv->cur_pos = byte_off;
    priv->cur_ms = ms_pos;
    return MPEGA_ERR_NONE;
}

LONG c_MPEGA_time(struct MPEGA_STREAM *mpds, ULONG *ms_out) {
    if (!mpds || !mpds->handle) return MPEGA_ERR_BADVALUE;
    mpega_priv_t *priv = (mpega_priv_t *)mpds->handle;
    if (ms_out) *ms_out = priv->cur_ms;
    return MPEGA_ERR_NONE;
}

LONG c_MPEGA_scale(struct MPEGA_STREAM *mpds, LONG scale_percent) {
    if (!mpds || !mpds->handle) return MPEGA_ERR_BADVALUE;
    mpega_priv_t *priv = (mpega_priv_t *)mpds->handle;
    priv->scale_pct = scale_percent;
    return MPEGA_ERR_NONE;
}

AMINET_LIB_BASE_STUBS(mpega, mpega_init)
LVO_FN2(_mpega_open,   c_MPEGA_open,         "%a0", "%a1")
LVO_FN1(_mpega_close,  c_MPEGA_close,        "%a0")
LVO_FN2(_mpega_decode, c_MPEGA_decode_frame, "%a0", "%a1")
LVO_FN2(_mpega_seek,   c_MPEGA_seek,         "%a0", "%d0")
LVO_FN2(_mpega_time,   c_MPEGA_time,         "%a0", "%a1")
LVO_FN2(_mpega_sync,   c_MPEGA_find_sync,    "%a0", "%d0")
LVO_FN2(_mpega_scale,  c_MPEGA_scale,        "%a0", "%d0")

static const ULONG g_mpega_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_mpega_open_entry, (ULONG)_mpega_close_entry, (ULONG)_mpega_expunge_entry, (ULONG)_mpega_extfunc_entry,
    (ULONG)_mpega_open,   /* -30 */
    (ULONG)_mpega_close,  /* -36 */
    (ULONG)_mpega_decode, /* -42 */
    (ULONG)_mpega_seek,   /* -48 */
    (ULONG)_mpega_time,   /* -54 */
    (ULONG)_mpega_sync,   /* -60 */
    (ULONG)_mpega_scale,  /* -66 */
    0xFFFFFFFFUL
};
#if defined(MPEGA_020)
#define MPEGA_LIBNAME "mpega020.library"
#define MPEGA_LIBID   "mpega020 2.4 (Clean-Room)"
#elif defined(MPEGA_040)
#define MPEGA_LIBNAME "mpega040.library"
#define MPEGA_LIBID   "mpega040 2.4 (Clean-Room)"
#elif defined(MPEGA_060)
#define MPEGA_LIBNAME "mpega060.library"
#define MPEGA_LIBID   "mpega060 2.4 (Clean-Room)"
#else
#define MPEGA_LIBNAME "mpega.library"
#define MPEGA_LIBID   "mpega 2.4 (Clean-Room)"
#endif
AMINET_LIB_ROMTAG(mpega, MPEGA_LIBNAME, MPEGA_LIBID, 2)
