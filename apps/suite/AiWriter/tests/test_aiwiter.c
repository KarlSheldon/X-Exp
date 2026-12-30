#include "fw.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_doc_editing_and_undo(void)
{
    FwDocument doc;
    FwTextAttr a;
    int p0, c0, p1, c1;
    fw_doc_init(&doc);
    fw_doc_insert_text(&doc, "Hello Amiga 68060 world!");
    assert(doc.secs[FW_SEC_BODY].count == 1);
    assert(doc.secs[FW_SEC_BODY].paras[0].len == 24);

    /* Appendix A cursor moves */
    fw_doc_move_cursor(&doc, FW_MOVE_DOC_START, 0);
    assert(doc.cur_para == 0 && doc.cur_col == 0);
    fw_doc_move_cursor(&doc, FW_MOVE_WORD_RIGHT, 1);
    assert(fw_doc_get_sel(&doc, &p0, &c0, &p1, &c1));
    assert(p0 == 0 && c0 == 0 && c1 >= 5);

    /* Bold toggle on selection */
    memset(&a, 0, sizeof(a));
    a.style_flags = FW_STYLE_BOLD;
    fw_doc_apply_attr_to_sel(&doc, &a, FW_AMASK_STYLE | FW_AMASK_TOGGLE);
    assert(doc.attrs.items[doc.secs[FW_SEC_BODY].paras[0].attr_ids[0]].style_flags & FW_STYLE_BOLD);

    /* Cut & Paste */
    fw_doc_cut(&doc);
    assert(doc.clip_len >= 5);
    fw_doc_move_cursor(&doc, FW_MOVE_DOC_END, 0);
    fw_doc_paste(&doc);
    assert(doc.secs[FW_SEC_BODY].paras[0].len == 24);

    /* Undo & Split para inheriting ruler */
    doc.secs[FW_SEC_BODY].paras[0].fmt.align = FW_ALIGN_CENTER;
    fw_doc_split_para(&doc);
    assert(doc.secs[FW_SEC_BODY].count == 2);
    assert(doc.secs[FW_SEC_BODY].paras[1].fmt.align == FW_ALIGN_CENTER);
    assert(fw_doc_undo(&doc));
    assert(doc.secs[FW_SEC_BODY].count == 1);

    /* Sort */
    fw_doc_clear(&doc);
    fw_doc_insert_text(&doc, "Zebra\nApple\nMango");
    fw_doc_sort_paras(&doc, 0);
    assert(strcmp(doc.secs[FW_SEC_BODY].paras[0].text, "Apple") == 0);
    assert(strcmp(doc.secs[FW_SEC_BODY].paras[2].text, "Zebra") == 0);

    /* Outline promote/demote */
    fw_doc_outline_step(&doc, 2);
    assert(doc.secs[FW_SEC_BODY].paras[0].fmt.outline_level == 2);
    fw_doc_outline_step(&doc, -1);
    assert(doc.secs[FW_SEC_BODY].paras[0].fmt.outline_level == 1);

    fw_doc_free(&doc);
    printf("PASS: document editing, selection, undo, Appendix A nav, sort, outline\n");
}

static void test_layout_and_pagination(void)
{
    FwDocument doc;
    FwLayout lay;
    int pg = 0, line_no = 0, p = 0, c = 0;
    int32_t cx = 0, cy = 0, ch = 0;
    int i;

    fw_doc_init(&doc);
    fw_layout_init(&lay);
    doc.setup.columns = 2;
    for (i = 0; i < 6; i++) {
        fw_doc_insert_text(&doc, "AiWiter performs proportional word wrapping with full justification and soft hyphenation across snaking columns. ");
    }
    doc.secs[FW_SEC_BODY].paras[0].fmt.align = FW_ALIGN_FULL;
    doc.secs[FW_SEC_BODY].paras[0].fmt.hyphen_on = 1;
    doc.secs[FW_SEC_BODY].paras[0].fmt.tab_count = 1;
    doc.secs[FW_SEC_BODY].paras[0].fmt.tabs[0].pos_dp = 1440;
    doc.secs[FW_SEC_BODY].paras[0].fmt.tabs[0].align = FW_TAB_DECIMAL;
    fw_doc_split_para(&doc);
    doc.secs[FW_SEC_BODY].paras[1].fmt.page_break_before = 1;
    fw_doc_insert_text(&doc, "Page two content.");
    fw_layout_compute(&lay, &doc);
    assert(lay.line_count >= 5);
    assert(lay.page_count >= 1);
    assert(fw_layout_pos_to_point(&lay, &doc, FW_SEC_BODY, 0, 10, &pg, &cx, &cy, &ch, &line_no));
    assert(fw_layout_point_to_pos(&lay, &doc, FW_SEC_BODY, pg, cx + 10, cy + 20, &p, &c));
    assert(p == 0);
    fw_layout_free(&lay);
    fw_doc_free(&doc);
    printf("PASS: proportional layout, columns, justification, page breaks, hit-testing\n");
}

static void test_ilbm_and_formats(void)
{
    FwDocument doc, doc2;
    FwLayout lay;
    uint8_t *raw = NULL;
    size_t rlen = 0;
    uint32_t *argb = NULL;
    int w = 0, h = 0, recs = 0;
    char err[128] = "";
    FILE *fp;
    char hdr[64] = "";

    /* Decode generated Sailboat.iff & AmigaCheck.iff */
    assert(fw_ilbm_load_file("support/ClipArt/Sailboat.iff", &raw, &rlen, &argb, &w, &h));
    assert(w == 160 && h == 140 && argb != NULL);
    free(raw); free(argb);
    assert(fw_ilbm_load_file("support/ClipArt/AmigaCheck.iff", NULL, NULL, &argb, &w, &h));
    assert(w == 88 && h == 88 && argb != NULL);
    free(argb);

    /* Load Welcome.fw SWRT & round-trip */
    fw_doc_init(&doc);
    fw_doc_init(&doc2);
    fw_layout_init(&lay);
    assert(fw_load_swrt(&doc, "support/Documents/Welcome.fw", err, sizeof(err)));
    assert(doc.gfx_count == 2);
    assert(doc.gfx[0].type == FW_GFX_ILBM && doc.gfx[0].img_w == 160);
    assert(fw_save_swrt(&doc, "/tmp/fw_test_rt.fw", NULL, err, sizeof(err)));
    assert(fw_load_swrt(&doc2, "/tmp/fw_test_rt.fw", err, sizeof(err)));
    assert(doc2.gfx_count == 2);
    assert(doc2.secs[FW_SEC_BODY].count == doc.secs[FW_SEC_BODY].count);

    /* Export FTXT, ASCII, RTF, PostScript */
    fw_layout_compute(&lay, &doc);
    assert(fw_export_ftxt(&doc, "/tmp/fw_test.ftxt", err, sizeof(err)));
    assert(fw_import_ftxt(&doc2, "/tmp/fw_test.ftxt", err, sizeof(err)));
    assert(fw_export_ascii(&doc, "/tmp/fw_test.txt", 72, err, sizeof(err)));
    assert(fw_export_rtf(&doc, "/tmp/fw_test.rtf", err, sizeof(err)));
    assert(fw_export_ps(&doc, &lay, "/tmp/fw_test.ps", err, sizeof(err)));
    fp = fopen("/tmp/fw_test.ps", "r");
    assert(fp != NULL);
    assert(fgets(hdr, sizeof(hdr), fp) != NULL);
    assert(strncmp(hdr, "%!PS-Adobe-2.0", 14) == 0);
    fclose(fp);

    /* Print Merge */
    assert(fw_load_swrt(&doc, "support/Documents/MailMergeTemplate.fw", err, sizeof(err)));
    assert(fw_print_merge(&doc, "support/Documents/Contacts.csv", "/tmp/fw_test_merge.txt", 0, &recs, err, sizeof(err)));
    assert(recs == 3);

    fw_layout_free(&lay);
    fw_doc_free(&doc);
    fw_doc_free(&doc2);
    printf("PASS: IFF ILBM decode, SWRT round-trip, FTXT/ASCII/RTF/PS exports, Mail Merge\n");
}

static void test_spell_thesaurus_arexx(void)
{
    FwApp app;
    char sug[8][48];
    char syn[8][48];
    char rep[160];
    int sc, tc;

    fw_app_init(&app);
    assert(fw_spell_load_default(&app.dict));
    assert(fw_spell_check_word(&app.dict, "document"));
    assert(!fw_spell_check_word(&app.dict, "documnt"));
    sc = fw_spell_suggest(&app.dict, "documnt", sug, 8);
    assert(sc > 0 && strcmp(sug[0], "document") == 0);
    tc = fw_thesaurus_lookup(&app.dict, "document", syn, 8);
    assert(tc >= 3);

    assert(fw_arexx_exec(&app, "TYPE \"Hello ARexx Amiga\"", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "STYLE BOLD", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "ALIGN CENTER", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "REPLACE \"Amiga\" \"68060\"", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "STATISTICS", rep, sizeof(rep)) == 0);
    assert(strstr(rep, "Words=3") != NULL);
    assert(fw_arexx_exec(&app, "BOGUSCMD", rep, sizeof(rep)) == 100);

    fw_app_free(&app);
    printf("PASS: speller, Damerau-Levenshtein suggestions, thesaurus, ARexx processor\n");
}

static void test_render_dual_toolbar_modes(void)
{
    FwApp app;
    char err[128] = "";
    fw_app_init(&app);
    assert(fw_load_swrt(&app.doc, "support/Documents/Welcome.fw", err, sizeof(err)));
    app.win_w = 800; app.win_h = 600;

    /* Fallback mode (built-in top & left toolbars) */
    app.native_toolbar_active = 0;
    fw_render(&app);
    assert(app.fb != NULL && app.hit_count >= 25);

    /* Native toolbar.library v47 mode (no duplicate inner toolbars) */
    app.native_toolbar_active = 1;
    fw_render(&app);
    assert(app.fb != NULL && app.hit_count >= 15);
    assert(fw_exec_command(&app, FW_CMD_STYLE_BOLD) == 1);
    assert(fw_exec_command(&app, FW_CMD_VIEW_150) == 1);
    assert(app.zoom_pct == 150);

    fw_app_free(&app);
    printf("PASS: WYSIWYG render in fallback & toolbar.library v47 modes\n");
}

static void test_outline_fonts(void)
{
    FwApp app;
    FwDocument doc2;
    FwTextAttr a;
    FwGlyphBitmap gb;
    FwFontInfo fi;
    int id_serif, id_sans, id_otf, id_if;
    int has_aa = 0, i;
    int32_t kv;
    char err[128] = "";
    char rep[160] = "";
    FILE *fp;
    char rtf_buf[2048];
    size_t n;

    fw_app_init(&app);
    id_serif = fw_fonts_open_file("support/Fonts/LiberationSerif.ttf");
    id_sans  = fw_fonts_open_file("support/Fonts/LiberationSans.ttf");
    id_otf   = fw_fonts_open_file("support/Fonts/Loma.otf");
    id_if    = fw_fonts_open_file("support/Fonts/SoftTimes.otag");
    assert(id_serif >= 4 && id_sans >= 4 && id_otf >= 4 && id_if >= 4);

    assert(fw_fonts_get_info(id_serif, &fi) && fi.kind == FW_FONTTYPE_TRUETYPE && fi.num_glyphs > 100);
    assert(fw_fonts_get_info(id_sans, &fi)  && fi.kind == FW_FONTTYPE_TRUETYPE && fi.num_glyphs > 100);
    assert(fw_fonts_get_info(id_otf, &fi)   && fi.kind == FW_FONTTYPE_OPENTYPE && fi.num_glyphs > 50);
    assert(fw_fonts_get_info(id_if, &fi)    && fi.kind == FW_FONTTYPE_INTELLIFONT && fi.num_glyphs >= 95);

    /* Render glyphs & verify anti-aliased intermediate coverage values */
    fw_default_attr(&a);
    a.size_pt = 24;
    a.font_id = (uint8_t)id_serif;
    assert(fw_fonts_render_glyph(&a, 'A', 100, &gb) && gb.alpha && gb.width > 4 && gb.height > 4);
    for (i = 0; i < gb.width * gb.height; i++) {
        if (gb.alpha[i] > 0 && gb.alpha[i] < 255) { has_aa = 1; break; }
    }
    assert(has_aa);

    has_aa = 0;
    a.font_id = (uint8_t)id_otf;
    assert(fw_fonts_render_glyph(&a, 'S', 100, &gb) && gb.alpha && gb.width > 4 && gb.height > 4);
    for (i = 0; i < gb.width * gb.height; i++) {
        if (gb.alpha[i] > 0 && gb.alpha[i] < 255) { has_aa = 1; break; }
    }
    assert(has_aa);

    has_aa = 0;
    a.font_id = (uint8_t)id_if;
    assert(fw_fonts_render_glyph(&a, 'A', 100, &gb) && gb.alpha && gb.width > 4 && gb.height > 4);
    for (i = 0; i < gb.width * gb.height; i++) {
        if (gb.alpha[i] > 0 && gb.alpha[i] < 255) { has_aa = 1; break; }
    }
    assert(has_aa);

    /* Verify Intellifont pair kerning on ('A','V') */
    kv = fw_fonts_kern_dp(&a, 'A', 'V');
    assert(kv < 0);

    /* Load FontShowcase.fw, round-trip SWRT FONT chunk, check RTF fonttbl */
    assert(fw_load_swrt(&app.doc, "support/Documents/FontShowcase.fw", err, sizeof(err)));
    assert(fw_save_swrt(&app.doc, "/tmp/fw_test_fonts.fw", NULL, err, sizeof(err)));
    fw_doc_init(&doc2);
    assert(fw_load_swrt(&doc2, "/tmp/fw_test_fonts.fw", err, sizeof(err)));
    assert(doc2.secs[FW_SEC_BODY].count == app.doc.secs[FW_SEC_BODY].count);
    assert(fw_export_rtf(&app.doc, "/tmp/fw_test_fonts.rtf", err, sizeof(err)));
    fp = fopen("/tmp/fw_test_fonts.rtf", "r");
    assert(fp != NULL);
    n = fread(rtf_buf, 1, sizeof(rtf_buf) - 1, fp);
    rtf_buf[n] = '\0';
    fclose(fp);
    assert(strstr(rtf_buf, "SoftTimes") != NULL);
    assert(strstr(rtf_buf, "Loma") != NULL);
    assert(strstr(rtf_buf, "Liberation Serif") != NULL);
    fw_doc_free(&doc2);

    /* ARexx OPENFONT & FONT */
    assert(fw_arexx_exec(&app, "OPENFONT \"support/Fonts/LiberationSerif.ttf\"", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "FONT \"SoftTimes\"", rep, sizeof(rep)) == 0);
    assert(fw_fonts_is_outline((int)app.doc.cur_attr.font_id));

    /* Render FontShowcase.fw to check no crashes & valid framebuffer */
    app.win_w = 800; app.win_h = 600;
    fw_render(&app);
    assert(app.fb != NULL);

    fw_app_free(&app);
    printf("PASS: outline fonts (TTF/OTF-CFF/Intellifont), AA coverage, kerning, SWRT FONT chunk, RTF, ARexx\n");
}

static void test_scaling_pdf_docx_rtf(void)
{
    FwApp app;
    FwPrefs p1, p2;
    char err[256], rep[256];
    uint8_t *buf;
    size_t sz, i;
    FILE *fp;
    int has_image = 0, has_page = 0, has_eof = 0, has_xref = 0;
    char rtf_buf[32768];
    size_t n;

    fw_app_init(&app);
    assert(fw_load_swrt(&app.doc, "support/Documents/Welcome.fw", err, sizeof(err)));
    fw_layout_compute(&app.layout, &app.doc);
    app.win_w = 800;
    app.win_h = 600;

    /* 1. Zoom bounds, Fit-Width, Fit-Page, DPI & AGA non-square aspect math */
    app.prefs.screen_dpi_x = 96;
    app.prefs.screen_dpi_y = 96;
    app.zoom_pct = 100;
    assert(fw_dp_to_px_x(&app, 720) == 96);
    assert(fw_dp_to_px_y(&app, 720) == 96);
    assert(fw_px_to_dp_x(&app, 96) == 720);
    assert(fw_px_to_dp_y(&app, 96) == 720);

    app.prefs.screen_dpi_x = 72;
    app.prefs.screen_dpi_y = 36; /* AGA non-laced 2:1 aspect */
    assert(fw_dp_to_px_x(&app, 720) == 72);
    assert(fw_dp_to_px_y(&app, 720) == 36);
    assert(fw_px_to_dp_y(&app, 36) == 720);

    app.prefs.screen_dpi_x = 144;
    app.prefs.screen_dpi_y = 144;
    app.fit_mode = FW_FIT_WIDTH;
    fw_app_apply_fit_zoom(&app);
    assert(app.zoom_pct >= 25 && app.zoom_pct <= 400);

    app.prefs.screen_dpi_x = 72;
    app.prefs.screen_dpi_y = 72;
    app.fit_mode = FW_FIT_PAGE;
    fw_app_apply_fit_zoom(&app);
    assert(app.zoom_pct >= 25 && app.zoom_pct <= 400);

    /* Render across zoom modes, DPI, and horizontal scroll panning */
    app.fit_mode = FW_FIT_NONE;
    app.zoom_pct = 50;  fw_render(&app); assert(app.fb != NULL);
    app.zoom_pct = 150; app.scroll_x = 120; fw_render(&app); assert(app.fb != NULL);
    app.zoom_pct = 200; fw_render(&app); assert(app.fb != NULL);
    app.prefs.screen_dpi_x = 96; app.prefs.screen_dpi_y = 96;
    app.fit_mode = FW_FIT_WIDTH; fw_render(&app); assert(app.fb != NULL);
    app.zoom_pct = 25; app.fit_mode = FW_FIT_NONE; fw_render(&app); assert(app.fb != NULL);
    app.zoom_pct = 400; fw_render(&app); assert(app.fb != NULL);
    app.prefs.screen_dpi_x = 72; app.prefs.screen_dpi_y = 72;
    app.zoom_pct = 100; app.scroll_x = 0;

    /* Prefs persistence for screen_dpi_x/y */
    memset(&p1, 0, sizeof(p1));
    p1.screen_dpi_x = 120;
    p1.screen_dpi_y = 96;
    assert(fw_save_prefs(&p1, "/tmp/fw_test_dpi.prefs"));
    memset(&p2, 0, sizeof(p2));
    assert(fw_load_prefs(&p2, "/tmp/fw_test_dpi.prefs"));
    assert(p2.screen_dpi_x == 120 && p2.screen_dpi_y == 96);

    /* 2. PDF 1.4 export on Welcome.fw & FontShowcase.fw */
    assert(fw_export_pdf(&app.doc, &app.layout, "/tmp/fw_test_welcome.pdf", err, sizeof(err)));
    fp = fopen("/tmp/fw_test_welcome.pdf", "rb");
    assert(fp != NULL);
    fseek(fp, 0, SEEK_END);
    sz = (size_t)ftell(fp);
    fseek(fp, 0, SEEK_SET);
    assert(sz > 1000);
    buf = (uint8_t *)malloc(sz + 1);
    assert(buf != NULL);
    assert(fread(buf, 1, sz, fp) == sz);
    buf[sz] = '\0';
    fclose(fp);
    assert(memcmp(buf, "%PDF-1.4", 8) == 0);
    for (i = 0; i < sz; i++) {
        if (i + 15 <= sz && memcmp(buf + i, "/Subtype /Image", 15) == 0) has_image = 1;
        if (i + 12 <= sz && memcmp(buf + i, "/Type /Page", 11) == 0 && buf[i + 11] != 's') has_page = 1;
        if (i + 4 <= sz && memcmp(buf + i, "xref", 4) == 0) has_xref = 1;
        if (i + 5 <= sz && memcmp(buf + i, "%%EOF", 5) == 0) has_eof = 1;
    }
    assert(has_image && has_page && has_xref && has_eof);
    free(buf);

    /* 3. DOCX export & auto-save */
    assert(fw_export_docx(&app.doc, "/tmp/fw_test_welcome.docx", err, sizeof(err)));
    assert(fw_save_document_auto(&app.doc, &app.layout, "/tmp/fw_test_auto.docx", &app.prefs, err, sizeof(err)));
    assert(strcmp(app.doc.filename, "/tmp/fw_test_auto.docx") == 0);
    assert(app.doc.modified == 0);
    fp = fopen("/tmp/fw_test_auto.docx", "rb");
    assert(fp != NULL);
    assert(fgetc(fp) == 'P' && fgetc(fp) == 'K' && fgetc(fp) == 3 && fgetc(fp) == 4);
    fclose(fp);

    /* 4. Enhanced RTF export & auto-save */
    assert(fw_export_rtf(&app.doc, "/tmp/fw_test_enhanced.rtf", err, sizeof(err)));
    assert(fw_save_document_auto(&app.doc, &app.layout, "/tmp/fw_test_auto.rtf", &app.prefs, err, sizeof(err)));
    assert(strcmp(app.doc.filename, "/tmp/fw_test_auto.rtf") == 0);
    fp = fopen("/tmp/fw_test_enhanced.rtf", "r");
    assert(fp != NULL);
    n = fread(rtf_buf, 1, sizeof(rtf_buf) - 1, fp);
    rtf_buf[n] = '\0';
    fclose(fp);
    assert(strstr(rtf_buf, "{\\rtf1") != NULL);
    assert(strstr(rtf_buf, "{\\fonttbl") != NULL);
    assert(strstr(rtf_buf, "{\\colortbl") != NULL);
    assert(strstr(rtf_buf, "{\\header") != NULL);
    assert(strstr(rtf_buf, "\\paperw") != NULL);
    assert(strstr(rtf_buf, "\\cf") != NULL);
    assert(strstr(rtf_buf, "\\ul") != NULL);

    /* 5. FontShowcase.fw PDF */
    assert(fw_load_swrt(&app.doc, "support/Documents/FontShowcase.fw", err, sizeof(err)));
    fw_layout_compute(&app.layout, &app.doc);
    assert(fw_export_pdf(&app.doc, &app.layout, "/tmp/fw_test_fonts.pdf", err, sizeof(err)));

    /* 6. ARexx commands */
    assert(fw_arexx_exec(&app, "VIEW FITWIDTH", rep, sizeof(rep)) == 0);
    assert(app.fit_mode == FW_FIT_WIDTH);
    assert(fw_arexx_exec(&app, "VIEW 150", rep, sizeof(rep)) == 0);
    assert(app.fit_mode == FW_FIT_NONE && app.zoom_pct == 150);
    assert(fw_arexx_exec(&app, "DPI 96", rep, sizeof(rep)) == 0);
    assert(app.prefs.screen_dpi_x == 96 && app.prefs.screen_dpi_y == 96);
    assert(fw_arexx_exec(&app, "EXPORTPDF \"/tmp/fw_test_arexx.pdf\"", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "SAVEDOCX \"/tmp/fw_test_arexx.docx\"", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "SAVERTF \"/tmp/fw_test_arexx.rtf\"", rep, sizeof(rep)) == 0);

    fw_app_free(&app);
    printf("PASS: scaling (25-400%%, Fit, DPI, AGA, HScroll), PDF 1.4, DOCX OOXML, enhanced RTF, ARexx\n");
}

static void test_top_toolbars_and_toggles(void)
{
    FwApp app;
    FwPrefs p1, p2;
    char rep[128];
    int base_h;

    fw_app_init(&app);
    app.win_w = 800;
    app.win_h = 600;
    app.native_toolbar_active = 0;

    /* Default: all 3 top toolbars visible, vertical ruler only (no side toolbar!) */
    assert(app.prefs.show_tb_action == 1);
    assert(app.prefs.show_tb_format == 1);
    assert(app.prefs.show_tb_draw == 1);
    fw_render(&app);
    assert(app.canvas_x == 20);
    assert(app.canvas_y == 28 + 26 + 28 + 20);
    base_h = app.canvas_h;

    /* Hide Action Toolbar (-28 px) */
    fw_exec_command(&app, FW_CMD_TOGGLE_TB_ACTION);
    assert(app.prefs.show_tb_action == 0);
    fw_render(&app);
    assert(app.canvas_y == 26 + 28 + 20);
    assert(app.canvas_h == base_h + 28);

    /* Hide Format Toolbar (-26 px) */
    fw_exec_command(&app, FW_CMD_TOGGLE_TB_FORMAT);
    assert(app.prefs.show_tb_format == 0);
    fw_render(&app);
    assert(app.canvas_y == 28 + 20);
    assert(app.canvas_h == base_h + 28 + 26);

    /* Hide Drawing Toolbar (-28 px) */
    fw_exec_command(&app, FW_CMD_TOGGLE_TB_DRAW);
    assert(app.prefs.show_tb_draw == 0);
    fw_render(&app);
    assert(app.canvas_y == 20);
    assert(app.canvas_h == base_h + 28 + 26 + 28);

    /* Show All & Hide All */
    fw_exec_command(&app, FW_CMD_TB_SHOW_ALL);
    fw_render(&app);
    assert(app.canvas_y == 102);
    assert(app.canvas_h == base_h);

    fw_exec_command(&app, FW_CMD_TB_HIDE_ALL);
    fw_render(&app);
    assert(app.canvas_y == 20);

    /* ARexx TOOLBAR commands */
    assert(fw_arexx_exec(&app, "TOOLBAR ALL ON", rep, sizeof(rep)) == 0);
    assert(app.prefs.show_tb_action && app.prefs.show_tb_format && app.prefs.show_tb_draw);
    assert(fw_arexx_exec(&app, "TOOLBAR DRAW OFF", rep, sizeof(rep)) == 0);
    assert(app.prefs.show_tb_draw == 0 && app.prefs.show_tb_action == 1 && app.prefs.show_tb_format == 1);
    assert(fw_arexx_exec(&app, "TOOLBAR FORMAT OFF", rep, sizeof(rep)) == 0);
    assert(app.prefs.show_tb_format == 0 && app.prefs.show_tb_action == 1);
    assert(fw_arexx_exec(&app, "TOOLBAR ALL ON", rep, sizeof(rep)) == 0);
    assert(app.prefs.show_tb_action && app.prefs.show_tb_format && app.prefs.show_tb_draw);

    /* Tabbed Toolbars mode (1 row per tab) */
    fw_exec_command(&app, FW_CMD_TOGGLE_TB_TABBED);
    assert(app.prefs.tabbed_toolbars == 1);
    app.active_tb_tab = FW_TBTAB_ACTION;
    fw_render(&app);
    assert(app.canvas_y == 20 + 28 + 20); /* 68 */

    fw_exec_command(&app, FW_CMD_TB_TAB_FORMAT);
    assert(app.active_tb_tab == FW_TBTAB_FORMAT);
    fw_render(&app);
    assert(app.canvas_y == 20 + 26 + 20); /* 66 */

    fw_exec_command(&app, FW_CMD_TB_TAB_DRAW);
    assert(app.active_tb_tab == FW_TBTAB_DRAW);
    fw_render(&app);
    assert(app.canvas_y == 20 + 28 + 20); /* 68 */

    /* Hiding active tab falls back cleanly to first visible tab */
    fw_exec_command(&app, FW_CMD_TB_TAB_ACTION);
    fw_exec_command(&app, FW_CMD_TOGGLE_TB_ACTION);
    assert(app.prefs.show_tb_action == 0);
    fw_render(&app);
    assert(app.canvas_y == 20 + 26 + 20); /* Format tab fallback = 66 */

    /* Hiding all 3 in tabbed mode hides the tab bar too */
    fw_exec_command(&app, FW_CMD_TB_HIDE_ALL);
    fw_render(&app);
    assert(app.canvas_y == 20);

    /* ARexx TOOLBAR TABBED & TAB commands */
    assert(fw_arexx_exec(&app, "TOOLBAR ALL ON", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "TOOLBAR TABBED ON", rep, sizeof(rep)) == 0);
    assert(app.prefs.tabbed_toolbars == 1);
    assert(fw_arexx_exec(&app, "TOOLBAR TAB DRAW", rep, sizeof(rep)) == 0);
    assert(app.active_tb_tab == FW_TBTAB_DRAW);
    assert(fw_arexx_exec(&app, "TOOLBAR TABBED OFF", rep, sizeof(rep)) == 0);
    assert(app.prefs.tabbed_toolbars == 0);

    /* Prefs persistence round-trip for SHOW_TB_* & TABBED_TOOLBARS */
    memset(&p1, 0, sizeof(p1));
    p1.show_tb_action  = 1;
    p1.show_tb_format  = 0;
    p1.show_tb_draw    = 1;
    p1.tabbed_toolbars = 1;
    assert(fw_save_prefs(&p1, "/tmp/aiwiter_test_tb.prefs"));
    memset(&p2, 0, sizeof(p2));
    assert(fw_load_prefs(&p2, "/tmp/aiwiter_test_tb.prefs"));
    assert(p2.show_tb_action == 1 && p2.show_tb_format == 0 && p2.show_tb_draw == 1 && p2.tabbed_toolbars == 1);

    fw_app_free(&app);
    printf("PASS: 3 stacked top toolbars, tabbed mode (1 row/tab), hide/show, prefs, ARexx\n");
}

static int count_fb_color_in_canvas(const FwApp *app, uint32_t col)
{
    int y, x, cnt = 0;
    for (y = app->canvas_y; y < app->canvas_y + app->canvas_h && y < app->win_h; y++) {
        for (x = app->canvas_x; x < app->canvas_x + app->canvas_w && x < app->win_w; x++) {
            if (app->fb[(size_t)y * (size_t)app->win_w + (size_t)x] == col) cnt++;
        }
    }
    return cnt;
}

static void test_uk_inline_speller(void)
{
    FwApp app;
    FwPrefs p1, p2;
    char sug[8][48];
    char rep[160];
    char err[128] = "";
    int sc, errs, red_live, red_man, red_chk, red_clr;

    fw_app_init(&app);
    assert(fw_spell_load_default(&app.dict));
    assert(app.dict.word_count > 10000);

    /* Valid UK English words must pass */
    assert(fw_spell_check_word(&app.dict, "colour"));
    assert(fw_spell_check_word(&app.dict, "colours"));
    assert(fw_spell_check_word(&app.dict, "centre"));
    assert(fw_spell_check_word(&app.dict, "grey"));
    assert(fw_spell_check_word(&app.dict, "favourite"));
    assert(fw_spell_check_word(&app.dict, "organisation"));
    assert(fw_spell_check_word(&app.dict, "travelling"));
    assert(fw_spell_check_word(&app.dict, "theatre"));
    assert(fw_spell_check_word(&app.dict, "programme"));
    assert(fw_spell_check_word(&app.dict, "whilst"));

    /* US-only spellings & typos must fail */
    assert(!fw_spell_check_word(&app.dict, "color"));
    assert(!fw_spell_check_word(&app.dict, "center"));
    assert(!fw_spell_check_word(&app.dict, "gray"));
    assert(!fw_spell_check_word(&app.dict, "favorite"));
    assert(!fw_spell_check_word(&app.dict, "organize"));
    assert(!fw_spell_check_word(&app.dict, "dialog"));
    assert(!fw_spell_check_word(&app.dict, "catalog"));
    assert(!fw_spell_check_word(&app.dict, "defense"));
    assert(!fw_spell_check_word(&app.dict, "traveling"));
    assert(!fw_spell_check_word(&app.dict, "canceled"));
    assert(!fw_spell_check_word(&app.dict, "recieve"));
    assert(!fw_spell_check_word(&app.dict, "speling"));
    assert(!fw_spell_check_word(&app.dict, "mistke"));

    /* Suggestions return UK spelling and best typo ranking */
    sc = fw_spell_suggest(&app.dict, "color", sug, 8);
    assert(sc > 0 && strcmp(sug[0], "colour") == 0);
    sc = fw_spell_suggest(&app.dict, "center", sug, 8);
    assert(sc > 0 && strcmp(sug[0], "centre") == 0);
    sc = fw_spell_suggest(&app.dict, "gray", sug, 8);
    assert(sc > 0 && strcmp(sug[0], "grey") == 0);
    sc = fw_spell_suggest(&app.dict, "teh", sug, 8);
    assert(sc > 0 && strcmp(sug[0], "the") == 0);

    /* Welcome.fw should have 0 issues */
    assert(fw_load_swrt(&app.doc, "support/Documents/Welcome.fw", err, sizeof(err)));
    fw_layout_compute(&app.layout, &app.doc);
    errs = fw_spell_count_errors(&app.dict, &app.doc);
    assert(errs == 0);

    /* UKSpellDemo.fw should flag exactly the 9 typos & US-only spellings */
    assert(fw_load_swrt(&app.doc, "support/Documents/UKSpellDemo.fw", err, sizeof(err)));
    fw_layout_compute(&app.layout, &app.doc);
    errs = fw_spell_count_errors(&app.dict, &app.doc);
    assert(errs == 9);

    app.win_w = 800; app.win_h = 600;
    app.native_toolbar_active = 0;

    /* Live mode (default ON): red squiggle pixels present */
    assert(app.prefs.live_spell == 1);
    fw_render(&app);
    red_live = count_fb_color_in_canvas(&app, 0xFFD81818U);
    assert(red_live > 50);

    /* Manual mode before check: zero red squiggle pixels */
    fw_exec_command(&app, FW_CMD_TOGGLE_LIVE_SPELL);
    assert(app.prefs.live_spell == 0 && app.spell_marks_active == 0);
    fw_render(&app);
    red_man = count_fb_color_in_canvas(&app, 0xFFD81818U);
    assert(red_man == 0);

    /* Manual mode after FW_CMD_SPELL_CHECK_NOW: red squiggle pixels appear */
    fw_exec_command(&app, FW_CMD_SPELL_CHECK_NOW);
    assert(app.spell_marks_active == 1);
    fw_render(&app);
    red_chk = count_fb_color_in_canvas(&app, 0xFFD81818U);
    assert(red_chk == red_live);

    /* Clear spell marks removes red squiggle pixels */
    fw_exec_command(&app, FW_CMD_SPELL_CLEAR_MARKS);
    assert(app.spell_marks_active == 0);
    fw_render(&app);
    red_clr = count_fb_color_in_canvas(&app, 0xFFD81818U);
    assert(red_clr == 0);

    /* ARexx LIVESPELL / CHECKINLINE / CLEARSPELL */
    assert(fw_arexx_exec(&app, "LIVESPELL ON", rep, sizeof(rep)) == 0 && app.prefs.live_spell == 1);
    assert(fw_arexx_exec(&app, "LIVESPELL OFF", rep, sizeof(rep)) == 0 && app.prefs.live_spell == 0);
    assert(fw_arexx_exec(&app, "LIVESPELL TOGGLE", rep, sizeof(rep)) == 0 && app.prefs.live_spell == 1);
    assert(fw_arexx_exec(&app, "CHECKINLINE", rep, sizeof(rep)) == 5 && strstr(rep, "ISSUES 9") != NULL);
    assert(fw_arexx_exec(&app, "CLEARSPELL", rep, sizeof(rep)) == 0 && app.spell_marks_active == 0);

    /* Prefs persistence round-trip for LIVE_SPELL */
    memset(&p1, 0, sizeof(p1));
    p1.live_spell = 0;
    assert(fw_save_prefs(&p1, "/tmp/aiwiter_test_spell.prefs"));
    memset(&p2, 0, sizeof(p2));
    p2.live_spell = 1;
    assert(fw_load_prefs(&p2, "/tmp/aiwiter_test_spell.prefs"));
    assert(p2.live_spell == 0);
    p1.live_spell = 1;
    assert(fw_save_prefs(&p1, "/tmp/aiwiter_test_spell.prefs"));
    assert(fw_load_prefs(&p2, "/tmp/aiwiter_test_spell.prefs"));
    assert(p2.live_spell == 1);

    printf("PASS: UK English dictionary (%d words), red squiggles, live/manual toggle, prefs, ARexx\n",
           app.dict.word_count);
    fw_app_free(&app);
}

static void test_workbench_intuition_fonts(void)
{
    FwApp app;
    FwDocument doc2;
    FwFontInfo fi;
    FwTextAttr a;
    FwGlyphBitmap gb;
    int id_topaz, id_helv, id_times;
    int has_exact = 0, has_aa = 0, i;
    int32_t w_i, w_W, wt_i, wt_W;
    char err[128] = "";
    char rep[160] = "";

    fw_app_init(&app);
    id_topaz = fw_fonts_open_file("support/Fonts/WBTopaz.font");
    id_helv  = fw_fonts_open_file("support/Fonts/WBHelvetica.font");
    id_times = fw_fonts_open_file("support/Fonts/WBTimes.font");
    assert(id_topaz >= 4 && id_helv >= 4 && id_times >= 4);

    assert(fw_fonts_get_info(id_topaz, &fi) && fi.kind == FW_FONTTYPE_AMIGAFONT &&
           strcmp(fw_fonts_kind_tag(fi.kind), "WB") == 0 && fi.is_fixed == 1 && fi.num_glyphs >= 95);
    assert(fw_fonts_get_info(id_helv, &fi) && fi.kind == FW_FONTTYPE_AMIGAFONT &&
           strcmp(fw_fonts_kind_tag(fi.kind), "WB") == 0 && fi.is_fixed == 0 && fi.num_glyphs >= 95);
    assert(fw_fonts_get_info(id_times, &fi) && fi.kind == FW_FONTTYPE_AMIGAFONT &&
           strcmp(fw_fonts_kind_tag(fi.kind), "WB") == 0 && fi.is_fixed == 0 && fi.num_glyphs >= 95);

    /* Proportional vs fixed-pitch metrics */
    fw_default_attr(&a);
    a.font_id = (uint8_t)id_helv;
    a.size_pt = 13;
    w_i = fw_fonts_measure_char_dp(&a, 'i');
    w_W = fw_fonts_measure_char_dp(&a, 'W');
    assert(w_i > 0 && w_W > w_i);

    a.font_id = (uint8_t)id_topaz;
    a.size_pt = 11;
    wt_i = fw_fonts_measure_char_dp(&a, 'i');
    wt_W = fw_fonts_measure_char_dp(&a, 'W');
    assert(wt_i > 0 && wt_i == wt_W);

    /* Exact 1:1 strike rendering produces crisp 0/255 pixels */
    a.font_id = (uint8_t)id_helv;
    a.size_pt = 13;
    a.style_flags = 0;
    assert(fw_fonts_render_glyph(&a, 'A', 100, &gb) && gb.alpha && gb.width > 2 && gb.height == 13);
    for (i = 0; i < gb.width * gb.height; i++) {
        if (gb.alpha[i] == 255) has_exact = 1;
        assert(gb.alpha[i] == 0 || gb.alpha[i] == 255);
    }
    assert(has_exact);

    /* Scaled / styled rendering produces 4x4 anti-aliased intermediate coverage */
    a.size_pt = 21;
    a.style_flags = FW_STYLE_BOLD | FW_STYLE_ITALIC;
    assert(fw_fonts_render_glyph(&a, 'S', 100, &gb) && gb.alpha && gb.width > 4 && gb.height == 21);
    for (i = 0; i < gb.width * gb.height; i++) {
        if (gb.alpha[i] > 0 && gb.alpha[i] < 255) { has_aa = 1; break; }
    }
    assert(has_aa);

    /* Open via portable Amiga name API */
    assert(fw_fonts_open_amiga("WBHelvetica", 13) == id_helv);
    assert(fw_fonts_open_amiga("WBTimes.font", 15) == id_times);

    /* ARexx WBFONT & OPENFONT .font */
    assert(fw_arexx_exec(&app, "WBFONT WBHelvetica 13", rep, sizeof(rep)) == 0 && strstr(rep, "WBHelvetica") != NULL);
    assert(app.doc.cur_attr.font_id == (uint8_t)id_helv && app.doc.cur_attr.size_pt == 13);
    assert(fw_arexx_exec(&app, "OPENFONT support/Fonts/WBTimes.font", rep, sizeof(rep)) == 0 && strstr(rep, "WBTimes") != NULL);

    /* SWRT round-trip + PDF/DOCX/RTF export using Workbench fonts */
    fw_doc_insert_text(&app.doc, "Hello Amiga Workbench Font");
    fw_layout_compute(&app.layout, &app.doc);
    assert(fw_save_swrt(&app.doc, "/tmp/aiwiter_wb_test.fw", &app.prefs, err, sizeof(err)));
    fw_doc_init(&doc2);
    assert(fw_load_swrt(&doc2, "/tmp/aiwiter_wb_test.fw", err, sizeof(err)));
    assert(fw_export_pdf(&doc2, &app.layout, "/tmp/aiwiter_wb_test.pdf", err, sizeof(err)));
    assert(fw_export_docx(&doc2, "/tmp/aiwiter_wb_test.docx", err, sizeof(err)));
    assert(fw_export_rtf(&doc2, "/tmp/aiwiter_wb_test.rtf", err, sizeof(err)));

    /* Load FontShowcase.fw containing [WB] fonts alongside [TTF]/[OTF]/[IF]/[BMP] */
    assert(fw_load_swrt(&app.doc, "support/Documents/FontShowcase.fw", err, sizeof(err)));
    fw_layout_compute(&app.layout, &app.doc);
    assert(app.layout.page_count == 1);

    fw_doc_free(&doc2);
    fw_app_free(&app);
    printf("PASS: Amiga Intuition/Workbench fonts (.font/Hunk), 1:1 & 4x4 AA, SWRT, PDF/DOCX/RTF, ARexx\n");
}

static int doc_contains_text(const FwDocument *doc, const char *needle)
{
    int p;
    const FwSection *sec = &doc->secs[FW_SEC_BODY];
    for (p = 0; p < sec->count; p++) {
        if (sec->paras[p].text && strstr(sec->paras[p].text, needle)) return 1;
    }
    return 0;
}

static int doc_count_table_rows(const FwDocument *doc)
{
    int p, cnt = 0;
    const FwSection *sec = &doc->secs[FW_SEC_BODY];
    for (p = 0; p < sec->count; p++) {
        if (sec->paras[p].fmt.table_flags & FW_TBL_ROW) cnt++;
    }
    return cnt;
}

static void test_wide_format_load_save(void)
{
    FwDocument doc, loaded;
    FwLayout lay;
    FwPrefs prefs;
    FwTextAttr a;
    char err[128] = "";
    FILE *fp;

    fw_doc_init(&doc);
    fw_layout_init(&lay);
    fw_default_prefs(&prefs);

    /* Build a rich document with heading, styled body, and a 3-row table */
    fw_default_attr(&a);
    a.font_id = FW_FONT_SOFTSANS; a.size_pt = 16; a.style_flags = FW_STYLE_BOLD; a.color_idx = FW_COL_BLUE;
    fw_doc_apply_attr_to_sel(&doc, &a, FW_AMASK_ALL);
    fw_doc_insert_text(&doc, "Wide Format Test");
    fw_doc_split_para(&doc);
    fw_default_attr(&a);
    a.style_flags = FW_STYLE_BOLD | FW_STYLE_ITALIC;
    fw_doc_apply_attr_to_sel(&doc, &a, FW_AMASK_ALL);
    fw_doc_insert_text(&doc, "Formatted");
    fw_default_attr(&a);
    fw_doc_apply_attr_to_sel(&doc, &a, FW_AMASK_ALL);
    fw_doc_insert_text(&doc, " paragraph with accents.");
    fw_doc_split_para(&doc);
    {
        FwParagraph *p;
        int i;
        static const char *const tr[3] = { "Item\tCount", "Apples\t12", "Oranges\t24" };
        static const uint8_t tf[3] = { FW_TBL_ROW | FW_TBL_HEADER, FW_TBL_ROW, FW_TBL_ROW | FW_TBL_ALT | FW_TBL_LAST };
        for (i = 0; i < 3; i++) {
            p = &doc.secs[FW_SEC_BODY].paras[doc.cur_para];
            p->fmt.table_flags = tf[i];
            p->fmt.tab_count = 1;
            p->fmt.tabs[0].pos_dp = 1800;
            p->fmt.tabs[0].align = FW_TAB_RIGHT;
            fw_doc_insert_text(&doc, tr[i]);
            if (i < 2) fw_doc_split_para(&doc);
        }
    }
    fw_layout_compute(&lay, &doc);

    /* Save via fw_save_document_auto across all supported formats */
    assert(fw_save_document_auto(&doc, &lay, "/tmp/aiw_wide.rtf", &prefs, err, sizeof(err)));
    assert(fw_save_document_auto(&doc, &lay, "/tmp/aiw_wide.docx", &prefs, err, sizeof(err)));
    assert(fw_save_document_auto(&doc, &lay, "/tmp/aiw_wide.odt", &prefs, err, sizeof(err)));
    assert(fw_save_document_auto(&doc, &lay, "/tmp/aiw_wide.html", &prefs, err, sizeof(err)));
    assert(fw_save_document_auto(&doc, &lay, "/tmp/aiw_wide.md", &prefs, err, sizeof(err)));
    assert(fw_save_document_auto(&doc, &lay, "/tmp/aiw_wide.guide", &prefs, err, sizeof(err)));
    assert(fw_save_document_auto(&doc, &lay, "/tmp/aiw_wide.csv", &prefs, err, sizeof(err)));
    assert(fw_save_document_auto(&doc, &lay, "/tmp/aiw_wide.pdf", &prefs, err, sizeof(err)));

    /* Reload each format via fw_load_document_auto and verify content + tables */
    fw_doc_init(&loaded);
    assert(fw_load_document_auto(&loaded, "/tmp/aiw_wide.rtf", err, sizeof(err)));
    assert(doc_contains_text(&loaded, "Wide Format Test"));
    assert(doc_contains_text(&loaded, "Formatted"));
    assert(doc_count_table_rows(&loaded) >= 3);
    fw_doc_free(&loaded);

    fw_doc_init(&loaded);
    assert(fw_load_document_auto(&loaded, "/tmp/aiw_wide.docx", err, sizeof(err)));
    assert(doc_contains_text(&loaded, "Wide Format Test"));
    assert(doc_count_table_rows(&loaded) >= 3);
    fw_doc_free(&loaded);

    fw_doc_init(&loaded);
    assert(fw_load_document_auto(&loaded, "/tmp/aiw_wide.odt", err, sizeof(err)));
    assert(doc_contains_text(&loaded, "Wide Format Test"));
    assert(doc_count_table_rows(&loaded) >= 3);
    fw_doc_free(&loaded);

    fw_doc_init(&loaded);
    assert(fw_load_document_auto(&loaded, "/tmp/aiw_wide.html", err, sizeof(err)));
    assert(doc_contains_text(&loaded, "Wide Format Test"));
    assert(doc_count_table_rows(&loaded) >= 3);
    fw_doc_free(&loaded);

    fw_doc_init(&loaded);
    assert(fw_load_document_auto(&loaded, "/tmp/aiw_wide.md", err, sizeof(err)));
    assert(doc_contains_text(&loaded, "Wide Format Test"));
    assert(doc_count_table_rows(&loaded) >= 3);
    fw_doc_free(&loaded);

    fw_doc_init(&loaded);
    assert(fw_load_document_auto(&loaded, "/tmp/aiw_wide.guide", err, sizeof(err)));
    assert(doc_contains_text(&loaded, "Wide Format Test"));
    fw_doc_free(&loaded);

    fw_doc_init(&loaded);
    assert(fw_load_document_auto(&loaded, "/tmp/aiw_wide.csv", err, sizeof(err)));
    assert(doc_contains_text(&loaded, "Apples"));
    assert(doc_count_table_rows(&loaded) == 3);
    fw_doc_free(&loaded);

    /* FTXT with ANSI SGR bold/italic/color sequences */
    fp = fopen("/tmp/aiw_wide_ansi.ftxt", "wb");
    assert(fp != NULL);
    {
        static const char msg[] = "\x1B[1mBoldWord\x1B[0m \x1B[3;31mRedItal\x1B[0m";
        uint32_t mlen = (uint32_t)strlen(msg);
        uint32_t pad = mlen & 1U;
        uint32_t fsz = 4 + 8 + mlen + pad;
        uint8_t hdr[20];
        memcpy(hdr, "FORM", 4);
        hdr[4] = (uint8_t)(fsz >> 24); hdr[5] = (uint8_t)(fsz >> 16);
        hdr[6] = (uint8_t)(fsz >> 8);  hdr[7] = (uint8_t)fsz;
        memcpy(hdr + 8, "FTXTCHRS", 8);
        hdr[16] = (uint8_t)(mlen >> 24); hdr[17] = (uint8_t)(mlen >> 16);
        hdr[18] = (uint8_t)(mlen >> 8);  hdr[19] = (uint8_t)mlen;
        fwrite(hdr, 1, 20, fp);
        fwrite(msg, 1, mlen, fp);
        if (pad) fputc(0, fp);
        fclose(fp);
    }
    fw_doc_init(&loaded);
    assert(fw_load_document_auto(&loaded, "/tmp/aiw_wide_ansi.ftxt", err, sizeof(err)));
    assert(doc_contains_text(&loaded, "BoldWord"));
    assert(doc_contains_text(&loaded, "RedItal"));
    {
        FwParagraph *p = &loaded.secs[FW_SEC_BODY].paras[0];
        assert(loaded.attrs.items[p->attr_ids[0]].style_flags & FW_STYLE_BOLD);
    }
    fw_doc_free(&loaded);

    /* Test magic-first detection on extensionless DOCX copy */
    {
        FILE *in = fopen("/tmp/aiw_wide.docx", "rb");
        FILE *out = fopen("/tmp/aiw_wide_nomagic_ext", "wb");
        uint8_t buf[512];
        size_t nr;
        assert(in && out);
        while ((nr = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, nr, out);
        fclose(in); fclose(out);
    }
    fw_doc_init(&loaded);
    assert(fw_load_document_auto(&loaded, "/tmp/aiw_wide_nomagic_ext", err, sizeof(err)));
    assert(doc_contains_text(&loaded, "Wide Format Test"));
    fw_doc_free(&loaded);

    fw_layout_free(&lay);
    fw_doc_free(&doc);
    printf("PASS: Wide format load/save (RTF/DOCX/ODT/HTML5/MD/Guide/FTXT-ANSI/CSV/PDF + magic)\n");
}

static void test_full_clipboard(void)
{
    FwApp app;
    FwTextAttr a;
    char buf[256] = "";
    char rep[160] = "";
    char err[128] = "";
    uint8_t *raw = NULL;
    size_t rlen = 0;

    fw_app_init(&app);
    fw_clip_clear(&app);

    /* Rich text Copy / Paste across fw_doc_clear() */
    fw_default_attr(&a);
    a.style_flags = FW_STYLE_BOLD | FW_STYLE_ITALIC;
    a.color_idx = FW_COL_RED;
    fw_doc_apply_attr_to_sel(&app.doc, &a, FW_AMASK_ALL);
    fw_doc_insert_text(&app.doc, "RichClip");
    fw_doc_select_all(&app.doc);
    assert(fw_clip_copy(&app));

    fw_doc_clear(&app.doc);
    assert(fw_clip_paste(&app, 0));
    assert(doc_contains_text(&app.doc, "RichClip"));
    {
        FwParagraph *p = &app.doc.secs[FW_SEC_BODY].paras[0];
        assert(app.doc.attrs.items[p->attr_ids[0]].style_flags & FW_STYLE_BOLD);
        assert(app.doc.attrs.items[p->attr_ids[0]].color_idx == FW_COL_RED);
    }

    /* Paste Plain strips formatting */
    fw_doc_clear(&app.doc);
    fw_default_attr(&a);
    fw_doc_apply_attr_to_sel(&app.doc, &a, FW_AMASK_ALL);
    assert(fw_clip_paste(&app, 1));
    assert(doc_contains_text(&app.doc, "RichClip"));
    {
        FwParagraph *p = &app.doc.secs[FW_SEC_BODY].paras[0];
        assert((app.doc.attrs.items[p->attr_ids[0]].style_flags & FW_STYLE_BOLD) == 0);
    }

    /* Multi-unit isolation (unit 0 vs unit 1) */
    app.prefs.clip_unit = 1;
    assert(fw_clip_set_text(&app, "UnitOneText"));
    assert(fw_clip_get_text(&app, buf, sizeof(buf)));
    assert(strcmp(buf, "UnitOneText") == 0);
    app.prefs.clip_unit = 0;
    assert(fw_clip_get_text(&app, buf, sizeof(buf)));
    assert(strstr(buf, "RichClip") != NULL);

    /* Export/Import clipboard file & ARexx commands */
    assert(fw_clip_export_file(&app, "/tmp/aiw_clip_u0.iff", err, sizeof(err)));
    app.prefs.clip_unit = 2;
    assert(fw_clip_import_file(&app, "/tmp/aiw_clip_u0.iff", err, sizeof(err)));
    assert(fw_clip_get_text(&app, buf, sizeof(buf)));
    assert(strstr(buf, "RichClip") != NULL);

    /* External FORM FTXT injection */
    {
        static const uint8_t ext_ftxt[] = {
            'F','O','R','M', 0,0,0,22,
            'F','T','X','T','C','H','R','S', 0,0,0,10,
            'E','x','t','e','r','n','F','T','X','T'
        };
        assert(fw_plat_clip_write(3, ext_ftxt, sizeof(ext_ftxt)));
        app.prefs.clip_unit = 3;
        fw_doc_clear(&app.doc);
        assert(fw_clip_paste(&app, 0));
        assert(doc_contains_text(&app.doc, "ExternFTXT"));
    }

    /* Graphic FORM ILBM Copy / Cut / Paste */
    app.prefs.clip_unit = 0;
    fw_doc_clear(&app.doc);
    assert(fw_import_graphic_file(&app, "support/ClipArt/AmigaCheck.iff", err, sizeof(err)));
    assert(app.doc.gfx_count == 1);
    app.doc.selected_gfx = 0;
    assert(fw_clip_copy(&app));
    assert(fw_plat_clip_read(0, &raw, &rlen) && rlen > 12 && memcmp(raw + 8, "ILBM", 4) == 0);
    free(raw); raw = NULL;
    assert(fw_clip_cut(&app));
    assert(app.doc.gfx_count == 0);
    assert(fw_clip_paste(&app, 0));
    assert(app.doc.gfx_count == 1);

    /* ARexx clipboard commands */
    assert(fw_arexx_exec(&app, "CLIPUNIT 4", rep, sizeof(rep)) == 0 && app.prefs.clip_unit == 4);
    assert(fw_arexx_exec(&app, "CLIPCOPYTEXT HelloARexxClip", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "CLIPGETTEXT", rep, sizeof(rep)) == 0 && strcmp(rep, "HelloARexxClip") == 0);
    fw_doc_clear(&app.doc);
    assert(fw_arexx_exec(&app, "PASTEPLAIN", rep, sizeof(rep)) == 0);
    assert(doc_contains_text(&app.doc, "HelloARexxClip"));
    assert(fw_arexx_exec(&app, "CLIPCLEAR", rep, sizeof(rep)) == 0);

    fw_app_free(&app);
    printf("PASS: Full IFF clipboard (rich FTXT+AWRT, plain, ILBM gfx, units 0-9, file I/O, ARexx)\n");
}

static void test_datatypes_graphics_and_tables(void)
{
    FwApp app;
    FwDocument doc2;
    uint32_t *argb = NULL, *argb2 = NULL;
    uint8_t *ilbm = NULL;
    size_t ilbm_len = 0;
    int w = 0, h = 0, w2 = 0, h2 = 0;
    char err[128] = "";
    char rep[160] = "";
    FILE *fp;

    fw_app_init(&app);

    /* Decode PNG, BMP, GIF generated by make_support_assets.py */
    assert(fw_image_load_file("support/ClipArt/AmigaChart.png", &argb, &w, &h));
    assert(w == 240 && h == 140 && argb != NULL);
    /* Verify fw_ilbm_encode -> fw_ilbm_decode round-trip */
    assert(fw_ilbm_encode(argb, w, h, &ilbm, &ilbm_len) && ilbm_len > 24);
    assert(fw_ilbm_decode(ilbm, ilbm_len, &argb2, &w2, &h2));
    assert(w2 == w && h2 == h && argb2 != NULL);
    free(ilbm); free(argb2); free(argb); argb = NULL;

    assert(fw_image_load_file("support/ClipArt/AmigaBadge.bmp", &argb, &w, &h));
    assert(w == 120 && h == 64);
    free(argb); argb = NULL;

    assert(fw_image_load_file("support/ClipArt/AmigaStar.gif", &argb, &w, &h));
    assert(w == 64 && h == 64);
    free(argb); argb = NULL;

    /* Create & decode PPM (P6) and TGA (type 2 uncompressed 24-bit) */
    fp = fopen("/tmp/aiw_test.ppm", "wb");
    assert(fp != NULL);
    fprintf(fp, "P6\n4 3\n255\n");
    for (w = 0; w < 12; w++) { fputc(200, fp); fputc(80, fp); fputc(40, fp); }
    fclose(fp);
    assert(fw_image_load_file("/tmp/aiw_test.ppm", &argb, &w, &h) && w == 4 && h == 3);
    free(argb); argb = NULL;

    fp = fopen("/tmp/aiw_test.tga", "wb");
    assert(fp != NULL);
    {
        uint8_t thdr[18] = {0};
        thdr[2] = 2; /* uncompressed truecolor */
        thdr[12] = 4; thdr[14] = 2; /* 4x2 */
        thdr[16] = 24; thdr[17] = 0x20; /* top-left */
        fwrite(thdr, 1, 18, fp);
        for (w = 0; w < 8; w++) { fputc(10, fp); fputc(120, fp); fputc(220, fp); }
    }
    fclose(fp);
    assert(fw_image_load_file("/tmp/aiw_test.tga", &argb, &w, &h) && w == 4 && h == 2);
    free(argb); argb = NULL;

    /* Import graphics into document via fw_import_any_file */
    assert(fw_import_any_file(&app, "support/ClipArt/AmigaChart.png", 1, err, sizeof(err)));
    assert(fw_import_any_file(&app, "support/ClipArt/AmigaBadge.bmp", 1, err, sizeof(err)));
    assert(fw_import_any_file(&app, "support/ClipArt/AmigaStar.gif", 1, err, sizeof(err)));
    assert(app.doc.gfx_count == 3);

    /* Import spreadsheet/table formats: CSV, TSV, SYLK, DIF, XLSX (DEFLATE), ODS (DEFLATE) */
    {
        static const char *const tbl_files[] = {
            "support/Documents/BudgetQ4.csv",
            "support/Documents/BudgetQ4.slk",
            "support/Documents/BudgetQ4.dif",
            "support/Documents/BudgetQ4.xlsx",
            "support/Documents/BudgetQ4.ods"
        };
        int i;
        for (i = 0; i < 5; i++) {
            fw_doc_clear(&app.doc);
            assert(fw_import_table_file(&app.doc, tbl_files[i], err, sizeof(err)));
            assert(doc_contains_text(&app.doc, "Department"));
            assert(doc_contains_text(&app.doc, "Hardware"));
            assert(doc_contains_text(&app.doc, "42100"));
            assert(doc_count_table_rows(&app.doc) == 5);
            /* Verify text col 0 is FW_TAB_LEFT and numeric col 1 is FW_TAB_RIGHT */
            assert(app.doc.secs[FW_SEC_BODY].paras[0].fmt.tab_count >= 5);
            assert(app.doc.secs[FW_SEC_BODY].paras[0].fmt.tabs[0].align == FW_TAB_LEFT);
            assert(app.doc.secs[FW_SEC_BODY].paras[0].fmt.tabs[1].align == FW_TAB_RIGHT);
        }
    }

    /* TSV import */
    fp = fopen("/tmp/aiw_test.tsv", "w");
    assert(fp != NULL);
    fprintf(fp, "Region\tSales\nNorth\t150\nSouth\t230\n");
    fclose(fp);
    fw_doc_clear(&app.doc);
    assert(fw_import_table_file(&app.doc, "/tmp/aiw_test.tsv", err, sizeof(err)));
    assert(doc_count_table_rows(&app.doc) == 3);

    /* SWRT table persistence + ImportShowcase.fw load + ARexx IMPORTTABLE / IMPORTGFX */
    assert(fw_save_swrt(&app.doc, "/tmp/aiw_tbl_rt.fw", &app.prefs, err, sizeof(err)));
    fw_doc_init(&doc2);
    assert(fw_load_swrt(&doc2, "/tmp/aiw_tbl_rt.fw", err, sizeof(err)));
    assert(doc_count_table_rows(&doc2) == 3);
    fw_doc_free(&doc2);

    assert(fw_load_swrt(&app.doc, "support/Documents/ImportShowcase.fw", err, sizeof(err)));
    fw_layout_compute(&app.layout, &app.doc);
    assert(doc_count_table_rows(&app.doc) == 5);
    assert(app.doc.gfx_count >= 1);
    assert(fw_export_pdf(&app.doc, &app.layout, "/tmp/aiw_imp.pdf", err, sizeof(err)));
    assert(fw_export_docx(&app.doc, "/tmp/aiw_imp.docx", err, sizeof(err)));
    assert(fw_export_rtf(&app.doc, "/tmp/aiw_imp.rtf", err, sizeof(err)));
    assert(fw_export_odt(&app.doc, "/tmp/aiw_imp.odt", err, sizeof(err)));
    assert(fw_export_html(&app.doc, "/tmp/aiw_imp.html", err, sizeof(err)));
    assert(fw_export_markdown(&app.doc, "/tmp/aiw_imp.md", err, sizeof(err)));

    fw_doc_clear(&app.doc);
    assert(fw_arexx_exec(&app, "IMPORTTABLE support/Documents/BudgetQ4.xlsx", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "IMPORTGFX support/ClipArt/AmigaChart.png", rep, sizeof(rep)) == 0);
    assert(doc_count_table_rows(&app.doc) == 5 && app.doc.gfx_count == 1);

    fw_app_free(&app);
    printf("PASS: DataTypes graphics (PNG/BMP/GIF/PPM/TGA/ILBM) & tables (CSV/TSV/SYLK/DIF/XLSX/ODS) + ARexx\n");
}

static void test_enhanced_clipboard(void)
{
    FwApp app;
    FwTextAttr a;
    FwGraphic g;
    char fid[8] = "", buf[512] = "", rep[160] = "";
    size_t sz = 0;
    int i, found_pin = 0;

    fw_app_init(&app);
    fw_clip_clear(&app);

    /* 1. Rich multi-row table Copy/Paste (FORM FTXT + AWRT + AWPF) */
    {
        FwParagraph *p;
        static const char *const tr[2] = { "Name\tScore", "Alice\t98" };
        static const uint8_t tf[2] = { FW_TBL_ROW | FW_TBL_HEADER, FW_TBL_ROW | FW_TBL_LAST };
        for (i = 0; i < 2; i++) {
            p = &app.doc.secs[FW_SEC_BODY].paras[app.doc.cur_para];
            p->fmt.table_flags = tf[i];
            p->fmt.tab_count = 2;
            p->fmt.tabs[0].pos_dp = 1400; p->fmt.tabs[0].align = FW_TAB_LEFT;
            p->fmt.tabs[1].pos_dp = 2800; p->fmt.tabs[1].align = FW_TAB_RIGHT;
            fw_default_attr(&a);
            if (i == 0) a.style_flags = FW_STYLE_BOLD;
            fw_doc_apply_attr_to_sel(&app.doc, &a, FW_AMASK_ALL);
            fw_doc_insert_text(&app.doc, tr[i]);
            if (i == 0) fw_doc_split_para(&app.doc);
        }
        fw_doc_select_all(&app.doc);
        assert(fw_clip_copy(&app));
        assert(fw_plat_clip_inspect(0, fid, &sz) && strcmp(fid, "FTXT") == 0 && sz > 40);
        assert(app.clip_hist_count == 1 && app.clip_hist[0].kind == FW_CLIP_KIND_TABLE);

        fw_doc_clear(&app.doc);
        assert(fw_clip_paste(&app, 0));
        assert(doc_count_table_rows(&app.doc) == 2);
        assert(app.doc.secs[FW_SEC_BODY].paras[0].fmt.tabs[1].align == FW_TAB_RIGHT);
        assert(app.doc.attrs.items[app.doc.secs[FW_SEC_BODY].paras[0].attr_ids[0]].style_flags & FW_STYLE_BOLD);
    }

    /* 2. Vector graphic (FORM AWGR) Copy / Cut / Paste */
    fw_doc_clear(&app.doc);
    memset(&g, 0, sizeof(g));
    g.type = FW_GFX_BOX; g.page_idx = 0; g.filled = 1;
    g.line_width = 2; g.stroke_color = FW_COL_BLUE; g.fill_color = FW_COL_GREY;
    g.x = 720; g.y = 720; g.w = 1000; g.h = 600;
    fw_doc_add_graphic(&app.doc, &g);
    app.doc.selected_gfx = 0;
    assert(fw_clip_copy(&app));
    assert(fw_plat_clip_inspect(0, fid, &sz) && strcmp(fid, "AWGR") == 0);
    assert(app.clip_hist[0].kind == FW_CLIP_KIND_VECTOR);
    assert(fw_clip_cut(&app) && app.doc.gfx_count == 0);
    assert(fw_clip_paste(&app, 0) && app.doc.gfx_count == 1);
    assert(app.doc.gfx[0].type == FW_GFX_BOX && app.doc.gfx[0].filled == 1);

    /* 3. 16-slot Clipboard History, dedup, pinning & eviction */
    assert(fw_clip_set_text(&app, "PinnedItem"));
    assert(fw_clip_hist_toggle_pin(&app, 0));
    assert(app.clip_hist[0].pinned == 1);
    for (i = 0; i < 20; i++) {
        char item[32];
        snprintf(item, sizeof(item), "HistItem_%02d", i);
        assert(fw_clip_set_text(&app, item));
    }
    assert(app.clip_hist_count == FW_CLIP_HIST_MAX);
    /* Duplicate moves to top without growing count */
    assert(fw_clip_set_text(&app, "HistItem_15"));
    assert(app.clip_hist_count == FW_CLIP_HIST_MAX);
    assert(strcmp(app.clip_hist[0].preview, "HistItem_15") == 0);
    /* Pinned item survived eviction and survives clear unpinned */
    for (i = 0; i < app.clip_hist_count; i++) {
        if (app.clip_hist[i].pinned && strcmp(app.clip_hist[i].preview, "PinnedItem") == 0) found_pin = 1;
    }
    assert(found_pin);
    fw_clip_hist_clear(&app, 1);
    assert(app.clip_hist_count == 1 && strcmp(app.clip_hist[0].preview, "PinnedItem") == 0);
    fw_doc_clear(&app.doc);
    assert(fw_clip_hist_paste(&app, 0, 0));
    assert(doc_contains_text(&app.doc, "PinnedItem"));

    /* 4. Append Copy & Append Cut */
    fw_doc_clear(&app.doc);
    fw_doc_insert_text(&app.doc, "LineAlpha");
    fw_doc_select_all(&app.doc);
    assert(fw_clip_copy(&app));
    fw_doc_clear(&app.doc);
    fw_doc_insert_text(&app.doc, "LineBeta");
    fw_doc_select_all(&app.doc);
    assert(fw_arexx_exec(&app, "COPYAPPEND", rep, sizeof(rep)) == 0);
    assert(fw_clip_get_text(&app, buf, sizeof(buf)));
    assert(strstr(buf, "LineAlpha") && strstr(buf, "LineBeta"));
    fw_doc_clear(&app.doc);
    fw_doc_insert_text(&app.doc, "LineGamma");
    fw_doc_select_all(&app.doc);
    assert(fw_arexx_exec(&app, "CUTAPPEND", rep, sizeof(rep)) == 0);
    assert(app.doc.secs[FW_SEC_BODY].paras[0].len == 0);
    assert(fw_clip_get_text(&app, buf, sizeof(buf)));
    assert(strstr(buf, "LineGamma"));

    /* 5. Copy As (Plain / HTML / Markdown / RTF) */
    fw_doc_clear(&app.doc);
    fw_default_attr(&a);
    a.style_flags = FW_STYLE_BOLD; a.size_pt = 14; a.color_idx = FW_COL_RED;
    fw_doc_apply_attr_to_sel(&app.doc, &a, FW_AMASK_ALL);
    fw_doc_insert_text(&app.doc, "StyleSample");
    fw_doc_select_all(&app.doc);
    assert(fw_arexx_exec(&app, "COPYAS HTML", rep, sizeof(rep)) == 0);
    assert(fw_clip_get_text(&app, buf, sizeof(buf)) && strstr(buf, "<b>StyleSample</b>"));
    assert(fw_arexx_exec(&app, "COPYAS MD", rep, sizeof(rep)) == 0);
    assert(fw_clip_get_text(&app, buf, sizeof(buf)) && strstr(buf, "**StyleSample**"));
    assert(fw_arexx_exec(&app, "COPYAS RTF", rep, sizeof(rep)) == 0);
    assert(fw_clip_get_text(&app, buf, sizeof(buf)) && strstr(buf, "\\b StyleSample"));
    assert(fw_arexx_exec(&app, "COPYAS PLAIN", rep, sizeof(rep)) == 0);
    assert(fw_clip_get_text(&app, buf, sizeof(buf)) && strcmp(buf, "StyleSample") == 0);

    /* 6. Paste Style (Format Painter) */
    fw_doc_clear(&app.doc);
    fw_default_attr(&a);
    a.style_flags = FW_STYLE_ITALIC | FW_STYLE_UNDERLINE; a.color_idx = FW_COL_GREEN;
    fw_doc_apply_attr_to_sel(&app.doc, &a, FW_AMASK_ALL);
    fw_doc_insert_text(&app.doc, "SourceFmt");
    fw_doc_select_all(&app.doc);
    assert(fw_clip_copy(&app));
    fw_doc_clear(&app.doc);
    fw_default_attr(&a);
    fw_doc_apply_attr_to_sel(&app.doc, &a, FW_AMASK_ALL);
    fw_doc_insert_text(&app.doc, "TargetTxt");
    fw_doc_select_all(&app.doc);
    assert(fw_arexx_exec(&app, "PASTESTYLE", rep, sizeof(rep)) == 0);
    {
        const FwTextAttr *ta = &app.doc.attrs.items[app.doc.secs[FW_SEC_BODY].paras[0].attr_ids[0]];
        assert((ta->style_flags & FW_STYLE_ITALIC) && (ta->style_flags & FW_STYLE_UNDERLINE));
        assert(ta->color_idx == FW_COL_GREEN);
    }

    /* 7. Paste As Table (CSV, TSV, GFM pipe) */
    assert(fw_clip_set_text(&app, "Product,Qty\nAmiga,4\nDrive,7\n"));
    fw_doc_clear(&app.doc);
    assert(fw_arexx_exec(&app, "PASTETABLE", rep, sizeof(rep)) == 0);
    assert(doc_count_table_rows(&app.doc) == 3 && doc_contains_text(&app.doc, "Amiga"));

    assert(fw_clip_set_text(&app, "| ColA | ColB |\n| --- | --- |\n| X | 10 |\n| Y | 20 |\n"));
    fw_doc_clear(&app.doc);
    assert(fw_arexx_exec(&app, "PASTETABLE", rep, sizeof(rep)) == 0);
    assert(doc_count_table_rows(&app.doc) == 3 && doc_contains_text(&app.doc, "ColB"));

    /* 8. Paste Smart (RTF, HTML table, Markdown, UTF-8 -> Latin-1) */
    assert(fw_clip_set_text(&app, "{\\rtf1\\ansi {\\b SmartRTF}}"));
    fw_doc_clear(&app.doc);
    assert(fw_arexx_exec(&app, "PASTESMART", rep, sizeof(rep)) == 0);
    assert(doc_contains_text(&app.doc, "SmartRTF"));

    assert(fw_clip_set_text(&app, "<table><tr><th>K</th><th>V</th></tr><tr><td>CPU</td><td>68060</td></tr></table>"));
    fw_doc_clear(&app.doc);
    assert(fw_arexx_exec(&app, "PASTESMART", rep, sizeof(rep)) == 0);
    assert(doc_contains_text(&app.doc, "68060") && doc_count_table_rows(&app.doc) == 2);

    assert(fw_clip_set_text(&app, "# SmartMD\n\nHello **World**"));
    fw_doc_clear(&app.doc);
    assert(fw_arexx_exec(&app, "PASTESMART", rep, sizeof(rep)) == 0);
    assert(doc_contains_text(&app.doc, "SmartMD"));

    assert(fw_clip_set_text(&app, "Smart \xE2\x80\x9Cquote\xE2\x80\x9D \xE2\x80\x94 dash"));
    fw_doc_clear(&app.doc);
    assert(fw_arexx_exec(&app, "PASTESMART", rep, sizeof(rep)) == 0);
    assert(doc_contains_text(&app.doc, "quote") && doc_contains_text(&app.doc, "dash"));

    /* 9. Quick Units, CLIPINFO, CLIPHIST, Manager UI render & C:N badge */
    fw_doc_clear(&app.doc);
    fw_doc_insert_text(&app.doc, "UnitFiveData");
    fw_doc_select_all(&app.doc);
    assert(fw_arexx_exec(&app, "COPYUNIT 5", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "CLIPINFO 5", rep, sizeof(rep)) == 0 && strstr(rep, "FTXT") != NULL);
    fw_doc_clear(&app.doc);
    assert(fw_arexx_exec(&app, "PASTEUNIT 5", rep, sizeof(rep)) == 0 && doc_contains_text(&app.doc, "UnitFiveData"));
    assert(fw_arexx_exec(&app, "CLIPHIST", rep, sizeof(rep)) == 0 && strstr(rep, "HIST ") != NULL);

    app.win_w = 800; app.win_h = 600;
    assert(fw_arexx_exec(&app, "CLIPMANAGER", rep, sizeof(rep)) == 0);
    assert(app.dlg_id == FW_DLG_CLIPBOARD);
    fw_render(&app);
    assert(app.hit_count > 10);

    fw_app_free(&app);
    printf("PASS: Enhanced clipboard (AWPF tables, AWGR vectors, 16-slot pinned history, Append, CopyAs, Paste Special/Smart, Manager UI)\n");
}

static void test_full_arexx(void)
{
    FwApp app;
    char rep[256];
    char val[128];
    char sum[160];
    char err[128] = "";
    const char *script =
        "/* Multi-line\n"
        "   nested /* comment */ test */\n"
        "ADDRESS 'AIWITER.1'; OPTIONS RESULTS\n"
        "NEW\n"
        "DO i = 1 TO 4\n"
        "  IF i = 3 THEN ITERATE\n"
        "  'TYPE \"Line ' || i || '\"'\n"
        "  NEWLINE\n"
        "END\n"
        "k = 0\n"
        "DO WHILE k < 5\n"
        "  k = k + 1\n"
        "  IF k = 2 THEN LEAVE\n"
        "END\n"
        "s = '  Alpha Beta Gamma  '\n"
        "s = STRIP(s)\n"
        "PARSE VAR s w1 w2 w3\n"
        "TEST_W1 = w1\n"
        "TEST_K = k\n"
        "TEST_LEN = LENGTH(s)\n"
        "TEST_UP = UPPER(w2)\n"
        "TEST_SUB = SUBSTR(s, 1, 5)\n"
        "TEST_MAX = MAX(3, 9, 4)\n"
        "'SETVAR TEST_WORD3 ' || WORD(s, 3)\n"
        "STATISTICS STEM ST\n"
        "GETCURSOR STEM CR\n"
        "EXIT 0\n";

    fw_app_init(&app);
    assert(fw_spell_load_default(&app.dict));

    /* 1. Session & query commands */
    assert(fw_arexx_exec(&app, "VERSION", rep, sizeof(rep)) == 0 && strstr(rep, "AiWiter") != NULL);
    assert(fw_arexx_exec(&app, "PORTNAME", rep, sizeof(rep)) == 0 && strcmp(rep, "AIWITER.1") == 0);
    assert(fw_arexx_exec(&app, "LOCKGUI", rep, sizeof(rep)) == 0 && app.arexx_gui_locked == 1);
    assert(fw_arexx_exec(&app, "UNLOCKGUI", rep, sizeof(rep)) == 0 && app.arexx_gui_locked == 0);
    assert(fw_arexx_exec(&app, "HELP", rep, sizeof(rep)) == 0 && strstr(rep, "INSERTTABLE") != NULL);
    assert(fw_arexx_exec(&app, "STATUS \"ARexx Ready\"", rep, sizeof(rep)) == 0 && strstr(rep, "ARexx Ready") != NULL);

    /* 2. Cursor, selection, text query, fields & search */
    assert(fw_arexx_exec(&app, "TYPE \"Hello World 68060\"", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "GETPARACOUNT", rep, sizeof(rep)) == 0 && strcmp(rep, "1") == 0);
    assert(fw_arexx_exec(&app, "SETPOS 1 7", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "GETWORD", rep, sizeof(rep)) == 0 && strcmp(rep, "World") == 0);
    assert(fw_arexx_exec(&app, "SELECT 1 1 1 6", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "GETSEL", rep, sizeof(rep)) == 0 && strcmp(rep, "Hello") == 0);
    assert(fw_arexx_exec(&app, "CLEARSEL", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "SETPOS 1 1", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "FIND \"World\"", rep, sizeof(rep)) == 0 && strstr(rep, "FOUND") != NULL);
    assert(fw_arexx_exec(&app, "FINDNEXT", rep, sizeof(rep)) == 5);
    assert(fw_arexx_exec(&app, "REPLACEALL \"World\" \"Amiga\" CASE", rep, sizeof(rep)) == 0 && strstr(rep, "REPLACED 1") != NULL);
    assert(fw_arexx_exec(&app, "GETTEXT 1", rep, sizeof(rep)) == 0 && strstr(rep, "Hello Amiga 68060") != NULL);
    assert(fw_arexx_exec(&app, "GETATTR PARAS", rep, sizeof(rep)) == 0 && strcmp(rep, "1") == 0);
    assert(fw_arexx_exec(&app, "INSERTPAGENO", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "SECTION HEADER", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "SECTION", rep, sizeof(rep)) == 0 && strstr(rep, "Header") != NULL);
    assert(fw_arexx_exec(&app, "SECTION BODY", rep, sizeof(rep)) == 0);

    /* 3. Tables */
    assert(fw_arexx_exec(&app, "INSERTTABLE 3 3", rep, sizeof(rep)) == 0 && strstr(rep, "TABLE 3x3") != NULL);
    assert(fw_arexx_exec(&app, "SETCELL 2 2 \"Motorola\"", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "GETCELL 2 2", rep, sizeof(rep)) == 0 && strcmp(rep, "Motorola") == 0);

    /* 4. Typography, Styles, Page Setup, Graphics, Speller */
    assert(fw_arexx_exec(&app, "STYLE BOLD ON", rep, sizeof(rep)) == 0);
    assert(app.doc.cur_attr.style_flags & FW_STYLE_BOLD);
    assert(fw_arexx_exec(&app, "COLOR RED", rep, sizeof(rep)) == 0 && app.doc.cur_attr.color_idx == FW_COL_RED);
    assert(fw_arexx_exec(&app, "TEXTWIDTH 125", rep, sizeof(rep)) == 0 && app.doc.cur_attr.width_pct == 125);
    assert(fw_arexx_exec(&app, "DEFINESTYLE \"MyLead\" 16", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "GETSTYLES STEM SY", rep, sizeof(rep)) == 0);
    assert(fw_arexx_get_var(&app, "SY.COUNT", val, sizeof(val)) && atoi(val) >= 6);
    assert(fw_arexx_exec(&app, "LISTFONTS STEM FN", rep, sizeof(rep)) == 0);
    assert(fw_arexx_get_var(&app, "FN.COUNT", val, sizeof(val)) && atoi(val) >= 4);
    assert(fw_arexx_exec(&app, "GETFONT STEM GF", rep, sizeof(rep)) == 0);
    assert(fw_arexx_get_var(&app, "GF.SIZE", val, sizeof(val)) && atoi(val) >= 6);
    assert(fw_arexx_exec(&app, "OUTLINE 2", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "PAGESIZE A4", rep, sizeof(rep)) == 0 && app.doc.setup.page_w == 5950);
    assert(fw_arexx_exec(&app, "ORIENTATION LANDSCAPE", rep, sizeof(rep)) == 0 && app.doc.setup.landscape == 1);
    assert(fw_arexx_exec(&app, "COLUMNS 2 240", rep, sizeof(rep)) == 0 && app.doc.setup.columns == 2);
    assert(fw_arexx_exec(&app, "GETPAGESETUP STEM PS", rep, sizeof(rep)) == 0);
    assert(fw_arexx_get_var(&app, "PS.ORIENTATION", val, sizeof(val)) && strcmp(val, "LANDSCAPE") == 0);
    assert(fw_arexx_exec(&app, "DRAWBOX 100 200 1000 500 BLUE 1", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "GFXCOUNT", rep, sizeof(rep)) == 0 && strcmp(rep, "1") == 0);
    assert(fw_arexx_exec(&app, "SELECTGFX 1", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "MOVEGFX 300 400", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "GETGFX 1 STEM GX", rep, sizeof(rep)) == 0);
    assert(fw_arexx_get_var(&app, "GX.X", val, sizeof(val)) && strcmp(val, "300") == 0);
    assert(fw_arexx_exec(&app, "SUGGEST documnt", rep, sizeof(rep)) == 0 && strstr(rep, "document") != NULL);
    assert(fw_arexx_exec(&app, "THESAURUS document", rep, sizeof(rep)) == 0 && strlen(rep) > 3);
    assert(fw_arexx_exec(&app, "SPELLCOUNT", rep, sizeof(rep)) == 0);
    assert(fw_arexx_exec(&app, "RULER TOP", rep, sizeof(rep)) == 0 && app.prefs.ruler_mode == 1);
    assert(fw_arexx_exec(&app, "GUIDES OFF", rep, sizeof(rep)) == 0 && app.prefs.show_guides == 0);
    assert(fw_arexx_exec(&app, "UNITS CM", rep, sizeof(rep)) == 0 && app.prefs.units == FW_UNIT_CM);
    assert(fw_arexx_exec(&app, "GETVIEW STEM VW", rep, sizeof(rep)) == 0);
    assert(fw_arexx_get_var(&app, "VW.ZOOM", val, sizeof(val)) && atoi(val) >= 25);

    /* 5. Built-in ARexx script interpreter */
    assert(fw_arexx_run_string(&app, script, sum, sizeof(sum)) == 0);
    assert(doc_contains_text(&app.doc, "Line 1"));
    assert(doc_contains_text(&app.doc, "Line 2"));
    assert(!doc_contains_text(&app.doc, "Line 3"));
    assert(doc_contains_text(&app.doc, "Line 4"));
    assert(fw_arexx_get_var(&app, "TEST_W1", val, sizeof(val)) && strcmp(val, "Alpha") == 0);
    assert(fw_arexx_get_var(&app, "TEST_K", val, sizeof(val)) && strcmp(val, "2") == 0);
    assert(fw_arexx_get_var(&app, "TEST_LEN", val, sizeof(val)) && strcmp(val, "16") == 0);
    assert(fw_arexx_get_var(&app, "TEST_UP", val, sizeof(val)) && strcmp(val, "BETA") == 0);
    assert(fw_arexx_get_var(&app, "TEST_SUB", val, sizeof(val)) && strcmp(val, "Alpha") == 0);
    assert(fw_arexx_get_var(&app, "TEST_MAX", val, sizeof(val)) && strcmp(val, "9") == 0);
    assert(fw_arexx_get_var(&app, "TEST_WORD3", val, sizeof(val)) && strcmp(val, "Gamma") == 0);
    assert(fw_arexx_get_var(&app, "ST.WORDS", val, sizeof(val)) && atoi(val) >= 6);
    assert(fw_arexx_get_var(&app, "CR.PAGE", val, sizeof(val)) && atoi(val) >= 1);

    /* Verify OPTIONS FAILAT */
    assert(fw_arexx_run_string(&app, "OPTIONS FAILAT 10\nBOGUSXYZ\nTYPE \"NEVER\"", sum, sizeof(sum)) == 100);
    assert(!doc_contains_text(&app.doc, "NEVER"));

    /* 6. Macro recorder: coalesce typing, save, clear, replay */
    fw_doc_clear(&app.doc);
    fw_arexx_record_start(&app);
    fw_ui_key_down(&app, 'H', FW_KEY_NONE, 0, 0, 0, 0);
    fw_ui_key_down(&app, 'i', FW_KEY_NONE, 0, 0, 0, 0);
    fw_ui_key_down(&app, '!', FW_KEY_NONE, 0, 0, 0, 0);
    fw_exec_command(&app, FW_CMD_STYLE_BOLD);
    fw_arexx_record_stop(&app);
    assert(app.arexx_rec_count == 2); /* coalesced TYPE "Hi!" + STYLE BOLD */
    assert(fw_arexx_record_save(&app, "/tmp/fw_test_rec.rexx", err, sizeof(err)));
    fw_doc_clear(&app.doc);
    assert(fw_arexx_record_play(&app, sum, sizeof(sum)) == 0);
    assert(doc_contains_text(&app.doc, "Hi!"));

    /* 7. Console dialog render & RX badge */
    app.win_w = 800; app.win_h = 600;
    fw_arexx_log_add(&app, "VERSION", 0, "AiWiter 1.0");
    assert(fw_arexx_exec(&app, "AREXXCONSOLE", rep, sizeof(rep)) == 0);
    assert(app.dlg_id == FW_DLG_AREXX_CONSOLE);
    fw_render(&app);
    assert(app.hit_count > 12);

    fw_app_free(&app);
    printf("PASS: Full ARexx (115+ cmds, stems, IF/DO/PARSE/funcs interpreter, macro recorder, Console UI)\n");
}

int main(void)
{
    test_doc_editing_and_undo();
    test_layout_and_pagination();
    test_ilbm_and_formats();
    test_spell_thesaurus_arexx();
    test_render_dual_toolbar_modes();
    test_outline_fonts();
    test_scaling_pdf_docx_rtf();
    test_top_toolbars_and_toggles();
    test_uk_inline_speller();
    test_workbench_intuition_fonts();
    test_wide_format_load_save();
    test_full_clipboard();
    test_datatypes_graphics_and_tables();
    test_enhanced_clipboard();
    test_full_arexx();
    printf("ALL AIWITER HOST TESTS PASSED!\n");
    return 0;
}
