#ifndef AMIGAOS68K_K68_NET_H
#define AMIGAOS68K_K68_NET_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Clean-room AmigaOS68k TCP/IP Stack, bsdsocket.library v4.307, and POSIX Socket API */

#define K68_AF_INET      2
#define K68_SOCK_STREAM  1
#define K68_SOCK_DGRAM   2
#define K68_SOCK_RAW     3
#define K68_IPPROTO_TCP  6
#define K68_IPPROTO_UDP  17
#define K68_IPPROTO_ICMP 1

#define K68_MSG_PEEK     0x02U
#define K68_MSG_DONTWAIT 0x40U
#define K68_MSG_NOSIGNAL 0x4000U

typedef struct {
    uint16_t sin_family;
    uint16_t sin_port;      /* network byte order (big-endian) */
    uint32_t sin_addr;      /* network byte order (big-endian) */
    uint8_t  sin_zero[8];
} k68_sockaddr_in_t;

typedef struct {
    bool     present;
    bool     link_up;
    uint8_t  mac[6];
    uint32_t ip_be;
    uint32_t mask_be;
    uint32_t gw_be;
    uint32_t dns_be;
    uint32_t tx_pkts;
    uint32_t rx_pkts;
    uint32_t tx_bytes;
    uint32_t rx_bytes;
    bool     dhcp_ok;
} k68_net_info_t;

void net_init(void);
void net_poll(void);
void net_get_info(k68_net_info_t *out);
void net_set_static(uint32_t ip_be, uint32_t mask_be, uint32_t gw_be, uint32_t dns_be);
int  net_dhcp_acquire(uint32_t timeout_ms);
int  net_dns_resolve(const char *host, uint32_t *out_ip_be);
int  net_ping(uint32_t dst_ip_be, uint16_t seq, uint32_t timeout_ms, uint32_t *out_rtt_ms);
int  net_http_get(const char *url, char *out_buf, uint32_t max_len, uint32_t *out_len, int *out_status);

/* Clean-room bsdsocket.library v4.307 & internal POSIX socket backend */
int      bsd_socket(int domain, int type, int proto);
int      bsd_bind(int s, const void *addr, uint32_t addrlen);
int      bsd_listen(int s, int backlog);
int      bsd_accept(int s, void *addr, uint32_t *addrlen);
int      bsd_connect(int s, const void *addr, uint32_t addrlen);
int      bsd_sendto(int s, const void *buf, uint32_t len, uint32_t flags, const void *to, uint32_t tolen);
int      bsd_send(int s, const void *buf, uint32_t len, uint32_t flags);
int      bsd_recvfrom(int s, void *buf, uint32_t len, uint32_t flags, void *from, uint32_t *fromlen);
int      bsd_recv(int s, void *buf, uint32_t len, uint32_t flags);
int      bsd_shutdown(int s, int how);
int      bsd_setsockopt(int s, int level, int optname, const void *optval, uint32_t optlen);
int      bsd_getsockopt(int s, int level, int optname, void *optval, uint32_t *optlen);
int      bsd_getsockname(int s, void *addr, uint32_t *addrlen);
int      bsd_getpeername(int s, void *addr, uint32_t *addrlen);
int      bsd_ioctl_socket(int s, uint32_t req, void *argp);
int      bsd_close_socket(int s);
int      bsd_errno(void);
uint32_t bsd_inet_addr(const char *cp);
char    *bsd_inet_ntoa(uint32_t in_be);
void    *bsd_gethostbyname(const char *name);
int      bsd_gethostname(char *buf, int len);
uint32_t bsd_gethostid(void);
int      bsd_poll_readable(int s);
int      bsd_poll_events(int s);
int      bsd_accept_nb(int s, void *addr, uint32_t *addrlen);
int      bsd_recvfrom_nb(int s, void *buf, uint32_t len, uint32_t flags, void *from, uint32_t *fromlen);
int      bsd_set_nonblock(int s, bool nb);
int      bsd_bytes_avail(int s);
int      bsd_wait_select(int nfds, void *rfds, void *wfds, void *efds, void *timeout, uint32_t *sigmask);
void     bsd_set_socket_signals(uint32_t intmask, uint32_t iomask, uint32_t urgmask);
int      bsd_getdtablesize(void);
void     bsd_set_errno_ptr(int *errno_p, int size);
int      bsd_socket_base_tag_list(void *tags);

/* Internal tcpip_stack.c <-> bsd_roadshow_ext.c hooks */
void     bsd_int_set_errno(int e);
void    *bsd_int_get_errno_ptr(void);
void     bsd_int_get_sig_masks(uint32_t *intm, uint32_t *iom, uint32_t *urgm);
void     bsd_int_set_sig_masks(uint32_t intm, uint32_t iom, uint32_t urgm);
const char *bsd_int_get_hostname(void);
int      bsd_int_sock_get_meta(int s, int *type, int *proto, int *state,
                               uint32_t *local_ip, uint16_t *local_port,
                               uint32_t *remote_ip, uint16_t *remote_port,
                               uint32_t *rx_cnt, bool *peer_fin, bool *peer_rst);
int      bsd_int_sock_is_used(int s);
int      bsd_int_sock_dup(int old_s, int new_s);
void     bsd_int_sock_reset_slot(int s);
void     bsd_int_get_counts(uint32_t *rx_bytes, uint32_t *tx_bytes,
                            uint32_t *rx_pkts, uint32_t *tx_pkts);
int      bsd_ext_socket_base_tag_list(void *tags);
int      bsd_ext_ioctl_if(int s, uint32_t req, void *argp);
void     bsd_ext_bpf_tap(const uint8_t *frame, uint32_t len, bool is_tx);
void     bsd_ext_init(void);

/* Full Roadshow v4 / AmiTCP 4.3 / MiamiDX bsdsocket.library extensions
 * Pointer-returning functions return uintptr_t so m68k returns in %d0 per AmigaOS ABI
 * while remaining pointer-width safe on 64-bit host unit tests. */
int       bsd_obtain_socket(int id, int domain, int type, int proto);
int       bsd_release_socket(int sock, int id);
int       bsd_release_copy_of_socket(int sock, int id);
uint32_t  bsd_inet_lnaof(uint32_t in_be);
uint32_t  bsd_inet_netof(uint32_t in_be);
uint32_t  bsd_inet_makeaddr(uint32_t net, uint32_t host);
uint32_t  bsd_inet_network(const char *cp);
uintptr_t bsd_gethostbyaddr(const void *addr, int len, int type);
uintptr_t bsd_getnetbyname(const char *name);
uintptr_t bsd_getnetbyaddr(uint32_t net, int type);
uintptr_t bsd_getservbyname(const char *name, const char *proto);
uintptr_t bsd_getservbyport(int port, const char *proto);
uintptr_t bsd_getprotobyname(const char *name);
uintptr_t bsd_getprotobynumber(int proto);
void      bsd_vsyslog(int pri, const char *msg, void *args);
int       bsd_dup2_socket(int old_s, int new_s);
int       bsd_sendmsg(int sock, const void *msg, uint32_t flags);
int       bsd_recvmsg(int sock, void *msg, uint32_t flags);
int       bsd_get_socket_events(uint32_t *event_ptr);

/* Roadshow BPF (-366..-408) */
int       bsd_bpf_open(int channel);
int       bsd_bpf_close(int channel);
int       bsd_bpf_read(int channel, void *buffer, int len);
int       bsd_bpf_write(int channel, const void *buffer, int len);
int       bsd_bpf_set_notify_mask(uint32_t signal_mask, int channel);
int       bsd_bpf_set_interrupt_mask(int channel, uint32_t signal_mask);
int       bsd_bpf_ioctl(int channel, uint32_t command, void *buffer);
int       bsd_bpf_data_waiting(int channel);

/* Roadshow Route Management (-414..-438) */
int       bsd_add_route_tag_list(void *tags);
int       bsd_delete_route_tag_list(void *tags);
int       bsd_change_route_tag_list(void *tags);
void      bsd_free_route_info(void *buf);
uintptr_t bsd_get_route_info(int address_family, int flags);

/* Roadshow Interface Management (-444..-492, -732) */
int       bsd_add_interface_tag_list(const char *ifname, const char *devname, int unit, void *tags);
int       bsd_configure_interface_tag_list(const char *ifname, void *tags);
void      bsd_release_interface_list(void *list);
uintptr_t bsd_obtain_interface_list(void);
int       bsd_query_interface_tag_list(const char *ifname, void *tags);
int       bsd_create_addr_alloc_message_a(int version, int proto, const char *ifname, void **res_ptr, void *tags);
void      bsd_delete_addr_alloc_message(void *aam);
void      bsd_begin_interface_config(void *aam);
void      bsd_abort_interface_config(void *aam);
int       bsd_remove_interface(const char *ifname, int force);

/* Roadshow Monitor & Statistics (-498..-510) */
int       bsd_add_net_monitor_hook_tag_list(int type, void *hook, void *tags);
void      bsd_remove_net_monitor_hook(void *hook);
int       bsd_get_network_statistics(int type, int version, void *dest, int size);

/* Roadshow DNS Management (-516..-534, -702..-708) */
int       bsd_add_dns(const char *address);
int       bsd_remove_dns(const char *address);
void      bsd_release_dns_list(void *list);
uintptr_t bsd_obtain_dns_list(void);
int       bsd_get_default_domain_name(char *buffer, int buffer_size);
void      bsd_set_default_domain_name(const char *buffer);

/* Roadshow Local DB Iterators (-540..-588) */
void      bsd_setnetent(int stay_open);
void      bsd_endnetent(void);
uintptr_t bsd_getnetent(void);
void      bsd_setprotoent(int stay_open);
void      bsd_endprotoent(void);
uintptr_t bsd_getprotoent(void);
void      bsd_setservent(int stay_open);
void      bsd_endservent(void);
uintptr_t bsd_getservent(void);

/* Address Conversion (-594..-618) */
int       bsd_inet_aton(const char *cp, void *addr);
uintptr_t bsd_inet_ntop(int af, const void *src, char *dst, int size);
int       bsd_inet_pton(int af, const char *src, void *dst);
int       bsd_in_local_addr(uint32_t address_be);
int       bsd_in_can_forward(uint32_t address_be);

/* Kernel Memory (mbuf) (-624..-684) */
uintptr_t bsd_mbuf_copym(void *m, int off, int len);
int       bsd_mbuf_copyback(void *m, int off, int len, const void *cp);
int       bsd_mbuf_copydata(void *m, int off, int len, void *cp);
uintptr_t bsd_mbuf_free(void *m);
void      bsd_mbuf_freem(void *m);
uintptr_t bsd_mbuf_get(void);
uintptr_t bsd_mbuf_gethdr(void);
uintptr_t bsd_mbuf_prepend(void *m, int len);
int       bsd_mbuf_cat(void *m, void *n);
int       bsd_mbuf_adj(void *mp, int req_len);
uintptr_t bsd_mbuf_pullup(void *m, int len);

/* Server / RoadshowData / Reentrant DNS / IPF / RFC3493 (-690..-822) */
int       bsd_process_is_server(void *pr);
int       bsd_obtain_server_socket(void);
uintptr_t bsd_obtain_roadshow_data(int access);
void      bsd_release_roadshow_data(void *list);
int       bsd_change_roadshow_data(void *list, const char *name, uint32_t length, const void *data);
uintptr_t bsd_gethostbyname_r(const char *name, void *hp, void *buf, uint32_t buflen, int *he);
uintptr_t bsd_gethostbyaddr_r(const void *addr, int len, int type, void *hp, void *buf, uint32_t buflen, int *he);
int       bsd_ipf_open(int channel);
int       bsd_ipf_close(int channel);
int       bsd_ipf_ioctl(int channel, uint32_t cmd, void *buf);
int       bsd_ipf_log_read(int channel, void *buf, int len);
int       bsd_ipf_log_data_waiting(int channel);
int       bsd_ipf_set_notify_mask(int channel, uint32_t mask);
int       bsd_ipf_set_interrupt_mask(int channel, uint32_t mask);
void      bsd_freeaddrinfo(void *ai);
int       bsd_getaddrinfo(const char *hostname, const char *servname, const void *hints, void **res);
uintptr_t bsd_gai_strerror(int errnum);
int       bsd_getnameinfo(const void *sa, uint32_t salen, char *host, uint32_t hostlen, char *serv, uint32_t servlen, uint32_t flags);


/* Guest Wi-Fi discovery, auto-negotiation & WPA1/WPA2 control (via KPV_WIFI_BASE) */
#define K68_WIFI_SEC_AUTO      0
#define K68_WIFI_SEC_WPA2_PSK  1
#define K68_WIFI_SEC_WPA1_PSK  2
#define K68_WIFI_SEC_WPA_MIXED 3
#define K68_WIFI_SEC_OPEN      4

typedef struct {
    char     ssid[33];
    char     bssid[20];
    uint8_t  channel;
    int8_t   rssi_dbm;
    uint8_t  quality_pct;
    bool     hidden;
    bool     has_wpa1;
    bool     has_wpa2;
    bool     has_wep;
    bool     has_wpa3;
    uint8_t  best_proto;
    uint8_t  pairwise;
    uint8_t  group;
    char     sec_label[20];
} k68_wifi_ap_t;

typedef struct {
    int      dev_count;
    int      dev_idx;
    int      bus;
    int      state;
    bool     present;
    bool     fw_loaded;
    bool     rfkill_hw;
    bool     radio_ready;
    bool     connected;
    uint32_t fw_size;
    uint32_t fw_tlvs;
    uint8_t  channel;
    int8_t   rssi_dbm;
    uint8_t  quality_pct;
    uint8_t  proto;
    uint8_t  pairwise;
    uint8_t  group;
    int      ap_count;
    int      last_err;
    char     name[64];
    char     hwid[64];
    char     fw_name[64];
    char     ssid[33];
    char     bssid[20];
    char     msg[96];
} k68_wifi_status_t;

int k68_wifi_get_status(int dev_idx, k68_wifi_status_t *out);
int k68_wifi_load_firmware_from_sys(int dev_idx, const char *fw_name);
int k68_wifi_scan(int dev_idx);
int k68_wifi_get_ap(int ap_idx, k68_wifi_ap_t *out);
int k68_wifi_connect(int dev_idx, const char *ssid, const char *psk, int sec_mode);
int k68_wifi_disconnect(int dev_idx);

/* AmigaDOS networking CLI commands */
int cmd_ifconfig(const char *args);
int cmd_ping(const char *args);
int cmd_netstat(const char *args);
int cmd_wget(const char *args);
int cmd_curl(const char *args);
int cmd_nslookup(const char *args);
int cmd_httpserve(const char *args);
int cmd_wifi(const char *args);

/* Host unit-test loopback frame injection hook (unused on bare-metal) */
#ifndef K68_NET_NO_TEST_HOOKS
typedef struct {
    int  (*send_frame)(const void *frame, uint32_t len);
    int  (*recv_frame)(void *buf, uint32_t max_len);
    uint64_t (*now_ms)(void);
    const uint8_t *mac;
} k68_net_backend_t;
void net_set_test_backend(const k68_net_backend_t *be);
#endif

#endif /* AMIGAOS68K_K68_NET_H */
