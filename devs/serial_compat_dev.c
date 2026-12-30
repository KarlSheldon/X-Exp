/* Parameterized clean-room Aminet serial/modem compatibility .device driver.
 * Compiled into on-disk 68k Hunk .device binaries in SYS:Devs/ (0 B ROM cost).
 *   SER_USE_RING=1: 8n1, artser, baudbandit, v34ser, duart, gvpser, pciserial
 *   SER_USE_RING=0: modem0, dialer (proxies to telser.device Hayes AT modem)
 */
#include "amiga_dev_common.h"

#define SR_STR_(x) #x
#define SR_STR(x)  SR_STR_(x)

#ifndef SER_BASE_NAME
#define SER_BASE_NAME 8n1
#endif
#ifndef SER_BACKEND
#define SER_BACKEND serial.device
#endif
#ifndef SER_USE_RING
#define SER_USE_RING 1
#endif

#define SER_BACKEND_STR SR_STR(SER_BACKEND)
#define SR_DEV_NAME SR_STR(SER_BASE_NAME) ".device"
#define SR_DEV_ID   SR_STR(SER_BASE_NAME) " 45.1 (AmI x64 " SER_BACKEND_STR " Compat)"
#define SR_UNITS    4U
#define SR_RING_CAP 1024U

typedef struct {
    struct Unit unit;
    ULONG unit_num;
    ULONG backend_open;
    ULONG loopback;
    ULONG baud;
    UBYTE status_bits;
    UBYTE pad[3];
    UBYTE backend_io[96];
#if SER_USE_RING
    UBYTE ring[SR_RING_CAP];
    ULONG rpos;
    ULONG wpos;
    ULONG count;
#endif
} sr_unit_t;

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    sr_unit_t       units[SR_UNITS];
} sr_base_t;

static const UWORD g_sr_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, CMD_WRITE, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
    SDCMD_QUERY, SDCMD_BREAK, SDCMD_SETPARAMS, REDIRCMD_SETLOOP,
    NSCMD_DEVICEQUERY, 0
};

static sr_unit_t *sr_unit_from_ior(sr_base_t *b, const struct IORequest *ior) {
    if (!ior || !ior->io_Unit) return NULL;
    for (ULONG i = 0; i < SR_UNITS; i++) {
        if ((APTR)ior->io_Unit == (APTR)&b->units[i]) return &b->units[i];
    }
    return NULL;
}

struct Device *sr_init(struct Device *dev, BPTR seglist, struct Library *sysbase) {
    (void)seglist;
    sr_base_t *b = (sr_base_t *)dev;
    b->sysbase = sysbase;
    for (ULONG i = 0; i < SR_UNITS; i++) {
        memset(&b->units[i], 0, sizeof(sr_unit_t));
        dev_init_unit(&b->units[i].unit, dev->dd_Library.lib_Node.ln_Name);
        b->units[i].unit_num = i;
        b->units[i].baud = 115200U;
    }
    dev->dd_Library.lib_Version = 45;
    dev->dd_Library.lib_Revision = 1;
    return dev;
}

LONG sr_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    sr_base_t *b = (sr_base_t *)dev;
    if (!ior || unit >= SR_UNITS) {
        if (ior) ior->io_Error = (BYTE)IOERR_OPENFAIL;
        return IOERR_OPENFAIL;
    }
    sr_unit_t *u = &b->units[unit];
    if (!u->backend_open) {
        struct IORequest *bio = (struct IORequest *)u->backend_io;
        memset(bio, 0, sizeof(u->backend_io));
        bio->io_Message.mn_Length = sizeof(u->backend_io);
        LONG rc = dev_exec_OpenDevice(b->sysbase, SER_BACKEND_STR, unit, bio, flags);
        if (rc != 0 && unit > 0U) {
            memset(bio, 0, sizeof(u->backend_io));
            bio->io_Message.mn_Length = sizeof(u->backend_io);
            rc = dev_exec_OpenDevice(b->sysbase, SER_BACKEND_STR, 0U, bio, flags);
        }
        if (rc == 0) u->backend_open = 1U;
#if !SER_USE_RING
        else {
            ior->io_Error = (BYTE)rc;
            return rc;
        }
#endif
    }
    u->unit.unit_OpenCnt++;
    dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev;
    ior->io_Unit = &u->unit;
    ior->io_Error = 0;
    dev_init_ser_defaults(ior, flags);
    return 0;
}

LONG sr_close(struct Device *dev, struct IORequest *ior) {
    sr_base_t *b = (sr_base_t *)dev;
    sr_unit_t *u = sr_unit_from_ior(b, ior);
    if (u) {
        if (u->unit.unit_OpenCnt > 0U) u->unit.unit_OpenCnt--;
        if (u->unit.unit_OpenCnt == 0U && u->backend_open) {
            dev_exec_CloseDevice(b->sysbase, (struct IORequest *)u->backend_io);
            u->backend_open = 0U;
        }
    }
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}

static void sr_proxy_io(sr_base_t *b, sr_unit_t *u, struct IOStdReq *io) {
    if (!u->backend_open) {
        io->io_Error = (BYTE)IOERR_OPENFAIL;
        return;
    }
    UBYTE sub_raw[96];
    struct IOStdReq *sub = (struct IOStdReq *)sub_raw;
    struct IOStdReq *bio = (struct IOStdReq *)u->backend_io;
    ULONG copy_len = io->io_Message.mn_Length;
    if (copy_len < sizeof(struct IOStdReq)) copy_len = sizeof(struct IOStdReq);
    if (copy_len > sizeof(sub_raw)) copy_len = sizeof(sub_raw);
    memset(sub_raw, 0, sizeof(sub_raw));
    memcpy(sub_raw, io, copy_len);
    sub->io_Message.mn_Length = (UWORD)copy_len;
    sub->io_Device = bio->io_Device;
    sub->io_Unit   = bio->io_Unit;
    sub->io_Flags  = (UBYTE)(io->io_Flags | IOF_QUICK);
    LONG rc = dev_exec_DoIO(b->sysbase, (struct IORequest *)sub);
    io->io_Actual = sub->io_Actual;
    if (io->io_Command == SDCMD_QUERY && copy_len >= 52U) {
        /* copy io_Status (UWORD at offset 48) back */
        ((UBYTE *)io)[48] = sub_raw[48];
        ((UBYTE *)io)[49] = sub_raw[49];
    }
    io->io_Error = sub->io_Error ? sub->io_Error : (BYTE)rc;
}

void sr_beginio(struct Device *dev, struct IORequest *ior) {
    sr_base_t *b = (sr_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    sr_unit_t *u = sr_unit_from_ior(b, ior);
    if (!u) u = &b->units[0];
    UWORD cmd = ior->io_Command;

    ior->io_Error = 0;
    if (cmd == NSCMD_DEVICEQUERY) {
        dev_fill_nsd_query(io, NSDEVTYPE_SERIAL, g_sr_cmds);
    } else if (cmd == REDIRCMD_SETLOOP) {
        u->loopback = io->io_Offset ? 1U : 0U;
        io->io_Actual = u->loopback;
#if SER_USE_RING
    } else if (cmd == CMD_CLEAR || cmd == CMD_FLUSH || cmd == CMD_RESET) {
        u->rpos = u->wpos = u->count = 0U;
        io->io_Actual = 0U;
        if (u->backend_open) sr_proxy_io(b, u, io);
    } else if (cmd == SDCMD_SETPARAMS) {
        if (ior->io_Message.mn_Length >= 64U) {
            ULONG nb = dev_rd32be(((const UBYTE *)ior) + 60);
            if (nb > 0U) u->baud = nb;
        }
        io->io_Actual = 0U;
        if (u->backend_open) sr_proxy_io(b, u, io);
    } else if (cmd == SDCMD_QUERY) {
        io->io_Actual = u->count;
        if (ior->io_Message.mn_Length >= 50U) {
            ((UBYTE *)ior)[48] = 0U;
            ((UBYTE *)ior)[49] = 0U;
        }
        if (!u->loopback && u->backend_open) sr_proxy_io(b, u, io);
    } else if (cmd == CMD_WRITE && u->loopback) {
        const UBYTE *src = (const UBYTE *)io->io_Data;
        ULONG wr = 0U;
        if (src) {
            while (wr < io->io_Length && u->count < SR_RING_CAP) {
                u->ring[u->wpos] = src[wr++];
                u->wpos = (u->wpos + 1U) % SR_RING_CAP;
                u->count++;
            }
        }
        io->io_Actual = wr;
    } else if (cmd == CMD_READ && u->loopback) {
        UBYTE *dst = (UBYTE *)io->io_Data;
        ULONG rd = 0U;
        if (dst) {
            while (rd < io->io_Length && u->count > 0U) {
                dst[rd++] = u->ring[u->rpos];
                u->rpos = (u->rpos + 1U) % SR_RING_CAP;
                u->count--;
            }
        }
        io->io_Actual = rd;
    } else {
        sr_proxy_io(b, u, io);
    }
#else
    } else {
        sr_proxy_io(b, u, io);
    }
#endif
    dev_reply_if_async(b->sysbase, ior);
}

LONG sr_abortio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    if (ior) ior->io_Error = (BYTE)IOERR_ABORTED;
    return 0;
}

AMIGA_DEV_BASE_STUBS(sr, sr_init, sr_open, sr_close, sr_beginio, sr_abortio)
AMIGA_DEV_ROMTAG(sr, SR_DEV_NAME, SR_DEV_ID, 45, sizeof(sr_base_t))
