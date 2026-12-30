#include "ag.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Full Amiga IFF Clipboard support (units 0..9):
 *   - Copies/cuts active layer, selection region, or composited image as 24-bit ByteRun1 IFF FORM ILBM
 *   - Copies Text Layers as IFF FORM FTXT (CHRS)
 *   - Pastes external Amiga clipboard ILBM graphics, DataTypes DTST_CLIPBOARD pictures,
 *     or FTXT text (creating a GIMP 3.2 Text Layer)
 *   - Supports Paste as New Layer, Paste into Active Layer, Clear Clipboard, and Clipboard Info
 */

static uint32_t fnv1a(const uint8_t *d, size_t n)
{
    uint32_t h = 2166136261U;
    size_t i;
    for (i = 0; i < n; i++) { h ^= d[i]; h *= 16777619U; }
    return h;
}

static int build_ftxt(const char *txt, int len, uint8_t **out, size_t *out_len)
{
    size_t pad = (size_t)len & 1U;
    size_t total = 20U + (size_t)len + pad;
    uint8_t *buf = (uint8_t *)malloc(total);
    if (!buf) return 0;
    memcpy(buf, "FORM", 4);
    ag_write_be32(buf + 4, (uint32_t)(12U + (size_t)len + pad));
    memcpy(buf + 8, "FTXT", 4);
    memcpy(buf + 12, "CHRS", 4);
    ag_write_be32(buf + 16, (uint32_t)len);
    if (len > 0) memcpy(buf + 20, txt, (size_t)len);
    if (pad) buf[20 + len] = 0;
    *out = buf;
    *out_len = total;
    return 1;
}

static int parse_ftxt(const uint8_t *data, size_t len, char **out_txt)
{
    size_t pos = 12, tlen = 0;
    char *buf;
    if (!data || len < 12 || memcmp(data, "FORM", 4) != 0 || memcmp(data + 8, "FTXT", 4) != 0) return 0;
    buf = (char *)malloc(len + 1);
    if (!buf) return 0;
    while (pos + 8 <= len) {
        uint32_t clen = ag_read_be32(data + pos + 4);
        if (pos + 8 + clen > len) break;
        if (memcmp(data + pos, "CHRS", 4) == 0) {
            memcpy(buf + tlen, data + pos + 8, clen);
            tlen += clen;
        }
        pos += 8 + clen + (clen & 1U);
    }
    buf[tlen] = '\0';
    *out_txt = buf;
    return 1;
}

void ag_clip_free(AgClipState *clip)
{
    if (!clip) return;
    free(clip->pixels); clip->pixels = NULL;
    free(clip->text);   clip->text = NULL;
    clip->w = clip->h = 0;
    clip->os_hash = 0;
}

int ag_clip_copy(AgApp *app, int copy_visible)
{
    AgLayer *ly;
    int x0 = 0, y0 = 0, x1, y1, cw, ch, y, x;
    const uint32_t *src_buf;
    uint32_t *buf;

    if (!app || app->img.layer_count <= 0) return 0;
    ly = &app->img.layers[app->img.active_layer];

    /* If copying a Text Layer without copy_visible, also publish IFF FORM FTXT */
    if (!copy_visible && ly->type == AG_LAYER_TEXT && ly->text_str[0]) {
        free(app->clip.text);
        app->clip.text = (char *)malloc(strlen(ly->text_str) + 1);
        if (app->clip.text) strcpy(app->clip.text, ly->text_str);
        if (app->plat_clip_write) {
            uint8_t *iff = NULL;
            size_t ilen = 0;
            if (build_ftxt(ly->text_str, (int)strlen(ly->text_str), &iff, &ilen)) {
                app->plat_clip_write(app->opts.clip_unit, iff, ilen);
                app->clip.os_hash = fnv1a(iff, ilen);
                free(iff);
            }
        }
        snprintf(app->status_msg, sizeof(app->status_msg),
                 "Copied Text Layer (IFF FTXT) to Clipboard Unit %d", app->opts.clip_unit);
        app->dirty_render = 1;
        return 1;
    }

    if (copy_visible) {
        ag_img_composite(&app->img);
        src_buf = app->img.composite;
    } else {
        src_buf = ly->pixels;
    }
    if (!src_buf) return 0;

    x1 = app->img.w - 1;
    y1 = app->img.h - 1;
    if (app->img.sel.active) {
        x0 = ag_clamp(app->img.sel.x0, 0, app->img.w - 1);
        y0 = ag_clamp(app->img.sel.y0, 0, app->img.h - 1);
        x1 = ag_clamp(app->img.sel.x1, 0, app->img.w - 1);
        y1 = ag_clamp(app->img.sel.y1, 0, app->img.h - 1);
    }
    cw = x1 - x0 + 1;
    ch = y1 - y0 + 1;
    if (cw <= 0 || ch <= 0) return 0;

    buf = (uint32_t *)calloc((size_t)cw * (size_t)ch, sizeof(uint32_t));
    if (!buf) return 0;

    for (y = 0; y < ch; y++) {
        for (x = 0; x < cw; x++) {
            size_t sidx = (size_t)(y0 + y) * (size_t)app->img.w + (size_t)(x0 + x);
            if (!app->img.sel.active || app->img.sel.mask[sidx]) {
                buf[(size_t)y * (size_t)cw + (size_t)x] = src_buf[sidx];
            }
        }
    }

    free(app->clip.pixels);
    app->clip.pixels = buf;
    app->clip.w = cw;
    app->clip.h = ch;

    if (app->plat_clip_write) {
        uint8_t *ilbm = NULL;
        size_t ilen = 0;
        if (ag_ilbm_encode_24(buf, cw, ch, &ilbm, &ilen)) {
            app->plat_clip_write(app->opts.clip_unit, ilbm, ilen);
            app->clip.os_hash = fnv1a(ilbm, ilen);
            free(ilbm);
        }
    }

    snprintf(app->status_msg, sizeof(app->status_msg),
             "Copied %dx%d %s to IFF Clipboard Unit %d",
             cw, ch, copy_visible ? "Visible" : "Layer", app->opts.clip_unit);
    app->dirty_render = 1;
    return 1;
}

int ag_clip_cut(AgApp *app)
{
    if (!app) return 0;
    if (!ag_clip_copy(app, 0)) return 0;
    ag_exec_cmd(app, AG_CMD_CLEAR);
    snprintf(app->status_msg, sizeof(app->status_msg),
             "Cut to IFF Clipboard Unit %d", app->opts.clip_unit);
    app->dirty_render = 1;
    return 1;
}

static int paste_pixels(AgApp *app, const uint32_t *argb, int pw, int ph, int into_active)
{
    AgLayer *ly;
    int y, x, cw, ch;
    if (!app || !argb || pw <= 0 || ph <= 0) return 0;

    if (into_active && app->img.layer_count > 0 &&
        (app->img.layers[app->img.active_layer].type == AG_LAYER_RASTER ||
         app->img.layers[app->img.active_layer].rasterized)) {
        ly = &app->img.layers[app->img.active_layer];
        ag_undo_push(app, "Paste Into Layer");
    } else {
        int idx = ag_layer_add_raster(&app->img, "Pasted Layer", 0x00000000U);
        if (idx < 0) return 0;
        ly = &app->img.layers[idx];
        ag_undo_push(app, "Paste Layer");
    }

    cw = pw < ly->w ? pw : ly->w;
    ch = ph < ly->h ? ph : ly->h;
    for (y = 0; y < ch; y++) {
        for (x = 0; x < cw; x++) {
            uint32_t sp = argb[(size_t)y * (size_t)pw + (size_t)x];
            if ((sp >> 24) == 0) continue;
            ly->pixels[(size_t)y * (size_t)ly->w + (size_t)x] = sp;
        }
    }
    app->img.modified = 1;
    app->dirty_composite = 1;
    app->dirty_render = 1;
    snprintf(app->status_msg, sizeof(app->status_msg),
             "Pasted %dx%d from Clipboard Unit %d", pw, ph, app->opts.clip_unit);
    return 1;
}

int ag_clip_paste(AgApp *app, int into_active)
{
    if (!app) return 0;

    /* 1. Try external AmigaOS IFF Clipboard first */
    if (app->plat_clip_read) {
        uint8_t *raw = NULL;
        size_t rlen = 0;
        if (app->plat_clip_read(app->opts.clip_unit, &raw, &rlen) && raw && rlen >= 12) {
            uint32_t h = fnv1a(raw, rlen);
            /* If external clipboard changed or we have no internal pixel copy, decode OS clip */
            if (h != app->clip.os_hash || !app->clip.pixels) {
                uint32_t *argb = NULL;
                int pw = 0, ph = 0;
                if (ag_ilbm_decode(raw, rlen, &argb, &pw, &ph)) {
                    int ok = paste_pixels(app, argb, pw, ph, into_active);
                    free(argb);
                    free(raw);
                    return ok;
                }
                {
                    char *txt = NULL;
                    if (parse_ftxt(raw, rlen, &txt) && txt && txt[0]) {
                        ag_layer_add_text(&app->img, "Pasted Text", txt, 24, 48, 2, app->tool.fg_color);
                        free(txt);
                        free(raw);
                        app->dirty_composite = 1; app->dirty_render = 1;
                        snprintf(app->status_msg, sizeof(app->status_msg),
                                 "Pasted IFF FTXT as Text Layer (Unit %d)", app->opts.clip_unit);
                        return 1;
                    }
                    free(txt);
                }
            }
            free(raw);
        }
    }

    /* 2. Try DataTypes DTST_CLIPBOARD picture fallback on AmigaOS */
    if (app->plat_dt_load_clip_picture) {
        uint32_t *argb = NULL;
        int pw = 0, ph = 0;
        if (app->plat_dt_load_clip_picture(app->opts.clip_unit, &argb, &pw, &ph)) {
            int ok = paste_pixels(app, argb, pw, ph, into_active);
            free(argb);
            return ok;
        }
    }

    /* 3. Internal lossless ARGB pixel buffer (preserves full alpha!) */
    if (app->clip.pixels && app->clip.w > 0 && app->clip.h > 0) {
        return paste_pixels(app, app->clip.pixels, app->clip.w, app->clip.h, into_active);
    }

    /* 4. Internal text buffer */
    if (app->clip.text && app->clip.text[0]) {
        ag_layer_add_text(&app->img, "Pasted Text", app->clip.text, 24, 48, 2, app->tool.fg_color);
        app->dirty_composite = 1; app->dirty_render = 1;
        return 1;
    }

    snprintf(app->status_msg, sizeof(app->status_msg), "Clipboard Unit %d is empty", app->opts.clip_unit);
    app->dirty_render = 1;
    return 0;
}

int ag_clip_paste_text(AgApp *app)
{
    if (!app) return 0;
    if (app->plat_clip_read) {
        uint8_t *raw = NULL;
        size_t rlen = 0;
        if (app->plat_clip_read(app->opts.clip_unit, &raw, &rlen) && raw) {
            char *txt = NULL;
            if (parse_ftxt(raw, rlen, &txt) && txt && txt[0]) {
                ag_layer_add_text(&app->img, "Clipboard Text", txt, 24, 64, 2, app->tool.fg_color);
                free(txt); free(raw);
                app->dirty_composite = 1; app->dirty_render = 1;
                ag_strlcpy(app->status_msg, "Pasted Clipboard Text as Text Layer", sizeof(app->status_msg));
                return 1;
            }
            free(txt); free(raw);
        }
    }
    if (app->clip.text && app->clip.text[0]) {
        ag_layer_add_text(&app->img, "Clipboard Text", app->clip.text, 24, 64, 2, app->tool.fg_color);
        app->dirty_composite = 1; app->dirty_render = 1;
        return 1;
    }
    return 0;
}

void ag_clip_clear(AgApp *app)
{
    if (!app) return;
    ag_clip_free(&app->clip);
    if (app->plat_clip_write) {
        uint8_t *empty = NULL;
        size_t len = 0;
        if (build_ftxt("", 0, &empty, &len)) {
            app->plat_clip_write(app->opts.clip_unit, empty, len);
            free(empty);
        }
    }
    snprintf(app->status_msg, sizeof(app->status_msg), "Cleared Clipboard Unit %d", app->opts.clip_unit);
    app->dirty_render = 1;
}

void ag_clip_info(AgApp *app, char *out, size_t cap)
{
    if (!app || !out || cap == 0) return;
    if (app->clip.pixels && app->clip.w > 0) {
        snprintf(out, cap, "Clip Unit %d: %dx%d ARGB image", app->opts.clip_unit, app->clip.w, app->clip.h);
    } else if (app->clip.text && app->clip.text[0]) {
        snprintf(out, cap, "Clip Unit %d: Text (%u chars)", app->opts.clip_unit, (unsigned)strlen(app->clip.text));
    } else {
        snprintf(out, cap, "Clip Unit %d: Empty", app->opts.clip_unit);
    }
}
