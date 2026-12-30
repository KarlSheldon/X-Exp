#include "ap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; printf("  [PASS] %s\n", msg); } \
    else { g_fail++; printf("  [FAIL] %s (line %d)\n", msg, __LINE__); } \
} while (0)

static int file_starts_with(const char *path, const char *magic, size_t n)
{
    FILE *fp = fopen(path, "rb");
    uint8_t buf[16];
    int ok = 0;
    if (!fp) return 0;
    if (fread(buf, 1, n, fp) == n && memcmp(buf, magic, n) == 0) ok = 1;
    fclose(fp);
    return ok;
}

static long file_size(const char *path)
{
    FILE *fp = fopen(path, "rb");
    long sz = -1;
    if (!fp) return -1;
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fclose(fp);
    return sz;
}

int main(void)
{
    ApApp *app = (ApApp *)calloc(1, sizeof(ApApp));
    char err[160] = "";

    printf("=== AiPage 2.0 Automated Regression Suite ===\n");
    ap_app_init(app);
    fw_fonts_init();
    fw_fonts_scan_defaults("support/Fonts");

    /* 1. Font Engine (Bitmap + Workbench + TTF + OTF + Intellifont) */
    {
        int fcnt = fw_fonts_count();
        CHECK(fcnt >= 4, "Font manager initialized with built-in fonts");
        int has_ttf = 0, has_otf = 0, has_if = 0, has_wb = 0, i;
        for (i = 0; i < fcnt; i++) {
            FwFontInfo fi;
            if (fw_fonts_get_info(i, &fi)) {
                if (fi.kind == FW_FONTTYPE_TRUETYPE) has_ttf = 1;
                if (fi.kind == FW_FONTTYPE_OPENTYPE) has_otf = 1;
                if (fi.kind == FW_FONTTYPE_INTELLIFONT) has_if = 1;
                if (fi.kind == FW_FONTTYPE_AMIGAFONT) has_wb = 1;
            }
        }
        printf("  Loaded %d fonts (TTF=%d OTF=%d IF=%d WB=%d)\n", fcnt, has_ttf, has_otf, has_if, has_wb);
        CHECK(has_otf, "OpenType CFF (.otf) outline font loaded");
        CHECK(has_wb, "Workbench/Intuition .font disk font loaded");
        CHECK(has_if, "Compugraphic Intellifont (.otag/.type) loaded");
    }

    /* 2. Document, Pages, Templates, Boxes, Linking & Undo */
    ap_doc_populate_sample(&app->doc);
    CHECK(app->doc.page_count == 1 && app->doc.pages[0].box_count >= 5, "Sample DTP publication created");
    {
        ApPage *pg = &app->doc.pages[0];
        ApBox *t1 = ap_page_add_box(&app->doc, pg, AP_BOX_TEXT, 540, 6000, 2200, 800);
        ApBox *t2 = ap_page_add_box(&app->doc, pg, AP_BOX_TEXT, 3000, 6000, 2200, 800);
        CHECK(t1 && t2, "Inserted two editable text blocks");
        ap_box_set_text(t1, "Editable headline block", -1);
        ap_box_insert_text(t1, 8, " AiPage", 7);
        CHECK(strstr(t1->text, "Editable AiPage headline") != NULL, "Inline text insertion works");
        CHECK(ap_doc_link_boxes(&app->doc, t1->id, t2->id), "Linked text boxes (story flow)");
        CHECK(t1->next_link_id == t2->id && t2->prev_link_id == t1->id, "Link chain pointers verified");

        ap_doc_push_undo(&app->doc);
        int before = pg->box_count;
        ap_page_delete_box(pg, t2->id);
        CHECK(pg->box_count == before - 1, "Deleted box from page");
        CHECK(ap_doc_undo(&app->doc) && app->doc.pages[0].box_count == before, "Undo restored deleted box");
    }

    /* 3. Multi-page & Template */
    {
        int p2 = ap_doc_add_page(&app->doc, 0, 1);
        CHECK(p2 == 1 && app->doc.page_count == 2, "Added page 2 from template");
        app->doc.cur_page = 0;
    }

    /* 4. Native IFF FORM AIPG Save & Reload Round-Trip */
    CHECK(ap_aipg_save(&app->doc, "build/host/test_out.aipg", err, sizeof(err)), "Saved native IFF FORM AIPG");
    CHECK(file_starts_with("build/host/test_out.aipg", "FORM", 4), "AIPG file begins with IFF FORM header");
    {
        ApDocument reloaded;
        ap_doc_init(&reloaded);
        CHECK(ap_aipg_load(&reloaded, "build/host/test_out.aipg", err, sizeof(err)), "Reloaded IFF FORM AIPG");
        CHECK(reloaded.page_count == app->doc.page_count &&
              reloaded.pages[0].box_count == app->doc.pages[0].box_count,
              "AIPG round-trip preserved pages and boxes");
        ap_doc_free(&reloaded);
    }

    /* 5. PDF 1.4 Export (Whole Doc, Current Sheet, Active Selection) */
    CHECK(ap_export_pdf(&app->doc, "build/host/test_doc.pdf", AP_PDF_WHOLE_DOC, err, sizeof(err)),
          "Exported Whole Document as PDF 1.4");
    CHECK(file_starts_with("build/host/test_doc.pdf", "%PDF-1.4", 8) && file_size("build/host/test_doc.pdf") > 1000,
          "Document PDF has valid %PDF-1.4 header and content");
    CHECK(ap_export_pdf(&app->doc, "build/host/test_sheet.pdf", AP_PDF_CUR_PAGE, err, sizeof(err)),
          "Exported Current Sheet as PDF 1.4");
    app->doc.sel_box_id = app->doc.pages[0].boxes[0].id;
    CHECK(ap_export_pdf(&app->doc, "build/host/test_sel.pdf", AP_PDF_SELECTION, err, sizeof(err)),
          "Exported Selected Box as PDF 1.4");

    /* 6. Microsoft Word (.docx OOXML ZIP) & RTF Export */
    CHECK(ap_export_docx(&app->doc, "build/host/test_out.docx", err, sizeof(err)), "Saved Microsoft Word .docx");
    CHECK(file_starts_with("build/host/test_out.docx", "PK\x03\x04", 4), "DOCX is valid PKZIP OOXML archive");
    {
        FILE *fp = fopen("build/host/test_out.docx", "rb");
        long sz = file_size("build/host/test_out.docx");
        uint8_t *zbuf = (uint8_t *)malloc((size_t)sz);
        if (fp && zbuf && fread(zbuf, 1, (size_t)sz, fp) == (size_t)sz) {
            CHECK(fw_zip_has_entry(zbuf, (size_t)sz, "word/document.xml"), "DOCX contains word/document.xml");
            CHECK(fw_zip_has_entry(zbuf, (size_t)sz, "[Content_Types].xml"), "DOCX contains [Content_Types].xml");
        }
        if (fp) fclose(fp);
        free(zbuf);
    }
    CHECK(ap_export_rtf(&app->doc, "build/host/test_out.rtf", err, sizeof(err)), "Saved Rich Text Format .rtf");
    CHECK(file_starts_with("build/host/test_out.rtf", "{\\rtf1", 6), "RTF has valid {\\rtf1 header");

    /* 7. DataTypes Import & Export (ILBM, BMP, FTXT) */
    CHECK(ap_dt_export_graphic(app, NULL, "build/host/test_page.ilbm", err, sizeof(err)),
          "Exported rendered sheet as IFF ILBM");
    CHECK(file_starts_with("build/host/test_page.ilbm", "FORM", 4), "Exported ILBM has FORM header");
    CHECK(ap_dt_export_graphic(app, NULL, "build/host/test_page.bmp", err, sizeof(err)),
          "Exported rendered sheet as 24-bit BMP");
    CHECK(ap_dt_import_any(app, "build/host/test_page.bmp", err, sizeof(err)),
          "Imported BMP graphic via DataTypes pipeline");
    CHECK(ap_dt_export_text(&app->doc, "build/host/test_text.ftxt", err, sizeof(err)),
          "Exported document text as IFF FTXT");
    {
        char *txt = NULL; size_t tlen = 0;
        CHECK(ap_dt_import_text(app, "build/host/test_text.ftxt", &txt, &tlen, err, sizeof(err)) && tlen > 20,
              "Imported IFF FTXT text via DataTypes pipeline");
        free(txt);
    }

    /* 8. Amiga IFF Clipboard Copy/Cut/Paste */
    {
        ap_plat_run(app); /* binds host clipboard hooks */
        app->doc.sel_box_id = app->doc.pages[0].boxes[0].id;
        int before = app->doc.pages[0].box_count;
        CHECK(ap_clip_copy(app), "Copied selected box to Clipboard Unit 0");
        CHECK(ap_clip_paste(app, 0) && app->doc.pages[0].box_count == before + 1,
              "Pasted box from Clipboard Unit 0");
    }

    /* 9. Tabbed Top Toolbars & WYSIWYG Framebuffer Render */
    {
        app->prefs.tabbed_toolbars = 1;
        app->prefs.active_tab = AP_TAB_TOOLS;
        ap_render_app(app);
        CHECK(app->toolbar_h == 60, "Tabbed top toolbar height is 60px (22px tabs + 38px icon bar)");
        CHECK(ap_export_ppm(app->fb, app->fb_w, app->fb_h, "build/host/aipage_preview.ppm"),
              "Rendered WYSIWYG workspace screenshot to PPM");
    }

    /* 10. Enhanced Screen Scaling (DPI, AGA 2:1 Aspect, Fit Width/Page/Selection, Smooth Zoom) */
    {
        app->prefs.dpi = 96;
        app->prefs.aspect_2x = 0;
        CHECK(ap_eff_dpi_x(app) == 96 && ap_eff_dpi_y(app) == 96, "Standard 1:1 96 DPI scaling");
        app->prefs.aspect_2x = 1;
        CHECK(ap_eff_dpi_x(app) == 96 && ap_eff_dpi_y(app) == 48, "AGA 2:1 non-laced aspect halves vertical DPI");
        CHECK(ap_dp_to_px_x(app, 720) == 2 * ap_dp_to_px_y(app, 720), "AGA 2:1 coordinate ratio verified");

        app->prefs.aspect_2x = 0;
        ap_exec_cmd(app, AP_CMD_VIEW_FIT_PAGE);
        int z_fp = app->zoom_pct;
        ap_exec_cmd(app, AP_CMD_VIEW_FIT_WIDTH);
        int z_fw = app->zoom_pct;
        CHECK(z_fp >= 25 && z_fw > z_fp, "Fit Page and Fit Width compute proportional zoom");

        ap_exec_cmd(app, AP_CMD_VIEW_100);
        CHECK(app->zoom_pct == 100, "Reset to 100% zoom");
        ap_exec_cmd(app, AP_CMD_ZOOM_IN);
        CHECK(app->zoom_pct == 125, "Smooth zoom-in step 100% -> 125%");
        ap_exec_cmd(app, AP_CMD_ZOOM_OUT);
        CHECK(app->zoom_pct == 100, "Smooth zoom-out step 125% -> 100%");

        app->doc.sel_box_id = app->doc.pages[0].boxes[0].id;
        ap_exec_cmd(app, AP_CMD_VIEW_FIT_SEL);
        CHECK(app->fit_mode == 3 && app->zoom_pct >= 100, "Fit Selection zooms to selected box");

        ap_exec_cmd(app, AP_CMD_DPI_CYCLE);
        CHECK(app->prefs.dpi == 120, "DPI cycle 96 -> 120 DPI");
    }

    /* 11. UK English Spell Checker (Live in-work & Post-work manual checking) */
    {
        char suggs[5][48];
        int n_sugg;
        ApDocument sdoc;
        ApBox *sb;

        ap_spell_init("support/Dictionaries");
        CHECK(ap_spell_dict_count() > 50000, "Loaded UK English dictionary (>50,000 words)");

        /* British English spellings accepted */
        CHECK(ap_spell_check_word("colour", 6) && ap_spell_check_word("centre", 6) &&
              ap_spell_check_word("grey", 4) && ap_spell_check_word("realise", 7) &&
              ap_spell_check_word("catalogue", 9) && ap_spell_check_word("programme", 9),
              "UK English spellings accepted (colour/centre/grey/realise/catalogue/programme)");

        /* US-only spellings strictly rejected with British suggestions */
        CHECK(!ap_spell_check_word("color", 5) && !ap_spell_check_word("center", 6) &&
              !ap_spell_check_word("gray", 4) && !ap_spell_check_word("realize", 7),
              "US-only spellings rejected in UK English mode");
        n_sugg = ap_spell_suggest("color", suggs, 5);
        CHECK(n_sugg >= 1 && strcmp(suggs[0], "colour") == 0,
              "US 'color' suggests UK 'colour' first");
        n_sugg = ap_spell_suggest("center", suggs, 5);
        CHECK(n_sugg >= 1 && strcmp(suggs[0], "centre") == 0,
              "US 'center' suggests UK 'centre' first");

        /* Live in-work vs Post-work mode toggle */
        CHECK(app->prefs.live_spell == 1, "Default UK spell mode is Live (in-work)");
        ap_exec_cmd(app, AP_CMD_SPELL_TOGGLE_LIVE);
        CHECK(app->prefs.live_spell == 0 && app->spell_marks_active == 0,
              "Toggled to Post-work (manual) UK spell mode");

        /* Post-work document check + interactive Speller replacement */
        ap_doc_init(&sdoc);
        sb = ap_page_add_box(&sdoc, &sdoc.pages[0], AP_BOX_TEXT, 360, 360, 4000, 1200);
        ap_box_set_text(sb, "The Color at the center is gray.", -1);
        CHECK(ap_spell_count_document_errors(&sdoc) == 3,
              "Post-work scan detects all 3 US-only spellings in text block");

        /* Swap into app, trigger Post-work AP_CMD_SPELL_CHECK, and fix via key '1' */
        ap_doc_free(&app->doc);
        app->doc = sdoc;
        ap_exec_cmd(app, AP_CMD_SPELL_CHECK);
        CHECK(app->dlg_kind == AP_DLG_SPELLER && app->spell_marks_active == 1 &&
              strcmp(app->spell_hit.word, "Color") == 0,
              "Post-work check opens UK Speller dialog on 'Color'");
        ap_handle_key(app, 0, '1', 0); /* Color -> Colour */
        ap_handle_key(app, 0, '1', 0); /* center -> centre */
        ap_handle_key(app, 0, '1', 0); /* gray -> grey */
        CHECK(app->dlg_kind == AP_DLG_NONE &&
              strcmp(app->doc.pages[0].boxes[0].text, "The Colour at the centre is grey.") == 0,
              "Interactive UK Speller replaced all 3 words preserving capitalisation");

        /* Learn word into temporary user dictionary */
        CHECK(!ap_spell_check_word("amigadtpword", 12), "Unknown coined word initially rejected");
        CHECK(ap_spell_learn_word("amigadtpword", "build/host/test_user.dict") &&
              ap_spell_check_word("amigadtpword", 12),
              "Learned custom word into User.dict and accepted immediately");

        /* Preferences persistence of LIVE_SPELL */
        app->prefs.live_spell = 0;
        CHECK(ap_prefs_save(&app->prefs, "build/host/test_spell.prefs"), "Saved prefs with LIVE_SPELL=0");
        app->prefs.live_spell = 1;
        CHECK(ap_prefs_load(&app->prefs, "build/host/test_spell.prefs") && app->prefs.live_spell == 0,
              "Reloaded LIVE_SPELL=0 (Post-work mode) from prefs");

        ap_spell_shutdown();
    }

    /* 12. Full ARexx Host Command Dispatcher & Script Runner */
    {
        char res[512];
        int rc;

        ap_spell_init("support/Dictionaries");
        rc = ap_rexx_dispatch(app, "VERSION", res, sizeof(res));
        CHECK(rc == AP_REXX_OK && strstr(res, "AiPage 2.0") != NULL,
              "ARexx VERSION returns AiPage 2.0 identifier");
        rc = ap_rexx_dispatch(app, "PORTNAME", res, sizeof(res));
        CHECK(rc == AP_REXX_OK && strcmp(res, "AIPAGE.1") == 0,
              "ARexx PORTNAME returns AIPAGE.1");

        CHECK(ap_rexx_dispatch(app, "NEW", res, sizeof(res)) == AP_REXX_OK &&
              ap_rexx_dispatch(app, "PAGESIZE A4", res, sizeof(res)) == AP_REXX_OK &&
              ap_rexx_dispatch(app, "COLUMNS 2", res, sizeof(res)) == AP_REXX_OK,
              "ARexx NEW / PAGESIZE A4 / COLUMNS 2");

        rc = ap_rexx_dispatch(app, "ADDBOX TEXT 540 540 4800 900", res, sizeof(res));
        CHECK(rc == AP_REXX_OK && atoi(res) > 0, "ARexx ADDBOX TEXT creates box and returns ID");
        CHECK(ap_rexx_dispatch(app, "BOXFILL NAVY", res, sizeof(res)) == AP_REXX_OK &&
              ap_rexx_dispatch(app, "TEXTCOLOUR WHITE", res, sizeof(res)) == AP_REXX_OK &&
              ap_rexx_dispatch(app, "FONTSIZE 20", res, sizeof(res)) == AP_REXX_OK &&
              ap_rexx_dispatch(app, "STYLE BOLD", res, sizeof(res)) == AP_REXX_OK &&
              ap_rexx_dispatch(app, "ALIGN CENTRE", res, sizeof(res)) == AP_REXX_OK &&
              ap_rexx_dispatch(app, "SETTEXT ARexx Automated Headline", res, sizeof(res)) == AP_REXX_OK,
              "ARexx typography & text styling commands");

        rc = ap_rexx_dispatch(app, "GETTEXT", res, sizeof(res));
        CHECK(rc == AP_REXX_OK && strcmp(res, "ARexx Automated Headline") == 0,
              "ARexx GETTEXT returns updated box text");

        rc = ap_rexx_dispatch(app, "SPELLWORD color", res, sizeof(res));
        CHECK(rc == AP_REXX_WARN && strncmp(res, "ERR:colour", 10) == 0,
              "ARexx SPELLWORD flags US 'color' and suggests 'colour'");
        rc = ap_rexx_dispatch(app, "SPELLWORD colour", res, sizeof(res));
        CHECK(rc == AP_REXX_OK && strcmp(res, "OK") == 0,
              "ARexx SPELLWORD accepts UK 'colour'");

        CHECK(ap_rexx_dispatch(app, "ZOOM 125", res, sizeof(res)) == AP_REXX_OK && strcmp(res, "125") == 0 &&
              ap_rexx_dispatch(app, "DPI 120", res, sizeof(res)) == AP_REXX_OK && app->prefs.dpi == 120 &&
              ap_rexx_dispatch(app, "ASPECT 2:1", res, sizeof(res)) == AP_REXX_OK && app->prefs.aspect_2x == 1,
              "ARexx ZOOM / DPI / ASPECT scaling commands");

        CHECK(ap_rexx_dispatch(app, "EXPORTPDF build/host/rexx_test.pdf DOC", res, sizeof(res)) == AP_REXX_OK &&
              ap_rexx_dispatch(app, "EXPORTDOCX build/host/rexx_test.docx", res, sizeof(res)) == AP_REXX_OK &&
              ap_rexx_dispatch(app, "SAVE build/host/rexx_test.aipg", res, sizeof(res)) == AP_REXX_OK,
              "ARexx EXPORTPDF / EXPORTDOCX / SAVE commands");

        /* Run bundled CreateNewsletter.rexx script end-to-end */
        CHECK(ap_rexx_exec_file(app, "support/Rexx/CreateNewsletter.rexx", err, sizeof(err)) &&
              app->doc.pages[0].box_count == 3 &&
              app->doc.pages[0].boxes[1].next_link_id == app->doc.pages[0].boxes[2].id,
              "Executed CreateNewsletter.rexx macro (3 boxes + linked columns + UK spell audit)");

        CHECK(ap_rexx_dispatch(app, "NO_SUCH_COMMAND", res, sizeof(res)) == AP_REXX_ERROR,
              "Unknown ARexx command returns RC=10 (AP_REXX_ERROR)");

        ap_spell_shutdown();
    }

    fw_fonts_shutdown();
    ap_app_free(app);
    free(app);

    printf("\nResult: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
