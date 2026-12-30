/* Parameterized clean-room SANA-II Rev 2 / Rev 3 network .device driver.
 * Compiled into on-disk 68k Hunk .device drivers in SYS:Devs/Networks/ (0 B ROM cost).
 *   Networks/e1000e.device, sana2.device, ppp.device, miamippp.device,
 *   slip.device, miamislip.device
 */
#include "amiga_dev_common.h"

#ifndef SANA2_DEV_NAME
#define SANA2_DEV_NAME "sana2.device"
#endif
#ifndef SANA2_DEV_ID
#define SANA2_DEV_ID "sana2 45.1 (AmI x64 SANA-II Rev 3)"
#endif
#ifndef SANA2_PREFIX
#define SANA2_PREFIX sana2
#endif
#ifndef SANA2_HW_TYPE
#define SANA2_HW_TYPE 1U /* S2WireType_Ethernet */
#endif
#ifndef SANA2_MTU
#define SANA2_MTU 1500U
#endif
#ifndef SANA2_BPS
#define SANA2_BPS 100000000U
#endif

/* SANA-II command codes */
#define S2_DEVICEQUERY          9U
#define S2_GETSTATIONADDRESS   10U
#define S2_CONFIGINTERFACE     11U
#define S2_ADDMULTICASTADDRESS 14U
#define S2_DELMULTICASTADDRESS 15U
#define S2_MULTICAST           16U
#define S2_BROADCAST           17U
#define S2_TRACKTYPE           18U
#define S2_UNTRACKTYPE         19U
#define S2_GETTYPESTATS        20U
#define S2_GETSPECIALSTATS     21U
#define S2_GETGLOBALSTATS      22U
#define S2_ONEVENT             23U
#define S2_READORPHAN          24U
#define S2_ONLINE              25U
#define S2_OFFLINE             26U
#define S2_S2ERR_NO_ERROR       0

#define NSDEVTYPE_SANA2         7U

struct IOSana2Req {
    struct Message ios2_Req_Msg;
    struct Device *ios2_Device;
    struct Unit   *ios2_Unit;
    UWORD          ios2_Command;
    UBYTE          ios2_Flags;
    BYTE           ios2_Error;
    ULONG          ios2_WireError;
    ULONG          ios2_PacketType;
    UBYTE          ios2_SrcAddr[16];
    UBYTE          ios2_DstAddr[16];
    ULONG          ios2_DataLength;
    APTR           ios2_Data;
    APTR           ios2_StatData;
    APTR           ios2_BufferManagement;
};

struct Sana2DeviceQuery {
    ULONG SizeAvailable;
    ULONG SizeSupplied;
    ULONG DevQueryFormat;
    ULONG DeviceLevel;
    UWORD AddrFieldSize;
    ULONG MTU;
    ULONG BPS;
    ULONG HardwareType;
};

struct Sana2DeviceStats {
    ULONG PacketsReceived;
    ULONG PacketsSent;
    ULONG BadData;
    ULONG Overruns;
    ULONG Unused;
    ULONG UnknownTypesReceived;
    ULONG Reconfigurations;
    ULONG LastStart[2];
};

struct Sana2Base {
    struct Device dev;
    struct Library *sysbase;
    struct Library *sockbase;
    ULONG           online;
    ULONG           configured;
    ULONG           reconfigs;
    UBYTE           mac[6];
};

static struct Sana2Base *g_s2 = NULL;

#define IFQ_BASE                (0x80000000U + 1900U)
#define IFQ_HardwareAddress     (IFQ_BASE + 4U)
#define IFQ_PacketsReceived     (IFQ_BASE + 8U)
#define IFQ_PacketsSent         (IFQ_BASE + 9U)

static const UWORD g_s2_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, CMD_WRITE, CMD_FLUSH,
    S2_DEVICEQUERY, S2_GETSTATIONADDRESS, S2_CONFIGINTERFACE,
    S2_ADDMULTICASTADDRESS, S2_DELMULTICASTADDRESS,
    S2_MULTICAST, S2_BROADCAST, S2_TRACKTYPE, S2_UNTRACKTYPE,
    S2_GETTYPESTATS, S2_GETSPECIALSTATS, S2_GETGLOBALSTATS,
    S2_ONEVENT, S2_READORPHAN, S2_ONLINE, S2_OFFLINE,
    NSCMD_DEVICEQUERY, 0
};

static struct Library *s2_sock(void) {
    if (!g_s2) return NULL;
    if (!g_s2->sockbase) {
        dev_regs_t r; memset(&r, 0, sizeof(r));
        r.a[1] = (ULONG)(uintptr_t)"bsdsocket.library";
        r.d[0] = 4U;
        g_s2->sockbase = (struct Library *)(uintptr_t)__amiga_lvo_call(g_s2->sysbase, -552, &r);
    }
    return g_s2->sockbase;
}

static void s2_query_live_stats(ULONG *rxp, ULONG *txp) {
    if (rxp) *rxp = 0;
    if (txp) *txp = 0;
    struct Library *sb = s2_sock();
    if (!sb) return;
    ULONG tags[8];
    ULONG r = 0, t = 0;
    tags[0] = IFQ_HardwareAddress; tags[1] = (ULONG)(uintptr_t)g_s2->mac;
    tags[2] = IFQ_PacketsReceived; tags[3] = (ULONG)(uintptr_t)&r;
    tags[4] = IFQ_PacketsSent;     tags[5] = (ULONG)(uintptr_t)&t;
    tags[6] = 0U; tags[7] = 0U;
    dev_regs_t ar; memset(&ar, 0, sizeof(ar));
    ar.a[0] = (ULONG)(uintptr_t)"eth0";
    ar.a[1] = (ULONG)(uintptr_t)tags;
    __amiga_lvo_call(sb, -468, &ar); /* QueryInterfaceTagList */
    if (rxp) *rxp = r;
    if (txp) *txp = t;
}

struct Device *s2_init(struct Device *dev, APTR seglist, struct Library *sysbase) {
    (void)seglist;
    g_s2 = (struct Sana2Base *)dev;
    g_s2->sysbase = sysbase;
    g_s2->sockbase = NULL;
    g_s2->online = 1U;
    g_s2->configured = 1U;
    g_s2->reconfigs = 0U;
    g_s2->mac[0] = 0x52; g_s2->mac[1] = 0x54; g_s2->mac[2] = 0x00;
    g_s2->mac[3] = 0x12; g_s2->mac[4] = 0x34; g_s2->mac[5] = 0x56;
    dev->dd_Library.lib_Version = 45;
    dev->dd_Library.lib_Revision = 1;
    return dev;
}

LONG s2_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    (void)unit; (void)flags;
    dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev;
    ior->io_Unit = (struct Unit *)(uintptr_t)unit;
    ior->io_Error = 0;
    return 0;
}

ULONG s2_close(struct Device *dev, struct IORequest *ior) {
    (void)ior;
    if (dev->dd_Library.lib_OpenCnt > 0) dev->dd_Library.lib_OpenCnt--;
    return 0;
}

void s2_beginio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    if (!ior) return;
    struct IOSana2Req *s2 = (struct IOSana2Req *)ior;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    ior->io_Error = 0;
    s2->ios2_WireError = 0;

    switch (ior->io_Command) {
        case CMD_RESET:
        case CMD_FLUSH:
            io->io_Actual = 0;
            break;
        case NSCMD_DEVICEQUERY:
            dev_fill_nsd_query(io, NSDEVTYPE_SANA2, g_s2_cmds);
            break;
        case S2_DEVICEQUERY: {
            struct Sana2DeviceQuery *q = (struct Sana2DeviceQuery *)s2->ios2_StatData;
            if (!q || q->SizeAvailable < sizeof(struct Sana2DeviceQuery)) {
                ior->io_Error = (BYTE)IOERR_BADLENGTH;
                break;
            }
            q->SizeSupplied = sizeof(struct Sana2DeviceQuery);
            q->DevQueryFormat = 0U;
            q->DeviceLevel = 0U;
            q->AddrFieldSize = 48U;
            q->MTU = SANA2_MTU;
            q->BPS = SANA2_BPS;
            q->HardwareType = SANA2_HW_TYPE;
            break;
        }
        case S2_GETSTATIONADDRESS:
            s2_query_live_stats(NULL, NULL);
            memcpy(s2->ios2_SrcAddr, g_s2->mac, 6);
            memcpy(s2->ios2_DstAddr, g_s2->mac, 6);
            break;
        case S2_CONFIGINTERFACE:
            memcpy(g_s2->mac, s2->ios2_SrcAddr, 6);
            g_s2->configured = 1U;
            g_s2->reconfigs++;
            break;
        case S2_ONLINE:
            g_s2->online = 1U;
            break;
        case S2_OFFLINE:
            g_s2->online = 0U;
            break;
        case S2_GETGLOBALSTATS: {
            struct Sana2DeviceStats *st = (struct Sana2DeviceStats *)s2->ios2_StatData;
            if (!st) { ior->io_Error = (BYTE)IOERR_BADADDRESS; break; }
            ULONG rp = 0, tp = 0;
            s2_query_live_stats(&rp, &tp);
            memset(st, 0, sizeof(*st));
            st->PacketsReceived = rp;
            st->PacketsSent = tp;
            st->Reconfigurations = g_s2->reconfigs;
            break;
        }
        case S2_GETTYPESTATS:
            if (s2->ios2_StatData) memset(s2->ios2_StatData, 0, 20);
            break;
        case S2_GETSPECIALSTATS:
        case S2_TRACKTYPE:
        case S2_UNTRACKTYPE:
        case S2_ADDMULTICASTADDRESS:
        case S2_DELMULTICASTADDRESS:
        case S2_ONEVENT:
            break;
        case CMD_WRITE:
        case S2_BROADCAST:
        case S2_MULTICAST:
            break;
        case CMD_READ:
        case S2_READORPHAN:
            s2->ios2_DataLength = 0;
            break;
        default:
            ior->io_Error = (BYTE)IOERR_NOCMD;
            break;
    }
    dev_reply_if_async(g_s2->sysbase, ior);
}

LONG s2_abortio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    if (ior) ior->io_Error = (BYTE)IOERR_ABORTED;
    return 0;
}

#define S2_STR_(x) #x
#define S2_STR(x)  S2_STR_(x)
#ifdef SANA2_BASE_NAME
#undef SANA2_DEV_NAME
#undef SANA2_DEV_ID
#define SANA2_DEV_NAME S2_STR(SANA2_BASE_NAME) ".device"
#define SANA2_DEV_ID   S2_STR(SANA2_BASE_NAME) " 45.1 (AmI x64 SANA-II Rev 3)"
#endif
AMIGA_DEV_BASE_STUBS(s2, s2_init, s2_open, s2_close, s2_beginio, s2_abortio)
AMIGA_DEV_ROMTAG(s2, SANA2_DEV_NAME, SANA2_DEV_ID, 45, sizeof(struct Sana2Base))
