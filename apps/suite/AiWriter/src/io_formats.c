#include "fw.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Simple dynamic byte buffer for IFF chunk construction */
typedef struct FwBuf {
    uint8_t *data;
    size_t   len;
    size_t   cap;
} FwBuf;

static int buf_reserve(FwBuf *b, size_t add)
{
    if (b->len + add <= b->cap) return 1;
    size_t ncap = b->cap ? b->cap : 4096;
    uint8_t *nd;
    while (ncap < b->len + add) ncap *= 2;
    nd = (uint8_t *)realloc(b->data, ncap);
    if (!nd) return 0;
    b->data = nd;
    b->cap = ncap;
    return 1;
}

static void buf_bytes(FwBuf *b, const void *src, size_t n)
{
    if (n == 0 || !buf_reserve(b, n)) return;
    memcpy(b->data + b->len, src, n);
    b->len += n;
}

static void buf_u8(FwBuf *b, uint8_t v)  { buf_bytes(b, &v, 1); }
static void buf_be16(FwBuf *b, uint16_t v) { uint8_t t[2]; fw_write_be16(t, v); buf_bytes(b, t, 2); }
static void buf_be32(FwBuf *b, uint32_t v) { uint8_t t[4]; fw_write_be32(t, v); buf_bytes(b, t, 4); }
static void buf_be32s(FwBuf *b, int32_t v) { buf_be32(b, (uint32_t)v); }

static void buf_chunk_hdr(FwBuf *b, const char id[4], size_t *out_len_off)
{
    buf_bytes(b, id, 4);
    *out_len_off = b->len;
    buf_be32(b, 0);
}

static void buf_chunk_end(FwBuf *b, size_t len_off)
{
    uint32_t clen = (uint32_t)(b->len - (len_off + 4));
    fw_write_be32(b->data + len_off, clen);
    if (clen & 1U) buf_u8(b, 0);
}

static void write_attr(FwBuf *b, const FwTextAttr *a)
{
    buf_u8(b, a->font_id);
    buf_u8(b, a->size_pt);
    buf_u8(b, a->leading_pt);
    buf_u8(b, a->style_flags);
    buf_u8(b, a->position);
    buf_u8(b, a->width_pct);
    buf_u8(b, a->case_mode);
    buf_u8(b, a->color_idx);
    buf_u8(b, a->oblique_pct);
    buf_u8(b, 0);
}

static void read_attr(const uint8_t *p, FwTextAttr *a)
{
    memset(a, 0, sizeof(*a));
    a->font_id     = p[0] < FW_MAX_FONTS ? p[0] : 0;
    a->size_pt     = (p[1] >= 6 && p[1] <= 96) ? p[1] : 12;
    a->leading_pt  = p[2];
    a->style_flags = p[3];
    a->position    = p[4];
    a->width_pct   = p[5] ? p[5] : 100;
    a->case_mode   = p[6];
    a->color_idx   = p[7] < FW_COL_COUNT ? p[7] : 0;
    a->oblique_pct = p[8];
}

static void write_pfmt(FwBuf *b, const FwParaFmt *f)
{
    int i;
    buf_be32s(b, f->left_margin);
    buf_be32s(b, f->right_margin);
    buf_be32s(b, f->first_indent);
    buf_be32s(b, f->hot_zone);
    buf_u8(b, f->align);
    buf_u8(b, f->spacing);
    buf_u8(b, f->hyphen_on);
    buf_u8(b, f->page_break_before);
    buf_u8(b, f->style_id);
    buf_u8(b, f->outline_level);
    buf_u8(b, f->tab_count);
    buf_u8(b, f->table_flags);
    for (i = 0; i < f->tab_count && i < FW_MAX_TABS; i++) {
        buf_be32s(b, f->tabs[i].pos_dp);
        buf_u8(b, f->tabs[i].align);
        buf_u8(b, 0);
    }
}

static int read_pfmt(const uint8_t *p, size_t avail, FwParaFmt *f, size_t *consumed)
{
    int i;
    size_t need = 24;
    if (avail < need) return 0;
    memset(f, 0, sizeof(*f));
    f->left_margin  = fw_read_be32s(p + 0);
    f->right_margin = fw_read_be32s(p + 4);
    f->first_indent = fw_read_be32s(p + 8);
    f->hot_zone     = fw_read_be32s(p + 12);
    f->align             = p[16];
    f->spacing           = p[17];
    f->hyphen_on         = p[18];
    f->page_break_before = p[19];
    f->style_id          = p[20];
    f->outline_level     = p[21];
    f->tab_count         = p[22] <= FW_MAX_TABS ? p[22] : FW_MAX_TABS;
    f->table_flags       = p[23];
    need += (size_t)f->tab_count * 6;
    if (avail < need) return 0;
    for (i = 0; i < f->tab_count; i++) {
        f->tabs[i].pos_dp = fw_read_be32s(p + 24 + (size_t)i * 6);
        f->tabs[i].align  = p[24 + (size_t)i * 6 + 4];
    }
    *consumed = need;
    return 1;
}

int fw_save_swrt(FwDocument *doc, const char *path, const FwPrefs *prefs, char *err, size_t errcap)
{
    FwBuf b;
    size_t form_off, c_off;
    int i, s, p;
    FILE *fp;

    memset(&b, 0, sizeof(b));
    if (prefs && prefs->make_backup && fw_plat_file_exists(path)) {
        fw_plat_backup_file(path);
    }

    buf_chunk_hdr(&b, "FORM", &form_off);
    buf_bytes(&b, "SWRT", 4);

    /* FVER */
    {
        const char *ver = "AiWriter 1.0 (IFF:SWRT Amiga 68060)";
        buf_chunk_hdr(&b, "FVER", &c_off);
        buf_bytes(&b, ver, strlen(ver));
        buf_chunk_end(&b, c_off);
    }

    /* DOCP */
    buf_chunk_hdr(&b, "DOCP", &c_off);
    buf_be32s(&b, doc->setup.page_w);
    buf_be32s(&b, doc->setup.page_h);
    buf_u8(&b, doc->setup.landscape);
    buf_u8(&b, doc->setup.columns);
    buf_u8(&b, doc->setup.title_page);
    buf_u8(&b, doc->setup.facing_pages);
    buf_be32s(&b, doc->setup.margin_top);
    buf_be32s(&b, doc->setup.margin_bottom);
    buf_be32s(&b, doc->setup.margin_left);
    buf_be32s(&b, doc->setup.margin_right);
    buf_be32s(&b, doc->setup.header_h);
    buf_be32s(&b, doc->setup.footer_h);
    buf_be32s(&b, doc->setup.col_gap);
    buf_be32s(&b, doc->setup.first_page_num);
    buf_chunk_end(&b, c_off);

    /* FONT (embedded font table for portable TrueType/OpenType/Intellifont references) */
    {
        int fcnt = fw_fonts_count();
        if (fcnt > FW_MAX_FONTS) fcnt = FW_MAX_FONTS;
        buf_chunk_hdr(&b, "FONT", &c_off);
        buf_be16(&b, (uint16_t)fcnt);
        for (i = 0; i < fcnt; i++) {
            FwFontInfo fi;
            uint8_t nbuf[48], pbuf[192];
            memset(&fi, 0, sizeof(fi));
            memset(nbuf, 0, sizeof(nbuf));
            memset(pbuf, 0, sizeof(pbuf));
            fw_fonts_get_info(i, &fi);
            fw_strlcpy((char *)nbuf, fi.name, sizeof(nbuf));
            fw_strlcpy((char *)pbuf, fi.path, sizeof(pbuf));
            buf_u8(&b, (uint8_t)fi.id);
            buf_u8(&b, (uint8_t)fi.kind);
            buf_bytes(&b, nbuf, 48);
            buf_bytes(&b, pbuf, 192);
        }
        buf_chunk_end(&b, c_off);
    }

    /* STYL */
    buf_chunk_hdr(&b, "STYL", &c_off);
    buf_be16(&b, (uint16_t)doc->style_count);
    for (i = 0; i < doc->style_count; i++) {
        uint8_t nbuf[32];
        memset(nbuf, 0, sizeof(nbuf));
        fw_strlcpy((char *)nbuf, doc->styles[i].name, sizeof(nbuf));
        buf_bytes(&b, nbuf, 32);
        write_attr(&b, &doc->styles[i].attr);
        write_pfmt(&b, &doc->styles[i].fmt);
    }
    buf_chunk_end(&b, c_off);

    /* ATTR */
    buf_chunk_hdr(&b, "ATTR", &c_off);
    buf_be16(&b, (uint16_t)doc->attrs.count);
    for (i = 0; i < doc->attrs.count; i++) {
        write_attr(&b, &doc->attrs.items[i]);
    }
    buf_chunk_end(&b, c_off);

    /* SECT (all 5 sections) */
    for (s = 0; s < FW_SEC_COUNT; s++) {
        const FwSection *sec = &doc->secs[s];
        buf_chunk_hdr(&b, "SECT", &c_off);
        buf_u8(&b, (uint8_t)s);
        buf_u8(&b, 0);
        buf_be32(&b, (uint32_t)sec->count);
        for (p = 0; p < sec->count; p++) {
            const FwParagraph *par = &sec->paras[p];
            write_pfmt(&b, &par->fmt);
            buf_be32(&b, (uint32_t)par->len);
            if (par->len > 0) {
                buf_bytes(&b, par->text, (size_t)par->len);
                buf_bytes(&b, par->attr_ids, (size_t)par->len);
            }
        }
        buf_chunk_end(&b, c_off);
    }

    /* GRFX */
    for (i = 0; i < doc->gfx_count; i++) {
        const FwGraphic *g = &doc->gfx[i];
        uint8_t pbuf[256];
        buf_chunk_hdr(&b, "GRFX", &c_off);
        buf_u8(&b, g->type);
        buf_u8(&b, (uint8_t)g->page_idx);
        buf_u8(&b, g->filled);
        buf_u8(&b, g->arrow_end);
        buf_u8(&b, g->locked);
        buf_u8(&b, g->line_width);
        buf_u8(&b, g->stroke_color);
        buf_u8(&b, g->fill_color);
        buf_be32s(&b, g->x);
        buf_be32s(&b, g->y);
        buf_be32s(&b, g->w);
        buf_be32s(&b, g->h);
        buf_be32s(&b, g->z_order);
        buf_be32s(&b, g->crop_l);
        buf_be32s(&b, g->crop_t);
        buf_be32s(&b, g->crop_r);
        buf_be32s(&b, g->crop_b);
        memset(pbuf, 0, sizeof(pbuf));
        fw_strlcpy((char *)pbuf, g->ilbm_path, sizeof(pbuf));
        buf_bytes(&b, pbuf, 256);
        buf_be32(&b, (uint32_t)g->ilbm_raw_len);
        if (g->ilbm_raw && g->ilbm_raw_len > 0) {
            buf_bytes(&b, g->ilbm_raw, g->ilbm_raw_len);
        }
        buf_chunk_end(&b, c_off);
    }

    buf_chunk_end(&b, form_off);

    fp = fopen(path, "wb");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        free(b.data);
        return 0;
    }
    if (fwrite(b.data, 1, b.len, fp) != b.len) {
        if (err && errcap) snprintf(err, errcap, "Write error on %s", path);
        fclose(fp);
        free(b.data);
        return 0;
    }
    fclose(fp);
    free(b.data);
    fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    doc->modified = 0;
    return 1;
}

int fw_load_swrt(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    FILE *fp;
    long sz;
    uint8_t *buf;
    uint32_t form_len, pos;
    int saw_sect = 0;
    uint8_t font_remap[FW_MAX_FONTS];
    int has_font_remap = 0;
    {
        int fi;
        for (fi = 0; fi < FW_MAX_FONTS; fi++) font_remap[fi] = (uint8_t)(fi < FW_FONT_COUNT ? fi : 0);
    }

    fp = fopen(path, "rb");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot open %s", path);
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 12 || sz > 32 * 1024 * 1024) {
        fclose(fp);
        if (err && errcap) snprintf(err, errcap, "Invalid SWRT size");
        return 0;
    }
    buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(fp); return 0; }
    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf); fclose(fp); return 0;
    }
    fclose(fp);

    if (memcmp(buf, "FORM", 4) != 0 || memcmp(buf + 8, "SWRT", 4) != 0) {
        free(buf);
        if (err && errcap) snprintf(err, errcap, "Not an IFF FORM SWRT file");
        return 0;
    }

    fw_doc_clear(doc);
    form_len = fw_read_be32(buf + 4);
    if ((size_t)form_len + 8 > (size_t)sz) form_len = (uint32_t)(sz - 8);

    pos = 12;
    while (pos + 8 <= (size_t)form_len + 8 && pos + 8 <= (size_t)sz) {
        const uint8_t *id = buf + pos;
        uint32_t clen = fw_read_be32(buf + pos + 4);
        const uint8_t *c = buf + pos + 8;
        if (pos + 8 + clen > (size_t)sz) break;

        if (memcmp(id, "DOCP", 4) == 0 && clen >= 44) {
            doc->setup.page_w         = fw_read_be32s(c + 0);
            doc->setup.page_h         = fw_read_be32s(c + 4);
            doc->setup.landscape      = c[8];
            doc->setup.columns        = c[9] >= 1 && c[9] <= 4 ? c[9] : 1;
            doc->setup.title_page     = c[10];
            doc->setup.facing_pages   = c[11];
            doc->setup.margin_top     = fw_read_be32s(c + 12);
            doc->setup.margin_bottom  = fw_read_be32s(c + 16);
            doc->setup.margin_left    = fw_read_be32s(c + 20);
            doc->setup.margin_right   = fw_read_be32s(c + 24);
            doc->setup.header_h       = fw_read_be32s(c + 28);
            doc->setup.footer_h       = fw_read_be32s(c + 32);
            doc->setup.col_gap        = fw_read_be32s(c + 36);
            doc->setup.first_page_num = fw_read_be32s(c + 40);
        } else if (memcmp(id, "FONT", 4) == 0 && clen >= 2) {
            int cnt = (int)fw_read_be16(c);
            size_t off = 2;
            int i;
            has_font_remap = 1;
            if (cnt > FW_MAX_FONTS) cnt = FW_MAX_FONTS;
            for (i = 0; i < cnt && off + 242 <= clen; i++) {
                uint8_t fid = c[off];
                uint8_t kind = c[off + 1];
                char fname[48];
                char fpath[192];
                int resolved = -1;
                memcpy(fname, c + off + 2, 47); fname[47] = '\0';
                memcpy(fpath, c + off + 50, 191); fpath[191] = '\0';
                off += 242;
                (void)kind;
                if (fid >= FW_MAX_FONTS) continue;
                if (fid < FW_FONT_COUNT && fw_strcasecmp(fname, fw_fonts_name(fid)) == 0) {
                    resolved = (int)fid;
                } else {
                    resolved = fw_fonts_find_by_name(fname);
                    if (resolved < 0 && fpath[0]) {
                        resolved = fw_fonts_open_file(fpath);
                    }
                    if (resolved < 0 && kind == FW_FONTTYPE_AMIGAFONT && fname[0]) {
                        resolved = fw_fonts_open_amiga(fname, 0);
                    }
                    if (resolved < 0 && fid < FW_FONT_COUNT) {
                        resolved = (int)fid;
                    }
                    if (resolved < 0) resolved = 0;
                }
                font_remap[fid] = (uint8_t)resolved;
            }
        } else if (memcmp(id, "STYL", 4) == 0 && clen >= 2) {
            int cnt = (int)fw_read_be16(c);
            size_t off = 2;
            int i;
            if (cnt > FW_MAX_STYLES) cnt = FW_MAX_STYLES;
            doc->style_count = 0;
            for (i = 0; i < cnt && off + 42 <= clen; i++) {
                FwStyleDef *st = &doc->styles[doc->style_count];
                size_t used = 0;
                memset(st, 0, sizeof(*st));
                memcpy(st->name, c + off, 31);
                st->name[31] = '\0';
                off += 32;
                read_attr(c + off, &st->attr);
                if (has_font_remap && st->attr.font_id < FW_MAX_FONTS) {
                    st->attr.font_id = font_remap[st->attr.font_id];
                } else if (st->attr.font_id >= fw_fonts_count()) {
                    st->attr.font_id = 0;
                }
                off += 10;
                if (!read_pfmt(c + off, clen - off, &st->fmt, &used)) break;
                off += used;
                doc->style_count++;
            }
        } else if (memcmp(id, "ATTR", 4) == 0 && clen >= 2) {
            int cnt = (int)fw_read_be16(c);
            size_t off = 2;
            int i;
            if (cnt > FW_MAX_ATTRS) cnt = FW_MAX_ATTRS;
            doc->attrs.count = 0;
            for (i = 0; i < cnt && off + 10 <= clen; i++) {
                FwTextAttr *da = &doc->attrs.items[doc->attrs.count++];
                read_attr(c + off, da);
                if (has_font_remap && da->font_id < FW_MAX_FONTS) {
                    da->font_id = font_remap[da->font_id];
                } else if (da->font_id >= fw_fonts_count()) {
                    da->font_id = 0;
                }
                off += 10;
            }
            if (doc->attrs.count == 0) {
                FwTextAttr da; fw_default_attr(&da);
                fw_attr_intern(&doc->attrs, &da);
            }
        } else if (memcmp(id, "SECT", 4) == 0 && clen >= 6) {
            int sidx = (int)c[0];
            uint32_t pcnt = fw_read_be32(c + 2);
            if (sidx >= 0 && sidx < FW_SEC_COUNT && pcnt <= 50000) {
                FwSection *sec = &doc->secs[sidx];
                size_t off = 6;
                uint32_t p;
                while (sec->count > 0) fw_sec_remove_para(sec, sec->count - 1);
                for (p = 0; p < pcnt; p++) {
                    FwParaFmt fmt;
                    size_t used = 0;
                    uint32_t plen;
                    FwParagraph *par;
                    if (!read_pfmt(c + off, clen - off, &fmt, &used)) break;
                    off += used;
                    if (off + 4 > clen) break;
                    plen = fw_read_be32(c + off);
                    off += 4;
                    if (off + (size_t)plen * 2 > clen) break;
                    par = fw_sec_add_para(sec, sec->count, &fmt);
                    if (par && plen > 0) {
                        fw_para_insert_bytes(par, 0, (const char *)(c + off), c + off + plen, (int)plen);
                    }
                    off += (size_t)plen * 2;
                }
                if (sec->count == 0) {
                    FwParaFmt fmt; fw_default_para_fmt(&fmt, &doc->setup);
                    fw_sec_add_para(sec, 0, &fmt);
                }
                saw_sect = 1;
            }
        } else if (memcmp(id, "GRFX", 4) == 0 && clen >= 304) {
            FwGraphic g;
            uint32_t rlen;
            memset(&g, 0, sizeof(g));
            g.type         = c[0];
            g.page_idx     = (int8_t)c[1];
            g.filled       = c[2];
            g.arrow_end    = c[3];
            g.locked       = c[4];
            g.line_width   = c[5] ? c[5] : 1;
            g.stroke_color = c[6];
            g.fill_color   = c[7];
            g.x            = fw_read_be32s(c + 8);
            g.y            = fw_read_be32s(c + 12);
            g.w            = fw_read_be32s(c + 16);
            g.h            = fw_read_be32s(c + 20);
            g.z_order      = fw_read_be32s(c + 24);
            g.crop_l       = fw_read_be32s(c + 28);
            g.crop_t       = fw_read_be32s(c + 32);
            g.crop_r       = fw_read_be32s(c + 36);
            g.crop_b       = fw_read_be32s(c + 40);
            memcpy(g.ilbm_path, c + 44, 255);
            g.ilbm_path[255] = '\0';
            rlen = fw_read_be32(c + 300);
            if (rlen > 0 && 304 + (size_t)rlen <= clen) {
                g.ilbm_raw = (uint8_t *)malloc(rlen);
                if (g.ilbm_raw) {
                    memcpy(g.ilbm_raw, c + 304, rlen);
                    g.ilbm_raw_len = rlen;
                    fw_ilbm_decode(g.ilbm_raw, g.ilbm_raw_len, &g.argb, &g.img_w, &g.img_h);
                }
            } else if (g.type == FW_GFX_ILBM && g.ilbm_path[0]) {
                fw_ilbm_load_file(g.ilbm_path, &g.ilbm_raw, &g.ilbm_raw_len, &g.argb, &g.img_w, &g.img_h);
            }
            fw_doc_add_graphic(doc, &g);
        }

        pos += 8 + clen + (clen & 1U);
    }

    free(buf);
    if (!saw_sect) {
        if (err && errcap) snprintf(err, errcap, "SWRT contained no sections");
        return 0;
    }
    doc->active_sec = FW_SEC_BODY;
    doc->cur_para = 0;
    doc->cur_col = 0;
    doc->sel_active = 0;
    doc->selected_gfx = -1;
    if (doc->secs[FW_SEC_BODY].count > 0 && doc->secs[FW_SEC_BODY].paras[0].len > 0) {
        uint8_t aid = doc->secs[FW_SEC_BODY].paras[0].attr_ids[0];
        if ((int)aid < doc->attrs.count) doc->cur_attr = doc->attrs.items[aid];
    }
    fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    doc->modified = 0;
    return 1;
}

static int io_ends_with_ci(const char *path, const char *ext)
{
    size_t pl, el;
    if (!path || !ext) return 0;
    pl = strlen(path);
    el = strlen(ext);
    if (pl < el) return 0;
    return fw_strcasecmp(path + pl - el, ext) == 0;
}

void fw_insert_ansi_text(FwDocument *doc, const char *txt, size_t len, int parse_styles)
{
    FwTextAttr base_attr;
    size_t i = 0;
    if (!doc || !txt || len == 0) return;
    /* Skip UTF-8 BOM if present */
    if (len >= 3 && (uint8_t)txt[0] == 0xEF && (uint8_t)txt[1] == 0xBB && (uint8_t)txt[2] == 0xBF) {
        i = 3;
    }
    base_attr = doc->cur_attr;
    while (i < len) {
        unsigned char c = (unsigned char)txt[i];
        if (parse_styles && (c == 0x1B || c == 0x9B)) {
            int is_csi = 0;
            size_t j = i + 1;
            if (c == 0x9B) {
                is_csi = 1;
            } else if (j < len && txt[j] == '[') {
                is_csi = 1;
                j++;
            }
            if (is_csi) {
                int params[8];
                int pcnt = 0;
                int cur = -1;
                while (j < len) {
                    unsigned char ch = (unsigned char)txt[j++];
                    if (ch >= '0' && ch <= '9') {
                        if (cur < 0) cur = 0;
                        cur = cur * 10 + (int)(ch - '0');
                    } else if (ch == ';') {
                        if (pcnt < 8) params[pcnt++] = (cur < 0 ? 0 : cur);
                        cur = -1;
                    } else if (ch >= 0x40 && ch <= 0x7E) {
                        if (ch == 'm') {
                            int k;
                            if (pcnt < 8) params[pcnt++] = (cur < 0 ? 0 : cur);
                            for (k = 0; k < pcnt; k++) {
                                switch (params[k]) {
                                    case 0:  doc->cur_attr = base_attr; break;
                                    case 1:  doc->cur_attr.style_flags |= FW_STYLE_BOLD; break;
                                    case 3:  doc->cur_attr.style_flags |= FW_STYLE_ITALIC; break;
                                    case 4:  doc->cur_attr.style_flags |= FW_STYLE_UNDERLINE; break;
                                    case 22: doc->cur_attr.style_flags &= (uint8_t)~FW_STYLE_BOLD; break;
                                    case 23: doc->cur_attr.style_flags &= (uint8_t)~FW_STYLE_ITALIC; break;
                                    case 24: doc->cur_attr.style_flags &= (uint8_t)~FW_STYLE_UNDERLINE; break;
                                    case 30: doc->cur_attr.color_idx = FW_COL_BLACK; break;
                                    case 31: doc->cur_attr.color_idx = FW_COL_RED; break;
                                    case 32: doc->cur_attr.color_idx = FW_COL_GREEN; break;
                                    case 33: doc->cur_attr.color_idx = FW_COL_ORANGE; break;
                                    case 34: doc->cur_attr.color_idx = FW_COL_BLUE; break;
                                    case 35: doc->cur_attr.color_idx = FW_COL_PURPLE; break;
                                    case 39: doc->cur_attr.color_idx = base_attr.color_idx; break;
                                    default: break;
                                }
                            }
                        }
                        break;
                    }
                }
                i = j;
                continue;
            }
        }
        if (c == '\r') {
            i++;
            continue;
        }
        if (c == '\n') {
            fw_doc_split_para(doc);
            i++;
            continue;
        }
        /* Batch contiguous printable/tab bytes for speed */
        {
            size_t start = i;
            char chunk[256];
            size_t cl = 0;
            while (i < len && cl < sizeof(chunk) - 1) {
                unsigned char ch = (unsigned char)txt[i];
                if (ch == '\n' || ch == '\r' || (parse_styles && (ch == 0x1B || ch == 0x9B))) break;
                if (ch == 0) { i++; continue; }
                chunk[cl++] = (char)ch;
                i++;
            }
            (void)start;
            if (cl > 0) {
                chunk[cl] = '\0';
                fw_doc_insert_text(doc, chunk);
            } else {
                i++;
            }
        }
    }
    doc->cur_attr = base_attr;
}

int fw_import_ascii(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    FILE *fp = fopen(path, "rb");
    long sz;
    char *buf;
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot open %s", path);
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0 || sz > 8 * 1024 * 1024) { fclose(fp); return 0; }
    buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return 0; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf); fclose(fp); return 0;
    }
    buf[sz] = '\0';
    fclose(fp);
    fw_doc_clear(doc);
    fw_insert_ansi_text(doc, buf, (size_t)sz, 0);
    free(buf);
    doc->cur_para = 0;
    doc->cur_col = 0;
    fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    doc->modified = 0;
    return 1;
}

int fw_export_ascii(const FwDocument *doc, const char *path, int wrap_cols, char *err, size_t errcap)
{
    FILE *fp = fopen(path, "w");
    const FwSection *sec = &doc->secs[FW_SEC_BODY];
    int p;
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        return 0;
    }
    for (p = 0; p < sec->count; p++) {
        char buf[8192];
        int len, i = 0, col = 0;
        fw_doc_expand_text(doc, 1, sec->paras[p].text, sec->paras[p].len, buf, sizeof(buf));
        len = (int)strlen(buf);
        if (wrap_cols <= 0 || (sec->paras[p].fmt.table_flags & FW_TBL_ROW)) {
            fputs(buf, fp);
            fputc('\n', fp);
        } else {
            while (i < len) {
                if (buf[i] == ' ' && col >= wrap_cols) {
                    fputc('\n', fp);
                    col = 0;
                    i++;
                    continue;
                }
                fputc(buf[i++], fp);
                col++;
            }
            fputc('\n', fp);
        }
    }
    fclose(fp);
    return 1;
}

int fw_import_ftxt(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    FILE *fp = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    uint32_t form_len, pos;
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot open %s", path);
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 12) { fclose(fp); return 0; }
    buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(fp); return 0; }
    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) { free(buf); fclose(fp); return 0; }
    fclose(fp);
    if (memcmp(buf, "FORM", 4) != 0 || memcmp(buf + 8, "FTXT", 4) != 0) {
        free(buf);
        if (err && errcap) snprintf(err, errcap, "Not an IFF FORM FTXT file");
        return 0;
    }
    fw_doc_clear(doc);
    form_len = fw_read_be32(buf + 4);
    if ((size_t)form_len + 8 > (size_t)sz) form_len = (uint32_t)(sz - 8);
    pos = 12;
    while (pos + 8 <= (size_t)form_len + 8 && pos + 8 <= (size_t)sz) {
        uint32_t clen = fw_read_be32(buf + pos + 4);
        if (pos + 8 + clen > (size_t)sz) break;
        if (memcmp(buf + pos, "CHRS", 4) == 0 && clen > 0) {
            fw_insert_ansi_text(doc, (const char *)(buf + pos + 8), (size_t)clen, 1);
        }
        pos += 8 + clen + (clen & 1U);
    }
    free(buf);
    doc->cur_para = 0; doc->cur_col = 0;
    fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    doc->modified = 0;
    return 1;
}

int fw_export_ftxt(const FwDocument *doc, const char *path, char *err, size_t errcap)
{
    FwBuf b;
    size_t form_off, chrs_off;
    const FwSection *sec = &doc->secs[FW_SEC_BODY];
    int p;
    FILE *fp;
    memset(&b, 0, sizeof(b));
    buf_chunk_hdr(&b, "FORM", &form_off);
    buf_bytes(&b, "FTXT", 4);
    buf_chunk_hdr(&b, "CHRS", &chrs_off);
    for (p = 0; p < sec->count; p++) {
        char buf[8192];
        fw_doc_expand_text(doc, 1, sec->paras[p].text, sec->paras[p].len, buf, sizeof(buf));
        buf_bytes(&b, buf, strlen(buf));
        if (p + 1 < sec->count) buf_u8(&b, '\n');
    }
    buf_chunk_end(&b, chrs_off);
    buf_chunk_end(&b, form_off);
    fp = fopen(path, "wb");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        free(b.data); return 0;
    }
    fwrite(b.data, 1, b.len, fp);
    fclose(fp);
    free(b.data);
    return 1;
}

int fw_load_document_auto(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    uint8_t hdr[256];
    FILE *fp = fopen(path, "rb");
    size_t n;
    int has_nul = 0;
    size_t i;

    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot open %s", path);
        return 0;
    }
    n = fread(hdr, 1, sizeof(hdr) - 1, fp);
    hdr[n] = '\0';
    fclose(fp);

    /* 1. Magic-byte detection (priority over file extension) */
    if (n >= 12 && memcmp(hdr, "FORM", 4) == 0 && memcmp(hdr + 8, "SWRT", 4) == 0) {
        return fw_load_swrt(doc, path, err, errcap);
    }
    if (n >= 12 && memcmp(hdr, "FORM", 4) == 0 && memcmp(hdr + 8, "FTXT", 4) == 0) {
        return fw_import_ftxt(doc, path, err, errcap);
    }
    if (n >= 4 && hdr[0] == 'P' && hdr[1] == 'K' && hdr[2] == 3 && hdr[3] == 4) {
        /* Inspect ZIP container entries */
        FILE *zf = fopen(path, "rb");
        if (zf) {
            long zsz;
            uint8_t *zbuf = NULL;
            fseek(zf, 0, SEEK_END);
            zsz = ftell(zf);
            fseek(zf, 0, SEEK_SET);
            if (zsz > 0 && zsz <= 32 * 1024 * 1024) {
                zbuf = (uint8_t *)malloc((size_t)zsz);
                if (zbuf && fread(zbuf, 1, (size_t)zsz, zf) == (size_t)zsz) {
                    int is_docx = fw_zip_has_entry(zbuf, (size_t)zsz, "word/document.xml");
                    int is_xlsx = fw_zip_has_entry(zbuf, (size_t)zsz, "xl/workbook.xml") ||
                                  fw_zip_has_entry(zbuf, (size_t)zsz, "xl/worksheets/sheet1.xml");
                    int is_ods = 0;
                    uint8_t *mt = NULL;
                    size_t mtl = 0;
                    if (fw_zip_read_entry(zbuf, (size_t)zsz, "mimetype", &mt, &mtl) && mt) {
                        if (mtl > 0 && strstr((const char *)mt, "spreadsheet")) is_ods = 1;
                        free(mt);
                    }
                    if (!is_ods && fw_zip_has_entry(zbuf, (size_t)zsz, "content.xml") &&
                        io_ends_with_ci(path, ".ods")) {
                        is_ods = 1;
                    }
                    free(zbuf);
                    fclose(zf);
                    if (is_docx) return fw_import_docx(doc, path, err, errcap);
                    if (is_xlsx) {
                        fw_doc_clear(doc);
                        if (fw_import_xlsx(doc, path, err, errcap)) {
                            fw_strlcpy(doc->filename, path, sizeof(doc->filename));
                            doc->modified = 0;
                            return 1;
                        }
                        return 0;
                    }
                    if (is_ods) {
                        fw_doc_clear(doc);
                        if (fw_import_ods(doc, path, err, errcap)) {
                            fw_strlcpy(doc->filename, path, sizeof(doc->filename));
                            doc->modified = 0;
                            return 1;
                        }
                        return 0;
                    }
                    return fw_import_odt(doc, path, err, errcap);
                }
                free(zbuf);
            }
            fclose(zf);
        }
    }
    if (n >= 5 && fw_strncasecmp((const char *)hdr, "{\\rtf", 5) == 0) {
        return fw_import_rtf(doc, path, err, errcap);
    }
    if (n >= 9 && fw_strncasecmp((const char *)hdr, "@database", 9) == 0) {
        return fw_import_amigaguide(doc, path, err, errcap);
    }
    if (n >= 4 && strncmp((const char *)hdr, "ID;P", 4) == 0) {
        fw_doc_clear(doc);
        if (fw_import_sylk(doc, path, err, errcap)) {
            fw_strlcpy(doc->filename, path, sizeof(doc->filename));
            doc->modified = 0;
            return 1;
        }
        return 0;
    }
    if (n >= 9 && strncmp((const char *)hdr, "TABLE", 5) == 0 && strstr((const char *)hdr, "0,1")) {
        fw_doc_clear(doc);
        if (fw_import_dif(doc, path, err, errcap)) {
            fw_strlcpy(doc->filename, path, sizeof(doc->filename));
            doc->modified = 0;
            return 1;
        }
        return 0;
    }
    {
        const char *h = (const char *)hdr;
        if (n >= 3 && hdr[0] == 0xEF && hdr[1] == 0xBB && hdr[2] == 0xBF) h += 3;
        while (*h == ' ' || *h == '\t' || *h == '\r' || *h == '\n') h++;
        if (fw_strncasecmp(h, "<!doctype html", 14) == 0 ||
            fw_strncasecmp(h, "<html", 5) == 0 ||
            fw_strncasecmp(h, "<body", 5) == 0) {
            return fw_import_html(doc, path, err, errcap);
        }
    }

    /* 2. Extension-based dispatch */
    if (io_ends_with_ci(path, ".rtf"))  return fw_import_rtf(doc, path, err, errcap);
    if (io_ends_with_ci(path, ".docx")) return fw_import_docx(doc, path, err, errcap);
    if (io_ends_with_ci(path, ".odt"))  return fw_import_odt(doc, path, err, errcap);
    if (io_ends_with_ci(path, ".html") || io_ends_with_ci(path, ".htm")) {
        return fw_import_html(doc, path, err, errcap);
    }
    if (io_ends_with_ci(path, ".md") || io_ends_with_ci(path, ".markdown")) {
        return fw_import_markdown(doc, path, err, errcap);
    }
    if (io_ends_with_ci(path, ".guide")) return fw_import_amigaguide(doc, path, err, errcap);
    if (io_ends_with_ci(path, ".csv") || io_ends_with_ci(path, ".tsv") ||
        io_ends_with_ci(path, ".slk") || io_ends_with_ci(path, ".dif") ||
        io_ends_with_ci(path, ".xlsx") || io_ends_with_ci(path, ".ods")) {
        fw_doc_clear(doc);
        if (fw_import_table_file(doc, path, err, errcap)) {
            fw_strlcpy(doc->filename, path, sizeof(doc->filename));
            doc->modified = 0;
            return 1;
        }
        return 0;
    }

    /* 3. Binary check -> OS DataTypes text fallback on AmigaOS */
    for (i = 0; i < n; i++) {
        if (hdr[i] == 0) { has_nul = 1; break; }
    }
    if (has_nul) {
        char *dt_txt = NULL;
        size_t dt_len = 0;
        if (fw_plat_dt_load_text(path, &dt_txt, &dt_len) && dt_txt) {
            fw_doc_clear(doc);
            fw_insert_ansi_text(doc, dt_txt, dt_len, 1);
            free(dt_txt);
            doc->cur_para = 0; doc->cur_col = 0;
            fw_strlcpy(doc->filename, path, sizeof(doc->filename));
            doc->modified = 0;
            return 1;
        }
    }
    return fw_import_ascii(doc, path, err, errcap);
}

static void ps_escape_puts(FILE *fp, const char *s)
{
    while (*s) {
        if (*s == '(' || *s == ')' || *s == '\\') fputc('\\', fp);
        fputc(*s, fp);
        s++;
    }
}

static const char *ps_font_for(int font_id, uint8_t flags)
{
    int b = (flags & FW_STYLE_BOLD) != 0;
    int i = (flags & FW_STYLE_ITALIC) != 0;
    const char *nm = fw_fonts_name(font_id);
    FwFontInfo fi;
    if (fw_fonts_get_info(font_id, &fi) && fi.is_fixed) {
        if (b && i) return "Courier-BoldOblique";
        if (b) return "Courier-Bold";
        if (i) return "Courier-Oblique";
        return "Courier";
    }
    if (nm && (strstr(nm, "Sans") || strstr(nm, "sans") || strstr(nm, "Helvetica") ||
               strstr(nm, "Loma") || strstr(nm, "Xen") || strstr(nm, "xen"))) {
        if (b && i) return "Helvetica-BoldOblique";
        if (b) return "Helvetica-Bold";
        if (i) return "Helvetica-Oblique";
        return "Helvetica";
    }
    if (nm && (strstr(nm, "Mono") || strstr(nm, "Courier") || strstr(nm, "Topaz") ||
               strstr(nm, "Pearl") || strstr(nm, "pearl"))) {
        if (b && i) return "Courier-BoldOblique";
        if (b) return "Courier-Bold";
        if (i) return "Courier-Oblique";
        return "Courier";
    }
    if (b && i) return "Times-BoldItalic";
    if (b) return "Times-Bold";
    if (i) return "Times-Italic";
    return "Times-Roman";
}

int fw_export_ps(const FwDocument *doc, const FwLayout *lay, const char *path, char *err, size_t errcap)
{
    FILE *fp = fopen(path, "w");
    const FwPageSetup *s = &doc->setup;
    int32_t pw_dp = s->landscape ? s->page_h : s->page_w;
    int32_t ph_dp = s->landscape ? s->page_w : s->page_h;
    int pages = lay ? lay->page_count : 1;
    int pg, i;

    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        return 0;
    }

    fprintf(fp, "%%!PS-Adobe-2.0\n");
    fprintf(fp, "%%%%Title: %s\n", doc->filename);
    fprintf(fp, "%%%%Creator: AiWriter %s (Amiga 68060)\n", FW_VERSION);
    fprintf(fp, "%%%%Pages: %d\n", pages);
    fprintf(fp, "%%%%BoundingBox: 0 0 %d %d\n", (int)(pw_dp / 10), (int)(ph_dp / 10));
    fprintf(fp, "%%%%EndComments\n");

    for (pg = 0; pg < pages; pg++) {
        fprintf(fp, "%%%%Page: %d %d\n", pg + 1, pg + 1);
        fprintf(fp, "save\n");

        /* Draw graphics for this page */
        for (i = 0; i < doc->gfx_count; i++) {
            const FwGraphic *g = &doc->gfx[i];
            double gx, gy, gw, gh;
            uint32_t col;
            if (g->page_idx >= 0 && g->page_idx != pg) continue;
            if (g->page_idx == -1 && (pg % 2 == 0)) continue;
            if (g->page_idx == -2 && (pg % 2 == 1)) continue;
            gx = g->x / 10.0;
            gw = g->w / 10.0;
            gh = g->h / 10.0;
            gy = (ph_dp - g->y - g->h) / 10.0;
            col = fw_color_argb(g->stroke_color);
            fprintf(fp, "%.2f %.2f %.2f setrgbcolor %.1f setlinewidth\n",
                    ((col >> 16) & 0xFF) / 255.0,
                    ((col >> 8) & 0xFF) / 255.0,
                    (col & 0xFF) / 255.0,
                    (double)(g->line_width ? g->line_width : 1));
            if (g->type == FW_GFX_LINE || g->type == FW_GFX_ORTHOLINE) {
                fprintf(fp, "newpath %.2f %.2f moveto %.2f %.2f lineto stroke\n",
                        g->x / 10.0, (ph_dp - g->y) / 10.0,
                        (g->x + g->w) / 10.0, (ph_dp - g->y - g->h) / 10.0);
            } else if (g->type == FW_GFX_BOX || g->type == FW_GFX_ROUND_BOX) {
                fprintf(fp, "newpath %.2f %.2f %.2f %.2f rectstroke\n", gx, gy, gw, gh);
            } else if (g->type == FW_GFX_OVAL) {
                fprintf(fp, "gsave %.2f %.2f translate %.2f %.2f scale 0 0 1 0 360 arc stroke grestore\n",
                        gx + gw / 2.0, gy + gh / 2.0, gw / 2.0, gh / 2.0);
            } else if (g->type == FW_GFX_ILBM && g->argb && g->img_w > 0 && g->img_h > 0) {
                int y, x;
                fprintf(fp, "gsave %.2f %.2f translate %.2f %.2f scale\n", gx, gy, gw, gh);
                fprintf(fp, "%d %d 8 [%d 0 0 -%d 0 %d] {<", g->img_w, g->img_h, g->img_w, g->img_h, g->img_h);
                for (y = 0; y < g->img_h; y++) {
                    for (x = 0; x < g->img_w; x++) {
                        uint32_t px = g->argb[y * g->img_w + x];
                        int gray = (int)(((px >> 16) & 0xFF) * 30 + ((px >> 8) & 0xFF) * 59 + (px & 0xFF) * 11) / 100;
                        fprintf(fp, "%02X", gray);
                    }
                    fputc('\n', fp);
                }
                fprintf(fp, ">} image grestore\n");
            }
        }

        /* Draw text lines for body + header + footer on this page */
        if (lay) {
            for (i = 0; i < lay->line_count; i++) {
                const FwLayoutLine *ln = &lay->lines[i];
                const FwParagraph *par;
                int32_t line_tw, cur_x_dp, y_ps_dp;
                int k;
                if (ln->sec_idx == FW_SEC_BODY && ln->page_idx != pg) continue;
                if (ln->sec_idx == FW_SEC_LMASTER && (pg % 2 == 0)) continue;
                if (ln->sec_idx == FW_SEC_RMASTER && (pg % 2 == 1)) continue;
                if (ln->sec_idx >= FW_SEC_COUNT) continue;
                par = &doc->secs[ln->sec_idx].paras[ln->para_idx];
                y_ps_dp = ph_dp - (ln->y_dp + ln->ascent_dp);
                if (par->fmt.table_flags & FW_TBL_ROW) {
                    int ncols = par->fmt.tab_count > 0 ? (int)par->fmt.tab_count : 1;
                    int col_i, cstart = 0;
                    double ry = (ph_dp - ln->y_dp - ln->height_dp) / 10.0;
                    double rh = ln->height_dp / 10.0;
                    double rx0 = ln->x_dp / 10.0;
                    double rw = ((par->fmt.tab_count > 0) ? par->fmt.tabs[ncols - 1].pos_dp : ln->width_dp) / 10.0;
                    if (par->fmt.table_flags & FW_TBL_HEADER) fprintf(fp, "0.86 0.90 0.95 setrgbcolor ");
                    else if (par->fmt.table_flags & FW_TBL_ALT) fprintf(fp, "0.96 0.97 0.98 setrgbcolor ");
                    else fprintf(fp, "1 1 1 setrgbcolor ");
                    fprintf(fp, "%.2f %.2f %.2f %.2f rectfill\n", rx0, ry, rw, rh);
                    fprintf(fp, "0.55 0.62 0.70 setrgbcolor 0.5 setlinewidth %.2f %.2f %.2f %.2f rectstroke\n", rx0, ry, rw, rh);
                    for (col_i = 0; col_i < ncols; col_i++) {
                        int cend = cstart;
                        int32_t cx0_dp = (col_i == 0) ? 0 : par->fmt.tabs[col_i - 1].pos_dp;
                        int32_t cx1_dp = (col_i < par->fmt.tab_count) ? par->fmt.tabs[col_i].pos_dp : ln->width_dp;
                        int32_t cw_dp = cx1_dp - cx0_dp;
                        int32_t tw_dp, tx_dp;
                        const FwTextAttr *a;
                        char cbuf[256];
                        int clen = 0, q;
                        while (cend < par->len && par->text[cend] != '\t') cend++;
                        a = (cstart < par->len) ? &doc->attrs.items[par->attr_ids[cstart]] : &doc->attrs.items[0];
                        for (q = cstart; q < cend && clen < (int)sizeof(cbuf) - 1; q++) cbuf[clen++] = par->text[q];
                        cbuf[clen] = '\0';
                        tw_dp = fw_measure_text_dp(doc, par, cstart, cend, pg + doc->setup.first_page_num);
                        if (col_i < par->fmt.tab_count && par->fmt.tabs[col_i].align == FW_TAB_RIGHT)
                            tx_dp = ln->x_dp + cx1_dp - tw_dp - 40;
                        else
                            tx_dp = ln->x_dp + cx0_dp + 40;
                        if (tx_dp < ln->x_dp + cx0_dp + 20) tx_dp = ln->x_dp + cx0_dp + 20;
                        if (col_i > 0) {
                            fprintf(fp, "0.72 0.77 0.82 setrgbcolor 0.4 setlinewidth newpath %.2f %.2f moveto %.2f %.2f lineto stroke\n",
                                    (ln->x_dp + cx0_dp) / 10.0, ry, (ln->x_dp + cx0_dp) / 10.0, ry + rh);
                        }
                        if (clen > 0 && cw_dp > 40) {
                            uint32_t col = fw_color_argb(a->color_idx);
                            fprintf(fp, "/%s findfont %d scalefont setfont %.2f %.2f %.2f setrgbcolor %.2f %.2f moveto (",
                                    ps_font_for(a->font_id, a->style_flags),
                                    (int)a->size_pt,
                                    ((col >> 16) & 0xFF) / 255.0,
                                    ((col >> 8) & 0xFF) / 255.0,
                                    (col & 0xFF) / 255.0,
                                    tx_dp / 10.0, y_ps_dp / 10.0);
                            ps_escape_puts(fp, cbuf);
                            fprintf(fp, ") show\n");
                        }
                        cstart = (cend < par->len) ? cend + 1 : par->len;
                    }
                    continue;
                }
                line_tw = fw_measure_text_dp(doc, par, ln->start_col, ln->end_col, pg + doc->setup.first_page_num);
                cur_x_dp = ln->x_dp;
                if (par->fmt.align == FW_ALIGN_CENTER && ln->width_dp > line_tw) cur_x_dp += (ln->width_dp - line_tw) / 2;
                else if (par->fmt.align == FW_ALIGN_RIGHT && ln->width_dp > line_tw) cur_x_dp += ln->width_dp - line_tw;
                k = ln->start_col;
                while (k < ln->end_col) {
                    const FwTextAttr *a = &doc->attrs.items[par->attr_ids[k]];
                    char run[1024];
                    int rlen = 0;
                    uint32_t col = fw_color_argb(a->color_idx);
                    while (k < ln->end_col && par->attr_ids[k] == par->attr_ids[ln->start_col + (rlen ? (k - ln->start_col) : 0)]) {
                        if (rlen > 0 && par->attr_ids[k] != par->attr_ids[k - 1]) break;
                        if (par->text[k] == FW_FIELD_START) {
                            char exp[96];
                            int j = k + 1;
                            while (j < ln->end_col && par->text[j] != FW_FIELD_END) j++;
                            if (j < ln->end_col) j++;
                            fw_doc_expand_text(doc, pg + doc->setup.first_page_num, par->text + k, j - k, exp, sizeof(exp));
                            {
                                const char *ep = exp;
                                while (*ep && rlen < (int)sizeof(run) - 1) run[rlen++] = *ep++;
                            }
                            k = j;
                        } else {
                            if (rlen < (int)sizeof(run) - 1) run[rlen++] = par->text[k];
                            k++;
                        }
                    }
                    run[rlen] = '\0';
                    fprintf(fp, "/%s findfont %d scalefont setfont %.2f %.2f %.2f setrgbcolor %.2f %.2f moveto (",
                            ps_font_for(a->font_id, a->style_flags),
                            (int)a->size_pt,
                            ((col >> 16) & 0xFF) / 255.0,
                            ((col >> 8) & 0xFF) / 255.0,
                            (col & 0xFF) / 255.0,
                            cur_x_dp / 10.0, y_ps_dp / 10.0);
                    ps_escape_puts(fp, run);
                    fprintf(fp, ") show\n");
                    cur_x_dp += (int32_t)(rlen * (int)a->size_pt * 5);
                }
            }
        }
        fprintf(fp, "restore showpage\n");
    }
    fprintf(fp, "%%%%EOF\n");
    fclose(fp);
    return 1;
}

/* Split CSV line into fields (simple quote-aware parser) */
static int split_csv(const char *line, char fields[][128], int max_fields)
{
    int cnt = 0;
    const char *p = line;
    while (*p && cnt < max_fields) {
        int i = 0;
        if (*p == '"') {
            p++;
            while (*p && *p != '"' && i < 127) fields[cnt][i++] = *p++;
            if (*p == '"') p++;
            while (*p && *p != ',' && *p != '\n' && *p != '\r') p++;
        } else {
            while (*p && *p != ',' && *p != '\t' && *p != '\n' && *p != '\r' && i < 127) {
                fields[cnt][i++] = *p++;
            }
        }
        fields[cnt][i] = '\0';
        cnt++;
        if (*p == ',' || *p == '\t') p++;
        else break;
    }
    return cnt;
}

int fw_print_merge(const FwDocument *doc, const char *csv_path, const char *out_path,
                   int as_ps, int *out_records, char *err, size_t errcap)
{
    FILE *fc = fopen(csv_path, "r");
    FILE *fo;
    char line[2048];
    char headers[24][128];
    int hcnt = 0, recs = 0;
    const FwSection *sec = &doc->secs[FW_SEC_BODY];

    if (!fc) {
        if (err && errcap) snprintf(err, errcap, "Cannot open merge data %s", csv_path);
        return 0;
    }
    if (!fgets(line, sizeof(line), fc)) {
        fclose(fc);
        if (err && errcap) snprintf(err, errcap, "Empty CSV file");
        return 0;
    }
    hcnt = split_csv(line, headers, 24);
    fo = fopen(out_path, "w");
    if (!fo) {
        fclose(fc);
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", out_path);
        return 0;
    }
    if (as_ps) {
        fprintf(fo, "%%!PS-Adobe-2.0\n%%%%Creator: AiWriter %s Print Merge\n", FW_VERSION);
    }

    while (fgets(line, sizeof(line), fc)) {
        char vals[24][128];
        int vcnt, p;
        int ps_y = 740;
        if (line[0] == '\n' || line[0] == '\r' || line[0] == '\0') continue;
        vcnt = split_csv(line, vals, 24);
        recs++;
        if (as_ps) {
            fprintf(fo, "%%%%Page: %d %d\n/Times-Roman findfont 12 scalefont setfont\n", recs, recs);
        } else if (recs > 1) {
            fprintf(fo, "\n----------------------------------------\n\n");
        }
        for (p = 0; p < sec->count; p++) {
            const FwParagraph *par = &sec->paras[p];
            char out[4096];
            int i = 0, o = 0;
            while (i < par->len && o < (int)sizeof(out) - 1) {
                if (par->text[i] == FW_FIELD_START) {
                    char spec[64];
                    int sl = 0, j = i + 1;
                    const char *rep = "";
                    while (j < par->len && par->text[j] != FW_FIELD_END && sl < 63) spec[sl++] = par->text[j++];
                    spec[sl] = '\0';
                    if (j < par->len) j++;
                    if (fw_strcasecmp(spec, "DATE") == 0) rep = doc->date_str;
                    else if (fw_strcasecmp(spec, "TIME") == 0) rep = doc->time_str;
                    else if (fw_strncasecmp(spec, "MERGE:", 6) == 0) {
                        int k;
                        for (k = 0; k < hcnt && k < vcnt; k++) {
                            if (fw_strcasecmp(headers[k], spec + 6) == 0) { rep = vals[k]; break; }
                        }
                    }
                    while (*rep && o < (int)sizeof(out) - 1) out[o++] = *rep++;
                    i = j;
                } else {
                    out[o++] = par->text[i++];
                }
            }
            out[o] = '\0';
            if (as_ps) {
                fprintf(fo, "54 %d moveto (", ps_y);
                ps_escape_puts(fo, out);
                fprintf(fo, ") show\n");
                ps_y -= 16;
                if (ps_y < 54) ps_y = 740;
            } else {
                fprintf(fo, "%s\n", out);
            }
        }
        if (as_ps) fprintf(fo, "showpage\n");
    }
    if (as_ps) fprintf(fo, "%%%%EOF\n");
    fclose(fo);
    fclose(fc);
    if (out_records) *out_records = recs;
    return 1;
}

int fw_save_prefs(const FwPrefs *p, const char *path)
{
    FILE *fp = fopen(path, "w");
    if (!fp) return 0;
    fprintf(fp, "# AiWriter %s Preferences\n", FW_VERSION);
    fprintf(fp, "UNITS=%u\nRULER_MODE=%u\nSHOW_GUIDES=%u\nMAKE_BACKUP=%u\n",
            (unsigned)p->units, (unsigned)p->ruler_mode,
            (unsigned)p->show_guides, (unsigned)p->make_backup);
    fprintf(fp, "SHOW_TB_ACTION=%u\nSHOW_TB_FORMAT=%u\nSHOW_TB_DRAW=%u\nTABBED_TOOLBARS=%u\nLIVE_SPELL=%u\n",
            (unsigned)p->show_tb_action, (unsigned)p->show_tb_format,
            (unsigned)p->show_tb_draw, (unsigned)p->tabbed_toolbars,
            (unsigned)p->live_spell);
    fprintf(fp, "NO_ICON=%u\nAUTO_SUGGEST=%u\nHYPHEN_DEFAULT=%u\nASCII_WRAP=%u\n",
            (unsigned)p->no_icon, (unsigned)p->auto_suggest,
            (unsigned)p->hyphen_default, (unsigned)p->ascii_wrap_cols);
    fprintf(fp, "SCREEN_DPI_X=%d\nSCREEN_DPI_Y=%d\nCLIP_UNIT=%u\n",
            (int)p->screen_dpi_x, (int)p->screen_dpi_y, (unsigned)p->clip_unit);
    fprintf(fp, "DOCDRAWER=%s\nGFXDRAWER=%s\nMACRODRAWER=%s\nFONTDRAWER=%s\n",
            p->doc_drawer, p->gfx_drawer, p->macro_drawer, p->font_drawer);
    fclose(fp);
    return 1;
}

int fw_load_prefs(FwPrefs *p, const char *path)
{
    FILE *fp = fopen(path, "r");
    char line[256];
    if (!fp) return 0;
    while (fgets(line, sizeof(line), fp)) {
        char *eq, *nl;
        if (line[0] == '#' || line[0] == '\n') continue;
        nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        eq = strchr(line, '=');
        if (!eq) continue;
        *eq++ = '\0';
        if (fw_strcasecmp(line, "UNITS") == 0) p->units = (uint8_t)atoi(eq);
        else if (fw_strcasecmp(line, "RULER_MODE") == 0) p->ruler_mode = (uint8_t)atoi(eq);
        else if (fw_strcasecmp(line, "SHOW_GUIDES") == 0) p->show_guides = (uint8_t)atoi(eq);
        else if (fw_strcasecmp(line, "SHOW_TB_ACTION") == 0) p->show_tb_action = (uint8_t)(atoi(eq) ? 1 : 0);
        else if (fw_strcasecmp(line, "SHOW_TB_FORMAT") == 0) p->show_tb_format = (uint8_t)(atoi(eq) ? 1 : 0);
        else if (fw_strcasecmp(line, "SHOW_TB_DRAW") == 0) p->show_tb_draw = (uint8_t)(atoi(eq) ? 1 : 0);
        else if (fw_strcasecmp(line, "TABBED_TOOLBARS") == 0) p->tabbed_toolbars = (uint8_t)(atoi(eq) ? 1 : 0);
        else if (fw_strcasecmp(line, "LIVE_SPELL") == 0) p->live_spell = (uint8_t)(atoi(eq) ? 1 : 0);
        else if (fw_strcasecmp(line, "MAKE_BACKUP") == 0) p->make_backup = (uint8_t)atoi(eq);
        else if (fw_strcasecmp(line, "NO_ICON") == 0) p->no_icon = (uint8_t)atoi(eq);
        else if (fw_strcasecmp(line, "AUTO_SUGGEST") == 0) p->auto_suggest = (uint8_t)atoi(eq);
        else if (fw_strcasecmp(line, "HYPHEN_DEFAULT") == 0) p->hyphen_default = (uint8_t)atoi(eq);
        else if (fw_strcasecmp(line, "ASCII_WRAP") == 0) p->ascii_wrap_cols = (uint8_t)atoi(eq);
        else if (fw_strcasecmp(line, "SCREEN_DPI_X") == 0) { int v = atoi(eq); if (v >= 36 && v <= 288) p->screen_dpi_x = v; }
        else if (fw_strcasecmp(line, "SCREEN_DPI_Y") == 0) { int v = atoi(eq); if (v >= 36 && v <= 288) p->screen_dpi_y = v; }
        else if (fw_strcasecmp(line, "CLIP_UNIT") == 0) { int v = atoi(eq); if (v >= 0 && v <= 9) p->clip_unit = (uint8_t)v; }
        else if (fw_strcasecmp(line, "DOCDRAWER") == 0) fw_strlcpy(p->doc_drawer, eq, sizeof(p->doc_drawer));
        else if (fw_strcasecmp(line, "GFXDRAWER") == 0) fw_strlcpy(p->gfx_drawer, eq, sizeof(p->gfx_drawer));
        else if (fw_strcasecmp(line, "MACRODRAWER") == 0) fw_strlcpy(p->macro_drawer, eq, sizeof(p->macro_drawer));
        else if (fw_strcasecmp(line, "FONTDRAWER") == 0) fw_strlcpy(p->font_drawer, eq, sizeof(p->font_drawer));
    }
    fclose(fp);
    return 1;
}
