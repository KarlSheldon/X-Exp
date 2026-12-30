/* AmiTelnet 1.1.0 — POSIX MC68060 Telnet client with native Workbench ARGB GUI & CLI modes.
 * Protocol state machine in telnet.c / telnet.h is retained verbatim from AmigaWork/AmiTelnet. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "telnet.h"
#include "amigaos68k/amiga_lvo.h"
#include "bp_font_cp437.h"

#define AMI_TELNET_VERSION "1.1.0-amigaos68k"
#define NETWORK_BUFFER_SIZE 4096
#define INPUT_BUFFER_SIZE 512

#define TN_COLS 90
#define TN_ROWS 30
#define TN_CW 8
#define TN_CH 16
#define TN_W (TN_COLS * TN_CW) /* 720 */
#define TN_H (TN_ROWS * TN_CH) /* 480 */

#define TERM_COLS 86
#define TERM_ROWS 21

typedef struct {
    int sock;
    int failed;
} client_context;

typedef struct {
    uint32_t fb[TN_W * TN_H];
    char host[192];
    char port_str[12];
    char input[256];
    char term[TERM_ROWS][TERM_COLS + 1];
    int term_row;
    int term_col;
    int focus; /* 0=input, 1=host, 2=port */
    int fd;
    int force_echo;
    bool connected;
    bool running;
    bool dirty;
    char status[128];
    tn_state tn;
    client_context ctx;
} tn_gui_t;

static volatile sig_atomic_t g_stop = 0;
static void on_sigint(int s) { (void)s; g_stop = 1; }

static uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static void usage(FILE *stream) {
    fprintf(stream,
            "Usage: AmiTelnet [--gui|--cli] [-p port] [-e] [--send CMD] [--timeout MS] [telnet://]host[:port]\n"
            "  --gui         open native Workbench graphical terminal (default when no --send/--timeout)\n"
            "  --cli         run headless/shell CLI client\n"
            "  -p port       TCP port (default: 23)\n"
            "  -e            always echo typed input locally\n"
            "  --send CMD    send initial line after connecting (implies CLI)\n"
            "  --timeout MS  auto-exit after MS milliseconds (0 = wait)\n"
            "  --hold-ms MS  GUI auto-exit hold timer\n"
            "  --help        show this help\n"
            "  --version     show version\n");
}

static int display_sink(const unsigned char *data, size_t length, void *context) {
    client_context *c = (client_context *)context;
    if (length == 0) return 0;
    size_t w = fwrite(data, 1, length, stdout);
    fflush(stdout);
    if (w != length) { c->failed = 1; return -1; }
    return 0;
}

static int send_all(client_context *c, const unsigned char *data, size_t length) {
    size_t off = 0;
    while (off < length) {
        ssize_t n = send(c->sock, data + off, length - off, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) continue;
            c->failed = 1;
            return -1;
        }
        if (n == 0) { c->failed = 1; return -1; }
        off += (size_t)n;
    }
    return 0;
}

static int reply_sink(const unsigned char *data, size_t length, void *context) {
    return send_all((client_context *)context, data, length);
}

static int connect_tcp(const char *host, unsigned short port) {
    char pstr[16];
    snprintf(pstr, sizeof(pstr), "%u", (unsigned)port);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, pstr, &hints, &res) != 0 || !res) return -1;
    int fd = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

static int parse_telnet_uri(const char *arg, char *host, size_t hcap, unsigned long *port) {
    if (strncasecmp(arg, "telnet://", 9) != 0) return 0;
    const char *p = arg + 9;
    const char *end = p;
    while (*end && *end != '/' && *end != ':') end++;
    size_t hl = (size_t)(end - p);
    if (hl == 0 || hl >= hcap) return 0;
    memcpy(host, p, hl);
    host[hl] = 0;
    if (*end == ':') {
        unsigned long pv = strtoul(end + 1, NULL, 10);
        if (pv >= 1 && pv <= 65535) *port = pv;
    }
    return 1;
}

/* ==================== Workbench ARGB GUI Renderer ==================== */
static void g_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > TN_W) w = TN_W - x;
    if (y + h > TN_H) h = TN_H - y;
    for (int j = y; j < y + h; j++) {
        uint32_t *row = fb + j * TN_W;
        for (int i = x; i < x + w; i++) row[i] = col;
    }
}

static void g_border(uint32_t *fb, int x, int y, int w, int h, uint32_t col) {
    g_rect(fb, x, y, w, 1, col);
    g_rect(fb, x, y + h - 1, w, 1, col);
    g_rect(fb, x, y, 1, h, col);
    g_rect(fb, x + w - 1, y, 1, h, col);
}

static void g_text(uint32_t *fb, int x, int y, const char *s, uint32_t fg, uint32_t bg, int max_chars) {
    int i = 0;
    while (s && s[i] && (max_chars <= 0 || i < max_chars)) {
        uint8_t rows[16];
        bp_glyph_rows((uint8_t)s[i], rows);
        int px = x + i * TN_CW;
        if (px + TN_CW > TN_W) break;
        for (int r = 0; r < 16; r++) {
            uint8_t b = rows[r];
            uint32_t *dst = fb + (y + r) * TN_W + px;
            for (int c = 0; c < 8; c++) {
                if (b & (0x80U >> c)) dst[c] = fg;
                else if (bg != 0) dst[c] = bg;
            }
        }
        i++;
    }
}

static void gui_term_scroll(tn_gui_t *g) {
    for (int r = 0; r < TERM_ROWS - 1; r++) memcpy(g->term[r], g->term[r + 1], TERM_COLS + 1);
    memset(g->term[TERM_ROWS - 1], 0, TERM_COLS + 1);
    g->term_row = TERM_ROWS - 1;
    g->term_col = 0;
}

static void gui_term_putc(tn_gui_t *g, unsigned char ch) {
    if (ch == '\r') { g->term_col = 0; return; }
    if (ch == '\n') {
        if (g->term_row + 1 < TERM_ROWS) { g->term_row++; g->term_col = 0; }
        else gui_term_scroll(g);
        return;
    }
    if (ch == '\b' || ch == 127) {
        if (g->term_col > 0) g->term[g->term_row][--g->term_col] = 0;
        return;
    }
    if (ch < 32) return;
    if (g->term_col >= TERM_COLS) {
        if (g->term_row + 1 < TERM_ROWS) { g->term_row++; g->term_col = 0; }
        else gui_term_scroll(g);
    }
    g->term[g->term_row][g->term_col++] = (char)ch;
    g->term[g->term_row][g->term_col] = 0;
}

static void gui_term_puts(tn_gui_t *g, const char *s) {
    while (s && *s) gui_term_putc(g, (unsigned char)*s++);
    g->dirty = true;
}

static tn_gui_t *g_active_gui = NULL;
static int gui_display_sink(const unsigned char *data, size_t len, void *ctx) {
    (void)ctx;
    if (!g_active_gui) return 0;
    for (size_t i = 0; i < len; i++) gui_term_putc(g_active_gui, data[i]);
    g_active_gui->dirty = true;
    return 0;
}

static void gui_disconnect(tn_gui_t *g) {
    if (g->fd >= 0) { close(g->fd); g->fd = -1; }
    g->connected = false;
    snprintf(g->status, sizeof(g->status), "Disconnected");
    gui_term_puts(g, "\n[Disconnected]\n");
    g->dirty = true;
}

static void gui_connect(tn_gui_t *g) {
    if (g->fd >= 0) gui_disconnect(g);
    if (!g->host[0]) {
        snprintf(g->status, sizeof(g->status), "Enter a host name or IP address.");
        g->dirty = true;
        return;
    }
    unsigned long p = strtoul(g->port_str[0] ? g->port_str : "23", NULL, 10);
    if (p == 0 || p > 65535) p = 23;
    snprintf(g->status, sizeof(g->status), "Connecting to %s:%lu ...", g->host, p);
    g->dirty = true;
    int fd = connect_tcp(g->host, (unsigned short)p);
    if (fd < 0) {
        snprintf(g->status, sizeof(g->status), "Failed to connect to %s:%lu", g->host, p);
        gui_term_puts(g, "[Connect failed]\n");
        return;
    }
    g->fd = fd;
    g->ctx.sock = fd;
    g->ctx.failed = 0;
    tn_init(&g->tn, TERM_COLS, TERM_ROWS);
    g->connected = true;
    snprintf(g->status, sizeof(g->status), "Connected: telnet://%s:%lu", g->host, p);
    gui_term_puts(g, "[Connected!]\n");
    g->focus = 0;
    g->dirty = true;
}

static void gui_send_line(tn_gui_t *g) {
    if (!g->connected || g->fd < 0) { gui_connect(g); return; }
    size_t l = strlen(g->input);
    char line[300];
    snprintf(line, sizeof(line), "%s\r\n", g->input);
    unsigned char enc[640];
    size_t el = tn_encode_input((const unsigned char *)line, l + 2, enc, sizeof(enc));
    if (g->force_echo || !g->tn.remote_echo) {
        gui_term_puts(g, g->input);
        gui_term_putc(g, '\n');
    }
    if (el > 0 && send_all(&g->ctx, enc, el) != 0) gui_disconnect(g);
    g->input[0] = 0;
    g->dirty = true;
}

static void gui_render(tn_gui_t *g) {
    uint32_t *fb = g->fb;
    g_rect(fb, 0, 0, TN_W, TN_H, 0xFF1A2230U);
    /* Top Connect Toolbar */
    g_rect(fb, 0, 0, TN_W, 44, 0xFF253145U);
    g_rect(fb, 0, 44, TN_W, 1, 0xFF4A5568U);
    g_text(fb, 10, 14, "Host:", 0xFFE2E8F0U, 0, 5);
    g_rect(fb, 54, 10, 236, 24, 0xFF0F172AU);
    g_border(fb, 54, 10, 236, 24, g->focus == 1 ? 0xFF63B3EDU : 0xFF4A5568U);
    g_text(fb, 60, 14, g->host, 0xFFFFFFFFU, 0, 28);

    g_text(fb, 300, 14, "Port:", 0xFFE2E8F0U, 0, 5);
    g_rect(fb, 344, 10, 62, 24, 0xFF0F172AU);
    g_border(fb, 344, 10, 62, 24, g->focus == 2 ? 0xFF63B3EDU : 0xFF4A5568U);
    g_text(fb, 350, 14, g->port_str, 0xFFFFFFFFU, 0, 6);

    g_rect(fb, 418, 10, 86, 24, g->connected ? 0xFF2F855AU : 0xFF2B6CB0U);
    g_border(fb, 418, 10, 86, 24, 0xFF90CDF4U);
    g_text(fb, 434, 14, "Connect", 0xFFFFFFFFU, 0, 8);

    g_rect(fb, 512, 10, 96, 24, 0xFF4A5568U);
    g_border(fb, 512, 10, 96, 24, 0xFF718096U);
    g_text(fb, 520, 14, "Disconnect", 0xFFFFFFFFU, 0, 10);

    g_rect(fb, 616, 10, 92, 24, g->force_echo ? 0xFF2B6CB0U : 0xFF334155U);
    g_border(fb, 616, 10, 92, 24, 0xFF718096U);
    g_text(fb, 624, 14, g->force_echo ? "Echo: ON " : "Echo: OFF", 0xFFFFFFFFU, 0, 9);

    /* Terminal Canvas */
    g_rect(fb, 10, 54, TN_W - 20, 356, 0xFF0B1218U);
    g_border(fb, 10, 54, TN_W - 20, 356, 0xFF334155U);
    for (int r = 0; r < TERM_ROWS; r++) {
        uint32_t fg = (strncmp(g->term[r], "[", 1) == 0) ? 0xFF63B3EDU : 0xFF9AE6B4U;
        g_text(fb, 16, 62 + r * 16, g->term[r], fg, 0, TERM_COLS);
    }
    /* Caret */
    if (g->term_row >= 0 && g->term_row < TERM_ROWS && g->term_col < TERM_COLS) {
        g_rect(fb, 16 + g->term_col * TN_CW, 62 + g->term_row * 16 + 13, 8, 2, 0xFF9AE6B4U);
    }

    /* Command Input Bar */
    g_rect(fb, 10, 420, 614, 28, 0xFF0F172AU);
    g_border(fb, 10, 420, 614, 28, g->focus == 0 ? 0xFF63B3EDU : 0xFF4A5568U);
    g_text(fb, 16, 426, ">", 0xFF63B3EDU, 0, 1);
    g_text(fb, 28, 426, g->input, 0xFFFFFFFFU, 0, 72);

    g_rect(fb, 634, 420, 76, 28, 0xFF2B6CB0U);
    g_border(fb, 634, 420, 76, 28, 0xFF90CDF4U);
    g_text(fb, 656, 426, "Send", 0xFFFFFFFFU, 0, 4);

    /* Status Bar */
    g_rect(fb, 0, 456, TN_W, 24, 0xFF111827U);
    g_text(fb, 10, 460, g->status, 0xFF90CDF4U, 0, 64);
    g_text(fb, TN_W - 144, 460, "AmiTelnet 1.1 GUI", 0xFFA0AEC0U, 0, 17);
}

static int run_gui(const char *init_host, unsigned long init_port, int force_echo, int hold_ms) {
    tn_gui_t *g = (tn_gui_t *)calloc(1, sizeof(tn_gui_t));
    if (!g) return 1;
    g->fd = -1;
    g->force_echo = force_echo;
    g->running = true;
    g->dirty = true;
    snprintf(g->host, sizeof(g->host), "%s", init_host && init_host[0] ? init_host : "bbs.example.org");
    snprintf(g->port_str, sizeof(g->port_str), "%lu", init_port ? init_port : 23UL);
    snprintf(g->status, sizeof(g->status), "Ready. Click Connect or press Enter in Host/Port.");
    gui_term_puts(g, "=== AmiTelnet 1.1 Graphical Terminal (MC68060) ===\n");
    gui_term_puts(g, "Supports Telnet IAC negotiation, NAWS 86x21, ANSI & local echo.\n");
    gui_term_puts(g, "Tip: Click Host / Port to edit, then click Connect.\n\n");

    int win = amiga_wb_win_open("AmiTelnet 1.1 (MC68060)", TN_W, TN_H, 0);
    if (win < 0) {
        fprintf(stderr, "AmiTelnet: Workbench GUI unavailable (%d)\n", win);
        free(g);
        return 1;
    }
    g_active_gui = g;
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
    if (init_host && init_host[0]) gui_connect(g);

    uint32_t t0 = now_ms();
    bool printed = false;
#ifdef __AMIGAOS68K_POSIX__
    char rx_port_name[32]; rx_port_name[0] = '\0';
    int rx_port = amiga_rexx_port_open("AMITELNET", rx_port_name, sizeof(rx_port_name));
    if (rx_port >= 0) { printf("[AMITELNET-AREXX] port='%s'\n", rx_port_name); fflush(stdout); }
#endif
    while (g->running && !g_stop) {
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
                if (strcmp(verb, "STATUS") == 0) snprintf(rres, sizeof(rres), "%s %s:%s", g->connected ? "CONNECTED" : "DISCONNECTED", g->host, g->port_str);
                else if (strcmp(verb, "HOST") == 0) {
                    if (rp[0]) { strncpy(g->host, rp, sizeof(g->host) - 1); g->host[sizeof(g->host) - 1] = 0; g->dirty = true; }
                    snprintf(rres, sizeof(rres), "%s", g->host);
                } else if (strcmp(verb, "PORT") == 0) {
                    if (rp[0]) { strncpy(g->port_str, rp, sizeof(g->port_str) - 1); g->port_str[sizeof(g->port_str) - 1] = 0; g->dirty = true; }
                    snprintf(rres, sizeof(rres), "%s", g->port_str);
                } else if (strcmp(verb, "CONNECT") == 0) {
                    gui_connect(g); g->dirty = true;
                    snprintf(rres, sizeof(rres), "%s", g->connected ? "OK" : "ERR");
                    if (!g->connected) rrc = 10;
                } else if (strcmp(verb, "DISCONNECT") == 0) {
                    gui_disconnect(g); g->dirty = true;
                    snprintf(rres, sizeof(rres), "OK");
                } else if (strcmp(verb, "SEND") == 0 && rp[0]) {
                    strncpy(g->input, rp, sizeof(g->input) - 1); g->input[sizeof(g->input) - 1] = 0;
                    gui_send_line(g); g->dirty = true;
                    snprintf(rres, sizeof(rres), "OK");
                } else if (strcmp(verb, "ECHO") == 0) {
                    g->force_echo = !g->force_echo; g->dirty = true;
                    snprintf(rres, sizeof(rres), "%s", g->force_echo ? "ON" : "OFF");
                } else if (strcmp(verb, "VERSION") == 0) snprintf(rres, sizeof(rres), "AmiTelnet 1.1");
                else if (strcmp(verb, "QUIT") == 0) { g->running = false; snprintf(rres, sizeof(rres), "OK"); }
                else if (strcmp(verb, "HELP") == 0) snprintf(rres, sizeof(rres), "STATUS HOST PORT CONNECT DISCONNECT SEND ECHO VERSION QUIT HELP");
                else { snprintf(rres, sizeof(rres), "ERR unknown command: %s", verb); rrc = 10; }
                amiga_rexx_port_reply(rx_port, mid, rrc, rres);
            }
        }
#endif
        if (g->connected && g->fd >= 0) {
            struct pollfd pfd = { g->fd, POLLIN, 0 };
            if (poll(&pfd, 1, 0) > 0 && (pfd.revents & (POLLIN | POLLHUP | POLLERR))) {
                unsigned char nb[NETWORK_BUFFER_SIZE];
                ssize_t r = recv(g->fd, nb, sizeof(nb), 0);
                if (r <= 0) gui_disconnect(g);
                else tn_receive(&g->tn, nb, (size_t)r, gui_display_sink, reply_sink, &g->ctx);
            }
        }
        if (g->dirty) {
            gui_render(g);
            amiga_wb_win_blit(win, g->fb, TN_W, TN_H);
            g->dirty = false;
            if (!printed) {
                printed = true;
                printf("[AMITELNET-GUI-READY] host='%s' port=%s connected=%d\n",
                       g->host, g->port_str, g->connected ? 1 : 0);
                fflush(stdout);
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 10) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) g->running = false;
            else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                int x = ev.x, y = ev.y;
                if (y >= 10 && y <= 34) {
                    if (x >= 54 && x <= 290) g->focus = 1;
                    else if (x >= 344 && x <= 406) g->focus = 2;
                    else if (x >= 418 && x <= 504) gui_connect(g);
                    else if (x >= 512 && x <= 608) gui_disconnect(g);
                    else if (x >= 616 && x <= 708) g->force_echo = !g->force_echo;
                } else if (y >= 420 && y <= 448) {
                    if (x >= 634) gui_send_line(g);
                    else g->focus = 0;
                }
                g->dirty = true;
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                int mn = (int)(ev.code & 0x1FU), it = (int)((ev.code >> 5) & 0x3FU);
                if (mn == 0 && it == 0) (void)amiga_wb_print_window(win, "AmiTelnet Session", 0, 0);
                else if (mn == 0 && it == 1) g->running = false;
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                if (ev.code == 16 || ((ev.qual & 0x08U) && (ev.code == 'p' || ev.code == 'P'))) {
                    (void)amiga_wb_print_window(win, "AmiTelnet Session", 0, 0);
                    continue;
                }
                char *dst = (g->focus == 1) ? g->host : ((g->focus == 2) ? g->port_str : g->input);
                size_t cap = (g->focus == 1) ? sizeof(g->host) : ((g->focus == 2) ? sizeof(g->port_str) : sizeof(g->input));
                size_t l = strlen(dst);
                if (ev.code == '\r' || ev.code == '\n') {
                    if (g->focus == 0) gui_send_line(g);
                    else gui_connect(g);
                } else if (ev.code == 8 || ev.code == 127) {
                    if (l > 0) dst[l - 1] = 0;
                } else if (ev.code == '\t') {
                    g->focus = (g->focus + 1) % 3;
                } else if (ev.code >= 32 && ev.code < 127 && l + 1 < cap) {
                    dst[l] = (char)ev.code;
                    dst[l + 1] = 0;
                }
                g->dirty = true;
            }
        }
        if (hold_ms > 0 && (int)(now_ms() - t0) >= hold_ms) g->running = false;
    }

    if (g->fd >= 0) close(g->fd);
#ifdef __AMIGAOS68K_POSIX__
    if (rx_port >= 0) amiga_rexx_port_close(rx_port);
#endif
    amiga_wb_win_close(win);
    g_active_gui = NULL;
    free(g);
    return 0;
}

int main(int argc, char **argv) {
    char host_buf[192] = "";
    unsigned long port = 23;
    int force_echo = 0;
    const char *send_cmd = NULL;
    unsigned long timeout_ms = 0;
    int hold_ms = 0;
    int mode_gui = -1; /* -1=auto, 0=cli, 1=gui */

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_sigint);

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0) {
            printf("AmiTelnet %s (MC68060, AmigaOS68k)\n", AMI_TELNET_VERSION);
            return 0;
        }
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(stdout);
            return 0;
        }
        if (strcmp(argv[i], "--gui") == 0) { mode_gui = 1; continue; }
        if (strcmp(argv[i], "--cli") == 0) { mode_gui = 0; continue; }
        if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) { hold_ms = atoi(argv[++i]); continue; }
        if (strcmp(argv[i], "-e") == 0) { force_echo = 1; continue; }
        if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            char *end = NULL;
            port = strtoul(argv[++i], &end, 10);
            if (!end || *end != '\0' || port == 0 || port > 65535) {
                fprintf(stderr, "AmiTelnet: invalid port '%s'\n", argv[i]);
                return 2;
            }
            continue;
        }
        if (strcmp(argv[i], "--send") == 0 && i + 1 < argc) { send_cmd = argv[++i]; mode_gui = 0; continue; }
        if (strcmp(argv[i], "--timeout") == 0 && i + 1 < argc) {
            timeout_ms = strtoul(argv[++i], NULL, 10);
            mode_gui = 0;
            continue;
        }
        if (argv[i][0] == '-') {
            fprintf(stderr, "AmiTelnet: unknown option '%s'\n", argv[i]);
            return 2;
        }
        if (!parse_telnet_uri(argv[i], host_buf, sizeof(host_buf), &port)) {
            const char *col = strchr(argv[i], ':');
            if (col && col != argv[i]) {
                size_t hl = (size_t)(col - argv[i]);
                if (hl >= sizeof(host_buf)) hl = sizeof(host_buf) - 1;
                memcpy(host_buf, argv[i], hl);
                host_buf[hl] = 0;
                unsigned long pv = strtoul(col + 1, NULL, 10);
                if (pv >= 1 && pv <= 65535) port = pv;
            } else {
                snprintf(host_buf, sizeof(host_buf), "%s", argv[i]);
            }
        }
    }

    if (mode_gui == 1 || (mode_gui == -1 && !send_cmd && timeout_ms == 0)) {
        return run_gui(host_buf, port, force_echo, hold_ms);
    }

    if (!host_buf[0]) {
        fprintf(stderr, "AmiTelnet: a host is required.\n");
        usage(stderr);
        return 2;
    }

    int fd = connect_tcp(host_buf, (unsigned short)port);
    if (fd < 0) {
        fprintf(stderr, "AmiTelnet: failed to connect to %s:%lu\n", host_buf, port);
        return 1;
    }

    client_context client = { fd, 0 };
    tn_state telnet;
    tn_init(&telnet, 80, 24);
    printf("AmiTelnet: connected to %s:%lu\n", host_buf, port);
    fflush(stdout);

    int sent_initial = 0;
    uint32_t t0 = now_ms();
    int use_stdin = isatty(STDIN_FILENO);
    unsigned char netbuf[NETWORK_BUFFER_SIZE];

    while (!g_stop && !client.failed) {
        if (send_cmd && !sent_initial && (now_ms() - t0 >= 250U)) {
            unsigned char enc[INPUT_BUFFER_SIZE * 2];
            size_t cl = strlen(send_cmd);
            if (cl > INPUT_BUFFER_SIZE - 2) cl = INPUT_BUFFER_SIZE - 2;
            char line[INPUT_BUFFER_SIZE];
            memcpy(line, send_cmd, cl);
            line[cl++] = '\r';
            size_t el = tn_encode_input((const unsigned char *)line, cl, enc, sizeof(enc));
            if (el > 0) send_all(&client, enc, el);
            sent_initial = 1;
        }
        struct pollfd pfds[2];
        nfds_t nfds = 1;
        pfds[0].fd = fd;
        pfds[0].events = POLLIN;
        if (use_stdin) {
            pfds[1].fd = STDIN_FILENO;
            pfds[1].events = POLLIN;
            nfds = 2;
        }
        int pr = poll(pfds, nfds, 100);
        if (pr > 0 && (pfds[0].revents & (POLLIN | POLLHUP | POLLERR))) {
            ssize_t r = recv(fd, netbuf, sizeof(netbuf), 0);
            if (r == 0) {
                printf("\nAmiTelnet: connection closed by remote host.\n");
                break;
            }
            if (r < 0) {
                if (errno != EINTR && errno != EAGAIN) {
                    fprintf(stderr, "AmiTelnet: recv error: %s\n", strerror(errno));
                    break;
                }
            } else {
                if (tn_receive(&telnet, netbuf, (size_t)r, display_sink, reply_sink, &client) != 0) break;
            }
        }
        if (use_stdin && pr > 0 && (pfds[1].revents & POLLIN)) {
            unsigned char in[INPUT_BUFFER_SIZE], enc[INPUT_BUFFER_SIZE * 2];
            ssize_t n = read(STDIN_FILENO, in, sizeof(in));
            if (n <= 0) break;
            size_t el = tn_encode_input(in, (size_t)n, enc, sizeof(enc));
            if (force_echo || !telnet.remote_echo) display_sink(in, (size_t)n, &client);
            if (el > 0 && send_all(&client, enc, el) != 0) break;
        }
        if (timeout_ms > 0 && (now_ms() - t0) >= timeout_ms) {
            if (send_cmd && !sent_initial) {
                unsigned char enc[INPUT_BUFFER_SIZE * 2];
                size_t cl = strlen(send_cmd);
                if (cl > INPUT_BUFFER_SIZE - 2) cl = INPUT_BUFFER_SIZE - 2;
                char line[INPUT_BUFFER_SIZE];
                memcpy(line, send_cmd, cl);
                line[cl++] = '\r';
                size_t el = tn_encode_input((const unsigned char *)line, cl, enc, sizeof(enc));
                if (el > 0) send_all(&client, enc, el);
            }
            break;
        }
    }

    close(fd);
    return client.failed ? 1 : 0;
}
