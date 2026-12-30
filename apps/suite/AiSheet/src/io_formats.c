#include "aisheet.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Endian Helpers ==================== */

static void wr_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)(v & 0xFF);
}
static void wr_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF); p[3] = (uint8_t)(v & 0xFF);
}
static uint16_t rd_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | p[3];
}
static void wr_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)(v >> 8);
}
static void wr_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF); p[3] = (uint8_t)(v >> 24);
}
static uint16_t rd_le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t rd_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr_le64_double(uint8_t *p, double v)
{
    uint64_t u = 0;
    memcpy(&u, &v, 8);
    /* Detect host endianness safely for 68k big-endian vs x86 little-endian */
    for (int i = 0; i < 8; i++) p[i] = (uint8_t)((u >> (i * 8)) & 0xFFU);
}

static double rd_le64_double(const uint8_t *p)
{
    uint64_t u = 0;
    for (int i = 0; i < 8; i++) u |= ((uint64_t)p[i] << (i * 8));
    double v = 0.0;
    memcpy(&v, &u, 8);
    return v;
}

/* Dynamic byte buffer */
typedef struct DynBuf {
    uint8_t *data;
    size_t   len;
    size_t   cap;
} DynBuf;

static int db_reserve(DynBuf *b, size_t extra)
{
    if (b->len + extra <= b->cap) return 1;
    size_t nc = b->cap ? b->cap * 2 : 1024;
    while (nc < b->len + extra) nc *= 2;
    uint8_t *nd = (uint8_t *)realloc(b->data, nc);
    if (!nd) return 0;
    b->data = nd;
    b->cap = nc;
    return 1;
}
static void db_put(DynBuf *b, const void *src, size_t n)
{
    if (n == 0 || !db_reserve(b, n)) return;
    memcpy(b->data + b->len, src, n);
    b->len += n;
}
static void db_puts(DynBuf *b, const char *s)
{
    if (s) db_put(b, s, strlen(s));
}
static void db_putc(DynBuf *b, uint8_t c)
{
    db_put(b, &c, 1);
}
static void db_put_be16(DynBuf *b, uint16_t v) { uint8_t t[2]; wr_be16(t, v); db_put(b, t, 2); }
static void db_put_be32(DynBuf *b, uint32_t v) { uint8_t t[4]; wr_be32(t, v); db_put(b, t, 4); }
static void db_put_le16(DynBuf *b, uint16_t v) { uint8_t t[2]; wr_le16(t, v); db_put(b, t, 2); }
static void db_put_le32(DynBuf *b, uint32_t v) { uint8_t t[4]; wr_le32(t, v); db_put(b, t, 4); }

static void db_put_iff_chunk(DynBuf *b, const char id[4], const void *payload, size_t sz)
{
    db_put(b, id, 4);
    db_put_be32(b, (uint32_t)sz);
    if (sz > 0) db_put(b, payload, sz);
    if (sz & 1U) db_putc(b, 0);
}

/* ==================== 1. Native IFF FORM ASHT ==================== */

int as_io_save_asht(const AsWorkbook *wb, const char *path)
{
    if (!wb || !path) return 0;
    DynBuf body = {0};

    /* VERS chunk */
    {
        uint8_t v[8] = { 0, 1, 0, 0, (uint8_t)wb->sheet_count, (uint8_t)wb->active_sheet,
                         (uint8_t)wb->auto_calc, (uint8_t)wb->show_grid };
        db_put_iff_chunk(&body, "VERS", v, sizeof(v));
    }

    for (int s = 0; s < wb->sheet_count; s++) {
        const AsSheet *sh = wb->sheets[s];
        /* SHTN: sheet name + freeze */
        DynBuf sn = {0};
        db_put_be16(&sn, (uint16_t)s);
        db_put_be32(&sn, sh->freeze_col);
        db_put_be32(&sn, sh->freeze_row);
        db_puts(&sn, sh->name);
        db_putc(&sn, 0);
        db_put_iff_chunk(&body, "SHTN", sn.data, sn.len);
        free(sn.data);

        /* COLW */
        if (sh->col_w_count > 0) {
            DynBuf cw = {0};
            for (size_t i = 0; i < sh->col_w_count; i++) {
                db_put_be32(&cw, sh->col_widths[i].index);
                db_put_be16(&cw, (uint16_t)sh->col_widths[i].size);
            }
            db_put_iff_chunk(&body, "COLW", cw.data, cw.len);
            free(cw.data);
        }
        /* ROWH */
        if (sh->row_h_count > 0) {
            DynBuf rh = {0};
            for (size_t i = 0; i < sh->row_h_count; i++) {
                db_put_be32(&rh, sh->row_heights[i].index);
                db_put_be16(&rh, (uint16_t)sh->row_heights[i].size);
            }
            db_put_iff_chunk(&body, "ROWH", rh.data, rh.len);
            free(rh.data);
        }
        /* CELL chunks */
        for (size_t b = 0; b < sh->bucket_count; b++) {
            for (const AsCell *c = sh->buckets[b]; c; c = c->next) {
                if (c->type == AS_CELL_EMPTY && c->style.bg_argb == 0 && c->style.border == 0 && c->style.flags == 0)
                    continue;
                DynBuf cb = {0};
                db_put_be32(&cb, c->col);
                db_put_be32(&cb, c->row);
                db_putc(&cb, c->style.font_id);
                db_putc(&cb, c->style.font_size);
                db_putc(&cb, c->style.flags);
                db_putc(&cb, c->style.align);
                db_putc(&cb, c->style.num_fmt);
                db_putc(&cb, c->style.decimals);
                db_putc(&cb, c->style.border);
                db_putc(&cb, 0);
                db_put_be32(&cb, c->style.fg_argb);
                db_put_be32(&cb, c->style.bg_argb);
                uint32_t rlen = c->raw ? (uint32_t)strlen(c->raw) : 0;
                db_put_be32(&cb, rlen);
                if (rlen > 0) db_put(&cb, c->raw, rlen);
                db_put_iff_chunk(&body, "CELL", cb.data, cb.len);
                free(cb.data);
            }
        }
        /* Objects: OBTX (editable text block), OBCH (chart), OBIM (image) */
        for (int i = 0; i < sh->obj_count; i++) {
            const AsObject *o = &sh->objects[i];
            if (o->type == AS_OBJ_TEXTBLOCK) {
                DynBuf ob = {0};
                db_put_be32(&ob, (uint32_t)o->x);
                db_put_be32(&ob, (uint32_t)o->y);
                db_put_be32(&ob, (uint32_t)o->w);
                db_put_be32(&ob, (uint32_t)o->h);
                db_putc(&ob, (uint8_t)o->font_id);
                db_putc(&ob, (uint8_t)o->font_size);
                db_putc(&ob, o->style_flags);
                db_putc(&ob, (uint8_t)((o->has_border ? 1 : 0) | (o->has_bg ? 2 : 0)));
                db_put_be32(&ob, o->fg_argb);
                db_put_be32(&ob, o->bg_argb);
                db_put_be32(&ob, o->border_argb);
                uint32_t tl = o->text ? (uint32_t)o->text_len : 0;
                db_put_be32(&ob, tl);
                if (tl > 0) db_put(&ob, o->text, tl);
                db_put_iff_chunk(&body, "OBTX", ob.data, ob.len);
                free(ob.data);
            } else if (o->type == AS_OBJ_CHART) {
                DynBuf ob = {0};
                db_put_be32(&ob, (uint32_t)o->x);
                db_put_be32(&ob, (uint32_t)o->y);
                db_put_be32(&ob, (uint32_t)o->w);
                db_put_be32(&ob, (uint32_t)o->h);
                db_put_be32(&ob, (uint32_t)o->chart_kind);
                db_put_be32(&ob, o->c0); db_put_be32(&ob, o->r0);
                db_put_be32(&ob, o->c1); db_put_be32(&ob, o->r1);
                db_puts(&ob, o->chart_title); db_putc(&ob, 0);
                db_put_iff_chunk(&body, "OBCH", ob.data, ob.len);
                free(ob.data);
            } else if (o->type == AS_OBJ_IMAGE && o->argb && o->img_w > 0 && o->img_h > 0) {
                DynBuf ob = {0};
                db_put_be32(&ob, (uint32_t)o->x);
                db_put_be32(&ob, (uint32_t)o->y);
                db_put_be32(&ob, (uint32_t)o->w);
                db_put_be32(&ob, (uint32_t)o->h);
                db_put_be32(&ob, (uint32_t)o->img_w);
                db_put_be32(&ob, (uint32_t)o->img_h);
                for (int k = 0; k < o->img_w * o->img_h; k++) {
                    db_put_be32(&ob, o->argb[k]);
                }
                db_put_iff_chunk(&body, "OBIM", ob.data, ob.len);
                free(ob.data);
            }
        }
    }

    FILE *f = fopen(path, "wb");
    if (!f) { free(body.data); return 0; }
    uint8_t hdr[12];
    memcpy(hdr, "FORM", 4);
    wr_be32(hdr + 4, (uint32_t)(4 + body.len));
    memcpy(hdr + 8, "ASHT", 4);
    int ok = (fwrite(hdr, 1, 12, f) == 12) &&
             (body.len == 0 || fwrite(body.data, 1, body.len, f) == body.len);
    fclose(f);
    free(body.data);
    return ok;
}

int as_io_load_asht(AsWorkbook *wb, const char *path)
{
    if (!wb || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 12 || sz > 64 * 1024 * 1024) { fclose(f); return 0; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);

    if (nr < 12 || memcmp(buf, "FORM", 4) != 0 || memcmp(buf + 8, "ASHT", 4) != 0) {
        free(buf);
        return 0;
    }

    /* Reset existing sheets */
    while (wb->sheet_count > 1) as_wb_delete_sheet(wb, wb->sheet_count - 1);
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;

    int cur_sheet = -1;
    size_t pos = 12;
    while (pos + 8 <= nr) {
        const uint8_t *ck = buf + pos;
        uint32_t cksz = rd_be32(ck + 4);
        pos += 8;
        if (pos + cksz > nr) break;
        const uint8_t *d = buf + pos;

        if (memcmp(ck, "VERS", 4) == 0 && cksz >= 8) {
            saved_auto = d[6];
            wb->show_grid = d[7];
        } else if (memcmp(ck, "SHTN", 4) == 0 && cksz >= 11) {
            const char *name = (const char *)(d + 10);
            if (cur_sheet < 0) {
                cur_sheet = 0;
                as_strlcpy(wb->sheets[0]->name, name, sizeof(wb->sheets[0]->name));
                /* Clear Sheet 0 cells */
                AsSheet *sh0 = wb->sheets[0];
                for (size_t b = 0; b < sh0->bucket_count; b++) {
                    AsCell *c = sh0->buckets[b];
                    while (c) {
                        AsCell *nx = c->next;
                        free(c->raw); free(c->cached_str); free(c);
                        c = nx;
                    }
                    sh0->buckets[b] = NULL;
                }
                sh0->cell_count = 0;
            } else {
                cur_sheet = as_wb_add_sheet(wb, name);
            }
            if (cur_sheet >= 0 && cur_sheet < wb->sheet_count) {
                wb->sheets[cur_sheet]->freeze_col = rd_be32(d + 2);
                wb->sheets[cur_sheet]->freeze_row = rd_be32(d + 6);
            }
        } else if (memcmp(ck, "COLW", 4) == 0 && cur_sheet >= 0) {
            for (size_t p = 0; p + 6 <= cksz; p += 6) {
                as_sheet_set_col_width(wb->sheets[cur_sheet], rd_be32(d + p), (int)rd_be16(d + p + 4));
            }
        } else if (memcmp(ck, "ROWH", 4) == 0 && cur_sheet >= 0) {
            for (size_t p = 0; p + 6 <= cksz; p += 6) {
                as_sheet_set_row_height(wb->sheets[cur_sheet], rd_be32(d + p), (int)rd_be16(d + p + 4));
            }
        } else if (memcmp(ck, "CELL", 4) == 0 && cksz >= 28 && cur_sheet >= 0) {
            uint32_t col = rd_be32(d + 0);
            uint32_t row = rd_be32(d + 4);
            AsCellStyle st = as_default_style();
            st.font_id   = d[8];
            st.font_size = d[9];
            st.flags     = d[10];
            st.align     = d[11];
            st.num_fmt   = d[12];
            st.decimals  = d[13];
            st.border    = d[14];
            st.fg_argb   = rd_be32(d + 16);
            st.bg_argb   = rd_be32(d + 20);
            uint32_t rlen = rd_be32(d + 24);
            if (28U + rlen <= cksz) {
                char *tmp = (char *)malloc(rlen + 1);
                if (tmp) {
                    if (rlen > 0) memcpy(tmp, d + 28, rlen);
                    tmp[rlen] = '\0';
                    as_sheet_set_cell(wb, cur_sheet, col, row, tmp, 0);
                    as_sheet_set_style(wb, cur_sheet, col, row, &st);
                    free(tmp);
                }
            }
        } else if (memcmp(ck, "OBTX", 4) == 0 && cksz >= 36 && cur_sheet >= 0) {
            int x = (int)rd_be32(d + 0), y = (int)rd_be32(d + 4);
            int w = (int)rd_be32(d + 8), h = (int)rd_be32(d + 12);
            uint32_t tl = rd_be32(d + 32);
            if (36U + tl <= cksz) {
                char *tmp = (char *)malloc(tl + 1);
                if (tmp) {
                    if (tl > 0) memcpy(tmp, d + 36, tl);
                    tmp[tl] = '\0';
                    int id = as_sheet_add_textblock(wb->sheets[cur_sheet], tmp, x, y, w, h);
                    AsObject *o = as_sheet_find_object(wb->sheets[cur_sheet], id);
                    if (o) {
                        o->font_id = d[16]; o->font_size = d[17]; o->style_flags = d[18];
                        o->has_border = (d[19] & 1) ? 1 : 0;
                        o->has_bg     = (d[19] & 2) ? 1 : 0;
                        o->fg_argb = rd_be32(d + 20);
                        o->bg_argb = rd_be32(d + 24);
                        o->border_argb = rd_be32(d + 28);
                    }
                    free(tmp);
                }
            }
        } else if (memcmp(ck, "OBCH", 4) == 0 && cksz >= 37 && cur_sheet >= 0) {
            int x = (int)rd_be32(d + 0), y = (int)rd_be32(d + 4);
            int w = (int)rd_be32(d + 8), h = (int)rd_be32(d + 12);
            int kind = (int)rd_be32(d + 16);
            uint32_t c0 = rd_be32(d + 20), r0 = rd_be32(d + 24);
            uint32_t c1 = rd_be32(d + 28), r1 = rd_be32(d + 32);
            as_sheet_add_chart(wb->sheets[cur_sheet], kind, c0, r0, c1, r1, (const char *)(d + 36), x, y, w, h);
        } else if (memcmp(ck, "OBIM", 4) == 0 && cksz >= 24 && cur_sheet >= 0) {
            int x = (int)rd_be32(d + 0), y = (int)rd_be32(d + 4);
            int w = (int)rd_be32(d + 8), h = (int)rd_be32(d + 12);
            int iw = (int)rd_be32(d + 16), ih = (int)rd_be32(d + 20);
            if (iw > 0 && ih > 0 && 24U + (size_t)iw * (size_t)ih * 4U <= cksz) {
                uint32_t *px = (uint32_t *)malloc((size_t)iw * (size_t)ih * 4U);
                if (px) {
                    for (int k = 0; k < iw * ih; k++) px[k] = rd_be32(d + 24 + (size_t)k * 4U);
                    as_sheet_add_image(wb->sheets[cur_sheet], px, iw, ih, x, y, w, h, "");
                    free(px);
                }
            }
        }
        pos += cksz + (cksz & 1U);
    }

    free(buf);
    wb->active_sheet = 0;
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    wb->dirty = 0;
    as_strlcpy(wb->filename, path, sizeof(wb->filename));
    return 1;
}

/* ==================== 2. CSV / TSV (Comma/Tab Delimited) ==================== */

int as_io_save_csv(const AsWorkbook *wb, int sheet_idx, const char *path, char delim)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    const AsSheet *sh = wb->sheets[sheet_idx];
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    uint32_t mr = sh->max_row, mc = sh->max_col;
    if (sh->cell_count == 0) { fclose(f); return 1; }

    for (uint32_t r = 0; r <= mr; r++) {
        for (uint32_t c = 0; c <= mc; c++) {
            const AsCell *cell = as_sheet_get(sh, c, r);
            char val[1024];
            as_sheet_format_cell(wb, cell, val, sizeof(val));
            int need_q = (strchr(val, delim) != NULL || strchr(val, '"') != NULL || strchr(val, '\n') != NULL);
            if (need_q) {
                fputc('"', f);
                for (const char *p = val; *p; p++) {
                    if (*p == '"') fputc('"', f);
                    fputc(*p, f);
                }
                fputc('"', f);
            } else {
                fputs(val, f);
            }
            if (c < mc) fputc(delim, f);
        }
        fputs("\r\n", f);
    }
    fclose(f);
    return 1;
}

int as_io_load_csv(AsWorkbook *wb, int sheet_idx, const char *path, char delim)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;

    uint32_t r = 0, c = 0;
    size_t cap = 256, len = 0;
    char *field = (char *)malloc(cap);
    if (!field) { fclose(f); wb->auto_calc = saved_auto; return 0; }
    int in_quotes = 0, ch;

    while ((ch = fgetc(f)) != EOF) {
        if (in_quotes) {
            if (ch == '"') {
                int nx = fgetc(f);
                if (nx == '"') {
                    if (len + 2 >= cap) { cap *= 2; char *nb = (char *)realloc(field, cap); if (nb) field = nb; }
                    if (len + 1 < cap) field[len++] = '"';
                } else {
                    in_quotes = 0;
                    if (nx != EOF) ungetc(nx, f);
                }
            } else {
                if (len + 2 >= cap) { cap *= 2; char *nb = (char *)realloc(field, cap); if (nb) field = nb; }
                if (len + 1 < cap) field[len++] = (char)ch;
            }
        } else {
            if (ch == '"' && len == 0) {
                in_quotes = 1;
            } else if (ch == delim) {
                field[len] = '\0';
                if (len > 0) as_sheet_set_cell(wb, sheet_idx, c, r, field, 0);
                len = 0;
                c++;
            } else if (ch == '\r') {
                continue;
            } else if (ch == '\n') {
                field[len] = '\0';
                if (len > 0) as_sheet_set_cell(wb, sheet_idx, c, r, field, 0);
                len = 0;
                c = 0;
                r++;
            } else {
                if (len + 2 >= cap) { cap *= 2; char *nb = (char *)realloc(field, cap); if (nb) field = nb; }
                if (len + 1 < cap) field[len++] = (char)ch;
            }
        }
    }
    if (len > 0) {
        field[len] = '\0';
        as_sheet_set_cell(wb, sheet_idx, c, r, field, 0);
    }

    free(field);
    fclose(f);
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    return 1;
}

/* ==================== 3. Lotus 1-2-3 (.wk1) ==================== */

static void wk1_rec(DynBuf *b, uint16_t opcode, const void *payload, uint16_t len)
{
    db_put_le16(b, opcode);
    db_put_le16(b, len);
    if (len > 0) db_put(b, payload, len);
}

int as_io_save_wk1(const AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    const AsSheet *sh = wb->sheets[sheet_idx];
    DynBuf b = {0};

    /* BOF (0x0000): revision 0x0406 (1-2-3 Rel 2) */
    { uint8_t d[2]; wr_le16(d, 0x0406); wk1_rec(&b, 0x0000, d, 2); }

    /* DIMENSIONS (0x0006): c0, r0, c1, r1 */
    {
        uint8_t d[8];
        wr_le16(d + 0, 0); wr_le16(d + 2, 0);
        wr_le16(d + 4, (uint16_t)(sh->max_col > 255 ? 255 : sh->max_col));
        wr_le16(d + 6, (uint16_t)(sh->max_row > 8191 ? 8191 : sh->max_row));
        wk1_rec(&b, 0x0006, d, 8);
    }

    /* COLW1 (0x0008): column width overrides */
    for (size_t i = 0; i < sh->col_w_count; i++) {
        if (sh->col_widths[i].index < 256) {
            uint8_t d[3];
            wr_le16(d, (uint16_t)sh->col_widths[i].index);
            int chars = sh->col_widths[i].size / 8;
            if (chars < 1) chars = 1;
            if (chars > 240) chars = 240;
            d[2] = (uint8_t)chars;
            wk1_rec(&b, 0x0008, d, 3);
        }
    }

    /* Cells */
    for (size_t bk = 0; bk < sh->bucket_count; bk++) {
        for (const AsCell *c = sh->buckets[bk]; c; c = c->next) {
            if (c->type == AS_CELL_EMPTY || c->col > 255 || c->row > 8191) continue;
            uint8_t fmt_byte = 0x71; /* Default General */
            if (c->style.num_fmt == AS_NFMT_FIXED) fmt_byte = (uint8_t)(0x00 | (c->style.decimals & 15));
            else if (c->style.num_fmt == AS_NFMT_CURRENCY) fmt_byte = (uint8_t)(0x20 | (c->style.decimals & 15));
            else if (c->style.num_fmt == AS_NFMT_PERCENT) fmt_byte = (uint8_t)(0x30 | (c->style.decimals & 15));
            else if (c->style.num_fmt == AS_NFMT_COMMA) fmt_byte = (uint8_t)(0x40 | (c->style.decimals & 15));

            if (c->type == AS_CELL_NUMBER) {
                uint8_t d[13];
                d[0] = fmt_byte;
                wr_le16(d + 1, (uint16_t)c->col);
                wr_le16(d + 3, (uint16_t)c->row);
                wr_le64_double(d + 5, c->num_val);
                wk1_rec(&b, 0x000E, d, 13);
            } else if (c->type == AS_CELL_FORMULA && !c->is_str_res) {
                /* FORMULA (0x0010): fmt(1) col(2) row(2) result(8) fsize(2) + minimal constant bytecode */
                uint8_t d[25];
                d[0] = fmt_byte;
                wr_le16(d + 1, (uint16_t)c->col);
                wr_le16(d + 3, (uint16_t)c->row);
                wr_le64_double(d + 5, c->num_val);
                wr_le16(d + 13, 10); /* 1 byte CONST opcode + 8 byte IEEE double + 1 byte RETURN */
                d[15] = 0x00; /* Constant float */
                wr_le64_double(d + 16, c->num_val);
                d[24] = 0x03; /* Return */
                wk1_rec(&b, 0x0010, d, 25);
            } else {
                /* LABEL (0x000F): fmt(1) col(2) row(2) prefix(1) text NUL */
                char txt[240];
                as_sheet_format_cell(wb, c, txt, sizeof(txt));
                size_t tl = strlen(txt);
                uint8_t d[256];
                d[0] = fmt_byte;
                wr_le16(d + 1, (uint16_t)c->col);
                wr_le16(d + 3, (uint16_t)c->row);
                d[5] = (c->style.align == AS_ALIGN_RIGHT) ? '"' :
                       (c->style.align == AS_ALIGN_CENTER ? '^' : '\'');
                memcpy(d + 6, txt, tl);
                d[6 + tl] = '\0';
                wk1_rec(&b, 0x000F, d, (uint16_t)(7 + tl));
            }
        }
    }

    /* EOF (0x0001) */
    wk1_rec(&b, 0x0001, NULL, 0);

    FILE *f = fopen(path, "wb");
    if (!f) { free(b.data); return 0; }
    int ok = (fwrite(b.data, 1, b.len, f) == b.len);
    fclose(f);
    free(b.data);
    return ok;
}

int as_io_load_wk1(AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 6 || sz > 32 * 1024 * 1024) { fclose(f); return 0; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);

    if (rd_le16(buf) != 0x0000) { free(buf); return 0; }
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;

    size_t p = 0;
    while (p + 4 <= nr) {
        uint16_t op = rd_le16(buf + p);
        uint16_t rl = rd_le16(buf + p + 2);
        p += 4;
        if (p + rl > nr) break;
        const uint8_t *d = buf + p;
        if (op == 0x0001) break; /* EOF */
        else if (op == 0x0008 && rl >= 3) {
            uint16_t col = rd_le16(d);
            as_sheet_set_col_width(wb->sheets[sheet_idx], col, (int)d[2] * 8);
        } else if (op == 0x000D && rl >= 7) {
            uint16_t col = rd_le16(d + 1), row = rd_le16(d + 3);
            int16_t iv = (int16_t)rd_le16(d + 5);
            char num[32]; snprintf(num, sizeof(num), "%d", (int)iv);
            as_sheet_set_cell(wb, sheet_idx, col, row, num, 0);
        } else if ((op == 0x000E || op == 0x0010) && rl >= 13) {
            uint16_t col = rd_le16(d + 1), row = rd_le16(d + 3);
            double dv = rd_le64_double(d + 5);
            char num[64]; snprintf(num, sizeof(num), "%.12g", dv);
            as_sheet_set_cell(wb, sheet_idx, col, row, num, 0);
        } else if (op == 0x000F && rl >= 7) {
            uint16_t col = rd_le16(d + 1), row = rd_le16(d + 3);
            char align_ch = (char)d[5];
            size_t tlen = rl - 6;
            char *txt = (char *)malloc(tlen + 1);
            if (txt) {
                memcpy(txt, d + 6, tlen);
                txt[tlen] = '\0';
                as_sheet_set_cell(wb, sheet_idx, col, row, txt, 0);
                AsCell *c = as_sheet_get(wb->sheets[sheet_idx], col, row);
                if (c) {
                    if (align_ch == '"') c->style.align = AS_ALIGN_RIGHT;
                    else if (align_ch == '^') c->style.align = AS_ALIGN_CENTER;
                    else c->style.align = AS_ALIGN_LEFT;
                }
                free(txt);
            }
        }
        p += rl;
    }

    free(buf);
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    return 1;
}

/* ==================== 4. Microsoft Excel BIFF2 (.xls) ==================== */

int as_io_save_xls(const AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    const AsSheet *sh = wb->sheets[sheet_idx];
    DynBuf b = {0};

    /* BOF (0x0009): ver=2, type=0x0010 (worksheet) */
    { uint8_t d[4] = { 2, 0, 0x10, 0 }; wk1_rec(&b, 0x0009, d, 4); }
    /* DIMENSIONS (0x0000): r0, r1+1, c0, c1+1 */
    {
        uint8_t d[8];
        wr_le16(d + 0, 0);
        wr_le16(d + 2, (uint16_t)((sh->max_row > 16382 ? 16382 : sh->max_row) + 1));
        wr_le16(d + 4, 0);
        wr_le16(d + 6, (uint16_t)((sh->max_col > 254 ? 254 : sh->max_col) + 1));
        wk1_rec(&b, 0x0000, d, 8);
    }
    for (size_t bk = 0; bk < sh->bucket_count; bk++) {
        for (const AsCell *c = sh->buckets[bk]; c; c = c->next) {
            if (c->type == AS_CELL_EMPTY || c->col > 254 || c->row > 16382) continue;
            if (c->type == AS_CELL_NUMBER || (c->type == AS_CELL_FORMULA && !c->is_str_res)) {
                /* NUMBER (0x0003): row(2) col(2) attr(3) ieee_double(8) */
                uint8_t d[15];
                wr_le16(d + 0, (uint16_t)c->row);
                wr_le16(d + 2, (uint16_t)c->col);
                d[4] = 0; d[5] = 0; d[6] = 0;
                wr_le64_double(d + 7, c->num_val);
                wk1_rec(&b, 0x0003, d, 15);
            } else {
                /* LABEL (0x0004): row(2) col(2) attr(3) len(1) chars */
                char txt[250];
                as_sheet_format_cell(wb, c, txt, sizeof(txt));
                size_t tl = strlen(txt);
                if (tl > 240) tl = 240;
                uint8_t d[256];
                wr_le16(d + 0, (uint16_t)c->row);
                wr_le16(d + 2, (uint16_t)c->col);
                d[4] = 0; d[5] = 0; d[6] = 0;
                d[7] = (uint8_t)tl;
                memcpy(d + 8, txt, tl);
                wk1_rec(&b, 0x0004, d, (uint16_t)(8 + tl));
            }
        }
    }
    /* EOF (0x000A) */
    wk1_rec(&b, 0x000A, NULL, 0);

    FILE *f = fopen(path, "wb");
    if (!f) { free(b.data); return 0; }
    int ok = (fwrite(b.data, 1, b.len, f) == b.len);
    fclose(f);
    free(b.data);
    return ok;
}

/* ==================== 5. Microsoft Excel OOXML (.xlsx) ==================== */

static uint32_t crc32_calc(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 1U) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
        }
    }
    return ~crc;
}

typedef struct ZipPart {
    char     name[128];
    uint8_t *data;
    size_t   len;
    uint32_t crc;
    uint32_t offset;
} ZipPart;

static void xml_escape(DynBuf *b, const char *s)
{
    if (!s) return;
    for (; *s; s++) {
        if (*s == '&') db_puts(b, "&amp;");
        else if (*s == '<') db_puts(b, "&lt;");
        else if (*s == '>') db_puts(b, "&gt;");
        else if (*s == '"') db_puts(b, "&quot;");
        else if ((unsigned char)*s >= 32 || *s == '\t' || *s == '\n') db_putc(b, (uint8_t)*s);
    }
}

static int write_zip_store(const char *path, ZipPart *parts, int count)
{
    DynBuf z = {0};
    for (int i = 0; i < count; i++) {
        parts[i].crc = crc32_calc(parts[i].data, parts[i].len);
        parts[i].offset = (uint32_t)z.len;
        uint16_t nlen = (uint16_t)strlen(parts[i].name);
        db_put_le32(&z, 0x04034B50U);
        db_put_le16(&z, 20); db_put_le16(&z, 0); db_put_le16(&z, 0); /* store */
        db_put_le16(&z, 0); db_put_le16(&z, 0);
        db_put_le32(&z, parts[i].crc);
        db_put_le32(&z, (uint32_t)parts[i].len);
        db_put_le32(&z, (uint32_t)parts[i].len);
        db_put_le16(&z, nlen); db_put_le16(&z, 0);
        db_put(&z, parts[i].name, nlen);
        db_put(&z, parts[i].data, parts[i].len);
    }
    uint32_t cd_off = (uint32_t)z.len;
    for (int i = 0; i < count; i++) {
        uint16_t nlen = (uint16_t)strlen(parts[i].name);
        db_put_le32(&z, 0x02014B50U);
        db_put_le16(&z, 20); db_put_le16(&z, 20);
        db_put_le16(&z, 0); db_put_le16(&z, 0);
        db_put_le16(&z, 0); db_put_le16(&z, 0);
        db_put_le32(&z, parts[i].crc);
        db_put_le32(&z, (uint32_t)parts[i].len);
        db_put_le32(&z, (uint32_t)parts[i].len);
        db_put_le16(&z, nlen); db_put_le16(&z, 0); db_put_le16(&z, 0);
        db_put_le16(&z, 0); db_put_le16(&z, 0);
        db_put_le32(&z, 0);
        db_put_le32(&z, parts[i].offset);
        db_put(&z, parts[i].name, nlen);
    }
    uint32_t cd_sz = (uint32_t)z.len - cd_off;
    db_put_le32(&z, 0x06054B50U);
    db_put_le16(&z, 0); db_put_le16(&z, 0);
    db_put_le16(&z, (uint16_t)count); db_put_le16(&z, (uint16_t)count);
    db_put_le32(&z, cd_sz);
    db_put_le32(&z, cd_off);
    db_put_le16(&z, 0);

    FILE *f = fopen(path, "wb");
    if (!f) { free(z.data); return 0; }
    int ok = (fwrite(z.data, 1, z.len, f) == z.len);
    fclose(f);
    free(z.data);
    return ok;
}

int as_io_save_xlsx(const AsWorkbook *wb, const char *path)
{
    if (!wb || !path || wb->sheet_count <= 0) return 0;
    int max_parts = 5 + wb->sheet_count;
    ZipPart *parts = (ZipPart *)calloc((size_t)max_parts, sizeof(ZipPart));
    if (!parts) return 0;
    int np = 0;

    /* 1. [Content_Types].xml */
    {
        DynBuf b = {0};
        db_puts(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                    "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
                    "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
                    "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
                    "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
                    "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>");
        for (int s = 0; s < wb->sheet_count; s++) {
            char line[200];
            snprintf(line, sizeof(line),
                "<Override PartName=\"/xl/worksheets/sheet%d.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>",
                s + 1);
            db_puts(&b, line);
        }
        db_puts(&b, "</Types>");
        as_strlcpy(parts[np].name, "[Content_Types].xml", sizeof(parts[np].name));
        parts[np].data = b.data; parts[np].len = b.len; np++;
    }

    /* 2. _rels/.rels */
    {
        const char *rels =
            "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
            "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
            "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
            "</Relationships>";
        as_strlcpy(parts[np].name, "_rels/.rels", sizeof(parts[np].name));
        parts[np].data = (uint8_t *)as_strdup(rels); parts[np].len = strlen(rels); np++;
    }

    /* 3. xl/workbook.xml */
    {
        DynBuf b = {0};
        db_puts(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                    "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
                    "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><sheets>");
        for (int s = 0; s < wb->sheet_count; s++) {
            db_puts(&b, "<sheet name=\"");
            xml_escape(&b, wb->sheets[s]->name);
            char tail[64];
            snprintf(tail, sizeof(tail), "\" sheetId=\"%d\" r:id=\"rId%d\"/>", s + 1, s + 1);
            db_puts(&b, tail);
        }
        db_puts(&b, "</sheets></workbook>");
        as_strlcpy(parts[np].name, "xl/workbook.xml", sizeof(parts[np].name));
        parts[np].data = b.data; parts[np].len = b.len; np++;
    }

    /* 4. xl/_rels/workbook.xml.rels */
    {
        DynBuf b = {0};
        db_puts(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
        for (int s = 0; s < wb->sheet_count; s++) {
            char line[220];
            snprintf(line, sizeof(line),
                "<Relationship Id=\"rId%d\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet%d.xml\"/>",
                s + 1, s + 1);
            db_puts(&b, line);
        }
        char st[220];
        snprintf(st, sizeof(st),
            "<Relationship Id=\"rId%d\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>",
            wb->sheet_count + 1);
        db_puts(&b, st);
        db_puts(&b, "</Relationships>");
        as_strlcpy(parts[np].name, "xl/_rels/workbook.xml.rels", sizeof(parts[np].name));
        parts[np].data = b.data; parts[np].len = b.len; np++;
    }

    /* 5. xl/styles.xml */
    {
        const char *st =
            "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
            "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
            "<fonts count=\"2\"><font><sz val=\"11\"/><name val=\"Liberation Sans\"/></font>"
            "<font><b/><sz val=\"11\"/><name val=\"Liberation Sans\"/></font></fonts>"
            "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill>"
            "<fill><patternFill patternType=\"gray125\"/></fill></fills>"
            "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
            "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
            "<cellXfs count=\"2\">"
            "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
            "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\"/>"
            "</cellXfs></styleSheet>";
        as_strlcpy(parts[np].name, "xl/styles.xml", sizeof(parts[np].name));
        parts[np].data = (uint8_t *)as_strdup(st); parts[np].len = strlen(st); np++;
    }

    /* 6..N. xl/worksheets/sheetN.xml */
    for (int s = 0; s < wb->sheet_count; s++) {
        const AsSheet *sh = wb->sheets[s];
        DynBuf b = {0};
        db_puts(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                    "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><sheetData>");
        if (sh->cell_count > 0) {
            uint32_t mr = sh->max_row, mc = sh->max_col;
            for (uint32_t r = 0; r <= mr; r++) {
                int row_opened = 0;
                for (uint32_t c = 0; c <= mc; c++) {
                    const AsCell *cell = as_sheet_get(sh, c, r);
                    if (!cell || cell->type == AS_CELL_EMPTY) continue;
                    if (!row_opened) {
                        char rh[48];
                        snprintf(rh, sizeof(rh), "<row r=\"%u\">", (unsigned)(r + 1));
                        db_puts(&b, rh);
                        row_opened = 1;
                    }
                    char cname[16], ref[32];
                    as_col_to_name(c, cname, sizeof(cname));
                    snprintf(ref, sizeof(ref), "%s%u", cname, (unsigned)(r + 1));
                    int bold = (cell->style.flags & AS_STYLE_BOLD) ? 1 : 0;

                    if (cell->type == AS_CELL_NUMBER) {
                        char buf[128];
                        snprintf(buf, sizeof(buf), "<c r=\"%s\" s=\"%d\"><v>%.12g</v></c>", ref, bold, cell->num_val);
                        db_puts(&b, buf);
                    } else if (cell->type == AS_CELL_FORMULA && cell->raw) {
                        const char *expr = (cell->raw[0] == '=' || cell->raw[0] == '@') ? cell->raw + 1 : cell->raw;
                        char buf[64];
                        snprintf(buf, sizeof(buf), "<c r=\"%s\" s=\"%d\"><f>", ref, bold);
                        db_puts(&b, buf);
                        xml_escape(&b, expr);
                        if (cell->is_str_res) {
                            db_puts(&b, "</f><v>");
                            xml_escape(&b, cell->cached_str ? cell->cached_str : "");
                            db_puts(&b, "</v></c>");
                        } else {
                            snprintf(buf, sizeof(buf), "</f><v>%.12g</v></c>", cell->num_val);
                            db_puts(&b, buf);
                        }
                    } else {
                        char buf[64];
                        snprintf(buf, sizeof(buf), "<c r=\"%s\" s=\"%d\" t=\"inlineStr\"><is><t>", ref, bold);
                        db_puts(&b, buf);
                        const char *txt = (cell->raw && cell->raw[0] == '\'') ? cell->raw + 1 : (cell->raw ? cell->raw : "");
                        xml_escape(&b, txt);
                        db_puts(&b, "</t></is></c>");
                    }
                }
                if (row_opened) db_puts(&b, "</row>");
            }
        }
        db_puts(&b, "</sheetData></worksheet>");
        snprintf(parts[np].name, sizeof(parts[np].name), "xl/worksheets/sheet%d.xml", s + 1);
        parts[np].data = b.data; parts[np].len = b.len; np++;
    }

    int ok = write_zip_store(path, parts, np);
    for (int i = 0; i < np; i++) free(parts[i].data);
    free(parts);
    return ok;
}

static void xml_unescape_into(const char *src, size_t n, char *dst, size_t cap)
{
    size_t o = 0;
    for (size_t i = 0; i < n && o + 1 < cap; i++) {
        if (src[i] == '&') {
            if (i + 4 < n && memcmp(src + i, "&amp;", 5) == 0) { dst[o++] = '&'; i += 4; continue; }
            if (i + 3 < n && memcmp(src + i, "&lt;", 4) == 0)  { dst[o++] = '<'; i += 3; continue; }
            if (i + 3 < n && memcmp(src + i, "&gt;", 4) == 0)  { dst[o++] = '>'; i += 3; continue; }
            if (i + 5 < n && memcmp(src + i, "&quot;", 6) == 0){ dst[o++] = '"'; i += 5; continue; }
        }
        dst[o++] = src[i];
    }
    dst[o] = '\0';
}

/* Load stored .xlsx workbook (round-trips AiSheet & uncompressed OOXML spreadsheets) */
int as_io_load_xlsx(AsWorkbook *wb, const char *path)
{
    if (!wb || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 30 || sz > 32 * 1024 * 1024) { fclose(f); return 0; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);

    if (rd_le32(buf) != 0x04034B50U) { free(buf); return 0; }

    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    int sheets_loaded = 0;
    size_t p = 0;

    while (p + 30 <= nr && rd_le32(buf + p) == 0x04034B50U) {
        uint16_t method = rd_le16(buf + p + 8);
        uint32_t csz = rd_le32(buf + p + 18);
        uint16_t nlen = rd_le16(buf + p + 26);
        uint16_t xlen = rd_le16(buf + p + 28);
        p += 30;
        if (p + nlen + xlen + csz > nr) break;
        char fname[128];
        size_t cp = (nlen < 127) ? nlen : 127;
        memcpy(fname, buf + p, cp); fname[cp] = '\0';
        const char *xml = (const char *)(buf + p + nlen + xlen);
        p += nlen + xlen + csz;

        if (method == 0 && strncmp(fname, "xl/worksheets/sheet", 19) == 0) {
            int sidx = sheets_loaded;
            if (sidx >= wb->sheet_count) as_wb_add_sheet(wb, NULL);
            sheets_loaded++;

            const char *cur = xml;
            const char *end = xml + csz;
            while (cur < end) {
                const char *ctag = strstr(cur, "<c ");
                if (!ctag || ctag >= end) break;
                const char *cend = strstr(ctag, "</c>");
                if (!cend || cend >= end) break;
                const char *rattr = strstr(ctag, "r=\"");
                if (rattr && rattr < cend) {
                    rattr += 3;
                    uint32_t col = 0, row = 0;
                    if (as_parse_cell_ref(rattr, &col, &row, NULL)) {
                        const char *ftag = strstr(ctag, "<f>");
                        const char *ttag = strstr(ctag, "<t>");
                        const char *vtag = strstr(ctag, "<v>");
                        char val[1024];
                        if (ftag && ftag < cend) {
                            const char *fe = strstr(ftag + 3, "</f>");
                            if (fe && fe < cend) {
                                val[0] = '=';
                                xml_unescape_into(ftag + 3, (size_t)(fe - (ftag + 3)), val + 1, sizeof(val) - 1);
                                as_sheet_set_cell(wb, sidx, col, row, val, 0);
                            }
                        } else if (ttag && ttag < cend) {
                            const char *te = strstr(ttag + 3, "</t>");
                            if (te && te < cend) {
                                xml_unescape_into(ttag + 3, (size_t)(te - (ttag + 3)), val, sizeof(val));
                                as_sheet_set_cell(wb, sidx, col, row, val, 0);
                            }
                        } else if (vtag && vtag < cend) {
                            const char *ve = strstr(vtag + 3, "</v>");
                            if (ve && ve < cend) {
                                xml_unescape_into(vtag + 3, (size_t)(ve - (vtag + 3)), val, sizeof(val));
                                as_sheet_set_cell(wb, sidx, col, row, val, 0);
                            }
                        }
                    }
                }
                cur = cend + 4;
            }
        }
    }

    free(buf);
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    return sheets_loaded > 0;
}

/* ==================== 6. IFF FORM FTXT (Amiga DataTypes Text) ==================== */

int as_io_save_ftxt(const AsWorkbook *wb, int sheet_idx, const char *path, int selection_only)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    const AsSheet *sh = wb->sheets[sheet_idx];
    uint32_t c0 = 0, r0 = 0, c1 = sh->max_col, r1 = sh->max_row;
    if (selection_only) as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);

    DynBuf txt = {0};
    for (uint32_t r = r0; r <= r1; r++) {
        for (uint32_t c = c0; c <= c1; c++) {
            char v[512];
            as_sheet_format_cell(wb, as_sheet_get(sh, c, r), v, sizeof(v));
            db_puts(&txt, v);
            if (c < c1) db_putc(&txt, '\t');
        }
        db_putc(&txt, '\n');
    }
    db_putc(&txt, 0);

    int ok = as_plat_dt_export_text(path, (const char *)txt.data);
    if (!ok) {
        DynBuf iff = {0};
        db_put_iff_chunk(&iff, "CHRS", txt.data, txt.len > 0 ? txt.len - 1 : 0);
        FILE *f = fopen(path, "wb");
        if (f) {
            uint8_t hdr[12];
            memcpy(hdr, "FORM", 4);
            wr_be32(hdr + 4, (uint32_t)(4 + iff.len));
            memcpy(hdr + 8, "FTXT", 4);
            ok = (fwrite(hdr, 1, 12, f) == 12) &&
                 (iff.len == 0 || fwrite(iff.data, 1, iff.len, f) == iff.len);
            fclose(f);
        }
        free(iff.data);
    }
    free(txt.data);
    return ok;
}

int as_io_load_ftxt(AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 12 || sz > 16 * 1024 * 1024) { fclose(f); return 0; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);

    if (nr < 12 || memcmp(buf, "FORM", 4) != 0 || memcmp(buf + 8, "FTXT", 4) != 0) {
        free(buf);
        return 0;
    }
    DynBuf txt = {0};
    size_t pos = 12;
    while (pos + 8 <= nr) {
        uint32_t cksz = rd_be32(buf + pos + 4);
        if (pos + 8 + cksz > nr) break;
        if (memcmp(buf + pos, "CHRS", 4) == 0 && cksz > 0) {
            db_put(&txt, buf + pos + 8, cksz);
        }
        pos += 8 + cksz + (cksz & 1U);
    }
    free(buf);
    db_putc(&txt, 0);
    if (txt.data && txt.len > 1) {
        as_sheet_paste_tsv(wb, sheet_idx, 0, 0, (const char *)txt.data);
        free(txt.data);
        return 1;
    }
    free(txt.data);
    return 0;
}

/* ==================== 7. Microsoft Excel BIFF2/3/4/5 Load (.xls) ==================== */

int as_io_load_xls(AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 8 || sz > 32 * 1024 * 1024) { fclose(f); return 0; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);

    uint16_t op0 = rd_le16(buf);
    if (op0 != 0x0009 && op0 != 0x0209 && op0 != 0x0409 && op0 != 0x0809) {
        free(buf);
        return 0;
    }

    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    size_t p = 0;
    int cells = 0;
    while (p + 4 <= nr) {
        uint16_t op = rd_le16(buf + p);
        uint16_t rl = rd_le16(buf + p + 2);
        p += 4;
        if (p + rl > nr) break;
        const uint8_t *d = buf + p;

        if (op == 0x000A) break; /* EOF */
        else if (op == 0x0002 && rl >= 9) { /* BIFF2 INTEGER */
            uint16_t row = rd_le16(d), col = rd_le16(d + 2);
            uint16_t iv = rd_le16(d + 7);
            char num[32]; snprintf(num, sizeof(num), "%u", (unsigned)iv);
            as_sheet_set_cell(wb, sheet_idx, col, row, num, 0);
            cells++;
        } else if ((op == 0x0003 && rl >= 15) || (op == 0x0203 && rl >= 14)) { /* NUMBER */
            uint16_t row = rd_le16(d), col = rd_le16(d + 2);
            double dv = rd_le64_double(d + ((op == 0x0003) ? 7 : 6));
            char num[64]; snprintf(num, sizeof(num), "%.12g", dv);
            as_sheet_set_cell(wb, sheet_idx, col, row, num, 0);
            cells++;
        } else if (op == 0x027E && rl >= 10) { /* BIFF3-8 RK */
            uint16_t row = rd_le16(d), col = rd_le16(d + 2);
            uint32_t rk = rd_le32(d + 6);
            double dv = 0.0;
            if (rk & 2U) {
                dv = (double)((int32_t)rk >> 2);
            } else {
                uint8_t raw8[8] = {0,0,0,0,0,0,0,0};
                uint32_t hi = rk & 0xFFFFFFFCU;
                wr_le32(raw8 + 4, hi);
                dv = rd_le64_double(raw8);
            }
            if (rk & 1U) dv /= 100.0;
            char num[64]; snprintf(num, sizeof(num), "%.12g", dv);
            as_sheet_set_cell(wb, sheet_idx, col, row, num, 0);
            cells++;
        } else if ((op == 0x0004 && rl >= 8) || (op == 0x0204 && rl >= 8)) { /* LABEL */
            uint16_t row = rd_le16(d), col = rd_le16(d + 2);
            size_t slen = (op == 0x0004) ? (size_t)d[7] : (size_t)rd_le16(d + 6);
            size_t off  = (op == 0x0004) ? 8 : 8;
            if (off + slen <= rl) {
                char *txt = (char *)malloc(slen + 1);
                if (txt) {
                    memcpy(txt, d + off, slen); txt[slen] = '\0';
                    as_sheet_set_cell(wb, sheet_idx, col, row, txt, 0);
                    free(txt);
                    cells++;
                }
            }
        } else if ((op == 0x0006 || op == 0x0406) && rl >= 15) { /* FORMULA cached value */
            uint16_t row = rd_le16(d), col = rd_le16(d + 2);
            double dv = rd_le64_double(d + ((op == 0x0006) ? 7 : 6));
            if (isfinite(dv)) {
                char num[64]; snprintf(num, sizeof(num), "%.12g", dv);
                as_sheet_set_cell(wb, sheet_idx, col, row, num, 0);
                cells++;
            }
        }
        p += rl;
    }

    free(buf);
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    return cells > 0 || op0 == 0x0009;
}

/* ==================== 8. OpenDocument Spreadsheet (.ods) ==================== */

int as_io_save_ods(const AsWorkbook *wb, const char *path)
{
    if (!wb || !path || wb->sheet_count <= 0) return 0;
    ZipPart parts[3];
    memset(parts, 0, sizeof(parts));

    /* 1. mimetype (must be first, uncompressed) */
    const char *mime = "application/vnd.oasis.opendocument.spreadsheet";
    as_strlcpy(parts[0].name, "mimetype", sizeof(parts[0].name));
    parts[0].data = (uint8_t *)as_strdup(mime);
    parts[0].len  = strlen(mime);

    /* 2. META-INF/manifest.xml */
    const char *mf =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" manifest:version=\"1.2\">"
        "<manifest:file-entry manifest:full-path=\"/\" manifest:media-type=\"application/vnd.oasis.opendocument.spreadsheet\"/>"
        "<manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/>"
        "</manifest:manifest>";
    as_strlcpy(parts[1].name, "META-INF/manifest.xml", sizeof(parts[1].name));
    parts[1].data = (uint8_t *)as_strdup(mf);
    parts[1].len  = strlen(mf);

    /* 3. content.xml */
    DynBuf b = {0};
    db_puts(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
                "xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\" "
                "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" office:version=\"1.2\">"
                "<office:body><office:spreadsheet>");
    for (int s = 0; s < wb->sheet_count; s++) {
        const AsSheet *sh = wb->sheets[s];
        db_puts(&b, "<table:table table:name=\"");
        xml_escape(&b, sh->name);
        db_puts(&b, "\">");
        uint32_t mr = sh->cell_count ? sh->max_row : 0;
        uint32_t mc = sh->cell_count ? sh->max_col : 0;
        for (uint32_t r = 0; r <= mr; r++) {
            db_puts(&b, "<table:table-row>");
            for (uint32_t c = 0; c <= mc; c++) {
                const AsCell *cl = as_sheet_get(sh, c, r);
                if (!cl || cl->type == AS_CELL_EMPTY) {
                    db_puts(&b, "<table:table-cell/>");
                } else if (cl->type == AS_CELL_FORMULA && cl->raw) {
                    db_puts(&b, "<table:table-cell table:formula=\"of:");
                    xml_escape(&b, cl->raw);
                    if (cl->is_str_res) {
                        db_puts(&b, "\" office:value-type=\"string\"><text:p>");
                        xml_escape(&b, cl->cached_str ? cl->cached_str : "");
                        db_puts(&b, "</text:p></table:table-cell>");
                    } else {
                        char nbuf[96];
                        snprintf(nbuf, sizeof(nbuf), "\" office:value-type=\"float\" office:value=\"%.12g\"><text:p>%.12g</text:p></table:table-cell>",
                                 cl->num_val, cl->num_val);
                        db_puts(&b, nbuf);
                    }
                } else if (cl->type == AS_CELL_NUMBER) {
                    char nbuf[128];
                    snprintf(nbuf, sizeof(nbuf), "<table:table-cell office:value-type=\"float\" office:value=\"%.12g\"><text:p>%.12g</text:p></table:table-cell>",
                             cl->num_val, cl->num_val);
                    db_puts(&b, nbuf);
                } else {
                    char txt[512];
                    as_sheet_format_cell(wb, cl, txt, sizeof(txt));
                    db_puts(&b, "<table:table-cell office:value-type=\"string\"><text:p>");
                    xml_escape(&b, txt);
                    db_puts(&b, "</text:p></table:table-cell>");
                }
            }
            db_puts(&b, "</table:table-row>");
        }
        db_puts(&b, "</table:table>");
    }
    db_puts(&b, "</office:spreadsheet></office:body></office:document-content>");
    as_strlcpy(parts[2].name, "content.xml", sizeof(parts[2].name));
    parts[2].data = b.data; parts[2].len = b.len;

    int ok = write_zip_store(path, parts, 3);
    for (int i = 0; i < 3; i++) free(parts[i].data);
    return ok;
}

int as_io_load_ods(AsWorkbook *wb, const char *path)
{
    if (!wb || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 30 || sz > 32 * 1024 * 1024) { fclose(f); return 0; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);

    if (rd_le32(buf) != 0x04034B50U) { free(buf); return 0; }
    const char *xml = NULL; size_t xlen_data = 0;
    size_t p = 0;
    while (p + 30 <= nr && rd_le32(buf + p) == 0x04034B50U) {
        uint16_t method = rd_le16(buf + p + 8);
        uint32_t csz = rd_le32(buf + p + 18);
        uint16_t nlen = rd_le16(buf + p + 26);
        uint16_t xlen = rd_le16(buf + p + 28);
        p += 30;
        if (p + nlen + xlen + csz > nr) break;
        if (method == 0 && nlen == 11 && memcmp(buf + p, "content.xml", 11) == 0) {
            xml = (const char *)(buf + p + nlen + xlen);
            xlen_data = csz;
            break;
        }
        p += nlen + xlen + csz;
    }
    if (!xml || xlen_data == 0) { free(buf); return 0; }

    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    int sidx = -1;
    const char *cur = xml, *end = xml + xlen_data;
    while (cur < end) {
        const char *tbl = strstr(cur, "<table:table ");
        if (!tbl || tbl >= end) break;
        const char *tbl_end = strstr(tbl, "</table:table>");
        if (!tbl_end || tbl_end >= end) tbl_end = end;
        sidx++;
        if (sidx >= wb->sheet_count) as_wb_add_sheet(wb, NULL);
        const char *nm = strstr(tbl, "table:name=\"");
        if (nm && nm < tbl_end) {
            nm += 12;
            const char *nq = strchr(nm, '"');
            if (nq && nq < tbl_end) {
                char sname[48];
                xml_unescape_into(nm, (size_t)(nq - nm), sname, sizeof(sname));
                as_strlcpy(wb->sheets[sidx]->name, sname, sizeof(wb->sheets[sidx]->name));
            }
        }
        uint32_t r = 0;
        const char *rp = tbl;
        while (rp < tbl_end) {
            const char *row = strstr(rp, "<table:table-row");
            if (!row || row >= tbl_end) break;
            const char *row_end = strstr(row, "</table:table-row>");
            if (!row_end || row_end >= tbl_end) break;
            uint32_t c = 0;
            const char *cp = row;
            while (cp < row_end) {
                const char *cell = strstr(cp, "<table:table-cell");
                if (!cell || cell >= row_end) break;
                const char *gt = strchr(cell, '>');
                if (!gt || gt >= row_end) break;
                int self_close = (gt > cell && gt[-1] == '/');
                const char *cend = self_close ? gt + 1 : strstr(gt, "</table:table-cell>");
                if (!cend || cend > row_end) break;

                if (!self_close) {
                    const char *fattr = strstr(cell, "table:formula=\"");
                    const char *tp = strstr(gt, "<text:p>");
                    char val[1024]; val[0] = '\0';
                    if (fattr && fattr < gt) {
                        fattr += 15;
                        const char *fq = strchr(fattr, '"');
                        if (fq && fq < gt) {
                            if (strncmp(fattr, "of:", 3) == 0) fattr += 3;
                            xml_unescape_into(fattr, (size_t)(fq - fattr), val, sizeof(val));
                        }
                    } else if (tp && tp < cend) {
                        tp += 8;
                        const char *tpe = strstr(tp, "</text:p>");
                        if (tpe && tpe < cend) xml_unescape_into(tp, (size_t)(tpe - tp), val, sizeof(val));
                    }
                    if (val[0]) as_sheet_set_cell(wb, sidx, c, r, val, 0);
                }
                c++;
                cp = self_close ? gt + 1 : cend + 19;
            }
            r++;
            rp = row_end + 18;
        }
        cur = tbl_end + 14;
    }

    free(buf);
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    return sidx >= 0;
}

/* ==================== 9. SYLK (.slk) - Symbolic Link ==================== */

int as_io_save_sylk(const AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    const AsSheet *sh = wb->sheets[sheet_idx];
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "ID;PAiSheet\r\n");
    fprintf(f, "B;Y%u;X%u\r\n", (unsigned)(sh->max_row + 1U), (unsigned)(sh->max_col + 1U));

    for (size_t bk = 0; bk < sh->bucket_count; bk++) {
        for (const AsCell *c = sh->buckets[bk]; c; c = c->next) {
            if (c->type == AS_CELL_EMPTY) continue;
            fprintf(f, "C;Y%u;X%u;", (unsigned)(c->row + 1U), (unsigned)(c->col + 1U));
            if (c->type == AS_CELL_NUMBER) {
                fprintf(f, "K%.12g\r\n", c->num_val);
            } else if (c->type == AS_CELL_FORMULA && c->raw) {
                const char *expr = (c->raw[0] == '=') ? c->raw + 1 : c->raw;
                if (c->is_str_res) fprintf(f, "K\"%s\";E%s\r\n", c->cached_str ? c->cached_str : "", expr);
                else fprintf(f, "K%.12g;E%s\r\n", c->num_val, expr);
            } else {
                char txt[512];
                as_sheet_format_cell(wb, c, txt, sizeof(txt));
                fputs("K\"", f);
                for (const char *p = txt; *p; p++) {
                    if (*p == ';') fputs(";;", f);
                    else if (*p != '\r' && *p != '\n') fputc(*p, f);
                }
                fputs("\"\r\n", f);
            }
        }
    }
    fprintf(f, "E\r\n");
    fclose(f);
    return 1;
}

int as_io_load_sylk(AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    char line[2048];
    uint32_t cur_x = 0, cur_y = 0;
    int ok = 0;
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\r' || line[l - 1] == '\n')) line[--l] = '\0';
        if (strncmp(line, "ID;", 3) == 0) { ok = 1; continue; }
        if (line[0] == 'E' && line[1] == '\0') break;
        if (line[0] == 'C' && line[1] == ';') {
            char kval[1024] = "", eval_f[1024] = "";
            const char *p = line + 2;
            while (*p) {
                char code = *p++;
                char field[1024]; int fn = 0;
                while (*p && fn < 1022) {
                    if (*p == ';') {
                        if (p[1] == ';') { field[fn++] = ';'; p += 2; continue; }
                        p++; break;
                    }
                    field[fn++] = *p++;
                }
                field[fn] = '\0';
                if (code == 'X') cur_x = (uint32_t)atoi(field);
                else if (code == 'Y') cur_y = (uint32_t)atoi(field);
                else if (code == 'K') as_strlcpy(kval, field, sizeof(kval));
                else if (code == 'E') as_strlcpy(eval_f, field, sizeof(eval_f));
            }
            if (cur_x >= 1 && cur_y >= 1) {
                if (eval_f[0]) {
                    char fm[1030];
                    snprintf(fm, sizeof(fm), "=%s", eval_f);
                    as_sheet_set_cell(wb, sheet_idx, cur_x - 1U, cur_y - 1U, fm, 0);
                } else if (kval[0]) {
                    size_t kl = strlen(kval);
                    if (kl >= 2 && kval[0] == '"' && kval[kl - 1] == '"') {
                        kval[kl - 1] = '\0';
                        as_sheet_set_cell(wb, sheet_idx, cur_x - 1U, cur_y - 1U, kval + 1, 0);
                    } else {
                        as_sheet_set_cell(wb, sheet_idx, cur_x - 1U, cur_y - 1U, kval, 0);
                    }
                }
                ok = 1;
            }
        }
    }
    fclose(f);
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    return ok;
}

/* ==================== 10. DIF (.dif) - Data Interchange Format ==================== */

int as_io_save_dif(const AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    const AsSheet *sh = wb->sheets[sheet_idx];
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    uint32_t nr = sh->cell_count ? (sh->max_row + 1U) : 1U;
    uint32_t nc = sh->cell_count ? (sh->max_col + 1U) : 1U;

    fprintf(f, "TABLE\r\n0,1\r\n\"%s\"\r\n", sh->name);
    fprintf(f, "VECTORS\r\n0,%u\r\n\"\"\r\n", (unsigned)nc);
    fprintf(f, "TUPLES\r\n0,%u\r\n\"\"\r\n", (unsigned)nr);
    fprintf(f, "DATA\r\n0,0\r\n\"\"\r\n");

    for (uint32_t r = 0; r < nr; r++) {
        fprintf(f, "-1,0\r\nBOT\r\n");
        for (uint32_t c = 0; c < nc; c++) {
            const AsCell *cl = as_sheet_get(sh, c, r);
            if (!cl || cl->type == AS_CELL_EMPTY) {
                fprintf(f, "1,0\r\n\"\"\r\n");
            } else if (cl->type == AS_CELL_NUMBER || (cl->type == AS_CELL_FORMULA && !cl->is_str_res)) {
                fprintf(f, "0,%.12g\r\nV\r\n", cl->num_val);
            } else {
                char txt[512];
                as_sheet_format_cell(wb, cl, txt, sizeof(txt));
                fprintf(f, "1,0\r\n\"%s\"\r\n", txt);
            }
        }
    }
    fprintf(f, "-1,0\r\nEOD\r\n");
    fclose(f);
    return 1;
}

int as_io_load_dif(AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char l1[512], l2[512];
    int in_data = 0;
    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    int row = -1; uint32_t col = 0;
    while (fgets(l1, sizeof(l1), f)) {
        size_t n = strlen(l1);
        while (n > 0 && (l1[n - 1] == '\r' || l1[n - 1] == '\n')) l1[--n] = '\0';
        if (!in_data) {
            if (as_strcasecmp(l1, "DATA") == 0) {
                fgets(l1, sizeof(l1), f); /* 0,0 */
                fgets(l2, sizeof(l2), f); /* "" */
                in_data = 1;
            }
            continue;
        }
        if (!fgets(l2, sizeof(l2), f)) break;
        size_t n2 = strlen(l2);
        while (n2 > 0 && (l2[n2 - 1] == '\r' || l2[n2 - 1] == '\n')) l2[--n2] = '\0';
        int type = 0; double val = 0.0;
        if (sscanf(l1, "%d,%lf", &type, &val) == 2) {
            if (type == -1) {
                if (as_strcasecmp(l2, "EOD") == 0) break;
                if (as_strcasecmp(l2, "BOT") == 0) { row++; col = 0; }
            } else if (row >= 0) {
                if (type == 0) {
                    char num[64]; snprintf(num, sizeof(num), "%.12g", val);
                    as_sheet_set_cell(wb, sheet_idx, col, (uint32_t)row, num, 0);
                } else if (type == 1) {
                    if (n2 >= 2 && l2[0] == '"' && l2[n2 - 1] == '"') {
                        l2[n2 - 1] = '\0';
                        if (l2[1]) as_sheet_set_cell(wb, sheet_idx, col, (uint32_t)row, l2 + 1, 0);
                    } else if (l2[0]) {
                        as_sheet_set_cell(wb, sheet_idx, col, (uint32_t)row, l2, 0);
                    }
                }
                col++;
            }
        }
    }
    fclose(f);
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    return in_data;
}

/* ==================== 11. Excel 2003 SpreadsheetML (.xml) ==================== */

int as_io_save_xml(const AsWorkbook *wb, const char *path)
{
    if (!wb || !path) return 0;
    DynBuf b = {0};
    db_puts(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<?mso-application progid=\"Excel.Sheet\"?>\n"
                "<Workbook xmlns=\"urn:schemas-microsoft-com:office:spreadsheet\" "
                "xmlns:ss=\"urn:schemas-microsoft-com:office:spreadsheet\">\n");
    for (int s = 0; s < wb->sheet_count; s++) {
        const AsSheet *sh = wb->sheets[s];
        db_puts(&b, " <Worksheet ss:Name=\"");
        xml_escape(&b, sh->name);
        db_puts(&b, "\">\n  <Table>\n");
        uint32_t mr = sh->cell_count ? sh->max_row : 0;
        uint32_t mc = sh->cell_count ? sh->max_col : 0;
        for (uint32_t r = 0; r <= mr; r++) {
            db_puts(&b, "   <Row>");
            for (uint32_t c = 0; c <= mc; c++) {
                const AsCell *cl = as_sheet_get(sh, c, r);
                if (!cl || cl->type == AS_CELL_EMPTY) {
                    db_puts(&b, "<Cell/>");
                } else if (cl->type == AS_CELL_FORMULA && cl->raw) {
                    db_puts(&b, "<Cell ss:Formula=\"");
                    xml_escape(&b, cl->raw);
                    if (cl->is_str_res) {
                        db_puts(&b, "\"><Data ss:Type=\"String\">");
                        xml_escape(&b, cl->cached_str ? cl->cached_str : "");
                        db_puts(&b, "</Data></Cell>");
                    } else {
                        char nbuf[96];
                        snprintf(nbuf, sizeof(nbuf), "\"><Data ss:Type=\"Number\">%.12g</Data></Cell>", cl->num_val);
                        db_puts(&b, nbuf);
                    }
                } else if (cl->type == AS_CELL_NUMBER) {
                    char nbuf[96];
                    snprintf(nbuf, sizeof(nbuf), "<Cell><Data ss:Type=\"Number\">%.12g</Data></Cell>", cl->num_val);
                    db_puts(&b, nbuf);
                } else {
                    char txt[512];
                    as_sheet_format_cell(wb, cl, txt, sizeof(txt));
                    db_puts(&b, "<Cell><Data ss:Type=\"String\">");
                    xml_escape(&b, txt);
                    db_puts(&b, "</Data></Cell>");
                }
            }
            db_puts(&b, "</Row>\n");
        }
        db_puts(&b, "  </Table>\n </Worksheet>\n");
    }
    db_puts(&b, "</Workbook>\n");
    FILE *f = fopen(path, "wb");
    int ok = 0;
    if (f) { ok = (fwrite(b.data, 1, b.len, f) == b.len); fclose(f); }
    free(b.data);
    return ok;
}

int as_io_load_xml(AsWorkbook *wb, const char *path)
{
    if (!wb || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 20 || sz > 16 * 1024 * 1024) { fclose(f); return 0; }
    char *xml = (char *)malloc((size_t)sz + 1);
    if (!xml) { fclose(f); return 0; }
    size_t nr = fread(xml, 1, (size_t)sz, f);
    fclose(f);
    xml[nr] = '\0';

    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    int sidx = -1;
    const char *cur = xml;
    while ((cur = strstr(cur, "<Worksheet")) != NULL) {
        const char *ws_end = strstr(cur, "</Worksheet>");
        if (!ws_end) break;
        sidx++;
        if (sidx >= wb->sheet_count) as_wb_add_sheet(wb, NULL);
        const char *nm = strstr(cur, "ss:Name=\"");
        if (nm && nm < ws_end) {
            nm += 9;
            const char *nq = strchr(nm, '"');
            if (nq && nq < ws_end) {
                char sname[48];
                xml_unescape_into(nm, (size_t)(nq - nm), sname, sizeof(sname));
                as_strlcpy(wb->sheets[sidx]->name, sname, sizeof(wb->sheets[sidx]->name));
            }
        }
        uint32_t r = 0;
        const char *rp = cur;
        while ((rp = strstr(rp, "<Row")) != NULL && rp < ws_end) {
            const char *row_end = strstr(rp, "</Row>");
            if (!row_end || row_end > ws_end) break;
            uint32_t c = 0;
            const char *cp = rp;
            while ((cp = strstr(cp, "<Cell")) != NULL && cp < row_end) {
                const char *gt = strchr(cp, '>');
                if (!gt || gt > row_end) break;
                int self_close = (gt > cp && gt[-1] == '/');
                const char *cend = self_close ? gt + 1 : strstr(gt, "</Cell>");
                if (!cend || cend > row_end) break;
                if (!self_close) {
                    char val[1024] = "";
                    const char *fa = strstr(cp, "ss:Formula=\"");
                    const char *dt = strstr(gt, "<Data");
                    if (fa && fa < gt) {
                        fa += 12;
                        const char *fq = strchr(fa, '"');
                        if (fq && fq < gt) xml_unescape_into(fa, (size_t)(fq - fa), val, sizeof(val));
                    } else if (dt && dt < cend) {
                        const char *dgt = strchr(dt, '>');
                        const char *dend = dgt ? strstr(dgt, "</Data>") : NULL;
                        if (dgt && dend && dend < cend)
                            xml_unescape_into(dgt + 1, (size_t)(dend - (dgt + 1)), val, sizeof(val));
                    }
                    if (val[0]) as_sheet_set_cell(wb, sidx, c, r, val, 0);
                }
                c++;
                cp = self_close ? gt + 1 : cend + 7;
            }
            r++;
            rp = row_end + 6;
        }
        cur = ws_end + 12;
    }

    free(xml);
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    return sidx >= 0;
}

/* ==================== 12. HTML Table (.html / .htm) ==================== */

int as_io_save_html(const AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    const AsSheet *sh = wb->sheets[sheet_idx];
    DynBuf b = {0};
    db_puts(&b, "<!DOCTYPE html>\n<html><head><meta charset=\"UTF-8\"><title>");
    xml_escape(&b, sh->name);
    db_puts(&b, "</title><style>table{border-collapse:collapse;font-family:sans-serif;font-size:13px}"
                "td,th{border:1px solid #bbb;padding:4px 8px}</style></head><body>\n<table>\n");
    uint32_t mr = sh->cell_count ? sh->max_row : 0;
    uint32_t mc = sh->cell_count ? sh->max_col : 0;
    for (uint32_t r = 0; r <= mr; r++) {
        db_puts(&b, "<tr>");
        for (uint32_t c = 0; c <= mc; c++) {
            char txt[512];
            as_sheet_format_cell(wb, as_sheet_get(sh, c, r), txt, sizeof(txt));
            db_puts(&b, "<td>");
            xml_escape(&b, txt);
            db_puts(&b, "</td>");
        }
        db_puts(&b, "</tr>\n");
    }
    db_puts(&b, "</table>\n</body></html>\n");
    FILE *f = fopen(path, "wb");
    int ok = 0;
    if (f) { ok = (fwrite(b.data, 1, b.len, f) == b.len); fclose(f); }
    free(b.data);
    return ok;
}

int as_io_load_html(AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 10 || sz > 16 * 1024 * 1024) { fclose(f); return 0; }
    char *html = (char *)malloc((size_t)sz + 1);
    if (!html) { fclose(f); return 0; }
    size_t nr = fread(html, 1, (size_t)sz, f);
    fclose(f);
    html[nr] = '\0';

    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    uint32_t r = 0;
    int loaded = 0;
    const char *p = html;
    while (*p) {
        if (as_strncasecmp(p, "<tr", 3) == 0 && (p[3] == '>' || isspace((unsigned char)p[3]))) {
            const char *gt = strchr(p, '>');
            if (!gt) break;
            p = gt + 1;
            uint32_t c = 0;
            while (*p && as_strncasecmp(p, "</tr", 4) != 0) {
                if ((as_strncasecmp(p, "<td", 3) == 0 || as_strncasecmp(p, "<th", 3) == 0) &&
                    (p[3] == '>' || isspace((unsigned char)p[3]))) {
                    const char *cgt = strchr(p, '>');
                    if (!cgt) break;
                    p = cgt + 1;
                    const char *start = p;
                    while (*p && as_strncasecmp(p, "</td", 4) != 0 && as_strncasecmp(p, "</th", 4) != 0) p++;
                    char val[1024];
                    xml_unescape_into(start, (size_t)(p - start), val, sizeof(val));
                    if (val[0]) { as_sheet_set_cell(wb, sheet_idx, c, r, val, 0); loaded = 1; }
                    c++;
                } else p++;
            }
            r++;
        } else p++;
    }
    free(html);
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    return loaded;
}

/* ==================== 13. JSON (.json) ==================== */

static void json_escape(DynBuf *b, const char *s)
{
    db_putc(b, '"');
    if (s) {
        for (; *s; s++) {
            if (*s == '"') db_puts(b, "\\\"");
            else if (*s == '\\') db_puts(b, "\\\\");
            else if (*s == '\n') db_puts(b, "\\n");
            else if (*s == '\t') db_puts(b, "\\t");
            else if ((unsigned char)*s >= 32) db_putc(b, (uint8_t)*s);
        }
    }
    db_putc(b, '"');
}

int as_io_save_json(const AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    const AsSheet *sh = wb->sheets[sheet_idx];
    DynBuf b = {0};
    db_puts(&b, "[\n");
    uint32_t mr = sh->cell_count ? sh->max_row : 0;
    uint32_t mc = sh->cell_count ? sh->max_col : 0;
    for (uint32_t r = 0; r <= mr; r++) {
        db_puts(&b, "  [");
        for (uint32_t c = 0; c <= mc; c++) {
            const AsCell *cl = as_sheet_get(sh, c, r);
            if (!cl || cl->type == AS_CELL_EMPTY) {
                db_puts(&b, "null");
            } else if (cl->type == AS_CELL_NUMBER) {
                char nbuf[64]; snprintf(nbuf, sizeof(nbuf), "%.12g", cl->num_val);
                db_puts(&b, nbuf);
            } else if (cl->type == AS_CELL_FORMULA && cl->raw) {
                json_escape(&b, cl->raw);
            } else {
                char txt[512];
                as_sheet_format_cell(wb, cl, txt, sizeof(txt));
                json_escape(&b, txt);
            }
            if (c < mc) db_puts(&b, ", ");
        }
        db_puts(&b, (r < mr) ? "],\n" : "]\n");
    }
    db_puts(&b, "]\n");
    FILE *f = fopen(path, "wb");
    int ok = 0;
    if (f) { ok = (fwrite(b.data, 1, b.len, f) == b.len); fclose(f); }
    free(b.data);
    return ok;
}

int as_io_load_json(AsWorkbook *wb, int sheet_idx, const char *path)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 2 || sz > 16 * 1024 * 1024) { fclose(f); return 0; }
    char *js = (char *)malloc((size_t)sz + 1);
    if (!js) { fclose(f); return 0; }
    size_t nr = fread(js, 1, (size_t)sz, f);
    fclose(f);
    js[nr] = '\0';

    int saved_auto = wb->auto_calc;
    wb->auto_calc = 0;
    const char *p = js;
    while (*p && *p != '[') p++;
    if (*p != '[') { free(js); wb->auto_calc = saved_auto; return 0; }
    p++;
    uint32_t r = 0; int loaded = 0;
    while (*p) {
        while (*p && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (*p == ']' || !*p) break;
        if (*p == '[') {
            p++;
            uint32_t c = 0;
            while (*p) {
                while (*p && (isspace((unsigned char)*p) || *p == ',')) p++;
                if (*p == ']' || !*p) { if (*p == ']') p++; break; }
                if (*p == '"') {
                    p++;
                    char buf[1024]; int n = 0;
                    while (*p && *p != '"' && n < 1023) {
                        if (*p == '\\' && p[1]) {
                            p++;
                            if (*p == 'n') buf[n++] = '\n';
                            else if (*p == 't') buf[n++] = '\t';
                            else buf[n++] = *p;
                            p++;
                        } else buf[n++] = *p++;
                    }
                    if (*p == '"') p++;
                    buf[n] = '\0';
                    as_sheet_set_cell(wb, sheet_idx, c, r, buf, 0);
                    loaded = 1;
                } else if (strncmp(p, "null", 4) == 0) {
                    p += 4;
                } else {
                    char buf[128]; int n = 0;
                    while (*p && *p != ',' && *p != ']' && !isspace((unsigned char)*p) && n < 127) buf[n++] = *p++;
                    buf[n] = '\0';
                    if (buf[0]) { as_sheet_set_cell(wb, sheet_idx, c, r, buf, 0); loaded = 1; }
                }
                c++;
            }
            r++;
        } else p++;
    }
    free(js);
    wb->auto_calc = saved_auto;
    as_wb_recalc(wb);
    return loaded;
}

/* ==================== 14. Extension & Magic-Byte Auto Save/Load ==================== */

static int has_ext(const char *path, const char *ext)
{
    size_t lp = strlen(path), le = strlen(ext);
    return (lp >= le && as_strcasecmp(path + lp - le, ext) == 0);
}

int as_io_save_auto(const AsWorkbook *wb, const char *path)
{
    if (!wb || !path || !*path) return 0;
    if (has_ext(path, ".xlsx")) return as_io_save_xlsx(wb, path);
    if (has_ext(path, ".xls"))  return as_io_save_xls(wb, wb->active_sheet, path);
    if (has_ext(path, ".wk1") || has_ext(path, ".wks"))
        return as_io_save_wk1(wb, wb->active_sheet, path);
    if (has_ext(path, ".ods"))  return as_io_save_ods(wb, path);
    if (has_ext(path, ".slk") || has_ext(path, ".sylk"))
        return as_io_save_sylk(wb, wb->active_sheet, path);
    if (has_ext(path, ".dif"))  return as_io_save_dif(wb, wb->active_sheet, path);
    if (has_ext(path, ".xml"))  return as_io_save_xml(wb, path);
    if (has_ext(path, ".html") || has_ext(path, ".htm"))
        return as_io_save_html(wb, wb->active_sheet, path);
    if (has_ext(path, ".json")) return as_io_save_json(wb, wb->active_sheet, path);
    if (has_ext(path, ".csv"))  return as_io_save_csv(wb, wb->active_sheet, path, ',');
    if (has_ext(path, ".tsv") || has_ext(path, ".txt") || has_ext(path, ".prn"))
        return as_io_save_csv(wb, wb->active_sheet, path, '\t');
    if (has_ext(path, ".pdf"))  return as_export_pdf(wb, wb->active_sheet, path, 0);
    if (has_ext(path, ".ftxt")) return as_io_save_ftxt(wb, wb->active_sheet, path, 0);
    return as_io_save_asht(wb, path);
}

int as_io_load_auto(AsWorkbook *wb, const char *path)
{
    if (!wb || !path || !*path) return 0;
    if (has_ext(path, ".xlsx")) return as_io_load_xlsx(wb, path);
    if (has_ext(path, ".xls"))  return as_io_load_xls(wb, wb->active_sheet, path);
    if (has_ext(path, ".wk1") || has_ext(path, ".wks"))
        return as_io_load_wk1(wb, wb->active_sheet, path);
    if (has_ext(path, ".ods"))  return as_io_load_ods(wb, path);
    if (has_ext(path, ".slk") || has_ext(path, ".sylk"))
        return as_io_load_sylk(wb, wb->active_sheet, path);
    if (has_ext(path, ".dif"))  return as_io_load_dif(wb, wb->active_sheet, path);
    if (has_ext(path, ".xml"))  return as_io_load_xml(wb, path);
    if (has_ext(path, ".html") || has_ext(path, ".htm"))
        return as_io_load_html(wb, wb->active_sheet, path);
    if (has_ext(path, ".json")) return as_io_load_json(wb, wb->active_sheet, path);
    if (has_ext(path, ".ftxt")) return as_io_load_ftxt(wb, wb->active_sheet, path);
    if (has_ext(path, ".csv"))  return as_io_load_csv(wb, wb->active_sheet, path, ',');
    if (has_ext(path, ".tsv") || has_ext(path, ".txt") || has_ext(path, ".prn"))
        return as_io_load_csv(wb, wb->active_sheet, path, '\t');

    /* Content magic-byte sniffing fallback */
    FILE *f = fopen(path, "rb");
    if (f) {
        uint8_t hdr[16] = {0};
        size_t n = fread(hdr, 1, sizeof(hdr), f);
        fclose(f);
        if (n >= 12 && memcmp(hdr, "FORM", 4) == 0 && memcmp(hdr + 8, "ASHT", 4) == 0)
            return as_io_load_asht(wb, path);
        if (n >= 12 && memcmp(hdr, "FORM", 4) == 0 && memcmp(hdr + 8, "FTXT", 4) == 0)
            return as_io_load_ftxt(wb, wb->active_sheet, path);
        if (n >= 4 && memcmp(hdr, "ID;P", 4) == 0)
            return as_io_load_sylk(wb, wb->active_sheet, path);
        if (n >= 5 && memcmp(hdr, "TABLE", 5) == 0)
            return as_io_load_dif(wb, wb->active_sheet, path);
        if (n >= 4 && rd_le32(hdr) == 0x04034B50U)
            return as_io_load_ods(wb, path) || as_io_load_xlsx(wb, path);
    }
    return as_io_load_asht(wb, path);
}

