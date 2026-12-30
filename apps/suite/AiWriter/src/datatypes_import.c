#include "fw.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int dt_ends_with_ci(const char *path, const char *ext)
{
    size_t pl, el;
    if (!path || !ext) return 0;
    pl = strlen(path);
    el = strlen(ext);
    if (pl < el) return 0;
    return fw_strcasecmp(path + pl - el, ext) == 0;
}

static uint16_t dt_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t dt_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint8_t *dt_read_file(const char *path, size_t *out_len, size_t max_len)
{
    FILE *fp;
    long sz;
    uint8_t *buf;
    if (!path || !out_len) return NULL;
    *out_len = 0;
    fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz <= 0 || (size_t)sz > max_len) { fclose(fp); return NULL; }
    buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    buf[sz] = '\0';
    fclose(fp);
    *out_len = (size_t)sz;
    return buf;
}

/* ==================== PNG Decoder (non-interlaced 8-bit) ==================== */
static int paeth_pred(int a, int b, int c)
{
    int p = a + b - c;
    int pa = p >= a ? p - a : a - p;
    int pb = p >= b ? p - b : b - p;
    int pc = p >= c ? p - c : c - p;
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

static int decode_png(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h)
{
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    uint32_t w = 0, h = 0;
    int bitd = 0, ctype = 0, interlace = 0, bpp = 0;
    const uint8_t *plte = NULL;
    size_t plte_len = 0;
    const uint8_t *trns = NULL;
    size_t trns_len = 0;
    uint8_t *idat = NULL;
    size_t idat_len = 0, idat_cap = 0;
    uint8_t *raw = NULL;
    size_t raw_len = 0, pos = 8, stride, need_raw;
    uint8_t *recon = NULL;
    uint32_t *argb = NULL;
    uint32_t y, x;

    if (!data || len < 33 || memcmp(data, sig, 8) != 0) return 0;
    while (pos + 12 <= len) {
        uint32_t clen = fw_read_be32(data + pos);
        const uint8_t *cid = data + pos + 4;
        const uint8_t *cd = data + pos + 8;
        if (pos + 12 + (size_t)clen > len) break;
        if (memcmp(cid, "IHDR", 4) == 0 && clen >= 13) {
            w = fw_read_be32(cd + 0);
            h = fw_read_be32(cd + 4);
            bitd = cd[8];
            ctype = cd[9];
            interlace = cd[12];
        } else if (memcmp(cid, "PLTE", 4) == 0) {
            plte = cd; plte_len = clen;
        } else if (memcmp(cid, "tRNS", 4) == 0) {
            trns = cd; trns_len = clen;
        } else if (memcmp(cid, "IDAT", 4) == 0 && clen > 0) {
            if (idat_len + clen > idat_cap) {
                size_t nc = idat_cap ? idat_cap * 2 : (clen + 4096);
                uint8_t *nd;
                while (nc < idat_len + clen) nc *= 2;
                nd = (uint8_t *)realloc(idat, nc);
                if (!nd) { free(idat); return 0; }
                idat = nd; idat_cap = nc;
            }
            memcpy(idat + idat_len, cd, clen);
            idat_len += clen;
        } else if (memcmp(cid, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + (size_t)clen;
    }

    if (w == 0 || h == 0 || w > 4096 || h > 4096 || !idat || interlace != 0) {
        free(idat);
        return 0;
    }
    if (bitd != 8 && !(ctype == 3 && (bitd == 1 || bitd == 2 || bitd == 4))) {
        free(idat);
        return 0;
    }
    if (ctype == 0) bpp = 1;
    else if (ctype == 2) bpp = 3;
    else if (ctype == 3) bpp = 1;
    else if (ctype == 4) bpp = 2;
    else if (ctype == 6) bpp = 4;
    else { free(idat); return 0; }

    stride = (ctype == 3 && bitd < 8) ? (((size_t)w * (size_t)bitd + 7U) / 8U) : ((size_t)w * (size_t)bpp);
    need_raw = (stride + 1U) * (size_t)h;
    if (!fw_zlib_inflate(idat, idat_len, &raw, &raw_len) || raw_len < need_raw) {
        free(idat); free(raw);
        return 0;
    }
    free(idat);

    recon = (uint8_t *)calloc(1, stride * (size_t)h);
    argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!recon || !argb) {
        free(raw); free(recon); free(argb);
        return 0;
    }

    for (y = 0; y < h; y++) {
        uint8_t filt = raw[(size_t)y * (stride + 1U)];
        const uint8_t *src = raw + (size_t)y * (stride + 1U) + 1U;
        uint8_t *dst = recon + (size_t)y * stride;
        const uint8_t *prev = (y > 0) ? (recon + (size_t)(y - 1) * stride) : NULL;
        size_t i;
        for (i = 0; i < stride; i++) {
            int a = (i >= (size_t)bpp) ? (int)dst[i - (size_t)bpp] : 0;
            int b = prev ? (int)prev[i] : 0;
            int c = (prev && i >= (size_t)bpp) ? (int)prev[i - (size_t)bpp] : 0;
            int v = (int)src[i];
            if (filt == 1) v += a;
            else if (filt == 2) v += b;
            else if (filt == 3) v += (a + b) / 2;
            else if (filt == 4) v += paeth_pred(a, b, c);
            dst[i] = (uint8_t)(v & 0xFF);
        }
        for (x = 0; x < w; x++) {
            uint32_t r = 255, g = 255, b = 255, al = 255;
            if (ctype == 0) {
                r = g = b = dst[x];
            } else if (ctype == 2) {
                r = dst[x * 3 + 0]; g = dst[x * 3 + 1]; b = dst[x * 3 + 2];
            } else if (ctype == 4) {
                r = g = b = dst[x * 2 + 0]; al = dst[x * 2 + 1];
            } else if (ctype == 6) {
                r = dst[x * 4 + 0]; g = dst[x * 4 + 1]; b = dst[x * 4 + 2]; al = dst[x * 4 + 3];
            } else if (ctype == 3) {
                uint32_t idx = 0;
                if (bitd == 8) idx = dst[x];
                else if (bitd == 4) idx = (dst[x >> 1] >> ((x & 1) ? 0 : 4)) & 0x0FU;
                else if (bitd == 2) idx = (dst[x >> 2] >> (6 - (x & 3) * 2)) & 0x03U;
                else idx = (dst[x >> 3] >> (7 - (x & 7))) & 0x01U;
                if (plte && (size_t)(idx * 3 + 2) < plte_len) {
                    r = plte[idx * 3 + 0]; g = plte[idx * 3 + 1]; b = plte[idx * 3 + 2];
                } else {
                    r = g = b = idx;
                }
                if (trns && idx < trns_len) al = trns[idx];
            }
            if (al < 255) {
                /* Composite over white page */
                r = (r * al + 255U * (255U - al)) / 255U;
                g = (g * al + 255U * (255U - al)) / 255U;
                b = (b * al + 255U * (255U - al)) / 255U;
            }
            argb[(size_t)y * (size_t)w + (size_t)x] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
    }
    free(recon);
    free(raw);
    *out_argb = argb;
    *out_w = (int)w;
    *out_h = (int)h;
    return 1;
}

/* ==================== BMP Decoder (BI_RGB 1/4/8/24/32) ==================== */
static int decode_bmp(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h)
{
    uint32_t pix_off, hdr_sz, comp;
    int32_t w, h_signed;
    int h, top_down = 0, bpp, y, x;
    size_t row_stride;
    const uint8_t *pal = NULL;
    uint32_t *argb;

    if (!data || len < 54 || data[0] != 'B' || data[1] != 'M') return 0;
    pix_off = dt_le32(data + 10);
    hdr_sz = dt_le32(data + 14);
    if (hdr_sz < 40 || 14 + (size_t)hdr_sz > len) return 0;
    w = (int32_t)dt_le32(data + 18);
    h_signed = (int32_t)dt_le32(data + 22);
    bpp = (int)dt_le16(data + 28);
    comp = dt_le32(data + 30);
    if (h_signed < 0) { top_down = 1; h = -h_signed; } else h = h_signed;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return 0;
    if (comp != 0 && !(comp == 3 && bpp == 32)) return 0;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32) return 0;

    pal = data + 14 + hdr_sz;
    row_stride = (size_t)((((uint32_t)w * (uint32_t)bpp + 31U) / 32U) * 4U);
    if ((size_t)pix_off + row_stride * (size_t)h > len) return 0;

    argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!argb) return 0;

    for (y = 0; y < h; y++) {
        int sy = top_down ? y : (h - 1 - y);
        const uint8_t *row = data + pix_off + (size_t)sy * row_stride;
        for (x = 0; x < w; x++) {
            uint32_t r = 0, g = 0, b = 0;
            if (bpp == 24) {
                b = row[x * 3 + 0]; g = row[x * 3 + 1]; r = row[x * 3 + 2];
            } else if (bpp == 32) {
                b = row[x * 4 + 0]; g = row[x * 4 + 1]; r = row[x * 4 + 2];
            } else {
                uint32_t idx = 0;
                if (bpp == 8) idx = row[x];
                else if (bpp == 4) idx = (row[x >> 1] >> ((x & 1) ? 0 : 4)) & 0x0FU;
                else idx = (row[x >> 3] >> (7 - (x & 7))) & 0x01U;
                if ((size_t)(pal - data) + (size_t)idx * 4U + 3U < len) {
                    b = pal[idx * 4 + 0]; g = pal[idx * 4 + 1]; r = pal[idx * 4 + 2];
                } else {
                    r = g = b = idx;
                }
            }
            argb[(size_t)y * (size_t)w + (size_t)x] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
    }
    *out_argb = argb;
    *out_w = (int)w;
    *out_h = h;
    return 1;
}

/* ==================== GIF87a / GIF89a First-Frame LZW Decoder ==================== */
static int gif_lzw_decode(const uint8_t *sub, size_t sub_len, int min_code_sz,
                          uint8_t *out, size_t out_need)
{
    int clear_code = 1 << min_code_sz;
    int eoi_code = clear_code + 1;
    int code_sz = min_code_sz + 1;
    int avail = eoi_code + 1;
    int old_code = -1;
    uint16_t *prefix = (uint16_t *)calloc(4096, sizeof(uint16_t));
    uint8_t *suffix = (uint8_t *)calloc(4096, 1);
    uint8_t *stack = (uint8_t *)malloc(4096);
    uint32_t bitbuf = 0;
    int bitcnt = 0, first_char = 0;
    size_t pos = 0, out_pos = 0;
    int ok = 0;

    if (!prefix || !suffix || !stack || min_code_sz < 2 || min_code_sz > 8) {
        free(prefix); free(suffix); free(stack);
        return 0;
    }
    for (int i = 0; i < clear_code; i++) suffix[i] = (uint8_t)i;

    while (out_pos < out_need) {
        int code, top = 0, in_code;
        while (bitcnt < code_sz) {
            if (pos >= sub_len) goto done;
            bitbuf |= ((uint32_t)sub[pos++]) << bitcnt;
            bitcnt += 8;
        }
        code = (int)(bitbuf & ((1U << code_sz) - 1U));
        bitbuf >>= code_sz;
        bitcnt -= code_sz;

        if (code == clear_code) {
            code_sz = min_code_sz + 1;
            avail = eoi_code + 1;
            old_code = -1;
            continue;
        }
        if (code == eoi_code) { ok = 1; break; }
        if (old_code < 0) {
            if (code >= clear_code) goto done;
            out[out_pos++] = (uint8_t)code;
            old_code = code;
            first_char = code;
            continue;
        }
        in_code = code;
        if (code >= avail) {
            if (code > avail) goto done;
            stack[top++] = (uint8_t)first_char;
            code = old_code;
        }
        while (code >= clear_code && top < 4096) {
            stack[top++] = suffix[code];
            code = prefix[code];
        }
        if (code >= 4096 || top >= 4096) goto done;
        first_char = suffix[code];
        stack[top++] = (uint8_t)first_char;
        while (top > 0 && out_pos < out_need) out[out_pos++] = stack[--top];

        if (avail < 4096) {
            prefix[avail] = (uint16_t)old_code;
            suffix[avail] = (uint8_t)first_char;
            avail++;
            if (avail == (1 << code_sz) && code_sz < 12) code_sz++;
        }
        old_code = in_code;
    }
    ok = (out_pos == out_need) || ok;
done:
    free(prefix); free(suffix); free(stack);
    return ok;
}

static int decode_gif(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h)
{
    int cw, ch, gct_flag, gct_sz = 0;
    const uint8_t *gct = NULL;
    size_t pos = 13;
    int has_trans = 0, trans_idx = -1;
    uint32_t *argb = NULL;

    if (!data || len < 14) return 0;
    if (memcmp(data, "GIF87a", 6) != 0 && memcmp(data, "GIF89a", 6) != 0) return 0;
    cw = (int)dt_le16(data + 6);
    ch = (int)dt_le16(data + 8);
    if (cw <= 0 || ch <= 0 || cw > 4096 || ch > 4096) return 0;
    gct_flag = (data[10] & 0x80) != 0;
    if (gct_flag) {
        gct_sz = 1 << ((data[10] & 0x07) + 1);
        if (pos + (size_t)gct_sz * 3U > len) return 0;
        gct = data + pos;
        pos += (size_t)gct_sz * 3U;
    }

    while (pos < len) {
        uint8_t intro = data[pos++];
        if (intro == 0x3B) break;
        if (intro == 0x21) {
            uint8_t label;
            if (pos >= len) break;
            label = data[pos++];
            if (label == 0xF9 && pos < len && data[pos] >= 4) {
                uint8_t bsz = data[pos++];
                if (pos + bsz <= len) {
                    if (data[pos] & 0x01) {
                        has_trans = 1;
                        trans_idx = (int)data[pos + 3];
                    }
                    pos += bsz;
                }
            }
            while (pos < len) {
                uint8_t bsz = data[pos++];
                if (bsz == 0) break;
                pos += bsz;
            }
        } else if (intro == 0x2C) {
            int ix, iy, iw, ih, lct_flag, interlaced, min_code;
            const uint8_t *pal = gct;
            int pal_sz = gct_sz;
            uint8_t *sub = NULL, *idxbuf = NULL;
            size_t sub_len = 0, sub_cap = 0, need;
            if (pos + 9 > len) break;
            ix = (int)dt_le16(data + pos + 0);
            iy = (int)dt_le16(data + pos + 2);
            iw = (int)dt_le16(data + pos + 4);
            ih = (int)dt_le16(data + pos + 6);
            lct_flag = (data[pos + 8] & 0x80) != 0;
            interlaced = (data[pos + 8] & 0x40) != 0;
            if (lct_flag) {
                pal_sz = 1 << ((data[pos + 8] & 0x07) + 1);
                pos += 9;
                if (pos + (size_t)pal_sz * 3U > len) break;
                pal = data + pos;
                pos += (size_t)pal_sz * 3U;
            } else {
                pos += 9;
            }
            if (pos >= len || iw <= 0 || ih <= 0) break;
            min_code = (int)data[pos++];
            while (pos < len) {
                uint8_t bsz = data[pos++];
                if (bsz == 0) break;
                if (pos + bsz > len) break;
                if (sub_len + bsz > sub_cap) {
                    size_t nc = sub_cap ? sub_cap * 2 : 4096;
                    uint8_t *ns;
                    while (nc < sub_len + bsz) nc *= 2;
                    ns = (uint8_t *)realloc(sub, nc);
                    if (!ns) { free(sub); return 0; }
                    sub = ns; sub_cap = nc;
                }
                memcpy(sub + sub_len, data + pos, bsz);
                sub_len += bsz;
                pos += bsz;
            }
            need = (size_t)iw * (size_t)ih;
            idxbuf = (uint8_t *)calloc(1, need);
            argb = (uint32_t *)malloc((size_t)cw * (size_t)ch * sizeof(uint32_t));
            if (sub && idxbuf && argb && gif_lzw_decode(sub, sub_len, min_code, idxbuf, need)) {
                static const int istart[4] = { 0, 4, 2, 1 };
                static const int istep[4]  = { 8, 8, 4, 2 };
                int y, x, pass = 0, src_y = 0;
                size_t total = (size_t)cw * (size_t)ch, ti;
                for (ti = 0; ti < total; ti++) argb[ti] = 0xFFFFFFFFU;
                for (y = 0; y < ih; y++) {
                    int dy;
                    if (interlaced) {
                        while (pass < 4 && src_y >= ih) { pass++; src_y = pass < 4 ? istart[pass] : ih; }
                        dy = iy + src_y;
                        src_y += (pass < 4 ? istep[pass] : 1);
                    } else {
                        dy = iy + y;
                    }
                    if (dy < 0 || dy >= ch) continue;
                    for (x = 0; x < iw; x++) {
                        int dx = ix + x;
                        uint8_t ci = idxbuf[(size_t)y * (size_t)iw + (size_t)x];
                        if (dx < 0 || dx >= cw) continue;
                        if (has_trans && (int)ci == trans_idx) continue;
                        if (pal && (int)ci < pal_sz) {
                            argb[(size_t)dy * (size_t)cw + (size_t)dx] =
                                0xFF000000U | ((uint32_t)pal[ci * 3 + 0] << 16) |
                                ((uint32_t)pal[ci * 3 + 1] << 8) | (uint32_t)pal[ci * 3 + 2];
                        }
                    }
                }
                free(sub); free(idxbuf);
                *out_argb = argb;
                *out_w = cw;
                *out_h = ch;
                return 1;
            }
            free(sub); free(idxbuf); free(argb);
            return 0;
        }
    }
    return 0;
}

/* ==================== Netpbm (P1..P6) Decoder ==================== */
static int pnm_next_int(const uint8_t *d, size_t len, size_t *pos, int *out)
{
    int v = 0, any = 0;
    while (*pos < len) {
        uint8_t c = d[*pos];
        if (c == '#') {
            while (*pos < len && d[*pos] != '\n') (*pos)++;
        } else if (isspace(c)) {
            (*pos)++;
        } else break;
    }
    while (*pos < len && isdigit(d[*pos])) {
        v = v * 10 + (int)(d[(*pos)++] - '0');
        any = 1;
    }
    *out = v;
    return any;
}

static int decode_pnm(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h)
{
    int kind, w = 0, h = 0, maxv = 255, y, x;
    size_t pos = 2;
    uint32_t *argb;
    if (!data || len < 7 || data[0] != 'P' || data[1] < '1' || data[1] > '6') return 0;
    kind = data[1] - '0';
    if (!pnm_next_int(data, len, &pos, &w) || !pnm_next_int(data, len, &pos, &h)) return 0;
    if (kind != 1 && kind != 4) {
        if (!pnm_next_int(data, len, &pos, &maxv) || maxv <= 0) return 0;
    }
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return 0;
    if (pos < len && isspace(data[pos])) pos++;
    argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!argb) return 0;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            uint32_t r = 0, g = 0, b = 0;
            if (kind == 6) {
                if (pos + 3 > len) { free(argb); return 0; }
                r = ((uint32_t)data[pos++] * 255U) / (uint32_t)maxv;
                g = ((uint32_t)data[pos++] * 255U) / (uint32_t)maxv;
                b = ((uint32_t)data[pos++] * 255U) / (uint32_t)maxv;
            } else if (kind == 5) {
                if (pos >= len) { free(argb); return 0; }
                r = g = b = ((uint32_t)data[pos++] * 255U) / (uint32_t)maxv;
            } else if (kind == 4) {
                size_t rb = (size_t)((w + 7) / 8);
                if (pos + (size_t)y * rb + (size_t)(x >> 3) >= len) { free(argb); return 0; }
                r = g = b = (data[pos + (size_t)y * rb + (size_t)(x >> 3)] & (0x80U >> (x & 7))) ? 0 : 255;
            } else if (kind == 3) {
                int rv = 0, gv = 0, bv = 0;
                pnm_next_int(data, len, &pos, &rv);
                pnm_next_int(data, len, &pos, &gv);
                pnm_next_int(data, len, &pos, &bv);
                r = ((uint32_t)rv * 255U) / (uint32_t)maxv;
                g = ((uint32_t)gv * 255U) / (uint32_t)maxv;
                b = ((uint32_t)bv * 255U) / (uint32_t)maxv;
            } else if (kind == 2) {
                int gv = 0;
                pnm_next_int(data, len, &pos, &gv);
                r = g = b = ((uint32_t)gv * 255U) / (uint32_t)maxv;
            } else {
                int bv = 0;
                pnm_next_int(data, len, &pos, &bv);
                r = g = b = bv ? 0 : 255;
            }
            argb[(size_t)y * (size_t)w + (size_t)x] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
    }
    *out_argb = argb;
    *out_w = w;
    *out_h = h;
    return 1;
}

/* ==================== TGA Decoder (types 2/3/10/11) ==================== */
static uint32_t tga_px(const uint8_t *p, int bpp)
{
    uint32_t r = 255, g = 255, b = 255, a = 255;
    if (bpp == 8) { r = g = b = p[0]; }
    else if (bpp == 24) { b = p[0]; g = p[1]; r = p[2]; }
    else if (bpp == 32) { b = p[0]; g = p[1]; r = p[2]; a = p[3]; }
    if (a < 255) {
        r = (r * a + 255U * (255U - a)) / 255U;
        g = (g * a + 255U * (255U - a)) / 255U;
        b = (b * a + 255U * (255U - a)) / 255U;
    }
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

static int decode_tga(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h)
{
    int idlen, cmap_type, img_type, w, h, bpp, top_down, bytes_pp;
    size_t pos, total, i = 0;
    uint32_t *argb;
    if (!data || len < 18) return 0;
    idlen = data[0];
    cmap_type = data[1];
    img_type = data[2];
    w = (int)dt_le16(data + 12);
    h = (int)dt_le16(data + 14);
    bpp = data[16];
    top_down = (data[17] & 0x20) != 0;
    if (cmap_type != 0) return 0;
    if (img_type != 2 && img_type != 3 && img_type != 10 && img_type != 11) return 0;
    if (bpp != 8 && bpp != 24 && bpp != 32) return 0;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return 0;
    bytes_pp = bpp / 8;
    pos = 18 + (size_t)idlen;
    total = (size_t)w * (size_t)h;
    argb = (uint32_t *)malloc(total * sizeof(uint32_t));
    if (!argb) return 0;

    if (img_type == 2 || img_type == 3) {
        if (pos + total * (size_t)bytes_pp > len) { free(argb); return 0; }
        for (i = 0; i < total; i++) {
            int y = (int)(i / (size_t)w);
            int x = (int)(i % (size_t)w);
            int dy = top_down ? y : (h - 1 - y);
            argb[(size_t)dy * (size_t)w + (size_t)x] = tga_px(data + pos + i * (size_t)bytes_pp, bpp);
        }
    } else {
        while (i < total && pos < len) {
            uint8_t pkt = data[pos++];
            int cnt = (pkt & 0x7F) + 1;
            int k;
            if (pkt & 0x80) {
                uint32_t c;
                if (pos + (size_t)bytes_pp > len) break;
                c = tga_px(data + pos, bpp);
                pos += (size_t)bytes_pp;
                for (k = 0; k < cnt && i < total; k++, i++) {
                    int y = (int)(i / (size_t)w), x = (int)(i % (size_t)w);
                    int dy = top_down ? y : (h - 1 - y);
                    argb[(size_t)dy * (size_t)w + (size_t)x] = c;
                }
            } else {
                for (k = 0; k < cnt && i < total && pos + (size_t)bytes_pp <= len; k++, i++) {
                    int y = (int)(i / (size_t)w), x = (int)(i % (size_t)w);
                    int dy = top_down ? y : (h - 1 - y);
                    argb[(size_t)dy * (size_t)w + (size_t)x] = tga_px(data + pos, bpp);
                    pos += (size_t)bytes_pp;
                }
            }
        }
    }
    *out_argb = argb;
    *out_w = w;
    *out_h = h;
    return 1;
}

int fw_image_decode_mem(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h)
{
    if (!data || len < 6 || !out_argb || !out_w || !out_h) return 0;
    if (len >= 12 && memcmp(data, "FORM", 4) == 0 &&
        (memcmp(data + 8, "ILBM", 4) == 0 || memcmp(data + 8, "PBM ", 4) == 0)) {
        return fw_ilbm_decode(data, len, out_argb, out_w, out_h);
    }
    if (len >= 8 && data[0] == 0x89 && memcmp(data + 1, "PNG", 3) == 0) {
        return decode_png(data, len, out_argb, out_w, out_h);
    }
    if (data[0] == 'B' && data[1] == 'M') {
        return decode_bmp(data, len, out_argb, out_w, out_h);
    }
    if (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0) {
        return decode_gif(data, len, out_argb, out_w, out_h);
    }
    if (data[0] == 'P' && data[1] >= '1' && data[1] <= '6' && isspace(data[2])) {
        return decode_pnm(data, len, out_argb, out_w, out_h);
    }
    return 0;
}

int fw_image_load_file(const char *path, uint32_t **out_argb, int *out_w, int *out_h)
{
    size_t len = 0;
    uint8_t *buf = dt_read_file(path, &len, 16 * 1024 * 1024);
    int ok = 0;
    if (buf) {
        ok = fw_image_decode_mem(buf, len, out_argb, out_w, out_h);
        if (!ok && dt_ends_with_ci(path, ".tga")) {
            ok = decode_tga(buf, len, out_argb, out_w, out_h);
        }
        free(buf);
    }
    if (!ok) {
        ok = fw_plat_dt_load_picture(path, out_argb, out_w, out_h);
    }
    return ok;
}

int fw_import_graphic_file(FwApp *app, const char *path, char *err, size_t errcap)
{
    uint32_t *argb = NULL;
    uint8_t *iff_raw = NULL;
    size_t iff_len = 0;
    int w = 0, h = 0;
    FwGraphic g;
    int32_t max_w_dp, gw_dp, gh_dp;

    if (!app || !path) return 0;
    memset(&g, 0, sizeof(g));
    if (fw_ilbm_load_file(path, &iff_raw, &iff_len, &argb, &w, &h)) {
        /* Already native IFF ILBM/PBM */
    } else if (fw_image_load_file(path, &argb, &w, &h)) {
        fw_ilbm_encode(argb, w, h, &iff_raw, &iff_len);
    } else {
        if (err && errcap) snprintf(err, errcap, "Unsupported graphic: %s", path);
        return 0;
    }

    max_w_dp = app->doc.setup.page_w - app->doc.setup.margin_left - app->doc.setup.margin_right;
    if (max_w_dp > 3240) max_w_dp = 3240;
    if (max_w_dp < 720) max_w_dp = 720;
    gw_dp = (int32_t)w * 10;
    gh_dp = (int32_t)h * 10;
    if (gw_dp > max_w_dp && gw_dp > 0) {
        gh_dp = (int32_t)(((int64_t)gh_dp * max_w_dp) / gw_dp);
        gw_dp = max_w_dp;
    }
    if (gh_dp > 3240 && gh_dp > 0) {
        gw_dp = (int32_t)(((int64_t)gw_dp * 3240) / gh_dp);
        gh_dp = 3240;
    }

    g.type = FW_GFX_ILBM;
    g.page_idx = (int8_t)(app->doc.active_sec == FW_SEC_LMASTER ? -1 :
                         (app->doc.active_sec == FW_SEC_RMASTER ? -2 : app->cur_page));
    g.x = app->doc.setup.margin_left + 120;
    g.y = app->doc.setup.margin_top + app->doc.setup.header_h + 120;
    g.w = gw_dp;
    g.h = gh_dp;
    fw_strlcpy(g.ilbm_path, path, sizeof(g.ilbm_path));
    g.ilbm_raw = iff_raw;
    g.ilbm_raw_len = iff_len;
    g.argb = argb;
    g.img_w = w;
    g.img_h = h;
    fw_doc_add_graphic(&app->doc, &g);
    app->dirty_render = 1;
    return 1;
}

/* ==================== Spreadsheet / Table Importers ==================== */
int fw_import_csv_tsv(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t sz = 0, pos = 0;
    uint8_t *buf = dt_read_file(path, &sz, 8 * 1024 * 1024);
    char delim = ',';
    FwTableGrid grid;
    int row = 0, ok;
    if (!buf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open table %s", path);
        return 0;
    }
    fw_table_init(&grid);
    if (sz >= 3 && buf[0] == 0xEF && buf[1] == 0xBB && buf[2] == 0xBF) pos = 3;

    /* Auto-detect delimiter from first line */
    {
        size_t p = pos;
        int tabs = 0, semis = 0, commas = 0;
        while (p < sz && buf[p] != '\n') {
            if (buf[p] == '\t') tabs++;
            else if (buf[p] == ';') semis++;
            else if (buf[p] == ',') commas++;
            p++;
        }
        if (dt_ends_with_ci(path, ".tsv") || (tabs > commas && tabs >= semis)) delim = '\t';
        else if (semis > commas) delim = ';';
        else delim = ',';
    }

    while (pos < sz && row < FW_TABLE_MAX_ROWS) {
        int col = 0;
        while (pos < sz && buf[pos] != '\n' && buf[pos] != '\r') {
            char cell[512];
            int cl = 0;
            if (buf[pos] == '"') {
                pos++;
                while (pos < sz) {
                    if (buf[pos] == '"') {
                        if (pos + 1 < sz && buf[pos + 1] == '"') {
                            if (cl < 511) cell[cl++] = '"';
                            pos += 2;
                        } else {
                            pos++;
                            break;
                        }
                    } else {
                        if (cl < 511) cell[cl++] = (char)buf[pos];
                        pos++;
                    }
                }
                while (pos < sz && buf[pos] != delim && buf[pos] != '\n' && buf[pos] != '\r') pos++;
            } else {
                while (pos < sz && buf[pos] != delim && buf[pos] != '\n' && buf[pos] != '\r') {
                    if (cl < 511) cell[cl++] = (char)buf[pos];
                    pos++;
                }
            }
            cell[cl] = '\0';
            if (col < FW_TABLE_MAX_COLS) {
                char lat[512];
                fw_utf8_to_latin1(cell, (size_t)cl, lat, sizeof(lat));
                fw_table_set_cell(&grid, row, col, lat);
            }
            col++;
            if (pos < sz && buf[pos] == delim) pos++;
            else break;
        }
        while (pos < sz && (buf[pos] == '\r' || buf[pos] == '\n')) pos++;
        if (col > 0) row++;
    }
    free(buf);
    ok = fw_table_insert_grid(doc, &grid);
    fw_table_free(&grid);
    if (!ok && err && errcap) snprintf(err, errcap, "No table rows in %s", path);
    return ok;
}

int fw_import_sylk(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t sz = 0, pos = 0;
    uint8_t *buf = dt_read_file(path, &sz, 8 * 1024 * 1024);
    FwTableGrid grid;
    int cur_r = 0, cur_c = 0, ok;
    if (!buf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open SYLK %s", path);
        return 0;
    }
    fw_table_init(&grid);
    while (pos < sz) {
        char line[1024];
        size_t ll = 0;
        while (pos < sz && buf[pos] != '\n' && buf[pos] != '\r') {
            if (ll + 1 < sizeof(line)) line[ll++] = (char)buf[pos];
            pos++;
        }
        line[ll] = '\0';
        while (pos < sz && (buf[pos] == '\r' || buf[pos] == '\n')) pos++;
        if (line[0] == 'C' && line[1] == ';') {
            const char *p = line + 2;
            char kval[256] = "";
            int has_k = 0;
            while (*p) {
                char tag = *p++;
                if (tag == 'Y') cur_r = atoi(p) - 1;
                else if (tag == 'X') cur_c = atoi(p) - 1;
                else if (tag == 'K') {
                    int ki = 0;
                    has_k = 1;
                    if (*p == '"') {
                        p++;
                        while (*p && *p != '"' && ki < 255) kval[ki++] = *p++;
                        if (*p == '"') p++;
                    } else {
                        while (*p && *p != ';' && ki < 255) kval[ki++] = *p++;
                    }
                    kval[ki] = '\0';
                }
                while (*p && *p != ';') p++;
                if (*p == ';') p++;
            }
            if (has_k && cur_r >= 0 && cur_c >= 0) {
                fw_table_set_cell(&grid, cur_r, cur_c, kval);
            }
        }
    }
    free(buf);
    ok = fw_table_insert_grid(doc, &grid);
    fw_table_free(&grid);
    if (!ok && err && errcap) snprintf(err, errcap, "No cells in SYLK %s", path);
    return ok;
}

int fw_import_dif(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t sz = 0, pos = 0;
    uint8_t *buf = dt_read_file(path, &sz, 8 * 1024 * 1024);
    FwTableGrid grid;
    int in_data = 0, row = -1, col = 0, ok;
    if (!buf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open DIF %s", path);
        return 0;
    }
    fw_table_init(&grid);
    while (pos < sz) {
        char l1[256], l2[512];
        size_t ll = 0;
        while (pos < sz && buf[pos] != '\n' && buf[pos] != '\r') {
            if (ll + 1 < sizeof(l1)) l1[ll++] = (char)buf[pos];
            pos++;
        }
        l1[ll] = '\0';
        while (pos < sz && (buf[pos] == '\r' || buf[pos] == '\n')) pos++;
        if (!in_data) {
            if (strcmp(l1, "DATA") == 0) in_data = 1;
            continue;
        }
        ll = 0;
        while (pos < sz && buf[pos] != '\n' && buf[pos] != '\r') {
            if (ll + 1 < sizeof(l2)) l2[ll++] = (char)buf[pos];
            pos++;
        }
        l2[ll] = '\0';
        while (pos < sz && (buf[pos] == '\r' || buf[pos] == '\n')) pos++;
        if (strncmp(l1, "-1,0", 4) == 0) {
            if (strcmp(l2, "BOT") == 0) { row++; col = 0; }
            else if (strcmp(l2, "EOD") == 0) break;
        } else if (strncmp(l1, "1,0", 3) == 0 && row >= 0) {
            char *s = l2;
            size_t n;
            if (*s == '"') {
                s++;
                n = strlen(s);
                if (n > 0 && s[n - 1] == '"') s[n - 1] = '\0';
            }
            fw_table_set_cell(&grid, row, col++, s);
        } else if (strncmp(l1, "0,", 2) == 0 && row >= 0) {
            fw_table_set_cell(&grid, row, col++, l1 + 2);
        }
    }
    free(buf);
    ok = fw_table_insert_grid(doc, &grid);
    fw_table_free(&grid);
    if (!ok && err && errcap) snprintf(err, errcap, "No cells in DIF %s", path);
    return ok;
}

static int xml_attr_val(const char *tag, size_t tlen, const char *attr, char *out, size_t cap)
{
    size_t alen = strlen(attr), i = 0;
    out[0] = '\0';
    while (i + alen + 1 < tlen) {
        while (i < tlen && !isspace((unsigned char)tag[i])) i++;
        while (i < tlen && isspace((unsigned char)tag[i])) i++;
        if (i + alen >= tlen) break;
        if (fw_strncasecmp(tag + i, attr, alen) == 0 && tag[i + alen] == '=') {
            size_t j = i + alen + 1, o = 0;
            char q = 0;
            if (j < tlen && (tag[j] == '"' || tag[j] == '\'')) {
                q = tag[j++];
                while (j < tlen && tag[j] != q && o + 1 < cap) out[o++] = tag[j++];
            } else {
                while (j < tlen && !isspace((unsigned char)tag[j]) && tag[j] != '>' && tag[j] != '/' && o + 1 < cap)
                    out[o++] = tag[j++];
            }
            out[o] = '\0';
            return 1;
        }
        i++;
    }
    return 0;
}

static int xlsx_col_from_ref(const char *ref)
{
    int col = 0;
    while (*ref && isalpha((unsigned char)*ref)) {
        col = col * 26 + (toupper((unsigned char)*ref) - 'A' + 1);
        ref++;
    }
    return col - 1;
}

static int xlsx_row_from_ref(const char *ref)
{
    while (*ref && isalpha((unsigned char)*ref)) ref++;
    return atoi(ref) - 1;
}

int fw_import_xlsx(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t zlen = 0, slen = 0, xlen = 0, i = 0;
    uint8_t *zbuf = dt_read_file(path, &zlen, 32 * 1024 * 1024);
    uint8_t *sxml = NULL, *xml = NULL;
    char **sst = NULL;
    int sst_cnt = 0, sst_cap = 0;
    char sheet_name[96] = "xl/worksheets/sheet1.xml";
    FwTableGrid grid;
    int ok;

    if (!zbuf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open XLSX %s", path);
        return 0;
    }
    /* Parse sharedStrings.xml if present */
    if (fw_zip_read_entry(zbuf, zlen, "xl/sharedStrings.xml", &sxml, &slen) && sxml) {
        int in_si = 0, in_t = 0;
        char cur[512];
        size_t cl = 0;
        i = 0;
        while (i < slen) {
            if (sxml[i] == '<') {
                size_t end = i + 1;
                int is_close = 0;
                const char *tg;
                size_t tl, np = 0;
                char nm[32];
                int nl = 0;
                while (end < slen && sxml[end] != '>') end++;
                if (end >= slen) break;
                tg = (const char *)(sxml + i + 1); tl = end - i - 1;
                if (tl > 0 && tg[0] == '/') { is_close = 1; tg++; tl--; }
                while (np < tl && !isspace((unsigned char)tg[np]) && tg[np] != '/' && nl < 31) nm[nl++] = tg[np++];
                nm[nl] = '\0';
                if (!is_close) {
                    if (strcmp(nm, "si") == 0) { in_si = 1; cl = 0; cur[0] = '\0'; }
                    else if (strcmp(nm, "t") == 0 && in_si) in_t = 1;
                } else {
                    if (strcmp(nm, "t") == 0) in_t = 0;
                    else if (strcmp(nm, "si") == 0 && in_si) {
                        if (sst_cnt >= sst_cap) {
                            int nc = sst_cap ? sst_cap * 2 : 64;
                            char **ns = (char **)realloc(sst, (size_t)nc * sizeof(char *));
                            if (ns) { sst = ns; sst_cap = nc; }
                        }
                        if (sst_cnt < sst_cap) sst[sst_cnt++] = fw_strdup(cur);
                        in_si = 0;
                    }
                }
                i = end + 1;
            } else {
                size_t st = i;
                while (i < slen && sxml[i] != '<') i++;
                if (in_t && i > st) {
                    char dec[512];
                    fw_decode_xml_entities((const char *)(sxml + st), i - st, dec, sizeof(dec));
                    {
                        size_t dl = strlen(dec);
                        if (cl + dl < sizeof(cur) - 1) { memcpy(cur + cl, dec, dl); cl += dl; cur[cl] = '\0'; }
                    }
                }
            }
        }
        free(sxml);
    }

    if (!fw_zip_has_entry(zbuf, zlen, sheet_name)) {
        fw_zip_find_first_prefix(zbuf, zlen, "xl/worksheets/sheet", sheet_name, sizeof(sheet_name));
    }
    if (!fw_zip_read_entry(zbuf, zlen, sheet_name, &xml, &xlen) || !xml) {
        int k;
        for (k = 0; k < sst_cnt; k++) free(sst[k]);
        free(sst); free(zbuf);
        if (err && errcap) snprintf(err, errcap, "No worksheet found in XLSX");
        return 0;
    }
    free(zbuf);

    fw_table_init(&grid);
    {
        int cur_r = -1, cur_c = -1, in_v = 0, in_t = 0;
        char ctype[16] = "";
        char val[512];
        size_t vl = 0;
        val[0] = '\0';
        i = 0;
        while (i < xlen) {
            if (xml[i] == '<') {
                size_t end = i + 1;
                int is_close = 0, self_close = 0;
                const char *tg;
                size_t tl, np = 0;
                char nm[32], aval[32];
                int nl = 0;
                while (end < xlen && xml[end] != '>') end++;
                if (end >= xlen) break;
                tg = (const char *)(xml + i + 1); tl = end - i - 1;
                if (tl > 0 && tg[0] == '/') { is_close = 1; tg++; tl--; }
                if (tl > 0 && tg[tl - 1] == '/') { self_close = 1; tl--; }
                while (np < tl && !isspace((unsigned char)tg[np]) && nl < 31) nm[nl++] = tg[np++];
                nm[nl] = '\0';
                if (!is_close) {
                    if (strcmp(nm, "c") == 0) {
                        if (xml_attr_val(tg, tl, "r", aval, sizeof(aval))) {
                            cur_c = xlsx_col_from_ref(aval);
                            cur_r = xlsx_row_from_ref(aval);
                        }
                        if (!xml_attr_val(tg, tl, "t", ctype, sizeof(ctype))) ctype[0] = '\0';
                        vl = 0; val[0] = '\0';
                    } else if (strcmp(nm, "v") == 0 && !self_close) in_v = 1;
                    else if (strcmp(nm, "t") == 0 && !self_close) in_t = 1;
                } else {
                    if (strcmp(nm, "v") == 0) in_v = 0;
                    else if (strcmp(nm, "t") == 0) in_t = 0;
                    else if (strcmp(nm, "c") == 0 && cur_r >= 0 && cur_c >= 0) {
                        if (strcmp(ctype, "s") == 0) {
                            int idx = atoi(val);
                            if (idx >= 0 && idx < sst_cnt && sst[idx]) {
                                fw_table_set_cell(&grid, cur_r, cur_c, sst[idx]);
                            }
                        } else if (vl > 0) {
                            fw_table_set_cell(&grid, cur_r, cur_c, val);
                        }
                        cur_r = -1; cur_c = -1;
                    }
                }
                i = end + 1;
            } else {
                size_t st = i;
                while (i < xlen && xml[i] != '<') i++;
                if ((in_v || in_t) && i > st) {
                    char dec[512];
                    fw_decode_xml_entities((const char *)(xml + st), i - st, dec, sizeof(dec));
                    {
                        size_t dl = strlen(dec);
                        if (vl + dl < sizeof(val) - 1) { memcpy(val + vl, dec, dl); vl += dl; val[vl] = '\0'; }
                    }
                }
            }
        }
    }
    free(xml);
    {
        int k;
        for (k = 0; k < sst_cnt; k++) free(sst[k]);
        free(sst);
    }
    ok = fw_table_insert_grid(doc, &grid);
    fw_table_free(&grid);
    if (!ok && err && errcap) snprintf(err, errcap, "No cells in XLSX %s", path);
    return ok;
}

int fw_import_ods(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t zlen = 0, xlen = 0, i = 0;
    uint8_t *zbuf = dt_read_file(path, &zlen, 32 * 1024 * 1024);
    uint8_t *xml = NULL;
    FwTableGrid grid;
    int in_tbl = 0, in_tc = 0, in_p = 0, row = 0, col = 0, rep = 1, ok;
    char cell[512];
    size_t cl = 0;

    if (!zbuf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open ODS %s", path);
        return 0;
    }
    if (!fw_zip_read_entry(zbuf, zlen, "content.xml", &xml, &xlen) || !xml) {
        free(zbuf);
        if (err && errcap) snprintf(err, errcap, "Invalid ODS archive");
        return 0;
    }
    free(zbuf);
    fw_table_init(&grid);
    cell[0] = '\0';

    while (i < xlen) {
        if (xml[i] == '<') {
            size_t end = i + 1;
            int is_close = 0, self_close = 0;
            const char *tg;
            size_t tl, np = 0;
            char nm[48], aval[32];
            int nl = 0;
            while (end < xlen && xml[end] != '>') end++;
            if (end >= xlen) break;
            tg = (const char *)(xml + i + 1); tl = end - i - 1;
            if (tl > 0 && tg[0] == '/') { is_close = 1; tg++; tl--; }
            if (tl > 0 && tg[tl - 1] == '/') { self_close = 1; tl--; }
            while (np < tl && !isspace((unsigned char)tg[np]) && nl < 47) nm[nl++] = tg[np++];
            nm[nl] = '\0';

            if (!is_close) {
                if (strcmp(nm, "table:table") == 0 && !in_tbl) {
                    in_tbl = 1; row = 0;
                } else if (strcmp(nm, "table:table-row") == 0 && in_tbl) {
                    col = 0;
                } else if (strcmp(nm, "table:table-cell") == 0 && in_tbl) {
                    rep = 1;
                    if (xml_attr_val(tg, tl, "table:number-columns-repeated", aval, sizeof(aval))) {
                        rep = atoi(aval);
                        if (rep < 1) rep = 1;
                        if (rep > FW_TABLE_MAX_COLS) rep = FW_TABLE_MAX_COLS;
                    }
                    if (self_close) {
                        col += rep;
                    } else {
                        in_tc = 1; cl = 0; cell[0] = '\0';
                    }
                } else if (strcmp(nm, "text:p") == 0 && in_tc && !self_close) {
                    in_p = 1;
                }
            } else {
                if (strcmp(nm, "text:p") == 0) in_p = 0;
                else if (strcmp(nm, "table:table-cell") == 0 && in_tc) {
                    int k;
                    for (k = 0; k < rep && col < FW_TABLE_MAX_COLS; k++) {
                        if (cl > 0) fw_table_set_cell(&grid, row, col, cell);
                        col++;
                    }
                    in_tc = 0;
                } else if (strcmp(nm, "table:table-row") == 0 && in_tbl) {
                    if (col > 0 && grid.cols > 0) row++;
                } else if (strcmp(nm, "table:table") == 0 && in_tbl) {
                    break; /* import first sheet cleanly */
                }
            }
            i = end + 1;
        } else {
            size_t st = i;
            while (i < xlen && xml[i] != '<') i++;
            if (in_p && i > st) {
                char dec[512];
                fw_decode_xml_entities((const char *)(xml + st), i - st, dec, sizeof(dec));
                {
                    size_t dl = strlen(dec);
                    if (cl + dl < sizeof(cell) - 1) { memcpy(cell + cl, dec, dl); cl += dl; cell[cl] = '\0'; }
                }
            }
        }
    }
    free(xml);
    ok = fw_table_insert_grid(doc, &grid);
    fw_table_free(&grid);
    if (!ok && err && errcap) snprintf(err, errcap, "No cells in ODS %s", path);
    return ok;
}

int fw_import_table_file(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    if (!doc || !path) return 0;
    if (dt_ends_with_ci(path, ".xlsx")) return fw_import_xlsx(doc, path, err, errcap);
    if (dt_ends_with_ci(path, ".ods"))  return fw_import_ods(doc, path, err, errcap);
    if (dt_ends_with_ci(path, ".slk"))  return fw_import_sylk(doc, path, err, errcap);
    if (dt_ends_with_ci(path, ".dif"))  return fw_import_dif(doc, path, err, errcap);
    if (dt_ends_with_ci(path, ".csv") || dt_ends_with_ci(path, ".tsv"))
        return fw_import_csv_tsv(doc, path, err, errcap);
    /* Magic fallback */
    {
        FILE *fp = fopen(path, "rb");
        uint8_t h[64];
        size_t n = 0;
        if (fp) { n = fread(h, 1, sizeof(h) - 1, fp); h[n] = '\0'; fclose(fp); }
        if (n >= 4 && strncmp((const char *)h, "ID;P", 4) == 0) return fw_import_sylk(doc, path, err, errcap);
        if (n >= 5 && strncmp((const char *)h, "TABLE", 5) == 0) return fw_import_dif(doc, path, err, errcap);
    }
    return fw_import_csv_tsv(doc, path, err, errcap);
}

int fw_import_text_at_cursor(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    FwDocument tmp;
    int ok;
    if (!doc || !path) return 0;
    fw_doc_init(&tmp);
    ok = fw_load_document_auto(&tmp, path, err, errcap);
    if (ok) fw_doc_append_from_doc(doc, &tmp);
    fw_doc_free(&tmp);
    return ok;
}

int fw_import_any_file(FwApp *app, const char *path, int insert_at_cursor, char *err, size_t errcap)
{
    uint8_t h[16];
    size_t n = 0;
    FILE *fp;
    char dt_grp[16] = "", dt_name[64] = "";

    if (!app || !path) return 0;
    fp = fopen(path, "rb");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot open %s", path);
        return 0;
    }
    n = fread(h, 1, sizeof(h), fp);
    fclose(fp);

    /* Graphics detection (magic or extension) */
    if ((n >= 12 && memcmp(h, "FORM", 4) == 0 && (memcmp(h + 8, "ILBM", 4) == 0 || memcmp(h + 8, "PBM ", 4) == 0)) ||
        (n >= 8 && h[0] == 0x89 && memcmp(h + 1, "PNG", 3) == 0) ||
        (n >= 2 && h[0] == 'B' && h[1] == 'M') ||
        (n >= 6 && (memcmp(h, "GIF87a", 6) == 0 || memcmp(h, "GIF89a", 6) == 0)) ||
        (n >= 3 && h[0] == 'P' && h[1] >= '1' && h[1] <= '6' && isspace(h[2])) ||
        dt_ends_with_ci(path, ".ilbm") || dt_ends_with_ci(path, ".iff") ||
        dt_ends_with_ci(path, ".png")  || dt_ends_with_ci(path, ".bmp") ||
        dt_ends_with_ci(path, ".gif")  || dt_ends_with_ci(path, ".ppm") ||
        dt_ends_with_ci(path, ".pgm")  || dt_ends_with_ci(path, ".pbm") ||
        dt_ends_with_ci(path, ".tga")  || dt_ends_with_ci(path, ".jpg") ||
        dt_ends_with_ci(path, ".jpeg") || dt_ends_with_ci(path, ".tif") ||
        dt_ends_with_ci(path, ".tiff")) {
        return fw_import_graphic_file(app, path, err, errcap);
    }

    /* Spreadsheets / tables */
    if (dt_ends_with_ci(path, ".xlsx") || dt_ends_with_ci(path, ".ods") ||
        dt_ends_with_ci(path, ".slk")  || dt_ends_with_ci(path, ".dif") ||
        dt_ends_with_ci(path, ".csv")  || dt_ends_with_ci(path, ".tsv") ||
        (n >= 4 && strncmp((const char *)h, "ID;P", 4) == 0) ||
        (n >= 5 && strncmp((const char *)h, "TABLE", 5) == 0)) {
        if (!insert_at_cursor) fw_doc_clear(&app->doc);
        if (fw_import_table_file(&app->doc, path, err, errcap)) {
            if (!insert_at_cursor) fw_strlcpy(app->doc.filename, path, sizeof(app->doc.filename));
            app->layout.dirty = 1;
            app->dirty_render = 1;
            return 1;
        }
        return 0;
    }

    /* Native AmigaOS DataTypes probe for unknown binary formats */
    if (fw_plat_dt_probe(path, dt_grp, sizeof(dt_grp), dt_name, sizeof(dt_name))) {
        if (strcmp(dt_grp, "pict") == 0) {
            return fw_import_graphic_file(app, path, err, errcap);
        }
        if (strcmp(dt_grp, "text") == 0 || strcmp(dt_grp, "docu") == 0) {
            char *dt_txt = NULL;
            size_t dt_len = 0;
            if (fw_plat_dt_load_text(path, &dt_txt, &dt_len) && dt_txt) {
                if (!insert_at_cursor) fw_doc_clear(&app->doc);
                fw_insert_ansi_text(&app->doc, dt_txt, dt_len, 1);
                free(dt_txt);
                app->layout.dirty = 1;
                app->dirty_render = 1;
                return 1;
            }
        }
    }

    /* Rich documents & plain text */
    if (insert_at_cursor) {
        if (fw_import_text_at_cursor(&app->doc, path, err, errcap)) {
            app->layout.dirty = 1;
            app->dirty_render = 1;
            return 1;
        }
        return 0;
    }
    if (fw_load_document_auto(&app->doc, path, err, errcap)) {
        app->layout.dirty = 1;
        app->cur_page = 0;
        app->scroll_y = 0;
        app->dirty_render = 1;
        return 1;
    }
    return 0;
}
