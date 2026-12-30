/* Clean-room AmigaJSON 1.0 — validator, formatter, path query tool & GUI inspector (MC68060). */
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

static uint32_t j_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static char *read_all(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz < 0) sz = 0;
    if (sz > 2 * 1024 * 1024) sz = 2 * 1024 * 1024;
    fseek(fp, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t n = fread(buf, 1, (size_t)sz, fp);
    buf[n] = 0;
    fclose(fp);
    if (out_len) *out_len = n;
    return buf;
}

typedef struct {
    const char *s;
    size_t len, pos;
    int depth, max_depth, keys, arrays, objects;
} jp_t;

static void jp_ws(jp_t *j) { while (j->pos < j->len && isspace((unsigned char)j->s[j->pos])) j->pos++; }
static int jp_str(jp_t *j, size_t *st, size_t *en) {
    if (j->pos >= j->len || j->s[j->pos] != '"') return 0;
    j->pos++;
    if (st) *st = j->pos;
    while (j->pos < j->len) {
        char c = j->s[j->pos++];
        if (c == '\\') { if (j->pos >= j->len) return 0; j->pos++; }
        else if (c == '"') { if (en) *en = j->pos - 1; return 1; }
        else if ((unsigned char)c < 0x20U) return 0;
    }
    return 0;
}

static int jp_val(jp_t *j) {
    jp_ws(j);
    if (j->pos >= j->len || j->depth > 64) return 0;
    char c = j->s[j->pos];
    if (c == '"') return jp_str(j, NULL, NULL);
    if (c == '{') {
        j->pos++; j->objects++; j->depth++;
        if (j->depth > j->max_depth) j->max_depth = j->depth;
        jp_ws(j);
        if (j->pos < j->len && j->s[j->pos] == '}') { j->pos++; j->depth--; return 1; }
        for (;;) {
            jp_ws(j);
            if (!jp_str(j, NULL, NULL)) return 0;
            j->keys++;
            jp_ws(j);
            if (j->pos >= j->len || j->s[j->pos] != ':') return 0;
            j->pos++;
            if (!jp_val(j)) return 0;
            jp_ws(j);
            if (j->pos < j->len && j->s[j->pos] == ',') { j->pos++; continue; }
            if (j->pos < j->len && j->s[j->pos] == '}') { j->pos++; j->depth--; return 1; }
            return 0;
        }
    }
    if (c == '[') {
        j->pos++; j->arrays++; j->depth++;
        if (j->depth > j->max_depth) j->max_depth = j->depth;
        jp_ws(j);
        if (j->pos < j->len && j->s[j->pos] == ']') { j->pos++; j->depth--; return 1; }
        for (;;) {
            if (!jp_val(j)) return 0;
            jp_ws(j);
            if (j->pos < j->len && j->s[j->pos] == ',') { j->pos++; continue; }
            if (j->pos < j->len && j->s[j->pos] == ']') { j->pos++; j->depth--; return 1; }
            return 0;
        }
    }
    if (c == '-' || isdigit((unsigned char)c)) {
        if (c == '-') j->pos++;
        if (j->pos >= j->len || !isdigit((unsigned char)j->s[j->pos])) return 0;
        while (j->pos < j->len && isdigit((unsigned char)j->s[j->pos])) j->pos++;
        if (j->pos < j->len && j->s[j->pos] == '.') {
            j->pos++;
            while (j->pos < j->len && isdigit((unsigned char)j->s[j->pos])) j->pos++;
        }
        if (j->pos < j->len && (j->s[j->pos] == 'e' || j->s[j->pos] == 'E')) {
            j->pos++;
            if (j->pos < j->len && (j->s[j->pos] == '+' || j->s[j->pos] == '-')) j->pos++;
            while (j->pos < j->len && isdigit((unsigned char)j->s[j->pos])) j->pos++;
        }
        return 1;
    }
    if (j->len - j->pos >= 4 && memcmp(j->s + j->pos, "true", 4) == 0) { j->pos += 4; return 1; }
    if (j->len - j->pos >= 5 && memcmp(j->s + j->pos, "false", 5) == 0) { j->pos += 5; return 1; }
    if (j->len - j->pos >= 4 && memcmp(j->s + j->pos, "null", 4) == 0) { j->pos += 4; return 1; }
    return 0;
}

static int json_query(const char *s, size_t len, const char *path, char *out, size_t cap) {
    jp_t j = { s, len, 0, 0, 0, 0, 0, 0 };
    const char *p = path;
    if (*p == '.') p++;
    while (*p) {
        jp_ws(&j);
        if (j.pos >= j.len) return 0;
        if (*p == '[') {
            p++;
            int target = atoi(p);
            while (*p && *p != ']') p++;
            if (*p == ']') p++;
            if (*p == '.') p++;
            if (j.s[j.pos] != '[') return 0;
            j.pos++;
            int idx = 0;
            for (;;) {
                jp_ws(&j);
                if (j.pos >= j.len || j.s[j.pos] == ']') return 0;
                if (idx == target) break;
                if (!jp_val(&j)) return 0;
                jp_ws(&j);
                if (j.pos < j.len && j.s[j.pos] == ',') { j.pos++; idx++; continue; }
                return 0;
            }
        } else {
            char key[128]; size_t kl = 0;
            while (*p && *p != '.' && *p != '[' && kl + 1 < sizeof(key)) key[kl++] = *p++;
            key[kl] = 0;
            if (*p == '.') p++;
            if (j.s[j.pos] != '{') return 0;
            j.pos++;
            int found = 0;
            for (;;) {
                jp_ws(&j);
                if (j.pos >= j.len || j.s[j.pos] == '}') return 0;
                size_t ks = 0, ke = 0;
                if (!jp_str(&j, &ks, &ke)) return 0;
                jp_ws(&j);
                if (j.pos >= j.len || j.s[j.pos] != ':') return 0;
                j.pos++;
                if (ke - ks == kl && memcmp(j.s + ks, key, kl) == 0) { found = 1; break; }
                if (!jp_val(&j)) return 0;
                jp_ws(&j);
                if (j.pos < j.len && j.s[j.pos] == ',') { j.pos++; continue; }
                break;
            }
            if (!found) return 0;
        }
    }
    jp_ws(&j);
    size_t vs = j.pos;
    if (!jp_val(&j)) return 0;
    size_t vl = j.pos - vs;
    if (vl >= 2 && j.s[vs] == '"' && j.s[vs + vl - 1] == '"') { vs++; vl -= 2; }
    if (vl >= cap) vl = cap - 1;
    memcpy(out, j.s + vs, vl);
    out[vl] = 0;
    return 1;
}

static void json_pretty(const char *s, size_t len) {
    int indent = 0, in_str = 0, esc = 0;
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        if (in_str) {
            fputc(c, stdout);
            if (esc) esc = 0;
            else if (c == '\\') esc = 1;
            else if (c == '"') in_str = 0;
            continue;
        }
        if (isspace((unsigned char)c)) continue;
        if (c == '"') { in_str = 1; fputc(c, stdout); }
        else if (c == '{' || c == '[') {
            fputc(c, stdout); fputc('\n', stdout); indent++;
            for (int k = 0; k < indent * 2; k++) fputc(' ', stdout);
        } else if (c == '}' || c == ']') {
            if (indent > 0) indent--;
            fputc('\n', stdout);
            for (int k = 0; k < indent * 2; k++) fputc(' ', stdout);
            fputc(c, stdout);
        } else if (c == ',') {
            fputc(c, stdout); fputc('\n', stdout);
            for (int k = 0; k < indent * 2; k++) fputc(' ', stdout);
        } else if (c == ':') fputs(": ", stdout);
        else fputc(c, stdout);
    }
    fputc('\n', stdout);
}

static void json_minify(const char *s, size_t len) {
    int in_str = 0, esc = 0;
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        if (in_str) {
            fputc(c, stdout);
            if (esc) esc = 0;
            else if (c == '\\') esc = 1;
            else if (c == '"') in_str = 0;
            continue;
        }
        if (!isspace((unsigned char)c)) fputc(c, stdout);
        if (c == '"') in_str = 1;
    }
    fputc('\n', stdout);
}

static void draw_str(uint32_t *fb, int fw, int fh, int x, int y, const char *s, size_t n, uint32_t fg) {
    for (size_t i = 0; i < n && x + (int)i * 8 + 8 <= fw; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch < 32 || ch > 126) ch = ' ';
        const uint8_t *g = g_bp_ascii_8x16[ch - 32];
        for (int r = 0; r < 16; r++) {
            int py = y + r; if (py < 0 || py >= fh) continue;
            for (int c = 0; c < 8; c++) {
                int px = x + (int)i * 8 + c; if (px < 0 || px >= fw) continue;
                if (g[r] & (0x80U >> c)) fb[py * fw + px] = fg;
            }
        }
    }
}

static void draw_json_line(uint32_t *fb, int fw, int fh, int x, int y, const char *s, size_t n) {
    size_t i = 0;
    while (i < n && x + (int)i * 8 + 8 <= fw) {
        char c = s[i];
        if (c == '"') {
            size_t j = i + 1;
            while (j < n && s[j] != '"') { if (s[j] == '\\' && j + 1 < n) j++; j++; }
            if (j < n) j++;
            size_t k = j;
            while (k < n && (s[k] == ' ' || s[k] == '\t')) k++;
            uint32_t col = (k < n && s[k] == ':') ? 0xFF63B3EDU : 0xFF9AE6B4U;
            draw_str(fb, fw, fh, x + (int)i * 8, y, s + i, j - i, col);
            i = j;
        } else if (isdigit((unsigned char)c) || (c == '-' && i + 1 < n && isdigit((unsigned char)s[i + 1]))) {
            size_t j = i + 1;
            while (j < n && (isalnum((unsigned char)s[j]) || s[j] == '.' || s[j] == '+' || s[j] == '-')) j++;
            draw_str(fb, fw, fh, x + (int)i * 8, y, s + i, j - i, 0xFFF6E05EU);
            i = j;
        } else if ((n - i >= 4 && memcmp(s + i, "true", 4) == 0) ||
                   (n - i >= 4 && memcmp(s + i, "null", 4) == 0)) {
            draw_str(fb, fw, fh, x + (int)i * 8, y, s + i, 4, 0xFFF6E05EU);
            i += 4;
        } else if (n - i >= 5 && memcmp(s + i, "false", 5) == 0) {
            draw_str(fb, fw, fh, x + (int)i * 8, y, s + i, 5, 0xFFF6E05EU);
            i += 5;
        } else {
            draw_str(fb, fw, fh, x + (int)i * 8, y, s + i, 1, 0xFFE2E8F0U);
            i++;
        }
    }
}

int main(int argc, char **argv) {
    const char *file = NULL, *query = NULL;
    int do_val = 0, do_pretty = 0, do_min = 0, do_stats = 0, hold_ms = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0) { puts("AmigaJSON 1.1 (MC68060, AmigaOS68k)"); return 0; }
        else if (strcmp(argv[i], "--validate") == 0) do_val = 1;
        else if (strcmp(argv[i], "--pretty") == 0) do_pretty = 1;
        else if (strcmp(argv[i], "--minify") == 0) do_min = 1;
        else if (strcmp(argv[i], "--stats") == 0) do_stats = 1;
        else if (strcmp(argv[i], "--query") == 0 && i + 1 < argc) query = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (argv[i][0] != '-') file = argv[i];
    }
    if (!file) file = "/sys/Samples/Web/sample.json";
    size_t len = 0;
    char *js = read_all(file, &len);
    if (!js) { fprintf(stderr, "AmigaJSON: cannot open %s\n", file); return 1; }

    jp_t jp = { js, len, 0, 0, 0, 0, 0, 0 };
    int ok = jp_val(&jp);
    if (ok) { jp_ws(&jp); ok = (jp.pos == jp.len); }

    if (do_val || do_stats || do_pretty || do_min || query) {
        if (do_val) printf("JSON: %s\n", ok ? "VALID" : "INVALID");
        if (do_stats) printf("stats: objects=%d arrays=%d keys=%d max_depth=%d bytes=%lu\n",
                             jp.objects, jp.arrays, jp.keys, jp.max_depth, (unsigned long)len);
        if (query) {
            char qbuf[512] = "";
            if (ok && json_query(js, len, query, qbuf, sizeof(qbuf))) printf("%s\n", qbuf);
            else { fprintf(stderr, "AmigaJSON: query '%s' not found\n", query); free(js); return 1; }
        }
        if (do_pretty && ok) json_pretty(js, len);
        if (do_min && ok) json_minify(js, len);
        free(js);
        return ok ? 0 : 1;
    }

    const int W = 720, H = 420;
    int win = amiga_wb_win_open("AmigaJSON 1.1", W, H, 0);
    if (win < 0) { if (ok) json_pretty(js, len); free(js); return ok ? 0 : 1; }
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
    uint32_t *fb = (uint32_t *)calloc((size_t)(W * H), 4);
    if (!fb) { amiga_wb_win_close(win); free(js); return 1; }
    char hdr[160];
    snprintf(hdr, sizeof(hdr), "%s  [%s | keys=%d depth=%d]", file, ok ? "VALID" : "INVALID", jp.keys, jp.max_depth);

    int scroll = 0, dirty = 1, running = 1, total_lines = 0, printed_ready = 0;
    size_t line_cap = 128;
    size_t *line_offs = (size_t *)malloc(line_cap * sizeof(size_t));
    size_t *line_lens = (size_t *)malloc(line_cap * sizeof(size_t));
    if (line_offs && line_lens) {
        size_t p0 = 0;
        for (;;) {
            const char *nl = (const char *)memchr(js + p0, '\n', len - p0);
            size_t ll = nl ? (size_t)(nl - (js + p0)) : (len - p0);
            if (ll > 0 && js[p0 + ll - 1] == '\r') ll--;
            if ((size_t)total_lines >= line_cap) {
                size_t nc = line_cap * 2U;
                size_t *no = (size_t *)realloc(line_offs, nc * sizeof(size_t));
                size_t *nl2 = (size_t *)realloc(line_lens, nc * sizeof(size_t));
                if (!no || !nl2) break;
                line_offs = no; line_lens = nl2; line_cap = nc;
            }
            line_offs[total_lines] = p0;
            line_lens[total_lines] = ll;
            total_lines++;
            if (!nl) break;
            p0 = (size_t)(nl + 1 - js);
        }
    }
    uint32_t t0 = j_now_ms();
#ifdef __AMIGAOS68K_POSIX__
    char rx_port_name[32]; rx_port_name[0] = '\0';
    int rx_port = amiga_rexx_port_open("AMIGAJSON", rx_port_name, sizeof(rx_port_name));
    if (rx_port >= 0) { printf("[AMIGAJSON-AREXX] port='%s'\n", rx_port_name); fflush(stdout); }
#endif
    while (running) {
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
                if (strcmp(verb, "STATUS") == 0) snprintf(rres, sizeof(rres), "%s", ok ? "VALID" : "INVALID");
                else if (strcmp(verb, "FILE") == 0) snprintf(rres, sizeof(rres), "%s", file);
                else if (strcmp(verb, "STATS") == 0) snprintf(rres, sizeof(rres), "objects=%d arrays=%d keys=%d depth=%d", jp.objects, jp.arrays, jp.keys, jp.max_depth);
                else if (strcmp(verb, "QUERY") == 0 && rp[0]) {
                    if (!ok || !json_query(js, len, rp, rres, sizeof(rres))) { snprintf(rres, sizeof(rres), "ERR not found"); rrc = 10; }
                } else if (strcmp(verb, "SCROLL") == 0) {
                    int ns = atoi(rp); if (ns < 0) ns = 0;
                    if (total_lines > 0 && ns >= total_lines) ns = total_lines - 1;
                    scroll = ns; dirty = 1;
                    snprintf(rres, sizeof(rres), "OK %d", scroll);
                } else if (strcmp(verb, "VERSION") == 0) snprintf(rres, sizeof(rres), "AmigaJSON 1.1");
                else if (strcmp(verb, "QUIT") == 0) { running = 0; snprintf(rres, sizeof(rres), "OK"); }
                else if (strcmp(verb, "HELP") == 0) snprintf(rres, sizeof(rres), "STATUS FILE STATS QUERY SCROLL VERSION QUIT HELP");
                else { snprintf(rres, sizeof(rres), "ERR unknown command: %s", verb); rrc = 10; }
                amiga_rexx_port_reply(rx_port, mid, rrc, rres);
            }
        }
#endif
        if (dirty) {
            for (int i = 0; i < W * H; i++) fb[i] = 0xFF101824U;
            for (int y = 0; y < 24; y++) for (int x = 0; x < W; x++) fb[y * W + x] = 0xFF1D3557U;
            draw_str(fb, W, H, 8, 5, hdr, strlen(hdr), ok ? 0xFF9AE6B4U : 0xFFFC8181U);

            if (line_offs && line_lens) {
                int vis_rows = (H - 22 - 32) / 16 + 1;
                for (int r = 0; r < vis_rows; r++) {
                    int ln = scroll + r;
                    if (ln >= total_lines) break;
                    int dy = 32 + r * 16;
                    if (dy >= 26 && dy + 16 < H - 22) draw_json_line(fb, W, H, 10, dy, js + line_offs[ln], line_lens[ln]);
                }
            }
            for (int y = H - 22; y < H; y++) for (int x = 0; x < W; x++) fb[y * W + x] = 0xFF0C121CU;
            char ft[128];
            snprintf(ft, sizeof(ft), "Lines: %d  Top: %d  |  j/k:Scroll  q/Esc:Quit", total_lines, scroll + 1);
            draw_str(fb, W, H, 8, H - 19, ft, strlen(ft), 0xFFA0AEC0U);
            amiga_wb_win_blit(win, fb, W, H);
            dirty = 0;
            if (!printed_ready) {
                printed_ready = 1;
                puts("[AMIGAJSON-READY]");
                fflush(stdout);
                t0 = j_now_ms();
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 50) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) running = 0;
            else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                int mn = (int)(ev.code & 0x1FU), it = (int)((ev.code >> 5) & 0x3FU);
                if (mn == 0 && it == 0) (void)amiga_wb_print_window(win, "AmigaJSON Document", 0, 0);
                else if (mn == 0 && it == 1) running = 0;
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                if (ev.code == 16 || ((ev.qual & 0x08U) && (ev.code == 'p' || ev.code == 'P')))
                    (void)amiga_wb_print_window(win, "AmigaJSON Document", 0, 0);
                else if (ev.code == 'q' || ev.code == 'Q' || ev.code == 27) running = 0;
                else if ((ev.code == 'j' || ev.code == 'J') && scroll + 1 < total_lines) { scroll += 2; dirty = 1; }
                else if ((ev.code == 'k' || ev.code == 'K') && scroll > 0) { scroll = scroll > 2 ? scroll - 2 : 0; dirty = 1; }
            } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
                if (ev.code == 0x4D && scroll + 1 < total_lines) { scroll += 2; dirty = 1; }
                else if (ev.code == 0x4C && scroll > 0) { scroll = scroll > 2 ? scroll - 2 : 0; dirty = 1; }
            }
        }
        if (hold_ms > 0 && (int)(j_now_ms() - t0) >= hold_ms) running = 0;
    }
#ifdef __AMIGAOS68K_POSIX__
    if (rx_port >= 0) amiga_rexx_port_close(rx_port);
#endif
    amiga_wb_win_close(win);
    free(line_offs);
    free(line_lens);
    free(fb);
    free(js);
    return 0;
}
