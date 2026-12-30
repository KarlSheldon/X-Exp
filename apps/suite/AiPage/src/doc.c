#include "ap.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Utility Helpers ==================== */

size_t fw_strlcpy(char *dst, const char *src, size_t cap)
{
    size_t slen;
    if (!src) src = "";
    slen = strlen(src);
    if (dst && cap > 0) {
        size_t n = slen < cap - 1 ? slen : cap - 1;
        memcpy(dst, src, n);
        dst[n] = '\0';
    }
    return slen;
}

int fw_strcasecmp(const char *a, const char *b)
{
    if (!a) a = "";
    if (!b) b = "";
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

int fw_strncasecmp(const char *a, const char *b, size_t n)
{
    size_t i;
    if (!a) a = "";
    if (!b) b = "";
    for (i = 0; i < n; i++) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb || ca == 0) return ca - cb;
    }
    return 0;
}

uint16_t fw_read_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

uint32_t fw_read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

int32_t fw_read_be32s(const uint8_t *p)
{
    return (int32_t)fw_read_be32(p);
}

void fw_write_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)((v >> 8) & 0xFFU);
    p[1] = (uint8_t)(v & 0xFFU);
}

void fw_write_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xFFU);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8)  & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

static const uint32_t k_palette[AP_COL_COUNT] = {
    0xFF14161AU, /* BLACK */
    0xFFFFFFFFU, /* WHITE */
    0xFF1A3A6CU, /* NAVY */
    0xFFAA1E28U, /* CRIMSON */
    0xFF1C6B3AU, /* FOREST */
    0xFF642882U, /* PURPLE */
    0xFFC86410U, /* AMBER */
    0xFF146E78U, /* TEAL */
    0xFF5A606AU, /* DARKGREY */
    0xFFDCDFE6U, /* LIGHTGREY */
    0xFFFAF6E8U, /* CREAM */
    0xFFE2EEFAU  /* SKY */
};

static const char *const k_palette_names[AP_COL_COUNT] = {
    "Black", "White", "Navy", "Crimson", "Forest", "Purple",
    "Amber", "Teal", "Dark Grey", "Light Grey", "Cream", "Sky"
};

uint32_t ap_color_argb(uint8_t col)
{
    if (col < AP_COL_COUNT) return k_palette[col];
    return 0xFF14161AU;
}

const char *ap_color_name(uint8_t col)
{
    if (col == AP_COL_NONE) return "None";
    if (col < AP_COL_COUNT) return k_palette_names[col];
    return "Black";
}

/* ==================== Preferences ==================== */

void ap_prefs_defaults(ApPrefs *p)
{
    memset(p, 0, sizeof(*p));
    p->tabbed_toolbars = 1; /* Default ON: tabbed toolbars across top */
    p->active_tab      = AP_TAB_TOOLS;
    p->show_tb_file    = 1;
    p->show_tb_tools   = 1;
    p->show_tb_type    = 1;
    p->show_tb_insert  = 1;
    p->show_rulers     = 1;
    p->show_grid       = 1;
    p->show_guides     = 1;
    p->snap_grid       = 0;
    p->grid_dp         = 360; /* 0.5 inch grid */
    p->text_greeking   = 5;
    p->unit            = AP_UNIT_INCH;
    p->dpi             = 96;
    p->live_spell      = 1; /* Live in-work UK English spell checking ON by default */
    p->clip_unit       = 0;
    p->make_backup     = 1;
    fw_strlcpy(p->doc_drawer,  "Documents",    sizeof(p->doc_drawer));
    fw_strlcpy(p->gfx_drawer,  "ClipArt",      sizeof(p->gfx_drawer));
    fw_strlcpy(p->font_drawer, "Fonts",        sizeof(p->font_drawer));
    fw_strlcpy(p->dict_drawer, "Dictionaries", sizeof(p->dict_drawer));
    fw_strlcpy(p->rexx_drawer, "Rexx",         sizeof(p->rexx_drawer));
}

/* ==================== Box & Page Helpers ==================== */

static void page_init_defaults(ApPage *pg)
{
    memset(pg, 0, sizeof(*pg));
    pg->width_dp      = 6120; /* US Letter 8.5" = 612 pt */
    pg->height_dp     = 7920; /* 11.0" = 792 pt */
    pg->margin_l      = 540;  /* 0.75" */
    pg->margin_r      = 540;
    pg->margin_t      = 540;
    pg->margin_b      = 540;
    pg->columns       = 3;
    pg->gutter_dp     = 180;  /* 0.25" */
    pg->show_template = 1;
}

void ap_box_free_contents(ApBox *b)
{
    if (!b) return;
    free(b->text);
    free(b->argb);
    free(b->ilbm_raw);
    b->text = NULL;
    b->text_len = 0;
    b->text_cap = 0;
    b->argb = NULL;
    b->img_w = 0;
    b->img_h = 0;
    b->ilbm_raw = NULL;
    b->ilbm_raw_len = 0;
}

void ap_box_copy_deep(ApBox *dst, const ApBox *src)
{
    ap_box_free_contents(dst);
    *dst = *src;
    dst->text = NULL;
    dst->text_cap = 0;
    dst->argb = NULL;
    dst->ilbm_raw = NULL;

    if (src->text && src->text_len >= 0) {
        int cap = src->text_len + 64;
        dst->text = (char *)malloc((size_t)cap);
        if (dst->text) {
            memcpy(dst->text, src->text, (size_t)src->text_len);
            dst->text[src->text_len] = '\0';
            dst->text_len = src->text_len;
            dst->text_cap = cap;
        } else {
            dst->text_len = 0;
        }
    }
    if (src->argb && src->img_w > 0 && src->img_h > 0) {
        size_t nb = (size_t)src->img_w * (size_t)src->img_h * sizeof(uint32_t);
        dst->argb = (uint32_t *)malloc(nb);
        if (dst->argb) memcpy(dst->argb, src->argb, nb);
        else { dst->img_w = 0; dst->img_h = 0; }
    }
    if (src->ilbm_raw && src->ilbm_raw_len > 0) {
        dst->ilbm_raw = (uint8_t *)malloc(src->ilbm_raw_len);
        if (dst->ilbm_raw) memcpy(dst->ilbm_raw, src->ilbm_raw, src->ilbm_raw_len);
        else dst->ilbm_raw_len = 0;
    }
}

static void page_free(ApPage *pg)
{
    int i;
    if (!pg) return;
    for (i = 0; i < pg->box_count; i++) {
        ap_box_free_contents(&pg->boxes[i]);
    }
    free(pg->boxes);
    pg->boxes = NULL;
    pg->box_count = 0;
    pg->box_cap = 0;
}

static void page_copy_from(ApPage *dst, const ApPage *src, ApDocument *doc)
{
    int i;
    page_free(dst);
    *dst = *src;
    dst->boxes = NULL;
    dst->box_count = 0;
    dst->box_cap = 0;
    if (src->box_count > 0) {
        dst->boxes = (ApBox *)calloc((size_t)src->box_count, sizeof(ApBox));
        if (!dst->boxes) return;
        dst->box_cap = src->box_count;
        for (i = 0; i < src->box_count; i++) {
            ap_box_copy_deep(&dst->boxes[i], &src->boxes[i]);
            if (doc) dst->boxes[i].id = doc->next_box_id++;
            dst->boxes[i].next_link_id = 0;
            dst->boxes[i].prev_link_id = 0;
        }
        dst->box_count = src->box_count;
    }
}

static void init_default_style_tags(ApDocument *doc)
{
    ApStyleTag *t;
    doc->style_tag_count = 6;

    t = &doc->style_tags[0];
    fw_strlcpy(t->name, "Body Text", sizeof(t->name));
    t->attr.font_id = AP_FONT_SOFTSERIF; t->attr.size_pt = 11;
    t->attr.style_flags = 0; t->attr.color = AP_COL_BLACK;
    t->attr.width_pct = 100; t->align = AP_ALIGN_JUSTIFY; t->leading_dp = 140;

    t = &doc->style_tags[1];
    fw_strlcpy(t->name, "Headline", sizeof(t->name));
    t->attr.font_id = AP_FONT_SOFTSANS; t->attr.size_pt = 28;
    t->attr.style_flags = FW_STYLE_BOLD; t->attr.color = AP_COL_NAVY;
    t->attr.width_pct = 100; t->align = AP_ALIGN_LEFT; t->leading_dp = 320;

    t = &doc->style_tags[2];
    fw_strlcpy(t->name, "Subhead", sizeof(t->name));
    t->attr.font_id = AP_FONT_SOFTSANS; t->attr.size_pt = 15;
    t->attr.style_flags = FW_STYLE_BOLD; t->attr.color = AP_COL_CRIMSON;
    t->attr.width_pct = 100; t->align = AP_ALIGN_LEFT; t->leading_dp = 190;

    t = &doc->style_tags[3];
    fw_strlcpy(t->name, "Caption", sizeof(t->name));
    t->attr.font_id = AP_FONT_SOFTSANS; t->attr.size_pt = 9;
    t->attr.style_flags = FW_STYLE_ITALIC; t->attr.color = AP_COL_DARKGREY;
    t->attr.width_pct = 100; t->align = AP_ALIGN_CENTER; t->leading_dp = 115;

    t = &doc->style_tags[4];
    fw_strlcpy(t->name, "Pull Quote", sizeof(t->name));
    t->attr.font_id = AP_FONT_SOFTSERIF; t->attr.size_pt = 14;
    t->attr.style_flags = FW_STYLE_BOLD | FW_STYLE_ITALIC; t->attr.color = AP_COL_NAVY;
    t->attr.width_pct = 100; t->align = AP_ALIGN_CENTER; t->leading_dp = 180;

    t = &doc->style_tags[5];
    fw_strlcpy(t->name, "Byline", sizeof(t->name));
    t->attr.font_id = AP_FONT_SOFTSANS; t->attr.size_pt = 10;
    t->attr.style_flags = FW_STYLE_ITALIC; t->attr.color = AP_COL_DARKGREY;
    t->attr.width_pct = 100; t->align = AP_ALIGN_LEFT; t->leading_dp = 130;
}

/* ==================== Document Lifecycle ==================== */

void ap_doc_init(ApDocument *doc)
{
    memset(doc, 0, sizeof(*doc));
    fw_strlcpy(doc->filename, "Untitled.aipg", sizeof(doc->filename));
    doc->next_box_id = 1;
    doc->sel_anchor = -1;
    page_init_defaults(&doc->pages[0]);
    page_init_defaults(&doc->tmpl_odd);
    page_init_defaults(&doc->tmpl_even);
    doc->page_count = 1;
    doc->cur_page = 0;
    init_default_style_tags(doc);
}

void ap_doc_free(ApDocument *doc)
{
    int i;
    if (!doc) return;
    for (i = 0; i < doc->page_count; i++) page_free(&doc->pages[i]);
    page_free(&doc->tmpl_odd);
    page_free(&doc->tmpl_even);
    free(doc->clip_text);
    doc->clip_text = NULL;
    doc->clip_text_len = 0;
    ap_box_free_contents(&doc->clip_box);
    doc->clip_has_box = 0;
    for (i = 0; i < doc->undo_count; i++) {
        free(doc->undo[i].data);
        doc->undo[i].data = NULL;
    }
    doc->undo_count = 0;
}

void ap_doc_reset(ApDocument *doc)
{
    ap_doc_free(doc);
    ap_doc_init(doc);
}

/* Create a crisp procedural Amiga Boing/DTP sample emblem for the welcome publication */
static void make_sample_emblem(ApBox *b)
{
    int w = 160, h = 110, x, y;
    uint32_t *px = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!px) return;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            /* Subtle blue-to-slate studio gradient */
            uint32_t r = (uint32_t)(24 + (y * 30) / h);
            uint32_t g = (uint32_t)(46 + (y * 55) / h);
            uint32_t bl = (uint32_t)(88 + (y * 90) / h);
            uint32_t col = 0xFF000000U | (r << 16) | (g << 8) | bl;
            /* Perspective grid floor */
            if (y > 76 && ((y % 8 == 0) || ((x + (y - 76)) % 16 == 0))) {
                col = 0xFF5E88B8U;
            }
            /* Classic Amiga checkered sphere */
            int dx = x - 80, dy = y - 48;
            int d2 = dx * dx + dy * dy;
            if (d2 <= 34 * 34) {
                int gx = (dx + 40) / 11;
                int gy = (dy + 40) / 11;
                int is_red = ((gx + gy) & 1) == 0;
                int shade = 255 - (dx * dx + dy * dy) / 14;
                if (shade < 110) shade = 110;
                if (shade > 255) shade = 255;
                if (is_red) {
                    col = 0xFF000000U | ((uint32_t)((220 * shade) / 255) << 16) |
                          ((uint32_t)((36 * shade) / 255) << 8) | (uint32_t)((40 * shade) / 255);
                } else {
                    col = 0xFF000000U | ((uint32_t)((245 * shade) / 255) << 16) |
                          ((uint32_t)((245 * shade) / 255) << 8) | (uint32_t)((248 * shade) / 255);
                }
            }
            px[y * w + x] = col;
        }
    }
    b->argb = px;
    b->img_w = w;
    b->img_h = h;
    fw_ilbm_encode(px, w, h, &b->ilbm_raw, &b->ilbm_raw_len);
    fw_strlcpy(b->caption, "Amiga 68060 Graphics Engine", sizeof(b->caption));
}

void ap_doc_populate_sample(ApDocument *doc)
{
    ApPage *pg;
    ApBox *mast, *rule, *col1, *col2, *gfx, *quote, *footer;
    ap_doc_reset(doc);
    fw_strlcpy(doc->filename, "AiPage_Newsletter.aipg", sizeof(doc->filename));
    pg = &doc->pages[0];

    /* Masthead banner */
    mast = ap_page_add_box(doc, pg, AP_BOX_TEXT, 540, 540, 5040, 820);
    if (mast) {
        mast->fill_col = AP_COL_NAVY;
        mast->border_w = 10;
        mast->border_col = AP_COL_BLACK;
        mast->pad_dp = 80;
        mast->attr.font_id = AP_FONT_SOFTSANS;
        mast->attr.size_pt = 28;
        mast->attr.style_flags = FW_STYLE_BOLD;
        mast->attr.color = AP_COL_WHITE;
        mast->align = AP_ALIGN_CENTER;
        mast->leading_dp = 310;
        mast->style_tag = 1;
        ap_box_set_text(mast, "THE AMIGA PUBLISHER\nAiPage 2.0 Desktop Publishing for MC68060", -1);
    }

    /* Accent rule */
    rule = ap_page_add_box(doc, pg, AP_BOX_LINE, 540, 1460, 5040, 0);
    if (rule) {
        rule->border_w = 20;
        rule->border_col = AP_COL_CRIMSON;
    }

    /* Lead story — Column 1 (linked to Column 2) */
    col1 = ap_page_add_box(doc, pg, AP_BOX_TEXT, 540, 1620, 2400, 4200);
    if (col1) {
        col1->border_w = 5;
        col1->border_col = AP_COL_LIGHTGREY;
        col1->fill_col = AP_COL_WHITE;
        col1->pad_dp = 60;
        ap_box_apply_style_tag(doc, col1, 0);
        ap_box_set_text(col1,
            "PROFESSIONAL PAGE LAYOUT REBORN\n\n"
            "AiPage 2.0 brings classic Gold Disk Professional Page 2 desktop publishing "
            "to the Motorola 68060 Amiga with modern tabbed top toolbars, native Intuition "
            "and Workbench fonts, TrueType, OpenType, and Compugraphic Intellifont outlines.\n\n"
            "Create multi-column newsletters, brochures, and magazines using precision text "
            "blocks, linked story frames, vector rules, and DataTypes-powered graphics. "
            "Double-click any text block or select the Text tool to edit copy directly on "
            "the page with live word wrap and frame overflow.\n\n"
            "When your publication is ready for press or sharing, export the whole document, "
            "current sheet, or selected frame directly to PDF 1.4, save as Microsoft Word "
            "(.docx) or RTF, or archive in native IFF FORM AIPG format.",
            -1);
    }

    /* Graphic box — top right */
    gfx = ap_page_add_box(doc, pg, AP_BOX_GRAPHIC, 3120, 1620, 2460, 1780);
    if (gfx) {
        gfx->border_w = 10;
        gfx->border_col = AP_COL_NAVY;
        gfx->fill_col = AP_COL_SKY;
        gfx->wrap_around = 1;
        make_sample_emblem(gfx);
    }

    /* Pull quote callout */
    quote = ap_page_add_box(doc, pg, AP_BOX_TEXT, 3120, 3540, 2460, 960);
    if (quote) {
        quote->fill_col = AP_COL_CREAM;
        quote->border_w = 15;
        quote->border_col = AP_COL_AMBER;
        quote->pad_dp = 70;
        ap_box_apply_style_tag(doc, quote, 4);
        ap_box_set_text(quote,
            "\"TrueType, OpenType, Intellifont, and Workbench fonts — unified in one 68060 DTP studio.\"",
            -1);
    }

    /* Column 2 — linked continuation / sidebar */
    col2 = ap_page_add_box(doc, pg, AP_BOX_TEXT, 3120, 4640, 2460, 1180);
    if (col2) {
        col2->fill_col = AP_COL_SKY;
        col2->border_w = 8;
        col2->border_col = AP_COL_NAVY;
        col2->pad_dp = 60;
        ap_box_apply_style_tag(doc, col2, 0);
        ap_box_set_text(col2,
            "KEY FEATURES:\n"
            "- Tabbed top toolbars (File, Tools, Type, Insert)\n"
            "- Amiga IFF Clipboard (FTXT & ILBM, units 0-9)\n"
            "- DataTypes import & export (PNG/BMP/GIF/ILBM)\n"
            "- PDF 1.4 (Doc / Sheet / Selection) & Word .docx",
            -1);
    }

    /* Footer box on Odd Template */
    footer = ap_page_add_box(doc, &doc->tmpl_odd, AP_BOX_TEXT, 540, 7100, 5040, 320);
    if (footer) {
        footer->border_w = 0;
        footer->fill_col = AP_COL_NONE;
        ap_box_apply_style_tag(doc, footer, 3);
        ap_box_set_text(footer, "AiPage 2.0  |  Amiga 68060 Desktop Publishing  |  Page %P", -1);
    }

    doc->sel_box_id = col1 ? col1->id : 0;
    doc->modified = 0;
}

static int find_first_font_by_kind_or_name(int kind, const char *substr, int fallback)
{
    int i, cnt = fw_fonts_count();
    if (substr && substr[0]) {
        for (i = 0; i < cnt; i++) {
            FwFontInfo fi;
            if (fw_fonts_get_info(i, &fi) && fi.kind == kind && strstr(fi.name, substr)) {
                return i;
            }
        }
    }
    for (i = 0; i < cnt; i++) {
        FwFontInfo fi;
        if (fw_fonts_get_info(i, &fi) && fi.kind == kind) return i;
    }
    return fallback;
}

static int find_otf_variant(int want_bold, int want_obl, int fallback)
{
    int i, cnt = fw_fonts_count();
    for (i = 0; i < cnt; i++) {
        FwFontInfo fi;
        if (fw_fonts_get_info(i, &fi) && fi.kind == FW_FONTTYPE_OPENTYPE) {
            int is_b = (strstr(fi.name, "Bold") != NULL || strstr(fi.path, "Bold") != NULL);
            int is_o = (strstr(fi.name, "Oblique") != NULL || strstr(fi.name, "Italic") != NULL ||
                        strstr(fi.path, "Oblique") != NULL || strstr(fi.path, "Italic") != NULL);
            if (is_b == want_bold && is_o == want_obl) return i;
        }
    }
    return find_first_font_by_kind_or_name(FW_FONTTYPE_OPENTYPE, NULL, fallback);
}

void ap_doc_populate_otf_showcase(ApDocument *doc)
{
    ApPage *pg, *pg2;
    ApBox *mast, *rule, *col1, *col2, *gfx, *quote, *spec, *footer, *p2h, *p2b;
    int f_otf_reg  = find_otf_variant(0, 0, AP_FONT_SOFTSANS);
    int f_otf_bold = find_otf_variant(1, 0, f_otf_reg);
    int f_otf_obl  = find_otf_variant(0, 1, f_otf_reg);
    int f_ttf_ser  = find_first_font_by_kind_or_name(FW_FONTTYPE_TRUETYPE, "Serif", AP_FONT_SOFTSERIF);
    int f_ttf_sans = find_first_font_by_kind_or_name(FW_FONTTYPE_TRUETYPE, "Sans", f_otf_reg);

    ap_doc_reset(doc);
    fw_strlcpy(doc->filename, "OpenType_Showcase.aipg", sizeof(doc->filename));
    pg = &doc->pages[0];

    /* Masthead banner in OpenType CFF Bold */
    mast = ap_page_add_box(doc, pg, AP_BOX_TEXT, 540, 500, 5040, 860);
    if (mast) {
        mast->fill_col = AP_COL_NAVY;
        mast->border_w = 12;
        mast->border_col = AP_COL_BLACK;
        mast->pad_dp = 80;
        mast->attr.font_id = (uint8_t)f_otf_bold;
        mast->attr.size_pt = 22;
        mast->attr.style_flags = FW_STYLE_BOLD;
        mast->attr.color = AP_COL_WHITE;
        mast->align = AP_ALIGN_CENTER;
        mast->leading_dp = 290;
        mast->style_tag = 1;
        ap_box_set_text(mast, "OPENTYPE CFF & ENHANCED SCALING\nAiPage 2.0 Publication Edition (Amiga 68060)", -1);
    }

    /* Crimson divider rule */
    rule = ap_page_add_box(doc, pg, AP_BOX_LINE, 540, 1460, 5040, 0);
    if (rule) {
        rule->border_w = 20;
        rule->border_col = AP_COL_CRIMSON;
    }

    /* Left Column: OpenType CFF body text */
    col1 = ap_page_add_box(doc, pg, AP_BOX_TEXT, 540, 1620, 2440, 4240);
    if (col1) {
        col1->border_w = 6;
        col1->border_col = AP_COL_LIGHTGREY;
        col1->fill_col = AP_COL_WHITE;
        col1->pad_dp = 70;
        col1->attr.font_id = (uint8_t)f_otf_reg;
        col1->attr.size_pt = 11;
        col1->attr.color = AP_COL_BLACK;
        col1->align = AP_ALIGN_LEFT;
        col1->leading_dp = 145;
        ap_box_set_text(col1,
            "OPENTYPE CFF TYPOGRAPHY\n\n"
            "This publication is typeset with native OpenType CFF (.otf) cubic Bezier "
            "outlines rendered through AiPage's pure-integer 4x4 supersampled scanline "
            "rasterizer on the Motorola 68060.\n\n"
            "ENHANCED DISPLAY SCALING\n\n"
            "Work seamlessly at 25% to 400% zoom, Fit Page Width (FW), Fit Whole Page (FP), "
            "or Fit Selection (FS) with DPI-aware X/Y scaling (72/96/120/144 DPI) and "
            "automatic Amiga AGA 2:1 non-laced pixel aspect correction.\n\n"
            "Embedded graphics scale with pure-integer 16.8 fixed-point bilinear filtering "
            "for razor-sharp previews without FPU inner-loop stalls.",
            -1);
    }

    /* Right Top: Bilinear-scaled graphic frame */
    gfx = ap_page_add_box(doc, pg, AP_BOX_GRAPHIC, 3140, 1620, 2440, 1760);
    if (gfx) {
        gfx->border_w = 10;
        gfx->border_col = AP_COL_NAVY;
        gfx->fill_col = AP_COL_SKY;
        gfx->wrap_around = 1;
        make_sample_emblem(gfx);
    }

    /* Right Middle: OpenType Oblique Pull Quote */
    quote = ap_page_add_box(doc, pg, AP_BOX_TEXT, 3140, 3520, 2440, 1020);
    if (quote) {
        quote->fill_col = AP_COL_CREAM;
        quote->border_w = 15;
        quote->border_col = AP_COL_AMBER;
        quote->pad_dp = 70;
        quote->attr.font_id = (uint8_t)f_otf_obl;
        quote->attr.size_pt = 13;
        quote->attr.style_flags = FW_STYLE_ITALIC;
        quote->attr.color = AP_COL_NAVY;
        quote->align = AP_ALIGN_CENTER;
        quote->leading_dp = 175;
        quote->style_tag = 4;
        ap_box_set_text(quote,
            "\"OpenType CFF, TrueType, Intellifont, and Workbench fonts scaled crisply at any DPI.\"",
            -1);
    }

    /* Right Bottom: Font & Scaling Spec Box */
    col2 = ap_page_add_box(doc, pg, AP_BOX_TEXT, 3140, 4680, 2440, 1180);
    if (col2) {
        col2->fill_col = AP_COL_SKY;
        col2->border_w = 8;
        col2->border_col = AP_COL_NAVY;
        col2->pad_dp = 65;
        col2->attr.font_id = (uint8_t)f_ttf_ser;
        col2->attr.size_pt = 10;
        col2->attr.color = AP_COL_BLACK;
        col2->align = AP_ALIGN_LEFT;
        col2->leading_dp = 135;
        ap_box_set_text(col2,
            "ACTIVE FONTS & SCALING:\n"
            "- Headline: OpenType CFF Bold (26pt)\n"
            "- Body: OpenType CFF Regular (11pt)\n"
            "- Quote: OpenType CFF Oblique (13pt)\n"
            "- Display: 120 DPI / 16.8 Bilinear",
            -1);
    }

    /* Bottom Specimen Strip in TrueType Sans */
    spec = ap_page_add_box(doc, pg, AP_BOX_TEXT, 540, 6020, 5040, 660);
    if (spec) {
        spec->fill_col = AP_COL_LIGHTGREY;
        spec->border_w = 8;
        spec->border_col = AP_COL_DARKGREY;
        spec->pad_dp = 60;
        spec->attr.font_id = (uint8_t)f_ttf_sans;
        spec->attr.size_pt = 11;
        spec->attr.color = AP_COL_BLACK;
        spec->align = AP_ALIGN_CENTER;
        spec->leading_dp = 150;
        ap_box_set_text(spec,
            "Unified Amiga Typography: [OTF] OpenType CFF + [TTF] TrueType + [IF] Intellifont + [WB] Intuition Fonts\n"
            "Export Whole Document, Current Sheet, or Selected Box to PDF 1.4 or Microsoft Word (.docx)",
            -1);
    }

    /* Footer on Odd Template */
    footer = ap_page_add_box(doc, &doc->tmpl_odd, AP_BOX_TEXT, 540, 7120, 5040, 320);
    if (footer) {
        footer->border_w = 0;
        footer->fill_col = AP_COL_NONE;
        footer->attr.font_id = (uint8_t)f_otf_reg;
        footer->attr.size_pt = 9;
        footer->attr.color = AP_COL_DARKGREY;
        footer->align = AP_ALIGN_CENTER;
        ap_box_set_text(footer, "AiPage 2.0  |  OpenType CFF & Enhanced Scaling Showcase  |  Page %P", -1);
    }

    /* Page 2: Continuation sheet */
    if (ap_doc_add_page(doc, 0, 1) == 1) {
        pg2 = &doc->pages[1];
        p2h = ap_page_add_box(doc, pg2, AP_BOX_TEXT, 540, 540, 5040, 520);
        if (p2h) {
            p2h->fill_col = AP_COL_CREAM;
            p2h->border_w = 10;
            p2h->border_col = AP_COL_NAVY;
            p2h->pad_dp = 60;
            p2h->attr.font_id = (uint8_t)f_otf_bold;
            p2h->attr.size_pt = 20;
            p2h->attr.style_flags = FW_STYLE_BOLD;
            p2h->attr.color = AP_COL_NAVY;
            ap_box_set_text(p2h, "Page 2: Multi-Page Template & Scaling Reference", -1);
        }
        p2b = ap_page_add_box(doc, pg2, AP_BOX_TEXT, 540, 1200, 5040, 3600);
        if (p2b) {
            p2b->border_w = 6;
            p2b->border_col = AP_COL_LIGHTGREY;
            p2b->fill_col = AP_COL_WHITE;
            p2b->pad_dp = 80;
            p2b->attr.font_id = (uint8_t)f_otf_reg;
            p2b->attr.size_pt = 12;
            p2b->attr.color = AP_COL_BLACK;
            p2b->leading_dp = 165;
            ap_box_set_text(p2b,
                "This second page demonstrates Odd/Even template inheritance and consistent "
                "OpenType CFF typography across multi-page publications.\n\n"
                "Try switching between 72 DPI, 96 DPI, 120 DPI, 144 DPI, and AGA 2:1 Aspect "
                "Ratio using the clickable DPI badge in the bottom-right status bar, or press "
                "FW / FP / FS to fit the page width, whole sheet, or active selection.",
                -1);
        }
    }

    doc->cur_page = 0;
    doc->sel_box_id = col1 ? col1->id : 0;
    doc->modified = 0;
}

ApPage *ap_doc_active_page(ApDocument *doc)
{
    if (!doc) return NULL;
    if (doc->edit_template == 1) return &doc->tmpl_odd;
    if (doc->edit_template == 2) return &doc->tmpl_even;
    if (doc->cur_page < 0) doc->cur_page = 0;
    if (doc->cur_page >= doc->page_count) doc->cur_page = doc->page_count - 1;
    return &doc->pages[doc->cur_page];
}

const ApPage *ap_doc_active_page_c(const ApDocument *doc)
{
    if (!doc) return NULL;
    if (doc->edit_template == 1) return &doc->tmpl_odd;
    if (doc->edit_template == 2) return &doc->tmpl_even;
    int idx = doc->cur_page;
    if (idx < 0) idx = 0;
    if (idx >= doc->page_count) idx = doc->page_count - 1;
    return &doc->pages[idx];
}

int ap_doc_add_page(ApDocument *doc, int after_idx, int from_template)
{
    int i, ins;
    if (!doc || doc->page_count >= AP_MAX_PAGES) return -1;
    ins = after_idx + 1;
    if (ins < 0) ins = 0;
    if (ins > doc->page_count) ins = doc->page_count;

    for (i = doc->page_count; i > ins; i--) {
        doc->pages[i] = doc->pages[i - 1];
    }
    memset(&doc->pages[ins], 0, sizeof(ApPage));
    page_init_defaults(&doc->pages[ins]);
    if (doc->page_count > 0) {
        ApPage *ref = &doc->pages[ins > 0 ? ins - 1 : 0];
        doc->pages[ins].width_dp  = ref->width_dp;
        doc->pages[ins].height_dp = ref->height_dp;
        doc->pages[ins].margin_l  = ref->margin_l;
        doc->pages[ins].margin_r  = ref->margin_r;
        doc->pages[ins].margin_t  = ref->margin_t;
        doc->pages[ins].margin_b  = ref->margin_b;
        doc->pages[ins].columns   = ref->columns;
        doc->pages[ins].gutter_dp = ref->gutter_dp;
    }
    if (from_template) {
        const ApPage *tmpl = ((ins + 1) & 1) ? &doc->tmpl_odd : &doc->tmpl_even;
        if (tmpl->box_count > 0) {
            page_copy_from(&doc->pages[ins], tmpl, doc);
        }
    }
    doc->page_count++;
    doc->cur_page = ins;
    doc->edit_template = 0;
    doc->sel_box_id = 0;
    doc->text_edit_active = 0;
    doc->modified = 1;
    return ins;
}

int ap_doc_delete_page(ApDocument *doc, int idx)
{
    int i;
    if (!doc || doc->page_count <= 1 || idx < 0 || idx >= doc->page_count) return 0;
    page_free(&doc->pages[idx]);
    for (i = idx; i < doc->page_count - 1; i++) {
        doc->pages[i] = doc->pages[i + 1];
    }
    doc->page_count--;
    memset(&doc->pages[doc->page_count], 0, sizeof(ApPage));
    if (doc->cur_page >= doc->page_count) doc->cur_page = doc->page_count - 1;
    doc->sel_box_id = 0;
    doc->text_edit_active = 0;
    doc->modified = 1;
    return 1;
}

void ap_doc_make_template(ApDocument *doc, int odd_even)
{
    const ApPage *src;
    ApPage *dst;
    if (!doc) return;
    src = &doc->pages[doc->cur_page];
    dst = (odd_even == 2) ? &doc->tmpl_even : &doc->tmpl_odd;
    page_copy_from(dst, src, doc);
    doc->modified = 1;
}

/* ==================== Box Manipulation ==================== */

ApBox *ap_page_add_box(ApDocument *doc, ApPage *pg, uint8_t type,
                       int32_t x, int32_t y, int32_t w, int32_t h)
{
    ApBox *b;
    if (!doc || !pg) return NULL;
    if (pg->box_count >= pg->box_cap) {
        int ncap = pg->box_cap ? pg->box_cap * 2 : 16;
        ApBox *nb = (ApBox *)realloc(pg->boxes, (size_t)ncap * sizeof(ApBox));
        if (!nb) return NULL;
        pg->boxes = nb;
        pg->box_cap = ncap;
    }
    b = &pg->boxes[pg->box_count++];
    memset(b, 0, sizeof(*b));
    b->id          = doc->next_box_id++;
    b->type        = type;
    b->x           = x;
    b->y           = y;
    b->w           = w;
    b->h           = h;
    b->border_w    = (type == AP_BOX_LINE) ? 15 : 8;
    b->border_col  = AP_COL_BLACK;
    b->fill_col    = (type == AP_BOX_TEXT || type == AP_BOX_GRAPHIC) ? AP_COL_WHITE :
                     (type == AP_BOX_LINE ? AP_COL_NONE : AP_COL_LIGHTGREY);
    b->pad_dp      = 50;
    b->attr.font_id     = AP_FONT_SOFTSERIF;
    b->attr.size_pt     = 12;
    b->attr.style_flags = 0;
    b->attr.color       = AP_COL_BLACK;
    b->attr.width_pct   = 100;
    b->align            = AP_ALIGN_LEFT;
    b->leading_dp       = 0;
    b->scale_mode       = AP_IMG_FIT;
    if (type == AP_BOX_TEXT) {
        ap_box_set_text(b, "", 0);
    }
    doc->modified = 1;
    return b;
}

ApBox *ap_page_find_box(ApPage *pg, uint32_t id, int *out_idx)
{
    int i;
    if (!pg || id == 0) return NULL;
    for (i = 0; i < pg->box_count; i++) {
        if (pg->boxes[i].id == id) {
            if (out_idx) *out_idx = i;
            return &pg->boxes[i];
        }
    }
    return NULL;
}

ApBox *ap_doc_selected_box(ApDocument *doc)
{
    if (!doc || doc->sel_box_id == 0) return NULL;
    return ap_page_find_box(ap_doc_active_page(doc), doc->sel_box_id, NULL);
}

int ap_box_set_text(ApBox *b, const char *txt, int len)
{
    int cap;
    char *nb;
    if (!b) return 0;
    if (!txt) txt = "";
    if (len < 0) len = (int)strlen(txt);
    cap = len + 64;
    if (!b->text || b->text_cap < cap) {
        nb = (char *)realloc(b->text, (size_t)cap);
        if (!nb) return 0;
        b->text = nb;
        b->text_cap = cap;
    }
    if (len > 0) memcpy(b->text, txt, (size_t)len);
    b->text[len] = '\0';
    b->text_len = len;
    return 1;
}

int ap_box_insert_text(ApBox *b, int pos, const char *txt, int len)
{
    int nlen, cap;
    char *nb;
    if (!b || !txt) return 0;
    if (len < 0) len = (int)strlen(txt);
    if (len <= 0) return 1;
    if (pos < 0) pos = 0;
    if (pos > b->text_len) pos = b->text_len;
    nlen = b->text_len + len;
    if (!b->text || b->text_cap <= nlen) {
        cap = nlen + 128;
        nb = (char *)realloc(b->text, (size_t)cap);
        if (!nb) return 0;
        b->text = nb;
        b->text_cap = cap;
    }
    memmove(b->text + pos + len, b->text + pos, (size_t)(b->text_len - pos + 1));
    memcpy(b->text + pos, txt, (size_t)len);
    b->text_len = nlen;
    return 1;
}

void ap_box_delete_range(ApBox *b, int pos, int len)
{
    if (!b || !b->text || len <= 0) return;
    if (pos < 0) pos = 0;
    if (pos >= b->text_len) return;
    if (pos + len > b->text_len) len = b->text_len - pos;
    memmove(b->text + pos, b->text + pos + len, (size_t)(b->text_len - pos - len + 1));
    b->text_len -= len;
}

int ap_page_delete_box(ApPage *pg, uint32_t id)
{
    int idx = -1, i;
    ApBox *b = ap_page_find_box(pg, id, &idx);
    if (!b || idx < 0) return 0;
    /* Break any link references on this page */
    for (i = 0; i < pg->box_count; i++) {
        if (pg->boxes[i].next_link_id == id) pg->boxes[i].next_link_id = 0;
        if (pg->boxes[i].prev_link_id == id) pg->boxes[i].prev_link_id = 0;
    }
    ap_box_free_contents(b);
    for (i = idx; i < pg->box_count - 1; i++) {
        pg->boxes[i] = pg->boxes[i + 1];
    }
    pg->box_count--;
    return 1;
}

int ap_page_bring_to_front(ApPage *pg, uint32_t id)
{
    int idx = -1, i;
    ApBox tmp;
    if (!ap_page_find_box(pg, id, &idx) || idx < 0 || idx >= pg->box_count - 1) return 0;
    tmp = pg->boxes[idx];
    for (i = idx; i < pg->box_count - 1; i++) pg->boxes[i] = pg->boxes[i + 1];
    pg->boxes[pg->box_count - 1] = tmp;
    return 1;
}

int ap_page_send_to_back(ApPage *pg, uint32_t id)
{
    int idx = -1, i;
    ApBox tmp;
    if (!ap_page_find_box(pg, id, &idx) || idx <= 0) return 0;
    tmp = pg->boxes[idx];
    for (i = idx; i > 0; i--) pg->boxes[i] = pg->boxes[i - 1];
    pg->boxes[0] = tmp;
    return 1;
}

ApBox *ap_page_clone_box(ApDocument *doc, ApPage *pg, uint32_t id)
{
    int idx = -1;
    ApBox *src, *dst;
    ApBox copy;
    src = ap_page_find_box(pg, id, &idx);
    if (!src) return NULL;
    memset(&copy, 0, sizeof(copy));
    ap_box_copy_deep(&copy, src);
    dst = ap_page_add_box(doc, pg, copy.type, copy.x + 180, copy.y + 180, copy.w, copy.h);
    if (!dst) { ap_box_free_contents(&copy); return NULL; }
    {
        uint32_t new_id = dst->id;
        ap_box_free_contents(dst);
        *dst = copy;
        dst->id = new_id;
        dst->x += 180;
        dst->y += 180;
        dst->next_link_id = 0;
        dst->prev_link_id = 0;
    }
    doc->sel_box_id = dst->id;
    doc->modified = 1;
    return dst;
}

int ap_doc_link_boxes(ApDocument *doc, uint32_t from_id, uint32_t to_id)
{
    ApPage *pg = ap_doc_active_page(doc);
    ApBox *a, *b;
    if (!pg || from_id == 0 || to_id == 0 || from_id == to_id) return 0;
    a = ap_page_find_box(pg, from_id, NULL);
    b = ap_page_find_box(pg, to_id, NULL);
    if (!a || !b || a->type != AP_BOX_TEXT || b->type != AP_BOX_TEXT) return 0;
    a->next_link_id = to_id;
    b->prev_link_id = from_id;
    doc->modified = 1;
    return 1;
}

void ap_doc_unlink_box(ApDocument *doc, uint32_t id)
{
    ApPage *pg = ap_doc_active_page(doc);
    ApBox *b = ap_page_find_box(pg, id, NULL);
    if (!b) return;
    if (b->next_link_id) {
        ApBox *nx = ap_page_find_box(pg, b->next_link_id, NULL);
        if (nx) nx->prev_link_id = 0;
        b->next_link_id = 0;
    }
    if (b->prev_link_id) {
        ApBox *pv = ap_page_find_box(pg, b->prev_link_id, NULL);
        if (pv) pv->next_link_id = 0;
        b->prev_link_id = 0;
    }
    doc->modified = 1;
}

void ap_box_apply_style_tag(ApDocument *doc, ApBox *b, int tag_idx)
{
    const ApStyleTag *t;
    if (!doc || !b || tag_idx < 0 || tag_idx >= doc->style_tag_count) return;
    t = &doc->style_tags[tag_idx];
    b->attr = t->attr;
    b->align = t->align;
    b->leading_dp = t->leading_dp;
    b->tracking_dp = t->tracking_dp;
    b->style_tag = (uint8_t)tag_idx;
    doc->modified = 1;
}

/* ==================== Undo Stack ==================== */

void ap_doc_push_undo(ApDocument *doc)
{
    uint8_t *buf = NULL;
    size_t len = 0;
    int i;
    if (!doc) return;
    if (!ap_aipg_serialize(doc, &buf, &len)) return;
    if (doc->undo_count >= AP_MAX_UNDO) {
        free(doc->undo[0].data);
        for (i = 0; i < AP_MAX_UNDO - 1; i++) doc->undo[i] = doc->undo[i + 1];
        doc->undo_count = AP_MAX_UNDO - 1;
    }
    doc->undo[doc->undo_count].data = buf;
    doc->undo[doc->undo_count].len = len;
    doc->undo[doc->undo_count].cur_page = doc->cur_page;
    doc->undo[doc->undo_count].sel_box_id = doc->sel_box_id;
    doc->undo_count++;
}

int ap_doc_undo(ApDocument *doc)
{
    ApUndoSlot slot;
    ApUndoSlot saved_undo[AP_MAX_UNDO];
    int saved_cnt;
    char saved_fn[256];
    if (!doc || doc->undo_count <= 0) return 0;
    slot = doc->undo[--doc->undo_count];
    /* Preserve remaining undo stack and filename across deserialize */
    saved_cnt = doc->undo_count;
    memcpy(saved_undo, doc->undo, (size_t)saved_cnt * sizeof(ApUndoSlot));
    fw_strlcpy(saved_fn, doc->filename, sizeof(saved_fn));
    doc->undo_count = 0;

    if (!ap_aipg_deserialize(doc, slot.data, slot.len)) {
        memcpy(doc->undo, saved_undo, (size_t)saved_cnt * sizeof(ApUndoSlot));
        doc->undo_count = saved_cnt;
        free(slot.data);
        return 0;
    }
    free(slot.data);
    memcpy(doc->undo, saved_undo, (size_t)saved_cnt * sizeof(ApUndoSlot));
    doc->undo_count = saved_cnt;
    fw_strlcpy(doc->filename, saved_fn, sizeof(doc->filename));
    doc->cur_page = slot.cur_page;
    if (doc->cur_page >= doc->page_count) doc->cur_page = doc->page_count - 1;
    doc->sel_box_id = slot.sel_box_id;
    doc->text_edit_active = 0;
    doc->modified = 1;
    return 1;
}
