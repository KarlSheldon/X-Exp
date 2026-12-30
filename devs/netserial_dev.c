/* Clean-room 68k Hunk network serial redirection driver.
 * SYS:Devs/netserial.device (0 bytes Kickstart ROM cost).
 * Connects serial units over TCP using bsdsocket.library v4.
 * Configured via REDIRCMD_SETTARGET ("host:port" or "host/port"),
 * ENV:Sys/netserial.cfg / ENV:Sys/netserial<unit>.cfg, or ATDT host:port.
 */
#include "amiga_dev_common.h"

#define NS_UNITS 4U

typedef struct {
    struct Unit unit;
    ULONG unit_num;
    LONG  sock_fd;
    ULONG baud;
    char  target_host[96];
    ULONG target_port;
    ULONG tx_bytes;
    ULONG rx_bytes;
} ns_unit_t;

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    struct Library *bsdbase;
    ns_unit_t       units[NS_UNITS];
} netser_base_t;

static ns_unit_t *ns_unit_from_ior(netser_base_t *b, const struct IORequest *ior) {
    if (!ior || !ior->io_Unit) return NULL;
    for (ULONG i = 0U; i < NS_UNITS; i++) {
        if ((APTR)ior->io_Unit == (APTR)&b->units[i]) return &b->units[i];
    }
    return NULL;
}

struct Device *ns_init(struct Device *dev, BPTR seglist, struct Library *sysbase) {
    (void)seglist;
    netser_base_t *b = (netser_base_t *)dev;
    b->sysbase = sysbase;
    b->bsdbase = NULL;
    for (ULONG i = 0; i < NS_UNITS; i++) {
        memset(&b->units[i], 0, sizeof(ns_unit_t));
        dev_init_unit(&b->units[i].unit, dev->dd_Library.lib_Node.ln_Name);
        b->units[i].unit_num = i;
        b->units[i].sock_fd = -1;
        b->units[i].baud = 115200U;
    }
    return dev;
}

static struct Library *ns_ensure_bsd(netser_base_t *b) {
    if (!b->bsdbase) {
        b->bsdbase = dev_exec_OpenLibrary(b->sysbase, "bsdsocket.library", 4);
    }
    return b->bsdbase;
}

static void ns_close_sock(netser_base_t *b, ns_unit_t *u) {
    if (u->sock_fd >= 0 && b->bsdbase) {
        (void)dev_bsd_close(b->bsdbase, u->sock_fd);
    }
    u->sock_fd = -1;
}

static LONG ns_connect_unit(netser_base_t *b, ULONG unit, ns_unit_t *u) {
    if (u->sock_fd >= 0) return 0;
    if (!u->target_host[0] || u->target_port == 0U) {
        char cfg_path[32];
        char cfg[128];
        char *p = cfg_path;
        char *e = cfg_path + sizeof(cfg_path);
        p = dev_append_str(p, e, "ENV:Sys/netserial");
        p = dev_append_u32(p, e, unit);
        (void)dev_append_str(p, e, ".cfg");
        if (dev_read_env_str(b->sysbase, cfg_path, cfg, sizeof(cfg)) > 0) {
            (void)dev_parse_host_port(cfg, u->target_host, sizeof(u->target_host), &u->target_port);
        } else if (dev_read_env_str(b->sysbase, "ENV:Sys/netserial.cfg", cfg, sizeof(cfg)) > 0) {
            (void)dev_parse_host_port(cfg, u->target_host, sizeof(u->target_host), &u->target_port);
        }
    }
    if (!u->target_host[0] || u->target_port == 0U) return -1;
    struct Library *bsd = ns_ensure_bsd(b);
    if (!bsd) return -1;
    LONG s = dev_tcp_connect(bsd, u->target_host, u->target_port);
    if (s < 0) return -1;
    u->sock_fd = s;
    return 0;
}

LONG ns_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    netser_base_t *b = (netser_base_t *)dev;
    if (!ior || unit >= NS_UNITS) {
        if (ior) ior->io_Error = (BYTE)IOERR_OPENFAIL;
        return IOERR_OPENFAIL;
    }
    ns_unit_t *u = &b->units[unit];
    u->unit.unit_OpenCnt++;
    dev->dd_Library.lib_OpenCnt++;
    ior->io_Unit = &u->unit;
    ior->io_Error = 0;
    dev_init_ser_defaults(ior, flags);
    return 0;
}

LONG ns_close(struct Device *dev, struct IORequest *ior) {
    netser_base_t *b = (netser_base_t *)dev;
    ns_unit_t *u = ns_unit_from_ior(b, ior);
    if (u) {
        ns_close_sock(b, u);
        if (u->unit.unit_OpenCnt > 0U) u->unit.unit_OpenCnt--;
    }
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}

void ns_beginio(struct Device *dev, struct IORequest *ior) {
    netser_base_t *b = (netser_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    ns_unit_t *u = ns_unit_from_ior(b, ior);
    if (!u) u = &b->units[0];
    ULONG unit = u->unit_num;

    ior->io_Error = 0;
    switch (ior->io_Command) {
        case CMD_WRITE: {
            if (!io->io_Data || io->io_Length == 0U) { io->io_Actual = 0U; break; }
            const UBYTE *src = (const UBYTE *)io->io_Data;
            ULONG len = io->io_Length;
            if (u->sock_fd < 0 && len >= 6U && dev_strnicmp((const char *)src, "ATDT ", 5) == 0) {
                char spec[128];
                ULONG sl = (len - 5U < sizeof(spec) - 1U) ? (len - 5U) : (sizeof(spec) - 1U);
                memcpy(spec, src + 5, sl);
                spec[sl] = '\0';
                if (dev_parse_host_port(spec, u->target_host, sizeof(u->target_host), &u->target_port) == 0 &&
                    ns_connect_unit(b, unit, u) == 0) {
                    io->io_Actual = len;
                    break;
                }
                ior->io_Error = (BYTE)IOERR_OPENFAIL;
                io->io_Actual = 0U;
                break;
            }
            if (ns_connect_unit(b, unit, u) != 0) {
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
            break;
        }
        case CMD_READ: {
            if (!io->io_Data || io->io_Length == 0U) { io->io_Actual = 0U; break; }
            if (ns_connect_unit(b, unit, u) != 0) {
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
            break;
        }
        case CMD_RESET:
            ns_close_sock(b, u);
            io->io_Actual = 0U;
            break;
        case CMD_CLEAR:
        case CMD_FLUSH:
        case CMD_UPDATE:
        case CMD_STOP:
        case CMD_START:
        case SDCMD_BREAK:
            io->io_Actual = 0U;
            break;
        case SDCMD_QUERY:
            if (ior->io_Message.mn_Length >= 82U) {
                UBYTE *raw = (UBYTE *)ior;
                raw[80] = 0U;
                raw[81] = (u->sock_fd >= 0) ? 0x00U : 0x20U; /* active-low CIA-B DCD bit 5 */
            }
            io->io_Actual = 0U;
            break;
        case SDCMD_SETPARAMS:
            if (ior->io_Message.mn_Length >= 80U) {
                ULONG baud = dev_rd32be(((const UBYTE *)ior) + 60);
                if (baud == 0U) {
                    ior->io_Error = (BYTE)SerErr_BaudMismatch;
                    break;
                }
                u->baud = baud;
            }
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
            ns_close_sock(b, u);
            if (ns_connect_unit(b, unit, u) != 0) {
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
            dst = dev_append_str(dst, end, "netserial|target=");
            dst = dev_append_str(dst, end, u->target_host[0] ? u->target_host : "(unset)");
            dst = dev_append_str(dst, end, ":");
            dst = dev_append_u32(dst, end, u->target_port);
            dst = dev_append_str(dst, end, (u->sock_fd >= 0) ? "|connected=1" : "|connected=0");
            dst = dev_append_str(dst, end, "|tx=");
            dst = dev_append_u32(dst, end, u->tx_bytes);
            dst = dev_append_str(dst, end, "|rx=");
            dst = dev_append_u32(dst, end, u->rx_bytes);
            io->io_Actual = (ULONG)(dst - (char *)io->io_Data);
            break;
        }
        case NSCMD_DEVICEQUERY: {
            static const UWORD cmds[] = {
                CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
                SDCMD_QUERY, SDCMD_BREAK, SDCMD_SETPARAMS,
                REDIRCMD_GETINFO, REDIRCMD_SETTARGET, NSCMD_DEVICEQUERY, 0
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

LONG ns_abortio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    (void)ior;
    return 0;
}

AMIGA_DEV_BASE_STUBS(netser, ns_init, ns_open, ns_close, ns_beginio, ns_abortio)
AMIGA_DEV_ROMTAG(netser, "netserial.device", "netserial.device 1.0 (28.12.2026) Network TCP Serial Redirect", 1, sizeof(netser_base_t))
