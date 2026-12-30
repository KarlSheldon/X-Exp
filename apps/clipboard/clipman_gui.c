/* AmI x64 Enhanced System-Wide Clipboard Manager v47.2 (/usr/bin/clipman)
 * Features:
 *   - 64-entry history ring across 16 units (CLIP:0..15), search & category filters
 *   - Native Workbench window-attached menus + ribbon.library tabbed toolbar
 *   - Inline Amiga DataTypes image preview (PNG/ILBM/JPEG) + Hex/ASCII inspector
 *   - Text transforms, pinning, multi-unit 4x4 grid, paste injection, ARexx CLIPMAN.1
 */
#include "clip_shared.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TAB_CLIPS       1
#define TAB_UNITS       2
#define TAB_TRANSFORM   3
#define TAB_TOOLS       4

#define VIEW_HISTORY    0
#define VIEW_UNITS      1

#define CAT_ALL         0
#define CAT_PINNED      1
#define CAT_TEXT        2
#define CAT_HTML        3
#define CAT_IMAGE       4
#define CAT_AUDIO       5
#define CAT_PDF         6
#define CAT_FILES       7
#define CAT_BINARY      8
#define CAT_COUNT       9

#define INSP_PREVIEW    0
#define INSP_HEX        1
#define INSP_META       2

/* Ribbon item IDs */
#define ID_ACTIVATE     101
#define ID_INJECT       102
#define ID_PIN          103
#define ID_DELETE       104
#define ID_CLEAR_HIST   105
#define ID_REFRESH      106
#define ID_SEARCH       107
#define ID_HEX_TOGGLE   108
#define ID_UNIT_VIEW    109
#define ID_UNIT_CLEAR   110
#define ID_UNIT_COPY0   111
#define ID_TF_UPPER     120
#define ID_TF_LOWER     121
#define ID_TF_TITLE     122
#define ID_TF_TRIM      123
#define ID_TF_ONELINE   124
#define ID_TF_WRAP_FTXT 125
#define ID_TF_UNWRAP    126
#define ID_OPEN_PREFS   130
#define ID_THEME_CYCLE  131
#define ID_PAUSE        132
#define ID_SAVE_DISK    133
#define ID_ABOUT        134

#define MAX_PREVIEW_BYTES  65536U

typedef struct clipman_app {
    int  wb_win;
    int  rexx_handle;
    char rexx_port[40];
    int  win_w, win_h;
    uint32_t *fb;
    int  running;
    int  dirty;

    int  theme;
    int  active_tab;
    int  view_mode;
    int  insp_mode;
    int  cat;
    int  active_unit;

    amiga_clip_prefs_t      prefs;
    amiga_clip_info_t       units[AMIGA_CLIP_MAX_UNITS];
    amiga_clip_hist_entry_t hist[AMIGA_CLIP_HIST_MAX];
    int  hist_cnt;
    int  filt[AMIGA_CLIP_HIST_MAX];
    int  filt_cnt;
    int  sel_filt;
    int  scroll_y;

    char search[64];
    int  search_focus;
    char status[160];

    /* Selected item payload & DataType preview */
    uint32_t loaded_id;
    int      loaded_unit_mode;
    uint8_t *payload;
    uint32_t payload_len;
    uint32_t payload_fmt;
    char     payload_mime[32];
    uint32_t *dt_argb;
    int      dt_w, dt_h;
    char     dt_desc[96];
} clipman_app_t;

static const char *const g_cat_names[CAT_COUNT] = {
    "All Clips", "Pinned", "Text / FTXT", "HTML / Code",
    "Images", "Audio", "Docs / PDF", "Files / Paths", "Binary"
};

static int str_icontains(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return 1;
    if (!hay) return 0;
    size_t nl = strlen(needle);
    for (size_t i = 0; hay[i]; i++) {
        size_t j = 0;
        while (j < nl && hay[i + j] &&
               tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) j++;
        if (j == nl) return 1;
    }
    return 0;
}

static void clipman_status(clipman_app_t *a, const char *msg) {
    snprintf(a->status, sizeof(a->status), "%s", msg ? msg : "");
    a->dirty = 1;
}

static int cat_matches(int cat, const amiga_clip_hist_entry_t *e) {
    switch (cat) {
        case CAT_ALL:    return 1;
        case CAT_PINNED: return (e->flags & AMIGA_CLIPF_PINNED) != 0U;
        case CAT_TEXT:   return e->format == AMIGA_CLIP_FMT_TEXT || e->format == AMIGA_CLIP_FMT_FTXT;
        case CAT_HTML:   return e->format == AMIGA_CLIP_FMT_HTML;
        case CAT_IMAGE:  return e->format == AMIGA_CLIP_FMT_ILBM || e->format == AMIGA_CLIP_FMT_PNG || e->format == AMIGA_CLIP_FMT_JPEG;
        case CAT_AUDIO:  return e->format == AMIGA_CLIP_FMT_AUDIO;
        case CAT_PDF:    return e->format == AMIGA_CLIP_FMT_PDF;
        case CAT_FILES:  return e->format == AMIGA_CLIP_FMT_FILES;
        case CAT_BINARY: return e->format == AMIGA_CLIP_FMT_BINARY;
        default:         return 1;
    }
}

static void clipman_apply_filter(clipman_app_t *a) {
    a->filt_cnt = 0;
    for (int i = 0; i < a->hist_cnt; i++) {
        const amiga_clip_hist_entry_t *e = &a->hist[i];
        if (!cat_matches(a->cat, e)) continue;
        if (a->search[0]) {
            if (!str_icontains(e->preview, a->search) &&
                !str_icontains(e->source_app, a->search) &&
                !str_icontains(e->mime, a->search) &&
                !str_icontains(clip_fmt_label(e->format), a->search)) continue;
        }
        a->filt[a->filt_cnt++] = i;
    }
    if (a->sel_filt >= a->filt_cnt) a->sel_filt = (a->filt_cnt > 0) ? a->filt_cnt - 1 : 0;
    if (a->sel_filt < 0) a->sel_filt = 0;
}

static void clipman_free_preview(clipman_app_t *a) {
    if (a->payload) { free(a->payload); a->payload = NULL; }
    if (a->dt_argb) { free(a->dt_argb); a->dt_argb = NULL; }
    a->payload_len = 0;
    a->dt_w = a->dt_h = 0;
    a->dt_desc[0] = '\0';
}

static void clipman_decode_dt_preview(clipman_app_t *a) {
    if (a->dt_argb) { free(a->dt_argb); a->dt_argb = NULL; }
    a->dt_w = a->dt_h = 0;
    a->dt_desc[0] = '\0';
    if (!a->payload || a->payload_len == 0) return;

    int is_img = (a->payload_fmt == AMIGA_CLIP_FMT_PNG ||
                  a->payload_fmt == AMIGA_CLIP_FMT_ILBM ||
                  a->payload_fmt == AMIGA_CLIP_FMT_JPEG);
    if (!is_img) return;

    const char *ext = "bin";
    if (a->payload_fmt == AMIGA_CLIP_FMT_PNG) ext = "png";
    else if (a->payload_fmt == AMIGA_CLIP_FMT_ILBM) ext = "iff";
    else if (a->payload_fmt == AMIGA_CLIP_FMT_JPEG) ext = "jpg";

    char path[64];
    snprintf(path, sizeof(path), "/tmp/clip_prev.%s", ext);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(a->payload, 1, a->payload_len, f);
    fclose(f);

    const size_t max_px = 320U * 240U;
    uint32_t *raw = (uint32_t *)malloc(max_px * 4U);
    if (!raw) return;
    amiga_dt_info_t info;
    memset(&info, 0, sizeof(info));
    int rc = amiga_dt_decode_argb(path, &info, raw, (unsigned long)(max_px * 4U));
    if (rc == 0 && info.w > 0 && info.h > 0) {
        a->dt_argb = raw;
        a->dt_w = (int)info.w;
        a->dt_h = (int)info.h;
        snprintf(a->dt_desc, sizeof(a->dt_desc), "DataType: %s %ux%u (%u B)",
                 info.base_name[0] ? info.base_name : clip_fmt_label(a->payload_fmt),
                 (unsigned)info.w, (unsigned)info.h, (unsigned)a->payload_len);
    } else {
        free(raw);
        snprintf(a->dt_desc, sizeof(a->dt_desc), "%s (%u B) — DataType probe fallback",
                 clip_fmt_label(a->payload_fmt), (unsigned)a->payload_len);
    }
}

static void clipman_load_selected(clipman_app_t *a, int force) {
    if (a->view_mode == VIEW_UNITS) {
        if (!force && a->loaded_unit_mode && a->loaded_id == (uint32_t)a->active_unit) return;
        clipman_free_preview(a);
        a->loaded_unit_mode = 1;
        a->loaded_id = (uint32_t)a->active_unit;
        const amiga_clip_info_t *ui = &a->units[a->active_unit];
        if (ui->len == 0) return;
        uint32_t cap = ui->len < MAX_PREVIEW_BYTES ? ui->len : MAX_PREVIEW_BYTES;
        uint8_t *buf = (uint8_t *)malloc(cap + 1U);
        if (!buf) return;
        int got = amiga_clip_read_ex(a->active_unit, 0UL, buf, cap, 0UL, NULL);
        if (got > 0) {
            buf[got] = '\0';
            a->payload = buf;
            a->payload_len = (uint32_t)got;
            a->payload_fmt = ui->format;
            snprintf(a->payload_mime, sizeof(a->payload_mime), "%s", ui->mime);
            clipman_decode_dt_preview(a);
        } else {
            free(buf);
        }
        return;
    }

    if (a->filt_cnt <= 0 || a->sel_filt < 0 || a->sel_filt >= a->filt_cnt) {
        clipman_free_preview(a);
        a->loaded_id = 0;
        return;
    }
    const amiga_clip_hist_entry_t *e = &a->hist[a->filt[a->sel_filt]];
    if (!force && !a->loaded_unit_mode && a->loaded_id == e->entry_id) return;
    clipman_free_preview(a);
    a->loaded_unit_mode = 0;
    a->loaded_id = e->entry_id;
    uint32_t cap = e->len < MAX_PREVIEW_BYTES ? e->len : MAX_PREVIEW_BYTES;
    if (cap == 0) return;
    uint8_t *buf = (uint8_t *)malloc(cap + 1U);
    if (!buf) return;
    int got = amiga_clip_hist_read_data(e->entry_id, buf, cap);
    if (got > 0) {
        buf[got] = '\0';
        a->payload = buf;
        a->payload_len = (uint32_t)got;
        a->payload_fmt = e->format;
        snprintf(a->payload_mime, sizeof(a->payload_mime), "%s", e->mime);
        clipman_decode_dt_preview(a);
    } else {
        free(buf);
    }
}

static void clipman_refresh(clipman_app_t *a) {
    (void)amiga_clip_get_prefs(&a->prefs);
    for (int u = 0; u < AMIGA_CLIP_MAX_UNITS; u++) {
        (void)amiga_clip_get_info(u, &a->units[u]);
    }
    int cnt = amiga_clip_hist_count();
    if (cnt < 0) cnt = 0;
    if (cnt > AMIGA_CLIP_HIST_MAX) cnt = AMIGA_CLIP_HIST_MAX;
    a->hist_cnt = 0;
    for (int i = 0; i < cnt; i++) {
        if (amiga_clip_hist_get_meta(i, &a->hist[a->hist_cnt]) == 0) a->hist_cnt++;
    }
    clipman_apply_filter(a);
    clipman_load_selected(a, 1);
    a->dirty = 1;
}

static void clipman_transform(clipman_app_t *a, const char *mode) {
    uint8_t tmp[4096];
    int n = amiga_clip_read_ex(a->active_unit, 0UL, tmp, sizeof(tmp) - 1U,
                               strcmp(mode, "UNWRAP") == 0 ? AMIGA_CLIPF_UNWRAP_FTXT : 0UL, NULL);
    if (n <= 0) { clipman_status(a, "Active unit is empty"); return; }
    tmp[n] = '\0';
    char out[4096];
    int oi = 0;
    if (strcmp(mode, "UPPER") == 0) {
        for (int i = 0; i < n && oi + 1 < (int)sizeof(out); i++) out[oi++] = (char)toupper((unsigned char)tmp[i]);
    } else if (strcmp(mode, "LOWER") == 0) {
        for (int i = 0; i < n && oi + 1 < (int)sizeof(out); i++) out[oi++] = (char)tolower((unsigned char)tmp[i]);
    } else if (strcmp(mode, "TITLE") == 0) {
        int bow = 1;
        for (int i = 0; i < n && oi + 1 < (int)sizeof(out); i++) {
            unsigned char c = tmp[i];
            if (isalpha(c)) { out[oi++] = (char)(bow ? toupper(c) : tolower(c)); bow = 0; }
            else { out[oi++] = (char)c; bow = (c == ' ' || c == '\t' || c == '\n' || c == '-'); }
        }
    } else if (strcmp(mode, "TRIM") == 0) {
        int s = 0, e = n - 1;
        while (s < n && isspace(tmp[s])) s++;
        while (e >= s && isspace(tmp[e])) e--;
        for (int i = s; i <= e && oi + 1 < (int)sizeof(out); i++) out[oi++] = (char)tmp[i];
    } else if (strcmp(mode, "ONELINE") == 0) {
        for (int i = 0; i < n && oi + 1 < (int)sizeof(out); i++) {
            out[oi++] = (tmp[i] == '\r' || tmp[i] == '\n') ? ' ' : (char)tmp[i];
        }
    } else if (strcmp(mode, "WRAP_FTXT") == 0) {
        (void)amiga_clip_write_ex(a->active_unit, tmp, (unsigned long)n, AMIGA_CLIPF_WRAP_FTXT, "ClipManager");
        clipman_refresh(a);
        clipman_status(a, "Wrapped active unit as EA IFF-85 FORM FTXT");
        return;
    } else {
        memcpy(out, tmp, (size_t)n);
        oi = n;
    }
    out[oi] = '\0';
    (void)amiga_clip_write_ex(a->active_unit, out, (unsigned long)oi, 0UL, "ClipManager");
    clipman_refresh(a);
    char msg[96];
    snprintf(msg, sizeof(msg), "Transform %s applied (%d bytes -> CLIP:%d)", mode, oi, a->active_unit);
    clipman_status(a, msg);
}

static void attach_menus(clipman_app_t *a) {
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.menu_count = 6;
    strcpy(ms.menu_titles[0], "File");
    strcpy(ms.menu_titles[1], "Edit");
    strcpy(ms.menu_titles[2], "Clips");
    strcpy(ms.menu_titles[3], "Units");
    strcpy(ms.menu_titles[4], "View");
    strcpy(ms.menu_titles[5], "Help");

    int n = 0;
    #define MI(m, fl, sc, lb) do { \
        ms.items[n].menu_idx = (m); ms.items[n].flags = (fl); \
        ms.items[n].shortcut = (sc); snprintf(ms.items[n].label, 40, "%s", (lb)); n++; \
    } while (0)
    /* File (0) */
    MI(0, 0, 'S', "Save History to Disk");
    MI(0, 0, 'R', "Refresh");
    MI(0, 1, 0,   "");
    MI(0, 0, 'P', "Clipboard Preferences...");
    MI(0, 0, 0,   "Print...");
    MI(0, 1, 0,   "");
    MI(0, 0, 'Q', "Quit");
    /* Edit (1) */
    MI(1, 0, 'F', "Search History");
    MI(1, 0, 'V', "Type / Paste Active");
    MI(1, 1, 0,   "");
    MI(1, 0, 'U', "Transform: UPPERCASE");
    MI(1, 0, 'L', "Transform: lowercase");
    MI(1, 0, 'T', "Transform: Trim Whitespace");
    MI(1, 1, 0,   "");
    MI(1, 0, 'X', "Cut Entry");
    MI(1, 0, 'C', "Copy Entry");
    /* Clips (2) */
    MI(2, 0, 'A', "Activate to CLIP:0");
    MI(2, 0, 'I', "Toggle Pin");
    MI(2, 0, 'D', "Delete Entry");
    MI(2, 1, 0,   "");
    MI(2, 0, 0,   "Clear Unpinned History");
    MI(2, 0, 0,   "Pause / Resume Capture");
    /* Units (3) */
    MI(3, 0, '0', "Select CLIP:0 (Default)");
    MI(3, 0, '1', "Select CLIP:1");
    MI(3, 0, '2', "Select CLIP:2");
    MI(3, 0, '3', "Select CLIP:3");
    MI(3, 1, 0,   "");
    MI(3, 0, 0,   "Clear Active Unit");
    MI(3, 0, 0,   "Clear All 16 Units");
    /* View (4) */
    MI(4, 0, 'H', "History List View");
    MI(4, 0, 'G', "16-Unit Grid View");
    MI(4, 1, 0,   "");
    MI(4, 0, 'X', "Inspector: Hex Dump");
    MI(4, 0, 'M', "Inspector: Metadata");
    MI(4, 1, 0,   "");
    MI(4, 0, 0,   "Cycle Theme (Dark/Light/Amiga)");
    /* Help (5) */
    MI(5, 0, '?', "About ClipManager");
    #undef MI
    ms.item_count = (uint32_t)n;
    (void)amiga_wb_win_chrome(a->wb_win, 0, &ms, 1);
}

static void attach_ribbon(clipman_app_t *a) {
    amiga_wb_ribbon_spec_t *rb = (amiga_wb_ribbon_spec_t *)calloc(1, sizeof(*rb));
    if (!rb) return;
    rb->dock_edge = 0; /* TOP */
    rb->mode = 1; /* RBM_TABBED */
    rb->display_style = 1; /* ICON_TEXT_RIGHT */
    rb->accent_argb = 0xFF4F8FF7U;
    rb->flags = 0U;

    int t = 0;
    #define RT(tid, lbl, tip) do { \
        rb->tabs[t].tab_id = (tid); rb->tabs[t].flags = 0; \
        snprintf(rb->tabs[t].label, 24, "%s", (lbl)); \
        snprintf(rb->tabs[t].tooltip, 48, "%s", (tip)); t++; \
    } while (0)
    RT(TAB_CLIPS,     "Clips",      "History ring & quick actions");
    RT(TAB_UNITS,     "Units 0-15", "Inspect all 16 clipboard units");
    RT(TAB_TRANSFORM, "Transform",  "Text & IFF FTXT conversions");
    RT(TAB_TOOLS,     "Tools",      "Prefs, capture & themes");
    #undef RT
    rb->tab_count = (uint32_t)t;

    int g = 0;
    #define RG(tid, gid, lbl) do { \
        rb->groups[g].tab_id = (tid); rb->groups[g].group_id = (gid); \
        snprintf(rb->groups[g].label, 24, "%s", (lbl)); g++; \
    } while (0)
    RG(TAB_CLIPS,     1, "Clip");
    RG(TAB_CLIPS,     2, "Inspect");
    RG(TAB_UNITS,     1, "Units");
    RG(TAB_TRANSFORM, 1, "Case");
    RG(TAB_TRANSFORM, 2, "Format");
    RG(TAB_TOOLS,     1, "System");
    #undef RG
    rb->group_count = (uint32_t)g;

    int it = 0;
    #define RI(tid, gid, iid, icon, lbl, tip) do { \
        rb->items[it].tab_id = (tid); rb->items[it].group_id = (gid); \
        rb->items[it].item_id = (iid); rb->items[it].menu_code = 0xFFFFU; \
        rb->items[it].layout = 0 /* RBL_LARGE */; rb->items[it].gfx_type = 1 /* RBG_BUILTIN */; \
        rb->items[it].gfx_ptr = (icon); \
        snprintf(rb->items[it].label, 24, "%s", (lbl)); \
        snprintf(rb->items[it].tooltip, 48, "%s", (tip)); it++; \
    } while (0)
    RI(TAB_CLIPS, 1, ID_ACTIVATE,   CLIP_RBI_COPY,   "Activate", "Copy entry to CLIP:0");
    RI(TAB_CLIPS, 1, ID_INJECT,     CLIP_RBI_PASTE,  "Paste",    "Type/inject into active window");
    RI(TAB_CLIPS, 1, ID_PIN,        CLIP_RBI_INFO,   "Pin",      "Toggle pin protection");
    RI(TAB_CLIPS, 1, ID_DELETE,     CLIP_RBI_CLOSE,  "Delete",   "Delete selected clip");
    RI(TAB_CLIPS, 2, ID_SEARCH,     CLIP_RBI_SEARCH, "Search",   "Focus search box");
    RI(TAB_CLIPS, 2, ID_HEX_TOGGLE, CLIP_RBI_CHART,  "Hex/View", "Cycle Preview / Hex / Meta");
    RI(TAB_CLIPS, 2, ID_REFRESH,    CLIP_RBI_RUN,    "Refresh",  "Refresh from kernel");

    RI(TAB_UNITS, 1, ID_UNIT_VIEW,  CLIP_RBI_FOLDER, "4x4 Grid", "Show all 16 units");
    RI(TAB_UNITS, 1, ID_UNIT_COPY0, CLIP_RBI_COPY,   "To Unit0", "Copy active unit to CLIP:0");
    RI(TAB_UNITS, 1, ID_UNIT_CLEAR, CLIP_RBI_CLOSE,  "Clr Unit", "Clear selected unit");
    RI(TAB_UNITS, 1, ID_REFRESH,    CLIP_RBI_RUN,    "Refresh",  "Refresh units");

    RI(TAB_TRANSFORM, 1, ID_TF_UPPER,     CLIP_RBI_BOLD,      "UPPER",   "Convert text to uppercase");
    RI(TAB_TRANSFORM, 1, ID_TF_LOWER,     CLIP_RBI_ITALIC,    "lower",   "Convert text to lowercase");
    RI(TAB_TRANSFORM, 1, ID_TF_TITLE,     CLIP_RBI_HIGHLIGHT, "Title",   "Convert text to Title Case");
    RI(TAB_TRANSFORM, 2, ID_TF_TRIM,      CLIP_RBI_RULER,     "Trim",    "Trim leading/trailing space");
    RI(TAB_TRANSFORM, 2, ID_TF_ONELINE,   CLIP_RBI_RIGHT,     "1-Line",  "Flatten newlines to spaces");
    RI(TAB_TRANSFORM, 2, ID_TF_WRAP_FTXT, CLIP_RBI_SAVE,      "->FTXT",  "Wrap as EA IFF-85 FTXT");
    RI(TAB_TRANSFORM, 2, ID_TF_UNWRAP,    CLIP_RBI_OPEN,      "Unwrap",  "Unwrap IFF FTXT to text");

    RI(TAB_TOOLS, 1, ID_OPEN_PREFS,  CLIP_RBI_PREFS, "Prefs",   "Open Clipboard Preferences");
    RI(TAB_TOOLS, 1, ID_PAUSE,       CLIP_RBI_UNDO,  "Pause",   "Pause/Resume history capture");
    RI(TAB_TOOLS, 1, ID_SAVE_DISK,   CLIP_RBI_SAVE,  "Save",    "Save history to ENVARC:");
    RI(TAB_TOOLS, 1, ID_THEME_CYCLE, CLIP_RBI_RULER, "Theme",   "Cycle Dark/Light/Amiga theme");
    RI(TAB_TOOLS, 1, ID_CLEAR_HIST,  CLIP_RBI_CLOSE, "ClrAll",  "Clear unpinned history");
    RI(TAB_TOOLS, 1, ID_ABOUT,       CLIP_RBI_HELP,  "About",   "About ClipManager");
    #undef RI
    rb->item_count = (uint32_t)it;

    (void)amiga_wb_win_chrome(a->wb_win, AMIGA_WB_CHROME_SET_RIBBON, rb, 0);
    (void)amiga_wb_win_chrome(a->wb_win, AMIGA_WB_CHROME_RIBBON_TAB, (void *)0, (unsigned long)a->active_tab);
    free(rb);
}

static void exec_action(clipman_app_t *a, int id) {
    switch (id) {
        case ID_ACTIVATE:
            if (a->view_mode == VIEW_HISTORY && a->sel_filt < a->filt_cnt) {
                uint32_t eid = a->hist[a->filt[a->sel_filt]].entry_id;
                (void)amiga_clip_hist_activate(eid, 0);
                clipman_refresh(a);
                clipman_status(a, "Activated selected entry onto CLIP:0");
            }
            break;
        case ID_INJECT: {
            if (a->payload && a->payload_len > 0) {
                unsigned long n = a->payload_len > 1024U ? 1024U : a->payload_len;
                (void)amiga_clip_inject_text((const char *)a->payload, n);
                clipman_status(a, "Injected clip text into active window");
            }
            break;
        }
        case ID_PIN:
            if (a->view_mode == VIEW_HISTORY && a->sel_filt < a->filt_cnt) {
                amiga_clip_hist_entry_t *e = &a->hist[a->filt[a->sel_filt]];
                int np = (e->flags & AMIGA_CLIPF_PINNED) ? 0 : 1;
                (void)amiga_clip_hist_set_pin(e->entry_id, np);
                clipman_refresh(a);
                clipman_status(a, np ? "Entry pinned" : "Entry unpinned");
            }
            break;
        case ID_DELETE:
            if (a->view_mode == VIEW_HISTORY && a->sel_filt < a->filt_cnt) {
                uint32_t eid = a->hist[a->filt[a->sel_filt]].entry_id;
                (void)amiga_clip_hist_delete((int32_t)eid);
                clipman_refresh(a);
                clipman_status(a, "Deleted history entry");
            }
            break;
        case ID_CLEAR_HIST:
            (void)amiga_clip_hist_delete(-1);
            clipman_refresh(a);
            clipman_status(a, "Cleared all unpinned history entries");
            break;
        case ID_REFRESH:
            clipman_refresh(a);
            clipman_status(a, "Refreshed clipboard state from kernel");
            break;
        case ID_SEARCH:
            a->search_focus = 1;
            a->dirty = 1;
            break;
        case ID_HEX_TOGGLE:
            a->insp_mode = (a->insp_mode + 1) % 3;
            a->dirty = 1;
            break;
        case ID_UNIT_VIEW:
            a->view_mode = VIEW_UNITS;
            clipman_load_selected(a, 1);
            a->dirty = 1;
            break;
        case ID_UNIT_CLEAR:
            (void)amiga_clip_clear(a->active_unit);
            clipman_refresh(a);
            clipman_status(a, "Cleared active clipboard unit");
            break;
        case ID_UNIT_COPY0:
            if (a->active_unit != 0 && a->payload && a->payload_len > 0) {
                (void)amiga_clip_write_ex(0, a->payload, a->payload_len, 0UL, "ClipManager");
                clipman_refresh(a);
                clipman_status(a, "Copied active unit to CLIP:0");
            }
            break;
        case ID_TF_UPPER:     clipman_transform(a, "UPPER"); break;
        case ID_TF_LOWER:     clipman_transform(a, "LOWER"); break;
        case ID_TF_TITLE:     clipman_transform(a, "TITLE"); break;
        case ID_TF_TRIM:      clipman_transform(a, "TRIM"); break;
        case ID_TF_ONELINE:   clipman_transform(a, "ONELINE"); break;
        case ID_TF_WRAP_FTXT: clipman_transform(a, "WRAP_FTXT"); break;
        case ID_TF_UNWRAP:    clipman_transform(a, "UNWRAP"); break;
        case ID_OPEN_PREFS:
            if (fork() == 0) { execl("/usr/bin/clipprefs", "clipprefs", (char *)NULL); _exit(127); }
            clipman_status(a, "Launched Clipboard Preferences");
            break;
        case ID_PAUSE:
            a->prefs.paused = a->prefs.paused ? 0U : 1U;
            (void)amiga_clip_set_prefs(&a->prefs, 0);
            clipman_status(a, a->prefs.paused ? "History capture PAUSED" : "History capture RESUMED");
            break;
        case ID_SAVE_DISK:
            (void)amiga_clip_sync_disk(1);
            clipman_status(a, "Saved clipboard history to ENVARC:Clipboard/history.bin");
            break;
        case ID_THEME_CYCLE:
            a->theme = (a->theme + 1) % 3;
            a->prefs.theme = (uint32_t)a->theme;
            clipman_status(a, a->theme == 0 ? "Theme: Dark" : (a->theme == 1 ? "Theme: Light" : "Theme: AmigaOS 3.2"));
            break;
        case ID_ABOUT:
            clipman_status(a, "AmI x64 ClipManager v47.2 | 16 Units | 64 History | IFF FTXT + DataTypes | ARexx CLIPMAN.1");
            break;
        default: break;
    }
}

static void render_ui(clipman_app_t *a) {
    if (!a->fb || a->win_w <= 0 || a->win_h <= 0) return;
    clip_palette_t pal = clip_get_palette(a->theme);
    int W = a->win_w, H = a->win_h;
    uint32_t *fb = a->fb;

    clip_fb_rect(fb, W, H, 0, 0, W, H, pal.bg);

    int status_h = 24;
    int body_h = H - status_h;

    if (a->view_mode == VIEW_UNITS) {
        /* 4x4 grid of all 16 clipboard units (CLIP:0..15) */
        clip_fb_rect(fb, W, H, 0, 0, W, 30, pal.panel_alt);
        clip_fb_text(fb, W, H, 12, 7, "All 16 System Clipboard Units (CLIP:0 .. CLIP:15)  |  Click unit to inspect", pal.text, 0);
        clip_fb_rect(fb, W, H, 0, 30, W, 1, pal.border);

        int pad = 10;
        int gw = (W - pad * 5) / 4;
        int gh = (body_h - 40 - pad * 5) / 4;
        if (gh < 56) gh = 56;
        for (int u = 0; u < AMIGA_CLIP_MAX_UNITS; u++) {
            int col = u % 4, row = u / 4;
            int x = pad + col * (gw + pad);
            int y = 40 + row * (gh + pad);
            const amiga_clip_info_t *ui = &a->units[u];
            int sel = (u == a->active_unit);
            clip_fb_bevel(fb, W, H, x, y, gw, gh,
                          sel ? pal.accent_bg : pal.card,
                          sel ? pal.accent : pal.border_hi,
                          pal.btn_sh);
            char hdr[32];
            snprintf(hdr, sizeof(hdr), "CLIP:%d", u);
            clip_fb_text(fb, W, H, x + 8, y + 6, hdr, sel ? pal.text_inv : pal.text, 10);
            clip_fb_badge(fb, W, H, x + gw - (int)strlen(clip_fmt_label(ui->format)) * 8 - 14, y + 5,
                          clip_fmt_label(ui->format), clip_fmt_color(ui->format), 0xFFFFFFFFU);
            if (ui->len > 0) {
                char sz[32];
                clip_fmt_bytes(ui->len, sz, sizeof(sz));
                char meta[64];
                snprintf(meta, sizeof(meta), "%s | %s", sz, ui->source_app[0] ? ui->source_app : "System");
                clip_fb_text(fb, W, H, x + 8, y + 26, meta, pal.text_dim, (gw - 16) / 8);
                clip_fb_text(fb, W, H, x + 8, y + 46, ui->preview[0] ? ui->preview : "(binary data)",
                             pal.text, (gw - 16) / 8);
            } else {
                clip_fb_text(fb, W, H, x + 8, y + 32, "(empty)", pal.text_dim, (gw - 16) / 8);
            }
        }
    } else {
        /* 3-pane History View: Sidebar | History List | Inspector */
        int side_w = 148;
        int list_w = (W - side_w) * 48 / 100;
        if (list_w < 260) list_w = 260;
        int insp_x = side_w + list_w + 1;
        int insp_w = W - insp_x;

        /* Left Sidebar: Categories */
        clip_fb_rect(fb, W, H, 0, 0, side_w, body_h, pal.panel);
        clip_fb_rect(fb, W, H, side_w, 0, 1, body_h, pal.border);
        clip_fb_text(fb, W, H, 10, 8, "CATEGORIES", pal.text_dim, 16);
        for (int c = 0; c < CAT_COUNT; c++) {
            int cy = 30 + c * 26;
            if (c == a->cat) {
                clip_fb_rect(fb, W, H, 6, cy, side_w - 12, 23, pal.accent_bg);
                clip_fb_frame(fb, W, H, 6, cy, side_w - 12, 23, pal.accent);
            }
            clip_fb_text(fb, W, H, 14, cy + 4, g_cat_names[c], c == a->cat ? pal.text_inv : pal.text, 16);
        }
        int uy = 30 + CAT_COUNT * 26 + 18;
        clip_fb_rect(fb, W, H, 8, uy - 8, side_w - 16, 1, pal.border);
        char uinfo[48];
        snprintf(uinfo, sizeof(uinfo), "Active: CLIP:%d", a->active_unit);
        clip_fb_text(fb, W, H, 10, uy, uinfo, pal.text, 16);
        snprintf(uinfo, sizeof(uinfo), "Entries: %d/%u", a->hist_cnt, (unsigned)a->prefs.max_history);
        clip_fb_text(fb, W, H, 10, uy + 18, uinfo, pal.text_dim, 16);
        clip_fb_text(fb, W, H, 10, uy + 36, a->prefs.paused ? "Status: PAUSED" : "Status: ACTIVE",
                     a->prefs.paused ? pal.warn : pal.good, 16);

        /* Center Pane: Search bar + History rows */
        clip_fb_rect(fb, W, H, side_w + 1, 0, list_w, body_h, pal.bg);
        clip_fb_rect(fb, W, H, side_w + list_w, 0, 1, body_h, pal.border);

        int sb_x = side_w + 8, sb_y = 6, sb_w = list_w - 16, sb_h = 26;
        clip_fb_rect(fb, W, H, sb_x, sb_y, sb_w, sb_h, pal.panel);
        clip_fb_frame(fb, W, H, sb_x, sb_y, sb_w, sb_h, a->search_focus ? pal.accent : pal.border_hi);
        if (a->search[0]) {
            clip_fb_text(fb, W, H, sb_x + 8, sb_y + 5, a->search, pal.text, (sb_w - 16) / 8);
        } else {
            clip_fb_text(fb, W, H, sb_x + 8, sb_y + 5, "Search clips, MIME, or source app...", pal.text_dim, (sb_w - 16) / 8);
        }

        int row_y = 38;
        int row_h = 46;
        int max_rows = (body_h - row_y - 4) / row_h;
        for (int i = 0; i < max_rows; i++) {
            int fi = i + a->scroll_y;
            if (fi >= a->filt_cnt) break;
            const amiga_clip_hist_entry_t *e = &a->hist[a->filt[fi]];
            int ry = row_y + i * row_h;
            int sel = (fi == a->sel_filt);
            clip_fb_rect(fb, W, H, side_w + 6, ry, list_w - 12, row_h - 4, sel ? pal.accent_bg : pal.card);
            clip_fb_frame(fb, W, H, side_w + 6, ry, list_w - 12, row_h - 4, sel ? pal.accent : pal.border);

            const char *flbl = clip_fmt_label(e->format);
            clip_fb_badge(fb, W, H, side_w + 12, ry + 5, flbl, clip_fmt_color(e->format), 0xFFFFFFFFU);
            int bx = side_w + 12 + (int)strlen(flbl) * 8 + 14;
            if (e->flags & AMIGA_CLIPF_PINNED) {
                clip_fb_badge(fb, W, H, bx, ry + 5, "PIN", pal.pin, 0xFF000000U);
                bx += 42;
            }
            char sz[24];
            clip_fmt_bytes(e->len, sz, sizeof(sz));
            char hdr[80];
            snprintf(hdr, sizeof(hdr), "CLIP:%u  %s  %s", (unsigned)e->unit, e->source_app, sz);
            clip_fb_text(fb, W, H, bx, ry + 6, hdr, pal.text_dim, (side_w + list_w - 12 - bx) / 8);
            clip_fb_text(fb, W, H, side_w + 12, ry + 24, e->preview[0] ? e->preview : "(no preview)",
                         sel ? pal.text_inv : pal.text, (list_w - 28) / 8);
        }
        if (a->filt_cnt == 0) {
            clip_fb_text(fb, W, H, side_w + 18, row_y + 20, "No clipboard entries match filter.", pal.text_dim, 0);
        }

        /* Right Pane: Inspector */
        clip_fb_rect(fb, W, H, insp_x, 0, insp_w, body_h, pal.panel);
        /* Mode pills */
        static const char *const mnames[3] = { "Preview", "Hex Dump", "Metadata" };
        for (int m = 0; m < 3; m++) {
            int mx = insp_x + 8 + m * 86;
            clip_fb_bevel(fb, W, H, mx, 6, 80, 24,
                          a->insp_mode == m ? pal.accent : pal.btn,
                          pal.border_hi, pal.btn_sh);
            clip_fb_text_center(fb, W, H, mx, 6, 80, 24, mnames[m],
                                a->insp_mode == m ? pal.text_inv : pal.text);
        }
        clip_fb_rect(fb, W, H, insp_x, 35, insp_w, 1, pal.border);

        int px = insp_x + 10, py = 44, pw = insp_w - 20, ph = body_h - 86;
        if (a->filt_cnt > 0 && a->sel_filt < a->filt_cnt) {
            const amiga_clip_hist_entry_t *e = &a->hist[a->filt[a->sel_filt]];
            if (a->insp_mode == INSP_PREVIEW) {
                if (a->dt_argb && a->dt_w > 0 && a->dt_h > 0) {
                    clip_fb_text(fb, W, H, px, py, a->dt_desc, pal.good, pw / 8);
                    int ix = px, iy = py + 22;
                    int max_iw = pw, max_ih = ph - 28;
                    int dw = a->dt_w, dh = a->dt_h;
                    /* Integer scale up for small icons so they read nicely */
                    if (dw < 96 && dh < 96 && dw * 2 <= max_iw && dh * 2 <= max_ih) { dw *= 2; dh *= 2; }
                    if (dw > max_iw) { dh = (dh * max_iw) / dw; dw = max_iw; }
                    if (dh > max_ih) { dw = (dw * max_ih) / dh; dh = max_ih; }
                    if (dw < 1) dw = 1;
                    if (dh < 1) dh = 1;
                    clip_fb_rect(fb, W, H, ix, iy, dw + 4, dh + 4, pal.bg);
                    clip_fb_frame(fb, W, H, ix, iy, dw + 4, dh + 4, pal.border_hi);
                    for (int dy = 0; dy < dh; dy++) {
                        int sy = (dy * a->dt_h) / dh;
                        for (int dx = 0; dx < dw; dx++) {
                            int sx = (dx * a->dt_w) / dw;
                            uint32_t c = a->dt_argb[sy * a->dt_w + sx];
                            if ((iy + 2 + dy) < H && (ix + 2 + dx) < W) {
                                fb[(iy + 2 + dy) * W + (ix + 2 + dx)] = c | 0xFF000000U;
                            }
                        }
                    }
                } else if (a->payload && a->payload_len > 0) {
                    int max_cols = pw / 8;
                    int ly = py;
                    const char *src = (const char *)a->payload;
                    uint32_t pos = 0;
                    while (pos < a->payload_len && ly + 16 < py + ph) {
                        char line[128];
                        int li = 0;
                        while (pos < a->payload_len && li < max_cols && li < 120) {
                            unsigned char ch = (unsigned char)src[pos++];
                            if (ch == '\r') continue;
                            if (ch == '\n') break;
                            line[li++] = (ch >= 0x20U && ch <= 0x7EU) ? (char)ch : '.';
                        }
                        line[li] = '\0';
                        clip_fb_text(fb, W, H, px, ly, line, pal.text, max_cols);
                        ly += 17;
                    }
                } else {
                    clip_fb_text(fb, W, H, px, py, "(Empty payload)", pal.text_dim, pw / 8);
                }
            } else if (a->insp_mode == INSP_HEX) {
                int ly = py;
                uint32_t total = a->payload_len;
                for (uint32_t off = 0; off < total && ly + 16 < py + ph; off += 8) {
                    char line[80];
                    int lp = snprintf(line, sizeof(line), "%04X: ", (unsigned)off);
                    for (uint32_t k = 0; k < 8; k++) {
                        if (off + k < total) lp += snprintf(line + lp, sizeof(line) - (size_t)lp, "%02X ", a->payload[off + k]);
                        else lp += snprintf(line + lp, sizeof(line) - (size_t)lp, "   ");
                    }
                    for (uint32_t k = 0; k < 8 && off + k < total; k++) {
                        unsigned char ch = a->payload[off + k];
                        line[lp++] = (ch >= 0x20U && ch <= 0x7EU) ? (char)ch : '.';
                    }
                    line[lp] = '\0';
                    clip_fb_text(fb, W, H, px, ly, line, pal.text, pw / 8);
                    ly += 17;
                }
            } else {
                char ml[128];
                int ly = py;
                snprintf(ml, sizeof(ml), "Entry ID:   #%u", (unsigned)e->entry_id);
                clip_fb_text(fb, W, H, px, ly, ml, pal.text, pw / 8); ly += 20;
                snprintf(ml, sizeof(ml), "Unit:       CLIP:%u", (unsigned)e->unit);
                clip_fb_text(fb, W, H, px, ly, ml, pal.text, pw / 8); ly += 20;
                snprintf(ml, sizeof(ml), "Format:     %s (%s)", clip_fmt_label(e->format), e->mime);
                clip_fb_text(fb, W, H, px, ly, ml, pal.text, pw / 8); ly += 20;
                snprintf(ml, sizeof(ml), "Size:       %u bytes", (unsigned)e->len);
                clip_fb_text(fb, W, H, px, ly, ml, pal.text, pw / 8); ly += 20;
                snprintf(ml, sizeof(ml), "Source App: %s", e->source_app);
                clip_fb_text(fb, W, H, px, ly, ml, pal.text, pw / 8); ly += 20;
                snprintf(ml, sizeof(ml), "Flags:      0x%04X %s%s", (unsigned)e->flags,
                         (e->flags & AMIGA_CLIPF_PINNED) ? "[PINNED] " : "",
                         (e->flags & AMIGA_CLIPF_IFF) ? "[IFF-85]" : "");
                clip_fb_text(fb, W, H, px, ly, ml, pal.text, pw / 8); ly += 20;
                snprintf(ml, sizeof(ml), "Timestamp:  %u s", (unsigned)e->timestamp);
                clip_fb_text(fb, W, H, px, ly, ml, pal.text_dim, pw / 8);
            }
        }

        /* Inspector action bar */
        int ay = body_h - 34;
        clip_fb_btn(fb, W, H, insp_x + 8,   ay, 96, 26, "To CLIP:0", &pal, 1);
        clip_fb_btn(fb, W, H, insp_x + 110, ay, 74, 26, "Paste",     &pal, 0);
        clip_fb_btn(fb, W, H, insp_x + 190, ay, 66, 26, "Pin",       &pal, 0);
        clip_fb_btn(fb, W, H, insp_x + 262, ay, 74, 26, "Delete",    &pal, 0);
    }

    /* Status bar */
    clip_fb_rect(fb, W, H, 0, body_h, W, status_h, pal.status_bg);
    clip_fb_rect(fb, W, H, 0, body_h, W, 1, pal.border);
    clip_fb_text(fb, W, H, 10, body_h + 4, a->status, pal.text, (W - 20) / 8);

    (void)amiga_wb_win_blit(a->wb_win, fb, (unsigned long)W, (unsigned long)H);
    a->dirty = 0;
}

static void handle_menu_pick(clipman_app_t *a, uint32_t code) {
    int m = (int)(code & 0x1FU);
    int it = (int)((code >> 5) & 0x3FU);
    if (m == 0) {
        if (it == 0) exec_action(a, ID_SAVE_DISK);
        else if (it == 1) exec_action(a, ID_REFRESH);
        else if (it == 3) exec_action(a, ID_OPEN_PREFS);
        else if (it == 4) {
            (void)amiga_wb_print_window(a->wb_win, "AmI x64 Clipboard History", 0, 0);
            clipman_status(a, "Opened Print dialog (PDF default if no printer)");
        }
        else if (it == 6) a->running = 0;
    } else if (m == 1) {
        if (it == 0) exec_action(a, ID_SEARCH);
        else if (it == 1) exec_action(a, ID_INJECT);
        else if (it == 3) exec_action(a, ID_TF_UPPER);
        else if (it == 4) exec_action(a, ID_TF_LOWER);
        else if (it == 5) exec_action(a, ID_TF_TRIM);
        else if (it == 7) { exec_action(a, ID_ACTIVATE); exec_action(a, ID_DELETE); }
        else if (it == 8) exec_action(a, ID_ACTIVATE);
    } else if (m == 2) {
        if (it == 0) exec_action(a, ID_ACTIVATE);
        else if (it == 1) exec_action(a, ID_PIN);
        else if (it == 2) exec_action(a, ID_DELETE);
        else if (it == 4) exec_action(a, ID_CLEAR_HIST);
        else if (it == 5) exec_action(a, ID_PAUSE);
    } else if (m == 3) {
        if (it >= 0 && it <= 3) { a->active_unit = it; clipman_refresh(a); }
        else if (it == 5) exec_action(a, ID_UNIT_CLEAR);
        else if (it == 6) { (void)amiga_clip_clear(-1); clipman_refresh(a); clipman_status(a, "Cleared all 16 units"); }
    } else if (m == 4) {
        if (it == 0) { a->view_mode = VIEW_HISTORY; clipman_load_selected(a, 1); a->dirty = 1; }
        else if (it == 1) exec_action(a, ID_UNIT_VIEW);
        else if (it == 3) { a->insp_mode = INSP_HEX; a->dirty = 1; }
        else if (it == 4) { a->insp_mode = INSP_META; a->dirty = 1; }
        else if (it == 6) exec_action(a, ID_THEME_CYCLE);
    } else if (m == 5) {
        exec_action(a, ID_ABOUT);
    }
}

static void handle_mouse(clipman_app_t *a, int x, int y) {
    int W = a->win_w, H = a->win_h;
    int body_h = H - 24;
    if (a->view_mode == VIEW_UNITS) {
        int pad = 10;
        int gw = (W - pad * 5) / 4;
        int gh = (body_h - 40 - pad * 5) / 4;
        if (gh < 56) gh = 56;
        for (int u = 0; u < AMIGA_CLIP_MAX_UNITS; u++) {
            int col = u % 4, row = u / 4;
            int ux = pad + col * (gw + pad);
            int uy = 40 + row * (gh + pad);
            if (x >= ux && x < ux + gw && y >= uy && y < uy + gh) {
                a->active_unit = u;
                clipman_load_selected(a, 1);
                char msg[64];
                snprintf(msg, sizeof(msg), "Selected CLIP:%d (%u bytes)", u, (unsigned)a->units[u].len);
                clipman_status(a, msg);
                return;
            }
        }
        return;
    }

    int side_w = 148;
    int list_w = (W - side_w) * 48 / 100;
    if (list_w < 260) list_w = 260;
    int insp_x = side_w + list_w + 1;

    if (x < side_w) {
        a->search_focus = 0;
        for (int c = 0; c < CAT_COUNT; c++) {
            int cy = 30 + c * 26;
            if (y >= cy && y < cy + 23) {
                a->cat = c;
                a->scroll_y = 0;
                clipman_apply_filter(a);
                clipman_load_selected(a, 1);
                a->dirty = 1;
                return;
            }
        }
    } else if (x < side_w + list_w) {
        if (y >= 6 && y < 32) { a->search_focus = 1; a->dirty = 1; return; }
        a->search_focus = 0;
        int row_y = 38, row_h = 46;
        if (y >= row_y) {
            int idx = a->scroll_y + (y - row_y) / row_h;
            if (idx >= 0 && idx < a->filt_cnt) {
                a->sel_filt = idx;
                clipman_load_selected(a, 1);
                a->dirty = 1;
            }
        }
    } else {
        a->search_focus = 0;
        if (y >= 6 && y < 30) {
            for (int m = 0; m < 3; m++) {
                int mx = insp_x + 8 + m * 86;
                if (x >= mx && x < mx + 80) { a->insp_mode = m; a->dirty = 1; return; }
            }
        }
        int ay = body_h - 34;
        if (y >= ay && y < ay + 26) {
            if (x >= insp_x + 8 && x < insp_x + 104) exec_action(a, ID_ACTIVATE);
            else if (x >= insp_x + 110 && x < insp_x + 184) exec_action(a, ID_INJECT);
            else if (x >= insp_x + 190 && x < insp_x + 256) exec_action(a, ID_PIN);
            else if (x >= insp_x + 262 && x < insp_x + 336) exec_action(a, ID_DELETE);
        }
    }
}

static int handle_arexx(clipman_app_t *a, const char *cmd, char *res, size_t rcap) {
    if (!cmd || !res || rcap == 0) return 10;
    res[0] = '\0';
    if (strncmp(cmd, "LIST", 4) == 0) {
        snprintf(res, rcap, "COUNT=%d ACTIVE_UNIT=%d", a->hist_cnt, a->active_unit);
        return 0;
    }
    if (strncmp(cmd, "GET", 3) == 0) {
        int u = (cmd[3] == ' ') ? atoi(cmd + 4) : a->active_unit;
        char buf[256];
        int n = amiga_clip_read_ex(u, 0UL, buf, sizeof(buf) - 1U, AMIGA_CLIPF_UNWRAP_FTXT, NULL);
        if (n < 0) n = 0;
        buf[n] = '\0';
        snprintf(res, rcap, "%s", buf);
        return 0;
    }
    if (strncmp(cmd, "PUT ", 4) == 0) {
        const char *txt = cmd + 4;
        (void)amiga_clip_write_ex(a->active_unit, txt, (unsigned long)strlen(txt), 0UL, "ARexx");
        clipman_refresh(a);
        snprintf(res, rcap, "OK %lu", (unsigned long)strlen(txt));
        return 0;
    }
    if (strncmp(cmd, "CLEAR", 5) == 0) {
        int u = (cmd[5] == ' ') ? atoi(cmd + 6) : a->active_unit;
        (void)amiga_clip_clear(u);
        clipman_refresh(a);
        snprintf(res, rcap, "CLEARED %d", u);
        return 0;
    }
    if (strncmp(cmd, "ACTIVATE ", 9) == 0) {
        uint32_t eid = (uint32_t)strtoul(cmd + 9, NULL, 10);
        int rc = amiga_clip_hist_activate(eid, a->active_unit);
        clipman_refresh(a);
        snprintf(res, rcap, "%s", rc == 0 ? "OK" : "NOTFOUND");
        return rc == 0 ? 0 : 5;
    }
    if (strncmp(cmd, "PIN ", 4) == 0) {
        uint32_t eid = (uint32_t)strtoul(cmd + 4, NULL, 10);
        (void)amiga_clip_hist_set_pin(eid, 1);
        clipman_refresh(a);
        snprintf(res, rcap, "PINNED %u", (unsigned)eid);
        return 0;
    }
    if (strncmp(cmd, "UNPIN ", 6) == 0) {
        uint32_t eid = (uint32_t)strtoul(cmd + 6, NULL, 10);
        (void)amiga_clip_hist_set_pin(eid, 0);
        clipman_refresh(a);
        snprintf(res, rcap, "UNPINNED %u", (unsigned)eid);
        return 0;
    }
    if (strncmp(cmd, "DELETE ", 7) == 0) {
        int32_t eid = (int32_t)strtol(cmd + 7, NULL, 10);
        (void)amiga_clip_hist_delete(eid);
        clipman_refresh(a);
        snprintf(res, rcap, "DELETED %d", (int)eid);
        return 0;
    }
    if (strncmp(cmd, "TRANSFORM ", 10) == 0) {
        clipman_transform(a, cmd + 10);
        snprintf(res, rcap, "OK %s", cmd + 10);
        return 0;
    }
    if (strncmp(cmd, "UNIT ", 5) == 0) {
        int u = atoi(cmd + 5);
        if (u >= 0 && u < AMIGA_CLIP_MAX_UNITS) { a->active_unit = u; clipman_refresh(a); }
        snprintf(res, rcap, "UNIT %d", a->active_unit);
        return 0;
    }
    if (strncmp(cmd, "TAB ", 4) == 0) {
        int t = atoi(cmd + 4);
        if (t >= TAB_CLIPS && t <= TAB_TOOLS) {
            a->active_tab = t;
            a->view_mode = (t == TAB_UNITS) ? VIEW_UNITS : VIEW_HISTORY;
            (void)amiga_wb_win_chrome(a->wb_win, AMIGA_WB_CHROME_RIBBON_TAB, (void *)0, (unsigned long)t);
            clipman_load_selected(a, 1);
            a->dirty = 1;
        }
        snprintf(res, rcap, "TAB %d", a->active_tab);
        return 0;
    }
    if (strncmp(cmd, "VIEW ", 5) == 0) {
        if (strcasecmp(cmd + 5, "UNITS") == 0) a->view_mode = VIEW_UNITS;
        else if (strcasecmp(cmd + 5, "HEX") == 0) { a->view_mode = VIEW_HISTORY; a->insp_mode = INSP_HEX; }
        else if (strcasecmp(cmd + 5, "META") == 0) { a->view_mode = VIEW_HISTORY; a->insp_mode = INSP_META; }
        else { a->view_mode = VIEW_HISTORY; a->insp_mode = INSP_PREVIEW; }
        clipman_load_selected(a, 1);
        a->dirty = 1;
        snprintf(res, rcap, "VIEW OK");
        return 0;
    }
    if (strncmp(cmd, "THEME ", 6) == 0) {
        int th = atoi(cmd + 6);
        if (th >= 0 && th <= 2) a->theme = th;
        a->dirty = 1;
        snprintf(res, rcap, "THEME %d", a->theme);
        return 0;
    }
    if (strncmp(cmd, "OPENPREFS", 9) == 0) { exec_action(a, ID_OPEN_PREFS); snprintf(res, rcap, "OK"); return 0; }
    if (strncmp(cmd, "INFO", 4) == 0) {
        snprintf(res, rcap, "HIST=%d UNIT=%d LEN=%u FMT=%s",
                 a->hist_cnt, a->active_unit, (unsigned)a->units[a->active_unit].len,
                 clip_fmt_label(a->units[a->active_unit].format));
        return 0;
    }
    if (strncmp(cmd, "QUIT", 4) == 0) { a->running = 0; snprintf(res, rcap, "BYE"); return 0; }
    snprintf(res, rcap, "ERR UNKNOWN");
    return 10;
}

int main(int argc, char **argv) {
    /* Fast headless CLI mode (--copy / --copy-file / --paste) */
    int cli_unit = 0;
    const char *copy_txt = NULL;
    const char *copy_file = NULL;
    int do_paste = 0;
    int hold_ms = 0;
    int open_menu = -1;
    int init_tab = -1;
    int init_theme = -1;
    const char *init_rexx[8];
    int init_rexx_cnt = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--unit") == 0 && i + 1 < argc) cli_unit = atoi(argv[++i]);
        else if (strcmp(argv[i], "--copy") == 0 && i + 1 < argc) copy_txt = argv[++i];
        else if (strcmp(argv[i], "--copy-file") == 0 && i + 1 < argc) copy_file = argv[++i];
        else if (strcmp(argv[i], "--paste") == 0) do_paste = 1;
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--open-menu") == 0 && i + 1 < argc) open_menu = atoi(argv[++i]);
        else if (strcmp(argv[i], "--tab") == 0 && i + 1 < argc) init_tab = atoi(argv[++i]);
        else if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc) init_theme = atoi(argv[++i]);
        else if (strcmp(argv[i], "--rexx") == 0 && i + 1 < argc) {
            if (init_rexx_cnt < 8) init_rexx[init_rexx_cnt++] = argv[++i];
            else i++;
        }
    }

    if (copy_txt) {
        int n = amiga_clip_write_ex(cli_unit, copy_txt, (unsigned long)strlen(copy_txt), 0UL, "clipman");
        printf("Copied %d bytes to CLIP:%d\n", n, cli_unit);
        return (n >= 0) ? 0 : 1;
    }
    if (copy_file) {
        FILE *f = fopen(copy_file, "rb");
        if (!f) { fprintf(stderr, "clipman: cannot open %s\n", copy_file); return 1; }
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (sz <= 0) { fclose(f); return 1; }
        if (sz > (long)AMIGA_CLIP_HARD_MAX_BYTES) sz = (long)AMIGA_CLIP_HARD_MAX_BYTES;
        uint8_t *buf = (uint8_t *)malloc((size_t)sz);
        if (!buf) { fclose(f); return 1; }
        size_t got = fread(buf, 1, (size_t)sz, f);
        fclose(f);
        int n = amiga_clip_write_ex(cli_unit, buf, (unsigned long)got, 0UL, "clipman");
        free(buf);
        printf("Copied %d bytes from %s to CLIP:%d\n", n, copy_file, cli_unit);
        return (n > 0) ? 0 : 1;
    }
    if (do_paste) {
        char buf[8192];
        int n = amiga_clip_read_ex(cli_unit, 0UL, buf, sizeof(buf) - 1U, AMIGA_CLIPF_UNWRAP_FTXT, NULL);
        if (n > 0) { fwrite(buf, 1, (size_t)n, stdout); putchar('\n'); }
        return 0;
    }

    clipman_app_t *a = (clipman_app_t *)calloc(1, sizeof(*a));
    if (!a) return 1;
    a->win_w = 880;
    a->win_h = 500;
    a->active_tab = TAB_CLIPS;
    a->active_unit = (cli_unit >= 0 && cli_unit < AMIGA_CLIP_MAX_UNITS) ? cli_unit : 0;
    (void)amiga_clip_get_prefs(&a->prefs);
    a->theme = (int)(a->prefs.theme <= 2U ? a->prefs.theme : 0U);
    if (init_theme >= 0 && init_theme <= 2) a->theme = init_theme;

    a->wb_win = amiga_wb_win_open_at("AmI x64 Clipboard Manager v47.2", 40, 32,
                                       (unsigned long)a->win_w, (unsigned long)a->win_h,
                                       AMIGA_WB_WIN_MENU);
    if (a->wb_win < 0) {
        fprintf(stderr, "clipman: failed to open Workbench window\n");
        free(a);
        return 1;
    }

    attach_menus(a);
    attach_ribbon(a);

    /* Drain any initial resize event from menu/ribbon chrome before first render */
    amiga_wb_event_t ev;
    while (amiga_wb_win_poll_event(a->wb_win, &ev, 0) > 0) {
        if (ev.type == AMIGA_WB_EV_RESIZE && ev.w >= 200 && ev.h >= 150) {
            a->win_w = (int)ev.w;
            a->win_h = (int)ev.h;
        }
    }

    a->fb = (uint32_t *)calloc((size_t)a->win_w * (size_t)a->win_h, 4U);
    a->rexx_handle = amiga_rexx_port_open("CLIPMAN", a->rexx_port, sizeof(a->rexx_port));
    a->running = 1;
    clipman_refresh(a);
    snprintf(a->status, sizeof(a->status),
             "Ready | %d/%u history entries | 16 units (CLIP:0..15) | ARexx %s",
             a->hist_cnt, (unsigned)a->prefs.max_history,
             a->rexx_port[0] ? a->rexx_port : "CLIPMAN.1");

    if (init_tab >= TAB_CLIPS && init_tab <= TAB_TOOLS) {
        a->active_tab = init_tab;
        a->view_mode = (init_tab == TAB_UNITS) ? VIEW_UNITS : VIEW_HISTORY;
        (void)amiga_wb_win_chrome(a->wb_win, AMIGA_WB_CHROME_RIBBON_TAB, (void *)0, (unsigned long)init_tab);
        clipman_load_selected(a, 1);
    }
    for (int ri = 0; ri < init_rexx_cnt; ri++) {
        char rres[256]; rres[0] = '\0';
        int rc = handle_arexx(a, init_rexx[ri], rres, sizeof(rres));
        printf("[CLIPMAN-REXX] RC=%d RES=%s\n", rc, rres);
        fflush(stdout);
    }

    render_ui(a);
    if (open_menu >= 0) {
        (void)amiga_wb_win_chrome(a->wb_win, 6, NULL, (unsigned long)open_menu);
    }
    printf("[CLIPMAN-READY] WIN=%dx%d HIST=%d PORT=%s\n",
           a->win_w, a->win_h, a->hist_cnt, a->rexx_port[0] ? a->rexx_port : "CLIPMAN.1");
    fflush(stdout);

    int elapsed = 0;
    while (a->running) {
        int got = amiga_wb_win_poll_event(a->wb_win, &ev, 25);
        if (got > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                a->running = 0;
            } else if (ev.type == AMIGA_WB_EV_RESIZE && ev.w >= 200 && ev.h >= 150) {
                uint32_t *nfb = (uint32_t *)realloc(a->fb, (size_t)ev.w * (size_t)ev.h * 4U);
                if (nfb) { a->fb = nfb; a->win_w = (int)ev.w; a->win_h = (int)ev.h; a->dirty = 1; }
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                handle_menu_pick(a, ev.code);
            } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                int tid = (int)ev.code;
                if (tid >= TAB_CLIPS && tid <= TAB_TOOLS) {
                    a->active_tab = tid;
                    a->view_mode = (tid == TAB_UNITS) ? VIEW_UNITS : VIEW_HISTORY;
                    (void)amiga_wb_win_chrome(a->wb_win, AMIGA_WB_CHROME_RIBBON_TAB, (void *)0, (unsigned long)tid);
                    clipman_load_selected(a, 1);
                    a->dirty = 1;
                } else {
                    exec_action(a, tid);
                }
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                handle_mouse(a, ev.x, ev.y);
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                uint32_t ch = ev.code;
                if (ch == 0x1B) { a->search_focus = 0; a->dirty = 1; }
                else if (a->search_focus) {
                    size_t sl = strlen(a->search);
                    if (ch == '\r' || ch == '\n') a->search_focus = 0;
                    else if ((ch == '\b' || ch == 127) && sl > 0) a->search[sl - 1] = '\0';
                    else if (ch >= 32 && ch < 127 && sl + 1 < sizeof(a->search)) {
                        a->search[sl] = (char)ch; a->search[sl + 1] = '\0';
                    }
                    clipman_apply_filter(a);
                    clipman_load_selected(a, 1);
                    a->dirty = 1;
                } else if (ch == 'j' || ch == 'J') {
                    if (a->sel_filt + 1 < a->filt_cnt) { a->sel_filt++; clipman_load_selected(a, 1); a->dirty = 1; }
                } else if (ch == 'k' || ch == 'K') {
                    if (a->sel_filt > 0) { a->sel_filt--; clipman_load_selected(a, 1); a->dirty = 1; }
                } else if (ch == 'q' || ch == 'Q') {
                    a->running = 0;
                }
            }
        }
        if (a->rexx_handle >= 0) {
            char rcmd[256], rres[256];
            int mid = amiga_rexx_port_poll(a->rexx_handle, rcmd, sizeof(rcmd));
            if (mid > 0) {
                int rc = handle_arexx(a, rcmd, rres, sizeof(rres));
                (void)amiga_rexx_port_reply(a->rexx_handle, mid, rc, rres);
            }
        }
        if (a->dirty) render_ui(a);
        if (hold_ms > 0) {
            elapsed += 25;
            if (elapsed >= hold_ms) break;
        }
    }

    if (a->rexx_handle >= 0) amiga_rexx_port_close(a->rexx_handle);
    clipman_free_preview(a);
    free(a->fb);
    amiga_wb_win_close(a->wb_win);
    free(a);
    return 0;
}
