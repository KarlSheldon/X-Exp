#define _GNU_SOURCE
#include "aw_media.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <zlib.h>
#include <webp/decode.h>
#include <webp/demux.h>
#include <amigaos68k/posix_bridge.h>

static inline uint16_t rd_le16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint16_t rd_be16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static inline uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline uint16_t rd_t16(const uint8_t *p, bool le) { return le ? rd_le16(p) : rd_be16(p); }
static inline uint32_t rd_t32(const uint8_t *p, bool le) { return le ? rd_le32(p) : rd_be32(p); }

static uint32_t *aw_fit_copy_argb(const uint32_t *src, int sw, int sh, int max_w, int max_h, int *ow, int *oh) {
    if (!src || sw <= 0 || sh <= 0) return NULL;
    int dw = sw, dh = sh;
    if (dw > max_w) { dh = (dh * max_w) / dw; dw = max_w; }
    if (dh > max_h) { dw = (dw * max_h) / dh; dh = max_h; }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    uint32_t *dst = (uint32_t *)malloc((size_t)dw * (size_t)dh * 4U);
    if (!dst) return NULL;
    if (dw == sw && dh == sh) {
        memcpy(dst, src, (size_t)dw * (size_t)dh * 4U);
    } else {
        uint32_t sx_step = (uint32_t)(((uint64_t)(uint32_t)sw << 16) / (uint32_t)dw);
        uint32_t sy_step = (uint32_t)(((uint64_t)(uint32_t)sh << 16) / (uint32_t)dh);
        uint32_t fy = 0;
        for (int y = 0; y < dh; y++, fy += sy_step) {
            int sy = (int)(fy >> 16);
            if (sy >= sh) sy = sh - 1;
            const uint32_t *sr = src + (size_t)sy * (size_t)sw;
            uint32_t *dr = dst + (size_t)y * (size_t)dw;
            uint32_t fx = 0;
            for (int x = 0; x < dw; x++, fx += sx_step) {
                int sx = (int)(fx >> 16);
                if (sx >= sw) sx = sw - 1;
                dr[x] = sr[sx];
            }
        }
    }
    *ow = dw;
    *oh = dh;
    return dst;
}

static void aw_fit_inplace_argb(uint32_t **pbuf, int *pw, int *ph, int max_w, int max_h) {
    if (!pbuf || !*pbuf) return;
    if (*pw <= max_w && *ph <= max_h) return;
    int nw = 0, nh = 0;
    uint32_t *nb = aw_fit_copy_argb(*pbuf, *pw, *ph, max_w, max_h, &nw, &nh);
    if (nb) {
        free(*pbuf);
        *pbuf = nb;
        *pw = nw;
        *ph = nh;
    }
}

/* ==================== 1. Gunzip for .svgz ==================== */
int aw_gunzip_bytes(const uint8_t *d, size_t len, uint8_t **out, size_t *out_len) {
    if (!d || len < 18 || d[0] != 0x1FU || d[1] != 0x8BU) return -1;
    size_t cap = len * 4U;
    if (cap < 4096U) cap = 4096U;
    if (cap > 4U * 1024U * 1024U) cap = 4U * 1024U * 1024U;
    uint8_t *buf = (uint8_t *)malloc(cap + 1U);
    if (!buf) return -1;
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    zs.next_in = (Bytef *)d;
    zs.avail_in = (uInt)len;
    if (inflateInit2(&zs, 15 + 16) != Z_OK) { free(buf); return -1; }
    int rc;
    do {
        if (zs.total_out >= cap) {
            if (cap >= 4U * 1024U * 1024U) { rc = Z_MEM_ERROR; break; }
            size_t ncap = cap * 2U;
            if (ncap > 4U * 1024U * 1024U) ncap = 4U * 1024U * 1024U;
            uint8_t *nb = (uint8_t *)realloc(buf, ncap + 1U);
            if (!nb) { rc = Z_MEM_ERROR; break; }
            buf = nb;
            cap = ncap;
        }
        zs.next_out = buf + zs.total_out;
        zs.avail_out = (uInt)(cap - zs.total_out);
        rc = inflate(&zs, Z_NO_FLUSH);
    } while (rc == Z_OK);
    size_t total = (size_t)zs.total_out;
    inflateEnd(&zs);
    if (rc != Z_STREAM_END && total == 0) { free(buf); return -1; }
    buf[total] = 0;
    *out = buf;
    *out_len = total;
    return 0;
}

/* ==================== 2. Fast 68k WebP (Static + Animated) ==================== */
int aw_dec_webp_fast(const uint8_t *d, size_t len, uint32_t **out, int *ow, int *oh) {
    if (!d || len < 12) return -1;
    WebPDecoderConfig cfg;
    if (!WebPInitDecoderConfig(&cfg)) return -1;
    if (WebPGetFeatures(d, len, &cfg.input) != VP8_STATUS_OK) return -1;
    int w = cfg.input.width, h = cfg.input.height;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return -1;
    int dw = w, dh = h;
    if (dw > AW_IMG_MAX_W) { dh = (dh * AW_IMG_MAX_W) / dw; dw = AW_IMG_MAX_W; }
    if (dh > AW_IMG_MAX_H) { dw = (dw * AW_IMG_MAX_H) / dh; dh = AW_IMG_MAX_H; }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;

    /* MC68060 speed path: skip loop filter & fancy upsampling, decode & scale directly into ARGB (native BE 0xAARRGGBB) */
    cfg.options.bypass_filtering = 1;
    cfg.options.no_fancy_upsampling = 1;
    cfg.options.use_threads = 0;
    if (dw != w || dh != h) {
        cfg.options.use_scaling = 1;
        cfg.options.scaled_width = dw;
        cfg.options.scaled_height = dh;
    }
    size_t sz = (size_t)dw * (size_t)dh * 4U;
    uint8_t *buf = (uint8_t *)malloc(sz);
    if (!buf) return -1;
    cfg.output.colorspace = MODE_ARGB;
    cfg.output.is_external_memory = 1;
    cfg.output.u.RGBA.rgba = buf;
    cfg.output.u.RGBA.stride = dw * 4;
    cfg.output.u.RGBA.size = sz;
    VP8StatusCode st = WebPDecode(d, len, &cfg);
    WebPFreeDecBuffer(&cfg.output);
    if (st != VP8_STATUS_OK) { free(buf); return -1; }
    *out = (uint32_t *)buf;
    *ow = dw;
    *oh = dh;
    return 0;
}

int aw_dec_webp_anim(const uint8_t *d, size_t len, aw_anim_frame_t **out_frames,
                     int *out_count, int *out_w, int *out_h) {
    if (!d || len < 20 || !out_frames || !out_count) return -1;
    WebPData wd;
    wd.bytes = d;
    wd.size = len;
    WebPAnimDecoderOptions opt;
    if (!WebPAnimDecoderOptionsInit(&opt)) goto fallback_anmf;
    opt.color_mode = MODE_ARGB;
    opt.use_threads = 0;
    WebPAnimDecoder *dec = WebPAnimDecoderNew(&wd, &opt);
    if (!dec) goto fallback_anmf;
    WebPAnimInfo info;
    if (!WebPAnimDecoderGetInfo(dec, &info) || info.canvas_width == 0 || info.canvas_height == 0 ||
        info.canvas_width > 2048 || info.canvas_height > 2048) {
        WebPAnimDecoderDelete(dec);
        goto fallback_anmf;
    }
    if (info.frame_count <= 1) {
        WebPAnimDecoderDelete(dec);
        goto fallback_anmf;
    }
    int maxf = (int)info.frame_count;
    if (maxf > AW_MAX_ANIM_FRAMES) maxf = AW_MAX_ANIM_FRAMES;
    aw_anim_frame_t *frames = (aw_anim_frame_t *)calloc((size_t)maxf, sizeof(aw_anim_frame_t));
    if (!frames) { WebPAnimDecoderDelete(dec); return -1; }
    int fc = 0, prev_ts = 0, dw = 0, dh = 0;
    while (WebPAnimDecoderHasMoreFrames(dec) && fc < maxf) {
        uint8_t *rgba = NULL;
        int ts = 0;
        if (!WebPAnimDecoderGetNext(dec, &rgba, &ts) || !rgba) break;
        int delay = ts - prev_ts;
        if (delay < 20) delay = 80;
        if (delay > 5000) delay = 5000;
        prev_ts = ts;
        int fw = 0, fh = 0;
        uint32_t *copy = aw_fit_copy_argb((const uint32_t *)rgba, (int)info.canvas_width,
                                          (int)info.canvas_height, AW_IMG_MAX_W, AW_IMG_MAX_H, &fw, &fh);
        if (!copy) break;
        frames[fc].argb = copy;
        frames[fc].delay_ms = (uint16_t)delay;
        frames[fc].w = (uint16_t)fw;
        frames[fc].h = (uint16_t)fh;
        dw = fw; dh = fh;
        fc++;
    }
    WebPAnimDecoderDelete(dec);
    if (fc > 0) {
        *out_frames = frames;
        *out_count = fc;
        if (out_w) *out_w = dw;
        if (out_h) *out_h = dh;
        return 0;
    }
    free(frames);
fallback_anmf:
    /* Native RIFF VP8X/ANIM/ANMF chunk fallback (decodes each VP8/VP8L frame via aw_dec_webp_fast) */
    if (len < 30 || memcmp(d, "RIFF", 4) != 0 || memcmp(d + 8, "WEBP", 4) != 0) return -1;
    int cw = 0, ch = 0;
    size_t pos = 12;
    aw_anim_frame_t *ff = (aw_anim_frame_t *)calloc(AW_MAX_ANIM_FRAMES, sizeof(aw_anim_frame_t));
    if (!ff) return -1;
    int ffc = 0, fdw = 0, fdh = 0;
    while (pos + 8 <= len && ffc < AW_MAX_ANIM_FRAMES) {
        uint32_t csz = rd_le32(d + pos + 4);
        size_t payload = pos + 8;
        if (payload + csz > len) break;
        if (memcmp(d + pos, "VP8X", 4) == 0 && csz >= 10) {
            cw = (int)(1U + (d[payload + 4] | ((uint32_t)d[payload + 5] << 8) | ((uint32_t)d[payload + 6] << 16)));
            ch = (int)(1U + (d[payload + 7] | ((uint32_t)d[payload + 8] << 8) | ((uint32_t)d[payload + 9] << 16)));
        } else if (memcmp(d + pos, "ANMF", 4) == 0 && csz >= 24) {
            int fx = (int)(d[payload] | ((uint32_t)d[payload + 1] << 8) | ((uint32_t)d[payload + 2] << 16)) * 2;
            int fy = (int)(d[payload + 3] | ((uint32_t)d[payload + 4] << 8) | ((uint32_t)d[payload + 5] << 16)) * 2;
            int fdur = (int)(d[payload + 12] | ((uint32_t)d[payload + 13] << 8) | ((uint32_t)d[payload + 14] << 16));
            if (fdur < 20) fdur = 80;
            if (fdur > 5000) fdur = 5000;
            size_t sp = payload + 16, send = payload + csz;
            uint32_t *fargb = NULL; int fiw = 0, fih = 0;
            while (sp + 8 <= send) {
                uint32_t ssz = rd_le32(d + sp + 4);
                size_t sdata = sp + 8;
                if (sdata + ssz > send) break;
                if (memcmp(d + sp, "VP8 ", 4) == 0 || memcmp(d + sp, "VP8L", 4) == 0) {
                    size_t pad = ssz & 1U;
                    size_t wtot = 12U + 8U + ssz + pad;
                    uint8_t *wbuf = (uint8_t *)malloc(wtot);
                    if (wbuf) {
                        uint32_t rsz = (uint32_t)(wtot - 8U);
                        memcpy(wbuf, "RIFF", 4);
                        wbuf[4] = (uint8_t)(rsz & 0xFF); wbuf[5] = (uint8_t)((rsz >> 8) & 0xFF);
                        wbuf[6] = (uint8_t)((rsz >> 16) & 0xFF); wbuf[7] = (uint8_t)((rsz >> 24) & 0xFF);
                        memcpy(wbuf + 8, "WEBP", 4);
                        memcpy(wbuf + 12, d + sp, 8U + ssz);
                        if (pad) wbuf[20U + ssz] = 0;
                        (void)aw_dec_webp_fast(wbuf, wtot, &fargb, &fiw, &fih);
                        free(wbuf);
                    }
                    break;
                }
                sp = sdata + ssz + (ssz & 1U);
            }
            if (fargb && fiw > 0 && fih > 0) {
                if (cw > 0 && ch > 0 && (fx != 0 || fy != 0 || fiw != cw || fih != ch) && cw <= 2048 && ch <= 2048) {
                    uint32_t *canvas = (uint32_t *)calloc((size_t)cw * (size_t)ch, 4U);
                    if (canvas) {
                        if (ffc > 0 && ff[ffc - 1].argb && ff[ffc - 1].w == cw && ff[ffc - 1].h == ch) {
                            memcpy(canvas, ff[ffc - 1].argb, (size_t)cw * (size_t)ch * 4U);
                        }
                        for (int y = 0; y < fih && fy + y < ch; y++) {
                            for (int x = 0; x < fiw && fx + x < cw; x++) {
                                uint32_t px = fargb[y * fiw + x];
                                if ((px >> 24) > 0) canvas[(fy + y) * cw + (fx + x)] = px;
                            }
                        }
                        free(fargb);
                        fargb = canvas; fiw = cw; fih = ch;
                    }
                }
                ff[ffc].argb = fargb;
                ff[ffc].delay_ms = (uint16_t)fdur;
                ff[ffc].w = (uint16_t)fiw;
                ff[ffc].h = (uint16_t)fih;
                fdw = fiw; fdh = fih;
                ffc++;
            }
        }
        pos = payload + csz + (csz & 1U);
    }
    if (ffc == 0) { free(ff); return -1; }
    *out_frames = ff;
    *out_count = ffc;
    if (out_w) *out_w = fdw;
    if (out_h) *out_h = fdh;
    return 0;
}

/* ==================== 3. Multi-Frame Animated GIF87a/89a LZW ==================== */
int aw_dec_gif_anim(const uint8_t *d, size_t len, aw_anim_frame_t **out_frames,
                    int *out_count, int *out_w, int *out_h) {
    if (!d || len < 14 || (memcmp(d, "GIF87a", 6) != 0 && memcmp(d, "GIF89a", 6) != 0)) return -1;
    int gw = (int)rd_le16(d + 6);
    int gh = (int)rd_le16(d + 8);
    uint8_t packed = d[10];
    if (gw <= 0 || gh <= 0 || gw > 2048 || gh > 2048) return -1;
    size_t pos = 13;
    uint32_t gct[256];
    memset(gct, 0, sizeof(gct));
    if (packed & 0x80U) {
        int n = 1 << ((packed & 7U) + 1);
        if (pos + (size_t)n * 3U > len) return -1;
        for (int i = 0; i < n; i++) {
            gct[i] = aw_argb(255, d[pos], d[pos + 1], d[pos + 2]);
            pos += 3;
        }
    }
    size_t npix = (size_t)gw * (size_t)gh;
    uint32_t *canvas = (uint32_t *)calloc(npix, 4U);
    uint32_t *prev_canvas = (uint32_t *)calloc(npix, 4U);
    int *prefix = (int *)malloc(4096U * sizeof(int));
    uint8_t *suffix = (uint8_t *)malloc(4096U);
    uint8_t *stack = (uint8_t *)malloc(4096U);
    aw_anim_frame_t *frames = (aw_anim_frame_t *)calloc(AW_MAX_ANIM_FRAMES, sizeof(aw_anim_frame_t));
    if (!canvas || !prev_canvas || !prefix || !suffix || !stack || !frames) {
        free(canvas); free(prev_canvas); free(prefix); free(suffix); free(stack); free(frames);
        return -1;
    }

    int fc = 0, trans_idx = -1, delay_ms = 100, disposal = 0;
    int last_w = gw, last_h = gh;
    while (pos < len && fc < AW_MAX_ANIM_FRAMES) {
        uint8_t blk = d[pos++];
        if (blk == 0x3BU) break;
        if (blk == 0x21U) {
            if (pos >= len) break;
            uint8_t lbl = d[pos++];
            if (lbl == 0xF9U && pos < len && d[pos] == 4 && pos + 5 <= len) {
                uint8_t gce_pk = d[pos + 1];
                disposal = (gce_pk >> 2) & 7;
                delay_ms = (int)rd_le16(d + pos + 2) * 10;
                if (delay_ms < 20) delay_ms = 80;
                trans_idx = (gce_pk & 1U) ? (int)d[pos + 4] : -1;
            }
            while (pos < len) {
                uint8_t sz = d[pos++];
                if (sz == 0) break;
                pos += sz;
            }
            continue;
        }
        if (blk != 0x2CU) continue;
        if (pos + 9 > len) break;
        int ix = (int)rd_le16(d + pos), iy = (int)rd_le16(d + pos + 2);
        int iw = (int)rd_le16(d + pos + 4), ih = (int)rd_le16(d + pos + 6);
        uint8_t ipk = d[pos + 8];
        pos += 9;
        uint32_t *ct = gct;
        uint32_t lct[256];
        if (ipk & 0x80U) {
            int n = 1 << ((ipk & 7U) + 1);
            if (pos + (size_t)n * 3U > len) break;
            for (int i = 0; i < n; i++) {
                lct[i] = aw_argb(255, d[pos], d[pos + 1], d[pos + 2]);
                pos += 3;
            }
            ct = lct;
        }
        if (pos >= len) break;
        int min_cs = d[pos++];
        if (min_cs < 2 || min_cs > 8) break;
        size_t blen = 0, bcap = len - pos + 4;
        uint8_t *bs = (uint8_t *)malloc(bcap);
        if (!bs) break;
        while (pos < len) {
            uint8_t sz = d[pos++];
            if (sz == 0) break;
            if (pos + sz > len) { sz = (uint8_t)(len - pos); }
            memcpy(bs + blen, d + pos, sz);
            blen += sz;
            pos += sz;
        }
        if (disposal == 3) memcpy(prev_canvas, canvas, npix * 4U);

        int clear = 1 << min_cs, eoi = clear + 1, next_code = eoi + 1;
        int cs = min_cs + 1, mask = (1 << cs) - 1;
        for (int i = 0; i < clear; i++) { prefix[i] = -1; suffix[i] = (uint8_t)i; }
        size_t bit_pos = 0, out_i = 0, max_out = (size_t)iw * (size_t)ih;
        int old_code = -1, first = 0;
        bool interlace = (ipk & 0x40U) != 0;
        static const int istart[4] = { 0, 4, 2, 1 };
        static const int istep[4]  = { 8, 8, 4, 2 };
        int ipass = 0, irow = 0, px = 0, py_raw = 0;
        while (out_i < max_out && (bit_pos >> 3) < blen) {
            size_t bi = bit_pos >> 3;
            uint32_t acc = bs[bi];
            if (bi + 1 < blen) acc |= (uint32_t)bs[bi + 1] << 8;
            if (bi + 2 < blen) acc |= (uint32_t)bs[bi + 2] << 16;
            int code = (int)((acc >> (bit_pos & 7U)) & (uint32_t)mask);
            bit_pos += (size_t)cs;
            if (code == clear) { cs = min_cs + 1; mask = (1 << cs) - 1; next_code = eoi + 1; old_code = -1; continue; }
            if (code == eoi) break;
            int in_code = code, sp = 0;
            if (code >= next_code) {
                if (old_code < 0) break;
                stack[sp++] = (uint8_t)first;
                code = old_code;
            }
            while (code >= clear && sp < 4095) { stack[sp++] = suffix[code]; code = prefix[code]; }
            if (code < 0 || code >= 256) break;
            first = suffix[code];
            stack[sp++] = (uint8_t)first;
            while (sp > 0 && out_i < max_out) {
                uint8_t ci = stack[--sp];
                int py = interlace ? (istart[ipass] + irow * istep[ipass]) : py_raw;
                int dx = ix + px, dy = iy + py;
                if ((unsigned)dx < (unsigned)gw && (unsigned)dy < (unsigned)gh) {
                    if (ci != trans_idx) canvas[(size_t)dy * (size_t)gw + (size_t)dx] = ct[ci];
                }
                if (++px >= iw) {
                    px = 0; py_raw++;
                    if (interlace) {
                        irow++;
                        while (ipass < 3 && istart[ipass] + irow * istep[ipass] >= ih) { ipass++; irow = 0; }
                    }
                }
                out_i++;
            }
            if (old_code >= 0 && next_code < 4096) {
                prefix[next_code] = old_code;
                suffix[next_code] = (uint8_t)first;
                next_code++;
                if (next_code > mask && cs < 12) { cs++; mask = (1 << cs) - 1; }
            }
            old_code = in_code;
        }
        free(bs);

        int fw = 0, fh = 0;
        uint32_t *copy = aw_fit_copy_argb(canvas, gw, gh, AW_IMG_MAX_W, AW_IMG_MAX_H, &fw, &fh);
        if (copy) {
            frames[fc].argb = copy;
            frames[fc].delay_ms = (uint16_t)delay_ms;
            frames[fc].w = (uint16_t)fw;
            frames[fc].h = (uint16_t)fh;
            last_w = fw; last_h = fh;
            fc++;
        }
        if (disposal == 2) {
            for (int ry = iy; ry < iy + ih && ry < gh; ry++) {
                if (ry < 0) continue;
                int rx0 = ix < 0 ? 0 : ix;
                int rx1 = ix + iw > gw ? gw : ix + iw;
                if (rx1 > rx0) memset(&canvas[(size_t)ry * (size_t)gw + (size_t)rx0], 0, (size_t)(rx1 - rx0) * 4U);
            }
        } else if (disposal == 3) {
            memcpy(canvas, prev_canvas, npix * 4U);
        }
        trans_idx = -1;
        delay_ms = 100;
        disposal = 0;
    }

    free(canvas); free(prev_canvas); free(prefix); free(suffix); free(stack);
    if (fc == 0) { free(frames); return -1; }
    *out_frames = frames;
    *out_count = fc;
    if (out_w) *out_w = last_w;
    if (out_h) *out_h = last_h;
    return 0;
}

/* ==================== 4. Multi-Strip TIFF (None / PackBits / Deflate) ==================== */
static uint32_t tiff_val(const uint8_t *e, bool le) {
    uint16_t tp = rd_t16(e + 2, le);
    if (tp == 3) return rd_t16(e + 8, le);
    if (tp == 1) return e[8];
    return rd_t32(e + 8, le);
}

int aw_dec_tiff(const uint8_t *d, size_t len, uint32_t **out, int *ow, int *oh) {
    if (!d || len < 8) return -1;
    bool le;
    if (d[0] == 'I' && d[1] == 'I') le = true;
    else if (d[0] == 'M' && d[1] == 'M') le = false;
    else return -1;
    if (rd_t16(d + 2, le) != 42) return -1;
    uint32_t ifd = rd_t32(d + 4, le);
    if ((size_t)ifd + 2U > len) return -1;
    uint16_t nent = rd_t16(d + ifd, le);
    uint32_t w = 0, h = 0, bps = 8, spp = 1, comp = 1, photo = 1;
    uint32_t n_strips = 0, off_ent = 0, off_val = 0, n_scnt = 0, cnt_ent = 0, cnt_val = 0;
    uint16_t off_tp = 4, cnt_tp = 4;
    uint32_t cmap_off = 0, cmap_cnt = 0;

    for (uint16_t i = 0; i < nent && (size_t)ifd + 2U + (size_t)(i + 1) * 12U <= len; i++) {
        const uint8_t *e = d + ifd + 2U + (size_t)i * 12U;
        uint16_t tag = rd_t16(e, le), tp = rd_t16(e + 2, le);
        uint32_t cnt = rd_t32(e + 4, le), val = tiff_val(e, le);
        switch (tag) {
            case 256: w = val; break;
            case 257: h = val; break;
            case 258: bps = (cnt == 1) ? val : ((size_t)rd_t32(e + 8, le) + 2U <= len ? rd_t16(d + rd_t32(e + 8, le), le) : 8); break;
            case 259: comp = val; break;
            case 262: photo = val; break;
            case 273: n_strips = cnt; off_tp = tp; off_val = val; off_ent = rd_t32(e + 8, le); break;
            case 277: spp = val; break;
            case 279: n_scnt = cnt; cnt_tp = tp; cnt_val = val; cnt_ent = rd_t32(e + 8, le); break;
            case 320: if (tp == 3) { cmap_off = rd_t32(e + 8, le); cmap_cnt = cnt; } break;
            default: break;
        }
    }
    if (w == 0 || h == 0 || w > 4096 || h > 4096 || n_strips == 0 || spp == 0) return -1;
    if (comp != 1 && comp != 32773 && comp != 8 && comp != 32946) return -1;
    size_t row_bytes = ((size_t)w * (size_t)spp * (size_t)bps + 7U) / 8U;
    size_t raw_sz = row_bytes * (size_t)h;
    if (raw_sz == 0 || raw_sz > 16U * 1024U * 1024U) return -1;
    uint8_t *raw = (uint8_t *)calloc(1, raw_sz);
    if (!raw) return -1;
    size_t dp = 0;
    for (uint32_t s = 0; s < n_strips && dp < raw_sz; s++) {
        uint32_t so = 0, sc = 0;
        if (n_strips == 1) so = off_val;
        else {
            size_t esz = (off_tp == 3) ? 2U : 4U;
            if ((size_t)off_ent + ((size_t)s + 1U) * esz > len) break;
            so = (esz == 2U) ? rd_t16(d + off_ent + s * 2U, le) : rd_t32(d + off_ent + s * 4U, le);
        }
        if ((size_t)so >= len) break;
        if (n_scnt == 0) sc = (uint32_t)(len - so);
        else if (n_scnt == 1 && n_strips == 1) sc = cnt_val;
        else if (s < n_scnt) {
            size_t esz = (cnt_tp == 3) ? 2U : 4U;
            if ((size_t)cnt_ent + ((size_t)s + 1U) * esz > len) sc = (uint32_t)(len - so);
            else sc = (esz == 2U) ? rd_t16(d + cnt_ent + s * 2U, le) : rd_t32(d + cnt_ent + s * 4U, le);
        } else sc = (uint32_t)(len - so);
        if ((size_t)so + (size_t)sc > len) sc = (uint32_t)(len - so);

        if (comp == 1) {
            size_t cp = (dp + sc <= raw_sz) ? sc : (raw_sz - dp);
            memcpy(raw + dp, d + so, cp);
            dp += cp;
        } else if (comp == 32773) {
            size_t sp = 0;
            while (sp < sc && dp < raw_sz) {
                int8_t n = (int8_t)d[so + sp++];
                if (n >= 0) {
                    size_t c = (size_t)n + 1U;
                    for (size_t k = 0; k < c && sp < sc && dp < raw_sz; k++) raw[dp++] = d[so + sp++];
                } else if (n > -128) {
                    size_t c = (size_t)(1 - n);
                    uint8_t v = (sp < sc) ? d[so + sp++] : 0;
                    for (size_t k = 0; k < c && dp < raw_sz; k++) raw[dp++] = v;
                }
            }
        } else { /* Deflate / zlib (comp == 8 or 32946) */
            uLongf dl = (uLongf)(raw_sz - dp);
            if (uncompress(raw + dp, &dl, d + so, sc) == Z_OK) dp += (size_t)dl;
        }
    }

    uint32_t pal[256];
    for (int i = 0; i < 256; i++) {
        uint8_t g = (photo == 0) ? (uint8_t)(255 - i) : (uint8_t)i;
        pal[i] = aw_argb(255, g, g, g);
    }
    if (photo == 3 && cmap_off && cmap_cnt >= 3 && (size_t)cmap_off + (size_t)cmap_cnt * 2U <= len) {
        uint32_t nc = cmap_cnt / 3U;
        if (nc > 256U) nc = 256U;
        for (uint32_t i = 0; i < nc; i++) {
            uint8_t r = (uint8_t)(rd_t16(d + cmap_off + i * 2U, le) >> 8);
            uint8_t g = (uint8_t)(rd_t16(d + cmap_off + (nc + i) * 2U, le) >> 8);
            uint8_t b = (uint8_t)(rd_t16(d + cmap_off + (2U * nc + i) * 2U, le) >> 8);
            pal[i] = aw_argb(255, r, g, b);
        }
    }

    uint32_t *argb = (uint32_t *)malloc((size_t)w * (size_t)h * 4U);
    if (!argb) { free(raw); return -1; }
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *r = raw + (size_t)y * row_bytes;
        uint32_t *dr = argb + (size_t)y * (size_t)w;
        for (uint32_t x = 0; x < w; x++) {
            if (photo == 2 && spp >= 3 && bps == 8) {
                size_t off = (size_t)x * spp;
                uint8_t a = (spp >= 4 && off + 3 < row_bytes) ? r[off + 3] : 255;
                dr[x] = (off + 2 < row_bytes) ? aw_argb(a, r[off], r[off + 1], r[off + 2]) : 0xFF000000U;
            } else if (photo == 2 && spp >= 3 && bps == 16) {
                size_t off = (size_t)x * spp * 2U;
                if (off + 5 < row_bytes) {
                    uint8_t rr = (uint8_t)(rd_t16(r + off, le) >> 8);
                    uint8_t gg = (uint8_t)(rd_t16(r + off + 2, le) >> 8);
                    uint8_t bb = (uint8_t)(rd_t16(r + off + 4, le) >> 8);
                    uint8_t aa = (spp >= 4 && off + 7 < row_bytes) ? (uint8_t)(rd_t16(r + off + 6, le) >> 8) : 255;
                    dr[x] = aw_argb(aa, rr, gg, bb);
                } else dr[x] = 0xFF000000U;
            } else if (bps == 16) {
                size_t off = (size_t)x * spp * 2U;
                uint8_t g = (off + 1 < row_bytes) ? (uint8_t)(rd_t16(r + off, le) >> 8) : 0;
                if (photo == 0) g = (uint8_t)(255 - g);
                dr[x] = aw_argb(255, g, g, g);
            } else if (bps == 8) {
                dr[x] = pal[x < row_bytes ? r[x] : 0];
            } else if (bps == 4) {
                uint8_t v = (uint8_t)((x & 1) ? (r[x >> 1] & 0x0FU) : (r[x >> 1] >> 4));
                dr[x] = (photo == 3) ? pal[v] : aw_argb(255, (uint8_t)(photo == 0 ? 255 - v * 17 : v * 17),
                                                        (uint8_t)(photo == 0 ? 255 - v * 17 : v * 17),
                                                        (uint8_t)(photo == 0 ? 255 - v * 17 : v * 17));
            } else if (bps == 1) {
                uint8_t bit = (uint8_t)((r[x >> 3] >> (7 - (x & 7))) & 1U);
                uint8_t c = (photo == 0) ? (bit ? 0 : 255) : (bit ? 255 : 0);
                dr[x] = aw_argb(255, c, c, c);
            } else {
                dr[x] = 0xFF000000U;
            }
        }
    }
    free(raw);
    int iw = (int)w, ih = (int)h;
    aw_fit_inplace_argb(&argb, &iw, &ih, AW_IMG_MAX_W, AW_IMG_MAX_H);
    *out = argb;
    *ow = iw;
    *oh = ih;
    return 0;
}

/* ==================== 5. Full ICO Decoder (PNG + BMP/DIB + AND Mask) ==================== */
int aw_dec_ico(const uint8_t *d, size_t len, uint32_t **out, int *ow, int *oh) {
    if (!d || len < 22 || rd_le16(d) != 0 || rd_le16(d + 2) != 1) return -1;
    uint16_t cnt = rd_le16(d + 4);
    if (cnt == 0 || 6U + (size_t)cnt * 16U > len) return -1;
    int best = -1;
    uint32_t best_score = 0;
    for (uint16_t i = 0; i < cnt; i++) {
        const uint8_t *e = d + 6U + (size_t)i * 16U;
        uint32_t ew = e[0] ? e[0] : 256U;
        uint32_t eh = e[1] ? e[1] : 256U;
        uint32_t bpp = rd_le16(e + 6);
        uint32_t sz = rd_le32(e + 8), off = rd_le32(e + 12);
        if ((size_t)off + (size_t)sz <= len && sz >= 16U) {
            uint32_t score = ew * eh * 4U + (bpp ? bpp : 8U);
            if (score > best_score) { best_score = score; best = (int)i; }
        }
    }
    if (best < 0) return -1;
    const uint8_t *e = d + 6U + (size_t)best * 16U;
    uint32_t sz = rd_le32(e + 8), off = rd_le32(e + 12);
    const uint8_t *p = d + off;
    if (sz >= 8 && memcmp(p, "\x89PNG\r\n\x1a\n", 8) == 0) {
        return aw_decode_image_bytes(p, sz, "icon.png", out, ow, oh);
    }
    if (sz < 40) return -1;
    uint32_t hdr_sz = rd_le32(p);
    int w = (int)rd_le32(p + 4);
    int hh = (int)rd_le32(p + 8);
    int h = (hh > 0) ? (hh / 2) : (-hh / 2);
    bool top_down = (hh < 0);
    uint16_t bpp = rd_le16(p + 14);
    if (w <= 0 || h <= 0 || w > 512 || h > 512 || hdr_sz < 40 || hdr_sz > sz) return -1;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32) return -1;
    uint32_t ncolors = (bpp <= 8) ? (1U << bpp) : 0U;
    uint32_t clr_used = rd_le32(p + 32);
    if (bpp <= 8 && clr_used > 0 && clr_used <= 256) ncolors = clr_used;
    size_t pal_off = hdr_sz;
    size_t xor_off = pal_off + (size_t)ncolors * 4U;
    size_t xor_stride = (((size_t)w * bpp + 31U) / 32U) * 4U;
    size_t and_off = xor_off + xor_stride * (size_t)h;
    size_t and_stride = (((size_t)w + 31U) / 32U) * 4U;
    if (xor_off + xor_stride * (size_t)h > sz) return -1;
    bool has_and = (and_off + and_stride * (size_t)h <= sz);

    uint32_t pal[256];
    memset(pal, 0, sizeof(pal));
    for (uint32_t i = 0; i < ncolors && i < 256U; i++) {
        const uint8_t *pe = p + pal_off + i * 4U;
        pal[i] = aw_argb(255, pe[2], pe[1], pe[0]);
    }
    uint32_t *argb = (uint32_t *)calloc((size_t)w * (size_t)h, 4U);
    if (!argb) return -1;
    bool any_alpha = false;
    if (bpp == 32) {
        for (int y = 0; y < h; y++) {
            const uint8_t *sr = p + xor_off + (size_t)(top_down ? y : (h - 1 - y)) * xor_stride;
            for (int x = 0; x < w; x++) if (sr[x * 4 + 3] != 0) { any_alpha = true; break; }
            if (any_alpha) break;
        }
    }
    for (int y = 0; y < h; y++) {
        int sy = top_down ? y : (h - 1 - y);
        const uint8_t *sr = p + xor_off + (size_t)sy * xor_stride;
        const uint8_t *mr = has_and ? (p + and_off + (size_t)sy * and_stride) : NULL;
        uint32_t *dr = argb + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) {
            bool masked = mr ? (((mr[x >> 3] >> (7 - (x & 7))) & 1U) != 0U) : false;
            if (bpp == 32) {
                uint8_t a = any_alpha ? sr[x * 4 + 3] : (masked ? 0 : 255);
                dr[x] = aw_argb(a, sr[x * 4 + 2], sr[x * 4 + 1], sr[x * 4]);
            } else if (bpp == 24) {
                dr[x] = masked ? 0U : aw_argb(255, sr[x * 3 + 2], sr[x * 3 + 1], sr[x * 3]);
            } else if (bpp == 8) {
                dr[x] = masked ? 0U : pal[sr[x]];
            } else if (bpp == 4) {
                uint8_t v = (uint8_t)((x & 1) ? (sr[x >> 1] & 0x0FU) : (sr[x >> 1] >> 4));
                dr[x] = masked ? 0U : pal[v];
            } else {
                uint8_t v = (uint8_t)((sr[x >> 3] >> (7 - (x & 7))) & 1U);
                dr[x] = masked ? 0U : pal[v];
            }
        }
    }
    aw_fit_inplace_argb(&argb, &w, &h, AW_IMG_MAX_W, AW_IMG_MAX_H);
    *out = argb;
    *ow = w;
    *oh = h;
    return 0;
}

/* ==================== 6. Kickstart DataTypes v47.4 Bridge (SYS_AMIGA_LVO op 50..52) ==================== */
int aw_dt_decode_picture_mem(const char *hint, const uint8_t *data, size_t len,
                             uint32_t **out_argb, int *out_w, int *out_h) {
    if (!data || len == 0 || len > 4U * 1024U * 1024U || !out_argb) return -1;
    size_t cap = 640U * 480U * 4U;
    uint32_t *pix = (uint32_t *)malloc(cap);
    if (!pix) return -1;
    amiga_dt_mem_req_t req;
    memset(&req, 0, sizeof(req));
    snprintf(req.hint, sizeof(req.hint), "%s", hint ? hint : "image.dat");
    req.in_ptr = (uint32_t)(uintptr_t)data;
    req.in_len = (uint32_t)len;
    req.pix_buf = (uint32_t)(uintptr_t)pix;
    req.pix_cap = (uint32_t)cap;
    req.max_frames = 1U;
    long rc = syscall(SYS_AMIGA_LVO, AMIGA_LVO_DT_DECODE_MEM, (long)&req, 0L, 0L);
    if (rc != 0 || req.out_frames_copied == 0 || req.out_w == 0 || req.out_h == 0) {
        free(pix);
        return -1;
    }
    int w = (int)req.out_w, h = (int)req.out_h;
    size_t need = (size_t)w * (size_t)h * 4U;
    uint32_t *tight = (uint32_t *)realloc(pix, need);
    *out_argb = tight ? tight : pix;
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return 0;
}

int aw_dt_decode_media_mem(const char *hint, const uint8_t *data, size_t len, aw_media_slot_t *slot) {
    if (!data || len == 0 || len > 4U * 1024U * 1024U || !slot) return -1;
    size_t pix_cap = (size_t)AW_MAX_ANIM_FRAMES * 160U * 120U * 4U;
    size_t pcm_cap = 256U * 1024U;
    uint32_t *pix = (slot->kind == AW_MEDIA_VIDEO) ? (uint32_t *)malloc(pix_cap) : NULL;
    int16_t *pcm = (int16_t *)malloc(pcm_cap);
    if (!pcm) { free(pix); return -1; }
    amiga_dt_mem_req_t req;
    memset(&req, 0, sizeof(req));
    snprintf(req.hint, sizeof(req.hint), "%s", hint ? hint : "media.bin");
    req.in_ptr = (uint32_t)(uintptr_t)data;
    req.in_len = (uint32_t)len;
    if (pix) { req.pix_buf = (uint32_t)(uintptr_t)pix; req.pix_cap = (uint32_t)pix_cap; req.max_frames = AW_MAX_ANIM_FRAMES; }
    req.pcm_buf = (uint32_t)(uintptr_t)pcm;
    req.pcm_cap = (uint32_t)pcm_cap;
    long rc = syscall(SYS_AMIGA_LVO, AMIGA_LVO_DT_DECODE_MEM, (long)&req, 0L, 0L);
    if (rc != 0) { free(pix); free(pcm); return -1; }

    snprintf(slot->dt_name, sizeof(slot->dt_name), "%s", req.out_base);
    if (req.out_vcodec[0]) snprintf(slot->vcodec, sizeof(slot->vcodec), "%s", req.out_vcodec);
    if (req.out_acodec[0]) snprintf(slot->acodec, sizeof(slot->acodec), "%s", req.out_acodec);
    if (req.out_title[0]) snprintf(slot->title, sizeof(slot->title), "%s", req.out_title);
    if (req.out_artist[0]) snprintf(slot->artist, sizeof(slot->artist), "%s", req.out_artist);
    slot->orig_w = (int)req.out_orig_w;
    slot->orig_h = (int)req.out_orig_h;
    slot->fps = req.out_fps ? (int)req.out_fps : 10;
    slot->duration_ms = req.out_duration_ms ? req.out_duration_ms : 1000U;
    slot->pcm_rate = req.out_pcm_rate ? req.out_pcm_rate : 22050U;
    slot->pcm_ch = (uint8_t)(req.out_pcm_ch == 2U ? 2U : 1U);

    if (req.out_pcm_bytes_copied >= 2U) {
        int16_t *tp = (int16_t *)realloc(pcm, req.out_pcm_bytes_copied);
        slot->pcm16 = tp ? tp : pcm;
        slot->pcm16_frames = req.out_pcm_bytes_copied / ((uint32_t)slot->pcm_ch * 2U);
    } else {
        free(pcm);
    }

    if (pix && req.out_frames_copied > 0 && req.out_w > 0 && req.out_h > 0) {
        int nf = (int)req.out_frames_copied;
        int fw = (int)req.out_w, fh = (int)req.out_h;
        size_t fbytes = (size_t)fw * (size_t)fh * 4U;
        uint16_t dms = (uint16_t)(slot->fps > 0 ? (1000 / slot->fps) : 100);
        if (dms < 20) dms = 20;
        slot->frames = (aw_anim_frame_t *)calloc((size_t)nf, sizeof(aw_anim_frame_t));
        if (slot->frames) {
            for (int i = 0; i < nf; i++) {
                if ((size_t)(i + 1) * fbytes > pix_cap) break;
                uint32_t *fb = (uint32_t *)malloc(fbytes);
                if (!fb) break;
                memcpy(fb, (const uint8_t *)pix + (size_t)i * fbytes, fbytes);
                slot->frames[slot->frame_count].argb = fb;
                slot->frames[slot->frame_count].delay_ms = dms;
                slot->frames[slot->frame_count].w = (uint16_t)fw;
                slot->frames[slot->frame_count].h = (uint16_t)fh;
                slot->frame_count++;
            }
        }
    }
    free(pix);
    return 0;
}

/* ==================== 7. 68k WebM EBML Demuxer + VP8 Keyframe Decoder (via libwebpdecoder) ==================== */
static uint64_t aw_ebml_vint(const uint8_t *d, size_t len, size_t *pos, bool keep_marker) {
    if (*pos >= len) return 0;
    uint8_t first = d[(*pos)++];
    if (first == 0) return 0;
    int width = 1;
    uint8_t mask = 0x80U;
    while (width <= 8 && !(first & mask)) { mask >>= 1; width++; }
    if (width > 8) return 0;
    uint64_t v = keep_marker ? (uint64_t)first : (uint64_t)(first & (mask - 1U));
    for (int i = 1; i < width && *pos < len; i++) v = (v << 8) | (uint64_t)d[(*pos)++];
    return v;
}

/* Wrap a raw RFC 6386 VP8 intra keyframe in a 20-byte RIFF WEBP VP8 header and decode via libwebpdecoder */
static uint32_t *aw_decode_vp8_keyframe(const uint8_t *vp8, size_t vp8_len, int *ow, int *oh) {
    if (!vp8 || vp8_len < 16) return NULL;
    if ((vp8[0] & 1U) != 0U) return NULL; /* inter frame */
    if (vp8[3] != 0x9DU || vp8[4] != 0x01U || vp8[5] != 0x2AU) return NULL;
    size_t pad = vp8_len & 1U;
    size_t total = 20U + vp8_len + pad;
    uint8_t *wrap = (uint8_t *)malloc(total);
    if (!wrap) return NULL;
    uint32_t riff_sz = (uint32_t)(total - 8U);
    uint32_t chunk_sz = (uint32_t)vp8_len;
    memcpy(wrap, "RIFF", 4);
    wrap[4] = (uint8_t)(riff_sz & 0xFF); wrap[5] = (uint8_t)((riff_sz >> 8) & 0xFF);
    wrap[6] = (uint8_t)((riff_sz >> 16) & 0xFF); wrap[7] = (uint8_t)((riff_sz >> 24) & 0xFF);
    memcpy(wrap + 8, "WEBPVP8 ", 8);
    wrap[16] = (uint8_t)(chunk_sz & 0xFF); wrap[17] = (uint8_t)((chunk_sz >> 8) & 0xFF);
    wrap[18] = (uint8_t)((chunk_sz >> 16) & 0xFF); wrap[19] = (uint8_t)((chunk_sz >> 24) & 0xFF);
    memcpy(wrap + 20, vp8, vp8_len);
    if (pad) wrap[20 + vp8_len] = 0;

    uint32_t *argb = NULL;
    int iw = 0, ih = 0;
    int rc = aw_dec_webp_fast(wrap, total, &argb, &iw, &ih);
    free(wrap);
    if (rc != 0 || !argb) return NULL;
    aw_fit_inplace_argb(&argb, &iw, &ih, 320, 240);
    *ow = iw; *oh = ih;
    return argb;
}

int aw_webm_decode_mem(const uint8_t *d, size_t len, aw_media_slot_t *slot) {
    if (!d || len < 16 || !slot) return -1;
    if (!(d[0] == 0x1AU && d[1] == 0x45U && d[2] == 0xDFU && d[3] == 0xA3U)) return -1;
    snprintf(slot->dt_name, sizeof(slot->dt_name), "webm");
    snprintf(slot->vcodec, sizeof(slot->vcodec), "VP8/VP9");
    snprintf(slot->acodec, sizeof(slot->acodec), "Opus");
    if (memmem(d, len, "V_VP9", 5)) snprintf(slot->vcodec, sizeof(slot->vcodec), "VP9");
    else if (memmem(d, len, "V_VP8", 5)) snprintf(slot->vcodec, sizeof(slot->vcodec), "VP8");
    else if (memmem(d, len, "V_AV1", 5)) snprintf(slot->vcodec, sizeof(slot->vcodec), "AV1");
    if (memmem(d, len, "A_VORBIS", 8)) snprintf(slot->acodec, sizeof(slot->acodec), "Vorbis");
    else if (memmem(d, len, "A_OPUS", 6)) snprintf(slot->acodec, sizeof(slot->acodec), "Opus");

    slot->frames = (aw_anim_frame_t *)calloc(AW_MAX_ANIM_FRAMES, sizeof(aw_anim_frame_t));
    uint64_t tc_scale = 1000000ULL, cluster_tc = 0, max_tc = 0;
    int video_blocks = 0;
    int max_w = 320, max_h = 180;
    size_t pos = 0;
    while (pos < len) {
        uint64_t eid = aw_ebml_vint(d, len, &pos, true);
        uint64_t esz = aw_ebml_vint(d, len, &pos, false);
        if (eid == 0 || pos > len) break;
        if (eid == 0x18538067ULL || eid == 0x1F43B675ULL || eid == 0x1654AE6BULL ||
            eid == 0x1549A966ULL || eid == 0xAEULL || eid == 0xE0ULL || eid == 0xA0ULL) {
            continue;
        }
        if (esz > len - pos) break;
        if (eid == 0xB0ULL && (esz == 1 || esz == 2)) {
            int v = (esz == 2) ? (int)rd_be16(d + pos) : d[pos];
            if (v >= 16 && v <= 4096) max_w = v;
        } else if (eid == 0xBAULL && (esz == 1 || esz == 2)) {
            int v = (esz == 2) ? (int)rd_be16(d + pos) : d[pos];
            if (v >= 16 && v <= 4096) max_h = v;
        } else if (eid == 0x2AD7B1ULL && esz >= 1 && esz <= 8) {
            uint64_t v = 0;
            for (size_t i = 0; i < (size_t)esz; i++) v = (v << 8) | d[pos + i];
            if (v > 0) tc_scale = v;
        } else if (eid == 0xE7ULL && esz >= 1 && esz <= 8) {
            uint64_t v = 0;
            for (size_t i = 0; i < (size_t)esz; i++) v = (v << 8) | d[pos + i];
            cluster_tc = v;
            if (v > max_tc) max_tc = v;
        } else if ((eid == 0xA3ULL || eid == 0xA1ULL) && esz > 8 && slot->frames) {
            size_t bp = pos, bend = pos + (size_t)esz;
            (void)aw_ebml_vint(d, bend, &bp, false); /* track number */
            if (bp + 3 <= bend) {
                int16_t rel_tc = (int16_t)rd_be16(d + bp);
                bp += 3; /* timecode(2) + flags(1) */
                uint64_t ftc = (uint64_t)((int64_t)cluster_tc + (int64_t)rel_tc);
                if (ftc > max_tc) max_tc = ftc;
                if (bp + 10 <= bend && (d[bp] & 1U) == 0U &&
                    d[bp + 3] == 0x9DU && d[bp + 4] == 0x01U && d[bp + 5] == 0x2AU) {
                    video_blocks++;
                    if (slot->frame_count < AW_MAX_ANIM_FRAMES) {
                        int fw = 0, fh = 0;
                        uint32_t *argb = aw_decode_vp8_keyframe(d + bp, bend - bp, &fw, &fh);
                        if (argb) {
                            slot->frames[slot->frame_count].argb = argb;
                            slot->frames[slot->frame_count].w = (uint16_t)fw;
                            slot->frames[slot->frame_count].h = (uint16_t)fh;
                            slot->frames[slot->frame_count].delay_ms = 250;
                            slot->frame_count++;
                            max_w = fw; max_h = fh;
                        }
                    }
                }
            }
        }
        pos += (size_t)esz;
    }
    slot->orig_w = max_w;
    slot->orig_h = max_h;
    slot->duration_ms = max_tc ? (uint32_t)((max_tc * tc_scale) / 1000000ULL) : (uint32_t)(video_blocks ? video_blocks * 100 : 1000);
    if (slot->duration_ms < 200U) slot->duration_ms = 1000U;
    slot->fps = (slot->frame_count > 1 && slot->duration_ms > 0)
                ? (int)(((uint64_t)slot->frame_count * 1000ULL) / slot->duration_ms) : 10;
    if (slot->fps < 1) slot->fps = 1;
    if (slot->fps > 60) slot->fps = 60;
    if (slot->frame_count > 1) {
        uint16_t dms = (uint16_t)(slot->duration_ms / (uint32_t)slot->frame_count);
        if (dms < 40) dms = 40;
        for (int i = 0; i < slot->frame_count; i++) slot->frames[i].delay_ms = dms;
    }
    if (slot->frame_count == 0 && slot->frames) { free(slot->frames); slot->frames = NULL; }
    return 0;
}

/* ==================== 8. Unified Media Loader, Audio Output & Timers ==================== */
int aw_media_load_bytes(const char *url_hint, const uint8_t *data, size_t len, aw_media_slot_t *slot) {
    if (!data || len < 4 || !slot) return -1;
    if (len >= 16 && data[0] == 0x1AU && data[1] == 0x45U && data[2] == 0xDFU && data[3] == 0xA3U) {
        return aw_webm_decode_mem(data, len, slot);
    }
    /* All other formats (MP3, FLAC, OGG/Opus/Vorbis/Ogg-FLAC, WAV, 8SVX, MP4/H.264, AVI, MPG) via DataTypes v47.4 */
    return aw_dt_decode_media_mem(url_hint, data, len, slot);
}

void aw_media_slot_free(aw_media_slot_t *slot) {
    if (!slot) return;
    if (slot->frames) {
        for (int i = 0; i < slot->frame_count; i++) free(slot->frames[i].argb);
        free(slot->frames);
    }
    free(slot->pcm16);
    memset(slot, 0, sizeof(*slot));
    slot->poster_idx = -1;
}

void aw_tab_clear_media(aw_tab_t *tab) {
    if (!tab) return;
    for (int i = 0; i < tab->media_count && i < AW_MAX_MEDIA; i++) {
        aw_media_slot_free(&tab->media[i]);
    }
    tab->media_count = 0;
}

void aw_media_play_pcm_async(const aw_media_slot_t *slot) {
    if (!slot || slot->muted || !slot->pcm16 || slot->pcm16_frames == 0) return;
    uint32_t ch = (slot->pcm_ch == 2U) ? 2U : 1U;
    uint32_t bytes = slot->pcm16_frames * ch * 2U;
    if (bytes > 512U * 1024U) bytes = (512U * 1024U) & ~(ch * 2U - 1U);
    (void)syscall(SYS_AMIGA_LVO, AMIGA_LVO_AUD_PLAY,
                  (long)slot->pcm16, (long)bytes,
                  (long)(slot->pcm_rate ? slot->pcm_rate : 22050U), (long)ch);
}

void aw_media_stop_audio(void) {
    (void)syscall(SYS_AMIGA_LVO, AMIGA_LVO_AUD_STOP, 0L, 0L, 0L, 0L);
}

bool aw_media_tick(aw_app_t *app, uint32_t now_ms) {
    if (!app) return false;
    aw_tab_t *tab = &app->tabs[app->active_tab];
    bool dirty = false;
    for (int i = 0; i < tab->media_count && i < AW_MAX_MEDIA; i++) {
        aw_media_slot_t *ms = &tab->media[i];
        if (!ms->used || !ms->playing) continue;
        if (ms->last_tick_ms == 0) { ms->last_tick_ms = now_ms; continue; }
        uint32_t dt = now_ms - ms->last_tick_ms;
        if (dt < 80U) continue;
        ms->last_tick_ms = now_ms;
        ms->pos_ms += dt;
        if (ms->duration_ms > 0 && ms->pos_ms >= ms->duration_ms) {
            if (ms->loop) {
                ms->pos_ms %= ms->duration_ms;
                if (ms->pcm16) aw_media_play_pcm_async(ms);
            } else {
                ms->pos_ms = ms->duration_ms;
                ms->playing = false;
            }
        }
        if (ms->frame_count > 1 && ms->frames) {
            int nf = ms->duration_ms > 0
                     ? (int)(((uint64_t)ms->pos_ms * (uint64_t)ms->frame_count) / ms->duration_ms)
                     : (ms->frame_cur + 1);
            if (nf >= ms->frame_count) nf = ms->loop ? (nf % ms->frame_count) : (ms->frame_count - 1);
            if (nf != ms->frame_cur) ms->frame_cur = nf;
        }
        dirty = true;
    }
    return dirty;
}

bool aw_anim_tick(aw_app_t *app, uint32_t now_ms) {
    if (!app) return false;
    bool dirty = false;
    for (int i = 0; i < AW_IMG_CACHE_SLOTS; i++) {
        aw_img_entry_t *im = &app->img_cache[i];
        if (!im->key || im->anim_count <= 1 || !im->anim_frames) continue;
        if (im->anim_next_ms == 0) {
            im->anim_next_ms = now_ms + (uint32_t)(im->anim_frames[im->anim_cur].delay_ms ? im->anim_frames[im->anim_cur].delay_ms : 100);
            continue;
        }
        if ((int32_t)(now_ms - im->anim_next_ms) >= 0) {
            im->anim_cur = (im->anim_cur + 1) % im->anim_count;
            im->argb = im->anim_frames[im->anim_cur].argb;
            im->w = (int)im->anim_frames[im->anim_cur].w;
            im->h = (int)im->anim_frames[im->anim_cur].h;
            uint32_t dms = im->anim_frames[im->anim_cur].delay_ms;
            if (dms < 20U) dms = 80U;
            im->anim_next_ms = now_ms + dms;
            dirty = true;
        }
    }
    return dirty;
}
