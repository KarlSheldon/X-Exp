/* Parameterized clean-room Aminet specialized .device drivers (0 B ROM cost).
 *   SPEC_KIND=1: eaudio.device   (enhanced audio.device proxy)
 *   SPEC_KIND=2: mpeg.device     (MPEG-1/2 frame header decoder & info)
 *   SPEC_KIND=3: tape.device     (sequential 256 KB SCSI/virtual tape)
 *   SPEC_KIND=4: newmouse.device (wheel & 5-button mouse input device)
 *   SPEC_KIND=5: ipc.device      (8-channel 4 KB bidirectional IPC ring)
 *   SPEC_KIND=6: poseidon.device (Poseidon/ANAIIS USB host query stack)
 */
#include "amiga_dev_common.h"

#define SP_STR_(x) #x
#define SP_STR(x)  SP_STR_(x)

#ifndef SPEC_KIND
#define SPEC_KIND 5
#endif
#ifndef SPEC_BASE_NAME
#define SPEC_BASE_NAME ipc
#endif

#define SP_DEV_NAME SP_STR(SPEC_BASE_NAME) ".device"
#define SP_DEV_ID   SP_STR(SPEC_BASE_NAME) " 45.1 (AmI x64 Aminet Compat)"

#if SPEC_KIND == 1
/* ==================== eaudio.device (Enhanced audio.device proxy) ==================== */
typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    struct Unit     unit0;
    ULONG           backend_open;
    UBYTE           backend_io[96];
} sp_base_t;

static const UWORD g_sp_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
    32U, NSCMD_DEVICEQUERY, 0
};

struct Device *sp_init(struct Device *dev, BPTR seg, struct Library *sys) {
    (void)seg;
    sp_base_t *b = (sp_base_t *)dev;
    b->sysbase = sys;
    dev_init_unit(&b->unit0, dev->dd_Library.lib_Node.ln_Name);
    b->backend_open = 0U;
    dev->dd_Library.lib_Version = 45; dev->dd_Library.lib_Revision = 1;
    return dev;
}
LONG sp_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    sp_base_t *b = (sp_base_t *)dev;
    if (!b->backend_open) {
        struct IORequest *bio = (struct IORequest *)b->backend_io;
        memset(bio, 0, sizeof(b->backend_io));
        bio->io_Message.mn_Length = sizeof(b->backend_io);
        if (dev_exec_OpenDevice(b->sysbase, "audio.device", unit, bio, flags) == 0) {
            b->backend_open = 1U;
        }
    }
    b->unit0.unit_OpenCnt++; dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev; ior->io_Unit = &b->unit0; ior->io_Error = 0;
    return 0;
}
LONG sp_close(struct Device *dev, struct IORequest *ior) {
    (void)ior;
    sp_base_t *b = (sp_base_t *)dev;
    if (b->unit0.unit_OpenCnt > 0U) b->unit0.unit_OpenCnt--;
    if (b->unit0.unit_OpenCnt == 0U && b->backend_open) {
        dev_exec_CloseDevice(b->sysbase, (struct IORequest *)b->backend_io);
        b->backend_open = 0U;
    }
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}
void sp_beginio(struct Device *dev, struct IORequest *ior) {
    sp_base_t *b = (sp_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    ior->io_Error = 0;
    if (ior->io_Command == NSCMD_DEVICEQUERY) {
        dev_fill_nsd_query(io, NSDEVTYPE_AUDIO, g_sp_cmds);
    } else if (b->backend_open) {
        UBYTE sub_raw[96];
        struct IOStdReq *sub = (struct IOStdReq *)sub_raw;
        struct IOStdReq *bio = (struct IOStdReq *)b->backend_io;
        ULONG cl = io->io_Message.mn_Length;
        if (cl < sizeof(struct IOStdReq)) cl = sizeof(struct IOStdReq);
        if (cl > sizeof(sub_raw)) cl = sizeof(sub_raw);
        memset(sub_raw, 0, sizeof(sub_raw));
        memcpy(sub_raw, io, cl);
        sub->io_Message.mn_Length = (UWORD)cl;
        sub->io_Device = bio->io_Device;
        sub->io_Unit = bio->io_Unit;
        sub->io_Flags = (UBYTE)(io->io_Flags | IOF_QUICK);
        LONG rc = dev_exec_DoIO(b->sysbase, (struct IORequest *)sub);
        io->io_Actual = sub->io_Actual;
        io->io_Error = sub->io_Error ? sub->io_Error : (BYTE)rc;
    } else {
        ior->io_Error = (BYTE)IOERR_OPENFAIL;
    }
    dev_reply_if_async(b->sysbase, ior);
}

#elif SPEC_KIND == 2
/* ==================== mpeg.device (MPEG-1/2 Layer II/III Frame Parser) ==================== */
#define MPEGCMD_PLAY       9U
#define MPEGCMD_PAUSE      10U
#define MPEGCMD_STOP       11U
#define MPEGCMD_GETDEVINFO 14U

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    struct Unit     unit0;
    ULONG state; /* 0=stopped, 1=playing, 2=paused */
    ULONG frames;
    ULONG bitrate_kbps;
    ULONG sample_rate;
    ULONG layer;
    ULONG channels;
    ULONG bytes_in;
} sp_base_t;

static const UWORD g_sp_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, CMD_WRITE, CMD_FLUSH,
    MPEGCMD_PLAY, MPEGCMD_PAUSE, MPEGCMD_STOP, MPEGCMD_GETDEVINFO,
    NSCMD_DEVICEQUERY, 0
};

static const UWORD k_br_l3_v1[16] __attribute__((section(".rodata"))) = {
    0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0
};
static const UWORD k_br_l2_v1[16] __attribute__((section(".rodata"))) = {
    0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0
};
static const ULONG k_sr_v1[4] __attribute__((section(".rodata"))) = {
    44100U, 48000U, 32000U, 0U
};

static void mpeg_parse_chunk(sp_base_t *b, const UBYTE *d, ULONG len) {
    b->bytes_in += len;
    for (ULONG i = 0; i + 4U <= len; i++) {
        if (d[i] == 0xFFU && (d[i + 1] & 0xE0U) == 0xE0U) {
            UBYTE ver_bits = (UBYTE)((d[i + 1] >> 3) & 0x03U);
            UBYTE lay_bits = (UBYTE)((d[i + 1] >> 1) & 0x03U);
            UBYTE br_idx   = (UBYTE)((d[i + 2] >> 4) & 0x0FU);
            UBYTE sr_idx   = (UBYTE)((d[i + 2] >> 2) & 0x03U);
            UBYTE ch_mode  = (UBYTE)((d[i + 3] >> 6) & 0x03U);
            if (ver_bits != 1U && lay_bits != 0U && br_idx != 0U && br_idx != 15U && sr_idx != 3U) {
                ULONG lay = (ULONG)(4U - lay_bits);
                ULONG br = (lay == 2U) ? (ULONG)k_br_l2_v1[br_idx] : (ULONG)k_br_l3_v1[br_idx];
                ULONG sr = k_sr_v1[sr_idx];
                if (ver_bits == 2U) sr >>= 1;
                else if (ver_bits == 0U) sr >>= 2;
                b->layer = lay;
                b->bitrate_kbps = br;
                b->sample_rate = sr;
                b->channels = (ch_mode == 3U) ? 1U : 2U;
                b->frames++;
                i += 3U;
            }
        }
    }
}

static void mpeg_write_info(sp_base_t *b, struct IOStdReq *io) {
    if (!io->io_Data || io->io_Length < 28U) {
        io->io_Error = (BYTE)IOERR_BADLENGTH;
        return;
    }
    UBYTE *out = (UBYTE *)io->io_Data;
    ULONG n = (io->io_Length >= 32U) ? 32U : 28U;
    memset(out, 0, n);
    dev_wr32be(out + 0,  0x4D504547U); /* 'MPEG' */
    dev_wr32be(out + 4,  b->state);
    dev_wr32be(out + 8,  b->frames);
    dev_wr32be(out + 12, b->bitrate_kbps);
    dev_wr32be(out + 16, b->sample_rate);
    dev_wr32be(out + 20, b->layer);
    dev_wr32be(out + 24, b->channels);
    if (n >= 32U) dev_wr32be(out + 28, b->bytes_in);
    io->io_Actual = n;
}

struct Device *sp_init(struct Device *dev, BPTR seg, struct Library *sys) {
    (void)seg;
    sp_base_t *b = (sp_base_t *)dev;
    b->sysbase = sys;
    dev_init_unit(&b->unit0, dev->dd_Library.lib_Node.ln_Name);
    b->state = 0U; b->frames = 0U; b->bitrate_kbps = 0U;
    b->sample_rate = 0U; b->layer = 0U; b->channels = 0U; b->bytes_in = 0U;
    dev->dd_Library.lib_Version = 45; dev->dd_Library.lib_Revision = 1;
    return dev;
}
LONG sp_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    (void)unit; (void)flags;
    sp_base_t *b = (sp_base_t *)dev;
    b->unit0.unit_OpenCnt++; dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev; ior->io_Unit = &b->unit0; ior->io_Error = 0;
    return 0;
}
LONG sp_close(struct Device *dev, struct IORequest *ior) {
    (void)ior;
    sp_base_t *b = (sp_base_t *)dev;
    if (b->unit0.unit_OpenCnt > 0U) b->unit0.unit_OpenCnt--;
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}
void sp_beginio(struct Device *dev, struct IORequest *ior) {
    sp_base_t *b = (sp_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    ior->io_Error = 0;
    switch (ior->io_Command) {
        case NSCMD_DEVICEQUERY: dev_fill_nsd_query(io, NSDEVTYPE_AUDIO, g_sp_cmds); break;
        case CMD_RESET:
        case CMD_FLUSH:
            b->state = 0U; b->frames = 0U; b->bytes_in = 0U; io->io_Actual = 0U; break;
        case CMD_WRITE:
            if (io->io_Data && io->io_Length > 0U) {
                mpeg_parse_chunk(b, (const UBYTE *)io->io_Data, io->io_Length);
                b->state = 1U;
            }
            io->io_Actual = io->io_Length;
            break;
        case CMD_READ:
        case MPEGCMD_GETDEVINFO:
            mpeg_write_info(b, io);
            break;
        case MPEGCMD_PLAY:  b->state = 1U; io->io_Actual = 0U; break;
        case MPEGCMD_PAUSE: b->state = 2U; io->io_Actual = 0U; break;
        case MPEGCMD_STOP:  b->state = 0U; io->io_Actual = 0U; break;
        default: ior->io_Error = (BYTE)IOERR_NOCMD; break;
    }
    dev_reply_if_async(b->sysbase, ior);
}

#elif SPEC_KIND == 3
/* ==================== tape.device (256 KB Sequential Virtual Tape) ==================== */
#define TAPE_CAP     (262144U)
#define TAPE_MAX_FM  16U
#define TAPE_REWIND  9U
#define TAPE_WRITEFM 10U
#define TAPE_SPACE   11U
#define TAPE_ERASE   12U
#define TAPE_STATUS  13U

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    struct Unit     unit0;
    UBYTE *buf;
    ULONG pos;
    ULONG end;
    ULONG fm_cnt;
    ULONG fm_pos[TAPE_MAX_FM];
} sp_base_t;

static const UWORD g_sp_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, CMD_WRITE, CMD_FLUSH,
    TAPE_REWIND, TAPE_WRITEFM, TAPE_SPACE, TAPE_ERASE, TAPE_STATUS,
    NSCMD_DEVICEQUERY, 0
};

struct Device *sp_init(struct Device *dev, BPTR seg, struct Library *sys) {
    (void)seg;
    sp_base_t *b = (sp_base_t *)dev;
    b->sysbase = sys;
    dev_init_unit(&b->unit0, dev->dd_Library.lib_Node.ln_Name);
    b->buf = NULL; b->pos = 0U; b->end = 0U; b->fm_cnt = 0U;
    dev->dd_Library.lib_Version = 45; dev->dd_Library.lib_Revision = 1;
    return dev;
}
LONG sp_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    (void)unit; (void)flags;
    sp_base_t *b = (sp_base_t *)dev;
    if (!b->buf) {
        b->buf = (UBYTE *)dev_exec_AllocMem(b->sysbase, TAPE_CAP, MEMF_PUBLIC | MEMF_CLEAR);
        if (!b->buf) { ior->io_Error = (BYTE)IOERR_OPENFAIL; return IOERR_OPENFAIL; }
    }
    b->unit0.unit_OpenCnt++; dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev; ior->io_Unit = &b->unit0; ior->io_Error = 0;
    return 0;
}
LONG sp_close(struct Device *dev, struct IORequest *ior) {
    (void)ior;
    sp_base_t *b = (sp_base_t *)dev;
    if (b->unit0.unit_OpenCnt > 0U) b->unit0.unit_OpenCnt--;
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}
void sp_beginio(struct Device *dev, struct IORequest *ior) {
    sp_base_t *b = (sp_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    ior->io_Error = 0;
    switch (ior->io_Command) {
        case NSCMD_DEVICEQUERY: dev_fill_nsd_query(io, NSDEVTYPE_TRACKDISK, g_sp_cmds); break;
        case CMD_RESET:
        case TAPE_REWIND: b->pos = 0U; io->io_Actual = 0U; break;
        case CMD_FLUSH: io->io_Actual = 0U; break;
        case TAPE_ERASE: b->pos = 0U; b->end = 0U; b->fm_cnt = 0U; io->io_Actual = 0U; break;
        case TAPE_WRITEFM:
            if (b->fm_cnt < TAPE_MAX_FM) b->fm_pos[b->fm_cnt++] = b->pos;
            io->io_Actual = b->fm_cnt;
            break;
        case TAPE_SPACE: {
            LONG target = (LONG)b->pos + (LONG)io->io_Offset;
            if (target < 0) target = 0;
            if ((ULONG)target > b->end) target = (LONG)b->end;
            b->pos = (ULONG)target;
            io->io_Actual = b->pos;
            break;
        }
        case TAPE_STATUS:
            if (io->io_Data && io->io_Length >= 16U) {
                UBYTE *s = (UBYTE *)io->io_Data;
                dev_wr32be(s + 0,  b->pos);
                dev_wr32be(s + 4,  b->end);
                dev_wr32be(s + 8,  TAPE_CAP);
                dev_wr32be(s + 12, b->fm_cnt);
                io->io_Actual = 16U;
            } else io->io_Actual = b->pos;
            break;
        case CMD_WRITE:
            if (!io->io_Data) { ior->io_Error = (BYTE)IOERR_BADADDRESS; break; }
            if (b->pos >= TAPE_CAP) { ior->io_Error = (BYTE)IOERR_BADLENGTH; break; }
            {
                ULONG take = io->io_Length;
                if (take > TAPE_CAP - b->pos) take = TAPE_CAP - b->pos;
                memcpy(b->buf + b->pos, io->io_Data, take);
                b->pos += take;
                if (b->pos > b->end) b->end = b->pos;
                io->io_Actual = take;
            }
            break;
        case CMD_READ:
            if (!io->io_Data) { ior->io_Error = (BYTE)IOERR_BADADDRESS; break; }
            if (b->pos >= b->end) { io->io_Actual = 0U; break; }
            {
                ULONG take = io->io_Length;
                if (take > b->end - b->pos) take = b->end - b->pos;
                memcpy(io->io_Data, b->buf + b->pos, take);
                b->pos += take;
                io->io_Actual = take;
            }
            break;
        default: ior->io_Error = (BYTE)IOERR_NOCMD; break;
    }
    dev_reply_if_async(b->sysbase, ior);
}

#elif SPEC_KIND == 4
/* ==================== newmouse.device (Wheel & 5-button Input) ==================== */
#define NM_GETCAPS 9U

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    struct Unit     unit0;
    ULONG           hid_ok;
} sp_base_t;

static const UWORD g_sp_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, NM_GETCAPS, NSCMD_DEVICEQUERY, 0
};

struct Device *sp_init(struct Device *dev, BPTR seg, struct Library *sys) {
    (void)seg;
    sp_base_t *b = (sp_base_t *)dev;
    b->sysbase = sys; b->hid_ok = 0U;
    dev_init_unit(&b->unit0, dev->dd_Library.lib_Node.ln_Name);
    dev->dd_Library.lib_Version = 45; dev->dd_Library.lib_Revision = 1;
    return dev;
}
LONG sp_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    (void)unit; (void)flags;
    sp_base_t *b = (sp_base_t *)dev;
    UBYTE hio[64];
    memset(hio, 0, sizeof(hio));
    ((struct IORequest *)hio)->io_Message.mn_Length = sizeof(hio);
    if (dev_exec_OpenDevice(b->sysbase, "usbhid.device", 0U, (struct IORequest *)hio, 0U) == 0) {
        b->hid_ok = 1U;
        dev_exec_CloseDevice(b->sysbase, (struct IORequest *)hio);
    }
    b->unit0.unit_OpenCnt++; dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev; ior->io_Unit = &b->unit0; ior->io_Error = 0;
    return 0;
}
LONG sp_close(struct Device *dev, struct IORequest *ior) {
    (void)ior;
    sp_base_t *b = (sp_base_t *)dev;
    if (b->unit0.unit_OpenCnt > 0U) b->unit0.unit_OpenCnt--;
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}
void sp_beginio(struct Device *dev, struct IORequest *ior) {
    sp_base_t *b = (sp_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    ior->io_Error = 0;
    switch (ior->io_Command) {
        case NSCMD_DEVICEQUERY: dev_fill_nsd_query(io, NSDEVTYPE_INPUT, g_sp_cmds); break;
        case CMD_RESET: io->io_Actual = 0U; break;
        case NM_GETCAPS:
            if (!io->io_Data || io->io_Length < 16U) { ior->io_Error = (BYTE)IOERR_BADLENGTH; break; }
            {
                UBYTE *c = (UBYTE *)io->io_Data;
                memset(c, 0, 16);
                dev_wr32be(c + 0, 0x4E4D4F55U); /* 'NMOU' */
                dev_wr32be(c + 4, 5U);          /* 5 buttons */
                dev_wr32be(c + 8, 3U);          /* wheel X | wheel Y */
                dev_wr32be(c + 12, b->hid_ok);
                io->io_Actual = 16U;
            }
            break;
        case CMD_READ:
            if (!io->io_Data || io->io_Length < 12U) { ior->io_Error = (BYTE)IOERR_BADLENGTH; break; }
            memset(io->io_Data, 0, 12); /* dx, dy, wx, wy, buttons */
            io->io_Actual = 12U;
            break;
        default: ior->io_Error = (BYTE)IOERR_NOCMD; break;
    }
    dev_reply_if_async(b->sysbase, ior);
}

#elif SPEC_KIND == 5
/* ==================== ipc.device (8-channel 4 KB IPC Ring) ==================== */
#define IPC_CHANS    8U
#define IPC_RING_CAP 4096U
#define IPC_QUERY    9U

typedef struct {
    struct Unit unit;
    UBYTE *ring;
    ULONG rpos;
    ULONG wpos;
    ULONG count;
} ipc_chan_t;

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    ipc_chan_t      ch[IPC_CHANS];
} sp_base_t;

static const UWORD g_sp_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, CMD_WRITE, CMD_CLEAR, CMD_FLUSH, IPC_QUERY, NSCMD_DEVICEQUERY, 0
};

static ipc_chan_t *ipc_ch(sp_base_t *b, const struct IORequest *ior) {
    for (ULONG i = 0; i < IPC_CHANS; i++) {
        if ((APTR)ior->io_Unit == (APTR)&b->ch[i]) return &b->ch[i];
    }
    return &b->ch[0];
}

struct Device *sp_init(struct Device *dev, BPTR seg, struct Library *sys) {
    (void)seg;
    sp_base_t *b = (sp_base_t *)dev;
    b->sysbase = sys;
    for (ULONG i = 0; i < IPC_CHANS; i++) {
        memset(&b->ch[i], 0, sizeof(ipc_chan_t));
        dev_init_unit(&b->ch[i].unit, dev->dd_Library.lib_Node.ln_Name);
    }
    dev->dd_Library.lib_Version = 45; dev->dd_Library.lib_Revision = 1;
    return dev;
}
LONG sp_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    (void)flags;
    sp_base_t *b = (sp_base_t *)dev;
    if (!ior || unit >= IPC_CHANS) {
        if (ior) ior->io_Error = (BYTE)IOERR_OPENFAIL;
        return IOERR_OPENFAIL;
    }
    ipc_chan_t *c = &b->ch[unit];
    if (!c->ring) {
        c->ring = (UBYTE *)dev_exec_AllocMem(b->sysbase, IPC_RING_CAP, MEMF_PUBLIC | MEMF_CLEAR);
        if (!c->ring) { ior->io_Error = (BYTE)IOERR_OPENFAIL; return IOERR_OPENFAIL; }
    }
    c->unit.unit_OpenCnt++; dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev; ior->io_Unit = &c->unit; ior->io_Error = 0;
    return 0;
}
LONG sp_close(struct Device *dev, struct IORequest *ior) {
    sp_base_t *b = (sp_base_t *)dev;
    ipc_chan_t *c = ipc_ch(b, ior);
    if (c && c->unit.unit_OpenCnt > 0U) c->unit.unit_OpenCnt--;
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}
void sp_beginio(struct Device *dev, struct IORequest *ior) {
    sp_base_t *b = (sp_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    ipc_chan_t *c = ipc_ch(b, ior);
    ior->io_Error = 0;
    switch (ior->io_Command) {
        case NSCMD_DEVICEQUERY: dev_fill_nsd_query(io, NSDEVTYPE_UNKNOWN, g_sp_cmds); break;
        case CMD_RESET:
        case CMD_CLEAR:
        case CMD_FLUSH: c->rpos = c->wpos = c->count = 0U; io->io_Actual = 0U; break;
        case IPC_QUERY: io->io_Actual = c->count; break;
        case CMD_WRITE: {
            const UBYTE *src = (const UBYTE *)io->io_Data;
            ULONG wr = 0U;
            if (src && c->ring) {
                while (wr < io->io_Length && c->count < IPC_RING_CAP) {
                    c->ring[c->wpos] = src[wr++];
                    c->wpos = (c->wpos + 1U) % IPC_RING_CAP;
                    c->count++;
                }
            }
            io->io_Actual = wr;
            break;
        }
        case CMD_READ: {
            UBYTE *dst = (UBYTE *)io->io_Data;
            ULONG rd = 0U;
            if (dst && c->ring) {
                while (rd < io->io_Length && c->count > 0U) {
                    dst[rd++] = c->ring[c->rpos];
                    c->rpos = (c->rpos + 1U) % IPC_RING_CAP;
                    c->count--;
                }
            }
            io->io_Actual = rd;
            break;
        }
        default: ior->io_Error = (BYTE)IOERR_NOCMD; break;
    }
    dev_reply_if_async(b->sysbase, ior);
}

#elif SPEC_KIND == 6
/* ==================== poseidon.device (USB Host Stack Query) ==================== */
#define USB_GETINFO 9U

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    struct Unit     unit0;
    ULONG           hid_present;
    ULONG           msc_present;
} sp_base_t;

static const UWORD g_sp_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, USB_GETINFO, NSCMD_DEVICEQUERY, 0
};

static ULONG probe_usb_dev(struct Library *sys, const char *name) {
    UBYTE io_buf[64];
    memset(io_buf, 0, sizeof(io_buf));
    ((struct IORequest *)io_buf)->io_Message.mn_Length = sizeof(io_buf);
    if (dev_exec_OpenDevice(sys, name, 0U, (struct IORequest *)io_buf, 0U) != 0) return 0U;
    UBYTE q[24]; memset(q, 0, sizeof(q));
    struct IOStdReq *io = (struct IOStdReq *)io_buf;
    io->io_Command = NSCMD_DEVICEQUERY;
    io->io_Data = q;
    io->io_Length = sizeof(q);
    (void)dev_exec_DoIO(sys, (struct IORequest *)io_buf);
    dev_exec_CloseDevice(sys, (struct IORequest *)io_buf);
    return 1U;
}

struct Device *sp_init(struct Device *dev, BPTR seg, struct Library *sys) {
    (void)seg;
    sp_base_t *b = (sp_base_t *)dev;
    b->sysbase = sys;
    dev_init_unit(&b->unit0, dev->dd_Library.lib_Node.ln_Name);
    b->hid_present = 0U; b->msc_present = 0U;
    dev->dd_Library.lib_Version = 45; dev->dd_Library.lib_Revision = 1;
    return dev;
}
LONG sp_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    (void)unit; (void)flags;
    sp_base_t *b = (sp_base_t *)dev;
    b->hid_present = probe_usb_dev(b->sysbase, "usbhid.device");
    b->msc_present = probe_usb_dev(b->sysbase, "usbscsi.device");
    b->unit0.unit_OpenCnt++; dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev; ior->io_Unit = &b->unit0; ior->io_Error = 0;
    return 0;
}
LONG sp_close(struct Device *dev, struct IORequest *ior) {
    (void)ior;
    sp_base_t *b = (sp_base_t *)dev;
    if (b->unit0.unit_OpenCnt > 0U) b->unit0.unit_OpenCnt--;
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}
void sp_beginio(struct Device *dev, struct IORequest *ior) {
    sp_base_t *b = (sp_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    ior->io_Error = 0;
    switch (ior->io_Command) {
        case NSCMD_DEVICEQUERY: dev_fill_nsd_query(io, NSDEVTYPE_USB, g_sp_cmds); break;
        case CMD_RESET: io->io_Actual = 0U; break;
        case CMD_READ:
        case USB_GETINFO:
            if (!io->io_Data || io->io_Length < 20U) { ior->io_Error = (BYTE)IOERR_BADLENGTH; break; }
            {
                UBYTE *d = (UBYTE *)io->io_Data;
                memset(d, 0, 20);
                dev_wr32be(d + 0,  0x5053444EU); /* 'PSDN' */
                dev_wr32be(d + 4,  0x0405U);     /* Poseidon 4.5 compat */
                dev_wr32be(d + 8,  1U + b->hid_present + b->msc_present); /* root hub + devs */
                dev_wr32be(d + 12, b->hid_present);
                dev_wr32be(d + 16, b->msc_present);
                io->io_Actual = 20U;
            }
            break;
        default: ior->io_Error = (BYTE)IOERR_NOCMD; break;
    }
    dev_reply_if_async(b->sysbase, ior);
}
#endif

LONG sp_abortio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    if (ior) ior->io_Error = (BYTE)IOERR_ABORTED;
    return 0;
}

AMIGA_DEV_BASE_STUBS(sp, sp_init, sp_open, sp_close, sp_beginio, sp_abortio)
AMIGA_DEV_ROMTAG(sp, SP_DEV_NAME, SP_DEV_ID, 45, sizeof(sp_base_t))
