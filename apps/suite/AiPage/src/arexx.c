#include "ap.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Helpers ==================== */

static const char *skip_ws(const char *p)
{
    while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

/* Extract next token (handles "..." and '...' quotes and \n \t escapes) */
static const char *next_tok(const char *p, char *out, size_t cap)
{
    size_t o = 0;
    p = skip_ws(p);
    if (!p || !*p) {
        if (cap > 0) out[0] = '\0';
        return p;
    }
    if (*p == '"' || *p == '\'') {
        char q = *p++;
        while (*p && *p != q) {
            if (*p == '\\' && p[1]) {
                p++;
                char c = *p++;
                if (c == 'n') c = '\n';
                else if (c == 't') c = '\t';
                if (o + 1 < cap) out[o++] = c;
            } else {
                if (o + 1 < cap) out[o++] = *p;
                p++;
            }
        }
        if (*p == q) p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
            if (o + 1 < cap) out[o++] = *p;
            p++;
        }
    }
    if (cap > 0) out[o] = '\0';
    return p;
}

/* Extract rest of line (unquotes if entire rest is wrapped in quotes, expands \n) */
static void extract_rest(const char *p, char *out, size_t cap)
{
    size_t len, o = 0, i = 0;
    p = skip_ws(p);
    if (!p || !*p) {
        if (cap > 0) out[0] = '\0';
        return;
    }
    len = strlen(p);
    while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t' || p[len - 1] == '\r' || p[len - 1] == '\n')) {
        len--;
    }
    if (len >= 2 && ((p[0] == '"' && p[len - 1] == '"') || (p[0] == '\'' && p[len - 1] == '\''))) {
        p++;
        len -= 2;
    }
    while (i < len && o + 1 < cap) {
        if (p[i] == '\\' && i + 1 < len) {
            char c = p[i + 1];
            if (c == 'n') { out[o++] = '\n'; i += 2; continue; }
            if (c == 't') { out[o++] = '\t'; i += 2; continue; }
            if (c == '"' || c == '\'' || c == '\\') { out[o++] = c; i += 2; continue; }
        }
        out[o++] = p[i++];
    }
    if (cap > 0) out[o] = '\0';
}

static int parse_color_arg(const char *s, uint8_t *out_col)
{
    if (!s || !*s) return 0;
    if (isdigit((unsigned char)s[0])) {
        int v = atoi(s);
        if (v >= 0 && v < AP_COL_COUNT) { *out_col = (uint8_t)v; return 1; }
        return 0;
    }
    if (fw_strcasecmp(s, "NONE") == 0 || fw_strcasecmp(s, "TRANSPARENT") == 0) { *out_col = AP_COL_NONE; return 1; }
    if (fw_strcasecmp(s, "BLACK") == 0)     { *out_col = AP_COL_BLACK; return 1; }
    if (fw_strcasecmp(s, "WHITE") == 0)     { *out_col = AP_COL_WHITE; return 1; }
    if (fw_strcasecmp(s, "NAVY") == 0 || fw_strcasecmp(s, "BLUE") == 0)      { *out_col = AP_COL_NAVY; return 1; }
    if (fw_strcasecmp(s, "CRIMSON") == 0 || fw_strcasecmp(s, "RED") == 0)    { *out_col = AP_COL_CRIMSON; return 1; }
    if (fw_strcasecmp(s, "FOREST") == 0 || fw_strcasecmp(s, "GREEN") == 0)   { *out_col = AP_COL_FOREST; return 1; }
    if (fw_strcasecmp(s, "PURPLE") == 0 || fw_strcasecmp(s, "MAGENTA") == 0) { *out_col = AP_COL_PURPLE; return 1; }
    if (fw_strcasecmp(s, "AMBER") == 0 || fw_strcasecmp(s, "ORANGE") == 0 || fw_strcasecmp(s, "YELLOW") == 0) { *out_col = AP_COL_AMBER; return 1; }
    if (fw_strcasecmp(s, "TEAL") == 0 || fw_strcasecmp(s, "CYAN") == 0)      { *out_col = AP_COL_TEAL; return 1; }
    if (fw_strcasecmp(s, "DARKGREY") == 0 || fw_strcasecmp(s, "DARKGRAY") == 0 ||
        fw_strcasecmp(s, "GREY") == 0 || fw_strcasecmp(s, "GRAY") == 0)      { *out_col = AP_COL_DARKGREY; return 1; }
    if (fw_strcasecmp(s, "LIGHTGREY") == 0 || fw_strcasecmp(s, "LIGHTGRAY") == 0) { *out_col = AP_COL_LIGHTGREY; return 1; }
    if (fw_strcasecmp(s, "CREAM") == 0)     { *out_col = AP_COL_CREAM; return 1; }
    if (fw_strcasecmp(s, "SKY") == 0)       { *out_col = AP_COL_SKY; return 1; }
    return 0;
}

static int find_font_by_name_or_id(const char *arg)
{
    int cnt = fw_fonts_count(), i;
    if (!arg || !*arg) return -1;
    if (isdigit((unsigned char)arg[0])) {
        int id = atoi(arg);
        if (id >= 0 && id < cnt) return id;
    }
    for (i = 0; i < cnt; i++) {
        if (fw_strcasecmp(fw_fonts_name(i), arg) == 0) return i;
    }
    for (i = 0; i < cnt; i++) {
        const char *fn = fw_fonts_name(i);
        size_t alen = strlen(arg);
        if (fn && alen > 0 && fw_strncasecmp(fn, arg, alen) == 0) return i;
    }
    return -1;
}

static const char *box_type_name(uint8_t t)
{
    switch (t) {
    case AP_BOX_TEXT:    return "TEXT";
    case AP_BOX_GRAPHIC: return "GRAPHIC";
    case AP_BOX_LINE:    return "LINE";
    case AP_BOX_RECT:    return "RECT";
    case AP_BOX_OVAL:    return "OVAL";
    default:             return "UNKNOWN";
    }
}

static void set_res(char *out, size_t cap, const char *s)
{
    if (out && cap > 0) fw_strlcpy(out, s ? s : "", cap);
}

/* ==================== ARexx Command Dispatcher ==================== */

int ap_rexx_dispatch(ApApp *app, const char *cmdline, char *result_out, size_t result_cap)
{
    char verb[64], a1[256], a2[256], a3[64], a4[64], a5[64];
    char err[160] = "";
    const char *p;
    ApPage *pg;
    ApBox *sel;

    if (result_out && result_cap > 0) result_out[0] = '\0';
    if (!app || !cmdline) return AP_REXX_ERROR;

    p = next_tok(cmdline, verb, sizeof(verb));
    if (!verb[0]) return AP_REXX_OK;

    pg  = ap_doc_active_page(&app->doc);
    sel = ap_doc_selected_box(&app->doc);

    /* ---- Application & Document ---- */
    if (fw_strcasecmp(verb, "VERSION") == 0) {
        snprintf(a1, sizeof(a1), "AiPage %s (%s) Amiga 68060", AP_VERSION, AP_DATE);
        set_res(result_out, result_cap, a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "PORTNAME") == 0) {
        set_res(result_out, result_cap, app->rexx_port_name[0] ? app->rexx_port_name : "AIPAGE.1");
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "HELP") == 0) {
        set_res(result_out, result_cap,
                "AiPage 2.0 ARexx: VERSION PORTNAME STATUS NEW OPEN SAVE SAVEAS INFO QUIT "
                "ADDPAGE DELETEPAGE GOTOPAGE GETPAGE PAGECOUNT PAGESIZE COLUMNS TEMPLATE "
                "ADDBOX SELECTBOX GETBOX BOXCOUNT BOXINFO MOVEBOX RESIZEBOX DELETEBOX CLONEBOX "
                "BOXFRONT BOXBACK LOCKBOX WRAPBOX LINKBOX UNLINKBOX BOXFILL BOXBORDER "
                "SETTEXT INSERTTEXT GETTEXT FONT LOADFONT FONTCOUNT FONTLIST FONTSIZE STYLE "
                "ALIGN LEADING TEXTCOLOR STYLETAG CUT COPY PASTE CLIPUNIT UNDO IMPORT IMPORTGFX "
                "IMPORTTEXT EXPORTPDF EXPORTDOCX EXPORTRTF EXPORTDT SCREENSHOT ZOOM DPI ASPECT "
                "GRID SNAP RULERS TAB TOOLBARS SPELLMODE SPELLCHECK SPELLWORD SPELLLEARN SPELLCLEAR");
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "STATUS") == 0) {
        char msg[192];
        extract_rest(p, msg, sizeof(msg));
        if (msg[0]) ap_set_status(app, "%s", msg);
        set_res(result_out, result_cap, app->status_msg);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "NEW") == 0) {
        ap_exec_cmd(app, AP_CMD_NEW);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "OPEN") == 0) {
        extract_rest(p, a1, sizeof(a1));
        if (!a1[0]) return AP_REXX_ERROR;
        if (!ap_aipg_load(&app->doc, a1, err, sizeof(err))) {
            ap_set_status(app, "ARexx OPEN error: %s", err);
            return AP_REXX_ERROR;
        }
        app->doc.sel_box_id = 0;
        app->doc.text_edit_active = 0;
        app->dirty_chrome = 1;
        app->dirty_render = 1;
        ap_set_status(app, "Opened %s", a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "SAVE") == 0 || fw_strcasecmp(verb, "SAVEAS") == 0) {
        extract_rest(p, a1, sizeof(a1));
        const char *target = a1[0] ? a1 : app->doc.filename;
        if (!target || !target[0]) return AP_REXX_ERROR;
        if (!ap_aipg_save(&app->doc, target, err, sizeof(err))) {
            ap_set_status(app, "ARexx SAVE error: %s", err);
            return AP_REXX_ERROR;
        }
        fw_strlcpy(app->doc.filename, target, sizeof(app->doc.filename));
        app->doc.modified = 0;
        app->dirty_chrome = 1;
        ap_set_status(app, "Saved %s", target);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "INFO") == 0) {
        char buf[256];
        snprintf(buf, sizeof(buf), "pages=%d curpage=%d boxes=%d fonts=%d spell=%s file=%s",
                 app->doc.page_count, app->doc.cur_page + 1, pg ? pg->box_count : 0,
                 fw_fonts_count(), app->prefs.live_spell ? "LIVE" : "POST", app->doc.filename);
        set_res(result_out, result_cap, buf);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "QUIT") == 0) {
        app->running = 0;
        return AP_REXX_OK;
    }

    /* ---- Pages & Templates ---- */
    if (fw_strcasecmp(verb, "ADDPAGE") == 0) {
        next_tok(p, a1, sizeof(a1));
        ap_doc_push_undo(&app->doc);
        if (fw_strcasecmp(a1, "BEFORE") == 0) ap_doc_add_page(&app->doc, app->doc.cur_page - 1, 1);
        else ap_doc_add_page(&app->doc, app->doc.cur_page, 1);
        app->dirty_chrome = 1;
        app->dirty_render = 1;
        snprintf(a2, sizeof(a2), "%d", app->doc.cur_page + 1);
        set_res(result_out, result_cap, a2);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "DELETEPAGE") == 0) {
        int idx = app->doc.cur_page;
        next_tok(p, a1, sizeof(a1));
        if (a1[0]) idx = atoi(a1) - 1;
        if (app->doc.page_count <= 1 || idx < 0 || idx >= app->doc.page_count) return AP_REXX_WARN;
        ap_doc_push_undo(&app->doc);
        ap_doc_delete_page(&app->doc, idx);
        app->dirty_chrome = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "GOTOPAGE") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (!a1[0]) return AP_REXX_ERROR;
        if (fw_strcasecmp(a1, "FIRST") == 0) ap_exec_cmd(app, AP_CMD_PAGE_FIRST);
        else if (fw_strcasecmp(a1, "LAST") == 0) ap_exec_cmd(app, AP_CMD_PAGE_LAST);
        else if (fw_strcasecmp(a1, "NEXT") == 0) ap_exec_cmd(app, AP_CMD_PAGE_NEXT);
        else if (fw_strcasecmp(a1, "PREV") == 0) ap_exec_cmd(app, AP_CMD_PAGE_PREV);
        else {
            int n = atoi(a1) - 1;
            if (n < 0 || n >= app->doc.page_count) return AP_REXX_ERROR;
            app->doc.edit_template = 0;
            app->doc.cur_page = n;
            app->doc.sel_box_id = 0;
            app->doc.text_edit_active = 0;
            app->dirty_chrome = 1;
            app->dirty_render = 1;
        }
        snprintf(a2, sizeof(a2), "%d", app->doc.cur_page + 1);
        set_res(result_out, result_cap, a2);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "GETPAGE") == 0) {
        snprintf(a1, sizeof(a1), "%d", app->doc.cur_page + 1);
        set_res(result_out, result_cap, a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "PAGECOUNT") == 0) {
        snprintf(a1, sizeof(a1), "%d", app->doc.page_count);
        set_res(result_out, result_cap, a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "PAGESIZE") == 0) {
        p = next_tok(p, a1, sizeof(a1));
        next_tok(p, a2, sizeof(a2));
        if (!pg) return AP_REXX_ERROR;
        if (fw_strcasecmp(a1, "LETTER") == 0) { pg->width_dp = 6120; pg->height_dp = 7920; }
        else if (fw_strcasecmp(a1, "A4") == 0) { pg->width_dp = 5953; pg->height_dp = 8419; }
        else if (a1[0] && a2[0]) {
            int w = atoi(a1), h = atoi(a2);
            if (w < 1440 || h < 1440) return AP_REXX_ERROR;
            pg->width_dp = w; pg->height_dp = h;
        } else return AP_REXX_ERROR;
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "COLUMNS") == 0) {
        next_tok(p, a1, sizeof(a1));
        int cols = atoi(a1);
        if (!pg || cols < 1 || cols > 6) return AP_REXX_ERROR;
        pg->columns = cols;
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "TEMPLATE") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (fw_strcasecmp(a1, "ODD") == 0) ap_exec_cmd(app, AP_CMD_PAGE_EDIT_TMPL_ODD);
        else if (fw_strcasecmp(a1, "EVEN") == 0) ap_exec_cmd(app, AP_CMD_PAGE_EDIT_TMPL_EVEN);
        else if (fw_strcasecmp(a1, "BODY") == 0) ap_exec_cmd(app, AP_CMD_PAGE_EDIT_BODY);
        else if (fw_strcasecmp(a1, "MAKE") == 0) ap_exec_cmd(app, AP_CMD_PAGE_MAKE_TMPL);
        else return AP_REXX_ERROR;
        return AP_REXX_OK;
    }

    /* ---- Boxes ---- */
    if (fw_strcasecmp(verb, "ADDBOX") == 0) {
        uint8_t btype = AP_BOX_TEXT;
        int32_t x, y, w, h;
        ApBox *nb;
        p = next_tok(p, a1, sizeof(a1));
        p = next_tok(p, a2, sizeof(a2));
        p = next_tok(p, a3, sizeof(a3));
        p = next_tok(p, a4, sizeof(a4));
        next_tok(p, a5, sizeof(a5));
        if (!pg || !a1[0]) return AP_REXX_ERROR;
        if (fw_strcasecmp(a1, "TEXT") == 0) btype = AP_BOX_TEXT;
        else if (fw_strcasecmp(a1, "GRAPHIC") == 0 || fw_strcasecmp(a1, "GFX") == 0) btype = AP_BOX_GRAPHIC;
        else if (fw_strcasecmp(a1, "LINE") == 0) btype = AP_BOX_LINE;
        else if (fw_strcasecmp(a1, "RECT") == 0) btype = AP_BOX_RECT;
        else if (fw_strcasecmp(a1, "OVAL") == 0) btype = AP_BOX_OVAL;
        else return AP_REXX_ERROR;
        x = a2[0] ? (int32_t)atoi(a2) : pg->margin_l;
        y = a3[0] ? (int32_t)atoi(a3) : pg->margin_t;
        w = a4[0] ? (int32_t)atoi(a4) : 2600;
        h = a5[0] ? (int32_t)atoi(a5) : 1400;
        ap_doc_push_undo(&app->doc);
        nb = ap_page_add_box(&app->doc, pg, btype, x, y, w, h);
        if (!nb) return AP_REXX_FATAL;
        app->doc.sel_box_id = nb->id;
        app->dirty_render = 1;
        snprintf(a2, sizeof(a2), "%u", (unsigned)nb->id);
        set_res(result_out, result_cap, a2);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "SELECTBOX") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (!pg || !a1[0]) return AP_REXX_ERROR;
        if (fw_strcasecmp(a1, "NONE") == 0) {
            app->doc.sel_box_id = 0;
        } else if (fw_strcasecmp(a1, "NEXT") == 0 || fw_strcasecmp(a1, "PREV") == 0) {
            int idx = -1;
            if (pg->box_count == 0) { app->doc.sel_box_id = 0; return AP_REXX_WARN; }
            ap_page_find_box(pg, app->doc.sel_box_id, &idx);
            if (fw_strcasecmp(a1, "NEXT") == 0) idx = (idx + 1) % pg->box_count;
            else idx = (idx <= 0) ? (pg->box_count - 1) : (idx - 1);
            app->doc.sel_box_id = pg->boxes[idx].id;
        } else {
            uint32_t bid = (uint32_t)strtoul(a1, NULL, 10);
            if (!ap_page_find_box(pg, bid, NULL)) return AP_REXX_ERROR;
            app->doc.sel_box_id = bid;
        }
        app->dirty_render = 1;
        snprintf(a2, sizeof(a2), "%u", (unsigned)app->doc.sel_box_id);
        set_res(result_out, result_cap, a2);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "GETBOX") == 0) {
        snprintf(a1, sizeof(a1), "%u", (unsigned)app->doc.sel_box_id);
        set_res(result_out, result_cap, a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "BOXCOUNT") == 0) {
        snprintf(a1, sizeof(a1), "%d", pg ? pg->box_count : 0);
        set_res(result_out, result_cap, a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "BOXINFO") == 0) {
        ApBox *b = sel;
        next_tok(p, a1, sizeof(a1));
        if (a1[0] && pg) b = ap_page_find_box(pg, (uint32_t)strtoul(a1, NULL, 10), NULL);
        if (!b) return AP_REXX_WARN;
        snprintf(a2, sizeof(a2), "id=%u type=%s x=%d y=%d w=%d h=%d font=%s size=%d locked=%d",
                 (unsigned)b->id, box_type_name(b->type), (int)b->x, (int)b->y,
                 (int)b->w, (int)b->h, fw_fonts_name(b->attr.font_id), b->attr.size_pt, b->locked);
        set_res(result_out, result_cap, a2);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "MOVEBOX") == 0) {
        p = next_tok(p, a1, sizeof(a1));
        next_tok(p, a2, sizeof(a2));
        if (!sel || sel->locked || !a1[0] || !a2[0]) return AP_REXX_ERROR;
        ap_doc_push_undo(&app->doc);
        sel->x = (int32_t)atoi(a1);
        sel->y = (int32_t)atoi(a2);
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "RESIZEBOX") == 0) {
        p = next_tok(p, a1, sizeof(a1));
        next_tok(p, a2, sizeof(a2));
        if (!sel || sel->locked || !a1[0] || !a2[0]) return AP_REXX_ERROR;
        ap_doc_push_undo(&app->doc);
        sel->w = (int32_t)atoi(a1);
        sel->h = (int32_t)atoi(a2);
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "DELETEBOX") == 0) {
        if (!sel) return AP_REXX_WARN;
        ap_exec_cmd(app, AP_CMD_BOX_DELETE);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "CLONEBOX") == 0) {
        if (!sel) return AP_REXX_WARN;
        ap_exec_cmd(app, AP_CMD_BOX_CLONE);
        snprintf(a1, sizeof(a1), "%u", (unsigned)app->doc.sel_box_id);
        set_res(result_out, result_cap, a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "BOXFRONT") == 0) { ap_exec_cmd(app, AP_CMD_BOX_TO_FRONT); return AP_REXX_OK; }
    if (fw_strcasecmp(verb, "BOXBACK") == 0)  { ap_exec_cmd(app, AP_CMD_BOX_TO_BACK);  return AP_REXX_OK; }
    if (fw_strcasecmp(verb, "LOCKBOX") == 0) {
        if (!sel) return AP_REXX_WARN;
        next_tok(p, a1, sizeof(a1));
        if (fw_strcasecmp(a1, "ON") == 0) sel->locked = 1;
        else if (fw_strcasecmp(a1, "OFF") == 0) sel->locked = 0;
        else sel->locked = !sel->locked;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "WRAPBOX") == 0) {
        if (!sel) return AP_REXX_WARN;
        next_tok(p, a1, sizeof(a1));
        if (fw_strcasecmp(a1, "ON") == 0) sel->wrap_around = 1;
        else if (fw_strcasecmp(a1, "OFF") == 0) sel->wrap_around = 0;
        else sel->wrap_around = !sel->wrap_around;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "LINKBOX") == 0) {
        p = next_tok(p, a1, sizeof(a1));
        next_tok(p, a2, sizeof(a2));
        if (!a1[0] || !a2[0]) return AP_REXX_ERROR;
        if (!ap_doc_link_boxes(&app->doc, (uint32_t)strtoul(a1, NULL, 10), (uint32_t)strtoul(a2, NULL, 10))) {
            return AP_REXX_ERROR;
        }
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "UNLINKBOX") == 0) {
        if (!sel) return AP_REXX_WARN;
        ap_exec_cmd(app, AP_CMD_BOX_UNLINK);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "BOXFILL") == 0) {
        uint8_t col;
        next_tok(p, a1, sizeof(a1));
        if (!sel || !parse_color_arg(a1, &col)) return AP_REXX_ERROR;
        sel->fill_col = col;
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "BOXBORDER") == 0) {
        uint8_t col;
        p = next_tok(p, a1, sizeof(a1));
        next_tok(p, a2, sizeof(a2));
        if (!sel || !a1[0]) return AP_REXX_ERROR;
        sel->border_w = (uint16_t)atoi(a1);
        if (a2[0] && parse_color_arg(a2, &col)) sel->border_col = col;
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }

    /* ---- Text & Typography ---- */
    if (fw_strcasecmp(verb, "SETTEXT") == 0) {
        char tbuf[1024];
        if (!sel || sel->type != AP_BOX_TEXT) return AP_REXX_ERROR;
        extract_rest(p, tbuf, sizeof(tbuf));
        ap_doc_push_undo(&app->doc);
        ap_box_set_text(sel, tbuf, -1);
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "INSERTTEXT") == 0) {
        char tbuf[1024];
        if (!sel || sel->type != AP_BOX_TEXT) return AP_REXX_ERROR;
        extract_rest(p, tbuf, sizeof(tbuf));
        ap_doc_push_undo(&app->doc);
        ap_box_insert_text(sel, sel->text_len, tbuf, -1);
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "GETTEXT") == 0) {
        ApBox *b = sel;
        next_tok(p, a1, sizeof(a1));
        if (a1[0] && pg) b = ap_page_find_box(pg, (uint32_t)strtoul(a1, NULL, 10), NULL);
        if (!b || b->type != AP_BOX_TEXT) return AP_REXX_WARN;
        set_res(result_out, result_cap, b->text ? b->text : "");
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "FONT") == 0) {
        int fid;
        extract_rest(p, a1, sizeof(a1));
        if (!sel || sel->type != AP_BOX_TEXT) return AP_REXX_ERROR;
        fid = find_font_by_name_or_id(a1);
        if (fid < 0) return AP_REXX_ERROR;
        sel->attr.font_id = (uint8_t)fid;
        app->doc.modified = 1;
        app->dirty_render = 1;
        set_res(result_out, result_cap, fw_fonts_name(fid));
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "LOADFONT") == 0) {
        int fid;
        extract_rest(p, a1, sizeof(a1));
        if (!a1[0]) return AP_REXX_ERROR;
        fid = fw_fonts_open_file(a1);
        if (fid < 0) return AP_REXX_ERROR;
        snprintf(a2, sizeof(a2), "%d", fid);
        set_res(result_out, result_cap, a2);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "FONTCOUNT") == 0) {
        snprintf(a1, sizeof(a1), "%d", fw_fonts_count());
        set_res(result_out, result_cap, a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "FONTLIST") == 0) {
        char buf[512];
        int i, cnt = fw_fonts_count();
        size_t pos = 0;
        buf[0] = '\0';
        for (i = 0; i < cnt && pos + 32 < sizeof(buf); i++) {
            pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "%s%s", i ? "," : "", fw_fonts_name(i));
        }
        set_res(result_out, result_cap, buf);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "FONTSIZE") == 0) {
        int sz;
        next_tok(p, a1, sizeof(a1));
        sz = atoi(a1);
        if (!sel || sel->type != AP_BOX_TEXT || sz < 6 || sz > 144) return AP_REXX_ERROR;
        sel->attr.size_pt = (uint8_t)sz;
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "STYLE") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (!sel || sel->type != AP_BOX_TEXT || !a1[0]) return AP_REXX_ERROR;
        if (fw_strcasecmp(a1, "PLAIN") == 0) ap_exec_cmd(app, AP_CMD_STYLE_PLAIN);
        else if (fw_strcasecmp(a1, "BOLD") == 0) ap_exec_cmd(app, AP_CMD_STYLE_BOLD);
        else if (fw_strcasecmp(a1, "ITALIC") == 0) ap_exec_cmd(app, AP_CMD_STYLE_ITALIC);
        else if (fw_strcasecmp(a1, "UNDERLINE") == 0) ap_exec_cmd(app, AP_CMD_STYLE_UNDER);
        else if (fw_strcasecmp(a1, "STRIKE") == 0) ap_exec_cmd(app, AP_CMD_STYLE_STRIKE);
        else return AP_REXX_ERROR;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "ALIGN") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (!sel || sel->type != AP_BOX_TEXT || !a1[0]) return AP_REXX_ERROR;
        if (fw_strcasecmp(a1, "LEFT") == 0) ap_exec_cmd(app, AP_CMD_ALIGN_LEFT);
        else if (fw_strcasecmp(a1, "CENTER") == 0 || fw_strcasecmp(a1, "CENTRE") == 0) ap_exec_cmd(app, AP_CMD_ALIGN_CENTER);
        else if (fw_strcasecmp(a1, "RIGHT") == 0) ap_exec_cmd(app, AP_CMD_ALIGN_RIGHT);
        else if (fw_strcasecmp(a1, "JUSTIFY") == 0) ap_exec_cmd(app, AP_CMD_ALIGN_JUSTIFY);
        else return AP_REXX_ERROR;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "LEADING") == 0) {
        int ld;
        next_tok(p, a1, sizeof(a1));
        ld = atoi(a1);
        if (!sel || sel->type != AP_BOX_TEXT || ld < 0 || ld > 2000) return AP_REXX_ERROR;
        sel->leading_dp = (uint16_t)ld;
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "TEXTCOLOR") == 0 || fw_strcasecmp(verb, "TEXTCOLOUR") == 0) {
        uint8_t col;
        next_tok(p, a1, sizeof(a1));
        if (!sel || sel->type != AP_BOX_TEXT || !parse_color_arg(a1, &col)) return AP_REXX_ERROR;
        sel->attr.color = col;
        app->doc.modified = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "STYLETAG") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (fw_strcasecmp(a1, "BODY") == 0) ap_exec_cmd(app, AP_CMD_TAG_BODY);
        else if (fw_strcasecmp(a1, "HEADLINE") == 0) ap_exec_cmd(app, AP_CMD_TAG_HEADLINE);
        else if (fw_strcasecmp(a1, "SUBHEAD") == 0) ap_exec_cmd(app, AP_CMD_TAG_SUBHEAD);
        else if (fw_strcasecmp(a1, "CAPTION") == 0) ap_exec_cmd(app, AP_CMD_TAG_CAPTION);
        else if (fw_strcasecmp(a1, "QUOTE") == 0) ap_exec_cmd(app, AP_CMD_TAG_QUOTE);
        else return AP_REXX_ERROR;
        return AP_REXX_OK;
    }

    /* ---- Clipboard, Undo & DataTypes Import ---- */
    if (fw_strcasecmp(verb, "CUT") == 0)   { ap_exec_cmd(app, AP_CMD_CUT);   return AP_REXX_OK; }
    if (fw_strcasecmp(verb, "COPY") == 0)  { ap_exec_cmd(app, AP_CMD_COPY);  return AP_REXX_OK; }
    if (fw_strcasecmp(verb, "PASTE") == 0) {
        next_tok(p, a1, sizeof(a1));
        ap_exec_cmd(app, fw_strcasecmp(a1, "PLAIN") == 0 ? AP_CMD_PASTE_PLAIN : AP_CMD_PASTE);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "CLIPUNIT") == 0) {
        next_tok(p, a1, sizeof(a1));
        int u = atoi(a1);
        if (u < 0 || u > 9) return AP_REXX_ERROR;
        app->prefs.clip_unit = u;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "UNDO") == 0) { ap_exec_cmd(app, AP_CMD_UNDO); return AP_REXX_OK; }
    if (fw_strcasecmp(verb, "IMPORT") == 0) {
        extract_rest(p, a1, sizeof(a1));
        if (!a1[0] || !ap_dt_import_any(app, a1, err, sizeof(err))) return AP_REXX_ERROR;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "IMPORTGFX") == 0) {
        uint32_t *argb = NULL; uint8_t *ilbm = NULL; size_t ilen = 0; int w = 0, h = 0;
        extract_rest(p, a1, sizeof(a1));
        if (!pg || !a1[0] || !ap_dt_import_graphic(app, a1, &argb, &w, &h, &ilbm, &ilen, err, sizeof(err)))
            return AP_REXX_ERROR;
        ApBox *b = (sel && sel->type == AP_BOX_GRAPHIC)
                   ? sel
                   : ap_page_add_box(&app->doc, pg, AP_BOX_GRAPHIC, pg->margin_l + 180, pg->margin_t + 180, 2400, 1800);
        if (!b) { free(argb); free(ilbm); return AP_REXX_FATAL; }
        free(b->argb); free(b->ilbm_raw);
        b->argb = argb; b->img_w = w; b->img_h = h;
        b->ilbm_raw = ilbm; b->ilbm_raw_len = ilen;
        fw_strlcpy(b->img_path, a1, sizeof(b->img_path));
        app->doc.sel_box_id = b->id;
        app->dirty_render = 1;
        snprintf(a2, sizeof(a2), "%u", (unsigned)b->id);
        set_res(result_out, result_cap, a2);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "IMPORTTEXT") == 0) {
        char *txt = NULL; size_t tlen = 0;
        extract_rest(p, a1, sizeof(a1));
        if (!pg || !a1[0] || !ap_dt_import_text(app, a1, &txt, &tlen, err, sizeof(err))) return AP_REXX_ERROR;
        ApBox *b = (sel && sel->type == AP_BOX_TEXT)
                   ? sel
                   : ap_page_add_box(&app->doc, pg, AP_BOX_TEXT, pg->margin_l, pg->margin_t + 360, 3200, 3600);
        if (b) { ap_box_set_text(b, txt, (int)tlen); app->doc.sel_box_id = b->id; }
        free(txt);
        app->dirty_render = 1;
        return b ? AP_REXX_OK : AP_REXX_FATAL;
    }

    /* ---- Export & Publishing ---- */
    if (fw_strcasecmp(verb, "EXPORTPDF") == 0) {
        int scope = AP_PDF_WHOLE_DOC;
        p = next_tok(p, a1, sizeof(a1));
        next_tok(p, a2, sizeof(a2));
        if (!a1[0]) return AP_REXX_ERROR;
        if (fw_strcasecmp(a2, "PAGE") == 0 || fw_strcasecmp(a2, "SHEET") == 0) scope = AP_PDF_CUR_PAGE;
        else if (fw_strcasecmp(a2, "SEL") == 0 || fw_strcasecmp(a2, "SELECTION") == 0) scope = AP_PDF_SELECTION;
        if (!ap_export_pdf(&app->doc, a1, scope, err, sizeof(err))) return AP_REXX_ERROR;
        ap_set_status(app, "Exported PDF: %s", a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "EXPORTDOCX") == 0) {
        extract_rest(p, a1, sizeof(a1));
        if (!a1[0] || !ap_export_docx(&app->doc, a1, err, sizeof(err))) return AP_REXX_ERROR;
        ap_set_status(app, "Exported Word: %s", a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "EXPORTRTF") == 0) {
        extract_rest(p, a1, sizeof(a1));
        if (!a1[0] || !ap_export_rtf(&app->doc, a1, err, sizeof(err))) return AP_REXX_ERROR;
        ap_set_status(app, "Exported RTF: %s", a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "EXPORTDT") == 0) {
        extract_rest(p, a1, sizeof(a1));
        if (!a1[0] || !ap_dt_export_graphic(app, sel, a1, err, sizeof(err))) return AP_REXX_ERROR;
        ap_set_status(app, "Exported DataType: %s", a1);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "SCREENSHOT") == 0) {
        extract_rest(p, a1, sizeof(a1));
        if (!a1[0]) return AP_REXX_ERROR;
        ap_render_app(app);
        if (!ap_export_ppm(app->fb, app->fb_w, app->fb_h, a1)) return AP_REXX_ERROR;
        return AP_REXX_OK;
    }

    /* ---- View, Scaling & Toolbars ---- */
    if (fw_strcasecmp(verb, "ZOOM") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (fw_strcasecmp(a1, "FITWIDTH") == 0 || fw_strcasecmp(a1, "FW") == 0) ap_exec_cmd(app, AP_CMD_VIEW_FIT_WIDTH);
        else if (fw_strcasecmp(a1, "FITPAGE") == 0 || fw_strcasecmp(a1, "FP") == 0) ap_exec_cmd(app, AP_CMD_VIEW_FIT_PAGE);
        else if (fw_strcasecmp(a1, "FITSEL") == 0 || fw_strcasecmp(a1, "FS") == 0) ap_exec_cmd(app, AP_CMD_VIEW_FIT_SEL);
        else if (fw_strcasecmp(a1, "IN") == 0) ap_exec_cmd(app, AP_CMD_ZOOM_IN);
        else if (fw_strcasecmp(a1, "OUT") == 0) ap_exec_cmd(app, AP_CMD_ZOOM_OUT);
        else {
            int z = atoi(a1);
            if (z < 25 || z > 400) return AP_REXX_ERROR;
            ap_zoom_around(app, z, app->win_w / 2, app->win_h / 2);
        }
        snprintf(a2, sizeof(a2), "%d", app->zoom_pct);
        set_res(result_out, result_cap, a2);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "DPI") == 0) {
        next_tok(p, a1, sizeof(a1));
        int d = atoi(a1);
        if (d < 36 || d > 288) return AP_REXX_ERROR;
        app->prefs.dpi = d;
        if (app->fit_mode != 0) ap_compute_fit_zoom(app);
        else ap_clamp_scroll(app);
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "ASPECT") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (strcmp(a1, "2:1") == 0 || fw_strcasecmp(a1, "ON") == 0) app->prefs.aspect_2x = 1;
        else if (strcmp(a1, "1:1") == 0 || fw_strcasecmp(a1, "OFF") == 0) app->prefs.aspect_2x = 0;
        else return AP_REXX_ERROR;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "GRID") == 0) {
        next_tok(p, a1, sizeof(a1));
        app->prefs.show_grid = (fw_strcasecmp(a1, "OFF") == 0) ? 0 : 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "SNAP") == 0) {
        next_tok(p, a1, sizeof(a1));
        app->prefs.snap_grid = (fw_strcasecmp(a1, "OFF") == 0) ? 0 : 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "RULERS") == 0) {
        next_tok(p, a1, sizeof(a1));
        app->prefs.show_rulers = (fw_strcasecmp(a1, "OFF") == 0) ? 0 : 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "TAB") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (fw_strcasecmp(a1, "FILE") == 0) app->prefs.active_tab = AP_TAB_FILE;
        else if (fw_strcasecmp(a1, "TOOLS") == 0) app->prefs.active_tab = AP_TAB_TOOLS;
        else if (fw_strcasecmp(a1, "TYPE") == 0) app->prefs.active_tab = AP_TAB_TYPE;
        else if (fw_strcasecmp(a1, "INSERT") == 0 || fw_strcasecmp(a1, "INS") == 0) app->prefs.active_tab = AP_TAB_INSERT;
        else return AP_REXX_ERROR;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "TOOLBARS") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (fw_strcasecmp(a1, "TABBED") == 0) app->prefs.tabbed_toolbars = 1;
        else if (fw_strcasecmp(a1, "STACKED") == 0) app->prefs.tabbed_toolbars = 0;
        else return AP_REXX_ERROR;
        app->dirty_chrome = 1;
        app->dirty_render = 1;
        return AP_REXX_OK;
    }

    /* ---- UK English Spell Checker ---- */
    if (fw_strcasecmp(verb, "SPELLMODE") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (fw_strcasecmp(a1, "LIVE") == 0) {
            app->prefs.live_spell = 1;
        } else if (fw_strcasecmp(a1, "POST") == 0 || fw_strcasecmp(a1, "MANUAL") == 0) {
            app->prefs.live_spell = 0;
            app->spell_marks_active = 0;
        } else if (!a1[0]) {
            set_res(result_out, result_cap, app->prefs.live_spell ? "LIVE" : "POST");
            return AP_REXX_OK;
        } else return AP_REXX_ERROR;
        app->dirty_render = 1;
        set_res(result_out, result_cap, app->prefs.live_spell ? "LIVE" : "POST");
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "SPELLCHECK") == 0) {
        int errs = ap_spell_count_document_errors(&app->doc);
        app->spell_marks_active = 1;
        app->dirty_render = 1;
        snprintf(a1, sizeof(a1), "%d", errs);
        set_res(result_out, result_cap, a1);
        ap_set_status(app, "ARexx UK Spell Check: %d issue(s)", errs);
        return AP_REXX_OK;
    }
    if (fw_strcasecmp(verb, "SPELLWORD") == 0) {
        next_tok(p, a1, sizeof(a1));
        if (!a1[0]) return AP_REXX_ERROR;
        if (ap_spell_check_word(a1, (int)strlen(a1))) {
            set_res(result_out, result_cap, "OK");
            return AP_REXX_OK;
        } else {
            char suggs[5][48];
            char buf[256] = "ERR:";
            int n = ap_spell_suggest(a1, suggs, 5), i;
            size_t pos = 4;
            for (i = 0; i < n && pos + 50 < sizeof(buf); i++) {
                pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "%s%s", i ? "," : "", suggs[i]);
            }
            set_res(result_out, result_cap, buf);
            return AP_REXX_WARN;
        }
    }
    if (fw_strcasecmp(verb, "SPELLLEARN") == 0) {
        char udict[256];
        next_tok(p, a1, sizeof(a1));
        if (!a1[0]) return AP_REXX_ERROR;
        snprintf(udict, sizeof(udict), "%s/User.dict",
                 app->prefs.dict_drawer[0] ? app->prefs.dict_drawer : "Dictionaries");
        return ap_spell_learn_word(a1, udict) ? AP_REXX_OK : AP_REXX_ERROR;
    }
    if (fw_strcasecmp(verb, "SPELLCLEAR") == 0) {
        ap_exec_cmd(app, AP_CMD_SPELL_CLEAR);
        return AP_REXX_OK;
    }

    ap_set_status(app, "Unknown ARexx command: %s", verb);
    return AP_REXX_ERROR;
}

/* ==================== Built-in ARexx Script Runner ==================== */

typedef struct ApRexxVar {
    char name[32];
    char val[256];
} ApRexxVar;

static void rexx_set_var(ApRexxVar *vars, int *count, const char *name, const char *val)
{
    int i;
    for (i = 0; i < *count; i++) {
        if (fw_strcasecmp(vars[i].name, name) == 0) {
            fw_strlcpy(vars[i].val, val, sizeof(vars[i].val));
            return;
        }
    }
    if (*count < 32) {
        fw_strlcpy(vars[*count].name, name, sizeof(vars[*count].name));
        fw_strlcpy(vars[*count].val, val, sizeof(vars[*count].val));
        (*count)++;
    }
}

static const char *rexx_get_var(const ApRexxVar *vars, int count, const char *name)
{
    int i;
    for (i = 0; i < count; i++) {
        if (fw_strcasecmp(vars[i].name, name) == 0) return vars[i].val;
    }
    return NULL;
}

/* Expand ARexx string concatenation: 'SELECTBOX ' || boxid  or  'ADDBOX TEXT ...' */
static void eval_rexx_expr(const char *line, const ApRexxVar *vars, int vcount, char *out, size_t cap)
{
    const char *p = skip_ws(line);
    size_t o = 0;
    while (*p && o + 1 < cap) {
        if (*p == '\'' || *p == '"') {
            char q = *p++;
            while (*p && *p != q && o + 1 < cap) out[o++] = *p++;
            if (*p == q) p++;
        } else if (p[0] == '|' && p[1] == '|') {
            p += 2;
        } else if (*p == ' ' || *p == '\t') {
            while (*p == ' ' || *p == '\t') p++;
            /* Keep single space between unquoted tokens unless next is || */
            if (*p && !(p[0] == '|' && p[1] == '|') && o > 0 && out[o - 1] != ' ' && o + 1 < cap) {
                out[o++] = ' ';
            }
        } else {
            char tok[64];
            size_t t = 0;
            while (*p && *p != ' ' && *p != '\t' && *p != '\'' && *p != '"' && !(p[0] == '|' && p[1] == '|')) {
                if (t + 1 < sizeof(tok)) tok[t++] = *p;
                p++;
            }
            tok[t] = '\0';
            const char *v = rexx_get_var(vars, vcount, tok);
            const char *src = v ? v : tok;
            while (*src && o + 1 < cap) out[o++] = *src++;
        }
    }
    while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '\t' || out[o - 1] == '\r' || out[o - 1] == '\n')) o--;
    out[o] = '\0';
}

int ap_rexx_exec_file(ApApp *app, const char *path, char *err, size_t err_cap)
{
    FILE *fp;
    char raw[512];
    int in_comment = 0;
    int line_no = 0;
    int last_rc = 0;
    char last_res[512] = "";
    ApRexxVar vars[32];
    int vcount = 0;

    if (!app || !path || !path[0]) {
        if (err) fw_strlcpy(err, "Missing ARexx script path", err_cap);
        return 0;
    }

    /* If running on AmigaOS with native RexxMast dispatcher, delegate first */
    if (app->plat_rexx_exec && app->plat_rexx_exec(app, path)) {
        return 1;
    }

    fp = fopen(path, "rb");
    if (!fp) {
        if (err) snprintf(err, err_cap, "Cannot open ARexx script '%s'", path);
        return 0;
    }

    rexx_set_var(vars, &vcount, "RC", "0");
    rexx_set_var(vars, &vcount, "RESULT", "");

    while (fgets(raw, sizeof(raw), fp)) {
        char clean[512];
        size_t i = 0, o = 0, rlen = strlen(raw);
        line_no++;

        /* Strip ARexx block comments */
        while (i < rlen && o + 1 < sizeof(clean)) {
            if (!in_comment && raw[i] == '/' && raw[i + 1] == '*') {
                in_comment = 1; i += 2; continue;
            }
            if (in_comment) {
                if (raw[i] == '*' && raw[i + 1] == '/') { in_comment = 0; i += 2; }
                else i++;
                continue;
            }
            if (raw[i] != '\r' && raw[i] != '\n') clean[o++] = raw[i];
            i++;
        }
        clean[o] = '\0';

        const char *p = skip_ws(clean);
        if (!*p) continue;

        /* Skip standard ARexx directives */
        if (fw_strncasecmp(p, "OPTIONS ", 8) == 0) continue;
        if (fw_strncasecmp(p, "ADDRESS ", 8) == 0) continue;
        if (fw_strcasecmp(p, "EXIT") == 0 || fw_strncasecmp(p, "EXIT ", 5) == 0) break;

        if (fw_strncasecmp(p, "SAY ", 4) == 0) {
            char msg[512];
            eval_rexx_expr(p + 4, vars, vcount, msg, sizeof(msg));
            printf("[ARexx] %s\n", msg);
            ap_set_status(app, "%s", msg);
            continue;
        }

        /* Simple variable assignment: name = expr */
        {
            const char *eq = strchr(p, '=');
            if (eq && eq > p && p[0] != '\'' && p[0] != '"') {
                const char *q = p;
                int valid_id = isalpha((unsigned char)*q) || *q == '_';
                while (q < eq && *q != ' ' && *q != '\t') {
                    if (!isalnum((unsigned char)*q) && *q != '_' && *q != '.') { valid_id = 0; break; }
                    q++;
                }
                while (q < eq && (*q == ' ' || *q == '\t')) q++;
                if (valid_id && q == eq) {
                    char vname[32], vval[256];
                    size_t nlen = 0;
                    const char *k = p;
                    while (k < eq && *k != ' ' && *k != '\t' && nlen + 1 < sizeof(vname)) vname[nlen++] = *k++;
                    vname[nlen] = '\0';
                    eval_rexx_expr(eq + 1, vars, vcount, vval, sizeof(vval));
                    rexx_set_var(vars, &vcount, vname, vval);
                    continue;
                }
            }
        }

        /* Command line: evaluate ARexx quotes/concatenation and dispatch to AiPage host */
        {
            char cmd[512];
            char rc_s[16];
            eval_rexx_expr(p, vars, vcount, cmd, sizeof(cmd));
            if (!cmd[0]) continue;
            last_rc = ap_rexx_dispatch(app, cmd, last_res, sizeof(last_res));
            snprintf(rc_s, sizeof(rc_s), "%d", last_rc);
            rexx_set_var(vars, &vcount, "RC", rc_s);
            rexx_set_var(vars, &vcount, "RESULT", last_res);
            if (last_rc >= AP_REXX_ERROR) {
                if (err) snprintf(err, err_cap, "ARexx error (RC=%d) at line %d: %s", last_rc, line_no, cmd);
                fclose(fp);
                return 0;
            }
        }
    }

    fclose(fp);
    return 1;
}
