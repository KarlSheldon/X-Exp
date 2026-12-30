#include "fw.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Enhanced Amiga IFF Clipboard Engine:
 *  - FORM FTXT with CHRS + AWRT (rich text attrs) + AWPF (paragraph formats / table_flags)
 *  - FORM ILBM / FORM PBM bitmap graphics + OS DataTypes DTST_CLIPBOARD picture fallback
 *  - FORM AWGR vector graphics (Line, Ortho, Box, RoundBox, Oval)
 *  - Multi-unit 0..9 + 16-slot history ring buffer with deduplication & pinning
 *  - Append Copy/Cut, Copy As (Plain/HTML/Markdown/RTF), Paste Special
 *    (Plain, Formatting Only, As Table, Smart Auto-Detect with UTF-8 normalization)
 */

static uint32_t fnv1a(const uint8_t *data, size_t len)
{
    uint32_t h = 2166136261U;
    size_t i;
    for (i = 0; i < len; i++) {
        h ^= (uint32_t)data[i];
        h *= 16777619U;
    }
    return h;
}

typedef struct CBuf {
    uint8_t *data;
    size_t   len;
    size_t   cap;
} CBuf;

static void cbuf_free(CBuf *b)
{
    if (!b) return;
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static int cbuf_reserve(CBuf *b, size_t extra)
{
    size_t need = b->len + extra;
    if (need <= b->cap) return 1;
    {
        size_t nc = b->cap ? b->cap * 2U : 256U;
        uint8_t *np;
        while (nc < need) nc *= 2U;
        np = (uint8_t *)realloc(b->data, nc);
        if (!np) return 0;
        b->data = np;
        b->cap = nc;
    }
    return 1;
}

static int cbuf_bytes(CBuf *b, const void *p, size_t n)
{
    if (n == 0) return 1;
    if (!cbuf_reserve(b, n + 1)) return 0;
    memcpy(b->data + b->len, p, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 1;
}

static int cbuf_u8(CBuf *b, uint8_t v) { return cbuf_bytes(b, &v, 1); }

static int cbuf_be16(CBuf *b, uint16_t v)
{
    uint8_t t[2];
    fw_write_be16(t, v);
    return cbuf_bytes(b, t, 2);
}

static int cbuf_be32(CBuf *b, uint32_t v)
{
    uint8_t t[4];
    fw_write_be32(t, v);
    return cbuf_bytes(b, t, 4);
}

static int cbuf_be32s(CBuf *b, int32_t v) { return cbuf_be32(b, (uint32_t)v); }

static int cbuf_str(CBuf *b, const char *s)
{
    return s ? cbuf_bytes(b, s, strlen(s)) : 1;
}

static int cbuf_ch(CBuf *b, char c) { return cbuf_bytes(b, &c, 1); }

static void clip_free_gfx(FwGraphic *g)
{
    if (!g) return;
    free(g->ilbm_raw);
    free(g->argb);
    memset(g, 0, sizeof(*g));
}

static void clip_copy_gfx(FwGraphic *dst, const FwGraphic *src)
{
    clip_free_gfx(dst);
    *dst = *src;
    if (src->ilbm_raw && src->ilbm_raw_len > 0) {
        dst->ilbm_raw = (uint8_t *)malloc(src->ilbm_raw_len);
        if (dst->ilbm_raw) memcpy(dst->ilbm_raw, src->ilbm_raw, src->ilbm_raw_len);
        else dst->ilbm_raw_len = 0;
    } else {
        dst->ilbm_raw = NULL;
        dst->ilbm_raw_len = 0;
    }
    if (src->argb && src->img_w > 0 && src->img_h > 0) {
        size_t nb = (size_t)src->img_w * (size_t)src->img_h * sizeof(uint32_t);
        dst->argb = (uint32_t *)malloc(nb);
        if (dst->argb) memcpy(dst->argb, src->argb, nb);
    } else {
        dst->argb = NULL;
    }
}

/* ==================== History Ring Buffer ==================== */
const char *fw_clip_kind_tag(uint8_t kind)
{
    switch (kind) {
        case FW_CLIP_KIND_RICH:   return "RICH";
        case FW_CLIP_KIND_TABLE:  return "TBL";
        case FW_CLIP_KIND_IMAGE:  return "IMG";
        case FW_CLIP_KIND_VECTOR: return "VEC";
        default:                  return "TXT";
    }
}

static void sanitize_preview(char *dst, size_t cap, const char *src, size_t slen)
{
    size_t i = 0, o = 0;
    int last_sp = 1;
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    if (!src) return;
    while (i < slen && o + 1 < cap) {
        unsigned char c = (unsigned char)src[i++];
        if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
            if (!last_sp) { dst[o++] = ' '; last_sp = 1; }
        } else if (c >= 32 && c != 127) {
            dst[o++] = (char)c;
            last_sp = 0;
        }
    }
    while (o > 0 && dst[o - 1] == ' ') o--;
    dst[o] = '\0';
}

static void clip_hist_record(FwApp *app, const uint8_t *iff, size_t len,
                             uint8_t kind, uint8_t unit, const char *preview)
{
    uint32_t h;
    int i, found = -1;
    FwClipHistItem item;

    if (!app || !iff || len < 12) return;
    h = fnv1a(iff, len);

    for (i = 0; i < app->clip_hist_count; i++) {
        if (app->clip_hist[i].hash == h && app->clip_hist[i].iff_len == len) {
            found = i;
            break;
        }
    }
    if (found >= 0) {
        item = app->clip_hist[found];
        item.unit = unit;
        item.kind = kind;
        if (preview && preview[0]) sanitize_preview(item.preview, sizeof(item.preview), preview, strlen(preview));
        for (i = found; i > 0; i--) app->clip_hist[i] = app->clip_hist[i - 1];
        app->clip_hist[0] = item;
        return;
    }

    memset(&item, 0, sizeof(item));
    item.iff_data = (uint8_t *)malloc(len);
    if (!item.iff_data) return;
    memcpy(item.iff_data, iff, len);
    item.iff_len = len;
    item.hash = h;
    item.kind = kind;
    item.unit = unit;
    item.pinned = 0;
    if (preview && preview[0]) sanitize_preview(item.preview, sizeof(item.preview), preview, strlen(preview));
    else fw_strlcpy(item.preview, fw_clip_kind_tag(kind), sizeof(item.preview));

    if (app->clip_hist_count < FW_CLIP_HIST_MAX) {
        for (i = app->clip_hist_count; i > 0; i--) app->clip_hist[i] = app->clip_hist[i - 1];
        app->clip_hist[0] = item;
        app->clip_hist_count++;
    } else {
        int evict = -1;
        for (i = FW_CLIP_HIST_MAX - 1; i >= 0; i--) {
            if (!app->clip_hist[i].pinned) { evict = i; break; }
        }
        if (evict < 0) {
            free(item.iff_data);
            return;
        }
        free(app->clip_hist[evict].iff_data);
        for (i = evict; i > 0; i--) app->clip_hist[i] = app->clip_hist[i - 1];
        app->clip_hist[0] = item;
    }
}

void fw_clip_hist_free(FwApp *app)
{
    int i;
    if (!app) return;
    for (i = 0; i < FW_CLIP_HIST_MAX; i++) {
        free(app->clip_hist[i].iff_data);
        app->clip_hist[i].iff_data = NULL;
        app->clip_hist[i].iff_len = 0;
        app->clip_hist[i].pinned = 0;
    }
    app->clip_hist_count = 0;
    app->clip_hist_scroll = 0;
}

int fw_clip_hist_toggle_pin(FwApp *app, int idx)
{
    if (!app || idx < 0 || idx >= app->clip_hist_count) return 0;
    app->clip_hist[idx].pinned = !app->clip_hist[idx].pinned;
    fw_ui_set_status(app, "History #%d %s", idx + 1, app->clip_hist[idx].pinned ? "pinned" : "unpinned");
    return 1;
}

int fw_clip_hist_delete(FwApp *app, int idx)
{
    int i;
    if (!app || idx < 0 || idx >= app->clip_hist_count) return 0;
    free(app->clip_hist[idx].iff_data);
    for (i = idx; i < app->clip_hist_count - 1; i++) app->clip_hist[i] = app->clip_hist[i + 1];
    memset(&app->clip_hist[app->clip_hist_count - 1], 0, sizeof(FwClipHistItem));
    app->clip_hist_count--;
    if (app->clip_hist_scroll > 0 && app->clip_hist_scroll >= app->clip_hist_count) {
        app->clip_hist_scroll = app->clip_hist_count > 0 ? app->clip_hist_count - 1 : 0;
    }
    fw_ui_set_status(app, "Removed history item #%d", idx + 1);
    return 1;
}

void fw_clip_hist_clear(FwApp *app, int keep_pinned)
{
    int i, w = 0;
    if (!app) return;
    for (i = 0; i < app->clip_hist_count; i++) {
        if (keep_pinned && app->clip_hist[i].pinned) {
            app->clip_hist[w++] = app->clip_hist[i];
        } else {
            free(app->clip_hist[i].iff_data);
        }
    }
    for (i = w; i < FW_CLIP_HIST_MAX; i++) memset(&app->clip_hist[i], 0, sizeof(FwClipHistItem));
    app->clip_hist_count = w;
    app->clip_hist_scroll = 0;
    fw_ui_set_status(app, keep_pinned ? "Cleared unpinned history (%d kept)" : "Cleared clipboard history", w);
}

/* ==================== Paragraph Format (AWPF) Serialization ==================== */
static void cbuf_pfmt(CBuf *b, const FwParaFmt *f)
{
    int i;
    uint8_t tc = f->tab_count <= FW_MAX_TABS ? f->tab_count : FW_MAX_TABS;
    cbuf_be32s(b, f->left_margin);
    cbuf_be32s(b, f->right_margin);
    cbuf_be32s(b, f->first_indent);
    cbuf_be32s(b, f->hot_zone);
    cbuf_u8(b, f->align);
    cbuf_u8(b, f->spacing);
    cbuf_u8(b, f->hyphen_on);
    cbuf_u8(b, f->page_break_before);
    cbuf_u8(b, f->style_id);
    cbuf_u8(b, f->outline_level);
    cbuf_u8(b, tc);
    cbuf_u8(b, f->table_flags);
    for (i = 0; i < (int)tc; i++) {
        cbuf_be32s(b, f->tabs[i].pos_dp);
        cbuf_u8(b, f->tabs[i].align);
        cbuf_u8(b, 0);
    }
}

static int parse_awpf(const uint8_t *awpf, size_t len, FwParaFmt **out_fmts, int *out_cnt)
{
    int cnt, i;
    size_t off = 2;
    FwParaFmt *fmts;
    *out_fmts = NULL;
    *out_cnt = 0;
    if (!awpf || len < 2) return 0;
    cnt = (int)fw_read_be16(awpf);
    if (cnt <= 0 || cnt > 4096) return 0;
    fmts = (FwParaFmt *)calloc((size_t)cnt, sizeof(FwParaFmt));
    if (!fmts) return 0;
    for (i = 0; i < cnt; i++) {
        int t;
        if (off + 24 > len) { cnt = i; break; }
        fmts[i].left_margin       = fw_read_be32s(awpf + off + 0);
        fmts[i].right_margin      = fw_read_be32s(awpf + off + 4);
        fmts[i].first_indent      = fw_read_be32s(awpf + off + 8);
        fmts[i].hot_zone          = fw_read_be32s(awpf + off + 12);
        fmts[i].align             = awpf[off + 16];
        fmts[i].spacing           = awpf[off + 17];
        fmts[i].hyphen_on         = awpf[off + 18];
        fmts[i].page_break_before = awpf[off + 19];
        fmts[i].style_id          = awpf[off + 20];
        fmts[i].outline_level     = awpf[off + 21];
        fmts[i].tab_count         = awpf[off + 22] <= FW_MAX_TABS ? awpf[off + 22] : FW_MAX_TABS;
        fmts[i].table_flags       = awpf[off + 23];
        off += 24;
        if (off + (size_t)fmts[i].tab_count * 6U > len) { cnt = i; break; }
        for (t = 0; t < (int)fmts[i].tab_count; t++) {
            fmts[i].tabs[t].pos_dp = fw_read_be32s(awpf + off);
            fmts[i].tabs[t].align  = awpf[off + 4];
            off += 6;
        }
    }
    if (cnt <= 0) { free(fmts); return 0; }
    *out_fmts = fmts;
    *out_cnt = cnt;
    return 1;
}

static int parse_awrt_defs(const uint8_t *awrt, size_t awrt_len,
                           FwTextAttr *out_defs, int *out_acnt,
                           const uint8_t **out_aids, size_t *out_alen)
{
    int acnt, i;
    size_t off = 2;
    uint32_t alen;
    if (!awrt || awrt_len < 6) return 0;
    acnt = (int)fw_read_be16(awrt);
    if (acnt <= 0 || acnt > FW_MAX_ATTRS || 2 + (size_t)acnt * 10U + 4U > awrt_len) return 0;
    for (i = 0; i < acnt; i++) {
        FwTextAttr *a = &out_defs[i];
        memset(a, 0, sizeof(*a));
        a->font_id     = awrt[off + 0] < FW_MAX_FONTS ? awrt[off + 0] : 0;
        a->size_pt     = (awrt[off + 1] >= 6 && awrt[off + 1] <= 96) ? awrt[off + 1] : 12;
        a->leading_pt  = awrt[off + 2];
        a->style_flags = awrt[off + 3];
        a->position    = awrt[off + 4];
        a->width_pct   = awrt[off + 5] ? awrt[off + 5] : 100;
        a->case_mode   = awrt[off + 6];
        a->color_idx   = awrt[off + 7] < FW_COL_COUNT ? awrt[off + 7] : 0;
        a->oblique_pct = awrt[off + 8];
        off += 10;
    }
    alen = fw_read_be32(awrt + off);
    off += 4;
    if (off + alen > awrt_len) return 0;
    *out_acnt = acnt;
    if (out_aids) *out_aids = awrt + off;
    if (out_alen) *out_alen = (size_t)alen;
    return 1;
}

static int build_ftxt_rich_parts(const char *text, size_t tlen,
                                 const FwTextAttr *adefs, int acnt, const uint8_t *aids,
                                 const FwParaFmt *pfmts, int pcnt,
                                 uint8_t **out, size_t *out_len)
{
    CBuf awrt, awpf, form;
    size_t chrs_pad, awrt_pad = 0, awpf_pad = 0;
    int i;
    if (!text) return 0;
    memset(&awrt, 0, sizeof(awrt));
    memset(&awpf, 0, sizeof(awpf));
    memset(&form, 0, sizeof(form));

    if (adefs && acnt > 0 && aids) {
        if (acnt > FW_MAX_ATTRS) acnt = FW_MAX_ATTRS;
        cbuf_be16(&awrt, (uint16_t)acnt);
        for (i = 0; i < acnt; i++) {
            cbuf_u8(&awrt, adefs[i].font_id);
            cbuf_u8(&awrt, adefs[i].size_pt);
            cbuf_u8(&awrt, adefs[i].leading_pt);
            cbuf_u8(&awrt, adefs[i].style_flags);
            cbuf_u8(&awrt, adefs[i].position);
            cbuf_u8(&awrt, adefs[i].width_pct);
            cbuf_u8(&awrt, adefs[i].case_mode);
            cbuf_u8(&awrt, adefs[i].color_idx);
            cbuf_u8(&awrt, adefs[i].oblique_pct);
            cbuf_u8(&awrt, 0);
        }
        cbuf_be32(&awrt, (uint32_t)tlen);
        cbuf_bytes(&awrt, aids, tlen);
        awrt_pad = awrt.len & 1U;
    }

    if (pfmts && pcnt > 0) {
        if (pcnt > 4096) pcnt = 4096;
        cbuf_be16(&awpf, (uint16_t)pcnt);
        for (i = 0; i < pcnt; i++) cbuf_pfmt(&awpf, &pfmts[i]);
        awpf_pad = awpf.len & 1U;
    }

    chrs_pad = tlen & 1U;
    cbuf_bytes(&form, "FORM", 4);
    cbuf_be32(&form, 0); /* patched below */
    cbuf_bytes(&form, "FTXT", 4);

    cbuf_bytes(&form, "CHRS", 4);
    cbuf_be32(&form, (uint32_t)tlen);
    if (tlen > 0) cbuf_bytes(&form, text, tlen);
    if (chrs_pad) cbuf_u8(&form, 0);

    if (awrt.len > 0) {
        cbuf_bytes(&form, "AWRT", 4);
        cbuf_be32(&form, (uint32_t)awrt.len);
        cbuf_bytes(&form, awrt.data, awrt.len);
        if (awrt_pad) cbuf_u8(&form, 0);
    }
    if (awpf.len > 0) {
        cbuf_bytes(&form, "AWPF", 4);
        cbuf_be32(&form, (uint32_t)awpf.len);
        cbuf_bytes(&form, awpf.data, awpf.len);
        if (awpf_pad) cbuf_u8(&form, 0);
    }

    cbuf_free(&awrt);
    cbuf_free(&awpf);
    if (!form.data || form.len < 12) { cbuf_free(&form); return 0; }
    fw_write_be32(form.data + 4, (uint32_t)(form.len - 8));
    *out = form.data;
    *out_len = form.len;
    return 1;
}

static int build_ftxt_rich(const FwDocument *doc, uint8_t **out, size_t *out_len)
{
    if (!doc || !doc->clip_text || doc->clip_len <= 0) return 0;
    return build_ftxt_rich_parts(doc->clip_text, (size_t)doc->clip_len,
                                 doc->clip_attr_defs, doc->clip_attr_count, doc->clip_attrs,
                                 doc->clip_para_fmts, doc->clip_para_count,
                                 out, out_len);
}

static int build_ftxt_plain(const char *text, size_t tlen, uint8_t **out, size_t *out_len)
{
    return build_ftxt_rich_parts(text, tlen, NULL, 0, NULL, NULL, 0, out, out_len);
}

/* ==================== Vector Graphic (FORM AWGR) Codec ==================== */
static int build_awgr_vector(const FwGraphic *src, uint8_t **out, size_t *out_len)
{
    CBuf b;
    if (!src) return 0;
    memset(&b, 0, sizeof(b));
    cbuf_bytes(&b, "FORM", 4);
    cbuf_be32(&b, 0);
    cbuf_bytes(&b, "AWGR", 4);
    cbuf_bytes(&b, "GRFX", 4);
    cbuf_be32(&b, 44);
    cbuf_u8(&b, src->type);
    cbuf_u8(&b, (uint8_t)src->page_idx);
    cbuf_u8(&b, src->filled);
    cbuf_u8(&b, src->arrow_end);
    cbuf_u8(&b, src->locked);
    cbuf_u8(&b, src->line_width);
    cbuf_u8(&b, src->stroke_color);
    cbuf_u8(&b, src->fill_color);
    cbuf_be32s(&b, src->x);
    cbuf_be32s(&b, src->y);
    cbuf_be32s(&b, src->w);
    cbuf_be32s(&b, src->h);
    cbuf_be32s(&b, src->z_order);
    cbuf_be32s(&b, src->crop_l);
    cbuf_be32s(&b, src->crop_t);
    cbuf_be32s(&b, src->crop_r);
    cbuf_be32s(&b, src->crop_b);
    if (!b.data || b.len < 64) { cbuf_free(&b); return 0; }
    fw_write_be32(b.data + 4, (uint32_t)(b.len - 8));
    *out = b.data;
    *out_len = b.len;
    return 1;
}

static int insert_awgr_vector(FwApp *app, const uint8_t *iff, size_t len)
{
    uint32_t pos = 12;
    if (!app || !iff || len < 12) return 0;
    while (pos + 8 <= len) {
        uint32_t clen = fw_read_be32(iff + pos + 4);
        if (pos + 8 + clen > len) break;
        if (memcmp(iff + pos, "GRFX", 4) == 0 && clen >= 44) {
            const uint8_t *d = iff + pos + 8;
            FwGraphic g;
            memset(&g, 0, sizeof(g));
            g.type         = d[0];
            g.page_idx     = (int8_t)app->cur_page;
            g.filled       = d[2];
            g.arrow_end    = d[3];
            g.locked       = d[4];
            g.line_width   = d[5] ? d[5] : 1;
            g.stroke_color = d[6];
            g.fill_color   = d[7];
            g.x            = fw_read_be32s(d + 8) + 120;
            g.y            = fw_read_be32s(d + 12) + 120;
            g.w            = fw_read_be32s(d + 16);
            g.h            = fw_read_be32s(d + 20);
            g.z_order      = fw_read_be32s(d + 24);
            g.crop_l       = fw_read_be32s(d + 28);
            g.crop_t       = fw_read_be32s(d + 32);
            g.crop_r       = fw_read_be32s(d + 36);
            g.crop_b       = fw_read_be32s(d + 40);
            fw_doc_add_graphic(&app->doc, &g);
            app->dirty_render = 1;
            return 1;
        }
        pos += 8 + clen + (clen & 1U);
    }
    return 0;
}

/* ==================== Rich IFF Parsing & Insertion ==================== */
static int parse_ftxt_chunks(const uint8_t *iff, size_t ilen,
                             uint8_t **out_chrs, size_t *out_chrs_len,
                             const uint8_t **out_awrt, size_t *out_awrt_len,
                             const uint8_t **out_awpf, size_t *out_awpf_len)
{
    uint32_t form_len, pos = 12;
    uint8_t *chrs_all = NULL;
    size_t chrs_len = 0;
    *out_chrs = NULL; *out_chrs_len = 0;
    if (out_awrt) { *out_awrt = NULL; *out_awrt_len = 0; }
    if (out_awpf) { *out_awpf = NULL; *out_awpf_len = 0; }
    if (!iff || ilen < 12 || memcmp(iff, "FORM", 4) != 0 || memcmp(iff + 8, "FTXT", 4) != 0)
        return 0;
    form_len = fw_read_be32(iff + 4);
    if ((size_t)form_len + 8 > ilen) form_len = (uint32_t)(ilen - 8);
    while (pos + 8 <= (size_t)form_len + 8 && pos + 8 <= ilen) {
        uint32_t clen = fw_read_be32(iff + pos + 4);
        if (pos + 8 + clen > ilen) break;
        if (memcmp(iff + pos, "CHRS", 4) == 0 && clen > 0) {
            uint8_t *nc = (uint8_t *)realloc(chrs_all, chrs_len + clen + 1);
            if (nc) {
                chrs_all = nc;
                memcpy(chrs_all + chrs_len, iff + pos + 8, clen);
                chrs_len += clen;
                chrs_all[chrs_len] = '\0';
            }
        } else if (out_awrt && memcmp(iff + pos, "AWRT", 4) == 0 && clen > 0) {
            *out_awrt = iff + pos + 8;
            *out_awrt_len = clen;
        } else if (out_awpf && memcmp(iff + pos, "AWPF", 4) == 0 && clen > 0) {
            *out_awpf = iff + pos + 8;
            *out_awpf_len = clen;
        }
        pos += 8 + clen + (clen & 1U);
    }
    *out_chrs = chrs_all;
    *out_chrs_len = chrs_len;
    return chrs_all && chrs_len > 0;
}

static int insert_ftxt_awrt(FwDocument *doc, const uint8_t *chrs, size_t chrs_len,
                            const uint8_t *awrt, size_t awrt_len,
                            const uint8_t *awpf, size_t awpf_len)
{
    FwTextAttr defs[FW_MAX_ATTRS];
    int acnt = 0, i, para_i = 0;
    uint8_t remap[FW_MAX_ATTRS];
    const uint8_t *aids = NULL;
    size_t alen = 0, n, run_start = 0;
    FwParaFmt *fmts = NULL;
    int fcnt = 0;

    if (!chrs || !parse_awrt_defs(awrt, awrt_len, defs, &acnt, &aids, &alen)) return 0;
    for (i = 0; i < FW_MAX_ATTRS; i++) remap[i] = 0;
    for (i = 0; i < acnt; i++) remap[i] = (uint8_t)fw_attr_intern(&doc->attrs, &defs[i]);
    parse_awpf(awpf, awpf_len, &fmts, &fcnt);
    n = chrs_len < alen ? chrs_len : alen;

    fw_doc_push_undo(doc);
    if (doc->sel_active) fw_doc_delete_selection(doc);
    if (fmts && fcnt > 0) {
        FwSection *sec = &doc->secs[doc->active_sec];
        FwParagraph *cur = &sec->paras[doc->cur_para];
        if ((cur->len == 0 && doc->cur_col == 0) || (fmts[0].table_flags & FW_TBL_ROW)) {
            cur->fmt = fmts[0];
        }
    }
    for (i = 0; (size_t)i <= n; i++) {
        if ((size_t)i == n || chrs[i] == '\n') {
            int rl = (int)((size_t)i - run_start);
            if (rl > 0) {
                uint8_t *ma = (uint8_t *)malloc((size_t)rl);
                FwSection *sec = &doc->secs[doc->active_sec];
                if (ma) {
                    int k;
                    for (k = 0; k < rl; k++) {
                        uint8_t aid = aids[run_start + (size_t)k];
                        ma[k] = aid < acnt ? remap[aid] : 0;
                    }
                    fw_para_insert_bytes(&sec->paras[doc->cur_para], doc->cur_col,
                                         (const char *)(chrs + run_start), ma, rl);
                    free(ma);
                    doc->cur_col += rl;
                }
            }
            if ((size_t)i < n && chrs[i] == '\n') {
                FwSection *sec = &doc->secs[doc->active_sec];
                FwParagraph *cur = &sec->paras[doc->cur_para];
                FwParaFmt nfmt = cur->fmt;
                FwParagraph *np;
                para_i++;
                if (fmts && para_i < fcnt) nfmt = fmts[para_i];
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
            run_start = (size_t)i + 1;
        }
    }
    free(fmts);
    doc->modified = 1;
    return 1;
}

static uint8_t classify_clip_doc(const FwDocument *doc)
{
    int i;
    if (doc->clip_para_fmts) {
        for (i = 0; i < doc->clip_para_count; i++) {
            if (doc->clip_para_fmts[i].table_flags & FW_TBL_ROW) return FW_CLIP_KIND_TABLE;
        }
    }
    return (doc->clip_attr_count > 1) ? FW_CLIP_KIND_RICH : FW_CLIP_KIND_RICH;
}

/* Insert normalized UTF-8 -> Latin-1 + ANSI/plain text */
static void insert_utf8_ansi(FwDocument *doc, const uint8_t *chrs, size_t chrs_len, int parse_ansi)
{
    size_t cap = chrs_len + 16;
    char *lat = (char *)malloc(cap);
    if (lat) {
        int l = fw_utf8_to_latin1((const char *)chrs, chrs_len, lat, cap);
        fw_insert_ansi_text(doc, lat, (size_t)(l > 0 ? l : 0), parse_ansi);
        free(lat);
    } else {
        fw_insert_ansi_text(doc, (const char *)chrs, chrs_len, parse_ansi);
    }
}

static int insert_iff_image(FwApp *app, const uint8_t *iff, size_t len)
{
    uint32_t *argb = NULL;
    int w = 0, h = 0;
    FwGraphic g;
    if (!fw_ilbm_decode(iff, len, &argb, &w, &h)) return 0;
    memset(&g, 0, sizeof(g));
    g.type = FW_GFX_ILBM;
    g.page_idx = (int8_t)app->cur_page;
    g.x = app->doc.setup.margin_left + 120;
    g.y = app->doc.setup.margin_top + app->doc.setup.header_h + 120;
    g.w = w * 10; if (g.w > 3200) g.w = 3200;
    g.h = h * 10; if (g.h > 3200) g.h = 3200;
    g.ilbm_raw = (uint8_t *)malloc(len);
    if (g.ilbm_raw) { memcpy(g.ilbm_raw, iff, len); g.ilbm_raw_len = len; }
    g.argb = argb;
    g.img_w = w;
    g.img_h = h;
    fw_doc_add_graphic(&app->doc, &g);
    app->dirty_render = 1;
    return 1;
}

static int paste_iff_buffer(FwApp *app, const uint8_t *iff, size_t ilen, int plain_only)
{
    FwDocument *doc = &app->doc;
    if (!iff || ilen < 12) return 0;

    if (memcmp(iff, "FORM", 4) == 0 &&
        (memcmp(iff + 8, "ILBM", 4) == 0 || memcmp(iff + 8, "PBM ", 4) == 0)) {
        if (!plain_only && insert_iff_image(app, iff, ilen)) {
            fw_ui_set_status(app, "Pasted image from clipboard (%u bytes)", (unsigned)ilen);
            return 1;
        }
        return 0;
    }
    if (memcmp(iff, "FORM", 4) == 0 && memcmp(iff + 8, "AWGR", 4) == 0) {
        if (!plain_only && insert_awgr_vector(app, iff, ilen)) {
            fw_ui_set_status(app, "Pasted vector graphic from clipboard");
            return 1;
        }
        return 0;
    }
    if (memcmp(iff, "FORM", 4) == 0 && memcmp(iff + 8, "FTXT", 4) == 0) {
        uint8_t *chrs_all = NULL;
        size_t chrs_len = 0, awrt_len = 0, awpf_len = 0;
        const uint8_t *awrt = NULL, *awpf = NULL;
        if (parse_ftxt_chunks(iff, ilen, &chrs_all, &chrs_len, &awrt, &awrt_len, &awpf, &awpf_len)) {
            if (!plain_only && awrt && insert_ftxt_awrt(doc, chrs_all, chrs_len, awrt, awrt_len, awpf, awpf_len)) {
                free(chrs_all);
                app->layout.dirty = 1; app->dirty_render = 1;
                fw_ui_set_status(app, "Pasted rich text (%u bytes%s)", (unsigned)chrs_len, awpf ? ", formatted" : "");
                return 1;
            }
            if (!plain_only && fnv1a(iff, ilen) == doc->clip_last_hash && doc->clip_len > 0) {
                free(chrs_all);
                fw_doc_paste(doc);
                app->layout.dirty = 1; app->dirty_render = 1;
                fw_ui_set_status(app, "Pasted %d chars from clipboard", doc->clip_len);
                return 1;
            }
            insert_utf8_ansi(doc, chrs_all, chrs_len, !plain_only);
            free(chrs_all);
            app->layout.dirty = 1; app->dirty_render = 1;
            fw_ui_set_status(app, plain_only ? "Pasted plain text (%u chars)" : "Pasted text (%u chars)", (unsigned)chrs_len);
            return 1;
        }
        free(chrs_all);
    }
    return 0;
}

/* ==================== Primary Copy / Cut / Paste ==================== */
int fw_clip_copy_unit(FwApp *app, int unit)
{
    FwDocument *doc;
    if (!app) return 0;
    if (unit < 0 || unit > 9) unit = 0;
    doc = &app->doc;

    if (doc->selected_gfx >= 0 && doc->selected_gfx < doc->gfx_count) {
        const FwGraphic *src = &doc->gfx[doc->selected_gfx];
        clip_copy_gfx(&doc->clip_gfx, src);
        doc->has_clip_gfx = 1;
        doc->clip_len = 0;
        if (src->type == FW_GFX_ILBM) {
            uint8_t *iff = NULL;
            size_t ilen = 0;
            char pv[44];
            snprintf(pv, sizeof(pv), "Image %dx%d ILBM", src->img_w, src->img_h);
            if (src->ilbm_raw && src->ilbm_raw_len > 0) {
                if (fw_plat_clip_write(unit, src->ilbm_raw, src->ilbm_raw_len)) {
                    doc->clip_last_hash = fnv1a(src->ilbm_raw, src->ilbm_raw_len);
                    clip_hist_record(app, src->ilbm_raw, src->ilbm_raw_len, FW_CLIP_KIND_IMAGE, (uint8_t)unit, pv);
                }
            } else if (src->argb && fw_ilbm_encode(src->argb, src->img_w, src->img_h, &iff, &ilen)) {
                if (fw_plat_clip_write(unit, iff, ilen)) {
                    doc->clip_last_hash = fnv1a(iff, ilen);
                    clip_hist_record(app, iff, ilen, FW_CLIP_KIND_IMAGE, (uint8_t)unit, pv);
                }
                free(iff);
            }
            fw_ui_set_status(app, "Copied image %dx%d to clip unit %d", src->img_w, src->img_h, unit);
        } else {
            uint8_t *iff = NULL;
            size_t ilen = 0;
            const char *tname = src->type == FW_GFX_OVAL ? "Oval" :
                                (src->type == FW_GFX_BOX ? "Box" :
                                (src->type == FW_GFX_ROUND_BOX ? "RoundBox" : "Line"));
            char pv[44];
            snprintf(pv, sizeof(pv), "Vector %s", tname);
            if (build_awgr_vector(src, &iff, &ilen)) {
                if (fw_plat_clip_write(unit, iff, ilen)) {
                    doc->clip_last_hash = fnv1a(iff, ilen);
                    clip_hist_record(app, iff, ilen, FW_CLIP_KIND_VECTOR, (uint8_t)unit, pv);
                }
                free(iff);
            }
            fw_ui_set_status(app, "Copied %s graphic to clip unit %d", tname, unit);
        }
        return 1;
    }

    if (!doc->sel_active) return 0;
    fw_doc_copy(doc);
    doc->has_clip_gfx = 0;
    {
        uint8_t *iff = NULL;
        size_t ilen = 0;
        if (build_ftxt_rich(doc, &iff, &ilen)) {
            if (fw_plat_clip_write(unit, iff, ilen)) {
                doc->clip_last_hash = fnv1a(iff, ilen);
                clip_hist_record(app, iff, ilen, classify_clip_doc(doc), (uint8_t)unit, doc->clip_text);
            }
            free(iff);
        }
    }
    fw_ui_set_status(app, "Copied %d chars to clip unit %d", doc->clip_len, unit);
    return doc->clip_len > 0;
}

int fw_clip_copy(FwApp *app)
{
    if (!app) return 0;
    return fw_clip_copy_unit(app, (int)(app->prefs.clip_unit % 10));
}

int fw_clip_cut(FwApp *app)
{
    FwDocument *doc;
    if (!app) return 0;
    doc = &app->doc;
    if (doc->selected_gfx >= 0 && doc->selected_gfx < doc->gfx_count) {
        fw_clip_copy(app);
        fw_doc_delete_graphic(doc, doc->selected_gfx);
        app->dirty_render = 1;
        fw_ui_set_status(app, "Cut graphic to clip unit %d", (int)(app->prefs.clip_unit % 10));
        return 1;
    }
    if (!doc->sel_active) return 0;
    fw_clip_copy(app);
    fw_doc_push_undo(doc);
    fw_doc_delete_selection(doc);
    app->layout.dirty = 1;
    app->dirty_render = 1;
    fw_ui_set_status(app, "Cut %d chars to clip unit %d", doc->clip_len, (int)(app->prefs.clip_unit % 10));
    return 1;
}

/* ==================== Append Copy / Append Cut ==================== */
int fw_clip_copy_append(FwApp *app)
{
    FwDocument *doc;
    int unit;
    uint8_t *old_iff = NULL, *old_chrs = NULL;
    size_t old_ilen = 0, old_clen = 0, old_awrt_len = 0, old_awpf_len = 0;
    const uint8_t *old_awrt = NULL, *old_awpf = NULL;
    FwTextAttr merged_defs[FW_MAX_ATTRS];
    int merged_acnt = 0, i;
    char *comb_txt = NULL;
    uint8_t *comb_aids = NULL;
    size_t comb_len = 0;
    uint8_t *new_iff = NULL;
    size_t new_ilen = 0;

    if (!app || !app->doc.sel_active) return 0;
    doc = &app->doc;
    unit = (int)(app->prefs.clip_unit % 10);
    fw_doc_copy(doc);
    if (doc->clip_len <= 0 || !doc->clip_text) return 0;

    if (fw_plat_clip_read(unit, &old_iff, &old_ilen) && old_iff &&
        parse_ftxt_chunks(old_iff, old_ilen, &old_chrs, &old_clen,
                          &old_awrt, &old_awrt_len, &old_awpf, &old_awpf_len) && old_clen > 0) {
        uint8_t remap[FW_MAX_ATTRS];
        const uint8_t *old_aids = NULL;
        size_t old_alen = 0;
        int old_acnt = 0;

        comb_len = old_clen + 1 + (size_t)doc->clip_len;
        comb_txt = (char *)malloc(comb_len + 1);
        comb_aids = (uint8_t *)calloc(1, comb_len + 1);
        if (comb_txt && comb_aids) {
            FwTextAttr old_defs[FW_MAX_ATTRS];
            memcpy(comb_txt, old_chrs, old_clen);
            comb_txt[old_clen] = '\n';
            memcpy(comb_txt + old_clen + 1, doc->clip_text, (size_t)doc->clip_len);
            comb_txt[comb_len] = '\0';

            if (parse_awrt_defs(old_awrt, old_awrt_len, old_defs, &old_acnt, &old_aids, &old_alen)) {
                for (i = 0; i < old_acnt && merged_acnt < FW_MAX_ATTRS; i++) {
                    merged_defs[merged_acnt++] = old_defs[i];
                }
                for (i = 0; (size_t)i < old_clen && (size_t)i < old_alen; i++) {
                    comb_aids[i] = old_aids[i] < merged_acnt ? old_aids[i] : 0;
                }
            } else {
                fw_default_attr(&merged_defs[0]);
                merged_acnt = 1;
            }
            for (i = 0; i < FW_MAX_ATTRS; i++) remap[i] = 0;
            for (i = 0; i < doc->clip_attr_count && i < FW_MAX_ATTRS; i++) {
                int j, hit = -1;
                for (j = 0; j < merged_acnt; j++) {
                    if (fw_attr_equal(&merged_defs[j], &doc->clip_attr_defs[i])) { hit = j; break; }
                }
                if (hit >= 0) remap[i] = (uint8_t)hit;
                else if (merged_acnt < FW_MAX_ATTRS) {
                    remap[i] = (uint8_t)merged_acnt;
                    merged_defs[merged_acnt++] = doc->clip_attr_defs[i];
                }
            }
            if (doc->clip_attrs) {
                for (i = 0; i < doc->clip_len; i++) {
                    comb_aids[old_clen + 1 + (size_t)i] = remap[doc->clip_attrs[i]];
                }
            }
            build_ftxt_rich_parts(comb_txt, comb_len, merged_defs, merged_acnt, comb_aids,
                                  NULL, 0, &new_iff, &new_ilen);
            /* Update internal doc clipboard to match merged buffer */
            free(doc->clip_text); free(doc->clip_attrs); free(doc->clip_attr_defs);
            free(doc->clip_para_fmts);
            doc->clip_text = comb_txt; comb_txt = NULL;
            doc->clip_attrs = comb_aids; comb_aids = NULL;
            doc->clip_attr_defs = (FwTextAttr *)malloc((size_t)merged_acnt * sizeof(FwTextAttr));
            if (doc->clip_attr_defs) {
                memcpy(doc->clip_attr_defs, merged_defs, (size_t)merged_acnt * sizeof(FwTextAttr));
                doc->clip_attr_count = merged_acnt;
            } else {
                doc->clip_attr_count = 0;
            }
            doc->clip_para_fmts = NULL;
            doc->clip_para_count = 0;
            doc->clip_len = (int)comb_len;
        }
        free(comb_txt);
        free(comb_aids);
    } else {
        build_ftxt_rich(doc, &new_iff, &new_ilen);
    }
    free(old_chrs);
    free(old_iff);

    if (new_iff && new_ilen >= 12) {
        fw_plat_clip_write(unit, new_iff, new_ilen);
        doc->clip_last_hash = fnv1a(new_iff, new_ilen);
        clip_hist_record(app, new_iff, new_ilen, FW_CLIP_KIND_RICH, (uint8_t)unit, doc->clip_text);
        free(new_iff);
        fw_ui_set_status(app, "Appended to clip unit %d (%d chars total)", unit, doc->clip_len);
        return 1;
    }
    free(new_iff);
    return 0;
}

int fw_clip_cut_append(FwApp *app)
{
    if (!app || !app->doc.sel_active) return 0;
    if (!fw_clip_copy_append(app)) return 0;
    fw_doc_push_undo(&app->doc);
    fw_doc_delete_selection(&app->doc);
    app->layout.dirty = 1;
    app->dirty_render = 1;
    return 1;
}

/* ==================== Copy As Format (Plain / HTML / Markdown / RTF) ==================== */
static void cbuf_html_esc_ch(CBuf *b, unsigned char c)
{
    if (c == '<') cbuf_str(b, "&lt;");
    else if (c == '>') cbuf_str(b, "&gt;");
    else if (c == '&') cbuf_str(b, "&amp;");
    else if (c == '"') cbuf_str(b, "&quot;");
    else cbuf_u8(b, c);
}

static void cbuf_rtf_esc_ch(CBuf *b, unsigned char c)
{
    if (c == '\\' || c == '{' || c == '}') { cbuf_ch(b, '\\'); cbuf_u8(b, c); }
    else if (c >= 128) {
        char hx[8];
        snprintf(hx, sizeof(hx), "\\'%02x", c);
        cbuf_str(b, hx);
    } else cbuf_u8(b, c);
}

int fw_clip_copy_as(FwApp *app, int fmt_mode)
{
    FwDocument *doc;
    int p0, c0, p1, c1, p, unit;
    const FwSection *sec;
    CBuf out;
    uint8_t *iff = NULL;
    size_t ilen = 0;
    const char *label = "plain";
    uint8_t kind = FW_CLIP_KIND_TEXT;

    if (!app || !app->doc.sel_active) return 0;
    doc = &app->doc;
    if (!fw_doc_get_sel(doc, &p0, &c0, &p1, &c1)) return 0;
    sec = &doc->secs[doc->active_sec];
    unit = (int)(app->prefs.clip_unit % 10);
    memset(&out, 0, sizeof(out));

    if (fmt_mode == FW_COPY_AS_PLAIN) {
        label = "plain";
        for (p = p0; p <= p1; p++) {
            int s = (p == p0) ? c0 : 0;
            int e = (p == p1) ? c1 : sec->paras[p].len;
            if (e > s) cbuf_bytes(&out, sec->paras[p].text + s, (size_t)(e - s));
            if (p < p1) cbuf_ch(&out, '\n');
        }
    } else if (fmt_mode == FW_COPY_AS_HTML) {
        int in_tbl = 0;
        label = "HTML";
        for (p = p0; p <= p1; p++) {
            const FwParagraph *par = &sec->paras[p];
            int s = (p == p0) ? c0 : 0;
            int e = (p == p1) ? c1 : par->len;
            if (par->fmt.table_flags & FW_TBL_ROW) {
                int i, is_hdr = (par->fmt.table_flags & FW_TBL_HEADER) != 0;
                if (!in_tbl) { cbuf_str(&out, "<table>\n"); in_tbl = 1; }
                cbuf_str(&out, is_hdr ? "<tr><th>" : "<tr><td>");
                for (i = s; i < e; i++) {
                    if (par->text[i] == '\t') cbuf_str(&out, is_hdr ? "</th><th>" : "</td><td>");
                    else cbuf_html_esc_ch(&out, (unsigned char)par->text[i]);
                }
                cbuf_str(&out, is_hdr ? "</th></tr>\n" : "</td></tr>\n");
            } else {
                int i, bold = 0, ital = 0, und = 0;
                if (in_tbl) { cbuf_str(&out, "</table>\n"); in_tbl = 0; }
                cbuf_str(&out, "<p>");
                for (i = s; i < e; i++) {
                    const FwTextAttr *a = &doc->attrs.items[par->attr_ids[i]];
                    int nb = (a->style_flags & FW_STYLE_BOLD) != 0;
                    int ni = (a->style_flags & FW_STYLE_ITALIC) != 0;
                    int nu = (a->style_flags & (FW_STYLE_UNDERLINE | FW_STYLE_DBLUNDER)) != 0;
                    if (nb != bold) { cbuf_str(&out, nb ? "<b>" : "</b>"); bold = nb; }
                    if (ni != ital) { cbuf_str(&out, ni ? "<i>" : "</i>"); ital = ni; }
                    if (nu != und)  { cbuf_str(&out, nu ? "<u>" : "</u>"); und = nu; }
                    cbuf_html_esc_ch(&out, (unsigned char)par->text[i]);
                }
                if (und) cbuf_str(&out, "</u>");
                if (ital) cbuf_str(&out, "</i>");
                if (bold) cbuf_str(&out, "</b>");
                cbuf_str(&out, "</p>\n");
            }
        }
        if (in_tbl) cbuf_str(&out, "</table>\n");
    } else if (fmt_mode == FW_COPY_AS_MD) {
        label = "Markdown";
        for (p = p0; p <= p1; p++) {
            const FwParagraph *par = &sec->paras[p];
            int s = (p == p0) ? c0 : 0;
            int e = (p == p1) ? c1 : par->len;
            if (par->fmt.table_flags & FW_TBL_ROW) {
                int i, cols = 1;
                cbuf_str(&out, "| ");
                for (i = s; i < e; i++) {
                    if (par->text[i] == '\t') { cbuf_str(&out, " | "); cols++; }
                    else cbuf_u8(&out, (unsigned char)par->text[i]);
                }
                cbuf_str(&out, " |\n");
                if (par->fmt.table_flags & FW_TBL_HEADER) {
                    cbuf_ch(&out, '|');
                    for (i = 0; i < cols; i++) cbuf_str(&out, " --- |");
                    cbuf_ch(&out, '\n');
                }
            } else {
                int i, bold = 0, ital = 0;
                if (par->fmt.outline_level >= 1 && par->fmt.outline_level <= 4) {
                    for (i = 0; i < (int)par->fmt.outline_level; i++) cbuf_ch(&out, '#');
                    cbuf_ch(&out, ' ');
                }
                for (i = s; i < e; i++) {
                    const FwTextAttr *a = &doc->attrs.items[par->attr_ids[i]];
                    int nb = (a->style_flags & FW_STYLE_BOLD) != 0;
                    int ni = (a->style_flags & FW_STYLE_ITALIC) != 0;
                    if (nb != bold) { cbuf_str(&out, "**"); bold = nb; }
                    if (ni != ital) { cbuf_ch(&out, '*'); ital = ni; }
                    cbuf_u8(&out, (unsigned char)par->text[i]);
                }
                if (ital) cbuf_ch(&out, '*');
                if (bold) cbuf_str(&out, "**");
                if (p < p1) cbuf_str(&out, "\n\n");
            }
        }
    } else if (fmt_mode == FW_COPY_AS_RTF) {
        label = "RTF";
        cbuf_str(&out, "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0 Times New Roman;}{\\f1 Arial;}}\n");
        for (p = p0; p <= p1; p++) {
            const FwParagraph *par = &sec->paras[p];
            int s = (p == p0) ? c0 : 0;
            int e = (p == p1) ? c1 : par->len;
            int i, bold = 0, ital = 0, und = 0, sz = 12;
            for (i = s; i < e; i++) {
                const FwTextAttr *a = &doc->attrs.items[par->attr_ids[i]];
                int nb = (a->style_flags & FW_STYLE_BOLD) != 0;
                int ni = (a->style_flags & FW_STYLE_ITALIC) != 0;
                int nu = (a->style_flags & (FW_STYLE_UNDERLINE | FW_STYLE_DBLUNDER)) != 0;
                int nsz = a->size_pt ? (int)a->size_pt : 12;
                if (nsz != sz) {
                    char sb[16];
                    snprintf(sb, sizeof(sb), "\\fs%d ", nsz * 2);
                    cbuf_str(&out, sb);
                    sz = nsz;
                }
                if (nb != bold) { cbuf_str(&out, nb ? "\\b " : "\\b0 "); bold = nb; }
                if (ni != ital) { cbuf_str(&out, ni ? "\\i " : "\\i0 "); ital = ni; }
                if (nu != und)  { cbuf_str(&out, nu ? "\\ul " : "\\ulnone "); und = nu; }
                if (par->text[i] == '\t') cbuf_str(&out, "\\tab ");
                else cbuf_rtf_esc_ch(&out, (unsigned char)par->text[i]);
            }
            if (und) cbuf_str(&out, "\\ulnone ");
            if (ital) cbuf_str(&out, "\\i0 ");
            if (bold) cbuf_str(&out, "\\b0 ");
            if (p < p1) cbuf_str(&out, "\\par\n");
        }
        cbuf_ch(&out, '}');
    }

    if (out.data && out.len > 0 && build_ftxt_plain((const char *)out.data, out.len, &iff, &ilen)) {
        fw_plat_clip_write(unit, iff, ilen);
        clip_hist_record(app, iff, ilen, kind, (uint8_t)unit, (const char *)out.data);
        free(iff);
        free(doc->clip_text); free(doc->clip_attrs); free(doc->clip_attr_defs);
        free(doc->clip_para_fmts);
        doc->clip_text = (char *)out.data;
        doc->clip_attrs = (uint8_t *)calloc(1, out.len + 1);
        doc->clip_attr_defs = NULL;
        doc->clip_attr_count = 0;
        doc->clip_para_fmts = NULL;
        doc->clip_para_count = 0;
        doc->clip_len = (int)out.len;
        doc->has_clip_gfx = 0;
        doc->clip_last_hash = 0;
        fw_ui_set_status(app, "Copied as %s (%u bytes) to unit %d", label, (unsigned)out.len, unit);
        return 1;
    }
    cbuf_free(&out);
    return 0;
}

/* ==================== Paste / Paste Special / Units ==================== */
int fw_clip_paste_unit(FwApp *app, int unit, int plain_only)
{
    FwDocument *doc;
    uint8_t *iff = NULL;
    size_t ilen = 0;

    if (!app) return 0;
    if (unit < 0 || unit > 9) unit = 0;
    doc = &app->doc;

    if (fw_plat_clip_read(unit, &iff, &ilen) && iff && ilen >= 12) {
        int ok = paste_iff_buffer(app, iff, ilen, plain_only);
        free(iff);
        if (ok) return 1;
        return 0;
    }
    free(iff);

    if (!plain_only) {
        uint32_t *argb = NULL;
        int w = 0, h = 0;
        if (fw_plat_dt_clip_picture(unit, &argb, &w, &h) && argb) {
            uint8_t *enc = NULL;
            size_t elen = 0;
            FwGraphic g;
            memset(&g, 0, sizeof(g));
            fw_ilbm_encode(argb, w, h, &enc, &elen);
            g.type = FW_GFX_ILBM; g.page_idx = (int8_t)app->cur_page;
            g.x = doc->setup.margin_left + 120;
            g.y = doc->setup.margin_top + doc->setup.header_h + 120;
            g.w = w * 10; if (g.w > 3200) g.w = 3200;
            g.h = h * 10; if (g.h > 3200) g.h = 3200;
            g.ilbm_raw = enc; g.ilbm_raw_len = elen;
            g.argb = argb; g.img_w = w; g.img_h = h;
            fw_doc_add_graphic(doc, &g);
            app->dirty_render = 1;
            fw_ui_set_status(app, "Pasted DataTypes picture %dx%d", w, h);
            return 1;
        }
    }

    if (!plain_only && doc->has_clip_gfx) {
        FwGraphic g;
        memset(&g, 0, sizeof(g));
        clip_copy_gfx(&g, &doc->clip_gfx);
        g.x += 120; g.y += 120;
        fw_doc_add_graphic(doc, &g);
        app->dirty_render = 1;
        fw_ui_set_status(app, "Pasted graphic from internal clipboard");
        return 1;
    }

    if (doc->clip_text && doc->clip_len > 0) {
        if (plain_only) fw_insert_ansi_text(doc, doc->clip_text, (size_t)doc->clip_len, 0);
        else fw_doc_paste(doc);
        app->layout.dirty = 1;
        app->dirty_render = 1;
        fw_ui_set_status(app, plain_only ? "Pasted plain text (%d chars)" : "Pasted %d chars", doc->clip_len);
        return 1;
    }
    fw_ui_set_status(app, "Clipboard unit %d is empty", unit);
    return 0;
}

int fw_clip_paste(FwApp *app, int plain_only)
{
    if (!app) return 0;
    return fw_clip_paste_unit(app, (int)(app->prefs.clip_unit % 10), plain_only);
}

int fw_clip_hist_paste(FwApp *app, int idx, int plain_only)
{
    FwClipHistItem *it;
    if (!app || idx < 0 || idx >= app->clip_hist_count) return 0;
    it = &app->clip_hist[idx];
    if (!it->iff_data || it->iff_len < 12) return 0;
    return paste_iff_buffer(app, it->iff_data, it->iff_len, plain_only);
}

int fw_clip_paste_style(FwApp *app)
{
    uint8_t *iff = NULL, *chrs = NULL;
    size_t ilen = 0, chrs_len = 0, awrt_len = 0;
    const uint8_t *awrt = NULL;
    FwTextAttr defs[FW_MAX_ATTRS];
    int acnt = 0, found = 0, unit;
    FwTextAttr target;

    if (!app) return 0;
    unit = (int)(app->prefs.clip_unit % 10);
    memset(&target, 0, sizeof(target));

    if (fw_plat_clip_read(unit, &iff, &ilen) && iff &&
        parse_ftxt_chunks(iff, ilen, &chrs, &chrs_len, &awrt, &awrt_len, NULL, NULL) && awrt) {
        const uint8_t *aids = NULL;
        size_t alen = 0;
        if (parse_awrt_defs(awrt, awrt_len, defs, &acnt, &aids, &alen) && acnt > 0) {
            uint8_t aid = (aids && alen > 0 && aids[0] < acnt) ? aids[0] : 0;
            target = defs[aid];
            found = 1;
        }
    }
    free(chrs);
    free(iff);

    if (!found && app->doc.clip_attr_defs && app->doc.clip_attr_count > 0) {
        uint8_t aid = (app->doc.clip_attrs && app->doc.clip_len > 0 &&
                       app->doc.clip_attrs[0] < app->doc.clip_attr_count)
                      ? app->doc.clip_attrs[0] : 0;
        target = app->doc.clip_attr_defs[aid];
        found = 1;
    }
    if (!found) {
        fw_ui_set_status(app, "No formatting available on clip unit %d", unit);
        return 0;
    }
    fw_doc_apply_attr_to_sel(&app->doc, &target, FW_AMASK_ALL);
    app->layout.dirty = 1;
    app->dirty_render = 1;
    fw_ui_set_status(app, "Applied clipboard formatting (%dpt)", (int)target.size_pt);
    return 1;
}

static int line_is_md_sep(const char *s)
{
    int saw_dash = 0;
    while (*s) {
        if (*s == '-') saw_dash = 1;
        else if (*s != '|' && *s != ':' && !isspace((unsigned char)*s)) return 0;
        s++;
    }
    return saw_dash;
}

static int parse_text_as_table(FwDocument *doc, const char *txt, size_t len, int *out_r, int *out_c)
{
    FwTableGrid grid;
    size_t pos = 0;
    int row = 0, use_pipe = 0, use_tab = 0;
    char cell[256];

    if (out_r) *out_r = 0;
    if (out_c) *out_c = 0;
    if (!doc || !txt || len == 0) return 0;

    /* Detect delimiter: GFM pipe vs tab vs comma */
    {
        size_t i;
        int line_pipes = 0, line_tabs = 0;
        for (i = 0; i < len && txt[i] != '\n'; i++) {
            if (txt[i] == '|') line_pipes++;
            else if (txt[i] == '\t') line_tabs++;
        }
        if (line_pipes >= 2) use_pipe = 1;
        else if (line_tabs >= 1 || memchr(txt, '\t', len)) use_tab = 1;
    }

    fw_table_init(&grid);
    while (pos < len && row < FW_TABLE_MAX_ROWS) {
        size_t start = pos, end;
        while (pos < len && txt[pos] != '\n' && txt[pos] != '\r') pos++;
        end = pos;
        while (pos < len && (txt[pos] == '\n' || txt[pos] == '\r')) pos++;
        if (end <= start) continue;

        if (use_pipe) {
            size_t cl = end - start;
            char *tmp = (char *)malloc(cl + 1);
            if (!tmp) break;
            memcpy(tmp, txt + start, cl);
            tmp[cl] = '\0';
            if (!line_is_md_sep(tmp)) {
                char *p = tmp;
                int col = 0;
                while (*p && isspace((unsigned char)*p)) p++;
                if (*p == '|') p++;
                while (*p && col < FW_TABLE_MAX_COLS) {
                    char *bar = strchr(p, '|');
                    size_t n = bar ? (size_t)(bar - p) : strlen(p);
                    if (n >= sizeof(cell)) n = sizeof(cell) - 1;
                    memcpy(cell, p, n);
                    cell[n] = '\0';
                    while (n > 0 && isspace((unsigned char)cell[n - 1])) cell[--n] = '\0';
                    {
                        char *cs = cell;
                        while (*cs && isspace((unsigned char)*cs)) cs++;
                        if (bar || *cs) fw_table_set_cell(&grid, row, col++, cs);
                    }
                    if (!bar) break;
                    p = bar + 1;
                }
                if (col > 0) row++;
            }
            free(tmp);
        } else if (use_tab) {
            size_t i = start;
            int col = 0;
            while (i <= end && col < FW_TABLE_MAX_COLS) {
                size_t cs = i, n;
                while (i < end && txt[i] != '\t') i++;
                n = i - cs;
                if (n >= sizeof(cell)) n = sizeof(cell) - 1;
                if (n > 0) memcpy(cell, txt + cs, n);
                cell[n] = '\0';
                fw_table_set_cell(&grid, row, col++, cell);
                if (i < end && txt[i] == '\t') i++;
                else break;
            }
            if (col > 0) row++;
        } else {
            size_t i = start;
            int col = 0;
            while (i <= end && col < FW_TABLE_MAX_COLS) {
                size_t n = 0;
                int quoted = 0;
                if (i < end && txt[i] == '"') { quoted = 1; i++; }
                while (i < end) {
                    if (quoted) {
                        if (txt[i] == '"') {
                            if (i + 1 < end && txt[i + 1] == '"') {
                                if (n + 1 < sizeof(cell)) cell[n++] = '"';
                                i += 2;
                            } else { i++; quoted = 0; }
                        } else {
                            if (n + 1 < sizeof(cell)) cell[n++] = txt[i];
                            i++;
                        }
                    } else if (txt[i] == ',') {
                        break;
                    } else {
                        if (n + 1 < sizeof(cell)) cell[n++] = txt[i];
                        i++;
                    }
                }
                cell[n] = '\0';
                fw_table_set_cell(&grid, row, col++, cell);
                if (i < end && txt[i] == ',') i++;
                else break;
            }
            if (col > 0) row++;
        }
    }

    if (grid.rows > 0 && grid.cols > 0) {
        int ok = fw_table_insert_grid(doc, &grid);
        if (out_r) *out_r = grid.rows;
        if (out_c) *out_c = grid.cols;
        fw_table_free(&grid);
        return ok;
    }
    fw_table_free(&grid);
    return 0;
}

int fw_clip_paste_table(FwApp *app)
{
    uint8_t *iff = NULL, *chrs = NULL;
    size_t ilen = 0, chrs_len = 0;
    int unit, r = 0, c = 0, ok = 0;
    if (!app) return 0;
    unit = (int)(app->prefs.clip_unit % 10);

    if (fw_plat_clip_read(unit, &iff, &ilen) && iff &&
        parse_ftxt_chunks(iff, ilen, &chrs, &chrs_len, NULL, NULL, NULL, NULL)) {
        ok = parse_text_as_table(&app->doc, (const char *)chrs, chrs_len, &r, &c);
    } else if (app->doc.clip_text && app->doc.clip_len > 0) {
        ok = parse_text_as_table(&app->doc, app->doc.clip_text, (size_t)app->doc.clip_len, &r, &c);
    }
    free(chrs);
    free(iff);
    if (ok) {
        app->layout.dirty = 1;
        app->dirty_render = 1;
        fw_ui_set_status(app, "Pasted %dx%d table from clip unit %d", r, c, unit);
    } else {
        fw_ui_set_status(app, "No tabular data on clip unit %d", unit);
    }
    return ok;
}

static int ci_contains(const char *hay, size_t hlen, const char *needle)
{
    size_t nlen = strlen(needle), i, j;
    if (nlen == 0 || nlen > hlen) return 0;
    for (i = 0; i + nlen <= hlen; i++) {
        for (j = 0; j < nlen; j++) {
            if (tolower((unsigned char)hay[i + j]) != tolower((unsigned char)needle[j])) break;
        }
        if (j == nlen) return 1;
    }
    return 0;
}

static int looks_like_table_text(const char *s, size_t len)
{
    size_t i = 0;
    int lines = 0, tabs = 0, commas = 0, pipes = 0;
    while (i < len && lines < 4) {
        size_t start = i;
        while (i < len && s[i] != '\n') {
            if (s[i] == '\t') tabs++;
            else if (s[i] == ',') commas++;
            else if (s[i] == '|') pipes++;
            i++;
        }
        if (i > start) lines++;
        if (i < len && s[i] == '\n') i++;
    }
    return lines >= 2 && (tabs >= 2 || pipes >= 4 || commas >= 2);
}

int fw_clip_paste_smart(FwApp *app)
{
    uint8_t *iff = NULL, *chrs = NULL;
    size_t ilen = 0, chrs_len = 0, awrt_len = 0;
    const uint8_t *awrt = NULL;
    int unit;

    if (!app) return 0;
    unit = (int)(app->prefs.clip_unit % 10);
    if (!fw_plat_clip_read(unit, &iff, &ilen) || !iff || ilen < 12) {
        free(iff);
        return fw_clip_paste(app, 0);
    }

    if (memcmp(iff + 8, "ILBM", 4) == 0 || memcmp(iff + 8, "PBM ", 4) == 0 ||
        memcmp(iff + 8, "AWGR", 4) == 0) {
        int ok = paste_iff_buffer(app, iff, ilen, 0);
        free(iff);
        return ok;
    }

    if (!parse_ftxt_chunks(iff, ilen, &chrs, &chrs_len, &awrt, &awrt_len, NULL, NULL) || !chrs) {
        free(chrs);
        free(iff);
        return fw_clip_paste(app, 0);
    }
    if (awrt) {
        int ok = paste_iff_buffer(app, iff, ilen, 0);
        free(chrs);
        free(iff);
        return ok;
    }

    {
        const char *s = (const char *)chrs;
        char err[64] = "";
        int is_rtf = (chrs_len >= 5 && memcmp(s, "{\\rtf", 5) == 0);
        int is_html = !is_rtf && (ci_contains(s, chrs_len, "<html") ||
                                  ci_contains(s, chrs_len, "<table") ||
                                  ci_contains(s, chrs_len, "<p>") ||
                                  ci_contains(s, chrs_len, "<p ") ||
                                  ci_contains(s, chrs_len, "<b>") ||
                                  ci_contains(s, chrs_len, "<i>") ||
                                  ci_contains(s, chrs_len, "<h1") ||
                                  ci_contains(s, chrs_len, "<div"));
        int is_md = !is_rtf && !is_html &&
                    ((chrs_len >= 2 && s[0] == '#' && s[1] == ' ') ||
                     ci_contains(s, chrs_len, "\n# ") ||
                     ci_contains(s, chrs_len, "**") ||
                     (ci_contains(s, chrs_len, "| ") && ci_contains(s, chrs_len, "|---")) ||
                     (ci_contains(s, chrs_len, "| ") && ci_contains(s, chrs_len, "| ---")));

        if (is_rtf || is_html || is_md) {
            FwDocument *tmp = (FwDocument *)calloc(1, sizeof(FwDocument));
            if (tmp) {
                int ok = 0;
                fw_doc_init(tmp);
                if (is_rtf) ok = fw_import_rtf_mem(tmp, chrs, chrs_len, err, sizeof(err));
                else if (is_html) ok = fw_import_html_mem(tmp, chrs, chrs_len, err, sizeof(err));
                else ok = fw_import_markdown_mem(tmp, chrs, chrs_len, err, sizeof(err));
                if (ok) {
                    fw_doc_append_from_doc(&app->doc, tmp);
                    fw_doc_free(tmp); free(tmp);
                    free(chrs); free(iff);
                    app->layout.dirty = 1; app->dirty_render = 1;
                    fw_ui_set_status(app, "Smart pasted %s content", is_rtf ? "RTF" : (is_html ? "HTML" : "Markdown"));
                    return 1;
                }
                fw_doc_free(tmp); free(tmp);
            }
        }
        if (looks_like_table_text(s, chrs_len)) {
            int r = 0, c = 0;
            if (parse_text_as_table(&app->doc, s, chrs_len, &r, &c)) {
                free(chrs); free(iff);
                app->layout.dirty = 1; app->dirty_render = 1;
                fw_ui_set_status(app, "Smart pasted %dx%d table", r, c);
                return 1;
            }
        }
        insert_utf8_ansi(&app->doc, chrs, chrs_len, 1);
        free(chrs); free(iff);
        app->layout.dirty = 1; app->dirty_render = 1;
        fw_ui_set_status(app, "Smart pasted text (%u chars)", (unsigned)chrs_len);
        return 1;
    }
}

/* ==================== Clear / Text Helpers / File I/O / Summary ==================== */
void fw_clip_clear(FwApp *app)
{
    int unit;
    if (!app) return;
    unit = (int)(app->prefs.clip_unit % 10);
    free(app->doc.clip_text);
    free(app->doc.clip_attrs);
    free(app->doc.clip_attr_defs);
    free(app->doc.clip_para_fmts);
    app->doc.clip_text = NULL;
    app->doc.clip_attrs = NULL;
    app->doc.clip_attr_defs = NULL;
    app->doc.clip_attr_count = 0;
    app->doc.clip_para_fmts = NULL;
    app->doc.clip_para_count = 0;
    app->doc.clip_len = 0;
    clip_free_gfx(&app->doc.clip_gfx);
    app->doc.has_clip_gfx = 0;
    app->doc.clip_last_hash = 0;
    fw_plat_clip_clear(unit);
    fw_ui_set_status(app, "Cleared clipboard unit %d", unit);
}

int fw_clip_set_text(FwApp *app, const char *txt)
{
    uint8_t *buf = NULL;
    size_t blen = 0, tlen;
    int unit;
    if (!app || !txt) return 0;
    unit = (int)(app->prefs.clip_unit % 10);
    tlen = strlen(txt);
    if (!build_ftxt_plain(txt, tlen, &buf, &blen)) return 0;
    fw_plat_clip_write(unit, buf, blen);
    clip_hist_record(app, buf, blen, FW_CLIP_KIND_TEXT, (uint8_t)unit, txt);
    free(buf);
    free(app->doc.clip_text);
    free(app->doc.clip_attrs);
    free(app->doc.clip_attr_defs);
    free(app->doc.clip_para_fmts);
    app->doc.clip_text = fw_strdup(txt);
    app->doc.clip_attrs = (uint8_t *)calloc(1, tlen + 1);
    app->doc.clip_attr_defs = NULL;
    app->doc.clip_attr_count = 0;
    app->doc.clip_para_fmts = NULL;
    app->doc.clip_para_count = 0;
    app->doc.clip_len = (int)tlen;
    app->doc.has_clip_gfx = 0;
    app->doc.clip_last_hash = 0;
    return 1;
}

int fw_clip_get_text(FwApp *app, char *out, size_t cap)
{
    uint8_t *iff = NULL;
    size_t ilen = 0;
    int unit;
    if (!app || !out || cap == 0) return 0;
    out[0] = '\0';
    unit = (int)(app->prefs.clip_unit % 10);
    if (fw_plat_clip_read(unit, &iff, &ilen) && iff && ilen >= 12 &&
        memcmp(iff, "FORM", 4) == 0 && memcmp(iff + 8, "FTXT", 4) == 0) {
        uint32_t pos = 12;
        size_t o = 0;
        while (pos + 8 <= ilen) {
            uint32_t clen = fw_read_be32(iff + pos + 4);
            if (pos + 8 + clen > ilen) break;
            if (memcmp(iff + pos, "CHRS", 4) == 0 && clen > 0) {
                size_t cp = clen < (cap - 1 - o) ? clen : (cap - 1 - o);
                memcpy(out + o, iff + pos + 8, cp);
                o += cp;
                out[o] = '\0';
            }
            pos += 8 + clen + (clen & 1U);
        }
        free(iff);
        return (int)o;
    }
    free(iff);
    if (app->doc.clip_text) {
        fw_strlcpy(out, app->doc.clip_text, cap);
        return (int)strlen(out);
    }
    return 0;
}

int fw_clip_unit_summary(int unit, char *out, size_t cap)
{
    char fid[8] = "";
    size_t sz = 0;
    if (!out || cap == 0) return 0;
    if (unit < 0 || unit > 9) unit = 0;
    if (!fw_plat_clip_inspect(unit, fid, &sz)) {
        snprintf(out, cap, "Unit %d: (empty)", unit);
        return 0;
    }
    if (strcmp(fid, "FTXT") == 0) {
        uint8_t *iff = NULL, *chrs = NULL;
        size_t ilen = 0, clen = 0, awrt_len = 0, awpf_len = 0;
        const uint8_t *awrt = NULL, *awpf = NULL;
        if (fw_plat_clip_read(unit, &iff, &ilen) &&
            parse_ftxt_chunks(iff, ilen, &chrs, &clen, &awrt, &awrt_len, &awpf, &awpf_len)) {
            char pv[32];
            sanitize_preview(pv, sizeof(pv), (const char *)chrs, clen);
            snprintf(out, cap, "U%d: FTXT%s%s (%uB) \"%.20s\"",
                     unit, awrt ? "+AWRT" : "", awpf ? "+PF" : "", (unsigned)sz, pv);
            free(chrs);
            free(iff);
            return 1;
        }
        free(chrs);
        free(iff);
    }
    snprintf(out, cap, "Unit %d: FORM %s (%u bytes)", unit, fid, (unsigned)sz);
    return 1;
}

int fw_clip_import_file(FwApp *app, const char *path, char *err, size_t errcap)
{
    FILE *fp;
    long sz;
    uint8_t *buf;
    uint32_t *argb = NULL;
    int w = 0, h = 0, unit;
    if (!app || !path) return 0;
    unit = (int)(app->prefs.clip_unit % 10);
    fp = fopen(path, "rb");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot open %s", path);
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz <= 0 || sz > 16 * 1024 * 1024) { fclose(fp); return 0; }
    buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return 0; }
    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) { free(buf); fclose(fp); return 0; }
    buf[sz] = '\0';
    fclose(fp);

    if (sz >= 12 && memcmp(buf, "FORM", 4) == 0) {
        int ok = fw_plat_clip_write(unit, buf, (size_t)sz);
        if (ok) {
            uint8_t k = FW_CLIP_KIND_TEXT;
            if (memcmp(buf + 8, "ILBM", 4) == 0 || memcmp(buf + 8, "PBM ", 4) == 0) k = FW_CLIP_KIND_IMAGE;
            else if (memcmp(buf + 8, "AWGR", 4) == 0) k = FW_CLIP_KIND_VECTOR;
            else if (memcmp(buf + 8, "FTXT", 4) == 0) k = FW_CLIP_KIND_RICH;
            clip_hist_record(app, buf, (size_t)sz, k, (uint8_t)unit, path);
            fw_ui_set_status(app, "Loaded %s into clip unit %d", path, unit);
        }
        free(buf);
        return ok;
    }
    if (fw_image_decode_mem(buf, (size_t)sz, &argb, &w, &h)) {
        uint8_t *iff = NULL;
        size_t ilen = 0;
        int ok = 0;
        free(buf);
        if (fw_ilbm_encode(argb, w, h, &iff, &ilen)) {
            ok = fw_plat_clip_write(unit, iff, ilen);
            if (ok) {
                char pv[44];
                snprintf(pv, sizeof(pv), "%dx%d %s", w, h, path);
                clip_hist_record(app, iff, ilen, FW_CLIP_KIND_IMAGE, (uint8_t)unit, pv);
                fw_ui_set_status(app, "Loaded image into clip unit %d", unit);
            }
            free(iff);
        }
        free(argb);
        return ok;
    }
    {
        int ok = fw_clip_set_text(app, (const char *)buf);
        if (ok) fw_ui_set_status(app, "Loaded text into clip unit %d", unit);
        free(buf);
        return ok;
    }
}

int fw_clip_export_file(FwApp *app, const char *path, char *err, size_t errcap)
{
    uint8_t *iff = NULL;
    size_t ilen = 0;
    FILE *fp;
    int unit;
    if (!app || !path) return 0;
    unit = (int)(app->prefs.clip_unit % 10);
    if (!fw_plat_clip_read(unit, &iff, &ilen) || !iff || ilen == 0) {
        if (err && errcap) snprintf(err, errcap, "Clipboard unit %d is empty", unit);
        free(iff);
        return 0;
    }
    fp = fopen(path, "wb");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        free(iff);
        return 0;
    }
    fwrite(iff, 1, ilen, fp);
    fclose(fp);
    free(iff);
    fw_ui_set_status(app, "Saved clip unit %d -> %s", unit, path);
    return 1;
}
