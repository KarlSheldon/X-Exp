/* Clean-room miami.library v13.5 (on-disk Amiga Hunk shared library).
 * Miami / MiamiDX control & query compatibility backed by bsdsocket.library v4.307.
 * 0 B ROM cost — staged into SYS:Libs/miami.library.
 */
#include "aminet_lib_common.h"

#define IFQ_BASE                (TAG_USER + 1900U)
#define IFQ_HardwareAddress     (IFQ_BASE + 4U)
#define IFQ_PacketsReceived     (IFQ_BASE + 8U)
#define IFQ_PacketsSent         (IFQ_BASE + 9U)
#define IFQ_Address             (IFQ_BASE + 14U)
#define IFQ_BroadcastAddress    (IFQ_BASE + 16U)
#define IFQ_NetMask             (IFQ_BASE + 17U)
#define IFQ_State               (IFQ_BASE + 19U)
#define IFQ_PrimaryDNSAddress   (IFQ_BASE + 22U)
#define IFQ_SecondaryDNSAddress (IFQ_BASE + 23U)
#define IFQ_GetBytesIn          (IFQ_BASE + 28U)
#define IFQ_GetBytesOut         (IFQ_BASE + 29U)

struct MiamiLibBase {
    struct Library lib;
    struct Library *sysbase;
    struct Library *sockbase;
    struct Library *sslmaster;
    ULONG           res_options;
    ULONG           disallow_dns;
    ULONG           online_override;
};

static struct MiamiLibBase *g_mb = NULL;

struct Library *m_get_sock(void) {
    if (!g_mb) return NULL;
    if (!g_mb->sockbase) {
        g_mb->sockbase = am_OpenLibrary("bsdsocket.library", 4);
    }
    return g_mb->sockbase;
}

static ULONG m_bsd_query(const char *ifname, ULONG tag, APTR out) {
    struct Library *sb = m_get_sock();
    if (!sb) return 0;
    struct TagItem ti[2];
    ti[0].ti_Tag = tag;
    ti[0].ti_Data = (ULONG)(uintptr_t)out;
    ti[1].ti_Tag = TAG_DONE;
    ti[1].ti_Data = 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)(ifname ? ifname : "eth0");
    r.a[1] = (ULONG)(uintptr_t)ti;
    return __amiga_lvo_call(sb, -468, &r); /* QueryInterfaceTagList */
}

static ULONG m_bsd_gethostid(void) {
    struct Library *sb = m_get_sock();
    if (!sb) return 0x0A00020FU;
    am_regs_t r; memset(&r, 0, sizeof(r));
    return __amiga_lvo_call(sb, -288, &r);
}

/* LVOs (-30..-174) */
LONG c_miami_sysctl(const char *name, APTR oldp, ULONG *oldlenp, APTR newp, ULONG newlen) {
    (void)name; (void)newp; (void)newlen;
    if (oldp && oldlenp && *oldlenp >= 4U) {
        *(ULONG *)oldp = 1U;
        *oldlenp = 4U;
    }
    return 0;
}
static ULONG g_miami_socks_ip = 0;
static LONG  g_miami_socks_port = 0;
LONG c_miami_set_socks(APTR addr, LONG port) {
    if (addr) memcpy(&g_miami_socks_ip, addr, 4);
    else g_miami_socks_ip = 0;
    g_miami_socks_port = port;
    return 0;
}
LONG c_miami_is_online(const char *ifname) {
    if (g_mb && g_mb->online_override == 2U) return 0;
    ULONG st = 0;
    if (m_bsd_query(ifname ? ifname : "eth0", IFQ_State, &st) > 0) {
        return (st == 1U || st == 3U) ? 1 : 0;
    }
    return 1;
}
void c_miami_on_offline(const char *ifname, LONG online) {
    (void)ifname;
    if (g_mb) g_mb->online_override = online ? 1U : 2U;
}
LONG c_miami_get_pid(void) {
    if (g_sysbase) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        ULONG t = __amiga_lvo_call(g_sysbase, -294 /* FindTask */, &r);
        if (t) return (LONG)(t & 0x7FFFFFFFUL);
    }
    return 1;
}
ULONG c_miami_get_creds(void) { return 0; }
ULONG c_miami_open_ssl(APTR tags) {
    if (!g_mb) return 0;
    if (!g_mb->sslmaster) g_mb->sslmaster = am_OpenLibrary("amisslmaster.library", 0);
    if (!g_mb->sslmaster) return 0;
    if (tags) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.d[0] = 46; /* AMISSL_V362 */
        r.a[0] = (ULONG)(uintptr_t)tags;
        __amiga_lvo_call(g_mb->sslmaster, -60, &r);
        return (ULONG)(uintptr_t)g_mb->sslmaster;
    }
    am_regs_t r; memset(&r, 0, sizeof(r));
    return __amiga_lvo_call(g_mb->sslmaster, -36, &r); /* OpenAmiSSL */
}
void c_miami_close_ssl(void) {
    if (g_mb && g_mb->sslmaster) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        __amiga_lvo_call(g_mb->sslmaster, -42, &r);
    }
}
LONG c_miami_supports_ipv6(void) { return 0; }
ULONG c_miami_get_res_opts(void) { return g_mb ? g_mb->res_options : 0U; }
void c_miami_set_res_opts(ULONG opts) { if (g_mb) g_mb->res_options = opts; }
LONG c_miami_get_hw_len(const char *ifname) {
    if (ifname && am_stricmp(ifname, "lo0") == 0) return 0;
    return 6;
}
ULONG c_miami_get_udp_ports(void) { return 0; }
ULONG c_miami_get_tcp_ports(void) { return 0; }
ULONG c_miami_get_ip_addr(const char *ifname) {
    UBYTE sa[16]; memset(sa, 0, sizeof(sa));
    if (m_bsd_query(ifname ? ifname : "eth0", IFQ_Address, sa) > 0) {
        return ((ULONG)sa[4]<<24)|((ULONG)sa[5]<<16)|((ULONG)sa[6]<<8)|(ULONG)sa[7];
    }
    return m_bsd_gethostid();
}
ULONG c_miami_get_netmask(const char *ifname) {
    UBYTE sa[16]; memset(sa, 0, sizeof(sa));
    if (m_bsd_query(ifname ? ifname : "eth0", IFQ_NetMask, sa) > 0) {
        return ((ULONG)sa[4]<<24)|((ULONG)sa[5]<<16)|((ULONG)sa[6]<<8)|(ULONG)sa[7];
    }
    return 0xFFFFFF00U;
}
ULONG c_miami_get_gateway(const char *ifname) {
    (void)ifname;
    return 0x0A000202U;
}
LONG c_miami_get_mac_addr(const char *ifname, UBYTE *mac) {
    if (!mac) return -1;
    if (m_bsd_query(ifname ? ifname : "eth0", IFQ_HardwareAddress, mac) > 0) return 0;
    mac[0]=0x52; mac[1]=0x54; mac[2]=0x00; mac[3]=0x12; mac[4]=0x34; mac[5]=0x56;
    return 0;
}
ULONG c_miami_get_dns(LONG idx) {
    UBYTE sa[16]; memset(sa, 0, sizeof(sa));
    ULONG tag = (idx == 0) ? IFQ_PrimaryDNSAddress : IFQ_SecondaryDNSAddress;
    if (m_bsd_query("eth0", tag, sa) > 0) {
        return ((ULONG)sa[4]<<24)|((ULONG)sa[5]<<16)|((ULONG)sa[6]<<8)|(ULONG)sa[7];
    }
    return (idx == 0) ? 0x0A000203U : 0x08080808U;
}
LONG c_miami_get_traffic(const char *ifname, ULONG *rx_bytes, ULONG *tx_bytes, ULONG *rx_pkts, ULONG *tx_pkts) {
    ULONG qin[2] = {0,0}, qout[2] = {0,0}, rp = 0, tp = 0;
    const char *n = ifname ? ifname : "eth0";
    m_bsd_query(n, IFQ_GetBytesIn, qin);
    m_bsd_query(n, IFQ_GetBytesOut, qout);
    m_bsd_query(n, IFQ_PacketsReceived, &rp);
    m_bsd_query(n, IFQ_PacketsSent, &tp);
    if (rx_bytes) *rx_bytes = qin[1];
    if (tx_bytes) *tx_bytes = qout[1];
    if (rx_pkts)  *rx_pkts  = rp;
    if (tx_pkts)  *tx_pkts  = tp;
    return 0;
}
void c_miami_disallow_dns(LONG flag) { if (g_mb) g_mb->disallow_dns = (ULONG)flag; }
ULONG c_miami_get_version(void) { return (13U << 16) | 5U; }

struct Library *miami_init(struct Library *lib, APTR seglist, struct Library *sysbase) {
    (void)seglist;
    g_sysbase = sysbase;
    g_mb = (struct MiamiLibBase *)lib;
    g_mb->sysbase = sysbase;
    g_mb->sockbase = NULL;
    g_mb->sslmaster = NULL;
    g_mb->res_options = 0;
    g_mb->disallow_dns = 0;
    g_mb->online_override = 0;
    lib->lib_Version = 13;
    lib->lib_Revision = 5;
    return lib;
}

AMINET_LIB_BASE_STUBS(miami, miami_init)
LVO_FN5(_mi_sysctl,     c_miami_sysctl,        "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN2(_mi_socks,      c_miami_set_socks,     "%a0", "%d0")
LVO_FN1(_mi_online,     c_miami_is_online,     "%a0")
LVO_FN2(_mi_onoff,      c_miami_on_offline,    "%a0", "%d0")
LVO_FN0(_mi_pid,        c_miami_get_pid)
LVO_FN0(_mi_creds,      c_miami_get_creds)
LVO_FN1(_mi_openssl,    c_miami_open_ssl,      "%a0")
LVO_FN0(_mi_closessl,   c_miami_close_ssl)
LVO_FN0(_mi_ipv6,       c_miami_supports_ipv6)
LVO_FN0(_mi_getres,     c_miami_get_res_opts)
LVO_FN1(_mi_setres,     c_miami_set_res_opts,  "%d0")
LVO_FN1(_mi_hwlen,      c_miami_get_hw_len,    "%a0")
LVO_FN0(_mi_udpports,   c_miami_get_udp_ports)
LVO_FN0(_mi_tcpports,   c_miami_get_tcp_ports)
LVO_FN1(_mi_getip,      c_miami_get_ip_addr,   "%a0")
LVO_FN1(_mi_getmask,    c_miami_get_netmask,   "%a0")
LVO_FN1(_mi_getgw,      c_miami_get_gateway,   "%a0")
LVO_FN2(_mi_getmac,     c_miami_get_mac_addr,  "%a0", "%a1")
LVO_FN1(_mi_getdns,     c_miami_get_dns,       "%d0")
LVO_FN5(_mi_traffic,    c_miami_get_traffic,   "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN1(_mi_disdns,     c_miami_disallow_dns,  "%d0")
LVO_FN0(_mi_ver,        c_miami_get_version)

static const APTR g_miami_functable[] __attribute__((section(".rodata"))) = {
    (APTR)_miami_open_entry,
    (APTR)_miami_close_entry,
    (APTR)_miami_expunge_entry,
    (APTR)_miami_extfunc_entry,
    (APTR)_mi_sysctl,       /* -30  MiamiSysCtl */
    (APTR)_mi_socks,        /* -36  MiamiSetSocksConn */
    (APTR)_mi_online,       /* -42  MiamiIsOnline */
    (APTR)_mi_onoff,        /* -48  MiamiOnOffline */
    (APTR)_mi_pid,          /* -54  MiamiGetPid */
    (APTR)_mi_creds,        /* -60  MiamiGetCredentials */
    (APTR)_mi_openssl,      /* -66  MiamiOpenSSL */
    (APTR)_mi_closessl,     /* -72  MiamiCloseSSL */
    (APTR)_mi_ipv6,         /* -78  MiamiSupportsIPV6 */
    (APTR)_mi_getres,       /* -84  MiamiGetResOptions */
    (APTR)_mi_setres,       /* -90  MiamiSetResOptions */
    (APTR)_mi_getres,       /* -96  MiamiResGetOptions */
    (APTR)_mi_setres,       /* -102 MiamiResSetOptions */
    (APTR)_mi_hwlen,        /* -108 MiamiGetHardwareLen */
    (APTR)_mi_udpports,     /* -114 MiamiGetUDPPorts */
    (APTR)_mi_tcpports,     /* -120 MiamiGetTCPPorts */
    (APTR)_mi_getip,        /* -126 MiamiGetIPAddr */
    (APTR)_mi_getmask,      /* -132 MiamiGetNetMask */
    (APTR)_mi_getgw,        /* -138 MiamiGetGateway */
    (APTR)_mi_getmac,       /* -144 MiamiGetMACAddr */
    (APTR)_mi_getdns,       /* -150 MiamiGetDNS */
    (APTR)_mi_traffic,      /* -156 MiamiGetTraffic */
    (APTR)_mi_disdns,       /* -162 MiamiDisallowDNS */
    (APTR)_mi_ver,          /* -168 MiamiGetVersion */
    (APTR)0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG_EX(miami, "miami.library", "miami 13.5 (AmI x64 Roadshow/MiamiDX compat)", 13, sizeof(struct MiamiLibBase))
