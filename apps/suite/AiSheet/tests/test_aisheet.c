#include "aisheet.h"
#include "font_engine.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); return 1; } \
    g_pass++; \
} while (0)

static int approx(double a, double b) { return fabs(a - b) < 1e-4; }

int main(void)
{
    AsApp app;
    as_app_init(&app);
    as_fonts_scan_defaults("support/Fonts");

    /* 1. Dynamic sparse grid & memory-bounded large cell strings */
    AsWorkbook *wb = app.wb;
    CHECK(wb && wb->sheet_count == 3, "3 default sheets created");
    CHECK(as_cell_mem_limit() >= 1024U, "cell memory limit is dynamic");

    char big_str[8193];
    memset(big_str, 'A', 8192);
    big_str[8192] = '\0';
    CHECK(as_sheet_set_cell(wb, 0, 100, 5000, big_str, 1), "set sparse cell CW5001 with 8KB text");
    AsCell *bc = as_sheet_get(wb->sheets[0], 100, 5000);
    CHECK(bc && bc->raw_len == 8192, "8KB dynamic cell preserved");
    as_sheet_clear_cell(wb, 0, 100, 5000, 1);

    /* 2. Formula Engine (Final Calc / Excel / Lotus 1-2-3) */
    as_sheet_set_cell(wb, 0, 0, 0, "10", 1);  /* A1 */
    as_sheet_set_cell(wb, 0, 0, 1, "20", 1);  /* A2 */
    as_sheet_set_cell(wb, 0, 0, 2, "30", 1);  /* A3 */
    as_sheet_set_cell(wb, 0, 0, 3, "40", 1);  /* A4 */
    as_sheet_set_cell(wb, 0, 1, 0, "=SUM(A1:A4)", 1);       /* B1 = 100 */
    as_sheet_set_cell(wb, 0, 1, 1, "=AVERAGE(A1:A4)", 1);   /* B2 = 25 */
    as_sheet_set_cell(wb, 0, 1, 2, "=IF(B1>50, MAX(A1:A4)*2, 0)", 1); /* B3 = 80 */
    as_sheet_set_cell(wb, 0, 1, 3, "@SUM(A1..A4)+10", 1);   /* B4 = 110 (Lotus 1-2-3 syntax) */
    as_sheet_set_cell(wb, 1, 0, 0, "7", 1);                 /* Sheet2!A1 = 7 */
    as_sheet_set_cell(wb, 0, 2, 0, "=Sheet2!A1*B1", 1);     /* C1 = 700 */
    as_sheet_set_cell(wb, 0, 2, 1, "=UPPER(\"amiga\") & \" 68060\"", 1); /* C2 */
    as_sheet_set_cell(wb, 0, 2, 2, "=1/0", 1);              /* C3 = #DIV/0! */
    as_sheet_set_cell(wb, 0, 2, 3, "=C4+1", 1);             /* C4 = #CIRC! */

    CHECK(approx(as_sheet_get(wb->sheets[0], 1, 0)->num_val, 100.0), "SUM(A1:A4) == 100");
    CHECK(approx(as_sheet_get(wb->sheets[0], 1, 1)->num_val, 25.0),  "AVERAGE == 25");
    CHECK(approx(as_sheet_get(wb->sheets[0], 1, 2)->num_val, 80.0),  "IF/MAX == 80");
    CHECK(approx(as_sheet_get(wb->sheets[0], 1, 3)->num_val, 110.0), "Lotus @SUM(A1..A4)+10 == 110");
    CHECK(approx(as_sheet_get(wb->sheets[0], 2, 0)->num_val, 700.0), "3D ref Sheet2!A1*B1 == 700");
    CHECK(strcmp(as_sheet_get(wb->sheets[0], 2, 1)->cached_str, "AMIGA 68060") == 0, "UPPER + & concat");
    CHECK(as_sheet_get(wb->sheets[0], 2, 2)->err == AS_ERR_DIV0, "DIV/0 detected");
    CHECK(as_sheet_get(wb->sheets[0], 2, 3)->err == AS_ERR_CIRC, "CIRC detected");
    as_sheet_clear_cell(wb, 0, 2, 2, 0);
    as_sheet_clear_cell(wb, 0, 2, 3, 0);

    /* 3. Undo / Redo */
    as_sheet_set_cell(wb, 0, 0, 0, "99", 1);
    CHECK(approx(as_sheet_get(wb->sheets[0], 1, 0)->num_val, 189.0), "recalc after edit");
    CHECK(as_wb_undo(wb), "undo works");
    CHECK(approx(as_sheet_get(wb->sheets[0], 1, 0)->num_val, 100.0), "recalc restored after undo");
    CHECK(as_wb_redo(wb), "redo works");
    CHECK(approx(as_sheet_get(wb->sheets[0], 1, 0)->num_val, 189.0), "recalc restored after redo");
    as_wb_undo(wb);

    /* 4. Embedded Graphics (ILBM), Editable Text Blocks, and Charts */
    uint32_t sample_img[16 * 16];
    for (int i = 0; i < 256; i++) sample_img[i] = 0xFF2060C0U;
    CHECK(as_img_save_ilbm("build/host/test_img.ilbm", sample_img, 16, 16), "save 24-bit ILBM");
    uint32_t *dec = NULL; int dw = 0, dh = 0;
    CHECK(as_img_load_file("build/host/test_img.ilbm", &dec, &dw, &dh) && dw == 16 && dh == 16, "decode ILBM");
    int img_id = as_sheet_add_image(wb->sheets[0], dec, dw, dh, 200, 100, 64, 64, "test_img.ilbm");
    free(dec);
    CHECK(img_id > 0, "embedded image added");

    int tb_id = as_sheet_add_textblock(wb->sheets[0], "Initial Note", 300, 50, 200, 60);
    AsObject *tbo = as_sheet_find_object(wb->sheets[0], tb_id);
    CHECK(tbo != NULL, "textblock created");
    as_sheet_obj_set_text(tbo, "Updated Editable Text Block");
    CHECK(strcmp(tbo->text, "Updated Editable Text Block") == 0, "textblock edited");

    int ch_id = as_sheet_add_chart(wb->sheets[0], AS_CHART_BAR, 0, 0, 0, 3, "Sales", 300, 130, 240, 140);
    CHECK(ch_id > 0, "chart added");

    /* 5. Native IFF FORM ASHT round-trip */
    CHECK(as_io_save_asht(wb, "build/host/test.asht"), "save IFF ASHT");
    AsWorkbook *wb2 = as_wb_create();
    CHECK(as_io_load_asht(wb2, "build/host/test.asht"), "load IFF ASHT");
    CHECK(approx(as_sheet_get(wb2->sheets[0], 1, 0)->num_val, 100.0), "ASHT formula round-trip");
    CHECK(wb2->sheets[0]->obj_count == 3, "ASHT preserves image, textblock, chart");
    as_wb_destroy(wb2);

    /* 6. Excel XLSX & XLS, Lotus 1-2-3 WK1, CSV, IFF FTXT */
    CHECK(as_io_save_xlsx(wb, "build/host/test.xlsx"), "save Excel XLSX");
    AsWorkbook *wb_x = as_wb_create();
    CHECK(as_io_load_xlsx(wb_x, "build/host/test.xlsx"), "load Excel XLSX");
    CHECK(approx(as_sheet_get(wb_x->sheets[0], 1, 0)->num_val, 100.0), "XLSX formula round-trip");
    as_wb_destroy(wb_x);

    CHECK(as_io_save_xls(wb, 0, "build/host/test.xls"), "save Excel BIFF2 XLS");

    CHECK(as_io_save_wk1(wb, 0, "build/host/test.wk1"), "save Lotus 1-2-3 WK1");
    AsWorkbook *wb_w = as_wb_create();
    CHECK(as_io_load_wk1(wb_w, 0, "build/host/test.wk1"), "load Lotus 1-2-3 WK1");
    CHECK(approx(as_sheet_get(wb_w->sheets[0], 0, 1)->num_val, 20.0), "WK1 numeric round-trip");
    as_wb_destroy(wb_w);

    CHECK(as_io_save_csv(wb, 0, "build/host/test.csv", ','), "save CSV");
    AsWorkbook *wb_c = as_wb_create();
    CHECK(as_io_load_csv(wb_c, 0, "build/host/test.csv", ','), "load CSV");
    CHECK(approx(as_sheet_get(wb_c->sheets[0], 0, 2)->num_val, 30.0), "CSV round-trip");
    as_wb_destroy(wb_c);

    CHECK(as_io_save_ftxt(wb, 0, "build/host/test.ftxt", 0), "save IFF FTXT DataType");

    /* 7. PDF 1.4 Export (Whole Sheet & Selection) */
    CHECK(as_export_pdf(wb, 0, "build/host/test_sheet.pdf", 0), "export whole sheet PDF");
    wb->sheets[0]->sel_c0 = 0; wb->sheets[0]->sel_r0 = 0;
    wb->sheets[0]->sel_c1 = 1; wb->sheets[0]->sel_r1 = 2;
    CHECK(as_export_pdf(wb, 0, "build/host/test_sel.pdf", 1), "export selection PDF");

    /* 8. Unified Font Engine (TTF / OTF / Intellifont) */
    CHECK(as_fonts_count() >= 4, "fonts initialized");
    int has_ttf = 0, has_otf = 0, has_if = 0;
    for (int i = 0; i < as_fonts_count(); i++) {
        AsFontInfo fi;
        if (as_fonts_get_info(i, &fi)) {
            if (fi.kind == AS_FONTTYPE_TRUETYPE) has_ttf = 1;
            if (fi.kind == AS_FONTTYPE_OPENTYPE) has_otf = 1;
            if (fi.kind == AS_FONTTYPE_INTELLIFONT) has_if = 1;
            if (fi.kind != AS_FONTTYPE_BITMAP) {
                AsGlyphBitmap gb;
                CHECK(as_fonts_render_glyph(i, 14, 0, 'A', 100, &gb), "render outline glyph 'A'");
            }
        }
    }
    CHECK(has_ttf && has_otf && has_if, "TTF, OTF, and Intellifont loaded & rendered");

    /* 9. Clipboard & Tabbed Toolbar UI Render */
    as_ui_dispatch_cmd(&app, AS_CMD_COPY);
    char *clip = as_plat_clip_read_text();
    CHECK(clip && strstr(clip, "100") != NULL, "clipboard FTXT copy works");
    free(clip);

    for (int t = 0; t < AS_TAB_COUNT; t++) {
        app.active_tab = t;
        as_render(&app);
        CHECK(app.fb != NULL && app.fb_w == 800 && app.fb_h == 600, "render tabbed toolbar frame");
    }
    CHECK(as_img_save_ppm("build/host/aisheet_preview.ppm", app.fb, app.fb_w, app.fb_h), "save preview PPM");

    /* 10. Expanded Lotus 1-2-3, SuperCalc & Excel Formulas + Database D* + Data Handling */
    {
        AsWorkbook *w3 = as_wb_create();
        /* Base data on Sheet1 */
        as_sheet_set_cell(w3, 0, 0, 0, "Dept", 0);
        as_sheet_set_cell(w3, 0, 1, 0, "Sales", 0);
        as_sheet_set_cell(w3, 0, 0, 1, "Eng", 0);   as_sheet_set_cell(w3, 0, 1, 1, "100", 0);
        as_sheet_set_cell(w3, 0, 0, 2, "Art", 0);   as_sheet_set_cell(w3, 0, 1, 2, "200", 0);
        as_sheet_set_cell(w3, 0, 0, 3, "Eng", 0);   as_sheet_set_cell(w3, 0, 1, 3, "300", 0);
        as_sheet_set_cell(w3, 0, 0, 4, "Art", 0);   as_sheet_set_cell(w3, 0, 1, 4, "400", 0);
        /* Criteria range D1:D2 -> Dept = Eng */
        as_sheet_set_cell(w3, 0, 3, 0, "Dept", 0);
        as_sheet_set_cell(w3, 0, 3, 1, "Eng", 0);

        /* Database D* functions (Lotus 1-2-3 / Excel) */
        as_sheet_set_cell(w3, 0, 5, 0, "=DSUM(A1:B5,\"Sales\",D1:D2)", 0);
        as_sheet_set_cell(w3, 0, 5, 1, "=DAVG(A1:B5,2,D1:D2)", 0);
        as_sheet_set_cell(w3, 0, 5, 2, "=DCOUNT(A1:B5,\"Sales\",D1:D2)", 0);
        as_sheet_set_cell(w3, 0, 5, 3, "=DMAX(A1:B5,\"Sales\",D1:D2)", 0);
        CHECK(approx(as_sheet_get(w3->sheets[0], 5, 0)->num_val, 400.0), "DSUM == 400");
        CHECK(approx(as_sheet_get(w3->sheets[0], 5, 1)->num_val, 200.0), "DAVG == 200");
        CHECK(approx(as_sheet_get(w3->sheets[0], 5, 2)->num_val, 2.0),   "DCOUNT == 2");
        CHECK(approx(as_sheet_get(w3->sheets[0], 5, 3)->num_val, 300.0), "DMAX == 300");

        /* Named Range + Lotus 1-2-3 +A1, #AND#/#OR#/#NOT#, @STRING, @CTERM */
        CHECK(as_wb_define_name(w3, "SalesData", 0, 1, 1, 1, 4), "define named range SalesData");
        as_sheet_set_cell(w3, 0, 6, 0, "=SUM(SalesData)", 0);
        as_sheet_set_cell(w3, 0, 6, 1, "+B2+B3", 0);
        as_sheet_set_cell(w3, 0, 6, 2, "=B2>50 #AND# #NOT#(B3<100)", 0);
        as_sheet_set_cell(w3, 0, 6, 3, "@STRING(12.345,2)", 0);
        as_sheet_set_cell(w3, 0, 6, 4, "@CTERM(0.1,200,100)", 0);
        as_sheet_set_cell(w3, 0, 6, 5, "=50% * 200", 0);
        CHECK(approx(as_sheet_get(w3->sheets[0], 6, 0)->num_val, 1000.0), "Named range SUM(SalesData) == 1000");
        CHECK(approx(as_sheet_get(w3->sheets[0], 6, 1)->num_val, 300.0),  "Lotus +B2+B3 == 300");
        CHECK(approx(as_sheet_get(w3->sheets[0], 6, 2)->num_val, 1.0),    "Lotus #AND#/#NOT# == 1");
        CHECK(strcmp(as_sheet_get(w3->sheets[0], 6, 3)->cached_str, "12.35") == 0, "Lotus @STRING == 12.35");
        CHECK(approx(as_sheet_get(w3->sheets[0], 6, 4)->num_val, 7.2725), "Lotus @CTERM");
        CHECK(approx(as_sheet_get(w3->sheets[0], 6, 5)->num_val, 100.0),  "Excel 50% * 200 == 100");

        /* SuperCalc & Excel: XLOOKUP, IFS, IFERROR, SUMPRODUCT, LARGE, SLOPE, IRR, SLN, TEXTJOIN, PROPER, DATE/EDATE */
        as_sheet_set_cell(w3, 0, 7, 0, "=XLOOKUP(\"Art\",A2:A5,B2:B5,0)", 0);
        as_sheet_set_cell(w3, 0, 7, 1, "=IFERROR(1/0, 42)", 0);
        as_sheet_set_cell(w3, 0, 7, 2, "=SUMPRODUCT(B2:B3,B4:B5)", 0); /* 100*300 + 200*400 = 110000 */
        as_sheet_set_cell(w3, 0, 7, 3, "=LARGE(B2:B5, 2)", 0);         /* 300 */
        as_sheet_set_cell(w3, 0, 7, 4, "=SLN(10000, 1000, 5)", 0);     /* 1800 */
        as_sheet_set_cell(w3, 0, 7, 5, "=PROPER(\"amiga final calc\")", 0);
        as_sheet_set_cell(w3, 0, 7, 6, "=TEXTJOIN(\"-\",1,\"A\",\"\",\"B\",\"C\")", 0);
        as_sheet_set_cell(w3, 0, 7, 7, "=YEAR(EDATE(DATE(2026,11,15),3))", 0); /* 2027 */
        as_sheet_set_cell(w3, 0, 7, 8, "=CHOOSE(2,\"X\",\"Y\",\"Z\")", 0);
        as_sheet_set_cell(w3, 0, 7, 9, "=ISNUM(B2) + ISTEXT(A2)", 0);
        CHECK(approx(as_sheet_get(w3->sheets[0], 7, 0)->num_val, 200.0),    "XLOOKUP == 200");
        CHECK(approx(as_sheet_get(w3->sheets[0], 7, 1)->num_val, 42.0),     "IFERROR == 42");
        CHECK(approx(as_sheet_get(w3->sheets[0], 7, 2)->num_val, 110000.0), "SUMPRODUCT == 110000");
        CHECK(approx(as_sheet_get(w3->sheets[0], 7, 3)->num_val, 300.0),    "LARGE == 300");
        CHECK(approx(as_sheet_get(w3->sheets[0], 7, 4)->num_val, 1800.0),   "SLN == 1800");
        CHECK(strcmp(as_sheet_get(w3->sheets[0], 7, 5)->cached_str, "Amiga Final Calc") == 0, "PROPER");
        CHECK(strcmp(as_sheet_get(w3->sheets[0], 7, 6)->cached_str, "A-B-C") == 0, "TEXTJOIN");
        CHECK(approx(as_sheet_get(w3->sheets[0], 7, 7)->num_val, 2027.0),   "EDATE/DATE/YEAR == 2027");
        CHECK(strcmp(as_sheet_get(w3->sheets[0], 7, 8)->cached_str, "Y") == 0, "CHOOSE");
        CHECK(approx(as_sheet_get(w3->sheets[0], 7, 9)->num_val, 2.0),      "SuperCalc ISNUM+ISTEXT == 2");

        /* Data Handling: Fill Down (with $ anchor), Remove Duplicates, Text-to-Columns, Transpose */
        as_sheet_set_cell(w3, 1, 0, 0, "10", 0);
        as_sheet_set_cell(w3, 1, 0, 1, "20", 0);
        as_sheet_set_cell(w3, 1, 0, 2, "30", 0);
        as_sheet_set_cell(w3, 1, 1, 0, "=A1+$A$1", 0);
        w3->sheets[1]->sel_c0 = 1; w3->sheets[1]->sel_r0 = 0;
        w3->sheets[1]->sel_c1 = 1; w3->sheets[1]->sel_r1 = 2;
        as_sheet_fill_down(w3, 1);
        CHECK(approx(as_sheet_get(w3->sheets[1], 1, 2)->num_val, 40.0), "Fill Down shifted A1->A3 while keeping $A$1");

        as_sheet_set_cell(w3, 2, 0, 0, "a,b,c", 0);
        w3->sheets[2]->sel_c0 = 0; w3->sheets[2]->sel_r0 = 0;
        w3->sheets[2]->sel_c1 = 0; w3->sheets[2]->sel_r1 = 0;
        CHECK(as_sheet_text_to_columns(w3, 2, ',') == 1, "Text-to-Columns split 1 row");
        CHECK(strcmp(as_sheet_get(w3->sheets[2], 2, 0)->raw, "c") == 0, "Text-to-Columns C1 == c");

        w3->sheets[2]->sel_c0 = 0; w3->sheets[2]->sel_r0 = 0;
        w3->sheets[2]->sel_c1 = 2; w3->sheets[2]->sel_r1 = 0;
        as_sheet_transpose_selection(w3, 2);
        CHECK(strcmp(as_sheet_get(w3->sheets[2], 0, 2)->raw, "c") == 0, "Transpose A3 == c");

        as_sheet_set_cell(w3, 2, 4, 0, "dup", 0);
        as_sheet_set_cell(w3, 2, 4, 1, "uniq", 0);
        as_sheet_set_cell(w3, 2, 4, 2, "dup", 0);
        w3->sheets[2]->sel_c0 = 4; w3->sheets[2]->sel_r0 = 0;
        w3->sheets[2]->sel_c1 = 4; w3->sheets[2]->sel_r1 = 2;
        CHECK(as_sheet_remove_duplicates(w3, 2) == 1, "Remove Duplicates removed 1 row");
        as_wb_destroy(w3);
    }

    /* 11. Wide Format Save & Load Round-Trip Tests (XLS, ODS, SYLK, DIF, XML, HTML, JSON, FTXT) */
    {
        /* XLS BIFF2 round-trip */
        AsWorkbook *wx = as_wb_create();
        CHECK(as_io_load_xls(wx, 0, "build/host/test.xls"), "load Excel BIFF2 XLS");
        CHECK(approx(as_sheet_get(wx->sheets[0], 0, 1)->num_val, 20.0), "XLS numeric round-trip");
        as_wb_destroy(wx);

        /* ODS round-trip (with formulas) */
        CHECK(as_io_save_ods(wb, "build/host/test.ods"), "save OpenDocument ODS");
        AsWorkbook *wo = as_wb_create();
        CHECK(as_io_load_ods(wo, "build/host/test.ods"), "load OpenDocument ODS");
        CHECK(approx(as_sheet_get(wo->sheets[0], 1, 0)->num_val, 100.0), "ODS formula round-trip");
        as_wb_destroy(wo);

        /* SYLK round-trip (with formulas) */
        CHECK(as_io_save_sylk(wb, 0, "build/host/test.slk"), "save SYLK");
        AsWorkbook *ws = as_wb_create();
        CHECK(as_io_load_sylk(ws, 0, "build/host/test.slk"), "load SYLK");
        CHECK(approx(as_sheet_get(ws->sheets[0], 1, 0)->num_val, 100.0), "SYLK formula round-trip");
        as_wb_destroy(ws);

        /* DIF round-trip */
        CHECK(as_io_save_dif(wb, 0, "build/host/test.dif"), "save DIF");
        AsWorkbook *wd = as_wb_create();
        CHECK(as_io_load_dif(wd, 0, "build/host/test.dif"), "load DIF");
        CHECK(approx(as_sheet_get(wd->sheets[0], 0, 3)->num_val, 40.0), "DIF numeric round-trip");
        as_wb_destroy(wd);

        /* Excel 2003 SpreadsheetML XML round-trip */
        CHECK(as_io_save_xml(wb, "build/host/test.xml"), "save Excel XML");
        AsWorkbook *wxml = as_wb_create();
        CHECK(as_io_load_xml(wxml, "build/host/test.xml"), "load Excel XML");
        CHECK(approx(as_sheet_get(wxml->sheets[0], 1, 0)->num_val, 100.0), "XML formula round-trip");
        as_wb_destroy(wxml);

        /* HTML Table round-trip */
        CHECK(as_io_save_html(wb, 0, "build/host/test.html"), "save HTML Table");
        AsWorkbook *wh = as_wb_create();
        CHECK(as_io_load_html(wh, 0, "build/host/test.html"), "load HTML Table");
        CHECK(approx(as_sheet_get(wh->sheets[0], 0, 2)->num_val, 30.0), "HTML round-trip");
        as_wb_destroy(wh);

        /* JSON round-trip */
        CHECK(as_io_save_json(wb, 0, "build/host/test.json"), "save JSON");
        AsWorkbook *wj = as_wb_create();
        CHECK(as_io_load_json(wj, 0, "build/host/test.json"), "load JSON");
        CHECK(approx(as_sheet_get(wj->sheets[0], 1, 0)->num_val, 100.0), "JSON formula round-trip");
        as_wb_destroy(wj);

        /* IFF FTXT round-trip */
        AsWorkbook *wf = as_wb_create();
        CHECK(as_io_load_ftxt(wf, 0, "build/host/test.ftxt"), "load IFF FTXT");
        CHECK(approx(as_sheet_get(wf->sheets[0], 0, 1)->num_val, 20.0), "FTXT round-trip");
        as_wb_destroy(wf);
    }

    /* 12. Enhanced Clipboard Support Tests */
    {
        AsWorkbook *wc = as_wb_create();
        AsSheet *cs = wc->sheets[0];
        as_sheet_set_cell(wc, 0, 0, 0, "10", 0);        /* A1 = 10 */
        as_sheet_set_cell(wc, 0, 1, 0, "20", 0);        /* B1 = 20 */
        as_sheet_set_cell(wc, 0, 2, 0, "=A1+$B$1", 0);  /* C1 = 30 */
        as_sheet_set_cell(wc, 0, 0, 1, "50", 0);        /* A2 = 50 */
        AsCellStyle bold_st = as_default_style();
        bold_st.flags = AS_STYLE_BOLD;
        bold_st.bg_argb = 0xFFFFFFCC;
        as_sheet_set_style(wc, 0, 2, 0, &bold_st);
        as_wb_recalc(wc);

        /* Copy C1 */
        cs->sel_c0 = cs->sel_c1 = 2; cs->sel_r0 = cs->sel_r1 = 0;
        char *tsv = NULL;
        as_sheet_copy_selection(wc, 0, &tsv);
        CHECK(tsv && strcmp(tsv, "30") == 0, "copy selection TSV output");
        free(tsv);

        /* Paste Special: All to C2 -> formula shifts to =A2+$B$1 (70) & bold style copied */
        as_sheet_paste_special(wc, 0, 2, 1, AS_PASTE_ALL);
        as_wb_recalc(wc);
        AsCell *c2 = as_sheet_get(cs, 2, 1);
        CHECK(c2 && approx(c2->num_val, 70.0), "paste all shifts relative formula & keeps $ anchor");
        CHECK(c2 && (c2->style.flags & AS_STYLE_BOLD), "paste all copies cell style");

        /* Paste Special: Values Only to D2 -> literal 30 (not formula) */
        as_sheet_paste_special(wc, 0, 3, 1, AS_PASTE_VALUES);
        AsCell *d2 = as_sheet_get(cs, 3, 1);
        CHECK(d2 && d2->type == AS_CELL_NUMBER && approx(d2->num_val, 30.0), "paste values only");

        /* Paste Special: Formats Only to A2 -> keeps value 50, gets bold style */
        as_sheet_paste_special(wc, 0, 0, 1, AS_PASTE_FORMATS);
        AsCell *a2 = as_sheet_get(cs, 0, 1);
        CHECK(a2 && approx(a2->num_val, 50.0) && (a2->style.flags & AS_STYLE_BOLD), "paste formats only");

        /* Paste Special: Formulas Only to E2 -> keeps destination non-bold style, shifts formula */
        as_sheet_set_cell(wc, 0, 4, 1, "999", 0);
        as_sheet_paste_special(wc, 0, 4, 1, AS_PASTE_FORMULAS);
        AsCell *e2 = as_sheet_get(cs, 4, 1);
        CHECK(e2 && e2->type == AS_CELL_FORMULA && !(e2->style.flags & AS_STYLE_BOLD), "paste formulas only");

        /* Copy 2x1 range A1:B1 and Paste Transpose to A4 -> A4=10, A5=20 */
        cs->sel_c0 = 0; cs->sel_r0 = 0; cs->sel_c1 = 1; cs->sel_r1 = 0;
        as_sheet_copy_selection(wc, 0, NULL);
        as_sheet_paste_special(wc, 0, 0, 3, AS_PASTE_TRANSPOSE);
        CHECK(approx(as_sheet_get(cs, 0, 3)->num_val, 10.0) &&
              approx(as_sheet_get(cs, 0, 4)->num_val, 20.0), "paste transpose");

        /* Clipboard History recall (slot 1 is previous copy of C1 = 30) */
        CHECK(wc->clip_hist_count == 2, "clipboard history records 2 slots");
        CHECK(as_wb_clip_history_select(wc, 1), "clipboard history recall slot #2");
        as_sheet_paste_special(wc, 0, 5, 0, AS_PASTE_VALUES);
        CHECK(approx(as_sheet_get(cs, 5, 0)->num_val, 30.0), "recalled clipboard slot pastes correctly");

        /* Copy CSV with comma quoting & Delimited CSV paste */
        as_sheet_set_cell(wc, 0, 0, 6, "Hello, Amiga", 0);
        as_sheet_set_cell(wc, 0, 1, 6, "68060", 0);
        cs->sel_c0 = 0; cs->sel_r0 = 6; cs->sel_c1 = 1; cs->sel_r1 = 6;
        char *csv = NULL;
        as_sheet_copy_csv(wc, 0, &csv);
        CHECK(csv && strcmp(csv, "\"Hello, Amiga\",68060") == 0, "copy selection as RFC 4180 CSV");
        as_sheet_paste_delimited(wc, 0, 0, 7, csv);
        free(csv);
        CHECK(as_sheet_get(cs, 0, 7) && strcmp(as_sheet_get(cs, 0, 7)->raw, "Hello, Amiga") == 0 &&
              approx(as_sheet_get(cs, 1, 7)->num_val, 68060.0), "delimited CSV auto-detect paste");

        /* Multi-unit Amiga Clipboard isolation (units 0..9) */
        as_plat_clip_set_unit(0);
        as_plat_clip_write_text("UnitZero");
        as_plat_clip_set_unit(3);
        as_plat_clip_write_text("UnitThree");
        as_plat_clip_set_unit(0);
        char *u0 = as_plat_clip_read_text();
        as_plat_clip_set_unit(3);
        char *u3 = as_plat_clip_read_text();
        CHECK(u0 && strcmp(u0, "UnitZero") == 0 && u3 && strcmp(u3, "UnitThree") == 0,
              "multi-unit Amiga clipboard isolation (units 0-9)");
        free(u0); free(u3);
        as_plat_clip_set_unit(0);

        as_wb_destroy(wc);
    }

    /* 13. Full Typography (WB / TTF / OTF / Intellifont) & Enhanced Display Scaling Tests */
    {
        /* UTF-8 & Amiga Latin-1 decoding (e.g. £ U+00A3) */
        const char *u8 = "\xC2\xA3" "100";
        uint32_t cp1 = as_utf8_next(&u8);
        uint32_t cp2 = as_utf8_next(&u8);
        CHECK(cp1 == 0x00A3 && cp2 == '1', "UTF-8 decode of UK Pound (£) and ASCII");
        const char *l1 = "\xA3" "50";
        CHECK(as_utf8_next(&l1) == 0x00A3, "Amiga ISO-8859-1 Latin-1 fallback for £");

        /* Workbench / Intuition font registration, WB tag, and bilinear zoom scaling */
        int wbid = as_fonts_register_wb("topaz.font", 8);
        AsFontInfo wbi;
        CHECK(wbid >= 0 && as_fonts_get_info(wbid, &wbi) && wbi.kind == AS_FONTTYPE_WORKBENCH &&
              strcmp(as_fonts_kind_tag(wbi.kind), "WB") == 0,
              "Workbench font registration & WB kind tag");
        AsGlyphBitmap g1, g2;
        CHECK(as_fonts_render_glyph_cp(wbid, 8, 0, 'A', 100, &g1) && g1.height == 8,
              "Workbench font native 8px glyph render");
        CHECK(as_fonts_render_glyph_cp(wbid, 12, 0, 'A', 200, &g2) && g2.height == 24 && g2.width > g1.width,
              "Workbench font bilinear scaled 24px glyph render");

        /* TrueType (.ttf), OpenType (.otf), and Intellifont (.otag/.type) rendering + UTF-8 £ */
        int ttf_id = as_fonts_open_file("support/Fonts/LiberationSans.ttf");
        int otf_id = as_fonts_open_file("support/Fonts/Loma.otf");
        int if_id  = as_fonts_open_file("support/Fonts/SoftTimes.otag");
        AsFontInfo tfi, ofi, ifi;
        CHECK(ttf_id >= 0 && as_fonts_get_info(ttf_id, &tfi) && tfi.kind == AS_FONTTYPE_TRUETYPE,
              "TrueType (.ttf) font loaded");
        CHECK(otf_id >= 0 && as_fonts_get_info(otf_id, &ofi) && ofi.kind == AS_FONTTYPE_OPENTYPE,
              "OpenType CFF (.otf) font loaded");
        CHECK(if_id >= 0 && as_fonts_get_info(if_id, &ifi) && ifi.kind == AS_FONTTYPE_INTELLIFONT,
              "Compugraphic Intellifont (.otag/.type) font loaded");
        AsGlyphBitmap gpound;
        CHECK(as_fonts_render_glyph_cp(ttf_id, 14, 0, 0x00A3, 150, &gpound) && gpound.width > 0 && gpound.height > 0,
              "TrueType renders Unicode £ (U+00A3) at 150% zoom");
        CHECK(as_fonts_measure_text(ttf_id, 14, 0, "AVATAR", 150) > 0 &&
              as_fonts_measure_text(otf_id, 14, 0, "OpenType", 150) > 0 &&
              as_fonts_measure_text(if_id,  14, 0, "Intellifont", 150) > 0,
              "TTF/OTF/Intellifont text measurement with kerning");

        /* Enhanced Display Scaling: DPI, anisotropic Amiga HIRES aspect ratio, Fit Width & scaled hit-test */
        int sx = 0, sy = 0;
        app.fit_mode = 0; app.zoom_pct = 150; app.dpi_x = 120; app.dpi_y = 120;
        as_app_effective_scale(&app, &sx, &sy);
        CHECK(sx == 187 && sy == 187, "150% zoom @ 120dpi effective scale");
        app.zoom_pct = 100; app.dpi_x = 96; app.dpi_y = 48; /* Classic 640x256 HIRES aspect ratio */
        as_app_effective_scale(&app, &sx, &sy);
        CHECK(sx == 100 && sy == 50, "anisotropic Amiga HIRES aspect ratio scaling");
        app.dpi_x = 96; app.dpi_y = 96; app.zoom_pct = 200;
        /* Verify scaled hit-testing clicks cell B1 at 200% zoom (row hdr 46 + col A 92*2=184 -> x=240 hits col B) */
        int tb_y, tb_h, fb_y, fb_h, grid_y, grid_h, tab_y, status_y;
        as_ui_layout_metrics(&app, &tb_y, &tb_h, &fb_y, &fb_h, &grid_y, &grid_h, &tab_y, &status_y);
        AsEvent mev; memset(&mev, 0, sizeof(mev));
        mev.type = AS_EV_MOUSEDOWN; mev.x = 46 + 184 + 10; mev.y = grid_y + 20 + 5;
        as_ui_handle_event(&app, &mev);
        CHECK(as_wb_active(app.wb)->cur_col == 1 && as_wb_active(app.wb)->cur_row == 0,
              "DPI/Zoom-aware cell hit-testing at 200% zoom");

        /* Verify >2x downscale area-averaging image blit executes cleanly in render.c */
        app.zoom_pct = 50;
        as_render(&app);
        CHECK(app.fb != NULL && app.fb_w > 0 && app.fb_h > 0, "50% zoomed render with area-averaging scaler");
        app.zoom_pct = 100;
    }

    /* 14. Enhanced Whole-Screen Scaling Tests (Auto, 75% Compact, 125/150/200% HiDPI) */
    {
        app.dpi_x = 96; app.dpi_y = 96; app.zoom_pct = 100; app.fit_mode = 0; app.ui_scale_pct = 0;
        app.win_w = 640; app.win_h = 256;
        CHECK(as_app_screen_scale(&app) == 75, "Auto screen scale 640x256 HIRES -> 75% compact");
        app.win_w = 800; app.win_h = 600;
        CHECK(as_app_screen_scale(&app) == 100, "Auto screen scale 800x600 -> 100% native");
        app.win_w = 1280; app.win_h = 1024;
        CHECK(as_app_screen_scale(&app) == 125, "Auto screen scale 1280x1024 RTG -> 125%");
        app.win_w = 1920; app.win_h = 1080;
        CHECK(as_app_screen_scale(&app) == 150, "Auto screen scale 1920x1080 RTG -> 150%");
        app.win_w = 2560; app.win_h = 1440;
        CHECK(as_app_screen_scale(&app) == 200, "Auto screen scale 2560x1440 RTG -> 200%");

        /* Logical canvas size & 200% crisp 2x integer render + physical-to-logical mouse mapping */
        app.win_w = 1600; app.win_h = 1200; app.ui_scale_pct = 200;
        int lw = 0, lh = 0;
        as_app_logical_size(&app, &lw, &lh);
        CHECK(lw == 800 && lh == 600, "200% screen scale 1600x1200 -> 800x600 logical");
        as_render(&app);
        CHECK(app.fb_w == 1600 && app.fb_h == 1200 && app.scale_w == 800 && app.scale_h == 600,
              "200% screen scale allocates & renders logical + physical buffers");

        int tb_y, tb_h, fb_y, fb_h, grid_y, grid_h, tab_y, status_y;
        as_ui_layout_metrics(&app, &tb_y, &tb_h, &fb_y, &fb_h, &grid_y, &grid_h, &tab_y, &status_y);
        AsEvent mev; memset(&mev, 0, sizeof(mev));
        mev.type = AS_EV_MOUSEDOWN;
        mev.x = (46 + 92 + 10) * 2; /* Physical X for logical col B at 200% screen scale */
        mev.y = (grid_y + 20 + 5) * 2;
        as_ui_handle_event(&app, &mev);
        CHECK(as_wb_active(app.wb)->cur_col == 1 && as_wb_active(app.wb)->cur_row == 0,
              "200% whole-screen scaled mouse click maps accurately to cell B1");

        /* 150% bilinear & 75% compact area-averaging screen scale renders */
        app.win_w = 1200; app.win_h = 900; app.ui_scale_pct = 150;
        as_render(&app);
        CHECK(app.scale_w == 800 && app.scale_h == 600, "150% bilinear screen scale render");
        app.win_w = 640; app.win_h = 256; app.ui_scale_pct = 75;
        as_render(&app);
        CHECK(app.scale_w == 853 && app.scale_h == 341, "75% compact HIRES screen scale render");

        app.win_w = 800; app.win_h = 600; app.ui_scale_pct = 100;
    }

    /* 15. Full ARexx Host Support Tests (55+ Commands & OPTIONS RESULTS Replies) */
    {
        char rep[128];
        as_strlcpy(app.arexx_port, "AISHEET.1", sizeof(app.arexx_port));
        CHECK(as_ui_exec_arexx_line(&app, "VERSION", rep, sizeof(rep)) && strncmp(rep, "AiSheet", 7) == 0,
              "ARexx VERSION reply");
        CHECK(as_ui_exec_arexx_line(&app, "PORTNAME", rep, sizeof(rep)) && strcmp(rep, "AISHEET.1") == 0,
              "ARexx PORTNAME reply");

        CHECK(as_ui_exec_arexx_line(&app, "ADDSHEET RexxSheet", rep, sizeof(rep)) && atoi(rep) >= 2,
              "ARexx ADDSHEET");
        CHECK(as_ui_exec_arexx_line(&app, "SELECTSHEET RexxSheet", rep, sizeof(rep)) && strcmp(rep, "RexxSheet") == 0,
              "ARexx SELECTSHEET");
        CHECK(as_ui_exec_arexx_line(&app, "GETSHEET", rep, sizeof(rep)) && strcmp(rep, "RexxSheet") == 0,
              "ARexx GETSHEET");

        CHECK(as_ui_exec_arexx_line(&app, "SETCELL A1 25", rep, sizeof(rep)), "ARexx SETCELL A1");
        CHECK(as_ui_exec_arexx_line(&app, "SETCELL A2 75", rep, sizeof(rep)), "ARexx SETCELL A2");
        CHECK(as_ui_exec_arexx_line(&app, "SETCELL A3 =SUM(A1:A2)", rep, sizeof(rep)), "ARexx SETCELL formula");
        CHECK(as_ui_exec_arexx_line(&app, "RECALC", rep, sizeof(rep)), "ARexx RECALC");
        CHECK(as_ui_exec_arexx_line(&app, "GETVALUE A3", rep, sizeof(rep)) && strcmp(rep, "100") == 0,
              "ARexx GETVALUE formula result");
        CHECK(as_ui_exec_arexx_line(&app, "GETRAW A3", rep, sizeof(rep)) && strcmp(rep, "=SUM(A1:A2)") == 0,
              "ARexx GETRAW formula text");

        CHECK(as_ui_exec_arexx_line(&app, "SELECT A1:A3", rep, sizeof(rep)), "ARexx SELECT range");
        CHECK(as_ui_exec_arexx_line(&app, "GETSEL", rep, sizeof(rep)) && strcmp(rep, "A1:A3") == 0,
              "ARexx GETSEL range");
        CHECK(as_ui_exec_arexx_line(&app, "DEFINENAME RexxRange A1:A2", rep, sizeof(rep)), "ARexx DEFINENAME");
        CHECK(as_ui_exec_arexx_line(&app, "SETCELL B1 =SUM(RexxRange)", rep, sizeof(rep)) &&
              as_ui_exec_arexx_line(&app, "GETVALUE B1", rep, sizeof(rep)) && strcmp(rep, "100") == 0,
              "ARexx named range evaluation");

        CHECK(as_ui_exec_arexx_line(&app, "GOTO A3", rep, sizeof(rep)) &&
              as_ui_exec_arexx_line(&app, "COPY", rep, sizeof(rep)) &&
              as_ui_exec_arexx_line(&app, "GOTO C3", rep, sizeof(rep)) &&
              as_ui_exec_arexx_line(&app, "PASTEVALUES", rep, sizeof(rep)) &&
              as_ui_exec_arexx_line(&app, "GETRAW C3", rep, sizeof(rep)) && strcmp(rep, "100") == 0,
              "ARexx GOTO + COPY + PASTEVALUES");
        CHECK(as_ui_exec_arexx_line(&app, "SETCLIPUNIT 4", rep, sizeof(rep)) && strcmp(rep, "4") == 0 &&
              as_plat_clip_get_unit() == 4, "ARexx SETCLIPUNIT");
        as_ui_exec_arexx_line(&app, "SETCLIPUNIT 0", rep, sizeof(rep));

        CHECK(as_ui_exec_arexx_line(&app, "ADDTEXTBLOCK 20 20 180 60 ARexx Note", rep, sizeof(rep)) && atoi(rep) > 0,
              "ARexx ADDTEXTBLOCK returns object ID");
        int tb_id = atoi(rep);
        CHECK(as_ui_exec_arexx_line(&app, "ADDCHART BAR A1:A3 ARexx Chart", rep, sizeof(rep)) && atoi(rep) > 0,
              "ARexx ADDCHART returns object ID");
        CHECK(as_ui_exec_arexx_line(&app, "DELETEOBJECT", rep, sizeof(rep)) == 0, "ARexx DELETEOBJECT rejects missing arg");
        char delcmd[32]; snprintf(delcmd, sizeof(delcmd), "DELETEOBJECT %d", tb_id);
        CHECK(as_ui_exec_arexx_line(&app, delcmd, rep, sizeof(rep)), "ARexx DELETEOBJECT");

        CHECK(as_ui_exec_arexx_line(&app, "ZOOM 150", rep, sizeof(rep)) && app.zoom_pct == 150, "ARexx ZOOM");
        CHECK(as_ui_exec_arexx_line(&app, "SETDPI 120", rep, sizeof(rep)) && app.dpi_x == 120, "ARexx SETDPI");
        CHECK(as_ui_exec_arexx_line(&app, "SCREENSCALE 125", rep, sizeof(rep)) && app.ui_scale_pct == 125, "ARexx SCREENSCALE");
        CHECK(as_ui_exec_arexx_line(&app, "SAVEAS build/host/arexx_out.json", rep, sizeof(rep)), "ARexx SAVEAS JSON");

        /* Run a multi-line .rexx script with OPTIONS RESULTS & ADDRESS preamble */
        FILE *rf = fopen("build/host/test_macro.rexx", "w");
        if (rf) {
            fputs("/* AiSheet test macro */\nOPTIONS RESULTS\nADDRESS 'AISHEET.1'\n'SETCELL D1 42'\n'RECALC'\nEXIT\n", rf);
            fclose(rf);
        }
        CHECK(as_plat_arexx_run_script(&app, "build/host/test_macro.rexx") &&
              as_ui_exec_arexx_line(&app, "GETVALUE D1", rep, sizeof(rep)) && strcmp(rep, "42") == 0,
              "ARexx script execution with OPTIONS RESULTS / ADDRESS preamble");
    }

    as_app_shutdown(&app);
    printf("ALL %d AISHEET REGRESSION TESTS PASSED!\n", g_pass);
    return 0;
}
