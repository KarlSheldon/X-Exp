#include "ag.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Clean-room big-endian Amiga IFF FORM ILBM / PBM decoder (uncompressed & ByteRun1,
 * 1..8 bitplanes with CMAP, 8-bit chunky PBM, or 24-bit planar) and 24-bit ByteRun1 encoder.
 */

int ag_ilbm_decode(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h)
{
    uint32_t form_len, pos;
    int w = 0, h = 0, nplanes = 0, masking = 0, comp = 0, is_pbm = 0;
    const uint8_t *cmap = NULL, *body = NULL;
    size_t cmap_len = 0, body_len = 0;
    size_t row_bytes, plane_stride, needed;
    uint8_t *raw = NULL;
    uint32_t *argb = NULL;
    int y, x, p;

    if (!data || len < 12 || memcmp(data, "FORM", 4) != 0) return 0;
    if (memcmp(data + 8, "ILBM", 4) == 0) is_pbm = 0;
    else if (memcmp(data + 8, "PBM ", 4) == 0) is_pbm = 1;
    else return 0;

    form_len = ag_read_be32(data + 4);
    if ((size_t)form_len + 8 > len) form_len = (uint32_t)(len - 8);

    pos = 12;
    while (pos + 8 <= (size_t)form_len + 8 && pos + 8 <= len) {
        const uint8_t *id = data + pos;
        uint32_t clen = ag_read_be32(data + pos + 4);
        const uint8_t *cdata = data + pos + 8;
        if (pos + 8 + clen > len) break;
        if (memcmp(id, "BMHD", 4) == 0 && clen >= 16) {
            w = (int)ag_read_be16(cdata + 0);
            h = (int)ag_read_be16(cdata + 2);
            nplanes = (int)cdata[8];
            masking = (int)cdata[9];
            comp = (int)cdata[10];
        } else if (memcmp(id, "CMAP", 4) == 0) {
            cmap = cdata; cmap_len = clen;
        } else if (memcmp(id, "BODY", 4) == 0) {
            body = cdata; body_len = clen;
        }
        pos += 8 + clen + (clen & 1U);
    }

    if (w <= 0 || h <= 0 || w > AG_MAX_IMG_W || h > AG_MAX_IMG_H || !body || nplanes <= 0 || nplanes > 24) {
        return 0;
    }

    if (is_pbm) {
        row_bytes = (size_t)((w + 1) & ~1);
        plane_stride = row_bytes;
    } else {
        row_bytes = (size_t)(((w + 15) / 16) * 2);
        plane_stride = row_bytes * (size_t)(nplanes + (masking == 1 ? 1 : 0));
    }
    needed = plane_stride * (size_t)h;
    raw = (uint8_t *)calloc(1, needed);
    if (!raw) return 0;

    if (comp == 0) {
        size_t copy_n = body_len < needed ? body_len : needed;
        memcpy(raw, body, copy_n);
    } else if (comp == 1) {
        size_t si = 0, di = 0;
        while (di < needed && si < body_len) {
            int8_t n = (int8_t)body[si++];
            if (n >= 0) {
                size_t cnt = (size_t)n + 1;
                if (si + cnt > body_len) cnt = body_len - si;
                if (di + cnt > needed) cnt = needed - di;
                memcpy(raw + di, body + si, cnt);
                si += cnt; di += cnt;
            } else if (n != -128) {
                size_t cnt = (size_t)(1 - (int)n);
                uint8_t val = (si < body_len) ? body[si++] : 0;
                if (di + cnt > needed) cnt = needed - di;
                memset(raw + di, val, cnt);
                di += cnt;
            }
        }
    } else {
        free(raw);
        return 0;
    }

    argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!argb) { free(raw); return 0; }

    for (y = 0; y < h; y++) {
        const uint8_t *row_base = raw + (size_t)y * plane_stride;
        for (x = 0; x < w; x++) {
            if (is_pbm) {
                uint32_t idx = row_base[x];
                uint32_t r = idx, g = idx, b = idx;
                if (cmap && (size_t)(idx * 3 + 2) < cmap_len) {
                    r = cmap[idx * 3 + 0]; g = cmap[idx * 3 + 1]; b = cmap[idx * 3 + 2];
                }
                argb[(size_t)y * (size_t)w + (size_t)x] = 0xFF000000U | (r << 16) | (g << 8) | b;
            } else if (nplanes == 24) {
                int byte_idx = x >> 3;
                int bit_mask = 0x80 >> (x & 7);
                uint32_t r = 0, g = 0, b = 0;
                for (p = 0; p < 8; p++) {
                    if (row_base[(size_t)p * row_bytes + (size_t)byte_idx] & bit_mask) r |= (1U << p);
                    if (row_base[(size_t)(p + 8) * row_bytes + (size_t)byte_idx] & bit_mask) g |= (1U << p);
                    if (row_base[(size_t)(p + 16) * row_bytes + (size_t)byte_idx] & bit_mask) b |= (1U << p);
                }
                argb[(size_t)y * (size_t)w + (size_t)x] = 0xFF000000U | (r << 16) | (g << 8) | b;
            } else {
                int byte_idx = x >> 3;
                int bit_mask = 0x80 >> (x & 7);
                uint32_t idx = 0, r = 0, g = 0, b = 0;
                for (p = 0; p < nplanes && p < 8; p++) {
                    if (row_base[(size_t)p * row_bytes + (size_t)byte_idx] & bit_mask) idx |= (1U << p);
                }
                if (cmap && (size_t)(idx * 3 + 2) < cmap_len) {
                    r = cmap[idx * 3 + 0]; g = cmap[idx * 3 + 1]; b = cmap[idx * 3 + 2];
                } else {
                    uint32_t v = (idx * 255U) / ((1U << (nplanes > 8 ? 8 : nplanes)) - 1U);
                    r = g = b = v;
                }
                argb[(size_t)y * (size_t)w + (size_t)x] = 0xFF000000U | (r << 16) | (g << 8) | b;
            }
        }
    }
    free(raw);
    *out_argb = argb;
    *out_w = w;
    *out_h = h;
    return 1;
}

static size_t byterun1_encode_row(const uint8_t *src, size_t len, uint8_t *dst)
{
    size_t si = 0, di = 0;
    while (si < len) {
        size_t run = 1;
        while (si + run < len && run < 128 && src[si + run] == src[si]) run++;
        if (run >= 3) {
            dst[di++] = (uint8_t)(257 - run);
            dst[di++] = src[si];
            si += run;
        } else {
            size_t lit = 0;
            while (si + lit < len && lit < 128) {
                if (si + lit + 2 < len &&
                    src[si + lit] == src[si + lit + 1] &&
                    src[si + lit] == src[si + lit + 2]) break;
                lit++;
            }
            if (lit == 0) lit = 1;
            dst[di++] = (uint8_t)(lit - 1);
            memcpy(dst + di, src + si, lit);
            di += lit;
            si += lit;
        }
    }
    return di;
}

int ag_ilbm_encode_24(const uint32_t *argb, int w, int h, uint8_t **out_data, size_t *out_len)
{
    size_t row_bytes, max_body, body_pos = 0, total_len;
    uint8_t *plane_row, *body, *out;
    int y, x, p;

    if (!argb || w <= 0 || h <= 0 || !out_data || !out_len) return 0;
    row_bytes = (size_t)(((w + 15) / 16) * 2);
    max_body = (row_bytes * 2 + 4) * 24 * (size_t)h;
    plane_row = (uint8_t *)malloc(row_bytes);
    body = (uint8_t *)malloc(max_body);
    if (!plane_row || !body) { free(plane_row); free(body); return 0; }

    for (y = 0; y < h; y++) {
        const uint32_t *srow = argb + (size_t)y * (size_t)w;
        for (p = 0; p < 24; p++) {
            int ch_shift = (p < 8) ? 16 : (p < 16 ? 8 : 0);
            uint32_t bit = 1U << (p & 7);
            memset(plane_row, 0, row_bytes);
            for (x = 0; x < w; x++) {
                if (((srow[x] >> ch_shift) & 0xFFU) & bit) {
                    plane_row[x >> 3] |= (uint8_t)(0x80U >> (x & 7));
                }
            }
            body_pos += byterun1_encode_row(plane_row, row_bytes, body + body_pos);
        }
    }
    free(plane_row);

    total_len = 12 + 28 + 8 + body_pos + (body_pos & 1U);
    out = (uint8_t *)calloc(1, total_len);
    if (!out) { free(body); return 0; }

    memcpy(out + 0, "FORM", 4);
    ag_write_be32(out + 4, (uint32_t)(total_len - 8));
    memcpy(out + 8, "ILBM", 4);

    memcpy(out + 12, "BMHD", 4);
    ag_write_be32(out + 16, 20);
    ag_write_be16(out + 20, (uint16_t)w);
    ag_write_be16(out + 22, (uint16_t)h);
    ag_write_be16(out + 24, 0);
    ag_write_be16(out + 26, 0);
    out[28] = 24; /* 24-bit deep ILBM */
    out[29] = 0;  /* no mask */
    out[30] = 1;  /* ByteRun1 */
    out[31] = 0;
    ag_write_be16(out + 32, 0);
    out[34] = 10; out[35] = 11;
    ag_write_be16(out + 36, (uint16_t)w);
    ag_write_be16(out + 38, (uint16_t)h);

    memcpy(out + 40, "BODY", 4);
    ag_write_be32(out + 44, (uint32_t)body_pos);
    memcpy(out + 48, body, body_pos);
    free(body);

    *out_data = out;
    *out_len = total_len;
    return 1;
}
