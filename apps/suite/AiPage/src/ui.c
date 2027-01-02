#include "ap.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ap_set_status(ApApp *app, const char *fmt, ...)
{
    va_list ap;
    if (!app || !fmt) return;
    va_start(ap, fmt);
    vsnprintf(app->status_msg, sizeof(app->status_msg), fmt, ap);
    va_end(ap);
    app->dirty_render = 1;
}

void ap_app_init(ApApp *app)
{
    memset(app, 0, sizeof(*app));
    ap_prefs_defaults(&app->prefs);
    ap_doc_init(&app->doc);
    app->win_w = 960;
    app->win_h = 680;
    app->zoom_pct = 100;
    app->fit_mode = 0;
    app->active_tool = AP_TOOL_POINTER;
    app->opts.use_toolbar = 1;
    app->opts.use_winmenu = 1;
    app->opts.aspect_override = -1;
    app->opts.tabbed_override = -1;
    app->opts.initial_tab = -1;
    app->opts.spell_override = -1;
    app->running = 1;
    app->dirty_render = 1;
    app->dirty_chrome = 1;
    fw_strlcpy(app->rexx_port_name, "AIPAGE.1", sizeof(app->rexx_port_name));
    fw_strlcpy(app->status_msg, "Ready - AiPage 2.0 (Amiga 68060)", sizeof(app->status_msg));
}

void ap_app_free(ApApp *app)
{
    if (!app) return;
    ap_doc_free(&app->doc);
    free(app->fb);
    app->fb = NULL;
}

void ap_clamp_scroll(ApApp *app)
{
    const ApPage *pg;
    int view_w, view_h, pw, ph, max_x, max_y;
    if (!app) return;
    pg = ap_doc_active_page_c(&app->doc);
    if (!pg) return;
    view_w = app->win_w - app->ruler_w - 12;
    view_h = app->win_h - app->toolbar_h - app->ruler_h - app->status_h - 12;
    pw = ap_dp_to_px_x(app, pg->width_dp);
    ph = ap_dp_to_px_y(app, pg->height_dp);
    max_x = (pw + 40 > view_w) ? (pw + 40 - view_w) : 0;
    max_y = (ph + 40 > view_h) ? (ph + 40 - view_h) : 0;
    if (app->scroll_x < 0) app->scroll_x = 0;
    if (app->scroll_y < 0) app->scroll_y = 0;
    if (app->scroll_x > max_x) app->scroll_x = max_x;
    if (app->scroll_y > max_y) app->scroll_y = max_y;
}

void ap_compute_fit_zoom(ApApp *app)
{
    const ApPage *pg = ap_doc_active_page_c(&app->doc);
    int view_w, view_h, dx, dy, z;
    if (!pg) return;
    dx = ap_eff_dpi_x(app);
    dy = ap_eff_dpi_y(app);
    view_w = app->win_w - app->ruler_w - 52;
    view_h = app->win_h - app->toolbar_h - app->ruler_h - app->status_h - 44;
    if (view_w < 120) view_w = 120;
    if (view_h < 120) view_h = 120;

    if (app->fit_mode == 3) {
        const ApBox *sel = ap_doc_selected_box(&app->doc);
        if (sel && sel->w > 60 && sel->h > 60) {
            int zw = (int)((int64_t)view_w * 72000LL / ((int64_t)sel->w * dx));
            int zh = (int)((int64_t)view_h * 72000LL / ((int64_t)sel->h * dy));
            z = zw < zh ? zw : zh;
        } else {
            z = 100;
        }
    } else {
        int zw = (int)((int64_t)view_w * 72000LL / ((int64_t)pg->width_dp * dx));
        int zh = (int)((int64_t)view_h * 72000LL / ((int64_t)pg->height_dp * dy));
        z = (app->fit_mode == 2) ? (zw < zh ? zw : zh) : zw;
    }
    if (z < 25) z = 25;
    if (z > 400) z = 400;
    app->zoom_pct = z;
    if (app->fit_mode == 2) {
        app->scroll_x = 0;
        app->scroll_y = 0;
    }
    ap_clamp_scroll(app);
}

void ap_zoom_around(ApApp *app, int new_zoom, int anchor_mx, int anchor_my)
{
    int ox, oy;
    int32_t page_x_dp, page_y_dp;
    if (!app) return;
    if (new_zoom < 25) new_zoom = 25;
    if (new_zoom > 400) new_zoom = 400;
    ap_page_origin_px(app, &ox, &oy);
    page_x_dp = ap_px_to_dp_x(app, anchor_mx - ox);
    page_y_dp = ap_px_to_dp_y(app, anchor_my - oy);

    app->fit_mode = 0;
    app->zoom_pct = new_zoom;

    ap_page_origin_px(app, &ox, &oy);
    {
        int new_px_x = ox + ap_dp_to_px_x(app, page_x_dp);
        int new_px_y = oy + ap_dp_to_px_y(app, page_y_dp);
        app->scroll_x += (new_px_x - anchor_mx);
        app->scroll_y += (new_px_y - anchor_my);
    }
    ap_clamp_scroll(app);
    app->dirty_render = 1;
}

static int32_t snap_dp(const ApApp *app, int32_t v)
{
    if (!app->prefs.snap_grid || app->prefs.grid_dp <= 0) return v;
    int32_t g = app->prefs.grid_dp;
    return ((v + g / 2) / g) * g;
}

/* ==================== File Prompt Helper ==================== */

static void trigger_file_op(ApApp *app, int dlg_kind, int is_save,
                            const char *title, const char *dir, const char *def_file)
{
    char path[256];
    path[0] = '\0';
    if (app->plat_file_req &&
        app->plat_file_req(app, is_save, title, dir, def_file, path, sizeof(path)) && path[0]) {
        char err[160] = "";
        int ok = 0;
        if (dlg_kind == AP_DLG_OPEN) {
            ok = ap_aipg_load(&app->doc, path, err, sizeof(err));
            if (ok) { app->doc.sel_box_id = 0; app->doc.text_edit_active = 0; app->dirty_chrome = 1; }
        } else if (dlg_kind == AP_DLG_SAVE) {
            ok = ap_aipg_save(&app->doc, path, err, sizeof(err));
            if (ok) { fw_strlcpy(app->doc.filename, path, sizeof(app->doc.filename)); app->doc.modified = 0; app->dirty_chrome = 1; }
        } else if (dlg_kind == AP_DLG_EXPORT_PDF) {
            ok = ap_export_pdf(&app->doc, path, AP_PDF_WHOLE_DOC, err, sizeof(err));
        } else if (dlg_kind == AP_DLG_EXPORT_PDF_PAGE) {
            ok = ap_export_pdf(&app->doc, path, AP_PDF_CUR_PAGE, err, sizeof(err));
        } else if (dlg_kind == AP_DLG_EXPORT_PDF_SEL) {
            ok = ap_export_pdf(&app->doc, path, AP_PDF_SELECTION, err, sizeof(err));
        } else if (dlg_kind == AP_DLG_SAVE_DOCX) {
            ok = ap_export_docx(&app->doc, path, err, sizeof(err));
        } else if (dlg_kind == AP_DLG_SAVE_RTF) {
            ok = ap_export_rtf(&app->doc, path, err, sizeof(err));
        } else if (dlg_kind == AP_DLG_IMPORT_ANY) {
            ok = ap_dt_import_any(app, path, err, sizeof(err));
        } else if (dlg_kind == AP_DLG_IMPORT_GFX) {
            uint32_t *argb = NULL; uint8_t *ilbm = NULL; size_t ilen = 0; int w = 0, h = 0;
            if (ap_dt_import_graphic(app, path, &argb, &w, &h, &ilbm, &ilen, err, sizeof(err))) {
                ApPage *pg = ap_doc_active_page(&app->doc);
                ApBox *b = ap_doc_selected_box(&app->doc);
                ap_doc_push_undo(&app->doc);
                if (!b || b->type != AP_BOX_GRAPHIC) {
                    b = ap_page_add_box(&app->doc, pg, AP_BOX_GRAPHIC, pg->margin_l + 180, pg->margin_t + 180, 2400, 1800);
                }
                if (b) {
                    free(b->argb); free(b->ilbm_raw);
                    b->argb = argb; b->img_w = w; b->img_h = h;
                    b->ilbm_raw = ilbm; b->ilbm_raw_len = ilen;
                    fw_strlcpy(b->img_path, path, sizeof(b->img_path));
                    app->doc.sel_box_id = b->id;
                    ok = 1;
                } else { free(argb); free(ilbm); }
            }
        } else if (dlg_kind == AP_DLG_IMPORT_TEXT) {
            char *txt = NULL; size_t tlen = 0;
            if (ap_dt_import_text(app, path, &txt, &tlen, err, sizeof(err))) {
                ApPage *pg = ap_doc_active_page(&app->doc);
                ApBox *b = ap_doc_selected_box(&app->doc);
                ap_doc_push_undo(&app->doc);
                if (!b || b->type != AP_BOX_TEXT) {
                    b = ap_page_add_box(&app->doc, pg, AP_BOX_TEXT, pg->margin_l, pg->margin_t + 360, 3200, 3600);
                }
                if (b) { ap_box_set_text(b, txt, (int)tlen); app->doc.sel_box_id = b->id; ok = 1; }
                free(txt);
            }
        } else if (dlg_kind == AP_DLG_EXPORT_DT) {
            ok = ap_dt_export_graphic(app, ap_doc_selected_box(&app->doc), path, err, sizeof(err));
        } else if (dlg_kind == AP_DLG_OPEN_FONT) {
            int fid = fw_fonts_open_file(path);
            if (fid >= 0) {
                ApBox *b = ap_doc_selected_box(&app->doc);
                if (b && b->type == AP_BOX_TEXT) b->attr.font_id = (uint8_t)fid;
                ok = 1;
                ap_set_status(app, "Loaded font: %s", fw_fonts_name(fid));
                app->dirty_render = 1;
                return;
            }
            fw_strlcpy(err, "Unsupported or unreadable font file", sizeof(err));
        } else if (dlg_kind == AP_DLG_REXX_RUN) {
            ok = ap_rexx_exec_file(app, path, err, sizeof(err));
        }
        if (ok) ap_set_status(app, "%s: %s", title, path);
        else ap_set_status(app, "Error: %s", err[0] ? err : "Operation failed");
        app->dirty_render = 1;
        return;
    }
    /* Fallback built-in path modal */
    app->dlg_kind = dlg_kind;
    fw_strlcpy(app->dlg_input, def_file ? def_file : "", sizeof(app->dlg_input));
    app->dirty_render = 1;
}

/* ==================== Command Dispatcher ==================== */

void ap_exec_cmd(ApApp *app, int cmd)
{
    ApPage *pg;
    ApBox *sel;
    if (!app || cmd == AP_CMD_NONE) return;
    pg = ap_doc_active_page(&app->doc);
    sel = ap_doc_selected_box(&app->doc);

    switch (cmd) {
    /* ---- Project ---- */
    case AP_CMD_NEW:
        ap_doc_reset(&app->doc);
        app->dirty_chrome = 1;
        ap_set_status(app, "New document created");
        break;
    case AP_CMD_OPEN:
        trigger_file_op(app, AP_DLG_OPEN, 0, "Open AiPage Document", app->prefs.doc_drawer, "Untitled.aipg");
        break;
    case AP_CMD_SAVE:
        if (app->doc.filename[0] && strcmp(app->doc.filename, "Untitled.aipg") != 0) {
            char err[160] = "";
            if (ap_aipg_save(&app->doc, app->doc.filename, err, sizeof(err))) {
                app->doc.modified = 0;
                app->dirty_chrome = 1;
                ap_set_status(app, "Saved %s", app->doc.filename);
            } else {
                ap_set_status(app, "Save error: %s", err);
            }
            break;
        }
        /* fall through */
    case AP_CMD_SAVE_AS:
        trigger_file_op(app, AP_DLG_SAVE, 1, "Save AiPage (.aipg)", app->prefs.doc_drawer, app->doc.filename);
        break;
    case AP_CMD_SAVE_DOCX:
        trigger_file_op(app, AP_DLG_SAVE_DOCX, 1, "Save as Word (.docx)", app->prefs.doc_drawer, "AiPage_Export.docx");
        break;
    case AP_CMD_SAVE_RTF:
        trigger_file_op(app, AP_DLG_SAVE_RTF, 1, "Save as RTF (.rtf)", app->prefs.doc_drawer, "AiPage_Export.rtf");
        break;
    case AP_CMD_EXPORT_PDF_DOC:
        trigger_file_op(app, AP_DLG_EXPORT_PDF, 1, "Export Document PDF", app->prefs.doc_drawer, "AiPage_Doc.pdf");
        break;
    case AP_CMD_EXPORT_PDF_PAGE:
        trigger_file_op(app, AP_DLG_EXPORT_PDF_PAGE, 1, "Export Sheet PDF", app->prefs.doc_drawer, "AiPage_Sheet.pdf");
        break;
    case AP_CMD_EXPORT_PDF_SEL:
        trigger_file_op(app, AP_DLG_EXPORT_PDF_SEL, 1, "Export Selection PDF", app->prefs.doc_drawer, "AiPage_Selection.pdf");
        break;
    case AP_CMD_EXPORT_DT_IMG:
        trigger_file_op(app, AP_DLG_EXPORT_DT, 1, "Export Graphic (ILBM/BMP/DT)", app->prefs.gfx_drawer, "AiPage_Export.ilbm");
        break;
    case AP_CMD_EXPORT_DT_TXT: {
        char err[160] = "";
        if (ap_dt_export_text(&app->doc, "AiPage_Text.ftxt", err, sizeof(err))) {
            ap_set_status(app, "Exported IFF FTXT: AiPage_Text.ftxt");
        } else {
            ap_set_status(app, "Export text error: %s", err);
        }
        break;
    }
    case AP_CMD_IMPORT_ANY:
        trigger_file_op(app, AP_DLG_IMPORT_ANY, 0, "Import DataType / File", app->prefs.gfx_drawer, "");
        break;
    case AP_CMD_IMPORT_GFX:
        trigger_file_op(app, AP_DLG_IMPORT_GFX, 0, "Import Graphic (ILBM/PNG/BMP/DT)", app->prefs.gfx_drawer, "");
        break;
    case AP_CMD_IMPORT_TEXT:
        trigger_file_op(app, AP_DLG_IMPORT_TEXT, 0, "Import Text / Article (FTXT/TXT)", app->prefs.doc_drawer, "");
        break;
    case AP_CMD_REXX_RUN:
        trigger_file_op(app, AP_DLG_REXX_RUN, 0, "Run ARexx Macro (.rexx)", app->prefs.rexx_drawer, "");
        break;
    case AP_CMD_DOC_INFO:
        app->dlg_kind = AP_DLG_INFO;
        break;
    case AP_CMD_PRINT: {
        extern int ap_plat_print_doc(ApApp *app) __attribute__((weak));
        if (ap_plat_print_doc && ap_plat_print_doc(app)) break;
        trigger_file_op(app, AP_DLG_EXPORT_PDF, 1, "Print to PDF 1.4", app->prefs.doc_drawer, "AiPage_Print.pdf");
        break;
    }
    case AP_CMD_ABOUT:
        app->dlg_kind = AP_DLG_ABOUT;
        break;
    case AP_CMD_HELP:
        app->dlg_kind = AP_DLG_HELP;
        break;
    case AP_CMD_QUIT:
        app->running = 0;
        break;

    /* ---- Page ---- */
    case AP_CMD_PAGE_ADD:
        ap_doc_push_undo(&app->doc);
        ap_doc_add_page(&app->doc, app->doc.cur_page, 1);
        app->dirty_chrome = 1;
        ap_set_status(app, "Added Page %d", app->doc.cur_page + 1);
        break;
    case AP_CMD_PAGE_INSERT_BEFORE:
        ap_doc_push_undo(&app->doc);
        ap_doc_add_page(&app->doc, app->doc.cur_page - 1, 1);
        app->dirty_chrome = 1;
        ap_set_status(app, "Inserted Page %d", app->doc.cur_page + 1);
        break;
    case AP_CMD_PAGE_DELETE:
        if (app->doc.page_count > 1) {
            ap_doc_push_undo(&app->doc);
            ap_doc_delete_page(&app->doc, app->doc.cur_page);
            app->dirty_chrome = 1;
            ap_set_status(app, "Deleted page (now %d pages)", app->doc.page_count);
        }
        break;
    case AP_CMD_PAGE_FIRST:
        app->doc.edit_template = 0; app->doc.cur_page = 0; app->doc.sel_box_id = 0; app->doc.text_edit_active = 0;
        app->dirty_chrome = 1;
        break;
    case AP_CMD_PAGE_LAST:
        app->doc.edit_template = 0; app->doc.cur_page = app->doc.page_count - 1; app->doc.sel_box_id = 0; app->doc.text_edit_active = 0;
        app->dirty_chrome = 1;
        break;
    case AP_CMD_PAGE_PREV:
        app->doc.edit_template = 0;
        if (app->doc.cur_page > 0) app->doc.cur_page--;
        app->doc.sel_box_id = 0; app->doc.text_edit_active = 0;
        app->dirty_chrome = 1;
        break;
    case AP_CMD_PAGE_NEXT:
        app->doc.edit_template = 0;
        if (app->doc.cur_page < app->doc.page_count - 1) app->doc.cur_page++;
        app->doc.sel_box_id = 0; app->doc.text_edit_active = 0;
        app->dirty_chrome = 1;
        break;
    case AP_CMD_PAGE_GOTO:
        app->dlg_kind = AP_DLG_GOTO;
        snprintf(app->dlg_input, sizeof(app->dlg_input), "%d", app->doc.cur_page + 1);
        break;
    case AP_CMD_PAGE_SETUP:
        app->dlg_kind = AP_DLG_PAGE_SETUP;
        break;
    case AP_CMD_PAGE_MAKE_TMPL:
        ap_doc_make_template(&app->doc, ((app->doc.cur_page + 1) & 1) ? 1 : 2);
        ap_set_status(app, "Saved page as %s Template", ((app->doc.cur_page + 1) & 1) ? "Odd" : "Even");
        break;
    case AP_CMD_PAGE_EDIT_TMPL_ODD:
        app->doc.edit_template = 1; app->doc.sel_box_id = 0; app->dirty_chrome = 1;
        ap_set_status(app, "Editing Odd Template Page");
        break;
    case AP_CMD_PAGE_EDIT_TMPL_EVEN:
        app->doc.edit_template = 2; app->doc.sel_box_id = 0; app->dirty_chrome = 1;
        ap_set_status(app, "Editing Even Template Page");
        break;
    case AP_CMD_PAGE_EDIT_BODY:
        app->doc.edit_template = 0; app->doc.sel_box_id = 0; app->dirty_chrome = 1;
        ap_set_status(app, "Editing Body Page %d", app->doc.cur_page + 1);
        break;
    case AP_CMD_TOGGLE_RULERS: app->prefs.show_rulers = !app->prefs.show_rulers; break;
    case AP_CMD_TOGGLE_GRID:   app->prefs.show_grid   = !app->prefs.show_grid;   break;
    case AP_CMD_TOGGLE_GUIDES: app->prefs.show_guides = !app->prefs.show_guides; break;
    case AP_CMD_TOGGLE_SNAP:   app->prefs.snap_grid   = !app->prefs.snap_grid;   break;
    case AP_CMD_VIEW_25:  ap_zoom_around(app, 25,  app->win_w / 2, app->win_h / 2); break;
    case AP_CMD_VIEW_50:  ap_zoom_around(app, 50,  app->win_w / 2, app->win_h / 2); break;
    case AP_CMD_VIEW_75:  ap_zoom_around(app, 75,  app->win_w / 2, app->win_h / 2); break;
    case AP_CMD_VIEW_100: ap_zoom_around(app, 100, app->win_w / 2, app->win_h / 2); break;
    case AP_CMD_VIEW_125: ap_zoom_around(app, 125, app->win_w / 2, app->win_h / 2); break;
    case AP_CMD_VIEW_150: ap_zoom_around(app, 150, app->win_w / 2, app->win_h / 2); break;
    case AP_CMD_VIEW_200: ap_zoom_around(app, 200, app->win_w / 2, app->win_h / 2); break;
    case AP_CMD_VIEW_300: ap_zoom_around(app, 300, app->win_w / 2, app->win_h / 2); break;
    case AP_CMD_VIEW_400: ap_zoom_around(app, 400, app->win_w / 2, app->win_h / 2); break;
    case AP_CMD_VIEW_FIT_WIDTH: app->fit_mode = 1; ap_compute_fit_zoom(app); break;
    case AP_CMD_VIEW_FIT_PAGE:  app->fit_mode = 2; ap_compute_fit_zoom(app); break;
    case AP_CMD_VIEW_FIT_SEL:
        app->fit_mode = 3;
        ap_compute_fit_zoom(app);
        if (sel) {
            app->scroll_x = ap_dp_to_px_x(app, sel->x) - 24;
            app->scroll_y = ap_dp_to_px_y(app, sel->y) - 24;
            ap_clamp_scroll(app);
        }
        break;
    case AP_CMD_DPI_CYCLE: {
        static const int dpis[] = { 72, 96, 120, 144 };
        int k;
        if (app->prefs.aspect_2x) {
            app->prefs.aspect_2x = 0;
            app->prefs.dpi = 72;
        } else {
            for (k = 0; k < 4; k++) if (dpis[k] == app->prefs.dpi) break;
            if (k >= 3) { app->prefs.dpi = 96; app->prefs.aspect_2x = 1; }
            else app->prefs.dpi = dpis[k + 1];
        }
        if (app->fit_mode != 0) ap_compute_fit_zoom(app);
        else ap_clamp_scroll(app);
        ap_set_status(app, "Display Scaling: %d DPI%s", app->prefs.dpi,
                      app->prefs.aspect_2x ? " (AGA 2:1 Aspect)" : " (1:1)");
        break;
    }
    case AP_CMD_TOGGLE_ASPECT_2X:
        app->prefs.aspect_2x = !app->prefs.aspect_2x;
        if (app->fit_mode != 0) ap_compute_fit_zoom(app);
        else ap_clamp_scroll(app);
        ap_set_status(app, "AGA 2:1 Pixel Aspect: %s", app->prefs.aspect_2x ? "ON" : "OFF");
        break;
    case AP_CMD_ZOOM_IN: {
        static const int steps[] = { 25, 33, 50, 67, 75, 100, 125, 150, 200, 300, 400 };
        int k, target = 400;
        for (k = 0; k < 11; k++) {
            if (steps[k] > app->zoom_pct) { target = steps[k]; break; }
        }
        ap_zoom_around(app, target, app->win_w / 2, app->win_h / 2);
        break;
    }
    case AP_CMD_ZOOM_OUT: {
        static const int steps[] = { 25, 33, 50, 67, 75, 100, 125, 150, 200, 300, 400 };
        int k, target = 25;
        for (k = 10; k >= 0; k--) {
            if (steps[k] < app->zoom_pct) { target = steps[k]; break; }
        }
        ap_zoom_around(app, target, app->win_w / 2, app->win_h / 2);
        break;
    }

    /* ---- Box ---- */
    case AP_CMD_BOX_NEW_TEXT:
        ap_doc_push_undo(&app->doc);
        sel = ap_page_add_box(&app->doc, pg, AP_BOX_TEXT, pg->margin_l + 180, pg->margin_t + 360, 2600, 1400);
        if (sel) {
            ap_box_set_text(sel, "New editable text block.\nDouble-click to edit.", -1);
            app->doc.sel_box_id = sel->id;
            app->doc.text_edit_active = 1;
            app->doc.caret_pos = sel->text_len;
            ap_set_status(app, "Inserted Text Box #%u", sel->id);
        }
        break;
    case AP_CMD_BOX_NEW_GFX:
        ap_doc_push_undo(&app->doc);
        sel = ap_page_add_box(&app->doc, pg, AP_BOX_GRAPHIC, pg->margin_l + 360, pg->margin_t + 540, 2200, 1600);
        if (sel) {
            app->doc.sel_box_id = sel->id;
            ap_set_status(app, "Inserted Graphic Box #%u (use Import Graphic to place image)", sel->id);
        }
        break;
    case AP_CMD_BOX_NEW_RECT:
        ap_doc_push_undo(&app->doc);
        sel = ap_page_add_box(&app->doc, pg, AP_BOX_RECT, pg->margin_l + 360, pg->margin_t + 720, 1800, 1000);
        if (sel) app->doc.sel_box_id = sel->id;
        break;
    case AP_CMD_BOX_NEW_OVAL:
        ap_doc_push_undo(&app->doc);
        sel = ap_page_add_box(&app->doc, pg, AP_BOX_OVAL, pg->margin_l + 540, pg->margin_t + 720, 1600, 1200);
        if (sel) app->doc.sel_box_id = sel->id;
        break;
    case AP_CMD_BOX_NEW_LINE:
        ap_doc_push_undo(&app->doc);
        sel = ap_page_add_box(&app->doc, pg, AP_BOX_LINE, pg->margin_l, pg->margin_t + 900, 3600, 0);
        if (sel) app->doc.sel_box_id = sel->id;
        break;
    case AP_CMD_BOX_SHOW_ACTIVE:
        if (sel) {
            app->scroll_x = 0;
            app->scroll_y = ap_dp_to_px(app, sel->y) - 100;
            if (app->scroll_y < 0) app->scroll_y = 0;
            ap_set_status(app, "Active Box #%u", sel->id);
        }
        break;
    case AP_CMD_BOX_CLONE:
        if (sel) {
            ap_doc_push_undo(&app->doc);
            ApBox *cl = ap_page_clone_box(&app->doc, pg, sel->id);
            if (cl) ap_set_status(app, "Cloned Box #%u -> #%u", sel->id, cl->id);
        }
        break;
    case AP_CMD_BOX_DELETE:
        if (sel && !sel->locked) {
            ap_doc_push_undo(&app->doc);
            ap_page_delete_box(pg, sel->id);
            app->doc.sel_box_id = 0;
            app->doc.text_edit_active = 0;
            ap_set_status(app, "Deleted box");
        }
        break;
    case AP_CMD_BOX_ALTER:
        if (sel) app->dlg_kind = AP_DLG_BOX_ALTER;
        break;
    case AP_CMD_BOX_TO_FRONT:
        if (sel) { ap_doc_push_undo(&app->doc); ap_page_bring_to_front(pg, sel->id); }
        break;
    case AP_CMD_BOX_TO_BACK:
        if (sel) { ap_doc_push_undo(&app->doc); ap_page_send_to_back(pg, sel->id); }
        break;
    case AP_CMD_BOX_LOCK:
        if (sel) { sel->locked = !sel->locked; app->doc.modified = 1; }
        break;
    case AP_CMD_BOX_WRAP:
        if (sel) { sel->wrap_around = !sel->wrap_around; app->doc.modified = 1; }
        break;
    case AP_CMD_BOX_MOP:
        if (sel && !sel->locked) {
            ap_doc_push_undo(&app->doc);
            if (sel->type == AP_BOX_TEXT) ap_box_set_text(sel, "", 0);
            else if (sel->type == AP_BOX_GRAPHIC) { free(sel->argb); sel->argb = NULL; free(sel->ilbm_raw); sel->ilbm_raw = NULL; sel->img_w = sel->img_h = 0; }
            app->doc.caret_pos = 0;
            ap_set_status(app, "Mopped Box #%u contents", sel->id);
        }
        break;
    case AP_CMD_BOX_LINK:
        app->active_tool = AP_TOOL_LINK;
        app->link_source_id = sel ? sel->id : 0;
        ap_set_status(app, "Link Tool: click target Text Box");
        break;
    case AP_CMD_BOX_UNLINK:
        if (sel) { ap_doc_unlink_box(&app->doc, sel->id); ap_set_status(app, "Unlinked Box #%u", sel->id); }
        break;
    case AP_CMD_BOX_NEXT_LINK:
        if (sel && sel->next_link_id) app->doc.sel_box_id = sel->next_link_id;
        break;
    case AP_CMD_BOX_PREV_LINK:
        if (sel && sel->prev_link_id) app->doc.sel_box_id = sel->prev_link_id;
        break;
    case AP_CMD_BOX_BORDER_CYCLE:
        if (sel) {
            static const uint8_t bw[] = { 0, 5, 10, 20, 30 };
            int k = 0;
            for (k = 0; k < 5; k++) if (bw[k] == sel->border_w) break;
            sel->border_w = bw[(k + 1) % 5];
            app->doc.modified = 1;
        }
        break;
    case AP_CMD_BOX_FILL_CYCLE:
        if (sel) {
            if (sel->fill_col == AP_COL_NONE) sel->fill_col = AP_COL_WHITE;
            else if (sel->fill_col + 1 < AP_COL_COUNT) sel->fill_col++;
            else sel->fill_col = AP_COL_NONE;
            app->doc.modified = 1;
            ap_set_status(app, "Box Fill: %s", ap_color_name(sel->fill_col));
        }
        break;

    /* ---- Style / Typography ---- */
    case AP_CMD_FONT_OPEN:
        trigger_file_op(app, AP_DLG_OPEN_FONT, 0, "Open Outline/WB Font", app->prefs.font_drawer, "");
        break;
    case AP_CMD_FONT_PICKER:
        app->dlg_kind = AP_DLG_FONT_PICKER;
        app->dlg_sel_idx = sel ? sel->attr.font_id : 0;
        app->dlg_scroll = 0;
        break;
    case AP_CMD_FONT_WORKBENCH:
        if (app->plat_font_req) {
            char fname[128] = "";
            int fsz = 13;
            if (app->plat_font_req(app, fname, sizeof(fname), &fsz) && fname[0]) {
                int fid = fw_fonts_open_amiga(fname, fsz);
                if (fid >= 0) {
                    if (sel && sel->type == AP_BOX_TEXT) {
                        sel->attr.font_id = (uint8_t)fid;
                        if (fsz >= 6 && fsz <= 96) sel->attr.size_pt = (uint8_t)fsz;
                    }
                    ap_set_status(app, "Workbench Font: %s %dpt", fw_fonts_name(fid), fsz);
                }
            }
        } else {
            app->dlg_kind = AP_DLG_FONT_PICKER;
        }
        break;
    case AP_CMD_FONT_SERIF:   if (sel) sel->attr.font_id = AP_FONT_SOFTSERIF; break;
    case AP_CMD_FONT_SANS:    if (sel) sel->attr.font_id = AP_FONT_SOFTSANS;  break;
    case AP_CMD_FONT_TOPAZ:   if (sel) sel->attr.font_id = AP_FONT_TOPAZ;     break;
    case AP_CMD_FONT_COURIER: if (sel) sel->attr.font_id = AP_FONT_COURIER;   break;
    case AP_CMD_SIZE_DEC: if (sel && sel->attr.size_pt > 6)   sel->attr.size_pt -= 2; break;
    case AP_CMD_SIZE_INC: if (sel && sel->attr.size_pt < 120) sel->attr.size_pt += 2; break;
    case AP_CMD_SIZE_8:   if (sel) sel->attr.size_pt = 8;  break;
    case AP_CMD_SIZE_10:  if (sel) sel->attr.size_pt = 10; break;
    case AP_CMD_SIZE_12:  if (sel) sel->attr.size_pt = 12; break;
    case AP_CMD_SIZE_14:  if (sel) sel->attr.size_pt = 14; break;
    case AP_CMD_SIZE_18:  if (sel) sel->attr.size_pt = 18; break;
    case AP_CMD_SIZE_24:  if (sel) sel->attr.size_pt = 24; break;
    case AP_CMD_SIZE_36:  if (sel) sel->attr.size_pt = 36; break;
    case AP_CMD_SIZE_48:  if (sel) sel->attr.size_pt = 48; break;
    case AP_CMD_STYLE_PLAIN:  if (sel) sel->attr.style_flags = 0; break;
    case AP_CMD_STYLE_BOLD:   if (sel) sel->attr.style_flags ^= FW_STYLE_BOLD; break;
    case AP_CMD_STYLE_ITALIC: if (sel) sel->attr.style_flags ^= FW_STYLE_ITALIC; break;
    case AP_CMD_STYLE_UNDER:  if (sel) sel->attr.style_flags ^= FW_STYLE_UNDERLINE; break;
    case AP_CMD_STYLE_STRIKE: if (sel) sel->attr.style_flags ^= FW_STYLE_STRIKE; break;
    case AP_CMD_ALIGN_LEFT:    if (sel) sel->align = AP_ALIGN_LEFT;    break;
    case AP_CMD_ALIGN_CENTER:  if (sel) sel->align = AP_ALIGN_CENTER;  break;
    case AP_CMD_ALIGN_RIGHT:   if (sel) sel->align = AP_ALIGN_RIGHT;   break;
    case AP_CMD_ALIGN_JUSTIFY: if (sel) sel->align = AP_ALIGN_JUSTIFY; break;
    case AP_CMD_LEAD_DEC:
        if (sel) {
            if (sel->leading_dp == 0) sel->leading_dp = (uint16_t)(sel->attr.size_pt * 12);
            if (sel->leading_dp > 80) sel->leading_dp -= 10;
        }
        break;
    case AP_CMD_LEAD_INC:
        if (sel) {
            if (sel->leading_dp == 0) sel->leading_dp = (uint16_t)(sel->attr.size_pt * 12);
            if (sel->leading_dp < 960) sel->leading_dp += 10;
        }
        break;
    case AP_CMD_COLOR_CYCLE:
        if (sel) {
            sel->attr.color = (uint8_t)((sel->attr.color + 1) % AP_COL_COUNT);
            ap_set_status(app, "Text Color: %s", ap_color_name(sel->attr.color));
        }
        break;
    case AP_CMD_TAG_BODY:     if (sel) ap_box_apply_style_tag(&app->doc, sel, 0); break;
    case AP_CMD_TAG_HEADLINE: if (sel) ap_box_apply_style_tag(&app->doc, sel, 1); break;
    case AP_CMD_TAG_SUBHEAD:  if (sel) ap_box_apply_style_tag(&app->doc, sel, 2); break;
    case AP_CMD_TAG_CAPTION:  if (sel) ap_box_apply_style_tag(&app->doc, sel, 3); break;
    case AP_CMD_TAG_QUOTE:    if (sel) ap_box_apply_style_tag(&app->doc, sel, 4); break;

    /* ---- Edit ---- */
    case AP_CMD_UNDO:
        if (ap_doc_undo(&app->doc)) ap_set_status(app, "Undone");
        else ap_set_status(app, "Nothing to undo");
        break;
    case AP_CMD_CUT:   ap_clip_cut(app);   break;
    case AP_CMD_COPY:  ap_clip_copy(app);  break;
    case AP_CMD_PASTE: ap_clip_paste(app, 0); break;
    case AP_CMD_PASTE_PLAIN: ap_clip_paste(app, 1); break;
    case AP_CMD_CLIP_UNIT_CYCLE:
        app->prefs.clip_unit = (app->prefs.clip_unit + 1) % 10;
        ap_set_status(app, "Clipboard Unit: %d", app->prefs.clip_unit);
        break;
    case AP_CMD_CLIP_CLEAR: ap_clip_clear(app); break;
    case AP_CMD_SELECT_ALL:
        if (sel && sel->type == AP_BOX_TEXT && app->doc.text_edit_active) {
            app->doc.sel_anchor = 0;
            app->doc.caret_pos = sel->text_len;
        }
        break;
    case AP_CMD_FIND:
        app->dlg_kind = AP_DLG_FIND;
        app->dlg_input[0] = '\0';
        break;
    case AP_CMD_SPELL_CHECK: {
        int errs = ap_spell_count_document_errors(&app->doc);
        app->spell_marks_active = 1;
        if (errs == 0) {
            app->spell_has_hit = 0;
            app->dlg_kind = AP_DLG_NONE;
            ap_set_status(app, "UK English spell check: 0 errors (%d dict words)", ap_spell_dict_count());
        } else if (ap_spell_find_next(&app->doc, 0, 0, 0, &app->spell_hit)) {
            app->spell_has_hit = 1;
            app->doc.edit_template = 0;
            app->doc.cur_page = app->spell_hit.page_idx;
            app->doc.sel_box_id = app->spell_hit.box_id;
            app->dlg_kind = AP_DLG_SPELLER;
            app->dirty_chrome = 1;
            ap_set_status(app, "UK Spell Check: %d issue(s) found - '%s'", errs, app->spell_hit.word);
        }
        break;
    }
    case AP_CMD_SPELL_TOGGLE_LIVE:
        app->prefs.live_spell = !app->prefs.live_spell;
        if (!app->prefs.live_spell) app->spell_marks_active = 0;
        ap_set_status(app, "UK Spell: %s",
                      app->prefs.live_spell ? "Live (in-work checking)" : "Post-work (manual checking)");
        break;
    case AP_CMD_SPELL_CLEAR:
        app->spell_marks_active = 0;
        app->spell_has_hit = 0;
        if (app->dlg_kind == AP_DLG_SPELLER) app->dlg_kind = AP_DLG_NONE;
        ap_set_status(app, "Cleared spell check marks");
        break;
    case AP_CMD_INSERT_DATE:
        if (sel && sel->type == AP_BOX_TEXT) {
            char dbuf[64] = AP_DATE;
            if (app->plat_get_date_str) app->plat_get_date_str(dbuf, sizeof(dbuf));
            ap_doc_push_undo(&app->doc);
            ap_box_insert_text(sel, app->doc.text_edit_active ? app->doc.caret_pos : sel->text_len, dbuf, -1);
            app->doc.caret_pos += (int)strlen(dbuf);
        }
        break;
    case AP_CMD_INSERT_PAGENO:
        if (sel && sel->type == AP_BOX_TEXT) {
            ap_doc_push_undo(&app->doc);
            ap_box_insert_text(sel, app->doc.text_edit_active ? app->doc.caret_pos : sel->text_len, "%P", 2);
            app->doc.caret_pos += 2;
        }
        break;
    case AP_CMD_TOGGLE_GREEKING:
        app->prefs.text_greeking = app->prefs.text_greeking ? 0 : 5;
        break;

    /* ---- Tools ---- */
    case AP_CMD_TOOL_POINTER:  app->active_tool = AP_TOOL_POINTER;  app->doc.text_edit_active = 0; break;
    case AP_CMD_TOOL_TEXT:     app->active_tool = AP_TOOL_TEXT;     break;
    case AP_CMD_TOOL_BOX_TEXT: app->active_tool = AP_TOOL_BOX_TEXT; app->doc.text_edit_active = 0; break;
    case AP_CMD_TOOL_BOX_GFX:  app->active_tool = AP_TOOL_BOX_GFX;  app->doc.text_edit_active = 0; break;
    case AP_CMD_TOOL_LINE:     app->active_tool = AP_TOOL_LINE;     app->doc.text_edit_active = 0; break;
    case AP_CMD_TOOL_RECT:     app->active_tool = AP_TOOL_RECT;     app->doc.text_edit_active = 0; break;
    case AP_CMD_TOOL_OVAL:     app->active_tool = AP_TOOL_OVAL;     app->doc.text_edit_active = 0; break;
    case AP_CMD_TOOL_HAND:     app->active_tool = AP_TOOL_HAND;     app->doc.text_edit_active = 0; break;
    case AP_CMD_TOOL_MOP:      app->active_tool = AP_TOOL_MOP;      app->doc.text_edit_active = 0; break;
    case AP_CMD_TOOL_LINK:     app->active_tool = AP_TOOL_LINK;     app->link_source_id = sel ? sel->id : 0; break;

    /* ---- Toolbars ---- */
    case AP_CMD_TB_TABBED:
        app->prefs.tabbed_toolbars = !app->prefs.tabbed_toolbars;
        app->dirty_chrome = 1;
        break;
    case AP_CMD_TB_TAB_FILE:   app->prefs.active_tab = AP_TAB_FILE;   break;
    case AP_CMD_TB_TAB_TOOLS:  app->prefs.active_tab = AP_TAB_TOOLS;  break;
    case AP_CMD_TB_TAB_TYPE:   app->prefs.active_tab = AP_TAB_TYPE;   break;
    case AP_CMD_TB_TAB_INSERT: app->prefs.active_tab = AP_TAB_INSERT; break;
    case AP_CMD_TB_TOGGLE_FILE:   app->prefs.show_tb_file   = !app->prefs.show_tb_file;   app->dirty_chrome = 1; break;
    case AP_CMD_TB_TOGGLE_TOOLS:  app->prefs.show_tb_tools  = !app->prefs.show_tb_tools;  app->dirty_chrome = 1; break;
    case AP_CMD_TB_TOGGLE_TYPE:   app->prefs.show_tb_type   = !app->prefs.show_tb_type;   app->dirty_chrome = 1; break;
    case AP_CMD_TB_TOGGLE_INSERT: app->prefs.show_tb_insert = !app->prefs.show_tb_insert; app->dirty_chrome = 1; break;
    case AP_CMD_TB_SHOW_ALL:
        app->prefs.show_tb_file = app->prefs.show_tb_tools = app->prefs.show_tb_type = app->prefs.show_tb_insert = 1;
        app->dirty_chrome = 1;
        break;
    case AP_CMD_TB_HIDE_ALL:
        app->prefs.tabbed_toolbars = 0;
        app->prefs.show_tb_file = app->prefs.show_tb_tools = app->prefs.show_tb_type = app->prefs.show_tb_insert = 0;
        app->dirty_chrome = 1;
        break;
    }

    app->dirty_render = 1;
    if (app->dirty_chrome && app->plat_sync_chrome) {
        app->plat_sync_chrome(app);
        app->dirty_chrome = 0;
    }
}

/* ==================== Keyboard & Mouse Input ==================== */

static void advance_speller(ApApp *app, int sp, int sb, int soff)
{
    if (ap_spell_find_next(&app->doc, sp, sb, soff, &app->spell_hit)) {
        app->spell_has_hit = 1;
        app->doc.edit_template = 0;
        app->doc.cur_page = app->spell_hit.page_idx;
        app->doc.sel_box_id = app->spell_hit.box_id;
        app->dlg_kind = AP_DLG_SPELLER;
        ap_set_status(app, "UK Spell: '%s' (Page %d Box #%u)",
                      app->spell_hit.word, app->spell_hit.page_idx + 1, (unsigned)app->spell_hit.box_id);
    } else {
        app->spell_has_hit = 0;
        app->dlg_kind = AP_DLG_NONE;
        ap_set_status(app, "UK Spell Check complete: no errors remaining");
    }
    app->dirty_render = 1;
}

void ap_handle_key(ApApp *app, int key, char ch, uint32_t mods)
{
    ApBox *sel = ap_doc_selected_box(&app->doc);

    /* Dialog key handling */
    if (app->dlg_kind != AP_DLG_NONE) {
        if (key == AP_KEY_ESC) {
            app->dlg_kind = AP_DLG_NONE;
            app->dirty_render = 1;
            return;
        }
        if (app->dlg_kind == AP_DLG_SPELLER) {
            if (!app->spell_has_hit) {
                app->dlg_kind = AP_DLG_NONE;
                app->dirty_render = 1;
                return;
            }
            if (ch >= '1' && ch <= '5') {
                int idx = ch - '1';
                if (idx < app->spell_hit.sugg_count &&
                    app->spell_hit.page_idx >= 0 && app->spell_hit.page_idx < app->doc.page_count) {
                    ApPage *pg = &app->doc.pages[app->spell_hit.page_idx];
                    if (app->spell_hit.box_idx >= 0 && app->spell_hit.box_idx < pg->box_count) {
                        ApBox *b = &pg->boxes[app->spell_hit.box_idx];
                        char rep[48];
                        int rlen;
                        fw_strlcpy(rep, app->spell_hit.suggs[idx], sizeof(rep));
                        /* Preserve initial capitalisation */
                        if (isupper((unsigned char)app->spell_hit.word[0]) && islower((unsigned char)rep[0])) {
                            rep[0] = (char)toupper((unsigned char)rep[0]);
                        }
                        rlen = (int)strlen(rep);
                        ap_doc_push_undo(&app->doc);
                        ap_box_delete_range(b, app->spell_hit.offset, app->spell_hit.length);
                        ap_box_insert_text(b, app->spell_hit.offset, rep, rlen);
                        app->doc.modified = 1;
                        advance_speller(app, app->spell_hit.page_idx, app->spell_hit.box_idx,
                                        app->spell_hit.offset + rlen);
                        return;
                    }
                }
            } else if (ch == 'i' || ch == 'I') {
                ap_spell_ignore_word(app->spell_hit.word);
                advance_speller(app, app->spell_hit.page_idx, app->spell_hit.box_idx,
                                app->spell_hit.offset + app->spell_hit.length);
                return;
            } else if (ch == 'l' || ch == 'L') {
                char udict[256];
                snprintf(udict, sizeof(udict), "%s/User.dict",
                         app->prefs.dict_drawer[0] ? app->prefs.dict_drawer : "Dictionaries");
                ap_spell_learn_word(app->spell_hit.word, udict);
                advance_speller(app, app->spell_hit.page_idx, app->spell_hit.box_idx,
                                app->spell_hit.offset + app->spell_hit.length);
                return;
            } else if (ch == 'n' || ch == 'N' || key == AP_KEY_RETURN) {
                advance_speller(app, app->spell_hit.page_idx, app->spell_hit.box_idx,
                                app->spell_hit.offset + app->spell_hit.length);
                return;
            }
            app->dirty_render = 1;
            return;
        }
        if (app->dlg_kind == AP_DLG_FONT_PICKER) {
            int cnt = fw_fonts_count();
            if (key == AP_KEY_UP && app->dlg_sel_idx > 0) {
                app->dlg_sel_idx--;
                if (app->dlg_sel_idx < app->dlg_scroll) app->dlg_scroll = app->dlg_sel_idx;
            } else if (key == AP_KEY_DOWN && app->dlg_sel_idx + 1 < cnt) {
                app->dlg_sel_idx++;
                if (app->dlg_sel_idx >= app->dlg_scroll + 12) app->dlg_scroll = app->dlg_sel_idx - 11;
            } else if (key == AP_KEY_RETURN) {
                if (sel && sel->type == AP_BOX_TEXT) sel->attr.font_id = (uint8_t)app->dlg_sel_idx;
                app->dlg_kind = AP_DLG_NONE;
            } else if (ch == 'w' || ch == 'W') {
                app->dlg_kind = AP_DLG_NONE;
                ap_exec_cmd(app, AP_CMD_FONT_WORKBENCH);
                return;
            }
            app->dirty_render = 1;
            return;
        }
        if (app->dlg_kind == AP_DLG_PAGE_SETUP) {
            ApPage *pg = ap_doc_active_page(&app->doc);
            if (ch >= '1' && ch <= '6') pg->columns = ch - '0';
            else if (ch == 'l' || ch == 'L') { pg->width_dp = 6120; pg->height_dp = 7920; }
            else if (ch == 'a' || ch == 'A') { pg->width_dp = 5953; pg->height_dp = 8419; }
            else if (key == AP_KEY_RETURN) app->dlg_kind = AP_DLG_NONE;
            app->dirty_render = 1;
            return;
        }
        if (app->dlg_kind == AP_DLG_BOX_ALTER) {
            if (ch == 'b' || ch == 'B') ap_exec_cmd(app, AP_CMD_BOX_BORDER_CYCLE);
            else if (ch == 'f' || ch == 'F') ap_exec_cmd(app, AP_CMD_BOX_FILL_CYCLE);
            else if (ch == 'l' || ch == 'L') ap_exec_cmd(app, AP_CMD_BOX_LOCK);
            else if (ch == 'w' || ch == 'W') ap_exec_cmd(app, AP_CMD_BOX_WRAP);
            else if (key == AP_KEY_RETURN) app->dlg_kind = AP_DLG_NONE;
            app->dirty_render = 1;
            return;
        }
        if (app->dlg_kind == AP_DLG_ABOUT || app->dlg_kind == AP_DLG_HELP || app->dlg_kind == AP_DLG_INFO) {
            if (key == AP_KEY_RETURN) { app->dlg_kind = AP_DLG_NONE; app->dirty_render = 1; }
            return;
        }
        /* Text input dialogs */
        if (key == AP_KEY_BACKSPACE) {
            size_t n = strlen(app->dlg_input);
            if (n > 0) app->dlg_input[n - 1] = '\0';
        } else if (key == AP_KEY_RETURN) {
            int kind = app->dlg_kind;
            app->dlg_kind = AP_DLG_NONE;
            if (kind == AP_DLG_GOTO) {
                int p = atoi(app->dlg_input) - 1;
                if (p >= 0 && p < app->doc.page_count) {
                    app->doc.edit_template = 0; app->doc.cur_page = p; app->dirty_chrome = 1;
                }
            } else if (kind == AP_DLG_FIND && app->dlg_input[0]) {
                int p, j;
                for (p = 0; p < app->doc.page_count; p++) {
                    for (j = 0; j < app->doc.pages[p].box_count; j++) {
                        ApBox *b = &app->doc.pages[p].boxes[j];
                        if (b->type == AP_BOX_TEXT && b->text && strstr(b->text, app->dlg_input)) {
                            app->doc.edit_template = 0;
                            app->doc.cur_page = p;
                            app->doc.sel_box_id = b->id;
                            ap_set_status(app, "Found '%s' on Page %d Box #%u", app->dlg_input, p + 1, b->id);
                            app->dirty_render = 1;
                            return;
                        }
                    }
                }
                ap_set_status(app, "Not found: '%s'", app->dlg_input);
            } else if (app->dlg_input[0]) {
                char err[160] = "";
                int ok = 0;
                if (kind == AP_DLG_OPEN) ok = ap_aipg_load(&app->doc, app->dlg_input, err, sizeof(err));
                else if (kind == AP_DLG_SAVE) ok = ap_aipg_save(&app->doc, app->dlg_input, err, sizeof(err));
                else if (kind == AP_DLG_EXPORT_PDF) ok = ap_export_pdf(&app->doc, app->dlg_input, AP_PDF_WHOLE_DOC, err, sizeof(err));
                else if (kind == AP_DLG_EXPORT_PDF_PAGE) ok = ap_export_pdf(&app->doc, app->dlg_input, AP_PDF_CUR_PAGE, err, sizeof(err));
                else if (kind == AP_DLG_EXPORT_PDF_SEL) ok = ap_export_pdf(&app->doc, app->dlg_input, AP_PDF_SELECTION, err, sizeof(err));
                else if (kind == AP_DLG_SAVE_DOCX) ok = ap_export_docx(&app->doc, app->dlg_input, err, sizeof(err));
                else if (kind == AP_DLG_SAVE_RTF) ok = ap_export_rtf(&app->doc, app->dlg_input, err, sizeof(err));
                else if (kind == AP_DLG_IMPORT_ANY) ok = ap_dt_import_any(app, app->dlg_input, err, sizeof(err));
                else if (kind == AP_DLG_EXPORT_DT) ok = ap_dt_export_graphic(app, sel, app->dlg_input, err, sizeof(err));
                else if (kind == AP_DLG_OPEN_FONT) ok = (fw_fonts_open_file(app->dlg_input) >= 0);
                else if (kind == AP_DLG_REXX_RUN) ok = ap_rexx_exec_file(app, app->dlg_input, err, sizeof(err));
                ap_set_status(app, ok ? "Completed: %s" : "Error: %s", ok ? app->dlg_input : err);
            }
        } else if (ch >= 32 && ch < 127) {
            size_t n = strlen(app->dlg_input);
            if (n + 1 < sizeof(app->dlg_input)) { app->dlg_input[n] = ch; app->dlg_input[n + 1] = '\0'; }
        }
        app->dirty_render = 1;
        return;
    }

    /* Inline text editing inside selected text box */
    if (app->doc.text_edit_active && sel && sel->type == AP_BOX_TEXT && !sel->locked) {
        int is_shift = (mods & AP_MOD_SHIFT) != 0;
        if (key == AP_KEY_ESC) {
            app->doc.text_edit_active = 0;
            app->doc.sel_anchor = -1;
            app->dirty_render = 1;
            return;
        }
        if ((mods & (AP_MOD_CTRL | AP_MOD_AMIGA)) && ch) {
            char lc = (char)tolower((unsigned char)ch);
            if (lc == 'c') { ap_exec_cmd(app, AP_CMD_COPY); return; }
            if (lc == 'x') { ap_exec_cmd(app, AP_CMD_CUT); return; }
            if (lc == 'v') { ap_exec_cmd(app, AP_CMD_PASTE); return; }
            if (lc == 'a') { ap_exec_cmd(app, AP_CMD_SELECT_ALL); return; }
            if (lc == 'z') { ap_exec_cmd(app, AP_CMD_UNDO); return; }
            if (lc == 'b') { ap_exec_cmd(app, AP_CMD_STYLE_BOLD); return; }
            if (lc == 'i') { ap_exec_cmd(app, AP_CMD_STYLE_ITALIC); return; }
            if (lc == 'u') { ap_exec_cmd(app, AP_CMD_STYLE_UNDER); return; }
        }
        if (key == AP_KEY_LEFT) {
            if (is_shift) {
                if (app->doc.sel_anchor < 0) app->doc.sel_anchor = app->doc.caret_pos;
                if (app->doc.caret_pos > 0) app->doc.caret_pos--;
            } else {
                if (app->doc.sel_anchor >= 0 && app->doc.sel_anchor != app->doc.caret_pos) {
                    app->doc.caret_pos = app->doc.sel_anchor < app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
                } else if (app->doc.caret_pos > 0) {
                    app->doc.caret_pos--;
                }
                app->doc.sel_anchor = -1;
            }
        } else if (key == AP_KEY_RIGHT) {
            if (is_shift) {
                if (app->doc.sel_anchor < 0) app->doc.sel_anchor = app->doc.caret_pos;
                if (app->doc.caret_pos < sel->text_len) app->doc.caret_pos++;
            } else {
                if (app->doc.sel_anchor >= 0 && app->doc.sel_anchor != app->doc.caret_pos) {
                    app->doc.caret_pos = app->doc.sel_anchor > app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
                } else if (app->doc.caret_pos < sel->text_len) {
                    app->doc.caret_pos++;
                }
                app->doc.sel_anchor = -1;
            }
        } else if (key == AP_KEY_HOME || key == AP_KEY_UP) {
            if (is_shift) {
                if (app->doc.sel_anchor < 0) app->doc.sel_anchor = app->doc.caret_pos;
            } else app->doc.sel_anchor = -1;
            app->doc.caret_pos = 0;
        } else if (key == AP_KEY_END || key == AP_KEY_DOWN) {
            if (is_shift) {
                if (app->doc.sel_anchor < 0) app->doc.sel_anchor = app->doc.caret_pos;
            } else app->doc.sel_anchor = -1;
            app->doc.caret_pos = sel->text_len;
        } else if (key == AP_KEY_BACKSPACE) {
            if (app->doc.sel_anchor >= 0 && app->doc.sel_anchor != app->doc.caret_pos) {
                int s0 = app->doc.sel_anchor < app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
                int s1 = app->doc.sel_anchor > app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
                ap_box_delete_range(sel, s0, s1 - s0);
                app->doc.caret_pos = s0;
                app->doc.sel_anchor = -1;
                app->doc.modified = 1;
            } else if (app->doc.caret_pos > 0) {
                ap_box_delete_range(sel, app->doc.caret_pos - 1, 1);
                app->doc.caret_pos--;
                app->doc.modified = 1;
            }
        } else if (key == AP_KEY_DELETE) {
            if (app->doc.sel_anchor >= 0 && app->doc.sel_anchor != app->doc.caret_pos) {
                int s0 = app->doc.sel_anchor < app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
                int s1 = app->doc.sel_anchor > app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
                ap_box_delete_range(sel, s0, s1 - s0);
                app->doc.caret_pos = s0;
                app->doc.sel_anchor = -1;
                app->doc.modified = 1;
            } else if (app->doc.caret_pos < sel->text_len) {
                ap_box_delete_range(sel, app->doc.caret_pos, 1);
                app->doc.modified = 1;
            }
        } else if (key == AP_KEY_RETURN) {
            if (app->doc.sel_anchor >= 0 && app->doc.sel_anchor != app->doc.caret_pos) {
                int s0 = app->doc.sel_anchor < app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
                int s1 = app->doc.sel_anchor > app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
                ap_box_delete_range(sel, s0, s1 - s0);
                app->doc.caret_pos = s0;
                app->doc.sel_anchor = -1;
            }
            ap_box_insert_text(sel, app->doc.caret_pos, "\n", 1);
            app->doc.caret_pos++;
            app->doc.modified = 1;
        } else if (ch >= 32 && ch < 127) {
            if (app->doc.sel_anchor >= 0 && app->doc.sel_anchor != app->doc.caret_pos) {
                int s0 = app->doc.sel_anchor < app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
                int s1 = app->doc.sel_anchor > app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
                ap_box_delete_range(sel, s0, s1 - s0);
                app->doc.caret_pos = s0;
                app->doc.sel_anchor = -1;
            }
            ap_box_insert_text(sel, app->doc.caret_pos, &ch, 1);
            app->doc.caret_pos++;
            app->doc.modified = 1;
        }
        app->dirty_render = 1;
        return;
    }

    /* Box-mode keyboard shortcuts */
    if (key == AP_KEY_DELETE && sel) { ap_exec_cmd(app, AP_CMD_BOX_DELETE); return; }
    if (sel && !sel->locked) {
        int32_t nudge = (mods & AP_MOD_SHIFT) ? 180 : 36;
        if (key == AP_KEY_LEFT)  { sel->x -= nudge; app->doc.modified = 1; app->dirty_render = 1; return; }
        if (key == AP_KEY_RIGHT) { sel->x += nudge; app->doc.modified = 1; app->dirty_render = 1; return; }
        if (key == AP_KEY_UP)    { sel->y -= nudge; app->doc.modified = 1; app->dirty_render = 1; return; }
        if (key == AP_KEY_DOWN)  { sel->y += nudge; app->doc.modified = 1; app->dirty_render = 1; return; }
    }
    if (key == AP_KEY_PGUP) { ap_exec_cmd(app, AP_CMD_PAGE_PREV); return; }
    if (key == AP_KEY_PGDN) { ap_exec_cmd(app, AP_CMD_PAGE_NEXT); return; }
}

static int hit_resize_handle(const ApApp *app, const ApBox *b, int ox, int oy, int mx, int my)
{
    int bx = ox + ap_dp_to_px_x(app, b->x);
    int by = oy + ap_dp_to_px_y(app, b->y);
    int bw = ap_dp_to_px_x(app, b->w);
    int bh = ap_dp_to_px_y(app, b->h);
    int hx[8] = { bx, bx + bw / 2, bx + bw, bx + bw, bx + bw, bx + bw / 2, bx, bx };
    int hy[8] = { by, by, by, by + bh / 2, by + bh, by + bh, by + bh, by + bh / 2 };
    int i;
    for (i = 0; i < 8; i++) {
        if (mx >= hx[i] - 5 && mx <= hx[i] + 5 && my >= hy[i] - 5 && my <= hy[i] + 5) return i;
    }
    return -1;
}

void ap_handle_mouse_down(ApApp *app, int mx, int my, int button, int dbl_click, uint32_t mods)
{
    int i, ox, oy;
    ApPage *pg;
    ApBox *sel;
    (void)button; (void)mods;

    app->mouse_x = mx;
    app->mouse_y = my;

    if (app->dlg_kind != AP_DLG_NONE) return;

    /* Check toolbar & status bar buttons */
    for (i = 0; i < app->btn_count; i++) {
        const ApUiBtn *b = &app->btns[i];
        if (mx >= b->x && mx < b->x + b->w && my >= b->y && my < b->y + b->h) {
            ap_exec_cmd(app, b->cmd);
            return;
        }
    }

    if (my < app->toolbar_h + app->ruler_h || my >= app->win_h - app->status_h) return;

    /* Interactive scrollbar tracks (12px right & bottom) */
    if (mx >= app->win_w - 12 && my < app->win_h - app->status_h - 12) {
        app->drag.active = 1;
        app->drag.mode = 5; /* vertical scrollbar */
        app->drag.start_my = my;
        app->drag.orig_scroll_y = app->scroll_y;
        return;
    }
    if (my >= app->win_h - app->status_h - 12 && mx >= app->ruler_w && mx < app->win_w - 12) {
        app->drag.active = 1;
        app->drag.mode = 6; /* horizontal scrollbar */
        app->drag.start_mx = mx;
        app->drag.orig_scroll_x = app->scroll_x;
        return;
    }

    pg = ap_doc_active_page(&app->doc);
    ap_page_origin_px(app, &ox, &oy);
    int32_t dpx = ap_px_to_dp_x(app, mx - ox);
    int32_t dpy = ap_px_to_dp_y(app, my - oy);

    /* Hand Pan tool */
    if (app->active_tool == AP_TOOL_HAND) {
        app->drag.active = 1;
        app->drag.mode = 4;
        app->drag.start_mx = mx;
        app->drag.start_my = my;
        app->drag.orig_scroll_x = app->scroll_x;
        app->drag.orig_scroll_y = app->scroll_y;
        return;
    }

    /* Creation tools */
    if (app->active_tool == AP_TOOL_BOX_TEXT || app->active_tool == AP_TOOL_BOX_GFX ||
        app->active_tool == AP_TOOL_LINE || app->active_tool == AP_TOOL_RECT ||
        app->active_tool == AP_TOOL_OVAL) {
        app->drag.active = 1;
        app->drag.mode = 3;
        app->drag.start_mx = mx;
        app->drag.start_my = my;
        app->drag.orig_x = snap_dp(app, dpx);
        app->drag.orig_y = snap_dp(app, dpy);
        app->drag.cur_x = app->drag.orig_x;
        app->drag.cur_y = app->drag.orig_y;
        app->drag.cur_w = 0;
        app->drag.cur_h = 0;
        return;
    }

    /* Check resize handles of currently selected box */
    sel = ap_doc_selected_box(&app->doc);
    if (sel && !sel->locked && app->active_tool == AP_TOOL_POINTER) {
        int h = hit_resize_handle(app, sel, ox, oy, mx, my);
        if (h >= 0) {
            ap_doc_push_undo(&app->doc);
            app->drag.active = 1;
            app->drag.mode = 2;
            app->drag.handle = h;
            app->drag.start_mx = mx;
            app->drag.start_my = my;
            app->drag.orig_x = sel->x;
            app->drag.orig_y = sel->y;
            app->drag.orig_w = sel->w;
            app->drag.orig_h = sel->h;
            return;
        }
    }

    /* Hit test boxes top-to-bottom */
    ApBox *hit = NULL;
    for (i = pg->box_count - 1; i >= 0; i--) {
        ApBox *b = &pg->boxes[i];
        int32_t x0 = b->x, y0 = b->y, x1 = b->x + b->w, y1 = b->y + b->h;
        if (b->type == AP_BOX_LINE) {
            if (x1 < x0) { int32_t t = x0; x0 = x1; x1 = t; }
            if (y1 < y0) { int32_t t = y0; y0 = y1; y1 = t; }
            x0 -= 80; x1 += 80; y0 -= 80; y1 += 80;
        }
        if (dpx >= x0 && dpx <= x1 && dpy >= y0 && dpy <= y1) {
            hit = b;
            break;
        }
    }

    if (hit) {
        if (app->active_tool == AP_TOOL_MOP) {
            app->doc.sel_box_id = hit->id;
            ap_exec_cmd(app, AP_CMD_BOX_MOP);
            return;
        }
        if (app->active_tool == AP_TOOL_LINK) {
            if (app->link_source_id == 0) {
                app->link_source_id = hit->id;
                app->doc.sel_box_id = hit->id;
                ap_set_status(app, "Link source Box #%u - now click target Text Box", (unsigned)hit->id);
            } else if (ap_doc_link_boxes(&app->doc, app->link_source_id, hit->id)) {
                ap_set_status(app, "Linked Box #%u -> Box #%u", (unsigned)app->link_source_id, (unsigned)hit->id);
                app->link_source_id = 0;
                app->active_tool = AP_TOOL_POINTER;
            }
            app->dirty_render = 1;
            return;
        }

        if (app->active_tool != AP_TOOL_TEXT && !dbl_click) {
            ApPage *pg = ap_doc_active_page(&app->doc);
            if (mods & AP_MOD_SHIFT) {
                hit->selected = !hit->selected;
                app->doc.sel_box_id = hit->selected ? hit->id : 0;
                if (app->doc.sel_box_id == 0 && pg) {
                    for (int k = pg->box_count - 1; k >= 0; k--) {
                        if (pg->boxes[k].selected) { app->doc.sel_box_id = pg->boxes[k].id; break; }
                    }
                }
            } else {
                if (!hit->selected && pg) {
                    for (int k = 0; k < pg->box_count; k++) pg->boxes[k].selected = 0;
                    hit->selected = 1;
                }
                app->doc.sel_box_id = hit->id;
            }
        } else {
            ApPage *pg = ap_doc_active_page(&app->doc);
            if (pg) {
                for (int k = 0; k < pg->box_count; k++) pg->boxes[k].selected = 0;
            }
            hit->selected = 1;
            app->doc.sel_box_id = hit->id;
        }
        if ((app->active_tool == AP_TOOL_TEXT || dbl_click) && hit->type == AP_BOX_TEXT) {
            int est_pos = hit->text_len;
            if (hit->text && hit->text_len > 0) {
                int bx = ox + ap_dp_to_px_x(app, hit->x + hit->pad_dp);
                int by = oy + ap_dp_to_px_y(app, hit->y + hit->pad_dp);
                int cw = ap_dp_to_px_x(app, (hit->attr.size_pt > 0 ? hit->attr.size_pt * 10 : 120) * 6 / 10);
                int lh = ap_dp_to_px_y(app, (hit->leading_dp > 0 ? hit->leading_dp : 160));
                if (cw < 5) cw = 5;
                if (lh < 10) lh = 10;
                int target_row = (my - by) / lh;
                int target_col = (mx - bx) / cw;
                if (target_row < 0) target_row = 0;
                if (target_col < 0) target_col = 0;
                int r = 0, c = 0, idx = 0;
                while (idx < hit->text_len && r < target_row) {
                    if (hit->text[idx] == '\n') r++;
                    idx++;
                }
                while (idx < hit->text_len && hit->text[idx] != '\n' && c < target_col) {
                    idx++; c++;
                }
                est_pos = idx;
            }
            app->doc.text_edit_active = 1;
            if (mods & AP_MOD_SHIFT) {
                if (app->doc.sel_anchor < 0) app->doc.sel_anchor = app->doc.caret_pos;
            } else {
                app->doc.sel_anchor = est_pos;
            }
            app->doc.caret_pos = est_pos;
            app->drag.active = 1;
            app->drag.mode = 7;
            app->drag.start_mx = mx;
            app->drag.start_my = my;
            ap_set_status(app, "Editing Text Box #%u (drag or Shift+Arrows to select, Esc to finish)", (unsigned)hit->id);
            app->dirty_render = 1;
            return;
        }
        if (dbl_click && hit->type == AP_BOX_GRAPHIC) {
            ap_exec_cmd(app, AP_CMD_IMPORT_GFX);
            return;
        }

        app->doc.text_edit_active = 0;
        if (!hit->locked) {
            ap_doc_push_undo(&app->doc);
            app->drag.active = 1;
            app->drag.mode = 1;
            app->drag.start_mx = mx;
            app->drag.start_my = my;
            app->drag.orig_x = hit->x;
            app->drag.orig_y = hit->y;
            app->drag.cur_x = 0;
            app->drag.cur_y = 0;
        }
    } else {
        if (!(mods & AP_MOD_SHIFT)) {
            ApPage *pg = ap_doc_active_page(&app->doc);
            if (pg) {
                for (int k = 0; k < pg->box_count; k++) pg->boxes[k].selected = 0;
            }
            app->doc.sel_box_id = 0;
        }
        app->doc.text_edit_active = 0;
        if (app->active_tool == AP_TOOL_POINTER) {
            app->drag.active = 1;
            app->drag.mode = 8;
            app->drag.start_mx = mx;
            app->drag.start_my = my;
            app->drag.orig_x = dpx;
            app->drag.orig_y = dpy;
            app->drag.cur_x = dpx;
            app->drag.cur_y = dpy;
            app->drag.cur_w = 0;
            app->drag.cur_h = 0;
        }
    }
    app->dirty_render = 1;
}

void ap_handle_mouse_move(ApApp *app, int mx, int my, uint32_t mods)
{
    int ox, oy;
    (void)mods;
    app->mouse_x = mx;
    app->mouse_y = my;
    if (!app->drag.active) {
        static int last_btn = -1;
        int cur_btn = -1;
        for (int bi = app->btn_count - 1; bi >= 0; bi--) {
            const ApUiBtn *b = &app->btns[bi];
            if (mx >= b->x && mx < b->x + b->w && my >= b->y && my < b->y + b->h) {
                cur_btn = bi; break;
            }
        }
        if (cur_btn != last_btn || app->prefs.show_rulers) {
            last_btn = cur_btn;
            app->dirty_render = 1;
        }
        return;
    }

    ap_page_origin_px(app, &ox, &oy);
    int32_t ddx = ap_px_to_dp_x(app, mx - app->drag.start_mx);
    int32_t ddy = ap_px_to_dp_y(app, my - app->drag.start_my);

    if (app->drag.mode == 7) {
        ApBox *sel = ap_doc_selected_box(&app->doc);
        if (sel && sel->type == AP_BOX_TEXT && sel->text && sel->text_len > 0) {
            int bx = ox + ap_dp_to_px_x(app, sel->x + sel->pad_dp);
            int by = oy + ap_dp_to_px_y(app, sel->y + sel->pad_dp);
            int cw = ap_dp_to_px_x(app, (sel->attr.size_pt > 0 ? sel->attr.size_pt * 10 : 120) * 6 / 10);
            int lh = ap_dp_to_px_y(app, (sel->leading_dp > 0 ? sel->leading_dp : 160));
            if (cw < 5) cw = 5;
            if (lh < 10) lh = 10;
            int target_row = (my - by) / lh;
            int target_col = (mx - bx) / cw;
            if (target_row < 0) target_row = 0;
            if (target_col < 0) target_col = 0;
            int r = 0, c = 0, idx = 0;
            while (idx < sel->text_len && r < target_row) {
                if (sel->text[idx] == '\n') r++;
                idx++;
            }
            while (idx < sel->text_len && sel->text[idx] != '\n' && c < target_col) {
                idx++; c++;
            }
            app->doc.caret_pos = idx;
        }
    } else if (app->drag.mode == 4) {
        app->scroll_x = app->drag.orig_scroll_x - (mx - app->drag.start_mx);
        app->scroll_y = app->drag.orig_scroll_y - (my - app->drag.start_my);
        ap_clamp_scroll(app);
    } else if (app->drag.mode == 5) {
        app->scroll_y = app->drag.orig_scroll_y + (my - app->drag.start_my) * 2;
        ap_clamp_scroll(app);
    } else if (app->drag.mode == 6) {
        app->scroll_x = app->drag.orig_scroll_x + (mx - app->drag.start_mx) * 2;
        ap_clamp_scroll(app);
    } else if (app->drag.mode == 3) {
        app->drag.cur_w = snap_dp(app, ddx);
        app->drag.cur_h = snap_dp(app, ddy);
    } else if (app->drag.mode == 1) {
        ApPage *pg = ap_doc_active_page(&app->doc);
        if (pg) {
            int32_t tdx = snap_dp(app, ddx);
            int32_t tdy = snap_dp(app, ddy);
            int32_t step_x = tdx - app->drag.cur_x;
            int32_t step_y = tdy - app->drag.cur_y;
            if (step_x != 0 || step_y != 0) {
                for (int k = 0; k < pg->box_count; k++) {
                    ApBox *bk = &pg->boxes[k];
                    if ((bk->selected || bk->id == app->doc.sel_box_id) && !bk->locked) {
                        bk->x += step_x;
                        bk->y += step_y;
                    }
                }
                app->drag.cur_x = tdx;
                app->drag.cur_y = tdy;
                app->doc.modified = 1;
            }
        }
    } else if (app->drag.mode == 8) {
        app->drag.cur_w = ddx;
        app->drag.cur_h = ddy;
    } else if (app->drag.mode == 2) {
        ApBox *sel = ap_doc_selected_box(&app->doc);
        if (sel) {
            int h = app->drag.handle;
            int32_t nx = app->drag.orig_x, ny = app->drag.orig_y;
            int32_t nw = app->drag.orig_w, nh = app->drag.orig_h;
            if (h == 0 || h == 6 || h == 7) { nx += ddx; nw -= ddx; }
            if (h == 2 || h == 3 || h == 4) { nw += ddx; }
            if (h == 0 || h == 1 || h == 2) { ny += ddy; nh -= ddy; }
            if (h == 4 || h == 5 || h == 6) { nh += ddy; }
            if (nw < 180) nw = 180;
            if (nh < 120) nh = 120;
            sel->x = snap_dp(app, nx);
            sel->y = snap_dp(app, ny);
            sel->w = snap_dp(app, nw);
            sel->h = snap_dp(app, nh);
            app->doc.modified = 1;
        }
    }
    app->dirty_render = 1;
}

void ap_handle_mouse_up(ApApp *app, int mx, int my, int button)
{
    (void)mx; (void)my; (void)button;
    if (!app->drag.active) return;

    if (app->drag.mode == 3) {
        ApPage *pg = ap_doc_active_page(&app->doc);
        int32_t x = app->drag.cur_x, y = app->drag.cur_y;
        int32_t w = app->drag.cur_w, h = app->drag.cur_h;
        uint8_t btype = AP_BOX_TEXT;
        if (app->active_tool == AP_TOOL_BOX_GFX) btype = AP_BOX_GRAPHIC;
        else if (app->active_tool == AP_TOOL_LINE) btype = AP_BOX_LINE;
        else if (app->active_tool == AP_TOOL_RECT) btype = AP_BOX_RECT;
        else if (app->active_tool == AP_TOOL_OVAL) btype = AP_BOX_OVAL;

        if (btype != AP_BOX_LINE) {
            if (w < 0) { x += w; w = -w; }
            if (h < 0) { y += h; h = -h; }
            if (w < 360) w = 1800;
            if (h < 240) h = 1080;
        } else if (w == 0 && h == 0) {
            w = 2400;
        }

        ap_doc_push_undo(&app->doc);
        ApBox *nb = ap_page_add_box(&app->doc, pg, btype, x, y, w, h);
        if (nb) {
            if (btype == AP_BOX_TEXT) {
                ap_box_set_text(nb, "Editable text block", -1);
                app->doc.text_edit_active = 1;
                app->doc.caret_pos = nb->text_len;
            }
            app->doc.sel_box_id = nb->id;
            ap_set_status(app, "Created Box #%u", (unsigned)nb->id);
        }
        app->active_tool = AP_TOOL_POINTER;
    } else if (app->drag.mode == 8) {
        ApPage *pg = ap_doc_active_page(&app->doc);
        int32_t x0 = app->drag.cur_x, y0 = app->drag.cur_y;
        int32_t x1 = x0 + app->drag.cur_w, y1 = y0 + app->drag.cur_h;
        if (x1 < x0) { int32_t t = x0; x0 = x1; x1 = t; }
        if (y1 < y0) { int32_t t = y0; y0 = y1; y1 = t; }
        if (pg && (x1 - x0 > 30 || y1 - y0 > 30)) {
            int cnt = 0;
            uint32_t last_id = 0;
            for (int k = 0; k < pg->box_count; k++) {
                ApBox *b = &pg->boxes[k];
                int32_t bx0 = b->x, by0 = b->y, bx1 = b->x + b->w, by1 = b->y + b->h;
                if (bx1 < bx0) { int32_t t = bx0; bx0 = bx1; bx1 = t; }
                if (by1 < by0) { int32_t t = by0; by0 = by1; by1 = t; }
                if (bx1 >= x0 && bx0 <= x1 && by1 >= y0 && by0 <= y1) {
                    b->selected = 1;
                    last_id = b->id;
                    cnt++;
                }
            }
            if (last_id) app->doc.sel_box_id = last_id;
            ap_set_status(app, "Selected %d box(es) in area", cnt);
        }
    }

    app->drag.active = 0;
    app->drag.mode = 0;
    app->dirty_render = 1;
}

void ap_handle_wheel(ApApp *app, int delta_y, uint32_t mods)
{
    if (mods & AP_MOD_CTRL) {
        int nz = app->zoom_pct + (delta_y < 0 ? 15 : -15);
        ap_zoom_around(app, nz, app->mouse_x > 0 ? app->mouse_x : app->win_w / 2,
                       app->mouse_y > 0 ? app->mouse_y : app->win_h / 2);
    } else if (mods & AP_MOD_SHIFT) {
        app->scroll_x += delta_y * 48;
        ap_clamp_scroll(app);
        app->dirty_render = 1;
    } else {
        app->scroll_y += delta_y * 48;
        ap_clamp_scroll(app);
        app->dirty_render = 1;
    }
}
