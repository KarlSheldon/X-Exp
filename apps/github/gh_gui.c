/* Clean-room AmI x64 GitHub 1.0 Workbench GUI for MC68060
 * Uses toolbar.library v47.1 window-attached pull-down menus & docked GlowIcon toolbar.
 */
#define _POSIX_C_SOURCE 200809L
#include "gh.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

#define GH_INIT_W   980
#define GH_INIT_H   660
#define GH_CHROME_H 56 /* 22 px window menu bar + 34 px docked toolbar */
#define GH_SIDE_W   168
#define GH_HDR_H    28
#define GH_STAT_H   24
#define GH_PROMPT_H 28
#define GH_CW       8
#define GH_CH       16

static uint32_t *g_fb = NULL;
static size_t g_fb_cap = 0;
static int g_w = GH_INIT_W;
static int g_h = GH_INIT_H - GH_CHROME_H;

static uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static int ensure_fb(int w, int h) {
    if (w < 480) w = 480;
    if (w > 1280) w = 1280;
    if (h < 280) h = 280;
    if (h > 960) h = 960;
    size_t need = (size_t)w * (size_t)h;
    if (!g_fb || need > g_fb_cap) {
        uint32_t *nb = (uint32_t *)realloc(g_fb, need * sizeof(uint32_t));
        if (!nb) return -1;
        g_fb = nb;
        g_fb_cap = need;
    }
    g_w = w; g_h = h;
    return 0;
}

static void rfill(int x, int y, int w, int h, uint32_t col) {
    if (!g_fb || w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > g_w) w = g_w - x;
    if (y + h > g_h) h = g_h - y;
    for (int yy = 0; yy < h; yy++) {
        uint32_t *row = g_fb + (y + yy) * g_w + x;
        for (int xx = 0; xx < w; xx++) row[xx] = col;
    }
}

static void rbox(int x, int y, int w, int h, uint32_t col) {
    rfill(x, y, w, 1, col);
    rfill(x, y + h - 1, w, 1, col);
    rfill(x, y, 1, h, col);
    rfill(x + w - 1, y, 1, h, col);
}

static void draw_ch(int x, int y, unsigned char c, uint32_t col) {
    if (!g_fb || c < 32 || c > 126) return;
    const uint8_t *g = g_bp_ascii_8x16[c - 32];
    for (int r = 0; r < 16; r++) {
        int py = y + r;
        if (py < 0 || py >= g_h) continue;
        uint8_t bits = g[r];
        for (int b = 0; b < 8; b++) {
            if (bits & (0x80U >> b)) {
                int px = x + b;
                if (px >= 0 && px < g_w) g_fb[py * g_w + px] = col;
            }
        }
    }
}

static void draw_str(int x, int y, const char *s, uint32_t col, int max_chars) {
    if (!s) return;
    int n = 0;
    while (*s && (max_chars < 0 || n < max_chars)) {
        if (*s == '\n' || *s == '\r') break;
        draw_ch(x, y, (unsigned char)*s++, col);
        x += GH_CW;
        n++;
    }
}

static void draw_badge(int x, int y, const char *txt, uint32_t bg, uint32_t fg) {
    int n = (int)strlen(txt);
    int bw = n * GH_CW + 12;
    rfill(x, y, bw, 18, bg);
    draw_str(x + 6, y + 1, txt, fg, n);
}

static void setup_chrome(int win) {
    /* Window-attached pull-down menu bar (6 menus, 38 items) */
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 7;
    strcpy(ms.menu_titles[0], "Repository");
    strcpy(ms.menu_titles[1], "Git");
    strcpy(ms.menu_titles[2], "GitHub");
    strcpy(ms.menu_titles[3], "Issues/PRs");
    strcpy(ms.menu_titles[4], "View");
    strcpy(ms.menu_titles[5], "Help");
    strcpy(ms.menu_titles[6], "Edit");
    int k = 0;
    /* 0: Repository (7) */
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Open Local Repo...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Clone Repository...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "New / Init Repo");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Refresh (F5)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Open Repo in Browser");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Set GitHub Slug...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Print...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Quit");
    /* 1: Git (9) */
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Stage All (add -A)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Commit Changes...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Fetch (git fetch)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Pull (git pull)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Push (git push)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "New Branch...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Stash Push");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Stash Pop");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Run git fsck");
    /* 2: GitHub (6) */
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Sign In (PAT Token)...");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Set Username...");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Load User Repos");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Search GitHub...");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "User Profile");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Sign Out");
    /* 3: Issues/PRs (5) */
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Refresh Issues");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Filter: Open Issues");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Filter: Closed Issues");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "New Issue...");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Refresh Pull Requests");
    /* 4: View (8) */
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Dashboard");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Changes & Diff");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Commit History");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Branches & Tags");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "GitHub Repos");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Releases");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Toggle Sidebar");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Cycle Theme (F9)");
    /* 5: Help (4) */
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Git CLI Version");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "API Rate Limit");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Keyboard Shortcuts (F1)");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "About AmI x64 GitHub");
    /* 6: Edit (3) */
    ms.items[k].menu_idx = 6; strcpy(ms.items[k++].label, "Cut");
    ms.items[k].menu_idx = 6; strcpy(ms.items[k++].label, "Copy");
    ms.items[k].menu_idx = 6; strcpy(ms.items[k++].label, "Paste");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(win, 0, &ms, 1);

    /* Docked GlowIcon top toolbar (14 buttons, fits cleanly in 980 px) */
    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 64; tb.tile_h = 26; tb.pad = 4; tb.gap = 3; tb.count = 14;
    const struct { uint16_t id, icon; const char *lbl; const char *tip; } btns[14] = {
        { 1,  2,  "Open",   "Open local Git repo" },
        { 2,  1,  "Clone",  "Clone repository URL" },
        { 3,  9,  "Refr",   "Refresh repo (F5)" },
        { 4,  24, "Diff",   "Changes & unified diff" },
        { 5,  3,  "Stage",  "Stage all changes" },
        { 6,  5,  "Commit", "Commit staged changes" },
        { 7,  7,  "Pull",   "git pull" },
        { 8,  6,  "Push",   "git push" },
        { 9,  20, "Branch", "New / switch branch" },
        { 10, 14, "Issues", "GitHub Issues" },
        { 11, 15, "PRs",    "GitHub Pull Requests" },
        { 12, 10, "Search", "Search GitHub repos" },
        { 13, 8,  "Token",  "Set GitHub PAT token" },
        { 14, 22, "Theme",  "Cycle UI theme (F9)" }
    };
    for (int i = 0; i < 14; i++) {
        tb.tiles[i].tile_id = btns[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = 0x0010; /* TBF_SHOWLABEL */
        tb.tiles[i].gfx_type = 3;   /* TBG_BUILTIN */
        tb.tiles[i].gfx_ptr = btns[i].icon;
        strcpy(tb.tiles[i].label, btns[i].lbl);
        strcpy(tb.tiles[i].tooltip, btns[i].tip);
    }
    (void)amiga_wb_win_chrome(win, 1, &tb, 0);
}

static void start_prompt(gh_app_t *app, gh_prompt_t kind, const char *label, const char *seed) {
    app->prompt = kind;
    snprintf(app->prompt_label, sizeof(app->prompt_label), "%s", label);
    snprintf(app->prompt_buf, sizeof(app->prompt_buf), "%s", seed ? seed : "");
    app->prompt_len = (int)strlen(app->prompt_buf);
    app->overlay = 0;
    app->dirty = 1;
}

static void submit_prompt(gh_app_t *app) {
    gh_prompt_t p = app->prompt;
    char val[256];
    snprintf(val, sizeof(val), "%s", app->prompt_buf);
    app->prompt = GH_PROMPT_NONE;
    app->prompt_buf[0] = '\0';
    app->prompt_len = 0;
    if (!val[0]) { app->dirty = 1; return; }
    switch (p) {
        case GH_PROMPT_OPEN_PATH:  gh_git_open(app, val); break;
        case GH_PROMPT_CLONE_URL: {
            char dest[256];
            const char *sl = strrchr(val, '/');
            const char *nm = sl ? sl + 1 : "repo";
            snprintf(dest, sizeof(dest), "%s", nm);
            size_t nl = strlen(dest);
            if (nl > 4 && strcmp(dest + nl - 4, ".git") == 0) dest[nl - 4] = '\0';
            gh_git_clone(app, val, dest);
            break;
        }
        case GH_PROMPT_COMMIT_MSG: gh_git_commit(app, val); break;
        case GH_PROMPT_NEW_BRANCH: gh_git_new_branch(app, val); break;
        case GH_PROMPT_SEARCH:
            app->view = GH_VIEW_REPOS;
            app->sel_idx = 0; app->list_scroll = 0;
            gh_api_search_repos(app, val);
            break;
        case GH_PROMPT_GH_USER:
            snprintf(app->gh_user, sizeof(app->gh_user), "%s", val);
            app->view = GH_VIEW_REPOS;
            gh_api_fetch_user_repos(app, val);
            break;
        case GH_PROMPT_GH_TOKEN:
            gh_token_save(app, val);
            break;
        case GH_PROMPT_NEW_ISSUE:
            gh_api_create_issue(app, app->gh_owner_repo, val, "Created from AmI x64 GitHub on AmigaOS 68k.");
            break;
        case GH_PROMPT_GH_REPO:
            snprintf(app->gh_owner_repo, sizeof(app->gh_owner_repo), "%s", val);
            gh_set_status(app, 0, "Target GitHub repo set to %s", app->gh_owner_repo);
            break;
        default: break;
    }
    app->dirty = 1;
}

static void handle_toolbar(gh_app_t *app, uint16_t id) {
    app->overlay = 0;
    switch (id) {
        case 1: start_prompt(app, GH_PROMPT_OPEN_PATH, "Open Repo Path:", app->repo_path); break;
        case 2: start_prompt(app, GH_PROMPT_CLONE_URL, "Clone URL:", "https://github.com/KarlSheldon/AI-X.git"); break;
        case 3: gh_git_refresh(app); break;
        case 4: app->view = GH_VIEW_CHANGES; app->sel_idx = 0; app->list_scroll = 0; app->dirty = 1; break;
        case 5: gh_git_stage_all(app); break;
        case 6: start_prompt(app, GH_PROMPT_COMMIT_MSG, "Commit Message:", ""); break;
        case 7: gh_git_run_simple(app, "pull", "Pulled latest changes"); break;
        case 8: gh_git_run_simple(app, "push", "Pushed to remote"); break;
        case 9: start_prompt(app, GH_PROMPT_NEW_BRANCH, "New Branch Name:", ""); break;
        case 10: app->view = GH_VIEW_ISSUES; app->sel_idx = 0; app->list_scroll = 0; gh_api_fetch_issues(app, app->gh_owner_repo); break;
        case 11: app->view = GH_VIEW_PULLS;  app->sel_idx = 0; app->list_scroll = 0; gh_api_fetch_pulls(app, app->gh_owner_repo); break;
        case 12: start_prompt(app, GH_PROMPT_SEARCH, "Search GitHub:", "amiga"); break;
        case 13: start_prompt(app, GH_PROMPT_GH_TOKEN, "GitHub PAT Token:", ""); break;
        case 14: app->theme_idx = (app->theme_idx + 1) % 4; gh_set_status(app, 0, "Theme: %s", g_gh_themes[app->theme_idx].name); break;
        default: break;
    }
}

static void handle_menu(int win, gh_app_t *app, int menu, int item) {
    app->overlay = 0;
    if (menu == 0) { /* Repository */
        switch (item) {
            case 0: {
                char chosen[256];
                if (amiga_wb_select_folder_dialog("Select Git Repository Folder",
                                                  app->repo_path[0] ? app->repo_path : "/sys",
                                                  chosen, sizeof(chosen)) > 0) {
                    strncpy(app->repo_path, chosen, sizeof(app->repo_path) - 1);
                    app->repo_path[sizeof(app->repo_path) - 1] = '\0';
                    gh_git_refresh(app);
                    gh_set_status(app, 0, "Opened repo: %s", app->repo_path);
                }
                break;
            }
            case 1: start_prompt(app, GH_PROMPT_CLONE_URL, "Clone URL:", "https://github.com/KarlSheldon/AI-X.git"); break;
            case 2: gh_git_init_repo(app, app->repo_path); break;
            case 3: gh_git_refresh(app); break;
            case 4: {
                char url[256];
                snprintf(url, sizeof(url), "https://github.com/%s", app->gh_owner_repo);
                char cmd[320];
                snprintf(cmd, sizeof(cmd), "/usr/bin/amigaweb '%s' &", url);
                (void)system(cmd);
                gh_set_status(app, 0, "Launching AmigaWeb: %s", url);
                break;
            }
            case 5: start_prompt(app, GH_PROMPT_GH_REPO, "GitHub owner/repo:", app->gh_owner_repo); break;
            case 6:
                (void)amiga_wb_print_window(win, app->gh_owner_repo[0] ? app->gh_owner_repo : "AmiGitHub", 0, 0);
                gh_set_status(app, 0, "Opened Print dialog (PDF default if no printer)");
                break;
            case 7: app->running = 0; break;
        }
    } else if (menu == 1) { /* Git */
        switch (item) {
            case 0: gh_git_stage_all(app); break;
            case 1: start_prompt(app, GH_PROMPT_COMMIT_MSG, "Commit Message:", ""); break;
            case 2: gh_git_run_simple(app, "fetch", "Fetched remotes"); break;
            case 3: gh_git_run_simple(app, "pull", "Pulled latest changes"); break;
            case 4: gh_git_run_simple(app, "push", "Pushed to remote"); break;
            case 5: start_prompt(app, GH_PROMPT_NEW_BRANCH, "New Branch Name:", ""); break;
            case 6: gh_git_run_simple(app, "stash push", "Stashed working changes"); break;
            case 7: gh_git_run_simple(app, "stash pop", "Popped stash"); break;
            case 8: gh_git_run_simple(app, "fsck --no-dangling", "git fsck OK"); break;
        }
    } else if (menu == 2) { /* GitHub */
        switch (item) {
            case 0: start_prompt(app, GH_PROMPT_GH_TOKEN, "GitHub PAT Token:", ""); break;
            case 1: start_prompt(app, GH_PROMPT_GH_USER, "GitHub Username:", app->gh_user); break;
            case 2: app->view = GH_VIEW_REPOS; gh_api_fetch_user_repos(app, app->gh_user); break;
            case 3: start_prompt(app, GH_PROMPT_SEARCH, "Search GitHub:", "amiga"); break;
            case 4: gh_api_fetch_profile(app); break;
            case 5: gh_token_clear(app); break;
        }
    } else if (menu == 3) { /* Issues/PRs */
        switch (item) {
            case 0: app->view = GH_VIEW_ISSUES; gh_api_fetch_issues(app, app->gh_owner_repo); break;
            case 1: app->issue_filter = 0; app->view = GH_VIEW_ISSUES; gh_api_fetch_issues(app, app->gh_owner_repo); break;
            case 2: app->issue_filter = 1; app->view = GH_VIEW_ISSUES; gh_api_fetch_issues(app, app->gh_owner_repo); break;
            case 3: start_prompt(app, GH_PROMPT_NEW_ISSUE, "New Issue Title:", ""); break;
            case 4: app->view = GH_VIEW_PULLS; gh_api_fetch_pulls(app, app->gh_owner_repo); break;
        }
    } else if (menu == 4) { /* View */
        switch (item) {
            case 0: app->view = GH_VIEW_DASHBOARD; break;
            case 1: app->view = GH_VIEW_CHANGES; break;
            case 2: app->view = GH_VIEW_HISTORY; break;
            case 3: app->view = GH_VIEW_BRANCHES; break;
            case 4: app->view = GH_VIEW_REPOS; break;
            case 5: app->view = GH_VIEW_RELEASES; gh_api_fetch_releases(app, app->gh_owner_repo); break;
            case 6: app->show_sidebar = !app->show_sidebar; break;
            case 7: app->theme_idx = (app->theme_idx + 1) % 4; break;
        }
        app->sel_idx = 0; app->list_scroll = 0; app->detail_scroll = 0;
        app->dirty = 1;
    } else if (menu == 5) { /* Help */
        switch (item) {
            case 0: gh_git_probe_version(app); gh_set_status(app, 0, "%s", app->git_version); break;
            case 1: gh_api_fetch_rate_limit(app); break;
            case 2: app->overlay = 1; app->dirty = 1; break;
            case 3: app->overlay = 2; app->dirty = 1; break;
        }
    } else if (menu == 6) { /* Edit */
        if (item == 0 && app->prompt != GH_PROMPT_NONE) {
            (void)amiga_clip_write_ex(0, app->prompt_buf, (unsigned long)strlen(app->prompt_buf), 0, "AmIGitHub");
            app->prompt_buf[0] = '\0'; app->prompt_len = 0; app->dirty = 1;
        } else if (item == 1 || item == 0) {
            const char *txt = (app->prompt != GH_PROMPT_NONE) ? app->prompt_buf : app->repo_path;
            (void)amiga_clip_write_ex(0, txt, (unsigned long)strlen(txt), 0, "AmIGitHub");
            gh_set_status(app, 0, "Copied to clipboard: %s", txt);
        } else if (item == 2 && app->prompt != GH_PROMPT_NONE) {
            char clip[200];
            int n = amiga_clip_read(0, clip, sizeof(clip) - 1);
            if (n > 0) {
                clip[n] = '\0';
                strncpy(app->prompt_buf, clip, sizeof(app->prompt_buf) - 1);
                app->prompt_buf[sizeof(app->prompt_buf) - 1] = '\0';
                app->prompt_len = (int)strlen(app->prompt_buf);
                app->dirty = 1;
            }
        }
    }
}

static void draw_diff_lines(const gh_app_t *app, const gh_theme_t *t, int x, int y, int w, int h, const char *text) {
    rfill(x, y, w, h, t->panel_bg);
    rbox(x, y, w, h, t->border);
    int max_rows = (h - 8) / GH_CH;
    int max_cols = (w - 16) / GH_CW;
    if (max_rows < 1 || max_cols < 4) return;
    const char *p = text ? text : "";
    int skip = app->detail_scroll;
    while (skip > 0 && *p) {
        const char *nl = strchr(p, '\n');
        if (!nl) { p += strlen(p); break; }
        p = nl + 1;
        skip--;
    }
    int r = 0;
    while (r < max_rows && *p) {
        const char *nl = strchr(p, '\n');
        int len = nl ? (int)(nl - p) : (int)strlen(p);
        int ry = y + 4 + r * GH_CH;
        uint32_t fg = t->fg, bg = 0;
        if (len > 0 && p[0] == '+' && !(len >= 3 && p[1] == '+' && p[2] == '+')) {
            fg = t->green; bg = (t->bg == 0xFFFFFFFFU) ? 0xFFE6FFECU : 0xFF12261EU;
        } else if (len > 0 && p[0] == '-' && !(len >= 3 && p[1] == '-' && p[2] == '-')) {
            fg = t->red; bg = (t->bg == 0xFFFFFFFFU) ? 0xFFFFEBE9U : 0xFF2B1418U;
        } else if (len >= 2 && p[0] == '@' && p[1] == '@') {
            fg = t->cyan; bg = (t->bg == 0xFFFFFFFFU) ? 0xFFDDF4FFU : 0xFF122233U;
        } else if (strncmp(p, "diff --git", 10) == 0 || strncmp(p, "commit ", 7) == 0) {
            fg = t->accent;
        } else if (strncmp(p, "Author:", 7) == 0 || strncmp(p, "Date:", 5) == 0) {
            fg = t->yellow;
        }
        if (bg) rfill(x + 2, ry, w - 4, GH_CH, bg);
        char line[256];
        int cl = len < (int)sizeof(line) - 1 ? len : (int)sizeof(line) - 1;
        memcpy(line, p, (size_t)cl);
        line[cl] = '\0';
        draw_str(x + 8, ry, line, fg, max_cols);
        r++;
        if (!nl) break;
        p = nl + 1;
    }
}

static void render_sidebar(const gh_app_t *app, const gh_theme_t *t, int h) {
    rfill(0, 0, GH_SIDE_W, h, t->side_bg);
    rfill(GH_SIDE_W - 1, 0, 1, h, t->border);
    draw_str(12, 10, "AiXGitHub", t->accent, 18);
    draw_str(12, 28, app->gh_token[0] ? "AUTH: PAT OK" : "AUTH: Public",
             app->gh_token[0] ? t->green : t->muted, 18);
    rfill(8, 48, GH_SIDE_W - 16, 1, t->border);

    const char *labels[GH_VIEW_COUNT] = {
        "Dashboard", "Changes", "History", "Branches",
        "GH Repos", "Issues", "Pull Reqs", "Releases"
    };
    int counts[GH_VIEW_COUNT] = {
        0, app->n_files, app->n_commits, app->n_branches,
        app->n_repos, app->n_issues, app->n_pulls, app->n_releases
    };
    for (int i = 0; i < GH_VIEW_COUNT; i++) {
        int iy = 58 + i * 28;
        int sel = ((int)app->view == i);
        if (sel) {
            rfill(6, iy, GH_SIDE_W - 12, 24, t->side_sel);
            rfill(6, iy, 3, 24, t->accent);
        }
        draw_str(14, iy + 4, labels[i], sel ? t->accent_fg : t->side_fg, 13);
        if (counts[i] > 0) {
            char cb[12];
            snprintf(cb, sizeof(cb), "%d", counts[i]);
            draw_str(GH_SIDE_W - 36, iy + 4, cb, sel ? t->accent_fg : t->muted, 4);
        }
    }

    int by = h - 82;
    rfill(8, by, GH_SIDE_W - 16, 1, t->border);
    draw_str(12, by + 8, "Target Slug:", t->muted, 18);
    draw_str(12, by + 26, app->gh_owner_repo, t->cyan, 18);
    draw_str(12, by + 46, "Branch:", t->muted, 18);
    draw_str(12, by + 62, app->branch[0] ? app->branch : "(none)", t->green, 18);
}

static void render_gui(int win, gh_app_t *app) {
    const gh_theme_t *t = &g_gh_themes[app->theme_idx & 3];
    int prompt_h = (app->prompt != GH_PROMPT_NONE) ? GH_PROMPT_H : 0;
    int body_h = g_h - GH_STAT_H - prompt_h;
    int mx = app->show_sidebar ? GH_SIDE_W : 0;
    int mw = g_w - mx;

    rfill(0, 0, g_w, g_h, t->bg);
    if (app->show_sidebar) render_sidebar(app, t, body_h);

    /* Main header bar */
    rfill(mx, 0, mw, GH_HDR_H, t->panel_alt);
    rfill(mx, GH_HDR_H - 1, mw, 1, t->border);
    const char *vtitles[GH_VIEW_COUNT] = {
        "Dashboard", "Working Tree Changes & Diff", "Commit History & Graph",
        "Branches & Tags", "GitHub Repositories", "GitHub Issues",
        "GitHub Pull Requests", "GitHub Releases"
    };
    draw_str(mx + 12, 6, vtitles[app->view], t->fg, 40);
    if (app->is_git_repo && app->branch[0]) {
        char br[48];
        snprintf(br, sizeof(br), " %s ", app->branch);
        draw_badge(mx + mw - (int)strlen(br) * GH_CW - 28, 5, br, t->accent, t->accent_fg);
    }

    int cy = GH_HDR_H + 8;
    int ch = body_h - GH_HDR_H - 12;

    if (app->view == GH_VIEW_DASHBOARD) {
        int card_w = (mw - 36) / 3;
        const char *ct[3] = { "Local Repository", "Working Tree", "GitHub Remote" };
        char cv[3][48], cs[3][64];
        snprintf(cv[0], 48, "%s", app->is_git_repo ? app->branch : "Not Opened");
        snprintf(cs[0], 64, "%d commits, %d branches", app->n_commits, app->n_branches);
        snprintf(cv[1], 48, "%d File(s)", app->n_files);
        snprintf(cs[1], 64, "%d staged, %d mod, %d untr", app->n_staged, app->n_modified, app->n_untracked);
        snprintf(cv[2], 48, "%s", app->gh_owner_repo);
        snprintf(cs[2], 64, "user=%s %s", app->gh_user, app->gh_token[0] ? "(PAT)" : "(public)");
        uint32_t ccol[3] = { t->accent, app->n_files ? t->yellow : t->green, t->purple };
        for (int i = 0; i < 3; i++) {
            int cx = mx + 12 + i * (card_w + 6);
            rfill(cx, cy, card_w, 72, t->panel_bg);
            rbox(cx, cy, card_w, 72, t->border);
            rfill(cx, cy, card_w, 3, ccol[i]);
            draw_str(cx + 10, cy + 12, ct[i], t->muted, (card_w - 20) / GH_CW);
            draw_str(cx + 10, cy + 30, cv[i], t->fg, (card_w - 20) / GH_CW);
            draw_str(cx + 10, cy + 50, cs[i], t->muted, (card_w - 20) / GH_CW);
        }
        int dy = cy + 84;
        int dh = ch - 84;
        rfill(mx + 12, dy, mw - 24, dh, t->panel_bg);
        rbox(mx + 12, dy, mw - 24, dh, t->border);
        draw_str(mx + 22, dy + 8, app->is_git_repo ? "Recent Commits" : "Getting Started", t->accent, 40);
        draw_str(mx + 22, dy + 28, app->repo_path, t->muted, (mw - 48) / GH_CW);
        rfill(mx + 20, dy + 48, mw - 40, 1, t->border);
        if (app->is_git_repo && app->n_commits > 0) {
            int maxr = (dh - 58) / 22;
            for (int i = 0; i < app->n_commits && i < maxr; i++) {
                int ry = dy + 56 + i * 22;
                gh_commit_t *c = &app->commits[i];
                draw_str(mx + 24, ry, "*", t->green, 1);
                draw_str(mx + 40, ry, c->hash, t->yellow, 8);
                draw_str(mx + 112, ry, c->date, t->muted, 10);
                draw_str(mx + 202, ry, c->subject, t->fg, (mw - 240) / GH_CW);
            }
        } else {
            draw_str(mx + 24, dy + 62, "1. Click 'Open' to browse a local Git repository.", t->fg, 64);
            draw_str(mx + 24, dy + 84, "2. Click 'Clone' to clone https://github.com/owner/repo.git", t->fg, 64);
            draw_str(mx + 24, dy + 106, "3. Click 'Search' or 'Issues' / 'PRs' to query GitHub API.", t->fg, 64);
            draw_str(mx + 24, dy + 128, "4. Use 'Git' menu for stage, commit, pull, push, branch, stash.", t->fg, 64);
            draw_str(mx + 24, dy + 158, app->git_version, t->cyan, 64);
        }
    } else if (app->view == GH_VIEW_CHANGES) {
        int lw = mw * 36 / 100;
        if (lw < 210) lw = 210;
        int rx = mx + 12 + lw + 8;
        int rw = mw - 24 - lw - 8;
        rfill(mx + 12, cy, lw, ch, t->panel_bg);
        rbox(mx + 12, cy, lw, ch, t->border);
        draw_str(mx + 20, cy + 6, "Files (click=diff, dbl=stage)", t->muted, (lw - 16) / GH_CW);
        rfill(mx + 12, cy + 26, lw, 1, t->border);
        int maxr = (ch - 32) / 20;
        for (int i = app->list_scroll; i < app->n_files && i < app->list_scroll + maxr; i++) {
            int ry = cy + 30 + (i - app->list_scroll) * 20;
            gh_file_t *f = &app->files[i];
            if (i == app->sel_idx) rfill(mx + 14, ry, lw - 4, 19, t->sel_bg);
            char st[4] = { f->x_st, f->y_st, ' ', 0 };
            uint32_t sc = (f->x_st == '?') ? t->yellow : (f->x_st != ' ' ? t->green : t->red);
            draw_str(mx + 20, ry + 1, st, (i == app->sel_idx) ? t->sel_fg : sc, 3);
            draw_str(mx + 44, ry + 1, f->path, (i == app->sel_idx) ? t->sel_fg : t->fg, (lw - 52) / GH_CW);
        }
        draw_diff_lines(app, t, rx, cy, rw, ch, app->diff_buf);
    } else if (app->view == GH_VIEW_HISTORY) {
        int lh = ch * 48 / 100;
        int dy = cy + lh + 8;
        int dh = ch - lh - 8;
        rfill(mx + 12, cy, mw - 24, lh, t->panel_bg);
        rbox(mx + 12, cy, mw - 24, lh, t->border);
        int maxr = (lh - 12) / 20;
        for (int i = app->list_scroll; i < app->n_commits && i < app->list_scroll + maxr; i++) {
            int ry = cy + 6 + (i - app->list_scroll) * 20;
            gh_commit_t *c = &app->commits[i];
            if (i == app->sel_idx) rfill(mx + 14, ry, mw - 28, 19, t->sel_bg);
            /* Graph lane dot & vertical connector */
            uint32_t lc = (i % 3 == 0) ? t->green : ((i % 3 == 1) ? t->cyan : t->purple);
            rfill(mx + 26, ry + 5, 8, 8, lc);
            if (i + 1 < app->n_commits) rfill(mx + 29, ry + 13, 2, 12, t->border);
            uint32_t fg = (i == app->sel_idx) ? t->sel_fg : t->fg;
            draw_str(mx + 44, ry + 1, c->hash, (i == app->sel_idx) ? t->sel_fg : t->yellow, 8);
            draw_str(mx + 116, ry + 1, c->date, (i == app->sel_idx) ? t->sel_fg : t->muted, 10);
            draw_str(mx + 206, ry + 1, c->author, (i == app->sel_idx) ? t->sel_fg : t->cyan, 14);
            draw_str(mx + 328, ry + 1, c->subject, fg, (mw - 350) / GH_CW);
        }
        draw_diff_lines(app, t, mx + 12, dy, mw - 24, dh, app->diff_buf);
    } else if (app->view == GH_VIEW_BRANCHES) {
        int bw = (mw - 32) / 2;
        rfill(mx + 12, cy, bw, ch, t->panel_bg);
        rbox(mx + 12, cy, bw, ch, t->border);
        draw_str(mx + 22, cy + 8, "Branches (click to checkout)", t->accent, (bw - 24) / GH_CW);
        rfill(mx + 12, cy + 28, bw, 1, t->border);
        int maxr = (ch - 36) / 20;
        for (int i = 0; i < app->n_branches && i < maxr; i++) {
            int ry = cy + 34 + i * 20;
            gh_branch_t *b = &app->branches[i];
            if (i == app->sel_idx) rfill(mx + 14, ry, bw - 4, 19, t->sel_bg);
            draw_str(mx + 22, ry + 1, b->is_current ? "*" : " ", t->green, 1);
            draw_str(mx + 38, ry + 1, b->name,
                     b->is_current ? t->green : (b->is_remote ? t->purple : t->fg),
                     (bw - 48) / GH_CW);
        }
        int tx = mx + 20 + bw;
        rfill(tx, cy, bw, ch, t->panel_bg);
        rbox(tx, cy, bw, ch, t->border);
        draw_str(tx + 10, cy + 8, "Tags", t->yellow, (bw - 20) / GH_CW);
        rfill(tx, cy + 28, bw, 1, t->border);
        for (int i = 0; i < app->n_tags && i < maxr; i++) {
            draw_str(tx + 14, cy + 34 + i * 20, app->tags[i].name, t->fg, (bw - 24) / GH_CW);
        }
    } else if (app->view == GH_VIEW_REPOS) {
        rfill(mx + 12, cy, mw - 24, ch, t->panel_bg);
        rbox(mx + 12, cy, mw - 24, ch, t->border);
        if (app->n_repos == 0) {
            draw_str(mx + 24, cy + 24, "No GitHub repos loaded. Use GitHub -> Load User Repos or Search.", t->muted, (mw - 48) / GH_CW);
        } else {
            int maxr = (ch - 12) / 38;
            for (int i = app->list_scroll; i < app->n_repos && i < app->list_scroll + maxr; i++) {
                int ry = cy + 6 + (i - app->list_scroll) * 38;
                gh_repo_t *r = &app->repos[i];
                if (i == app->sel_idx) rfill(mx + 14, ry, mw - 28, 36, t->sel_bg);
                draw_str(mx + 22, ry + 2, r->full_name, (i == app->sel_idx) ? t->sel_fg : t->accent, 42);
                char meta[64];
                snprintf(meta, sizeof(meta), "*%d  fork:%d  %s", r->stars, r->forks, r->language[0] ? r->language : "-");
                draw_str(mx + mw - 250, ry + 2, meta, (i == app->sel_idx) ? t->sel_fg : t->yellow, 28);
                draw_str(mx + 22, ry + 19, r->description[0] ? r->description : "(no description)",
                         (i == app->sel_idx) ? t->sel_fg : t->muted, (mw - 60) / GH_CW);
            }
        }
    } else if (app->view == GH_VIEW_ISSUES || app->view == GH_VIEW_PULLS) {
        int is_pr = (app->view == GH_VIEW_PULLS);
        gh_issue_t *arr = is_pr ? app->pulls : app->issues;
        int cnt = is_pr ? app->n_pulls : app->n_issues;
        int lh = ch * 55 / 100;
        rfill(mx + 12, cy, mw - 24, lh, t->panel_bg);
        rbox(mx + 12, cy, mw - 24, lh, t->border);
        if (cnt == 0) {
            draw_str(mx + 24, cy + 24, is_pr ? "No PRs loaded. Click PRs toolbar button." : "No Issues loaded. Click Issues toolbar button.",
                     t->muted, (mw - 48) / GH_CW);
        } else {
            int maxr = (lh - 12) / 22;
            for (int i = app->list_scroll; i < cnt && i < app->list_scroll + maxr; i++) {
                int ry = cy + 6 + (i - app->list_scroll) * 22;
                gh_issue_t *it = &arr[i];
                if (i == app->sel_idx) rfill(mx + 14, ry, mw - 28, 21, t->sel_bg);
                uint32_t sc = (strcmp(it->state, "open") == 0) ? t->green : t->purple;
                char nb[16];
                snprintf(nb, sizeof(nb), "#%-5d", it->number);
                draw_str(mx + 22, ry + 2, nb, sc, 7);
                draw_str(mx + 84, ry + 2, it->title, (i == app->sel_idx) ? t->sel_fg : t->fg, (mw - 260) / GH_CW);
                draw_str(mx + mw - 160, ry + 2, it->author, t->muted, 16);
            }
        }
        const char *btxt = (app->sel_idx >= 0 && app->sel_idx < cnt) ? arr[app->sel_idx].body : app->detail_buf;
        draw_diff_lines(app, t, mx + 12, cy + lh + 8, mw - 24, ch - lh - 8, btxt[0] ? btxt : "(no description)");
    } else if (app->view == GH_VIEW_RELEASES) {
        rfill(mx + 12, cy, mw - 24, ch, t->panel_bg);
        rbox(mx + 12, cy, mw - 24, ch, t->border);
        if (app->n_releases == 0) {
            draw_str(mx + 24, cy + 24, "No releases loaded. Use View -> Releases.", t->muted, 60);
        } else {
            int maxr = (ch - 12) / 36;
            for (int i = 0; i < app->n_releases && i < maxr; i++) {
                int ry = cy + 6 + i * 36;
                gh_release_t *rl = &app->releases[i];
                draw_badge(mx + 20, ry + 2, rl->tag, t->accent, t->accent_fg);
                draw_str(mx + 140, ry + 2, rl->name, t->fg, (mw - 280) / GH_CW);
                draw_str(mx + mw - 120, ry + 2, rl->published, t->muted, 12);
                draw_str(mx + 24, ry + 20, rl->body, t->muted, (mw - 60) / GH_CW);
            }
        }
    }

    /* Inline prompt bar */
    if (app->prompt != GH_PROMPT_NONE) {
        int py = g_h - GH_STAT_H - GH_PROMPT_H;
        rfill(0, py, g_w, GH_PROMPT_H, t->panel_alt);
        rfill(0, py, g_w, 1, t->accent);
        draw_str(12, py + 6, app->prompt_label, t->accent, 24);
        int fx = 12 + ((int)strlen(app->prompt_label) + 1) * GH_CW;
        int fw = g_w - fx - 14;
        rfill(fx, py + 4, fw, 20, t->bg);
        rbox(fx, py + 4, fw, 20, t->border);
        if (app->prompt == GH_PROMPT_GH_TOKEN) {
            char mask[256];
            int ml = app->prompt_len < 255 ? app->prompt_len : 255;
            memset(mask, '*', (size_t)ml);
            mask[ml] = '\0';
            draw_str(fx + 6, py + 6, mask, t->fg, (fw - 12) / GH_CW);
        } else {
            draw_str(fx + 6, py + 6, app->prompt_buf, t->fg, (fw - 12) / GH_CW);
        }
    }

    /* Bottom status bar */
    int sy = g_h - GH_STAT_H;
    rfill(0, sy, g_w, GH_STAT_H, t->status_bg);
    rfill(0, sy, g_w, 1, t->border);
    draw_str(10, sy + 4, app->status, app->status_is_err ? t->red : t->status_fg, (g_w - 220) / GH_CW);
    char right[48];
    if (app->gh_rate_rem >= 0) snprintf(right, sizeof(right), "API:%d  %s", app->gh_rate_rem, t->name);
    else snprintf(right, sizeof(right), "%s", t->name);
    draw_str(g_w - (int)strlen(right) * GH_CW - 12, sy + 4, right, t->muted, 24);

    /* Overlay modal (Shortcuts / About) */
    if (app->overlay) {
        int ow = 500, oh = 240;
        int ox = (g_w - ow) / 2, oy = (g_h - oh) / 2;
        rfill(ox, oy, ow, oh, t->panel_bg);
        rbox(ox, oy, ow, oh, t->accent);
        rfill(ox, oy, ow, 26, t->accent);
        draw_str(ox + 12, oy + 5, app->overlay == 1 ? "Keyboard Shortcuts" : "About AmI x64 GitHub", t->accent_fg, 40);
        if (app->overlay == 1) {
            draw_str(ox + 16, oy + 42, "F1        - Keyboard shortcuts", t->fg, 54);
            draw_str(ox + 16, oy + 64, "F5        - Refresh local git repository", t->fg, 54);
            draw_str(ox + 16, oy + 86, "F9        - Cycle UI theme", t->fg, 54);
            draw_str(ox + 16, oy + 108, "Up/Down   - Move selection in list", t->fg, 54);
            draw_str(ox + 16, oy + 130, "Enter     - Activate item (stage/diff/checkout)", t->fg, 54);
            draw_str(ox + 16, oy + 152, "PgUp/PgDn - Scroll diff / detail panel", t->fg, 54);
            draw_str(ox + 16, oy + 174, "Esc       - Close prompt or dialog", t->fg, 54);
        } else {
            draw_str(ox + 16, oy + 46, GH_VERSION, t->accent, 54);
            draw_str(ox + 16, oy + 72, "Native MC68060 GitHub & Git Client", t->fg, 54);
            draw_str(ox + 16, oy + 98, "Uses toolbar.library v47.1 GlowIcon toolbar", t->muted, 54);
            draw_str(ox + 16, oy + 118, "and window-attached Intuition menus.", t->muted, 54);
            draw_str(ox + 16, oy + 148, app->git_version, t->green, 54);
            draw_str(ox + 16, oy + 174, "ARexx port: AMIGITHUB.1", t->cyan, 54);
        }
        draw_str(ox + 16, oy + oh - 26, "Click anywhere or press Esc to close.", t->muted, 54);
    }

    amiga_wb_win_blit(win, g_fb, (unsigned long)g_w, (unsigned long)g_h);
    app->dirty = 0;
}

static void activate_selection(gh_app_t *app) {
    if (app->view == GH_VIEW_CHANGES && app->sel_idx < app->n_files) {
        gh_git_toggle_stage(app, app->sel_idx);
    } else if (app->view == GH_VIEW_HISTORY && app->sel_idx < app->n_commits) {
        gh_git_load_commit_diff(app, app->sel_idx);
    } else if (app->view == GH_VIEW_BRANCHES && app->sel_idx < app->n_branches) {
        gh_git_checkout(app, app->branches[app->sel_idx].name);
    } else if (app->view == GH_VIEW_REPOS && app->sel_idx < app->n_repos) {
        gh_repo_t *r = &app->repos[app->sel_idx];
        snprintf(app->gh_owner_repo, sizeof(app->gh_owner_repo), "%s", r->full_name);
        start_prompt(app, GH_PROMPT_CLONE_URL, "Clone URL:", r->clone_url);
    }
}

static void handle_mouse_down(gh_app_t *app, int mx, int my) {
    if (app->overlay) { app->overlay = 0; app->dirty = 1; return; }
    int prompt_h = (app->prompt != GH_PROMPT_NONE) ? GH_PROMPT_H : 0;
    int body_h = g_h - GH_STAT_H - prompt_h;
    if (app->show_sidebar && mx < GH_SIDE_W && my < body_h) {
        if (my >= 58 && my < 58 + GH_VIEW_COUNT * 28) {
            int v = (my - 58) / 28;
            if (v >= 0 && v < GH_VIEW_COUNT) {
                app->view = (gh_view_t)v;
                app->sel_idx = 0; app->list_scroll = 0; app->detail_scroll = 0;
                app->dirty = 1;
            }
        }
        return;
    }
    int ox = app->show_sidebar ? GH_SIDE_W : 0;
    int cy = GH_HDR_H + 8;
    int ch = body_h - GH_HDR_H - 12;
    if (mx >= ox + 12 && my >= cy && my < cy + ch) {
        if (app->view == GH_VIEW_CHANGES) {
            int idx = app->list_scroll + (my - (cy + 30)) / 20;
            if (my >= cy + 30 && idx >= 0 && idx < app->n_files) {
                if (idx == app->sel_idx) gh_git_toggle_stage(app, idx);
                else { app->sel_idx = idx; gh_git_load_file_diff(app, idx); }
            }
        } else if (app->view == GH_VIEW_HISTORY) {
            int idx = app->list_scroll + (my - (cy + 6)) / 20;
            if (idx >= 0 && idx < app->n_commits) {
                app->sel_idx = idx;
                gh_git_load_commit_diff(app, idx);
            }
        } else if (app->view == GH_VIEW_BRANCHES) {
            int idx = (my - (cy + 34)) / 20;
            if (my >= cy + 34 && idx >= 0 && idx < app->n_branches) {
                app->sel_idx = idx;
                gh_git_checkout(app, app->branches[idx].name);
            }
        } else if (app->view == GH_VIEW_REPOS) {
            int idx = app->list_scroll + (my - (cy + 6)) / 38;
            if (idx >= 0 && idx < app->n_repos) {
                app->sel_idx = idx;
                snprintf(app->gh_owner_repo, sizeof(app->gh_owner_repo), "%s", app->repos[idx].full_name);
                gh_set_status(app, 0, "Selected %s (Enter to clone)", app->gh_owner_repo);
            }
        } else if (app->view == GH_VIEW_ISSUES || app->view == GH_VIEW_PULLS) {
            int cnt = (app->view == GH_VIEW_PULLS) ? app->n_pulls : app->n_issues;
            int idx = app->list_scroll + (my - (cy + 6)) / 22;
            if (idx >= 0 && idx < cnt) { app->sel_idx = idx; app->detail_scroll = 0; app->dirty = 1; }
        }
    }
}

int main(int argc, char **argv) {
    int hold_ms = 0;
    const char *repo_arg = NULL;
    const char *view_arg = NULL;
    const char *rexx_cmds[16];
    int n_rexx = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--self-test") == 0) return gh_run_self_test();
        if (strcmp(argv[i], "--version") == 0) { puts(GH_VERSION); return 0; }
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("%s\nUsage: amigithub [options]\n"
                   "  --repo PATH      Open local Git repository\n"
                   "  --view NAME      Initial view (dashboard,changes,history,branches,repos,issues,pulls,releases)\n"
                   "  --rexx-cmd CMD   Execute ARexx command on startup (repeatable)\n"
                   "  --hold-ms N      Auto-close after N ms\n"
                   "  --self-test      Run built-in unit tests\n", GH_VERSION);
            return 0;
        }
        if (strcmp(argv[i], "--repo") == 0 && i + 1 < argc) repo_arg = argv[++i];
        else if (strcmp(argv[i], "--view") == 0 && i + 1 < argc) view_arg = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--rexx-cmd") == 0 && i + 1 < argc) {
            if (n_rexx < 16) rexx_cmds[n_rexx++] = argv[++i];
            else i++;
        }
    }

    gh_app_t *app = (gh_app_t *)calloc(1, sizeof(gh_app_t));
    if (!app) return 1;
    gh_app_init(app);
    if (repo_arg && repo_arg[0]) gh_git_open(app, repo_arg);
    if (view_arg && view_arg[0]) {
        char vc[64], vr[64];
        snprintf(vc, sizeof(vc), "VIEW %s", view_arg);
        gh_handle_rexx(app, vc, vr, sizeof(vr));
    }

    if (ensure_fb(GH_INIT_W, GH_INIT_H - GH_CHROME_H) != 0) { free(app); return 1; }
    int win = amiga_wb_win_open("AmI x64 GitHub 1.0", GH_INIT_W, GH_INIT_H, AMIGA_WB_WIN_MENU);
    if (win < 0) {
        fprintf(stderr, "[AMIGITHUB] failed to open Workbench window\n");
        free(g_fb); free(app);
        return 1;
    }
    setup_chrome(win);

    char rx_name[32] = {0};
    int rx_h = amiga_rexx_port_open("AMIGITHUB", rx_name, sizeof(rx_name));
    for (int i = 0; i < n_rexx && app->running; i++) {
        char rx_res[256];
        int rrc = gh_handle_rexx(app, rexx_cmds[i], rx_res, sizeof(rx_res));
        printf("[AMIGITHUB-RX] %s => rc=%d res=%s\n", rexx_cmds[i], rrc, rx_res);
    }
    render_gui(win, app);
    printf("[AMIGITHUB-READY] port=%s repo=%s branch=%s git=\"%s\"\n",
           rx_h >= 0 ? rx_name : "none", app->repo_path, app->branch, app->git_version);
    fflush(stdout);

    uint32_t t0 = now_ms();
    while (app->running) {
        if (hold_ms > 0 && (int)(now_ms() - t0) >= hold_ms) break;
        if (rx_h >= 0) {
            char rx_cmd[512], rx_res[256];
            int mid = amiga_rexx_port_poll(rx_h, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                int rrc = gh_handle_rexx(app, rx_cmd, rx_res, sizeof(rx_res));
                amiga_rexx_port_reply(rx_h, mid, rrc, rx_res);
                app->dirty = 1;
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 30) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                app->running = 0;
            } else if (ev.type == AMIGA_WB_EV_RESIZE) {
                if (ev.w >= 480 && ev.h >= 280 && ((int)ev.w != g_w || (int)ev.h != g_h)) {
                    ensure_fb((int)ev.w, (int)ev.h);
                    app->dirty = 1;
                }
            } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                handle_toolbar(app, (uint16_t)ev.code);
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                handle_menu(win, app, (int)(ev.code & 0x1FU), (int)((ev.code >> 5) & 0x3FU));
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                handle_mouse_down(app, ev.x, ev.y);
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                unsigned char c = (unsigned char)(ev.code & 0xFFU);
                if (app->prompt != GH_PROMPT_NONE) {
                    if (c == 13 || c == 10) submit_prompt(app);
                    else if (c == 27) { app->prompt = GH_PROMPT_NONE; app->dirty = 1; }
                    else if ((c == 8 || c == 127) && app->prompt_len > 0) {
                        app->prompt_buf[--app->prompt_len] = '\0'; app->dirty = 1;
                    } else if (c >= 32 && c < 127 && app->prompt_len + 1 < (int)sizeof(app->prompt_buf)) {
                        app->prompt_buf[app->prompt_len++] = (char)c;
                        app->prompt_buf[app->prompt_len] = '\0';
                        app->dirty = 1;
                    }
                } else {
                    if (c == 27) { app->overlay = 0; app->dirty = 1; }
                    else if (c == 13 || c == 10) activate_selection(app);
                    else if (c == 'q' || c == 'Q') app->running = 0;
                    else if (c == 'r' || c == 'R') gh_git_refresh(app);
                }
            } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
                if (ev.code == 0x50) { app->overlay = 1; app->dirty = 1; } /* F1 */
                else if (ev.code == 0x54) gh_git_refresh(app); /* F5 */
                else if (ev.code == 0x58) { app->theme_idx = (app->theme_idx + 1) % 4; app->dirty = 1; } /* F9 */
                else if (ev.code == 0x41 && app->prompt != GH_PROMPT_NONE && app->prompt_len > 0) {
                    app->prompt_buf[--app->prompt_len] = '\0'; app->dirty = 1;
                } else if (ev.code == 0x4C && app->sel_idx > 0) { /* Up */
                    app->sel_idx--;
                    if (app->sel_idx < app->list_scroll) app->list_scroll = app->sel_idx;
                    if (app->view == GH_VIEW_CHANGES) gh_git_load_file_diff(app, app->sel_idx);
                    else if (app->view == GH_VIEW_HISTORY) gh_git_load_commit_diff(app, app->sel_idx);
                    app->dirty = 1;
                } else if (ev.code == 0x4D) { /* Down */
                    int maxc = (app->view == GH_VIEW_CHANGES) ? app->n_files :
                               (app->view == GH_VIEW_HISTORY) ? app->n_commits :
                               (app->view == GH_VIEW_BRANCHES) ? app->n_branches :
                               (app->view == GH_VIEW_REPOS) ? app->n_repos :
                               (app->view == GH_VIEW_ISSUES) ? app->n_issues :
                               (app->view == GH_VIEW_PULLS) ? app->n_pulls : 0;
                    if (app->sel_idx + 1 < maxc) {
                        app->sel_idx++;
                        if (app->sel_idx >= app->list_scroll + 10) app->list_scroll++;
                        if (app->view == GH_VIEW_CHANGES) gh_git_load_file_diff(app, app->sel_idx);
                        else if (app->view == GH_VIEW_HISTORY) gh_git_load_commit_diff(app, app->sel_idx);
                        app->dirty = 1;
                    }
                } else if (ev.code == 0x3E) { /* PgUp */
                    if (app->detail_scroll >= 6) app->detail_scroll -= 6; else app->detail_scroll = 0;
                    app->dirty = 1;
                } else if (ev.code == 0x3F) { /* PgDn */
                    app->detail_scroll += 6;
                    app->dirty = 1;
                }
            }
        }
        if (app->dirty) render_gui(win, app);
    }

    if (rx_h >= 0) amiga_rexx_port_close(rx_h);
    amiga_wb_win_close(win);
    free(g_fb);
    free(app);
    return 0;
}
