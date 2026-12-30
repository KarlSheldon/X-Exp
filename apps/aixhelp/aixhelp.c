/* Clean-room AmI x64 Help 1.0 — Searchable PDF Documentation Center (GUI + CLI)
 * Displays all 10 AmI x64 v0.7 PDF manuals from SYS:Documentation/PDF/,
 * offers full cross-manual & in-manual search, clickable /Outlines sidebar,
 * dynamic resize, scrollbars, toolbar.library window-attached menus + docked
 * icon strip, ARexx port AIXHELP, Print Preview integration & AmigaPDF handoff.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"
#include "pdf_core.h"

#define AH_INIT_W 960
#define AH_INIT_H 640
#define AH_CHROME_H 56 /* 22 px window menu bar + 34 px top toolbar */
#define AH_BAR_H 34
#define AH_STATUS_H 24
#define AH_SIDE_W 268
#define AH_SB_THICK 12

#define TAB_MANUALS 0
#define TAB_OUTLINE 1
#define TAB_SEARCH  2

#define DEFAULT_DOC_DIR "/sys/Documentation/PDF"

static uint32_t *g_fb = NULL;
static size_t g_fb_cap = 0;
static int g_win_w = AH_INIT_W;
static int g_win_h = AH_INIT_H - AH_CHROME_H;

static pdf_catalog_t g_cat;
static pdf_doc_t *g_doc = NULL;
static int g_cur_doc_idx = -1;
static int g_page = 0;
static int g_zoom = 100;
static int g_scroll_x = 0;
static int g_scroll_y = 0;
static int g_tab = TAB_MANUALS;
static int g_side_scroll = 0;
static int g_search_all = 1;
static int g_find_focus = 0;
static char g_query[96] = "";
static pdf_search_hit_t g_hits[PDF_MAX_HITS];
static int g_num_hits = 0;
static int g_cur_hit = -1;
static char g_status[192] = "Ready — Select a manual or search across all PDF guides.";
static pdf_render_metrics_t g_last_m;

typedef struct ah_hist { int doc_idx; int page; } ah_hist_t;
static ah_hist_t g_hist[32];
static int g_hist_len = 0, g_hist_pos = -1;

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static int ensure_fb(int w, int h) {
    if (w < 360) w = 360;
    if (w > 1280) w = 1280;
    if (h < 240) h = 240;
    if (h > 960) h = 960;
    size_t need = (size_t)w * (size_t)h;
    if (!g_fb || need > g_fb_cap) {
        uint32_t *nb = (uint32_t *)realloc(g_fb, need * sizeof(uint32_t));
        if (!nb) return -1;
        g_fb = nb;
        g_fb_cap = need;
    }
    g_win_w = w;
    g_win_h = h;
    return 0;
}

static void zoom_step(int dir) {
    if (dir > 0) g_zoom += (g_zoom < 100) ? 15 : 25;
    else         g_zoom -= (g_zoom <= 100) ? 15 : 25;
    if (g_zoom < 25) g_zoom = 25;
    if (g_zoom > 400) g_zoom = 400;
}

static void rect_f(int x, int y, int w, int h, uint32_t col) {
    if (!g_fb || w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > g_win_w) w = g_win_w - x;
    if (y + h > g_win_h) h = g_win_h - y;
    for (int yy = 0; yy < h; yy++) {
        uint32_t *row = g_fb + (y + yy) * g_win_w + x;
        for (int xx = 0; xx < w; xx++) row[xx] = col;
    }
}

static void rect_o(int x, int y, int w, int h, uint32_t col) {
    if (w <= 0 || h <= 0) return;
    rect_f(x, y, w, 1, col);
    rect_f(x, y + h - 1, w, 1, col);
    rect_f(x, y, 1, h, col);
    rect_f(x + w - 1, y, 1, h, col);
}

static void draw_str(int x, int y, const char *s, uint32_t col, int max_chars) {
    if (!g_fb || !s) return;
    int n = 0;
    while (*s && (max_chars < 0 || n < max_chars)) {
        unsigned char c = (unsigned char)*s++;
        if (c < 32 || c > 126) c = ' ';
        const uint8_t *g = g_bp_ascii_8x16[c - 32];
        for (int r = 0; r < 16; r++) {
            int py = y + r;
            if (py < 0 || py >= g_win_h) continue;
            uint8_t bits = g[r];
            for (int b = 0; b < 8; b++) {
                if (bits & (0x80U >> b)) {
                    int px = x + b;
                    if (px >= 0 && px < g_win_w) g_fb[py * g_win_w + px] = col;
                }
            }
        }
        x += 8;
        n++;
    }
}

static void hist_push(int d, int p) {
    if (g_hist_pos >= 0 && g_hist[g_hist_pos].doc_idx == d && g_hist[g_hist_pos].page == p) return;
    if (g_hist_pos + 1 < 32) {
        g_hist_pos++;
        g_hist[g_hist_pos].doc_idx = d;
        g_hist[g_hist_pos].page = p;
        g_hist_len = g_hist_pos + 1;
    }
}

static int open_manual_idx(int idx, int page, int rec_hist) {
    if (idx < 0 || idx >= g_cat.count) return -1;
    if (g_cur_doc_idx != idx || !g_doc) {
        pdf_doc_t *nd = pdf_doc_open(g_cat.items[idx].path);
        if (!nd) {
            snprintf(g_status, sizeof(g_status), "Failed to open %s", g_cat.items[idx].filename);
            return -1;
        }
        if (g_doc) pdf_doc_close(g_doc);
        g_doc = nd;
        g_cur_doc_idx = idx;
    }
    if (page < 0) page = 0;
    if (page >= g_doc->num_pages) page = g_doc->num_pages - 1;
    g_page = page;
    g_scroll_x = 0;
    g_scroll_y = 0;
    if (rec_hist) hist_push(idx, page);
    snprintf(g_status, sizeof(g_status), "%s  |  Page %d / %d  |  Zoom %d%%",
             g_cat.items[idx].title, g_page + 1, g_doc->num_pages, g_zoom);
    return 0;
}

static int find_manual_by_name(const char *arg) {
    if (!arg || !arg[0]) return -1;
    for (int i = 0; i < g_cat.count; i++) {
        if (strcasecmp(g_cat.items[i].slug, arg) == 0 ||
            strcasecmp(g_cat.items[i].filename, arg) == 0 ||
            strcasecmp(g_cat.items[i].path, arg) == 0) {
            return i;
        }
    }
    for (int i = 0; i < g_cat.count; i++) {
        if (strstr(g_cat.items[i].filename, arg) != NULL) return i;
    }
    return -1;
}

static int run_search(const char *q) {
    if (q != g_query) copy_str(g_query, sizeof(g_query), q ? q : "");
    g_num_hits = 0;
    g_cur_hit = -1;
    if (!g_query[0]) return 0;
    if (g_search_all) {
        g_num_hits = pdf_catalog_search(&g_cat, g_query, g_hits, PDF_MAX_HITS);
    } else if (g_doc) {
        g_num_hits = pdf_doc_search(g_doc, g_cur_doc_idx, g_query, g_hits, PDF_MAX_HITS);
        for (int i = 0; i < g_num_hits; i++) {
            copy_str(g_hits[i].doc_title, sizeof(g_hits[i].doc_title), g_cat.items[g_cur_doc_idx].title);
        }
    }
    g_tab = TAB_SEARCH;
    g_side_scroll = 0;
    if (g_num_hits > 0) {
        g_cur_hit = 0;
        open_manual_idx(g_hits[0].doc_idx, g_hits[0].page_idx, 1);
        snprintf(g_status, sizeof(g_status), "Search '%s': %d hit(s) across %s (1/%d).",
                 g_query, g_num_hits, g_search_all ? "all manuals" : "this manual", g_num_hits);
    } else {
        snprintf(g_status, sizeof(g_status), "No matches for '%s'.", g_query);
    }
    return g_num_hits;
}

static void clamp_scroll(int vw, int vh) {
    int max_sx = (g_doc && g_last_m.doc_pixel_w > vw) ? (g_last_m.doc_pixel_w - vw) : 0;
    int max_sy = (g_doc && g_last_m.doc_pixel_h > vh) ? (g_last_m.doc_pixel_h - vh) : 0;
    if (g_scroll_x < 0) g_scroll_x = 0;
    if (g_scroll_x > max_sx) g_scroll_x = max_sx;
    if (g_scroll_y < 0) g_scroll_y = 0;
    if (g_scroll_y > max_sy) g_scroll_y = max_sy;
}

static void render_ui(void) {
    if (!g_fb) return;
    rect_f(0, 0, g_win_w, g_win_h, 0xFFCBD4DFU);

    /* Top Search Bar */
    rect_f(0, 0, g_win_w, AH_BAR_H, 0xFF1A3050U);
    rect_f(0, AH_BAR_H - 1, g_win_w, 1, 0xFF3E6A9DU);
    draw_str(10, 9, "Search Docs:", 0xFFBCE0FDU, 13);
    int fw = g_win_w - 600;
    if (fw < 100) fw = 100;
    if (fw > 380) fw = 380;
    int scope_x = 114 + fw + 8;
    int sbtn_x = scope_x + 126;
    int pg_x = sbtn_x + 84;
    rect_f(114, 6, fw, 22, g_find_focus ? 0xFFFFFFFFU : 0xFFEAF0F7U);
    rect_o(114, 6, fw, 22, g_find_focus ? 0xFF3FA9F5U : 0xFF607898U);
    int max_fc = (fw - 16) / 8;
    if (g_query[0]) draw_str(122, 9, g_query, 0xFF102030U, max_fc);
    else draw_str(122, 9, "(search manuals, press Enter)", 0xFF708090U, max_fc);

    rect_f(scope_x, 6, 118, 22, g_search_all ? 0xFF2B6CB0U : 0xFF4A5568U);
    draw_str(scope_x + 10, 9, g_search_all ? "All Manuals" : "This Manual", 0xFFFFFFFFU, 12);

    rect_f(sbtn_x, 6, 68, 22, 0xFF2C7A7BU);
    draw_str(sbtn_x + 10, 9, "Search", 0xFFFFFFFFU, 7);

    if (pg_x + 120 < g_win_w) {
        char pg[40];
        snprintf(pg, sizeof(pg), "p.%d/%d  %d%%", g_doc ? g_page + 1 : 0, g_doc ? g_doc->num_pages : 0, g_zoom);
        draw_str(pg_x, 9, pg, 0xFFE2E8F0U, 16);
    }
    if (g_num_hits > 0 && pg_x + 210 < g_win_w) {
        char hc[24];
        snprintf(hc, sizeof(hc), "%d hit(s)", g_num_hits);
        draw_str(pg_x + 136, 9, hc, 0xFF9AE6B4U, 12);
    }

    /* Left 3-tab Sidebar */
    int vy = AH_BAR_H, vh = g_win_h - AH_BAR_H - AH_STATUS_H;
    rect_f(0, vy, AH_SIDE_W, vh, 0xFFEBF0F6U);
    rect_f(AH_SIDE_W - 1, vy, 1, vh, 0xFF7A8B9EU);

    const char *tabs[3] = {"Manuals", "Outline", "Search"};
    int tw = AH_SIDE_W / 3;
    for (int t = 0; t < 3; t++) {
        int act = (g_tab == t);
        rect_f(t * tw, vy, tw + (t == 2 ? AH_SIDE_W - 3 * tw : 0), 26, act ? 0xFF316AC5U : 0xFFC5D0DCU);
        rect_o(t * tw, vy, tw + (t == 2 ? AH_SIDE_W - 3 * tw : 0), 26, 0xFF7A8B9EU);
        draw_str(t * tw + 16, vy + 5, tabs[t], act ? 0xFFFFFFFFU : 0xFF1A2636U, 8);
    }

    int ly = vy + 30;
    int lh = vh - 32;
    if (g_tab == TAB_MANUALS) {
        int rows = lh / 48;
        for (int i = 0; i < rows && g_side_scroll + i < g_cat.count; i++) {
            int idx = g_side_scroll + i;
            const pdf_catalog_entry_t *e = &g_cat.items[idx];
            int ry = ly + i * 48;
            int sel = (idx == g_cur_doc_idx);
            rect_f(4, ry, AH_SIDE_W - 8, 44, sel ? 0xFF316AC5U : ((i & 1) ? 0xFFF7FAFCU : 0xFFFFFFFFU));
            rect_o(4, ry, AH_SIDE_W - 8, 44, sel ? 0xFF1C4E99U : 0xFFC5D0DCU);
            char tag[48];
            snprintf(tag, sizeof(tag), "[%s] %dp", e->category, e->pages);
            draw_str(10, ry + 4, e->title, sel ? 0xFFFFFFFFU : 0xFF102848U, 30);
            draw_str(10, ry + 23, tag, sel ? 0xFFCBDFFAU : 0xFF4A6078U, 30);
        }
    } else if (g_tab == TAB_OUTLINE && g_doc) {
        int rows = lh / 22;
        for (int i = 0; i < rows && g_side_scroll + i < g_doc->num_outlines; i++) {
            const pdf_outline_item_t *it = &g_doc->outlines[g_side_scroll + i];
            int ry = ly + i * 22;
            if (it->page_idx == g_page) rect_f(4, ry, AH_SIDE_W - 8, 20, 0xFFD0E3F8U);
            int ind = (it->level >= 2) ? 10 : 0;
            draw_str(8 + ind, ry + 2, it->title, 0xFF10243CU, (AH_SIDE_W - 44 - ind) / 8);
            char pn[8];
            snprintf(pn, sizeof(pn), "%d", it->page_idx + 1);
            draw_str(AH_SIDE_W - 28, ry + 2, pn, 0xFF406080U, 3);
        }
    } else if (g_tab == TAB_SEARCH) {
        int rows = lh / 42;
        for (int i = 0; i < rows && g_side_scroll + i < g_num_hits; i++) {
            int hi = g_side_scroll + i;
            int ry = ly + i * 42;
            if (hi == g_cur_hit) rect_f(4, ry, AH_SIDE_W - 8, 39, 0xFFFFF2B0U);
            else rect_f(4, ry, AH_SIDE_W - 8, 39, 0xFFFFFFFFU);
            rect_o(4, ry, AH_SIDE_W - 8, 39, 0xFFC0CCD8U);
            char hdr[48];
            snprintf(hdr, sizeof(hdr), "%.20s  p.%d", g_hits[hi].doc_title, g_hits[hi].page_idx + 1);
            draw_str(8, ry + 3, hdr, 0xFF103868U, 30);
            draw_str(8, ry + 20, g_hits[hi].snippet, 0xFF222222U, 31);
        }
        if (g_num_hits == 0) draw_str(12, ly + 10, "No search results yet.", 0xFF556677U, 26);
    }

    /* Main PDF Document Pane */
    int vx = AH_SIDE_W, vw = g_win_w - AH_SIDE_W;
    rect_f(vx, vy, vw, vh, 0xFF6B7785U);
    if (g_doc) {
        pdf_render_opts_t ro;
        ro.zoom_pct = g_zoom;
        ro.rotate_deg = 0;
        ro.theme = PDF_THEME_LIGHT;
        ro.scroll_x = g_scroll_x;
        ro.scroll_y = g_scroll_y;
        ro.highlight = g_query[0] ? g_query : NULL;
        ro.active_hit_page = (g_cur_hit >= 0 && g_hits[g_cur_hit].doc_idx == g_cur_doc_idx) ? g_hits[g_cur_hit].page_idx : -1;
        ro.active_hit_run = (g_cur_hit >= 0 && g_hits[g_cur_hit].doc_idx == g_cur_doc_idx) ? g_hits[g_cur_hit].run_idx : -1;
        ro.fit_mode = PDF_FIT_WIDTH;
        pdf_render_page(g_fb, g_win_w, g_win_h, vx, vy, vw, vh, g_doc, g_page, &ro, &g_last_m);
        clamp_scroll(vw, vh);
        if (ro.scroll_x != g_scroll_x || ro.scroll_y != g_scroll_y) {
            ro.scroll_x = g_scroll_x;
            ro.scroll_y = g_scroll_y;
            rect_f(vx, vy, vw, vh, 0xFF6B7785U);
            pdf_render_page(g_fb, g_win_w, g_win_h, vx, vy, vw, vh, g_doc, g_page, &ro, &g_last_m);
        }
        if (g_last_m.doc_pixel_h > vh) {
            int sbx = vx + vw - AH_SB_THICK;
            rect_f(sbx, vy, AH_SB_THICK, vh, 0xFF2B3544U);
            int th = (vh * vh) / g_last_m.doc_pixel_h;
            if (th < 24) th = 24;
            if (th > vh) th = vh;
            int max_sy = g_last_m.doc_pixel_h - vh;
            int ty = vy + ((max_sy > 0) ? (g_scroll_y * (vh - th)) / max_sy : 0);
            rect_f(sbx + 2, ty + 1, AH_SB_THICK - 4, th - 2, 0xFF94A3B8U);
        }
        if (g_last_m.doc_pixel_w > vw) {
            int sby = vy + vh - AH_SB_THICK;
            int sbw = vw - ((g_last_m.doc_pixel_h > vh) ? AH_SB_THICK : 0);
            rect_f(vx, sby, sbw, AH_SB_THICK, 0xFF2B3544U);
            int twb = (sbw * vw) / g_last_m.doc_pixel_w;
            if (twb < 24) twb = 24;
            if (twb > sbw) twb = sbw;
            int max_sx = g_last_m.doc_pixel_w - vw;
            int tx = vx + ((max_sx > 0) ? (g_scroll_x * (sbw - twb)) / max_sx : 0);
            rect_f(tx + 1, sby + 2, twb - 2, AH_SB_THICK - 4, 0xFF94A3B8U);
        }
    } else {
        draw_str(vx + 40, vy + 40, "No PDF manuals found in SYS:Documentation/PDF/.", 0xFFFFFFFFU, (vw - 60) / 8);
    }

    rect_f(0, g_win_h - AH_STATUS_H, g_win_w, AH_STATUS_H, 0xFF142235U);
    draw_str(10, g_win_h - AH_STATUS_H + 4, g_status, 0xFF9AE6B4U, (g_win_w - 20) / 8);
}

static void launch_in_amigapdf(void) {
    if (!g_doc) return;
    char cmd[360];
    snprintf(cmd, sizeof(cmd), "/usr/bin/amigapdf --page %d \"%s\" &", g_page + 1, g_doc->path);
    (void)system(cmd);
    snprintf(g_status, sizeof(g_status), "Opened in AmigaPDF 2.0 (page %d).", g_page + 1);
}

int main(int argc, char **argv) {
    const char *doc_dir = DEFAULT_DOC_DIR;
    const char *init_manual = NULL;
    const char *init_search = NULL;
    const char *cli_search = NULL;
    int list_only = 0, init_page = 0, hold_ms = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0) { puts("AmI x64 Help 1.0 (AmI x64 v0.7 PDF Documentation Center)"); return 0; }
        else if (strcmp(argv[i], "--dir") == 0 && i + 1 < argc) doc_dir = argv[++i];
        else if (strcmp(argv[i], "--list") == 0) list_only = 1;
        else if (strcmp(argv[i], "--manual") == 0 && i + 1 < argc) init_manual = argv[++i];
        else if (strcmp(argv[i], "--page") == 0 && i + 1 < argc) init_page = atoi(argv[++i]) - 1;
        else if (strcmp(argv[i], "--search") == 0 && i + 1 < argc) init_search = argv[++i];
        else if (strcmp(argv[i], "--cli-search") == 0 && i + 1 < argc) cli_search = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (argv[i][0] != '-') init_manual = argv[i];
    }

    pdf_catalog_load(doc_dir, &g_cat);

    if (list_only) {
        printf("AmI x64 Help Documentation Library (%d manuals in %s):\n", g_cat.count, doc_dir);
        for (int i = 0; i < g_cat.count; i++) {
            printf("  [%2d] %-16s (%dp)  %s\n", i + 1, g_cat.items[i].slug, g_cat.items[i].pages, g_cat.items[i].title);
        }
        return 0;
    }

    if (cli_search) {
        pdf_search_hit_t hits[64];
        int nh = pdf_catalog_search(&g_cat, cli_search, hits, 64);
        printf("AIXHELP SEARCH '%s': %d hit(s)\n", cli_search, nh);
        for (int i = 0; i < nh && i < 30; i++) {
            printf("  [%s] p.%d: %s\n", hits[i].doc_title, hits[i].page_idx + 1, hits[i].snippet);
        }
        return 0;
    }

    if (ensure_fb(AH_INIT_W, AH_INIT_H - AH_CHROME_H) != 0) return 1;

    if (g_cat.count > 0) {
        int idx = init_manual ? find_manual_by_name(init_manual) : 0;
        if (idx < 0) idx = 0;
        open_manual_idx(idx, init_page >= 0 ? init_page : 0, 1);
    }
    if (init_search && init_search[0]) run_search(init_search);

    int win = amiga_wb_win_open("AmI x64 Help 1.0 - PDF Documentation Center", AH_INIT_W, AH_INIT_H, AMIGA_WB_WIN_MENU);
    if (win < 0) { free(g_fb); return 1; }

    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 5;
    strcpy(ms.menu_titles[0], "Help");
    strcpy(ms.menu_titles[1], "Manuals");
    strcpy(ms.menu_titles[2], "Navigate");
    strcpy(ms.menu_titles[3], "Search");
    strcpy(ms.menu_titles[4], "Edit");
    int k = 0;
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Reload Library");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Open in AmigaPDF");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Print Page...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Quit");
    for (int i = 0; i < g_cat.count && i < 10; i++) {
        ms.items[k].menu_idx = 1;
        copy_str(ms.items[k].label, sizeof(ms.items[k].label), g_cat.items[i].slug);
        k++;
    }
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Back");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Forward");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Prev Page");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Next Page");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Outline");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Search All Manuals");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Find in Manual");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Next Hit");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Clear Search");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Cut Query");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Copy Title / Query");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Paste into Search");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(win, 0, &ms, 1);

    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 82; tb.tile_h = 26; tb.pad = 4; tb.gap = 4; tb.count = 9;
    const struct { uint16_t id, icon; const char *lbl, *tip; } btns[9] = {
        { 1, 13, "Manuals",  "Show PDF manual catalog" },
        { 2, 10, "Search",   "Search manuals" },
        { 3, 8,  "Prev",     "Previous page" },
        { 4, 15, "Next",     "Next page" },
        { 5, 13, "Outline",  "Show document outline" },
        { 6, 10, "Zm-",      "Zoom out" },
        { 7, 10, "Zm+",      "Zoom in" },
        { 8, 2,  "AmigaPDF", "Open manual in AmigaPDF" },
        { 9, 16, "Print",    "Print current page to printer" }
    };
    for (int i = 0; i < 9; i++) {
        tb.tiles[i].tile_id = btns[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = 0x0010;
        tb.tiles[i].gfx_type = 3;
        tb.tiles[i].gfx_ptr = btns[i].icon;
        strcpy(tb.tiles[i].label, btns[i].lbl);
        strncpy(tb.tiles[i].tooltip, btns[i].tip, sizeof(tb.tiles[i].tooltip) - 1);
    }
    (void)amiga_wb_win_chrome(win, 1, &tb, 0);

    char rx_name[32]; rx_name[0] = '\0';
    int rx_port = amiga_rexx_port_open("AIXHELP", rx_name, sizeof(rx_name));
    if (rx_port >= 0) { printf("[AIXHELP-AREXX] port='%s'\n", rx_name); fflush(stdout); }

    int dirty = 1, running = 1, printed_ready = 0;
    uint32_t t0 = now_ms();

    while (running) {
        if (rx_port >= 0) {
            char rx_cmd[256];
            int mid = amiga_rexx_port_poll(rx_port, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                char verb[32]; size_t vi = 0; const char *rp = rx_cmd;
                while (*rp == ' ' || *rp == '\t') rp++;
                while (*rp && *rp != ' ' && *rp != '\t' && vi + 1 < sizeof(verb))
                    verb[vi++] = (*rp >= 'a' && *rp <= 'z') ? (char)(*rp - 32) : *rp, rp++;
                verb[vi] = '\0';
                while (*rp == ' ' || *rp == '\t') rp++;
                char rres[256]; rres[0] = '\0'; int rrc = 0;
                if (strcmp(verb, "LIST") == 0) snprintf(rres, sizeof(rres), "%d", g_cat.count);
                else if (strcmp(verb, "OPEN") == 0) {
                    int idx = find_manual_by_name(rp);
                    rrc = (idx >= 0 && open_manual_idx(idx, 0, 1) == 0) ? 0 : 10;
                    dirty = 1; strcpy(rres, rrc ? "ERR" : "OK");
                } else if (strcmp(verb, "PAGE") == 0) {
                    open_manual_idx(g_cur_doc_idx, atoi(rp) - 1, 1); dirty = 1;
                    snprintf(rres, sizeof(rres), "%d", g_page + 1);
                } else if (strcmp(verb, "SEARCH") == 0) {
                    g_search_all = 1; snprintf(rres, sizeof(rres), "%d", run_search(rp)); dirty = 1;
                } else if (strcmp(verb, "FIND") == 0) {
                    g_search_all = 0; snprintf(rres, sizeof(rres), "%d", run_search(rp)); dirty = 1;
                } else if (strcmp(verb, "PRINT") == 0) {
                    (void)amiga_wb_print_window(win, g_doc ? g_doc->title : "AiXHelp", AH_BAR_H, (unsigned long)(g_win_h - AH_BAR_H - AH_STATUS_H));
                    strcpy(rres, "OK");
                } else if (strcmp(verb, "QUIT") == 0) { running = 0; strcpy(rres, "OK"); }
                else { snprintf(rres, sizeof(rres), "ERR unknown: %s", verb); rrc = 10; }
                amiga_rexx_port_reply(rx_port, mid, rrc, rres);
            }
        }
        if (dirty) {
            render_ui();
            amiga_wb_win_blit(win, g_fb, (unsigned long)g_win_w, (unsigned long)g_win_h);
            dirty = 0;
            if (!printed_ready) {
                printed_ready = 1;
                puts("[AIXHELP-READY]");
                fflush(stdout);
                t0 = now_ms();
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 50) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) running = 0;
            else if (ev.type == AMIGA_WB_EV_RESIZE) {
                if (ev.w >= 360 && ev.h >= 240 && ((int)ev.w != g_win_w || (int)ev.h != g_win_h)) {
                    ensure_fb((int)ev.w, (int)ev.h);
                    dirty = 1;
                }
            } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                switch (ev.code) {
                    case 1: g_tab = TAB_MANUALS; g_side_scroll = 0; break;
                    case 2: g_find_focus = 1; break;
                    case 3: open_manual_idx(g_cur_doc_idx, g_page - 1, 1); break;
                    case 4: open_manual_idx(g_cur_doc_idx, g_page + 1, 1); break;
                    case 5: g_tab = TAB_OUTLINE; g_side_scroll = 0; break;
                    case 6: zoom_step(-1); break;
                    case 7: zoom_step(1); break;
                    case 8: launch_in_amigapdf(); break;
                    case 9: (void)amiga_wb_print_window(win, g_doc ? g_doc->title : "AiXHelp", AH_BAR_H, (unsigned long)(g_win_h - AH_BAR_H - AH_STATUS_H)); break;
                    default: break;
                }
                dirty = 1;
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                int mn = (int)(ev.code & 0x1FU);
                int it = (int)((ev.code >> 5) & 0x3FU);
                if (mn == 0) {
                    if (it == 0) { pdf_catalog_load(doc_dir, &g_cat); g_tab = TAB_MANUALS; }
                    else if (it == 1) launch_in_amigapdf();
                    else if (it == 2) (void)amiga_wb_print_window(win, g_doc ? g_doc->title : "AiXHelp", AH_BAR_H, (unsigned long)(g_win_h - AH_BAR_H - AH_STATUS_H));
                    else if (it == 3) running = 0;
                } else if (mn == 1) {
                    open_manual_idx(it, 0, 1);
                } else if (mn == 2) {
                    if (it == 0 && g_hist_pos > 0) { g_hist_pos--; open_manual_idx(g_hist[g_hist_pos].doc_idx, g_hist[g_hist_pos].page, 0); }
                    else if (it == 1 && g_hist_pos + 1 < g_hist_len) { g_hist_pos++; open_manual_idx(g_hist[g_hist_pos].doc_idx, g_hist[g_hist_pos].page, 0); }
                    else if (it == 2) open_manual_idx(g_cur_doc_idx, g_page - 1, 1);
                    else if (it == 3) open_manual_idx(g_cur_doc_idx, g_page + 1, 1);
                    else if (it == 4) { g_tab = TAB_OUTLINE; g_side_scroll = 0; }
                } else if (mn == 3) {
                    if (it == 0) { g_search_all = 1; g_find_focus = 1; }
                    else if (it == 1) { g_search_all = 0; g_find_focus = 1; }
                    else if (it == 2 && g_num_hits > 0) {
                        g_cur_hit = (g_cur_hit + 1) % g_num_hits;
                        open_manual_idx(g_hits[g_cur_hit].doc_idx, g_hits[g_cur_hit].page_idx, 1);
                    } else if (it == 3) { g_query[0] = '\0'; g_num_hits = 0; g_cur_hit = -1; }
                } else if (mn == 4) {
                    if (it == 0) {
                        (void)amiga_clip_write_ex(0, g_query, (unsigned long)strlen(g_query), 0, "AiXHelp");
                        g_query[0] = '\0';
                    } else if (it == 1) {
                        const char *txt = g_query[0] ? g_query : (g_doc ? g_doc->title : "AmI x64 Help");
                        (void)amiga_clip_write_ex(0, txt, (unsigned long)strlen(txt), 0, "AiXHelp");
                    } else if (it == 2) {
                        char clip[96];
                        int n = amiga_clip_read(0, clip, sizeof(clip) - 1);
                        if (n > 0) {
                            clip[n] = '\0';
                            copy_str(g_query, sizeof(g_query), clip);
                            run_search(g_query);
                        }
                    }
                }
                dirty = 1;
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                int fw = g_win_w - 600; if (fw < 100) fw = 100; if (fw > 380) fw = 380;
                int scope_x = 114 + fw + 8;
                int sbtn_x = scope_x + 126;
                int vy = AH_BAR_H, vh = g_win_h - AH_BAR_H - AH_STATUS_H;
                int vx = AH_SIDE_W, vw = g_win_w - AH_SIDE_W;
                if (ev.y < AH_BAR_H) {
                    if (ev.x >= 114 && ev.x < 114 + fw) g_find_focus = 1;
                    else if (ev.x >= scope_x && ev.x < scope_x + 118) g_search_all = !g_search_all;
                    else if (ev.x >= sbtn_x && ev.x < sbtn_x + 68) { run_search(g_query); g_find_focus = 0; }
                    else g_find_focus = 0;
                } else if (ev.x < AH_SIDE_W) {
                    if (ev.y < AH_BAR_H + 26) {
                        int t = ev.x / (AH_SIDE_W / 3);
                        if (t >= 0 && t < 3) { g_tab = t; g_side_scroll = 0; }
                    } else if (g_tab == TAB_MANUALS) {
                        int idx = g_side_scroll + (ev.y - AH_BAR_H - 30) / 48;
                        if (idx >= 0 && idx < g_cat.count) open_manual_idx(idx, 0, 1);
                    } else if (g_tab == TAB_OUTLINE && g_doc) {
                        int idx = g_side_scroll + (ev.y - AH_BAR_H - 30) / 22;
                        if (idx >= 0 && idx < g_doc->num_outlines) open_manual_idx(g_cur_doc_idx, g_doc->outlines[idx].page_idx, 1);
                    } else if (g_tab == TAB_SEARCH) {
                        int idx = g_side_scroll + (ev.y - AH_BAR_H - 30) / 42;
                        if (idx >= 0 && idx < g_num_hits) {
                            g_cur_hit = idx;
                            open_manual_idx(g_hits[idx].doc_idx, g_hits[idx].page_idx, 1);
                        }
                    }
                } else if (ev.y < vy + vh) {
                    g_find_focus = 0;
                    if (g_doc && g_last_m.doc_pixel_h > vh && ev.x >= vx + vw - AH_SB_THICK) {
                        int max_sy = g_last_m.doc_pixel_h - vh;
                        g_scroll_y = ((ev.y - vy) * max_sy) / (vh > 1 ? vh : 1);
                    } else if (g_doc && g_last_m.doc_pixel_w > vw && ev.y >= vy + vh - AH_SB_THICK) {
                        int max_sx = g_last_m.doc_pixel_w - vw;
                        g_scroll_x = ((ev.x - vx) * max_sx) / (vw > 1 ? vw : 1);
                    } else if (g_doc) {
                        int tgt = pdf_hit_link(g_doc, g_page, &g_last_m, ev.x, ev.y);
                        if (tgt >= 0) open_manual_idx(g_cur_doc_idx, tgt, 1);
                    }
                }
                dirty = 1;
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                char c = (char)ev.code;
                if (g_find_focus) {
                    if (c == 27) g_find_focus = 0;
                    else if (c == '\r' || c == '\n') { run_search(g_query); g_find_focus = 0; }
                    else if (c == 8 || c == 127) { size_t l = strlen(g_query); if (l) g_query[l - 1] = '\0'; }
                    else if (c >= 32 && c < 127 && strlen(g_query) + 1 < sizeof(g_query)) {
                        size_t l = strlen(g_query); g_query[l] = c; g_query[l + 1] = '\0';
                    }
                    dirty = 1;
                } else {
                    if (c == 'q' || c == 'Q' || c == 27) running = 0;
                    else if (c == '/') g_find_focus = 1;
                    else if (c == 'j' || c == 'J') g_scroll_y += 40;
                    else if (c == 'k' || c == 'K') g_scroll_y -= 40;
                    else if (c == 'h' || c == 'H') g_scroll_x -= 40;
                    else if (c == 'l' || c == 'L') g_scroll_x += 40;
                    else if (c == ']') open_manual_idx(g_cur_doc_idx, g_page + 1, 1);
                    else if (c == '[') open_manual_idx(g_cur_doc_idx, g_page - 1, 1);
                    else if (c == '+' || c == '=') zoom_step(1);
                    else if (c == '-') zoom_step(-1);
                    dirty = 1;
                }
            }
        }
        if (hold_ms > 0 && (int)(now_ms() - t0) >= hold_ms) running = 0;
    }

    if (rx_port >= 0) amiga_rexx_port_close(rx_port);
    amiga_wb_win_close(win);
    pdf_doc_close(g_doc);
    free(g_fb);
    return 0;
}
