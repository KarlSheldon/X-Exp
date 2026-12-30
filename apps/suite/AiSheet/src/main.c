#include "aisheet.h"
#include "font_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(void)
{
    printf("AiSheet %s (%s) - Amiga 68060 Final Calc-inspired Spreadsheet\n"
           "Usage: AiSheet [options] [file.asht|.xlsx|.wk1|.csv]\n"
           "  -WB                      Open on Workbench screen (default)\n"
           "  -CL / --rtg              Open on CyberGraphX RTG screen\n"
           "  -CN / --aga              Open on native AGA screen\n"
           "  --stacked-toolbars       Start with stacked toolbars (default: tabbed)\n"
           "  --tab <home|format|insert|data>  Select initial toolbar tab\n"
           "  --no-toolbar             Use built-in fallback toolbars\n"
           "  --font <path>            Load TTF/OTF/Intellifont font\n"
           "  --list-fonts             List available WB/TTF/OTF/Intellifont fonts\n"
           "  --export-pdf <out.pdf>   Export active sheet to PDF 1.4\n"
           "  --export-pdf-sel <out>   Export selection to PDF 1.4\n"
           "  --export-xlsx <out.xlsx> Save workbook as Excel (.xlsx)\n"
           "  --export-xls <out.xls>   Save sheet as Excel BIFF2 (.xls)\n"
           "  --export-wk1 <out.wk1>   Save sheet as Lotus 1-2-3 (.wk1)\n"
           "  --export-csv <out.csv>   Save sheet as CSV (.csv)\n"
           "  --dump <out.ppm>         Render WYSIWYG screenshot to PPM\n"
           "  --arexx <script.rexx>    Execute ARexx command script\n"
           "  --version                Show version info\n"
           "  --help                   Show this help\n",
           AS_VERSION, AS_DATE);
}

static void populate_welcome_demo(AsWorkbook *wb)
{
    AsSheet *sh = as_wb_active(wb);
    if (!sh) return;
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;

    as_sheet_set_cell(wb, 0, 0, 0, "AiSheet 1.0 - Q1 Budget (Amiga 68060)", 0);
    as_sheet_set_cell(wb, 0, 0, 2, "Category", 0);
    as_sheet_set_cell(wb, 0, 1, 2, "Jan", 0);
    as_sheet_set_cell(wb, 0, 2, 2, "Feb", 0);
    as_sheet_set_cell(wb, 0, 3, 2, "Mar", 0);
    as_sheet_set_cell(wb, 0, 4, 2, "Total", 0);

    as_sheet_set_cell(wb, 0, 0, 3, "Hardware", 0);
    as_sheet_set_cell(wb, 0, 1, 3, "1250", 0);
    as_sheet_set_cell(wb, 0, 2, 3, "840", 0);
    as_sheet_set_cell(wb, 0, 3, 3, "960", 0);
    as_sheet_set_cell(wb, 0, 4, 3, "=SUM(B4:D4)", 0);

    as_sheet_set_cell(wb, 0, 0, 4, "Software", 0);
    as_sheet_set_cell(wb, 0, 1, 4, "420", 0);
    as_sheet_set_cell(wb, 0, 2, 4, "510", 0);
    as_sheet_set_cell(wb, 0, 3, 4, "395", 0);
    as_sheet_set_cell(wb, 0, 4, 4, "=SUM(B5:D5)", 0);

    as_sheet_set_cell(wb, 0, 0, 5, "Media", 0);
    as_sheet_set_cell(wb, 0, 1, 5, "180", 0);
    as_sheet_set_cell(wb, 0, 2, 5, "215", 0);
    as_sheet_set_cell(wb, 0, 3, 5, "240", 0);
    as_sheet_set_cell(wb, 0, 4, 5, "=SUM(B6:D6)", 0);

    as_sheet_set_cell(wb, 0, 0, 6, "Grand Total", 0);
    as_sheet_set_cell(wb, 0, 1, 6, "=SUM(B4:B6)", 0);
    as_sheet_set_cell(wb, 0, 2, 6, "=SUM(C4:C6)", 0);
    as_sheet_set_cell(wb, 0, 3, 6, "=SUM(D4:D6)", 0);
    as_sheet_set_cell(wb, 0, 4, 6, "=SUM(E4:E6)", 0);

    /* Styling */
    AsCell *hdr = as_sheet_get(sh, 0, 0);
    if (hdr) { hdr->style.flags |= AS_STYLE_BOLD; hdr->style.font_size = 13; hdr->style.fg_argb = 0xFF103878U; }
    for (uint32_t c = 0; c <= 4; c++) {
        AsCell *th = as_sheet_get(sh, c, 2);
        if (th) { th->style.flags |= AS_STYLE_BOLD; th->style.bg_argb = 0xFFD4E2F4U; th->style.border = AS_BORDER_ALL; }
        AsCell *tot = as_sheet_get(sh, c, 6);
        if (tot) { tot->style.flags |= AS_STYLE_BOLD; tot->style.bg_argb = 0xFFEBF4E8U; tot->style.border = AS_BORDER_ALL; }
    }
    for (uint32_t r = 3; r <= 6; r++) {
        for (uint32_t c = 1; c <= 4; c++) {
            AsCell *cl = as_sheet_get(sh, c, r);
            if (cl) { cl->style.num_fmt = AS_NFMT_CURRENCY; cl->style.decimals = 2; }
        }
    }
    as_sheet_set_col_width(sh, 0, 128);
    as_sheet_set_col_width(sh, 1, 96);
    as_sheet_set_col_width(sh, 2, 96);
    as_sheet_set_col_width(sh, 3, 96);
    as_sheet_set_col_width(sh, 4, 102);
    as_sheet_add_textblock(sh, "AiSheet Note:\nEditable text block\nDouble-click to edit!", 526, 24, 210, 74);
    as_sheet_add_chart(sh, AS_CHART_BAR, 4, 3, 4, 5, "Q1 Totals", 526, 112, 210, 152);

    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    wb->dirty = 0;
}

int main(int argc, char **argv)
{
    AsApp app;
    as_app_init(&app);
    as_fonts_scan_defaults(app.font_drawer);
    /* Prefer crisp anti-aliased regular TrueType/OpenType outline font as default when available */
    {
        int fid = -1;
        static const char *const k_pref[] = {
            "Liberation Sans", "LiberationSans-Regular", "DejaVu Sans",
            "DejaVuSans", "Arial", "Helvetica", "Segoe UI", "Verdana", NULL
        };
        for (int p = 0; k_pref[p] && fid < 0; p++) {
            int cand = as_fonts_find_by_name(k_pref[p]);
            if (cand >= 0) {
                AsFontInfo fi;
                if (as_fonts_get_info(cand, &fi) &&
                    !strstr(fi.name, "Bold") && !strstr(fi.name, "Oblique") &&
                    !strstr(fi.name, "Italic") && !strstr(fi.name, "bold") &&
                    !strstr(fi.name, "oblique") && !strstr(fi.name, "italic") &&
                    !strstr(fi.name, "Mono")) {
                    fid = cand;
                }
            }
        }
        if (fid < 0) {
            int first_tt = -1;
            for (int i = 0; i < as_fonts_count(); i++) {
                AsFontInfo fi;
                if (as_fonts_get_info(i, &fi) &&
                    (fi.kind == AS_FONTTYPE_TRUETYPE || fi.kind == AS_FONTTYPE_OPENTYPE)) {
                    if (first_tt < 0) first_tt = i;
                    if (!strstr(fi.name, "Bold") && !strstr(fi.name, "Oblique") &&
                        !strstr(fi.name, "Italic") && !strstr(fi.name, "bold") &&
                        !strstr(fi.name, "oblique") && !strstr(fi.name, "italic") &&
                        !strstr(fi.name, "Mono")) {
                        fid = i;
                        break;
                    }
                }
            }
            if (fid < 0) fid = first_tt;
        }
        if (fid >= 0) app.default_font_id = fid;
    }

    const char *input_file = NULL;
    const char *pdf_out = NULL, *pdf_sel_out = NULL, *xlsx_out = NULL, *xls_out = NULL;
    const char *wk1_out = NULL, *csv_out = NULL, *ods_out = NULL, *slk_out = NULL;
    const char *dif_out = NULL, *xml_out = NULL, *html_out = NULL, *json_out = NULL;
    const char *dump_ppm = NULL, *arexx_path = NULL;
    int list_fonts = 0, headless = 0;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) {
            print_usage();
            as_app_shutdown(&app);
            return 0;
        } else if (strcmp(a, "--version") == 0) {
            printf("AiSheet %s (%s) Amiga 68060\n", AS_VERSION, AS_DATE);
            as_app_shutdown(&app);
            return 0;
        } else if (strcmp(a, "-WB") == 0) {
            app.disp_mode = AS_DISP_WB;
        } else if (strcmp(a, "-CL") == 0 || strcmp(a, "--rtg") == 0) {
            app.disp_mode = AS_DISP_RTG;
        } else if (strcmp(a, "-CN") == 0 || strcmp(a, "--aga") == 0) {
            app.disp_mode = AS_DISP_AGA;
        } else if (strcmp(a, "--stacked-toolbars") == 0) {
            app.tabbed_toolbars = 0;
        } else if (strcmp(a, "--no-toolbar") == 0) {
            app.use_toolbar_lib = 0;
        } else if (strcmp(a, "--zoom") == 0 && i + 1 < argc) {
            const char *zv = argv[++i];
            if (as_strcasecmp(zv, "fit-width") == 0) app.fit_mode = 1;
            else if (as_strcasecmp(zv, "fit-sheet") == 0 || as_strcasecmp(zv, "fit-page") == 0) app.fit_mode = 2;
            else {
                int z = atoi(zv);
                if (z < 25) z = 25; if (z > 400) z = 400;
                app.fit_mode = 0; app.zoom_pct = z;
            }
        } else if (strcmp(a, "--dpi") == 0 && i + 1 < argc) {
            int d = atoi(argv[++i]);
            if (d < 36) d = 36; if (d > 288) d = 288;
            app.dpi_x = app.dpi_y = d;
        } else if (strcmp(a, "--ui-scale") == 0 && i + 1 < argc) {
            const char *sv = argv[++i];
            if (as_strcasecmp(sv, "auto") == 0) app.ui_scale_pct = 0;
            else {
                int s = atoi(sv);
                if (s < 75) s = 75;
                if (s > 200) s = 200;
                app.ui_scale_pct = s;
            }
        } else if (strcmp(a, "--screen") == 0 && i + 1 < argc) {
            int sw = 0, sh = 0;
            if (sscanf(argv[++i], "%dx%d", &sw, &sh) == 2 && sw >= 320 && sh >= 200) {
                if (sw > 3840) sw = 3840;
                if (sh > 2160) sh = 2160;
                app.win_w = sw; app.win_h = sh;
            }
        } else if (strcmp(a, "--port") == 0 && i + 1 < argc) {
            as_strlcpy(app.arexx_port, argv[++i], sizeof(app.arexx_port));
        } else if (strcmp(a, "--list-fonts") == 0) {
            list_fonts = 1; headless = 1;
        } else if (strcmp(a, "--tab") == 0 && i + 1 < argc) {
            const char *t = argv[++i];
            if (as_strcasecmp(t, "format") == 0) app.active_tab = AS_TAB_FORMAT;
            else if (as_strcasecmp(t, "insert") == 0) app.active_tab = AS_TAB_INSERT;
            else if (as_strcasecmp(t, "data") == 0) app.active_tab = AS_TAB_DATA;
            else app.active_tab = AS_TAB_HOME;
        } else if (strcmp(a, "--font") == 0 && i + 1 < argc) {
            as_fonts_open_file(argv[++i]);
        } else if (strcmp(a, "--export-pdf") == 0 && i + 1 < argc) {
            pdf_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-pdf-sel") == 0 && i + 1 < argc) {
            pdf_sel_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-xlsx") == 0 && i + 1 < argc) {
            xlsx_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-xls") == 0 && i + 1 < argc) {
            xls_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-wk1") == 0 && i + 1 < argc) {
            wk1_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-ods") == 0 && i + 1 < argc) {
            ods_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-slk") == 0 && i + 1 < argc) {
            slk_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-dif") == 0 && i + 1 < argc) {
            dif_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-xml") == 0 && i + 1 < argc) {
            xml_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-html") == 0 && i + 1 < argc) {
            html_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-json") == 0 && i + 1 < argc) {
            json_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--export-csv") == 0 && i + 1 < argc) {
            csv_out = argv[++i]; headless = 1;
        } else if (strcmp(a, "--dump") == 0 && i + 1 < argc) {
            dump_ppm = argv[++i]; headless = 1;
        } else if (strcmp(a, "--arexx") == 0 && i + 1 < argc) {
            arexx_path = argv[++i]; headless = 1;
        } else if (a[0] != '-') {
            input_file = a;
        }
    }

    if (input_file) {
        if (!as_io_load_auto(app.wb, input_file)) {
            fprintf(stderr, "AiSheet: failed to load '%s'\n", input_file);
        }
    } else {
        populate_welcome_demo(app.wb);
    }

    if (arexx_path) as_ui_exec_arexx_file(&app, arexx_path);

    if (list_fonts) {
        int nf = as_fonts_count();
        printf("Loaded Fonts (%d):\n", nf);
        for (int i = 0; i < nf; i++) {
            AsFontInfo fi;
            if (as_fonts_get_info(i, &fi)) {
                printf("  [%d] %-24s (%s) %s\n", fi.id, fi.name, as_fonts_kind_tag(fi.kind), fi.path);
            }
        }
    }
    if (pdf_out)     as_export_pdf(app.wb, app.wb->active_sheet, pdf_out, 0);
    if (pdf_sel_out) as_export_pdf(app.wb, app.wb->active_sheet, pdf_sel_out, 1);
    if (xlsx_out)    as_io_save_xlsx(app.wb, xlsx_out);
    if (xls_out)     as_io_save_xls(app.wb, app.wb->active_sheet, xls_out);
    if (wk1_out)     as_io_save_wk1(app.wb, app.wb->active_sheet, wk1_out);
    if (ods_out)     as_io_save_ods(app.wb, ods_out);
    if (slk_out)     as_io_save_sylk(app.wb, app.wb->active_sheet, slk_out);
    if (dif_out)     as_io_save_dif(app.wb, app.wb->active_sheet, dif_out);
    if (xml_out)     as_io_save_xml(app.wb, xml_out);
    if (html_out)    as_io_save_html(app.wb, app.wb->active_sheet, html_out);
    if (json_out)    as_io_save_json(app.wb, app.wb->active_sheet, json_out);
    if (csv_out)     as_io_save_csv(app.wb, app.wb->active_sheet, csv_out, ',');
    if (dump_ppm) {
        as_render(&app);
        as_img_save_ppm(dump_ppm, app.fb, app.fb_w, app.fb_h);
    }

    if (headless) {
        as_app_shutdown(&app);
        return 0;
    }

    if (!as_plat_init(&app)) {
        fprintf(stderr, "AiSheet: failed to initialize display/GUI\n");
        as_app_shutdown(&app);
        return 1;
    }

    while (app.running) {
        if (app.need_redraw) {
            as_render(&app);
            as_plat_present(&app);
        }
        AsEvent ev;
        if (as_plat_poll_event(&app, &ev)) {
            as_ui_handle_event(&app, &ev);
        }
    }

    as_plat_shutdown(&app);
    as_app_shutdown(&app);
    return 0;
}
