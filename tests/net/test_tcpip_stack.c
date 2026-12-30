#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include "k68_net.h"

/* Host unit test for clean-room AmigaOS68k TCP/IP stack:
 *   - ARP request/reply + cache
 *   - IPv4 + ICMP echo request/reply
 *   - DHCP DISCOVER/OFFER/REQUEST/ACK state machine
 *   - DNS UDP/53 query & compressed A-record response parsing
 *   - Loopback TCP stream (socket/bind/listen/connect/accept/send/recv/close)
 *   - Loopback UDP datagram (sendto/recvfrom)
 *   - bsdsocket.library inet_addr / inet_ntoa / gethostbyname / gethostname / gethostid */

static int g_checks = 0, g_fails = 0;
#define CHECK(cond, msg) do { \
    g_checks++; \
    if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); g_fails++; } \
} while (0)

static inline uint16_t rd16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static inline void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)(v & 0xFFU); }
static inline uint32_t rd32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)(v & 0xFFU);
}

static uint16_t ip_csum(const uint8_t *d, uint32_t n) {
    uint32_t s = 0;
    for (uint32_t i = 0; i + 1 < n; i += 2) s += ((uint32_t)d[i] << 8) | d[i + 1];
    if (n & 1) s += (uint32_t)d[n - 1] << 8;
    while (s >> 16) s = (s & 0xFFFFU) + (s >> 16);
    return (uint16_t)(~s & 0xFFFFU);
}

static uint8_t g_rxq[8][1520];
static uint32_t g_rxlen[8];
static int g_rxh = 0, g_rxt = 0;
static const uint8_t g_guest_mac[6] = {0x52,0x54,0x00,0x68,0x06,0x00};
static const uint8_t g_gw_mac[6]    = {0x52,0x55,0x0A,0x00,0x02,0x02};
static uint32_t g_tx_seen = 0;
static uint32_t g_arp_replies = 0;
static uint32_t g_icmp_replies = 0;
static uint32_t g_dhcp_stage_seen = 0;
static uint64_t g_fake_ms = 100;
static uint16_t g_mock_cli_port = 0;
static uint32_t g_mock_syn_seq = 0, g_mock_ack_seq = 0;

static void push_rx(const uint8_t *f, uint32_t n) {
    memcpy(g_rxq[g_rxt], f, n);
    g_rxlen[g_rxt] = n;
    g_rxt = (g_rxt + 1) % 8;
}

static int mock_recv(void *buf, uint32_t max_len) {
    if (g_rxh == g_rxt) return 0;
    uint32_t n = g_rxlen[g_rxh];
    if (n > max_len) n = max_len;
    memcpy(buf, g_rxq[g_rxh], n);
    g_rxh = (g_rxh + 1) % 8;
    return (int)n;
}

static void build_ip_udp_frame(uint8_t *out, uint32_t *out_len,
                               uint32_t sip, uint16_t sp, uint32_t dip, uint16_t dp,
                               const uint8_t *pay, uint32_t plen) {
    memcpy(out + 0, g_guest_mac, 6);
    memcpy(out + 6, g_gw_mac, 6);
    wr16(out + 12, 0x0800);
    uint8_t *ip = out + 14;
    ip[0] = 0x45; ip[1] = 0;
    wr16(ip + 2, (uint16_t)(28 + plen));
    wr16(ip + 4, 1); wr16(ip + 6, 0);
    ip[8] = 64; ip[9] = 17;
    wr16(ip + 10, 0);
    wr32(ip + 12, sip); wr32(ip + 16, dip);
    wr16(ip + 10, ip_csum(ip, 20));
    wr16(ip + 20, sp); wr16(ip + 22, dp);
    wr16(ip + 24, (uint16_t)(8 + plen)); wr16(ip + 26, 0);
    memcpy(ip + 28, pay, plen);
    *out_len = 14 + 28 + plen;
}

static int mock_send(const void *frame, uint32_t len) {
    const uint8_t *f = (const uint8_t *)frame;
    g_tx_seen++;
    uint16_t et = rd16(f + 12);
    if (et == 0x0806 && len >= 42) {
        uint16_t oper = rd16(f + 20);
        uint32_t tpa = rd32(f + 38);
        if (oper == 1 && (tpa == 0x0A000202U || tpa == 0x0A000203U)) {
            uint8_t rep[42];
            memcpy(rep + 0, g_guest_mac, 6);
            memcpy(rep + 6, g_gw_mac, 6);
            wr16(rep + 12, 0x0806);
            wr16(rep + 14, 1); wr16(rep + 16, 0x0800);
            rep[18] = 6; rep[19] = 4; wr16(rep + 20, 2);
            memcpy(rep + 22, g_gw_mac, 6); wr32(rep + 28, tpa);
            memcpy(rep + 32, g_guest_mac, 6); wr32(rep + 38, rd32(f + 28));
            push_rx(rep, 42);
        } else if (oper == 2) {
            g_arp_replies++;
        }
    } else if (et == 0x0800 && len >= 34) {
        const uint8_t *ip = f + 14;
        uint8_t proto = ip[9];
        if (proto == 1 && ip[20] == 8) {
            /* ICMP Echo Request -> synthesize Echo Reply */
            uint8_t rep[128];
            memcpy(rep, f, len);
            memcpy(rep + 0, g_guest_mac, 6);
            memcpy(rep + 6, g_gw_mac, 6);
            wr32(rep + 14 + 12, rd32(ip + 16));
            wr32(rep + 14 + 16, rd32(ip + 12));
            wr16(rep + 14 + 10, 0);
            wr16(rep + 14 + 10, ip_csum(rep + 14, 20));
            rep[14 + 20] = 0;
            wr16(rep + 14 + 22, 0);
            wr16(rep + 14 + 22, ip_csum(rep + 14 + 20, len - 34));
            push_rx(rep, len);
        } else if (proto == 1 && ip[20] == 0) {
            g_icmp_replies++;
        } else if (proto == 17) {
            uint16_t sp = rd16(ip + 20), dp = rd16(ip + 22);
            const uint8_t *ud = ip + 28;
            if (dp == 67) {
                uint32_t xid = rd32(ud + 4);
                uint8_t mt = ud[242];
                uint8_t resp[270]; memset(resp, 0, sizeof(resp));
                resp[0] = 2; resp[1] = 1; resp[2] = 6;
                wr32(resp + 4, xid);
                wr32(resp + 16, 0x0A00020FU); /* 10.0.2.15 */
                wr32(resp + 20, 0x0A000202U); /* server 10.0.2.2 */
                memcpy(resp + 28, g_guest_mac, 6);
                wr32(resp + 236, 0x63825363U);
                uint32_t o = 240;
                resp[o++] = 53; resp[o++] = 1; resp[o++] = (mt == 1) ? 2 : 5;
                resp[o++] = 1; resp[o++] = 4; wr32(resp + o, 0xFFFFFF00U); o += 4;
                resp[o++] = 3; resp[o++] = 4; wr32(resp + o, 0x0A000202U); o += 4;
                resp[o++] = 6; resp[o++] = 4; wr32(resp + o, 0x0A000203U); o += 4;
                resp[o++] = 54; resp[o++] = 4; wr32(resp + o, 0x0A000202U); o += 4;
                resp[o++] = 255;
                uint8_t fr[400]; uint32_t fl = 0;
                build_ip_udp_frame(fr, &fl, 0x0A000202U, 67, 0x0A00020FU, 68, resp, o);
                push_rx(fr, fl);
                g_dhcp_stage_seen = mt;
            } else if (dp == 53) {
                /* DNS query -> synthesize compressed A record reply 93.184.216.34 */
                uint16_t id = rd16(ud + 0);
                uint32_t ulen = rd16(ip + 24) - 8;
                uint8_t rep[300]; memcpy(rep, ud, ulen);
                wr16(rep + 0, id);
                wr16(rep + 2, 0x8180); /* response, no error */
                wr16(rep + 6, 1);      /* 1 answer */
                uint32_t o = ulen;
                rep[o++] = 0xC0; rep[o++] = 0x0C; /* compressed pointer to qname */
                wr16(rep + o, 1); o += 2;         /* TYPE A */
                wr16(rep + o, 1); o += 2;         /* CLASS IN */
                wr32(rep + o, 60); o += 4;        /* TTL */
                wr16(rep + o, 4); o += 2;         /* RDLEN */
                wr32(rep + o, 0x5DB8D822U); o += 4; /* 93.184.216.34 */
                uint8_t fr[400]; uint32_t fl = 0;
                build_ip_udp_frame(fr, &fl, 0x0A000203U, 53, 0x0A00020FU, sp, rep, o);
                push_rx(fr, fl);
            }
        } else if (proto == 6 && len >= 54) {
            const uint8_t *tcp = ip + 20;
            uint16_t sp = rd16(tcp + 0), dp = rd16(tcp + 2);
            uint32_t seq = rd32(tcp + 4);
            uint8_t fl = tcp[13];
            if ((fl & 0x02U) && !(fl & 0x10U) && dp == 8088) {
                g_mock_cli_port = sp;
                g_mock_syn_seq = seq;
                /* Synthesize SYN+ACK with server ISN 50000 */
                uint8_t fr[54]; memset(fr, 0, sizeof(fr));
                memcpy(fr + 0, g_guest_mac, 6); memcpy(fr + 6, g_gw_mac, 6);
                wr16(fr + 12, 0x0800);
                fr[14] = 0x45; wr16(fr + 16, 40); fr[22] = 64; fr[23] = 6;
                wr32(fr + 26, 0x0A000202U); wr32(fr + 30, 0x0A00020FU);
                wr16(fr + 24, ip_csum(fr + 14, 20));
                wr16(fr + 34, dp); wr16(fr + 36, sp);
                wr32(fr + 38, 50000U); wr32(fr + 42, seq + 1U);
                fr[46] = 0x50; fr[47] = 0x12; /* SYN|ACK */
                wr16(fr + 48, 8192);
                push_rx(fr, 54);
            } else if ((fl & 0x10U) && !(fl & 0x02U) && dp == 8088 && sp == g_mock_cli_port) {
                if (g_mock_ack_seq == 0) g_mock_ack_seq = seq;
            }
        }
    }
    return 0;
}

static uint64_t mock_now(void) { g_fake_ms += 1; return g_fake_ms; }

static const k68_net_backend_t g_mock_be = {
    .send_frame = mock_send,
    .recv_frame = mock_recv,
    .now_ms = mock_now,
    .mac = g_guest_mac,
};

int main(void) {
    net_init();
    net_set_test_backend(&g_mock_be);

    /* 1. DHCP */
    CHECK(net_dhcp_acquire(1000) == 0, "DHCP acquire");
    k68_net_info_t ni;
    net_get_info(&ni);
    CHECK(ni.ip_be == 0x0A00020FU, "DHCP assigned 10.0.2.15");
    CHECK(ni.gw_be == 0x0A000202U, "DHCP gateway 10.0.2.2");
    CHECK(ni.dns_be == 0x0A000203U, "DHCP dns 10.0.2.3");
    CHECK(g_dhcp_stage_seen == 3, "DHCP sent DISCOVER + REQUEST");

    /* 2. ARP + ICMP Ping */
    uint32_t rtt = 999;
    CHECK(net_ping(0x0A000202U, 1, 500, &rtt) == 0, "ICMP ping to 10.0.2.2");
    CHECK(strcmp(bsd_inet_ntoa(ni.ip_be), "10.0.2.15") == 0, "inet_ntoa");
    CHECK(bsd_inet_addr("10.0.2.2") == 0x0A000202U, "inet_addr");

    /* 3. DNS compressed A record + localhost */
    uint32_t dns_ip = 0;
    CHECK(net_dns_resolve("localhost", &dns_ip) == 0 && dns_ip == 0x7F000001U, "DNS localhost");
    CHECK(net_dns_resolve("example.com", &dns_ip) == 0 && dns_ip == 0x5DB8D822U, "DNS A record parse");

    /* 4. Incoming ARP request + ICMP echo reply */
    uint8_t arpreq[42];
    memcpy(arpreq + 0, "\xFF\xFF\xFF\xFF\xFF\xFF", 6);
    memcpy(arpreq + 6, g_gw_mac, 6);
    wr16(arpreq + 12, 0x0806);
    wr16(arpreq + 14, 1); wr16(arpreq + 16, 0x0800);
    arpreq[18] = 6; arpreq[19] = 4; wr16(arpreq + 20, 1);
    memcpy(arpreq + 22, g_gw_mac, 6); wr32(arpreq + 28, 0x0A000202U);
    memset(arpreq + 32, 0, 6); wr32(arpreq + 38, 0x0A00020FU);
    push_rx(arpreq, 42);
    net_poll();
    CHECK(g_arp_replies == 1, "Stack answered incoming ARP request");

    uint8_t pingreq[74]; memset(pingreq, 0, sizeof(pingreq));
    memcpy(pingreq + 0, g_guest_mac, 6); memcpy(pingreq + 6, g_gw_mac, 6);
    wr16(pingreq + 12, 0x0800);
    pingreq[14] = 0x45; wr16(pingreq + 16, 60); pingreq[22] = 64; pingreq[23] = 1;
    wr32(pingreq + 26, 0x0A000202U); wr32(pingreq + 30, 0x0A00020FU);
    wr16(pingreq + 24, ip_csum(pingreq + 14, 20));
    pingreq[34] = 8; wr16(pingreq + 36, ip_csum(pingreq + 34, 40));
    push_rx(pingreq, 74);
    net_poll();
    CHECK(g_icmp_replies == 1, "Stack answered incoming ICMP echo");

    /* 5. Loopback TCP stream (listen/connect/accept/send/recv/close) */
    int ls = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    CHECK(ls >= 0, "TCP listen socket");
    uint8_t sa[16]; memset(sa, 0, sizeof(sa));
    wr16(sa + 0, K68_AF_INET); wr16(sa + 2, 8080); wr32(sa + 4, 0x7F000001U);
    CHECK(bsd_bind(ls, sa, 16) == 0, "TCP bind");
    CHECK(bsd_listen(ls, 4) == 0, "TCP listen");
    int cs = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    CHECK(bsd_connect(cs, sa, 16) == 0, "TCP loopback connect");
    uint8_t peer[16]; uint32_t plen = 16;
    int as = bsd_accept(ls, peer, &plen);
    CHECK(as >= 0, "TCP loopback accept");
    const char *msg = "Hello bsdsocket TCP!";
    CHECK(bsd_send(cs, msg, (uint32_t)strlen(msg), 0) == (int)strlen(msg), "TCP send");
    char rbuf[64]; memset(rbuf, 0, sizeof(rbuf));
    CHECK(bsd_recv(as, rbuf, sizeof(rbuf) - 1, 0) == (int)strlen(msg), "TCP recv");
    CHECK(strcmp(rbuf, msg) == 0, "TCP payload match");
    CHECK(bsd_close_socket(cs) == 0 && bsd_close_socket(as) == 0 && bsd_close_socket(ls) == 0, "TCP close");

    /* 6. Loopback UDP datagram */
    int u1 = bsd_socket(K68_AF_INET, K68_SOCK_DGRAM, K68_IPPROTO_UDP);
    int u2 = bsd_socket(K68_AF_INET, K68_SOCK_DGRAM, K68_IPPROTO_UDP);
    wr16(sa + 2, 9090);
    CHECK(bsd_bind(u1, sa, 16) == 0, "UDP bind");
    CHECK(bsd_sendto(u2, "PINGUDP", 7, 0, sa, 16) == 7, "UDP sendto");
    memset(rbuf, 0, sizeof(rbuf));
    CHECK(bsd_recvfrom(u1, rbuf, sizeof(rbuf) - 1, 0, peer, &plen) == 7, "UDP recvfrom");
    CHECK(strcmp(rbuf, "PINGUDP") == 0, "UDP payload match");
    bsd_close_socket(u1); bsd_close_socket(u2);

    /* 7. Host metadata helpers */
    char hbuf[32];
    CHECK(bsd_gethostname(hbuf, sizeof(hbuf)) == 0 && strcmp(hbuf, "amiga060") == 0, "gethostname");
    CHECK(bsd_gethostid() == 0x0A00020FU, "gethostid");

    /* 8. Non-loopback TCP handshake ACK seq + coalesced [PSH|ACK] + [FIN|ACK] */
    int ts = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    CHECK(ts >= 0, "TCP remote socket");
    memset(sa, 0, sizeof(sa));
    wr16(sa + 0, K68_AF_INET); wr16(sa + 2, 8088); wr32(sa + 4, 0x0A000202U);
    CHECK(bsd_connect(ts, sa, 16) == 0, "TCP remote connect");
    CHECK(g_mock_cli_port != 0 && g_mock_ack_seq == g_mock_syn_seq + 1U, "TCP final ACK seq == ISN+1");

    const char *http_resp = "HTTP/1.0 200 OK\r\n\r\nOK";
    uint32_t hlen = (uint32_t)strlen(http_resp);
    {
        /* Enqueue data [PSH|ACK] and [FIN|ACK] back-to-back before bsd_recv */
        uint8_t fr[128]; memset(fr, 0, sizeof(fr));
        memcpy(fr + 0, g_guest_mac, 6); memcpy(fr + 6, g_gw_mac, 6);
        wr16(fr + 12, 0x0800);
        fr[14] = 0x45; wr16(fr + 16, (uint16_t)(40U + hlen)); fr[22] = 64; fr[23] = 6;
        wr32(fr + 26, 0x0A000202U); wr32(fr + 30, 0x0A00020FU);
        wr16(fr + 24, ip_csum(fr + 14, 20));
        wr16(fr + 34, 8088); wr16(fr + 36, g_mock_cli_port);
        wr32(fr + 38, 50001U); wr32(fr + 42, g_mock_syn_seq + 1U);
        fr[46] = 0x50; fr[47] = 0x18; /* PSH|ACK */
        wr16(fr + 48, 8192);
        memcpy(fr + 54, http_resp, hlen);
        push_rx(fr, 54U + hlen);

        uint8_t finf[54]; memset(finf, 0, sizeof(finf));
        memcpy(finf + 0, g_guest_mac, 6); memcpy(finf + 6, g_gw_mac, 6);
        wr16(finf + 12, 0x0800);
        finf[14] = 0x45; wr16(finf + 16, 40); finf[22] = 64; finf[23] = 6;
        wr32(finf + 26, 0x0A000202U); wr32(finf + 30, 0x0A00020FU);
        wr16(finf + 24, ip_csum(finf + 14, 20));
        wr16(finf + 34, 8088); wr16(finf + 36, g_mock_cli_port);
        wr32(finf + 38, 50001U + hlen); wr32(finf + 42, g_mock_syn_seq + 1U);
        finf[46] = 0x50; finf[47] = 0x11; /* FIN|ACK */
        wr16(finf + 48, 8192);
        push_rx(finf, 54);
    }
    memset(rbuf, 0, sizeof(rbuf));
    int r1 = bsd_recv(ts, rbuf, sizeof(rbuf) - 1, 0);
    CHECK(r1 == (int)hlen && strcmp(rbuf, http_resp) == 0, "TCP coalesced data+FIN delivers payload");
    int r2 = bsd_recv(ts, rbuf, sizeof(rbuf) - 1, 0);
    CHECK(r2 == 0, "TCP coalesced data+FIN delivers EOF second");
    CHECK(bsd_close_socket(ts) == 0, "TCP remote close");

    /* 9. Connected UDP socket */
    {
        int uc = bsd_socket(K68_AF_INET, K68_SOCK_DGRAM, K68_IPPROTO_UDP);
        int us = bsd_socket(K68_AF_INET, K68_SOCK_DGRAM, K68_IPPROTO_UDP);
        memset(sa, 0, sizeof(sa));
        wr16(sa + 0, K68_AF_INET); wr16(sa + 2, 9191); wr32(sa + 4, 0x7F000001U);
        CHECK(bsd_bind(us, sa, 16) == 0, "UDP srv bind");
        CHECK(bsd_connect(uc, sa, 16) == 0, "UDP connect returns 0");
        CHECK(bsd_send(uc, "CONUDP", 6, 0) == 6, "connected UDP send");
        memset(rbuf, 0, sizeof(rbuf));
        CHECK(bsd_recv(us, rbuf, sizeof(rbuf) - 1, 0) == 6 && strcmp(rbuf, "CONUDP") == 0, "connected UDP recv");
        bsd_close_socket(uc); bsd_close_socket(us);
    }

    /* 10. Non-blocking TCP connect (EINPROGRESS -> no POLLOUT in SYN_SENT -> SYN+ACK -> POLLOUT & SO_ERROR==0) */
    {
        /* Drain any queued frames first */
        uint8_t drain[1520];
        while (mock_recv(drain, sizeof(drain)) > 0) {}

        int nb = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
        CHECK(nb >= 0 && bsd_set_nonblock(nb, true) == 0, "NB TCP socket");
        memset(sa, 0, sizeof(sa));
        wr16(sa + 0, K68_AF_INET); wr16(sa + 2, 8088); wr32(sa + 4, 0x0A000202U);
        int crc = bsd_connect(nb, sa, 16);
        CHECK(crc == -1 && bsd_errno() == 115, "NB connect returns EINPROGRESS (115)");
        /* Check poll immediately before mock SYN+ACK is processed — actually mock_send queues SYN+ACK in rxq!
         * Verify TCP_ESTABLISHED after polling and SO_ERROR == 0 */
        int pev = bsd_poll_events(nb);
        CHECK((pev & 0x04) != 0, "NB connect POLLOUT true after SYN+ACK");
        uint8_t ov[4]; uint32_t ol = 4;
        CHECK(bsd_getsockopt(nb, 1, 4, ov, &ol) == 0 && rd32(ov) == 0, "NB connect SO_ERROR==0");

        /* Duplicate SYN-ACK in ESTABLISHED (rcv_nxt == 50001) emits re-ACK */
        {
            uint32_t tx_before = g_tx_seen;
            uint8_t sa_dup[54]; memset(sa_dup, 0, sizeof(sa_dup));
            memcpy(sa_dup + 0, g_guest_mac, 6); memcpy(sa_dup + 6, g_gw_mac, 6);
            wr16(sa_dup + 12, 0x0800);
            sa_dup[14] = 0x45; wr16(sa_dup + 16, 40); sa_dup[22] = 64; sa_dup[23] = 6;
            wr32(sa_dup + 26, 0x0A000202U); wr32(sa_dup + 30, 0x0A00020FU);
            wr16(sa_dup + 24, ip_csum(sa_dup + 14, 20));
            wr16(sa_dup + 34, 8088); wr16(sa_dup + 36, g_mock_cli_port);
            wr32(sa_dup + 38, 50000U); wr32(sa_dup + 42, g_mock_syn_seq + 1U);
            sa_dup[46] = 0x50; sa_dup[47] = 0x12; /* SYN|ACK */
            wr16(sa_dup + 48, 8192);
            push_rx(sa_dup, 54);
            net_poll();
            CHECK(g_tx_seen > tx_before, "dup SYN-ACK in ESTABLISHED emits ACK");
        }

        /* Test RST socket state: connect to port 8089 (no mock SYN+ACK), check POLLOUT is FALSE during SYN_SENT */
        int nb2 = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
        bsd_set_nonblock(nb2, true);
        wr16(sa + 2, 8089);
        CHECK(bsd_connect(nb2, sa, 16) == -1 && bsd_errno() == 115, "NB connect port 8089 EINPROGRESS");
        CHECK((bsd_poll_events(nb2) & 0x04) == 0, "POLLOUT is FALSE while in SYN_SENT");
        bsd_close_socket(nb2);

        /* 11. Out-of-order TCP reassembly: deliver seg2 before seg1 on nb */
        const char *p1 = "FIRST-PART-";
        const char *p2 = "SECOND-PART";
        uint32_t l1 = (uint32_t)strlen(p1), l2 = (uint32_t)strlen(p2);
        {
            uint8_t f2[128]; memset(f2, 0, sizeof(f2));
            memcpy(f2 + 0, g_guest_mac, 6); memcpy(f2 + 6, g_gw_mac, 6);
            wr16(f2 + 12, 0x0800);
            f2[14] = 0x45; wr16(f2 + 16, (uint16_t)(40U + l2)); f2[22] = 64; f2[23] = 6;
            wr32(f2 + 26, 0x0A000202U); wr32(f2 + 30, 0x0A00020FU);
            wr16(f2 + 24, ip_csum(f2 + 14, 20));
            wr16(f2 + 34, 8088); wr16(f2 + 36, g_mock_cli_port);
            wr32(f2 + 38, 50001U + l1); wr32(f2 + 42, g_mock_syn_seq + 1U);
            f2[46] = 0x50; f2[47] = 0x18; wr16(f2 + 48, 8192);
            memcpy(f2 + 54, p2, l2);
            push_rx(f2, 54U + l2);
            net_poll();

            uint8_t f1[128]; memset(f1, 0, sizeof(f1));
            memcpy(f1 + 0, g_guest_mac, 6); memcpy(f1 + 6, g_gw_mac, 6);
            wr16(f1 + 12, 0x0800);
            f1[14] = 0x45; wr16(f1 + 16, (uint16_t)(40U + l1)); f1[22] = 64; f1[23] = 6;
            wr32(f1 + 26, 0x0A000202U); wr32(f1 + 30, 0x0A00020FU);
            wr16(f1 + 24, ip_csum(f1 + 14, 20));
            wr16(f1 + 34, 8088); wr16(f1 + 36, g_mock_cli_port);
            wr32(f1 + 38, 50001U); wr32(f1 + 42, g_mock_syn_seq + 1U);
            f1[46] = 0x50; f1[47] = 0x18; wr16(f1 + 48, 8192);
            memcpy(f1 + 54, p1, l1);
            push_rx(f1, 54U + l1);
            net_poll();

            memset(rbuf, 0, sizeof(rbuf));
            int ro = bsd_recvfrom_nb(nb, rbuf, sizeof(rbuf) - 1, 0, NULL, NULL);
            CHECK(ro == (int)(l1 + l2) && strcmp(rbuf, "FIRST-PART-SECOND-PART") == 0,
                  "TCP OOO reassembly delivers seg1+seg2 in order");
        }
        /* Check SO_RCVBUF reports 131072 */
        ol = 4;
        CHECK(bsd_getsockopt(nb, 1, 8, ov, &ol) == 0 && rd32(ov) == 131072U, "SO_RCVBUF == 131072");

        /* Repeat bsd_connect on established socket returns EISCONN (106) without clobbering remote_port */
        wr16(sa + 2, 8089);
        CHECK(bsd_connect(nb, sa, 16) == -1 && bsd_errno() == 106, "repeat connect returns EISCONN (106)");

        /* Out-of-order segment with TCP_FIN followed by missing first segment delivers payload + EOF */
        {
            uint32_t base_seq = 50001U + l1 + l2;
            const char *f1p = "HEAD-";
            const char *f2p = "TAIL";
            uint32_t fl1 = (uint32_t)strlen(f1p), fl2 = (uint32_t)strlen(f2p);

            uint8_t f2[128]; memset(f2, 0, sizeof(f2));
            memcpy(f2 + 0, g_guest_mac, 6); memcpy(f2 + 6, g_gw_mac, 6);
            wr16(f2 + 12, 0x0800);
            f2[14] = 0x45; wr16(f2 + 16, (uint16_t)(40U + fl2)); f2[22] = 64; f2[23] = 6;
            wr32(f2 + 26, 0x0A000202U); wr32(f2 + 30, 0x0A00020FU);
            wr16(f2 + 24, ip_csum(f2 + 14, 20));
            wr16(f2 + 34, 8088); wr16(f2 + 36, g_mock_cli_port);
            wr32(f2 + 38, base_seq + fl1); wr32(f2 + 42, g_mock_syn_seq + 1U);
            f2[46] = 0x50; f2[47] = 0x19; /* PSH|ACK|FIN */
            wr16(f2 + 48, 8192);
            memcpy(f2 + 54, f2p, fl2);
            push_rx(f2, 54U + fl2);
            net_poll();

            uint8_t f1[128]; memset(f1, 0, sizeof(f1));
            memcpy(f1 + 0, g_guest_mac, 6); memcpy(f1 + 6, g_gw_mac, 6);
            wr16(f1 + 12, 0x0800);
            f1[14] = 0x45; wr16(f1 + 16, (uint16_t)(40U + fl1)); f1[22] = 64; f1[23] = 6;
            wr32(f1 + 26, 0x0A000202U); wr32(f1 + 30, 0x0A00020FU);
            wr16(f1 + 24, ip_csum(f1 + 14, 20));
            wr16(f1 + 34, 8088); wr16(f1 + 36, g_mock_cli_port);
            wr32(f1 + 38, base_seq); wr32(f1 + 42, g_mock_syn_seq + 1U);
            f1[46] = 0x50; f1[47] = 0x18; /* PSH|ACK */
            wr16(f1 + 48, 8192);
            memcpy(f1 + 54, f1p, fl1);
            push_rx(f1, 54U + fl1);
            net_poll();

            memset(rbuf, 0, sizeof(rbuf));
            int ro = bsd_recvfrom_nb(nb, rbuf, sizeof(rbuf) - 1, 0, NULL, NULL);
            CHECK(ro == (int)(fl1 + fl2) && strcmp(rbuf, "HEAD-TAIL") == 0,
                  "TCP OOO FIN delivers HEAD-TAIL in order");
            CHECK(bsd_recvfrom_nb(nb, rbuf, sizeof(rbuf) - 1, 0, NULL, NULL) == 0,
                  "TCP OOO FIN transitions to EOF");
        }
        bsd_close_socket(nb);
    }

    /* 12. DNS TTL cache hit (no extra TX frame on repeat lookup) */
    {
        uint32_t tx_before = g_tx_seen;
        uint32_t ip2 = 0;
        CHECK(net_dns_resolve("example.com", &ip2) == 0 && ip2 == 0x5DB8D822U, "DNS cache hit");
        CHECK(g_tx_seen == tx_before, "DNS cache avoided extra UDP query");
    }

    /* 13. External-IP packets do not evict gateway ARP entry */
    {
        uint32_t tx_before = g_tx_seen;
        for (uint32_t k = 1; k <= 20; k++) {
            uint8_t ef[42]; memset(ef, 0, sizeof(ef));
            memcpy(ef + 0, g_guest_mac, 6);
            ef[6] = 0xDE; ef[7] = 0xAD; ef[8] = 0xBE; ef[9] = 0xEF; ef[10] = 0x00; ef[11] = (uint8_t)k;
            wr16(ef + 12, 0x0800);
            ef[14] = 0x45; wr16(ef + 16, 28); ef[22] = 64; ef[23] = 17;
            wr32(ef + 26, 0x5DB8D800U + k); /* 93.184.216.1..20 (off-subnet) */
            wr32(ef + 30, 0x0A00020FU);
            wr16(ef + 24, ip_csum(ef + 14, 20));
            wr16(ef + 34, 12345); wr16(ef + 36, 54321); wr16(ef + 38, 8);
            push_rx(ef, 42);
            net_poll();
        }
        /* Ping gateway: must NOT need to re-ARP (only 1 TX ICMP Echo Request) */
        CHECK(net_ping(0x0A000202U, 2, 500, &rtt) == 0, "Gateway ping still works after external traffic");
        CHECK(g_tx_seen == tx_before + 1U, "Gateway ARP entry was not evicted by external IPs");
    }

    /* 14. bsdsocket SetErrnoPtr, WaitSelect, and SocketBaseTagList */
    {
        int my_errno = -1;
        bsd_set_errno_ptr(&my_errno, 4);
        CHECK(bsd_close_socket(999) == -1 && my_errno == 9, "SetErrnoPtr mirrors EBADF on invalid close");
        int s1 = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, 0);
        int s2 = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, 0);
        CHECK(s1 >= 0 && s2 >= 0 && my_errno == 0, "SetErrnoPtr mirrors 0 on valid socket");
        uint8_t addr[16]; memset(addr, 0, sizeof(addr));
        wr16(addr + 0, K68_AF_INET); wr16(addr + 2, 19090); wr32(addr + 4, 0x7F000001U);
        CHECK(bsd_bind(s1, addr, sizeof(addr)) == 0, "WaitSelect bind loopback");
        CHECK(bsd_listen(s1, 2) == 0, "WaitSelect listen loopback");
        CHECK(bsd_connect(s2, addr, sizeof(addr)) == 0, "WaitSelect connect loopback");
        uint32_t clen = sizeof(addr);
        int sc = bsd_accept(s1, addr, &clen);
        CHECK(sc >= 0, "WaitSelect accept loopback");

        uint32_t rfds[2] = {0, 0}, wfds[2] = {0, 0}, tv[2] = {0, 0};
        rfds[sc >> 5] |= (1U << (sc & 31));
        CHECK(bsd_wait_select(sc + 1, rfds, NULL, NULL, tv, NULL) == 0 && rfds[sc >> 5] == 0,
              "WaitSelect timeout returns 0 and clears rfds");
        wfds[s2 >> 5] |= (1U << (s2 & 31));
        CHECK(bsd_wait_select(s2 + 1, NULL, wfds, NULL, tv, NULL) == 1 && (wfds[s2 >> 5] & (1U << (s2 & 31))),
              "WaitSelect reports write-ready on loopback TCP");
        CHECK(bsd_send(s2, "PING", 4, 0) == 4, "WaitSelect send PING");
        rfds[0] = rfds[1] = 0;
        rfds[sc >> 5] |= (1U << (sc & 31));
        CHECK(bsd_wait_select(sc + 1, rfds, NULL, NULL, tv, NULL) == 1 && (rfds[sc >> 5] & (1U << (sc & 31))),
              "WaitSelect reports read-ready after loopback send");
        char rb[16]; memset(rb, 0, sizeof(rb));
        CHECK(bsd_recv(sc, rb, sizeof(rb) - 1, 0) == 4 && strcmp(rb, "PING") == 0, "WaitSelect recv PING");

        uint32_t tags_set[4] = {
            0x80000001U | (6U << 1), 42U, /* SET SBTC_ERRNO = 42 */
            0U, 0U
        };
        CHECK(bsd_socket_base_tag_list(tags_set) == 0, "SocketBaseTagList returns 0");
        CHECK(bsd_errno() == 42 && my_errno == 42 && bsd_getdtablesize() == 64, "SocketBaseTagList SET errno & dtablesize");
        uint32_t dtab = 0, eno = 0;
        uint32_t tags_get[6] = {
            0x80000000U | (8U << 1), dtab, /* SBTM_GETVAL(SBTC_DTABLESIZE) */
            0x80000000U | (6U << 1), eno,  /* SBTM_GETVAL(SBTC_ERRNO) */
            0U, 0U
        };
        CHECK(bsd_socket_base_tag_list(tags_get) == 0 && tags_get[1] == 64U && tags_get[3] == 42U,
              "SocketBaseTagList SBTM_GETVAL dtablesize=8 & errno=6");
        bsd_set_errno_ptr(NULL, 0);
        bsd_close_socket(sc); bsd_close_socket(s2); bsd_close_socket(s1);
    }

    /* 12. Roadshow v4 / AmiTCP 4.3 / MiamiDX extensions */
    {
        /* Address helpers */
        uint32_t ip = bsd_inet_makeaddr(10U, 0x00020FU);
        CHECK(ip == 0x0A00020FU, "Inet_MakeAddr(10, 0x00020F)");
        CHECK(bsd_inet_netof(ip) == 10U, "Inet_NetOf");
        CHECK(bsd_inet_lnaof(ip) == 0x00020FU, "Inet_LnaOf");
        CHECK(bsd_inet_network("10.0.2") == 0x000A0002U, "inet_network");
        uint32_t aton_out = 0;
        CHECK(bsd_inet_aton("192.168.1.5", &aton_out) == 1, "inet_aton");
        uint8_t ip4[4] = {0};
        CHECK(bsd_inet_pton(K68_AF_INET, "10.0.2.15", ip4) == 1 && ip4[0] == 10 && ip4[3] == 15, "inet_pton IPv4");
        char nbuf[64] = {0};
        CHECK(bsd_inet_ntop(K68_AF_INET, ip4, nbuf, sizeof(nbuf)) != 0 && strcmp(nbuf, "10.0.2.15") == 0, "inet_ntop IPv4");
        uint8_t ip6[16] = {0};
        CHECK(bsd_inet_pton(10, "::1", ip6) == 1 && ip6[15] == 1, "inet_pton IPv6 ::1");
        CHECK(bsd_in_local_addr(0x7F000001U) == 1 && bsd_in_local_addr(0x0A000205U) == 1, "In_LocalAddr");
        CHECK(bsd_in_can_forward(0x08080808U) == 1 && bsd_in_can_forward(0x7F000001U) == 0, "In_CanForward");

        /* Service / proto / net DB lookups & iterators */
        const uint8_t *sv = (const uint8_t *)(uintptr_t)bsd_getservbyname("https", "tcp");
        CHECK(sv != NULL, "getservbyname(https, tcp)");
        CHECK(bsd_getservbyport(80, "tcp") != 0, "getservbyport(80, tcp)");
        bsd_setservent(0);
        CHECK(bsd_getservent() != 0, "getservent");
        bsd_endservent();
        CHECK(bsd_getprotobyname("tcp") != 0 && bsd_getprotobynumber(17) != 0, "getprotobyname/bynumber");
        bsd_setprotoent(0);
        CHECK(bsd_getprotoent() != 0, "getprotoent");
        bsd_endprotoent();
        CHECK(bsd_getnetbyname("loopback") != 0 && bsd_getnetbyaddr(0x7F000000U, K68_AF_INET) != 0, "getnetbyname/byaddr");
        bsd_setnetent(0);
        CHECK(bsd_getnetent() != 0, "getnetent");
        bsd_endnetent();

        /* getaddrinfo / getnameinfo / gai_strerror */
        void *ai = NULL;
        CHECK(bsd_getaddrinfo("localhost", "https", NULL, &ai) == 0 && ai != NULL, "getaddrinfo(localhost, https)");
        bsd_freeaddrinfo(ai);
        CHECK(bsd_gai_strerror(0) != 0, "gai_strerror");

        /* Socket handoff + Dup2Socket */
        int hs = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, 0);
        CHECK(hs >= 0, "handoff socket create");
        int rid = bsd_release_socket(hs, -1);
        CHECK(rid >= 1000, "ReleaseSocket UNIQUE_ID");
        int hs2 = bsd_obtain_socket(rid, K68_AF_INET, K68_SOCK_STREAM, 0);
        CHECK(hs2 == hs, "ObtainSocket matches released fd");
        int dup_s = bsd_dup2_socket(hs2, -1);
        CHECK(dup_s >= 0 && dup_s != hs2, "Dup2Socket allocates duplicate");
        bsd_close_socket(dup_s);
        bsd_close_socket(hs2);

        /* SocketBaseTagList SBTC_HAVE_* APIs & release string */
        uint32_t ft[8] = {
            0x80000000U | (41U << 1), 0U, /* SBTC_HAVE_ROUTING_API */
            0x80000000U | (47U << 1), 0U, /* SBTC_HAVE_INTERFACE_API */
            0x80000000U | (29U << 1), 0U, /* SBTC_RELEASESTRPTR */
            0U, 0U
        };
        CHECK(bsd_socket_base_tag_list(ft) == 0 && ft[1] == 1U && ft[3] == 1U && ft[5] != 0U,
              "SocketBaseTagList HAVE_ROUTING/INTERFACE/RELEASESTRPTR");

        /* Interfaces, routes, DNS, stats, BPF, mbuf, RoadshowData */
        uintptr_t ifl = bsd_obtain_interface_list();
        CHECK(ifl != 0, "ObtainInterfaceList");
        bsd_release_interface_list((void *)ifl);

        uint32_t mtu = 0;
        uint32_t qt[4] = { 0x80000000U + 1900U + 5U, (uint32_t)(uintptr_t)&mtu, 0U, 0U };
        (void)qt;
        CHECK(bsd_add_interface_tag_list("ppp0", "Networks/ppp.device", 0, NULL) == 0, "AddInterfaceTagList ppp0");
        CHECK(bsd_remove_interface("ppp0", 1) == 0, "RemoveInterface ppp0");

        uintptr_t ri = bsd_get_route_info(K68_AF_INET, 0);
        CHECK(ri != 0, "GetRouteInfo");
        bsd_free_route_info((void *)ri);

        CHECK(bsd_add_dns("1.1.1.1") == 0, "AddDomainNameServer");
        uintptr_t dl = bsd_obtain_dns_list();
        CHECK(dl != 0, "ObtainDomainNameServerList");
        bsd_release_dns_list((void *)dl);
        CHECK(bsd_remove_dns("1.1.1.1") == 0, "RemoveDomainNameServer");

        char dom[64] = {0};
        bsd_set_default_domain_name("aix.local");
        CHECK(bsd_get_default_domain_name(dom, sizeof(dom)) == 1 && strcmp(dom, "aix.local") == 0, "Get/SetDefaultDomainName");

        uint32_t stats[8] = {0};
        CHECK(bsd_get_network_statistics(2, 1, stats, sizeof(stats)) == 0, "GetNetworkStatistics");

        CHECK(bsd_bpf_open(0) == 0, "bpf_open(0)");
        uint32_t dlt = 0;
        CHECK(bsd_bpf_ioctl(0, 0x4004426AU, &dlt) == 0 && dlt == 1U, "bpf_ioctl BIOCGDLT==EN10MB");
        CHECK(bsd_bpf_close(0) == 0, "bpf_close(0)");

        uintptr_t m1 = bsd_mbuf_gethdr();
        uintptr_t m2 = bsd_mbuf_get();
        CHECK(m1 != 0 && m2 != 0, "mbuf_gethdr/mbuf_get");
        CHECK(bsd_mbuf_copyback((void *)m1, 0, 5, "HELLO") == 0, "mbuf_copyback");
        CHECK(bsd_mbuf_copyback((void *)m2, 0, 6, "_WORLD") == 0, "mbuf_copyback 2");
        CHECK(bsd_mbuf_cat((void *)m1, (void *)m2) == 0, "mbuf_cat");
        char mb[16] = {0};
        CHECK(bsd_mbuf_copydata((void *)m1, 0, 11, mb) == 11 && strcmp(mb, "HELLO_WORLD") == 0, "mbuf_copydata across chain");
        bsd_mbuf_freem((void *)m1);

        CHECK(bsd_change_roadshow_data(NULL, "testkey", 4, "data") == 1, "ChangeRoadshowData");
        uintptr_t rsd = bsd_obtain_roadshow_data(0);
        CHECK(rsd != 0, "ObtainRoadshowData");
        bsd_release_roadshow_data((void *)rsd);
    }

    printf("[TCPIP-TEST] %d checks, %d failed (tx_frames=%u)\n", g_checks, g_fails, g_tx_seen);
    return g_fails ? 1 : 0;
}
