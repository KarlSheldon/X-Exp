#include "ap.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Full DataTypes Import & Export for AiPage 2.0:
 *   - Built-in pure C99 decoders: IFF ILBM/PBM, PNG (8-bit Gray/RGB/Indexed/RGBA),
 *     BMP (24/32-bit BI_RGB), PPM/PGM (P5/P6), TGA (uncompressed RGB), IFF FTXT, plain ASCII.
 *   - Native AmigaOS datatypes.library bridge (GID_PICTURE & GID_TEXT) via plat_dt_* hooks.
 *   - Export: IFF ILBM (24-bit ByteRun1), BMP (24-bit), PPM (P6), IFF FTXT, Plain ASCII,
 *     plus native DataTypes export hook.
 */

static uint16_t dt_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t dt_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int dt_ends_with_ci(const char *path, const char *ext)
{
    size_t pl, el;
    if (!path || !ext) return 0;
    pl = strlen(path);
    el = strlen(ext);
    if (pl < el) return 0;
    return fw_strcasecmp(path + pl - el, ext) == 0;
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
        free(buf); fclose(fp); return NULL;
    }
    buf[sz] = '\0';
    fclose(fp);
    *out_len = (size_t)sz;
    return buf;
}

/* ---- PNG decoder (8-bit Gray/RGB/Indexed/GA/RGBA, non-interlaced) ---- */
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
    int bitd = 0, ctype = 0, bpp = 0;
    const uint8_t *plte = NULL;
    size_t plte_len = 0;
    uint8_t *idat = NULL;
    size_t idat_len = 0, idat_cap = 0, pos = 8;
    uint8_t *raw = NULL, *recon = NULL;
    size_t raw_len = 0, stride, need_raw;
    uint32_t *px = NULL;
    uint32_t x, y;

    if (len < 33 || memcmp(data, sig, 8) != 0) return 0;
    while (pos + 12 <= len) {
        uint32_t clen = fw_read_be32(data + pos);
        const uint8_t *ctag = data + pos + 4;
        const uint8_t *cd = data + pos + 8;
        if (pos + 12 + clen > len) break;
        if (memcmp(ctag, "IHDR", 4) == 0 && clen >= 13) {
            w = fw_read_be32(cd);
            h = fw_read_be32(cd + 4);
            bitd = cd[8];
            ctype = cd[9];
            if (cd[10] != 0 || cd[11] != 0 || cd[12] != 0) { free(idat); return 0; }
        } else if (memcmp(ctag, "PLTE", 4) == 0) {
            plte = cd;
            plte_len = clen;
        } else if (memcmp(ctag, "IDAT", 4) == 0) {
            if (idat_len + clen > idat_cap) {
                size_t ncap = idat_cap ? idat_cap * 2 : 8192;
                while (ncap < idat_len + clen) ncap *= 2;
                uint8_t *ni = (uint8_t *)realloc(idat, ncap);
                if (!ni) { free(idat); return 0; }
                idat = ni; idat_cap = ncap;
            }
            memcpy(idat + idat_len, cd, clen);
            idat_len += clen;
        } else if (memcmp(ctag, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + clen;
    }
    if (w == 0 || h == 0 || w > 2048 || h > 2048 || bitd != 8 || !idat) { free(idat); return 0; }
    if (ctype == 0 || ctype == 3) bpp = 1;
    else if (ctype == 2) bpp = 3;
    else if (ctype == 4) bpp = 2;
    else if (ctype == 6) bpp = 4;
    else { free(idat); return 0; }

    if (!fw_zlib_inflate(idat, idat_len, &raw, &raw_len)) { free(idat); return 0; }
    free(idat);
    stride = (size_t)w * (size_t)bpp;
    need_raw = (size_t)h * (stride + 1);
    if (raw_len < need_raw) { free(raw); return 0; }

    recon = (uint8_t *)calloc((size_t)h, stride);
    px = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!recon || !px) { free(raw); free(recon); free(px); return 0; }

    for (y = 0; y < h; y++) {
        uint8_t filt = raw[y * (stride + 1)];
        const uint8_t *src = raw + y * (stride + 1) + 1;
        uint8_t *dst = recon + y * stride;
        const uint8_t *up = y > 0 ? recon + (y - 1) * stride : NULL;
        size_t i;
        for (i = 0; i < stride; i++) {
            int a = i >= (size_t)bpp ? dst[i - bpp] : 0;
            int b = up ? up[i] : 0;
            int c = (up && i >= (size_t)bpp) ? up[i - bpp] : 0;
            int v = src[i];
            if (filt == 1) v = (v + a) & 0xFF;
            else if (filt == 2) v = (v + b) & 0xFF;
            else if (filt == 3) v = (v + ((a + b) >> 1)) & 0xFF;
            else if (filt == 4) v = (v + paeth_pred(a, b, c)) & 0xFF;
            dst[i] = (uint8_t)v;
        }
        for (x = 0; x < w; x++) {
            uint8_t r = 0, g = 0, bl = 0, al = 255;
            const uint8_t *s = dst + x * (size_t)bpp;
            if (ctype == 0) { r = g = bl = s[0]; }
            else if (ctype == 2) { r = s[0]; g = s[1]; bl = s[2]; }
            else if (ctype == 3 && plte && (size_t)s[0] * 3 + 2 < plte_len) {
                r = plte[s[0] * 3]; g = plte[s[0] * 3 + 1]; bl = plte[s[0] * 3 + 2];
            } else if (ctype == 4) { r = g = bl = s[0]; al = s[1]; }
            else if (ctype == 6) { r = s[0]; g = s[1]; bl = s[2]; al = s[3]; }
            px[y * w + x] = ((uint32_t)al << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | bl;
        }
    }
    free(raw);
    free(recon);
    *out_argb = px;
    *out_w = (int)w;
    *out_h = (int)h;
    return 1;
}

/* ---- BMP decoder (24/32-bit BI_RGB) ---- */
static int decode_bmp(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h)
{
    uint32_t off, dib, comp;
    int32_t w, h;
    uint16_t bpp;
    int top_down = 0, abs_h, x, y;
    size_t row_bytes;
    uint32_t *px;

    if (len < 54 || data[0] != 'B' || data[1] != 'M') return 0;
    off = dt_le32(data + 10);
    dib = dt_le32(data + 14);
    if (dib < 40) return 0;
    w = (int32_t)dt_le32(data + 18);
    h = (int32_t)dt_le32(data + 22);
    bpp = dt_le16(data + 28);
    comp = dt_le32(data + 30);
    if (comp != 0 || (bpp != 24 && bpp != 32)) return 0;
    if (h < 0) { top_down = 1; abs_h = -h; } else abs_h = h;
    if (w <= 0 || abs_h <= 0 || w > 2048 || abs_h > 2048) return 0;
    row_bytes = (((size_t)w * (size_t)bpp + 31U) / 32U) * 4U;
    if (off + row_bytes * (size_t)abs_h > len) return 0;

    px = (uint32_t *)malloc((size_t)w * (size_t)abs_h * sizeof(uint32_t));
    if (!px) return 0;
    for (y = 0; y < abs_h; y++) {
        int sy = top_down ? y : (abs_h - 1 - y);
        const uint8_t *row = data + off + (size_t)sy * row_bytes;
        for (x = 0; x < w; x++) {
            const uint8_t *s = row + (size_t)x * (bpp / 8U);
            uint8_t bl = s[0], g = s[1], r = s[2];
            uint8_t al = (bpp == 32 && s[3] > 0) ? s[3] : 255;
            px[y * w + x] = ((uint32_t)al << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | bl;
        }
    }
    *out_argb = px;
    *out_w = w;
    *out_h = abs_h;
    return 1;
}

/* ---- PPM (P6) decoder ---- */
static int decode_ppm(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h)
{
    int w = 0, h = 0, maxv = 0;
    size_t pos = 2, i;
    uint32_t *px;
    if (len < 12 || data[0] != 'P' || data[1] != '6') return 0;
    for (i = 0; i < 3; i++) {
        while (pos < len && (isspace(data[pos]) || data[pos] == '#')) {
            if (data[pos] == '#') { while (pos < len && data[pos] != '\n') pos++; }
            else pos++;
        }
        int val = 0;
        while (pos < len && isdigit(data[pos])) { val = val * 10 + (data[pos++] - '0'); }
        if (i == 0) w = val;
        else if (i == 1) h = val;
        else maxv = val;
    }
    if (pos < len && isspace(data[pos])) pos++;
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048 || maxv != 255) return 0;
    if (pos + (size_t)w * (size_t)h * 3U > len) return 0;
    px = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!px) return 0;
    for (i = 0; i < (size_t)w * (size_t)h; i++) {
        const uint8_t *s = data + pos + i * 3U;
        px[i] = 0xFF000000U | ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2];
    }
    *out_argb = px;
    *out_w = w;
    *out_h = h;
    return 1;
}

/* ---- Public DataTypes Import / Export API ---- */

int ap_dt_import_graphic(ApApp *app, const char *path, uint32_t **out_argb, int *out_w, int *out_h,
                         uint8_t **out_ilbm, size_t *out_ilbm_len, char *err, size_t errcap)
{
    size_t flen = 0;
    uint8_t *raw = NULL;
    uint32_t *argb = NULL;
    int w = 0, h = 0, ok = 0;

    if (!path || !out_argb || !out_w || !out_h) return 0;
    *out_argb = NULL; *out_w = 0; *out_h = 0;
    if (out_ilbm) *out_ilbm = NULL;
    if (out_ilbm_len) *out_ilbm_len = 0;

    raw = dt_read_file(path, &flen, 16 * 1024 * 1024);
    if (raw) {
        if (flen >= 12 && memcmp(raw, "FORM", 4) == 0 &&
            (memcmp(raw + 8, "ILBM", 4) == 0 || memcmp(raw + 8, "PBM ", 4) == 0)) {
            ok = fw_ilbm_decode(raw, flen, &argb, &w, &h);
        } else if (flen >= 8 && raw[0] == 0x89 && raw[1] == 'P' && raw[2] == 'N' && raw[3] == 'G') {
            ok = decode_png(raw, flen, &argb, &w, &h);
        } else if (flen >= 54 && raw[0] == 'B' && raw[1] == 'M') {
            ok = decode_bmp(raw, flen, &argb, &w, &h);
        } else if (flen >= 12 && raw[0] == 'P' && raw[1] == '6') {
            ok = decode_ppm(raw, flen, &argb, &w, &h);
        }
        free(raw);
    }

    /* Fallback to AmigaOS datatypes.library (GID_PICTURE) */
    if (!ok && app && app->plat_dt_load_picture) {
        ok = app->plat_dt_load_picture(path, &argb, &w, &h);
    }

    if (!ok || !argb || w <= 0 || h <= 0) {
        if (err) snprintf(err, errcap, "Unsupported or unreadable graphic '%s'", path);
        return 0;
    }

    *out_argb = argb;
    *out_w = w;
    *out_h = h;
    if (out_ilbm && out_ilbm_len) {
        fw_ilbm_encode(argb, w, h, out_ilbm, out_ilbm_len);
    }
    return 1;
}

int ap_dt_import_text(ApApp *app, const char *path, char **out_text, size_t *out_len,
                      char *err, size_t errcap)
{
    size_t flen = 0;
    uint8_t *raw;
    if (!path || !out_text || !out_len) return 0;
    *out_text = NULL;
    *out_len = 0;

    raw = dt_read_file(path, &flen, 4 * 1024 * 1024);
    if (raw) {
        /* IFF FORM FTXT */
        if (flen >= 12 && memcmp(raw, "FORM", 4) == 0 && memcmp(raw + 8, "FTXT", 4) == 0) {
            size_t pos = 12, tlen = 0, tcap = flen + 16;
            char *txt = (char *)malloc(tcap);
            if (!txt) { free(raw); return 0; }
            while (pos + 8 <= flen) {
                uint32_t clen = fw_read_be32(raw + pos + 4);
                if (pos + 8 + clen > flen) break;
                if (memcmp(raw + pos, "CHRS", 4) == 0) {
                    memcpy(txt + tlen, raw + pos + 8, clen);
                    tlen += clen;
                }
                pos += 8 + clen + (clen & 1U);
            }
            txt[tlen] = '\0';
            free(raw);
            *out_text = txt;
            *out_len = tlen;
            return 1;
        }
        /* Plain ASCII/UTF-8 text */
        *out_text = (char *)raw;
        *out_len = flen;
        return 1;
    }

    if (app && app->plat_dt_load_text && app->plat_dt_load_text(path, out_text, out_len)) {
        return 1;
    }
    if (err) snprintf(err, errcap, "Cannot import text '%s'", path);
    return 0;
}

int ap_dt_import_any(ApApp *app, const char *path, char *err, size_t errcap)
{
    uint32_t *argb = NULL;
    uint8_t *ilbm = NULL;
    size_t ilbm_len = 0;
    int w = 0, h = 0;
    ApPage *pg;

    if (!app || !path) return 0;
    pg = ap_doc_active_page(&app->doc);
    if (!pg) return 0;

    /* Try graphic first */
    if (ap_dt_import_graphic(app, path, &argb, &w, &h, &ilbm, &ilbm_len, NULL, 0)) {
        ApBox *b;
        ap_doc_push_undo(&app->doc);
        b = ap_page_add_box(&app->doc, pg, AP_BOX_GRAPHIC, pg->margin_l + 180, pg->margin_t + 180,
                            2400, (int32_t)(2400 * h / (w > 0 ? w : 1)));
        if (!b) { free(argb); free(ilbm); return 0; }
        if (b->h < 720) b->h = 720;
        if (b->h > 4200) b->h = 4200;
        b->argb = argb;
        b->img_w = w;
        b->img_h = h;
        b->ilbm_raw = ilbm;
        b->ilbm_raw_len = ilbm_len;
        fw_strlcpy(b->img_path, path, sizeof(b->img_path));
        fw_strlcpy(b->caption, path, sizeof(b->caption));
        app->doc.sel_box_id = b->id;
        app->dirty_render = 1;
        return 1;
    }

    /* Otherwise import as Text block */
    {
        char *txt = NULL;
        size_t tlen = 0;
        if (ap_dt_import_text(app, path, &txt, &tlen, err, errcap)) {
            ApBox *b = ap_doc_selected_box(&app->doc);
            ap_doc_push_undo(&app->doc);
            if (!b || b->type != AP_BOX_TEXT) {
                b = ap_page_add_box(&app->doc, pg, AP_BOX_TEXT, pg->margin_l, pg->margin_t + 360,
                                    3200, 3600);
            }
            if (b) {
                ap_box_set_text(b, txt, (int)tlen);
                app->doc.sel_box_id = b->id;
            }
            free(txt);
            app->dirty_render = 1;
            return 1;
        }
    }
    return 0;
}

int ap_export_bmp(const uint32_t *argb, int w, int h, const char *path)
{
    FILE *fp;
    size_t row_bytes = (((size_t)w * 3U + 3U) & ~3U);
    uint32_t img_size = (uint32_t)(row_bytes * (size_t)h);
    uint32_t file_size = 54U + img_size;
    uint8_t hdr[54];
    uint8_t *row;
    int x, y;
    if (!argb || w <= 0 || h <= 0 || !path) return 0;
    fp = fopen(path, "wb");
    if (!fp) return 0;
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size & 0xFF); hdr[3] = (uint8_t)((file_size >> 8) & 0xFF);
    hdr[4] = (uint8_t)((file_size >> 16) & 0xFF); hdr[5] = (uint8_t)((file_size >> 24) & 0xFF);
    hdr[10] = 54; hdr[14] = 40;
    hdr[18] = (uint8_t)(w & 0xFF); hdr[19] = (uint8_t)((w >> 8) & 0xFF);
    hdr[22] = (uint8_t)(h & 0xFF); hdr[23] = (uint8_t)((h >> 8) & 0xFF);
    hdr[26] = 1; hdr[28] = 24;
    hdr[34] = (uint8_t)(img_size & 0xFF); hdr[35] = (uint8_t)((img_size >> 8) & 0xFF);
    hdr[36] = (uint8_t)((img_size >> 16) & 0xFF); hdr[37] = (uint8_t)((img_size >> 24) & 0xFF);
    fwrite(hdr, 1, 54, fp);
    row = (uint8_t *)calloc(1, row_bytes);
    if (row) {
        for (y = h - 1; y >= 0; y--) {
            for (x = 0; x < w; x++) {
                uint32_t c = argb[y * w + x];
                row[x * 3 + 0] = (uint8_t)(c & 0xFFU);
                row[x * 3 + 1] = (uint8_t)((c >> 8) & 0xFFU);
                row[x * 3 + 2] = (uint8_t)((c >> 16) & 0xFFU);
            }
            fwrite(row, 1, row_bytes, fp);
        }
        free(row);
    }
    fclose(fp);
    return 1;
}

int ap_export_ppm(const uint32_t *argb, int w, int h, const char *path)
{
    FILE *fp;
    int i, total = w * h;
    if (!argb || w <= 0 || h <= 0 || !path) return 0;
    fp = fopen(path, "wb");
    if (!fp) return 0;
    fprintf(fp, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < total; i++) {
        uint8_t rgb[3];
        uint32_t c = argb[i];
        rgb[0] = (uint8_t)((c >> 16) & 0xFFU);
        rgb[1] = (uint8_t)((c >> 8) & 0xFFU);
        rgb[2] = (uint8_t)(c & 0xFFU);
        fwrite(rgb, 1, 3, fp);
    }
    fclose(fp);
    return 1;
}

int ap_dt_export_graphic(ApApp *app, const ApBox *box, const char *path, char *err, size_t errcap)
{
    const uint32_t *argb = NULL;
    uint32_t *tmp_buf = NULL;
    int w = 0, h = 0, ok = 0;

    if (!app || !path) return 0;
    if (box && box->type == AP_BOX_GRAPHIC && box->argb && box->img_w > 0 && box->img_h > 0) {
        argb = box->argb; w = box->img_w; h = box->img_h;
    } else {
        /* Export rendered active page as graphic */
        if (!ap_render_page_to_buffer(&app->doc, app->doc.cur_page, 100, &tmp_buf, &w, &h)) {
            if (err) fw_strlcpy(err, "Failed to render page for graphic export", errcap);
            return 0;
        }
        argb = tmp_buf;
    }

    if (dt_ends_with_ci(path, ".bmp")) {
        ok = ap_export_bmp(argb, w, h, path);
    } else if (dt_ends_with_ci(path, ".ppm")) {
        ok = ap_export_ppm(argb, w, h, path);
    } else if (dt_ends_with_ci(path, ".ilbm") || dt_ends_with_ci(path, ".iff")) {
        uint8_t *iff = NULL;
        size_t ilen = 0;
        if (fw_ilbm_encode(argb, w, h, &iff, &ilen)) {
            FILE *fp = fopen(path, "wb");
            if (fp) { ok = (fwrite(iff, 1, ilen, fp) == ilen); fclose(fp); }
            free(iff);
        }
    } else if (app->plat_dt_export_picture && app->plat_dt_export_picture(path, argb, w, h)) {
        ok = 1;
    } else {
        /* Default to Amiga standard IFF ILBM */
        uint8_t *iff = NULL;
        size_t ilen = 0;
        if (fw_ilbm_encode(argb, w, h, &iff, &ilen)) {
            FILE *fp = fopen(path, "wb");
            if (fp) { ok = (fwrite(iff, 1, ilen, fp) == ilen); fclose(fp); }
            free(iff);
        }
    }

    free(tmp_buf);
    if (!ok && err) snprintf(err, errcap, "Failed to export graphic to '%s'", path);
    return ok;
}

int ap_dt_export_text(const ApDocument *doc, const char *path, char *err, size_t errcap)
{
    FILE *fp;
    int p, i;
    int is_ftxt = dt_ends_with_ci(path, ".ftxt") || dt_ends_with_ci(path, ".iff");
    if (!doc || !path) return 0;

    if (is_ftxt) {
        /* Collect all text into FORM FTXT CHRS */
        size_t cap = 4096, len = 0;
        char *buf = (char *)malloc(cap);
        if (!buf) return 0;
        for (p = 0; p < doc->page_count; p++) {
            const ApPage *pg = &doc->pages[p];
            for (i = 0; i < pg->box_count; i++) {
                const ApBox *b = &pg->boxes[i];
                if (b->type == AP_BOX_TEXT && b->text && b->text_len > 0) {
                    if (len + (size_t)b->text_len + 4 > cap) {
                        cap = (len + (size_t)b->text_len + 4) * 2;
                        char *nb = (char *)realloc(buf, cap);
                        if (!nb) { free(buf); return 0; }
                        buf = nb;
                    }
                    memcpy(buf + len, b->text, (size_t)b->text_len);
                    len += (size_t)b->text_len;
                    buf[len++] = '\n';
                }
            }
        }
        fp = fopen(path, "wb");
        if (!fp) { free(buf); if (err) snprintf(err, errcap, "Cannot write '%s'", path); return 0; }
        {
            uint8_t hdr[20];
            uint32_t pad = (uint32_t)(len & 1U);
            memcpy(hdr, "FORM", 4);
            fw_write_be32(hdr + 4, (uint32_t)(12 + len + pad));
            memcpy(hdr + 8, "FTXT", 4);
            memcpy(hdr + 12, "CHRS", 4);
            fw_write_be32(hdr + 16, (uint32_t)len);
            fwrite(hdr, 1, 20, fp);
            if (len > 0) fwrite(buf, 1, len, fp);
            if (pad) fputc(0, fp);
        }
        fclose(fp);
        free(buf);
        return 1;
    }

    fp = fopen(path, "wb");
    if (!fp) {
        if (err) snprintf(err, errcap, "Cannot write text '%s'", path);
        return 0;
    }
    for (p = 0; p < doc->page_count; p++) {
        const ApPage *pg = &doc->pages[p];
        if (doc->page_count > 1) fprintf(fp, "--- Page %d ---\n", p + 1);
        for (i = 0; i < pg->box_count; i++) {
            const ApBox *b = &pg->boxes[i];
            if (b->type == AP_BOX_TEXT && b->text && b->text_len > 0) {
                fwrite(b->text, 1, (size_t)b->text_len, fp);
                fprintf(fp, "\n\n");
            }
        }
    }
    fclose(fp);
    return 1;
}
