#define _GNU_SOURCE
#include "aw_common.h"
#include "aw_media.h"
#include "aw_url.h"

#include <ctype.h>
#include <errno.h>
#include <malloc.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <amigaos68k/amiga_lvo.h>
#include "aw_fast_ascii.h"

#define AW_HOME_URL "https://www.google.com/"

static uint32_t g_monotonic_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

void aw_log_console(aw_app_t *app, char level, const char *msg) {
    if (!msg) return;
    printf("[AW-CON %c] %s\n", level, msg);
    fflush(stdout);
    if (!app) return;
    if (app->console_count >= AW_MAX_CONSOLE) {
        memmove(app->console, app->console + 1, sizeof(aw_console_entry_t) * (AW_MAX_CONSOLE - 1));
        app->console_count = AW_MAX_CONSOLE - 1;
    }
    aw_console_entry_t *e = &app->console[app->console_count++];
    e->level = level;
    snprintf(e->text, sizeof(e->text), "%s", msg);
    app->dirty = true;
}

void aw_log_net(aw_app_t *app, const char *method, const char *url,
                long status, const char *proto, const char *enc, size_t bytes, uint32_t ms) {
    if (!app) return;
    if (app->netlog_count >= AW_MAX_NETLOG) {
        memmove(app->netlog, app->netlog + 1, sizeof(aw_netlog_entry_t) * (AW_MAX_NETLOG - 1));
        app->netlog_count = AW_MAX_NETLOG - 1;
    }
    aw_netlog_entry_t *e = &app->netlog[app->netlog_count++];
    snprintf(e->method, sizeof(e->method), "%s", method ? method : "GET");
    snprintf(e->url, sizeof(e->url), "%s", url ? url : "");
    e->status = status;
    snprintf(e->proto, sizeof(e->proto), "%s", proto ? proto : "");
    snprintf(e->enc, sizeof(e->enc), "%s", enc ? enc : "identity");
    e->bytes = bytes;
    e->ms = ms;
    app->dirty = true;
}

void aw_refresh_downloads_dir(aw_app_t *app) {
    if (!app) return;
    if (amiga_downloads_get_dir(app->downloads_dir_amiga, sizeof(app->downloads_dir_amiga), 0) != 0) {
        strcpy(app->downloads_dir_amiga, "SYS:Downloads");
    }
    if (amiga_downloads_get_dir(app->downloads_dir_posix, sizeof(app->downloads_dir_posix), 1) != 0) {
        strcpy(app->downloads_dir_posix, "/sys/Downloads");
    }
}

void aw_resolve_url(const char *base, const char *rel, char *out, size_t cap) {
    aw_url_resolve(base, rel, out, cap);
}

void aw_collect_mem_stats(aw_app_t *app, aw_mem_stats_t *st) {
    memset(st, 0, sizeof(*st));
    st->app_struct_bytes = sizeof(aw_app_t);
    if (app) {
        for (int i = 0; i < app->tab_count; i++) {
            aw_tab_t *t = &app->tabs[i];
            st->arena_doc_bytes += t->doc_arena.total_bytes;
            st->arena_layout_bytes += t->layout_arena.total_bytes;
            st->array_bytes += (size_t)t->node_cap * sizeof(aw_dom_node_t) +
                               (size_t)t->rule_cap * sizeof(aw_css_rule_t) +
                               (size_t)t->box_cap * sizeof(aw_layout_box_t) +
                               (size_t)t->hist_cap * sizeof(char *);
            if (t->history) {
                for (int h = 0; h < t->hist_len; h++) {
                    if (t->history[h]) st->array_bytes += strlen(t->history[h]) + 1U;
                }
            }
            st->total_nodes += t->node_count;
            st->total_rules += t->rule_count;
            st->total_boxes += t->box_count;
            if (i != app->active_tab && !t->layout_valid) st->inactive_shed++;
        }
        st->img_cache_bytes = app->img_cache_bytes;
        st->img_hits = app->img_cache_hits;
        st->img_evictions = app->img_cache_evictions;
        for (int i = 0; i < AW_IMG_CACHE_SLOTS; i++) {
            if (app->img_cache[i].argb) st->img_slots_used++;
        }
        st->http_cache_bytes = app->http_cache_bytes;
        st->http_hits = app->http_cache_hits;
        st->http_misses = app->http_cache_misses;
        st->http_evictions = app->http_cache_evictions;
        for (int i = 0; i < AW_HTTP_CACHE_SLOTS; i++) {
            if (app->http_cache[i].body) st->http_slots_used++;
        }
        st->last_render_ms = app->last_render_ms;
        st->last_blit_ms = app->last_blit_ms;
        st->exec_free_bytes = app->exec_free_bytes;
        st->hmem_total_mib = app->hmem_total_mib;
        st->hmem_free_mib = app->hmem_free_mib;
        st->rad_count = app->rad_count;
        st->rad_hits = app->rad_cache_hits;
    }
    aw_glyph_cache_stats(&st->glyph_hits, &st->glyph_misses, &st->glyph_cache_bytes);
    struct mallinfo2 mi = mallinfo2();
    st->heap_used = mi.uordblks;
    st->heap_free = mi.fordblks;
    st->mmap_bytes = mi.hblkhd;
}

void aw_trim_memory(aw_app_t *app, bool clear_images) {
    if (!app) return;
    for (int i = 0; i < app->tab_count; i++) {
        if (i != app->active_tab) aw_tab_shed_layout(&app->tabs[i]);
    }
    if (clear_images) {
        aw_img_cache_clear(app);
        aw_http_cache_clear(app);
        aw_glyph_cache_clear();
    }
    malloc_trim(0);
    app->dirty = true;
}

void aw_print_mem_stats(aw_app_t *app) {
    aw_mem_stats_t ms;
    aw_collect_mem_stats(app, &ms);
    printf("[AMIGAWEB-MEM] struct=%lu arena=%lu nodes=%d boxes=%d img_cache=%lu http_cache=%lu glyph_cache=%lu heap_used=%lu mmap=%lu free_pool=%lu\n",
           (unsigned long)ms.app_struct_bytes,
           (unsigned long)(ms.arena_doc_bytes + ms.arena_layout_bytes),
           ms.total_nodes, ms.total_boxes,
           (unsigned long)ms.img_cache_bytes,
           (unsigned long)ms.http_cache_bytes,
           (unsigned long)ms.glyph_cache_bytes,
           (unsigned long)ms.heap_used,
           (unsigned long)ms.mmap_bytes,
           (unsigned long)ms.heap_free);
    fflush(stdout);
}

static void aw_tab_push_hist(aw_tab_t *tab, const char *url) {
    if (!tab || !url || !url[0]) return;
    if (tab->hist_pos > 0 && tab->hist_pos <= tab->hist_len) {
        tab->hist_scroll[tab->hist_pos - 1] = tab->scroll_y;
    }
    if (tab->hist_pos < tab->hist_len) {
        for (int i = tab->hist_pos; i < tab->hist_len; i++) {
            free(tab->history[i]);
            tab->history[i] = NULL;
            tab->hist_scroll[i] = 0;
        }
        tab->hist_len = tab->hist_pos;
    }
    if (tab->hist_len >= AW_MAX_HISTORY) {
        free(tab->history[0]);
        memmove(tab->history, tab->history + 1, sizeof(char *) * (AW_MAX_HISTORY - 1));
        memmove(tab->hist_scroll, tab->hist_scroll + 1, sizeof(int) * (AW_MAX_HISTORY - 1));
        tab->hist_len = AW_MAX_HISTORY - 1;
    }
    if (tab->hist_len >= tab->hist_cap) {
        int nc = tab->hist_cap ? tab->hist_cap * 2 : 8;
        if (nc > AW_MAX_HISTORY) nc = AW_MAX_HISTORY;
        char **nh = (char **)realloc(tab->history, (size_t)nc * sizeof(char *));
        if (!nh) return;
        tab->history = nh;
        tab->hist_cap = nc;
    }
    tab->history[tab->hist_len] = strdup(url);
    tab->hist_scroll[tab->hist_len] = 0;
    tab->hist_len++;
    tab->hist_pos = tab->hist_len;
}

void aw_tab_switch(aw_app_t *app, int idx) {
    if (!app || idx < 0 || idx >= app->tab_count || idx == app->active_tab) return;
    if (app->low_mem) aw_tab_shed_layout(&app->tabs[app->active_tab]);
    app->active_tab = idx;
    app->hover_url[0] = 0;
    app->sb_dragging = false;
    app->find_box_idx = -1;
    aw_tab_t *t = &app->tabs[idx];
    if ((!t->layout_valid || t->layout_vw != app->win_w) && t->node_count > 0) {
        aw_layout_tab(app, t, app->win_w);
    }
    if (app->show_find && app->find_query[0]) aw_find_update(app, false);
    if (app->low_mem) malloc_trim(0);
    if (app->wb_win >= 0) {
        char wt[160];
        snprintf(wt, sizeof(wt), "AmigaWeb - %.140s", t->title[0] ? t->title : t->url);
        amiga_wb_win_set_title(app->wb_win, wt);
    }
    app->dirty = true;
}

int aw_tab_new(aw_app_t *app, const char *url) {
    if (app->tab_count >= AW_MAX_TABS) return app->active_tab;
    if (app->tab_count > 0 && app->low_mem) aw_tab_shed_layout(&app->tabs[app->active_tab]);
    int idx = app->tab_count++;
    aw_tab_t *t = &app->tabs[idx];
    memset(t, 0, sizeof(*t));
    t->used = true;
    strcpy(t->title, "New Tab");
    app->active_tab = idx;
    app->hover_url[0] = 0;
    app->sb_dragging = false;
    app->find_box_idx = -1;
    if (url && url[0]) aw_navigate(app, t, url, true);
    app->dirty = true;
    return idx;
}

void aw_tab_close(aw_app_t *app, int idx) {
    if (app->tab_count <= 1 || idx < 0 || idx >= app->tab_count) return;
    aw_tab_free_all(&app->tabs[idx]);
    for (int i = idx; i < app->tab_count - 1; i++) app->tabs[i] = app->tabs[i + 1];
    memset(&app->tabs[app->tab_count - 1], 0, sizeof(aw_tab_t));
    app->tab_count--;
    if (app->active_tab >= app->tab_count) app->active_tab = app->tab_count - 1;
    app->hover_url[0] = 0;
    app->sb_dragging = false;
    app->find_box_idx = -1;
    aw_tab_t *cur = &app->tabs[app->active_tab];
    if ((!cur->layout_valid || cur->layout_vw != app->win_w) && cur->node_count > 0) {
        aw_layout_tab(app, cur, app->win_w);
    }
    if (app->show_find && app->find_query[0]) aw_find_update(app, false);
    if (app->wb_win >= 0) {
        char wt[160];
        snprintf(wt, sizeof(wt), "AmigaWeb - %.140s", cur->title[0] ? cur->title : cur->url);
        amiga_wb_win_set_title(app->wb_win, wt);
    }
    malloc_trim(0);
    app->dirty = true;
}

static void aw_spawn_helper(const char *bin, const char *arg) {
    pid_t pid = fork();
    if (pid == 0) {
        if (arg && arg[0]) execl(bin, bin, arg, (char *)NULL);
        else execl(bin, bin, (char *)NULL);
        _exit(127);
    }
}

static bool aw_ext_is(const char *url, const char *ext) {
    size_t ul = strlen(url), el = strlen(ext);
    return ul >= el && strcasecmp(url + ul - el, ext) == 0;
}

/* Cooperative multitasking pump called during curl transfers and layout/image loading.
 * Keeps the mouse pointer, close gadget, Esc-to-stop, and other Workbench apps responsive. */
int aw_ui_pump_load(aw_app_t *app, int pct, unsigned long dl_now,
                    unsigned long dl_total, const char *stage) {
    if (!app) return 0;
    if (stage && stage[0]) snprintf(app->load_stage, sizeof(app->load_stage), "%s", stage);
    if (pct >= 0) app->load_pct = (pct > 100) ? 100 : pct;
    if (dl_now > 0 || dl_total > 0) {
        app->load_dl_now = dl_now;
        app->load_dl_total = dl_total;
    }
    app->load_phase++;

    /* Pump pending Intuition events non-reentrantly */
    if (app->wb_win >= 0) {
        amiga_wb_event_t ev;
        for (int i = 0; i < 8; i++) {
            if (amiga_wb_win_poll_event(app->wb_win, &ev, 0) <= 0) break;
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                app->running = false;
                app->load_cancel = true;
            } else if (ev.type == AMIGA_WB_EV_KEY && ev.code == 27) {
                app->load_cancel = true;
            }
        }
    }

    /* Throttled status/progress bar repaint (~450ms) to avoid full-frame blit overhead during transfers */
    uint32_t now = g_monotonic_ms();
    if (app->fb && app->wb_win >= 0 && app->load_active &&
        (now - app->load_last_paint_ms) >= 450U) {
        app->load_last_paint_ms = now;
        aw_render_status_bar(app, app->last_render_ms);
        amiga_wb_win_blit(app->wb_win, app->fb, (unsigned long)app->win_w, (unsigned long)app->win_h);
    }

    /* Cooperatively yield CPU so Workbench pointer and background apps run smoothly */
    usleep(2000);
    return app->load_cancel ? 1 : 0;
}

static int aw_navigate_ex(aw_app_t *app, aw_tab_t *tab, const char *url, bool push_hist,
                          const char *method, const char *post_body, size_t post_len) {
    if (!tab || !url || !url[0]) return -1;
    bool is_post = (method && strcasecmp(method, "POST") == 0);
    char norm_url[AW_MAX_URL];
    if (!strstr(url, "://") &&
        strncasecmp(url, "SYS:", 4) != 0 &&
        strncasecmp(url, "RAM:", 4) != 0 &&
        strncasecmp(url, "RAD:", 4) != 0 &&
        strncasecmp(url, "RAD0:", 5) != 0 &&
        strncasecmp(url, "RAD1:", 5) != 0 &&
        strncasecmp(url, "RAD2:", 5) != 0 &&
        strncasecmp(url, "RAD3:", 5) != 0 &&
        strncasecmp(url, "GDRIVE:", 7) != 0 &&
        strncasecmp(url, "DH0:", 4) != 0 &&
        strncasecmp(url, "about:", 6) != 0 &&
        strncasecmp(url, "mailto:", 7) != 0 &&
        url[0] != '/') {
        snprintf(norm_url, sizeof(norm_url), "https://%s", url);
        url = norm_url;
    }
    snprintf(tab->url, sizeof(tab->url), "%s", url);
    if (push_hist && !is_post) aw_tab_push_hist(tab, url);

    /* Internal about: pages */
    if (strncasecmp(url, "about:", 6) == 0) {
        char *html = aw_about_page_html(app, url + 6);
        tab->is_tls = false;
        tab->last_status = 200;
        strcpy(tab->http_ver, "LOCAL");
        if (html) {
            aw_dom_parse_html(app, tab, html, strlen(html));
            free(html);
        }
        aw_layout_tab(app, tab, app->win_w);
        app->dirty = true;
        return 0;
    }

    /* Protocol handoff: mailto: -> AERION.1 ARexx / MAILTO: / /usr/bin/aerion */
    if (strncasecmp(url, "mailto:", 7) == 0) {
        char cmd[512], rbuf[128];
        rbuf[0] = '\0';
        snprintf(cmd, sizeof(cmd), "MAILTO %s", url);
        int sent = amiga_rexx_send("AERION.1", cmd, rbuf, sizeof(rbuf));
        if (sent != 0) {
            pid_t pid = fork();
            if (pid == 0) {
                execl("/usr/bin/aerion", "aerion", "--mailto", url, (char *)NULL);
                _exit(127);
            }
        }
        char html[1024];
        snprintf(html, sizeof(html),
                 "<html><head><title>MAILTO: Handoff</title></head>"
                 "<body style=\"background:#101c2e;color:#e8eef6\">"
                 "<h1>Aerion Mail</h1><div class=\"card\">"
                 "<p>Dispatched link: <b>%s</b></p>"
                 "<p>Route: %s</p>"
                 "<p>Handler: MAILTO: / MailtoHandler Commodity (Ctrl+Alt+E)</p></div></body></html>",
                 url, sent == 0 ? "AERION.1 ARexx Port" : "Launched /usr/bin/aerion --mailto");
        tab->is_tls = false;
        tab->last_status = 200;
        strcpy(tab->http_ver, "MAILTO");
        aw_dom_parse_html(app, tab, html, strlen(html));
        aw_layout_tab(app, tab, app->win_w);
        app->dirty = true;
        return 0;
    }

    /* Protocol handoff: irc://, ircs://, telnet:// */
    if (strncasecmp(url, "irc://", 6) == 0 || strncasecmp(url, "ircs://", 7) == 0) {
        aw_url_t u;
        aw_url_parse(url, &u);
        char html[1024];
        snprintf(html, sizeof(html),
                 "<html><head><title>IRC Handoff</title></head>"
                 "<body style=\"background:#101c2e;color:#e8eef6\">"
                 "<h1>AmigaWebIRC</h1><div class=\"card\">"
                 "<p>Server: %s:%u (%s)</p><p>Channel: %s</p>"
                 "<p>Launched /usr/bin/amigawebirc for live IRC session.</p></div></body></html>",
                 u.host[0] ? u.host : "irc.libera.chat", (unsigned)u.port,
                 u.is_tls ? "TLS" : "plain TCP", u.fragment[0] ? u.fragment : "#amiga");
        tab->is_tls = u.is_tls;
        tab->last_status = 200;
        strcpy(tab->http_ver, "IRC");
        aw_dom_parse_html(app, tab, html, strlen(html));
        aw_layout_tab(app, tab, app->win_w);
        if (!app->no_spawn && app->wb_win >= 0) aw_spawn_helper("/usr/bin/amigawebirc", url);
        app->dirty = true;
        return 0;
    }
    if (strncasecmp(url, "telnet://", 9) == 0) {
        aw_url_t u;
        aw_url_parse(url, &u);
        char html[1024];
        snprintf(html, sizeof(html),
                 "<html><head><title>Telnet Handoff</title></head>"
                 "<body style=\"background:#101c2e;color:#e8eef6\">"
                 "<h1>AmiTelnet</h1><div class=\"card\">"
                 "<p>Target: %s:%u</p>"
                 "<p>Run in Shell: AmiTelnet -p %u %s</p></div></body></html>",
                 u.host, (unsigned)u.port, (unsigned)u.port, u.host);
        tab->is_tls = false;
        tab->last_status = 200;
        strcpy(tab->http_ver, "TELNET");
        aw_dom_parse_html(app, tab, html, strlen(html));
        aw_layout_tab(app, tab, app->win_w);
        if (!app->no_spawn && app->wb_win >= 0) aw_spawn_helper("/usr/bin/amitelnet", url);
        app->dirty = true;
        return 0;
    }

    /* github://OWNER/REPO shortcut (validated via AmiWork github rules) */
    char api_url[AW_MAX_URL];
    if (strncasecmp(url, "github://", 9) == 0) {
        char clean[256];
        if (!aw_url_is_safe_github_repo(url + 9, clean, sizeof(clean))) {
            const char *eh = "<html><head><title>Invalid Repo</title></head><body><h1>Invalid github:// URL</h1><p>Use github://owner/repo</p></body></html>";
            aw_dom_parse_html(app, tab, eh, strlen(eh));
            aw_layout_tab(app, tab, app->win_w);
            app->dirty = true;
            return -1;
        }
        snprintf(api_url, sizeof(api_url), "https://api.github.com/repos/%s", clean);
        url = api_url;
    }

    app->load_active = true;
    app->load_cancel = false;
    app->load_pct = 0;
    app->load_dl_now = 0;
    app->load_dl_total = 0;
    app->load_last_paint_ms = 0;
    snprintf(app->load_stage, sizeof(app->load_stage), "Connecting");
    if (!tab->url[0]) snprintf(tab->url, sizeof(tab->url), "%s", url);
    if (app->fb && app->wb_win >= 0) {
        aw_render_frame(app);
        amiga_wb_win_blit(app->wb_win, app->fb, (unsigned long)app->win_w, (unsigned long)app->win_h);
        app->load_last_paint_ms = g_monotonic_ms();
    }

    uint32_t t_p0 = g_monotonic_ms();
    aw_net_resp_t resp;
    int rc = aw_net_fetch(app, url, is_post ? "POST" : "GET", post_body, post_len, &resp);
    uint32_t t_p1 = g_monotonic_ms();
    if (app->perf_stats) {
        fprintf(stderr, "[AMIGAWEB-PHASE] net_ms=%u status=%ld bytes=%lu url=%s\n",
                (unsigned)(t_p1 - t_p0), resp.status, (unsigned long)resp.body_len, url);
        fflush(stderr);
    }
    tab->last_status = resp.status;
    if (rc != 0 || !resp.body || (strcasestr(url, "aminet.com") != NULL && resp.status == 403)) {
        app->load_active = false;
        app->load_pct = 0;
        app->load_cancel = false;
        fprintf(stderr, "[AMIGAWEB-ERR] fetch '%s' failed: status=%ld err='%s'\n",
                url, resp.status, resp.err);
        fflush(stderr);
        char err_html[1400];
        if (strcasestr(url, "aminet.com") != NULL) {
            snprintf(err_html, sizeof(err_html),
                     "<html><head><title>Aminet Notice</title></head>"
                     "<body style=\"background:#101c2e;color:#e8eef6\">"
                     "<h1>Aminet Official Site</h1>"
                     "<p>www.aminet.com returned HTTP %ld (not the official Aminet server).</p>"
                     "<p>The official Amiga software archive is at:</p>"
                     "<p><a href=\"https://aminet.net/\">https://aminet.net/</a></p>"
                     "</body></html>", resp.status);
        } else {
            snprintf(err_html, sizeof(err_html),
                     "<html><head><title>Load Error</title></head>"
                     "<body style=\"background:#1c1215;color:#fed7d7\">"
                     "<h1>Cannot Load Page</h1><p>%.256s</p><p>%.200s</p></body></html>",
                     url, resp.err[0] ? resp.err : "Network error");
        }
        aw_dom_parse_html(app, tab, err_html, strlen(err_html));
        aw_layout_tab(app, tab, app->win_w);
        aw_net_resp_free(&resp);
        app->dirty = true;
        return -1;
    }
    snprintf(tab->url, sizeof(tab->url), "%s", resp.final_url[0] ? resp.final_url : url);
    tab->is_tls = resp.is_tls;
    tab->last_status = resp.status;
    snprintf(tab->http_ver, sizeof(tab->http_ver), "%s", resp.http_ver);

    if (strstr(resp.content_type, "ftp-listing")) {
        char *html = aw_ftp_listing_to_html(tab->url, (const char *)resp.body, resp.body_len);
        if (html) { aw_dom_parse_html(app, tab, html, strlen(html)); free(html); }
    } else if (strstr(resp.content_type, "markdown") || aw_ext_is(tab->url, ".md") || aw_ext_is(tab->url, ".markdown")) {
        char *html = aw_markdown_to_html((const char *)resp.body, resp.body_len, tab->url);
        if (html) { aw_dom_parse_html(app, tab, html, strlen(html)); free(html); }
    } else if (strstr(resp.content_type, "json") || aw_ext_is(tab->url, ".json")) {
        char *html = aw_json_to_html((const char *)resp.body, resp.body_len, tab->url);
        if (html) { aw_dom_parse_html(app, tab, html, strlen(html)); free(html); }
    } else if (strstr(resp.content_type, "pdf") || aw_ext_is(tab->url, ".pdf") ||
               (resp.body_len >= 5 && memcmp(resp.body, "%PDF-", 5) == 0)) {
        char *html = aw_pdf_to_html(app, resp.body, resp.body_len, tab->url);
        if (html) { aw_dom_parse_html(app, tab, html, strlen(html)); free(html); }
    } else if (strstr(resp.content_type, "csv") || aw_ext_is(tab->url, ".csv")) {
        char *html = aw_csv_to_html((const char *)resp.body, resp.body_len, ',', tab->url);
        if (html) { aw_dom_parse_html(app, tab, html, strlen(html)); free(html); }
    } else if (strstr(resp.content_type, "tab-separated") || aw_ext_is(tab->url, ".tsv")) {
        char *html = aw_csv_to_html((const char *)resp.body, resp.body_len, '\t', tab->url);
        if (html) { aw_dom_parse_html(app, tab, html, strlen(html)); free(html); }
    } else if (aw_ext_is(tab->url, ".docx") || aw_ext_is(tab->url, ".xlsx") ||
               aw_ext_is(tab->url, ".pptx") || aw_ext_is(tab->url, ".rtf") ||
               aw_ext_is(tab->url, ".sqlite") || aw_ext_is(tab->url, ".sqlite3") ||
               aw_ext_is(tab->url, ".db") || aw_ext_is(tab->url, ".yaml") ||
               aw_ext_is(tab->url, ".yml") || aw_ext_is(tab->url, ".toml") ||
               aw_ext_is(tab->url, ".woff") || aw_ext_is(tab->url, ".woff2") ||
               aw_ext_is(tab->url, ".mht") || aw_ext_is(tab->url, ".mhtml") ||
               aw_ext_is(tab->url, ".zip") || aw_ext_is(tab->url, ".lha") ||
               aw_ext_is(tab->url, ".7z") || aw_ext_is(tab->url, ".tar") ||
               aw_ext_is(tab->url, ".gz") || aw_ext_is(tab->url, ".bz2") ||
               aw_ext_is(tab->url, ".xz") || aw_ext_is(tab->url, ".rar")) {
        char lp[AW_MAX_URL];
        bool is_local = (strcmp(resp.http_ver, "LOCAL") == 0);
        if (is_local) {
            aw_map_local_path(tab->url, lp, sizeof(lp));
        } else {
            snprintf(lp, sizeof(lp), "/ram/.aw_dt_tmp");
            FILE *fp = fopen(lp, "wb");
            if (fp) { (void)fwrite(resp.body, 1, resp.body_len, fp); fclose(fp); }
        }
        amiga_dt_info_t dti;
        memset(&dti, 0, sizeof(dti));
        char *dt_txt = (char *)malloc(65536U);
        char *html = NULL;
        if (dt_txt && amiga_dt_decode_text(lp, &dti, dt_txt, 65536U) >= 0 && dti.base_name[0]) {
            html = aw_dt_to_html(tab->url, dti.base_name, dt_txt);
        }
        free(dt_txt);
        if (!is_local) remove(lp);
        if (html) { aw_dom_parse_html(app, tab, html, strlen(html)); free(html); }
        else { aw_dom_parse_html_cs(app, tab, (const char *)resp.body, resp.body_len, resp.content_type); }
    } else if (strncasecmp(resp.content_type, "video/", 6) == 0 ||
               strcasestr(tab->url, ".mp4") || strcasestr(tab->url, ".webm") ||
               strcasestr(tab->url, ".avi") || strcasestr(tab->url, ".mpg")) {
        char wrap[1024];
        snprintf(wrap, sizeof(wrap),
                 "<html><head><title>Video Player</title></head>"
                 "<body style='background:#0f172a;color:#e2e8f0;padding:16px;font-family:sans-serif'>"
                 "<h3 style='margin:0 0 10px 0'>Video Player</h3>"
                 "<video controls width='480' src=\"%.500s\"></video></body></html>",
                 tab->url);
        aw_dom_parse_html(app, tab, wrap, strlen(wrap));
    } else if (strncasecmp(resp.content_type, "audio/", 6) == 0 ||
               strcasestr(tab->url, ".mp3") || strcasestr(tab->url, ".flac") ||
               strcasestr(tab->url, ".ogg") || strcasestr(tab->url, ".wav") ||
               strcasestr(tab->url, ".8svx")) {
        char wrap[1024];
        snprintf(wrap, sizeof(wrap),
                 "<html><head><title>Audio Player</title></head>"
                 "<body style='background:#0f172a;color:#e2e8f0;padding:16px;font-family:sans-serif'>"
                 "<h3 style='margin:0 0 10px 0'>Audio Player</h3>"
                 "<audio controls src=\"%.500s\"></audio></body></html>",
                 tab->url);
        aw_dom_parse_html(app, tab, wrap, strlen(wrap));
    } else if (strstr(resp.content_type, "svg") && !(resp.body_len >= 2 && resp.body[0] == 0x1FU && resp.body[1] == 0x8BU)) {
        size_t wcap = resp.body_len + 256U;
        char *wrap = (char *)malloc(wcap);
        if (wrap) {
            snprintf(wrap, wcap, "<html><head><title>SVG Viewer</title></head><body>%s</body></html>",
                     (const char *)resp.body);
            aw_dom_parse_html(app, tab, wrap, strlen(wrap));
            free(wrap);
        }
    } else if (strncasecmp(resp.content_type, "image/", 6) == 0 ||
               strcasestr(tab->url, ".svgz") || strcasestr(tab->url, ".tif") ||
               strcasestr(tab->url, ".tiff") || strcasestr(tab->url, ".ico") ||
               strcasestr(tab->url, ".webp") || strcasestr(tab->url, ".gif")) {
        char wrap[1024];
        snprintf(wrap, sizeof(wrap),
                 "<html><head><title>Image Viewer</title></head><body><img src=\"%.500s\"></body></html>",
                 tab->url);
        aw_dom_parse_html(app, tab, wrap, strlen(wrap));
    } else if (strstr(resp.content_type, "html")) {
        uint32_t t_pa0 = g_monotonic_ms();
        aw_dom_parse_html_cs(app, tab, (const char *)resp.body, resp.body_len, resp.content_type);
        uint32_t t_pa1 = g_monotonic_ms();
        if (app->perf_stats) {
            fprintf(stderr, "[AMIGAWEB-PHASE] parse_ms=%u nodes=%d rules=%d\n",
                    (unsigned)(t_pa1 - t_pa0), tab->node_count, tab->rule_count);
            fflush(stderr);
        }
        aw_run_page_scripts(app, tab);
        uint32_t t_js1 = g_monotonic_ms();
        if (app->perf_stats) {
            fprintf(stderr, "[AMIGAWEB-PHASE] js_ms=%u\n", (unsigned)(t_js1 - t_pa1));
            fflush(stderr);
        }
    } else {
        char sniff[2049];
        size_t slen = resp.body_len < 2048U ? resp.body_len : 2048U;
        memcpy(sniff, resp.body, slen);
        sniff[slen] = '\0';
        if (strcasestr(sniff, "<html") != NULL || strcasestr(sniff, "<!doctype") != NULL) {
            uint32_t t_pa0 = g_monotonic_ms();
            aw_dom_parse_html_cs(app, tab, (const char *)resp.body, resp.body_len, resp.content_type);
            uint32_t t_pa1 = g_monotonic_ms();
            if (app->perf_stats) {
                fprintf(stderr, "[AMIGAWEB-PHASE] parse_ms=%u nodes=%d rules=%d\n",
                        (unsigned)(t_pa1 - t_pa0), tab->node_count, tab->rule_count);
                fflush(stderr);
            }
            aw_run_page_scripts(app, tab);
            uint32_t t_js1 = g_monotonic_ms();
            if (app->perf_stats) {
                fprintf(stderr, "[AMIGAWEB-PHASE] js_ms=%u\n", (unsigned)(t_js1 - t_pa1));
                fflush(stderr);
            }
        } else {
            size_t esc_extra = 0;
            for (size_t i = 0; i < resp.body_len; i++) {
                uint8_t ch = resp.body[i];
                if (ch == '&') esc_extra += 4;
                else if (ch == '<' || ch == '>') esc_extra += 3;
            }
            size_t wcap = resp.body_len + esc_extra + AW_MAX_URL + 256U;
            char *wrap = (char *)malloc(wcap);
            if (wrap) {
                size_t pos = (size_t)snprintf(wrap, wcap,
                    "<html><head><title>%.160s</title></head><body><pre>", url);
                for (size_t i = 0; i < resp.body_len && pos + 8 < wcap; i++) {
                    uint8_t ch = resp.body[i];
                    if (ch == '&') { memcpy(wrap + pos, "&amp;", 5); pos += 5; }
                    else if (ch == '<') { memcpy(wrap + pos, "&lt;", 4); pos += 4; }
                    else if (ch == '>') { memcpy(wrap + pos, "&gt;", 4); pos += 4; }
                    else if (ch == 0) continue;
                    else wrap[pos++] = (char)ch;
                }
                if (pos + 24 < wcap) {
                    memcpy(wrap + pos, "</pre></body></html>", 20);
                    pos += 20;
                }
                wrap[pos] = '\0';
                aw_dom_parse_html(app, tab, wrap, pos);
                free(wrap);
            }
        }
    }
    aw_net_resp_free(&resp);
    app->hover_url[0] = 0;
    app->find_box_idx = -1;
    tab->scroll_y = 0;
    uint32_t t_lo0 = g_monotonic_ms();
    aw_ui_pump_load(app, 70, 0, 0, "Layout");
    app->load_in_layout = true;
    aw_layout_tab(app, tab, app->win_w);
    app->load_in_layout = false;
    uint32_t t_lo1 = g_monotonic_ms();
    if (app->perf_stats) {
        fprintf(stderr, "[AMIGAWEB-PHASE] layout_ms=%u boxes=%d\n",
                (unsigned)(t_lo1 - t_lo0), tab->box_count);
        fflush(stderr);
    }
    if (app->show_find && app->find_query[0]) aw_find_update(app, false);
    malloc_trim(0);
    if (app->wb_win >= 0) {
        char wt[160];
        snprintf(wt, sizeof(wt), "AmigaWeb - %.140s", tab->title[0] ? tab->title : tab->url);
        amiga_wb_win_set_title(app->wb_win, wt);
    }
    app->load_active = false;
    app->load_pct = 100;
    app->load_cancel = false;
    app->dirty = true;
    return 0;
}

static void aw_url_encode(const char *src, char *out, size_t cap) {
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)src; *p && o + 4 < cap; p++) {
        unsigned char c = *p;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
            out[o++] = (char)c;
        } else if (c == ' ') {
            out[o++] = '+';
        } else {
            out[o++] = '%';
            out[o++] = hex[c >> 4];
            out[o++] = hex[c & 15];
        }
    }
    out[o] = 0;
}

int aw_navigate(aw_app_t *app, aw_tab_t *tab, const char *url, bool push_hist) {
    return aw_navigate_ex(app, tab, url, push_hist, "GET", NULL, 0);
}

static void aw_submit_form(aw_app_t *app, aw_tab_t *tab, int field_idx) {
    if (!tab || !tab->forms || field_idx < 0 || field_idx >= tab->form_count) return;
    int form_node = tab->forms[field_idx].form_node;
    bool is_post = (strcasecmp(tab->forms[field_idx].method, "POST") == 0);
    char base_action[AW_MAX_URL];
    aw_resolve_url(tab->url, tab->forms[field_idx].action[0] ? tab->forms[field_idx].action : "", base_action, sizeof(base_action));
    char query[AW_MAX_URL];
    query[0] = 0;
    bool first = true;
    for (int i = 0; i < tab->form_count; i++) {
        aw_form_field_t *ff = &tab->forms[i];
        if (ff->form_node != form_node || !ff->name[0]) continue;
        if (ff->is_submit && i != field_idx) continue;
        char en[96], ev[256];
        aw_url_encode(ff->name, en, sizeof(en));
        aw_url_encode(ff->value, ev, sizeof(ev));
        size_t ql = strlen(query);
        if (ql + 4 < sizeof(query)) {
            snprintf(query + ql, sizeof(query) - ql, "%s%s=%s", first ? "" : "&", en, ev);
            first = false;
        }
    }
    tab->focused_field = -1;
    if (is_post) {
        fprintf(stderr, "[AMIGAWEB-POST] url='%s' bytes=%lu\n", base_action, (unsigned long)strlen(query));
        fflush(stderr);
        aw_navigate_ex(app, tab, base_action, true, "POST", query, strlen(query));
        return;
    }
    char *hash = strchr(base_action, '#');
    char frag[128]; frag[0] = '\0';
    if (hash) {
        strncpy(frag, hash, sizeof(frag) - 1);
        frag[sizeof(frag) - 1] = '\0';
        *hash = '\0';
    }
    char target[AW_MAX_URL];
    snprintf(target, sizeof(target), "%s%s%s%s", base_action,
             strchr(base_action, '?') ? "&" : "?", query, frag);
    aw_navigate(app, tab, target, true);
}

static void aw_apply_mem_profile(aw_app_t *app, bool low, bool high) {
    app->low_mem = low;
    app->high_mem = high && !low;
    if (low) {
        app->max_nodes = AW_MAX_NODES_LOW;
        app->max_boxes = AW_MAX_BOXES_LOW;
        app->max_rules = AW_MAX_RULES_LOW;
        app->max_page_imgs = 12;
        app->img_cache_budget = AW_IMG_CACHE_LOW;
        app->http_cache_budget = AW_HTTP_CACHE_LOW;
        app->http_item_cap = AW_HTTP_CACHE_ITEM_LOW;
        app->js_mem_limit = 4U * 1024U * 1024U;
    } else if (high) {
        app->max_nodes = AW_MAX_NODES_HIGH;
        app->max_boxes = AW_MAX_BOXES_HIGH;
        app->max_rules = AW_MAX_RULES_HIGH;
        app->max_page_imgs = 40;
        app->img_cache_budget = AW_IMG_CACHE_HIGH;
        app->http_cache_budget = AW_HTTP_CACHE_HIGH;
        app->http_item_cap = AW_HTTP_CACHE_MAX_ITEM;
        app->js_mem_limit = 32U * 1024U * 1024U;
    } else {
        app->max_nodes = AW_MAX_NODES_DEF;
        app->max_boxes = AW_MAX_BOXES_DEF;
        app->max_rules = AW_MAX_RULES_DEF;
        app->max_page_imgs = 24;
        app->img_cache_budget = AW_IMG_CACHE_DEF;
        app->http_cache_budget = AW_HTTP_CACHE_DEF;
        app->http_item_cap = AW_HTTP_CACHE_ITEM_DEF;
        app->js_mem_limit = 16U * 1024U * 1024U;
    }
}

static void aw_set_toast(aw_app_t *app, const char *msg, uint32_t ms) {
    if (!app || !msg) return;
    snprintf(app->toast_msg, sizeof(app->toast_msg), "%s", msg);
    app->toast_until_ms = g_monotonic_ms() + (ms ? ms : 3500U);
    app->dirty = true;
}

static void aw_mkdir_p(const char *path) {
    if (!path || !path[0]) return;
    char tmp[320];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = 0;
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) { /* ignore intermediate errors */ }
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) { /* ignore */ }
}

#define AW_PREFS_DIR  "/sys/Prefs/Env-Archive/AmigaWeb"
#define AW_PREFS_FILE AW_PREFS_DIR "/prefs.ini"
#define AW_FAVS_FILE  AW_PREFS_DIR "/favourites.txt"

typedef struct aw_search_eng {
    const char *name;
    const char *tag;
    const char *url_prefix;
    const char *alias;
} aw_search_eng_t;

static const aw_search_eng_t g_search_engines[AW_SEARCH_COUNT] = {
    { "Google",     "G",   "https://www.google.com/search?q=",             "g" },
    { "DuckDuckGo", "DDG", "https://html.duckduckgo.com/html/?q=",         "ddg" },
    { "Aminet",     "AMN", "https://aminet.net/search?query=",             "aminet" },
    { "Wikipedia",  "W",   "https://en.wikipedia.org/w/index.php?search=", "wiki" },
};

const char *aw_search_engine_name(int idx) {
    if (idx < 0 || idx >= AW_SEARCH_COUNT) idx = 0;
    return g_search_engines[idx].name;
}

const char *aw_search_engine_tag(int idx) {
    if (idx < 0 || idx >= AW_SEARCH_COUNT) idx = 0;
    return g_search_engines[idx].tag;
}

static int aw_search_engine_from_name(const char *name) {
    if (!name || !name[0]) return -1;
    for (int i = 0; i < AW_SEARCH_COUNT; i++) {
        if (strcasecmp(name, g_search_engines[i].name) == 0 ||
            strcasecmp(name, g_search_engines[i].tag) == 0 ||
            strcasecmp(name, g_search_engines[i].alias) == 0) {
            return i;
        }
    }
    return -1;
}

#define AW_INTERNET_INI "/sys/Prefs/Env-Archive/Sys/internet.ini"

const char *aw_ua_profile_name(int ua_profile) {
    switch (ua_profile) {
        case 1: return "Chrome";
        case 2: return "Firefox";
        case 3: return "Edge";
        default: return "AmigaWeb";
    }
}

static int aw_ua_profile_from_name(const char *name) {
    if (!name || !name[0]) return -1;
    if (strcasecmp(name, "chrome") == 0 || strcmp(name, "1") == 0) return 1;
    if (strcasecmp(name, "firefox") == 0 || strcmp(name, "2") == 0) return 2;
    if (strcasecmp(name, "edge") == 0 || strcmp(name, "3") == 0) return 3;
    if (strcasecmp(name, "amigaweb") == 0 || strcasecmp(name, "native") == 0 || strcmp(name, "0") == 0) return 0;
    return -1;
}

const char *aw_user_agent_str(const aw_app_t *app) {
    int p = app ? app->ua_profile : 0;
    switch (p) {
        case 1: return "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";
        case 2: return "Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:133.0) Gecko/20100101 Firefox/133.0";
        case 3: return "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36 Edg/131.0.0.0";
        default: return "AmigaWeb/2.1 (AmI x64 v0.7; MC68060)";
    }
}

static void aw_prefs_save(const aw_app_t *app) {
    if (!app) return;
    aw_mkdir_p(AW_PREFS_DIR);
    FILE *fp = fopen(AW_PREFS_FILE, "wb");
    if (fp) {
        fprintf(fp, "SEARCH_ENGINE=%s\nZOOM=%d\nUSER_AGENT=%s\n",
                aw_search_engine_name(app->search_engine),
                app->zoom_pct ? app->zoom_pct : 100,
                aw_ua_profile_name(app->ua_profile));
        fclose(fp);
    }
}

static void aw_prefs_parse_file(aw_app_t *app, const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return;
    char line[320];
    while (fgets(line, sizeof(line), fp)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\r' || line[l - 1] == '\n' || line[l - 1] == ' ')) line[--l] = 0;
        if (strncasecmp(line, "SEARCH_ENGINE=", 14) == 0) {
            int idx = aw_search_engine_from_name(line + 14);
            if (idx >= 0) app->search_engine = idx;
        } else if (strncasecmp(line, "ZOOM=", 5) == 0) {
            int z = atoi(line + 5);
            if (z >= 80 && z <= 150) app->zoom_pct = z;
        } else if (strncasecmp(line, "USER_AGENT=", 11) == 0 || strncasecmp(line, "UA=", 3) == 0) {
            const char *v = (line[2] == '=') ? (line + 3) : (line + 11);
            int up = aw_ua_profile_from_name(v);
            if (up >= 0) app->ua_profile = up;
        } else if (strncasecmp(line, "HOME_URL=", 9) == 0 && line[9]) {
            snprintf(app->home_url, sizeof(app->home_url), "%s", line + 9);
        } else if (strncasecmp(line, "HTTP2=", 6) == 0) {
            app->use_http2 = (atoi(line + 6) != 0);
        } else if (strncasecmp(line, "FULL_CA=", 8) == 0) {
            app->use_full_ca = (atoi(line + 8) != 0);
        } else if (strncasecmp(line, "INSECURE_TLS=", 13) == 0) {
            app->insecure_tls = (atoi(line + 13) != 0);
        } else if (strncasecmp(line, "NO_CACHE=", 9) == 0) {
            app->no_cache = (atoi(line + 9) != 0);
        } else if (strncasecmp(line, "LOW_MEM=", 8) == 0) {
            if (atoi(line + 8) != 0) aw_apply_mem_profile(app, true, false);
        } else if (strncasecmp(line, "JS_ENGINE=", 10) == 0) {
            if (strcasecmp(line + 10, "mujs") == 0 || strcmp(line + 10, "1") == 0) app->js_engine = AW_JS_ENGINE_MUJS;
            else if (strcasecmp(line + 10, "off") == 0 || strcmp(line + 10, "2") == 0) app->js_engine = AW_JS_ENGINE_OFF;
            else app->js_engine = AW_JS_ENGINE_QJS;
        } else if (strncasecmp(line, "PROXY=", 6) == 0) {
            snprintf(app->net_proxy, sizeof(app->net_proxy), "%s", line + 6);
        } else if (strncasecmp(line, "DNS=", 4) == 0) {
            snprintf(app->net_dns, sizeof(app->net_dns), "%s", line + 4);
        } else if (strncasecmp(line, "CONNECT_TIMEOUT=", 16) == 0) {
            int t = atoi(line + 16);
            if (t >= 2 && t <= 60) app->net_connect_timeout = t;
        } else if (strncasecmp(line, "TIMEOUT=", 8) == 0) {
            int t = atoi(line + 8);
            if (t >= 5 && t <= 120) app->net_xfer_timeout = t;
        }
    }
    fclose(fp);
}

static void aw_prefs_load(aw_app_t *app) {
    if (!app) return;
    if (app->net_connect_timeout <= 0) app->net_connect_timeout = 15;
    if (app->net_xfer_timeout <= 0) app->net_xfer_timeout = 45;
    aw_prefs_parse_file(app, AW_PREFS_FILE);
    aw_prefs_parse_file(app, AW_INTERNET_INI);
}

static bool aw_is_search_input(const char *s, int default_eng, int *out_eng, const char **out_query) {
    if (!s || !s[0]) return false;
    *out_eng = (default_eng >= 0 && default_eng < AW_SEARCH_COUNT) ? default_eng : 0;
    *out_query = s;

    /* Explicit '?' prefix forces search */
    if (s[0] == '?') {
        const char *q = s + 1;
        while (*q == ' ' || *q == '\t') q++;
        if (!*q) return false;
        *out_query = q;
        return true;
    }

    /* Keyword prefixes: g, ddg, aminet, wiki */
    for (int i = 0; i < AW_SEARCH_COUNT; i++) {
        size_t al = strlen(g_search_engines[i].alias);
        if (strncasecmp(s, g_search_engines[i].alias, al) == 0 && s[al] == ' ') {
            const char *q = s + al + 1;
            while (*q == ' ' || *q == '\t') q++;
            if (*q) {
                *out_eng = i;
                *out_query = q;
                return true;
            }
        }
    }

    /* Explicit URL / AmigaDOS / internal scheme -> NOT a search */
    if (s[0] == '/' || strstr(s, "://") != NULL ||
        strncasecmp(s, "SYS:", 4) == 0 ||
        strncasecmp(s, "RAM:", 4) == 0 ||
        strncasecmp(s, "RAD:", 4) == 0 ||
        strncasecmp(s, "RAD0:", 5) == 0 ||
        strncasecmp(s, "RAD1:", 5) == 0 ||
        strncasecmp(s, "RAD2:", 5) == 0 ||
        strncasecmp(s, "RAD3:", 5) == 0 ||
        strncasecmp(s, "GDRIVE:", 7) == 0 ||
        strncasecmp(s, "DH0:", 4) == 0 ||
        strncasecmp(s, "about:", 6) == 0) {
        return false;
    }

    /* Contains whitespace -> search query */
    for (const char *p = s; *p; p++) {
        if (*p == ' ' || *p == '\t') return true;
    }

    /* localhost(:port|/...) -> URL */
    if (strncasecmp(s, "localhost", 9) == 0 &&
        (s[9] == 0 || s[9] == ':' || s[9] == '/')) {
        return false;
    }

    /* Contains dot (domain / filename) -> URL */
    if (strchr(s, '.') != NULL) return false;

    /* Bare dot-less word -> search query */
    return true;
}

static int aw_navigate_omnibox(aw_app_t *app, aw_tab_t *tab, const char *raw) {
    if (!app || !tab || !raw) return -1;
    char trimmed[AW_MAX_URL];
    while (*raw == ' ' || *raw == '\t') raw++;
    snprintf(trimmed, sizeof(trimmed), "%s", raw);
    size_t tl = strlen(trimmed);
    while (tl > 0 && (trimmed[tl - 1] == ' ' || trimmed[tl - 1] == '\t' || trimmed[tl - 1] == '\r' || trimmed[tl - 1] == '\n'))
        trimmed[--tl] = 0;
    if (!trimmed[0]) return -1;

    int eng = app->search_engine;
    const char *q = NULL;
    if (aw_is_search_input(trimmed, app->search_engine, &eng, &q)) {
        char enc[320];
        aw_url_encode(q, enc, sizeof(enc));
        char target[AW_MAX_URL];
        snprintf(target, sizeof(target), "%s%s", g_search_engines[eng].url_prefix, enc);
        printf("[AMIGAWEB-SEARCH] engine=%s query='%s' url='%s'\n",
               aw_search_engine_name(eng), q, target);
        fflush(stdout);
        char msg[128];
        snprintf(msg, sizeof(msg), "Searching %s for '%.80s'...", aw_search_engine_name(eng), q);
        aw_set_toast(app, msg, 3500U);
        return aw_navigate(app, tab, target, true);
    }
    return aw_navigate(app, tab, trimmed, true);
}

bool aw_is_favourite(const aw_app_t *app, const char *url) {
    if (!app || !url || !url[0]) return false;
    for (int i = 0; i < app->bookmark_count; i++) {
        if (strcasecmp(app->bookmarks[i][1], url) == 0) return true;
    }
    return false;
}

static void aw_favourites_save(const aw_app_t *app) {
    if (!app) return;
    aw_mkdir_p(AW_PREFS_DIR);
    FILE *fp = fopen(AW_FAVS_FILE, "wb");
    if (!fp) return;
    for (int i = 0; i < app->bookmark_count; i++) {
        fprintf(fp, "%s\t%s\n", app->bookmarks[i][0], app->bookmarks[i][1]);
    }
    fclose(fp);
}

static void aw_favourites_load(aw_app_t *app) {
    static const char *const def_bm[][2] = {
        { "Google",     "https://www.google.com/" },
        { "Welcome",    "SYS:Samples/welcome_web.html" },
        { "Aminet",     "https://aminet.net/" },
        { "DuckDuckGo", "https://html.duckduckgo.com/html/" },
        { "SVG Demo",   "SYS:Samples/Web/sample.svg" },
        { "Markdown",   "SYS:Samples/Web/sample.md" },
        { "SQLite",     "SYS:Samples/Web/sample.sqlite" },
        { "GDRIVE:",    "GDRIVE:" },
        { "Plugins",    "about:plugins" },
        { "Apps",       "about:apps" },
        { "Memory",     "about:memory" },
    };
    app->bookmark_count = 0;
    FILE *fp = fopen(AW_FAVS_FILE, "rb");
    if (fp) {
        char line[384];
        while (fgets(line, sizeof(line), fp) && app->bookmark_count < AW_MAX_BOOKMARKS) {
            size_t l = strlen(line);
            while (l > 0 && (line[l - 1] == '\r' || line[l - 1] == '\n')) line[--l] = 0;
            if (!line[0]) continue;
            char *sep = strchr(line, '\t');
            if (!sep) continue;
            *sep = 0;
            const char *t = line;
            const char *u = sep + 1;
            if (!u[0]) continue;
            snprintf(app->bookmarks[app->bookmark_count][0], sizeof(app->bookmarks[0][0]), "%s", t[0] ? t : u);
            snprintf(app->bookmarks[app->bookmark_count][1], sizeof(app->bookmarks[0][1]), "%s", u);
            app->bookmark_count++;
        }
        fclose(fp);
    }
    if (app->bookmark_count == 0) {
        for (size_t i = 0; i < sizeof(def_bm) / sizeof(def_bm[0]) && i < AW_MAX_BOOKMARKS; i++) {
            snprintf(app->bookmarks[i][0], sizeof(app->bookmarks[i][0]), "%s", def_bm[i][0]);
            snprintf(app->bookmarks[i][1], sizeof(app->bookmarks[i][1]), "%s", def_bm[i][1]);
            app->bookmark_count++;
        }
    }
}

static int aw_favourite_add(aw_app_t *app, const char *title, const char *url) {
    if (!app || !url || !url[0]) return -1;
    if (aw_is_favourite(app, url)) {
        aw_set_toast(app, "Already in Favourites", 2500U);
        return 0;
    }
    if (app->bookmark_count >= AW_MAX_BOOKMARKS) {
        aw_set_toast(app, "Favourites list full (max 16)", 3000U);
        return -1;
    }
    char clean_t[160];
    snprintf(clean_t, sizeof(clean_t), "%s", (title && title[0]) ? title : url);
    for (char *p = clean_t; *p; p++) {
        if (*p == '\t' || *p == '\r' || *p == '\n') *p = ' ';
    }
    int idx = app->bookmark_count++;
    snprintf(app->bookmarks[idx][0], sizeof(app->bookmarks[idx][0]), "%s", clean_t);
    snprintf(app->bookmarks[idx][1], sizeof(app->bookmarks[idx][1]), "%s", url);
    aw_favourites_save(app);
    printf("[AMIGAWEB-FAV] action=add title='%s' url='%s'\n", clean_t, url);
    fflush(stdout);
    char msg[128];
    snprintf(msg, sizeof(msg), "Added favourite: %.90s", clean_t);
    aw_set_toast(app, msg, 3000U);
    return 0;
}

static void aw_favourite_remove(aw_app_t *app, int idx) {
    if (!app || idx < 0 || idx >= app->bookmark_count) return;
    char old_t[160], old_u[160];
    snprintf(old_t, sizeof(old_t), "%s", app->bookmarks[idx][0]);
    snprintf(old_u, sizeof(old_u), "%s", app->bookmarks[idx][1]);
    for (int i = idx; i < app->bookmark_count - 1; i++) {
        memcpy(app->bookmarks[i][0], app->bookmarks[i + 1][0], sizeof(app->bookmarks[0][0]));
        memcpy(app->bookmarks[i][1], app->bookmarks[i + 1][1], sizeof(app->bookmarks[0][1]));
    }
    app->bookmark_count--;
    aw_favourites_save(app);
    printf("[AMIGAWEB-FAV] action=remove title='%s' url='%s'\n", old_t, old_u);
    fflush(stdout);
    char msg[128];
    snprintf(msg, sizeof(msg), "Removed favourite: %.90s", old_t);
    aw_set_toast(app, msg, 3000U);
}

static void aw_favourite_toggle(aw_app_t *app, const char *title, const char *url) {
    if (!app || !url || !url[0]) return;
    for (int i = 0; i < app->bookmark_count; i++) {
        if (strcasecmp(app->bookmarks[i][1], url) == 0) {
            aw_favourite_remove(app, i);
            return;
        }
    }
    aw_favourite_add(app, title, url);
}

static void aw_html_escape_write(FILE *fp, const char *s) {
    if (!s) return;
    for (const char *p = s; *p; p++) {
        if (*p == '&') fputs("&amp;", fp);
        else if (*p == '<') fputs("&lt;", fp);
        else if (*p == '>') fputs("&gt;", fp);
        else if (*p == '"') fputs("&quot;", fp);
        else fputc(*p, fp);
    }
}

static void aw_serialize_dom_node(FILE *fp, const aw_tab_t *tab, int idx, int depth) {
    if (!tab || idx < 0 || idx >= tab->node_count || depth > 48) return;
    const aw_dom_node_t *n = &tab->nodes[idx];
    if (n->is_text) {
        if (n->text && n->text[0]) aw_html_escape_write(fp, n->text);
        return;
    }
    const char *tag = (n->tag && n->tag[0]) ? n->tag : "div";
    if (strcasecmp(tag, "script") == 0) return;
    fprintf(fp, "<%s", tag);
    if (n->href && n->href[0]) { fputs(" href=\"", fp); aw_html_escape_write(fp, n->href); fputc('"', fp); }
    if (n->src && n->src[0]) { fputs(" src=\"", fp); aw_html_escape_write(fp, n->src); fputc('"', fp); }
    if (n->id_attr && n->id_attr[0]) { fputs(" id=\"", fp); aw_html_escape_write(fp, n->id_attr); fputc('"', fp); }
    if (n->class_attr && n->class_attr[0]) { fputs(" class=\"", fp); aw_html_escape_write(fp, n->class_attr); fputc('"', fp); }
    fputc('>', fp);
    bool is_void = (strcasecmp(tag, "br") == 0 || strcasecmp(tag, "hr") == 0 ||
                    strcasecmp(tag, "img") == 0 || strcasecmp(tag, "meta") == 0 ||
                    strcasecmp(tag, "input") == 0 || strcasecmp(tag, "link") == 0);
    if (!is_void) {
        for (int c = n->first_child; c >= 0 && c < tab->node_count; c = tab->nodes[c].next_sibling) {
            aw_serialize_dom_node(fp, tab, c, depth + 1);
        }
        fprintf(fp, "</%s>", tag);
    }
}

static void aw_make_safe_filename(const char *title, char *out, size_t cap) {
    if (!out || cap < 8) return;
    const char *src = (title && title[0]) ? title : "saved_page";
    size_t o = 0;
    bool prev_us = false;
    for (const unsigned char *p = (const unsigned char *)src; *p && o < 48 && o + 6 < cap; p++) {
        if (isalnum(*p) || *p == '-') {
            out[o++] = (char)*p;
            prev_us = false;
        } else if (!prev_us && o > 0) {
            out[o++] = '_';
            prev_us = true;
        }
    }
    while (o > 0 && out[o - 1] == '_') o--;
    if (o == 0) { strcpy(out, "saved_page"); o = strlen(out); }
    snprintf(out + o, cap - o, ".html");
}

void aw_record_download(aw_app_t *app, const char *fname, const char *full_path,
                               size_t bytes, bool ok, const char *status) {
    if (!app) return;
    if (app->download_count >= AW_MAX_DOWNLOADS) {
        memmove(app->downloads, app->downloads + 1,
                sizeof(aw_download_entry_t) * (AW_MAX_DOWNLOADS - 1));
        app->download_count = AW_MAX_DOWNLOADS - 1;
    }
    aw_download_entry_t *de = &app->downloads[app->download_count++];
    snprintf(de->filename, sizeof(de->filename), "%s", fname ? fname : "file.html");
    snprintf(de->full_path, sizeof(de->full_path), "%.*s", (int)(sizeof(de->full_path) - 1), full_path ? full_path : "");
    de->bytes = bytes;
    de->ok = ok;
    snprintf(de->status, sizeof(de->status), "%s", status ? status : (ok ? "Saved" : "Failed"));
    app->dirty = true;
}

int aw_save_current_page_to(aw_app_t *app, const char *dest_override, char *out_path, size_t cap, size_t *out_bytes) {
    if (out_bytes) *out_bytes = 0;
    if (!app || app->tab_count <= 0) return -1;
    aw_tab_t *tab = &app->tabs[app->active_tab];
    aw_refresh_downloads_dir(app);
    aw_mkdir_p(app->downloads_dir_posix);

    char fname[96];
    char dest[320];
    if (dest_override && dest_override[0]) {
        snprintf(dest, sizeof(dest), "%s", dest_override);
        const char *sl = strrchr(dest, '/');
        snprintf(fname, sizeof(fname), "%s", sl ? sl + 1 : dest);
    } else {
        aw_make_safe_filename(tab->title, fname, sizeof(fname));
        snprintf(dest, sizeof(dest), "%s/%s", app->downloads_dir_posix, fname);
    }

    FILE *fp = fopen(dest, "wb");
    if (!fp) {
        aw_set_toast(app, "Save failed: cannot open file", 3500U);
        return -1;
    }

    const char *src_kind = "dom";
    bool wrote = false;
    /* 1. Exact bytes from bounded HTTP cache (zero extra RAM) */
    for (int i = 0; i < AW_HTTP_CACHE_SLOTS; i++) {
        aw_http_cache_entry_t *he = &app->http_cache[i];
        if (he->body && he->body_len > 0 && he->url && strcmp(he->url, tab->url) == 0) {
            if (fwrite(he->body, 1, he->body_len, fp) == he->body_len) {
                src_kind = "cache";
                wrote = true;
            }
            break;
        }
    }
    /* 2. Local file copy if tab URL maps to a readable file */
    if (!wrote && tab->url[0]) {
        char lp[AW_MAX_URL];
        aw_map_local_path(tab->url, lp, sizeof(lp));
        struct stat st;
        if (lp[0] && stat(lp, &st) == 0 && S_ISREG(st.st_mode)) {
            FILE *in = fopen(lp, "rb");
            if (in) {
                char buf[4096];
                size_t n;
                while ((n = fread(buf, 1, sizeof(buf), in)) > 0) (void)fwrite(buf, 1, n, fp);
                fclose(in);
                src_kind = "local";
                wrote = true;
            }
        }
    }
    /* 3. Serialize live DOM as standalone UTF-8 HTML5 */
    if (!wrote) {
        fprintf(fp, "<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\"><title>");
        aw_html_escape_write(fp, tab->title[0] ? tab->title : "AmigaWeb Page");
        fprintf(fp, "</title></head><body>\n");
        if (tab->node_count > 0) aw_serialize_dom_node(fp, tab, 0, 0);
        fprintf(fp, "\n</body></html>\n");
        src_kind = "dom";
        wrote = true;
    }

    long sz = ftell(fp);
    fclose(fp);
    if (sz < 0) sz = 0;

    if (out_path && cap) snprintf(out_path, cap, "%s", dest);
    if (out_bytes) *out_bytes = (size_t)sz;
    aw_record_download(app, fname, dest, (size_t)sz, true, "Saved");
    printf("[AMIGAWEB-SAVE] file='%s' bytes=%ld src=%s\n", dest, sz, src_kind);
    fflush(stdout);
    char msg[128];
    snprintf(msg, sizeof(msg), "Saved %.60s (%ld B) -> Downloads", fname, sz);
    aw_set_toast(app, msg, 4000U);
    aw_log_console(app, 'I', msg);
    return 0;
}

int aw_save_current_page(aw_app_t *app, char *out_path, size_t cap, size_t *out_bytes) {
    return aw_save_current_page_to(app, NULL, out_path, cap, out_bytes);
}

int aw_print_current_page(aw_app_t *app) {
    if (!app || app->tab_count <= 0) return -1;
    aw_tab_t *tab = &app->tabs[app->active_tab];
    /* Close transient overlays so print captures a clean page frame */
    app->show_bookmarks = false;
    app->show_downloads = false;
    app->show_about = false;
    app->url_focused = false;
    app->find_focused = false;
    if (app->fb && app->wb_win >= 0) {
        aw_render_frame(app);
        amiga_wb_win_blit(app->wb_win, app->fb, (unsigned long)app->win_w, (unsigned long)app->win_h);
    }
    int vy0 = aw_viewport_top(app);
    int dt_h = app->show_devtools ? AW_DEVTOOLS_H : 0;
    int sh_h = (app->download_count > 0) ? AW_SHELF_H : 0;
    int vh = app->win_h - vy0 - AW_STATUS_H - dt_h - sh_h;
    if (vh < 1) vh = app->win_h;
    const char *title = tab->title[0] ? tab->title : "AmigaWeb Page";
    int rc = -1;
#ifdef __AMIGAOS68K_POSIX__
    if (app->wb_win >= 0) {
        rc = amiga_wb_print_window(app->wb_win, title, (unsigned long)vy0, (unsigned long)vh);
    }
#else
    (void)vh;
    rc = 0;
#endif
    printf("[AMIGAWEB-PRINT] title='%s' y_off=%d crop_h=%d rc=%d\n", title, vy0, vh, rc);
    fflush(stdout);
    aw_set_toast(app, rc == 0 ? "Print Preview & Output requester opened" : "Print request unavailable", 3500U);
    return rc;
}

static int aw_view_h(const aw_app_t *app) {
    int vy0 = aw_viewport_top(app);
    int dt_h = app->show_devtools ? AW_DEVTOOLS_H : 0;
    int sh_h = (app->download_count > 0) ? AW_SHELF_H : 0;
    int vh = app->win_h - vy0 - AW_STATUS_H - dt_h - sh_h;
    return vh > 1 ? vh : 1;
}

static int aw_ensure_fb(aw_app_t *app, int w, int h) {
    if (!app) return -1;
    if (w < 360) w = 360;
    if (w > 1280) w = 1280;
    if (h < 240) h = 240;
    if (h > 1024) h = 1024;
    if (app->fb && app->win_w == w && app->win_h == h) return 0;
    uint32_t *nfb = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    if (!nfb) return -1;
    free(app->fb);
    app->fb = nfb;
    int old_w = app->win_w;
    app->win_w = w;
    app->win_h = h;
    if (app->tab_count > 0 && app->active_tab >= 0 && app->active_tab < app->tab_count) {
        aw_tab_t *t = &app->tabs[app->active_tab];
        if (old_w != w && t->node_count > 0) {
            aw_layout_tab(app, t, app->win_w);
            if (app->show_find && app->find_query[0]) aw_find_update(app, false);
        }
    }
    app->dirty = true;
    return 0;
}

void aw_find_update(aw_app_t *app, bool jump_first) {
    if (!app || app->tab_count <= 0) return;
    aw_tab_t *tab = &app->tabs[app->active_tab];
    app->find_matches = 0;
    app->find_box_idx = -1;
    if (!app->find_query[0]) {
        app->find_cur = 0;
        app->dirty = true;
        return;
    }
    for (int i = 0; i < tab->box_count; i++) {
        const aw_layout_box_t *b = &tab->boxes[i];
        if (b->text && b->text[0] && strcasestr(b->text, app->find_query) != NULL) {
            app->find_matches++;
        }
    }
    if (app->find_matches == 0) {
        app->find_cur = 0;
        app->dirty = true;
        return;
    }
    if (jump_first || app->find_cur < 1 || app->find_cur > app->find_matches) {
        app->find_cur = 1;
    }
    int seen = 0;
    for (int i = 0; i < tab->box_count; i++) {
        const aw_layout_box_t *b = &tab->boxes[i];
        if (b->text && b->text[0] && strcasestr(b->text, app->find_query) != NULL) {
            seen++;
            if (seen == app->find_cur) {
                app->find_box_idx = i;
                int vh = aw_view_h(app);
                int max_s = (tab->content_h > vh) ? (tab->content_h - vh) : 0;
                int target_y = b->y - vh / 3;
                if (target_y < 0) target_y = 0;
                if (target_y > max_s) target_y = max_s;
                tab->scroll_y = target_y;
                break;
            }
        }
    }
    app->dirty = true;
}

void aw_find_step(aw_app_t *app, int delta) {
    if (!app || !app->find_query[0]) return;
    if (app->find_matches <= 0) {
        aw_find_update(app, true);
        return;
    }
    app->find_cur += delta;
    if (app->find_cur > app->find_matches) app->find_cur = 1;
    if (app->find_cur < 1) app->find_cur = app->find_matches;
    aw_find_update(app, false);
}

static void aw_add_menu_item(amiga_wb_menu_spec_t *ms, uint16_t menu_idx,
                             uint16_t flags, uint8_t shortcut, const char *label) {
    if (!ms || ms->item_count >= 48U) return;
    amiga_wb_menu_item_spec_t *it = &ms->items[ms->item_count++];
    it->menu_idx = menu_idx;
    it->flags = flags;
    it->shortcut = shortcut;
    snprintf(it->label, sizeof(it->label), "%s", label ? label : "");
}

/* Native Window-Attached Menu Bar (toolbar.library v47.1) */
static void aw_sync_win_menu(aw_app_t *app) {
    if (!app || app->wb_win < 0) return;
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = AW_MENU_COUNT;
    strcpy(ms.menu_titles[0], "File");
    strcpy(ms.menu_titles[1], "Edit");
    strcpy(ms.menu_titles[2], "View");
    strcpy(ms.menu_titles[3], "Favourites");
    strcpy(ms.menu_titles[4], "Tools");
    strcpy(ms.menu_titles[5], "Help");

    /* Menu 0: File (9) */
    aw_add_menu_item(&ms, 0, 0, 'T', "New Tab");
    aw_add_menu_item(&ms, 0, 0, 'W', "Close Tab");
    aw_add_menu_item(&ms, 0, 1, 0,   "-");
    aw_add_menu_item(&ms, 0, 0, 'S', "Save Page As...");
    aw_add_menu_item(&ms, 0, 0, 'P', "Print Page...");
    aw_add_menu_item(&ms, 0, 0, 0,   "Open Downloads Folder");
    aw_add_menu_item(&ms, 0, 0, 'J', "Downloads List");
    aw_add_menu_item(&ms, 0, 1, 0,   "-");
    aw_add_menu_item(&ms, 0, 0, 'Q', "Quit");

    /* Menu 1: Edit (9) */
    aw_add_menu_item(&ms, 1, 0, 'L', "Focus Address Bar");
    aw_add_menu_item(&ms, 1, 0, 'F', "Find in Page...");
    aw_add_menu_item(&ms, 1, 0, 0,   "Search Web...");
    aw_add_menu_item(&ms, 1, 1, 0,   "-");
    aw_add_menu_item(&ms, 1, 0, 0,   "Clear HTTP & Image Cache");
    aw_add_menu_item(&ms, 1, 1, 0,   "-");
    aw_add_menu_item(&ms, 1, 0, 'X', "Cut");
    aw_add_menu_item(&ms, 1, 0, 'C', "Copy");
    aw_add_menu_item(&ms, 1, 0, 'V', "Paste");

    /* Menu 2: View (8) */
    aw_add_menu_item(&ms, 2, 0, 'R', "Reload");
    aw_add_menu_item(&ms, 2, 1, 0,   "-");
    aw_add_menu_item(&ms, 2, 0, '+', "Zoom In");
    aw_add_menu_item(&ms, 2, 0, '-', "Zoom Out");
    aw_add_menu_item(&ms, 2, 0, '0', "Actual Size 100%");
    aw_add_menu_item(&ms, 2, 1, 0,   "-");
    aw_add_menu_item(&ms, 2, (uint16_t)(4U | 16U | (app->show_devtools ? 8U : 0U)), 0, "DevTools Drawer");
    aw_add_menu_item(&ms, 2, 0, 0,   "Memory Profiler");

    /* Menu 3: Favourites (3 + up to 7 = max 10) */
    aw_add_menu_item(&ms, 3, 0, 'D', "Add/Remove Current Page");
    aw_add_menu_item(&ms, 3, 0, 0,   "Manage Favourites...");
    aw_add_menu_item(&ms, 3, 1, 0,   "-");
    int fmax = app->bookmark_count < 7 ? app->bookmark_count : 7;
    for (int i = 0; i < fmax; i++) {
        aw_add_menu_item(&ms, 3, 0, 0, app->bookmarks[i][0]);
    }

    /* Menu 4: Tools (11) */
    for (int i = 0; i < AW_SEARCH_COUNT; i++) {
        char lbl[40];
        snprintf(lbl, sizeof(lbl), "Search: %s", aw_search_engine_name(i));
        aw_add_menu_item(&ms, 4, (uint16_t)(4U | (app->search_engine == i ? 8U : 0U)), 0, lbl);
    }
    aw_add_menu_item(&ms, 4, 1, 0, "-");
    aw_add_menu_item(&ms, 4, 0, 0, "About Plugins");
    aw_add_menu_item(&ms, 4, 0, 0, "About Apps");
    aw_add_menu_item(&ms, 4, 0, 0, "About Memory");
    aw_add_menu_item(&ms, 4, 1, 0, "-");
    aw_add_menu_item(&ms, 4, 0, 0, "Launch AmiTelnet");
    aw_add_menu_item(&ms, 4, 0, 0, "Launch AmigaFTP60");

    /* Menu 5: Help (4) */
    aw_add_menu_item(&ms, 5, 0, 0, "Welcome Page");
    aw_add_menu_item(&ms, 5, 0, 0, "Google Drive (GDRIVE:)");
    aw_add_menu_item(&ms, 5, 1, 0, "-");
    aw_add_menu_item(&ms, 5, 0, 0, "About AmigaWeb 2.1");

    (void)amiga_wb_win_chrome(app->wb_win, 0, &ms, 1);
}

/* Native Docked Top Icon Toolbar (toolbar.library v47.1: 14 tiles + 3 separators) */
static void aw_setup_toolbar(aw_app_t *app) {
    if (!app || app->wb_win < 0) return;
    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; /* TB_DOCK_TOP */
    tb.tile_w = 54;
    tb.tile_h = 26;
    tb.pad = 4;
    tb.gap = 2;

    static const struct {
        uint16_t id;
        uint16_t flags;
        uint16_t icon;
        const char *lbl;
        const char *tip;
    } k_defs[17] = {
        { AW_TB_BACK,     0x0010, 17, "Back",   "Back (B)" },
        { AW_TB_FWD,      0x0010, 18, "Fwd",    "Forward" },
        { AW_TB_RELOAD,   0x0010, 15, "Reload", "Reload (Ctrl+R)" },
        { AW_TB_HOME,     0x0010, 21, "Home",   "Home Page" },
        { 0,              0x0001,  0, "",       "" },
        { AW_TB_NEWTAB,   0x0010,  1, "New",    "New Tab (Ctrl+T)" },
        { AW_TB_FIND,     0x0014, 10, "Find",   "Find in Page (Ctrl+F)" },
        { AW_TB_ZOOMOUT,  0x0010, 12, "Zm-",    "Zoom Out (-)" },
        { AW_TB_ZOOMIN,   0x0010, 11, "Zm+",    "Zoom In (+)" },
        { 0,              0x0001,  0, "",       "" },
        { AW_TB_FAVS,     0x0014, 24, "Favs",   "Favourites" },
        { AW_TB_SAVE,     0x0010,  3, "Save",   "Save Page (Ctrl+S)" },
        { AW_TB_PRINT,    0x0010,  4, "Print",  "Print Page (Ctrl+P)" },
        { AW_TB_DL,       0x0014, 20, "DL",     "Downloads (Ctrl+J)" },
        { 0,              0x0001,  0, "",       "" },
        { AW_TB_DEVTOOLS, 0x0014, 14, "DevT",   "DevTools Drawer" },
        { AW_TB_ABOUT,    0x0010, 13, "About",  "About AmigaWeb 2.1" },
    };

    tb.count = 17;
    for (int i = 0; i < 17; i++) {
        tb.tiles[i].tile_id = k_defs[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = k_defs[i].flags;
        tb.tiles[i].gfx_type = k_defs[i].icon ? 3U : 0U;
        tb.tiles[i].gfx_ptr = k_defs[i].icon;
        if (k_defs[i].lbl[0]) snprintf(tb.tiles[i].label, sizeof(tb.tiles[i].label), "%s", k_defs[i].lbl);
        if (k_defs[i].tip[0]) snprintf(tb.tiles[i].tooltip, sizeof(tb.tiles[i].tooltip), "%s", k_defs[i].tip);
    }
    (void)amiga_wb_win_chrome(app->wb_win, 1, &tb, 0);
    app->tb_state_mask = 0xFFFFFFFFU;
}

static void aw_sync_toolbar_state(aw_app_t *app) {
    if (!app || app->wb_win < 0 || app->tab_count <= 0) return;
    aw_tab_t *tab = &app->tabs[app->active_tab];
    int can_back = (tab->hist_pos > 1) ? 1 : 0;
    int can_fwd  = (tab->hist_pos < tab->hist_len) ? 1 : 0;
    uint32_t mask = (uint32_t)(can_back |
                               (can_fwd << 1) |
                               ((app->show_find ? 1 : 0) << 2) |
                               ((app->show_bookmarks ? 1 : 0) << 3) |
                               ((app->show_downloads ? 1 : 0) << 4) |
                               ((app->show_devtools ? 1 : 0) << 5));
    if (mask == app->tb_state_mask) return;
    app->tb_state_mask = mask;
    /* subop 4: arg1=(edge<<16)|tile_id, arg2=TBF_* flags (0x0002=DISABLED, 0x0004=TOGGLE, 0x0008=CHECKED, 0x0010=SHOWLABEL) */
    (void)amiga_wb_win_chrome(app->wb_win, 4, (void *)(uintptr_t)AW_TB_BACK,     0x0010UL | (can_back ? 0UL : 0x0002UL));
    (void)amiga_wb_win_chrome(app->wb_win, 4, (void *)(uintptr_t)AW_TB_FWD,      0x0010UL | (can_fwd  ? 0UL : 0x0002UL));
    (void)amiga_wb_win_chrome(app->wb_win, 4, (void *)(uintptr_t)AW_TB_FIND,     0x0014UL | (app->show_find ? 0x0008UL : 0UL));
    (void)amiga_wb_win_chrome(app->wb_win, 4, (void *)(uintptr_t)AW_TB_FAVS,     0x0014UL | (app->show_bookmarks ? 0x0008UL : 0UL));
    (void)amiga_wb_win_chrome(app->wb_win, 4, (void *)(uintptr_t)AW_TB_DL,       0x0014UL | (app->show_downloads ? 0x0008UL : 0UL));
    (void)amiga_wb_win_chrome(app->wb_win, 4, (void *)(uintptr_t)AW_TB_DEVTOOLS, 0x0014UL | (app->show_devtools ? 0x0008UL : 0UL));
}

static void aw_set_zoom(aw_app_t *app, int new_zoom) {
    if (!app) return;
    if (new_zoom < 80) new_zoom = 80;
    if (new_zoom > 150) new_zoom = 150;
    app->zoom_pct = new_zoom;
    aw_tab_t *tab = &app->tabs[app->active_tab];
    aw_layout_tab(app, tab, app->win_w);
    if (app->show_find && app->find_query[0]) aw_find_update(app, false);
    aw_prefs_save(app);
    char msg[64];
    snprintf(msg, sizeof(msg), "Zoom: %d%%", app->zoom_pct);
    aw_set_toast(app, msg, 2000U);
}

static void aw_nav_back(aw_app_t *app, aw_tab_t *tab) {
    if (!app || !tab || tab->hist_pos <= 1) return;
    tab->hist_scroll[tab->hist_pos - 1] = tab->scroll_y;
    tab->hist_pos--;
    int saved_sy = tab->hist_scroll[tab->hist_pos - 1];
    aw_navigate(app, tab, tab->history[tab->hist_pos - 1], false);
    int vh = aw_view_h(app);
    int max_s = (tab->content_h > vh) ? (tab->content_h - vh) : 0;
    tab->scroll_y = (saved_sy > max_s) ? max_s : (saved_sy < 0 ? 0 : saved_sy);
}

static void aw_nav_fwd(aw_app_t *app, aw_tab_t *tab) {
    if (!app || !tab || tab->hist_pos >= tab->hist_len) return;
    tab->hist_scroll[tab->hist_pos - 1] = tab->scroll_y;
    int saved_sy = tab->hist_scroll[tab->hist_pos];
    aw_navigate(app, tab, tab->history[tab->hist_pos++], false);
    int vh = aw_view_h(app);
    int max_s = (tab->content_h > vh) ? (tab->content_h - vh) : 0;
    tab->scroll_y = (saved_sy > max_s) ? max_s : (saved_sy < 0 ? 0 : saved_sy);
}

static void aw_handle_toolbar_tile(aw_app_t *app, int tile_id) {
    if (!app || app->tab_count <= 0) return;
    aw_tab_t *tab = &app->tabs[app->active_tab];
    app->url_focused = false;
    tab->focused_field = -1;
    switch (tile_id) {
        case AW_TB_BACK:     aw_nav_back(app, tab); break;
        case AW_TB_FWD:      aw_nav_fwd(app, tab); break;
        case AW_TB_RELOAD:   aw_navigate(app, tab, tab->url, false); break;
        case AW_TB_HOME:     aw_navigate(app, tab, AW_HOME_URL, true); break;
        case AW_TB_NEWTAB:   aw_tab_new(app, AW_HOME_URL); break;
        case AW_TB_FIND:
            app->show_find = !app->show_find;
            app->find_focused = app->show_find;
            if (app->show_find && app->find_query[0]) aw_find_update(app, true);
            app->dirty = true;
            break;
        case AW_TB_ZOOMOUT:  aw_set_zoom(app, (app->zoom_pct ? app->zoom_pct : 100) - 10); break;
        case AW_TB_ZOOMIN:   aw_set_zoom(app, (app->zoom_pct ? app->zoom_pct : 100) + 10); break;
        case AW_TB_FAVS:
            app->show_downloads = false;
            app->show_bookmarks = !app->show_bookmarks;
            app->dirty = true;
            break;
        case AW_TB_SAVE:     aw_save_current_page(app, NULL, 0, NULL); break;
        case AW_TB_PRINT:    aw_print_current_page(app); break;
        case AW_TB_DL:
            app->show_bookmarks = false;
            app->show_downloads = !app->show_downloads;
            app->dirty = true;
            break;
        case AW_TB_DEVTOOLS:
            app->show_devtools = !app->show_devtools;
            aw_sync_win_menu(app);
            app->dirty = true;
            break;
        case AW_TB_ABOUT:
            app->show_about = !app->show_about;
            app->dirty = true;
            break;
        default: break;
    }
    aw_sync_toolbar_state(app);
}

static void aw_exec_menu_cmd(aw_app_t *app, int m, int item) {
    aw_tab_t *tab = &app->tabs[app->active_tab];
    app->dirty = true;
    switch (m) {
        case 0: /* File */
            if (item == 0) aw_tab_new(app, AW_HOME_URL);
            else if (item == 1) aw_tab_close(app, app->active_tab);
            else if (item == 3) {
                char chosen[256];
                if (amiga_wb_save_file_dialog("Save Web Page As", app->downloads_dir_posix[0] ? app->downloads_dir_posix : "/sys/Downloads",
                                              "page.html", "*.html;*.htm;*.txt", chosen, sizeof(chosen)) > 0) {
                    aw_save_current_page_to(app, chosen, NULL, 0, NULL);
                }
            }
            else if (item == 4) aw_print_current_page(app);
            else if (item == 5) {
                aw_refresh_downloads_dir(app);
                amiga_wb_open_drawer(app->downloads_dir_amiga);
            } else if (item == 6) {
                app->show_bookmarks = false;
                app->show_downloads = !app->show_downloads;
            } else if (item == 8) app->running = false;
            break;
        case 1: /* Edit */
            if (item == 0) {
                app->find_focused = false;
                app->url_focused = true;
                snprintf(app->url_edit, sizeof(app->url_edit), "%s", tab->url);
            } else if (item == 1) {
                app->url_focused = false;
                app->show_find = true;
                app->find_focused = true;
                if (app->find_query[0]) aw_find_update(app, true);
            } else if (item == 2) {
                app->find_focused = false;
                app->url_focused = true;
                app->url_edit[0] = 0;
            } else if (item == 4) {
                aw_trim_memory(app, true);
                aw_set_toast(app, "HTTP & Image cache cleared", 2500U);
            } else if (item == 6) { /* Cut */
                const char *src = app->find_focused ? app->find_query : (app->url_focused ? app->url_edit : tab->url);
                if (src && src[0]) (void)amiga_clip_write_ex(0, src, (unsigned long)strlen(src), 0, "AmigaWeb");
                if (app->find_focused) app->find_query[0] = 0;
                else if (app->url_focused) app->url_edit[0] = 0;
                aw_set_toast(app, "Cut to clipboard", 1800U);
            } else if (item == 7) { /* Copy */
                const char *src = app->find_focused ? app->find_query : (app->url_focused ? app->url_edit : tab->url);
                if (src && src[0]) (void)amiga_clip_write_ex(0, src, (unsigned long)strlen(src), 0, "AmigaWeb");
                aw_set_toast(app, "Copied to clipboard", 1800U);
            } else if (item == 8) { /* Paste */
                char clip[256];
                int n = amiga_clip_read(0, clip, sizeof(clip) - 1);
                if (n > 0) {
                    clip[n] = '\0';
                    if (app->find_focused) {
                        strncpy(app->find_query, clip, sizeof(app->find_query) - 1);
                        app->find_query[sizeof(app->find_query) - 1] = '\0';
                        aw_find_update(app, true);
                    } else {
                        app->url_focused = true;
                        strncpy(app->url_edit, clip, sizeof(app->url_edit) - 1);
                        app->url_edit[sizeof(app->url_edit) - 1] = '\0';
                    }
                    aw_set_toast(app, "Pasted from clipboard", 1800U);
                }
            }
            break;
        case 2: /* View */
            if (item == 0) aw_navigate(app, tab, tab->url, false);
            else if (item == 2) aw_set_zoom(app, (app->zoom_pct ? app->zoom_pct : 100) + 10);
            else if (item == 3) aw_set_zoom(app, (app->zoom_pct ? app->zoom_pct : 100) - 10);
            else if (item == 4) aw_set_zoom(app, 100);
            else if (item == 6) {
                app->show_devtools = !app->show_devtools;
                aw_sync_win_menu(app);
            } else if (item == 7) {
                app->show_devtools = true;
                app->devtools_tab = 2;
                aw_sync_win_menu(app);
            }
            break;
        case 3: /* Favourites */
            if (item == 0) {
                aw_favourite_toggle(app, tab->title, tab->url);
                aw_sync_win_menu(app);
            } else if (item == 1) {
                app->show_downloads = false;
                app->show_bookmarks = true;
            } else if (item >= 3 && item - 3 < app->bookmark_count) {
                aw_navigate(app, tab, app->bookmarks[item - 3][1], true);
            }
            break;
        case 4: /* Tools */
            if (item >= 0 && item < AW_SEARCH_COUNT) {
                app->search_engine = item;
                aw_prefs_save(app);
                aw_sync_win_menu(app);
                char msg[64];
                snprintf(msg, sizeof(msg), "Default search: %s", aw_search_engine_name(item));
                aw_set_toast(app, msg, 2500U);
            } else if (item == 5) aw_navigate(app, tab, "about:plugins", true);
            else if (item == 6) aw_navigate(app, tab, "about:apps", true);
            else if (item == 7) aw_navigate(app, tab, "about:memory", true);
            else if (item == 9 && !app->no_spawn) aw_spawn_helper("/usr/bin/amitelnet", NULL);
            else if (item == 10 && !app->no_spawn) aw_spawn_helper("/usr/bin/amigaftp60", NULL);
            break;
        case 5: /* Help */
            if (item == 0) aw_navigate(app, tab, AW_HOME_URL, true);
            else if (item == 1) aw_navigate(app, tab, "GDRIVE:", true);
            else if (item == 3) app->show_about = true;
            break;
        default: break;
    }
    aw_sync_toolbar_state(app);
}

static void aw_scrollbar_geom(const aw_app_t *app, const aw_tab_t *tab,
                              int *out_track_y, int *out_track_h, int *out_thumb_y, int *out_thumb_h) {
    int vy0 = aw_viewport_top(app);
    int vh = aw_view_h(app);
    int track_y = vy0 + 2;
    int track_h = vh - 4;
    if (track_h < 20) track_h = 20;
    int thumb_h = (tab->content_h > 0) ? (int)(((int64_t)track_h * (int64_t)vh) / (int64_t)tab->content_h) : track_h;
    if (thumb_h < 22) thumb_h = 22;
    if (thumb_h > track_h) thumb_h = track_h;
    int max_s = (tab->content_h > vh) ? (tab->content_h - vh) : 0;
    int sy = tab->scroll_y;
    if (sy < 0) sy = 0;
    if (sy > max_s) sy = max_s;
    int thumb_y = track_y + (max_s > 0 ? (int)(((int64_t)(track_h - thumb_h) * (int64_t)sy) / (int64_t)max_s) : 0);
    if (out_track_y) *out_track_y = track_y;
    if (out_track_h) *out_track_h = track_h;
    if (out_thumb_y) *out_thumb_y = thumb_y;
    if (out_thumb_h) *out_thumb_h = thumb_h;
}

static void aw_handle_click(aw_app_t *app, int x, int y) {
    int W = app->win_w, H = app->win_h;
    aw_tab_t *tab = &app->tabs[app->active_tab];
    int vy0 = aw_viewport_top(app);
    int dt_h = app->show_devtools ? AW_DEVTOOLS_H : 0;
    int sh_h = (app->download_count > 0) ? AW_SHELF_H : 0;
    int vy1 = H - dt_h - sh_h - AW_STATUS_H;
    int vh = (vy1 > vy0) ? (vy1 - vy0) : 1;

    /* 1. About modal (topmost) */
    if (app->show_about) {
        app->show_about = false;
        app->dirty = true;
        return;
    }

    /* 2. Floating Favourites List Panel */
    if (app->show_bookmarks) {
        int px = W - AW_FAV_PANEL_W - 10, py = vy0 + 4;
        int ph = 36 + (app->bookmark_count > 0 ? app->bookmark_count : 1) * AW_FAV_ROW_H + 8;
        if (ph > AW_FAV_PANEL_MAX_H) ph = AW_FAV_PANEL_MAX_H;
        if (x >= px && x < px + AW_FAV_PANEL_W && y >= py && y < py + ph) {
            if (y < py + 31) {
                if (x >= px + AW_FAV_PANEL_W - 88 && x < px + AW_FAV_PANEL_W - 34) {
                    aw_favourite_add(app, tab->title, tab->url);
                    aw_sync_win_menu(app);
                } else if (x >= px + AW_FAV_PANEL_W - 28) {
                    app->show_bookmarks = false;
                    aw_sync_toolbar_state(app);
                    app->dirty = true;
                }
                return;
            }
            int row = (y - (py + 35)) / AW_FAV_ROW_H;
            if (row >= 0 && row < app->bookmark_count) {
                if (x >= px + AW_FAV_PANEL_W - 28) {
                    aw_favourite_remove(app, row);
                    aw_sync_win_menu(app);
                } else {
                    char target[160];
                    snprintf(target, sizeof(target), "%s", app->bookmarks[row][1]);
                    app->show_bookmarks = false;
                    aw_navigate(app, tab, target, true);
                    aw_sync_toolbar_state(app);
                }
            }
            return;
        }
        app->show_bookmarks = false;
        aw_sync_toolbar_state(app);
        app->dirty = true;
        return;
    }

    /* 3. Floating Downloads List Panel */
    if (app->show_downloads) {
        int px = W - AW_DL_PANEL_W - 10, py = vy0 + 4;
        int rows = app->download_count > 0 ? app->download_count : 1;
        int ph = 36 + rows * AW_DL_ROW_H + 8;
        if (ph > AW_DL_PANEL_MAX_H) ph = AW_DL_PANEL_MAX_H;
        if (x >= px && x < px + AW_DL_PANEL_W && y >= py && y < py + ph) {
            if (y < py + 31) {
                if (x >= px + AW_DL_PANEL_W - 140 && x < px + AW_DL_PANEL_W - 86) {
                    aw_refresh_downloads_dir(app);
                    amiga_wb_open_drawer(app->downloads_dir_amiga);
                } else if (x >= px + AW_DL_PANEL_W - 82 && x < px + AW_DL_PANEL_W - 34) {
                    app->download_count = 0;
                    aw_set_toast(app, "Downloads list cleared", 2000U);
                } else if (x >= px + AW_DL_PANEL_W - 28) {
                    app->show_downloads = false;
                    aw_sync_toolbar_state(app);
                    app->dirty = true;
                }
                return;
            }
            int row = (y - (py + 35)) / AW_DL_ROW_H;
            int idx = app->download_count - 1 - row;
            if (row >= 0 && idx >= 0 && idx < app->download_count) {
                aw_download_entry_t *dl = &app->downloads[idx];
                if (dl->full_path[0]) amiga_wb_open_file(dl->full_path);
            }
            return;
        }
        app->show_downloads = false;
        aw_sync_toolbar_state(app);
        app->dirty = true;
        return;
    }

    /* 4. Dynamic Tab Strip (y = 0 .. AW_TABBAR_H) */
    if (y < AW_TABBAR_H) {
        int tw = app->tab_count > 0 ? (W - 44) / app->tab_count : 176;
        if (tw > 176) tw = 176;
        if (tw < 68) tw = 68;
        int tx = 6;
        for (int i = 0; i < app->tab_count; i++) {
            if (x >= tx && x < tx + tw - 4) {
                if (x >= tx + tw - 24 && app->tab_count > 1) aw_tab_close(app, i);
                else aw_tab_switch(app, i);
                aw_sync_toolbar_state(app);
                return;
            }
            tx += tw;
        }
        if (x >= tx && x < tx + 28) {
            aw_tab_new(app, AW_HOME_URL);
            aw_sync_toolbar_state(app);
        }
        return;
    }

    /* 5. Full-width Omnibox Bar (y = AW_TABBAR_H .. AW_CHROME_TOP) */
    if (y < AW_CHROME_TOP) {
        app->find_focused = false;
        tab->focused_field = -1;
        int ux = AW_OMNI_X, uw = AW_OMNI_W(W), uy = AW_OMNI_Y;
        if (x >= ux && x < ux + uw && y >= uy && y < uy + AW_OMNI_H) {
            if (x < ux + 4 + AW_OMNI_PROTO_W) {
                char msg[96];
                snprintf(msg, sizeof(msg), "%s  (%s)",
                         tab->is_tls ? "Secure HTTPS/TLS connection" : "Standard / Local connection",
                         tab->http_ver[0] ? tab->http_ver : "LOCAL");
                aw_set_toast(app, msg, 3000U);
            } else if (x >= ux + AW_OMNI_ENG_OFF && x < ux + AW_OMNI_ENG_OFF + AW_OMNI_ENG_W) {
                app->search_engine = (app->search_engine + 1) % AW_SEARCH_COUNT;
                aw_prefs_save(app);
                aw_sync_win_menu(app);
                char msg[64];
                snprintf(msg, sizeof(msg), "Default search: %s", aw_search_engine_name(app->search_engine));
                aw_set_toast(app, msg, 2500U);
            } else if (x >= ux + uw - AW_OMNI_GO_W) {
                const char *target = app->url_focused ? app->url_edit : tab->url;
                app->url_focused = false;
                aw_navigate_omnibox(app, tab, target);
                aw_sync_toolbar_state(app);
            } else if (x >= ux + uw - AW_OMNI_GO_W - AW_OMNI_STAR_W) {
                aw_favourite_toggle(app, tab->title, tab->url);
                aw_sync_win_menu(app);
            } else {
                app->url_focused = true;
                snprintf(app->url_edit, sizeof(app->url_edit), "%s", tab->url);
                app->dirty = true;
            }
        }
        return;
    }

    /* 6. Find-in-Page Bar (y = AW_CHROME_TOP .. vy0) */
    if (app->show_find && y < vy0) {
        app->url_focused = false;
        tab->focused_field = -1;
        if (x >= W - 32) {
            app->show_find = false;
            app->find_focused = false;
            aw_sync_toolbar_state(app);
            app->dirty = true;
        } else if (x >= W - 82 && x < W - 36) {
            aw_find_step(app, 1);
        } else if (x >= W - 130 && x < W - 86) {
            aw_find_step(app, -1);
        } else {
            app->find_focused = true;
            app->dirty = true;
        }
        return;
    }

    /* 7. Bottom Status Bar */
    if (y >= vy1 && y < vy1 + AW_STATUS_H) {
        return;
    }

    /* 8. Downloads Shelf */
    if (sh_h > 0 && y >= vy1 + AW_STATUS_H && y < vy1 + AW_STATUS_H + sh_h) {
        aw_download_entry_t *dl = &app->downloads[app->download_count - 1];
        if (x >= W - 160 && x < W - 92) amiga_wb_open_file(dl->full_path);
        else if (x >= W - 82) {
            app->show_bookmarks = false;
            app->show_downloads = !app->show_downloads;
            aw_sync_toolbar_state(app);
            app->dirty = true;
        }
        return;
    }

    /* 9. DevTools Drawer */
    if (dt_h > 0 && y >= H - dt_h && y < H - dt_h + 24) {
        if (x >= 6 && x < 80) { app->devtools_tab = 0; app->dirty = true; }
        else if (x >= 84 && x < 158) { app->devtools_tab = 1; app->dirty = true; }
        else if (x >= 162 && x < 236) { app->devtools_tab = 2; app->dirty = true; }
        else if (x >= W - 70 && x < W - 8) {
            aw_trim_memory(app, true);
            aw_log_console(app, 'I', "Memory trimmed (cache cleared + inactive layouts shed + malloc_trim)");
        }
        return;
    }

    /* 10. Interactive Scrollbar Drag / Track Jump */
    if (y >= vy0 && y < vy1 && tab->content_h > vh && x >= W - 12) {
        int track_y, track_h, thumb_y, thumb_h;
        aw_scrollbar_geom(app, tab, &track_y, &track_h, &thumb_y, &thumb_h);
        int max_s = tab->content_h - vh;
        if (y >= thumb_y && y < thumb_y + thumb_h) {
            app->sb_dragging = true;
            app->sb_drag_off = y - thumb_y;
        } else {
            int new_ty = y - thumb_h / 2;
            int denom = track_h - thumb_h;
            if (denom > 0) {
                int ns = (int)(((int64_t)(new_ty - track_y) * (int64_t)max_s) / (int64_t)denom);
                if (ns < 0) ns = 0;
                if (ns > max_s) ns = max_s;
                tab->scroll_y = ns;
                app->sb_dragging = true;
                app->sb_drag_off = thumb_h / 2;
            }
        }
        app->dirty = true;
        return;
    }

    /* 11. Page Viewport */
    app->find_focused = false;
    int bi = aw_hit_test_box(tab, x, y - vy0);
    if (bi >= 0) {
        aw_layout_box_t *b = &tab->boxes[bi];
        if (b->flags & AW_BOX_IS_INPUT) {
            app->url_focused = false;
            tab->focused_field = b->img_idx;
            app->dirty = true;
            return;
        } else if (b->flags & AW_BOX_IS_BUTTON) {
            app->url_focused = false;
            aw_submit_form(app, tab, b->img_idx);
            aw_sync_toolbar_state(app);
            return;
        } else if ((b->flags & AW_BOX_IS_MEDIA) && b->img_idx >= 0 && b->img_idx < tab->media_count) {
            app->url_focused = false;
            aw_media_slot_t *ms = &tab->media[b->img_idx];
            int lx = x - b->x;
            int ly = (y - vy0) + tab->scroll_y - b->y;
            int sw_bar = b->w - 148;
            if (sw_bar < 32) sw_bar = 32;
            if (ly >= b->h - 28) {
                if (lx >= b->w - 38) {
                    ms->muted = !ms->muted;
                    if (ms->muted) aw_media_stop_audio();
                    else if (ms->playing && ms->pcm16) aw_media_play_pcm_async(ms);
                } else if (lx >= 40 && lx < 40 + sw_bar && ms->duration_ms > 0) {
                    uint32_t np = (uint32_t)(((uint64_t)(lx - 40) * (uint64_t)ms->duration_ms) / (uint64_t)sw_bar);
                    if (np > ms->duration_ms) np = ms->duration_ms;
                    ms->pos_ms = np;
                    ms->last_tick_ms = g_monotonic_ms();
                    if (ms->frame_count > 1 && ms->frames) {
                        int nf = (int)(((uint64_t)ms->pos_ms * (uint64_t)ms->frame_count) / ms->duration_ms);
                        if (nf >= ms->frame_count) nf = ms->frame_count - 1;
                        ms->frame_cur = nf;
                    }
                } else if (lx >= 0 && lx < 38) {
                    ms->playing = !ms->playing;
                    ms->last_tick_ms = g_monotonic_ms();
                    if (ms->playing && ms->pcm16 && !ms->muted) {
                        if (ms->duration_ms > 0 && ms->pos_ms >= ms->duration_ms) ms->pos_ms = 0;
                        aw_media_play_pcm_async(ms);
                    } else if (!ms->playing) {
                        aw_media_stop_audio();
                    }
                }
            } else if (ms->kind == AW_MEDIA_VIDEO) {
                ms->playing = !ms->playing;
                ms->last_tick_ms = g_monotonic_ms();
                if (ms->playing && ms->pcm16 && !ms->muted) {
                    if (ms->duration_ms > 0 && ms->pos_ms >= ms->duration_ms) ms->pos_ms = 0;
                    aw_media_play_pcm_async(ms);
                } else if (!ms->playing) {
                    aw_media_stop_audio();
                }
            }
            app->dirty = true;
            return;
        } else if ((b->flags & AW_BOX_IS_LINK) && b->href) {
            char full[AW_MAX_URL];
            aw_resolve_url(tab->url, b->href, full, sizeof(full));
            aw_navigate(app, tab, full, true);
            aw_sync_toolbar_state(app);
            return;
        }
    }
    tab->focused_field = -1;
    app->url_focused = false;
    app->dirty = true;
}

static void aw_handle_mouse_move(aw_app_t *app, int x, int y) {
    if (!app || app->tab_count <= 0) return;
    aw_tab_t *tab = &app->tabs[app->active_tab];
    int vy0 = aw_viewport_top(app);
    int vh = aw_view_h(app);
    int vy1 = vy0 + vh;

    if (app->sb_dragging && tab->content_h > vh) {
        int track_y, track_h, thumb_y, thumb_h;
        aw_scrollbar_geom(app, tab, &track_y, &track_h, &thumb_y, &thumb_h);
        int denom = track_h - thumb_h;
        int max_s = tab->content_h - vh;
        if (denom > 0) {
            int ns = (int)(((int64_t)(y - app->sb_drag_off - track_y) * (int64_t)max_s) / (int64_t)denom);
            if (ns < 0) ns = 0;
            if (ns > max_s) ns = max_s;
            if (ns != tab->scroll_y) {
                tab->scroll_y = ns;
                app->dirty = true;
            }
        }
        return;
    }

    if (app->show_about || app->show_bookmarks || app->show_downloads || y < vy0 || y >= vy1) {
        if (app->hover_url[0]) {
            app->hover_url[0] = 0;
            app->dirty = true;
        }
        return;
    }
    const char *href = aw_hit_test_link(tab, x, y - vy0);
    if (href && href[0]) {
        char full[sizeof(app->hover_url)];
        aw_resolve_url(tab->url, href, full, sizeof(full));
        if (strcmp(app->hover_url, full) != 0) {
            snprintf(app->hover_url, sizeof(app->hover_url), "%s", full);
            app->dirty = true;
        }
    } else if (app->hover_url[0]) {
        app->hover_url[0] = 0;
        app->dirty = true;
    }
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    const char *url = AW_HOME_URL;
    const char *dl_url = NULL;
    const char *cli_search_query = NULL;
    int cli_search_eng = -1;
    int cli_open_menu = -1;
    bool cli_open_favs = false;
    bool cli_open_dls = false;
    bool cli_save_page = false;
    bool cli_print_page = false;
    bool dump_dom = false;

    aw_app_t *app = (aw_app_t *)calloc(1, sizeof(aw_app_t));
    if (!app) return 1;
    app->win_w = AW_DEFAULT_W;
    app->win_h = AW_DEFAULT_H;
    app->wb_win = -1;
    app->zoom_pct = 100;
    app->find_box_idx = -1;
    app->tb_state_mask = 0xFFFFFFFFU;
    app->running = true;
    app->dirty = true;
    app->use_http2 = false;
    app->js_engine = AW_JS_ENGINE_QJS;
    aw_apply_mem_profile(app, false, false);

#ifdef __AMIGAOS68K_POSIX__
    {
        amiga_mem_info_t mi;
        memset(&mi, 0, sizeof(mi));
        if (amiga_mem_query(&mi) == 0) {
            app->exec_free_bytes = mi.exec_free_bytes;
            app->hmem_total_mib  = mi.hmem_total_mib;
            app->hmem_free_mib   = mi.hmem_free_mib;
            app->rad_count       = mi.rad_count;
            if (mi.rad_count > 0 && mi.rad_path[0]) {
                snprintf(app->rad_cache_dir, sizeof(app->rad_cache_dir), "%s/.aw_cache", mi.rad_path);
            }
            if (mi.exec_free_bytes > 0 && mi.exec_free_bytes < (4U * 1024U * 1024U)) {
                aw_apply_mem_profile(app, true, false);
            } else if (mi.hmem_total_mib >= 1024U) {
                aw_apply_mem_profile(app, false, true);
            }
        }
    }
#endif

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--url") == 0 && i + 1 < argc) url = argv[++i];
        else if (strcmp(argv[i], "--download") == 0 && i + 1 < argc) dl_url = argv[++i];
        else if (strcmp(argv[i], "--search-engine") == 0 && i + 1 < argc) {
            int se = aw_search_engine_from_name(argv[++i]);
            if (se >= 0) cli_search_eng = se;
        }
        else if (strcmp(argv[i], "--search") == 0 && i + 1 < argc) cli_search_query = argv[++i];
        else if (strcmp(argv[i], "--open-menu") == 0 && i + 1 < argc) {
            int m = atoi(argv[++i]);
            if (m >= 0 && m < AW_MENU_COUNT) cli_open_menu = m;
        }
        else if (strcmp(argv[i], "--open-favourites") == 0 || strcmp(argv[i], "--open-favorites") == 0) cli_open_favs = true;
        else if (strcmp(argv[i], "--open-downloads") == 0) cli_open_dls = true;
        else if (strcmp(argv[i], "--save-page") == 0) cli_save_page = true;
        else if (strcmp(argv[i], "--print-page") == 0) cli_print_page = true;
        else if (strcmp(argv[i], "--insecure") == 0) app->insecure_tls = true;
        else if (strcmp(argv[i], "--low-mem") == 0) aw_apply_mem_profile(app, true, false);
        else if (strcmp(argv[i], "--high-mem") == 0) aw_apply_mem_profile(app, false, true);
        else if (strcmp(argv[i], "--no-cache") == 0) app->no_cache = true;
        else if (strcmp(argv[i], "--full-ca") == 0) app->use_full_ca = true;
        else if (strcmp(argv[i], "--http2") == 0) app->use_http2 = true;
        else if (strcmp(argv[i], "--http1") == 0) app->use_http2 = false;
        else if (strcmp(argv[i], "--js-engine") == 0 && i + 1 < argc) {
            const char *je = argv[++i];
            if (strcasecmp(je, "mujs") == 0) app->js_engine = AW_JS_ENGINE_MUJS;
            else if (strcasecmp(je, "off") == 0 || strcasecmp(je, "none") == 0) app->js_engine = AW_JS_ENGINE_OFF;
            else app->js_engine = AW_JS_ENGINE_QJS;
        }
        else if (strcmp(argv[i], "--mem-stats") == 0) app->mem_stats = true;
        else if (strcmp(argv[i], "--perf-stats") == 0) app->perf_stats = true;
        else if (strcmp(argv[i], "--no-spawn") == 0) app->no_spawn = true;
        else if (strcmp(argv[i], "--open-devtools") == 0) app->show_devtools = true;
        else if (strcmp(argv[i], "--devtools-network") == 0) { app->show_devtools = true; app->devtools_tab = 1; }
        else if (strcmp(argv[i], "--devtools-memory") == 0) { app->show_devtools = true; app->devtools_tab = 2; }
        else if (strcmp(argv[i], "--ua") == 0 && i + 1 < argc) {
            int up = aw_ua_profile_from_name(argv[++i]);
            if (up >= 0) app->ua_profile = up;
        }
        else if (strcmp(argv[i], "--dump-dom") == 0) dump_dom = true;
        else if (strcmp(argv[i], "--ready-marker") == 0 && i + 1 < argc)
            snprintf(app->ready_marker, sizeof(app->ready_marker), "%s", argv[++i]);
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) app->hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--version") == 0) {
            printf("AmigaWeb 2.1 (MC68060, toolbar.library v47.1, app_struct=%lu B, tab_struct=%lu B)\n",
                   (unsigned long)sizeof(aw_app_t), (unsigned long)sizeof(aw_tab_t));
            free(app);
            return 0;
        }
        else if (argv[i][0] != '-') url = argv[i];
    }

    int cli_ua_override = app->ua_profile;
    bool had_cli_ua = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--ua") == 0 && i + 1 < argc) had_cli_ua = true;
    }
    aw_net_init();
    aw_refresh_downloads_dir(app);
    aw_prefs_load(app);
    if (had_cli_ua) app->ua_profile = cli_ua_override;
    if (cli_search_eng >= 0) app->search_engine = cli_search_eng;
    if (strcmp(url, AW_HOME_URL) == 0 && app->home_url[0]) url = app->home_url;
    aw_favourites_load(app);

    if (dl_url) {
        char saved[256] = "";
        size_t bytes = 0;
        int rc = aw_net_download(app, dl_url, saved, sizeof(saved), &bytes);
        printf("[AW-DL] rc=%d saved='%s' bytes=%lu\n", rc, saved, (unsigned long)bytes);
        fflush(stdout);
        if (dump_dom || app->hold_ms <= 0) {
            if (app->mem_stats) aw_print_mem_stats(app);
            aw_http_cache_clear(app);
            aw_img_cache_clear(app);
            aw_net_shutdown();
            free(app);
            return (rc == 0) ? 0 : 1;
        }
    }

    app->wb_win = amiga_wb_win_open("AmigaWeb 2.1 (MC68060)",
                                    (unsigned long)app->win_w, (unsigned long)app->win_h,
                                    AMIGA_WB_WIN_MENU);
    if (app->wb_win < 0) {
        fprintf(stderr, "[AMIGAWEB-ERR] amiga_wb_win_open failed (%d)\n", app->wb_win);
        fflush(stderr);
        aw_http_cache_clear(app);
        aw_img_cache_clear(app);
        aw_net_shutdown();
        free(app);
        return 1;
    }

    /* Attach native toolbar.library v47.1 window menu bar & docked top icon toolbar */
    aw_sync_win_menu(app);
    aw_setup_toolbar(app);

    /* Drain initial RESIZE emitted by toolbar.library chrome attach so fb matches exact GZZ canvas */
    {
        amiga_wb_event_t ev_boot;
        for (int i = 0; i < 8; i++) {
            if (amiga_wb_win_poll_event(app->wb_win, &ev_boot, 0) <= 0) break;
            if (ev_boot.type == AMIGA_WB_EV_RESIZE && ev_boot.w >= 360 && ev_boot.h >= 240) {
                app->win_w = (int)(ev_boot.w > 1280 ? 1280 : ev_boot.w);
                app->win_h = (int)(ev_boot.h > 1024 ? 1024 : ev_boot.h);
            }
        }
    }

    app->fb = (uint32_t *)calloc((size_t)(app->win_w * app->win_h), sizeof(uint32_t));
    if (!app->fb) {
        fprintf(stderr, "[AMIGAWEB-ERR] fb alloc failed\n");
        fflush(stderr);
        amiga_wb_win_close(app->wb_win);
        aw_http_cache_clear(app);
        aw_img_cache_clear(app);
        aw_net_shutdown();
        free(app);
        return 1;
    }
    /* Paint initial dark loading screen right away so window never looks blank/white */
    for (int i = 0; i < app->win_w * app->win_h; i++) app->fb[i] = 0xFF162032U;
    amiga_wb_win_blit(app->wb_win, app->fb, (unsigned long)app->win_w, (unsigned long)app->win_h);

    uint32_t t_init0 = g_monotonic_ms();
    aw_render_init();
    if (app->perf_stats) {
        fprintf(stderr, "[AMIGAWEB-PHASE] init_ms=%u\n", (unsigned)(g_monotonic_ms() - t_init0));
        fflush(stderr);
    }
    if (cli_search_query && cli_search_query[0]) {
        aw_tab_new(app, NULL);
        char forced_q[AW_MAX_URL];
        snprintf(forced_q, sizeof(forced_q), "?%s", cli_search_query);
        aw_navigate_omnibox(app, &app->tabs[app->active_tab], forced_q);
    } else {
        aw_tab_new(app, url);
    }
    if (cli_save_page) aw_save_current_page(app, NULL, 0, NULL);
    if (cli_open_favs) app->show_bookmarks = true;
    if (cli_open_dls) app->show_downloads = true;
    aw_sync_toolbar_state(app);
    if (dump_dom) aw_dom_dump(&app->tabs[app->active_tab]);
    if (app->mem_stats) aw_print_mem_stats(app);
    if (app->ready_marker[0]) {
        printf("%s\n", app->ready_marker);
        fflush(stdout);
    }

    char rx_port_name[32];
    rx_port_name[0] = '\0';
    int rx_port = amiga_rexx_port_open("AMIGAWEB", rx_port_name, sizeof(rx_port_name));
    if (rx_port >= 0) {
        printf("[AMIGAWEB-AREXX] port='%s'\n", rx_port_name);
        fflush(stdout);
    }

    uint32_t t_start = g_monotonic_ms();
    bool printed_ready = false;

    while (app->running && app->fb) {
        if (rx_port >= 0) {
            char rx_cmd[256];
            int mid = amiga_rexx_port_poll(rx_port, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                char verb[32]; size_t vi = 0; const char *rp = rx_cmd;
                while (*rp == ' ' || *rp == '\t') rp++;
                while (*rp && *rp != ' ' && *rp != '\t' && vi + 1 < sizeof(verb)) verb[vi++] = *rp++;
                verb[vi] = '\0';
                while (*rp == ' ' || *rp == '\t') rp++;
                aw_tab_t *rt = &app->tabs[app->active_tab];
                char rres[256]; rres[0] = '\0';
                int rrc = 0;
                if (strcasecmp(verb, "OPENURL") == 0 && rp[0]) {
                    aw_navigate_omnibox(app, rt, rp);
                    snprintf(rres, sizeof(rres), "OK %s", rt->url);
                } else if (strcasecmp(verb, "GETURL") == 0) {
                    snprintf(rres, sizeof(rres), "%s", rt->url);
                } else if (strcasecmp(verb, "GETTITLE") == 0) {
                    snprintf(rres, sizeof(rres), "%s", rt->title);
                } else if (strcasecmp(verb, "BACK") == 0) {
                    aw_nav_back(app, rt);
                    snprintf(rres, sizeof(rres), "OK");
                } else if (strcasecmp(verb, "FORWARD") == 0) {
                    aw_nav_fwd(app, rt);
                    snprintf(rres, sizeof(rres), "OK");
                } else if (strcasecmp(verb, "RELOAD") == 0) {
                    aw_navigate(app, rt, rt->url, false);
                    snprintf(rres, sizeof(rres), "OK");
                } else if (strcasecmp(verb, "NEWTAB") == 0) {
                    aw_tab_new(app, rp[0] ? rp : AW_HOME_URL);
                    snprintf(rres, sizeof(rres), "OK %d", app->tab_count);
                } else if (strcasecmp(verb, "CLOSETAB") == 0) {
                    aw_tab_close(app, app->active_tab);
                    snprintf(rres, sizeof(rres), "OK %d", app->tab_count);
                } else if (strcasecmp(verb, "FIND") == 0) {
                    snprintf(app->find_query, sizeof(app->find_query), "%s", rp);
                    app->show_find = (rp[0] != '\0');
                    app->find_focused = app->show_find;
                    aw_find_update(app, true);
                    snprintf(rres, sizeof(rres), "OK %d", app->find_matches);
                } else if (strcasecmp(verb, "ZOOM") == 0) {
                    int nz = rp[0] ? atoi(rp) : 100;
                    aw_set_zoom(app, nz);
                    snprintf(rres, sizeof(rres), "OK %d", app->zoom_pct);
                } else if (strcasecmp(verb, "TOOLBAR") == 0 && rp[0]) {
                    int tid = atoi(rp);
                    (void)amiga_wb_win_chrome(app->wb_win, 5, (void *)0, (unsigned long)tid);
                    snprintf(rres, sizeof(rres), "OK %d", tid);
                } else if (strcasecmp(verb, "PRINT") == 0) {
                    aw_print_current_page(app);
                    snprintf(rres, sizeof(rres), "OK");
                } else if (strcasecmp(verb, "SAVE") == 0) {
                    char sp[160]; sp[0] = '\0';
                    int src = aw_save_current_page(app, sp, sizeof(sp), NULL);
                    snprintf(rres, sizeof(rres), "%s", src == 0 ? sp : "ERR");
                    if (src != 0) rrc = 10;
                } else if (strcasecmp(verb, "MEMORY") == 0) {
                    aw_mem_stats_t ms; aw_collect_mem_stats(app, &ms);
                    snprintf(rres, sizeof(rres), "HEAP=%lu IMG=%lu HTTP=%lu",
                             (unsigned long)ms.heap_used, (unsigned long)ms.img_cache_bytes,
                             (unsigned long)ms.http_cache_bytes);
                } else if (strcasecmp(verb, "VERSION") == 0) {
                    snprintf(rres, sizeof(rres), "AmigaWeb 2.1 (MC68060, toolbar.library v47.1)");
                } else if (strcasecmp(verb, "QUIT") == 0) {
                    app->running = false;
                    snprintf(rres, sizeof(rres), "OK");
                } else if (strcasecmp(verb, "HELP") == 0) {
                    snprintf(rres, sizeof(rres), "OPENURL GETURL GETTITLE BACK FORWARD RELOAD NEWTAB CLOSETAB FIND ZOOM TOOLBAR PRINT SAVE MEMORY VERSION QUIT HELP");
                } else {
                    snprintf(rres, sizeof(rres), "ERR unknown command: %s", verb);
                    rrc = 10;
                }
                aw_sync_toolbar_state(app);
                amiga_rexx_port_reply(rx_port, mid, rrc, rres);
                app->dirty = true;
            }
        }
        if (app->toast_msg[0] && g_monotonic_ms() >= app->toast_until_ms) {
            app->toast_msg[0] = 0;
            app->dirty = true;
        }
        if (app->dirty) {
            uint32_t t_r0 = g_monotonic_ms();
            aw_render_frame(app);
            uint32_t t_r1 = g_monotonic_ms();
            app->last_render_ms = t_r1 - t_r0;
            amiga_wb_win_blit(app->wb_win, app->fb, (unsigned long)app->win_w, (unsigned long)app->win_h);
            app->last_blit_ms = g_monotonic_ms() - t_r1;
            app->dirty = false;
            if (!printed_ready) {
                printed_ready = true;
                aw_tab_t *at = &app->tabs[app->active_tab];
                if (app->mem_stats || app->perf_stats) {
                    uint32_t gh = 0, gm = 0; size_t gb = 0;
                    aw_glyph_cache_stats(&gh, &gm, &gb);
                    printf("[AMIGAWEB-PERF] render_ms=%u blit_ms=%u glyph_hits=%u glyph_misses=%u glyph_bytes=%lu http_hits=%u http_misses=%u rad_hits=%u hmem_free=%u rad=%u ca=%s profile=%s\n",
                           (unsigned)app->last_render_ms, (unsigned)app->last_blit_ms,
                           (unsigned)gh, (unsigned)gm, (unsigned long)gb,
                           (unsigned)app->http_cache_hits, (unsigned)app->http_cache_misses,
                           (unsigned)app->rad_cache_hits,
                           (unsigned)app->hmem_free_mib, (unsigned)app->rad_count,
                           app->use_full_ca ? "full" : "fast",
                           app->low_mem ? "low" : (app->high_mem ? "high" : "std"));
                    fflush(stdout);
                }
                printf("[AMIGAWEB-READY] tab='%s' url='%s' status=%ld http=%s tls=%d\n",
                       at->title, at->url, at->last_status,
                       at->http_ver[0] ? at->http_ver : "NONE",
                       at->is_tls ? 1 : 0);
                fflush(stdout);
                if (cli_open_menu >= 0) {
                    (void)amiga_wb_win_chrome(app->wb_win, 6, NULL, (unsigned long)cli_open_menu);
                    cli_open_menu = -1;
                }
                if (cli_print_page) {
                    cli_print_page = false;
                    aw_print_current_page(app);
                }
                t_start = g_monotonic_ms();
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(app->wb_win, &ev, 50) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                app->running = false;
            } else if (ev.type == AMIGA_WB_EV_RESIZE) {
                if (ev.w >= 360 && ev.h >= 240) {
                    (void)aw_ensure_fb(app, (int)ev.w, (int)ev.h);
                }
            } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                aw_handle_toolbar_tile(app, (int)ev.code);
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                int mn = (int)(ev.code & 0x1FU);
                int it = (int)((ev.code >> 5) & 0x3FU);
                aw_exec_menu_cmd(app, mn, it);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                aw_handle_click(app, ev.x, ev.y);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_UP) {
                app->sb_dragging = false;
                app->dirty = true;
            } else if (ev.type == AMIGA_WB_EV_MOUSE_MOVE) {
                aw_handle_mouse_move(app, ev.x, ev.y);
            } else if (ev.type == AMIGA_WB_EV_KEY && app->url_focused) {
                size_t ul = strlen(app->url_edit);
                if (ev.code == 27) {
                    app->url_focused = false;
                    app->dirty = true;
                } else if (ev.code == '\r' || ev.code == '\n') {
                    app->url_focused = false;
                    aw_navigate_omnibox(app, &app->tabs[app->active_tab], app->url_edit);
                    aw_sync_toolbar_state(app);
                } else if (ev.code == 8 || ev.code == 127) {
                    if (ul > 0) app->url_edit[ul - 1] = 0;
                    app->dirty = true;
                } else if (ev.code >= 32 && ev.code < 127 && ul + 1 < sizeof(app->url_edit)) {
                    app->url_edit[ul] = (char)ev.code;
                    app->url_edit[ul + 1] = 0;
                    app->dirty = true;
                }
            } else if (ev.type == AMIGA_WB_EV_KEY && app->find_focused && app->show_find) {
                size_t fl = strlen(app->find_query);
                if (ev.code == 27) {
                    app->show_find = false;
                    app->find_focused = false;
                    aw_sync_toolbar_state(app);
                    app->dirty = true;
                } else if (ev.code == '\r' || ev.code == '\n') {
                    aw_find_step(app, (ev.qual & 0x03U) ? -1 : 1);
                } else if (ev.code == 8 || ev.code == 127) {
                    if (fl > 0) app->find_query[fl - 1] = 0;
                    aw_find_update(app, true);
                } else if (ev.code >= 32 && ev.code < 127 && fl + 1 < sizeof(app->find_query)) {
                    app->find_query[fl] = (char)ev.code;
                    app->find_query[fl + 1] = 0;
                    aw_find_update(app, true);
                }
            } else if (ev.type == AMIGA_WB_EV_KEY && !app->url_focused) {
                aw_tab_t *at = &app->tabs[app->active_tab];
                bool ctrl = (ev.qual & 0x08U) != 0;
                int vh = aw_view_h(app);
                int max_s = (at->content_h > vh) ? (at->content_h - vh) : 0;

                if (ctrl && (ev.code == 0x14 || ev.code == 't' || ev.code == 'T')) {
                    aw_tab_new(app, AW_HOME_URL);
                } else if (ctrl && (ev.code == 0x17 || ev.code == 'w' || ev.code == 'W')) {
                    aw_tab_close(app, app->active_tab);
                } else if (ctrl && (ev.code == 0x13 || ev.code == 's' || ev.code == 'S')) {
                    aw_save_current_page(app, NULL, 0, NULL);
                } else if (ctrl && (ev.code == 0x10 || ev.code == 'p' || ev.code == 'P')) {
                    aw_print_current_page(app);
                } else if (ctrl && (ev.code == 0x04 || ev.code == 'd' || ev.code == 'D')) {
                    aw_favourite_toggle(app, at->title, at->url);
                    aw_sync_win_menu(app);
                } else if (ctrl && (ev.code == 0x06 || ev.code == 'f' || ev.code == 'F')) {
                    app->show_find = true;
                    app->find_focused = true;
                    if (app->find_query[0]) aw_find_update(app, true);
                    app->dirty = true;
                } else if (ctrl && (ev.code == 0x0A || ev.code == 'j' || ev.code == 'J')) {
                    app->show_bookmarks = false;
                    app->show_downloads = !app->show_downloads;
                    app->dirty = true;
                } else if (ctrl && (ev.code == 0x0C || ev.code == 'l' || ev.code == 'L')) {
                    app->url_focused = true;
                    snprintf(app->url_edit, sizeof(app->url_edit), "%s", at->url);
                    app->dirty = true;
                } else if (ctrl && (ev.code == 0x12 || ev.code == 'r' || ev.code == 'R')) {
                    aw_navigate(app, at, at->url, false);
                } else if (ctrl && (ev.code == 0x11 || ev.code == 'q' || ev.code == 'Q')) {
                    app->running = false;
                } else if (ev.code == 27) {
                    app->show_about = false;
                    app->show_bookmarks = false;
                    app->show_downloads = false;
                    app->show_find = false;
                    app->find_focused = false;
                    at->focused_field = -1;
                    app->dirty = true;
                } else if (ev.code == '\t' && at->forms && at->form_count > 0) {
                    int start = (at->focused_field >= 0 && at->focused_field < at->form_count) ? at->focused_field : -1;
                    for (int step = 1; step <= at->form_count; step++) {
                        int cand = (start + step) % at->form_count;
                        if (!at->forms[cand].is_submit && strcasecmp(at->forms[cand].input_type, "hidden") != 0) {
                            at->focused_field = cand;
                            app->dirty = true;
                            break;
                        }
                    }
                } else if (at->forms && at->focused_field >= 0 && at->focused_field < at->form_count) {
                    aw_form_field_t *ff = &at->forms[at->focused_field];
                    size_t vl = strlen(ff->value);
                    if (ev.code == '\r' || ev.code == '\n') {
                        aw_submit_form(app, at, at->focused_field);
                    } else if (ev.code == 8 || ev.code == 127) {
                        if (vl > 0) ff->value[vl - 1] = 0;
                        app->dirty = true;
                    } else if (ev.code >= 32 && ev.code < 127 && vl + 1 < sizeof(ff->value)) {
                        ff->value[vl] = (char)ev.code;
                        ff->value[vl + 1] = 0;
                        app->dirty = true;
                    }
                } else if (ev.code == '+' || ev.code == '=') {
                    aw_set_zoom(app, (app->zoom_pct ? app->zoom_pct : 100) + 10);
                } else if (ev.code == '-') {
                    aw_set_zoom(app, (app->zoom_pct ? app->zoom_pct : 100) - 10);
                } else if (ev.code == '0') {
                    aw_set_zoom(app, 100);
                } else if (ev.code == 'j' || ev.code == 'J') {
                    if (at->scroll_y < max_s) { at->scroll_y += 60; if (at->scroll_y > max_s) at->scroll_y = max_s; app->dirty = true; }
                } else if (ev.code == 'k' || ev.code == 'K') {
                    at->scroll_y = at->scroll_y > 60 ? at->scroll_y - 60 : 0; app->dirty = true;
                } else if (ev.code == ' ') {
                    if (at->scroll_y < max_s) { at->scroll_y += 240; if (at->scroll_y > max_s) at->scroll_y = max_s; app->dirty = true; }
                } else if (ev.code == 'g') {
                    if (at->scroll_y != 0) { at->scroll_y = 0; app->dirty = true; }
                } else if (ev.code == 'G') {
                    if (at->scroll_y != max_s) { at->scroll_y = max_s; app->dirty = true; }
                } else if (ev.code == '/') {
                    app->url_focused = true;
                    snprintf(app->url_edit, sizeof(app->url_edit), "%s", at->url);
                    app->dirty = true;
                } else if (ev.code == 'b' || ev.code == 'B') {
                    aw_nav_back(app, at);
                } else if (ev.code == 'r' || ev.code == 'R') {
                    aw_navigate(app, at, at->url, false);
                }
                aw_sync_toolbar_state(app);
            } else if (ev.type == AMIGA_WB_EV_RAWKEY && !app->url_focused && !app->find_focused) {
                aw_tab_t *at = &app->tabs[app->active_tab];
                if (at->focused_field < 0) {
                    int vh = aw_view_h(app);
                    int max_s = (at->content_h > vh) ? (at->content_h - vh) : 0;
                    if (ev.code == 0x4C) { at->scroll_y = at->scroll_y > 60 ? at->scroll_y - 60 : 0; app->dirty = true; }
                    else if (ev.code == 0x4D) { if (at->scroll_y < max_s) { at->scroll_y += 60; if (at->scroll_y > max_s) at->scroll_y = max_s; app->dirty = true; } }
                    else if (ev.code == 0x48) { at->scroll_y = at->scroll_y > 240 ? at->scroll_y - 240 : 0; app->dirty = true; }
                    else if (ev.code == 0x49) { if (at->scroll_y < max_s) { at->scroll_y += 240; if (at->scroll_y > max_s) at->scroll_y = max_s; app->dirty = true; } }
                    else if (ev.code == 0x70) { if (at->scroll_y != 0) { at->scroll_y = 0; app->dirty = true; } }
                    else if (ev.code == 0x71) { if (at->scroll_y != max_s) { at->scroll_y = max_s; app->dirty = true; } }
                }
            }
        }
        {
            uint32_t now_ms = g_monotonic_ms();
            if (aw_anim_tick(app, now_ms) || aw_media_tick(app, now_ms)) {
                app->dirty = true;
            }
        }
        if (app->hold_ms > 0 && (int)(g_monotonic_ms() - t_start) >= app->hold_ms) {
            app->running = false;
        }
    }

    aw_media_stop_audio();
    if (rx_port >= 0) amiga_rexx_port_close(rx_port);
    amiga_wb_win_close(app->wb_win);
    free(app->fb);
    for (int i = 0; i < app->tab_count; i++) aw_tab_free_all(&app->tabs[i]);
    aw_http_cache_clear(app);
    aw_img_cache_clear(app);
    aw_render_shutdown();
    aw_net_shutdown();
    free(app);
    return 0;
}
