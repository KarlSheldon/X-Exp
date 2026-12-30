#ifdef K68_NET_HOST_TEST
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "k68_net.h"

#define k68_memset  memset
#define k68_memcpy  memcpy
#define k68_memcmp  memcmp
#define k68_strlen  strlen
#define k68_strcmp  strcmp
#if defined(_MSC_VER) || defined(_WIN32)
#define k68_stricmp _stricmp
#else
#include <strings.h>
#define k68_stricmp strcasecmp
#endif
#define k68_strcpy  strcpy
#define k68_strncpy strncpy
#define k68_malloc  malloc
#define k68_free    free
#define k68_snprintf snprintf
#define kcon_puts(s) fputs((s), stdout)
#define kcon_printf printf
#define k68_atoi atoi
#else
#include "k68_kernel.h"
#include "k68_net.h"
#endif

/* Clean-room AmigaOS68k TCP/IP Stack:
 *   Ethernet / ARP / IPv4 / ICMP / UDP / DHCP / DNS / TCP + Loopback
 *   bsdsocket.library v4.307 API & AmigaDOS CLI (IfConfig, Ping, NetStat, WGet) */

#define NET_IP4(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))
#define LOOPBACK_IP      NET_IP4(127,0,0,1)

#define ETH_TYPE_ARP   0x0806U
#define ETH_TYPE_IPV4  0x0800U
#define IP_PROTO_ICMP  1U
#define IP_PROTO_TCP   6U
#define IP_PROTO_UDP   17U

#define TCP_CLOSED      0
#define TCP_LISTEN      1
#define TCP_SYN_SENT    2
#define TCP_SYN_RECV    3
#define TCP_ESTABLISHED 4
#define TCP_CLOSE_WAIT  5
#define TCP_FIN_WAIT1   6
#define TCP_LAST_ACK    7
#define TCP_FIN_WAIT2   8
#define TCP_TIME_WAIT   9

#define TCP_FIN 0x01U
#define TCP_SYN 0x02U
#define TCP_RST 0x04U
#define TCP_PSH 0x08U
#define TCP_ACK 0x10U

#define MAX_SOCKS     64
#define SOCK_RX_CAP   131072U
#define TCP_TX_CAP    65536U
#define TCP_OOO_SLOTS 32
#define ACCEPT_Q_CAP  8
#define ARP_CACHE_SZ  16
#define DNS_CACHE_SZ  64

/* Explicit endian-safe BE helpers (identical behavior on m68k BE & x86_64 LE) */
static inline uint16_t n_rd16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}
static inline void n_wr16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)(v & 0xFFU);
}
static inline uint32_t n_rd32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}
static inline void n_wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)(v & 0xFFU);
}

static uint16_t ip_checksum(const uint8_t *data, uint32_t len) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i + 1 < len; i += 2) {
        sum += ((uint32_t)data[i] << 8) | (uint32_t)data[i + 1];
    }
    if (len & 1U) sum += (uint32_t)data[len - 1] << 8;
    while (sum >> 16) sum = (sum & 0xFFFFU) + (sum >> 16);
    return (uint16_t)(~sum & 0xFFFFU);
}

static uint16_t l4_checksum(uint32_t src_ip, uint32_t dst_ip, uint8_t proto,
                            const uint8_t *seg, uint32_t len) {
    uint8_t ph[12];
    n_wr32(ph + 0, src_ip);
    n_wr32(ph + 4, dst_ip);
    ph[8] = 0; ph[9] = proto;
    n_wr16(ph + 10, (uint16_t)len);
    uint32_t sum = 0;
    for (int i = 0; i < 12; i += 2) sum += ((uint32_t)ph[i] << 8) | ph[i + 1];
    for (uint32_t i = 0; i + 1 < len; i += 2) sum += ((uint32_t)seg[i] << 8) | seg[i + 1];
    if (len & 1U) sum += (uint32_t)seg[len - 1] << 8;
    while (sum >> 16) sum = (sum & 0xFFFFU) + (sum >> 16);
    return (uint16_t)(~sum & 0xFFFFU);
}

typedef struct {
    bool     valid;
    uint32_t ip;
    uint8_t  mac[6];
} arp_ent_t;

typedef struct {
    bool     valid;
    bool     has_fin;
    uint32_t seq;
    uint32_t len;
    uint8_t  data[1460];
} tcp_ooo_t;

typedef struct {
    bool     valid;
    bool     neg;
    char     host[192];
    uint32_t ip;
    uint64_t exp_ms;
    uint64_t last_hit;
} dns_cache_t;

typedef struct {
    bool     used;
    int      type;       /* K68_SOCK_STREAM or K68_SOCK_DGRAM */
    int      proto;
    int      state;      /* TCP_* */
    bool     nonblock;
    bool     is_loopback;
    int      loop_peer;  /* paired socket index for 127.0.0.1 TCP */
    uint32_t local_ip;
    uint16_t local_port;
    uint32_t remote_ip;
    uint16_t remote_port;
    uint32_t snd_nxt;
    uint32_t snd_una;
    uint32_t snd_wnd;
    uint32_t rcv_nxt;
    uint32_t last_tx_ms;
    uint64_t last_tx_ms64;
    uint64_t tw_expire_ms;
    int      syn_retries;
    uint8_t  dup_acks;
    uint8_t  rx_unacked;
    bool     syn_nb;
    bool     peer_fin;
    bool     peer_rst;
    int      accept_q[ACCEPT_Q_CAP];
    int      accept_head, accept_tail, accept_cnt;
    uint8_t *rx_buf;
    uint32_t rx_r, rx_w, rx_cnt;
    tcp_ooo_t *ooo;
    uint8_t *tx_buf;
    uint32_t tx_base_seq;
    uint32_t tx_len;
    uint32_t udp_last_ip;
    uint16_t udp_last_port;
    bool     reuseaddr;
    bool     tcp_nodelay;
    bool     keepalive;
    bool     broadcast;
    bool     shut_rd;
    bool     shut_wr;
    int      so_error;
    uint32_t rcvtimeo_ms;
    uint32_t sndtimeo_ms;
    uint32_t ip_ttl;
    uint32_t tcp_keepidle;
    uint32_t tcp_keepintvl;
    uint32_t tcp_keepcnt;
} k68_sock_t;

static k68_net_info_t g_net;
static arp_ent_t      g_arp[ARP_CACHE_SZ];
static k68_sock_t     g_socks[MAX_SOCKS];
static dns_cache_t    g_dns_cache[DNS_CACHE_SZ];
static uint16_t       g_ip_id = 1;
static uint16_t       g_ephem_port = 49152;
static int            g_bsd_errno = 0;
static void          *g_bsd_errno_ptr = NULL;
static int            g_bsd_errno_size = 0;
static uint32_t       g_bsd_sig_int = 0, g_bsd_sig_io = 0, g_bsd_sig_urg = 0;
static uint32_t       g_last_ping_seq = 0xFFFF;
static bool           g_ping_got = false;
static uint32_t       g_ping_src_ip = 0;

static void bsd_mirror_errno(int e) {
    g_bsd_errno = e;
    if (!g_bsd_errno_ptr) return;
    if (g_bsd_errno_size == 4) *(int32_t *)g_bsd_errno_ptr = (int32_t)e;
    else if (g_bsd_errno_size == 2) *(int16_t *)g_bsd_errno_ptr = (int16_t)e;
    else if (g_bsd_errno_size == 1) *(int8_t *)g_bsd_errno_ptr = (int8_t)e;
}

/* DHCP transient state */
static bool     g_dhcp_active = false;
static uint32_t g_dhcp_xid = 0x68060314U;
static int      g_dhcp_stage = 0; /* 1=wait offer, 2=wait ack, 3=done */
static uint32_t g_dhcp_offer_ip = 0;
static uint32_t g_dhcp_server_ip = 0;
static uint32_t g_dhcp_mask = 0;
static uint32_t g_dhcp_gw = 0;
static uint32_t g_dhcp_dns = 0;

/* DNS transient state */
static bool     g_dns_wait = false;
static uint16_t g_dns_id = 0x4100;
static uint16_t g_dns_sport = 53001;
static uint32_t g_dns_result_ip = 0;
static uint32_t g_dns_result_ttl = 60;
static bool     g_dns_got = false;

#ifndef K68_NET_HOST_TEST
static uint8_t  g_tx_frame[1536];
#endif
static uint8_t  g_rx_frame[1536];
static char     g_ntoa_buf[20];
static char     g_hostname[64] = "amiga060";

/* Static hostent storage for bsd_gethostbyname() */
static uint8_t  g_hostent_ip[4];
static uint32_t g_hostent_addr_list[2];
static uint32_t g_hostent_blob[8];
static char     g_hostent_name[64];

#ifndef K68_NET_NO_TEST_HOOKS
static const k68_net_backend_t *g_test_be = NULL;
void net_set_test_backend(const k68_net_backend_t *be) {
    g_test_be = be;
    if (be && be->mac) {
        g_net.present = true;
        g_net.link_up = true;
        k68_memcpy(g_net.mac, be->mac, 6);
    }
}
#endif

static uint64_t net_now_ms(void) {
#ifndef K68_NET_NO_TEST_HOOKS
    if (g_test_be && g_test_be->now_ms) return g_test_be->now_ms();
#endif
#ifdef K68_NET_HOST_TEST
    return 0;
#else
    uint32_t lo = pv_r32(KPV_RTC_BASE + 0x08);
    uint32_t hi = pv_r32(KPV_RTC_BASE + 0x0C);
    return ((uint64_t)hi << 32) | (uint64_t)lo;
#endif
}

static void net_delay_ms(uint32_t ms) {
#ifdef K68_NET_HOST_TEST
    (void)ms;
#else
    uint64_t start = net_now_ms();
    while ((net_now_ms() - start) < ms) {
        net_poll();
    }
#endif
}

static int net_hw_send(const uint8_t *frame, uint32_t len) {
    if (len == 0 || len > 1518U) return -1;
    g_net.tx_pkts++;
    g_net.tx_bytes += len;
    bsd_ext_bpf_tap(frame, len, true);
#ifndef K68_NET_NO_TEST_HOOKS
    if (g_test_be && g_test_be->send_frame) return g_test_be->send_frame(frame, len);
#endif
#ifdef K68_NET_HOST_TEST
    (void)frame;
    return -1;
#else
    k68_memcpy(g_tx_frame, frame, len);
    pv_w32(KPV_NET_BASE + 0x0C, k68_pv_buf_to_pa(g_tx_frame));
    pv_w32(KPV_NET_BASE + 0x10, len);
    pv_w32(KPV_NET_BASE + 0x14, 1);
    return (pv_r32(KPV_NET_BASE + 0x28) == 0) ? 0 : -1;
#endif
}

static int net_hw_recv(uint8_t *buf, uint32_t max_len) {
#ifndef K68_NET_NO_TEST_HOOKS
    if (g_test_be && g_test_be->recv_frame) return g_test_be->recv_frame(buf, max_len);
#endif
#ifdef K68_NET_HOST_TEST
    (void)buf; (void)max_len;
    return 0;
#else
    pv_w32(KPV_NET_BASE + 0x18, k68_pv_buf_to_pa(g_rx_frame));
    pv_w32(KPV_NET_BASE + 0x1C, max_len > 1518U ? 1518U : max_len);
    pv_w32(KPV_NET_BASE + 0x20, 1);
    uint32_t got = pv_r32(KPV_NET_BASE + 0x24);
    if (got > 0 && got <= max_len) {
        k68_memcpy(buf, g_rx_frame, got);
        g_net.rx_pkts++;
        g_net.rx_bytes += got;
        bsd_ext_bpf_tap(buf, got, false);
        return (int)got;
    }
    return 0;
#endif
}

/* ==================== ARP & L2/L3 Helpers ==================== */
static uint32_t g_arp_evict = 0;

static void arp_update(uint32_t ip, const uint8_t mac[6]) {
    if (!ip) return;
    int free_idx = -1;
    for (int i = 0; i < ARP_CACHE_SZ; i++) {
        if (g_arp[i].valid && g_arp[i].ip == ip) {
            k68_memcpy(g_arp[i].mac, mac, 6);
            return;
        }
        if (!g_arp[i].valid && free_idx < 0) free_idx = i;
    }
    int idx = free_idx;
    if (idx < 0) {
        idx = (int)(g_arp_evict++ % ARP_CACHE_SZ);
        if (g_net.gw_be && g_arp[idx].ip == g_net.gw_be) {
            idx = (idx + 1) % ARP_CACHE_SZ;
        }
    }
    g_arp[idx].valid = true;
    g_arp[idx].ip = ip;
    k68_memcpy(g_arp[idx].mac, mac, 6);
}

static bool arp_lookup(uint32_t ip, uint8_t out_mac[6]) {
    for (int i = 0; i < ARP_CACHE_SZ; i++) {
        if (g_arp[i].valid && g_arp[i].ip == ip) {
            k68_memcpy(out_mac, g_arp[i].mac, 6);
            return true;
        }
    }
    return false;
}

static int send_arp(uint16_t oper, const uint8_t dst_mac[6], uint32_t target_ip) {
    uint8_t f[42];
    k68_memcpy(f + 0, dst_mac, 6);
    k68_memcpy(f + 6, g_net.mac, 6);
    n_wr16(f + 12, ETH_TYPE_ARP);
    n_wr16(f + 14, 1); /* Ethernet */
    n_wr16(f + 16, ETH_TYPE_IPV4);
    f[18] = 6; f[19] = 4;
    n_wr16(f + 20, oper);
    k68_memcpy(f + 22, g_net.mac, 6);
    n_wr32(f + 28, g_net.ip_be);
    if (oper == 1) k68_memset(f + 32, 0, 6);
    else k68_memcpy(f + 32, dst_mac, 6);
    n_wr32(f + 38, target_ip);
    return net_hw_send(f, 42);
}

static uint32_t route_next_hop(uint32_t dst_ip) {
    if (dst_ip == 0xFFFFFFFFU) return 0xFFFFFFFFU;
    if (g_net.mask_be && ((dst_ip & g_net.mask_be) == (g_net.ip_be & g_net.mask_be))) {
        return dst_ip;
    }
    if (g_net.gw_be) return g_net.gw_be;
    return dst_ip;
}

static bool resolve_mac(uint32_t dst_ip, uint8_t out_mac[6]) {
    if (dst_ip == 0xFFFFFFFFU) {
        k68_memset(out_mac, 0xFF, 6);
        return true;
    }
    if ((dst_ip & 0xF0000000U) == 0xE0000000U) {
        out_mac[0] = 0x01; out_mac[1] = 0x00; out_mac[2] = 0x5E;
        out_mac[3] = (uint8_t)((dst_ip >> 16) & 0x7FU);
        out_mac[4] = (uint8_t)((dst_ip >> 8) & 0xFFU);
        out_mac[5] = (uint8_t)(dst_ip & 0xFFU);
        return true;
    }
    uint32_t nh = route_next_hop(dst_ip);
    if (arp_lookup(nh, out_mac)) return true;

    static const uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    for (int retry = 0; retry < 3; retry++) {
        send_arp(1, bcast, nh);
        uint64_t t0 = net_now_ms();
        for (int spin = 0; spin < 200; spin++) {
            net_poll();
            if (arp_lookup(nh, out_mac)) return true;
#ifndef K68_NET_HOST_TEST
            if ((net_now_ms() - t0) >= 250) break;
#else
            (void)t0;
#endif
        }
    }
    return false;
}

static int send_ipv4(uint32_t src_ip, uint32_t dst_ip, uint8_t proto,
                     const uint8_t *payload, uint32_t plen) {
    if (plen > 1480U) return -1;
    uint8_t dst_mac[6];
    if (!resolve_mac(dst_ip, dst_mac)) return -1;

    uint8_t f[1520];
    k68_memcpy(f + 0, dst_mac, 6);
    k68_memcpy(f + 6, g_net.mac, 6);
    n_wr16(f + 12, ETH_TYPE_IPV4);

    uint8_t *ip = f + 14;
    ip[0] = 0x45; ip[1] = 0;
    n_wr16(ip + 2, (uint16_t)(20U + plen));
    n_wr16(ip + 4, g_ip_id++);
    n_wr16(ip + 6, 0);
    ip[8] = 64; ip[9] = proto;
    n_wr16(ip + 10, 0);
    n_wr32(ip + 12, src_ip);
    n_wr32(ip + 16, dst_ip);
    n_wr16(ip + 10, ip_checksum(ip, 20));
    if (plen > 0) k68_memcpy(ip + 20, payload, plen);
    return net_hw_send(f, 14U + 20U + plen);
}

static int send_udp(uint32_t src_ip, uint16_t sport, uint32_t dst_ip, uint16_t dport,
                    const uint8_t *data, uint32_t len) {
    if (len > 1472U) return -1;
    uint8_t seg[1480];
    n_wr16(seg + 0, sport);
    n_wr16(seg + 2, dport);
    n_wr16(seg + 4, (uint16_t)(8U + len));
    n_wr16(seg + 6, 0);
    if (len > 0) k68_memcpy(seg + 8, data, len);
    return send_ipv4(src_ip, dst_ip, IP_PROTO_UDP, seg, 8U + len);
}

static uint16_t tcp_rx_win(const k68_sock_t *s) {
    if (!s || !s->rx_buf) return (SOCK_RX_CAP > 65535U) ? 65535U : (uint16_t)SOCK_RX_CAP;
    uint32_t room = (SOCK_RX_CAP > s->rx_cnt) ? (SOCK_RX_CAP - s->rx_cnt) : 0U;
    return (room > 65535U) ? 65535U : (uint16_t)room;
}

static int send_tcp_seg(uint32_t src_ip, uint16_t sport, uint32_t dst_ip, uint16_t dport,
                        uint32_t seq, uint32_t ack, uint8_t flags,
                        const uint8_t *data, uint32_t len, uint16_t win) {
    if (len > 1400U) len = 1400U;
    uint8_t seg[1460];
    uint32_t hlen = (flags & TCP_SYN) ? 24U : 20U;
    k68_memset(seg, 0, hlen);
    n_wr16(seg + 0, sport);
    n_wr16(seg + 2, dport);
    n_wr32(seg + 4, seq);
    n_wr32(seg + 8, ack);
    seg[12] = (uint8_t)((hlen / 4U) << 4);
    seg[13] = flags;
    n_wr16(seg + 14, win);
    if (flags & TCP_SYN) {
        seg[20] = 2; seg[21] = 4; n_wr16(seg + 22, 1460U); /* MSS */
    }
    if (len > 0) k68_memcpy(seg + hlen, data, len);
    uint16_t cs = l4_checksum(src_ip, dst_ip, IP_PROTO_TCP, seg, hlen + len);
    n_wr16(seg + 16, cs);
    return send_ipv4(src_ip, dst_ip, IP_PROTO_TCP, seg, hlen + len);
}

/* ==================== Socket Helpers ==================== */
static void sock_rx_push(k68_sock_t *s, const uint8_t *data, uint32_t len) {
    if (!s->rx_buf) return;
    for (uint32_t i = 0; i < len && s->rx_cnt < SOCK_RX_CAP; i++) {
        s->rx_buf[s->rx_w] = data[i];
        s->rx_w = (s->rx_w + 1U) % SOCK_RX_CAP;
        s->rx_cnt++;
    }
}

static void tcp_ooo_store(k68_sock_t *s, uint32_t seq, const uint8_t *data, uint32_t len, bool has_fin) {
    if (!s || len == 0 || len > 1460U) return;
    if (!s->ooo) {
        s->ooo = (tcp_ooo_t *)k68_malloc(sizeof(tcp_ooo_t) * TCP_OOO_SLOTS);
        if (!s->ooo) return;
        k68_memset(s->ooo, 0, sizeof(tcp_ooo_t) * TCP_OOO_SLOTS);
    }
    int slot = -1;
    for (int i = 0; i < TCP_OOO_SLOTS; i++) {
        if (s->ooo[i].valid && s->ooo[i].seq == seq && s->ooo[i].len == len) {
            if (has_fin) s->ooo[i].has_fin = true;
            return;
        }
        if (!s->ooo[i].valid && slot < 0) slot = i;
    }
    if (slot < 0) return;
    s->ooo[slot].valid = true;
    s->ooo[slot].has_fin = has_fin;
    s->ooo[slot].seq = seq;
    s->ooo[slot].len = len;
    k68_memcpy(s->ooo[slot].data, data, len);
}

static void tcp_ooo_drain(k68_sock_t *s) {
    if (!s || !s->ooo) return;
    bool progressed = true;
    while (progressed) {
        progressed = false;
        for (int i = 0; i < TCP_OOO_SLOTS; i++) {
            tcp_ooo_t *o = &s->ooo[i];
            if (!o->valid) continue;
            int32_t diff = (int32_t)(o->seq - s->rcv_nxt);
            if (diff <= 0) {
                uint32_t skip = (uint32_t)(-diff);
                if (skip < o->len) {
                    uint32_t avail = o->len - skip;
                    uint32_t room = (SOCK_RX_CAP > s->rx_cnt) ? (SOCK_RX_CAP - s->rx_cnt) : 0U;
                    uint32_t take = avail < room ? avail : room;
                    if (take > 0) {
                        sock_rx_push(s, o->data + skip, take);
                        s->rcv_nxt += take;
                        if (take < avail) break;
                    } else {
                        return;
                    }
                }
                if (o->has_fin && !s->peer_fin && (o->seq + o->len) == s->rcv_nxt) {
                    s->rcv_nxt++;
                    s->peer_fin = true;
                    if (s->state == TCP_ESTABLISHED) s->state = TCP_CLOSE_WAIT;
                    else if (s->state == TCP_FIN_WAIT1 || s->state == TCP_FIN_WAIT2) {
                        s->state = TCP_TIME_WAIT;
                        s->tw_expire_ms = net_now_ms() + 1000ULL;
                    }
                }
                o->valid = false;
                o->has_fin = false;
                progressed = true;
            }
        }
    }
}

static void tcp_tx_record(k68_sock_t *s, uint32_t seq, const uint8_t *data, uint32_t len) {
    if (!s || len == 0 || len > TCP_TX_CAP) return;
    if (!s->tx_buf) {
        s->tx_buf = (uint8_t *)k68_malloc(TCP_TX_CAP);
        if (!s->tx_buf) return;
        s->tx_base_seq = seq;
        s->tx_len = 0;
    }
    if (s->tx_len == 0) s->tx_base_seq = seq;
    if (s->tx_len + len <= TCP_TX_CAP && (s->tx_base_seq + s->tx_len) == seq) {
        k68_memcpy(s->tx_buf + s->tx_len, data, len);
        s->tx_len += len;
    }
}

static void tcp_tx_ack(k68_sock_t *s, uint32_t ack) {
    if (!s || !s->tx_buf || s->tx_len == 0) return;
    int32_t adv = (int32_t)(ack - s->tx_base_seq);
    if (adv <= 0) return;
    uint32_t n = (uint32_t)adv;
    if (n >= s->tx_len) {
        s->tx_len = 0;
        s->tx_base_seq = ack;
    } else {
        uint32_t rem = s->tx_len - n;
        for (uint32_t i = 0; i < rem; i++) s->tx_buf[i] = s->tx_buf[n + i];
        s->tx_len = rem;
        s->tx_base_seq += n;
    }
}

static uint32_t sock_rx_pop(k68_sock_t *s, uint8_t *out, uint32_t len) {
    uint32_t n = 0;
    while (n < len && s->rx_cnt > 0) {
        out[n++] = s->rx_buf[s->rx_r];
        s->rx_r = (s->rx_r + 1U) % SOCK_RX_CAP;
        s->rx_cnt--;
    }
    return n;
}

static uint32_t sock_rx_peek(const k68_sock_t *s, uint8_t *out, uint32_t len) {
    uint32_t n = 0, r = s->rx_r, cnt = s->rx_cnt;
    while (n < len && cnt > 0) {
        out[n++] = s->rx_buf[r];
        r = (r + 1U) % SOCK_RX_CAP;
        cnt--;
    }
    return n;
}

static bool sock_udp_push(k68_sock_t *s, uint32_t src_ip, uint16_t src_port,
                          const uint8_t *data, uint32_t len) {
    if (!s->rx_buf || len > 1500U || (8U + len) > (SOCK_RX_CAP - s->rx_cnt)) return false;
    uint8_t hdr[8];
    n_wr32(hdr + 0, src_ip);
    n_wr16(hdr + 4, src_port);
    n_wr16(hdr + 6, (uint16_t)len);
    sock_rx_push(s, hdr, 8U);
    sock_rx_push(s, data, len);
    s->udp_last_ip = src_ip;
    s->udp_last_port = src_port;
    return true;
}

static uint32_t sock_udp_peek_len(const k68_sock_t *s) {
    if (!s->rx_buf || s->rx_cnt < 8U) return 0;
    uint8_t hdr[8];
    sock_rx_peek(s, hdr, 8U);
    return (uint32_t)n_rd16(hdr + 6);
}

static uint32_t sock_udp_pop(k68_sock_t *s, uint32_t *out_ip, uint16_t *out_port,
                             uint8_t *out, uint32_t max_len, bool peek) {
    if (!s->rx_buf || s->rx_cnt < 8U) return 0;
    uint8_t hdr[8];
    if (peek) {
        sock_rx_peek(s, hdr, 8U);
        uint32_t pkt_len = (uint32_t)n_rd16(hdr + 6);
        uint32_t r = (s->rx_r + 8U) % SOCK_RX_CAP;
        uint32_t copy_n = pkt_len < max_len ? pkt_len : max_len;
        for (uint32_t i = 0; i < copy_n; i++) {
            out[i] = s->rx_buf[r];
            r = (r + 1U) % SOCK_RX_CAP;
        }
        if (out_ip) *out_ip = n_rd32(hdr + 0);
        if (out_port) *out_port = n_rd16(hdr + 4);
        return copy_n;
    }
    sock_rx_pop(s, hdr, 8U);
    uint32_t pkt_len = (uint32_t)n_rd16(hdr + 6);
    uint32_t copy_n = pkt_len < max_len ? pkt_len : max_len;
    sock_rx_pop(s, out, copy_n);
    uint32_t skip = pkt_len - copy_n;
    while (skip > 0 && s->rx_cnt > 0) {
        s->rx_r = (s->rx_r + 1U) % SOCK_RX_CAP;
        s->rx_cnt--;
        skip--;
    }
    if (out_ip) *out_ip = n_rd32(hdr + 0);
    if (out_port) *out_port = n_rd16(hdr + 4);
    return copy_n;
}

static void sock_accept_push(k68_sock_t *ls, int child_id) {
    if (ls->accept_cnt >= ACCEPT_Q_CAP) return;
    ls->accept_q[ls->accept_tail] = child_id;
    ls->accept_tail = (ls->accept_tail + 1) % ACCEPT_Q_CAP;
    ls->accept_cnt++;
}

static int sock_alloc_slot(int type, int proto) {
    for (int i = 0; i < MAX_SOCKS; i++) {
        if (!g_socks[i].used) {
            k68_memset(&g_socks[i], 0, sizeof(g_socks[i]));
            g_socks[i].rx_buf = (uint8_t *)k68_malloc(SOCK_RX_CAP);
            if (!g_socks[i].rx_buf) return -1;
            g_socks[i].used = true;
            g_socks[i].type = type;
            g_socks[i].proto = proto;
            g_socks[i].state = TCP_CLOSED;
            g_socks[i].loop_peer = -1;
            return i;
        }
    }
    return -1;
}

static k68_sock_t *sock_get(int s) {
    if (s < 0 || s >= MAX_SOCKS || !g_socks[s].used) return NULL;
    return &g_socks[s];
}

static uint16_t alloc_ephem_port(void) {
    uint16_t p = g_ephem_port++;
    if (g_ephem_port >= 60000) g_ephem_port = 49152;
    return p;
}

static uint32_t initial_seq(void) {
    return (uint32_t)(0x10203040U + (uint32_t)(net_now_ms() * 131U) + (uint32_t)g_ephem_port);
}

/* ==================== DHCP / DNS / RX Dispatch ==================== */
static void handle_dhcp_rx(const uint8_t *p, uint32_t len) {
    if (!g_dhcp_active || len < 240U) return;
    if (p[0] != 2) return; /* BOOTREPLY */
    if (n_rd32(p + 4) != g_dhcp_xid) return;
    if (n_rd32(p + 236) != 0x63825363U) return;

    uint32_t yiaddr = n_rd32(p + 16);
    uint32_t siaddr = n_rd32(p + 20);
    uint8_t msg_type = 0;
    uint32_t opt_mask = 0, opt_gw = 0, opt_dns = 0, opt_srv = siaddr;

    uint32_t off = 240U;
    while (off < len) {
        uint8_t code = p[off++];
        if (code == 255) break;
        if (code == 0) continue;
        if (off >= len) break;
        uint8_t olen = p[off++];
        if (off + olen > len) break;
        if (code == 53 && olen >= 1) msg_type = p[off];
        else if (code == 1 && olen >= 4) opt_mask = n_rd32(p + off);
        else if (code == 3 && olen >= 4) opt_gw = n_rd32(p + off);
        else if (code == 6 && olen >= 4) opt_dns = n_rd32(p + off);
        else if (code == 54 && olen >= 4) opt_srv = n_rd32(p + off);
        off += olen;
    }

    if (msg_type == 2 && g_dhcp_stage == 1) { /* DHCPOFFER */
        g_dhcp_offer_ip = yiaddr;
        g_dhcp_server_ip = opt_srv;
        g_dhcp_mask = opt_mask ? opt_mask : NET_IP4(255,255,255,0);
        g_dhcp_gw = opt_gw;
        g_dhcp_dns = opt_dns;
        g_dhcp_stage = 2;
    } else if (msg_type == 5 && g_dhcp_stage == 2) { /* DHCPACK */
        g_net.ip_be   = yiaddr ? yiaddr : g_dhcp_offer_ip;
        g_net.mask_be = opt_mask ? opt_mask : g_dhcp_mask;
        g_net.gw_be   = opt_gw ? opt_gw : g_dhcp_gw;
        g_net.dns_be  = opt_dns ? opt_dns : g_dhcp_dns;
        g_net.dhcp_ok = true;
        g_dhcp_stage  = 3;
    }
}

static uint32_t dns_skip_name(const uint8_t *msg, uint32_t len, uint32_t off) {
    while (off < len) {
        uint8_t c = msg[off];
        if (c == 0) return off + 1;
        if ((c & 0xC0U) == 0xC0U) return off + 2;
        off += (uint32_t)c + 1U;
    }
    return len;
}

static uint64_t g_dns_hit_seq = 1;
static void dns_cache_put(const char *host, uint32_t ip, uint32_t ttl_s, bool neg) {
    if (!host || !*host || (!neg && !ip)) return;
    if (ttl_s < 15U) ttl_s = 15U;
    if (ttl_s > 3600U) ttl_s = 3600U;
    uint64_t exp = net_now_ms() + (uint64_t)ttl_s * 1000ULL;
    int slot = -1;
    int lru = 0;
    uint64_t min_hit = g_dns_cache[0].last_hit;
    for (int i = 0; i < DNS_CACHE_SZ; i++) {
        if (g_dns_cache[i].valid && k68_stricmp(g_dns_cache[i].host, host) == 0) {
            slot = i; break;
        }
        if (!g_dns_cache[i].valid && slot < 0) slot = i;
        if (g_dns_cache[i].last_hit < min_hit) { min_hit = g_dns_cache[i].last_hit; lru = i; }
    }
    if (slot < 0) slot = lru;
    g_dns_cache[slot].valid = true;
    g_dns_cache[slot].neg = neg;
    k68_strncpy(g_dns_cache[slot].host, host, sizeof(g_dns_cache[slot].host) - 1);
    g_dns_cache[slot].host[sizeof(g_dns_cache[slot].host) - 1] = '\0';
    g_dns_cache[slot].ip = ip;
    g_dns_cache[slot].exp_ms = exp;
    g_dns_cache[slot].last_hit = g_dns_hit_seq++;
}

static int dns_cache_get(const char *host, uint32_t *out_ip) {
    uint64_t now = net_now_ms();
    for (int i = 0; i < DNS_CACHE_SZ; i++) {
        if (g_dns_cache[i].valid && k68_stricmp(g_dns_cache[i].host, host) == 0) {
            if (now < g_dns_cache[i].exp_ms) {
                g_dns_cache[i].last_hit = g_dns_hit_seq++;
                if (g_dns_cache[i].neg) return -1;
                if (out_ip) *out_ip = g_dns_cache[i].ip;
                return 1;
            }
            g_dns_cache[i].valid = false;
        }
    }
    return 0;
}

static void handle_dns_rx(const uint8_t *p, uint32_t len) {
    if (!g_dns_wait || len < 12U) return;
    if (n_rd16(p + 0) != g_dns_id) return;
    uint16_t flags = n_rd16(p + 2);
    if (!(flags & 0x8000U)) return; /* must be response */
    uint16_t rcode = flags & 0x000FU;
    uint16_t qd = n_rd16(p + 4);
    uint16_t an = n_rd16(p + 6);
    if (rcode != 0 || an == 0) {
        g_dns_result_ip = 0;
        g_dns_result_ttl = 30U;
        g_dns_got = true;
        return;
    }
    uint32_t off = 12U;
    for (uint16_t i = 0; i < qd && off < len; i++) {
        off = dns_skip_name(p, len, off);
        off += 4;
    }
    for (uint16_t i = 0; i < an && off + 10U <= len; i++) {
        off = dns_skip_name(p, len, off);
        if (off + 10U > len) break;
        uint16_t rtype = n_rd16(p + off);
        uint16_t rclass = n_rd16(p + off + 2);
        uint32_t rttl = n_rd32(p + off + 4);
        uint16_t rdlen = n_rd16(p + off + 8);
        off += 10U;
        if (off + rdlen > len) break;
        if (rtype == 1 && rclass == 1 && rdlen == 4) {
            g_dns_result_ip = n_rd32(p + off);
            g_dns_result_ttl = rttl ? rttl : 60U;
            g_dns_got = true;
            return;
        }
        /* CNAME (type 5) and other RRs are skipped cleanly so subsequent A record is picked up */
        off += rdlen;
    }
    g_dns_result_ip = 0;
    g_dns_result_ttl = 30U;
    g_dns_got = true;
}

static void handle_tcp_rx(uint32_t src_ip, uint32_t dst_ip, const uint8_t *seg, uint32_t len) {
    if (len < 20U) return;
    uint16_t sport = n_rd16(seg + 0);
    uint16_t dport = n_rd16(seg + 2);
    uint32_t seq   = n_rd32(seg + 4);
    uint32_t ack   = n_rd32(seg + 8);
    uint32_t hlen  = ((uint32_t)(seg[12] >> 4)) * 4U;
    uint8_t  flags = seg[13];
    uint16_t wnd   = n_rd16(seg + 14);
    if (hlen < 20U || hlen > len) return;
    const uint8_t *data = seg + hlen;
    uint32_t dlen = len - hlen;

    /* 1. Exact established/connecting socket match */
    k68_sock_t *s = NULL;
    for (int i = 0; i < MAX_SOCKS; i++) {
        k68_sock_t *c = &g_socks[i];
        if (!c->used || c->type != K68_SOCK_STREAM || c->is_loopback) continue;
        if (c->state != TCP_CLOSED && c->state != TCP_LISTEN &&
            c->local_port == dport && c->remote_port == sport && c->remote_ip == src_ip) {
            s = c;
            break;
        }
    }

    /* 2. Passive listener match for SYN */
    if (!s && (flags & TCP_SYN) && !(flags & TCP_ACK)) {
        for (int i = 0; i < MAX_SOCKS; i++) {
            k68_sock_t *ls = &g_socks[i];
            if (!ls->used || ls->type != K68_SOCK_STREAM || ls->state != TCP_LISTEN) continue;
            if (ls->local_port == dport && (ls->local_ip == 0 || ls->local_ip == dst_ip)) {
                int cid = sock_alloc_slot(K68_SOCK_STREAM, K68_IPPROTO_TCP);
                if (cid < 0) return;
                k68_sock_t *ch = &g_socks[cid];
                ch->local_ip = dst_ip;
                ch->local_port = dport;
                ch->remote_ip = src_ip;
                ch->remote_port = sport;
                ch->rcv_nxt = seq + 1U;
                ch->snd_nxt = initial_seq();
                ch->snd_una = ch->snd_nxt;
                ch->snd_wnd = wnd ? wnd : 8192U;
                ch->state = TCP_SYN_RECV;
                send_tcp_seg(ch->local_ip, ch->local_port, ch->remote_ip, ch->remote_port,
                             ch->snd_nxt, ch->rcv_nxt, TCP_SYN | TCP_ACK, NULL, 0, tcp_rx_win(ch));
                ch->snd_nxt++;
                sock_accept_push(ls, cid);
                return;
            }
        }
        return;
    }

    if (!s) return;

    if (flags & TCP_RST) {
        s->peer_rst = true;
        s->so_error = 111; /* ECONNREFUSED / ECONNRESET */
        s->syn_nb = false;
        s->state = TCP_CLOSED;
        return;
    }

    if (s->state == TCP_SYN_SENT) {
        if ((flags & (TCP_SYN | TCP_ACK)) == (TCP_SYN | TCP_ACK)) {
            s->rcv_nxt = seq + 1U;
            s->snd_una = ack;
            s->snd_nxt++;
            s->snd_wnd = wnd ? wnd : 8192U;
            s->so_error = 0;
            s->syn_nb = false;
            s->dup_acks = 0;
            s->rx_unacked = 0;
            s->state = TCP_ESTABLISHED;
            send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                         s->snd_nxt, s->rcv_nxt, TCP_ACK, NULL, 0, tcp_rx_win(s));
        }
        return;
    }

    if (s->state == TCP_SYN_RECV) {
        if (flags & TCP_ACK) {
            s->snd_una = ack;
            s->snd_wnd = wnd ? wnd : s->snd_wnd;
            s->state = TCP_ESTABLISHED;
        }
        return;
    }

    if ((flags & (TCP_SYN | TCP_ACK)) == (TCP_SYN | TCP_ACK) &&
        (s->state == TCP_ESTABLISHED || s->state == TCP_CLOSE_WAIT) &&
        (seq + 1U) == s->rcv_nxt) {
        send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                     s->snd_nxt, s->rcv_nxt, TCP_ACK, NULL, 0, tcp_rx_win(s));
        return;
    }

    if (flags & TCP_ACK) {
        int32_t adiff = (int32_t)(ack - s->snd_una);
        if (adiff > 0) {
            s->snd_una = ack;
            s->dup_acks = 0;
            tcp_tx_ack(s, ack);
            s->last_tx_ms64 = net_now_ms();
        } else if (adiff == 0 && dlen == 0 && s->tx_buf && s->tx_len > 0) {
            if (++s->dup_acks >= 3) {
                /* RFC 5681 Fast Retransmit */
                uint32_t rlen = s->tx_len > 1400U ? 1400U : s->tx_len;
                send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                             s->tx_base_seq, s->rcv_nxt, TCP_ACK | TCP_PSH, s->tx_buf, rlen, tcp_rx_win(s));
                s->last_tx_ms64 = net_now_ms();
                s->dup_acks = 0;
            }
        }
        if (wnd > 0) s->snd_wnd = wnd;
    }

    if (dlen > 0) {
        int32_t sdiff = (int32_t)(seq - s->rcv_nxt);
        if (sdiff == 0) {
            uint32_t room = (SOCK_RX_CAP > s->rx_cnt) ? (SOCK_RX_CAP - s->rx_cnt) : 0U;
            uint32_t take = (dlen < room) ? dlen : room;
            if (take > 0) {
                sock_rx_push(s, data, take);
                s->rcv_nxt += take;
                tcp_ooo_drain(s);
            }
            if (++s->rx_unacked >= 2 || (flags & TCP_FIN)) {
                send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                             s->snd_nxt, s->rcv_nxt, TCP_ACK, NULL, 0, tcp_rx_win(s));
                s->rx_unacked = 0;
            }
        } else if (sdiff > 0 && dlen <= 1460U) {
            /* Out-of-order segment: buffer lazily and emit immediate dup-ACK */
            tcp_ooo_store(s, seq, data, dlen, (flags & TCP_FIN) != 0);
            send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                         s->snd_nxt, s->rcv_nxt, TCP_ACK, NULL, 0, tcp_rx_win(s));
            s->rx_unacked = 0;
        } else if (sdiff < 0) {
            /* Duplicate or overlapping tail: copy novel suffix if any, re-ACK */
            uint32_t skip = (uint32_t)(-sdiff);
            if (skip < dlen) {
                uint32_t avail = dlen - skip;
                uint32_t room = (SOCK_RX_CAP > s->rx_cnt) ? (SOCK_RX_CAP - s->rx_cnt) : 0U;
                uint32_t take = (avail < room) ? avail : room;
                if (take > 0) {
                    sock_rx_push(s, data + skip, take);
                    s->rcv_nxt += take;
                    tcp_ooo_drain(s);
                }
            }
            send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                         s->snd_nxt, s->rcv_nxt, TCP_ACK, NULL, 0, tcp_rx_win(s));
            s->rx_unacked = 0;
        }
    } else if (!(flags & (TCP_SYN | TCP_FIN | TCP_RST)) && (int32_t)(seq - s->rcv_nxt) < 0) {
        /* Keepalive / zero-window probe: reply with pure ACK */
        send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                     s->snd_nxt, s->rcv_nxt, TCP_ACK, NULL, 0, tcp_rx_win(s));
        s->rx_unacked = 0;
    }

    if (flags & TCP_FIN) {
        uint32_t fin_seq = seq + dlen;
        if (fin_seq == s->rcv_nxt) {
            s->rcv_nxt++;
            s->peer_fin = true;
            send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                         s->snd_nxt, s->rcv_nxt, TCP_ACK, NULL, 0, tcp_rx_win(s));
            s->rx_unacked = 0;
            if (s->state == TCP_ESTABLISHED) s->state = TCP_CLOSE_WAIT;
            else if (s->state == TCP_FIN_WAIT1 || s->state == TCP_FIN_WAIT2) {
                s->state = TCP_TIME_WAIT;
                s->tw_expire_ms = net_now_ms() + 1000ULL;
            }
        }
    } else if (s->state == TCP_FIN_WAIT1 && (flags & TCP_ACK) && s->snd_una == s->snd_nxt) {
        s->state = TCP_FIN_WAIT2;
    } else if (s->state == TCP_LAST_ACK && (flags & TCP_ACK)) {
        s->state = TCP_CLOSED;
    }
}

static uint8_t g_poll_local[1520];

void net_poll(void) {
    if (!g_net.present) return;
    for (int iter = 0; iter < 128; iter++) {
        uint8_t *f = g_rx_frame;
        int n = net_hw_recv(f, 1518U);
        if (n <= 14) break;
        /* Copy to static buffer before any nested TX overwrites g_rx_frame */
        uint8_t *local = g_poll_local;
        k68_memcpy(local, f, (uint32_t)n);

        uint16_t etype = n_rd16(local + 12);
        if (etype == ETH_TYPE_ARP && n >= 42) {
            uint16_t oper = n_rd16(local + 20);
            uint32_t spa = n_rd32(local + 28);
            uint32_t tpa = n_rd32(local + 38);
            arp_update(spa, local + 22);
            if (oper == 1 && g_net.ip_be && tpa == g_net.ip_be) {
                send_arp(2, local + 22, spa);
            }
        } else if (etype == ETH_TYPE_IPV4 && n >= 34) {
            uint8_t *ip = local + 14;
            uint32_t ihl = (uint32_t)(ip[0] & 0x0FU) * 4U;
            uint32_t tot = n_rd16(ip + 2);
            if (ihl < 20U || 14U + tot > (uint32_t)n || tot < ihl) continue;
            uint8_t proto = ip[9];
            uint32_t src_ip = n_rd32(ip + 12);
            uint32_t dst_ip = n_rd32(ip + 16);
            if (!g_net.mask_be || !g_net.ip_be || (src_ip & g_net.mask_be) == (g_net.ip_be & g_net.mask_be)) {
                arp_update(src_ip, local + 6);
            }
            uint8_t *pay = ip + ihl;
            uint32_t plen = tot - ihl;

            if (proto == IP_PROTO_ICMP && plen >= 8U) {
                uint8_t itype = pay[0];
                if (itype == 8 && g_net.ip_be && dst_ip == g_net.ip_be) {
                    uint8_t rep[1480];
                    uint32_t rl = plen < sizeof(rep) ? plen : sizeof(rep);
                    k68_memcpy(rep, pay, rl);
                    rep[0] = 0; rep[1] = 0;
                    n_wr16(rep + 2, 0);
                    n_wr16(rep + 2, ip_checksum(rep, rl));
                    send_ipv4(g_net.ip_be, src_ip, IP_PROTO_ICMP, rep, rl);
                } else if (itype == 0) {
                    g_last_ping_seq = n_rd16(pay + 6);
                    g_ping_src_ip = src_ip;
                    g_ping_got = true;
                }
            } else if (proto == IP_PROTO_UDP && plen >= 8U) {
                uint16_t sport = n_rd16(pay + 0);
                uint16_t dport = n_rd16(pay + 2);
                uint16_t ulen  = n_rd16(pay + 4);
                if (ulen < 8U || ulen > plen) continue;
                uint8_t *ud = pay + 8;
                uint32_t udlen = (uint32_t)ulen - 8U;
                if (dport == 68 && sport == 67) handle_dhcp_rx(ud, udlen);
                else if (g_dns_wait && dport == g_dns_sport) handle_dns_rx(ud, udlen);
                else {
                    for (int i = 0; i < MAX_SOCKS; i++) {
                        k68_sock_t *s = &g_socks[i];
                        if (s->used && s->type == K68_SOCK_DGRAM && s->local_port == dport) {
                            sock_udp_push(s, src_ip, sport, ud, udlen);
                            break;
                        }
                    }
                }
            } else if (proto == IP_PROTO_TCP) {
                handle_tcp_rx(src_ip, dst_ip, pay, plen);
            }
        }
    }
    /* Flush any coalesced ACKs at end of poll batch */
    for (int i = 0; i < MAX_SOCKS; i++) {
        k68_sock_t *s = &g_socks[i];
        if (s->used && s->type == K68_SOCK_STREAM && !s->is_loopback && s->rx_unacked > 0 &&
            (s->state == TCP_ESTABLISHED || s->state == TCP_CLOSE_WAIT)) {
            send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                         s->snd_nxt, s->rcv_nxt, TCP_ACK, NULL, 0, tcp_rx_win(s));
            s->rx_unacked = 0;
        }
    }
#ifndef K68_NET_HOST_TEST
    /* Periodic TCP SYN retries, unacked TX retransmits (300 ms base), and TIME_WAIT expiry */
    uint64_t now = net_now_ms();
    for (int i = 0; i < MAX_SOCKS; i++) {
        k68_sock_t *s = &g_socks[i];
        if (!s->used || s->type != K68_SOCK_STREAM || s->is_loopback) continue;
        if (s->state == TCP_SYN_SENT && s->syn_nb && (now - s->last_tx_ms64) >= 400ULL) {
            if (s->syn_retries < 8) {
                send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                             s->snd_nxt, 0, TCP_SYN, NULL, 0, tcp_rx_win(s));
                s->syn_retries++;
                s->last_tx_ms64 = now;
            } else {
                s->so_error = 110; /* ETIMEDOUT */
                s->peer_rst = true;
                s->syn_nb = false;
                s->state = TCP_CLOSED;
            }
        } else if ((s->state == TCP_ESTABLISHED || s->state == TCP_CLOSE_WAIT || s->state == TCP_FIN_WAIT1) &&
                   s->tx_buf && s->tx_len > 0 && (now - s->last_tx_ms64) >= 300ULL) {
            uint32_t rlen = s->tx_len > 1400U ? 1400U : s->tx_len;
            send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                         s->tx_base_seq, s->rcv_nxt, TCP_ACK | TCP_PSH, s->tx_buf, rlen, tcp_rx_win(s));
            s->last_tx_ms64 = now;
        } else if (s->state == TCP_TIME_WAIT && now >= s->tw_expire_ms) {
            s->state = TCP_CLOSED;
        }
    }
#endif
}

/* ==================== DHCP, DNS, Ping, HTTP ==================== */
static void dhcp_send_pkt(uint8_t msg_type, uint32_t req_ip, uint32_t srv_ip) {
    uint8_t p[300];
    k68_memset(p, 0, sizeof(p));
    p[0] = 1; p[1] = 1; p[2] = 6; /* BOOTREQUEST, Ethernet */
    n_wr32(p + 4, g_dhcp_xid);
    n_wr16(p + 10, 0x8000U); /* broadcast reply flag */
    k68_memcpy(p + 28, g_net.mac, 6);
    n_wr32(p + 236, 0x63825363U);
    uint32_t o = 240;
    p[o++] = 53; p[o++] = 1; p[o++] = msg_type;
    if (req_ip) {
        p[o++] = 50; p[o++] = 4; n_wr32(p + o, req_ip); o += 4;
    }
    if (srv_ip) {
        p[o++] = 54; p[o++] = 4; n_wr32(p + o, srv_ip); o += 4;
    }
    p[o++] = 55; p[o++] = 3; p[o++] = 1; p[o++] = 3; p[o++] = 6; /* mask, gw, dns */
    p[o++] = 255;
    send_udp(0, 68, 0xFFFFFFFFU, 67, p, o);
}

int net_dhcp_acquire(uint32_t timeout_ms) {
    if (!g_net.present) return -1;
    g_dhcp_active = true;
    g_dhcp_stage = 1;
    g_dhcp_xid++;
    g_dhcp_offer_ip = 0;

#ifndef K68_NET_HOST_TEST
    uint64_t t0 = net_now_ms();
    uint64_t next_retry = 600;
#endif
    dhcp_send_pkt(1 /* DISCOVER */, 0, 0);
    bool sent_req = false;
    while (g_dhcp_stage < 3) {
        net_poll();
        if (g_dhcp_stage == 2 && !sent_req) {
            dhcp_send_pkt(3 /* REQUEST */, g_dhcp_offer_ip, g_dhcp_server_ip);
            sent_req = true;
        }
#ifdef K68_NET_HOST_TEST
        if (sent_req) { net_poll(); break; }
        break;
#else
        uint64_t dt = net_now_ms() - t0;
        if (dt >= timeout_ms) break;
        if (g_dhcp_stage == 1 && dt >= next_retry) {
            dhcp_send_pkt(1, 0, 0);
            next_retry = dt + 600;
        }
#endif
    }
    g_dhcp_active = false;
    if (g_dhcp_stage == 3 && g_net.ip_be) {
#ifndef K68_NET_HOST_TEST
        if (g_net.dns_be) {
            char rc[96];
            k68_snprintf(rc, sizeof(rc), "nameserver %u.%u.%u.%u\n",
                         (g_net.dns_be >> 24) & 0xFFU, (g_net.dns_be >> 16) & 0xFFU,
                         (g_net.dns_be >> 8) & 0xFFU, g_net.dns_be & 0xFFU);
            vfs_write_all("/etc/resolv.conf", rc, (uint32_t)k68_strlen(rc));
        }
#endif
        return 0;
    }
    return -1;
}

void net_set_static(uint32_t ip_be, uint32_t mask_be, uint32_t gw_be, uint32_t dns_be) {
    g_net.ip_be = ip_be;
    g_net.mask_be = mask_be;
    g_net.gw_be = gw_be;
    g_net.dns_be = dns_be;
    g_net.dhcp_ok = false;
#ifndef K68_NET_HOST_TEST
    if (dns_be) {
        char rc[96];
        k68_snprintf(rc, sizeof(rc), "nameserver %u.%u.%u.%u\n",
                     (dns_be >> 24) & 0xFFU, (dns_be >> 16) & 0xFFU,
                     (dns_be >> 8) & 0xFFU, dns_be & 0xFFU);
        vfs_write_all("/etc/resolv.conf", rc, (uint32_t)k68_strlen(rc));
    }
#endif
}

void net_get_info(k68_net_info_t *out) {
    if (!out) return;
#ifndef K68_NET_HOST_TEST
    if (g_net.present) {
        uint32_t st = pv_r32(KPV_NET_BASE + 0x00);
        g_net.link_up = (st & 2U) != 0;
    }
#endif
    *out = g_net;
}

void net_init(void) {
    k68_memset(&g_net, 0, sizeof(g_net));
    k68_memset(g_arp, 0, sizeof(g_arp));
    k68_memset(g_socks, 0, sizeof(g_socks));
    k68_memset(g_dns_cache, 0, sizeof(g_dns_cache));
    bsd_ext_init();
#ifndef K68_NET_HOST_TEST
    uint32_t st = pv_r32(KPV_NET_BASE + 0x00);
    if (!(st & 1U)) return;
    g_net.present = true;
    g_net.link_up = (st & 2U) != 0;
    uint32_t mlo = pv_r32(KPV_NET_BASE + 0x04);
    uint32_t mhi = pv_r32(KPV_NET_BASE + 0x08);
    g_net.mac[0] = (uint8_t)(mlo >> 24); g_net.mac[1] = (uint8_t)(mlo >> 16);
    g_net.mac[2] = (uint8_t)(mlo >> 8);  g_net.mac[3] = (uint8_t)(mlo);
    g_net.mac[4] = (uint8_t)(mhi >> 8);  g_net.mac[5] = (uint8_t)(mhi);
    if (net_dhcp_acquire(2500) == 0) {
        kcon_printf("[NET] DHCP OK: IP=%u.%u.%u.%u GW=%u.%u.%u.%u DNS=%u.%u.%u.%u MAC=%02x:%02x:%02x:%02x:%02x:%02x\n",
                    (g_net.ip_be>>24)&255, (g_net.ip_be>>16)&255, (g_net.ip_be>>8)&255, g_net.ip_be&255,
                    (g_net.gw_be>>24)&255, (g_net.gw_be>>16)&255, (g_net.gw_be>>8)&255, g_net.gw_be&255,
                    (g_net.dns_be>>24)&255, (g_net.dns_be>>16)&255, (g_net.dns_be>>8)&255, g_net.dns_be&255,
                    g_net.mac[0], g_net.mac[1], g_net.mac[2], g_net.mac[3], g_net.mac[4], g_net.mac[5]);
    } else {
        kcon_printf("[NET] NIC online (MAC=%02x:%02x:%02x:%02x:%02x:%02x, no DHCP lease)\n",
                    g_net.mac[0], g_net.mac[1], g_net.mac[2], g_net.mac[3], g_net.mac[4], g_net.mac[5]);
    }
#endif
}

static uint32_t parse_ipv4(const char *s, bool *ok) {
    if (ok) *ok = false;
    if (!s || !*s) return 0;
    uint32_t parts[4] = {0,0,0,0};
    int idx = 0;
    const char *p = s;
    while (*p && idx < 4) {
        if (*p < '0' || *p > '9') return 0;
        uint32_t v = 0;
        while (*p >= '0' && *p <= '9') { v = v * 10U + (uint32_t)(*p - '0'); p++; }
        if (v > 255U) return 0;
        parts[idx++] = v;
        if (*p == '.') p++;
        else if (*p == '\0') break;
        else return 0;
    }
    if (idx != 4 || *p != '\0') return 0;
    if (ok) *ok = true;
    return NET_IP4(parts[0], parts[1], parts[2], parts[3]);
}

#ifndef K68_NET_HOST_TEST
static bool hosts_lookup(const char *host, uint32_t *out_ip) {
    char buf[1024];
    uint32_t n = 0;
    if (vfs_read_all("/etc/hosts", buf, sizeof(buf) - 1, &n) != 0 || n == 0) return false;
    buf[n] = '\0';
    const char *p = buf;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;
        if (*p == '#') { while (*p && *p != '\n') p++; continue; }
        char ip_s[32]; size_t il = 0;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r' && il + 1 < sizeof(ip_s)) ip_s[il++] = *p++;
        ip_s[il] = '\0';
        bool ok = false;
        uint32_t ip = parse_ipv4(ip_s, &ok);
        while (*p && *p != '\n') {
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '#') { while (*p && *p != '\n') p++; break; }
            char hn[64]; size_t hl = 0;
            while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r' && hl + 1 < sizeof(hn)) hn[hl++] = *p++;
            hn[hl] = '\0';
            if (ok && hl && k68_stricmp(hn, host) == 0) {
                if (out_ip) *out_ip = ip;
                return true;
            }
        }
    }
    return false;
}
#endif

int net_dns_resolve(const char *host, uint32_t *out_ip_be) {
    if (!host || !*host || !out_ip_be) return -1;
    bool ok = false;
    uint32_t lit = parse_ipv4(host, &ok);
    if (ok) { *out_ip_be = lit; return 0; }
    if (k68_stricmp(host, "localhost") == 0 || k68_stricmp(host, g_hostname) == 0) {
        *out_ip_be = LOOPBACK_IP;
        return 0;
    }
#ifndef K68_NET_HOST_TEST
    if (hosts_lookup(host, out_ip_be)) return 0;
#endif
    int cr = dns_cache_get(host, out_ip_be);
    if (cr > 0) return 0;
    if (cr < 0) return -1;
    if (!g_net.present || !g_net.dns_be || !g_net.ip_be) return -1;

    uint8_t q[280];
    k68_memset(q, 0, sizeof(q));
    g_dns_id++;
    g_dns_sport = alloc_ephem_port();
    n_wr16(q + 0, g_dns_id);
    n_wr16(q + 2, 0x0100U); /* RD=1 */
    n_wr16(q + 4, 1);
    uint32_t o = 12U;
    const char *p = host;
    while (*p && o < 250U) {
        uint32_t lpos = o++;
        uint8_t l = 0;
        while (*p && *p != '.' && l < 63 && o < 255U) { q[o++] = (uint8_t)*p++; l++; }
        q[lpos] = l;
        if (*p == '.') p++;
    }
    q[o++] = 0;
    n_wr16(q + o, 1); o += 2; /* A */
    n_wr16(q + o, 1); o += 2; /* IN */

    g_dns_wait = true;
    g_dns_got = false;
    g_dns_result_ip = 0;
    g_dns_result_ttl = 60;
    send_udp(g_net.ip_be, g_dns_sport, g_net.dns_be, 53, q, o);

#ifndef K68_NET_HOST_TEST
    uint64_t t0 = net_now_ms();
    bool retried = false;
#endif
    for (int spin = 0; spin < 50000; spin++) {
        net_poll();
        if (g_dns_got) break;
#ifdef K68_NET_HOST_TEST
        if (spin > 50) break;
#else
        uint64_t dt = net_now_ms() - t0;
        if (!retried && dt >= 1000) {
            send_udp(g_net.ip_be, g_dns_sport, g_net.dns_be, 53, q, o);
            retried = true;
        }
        if (dt >= 3000) break;
#endif
    }
    g_dns_wait = false;
    if (g_dns_got) {
        if (g_dns_result_ip == 0) {
            dns_cache_put(host, 0, g_dns_result_ttl ? g_dns_result_ttl : 30U, true);
            return -1;
        }
        dns_cache_put(host, g_dns_result_ip, g_dns_result_ttl, false);
        *out_ip_be = g_dns_result_ip;
        return 0;
    }
    return -1;
}

int net_ping(uint32_t dst_ip_be, uint16_t seq, uint32_t timeout_ms, uint32_t *out_rtt_ms) {
    if (dst_ip_be == LOOPBACK_IP) {
        if (out_rtt_ms) *out_rtt_ms = 0;
        return 0;
    }
    if (!g_net.present || !g_net.ip_be) return -1;
    uint8_t pkt[40];
    k68_memset(pkt, 0, sizeof(pkt));
    pkt[0] = 8; pkt[1] = 0;
    n_wr16(pkt + 4, 0x6806U);
    n_wr16(pkt + 6, seq);
    for (int i = 8; i < 40; i++) pkt[i] = (uint8_t)('A' + (i - 8) % 26);
    n_wr16(pkt + 2, ip_checksum(pkt, 40));

    g_ping_got = false;
    g_last_ping_seq = 0xFFFF;
    uint64_t t0 = net_now_ms();
    if (send_ipv4(g_net.ip_be, dst_ip_be, IP_PROTO_ICMP, pkt, 40) != 0) return -1;
    while (!g_ping_got || g_last_ping_seq != seq) {
        net_poll();
#ifdef K68_NET_HOST_TEST
        break;
#else
        if ((net_now_ms() - t0) >= timeout_ms) return -1;
#endif
    }
    if (g_ping_got && g_last_ping_seq == seq) {
        if (out_rtt_ms) *out_rtt_ms = (uint32_t)(net_now_ms() - t0);
        return 0;
    }
    return -1;
}

/* ==================== Clean-Room bsdsocket.library v4.307 ==================== */
int bsd_socket(int domain, int type, int proto) {
    if (domain != K68_AF_INET) { bsd_mirror_errno(97); return -1; }
    if (type != K68_SOCK_STREAM && type != K68_SOCK_DGRAM) { bsd_mirror_errno(94); return -1; }
    int s = sock_alloc_slot(type, proto ? proto : (type == K68_SOCK_STREAM ? K68_IPPROTO_TCP : K68_IPPROTO_UDP));
    if (s < 0) { bsd_mirror_errno(24); return -1; }
    bsd_mirror_errno(0);
    return s;
}

int bsd_bind(int sid, const void *addr, uint32_t addrlen) {
    k68_sock_t *s = sock_get(sid);
    if (!s || !addr || addrlen < 8U) { bsd_mirror_errno(22); return -1; }
    const uint8_t *a = (const uint8_t *)addr;
    uint16_t port = n_rd16(a + 2);
    uint32_t ip   = n_rd32(a + 4);
    if (port == 0) port = alloc_ephem_port();
    for (int i = 0; i < MAX_SOCKS; i++) {
        k68_sock_t *o = &g_socks[i];
        if (i == sid || !o->used || o->type != s->type || o->local_port != port) continue;
        if (o->local_ip != 0 && ip != 0 && o->local_ip != ip) continue;
        if (s->type == K68_SOCK_STREAM) {
            bool active = (o->state != TCP_FIN_WAIT1 && o->state != TCP_LAST_ACK);
            if ((o->local_ip == ip && active) || !(s->reuseaddr && o->reuseaddr)) {
                bsd_mirror_errno(98); /* EADDRINUSE */
                return -1;
            }
        } else {
            if (!(s->reuseaddr && o->reuseaddr)) {
                bsd_mirror_errno(98); /* EADDRINUSE */
                return -1;
            }
        }
    }
    s->local_port = port;
    s->local_ip   = ip;
    bsd_mirror_errno(0);
    return 0;
}

int bsd_listen(int sid, int backlog) {
    (void)backlog;
    k68_sock_t *s = sock_get(sid);
    if (!s || s->type != K68_SOCK_STREAM) { bsd_mirror_errno(95); return -1; }
    s->state = TCP_LISTEN;
    bsd_mirror_errno(0);
    return 0;
}

int bsd_accept_nb(int sid, void *addr, uint32_t *addrlen) {
    k68_sock_t *ls = sock_get(sid);
    if (!ls || ls->state != TCP_LISTEN) { bsd_mirror_errno(22); return -1; }
    net_poll();
    if (ls->accept_cnt == 0) { bsd_mirror_errno(11); return -1; }
    int cid = ls->accept_q[ls->accept_head];
    ls->accept_head = (ls->accept_head + 1) % ACCEPT_Q_CAP;
    ls->accept_cnt--;
    k68_sock_t *ch = sock_get(cid);
    if (ch && addr && addrlen && *addrlen >= 16U) {
        uint8_t *a = (uint8_t *)addr;
        k68_memset(a, 0, 16);
        n_wr16(a + 0, K68_AF_INET);
        n_wr16(a + 2, ch->remote_port);
        n_wr32(a + 4, ch->remote_ip);
        *addrlen = 16U;
    }
    bsd_mirror_errno(0);
    return cid;
}

int bsd_accept(int sid, void *addr, uint32_t *addrlen) {
    k68_sock_t *ls = sock_get(sid);
    if (!ls || ls->state != TCP_LISTEN) { bsd_mirror_errno(22); return -1; }
#ifndef K68_NET_HOST_TEST
    uint64_t t0 = net_now_ms();
    uint32_t lim = ls->rcvtimeo_ms ? ls->rcvtimeo_ms : 5000U;
#endif
    while (ls->accept_cnt == 0) {
        net_poll();
        if (ls->nonblock) { bsd_mirror_errno(11); return -1; }
#ifdef K68_NET_HOST_TEST
        bsd_mirror_errno(11); return -1;
#else
        if ((net_now_ms() - t0) >= lim) { bsd_mirror_errno(110); return -1; }
#endif
    }
    return bsd_accept_nb(sid, addr, addrlen);
}

int bsd_connect(int sid, const void *addr, uint32_t addrlen) {
    k68_sock_t *s = sock_get(sid);
    if (!s || !addr || addrlen < 8U) { bsd_mirror_errno(22); return -1; }
    const uint8_t *a = (const uint8_t *)addr;
    uint16_t dport = n_rd16(a + 2);
    uint32_t dip   = n_rd32(a + 4);

    if (s->type == K68_SOCK_DGRAM) {
        s->remote_ip = dip;
        s->remote_port = dport;
        if (s->local_port == 0) s->local_port = alloc_ephem_port();
        s->local_ip = (dip == LOOPBACK_IP) ? LOOPBACK_IP : g_net.ip_be;
        bsd_mirror_errno(0);
        return 0;
    }

    if (s->state == TCP_SYN_SENT) { bsd_mirror_errno(114); return -1; } /* EALREADY */
    if (s->state == TCP_ESTABLISHED) { bsd_mirror_errno(106); return -1; } /* EISCONN */

    s->remote_ip = dip;
    s->remote_port = dport;
    if (s->local_port == 0) s->local_port = alloc_ephem_port();

    /* Loopback fast-path */
    if (dip == LOOPBACK_IP || (g_net.ip_be && dip == g_net.ip_be)) {
        for (int i = 0; i < MAX_SOCKS; i++) {
            k68_sock_t *ls = &g_socks[i];
            if (ls->used && ls->type == K68_SOCK_STREAM && ls->state == TCP_LISTEN &&
                ls->local_port == dport) {
                int cid = sock_alloc_slot(K68_SOCK_STREAM, K68_IPPROTO_TCP);
                if (cid < 0) { bsd_mirror_errno(24); return -1; }
                k68_sock_t *ch = &g_socks[cid];
                ch->is_loopback = true;
                ch->loop_peer = sid;
                ch->local_ip = dip; ch->local_port = dport;
                ch->remote_ip = LOOPBACK_IP; ch->remote_port = s->local_port;
                ch->state = TCP_ESTABLISHED;
                s->is_loopback = true;
                s->loop_peer = cid;
                s->local_ip = LOOPBACK_IP;
                s->state = TCP_ESTABLISHED;
                sock_accept_push(ls, cid);
                bsd_mirror_errno(0);
                return 0;
            }
        }
        bsd_mirror_errno(111); /* ECONNREFUSED */
        return -1;
    }

    if (!g_net.present || !g_net.ip_be) { bsd_mirror_errno(101); return -1; }
    s->local_ip = g_net.ip_be;
    s->snd_nxt = initial_seq();
    s->snd_una = s->snd_nxt;
    s->snd_wnd = 8192U;
    s->state = TCP_SYN_SENT;
    s->peer_rst = false;
    s->peer_fin = false;
    s->so_error = 0;

    if (s->nonblock) {
        send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                     s->snd_nxt, 0, TCP_SYN, NULL, 0, tcp_rx_win(s));
        s->syn_nb = true;
        s->syn_retries = 1;
        s->last_tx_ms64 = net_now_ms();
        bsd_mirror_errno(115); /* EINPROGRESS */
        return -1;
    }

    s->syn_nb = false;
    for (int retry = 0; retry < 6; retry++) {
        send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                     s->snd_nxt, 0, TCP_SYN, NULL, 0, tcp_rx_win(s));
#ifndef K68_NET_HOST_TEST
        uint64_t t0 = net_now_ms();
#endif
        while (s->state == TCP_SYN_SENT && !s->peer_rst) {
            net_poll();
#ifdef K68_NET_HOST_TEST
            break;
#else
            if ((net_now_ms() - t0) >= 400) break;
#endif
        }
        if (s->state == TCP_ESTABLISHED) {
            bsd_mirror_errno(0);
            return 0;
        }
        if (s->peer_rst) { bsd_mirror_errno(s->so_error ? s->so_error : 111); return -1; }
#ifdef K68_NET_HOST_TEST
        break;
#endif
    }
    s->state = TCP_CLOSED;
    bsd_mirror_errno(110); /* ETIMEDOUT */
    return -1;
}

int bsd_sendto(int sid, const void *buf, uint32_t len, uint32_t flags,
               const void *to, uint32_t tolen) {
    k68_sock_t *s = sock_get(sid);
    if (!s || !buf) { bsd_mirror_errno(9); return -1; }
    if (s->shut_wr) { bsd_mirror_errno(32); return -1; }
    if (s->type == K68_SOCK_DGRAM) {
        if (len > 1472U) { bsd_mirror_errno(90); return -1; } /* EMSGSIZE */
        uint32_t dip = s->remote_ip;
        uint16_t dport = s->remote_port;
        if (to && tolen >= 8U) {
            const uint8_t *a = (const uint8_t *)to;
            dport = n_rd16(a + 2);
            dip = n_rd32(a + 4);
        }
        if (s->local_port == 0) s->local_port = alloc_ephem_port();
        if (dip == LOOPBACK_IP) {
            for (int i = 0; i < MAX_SOCKS; i++) {
                k68_sock_t *d = &g_socks[i];
                if (d->used && d->type == K68_SOCK_DGRAM && d->local_port == dport) {
                    sock_udp_push(d, LOOPBACK_IP, s->local_port, (const uint8_t *)buf, len);
                    break;
                }
            }
            bsd_mirror_errno(0);
            return (int)len;
        }
        if (!g_net.present || !g_net.ip_be) { bsd_mirror_errno(101); return -1; }
        bsd_mirror_errno(0);
        return (send_udp(g_net.ip_be, s->local_port, dip, dport, (const uint8_t *)buf, len) == 0) ? (int)len : -1;
    }

    /* TCP stream */
    if (s->state != TCP_ESTABLISHED && s->state != TCP_CLOSE_WAIT) { bsd_mirror_errno(107); return -1; }
    if (s->is_loopback) {
        k68_sock_t *peer = sock_get(s->loop_peer);
        if (!peer || peer->shut_rd) { bsd_mirror_errno(32); return -1; }
        if (len > (SOCK_RX_CAP - peer->rx_cnt)) {
            if (s->nonblock || (flags & K68_MSG_DONTWAIT)) { bsd_mirror_errno(11); return -1; }
        }
        uint32_t space = SOCK_RX_CAP - peer->rx_cnt;
        uint32_t take = len < space ? len : space;
        sock_rx_push(peer, (const uint8_t *)buf, take);
        bsd_mirror_errno(0);
        return (int)take;
    }
    const uint8_t *p = (const uint8_t *)buf;
    uint32_t sent = 0;
    bool nb = s->nonblock || ((flags & K68_MSG_DONTWAIT) != 0);
    while (sent < len) {
        uint32_t max_flight = (s->snd_wnd > 0 && s->snd_wnd < TCP_TX_CAP) ? s->snd_wnd : TCP_TX_CAP;
        if (max_flight < 1400U) max_flight = 1400U;
        uint32_t in_flight = (uint32_t)(s->snd_nxt - s->snd_una);
        uint32_t avail = (max_flight > in_flight) ? (max_flight - in_flight) : 0U;
#ifndef K68_NET_HOST_TEST
        if (s->state == TCP_ESTABLISHED && !s->peer_rst && avail == 0U) {
            if (nb) {
                if (sent > 0) break;
                bsd_mirror_errno(11); /* EAGAIN */
                return -1;
            }
            uint64_t pt0 = net_now_ms();
            while (avail == 0U && s->state == TCP_ESTABLISHED && !s->peer_rst &&
                   (net_now_ms() - pt0) < 600ULL) {
                net_poll();
                max_flight = (s->snd_wnd > 0 && s->snd_wnd < TCP_TX_CAP) ? s->snd_wnd : TCP_TX_CAP;
                if (max_flight < 1400U) max_flight = 1400U;
                in_flight = (uint32_t)(s->snd_nxt - s->snd_una);
                avail = (max_flight > in_flight) ? (max_flight - in_flight) : 0U;
            }
            if (s->peer_rst || avail == 0U) break;
        }
#endif
        (void)nb;
        uint32_t ch = (len - sent) > 1400U ? 1400U : (len - sent);
        if (avail > 0U && ch > avail) ch = avail;
        if (send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                         s->snd_nxt, s->rcv_nxt, TCP_ACK | TCP_PSH, p + sent, ch, tcp_rx_win(s)) != 0) {
            break;
        }
        tcp_tx_record(s, s->snd_nxt, p + sent, ch);
        s->last_tx_ms64 = net_now_ms();
        s->snd_nxt += ch;
        sent += ch;
    }
    bsd_mirror_errno(sent > 0 ? 0 : 5);
    return sent > 0 ? (int)sent : -1;
}

int bsd_send(int sid, const void *buf, uint32_t len, uint32_t flags) {
    return bsd_sendto(sid, buf, len, flags, NULL, 0);
}

int bsd_recvfrom_nb(int sid, void *buf, uint32_t len, uint32_t flags,
                    void *from, uint32_t *fromlen) {
    k68_sock_t *s = sock_get(sid);
    if (!s || !buf) { bsd_mirror_errno(9); return -1; }
    if (s->shut_rd) { bsd_mirror_errno(0); return 0; }
    net_poll();
    if (s->rx_cnt == 0) {
        if (s->type == K68_SOCK_STREAM &&
            (s->peer_fin || s->peer_rst || s->state == TCP_CLOSED || s->state == TCP_CLOSE_WAIT)) {
            bsd_mirror_errno(0);
            return 0; /* EOF */
        }
        bsd_mirror_errno(11); /* EAGAIN */
        return -1;
    }
    bool peek = ((flags & K68_MSG_PEEK) != 0);
    uint16_t old_win = tcp_rx_win(s);
    uint32_t got = 0;
    uint32_t src_ip = s->remote_ip;
    uint16_t src_port = s->remote_port;
    if (s->type == K68_SOCK_DGRAM) {
        got = sock_udp_pop(s, &src_ip, &src_port, (uint8_t *)buf, len, peek);
    } else {
        got = peek ? sock_rx_peek(s, (uint8_t *)buf, len) : sock_rx_pop(s, (uint8_t *)buf, len);
        if (!peek && !s->is_loopback && got > 0 &&
            (s->state == TCP_ESTABLISHED || s->state == TCP_CLOSE_WAIT)) {
            uint16_t new_win = tcp_rx_win(s);
            if (old_win < 8192U && new_win >= 16384U) {
                send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                             s->snd_nxt, s->rcv_nxt, TCP_ACK, NULL, 0, new_win);
            }
        }
    }
    if (from && fromlen && *fromlen >= 16U) {
        uint8_t *a = (uint8_t *)from;
        k68_memset(a, 0, 16);
        n_wr16(a + 0, K68_AF_INET);
        n_wr16(a + 2, src_port);
        n_wr32(a + 4, src_ip);
        *fromlen = 16U;
    }
    bsd_mirror_errno(0);
    return (int)got;
}

int bsd_recvfrom(int sid, void *buf, uint32_t len, uint32_t flags,
                 void *from, uint32_t *fromlen) {
    k68_sock_t *s = sock_get(sid);
    if (!s || !buf) { bsd_mirror_errno(9); return -1; }
    bool nb = s->nonblock || ((flags & K68_MSG_DONTWAIT) != 0);
#ifndef K68_NET_HOST_TEST
    uint64_t t0 = net_now_ms();
    uint32_t lim = s->rcvtimeo_ms ? s->rcvtimeo_ms : 5000U;
#endif
    for (;;) {
        int rc = bsd_recvfrom_nb(sid, buf, len, flags, from, fromlen);
        if (rc >= 0 || g_bsd_errno != 11) return rc;
        if (nb) return -1;
#ifdef K68_NET_HOST_TEST
        return 0;
#else
        if ((net_now_ms() - t0) >= lim) { bsd_mirror_errno(11); return -1; }
#endif
    }
}

int bsd_recv(int sid, void *buf, uint32_t len, uint32_t flags) {
    return bsd_recvfrom(sid, buf, len, flags, NULL, NULL);
}

int bsd_shutdown(int sid, int how) {
    k68_sock_t *s = sock_get(sid);
    if (!s) { bsd_mirror_errno(9); return -1; }
    if (how < 0 || how > 2) { bsd_mirror_errno(22); return -1; }
    if (how == 0 || how == 2) s->shut_rd = true;
    if (how == 1 || how == 2) {
        s->shut_wr = true;
        if (s->type == K68_SOCK_STREAM) {
            if (s->is_loopback) {
                k68_sock_t *peer = sock_get(s->loop_peer);
                if (peer) peer->peer_fin = true;
            } else if (s->state == TCP_ESTABLISHED || s->state == TCP_CLOSE_WAIT) {
                send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                             s->snd_nxt, s->rcv_nxt, TCP_FIN | TCP_ACK, NULL, 0, tcp_rx_win(s));
                s->snd_nxt++;
                s->state = (s->state == TCP_CLOSE_WAIT) ? TCP_LAST_ACK : TCP_FIN_WAIT1;
            }
        }
    }
    bsd_mirror_errno(0);
    return 0;
}

int bsd_close_socket(int sid) {
    k68_sock_t *s = sock_get(sid);
    if (!s) { bsd_mirror_errno(9); return -1; }
    if (s->type == K68_SOCK_STREAM) {
        if (s->is_loopback) {
            k68_sock_t *peer = sock_get(s->loop_peer);
            if (peer) { peer->peer_fin = true; peer->loop_peer = -1; }
        } else if (s->state == TCP_ESTABLISHED || s->state == TCP_CLOSE_WAIT) {
            send_tcp_seg(s->local_ip, s->local_port, s->remote_ip, s->remote_port,
                         s->snd_nxt, s->rcv_nxt, TCP_FIN | TCP_ACK, NULL, 0, tcp_rx_win(s));
            s->snd_nxt++;
        }
    }
    if (s->rx_buf) { k68_free(s->rx_buf); s->rx_buf = NULL; }
    if (s->ooo)    { k68_free(s->ooo);    s->ooo = NULL; }
    if (s->tx_buf) { k68_free(s->tx_buf); s->tx_buf = NULL; }
    k68_memset(s, 0, sizeof(*s));
    s->loop_peer = -1;
    bsd_mirror_errno(0);
    return 0;
}

int bsd_setsockopt(int sid, int level, int optname, const void *optval, uint32_t optlen) {
    k68_sock_t *s = sock_get(sid);
    if (!s) { bsd_mirror_errno(9); return -1; }
    uint32_t v = 0;
    if (optval && optlen >= 4U) v = n_rd32((const uint8_t *)optval);
    if (level == 1 /* SOL_SOCKET */) {
        if (optname == 2 /* SO_REUSEADDR */) s->reuseaddr = (v != 0);
        else if (optname == 6 /* SO_BROADCAST */) s->broadcast = (v != 0);
        else if (optname == 7 || optname == 8) { /* SO_SNDBUF / SO_RCVBUF accepted */ }
        else if (optname == 9 /* SO_KEEPALIVE */) s->keepalive = (v != 0);
        else if ((optname == 20 /* SO_RCVTIMEO */ || optname == 21 /* SO_SNDTIMEO */) && optval && optlen >= 8U) {
            uint32_t sec = n_rd32((const uint8_t *)optval);
            uint32_t usec = n_rd32((const uint8_t *)optval + 4);
            uint32_t ms = sec * 1000U + usec / 1000U;
            if (optname == 20) s->rcvtimeo_ms = ms; else s->sndtimeo_ms = ms;
        }
    } else if (level == 0 /* IPPROTO_IP */ && optname == 2 /* IP_TTL */) {
        s->ip_ttl = v ? v : 64U;
    } else if (level == K68_IPPROTO_TCP) {
        if (optname == 1 /* TCP_NODELAY */) s->tcp_nodelay = (v != 0);
        else if (optname == 4 /* TCP_KEEPIDLE */) s->tcp_keepidle = v;
        else if (optname == 5 /* TCP_KEEPINTVL */) s->tcp_keepintvl = v;
        else if (optname == 6 /* TCP_KEEPCNT */) s->tcp_keepcnt = v;
    }
    bsd_mirror_errno(0);
    return 0;
}

int bsd_getsockopt(int sid, int level, int optname, void *optval, uint32_t *optlen) {
    k68_sock_t *s = sock_get(sid);
    if (!s) { bsd_mirror_errno(9); return -1; }
    if (!optval || !optlen) { bsd_mirror_errno(14); return -1; }
    uint32_t out = 0;
    if (level == 1 /* SOL_SOCKET */) {
        if (optname == 2 /* SO_REUSEADDR */) out = s->reuseaddr ? 1U : 0U;
        else if (optname == 3 /* SO_TYPE */) out = (uint32_t)s->type;
        else if (optname == 4 /* SO_ERROR */) { out = (uint32_t)s->so_error; s->so_error = 0; }
        else if (optname == 6 /* SO_BROADCAST */) out = s->broadcast ? 1U : 0U;
        else if (optname == 7 /* SO_SNDBUF */ || optname == 8 /* SO_RCVBUF */) out = SOCK_RX_CAP;
        else if (optname == 9 /* SO_KEEPALIVE */) out = s->keepalive ? 1U : 0U;
        else if (optname == 30 /* SO_ACCEPTCONN */) out = (s->state == TCP_LISTEN) ? 1U : 0U;
        else if ((optname == 20 || optname == 21) && *optlen >= 8U) {
            uint32_t ms = (optname == 20) ? s->rcvtimeo_ms : s->sndtimeo_ms;
            n_wr32((uint8_t *)optval, ms / 1000U);
            n_wr32((uint8_t *)optval + 4, (ms % 1000U) * 1000U);
            *optlen = 8U;
            bsd_mirror_errno(0);
            return 0;
        }
    } else if (level == 0 /* IPPROTO_IP */ && optname == 2 /* IP_TTL */) {
        out = s->ip_ttl ? s->ip_ttl : 64U;
    } else if (level == K68_IPPROTO_TCP) {
        if (optname == 1) out = s->tcp_nodelay ? 1U : 0U;
        else if (optname == 4) out = s->tcp_keepidle;
        else if (optname == 5) out = s->tcp_keepintvl;
        else if (optname == 6) out = s->tcp_keepcnt;
    }
    if (*optlen >= 4U) {
        n_wr32((uint8_t *)optval, out);
        *optlen = 4U;
    }
    bsd_mirror_errno(0);
    return 0;
}

int bsd_getsockname(int sid, void *addr, uint32_t *addrlen) {
    k68_sock_t *s = sock_get(sid);
    if (!s || !addr || !addrlen || *addrlen < 16U) { bsd_mirror_errno(22); return -1; }
    uint8_t *a = (uint8_t *)addr; k68_memset(a, 0, 16);
    n_wr16(a + 0, K68_AF_INET); n_wr16(a + 2, s->local_port); n_wr32(a + 4, s->local_ip);
    *addrlen = 16U;
    bsd_mirror_errno(0);
    return 0;
}
int bsd_getpeername(int sid, void *addr, uint32_t *addrlen) {
    k68_sock_t *s = sock_get(sid);
    if (!s || !addr || !addrlen || *addrlen < 16U) { bsd_mirror_errno(22); return -1; }
    uint8_t *a = (uint8_t *)addr; k68_memset(a, 0, 16);
    n_wr16(a + 0, K68_AF_INET); n_wr16(a + 2, s->remote_port); n_wr32(a + 4, s->remote_ip);
    *addrlen = 16U;
    bsd_mirror_errno(0);
    return 0;
}
int bsd_ioctl_socket(int sid, uint32_t req, void *argp) {
    k68_sock_t *s = sock_get(sid);
    if (!s) { bsd_mirror_errno(9); return -1; }
    if (req == 0x5421U || req == 0x8004667EU) { /* FIONBIO */
        s->nonblock = argp ? (*(const uint32_t *)argp != 0) : false;
        bsd_mirror_errno(0);
        return 0;
    }
    if (req == 0x541BU || req == 0x4004667FU) { /* FIONREAD */
        net_poll();
        if (argp) *(uint32_t *)argp = (s->type == K68_SOCK_DGRAM) ? sock_udp_peek_len(s) : s->rx_cnt;
        bsd_mirror_errno(0);
        return 0;
    }
    if (req == 0x40047307U) { /* SIOCATMARK */
        if (argp) *(uint32_t *)argp = 0;
        bsd_mirror_errno(0);
        return 0;
    }
    return bsd_ext_ioctl_if(sid, req, argp);
}
int bsd_errno(void) { return g_bsd_errno; }
int bsd_poll_events(int sid) {
    k68_sock_t *s = sock_get(sid);
    if (!s) return 0x20; /* POLLNVAL */
    net_poll();
    int ev = 0;
    if (s->rx_cnt > 0 || s->accept_cnt > 0 || s->peer_fin || s->shut_rd ||
        (s->type == K68_SOCK_STREAM && s->state == TCP_CLOSED && s->so_error != 0)) {
        ev |= 0x01; /* POLLIN */
    }
    if (s->peer_rst || s->so_error != 0) {
        ev |= 0x1C; /* POLLERR | POLLHUP | POLLOUT */
    } else if (!s->shut_wr) {
        if (s->type == K68_SOCK_DGRAM) {
            ev |= 0x04; /* POLLOUT */
        } else if (s->state == TCP_ESTABLISHED || s->state == TCP_CLOSE_WAIT) {
            if (!s->is_loopback || (sock_get(s->loop_peer) && sock_get(s->loop_peer)->rx_cnt < SOCK_RX_CAP)) {
                ev |= 0x04; /* POLLOUT */
            }
        }
    }
    if (s->peer_fin) ev |= 0x10; /* POLLHUP */
    return ev;
}
int bsd_poll_readable(int sid) {
    return (bsd_poll_events(sid) & 0x19) ? 1 : 0;
}
int bsd_set_nonblock(int sid, bool nb) {
    k68_sock_t *s = sock_get(sid);
    if (!s) return -1;
    s->nonblock = nb;
    return 0;
}
int bsd_bytes_avail(int sid) {
    k68_sock_t *s = sock_get(sid);
    if (!s) return 0;
    net_poll();
    return (s->type == K68_SOCK_DGRAM) ? (int)sock_udp_peek_len(s) : (int)s->rx_cnt;
}

uint32_t bsd_inet_addr(const char *cp) {
    bool ok = false;
    uint32_t ip = parse_ipv4(cp, &ok);
    return ok ? ip : 0xFFFFFFFFU;
}

char *bsd_inet_ntoa(uint32_t in_be) {
    k68_snprintf(g_ntoa_buf, sizeof(g_ntoa_buf), "%u.%u.%u.%u",
                 (in_be >> 24) & 255U, (in_be >> 16) & 255U,
                 (in_be >> 8) & 255U, in_be & 255U);
    return g_ntoa_buf;
}

void *bsd_gethostbyname(const char *name) {
    uint32_t ip = 0;
    if (net_dns_resolve(name, &ip) != 0) return NULL;
    k68_strncpy(g_hostent_name, name, sizeof(g_hostent_name) - 1);
    n_wr32(g_hostent_ip, ip);
    g_hostent_addr_list[0] = (uint32_t)(uintptr_t)g_hostent_ip;
    g_hostent_addr_list[1] = 0;
    /* m68k struct hostent layout: h_name(4), h_aliases(4), h_addrtype(4), h_length(4), h_addr_list(4) */
    g_hostent_blob[0] = (uint32_t)(uintptr_t)g_hostent_name;
    g_hostent_blob[1] = 0;
    g_hostent_blob[2] = K68_AF_INET;
    g_hostent_blob[3] = 4;
    g_hostent_blob[4] = (uint32_t)(uintptr_t)g_hostent_addr_list;
    return g_hostent_blob;
}

int bsd_gethostname(char *buf, int len) {
    if (!buf || len <= 0) return -1;
    k68_strncpy(buf, g_hostname, (size_t)(len - 1));
    buf[len - 1] = '\0';
    return 0;
}

uint32_t bsd_gethostid(void) {
    return g_net.ip_be ? g_net.ip_be : LOOPBACK_IP;
}

/* ==================== HTTP/1.0 GET ==================== */
int net_http_get(const char *url, char *out_buf, uint32_t max_len, uint32_t *out_len, int *out_status) {
    if (out_len) *out_len = 0;
    if (out_status) *out_status = 0;
    if (!url || !out_buf || max_len == 0) return -1;
    const char *p = url;
    if (p[0]=='h' && p[1]=='t' && p[2]=='t' && p[3]=='p' && p[4]==':' && p[5]=='/' && p[6]=='/') p += 7;
    char host[128]; uint32_t hi = 0;
    while (*p && *p != ':' && *p != '/' && hi < sizeof(host) - 1) host[hi++] = *p++;
    host[hi] = '\0';
    uint16_t port = 80;
    if (*p == ':') {
        p++;
        port = 0;
        while (*p >= '0' && *p <= '9') { port = (uint16_t)(port * 10U + (uint16_t)(*p - '0')); p++; }
        if (port == 0) port = 80;
    }
    const char *path = (*p == '/') ? p : "/";

    uint32_t ip = 0;
    if (net_dns_resolve(host, &ip) != 0) return -2;
    int s = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    if (s < 0) return -3;
    uint8_t sa[16]; k68_memset(sa, 0, sizeof(sa));
    n_wr16(sa + 0, K68_AF_INET); n_wr16(sa + 2, port); n_wr32(sa + 4, ip);
    if (bsd_connect(s, sa, sizeof(sa)) != 0) { bsd_close_socket(s); return -4; }

    char req[384];
    k68_snprintf(req, sizeof(req),
                 "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\nUser-Agent: AmigaOS68k-WGet/1.0\r\n\r\n",
                 path, host);
    bsd_send(s, req, (uint32_t)k68_strlen(req), 0);

    uint32_t tot = 0;
    while (tot + 1 < max_len) {
        int r = bsd_recv(s, out_buf + tot, max_len - 1 - tot, 0);
        if (r <= 0) break;
        tot += (uint32_t)r;
    }
    out_buf[tot] = '\0';
    bsd_close_socket(s);

    if (out_status && tot >= 12 && out_buf[0] == 'H' && out_buf[1] == 'T' && out_buf[2] == 'T' && out_buf[3] == 'P') {
        const char *sp = out_buf;
        while (*sp && *sp != ' ') sp++;
        if (*sp == ' ') *out_status = k68_atoi(sp + 1);
    }
    if (out_len) *out_len = tot;
    return 0;
}

/* ==================== AmigaDOS CLI Commands ==================== */
static void ntok(const char **p, char *out, size_t mx) {
    while (**p == ' ' || **p == '\t') (*p)++;
    size_t i = 0;
    while (**p && **p != ' ' && **p != '\t' && i + 1 < mx) out[i++] = *(*p)++;
    out[i] = '\0';
}

int cmd_ifconfig(const char *args) {
    const char *p = args ? args : "";
    char t1[48], t2[48], t3[48], t4[48];
    ntok(&p, t1, sizeof(t1));
    if (t1[0]) {
        if (k68_stricmp(t1, "DHCP") == 0) {
            if (net_dhcp_acquire(3000) == 0) {
                kcon_printf("eth0: DHCP lease acquired -> %s\n", bsd_inet_ntoa(g_net.ip_be));
                return 0;
            }
            kcon_puts("IfConfig: DHCP failed\n");
            return 10;
        }
        bool ok = false;
        uint32_t ip = parse_ipv4(t1, &ok);
        if (!ok) { kcon_puts("Usage: IfConfig [DHCP | <ip> [mask] [gw] [dns]]\n"); return 10; }
        ntok(&p, t2, sizeof(t2)); ntok(&p, t3, sizeof(t3)); ntok(&p, t4, sizeof(t4));
        uint32_t mk = t2[0] ? bsd_inet_addr(t2) : NET_IP4(255,255,255,0);
        uint32_t gw = t3[0] ? bsd_inet_addr(t3) : 0;
        uint32_t dn = t4[0] ? bsd_inet_addr(t4) : 0;
        net_set_static(ip, mk, gw, dn);
        return 0;
    }
    k68_net_info_t ni;
    net_get_info(&ni);
    if (!ni.present) {
        kcon_puts("eth0: no NIC detected (lo0: 127.0.0.1/8 UP)\n");
        return 0;
    }
    kcon_printf("eth0: flags=<%s> MAC %02x:%02x:%02x:%02x:%02x:%02x\n",
                ni.link_up ? "UP,RUNNING" : "DOWN",
                ni.mac[0], ni.mac[1], ni.mac[2], ni.mac[3], ni.mac[4], ni.mac[5]);
    kcon_printf("      inet %u.%u.%u.%u  netmask %u.%u.%u.%u  gw %u.%u.%u.%u  dns %u.%u.%u.%u%s\n",
                (ni.ip_be>>24)&255, (ni.ip_be>>16)&255, (ni.ip_be>>8)&255, ni.ip_be&255,
                (ni.mask_be>>24)&255, (ni.mask_be>>16)&255, (ni.mask_be>>8)&255, ni.mask_be&255,
                (ni.gw_be>>24)&255, (ni.gw_be>>16)&255, (ni.gw_be>>8)&255, ni.gw_be&255,
                (ni.dns_be>>24)&255, (ni.dns_be>>16)&255, (ni.dns_be>>8)&255, ni.dns_be&255,
                ni.dhcp_ok ? " [DHCP]" : "");
    kcon_printf("      TX packets %u (%u B)  RX packets %u (%u B)\n",
                ni.tx_pkts, ni.tx_bytes, ni.rx_pkts, ni.rx_bytes);
    kcon_puts("lo0:  flags=<UP,LOOPBACK> inet 127.0.0.1  netmask 255.0.0.0\n");
    return 0;
}

int cmd_ping(const char *args) {
    const char *p = args ? args : "";
    char host[128], cnt_s[16];
    ntok(&p, host, sizeof(host));
    ntok(&p, cnt_s, sizeof(cnt_s));
    if (!host[0]) { kcon_puts("Usage: Ping <host|ip> [count]\n"); return 10; }
    int count = cnt_s[0] ? k68_atoi(cnt_s) : 4;
    if (count < 1) count = 1;
    if (count > 20) count = 20;

    uint32_t ip = 0;
    if (net_dns_resolve(host, &ip) != 0) {
        kcon_printf("Ping: cannot resolve '%s'\n", host);
        return 10;
    }
    kcon_printf("PING %s (%u.%u.%u.%u): 32 data bytes\n", host,
                (ip>>24)&255, (ip>>16)&255, (ip>>8)&255, ip&255);
    int rx = 0;
    for (int i = 0; i < count; i++) {
        uint32_t rtt = 0;
        if (net_ping(ip, (uint16_t)(i + 1), 1500, &rtt) == 0) {
            rx++;
            kcon_printf("40 bytes from %u.%u.%u.%u: icmp_seq=%d time=%u ms\n",
                        (ip>>24)&255, (ip>>16)&255, (ip>>8)&255, ip&255, i + 1, rtt);
        } else {
            kcon_printf("Request timed out for icmp_seq=%d\n", i + 1);
        }
        if (i + 1 < count) net_delay_ms(100);
    }
    int loss = ((count - rx) * 100) / count;
    kcon_printf("--- %s ping statistics: %d transmitted, %d received, %d%% packet loss ---\n",
                host, count, rx, loss);
    return rx > 0 ? 0 : 10;
}

int cmd_netstat(const char *args) {
    (void)args;
    static const char *st_names[] = {
        "CLOSED", "LISTEN", "SYN_SENT", "SYN_RECV",
        "ESTABLISHED", "CLOSE_WAIT", "FIN_WAIT1", "LAST_ACK",
        "FIN_WAIT2", "TIME_WAIT"
    };
    kcon_puts("Active Internet connections (bsdsocket.library v4.307):\n");
    kcon_puts("Proto  Local                   Remote                  State\n");
    int cnt = 0;
    for (int i = 0; i < MAX_SOCKS; i++) {
        k68_sock_t *s = &g_socks[i];
        if (!s->used) continue;
        cnt++;
        int sti = (s->state >= 0 && s->state < 10) ? s->state : 0;
        kcon_printf("%-5s  %u.%u.%u.%u:%-5u  %u.%u.%u.%u:%-5u  %s\n",
                    s->type == K68_SOCK_STREAM ? "tcp" : "udp",
                    (s->local_ip>>24)&255, (s->local_ip>>16)&255, (s->local_ip>>8)&255, s->local_ip&255, s->local_port,
                    (s->remote_ip>>24)&255, (s->remote_ip>>16)&255, (s->remote_ip>>8)&255, s->remote_ip&255, s->remote_port,
                    s->type == K68_SOCK_STREAM ? st_names[sti] : "OPEN");
    }
    if (!cnt) kcon_puts("  (no active sockets)\n");
    kcon_puts("ARP cache:\n");
    for (int i = 0; i < ARP_CACHE_SZ; i++) {
        if (!g_arp[i].valid) continue;
        kcon_printf("  %u.%u.%u.%u -> %02x:%02x:%02x:%02x:%02x:%02x\n",
                    (g_arp[i].ip>>24)&255, (g_arp[i].ip>>16)&255, (g_arp[i].ip>>8)&255, g_arp[i].ip&255,
                    g_arp[i].mac[0], g_arp[i].mac[1], g_arp[i].mac[2],
                    g_arp[i].mac[3], g_arp[i].mac[4], g_arp[i].mac[5]);
    }
    return 0;
}

int cmd_wget(const char *args) {
#ifdef K68_NET_HOST_TEST
    (void)args;
    return 0;
#else
    const char *p = args ? args : "";
    char url[256], tok[32], outp[256] = "";
    /* Preserve legacy AmigaDOS syntax: WGet http://... OUT <file> (no '-' flags).
     * Everything else delegates to full GNU Wget (/usr/bin/wget) when installed. */
    {
        const char *scan = p;
        char t1[256] = "", t2[32] = "", t3[256] = "", tn[64] = "";
        int has_dash = 0;
        ntok(&scan, t1, sizeof(t1));
        if (t1[0] == '-') has_dash = 1;
        ntok(&scan, t2, sizeof(t2));
        if (t2[0] == '-') has_dash = 1;
        ntok(&scan, t3, sizeof(t3));
        if (t3[0] == '-') has_dash = 1;
        while (ntok(&scan, tn, sizeof(tn)), tn[0]) {
            if (tn[0] == '-') has_dash = 1;
        }
        int is_legacy = (!has_dash && t1[0] != '\0' &&
                         k68_strnicmp(t1, "http://", 7) == 0 &&
                         k68_stricmp(t2, "OUT") == 0 && t3[0] != '\0');
        if (!is_legacy) {
            fs_stat_t st;
            if (vfs_stat("/usr/bin/wget", &st) == 0) {
                return exec_any_binary("/usr/bin/wget", args ? args : "");
            }
        }
    }
    ntok(&p, url, sizeof(url));
    if (!url[0]) { kcon_puts("Usage: WGet <http://host[:port]/path> [OUT <file>]\n"); return 10; }
    while (ntok(&p, tok, sizeof(tok)), tok[0]) {
        if (k68_stricmp(tok, "OUT") == 0) ntok(&p, outp, sizeof(outp));
    }
    uint32_t cap = 65536U, got = 0;
    int status = 0;
    char *buf = (char *)k68_malloc(cap);
    if (!buf) { kcon_puts("WGet: out of memory\n"); return 20; }
    int rc = net_http_get(url, buf, cap, &got, &status);
    if (rc != 0) {
        kcon_printf("WGet: failed (rc=%d) for %s\n", rc, url);
        k68_free(buf);
        return 10;
    }
    const char *body = buf;
    uint32_t body_len = got;
    for (uint32_t i = 0; i + 3 < got; i++) {
        if (buf[i]=='\r' && buf[i+1]=='\n' && buf[i+2]=='\r' && buf[i+3]=='\n') {
            body = buf + i + 4;
            body_len = got - (i + 4);
            break;
        }
    }
    kcon_printf("WGet: HTTP %d (%u bytes body)\n", status, body_len);
    if (outp[0]) {
        char ppath[256];
        vfs_translate_path(outp, g_cwd, ppath, sizeof(ppath));
        if (vfs_write_all(ppath, body, body_len) != 0) {
            kcon_printf("WGet: write failed to %s\n", outp);
            k68_free(buf);
            return 20;
        }
        kcon_printf("WGet: saved to %s\n", outp);
    } else {
        for (uint32_t i = 0; i < body_len; i++) kcon_putc(body[i]);
        if (body_len && body[body_len - 1] != '\n') kcon_putc('\n');
    }
    k68_free(buf);
    return (status >= 200 && status < 400) ? 0 : 10;
#endif
}

int cmd_curl(const char *args) {
#ifdef K68_NET_HOST_TEST
    (void)args;
    return 0;
#else
    fs_stat_t st;
    if (vfs_stat("/usr/bin/curl", &st) == 0) {
        return exec_any_binary("/usr/bin/curl", args ? args : "");
    }
    kcon_puts("Curl: /usr/bin/curl not installed\n");
    return 20;
#endif
}

int cmd_nslookup(const char *args) {
    const char *p = args ? args : "";
    char host[128];
    ntok(&p, host, sizeof(host));
    if (!host[0]) { kcon_puts("Usage: NSLookup <hostname|ip>\n"); return 10; }
    uint32_t dns = g_net.dns_be;
    kcon_printf("Server:\t\t%u.%u.%u.%u\n",
                (dns >> 24) & 255, (dns >> 16) & 255, (dns >> 8) & 255, dns & 255);
    uint32_t ip = 0;
    if (net_dns_resolve(host, &ip) != 0) {
        kcon_printf("** NSLookup: cannot resolve '%s'\n", host);
        return 10;
    }
    kcon_printf("Name:\t\t%s\nAddress:\t%u.%u.%u.%u\n", host,
                (ip >> 24) & 255, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
    return 0;
}

#ifndef K68_NET_HOST_TEST
static const char *http_mime_for(const char *path) {
    size_t l = k68_strlen(path);
    if (l >= 5 && k68_stricmp(path + l - 5, ".html") == 0) return "text/html";
    if (l >= 4 && k68_stricmp(path + l - 4, ".htm") == 0)  return "text/html";
    if (l >= 4 && k68_stricmp(path + l - 4, ".txt") == 0)  return "text/plain";
    if (l >= 2 && k68_stricmp(path + l - 2, ".c") == 0)    return "text/plain";
    if (l >= 4 && k68_stricmp(path + l - 4, ".cpp") == 0)  return "text/plain";
    if (l >= 4 && k68_stricmp(path + l - 4, ".png") == 0)  return "image/png";
    return "application/octet-stream";
}
#endif

int cmd_httpserve(const char *args) {
#ifdef K68_NET_HOST_TEST
    (void)args;
    return 0;
#else
    const char *p = args ? args : "";
    char tok[128], dir[256] = "SYS:";
    int port = 8080, max_reqs = 1;
    ntok(&p, tok, sizeof(tok));
    if (tok[0]) port = k68_atoi(tok);
    if (port < 1 || port > 65535) { kcon_puts("Usage: HttpServe [port] [dir] [MAX <n>]\n"); return 10; }
    if (ntok(&p, tok, sizeof(tok)), tok[0]) {
        if (k68_stricmp(tok, "MAX") == 0) {
            ntok(&p, tok, sizeof(tok));
            max_reqs = k68_atoi(tok);
        } else {
            k68_strncpy(dir, tok, sizeof(dir));
        }
    }
    while (ntok(&p, tok, sizeof(tok)), tok[0]) {
        if (k68_stricmp(tok, "MAX") == 0) {
            ntok(&p, tok, sizeof(tok));
            max_reqs = k68_atoi(tok);
        }
    }
    if (max_reqs < 1) max_reqs = 1;
    if (max_reqs > 1000) max_reqs = 1000;

    int ls = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    if (ls < 0) { kcon_puts("HttpServe: socket failed\n"); return 20; }
    uint8_t addr[16];
    k68_memset(addr, 0, sizeof(addr));
    n_wr16(addr + 0, K68_AF_INET);
    n_wr16(addr + 2, (uint16_t)port);
    n_wr32(addr + 4, 0);
    if (bsd_bind(ls, addr, sizeof(addr)) != 0 || bsd_listen(ls, 4) != 0) {
        kcon_printf("HttpServe: bind/listen failed on port %d\n", port);
        bsd_close_socket(ls);
        return 20;
    }
    bsd_set_nonblock(ls, true);
    kcon_printf("HttpServe: listening on :%d serving %s (max %d req, Ctrl-C to stop)\n",
                port, dir, max_reqs);

    char *req = (char *)k68_malloc(4096);
    uint8_t *body = (uint8_t *)k68_malloc(65536);
    if (!req || !body) {
        if (req) k68_free(req);
        if (body) k68_free(body);
        bsd_close_socket(ls);
        return 20;
    }

    int served = 0;
    while (served < max_reqs) {
        if (kcon_try_getc() == 3) { kcon_puts("HttpServe: stopped by user\n"); break; }
        net_poll();
        uint32_t clen = 16;
        uint8_t caddr[16];
        int cs = bsd_accept(ls, caddr, &clen);
        if (cs < 0) { net_delay_ms(10); continue; }

        int rn = bsd_recv(cs, req, 4095, 0);
        if (rn < 0) rn = 0;
        req[rn] = '\0';

        char uri[192] = "/";
        if (k68_strncmp(req, "GET ", 4) == 0) {
            const char *s = req + 4;
            size_t ui = 0;
            while (*s && *s != ' ' && *s != '\r' && *s != '\n' && *s != '?' && ui + 1 < sizeof(uri)) {
                uri[ui++] = *s++;
            }
            uri[ui] = '\0';
        }
        if (k68_strcmp(uri, "/") == 0) k68_strcpy(uri, "/index.html");

        bool bad = (k68_strstr(uri, "..") != NULL);
        char base_px[256], full_px[512];
        vfs_translate_path(dir, g_cwd, base_px, sizeof(base_px));
        size_t bl = k68_strlen(base_px);
        while (bl > 1 && base_px[bl - 1] == '/') base_px[--bl] = '\0';
        k68_snprintf(full_px, sizeof(full_px), "%s%s%s",
                     base_px, (uri[0] == '/') ? "" : "/", uri);

        uint32_t blen = 0;
        char hdr[256];
        if (!bad && vfs_read_all(full_px, body, 65536, &blen) == 0) {
            k68_snprintf(hdr, sizeof(hdr),
                         "HTTP/1.0 200 OK\r\nContent-Type: %s\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",
                         http_mime_for(uri), blen);
            bsd_send(cs, hdr, (uint32_t)k68_strlen(hdr), 0);
            uint32_t off = 0;
            while (off < blen) {
                uint32_t ch = (blen - off) < 4096U ? (blen - off) : 4096U;
                int snt = bsd_send(cs, body + off, ch, 0);
                if (snt <= 0) break;
                off += (uint32_t)snt;
            }
            kcon_printf("HttpServe: 200 %s (%u B)\n", uri, blen);
        } else {
            const char *msg = "404 Not Found\n";
            k68_snprintf(hdr, sizeof(hdr),
                         "HTTP/1.0 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",
                         (uint32_t)k68_strlen(msg));
            bsd_send(cs, hdr, (uint32_t)k68_strlen(hdr), 0);
            bsd_send(cs, msg, (uint32_t)k68_strlen(msg), 0);
            kcon_printf("HttpServe: 404 %s\n", uri);
        }
        bsd_close_socket(cs);
        served++;
    }
    k68_free(req);
    k68_free(body);
    bsd_close_socket(ls);
    return 0;
#endif
}

int bsd_wait_select(int nfds, void *rfds, void *wfds, void *efds, void *timeout, uint32_t *sigmask) {
    if (nfds < 0) {
        bsd_mirror_errno(22); /* EINVAL */
        return -1;
    }
    if (nfds > MAX_SOCKS) nfds = MAX_SOCKS;
    int words = (nfds + 31) / 32;
    if (words > 2) words = 2;

    uint32_t in_r[2] = {0, 0}, in_w[2] = {0, 0}, in_e[2] = {0, 0};
    for (int w = 0; w < words; w++) {
        if (rfds) in_r[w] = ((uint32_t *)rfds)[w];
        if (wfds) in_w[w] = ((uint32_t *)wfds)[w];
        if (efds) in_e[w] = ((uint32_t *)efds)[w];
    }

    uint64_t limit_ms;
    if (timeout) {
        const uint32_t *tv = (const uint32_t *)timeout;
        limit_ms = (uint64_t)tv[0] * 1000ULL + ((uint64_t)tv[1] + 999ULL) / 1000ULL;
    } else {
#ifdef K68_NET_HOST_TEST
        limit_ms = 0ULL;
#else
        limit_ms = 30000ULL;
#endif
    }

    uint64_t t0 = net_now_ms();
    for (;;) {
        net_poll();
        uint32_t out_r[2] = {0, 0}, out_w[2] = {0, 0}, out_e[2] = {0, 0};
        int ready = 0;
        for (int s = 0; s < nfds; s++) {
            int w = s >> 5;
            uint32_t bit = 1U << (s & 31);
            bool wr = (in_r[w] & bit) != 0;
            bool ww = (in_w[w] & bit) != 0;
            bool we = (in_e[w] & bit) != 0;
            if (!wr && !ww && !we) continue;
            int ev = bsd_poll_events(s);
            if (ev & 0x20) { /* POLLNVAL */
                bsd_mirror_errno(9); /* EBADF */
                return -1;
            }
            if (wr && (ev & 0x19)) { out_r[w] |= bit; ready++; }
            if (ww && (ev & 0x04)) { out_w[w] |= bit; ready++; }
            if (we && (ev & 0x08)) { out_e[w] |= bit; ready++; }
        }
        if (ready > 0) {
            for (int w = 0; w < words; w++) {
                if (rfds) ((uint32_t *)rfds)[w] = out_r[w];
                if (wfds) ((uint32_t *)wfds)[w] = out_w[w];
                if (efds) ((uint32_t *)efds)[w] = out_e[w];
            }
            if (sigmask) *sigmask = 0;
            bsd_mirror_errno(0);
            return ready;
        }
#ifndef K68_NET_HOST_TEST
        if (sigmask && *sigmask) {
            extern uint32_t exec_set_signal(uint32_t newSigs, uint32_t sigMask);
            uint32_t recv = exec_set_signal(0, 0);
            if (recv & *sigmask) {
                for (int w = 0; w < words; w++) {
                    if (rfds) ((uint32_t *)rfds)[w] = 0;
                    if (wfds) ((uint32_t *)wfds)[w] = 0;
                    if (efds) ((uint32_t *)efds)[w] = 0;
                }
                *sigmask = recv & *sigmask;
                bsd_mirror_errno(0);
                return 0;
            }
        }
        if ((net_now_ms() - t0) >= limit_ms) break;
        net_delay_ms(5);
#else
        (void)t0; (void)limit_ms;
        break;
#endif
    }

    for (int w = 0; w < words; w++) {
        if (rfds) ((uint32_t *)rfds)[w] = 0;
        if (wfds) ((uint32_t *)wfds)[w] = 0;
        if (efds) ((uint32_t *)efds)[w] = 0;
    }
    if (sigmask) *sigmask = 0;
    bsd_mirror_errno(0);
    return 0;
}

void bsd_set_socket_signals(uint32_t intmask, uint32_t iomask, uint32_t urgmask) {
    g_bsd_sig_int = intmask;
    g_bsd_sig_io  = iomask;
    g_bsd_sig_urg = urgmask;
}

int bsd_getdtablesize(void) {
    return MAX_SOCKS;
}

void bsd_set_errno_ptr(int *errno_p, int size) {
    g_bsd_errno_ptr = errno_p;
    g_bsd_errno_size = (size == 1 || size == 2 || size == 4) ? size : 0;
    bsd_mirror_errno(g_bsd_errno);
}

int bsd_socket_base_tag_list(void *tags) {
    return bsd_ext_socket_base_tag_list(tags);
}

/* ==================== Internal Hooks for bsd_roadshow_ext.c ==================== */
void bsd_int_set_errno(int e) {
    bsd_mirror_errno(e);
}

void *bsd_int_get_errno_ptr(void) {
    return g_bsd_errno_ptr;
}

void bsd_int_get_sig_masks(uint32_t *intm, uint32_t *iom, uint32_t *urgm) {
    if (intm) *intm = g_bsd_sig_int;
    if (iom)  *iom  = g_bsd_sig_io;
    if (urgm) *urgm = g_bsd_sig_urg;
}

void bsd_int_set_sig_masks(uint32_t intm, uint32_t iom, uint32_t urgm) {
    g_bsd_sig_int = intm;
    g_bsd_sig_io  = iom;
    g_bsd_sig_urg = urgm;
}

const char *bsd_int_get_hostname(void) {
    return g_hostname;
}

int bsd_int_sock_is_used(int s) {
    return (s >= 0 && s < MAX_SOCKS && g_socks[s].used) ? 1 : 0;
}

int bsd_int_sock_get_meta(int sid, int *type, int *proto, int *state,
                          uint32_t *local_ip, uint16_t *local_port,
                          uint32_t *remote_ip, uint16_t *remote_port,
                          uint32_t *rx_cnt, bool *peer_fin, bool *peer_rst) {
    k68_sock_t *s = sock_get(sid);
    if (!s) return -1;
    if (type) *type = s->type;
    if (proto) *proto = s->proto;
    if (state) *state = s->state;
    if (local_ip) *local_ip = s->local_ip;
    if (local_port) *local_port = s->local_port;
    if (remote_ip) *remote_ip = s->remote_ip;
    if (remote_port) *remote_port = s->remote_port;
    if (rx_cnt) *rx_cnt = s->rx_cnt;
    if (peer_fin) *peer_fin = s->peer_fin;
    if (peer_rst) *peer_rst = s->peer_rst;
    return 0;
}

int bsd_int_sock_dup(int old_sid, int new_sid) {
    k68_sock_t *src = sock_get(old_sid);
    if (!src) { bsd_mirror_errno(9); return -1; }
    int dst_id = new_sid;
    if (dst_id < 0) {
        for (int i = 0; i < MAX_SOCKS; i++) {
            if (!g_socks[i].used) { dst_id = i; break; }
        }
        if (dst_id < 0) { bsd_mirror_errno(24); return -1; }
    } else if (dst_id >= MAX_SOCKS) {
        bsd_mirror_errno(9);
        return -1;
    } else if (dst_id == old_sid) {
        bsd_mirror_errno(0);
        return dst_id;
    } else if (g_socks[dst_id].used) {
        bsd_close_socket(dst_id);
    }
    k68_sock_t *dst = &g_socks[dst_id];
    k68_memcpy(dst, src, sizeof(*dst));
    /* Allocate independent buffers so closing one fd does not double-free the other */
    dst->rx_buf = NULL; dst->ooo = NULL; dst->tx_buf = NULL;
    if (src->rx_buf) {
        dst->rx_buf = (uint8_t *)k68_malloc(SOCK_RX_CAP);
        if (dst->rx_buf) k68_memcpy(dst->rx_buf, src->rx_buf, SOCK_RX_CAP);
    }
    if (src->ooo) {
        dst->ooo = (tcp_ooo_t *)k68_malloc(sizeof(tcp_ooo_t) * TCP_OOO_SLOTS);
        if (dst->ooo) k68_memcpy(dst->ooo, src->ooo, sizeof(tcp_ooo_t) * TCP_OOO_SLOTS);
    }
    if (src->tx_buf) {
        dst->tx_buf = (uint8_t *)k68_malloc(TCP_TX_CAP);
        if (dst->tx_buf) k68_memcpy(dst->tx_buf, src->tx_buf, TCP_TX_CAP);
    }
    bsd_mirror_errno(0);
    return dst_id;
}

void bsd_int_sock_reset_slot(int sid) {
    if (sid < 0 || sid >= MAX_SOCKS) return;
    k68_sock_t *s = &g_socks[sid];
    if (s->rx_buf) { k68_free(s->rx_buf); s->rx_buf = NULL; }
    if (s->ooo)    { k68_free(s->ooo);    s->ooo = NULL; }
    if (s->tx_buf) { k68_free(s->tx_buf); s->tx_buf = NULL; }
    k68_memset(s, 0, sizeof(*s));
    s->loop_peer = -1;
}

void bsd_int_get_counts(uint32_t *rx_bytes, uint32_t *tx_bytes,
                        uint32_t *rx_pkts, uint32_t *tx_pkts) {
    if (rx_bytes) *rx_bytes = g_net.rx_bytes;
    if (tx_bytes) *tx_bytes = g_net.tx_bytes;
    if (rx_pkts)  *rx_pkts  = g_net.rx_pkts;
    if (tx_pkts)  *tx_pkts  = g_net.tx_pkts;
}

/* ==================== Guest Wi-Fi Bridge & CLI (KPV_WIFI_BASE) ==================== */
static void wifi_kv_parse_line(const char *line, char *key, size_t kcap, const char **val) {
    size_t k = 0;
    while (*line && *line != '=' && k + 1U < kcap) key[k++] = *line++;
    key[k] = '\0';
    *val = (*line == '=') ? (line + 1) : "";
}

static void wifi_copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    size_t i = 0;
    if (src) {
        while (src[i] && i + 1U < cap) { dst[i] = src[i]; i++; }
    }
    dst[i] = '\0';
}

int k68_wifi_get_status(int dev_idx, k68_wifi_status_t *out) {
    if (!out) return -1;
    k68_memset(out, 0, sizeof(*out));
    out->dev_idx = -1;
#ifdef K68_NET_HOST_TEST
    (void)dev_idx;
    wifi_copy_str(out->msg, sizeof(out->msg), "Wi-Fi unavailable in host unit test.");
    return -1;
#else
    if (pv_r32(KPV_WIFI_BASE + KPV_WIFI_MAGIC) != KPV_WIFI_MAGIC_VAL) {
        wifi_copy_str(out->msg, sizeof(out->msg), "Wi-Fi paravirt bridge not present.");
        return -1;
    }
    static char s_wbuf[512];
    k68_memset(s_wbuf, 0, sizeof(s_wbuf));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_ARG0, (uint32_t)(dev_idx < 0 ? 0 : dev_idx));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_BUF_PA, k68_pv_buf_to_pa(s_wbuf));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_BUF_LEN, (uint32_t)sizeof(s_wbuf));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_CMD, 1U);
    int32_t res = (int32_t)pv_r32(KPV_WIFI_BASE + KPV_WIFI_RES);
    if (res < 0) return (int)res;

    char *p = s_wbuf;
    while (*p) {
        char line[160]; size_t k = 0;
        while (*p && *p != '\n' && k + 1U < sizeof(line)) line[k++] = *p++;
        if (*p == '\n') p++;
        line[k] = '\0';
        char key[32]; const char *val = "";
        wifi_kv_parse_line(line, key, sizeof(key), &val);
        if (k68_strcmp(key, "dev_count") == 0) out->dev_count = k68_atoi(val);
        else if (k68_strcmp(key, "dev_idx") == 0) out->dev_idx = k68_atoi(val);
        else if (k68_strcmp(key, "bus") == 0) out->bus = k68_atoi(val);
        else if (k68_strcmp(key, "state") == 0) out->state = k68_atoi(val);
        else if (k68_strcmp(key, "present") == 0) out->present = (k68_atoi(val) != 0);
        else if (k68_strcmp(key, "fw_loaded") == 0) out->fw_loaded = (k68_atoi(val) != 0);
        else if (k68_strcmp(key, "rfkill") == 0) out->rfkill_hw = (k68_atoi(val) != 0);
        else if (k68_strcmp(key, "radio") == 0) out->radio_ready = (k68_atoi(val) != 0);
        else if (k68_strcmp(key, "connected") == 0) out->connected = (k68_atoi(val) != 0);
        else if (k68_strcmp(key, "fw_size") == 0) out->fw_size = (uint32_t)k68_atoi(val);
        else if (k68_strcmp(key, "fw_tlvs") == 0) out->fw_tlvs = (uint32_t)k68_atoi(val);
        else if (k68_strcmp(key, "channel") == 0) out->channel = (uint8_t)k68_atoi(val);
        else if (k68_strcmp(key, "rssi") == 0) out->rssi_dbm = (int8_t)k68_atoi(val);
        else if (k68_strcmp(key, "qual") == 0) out->quality_pct = (uint8_t)k68_atoi(val);
        else if (k68_strcmp(key, "proto") == 0) out->proto = (uint8_t)k68_atoi(val);
        else if (k68_strcmp(key, "pairwise") == 0) out->pairwise = (uint8_t)k68_atoi(val);
        else if (k68_strcmp(key, "group") == 0) out->group = (uint8_t)k68_atoi(val);
        else if (k68_strcmp(key, "ap_count") == 0) out->ap_count = k68_atoi(val);
        else if (k68_strcmp(key, "last_err") == 0) out->last_err = k68_atoi(val);
        else if (k68_strcmp(key, "name") == 0) wifi_copy_str(out->name, sizeof(out->name), val);
        else if (k68_strcmp(key, "hwid") == 0) wifi_copy_str(out->hwid, sizeof(out->hwid), val);
        else if (k68_strcmp(key, "fw_name") == 0) wifi_copy_str(out->fw_name, sizeof(out->fw_name), val);
        else if (k68_strcmp(key, "ssid") == 0) wifi_copy_str(out->ssid, sizeof(out->ssid), val);
        else if (k68_strcmp(key, "bssid") == 0) wifi_copy_str(out->bssid, sizeof(out->bssid), val);
        else if (k68_strcmp(key, "msg") == 0) wifi_copy_str(out->msg, sizeof(out->msg), val);
    }
    return 0;
#endif
}

int k68_wifi_load_firmware_from_sys(int dev_idx, const char *fw_name) {
#ifdef K68_NET_HOST_TEST
    (void)dev_idx; (void)fw_name;
    return -1;
#else
    if (!fw_name || !fw_name[0]) return -1;
    if (pv_r32(KPV_WIFI_BASE + KPV_WIFI_MAGIC) != KPV_WIFI_MAGIC_VAL) return -1;
    char path[160];
    k68_snprintf(path, sizeof(path), "/sys/Devs/Firmware/%s", fw_name);
    fs_stat_t fst;
    k68_memset(&fst, 0, sizeof(fst));
    if (vfs_stat(path, &fst) != 0 || fst.size < 16U || fst.size > 4U * 1024U * 1024U) {
        return -2;
    }
    uint8_t *buf = (uint8_t *)k68_malloc((uint32_t)fst.size);
    if (!buf) return -2;
    uint32_t len = 0;
    if (vfs_read_all(path, buf, (uint32_t)fst.size, &len) != 0 || len < 16U) {
        k68_free(buf);
        return -2;
    }
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_ARG0, (uint32_t)(dev_idx < 0 ? 0 : dev_idx));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_BUF_PA, k68_pv_buf_to_pa(buf));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_BUF_LEN, len);
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_CMD, 6U);
    int32_t res = (int32_t)pv_r32(KPV_WIFI_BASE + KPV_WIFI_RES);
    k68_free(buf);
    return (int)res;
#endif
}

int k68_wifi_scan(int dev_idx) {
#ifdef K68_NET_HOST_TEST
    (void)dev_idx; return -1;
#else
    if (pv_r32(KPV_WIFI_BASE + KPV_WIFI_MAGIC) != KPV_WIFI_MAGIC_VAL) return -1;
    k68_wifi_status_t st;
    if (k68_wifi_get_status(dev_idx, &st) == 0 && st.present && !st.fw_loaded && st.fw_name[0]) {
        (void)k68_wifi_load_firmware_from_sys(dev_idx, st.fw_name);
    }
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_ARG0, (uint32_t)(dev_idx < 0 ? 0 : dev_idx));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_CMD, 2U);
    return (int)(int32_t)pv_r32(KPV_WIFI_BASE + KPV_WIFI_RES);
#endif
}

int k68_wifi_get_ap(int ap_idx, k68_wifi_ap_t *out) {
    if (!out) return -1;
    k68_memset(out, 0, sizeof(*out));
#ifdef K68_NET_HOST_TEST
    (void)ap_idx; return -1;
#else
    if (pv_r32(KPV_WIFI_BASE + KPV_WIFI_MAGIC) != KPV_WIFI_MAGIC_VAL) return -1;
    static char s_apbuf[320];
    k68_memset(s_apbuf, 0, sizeof(s_apbuf));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_ARG0, (uint32_t)(ap_idx < 0 ? 0 : ap_idx));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_BUF_PA, k68_pv_buf_to_pa(s_apbuf));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_BUF_LEN, (uint32_t)sizeof(s_apbuf));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_CMD, 3U);
    int32_t res = (int32_t)pv_r32(KPV_WIFI_BASE + KPV_WIFI_RES);
    if (res < 0) return (int)res;

    char *p = s_apbuf;
    while (*p) {
        char line[128]; size_t k = 0;
        while (*p && *p != '\n' && k + 1U < sizeof(line)) line[k++] = *p++;
        if (*p == '\n') p++;
        line[k] = '\0';
        char key[32]; const char *val = "";
        wifi_kv_parse_line(line, key, sizeof(key), &val);
        if (k68_strcmp(key, "ssid") == 0) wifi_copy_str(out->ssid, sizeof(out->ssid), val);
        else if (k68_strcmp(key, "bssid") == 0) wifi_copy_str(out->bssid, sizeof(out->bssid), val);
        else if (k68_strcmp(key, "channel") == 0) out->channel = (uint8_t)k68_atoi(val);
        else if (k68_strcmp(key, "rssi") == 0) out->rssi_dbm = (int8_t)k68_atoi(val);
        else if (k68_strcmp(key, "qual") == 0) out->quality_pct = (uint8_t)k68_atoi(val);
        else if (k68_strcmp(key, "hidden") == 0) out->hidden = (k68_atoi(val) != 0);
        else if (k68_strcmp(key, "wpa1") == 0) out->has_wpa1 = (k68_atoi(val) != 0);
        else if (k68_strcmp(key, "wpa2") == 0) out->has_wpa2 = (k68_atoi(val) != 0);
        else if (k68_strcmp(key, "wep") == 0) out->has_wep = (k68_atoi(val) != 0);
        else if (k68_strcmp(key, "wpa3") == 0) out->has_wpa3 = (k68_atoi(val) != 0);
        else if (k68_strcmp(key, "proto") == 0) out->best_proto = (uint8_t)k68_atoi(val);
        else if (k68_strcmp(key, "pairwise") == 0) out->pairwise = (uint8_t)k68_atoi(val);
        else if (k68_strcmp(key, "group") == 0) out->group = (uint8_t)k68_atoi(val);
        else if (k68_strcmp(key, "sec") == 0) wifi_copy_str(out->sec_label, sizeof(out->sec_label), val);
    }
    return 0;
#endif
}

int k68_wifi_connect(int dev_idx, const char *ssid, const char *psk, int sec_mode) {
#ifdef K68_NET_HOST_TEST
    (void)dev_idx; (void)ssid; (void)psk; (void)sec_mode; return -1;
#else
    if (!ssid || !ssid[0]) return -9;
    if (pv_r32(KPV_WIFI_BASE + KPV_WIFI_MAGIC) != KPV_WIFI_MAGIC_VAL) return -1;
    k68_wifi_status_t st;
    if (k68_wifi_get_status(dev_idx, &st) == 0 && st.present && !st.fw_loaded && st.fw_name[0]) {
        (void)k68_wifi_load_firmware_from_sys(dev_idx, st.fw_name);
    }
    static char s_req[256];
    int n = k68_snprintf(s_req, sizeof(s_req), "%s\n%s\n%d\n", ssid, psk ? psk : "", sec_mode);
    if (n <= 0) return -9;
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_ARG0, (uint32_t)(dev_idx < 0 ? 0 : dev_idx));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_BUF_PA, k68_pv_buf_to_pa(s_req));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_BUF_LEN, (uint32_t)n);
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_CMD, 4U);
    return (int)(int32_t)pv_r32(KPV_WIFI_BASE + KPV_WIFI_RES);
#endif
}

int k68_wifi_disconnect(int dev_idx) {
#ifdef K68_NET_HOST_TEST
    (void)dev_idx; return -1;
#else
    if (pv_r32(KPV_WIFI_BASE + KPV_WIFI_MAGIC) != KPV_WIFI_MAGIC_VAL) return -1;
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_ARG0, (uint32_t)(dev_idx < 0 ? 0 : dev_idx));
    pv_w32(KPV_WIFI_BASE + KPV_WIFI_CMD, 5U);
    return (int)(int32_t)pv_r32(KPV_WIFI_BASE + KPV_WIFI_RES);
#endif
}

int cmd_wifi(const char *args) {
#ifdef K68_NET_HOST_TEST
    (void)args; return 0;
#else
    const char *p = args ? args : "";
    char sub[32] = "", a1[64] = "", a2[65] = "", a3[16] = "";
    ntok(&p, sub, sizeof(sub));
    if (!sub[0] || k68_stricmp(sub, "STATUS") == 0) {
        k68_wifi_status_t st;
        if (k68_wifi_get_status(0, &st) != 0) {
            kcon_printf("WiFi: %s\n", st.msg[0] ? st.msg : "unavailable");
            return 10;
        }
        kcon_printf("WiFi Adapters: %d  |  Scanned APs: %d\n", st.dev_count, st.ap_count);
        if (st.present) {
            kcon_printf("  Adapter: %s (%s)\n", st.name, st.hwid);
            kcon_printf("  Firmware: %s (%s)\n", st.fw_name, st.fw_loaded ? "loaded" : "missing in SYS:Devs/Firmware/");
            kcon_printf("  RF-Kill: %s  |  State: %s\n",
                        st.rfkill_hw ? "BLOCKED" : "OFF",
                        st.connected ? "CONNECTED" : (st.state == 8 ? "FAILED" : "IDLE"));
            if (st.connected) {
                kcon_printf("  SSID: %s  BSSID: %s  Ch %u  Signal %u%% (%d dBm)\n",
                            st.ssid, st.bssid, (unsigned)st.channel, (unsigned)st.quality_pct, (int)st.rssi_dbm);
            }
        }
        kcon_printf("  Status: %s\n", st.msg);
        return 0;
    }
    if (k68_stricmp(sub, "SCAN") == 0 || k68_stricmp(sub, "SEARCH") == 0 || k68_stricmp(sub, "LIST") == 0) {
        int rc = k68_wifi_scan(0);
        k68_wifi_status_t st;
        k68_wifi_get_status(0, &st);
        if (rc < 0) {
            kcon_printf("WiFi Scan: %s\n", st.msg);
            if (st.ap_count == 0) return 10;
        }
        kcon_printf("Idx  Signal        Ch  Security     BSSID              SSID\n");
        for (int i = 0; i < st.ap_count; i++) {
            k68_wifi_ap_t ap;
            if (k68_wifi_get_ap(i, &ap) != 0) continue;
            kcon_printf("%2d   %3u%% (%4d)  %2u  %-11s  %s  %s\n",
                        i, (unsigned)ap.quality_pct, (int)ap.rssi_dbm,
                        (unsigned)ap.channel, ap.sec_label, ap.bssid,
                        ap.hidden ? "<hidden>" : ap.ssid);
        }
        if (st.ap_count == 0) kcon_puts("  (no access points found)\n");
        return 0;
    }
    if (k68_stricmp(sub, "CONNECT") == 0) {
        ntok(&p, a1, sizeof(a1));
        ntok(&p, a2, sizeof(a2));
        ntok(&p, a3, sizeof(a3));
        if (!a1[0]) {
            kcon_puts("Usage: WiFi CONNECT <ssid> [password] [AUTO|WPA2|WPA1|MIXED|OPEN]\n");
            return 10;
        }
        int sec = K68_WIFI_SEC_AUTO;
        if (a3[0]) {
            if (k68_stricmp(a3, "WPA2") == 0) sec = K68_WIFI_SEC_WPA2_PSK;
            else if (k68_stricmp(a3, "WPA1") == 0 || k68_stricmp(a3, "WPA") == 0) sec = K68_WIFI_SEC_WPA1_PSK;
            else if (k68_stricmp(a3, "MIXED") == 0) sec = K68_WIFI_SEC_WPA_MIXED;
            else if (k68_stricmp(a3, "OPEN") == 0) sec = K68_WIFI_SEC_OPEN;
        }
        int rc = k68_wifi_connect(0, a1, a2, sec);
        k68_wifi_status_t st;
        k68_wifi_get_status(0, &st);
        kcon_printf("WiFi: %s\n", st.msg);
        return (rc == 0) ? 0 : 10;
    }
    if (k68_stricmp(sub, "DISCONNECT") == 0 || k68_stricmp(sub, "OFF") == 0) {
        int rc = k68_wifi_disconnect(0);
        k68_wifi_status_t st;
        k68_wifi_get_status(0, &st);
        kcon_printf("WiFi: %s\n", st.msg);
        return (rc == 0) ? 0 : 10;
    }
    kcon_puts("Usage: WiFi [STATUS | SCAN | LIST | CONNECT <ssid> [psk] [AUTO|WPA2|WPA1|MIXED|OPEN] | DISCONNECT]\n");
    return 10;
#endif
}



