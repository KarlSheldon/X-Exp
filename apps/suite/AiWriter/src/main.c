#include "fw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_help(void)
{
    printf("AiWriter %s (%s) - Amiga 68060 Word Processor\n", FW_VERSION, FW_DATE);
    printf("Usage: AiWriter [options] [document]\n");
    printf("Screen & Toolbar Options:\n");
    printf("  -WB                 Open on Workbench public screen (default)\n");
    printf("  -CL, --rtg          Open custom CyberGraphX RTG screen\n");
    printf("  -CN, --aga          Open custom native AGA screen\n");
    printf("  --width <px>        Requested window/screen width (default 800)\n");
    printf("  --height <px>       Requested window/screen height (default 600)\n");
    printf("  --zoom <mode>       Zoom percent 25..400, fit-width, or fit-page\n");
    printf("  --dpi <dpi>         Display DPI (72, 96, 120, 144)\n");
    printf("  --no-toolbar        Use built-in fallback toolbars instead of toolbar.library\n");
    printf("  --hide-action-bar   Start with Action Toolbar hidden\n");
    printf("  --hide-format-bar   Start with Format Toolbar hidden\n");
    printf("  --hide-draw-bar     Start with Drawing Toolbar hidden\n");
    printf("  --tabbed-toolbars   Show toolbars as tabs (1 row per tab)\n");
    printf("  --toolbar-tab <t>   Initial tab: action, format, or draw\n");
    printf("Batch / Export / Scripting Options:\n");
    printf("  --dump <out.ppm>    Render WYSIWYG workspace framebuffer to PPM file\n");
    printf("  --stats             Print document statistics\n");
    printf("  --spell             Run spell checker and report misspelled words\n");
    printf("  --live-spell        Enable live inline UK English spell checking\n");
    printf("  --manual-spell      Disable live spell check (check after working)\n");
    printf("  --check-inline      Run inline UK spell check and show red underlines\n");
    printf("  --export-ps <out>   Export document to PostScript Level 2\n");
    printf("  --export-pdf <out>  Export document to PDF 1.4\n");
    printf("  --export-docx <out> Save document as Microsoft Word (.docx)\n");
    printf("  --export-odt <out>  Save document as OpenDocument (.odt)\n");
    printf("  --export-rtf <out>  Save document as Rich Text Format (.rtf)\n");
    printf("  --export-html <out> Export document as HTML5 (.html)\n");
    printf("  --export-md <out>   Export document as Markdown (.md)\n");
    printf("  --export-guide <o>  Export document as AmigaGuide (.guide)\n");
    printf("  --export-csv <out>  Export document table as CSV (.csv)\n");
    printf("  --export-txt <out>  Export document to plain ASCII\n");
    printf("  --export-ftxt <out> Export document to Amiga IFF FTXT\n");
    printf("  --import <file>     Import text/document/graphic/table via DataTypes (up to 8x)\n");
    printf("  --import-gfx <file> Insert graphic (ILBM/PBM/PNG/BMP/GIF/PNM/TGA/DT)\n");
    printf("  --import-table <f>  Insert table/spreadsheet (XLSX/ODS/SYLK/DIF/CSV/TSV)\n");
    printf("  --clip-unit <0..9>  Set Amiga clipboard.device unit (default 0)\n");
    printf("  --clip-manager      Open Clipboard Manager & History dialog\n");
    printf("  --merge <csv> <out> Perform Print Merge with CSV data file\n");
    printf("  --arexx <script>    Execute ARexx macro script\n");
    printf("  --arexx-cmd <cmd>   Execute single ARexx command (up to 8x)\n");
    printf("  --arexx-port <name> Set ARexx public port base name (default AIWITER)\n");
    printf("  --arexx-console     Open ARexx Console & Macro Manager dialog\n");
    printf("  --font <path>       Load TTF/OTF/Intellifont/WB .font file (up to 8x)\n");
    printf("  --wb-font <n[:sz]>  Load Amiga Intuition/Workbench font (up to 8x)\n");
    printf("  --list-fonts        List loaded bitmap and outline fonts and exit\n");
    printf("  --version           Show version and target info\n");
    printf("  --help              Show this help message\n");
}

int main(int argc, char **argv)
{
    static FwApp app;
    int i, rc = 0;
    char err[160] = "";

    fw_app_init(&app);
    app.opts.display_mode = FW_DISP_WB;
    app.opts.use_toolbar = 1;
    app.opts.use_winmenu = 1;
    app.opts.init_tb_tab = -1;
    app.opts.init_live_spell = -1;
    app.opts.init_clip_unit = -1;

    if (argc == 0) {
        fw_plat_parse_workbench(argv, &app.opts, &app.prefs);
    } else {
        for (i = 1; i < argc; i++) {
            const char *a = argv[i];
            if (strcmp(a, "-WB") == 0 || strcmp(a, "-wb") == 0) app.opts.display_mode = FW_DISP_WB;
            else if (strcmp(a, "-CL") == 0 || strcmp(a, "-cl") == 0) app.opts.display_mode = FW_DISP_CL;
            else if (strcmp(a, "-CN") == 0 || strcmp(a, "-cn") == 0) app.opts.display_mode = FW_DISP_CN;
            else if (strcmp(a, "--rtg") == 0) app.opts.display_mode = FW_DISP_RTG;
            else if (strcmp(a, "--aga") == 0) app.opts.display_mode = FW_DISP_AGA;
            else if (strcmp(a, "--no-toolbar") == 0) app.opts.use_toolbar = 0;
            else if (strcmp(a, "--hide-action-bar") == 0) app.opts.hide_tb_action = 1;
            else if (strcmp(a, "--hide-format-bar") == 0) app.opts.hide_tb_format = 1;
            else if (strcmp(a, "--hide-draw-bar") == 0) app.opts.hide_tb_draw = 1;
            else if (strcmp(a, "--tabbed-toolbars") == 0) app.opts.init_tabbed_tb = 1;
            else if (strcmp(a, "--toolbar-tab") == 0 && i + 1 < argc) {
                const char *tv = argv[++i];
                if (fw_strcasecmp(tv, "action") == 0) app.opts.init_tb_tab = FW_TBTAB_ACTION;
                else if (fw_strcasecmp(tv, "format") == 0) app.opts.init_tb_tab = FW_TBTAB_FORMAT;
                else if (fw_strcasecmp(tv, "draw") == 0 || fw_strcasecmp(tv, "drawing") == 0) app.opts.init_tb_tab = FW_TBTAB_DRAW;
            }
            else if (strcmp(a, "--live-spell") == 0) app.opts.init_live_spell = 1;
            else if (strcmp(a, "--manual-spell") == 0) app.opts.init_live_spell = 0;
            else if (strcmp(a, "--check-inline") == 0) app.opts.init_check_inline = 1;
            else if (strcmp(a, "--width") == 0 && i + 1 < argc) app.opts.req_width = atoi(argv[++i]);
            else if (strcmp(a, "--height") == 0 && i + 1 < argc) app.opts.req_height = atoi(argv[++i]);
            else if (strcmp(a, "--zoom") == 0 && i + 1 < argc) {
                const char *zv = argv[++i];
                if (fw_strcasecmp(zv, "fit-width") == 0 || fw_strcasecmp(zv, "fitwidth") == 0) {
                    app.opts.init_fit_mode = FW_FIT_WIDTH;
                } else if (fw_strcasecmp(zv, "fit-page") == 0 || fw_strcasecmp(zv, "fitpage") == 0) {
                    app.opts.init_fit_mode = FW_FIT_PAGE;
                } else {
                    int zp = atoi(zv);
                    if (zp >= 25 && zp <= 400) app.opts.init_zoom = zp;
                }
            }
            else if (strcmp(a, "--dpi") == 0 && i + 1 < argc) {
                int dv = atoi(argv[++i]);
                if (dv >= 36 && dv <= 288) {
                    app.opts.init_dpi_x = dv;
                    app.opts.init_dpi_y = dv;
                }
            }
            else if (strcmp(a, "--clip-unit") == 0 && i + 1 < argc) {
                int cu = atoi(argv[++i]);
                if (cu >= 0 && cu <= 9) app.opts.init_clip_unit = cu;
            }
            else if (strcmp(a, "--clip-manager") == 0) app.opts.init_open_clip_mgr = 1;
            else if (strcmp(a, "--dump") == 0 && i + 1 < argc) app.opts.dump_ppm = argv[++i];
            else if (strcmp(a, "--stats") == 0) app.opts.batch_stats = 1;
            else if (strcmp(a, "--spell") == 0) app.opts.batch_spell = 1;
            else if (strcmp(a, "--export-ps") == 0 && i + 1 < argc) app.opts.export_ps = argv[++i];
            else if (strcmp(a, "--export-pdf") == 0 && i + 1 < argc) app.opts.export_pdf = argv[++i];
            else if ((strcmp(a, "--export-docx") == 0 || strcmp(a, "--save-docx") == 0) && i + 1 < argc) app.opts.export_docx = argv[++i];
            else if ((strcmp(a, "--export-odt") == 0 || strcmp(a, "--save-odt") == 0) && i + 1 < argc) app.opts.export_odt = argv[++i];
            else if ((strcmp(a, "--export-html") == 0 || strcmp(a, "--save-html") == 0) && i + 1 < argc) app.opts.export_html = argv[++i];
            else if ((strcmp(a, "--export-md") == 0 || strcmp(a, "--save-md") == 0) && i + 1 < argc) app.opts.export_md = argv[++i];
            else if ((strcmp(a, "--export-guide") == 0 || strcmp(a, "--save-guide") == 0) && i + 1 < argc) app.opts.export_guide = argv[++i];
            else if (strcmp(a, "--export-csv") == 0 && i + 1 < argc) app.opts.export_csv = argv[++i];
            else if (strcmp(a, "--export-txt") == 0 && i + 1 < argc) app.opts.export_txt = argv[++i];
            else if ((strcmp(a, "--export-rtf") == 0 || strcmp(a, "--save-rtf") == 0) && i + 1 < argc) app.opts.export_rtf = argv[++i];
            else if (strcmp(a, "--export-ftxt") == 0 && i + 1 < argc) app.opts.export_ftxt = argv[++i];
            else if (strcmp(a, "--import") == 0 && i + 1 < argc) {
                if (app.opts.import_file_count < 8) app.opts.import_files[app.opts.import_file_count++] = argv[++i];
                else i++;
            }
            else if (strcmp(a, "--import-gfx") == 0 && i + 1 < argc) app.opts.import_gfx = argv[++i];
            else if (strcmp(a, "--import-table") == 0 && i + 1 < argc) app.opts.import_table = argv[++i];
            else if (strcmp(a, "--merge") == 0 && i + 2 < argc) {
                app.opts.merge_csv = argv[++i];
                app.opts.merge_out = argv[++i];
            }
            else if (strcmp(a, "--arexx") == 0 && i + 1 < argc) app.opts.arexx_script = argv[++i];
            else if (strcmp(a, "--arexx-cmd") == 0 && i + 1 < argc) {
                if (app.opts.arexx_cmd_count < 8) app.opts.arexx_cmds[app.opts.arexx_cmd_count++] = argv[++i];
                else i++;
            }
            else if (strcmp(a, "--arexx-port") == 0 && i + 1 < argc) app.opts.arexx_port_opt = argv[++i];
            else if (strcmp(a, "--arexx-console") == 0) app.opts.init_open_arexx_console = 1;
            else if (strcmp(a, "--font") == 0 && i + 1 < argc) {
                if (app.opts.extra_font_count < 8) {
                    app.opts.extra_fonts[app.opts.extra_font_count++] = argv[++i];
                } else {
                    i++;
                }
            }
            else if (strcmp(a, "--wb-font") == 0 && i + 1 < argc) {
                if (app.opts.extra_wb_font_count < 8) {
                    app.opts.extra_wb_fonts[app.opts.extra_wb_font_count++] = argv[++i];
                } else {
                    i++;
                }
            }
            else if (strcmp(a, "--list-fonts") == 0) app.opts.batch_list_fonts = 1;
            else if (strcmp(a, "--version") == 0) app.opts.batch_version = 1;
            else if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) app.opts.batch_help = 1;
            else if (a[0] != '-') app.opts.input_file = a;
        }
    }

    if (app.opts.hide_tb_action) app.prefs.show_tb_action = 0;
    if (app.opts.hide_tb_format) app.prefs.show_tb_format = 0;
    if (app.opts.hide_tb_draw)   app.prefs.show_tb_draw   = 0;
    if (app.opts.init_tabbed_tb) app.prefs.tabbed_toolbars = 1;
    if (app.opts.init_tb_tab >= 0) app.active_tb_tab = app.opts.init_tb_tab;
    if (app.opts.init_live_spell >= 0) app.prefs.live_spell = (uint8_t)app.opts.init_live_spell;
    if (app.opts.init_check_inline) app.spell_marks_active = 1;
    if (app.opts.init_clip_unit >= 0) app.prefs.clip_unit = (uint8_t)app.opts.init_clip_unit;

    if (app.opts.init_dpi_x > 0) app.prefs.screen_dpi_x = app.opts.init_dpi_x;
    if (app.opts.init_dpi_y > 0) app.prefs.screen_dpi_y = app.opts.init_dpi_y;
    if (app.opts.init_fit_mode != FW_FIT_NONE) app.fit_mode = app.opts.init_fit_mode;
    else if (app.opts.init_zoom >= 25 && app.opts.init_zoom <= 400) app.zoom_pct = app.opts.init_zoom;

    if (app.opts.batch_version) {
        printf("AiWriter %s (%s) - AmigaOS 3.1+ MC68060/FPU (DataTypes / IFF Clipboard / Multi-Format)\n",
               FW_VERSION, FW_DATE);
        fw_app_free(&app);
        return 0;
    }
    if (app.opts.batch_help) {
        print_help();
        fw_app_free(&app);
        return 0;
    }

    /* Rescan configured font drawer and load any explicit --font / --wb-font arguments */
    if (app.prefs.font_drawer[0]) fw_fonts_scan_dir(app.prefs.font_drawer);
    for (i = 0; i < app.opts.extra_font_count; i++) {
        int fid = fw_fonts_open_file(app.opts.extra_fonts[i]);
        if (fid < 0) {
            fprintf(stderr, "AiWriter: failed to load font '%s'\n", app.opts.extra_fonts[i]);
        }
    }
    for (i = 0; i < app.opts.extra_wb_font_count; i++) {
        char spec[128];
        char *colon;
        int sz = 0, fid;
        fw_strlcpy(spec, app.opts.extra_wb_fonts[i], sizeof(spec));
        colon = strrchr(spec, ':');
        if (colon && colon[1] >= '0' && colon[1] <= '9') {
            *colon++ = '\0';
            sz = atoi(colon);
        }
        fid = fw_fonts_open_amiga(spec, sz);
        if (fid < 0) {
            fprintf(stderr, "AiWriter: failed to load Workbench font '%s'\n", app.opts.extra_wb_fonts[i]);
        }
    }

    if (app.opts.batch_list_fonts) {
        int fc = fw_fonts_count();
        printf("Loaded fonts (%d):\n", fc);
        for (i = 0; i < fc; i++) {
            FwFontInfo info;
            if (fw_fonts_get_info(i, &info)) {
                printf("  [%2d] %-4s %-24s upem=%d glyphs=%d%s%s\n",
                       info.id, fw_fonts_kind_tag(info.kind), info.name,
                       info.upem, info.num_glyphs,
                       info.path[0] ? "  " : "", info.path);
            }
        }
        fw_app_free(&app);
        return 0;
    }

    if (app.opts.req_width >= 320) app.win_w = app.opts.req_width;
    if (app.opts.req_height >= 200) app.win_h = app.opts.req_height;

    if (app.opts.input_file) {
        if (!fw_load_document_auto(&app.doc, app.opts.input_file, err, sizeof(err))) {
            fprintf(stderr, "AiWriter: %s\n", err);
            fw_app_free(&app);
            return 10;
        }
    } else {
        fw_doc_insert_text(&app.doc, "Welcome to AiWriter 1.0");
        fw_doc_select_all(&app.doc);
        fw_doc_apply_style(&app.doc, 2);
        fw_doc_clear_sel(&app.doc);
        fw_doc_move_cursor(&app.doc, FW_MOVE_DOC_END, 0);
        fw_doc_split_para(&app.doc);
        fw_doc_apply_style(&app.doc, 1);
        fw_doc_insert_text(&app.doc,
            "Amiga 68060 word processor with toolbar.library v47 window menus, "
            "configurable top toolbars, outline fonts, PDF/DOCX/RTF export, and WYSIWYG layout.");
        app.doc.modified = 0;
    }

    fw_layout_compute(&app.layout, &app.doc);

    /* Apply CLI imports (DataTypes / Graphics / Tables / Documents) */
    for (i = 0; i < app.opts.import_file_count; i++) {
        if (!fw_import_any_file(&app, app.opts.import_files[i], 1, err, sizeof(err))) {
            fprintf(stderr, "Import failed (%s): %s\n", app.opts.import_files[i], err);
            rc = 10;
        }
    }
    if (app.opts.import_table) {
        if (!fw_import_table_file(&app.doc, app.opts.import_table, err, sizeof(err))) {
            fprintf(stderr, "Table import failed (%s): %s\n", app.opts.import_table, err);
            rc = 10;
        }
    }
    if (app.opts.import_gfx) {
        if (!fw_import_graphic_file(&app, app.opts.import_gfx, err, sizeof(err))) {
            fprintf(stderr, "Graphic import failed (%s): %s\n", app.opts.import_gfx, err);
            rc = 10;
        }
    }
    fw_layout_compute(&app.layout, &app.doc);

    if (app.opts.arexx_port_opt && app.opts.arexx_port_opt[0]) {
        char up[36];
        size_t j = 0;
        while (app.opts.arexx_port_opt[j] && j + 1 < sizeof(up)) {
            char ch = app.opts.arexx_port_opt[j];
            if (ch >= 'a' && ch <= 'z') ch = (char)(ch - ('a' - 'A'));
            up[j++] = ch;
        }
        up[j] = '\0';
        if (strchr(up, '.')) fw_strlcpy(app.arexx_port_name, up, sizeof(app.arexx_port_name));
        else snprintf(app.arexx_port_name, sizeof(app.arexx_port_name), "%s.1", up);
    }

    if (app.opts.arexx_script) {
        char sum[160] = "";
        int arc = fw_arexx_run_script(&app, app.opts.arexx_script, sum, sizeof(sum));
        printf("%s\n", sum);
        if (arc >= 10) rc = 10;
        fw_layout_compute(&app.layout, &app.doc);
    }
    for (i = 0; i < app.opts.arexx_cmd_count; i++) {
        char rep[256] = "";
        int arc = fw_arexx_exec(&app, app.opts.arexx_cmds[i], rep, sizeof(rep));
        fw_arexx_log_add(&app, app.opts.arexx_cmds[i], arc, rep);
        if (rep[0]) printf("%s\n", rep);
        if (arc >= 10) rc = 10;
        fw_layout_compute(&app.layout, &app.doc);
    }

    if (app.opts.batch_stats || app.opts.batch_spell || app.opts.export_ps ||
        app.opts.export_pdf || app.opts.export_docx || app.opts.export_odt ||
        app.opts.export_html || app.opts.export_md || app.opts.export_guide ||
        app.opts.export_csv ||
        app.opts.export_txt || app.opts.export_rtf || app.opts.export_ftxt ||
        app.opts.merge_csv || app.opts.dump_ppm || app.opts.arexx_script ||
        app.opts.arexx_cmd_count > 0) {
        if (app.opts.batch_stats) {
            FwDocStats st;
            fw_doc_compute_stats(&app.doc, &app.layout, &st);
            printf("Document: %s\nPages: %d\nParagraphs: %d\nLines: %d\nWords: %d\nChars (spaces): %d\nChars (no spaces): %d\nGraphics: %d\n",
                   app.doc.filename, st.pages, st.paragraphs, st.lines, st.words,
                   st.chars_with_spaces, st.chars_no_spaces, st.graphics);
        }
        if (app.opts.batch_spell) {
            int p = 0, c = 0, l = 0, misses = 0;
            char w[64];
            fw_spell_load_default(&app.dict);
            while (fw_spell_find_next(&app.dict, &app.doc, p, c, &p, &c, &l, w, sizeof(w))) {
                char sug[3][48];
                int sc = fw_spell_suggest(&app.dict, w, sug, 3);
                printf("SPELL MISS: '%s' (para %d col %d)", w, p + 1, c + 1);
                if (sc > 0) printf(" -> suggest: %s", sug[0]);
                printf("\n");
                c += l;
                misses++;
                if (misses >= 30) break;
            }
            printf("Spell check complete: %d issue(s) found.\n", misses);
        }
        if (app.opts.export_txt) {
            if (!fw_export_ascii(&app.doc, app.opts.export_txt, app.prefs.ascii_wrap_cols, err, sizeof(err))) {
                fprintf(stderr, "ASCII export failed: %s\n", err); rc = 10;
            } else printf("Exported ASCII: %s\n", app.opts.export_txt);
        }
        if (app.opts.export_ftxt) {
            if (!fw_export_ftxt(&app.doc, app.opts.export_ftxt, err, sizeof(err))) {
                fprintf(stderr, "FTXT export failed: %s\n", err); rc = 10;
            } else printf("Exported FTXT: %s\n", app.opts.export_ftxt);
        }
        if (app.opts.export_rtf) {
            if (!fw_export_rtf(&app.doc, app.opts.export_rtf, err, sizeof(err))) {
                fprintf(stderr, "RTF export failed: %s\n", err); rc = 10;
            } else printf("Exported RTF: %s\n", app.opts.export_rtf);
        }
        if (app.opts.export_docx) {
            if (!fw_export_docx(&app.doc, app.opts.export_docx, err, sizeof(err))) {
                fprintf(stderr, "DOCX save failed: %s\n", err); rc = 10;
            } else printf("Saved DOCX: %s\n", app.opts.export_docx);
        }
        if (app.opts.export_odt) {
            if (!fw_export_odt(&app.doc, app.opts.export_odt, err, sizeof(err))) {
                fprintf(stderr, "ODT save failed: %s\n", err); rc = 10;
            } else printf("Saved ODT: %s\n", app.opts.export_odt);
        }
        if (app.opts.export_html) {
            if (!fw_export_html(&app.doc, app.opts.export_html, err, sizeof(err))) {
                fprintf(stderr, "HTML export failed: %s\n", err); rc = 10;
            } else printf("Exported HTML: %s\n", app.opts.export_html);
        }
        if (app.opts.export_md) {
            if (!fw_export_markdown(&app.doc, app.opts.export_md, err, sizeof(err))) {
                fprintf(stderr, "Markdown export failed: %s\n", err); rc = 10;
            } else printf("Exported Markdown: %s\n", app.opts.export_md);
        }
        if (app.opts.export_guide) {
            if (!fw_export_amigaguide(&app.doc, app.opts.export_guide, err, sizeof(err))) {
                fprintf(stderr, "AmigaGuide export failed: %s\n", err); rc = 10;
            } else printf("Exported AmigaGuide: %s\n", app.opts.export_guide);
        }
        if (app.opts.export_csv) {
            if (!fw_export_csv(&app.doc, app.opts.export_csv, err, sizeof(err))) {
                fprintf(stderr, "CSV export failed: %s\n", err); rc = 10;
            } else printf("Exported CSV: %s\n", app.opts.export_csv);
        }
        if (app.opts.export_ps) {
            if (!fw_export_ps(&app.doc, &app.layout, app.opts.export_ps, err, sizeof(err))) {
                fprintf(stderr, "PS export failed: %s\n", err); rc = 10;
            } else printf("Exported PostScript: %s\n", app.opts.export_ps);
        }
        if (app.opts.export_pdf) {
            if (!fw_export_pdf(&app.doc, &app.layout, app.opts.export_pdf, err, sizeof(err))) {
                fprintf(stderr, "PDF export failed: %s\n", err); rc = 10;
            } else printf("Exported PDF: %s\n", app.opts.export_pdf);
        }
        if (app.opts.merge_csv && app.opts.merge_out) {
            int recs = 0;
            if (!fw_print_merge(&app.doc, app.opts.merge_csv, app.opts.merge_out, 0, &recs, err, sizeof(err))) {
                fprintf(stderr, "Print merge failed: %s\n", err); rc = 10;
            } else printf("Print merged %d record(s) -> %s\n", recs, app.opts.merge_out);
        }
        if (app.opts.init_open_clip_mgr) {
            fw_exec_command(&app, FW_CMD_CLIP_MANAGER);
        }
        if (app.opts.init_open_arexx_console) {
            fw_exec_command(&app, FW_CMD_AREXX_CONSOLE);
        }
        if (app.opts.dump_ppm) {
            fw_render(&app);
            if (!fw_save_ppm(app.opts.dump_ppm, app.fb, app.win_w, app.win_h)) {
                fprintf(stderr, "PPM dump failed: %s\n", app.opts.dump_ppm); rc = 10;
            } else printf("Dumped PPM: %s (%dx%d)\n", app.opts.dump_ppm, app.win_w, app.win_h);
        }
        fw_app_free(&app);
        return rc;
    }

    if (app.opts.init_open_clip_mgr) fw_exec_command(&app, FW_CMD_CLIP_MANAGER);
    if (app.opts.init_open_arexx_console) fw_exec_command(&app, FW_CMD_AREXX_CONSOLE);
    rc = fw_plat_run_gui(&app);
    fw_app_free(&app);
    return rc;
}
