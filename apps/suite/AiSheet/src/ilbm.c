#include "aisheet.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t rd_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static uint16_t rd_le16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[1] << 8) | p[0]);
}

static uint32_t rd_le32(const uint8_t *p)
{
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[1] << 8)  | (uint32_t)p[0];
}

static void wr_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFF);
}

static void wr_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF);
    p[3] = (uint8_t)(v & 0xFF);
}

/* Decode IFF FORM ILBM (1..8 bitplane CMAP + 24-bit planar + ByteRun1 compression) */
int as_img_decode_ilbm_mem(const uint8_t *data, size_t len, uint32_t **argb_out, int *w_out, int *h_out)
{
    if (!data || len < 12 || !argb_out || !w_out || !h_out) return 0;
    if (memcmp(data, "FORM", 4) != 0 || memcmp(data + 8, "ILBM", 4) != 0) return 0;

    int w = 0, h = 0, nplanes = 0, comp = 0;
    uint32_t pal[256];
    for (int i = 0; i < 256; i++) {
        uint8_t v = (uint8_t)i;
        pal[i] = 0xFF000000U | ((uint32_t)v << 16) | ((uint32_t)v << 8) | v;
    }

    const uint8_t *body = NULL;
    size_t body_len = 0;

    size_t pos = 12;
    while (pos + 8 <= len) {
        const uint8_t *ck = data + pos;
        uint32_t cksz = rd_be32(ck + 4);
        pos += 8;
        if (pos + cksz > len) break;
        if (memcmp(ck, "BMHD", 4) == 0 && cksz >= 12) {
            w = rd_be16(data + pos);
            h = rd_be16(data + pos + 2);
            nplanes = data[pos + 8];
            comp = data[pos + 10];
        } else if (memcmp(ck, "CMAP", 4) == 0) {
            int ncolors = (int)(cksz / 3);
            if (ncolors > 256) ncolors = 256;
            for (int i = 0; i < ncolors; i++) {
                uint8_t r = data[pos + i * 3];
                uint8_t g = data[pos + i * 3 + 1];
                uint8_t b = data[pos + i * 3 + 2];
                pal[i] = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
            }
        } else if (memcmp(ck, "BODY", 4) == 0) {
            body = data + pos;
            body_len = cksz;
        }
        pos += cksz + (cksz & 1U);
    }

    if (!body || w <= 0 || h <= 0 || w > 4096 || h > 4096) return 0;
    if (nplanes < 1 || (nplanes > 8 && nplanes != 24)) return 0;

    int row_bytes = ((w + 15) / 16) * 2;
    size_t raw_size = (size_t)row_bytes * (size_t)nplanes * (size_t)h;
    uint8_t *raw = (uint8_t *)calloc(1, raw_size);
    if (!raw) return 0;

    if (comp == 0) {
        size_t cp = (body_len < raw_size) ? body_len : raw_size;
        memcpy(raw, body, cp);
    } else if (comp == 1) {
        size_t src = 0, dst = 0;
        while (src < body_len && dst < raw_size) {
            int8_t n = (int8_t)body[src++];
            if (n >= 0) {
                size_t cnt = (size_t)n + 1;
                if (src + cnt > body_len) cnt = body_len - src;
                if (dst + cnt > raw_size) cnt = raw_size - dst;
                memcpy(raw + dst, body + src, cnt);
                src += cnt;
                dst += cnt;
            } else if (n != -128) {
                size_t cnt = (size_t)(1 - n);
                if (src >= body_len) break;
                uint8_t val = body[src++];
                if (dst + cnt > raw_size) cnt = raw_size - dst;
                memset(raw + dst, val, cnt);
                dst += cnt;
            }
        }
    } else {
        free(raw);
        return 0;
    }

    uint32_t *argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!argb) { free(raw); return 0; }

    for (int y = 0; y < h; y++) {
        const uint8_t *scan = raw + (size_t)y * (size_t)row_bytes * (size_t)nplanes;
        for (int x = 0; x < w; x++) {
            int bx = x >> 3;
            int bit = 7 - (x & 7);
            if (nplanes == 24) {
                uint32_t r = 0, g = 0, b = 0;
                for (int p = 0; p < 8; p++) {
                    if ((scan[(size_t)p * row_bytes + bx] >> bit) & 1) r |= (1U << p);
                    if ((scan[(size_t)(p + 8) * row_bytes + bx] >> bit) & 1) g |= (1U << p);
                    if ((scan[(size_t)(p + 16) * row_bytes + bx] >> bit) & 1) b |= (1U << p);
                }
                argb[(size_t)y * w + x] = 0xFF000000U | (r << 16) | (g << 8) | b;
            } else {
                uint32_t idx = 0;
                for (int p = 0; p < nplanes; p++) {
                    if ((scan[(size_t)p * row_bytes + bx] >> bit) & 1) idx |= (1U << p);
                }
                argb[(size_t)y * w + x] = pal[idx & 255U];
            }
        }
    }

    free(raw);
    *argb_out = argb;
    *w_out = w;
    *h_out = h;
    return 1;
}

/* Encode 24-bit planar IFF FORM ILBM into memory buffer (for DataTypes & Amiga Clipboard) */
int as_img_encode_ilbm_mem(const uint32_t *argb, int w, int h, uint8_t **out_buf, size_t *out_len)
{
    if (!argb || w <= 0 || h <= 0 || !out_buf || !out_len) return 0;
    int row_bytes = ((w + 15) / 16) * 2;
    size_t body_sz = (size_t)row_bytes * 24U * (size_t)h;
    size_t total = 12 + (8 + 20) + (8 + body_sz + (body_sz & 1U));
    uint8_t *buf = (uint8_t *)calloc(1, total);
    if (!buf) return 0;

    memcpy(buf, "FORM", 4);
    wr_be32(buf + 4, (uint32_t)(total - 8));
    memcpy(buf + 8, "ILBM", 4);

    /* BMHD */
    size_t p = 12;
    memcpy(buf + p, "BMHD", 4); wr_be32(buf + p + 4, 20); p += 8;
    wr_be16(buf + p + 0, (uint16_t)w);
    wr_be16(buf + p + 2, (uint16_t)h);
    wr_be16(buf + p + 4, 0);
    wr_be16(buf + p + 6, 0);
    buf[p + 8] = 24; /* nPlanes = 24-bit truecolor */
    buf[p + 9] = 0;  /* masking = none */
    buf[p + 10] = 0; /* compression = none */
    buf[p + 11] = 0;
    wr_be16(buf + p + 12, 0);
    buf[p + 14] = 10; buf[p + 15] = 11;
    wr_be16(buf + p + 16, (uint16_t)w);
    wr_be16(buf + p + 18, (uint16_t)h);
    p += 20;

    /* BODY */
    memcpy(buf + p, "BODY", 4); wr_be32(buf + p + 4, (uint32_t)body_sz); p += 8;
    uint8_t *body = buf + p;
    for (int y = 0; y < h; y++) {
        uint8_t *scan = body + (size_t)y * (size_t)row_bytes * 24U;
        for (int x = 0; x < w; x++) {
            uint32_t px = argb[(size_t)y * w + x];
            uint8_t r = (uint8_t)((px >> 16) & 0xFF);
            uint8_t g = (uint8_t)((px >> 8) & 0xFF);
            uint8_t b = (uint8_t)(px & 0xFF);
            int bx = x >> 3;
            uint8_t mask = (uint8_t)(1U << (7 - (x & 7)));
            for (int bit = 0; bit < 8; bit++) {
                if ((r >> bit) & 1) scan[(size_t)bit * row_bytes + bx] |= mask;
                if ((g >> bit) & 1) scan[(size_t)(bit + 8) * row_bytes + bx] |= mask;
                if ((b >> bit) & 1) scan[(size_t)(bit + 16) * row_bytes + bx] |= mask;
            }
        }
    }

    *out_buf = buf;
    *out_len = total;
    return 1;
}

int as_img_save_ilbm(const char *path, const uint32_t *argb, int w, int h)
{
    uint8_t *buf = NULL;
    size_t len = 0;
    if (!as_img_encode_ilbm_mem(argb, w, h, &buf, &len)) return 0;
    FILE *f = fopen(path, "wb");
    if (!f) { free(buf); return 0; }
    int ok = (fwrite(buf, 1, len, f) == len);
    fclose(f);
    free(buf);
    return ok;
}

int as_img_save_ppm(const char *path, const uint32_t *argb, int w, int h)
{
    if (!path || !argb || w <= 0 || h <= 0) return 0;
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    uint8_t *row = (uint8_t *)malloc((size_t)w * 3U);
    if (!row) { fclose(f); return 0; }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t px = argb[(size_t)y * w + x];
            row[x * 3 + 0] = (uint8_t)((px >> 16) & 0xFF);
            row[x * 3 + 1] = (uint8_t)((px >> 8) & 0xFF);
            row[x * 3 + 2] = (uint8_t)(px & 0xFF);
        }
        fwrite(row, 1, (size_t)w * 3U, f);
    }
    free(row);
    fclose(f);
    return 1;
}

static int decode_bmp_mem(const uint8_t *data, size_t len, uint32_t **argb_out, int *w_out, int *h_out)
{
    if (len < 54 || data[0] != 'B' || data[1] != 'M') return 0;
    uint32_t off = rd_le32(data + 10);
    int32_t w = (int32_t)rd_le32(data + 18);
    int32_t h = (int32_t)rd_le32(data + 22);
    uint16_t bpp = rd_le16(data + 28);
    uint32_t comp = rd_le32(data + 30);
    int top_down = 0;
    if (h < 0) { top_down = 1; h = -h; }
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || comp != 0 || (bpp != 24 && bpp != 32)) return 0;
    int stride = ((w * (bpp / 8)) + 3) & ~3;
    if (off + (size_t)stride * (size_t)h > len) return 0;
    uint32_t *argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!argb) return 0;
    for (int y = 0; y < h; y++) {
        int sy = top_down ? y : (h - 1 - y);
        const uint8_t *src = data + off + (size_t)sy * stride;
        for (int x = 0; x < w; x++) {
            int step = bpp / 8;
            uint8_t b = src[x * step + 0];
            uint8_t g = src[x * step + 1];
            uint8_t r = src[x * step + 2];
            argb[(size_t)y * w + x] = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        }
    }
    *argb_out = argb; *w_out = w; *h_out = h;
    return 1;
}

static int decode_ppm_mem(const uint8_t *data, size_t len, uint32_t **argb_out, int *w_out, int *h_out)
{
    if (len < 12 || data[0] != 'P' || data[1] != '6') return 0;
    size_t p = 2;
    int vals[3] = {0, 0, 0};
    for (int i = 0; i < 3; i++) {
        while (p < len) {
            if (data[p] == '#') { while (p < len && data[p] != '\n') p++; }
            else if (data[p] <= ' ') p++;
            else break;
        }
        while (p < len && data[p] >= '0' && data[p] <= '9') {
            vals[i] = vals[i] * 10 + (data[p++] - '0');
        }
    }
    if (p < len && data[p] <= ' ') p++;
    int w = vals[0], h = vals[1];
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || vals[2] != 255) return 0;
    if (p + (size_t)w * (size_t)h * 3U > len) return 0;
    uint32_t *argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!argb) return 0;
    const uint8_t *rgb = data + p;
    for (int i = 0; i < w * h; i++) {
        argb[i] = 0xFF000000U | ((uint32_t)rgb[i * 3] << 16) |
                  ((uint32_t)rgb[i * 3 + 1] << 8) | rgb[i * 3 + 2];
    }
    *argb_out = argb; *w_out = w; *h_out = h;
    return 1;
}

int as_img_load_file(const char *path, uint32_t **argb_out, int *w_out, int *h_out)
{
    if (!path || !argb_out || !w_out || !h_out) return 0;
    /* Try native AmigaOS DataTypes first when available */
    if (as_plat_dt_import_image(path, argb_out, w_out, h_out)) return 1;

    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 32 * 1024 * 1024) { fclose(f); return 0; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);

    int ok = as_img_decode_ilbm_mem(buf, nr, argb_out, w_out, h_out);
    if (!ok) ok = decode_bmp_mem(buf, nr, argb_out, w_out, h_out);
    if (!ok) ok = decode_ppm_mem(buf, nr, argb_out, w_out, h_out);
    free(buf);
    return ok;
}
