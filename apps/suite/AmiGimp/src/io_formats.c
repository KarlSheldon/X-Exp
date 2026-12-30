#include "ag.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- CRC32 & Adler32 for Pure-C Spec-Compliant PNG Writer ---- */

static uint32_t s_crc_tab[256];
static int      s_crc_ready = 0;

static void init_crc32(void)
{
    uint32_t i, j, c;
    if (s_crc_ready) return;
    for (i = 0; i < 256; i++) {
        c = i;
        for (j = 0; j < 8; j++) c = (c & 1U) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
        s_crc_tab[i] = c;
    }
    s_crc_ready = 1;
}

static uint32_t calc_crc32(const uint8_t *buf, size_t len)
{
    uint32_t c = 0xFFFFFFFFU;
    size_t i;
    init_crc32();
    for (i = 0; i < len; i++) c = s_crc_tab[(c ^ buf[i]) & 0xFFU] ^ (c >> 8);
    return c ^ 0xFFFFFFFFU;
}

static uint32_t calc_adler32(const uint8_t *buf, size_t len)
{
    uint32_t a = 1, b = 0;
    size_t i;
    for (i = 0; i < len; i++) {
        a = (a + buf[i]) % 65521U;
        b = (b + a) % 65521U;
    }
    return (b << 16) | a;
}

static void write_png_chunk(FILE *fp, const char type[4], const uint8_t *data, uint32_t len)
{
    uint8_t hdr[8], crc_be[4];
    uint8_t *tmp = (uint8_t *)malloc((size_t)len + 4);
    uint32_t crc;
    ag_write_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    fwrite(hdr, 1, 8, fp);
    if (len > 0 && data) fwrite(data, 1, len, fp);
    if (tmp) {
        memcpy(tmp, type, 4);
        if (len > 0 && data) memcpy(tmp + 4, data, len);
        crc = calc_crc32(tmp, (size_t)len + 4);
        free(tmp);
    } else {
        crc = 0;
    }
    ag_write_be32(crc_be, crc);
    fwrite(crc_be, 1, 4, fp);
}

int ag_save_png(const uint32_t *argb, int w, int h, const char *path)
{
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    FILE *fp;
    uint8_t ihdr[13];
    size_t row_bytes, raw_len, max_zlen, zpos = 0, pos = 0;
    uint8_t *raw, *zbuf;
    int y, x;
    uint32_t adler;

    if (!argb || w <= 0 || h <= 0 || !path) return 0;
    row_bytes = (size_t)w * 4 + 1;
    raw_len = row_bytes * (size_t)h;
    raw = (uint8_t *)malloc(raw_len);
    if (!raw) return 0;

    for (y = 0; y < h; y++) {
        uint8_t *dst = raw + (size_t)y * row_bytes;
        const uint32_t *src = argb + (size_t)y * (size_t)w;
        dst[0] = 0; /* filter type 0 */
        for (x = 0; x < w; x++) {
            uint32_t px = src[x];
            dst[1 + x * 4 + 0] = (uint8_t)((px >> 16) & 0xFFU);
            dst[1 + x * 4 + 1] = (uint8_t)((px >> 8)  & 0xFFU);
            dst[1 + x * 4 + 2] = (uint8_t)(px & 0xFFU);
            dst[1 + x * 4 + 3] = (uint8_t)((px >> 24) & 0xFFU);
        }
    }

    adler = calc_adler32(raw, raw_len);
    max_zlen = 2 + raw_len + (raw_len / 65535 + 2) * 5 + 4;
    zbuf = (uint8_t *)malloc(max_zlen);
    if (!zbuf) { free(raw); return 0; }

    /* Zlib header (CMF=0x78, FLG=0x01) + stored deflate blocks */
    zbuf[zpos++] = 0x78;
    zbuf[zpos++] = 0x01;
    while (pos < raw_len) {
        size_t chunk = raw_len - pos;
        int last = 0;
        if (chunk > 65535) chunk = 65535;
        else last = 1;
        zbuf[zpos++] = last ? 0x01 : 0x00;
        zbuf[zpos++] = (uint8_t)(chunk & 0xFFU);
        zbuf[zpos++] = (uint8_t)((chunk >> 8) & 0xFFU);
        zbuf[zpos++] = (uint8_t)((~chunk) & 0xFFU);
        zbuf[zpos++] = (uint8_t)(((~chunk) >> 8) & 0xFFU);
        memcpy(zbuf + zpos, raw + pos, chunk);
        zpos += chunk;
        pos += chunk;
    }
    ag_write_be32(zbuf + zpos, adler);
    zpos += 4;
    free(raw);

    fp = fopen(path, "wb");
    if (!fp) { free(zbuf); return 0; }
    fwrite(sig, 1, 8, fp);

    ag_write_be32(ihdr + 0, (uint32_t)w);
    ag_write_be32(ihdr + 4, (uint32_t)h);
    ihdr[8]  = 8; /* bit depth */
    ihdr[9]  = 6; /* RGBA */
    ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    write_png_chunk(fp, "IHDR", ihdr, 13);
    write_png_chunk(fp, "IDAT", zbuf, (uint32_t)zpos);
    write_png_chunk(fp, "IEND", NULL, 0);
    fclose(fp);
    free(zbuf);
    return 1;
}

/* ---- PPM (P6) ---- */

int ag_save_ppm(const uint32_t *argb, int w, int h, const char *path)
{
    FILE *fp;
    uint8_t *row;
    int y, x;
    if (!argb || w <= 0 || h <= 0 || !path) return 0;
    fp = fopen(path, "wb");
    if (!fp) return 0;
    fprintf(fp, "P6\n%d %d\n255\n", w, h);
    row = (uint8_t *)malloc((size_t)w * 3);
    if (!row) { fclose(fp); return 0; }
    for (y = 0; y < h; y++) {
        const uint32_t *src = argb + (size_t)y * (size_t)w;
        for (x = 0; x < w; x++) {
            row[x * 3 + 0] = (uint8_t)((src[x] >> 16) & 0xFFU);
            row[x * 3 + 1] = (uint8_t)((src[x] >> 8)  & 0xFFU);
            row[x * 3 + 2] = (uint8_t)(src[x] & 0xFFU);
        }
        fwrite(row, 1, (size_t)w * 3, fp);
    }
    free(row);
    fclose(fp);
    return 1;
}

int ag_load_ppm(const char *path, uint32_t **out_argb, int *out_w, int *out_h)
{
    FILE *fp;
    char magic[8];
    int w = 0, h = 0, maxv = 0, c, i;
    uint8_t *rgb;
    uint32_t *argb;
    if (!path || !out_argb || !out_w || !out_h) return 0;
    fp = fopen(path, "rb");
    if (!fp) return 0;
    if (fscanf(fp, "%7s", magic) != 1 || strcmp(magic, "P6") != 0) { fclose(fp); return 0; }
    while ((c = fgetc(fp)) != EOF) {
        if (c == '#') { while ((c = fgetc(fp)) != EOF && c != '\n') {} }
        else if (!isspace(c)) { ungetc(c, fp); break; }
    }
    if (fscanf(fp, "%d %d %d", &w, &h, &maxv) != 3 || w <= 0 || h <= 0 || w > AG_MAX_IMG_W || h > AG_MAX_IMG_H) {
        fclose(fp); return 0;
    }
    fgetc(fp);
    rgb = (uint8_t *)malloc((size_t)w * (size_t)h * 3);
    argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!rgb || !argb) { free(rgb); free(argb); fclose(fp); return 0; }
    if (fread(rgb, 1, (size_t)w * (size_t)h * 3, fp) != (size_t)w * (size_t)h * 3) {
        free(rgb); free(argb); fclose(fp); return 0;
    }
    fclose(fp);
    for (i = 0; i < w * h; i++) {
        argb[i] = 0xFF000000U | ((uint32_t)rgb[i * 3] << 16) | ((uint32_t)rgb[i * 3 + 1] << 8) | rgb[i * 3 + 2];
    }
    free(rgb);
    *out_argb = argb; *out_w = w; *out_h = h;
    return 1;
}

/* ---- BMP (24-bit & 32-bit) ---- */

int ag_save_bmp(const uint32_t *argb, int w, int h, const char *path)
{
    FILE *fp;
    uint8_t hdr[54];
    size_t row_stride = (size_t)((w * 3 + 3) & ~3);
    uint8_t *row;
    int y, x;
    if (!argb || w <= 0 || h <= 0 || !path) return 0;
    fp = fopen(path, "wb");
    if (!fp) return 0;
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    ag_write_le32(hdr + 2, (uint32_t)(54 + row_stride * (size_t)h));
    ag_write_le32(hdr + 10, 54);
    ag_write_le32(hdr + 14, 40);
    ag_write_le32(hdr + 18, (uint32_t)w);
    ag_write_le32(hdr + 22, (uint32_t)h);
    ag_write_le16(hdr + 26, 1);
    ag_write_le16(hdr + 28, 24);
    ag_write_le32(hdr + 34, (uint32_t)(row_stride * (size_t)h));
    fwrite(hdr, 1, 54, fp);

    row = (uint8_t *)calloc(1, row_stride);
    if (!row) { fclose(fp); return 0; }
    for (y = h - 1; y >= 0; y--) {
        const uint32_t *src = argb + (size_t)y * (size_t)w;
        for (x = 0; x < w; x++) {
            row[x * 3 + 0] = (uint8_t)(src[x] & 0xFFU);
            row[x * 3 + 1] = (uint8_t)((src[x] >> 8)  & 0xFFU);
            row[x * 3 + 2] = (uint8_t)((src[x] >> 16) & 0xFFU);
        }
        fwrite(row, 1, row_stride, fp);
    }
    free(row);
    fclose(fp);
    return 1;
}

int ag_load_bmp(const char *path, uint32_t **out_argb, int *out_w, int *out_h)
{
    FILE *fp;
    uint8_t hdr[54];
    int w, h, bpp, top_down = 0, y, x;
    uint32_t off;
    size_t stride;
    uint8_t *row;
    uint32_t *argb;

    if (!path || !out_argb || !out_w || !out_h) return 0;
    fp = fopen(path, "rb");
    if (!fp) return 0;
    if (fread(hdr, 1, 54, fp) != 54 || hdr[0] != 'B' || hdr[1] != 'M') { fclose(fp); return 0; }
    off = ag_read_le32(hdr + 10);
    w   = (int)ag_read_le32(hdr + 18);
    h   = (int)ag_read_le32(hdr + 22);
    bpp = (int)ag_read_le16(hdr + 28);
    if (h < 0) { h = -h; top_down = 1; }
    if (w <= 0 || h <= 0 || w > AG_MAX_IMG_W || h > AG_MAX_IMG_H || (bpp != 24 && bpp != 32)) {
        fclose(fp); return 0;
    }
    fseek(fp, (long)off, SEEK_SET);
    stride = (bpp == 24) ? (size_t)((w * 3 + 3) & ~3) : (size_t)w * 4;
    row = (uint8_t *)malloc(stride);
    argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!row || !argb) { free(row); free(argb); fclose(fp); return 0; }

    for (y = 0; y < h; y++) {
        int dy = top_down ? y : (h - 1 - y);
        if (fread(row, 1, stride, fp) != stride) break;
        for (x = 0; x < w; x++) {
            uint32_t b, g, r, a = 255;
            if (bpp == 24) {
                b = row[x * 3 + 0]; g = row[x * 3 + 1]; r = row[x * 3 + 2];
            } else {
                b = row[x * 4 + 0]; g = row[x * 4 + 1]; r = row[x * 4 + 2]; a = row[x * 4 + 3];
                if (a == 0) a = 255;
            }
            argb[(size_t)dy * (size_t)w + (size_t)x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    free(row);
    fclose(fp);
    *out_argb = argb; *out_w = w; *out_h = h;
    return 1;
}

/* ---- TGA (32-bit BGRA) ---- */

int ag_save_tga(const uint32_t *argb, int w, int h, const char *path)
{
    FILE *fp;
    uint8_t hdr[18];
    int y, x;
    if (!argb || w <= 0 || h <= 0 || !path) return 0;
    fp = fopen(path, "wb");
    if (!fp) return 0;
    memset(hdr, 0, sizeof(hdr));
    hdr[2] = 2; /* uncompressed true-color */
    ag_write_le16(hdr + 12, (uint16_t)w);
    ag_write_le16(hdr + 14, (uint16_t)h);
    hdr[16] = 32;
    hdr[17] = 0x28; /* top-left origin, 8-bit alpha */
    fwrite(hdr, 1, 18, fp);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            uint32_t px = argb[(size_t)y * (size_t)w + (size_t)x];
            uint8_t bgra[4] = {
                (uint8_t)(px & 0xFFU),
                (uint8_t)((px >> 8) & 0xFFU),
                (uint8_t)((px >> 16) & 0xFFU),
                (uint8_t)((px >> 24) & 0xFFU)
            };
            fwrite(bgra, 1, 4, fp);
        }
    }
    fclose(fp);
    return 1;
}

int ag_load_tga(const char *path, uint32_t **out_argb, int *out_w, int *out_h)
{
    FILE *fp;
    uint8_t hdr[18];
    int w, h, bpp, top, y, x;
    uint32_t *argb;
    if (!path || !out_argb || !out_w || !out_h) return 0;
    fp = fopen(path, "rb");
    if (!fp) return 0;
    if (fread(hdr, 1, 18, fp) != 18 || hdr[2] != 2) { fclose(fp); return 0; }
    w = (int)ag_read_le16(hdr + 12);
    h = (int)ag_read_le16(hdr + 14);
    bpp = hdr[16];
    top = (hdr[17] & 0x20) ? 1 : 0;
    if (w <= 0 || h <= 0 || w > AG_MAX_IMG_W || h > AG_MAX_IMG_H || (bpp != 24 && bpp != 32)) {
        fclose(fp); return 0;
    }
    if (hdr[0] > 0) fseek(fp, hdr[0], SEEK_CUR);
    argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!argb) { fclose(fp); return 0; }
    for (y = 0; y < h; y++) {
        int dy = top ? y : (h - 1 - y);
        for (x = 0; x < w; x++) {
            uint8_t p[4] = { 0, 0, 0, 255 };
            if (fread(p, 1, (size_t)(bpp / 8), fp) != (size_t)(bpp / 8)) break;
            argb[(size_t)dy * (size_t)w + (size_t)x] =
                ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
        }
    }
    fclose(fp);
    *out_argb = argb; *out_w = w; *out_h = h;
    return 1;
}

/* ---- AmiGimp Native Multi-Layer XCF Container (.xcf) ----
 * Uses GIMP XCF magic ("gimp xcf v011\0") + AmiGimp big-endian multi-layer stream
 * preserving Raster, Vector, Text, and Non-Destructive Filter metadata losslessly.
 */

static void write_u32_be(FILE *fp, uint32_t v)
{
    uint8_t b[4];
    ag_write_be32(b, v);
    fwrite(b, 1, 4, fp);
}

static int read_u32_be(FILE *fp, uint32_t *out)
{
    uint8_t b[4];
    if (fread(b, 1, 4, fp) != 4) return 0;
    *out = ag_read_be32(b);
    return 1;
}

int ag_save_xcf(const AgImage *img, const char *path)
{
    FILE *fp;
    int i;
    if (!img || !path) return 0;
    fp = fopen(path, "wb");
    if (!fp) return 0;

    /* 14-byte GIMP XCF v011 signature + 4-byte AmiGimp tag */
    fwrite("gimp xcf v011\0", 1, 14, fp);
    fwrite("AG32", 1, 4, fp);
    write_u32_be(fp, (uint32_t)img->w);
    write_u32_be(fp, (uint32_t)img->h);
    write_u32_be(fp, (uint32_t)img->layer_count);
    write_u32_be(fp, (uint32_t)img->active_layer);

    for (i = 0; i < img->layer_count; i++) {
        const AgLayer *ly = &img->layers[i];
        size_t n = (size_t)ly->w * (size_t)ly->h, k;
        fwrite(ly->name, 1, AG_MAX_NAME, fp);
        write_u32_be(fp, (uint32_t)ly->type);
        write_u32_be(fp, (uint32_t)ly->visible);
        write_u32_be(fp, (uint32_t)ly->rasterized);
        write_u32_be(fp, (uint32_t)ly->opacity);
        write_u32_be(fp, (uint32_t)ly->blend);
        write_u32_be(fp, (uint32_t)ly->offset_x);
        write_u32_be(fp, (uint32_t)ly->offset_y);
        write_u32_be(fp, (uint32_t)ly->w);
        write_u32_be(fp, (uint32_t)ly->h);
        write_u32_be(fp, (uint32_t)ly->nde_filter);
        write_u32_be(fp, (uint32_t)ly->nde_enabled);
        write_u32_be(fp, (uint32_t)ly->nde_strength);
        /* Vector & Text metadata */
        write_u32_be(fp, (uint32_t)ly->vec_shape);
        write_u32_be(fp, (uint32_t)ly->vec_x0);
        write_u32_be(fp, (uint32_t)ly->vec_y0);
        write_u32_be(fp, (uint32_t)ly->vec_x1);
        write_u32_be(fp, (uint32_t)ly->vec_y1);
        write_u32_be(fp, (uint32_t)ly->vec_stroke_w);
        write_u32_be(fp, ly->vec_stroke_col);
        write_u32_be(fp, ly->vec_fill_col);
        write_u32_be(fp, (uint32_t)ly->vec_has_fill);
        write_u32_be(fp, (uint32_t)ly->vec_has_stroke);
        fwrite(ly->text_str, 1, AG_MAX_TEXT, fp);
        write_u32_be(fp, (uint32_t)ly->text_x);
        write_u32_be(fp, (uint32_t)ly->text_y);
        write_u32_be(fp, (uint32_t)ly->text_scale);
        write_u32_be(fp, ly->text_color);
        /* Pixel payload in big-endian ARGB32 (bulk buffered to avoid per-pixel I/O stalls) */
        if (ly->pixels && n > 0) {
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
            if (fwrite(ly->pixels, sizeof(uint32_t), n, fp) != n) { fclose(fp); return 0; }
#else
            uint32_t tmp[1024];
            uint8_t *raw = (uint8_t *)tmp;
            for (k = 0; k < n; ) {
                size_t chunk = n - k;
                size_t j;
                if (chunk > 1024U) chunk = 1024U;
                for (j = 0; j < chunk; j++) ag_write_be32(raw + j * 4U, ly->pixels[k + j]);
                if (fwrite(raw, 4U, chunk, fp) != chunk) { fclose(fp); return 0; }
                k += chunk;
            }
#endif
        }
    }
    fclose(fp);
    return 1;
}

int ag_load_xcf(AgImage *img, const char *path)
{
    FILE *fp;
    char sig[18];
    uint32_t w, h, lcnt, act;
    int i;

    if (!img || !path) return 0;
    fp = fopen(path, "rb");
    if (!fp) return 0;
    if (fread(sig, 1, 18, fp) != 18 || memcmp(sig, "gimp xcf ", 9) != 0 || memcmp(sig + 14, "AG32", 4) != 0) {
        fclose(fp);
        return 0;
    }
    if (!read_u32_be(fp, &w) || !read_u32_be(fp, &h) ||
        !read_u32_be(fp, &lcnt) || !read_u32_be(fp, &act) ||
        w == 0 || h == 0 || w > AG_MAX_IMG_W || h > AG_MAX_IMG_H || lcnt == 0 || lcnt > AG_MAX_LAYERS) {
        fclose(fp);
        return 0;
    }
    if (!ag_img_create(img, (int)w, (int)h, 0)) { fclose(fp); return 0; }
    free(img->layers[0].pixels);
    img->layer_count = 0;

    for (i = 0; i < (int)lcnt; i++) {
        AgLayer *ly = &img->layers[i];
        uint32_t v = 0;
        size_t n, k;
        memset(ly, 0, sizeof(*ly));
        if (fread(ly->name, 1, AG_MAX_NAME, fp) != AG_MAX_NAME) break;
        ly->name[AG_MAX_NAME - 1] = '\0';
        read_u32_be(fp, &v); ly->type = (AgLayerType)v;
        read_u32_be(fp, &v); ly->visible = (int)v;
        read_u32_be(fp, &v); ly->rasterized = (int)v;
        read_u32_be(fp, &v); ly->opacity = (int)v;
        read_u32_be(fp, &v); ly->blend = (AgBlendMode)v;
        read_u32_be(fp, &v); ly->offset_x = (int)v;
        read_u32_be(fp, &v); ly->offset_y = (int)v;
        read_u32_be(fp, &v); ly->w = (int)v;
        read_u32_be(fp, &v); ly->h = (int)v;
        read_u32_be(fp, &v); ly->nde_filter = (AgNdeFilter)v;
        read_u32_be(fp, &v); ly->nde_enabled = (int)v;
        read_u32_be(fp, &v); ly->nde_strength = (int)v;
        read_u32_be(fp, &v); ly->vec_shape = (AgVecShape)v;
        read_u32_be(fp, &v); ly->vec_x0 = (int)v;
        read_u32_be(fp, &v); ly->vec_y0 = (int)v;
        read_u32_be(fp, &v); ly->vec_x1 = (int)v;
        read_u32_be(fp, &v); ly->vec_y1 = (int)v;
        read_u32_be(fp, &v); ly->vec_stroke_w = (int)v;
        read_u32_be(fp, &ly->vec_stroke_col);
        read_u32_be(fp, &ly->vec_fill_col);
        read_u32_be(fp, &v); ly->vec_has_fill = (int)v;
        read_u32_be(fp, &v); ly->vec_has_stroke = (int)v;
        if (fread(ly->text_str, 1, AG_MAX_TEXT, fp) != AG_MAX_TEXT) break;
        ly->text_str[AG_MAX_TEXT - 1] = '\0';
        read_u32_be(fp, &v); ly->text_x = (int)v;
        read_u32_be(fp, &v); ly->text_y = (int)v;
        read_u32_be(fp, &v); ly->text_scale = (int)v;
        read_u32_be(fp, &ly->text_color);

        if (ly->w <= 0 || ly->h <= 0 || ly->w > AG_MAX_IMG_W || ly->h > AG_MAX_IMG_H) break;
        n = (size_t)ly->w * (size_t)ly->h;
        ly->pixels = (uint32_t *)malloc(n * sizeof(uint32_t));
        if (!ly->pixels) break;
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
        if (fread(ly->pixels, sizeof(uint32_t), n, fp) != n) { free(ly->pixels); ly->pixels = NULL; break; }
#else
        {
            uint8_t raw[4096];
            size_t ok_rd = 1;
            for (k = 0; k < n; ) {
                size_t chunk = n - k;
                size_t j;
                if (chunk > 1024U) chunk = 1024U;
                if (fread(raw, 4U, chunk, fp) != chunk) { ok_rd = 0; break; }
                for (j = 0; j < chunk; j++) ly->pixels[k + j] = ag_read_be32(raw + j * 4U);
                k += chunk;
            }
            if (!ok_rd) { free(ly->pixels); ly->pixels = NULL; break; }
        }
#endif
        img->layer_count++;
    }
    fclose(fp);
    if (img->layer_count == 0) return 0;
    img->active_layer = ag_clamp((int)act, 0, img->layer_count - 1);
    ag_strlcpy(img->filename, path, sizeof(img->filename));
    img->modified = 0;
    ag_img_composite(img);
    return 1;
}

/* ---- Unified Loader & Exporter ---- */

static int has_ext_ci(const char *path, const char *ext)
{
    size_t pl = strlen(path), el = strlen(ext), i;
    if (pl < el) return 0;
    for (i = 0; i < el; i++) {
        if (tolower((unsigned char)path[pl - el + i]) != tolower((unsigned char)ext[i])) return 0;
    }
    return 1;
}

int ag_load_any_image(AgApp *app, const char *path)
{
    uint32_t *argb = NULL;
    int w = 0, h = 0, ok = 0;
    if (!app || !path) return 0;

    if (has_ext_ci(path, ".xcf") && ag_load_xcf(&app->img, path)) {
        ag_undo_clear(app);
        ag_undo_push(app, "Open XCF");
        return 1;
    }
    if (has_ext_ci(path, ".bmp")) ok = ag_load_bmp(path, &argb, &w, &h);
    else if (has_ext_ci(path, ".ppm")) ok = ag_load_ppm(path, &argb, &w, &h);
    else if (has_ext_ci(path, ".tga")) ok = ag_load_tga(path, &argb, &w, &h);
    else {
        /* Try IFF ILBM / PBM */
        FILE *fp = fopen(path, "rb");
        if (fp) {
            long sz;
            fseek(fp, 0, SEEK_END); sz = ftell(fp); fseek(fp, 0, SEEK_SET);
            if (sz > 12 && sz < 16 * 1024 * 1024) {
                uint8_t *buf = (uint8_t *)malloc((size_t)sz);
                if (buf && fread(buf, 1, (size_t)sz, fp) == (size_t)sz) {
                    ok = ag_ilbm_decode(buf, (size_t)sz, &argb, &w, &h);
                }
                free(buf);
            }
            fclose(fp);
        }
    }
    if (!ok && app->plat_dt_load_picture) {
        ok = app->plat_dt_load_picture(path, &argb, &w, &h);
    }
    if (!ok || !argb) return 0;

    if (!ag_img_create(&app->img, w, h, 0)) { free(argb); return 0; }
    memcpy(app->img.layers[0].pixels, argb, (size_t)w * (size_t)h * sizeof(uint32_t));
    free(argb);
    ag_strlcpy(app->img.filename, path, sizeof(app->img.filename));
    app->img.modified = 0;
    ag_img_composite(&app->img);
    ag_undo_clear(app);
    ag_undo_push(app, "Open Image");
    return 1;
}

int ag_export_image(AgApp *app, const char *path)
{
    if (!app || !path || !app->img.composite) return 0;
    if (has_ext_ci(path, ".xcf")) return ag_save_xcf(&app->img, path);
    if (has_ext_ci(path, ".png")) return ag_save_png(app->img.composite, app->img.w, app->img.h, path);
    if (has_ext_ci(path, ".bmp")) return ag_save_bmp(app->img.composite, app->img.w, app->img.h, path);
    if (has_ext_ci(path, ".tga")) return ag_save_tga(app->img.composite, app->img.w, app->img.h, path);
    if (has_ext_ci(path, ".ilbm") || has_ext_ci(path, ".iff") || has_ext_ci(path, ".lbm")) {
        uint8_t *buf = NULL;
        size_t len = 0;
        if (!ag_ilbm_encode_24(app->img.composite, app->img.w, app->img.h, &buf, &len)) return 0;
        {
            FILE *fp = fopen(path, "wb");
            if (!fp) { free(buf); return 0; }
            fwrite(buf, 1, len, fp);
            fclose(fp);
        }
        free(buf);
        return 1;
    }
    return ag_save_ppm(app->img.composite, app->img.w, app->img.h, path);
}
