#include "aisheet.h"
#include "font_engine.h"
#include "toolbar_minimal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void as_app_init(AsApp *app)
{
    memset(app, 0, sizeof(*app));
    app->wb = as_wb_create();
    app->disp_mode = AS_DISP_WB;
    app->win_w = 800;
    app->win_h = 600;
    app->zoom_pct = 100;
    app->dpi_x = 96;
    app->dpi_y = 96;
    app->fit_mode = 0;
    app->default_font_id = 0;
    app->use_toolbar_lib = 1;
    app->use_win_menu = 1;
    app->tabbed_toolbars = 1; /* Tabbed toolbars across the top by default */
    app->active_tab = AS_TAB_HOME;
    app->toolbars_visible = 1;
    app->running = 1;
    app->need_redraw = 1;
    as_strlcpy(app->font_drawer, "Fonts", sizeof(app->font_drawer));
    as_fonts_init();
    as_build_toolbar_icons();
}

void as_app_shutdown(AsApp *app)
{
    if (!app) return;
    free(app->edit_buf);
    app->edit_buf = NULL;
    free(app->fb);
    app->fb = NULL;
    free(app->scale_fb);
    app->scale_fb = NULL;
    as_wb_destroy(app->wb);
    app->wb = NULL;
    as_fonts_shutdown();
}

static void edit_ensure(AsApp *app, size_t need)
{
    if (need + 1 <= app->edit_cap) return;
    size_t nc = app->edit_cap ? app->edit_cap * 2 : 256;
    while (nc < need + 1) nc *= 2;
    size_t max_lim = as_cell_mem_limit();
    if (nc > max_lim + 1) nc = max_lim + 1;
    char *nb = (char *)realloc(app->edit_buf, nc);
    if (!nb) return;
    app->edit_buf = nb;
    app->edit_cap = nc;
}

static void start_edit_cell(AsApp *app, const char *initial)
{
    AsSheet *sh = as_wb_active(app->wb);
    if (!sh) return;
    app->editing_textblk = 0;
    app->editing_cell = 1;
    const char *src = initial;
    if (!src) {
        AsCell *c = as_sheet_get(sh, sh->cur_col, sh->cur_row);
        src = (c && c->raw) ? c->raw : "";
    }
    size_t len = strlen(src);
    edit_ensure(app, len + 16);
    if (app->edit_buf) {
        memcpy(app->edit_buf, src, len + 1);
        app->edit_len = len;
        app->edit_cursor = len;
        app->edit_sel_anchor = -1;
    }
    app->need_redraw = 1;
}

static void commit_edit(AsApp *app)
{
    AsSheet *sh = as_wb_active(app->wb);
    if (!sh) return;
    if (app->editing_cell) {
        as_sheet_set_cell(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row,
                          app->edit_buf ? app->edit_buf : "", 1);
        app->editing_cell = 0;
    } else if (app->editing_textblk) {
        AsObject *o = as_sheet_find_object(sh, app->selected_obj_id);
        if (o && o->type == AS_OBJ_TEXTBLOCK) {
            as_sheet_obj_set_text(o, app->edit_buf ? app->edit_buf : "");
            app->wb->dirty = 1;
        }
        app->editing_textblk = 0;
    }
    app->need_redraw = 1;
}

static void apply_style_to_selection(AsApp *app, void (*fn)(AsCellStyle *st, void *ud), void *ud)
{
    AsSheet *sh = as_wb_active(app->wb);
    if (!sh) return;
    uint32_t c0, r0, c1, r1;
    as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    if ((uint64_t)(c1 - c0 + 1) * (r1 - r0 + 1) > 10000ULL) return;
    for (uint32_t r = r0; r <= r1; r++) {
        for (uint32_t c = c0; c <= c1; c++) {
            AsCell *cl = as_sheet_get_or_create(sh, c, r);
            if (cl) fn(&cl->style, ud);
        }
    }
    app->wb->dirty = 1;
    app->need_redraw = 1;
}

static void st_toggle_flag(AsCellStyle *st, void *ud) { st->flags ^= (uint8_t)(uintptr_t)ud; }
static void st_set_align(AsCellStyle *st, void *ud)   { st->align = (uint8_t)(uintptr_t)ud; }
static void st_set_nfmt(AsCellStyle *st, void *ud)    { st->num_fmt = (uint8_t)(uintptr_t)ud; }
static void st_set_border(AsCellStyle *st, void *ud)  { st->border = (uint8_t)(uintptr_t)ud; }
static void st_set_font(AsCellStyle *st, void *ud)    { st->font_id = (uint8_t)(uintptr_t)ud; }
static void st_delta_size(AsCellStyle *st, void *ud)  {
    int d = (int)(intptr_t)ud;
    int s = (int)st->font_size + d;
    if (s < 6) s = 6; if (s > 72) s = 72;
    st->font_size = (uint8_t)s;
}
static void st_delta_dec(AsCellStyle *st, void *ud) {
    int d = (int)(intptr_t)ud;
    int v = (int)st->decimals + d;
    if (v < 0) v = 0; if (v > 6) v = 6;
    st->decimals = (uint8_t)v;
}
static void st_cycle_bg(AsCellStyle *st, void *ud) {
    (void)ud;
    static const uint32_t bgs[] = { 0x00000000U, 0xFFFFF8C8U, 0xFFD8F0FFU, 0xFFD8F8D8U, 0xFFFFE0E0U, 0xFFE8E4F8U };
    for (int i = 0; i < 6; i++) {
        if (st->bg_argb == bgs[i]) { st->bg_argb = bgs[(i + 1) % 6]; return; }
    }
    st->bg_argb = bgs[1];
}
static void st_cycle_fg(AsCellStyle *st, void *ud) {
    (void)ud;
    static const uint32_t fgs[] = { 0xFF101820U, 0xFF1848A0U, 0xFFB02020U, 0xFF187038U, 0xFF7030A0U };
    for (int i = 0; i < 5; i++) {
        if (st->fg_argb == fgs[i]) { st->fg_argb = fgs[(i + 1) % 5]; return; }
    }
    st->fg_argb = fgs[1];
}

static void update_title(AsApp *app)
{
    char title[160];
    const char *fn = app->wb->filename[0] ? app->wb->filename : "Untitled.asht";
    snprintf(title, sizeof(title), "AiSheet 1.0 - %s%s", fn, app->wb->dirty ? " *" : "");
    as_plat_set_title(app, title);
}

void as_ui_dispatch_cmd(AsApp *app, int cmd)
{
    if (!app || !app->wb) return;
    if (app->editing_cell || app->editing_textblk) commit_edit(app);
    AsSheet *sh = as_wb_active(app->wb);
    char path[256];

    switch (cmd) {
        case AS_CMD_NEW:
            as_wb_destroy(app->wb);
            app->wb = as_wb_create();
            app->selected_obj_id = 0;
            as_strlcpy(app->status_msg, "New workbook created", sizeof(app->status_msg));
            update_title(app);
            break;
        case AS_CMD_OPEN:
            if (as_plat_file_dialog(app, "Open Spreadsheet", 0, path, sizeof(path))) {
                if (as_io_load_auto(app->wb, path)) {
                    snprintf(app->status_msg, sizeof(app->status_msg), "Loaded %s", path);
                    update_title(app);
                } else {
                    as_strlcpy(app->status_msg, "Failed to open file", sizeof(app->status_msg));
                }
            }
            break;
        case AS_CMD_SAVE:
            if (app->wb->filename[0]) {
                if (as_io_save_auto(app->wb, app->wb->filename)) {
                    app->wb->dirty = 0;
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved %s", app->wb->filename);
                    update_title(app);
                }
                break;
            }
            /* fallthrough */
        case AS_CMD_SAVEAS:
            if (as_plat_file_dialog(app, "Save Workbook As", 1, path, sizeof(path))) {
                if (as_io_save_auto(app->wb, path)) {
                    as_strlcpy(app->wb->filename, path, sizeof(app->wb->filename));
                    app->wb->dirty = 0;
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved %s", path);
                    update_title(app);
                }
            }
            break;
        case AS_CMD_SAVE_XLSX:
            if (as_plat_file_dialog(app, "Save As Excel (.xlsx)", 1, path, sizeof(path))) {
                if (as_io_save_xlsx(app->wb, path))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved Excel XLSX: %s", path);
            }
            break;
        case AS_CMD_SAVE_XLS:
            if (as_plat_file_dialog(app, "Save As Excel BIFF (.xls)", 1, path, sizeof(path))) {
                if (as_io_save_xls(app->wb, app->wb->active_sheet, path))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved Excel XLS: %s", path);
            }
            break;
        case AS_CMD_SAVE_WK1:
            if (as_plat_file_dialog(app, "Save As Lotus 1-2-3 (.wk1)", 1, path, sizeof(path))) {
                if (as_io_save_wk1(app->wb, app->wb->active_sheet, path))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved Lotus 1-2-3: %.120s", path);
            }
            break;
        case AS_CMD_SAVE_ODS:
            if (as_plat_file_dialog(app, "Save As OpenDocument (.ods)", 1, path, sizeof(path))) {
                if (as_io_save_ods(app->wb, path))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved OpenDocument: %.120s", path);
            }
            break;
        case AS_CMD_SAVE_SLK:
            if (as_plat_file_dialog(app, "Save As SYLK (.slk)", 1, path, sizeof(path))) {
                if (as_io_save_sylk(app->wb, app->wb->active_sheet, path))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved SYLK: %.120s", path);
            }
            break;
        case AS_CMD_SAVE_DIF:
            if (as_plat_file_dialog(app, "Save As DIF (.dif)", 1, path, sizeof(path))) {
                if (as_io_save_dif(app->wb, app->wb->active_sheet, path))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved DIF: %.120s", path);
            }
            break;
        case AS_CMD_SAVE_XML:
            if (as_plat_file_dialog(app, "Save As Excel XML (.xml)", 1, path, sizeof(path))) {
                if (as_io_save_xml(app->wb, path))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved XML: %.120s", path);
            }
            break;
        case AS_CMD_SAVE_HTML:
            if (as_plat_file_dialog(app, "Save As HTML Table (.html)", 1, path, sizeof(path))) {
                if (as_io_save_html(app->wb, app->wb->active_sheet, path))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved HTML: %.120s", path);
            }
            break;
        case AS_CMD_SAVE_JSON:
            if (as_plat_file_dialog(app, "Save As JSON (.json)", 1, path, sizeof(path))) {
                if (as_io_save_json(app->wb, app->wb->active_sheet, path))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved JSON: %.120s", path);
            }
            break;
        case AS_CMD_SAVE_CSV:
            if (as_plat_file_dialog(app, "Save As CSV (.csv)", 1, path, sizeof(path))) {
                if (as_io_save_csv(app->wb, app->wb->active_sheet, path, ','))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Saved CSV: %s", path);
            }
            break;
        case AS_CMD_PRINT: {
            extern int as_plat_print_doc(AsApp *app) __attribute__((weak));
            if (as_plat_print_doc && as_plat_print_doc(app)) break;
            if (as_plat_file_dialog(app, "Export Sheet As PDF", 1, path, sizeof(path))) {
                if (as_export_pdf(app->wb, app->wb->active_sheet, path, 0))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Exported Sheet PDF: %s", path);
            }
            break;
        }
        case AS_CMD_EXPORT_PDF_SHEET:
            if (as_plat_file_dialog(app, "Export Sheet As PDF", 1, path, sizeof(path))) {
                if (as_export_pdf(app->wb, app->wb->active_sheet, path, 0))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Exported Sheet PDF: %s", path);
            }
            break;
        case AS_CMD_EXPORT_PDF_SEL:
            if (as_plat_file_dialog(app, "Export Selection As PDF", 1, path, sizeof(path))) {
                if (as_export_pdf(app->wb, app->wb->active_sheet, path, 1))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Exported Selection PDF: %s", path);
            }
            break;
        case AS_CMD_DT_IMPORT_GFX:
        case AS_CMD_INS_IMAGE:
            if (as_plat_file_dialog(app, "Insert Image (ILBM/DataTypes)", 0, path, sizeof(path))) {
                uint32_t *px = NULL; int iw = 0, ih = 0;
                if (as_img_load_file(path, &px, &iw, &ih)) {
                    int dw = iw > 320 ? 320 : iw, dh = (ih * dw) / (iw ? iw : 1);
                    app->selected_obj_id = as_sheet_add_image(sh, px, iw, ih, 80, 40, dw, dh, path);
                    free(px);
                    app->wb->dirty = 1;
                    snprintf(app->status_msg, sizeof(app->status_msg), "Inserted graphic %dx%d", iw, ih);
                } else {
                    as_strlcpy(app->status_msg, "Could not decode image/DataType", sizeof(app->status_msg));
                }
            }
            break;
        case AS_CMD_DT_IMPORT_TEXT:
            if (as_plat_file_dialog(app, "Import Text via DataTypes", 0, path, sizeof(path))) {
                char *txt = NULL;
                if (as_plat_dt_import_text(path, &txt) && txt) {
                    as_sheet_paste_tsv(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row, txt);
                    free(txt);
                    as_strlcpy(app->status_msg, "Imported text via DataTypes", sizeof(app->status_msg));
                }
            }
            break;
        case AS_CMD_DT_EXPORT_ILBM:
            if (as_plat_file_dialog(app, "Export Sheet via DataTypes (ILBM)", 1, path, sizeof(path))) {
                uint32_t *px = NULL; int iw = 0, ih = 0;
                if (as_render_sheet_bitmap(app->wb, app->wb->active_sheet, 0, &px, &iw, &ih)) {
                    if (!as_plat_dt_export_image(path, px, iw, ih)) as_img_save_ilbm(path, px, iw, ih);
                    free(px);
                    snprintf(app->status_msg, sizeof(app->status_msg), "Exported ILBM/DataType: %s", path);
                }
            }
            break;
        case AS_CMD_DT_EXPORT_FTXT:
            if (as_plat_file_dialog(app, "Export Selection as IFF FTXT", 1, path, sizeof(path))) {
                if (as_io_save_ftxt(app->wb, app->wb->active_sheet, path, 1))
                    snprintf(app->status_msg, sizeof(app->status_msg), "Exported IFF FTXT: %s", path);
            }
            break;
        case AS_CMD_QUIT:
            app->running = 0;
            break;

        case AS_CMD_UNDO:
            if (as_wb_undo(app->wb)) as_strlcpy(app->status_msg, "Undo applied", sizeof(app->status_msg));
            break;
        case AS_CMD_REDO:
            if (as_wb_redo(app->wb)) as_strlcpy(app->status_msg, "Redo applied", sizeof(app->status_msg));
            break;
        case AS_CMD_COPY:
        case AS_CMD_CUT: {
            char *tsv = NULL;
            as_sheet_copy_selection(app->wb, app->wb->active_sheet, &tsv);
            if (tsv) {
                as_plat_clip_write_text(tsv);
                free(tsv);
            }
            if (cmd == AS_CMD_CUT) {
                uint32_t c0, r0, c1, r1;
                as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
                for (uint32_t r = r0; r <= r1; r++)
                    for (uint32_t c = c0; c <= c1; c++)
                        as_sheet_clear_cell(app->wb, app->wb->active_sheet, c, r, 1);
                snprintf(app->status_msg, sizeof(app->status_msg),
                         "Cut to Amiga Clipboard (Unit %d)", app->clip_unit);
            } else {
                snprintf(app->status_msg, sizeof(app->status_msg),
                         "Copied to Amiga Clipboard Unit %d (FTXT)", app->clip_unit);
            }
            break;
        }
        case AS_CMD_CLIP_COPY_CSV: {
            char *csv = NULL;
            as_sheet_copy_csv(app->wb, app->wb->active_sheet, &csv);
            if (csv) {
                as_plat_clip_write_text(csv);
                free(csv);
                snprintf(app->status_msg, sizeof(app->status_msg),
                         "Copied selection as CSV to Clipboard Unit %d", app->clip_unit);
            }
            break;
        }
        case AS_CMD_CLIP_COPY_ILBM: {
            uint32_t *px = NULL; int iw = 0, ih = 0;
            if (as_render_sheet_bitmap(app->wb, app->wb->active_sheet, 1, &px, &iw, &ih)) {
                as_plat_clip_write_ilbm(px, iw, ih);
                free(px);
                snprintf(app->status_msg, sizeof(app->status_msg),
                         "Copied selection image to Clipboard Unit %d (ILBM)", app->clip_unit);
            }
            break;
        }
        case AS_CMD_CLIP_UNIT_CYCLE:
            app->clip_unit = (app->clip_unit + 1) % 10;
            as_plat_clip_set_unit(app->clip_unit);
            snprintf(app->status_msg, sizeof(app->status_msg),
                     "Active Amiga Clipboard Unit: %d", app->clip_unit);
            break;
        case AS_CMD_CLIP_HISTORY:
            if (app->wb->clip_hist_count == 0) {
                as_strlcpy(app->status_msg, "Clipboard history is empty", sizeof(app->status_msg));
            } else {
                app->modal = AS_MODAL_CLIP_HISTORY;
            }
            break;
        case AS_CMD_PASTE:
        case AS_CMD_PASTE_VALUES:
        case AS_CMD_PASTE_FORMULAS:
        case AS_CMD_PASTE_FORMATS:
        case AS_CMD_PASTE_TRANSPOSE: {
            /* If actively editing a cell or text block inline, paste text at cursor */
            if ((app->editing_cell || app->editing_textblk) && cmd == AS_CMD_PASTE) {
                char *ctext = as_plat_clip_read_text();
                if (ctext && ctext[0]) {
                    size_t ins = strlen(ctext);
                    if (ins > 4096) ins = 4096;
                    edit_ensure(app, app->edit_len + ins + 2);
                    if (app->edit_buf && app->edit_len + ins + 1 < app->edit_cap) {
                        memmove(app->edit_buf + app->edit_cursor + ins,
                                app->edit_buf + app->edit_cursor,
                                app->edit_len - app->edit_cursor + 1);
                        for (size_t i = 0; i < ins; i++) {
                            char ch = ctext[i];
                            if (app->editing_cell && (ch == '\r' || ch == '\n' || ch == '\t')) ch = ' ';
                            app->edit_buf[app->edit_cursor + i] = ch;
                        }
                        app->edit_cursor += ins;
                        app->edit_len += ins;
                    }
                    snprintf(app->status_msg, sizeof(app->status_msg),
                             "Pasted text into editor (Unit %d)", app->clip_unit);
                }
                free(ctext);
                break;
            }

            /* Explicit Paste Special modes operate on internal rich cell clipboard */
            if (cmd != AS_CMD_PASTE) {
                int pmode = AS_PASTE_VALUES;
                const char *lbl = "Values";
                if (cmd == AS_CMD_PASTE_FORMULAS) { pmode = AS_PASTE_FORMULAS; lbl = "Formulas"; }
                else if (cmd == AS_CMD_PASTE_FORMATS) { pmode = AS_PASTE_FORMATS; lbl = "Formats"; }
                else if (cmd == AS_CMD_PASTE_TRANSPOSE) { pmode = AS_PASTE_TRANSPOSE; lbl = "Transpose"; }
                if (app->wb->clip_raws && app->wb->clip_cols > 0 && app->wb->clip_rows > 0) {
                    as_sheet_paste_special(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row, pmode);
                    snprintf(app->status_msg, sizeof(app->status_msg), "Paste Special (%s) applied", lbl);
                } else if (cmd == AS_CMD_PASTE_VALUES) {
                    char *ctext = as_plat_clip_read_text();
                    if (ctext && ctext[0]) {
                        as_sheet_paste_delimited(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row, ctext);
                        snprintf(app->status_msg, sizeof(app->status_msg),
                                 "Pasted delimited text from Unit %d", app->clip_unit);
                    }
                    free(ctext);
                }
                break;
            }

            /* Standard Paste: check system clipboard (text or ILBM) vs rich internal clipboard */
            uint32_t *img = NULL; int iw = 0, ih = 0;
            char *ctext = as_plat_clip_read_text();
            if (ctext && ctext[0]) {
                /* If internal clipboard has matching single/multi-cell TSV, preserve styles & formula shifting */
                int use_internal = 0;
                if (app->wb->clip_raws && app->wb->clip_cols > 0 && app->wb->clip_rows > 0 &&
                    app->wb->clip_cols * app->wb->clip_rows <= 256) {
                    /* Quick check: first cell's value/raw appears at start of ctext */
                    const char *first = (app->wb->clip_vals && app->wb->clip_vals[0]) ? app->wb->clip_vals[0]
                                        : (app->wb->clip_raws[0] ? app->wb->clip_raws[0] : "");
                    size_t fl = strlen(first);
                    if (fl > 0 && strncmp(ctext, first, fl) == 0 &&
                        (ctext[fl] == '\0' || ctext[fl] == '\t' || ctext[fl] == '\n' || ctext[fl] == '\r')) {
                        use_internal = 1;
                    }
                }
                if (use_internal) {
                    as_sheet_paste_special(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row, AS_PASTE_ALL);
                    as_strlcpy(app->status_msg, "Pasted cells (with styles & formula refs)", sizeof(app->status_msg));
                } else {
                    as_sheet_paste_delimited(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row, ctext);
                    snprintf(app->status_msg, sizeof(app->status_msg),
                             "Pasted from Amiga Clipboard Unit %d (FTXT)", app->clip_unit);
                }
                free(ctext);
            } else if (as_plat_clip_read_ilbm(&img, &iw, &ih) && img) {
                char csrc[24];
                snprintf(csrc, sizeof(csrc), "CLIP:%d", app->clip_unit);
                app->selected_obj_id = as_sheet_add_image(sh, img, iw, ih, 80, 40, iw, ih, csrc);
                free(img);
                snprintf(app->status_msg, sizeof(app->status_msg),
                         "Pasted graphic from Clipboard Unit %d (ILBM)", app->clip_unit);
            } else {
                free(ctext);
                as_sheet_paste_special(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row, AS_PASTE_ALL);
                as_strlcpy(app->status_msg, "Pasted cells", sizeof(app->status_msg));
            }
            break;
        }
        case AS_CMD_CLEAR_CELLS: {
            if (app->selected_obj_id > 0) {
                as_sheet_delete_object(sh, app->selected_obj_id);
                app->selected_obj_id = 0;
                app->wb->dirty = 1;
            } else {
                uint32_t c0, r0, c1, r1;
                as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
                for (uint32_t r = r0; r <= r1; r++)
                    for (uint32_t c = c0; c <= c1; c++)
                        as_sheet_clear_cell(app->wb, app->wb->active_sheet, c, r, 1);
            }
            break;
        }
        case AS_CMD_SELECT_ALL:
            sh->sel_c0 = 0; sh->sel_r0 = 0;
            sh->sel_c1 = sh->max_col; sh->sel_r1 = sh->max_row;
            break;
        case AS_CMD_FIND:
            app->modal = AS_MODAL_FIND; app->modal_input[0] = '\0'; app->modal_cursor = 0;
            break;
        case AS_CMD_GOTO_CELL:
            app->modal = AS_MODAL_GOTO; app->modal_input[0] = '\0'; app->modal_cursor = 0;
            break;

        case AS_CMD_ZOOM_IN:
            app->fit_mode = 0;
            app->zoom_pct += 25; if (app->zoom_pct > 400) app->zoom_pct = 400;
            break;
        case AS_CMD_ZOOM_OUT:
            app->fit_mode = 0;
            app->zoom_pct -= 25; if (app->zoom_pct < 25) app->zoom_pct = 25;
            break;
        case AS_CMD_ZOOM_25:  app->fit_mode = 0; app->zoom_pct = 25;  break;
        case AS_CMD_ZOOM_50:  app->fit_mode = 0; app->zoom_pct = 50;  break;
        case AS_CMD_ZOOM_75:  app->fit_mode = 0; app->zoom_pct = 75;  break;
        case AS_CMD_ZOOM_100: app->fit_mode = 0; app->zoom_pct = 100; break;
        case AS_CMD_ZOOM_125: app->fit_mode = 0; app->zoom_pct = 125; break;
        case AS_CMD_ZOOM_150: app->fit_mode = 0; app->zoom_pct = 150; break;
        case AS_CMD_ZOOM_200: app->fit_mode = 0; app->zoom_pct = 200; break;
        case AS_CMD_ZOOM_300: app->fit_mode = 0; app->zoom_pct = 300; break;
        case AS_CMD_ZOOM_400: app->fit_mode = 0; app->zoom_pct = 400; break;
        case AS_CMD_ZOOM_FIT_WIDTH:
            app->fit_mode = 1;
            as_strlcpy(app->status_msg, "Zoom: Fit Sheet Width", sizeof(app->status_msg));
            break;
        case AS_CMD_ZOOM_FIT_SHEET:
            app->fit_mode = 2;
            as_strlcpy(app->status_msg, "Zoom: Fit Whole Sheet", sizeof(app->status_msg));
            break;
        case AS_CMD_DPI_CYCLE: {
            static const int dpis[] = { 72, 96, 120, 144 };
            int next = 96;
            for (int i = 0; i < 4; i++) {
                if (app->dpi_x == dpis[i]) { next = dpis[(i + 1) % 4]; break; }
            }
            app->dpi_x = app->dpi_y = next;
            snprintf(app->status_msg, sizeof(app->status_msg), "Display DPI set to %d", next);
            break;
        }
        case AS_CMD_SCR_SCALE_AUTO:
            app->ui_scale_pct = 0;
            snprintf(app->status_msg, sizeof(app->status_msg),
                     "Screen Scale: Auto (%d%%)", as_app_screen_scale(app));
            break;
        case AS_CMD_SCR_SCALE_75:  app->ui_scale_pct = 75;  as_strlcpy(app->status_msg, "Screen Scale: 75% (Compact)", sizeof(app->status_msg)); break;
        case AS_CMD_SCR_SCALE_100: app->ui_scale_pct = 100; as_strlcpy(app->status_msg, "Screen Scale: 100% (Native)", sizeof(app->status_msg)); break;
        case AS_CMD_SCR_SCALE_125: app->ui_scale_pct = 125; as_strlcpy(app->status_msg, "Screen Scale: 125%", sizeof(app->status_msg)); break;
        case AS_CMD_SCR_SCALE_150: app->ui_scale_pct = 150; as_strlcpy(app->status_msg, "Screen Scale: 150%", sizeof(app->status_msg)); break;
        case AS_CMD_SCR_SCALE_200: app->ui_scale_pct = 200; as_strlcpy(app->status_msg, "Screen Scale: 200% (HiDPI)", sizeof(app->status_msg)); break;
        case AS_CMD_SCR_SCALE_CYCLE: {
            static const int scales[] = { 0, 75, 100, 125, 150, 200 };
            int next = 100;
            for (int i = 0; i < 6; i++) {
                if (app->ui_scale_pct == scales[i]) { next = scales[(i + 1) % 6]; break; }
            }
            app->ui_scale_pct = next;
            if (next == 0)
                snprintf(app->status_msg, sizeof(app->status_msg), "Screen Scale: Auto (%d%%)", as_app_screen_scale(app));
            else
                snprintf(app->status_msg, sizeof(app->status_msg), "Screen Scale: %d%%", next);
            break;
        }
        case AS_CMD_TOGGLE_GRID:
            app->wb->show_grid = !app->wb->show_grid;
            break;
        case AS_CMD_TOGGLE_FORMULAS:
            app->wb->show_formulas = !app->wb->show_formulas;
            break;
        case AS_CMD_FREEZE_PANES:
            sh->freeze_col = sh->cur_col; sh->freeze_row = sh->cur_row;
            as_strlcpy(app->status_msg, "Panes frozen at active cell", sizeof(app->status_msg));
            break;
        case AS_CMD_UNFREEZE_PANES:
            sh->freeze_col = 0; sh->freeze_row = 0;
            break;

        case AS_CMD_TOGGLE_TB_TABBED:
            app->tabbed_toolbars = !app->tabbed_toolbars;
            as_plat_sync_toolbar(app);
            break;
        case AS_CMD_TB_TAB_HOME:   app->active_tab = AS_TAB_HOME;   app->toolbars_visible = 1; break;
        case AS_CMD_TB_TAB_FORMAT: app->active_tab = AS_TAB_FORMAT; app->toolbars_visible = 1; break;
        case AS_CMD_TB_TAB_INSERT: app->active_tab = AS_TAB_INSERT; app->toolbars_visible = 1; break;
        case AS_CMD_TB_TAB_DATA:   app->active_tab = AS_TAB_DATA;   app->toolbars_visible = 1; break;
        case AS_CMD_TB_SHOW_ALL:   app->toolbars_visible = 1; as_plat_sync_toolbar(app); break;
        case AS_CMD_TB_HIDE_ALL:   app->toolbars_visible = 0; as_plat_sync_toolbar(app); break;

        case AS_CMD_FONT_OPEN: {
            char fname[128]; int fsz = 12;
            if (as_plat_font_dialog(app, fname, sizeof(fname), &fsz)) {
                int fid = as_fonts_register_wb(fname, fsz);
                if (fid >= 0) {
                    apply_style_to_selection(app, st_set_font, (void *)(uintptr_t)fid);
                    snprintf(app->status_msg, sizeof(app->status_msg), "Applied Workbench font %s/%d", fname, fsz);
                }
            } else if (as_plat_file_dialog(app, "Open Outline Font (TTF/OTF/OTAG)", 0, path, sizeof(path))) {
                int fid = as_fonts_open_file(path);
                if (fid >= 0) {
                    apply_style_to_selection(app, st_set_font, (void *)(uintptr_t)fid);
                    snprintf(app->status_msg, sizeof(app->status_msg), "Loaded font %s", as_fonts_name(fid));
                }
            }
            break;
        }
        case AS_CMD_FONT_PICKER:
            app->modal = AS_MODAL_FONT_PICKER; app->font_picker_scroll = 0;
            break;
        case AS_CMD_FONT_SIZE_UP: apply_style_to_selection(app, st_delta_size, (void *)(intptr_t)2); break;
        case AS_CMD_FONT_SIZE_DN: apply_style_to_selection(app, st_delta_size, (void *)(intptr_t)-2); break;
        case AS_CMD_STYLE_BOLD:   apply_style_to_selection(app, st_toggle_flag, (void *)(uintptr_t)AS_STYLE_BOLD); break;
        case AS_CMD_STYLE_ITALIC: apply_style_to_selection(app, st_toggle_flag, (void *)(uintptr_t)AS_STYLE_ITALIC); break;
        case AS_CMD_STYLE_UNDER:  apply_style_to_selection(app, st_toggle_flag, (void *)(uintptr_t)AS_STYLE_UNDERLINE); break;
        case AS_CMD_STYLE_WRAP:   apply_style_to_selection(app, st_toggle_flag, (void *)(uintptr_t)AS_STYLE_WRAP); break;
        case AS_CMD_ALIGN_LEFT:   apply_style_to_selection(app, st_set_align, (void *)(uintptr_t)AS_ALIGN_LEFT); break;
        case AS_CMD_ALIGN_CENTER: apply_style_to_selection(app, st_set_align, (void *)(uintptr_t)AS_ALIGN_CENTER); break;
        case AS_CMD_ALIGN_RIGHT:  apply_style_to_selection(app, st_set_align, (void *)(uintptr_t)AS_ALIGN_RIGHT); break;
        case AS_CMD_NFMT_GENERAL: apply_style_to_selection(app, st_set_nfmt, (void *)(uintptr_t)AS_NFMT_GENERAL); break;
        case AS_CMD_NFMT_FIXED:   apply_style_to_selection(app, st_set_nfmt, (void *)(uintptr_t)AS_NFMT_FIXED); break;
        case AS_CMD_NFMT_CURRENCY:apply_style_to_selection(app, st_set_nfmt, (void *)(uintptr_t)AS_NFMT_CURRENCY); break;
        case AS_CMD_NFMT_PERCENT: apply_style_to_selection(app, st_set_nfmt, (void *)(uintptr_t)AS_NFMT_PERCENT); break;
        case AS_CMD_NFMT_SCI:     apply_style_to_selection(app, st_set_nfmt, (void *)(uintptr_t)AS_NFMT_SCIENTIFIC); break;
        case AS_CMD_NFMT_COMMA:   apply_style_to_selection(app, st_set_nfmt, (void *)(uintptr_t)AS_NFMT_COMMA); break;
        case AS_CMD_NFMT_DATE:    apply_style_to_selection(app, st_set_nfmt, (void *)(uintptr_t)AS_NFMT_DATE); break;
        case AS_CMD_DECIMALS_INC: apply_style_to_selection(app, st_delta_dec, (void *)(intptr_t)1); break;
        case AS_CMD_DECIMALS_DEC: apply_style_to_selection(app, st_delta_dec, (void *)(intptr_t)-1); break;
        case AS_CMD_BORDER_ALL:   apply_style_to_selection(app, st_set_border, (void *)(uintptr_t)AS_BORDER_ALL); break;
        case AS_CMD_BORDER_NONE:  apply_style_to_selection(app, st_set_border, (void *)(uintptr_t)0); break;
        case AS_CMD_BG_CYCLE:     apply_style_to_selection(app, st_cycle_bg, NULL); break;
        case AS_CMD_FG_CYCLE:     apply_style_to_selection(app, st_cycle_fg, NULL); break;

        case AS_CMD_SHEET_ADD:    as_wb_add_sheet(app->wb, NULL); break;
        case AS_CMD_SHEET_DEL:    as_wb_delete_sheet(app->wb, app->wb->active_sheet); break;
        case AS_CMD_SHEET_RENAME:
            app->modal = AS_MODAL_RENAME_SHEET;
            as_strlcpy(app->modal_input, sh->name, sizeof(app->modal_input));
            app->modal_cursor = (int)strlen(app->modal_input);
            break;
        case AS_CMD_ROW_INSERT:   as_sheet_insert_row(app->wb, app->wb->active_sheet, sh->cur_row); break;
        case AS_CMD_ROW_DELETE:   as_sheet_delete_row(app->wb, app->wb->active_sheet, sh->cur_row); break;
        case AS_CMD_COL_INSERT:   as_sheet_insert_col(app->wb, app->wb->active_sheet, sh->cur_col); break;
        case AS_CMD_COL_DELETE:   as_sheet_delete_col(app->wb, app->wb->active_sheet, sh->cur_col); break;

        case AS_CMD_RECALC:
            as_wb_recalc(app->wb);
            as_strlcpy(app->status_msg, "Workbook recalculated", sizeof(app->status_msg));
            break;
        case AS_CMD_TOGGLE_AUTOCALC:
            app->wb->auto_calc = !app->wb->auto_calc;
            snprintf(app->status_msg, sizeof(app->status_msg), "AutoCalc: %s", app->wb->auto_calc ? "ON" : "OFF");
            break;
        case AS_CMD_AUTOSUM: {
            uint32_t c0, r0, c1, r1;
            as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
            char n0[16], n1[16], formula[64];
            if (r1 > r0) {
                as_col_to_name(c0, n0, sizeof(n0));
                as_col_to_name(c1, n1, sizeof(n1));
                snprintf(formula, sizeof(formula), "=SUM(%s%u:%s%u)", n0, (unsigned)(r0 + 1), n1, (unsigned)(r1 + 1));
                as_sheet_set_cell(app->wb, app->wb->active_sheet, c0, r1 + 1, formula, 1);
                sh->cur_col = c0; sh->cur_row = r1 + 1;
                sh->sel_c0 = sh->sel_c1 = c0; sh->sel_r0 = sh->sel_r1 = r1 + 1;
            } else if (sh->cur_row > 0) {
                as_col_to_name(sh->cur_col, n0, sizeof(n0));
                snprintf(formula, sizeof(formula), "=SUM(%s1:%s%u)", n0, n0, (unsigned)sh->cur_row);
                as_sheet_set_cell(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row, formula, 1);
            }
            break;
        }
        case AS_CMD_SORT_ASC:  as_sheet_sort_selection(app->wb, app->wb->active_sheet, 1); break;
        case AS_CMD_SORT_DESC: as_sheet_sort_selection(app->wb, app->wb->active_sheet, 0); break;
        case AS_CMD_FILL_DOWN:
            as_sheet_fill_down(app->wb, app->wb->active_sheet);
            as_strlcpy(app->status_msg, "Filled down selection (relative refs shifted)", sizeof(app->status_msg));
            break;
        case AS_CMD_FILL_RIGHT:
            as_sheet_fill_right(app->wb, app->wb->active_sheet);
            as_strlcpy(app->status_msg, "Filled right selection (relative refs shifted)", sizeof(app->status_msg));
            break;
        case AS_CMD_REMOVE_DUPES: {
            int rem = as_sheet_remove_duplicates(app->wb, app->wb->active_sheet);
            snprintf(app->status_msg, sizeof(app->status_msg), "Removed %d duplicate row(s)", rem);
            break;
        }
        case AS_CMD_TEXT_TO_COLS: {
            int sp = as_sheet_text_to_columns(app->wb, app->wb->active_sheet, ',');
            snprintf(app->status_msg, sizeof(app->status_msg), "Split %d row(s) to columns", sp);
            break;
        }
        case AS_CMD_TRANSPOSE:
            as_sheet_transpose_selection(app->wb, app->wb->active_sheet);
            as_strlcpy(app->status_msg, "Transposed selection", sizeof(app->status_msg));
            break;

        case AS_CMD_INS_TEXTBLOCK:
            app->selected_obj_id = as_sheet_add_textblock(sh, "Editable Text Block\nDouble-click or press F2 to edit.", 120, 60, 240, 84);
            app->wb->dirty = 1;
            as_strlcpy(app->status_msg, "Inserted editable text block", sizeof(app->status_msg));
            break;
        case AS_CMD_INS_CHART_BAR:
        case AS_CMD_INS_CHART_LINE:
        case AS_CMD_INS_CHART_PIE: {
            uint32_t c0, r0, c1, r1;
            as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
            int kind = (cmd == AS_CMD_INS_CHART_LINE) ? AS_CHART_LINE :
                       (cmd == AS_CMD_INS_CHART_PIE ? AS_CHART_PIE : AS_CHART_BAR);
            app->selected_obj_id = as_sheet_add_chart(sh, kind, c0, r0, c1, r1, "Selection Chart", 240, 40, 300, 180);
            app->wb->dirty = 1;
            as_strlcpy(app->status_msg, "Inserted chart from selection", sizeof(app->status_msg));
            break;
        }
        case AS_CMD_OBJ_FRONT:  as_sheet_obj_bring_front(sh, app->selected_obj_id); break;
        case AS_CMD_OBJ_BACK:   as_sheet_obj_send_back(sh, app->selected_obj_id); break;
        case AS_CMD_OBJ_DELETE:
            for (int k = sh->obj_count - 1; k >= 0; k--) {
                if (sh->objects[k].selected || sh->objects[k].id == app->selected_obj_id)
                    as_sheet_delete_object(sh, sh->objects[k].id);
            }
            app->selected_obj_id = 0;
            app->wb->dirty = 1;
            break;
        case AS_CMD_OBJ_EDIT_TEXT: {
            AsObject *o = as_sheet_find_object(sh, app->selected_obj_id);
            if (o && o->type == AS_OBJ_TEXTBLOCK) {
                app->editing_cell = 0;
                app->editing_textblk = 1;
                size_t len = o->text ? o->text_len : 0;
                edit_ensure(app, len + 32);
                if (app->edit_buf) {
                    if (o->text) memcpy(app->edit_buf, o->text, len + 1);
                    else app->edit_buf[0] = '\0';
                    app->edit_len = len;
                    app->edit_cursor = len;
                }
            }
            break;
        }
        case AS_CMD_AREXX_RUN:
            if (as_plat_file_dialog(app, "Execute ARexx Script (.rexx)", 0, path, sizeof(path))) {
                if (as_plat_arexx_run_script(app, path))
                    snprintf(app->status_msg, sizeof(app->status_msg), "ARexx executed: %.120s", path);
                else
                    as_strlcpy(app->status_msg, "ARexx script failed", sizeof(app->status_msg));
            }
            break;
        case AS_CMD_AREXX_CMD:
            app->modal = AS_MODAL_AREXX_CMD;
            app->modal_input[0] = '\0';
            app->modal_cursor = 0;
            break;
        case AS_CMD_AREXX_PORT:
            snprintf(app->status_msg, sizeof(app->status_msg), "ARexx Port: %s",
                     app->arexx_port[0] ? app->arexx_port : "AISHEET.1");
            break;
        case AS_CMD_ABOUT: app->modal = AS_MODAL_ABOUT; break;
        case AS_CMD_HELP:  app->modal = AS_MODAL_HELP; break;
        default: break;
    }
    app->need_redraw = 1;
}

/* ==================== Mouse & Keyboard Event Handling ==================== */

static void handle_modal_key(AsApp *app, const AsEvent *ev)
{
    if (ev->key == AS_KEY_ESC) {
        app->modal = AS_MODAL_NONE;
        app->need_redraw = 1;
        return;
    }
    if (app->modal == AS_MODAL_CLIP_HISTORY) {
        if (ev->key >= '1' && ev->key <= '8') {
            int idx = ev->key - '1';
            if (as_wb_clip_history_select(app->wb, idx)) {
                AsSheet *sh = as_wb_active(app->wb);
                if (sh) as_sheet_paste_special(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row, AS_PASTE_ALL);
                snprintf(app->status_msg, sizeof(app->status_msg), "Pasted clipboard history slot #%d", idx + 1);
            }
            app->modal = AS_MODAL_NONE;
            app->need_redraw = 1;
        } else if (ev->key == AS_KEY_RETURN) {
            if (as_wb_clip_history_select(app->wb, 0)) {
                AsSheet *sh = as_wb_active(app->wb);
                if (sh) as_sheet_paste_special(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row, AS_PASTE_ALL);
                as_strlcpy(app->status_msg, "Pasted clipboard history slot #1", sizeof(app->status_msg));
            }
            app->modal = AS_MODAL_NONE;
            app->need_redraw = 1;
        }
        return;
    }
    if (app->modal == AS_MODAL_FONT_PICKER) {
        int nf = as_fonts_count();
        int max_scroll = (nf > 10) ? (nf - 10) : 0;
        if (ev->key == AS_KEY_DOWN && app->font_picker_scroll < max_scroll) app->font_picker_scroll++;
        else if (ev->key == AS_KEY_UP && app->font_picker_scroll > 0) app->font_picker_scroll--;
        else if (ev->key == AS_KEY_PGDN) {
            app->font_picker_scroll += 5;
            if (app->font_picker_scroll > max_scroll) app->font_picker_scroll = max_scroll;
        } else if (ev->key == AS_KEY_PGUP) {
            app->font_picker_scroll -= 5;
            if (app->font_picker_scroll < 0) app->font_picker_scroll = 0;
        } else if (ev->key == AS_KEY_RETURN) {
            app->modal = AS_MODAL_NONE;
        }
        app->need_redraw = 1;
        return;
    }
    if (app->modal == AS_MODAL_ABOUT || app->modal == AS_MODAL_HELP) {
        if (ev->key == AS_KEY_RETURN) { app->modal = AS_MODAL_NONE; app->need_redraw = 1; }
        return;
    }
    if (ev->key == AS_KEY_RETURN) {
        AsSheet *sh = as_wb_active(app->wb);
        if (app->modal == AS_MODAL_GOTO) {
            uint32_t c, r;
            if (as_parse_cell_ref(app->modal_input, &c, &r, NULL)) {
                sh->cur_col = sh->sel_c0 = sh->sel_c1 = c;
                sh->cur_row = sh->sel_r0 = sh->sel_r1 = r;
                if (c < sh->scroll_col || c > sh->scroll_col + 6) sh->scroll_col = c;
                if (r < sh->scroll_row || r > sh->scroll_row + 15) sh->scroll_row = r;
            }
        } else if (app->modal == AS_MODAL_RENAME_SHEET && app->modal_input[0]) {
            as_strlcpy(sh->name, app->modal_input, sizeof(sh->name));
            app->wb->dirty = 1;
        } else if (app->modal == AS_MODAL_FIND && app->modal_input[0]) {
            for (size_t b = 0; b < sh->bucket_count; b++) {
                for (AsCell *cl = sh->buckets[b]; cl; cl = cl->next) {
                    char fmt[256];
                    as_sheet_format_cell(app->wb, cl, fmt, sizeof(fmt));
                    if (strstr(fmt, app->modal_input) || (cl->raw && strstr(cl->raw, app->modal_input))) {
                        sh->cur_col = sh->sel_c0 = sh->sel_c1 = cl->col;
                        sh->cur_row = sh->sel_r0 = sh->sel_r1 = cl->row;
                        sh->scroll_col = cl->col; sh->scroll_row = cl->row;
                        snprintf(app->status_msg, sizeof(app->status_msg), "Found match");
                        app->modal = AS_MODAL_NONE;
                        app->need_redraw = 1;
                        return;
                    }
                }
            }
            as_strlcpy(app->status_msg, "Text not found", sizeof(app->status_msg));
        } else if (app->modal == AS_MODAL_AREXX_CMD && app->modal_input[0]) {
            char rep[128] = "";
            int ok = as_ui_exec_arexx_line(app, app->modal_input, rep, sizeof(rep));
            if (ok) {
                if (rep[0]) snprintf(app->status_msg, sizeof(app->status_msg), "ARexx OK: %.120s", rep);
                else as_strlcpy(app->status_msg, "ARexx OK", sizeof(app->status_msg));
            } else {
                snprintf(app->status_msg, sizeof(app->status_msg), "ARexx ERR: %.120s", app->modal_input);
            }
        }
        app->modal = AS_MODAL_NONE;
        app->need_redraw = 1;
    } else if (ev->key == AS_KEY_BACKSPACE && app->modal_cursor > 0) {
        app->modal_input[--app->modal_cursor] = '\0';
        app->need_redraw = 1;
    } else if (ev->key >= 32 && ev->key < 127 && app->modal_cursor < 240) {
        app->modal_input[app->modal_cursor++] = (char)ev->key;
        app->modal_input[app->modal_cursor] = '\0';
        app->need_redraw = 1;
    }
}

void as_ui_handle_event(AsApp *app, const AsEvent *ev_in)
{
    if (!app || !ev_in) return;
    if (ev_in->type == AS_EV_QUIT) { app->running = 0; return; }
    if (ev_in->type == AS_EV_RESIZE) {
        app->win_w = ev_in->w > 320 ? ev_in->w : 320;
        app->win_h = ev_in->h > 200 ? ev_in->h : 200;
        app->need_redraw = 1;
        return;
    }
    if (ev_in->type == AS_EV_REDRAW) { app->need_redraw = 1; return; }
    if (ev_in->type == AS_EV_MENU) { as_ui_dispatch_cmd(app, ev_in->cmd); return; }

    /* Transform physical screen mouse coordinates into logical scaled coordinates */
    int lw = app->win_w > 0 ? app->win_w : 800;
    int lh = app->win_h > 0 ? app->win_h : 600;
    as_app_logical_size(app, &lw, &lh);
    AsEvent lev = *ev_in;
    if ((lev.type == AS_EV_MOUSEDOWN || lev.type == AS_EV_MOUSEUP || lev.type == AS_EV_MOUSEMOVE) &&
        app->win_w > 0 && app->win_h > 0 && (lw != app->win_w || lh != app->win_h)) {
        lev.x = (lev.x * lw) / app->win_w;
        lev.y = (lev.y * lh) / app->win_h;
    }
    const AsEvent *ev = &lev;
    if (ev->type == AS_EV_MOUSEMOVE) {
        extern int as_set_hover_pos(int mx, int my);
        if (as_set_hover_pos(ev->x, ev->y)) app->need_redraw = 1;
    }

    AsSheet *sh = as_wb_active(app->wb);
    if (!sh) return;

    if (app->modal != AS_MODAL_NONE) {
        if (ev->type == AS_EV_KEY) handle_modal_key(app, ev);
        else if (ev->type == AS_EV_MOUSEDOWN && app->modal == AS_MODAL_FONT_PICKER) {
            int dw = 400, dh = 260;
            int dx = (lw - dw) / 2, dy = (lh - dh) / 2;
            if (ev->x >= dx + 12 && ev->x <= dx + dw - 12 && ev->y >= dy + 34 && ev->y < dy + 234) {
                int row = (ev->y - (dy + 34)) / 20;
                int fid = app->font_picker_scroll + row;
                if (fid >= 0 && fid < as_fonts_count()) {
                    apply_style_to_selection(app, st_set_font, (void *)(uintptr_t)fid);
                    snprintf(app->status_msg, sizeof(app->status_msg), "Font: %s", as_fonts_name(fid));
                    app->modal = AS_MODAL_NONE;
                }
            } else {
                app->modal = AS_MODAL_NONE;
            }
            app->need_redraw = 1;
        } else if (ev->type == AS_EV_MOUSEDOWN && app->modal == AS_MODAL_CLIP_HISTORY) {
            int dw = 400, dh = 260;
            int dx = (lw - dw) / 2, dy = (lh - dh) / 2;
            if (ev->x >= dx + 12 && ev->x <= dx + dw - 12 && ev->y >= dy + 34 && ev->y < dy + 34 + AS_CLIP_HIST_MAX * 24) {
                int row = (ev->y - (dy + 34)) / 24;
                if (row >= 0 && row < app->wb->clip_hist_count && as_wb_clip_history_select(app->wb, row)) {
                    as_sheet_paste_special(app->wb, app->wb->active_sheet, sh->cur_col, sh->cur_row, AS_PASTE_ALL);
                    snprintf(app->status_msg, sizeof(app->status_msg), "Pasted clipboard history slot #%d", row + 1);
                }
            }
            app->modal = AS_MODAL_NONE;
            app->need_redraw = 1;
        }
        return;
    }

    if (ev->type == AS_EV_KEY) {
        if (app->editing_cell || app->editing_textblk) {
            int is_shift = (ev->mod & AS_MOD_SHIFT) != 0;
            int is_cmd = (ev->mod & (AS_MOD_CTRL | AS_MOD_AMIGA)) != 0;
            if (is_cmd && (ev->key == 'a' || ev->key == 'A')) {
                app->edit_sel_anchor = 0;
                app->edit_cursor = app->edit_len;
            } else if (is_cmd && (ev->key == 'c' || ev->key == 'C' || ev->key == 'x' || ev->key == 'X') && app->edit_buf) {
                if (app->edit_sel_anchor >= 0 && (size_t)app->edit_sel_anchor != app->edit_cursor) {
                    size_t s0 = (size_t)app->edit_sel_anchor < app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
                    size_t s1 = (size_t)app->edit_sel_anchor > app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
                    size_t n = s1 - s0;
                    char *tmp = (char *)malloc(n + 1);
                    if (tmp) {
                        memcpy(tmp, app->edit_buf + s0, n); tmp[n] = '\0';
                        as_plat_clip_write_text(tmp);
                        free(tmp);
                    }
                    if (ev->key == 'x' || ev->key == 'X') {
                        memmove(app->edit_buf + s0, app->edit_buf + s1, app->edit_len - s1 + 1);
                        app->edit_len -= n;
                        app->edit_cursor = s0;
                        app->edit_sel_anchor = -1;
                    }
                }
            } else if (is_cmd && (ev->key == 'v' || ev->key == 'V')) {
                as_ui_dispatch_cmd(app, AS_CMD_PASTE);
                return;
            } else if (ev->key == AS_KEY_ESC) {
                app->editing_cell = 0; app->editing_textblk = 0; app->edit_sel_anchor = -1;
            } else if (ev->key == AS_KEY_RETURN) {
                app->edit_sel_anchor = -1;
                commit_edit(app);
                if (sh->cur_row + 1 < AS_MAX_ROWS) {
                    sh->cur_row++; sh->sel_r0 = sh->sel_r1 = sh->cur_row;
                }
            } else if (ev->key == AS_KEY_BACKSPACE && app->edit_buf) {
                if (app->edit_sel_anchor >= 0 && (size_t)app->edit_sel_anchor != app->edit_cursor) {
                    size_t s0 = (size_t)app->edit_sel_anchor < app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
                    size_t s1 = (size_t)app->edit_sel_anchor > app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
                    memmove(app->edit_buf + s0, app->edit_buf + s1, app->edit_len - s1 + 1);
                    app->edit_len -= (s1 - s0);
                    app->edit_cursor = s0;
                    app->edit_sel_anchor = -1;
                } else if (app->edit_cursor > 0) {
                    memmove(app->edit_buf + app->edit_cursor - 1, app->edit_buf + app->edit_cursor,
                            app->edit_len - app->edit_cursor + 1);
                    app->edit_cursor--; app->edit_len--;
                }
            } else if (ev->key == AS_KEY_DELETE && app->edit_buf) {
                if (app->edit_sel_anchor >= 0 && (size_t)app->edit_sel_anchor != app->edit_cursor) {
                    size_t s0 = (size_t)app->edit_sel_anchor < app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
                    size_t s1 = (size_t)app->edit_sel_anchor > app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
                    memmove(app->edit_buf + s0, app->edit_buf + s1, app->edit_len - s1 + 1);
                    app->edit_len -= (s1 - s0);
                    app->edit_cursor = s0;
                    app->edit_sel_anchor = -1;
                } else if (app->edit_cursor < app->edit_len) {
                    memmove(app->edit_buf + app->edit_cursor, app->edit_buf + app->edit_cursor + 1,
                            app->edit_len - app->edit_cursor);
                    app->edit_len--;
                }
            } else if (ev->key == AS_KEY_LEFT) {
                if (is_shift) {
                    if (app->edit_sel_anchor < 0) app->edit_sel_anchor = (int)app->edit_cursor;
                    if (app->edit_cursor > 0) app->edit_cursor--;
                } else {
                    if (app->edit_sel_anchor >= 0 && (size_t)app->edit_sel_anchor != app->edit_cursor) {
                        app->edit_cursor = (size_t)app->edit_sel_anchor < app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
                    } else if (app->edit_cursor > 0) app->edit_cursor--;
                    app->edit_sel_anchor = -1;
                }
            } else if (ev->key == AS_KEY_RIGHT) {
                if (is_shift) {
                    if (app->edit_sel_anchor < 0) app->edit_sel_anchor = (int)app->edit_cursor;
                    if (app->edit_cursor < app->edit_len) app->edit_cursor++;
                } else {
                    if (app->edit_sel_anchor >= 0 && (size_t)app->edit_sel_anchor != app->edit_cursor) {
                        app->edit_cursor = (size_t)app->edit_sel_anchor > app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
                    } else if (app->edit_cursor < app->edit_len) app->edit_cursor++;
                    app->edit_sel_anchor = -1;
                }
            } else if (ev->key == AS_KEY_HOME) {
                if (is_shift) { if (app->edit_sel_anchor < 0) app->edit_sel_anchor = (int)app->edit_cursor; }
                else app->edit_sel_anchor = -1;
                app->edit_cursor = 0;
            } else if (ev->key == AS_KEY_END) {
                if (is_shift) { if (app->edit_sel_anchor < 0) app->edit_sel_anchor = (int)app->edit_cursor; }
                else app->edit_sel_anchor = -1;
                app->edit_cursor = app->edit_len;
            } else if (ev->key >= 32 && ev->key < 127) {
                if (app->edit_buf && app->edit_sel_anchor >= 0 && (size_t)app->edit_sel_anchor != app->edit_cursor) {
                    size_t s0 = (size_t)app->edit_sel_anchor < app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
                    size_t s1 = (size_t)app->edit_sel_anchor > app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
                    memmove(app->edit_buf + s0, app->edit_buf + s1, app->edit_len - s1 + 1);
                    app->edit_len -= (s1 - s0);
                    app->edit_cursor = s0;
                    app->edit_sel_anchor = -1;
                }
                edit_ensure(app, app->edit_len + 2);
                if (app->edit_buf && app->edit_len + 1 < app->edit_cap) {
                    memmove(app->edit_buf + app->edit_cursor + 1, app->edit_buf + app->edit_cursor,
                            app->edit_len - app->edit_cursor + 1);
                    app->edit_buf[app->edit_cursor++] = (char)ev->key;
                    app->edit_len++;
                }
            }
            app->need_redraw = 1;
            return;
        }

        int shift = (ev->mod & AS_MOD_SHIFT) != 0;
        switch (ev->key) {
            case AS_KEY_UP:    if (sh->cur_row > 0) sh->cur_row--; break;
            case AS_KEY_DOWN:  if (sh->cur_row + 1 < AS_MAX_ROWS) sh->cur_row++; break;
            case AS_KEY_LEFT:  if (sh->cur_col > 0) sh->cur_col--; break;
            case AS_KEY_RIGHT: if (sh->cur_col + 1 < AS_MAX_COLS) sh->cur_col++; break;
            case AS_KEY_TAB:   if (sh->cur_col + 1 < AS_MAX_COLS) sh->cur_col++; break;
            case AS_KEY_HOME:  sh->cur_col = 0; break;
            case AS_KEY_PGUP:  sh->cur_row = (sh->cur_row > 15) ? sh->cur_row - 15 : 0; break;
            case AS_KEY_PGDN:  sh->cur_row += 15; break;
            case AS_KEY_F1:    as_ui_dispatch_cmd(app, AS_CMD_HELP); return;
            case AS_KEY_F2:
                if (app->selected_obj_id > 0) as_ui_dispatch_cmd(app, AS_CMD_OBJ_EDIT_TEXT);
                else start_edit_cell(app, NULL);
                return;
            case AS_KEY_F9:    as_ui_dispatch_cmd(app, AS_CMD_RECALC); return;
            case AS_KEY_DELETE:as_ui_dispatch_cmd(app, AS_CMD_CLEAR_CELLS); return;
            case AS_KEY_RETURN:start_edit_cell(app, NULL); return;
            default:
                if (ev->key >= 32 && ev->key < 127) {
                    char s[2] = { (char)ev->key, '\0' };
                    start_edit_cell(app, s);
                    return;
                }
                return;
        }
        if (shift) {
            sh->sel_c1 = sh->cur_col; sh->sel_r1 = sh->cur_row;
        } else {
            sh->sel_c0 = sh->sel_c1 = sh->cur_col;
            sh->sel_r0 = sh->sel_r1 = sh->cur_row;
        }
        if (sh->cur_col < sh->scroll_col) sh->scroll_col = sh->cur_col;
        if (sh->cur_row < sh->scroll_row) sh->scroll_row = sh->cur_row;
        app->need_redraw = 1;
        return;
    }

    int tb_y, tb_h, fb_y, fb_h, grid_y, grid_h, tab_y, status_y;
    as_ui_layout_metrics(app, &tb_y, &tb_h, &fb_y, &fb_h, &grid_y, &grid_h, &tab_y, &status_y);

    if (ev->type == AS_EV_MOUSEDOWN) {
        /* 1. Tabbed Toolbar Hit-Testing */
        if (app->toolbars_visible && ev->y >= tb_y && ev->y < tb_y + tb_h) {
            if (app->tabbed_toolbars && ev->y < tb_y + 20) {
                if (ev->x >= lw - 64) {
                    as_ui_dispatch_cmd(app, AS_CMD_TOGGLE_TB_TABBED);
                    return;
                }
                int t = (ev->x - 6) / 77;
                if (t >= 0 && t < AS_TAB_COUNT) {
                    app->active_tab = t;
                    app->need_redraw = 1;
                }
                return;
            }
            /* Toolbar button row click */
            int row_tab = app->active_tab;
            if (!app->tabbed_toolbars) {
                int rel = ev->y - tb_y;
                if (rel < 29 && ev->x >= lw - 64) {
                    as_ui_dispatch_cmd(app, AS_CMD_TOGGLE_TB_TABBED);
                    return;
                }
                row_tab = (rel < 29) ? AS_TAB_HOME : (rel < 58 ? AS_TAB_FORMAT : AS_TAB_INSERT);
            }
            static const int cmds_home[] = {
                AS_CMD_NEW, AS_CMD_OPEN, AS_CMD_SAVE, AS_CMD_EXPORT_PDF_SHEET,
                AS_CMD_CUT, AS_CMD_COPY, AS_CMD_PASTE, AS_CMD_UNDO, AS_CMD_REDO,
                AS_CMD_AUTOSUM, AS_CMD_SORT_ASC, AS_CMD_SORT_DESC, AS_CMD_FIND,
                AS_CMD_ZOOM_OUT, AS_CMD_ZOOM_IN, 0
            };
            static const int ws_home[] = { 48, 52, 52, 46, 46, 52, 56, 52, 52, 48, 46, 46, 50, 26, 26, 0 };
            static const int cmds_fmt[] = {
                AS_CMD_FONT_PICKER, AS_CMD_FONT_SIZE_DN, AS_CMD_FONT_SIZE_UP,
                AS_CMD_STYLE_BOLD, AS_CMD_STYLE_ITALIC, AS_CMD_STYLE_UNDER,
                AS_CMD_ALIGN_LEFT, AS_CMD_ALIGN_CENTER, AS_CMD_ALIGN_RIGHT,
                AS_CMD_NFMT_CURRENCY, AS_CMD_NFMT_PERCENT, AS_CMD_NFMT_COMMA, AS_CMD_NFMT_FIXED,
                AS_CMD_BORDER_ALL, AS_CMD_BG_CYCLE, AS_CMD_FG_CYCLE, 0
            };
            static const int ws_fmt[] = { 62, 28, 28, 32, 32, 32, 28, 28, 28, 38, 26, 34, 34, 38, 42, 38, 0 };
            static const int cmds_ins[] = {
                AS_CMD_ROW_INSERT, AS_CMD_ROW_DELETE, AS_CMD_COL_INSERT, AS_CMD_COL_DELETE,
                AS_CMD_INS_IMAGE, AS_CMD_INS_TEXTBLOCK, AS_CMD_INS_CHART_BAR,
                AS_CMD_INS_CHART_LINE, AS_CMD_INS_CHART_PIE, AS_CMD_OBJ_FRONT, AS_CMD_OBJ_BACK, AS_CMD_OBJ_DELETE, 0
            };
            static const int ws_ins[] = { 48, 48, 48, 48, 64, 74, 48, 52, 48, 48, 44, 54, 0 };
            static const int cmds_data[] = {
                AS_CMD_RECALC, AS_CMD_TOGGLE_AUTOCALC, AS_CMD_TOGGLE_GRID, AS_CMD_TOGGLE_FORMULAS,
                AS_CMD_FREEZE_PANES, AS_CMD_SAVE_XLSX, AS_CMD_SAVE_WK1, AS_CMD_SAVE_CSV,
                AS_CMD_EXPORT_PDF_SEL, AS_CMD_DT_IMPORT_GFX, AS_CMD_DT_EXPORT_ILBM, 0
            };
            static const int ws_data[] = { 68, 44, 44, 54, 56, 50, 50, 40, 64, 56, 56, 0 };

            const int *cmds = (row_tab == AS_TAB_FORMAT) ? cmds_fmt :
                              (row_tab == AS_TAB_INSERT ? cmds_ins :
                              (row_tab == AS_TAB_DATA ? cmds_data : cmds_home));
            const int *ws   = (row_tab == AS_TAB_FORMAT) ? ws_fmt :
                              (row_tab == AS_TAB_INSERT ? ws_ins :
                              (row_tab == AS_TAB_DATA ? ws_data : ws_home));
            int bx = 4;
            for (int i = 0; cmds[i] != 0; i++) {
                if (ev->x >= bx && ev->x < bx + ws[i]) {
                    as_ui_dispatch_cmd(app, cmds[i]);
                    return;
                }
                bx += ws[i] + 3;
            }
            return;
        }

        /* 2. Formula Bar Click */
        if (ev->y >= fb_y && ev->y < fb_y + fb_h) {
            if (ev->x >= 112) {
                if (!app->editing_cell) start_edit_cell(app, NULL);
                int pos = (ev->x - 118 + 3) / 7;
                if (pos < 0) pos = 0;
                if ((size_t)pos > app->edit_len) pos = (int)app->edit_len;
                if (ev->mod & AS_MOD_SHIFT) {
                    if (app->edit_sel_anchor < 0) app->edit_sel_anchor = (int)app->edit_cursor;
                } else {
                    app->edit_sel_anchor = pos;
                }
                app->edit_cursor = (size_t)pos;
                app->drag_mode = 6;
                app->need_redraw = 1;
            } else if (ev->x >= 84 && ev->x < 108) start_edit_cell(app, "=SUM(");
            return;
        }

        /* 3. Bottom Sheet Tabs Click */
        if (ev->y >= tab_y && ev->y < status_y) {
            int sx = 6;
            for (int s = 0; s < app->wb->sheet_count; s++) {
                int sw = (int)strlen(app->wb->sheets[s]->name) * 7 + 18;
                if (sw < 54) sw = 54;
                if (ev->x >= sx && ev->x < sx + sw) {
                    app->wb->active_sheet = s;
                    app->selected_obj_id = 0;
                    app->need_redraw = 1;
                    return;
                }
                sx += sw + 2;
            }
            if (ev->x >= sx && ev->x < sx + 26) as_ui_dispatch_cmd(app, AS_CMD_SHEET_ADD);
            return;
        }

        /* 4. Grid & Embedded Object Hit-Test (DPI / Fit / Zoom scale aware) */
        if (ev->y >= grid_y + 20 && ev->y < grid_y + grid_h && ev->x >= 46) {
            if (app->editing_cell || app->editing_textblk) commit_edit(app);
            int sx_pct = 100, sy_pct = 100;
            as_app_effective_scale(app, &sx_pct, &sy_pct);
            /* Check embedded objects top-down */
            int scroll_px_x = 0, scroll_px_y = 0;
            for (uint32_t c = 0; c < sh->scroll_col; c++) scroll_px_x += as_sheet_col_width(sh, c);
            for (uint32_t r = 0; r < sh->scroll_row; r++) scroll_px_y += as_sheet_row_height(sh, r);
            for (int i = sh->obj_count - 1; i >= 0; i--) {
                AsObject *o = &sh->objects[i];
                int ox = 46 + ((o->x - scroll_px_x) * sx_pct) / 100;
                int oy = grid_y + 20 + ((o->y - scroll_px_y) * sy_pct) / 100;
                int ow = (o->w * sx_pct) / 100;
                int oh = (o->h * sy_pct) / 100;
                if (ev->x >= ox && ev->x <= ox + ow && ev->y >= oy && ev->y <= oy + oh) {
                    int shift_held = (ev->mod & AS_MOD_SHIFT) != 0;
                    if (!shift_held && app->selected_obj_id == o->id && o->type == AS_OBJ_TEXTBLOCK &&
                        ev->x < ox + ow - 10 && ev->y < oy + oh - 10) {
                        as_ui_dispatch_cmd(app, AS_CMD_OBJ_EDIT_TEXT);
                        return;
                    }
                    if (shift_held) {
                        o->selected = !o->selected;
                        app->selected_obj_id = o->selected ? o->id : 0;
                        if (app->selected_obj_id == 0) {
                            for (int k = sh->obj_count - 1; k >= 0; k--) {
                                if (sh->objects[k].selected) { app->selected_obj_id = sh->objects[k].id; break; }
                            }
                        }
                    } else {
                        if (!o->selected) {
                            for (int k = 0; k < sh->obj_count; k++) sh->objects[k].selected = 0;
                            o->selected = 1;
                        }
                        app->selected_obj_id = o->id;
                    }
                    app->drag_start_x = ev->x; app->drag_start_y = ev->y;
                    app->drag_orig_x = o->x; app->drag_orig_y = o->y;
                    app->drag_orig_w = o->w; app->drag_orig_h = o->h;
                    app->drag_mode = (ev->x >= ox + ow - 10 && ev->y >= oy + oh - 10) ? 5 : 4;
                    app->need_redraw = 1;
                    return;
                }
            }
            if (!(ev->mod & AS_MOD_SHIFT)) {
                for (int k = 0; k < sh->obj_count; k++) sh->objects[k].selected = 0;
                app->selected_obj_id = 0;
            }

            /* Locate cell using exact effective scale & minimum cell dimensions */
            uint32_t hit_c = sh->scroll_col, hit_r = sh->scroll_row;
            int cx = 46;
            for (uint32_t c = sh->scroll_col; c < AS_MAX_COLS && cx < lw; c++) {
                int cw = (as_sheet_col_width(sh, c) * sx_pct) / 100;
                if (cw < 16) cw = 16;
                if (ev->x < cx + cw) { hit_c = c; break; }
                cx += cw;
            }
            int cy = grid_y + 20;
            for (uint32_t r = sh->scroll_row; r < AS_MAX_ROWS && cy < grid_y + grid_h; r++) {
                int rh = (as_sheet_row_height(sh, r) * sy_pct) / 100;
                if (rh < 14) rh = 14;
                if (ev->y < cy + rh) { hit_r = r; break; }
                cy += rh;
            }
            sh->cur_col = sh->sel_c0 = sh->sel_c1 = hit_c;
            sh->cur_row = sh->sel_r0 = sh->sel_r1 = hit_r;
            app->drag_mode = 1;
            app->need_redraw = 1;
        }
    } else if (ev->type == AS_EV_MOUSEMOVE && app->drag_mode != 0) {
        if (app->drag_mode == 6 && app->editing_cell) {
            int pos = (ev->x - 118 + 3) / 7;
            if (pos < 0) pos = 0;
            if ((size_t)pos > app->edit_len) pos = (int)app->edit_len;
            app->edit_cursor = (size_t)pos;
            app->need_redraw = 1;
        } else if (app->drag_mode == 4 || app->drag_mode == 5) {
            int sx_pct = 100, sy_pct = 100;
            as_app_effective_scale(app, &sx_pct, &sy_pct);
            int dx = ((ev->x - app->drag_start_x) * 100) / (sx_pct ? sx_pct : 100);
            int dy = ((ev->y - app->drag_start_y) * 100) / (sy_pct ? sy_pct : 100);
            if (app->drag_mode == 4) {
                if (dx != 0 || dy != 0) {
                    for (int k = 0; k < sh->obj_count; k++) {
                        AsObject *ok = &sh->objects[k];
                        if ((ok->selected || ok->id == app->selected_obj_id) && !ok->locked) {
                            ok->x += dx; if (ok->x < 0) ok->x = 0;
                            ok->y += dy; if (ok->y < 0) ok->y = 0;
                        }
                    }
                    app->drag_start_x = ev->x;
                    app->drag_start_y = ev->y;
                    app->wb->dirty = 1;
                    app->need_redraw = 1;
                }
            } else {
                AsObject *o = as_sheet_find_object(sh, app->selected_obj_id);
                if (o) {
                    o->w = app->drag_orig_w + dx; if (o->w < 32) o->w = 32;
                    o->h = app->drag_orig_h + dy; if (o->h < 24) o->h = 24;
                    app->wb->dirty = 1;
                    app->need_redraw = 1;
                }
            }
        }
    } else if (ev->type == AS_EV_MOUSEUP) {
        app->drag_mode = 0;
    }
}

/* ==================== Full ARexx Command Host (55+ Commands) ==================== */

static int rx_next_tok(const char **p, char *out, size_t cap)
{
    const char *s = *p;
    size_t n = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) { if (cap) out[0] = '\0'; *p = s; return 0; }
    if (*s == '"' || *s == '\'') {
        char q = *s++;
        while (*s && *s != q) {
            if (n + 1 < cap) out[n++] = *s;
            s++;
        }
        if (*s == q) s++;
    } else {
        while (*s && !isspace((unsigned char)*s)) {
            if (n + 1 < cap) out[n++] = *s;
            s++;
        }
    }
    if (cap) out[n] = '\0';
    while (*s == ' ' || *s == '\t') s++;
    *p = s;
    return 1;
}

static int rx_parse_range(const char *s, uint32_t *c0, uint32_t *r0, uint32_t *c1, uint32_t *r1)
{
    const char *endp = NULL;
    if (!as_parse_cell_ref(s, c0, r0, &endp)) return 0;
    *c1 = *c0; *r1 = *r0;
    if (endp && (*endp == ':' || (*endp == '.' && endp[1] == '.'))) {
        endp += (*endp == ':') ? 1 : 2;
        if (!as_parse_cell_ref(endp, c1, r1, NULL)) return 0;
    }
    return 1;
}

int as_ui_exec_arexx_line(AsApp *app, const char *line, char *reply, size_t rcap)
{
    if (reply && rcap) reply[0] = '\0';
    if (!app || !app->wb || !line) return 0;
    while (*line == ' ' || *line == '\t') line++;
    if (!*line || *line == '#' || (line[0] == '/' && line[1] == '*')) return 1;

    /* Strip outer ARexx string quotes if a raw .rexx script line was passed to batch mode */
    char clean[512];
    size_t llen = strlen(line);
    if (llen >= 2 && ((line[0] == '\'' && line[llen - 1] == '\'') ||
                      (line[0] == '"'  && line[llen - 1] == '"'))) {
        size_t cl = llen - 2;
        if (cl >= sizeof(clean)) cl = sizeof(clean) - 1;
        memcpy(clean, line + 1, cl);
        clean[cl] = '\0';
        line = clean;
    }

    char cmd[64];
    if (!rx_next_tok(&line, cmd, sizeof(cmd))) return 1;

    /* Ignore Rexx preamble directives when running .rexx files in headless/batch fallback */
    if (as_strcasecmp(cmd, "OPTIONS") == 0 || as_strcasecmp(cmd, "ADDRESS") == 0 ||
        as_strcasecmp(cmd, "EXIT") == 0) {
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }

    AsSheet *sh = as_wb_active(app->wb);
    if (!sh) return 0;
    char a1[256], a2[256], a3[256], a4[256];

    /* ---- Info & Control ---- */
    if (as_strcasecmp(cmd, "VERSION") == 0) {
        if (reply) snprintf(reply, rcap, "AiSheet %s", AS_VERSION);
        return 1;
    }
    if (as_strcasecmp(cmd, "PORTNAME") == 0) {
        if (reply) as_strlcpy(reply, app->arexx_port[0] ? app->arexx_port : "AISHEET.1", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "STATUS") == 0) {
        as_strlcpy(app->status_msg, line, sizeof(app->status_msg));
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "QUIT") == 0) {
        app->running = 0;
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }

    /* ---- Workbook & File I/O ---- */
    if (as_strcasecmp(cmd, "NEW") == 0) {
        as_ui_dispatch_cmd(app, AS_CMD_NEW);
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "OPEN") == 0 || as_strcasecmp(cmd, "LOAD") == 0) {
        if (rx_next_tok(&line, a1, sizeof(a1)) && as_io_load_auto(app->wb, a1)) {
            as_strlcpy(app->wb->filename, a1, sizeof(app->wb->filename));
            app->need_redraw = 1;
            if (reply) as_strlcpy(reply, "OK", rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "SAVE") == 0 || as_strcasecmp(cmd, "SAVEAS") == 0) {
        const char *p = rx_next_tok(&line, a1, sizeof(a1)) ? a1 : app->wb->filename;
        if (p && *p && as_io_save_auto(app->wb, p)) {
            as_strlcpy(app->wb->filename, p, sizeof(app->wb->filename));
            app->wb->dirty = 0;
            if (reply) as_strlcpy(reply, "OK", rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "EXPORTPDF") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_export_pdf(app->wb, app->wb->active_sheet, a1, 0);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "EXPORTPDFSEL") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_export_pdf(app->wb, app->wb->active_sheet, a1, 1);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVEXLSX") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_xlsx(app->wb, a1);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVEXLS") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_xls(app->wb, app->wb->active_sheet, a1);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVEWK1") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_wk1(app->wb, app->wb->active_sheet, a1);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVEODS") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_ods(app->wb, a1);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVESYLK") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_sylk(app->wb, app->wb->active_sheet, a1);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVEDIF") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_dif(app->wb, app->wb->active_sheet, a1);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVEXML") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_xml(app->wb, a1);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVEHTML") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_html(app->wb, app->wb->active_sheet, a1);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVEJSON") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_json(app->wb, app->wb->active_sheet, a1);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVECSV") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_csv(app->wb, app->wb->active_sheet, a1, ',');
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVETSV") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_csv(app->wb, app->wb->active_sheet, a1, '\t');
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SAVEFTXT") == 0) {
        int ok = rx_next_tok(&line, a1, sizeof(a1)) && as_io_save_ftxt(app->wb, app->wb->active_sheet, a1, 0);
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }

    /* ---- Cell & Selection Access ---- */
    if (as_strcasecmp(cmd, "SETCELL") == 0) {
        uint32_t c, r;
        if (rx_next_tok(&line, a1, sizeof(a1)) && as_parse_cell_ref(a1, &c, &r, NULL)) {
            as_sheet_set_cell(app->wb, app->wb->active_sheet, c, r, line, 1);
            app->need_redraw = 1;
            if (reply) as_strlcpy(reply, "OK", rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "GETCELL") == 0) {
        uint32_t c, r;
        if (rx_next_tok(&line, a1, sizeof(a1)) && as_parse_cell_ref(a1, &c, &r, NULL)) {
            as_sheet_format_cell(app->wb, as_sheet_get(sh, c, r), reply, rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "GETRAW") == 0) {
        uint32_t c, r;
        if (rx_next_tok(&line, a1, sizeof(a1)) && as_parse_cell_ref(a1, &c, &r, NULL)) {
            AsCell *cl = as_sheet_get(sh, c, r);
            if (reply) as_strlcpy(reply, (cl && cl->raw) ? cl->raw : "", rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "GETVALUE") == 0) {
        uint32_t c, r;
        if (rx_next_tok(&line, a1, sizeof(a1)) && as_parse_cell_ref(a1, &c, &r, NULL)) {
            AsCell *cl = as_sheet_get(sh, c, r);
            if (reply) {
                if (cl && (cl->type == AS_CELL_NUMBER || (cl->type == AS_CELL_FORMULA && !cl->is_str_res)))
                    snprintf(reply, rcap, "%.12g", cl->num_val);
                else
                    as_strlcpy(reply, "0", rcap);
            }
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "CLEARCELL") == 0) {
        uint32_t c, r;
        if (rx_next_tok(&line, a1, sizeof(a1)) && as_parse_cell_ref(a1, &c, &r, NULL)) {
            as_sheet_clear_cell(app->wb, app->wb->active_sheet, c, r, 1);
            app->need_redraw = 1;
            if (reply) as_strlcpy(reply, "OK", rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "CLEAR") == 0) {
        as_ui_dispatch_cmd(app, AS_CMD_CLEAR_CELLS);
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "GOTO") == 0) {
        uint32_t c, r;
        if (rx_next_tok(&line, a1, sizeof(a1)) && as_parse_cell_ref(a1, &c, &r, NULL)) {
            sh->cur_col = sh->sel_c0 = sh->sel_c1 = c;
            sh->cur_row = sh->sel_r0 = sh->sel_r1 = r;
            app->need_redraw = 1;
            if (reply) as_strlcpy(reply, "OK", rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "SELECT") == 0) {
        uint32_t c0, r0, c1, r1;
        if (rx_next_tok(&line, a1, sizeof(a1)) && rx_parse_range(a1, &c0, &r0, &c1, &r1)) {
            if (rx_next_tok(&line, a2, sizeof(a2))) as_parse_cell_ref(a2, &c1, &r1, NULL);
            sh->cur_col = sh->sel_c0 = c0; sh->cur_row = sh->sel_r0 = r0;
            sh->sel_c1 = c1; sh->sel_r1 = r1;
            app->need_redraw = 1;
            if (reply) as_strlcpy(reply, "OK", rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "GETCUR") == 0) {
        char cn[16]; as_col_to_name(sh->cur_col, cn, sizeof(cn));
        if (reply) snprintf(reply, rcap, "%s%u", cn, (unsigned)(sh->cur_row + 1));
        return 1;
    }
    if (as_strcasecmp(cmd, "GETSEL") == 0) {
        uint32_t c0, r0, c1, r1;
        as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
        char n0[16], n1[16];
        as_col_to_name(c0, n0, sizeof(n0)); as_col_to_name(c1, n1, sizeof(n1));
        if (reply) snprintf(reply, rcap, "%s%u:%s%u", n0, (unsigned)(r0 + 1), n1, (unsigned)(r1 + 1));
        return 1;
    }
    if (as_strcasecmp(cmd, "DEFINENAME") == 0) {
        uint32_t c0, r0, c1, r1;
        if (rx_next_tok(&line, a1, sizeof(a1)) && rx_next_tok(&line, a2, sizeof(a2)) &&
            rx_parse_range(a2, &c0, &r0, &c1, &r1)) {
            int ok = as_wb_define_name(app->wb, a1, app->wb->active_sheet, c0, r0, c1, r1);
            if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
            return ok;
        }
        return 0;
    }

    /* ---- Sheets, Rows & Columns ---- */
    if (as_strcasecmp(cmd, "ADDSHEET") == 0) {
        int idx = as_wb_add_sheet(app->wb, rx_next_tok(&line, a1, sizeof(a1)) ? a1 : NULL);
        if (idx >= 0) {
            app->need_redraw = 1;
            if (reply) snprintf(reply, rcap, "%d", idx + 1);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "DELSHEET") == 0) {
        int idx = rx_next_tok(&line, a1, sizeof(a1)) ? (atoi(a1) - 1) : app->wb->active_sheet;
        int ok = as_wb_delete_sheet(app->wb, idx);
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, ok ? "OK" : "ERR", rcap);
        return ok;
    }
    if (as_strcasecmp(cmd, "SELECTSHEET") == 0) {
        if (rx_next_tok(&line, a1, sizeof(a1))) {
            int idx = as_wb_find_sheet(app->wb, a1);
            if (idx < 0 && isdigit((unsigned char)a1[0])) idx = atoi(a1) - 1;
            if (idx >= 0 && idx < app->wb->sheet_count) {
                app->wb->active_sheet = idx;
                app->need_redraw = 1;
                if (reply) as_strlcpy(reply, app->wb->sheets[idx]->name, rcap);
                return 1;
            }
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "RENAMESHEET") == 0) {
        if (rx_next_tok(&line, a1, sizeof(a1)) && a1[0]) {
            as_strlcpy(sh->name, a1, sizeof(sh->name));
            app->wb->dirty = 1; app->need_redraw = 1;
            if (reply) as_strlcpy(reply, "OK", rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "GETSHEET") == 0) {
        if (reply) as_strlcpy(reply, sh->name, rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "GETSHEETCOUNT") == 0) {
        if (reply) snprintf(reply, rcap, "%d", app->wb->sheet_count);
        return 1;
    }
    if (as_strcasecmp(cmd, "INSERTROW") == 0) {
        uint32_t r = rx_next_tok(&line, a1, sizeof(a1)) ? (uint32_t)(atoi(a1) > 0 ? atoi(a1) - 1 : 0) : sh->cur_row;
        as_sheet_insert_row(app->wb, app->wb->active_sheet, r);
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "DELETEROW") == 0) {
        uint32_t r = rx_next_tok(&line, a1, sizeof(a1)) ? (uint32_t)(atoi(a1) > 0 ? atoi(a1) - 1 : 0) : sh->cur_row;
        as_sheet_delete_row(app->wb, app->wb->active_sheet, r);
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "INSERTCOL") == 0) {
        uint32_t c = sh->cur_col;
        if (rx_next_tok(&line, a1, sizeof(a1))) {
            uint32_t rtmp; char tmp[32]; snprintf(tmp, sizeof(tmp), "%s1", a1);
            if (!as_parse_cell_ref(tmp, &c, &rtmp, NULL)) c = (uint32_t)(atoi(a1) > 0 ? atoi(a1) - 1 : 0);
        }
        as_sheet_insert_col(app->wb, app->wb->active_sheet, c);
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "DELETECOL") == 0) {
        uint32_t c = sh->cur_col;
        if (rx_next_tok(&line, a1, sizeof(a1))) {
            uint32_t rtmp; char tmp[32]; snprintf(tmp, sizeof(tmp), "%s1", a1);
            if (!as_parse_cell_ref(tmp, &c, &rtmp, NULL)) c = (uint32_t)(atoi(a1) > 0 ? atoi(a1) - 1 : 0);
        }
        as_sheet_delete_col(app->wb, app->wb->active_sheet, c);
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "SETCOLWIDTH") == 0) {
        if (rx_next_tok(&line, a1, sizeof(a1)) && rx_next_tok(&line, a2, sizeof(a2))) {
            uint32_t c = 0, rtmp; char tmp[32]; snprintf(tmp, sizeof(tmp), "%s1", a1);
            if (!as_parse_cell_ref(tmp, &c, &rtmp, NULL)) c = (uint32_t)(atoi(a1) > 0 ? atoi(a1) - 1 : 0);
            as_sheet_set_col_width(sh, c, atoi(a2));
            app->need_redraw = 1;
            if (reply) as_strlcpy(reply, "OK", rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "SETROWHEIGHT") == 0) {
        if (rx_next_tok(&line, a1, sizeof(a1)) && rx_next_tok(&line, a2, sizeof(a2))) {
            uint32_t r = (uint32_t)(atoi(a1) > 0 ? atoi(a1) - 1 : 0);
            as_sheet_set_row_height(sh, r, atoi(a2));
            app->need_redraw = 1;
            if (reply) as_strlcpy(reply, "OK", rcap);
            return 1;
        }
        return 0;
    }

    /* ---- Calculation & Data Handling ---- */
    if (as_strcasecmp(cmd, "RECALC") == 0) {
        as_wb_recalc(app->wb); app->need_redraw = 1;
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "AUTOCALC") == 0) {
        if (rx_next_tok(&line, a1, sizeof(a1)))
            app->wb->auto_calc = (as_strcasecmp(a1, "OFF") != 0 && strcmp(a1, "0") != 0);
        if (reply) as_strlcpy(reply, app->wb->auto_calc ? "ON" : "OFF", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "SORT") == 0) {
        int asc = !(rx_next_tok(&line, a1, sizeof(a1)) && as_strcasecmp(a1, "DESC") == 0);
        as_sheet_sort_selection(app->wb, app->wb->active_sheet, asc);
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "FILLDOWN") == 0)    { as_ui_dispatch_cmd(app, AS_CMD_FILL_DOWN);    if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "FILLRIGHT") == 0)   { as_ui_dispatch_cmd(app, AS_CMD_FILL_RIGHT);   if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "REMOVEDUPES") == 0) { as_ui_dispatch_cmd(app, AS_CMD_REMOVE_DUPES); if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "TRANSPOSE") == 0)   { as_ui_dispatch_cmd(app, AS_CMD_TRANSPOSE);    if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "AUTOSUM") == 0)     { as_ui_dispatch_cmd(app, AS_CMD_AUTOSUM);      if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "UNDO") == 0)        { int ok = as_wb_undo(app->wb); app->need_redraw = 1; if (reply) as_strlcpy(reply, ok ? "OK" : "EMPTY", rcap); return ok; }
    if (as_strcasecmp(cmd, "REDO") == 0)        { int ok = as_wb_redo(app->wb); app->need_redraw = 1; if (reply) as_strlcpy(reply, ok ? "OK" : "EMPTY", rcap); return ok; }

    /* ---- Formatting & Typography ---- */
    if (as_strcasecmp(cmd, "SETBOLD") == 0)      { as_ui_dispatch_cmd(app, AS_CMD_STYLE_BOLD);   if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "SETITALIC") == 0)    { as_ui_dispatch_cmd(app, AS_CMD_STYLE_ITALIC); if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "SETUNDERLINE") == 0) { as_ui_dispatch_cmd(app, AS_CMD_STYLE_UNDER);  if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "SETALIGN") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        if (as_strcasecmp(a1, "LEFT") == 0) as_ui_dispatch_cmd(app, AS_CMD_ALIGN_LEFT);
        else if (as_strcasecmp(a1, "CENTER") == 0) as_ui_dispatch_cmd(app, AS_CMD_ALIGN_CENTER);
        else if (as_strcasecmp(a1, "RIGHT") == 0) as_ui_dispatch_cmd(app, AS_CMD_ALIGN_RIGHT);
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "SETFORMAT") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        if (as_strcasecmp(a1, "FIXED") == 0) as_ui_dispatch_cmd(app, AS_CMD_NFMT_FIXED);
        else if (as_strcasecmp(a1, "CURRENCY") == 0) as_ui_dispatch_cmd(app, AS_CMD_NFMT_CURRENCY);
        else if (as_strcasecmp(a1, "PERCENT") == 0) as_ui_dispatch_cmd(app, AS_CMD_NFMT_PERCENT);
        else if (as_strcasecmp(a1, "SCI") == 0) as_ui_dispatch_cmd(app, AS_CMD_NFMT_SCI);
        else if (as_strcasecmp(a1, "COMMA") == 0) as_ui_dispatch_cmd(app, AS_CMD_NFMT_COMMA);
        else if (as_strcasecmp(a1, "DATE") == 0) as_ui_dispatch_cmd(app, AS_CMD_NFMT_DATE);
        else as_ui_dispatch_cmd(app, AS_CMD_NFMT_GENERAL);
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "SETFONT") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        int fid = as_fonts_find_by_name(a1);
        if (fid < 0) fid = as_fonts_open_file(a1);
        if (fid >= 0) {
            apply_style_to_selection(app, st_set_font, (void *)(uintptr_t)fid);
            if (reply) as_strlcpy(reply, as_fonts_name(fid), rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "SETFONTSIZE") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        int sz = atoi(a1);
        if (sz >= 6 && sz <= 72) {
            uint32_t c0, r0, c1, r1;
            as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
            for (uint32_t r = r0; r <= r1; r++)
                for (uint32_t c = c0; c <= c1; c++) {
                    AsCell *cl = as_sheet_get_or_create(sh, c, r);
                    if (cl) cl->style.font_size = (uint8_t)sz;
                }
            app->need_redraw = 1;
            if (reply) as_strlcpy(reply, "OK", rcap);
            return 1;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "GETFONTS") == 0) {
        if (reply) snprintf(reply, rcap, "%d", as_fonts_count());
        return 1;
    }

    /* ---- Enhanced Clipboard ---- */
    if (as_strcasecmp(cmd, "CUT") == 0)            { as_ui_dispatch_cmd(app, AS_CMD_CUT);             if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "COPY") == 0)           { as_ui_dispatch_cmd(app, AS_CMD_COPY);            if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "COPYCSV") == 0)        { as_ui_dispatch_cmd(app, AS_CMD_CLIP_COPY_CSV);   if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "PASTE") == 0)          { as_ui_dispatch_cmd(app, AS_CMD_PASTE);           if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "PASTEVALUES") == 0)    { as_ui_dispatch_cmd(app, AS_CMD_PASTE_VALUES);    if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "PASTEFORMULAS") == 0)  { as_ui_dispatch_cmd(app, AS_CMD_PASTE_FORMULAS);  if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "PASTEFORMATS") == 0)   { as_ui_dispatch_cmd(app, AS_CMD_PASTE_FORMATS);   if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "PASTETRANSPOSE") == 0) { as_ui_dispatch_cmd(app, AS_CMD_PASTE_TRANSPOSE); if (reply) as_strlcpy(reply, "OK", rcap); return 1; }
    if (as_strcasecmp(cmd, "SETCLIPUNIT") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        int u = atoi(a1);
        if (u < 0) u = 0;
        if (u > 9) u %= 10;
        app->clip_unit = u;
        as_plat_clip_set_unit(u);
        if (reply) snprintf(reply, rcap, "%d", u);
        return 1;
    }

    /* ---- Embedded Objects (Text Blocks, Charts, Graphics) ---- */
    if (as_strcasecmp(cmd, "ADDTEXTBLOCK") == 0) {
        if (rx_next_tok(&line, a1, sizeof(a1)) && rx_next_tok(&line, a2, sizeof(a2)) &&
            rx_next_tok(&line, a3, sizeof(a3)) && rx_next_tok(&line, a4, sizeof(a4))) {
            int id = as_sheet_add_textblock(sh, *line ? line : "Text Block",
                                            atoi(a1), atoi(a2), atoi(a3), atoi(a4));
            app->selected_obj_id = id; app->wb->dirty = 1; app->need_redraw = 1;
            if (reply) snprintf(reply, rcap, "%d", id);
            return id > 0;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "ADDCHART") == 0) {
        uint32_t c0, r0, c1, r1;
        if (rx_next_tok(&line, a1, sizeof(a1)) && rx_next_tok(&line, a2, sizeof(a2)) &&
            rx_parse_range(a2, &c0, &r0, &c1, &r1)) {
            int kind = AS_CHART_BAR;
            if (as_strcasecmp(a1, "LINE") == 0) kind = AS_CHART_LINE;
            else if (as_strcasecmp(a1, "PIE") == 0) kind = AS_CHART_PIE;
            int id = as_sheet_add_chart(sh, kind, c0, r0, c1, r1, *line ? line : "Chart", 240, 40, 300, 180);
            app->selected_obj_id = id; app->wb->dirty = 1; app->need_redraw = 1;
            if (reply) snprintf(reply, rcap, "%d", id);
            return id > 0;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "ADDIMAGE") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        uint32_t *px = NULL; int iw = 0, ih = 0;
        if (as_img_load_file(a1, &px, &iw, &ih)) {
            int ox = rx_next_tok(&line, a2, sizeof(a2)) ? atoi(a2) : 80;
            int oy = rx_next_tok(&line, a3, sizeof(a3)) ? atoi(a3) : 40;
            int ow = rx_next_tok(&line, a4, sizeof(a4)) ? atoi(a4) : (iw > 320 ? 320 : iw);
            int oh = (ih * ow) / (iw ? iw : 1);
            int id = as_sheet_add_image(sh, px, iw, ih, ox, oy, ow, oh, a1);
            free(px);
            app->selected_obj_id = id; app->wb->dirty = 1; app->need_redraw = 1;
            if (reply) snprintf(reply, rcap, "%d", id);
            return id > 0;
        }
        return 0;
    }
    if (as_strcasecmp(cmd, "DELETEOBJECT") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        as_sheet_delete_object(sh, atoi(a1));
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }

    /* ---- View, Scaling & Toolbars ---- */
    if (as_strcasecmp(cmd, "ZOOM") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        if (as_strcasecmp(a1, "FITWIDTH") == 0) app->fit_mode = 1;
        else if (as_strcasecmp(a1, "FITSHEET") == 0 || as_strcasecmp(a1, "FITPAGE") == 0) app->fit_mode = 2;
        else {
            int z = atoi(a1); if (z < 25) z = 25; if (z > 400) z = 400;
            app->fit_mode = 0; app->zoom_pct = z;
        }
        app->need_redraw = 1;
        if (reply) snprintf(reply, rcap, "%d", app->zoom_pct);
        return 1;
    }
    if (as_strcasecmp(cmd, "SETDPI") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        int d = atoi(a1); if (d < 36) d = 36; if (d > 288) d = 288;
        app->dpi_x = app->dpi_y = d; app->need_redraw = 1;
        if (reply) snprintf(reply, rcap, "%d", d);
        return 1;
    }
    if (as_strcasecmp(cmd, "SCREENSCALE") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        if (as_strcasecmp(a1, "AUTO") == 0) app->ui_scale_pct = 0;
        else {
            int s = atoi(a1); if (s < 75) s = 75; if (s > 200) s = 200;
            app->ui_scale_pct = s;
        }
        app->need_redraw = 1;
        if (reply) snprintf(reply, rcap, "%d", as_app_screen_scale(app));
        return 1;
    }
    if (as_strcasecmp(cmd, "TAB") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        if (as_strcasecmp(a1, "HOME") == 0) app->active_tab = AS_TAB_HOME;
        else if (as_strcasecmp(a1, "FORMAT") == 0) app->active_tab = AS_TAB_FORMAT;
        else if (as_strcasecmp(a1, "INSERT") == 0) app->active_tab = AS_TAB_INSERT;
        else if (as_strcasecmp(a1, "DATA") == 0) app->active_tab = AS_TAB_DATA;
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, "OK", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "SHOWGRID") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        app->wb->show_grid = (as_strcasecmp(a1, "OFF") != 0 && strcmp(a1, "0") != 0);
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, app->wb->show_grid ? "ON" : "OFF", rcap);
        return 1;
    }
    if (as_strcasecmp(cmd, "SHOWFORMULAS") == 0 && rx_next_tok(&line, a1, sizeof(a1))) {
        app->wb->show_formulas = (as_strcasecmp(a1, "OFF") != 0 && strcmp(a1, "0") != 0);
        app->need_redraw = 1;
        if (reply) as_strlcpy(reply, app->wb->show_formulas ? "ON" : "OFF", rcap);
        return 1;
    }

    return 0;
}

int as_ui_exec_arexx_file(AsApp *app, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512], rep[128];
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
        as_ui_exec_arexx_line(app, line, rep, sizeof(rep));
    }
    fclose(f);
    return 1;
}
