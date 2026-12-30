#include "aerion.h"
#include "bp_font_cp437.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Ribbon built-in icon IDs (matches kickstart/include/libraries/ribbon.h) */
#define RBI_NEW           1U
#define RBI_OPEN          2U
#define RBI_SAVE          3U
#define RBI_PRINT         4U
#define RBI_UNDO          8U
#define RBI_SEARCH        10U
#define RBI_INFO          13U
#define RBI_PREFS         14U
#define RBI_RUN           15U
#define RBI_LEFT          17U
#define RBI_RIGHT         18U
#define RBI_HOME          21U
#define RBI_HELP          22U
#define RBI_CLOSE         23U
#define RBI_FOLDER        24U
#define RBI_BOLD          25U
#define RBI_ITALIC        26U
#define RBI_HIGHLIGHT     36U
#define RBI_PICTURE       38U
#define RBI_LINK          39U
#define RBI_CHART         40U
#define RBI_SPELLCHECK    43U
#define RBI_RULER         44U

#define RBTF_NOTIFY       0x0008U
#define RBL_LARGE         0U
#define RBL_SMALL_STACK   1U
#define RBG_BUILTIN       3U
#define RBAF_SHOWTOOLTIPS 0x0004U
#define RBAF_SHOWGRPCAPS  0x0008U

/* Ribbon item IDs */
enum {
    ID_COMPOSE = 101, ID_SYNC, ID_REPLY, ID_REPLY_ALL, ID_FORWARD, ID_ARCHIVE, ID_STAR, ID_DELETE, ID_SEARCH,
    ID_SEND = 201, ID_SAVE_DRAFT, ID_ATTACH, ID_INSERT_IMG, ID_BOLD, ID_ITALIC, ID_LINK, ID_SIG, ID_DISCARD,
    ID_SYNC_CONTACTS = 301, ID_NEW_CONTACT, ID_EMAIL_CONTACT, ID_IMPORT_VCF, ID_EXPORT_VCF, ID_CARDDAV,
    ID_GOOGLE_AUTH = 401, ID_GMAIL_SYNC, ID_PEOPLE_SYNC, ID_ACCOUNTS, ID_MAILTO_CFG,
    ID_VIEW_UNIFIED = 501, ID_THEME_DARK, ID_THEME_LIGHT, ID_THEME_AMIGA, ID_RIBBON_TOGGLE, ID_PRINT, ID_PALETTE, ID_HELP
};

/* Layout constants */
#define SIDEBAR_W    184
#define LIST_W       286
#define STATUS_H     22

/* ==================== Theme Palettes ==================== */

void aerion_get_palette(int theme, aerion_pal_t *p) {
    if (theme == THEME_LIGHT) {
        p->bg          = 0xFFF4F6F9U;
        p->sidebar     = 0xFFE9EEF5U;
        p->list_bg     = 0xFFFFFFFFU;
        p->panel       = 0xFFFFFFFFU;
        p->panel_alt   = 0xFFF0F4FAU;
        p->border      = 0xFFCBD5E1U;
        p->accent      = 0xFF2563EBU;
        p->accent_soft = 0xFFDBEAFEU;
        p->text        = 0xFF0F172AU;
        p->text_dim    = 0xFF64748BU;
        p->unread      = 0xFF2563EBU;
        p->star        = 0xFFD97706U;
        p->danger      = 0xFFDC2626U;
        p->ok          = 0xFF16A34AU;
        p->btn         = 0xFFE2E8F0U;
        p->btn_hi      = 0xFFCBD5E1U;
        p->input_bg    = 0xFFFFFFFFU;
    } else if (theme == THEME_AMIGA) {
        p->bg          = 0xFFAAAAAAU;
        p->sidebar     = 0xFF999999U;
        p->list_bg     = 0xFFBBBBBCU;
        p->panel       = 0xFFC2C2C2U;
        p->panel_alt   = 0xFF9E9EA8U;
        p->border      = 0xFF222222U;
        p->accent      = 0xFF6688BBU;
        p->accent_soft = 0xFF7B9BCCU;
        p->text        = 0xFF000000U;
        p->text_dim    = 0xFF333333U;
        p->unread      = 0xFF0044AAU;
        p->star        = 0xFFCC6600U;
        p->danger      = 0xFFAA0000U;
        p->ok          = 0xFF006622U;
        p->btn         = 0xFFBBBBBCU;
        p->btn_hi      = 0xFFFFFFFFU;
        p->input_bg    = 0xFFEEEEEEU;
    } else {
        /* Dark (Aerion signature modern dark theme) */
        p->bg          = 0xFF141821U;
        p->sidebar     = 0xFF1A202CU;
        p->list_bg     = 0xFF171C26U;
        p->panel       = 0xFF1D2432U;
        p->panel_alt   = 0xFF242D3FU;
        p->border      = 0xFF2E3A52U;
        p->accent      = 0xFF4F8FF7U;
        p->accent_soft = 0xFF263B5EU;
        p->text        = 0xFFE8EEF8U;
        p->text_dim    = 0xFF8C9BB5U;
        p->unread      = 0xFF5FA2FFU;
        p->star        = 0xFFF5B727U;
        p->danger      = 0xFFEF5350U;
        p->ok          = 0xFF34D399U;
        p->btn         = 0xFF293347U;
        p->btn_hi      = 0xFF374561U;
        p->input_bg    = 0xFF10151EU;
    }
}

/* ==================== Framebuffer Drawing Primitives ==================== */

static inline void px_set(aerion_app_t *app, int x, int y, uint32_t c) {
    if (x >= 0 && y >= 0 && x < app->win_w && y < app->win_h) {
        app->fb[y * app->win_w + x] = c;
    }
}

static void fill_rect(aerion_app_t *app, int x, int y, int w, int h, uint32_t c) {
    if (!app->fb || w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > app->win_w ? app->win_w : x + w;
    int y1 = y + h > app->win_h ? app->win_h : y + h;
    for (int j = y0; j < y1; j++) {
        uint32_t *row = app->fb + j * app->win_w;
        for (int i = x0; i < x1; i++) row[i] = c;
    }
}

static void draw_rect(aerion_app_t *app, int x, int y, int w, int h, uint32_t c) {
    fill_rect(app, x, y, w, 1, c);
    fill_rect(app, x, y + h - 1, w, 1, c);
    fill_rect(app, x, y, 1, h, c);
    fill_rect(app, x + w - 1, y, 1, h, c);
}

static void draw_circle(aerion_app_t *app, int cx, int cy, int r, uint32_t c) {
    int r2 = r * r;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r2) px_set(app, cx + dx, cy + dy, c);
        }
    }
}

static void draw_glyph(aerion_app_t *app, int x, int y, unsigned char ch, uint32_t fg) {
    if (ch < 0x20 || ch > 0x7E) return;
    const uint8_t *g = g_bp_ascii_8x16[ch - 0x20];
    for (int row = 0; row < 14; row++) {
        uint8_t bits = g[row + 1];
        if (!bits) continue;
        for (int col = 0; col < 8; col++) {
            if (bits & (0x80U >> col)) px_set(app, x + col, y + row, fg);
        }
    }
}

static void draw_text_n(aerion_app_t *app, int x, int y, const char *s, int max_chars, uint32_t fg) {
    if (!s) return;
    int i = 0;
    while (s[i] && (max_chars <= 0 || i < max_chars)) {
        if (x + i * 8 + 8 > app->win_w) break;
        draw_glyph(app, x + i * 8, y, (unsigned char)s[i], fg);
        i++;
    }
}

static void draw_text(aerion_app_t *app, int x, int y, const char *s, uint32_t fg) {
    draw_text_n(app, x, y, s, 0, fg);
}

static void draw_button(aerion_app_t *app, int x, int y, int w, int h,
                        const char *lbl, uint32_t bg, uint32_t fg, uint32_t border) {
    fill_rect(app, x, y, w, h, bg);
    draw_rect(app, x, y, w, h, border);
    int len = (int)strlen(lbl);
    int tx = x + (w - len * 8) / 2;
    int ty = y + (h - 14) / 2;
    if (tx < x + 4) tx = x + 4;
    draw_text_n(app, tx, ty, lbl, (w - 6) / 8, fg);
}

static void blit_argb_at(aerion_app_t *app, int dx, int dy, const uint32_t *src, int sw, int sh, int max_x, int max_y) {
    if (!src || sw <= 0 || sh <= 0) return;
    for (int y = 0; y < sh; y++) {
        int py = dy + y;
        if (py < 0 || py >= max_y || py >= app->win_h) continue;
        for (int x = 0; x < sw; x++) {
            int px = dx + x;
            if (px < 0 || px >= max_x || px >= app->win_w) continue;
            app->fb[py * app->win_w + px] = src[y * sw + x];
        }
    }
}

static int draw_wrapped_text(aerion_app_t *app, int x, int y, int max_w, int max_y,
                             const char *txt, uint32_t fg, int skip_lines) {
    if (!txt || max_w < 16) return y;
    int cols = max_w / 8;
    if (cols < 4) cols = 4;
    const char *p = txt;
    int line_no = 0;
    char line[256];
    while (*p && y + 14 <= max_y) {
        int len = 0;
        while (p[len] && p[len] != '\n' && len < cols && len < (int)sizeof(line) - 1) len++;
        if (p[len] && p[len] != '\n' && len == cols) {
            int sp = len;
            while (sp > cols / 2 && p[sp] != ' ') sp--;
            if (p[sp] == ' ') len = sp;
        }
        memcpy(line, p, (size_t)len);
        line[len] = '\0';
        p += len;
        if (*p == '\n' || *p == ' ') p++;
        if (line_no >= skip_lines) {
            draw_text(app, x, y, line, fg);
            y += 16;
        }
        line_no++;
    }
    return y;
}

/* ==================== Native Window Menus & Tabbed Ribbon ==================== */

static void attach_menus(aerion_app_t *app) {
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 7;
    strcpy(ms.menu_titles[0], "File");
    strcpy(ms.menu_titles[1], "Edit");
    strcpy(ms.menu_titles[2], "Message");
    strcpy(ms.menu_titles[3], "Account");
    strcpy(ms.menu_titles[4], "Contacts");
    strcpy(ms.menu_titles[5], "View");
    strcpy(ms.menu_titles[6], "Help");

    int n = 0;
    #define MI(m, fl, sc, lb) do { \
        ms.items[n].menu_idx = (m); ms.items[n].flags = (fl); \
        ms.items[n].shortcut = (sc); snprintf(ms.items[n].label, 40, "%s", (lb)); n++; \
    } while (0)
    /* File (0) */
    MI(0, 0, 'N', "New Message");
    MI(0, 0, 'S', "Sync All Accounts");
    MI(0, 0, 0,   "Sync Google Contacts");
    MI(0, 0, 0,   "Export Contacts (vCard)");
    MI(0, 1, 0,   "");
    MI(0, 0, 'P', "Print Message");
    MI(0, 1, 0,   "");
    MI(0, 0, 'Q', "Quit");
    /* Edit (1) */
    MI(1, 0, 'C', "Copy Message");
    MI(1, 0, 'V', "Paste");
    MI(1, 1, 0,   "");
    MI(1, 0, 'F', "Find in Mail");
    MI(1, 0, 'K', "Command Launcher");
    MI(1, 0, 'X', "Cut");
    /* Message (2) */
    MI(2, 0, 'R', "Reply");
    MI(2, 0, 'A', "Reply All");
    MI(2, 0, 'W', "Forward");
    MI(2, 1, 0,   "");
    MI(2, 0, 'U', "Toggle Read/Unread");
    MI(2, 0, 'T', "Toggle Star");
    MI(2, 0, 'E', "Archive");
    MI(2, 0, 'D', "Move to Trash");
    MI(2, 0, 0,   "Toggle Raw HTML");
    /* Account (3) */
    MI(3, 0, 0,   "Google OAuth2 Sign-In");
    MI(3, 0, 0,   "Gmail Sync Now");
    MI(3, 0, 0,   "Accounts & Settings");
    /* Contacts (4) */
    MI(4, 0, 0,   "Open Contacts");
    MI(4, 0, 0,   "Sync Google People");
    MI(4, 0, 0,   "Compose to Contact");
    /* View (5) */
    MI(5, 0, 0,   "Unified Inbox");
    MI(5, 1, 0,   "");
    MI(5, 0, 0,   "Dark Theme");
    MI(5, 0, 0,   "Light Theme");
    MI(5, 0, 0,   "Amiga Classic Theme");
    MI(5, 1, 0,   "");
    MI(5, 0, 0,   "Toggle Tabbed / Ribbon");
    /* Help (6) */
    MI(6, 0, 0,   "Keyboard Shortcuts");
    MI(6, 0, 0,   "MAILTO: Handler Status");
    MI(6, 0, 0,   "About Aerion");
    #undef MI
    ms.item_count = (uint32_t)n;
    (void)amiga_wb_win_chrome(app->wb_win, 0, &ms, 1);
}

static void attach_ribbon(aerion_app_t *app) {
    amiga_wb_ribbon_spec_t *rb = (amiga_wb_ribbon_spec_t *)calloc(1, sizeof(amiga_wb_ribbon_spec_t));
    if (!rb) return;
    rb->dock_edge = 0; /* TOP */
    rb->mode = (uint32_t)app->ribbon_mode; /* 1=RBM_TABBED, 0=RBM_RIBBON */
    rb->display_style = 1; /* RBS_ICON_TEXT_RIGHT */
    rb->accent_argb = 0xFF4F8FF7U;
    rb->flags = RBAF_SHOWTOOLTIPS | (app->ribbon_mode == 0 ? RBAF_SHOWGRPCAPS : 0U);

    int t = 0;
    #define RT(id, lbl, tip) do { \
        rb->tabs[t].tab_id = (id); rb->tabs[t].flags = 0; \
        snprintf(rb->tabs[t].label, 24, "%s", (lbl)); \
        snprintf(rb->tabs[t].tooltip, 48, "%s", (tip)); t++; \
    } while (0)
    RT(TAB_MAIL,     "Mail",          "Mail reading & actions");
    RT(TAB_COMPOSE,  "Compose",       "Draft & send messages");
    RT(TAB_CONTACTS, "Contacts",      "Google & CardDAV contacts");
    RT(TAB_GOOGLE,   "Google / Sync", "Gmail OAuth2 & IMAP/SMTP");
    RT(TAB_VIEW,     "View",          "Themes, layout & tools");
    #undef RT
    rb->tab_count = (uint32_t)t;

    int g = 0;
    #define RG(tid, gid, lbl) do { \
        rb->groups[g].tab_id = (tid); rb->groups[g].group_id = (gid); \
        snprintf(rb->groups[g].label, 24, "%s", (lbl)); g++; \
    } while (0)
    RG(TAB_MAIL,     1, "Message");
    RG(TAB_MAIL,     2, "Organize");
    RG(TAB_COMPOSE,  1, "Send");
    RG(TAB_COMPOSE,  2, "Format");
    RG(TAB_CONTACTS, 1, "Sync");
    RG(TAB_CONTACTS, 2, "Address");
    RG(TAB_GOOGLE,   1, "OAuth2");
    RG(TAB_GOOGLE,   2, "Config");
    RG(TAB_VIEW,     1, "Theme");
    RG(TAB_VIEW,     2, "Tools");
    #undef RG
    rb->group_count = (uint32_t)g;

    int it = 0;
    uint16_t lay = (app->ribbon_mode == 0) ? RBL_LARGE : RBL_SMALL_STACK;
    #define RI(tid, gid, iid, icon, lbl, tip) do { \
        rb->items[it].tab_id = (tid); rb->items[it].group_id = (gid); \
        rb->items[it].item_id = (iid); rb->items[it].menu_code = 0xFFFFU; \
        rb->items[it].layout = lay; rb->items[it].gfx_type = RBG_BUILTIN; \
        rb->items[it].gfx_ptr = (icon); \
        snprintf(rb->items[it].label, 24, "%s", (lbl)); \
        snprintf(rb->items[it].tooltip, 48, "%s", (tip)); it++; \
    } while (0)
    /* Tab 1: Mail */
    RI(TAB_MAIL, 1, ID_COMPOSE,   RBI_NEW,    "Compose",   "New email (C)");
    RI(TAB_MAIL, 1, ID_SYNC,      RBI_RUN,    "Sync",      "Sync all accounts (S)");
    RI(TAB_MAIL, 1, ID_REPLY,     RBI_LEFT,   "Reply",     "Reply to sender (R)");
    RI(TAB_MAIL, 1, ID_REPLY_ALL, RBI_UNDO,   "ReplyAll",  "Reply all (A)");
    RI(TAB_MAIL, 1, ID_FORWARD,   RBI_RIGHT,  "Forward",   "Forward message (W)");
    RI(TAB_MAIL, 2, ID_ARCHIVE,   RBI_FOLDER, "Archive",   "Archive message (E)");
    RI(TAB_MAIL, 2, ID_STAR,      RBI_INFO,   "Star",      "Toggle star (T)");
    RI(TAB_MAIL, 2, ID_DELETE,    RBI_CLOSE,  "Delete",    "Move to Trash (D)");
    RI(TAB_MAIL, 2, ID_SEARCH,    RBI_SEARCH, "Search",    "Search mail (/)");
    /* Tab 2: Compose */
    RI(TAB_COMPOSE, 1, ID_SEND,       RBI_RUN,        "Send",      "Send via Gmail/SMTP");
    RI(TAB_COMPOSE, 1, ID_SAVE_DRAFT, RBI_SAVE,       "Draft",     "Save draft");
    RI(TAB_COMPOSE, 1, ID_ATTACH,     RBI_OPEN,       "Attach",    "Attach file");
    RI(TAB_COMPOSE, 1, ID_INSERT_IMG, RBI_PICTURE,    "Image",     "Attach sample PNG");
    RI(TAB_COMPOSE, 2, ID_BOLD,       RBI_BOLD,       "Bold",      "Toggle bold");
    RI(TAB_COMPOSE, 2, ID_ITALIC,     RBI_ITALIC,     "Italic",    "Toggle italic");
    RI(TAB_COMPOSE, 2, ID_LINK,       RBI_LINK,       "Link",      "Insert URL");
    RI(TAB_COMPOSE, 2, ID_SIG,        RBI_SPELLCHECK, "Signature", "Append signature");
    RI(TAB_COMPOSE, 2, ID_DISCARD,    RBI_CLOSE,      "Discard",   "Discard draft");
    /* Tab 3: Contacts */
    RI(TAB_CONTACTS, 1, ID_SYNC_CONTACTS, RBI_RUN,   "SyncG",   "Sync Google Contacts");
    RI(TAB_CONTACTS, 1, ID_NEW_CONTACT,   RBI_NEW,   "New",     "Add contact");
    RI(TAB_CONTACTS, 1, ID_EMAIL_CONTACT, RBI_RIGHT, "Email",   "Compose to contact");
    RI(TAB_CONTACTS, 2, ID_IMPORT_VCF,    RBI_OPEN,  "Import",  "Import vCard .vcf");
    RI(TAB_CONTACTS, 2, ID_EXPORT_VCF,    RBI_SAVE,  "Export",  "Export vCard .vcf");
    RI(TAB_CONTACTS, 2, ID_CARDDAV,       RBI_LINK,  "CardDAV", "Sync CardDAV server");
    /* Tab 4: Google / Sync */
    RI(TAB_GOOGLE, 1, ID_GOOGLE_AUTH, RBI_PREFS, "OAuth2",   "Start Google Device Auth");
    RI(TAB_GOOGLE, 1, ID_GMAIL_SYNC,  RBI_RUN,   "Gmail",    "Sync Gmail REST API v1");
    RI(TAB_GOOGLE, 1, ID_PEOPLE_SYNC, RBI_HOME,  "People",   "Sync Google People API");
    RI(TAB_GOOGLE, 2, ID_ACCOUNTS,    RBI_INFO,  "Accounts", "Account setup");
    RI(TAB_GOOGLE, 2, ID_MAILTO_CFG,  RBI_LINK,  "MAILTO:",  "Check MAILTO: handler");
    /* Tab 5: View */
    RI(TAB_VIEW, 1, ID_VIEW_UNIFIED,  RBI_HOME,      "Unified", "Unified Inbox");
    RI(TAB_VIEW, 1, ID_THEME_DARK,    RBI_HIGHLIGHT, "Dark",    "Aerion dark theme");
    RI(TAB_VIEW, 1, ID_THEME_LIGHT,   RBI_RULER,     "Light",   "Crisp light theme");
    RI(TAB_VIEW, 1, ID_THEME_AMIGA,   RBI_CHART,     "Amiga",   "Classic Amiga theme");
    RI(TAB_VIEW, 2, ID_RIBBON_TOGGLE, RBI_PREFS,     "Mode",    "Toggle Tabbed/Ribbon");
    RI(TAB_VIEW, 2, ID_PRINT,         RBI_PRINT,     "Print",   "Print message");
    RI(TAB_VIEW, 2, ID_PALETTE,       RBI_SEARCH,    "Palette", "Command palette (Ctrl+K)");
    RI(TAB_VIEW, 2, ID_HELP,          RBI_HELP,      "Help",    "Shortcuts & About");
    #undef RI
    rb->item_count = (uint32_t)it;

    (void)amiga_wb_win_chrome(app->wb_win, AMIGA_WB_CHROME_SET_RIBBON, rb, 0);
    (void)amiga_wb_win_chrome(app->wb_win, AMIGA_WB_CHROME_RIBBON_TAB, (void *)0, (unsigned long)app->active_tab);
    free(rb);
}

/* ==================== Actions ==================== */

void aerion_switch_tab(aerion_app_t *app, int tab_id) {
    if (tab_id < TAB_MAIL || tab_id > TAB_VIEW) return;
    app->active_tab = tab_id;
    if (app->wb_win >= 0) {
        (void)amiga_wb_win_chrome(app->wb_win, AMIGA_WB_CHROME_RIBBON_TAB, (void *)0, (unsigned long)tab_id);
    }
    if (tab_id == TAB_CONTACTS) app->view_mode = VIEW_CONTACTS;
    else if (tab_id == TAB_GOOGLE) app->view_mode = VIEW_ACCOUNTS;
    else if (tab_id == TAB_COMPOSE && app->view_mode != VIEW_COMPOSE) {
        app->view_mode = VIEW_COMPOSE;
    } else if (tab_id == TAB_MAIL) {
        app->view_mode = VIEW_MAIL;
    }
    app->dirty = true;
}

void aerion_set_theme(aerion_app_t *app, int theme) {
    if (theme < THEME_DARK || theme > THEME_AMIGA) return;
    app->theme = theme;
    aerion_store_save_accounts(app);
    snprintf(app->status, sizeof(app->status), "Theme: %s",
             theme == THEME_DARK ? "Dark" : (theme == THEME_LIGHT ? "Light" : "Amiga Classic"));
    app->dirty = true;
}

void aerion_select_message(aerion_app_t *app, int filt_idx) {
    if (filt_idx < 0 || filt_idx >= app->filtered_count) return;
    app->sel_filt_idx = filt_idx;
    app->sel_msg_idx = app->filtered[filt_idx];
    app->sel_att_idx = 0;
    app->body_scroll = 0;
    if (app->sel_msg_idx >= 0 && app->sel_msg_idx < app->msg_count) {
        aerion_msg_t *m = &app->msgs[app->sel_msg_idx];
        m->flags &= ~MSG_UNREAD;
        for (int a = 0; a < m->attach_count && a < AERION_MAX_ATTACH; a++) {
            aerion_dt_probe_attach(&m->attach[a]);
            if (a == 0 || m->attach[a].is_inline) {
                (void)aerion_dt_decode_attach(&m->attach[a], 420, 140);
            }
        }
        aerion_rebuild_folders(app);
    }
    app->dirty = true;
}

void aerion_start_compose_reply(aerion_app_t *app, int msg_idx, bool reply_all, bool forward) {
    memset(&app->comp, 0, sizeof(app->comp));
    if (msg_idx >= 0 && msg_idx < app->msg_count) {
        const aerion_msg_t *m = &app->msgs[msg_idx];
        app->comp.account_idx = m->account_idx;
        if (!forward) {
            snprintf(app->comp.to, sizeof(app->comp.to), "%s", m->from_addr);
            if (reply_all && m->cc[0]) snprintf(app->comp.cc, sizeof(app->comp.cc), "%s", m->cc);
            if (strncasecmp(m->subject, "Re:", 3) == 0) snprintf(app->comp.subject, sizeof(app->comp.subject), "%s", m->subject);
            else snprintf(app->comp.subject, sizeof(app->comp.subject), "Re: %s", m->subject);
            snprintf(app->comp.body, sizeof(app->comp.body), "\n\n> On %s, %s wrote:\n> ", m->date_str, m->from_name);
        } else {
            snprintf(app->comp.subject, sizeof(app->comp.subject), "Fwd: %s", m->subject);
            snprintf(app->comp.body, sizeof(app->comp.body),
                     "\n\n--- Forwarded Message ---\nFrom: %s <%s>\nSubject: %s\n\n%s",
                     m->from_name, m->from_addr, m->subject, m->body_plain);
        }
        app->comp.focus_field = forward ? 0 : 3;
    } else {
        app->comp.account_idx = app->sel_account;
        app->comp.focus_field = 0;
    }
    aerion_switch_tab(app, TAB_COMPOSE);
    app->view_mode = VIEW_COMPOSE;
    app->dirty = true;
}

static void save_draft(aerion_app_t *app) {
    if (app->msg_count >= AERION_MAX_MSGS) return;
    aerion_msg_t *m = &app->msgs[app->msg_count++];
    memset(m, 0, sizeof(*m));
    m->used = true;
    m->account_idx = app->comp.account_idx;
    m->folder_role = FLD_DRAFTS;
    snprintf(m->folder_name, sizeof(m->folder_name), "Drafts");
    snprintf(m->id, sizeof(m->id), "draft-%ld", (long)time(NULL));
    snprintf(m->thread_id, sizeof(m->thread_id), "%s", m->id);
    snprintf(m->from_addr, sizeof(m->from_addr), "%s", app->accounts[m->account_idx].email);
    snprintf(m->from_name, sizeof(m->from_name), "%s", app->accounts[m->account_idx].name);
    snprintf(m->to, sizeof(m->to), "%s", app->comp.to);
    snprintf(m->subject, sizeof(m->subject), "%s", app->comp.subject[0] ? app->comp.subject : "(Draft)");
    snprintf(m->date_str, sizeof(m->date_str), "Draft");
    m->timestamp = (long)time(NULL);
    m->flags = MSG_DRAFT;
    snprintf(m->body_plain, sizeof(m->body_plain), "%s", app->comp.body);
    snprintf(m->rendered, sizeof(m->rendered), "%s", app->comp.body);
    aerion_rebuild_folders(app);
    aerion_apply_filter(app);
    aerion_store_save_messages(app);
    snprintf(app->status, sizeof(app->status), "Draft saved: %s", m->subject);
    app->dirty = true;
}

static void check_mailto_status(aerion_app_t *app) {
    FILE *f = fopen("/dos/MAILTO:STATUS", "r");
    if (!f) {
        snprintf(app->status, sizeof(app->status), "MAILTO: active (MailtoHandler Ctrl+Alt+E, AERION.1 ready)");
        return;
    }
    char line[128] = "";
    if (fgets(line, sizeof(line), f)) aerion_str_trim(line);
    fclose(f);
    snprintf(app->status, sizeof(app->status), "MAILTO: %s", line[0] ? line : "Ready");
}

static void exec_action(aerion_app_t *app, int id) {
    char msg[160] = "";
    switch (id) {
        case ID_COMPOSE:
            aerion_start_compose_reply(app, -1, false, false);
            break;
        case ID_SYNC:
        case ID_GMAIL_SYNC:
            if (aerion_sync_account(app, app->sel_account, msg, sizeof(msg)) < 0) {
                snprintf(app->status, sizeof(app->status), "%s", msg[0] ? msg : "Sync needs live OAuth2/IMAP creds");
            } else {
                snprintf(app->status, sizeof(app->status), "%s", msg);
            }
            break;
        case ID_REPLY:
            aerion_start_compose_reply(app, app->sel_msg_idx, false, false);
            break;
        case ID_REPLY_ALL:
            aerion_start_compose_reply(app, app->sel_msg_idx, true, false);
            break;
        case ID_FORWARD:
            aerion_start_compose_reply(app, app->sel_msg_idx, false, true);
            break;
        case ID_ARCHIVE:
            if (app->sel_msg_idx >= 0) {
                app->msgs[app->sel_msg_idx].folder_role = FLD_ARCHIVE;
                aerion_rebuild_folders(app);
                aerion_apply_filter(app);
                aerion_store_save_messages(app);
                snprintf(app->status, sizeof(app->status), "Message archived");
            }
            break;
        case ID_STAR:
            if (app->sel_msg_idx >= 0) {
                app->msgs[app->sel_msg_idx].flags ^= MSG_STARRED;
                aerion_rebuild_folders(app);
                aerion_store_save_messages(app);
                snprintf(app->status, sizeof(app->status), "Star toggled");
            }
            break;
        case ID_DELETE:
            if (app->sel_msg_idx >= 0) {
                app->msgs[app->sel_msg_idx].folder_role = FLD_TRASH;
                aerion_rebuild_folders(app);
                aerion_apply_filter(app);
                aerion_store_save_messages(app);
                snprintf(app->status, sizeof(app->status), "Moved to Trash");
            }
            break;
        case ID_SEARCH:
            app->view_mode = VIEW_MAIL;
            app->search_focused = true;
            snprintf(app->status, sizeof(app->status), "Type search query, Enter to finish");
            break;
        case ID_SEND:
            aerion_send_compose(app, msg, sizeof(msg));
            snprintf(app->status, sizeof(app->status), "%s", msg);
            app->view_mode = VIEW_MAIL;
            aerion_switch_tab(app, TAB_MAIL);
            break;
        case ID_SAVE_DRAFT:
            save_draft(app);
            break;
        case ID_ATTACH: {
            char chosen[192];
            if (app->comp.attach_count < 4 &&
                amiga_wb_open_file_dialog("Attach File", "/sys", "*.*", chosen, sizeof(chosen)) > 0) {
                snprintf(app->comp.attach_paths[app->comp.attach_count++], 192, "%s", chosen);
                snprintf(app->status, sizeof(app->status), "Attached: %s", chosen);
            }
            break;
        }
        case ID_INSERT_IMG:
            if (app->comp.attach_count < 4) {
                snprintf(app->comp.attach_paths[app->comp.attach_count++], 192,
                         "%s/aerion_welcome.png", AERION_ATTACH_DIR);
                snprintf(app->status, sizeof(app->status), "Attached aerion_welcome.png");
            }
            break;
        case ID_BOLD:
            app->comp.fmt_bold = !app->comp.fmt_bold;
            snprintf(app->status, sizeof(app->status), "Bold: %s", app->comp.fmt_bold ? "ON" : "OFF");
            break;
        case ID_ITALIC:
            app->comp.fmt_italic = !app->comp.fmt_italic;
            snprintf(app->status, sizeof(app->status), "Italic: %s", app->comp.fmt_italic ? "ON" : "OFF");
            break;
        case ID_SIG: {
            const char *sig = app->accounts[app->comp.account_idx].signature;
            if (sig[0]) {
                size_t bl = strlen(app->comp.body);
                snprintf(app->comp.body + bl, sizeof(app->comp.body) - bl, "\n\n-- \n%s", sig);
                snprintf(app->status, sizeof(app->status), "Signature appended");
            }
            break;
        }
        case ID_DISCARD:
            app->view_mode = VIEW_MAIL;
            aerion_switch_tab(app, TAB_MAIL);
            snprintf(app->status, sizeof(app->status), "Draft discarded");
            break;
        case ID_SYNC_CONTACTS:
        case ID_PEOPLE_SYNC:
            if (aerion_google_contacts_sync(app, app->sel_account, msg, sizeof(msg)) < 0) {
                snprintf(app->status, sizeof(app->status), "%s", msg);
            } else {
                snprintf(app->status, sizeof(app->status), "%s", msg);
            }
            app->view_mode = VIEW_CONTACTS;
            break;
        case ID_NEW_CONTACT: {
            char em[64];
            snprintf(em, sizeof(em), "contact%d@amiga.org", app->contact_count + 1);
            aerion_add_contact(app, "New Contact", em, "", "AmI x64 OS", CONTACT_LOCAL, "");
            aerion_store_save_contacts(app);
            app->sel_contact = app->contact_count - 1;
            app->view_mode = VIEW_CONTACTS;
            snprintf(app->status, sizeof(app->status), "Added %s", em);
            break;
        }
        case ID_EMAIL_CONTACT:
            if (app->sel_contact >= 0 && app->sel_contact < app->contact_count) {
                char uri[160];
                snprintf(uri, sizeof(uri), "mailto:%s", app->contacts[app->sel_contact].email);
                aerion_open_mailto(app, uri, NULL);
            }
            break;
        case ID_EXPORT_VCF: {
            char chosen[256];
            if (amiga_wb_save_file_dialog("Export Contacts (vCard)", "/sys", "contacts.vcf", "*.vcf", chosen, sizeof(chosen)) > 0) {
                int n = aerion_export_vcard_file(app, chosen);
                snprintf(app->status, sizeof(app->status), "Exported %d contacts to %s", n, chosen);
            }
            break;
        }
        case ID_IMPORT_VCF: {
            char chosen[256];
            if (amiga_wb_open_file_dialog("Import Contacts (vCard)", "/sys", "*.vcf", chosen, sizeof(chosen)) > 0) {
                int n = aerion_import_vcard_file(app, chosen);
                snprintf(app->status, sizeof(app->status), "Loaded %d contacts from %s", n, chosen);
            }
            break;
        }
        case ID_CARDDAV:
            aerion_carddav_sync(app, app->sel_account, msg, sizeof(msg));
            snprintf(app->status, sizeof(app->status), "%s", msg);
            break;
        case ID_GOOGLE_AUTH:
            if (aerion_google_device_auth_start(&app->accounts[app->sel_account], msg, sizeof(msg)) != 0) {
                snprintf(app->status, sizeof(app->status), "%s", msg);
            } else {
                snprintf(app->status, sizeof(app->status), "OAuth2 code: %s", app->accounts[app->sel_account].user_code);
            }
            app->view_mode = VIEW_ACCOUNTS;
            break;
        case ID_ACCOUNTS:
            app->view_mode = VIEW_ACCOUNTS;
            aerion_switch_tab(app, TAB_GOOGLE);
            break;
        case ID_MAILTO_CFG:
            check_mailto_status(app);
            break;
        case ID_VIEW_UNIFIED:
            app->sel_folder_idx = 0;
            aerion_apply_filter(app);
            app->view_mode = VIEW_MAIL;
            aerion_switch_tab(app, TAB_MAIL);
            break;
        case ID_THEME_DARK:  aerion_set_theme(app, THEME_DARK); break;
        case ID_THEME_LIGHT: aerion_set_theme(app, THEME_LIGHT); break;
        case ID_THEME_AMIGA: aerion_set_theme(app, THEME_AMIGA); break;
        case ID_RIBBON_TOGGLE:
            app->ribbon_mode = app->ribbon_mode ? 0 : 1;
            app->needs_ribbon_rebuild = true;
            aerion_store_save_accounts(app);
            snprintf(app->status, sizeof(app->status), "Toolbar mode: %s",
                     app->ribbon_mode ? "Tabbed Toolbar (56px)" : "Full Ribbon (86px)");
            break;
        case ID_PRINT:
            (void)amiga_wb_print_window(app->wb_win, "Aerion Mail", 0, 0);
            snprintf(app->status, sizeof(app->status), "Sent message view to printer");
            break;
        case ID_PALETTE:
            app->view_mode = (app->view_mode == VIEW_PALETTE) ? VIEW_MAIL : VIEW_PALETTE;
            app->pal_q[0] = '\0';
            app->pal_sel = 0;
            break;
        case ID_HELP:
            app->view_mode = VIEW_HELP;
            break;
        default: break;
    }
    app->dirty = true;
}

static void aerion_clip_copy(aerion_app_t *app) {
    if (app->view_mode == VIEW_COMPOSE) {
        const char *src = app->comp.body;
        if (app->comp.focus_field == 0) src = app->comp.to;
        else if (app->comp.focus_field == 1) src = app->comp.cc;
        else if (app->comp.focus_field == 2) src = app->comp.subject;
        size_t len = strlen(src);
        if (len > 0) {
            (void)amiga_clip_write_ex(0, src, (unsigned long)len, 0UL, "Aerion");
            snprintf(app->status, sizeof(app->status), "Copied %lu bytes to CLIP:0", (unsigned long)len);
            app->dirty = true;
        }
        return;
    }
    if (app->sel_msg_idx >= 0 && app->sel_msg_idx < app->msg_count) {
        const aerion_msg_t *m = &app->msgs[app->sel_msg_idx];
        char tmp[4600];
        int n = snprintf(tmp, sizeof(tmp), "From: %s\nSubject: %s\n\n%s",
                         m->from_addr, m->subject, m->body_plain);
        if (n > 0) {
            size_t len = (size_t)n;
            if (len >= sizeof(tmp)) len = sizeof(tmp) - 1;
            (void)amiga_clip_write_ex(0, tmp, (unsigned long)len, 0UL, "Aerion");
            snprintf(app->status, sizeof(app->status), "Copied message (%lu bytes) to CLIP:0", (unsigned long)len);
            app->dirty = true;
        }
    }
}

static void aerion_clip_paste(aerion_app_t *app) {
    char buf[2048];
    int n = amiga_clip_read_ex(0, 0UL, buf, sizeof(buf) - 1, AMIGA_CLIPF_UNWRAP_FTXT, NULL);
    if (n <= 0) {
        snprintf(app->status, sizeof(app->status), "CLIP:0 is empty");
        app->dirty = true;
        return;
    }
    buf[n] = '\0';
    if (app->search_focused) {
        size_t cur = strlen(app->search_q);
        for (int i = 0; i < n && cur + 1 < sizeof(app->search_q); i++) {
            if (buf[i] == '\r' || buf[i] == '\n') break;
            app->search_q[cur++] = buf[i];
        }
        app->search_q[cur] = '\0';
        aerion_apply_filter(app);
        snprintf(app->status, sizeof(app->status), "Pasted into search");
    } else if (app->view_mode == VIEW_COMPOSE) {
        char *dst = app->comp.body;
        size_t cap = sizeof(app->comp.body);
        if (app->comp.focus_field == 0) { dst = app->comp.to; cap = sizeof(app->comp.to); }
        else if (app->comp.focus_field == 1) { dst = app->comp.cc; cap = sizeof(app->comp.cc); }
        else if (app->comp.focus_field == 2) { dst = app->comp.subject; cap = sizeof(app->comp.subject); }
        size_t cur = strlen(dst);
        size_t room = (cur + 1 < cap) ? (cap - 1 - cur) : 0;
        size_t cp = ((size_t)n < room) ? (size_t)n : room;
        if (cp > 0) {
            memcpy(dst + cur, buf, cp);
            dst[cur + cp] = '\0';
        }
        snprintf(app->status, sizeof(app->status), "Pasted %lu bytes from CLIP:0", (unsigned long)cp);
    } else {
        snprintf(app->status, sizeof(app->status), "Open Compose or Search to paste");
    }
    app->dirty = true;
}

static void handle_menu_pick(aerion_app_t *app, uint32_t code) {
    int menu = (int)(code & 0x1FU);
    int item = (int)((code >> 5) & 0x3FU);
    if (menu == 0) {
        if (item == 0) exec_action(app, ID_COMPOSE);
        else if (item == 1) exec_action(app, ID_SYNC);
        else if (item == 2) exec_action(app, ID_SYNC_CONTACTS);
        else if (item == 3) exec_action(app, ID_EXPORT_VCF);
        else if (item == 5) exec_action(app, ID_PRINT);
        else if (item == 7) app->running = false;
    } else if (menu == 1) {
        if (item == 0) aerion_clip_copy(app);
        else if (item == 1) aerion_clip_paste(app);
        else if (item == 3) exec_action(app, ID_SEARCH);
        else if (item == 4) exec_action(app, ID_PALETTE);
        else if (item == 5) {
            aerion_clip_copy(app);
            if (app->search_focused && app->search_q[0]) { app->search_q[0] = '\0'; app->dirty = true; }
            else if (app->view_mode == VIEW_COMPOSE && app->comp.body[0]) { app->comp.body[0] = '\0'; app->dirty = true; }
        }
    } else if (menu == 2) {
        if (item == 0) exec_action(app, ID_REPLY);
        else if (item == 1) exec_action(app, ID_REPLY_ALL);
        else if (item == 2) exec_action(app, ID_FORWARD);
        else if (item == 4 && app->sel_msg_idx >= 0) {
            app->msgs[app->sel_msg_idx].flags ^= MSG_UNREAD;
            aerion_rebuild_folders(app);
            app->dirty = true;
        }
        else if (item == 5) exec_action(app, ID_STAR);
        else if (item == 6) exec_action(app, ID_ARCHIVE);
        else if (item == 7) exec_action(app, ID_DELETE);
        else if (item == 8) { app->show_raw_html = !app->show_raw_html; app->dirty = true; }
    } else if (menu == 3) {
        if (item == 0) exec_action(app, ID_GOOGLE_AUTH);
        else if (item == 1) exec_action(app, ID_GMAIL_SYNC);
        else if (item == 2) exec_action(app, ID_ACCOUNTS);
    } else if (menu == 4) {
        if (item == 0) aerion_switch_tab(app, TAB_CONTACTS);
        else if (item == 1) exec_action(app, ID_SYNC_CONTACTS);
        else if (item == 2) exec_action(app, ID_EMAIL_CONTACT);
    } else if (menu == 5) {
        if (item == 0) exec_action(app, ID_VIEW_UNIFIED);
        else if (item == 2) exec_action(app, ID_THEME_DARK);
        else if (item == 3) exec_action(app, ID_THEME_LIGHT);
        else if (item == 4) exec_action(app, ID_THEME_AMIGA);
        else if (item == 6) exec_action(app, ID_RIBBON_TOGGLE);
    } else if (menu == 6) {
        if (item == 0 || item == 2) exec_action(app, ID_HELP);
        else if (item == 1) exec_action(app, ID_MAILTO_CFG);
    }
}

/* ==================== Rendering Views ==================== */

static void render_sidebar(aerion_app_t *app, const aerion_pal_t *p, int body_h) {
    fill_rect(app, 0, 0, SIDEBAR_W, body_h, p->sidebar);
    fill_rect(app, SIDEBAR_W - 1, 0, 1, body_h, p->border);

    /* Brand header */
    draw_circle(app, 18, 18, 9, p->accent);
    draw_text(app, 14, 11, "A", 0xFFFFFFFFU);
    draw_text(app, 33, 11, "Aerion", p->text);
    draw_text(app, 86, 11, "0.3.8", p->text_dim);
    fill_rect(app, 10, 32, SIDEBAR_W - 20, 1, p->border);

    /* Folder list */
    int y = 40;
    for (int i = 0; i < app->folder_count && y + 24 < body_h - 86; i++) {
        const aerion_folder_t *f = &app->folders[i];
        bool sel = (app->view_mode == VIEW_MAIL && i == app->sel_folder_idx);
        if (i == 8) {
            draw_text(app, 12, y + 4, "ACCOUNTS", p->text_dim);
            y += 22;
        }
        if (sel) fill_rect(app, 6, y, SIDEBAR_W - 12, 22, p->accent_soft);
        if (f->account_idx >= 0) {
            fill_rect(app, 12, y + 5, 5, 12, app->accounts[f->account_idx].color_argb);
            draw_text_n(app, 22, y + 4, f->name, 15, sel ? p->text : p->text_dim);
        } else {
            draw_text_n(app, 12, y + 4, f->name, 16, sel ? p->text : p->text_dim);
        }
        if (f->unread_count > 0) {
            char nb[12];
            snprintf(nb, sizeof(nb), "%d", f->unread_count);
            fill_rect(app, SIDEBAR_W - 32, y + 4, 22, 14, p->accent);
            draw_text(app, SIDEBAR_W - 25, y + 4, nb, 0xFFFFFFFFU);
        }
        y += 24;
    }

    /* Bottom quick-nav */
    int by = body_h - 80;
    fill_rect(app, 10, by - 6, SIDEBAR_W - 20, 1, p->border);
    draw_button(app, 10, by, SIDEBAR_W - 20, 22, "Contacts",
                app->view_mode == VIEW_CONTACTS ? p->accent : p->btn,
                app->view_mode == VIEW_CONTACTS ? 0xFFFFFFFFU : p->text, p->border);
    draw_button(app, 10, by + 26, SIDEBAR_W - 20, 22, "Google / Sync",
                app->view_mode == VIEW_ACCOUNTS ? p->accent : p->btn,
                app->view_mode == VIEW_ACCOUNTS ? 0xFFFFFFFFU : p->text, p->border);
    draw_button(app, 10, by + 52, SIDEBAR_W - 20, 22, "Compose [C]",
                p->accent, 0xFFFFFFFFU, p->accent);
}

static void render_mail_view(aerion_app_t *app, const aerion_pal_t *p, int body_h) {
    /* Middle pane: Search + Filter chips + Message list */
    int lx = SIDEBAR_W;
    fill_rect(app, lx, 0, LIST_W, body_h, p->list_bg);
    fill_rect(app, lx + LIST_W - 1, 0, 1, body_h, p->border);

    /* Search input */
    fill_rect(app, lx + 8, 8, LIST_W - 16, 22, p->input_bg);
    draw_rect(app, lx + 8, 8, LIST_W - 16, 22, app->search_focused ? p->accent : p->border);
    draw_text_n(app, lx + 14, 12, app->search_q[0] ? app->search_q : "Search mail...",
                (LIST_W - 28) / 8, app->search_q[0] ? p->text : p->text_dim);

    /* Filter chips */
    static const char *const chips[4] = { "All", "Unread", "Star", "Files" };
    int cx = lx + 8;
    for (int c = 0; c < 4; c++) {
        int cw = (LIST_W - 28) / 4;
        bool act = (app->filter_chip == c);
        draw_button(app, cx, 36, cw, 20, chips[c], act ? p->accent : p->btn,
                    act ? 0xFFFFFFFFU : p->text_dim, p->border);
        cx += cw + 4;
    }

    int my = 62;
    for (int fi = app->msg_scroll; fi < app->filtered_count && my + 58 <= body_h; fi++) {
        int mi = app->filtered[fi];
        const aerion_msg_t *m = &app->msgs[mi];
        bool sel = (fi == app->sel_filt_idx);
        fill_rect(app, lx + 1, my, LIST_W - 2, 56, sel ? p->accent_soft : p->list_bg);
        /* Account color bar (Unified Inbox signature feature) */
        fill_rect(app, lx + 2, my + 2, 4, 52, app->accounts[m->account_idx].color_argb);
        if (m->flags & MSG_UNREAD) draw_circle(app, lx + 14, my + 12, 3, p->unread);
        draw_text_n(app, lx + 22, my + 5, m->from_name, 18, (m->flags & MSG_UNREAD) ? p->text : p->text_dim);
        draw_text_n(app, lx + LIST_W - 92, my + 5, m->date_str, 11, p->text_dim);
        draw_text_n(app, lx + 12, my + 21, m->subject, 29, p->text);
        int tc = aerion_thread_count(app, m->thread_id);
        if (tc > 1) {
            char tcb[8]; snprintf(tcb, sizeof(tcb), "(%d)", tc);
            draw_text(app, lx + LIST_W - 32, my + 21, tcb, p->accent);
        }
        draw_text_n(app, lx + 12, my + 37, m->body_plain, 28, p->text_dim);
        if (m->flags & MSG_STARRED) draw_text(app, lx + LIST_W - 26, my + 37, "*", p->star);
        if (m->attach_count > 0)    draw_text(app, lx + LIST_W - 14, my + 37, "@", p->ok);
        fill_rect(app, lx + 6, my + 55, LIST_W - 12, 1, p->border);
        my += 56;
    }
    if (app->filtered_count == 0) {
        draw_text(app, lx + 24, 96, "No messages in folder", p->text_dim);
    }

    /* Right pane: Message viewer + DataTypes attachment renderer */
    int rx = SIDEBAR_W + LIST_W;
    int rw = app->win_w - rx;
    fill_rect(app, rx, 0, rw, body_h, p->panel);
    if (app->sel_msg_idx < 0 || app->sel_msg_idx >= app->msg_count) {
        draw_text(app, rx + 28, 60, "Select a message to read", p->text_dim);
        return;
    }
    aerion_msg_t *m = &app->msgs[app->sel_msg_idx];
    const aerion_account_t *acc = &app->accounts[m->account_idx];

    /* Header card */
    fill_rect(app, rx, 0, rw, 84, p->panel_alt);
    fill_rect(app, rx, 84, rw, 1, p->border);
    draw_text_n(app, rx + 14, 10, m->subject, (rw - 120) / 8, p->text);

    /* Account badge */
    fill_rect(app, rx + rw - 104, 10, 92, 18, acc->color_argb);
    draw_text_n(app, rx + rw - 98, 12, acc->label, 10, 0xFFFFFFFFU);

    char line[256];
    snprintf(line, sizeof(line), "From: %s <%s>", m->from_name, m->from_addr);
    draw_text_n(app, rx + 14, 30, line, (rw - 28) / 8, p->text);
    snprintf(line, sizeof(line), "To:   %s   |   %s", m->to, m->date_str);
    draw_text_n(app, rx + 14, 46, line, (rw - 28) / 8, p->text_dim);

    /* Aerion privacy & security pills */
    int bx = rx + 14;
    if (m->trackers_blocked > 0) {
        char tb[40]; snprintf(tb, sizeof(tb), "Shield: %d trackers blocked", m->trackers_blocked);
        fill_rect(app, bx, 63, 224, 16, p->ok);
        draw_text(app, bx + 6, 64, tb, 0xFF0A1F14U);
        bx += 232;
    }
    if (m->flags & MSG_PGP_SIGNED) {
        fill_rect(app, bx, 63, 96, 16, p->accent);
        draw_text(app, bx + 6, 64, "PGP Signed", 0xFFFFFFFFU);
        bx += 104;
    }
    draw_button(app, rx + rw - 148, 61, 66, 19, "Reply", p->btn, p->text, p->border);
    draw_button(app, rx + rw - 76,  61, 66, 19, "Forward", p->btn, p->text, p->border);

    /* Attachment dock reservation at bottom */
    int att_dock_h = (m->attach_count > 0) ? 186 : 0;
    int body_max_y = body_h - att_dock_h - 6;

    const char *show_txt = app->show_raw_html && m->body_html[0] ? m->body_html :
                           (m->rendered[0] ? m->rendered : m->body_plain);
    draw_wrapped_text(app, rx + 14, 94, rw - 28, body_max_y, show_txt, p->text, app->body_scroll);

    /* Amiga DataTypes Attachment Dock + Inline Preview */
    if (m->attach_count > 0) {
        int dy = body_h - att_dock_h;
        fill_rect(app, rx, dy, rw, att_dock_h, p->panel_alt);
        fill_rect(app, rx, dy, rw, 1, p->border);
        char ahdr[64];
        snprintf(ahdr, sizeof(ahdr), "DataTypes Attachments (%d)", m->attach_count);
        draw_text(app, rx + 14, dy + 6, ahdr, p->text_dim);

        /* Attachment selector chips */
        int cx2 = rx + 14;
        for (int a = 0; a < m->attach_count && a < AERION_MAX_ATTACH; a++) {
            aerion_attach_t *att = &m->attach[a];
            aerion_dt_probe_attach(att);
            bool asel = (a == app->sel_att_idx);
            int cw = 166;
            if (cx2 + cw > rx + rw - 14) break;
            draw_button(app, cx2, dy + 24, cw, 22, att->filename,
                        asel ? p->accent : p->btn,
                        asel ? 0xFFFFFFFFU : p->text, p->border);
            cx2 += cw + 6;
        }

        if (app->sel_att_idx >= 0 && app->sel_att_idx < m->attach_count) {
            aerion_attach_t *att = &m->attach[app->sel_att_idx];
            if (!att->decoded) (void)aerion_dt_decode_attach(att, rw - 170, 114);
            int py = dy + 52;
            fill_rect(app, rx + 12, py, rw - 24, att_dock_h - 58, p->input_bg);
            draw_rect(app, rx + 12, py, rw - 24, att_dock_h - 58, p->border);

            /* Info & action buttons on right side of preview box */
            int ax = rx + rw - 122;
            draw_button(app, ax, py + 8,  102, 22, "MultiView", p->btn, p->text, p->border);
            draw_button(app, ax, py + 34, 102, 22, "Save File", p->btn, p->text, p->border);
            if (att->dt_info.group_id == AE_GID_SOUND || att->dt_info.group_id == AE_GID_MUSIC) {
                draw_button(app, ax, py + 60, 102, 22,
                            app->audio_playing ? "Stop Audio" : "Play Audio",
                            p->ok, 0xFF0A1F14U, p->ok);
            }
            char sinfo[96];
            snprintf(sinfo, sizeof(sinfo), "%s | %lu B",
                     att->dt_summary[0] ? att->dt_summary : att->mime,
                     (unsigned long)att->size_bytes);
            draw_text_n(app, rx + 20, py + 6, sinfo, (ax - rx - 30) / 8, p->text_dim);

            if (att->preview_argb && att->preview_w > 0 && att->preview_h > 0) {
                blit_argb_at(app, rx + 20, py + 24, att->preview_argb,
                             att->preview_w, att->preview_h, ax - 8, py + att_dock_h - 62);
            } else if (att->preview_text && att->preview_text_len > 0) {
                draw_wrapped_text(app, rx + 20, py + 26, ax - rx - 30, py + att_dock_h - 62,
                                  att->preview_text, p->text, 0);
            } else if (att->dt_info.group_id == AE_GID_SOUND) {
                /* Visual waveform bar preview for audio DataType */
                int wy = py + 58;
                for (int i = 0; i < 48 && rx + 24 + i * 6 < ax - 12; i++) {
                    int h = 6 + ((i * 19 + 7) % 24);
                    fill_rect(app, rx + 24 + i * 6, wy - h / 2, 4, h, p->ok);
                }
                draw_text(app, rx + 24, py + 92, "Amiga Audio DataType ready (AHI / Paula)", p->text_dim);
            } else {
                draw_text(app, rx + 20, py + 36, "Binary attachment - use MultiView or Save File", p->text_dim);
            }
        }
    }
}

static void render_compose_view(aerion_app_t *app, const aerion_pal_t *p, int body_h) {
    int x = SIDEBAR_W;
    int w = app->win_w - x;
    fill_rect(app, x, 0, w, body_h, p->panel);
    draw_text(app, x + 20, 14, "Compose New Message", p->text);
    const aerion_account_t *a = &app->accounts[app->comp.account_idx];
    char from_s[160];
    snprintf(from_s, sizeof(from_s), "From: %s <%s> (%s)", a->name, a->email, a->label);
    draw_text_n(app, x + 20, 34, from_s, (w - 40) / 8, p->text_dim);

    static const char *const flbls[3] = { "To:", "Cc:", "Subject:" };
    const char *fvals[3] = { app->comp.to, app->comp.cc, app->comp.subject };
    int fy = 58;
    for (int f = 0; f < 3; f++) {
        draw_text(app, x + 20, fy + 4, flbls[f], p->text_dim);
        fill_rect(app, x + 96, fy, w - 120, 24, p->input_bg);
        draw_rect(app, x + 96, fy, w - 120, 24, app->comp.focus_field == f ? p->accent : p->border);
        draw_text_n(app, x + 104, fy + 5, fvals[f], (w - 136) / 8, p->text);
        fy += 32;
    }

    /* Body editor */
    int by = fy + 6;
    int bh = body_h - by - 58;
    fill_rect(app, x + 20, by, w - 44, bh, p->input_bg);
    draw_rect(app, x + 20, by, w - 44, bh, app->comp.focus_field == 3 ? p->accent : p->border);
    draw_wrapped_text(app, x + 28, by + 8, w - 60, by + bh - 8,
                      app->comp.body[0] ? app->comp.body : "(Type message body...)",
                      app->comp.body[0] ? p->text : p->text_dim, 0);

    /* Autocomplete dropdown over Body for Google/local contacts */
    if (app->comp.show_ac && app->comp.ac_count > 0) {
        int ay = 82;
        int ah = app->comp.ac_count * 22 + 4;
        fill_rect(app, x + 96, ay, w - 180, ah, p->panel_alt);
        draw_rect(app, x + 96, ay, w - 180, ah, p->accent);
        for (int i = 0; i < app->comp.ac_count; i++) {
            const aerion_contact_t *c = &app->contacts[app->comp.ac_matches[i]];
            bool sel = (i == app->comp.ac_sel);
            if (sel) fill_rect(app, x + 98, ay + 2 + i * 22, w - 184, 22, p->accent_soft);
            char lb[160];
            snprintf(lb, sizeof(lb), "%s <%s> %s", c->name, c->email,
                     c->source == CONTACT_GOOGLE ? "[Google]" : "");
            draw_text_n(app, x + 104, ay + 6 + i * 22, lb, (w - 196) / 8, p->text);
        }
    }

    /* Bottom action row */
    int act_y = body_h - 42;
    draw_button(app, x + 20,  act_y, 148, 28, "Send Message", p->accent, 0xFFFFFFFFU, p->accent);
    draw_button(app, x + 178, act_y, 118, 28, "Save Draft", p->btn, p->text, p->border);
    draw_button(app, x + 306, act_y, 118, 28, "Attach PNG", p->btn, p->text, p->border);
    draw_button(app, x + 434, act_y, 96,  28, "Discard", p->danger, 0xFFFFFFFFU, p->danger);
    if (app->comp.attach_count > 0) {
        char ab[64]; snprintf(ab, sizeof(ab), "Attached: %d", app->comp.attach_count);
        draw_text(app, x + 542, act_y + 7, ab, p->ok);
    }
}

static void render_contacts_view(aerion_app_t *app, const aerion_pal_t *p, int body_h) {
    int x = SIDEBAR_W;
    int w = app->win_w - x;
    fill_rect(app, x, 0, w, body_h, p->panel);
    draw_text(app, x + 18, 12, "Contacts (Google People API + CardDAV + Local)", p->text);
    draw_button(app, x + w - 280, 8, 134, 24, "Sync Google", p->accent, 0xFFFFFFFFU, p->accent);
    draw_button(app, x + w - 138, 8, 120, 24, "Export vCard", p->btn, p->text, p->border);
    fill_rect(app, x, 38, w, 1, p->border);

    int lw = 330;
    int y = 46;
    for (int i = app->contact_scroll; i < app->contact_count && y + 40 <= body_h; i++) {
        const aerion_contact_t *c = &app->contacts[i];
        if (!c->used) continue;
        bool sel = (i == app->sel_contact);
        fill_rect(app, x + 8, y, lw - 16, 36, sel ? p->accent_soft : p->list_bg);
        draw_circle(app, x + 26, y + 18, 12, c->avatar_color);
        char ini[2] = { (char)toupper((unsigned char)c->name[0]), '\0' };
        draw_text(app, x + 22, y + 11, ini, 0xFFFFFFFFU);
        draw_text_n(app, x + 46, y + 4, c->name, 26, p->text);
        draw_text_n(app, x + 46, y + 19, c->email, 26, p->text_dim);
        fill_rect(app, x + 8, y + 36, lw - 16, 1, p->border);
        y += 38;
    }

    /* Contact detail card */
    int dx = x + lw + 12;
    int dw = w - lw - 24;
    fill_rect(app, dx, 50, dw, body_h - 66, p->panel_alt);
    draw_rect(app, dx, 50, dw, body_h - 66, p->border);
    if (app->sel_contact >= 0 && app->sel_contact < app->contact_count) {
        const aerion_contact_t *c = &app->contacts[app->sel_contact];
        draw_circle(app, dx + 40, 92, 24, c->avatar_color);
        char ini[2] = { (char)toupper((unsigned char)c->name[0]), '\0' };
        draw_text(app, dx + 36, 85, ini, 0xFFFFFFFFU);
        draw_text_n(app, dx + 78, 74, c->name, (dw - 90) / 8, p->text);
        const char *src_lbl = c->source == CONTACT_GOOGLE ? "Source: Google Account (People API v1)" :
                              c->source == CONTACT_CARDDAV ? "Source: CardDAV" : "Source: Local vCard";
        draw_text_n(app, dx + 78, 94, src_lbl, (dw - 90) / 8, p->ok);
        char buf[160];
        snprintf(buf, sizeof(buf), "Email: %s", c->email);
        draw_text_n(app, dx + 22, 136, buf, (dw - 40) / 8, p->text);
        snprintf(buf, sizeof(buf), "Phone: %s", c->phone[0] ? c->phone : "(not set)");
        draw_text_n(app, dx + 22, 158, buf, (dw - 40) / 8, p->text_dim);
        snprintf(buf, sizeof(buf), "Org:   %s", c->org[0] ? c->org : "(not set)");
        draw_text_n(app, dx + 22, 180, buf, (dw - 40) / 8, p->text_dim);
        if (c->resource_name[0]) {
            snprintf(buf, sizeof(buf), "Google ID: %s", c->resource_name);
            draw_text_n(app, dx + 22, 202, buf, (dw - 40) / 8, p->text_dim);
        }
        draw_button(app, dx + 22, 240, 168, 28, "Compose Email", p->accent, 0xFFFFFFFFU, p->accent);
        draw_button(app, dx + 200, 240, 148, 28, "Add New Contact", p->btn, p->text, p->border);
    }
}

static void render_accounts_view(aerion_app_t *app, const aerion_pal_t *p, int body_h) {
    int x = SIDEBAR_W;
    int w = app->win_w - x;
    fill_rect(app, x, 0, w, body_h, p->panel);
    draw_text(app, x + 20, 14, "Accounts, Google OAuth2 & Sync Settings", p->text);
    fill_rect(app, x, 36, w, 1, p->border);

    int y = 48;
    for (int i = 0; i < app->account_count; i++) {
        const aerion_account_t *a = &app->accounts[i];
        bool sel = (i == app->sel_account);
        fill_rect(app, x + 16, y, w - 32, 86, sel ? p->accent_soft : p->panel_alt);
        draw_rect(app, x + 16, y, w - 32, 86, sel ? p->accent : p->border);
        fill_rect(app, x + 16, y, 6, 86, a->color_argb);

        char hd[160];
        snprintf(hd, sizeof(hd), "%s  <%s>   [%s]", a->label, a->email,
                 a->auth_type == AUTH_OAUTH2_GOOGLE ? "Google OAuth2" : "IMAP/SMTP");
        draw_text_n(app, x + 32, y + 8, hd, (w - 64) / 8, p->text);

        char srv[192];
        snprintf(srv, sizeof(srv), "IMAP: %s:%u  |  SMTP: %s:%u  |  API: %s",
                 a->imap_host, (unsigned)a->imap_port, a->smtp_host, (unsigned)a->smtp_port,
                 a->use_gmail_api ? "Gmail REST v1 + People v1" : "Standard");
        draw_text_n(app, x + 32, y + 28, srv, (w - 64) / 8, p->text_dim);

        char st[160];
        snprintf(st, sizeof(st), "Status: %s   |   OAuth2 client_id: %s",
                 a->status[0] ? a->status : "Ready",
                 a->client_id[0] ? "Configured" : "Set in ENVARC:Aerion/accounts.ini");
        draw_text_n(app, x + 32, y + 48, st, (w - 64) / 8, p->ok);
        if (a->user_code[0]) {
            char uc[160];
            snprintf(uc, sizeof(uc), "Device Auth Code: %s  at  %s", a->user_code, a->verify_url);
            draw_text_n(app, x + 32, y + 66, uc, (w - 64) / 8, p->star);
        }
        y += 98;
    }

    int by = y + 8;
    draw_button(app, x + 16,  by, 178, 28, "Google OAuth2 Auth", p->accent, 0xFFFFFFFFU, p->accent);
    draw_button(app, x + 204, by, 140, 28, "Sync Gmail Now", p->btn, p->text, p->border);
    draw_button(app, x + 354, by, 166, 28, "Sync Google Contacts", p->btn, p->text, p->border);
    draw_button(app, x + 530, by, 140, 28, "MAILTO: Status", p->btn, p->text, p->border);

    int iy = by + 44;
    if (iy + 96 < body_h) {
        fill_rect(app, x + 16, iy, w - 32, 92, p->input_bg);
        draw_rect(app, x + 16, iy, w - 32, 92, p->border);
        draw_text(app, x + 28, iy + 10, "Supported Providers (hkdb/aerion presets):", p->text);
        draw_text(app, x + 28, iy + 28, "Gmail (OAuth2 + Gmail API + People API), Outlook/M365, Yahoo, Fastmail,", p->text_dim);
        draw_text(app, x + 28, iy + 46, "iCloud, Proton Bridge, Mailfence, Zoho, Mailbox.org, Custom IMAP/SMTP.", p->text_dim);
        draw_text(app, x + 28, iy + 64, "ARexx Port: AERION.1  |  DOS Handler: MAILTO:  |  Commodity: Ctrl+Alt+E", p->accent);
    }
}

static void render_palette_overlay(aerion_app_t *app, const aerion_pal_t *p) {
    static const char *const cmds[] = {
        "Compose New Message", "Sync All Accounts (Gmail/IMAP)", "Sync Google Contacts",
        "Google OAuth2 Sign-In", "Switch Theme: Dark", "Switch Theme: Light",
        "Switch Theme: Amiga Classic", "Toggle Tabbed / Ribbon Mode", "Check MAILTO: Status"
    };
    int pw = 420, ph = 240;
    int px = (app->win_w - pw) / 2;
    int py = 60;
    fill_rect(app, px, py, pw, ph, p->panel_alt);
    draw_rect(app, px, py, pw, ph, p->accent);
    draw_text(app, px + 14, py + 10, "Command Launcher (Ctrl+K) - Esc to close", p->text);
    fill_rect(app, px + 10, py + 30, pw - 20, 1, p->border);
    for (int i = 0; i < 9; i++) {
        int ry = py + 36 + i * 22;
        if (i == app->pal_sel) fill_rect(app, px + 10, ry, pw - 20, 20, p->accent_soft);
        draw_text(app, px + 18, ry + 3, cmds[i], i == app->pal_sel ? p->text : p->text_dim);
    }
}

static void render_help_view(aerion_app_t *app, const aerion_pal_t *p, int body_h) {
    int x = SIDEBAR_W;
    int w = app->win_w - x;
    fill_rect(app, x, 0, w, body_h, p->panel);
    draw_text(app, x + 22, 18, "Aerion 0.3.8-aix — Keyboard Shortcuts & Integration", p->text);
    static const char *const lines[] = {
        "j / k / Up / Down   Navigate messages",
        "c                   Compose new email",
        "r / a / w           Reply / Reply All / Forward",
        "s                   Sync active account (Gmail / IMAP)",
        "t                   Toggle star",
        "e / d               Archive / Move to Trash",
        "/                   Search messages",
        "Ctrl+K              Command Launcher",
        "1..5                Switch Ribbon Tab (Mail/Compose/Contacts/Google/View)",
        "",
        "ARexx Port:         AERION.1 (GETSTATUS, SYNC, SYNC_CONTACTS, COMPOSE, MAILTO, ...)",
        "DOS Device:         MAILTO:user@host?subject=Hi (Type MAILTO:STATUS)",
        "Commodity:          MailtoHandler (Ctrl+Alt+E, Exchange controllable)",
        "DataTypes:          PNG, JPEG, GIF, IFF/ILBM, SVG, WebP, TIFF, PDF, WAV, MP3, TXT",
        "Config Path:        ENVARC:Aerion/accounts.ini & ENVARC:Aerion/contacts.vcf",
        NULL
    };
    int y = 50;
    for (int i = 0; lines[i] && y + 18 < body_h; i++) {
        draw_text(app, x + 22, y, lines[i], lines[i][0] ? p->text_dim : p->text);
        y += 20;
    }
}

void aerion_render(aerion_app_t *app) {
    if (!app || !app->fb || app->win_w <= 0 || app->win_h <= 0) return;
    aerion_pal_t p;
    aerion_get_palette(app->theme, &p);
    int body_h = app->win_h - STATUS_H;
    if (body_h < 100) body_h = 100;

    fill_rect(app, 0, 0, app->win_w, app->win_h, p.bg);
    render_sidebar(app, &p, body_h);

    switch (app->view_mode) {
        case VIEW_COMPOSE:  render_compose_view(app, &p, body_h); break;
        case VIEW_CONTACTS: render_contacts_view(app, &p, body_h); break;
        case VIEW_ACCOUNTS: render_accounts_view(app, &p, body_h); break;
        case VIEW_HELP:     render_help_view(app, &p, body_h); break;
        default:
            render_mail_view(app, &p, body_h);
            if (app->view_mode == VIEW_PALETTE) render_palette_overlay(app, &p);
            break;
    }

    /* Status bar */
    int sy = app->win_h - STATUS_H;
    fill_rect(app, 0, sy, app->win_w, STATUS_H, p.sidebar);
    fill_rect(app, 0, sy, app->win_w, 1, p.border);
    draw_text_n(app, 10, sy + 4, app->status, (app->win_w - 220) / 8, p.text_dim);
    char rs[48];
    snprintf(rs, sizeof(rs), "ARexx: %s  |  %d msgs",
             app->rexx_port[0] ? app->rexx_port : "offline", app->msg_count);
    draw_text(app, app->win_w - (int)strlen(rs) * 8 - 10, sy + 4, rs, p.accent);

    (void)amiga_wb_win_blit(app->wb_win, app->fb, (unsigned long)app->win_w, (unsigned long)app->win_h);
    app->dirty = false;
}

/* ==================== Mouse & Keyboard Handling ==================== */

static void handle_mouse_down(aerion_app_t *app, int x, int y) {
    int body_h = app->win_h - STATUS_H;
    /* Sidebar clicks */
    if (x < SIDEBAR_W) {
        int by = body_h - 80;
        if (y >= by && y < by + 22) { aerion_switch_tab(app, TAB_CONTACTS); return; }
        if (y >= by + 26 && y < by + 48) { aerion_switch_tab(app, TAB_GOOGLE); return; }
        if (y >= by + 52 && y < by + 74) { exec_action(app, ID_COMPOSE); return; }
        int fy = 40;
        for (int i = 0; i < app->folder_count && fy + 24 < body_h - 86; i++) {
            if (i == 8) fy += 22;
            if (y >= fy && y < fy + 24) {
                app->sel_folder_idx = i;
                aerion_apply_filter(app);
                aerion_switch_tab(app, TAB_MAIL);
                return;
            }
            fy += 24;
        }
        return;
    }

    if (app->view_mode == VIEW_MAIL) {
        int lx = SIDEBAR_W;
        if (x >= lx && x < lx + LIST_W) {
            if (y >= 8 && y < 30) { app->search_focused = true; app->dirty = true; return; }
            app->search_focused = false;
            if (y >= 36 && y < 56) {
                int cw = (LIST_W - 28) / 4;
                int ci = (x - (lx + 8)) / (cw + 4);
                if (ci >= 0 && ci < 4) { app->filter_chip = ci; aerion_apply_filter(app); app->dirty = true; }
                return;
            }
            if (y >= 62) {
                int fi = app->msg_scroll + (y - 62) / 56;
                if (fi >= 0 && fi < app->filtered_count) aerion_select_message(app, fi);
                return;
            }
        } else {
            int rx = SIDEBAR_W + LIST_W;
            int rw = app->win_w - rx;
            if (y >= 61 && y <= 80) {
                if (x >= rx + rw - 148 && x < rx + rw - 82) exec_action(app, ID_REPLY);
                else if (x >= rx + rw - 76 && x < rx + rw - 10) exec_action(app, ID_FORWARD);
                return;
            }
            if (app->sel_msg_idx >= 0) {
                aerion_msg_t *m = &app->msgs[app->sel_msg_idx];
                if (m->attach_count > 0) {
                    int dy = body_h - 186;
                    if (y >= dy + 24 && y < dy + 46) {
                        int ai = (x - (rx + 14)) / 172;
                        if (ai >= 0 && ai < m->attach_count) {
                            app->sel_att_idx = ai;
                            (void)aerion_dt_decode_attach(&m->attach[ai], rw - 170, 114);
                            app->dirty = true;
                        }
                        return;
                    }
                    int py = dy + 52;
                    int ax = rx + rw - 122;
                    if (x >= ax && x <= ax + 102 && app->sel_att_idx < m->attach_count) {
                        aerion_attach_t *att = &m->attach[app->sel_att_idx];
                        if (y >= py + 8 && y < py + 30) {
                            (void)aerion_dt_open_external(att);
                            snprintf(app->status, sizeof(app->status), "Opened %s in MultiView", att->filename);
                        } else if (y >= py + 34 && y < py + 56) {
                            char sp[256] = "";
                            if (aerion_dt_save_to_downloads(att, sp, sizeof(sp)) == 0)
                                snprintf(app->status, sizeof(app->status), "Saved: %s", sp);
                            else
                                snprintf(app->status, sizeof(app->status), "Save failed for %s", att->filename);
                        } else if (y >= py + 60 && y < py + 82 &&
                                   (att->dt_info.group_id == AE_GID_SOUND || att->dt_info.group_id == AE_GID_MUSIC)) {
                            if (app->audio_playing) aerion_dt_stop_audio(app);
                            else (void)aerion_dt_play_audio(app, app->sel_msg_idx, app->sel_att_idx);
                        }
                        app->dirty = true;
                    }
                }
            }
        }
    } else if (app->view_mode == VIEW_COMPOSE) {
        int cx = SIDEBAR_W;
        int cw = app->win_w - cx;
        if (app->comp.show_ac && x >= cx + 96 && x < cx + cw - 84 && y >= 82 && y < 82 + app->comp.ac_count * 22) {
            int sel = (y - 82) / 22;
            if (sel >= 0 && sel < app->comp.ac_count) {
                snprintf(app->comp.to, sizeof(app->comp.to), "%s", app->contacts[app->comp.ac_matches[sel]].email);
                app->comp.show_ac = false;
                app->comp.focus_field = 2;
                app->dirty = true;
            }
            return;
        }
        int act_y = body_h - 42;
        if (y >= act_y && y < act_y + 28) {
            if (x >= cx + 20 && x < cx + 168) exec_action(app, ID_SEND);
            else if (x >= cx + 178 && x < cx + 296) exec_action(app, ID_SAVE_DRAFT);
            else if (x >= cx + 306 && x < cx + 424) exec_action(app, ID_INSERT_IMG);
            else if (x >= cx + 434 && x < cx + 530) exec_action(app, ID_DISCARD);
            return;
        }
        if (y >= 58 && y < 82) app->comp.focus_field = 0;
        else if (y >= 90 && y < 114) app->comp.focus_field = 1;
        else if (y >= 122 && y < 146) app->comp.focus_field = 2;
        else if (y >= 154) app->comp.focus_field = 3;
        aerion_compose_update_autocomplete(app);
        app->dirty = true;
    } else if (app->view_mode == VIEW_CONTACTS) {
        int cx = SIDEBAR_W;
        int cw = app->win_w - cx;
        if (y >= 8 && y < 32) {
            if (x >= cx + cw - 280 && x < cx + cw - 146) exec_action(app, ID_SYNC_CONTACTS);
            else if (x >= cx + cw - 138 && x < cx + cw - 18) exec_action(app, ID_EXPORT_VCF);
            return;
        }
        if (x < cx + 330 && y >= 46) {
            int ci = app->contact_scroll + (y - 46) / 38;
            if (ci >= 0 && ci < app->contact_count) { app->sel_contact = ci; app->dirty = true; }
            return;
        }
        if (y >= 240 && y < 268) {
            if (x >= cx + 364 && x < cx + 532) exec_action(app, ID_EMAIL_CONTACT);
            else if (x >= cx + 542 && x < cx + 690) exec_action(app, ID_NEW_CONTACT);
        }
    } else if (app->view_mode == VIEW_ACCOUNTS) {
        int ax = SIDEBAR_W;
        int by = 48 + app->account_count * 98 + 8;
        if (y >= by && y < by + 28) {
            if (x >= ax + 16 && x < ax + 194) exec_action(app, ID_GOOGLE_AUTH);
            else if (x >= ax + 204 && x < ax + 344) exec_action(app, ID_GMAIL_SYNC);
            else if (x >= ax + 354 && x < ax + 520) exec_action(app, ID_PEOPLE_SYNC);
            else if (x >= ax + 530 && x < ax + 670) exec_action(app, ID_MAILTO_CFG);
        } else if (y >= 48 && y < 48 + app->account_count * 98) {
            int ai = (y - 48) / 98;
            if (ai >= 0 && ai < app->account_count) { app->sel_account = ai; app->dirty = true; }
        }
    }
}

static void handle_key(aerion_app_t *app, uint32_t ch) {
    if (ch == 0x1B) { /* Escape */
        app->search_focused = false;
        app->comp.show_ac = false;
        if (app->view_mode == VIEW_PALETTE || app->view_mode == VIEW_HELP) app->view_mode = VIEW_MAIL;
        app->dirty = true;
        return;
    }
    if (ch == 0x0B) { exec_action(app, ID_PALETTE); return; } /* Ctrl+K */
    if (ch == 0x03) { aerion_clip_copy(app); return; }        /* Ctrl+C */
    if (ch == 0x16) { aerion_clip_paste(app); return; }       /* Ctrl+V */

    if (app->view_mode == VIEW_PALETTE) {
        if (ch == '\r' || ch == '\n') {
            static const int map[9] = {
                ID_COMPOSE, ID_SYNC, ID_SYNC_CONTACTS, ID_GOOGLE_AUTH,
                ID_THEME_DARK, ID_THEME_LIGHT, ID_THEME_AMIGA, ID_RIBBON_TOGGLE, ID_MAILTO_CFG
            };
            app->view_mode = VIEW_MAIL;
            exec_action(app, map[app->pal_sel % 9]);
        } else if (ch == 'j' || ch == 'J') {
            app->pal_sel = (app->pal_sel + 1) % 9; app->dirty = true;
        } else if (ch == 'k' || ch == 'K') {
            app->pal_sel = (app->pal_sel + 8) % 9; app->dirty = true;
        }
        return;
    }

    if (app->search_focused) {
        size_t len = strlen(app->search_q);
        if (ch == '\r' || ch == '\n') app->search_focused = false;
        else if (ch == '\b' || ch == 127) { if (len > 0) app->search_q[len - 1] = '\0'; }
        else if (ch >= 32 && ch < 127 && len + 1 < sizeof(app->search_q)) {
            app->search_q[len] = (char)ch;
            app->search_q[len + 1] = '\0';
        }
        aerion_apply_filter(app);
        app->dirty = true;
        return;
    }

    if (app->view_mode == VIEW_COMPOSE) {
        if (ch == '\t') {
            app->comp.focus_field = (app->comp.focus_field + 1) % 4;
            aerion_compose_update_autocomplete(app);
            app->dirty = true;
            return;
        }
        char *dst = app->comp.body;
        size_t cap = sizeof(app->comp.body);
        if (app->comp.focus_field == 0) { dst = app->comp.to; cap = sizeof(app->comp.to); }
        else if (app->comp.focus_field == 1) { dst = app->comp.cc; cap = sizeof(app->comp.cc); }
        else if (app->comp.focus_field == 2) { dst = app->comp.subject; cap = sizeof(app->comp.subject); }
        size_t len = strlen(dst);
        if (ch == '\b' || ch == 127) { if (len > 0) dst[len - 1] = '\0'; }
        else if ((ch == '\r' || ch == '\n') && app->comp.focus_field == 3 && len + 1 < cap) {
            dst[len] = '\n'; dst[len + 1] = '\0';
        } else if (ch >= 32 && ch < 127 && len + 1 < cap) {
            dst[len] = (char)ch; dst[len + 1] = '\0';
        }
        if (app->comp.focus_field == 0) aerion_compose_update_autocomplete(app);
        app->dirty = true;
        return;
    }

    switch (ch) {
        case 'j': if (app->sel_filt_idx + 1 < app->filtered_count) aerion_select_message(app, app->sel_filt_idx + 1); break;
        case 'k': if (app->sel_filt_idx > 0) aerion_select_message(app, app->sel_filt_idx - 1); break;
        case 'c': exec_action(app, ID_COMPOSE); break;
        case 'r': exec_action(app, ID_REPLY); break;
        case 'a': exec_action(app, ID_REPLY_ALL); break;
        case 'w': exec_action(app, ID_FORWARD); break;
        case 's': exec_action(app, ID_SYNC); break;
        case 't': exec_action(app, ID_STAR); break;
        case 'e': exec_action(app, ID_ARCHIVE); break;
        case 'd': exec_action(app, ID_DELETE); break;
        case '/': exec_action(app, ID_SEARCH); break;
        case '1': aerion_switch_tab(app, TAB_MAIL); break;
        case '2': aerion_switch_tab(app, TAB_COMPOSE); break;
        case '3': aerion_switch_tab(app, TAB_CONTACTS); break;
        case '4': aerion_switch_tab(app, TAB_GOOGLE); break;
        case '5': aerion_switch_tab(app, TAB_VIEW); break;
        case 'q': app->running = false; break;
        default: break;
    }
}

/* ==================== ARexx Port (AERION.1) ==================== */

int aerion_handle_arexx(aerion_app_t *app, const char *cmd, char *res_out, size_t res_cap) {
    if (!cmd) return 10;
    while (*cmd == ' ' || *cmd == '\t') cmd++;
    char verb[32];
    size_t vi = 0;
    while (cmd[vi] && cmd[vi] != ' ' && cmd[vi] != '\t' && vi + 1 < sizeof(verb)) {
        verb[vi] = (char)toupper((unsigned char)cmd[vi]);
        vi++;
    }
    verb[vi] = '\0';
    const char *arg = cmd + vi;
    while (*arg == ' ' || *arg == '\t') arg++;

    if (strcmp(verb, "GETSTATUS") == 0) {
        snprintf(res_out, res_cap,
                 "READY accounts=%d folders=%d messages=%d unread=%d contacts=%d view=%d tab=%d theme=%d",
                 app->account_count, app->folder_count, app->msg_count,
                 aerion_count_unread(app, -1, FLD_UNIFIED), app->contact_count,
                 app->view_mode, app->active_tab, app->theme);
        return 0;
    }
    if (strcmp(verb, "SYNC") == 0 || strcmp(verb, "CHECKMAIL") == 0) {
        int rc = aerion_sync_account(app, app->sel_account, res_out, res_cap);
        snprintf(app->status, sizeof(app->status), "%s", res_out);
        app->dirty = true;
        return rc >= 0 ? 0 : 5;
    }
    if (strcmp(verb, "SYNC_CONTACTS") == 0) {
        int rc = aerion_google_contacts_sync(app, app->sel_account, res_out, res_cap);
        snprintf(app->status, sizeof(app->status), "%s", res_out);
        app->dirty = true;
        return rc >= 0 ? 0 : 5;
    }
    if (strcmp(verb, "LIST_ACCOUNTS") == 0) {
        size_t pos = 0; res_out[0] = '\0';
        for (int i = 0; i < app->account_count && pos + 8 < res_cap; i++) {
            pos += (size_t)snprintf(res_out + pos, res_cap - pos, "%s%s(%s)",
                                    i ? ";" : "", app->accounts[i].email, app->accounts[i].label);
        }
        return 0;
    }
    if (strcmp(verb, "LIST_FOLDERS") == 0) {
        size_t pos = 0; res_out[0] = '\0';
        for (int i = 0; i < app->folder_count && pos + 8 < res_cap; i++) {
            pos += (size_t)snprintf(res_out + pos, res_cap - pos, "%s%s(%d)",
                                    i ? ";" : "", app->folders[i].name, app->folders[i].unread_count);
        }
        return 0;
    }
    if (strcmp(verb, "SELECT_FOLDER") == 0) {
        for (int i = 0; i < app->folder_count; i++) {
            if (strcasecmp(app->folders[i].name, arg) == 0) {
                app->sel_folder_idx = i;
                aerion_apply_filter(app);
                app->view_mode = VIEW_MAIL;
                app->dirty = true;
                snprintf(res_out, res_cap, "OK %s count=%d", app->folders[i].name, app->filtered_count);
                return 0;
            }
        }
        snprintf(res_out, res_cap, "NOTFOUND %s", arg);
        return 5;
    }
    if (strcmp(verb, "LIST_MESSAGES") == 0) {
        size_t pos = 0; res_out[0] = '\0';
        for (int i = 0; i < app->filtered_count && i < 12 && pos + 16 < res_cap; i++) {
            const aerion_msg_t *m = &app->msgs[app->filtered[i]];
            pos += (size_t)snprintf(res_out + pos, res_cap - pos, "%s[%d]%s",
                                    i ? ";" : "", i, m->subject);
        }
        return 0;
    }
    if (strcmp(verb, "SELECT_MESSAGE") == 0) {
        int idx = atoi(arg);
        if (idx < 0 || idx >= app->filtered_count) { snprintf(res_out, res_cap, "BADINDEX"); return 5; }
        aerion_select_message(app, idx);
        app->view_mode = VIEW_MAIL;
        snprintf(res_out, res_cap, "OK %s", app->msgs[app->sel_msg_idx].subject);
        return 0;
    }
    if (strcmp(verb, "GET_MESSAGE") == 0) {
        int idx = arg[0] ? atoi(arg) : app->sel_filt_idx;
        if (idx < 0 || idx >= app->filtered_count) { snprintf(res_out, res_cap, "BADINDEX"); return 5; }
        const aerion_msg_t *m = &app->msgs[app->filtered[idx]];
        snprintf(res_out, res_cap, "FROM=%s SUBJECT=%s ATTACH=%d TRACKERS=%d",
                 m->from_addr, m->subject, m->attach_count, m->trackers_blocked);
        return 0;
    }
    if (strcmp(verb, "ATTACH_PREVIEW") == 0) {
        int ai = arg[0] ? atoi(arg) : 0;
        if (app->sel_msg_idx < 0 || ai < 0 || ai >= app->msgs[app->sel_msg_idx].attach_count) {
            snprintf(res_out, res_cap, "NOATTACH");
            return 5;
        }
        app->sel_att_idx = ai;
        aerion_attach_t *att = &app->msgs[app->sel_msg_idx].attach[ai];
        int rc = aerion_dt_decode_attach(att, 420, 140);
        app->dirty = true;
        if (rc == 0) {
            snprintf(res_out, res_cap, "OK %s %dx%d %s",
                     aerion_dt_group_name(att->dt_info.group_id),
                     att->preview_w, att->preview_h, att->filename);
            return 0;
        }
        snprintf(res_out, res_cap, "ERR %s", att->filename);
        return 5;
    }
    if (strcmp(verb, "SEARCH") == 0) {
        snprintf(app->search_q, sizeof(app->search_q), "%s", arg);
        aerion_apply_filter(app);
        app->view_mode = VIEW_MAIL;
        app->dirty = true;
        snprintf(res_out, res_cap, "MATCHES %d", app->filtered_count);
        return 0;
    }
    if (strcmp(verb, "COMPOSE") == 0) {
        char tmp[512];
        snprintf(tmp, sizeof(tmp), "%s", arg);
        char *p1 = strchr(tmp, '|');
        char *p2 = p1 ? strchr(p1 + 1, '|') : NULL;
        if (p1) *p1++ = '\0';
        if (p2) *p2++ = '\0';
        memset(&app->comp, 0, sizeof(app->comp));
        snprintf(app->comp.to, sizeof(app->comp.to), "%s", tmp);
        if (p1) snprintf(app->comp.subject, sizeof(app->comp.subject), "%s", p1);
        if (p2) snprintf(app->comp.body, sizeof(app->comp.body), "%s", p2);
        aerion_switch_tab(app, TAB_COMPOSE);
        app->view_mode = VIEW_COMPOSE;
        app->dirty = true;
        snprintf(res_out, res_cap, "OK COMPOSE %s", app->comp.to);
        return 0;
    }
    if (strcmp(verb, "MAILTO") == 0) {
        aerion_open_mailto(app, arg, NULL);
        snprintf(res_out, res_cap, "OK MAILTO %s", app->comp.to);
        return 0;
    }
    if (strcmp(verb, "SEND") == 0) {
        int rc = aerion_send_compose(app, res_out, res_cap);
        app->view_mode = VIEW_MAIL;
        aerion_switch_tab(app, TAB_MAIL);
        app->dirty = true;
        return rc == 0 ? 0 : 5;
    }
    if (strcmp(verb, "GET_CONTACTS") == 0) {
        size_t pos = 0; res_out[0] = '\0';
        int out_n = 0;
        for (int i = 0; i < app->contact_count && out_n < 12 && pos + 20 < res_cap; i++) {
            const aerion_contact_t *c = &app->contacts[i];
            if (!c->used) continue;
            if (arg[0] && !aerion_str_icontains(c->name, arg) && !aerion_str_icontains(c->email, arg)) continue;
            pos += (size_t)snprintf(res_out + pos, res_cap - pos, "%s%s<%s>", out_n ? ";" : "", c->name, c->email);
            out_n++;
        }
        return 0;
    }
    if (strcmp(verb, "SET_VIEW") == 0) {
        if (strcasecmp(arg, "MAIL") == 0) app->view_mode = VIEW_MAIL;
        else if (strcasecmp(arg, "COMPOSE") == 0) app->view_mode = VIEW_COMPOSE;
        else if (strcasecmp(arg, "CONTACTS") == 0) app->view_mode = VIEW_CONTACTS;
        else if (strcasecmp(arg, "ACCOUNTS") == 0) app->view_mode = VIEW_ACCOUNTS;
        else if (strcasecmp(arg, "PALETTE") == 0) app->view_mode = VIEW_PALETTE;
        else if (strcasecmp(arg, "HELP") == 0) app->view_mode = VIEW_HELP;
        app->dirty = true;
        snprintf(res_out, res_cap, "OK VIEW %d", app->view_mode);
        return 0;
    }
    if (strcmp(verb, "SET_TAB") == 0) {
        int t = atoi(arg);
        aerion_switch_tab(app, t);
        snprintf(res_out, res_cap, "OK TAB %d", app->active_tab);
        return 0;
    }
    if (strcmp(verb, "SET_THEME") == 0) {
        if (strcasecmp(arg, "LIGHT") == 0) aerion_set_theme(app, THEME_LIGHT);
        else if (strcasecmp(arg, "AMIGA") == 0) aerion_set_theme(app, THEME_AMIGA);
        else aerion_set_theme(app, THEME_DARK);
        snprintf(res_out, res_cap, "OK THEME %d", app->theme);
        return 0;
    }
    if (strcmp(verb, "SET_RIBBON") == 0) {
        app->ribbon_mode = (strcasecmp(arg, "RIBBON") == 0 || strcmp(arg, "0") == 0) ? 0 : 1;
        app->needs_ribbon_rebuild = true;
        snprintf(res_out, res_cap, "OK RIBBON %s", app->ribbon_mode ? "TABBED" : "RIBBON");
        return 0;
    }
    if (strcmp(verb, "QUIT") == 0) {
        app->running = false;
        snprintf(res_out, res_cap, "BYE");
        return 0;
    }
    snprintf(res_out, res_cap, "UNKNOWN %s", verb);
    return 10;
}

/* ==================== Main Entry ==================== */

int main(int argc, char **argv) {
    aerion_app_t *app = (aerion_app_t *)calloc(1, sizeof(aerion_app_t));
    if (!app) return 1;

    aerion_net_init();
    aerion_store_init(app);
    snprintf(app->status, sizeof(app->status), "Ready — Unified Inbox (%d unread) | ARexx AERION.1",
             aerion_count_unread(app, -1, FLD_UNIFIED));

    app->win_w = 1000;
    app->win_h = 560;
    app->wb_win = amiga_wb_win_open_at("Aerion Mail 0.3.8 (AmI x64 OS)", 12, 24,
                                       (unsigned long)app->win_w, (unsigned long)app->win_h,
                                       AMIGA_WB_WIN_MENU);
    if (app->wb_win < 0) {
        fprintf(stderr, "aerion: failed to open Workbench window\n");
        aerion_net_shutdown();
        free(app);
        return 1;
    }

    attach_menus(app);
    attach_ribbon(app);

    app->fb = (uint32_t *)calloc((size_t)app->win_w * (size_t)app->win_h, 4U);
    app->rexx_handle = amiga_rexx_port_open("AERION", app->rexx_port, sizeof(app->rexx_port));
    app->running = true;
    app->dirty = true;

    /* Select initial message & decode its DataType inline attachment immediately */
    if (app->filtered_count > 0) aerion_select_message(app, 0);

    /* Parse startup --mailto / --mailto-file / --rexx / --tab / --theme / --ribbon / --open-menu / --hold-ms */
    int hold_ms = 0;
    int open_menu = -1;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--mailto") == 0 && i + 1 < argc) {
            aerion_open_mailto(app, argv[++i], NULL);
        } else if (strcmp(argv[i], "--mailto-file") == 0 && i + 1 < argc) {
            FILE *f = fopen(argv[++i], "r");
            if (f) {
                char uri[256] = "", body[1024] = "", line[256];
                bool in_body = false;
                while (fgets(line, sizeof(line), f)) {
                    if (in_body) {
                        size_t bl = strlen(body);
                        if (bl + 2 < sizeof(body)) snprintf(body + bl, sizeof(body) - bl, "%s", line);
                    } else {
                        aerion_str_trim(line);
                        if (strncmp(line, "URI=", 4) == 0) snprintf(uri, sizeof(uri), "%s", line + 4);
                        else if (strcmp(line, "BODY:") == 0) in_body = true;
                    }
                }
                fclose(f);
                if (uri[0]) aerion_open_mailto(app, uri, body);
            }
        } else if (strcmp(argv[i], "--rexx") == 0 && i + 1 < argc) {
            char rres[512]; rres[0] = '\0';
            int rc = aerion_handle_arexx(app, argv[++i], rres, sizeof(rres));
            printf("[AERION-REXX] RC=%d RES=%s\n", rc, rres);
            fflush(stdout);
        } else if (strcmp(argv[i], "--tab") == 0 && i + 1 < argc) {
            aerion_switch_tab(app, atoi(argv[++i]));
        } else if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc) {
            const char *th = argv[++i];
            if (strcasecmp(th, "light") == 0) aerion_set_theme(app, THEME_LIGHT);
            else if (strcasecmp(th, "amiga") == 0) aerion_set_theme(app, THEME_AMIGA);
            else aerion_set_theme(app, THEME_DARK);
        } else if (strcmp(argv[i], "--ribbon") == 0 && i + 1 < argc) {
            app->ribbon_mode = (strcasecmp(argv[++i], "ribbon") == 0) ? 0 : 1;
            app->needs_ribbon_rebuild = true;
        } else if (strcmp(argv[i], "--open-menu") == 0 && i + 1 < argc) {
            open_menu = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) {
            hold_ms = atoi(argv[++i]);
        } else if (strncasecmp(argv[i], "mailto:", 7) == 0) {
            aerion_open_mailto(app, argv[i], NULL);
        }
    }

    if (app->needs_ribbon_rebuild) {
        app->needs_ribbon_rebuild = false;
        attach_ribbon(app);
    }
    /* Drain initial chrome resize events so first frame fits exact GZZWidth x GZZHeight */
    {
        amiga_wb_event_t rev;
        while (amiga_wb_win_poll_event(app->wb_win, &rev, 0) > 0) {
            if (rev.type == AMIGA_WB_EV_RESIZE && rev.w >= 320 && rev.h >= 200) {
                if ((int)rev.w != app->win_w || (int)rev.h != app->win_h) {
                    uint32_t *nfb = (uint32_t *)calloc((size_t)rev.w * (size_t)rev.h, 4U);
                    if (nfb) {
                        free(app->fb);
                        app->fb = nfb;
                        app->win_w = (int)rev.w;
                        app->win_h = (int)rev.h;
                    }
                }
            }
        }
    }
    aerion_render(app);
    if (open_menu >= 0) {
        (void)amiga_wb_win_chrome(app->wb_win, 6, NULL, (unsigned long)open_menu);
    }
    printf("[AERION-READY] port=%s msgs=%d contacts=%d view=%d tab=%d\n",
           app->rexx_port[0] ? app->rexx_port : "none",
           app->msg_count, app->contact_count, app->view_mode, app->active_tab);
    fflush(stdout);

    int elapsed_ms = 0;
    while (app->running) {
        if (app->needs_ribbon_rebuild) {
            app->needs_ribbon_rebuild = false;
            attach_ribbon(app);
            amiga_wb_event_t rev;
            while (amiga_wb_win_poll_event(app->wb_win, &rev, 0) > 0) {
                if (rev.type == AMIGA_WB_EV_RESIZE && rev.w >= 320 && rev.h >= 200) {
                    if ((int)rev.w != app->win_w || (int)rev.h != app->win_h) {
                        uint32_t *nfb = (uint32_t *)calloc((size_t)rev.w * (size_t)rev.h, 4U);
                        if (nfb) {
                            free(app->fb);
                            app->fb = nfb;
                            app->win_w = (int)rev.w;
                            app->win_h = (int)rev.h;
                            app->dirty = true;
                        }
                    }
                }
            }
        }
        if (app->dirty) aerion_render(app);

        /* Poll ARexx port */
        if (app->rexx_handle >= 0) {
            char rcmd[512];
            int mid = amiga_rexx_port_poll(app->rexx_handle, rcmd, sizeof(rcmd));
            if (mid > 0) {
                char rres[512];
                rres[0] = '\0';
                int rc = aerion_handle_arexx(app, rcmd, rres, sizeof(rres));
                (void)amiga_rexx_port_reply(app->rexx_handle, mid, rc, rres);
            }
        }

        /* Periodically poll MAILTO: queue */
        if (++app->mailto_poll_tick >= 12) {
            app->mailto_poll_tick = 0;
            (void)aerion_poll_mailto_queue(app);
        }

        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(app->wb_win, &ev, 30) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                app->running = false;
            } else if (ev.type == AMIGA_WB_EV_RESIZE && ev.w >= 320 && ev.h >= 200) {
                if ((int)ev.w != app->win_w || (int)ev.h != app->win_h) {
                    uint32_t *nfb = (uint32_t *)calloc((size_t)ev.w * (size_t)ev.h, 4U);
                    if (nfb) {
                        free(app->fb);
                        app->fb = nfb;
                        app->win_w = (int)ev.w;
                        app->win_h = (int)ev.h;
                        app->dirty = true;
                    }
                }
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                handle_mouse_down(app, ev.x, ev.y);
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                handle_key(app, ev.code);
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                handle_menu_pick(app, ev.code);
            } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                if (ev.code >= TAB_MAIL && ev.code <= TAB_VIEW) aerion_switch_tab(app, (int)ev.code);
                else exec_action(app, (int)ev.code);
            }
        } else {
            elapsed_ms += 30;
            if (hold_ms > 0 && elapsed_ms >= hold_ms) {
                app->running = false;
            }
        }
    }

    if (app->rexx_handle >= 0) amiga_rexx_port_close(app->rexx_handle);
    aerion_dt_free_all(app);
    amiga_wb_win_close(app->wb_win);
    if (app->fb) free(app->fb);
    aerion_net_shutdown();
    free(app);
    return 0;
}
