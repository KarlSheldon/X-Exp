#include "ap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_help(void)
{
    printf(
        "AiPage %s (%s) - Amiga 68060 Desktop Publishing (Professional Page 2 inspired)\n"
        "Usage: AiPage [options] [document.aipg]\n"
        "  --tabbed-toolbars           Use tabbed toolbars across top (default)\n"
        "  --stacked-toolbars          Show toolbars stacked across top\n"
        "  --tab <file|tools|type|ins> Select initial toolbar tab\n"
        "  --no-toolbar                Disable toolbar.library (use built-in chrome)\n"
        "  --zoom <25..400|fw|fp|fs>   Initial zoom or Fit Width / Page / Selection\n"
        "  --dpi <36..288>             Override screen DPI\n"
        "  --aspect <1:1|2:1>          Pixel aspect ratio (2:1 for AGA non-laced)\n"
        "  --width <W> --height <H>    Window / dump dimensions in pixels\n"
        "  --clip-unit <0..9>          Select Amiga IFF clipboard unit\n"
        "  --font <path>               Load TTF/OTF/Intellifont/WB .font (up to 8x)\n"
        "  --wb-font <name[:size]>     Load Intuition/Workbench font (up to 8x)\n"
        "  --list-fonts                List all loaded fonts and exit\n"
        "  --import <file>             Import DataType graphic/text before action\n"
        "  --export-pdf <out.pdf>      Export whole publication as PDF 1.4\n"
        "  --export-pdf-page <out.pdf> Export current sheet as PDF 1.4\n"
        "  --export-pdf-sel <out.pdf>  Export selected box as PDF 1.4\n"
        "  --export-docx <out.docx>    Save publication as Microsoft Word .docx\n"
        "  --export-rtf <out.rtf>      Save publication as Rich Text Format .rtf\n"
        "  --export-dt <out.ilbm|bmp>  Export graphic/page via DataTypes/ILBM/BMP\n"
        "  --live-spell                Enable live UK English in-work spell checking\n"
        "  --post-spell / --manual-spell  Use post-work manual UK spell checking\n"
        "  --spell                     Run post-work UK English spell check and exit\n"
        "  --rexx-port <name>          Override ARexx host port name (default AIPAGE.1)\n"
        "  --rexx <script.rexx>        Execute ARexx script against document\n"
        "  --rexx-cmd \"<cmd>\"          Execute an ARexx command (up to 8x)\n"
        "  --dump <out.ppm>            Render WYSIWYG workspace screenshot to PPM\n"
        "  --info                      Print document summary and exit\n"
        "  --version                   Print version and target info\n"
        "  --help                      Show this help\n",
        AP_VERSION, AP_DATE);
}

static void parse_args(ApApp *app, int argc, char **argv)
{
    int i;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) app->opts.show_help = 1;
        else if (strcmp(a, "--version") == 0 || strcmp(a, "-v") == 0) app->opts.show_version = 1;
        else if (strcmp(a, "--list-fonts") == 0) app->opts.list_fonts = 1;
        else if (strcmp(a, "--info") == 0) app->opts.show_info = 1;
        else if (strcmp(a, "--no-toolbar") == 0) app->opts.use_toolbar = 0;
        else if (strcmp(a, "--tabbed-toolbars") == 0) app->opts.tabbed_override = 1;
        else if (strcmp(a, "--stacked-toolbars") == 0) app->opts.tabbed_override = 0;
        else if (strcmp(a, "--live-spell") == 0) app->opts.spell_override = 1;
        else if (strcmp(a, "--manual-spell") == 0 || strcmp(a, "--post-spell") == 0) app->opts.spell_override = 0;
        else if (strcmp(a, "--spell") == 0) app->opts.run_spell = 1;
        else if (strcmp(a, "--rexx-port") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.rexx_port, argv[++i], sizeof(app->opts.rexx_port));
        } else if (strcmp(a, "--rexx") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.rexx_script, argv[++i], sizeof(app->opts.rexx_script));
        } else if (strcmp(a, "--rexx-cmd") == 0 && i + 1 < argc) {
            if (app->opts.rexx_cmd_count < 8)
                fw_strlcpy(app->opts.rexx_cmds[app->opts.rexx_cmd_count++], argv[++i], 256);
        } else if (strcmp(a, "--tab") == 0 && i + 1 < argc) {
            const char *t = argv[++i];
            if (fw_strcasecmp(t, "file") == 0) app->opts.initial_tab = AP_TAB_FILE;
            else if (fw_strcasecmp(t, "tools") == 0) app->opts.initial_tab = AP_TAB_TOOLS;
            else if (fw_strcasecmp(t, "type") == 0) app->opts.initial_tab = AP_TAB_TYPE;
            else if (fw_strcasecmp(t, "ins") == 0 || fw_strcasecmp(t, "insert") == 0) app->opts.initial_tab = AP_TAB_INSERT;
        } else if (strcmp(a, "--zoom") == 0 && i + 1 < argc) {
            const char *z = argv[++i];
            if (fw_strcasecmp(z, "fw") == 0 || fw_strcasecmp(z, "fit-width") == 0) app->opts.fit_mode = 1;
            else if (fw_strcasecmp(z, "fp") == 0 || fw_strcasecmp(z, "fit-page") == 0) app->opts.fit_mode = 2;
            else if (fw_strcasecmp(z, "fs") == 0 || fw_strcasecmp(z, "fit-sel") == 0) app->opts.fit_mode = 3;
            else { int v = atoi(z); if (v >= 25 && v <= 400) app->opts.zoom_pct = v; }
        } else if (strcmp(a, "--dpi") == 0 && i + 1 < argc) {
            int v = atoi(argv[++i]);
            if (v >= 36 && v <= 288) app->opts.dpi_override = v;
        } else if (strcmp(a, "--aspect") == 0 && i + 1 < argc) {
            const char *asp = argv[++i];
            if (strcmp(asp, "2:1") == 0 || fw_strcasecmp(asp, "aga") == 0) app->opts.aspect_override = 1;
            else app->opts.aspect_override = 0;
        } else if (strcmp(a, "--width") == 0 && i + 1 < argc) {
            int v = atoi(argv[++i]);
            if (v >= 320 && v <= 2560) app->opts.win_w = v;
        } else if (strcmp(a, "--height") == 0 && i + 1 < argc) {
            int v = atoi(argv[++i]);
            if (v >= 200 && v <= 1600) app->opts.win_h = v;
        } else if (strcmp(a, "--clip-unit") == 0 && i + 1 < argc) {
            int v = atoi(argv[++i]);
            if (v >= 0 && v <= 9) app->opts.clip_unit = v;
        } else if (strcmp(a, "--font") == 0 && i + 1 < argc) {
            if (app->opts.load_font_count < 8)
                fw_strlcpy(app->opts.load_fonts[app->opts.load_font_count++], argv[++i], 256);
        } else if (strcmp(a, "--wb-font") == 0 && i + 1 < argc) {
            if (app->opts.wb_font_count < 8)
                fw_strlcpy(app->opts.wb_fonts[app->opts.wb_font_count++], argv[++i], 128);
        } else if (strcmp(a, "--import") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.import_file, argv[++i], sizeof(app->opts.import_file));
        } else if (strcmp(a, "--create-otf-doc") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.create_otf_doc, argv[++i], sizeof(app->opts.create_otf_doc));
        } else if (strcmp(a, "--export-pdf") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.export_pdf, argv[++i], sizeof(app->opts.export_pdf));
        } else if (strcmp(a, "--export-pdf-page") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.export_pdf_page, argv[++i], sizeof(app->opts.export_pdf_page));
        } else if (strcmp(a, "--export-pdf-sel") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.export_pdf_sel, argv[++i], sizeof(app->opts.export_pdf_sel));
        } else if (strcmp(a, "--export-docx") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.export_docx, argv[++i], sizeof(app->opts.export_docx));
        } else if (strcmp(a, "--export-rtf") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.export_rtf, argv[++i], sizeof(app->opts.export_rtf));
        } else if (strcmp(a, "--export-dt") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.export_dt, argv[++i], sizeof(app->opts.export_dt));
        } else if (strcmp(a, "--dump") == 0 && i + 1 < argc) {
            fw_strlcpy(app->opts.dump_ppm, argv[++i], sizeof(app->opts.dump_ppm));
        } else if (a[0] != '-') {
            fw_strlcpy(app->opts.initial_file, a, sizeof(app->opts.initial_file));
        }
    }
}

int main(int argc, char **argv)
{
    ApApp *app;
    int i, rc = 0, did_cli_op = 0;

    app = (ApApp *)calloc(1, sizeof(ApApp));
    if (!app) return 1;

    ap_app_init(app);
    ap_prefs_load(&app->prefs, "Prefs/AiPage.prefs");
    parse_args(app, argc, argv);

    if (app->opts.show_help) {
        print_help();
        ap_app_free(app); free(app);
        return 0;
    }
    if (app->opts.show_version) {
        printf("AiPage %s (%s) — Amiga 68060 Desktop Publishing\n", AP_VERSION, AP_DATE);
        ap_app_free(app); free(app);
        return 0;
    }

    if (app->opts.tabbed_override >= 0) app->prefs.tabbed_toolbars = app->opts.tabbed_override;
    if (app->opts.initial_tab >= 0)     app->prefs.active_tab = app->opts.initial_tab;
    if (app->opts.dpi_override > 0)     app->prefs.dpi = app->opts.dpi_override;
    if (app->opts.aspect_override >= 0) app->prefs.aspect_2x = app->opts.aspect_override;
    if (app->opts.spell_override >= 0)  app->prefs.live_spell = app->opts.spell_override;
    if (app->opts.rexx_port[0])         fw_strlcpy(app->rexx_port_name, app->opts.rexx_port, sizeof(app->rexx_port_name));
    if (app->opts.win_w > 0)            app->win_w = app->opts.win_w;
    if (app->opts.win_h > 0)            app->win_h = app->opts.win_h;
    if (app->opts.zoom_pct > 0)         app->zoom_pct = app->opts.zoom_pct;
    if (app->opts.fit_mode > 0)         app->fit_mode = app->opts.fit_mode;
    app->prefs.clip_unit = app->opts.clip_unit;

    ap_spell_init(app->prefs.dict_drawer);

    fw_fonts_init();
    fw_fonts_scan_defaults(app->prefs.font_drawer);
    for (i = 0; i < app->opts.load_font_count; i++) fw_fonts_open_file(app->opts.load_fonts[i]);
    for (i = 0; i < app->opts.wb_font_count; i++) {
        char nm[128];
        int sz = 0;
        char *col;
        fw_strlcpy(nm, app->opts.wb_fonts[i], sizeof(nm));
        col = strchr(nm, ':');
        if (col) { *col++ = '\0'; sz = atoi(col); }
        fw_fonts_open_amiga(nm, sz);
    }

    if (app->opts.list_fonts) {
        int cnt = fw_fonts_count();
        printf("Loaded Fonts (%d):\n", cnt);
        for (i = 0; i < cnt; i++) {
            FwFontInfo fi;
            if (fw_fonts_get_info(i, &fi)) {
                printf("  %2d: [%-4s] %-28s (%d glyphs) %s\n",
                       fi.id, fw_fonts_kind_tag(fi.kind), fi.name, fi.num_glyphs, fi.path);
            }
        }
        ap_spell_shutdown();
        fw_fonts_shutdown();
        ap_app_free(app); free(app);
        return 0;
    }

    if (app->opts.create_otf_doc[0]) {
        char err[160] = "";
        ap_doc_populate_otf_showcase(&app->doc);
        if (!ap_aipg_save(&app->doc, app->opts.create_otf_doc, err, sizeof(err))) {
            fprintf(stderr, "Failed to save OpenType showcase '%s': %s\n", app->opts.create_otf_doc, err);
            rc = 1;
        }
        did_cli_op = 1;
    } else if (app->opts.initial_file[0]) {
        char err[160] = "";
        if (!ap_aipg_load(&app->doc, app->opts.initial_file, err, sizeof(err))) {
            fprintf(stderr, "AiPage: %s (starting with sample layout)\n", err);
            ap_doc_populate_sample(&app->doc);
        }
    } else {
        ap_doc_populate_sample(&app->doc);
    }

    if (app->opts.import_file[0]) {
        char err[160] = "";
        if (!ap_dt_import_any(app, app->opts.import_file, err, sizeof(err))) {
            fprintf(stderr, "Import error: %s\n", err);
            rc = 1;
        }
    }
    if (app->opts.rexx_script[0]) {
        char err[160] = "";
        if (!ap_rexx_exec_file(app, app->opts.rexx_script, err, sizeof(err))) {
            fprintf(stderr, "ARexx script error: %s\n", err);
            rc = 1;
        }
        did_cli_op = 1;
    }
    for (i = 0; i < app->opts.rexx_cmd_count; i++) {
        char res[512];
        int rrc = ap_rexx_dispatch(app, app->opts.rexx_cmds[i], res, sizeof(res));
        if (res[0]) printf("%s\n", res);
        if (rrc >= AP_REXX_ERROR) {
            fprintf(stderr, "ARexx command failed (RC=%d): %s\n", rrc, app->opts.rexx_cmds[i]);
            rc = 1;
        }
        did_cli_op = 1;
    }

    if (app->opts.show_info) {
        printf("AiPage %s Document: %s\n  Pages: %d\n  Active Page Boxes: %d\n  UK Spell Mode: %s (%d dict words)\n  ARexx Port: %s\n",
               AP_VERSION, app->doc.filename, app->doc.page_count,
               ap_doc_active_page_c(&app->doc)->box_count,
               app->prefs.live_spell ? "Live (in-work)" : "Post-work (manual)",
               ap_spell_dict_count(), app->rexx_port_name);
        did_cli_op = 1;
    }
    if (app->opts.run_spell) {
        ApSpellHit hit;
        int sp = 0, sb = 0, soff = 0, total = 0;
        printf("UK English Spell Check (%d dictionary entries):\n", ap_spell_dict_count());
        while (ap_spell_find_next(&app->doc, sp, sb, soff, &hit)) {
            int k;
            printf("  Page %d Box #%u +%d: \"%s\"",
                   hit.page_idx + 1, (unsigned)hit.box_id, hit.offset, hit.word);
            if (hit.sugg_count > 0) {
                printf(" -> ");
                for (k = 0; k < hit.sugg_count; k++) {
                    printf("%s%s", k ? ", " : "", hit.suggs[k]);
                }
            }
            printf("\n");
            total++;
            sp = hit.page_idx;
            sb = hit.box_idx;
            soff = hit.offset + hit.length;
        }
        printf("Total UK spelling issues: %d\n", total);
        did_cli_op = 1;
    }
    if (app->opts.export_pdf[0]) {
        char err[160] = "";
        if (!ap_export_pdf(&app->doc, app->opts.export_pdf, AP_PDF_WHOLE_DOC, err, sizeof(err))) {
            fprintf(stderr, "PDF export error: %s\n", err); rc = 1;
        }
        did_cli_op = 1;
    }
    if (app->opts.export_pdf_page[0]) {
        char err[160] = "";
        if (!ap_export_pdf(&app->doc, app->opts.export_pdf_page, AP_PDF_CUR_PAGE, err, sizeof(err))) {
            fprintf(stderr, "PDF sheet export error: %s\n", err); rc = 1;
        }
        did_cli_op = 1;
    }
    if (app->opts.export_pdf_sel[0]) {
        char err[160] = "";
        if (!ap_export_pdf(&app->doc, app->opts.export_pdf_sel, AP_PDF_SELECTION, err, sizeof(err))) {
            fprintf(stderr, "PDF selection export error: %s\n", err); rc = 1;
        }
        did_cli_op = 1;
    }
    if (app->opts.export_docx[0]) {
        char err[160] = "";
        if (!ap_export_docx(&app->doc, app->opts.export_docx, err, sizeof(err))) {
            fprintf(stderr, "DOCX export error: %s\n", err); rc = 1;
        }
        did_cli_op = 1;
    }
    if (app->opts.export_rtf[0]) {
        char err[160] = "";
        if (!ap_export_rtf(&app->doc, app->opts.export_rtf, err, sizeof(err))) {
            fprintf(stderr, "RTF export error: %s\n", err); rc = 1;
        }
        did_cli_op = 1;
    }
    if (app->opts.export_dt[0]) {
        char err[160] = "";
        if (!ap_dt_export_graphic(app, ap_doc_selected_box(&app->doc), app->opts.export_dt, err, sizeof(err))) {
            fprintf(stderr, "DataType export error: %s\n", err); rc = 1;
        }
        did_cli_op = 1;
    }
    if (app->opts.dump_ppm[0]) {
        ap_render_app(app);
        if (!ap_export_ppm(app->fb, app->fb_w, app->fb_h, app->opts.dump_ppm)) {
            fprintf(stderr, "Failed to dump PPM to %s\n", app->opts.dump_ppm); rc = 1;
        }
        did_cli_op = 1;
    }

    if (!did_cli_op) {
        rc = ap_plat_run(app);
    }

    ap_spell_shutdown();
    fw_fonts_shutdown();
    ap_app_free(app);
    free(app);
    return rc;
}
