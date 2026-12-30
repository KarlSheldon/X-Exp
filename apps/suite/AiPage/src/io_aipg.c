#include "ap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Native big-endian Amiga IFF FORM AIPG container:
 *   VERS: version(2) + page_count(2) + next_box_id(4) + cur_page(2) + reserved(2)
 *   FONT: count(2) + [id(1) + kind(1) + name(48)]*
 *   STAG: count(2) + [name(32) + attr(10) + align(1) + leading(2) + tracking(1)]*
 *   PAGE: slot(2: 0..N-1=body, 0xFFFE=odd tmpl, 0xFFFF=even tmpl) +
 *         width(4) + height(4) + ml(4) + mr(4) + mt(4) + mb(4) +
 *         cols(2) + gutter(4) + show_tmpl(2) + box_count(2)
 *   BOXH: id(4) + type(1) + flags(1: locked|wrap|rounded) + border_w(1) + border_col(1) +
 *         fill_col(1) + pad_dp(1) + align(1) + style_tag(1) +
 *         x(4) + y(4) + w(4) + h(4) +
 *         attr(font_id(1), size_pt(1), style_flags(1), color(1), pos(1), case_mode(1), width_pct(2), oblique(1), scale_mode(1)) +
 *         leading_dp(2) + tracking_dp(1) + reserved(1) +
 *         next_link_id(4) + prev_link_id(4) +
 *         text_len(4) + ilbm_len(4) + caption_len(2)
 *         followed by: text bytes + ilbm bytes + caption bytes
 */

typedef struct ApBuf {
    uint8_t *data;
    size_t   len;
    size_t   cap;
} ApBuf;

static int buf_reserve(ApBuf *b, size_t extra)
{
    if (b->len + extra <= b->cap) return 1;
    size_t ncap = b->cap ? b->cap * 2 : 4096;
    while (ncap < b->len + extra) ncap *= 2;
    uint8_t *nd = (uint8_t *)realloc(b->data, ncap);
    if (!nd) return 0;
    b->data = nd;
    b->cap = ncap;
    return 1;
}

static int buf_put(ApBuf *b, const void *src, size_t n)
{
    if (n == 0) return 1;
    if (!buf_reserve(b, n)) return 0;
    memcpy(b->data + b->len, src, n);
    b->len += n;
    return 1;
}

static int buf_put_u8(ApBuf *b, uint8_t v)  { return buf_put(b, &v, 1); }
static int buf_put_be16(ApBuf *b, uint16_t v) { uint8_t t[2]; fw_write_be16(t, v); return buf_put(b, t, 2); }
static int buf_put_be32(ApBuf *b, uint32_t v) { uint8_t t[4]; fw_write_be32(t, v); return buf_put(b, t, 4); }

static int buf_chunk(ApBuf *b, const char tag[4], const uint8_t *payload, size_t plen)
{
    if (!buf_put(b, tag, 4)) return 0;
    if (!buf_put_be32(b, (uint32_t)plen)) return 0;
    if (plen > 0 && !buf_put(b, payload, plen)) return 0;
    if (plen & 1U) {
        if (!buf_put_u8(b, 0)) return 0;
    }
    return 1;
}

static int write_page_chunks(ApBuf *out, uint16_t slot, const ApPage *pg)
{
    uint8_t pbuf[36];
    int i;
    fw_write_be16(pbuf + 0, slot);
    fw_write_be32(pbuf + 2, (uint32_t)pg->width_dp);
    fw_write_be32(pbuf + 6, (uint32_t)pg->height_dp);
    fw_write_be32(pbuf + 10, (uint32_t)pg->margin_l);
    fw_write_be32(pbuf + 14, (uint32_t)pg->margin_r);
    fw_write_be32(pbuf + 18, (uint32_t)pg->margin_t);
    fw_write_be32(pbuf + 22, (uint32_t)pg->margin_b);
    fw_write_be16(pbuf + 26, (uint16_t)pg->columns);
    fw_write_be32(pbuf + 28, (uint32_t)pg->gutter_dp);
    fw_write_be16(pbuf + 32, (uint16_t)pg->show_template);
    fw_write_be16(pbuf + 34, (uint16_t)pg->box_count);
    if (!buf_chunk(out, "PAGE", pbuf, sizeof(pbuf))) return 0;

    for (i = 0; i < pg->box_count; i++) {
        const ApBox *bx = &pg->boxes[i];
        ApBuf bb;
        uint8_t flags = (uint8_t)((bx->locked ? 1 : 0) | (bx->wrap_around ? 2 : 0) | (bx->rounded ? 4 : 0));
        uint16_t caplen = (uint16_t)strlen(bx->caption);
        uint32_t tlen = (bx->text && bx->text_len > 0) ? (uint32_t)bx->text_len : 0;
        uint32_t ilen = (bx->ilbm_raw && bx->ilbm_raw_len > 0) ? (uint32_t)bx->ilbm_raw_len : 0;
        memset(&bb, 0, sizeof(bb));
        buf_put_be32(&bb, bx->id);
        buf_put_u8(&bb, bx->type);
        buf_put_u8(&bb, flags);
        buf_put_u8(&bb, bx->border_w);
        buf_put_u8(&bb, bx->border_col);
        buf_put_u8(&bb, bx->fill_col);
        buf_put_u8(&bb, bx->pad_dp);
        buf_put_u8(&bb, bx->align);
        buf_put_u8(&bb, bx->style_tag);
        buf_put_be32(&bb, (uint32_t)bx->x);
        buf_put_be32(&bb, (uint32_t)bx->y);
        buf_put_be32(&bb, (uint32_t)bx->w);
        buf_put_be32(&bb, (uint32_t)bx->h);
        buf_put_u8(&bb, bx->attr.font_id);
        buf_put_u8(&bb, bx->attr.size_pt);
        buf_put_u8(&bb, bx->attr.style_flags);
        buf_put_u8(&bb, bx->attr.color);
        buf_put_u8(&bb, bx->attr.position);
        buf_put_u8(&bb, bx->attr.case_mode);
        buf_put_be16(&bb, bx->attr.width_pct);
        buf_put_u8(&bb, (uint8_t)bx->attr.oblique_pct);
        buf_put_u8(&bb, bx->scale_mode);
        buf_put_be16(&bb, bx->leading_dp);
        buf_put_u8(&bb, (uint8_t)bx->tracking_dp);
        buf_put_u8(&bb, 0);
        buf_put_be32(&bb, bx->next_link_id);
        buf_put_be32(&bb, bx->prev_link_id);
        buf_put_be32(&bb, tlen);
        buf_put_be32(&bb, ilen);
        buf_put_be16(&bb, caplen);
        if (tlen > 0) buf_put(&bb, bx->text, tlen);
        if (ilen > 0) buf_put(&bb, bx->ilbm_raw, ilen);
        if (caplen > 0) buf_put(&bb, bx->caption, caplen);
        int ok = buf_chunk(out, "BOXH", bb.data, bb.len);
        free(bb.data);
        if (!ok) return 0;
    }
    return 1;
}

int ap_aipg_serialize(const ApDocument *doc, uint8_t **out, size_t *out_len)
{
    ApBuf body, full;
    uint8_t vers[12];
    int i, fcnt;
    if (!doc || !out || !out_len) return 0;
    *out = NULL;
    *out_len = 0;
    memset(&body, 0, sizeof(body));
    memset(&full, 0, sizeof(full));

    /* VERS chunk */
    fw_write_be16(vers + 0, 2); /* AiPage 2.0 format */
    fw_write_be16(vers + 2, (uint16_t)doc->page_count);
    fw_write_be32(vers + 4, doc->next_box_id);
    fw_write_be16(vers + 8, (uint16_t)doc->cur_page);
    fw_write_be16(vers + 10, 0);
    if (!buf_chunk(&body, "VERS", vers, sizeof(vers))) goto fail;

    /* FONT table chunk */
    fcnt = fw_fonts_count();
    if (fcnt > 0) {
        ApBuf fb;
        memset(&fb, 0, sizeof(fb));
        buf_put_be16(&fb, (uint16_t)fcnt);
        for (i = 0; i < fcnt; i++) {
            FwFontInfo fi;
            uint8_t rec[50];
            memset(rec, 0, sizeof(rec));
            if (fw_fonts_get_info(i, &fi)) {
                rec[0] = (uint8_t)fi.id;
                rec[1] = (uint8_t)fi.kind;
                fw_strlcpy((char *)(rec + 2), fi.name, 48);
            }
            buf_put(&fb, rec, sizeof(rec));
        }
        int ok = buf_chunk(&body, "FONT", fb.data, fb.len);
        free(fb.data);
        if (!ok) goto fail;
    }

    /* STAG style tags */
    {
        ApBuf sb;
        memset(&sb, 0, sizeof(sb));
        buf_put_be16(&sb, (uint16_t)doc->style_tag_count);
        for (i = 0; i < doc->style_tag_count; i++) {
            const ApStyleTag *t = &doc->style_tags[i];
            uint8_t nm[32];
            memset(nm, 0, sizeof(nm));
            fw_strlcpy((char *)nm, t->name, sizeof(nm));
            buf_put(&sb, nm, sizeof(nm));
            buf_put_u8(&sb, t->attr.font_id);
            buf_put_u8(&sb, t->attr.size_pt);
            buf_put_u8(&sb, t->attr.style_flags);
            buf_put_u8(&sb, t->attr.color);
            buf_put_u8(&sb, t->attr.position);
            buf_put_u8(&sb, t->attr.case_mode);
            buf_put_be16(&sb, t->attr.width_pct);
            buf_put_u8(&sb, (uint8_t)t->attr.oblique_pct);
            buf_put_u8(&sb, t->align);
            buf_put_be16(&sb, t->leading_dp);
            buf_put_u8(&sb, (uint8_t)t->tracking_dp);
            buf_put_u8(&sb, 0);
        }
        int ok = buf_chunk(&body, "STAG", sb.data, sb.len);
        free(sb.data);
        if (!ok) goto fail;
    }

    /* Pages + Templates */
    for (i = 0; i < doc->page_count; i++) {
        if (!write_page_chunks(&body, (uint16_t)i, &doc->pages[i])) goto fail;
    }
    if (!write_page_chunks(&body, 0xFFFEU, &doc->tmpl_odd)) goto fail;
    if (!write_page_chunks(&body, 0xFFFFU, &doc->tmpl_even)) goto fail;

    /* Wrap in FORM AIPG */
    if (!buf_put(&full, "FORM", 4)) goto fail;
    if (!buf_put_be32(&full, (uint32_t)(4 + body.len))) goto fail;
    if (!buf_put(&full, "AIPG", 4)) goto fail;
    if (!buf_put(&full, body.data, body.len)) goto fail;

    free(body.data);
    *out = full.data;
    *out_len = full.len;
    return 1;

fail:
    free(body.data);
    free(full.data);
    return 0;
}

int ap_aipg_deserialize(ApDocument *doc, const uint8_t *data, size_t len)
{
    size_t pos = 12;
    uint8_t font_remap[FW_MAX_FONTS];
    ApPage *cur_pg = NULL;
    int i, got_pages = 0;

    if (!doc || !data || len < 12) return 0;
    if (memcmp(data, "FORM", 4) != 0 || memcmp(data + 8, "AIPG", 4) != 0) return 0;

    for (i = 0; i < FW_MAX_FONTS; i++) font_remap[i] = (uint8_t)i;
    ap_doc_reset(doc);

    while (pos + 8 <= len) {
        const uint8_t *tag = data + pos;
        uint32_t clen = fw_read_be32(data + pos + 4);
        const uint8_t *cd = data + pos + 8;
        pos += 8;
        if (pos + clen > len) break;

        if (memcmp(tag, "VERS", 4) == 0 && clen >= 12) {
            uint16_t pcnt = fw_read_be16(cd + 2);
            doc->next_box_id = fw_read_be32(cd + 4);
            if (doc->next_box_id < 1) doc->next_box_id = 1;
            doc->cur_page = (int)fw_read_be16(cd + 8);
            if (pcnt < 1) pcnt = 1;
            if (pcnt > AP_MAX_PAGES) pcnt = AP_MAX_PAGES;
            doc->page_count = (int)pcnt;
            if (doc->cur_page >= doc->page_count) doc->cur_page = 0;
        } else if (memcmp(tag, "FONT", 4) == 0 && clen >= 2) {
            uint16_t fcnt = fw_read_be16(cd);
            size_t fp = 2;
            for (i = 0; i < (int)fcnt && fp + 50 <= clen; i++, fp += 50) {
                uint8_t fid = cd[fp];
                char fname[49];
                memcpy(fname, cd + fp + 2, 48);
                fname[48] = '\0';
                if (fid < FW_MAX_FONTS) {
                    int mapped = fw_fonts_find_by_name(fname);
                    if (mapped >= 0) font_remap[fid] = (uint8_t)mapped;
                }
            }
        } else if (memcmp(tag, "STAG", 4) == 0 && clen >= 2) {
            uint16_t scnt = fw_read_be16(cd);
            size_t sp = 2;
            if (scnt > AP_MAX_STYLE_TAGS) scnt = AP_MAX_STYLE_TAGS;
            doc->style_tag_count = (int)scnt;
            for (i = 0; i < (int)scnt && sp + 46 <= clen; i++, sp += 46) {
                ApStyleTag *t = &doc->style_tags[i];
                memcpy(t->name, cd + sp, 32);
                t->name[31] = '\0';
                t->attr.font_id     = font_remap[cd[sp + 32] < FW_MAX_FONTS ? cd[sp + 32] : 0];
                t->attr.size_pt     = cd[sp + 33];
                t->attr.style_flags = cd[sp + 34];
                t->attr.color       = cd[sp + 35];
                t->attr.position         = cd[sp + 36];
                t->attr.case_mode   = cd[sp + 37];
                t->attr.width_pct   = fw_read_be16(cd + sp + 38);
                t->attr.oblique_pct = (int8_t)cd[sp + 40];
                t->align            = cd[sp + 41];
                t->leading_dp       = fw_read_be16(cd + sp + 42);
                t->tracking_dp      = (int8_t)cd[sp + 44];
            }
        } else if (memcmp(tag, "PAGE", 4) == 0 && clen >= 36) {
            uint16_t slot = fw_read_be16(cd + 0);
            if (slot == 0xFFFEU) cur_pg = &doc->tmpl_odd;
            else if (slot == 0xFFFFU) cur_pg = &doc->tmpl_even;
            else if (slot < AP_MAX_PAGES) {
                cur_pg = &doc->pages[slot];
                if ((int)slot + 1 > got_pages) got_pages = (int)slot + 1;
            } else {
                cur_pg = NULL;
            }
            if (cur_pg) {
                cur_pg->width_dp      = fw_read_be32s(cd + 2);
                cur_pg->height_dp     = fw_read_be32s(cd + 6);
                cur_pg->margin_l      = fw_read_be32s(cd + 10);
                cur_pg->margin_r      = fw_read_be32s(cd + 14);
                cur_pg->margin_t      = fw_read_be32s(cd + 18);
                cur_pg->margin_b      = fw_read_be32s(cd + 22);
                cur_pg->columns       = (int)fw_read_be16(cd + 26);
                cur_pg->gutter_dp     = fw_read_be32s(cd + 28);
                cur_pg->show_template = (int)fw_read_be16(cd + 32);
            }
        } else if (memcmp(tag, "BOXH", 4) == 0 && clen >= 60 && cur_pg) {
            uint32_t bid = fw_read_be32(cd + 0);
            uint8_t btype = cd[4];
            uint8_t flags = cd[5];
            int32_t bx = fw_read_be32s(cd + 12);
            int32_t by = fw_read_be32s(cd + 16);
            int32_t bw = fw_read_be32s(cd + 20);
            int32_t bh = fw_read_be32s(cd + 24);
            ApBox *b = ap_page_add_box(doc, cur_pg, btype, bx, by, bw, bh);
            if (b) {
                size_t bp = 60;
                uint32_t tlen, ilen;
                uint16_t caplen;
                b->id           = bid;
                if (bid >= doc->next_box_id) doc->next_box_id = bid + 1;
                b->locked       = (flags & 1) ? 1 : 0;
                b->wrap_around  = (flags & 2) ? 1 : 0;
                b->rounded      = (flags & 4) ? 1 : 0;
                b->border_w     = cd[6];
                b->border_col   = cd[7];
                b->fill_col     = cd[8];
                b->pad_dp       = cd[9];
                b->align        = cd[10];
                b->style_tag    = cd[11];
                b->attr.font_id     = font_remap[cd[28] < FW_MAX_FONTS ? cd[28] : 0];
                b->attr.size_pt     = cd[29];
                b->attr.style_flags = cd[30];
                b->attr.color       = cd[31];
                b->attr.position         = cd[32];
                b->attr.case_mode   = cd[33];
                b->attr.width_pct   = fw_read_be16(cd + 34);
                b->attr.oblique_pct = (int8_t)cd[36];
                b->scale_mode       = cd[37];
                b->leading_dp       = fw_read_be16(cd + 38);
                b->tracking_dp      = (int8_t)cd[40];
                b->next_link_id     = fw_read_be32(cd + 42);
                b->prev_link_id     = fw_read_be32(cd + 46);
                tlen   = fw_read_be32(cd + 50);
                ilen   = fw_read_be32(cd + 54);
                caplen = fw_read_be16(cd + 58);

                if (tlen > 0 && bp + tlen <= clen) {
                    ap_box_set_text(b, (const char *)(cd + bp), (int)tlen);
                    bp += tlen;
                }
                if (ilen > 0 && bp + ilen <= clen) {
                    b->ilbm_raw = (uint8_t *)malloc(ilen);
                    if (b->ilbm_raw) {
                        memcpy(b->ilbm_raw, cd + bp, ilen);
                        b->ilbm_raw_len = ilen;
                        fw_ilbm_decode(b->ilbm_raw, ilen, &b->argb, &b->img_w, &b->img_h);
                    }
                    bp += ilen;
                }
                if (caplen > 0 && bp + caplen <= clen) {
                    size_t n = caplen < sizeof(b->caption) - 1 ? caplen : sizeof(b->caption) - 1;
                    memcpy(b->caption, cd + bp, n);
                    b->caption[n] = '\0';
                }
            }
        }

        pos += clen + (clen & 1U);
    }

    if (got_pages > doc->page_count) doc->page_count = got_pages;
    doc->modified = 0;
    return 1;
}

int ap_aipg_save(const ApDocument *doc, const char *path, char *err, size_t errcap)
{
    uint8_t *buf = NULL;
    size_t len = 0;
    FILE *fp;
    if (!ap_aipg_serialize(doc, &buf, &len)) {
        if (err) fw_strlcpy(err, "Out of memory serializing AIPG", errcap);
        return 0;
    }
    fp = fopen(path, "wb");
    if (!fp) {
        free(buf);
        if (err) snprintf(err, errcap, "Cannot write '%s'", path);
        return 0;
    }
    if (fwrite(buf, 1, len, fp) != len) {
        fclose(fp);
        free(buf);
        if (err) fw_strlcpy(err, "Write error saving AIPG", errcap);
        return 0;
    }
    fclose(fp);
    free(buf);
    return 1;
}

int ap_aipg_load(ApDocument *doc, const char *path, char *err, size_t errcap)
{
    FILE *fp;
    long sz;
    uint8_t *buf;
    int ok;
    fp = fopen(path, "rb");
    if (!fp) {
        if (err) snprintf(err, errcap, "Cannot open '%s'", path);
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 12 || sz > 32 * 1024 * 1024) {
        fclose(fp);
        if (err) fw_strlcpy(err, "Invalid AIPG file size", errcap);
        return 0;
    }
    buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        fclose(fp);
        if (err) fw_strlcpy(err, "Out of memory loading AIPG", errcap);
        return 0;
    }
    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        fclose(fp);
        free(buf);
        if (err) fw_strlcpy(err, "Read error loading AIPG", errcap);
        return 0;
    }
    fclose(fp);
    ok = ap_aipg_deserialize(doc, buf, (size_t)sz);
    free(buf);
    if (!ok) {
        if (err) fw_strlcpy(err, "Not a valid IFF FORM AIPG file", errcap);
        return 0;
    }
    fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    return 1;
}

/* ==================== Preferences I/O ==================== */

int ap_prefs_save(const ApPrefs *p, const char *path)
{
    FILE *fp;
    if (!p || !path) return 0;
    fp = fopen(path, "wb");
    if (!fp) return 0;
    fprintf(fp, "# AiPage 2.0 Preferences\n");
    fprintf(fp, "TABBED_TOOLBARS=%d\n", p->tabbed_toolbars);
    fprintf(fp, "ACTIVE_TAB=%d\n", p->active_tab);
    fprintf(fp, "SHOW_TB_FILE=%d\n", p->show_tb_file);
    fprintf(fp, "SHOW_TB_TOOLS=%d\n", p->show_tb_tools);
    fprintf(fp, "SHOW_TB_TYPE=%d\n", p->show_tb_type);
    fprintf(fp, "SHOW_TB_INSERT=%d\n", p->show_tb_insert);
    fprintf(fp, "SHOW_RULERS=%d\n", p->show_rulers);
    fprintf(fp, "SHOW_GRID=%d\n", p->show_grid);
    fprintf(fp, "SHOW_GUIDES=%d\n", p->show_guides);
    fprintf(fp, "SNAP_GRID=%d\n", p->snap_grid);
    fprintf(fp, "GRID_DP=%d\n", p->grid_dp);
    fprintf(fp, "DPI=%d\n", p->dpi);
    fprintf(fp, "ASPECT_2X=%d\n", p->aspect_2x);
    fprintf(fp, "LIVE_SPELL=%d\n", p->live_spell);
    fprintf(fp, "CLIP_UNIT=%d\n", p->clip_unit);
    fprintf(fp, "UNIT=%d\n", p->unit);
    fprintf(fp, "DOC_DRAWER=%s\n", p->doc_drawer);
    fprintf(fp, "GFX_DRAWER=%s\n", p->gfx_drawer);
    fprintf(fp, "FONT_DRAWER=%s\n", p->font_drawer);
    fprintf(fp, "DICT_DRAWER=%s\n", p->dict_drawer);
    fprintf(fp, "REXX_DRAWER=%s\n", p->rexx_drawer);
    fclose(fp);
    return 1;
}

int ap_prefs_load(ApPrefs *p, const char *path)
{
    FILE *fp;
    char line[256];
    if (!p || !path) return 0;
    fp = fopen(path, "rb");
    if (!fp) return 0;
    while (fgets(line, sizeof(line), fp)) {
        char *eq = strchr(line, '=');
        char *nl;
        if (!eq || line[0] == '#') continue;
        *eq++ = '\0';
        nl = strpbrk(eq, "\r\n");
        if (nl) *nl = '\0';
        if (strcmp(line, "TABBED_TOOLBARS") == 0) p->tabbed_toolbars = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "ACTIVE_TAB") == 0) p->active_tab = atoi(eq);
        else if (strcmp(line, "SHOW_TB_FILE") == 0) p->show_tb_file = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "SHOW_TB_TOOLS") == 0) p->show_tb_tools = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "SHOW_TB_TYPE") == 0) p->show_tb_type = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "SHOW_TB_INSERT") == 0) p->show_tb_insert = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "SHOW_RULERS") == 0) p->show_rulers = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "SHOW_GRID") == 0) p->show_grid = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "SHOW_GUIDES") == 0) p->show_guides = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "SNAP_GRID") == 0) p->snap_grid = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "GRID_DP") == 0) { int v = atoi(eq); if (v >= 90 && v <= 1440) p->grid_dp = v; }
        else if (strcmp(line, "DPI") == 0) { int v = atoi(eq); if (v >= 36 && v <= 288) p->dpi = v; }
        else if (strcmp(line, "ASPECT_2X") == 0) p->aspect_2x = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "LIVE_SPELL") == 0) p->live_spell = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "CLIP_UNIT") == 0) { int v = atoi(eq); if (v >= 0 && v <= 9) p->clip_unit = v; }
        else if (strcmp(line, "UNIT") == 0) p->unit = atoi(eq);
        else if (strcmp(line, "DOC_DRAWER") == 0) fw_strlcpy(p->doc_drawer, eq, sizeof(p->doc_drawer));
        else if (strcmp(line, "GFX_DRAWER") == 0) fw_strlcpy(p->gfx_drawer, eq, sizeof(p->gfx_drawer));
        else if (strcmp(line, "FONT_DRAWER") == 0) fw_strlcpy(p->font_drawer, eq, sizeof(p->font_drawer));
        else if (strcmp(line, "DICT_DRAWER") == 0) fw_strlcpy(p->dict_drawer, eq, sizeof(p->dict_drawer));
        else if (strcmp(line, "REXX_DRAWER") == 0) fw_strlcpy(p->rexx_drawer, eq, sizeof(p->rexx_drawer));
    }
    if (p->active_tab < 0 || p->active_tab >= AP_TAB_COUNT) p->active_tab = AP_TAB_TOOLS;
    fclose(fp);
    return 1;
}
