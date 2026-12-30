/* Clean-room 68k Hunk parallel-to-USB printer redirection driver.
 * SYS:Devs/usbparallel.device (0 bytes Kickstart ROM cost).
 *   Unit 0: Parallel-to-USB Print Engine (CRLF text normalization unless ESC/PDF/PS, auto-flush on FF)
 *   Unit 1: Raw USB Parallel pass-through (IEEE-1284 / USB class 0x07 bulk)
 */
#include "amiga_dev_common.h"

#define UP_BOUNCE_SZ 4096U

typedef struct {
    struct Unit unit;
    ULONG       unit_num;
    ULONG       bytes;
    ULONG       jobs;
    UBYTE       dirty;
    UBYTE       par_flags;
    UWORD       pad;
    ULONG       pext_flags;
} up_unit_t;

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    UBYTE           bounce[UP_BOUNCE_SZ];
    up_unit_t       units[2];
} usbpar_base_t;

static up_unit_t *up_unit_from_ior(usbpar_base_t *b, const struct IORequest *ior) {
    if (!ior || !ior->io_Unit) return NULL;
    if ((APTR)ior->io_Unit == (APTR)&b->units[0]) return &b->units[0];
    if ((APTR)ior->io_Unit == (APTR)&b->units[1]) return &b->units[1];
    return NULL;
}

struct Device *up_init(struct Device *dev, BPTR seglist, struct Library *sysbase) {
    (void)seglist;
    usbpar_base_t *b = (usbpar_base_t *)dev;
    b->sysbase = sysbase;
    for (ULONG i = 0U; i < 2U; i++) {
        memset(&b->units[i], 0, sizeof(up_unit_t));
        dev_init_unit(&b->units[i].unit, dev->dd_Library.lib_Node.ln_Name);
        b->units[i].unit_num = i;
    }
    return dev;
}

LONG up_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    usbpar_base_t *b = (usbpar_base_t *)dev;
    if (!ior || unit >= 2U) {
        if (ior) ior->io_Error = (BYTE)IOERR_OPENFAIL;
        return IOERR_OPENFAIL;
    }
    up_unit_t *uu = &b->units[unit];
    uu->unit.unit_OpenCnt++;
    dev->dd_Library.lib_OpenCnt++;
    ior->io_Unit = &uu->unit;
    ior->io_Error = 0;
    dev_init_par_defaults(ior, flags);
    return 0;
}

LONG up_close(struct Device *dev, struct IORequest *ior) {
    usbpar_base_t *b = (usbpar_base_t *)dev;
    up_unit_t *uu = up_unit_from_ior(b, ior);
    if (uu) {
        if (uu->dirty) {
            dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 3U); /* FLUSH_JOB */
            uu->dirty = 0U;
            uu->jobs++;
        }
        if (uu->unit.unit_OpenCnt > 0U) uu->unit.unit_OpenCnt--;
    }
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}

static int up_is_pdl_binary(const UBYTE *src, ULONG len) {
    if (len >= 1U && src[0] == 0x1BU) return 1; /* ESC/P2 or PCL */
    if (len >= 4U && src[0] == '%' && src[1] == 'P' && src[2] == 'D' && src[3] == 'F') return 1;
    if (len >= 4U && src[0] == '%' && src[1] == '!' && src[2] == 'P' && src[3] == 'S') return 1;
    return 0;
}

static void up_write_chunk(usbpar_base_t *b, ULONG len) {
    dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_BUF_PA, (ULONG)(uintptr_t)b->bounce);
    dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_LEN, len);
    dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 1U); /* WRITE_BUF */
}

void up_beginio(struct Device *dev, struct IORequest *ior) {
    usbpar_base_t *b = (usbpar_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    up_unit_t *uu = up_unit_from_ior(b, ior);
    if (!uu) uu = &b->units[0];
    ULONG u = uu->unit_num;

    ior->io_Error = 0;
    switch (ior->io_Command) {
        case CMD_WRITE: {
            if (!io->io_Data || io->io_Length == 0U) {
                io->io_Actual = 0U;
                break;
            }
            const UBYTE *src = (const UBYTE *)io->io_Data;
            ULONG len = io->io_Length;
            int raw_mode = (u == 1U) || up_is_pdl_binary(src, len);
            int saw_ff = 0;
            if (raw_mode) {
                ULONG done = 0U;
                while (done < len) {
                    ULONG ch = len - done;
                    if (ch > UP_BOUNCE_SZ) ch = UP_BOUNCE_SZ;
                    memcpy(b->bounce, src + done, ch);
                    up_write_chunk(b, ch);
                    done += ch;
                }
            } else {
                ULONG out_n = 0U;
                UBYTE prev = 0U;
                for (ULONG i = 0U; i < len; i++) {
                    UBYTE c = src[i];
                    if (c == 0x0CU) saw_ff = 1;
                    if (c == '\n' && prev != '\r') {
                        if (out_n >= UP_BOUNCE_SZ) { up_write_chunk(b, out_n); out_n = 0U; }
                        b->bounce[out_n++] = '\r';
                    }
                    if (out_n >= UP_BOUNCE_SZ) { up_write_chunk(b, out_n); out_n = 0U; }
                    b->bounce[out_n++] = c;
                    prev = c;
                }
                if (out_n > 0U) up_write_chunk(b, out_n);
            }
            uu->bytes += len;
            uu->dirty = 1U;
            if (u == 0U && saw_ff) {
                dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 3U); /* FLUSH_JOB */
                uu->dirty = 0U;
                uu->jobs++;
            }
            io->io_Actual = len;
            break;
        }
        case CMD_READ: {
            if (!io->io_Data || io->io_Length == 0U) {
                io->io_Actual = 0U;
                break;
            }
            ULONG want = (io->io_Length > UP_BOUNCE_SZ) ? UP_BOUNCE_SZ : io->io_Length;
            dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_BUF_PA, (ULONG)(uintptr_t)b->bounce);
            dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_LEN, want);
            dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 5U); /* READ_BYTES */
            ULONG got = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_RES);
            if (got == 0xFFFFFFFFU) {
                io->io_Actual = 0U;
                ior->io_Error = (BYTE)IOERR_ABORTED;
            } else {
                if (got > want) got = want;
                if (got > 0U) memcpy(io->io_Data, b->bounce, got);
                io->io_Actual = got;
            }
            break;
        }
        case CMD_RESET:
            dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 2U); /* RESET */
            uu->dirty = 0U;
            io->io_Actual = 0U;
            break;
        case CMD_UPDATE:
        case CMD_FLUSH:
        case REDIRCMD_FLUSHJOB:
            if (uu->dirty || ior->io_Command == REDIRCMD_FLUSHJOB) {
                dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 3U); /* FLUSH_JOB */
                uu->dirty = 0U;
                uu->jobs++;
            }
            io->io_Actual = 0U;
            break;
        case CMD_CLEAR:
        case CMD_STOP:
        case CMD_START:
            io->io_Actual = 0U;
            break;
        case PDCMD_QUERY: {
            ULONG st = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_STATUS);
            if (ior->io_Message.mn_Length >= 53U) {
                ((UBYTE *)ior)[52] = (st == 0U) ? 0U : 3U;
            }
            io->io_Actual = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES);
            break;
        }
        case PDCMD_SETPARAMS:
            if (ior->io_Message.mn_Length >= 62U) {
                const UBYTE *raw = (const UBYTE *)ior;
                uu->pext_flags = dev_rd32be(raw + 48);
                uu->par_flags  = raw[53];
            }
            io->io_Actual = 0U;
            break;
        case REDIRCMD_GETINFO: {
            if (!io->io_Data || io->io_Length < 2U) {
                ior->io_Error = (BYTE)IOERR_BADLENGTH;
                break;
            }
            ULONG maxb = (io->io_Length > 256U) ? 256U : io->io_Length;
            dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_BUF_PA, (ULONG)(uintptr_t)b->bounce);
            dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_LEN, maxb - 1U);
            dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 4U); /* GET_DEVICE_INFO */
            ULONG n = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_RES);
            if (n > maxb - 1U) n = maxb - 1U;
            b->bounce[n] = '\0';
            char *dst = (char *)io->io_Data;
            char *end = dst + io->io_Length;
            dst = dev_append_str(dst, end, (u == 0U) ? "usbparallel|mode=engine|" : "usbparallel|mode=raw|");
            dst = dev_append_str(dst, end, (const char *)b->bounce);
            io->io_Actual = (ULONG)(dst - (char *)io->io_Data);
            break;
        }
        case NSCMD_DEVICEQUERY: {
            static const UWORD cmds[] = {
                CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
                PDCMD_QUERY, PDCMD_SETPARAMS, REDIRCMD_GETINFO, REDIRCMD_FLUSHJOB, NSCMD_DEVICEQUERY, 0
            };
            dev_fill_nsd_query(io, (UWORD)NSDEVTYPE_PARALLEL, cmds);
            break;
        }
        default:
            ior->io_Error = (BYTE)IOERR_NOCMD;
            break;
    }
    dev_reply_if_async(b->sysbase, ior);
}

LONG up_abortio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    (void)ior;
    return 0;
}

AMIGA_DEV_BASE_STUBS(usbpar, up_init, up_open, up_close, up_beginio, up_abortio)
AMIGA_DEV_ROMTAG(usbpar, "usbparallel.device", "usbparallel.device 1.0 (28.12.2026) Parallel-to-USB Print Engine", 1, sizeof(usbpar_base_t))
