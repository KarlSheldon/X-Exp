#include "fw.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Portable string helpers */
char *fw_strdup(const char *s)
{
    size_t n;
    char *p;
    if (!s) return NULL;
    n = strlen(s);
    p = (char *)malloc(n + 1);
    if (p) memcpy(p, s, n + 1);
    return p;
}

int fw_strcasecmp(const char *a, const char *b)
{
    unsigned char ca, cb;
    if (!a) return b ? -1 : 0;
    if (!b) return 1;
    while (*a && *b) {
        ca = (unsigned char)tolower((unsigned char)*a);
        cb = (unsigned char)tolower((unsigned char)*b);
        if (ca != cb) return (int)ca - (int)cb;
        a++;
        b++;
    }
    return (int)tolower((unsigned char)*a) - (int)tolower((unsigned char)*b);
}

int fw_strncasecmp(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        unsigned char ca = (unsigned char)tolower((unsigned char)a[i]);
        unsigned char cb = (unsigned char)tolower((unsigned char)b[i]);
        if (ca != cb) return (int)ca - (int)cb;
        if (ca == 0) return 0;
    }
    return 0;
}

void fw_strlcpy(char *dst, const char *src, size_t cap)
{
    size_t n;
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

uint32_t fw_color_argb(int color_idx)
{
    static const uint32_t pal[FW_COL_COUNT] = {
        0xFF101010U, /* Black */
        0xFF1C4E9AU, /* Blue */
        0xFFB82828U, /* Red */
        0xFF1E7838U, /* Green */
        0xFF6C3090U, /* Purple */
        0xFFC86818U, /* Orange */
        0xFF686C74U, /* Grey */
        0xFFFFFFFFU  /* White */
    };
    if (color_idx < 0 || color_idx >= FW_COL_COUNT) return pal[0];
    return pal[color_idx];
}

const char *fw_font_name(int font_id)
{
    return fw_fonts_name(font_id);
}

const char *fw_section_name(int sec_idx)
{
    switch (sec_idx) {
        case FW_SEC_BODY:    return "Main (Body)";
        case FW_SEC_LMASTER: return "L-Master";
        case FW_SEC_RMASTER: return "R-Master";
        case FW_SEC_HEADER:  return "Header";
        case FW_SEC_FOOTER:  return "Footer";
        default:             return "Main (Body)";
    }
}

void fw_default_attr(FwTextAttr *a)
{
    memset(a, 0, sizeof(*a));
    a->font_id     = FW_FONT_SOFTSERIF;
    a->size_pt     = 12;
    a->leading_pt  = 0;
    a->style_flags = 0;
    a->position    = FW_POS_NORMAL;
    a->width_pct   = 100;
    a->case_mode   = FW_CASE_NORMAL;
    a->color_idx   = FW_COL_BLACK;
    a->oblique_pct = 15;
}

void fw_default_page_setup(FwPageSetup *s)
{
    memset(s, 0, sizeof(*s));
    s->page_w         = 6120; /* US Letter 8.5 in. */
    s->page_h         = 7920; /* US Letter 11.0 in. */
    s->landscape      = 0;
    s->columns        = 1;
    s->title_page     = 0;
    s->facing_pages   = 0;
    s->margin_top     = 540;  /* 0.75 in. */
    s->margin_bottom  = 540;
    s->margin_left    = 540;
    s->margin_right   = 540;
    s->header_h       = 300;
    s->footer_h       = 300;
    s->col_gap        = 240;
    s->first_page_num = 1;
}

void fw_default_para_fmt(FwParaFmt *fmt, const FwPageSetup *setup)
{
    int32_t content_w = setup ? (setup->page_w - setup->margin_left - setup->margin_right) : 5040;
    if (content_w < 1440) content_w = 1440;
    memset(fmt, 0, sizeof(*fmt));
    fmt->left_margin   = 0;
    fmt->right_margin  = content_w;
    fmt->first_indent  = 0;
    fmt->hot_zone      = 360; /* 0.5 in. */
    fmt->align         = FW_ALIGN_LEFT;
    fmt->spacing       = FW_SPACE_SINGLE;
    fmt->hyphen_on     = 0;
    fmt->page_break_before = 0;
    fmt->style_id      = 0;
    fmt->outline_level = 0;
    fmt->tab_count     = 0;
}

void fw_default_prefs(FwPrefs *p)
{
    memset(p, 0, sizeof(*p));
    p->units           = FW_UNIT_INCH;
    p->ruler_mode      = 2; /* Top + Side rulers */
    p->show_guides     = 1;
    p->show_tb_action  = 1;
    p->show_tb_format  = 1;
    p->show_tb_draw    = 1;
    p->tabbed_toolbars = 0;
    p->live_spell      = 1;
    p->make_backup     = 1;
    p->no_icon         = 0;
    p->auto_suggest    = 1;
    p->hyphen_default  = 0;
    p->ascii_wrap_cols = 72;
    p->screen_dpi_x    = 72;
    p->screen_dpi_y    = 72;
    p->clip_unit       = 0;
    fw_strlcpy(p->doc_drawer, "Documents", sizeof(p->doc_drawer));
    fw_strlcpy(p->gfx_drawer, "ClipArt", sizeof(p->gfx_drawer));
    fw_strlcpy(p->macro_drawer, "ARexx", sizeof(p->macro_drawer));
    fw_strlcpy(p->font_drawer, "Fonts", sizeof(p->font_drawer));
}

int fw_attr_equal(const FwTextAttr *a, const FwTextAttr *b)
{
    return a->font_id == b->font_id &&
           a->size_pt == b->size_pt &&
           a->leading_pt == b->leading_pt &&
           a->style_flags == b->style_flags &&
           a->position == b->position &&
           a->width_pct == b->width_pct &&
           a->case_mode == b->case_mode &&
           a->color_idx == b->color_idx &&
           a->oblique_pct == b->oblique_pct;
}

int fw_attr_intern(FwAttrTable *tbl, const FwTextAttr *a)
{
    int i;
    for (i = 0; i < tbl->count; i++) {
        if (fw_attr_equal(&tbl->items[i], a)) return i;
    }
    if (tbl->count < FW_MAX_ATTRS) {
        tbl->items[tbl->count] = *a;
        return tbl->count++;
    }
    return 0;
}

static void free_para(FwParagraph *p)
{
    if (!p) return;
    free(p->text);
    free(p->attr_ids);
    p->text = NULL;
    p->attr_ids = NULL;
    p->len = 0;
    p->cap = 0;
}

static void free_section(FwSection *sec)
{
    int i;
    for (i = 0; i < sec->count; i++) free_para(&sec->paras[i]);
    free(sec->paras);
    sec->paras = NULL;
    sec->count = 0;
    sec->cap = 0;
}

static void free_undo_entry(FwUndoEntry *e)
{
    int i;
    if (!e->paras) return;
    for (i = 0; i < e->count; i++) free_para(&e->paras[i]);
    free(e->paras);
    e->paras = NULL;
    e->count = 0;
}

static void init_default_styles(FwDocument *doc)
{
    FwStyleDef *s;
    doc->style_count = 0;

    /* 0: No Style */
    s = &doc->styles[doc->style_count++];
    fw_strlcpy(s->name, "No Style", sizeof(s->name));
    fw_default_attr(&s->attr);
    fw_default_para_fmt(&s->fmt, &doc->setup);
    s->fmt.style_id = 0;

    /* 1: Body Text */
    s = &doc->styles[doc->style_count++];
    fw_strlcpy(s->name, "Body Text", sizeof(s->name));
    fw_default_attr(&s->attr);
    fw_default_para_fmt(&s->fmt, &doc->setup);
    s->fmt.align = FW_ALIGN_FULL;
    s->fmt.first_indent = 240;
    s->fmt.style_id = 1;

    /* 2: Headline */
    s = &doc->styles[doc->style_count++];
    fw_strlcpy(s->name, "Headline", sizeof(s->name));
    fw_default_attr(&s->attr);
    s->attr.font_id = FW_FONT_SOFTSANS;
    s->attr.size_pt = 22;
    s->attr.style_flags = FW_STYLE_BOLD;
    s->attr.color_idx = FW_COL_BLUE;
    fw_default_para_fmt(&s->fmt, &doc->setup);
    s->fmt.align = FW_ALIGN_CENTER;
    s->fmt.style_id = 2;

    /* 3: Subhead 1 */
    s = &doc->styles[doc->style_count++];
    fw_strlcpy(s->name, "Subhead 1", sizeof(s->name));
    fw_default_attr(&s->attr);
    s->attr.font_id = FW_FONT_SOFTSANS;
    s->attr.size_pt = 16;
    s->attr.style_flags = FW_STYLE_BOLD;
    fw_default_para_fmt(&s->fmt, &doc->setup);
    s->fmt.style_id = 3;

    /* 4: Subhead 2 */
    s = &doc->styles[doc->style_count++];
    fw_strlcpy(s->name, "Subhead 2", sizeof(s->name));
    fw_default_attr(&s->attr);
    s->attr.font_id = FW_FONT_SOFTSERIF;
    s->attr.size_pt = 14;
    s->attr.style_flags = FW_STYLE_BOLD | FW_STYLE_ITALIC;
    fw_default_para_fmt(&s->fmt, &doc->setup);
    s->fmt.style_id = 4;

    /* 5..8: Outline 1..4 */
    {
        int lv;
        for (lv = 1; lv <= 4; lv++) {
            s = &doc->styles[doc->style_count++];
            snprintf(s->name, sizeof(s->name), "Outline %d", lv);
            fw_default_attr(&s->attr);
            s->attr.font_id = FW_FONT_SOFTSANS;
            s->attr.size_pt = (uint8_t)(16 - lv * 2);
            if (lv <= 2) s->attr.style_flags = FW_STYLE_BOLD;
            fw_default_para_fmt(&s->fmt, &doc->setup);
            s->fmt.left_margin = (lv - 1) * 360;
            s->fmt.outline_level = (uint8_t)lv;
            s->fmt.style_id = (uint8_t)(4 + lv);
        }
    }
}

void fw_doc_init(FwDocument *doc)
{
    int i;
    memset(doc, 0, sizeof(*doc));
    fw_strlcpy(doc->filename, "Untitled", sizeof(doc->filename));
    fw_default_page_setup(&doc->setup);
    fw_default_attr(&doc->cur_attr);
    fw_attr_intern(&doc->attrs, &doc->cur_attr);
    init_default_styles(doc);
    fw_default_para_fmt(&doc->copied_ruler, &doc->setup);
    doc->selected_gfx = -1;
    doc->next_gfx_id = 1;
    doc->active_sec = FW_SEC_BODY;
    fw_plat_get_datetime(doc->date_str, sizeof(doc->date_str),
                         doc->time_str, sizeof(doc->time_str));
    fw_strlcpy(doc->merge_sample, "Reader", sizeof(doc->merge_sample));
    for (i = 0; i < FW_SEC_COUNT; i++) {
        FwParaFmt fmt;
        fw_default_para_fmt(&fmt, &doc->setup);
        fw_sec_add_para(&doc->secs[i], 0, &fmt);
    }
}

void fw_doc_free(FwDocument *doc)
{
    int i;
    if (!doc) return;
    for (i = 0; i < FW_SEC_COUNT; i++) free_section(&doc->secs[i]);
    for (i = 0; i < doc->gfx_count; i++) {
        free(doc->gfx[i].ilbm_raw);
        free(doc->gfx[i].argb);
    }
    free(doc->gfx);
    doc->gfx = NULL;
    doc->gfx_count = 0;
    doc->gfx_cap = 0;
    free(doc->clip_text);
    free(doc->clip_attrs);
    free(doc->clip_attr_defs);
    free(doc->clip_para_fmts);
    free(doc->clip_gfx.ilbm_raw);
    free(doc->clip_gfx.argb);
    doc->clip_text = NULL;
    doc->clip_attrs = NULL;
    doc->clip_attr_defs = NULL;
    doc->clip_attr_count = 0;
    doc->clip_para_fmts = NULL;
    doc->clip_para_count = 0;
    doc->clip_len = 0;
    memset(&doc->clip_gfx, 0, sizeof(doc->clip_gfx));
    doc->has_clip_gfx = 0;
    doc->clip_last_hash = 0;
    for (i = 0; i < FW_MAX_UNDO; i++) free_undo_entry(&doc->undo[i]);
    doc->undo_count = 0;
    doc->undo_top = 0;
}

void fw_doc_clear(FwDocument *doc)
{
    char saved_date[32], saved_time[32];
    char *saved_ct = doc->clip_text;
    uint8_t *saved_ca = doc->clip_attrs;
    FwTextAttr *saved_cad = doc->clip_attr_defs;
    int saved_cac = doc->clip_attr_count;
    FwParaFmt *saved_cpf = doc->clip_para_fmts;
    int saved_cpc = doc->clip_para_count;
    int saved_clen = doc->clip_len;
    FwGraphic saved_cgfx = doc->clip_gfx;
    int saved_has_cgfx = doc->has_clip_gfx;
    uint32_t saved_chash = doc->clip_last_hash;

    /* Detach clipboard buffers before freeing document so clipboard survives New/Open */
    doc->clip_text = NULL;
    doc->clip_attrs = NULL;
    doc->clip_attr_defs = NULL;
    doc->clip_attr_count = 0;
    doc->clip_para_fmts = NULL;
    doc->clip_para_count = 0;
    doc->clip_len = 0;
    memset(&doc->clip_gfx, 0, sizeof(doc->clip_gfx));
    doc->has_clip_gfx = 0;
    doc->clip_last_hash = 0;

    fw_strlcpy(saved_date, doc->date_str, sizeof(saved_date));
    fw_strlcpy(saved_time, doc->time_str, sizeof(saved_time));
    fw_doc_free(doc);
    fw_doc_init(doc);
    fw_strlcpy(doc->date_str, saved_date, sizeof(doc->date_str));
    fw_strlcpy(doc->time_str, saved_time, sizeof(doc->time_str));

    doc->clip_text = saved_ct;
    doc->clip_attrs = saved_ca;
    doc->clip_attr_defs = saved_cad;
    doc->clip_attr_count = saved_cac;
    doc->clip_para_fmts = saved_cpf;
    doc->clip_para_count = saved_cpc;
    doc->clip_len = saved_clen;
    doc->clip_gfx = saved_cgfx;
    doc->has_clip_gfx = saved_has_cgfx;
    doc->clip_last_hash = saved_chash;
}

FwParagraph *fw_sec_add_para(FwSection *sec, int at_idx, const FwParaFmt *fmt)
{
    FwParagraph *p;
    if (at_idx < 0) at_idx = 0;
    if (at_idx > sec->count) at_idx = sec->count;
    if (sec->count >= sec->cap) {
        int ncap = sec->cap ? sec->cap * 2 : 16;
        FwParagraph *np = (FwParagraph *)realloc(sec->paras, (size_t)ncap * sizeof(FwParagraph));
        if (!np) return NULL;
        sec->paras = np;
        sec->cap = ncap;
    }
    if (at_idx < sec->count) {
        memmove(&sec->paras[at_idx + 1], &sec->paras[at_idx],
                (size_t)(sec->count - at_idx) * sizeof(FwParagraph));
    }
    p = &sec->paras[at_idx];
    memset(p, 0, sizeof(*p));
    p->cap = 64;
    p->text = (char *)calloc(1, (size_t)p->cap);
    p->attr_ids = (uint8_t *)calloc(1, (size_t)p->cap);
    if (fmt) p->fmt = *fmt;
    sec->count++;
    return p;
}

void fw_sec_remove_para(FwSection *sec, int idx)
{
    if (idx < 0 || idx >= sec->count) return;
    free_para(&sec->paras[idx]);
    if (idx + 1 < sec->count) {
        memmove(&sec->paras[idx], &sec->paras[idx + 1],
                (size_t)(sec->count - idx - 1) * sizeof(FwParagraph));
    }
    sec->count--;
}

void fw_para_insert_bytes(FwParagraph *p, int col, const char *txt, const uint8_t *aids, int n)
{
    if (!p || !txt || n <= 0) return;
    if (col < 0) col = 0;
    if (col > p->len) col = p->len;
    if (p->len + n + 1 > p->cap) {
        int ncap = p->cap ? p->cap : 64;
        char *nt;
        uint8_t *na;
        while (ncap < p->len + n + 1) ncap *= 2;
        nt = (char *)realloc(p->text, (size_t)ncap);
        na = (uint8_t *)realloc(p->attr_ids, (size_t)ncap);
        if (!nt || !na) {
            if (nt) p->text = nt;
            if (na) p->attr_ids = na;
            return;
        }
        p->text = nt;
        p->attr_ids = na;
        p->cap = ncap;
    }
    if (col < p->len) {
        memmove(p->text + col + n, p->text + col, (size_t)(p->len - col));
        memmove(p->attr_ids + col + n, p->attr_ids + col, (size_t)(p->len - col));
    }
    memcpy(p->text + col, txt, (size_t)n);
    if (aids) {
        memcpy(p->attr_ids + col, aids, (size_t)n);
    } else {
        memset(p->attr_ids + col, 0, (size_t)n);
    }
    p->len += n;
    p->text[p->len] = '\0';
}

void fw_para_delete_range(FwParagraph *p, int col, int n)
{
    if (!p || n <= 0 || col < 0 || col >= p->len) return;
    if (col + n > p->len) n = p->len - col;
    if (col + n < p->len) {
        memmove(p->text + col, p->text + col + n, (size_t)(p->len - col - n));
        memmove(p->attr_ids + col, p->attr_ids + col + n, (size_t)(p->len - col - n));
    }
    p->len -= n;
    p->text[p->len] = '\0';
}

void fw_doc_push_undo(FwDocument *doc)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    FwUndoEntry *e;
    int i;
    e = &doc->undo[doc->undo_top];
    free_undo_entry(e);
    e->sec_idx = doc->active_sec;
    e->count = sec->count;
    e->cur_para = doc->cur_para;
    e->cur_col = doc->cur_col;
    e->paras = (FwParagraph *)calloc((size_t)(sec->count > 0 ? sec->count : 1), sizeof(FwParagraph));
    if (!e->paras) { e->count = 0; return; }
    for (i = 0; i < sec->count; i++) {
        FwParagraph *src = &sec->paras[i];
        FwParagraph *dst = &e->paras[i];
        dst->fmt = src->fmt;
        dst->len = src->len;
        dst->cap = src->len + 1;
        dst->text = (char *)malloc((size_t)dst->cap);
        dst->attr_ids = (uint8_t *)malloc((size_t)dst->cap);
        if (dst->text && dst->attr_ids) {
            memcpy(dst->text, src->text, (size_t)src->len);
            dst->text[src->len] = '\0';
            memcpy(dst->attr_ids, src->attr_ids, (size_t)src->len);
        }
    }
    doc->undo_top = (doc->undo_top + 1) % FW_MAX_UNDO;
    if (doc->undo_count < FW_MAX_UNDO) doc->undo_count++;
}

int fw_doc_undo(FwDocument *doc)
{
    FwUndoEntry *e;
    FwSection *sec;
    if (doc->undo_count <= 0) return 0;
    doc->undo_top = (doc->undo_top - 1 + FW_MAX_UNDO) % FW_MAX_UNDO;
    doc->undo_count--;
    e = &doc->undo[doc->undo_top];
    if (!e->paras || e->count <= 0) return 0;
    doc->active_sec = e->sec_idx;
    sec = &doc->secs[doc->active_sec];
    free_section(sec);
    sec->paras = e->paras;
    sec->count = e->count;
    sec->cap = e->count;
    e->paras = NULL;
    e->count = 0;
    doc->cur_para = e->cur_para < sec->count ? e->cur_para : sec->count - 1;
    doc->cur_col = e->cur_col;
    if (doc->cur_col > sec->paras[doc->cur_para].len) doc->cur_col = sec->paras[doc->cur_para].len;
    doc->sel_active = 0;
    doc->modified = 1;
    return 1;
}

static void clamp_cursor(FwDocument *doc)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    if (sec->count <= 0) {
        FwParaFmt fmt;
        fw_default_para_fmt(&fmt, &doc->setup);
        fw_sec_add_para(sec, 0, &fmt);
    }
    if (doc->cur_para < 0) doc->cur_para = 0;
    if (doc->cur_para >= sec->count) doc->cur_para = sec->count - 1;
    if (doc->cur_col < 0) doc->cur_col = 0;
    if (doc->cur_col > sec->paras[doc->cur_para].len)
        doc->cur_col = sec->paras[doc->cur_para].len;
}

int fw_doc_get_sel(const FwDocument *doc, int *p0, int *c0, int *p1, int *c1)
{
    int sp = doc->sel_para, sc = doc->sel_col;
    int cp = doc->cur_para, cc = doc->cur_col;
    if (!doc->sel_active) return 0;
    if (sp == cp && sc == cc) return 0;
    if (sp < cp || (sp == cp && sc < cc)) {
        if (p0) *p0 = sp;
        if (c0) *c0 = sc;
        if (p1) *p1 = cp;
        if (c1) *c1 = cc;
    } else {
        if (p0) *p0 = cp;
        if (c0) *c0 = cc;
        if (p1) *p1 = sp;
        if (c1) *c1 = sc;
    }
    return 1;
}

void fw_doc_clear_sel(FwDocument *doc)
{
    doc->sel_active = 0;
}

void fw_doc_select_all(FwDocument *doc)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    if (sec->count <= 0) return;
    doc->sel_active = 1;
    doc->sel_para = 0;
    doc->sel_col = 0;
    doc->cur_para = sec->count - 1;
    doc->cur_col = sec->paras[doc->cur_para].len;
}

static int is_word_ch(char c)
{
    return isalnum((unsigned char)c) || c == '\'' || c == '_';
}

void fw_doc_select_word_at(FwDocument *doc, int para, int col)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    FwParagraph *p;
    int s, e;
    if (para < 0 || para >= sec->count) return;
    p = &sec->paras[para];
    if (col < 0) col = 0;
    if (col > p->len) col = p->len;
    if (p->len == 0) {
        doc->cur_para = para; doc->cur_col = 0; doc->sel_active = 0;
        return;
    }
    s = (col == p->len && col > 0) ? col - 1 : col;
    e = s;
    if (is_word_ch(p->text[s])) {
        while (s > 0 && is_word_ch(p->text[s - 1])) s--;
        while (e < p->len && is_word_ch(p->text[e])) e++;
    } else {
        e = s + 1;
    }
    doc->sel_active = 1;
    doc->sel_para = para;
    doc->sel_col = s;
    doc->cur_para = para;
    doc->cur_col = e;
}

void fw_doc_delete_selection(FwDocument *doc)
{
    int p0, c0, p1, c1, i;
    FwSection *sec = &doc->secs[doc->active_sec];
    if (!fw_doc_get_sel(doc, &p0, &c0, &p1, &c1)) return;
    if (p0 == p1) {
        fw_para_delete_range(&sec->paras[p0], c0, c1 - c0);
    } else {
        fw_para_delete_range(&sec->paras[p0], c0, sec->paras[p0].len - c0);
        if (c1 < sec->paras[p1].len) {
            fw_para_insert_bytes(&sec->paras[p0], sec->paras[p0].len,
                                 sec->paras[p1].text + c1,
                                 sec->paras[p1].attr_ids + c1,
                                 sec->paras[p1].len - c1);
        }
        for (i = p1; i > p0; i--) fw_sec_remove_para(sec, i);
    }
    doc->cur_para = p0;
    doc->cur_col = c0;
    doc->sel_active = 0;
    doc->modified = 1;
    clamp_cursor(doc);
}

void fw_doc_insert_char(FwDocument *doc, char ch)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    uint8_t aid;
    clamp_cursor(doc);
    fw_doc_push_undo(doc);
    if (doc->sel_active) fw_doc_delete_selection(doc);
    aid = (uint8_t)fw_attr_intern(&doc->attrs, &doc->cur_attr);
    fw_para_insert_bytes(&sec->paras[doc->cur_para], doc->cur_col, &ch, &aid, 1);
    doc->cur_col++;
    doc->modified = 1;
}

void fw_doc_insert_text(FwDocument *doc, const char *txt)
{
    const char *p = txt;
    uint8_t aid;
    if (!txt || !*txt) return;
    clamp_cursor(doc);
    fw_doc_push_undo(doc);
    if (doc->sel_active) fw_doc_delete_selection(doc);
    aid = (uint8_t)fw_attr_intern(&doc->attrs, &doc->cur_attr);
    while (*p) {
        if (*p == '\n') {
            FwSection *sec = &doc->secs[doc->active_sec];
            FwParagraph *cur = &sec->paras[doc->cur_para];
            FwParagraph *np = fw_sec_add_para(sec, doc->cur_para + 1, &cur->fmt);
            cur = &sec->paras[doc->cur_para]; /* realloc safety */
            if (np && doc->cur_col < cur->len) {
                fw_para_insert_bytes(np, 0, cur->text + doc->cur_col,
                                     cur->attr_ids + doc->cur_col,
                                     cur->len - doc->cur_col);
                fw_para_delete_range(cur, doc->cur_col, cur->len - doc->cur_col);
            }
            if (np) np->fmt.page_break_before = 0;
            doc->cur_para++;
            doc->cur_col = 0;
        } else if (*p != '\r') {
            FwSection *sec = &doc->secs[doc->active_sec];
            fw_para_insert_bytes(&sec->paras[doc->cur_para], doc->cur_col, p, &aid, 1);
            doc->cur_col++;
        }
        p++;
    }
    doc->modified = 1;
}

void fw_doc_insert_field(FwDocument *doc, const char *field_spec)
{
    char buf[96];
    snprintf(buf, sizeof(buf), "%c%s%c", FW_FIELD_START, field_spec, FW_FIELD_END);
    fw_doc_insert_text(doc, buf);
}

void fw_doc_update_fields(FwDocument *doc, const char *kind, const char *new_val)
{
    if (!kind || !new_val) return;
    if (fw_strcasecmp(kind, "DATE") == 0) fw_strlcpy(doc->date_str, new_val, sizeof(doc->date_str));
    else if (fw_strcasecmp(kind, "TIME") == 0) fw_strlcpy(doc->time_str, new_val, sizeof(doc->time_str));
    else if (fw_strcasecmp(kind, "MERGE") == 0) fw_strlcpy(doc->merge_sample, new_val, sizeof(doc->merge_sample));
}

void fw_doc_split_para(FwDocument *doc)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    FwParagraph *cur, *np;
    clamp_cursor(doc);
    fw_doc_push_undo(doc);
    if (doc->sel_active) fw_doc_delete_selection(doc);
    cur = &sec->paras[doc->cur_para];
    /* New paragraph inherits ruler settings of previous paragraph */
    np = fw_sec_add_para(sec, doc->cur_para + 1, &cur->fmt);
    cur = &sec->paras[doc->cur_para];
    if (np) {
        np->fmt.page_break_before = 0;
        if (doc->cur_col < cur->len) {
            fw_para_insert_bytes(np, 0, cur->text + doc->cur_col,
                                 cur->attr_ids + doc->cur_col,
                                 cur->len - doc->cur_col);
            fw_para_delete_range(cur, doc->cur_col, cur->len - doc->cur_col);
        }
    }
    doc->cur_para++;
    doc->cur_col = 0;
    doc->modified = 1;
}

void fw_doc_backspace(FwDocument *doc)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    clamp_cursor(doc);
    if (doc->sel_active) {
        fw_doc_push_undo(doc);
        fw_doc_delete_selection(doc);
        return;
    }
    if (doc->cur_col > 0) {
        fw_doc_push_undo(doc);
        fw_para_delete_range(&sec->paras[doc->cur_para], doc->cur_col - 1, 1);
        doc->cur_col--;
        doc->modified = 1;
    } else if (doc->cur_para > 0) {
        FwParagraph *prev = &sec->paras[doc->cur_para - 1];
        FwParagraph *cur  = &sec->paras[doc->cur_para];
        int join_col = prev->len;
        fw_doc_push_undo(doc);
        prev = &sec->paras[doc->cur_para - 1];
        cur  = &sec->paras[doc->cur_para];
        if (cur->len > 0) {
            fw_para_insert_bytes(prev, prev->len, cur->text, cur->attr_ids, cur->len);
        }
        fw_sec_remove_para(sec, doc->cur_para);
        doc->cur_para--;
        doc->cur_col = join_col;
        doc->modified = 1;
    }
}

void fw_doc_delete_char(FwDocument *doc)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    FwParagraph *cur;
    clamp_cursor(doc);
    if (doc->sel_active) {
        fw_doc_push_undo(doc);
        fw_doc_delete_selection(doc);
        return;
    }
    cur = &sec->paras[doc->cur_para];
    if (doc->cur_col < cur->len) {
        fw_doc_push_undo(doc);
        fw_para_delete_range(cur, doc->cur_col, 1);
        doc->modified = 1;
    } else if (doc->cur_para + 1 < sec->count) {
        FwParagraph *nxt = &sec->paras[doc->cur_para + 1];
        fw_doc_push_undo(doc);
        cur = &sec->paras[doc->cur_para];
        nxt = &sec->paras[doc->cur_para + 1];
        if (nxt->len > 0) {
            fw_para_insert_bytes(cur, cur->len, nxt->text, nxt->attr_ids, nxt->len);
        }
        fw_sec_remove_para(sec, doc->cur_para + 1);
        doc->modified = 1;
    }
}

void fw_doc_copy(FwDocument *doc)
{
    int p0, c0, p1, c1, p, total = 0, pos = 0;
    FwSection *sec = &doc->secs[doc->active_sec];
    if (!fw_doc_get_sel(doc, &p0, &c0, &p1, &c1)) return;
    for (p = p0; p <= p1; p++) {
        int s = (p == p0) ? c0 : 0;
        int e = (p == p1) ? c1 : sec->paras[p].len;
        total += (e - s) + (p < p1 ? 1 : 0);
    }
    free(doc->clip_text);
    free(doc->clip_attrs);
    free(doc->clip_attr_defs);
    free(doc->clip_para_fmts);
    doc->clip_text = (char *)malloc((size_t)total + 1);
    doc->clip_attrs = (uint8_t *)malloc((size_t)total + 1);
    doc->clip_attr_defs = (FwTextAttr *)malloc((size_t)(doc->attrs.count > 0 ? doc->attrs.count : 1) * sizeof(FwTextAttr));
    doc->clip_para_fmts = (FwParaFmt *)malloc((size_t)(p1 - p0 + 1) * sizeof(FwParaFmt));
    doc->clip_attr_count = 0;
    doc->clip_para_count = 0;
    if (!doc->clip_text || !doc->clip_attrs) { doc->clip_len = 0; return; }
    if (doc->clip_attr_defs && doc->attrs.count > 0) {
        memcpy(doc->clip_attr_defs, doc->attrs.items, (size_t)doc->attrs.count * sizeof(FwTextAttr));
        doc->clip_attr_count = doc->attrs.count;
    }
    if (doc->clip_para_fmts) {
        for (p = p0; p <= p1; p++) {
            doc->clip_para_fmts[p - p0] = sec->paras[p].fmt;
        }
        doc->clip_para_count = p1 - p0 + 1;
    }
    for (p = p0; p <= p1; p++) {
        int s = (p == p0) ? c0 : 0;
        int e = (p == p1) ? c1 : sec->paras[p].len;
        int n = e - s;
        if (n > 0) {
            memcpy(doc->clip_text + pos, sec->paras[p].text + s, (size_t)n);
            memcpy(doc->clip_attrs + pos, sec->paras[p].attr_ids + s, (size_t)n);
            pos += n;
        }
        if (p < p1) {
            doc->clip_text[pos] = '\n';
            doc->clip_attrs[pos] = 0;
            pos++;
        }
    }
    doc->clip_text[pos] = '\0';
    doc->clip_len = pos;
}

void fw_doc_cut(FwDocument *doc)
{
    if (!doc->sel_active) return;
    fw_doc_copy(doc);
    fw_doc_push_undo(doc);
    fw_doc_delete_selection(doc);
}

void fw_doc_paste(FwDocument *doc)
{
    int i, run_start, para_i = 0;
    uint8_t remap[FW_MAX_ATTRS];
    if (!doc->clip_text || doc->clip_len <= 0) return;
    clamp_cursor(doc);
    fw_doc_push_undo(doc);
    if (doc->sel_active) fw_doc_delete_selection(doc);
    for (i = 0; i < FW_MAX_ATTRS; i++) remap[i] = (uint8_t)i;
    if (doc->clip_attr_defs && doc->clip_attr_count > 0) {
        int lim = doc->clip_attr_count < FW_MAX_ATTRS ? doc->clip_attr_count : FW_MAX_ATTRS;
        for (i = 0; i < lim; i++) {
            remap[i] = (uint8_t)fw_attr_intern(&doc->attrs, &doc->clip_attr_defs[i]);
        }
    }
    if (doc->clip_para_fmts && doc->clip_para_count > 0) {
        FwSection *sec = &doc->secs[doc->active_sec];
        FwParagraph *cur = &sec->paras[doc->cur_para];
        if ((cur->len == 0 && doc->cur_col == 0) || (doc->clip_para_fmts[0].table_flags & FW_TBL_ROW)) {
            cur->fmt = doc->clip_para_fmts[0];
        }
    }
    run_start = 0;
    for (i = 0; i <= doc->clip_len; i++) {
        if (i == doc->clip_len || doc->clip_text[i] == '\n') {
            int n = i - run_start;
            if (n > 0) {
                FwSection *sec = &doc->secs[doc->active_sec];
                uint8_t *ma = (uint8_t *)malloc((size_t)n);
                if (ma && doc->clip_attrs) {
                    int k;
                    for (k = 0; k < n; k++) ma[k] = remap[doc->clip_attrs[run_start + k]];
                    fw_para_insert_bytes(&sec->paras[doc->cur_para], doc->cur_col,
                                         doc->clip_text + run_start, ma, n);
                    free(ma);
                } else {
                    free(ma);
                    fw_para_insert_bytes(&sec->paras[doc->cur_para], doc->cur_col,
                                         doc->clip_text + run_start,
                                         doc->clip_attrs + run_start, n);
                }
                doc->cur_col += n;
            }
            if (i < doc->clip_len && doc->clip_text[i] == '\n') {
                FwSection *sec = &doc->secs[doc->active_sec];
                FwParagraph *cur = &sec->paras[doc->cur_para];
                FwParaFmt nfmt = cur->fmt;
                FwParagraph *np;
                para_i++;
                if (doc->clip_para_fmts && para_i < doc->clip_para_count) {
                    nfmt = doc->clip_para_fmts[para_i];
                }
                np = fw_sec_add_para(sec, doc->cur_para + 1, &nfmt);
                cur = &sec->paras[doc->cur_para];
                if (np && doc->cur_col < cur->len) {
                    fw_para_insert_bytes(np, 0, cur->text + doc->cur_col,
                                         cur->attr_ids + doc->cur_col,
                                         cur->len - doc->cur_col);
                    fw_para_delete_range(cur, doc->cur_col, cur->len - doc->cur_col);
                }
                doc->cur_para++;
                doc->cur_col = 0;
            }
            run_start = i + 1;
        }
    }
    doc->modified = 1;
}

void fw_doc_append_from_doc(FwDocument *dst, const FwDocument *src)
{
    const FwSection *ssec;
    FwSection *dsec;
    uint8_t remap[FW_MAX_ATTRS];
    int i, p;
    if (!dst || !src) return;
    ssec = &src->secs[FW_SEC_BODY];
    dsec = &dst->secs[dst->active_sec];
    clamp_cursor(dst);
    fw_doc_push_undo(dst);
    if (dst->sel_active) fw_doc_delete_selection(dst);

    for (i = 0; i < FW_MAX_ATTRS; i++) remap[i] = 0;
    for (i = 0; i < src->attrs.count && i < FW_MAX_ATTRS; i++) {
        remap[i] = (uint8_t)fw_attr_intern(&dst->attrs, &src->attrs.items[i]);
    }

    for (p = 0; p < ssec->count; p++) {
        const FwParagraph *sp = &ssec->paras[p];
        FwParagraph *dp;
        uint8_t *ma = NULL;
        if (p == 0 && dsec->paras[dst->cur_para].len == 0 && dst->cur_col == 0) {
            dp = &dsec->paras[dst->cur_para];
            dp->fmt = sp->fmt;
        } else {
            dp = fw_sec_add_para(dsec, dst->cur_para + 1, &sp->fmt);
            if (!dp) break;
            dst->cur_para++;
            dst->cur_col = 0;
        }
        if (sp->len > 0) {
            ma = (uint8_t *)malloc((size_t)sp->len);
            if (ma) {
                int k;
                for (k = 0; k < sp->len; k++) ma[k] = remap[sp->attr_ids[k]];
                fw_para_insert_bytes(dp, 0, sp->text, ma, sp->len);
                free(ma);
            } else {
                fw_para_insert_bytes(dp, 0, sp->text, sp->attr_ids, sp->len);
            }
            dst->cur_col = dp->len;
        }
    }

    for (i = 0; i < src->gfx_count; i++) {
        FwGraphic g = src->gfx[i];
        if (g.ilbm_raw && g.ilbm_raw_len > 0) {
            uint8_t *cp = (uint8_t *)malloc(g.ilbm_raw_len);
            if (cp) memcpy(cp, g.ilbm_raw, g.ilbm_raw_len);
            g.ilbm_raw = cp;
        } else {
            g.ilbm_raw = NULL;
            g.ilbm_raw_len = 0;
        }
        if (g.argb && g.img_w > 0 && g.img_h > 0) {
            size_t nb = (size_t)g.img_w * (size_t)g.img_h * sizeof(uint32_t);
            uint32_t *cp = (uint32_t *)malloc(nb);
            if (cp) memcpy(cp, g.argb, nb);
            g.argb = cp;
        } else {
            g.argb = NULL;
        }
        fw_doc_add_graphic(dst, &g);
    }
    dst->modified = 1;
}

static void merge_attr(FwTextAttr *dst, const FwTextAttr *src, int mask)
{
    if (mask & FW_AMASK_FONT)    dst->font_id     = src->font_id;
    if (mask & FW_AMASK_SIZE)    dst->size_pt     = src->size_pt;
    if (mask & FW_AMASK_LEADING) dst->leading_pt  = src->leading_pt;
    if (mask & FW_AMASK_STYLE) {
        if (mask & FW_AMASK_TOGGLE) dst->style_flags ^= src->style_flags;
        else dst->style_flags = src->style_flags;
    }
    if (mask & FW_AMASK_POS)     dst->position    = src->position;
    if (mask & FW_AMASK_WIDTH)   dst->width_pct   = src->width_pct;
    if (mask & FW_AMASK_CASE)    dst->case_mode   = src->case_mode;
    if (mask & FW_AMASK_COLOR)   dst->color_idx   = src->color_idx;
    if (mask & FW_AMASK_OBLIQUE) dst->oblique_pct = src->oblique_pct;
}

void fw_doc_apply_attr_to_sel(FwDocument *doc, const FwTextAttr *mask_attr, int mask_bits)
{
    int p0, c0, p1, c1, p, c;
    FwSection *sec = &doc->secs[doc->active_sec];
    merge_attr(&doc->cur_attr, mask_attr, mask_bits);
    if (!fw_doc_get_sel(doc, &p0, &c0, &p1, &c1)) return;
    fw_doc_push_undo(doc);
    for (p = p0; p <= p1; p++) {
        FwParagraph *par = &sec->paras[p];
        int s = (p == p0) ? c0 : 0;
        int e = (p == p1) ? c1 : par->len;
        for (c = s; c < e; c++) {
            FwTextAttr a = doc->attrs.items[par->attr_ids[c]];
            merge_attr(&a, mask_attr, mask_bits);
            par->attr_ids[c] = (uint8_t)fw_attr_intern(&doc->attrs, &a);
        }
    }
    doc->modified = 1;
}

void fw_doc_apply_style(FwDocument *doc, int style_id)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    FwStyleDef *st;
    int p0, c0, p1, c1, p;
    uint8_t aid;
    if (style_id < 0 || style_id >= doc->style_count) return;
    st = &doc->styles[style_id];
    clamp_cursor(doc);
    fw_doc_push_undo(doc);
    doc->cur_attr = st->attr;
    aid = (uint8_t)fw_attr_intern(&doc->attrs, &st->attr);
    if (!fw_doc_get_sel(doc, &p0, &c0, &p1, &c1)) {
        p0 = p1 = doc->cur_para;
    }
    for (p = p0; p <= p1; p++) {
        FwParagraph *par = &sec->paras[p];
        par->fmt = st->fmt;
        par->fmt.style_id = (uint8_t)style_id;
        if (par->len > 0) memset(par->attr_ids, aid, (size_t)par->len);
    }
    doc->modified = 1;
}

void fw_doc_outline_step(FwDocument *doc, int delta)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    FwParagraph *par;
    int lv;
    clamp_cursor(doc);
    par = &sec->paras[doc->cur_para];
    lv = (int)par->fmt.outline_level + delta;
    if (lv < 1) lv = 1;
    if (lv > 4) lv = 4;
    fw_doc_apply_style(doc, 4 + lv); /* styles 5..8 = Outline 1..4 */
}

/* Extended Cursor Movement */
void fw_doc_move_cursor(FwDocument *doc, int move_kind, int extend_sel)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    FwParagraph *par;
    clamp_cursor(doc);
    if (extend_sel && !doc->sel_active) {
        doc->sel_active = 1;
        doc->sel_para = doc->cur_para;
        doc->sel_col = doc->cur_col;
    } else if (!extend_sel) {
        doc->sel_active = 0;
    }
    par = &sec->paras[doc->cur_para];

    switch (move_kind) {
        case FW_MOVE_CHAR_LEFT:
            if (doc->cur_col > 0) doc->cur_col--;
            else if (doc->cur_para > 0) {
                doc->cur_para--;
                doc->cur_col = sec->paras[doc->cur_para].len;
            }
            break;
        case FW_MOVE_CHAR_RIGHT:
            if (doc->cur_col < par->len) doc->cur_col++;
            else if (doc->cur_para + 1 < sec->count) {
                doc->cur_para++;
                doc->cur_col = 0;
            }
            break;
        case FW_MOVE_WORD_LEFT:
            if (doc->cur_col == 0) {
                if (doc->cur_para > 0) {
                    doc->cur_para--;
                    doc->cur_col = sec->paras[doc->cur_para].len;
                }
            } else {
                while (doc->cur_col > 0 && !is_word_ch(par->text[doc->cur_col - 1])) doc->cur_col--;
                while (doc->cur_col > 0 && is_word_ch(par->text[doc->cur_col - 1])) doc->cur_col--;
            }
            break;
        case FW_MOVE_WORD_RIGHT:
            if (doc->cur_col >= par->len) {
                if (doc->cur_para + 1 < sec->count) { doc->cur_para++; doc->cur_col = 0; }
            } else {
                while (doc->cur_col < par->len && is_word_ch(par->text[doc->cur_col])) doc->cur_col++;
                while (doc->cur_col < par->len && !is_word_ch(par->text[doc->cur_col])) doc->cur_col++;
            }
            break;
        case FW_MOVE_SENT_LEFT:
            if (doc->cur_col > 0) doc->cur_col--;
            while (doc->cur_col > 0) {
                char c = par->text[doc->cur_col - 1];
                if (c == '.' || c == '!' || c == '?') {
                    while (doc->cur_col < par->len && par->text[doc->cur_col] == ' ') doc->cur_col++;
                    break;
                }
                doc->cur_col--;
            }
            break;
        case FW_MOVE_SENT_RIGHT:
            while (doc->cur_col < par->len) {
                char c = par->text[doc->cur_col++];
                if (c == '.' || c == '!' || c == '?') {
                    while (doc->cur_col < par->len && par->text[doc->cur_col] == ' ') doc->cur_col++;
                    break;
                }
            }
            break;
        case FW_MOVE_PARA_UP:
            if (doc->cur_col > 0) doc->cur_col = 0;
            else if (doc->cur_para > 0) { doc->cur_para--; doc->cur_col = 0; }
            break;
        case FW_MOVE_PARA_DOWN:
            if (doc->cur_para + 1 < sec->count) { doc->cur_para++; doc->cur_col = 0; }
            else doc->cur_col = par->len;
            break;
        case FW_MOVE_LINE_UP:
            if (doc->cur_para > 0) {
                doc->cur_para--;
                if (doc->cur_col > sec->paras[doc->cur_para].len)
                    doc->cur_col = sec->paras[doc->cur_para].len;
            } else {
                doc->cur_col = 0;
            }
            break;
        case FW_MOVE_LINE_DOWN:
            if (doc->cur_para + 1 < sec->count) {
                doc->cur_para++;
                if (doc->cur_col > sec->paras[doc->cur_para].len)
                    doc->cur_col = sec->paras[doc->cur_para].len;
            } else {
                doc->cur_col = par->len;
            }
            break;
        case FW_MOVE_LINE_START:
            doc->cur_col = 0;
            break;
        case FW_MOVE_LINE_END:
            doc->cur_col = par->len;
            break;
        case FW_MOVE_DOC_START:
            doc->cur_para = 0;
            doc->cur_col = 0;
            break;
        case FW_MOVE_DOC_END:
            doc->cur_para = sec->count - 1;
            doc->cur_col = sec->paras[doc->cur_para].len;
            break;
        default:
            break;
    }
    if (doc->cur_para >= 0 && doc->cur_para < sec->count) {
        FwParagraph *cp = &sec->paras[doc->cur_para];
        if (cp->len > 0) {
            int idx = doc->cur_col > 0 ? doc->cur_col - 1 : 0;
            doc->cur_attr = doc->attrs.items[cp->attr_ids[idx]];
        }
    }
}

int fw_doc_find(const FwDocument *doc, const char *needle, int start_p, int start_c,
                int case_sens, int *out_p, int *out_c)
{
    const FwSection *sec = &doc->secs[doc->active_sec];
    int nlen, p;
    if (!needle || !*needle) return 0;
    nlen = (int)strlen(needle);
    for (p = start_p < 0 ? 0 : start_p; p < sec->count; p++) {
        const FwParagraph *par = &sec->paras[p];
        int c0 = (p == start_p && start_c > 0) ? start_c : 0;
        int c;
        for (c = c0; c <= par->len - nlen; c++) {
            int match = case_sens ? (strncmp(par->text + c, needle, (size_t)nlen) == 0)
                                  : (fw_strncasecmp(par->text + c, needle, (size_t)nlen) == 0);
            if (match) {
                if (out_p) *out_p = p;
                if (out_c) *out_c = c;
                return 1;
            }
        }
    }
    return 0;
}

int fw_doc_replace_all(FwDocument *doc, const char *needle, const char *repl, int case_sens)
{
    int p = 0, c = 0, count = 0;
    int nlen, rlen;
    if (!needle || !*needle) return 0;
    if (!repl) repl = "";
    nlen = (int)strlen(needle);
    rlen = (int)strlen(repl);
    fw_doc_push_undo(doc);
    while (fw_doc_find(doc, needle, p, c, case_sens, &p, &c)) {
        FwParagraph *par = &doc->secs[doc->active_sec].paras[p];
        uint8_t aid = (c < par->len) ? par->attr_ids[c] : (uint8_t)fw_attr_intern(&doc->attrs, &doc->cur_attr);
        fw_para_delete_range(par, c, nlen);
        if (rlen > 0) {
            uint8_t *aids = (uint8_t *)malloc((size_t)rlen);
            if (aids) {
                memset(aids, aid, (size_t)rlen);
                fw_para_insert_bytes(par, c, repl, aids, rlen);
                free(aids);
            }
        }
        c += rlen;
        count++;
        doc->modified = 1;
    }
    return count;
}

static int g_sort_desc = 0;
static int cmp_para(const void *a, const void *b)
{
    const FwParagraph *pa = (const FwParagraph *)a;
    const FwParagraph *pb = (const FwParagraph *)b;
    int r = fw_strcasecmp(pa->text ? pa->text : "", pb->text ? pb->text : "");
    return g_sort_desc ? -r : r;
}

void fw_doc_sort_paras(FwDocument *doc, int descending)
{
    FwSection *sec = &doc->secs[doc->active_sec];
    if (sec->count < 2) return;
    fw_doc_push_undo(doc);
    g_sort_desc = descending;
    qsort(sec->paras, (size_t)sec->count, sizeof(FwParagraph), cmp_para);
    doc->cur_para = 0;
    doc->cur_col = 0;
    doc->sel_active = 0;
    doc->modified = 1;
}

void fw_doc_expand_text(const FwDocument *doc, int page_num_1based,
                        const char *in, int len, char *out, int out_cap)
{
    int i = 0, o = 0;
    while (i < len && o < out_cap - 1) {
        if (in[i] == FW_FIELD_START) {
            int j = i + 1;
            char spec[64];
            int sl = 0;
            char exp[96];
            while (j < len && in[j] != FW_FIELD_END && sl < (int)sizeof(spec) - 1) {
                spec[sl++] = in[j++];
            }
            spec[sl] = '\0';
            if (j < len && in[j] == FW_FIELD_END) j++;
            if (fw_strcasecmp(spec, "DATE") == 0) fw_strlcpy(exp, doc->date_str, sizeof(exp));
            else if (fw_strcasecmp(spec, "TIME") == 0) fw_strlcpy(exp, doc->time_str, sizeof(exp));
            else if (fw_strcasecmp(spec, "PAGE") == 0) snprintf(exp, sizeof(exp), "%d", page_num_1based);
            else if (fw_strncasecmp(spec, "MERGE:", 6) == 0) {
                snprintf(exp, sizeof(exp), "%c%s%c", (char)171, spec + 6, (char)187);
            } else {
                fw_strlcpy(exp, spec, sizeof(exp));
            }
            {
                const char *ep = exp;
                while (*ep && o < out_cap - 1) out[o++] = *ep++;
            }
            i = j;
        } else {
            out[o++] = in[i++];
        }
    }
    out[o] = '\0';
}

void fw_doc_compute_stats(const FwDocument *doc, const FwLayout *lay, FwDocStats *st)
{
    const FwSection *sec = &doc->secs[FW_SEC_BODY];
    int p, c, in_word = 0, word_chars = 0;
    memset(st, 0, sizeof(*st));
    st->pages = (lay && lay->page_count > 0) ? lay->page_count : 1;
    st->lines = lay ? lay->line_count : 0;
    st->paragraphs = sec->count;
    st->graphics = doc->gfx_count;
    for (p = 0; p < sec->count; p++) {
        char buf[4096];
        fw_doc_expand_text(doc, 1, sec->paras[p].text, sec->paras[p].len, buf, sizeof(buf));
        in_word = 0;
        for (c = 0; buf[c]; c++) {
            unsigned char ch = (unsigned char)buf[c];
            st->chars_with_spaces++;
            if (!isspace(ch)) {
                st->chars_no_spaces++;
                if (isalnum(ch)) {
                    word_chars++;
                    if (!in_word) { st->words++; in_word = 1; }
                }
            } else {
                in_word = 0;
            }
        }
    }
    st->avg_word_len_x10 = st->words > 0 ? (word_chars * 10) / st->words : 0;
}

int fw_doc_add_graphic(FwDocument *doc, const FwGraphic *tpl)
{
    FwGraphic *g;
    int max_z = 0, i;
    if (doc->gfx_count >= doc->gfx_cap) {
        int ncap = doc->gfx_cap ? doc->gfx_cap * 2 : 16;
        FwGraphic *ng = (FwGraphic *)realloc(doc->gfx, (size_t)ncap * sizeof(FwGraphic));
        if (!ng) return -1;
        doc->gfx = ng;
        doc->gfx_cap = ncap;
    }
    for (i = 0; i < doc->gfx_count; i++) {
        if (doc->gfx[i].z_order > max_z) max_z = doc->gfx[i].z_order;
    }
    g = &doc->gfx[doc->gfx_count];
    *g = *tpl;
    g->id = doc->next_gfx_id++;
    if (g->z_order == 0) g->z_order = max_z + 1;
    doc->selected_gfx = doc->gfx_count;
    doc->gfx_count++;
    doc->modified = 1;
    return doc->selected_gfx;
}

void fw_doc_delete_graphic(FwDocument *doc, int idx)
{
    if (idx < 0 || idx >= doc->gfx_count) return;
    free(doc->gfx[idx].ilbm_raw);
    free(doc->gfx[idx].argb);
    if (idx + 1 < doc->gfx_count) {
        memmove(&doc->gfx[idx], &doc->gfx[idx + 1],
                (size_t)(doc->gfx_count - idx - 1) * sizeof(FwGraphic));
    }
    doc->gfx_count--;
    if (doc->selected_gfx >= doc->gfx_count) doc->selected_gfx = doc->gfx_count - 1;
    doc->modified = 1;
}

void fw_doc_gfx_reorder(FwDocument *doc, int idx, int to_front)
{
    int i, ext;
    if (idx < 0 || idx >= doc->gfx_count) return;
    ext = doc->gfx[idx].z_order;
    for (i = 0; i < doc->gfx_count; i++) {
        if (to_front && doc->gfx[i].z_order > ext) ext = doc->gfx[i].z_order;
        if (!to_front && doc->gfx[i].z_order < ext) ext = doc->gfx[i].z_order;
    }
    doc->gfx[idx].z_order = to_front ? ext + 1 : ext - 1;
    doc->modified = 1;
}
