#ifdef K68_NET_HOST_TEST
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <strings.h>
#include "k68_net.h"

#define k68_memset   memset
#define k68_memcpy   memcpy
#define k68_memmove  memmove
#define k68_memcmp   memcmp
#define k68_strlen   strlen
#define k68_strcmp   strcmp
#define k68_stricmp  strcasecmp
#define k68_strncpy  strncpy
#define k68_malloc   malloc
#define k68_free     free
#define k68_snprintf snprintf
#define kcon_printf  printf
#else
#include "k68_kernel.h"
#include "k68_net.h"
#endif

/* Clean-room Roadshow v4 / AmiTCP 4.3 / MiamiDX bsdsocket.library extensions.
 * Pure C11 freestanding (zero __attribute__, zero VLAs, zero 64-bit div/mod). */

#define RS_MAX_HANDOFF     32
#define RS_MAX_IFACES      8
#define RS_MAX_ROUTES      32
#define RS_MAX_DNS         8
#define RS_MAX_BPF         16
#define RS_BPF_RING_SZ     8192U
#define RS_MAX_MON_HOOKS   16
#define RS_MAX_RS_DATA     16
#define RS_MAX_IPF         8
#define RS_MBUF_DATA_SZ    224U
#define RS_SOCK_MAX        64

#define RS_IP4(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))

/* SocketBaseTagList encoding (official Roadshow bsdsocket.h) */
#define RS_TAG_USER        0x80000000U
#define RS_SBTF_REF        0x00008000U
#define RS_SBTF_SET        0x00000001U

/* SBTC codes */
#define RS_SBTC_BREAKMASK              1U
#define RS_SBTC_SIGIOMASK              2U
#define RS_SBTC_SIGURGMASK             3U
#define RS_SBTC_SIGEVENTMASK           4U
#define RS_SBTC_ERRNO                  6U
#define RS_SBTC_HERRNO                 7U
#define RS_SBTC_DTABLESIZE             8U
#define RS_SBTC_FDCALLBACK             9U
#define RS_SBTC_LOGSTAT               10U
#define RS_SBTC_LOGTAGPTR             11U
#define RS_SBTC_LOGFACILITY           12U
#define RS_SBTC_LOGMASK               13U
#define RS_SBTC_ERRNOSTRPTR           14U
#define RS_SBTC_HERRNOSTRPTR          15U
#define RS_SBTC_IOERRNOSTRPTR         16U
#define RS_SBTC_S2ERRNOSTRPTR         17U
#define RS_SBTC_S2WERRNOSTRPTR        18U
#define RS_SBTC_ERRNOBYTEPTR          21U
#define RS_SBTC_ERRNOWORDPTR          22U
#define RS_SBTC_ERRNOLONGPTR          24U
#define RS_SBTC_HERRNOLONGPTR         25U
#define RS_SBTC_RELEASESTRPTR         29U
#define RS_SBTC_NUM_PF_CHANNELS       40U
#define RS_SBTC_HAVE_ROUTING_API      41U
#define RS_SBTC_UDP_CHECKSUM          42U
#define RS_SBTC_IP_FORWARDING         43U
#define RS_SBTC_IP_DEFAULT_TTL        44U
#define RS_SBTC_ICMP_MASK_REPLY       45U
#define RS_SBTC_ICMP_SEND_REDIRECTS   46U
#define RS_SBTC_HAVE_INTERFACE_API    47U
#define RS_SBTC_ICMP_PROCESS_ECHO     48U
#define RS_SBTC_ICMP_PROCESS_TSTAMP   49U
#define RS_SBTC_HAVE_MONITORING_API   50U
#define RS_SBTC_CAN_SHARE_LIB_BASES   51U
#define RS_SBTC_LOG_FILE_NAME         52U
#define RS_SBTC_HAVE_STATUS_API       53U
#define RS_SBTC_HAVE_DNS_API          54U
#define RS_SBTC_LOG_HOOK              55U
#define RS_SBTC_SYSTEM_STATUS         56U
#define RS_SBTC_SIG_ADDR_CHG_MASK     57U
#define RS_SBTC_IPF_API_VERSION       58U
#define RS_SBTC_HAVE_LOCAL_DB_API     59U
#define RS_SBTC_HAVE_ADDR_CONV_API    60U
#define RS_SBTC_HAVE_KMEM_API         61U
#define RS_SBTC_IP_FILTER_HOOK        62U
#define RS_SBTC_HAVE_SERVER_API       63U
#define RS_SBTC_GET_BYTES_RECEIVED    64U
#define RS_SBTC_GET_BYTES_SENT        65U
#define RS_SBTC_IDN_CHARSET           66U
#define RS_SBTC_HAVE_RSDATA_API       67U
#define RS_SBTC_ERROR_HOOK            68U
#define RS_SBTC_HAVE_GETHOSTADDR_R    69U

/* Roadshow RTA_* route tags */
#define RS_RTA_BASE            (RS_TAG_USER + 1600U)
#define RS_RTA_Destination     (RS_RTA_BASE + 1U)
#define RS_RTA_Gateway         (RS_RTA_BASE + 2U)
#define RS_RTA_DefaultGateway  (RS_RTA_BASE + 3U)
#define RS_RTA_DestinationHost (RS_RTA_BASE + 4U)
#define RS_RTA_DestinationNet  (RS_RTA_BASE + 5U)
#define RS_RTA_NetMask         (RS_RTA_BASE + 6U)

/* Roadshow IFC_* configure interface tags */
#define RS_IFC_BASE             (RS_TAG_USER + 1800U)
#define RS_IFC_Address          (RS_IFC_BASE + 1U)
#define RS_IFC_NetMask          (RS_IFC_BASE + 2U)
#define RS_IFC_DestinationAddr  (RS_IFC_BASE + 3U)
#define RS_IFC_BroadcastAddr    (RS_IFC_BASE + 4U)
#define RS_IFC_Metric           (RS_IFC_BASE + 5U)
#define RS_IFC_State            (RS_IFC_BASE + 8U)

/* Roadshow IFQ_* query interface tags */
#define RS_IFQ_BASE             (RS_TAG_USER + 1900U)
#define RS_IFQ_DeviceName       (RS_IFQ_BASE + 1U)
#define RS_IFQ_DeviceUnit       (RS_IFQ_BASE + 2U)
#define RS_IFQ_HardwareAddrSize (RS_IFQ_BASE + 3U)
#define RS_IFQ_HardwareAddress  (RS_IFQ_BASE + 4U)
#define RS_IFQ_MTU              (RS_IFQ_BASE + 5U)
#define RS_IFQ_BPS              (RS_IFQ_BASE + 6U)
#define RS_IFQ_HardwareType     (RS_IFQ_BASE + 7U)
#define RS_IFQ_PacketsReceived  (RS_IFQ_BASE + 8U)
#define RS_IFQ_PacketsSent      (RS_IFQ_BASE + 9U)
#define RS_IFQ_BadData          (RS_IFQ_BASE + 10U)
#define RS_IFQ_Overruns         (RS_IFQ_BASE + 11U)
#define RS_IFQ_UnknownTypes     (RS_IFQ_BASE + 12U)
#define RS_IFQ_LastStart        (RS_IFQ_BASE + 13U)
#define RS_IFQ_Address          (RS_IFQ_BASE + 14U)
#define RS_IFQ_DestinationAddr  (RS_IFQ_BASE + 15U)
#define RS_IFQ_BroadcastAddr    (RS_IFQ_BASE + 16U)
#define RS_IFQ_NetMask          (RS_IFQ_BASE + 17U)
#define RS_IFQ_Metric           (RS_IFQ_BASE + 18U)
#define RS_IFQ_State            (RS_IFQ_BASE + 19U)
#define RS_IFQ_AddressBindType  (RS_IFQ_BASE + 20U)
#define RS_IFQ_LeaseExpires     (RS_IFQ_BASE + 21U)
#define RS_IFQ_PrimaryDNS       (RS_IFQ_BASE + 22U)
#define RS_IFQ_SecondaryDNS     (RS_IFQ_BASE + 23U)
#define RS_IFQ_GetBytesIn       (RS_IFQ_BASE + 28U)
#define RS_IFQ_GetBytesOut      (RS_IFQ_BASE + 29U)
#define RS_IFQ_HardwareMTU      (RS_IFQ_BASE + 34U)

/* Interface states (bsdsocket.h) */
#define RS_SM_Offline  0U
#define RS_SM_Online   1U
#define RS_SM_Down     2U
#define RS_SM_Up       3U

/* NETSTATUS_* types */
#define RS_NETSTATUS_icmp  0
#define RS_NETSTATUS_igmp  1
#define RS_NETSTATUS_ip    2
#define RS_NETSTATUS_mb    3
#define RS_NETSTATUS_mrt   4
#define RS_NETSTATUS_rt    5
#define RS_NETSTATUS_tcp   6
#define RS_NETSTATUS_udp   7

/* BPF ioctls (BSD/Roadshow values) */
#define RS_BIOCGBLEN      0x40044266U
#define RS_BIOCSBLEN      0xC0044266U
#define RS_BIOCSETF       0x80084267U
#define RS_BIOCFLUSH      0x20004268U
#define RS_BIOCPROMISC    0x20004269U
#define RS_BIOCGDLT       0x4004426AU
#define RS_BIOCGETIF      0x4020426BU
#define RS_BIOCSETIF      0x8020426CU
#define RS_BIOCSRTIMEOUT  0x8008426DU
#define RS_BIOCGRTIMEOUT  0x4008426EU
#define RS_BIOCGSTATS     0x4008426FU
#define RS_BIOCIMMEDIATE  0x80044270U

/* Common socket ioctl SIOCGIF* values (BSD/AmiTCP/Roadshow) */
#define RS_SIOCGIFADDR     0xC0206921U
#define RS_SIOCGIFBRDADDR  0xC0206923U
#define RS_SIOCGIFFLAGS    0xC0206911U
#define RS_SIOCGIFNETMASK  0xC0206925U
#define RS_SIOCGIFMTU      0xC0206933U
#define RS_SIOCGIFCONF     0xC0086924U
#define RS_SIOCGIFDSTADDR  0xC0206922U

/* Native Exec-compatible List/Node (byte-exact on 32-bit m68k) */
typedef struct rs_node {
    struct rs_node *ln_Succ;
    struct rs_node *ln_Pred;
    uint8_t         ln_Type;
    int8_t          ln_Pri;
    char           *ln_Name;
} rs_node_t;

typedef struct rs_list {
    rs_node_t *lh_Head;
    rs_node_t *lh_Tail;
    rs_node_t *lh_TailPred;
    uint8_t    lh_Type;
    uint8_t    l_pad;
} rs_list_t;

typedef struct {
    rs_node_t node;
    char      name[64];
} rs_str_node_t;

static void rs_list_init(rs_list_t *l) {
    l->lh_Head = (rs_node_t *)&l->lh_Tail;
    l->lh_Tail = NULL;
    l->lh_TailPred = (rs_node_t *)&l->lh_Head;
    l->lh_Type = 0;
    l->l_pad = 0;
}

static void rs_list_add_tail(rs_list_t *l, rs_node_t *n) {
    rs_node_t *pred = l->lh_TailPred;
    n->ln_Succ = (rs_node_t *)&l->lh_Tail;
    n->ln_Pred = pred;
    pred->ln_Succ = n;
    l->lh_TailPred = n;
}

static void rs_free_str_list(rs_list_t *l) {
    if (!l) return;
    rs_node_t *cur = l->lh_Head;
    while (cur && cur->ln_Succ) {
        rs_node_t *nx = cur->ln_Succ;
        k68_free(cur);
        cur = nx;
    }
    k68_free(l);
}

/* Native AmigaOS / BSD database structs (byte-exact on m68k 32-bit) */
typedef struct {
    const char  *h_name;
    const char **h_aliases;
    int32_t      h_addrtype;
    int32_t      h_length;
    uint8_t    **h_addr_list;
} rs_hostent_t;

typedef struct {
    const char  *n_name;
    const char **n_aliases;
    int32_t      n_addrtype;
    uint32_t     n_net;
} rs_netent_t;

typedef struct {
    const char  *s_name;
    const char **s_aliases;
    int32_t      s_port;
    const char  *s_proto;
} rs_servent_t;

typedef struct {
    const char  *p_name;
    const char **p_aliases;
    int32_t      p_proto;
} rs_protoent_t;

typedef struct rs_addrinfo {
    int32_t             ai_flags;
    int32_t             ai_family;
    int32_t             ai_socktype;
    int32_t             ai_protocol;
    uint32_t            ai_addrlen;
    char               *ai_canonname;
    void               *ai_addr;
    struct rs_addrinfo *ai_next;
} rs_addrinfo_t;

typedef struct {
    uint8_t  sin_len;
    uint8_t  sin_family;
    uint16_t sin_port;
    uint32_t sin_addr;
    uint8_t  sin_zero[8];
} rs_sa_in_t;

typedef struct {
    void    *iov_base;
    uint32_t iov_len;
} rs_iovec_t;

typedef struct {
    void       *msg_name;
    uint32_t    msg_namelen;
    rs_iovec_t *msg_iov;
    int32_t     msg_iovlen;
    void       *msg_control;
    uint32_t    msg_controllen;
    int32_t     msg_flags;
} rs_msghdr_t;

typedef struct rs_mbuf {
    struct rs_mbuf *m_next;
    struct rs_mbuf *m_nextpkt;
    uint8_t        *m_data;
    int32_t         m_len;
    int16_t         m_type;
    uint16_t        m_flags;
    int32_t         pkthdr_len;
    uint8_t         storage[RS_MBUF_DATA_SZ];
} rs_mbuf_t;

/* Built-in standard IANA tables */
typedef struct { const char *name; uint16_t port; const char *proto; } rs_svc_def_t;
static const rs_svc_def_t g_svc_tab[] = {
    { "echo",     7,    "tcp" }, { "echo",     7,    "udp" },
    { "ftp-data", 20,   "tcp" }, { "ftp",      21,   "tcp" },
    { "ssh",      22,   "tcp" }, { "telnet",   23,   "tcp" },
    { "smtp",     25,   "tcp" }, { "time",     37,   "tcp" },
    { "domain",   53,   "udp" }, { "domain",   53,   "tcp" },
    { "bootps",   67,   "udp" }, { "bootpc",   68,   "udp" },
    { "tftp",     69,   "udp" }, { "gopher",   70,   "tcp" },
    { "finger",   79,   "tcp" }, { "http",     80,   "tcp" },
    { "www",      80,   "tcp" }, { "pop3",     110,  "tcp" },
    { "nntp",     119,  "tcp" }, { "ntp",      123,  "udp" },
    { "imap",     143,  "tcp" }, { "snmp",     161,  "udp" },
    { "ldap",     389,  "tcp" }, { "https",    443,  "tcp" },
    { "smtps",    465,  "tcp" }, { "syslog",   514,  "udp" },
    { "ldaps",    636,  "tcp" }, { "imaps",    993,  "tcp" },
    { "pop3s",    995,  "tcp" }, { "socks",    1080, "tcp" },
    { "irc",      6667, "tcp" }, { "ircs",     6697, "tcp" },
    { "http-alt", 8080, "tcp" }, { "https-alt",8443, "tcp" },
};
#define RS_SVC_COUNT ((int)(sizeof(g_svc_tab) / sizeof(g_svc_tab[0])))

typedef struct { const char *name; int32_t proto; } rs_proto_def_t;
static const rs_proto_def_t g_proto_tab[] = {
    { "ip",   0   },
    { "icmp", 1   },
    { "igmp", 2   },
    { "tcp",  6   },
    { "udp",  17  },
    { "ipv6", 41  },
    { "raw",  255 },
};
#define RS_PROTO_COUNT ((int)(sizeof(g_proto_tab) / sizeof(g_proto_tab[0])))

typedef struct { const char *name; uint32_t net; } rs_net_def_t;
static const rs_net_def_t g_net_tab[] = {
    { "loopback", RS_IP4(127, 0, 0, 0) },
    { "localnet", RS_IP4(10, 0, 2, 0)  },
};
#define RS_NET_COUNT ((int)(sizeof(g_net_tab) / sizeof(g_net_tab[0])))

/* Persistent Roadshow/AmiTCP state */
typedef struct {
    bool     used;
    int32_t  id;
    int32_t  sock;
    int32_t  domain;
    int32_t  type;
    int32_t  proto;
} rs_handoff_t;

typedef struct {
    bool     used;
    char     name[32];
    char     dev_name[64];
    int32_t  unit;
    uint32_t ip_be;
    uint32_t mask_be;
    uint32_t dst_be;
    uint32_t brd_be;
    uint32_t mtu;
    uint32_t bps;
    uint32_t hw_type;
    uint8_t  mac[6];
    int32_t  metric;
    uint32_t state;
} rs_iface_t;

typedef struct {
    bool     used;
    uint32_t dst_be;
    uint32_t mask_be;
    uint32_t gw_be;
    uint32_t flags;
    char     ifname[32];
} rs_route_t;

typedef struct {
    bool     open;
    bool     promisc;
    bool     immediate;
    char     ifname[32];
    uint32_t notify_mask;
    uint32_t intr_mask;
    uint32_t recv_count;
    uint32_t drop_count;
    uint32_t buflen;
    uint32_t r_pos;
    uint32_t w_pos;
    uint32_t count;
    uint8_t *ring;
} rs_bpf_t;

typedef struct {
    bool     used;
    int32_t  type;
    void    *hook;
} rs_mon_hook_t;

typedef struct {
    bool     used;
    char     name[32];
    uint32_t len;
    uint8_t  data[128];
} rs_data_ent_t;

static bool          g_ext_inited = false;
static rs_handoff_t  g_handoff[RS_MAX_HANDOFF];
static rs_iface_t    g_ifaces[RS_MAX_IFACES];
static rs_route_t    g_routes[RS_MAX_ROUTES];
static char          g_dns_list[RS_MAX_DNS][32];
static int           g_dns_count = 0;
static char          g_domain[64] = "localdomain";
static rs_bpf_t      g_bpf[RS_MAX_BPF];
static bool          g_ipf_open[RS_MAX_IPF];
static uint32_t      g_ipf_mask[RS_MAX_IPF];
static rs_mon_hook_t g_mon_hooks[RS_MAX_MON_HOOKS];
static rs_data_ent_t g_rs_data[RS_MAX_RS_DATA];

static int32_t       g_h_errno = 0;
static int32_t      *g_h_errno_ptr = NULL;
static uint32_t      g_sig_event_mask = 0;
static uint32_t      g_sig_addr_chg_mask = 0;
static uint32_t      g_log_stat = 0;
static uint32_t      g_log_facility = 0;
static uint32_t      g_log_mask = 0xFFU;
static const char   *g_log_tag = "bsdsocket";
static uint32_t      g_udp_checksum = 1;
static uint32_t      g_ip_forwarding = 0;
static uint32_t      g_ip_default_ttl = 64;
static uint32_t      g_icmp_mask_reply = 0;
static uint32_t      g_icmp_redirects = 0;
static uint32_t      g_icmp_echo = 1;
static uint32_t      g_icmp_tstamp = 0;
static uint32_t      g_can_share_base = 1;
static void         *g_log_hook = NULL;
static void         *g_ipf_hook = NULL;
static void         *g_err_hook = NULL;
static void         *g_fd_callback = NULL;
static const char   *g_log_file = "";
static char          g_idn_charset[32] = "ISO-8859-1";
static int           g_next_unique_id = 1000;

/* Iterators */
static int g_svc_iter = 0;
static int g_proto_iter = 0;
static int g_net_iter = 0;

/* Static DB return records */
static rs_servent_t   g_servent;
static const char    *g_empty_aliases[1] = { NULL };
static rs_protoent_t  g_protoent;
static rs_netent_t    g_netent;
static rs_hostent_t   g_hostent_r_tmp;
static uint8_t        g_hostent_ip[4];
static uint8_t       *g_hostent_alist[2];
static char           g_hostent_name[64];
static char           g_ntop_buf[64];
static char           g_syslog_buf[256];

static uint16_t rs_rd16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t rs_rd32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static void rs_wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void rs_wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}

static void rs_copy_str(char *dst, const char *src, size_t cap) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t i = 0;
    while (i + 1 < cap && src[i]) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static void rs_sync_primary_iface(void) {
    k68_net_info_t ni;
    net_get_info(&ni);
    rs_iface_t *e = &g_ifaces[0];
    if (!e->used) return;
    if (ni.ip_be != 0U) {
        e->ip_be = ni.ip_be;
        e->mask_be = ni.mask_be ? ni.mask_be : RS_IP4(255, 255, 255, 0);
        e->brd_be = (e->ip_be & e->mask_be) | (~e->mask_be);
        e->state = RS_SM_Online;
    }
    if (ni.mac[0] || ni.mac[1] || ni.mac[2] || ni.mac[3] || ni.mac[4] || ni.mac[5]) {
        k68_memcpy(e->mac, ni.mac, 6);
    }
}

void bsd_ext_init(void) {
    k68_memset(g_handoff, 0, sizeof(g_handoff));
    k68_memset(g_ifaces, 0, sizeof(g_ifaces));
    k68_memset(g_routes, 0, sizeof(g_routes));
    for (int i = 0; i < RS_MAX_BPF; i++) {
        if (g_bpf[i].ring) { k68_free(g_bpf[i].ring); }
    }
    k68_memset(g_bpf, 0, sizeof(g_bpf));
    k68_memset(g_ipf_open, 0, sizeof(g_ipf_open));
    k68_memset(g_ipf_mask, 0, sizeof(g_ipf_mask));
    k68_memset(g_mon_hooks, 0, sizeof(g_mon_hooks));
    k68_memset(g_rs_data, 0, sizeof(g_rs_data));

    /* Seed eth0 */
    g_ifaces[0].used = true;
    rs_copy_str(g_ifaces[0].name, "eth0", sizeof(g_ifaces[0].name));
    rs_copy_str(g_ifaces[0].dev_name, "Networks/e1000e.device", sizeof(g_ifaces[0].dev_name));
    g_ifaces[0].unit = 0;
    g_ifaces[0].ip_be = RS_IP4(10, 0, 2, 15);
    g_ifaces[0].mask_be = RS_IP4(255, 255, 255, 0);
    g_ifaces[0].brd_be = RS_IP4(10, 0, 2, 255);
    g_ifaces[0].mtu = 1500U;
    g_ifaces[0].bps = 1000000000U;
    g_ifaces[0].hw_type = 1U; /* S2WireType_Ethernet */
    g_ifaces[0].mac[0] = 0x52; g_ifaces[0].mac[1] = 0x54; g_ifaces[0].mac[2] = 0x00;
    g_ifaces[0].mac[3] = 0x12; g_ifaces[0].mac[4] = 0x34; g_ifaces[0].mac[5] = 0x56;
    g_ifaces[0].state = RS_SM_Online;

    /* Seed lo0 */
    g_ifaces[1].used = true;
    rs_copy_str(g_ifaces[1].name, "lo0", sizeof(g_ifaces[1].name));
    rs_copy_str(g_ifaces[1].dev_name, "loopback.device", sizeof(g_ifaces[1].dev_name));
    g_ifaces[1].unit = 0;
    g_ifaces[1].ip_be = RS_IP4(127, 0, 0, 1);
    g_ifaces[1].mask_be = RS_IP4(255, 0, 0, 0);
    g_ifaces[1].brd_be = RS_IP4(127, 255, 255, 255);
    g_ifaces[1].mtu = 16384U;
    g_ifaces[1].bps = 0U;
    g_ifaces[1].hw_type = 0U;
    g_ifaces[1].state = RS_SM_Online;

    /* Seed routes: default, LAN, loopback */
    g_routes[0].used = true;
    g_routes[0].dst_be = 0U;
    g_routes[0].mask_be = 0U;
    g_routes[0].gw_be = RS_IP4(10, 0, 2, 2);
    g_routes[0].flags = 0x3U; /* RTF_UP | RTF_GATEWAY */
    rs_copy_str(g_routes[0].ifname, "eth0", sizeof(g_routes[0].ifname));

    g_routes[1].used = true;
    g_routes[1].dst_be = RS_IP4(10, 0, 2, 0);
    g_routes[1].mask_be = RS_IP4(255, 255, 255, 0);
    g_routes[1].gw_be = 0U;
    g_routes[1].flags = 0x1U; /* RTF_UP */
    rs_copy_str(g_routes[1].ifname, "eth0", sizeof(g_routes[1].ifname));

    g_routes[2].used = true;
    g_routes[2].dst_be = RS_IP4(127, 0, 0, 0);
    g_routes[2].mask_be = RS_IP4(255, 0, 0, 0);
    g_routes[2].gw_be = RS_IP4(127, 0, 0, 1);
    g_routes[2].flags = 0x1U;
    rs_copy_str(g_routes[2].ifname, "lo0", sizeof(g_routes[2].ifname));

    /* Seed DNS */
    rs_copy_str(g_dns_list[0], "10.0.2.3", sizeof(g_dns_list[0]));
    rs_copy_str(g_dns_list[1], "8.8.8.8", sizeof(g_dns_list[1]));
    g_dns_count = 2;

    rs_copy_str(g_domain, "localdomain", sizeof(g_domain));
    g_ext_inited = true;
}

static void rs_ensure_init(void) {
    if (!g_ext_inited) bsd_ext_init();
}

static rs_iface_t *rs_find_iface(const char *name) {
    rs_ensure_init();
    rs_sync_primary_iface();
    if (!name || !name[0]) return NULL;
    for (int i = 0; i < RS_MAX_IFACES; i++) {
        if (g_ifaces[i].used && k68_stricmp(g_ifaces[i].name, name) == 0) {
            return &g_ifaces[i];
        }
    }
    return NULL;
}

static const char *rs_errno_str(int e) {
    switch (e) {
        case 0:   return "No error";
        case 1:   return "Operation not permitted";
        case 2:   return "No such file or directory";
        case 5:   return "Input/output error";
        case 9:   return "Bad file descriptor";
        case 11:  return "Resource temporarily unavailable";
        case 12:  return "Cannot allocate memory";
        case 13:  return "Permission denied";
        case 14:  return "Bad address";
        case 22:  return "Invalid argument";
        case 24:  return "Too many open files";
        case 35:  return "Operation would block";
        case 94:  return "Socket type not supported";
        case 95:  return "Operation not supported";
        case 97:  return "Address family not supported";
        case 98:  return "Address already in use";
        case 101: return "Network is unreachable";
        case 104: return "Connection reset by peer";
        case 107: return "Transport endpoint is not connected";
        case 110: return "Connection timed out";
        case 111: return "Connection refused";
        case 114: return "Operation already in progress";
        case 115: return "Operation now in progress";
        default:  return "Socket error";
    }
}

static const char *rs_herrno_str(int e) {
    switch (e) {
        case 0:  return "Resolver Error 0 (no error)";
        case 1:  return "Unknown host";
        case 2:  return "Host name lookup failure";
        case 3:  return "Unknown server error";
        case 4:  return "No address associated with name";
        default: return "Resolver error";
    }
}

/* ==================== SocketBaseTagList ==================== */
int bsd_ext_socket_base_tag_list(void *tags) {
    rs_ensure_init();
    uint32_t *t = (uint32_t *)tags;
    int hops = 0;
    uint32_t intm = 0, iom = 0, urgm = 0;
    bsd_int_get_sig_masks(&intm, &iom, &urgm);

    while (t && hops++ < 256) {
        uint32_t tag = t[0];
        uint32_t data = t[1];
        if (tag == 0U) break;                /* TAG_DONE */
        if (tag == 1U) { t += 2; continue; } /* TAG_IGNORE */
        if (tag == 2U) { t = (uint32_t *)(uintptr_t)data; continue; } /* TAG_MORE */
        if (tag == 3U) { t += 2U * (1U + data); continue; } /* TAG_SKIP */

        bool is_ref = ((tag & RS_SBTF_REF) != 0U);
        bool is_set = ((tag & RS_SBTF_SET) != 0U);
        uint32_t code = (tag >> 1) & 0x3FFFU;

        uint32_t inval = 0;
        if (is_set) {
            inval = is_ref ? (data ? *(const uint32_t *)(uintptr_t)data : 0U) : data;
        }
        uint32_t outval = 0;
        bool handled = true;
        uint32_t rxb = 0, txb = 0, rxp = 0, txp = 0;
        bsd_int_get_counts(&rxb, &txb, &rxp, &txp);

        switch (code) {
            case RS_SBTC_BREAKMASK:
                if (is_set) { intm = inval; bsd_int_set_sig_masks(intm, iom, urgm); }
                else outval = intm;
                break;
            case RS_SBTC_SIGIOMASK:
                if (is_set) { iom = inval; bsd_int_set_sig_masks(intm, iom, urgm); }
                else outval = iom;
                break;
            case RS_SBTC_SIGURGMASK:
                if (is_set) { urgm = inval; bsd_int_set_sig_masks(intm, iom, urgm); }
                else outval = urgm;
                break;
            case RS_SBTC_SIGEVENTMASK:
                if (is_set) g_sig_event_mask = inval;
                else outval = g_sig_event_mask;
                break;
            case RS_SBTC_ERRNO:
                if (is_set) bsd_int_set_errno((int)inval);
                else outval = (uint32_t)bsd_errno();
                break;
            case RS_SBTC_HERRNO:
                if (is_set) {
                    g_h_errno = (int32_t)inval;
                    if (g_h_errno_ptr) *g_h_errno_ptr = g_h_errno;
                } else outval = (uint32_t)g_h_errno;
                break;
            case RS_SBTC_DTABLESIZE:
                if (!is_set) outval = (uint32_t)bsd_getdtablesize();
                break;
            case RS_SBTC_FDCALLBACK:
                if (is_set) g_fd_callback = (void *)(uintptr_t)inval;
                else outval = (uint32_t)(uintptr_t)g_fd_callback;
                break;
            case RS_SBTC_LOGSTAT:
                if (is_set) g_log_stat = inval; else outval = g_log_stat;
                break;
            case RS_SBTC_LOGTAGPTR:
                if (is_set) g_log_tag = (const char *)(uintptr_t)inval;
                else outval = (uint32_t)(uintptr_t)g_log_tag;
                break;
            case RS_SBTC_LOGFACILITY:
                if (is_set) g_log_facility = inval; else outval = g_log_facility;
                break;
            case RS_SBTC_LOGMASK:
                if (is_set) g_log_mask = inval; else outval = g_log_mask;
                break;
            case RS_SBTC_ERRNOSTRPTR:
                if (!is_set) {
                    int ev = is_ref && data ? *(int *)(uintptr_t)data : (int)data;
                    if (ev == 0) ev = bsd_errno();
                    outval = (uint32_t)(uintptr_t)rs_errno_str(ev);
                }
                break;
            case RS_SBTC_HERRNOSTRPTR:
                if (!is_set) {
                    int hv = is_ref && data ? *(int *)(uintptr_t)data : (int)data;
                    outval = (uint32_t)(uintptr_t)rs_herrno_str(hv);
                }
                break;
            case RS_SBTC_IOERRNOSTRPTR:
                if (!is_set) outval = (uint32_t)(uintptr_t)"AmigaDOS I/O error";
                break;
            case RS_SBTC_S2ERRNOSTRPTR:
                if (!is_set) outval = (uint32_t)(uintptr_t)"SANA-II error";
                break;
            case RS_SBTC_S2WERRNOSTRPTR:
                if (!is_set) outval = (uint32_t)(uintptr_t)"SANA-II wire error";
                break;
            case RS_SBTC_ERRNOBYTEPTR:
                if (is_set) bsd_set_errno_ptr((int *)(uintptr_t)inval, 1);
                else outval = (uint32_t)(uintptr_t)bsd_int_get_errno_ptr();
                break;
            case RS_SBTC_ERRNOWORDPTR:
                if (is_set) bsd_set_errno_ptr((int *)(uintptr_t)inval, 2);
                else outval = (uint32_t)(uintptr_t)bsd_int_get_errno_ptr();
                break;
            case RS_SBTC_ERRNOLONGPTR:
                if (is_set) bsd_set_errno_ptr((int *)(uintptr_t)inval, 4);
                else outval = (uint32_t)(uintptr_t)bsd_int_get_errno_ptr();
                break;
            case RS_SBTC_HERRNOLONGPTR:
                if (is_set) {
                    g_h_errno_ptr = (int32_t *)(uintptr_t)inval;
                    if (g_h_errno_ptr) *g_h_errno_ptr = g_h_errno;
                } else outval = (uint32_t)(uintptr_t)g_h_errno_ptr;
                break;
            case RS_SBTC_RELEASESTRPTR:
                if (!is_set) outval = (uint32_t)(uintptr_t)"Roadshow 4.307 (AmI x64 AmiTCP/Miami compat)";
                break;
            case RS_SBTC_NUM_PF_CHANNELS:
                if (!is_set) outval = RS_MAX_BPF;
                break;
            case RS_SBTC_HAVE_ROUTING_API:
            case RS_SBTC_HAVE_INTERFACE_API:
            case RS_SBTC_HAVE_MONITORING_API:
            case RS_SBTC_HAVE_STATUS_API:
            case RS_SBTC_HAVE_DNS_API:
            case RS_SBTC_HAVE_LOCAL_DB_API:
            case RS_SBTC_HAVE_ADDR_CONV_API:
            case RS_SBTC_HAVE_KMEM_API:
            case RS_SBTC_HAVE_SERVER_API:
            case RS_SBTC_HAVE_RSDATA_API:
            case RS_SBTC_HAVE_GETHOSTADDR_R:
                if (!is_set) outval = 1U;
                break;
            case RS_SBTC_UDP_CHECKSUM:
                if (is_set) g_udp_checksum = inval; else outval = g_udp_checksum;
                break;
            case RS_SBTC_IP_FORWARDING:
                if (is_set) g_ip_forwarding = inval; else outval = g_ip_forwarding;
                break;
            case RS_SBTC_IP_DEFAULT_TTL:
                if (is_set) g_ip_default_ttl = inval ? inval : 64U; else outval = g_ip_default_ttl;
                break;
            case RS_SBTC_ICMP_MASK_REPLY:
                if (is_set) g_icmp_mask_reply = inval; else outval = g_icmp_mask_reply;
                break;
            case RS_SBTC_ICMP_SEND_REDIRECTS:
                if (is_set) g_icmp_redirects = inval; else outval = g_icmp_redirects;
                break;
            case RS_SBTC_ICMP_PROCESS_ECHO:
                if (is_set) g_icmp_echo = inval; else outval = g_icmp_echo;
                break;
            case RS_SBTC_ICMP_PROCESS_TSTAMP:
                if (is_set) g_icmp_tstamp = inval; else outval = g_icmp_tstamp;
                break;
            case RS_SBTC_CAN_SHARE_LIB_BASES:
                if (is_set) g_can_share_base = inval; else outval = g_can_share_base;
                break;
            case RS_SBTC_LOG_FILE_NAME:
                if (is_set) g_log_file = (const char *)(uintptr_t)inval;
                else outval = (uint32_t)(uintptr_t)g_log_file;
                break;
            case RS_SBTC_LOG_HOOK:
                if (is_set) g_log_hook = (void *)(uintptr_t)inval;
                else outval = (uint32_t)(uintptr_t)g_log_hook;
                break;
            case RS_SBTC_SYSTEM_STATUS:
                if (!is_set) outval = 0x01U; /* SBSYSSTATF_Interfaces */
                break;
            case RS_SBTC_SIG_ADDR_CHG_MASK:
                if (is_set) g_sig_addr_chg_mask = inval; else outval = g_sig_addr_chg_mask;
                break;
            case RS_SBTC_IPF_API_VERSION:
                if (!is_set) outval = 1U;
                break;
            case RS_SBTC_IP_FILTER_HOOK:
                if (is_set) g_ipf_hook = (void *)(uintptr_t)inval;
                else outval = (uint32_t)(uintptr_t)g_ipf_hook;
                break;
            case RS_SBTC_ERROR_HOOK:
                if (is_set) g_err_hook = (void *)(uintptr_t)inval;
                else outval = (uint32_t)(uintptr_t)g_err_hook;
                break;
            case RS_SBTC_GET_BYTES_RECEIVED:
                if (!is_set) outval = rxb;
                break;
            case RS_SBTC_GET_BYTES_SENT:
                if (!is_set) outval = txb;
                break;
            case RS_SBTC_IDN_CHARSET:
                if (is_set && inval) rs_copy_str(g_idn_charset, (const char *)(uintptr_t)inval, sizeof(g_idn_charset));
                else outval = (uint32_t)(uintptr_t)g_idn_charset;
                break;
            default:
                handled = false;
                break;
        }
        if (handled && !is_set) {
            if (is_ref) {
                if (data) *(uint32_t *)(uintptr_t)data = outval;
            } else {
                t[1] = outval;
            }
        }
        t += 2;
    }
    return 0;
}

/* ==================== Socket Handoff / Dup2 / Events / Scatter-Gather ==================== */
int bsd_release_socket(int sock, int id) {
    rs_ensure_init();
    if (!bsd_int_sock_is_used(sock)) { bsd_int_set_errno(9); return -1; }
    int slot = -1;
    for (int i = 0; i < RS_MAX_HANDOFF; i++) {
        if (!g_handoff[i].used) { slot = i; break; }
    }
    if (slot < 0) { bsd_int_set_errno(12); return -1; }
    int32_t assigned = (id == -1) ? g_next_unique_id++ : id;
    int type = 0, proto = 0;
    bsd_int_sock_get_meta(sock, &type, &proto, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    g_handoff[slot].used = true;
    g_handoff[slot].id = assigned;
    g_handoff[slot].sock = sock;
    g_handoff[slot].domain = K68_AF_INET;
    g_handoff[slot].type = type;
    g_handoff[slot].proto = proto;
    bsd_int_set_errno(0);
    return assigned;
}

int bsd_release_copy_of_socket(int sock, int id) {
    int dup = bsd_int_sock_dup(sock, -1);
    if (dup < 0) return -1;
    int rid = bsd_release_socket(dup, id);
    if (rid < 0) { bsd_int_sock_reset_slot(dup); return -1; }
    return rid;
}

int bsd_obtain_socket(int id, int domain, int type, int proto) {
    rs_ensure_init();
    (void)domain; (void)type; (void)proto;
    for (int i = 0; i < RS_MAX_HANDOFF; i++) {
        if (g_handoff[i].used && g_handoff[i].id == id) {
            int s = g_handoff[i].sock;
            g_handoff[i].used = false;
            bsd_int_set_errno(0);
            return s;
        }
    }
    bsd_int_set_errno(2);
    return -1;
}

int bsd_dup2_socket(int old_s, int new_s) {
    return bsd_int_sock_dup(old_s, new_s);
}

int bsd_get_socket_events(uint32_t *event_ptr) {
    for (int s = 0; s < RS_SOCK_MAX; s++) {
        if (!bsd_int_sock_is_used(s)) continue;
        int ev = bsd_poll_events(s);
        uint32_t mask = 0;
        if (ev & 0x01) mask |= 0x01U; /* FD_READ */
        if (ev & 0x04) mask |= 0x02U; /* FD_WRITE */
        if (ev & 0x10) mask |= 0x20U; /* FD_CLOSE */
        if (mask != 0U) {
            if (event_ptr) *event_ptr = mask;
            return s;
        }
    }
    if (event_ptr) *event_ptr = 0U;
    return -1;
}

int bsd_sendmsg(int sock, const void *msg_v, uint32_t flags) {
    if (!msg_v) { bsd_int_set_errno(14); return -1; }
    const rs_msghdr_t *m = (const rs_msghdr_t *)msg_v;
    if (!m->msg_iov || m->msg_iovlen <= 0) return 0;
    int total = 0;
    for (int32_t i = 0; i < m->msg_iovlen; i++) {
        if (!m->msg_iov[i].iov_base || m->msg_iov[i].iov_len == 0U) continue;
        int n = m->msg_name
            ? bsd_sendto(sock, m->msg_iov[i].iov_base, m->msg_iov[i].iov_len, flags, m->msg_name, m->msg_namelen)
            : bsd_send(sock, m->msg_iov[i].iov_base, m->msg_iov[i].iov_len, flags);
        if (n < 0) return (total > 0) ? total : -1;
        total += n;
    }
    return total;
}

int bsd_recvmsg(int sock, void *msg_v, uint32_t flags) {
    if (!msg_v) { bsd_int_set_errno(14); return -1; }
    rs_msghdr_t *m = (rs_msghdr_t *)msg_v;
    if (!m->msg_iov || m->msg_iovlen <= 0) return 0;
    int total = 0;
    for (int32_t i = 0; i < m->msg_iovlen; i++) {
        if (!m->msg_iov[i].iov_base || m->msg_iov[i].iov_len == 0U) continue;
        uint32_t fl = m->msg_namelen;
        int n = (i == 0 && m->msg_name)
            ? bsd_recvfrom(sock, m->msg_iov[i].iov_base, m->msg_iov[i].iov_len, flags, m->msg_name, &fl)
            : bsd_recv(sock, m->msg_iov[i].iov_base, m->msg_iov[i].iov_len, flags);
        if (i == 0 && m->msg_name) m->msg_namelen = fl;
        if (n < 0) return (total > 0) ? total : -1;
        total += n;
        if ((uint32_t)n < m->msg_iov[i].iov_len) break;
    }
    return total;
}

/* ==================== Address Conversion Helpers ==================== */
uint32_t bsd_inet_lnaof(uint32_t in_be) {
    if ((in_be & 0x80000000U) == 0U) return in_be & 0x00FFFFFFU;
    if ((in_be & 0xC0000000U) == 0x80000000U) return in_be & 0x0000FFFFU;
    return in_be & 0x000000FFU;
}

uint32_t bsd_inet_netof(uint32_t in_be) {
    if ((in_be & 0x80000000U) == 0U) return (in_be >> 24) & 0xFFU;
    if ((in_be & 0xC0000000U) == 0x80000000U) return (in_be >> 16) & 0xFFFFU;
    return (in_be >> 8) & 0xFFFFFFU;
}

uint32_t bsd_inet_makeaddr(uint32_t net, uint32_t host) {
    if (net < 128U) return (net << 24) | (host & 0x00FFFFFFU);
    if (net < 65536U) return (net << 16) | (host & 0x0000FFFFU);
    return (net << 8) | (host & 0x000000FFU);
}

uint32_t bsd_inet_network(const char *cp) {
    if (!cp || !*cp) return 0xFFFFFFFFU;
    uint32_t parts[4] = {0, 0, 0, 0};
    int n = 0;
    const char *p = cp;
    while (*p && n < 4) {
        if (*p < '0' || *p > '9') return 0xFFFFFFFFU;
        uint32_t v = 0;
        while (*p >= '0' && *p <= '9') {
            v = v * 10U + (uint32_t)(*p - '0');
            if (v > 255U) return 0xFFFFFFFFU;
            p++;
        }
        parts[n++] = v;
        if (*p == '.') { p++; continue; }
        if (*p == '\0') break;
        return 0xFFFFFFFFU;
    }
    if (n == 0) return 0xFFFFFFFFU;
    uint32_t out = 0;
    for (int i = 0; i < n; i++) out = (out << 8) | parts[i];
    return out;
}

int bsd_inet_aton(const char *cp, void *addr) {
    uint32_t ip = bsd_inet_addr(cp);
    if (ip == 0xFFFFFFFFU) {
        if (!cp || k68_strcmp(cp, "255.255.255.255") != 0) return 0;
    }
    if (addr) rs_wr32((uint8_t *)addr, ip);
    return 1;
}

int bsd_inet_pton(int af, const char *src, void *dst) {
    if (!src || !dst) return 0;
    if (af == K68_AF_INET) {
        return bsd_inet_aton(src, dst);
    }
    if (af == 10 || af == 24) { /* AF_INET6 */
        /* Minimal IPv6 parser supporting :: compression & hex groups */
        uint16_t words[8];
        k68_memset(words, 0, sizeof(words));
        int left[8], nl = 0, right[8], nr = 0;
        bool seen_dc = false;
        const char *p = src;
        if (p[0] == ':' && p[1] == ':') { seen_dc = true; p += 2; }
        while (*p) {
            uint32_t v = 0; int digits = 0;
            while (*p) {
                char c = *p;
                int d = -1;
                if (c >= '0' && c <= '9') d = c - '0';
                else if (c >= 'a' && c <= 'f') d = 10 + (c - 'a');
                else if (c >= 'A' && c <= 'F') d = 10 + (c - 'A');
                else break;
                v = (v << 4) | (uint32_t)d;
                if (++digits > 4) return 0;
                p++;
            }
            if (digits == 0) return 0;
            if (!seen_dc) { if (nl >= 8) return 0; left[nl++] = (int)v; }
            else { if (nr >= 8) return 0; right[nr++] = (int)v; }
            if (*p == '\0') break;
            if (*p == ':') {
                if (p[1] == ':') {
                    if (seen_dc) return 0;
                    seen_dc = true;
                    p += 2;
                    if (*p == '\0') break;
                } else p++;
            } else return 0;
        }
        if (!seen_dc && nl != 8) return 0;
        if (nl + nr > 8) return 0;
        for (int i = 0; i < nl; i++) words[i] = (uint16_t)left[i];
        for (int i = 0; i < nr; i++) words[8 - nr + i] = (uint16_t)right[i];
        uint8_t *o = (uint8_t *)dst;
        for (int i = 0; i < 8; i++) rs_wr16(o + i * 2, words[i]);
        return 1;
    }
    bsd_int_set_errno(97);
    return -1;
}

uintptr_t bsd_inet_ntop(int af, const void *src, char *dst, int size) {
    if (!src || !dst || size <= 0) return 0;
    if (af == K68_AF_INET) {
        const uint8_t *b = (const uint8_t *)src;
        int n = k68_snprintf(g_ntop_buf, sizeof(g_ntop_buf), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
        if (n < 0 || n + 1 > size) return 0;
        rs_copy_str(dst, g_ntop_buf, (size_t)size);
        return (uintptr_t)dst;
    }
    if (af == 10 || af == 24) {
        const uint8_t *b = (const uint8_t *)src;
        int n = k68_snprintf(g_ntop_buf, sizeof(g_ntop_buf), "%x:%x:%x:%x:%x:%x:%x:%x",
                             rs_rd16(b+0), rs_rd16(b+2), rs_rd16(b+4), rs_rd16(b+6),
                             rs_rd16(b+8), rs_rd16(b+10), rs_rd16(b+12), rs_rd16(b+14));
        if (n < 0 || n + 1 > size) return 0;
        rs_copy_str(dst, g_ntop_buf, (size_t)size);
        return (uintptr_t)dst;
    }
    bsd_int_set_errno(97);
    return 0;
}

int bsd_in_local_addr(uint32_t address_be) {
    rs_ensure_init();
    if ((address_be & RS_IP4(255, 0, 0, 0)) == RS_IP4(127, 0, 0, 0)) return 1;
    rs_sync_primary_iface();
    for (int i = 0; i < RS_MAX_IFACES; i++) {
        if (!g_ifaces[i].used || g_ifaces[i].mask_be == 0U) continue;
        if ((address_be & g_ifaces[i].mask_be) == (g_ifaces[i].ip_be & g_ifaces[i].mask_be)) {
            return 1;
        }
    }
    return 0;
}

int bsd_in_can_forward(uint32_t address_be) {
    if ((address_be & RS_IP4(255, 0, 0, 0)) == RS_IP4(127, 0, 0, 0)) return 0;
    if ((address_be & RS_IP4(240, 0, 0, 0)) == RS_IP4(224, 0, 0, 0)) return 0;
    if (address_be == 0U || address_be == 0xFFFFFFFFU) return 0;
    return 1;
}

/* ==================== DB Lookups & Iterators ==================== */
uintptr_t bsd_gethostbyaddr(const void *addr, int len, int type) {
    if (!addr || len != 4 || type != K68_AF_INET) { g_h_errno = 1; return 0; }
    uint32_t ip = rs_rd32((const uint8_t *)addr);
    if (ip == RS_IP4(127, 0, 0, 1)) rs_copy_str(g_hostent_name, "localhost", sizeof(g_hostent_name));
    else k68_snprintf(g_hostent_name, sizeof(g_hostent_name), "%u.%u.%u.%u",
                      (ip>>24)&255U, (ip>>16)&255U, (ip>>8)&255U, ip&255U);
    rs_wr32(g_hostent_ip, ip);
    g_hostent_alist[0] = g_hostent_ip;
    g_hostent_alist[1] = NULL;
    g_hostent_r_tmp.h_name = g_hostent_name;
    g_hostent_r_tmp.h_aliases = g_empty_aliases;
    g_hostent_r_tmp.h_addrtype = K68_AF_INET;
    g_hostent_r_tmp.h_length = 4;
    g_hostent_r_tmp.h_addr_list = g_hostent_alist;
    g_h_errno = 0;
    return (uintptr_t)&g_hostent_r_tmp;
}

uintptr_t bsd_gethostbyname_r(const char *name, void *hp_v, void *buf_v, uint32_t buflen, int *he) {
    if (!name || !hp_v || !buf_v || buflen < 128U) {
        if (he) *he = 2;
        return 0;
    }
    uint32_t ip = 0;
    if (net_dns_resolve(name, &ip) != 0) {
        if (he) *he = 1;
        return 0;
    }
    uint8_t *b = (uint8_t *)buf_v;
    rs_wr32(b + 0, ip);
    uint8_t **alist = (uint8_t **)(b + 8);
    alist[0] = b;
    alist[1] = NULL;
    char *nm = (char *)(b + 24);
    rs_copy_str(nm, name, buflen - 24U);
    rs_hostent_t *hp = (rs_hostent_t *)hp_v;
    hp->h_name = nm;
    hp->h_aliases = g_empty_aliases;
    hp->h_addrtype = K68_AF_INET;
    hp->h_length = 4;
    hp->h_addr_list = alist;
    if (he) *he = 0;
    return (uintptr_t)hp;
}

uintptr_t bsd_gethostbyaddr_r(const void *addr, int len, int type, void *hp_v, void *buf_v, uint32_t buflen, int *he) {
    if (!addr || len != 4 || type != K68_AF_INET || !hp_v || !buf_v || buflen < 128U) {
        if (he) *he = 1;
        return 0;
    }
    uint32_t ip = rs_rd32((const uint8_t *)addr);
    uint8_t *b = (uint8_t *)buf_v;
    rs_wr32(b + 0, ip);
    uint8_t **alist = (uint8_t **)(b + 8);
    alist[0] = b;
    alist[1] = NULL;
    char *nm = (char *)(b + 24);
    if (ip == RS_IP4(127, 0, 0, 1)) rs_copy_str(nm, "localhost", buflen - 24U);
    else k68_snprintf(nm, buflen - 24U, "%u.%u.%u.%u", (ip>>24)&255U, (ip>>16)&255U, (ip>>8)&255U, ip&255U);
    rs_hostent_t *hp = (rs_hostent_t *)hp_v;
    hp->h_name = nm;
    hp->h_aliases = g_empty_aliases;
    hp->h_addrtype = K68_AF_INET;
    hp->h_length = 4;
    hp->h_addr_list = alist;
    if (he) *he = 0;
    return (uintptr_t)hp;
}

uintptr_t bsd_getservbyname(const char *name, const char *proto) {
    if (!name) return 0;
    for (int i = 0; i < RS_SVC_COUNT; i++) {
        if (k68_stricmp(g_svc_tab[i].name, name) == 0 &&
            (!proto || k68_stricmp(g_svc_tab[i].proto, proto) == 0)) {
            g_servent.s_name = g_svc_tab[i].name;
            g_servent.s_aliases = g_empty_aliases;
            g_servent.s_port = (int32_t)g_svc_tab[i].port;
            g_servent.s_proto = g_svc_tab[i].proto;
            return (uintptr_t)&g_servent;
        }
    }
    return 0;
}

uintptr_t bsd_getservbyport(int port, const char *proto) {
    for (int i = 0; i < RS_SVC_COUNT; i++) {
        if ((int)g_svc_tab[i].port == port &&
            (!proto || k68_stricmp(g_svc_tab[i].proto, proto) == 0)) {
            g_servent.s_name = g_svc_tab[i].name;
            g_servent.s_aliases = g_empty_aliases;
            g_servent.s_port = (int32_t)g_svc_tab[i].port;
            g_servent.s_proto = g_svc_tab[i].proto;
            return (uintptr_t)&g_servent;
        }
    }
    return 0;
}

void bsd_setservent(int stay_open) { (void)stay_open; g_svc_iter = 0; }
void bsd_endservent(void) { g_svc_iter = 0; }
uintptr_t bsd_getservent(void) {
    if (g_svc_iter >= RS_SVC_COUNT) return 0;
    const rs_svc_def_t *d = &g_svc_tab[g_svc_iter++];
    g_servent.s_name = d->name;
    g_servent.s_aliases = g_empty_aliases;
    g_servent.s_port = (int32_t)d->port;
    g_servent.s_proto = d->proto;
    return (uintptr_t)&g_servent;
}

uintptr_t bsd_getprotobyname(const char *name) {
    if (!name) return 0;
    for (int i = 0; i < RS_PROTO_COUNT; i++) {
        if (k68_stricmp(g_proto_tab[i].name, name) == 0) {
            g_protoent.p_name = g_proto_tab[i].name;
            g_protoent.p_aliases = g_empty_aliases;
            g_protoent.p_proto = g_proto_tab[i].proto;
            return (uintptr_t)&g_protoent;
        }
    }
    return 0;
}

uintptr_t bsd_getprotobynumber(int proto) {
    for (int i = 0; i < RS_PROTO_COUNT; i++) {
        if (g_proto_tab[i].proto == proto) {
            g_protoent.p_name = g_proto_tab[i].name;
            g_protoent.p_aliases = g_empty_aliases;
            g_protoent.p_proto = g_proto_tab[i].proto;
            return (uintptr_t)&g_protoent;
        }
    }
    return 0;
}

void bsd_setprotoent(int stay_open) { (void)stay_open; g_proto_iter = 0; }
void bsd_endprotoent(void) { g_proto_iter = 0; }
uintptr_t bsd_getprotoent(void) {
    if (g_proto_iter >= RS_PROTO_COUNT) return 0;
    const rs_proto_def_t *d = &g_proto_tab[g_proto_iter++];
    g_protoent.p_name = d->name;
    g_protoent.p_aliases = g_empty_aliases;
    g_protoent.p_proto = d->proto;
    return (uintptr_t)&g_protoent;
}

uintptr_t bsd_getnetbyname(const char *name) {
    if (!name) return 0;
    for (int i = 0; i < RS_NET_COUNT; i++) {
        if (k68_stricmp(g_net_tab[i].name, name) == 0) {
            g_netent.n_name = g_net_tab[i].name;
            g_netent.n_aliases = g_empty_aliases;
            g_netent.n_addrtype = K68_AF_INET;
            g_netent.n_net = g_net_tab[i].net;
            return (uintptr_t)&g_netent;
        }
    }
    return 0;
}

uintptr_t bsd_getnetbyaddr(uint32_t net, int type) {
    if (type != K68_AF_INET) return 0;
    for (int i = 0; i < RS_NET_COUNT; i++) {
        if (g_net_tab[i].net == net) {
            g_netent.n_name = g_net_tab[i].name;
            g_netent.n_aliases = g_empty_aliases;
            g_netent.n_addrtype = K68_AF_INET;
            g_netent.n_net = g_net_tab[i].net;
            return (uintptr_t)&g_netent;
        }
    }
    return 0;
}

void bsd_setnetent(int stay_open) { (void)stay_open; g_net_iter = 0; }
void bsd_endnetent(void) { g_net_iter = 0; }
uintptr_t bsd_getnetent(void) {
    if (g_net_iter >= RS_NET_COUNT) return 0;
    const rs_net_def_t *d = &g_net_tab[g_net_iter++];
    g_netent.n_name = d->name;
    g_netent.n_aliases = g_empty_aliases;
    g_netent.n_addrtype = K68_AF_INET;
    g_netent.n_net = d->net;
    return (uintptr_t)&g_netent;
}

void bsd_vsyslog(int pri, const char *msg, void *args) {
    (void)args;
    if (!msg) return;
    k68_snprintf(g_syslog_buf, sizeof(g_syslog_buf), "[syslog/%d] %s", pri, msg);
    kcon_printf("%s\n", g_syslog_buf);
}

/* ==================== RFC 3493 getaddrinfo / getnameinfo ==================== */
static int rs_parse_port_num(const char *s, const char *proto, uint16_t *out) {
    if (!s || !s[0]) { *out = 0; return 0; }
    if (s[0] >= '0' && s[0] <= '9') {
        uint32_t v = 0;
        for (int i = 0; s[i]; i++) {
            if (s[i] < '0' || s[i] > '9') return -8; /* EAI_SERVICE */
            v = v * 10U + (uint32_t)(s[i] - '0');
            if (v > 65535U) return -8;
        }
        *out = (uint16_t)v;
        return 0;
    }
    rs_servent_t *sv = (rs_servent_t *)(uintptr_t)bsd_getservbyname(s, proto);
    if (!sv) return -8;
    *out = (uint16_t)sv->s_port;
    return 0;
}

int bsd_getaddrinfo(const char *hostname, const char *servname, const void *hints_v, void **res) {
    if (!res) return -4; /* EAI_FAIL */
    *res = NULL;
    const rs_addrinfo_t *h = (const rs_addrinfo_t *)hints_v;
    int stype = h && h->ai_socktype ? h->ai_socktype : K68_SOCK_STREAM;
    int proto = h && h->ai_protocol ? h->ai_protocol : (stype == K68_SOCK_DGRAM ? K68_IPPROTO_UDP : K68_IPPROTO_TCP);
    uint16_t port = 0;
    if (servname) {
        int prc = rs_parse_port_num(servname, stype == K68_SOCK_DGRAM ? "udp" : "tcp", &port);
        if (prc != 0) return prc;
    }
    uint32_t ip = RS_IP4(127, 0, 0, 1);
    if (!hostname || !hostname[0]) {
        ip = (h && (h->ai_flags & 1)) ? 0U : RS_IP4(127, 0, 0, 1);
    } else if (net_dns_resolve(hostname, &ip) != 0) {
        return -2; /* EAI_NONAME */
    }
    rs_addrinfo_t *ai = (rs_addrinfo_t *)k68_malloc(sizeof(rs_addrinfo_t));
    rs_sa_in_t *sa = (rs_sa_in_t *)k68_malloc(sizeof(rs_sa_in_t));
    if (!ai || !sa) {
        if (ai) k68_free(ai);
        if (sa) k68_free(sa);
        return -10; /* EAI_MEMORY */
    }
    k68_memset(ai, 0, sizeof(*ai));
    k68_memset(sa, 0, sizeof(*sa));
    sa->sin_len = (uint8_t)sizeof(*sa);
    sa->sin_family = K68_AF_INET;
    sa->sin_port = port;
    sa->sin_addr = ip;
    ai->ai_family = K68_AF_INET;
    ai->ai_socktype = stype;
    ai->ai_protocol = proto;
    ai->ai_addrlen = sizeof(*sa);
    ai->ai_addr = sa;
    ai->ai_next = NULL;
    if (hostname && hostname[0]) {
        size_t hl = k68_strlen(hostname) + 1;
        ai->ai_canonname = (char *)k68_malloc(hl);
        if (ai->ai_canonname) k68_memcpy(ai->ai_canonname, hostname, hl);
    }
    *res = ai;
    return 0;
}

void bsd_freeaddrinfo(void *ai_v) {
    rs_addrinfo_t *cur = (rs_addrinfo_t *)ai_v;
    while (cur) {
        rs_addrinfo_t *nx = cur->ai_next;
        if (cur->ai_addr) k68_free(cur->ai_addr);
        if (cur->ai_canonname) k68_free(cur->ai_canonname);
        k68_free(cur);
        cur = nx;
    }
}

uintptr_t bsd_gai_strerror(int errnum) {
    switch (errnum) {
        case 0:   return (uintptr_t)"Success";
        case -2:  return (uintptr_t)"Name or service not known";
        case -3:  return (uintptr_t)"Temporary failure in name resolution";
        case -4:  return (uintptr_t)"Non-recoverable failure in name resolution";
        case -6:  return (uintptr_t)"Address family not supported";
        case -8:  return (uintptr_t)"Servname not supported for ai_socktype";
        case -10: return (uintptr_t)"Memory allocation failure";
        default:  return (uintptr_t)"Unknown resolver error";
    }
}

int bsd_getnameinfo(const void *sa_v, uint32_t salen, char *host, uint32_t hostlen,
                    char *serv, uint32_t servlen, uint32_t flags) {
    (void)flags;
    if (!sa_v || salen < 8U) return -4;
    const uint8_t *b = (const uint8_t *)sa_v;
    if (host && hostlen > 0) {
        k68_snprintf(host, hostlen, "%u.%u.%u.%u", b[4], b[5], b[6], b[7]);
    }
    if (serv && servlen > 0) {
        k68_snprintf(serv, servlen, "%u", (unsigned)rs_rd16(b + 2));
    }
    return 0;
}

/* ==================== Roadshow BPF ==================== */
void bsd_ext_bpf_tap(const uint8_t *frame, uint32_t len, bool is_tx) {
    (void)is_tx;
    if (!g_ext_inited || !frame || len == 0 || len > 1518U) return;
    for (int i = 0; i < RS_MAX_BPF; i++) {
        rs_bpf_t *b = &g_bpf[i];
        if (!b->open || !b->ring) continue;
        uint32_t need = 4U + len;
        if (b->count + need > RS_BPF_RING_SZ) { b->drop_count++; continue; }
        uint8_t hdr[4];
        rs_wr32(hdr, len);
        for (uint32_t k = 0; k < 4U; k++) {
            b->ring[b->w_pos] = hdr[k];
            b->w_pos = (b->w_pos + 1U) % RS_BPF_RING_SZ;
        }
        for (uint32_t k = 0; k < len; k++) {
            b->ring[b->w_pos] = frame[k];
            b->w_pos = (b->w_pos + 1U) % RS_BPF_RING_SZ;
        }
        b->count += need;
        b->recv_count++;
    }
}

int bsd_bpf_open(int channel) {
    rs_ensure_init();
    if (channel < 0 || channel >= RS_MAX_BPF) { bsd_int_set_errno(22); return -1; }
    rs_bpf_t *b = &g_bpf[channel];
    if (!b->ring) b->ring = (uint8_t *)k68_malloc(RS_BPF_RING_SZ);
    if (!b->ring) { bsd_int_set_errno(12); return -1; }
    b->open = true;
    b->buflen = RS_BPF_RING_SZ;
    b->r_pos = b->w_pos = b->count = 0;
    b->recv_count = b->drop_count = 0;
    rs_copy_str(b->ifname, "eth0", sizeof(b->ifname));
    bsd_int_set_errno(0);
    return 0;
}

int bsd_bpf_close(int channel) {
    rs_ensure_init();
    if (channel < 0 || channel >= RS_MAX_BPF || !g_bpf[channel].open) { bsd_int_set_errno(9); return -1; }
    g_bpf[channel].open = false;
    if (g_bpf[channel].ring) { k68_free(g_bpf[channel].ring); g_bpf[channel].ring = NULL; }
    g_bpf[channel].count = 0;
    return 0;
}

int bsd_bpf_read(int channel, void *buffer, int len) {
    rs_ensure_init();
    if (channel < 0 || channel >= RS_MAX_BPF || !g_bpf[channel].open || !buffer || len <= 0) {
        bsd_int_set_errno(9);
        return -1;
    }
    rs_bpf_t *b = &g_bpf[channel];
    if (b->count < 4U) { bsd_int_set_errno(11); return 0; }
    uint8_t hdr[4];
    for (uint32_t k = 0; k < 4U; k++) {
        hdr[k] = b->ring[b->r_pos];
        b->r_pos = (b->r_pos + 1U) % RS_BPF_RING_SZ;
    }
    uint32_t plen = rs_rd32(hdr);
    b->count -= 4U;
    uint32_t copy = plen < (uint32_t)len ? plen : (uint32_t)len;
    uint8_t *dst = (uint8_t *)buffer;
    for (uint32_t k = 0; k < plen; k++) {
        uint8_t ch = b->ring[b->r_pos];
        b->r_pos = (b->r_pos + 1U) % RS_BPF_RING_SZ;
        if (k < copy) dst[k] = ch;
    }
    b->count -= plen;
    return (int)copy;
}

int bsd_bpf_write(int channel, const void *buffer, int len) {
    (void)buffer;
    rs_ensure_init();
    if (channel < 0 || channel >= RS_MAX_BPF || !g_bpf[channel].open || len < 0) return -1;
    return len;
}

int bsd_bpf_set_notify_mask(uint32_t signal_mask, int channel) {
    rs_ensure_init();
    if (channel < 0 || channel >= RS_MAX_BPF || !g_bpf[channel].open) return -1;
    g_bpf[channel].notify_mask = signal_mask;
    return 0;
}

int bsd_bpf_set_interrupt_mask(int channel, uint32_t signal_mask) {
    rs_ensure_init();
    if (channel < 0 || channel >= RS_MAX_BPF || !g_bpf[channel].open) return -1;
    g_bpf[channel].intr_mask = signal_mask;
    return 0;
}

int bsd_bpf_ioctl(int channel, uint32_t cmd, void *buf) {
    rs_ensure_init();
    if (channel < 0 || channel >= RS_MAX_BPF || !g_bpf[channel].open) { bsd_int_set_errno(9); return -1; }
    rs_bpf_t *b = &g_bpf[channel];
    switch (cmd) {
        case RS_BIOCGBLEN:
            if (buf) *(uint32_t *)buf = b->buflen;
            return 0;
        case RS_BIOCSBLEN:
            if (buf) { b->buflen = *(uint32_t *)buf; if (b->buflen > RS_BPF_RING_SZ) b->buflen = RS_BPF_RING_SZ; }
            return 0;
        case RS_BIOCGDLT:
            if (buf) *(uint32_t *)buf = 1U; /* DLT_EN10MB */
            return 0;
        case RS_BIOCSETIF:
            if (buf) rs_copy_str(b->ifname, (const char *)buf, sizeof(b->ifname));
            return 0;
        case RS_BIOCGETIF:
            if (buf) rs_copy_str((char *)buf, b->ifname, 16);
            return 0;
        case RS_BIOCFLUSH:
            b->r_pos = b->w_pos = b->count = 0;
            return 0;
        case RS_BIOCPROMISC:
            b->promisc = true;
            return 0;
        case RS_BIOCIMMEDIATE:
            b->immediate = buf ? (*(uint32_t *)buf != 0U) : true;
            return 0;
        case RS_BIOCGSTATS:
            if (buf) {
                uint32_t *st = (uint32_t *)buf;
                st[0] = b->recv_count;
                st[1] = b->drop_count;
            }
            return 0;
        case RS_BIOCSETF:
        case RS_BIOCSRTIMEOUT:
        case RS_BIOCGRTIMEOUT:
            return 0;
        default:
            return 0;
    }
}

int bsd_bpf_data_waiting(int channel) {
    rs_ensure_init();
    if (channel < 0 || channel >= RS_MAX_BPF || !g_bpf[channel].open) return 0;
    return (g_bpf[channel].count >= 4U) ? 1 : 0;
}

/* ==================== Route Management ==================== */
int bsd_add_route_tag_list(void *tags) {
    rs_ensure_init();
    const uint32_t *t = (const uint32_t *)tags;
    uint32_t dst = 0, mask = RS_IP4(255, 255, 255, 255), gw = 0;
    bool is_default = false, has_dst = false;
    int hops = 0;
    while (t && hops++ < 64) {
        uint32_t tag = t[0], data = t[1];
        if (tag == 0U) break;
        if (tag == 1U) { t += 2; continue; }
        if (tag == 2U) { t = (const uint32_t *)(uintptr_t)data; continue; }
        if (tag == RS_RTA_DefaultGateway) { gw = data; dst = 0; mask = 0; is_default = true; has_dst = true; }
        else if (tag == RS_RTA_Destination || tag == RS_RTA_DestinationHost || tag == RS_RTA_DestinationNet) {
            if (data) { dst = bsd_inet_addr((const char *)(uintptr_t)data); has_dst = true; }
        } else if (tag == RS_RTA_Gateway && data) {
            gw = bsd_inet_addr((const char *)(uintptr_t)data);
        } else if (tag == RS_RTA_NetMask && data) {
            mask = bsd_inet_addr((const char *)(uintptr_t)data);
        }
        t += 2;
    }
    if (!has_dst && !is_default) return -1;
    for (int i = 0; i < RS_MAX_ROUTES; i++) {
        if (!g_routes[i].used) {
            g_routes[i].used = true;
            g_routes[i].dst_be = dst;
            g_routes[i].mask_be = mask;
            g_routes[i].gw_be = gw;
            g_routes[i].flags = gw ? 0x3U : 0x1U;
            rs_copy_str(g_routes[i].ifname, "eth0", sizeof(g_routes[i].ifname));
            return 0;
        }
    }
    return -1;
}

int bsd_delete_route_tag_list(void *tags) {
    rs_ensure_init();
    const uint32_t *t = (const uint32_t *)tags;
    uint32_t dst = 0;
    bool has_dst = false;
    int hops = 0;
    while (t && hops++ < 64) {
        uint32_t tag = t[0], data = t[1];
        if (tag == 0U) break;
        if (tag == RS_RTA_DefaultGateway) { dst = 0; has_dst = true; }
        else if ((tag == RS_RTA_Destination || tag == RS_RTA_DestinationHost || tag == RS_RTA_DestinationNet) && data) {
            dst = bsd_inet_addr((const char *)(uintptr_t)data); has_dst = true;
        }
        t += 2;
    }
    if (!has_dst) return -1;
    for (int i = 0; i < RS_MAX_ROUTES; i++) {
        if (g_routes[i].used && g_routes[i].dst_be == dst) {
            g_routes[i].used = false;
            return 0;
        }
    }
    return -1;
}

int bsd_change_route_tag_list(void *tags) {
    bsd_delete_route_tag_list(tags);
    return bsd_add_route_tag_list(tags);
}

/* Each route entry in GetRouteInfo uses a compact 64-byte rt_msghdr-style block:
 *   [0..1] rtm_msglen (u16), [2] rtm_version=5, [3] rtm_type=1 (RTM_ADD),
 *   [8..11] rtm_addrs=7 (DST|GW|NETMASK), [12..15] rtm_flags,
 *   [16..31] dst sockaddr_in, [32..47] gw sockaddr_in, [48..63] mask sockaddr_in */
uintptr_t bsd_get_route_info(int address_family, int flags) {
    (void)address_family; (void)flags;
    rs_ensure_init();
    int cnt = 0;
    for (int i = 0; i < RS_MAX_ROUTES; i++) if (g_routes[i].used) cnt++;
    if (cnt == 0) return 0;
    uint32_t stride = 64U;
    uint8_t *buf = (uint8_t *)k68_malloc((size_t)(cnt + 1) * stride);
    if (!buf) return 0;
    k68_memset(buf, 0, (size_t)(cnt + 1) * stride);
    int out = 0;
    for (int i = 0; i < RS_MAX_ROUTES; i++) {
        if (!g_routes[i].used) continue;
        uint8_t *e = buf + (uint32_t)out * stride;
        rs_wr16(e + 0, (uint16_t)stride);
        e[2] = 5; e[3] = 1;
        rs_wr32(e + 8, 7U);
        rs_wr32(e + 12, g_routes[i].flags);
        e[16] = 16; e[17] = K68_AF_INET; rs_wr32(e + 20, g_routes[i].dst_be);
        e[32] = 16; e[33] = K68_AF_INET; rs_wr32(e + 36, g_routes[i].gw_be);
        e[48] = 16; e[49] = K68_AF_INET; rs_wr32(e + 52, g_routes[i].mask_be);
        out++;
    }
    return (uintptr_t)buf;
}

void bsd_free_route_info(void *buf) {
    if (buf) k68_free(buf);
}

/* ==================== Interface Management ==================== */
int bsd_add_interface_tag_list(const char *ifname, const char *devname, int unit, void *tags) {
    (void)tags;
    rs_ensure_init();
    if (!ifname || !ifname[0]) return -1;
    if (rs_find_iface(ifname)) return 0;
    for (int i = 0; i < RS_MAX_IFACES; i++) {
        if (!g_ifaces[i].used) {
            k68_memset(&g_ifaces[i], 0, sizeof(g_ifaces[i]));
            g_ifaces[i].used = true;
            rs_copy_str(g_ifaces[i].name, ifname, sizeof(g_ifaces[i].name));
            rs_copy_str(g_ifaces[i].dev_name, devname ? devname : "Networks/sana2.device", sizeof(g_ifaces[i].dev_name));
            g_ifaces[i].unit = unit;
            g_ifaces[i].mtu = 1500U;
            g_ifaces[i].bps = 100000000U;
            g_ifaces[i].hw_type = 1U;
            g_ifaces[i].state = RS_SM_Down;
            return 0;
        }
    }
    return -1;
}

int bsd_remove_interface(const char *ifname, int force) {
    (void)force;
    rs_iface_t *iface = rs_find_iface(ifname);
    if (!iface) return -1;
    if (iface == &g_ifaces[0] || iface == &g_ifaces[1]) return 0; /* keep primary/loopback */
    iface->used = false;
    return 0;
}

int bsd_configure_interface_tag_list(const char *ifname, void *tags) {
    rs_iface_t *iface = rs_find_iface(ifname);
    if (!iface) return -1;
    const uint32_t *t = (const uint32_t *)tags;
    int hops = 0;
    while (t && hops++ < 64) {
        uint32_t tag = t[0], data = t[1];
        if (tag == 0U) break;
        if (tag == 1U) { t += 2; continue; }
        if (tag == 2U) { t = (const uint32_t *)(uintptr_t)data; continue; }
        if (tag == RS_IFC_Address && data) iface->ip_be = bsd_inet_addr((const char *)(uintptr_t)data);
        else if (tag == RS_IFC_NetMask && data) iface->mask_be = bsd_inet_addr((const char *)(uintptr_t)data);
        else if (tag == RS_IFC_DestinationAddr && data) iface->dst_be = bsd_inet_addr((const char *)(uintptr_t)data);
        else if (tag == RS_IFC_BroadcastAddr && data) iface->brd_be = bsd_inet_addr((const char *)(uintptr_t)data);
        else if (tag == RS_IFC_Metric) iface->metric = (int32_t)data;
        else if (tag == RS_IFC_State) iface->state = data;
        t += 2;
    }
    return 0;
}

uintptr_t bsd_obtain_interface_list(void) {
    rs_ensure_init();
    rs_list_t *l = (rs_list_t *)k68_malloc(sizeof(rs_list_t));
    if (!l) return 0;
    rs_list_init(l);
    for (int i = 0; i < RS_MAX_IFACES; i++) {
        if (!g_ifaces[i].used) continue;
        rs_str_node_t *sn = (rs_str_node_t *)k68_malloc(sizeof(rs_str_node_t));
        if (!sn) break;
        k68_memset(sn, 0, sizeof(*sn));
        rs_copy_str(sn->name, g_ifaces[i].name, sizeof(sn->name));
        sn->node.ln_Name = sn->name;
        rs_list_add_tail(l, &sn->node);
    }
    return (uintptr_t)l;
}

void bsd_release_interface_list(void *list) {
    rs_free_str_list((rs_list_t *)list);
}

int bsd_query_interface_tag_list(const char *ifname, void *tags) {
    rs_iface_t *iface = rs_find_iface(ifname);
    if (!iface) return -1;
    uint32_t rxb = 0, txb = 0, rxp = 0, txp = 0;
    bsd_int_get_counts(&rxb, &txb, &rxp, &txp);
    bool is_eth = (iface == &g_ifaces[0]);
    const uint32_t *t = (const uint32_t *)tags;
    int matched = 0, hops = 0;
    while (t && hops++ < 64) {
        uint32_t tag = t[0], data = t[1];
        if (tag == 0U) break;
        if (tag == 1U) { t += 2; continue; }
        if (tag == 2U) { t = (const uint32_t *)(uintptr_t)data; continue; }
        if (data) {
            uint8_t *p = (uint8_t *)(uintptr_t)data;
            switch (tag) {
                case RS_IFQ_DeviceName:       *(const char **)p = iface->dev_name; matched++; break;
                case RS_IFQ_DeviceUnit:       *(int32_t *)p = iface->unit; matched++; break;
                case RS_IFQ_HardwareAddrSize: *(uint32_t *)p = 48U; matched++; break;
                case RS_IFQ_HardwareAddress:  k68_memcpy(p, iface->mac, 6); matched++; break;
                case RS_IFQ_MTU:
                case RS_IFQ_HardwareMTU:      *(uint32_t *)p = iface->mtu; matched++; break;
                case RS_IFQ_BPS:              *(uint32_t *)p = iface->bps; matched++; break;
                case RS_IFQ_HardwareType:     *(uint32_t *)p = iface->hw_type; matched++; break;
                case RS_IFQ_PacketsReceived:  *(uint32_t *)p = is_eth ? rxp : 0U; matched++; break;
                case RS_IFQ_PacketsSent:      *(uint32_t *)p = is_eth ? txp : 0U; matched++; break;
                case RS_IFQ_BadData:
                case RS_IFQ_Overruns:
                case RS_IFQ_UnknownTypes:     *(uint32_t *)p = 0U; matched++; break;
                case RS_IFQ_Address: {
                    rs_sa_in_t *sa = (rs_sa_in_t *)p;
                    k68_memset(sa, 0, sizeof(*sa));
                    sa->sin_len = 16; sa->sin_family = K68_AF_INET; sa->sin_addr = iface->ip_be;
                    matched++; break;
                }
                case RS_IFQ_NetMask: {
                    rs_sa_in_t *sa = (rs_sa_in_t *)p;
                    k68_memset(sa, 0, sizeof(*sa));
                    sa->sin_len = 16; sa->sin_family = K68_AF_INET; sa->sin_addr = iface->mask_be;
                    matched++; break;
                }
                case RS_IFQ_DestinationAddr: {
                    rs_sa_in_t *sa = (rs_sa_in_t *)p;
                    k68_memset(sa, 0, sizeof(*sa));
                    sa->sin_len = 16; sa->sin_family = K68_AF_INET; sa->sin_addr = iface->dst_be;
                    matched++; break;
                }
                case RS_IFQ_BroadcastAddr: {
                    rs_sa_in_t *sa = (rs_sa_in_t *)p;
                    k68_memset(sa, 0, sizeof(*sa));
                    sa->sin_len = 16; sa->sin_family = K68_AF_INET; sa->sin_addr = iface->brd_be;
                    matched++; break;
                }
                case RS_IFQ_Metric:           *(int32_t *)p = iface->metric; matched++; break;
                case RS_IFQ_State:            *(uint32_t *)p = iface->state; matched++; break;
                case RS_IFQ_AddressBindType:  *(uint32_t *)p = 1U; matched++; break;
                case RS_IFQ_PrimaryDNS: {
                    rs_sa_in_t *sa = (rs_sa_in_t *)p;
                    k68_memset(sa, 0, sizeof(*sa));
                    sa->sin_len = 16; sa->sin_family = K68_AF_INET;
                    sa->sin_addr = (g_dns_count > 0) ? bsd_inet_addr(g_dns_list[0]) : RS_IP4(10,0,2,3);
                    matched++; break;
                }
                case RS_IFQ_SecondaryDNS: {
                    rs_sa_in_t *sa = (rs_sa_in_t *)p;
                    k68_memset(sa, 0, sizeof(*sa));
                    sa->sin_len = 16; sa->sin_family = K68_AF_INET;
                    sa->sin_addr = (g_dns_count > 1) ? bsd_inet_addr(g_dns_list[1]) : RS_IP4(8,8,8,8);
                    matched++; break;
                }
                case RS_IFQ_GetBytesIn: {
                    uint32_t *q = (uint32_t *)p;
                    q[0] = 0U; q[1] = is_eth ? rxb : 0U; matched++; break;
                }
                case RS_IFQ_GetBytesOut: {
                    uint32_t *q = (uint32_t *)p;
                    q[0] = 0U; q[1] = is_eth ? txb : 0U; matched++; break;
                }
                default: break;
            }
        }
        t += 2;
    }
    return matched;
}

int bsd_ext_ioctl_if(int s, uint32_t req, void *argp) {
    (void)s;
    rs_ensure_init();
    rs_sync_primary_iface();
    if (!argp) { bsd_int_set_errno(14); return -1; }
    uint8_t *ifr = (uint8_t *)argp;
    rs_iface_t *iface = &g_ifaces[0];
    if (req == RS_SIOCGIFCONF) {
        /* ifconf: { int ifc_len; caddr_t ifc_buf; } */
        int32_t *lenp = (int32_t *)ifr;
        uint8_t *buf = *(uint8_t **)(ifr + 4);
        int32_t cap = *lenp, used = 0;
        for (int i = 0; i < RS_MAX_IFACES && used + 32 <= cap; i++) {
            if (!g_ifaces[i].used || !buf) continue;
            uint8_t *ent = buf + used;
            k68_memset(ent, 0, 32);
            rs_copy_str((char *)ent, g_ifaces[i].name, 16);
            ent[16] = 16; ent[17] = K68_AF_INET;
            rs_wr32(ent + 20, g_ifaces[i].ip_be);
            used += 32;
        }
        *lenp = used;
        return 0;
    }
    if (ifr[0]) {
        rs_iface_t *f = rs_find_iface((const char *)ifr);
        if (f) iface = f;
    }
    if (req == RS_SIOCGIFADDR || req == RS_SIOCGIFNETMASK ||
        req == RS_SIOCGIFBRDADDR || req == RS_SIOCGIFDSTADDR) {
        k68_memset(ifr + 16, 0, 16);
        ifr[16] = 16; ifr[17] = K68_AF_INET;
        uint32_t ip = (req == RS_SIOCGIFADDR) ? iface->ip_be :
                      (req == RS_SIOCGIFNETMASK) ? iface->mask_be :
                      (req == RS_SIOCGIFBRDADDR) ? iface->brd_be : iface->dst_be;
        rs_wr32(ifr + 20, ip);
        return 0;
    }
    if (req == RS_SIOCGIFFLAGS) {
        uint16_t fl = (iface->state == RS_SM_Online || iface->state == RS_SM_Up) ? 0x0043U : 0x0000U;
        if (iface == &g_ifaces[1]) fl |= 0x0008U; /* IFF_LOOPBACK */
        rs_wr16(ifr + 16, fl);
        return 0;
    }
    if (req == RS_SIOCGIFMTU) {
        rs_wr32(ifr + 16, iface->mtu);
        return 0;
    }
    return 0;
}

int bsd_create_addr_alloc_message_a(int version, int proto, const char *ifname, void **res_ptr, void *tags) {
    (void)version; (void)proto; (void)tags;
    if (!res_ptr) return 1;
    uint8_t *m = (uint8_t *)k68_malloc(64);
    if (!m) return 2;
    k68_memset(m, 0, 64);
    rs_copy_str((char *)m + 16, ifname ? ifname : "eth0", 32);
    *res_ptr = m;
    return 0;
}

void bsd_delete_addr_alloc_message(void *aam) { if (aam) k68_free(aam); }
void bsd_begin_interface_config(void *aam) { (void)aam; }
void bsd_abort_interface_config(void *aam) { (void)aam; }

/* ==================== Monitor & Network Statistics ==================== */
int bsd_add_net_monitor_hook_tag_list(int type, void *hook, void *tags) {
    (void)tags;
    rs_ensure_init();
    if (!hook) return -1;
    for (int i = 0; i < RS_MAX_MON_HOOKS; i++) {
        if (!g_mon_hooks[i].used) {
            g_mon_hooks[i].used = true;
            g_mon_hooks[i].type = type;
            g_mon_hooks[i].hook = hook;
            return 0;
        }
    }
    return -1;
}

void bsd_remove_net_monitor_hook(void *hook) {
    for (int i = 0; i < RS_MAX_MON_HOOKS; i++) {
        if (g_mon_hooks[i].used && g_mon_hooks[i].hook == hook) {
            g_mon_hooks[i].used = false;
        }
    }
}

int bsd_get_network_statistics(int type, int version, void *dest, int size) {
    (void)version;
    if (!dest || size <= 0) return -1;
    k68_memset(dest, 0, (size_t)size);
    uint32_t rxb = 0, txb = 0, rxp = 0, txp = 0;
    bsd_int_get_counts(&rxb, &txb, &rxp, &txp);
    uint32_t *w = (uint32_t *)dest;
    if (size >= 16) {
        if (type == RS_NETSTATUS_ip || type == RS_NETSTATUS_tcp || type == RS_NETSTATUS_udp) {
            w[0] = txp; w[1] = txb; w[2] = rxp; w[3] = rxb;
        } else if (type == RS_NETSTATUS_rt) {
            uint32_t cnt = 0;
            for (int i = 0; i < RS_MAX_ROUTES; i++) if (g_routes[i].used) cnt++;
            w[0] = cnt;
        }
    }
    return 0;
}

/* ==================== DNS List & Domain Name ==================== */
int bsd_add_dns(const char *address) {
    rs_ensure_init();
    if (!address || !address[0]) return -1;
    for (int i = 0; i < g_dns_count; i++) {
        if (k68_strcmp(g_dns_list[i], address) == 0) return 0;
    }
    if (g_dns_count >= RS_MAX_DNS) return -1;
    rs_copy_str(g_dns_list[g_dns_count++], address, sizeof(g_dns_list[0]));
    return 0;
}

int bsd_remove_dns(const char *address) {
    rs_ensure_init();
    if (!address || !address[0]) return -1;
    for (int i = 0; i < g_dns_count; i++) {
        if (k68_strcmp(g_dns_list[i], address) == 0) {
            for (int j = i; j + 1 < g_dns_count; j++) {
                rs_copy_str(g_dns_list[j], g_dns_list[j + 1], sizeof(g_dns_list[0]));
            }
            g_dns_count--;
            return 0;
        }
    }
    return -1;
}

uintptr_t bsd_obtain_dns_list(void) {
    rs_ensure_init();
    rs_list_t *l = (rs_list_t *)k68_malloc(sizeof(rs_list_t));
    if (!l) return 0;
    rs_list_init(l);
    for (int i = 0; i < g_dns_count; i++) {
        rs_str_node_t *sn = (rs_str_node_t *)k68_malloc(sizeof(rs_str_node_t));
        if (!sn) break;
        k68_memset(sn, 0, sizeof(*sn));
        rs_copy_str(sn->name, g_dns_list[i], sizeof(sn->name));
        sn->node.ln_Name = sn->name;
        rs_list_add_tail(l, &sn->node);
    }
    return (uintptr_t)l;
}

void bsd_release_dns_list(void *list) {
    rs_free_str_list((rs_list_t *)list);
}

int bsd_get_default_domain_name(char *buffer, int buffer_size) {
    rs_ensure_init();
    if (!buffer || buffer_size <= 0) return 0;
    rs_copy_str(buffer, g_domain, (size_t)buffer_size);
    return 1;
}

void bsd_set_default_domain_name(const char *buffer) {
    rs_ensure_init();
    if (buffer) rs_copy_str(g_domain, buffer, sizeof(g_domain));
}

/* ==================== mbuf Kernel Memory API ==================== */
uintptr_t bsd_mbuf_get(void) {
    rs_mbuf_t *m = (rs_mbuf_t *)k68_malloc(sizeof(rs_mbuf_t));
    if (!m) return 0;
    k68_memset(m, 0, sizeof(*m));
    m->m_data = m->storage;
    m->m_type = 1;
    return (uintptr_t)m;
}

uintptr_t bsd_mbuf_gethdr(void) {
    rs_mbuf_t *m = (rs_mbuf_t *)(uintptr_t)bsd_mbuf_get();
    if (m) m->m_flags = 0x0002U; /* M_PKTHDR */
    return (uintptr_t)m;
}

uintptr_t bsd_mbuf_free(void *m_v) {
    if (!m_v) return 0;
    rs_mbuf_t *m = (rs_mbuf_t *)m_v;
    rs_mbuf_t *nx = m->m_next;
    k68_free(m);
    return (uintptr_t)nx;
}

void bsd_mbuf_freem(void *m_v) {
    while (m_v) m_v = (void *)(uintptr_t)bsd_mbuf_free(m_v);
}

int bsd_mbuf_copyback(void *m_v, int off, int len, const void *cp) {
    if (!m_v || !cp || off < 0 || len < 0) return -1;
    rs_mbuf_t *m = (rs_mbuf_t *)m_v;
    if ((uint32_t)(off + len) > RS_MBUF_DATA_SZ) return -1;
    k68_memcpy(m->m_data + off, cp, (size_t)len);
    if (off + len > m->m_len) m->m_len = off + len;
    return 0;
}

int bsd_mbuf_copydata(void *m_v, int off, int len, void *cp) {
    if (!m_v || !cp || off < 0 || len < 0) return -1;
    rs_mbuf_t *cur = (rs_mbuf_t *)m_v;
    uint8_t *dst = (uint8_t *)cp;
    while (cur && off >= cur->m_len) { off -= cur->m_len; cur = cur->m_next; }
    int copied = 0;
    while (cur && copied < len) {
        int avail = cur->m_len - off;
        int n = (len - copied) < avail ? (len - copied) : avail;
        k68_memcpy(dst + copied, cur->m_data + off, (size_t)n);
        copied += n;
        off = 0;
        cur = cur->m_next;
    }
    return copied;
}

uintptr_t bsd_mbuf_copym(void *m_v, int off, int len) {
    if (!m_v || off < 0 || len < 0) return 0;
    rs_mbuf_t *nm = (rs_mbuf_t *)(uintptr_t)bsd_mbuf_get();
    if (!nm) return 0;
    int take = (uint32_t)len > RS_MBUF_DATA_SZ ? (int)RS_MBUF_DATA_SZ : len;
    int got = bsd_mbuf_copydata(m_v, off, take, nm->m_data);
    if (got < 0) { k68_free(nm); return 0; }
    nm->m_len = got;
    return (uintptr_t)nm;
}

uintptr_t bsd_mbuf_prepend(void *m_v, int len) {
    if (!m_v || len < 0) return (uintptr_t)m_v;
    rs_mbuf_t *m = (rs_mbuf_t *)m_v;
    if ((uint32_t)(m->m_len + len) <= RS_MBUF_DATA_SZ) {
        for (int i = m->m_len - 1; i >= 0; i--) {
            m->m_data[i + len] = m->m_data[i];
        }
        k68_memset(m->m_data, 0, (size_t)len);
        m->m_len += len;
        return (uintptr_t)m;
    }
    rs_mbuf_t *nm = (rs_mbuf_t *)(uintptr_t)bsd_mbuf_get();
    if (!nm) return 0;
    nm->m_len = (uint32_t)len > RS_MBUF_DATA_SZ ? (int)RS_MBUF_DATA_SZ : len;
    nm->m_next = m;
    return (uintptr_t)nm;
}

int bsd_mbuf_cat(void *m_v, void *n_v) {
    if (!m_v || !n_v) return -1;
    rs_mbuf_t *m = (rs_mbuf_t *)m_v;
    while (m->m_next) m = m->m_next;
    m->m_next = (rs_mbuf_t *)n_v;
    return 0;
}

int bsd_mbuf_adj(void *mp_v, int req_len) {
    if (!mp_v) return -1;
    rs_mbuf_t *m = (rs_mbuf_t *)mp_v;
    if (req_len >= 0) {
        if (req_len >= m->m_len) { m->m_len = 0; }
        else { m->m_data += req_len; m->m_len -= req_len; }
    } else {
        int cut = -req_len;
        m->m_len = (cut >= m->m_len) ? 0 : (m->m_len - cut);
    }
    return 0;
}

uintptr_t bsd_mbuf_pullup(void *m_v, int len) {
    if (!m_v) return 0;
    rs_mbuf_t *m = (rs_mbuf_t *)m_v;
    if (m->m_len >= len || !m->m_next) return (uintptr_t)m;
    int need = len - m->m_len;
    if (m->m_next->m_len < need) need = m->m_next->m_len;
    if ((uint32_t)(m->m_len + need) <= RS_MBUF_DATA_SZ) {
        k68_memcpy(m->m_data + m->m_len, m->m_next->m_data, (size_t)need);
        m->m_len += need;
        m->m_next->m_data += need;
        m->m_next->m_len -= need;
    }
    return (uintptr_t)m;
}

/* ==================== Server / RoadshowData / IPF ==================== */
int bsd_process_is_server(void *pr) { (void)pr; return 0; }
int bsd_obtain_server_socket(void) { return -1; }

uintptr_t bsd_obtain_roadshow_data(int access) {
    (void)access;
    rs_ensure_init();
    rs_list_t *l = (rs_list_t *)k68_malloc(sizeof(rs_list_t));
    if (!l) return 0;
    rs_list_init(l);
    for (int i = 0; i < RS_MAX_RS_DATA; i++) {
        if (!g_rs_data[i].used) continue;
        rs_str_node_t *sn = (rs_str_node_t *)k68_malloc(sizeof(rs_str_node_t));
        if (!sn) break;
        k68_memset(sn, 0, sizeof(*sn));
        rs_copy_str(sn->name, g_rs_data[i].name, sizeof(sn->name));
        sn->node.ln_Name = sn->name;
        rs_list_add_tail(l, &sn->node);
    }
    return (uintptr_t)l;
}

void bsd_release_roadshow_data(void *list) { rs_free_str_list((rs_list_t *)list); }

int bsd_change_roadshow_data(void *list, const char *name, uint32_t length, const void *data) {
    (void)list;
    rs_ensure_init();
    if (!name || !name[0]) return 0;
    for (int i = 0; i < RS_MAX_RS_DATA; i++) {
        if (g_rs_data[i].used && k68_stricmp(g_rs_data[i].name, name) == 0) {
            uint32_t c = length > sizeof(g_rs_data[i].data) ? (uint32_t)sizeof(g_rs_data[i].data) : length;
            if (data && c) k68_memcpy(g_rs_data[i].data, data, c);
            g_rs_data[i].len = c;
            return 1;
        }
    }
    for (int i = 0; i < RS_MAX_RS_DATA; i++) {
        if (!g_rs_data[i].used) {
            g_rs_data[i].used = true;
            rs_copy_str(g_rs_data[i].name, name, sizeof(g_rs_data[i].name));
            uint32_t c = length > sizeof(g_rs_data[i].data) ? (uint32_t)sizeof(g_rs_data[i].data) : length;
            if (data && c) k68_memcpy(g_rs_data[i].data, data, c);
            g_rs_data[i].len = c;
            return 1;
        }
    }
    return 0;
}

int bsd_ipf_open(int ch) { if (ch < 0 || ch >= RS_MAX_IPF) return -1; g_ipf_open[ch] = true; return 0; }
int bsd_ipf_close(int ch) { if (ch < 0 || ch >= RS_MAX_IPF) return -1; g_ipf_open[ch] = false; return 0; }
int bsd_ipf_ioctl(int ch, uint32_t cmd, void *buf) { (void)cmd; (void)buf; return (ch >= 0 && ch < RS_MAX_IPF && g_ipf_open[ch]) ? 0 : -1; }
int bsd_ipf_log_read(int ch, void *buf, int len) { (void)buf; (void)len; return (ch >= 0 && ch < RS_MAX_IPF && g_ipf_open[ch]) ? 0 : -1; }
int bsd_ipf_log_data_waiting(int ch) { (void)ch; return 0; }
int bsd_ipf_set_notify_mask(int ch, uint32_t m) { if (ch < 0 || ch >= RS_MAX_IPF) return -1; g_ipf_mask[ch] = m; return 0; }
int bsd_ipf_set_interrupt_mask(int ch, uint32_t m) { (void)m; return (ch >= 0 && ch < RS_MAX_IPF) ? 0 : -1; }
