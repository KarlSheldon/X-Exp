/* Clean-room 68k Hunk multi-mode serial redirection driver.
 * SYS:Devs/usbserial.device (0 bytes Kickstart ROM cost).
 *   Unit 0: Host USB Serial (PV_USBSER_BASE, configurable via ENV:Sys/usbserial.cfg)
 *   Unit 1: Serial-to-USB Printer redirect (PV_PRN_BASE print engine)
 *   Unit 2: Serial-to-Network TCP redirect (bsdsocket.library v4)
 *   Unit 3: Host USB Serial secondary unit
 */
#include "amiga_dev_common.h"

#define US_BOUNCE_SZ 4096U
#define US_UNITS     4U

#define USMODE_USB_SERIAL  0U
#define USMODE_USB_PRINTER 1U
#define USMODE_NET_TCP     2U

typedef struct {
    struct Unit unit;
    ULONG unit_num;
    UBYTE mode;
    UBYTE data_bits;
    UBYTE parity;
    UBYTE stop_bits;
    UBYTE ser_flags;
    UBYTE modem_ctl;
    UBYTE prn_dirty;
    UBYTE pad;
    ULONG baud;
    LONG  sock_fd;
    char  target_host[96];
    ULONG target_port;
    ULONG tx_bytes;
    ULONG rx_bytes;
} us_unit_t;

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    struct Library *bsdbase;
    UBYTE           bounce[US_BOUNCE_SZ];
    us_unit_t       units[US_UNITS];
} usbser_base_t;

static us_unit_t *us_unit_from_ior(usbser_base_t *b, const struct IORequest *ior) {
    if (!ior || !ior->io_Unit) return NULL;
    for (ULONG i = 0U; i < US_UNITS; i++) {
        if ((APTR)ior->io_Unit == (APTR)&b->units[i]) return &b->units[i];
    }
    return NULL;
}

struct Device *us_init(struct Device *dev, BPTR seglist, struct Library *sysbase) {
    (void)seglist;
    usbser_base_t *b = (usbser_base_t *)dev;
    b->sysbase = sysbase;
    b->bsdbase = NULL;
    for (ULONG i = 0; i < US_UNITS; i++) {
        us_unit_t *u = &b->units[i];
        memset(u, 0, sizeof(*u));
        dev_init_unit(&u->unit, dev->dd_Library.lib_Node.ln_Name);
        u->unit_num = i;
        u->mode = (i == 1U) ? USMODE_USB_PRINTER : ((i == 2U) ? USMODE_NET_TCP : USMODE_USB_SERIAL);
        u->baud = 115200U;
        u->data_bits = 8U;
        u->parity = 0U;
        u->stop_bits = 1U;
        u->modem_ctl = 0x03U; /* DTR | RTS */
        u->sock_fd = -1;
    }
    return dev;
}

static struct Library *us_ensure_bsd(usbser_base_t *b) {
    if (!b->bsdbase) {
        b->bsdbase = dev_exec_OpenLibrary(b->sysbase, "bsdsocket.library", 4);
    }
    return b->bsdbase;
}

static void us_close_sock(usbser_base_t *b, us_unit_t *u) {
    if (u->sock_fd >= 0 && b->bsdbase) {
        (void)dev_bsd_close(b->bsdbase, u->sock_fd);
    }
    u->sock_fd = -1;
}

static void us_apply_usb_line(ULONG unit, const us_unit_t *u) {
    ULONG line = ((ULONG)u->data_bits) |
                 ((ULONG)u->parity << 8) |
                 ((ULONG)u->stop_bits << 16) |
                 ((ULONG)u->modem_ctl << 24);
    dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_UNIT, unit);
    dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_BAUD, u->baud);
    dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_LINE, line);
    dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_CMD, 3U); /* SET_LINE */
}

static LONG us_connect_tcp(usbser_base_t *b, us_unit_t *u) {
    if (u->sock_fd >= 0) return 0;
    if (!u->target_host[0] || u->target_port == 0U) {
        char cfg[128];
        if (dev_read_env_str(b->sysbase, "ENV:Sys/netserial.cfg", cfg, sizeof(cfg)) > 0) {
            (void)dev_parse_host_port(cfg, u->target_host, sizeof(u->target_host), &u->target_port);
        }
    }
    if (!u->target_host[0] || u->target_port == 0U) return -1;
    struct Library *bsd = us_ensure_bsd(b);
    if (!bsd) return -1;
    LONG s = dev_tcp_connect(bsd, u->target_host, u->target_port);
    if (s < 0) return -1;
    u->sock_fd = s;
    return 0;
}

LONG us_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    usbser_base_t *b = (usbser_base_t *)dev;
    if (!ior || unit >= US_UNITS) {
        if (ior) ior->io_Error = (BYTE)IOERR_OPENFAIL;
        return IOERR_OPENFAIL;
    }
    us_unit_t *u = &b->units[unit];
    if (unit == 0U) {
        char cfg[128];
        if (dev_read_env_str(b->sysbase, "ENV:Sys/usbserial.cfg", cfg, sizeof(cfg)) > 0) {
            if (dev_strnicmp(cfg, "PRINTER", 7) == 0 || dev_strnicmp(cfg, "USBPRN", 6) == 0) {
                u->mode = USMODE_USB_PRINTER;
            } else if (dev_strnicmp(cfg, "TCP:", 4) == 0 || dev_strnicmp(cfg, "NET:", 4) == 0) {
                if (dev_parse_host_port(cfg + 4, u->target_host, sizeof(u->target_host), &u->target_port) == 0) {
                    u->mode = USMODE_NET_TCP;
                }
            } else if (dev_strnicmp(cfg, "USB", 3) == 0) {
                u->mode = USMODE_USB_SERIAL;
            }
        }
    }
    u->unit.unit_OpenCnt++;
    dev->dd_Library.lib_OpenCnt++;
    ior->io_Unit = &u->unit;
    ior->io_Error = 0;
    dev_init_ser_defaults(ior, flags);
    return 0;
}

LONG us_close(struct Device *dev, struct IORequest *ior) {
    usbser_base_t *b = (usbser_base_t *)dev;
    us_unit_t *u = us_unit_from_ior(b, ior);
    if (u) {
        if (u->prn_dirty) {
            dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 3U); /* FLUSH_JOB */
            u->prn_dirty = 0U;
        }
        us_close_sock(b, u);
        if (u->unit.unit_OpenCnt > 0U) u->unit.unit_OpenCnt--;
    }
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}

void us_beginio(struct Device *dev, struct IORequest *ior) {
    usbser_base_t *b = (usbser_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    us_unit_t *u = us_unit_from_ior(b, ior);
    if (!u) u = &b->units[0];
    ULONG unit = u->unit_num;

    ior->io_Error = 0;
    switch (ior->io_Command) {
        case CMD_WRITE: {
            if (!io->io_Data || io->io_Length == 0U) { io->io_Actual = 0U; break; }
            const UBYTE *src = (const UBYTE *)io->io_Data;
            ULONG len = io->io_Length;

            if (u->mode == USMODE_USB_SERIAL) {
                ULONG done = 0U;
                while (done < len) {
                    ULONG ch = len - done;
                    if (ch > US_BOUNCE_SZ) ch = US_BOUNCE_SZ;
                    memcpy(b->bounce, src + done, ch);
                    dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_UNIT, unit);
                    dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_BUF_PA, (ULONG)(uintptr_t)b->bounce);
                    dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_LEN, ch);
                    dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_CMD, 1U); /* WRITE_BUF */
                    ULONG wr = dev_mmio_r32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_RES);
                    if (wr == 0xFFFFFFFFU) { ior->io_Error = (BYTE)IOERR_ABORTED; break; }
                    done += ch;
                }
                u->tx_bytes += done;
                io->io_Actual = done;
            } else if (u->mode == USMODE_USB_PRINTER) {
                ULONG done = 0U;
                int saw_ff = 0;
                for (ULONG i = 0U; i < len; i++) if (src[i] == 0x0CU) saw_ff = 1;
                while (done < len) {
                    ULONG ch = len - done;
                    if (ch > US_BOUNCE_SZ) ch = US_BOUNCE_SZ;
                    memcpy(b->bounce, src + done, ch);
                    dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_BUF_PA, (ULONG)(uintptr_t)b->bounce);
                    dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_LEN, ch);
                    dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 1U); /* WRITE_BUF */
                    done += ch;
                }
                u->prn_dirty = 1U;
                if (saw_ff) {
                    dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 3U); /* FLUSH_JOB */
                    u->prn_dirty = 0U;
                }
                u->tx_bytes += done;
                io->io_Actual = done;
            } else { /* USMODE_NET_TCP */
                if (u->sock_fd < 0 && len >= 6U && dev_strnicmp((const char *)src, "ATDT ", 5) == 0) {
                    char spec[128];
                    ULONG sl = (len - 5U < sizeof(spec) - 1U) ? (len - 5U) : (sizeof(spec) - 1U);
                    memcpy(spec, src + 5, sl);
                    spec[sl] = '\0';
                    if (dev_parse_host_port(spec, u->target_host, sizeof(u->target_host), &u->target_port) == 0 &&
                        us_connect_tcp(b, u) == 0) {
                        io->io_Actual = len;
                        break;
                    }
                    ior->io_Error = (BYTE)IOERR_OPENFAIL;
                    io->io_Actual = 0U;
                    break;
                }
                if (us_connect_tcp(b, u) != 0) {
                    ior->io_Error = (BYTE)IOERR_OPENFAIL;
                    io->io_Actual = 0U;
                    break;
                }
                LONG s = dev_bsd_send(b->bsdbase, u->sock_fd, src, (LONG)len, 0);
                if (s < 0) {
                    ior->io_Error = (BYTE)IOERR_ABORTED;
                    io->io_Actual = 0U;
                } else {
                    u->tx_bytes += (ULONG)s;
                    io->io_Actual = (ULONG)s;
                }
            }
            break;
        }
        case CMD_READ: {
            if (!io->io_Data || io->io_Length == 0U) { io->io_Actual = 0U; break; }
            if (u->mode == USMODE_USB_SERIAL) {
                ULONG want = (io->io_Length > US_BOUNCE_SZ) ? US_BOUNCE_SZ : io->io_Length;
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_UNIT, unit);
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_BUF_PA, (ULONG)(uintptr_t)b->bounce);
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_LEN, want);
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_CMD, 2U); /* READ_BUF */
                ULONG got = dev_mmio_r32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_RES);
                if (got == 0xFFFFFFFFU) got = 0U;
                if (got > want) got = want;
                if (got > 0U) memcpy(io->io_Data, b->bounce, got);
                u->rx_bytes += got;
                io->io_Actual = got;
            } else if (u->mode == USMODE_USB_PRINTER) {
                ULONG want = (io->io_Length > US_BOUNCE_SZ) ? US_BOUNCE_SZ : io->io_Length;
                dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_BUF_PA, (ULONG)(uintptr_t)b->bounce);
                dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_LEN, want);
                dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 5U);
                ULONG got = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_RES);
                if (got == 0xFFFFFFFFU) got = 0U;
                if (got > want) got = want;
                if (got > 0U) memcpy(io->io_Data, b->bounce, got);
                io->io_Actual = got;
            } else { /* USMODE_NET_TCP */
                if (us_connect_tcp(b, u) != 0) {
                    ior->io_Error = (BYTE)IOERR_OPENFAIL;
                    io->io_Actual = 0U;
                    break;
                }
                LONG got = dev_bsd_recv(b->bsdbase, u->sock_fd, io->io_Data, (LONG)io->io_Length, 0);
                if (got < 0) {
                    ior->io_Error = (BYTE)IOERR_ABORTED;
                    io->io_Actual = 0U;
                } else {
                    u->rx_bytes += (ULONG)got;
                    io->io_Actual = (ULONG)got;
                }
            }
            break;
        }
        case CMD_RESET:
            if (u->mode == USMODE_USB_SERIAL) {
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_UNIT, unit);
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_CMD, 4U);
            } else if (u->mode == USMODE_USB_PRINTER) {
                dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 2U);
                u->prn_dirty = 0U;
            } else {
                us_close_sock(b, u);
            }
            io->io_Actual = 0U;
            break;
        case CMD_FLUSH:
        case CMD_UPDATE:
        case REDIRCMD_FLUSHJOB:
            if (u->mode == USMODE_USB_SERIAL) {
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_UNIT, unit);
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_CMD, 5U);
            } else if (u->mode == USMODE_USB_PRINTER && (u->prn_dirty || ior->io_Command == REDIRCMD_FLUSHJOB)) {
                dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 3U);
                u->prn_dirty = 0U;
            }
            io->io_Actual = 0U;
            break;
        case CMD_CLEAR:
        case CMD_STOP:
        case CMD_START:
            io->io_Actual = 0U;
            break;
        case SDCMD_QUERY:
            if (ior->io_Message.mn_Length >= 82U) {
                UBYTE *raw = (UBYTE *)ior;
                raw[80] = 0U;
                raw[81] = 0U;
            }
            if (u->mode == USMODE_USB_SERIAL) {
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_UNIT, unit);
                io->io_Actual = dev_mmio_r32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_RX_AVAIL);
            } else {
                io->io_Actual = 0U;
            }
            break;
        case SDCMD_BREAK:
            if (u->mode == USMODE_USB_SERIAL) {
                ULONG brk_us = (ior->io_Message.mn_Length >= 68U)
                    ? dev_rd32be(((const UBYTE *)ior) + 64) : 250000U;
                ULONG brk_ms = brk_us ? (brk_us / 1000U) : 250U;
                if (brk_ms == 0U) brk_ms = 1U;
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_UNIT, unit);
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_ARG0, brk_ms);
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_CMD, 6U);
            }
            io->io_Actual = 0U;
            break;
        case SDCMD_SETPARAMS:
            if (ior->io_Message.mn_Length >= 80U) {
                const UBYTE *raw = (const UBYTE *)ior;
                ULONG baud = dev_rd32be(raw + 60);
                if (baud == 0U) {
                    ior->io_Error = (BYTE)SerErr_BaudMismatch;
                    break;
                }
                u->baud = baud;
                u->data_bits = raw[77] ? raw[77] : (raw[76] ? raw[76] : 8U);
                u->stop_bits = raw[78] ? raw[78] : 1U;
                u->ser_flags = raw[79];
                u->parity = (u->ser_flags & SERF_PARTY_ON)
                    ? ((u->ser_flags & SERF_PARTY_ODD) ? 1U : 2U) : 0U;
                if (u->mode == USMODE_USB_SERIAL) us_apply_usb_line(unit, u);
            }
            io->io_Actual = 0U;
            break;
        case REDIRCMD_SETMODE:
            if (io->io_Offset <= USMODE_NET_TCP) {
                if (u->prn_dirty) {
                    dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 3U);
                    u->prn_dirty = 0U;
                }
                us_close_sock(b, u);
                u->mode = (UBYTE)io->io_Offset;
            } else {
                ior->io_Error = (BYTE)IOERR_BADADDRESS;
            }
            io->io_Actual = 0U;
            break;
        case REDIRCMD_SETLOOP:
            dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_UNIT, unit);
            dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_ARG0, io->io_Offset ? 1U : 0U);
            dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_CMD, 8U); /* SET_LOOPBACK */
            io->io_Actual = 0U;
            break;
        case REDIRCMD_SETTARGET: {
            if (!io->io_Data || io->io_Length == 0U) {
                ior->io_Error = (BYTE)IOERR_BADLENGTH;
                break;
            }
            char spec[128];
            ULONG sl = (io->io_Length < sizeof(spec) - 1U) ? io->io_Length : (sizeof(spec) - 1U);
            memcpy(spec, io->io_Data, sl);
            spec[sl] = '\0';
            if (dev_parse_host_port(spec, u->target_host, sizeof(u->target_host), &u->target_port) != 0) {
                ior->io_Error = (BYTE)IOERR_BADADDRESS;
                break;
            }
            us_close_sock(b, u);
            u->mode = USMODE_NET_TCP;
            if (us_connect_tcp(b, u) != 0) {
                ior->io_Error = (BYTE)IOERR_OPENFAIL;
            }
            io->io_Actual = 0U;
            break;
        }
        case REDIRCMD_GETINFO: {
            if (!io->io_Data || io->io_Length < 2U) {
                ior->io_Error = (BYTE)IOERR_BADLENGTH;
                break;
            }
            char *dst = (char *)io->io_Data;
            char *end = dst + io->io_Length;
            if (u->mode == USMODE_USB_SERIAL) {
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_UNIT, unit);
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_BUF_PA, (ULONG)(uintptr_t)b->bounce);
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_LEN, 200U);
                dev_mmio_w32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_CMD, 7U);
                ULONG n = dev_mmio_r32(DEV_PV_USBSER_BASE + DEV_PV_USBSER_RES);
                if (n > 200U) n = 200U;
                b->bounce[n] = '\0';
                dst = dev_append_str(dst, end, "usbserial|mode=usb|");
                dst = dev_append_str(dst, end, (const char *)b->bounce);
            } else if (u->mode == USMODE_USB_PRINTER) {
                dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_BUF_PA, (ULONG)(uintptr_t)b->bounce);
                dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_LEN, 200U);
                dev_mmio_w32(DEV_PV_PRN_BASE + DEV_PV_PRN_CMD, 4U);
                ULONG n = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_RES);
                if (n > 200U) n = 200U;
                b->bounce[n] = '\0';
                dst = dev_append_str(dst, end, "usbserial|mode=usbprn|");
                dst = dev_append_str(dst, end, (const char *)b->bounce);
            } else {
                dst = dev_append_str(dst, end, "usbserial|mode=tcp|target=");
                dst = dev_append_str(dst, end, u->target_host[0] ? u->target_host : "(unset)");
                dst = dev_append_str(dst, end, ":");
                dst = dev_append_u32(dst, end, u->target_port);
                dst = dev_append_str(dst, end, (u->sock_fd >= 0) ? "|connected=1" : "|connected=0");
            }
            io->io_Actual = (ULONG)(dst - (char *)io->io_Data);
            break;
        }
        case NSCMD_DEVICEQUERY: {
            static const UWORD cmds[] = {
                CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
                SDCMD_QUERY, SDCMD_BREAK, SDCMD_SETPARAMS,
                REDIRCMD_GETINFO, REDIRCMD_SETMODE, REDIRCMD_SETLOOP, REDIRCMD_SETTARGET, REDIRCMD_FLUSHJOB,
                NSCMD_DEVICEQUERY, 0
            };
            dev_fill_nsd_query(io, (UWORD)NSDEVTYPE_SERIAL, cmds);
            break;
        }
        default:
            ior->io_Error = (BYTE)IOERR_NOCMD;
            break;
    }
    dev_reply_if_async(b->sysbase, ior);
}

LONG us_abortio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    (void)ior;
    return 0;
}

AMIGA_DEV_BASE_STUBS(usbser, us_init, us_open, us_close, us_beginio, us_abortio)
AMIGA_DEV_ROMTAG(usbser, "usbserial.device", "usbserial.device 1.0 (28.12.2026) USB/Printer/TCP Serial Redirect", 1, sizeof(usbser_base_t))
