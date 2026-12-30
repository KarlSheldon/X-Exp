#include "fw.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void fw_ui_set_status(FwApp *app, const char *fmt, ...)
{
    va_list ap;
    if (!app || !fmt) return;
    va_start(ap, fmt);
    vsnprintf(app->status_msg, sizeof(app->status_msg), fmt, ap);
    va_end(ap);
    app->dirty_render = 1;
}

void fw_ui_sync_chrome(FwApp *app)
{
    if (app && app->on_chrome_sync) app->on_chrome_sync(app);
}

void fw_ui_refresh_file_list(FwApp *app, const char *dir)
{
    if (dir && *dir) fw_strlcpy(app->dlg_dir, dir, sizeof(app->dlg_dir));
    app->dlg_file_count = fw_plat_list_dir(app->dlg_dir, app->dlg_files, 96);
    app->dlg_file_scroll = 0;
    app->dlg_sel_idx = 0;
}

static void join_path(char *out, size_t cap, const char *dir, const char *name)
{
    size_t n;
    if (!dir || !*dir || strcmp(dir, ".") == 0 ||
        strchr(name, ':') || name[0] == '/') {
        fw_strlcpy(out, name, cap);
        return;
    }
    n = strlen(dir);
    if (dir[n - 1] == '/' || dir[n - 1] == ':') {
        snprintf(out, cap, "%s%s", dir, name);
    } else {
        snprintf(out, cap, "%s/%s", dir, name);
    }
}

static int is_file_dlg_id(int dlg_id)
{
    return dlg_id == FW_DLG_FILE_OPEN || dlg_id == FW_DLG_FILE_SAVE ||
           dlg_id == FW_DLG_FILE_SAVE_DOCX || dlg_id == FW_DLG_FILE_SAVE_RTF ||
           dlg_id == FW_DLG_FILE_SAVE_ODT || dlg_id == FW_DLG_FILE_SAVE_HTML ||
           dlg_id == FW_DLG_FILE_SAVE_MD || dlg_id == FW_DLG_FILE_SAVE_GUIDE ||
           dlg_id == FW_DLG_FILE_EXPORT_PDF ||
           dlg_id == FW_DLG_FILE_IMPORT_ANY || dlg_id == FW_DLG_FILE_IMPORT_TEXT ||
           dlg_id == FW_DLG_FILE_IMPORT_TABLE ||
           dlg_id == FW_DLG_FILE_CLIP_IMPORT || dlg_id == FW_DLG_FILE_CLIP_EXPORT ||
           dlg_id == FW_DLG_FILE_ILBM || dlg_id == FW_DLG_FILE_MERGE ||
           dlg_id == FW_DLG_FILE_AREXX || dlg_id == FW_DLG_FILE_AREXX_SAVE ||
           dlg_id == FW_DLG_FILE_FONT;
}

static void exec_file_dlg_choice(FwApp *app, int dlg_id, const char *chosen)
{
    char err[128] = "";
    if (dlg_id == FW_DLG_FILE_OPEN) {
        if (fw_import_any_file(app, chosen, 0, err, sizeof(err))) {
            app->layout.dirty = 1; app->cur_page = 0; app->scroll_y = 0;
            fw_ui_set_status(app, "Opened %s", chosen);
        } else fw_ui_set_status(app, "Error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_SAVE) {
        fw_layout_compute(&app->layout, &app->doc);
        if (fw_save_document_auto(&app->doc, &app->layout, chosen, &app->prefs, err, sizeof(err)))
            fw_ui_set_status(app, "Saved %s", chosen);
        else fw_ui_set_status(app, "Error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_SAVE_DOCX) {
        if (fw_export_docx(&app->doc, chosen, err, sizeof(err))) {
            fw_strlcpy(app->doc.filename, chosen, sizeof(app->doc.filename));
            app->doc.modified = 0;
            fw_ui_set_status(app, "Saved DOCX: %s", chosen);
        } else fw_ui_set_status(app, "Error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_SAVE_ODT) {
        if (fw_export_odt(&app->doc, chosen, err, sizeof(err))) {
            fw_strlcpy(app->doc.filename, chosen, sizeof(app->doc.filename));
            app->doc.modified = 0;
            fw_ui_set_status(app, "Saved ODT: %s", chosen);
        } else fw_ui_set_status(app, "Error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_SAVE_RTF) {
        if (fw_export_rtf(&app->doc, chosen, err, sizeof(err))) {
            fw_strlcpy(app->doc.filename, chosen, sizeof(app->doc.filename));
            app->doc.modified = 0;
            fw_ui_set_status(app, "Saved RTF: %s", chosen);
        } else fw_ui_set_status(app, "Error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_SAVE_HTML) {
        if (fw_export_html(&app->doc, chosen, err, sizeof(err))) {
            fw_strlcpy(app->doc.filename, chosen, sizeof(app->doc.filename));
            app->doc.modified = 0;
            fw_ui_set_status(app, "Saved HTML: %s", chosen);
        } else fw_ui_set_status(app, "Error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_SAVE_MD) {
        if (fw_export_markdown(&app->doc, chosen, err, sizeof(err))) {
            fw_strlcpy(app->doc.filename, chosen, sizeof(app->doc.filename));
            app->doc.modified = 0;
            fw_ui_set_status(app, "Saved Markdown: %s", chosen);
        } else fw_ui_set_status(app, "Error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_SAVE_GUIDE) {
        if (fw_export_amigaguide(&app->doc, chosen, err, sizeof(err))) {
            fw_strlcpy(app->doc.filename, chosen, sizeof(app->doc.filename));
            app->doc.modified = 0;
            fw_ui_set_status(app, "Saved Guide: %s", chosen);
        } else fw_ui_set_status(app, "Error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_EXPORT_PDF) {
        fw_layout_compute(&app->layout, &app->doc);
        if (fw_export_pdf(&app->doc, &app->layout, chosen, err, sizeof(err)))
            fw_ui_set_status(app, "Exported PDF: %s", chosen);
        else fw_ui_set_status(app, "Error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_IMPORT_ANY) {
        if (fw_import_any_file(app, chosen, 1, err, sizeof(err)))
            fw_ui_set_status(app, "Imported %s", chosen);
        else fw_ui_set_status(app, "Import error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_IMPORT_TEXT) {
        if (fw_import_text_at_cursor(&app->doc, chosen, err, sizeof(err))) {
            app->layout.dirty = 1;
            fw_ui_set_status(app, "Inserted text from %s", chosen);
        } else fw_ui_set_status(app, "Import error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_IMPORT_TABLE) {
        if (fw_import_table_file(&app->doc, chosen, err, sizeof(err))) {
            app->layout.dirty = 1;
            fw_ui_set_status(app, "Inserted table from %s", chosen);
        } else fw_ui_set_status(app, "Table error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_CLIP_IMPORT) {
        if (!fw_clip_import_file(app, chosen, err, sizeof(err)))
            fw_ui_set_status(app, "Clipboard load error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_CLIP_EXPORT) {
        if (!fw_clip_export_file(app, chosen, err, sizeof(err)))
            fw_ui_set_status(app, "Clipboard save error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_ILBM) {
        if (fw_import_graphic_file(app, chosen, err, sizeof(err))) {
            fw_ui_set_status(app, "Inserted graphic: %s", chosen);
        } else fw_ui_set_status(app, "Graphic error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_MERGE) {
        int recs = 0;
        if (fw_print_merge(&app->doc, chosen, "MergedOutput.txt", 0, &recs, err, sizeof(err)))
            fw_ui_set_status(app, "Merged %d records -> MergedOutput.txt", recs);
        else fw_ui_set_status(app, "Merge err: %s", err);
    } else if (dlg_id == FW_DLG_FILE_AREXX) {
        char rep[128] = "";
        int arc = fw_arexx_dispatch_file(app, chosen, rep, sizeof(rep));
        fw_arexx_log_add(app, chosen, arc, rep);
        fw_ui_set_status(app, "%s", rep);
    } else if (dlg_id == FW_DLG_FILE_AREXX_SAVE) {
        if (!fw_arexx_record_save(app, chosen, err, sizeof(err)))
            fw_ui_set_status(app, "Save macro error: %s", err);
    } else if (dlg_id == FW_DLG_FILE_FONT) {
        int fid = fw_fonts_open_file(chosen);
        if (fid >= 0) {
            FwTextAttr a; memset(&a, 0, sizeof(a));
            a.font_id = (uint8_t)fid;
            fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_FONT);
            app->layout.dirty = 1;
            fw_ui_set_status(app, "Loaded font: %s", fw_fonts_name(fid));
        } else {
            fw_ui_set_status(app, "Failed to load font: %s", chosen);
        }
    }
}

static void open_file_dlg(FwApp *app, int dlg_id, const char *init_dir, const char *def_name)
{
    char chosen[256] = "";
    if (app->on_file_dialog && is_file_dlg_id(dlg_id)) {
        int is_save = (dlg_id == FW_DLG_FILE_SAVE || dlg_id == FW_DLG_FILE_SAVE_DOCX ||
                       dlg_id == FW_DLG_FILE_SAVE_ODT || dlg_id == FW_DLG_FILE_SAVE_RTF ||
                       dlg_id == FW_DLG_FILE_SAVE_HTML || dlg_id == FW_DLG_FILE_SAVE_MD ||
                       dlg_id == FW_DLG_FILE_SAVE_GUIDE || dlg_id == FW_DLG_FILE_EXPORT_PDF ||
                       dlg_id == FW_DLG_FILE_CLIP_EXPORT || dlg_id == FW_DLG_FILE_AREXX_SAVE);
        const char *title =
            dlg_id == FW_DLG_FILE_SAVE ? "Save Document" :
            dlg_id == FW_DLG_FILE_SAVE_DOCX ? "Save As DOCX" :
            dlg_id == FW_DLG_FILE_SAVE_ODT ? "Save As ODT" :
            dlg_id == FW_DLG_FILE_SAVE_RTF ? "Save As RTF" :
            dlg_id == FW_DLG_FILE_SAVE_HTML ? "Save As HTML5" :
            dlg_id == FW_DLG_FILE_SAVE_MD ? "Save As Markdown" :
            dlg_id == FW_DLG_FILE_SAVE_GUIDE ? "Save As AmigaGuide" :
            dlg_id == FW_DLG_FILE_EXPORT_PDF ? "Export PDF" :
            dlg_id == FW_DLG_FILE_IMPORT_ANY ? "Import DataType / File" :
            dlg_id == FW_DLG_FILE_IMPORT_TEXT ? "Import Text / Document" :
            dlg_id == FW_DLG_FILE_IMPORT_TABLE ? "Import Table / Spreadsheet" :
            dlg_id == FW_DLG_FILE_CLIP_IMPORT ? "Load Clipboard File" :
            dlg_id == FW_DLG_FILE_CLIP_EXPORT ? "Save Clipboard File" :
            dlg_id == FW_DLG_FILE_AREXX_SAVE ? "Save ARexx Macro" :
            dlg_id == FW_DLG_FILE_ILBM ? "Insert Graphic (ILBM/PNG/BMP/GIF/DT)" :
            dlg_id == FW_DLG_FILE_FONT ? "Open Font" : "Select File";
        int rc = app->on_file_dialog(app, is_save, title, init_dir, chosen, sizeof(chosen));
        if (rc == 1 && chosen[0]) {
            exec_file_dlg_choice(app, dlg_id, chosen);
            fw_ui_sync_chrome(app);
            return;
        }
        if (rc == 0) return; /* user cancelled native ASL requester */
        /* rc < 0 means fall back to built-in requester */
    }
    app->dlg_id = dlg_id;
    app->dlg_msg[0] = '\0';
    fw_strlcpy(app->dlg_buf1, def_name ? def_name : "", sizeof(app->dlg_buf1));
    fw_ui_refresh_file_list(app, init_dir && *init_dir ? init_dir : ".");
    app->dirty_render = 1;
}

static void populate_opt_dlg(FwApp *app)
{
    int i;
    app->dlg_item_count = 0;
    if (app->dlg_id == FW_DLG_PAGE_SETUP) {
        const FwPageSetup *s = &app->doc.setup;
        snprintf(app->dlg_items[0], 48, "Paper: %s", s->page_w == 5950 ? "A4" : (s->page_h == 10080 ? "Legal" : "US Letter"));
        snprintf(app->dlg_items[1], 48, "Orientation: %s", s->landscape ? "Landscape" : "Portrait");
        snprintf(app->dlg_items[2], 48, "Columns: %d", (int)s->columns);
        snprintf(app->dlg_items[3], 48, "Margins L/R: %d.%d in.", (int)(s->margin_left / 720), (int)(((s->margin_left % 720) * 10) / 720));
        snprintf(app->dlg_items[4], 48, "Margins T/B: %d.%d in.", (int)(s->margin_top / 720), (int)(((s->margin_top % 720) * 10) / 720));
        snprintf(app->dlg_items[5], 48, "Header/Footer: %d.%d in.", (int)(s->header_h / 720), (int)(((s->header_h % 720) * 10) / 720));
        snprintf(app->dlg_items[6], 48, "First Page #: %d", (int)s->first_page_num);
        app->dlg_item_count = 7;
    } else if (app->dlg_id == FW_DLG_TYPE_SPECS) {
        const FwTextAttr *a = &app->doc.cur_attr;
        snprintf(app->dlg_items[0], 48, "Font: %s", fw_font_name(a->font_id));
        snprintf(app->dlg_items[1], 48, "Size: %d pt", (int)a->size_pt);
        snprintf(app->dlg_items[2], 48, "Bold: %s", (a->style_flags & FW_STYLE_BOLD) ? "ON" : "OFF");
        snprintf(app->dlg_items[3], 48, "Italic: %s (Oblique %d%%)", (a->style_flags & FW_STYLE_ITALIC) ? "ON" : "OFF", (int)a->oblique_pct);
        snprintf(app->dlg_items[4], 48, "Underline: %s", (a->style_flags & FW_STYLE_UNDERLINE) ? "ON" : "OFF");
        snprintf(app->dlg_items[5], 48, "Position: %s", a->position == FW_POS_SUPER ? "Super" : (a->position == FW_POS_SUB ? "Sub" : "Normal"));
        snprintf(app->dlg_items[6], 48, "Width: %d%% | Case: %s", (int)a->width_pct,
                 a->case_mode == FW_CASE_ALLCAPS ? "ALL" : (a->case_mode == FW_CASE_SMALLCAPS ? "Small" : "Norm"));
        snprintf(app->dlg_items[7], 48, "Color Index: %d", (int)a->color_idx);
        app->dlg_item_count = 8;
    } else if (app->dlg_id == FW_DLG_PARAGRAPH) {
        FwParaFmt *f = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt;
        snprintf(app->dlg_items[0], 48, "Align: %s", f->align == 1 ? "Center" : (f->align == 2 ? "Right" : (f->align == 3 ? "Full" : "Left")));
        snprintf(app->dlg_items[1], 48, "Spacing: %s", f->spacing == 1 ? "1.5x" : (f->spacing == 2 ? "Double" : (f->spacing == 3 ? "Variable" : "Single")));
        snprintf(app->dlg_items[2], 48, "Hyphenation: %s", f->hyphen_on ? "ON" : "OFF");
        snprintf(app->dlg_items[3], 48, "Page Break Before: %s", f->page_break_before ? "YES" : "NO");
        snprintf(app->dlg_items[4], 48, "First Indent: %d.%d in.", (int)(f->first_indent / 720), (int)(((abs(f->first_indent) % 720) * 10) / 720));
        snprintf(app->dlg_items[5], 48, "Tabs Placed: %d (click to clear)", (int)f->tab_count);
        app->dlg_item_count = 6;
    } else if (app->dlg_id == FW_DLG_PRINT) {
        fw_strlcpy(app->dlg_items[0], "Print to Printer (USB/Par/Ser)...", 48);
        fw_strlcpy(app->dlg_items[1], "Export PDF -> output.pdf", 48);
        fw_strlcpy(app->dlg_items[2], "Save As Word (.docx) -> output.docx", 48);
        fw_strlcpy(app->dlg_items[3], "Save As OpenDocument (.odt) -> output.odt", 48);
        fw_strlcpy(app->dlg_items[4], "Save As RTF -> output.rtf", 48);
        fw_strlcpy(app->dlg_items[5], "Save As HTML5 -> output.html", 48);
        fw_strlcpy(app->dlg_items[6], "Save As Markdown -> output.md", 48);
        fw_strlcpy(app->dlg_items[7], "Save As AmigaGuide -> output.guide", 48);
        fw_strlcpy(app->dlg_items[8], "Export PostScript -> output.ps", 48);
        fw_strlcpy(app->dlg_items[9], "Export Plain ASCII -> output.txt", 48);
        fw_strlcpy(app->dlg_items[10], "Export IFF FTXT -> output.ftxt", 48);
        fw_strlcpy(app->dlg_items[11], "Print Merge (open CSV...)", 48);
        app->dlg_item_count = 12;
    } else if (app->dlg_id == FW_DLG_PREFS) {
        FwPrefs *p = &app->prefs;
        snprintf(app->dlg_items[0], 48, "Units: %s", p->units == 1 ? "cm" : (p->units == 2 ? "Points" : "Inches"));
        snprintf(app->dlg_items[1], 48, "Rulers: %s", p->ruler_mode == 2 ? "Top + Side" : (p->ruler_mode == 1 ? "Top Only" : "None"));
        snprintf(app->dlg_items[2], 48, "Show Page Guides: %s", p->show_guides ? "YES" : "NO");
        snprintf(app->dlg_items[3], 48, "Make .BAK Backups: %s", p->make_backup ? "YES" : "NO");
        snprintf(app->dlg_items[4], 48, "Auto-Suggest Speller: %s", p->auto_suggest ? "YES" : "NO");
        snprintf(app->dlg_items[5], 48, "ASCII Export Wrap: %d cols", (int)p->ascii_wrap_cols);
        snprintf(app->dlg_items[6], 48, "Screen DPI: %dx%d%s", (int)p->screen_dpi_x, (int)p->screen_dpi_y,
                 p->screen_dpi_x != p->screen_dpi_y ? " (AGA 2:1)" : (p->screen_dpi_x == 144 ? " (HiDPI)" : (p->screen_dpi_x == 96 ? " (RTG)" : " (Classic)")));
        snprintf(app->dlg_items[7], 48, "Toolbar Layout: %s", p->tabbed_toolbars ? "Tabbed (1 row)" : "Stacked");
        snprintf(app->dlg_items[8], 48, "UK Spell: %s", p->live_spell ? "Live (while working)" : "Manual (after work)");
        snprintf(app->dlg_items[9], 48, "Clipboard Unit: %d (Amiga clip)", (int)p->clip_unit);
        app->dlg_item_count = 10;
    } else if (app->dlg_id == FW_DLG_STYLES) {
        for (i = 0; i < app->doc.style_count && i < 8; i++) {
            snprintf(app->dlg_items[i], 48, "Apply: %s (%dpt)", app->doc.styles[i].name, (int)app->doc.styles[i].attr.size_pt);
        }
        app->dlg_item_count = i;
    } else if (app->dlg_id == FW_DLG_GFX_SETTINGS) {
        if (app->doc.selected_gfx >= 0 && app->doc.selected_gfx < app->doc.gfx_count) {
            FwGraphic *g = &app->doc.gfx[app->doc.selected_gfx];
            snprintf(app->dlg_items[0], 48, "Filled: %s", g->filled ? "YES" : "NO");
            snprintf(app->dlg_items[1], 48, "Line Width: %d px", (int)g->line_width);
            snprintf(app->dlg_items[2], 48, "Stroke Color: %d", (int)g->stroke_color);
            snprintf(app->dlg_items[3], 48, "Fill Color: %d", (int)g->fill_color);
            snprintf(app->dlg_items[4], 48, "Arrowhead: %s", g->arrow_end ? "ON" : "OFF");
            snprintf(app->dlg_items[5], 48, "Locked: %s", g->locked ? "YES" : "NO");
            app->dlg_item_count = 6;
        } else {
            fw_strlcpy(app->dlg_items[0], "(No graphic selected)", 48);
            app->dlg_item_count = 1;
        }
    } else if (app->dlg_id == FW_DLG_PASTE_SPECIAL) {
        fw_strlcpy(app->dlg_items[0], "Rich Text / Graphic / Vector (Default)", 48);
        fw_strlcpy(app->dlg_items[1], "Plain Text (Strip Formatting)", 48);
        fw_strlcpy(app->dlg_items[2], "Formatting Only (Format Painter)", 48);
        fw_strlcpy(app->dlg_items[3], "As Table (CSV / TSV / Markdown Pipe)", 48);
        fw_strlcpy(app->dlg_items[4], "Smart Auto (RTF / HTML / MD / Table)", 48);
        app->dlg_item_count = 5;
    }
}

static void start_spell_dialog(FwApp *app)
{
    int p, c, l;
    char w[64] = "";
    if (!app->dict.loaded) fw_spell_load_default(&app->dict);
    app->spell_marks_active = 1;
    app->dlg_id = FW_DLG_SPELLER;
    app->dlg_item_count = 0;
    app->dlg_sel_idx = 0;
    if (fw_spell_find_next(&app->dict, &app->doc, app->doc.cur_para, app->doc.cur_col,
                           &p, &c, &l, w, sizeof(w))) {
        app->dlg_spell_para = p;
        app->dlg_spell_col = c;
        app->dlg_spell_len = l;
        app->doc.sel_active = 1;
        app->doc.sel_para = p; app->doc.sel_col = c;
        app->doc.cur_para = p; app->doc.cur_col = c + l;
        fw_strlcpy(app->dlg_buf1, w, sizeof(app->dlg_buf1));
        app->dlg_item_count = fw_spell_suggest(&app->dict, w, app->dlg_items, 8);
        if (app->dlg_item_count > 0) fw_strlcpy(app->dlg_msg, "Select suggestion or Skip/Add", sizeof(app->dlg_msg));
        else fw_strlcpy(app->dlg_msg, "No suggestions found", sizeof(app->dlg_msg));
    } else {
        app->dlg_buf1[0] = '\0';
        fw_strlcpy(app->dlg_msg, "Spell check complete - no errors!", sizeof(app->dlg_msg));
    }
    app->dirty_render = 1;
}

static void start_thesaurus_dialog(FwApp *app)
{
    char w[64] = "";
    int p0, c0, p1, c1;
    if (!app->dict.loaded) fw_spell_load_default(&app->dict);
    if (fw_doc_get_sel(&app->doc, &p0, &c0, &p1, &c1) && p0 == p1 && c1 > c0) {
        int n = c1 - c0; if (n > 63) n = 63;
        memcpy(w, app->doc.secs[app->doc.active_sec].paras[p0].text + c0, (size_t)n);
        w[n] = '\0';
    } else {
        fw_strlcpy(w, "document", sizeof(w));
    }
    app->dlg_id = FW_DLG_THESAURUS;
    fw_strlcpy(app->dlg_buf1, w, sizeof(app->dlg_buf1));
    app->dlg_sel_idx = 0;
    app->dlg_item_count = fw_thesaurus_lookup(&app->dict, w, app->dlg_items, 8);
    if (app->dlg_item_count == 0) fw_strlcpy(app->dlg_msg, "No synonyms found", sizeof(app->dlg_msg));
    else snprintf(app->dlg_msg, sizeof(app->dlg_msg), "%d synonym(s) found", app->dlg_item_count);
    app->dirty_render = 1;
}

int fw_exec_command(FwApp *app, int cmd_id)
{
    FwTextAttr a;
    FwParaFmt *pf = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt;
    char err[128] = "";

    memset(&a, 0, sizeof(a));
    if (cmd_id >= FW_CMD_APPLY_STYLE_0 && cmd_id < FW_CMD_APPLY_STYLE_0 + FW_MAX_STYLES) {
        fw_doc_apply_style(&app->doc, cmd_id - FW_CMD_APPLY_STYLE_0);
        app->layout.dirty = 1;
        fw_ui_set_status(app, "Style applied");
        fw_ui_sync_chrome(app);
        return 1;
    }
    if (cmd_id >= FW_CMD_SELECT_FONT_0 && cmd_id < FW_CMD_SELECT_FONT_0 + FW_MAX_FONTS) {
        int fid = cmd_id - FW_CMD_SELECT_FONT_0;
        if (fid < fw_fonts_count()) {
            a.font_id = (uint8_t)fid;
            fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_FONT);
            app->layout.dirty = 1;
            app->dirty_render = 1;
            fw_ui_set_status(app, "Font: %s", fw_fonts_name(fid));
            fw_ui_sync_chrome(app);
            return 1;
        }
        return 0;
    }

    if (cmd_id >= FW_CMD_CLIP_UNIT_0 && cmd_id <= FW_CMD_CLIP_UNIT_9) {
        int u = cmd_id - FW_CMD_CLIP_UNIT_0;
        app->prefs.clip_unit = (uint8_t)u;
        fw_ui_set_status(app, "Clipboard unit: %d", u);
        app->dirty_render = 1;
        fw_ui_sync_chrome(app);
        return 1;
    }

    switch (cmd_id) {
        case FW_CMD_NEW:
            fw_doc_clear(&app->doc);
            app->layout.dirty = 1; app->cur_page = 0; app->scroll_y = 0;
            fw_ui_set_status(app, "New document created");
            break;
        case FW_CMD_OPEN:
            open_file_dlg(app, FW_DLG_FILE_OPEN, app->prefs.doc_drawer, "");
            break;
        case FW_CMD_SAVE:
            if (strcmp(app->doc.filename, "Untitled") == 0) {
                open_file_dlg(app, FW_DLG_FILE_SAVE, app->prefs.doc_drawer, "Document.fw");
            } else {
                fw_layout_compute(&app->layout, &app->doc);
                if (fw_save_document_auto(&app->doc, &app->layout, app->doc.filename, &app->prefs, err, sizeof(err))) {
                    fw_ui_set_status(app, "Saved %s", app->doc.filename);
                } else fw_ui_set_status(app, "Save failed: %s", err);
            }
            break;
        case FW_CMD_SAVEAS:
            open_file_dlg(app, FW_DLG_FILE_SAVE, app->prefs.doc_drawer, app->doc.filename);
            break;
        case FW_CMD_SAVE_DOCX:
            open_file_dlg(app, FW_DLG_FILE_SAVE_DOCX, app->prefs.doc_drawer, "Document.docx");
            break;
        case FW_CMD_SAVE_RTF:
            open_file_dlg(app, FW_DLG_FILE_SAVE_RTF, app->prefs.doc_drawer, "Document.rtf");
            break;
        case FW_CMD_SAVE_ODT:
            open_file_dlg(app, FW_DLG_FILE_SAVE_ODT, app->prefs.doc_drawer, "Document.odt");
            break;
        case FW_CMD_SAVE_HTML:
            open_file_dlg(app, FW_DLG_FILE_SAVE_HTML, app->prefs.doc_drawer, "Document.html");
            break;
        case FW_CMD_SAVE_MD:
            open_file_dlg(app, FW_DLG_FILE_SAVE_MD, app->prefs.doc_drawer, "Document.md");
            break;
        case FW_CMD_SAVE_GUIDE:
            open_file_dlg(app, FW_DLG_FILE_SAVE_GUIDE, app->prefs.doc_drawer, "Document.guide");
            break;
        case FW_CMD_IMPORT_FILE:
            open_file_dlg(app, FW_DLG_FILE_IMPORT_ANY, app->prefs.doc_drawer, "");
            break;
        case FW_CMD_IMPORT_TEXT:
            open_file_dlg(app, FW_DLG_FILE_IMPORT_TEXT, app->prefs.doc_drawer, "");
            break;
        case FW_CMD_IMPORT_TABLE:
            open_file_dlg(app, FW_DLG_FILE_IMPORT_TABLE, app->prefs.doc_drawer, "");
            break;
        case FW_CMD_EXPORT_PDF:
            open_file_dlg(app, FW_DLG_FILE_EXPORT_PDF, app->prefs.doc_drawer, "Document.pdf");
            break;
        case FW_CMD_EXPORT_ASCII:
            fw_export_ascii(&app->doc, "output.txt", app->prefs.ascii_wrap_cols, err, sizeof(err));
            fw_ui_set_status(app, "Exported ASCII -> output.txt");
            break;
        case FW_CMD_EXPORT_FTXT:
            fw_export_ftxt(&app->doc, "output.ftxt", err, sizeof(err));
            fw_ui_set_status(app, "Exported IFF FTXT -> output.ftxt");
            break;
        case FW_CMD_EXPORT_RTF:
            fw_export_rtf(&app->doc, "output.rtf", err, sizeof(err));
            fw_ui_set_status(app, "Saved RTF -> output.rtf");
            break;
        case FW_CMD_EXPORT_PS:
            fw_layout_compute(&app->layout, &app->doc);
            fw_export_ps(&app->doc, &app->layout, "output.ps", err, sizeof(err));
            fw_ui_set_status(app, "Exported PostScript -> output.ps");
            break;
        case FW_CMD_PRINT:
            app->dlg_id = FW_DLG_PRINT; populate_opt_dlg(app); break;
        case FW_CMD_PRINT_MERGE:
            open_file_dlg(app, FW_DLG_FILE_MERGE, app->prefs.doc_drawer, "Contacts.csv"); break;
        case FW_CMD_PAGE_SETUP:
            app->dlg_id = FW_DLG_PAGE_SETUP; populate_opt_dlg(app); break;
        case FW_CMD_PREFS_DISPLAY:
        case FW_CMD_PREFS_ASCII:
        case FW_CMD_PREFS_SPELLER:
            app->dlg_id = FW_DLG_PREFS; populate_opt_dlg(app); break;
        case FW_CMD_ABOUT:
            app->dlg_id = FW_DLG_ABOUT; break;
        case FW_CMD_HELP:
            app->dlg_id = FW_DLG_HELP; break;
        case FW_CMD_QUIT:
            app->running = 0; break;

        case FW_CMD_UNDO:
            if (fw_doc_undo(&app->doc)) { app->layout.dirty = 1; fw_ui_set_status(app, "Undo applied"); }
            else fw_ui_set_status(app, "Nothing to undo");
            break;
        case FW_CMD_CUT:
            if (!fw_clip_cut(app)) fw_ui_set_status(app, "Cut: select text or graphic first");
            break;
        case FW_CMD_COPY:
            if (!fw_clip_copy(app)) fw_ui_set_status(app, "Copy: select text or graphic first");
            break;
        case FW_CMD_PASTE:
            if (!fw_clip_paste(app, 0)) fw_ui_set_status(app, "Paste: clipboard unit %d is empty", (int)app->prefs.clip_unit);
            break;
        case FW_CMD_PASTE_PLAIN:
            fw_clip_paste(app, 1); break;
        case FW_CMD_CLIP_UNIT_CYCLE:
            app->prefs.clip_unit = (uint8_t)((app->prefs.clip_unit + 1) % 10);
            fw_ui_set_status(app, "Clipboard unit: %d", (int)app->prefs.clip_unit);
            break;
        case FW_CMD_CLIP_CLEAR:
            fw_clip_clear(app); break;
        case FW_CMD_CLIP_MANAGER:
            app->dlg_id = FW_DLG_CLIPBOARD;
            app->dlg_sel_idx = 0;
            app->clip_hist_scroll = 0;
            break;
        case FW_CMD_PASTE_SPECIAL:
            app->dlg_id = FW_DLG_PASTE_SPECIAL;
            populate_opt_dlg(app);
            break;
        case FW_CMD_PASTE_STYLE:
            fw_clip_paste_style(app); break;
        case FW_CMD_PASTE_TABLE:
            fw_clip_paste_table(app); break;
        case FW_CMD_PASTE_SMART:
            fw_clip_paste_smart(app); break;
        case FW_CMD_COPY_APPEND:
            fw_clip_copy_append(app); break;
        case FW_CMD_CUT_APPEND:
            fw_clip_cut_append(app); break;
        case FW_CMD_COPY_AS_PLAIN:
            fw_clip_copy_as(app, FW_COPY_AS_PLAIN); break;
        case FW_CMD_COPY_AS_HTML:
            fw_clip_copy_as(app, FW_COPY_AS_HTML); break;
        case FW_CMD_COPY_AS_MD:
            fw_clip_copy_as(app, FW_COPY_AS_MD); break;
        case FW_CMD_COPY_AS_RTF:
            fw_clip_copy_as(app, FW_COPY_AS_RTF); break;
        case FW_CMD_CLIP_IMPORT_FILE:
            open_file_dlg(app, FW_DLG_FILE_CLIP_IMPORT, app->prefs.doc_drawer, ""); break;
        case FW_CMD_CLIP_EXPORT_FILE:
            open_file_dlg(app, FW_DLG_FILE_CLIP_EXPORT, app->prefs.doc_drawer, "ClipUnit.iff"); break;
        case FW_CMD_CLEAR:
            if (app->doc.sel_active) { fw_doc_push_undo(&app->doc); fw_doc_delete_selection(&app->doc); app->layout.dirty = 1; }
            break;
        case FW_CMD_SELECT_ALL:
            fw_doc_select_all(&app->doc); fw_ui_set_status(app, "All text selected"); break;
        case FW_CMD_INSERT_DATE:
            fw_doc_insert_field(&app->doc, "DATE"); app->layout.dirty = 1; break;
        case FW_CMD_INSERT_TIME:
            fw_doc_insert_field(&app->doc, "TIME"); app->layout.dirty = 1; break;
        case FW_CMD_INSERT_PAGENO:
            fw_doc_insert_field(&app->doc, "PAGE"); app->layout.dirty = 1; break;
        case FW_CMD_INSERT_MERGE:
            app->dlg_id = FW_DLG_MERGE_FIELD; fw_strlcpy(app->dlg_buf1, "Name", sizeof(app->dlg_buf1)); break;
        case FW_CMD_UPDATE_DATE:
        case FW_CMD_UPDATE_TIME:
            fw_plat_get_datetime(app->doc.date_str, sizeof(app->doc.date_str),
                                 app->doc.time_str, sizeof(app->doc.time_str));
            fw_ui_set_status(app, "Updated date/time fields"); break;
        case FW_CMD_UPDATE_MERGE:
            fw_ui_set_status(app, "Merge field sample updated"); break;
        case FW_CMD_COPY_RULER:
            app->doc.copied_ruler = *pf; app->doc.has_copied_ruler = 1;
            fw_ui_set_status(app, "Copied paragraph ruler"); break;
        case FW_CMD_PASTE_RULER:
            if (app->doc.has_copied_ruler) { *pf = app->doc.copied_ruler; app->layout.dirty = 1; fw_ui_set_status(app, "Pasted ruler"); }
            break;

        case FW_CMD_VIEW_25:  app->fit_mode = FW_FIT_NONE; app->zoom_pct = 25;  break;
        case FW_CMD_VIEW_50:  app->fit_mode = FW_FIT_NONE; app->zoom_pct = 50;  break;
        case FW_CMD_VIEW_75:  app->fit_mode = FW_FIT_NONE; app->zoom_pct = 75;  break;
        case FW_CMD_VIEW_100: app->fit_mode = FW_FIT_NONE; app->zoom_pct = 100; break;
        case FW_CMD_VIEW_125: app->fit_mode = FW_FIT_NONE; app->zoom_pct = 125; break;
        case FW_CMD_VIEW_150: app->fit_mode = FW_FIT_NONE; app->zoom_pct = 150; break;
        case FW_CMD_VIEW_200: app->fit_mode = FW_FIT_NONE; app->zoom_pct = 200; break;
        case FW_CMD_VIEW_300: app->fit_mode = FW_FIT_NONE; app->zoom_pct = 300; break;
        case FW_CMD_VIEW_400: app->fit_mode = FW_FIT_NONE; app->zoom_pct = 400; break;
        case FW_CMD_VIEW_FIT_WIDTH:
            app->fit_mode = FW_FIT_WIDTH;
            fw_app_apply_fit_zoom(app);
            fw_ui_set_status(app, "Zoom: Fit Width (%d%%)", app->zoom_pct);
            break;
        case FW_CMD_VIEW_FIT_PAGE:
            app->fit_mode = FW_FIT_PAGE;
            fw_app_apply_fit_zoom(app);
            fw_ui_set_status(app, "Zoom: Fit Page (%d%%)", app->zoom_pct);
            break;
        case FW_CMD_ZOOM_IN: {
            static const int zsteps[] = { 25, 33, 50, 67, 75, 100, 125, 150, 200, 250, 300, 400 };
            int k, nxt = 400;
            for (k = 0; k < 12; k++) {
                if (zsteps[k] > app->zoom_pct) { nxt = zsteps[k]; break; }
            }
            app->fit_mode = FW_FIT_NONE;
            app->zoom_pct = nxt;
            fw_ui_set_status(app, "Zoom: %d%%", app->zoom_pct);
            break;
        }
        case FW_CMD_ZOOM_OUT: {
            static const int zsteps[] = { 25, 33, 50, 67, 75, 100, 125, 150, 200, 250, 300, 400 };
            int k, prev = 25;
            for (k = 11; k >= 0; k--) {
                if (zsteps[k] < app->zoom_pct) { prev = zsteps[k]; break; }
            }
            app->fit_mode = FW_FIT_NONE;
            app->zoom_pct = prev;
            fw_ui_set_status(app, "Zoom: %d%%", app->zoom_pct);
            break;
        }
        case FW_CMD_DPI_CYCLE: {
            if (app->prefs.screen_dpi_x == 72 && app->prefs.screen_dpi_y == 72) {
                app->prefs.screen_dpi_x = 96; app->prefs.screen_dpi_y = 96;
            } else if (app->prefs.screen_dpi_x == 96) {
                app->prefs.screen_dpi_x = 120; app->prefs.screen_dpi_y = 120;
            } else if (app->prefs.screen_dpi_x == 120) {
                app->prefs.screen_dpi_x = 144; app->prefs.screen_dpi_y = 144;
            } else if (app->prefs.screen_dpi_x == 144) {
                app->prefs.screen_dpi_x = 72; app->prefs.screen_dpi_y = 36;
            } else {
                app->prefs.screen_dpi_x = 72; app->prefs.screen_dpi_y = 72;
            }
            fw_ui_set_status(app, "Display DPI: %dx%d", (int)app->prefs.screen_dpi_x, (int)app->prefs.screen_dpi_y);
            break;
        }
        case FW_CMD_INSERT_PB: pf->page_break_before = 1; app->layout.dirty = 1; fw_ui_set_status(app, "Page break inserted"); break;
        case FW_CMD_REMOVE_PB: pf->page_break_before = 0; app->layout.dirty = 1; fw_ui_set_status(app, "Page break removed"); break;
        case FW_CMD_GOTO_PAGE:
            app->dlg_id = FW_DLG_GOTO;
            snprintf(app->dlg_buf1, sizeof(app->dlg_buf1), "%d", app->cur_page + 1);
            app->dlg_msg[0] = '\0';
            break;
        case FW_CMD_GOTO_SEL:
            fw_ui_set_status(app, "Jumped to selection"); break;
        case FW_CMD_SEC_BODY:    app->doc.active_sec = FW_SEC_BODY; app->doc.cur_para = 0; app->doc.cur_col = 0; app->doc.sel_active = 0; break;
        case FW_CMD_SEC_LMASTER: app->doc.active_sec = FW_SEC_LMASTER; app->doc.cur_para = 0; app->doc.cur_col = 0; app->doc.sel_active = 0; break;
        case FW_CMD_SEC_RMASTER: app->doc.active_sec = FW_SEC_RMASTER; app->doc.cur_para = 0; app->doc.cur_col = 0; app->doc.sel_active = 0; break;
        case FW_CMD_SEC_HEADER:  app->doc.active_sec = FW_SEC_HEADER; app->doc.cur_para = 0; app->doc.cur_col = 0; app->doc.sel_active = 0; break;
        case FW_CMD_SEC_FOOTER:  app->doc.active_sec = FW_SEC_FOOTER; app->doc.cur_para = 0; app->doc.cur_col = 0; app->doc.sel_active = 0; break;
        case FW_CMD_CYCLE_RULER: app->prefs.ruler_mode = (uint8_t)((app->prefs.ruler_mode + 1) % 3); break;
        case FW_CMD_TOGGLE_TB_ACTION:
            app->prefs.show_tb_action = !app->prefs.show_tb_action;
            fw_ui_set_status(app, "Action Toolbar: %s", app->prefs.show_tb_action ? "Shown" : "Hidden");
            break;
        case FW_CMD_TOGGLE_TB_FORMAT:
            app->prefs.show_tb_format = !app->prefs.show_tb_format;
            fw_ui_set_status(app, "Format Toolbar: %s", app->prefs.show_tb_format ? "Shown" : "Hidden");
            break;
        case FW_CMD_TOGGLE_TB_DRAW:
            app->prefs.show_tb_draw = !app->prefs.show_tb_draw;
            fw_ui_set_status(app, "Drawing Toolbar: %s", app->prefs.show_tb_draw ? "Shown" : "Hidden");
            break;
        case FW_CMD_TB_SHOW_ALL:
            app->prefs.show_tb_action = 1;
            app->prefs.show_tb_format = 1;
            app->prefs.show_tb_draw   = 1;
            fw_ui_set_status(app, "All toolbars shown");
            break;
        case FW_CMD_TB_HIDE_ALL:
            app->prefs.show_tb_action = 0;
            app->prefs.show_tb_format = 0;
            app->prefs.show_tb_draw   = 0;
            fw_ui_set_status(app, "All toolbars hidden");
            break;
        case FW_CMD_TOGGLE_TB_TABBED:
            app->prefs.tabbed_toolbars = !app->prefs.tabbed_toolbars;
            fw_ui_set_status(app, "Toolbars: %s", app->prefs.tabbed_toolbars ? "Tabbed (1 row/tab)" : "Stacked");
            break;
        case FW_CMD_TB_TAB_ACTION:
            app->active_tb_tab = FW_TBTAB_ACTION;
            app->prefs.show_tb_action = 1;
            fw_ui_set_status(app, "Toolbar Tab: Action");
            break;
        case FW_CMD_TB_TAB_FORMAT:
            app->active_tb_tab = FW_TBTAB_FORMAT;
            app->prefs.show_tb_format = 1;
            fw_ui_set_status(app, "Toolbar Tab: Format");
            break;
        case FW_CMD_TB_TAB_DRAW:
            app->active_tb_tab = FW_TBTAB_DRAW;
            app->prefs.show_tb_draw = 1;
            fw_ui_set_status(app, "Toolbar Tab: Drawing");
            break;

        case FW_CMD_FONT_SERIF:   a.font_id = FW_FONT_SOFTSERIF; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_FONT); app->layout.dirty = 1; break;
        case FW_CMD_FONT_SANS:    a.font_id = FW_FONT_SOFTSANS;  fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_FONT); app->layout.dirty = 1; break;
        case FW_CMD_FONT_TOPAZ:   a.font_id = FW_FONT_TOPAZ;     fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_FONT); app->layout.dirty = 1; break;
        case FW_CMD_FONT_COURIER: a.font_id = FW_FONT_COURIER;   fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_FONT); app->layout.dirty = 1; break;
        case FW_CMD_FONT_OPEN:    open_file_dlg(app, FW_DLG_FILE_FONT, app->prefs.font_drawer, ""); break;
        case FW_CMD_FONT_PICKER:
            app->dlg_id = FW_DLG_FONT_PICKER;
            app->dlg_sel_idx = (int)app->doc.cur_attr.font_id;
            app->dlg_file_scroll = 0;
            app->dlg_msg[0] = '\0';
            break;
        case FW_CMD_FONT_WORKBENCH:
            if (app->on_font_dialog) {
                char fname[96] = "";
                int fsz = (int)app->doc.cur_attr.size_pt;
                uint8_t fstyle = app->doc.cur_attr.style_flags;
                if (app->on_font_dialog(app, fname, sizeof(fname), &fsz, &fstyle)) {
                    int fid = fw_fonts_open_amiga(fname, fsz);
                    if (fid >= 0) {
                        FwTextAttr fa;
                        uint32_t mask = FW_AMASK_FONT | FW_AMASK_STYLE;
                        memset(&fa, 0, sizeof(fa));
                        fa.font_id = (uint8_t)fid;
                        fa.style_flags = fstyle;
                        if (fsz >= 6 && fsz <= 96) {
                            fa.size_pt = (uint8_t)fsz;
                            mask |= FW_AMASK_SIZE;
                        }
                        fw_doc_apply_attr_to_sel(&app->doc, &fa, (int)mask);
                        app->layout.dirty = 1;
                        fw_ui_set_status(app, "Workbench font: %s %dpt", fw_fonts_name(fid), fsz);
                    } else {
                        fw_ui_set_status(app, "Cannot open Workbench font: %s", fname);
                    }
                }
            } else {
                int k, fc = fw_fonts_count(), first_wb = (int)app->doc.cur_attr.font_id;
                for (k = 0; k < fc; k++) {
                    FwFontInfo fi;
                    if (fw_fonts_get_info(k, &fi) && fi.kind == FW_FONTTYPE_AMIGAFONT) {
                        first_wb = k;
                        break;
                    }
                }
                app->dlg_id = FW_DLG_FONT_PICKER;
                app->dlg_sel_idx = first_wb;
                app->dlg_file_scroll = first_wb > 5 ? first_wb - 5 : 0;
                app->dlg_msg[0] = '\0';
            }
            break;
        case FW_CMD_SIZE_8:  a.size_pt = 8;  fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_SIZE); app->layout.dirty = 1; break;
        case FW_CMD_SIZE_10: a.size_pt = 10; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_SIZE); app->layout.dirty = 1; break;
        case FW_CMD_SIZE_12: a.size_pt = 12; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_SIZE); app->layout.dirty = 1; break;
        case FW_CMD_SIZE_14: a.size_pt = 14; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_SIZE); app->layout.dirty = 1; break;
        case FW_CMD_SIZE_18: a.size_pt = 18; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_SIZE); app->layout.dirty = 1; break;
        case FW_CMD_SIZE_24: a.size_pt = 24; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_SIZE); app->layout.dirty = 1; break;
        case FW_CMD_SIZE_36: a.size_pt = 36; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_SIZE); app->layout.dirty = 1; break;
        case FW_CMD_STYLE_NORMAL:   a.style_flags = 0; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_STYLE); break;
        case FW_CMD_STYLE_BOLD:     a.style_flags = FW_STYLE_BOLD; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_STYLE | FW_AMASK_TOGGLE); app->layout.dirty = 1; break;
        case FW_CMD_STYLE_ITALIC:   a.style_flags = FW_STYLE_ITALIC; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_STYLE | FW_AMASK_TOGGLE); break;
        case FW_CMD_STYLE_UNDER:    a.style_flags = FW_STYLE_UNDERLINE; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_STYLE | FW_AMASK_TOGGLE); break;
        case FW_CMD_STYLE_DBLUNDER: a.style_flags = FW_STYLE_DBLUNDER; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_STYLE | FW_AMASK_TOGGLE); break;
        case FW_CMD_STYLE_STRIKE:   a.style_flags = FW_STYLE_STRIKE; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_STYLE | FW_AMASK_TOGGLE); break;
        case FW_CMD_POS_NORMAL:     a.position = FW_POS_NORMAL; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_POS); break;
        case FW_CMD_POS_SUPER:      a.position = FW_POS_SUPER;  fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_POS); break;
        case FW_CMD_POS_SUB:        a.position = FW_POS_SUB;    fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_POS); break;
        case FW_CMD_WIDTH_80:       a.width_pct = 80;  fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_WIDTH); app->layout.dirty = 1; break;
        case FW_CMD_WIDTH_100:      a.width_pct = 100; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_WIDTH); app->layout.dirty = 1; break;
        case FW_CMD_WIDTH_125:      a.width_pct = 125; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_WIDTH); app->layout.dirty = 1; break;
        case FW_CMD_CASE_NORMAL:    a.case_mode = FW_CASE_NORMAL; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_CASE); break;
        case FW_CMD_CASE_SMALLCAPS: a.case_mode = FW_CASE_SMALLCAPS; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_CASE); break;
        case FW_CMD_CASE_ALLCAPS:   a.case_mode = FW_CASE_ALLCAPS; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_CASE); break;
        case FW_CMD_COL_BLACK:  a.color_idx = FW_COL_BLACK;  fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_COLOR); break;
        case FW_CMD_COL_BLUE:   a.color_idx = FW_COL_BLUE;   fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_COLOR); break;
        case FW_CMD_COL_RED:    a.color_idx = FW_COL_RED;    fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_COLOR); break;
        case FW_CMD_COL_GREEN:  a.color_idx = FW_COL_GREEN;  fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_COLOR); break;
        case FW_CMD_COL_PURPLE: a.color_idx = FW_COL_PURPLE; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_COLOR); break;
        case FW_CMD_COL_ORANGE: a.color_idx = FW_COL_ORANGE; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_COLOR); break;
        case FW_CMD_OBLIQUE_10: a.oblique_pct = 10; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_OBLIQUE); break;
        case FW_CMD_OBLIQUE_15: a.oblique_pct = 15; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_OBLIQUE); break;
        case FW_CMD_OBLIQUE_20: a.oblique_pct = 20; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_OBLIQUE); break;
        case FW_CMD_ALIGN_LEFT:
        case FW_CMD_ALIGN_CENTER:
        case FW_CMD_ALIGN_RIGHT:
        case FW_CMD_ALIGN_FULL: {
            uint8_t al = (uint8_t)(cmd_id - FW_CMD_ALIGN_LEFT);
            int p0 = app->doc.cur_para, p1 = app->doc.cur_para;
            FwSection *sec = &app->doc.secs[app->doc.active_sec];
            if (app->doc.sel_active) {
                p0 = app->doc.sel_para < app->doc.cur_para ? app->doc.sel_para : app->doc.cur_para;
                p1 = app->doc.sel_para > app->doc.cur_para ? app->doc.sel_para : app->doc.cur_para;
            }
            if (p0 < 0) p0 = 0;
            if (p1 >= sec->count) p1 = sec->count - 1;
            for (int p = p0; p <= p1; p++) sec->paras[p].fmt.align = al;
            pf->align = al;
            app->layout.dirty = 1;
            fw_layout_compute(&app->layout, &app->doc);
            app->dirty_render = 1;
            fw_ui_set_status(app, "Alignment: %s",
                al == FW_ALIGN_CENTER ? "Center" :
                (al == FW_ALIGN_RIGHT ? "Right" :
                (al == FW_ALIGN_FULL ? "Justified" : "Left")));
            break;
        }
        case FW_CMD_SPACE_SINGLE: pf->spacing = FW_SPACE_SINGLE; app->layout.dirty = 1; break;
        case FW_CMD_SPACE_15:     pf->spacing = FW_SPACE_15;     app->layout.dirty = 1; break;
        case FW_CMD_SPACE_DOUBLE: pf->spacing = FW_SPACE_DOUBLE; app->layout.dirty = 1; break;
        case FW_CMD_SPACE_VAR:    pf->spacing = FW_SPACE_VAR;    app->layout.dirty = 1; break;
        case FW_CMD_HYPHEN_TOGGLE: pf->hyphen_on = !pf->hyphen_on; app->layout.dirty = 1; fw_ui_set_status(app, "Hyphenation %s", pf->hyphen_on ? "ON" : "OFF"); break;
        case FW_CMD_TYPE_SPECS:   app->dlg_id = FW_DLG_TYPE_SPECS; populate_opt_dlg(app); break;
        case FW_CMD_PARAGRAPH:    app->dlg_id = FW_DLG_PARAGRAPH; populate_opt_dlg(app); break;

        case FW_CMD_TOOL_TEXT:   app->doc.active_tool = FW_TOOL_TEXT;   break;
        case FW_CMD_TOOL_SELECT: app->doc.active_tool = FW_TOOL_SELECT; break;
        case FW_CMD_TOOL_LINE:   app->doc.active_tool = FW_TOOL_LINE;   break;
        case FW_CMD_TOOL_ORTHO:  app->doc.active_tool = FW_TOOL_ORTHO;  break;
        case FW_CMD_TOOL_BOX:    app->doc.active_tool = FW_TOOL_BOX;    break;
        case FW_CMD_TOOL_OVAL:   app->doc.active_tool = FW_TOOL_OVAL;   break;
        case FW_CMD_TOOL_CROP:   app->doc.active_tool = FW_TOOL_CROP;   break;
        case FW_CMD_INSERT_ILBM: open_file_dlg(app, FW_DLG_FILE_ILBM, app->prefs.gfx_drawer, ""); break;
        case FW_CMD_GFX_SETTINGS: app->dlg_id = FW_DLG_GFX_SETTINGS; populate_opt_dlg(app); break;
        case FW_CMD_GFX_FRONT:   fw_doc_gfx_reorder(&app->doc, app->doc.selected_gfx, 1); break;
        case FW_CMD_GFX_BACK:    fw_doc_gfx_reorder(&app->doc, app->doc.selected_gfx, 0); break;
        case FW_CMD_GFX_LOCK:    if (app->doc.selected_gfx >= 0) app->doc.gfx[app->doc.selected_gfx].locked = 1; break;
        case FW_CMD_GFX_UNLOCK:  if (app->doc.selected_gfx >= 0) app->doc.gfx[app->doc.selected_gfx].locked = 0; break;
        case FW_CMD_GFX_DELETE:
            for (int gi = app->doc.gfx_count - 1; gi >= 0; gi--) {
                if (app->doc.gfx[gi].selected || gi == app->doc.selected_gfx)
                    fw_doc_delete_graphic(&app->doc, gi);
            }
            app->doc.selected_gfx = -1;
            break;

        case FW_CMD_FIND:
        case FW_CMD_REPLACE:
            app->dlg_id = FW_DLG_FIND; app->dlg_focus = 0; app->dlg_msg[0] = '\0'; break;
        case FW_CMD_SPELLER:   start_spell_dialog(app); break;
        case FW_CMD_TOGGLE_LIVE_SPELL:
            app->prefs.live_spell = !app->prefs.live_spell;
            if (!app->prefs.live_spell) app->spell_marks_active = 0;
            fw_ui_set_status(app, "UK Spell Check: %s",
                             app->prefs.live_spell ? "Live (while working)" : "Manual (after work)");
            break;
        case FW_CMD_SPELL_CHECK_NOW: {
            int cnt;
            if (!app->dict.loaded) fw_spell_load_default(&app->dict);
            app->spell_marks_active = 1;
            cnt = fw_spell_count_errors(&app->dict, &app->doc);
            if (cnt > 0) fw_ui_set_status(app, "UK Spell Check: %d issue(s) underlined in red", cnt);
            else fw_ui_set_status(app, "UK Spell Check: no issues found");
            break;
        }
        case FW_CMD_SPELL_CLEAR_MARKS:
            app->spell_marks_active = 0;
            fw_ui_set_status(app, app->prefs.live_spell
                             ? "Spell marks cleared (Live UK spell still ON)"
                             : "Spell marks cleared");
            break;
        case FW_CMD_THESAURUS: start_thesaurus_dialog(app); break;
        case FW_CMD_SORT_ASC:  fw_doc_sort_paras(&app->doc, 0); app->layout.dirty = 1; fw_ui_set_status(app, "Sorted ascending"); break;
        case FW_CMD_SORT_DESC: fw_doc_sort_paras(&app->doc, 1); app->layout.dirty = 1; fw_ui_set_status(app, "Sorted descending"); break;
        case FW_CMD_STATS:     app->dlg_id = FW_DLG_STATS; break;
        case FW_CMD_STYLE_DEFINE: app->dlg_id = FW_DLG_STYLES; populate_opt_dlg(app); break;
        case FW_CMD_OUTLINE_PROMOTE: fw_doc_outline_step(&app->doc, -1); app->layout.dirty = 1; break;
        case FW_CMD_OUTLINE_DEMOTE:  fw_doc_outline_step(&app->doc, 1);  app->layout.dirty = 1; break;
        case FW_CMD_AREXX_OTHER: open_file_dlg(app, FW_DLG_FILE_AREXX, app->prefs.macro_drawer, ""); break;
        case FW_CMD_AREXX_CONSOLE:
            app->dlg_id = FW_DLG_AREXX_CONSOLE;
            app->dlg_buf1[0] = '\0';
            if (app->arexx_log_count > 8) app->arexx_log_scroll = app->arexx_log_count - 8;
            else app->arexx_log_scroll = 0;
            break;
        case FW_CMD_AREXX_REC_TOGGLE:
            if (app->arexx_rec_active) fw_arexx_record_stop(app);
            else fw_arexx_record_start(app);
            break;
        case FW_CMD_AREXX_REC_PLAY: {
            char rep[128] = "";
            int arc = fw_arexx_record_play(app, rep, sizeof(rep));
            fw_arexx_log_add(app, "RECORDPLAY", arc, rep);
            fw_ui_set_status(app, "%s", rep);
            break;
        }
        case FW_CMD_AREXX_REC_SAVE:
            open_file_dlg(app, FW_DLG_FILE_AREXX_SAVE, app->prefs.macro_drawer, "RecordedMacro.rexx");
            break;
        case FW_CMD_AREXX_M1: case FW_CMD_AREXX_M2: case FW_CMD_AREXX_M3:
        case FW_CMD_AREXX_M4: case FW_CMD_AREXX_M5: {
            char spath[256], rep[128] = "";
            int arc;
            snprintf(spath, sizeof(spath), "%s/AMacro_%d.rexx", app->prefs.macro_drawer, cmd_id - FW_CMD_AREXX_M1 + 1);
            arc = fw_arexx_dispatch_file(app, spath, rep, sizeof(rep));
            fw_arexx_log_add(app, spath, arc, rep);
            fw_ui_set_status(app, "%s", rep);
            break;
        }
        default:
            return 0;
    }
    if (app->arexx_rec_active) {
        switch (cmd_id) {
            case FW_CMD_UNDO:            fw_arexx_record_cmd(app, "UNDO"); break;
            case FW_CMD_CUT:             fw_arexx_record_cmd(app, "CUT"); break;
            case FW_CMD_COPY:            fw_arexx_record_cmd(app, "COPY"); break;
            case FW_CMD_PASTE:           fw_arexx_record_cmd(app, "PASTE"); break;
            case FW_CMD_PASTE_PLAIN:     fw_arexx_record_cmd(app, "PASTEPLAIN"); break;
            case FW_CMD_PASTE_STYLE:     fw_arexx_record_cmd(app, "PASTESTYLE"); break;
            case FW_CMD_PASTE_TABLE:     fw_arexx_record_cmd(app, "PASTETABLE"); break;
            case FW_CMD_PASTE_SMART:     fw_arexx_record_cmd(app, "PASTESMART"); break;
            case FW_CMD_COPY_APPEND:     fw_arexx_record_cmd(app, "COPYAPPEND"); break;
            case FW_CMD_CUT_APPEND:      fw_arexx_record_cmd(app, "CUTAPPEND"); break;
            case FW_CMD_SELECT_ALL:      fw_arexx_record_cmd(app, "SELECTALL"); break;
            case FW_CMD_INSERT_DATE:     fw_arexx_record_cmd(app, "INSERTDATE"); break;
            case FW_CMD_INSERT_TIME:     fw_arexx_record_cmd(app, "INSERTTIME"); break;
            case FW_CMD_INSERT_PAGENO:   fw_arexx_record_cmd(app, "INSERTPAGENO"); break;
            case FW_CMD_INSERT_PB:       fw_arexx_record_cmd(app, "INSERTPAGEBREAK"); break;
            case FW_CMD_REMOVE_PB:       fw_arexx_record_cmd(app, "REMOVEPAGEBREAK"); break;
            case FW_CMD_STYLE_NORMAL:    fw_arexx_record_cmd(app, "STYLE NORMAL"); break;
            case FW_CMD_STYLE_BOLD:      fw_arexx_record_cmd(app, "STYLE BOLD"); break;
            case FW_CMD_STYLE_ITALIC:    fw_arexx_record_cmd(app, "STYLE ITALIC"); break;
            case FW_CMD_STYLE_UNDER:     fw_arexx_record_cmd(app, "STYLE UNDERLINE"); break;
            case FW_CMD_STYLE_DBLUNDER:  fw_arexx_record_cmd(app, "STYLE DBLUNDER"); break;
            case FW_CMD_STYLE_STRIKE:    fw_arexx_record_cmd(app, "STYLE STRIKE"); break;
            case FW_CMD_ALIGN_LEFT:      fw_arexx_record_cmd(app, "ALIGN LEFT"); break;
            case FW_CMD_ALIGN_CENTER:    fw_arexx_record_cmd(app, "ALIGN CENTER"); break;
            case FW_CMD_ALIGN_RIGHT:     fw_arexx_record_cmd(app, "ALIGN RIGHT"); break;
            case FW_CMD_ALIGN_FULL:      fw_arexx_record_cmd(app, "ALIGN FULL"); break;
            case FW_CMD_SPACE_SINGLE:    fw_arexx_record_cmd(app, "SPACING 1"); break;
            case FW_CMD_SPACE_15:        fw_arexx_record_cmd(app, "SPACING 1.5"); break;
            case FW_CMD_SPACE_DOUBLE:    fw_arexx_record_cmd(app, "SPACING 2"); break;
            case FW_CMD_COPY_RULER:      fw_arexx_record_cmd(app, "COPYRULER"); break;
            case FW_CMD_PASTE_RULER:     fw_arexx_record_cmd(app, "PASTERULER"); break;
            case FW_CMD_SORT_ASC:        fw_arexx_record_cmd(app, "SORT ASC"); break;
            case FW_CMD_SORT_DESC:       fw_arexx_record_cmd(app, "SORT DESC"); break;
            case FW_CMD_OUTLINE_PROMOTE: fw_arexx_record_cmd(app, "OUTLINE PROMOTE"); break;
            case FW_CMD_OUTLINE_DEMOTE:  fw_arexx_record_cmd(app, "OUTLINE DEMOTE"); break;
            case FW_CMD_VIEW_FIT_WIDTH:  fw_arexx_record_cmd(app, "VIEW FITWIDTH"); break;
            case FW_CMD_VIEW_FIT_PAGE:   fw_arexx_record_cmd(app, "VIEW FITPAGE"); break;
            case FW_CMD_VIEW_100:        fw_arexx_record_cmd(app, "VIEW 100"); break;
            case FW_CMD_VIEW_150:        fw_arexx_record_cmd(app, "VIEW 150"); break;
            case FW_CMD_FONT_SERIF:      fw_arexx_record_cmd(app, "FONT SoftSerif"); break;
            case FW_CMD_FONT_SANS:       fw_arexx_record_cmd(app, "FONT SoftSans"); break;
            case FW_CMD_FONT_TOPAZ:      fw_arexx_record_cmd(app, "FONT Topaz"); break;
            case FW_CMD_FONT_COURIER:    fw_arexx_record_cmd(app, "FONT Courier"); break;
            case FW_CMD_SIZE_8:          fw_arexx_record_cmd(app, "FONTSIZE 8"); break;
            case FW_CMD_SIZE_10:         fw_arexx_record_cmd(app, "FONTSIZE 10"); break;
            case FW_CMD_SIZE_12:         fw_arexx_record_cmd(app, "FONTSIZE 12"); break;
            case FW_CMD_SIZE_14:         fw_arexx_record_cmd(app, "FONTSIZE 14"); break;
            case FW_CMD_SIZE_18:         fw_arexx_record_cmd(app, "FONTSIZE 18"); break;
            case FW_CMD_SIZE_24:         fw_arexx_record_cmd(app, "FONTSIZE 24"); break;
            case FW_CMD_SIZE_36:         fw_arexx_record_cmd(app, "FONTSIZE 36"); break;
            default: break;
        }
    }
    app->dirty_render = 1;
    fw_ui_sync_chrome(app);
    return 1;
}

static void handle_dlg_hit(FwApp *app, int param)
{
    char err[128] = "";
    if (param == 99) { app->dlg_id = FW_DLG_NONE; app->dirty_render = 1; return; }

    if (is_file_dlg_id(app->dlg_id)) {
        if (param >= 100) {
            int idx = param - 100;
            if (idx >= 0 && idx < app->dlg_file_count) {
                app->dlg_sel_idx = idx;
                if (app->dlg_files[idx].is_dir) {
                    char nd[256];
                    join_path(nd, sizeof(nd), app->dlg_dir, app->dlg_files[idx].name);
                    fw_ui_refresh_file_list(app, nd);
                } else {
                    fw_strlcpy(app->dlg_buf1, app->dlg_files[idx].name, sizeof(app->dlg_buf1));
                }
            }
        } else if (param == 2) {
            char *sl = strrchr(app->dlg_dir, '/');
            if (sl && sl != app->dlg_dir) *sl = '\0';
            else fw_strlcpy(app->dlg_dir, ".", sizeof(app->dlg_dir));
            fw_ui_refresh_file_list(app, app->dlg_dir);
        } else if (param == 1 && app->dlg_buf1[0]) {
            char full[512];
            join_path(full, sizeof(full), app->dlg_dir, app->dlg_buf1);
            exec_file_dlg_choice(app, app->dlg_id, full);
            app->dlg_id = FW_DLG_NONE;
            fw_ui_sync_chrome(app);
        }
    } else if (app->dlg_id == FW_DLG_FONT_PICKER) {
        int fc = fw_fonts_count();
        if (param >= 100 && param - 100 < fc) {
            app->dlg_sel_idx = param - 100;
            fw_exec_command(app, FW_CMD_SELECT_FONT_0 + app->dlg_sel_idx);
            app->dlg_id = FW_DLG_NONE;
        } else if (param == 1 && app->dlg_sel_idx >= 0 && app->dlg_sel_idx < fc) {
            fw_exec_command(app, FW_CMD_SELECT_FONT_0 + app->dlg_sel_idx);
            app->dlg_id = FW_DLG_NONE;
        } else if (param == 2) {
            open_file_dlg(app, FW_DLG_FILE_FONT, app->prefs.font_drawer, "");
        } else if (param == 5) {
            fw_exec_command(app, FW_CMD_FONT_WORKBENCH);
        } else if (param == 3 && app->dlg_file_scroll > 0) {
            app->dlg_file_scroll--;
        } else if (param == 4 && app->dlg_file_scroll + 10 < fc) {
            app->dlg_file_scroll++;
        }
    } else if (app->dlg_id == FW_DLG_FIND) {
        if (param == 10) app->dlg_focus = 0;
        else if (param == 11) app->dlg_focus = 1;
        else if (param == 1) {
            int p, c;
            if (fw_doc_find(&app->doc, app->dlg_buf1, app->doc.cur_para, app->doc.cur_col, 0, &p, &c)) {
                app->doc.sel_active = 1; app->doc.sel_para = p; app->doc.sel_col = c;
                app->doc.cur_para = p; app->doc.cur_col = c + (int)strlen(app->dlg_buf1);
                snprintf(app->dlg_msg, sizeof(app->dlg_msg), "Found at para %d", p + 1);
            } else fw_strlcpy(app->dlg_msg, "Not found", sizeof(app->dlg_msg));
        } else if (param == 2) {
            int n = fw_doc_replace_all(&app->doc, app->dlg_buf1, app->dlg_buf2, 0);
            app->layout.dirty = 1;
            snprintf(app->dlg_msg, sizeof(app->dlg_msg), "Replaced %d occurrence(s)", n);
        }
    } else if (app->dlg_id == FW_DLG_GOTO && param == 1) {
        int pg = atoi(app->dlg_buf1);
        if (pg < 1) pg = 1;
        if (pg > app->layout.page_count) pg = app->layout.page_count;
        app->cur_page = pg - 1;
        app->dlg_id = FW_DLG_NONE;
    } else if (app->dlg_id == FW_DLG_MERGE_FIELD && param == 1) {
        char spec[80];
        snprintf(spec, sizeof(spec), "MERGE:%.70s", app->dlg_buf1[0] ? app->dlg_buf1 : "Name");
        fw_doc_insert_field(&app->doc, spec);
        app->layout.dirty = 1;
        app->dlg_id = FW_DLG_NONE;
    } else if (app->dlg_id == FW_DLG_SPELLER) {
        if (param >= 100) app->dlg_sel_idx = param - 100;
        else if (param == 1 && app->dlg_sel_idx >= 0 && app->dlg_sel_idx < app->dlg_item_count) {
            FwParagraph *par = &app->doc.secs[app->doc.active_sec].paras[app->dlg_spell_para];
            uint8_t aid = par->attr_ids[app->dlg_spell_col];
            const char *rep = app->dlg_items[app->dlg_sel_idx];
            int rl = (int)strlen(rep);
            uint8_t *aids = (uint8_t *)malloc((size_t)rl);
            fw_para_delete_range(par, app->dlg_spell_col, app->dlg_spell_len);
            if (aids) { memset(aids, aid, (size_t)rl); fw_para_insert_bytes(par, app->dlg_spell_col, rep, aids, rl); free(aids); }
            app->layout.dirty = 1;
            app->doc.cur_para = app->dlg_spell_para;
            app->doc.cur_col = app->dlg_spell_col + rl;
            start_spell_dialog(app);
        } else if (param == 2) {
            app->doc.cur_para = app->dlg_spell_para;
            app->doc.cur_col = app->dlg_spell_col + app->dlg_spell_len;
            start_spell_dialog(app);
        } else if (param == 3 && app->dlg_buf1[0]) {
            fw_spell_add_user(&app->dict, app->dlg_buf1);
            start_spell_dialog(app);
        }
    } else if (app->dlg_id == FW_DLG_THESAURUS) {
        if (param >= 100) app->dlg_sel_idx = param - 100;
        else if (param == 1 && app->dlg_sel_idx < app->dlg_item_count) {
            fw_doc_insert_text(&app->doc, app->dlg_items[app->dlg_sel_idx]);
            app->layout.dirty = 1; app->dlg_id = FW_DLG_NONE;
        }
    } else if (app->dlg_id == FW_DLG_PAGE_SETUP) {
        FwPageSetup *s = &app->doc.setup;
        if (param == 1) { app->layout.dirty = 1; app->dlg_id = FW_DLG_NONE; }
        else if (param == 100) {
            if (s->page_w == 6120 && s->page_h == 7920) { s->page_w = 5950; s->page_h = 8420; }
            else if (s->page_w == 5950) { s->page_w = 6120; s->page_h = 10080; }
            else { s->page_w = 6120; s->page_h = 7920; }
        } else if (param == 101) s->landscape = !s->landscape;
        else if (param == 102) s->columns = (uint8_t)((s->columns % 4) + 1);
        else if (param == 103) { s->margin_left = (s->margin_left == 540) ? 720 : ((s->margin_left == 720) ? 360 : 540); s->margin_right = s->margin_left; }
        else if (param == 104) { s->margin_top = (s->margin_top == 540) ? 720 : ((s->margin_top == 720) ? 360 : 540); s->margin_bottom = s->margin_top; }
        else if (param == 105) { s->header_h = (s->header_h == 300) ? 480 : 300; s->footer_h = s->header_h; }
        else if (param == 106) s->first_page_num = (s->first_page_num % 10) + 1;
        if (app->dlg_id == FW_DLG_PAGE_SETUP) populate_opt_dlg(app);
    } else if (app->dlg_id == FW_DLG_TYPE_SPECS) {
        if (param == 1) { app->layout.dirty = 1; app->dlg_id = FW_DLG_NONE; }
        else if (param == 100) fw_exec_command(app, FW_CMD_SELECT_FONT_0 + ((app->doc.cur_attr.font_id + 1) % (fw_fonts_count() > 0 ? fw_fonts_count() : 1)));
        else if (param == 101) { FwTextAttr a = {0}; a.size_pt = (uint8_t)(app->doc.cur_attr.size_pt >= 36 ? 8 : app->doc.cur_attr.size_pt + 2); fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_SIZE); }
        else if (param == 102) fw_exec_command(app, FW_CMD_STYLE_BOLD);
        else if (param == 103) fw_exec_command(app, FW_CMD_STYLE_ITALIC);
        else if (param == 104) fw_exec_command(app, FW_CMD_STYLE_UNDER);
        else if (param == 105) fw_exec_command(app, FW_CMD_POS_NORMAL + ((app->doc.cur_attr.position + 1) % 3));
        else if (param == 106) { FwTextAttr a = {0}; a.width_pct = (uint8_t)(app->doc.cur_attr.width_pct == 80 ? 100 : (app->doc.cur_attr.width_pct == 100 ? 125 : 80)); fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_WIDTH); }
        else if (param == 107) { FwTextAttr a = {0}; a.color_idx = (uint8_t)((app->doc.cur_attr.color_idx + 1) % 6); fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_COLOR); }
        if (app->dlg_id == FW_DLG_TYPE_SPECS) populate_opt_dlg(app);
    } else if (app->dlg_id == FW_DLG_PARAGRAPH) {
        FwParaFmt *f = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt;
        if (param == 1) { app->layout.dirty = 1; app->dlg_id = FW_DLG_NONE; }
        else if (param == 100) f->align = (uint8_t)((f->align + 1) % 4);
        else if (param == 101) f->spacing = (uint8_t)((f->spacing + 1) % 4);
        else if (param == 102) f->hyphen_on = !f->hyphen_on;
        else if (param == 103) f->page_break_before = !f->page_break_before;
        else if (param == 104) f->first_indent = (f->first_indent == 0) ? 360 : ((f->first_indent == 360) ? 720 : 0);
        else if (param == 105) f->tab_count = 0;
        if (app->dlg_id == FW_DLG_PARAGRAPH) populate_opt_dlg(app);
    } else if (app->dlg_id == FW_DLG_PRINT) {
        extern int fw_plat_print_doc(FwApp *app) __attribute__((weak));
        if (param == 100) {
            if (fw_plat_print_doc) (void)fw_plat_print_doc(app);
            else fw_ui_set_status(app, "Printer output unavailable in this build");
        } else if (param == 101) fw_exec_command(app, FW_CMD_EXPORT_PDF);
        else if (param == 102) fw_exec_command(app, FW_CMD_SAVE_DOCX);
        else if (param == 103) fw_exec_command(app, FW_CMD_SAVE_ODT);
        else if (param == 104) fw_exec_command(app, FW_CMD_SAVE_RTF);
        else if (param == 105) fw_exec_command(app, FW_CMD_SAVE_HTML);
        else if (param == 106) fw_exec_command(app, FW_CMD_SAVE_MD);
        else if (param == 107) fw_exec_command(app, FW_CMD_SAVE_GUIDE);
        else if (param == 108) fw_exec_command(app, FW_CMD_EXPORT_PS);
        else if (param == 109) fw_exec_command(app, FW_CMD_EXPORT_ASCII);
        else if (param == 110) fw_exec_command(app, FW_CMD_EXPORT_FTXT);
        else if (param == 111) fw_exec_command(app, FW_CMD_PRINT_MERGE);
        if (app->dlg_id == FW_DLG_PRINT) app->dlg_id = FW_DLG_NONE;
    } else if (app->dlg_id == FW_DLG_PREFS) {
        if (param == 1) app->dlg_id = FW_DLG_NONE;
        else if (param == 100) app->prefs.units = (uint8_t)((app->prefs.units + 1) % 3);
        else if (param == 101) app->prefs.ruler_mode = (uint8_t)((app->prefs.ruler_mode + 1) % 3);
        else if (param == 102) app->prefs.show_guides = !app->prefs.show_guides;
        else if (param == 103) app->prefs.make_backup = !app->prefs.make_backup;
        else if (param == 104) app->prefs.auto_suggest = !app->prefs.auto_suggest;
        else if (param == 105) app->prefs.ascii_wrap_cols = (uint8_t)(app->prefs.ascii_wrap_cols == 72 ? 80 : (app->prefs.ascii_wrap_cols == 80 ? 0 : 72));
        else if (param == 106) fw_exec_command(app, FW_CMD_DPI_CYCLE);
        else if (param == 107) fw_exec_command(app, FW_CMD_TOGGLE_TB_TABBED);
        else if (param == 108) fw_exec_command(app, FW_CMD_TOGGLE_LIVE_SPELL);
        else if (param == 109) fw_exec_command(app, FW_CMD_CLIP_UNIT_CYCLE);
        if (app->dlg_id == FW_DLG_PREFS) populate_opt_dlg(app);
    } else if (app->dlg_id == FW_DLG_STYLES) {
        if (param >= 100 && param - 100 < app->doc.style_count) {
            fw_doc_apply_style(&app->doc, param - 100);
            app->layout.dirty = 1; app->dlg_id = FW_DLG_NONE;
        } else if (param == 1) app->dlg_id = FW_DLG_NONE;
    } else if (app->dlg_id == FW_DLG_GFX_SETTINGS) {
        if (param == 1) app->dlg_id = FW_DLG_NONE;
        else if (app->doc.selected_gfx >= 0) {
            FwGraphic *g = &app->doc.gfx[app->doc.selected_gfx];
            if (param == 100) g->filled = !g->filled;
            else if (param == 101) g->line_width = (uint8_t)((g->line_width % 4) + 1);
            else if (param == 102) g->stroke_color = (uint8_t)((g->stroke_color + 1) % 7);
            else if (param == 103) g->fill_color = (uint8_t)((g->fill_color + 1) % 8);
            else if (param == 104) g->arrow_end = !g->arrow_end;
            else if (param == 105) g->locked = !g->locked;
            populate_opt_dlg(app);
        }
    } else if (app->dlg_id == FW_DLG_PASTE_SPECIAL) {
        if (param == 100) fw_clip_paste(app, 0);
        else if (param == 101) fw_clip_paste(app, 1);
        else if (param == 102) fw_clip_paste_style(app);
        else if (param == 103) fw_clip_paste_table(app);
        else if (param == 104) fw_clip_paste_smart(app);
        if (param >= 100 || param == 1) app->dlg_id = FW_DLG_NONE;
    } else if (app->dlg_id == FW_DLG_CLIPBOARD) {
        if (param >= 200 && param <= 209) {
            app->prefs.clip_unit = (uint8_t)(param - 200);
            fw_ui_set_status(app, "Clipboard unit: %d", param - 200);
        } else if (param >= 100 && param - 100 < app->clip_hist_count) {
            app->dlg_sel_idx = param - 100;
        } else if (param == 3 && app->clip_hist_scroll > 0) {
            app->clip_hist_scroll--;
        } else if (param == 4 && app->clip_hist_scroll + 8 < app->clip_hist_count) {
            app->clip_hist_scroll++;
        } else if (param == 1) {
            if (app->clip_hist_count > 0 && app->dlg_sel_idx >= 0 && app->dlg_sel_idx < app->clip_hist_count)
                fw_clip_hist_paste(app, app->dlg_sel_idx, 0);
            else
                fw_clip_paste(app, 0);
            app->dlg_id = FW_DLG_NONE;
        } else if (param == 5) {
            if (app->clip_hist_count > 0 && app->dlg_sel_idx >= 0 && app->dlg_sel_idx < app->clip_hist_count)
                fw_clip_hist_paste(app, app->dlg_sel_idx, 1);
            else
                fw_clip_paste(app, 1);
            app->dlg_id = FW_DLG_NONE;
        } else if (param == 6) {
            fw_clip_paste_table(app);
            app->dlg_id = FW_DLG_NONE;
        } else if (param == 7) {
            fw_clip_paste_style(app);
            app->dlg_id = FW_DLG_NONE;
        } else if (param == 8) {
            if (app->clip_hist_count > 0) fw_clip_hist_toggle_pin(app, app->dlg_sel_idx);
        } else if (param == 9) {
            open_file_dlg(app, FW_DLG_FILE_CLIP_IMPORT, app->prefs.doc_drawer, "");
        } else if (param == 10) {
            open_file_dlg(app, FW_DLG_FILE_CLIP_EXPORT, app->prefs.doc_drawer, "ClipUnit.iff");
        } else if (param == 11) {
            if (app->clip_hist_count > 0) {
                fw_clip_hist_delete(app, app->dlg_sel_idx);
                if (app->dlg_sel_idx >= app->clip_hist_count && app->clip_hist_count > 0)
                    app->dlg_sel_idx = app->clip_hist_count - 1;
            }
        } else if (param == 12) {
            fw_clip_hist_clear(app, 1);
            fw_clip_clear(app);
            app->dlg_sel_idx = 0;
        }
    } else if (app->dlg_id == FW_DLG_AREXX_CONSOLE) {
        if (param == 1 && app->dlg_buf1[0]) {
            char rep[192] = "";
            int arc = fw_arexx_exec(app, app->dlg_buf1, rep, sizeof(rep));
            fw_arexx_log_add(app, app->dlg_buf1, arc, rep);
            fw_ui_set_status(app, "ARexx RC=%d%s%s", arc, rep[0] ? ": " : "", rep);
            app->dlg_buf1[0] = '\0';
            fw_ui_sync_chrome(app);
        } else if (param == 3 && app->arexx_log_scroll > 0) {
            app->arexx_log_scroll--;
        } else if (param == 4 && app->arexx_log_scroll + 8 < app->arexx_log_count) {
            app->arexx_log_scroll++;
        } else if (param == 5) {
            fw_exec_command(app, FW_CMD_AREXX_REC_TOGGLE);
        } else if (param == 6) {
            fw_exec_command(app, FW_CMD_AREXX_REC_PLAY);
        } else if (param == 7) {
            open_file_dlg(app, FW_DLG_FILE_AREXX_SAVE, app->prefs.macro_drawer, "RecordedMacro.rexx");
        } else if (param == 8) {
            app->arexx_log_count = 0;
            app->arexx_log_scroll = 0;
        } else if (param >= 100 && param - 100 < app->arexx_log_count) {
            fw_strlcpy(app->dlg_buf1, app->arexx_log[param - 100].cmd, sizeof(app->dlg_buf1));
        } else if (param >= 201 && param <= 205) {
            fw_exec_command(app, FW_CMD_AREXX_M1 + (param - 201));
        } else if (param == 206) {
            open_file_dlg(app, FW_DLG_FILE_AREXX, app->prefs.macro_drawer, "");
        }
    }
    app->dirty_render = 1;
}

void fw_ui_mouse_down(FwApp *app, int x, int y, int button, int shift, int dbl)
{
    int i;
    (void)button;
    /* Check hit boxes (reverse order so modal dialogs win) */
    for (i = app->hit_count - 1; i >= 0; i--) {
        FwHitBox *h = &app->hits[i];
        if (x >= h->x && x < h->x + h->w && y >= h->y && y < h->y + h->h) {
            if (h->kind == 4) { handle_dlg_hit(app, h->param); return; }
            if (app->dlg_id != FW_DLG_NONE) continue;
            if (h->kind == 1) { fw_exec_command(app, h->param); return; }
            if (h->kind == 2) {
                if (h->param == 1) {
                    FwParagraph *cp = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para];
                    int ns = (cp->fmt.style_id + 1) % app->doc.style_count;
                    fw_doc_apply_style(&app->doc, ns); app->layout.dirty = 1;
                } else if (h->param == 2) {
                    fw_exec_command(app, FW_CMD_FONT_PICKER);
                } else if (h->param == 3) {
                    static const int szs[] = { 8, 10, 12, 14, 18, 24, 36 };
                    int k, nxt = 12;
                    for (k = 0; k < 7; k++) if (szs[k] > app->doc.cur_attr.size_pt) { nxt = szs[k]; break; }
                    { FwTextAttr a = {0}; a.size_pt = (uint8_t)nxt; fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_SIZE); app->layout.dirty = 1; }
                } else if (h->param >= 10 && h->param <= 13) {
                    app->doc.active_tab_align = (uint8_t)(h->param - 10);
                    fw_ui_set_status(app, "Tab stop align: %s (click ruler to place)",
                        h->param == 10 ? "Left" : (h->param == 11 ? "Right" : (h->param == 12 ? "Center" : "Decimal")));
                }
                app->dirty_render = 1;
                return;
            }
            if (h->kind == 3) {
                if (h->param == 1) app->cur_page = 0;
                else if (h->param == 2 && app->cur_page > 0) app->cur_page--;
                else if (h->param == 3 && app->cur_page + 1 < app->layout.page_count) app->cur_page++;
                else if (h->param == 4) app->cur_page = app->layout.page_count - 1;
                else if (h->param == 5) { app->fit_mode = FW_FIT_NONE; app->zoom_pct = 100; fw_ui_set_status(app, "Zoom: 100%%"); }
                else if (h->param == 6) {
                    if (app->fit_mode == FW_FIT_NONE) fw_exec_command(app, FW_CMD_VIEW_FIT_WIDTH);
                    else if (app->fit_mode == FW_FIT_WIDTH) fw_exec_command(app, FW_CMD_VIEW_FIT_PAGE);
                    else { app->fit_mode = FW_FIT_NONE; app->zoom_pct = 100; fw_ui_set_status(app, "Zoom: 100%%"); }
                }
                app->dirty_render = 1;
                return;
            }
            if (h->kind == 5) {
                int max_sy = app->content_total_h - app->canvas_h;
                if (max_sy < 0) max_sy = 0;
                if (h->param == 2) app->scroll_y -= 32;
                else if (h->param == 3) app->scroll_y += 32;
                else app->scroll_y = ((y - app->canvas_y) * max_sy) / (app->canvas_h > 24 ? app->canvas_h - 24 : 1);
                if (app->scroll_y < 0) app->scroll_y = 0;
                if (app->scroll_y > max_sy) app->scroll_y = max_sy;
                app->dirty_render = 1;
                return;
            }
            if (h->kind == 6) {
                int max_sx = app->content_total_w - app->canvas_w;
                if (max_sx < 0) max_sx = 0;
                if (h->param == 2) app->scroll_x -= 32;
                else if (h->param == 3) app->scroll_x += 32;
                else app->scroll_x = ((x - app->canvas_x) * max_sx) / (app->canvas_w > 24 ? app->canvas_w - 24 : 1);
                if (app->scroll_x < 0) app->scroll_x = 0;
                if (app->scroll_x > max_sx) app->scroll_x = max_sx;
                app->dirty_render = 1;
                return;
            }
        }
    }
    if (app->dlg_id != FW_DLG_NONE) return;

    /* Click on Horizontal Ruler: add tab stop or drag margins */
    if (app->prefs.ruler_mode > 0 && y >= app->ruler_y && y < app->ruler_y + 20 &&
        x >= app->ruler_x0 && x < app->ruler_x0 + app->ruler_w) {
        FwParaFmt *pf = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt;
        int32_t dp = fw_px_to_dp_x(app, x - app->page_scr_x) - app->doc.setup.margin_left;
        if (dp >= 0 && pf->tab_count < FW_MAX_TABS) {
            pf->tabs[pf->tab_count].pos_dp = dp;
            pf->tabs[pf->tab_count].align = app->doc.active_tab_align;
            pf->tab_count++;
            app->layout.dirty = 1;
            fw_ui_set_status(app, "Added tab stop at %d.%d\"", (int)(dp / 720), (int)(((dp % 720) * 10) / 720));
        }
        return;
    }

    /* Click inside document canvas */
    if (x >= app->canvas_x && x < app->canvas_x + app->canvas_w &&
        y >= app->canvas_y && y < app->canvas_y + app->canvas_h) {
        int32_t px_dp = fw_px_to_dp_x(app, x - app->page_scr_x);
        int32_t py_dp = fw_px_to_dp_y(app, y - app->page_scr_y);

        if (app->doc.active_tool == FW_TOOL_TEXT) {
            int p, c;
            fw_layout_point_to_pos(&app->layout, &app->doc, app->doc.active_sec, app->cur_page, px_dp, py_dp, &p, &c);
            if (dbl) {
                fw_doc_select_word_at(&app->doc, p, c);
            } else if (shift) {
                if (!app->doc.sel_active) { app->doc.sel_active = 1; app->doc.sel_para = app->doc.cur_para; app->doc.sel_col = app->doc.cur_col; }
                app->doc.cur_para = p; app->doc.cur_col = c;
            } else {
                app->doc.sel_active = 0;
                app->doc.cur_para = p; app->doc.cur_col = c;
                app->drag_mode = 1;
            }
            app->doc.selected_gfx = -1;
            app->dirty_render = 1;
        } else if (app->doc.active_tool == FW_TOOL_SELECT || app->doc.active_tool == FW_TOOL_CROP) {
            int found = -1;
            for (i = app->doc.gfx_count - 1; i >= 0; i--) {
                FwGraphic *g = &app->doc.gfx[i];
                if (px_dp >= g->x - 40 && px_dp <= g->x + g->w + 40 &&
                    py_dp >= g->y - 40 && py_dp <= g->y + g->h + 40) { found = i; break; }
            }
            if (found >= 0) {
                if (shift) {
                    app->doc.gfx[found].selected = !app->doc.gfx[found].selected;
                    app->doc.selected_gfx = app->doc.gfx[found].selected ? found : -1;
                    if (app->doc.selected_gfx < 0) {
                        for (i = app->doc.gfx_count - 1; i >= 0; i--) {
                            if (app->doc.gfx[i].selected) { app->doc.selected_gfx = i; break; }
                        }
                    }
                } else {
                    if (!app->doc.gfx[found].selected) {
                        for (i = 0; i < app->doc.gfx_count; i++) app->doc.gfx[i].selected = 0;
                        app->doc.gfx[found].selected = 1;
                    }
                    app->doc.selected_gfx = found;
                }
                if (!app->doc.gfx[found].locked) {
                    app->drag_mode = 3;
                    app->drag_start_x = x; app->drag_start_y = y;
                    app->drag_gfx_orig_x = app->doc.gfx[found].x;
                    app->drag_gfx_orig_y = app->doc.gfx[found].y;
                }
            } else if (!shift) {
                for (i = 0; i < app->doc.gfx_count; i++) app->doc.gfx[i].selected = 0;
                app->doc.selected_gfx = -1;
            }
            app->dirty_render = 1;
        } else {
            /* Drawing tool drag */
            app->drag_mode = 2;
            app->drag_start_x = app->drag_cur_x = x;
            app->drag_start_y = app->drag_cur_y = y;
            app->dirty_render = 1;
        }
    }
}

void fw_ui_mouse_move(FwApp *app, int x, int y)
{
    app->hover_x = x;
    app->hover_y = y;
    if (app->drag_mode == 0 && app->dlg_id == FW_DLG_NONE) {
        int nh = -1, i;
        for (i = app->hit_count - 1; i >= 0; i--) {
            const FwHitBox *h = &app->hits[i];
            if (x >= h->x && x < h->x + h->w && y >= h->y && y < h->y + h->h) {
                if (h->kind == 1 || h->kind == 2 || h->kind == 3) { nh = i; break; }
            }
        }
        if (nh != app->last_hover_hit) {
            app->last_hover_hit = nh;
            app->dirty_render = 1;
        }
    }
    if (app->drag_mode == 1) {
        int32_t px_dp = fw_px_to_dp_x(app, x - app->page_scr_x);
        int32_t py_dp = fw_px_to_dp_y(app, y - app->page_scr_y);
        int p, c;
        fw_layout_point_to_pos(&app->layout, &app->doc, app->doc.active_sec, app->cur_page, px_dp, py_dp, &p, &c);
        if (!app->doc.sel_active) {
            app->doc.sel_active = 1; app->doc.sel_para = app->doc.cur_para; app->doc.sel_col = app->doc.cur_col;
        }
        app->doc.cur_para = p; app->doc.cur_col = c;
        app->dirty_render = 1;
    } else if (app->drag_mode == 2) {
        app->drag_cur_x = x; app->drag_cur_y = y;
        app->dirty_render = 1;
    } else if (app->drag_mode == 3 && app->doc.selected_gfx >= 0) {
        int32_t dx_dp = fw_px_to_dp_x(app, x - app->drag_start_x);
        int32_t dy_dp = fw_px_to_dp_y(app, y - app->drag_start_y);
        if (dx_dp != 0 || dy_dp != 0) {
            for (int gi = 0; gi < app->doc.gfx_count; gi++) {
                FwGraphic *g = &app->doc.gfx[gi];
                if ((g->selected || gi == app->doc.selected_gfx) && !g->locked) {
                    g->x += dx_dp;
                    g->y += dy_dp;
                }
            }
            app->drag_start_x = x;
            app->drag_start_y = y;
            app->doc.modified = 1;
            app->dirty_render = 1;
        }
    }
}

void fw_ui_mouse_up(FwApp *app, int x, int y)
{
    if (app->drag_mode == 2) {
        int32_t x0 = fw_px_to_dp_x(app, app->drag_start_x - app->page_scr_x);
        int32_t y0 = fw_px_to_dp_y(app, app->drag_start_y - app->page_scr_y);
        int32_t x1 = fw_px_to_dp_x(app, x - app->page_scr_x);
        int32_t y1 = fw_px_to_dp_y(app, y - app->page_scr_y);
        if (abs(x1 - x0) > 60 || abs(y1 - y0) > 60) {
            FwGraphic g;
            memset(&g, 0, sizeof(g));
            g.page_idx = (int8_t)(app->doc.active_sec == FW_SEC_LMASTER ? -1 :
                                 (app->doc.active_sec == FW_SEC_RMASTER ? -2 : app->cur_page));
            g.line_width = 1; g.stroke_color = FW_COL_BLACK; g.fill_color = FW_COL_WHITE;
            if (app->doc.active_tool == FW_TOOL_LINE || app->doc.active_tool == FW_TOOL_ORTHO) {
                g.type = (uint8_t)(app->doc.active_tool == FW_TOOL_ORTHO ? FW_GFX_ORTHOLINE : FW_GFX_LINE);
                if (app->doc.active_tool == FW_TOOL_ORTHO) {
                    if (abs(x1 - x0) > abs(y1 - y0)) y1 = y0; else x1 = x0;
                }
                g.x = x0; g.y = y0; g.w = x1 - x0; g.h = y1 - y0;
            } else {
                g.type = (uint8_t)(app->doc.active_tool == FW_TOOL_OVAL ? FW_GFX_OVAL : FW_GFX_BOX);
                g.x = x0 < x1 ? x0 : x1; g.y = y0 < y1 ? y0 : y1;
                g.w = abs(x1 - x0); g.h = abs(y1 - y0);
            }
            fw_doc_add_graphic(&app->doc, &g);
            app->doc.active_tool = FW_TOOL_SELECT;
            fw_ui_set_status(app, "Graphic object added");
        }
    }
    app->drag_mode = 0;
    app->dirty_render = 1;
}

void fw_ui_key_down(FwApp *app, int ch, int special_key, int shift, int ctrl, int alt, int r_amiga)
{
    /* Modal dialog text input */
    if (app->dlg_id != FW_DLG_NONE) {
        char *tb = (app->dlg_id == FW_DLG_FIND && app->dlg_focus == 1) ? app->dlg_buf2 : app->dlg_buf1;
        size_t cap = (app->dlg_id == FW_DLG_FIND && app->dlg_focus == 1) ? sizeof(app->dlg_buf2) : sizeof(app->dlg_buf1);
        if (special_key == FW_KEY_ESC) { app->dlg_id = FW_DLG_NONE; app->dirty_render = 1; return; }
        if (special_key == FW_KEY_RETURN) { handle_dlg_hit(app, 1); return; }
        if (special_key == FW_KEY_BACKSPACE) {
            size_t n = strlen(tb); if (n > 0) tb[n - 1] = '\0';
            app->dirty_render = 1; return;
        }
        if (ch >= 32 && ch < 127) {
            size_t n = strlen(tb);
            if (n + 1 < cap) { tb[n] = (char)ch; tb[n + 1] = '\0'; }
            app->dirty_render = 1;
        }
        return;
    }

    /* Appendix B Right-Amiga Shortcuts */
    if (r_amiga && ch > 0) {
        int lc = tolower(ch);
        switch (lc) {
            case 'n': fw_exec_command(app, FW_CMD_NEW); return;
            case 'o': fw_exec_command(app, FW_CMD_OPEN); return;
            case 'e': fw_exec_command(app, FW_CMD_IMPORT_FILE); return;
            case 't': fw_exec_command(app, FW_CMD_IMPORT_TABLE); return;
            case 's': fw_exec_command(app, FW_CMD_SAVE); return;
            case 'w': fw_exec_command(app, FW_CMD_SAVEAS); return;
            case 'p': fw_exec_command(app, FW_CMD_PRINT); return;
            case 'q': fw_exec_command(app, FW_CMD_QUIT); return;
            case 'z': fw_exec_command(app, FW_CMD_UNDO); return;
            case 'x': fw_exec_command(app, FW_CMD_CUT); return;
            case 'c': fw_exec_command(app, FW_CMD_COPY); return;
            case 'v': fw_exec_command(app, FW_CMD_PASTE); return;
            case 'h': fw_exec_command(app, FW_CMD_PASTE_SPECIAL); return;
            case 'y': fw_exec_command(app, FW_CMD_CLIP_MANAGER); return;
            case 'd': fw_exec_command(app, FW_CMD_AREXX_CONSOLE); return;
            case 'm': fw_exec_command(app, FW_CMD_AREXX_OTHER); return;
            case 'a': fw_exec_command(app, FW_CMD_SELECT_ALL); return;
            case 'b': fw_exec_command(app, FW_CMD_STYLE_BOLD); return;
            case 'i': fw_exec_command(app, FW_CMD_STYLE_ITALIC); return;
            case 'u': fw_exec_command(app, FW_CMD_STYLE_UNDER); return;
            case 'f': fw_exec_command(app, FW_CMD_FIND); return;
            case 'r': fw_exec_command(app, FW_CMD_REPLACE); return;
            case 'l': fw_exec_command(app, FW_CMD_INSERT_PB); return;
            case 'g': fw_exec_command(app, FW_CMD_GOTO_PAGE); return;
            case 'j': fw_exec_command(app, FW_CMD_GFX_FRONT); return;
            case 'k': fw_exec_command(app, FW_CMD_GFX_BACK); return;
            case '0': fw_exec_command(app, FW_CMD_COPY_RULER); return;
            case '1': fw_exec_command(app, FW_CMD_PASTE_RULER); return;
            case '3': fw_exec_command(app, FW_CMD_INSERT_DATE); return;
            case '5': fw_exec_command(app, FW_CMD_INSERT_TIME); return;
            case '7': fw_exec_command(app, FW_CMD_INSERT_PAGENO); return;
            case '[': fw_exec_command(app, FW_CMD_SPELLER); return;
            case ']': fw_exec_command(app, FW_CMD_THESAURUS); return;
            default: break;
        }
    }

    /* Function keys */
    switch (special_key) {
        case FW_KEY_F1:
            if (alt) fw_exec_command(app, FW_CMD_APPLY_STYLE_0 + 5);
            else fw_exec_command(app, FW_CMD_HELP);
            return;
        case FW_KEY_F2: if (alt) fw_exec_command(app, FW_CMD_APPLY_STYLE_0 + 6); return;
        case FW_KEY_F3: if (alt) fw_exec_command(app, FW_CMD_APPLY_STYLE_0 + 7); return;
        case FW_KEY_F4: if (alt) fw_exec_command(app, FW_CMD_APPLY_STYLE_0 + 8); return;
        case FW_KEY_F5: fw_exec_command(app, FW_CMD_STATS); return;
        case FW_KEY_F7: fw_exec_command(app, FW_CMD_SPELLER); return;
        case FW_KEY_RETURN:
            fw_doc_split_para(&app->doc);
            if (app->arexx_rec_active) fw_arexx_record_cmd(app, "NEWLINE");
            app->layout.dirty = 1; app->dirty_render = 1; return;
        case FW_KEY_BACKSPACE:
            fw_doc_backspace(&app->doc);
            if (app->arexx_rec_active) fw_arexx_record_cmd(app, "BACKSPACE");
            app->layout.dirty = 1; app->dirty_render = 1; return;
        case FW_KEY_DELETE:
            fw_doc_delete_char(&app->doc);
            if (app->arexx_rec_active) fw_arexx_record_cmd(app, "DELETE");
            app->layout.dirty = 1; app->dirty_render = 1; return;
        case FW_KEY_TAB:       fw_doc_insert_char(&app->doc, '\t'); app->layout.dirty = 1; app->dirty_render = 1; return;
        case FW_KEY_PGUP:      if (app->cur_page > 0) app->cur_page--; app->dirty_render = 1; return;
        case FW_KEY_PGDN:      if (app->cur_page + 1 < app->layout.page_count) app->cur_page++; app->dirty_render = 1; return;
        case FW_KEY_HOME:      fw_doc_move_cursor(&app->doc, FW_MOVE_LINE_START, shift); app->dirty_render = 1; return;
        case FW_KEY_END:       fw_doc_move_cursor(&app->doc, FW_MOVE_LINE_END, shift); app->dirty_render = 1; return;
        /* Extended Cursor Key Combos */
        case FW_KEY_LEFT:
            if (ctrl && alt) fw_doc_move_cursor(&app->doc, FW_MOVE_LINE_START, shift);
            else if (ctrl)   fw_doc_move_cursor(&app->doc, FW_MOVE_WORD_LEFT, shift);
            else if (alt)    fw_doc_move_cursor(&app->doc, FW_MOVE_SENT_LEFT, shift);
            else             fw_doc_move_cursor(&app->doc, FW_MOVE_CHAR_LEFT, shift);
            app->dirty_render = 1; return;
        case FW_KEY_RIGHT:
            if (ctrl && alt) fw_doc_move_cursor(&app->doc, FW_MOVE_LINE_END, shift);
            else if (ctrl)   fw_doc_move_cursor(&app->doc, FW_MOVE_WORD_RIGHT, shift);
            else if (alt)    fw_doc_move_cursor(&app->doc, FW_MOVE_SENT_RIGHT, shift);
            else             fw_doc_move_cursor(&app->doc, FW_MOVE_CHAR_RIGHT, shift);
            app->dirty_render = 1; return;
        case FW_KEY_UP:
            if (ctrl && alt) fw_doc_move_cursor(&app->doc, FW_MOVE_DOC_START, shift);
            else if (alt)    fw_doc_move_cursor(&app->doc, FW_MOVE_PARA_UP, shift);
            else             fw_doc_move_cursor(&app->doc, FW_MOVE_LINE_UP, shift);
            app->dirty_render = 1; return;
        case FW_KEY_DOWN:
            if (ctrl && alt) fw_doc_move_cursor(&app->doc, FW_MOVE_DOC_END, shift);
            else if (alt)    fw_doc_move_cursor(&app->doc, FW_MOVE_PARA_DOWN, shift);
            else             fw_doc_move_cursor(&app->doc, FW_MOVE_LINE_DOWN, shift);
            app->dirty_render = 1; return;
        default: break;
    }

    if (ch >= 32 && ch < 127) {
        fw_doc_insert_char(&app->doc, (char)ch);
        if (app->arexx_rec_active) {
            char tcmd[16];
            if (ch == '"') fw_strlcpy(tcmd, "TYPE \"\"\"\"", sizeof(tcmd));
            else snprintf(tcmd, sizeof(tcmd), "TYPE \"%c\"", (char)ch);
            fw_arexx_record_cmd(app, tcmd);
        }
        app->layout.dirty = 1;
        app->dirty_render = 1;
    }
}
