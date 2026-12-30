/*
 * AmigaWebIRC 1.1 (AmigaOS68k MC68060 POSIX + mbedTLS 3.6.2 + Workbench GUI)
 * Adapted from Google Drive AmigaWork/AmigaWebIRC/AmigaWebIRC.c (MIT License, Karl Sheldon).
 * Fixes & enhancements:
 *   - Fixed 1-byte memmove overflow in join_channel() (sizeof(channel_name) - 2).
 *   - Ported bsdsocket/AmiSSL to POSIX sockets + mbedTLS 3.6.2 (strict CA + SNI, optional --insecure).
 *   - Replaced GadTools UI with AmigaOS68k Workbench surface + CP437 8x16 font.
 *   - Added irc:// / ircs:// URI parsing, --send automation, /join /part /nick /me /msg /quit commands.
 */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

#define APP_NAME     "AmigaWebIRC 1.1"
#define MAX_LINES    128
#define LINE_SIZE    160
#define INPUT_SIZE   240
#define SERVER_SIZE  128
#define NICK_SIZE    32
#define CHANNEL_SIZE 64
#define INBUF_SIZE   4096
#define OUTBUF_SIZE  4096

static char g_server[SERVER_SIZE]   = "irc.libera.chat";
static unsigned g_port              = 6697;
static char g_nick[NICK_SIZE]       = "Amiga060";
static char g_channel[CHANNEL_SIZE] = "#amiga";
static char g_send_after[INPUT_SIZE]= "";
static bool g_use_tls               = true;
static bool g_insecure              = false;
static bool g_cli_only              = false;
static int  g_hold_ms               = 0;

static int  g_sock                  = -1;
static bool g_connected             = false;
static bool g_registered            = false;
static bool g_joined                = false;
static bool g_sent_initial          = false;

static mbedtls_ssl_context      g_ssl;
static mbedtls_ssl_config       g_conf;
static mbedtls_x509_crt         g_cacert;
static mbedtls_ctr_drbg_context g_ctr_drbg;
static mbedtls_entropy_context  g_entropy;
static bool g_tls_inited            = false;

static char g_inbuf[INBUF_SIZE];
static int  g_inbuf_used = 0;
static char g_outbuf[OUTBUF_SIZE];
static int  g_outbuf_used = 0;

static char     g_lines[MAX_LINES][LINE_SIZE];
static uint32_t g_line_colors[MAX_LINES];
static int      g_line_start = 0;
static int      g_line_count = 0;
static bool     g_dirty = true;
static char     g_input[INPUT_SIZE];
static volatile sig_atomic_t g_stop = 0;

static void on_sig(int s) { (void)s; g_stop = 1; }

static uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static void log_line_col(uint32_t col, const char *text) {
    char clean[LINE_SIZE];
    int i;
    if (!text) text = "";
    for (i = 0; i < LINE_SIZE - 1 && text[i]; i++) {
        unsigned char c = (unsigned char)text[i];
        clean[i] = (c >= 32 && c < 127) ? (char)c : ' ';
    }
    clean[i] = 0;
    int slot;
    if (g_line_count < MAX_LINES) {
        slot = (g_line_start + g_line_count) % MAX_LINES;
        g_line_count++;
    } else {
        slot = g_line_start;
        g_line_start = (g_line_start + 1) % MAX_LINES;
    }
    strcpy(g_lines[slot], clean);
    g_line_colors[slot] = col;
    g_dirty = true;
    printf("[IRC] %s\n", clean);
    fflush(stdout);
}

static void log_printf(uint32_t col, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    log_line_col(col, buf);
}

static int net_queue_bytes(const char *data, int len) {
    if (len <= 0) return 1;
    if (len > OUTBUF_SIZE - g_outbuf_used) {
        log_line_col(0xFFFC8181U, "Outgoing queue full; discarded.");
        return 0;
    }
    memcpy(g_outbuf + g_outbuf_used, data, (size_t)len);
    g_outbuf_used += len;
    return 1;
}

static int net_queuef(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    if (!g_connected) return 0;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf) - 2, fmt, ap);
    va_end(ap);
    if (n < 0) return 0;
    if (n > (int)sizeof(buf) - 3) n = (int)sizeof(buf) - 3;
    buf[n++] = '\r';
    buf[n++] = '\n';
    buf[n] = 0;
    return net_queue_bytes(buf, n);
}

static int mbed_bio_send(void *ctx, const unsigned char *buf, size_t len) {
    int fd = *(int *)ctx;
    ssize_t r = send(fd, buf, len, 0);
    if (r < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) return MBEDTLS_ERR_SSL_WANT_WRITE;
        return MBEDTLS_ERR_NET_SEND_FAILED;
    }
    return (int)r;
}

static int mbed_bio_recv(void *ctx, unsigned char *buf, size_t len) {
    int fd = *(int *)ctx;
    ssize_t r = recv(fd, buf, len, 0);
    if (r < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) return MBEDTLS_ERR_SSL_WANT_READ;
        return MBEDTLS_ERR_NET_RECV_FAILED;
    }
    if (r == 0) return MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY;
    return (int)r;
}

static void close_connection(void) {
    if (g_use_tls && g_tls_inited) {
        if (g_connected) (void)mbedtls_ssl_close_notify(&g_ssl);
        mbedtls_ssl_free(&g_ssl);
        mbedtls_ssl_config_free(&g_conf);
        mbedtls_x509_crt_free(&g_cacert);
        mbedtls_ctr_drbg_free(&g_ctr_drbg);
        mbedtls_entropy_free(&g_entropy);
        g_tls_inited = false;
    }
    if (g_sock >= 0) { close(g_sock); g_sock = -1; }
    g_connected = false;
    g_registered = false;
    g_joined = false;
    g_inbuf_used = 0;
    g_outbuf_used = 0;
}

static int net_flush(void) {
    while (g_connected && g_outbuf_used > 0) {
        int n = 0;
        if (g_use_tls && g_tls_inited) {
            n = mbedtls_ssl_write(&g_ssl, (const unsigned char *)g_outbuf, (size_t)g_outbuf_used);
            if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE) return 1;
        } else {
            ssize_t r = send(g_sock, g_outbuf, (size_t)g_outbuf_used, 0);
            if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return 1;
            n = (int)r;
        }
        if (n > 0) {
            g_outbuf_used -= n;
            if (g_outbuf_used > 0) memmove(g_outbuf, g_outbuf + n, (size_t)g_outbuf_used);
        } else {
            log_line_col(0xFFFC8181U, "Connection lost while sending.");
            close_connection();
            return 0;
        }
    }
    return 1;
}

/* Fixed 1-byte memmove overflow from original AmigaWebIRC.c:343 */
static void normalize_channel(char *ch, size_t cap) {
    if (!ch || !ch[0] || cap < 3) return;
    if (ch[0] != '#' && ch[0] != '&') {
        memmove(ch + 1, ch, cap - 2);
        ch[0] = '#';
        ch[cap - 1] = '\0';
    }
}

static void join_channel(const char *ch_arg) {
    if (!g_connected) { log_line_col(0xFFF6E05EU, "Connect to a server first."); return; }
    if (ch_arg && ch_arg[0] && ch_arg != g_channel) {
        snprintf(g_channel, sizeof(g_channel), "%s", ch_arg);
    }
    if (!g_channel[0]) return;
    normalize_channel(g_channel, sizeof(g_channel));
    net_queuef("JOIN %s", g_channel);
    log_printf(0xFF63B3EDU, "Joining %s", g_channel);
    g_joined = true;
}

static void process_irc_line(char *line) {
    if (!line[0]) return;
    if (strncmp(line, "PING ", 5) == 0) {
        net_queuef("PONG %s", line + 5);
        net_flush();
        log_line_col(0xFFA0AEC0U, "Server PING; PONG sent.");
        return;
    }
    char *prefix = NULL, *nick = NULL, *cmd = line;
    if (line[0] == ':') {
        prefix = line + 1;
        cmd = strchr(prefix, ' ');
        if (!cmd) { log_line_col(0xFFE2E8F0U, line); return; }
        *cmd++ = 0;
        char *bang = strchr(prefix, '!');
        if (bang) *bang = 0;
        nick = prefix;
    }
    char *params = strchr(cmd, ' ');
    if (params) *params++ = 0;
    else params = (char *)"";

    if (strcmp(cmd, "001") == 0) {
        g_registered = true;
        log_line_col(0xFF9AE6B4U, "Server registration complete.");
        if (g_channel[0]) join_channel(g_channel);
        return;
    }
    if (strcmp(cmd, "PRIVMSG") == 0 || strcmp(cmd, "NOTICE") == 0) {
        char *target = params;
        char *sep = strchr(params, ' ');
        if (sep) {
            *sep++ = 0;
            char *text = (*sep == ':') ? sep + 1 : sep;
            if (strcmp(cmd, "NOTICE") == 0) {
                log_printf(0xFFF6E05EU, "-%s- %s", nick ? nick : "server", text);
            } else if (strncmp(text, "\001ACTION ", 8) == 0) {
                text += 8;
                char *end = strchr(text, '\001');
                if (end) *end = 0;
                log_printf(0xFFB794F4U, "* %s %s", nick ? nick : "?", text);
            } else {
                log_printf(0xFFFFFFFFU, "<%s:%s> %s", nick ? nick : "?", target, text);
            }
            return;
        }
    }
    if (strcmp(cmd, "JOIN") == 0) {
        log_printf(0xFF9AE6B4U, "--> %s joined %s", nick ? nick : "?", params[0] == ':' ? params + 1 : params);
        return;
    }
    if (prefix) log_printf(0xFFA0AEC0U, "%s %s %s", nick ? nick : prefix, cmd, params);
    else log_printf(0xFFA0AEC0U, "%s %s", cmd, params);
}

static void receive_bytes(const char *data, int len) {
    while (len > 0) {
        int copy = INBUF_SIZE - 1 - g_inbuf_used;
        if (copy > len) copy = len;
        memcpy(g_inbuf + g_inbuf_used, data, (size_t)copy);
        g_inbuf_used += copy;
        data += copy;
        len -= copy;
        g_inbuf[g_inbuf_used] = 0;
        for (;;) {
            char *nl = strchr(g_inbuf, '\n');
            if (!nl) break;
            *nl = 0;
            if (nl > g_inbuf && nl[-1] == '\r') nl[-1] = 0;
            process_irc_line(g_inbuf);
            int used = (int)(nl - g_inbuf) + 1;
            g_inbuf_used -= used;
            memmove(g_inbuf, g_inbuf + used, (size_t)g_inbuf_used + 1);
        }
        if (g_inbuf_used >= INBUF_SIZE - 1) {
            log_line_col(0xFFFC8181U, "Overlong IRC line discarded.");
            g_inbuf_used = 0;
        }
    }
}

static void net_receive(void) {
    char buf[1536];
    if (!g_connected) return;
    for (int rounds = 0; rounds < 8 && g_connected; rounds++) {
        int n = 0;
        if (g_use_tls && g_tls_inited) {
            n = mbedtls_ssl_read(&g_ssl, (unsigned char *)buf, sizeof(buf));
            if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE) break;
        } else {
            ssize_t r = recv(g_sock, buf, sizeof(buf), 0);
            if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
            n = (int)r;
        }
        if (n > 0) { receive_bytes(buf, n); continue; }
        log_line_col(0xFFF6E05EU, "Server closed the connection.");
        close_connection();
        break;
    }
}

static void send_user_input(const char *txt) {
    if (!txt || !txt[0]) return;
    if (txt[0] == '/') {
        if (strncasecmp(txt, "/join ", 6) == 0) { join_channel(txt + 6); net_flush(); }
        else if (strncasecmp(txt, "/part", 5) == 0) { net_queuef("PART %s", g_channel); net_flush(); }
        else if (strncasecmp(txt, "/nick ", 6) == 0) {
            snprintf(g_nick, sizeof(g_nick), "%s", txt + 6);
            net_queuef("NICK %s", g_nick); net_flush();
        } else if (strncasecmp(txt, "/me ", 4) == 0) {
            net_queuef("PRIVMSG %s :\001ACTION %s\001", g_channel, txt + 4);
            log_printf(0xFFB794F4U, "* %s %s", g_nick, txt + 4);
            net_flush();
        } else if (strncasecmp(txt, "/msg ", 5) == 0) {
            const char *sp = strchr(txt + 5, ' ');
            if (sp) {
                char tgt[64];
                size_t tl = (size_t)(sp - (txt + 5));
                if (tl >= sizeof(tgt)) tl = sizeof(tgt) - 1;
                memcpy(tgt, txt + 5, tl); tgt[tl] = 0;
                net_queuef("PRIVMSG %s :%s", tgt, sp + 1);
                log_printf(0xFF90CDF4U, "-> *%s* %s", tgt, sp + 1);
                net_flush();
            }
        } else if (strncasecmp(txt, "/quit", 5) == 0) {
            net_queuef("QUIT :AmigaWebIRC 1.1 (MC68060)");
            net_flush();
            close_connection();
        } else {
            net_queuef("%s", txt + 1);
            net_flush();
        }
        return;
    }
    if (!g_connected || !g_channel[0]) {
        log_line_col(0xFFF6E05EU, "Not connected/joined to a channel.");
        return;
    }
    net_queuef("PRIVMSG %s :%s", g_channel, txt);
    log_printf(0xFF9AE6B4U, "<%s:%s> %s", g_nick, g_channel, txt);
    net_flush();
}

static bool connect_server(void) {
    char pstr[16];
    snprintf(pstr, sizeof(pstr), "%u", g_port);
    log_printf(0xFF63B3EDU, "Connecting to %s:%u (%s)...", g_server, g_port, g_use_tls ? "mbedTLS" : "plain TCP");
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(g_server, pstr, &hints, &res) != 0 || !res) {
        log_line_col(0xFFFC8181U, "Host lookup failed.");
        return false;
    }
    g_sock = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        g_sock = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (g_sock < 0) continue;
        struct timeval tv = { 3, 0 };
        (void)setsockopt(g_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        (void)setsockopt(g_sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        if (connect(g_sock, ai->ai_addr, ai->ai_addrlen) == 0) break;
        close(g_sock); g_sock = -1;
    }
    freeaddrinfo(res);
    if (g_sock < 0) {
        log_line_col(0xFFFC8181U, "TCP connect failed.");
        return false;
    }

    if (g_use_tls) {
        mbedtls_ssl_init(&g_ssl);
        mbedtls_ssl_config_init(&g_conf);
        mbedtls_x509_crt_init(&g_cacert);
        mbedtls_ctr_drbg_init(&g_ctr_drbg);
        mbedtls_entropy_init(&g_entropy);
        g_tls_inited = true;
        const char *pers = "amigawebirc";
        if (mbedtls_ctr_drbg_seed(&g_ctr_drbg, mbedtls_entropy_func, &g_entropy,
                                  (const unsigned char *)pers, strlen(pers)) != 0 ||
            mbedtls_ssl_config_defaults(&g_conf, MBEDTLS_SSL_IS_CLIENT,
                                        MBEDTLS_SSL_TRANSPORT_STREAM,
                                        MBEDTLS_SSL_PRESET_DEFAULT) != 0) {
            log_line_col(0xFFFC8181U, "TLS config init failed.");
            close_connection();
            return false;
        }
        if (g_insecure) {
            mbedtls_ssl_conf_authmode(&g_conf, MBEDTLS_SSL_VERIFY_NONE);
        } else {
            mbedtls_x509_crt_parse_file(&g_cacert, "/etc/ssl/certs/ca-certificates.crt");
            mbedtls_ssl_conf_ca_chain(&g_conf, &g_cacert, NULL);
            mbedtls_ssl_conf_authmode(&g_conf, MBEDTLS_SSL_VERIFY_REQUIRED);
        }
        mbedtls_ssl_conf_rng(&g_conf, mbedtls_ctr_drbg_random, &g_ctr_drbg);
        if (mbedtls_ssl_setup(&g_ssl, &g_conf) != 0 ||
            mbedtls_ssl_set_hostname(&g_ssl, g_server) != 0) {
            log_line_col(0xFFFC8181U, "TLS setup failed.");
            close_connection();
            return false;
        }
        mbedtls_ssl_set_bio(&g_ssl, &g_sock, mbed_bio_send, mbed_bio_recv, NULL);
        int hr;
        while ((hr = mbedtls_ssl_handshake(&g_ssl)) != 0) {
            if (hr != MBEDTLS_ERR_SSL_WANT_READ && hr != MBEDTLS_ERR_SSL_WANT_WRITE) {
                log_printf(0xFFFC8181U, "TLS handshake failed (-0x%x).", (unsigned)(-hr));
                close_connection();
                return false;
            }
        }
        log_line_col(0xFF9AE6B4U, "TLS handshake established.");
    }

    int fl = fcntl(g_sock, F_GETFL, 0);
    if (fl >= 0) fcntl(g_sock, F_SETFL, fl | O_NONBLOCK);
    g_connected = true;
    net_queuef("NICK %s", g_nick);
    net_queuef("USER %s 0 * :AmigaOS68k AmigaWebIRC", g_nick);
    net_flush();
    return true;
}

static void parse_irc_uri(const char *uri) {
    bool is_tls = (strncasecmp(uri, "ircs://", 7) == 0);
    if (!is_tls && strncasecmp(uri, "irc://", 6) != 0) return;
    g_use_tls = is_tls;
    g_port = is_tls ? 6697 : 6667;
    const char *p = uri + (is_tls ? 7 : 6);
    const char *slash = strchr(p, '/');
    const char *frag = strchr(p, '#');
    const char *hend = slash ? slash : (frag ? frag : p + strlen(p));
    const char *col = (const char *)memchr(p, ':', (size_t)(hend - p));
    if (col) {
        size_t hl = (size_t)(col - p);
        if (hl >= sizeof(g_server)) hl = sizeof(g_server) - 1;
        memcpy(g_server, p, hl); g_server[hl] = 0;
        unsigned pv = (unsigned)strtoul(col + 1, NULL, 10);
        if (pv >= 1 && pv <= 65535) g_port = pv;
    } else {
        size_t hl = (size_t)(hend - p);
        if (hl >= sizeof(g_server)) hl = sizeof(g_server) - 1;
        memcpy(g_server, p, hl); g_server[hl] = 0;
    }
    if (frag && frag[1]) snprintf(g_channel, sizeof(g_channel), "#%s", frag + 1);
    else if (slash && slash[1]) snprintf(g_channel, sizeof(g_channel), "%s", slash + 1);
    normalize_channel(g_channel, sizeof(g_channel));
}

static void draw_str(uint32_t *fb, int fw, int fh, int x, int y, const char *s, uint32_t fg) {
    if (!s || x >= fw) return;
    int r0 = y < 0 ? -y : 0;
    int r1 = y + 16 > fh ? fh - y : 16;
    if (r0 >= r1) return;
    for (int i = 0; s[i]; i++) {
        int gx = x + i * 8;
        if (gx + 8 > fw) break;
        if (gx < 0) continue;
        unsigned char ch = (unsigned char)s[i];
        if (ch < 32 || ch > 126) ch = ' ';
        const uint8_t *g = g_bp_ascii_8x16[ch - 32];
        for (int r = r0; r < r1; r++) {
            uint8_t bits = g[r];
            if (!bits) continue;
            uint32_t *row = fb + (size_t)(y + r) * (size_t)fw + (size_t)gx;
            for (int c = 0; c < 8; c++) {
                if (bits & (0x80U >> c)) row[c] = fg;
            }
        }
    }
}

static void fill_rect(uint32_t *fb, int fw, int fh, int x, int y, int w, int h, uint32_t col) {
    for (int j = y; j < y + h && j < fh; j++) {
        if (j < 0) continue;
        for (int i = x; i < x + w && i < fw; i++) {
            if (i >= 0) fb[j * fw + i] = col;
        }
    }
}

static void render_gui(uint32_t *fb, int W, int H) {
    fill_rect(fb, W, H, 0, 0, W, H, 0xFF0E1520U);
    fill_rect(fb, W, H, 0, 0, W, 28, 0xFF1E3A5FU);
    char hdr[320];
    snprintf(hdr, sizeof(hdr), "AmigaWebIRC 1.1 | %s:%u (%s) | Nick: %s | Chan: %s | %s",
             g_server, g_port, g_use_tls ? "TLS" : "TCP", g_nick, g_channel,
             g_connected ? "CONNECTED" : "OFFLINE");
    draw_str(fb, W, H, 8, 6, hdr, 0xFFFFFFFFU);

    int log_y0 = 32, log_y1 = H - 36;
    int vis = (log_y1 - log_y0) / 16;
    if (vis > g_line_count) vis = g_line_count;
    int first = g_line_count - vis;
    for (int i = 0; i < vis; i++) {
        int idx = (g_line_start + first + i) % MAX_LINES;
        draw_str(fb, W, H, 10, log_y0 + i * 16, g_lines[idx], g_line_colors[idx] ? g_line_colors[idx] : 0xFFE2E8F0U);
    }

    fill_rect(fb, W, H, 0, H - 32, W, 32, 0xFF1A2230U);
    fill_rect(fb, W, H, 8, H - 26, W - 16, 20, 0xFF0B1018U);
    char prompt[INPUT_SIZE + 8];
    snprintf(prompt, sizeof(prompt), "> %s_", g_input);
    draw_str(fb, W, H, 12, H - 24, prompt, 0xFF9AE6B4U);
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_sig);

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0) { puts(APP_NAME " (MC68060, mbedTLS 3.6.2)"); return 0; }
        else if (strcmp(argv[i], "--server") == 0 && i + 1 < argc) snprintf(g_server, sizeof(g_server), "%s", argv[++i]);
        else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) g_port = (unsigned)strtoul(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--nick") == 0 && i + 1 < argc) snprintf(g_nick, sizeof(g_nick), "%s", argv[++i]);
        else if (strcmp(argv[i], "--channel") == 0 && i + 1 < argc) snprintf(g_channel, sizeof(g_channel), "%s", argv[++i]);
        else if (strcmp(argv[i], "--send") == 0 && i + 1 < argc) snprintf(g_send_after, sizeof(g_send_after), "%s", argv[++i]);
        else if (strcmp(argv[i], "--tls") == 0) g_use_tls = true;
        else if (strcmp(argv[i], "--no-tls") == 0) g_use_tls = false;
        else if (strcmp(argv[i], "--insecure") == 0) g_insecure = true;
        else if (strcmp(argv[i], "--cli") == 0) g_cli_only = true;
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) g_hold_ms = atoi(argv[++i]);
        else if (strncasecmp(argv[i], "irc://", 6) == 0 || strncasecmp(argv[i], "ircs://", 7) == 0) parse_irc_uri(argv[i]);
    }
    normalize_channel(g_channel, sizeof(g_channel));
    log_line_col(0xFF63B3EDU, APP_NAME " ready (AmigaOS68k MC68060).");

    int win = -1;
    uint32_t *fb = NULL;
    const int W = 760, H = 480;
    if (!g_cli_only) {
        win = amiga_wb_win_open(APP_NAME, W, H, 0);
        if (win < 0) {
            fprintf(stderr, "[AMIGAWEBIRC-ERR] amiga_wb_win_open failed (%d)\n", win);
            fflush(stderr);
        } else {
            fb = (uint32_t *)calloc((size_t)(W * H), 4);
            {
                amiga_wb_menu_spec_t ms;
                memset(&ms, 0, sizeof(ms));
                ms.attach_to_win = 1;
                ms.menu_count = 1;
                strcpy(ms.menu_titles[0], "Project");
                ms.items[0].menu_idx = 0; strcpy(ms.items[0].label, "Print..."); ms.items[0].shortcut = 'P';
                ms.items[1].menu_idx = 0; strcpy(ms.items[1].label, "Quit");     ms.items[1].shortcut = 'Q';
                ms.item_count = 2;
                (void)amiga_wb_win_chrome(win, 0, &ms, 1);
            }
            if (fb) {
                log_printf(0xFFF6E05EU, "Connecting to %s:%u in background...", g_server, g_port);
                render_gui(fb, W, H);
                amiga_wb_win_blit(win, fb, W, H);
            }
        }
    }

    uint32_t t0 = now_ms();
    bool printed_ready = false;
    bool tried_connect = false;
#ifdef __AMIGAOS68K_POSIX__
    char rx_port_name[32]; rx_port_name[0] = '\0';
    int rx_port = amiga_rexx_port_open("AMIGAWEBIRC", rx_port_name, sizeof(rx_port_name));
    if (rx_port >= 0) { printf("[AMIGAWEBIRC-AREXX] port='%s'\n", rx_port_name); fflush(stdout); }
#endif
    while (!g_stop) {
        if (!tried_connect && (win < 0 || printed_ready || g_cli_only)) {
            tried_connect = true;
            (void)connect_server();
            g_dirty = true;
        }
#ifdef __AMIGAOS68K_POSIX__
        if (rx_port >= 0) {
            char rx_cmd[256];
            int mid = amiga_rexx_port_poll(rx_port, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                char verb[32]; size_t vi = 0; const char *rp = rx_cmd;
                while (*rp == ' ' || *rp == '\t') rp++;
                while (*rp && *rp != ' ' && *rp != '\t' && vi + 1 < sizeof(verb)) verb[vi++] = (*rp >= 'a' && *rp <= 'z') ? (char)(*rp - 32) : *rp, rp++;
                verb[vi] = '\0';
                while (*rp == ' ' || *rp == '\t') rp++;
                char rres[256]; rres[0] = '\0'; int rrc = 0;
                if (strcmp(verb, "STATUS") == 0) {
                    snprintf(rres, sizeof(rres), "CONNECTED=%d JOINED=%d SERVER=%s CHAN=%s NICK=%s",
                             g_connected ? 1 : 0, g_joined ? 1 : 0, g_server, g_channel, g_nick);
                } else if (strcmp(verb, "SERVER") == 0) snprintf(rres, sizeof(rres), "%s:%u", g_server, g_port);
                else if (strcmp(verb, "CHANNEL") == 0) snprintf(rres, sizeof(rres), "%s", g_channel);
                else if (strcmp(verb, "NICK") == 0) snprintf(rres, sizeof(rres), "%s", g_nick);
                else if (strcmp(verb, "SEND") == 0 && rp[0]) {
                    send_user_input(rp); g_dirty = true;
                    snprintf(rres, sizeof(rres), "OK");
                } else if (strcmp(verb, "JOIN") == 0 && rp[0]) {
                    char jb[128]; snprintf(jb, sizeof(jb), "/join %s", rp);
                    send_user_input(jb); g_dirty = true;
                    snprintf(rres, sizeof(rres), "OK %s", rp);
                } else if (strcmp(verb, "VERSION") == 0) snprintf(rres, sizeof(rres), "AmigaWebIRC 1.1");
                else if (strcmp(verb, "QUIT") == 0) { g_stop = 1; snprintf(rres, sizeof(rres), "OK"); }
                else if (strcmp(verb, "HELP") == 0) snprintf(rres, sizeof(rres), "STATUS SERVER CHANNEL NICK SEND JOIN VERSION QUIT HELP");
                else { snprintf(rres, sizeof(rres), "ERR unknown command: %s", verb); rrc = 10; }
                amiga_rexx_port_reply(rx_port, mid, rrc, rres);
            }
        }
#endif
        if (g_connected) {
            net_receive();
            net_flush();
            if (g_joined && g_send_after[0] && !g_sent_initial) {
                send_user_input(g_send_after);
                g_sent_initial = true;
            }
        }
        if (win >= 0 && fb && g_dirty) {
            render_gui(fb, W, H);
            amiga_wb_win_blit(win, fb, W, H);
            g_dirty = false;
            if (!printed_ready) {
                printed_ready = true;
                printf("[AMIGAWEBIRC-READY] server='%s' port=%u chan='%s' tls=%d\n",
                       g_server, g_port, g_channel, g_use_tls ? 1 : 0);
                fflush(stdout);
                t0 = now_ms();
            }
        }
        if (win >= 0) {
            amiga_wb_event_t ev;
            if (amiga_wb_win_poll_event(win, &ev, 10) > 0) {
                if (ev.type == AMIGA_WB_EV_CLOSE) break;
                else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                    int mn = (int)(ev.code & 0x1FU), it = (int)((ev.code >> 5) & 0x3FU);
                    if (mn == 0 && it == 0) (void)amiga_wb_print_window(win, "AmigaWebIRC Log", 0, 0);
                    else if (mn == 0 && it == 1) break;
                } else if (ev.type == AMIGA_WB_EV_KEY) {
                    if (ev.code == 16 || ((ev.qual & 0x08U) && (ev.code == 'p' || ev.code == 'P'))) {
                        (void)amiga_wb_print_window(win, "AmigaWebIRC Log", 0, 0);
                        continue;
                    }
                    size_t il = strlen(g_input);
                    if (ev.code == '\r' || ev.code == '\n') {
                        send_user_input(g_input);
                        g_input[0] = 0;
                        g_dirty = true;
                    } else if (ev.code == 8 || ev.code == 127) {
                        if (il > 0) g_input[il - 1] = 0;
                        g_dirty = true;
                    } else if (ev.code >= 32 && ev.code < 127 && il + 1 < sizeof(g_input)) {
                        g_input[il] = (char)ev.code;
                        g_input[il + 1] = 0;
                        g_dirty = true;
                    }
                }
            }
        } else {
            struct timespec ts = { 0, 40000000L };
            nanosleep(&ts, NULL);
        }
        if ((win < 0 || printed_ready) && g_hold_ms > 0 && (int)(now_ms() - t0) >= g_hold_ms) break;
    }

    if (g_connected) {
        net_queuef("QUIT :AmigaWebIRC 1.1");
        net_flush();
    }
    close_connection();
#ifdef __AMIGAOS68K_POSIX__
    if (rx_port >= 0) amiga_rexx_port_close(rx_port);
#endif
    if (win >= 0) amiga_wb_win_close(win);
    free(fb);
    return 0;
}
