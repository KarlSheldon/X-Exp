#include "ag.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Full DataTypes Import & Export for AmiGimp 3.2:
 *   - Built-in pure-C99 PNG decoder (8-bit Gray/RGB/Indexed/GA/RGBA + RFC 1951 stored/Huffman inflate)
 *   - Built-in IFF ILBM/PBM, BMP, TGA, PPM, XCF, IFF FTXT & Plain Text import
 *   - Native AmigaOS datatypes.library (GID_PICTURE & GID_TEXT) bridge
 *   - DataTypes Export: Composited Image, Selection Region, and IFF FTXT Text Layer export
 */

typedef struct {
    const uint8_t *src;
    size_t         len;
    size_t         pos;
    uint32_t       bitbuf;
    int            bitcnt;
} AgBitStream;

static uint32_t bs_read(AgBitStream *bs, int n)
{
    uint32_t v;
    while (bs->bitcnt < n) {
        if (bs->pos >= bs->len) return 0;
        bs->bitbuf |= (uint32_t)bs->src[bs->pos++] << bs->bitcnt;
        bs->bitcnt += 8;
    }
    v = bs->bitbuf & ((1U << n) - 1U);
    bs->bitbuf >>= n;
    bs->bitcnt -= n;
    return v;
}

typedef struct {
    uint16_t count[16];
    uint16_t sym[288];
} AgHuff;

static int huff_build(AgHuff *h, const uint8_t *lens, int n)
{
    uint16_t offs[16];
    int i, sum = 0;
    memset(h->count, 0, sizeof(h->count));
    for (i = 0; i < n; i++) if (lens[i] < 16) h->count[lens[i]]++;
    h->count[0] = 0;
    for (i = 1; i < 16; i++) { offs[i] = (uint16_t)sum; sum += h->count[i]; }
    for (i = 0; i < n; i++) {
        if (lens[i] > 0 && lens[i] < 16) h->sym[offs[lens[i]]++] = (uint16_t)i;
    }
    return 1;
}

static int huff_decode(AgBitStream *bs, const AgHuff *h)
{
    int code = 0, first = 0, index = 0, len;
    for (len = 1; len <= 15; len++) {
        int cnt = h->count[len];
        code |= (int)bs_read(bs, 1);
        if (code - cnt < first) return h->sym[index + (code - first)];
        index += cnt;
        first = (first + cnt) << 1;
        code <<= 1;
    }
    return -1;
}

static int zlib_inflate(const uint8_t *in, size_t in_len, uint8_t **out_buf, size_t *out_len)
{
    static const uint16_t len_base[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const uint8_t len_ext[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static const uint16_t dist_base[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
        1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static const uint8_t dist_ext[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    static const uint8_t cl_order[19] = {
        16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
    };
    AgBitStream bs;
    size_t cap = 65536, pos = 0;
    uint8_t *out;
    int bfinal = 0;

    if (!in || in_len < 6) return 0;
    /* Skip 2-byte zlib header */
    bs.src = in + 2; bs.len = in_len - 2; bs.pos = 0; bs.bitbuf = 0; bs.bitcnt = 0;
    out = (uint8_t *)malloc(cap);
    if (!out) return 0;

    while (!bfinal) {
        int btype;
        bfinal = (int)bs_read(&bs, 1);
        btype  = (int)bs_read(&bs, 2);
        if (btype == 0) {
            uint16_t slen;
            bs.bitbuf = 0; bs.bitcnt = 0;
            if (bs.pos + 4 > bs.len) { free(out); return 0; }
            slen = (uint16_t)(bs.src[bs.pos] | ((uint16_t)bs.src[bs.pos + 1] << 8));
            bs.pos += 4;
            if (bs.pos + slen > bs.len) { free(out); return 0; }
            if (pos + slen > cap) {
                while (cap < pos + slen) cap *= 2;
                out = (uint8_t *)realloc(out, cap);
                if (!out) return 0;
            }
            memcpy(out + pos, bs.src + bs.pos, slen);
            pos += slen; bs.pos += slen;
        } else if (btype == 1 || btype == 2) {
            AgHuff lit, dist;
            if (btype == 1) {
                uint8_t ll[288], dl[32];
                int i;
                for (i = 0; i <= 143; i++) ll[i] = 8;
                for (i = 144; i <= 255; i++) ll[i] = 9;
                for (i = 256; i <= 279; i++) ll[i] = 7;
                for (i = 280; i <= 287; i++) ll[i] = 8;
                for (i = 0; i < 32; i++) dl[i] = 5;
                huff_build(&lit, ll, 288);
                huff_build(&dist, dl, 32);
            } else {
                int hlit  = (int)bs_read(&bs, 5) + 257;
                int hdist = (int)bs_read(&bs, 5) + 1;
                int hclen = (int)bs_read(&bs, 4) + 4;
                uint8_t cl[19], lengths[320];
                AgHuff ch;
                int i = 0;
                memset(cl, 0, sizeof(cl));
                for (i = 0; i < hclen; i++) cl[cl_order[i]] = (uint8_t)bs_read(&bs, 3);
                huff_build(&ch, cl, 19);
                i = 0;
                while (i < hlit + hdist) {
                    int s = huff_decode(&bs, &ch);
                    if (s < 0) { free(out); return 0; }
                    if (s < 16) lengths[i++] = (uint8_t)s;
                    else {
                        int rep = 0;
                        uint8_t val = 0;
                        if (s == 16) { val = (i > 0) ? lengths[i - 1] : 0; rep = (int)bs_read(&bs, 2) + 3; }
                        else if (s == 17) { rep = (int)bs_read(&bs, 3) + 3; }
                        else { rep = (int)bs_read(&bs, 7) + 11; }
                        while (rep-- > 0 && i < hlit + hdist) lengths[i++] = val;
                    }
                }
                huff_build(&lit, lengths, hlit);
                huff_build(&dist, lengths + hlit, hdist);
            }
            for (;;) {
                int s = huff_decode(&bs, &lit);
                if (s < 0) { free(out); return 0; }
                if (s < 256) {
                    if (pos + 1 > cap) {
                        cap *= 2;
                        out = (uint8_t *)realloc(out, cap);
                        if (!out) return 0;
                    }
                    out[pos++] = (uint8_t)s;
                } else if (s == 256) {
                    break;
                } else {
                    int li = s - 257, dsym, mlen, mdist, k;
                    if (li < 0 || li >= 29) { free(out); return 0; }
                    mlen = (int)len_base[li] + (int)bs_read(&bs, len_ext[li]);
                    dsym = huff_decode(&bs, &dist);
                    if (dsym < 0 || dsym >= 30) { free(out); return 0; }
                    mdist = (int)dist_base[dsym] + (int)bs_read(&bs, dist_ext[dsym]);
                    if ((size_t)mdist > pos) { free(out); return 0; }
                    if (pos + (size_t)mlen > cap) {
                        while (cap < pos + (size_t)mlen) cap *= 2;
                        out = (uint8_t *)realloc(out, cap);
                        if (!out) return 0;
                    }
                    for (k = 0; k < mlen; k++) {
                        out[pos] = out[pos - (size_t)mdist];
                        pos++;
                    }
                }
            }
        } else {
            free(out);
            return 0;
        }
    }
    *out_buf = out;
    *out_len = pos;
    return 1;
}

static int paeth_pred(int a, int b, int c)
{
    int p = a + b - c;
    int pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    return (pb <= pc) ? b : c;
}

int ag_dt_decode_png(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h)
{
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    uint32_t w = 0, h = 0;
    int bitd = 0, ctype = 0, bpp = 0;
    const uint8_t *plte = NULL;
    size_t plte_len = 0, idat_len = 0, idat_cap = 0, pos = 8;
    uint8_t *idat = NULL, *raw = NULL, *recon = NULL;
    size_t raw_len = 0, stride;
    uint32_t *argb;
    uint32_t y, x;

    if (!data || len < 33 || memcmp(data, sig, 8) != 0) return 0;
    while (pos + 12 <= len) {
        uint32_t clen = ag_read_be32(data + pos);
        const uint8_t *ctag = data + pos + 4;
        const uint8_t *cd   = data + pos + 8;
        if (pos + 12 + clen > len) break;
        if (memcmp(ctag, "IHDR", 4) == 0 && clen >= 13) {
            w = ag_read_be32(cd); h = ag_read_be32(cd + 4);
            bitd = cd[8]; ctype = cd[9];
            if (cd[10] != 0 || cd[11] != 0 || cd[12] != 0) { free(idat); return 0; }
        } else if (memcmp(ctag, "PLTE", 4) == 0) {
            plte = cd; plte_len = clen;
        } else if (memcmp(ctag, "IDAT", 4) == 0) {
            if (idat_len + clen > idat_cap) {
                size_t nc = idat_cap ? idat_cap * 2 : 8192;
                while (nc < idat_len + clen) nc *= 2;
                idat = (uint8_t *)realloc(idat, nc);
                if (!idat) return 0;
                idat_cap = nc;
            }
            memcpy(idat + idat_len, cd, clen);
            idat_len += clen;
        } else if (memcmp(ctag, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + clen;
    }
    if (w == 0 || h == 0 || w > AG_MAX_IMG_W || h > AG_MAX_IMG_H || bitd != 8 || !idat) {
        free(idat); return 0;
    }
    if (ctype == 0 || ctype == 3) bpp = 1;
    else if (ctype == 2) bpp = 3;
    else if (ctype == 4) bpp = 2;
    else if (ctype == 6) bpp = 4;
    else { free(idat); return 0; }

    if (!zlib_inflate(idat, idat_len, &raw, &raw_len)) { free(idat); return 0; }
    free(idat);

    stride = (size_t)w * (size_t)bpp;
    if (raw_len < (stride + 1) * (size_t)h) { free(raw); return 0; }

    recon = (uint8_t *)calloc((size_t)h, stride);
    argb  = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!recon || !argb) { free(raw); free(recon); free(argb); return 0; }

    for (y = 0; y < h; y++) {
        uint8_t ftype = raw[(size_t)y * (stride + 1)];
        const uint8_t *srow = raw + (size_t)y * (stride + 1) + 1;
        uint8_t *drow = recon + (size_t)y * stride;
        const uint8_t *prow = (y > 0) ? (recon + (size_t)(y - 1) * stride) : NULL;
        size_t i;
        for (i = 0; i < stride; i++) {
            int a = (i >= (size_t)bpp) ? drow[i - (size_t)bpp] : 0;
            int b = prow ? prow[i] : 0;
            int c = (prow && i >= (size_t)bpp) ? prow[i - (size_t)bpp] : 0;
            int val = srow[i];
            if (ftype == 1) val += a;
            else if (ftype == 2) val += b;
            else if (ftype == 3) val += (a + b) / 2;
            else if (ftype == 4) val += paeth_pred(a, b, c);
            drow[i] = (uint8_t)(val & 0xFF);
        }
        for (x = 0; x < w; x++) {
            uint32_t r = 0, g = 0, b = 0, a = 255;
            if (ctype == 0) { r = g = b = drow[x]; }
            else if (ctype == 2) { r = drow[x * 3]; g = drow[x * 3 + 1]; b = drow[x * 3 + 2]; }
            else if (ctype == 3) {
                uint8_t idx = drow[x];
                if (plte && (size_t)(idx * 3 + 2) < plte_len) {
                    r = plte[idx * 3]; g = plte[idx * 3 + 1]; b = plte[idx * 3 + 2];
                }
            } else if (ctype == 4) { r = g = b = drow[x * 2]; a = drow[x * 2 + 1]; }
            else if (ctype == 6) {
                r = drow[x * 4]; g = drow[x * 4 + 1]; b = drow[x * 4 + 2]; a = drow[x * 4 + 3];
            }
            argb[(size_t)y * (size_t)w + (size_t)x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    free(raw); free(recon);
    *out_argb = argb; *out_w = (int)w; *out_h = (int)h;
    return 1;
}

int ag_dt_import_text(AgApp *app, const char *path)
{
    FILE *fp;
    long sz;
    char *txt = NULL;
    size_t tlen = 0;
    if (!app || !path) return 0;

    /* Try native AmigaOS GID_TEXT DataType first */
    if (app->plat_dt_load_text && app->plat_dt_load_text(path, &txt, &tlen) && txt && tlen > 0) {
        ag_layer_add_text(&app->img, "DataType Text", txt, 24, 48, 2, app->tool.fg_color);
        free(txt);
        app->dirty_composite = 1; app->dirty_render = 1;
        snprintf(app->status_msg, sizeof(app->status_msg), "Imported DataType Text: %.48s", path);
        return 1;
    }

    fp = fopen(path, "rb");
    if (!fp) return 0;
    fseek(fp, 0, SEEK_END); sz = ftell(fp); fseek(fp, 0, SEEK_SET);
    if (sz <= 0 || sz > 262144) { fclose(fp); return 0; }
    txt = (char *)malloc((size_t)sz + 1);
    if (!txt) { fclose(fp); return 0; }
    if (fread(txt, 1, (size_t)sz, fp) != (size_t)sz) { free(txt); fclose(fp); return 0; }
    txt[sz] = '\0';
    fclose(fp);

    /* Unwrap IFF FORM FTXT if present */
    if (sz >= 20 && memcmp(txt, "FORM", 4) == 0 && memcmp(txt + 8, "FTXT", 4) == 0) {
        size_t pos = 12, outp = 0;
        char *clean = (char *)malloc((size_t)sz + 1);
        if (clean) {
            while (pos + 8 <= (size_t)sz) {
                uint32_t clen = ag_read_be32((const uint8_t *)txt + pos + 4);
                if (pos + 8 + clen > (size_t)sz) break;
                if (memcmp(txt + pos, "CHRS", 4) == 0) {
                    memcpy(clean + outp, txt + pos + 8, clen);
                    outp += clen;
                }
                pos += 8 + clen + (clen & 1U);
            }
            clean[outp] = '\0';
            free(txt);
            txt = clean;
        }
    }

    ag_layer_add_text(&app->img, "Imported Text", txt, 24, 48, 2, app->tool.fg_color);
    free(txt);
    app->dirty_composite = 1; app->dirty_render = 1;
    snprintf(app->status_msg, sizeof(app->status_msg), "Imported Text Layer: %.48s", path);
    return 1;
}

int ag_dt_import_any(AgApp *app, const char *path)
{
    FILE *fp;
    uint8_t magic[16];
    size_t n;
    if (!app || !path) return 0;
    fp = fopen(path, "rb");
    if (!fp) return 0;
    n = fread(magic, 1, sizeof(magic), fp);
    fclose(fp);

    /* Check PNG signature directly */
    if (n >= 8 && magic[0] == 137 && magic[1] == 'P' && magic[2] == 'N' && magic[3] == 'G') {
        long sz;
        uint8_t *buf;
        uint32_t *argb = NULL;
        int w = 0, h = 0;
        fp = fopen(path, "rb");
        if (!fp) return 0;
        fseek(fp, 0, SEEK_END); sz = ftell(fp); fseek(fp, 0, SEEK_SET);
        if (sz <= 0 || sz > 16 * 1024 * 1024) { fclose(fp); return 0; }
        buf = (uint8_t *)malloc((size_t)sz);
        if (!buf) { fclose(fp); return 0; }
        if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) { free(buf); fclose(fp); return 0; }
        fclose(fp);
        if (ag_dt_decode_png(buf, (size_t)sz, &argb, &w, &h)) {
            free(buf);
            if (!ag_img_create(&app->img, w, h, 0)) { free(argb); return 0; }
            memcpy(app->img.layers[0].pixels, argb, (size_t)w * (size_t)h * sizeof(uint32_t));
            free(argb);
            ag_strlcpy(app->img.filename, path, sizeof(app->img.filename));
            app->img.modified = 0;
            ag_img_composite(&app->img);
            ag_undo_clear(app);
            ag_undo_push(app, "Import PNG");
            snprintf(app->status_msg, sizeof(app->status_msg), "Imported PNG (%dx%d): %.48s", w, h, path);
            return 1;
        }
        free(buf);
    }

    /* Check IFF FTXT text */
    if (n >= 12 && memcmp(magic, "FORM", 4) == 0 && memcmp(magic + 8, "FTXT", 4) == 0) {
        return ag_dt_import_text(app, path);
    }

    /* Standard image loaders + native datatypes.library GID_PICTURE fallback */
    if (ag_load_any_image(app, path)) return 1;

    /* Final fallback: try text DataType import */
    return ag_dt_import_text(app, path);
}

int ag_dt_export_selection(AgApp *app, const char *path)
{
    int x0 = 0, y0 = 0, x1, y1, cw, ch, y, x;
    uint32_t *buf;
    int ok = 0;
    if (!app || !path || !app->img.composite) return 0;
    ag_img_composite(&app->img);
    if (!app->img.sel.active) return ag_export_image(app, path);

    x0 = ag_clamp(app->img.sel.x0, 0, app->img.w - 1);
    y0 = ag_clamp(app->img.sel.y0, 0, app->img.h - 1);
    x1 = ag_clamp(app->img.sel.x1, 0, app->img.w - 1);
    y1 = ag_clamp(app->img.sel.y1, 0, app->img.h - 1);
    cw = x1 - x0 + 1; ch = y1 - y0 + 1;
    if (cw <= 0 || ch <= 0) return 0;

    buf = (uint32_t *)calloc((size_t)cw * (size_t)ch, sizeof(uint32_t));
    if (!buf) return 0;
    for (y = 0; y < ch; y++) {
        for (x = 0; x < cw; x++) {
            size_t sidx = (size_t)(y0 + y) * (size_t)app->img.w + (size_t)(x0 + x);
            if (app->img.sel.mask[sidx]) buf[(size_t)y * (size_t)cw + (size_t)x] = app->img.composite[sidx];
        }
    }

    if (strstr(path, ".png") || strstr(path, ".PNG")) ok = ag_save_png(buf, cw, ch, path);
    else if (strstr(path, ".bmp") || strstr(path, ".BMP")) ok = ag_save_bmp(buf, cw, ch, path);
    else if (strstr(path, ".tga") || strstr(path, ".TGA")) ok = ag_save_tga(buf, cw, ch, path);
    else if (strstr(path, ".ppm") || strstr(path, ".PPM")) ok = ag_save_ppm(buf, cw, ch, path);
    else {
        uint8_t *ilbm = NULL;
        size_t len = 0;
        if (ag_ilbm_encode_24(buf, cw, ch, &ilbm, &len)) {
            FILE *fp = fopen(path, "wb");
            if (fp) { fwrite(ilbm, 1, len, fp); fclose(fp); ok = 1; }
            free(ilbm);
        }
    }
    free(buf);
    return ok;
}

int ag_dt_export_ftxt(AgApp *app, const char *path)
{
    FILE *fp;
    const char *txt = "AmiGimp 3.2 Image";
    int i;
    size_t len, pad;
    uint8_t hdr[20];
    if (!app || !path) return 0;
    if (app->img.layer_count > 0 && app->img.layers[app->img.active_layer].type == AG_LAYER_TEXT) {
        txt = app->img.layers[app->img.active_layer].text_str;
    } else {
        for (i = app->img.layer_count - 1; i >= 0; i--) {
            if (app->img.layers[i].type == AG_LAYER_TEXT && app->img.layers[i].text_str[0]) {
                txt = app->img.layers[i].text_str;
                break;
            }
        }
    }
    len = strlen(txt);
    pad = len & 1U;
    fp = fopen(path, "wb");
    if (!fp) return 0;
    memcpy(hdr + 0, "FORM", 4);
    ag_write_be32(hdr + 4, (uint32_t)(12U + len + pad));
    memcpy(hdr + 8, "FTXT", 4);
    memcpy(hdr + 12, "CHRS", 4);
    ag_write_be32(hdr + 16, (uint32_t)len);
    fwrite(hdr, 1, 20, fp);
    if (len > 0) fwrite(txt, 1, len, fp);
    if (pad) fputc(0, fp);
    fclose(fp);
    return 1;
}
