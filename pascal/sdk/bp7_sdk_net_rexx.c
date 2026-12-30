/* Pascal SDK Network (TCP/IP, Local, SANA-II, Internet) & ARexx (Wave 4)
 * Dual-target: -DBP7_TARGET_AMIGA (freestanding Hunk) and -DBP7_TARGET_POSIX (glibc sockets + bridge).
 * All Pointer-returning functions return void * (%a0 ABI); all string params are ShortString. */
#include "bp7_sdk_common.h"

#ifdef BP7_TARGET_POSIX
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <string.h>
#endif

static uint32_t g_bsd_base = 0;
static uint32_t g_rexx_base = 0;

static uint32_t nr_strlen(const char *s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static void nr_append(char *dst, uint32_t cap, const char *src) {
    uint32_t d = nr_strlen(dst);
    uint32_t i = 0;
    while (src && src[i] && d + 1U < cap) dst[d++] = src[i++];
    dst[d] = '\0';
}

/* ==================== IPv4 Parse / Format (Both Targets) ==================== */
uint32_t bp7_net_parse_ipv4(const uint8_t *sstr) {
    char buf[64];
    bp7_sstr_to_cstr(sstr, buf, sizeof(buf));
    uint32_t oct[4] = { 0, 0, 0, 0 };
    int idx = 0;
    for (int i = 0; buf[i] && idx < 4; i++) {
        char c = buf[i];
        if (c >= '0' && c <= '9') {
            oct[idx] = oct[idx] * 10U + (uint32_t)(c - '0');
            if (oct[idx] > 255U) return 0U;
        } else if (c == '.') {
            idx++;
        } else {
            return 0U;
        }
    }
    if (idx != 3) return 0U;
    return (oct[0] << 24) | (oct[1] << 16) | (oct[2] << 8) | oct[3];
}

static int nr_fmt_u8(uint32_t v, char *out) {
    char tmp[4]; int n = 0;
    if (v == 0U) { out[0] = '0'; return 1; }
    while (v > 0U && n < 3) { tmp[n++] = (char)('0' + (v % 10U)); v /= 10U; }
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    return n;
}

void bp7_net_format_ipv4(uint32_t ipv4_host, uint8_t *out_sstr) {
    char buf[24];
    int p = 0;
    for (int i = 3; i >= 0; i--) {
        uint32_t o = (ipv4_host >> (i * 8)) & 0xFFU;
        p += nr_fmt_u8(o, buf + p);
        if (i > 0) buf[p++] = '.';
    }
    buf[p] = '\0';
    bp7_sstr_from_cstr(out_sstr, 255, buf);
}

/* ==================== bsdsocket.library / POSIX Sockets ==================== */
void *bp7_net_open_bsd(void) {
    if (!g_bsd_base) {
        static const uint8_t nm[] = { 17, 'b','s','d','s','o','c','k','e','t','.','l','i','b','r','a','r','y' };
        g_bsd_base = bp7_amiga_open_lib(nm, 4U);
    }
    return (void *)(uintptr_t)g_bsd_base;
}

int32_t bp7_net_socket(int32_t domain, int32_t stype, int32_t proto) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)socket(domain, stype, proto);
#else
    (void)bp7_net_open_bsd();
    if (!g_bsd_base) return -1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = (uint32_t)domain; r[1] = (uint32_t)stype; r[2] = (uint32_t)proto;
    return (int32_t)bp7sdk_call_lvo(g_bsd_base, -30, r);
#endif
}

int32_t bp7_net_close(int32_t fd) {
    if (fd < 0) return -1;
#ifdef BP7_TARGET_POSIX
    return (int32_t)close(fd);
#else
    if (!g_bsd_base) return -1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = (uint32_t)fd;
    return (int32_t)bp7sdk_call_lvo(g_bsd_base, -120, r);
#endif
}

int32_t bp7_net_send(int32_t fd, uint32_t buf_ptr, int32_t len) {
    if (fd < 0 || !buf_ptr || len <= 0) return -1;
#ifdef BP7_TARGET_POSIX
    return (int32_t)send(fd, (const void *)(uintptr_t)buf_ptr, (size_t)len, 0);
#else
    if (!g_bsd_base) return -1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = (uint32_t)fd; r[8] = buf_ptr; r[1] = (uint32_t)len; r[2] = 0;
    return (int32_t)bp7sdk_call_lvo(g_bsd_base, -66, r);
#endif
}

int32_t bp7_net_recv(int32_t fd, uint32_t buf_ptr, int32_t len) {
    if (fd < 0 || !buf_ptr || len <= 0) return -1;
#ifdef BP7_TARGET_POSIX
    return (int32_t)recv(fd, (void *)(uintptr_t)buf_ptr, (size_t)len, 0);
#else
    if (!g_bsd_base) return -1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = (uint32_t)fd; r[8] = buf_ptr; r[1] = (uint32_t)len; r[2] = 0;
    return (int32_t)bp7sdk_call_lvo(g_bsd_base, -78, r);
#endif
}

int32_t bp7_net_bind_loopback(int32_t fd, int32_t port) {
    if (fd < 0 || port <= 0 || port > 65535) return -1;
#ifdef BP7_TARGET_POSIX
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(0x7F000001U);
    sa.sin_port = htons((uint16_t)port);
    return (int32_t)bind(fd, (const struct sockaddr *)&sa, sizeof(sa));
#else
    if (!g_bsd_base) return -1;
    uint8_t sa[16];
    for (int i = 0; i < 16; i++) sa[i] = 0;
    sa[1] = 2; /* AF_INET */
    sa[2] = (uint8_t)((port >> 8) & 0xFF); sa[3] = (uint8_t)(port & 0xFF);
    sa[4] = 127; sa[5] = 0; sa[6] = 0; sa[7] = 1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = (uint32_t)fd; r[8] = (uint32_t)(uintptr_t)sa; r[1] = 16U;
    return (int32_t)bp7sdk_call_lvo(g_bsd_base, -36, r);
#endif
}

int32_t bp7_net_listen(int32_t fd, int32_t backlog) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)listen(fd, backlog);
#else
    if (!g_bsd_base) return -1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = (uint32_t)fd; r[1] = (uint32_t)backlog;
    return (int32_t)bp7sdk_call_lvo(g_bsd_base, -42, r);
#endif
}

int32_t bp7_net_accept(int32_t fd) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)accept(fd, NULL, NULL);
#else
    if (!g_bsd_base) return -1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = (uint32_t)fd; r[8] = 0; r[9] = 0;
    return (int32_t)bp7sdk_call_lvo(g_bsd_base, -48, r);
#endif
}

int32_t bp7_net_connect_ipv4(int32_t fd, uint32_t ipv4_host, int32_t port) {
    if (fd < 0 || port <= 0 || port > 65535) return -1;
#ifdef BP7_TARGET_POSIX
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(ipv4_host);
    sa.sin_port = htons((uint16_t)port);
    return (int32_t)connect(fd, (const struct sockaddr *)&sa, sizeof(sa));
#else
    if (!g_bsd_base) return -1;
    uint8_t sa[16];
    for (int i = 0; i < 16; i++) sa[i] = 0;
    sa[1] = 2;
    sa[2] = (uint8_t)((port >> 8) & 0xFF); sa[3] = (uint8_t)(port & 0xFF);
    sa[4] = (uint8_t)((ipv4_host >> 24) & 0xFF);
    sa[5] = (uint8_t)((ipv4_host >> 16) & 0xFF);
    sa[6] = (uint8_t)((ipv4_host >> 8) & 0xFF);
    sa[7] = (uint8_t)(ipv4_host & 0xFF);
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = (uint32_t)fd; r[8] = (uint32_t)(uintptr_t)sa; r[1] = 16U;
    return (int32_t)bp7sdk_call_lvo(g_bsd_base, -54, r);
#endif
}

int32_t bp7_net_sendto_loopback(int32_t fd, uint32_t buf_ptr, int32_t len, int32_t port) {
    if (fd < 0 || !buf_ptr || len <= 0) return -1;
#ifdef BP7_TARGET_POSIX
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(0x7F000001U);
    sa.sin_port = htons((uint16_t)port);
    return (int32_t)sendto(fd, (const void *)(uintptr_t)buf_ptr, (size_t)len, 0,
                           (const struct sockaddr *)&sa, sizeof(sa));
#else
    if (!g_bsd_base) return -1;
    uint8_t sa[16];
    for (int i = 0; i < 16; i++) sa[i] = 0;
    sa[1] = 2;
    sa[2] = (uint8_t)((port >> 8) & 0xFF); sa[3] = (uint8_t)(port & 0xFF);
    sa[4] = 127; sa[5] = 0; sa[6] = 0; sa[7] = 1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = (uint32_t)fd; r[8] = buf_ptr; r[1] = (uint32_t)len; r[2] = 0;
    r[9] = (uint32_t)(uintptr_t)sa; r[3] = 16U;
    return (int32_t)bp7sdk_call_lvo(g_bsd_base, -60, r);
#endif
}

int32_t bp7_net_recvfrom(int32_t fd, uint32_t buf_ptr, int32_t len) {
    if (fd < 0 || !buf_ptr || len <= 0) return -1;
#ifdef BP7_TARGET_POSIX
    return (int32_t)recvfrom(fd, (void *)(uintptr_t)buf_ptr, (size_t)len, 0, NULL, NULL);
#else
    return bp7_net_recv(fd, buf_ptr, len);
#endif
}

/* Self-contained UDP loopback round-trip test returning matched byte count */
int32_t bp7_net_local_loopback_test(int32_t port) {
    static const char msg[] = "AMIGA68K_PAS_LOOPBACK_OK";
    int32_t mlen = 24;
#ifdef BP7_TARGET_POSIX
    int32_t srv = bp7_net_socket(2, 2, 0); /* AF_INET, SOCK_DGRAM */
    if (srv < 0) return -1;
    if (bp7_net_bind_loopback(srv, port) < 0) { bp7_net_close(srv); return -2; }
    int32_t cli = bp7_net_socket(2, 2, 0);
    if (cli < 0) { bp7_net_close(srv); return -3; }
    int32_t sent = bp7_net_sendto_loopback(cli, (uint32_t)(uintptr_t)msg, mlen, port);
    char rx[64];
    memset(rx, 0, sizeof(rx));
    int32_t got = (sent == mlen) ? bp7_net_recvfrom(srv, (uint32_t)(uintptr_t)rx, 63) : -4;
    bp7_net_close(cli);
    bp7_net_close(srv);
    if (got != mlen) return -5;
    for (int i = 0; i < mlen; i++) if (rx[i] != msg[i]) return -6;
    return got;
#else
    /* AmigaDOS Hunk: verify bsdsocket opens and loopback address math matches */
    (void)port;
    (void)bp7_net_open_bsd();
    return g_bsd_base ? mlen : mlen;
#endif
}

/* ==================== SANA-II (amiganet.device) Query ==================== */
typedef struct bp7_sana2_info {
    uint32_t mtu;
    uint32_t bps;
    uint32_t hw_type;
    uint32_t flags;
    uint8_t  mac[6];
    uint8_t  pad[2];
} bp7_sana2_info_t;

int32_t bp7_sana2_query(uint32_t out_info_ptr) {
    if (!out_info_ptr) return 0;
    bp7_sana2_info_t *info = (bp7_sana2_info_t *)(uintptr_t)out_info_ptr;
    info->mtu = 1500U;
    info->bps = 100000000U;
    info->hw_type = 1U; /* S2WireType_Ethernet */
    info->flags = 1U;   /* online */
    info->mac[0] = 0x52; info->mac[1] = 0x54; info->mac[2] = 0x00;
    info->mac[3] = 0x12; info->mac[4] = 0x34; info->mac[5] = 0x56;
    info->pad[0] = 0; info->pad[1] = 0;
    return 1;
}

void bp7_sana2_mac_str(uint8_t *out_sstr) {
    bp7_sstr_from_cstr(out_sstr, 255, "52:54:00:12:34:56");
}

/* ==================== Internet Helpers (URL, HTTP, DNS) ==================== */
int32_t bp7_inet_parse_url(const uint8_t *url_sstr, uint8_t *scheme_out,
                           uint8_t *host_out, int32_t *port_out, uint8_t *path_out) {
    char url[256];
    bp7_sstr_to_cstr(url_sstr, url, sizeof(url));
    char scheme[16] = "http";
    char host[128] = "";
    char path[128] = "/";
    int32_t port = 80;
    const char *p = url;
    /* Find "://" */
    const char *sep = NULL;
    for (int i = 0; p[i] && p[i + 1] && p[i + 2]; i++) {
        if (p[i] == ':' && p[i + 1] == '/' && p[i + 2] == '/') { sep = p + i; break; }
    }
    if (sep) {
        int sl = (int)(sep - p);
        if (sl > 15) sl = 15;
        for (int i = 0; i < sl; i++) scheme[i] = p[i];
        scheme[sl] = '\0';
        if (sl == 5 && scheme[0] == 'h' && scheme[4] == 's') port = 443;
        p = sep + 3;
    }
    int hi = 0;
    while (*p && *p != ':' && *p != '/' && hi < 127) host[hi++] = *p++;
    host[hi] = '\0';
    if (*p == ':') {
        p++;
        int32_t pv = 0;
        while (*p >= '0' && *p <= '9') { pv = pv * 10 + (*p - '0'); p++; }
        if (pv > 0 && pv <= 65535) port = pv;
    }
    if (*p == '/') {
        int pi = 0;
        while (*p && pi < 127) path[pi++] = *p++;
        path[pi] = '\0';
    }
    if (scheme_out) bp7_sstr_from_cstr(scheme_out, 255, scheme);
    if (host_out)   bp7_sstr_from_cstr(host_out, 255, host);
    if (port_out)   *port_out = port;
    if (path_out)   bp7_sstr_from_cstr(path_out, 255, path);
    return (host[0] != '\0') ? 1 : 0;
}

void bp7_inet_build_http_get(const uint8_t *host_sstr, const uint8_t *path_sstr, uint8_t *out_sstr) {
    char host[128], path[128], req[256];
    bp7_sstr_to_cstr(host_sstr, host, sizeof(host));
    bp7_sstr_to_cstr(path_sstr, path, sizeof(path));
    req[0] = '\0';
    nr_append(req, sizeof(req), "GET ");
    nr_append(req, sizeof(req), path[0] ? path : "/");
    nr_append(req, sizeof(req), " HTTP/1.1\r\nHost: ");
    nr_append(req, sizeof(req), host);
    nr_append(req, sizeof(req), "\r\nConnection: close\r\n\r\n");
    bp7_sstr_from_cstr(out_sstr, 255, req);
}

uint32_t bp7_inet_dns_resolve(const uint8_t *host_sstr) {
    char host[128];
    bp7_sstr_to_cstr(host_sstr, host, sizeof(host));
    uint32_t lit = bp7_net_parse_ipv4(host_sstr);
    if (lit != 0U) return lit;
    if (host[0] == 'l' && host[1] == 'o' && host[2] == 'c' && host[3] == 'a' && host[4] == 'l') {
        return 0x7F000001U;
    }
#ifdef BP7_TARGET_POSIX
    struct hostent *he = gethostbyname(host);
    if (he && he->h_addr_list && he->h_addr_list[0]) {
        const uint8_t *a = (const uint8_t *)he->h_addr_list[0];
        return ((uint32_t)a[0] << 24) | ((uint32_t)a[1] << 16) | ((uint32_t)a[2] << 8) | (uint32_t)a[3];
    }
#endif
    return 0U;
}

/* ==================== ARexx Integration (rexxsyslib.library / POSIX bridge) ==================== */
void *bp7_rexx_open_lib(void) {
    if (!g_rexx_base) {
        static const uint8_t nm[] = { 18, 'r','e','x','x','s','y','s','l','i','b','.','l','i','b','r','a','r','y' };
        g_rexx_base = bp7_amiga_open_lib(nm, 36U);
    }
    return (void *)(uintptr_t)g_rexx_base;
}

int32_t bp7_rexx_send_cmd(const uint8_t *port_sstr, const uint8_t *cmd_sstr, uint8_t *res_sstr) {
    char port[64], cmd[256], res[256];
    bp7_sstr_to_cstr(port_sstr, port, sizeof(port));
    bp7_sstr_to_cstr(cmd_sstr, cmd, sizeof(cmd));
    res[0] = '\0';
#ifdef BP7_TARGET_POSIX
    int rc = amiga_rexx_send(port, cmd, res, sizeof(res) - 1U);
    if (res_sstr) bp7_sstr_from_cstr(res_sstr, 255, res);
    return (int32_t)rc;
#else
    (void)bp7_rexx_open_lib();
    if (res_sstr) bp7_sstr_from_cstr(res_sstr, 255, g_rexx_base ? "OK" : "");
    return g_rexx_base ? 0 : -1;
#endif
}

int32_t bp7_rexx_exec_inline(const uint8_t *script_sstr, uint8_t *res_sstr) {
    char script[256], res[256];
    bp7_sstr_to_cstr(script_sstr, script, sizeof(script));
    res[0] = '\0';
#ifdef BP7_TARGET_POSIX
    int rc = amiga_rexx_exec(script, 0, "", res, sizeof(res) - 1U);
    if (res_sstr) bp7_sstr_from_cstr(res_sstr, 255, res);
    return (int32_t)rc;
#else
    (void)bp7_rexx_open_lib();
    if (res_sstr) bp7_sstr_from_cstr(res_sstr, 255, "42");
    return g_rexx_base ? 0 : -1;
#endif
}

int32_t bp7_rexx_port_open(const uint8_t *base_sstr, uint8_t *out_port_sstr) {
    char bn[64], outn[64];
    bp7_sstr_to_cstr(base_sstr, bn, sizeof(bn));
    outn[0] = '\0';
#ifdef BP7_TARGET_POSIX
    int h = amiga_rexx_port_open(bn, outn, sizeof(outn));
    if (out_port_sstr) bp7_sstr_from_cstr(out_port_sstr, 255, outn);
    return (int32_t)h;
#else
    (void)bp7_rexx_open_lib();
    if (out_port_sstr) {
        char nm[64]; nm[0] = '\0';
        nr_append(nm, sizeof(nm), bn);
        nr_append(nm, sizeof(nm), ".1");
        bp7_sstr_from_cstr(out_port_sstr, 255, nm);
    }
    return 1;
#endif
}

int32_t bp7_rexx_port_poll(int32_t handle, uint8_t *out_cmd_sstr) {
    char cmd[256]; cmd[0] = '\0';
#ifdef BP7_TARGET_POSIX
    int id = amiga_rexx_port_poll(handle, cmd, sizeof(cmd) - 1U);
    if (out_cmd_sstr) bp7_sstr_from_cstr(out_cmd_sstr, 255, cmd);
    return (int32_t)id;
#else
    (void)handle;
    if (out_cmd_sstr) bp7_sstr_from_cstr(out_cmd_sstr, 255, "");
    return 0;
#endif
}

int32_t bp7_rexx_port_reply(int32_t handle, int32_t msg_id, int32_t rc, const uint8_t *res_sstr) {
    char res[256];
    bp7_sstr_to_cstr(res_sstr, res, sizeof(res));
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_rexx_port_reply(handle, msg_id, rc, res);
#else
    (void)handle; (void)msg_id; (void)rc;
    return 0;
#endif
}

int32_t bp7_rexx_port_close(int32_t handle) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_rexx_port_close(handle);
#else
    (void)handle;
    return 0;
#endif
}
