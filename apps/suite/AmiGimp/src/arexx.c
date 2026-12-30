#include "ag.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Full ARexx Command Processor & Script Engine for AmiGimp 3.2.
 * Returns standard AmigaOS ARexx RC codes:
 *   0   = RC_OK
 *   5   = RC_WARN
 *   10  = RC_ERROR
 *   20  = RC_FATAL / Bad Arguments
 *   100 = Unknown Command
 */

static void trim_inplace(char *s)
{
    int len = (int)strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
    if (len > 0) {
        char *p = s;
        while (*p && isspace((unsigned char)*p)) p++;
        if (p != s) memmove(s, p, strlen(p) + 1);
    }
}

static void strip_quotes(char *s)
{
    size_t n = strlen(s);
    if (n >= 2 && ((s[0] == '"' && s[n - 1] == '"') || (s[0] == '\'' && s[n - 1] == '\''))) {
        memmove(s, s + 1, n - 2);
        s[n - 2] = '\0';
    }
}

static uint32_t parse_hex_color(const char *s, uint32_t fallback)
{
    unsigned long v;
    char *end = NULL;
    if (!s || !s[0]) return fallback;
    if (s[0] == '#') s++;
    else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    v = strtoul(s, &end, 16);
    if (end == s) return fallback;
    if (strlen(s) <= 6) v |= 0xFF000000UL;
    return (uint32_t)v;
}

int ag_arexx_exec(AgApp *app, const char *cmd_line, char *reply, size_t reply_cap)
{
    char buf[512], cmd[64], arg[448];
    char *sp;

    if (reply && reply_cap) reply[0] = '\0';
    if (!app || !cmd_line) return 20;

    ag_strlcpy(buf, cmd_line, sizeof(buf));
    trim_inplace(buf);
    if (!buf[0] || strncmp(buf, "/*", 2) == 0 || buf[0] == '#') return 0;

    sp = strpbrk(buf, " \t");
    if (sp) {
        *sp++ = '\0';
        ag_strlcpy(cmd, buf, sizeof(cmd));
        ag_strlcpy(arg, sp, sizeof(arg));
        trim_inplace(arg);
    } else {
        ag_strlcpy(cmd, buf, sizeof(cmd));
        arg[0] = '\0';
    }

    if (ag_strcasecmp(cmd, "ADDRESS") == 0 || ag_strcasecmp(cmd, "OPTIONS") == 0) return 0;

    /* ---- File & DataTypes I/O ---- */
    if (ag_strcasecmp(cmd, "NEW") == 0) {
        int w = 480, h = 320;
        if (arg[0] && sscanf(arg, "%d %d", &w, &h) == 2) {
            if (!ag_img_create(&app->img, ag_clamp(w, 16, AG_MAX_IMG_W), ag_clamp(h, 16, AG_MAX_IMG_H), app->tool.bg_color))
                return 10;
            ag_undo_clear(app);
            ag_undo_push(app, "ARexx New");
            app->dirty_composite = 1; app->dirty_render = 1;
            return 0;
        }
        ag_exec_cmd(app, AG_CMD_NEW);
        return 0;
    }
    if (ag_strcasecmp(cmd, "OPEN") == 0 || ag_strcasecmp(cmd, "IMPORT") == 0 || ag_strcasecmp(cmd, "IMPORTDT") == 0) {
        strip_quotes(arg);
        if (!arg[0]) { ag_exec_cmd(app, AG_CMD_IMPORT_DT); return 0; }
        if (!ag_dt_import_any(app, arg)) return 10;
        app->dirty_composite = 1; app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "IMPORTTEXT") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return ag_dt_import_text(app, arg) ? 0 : 10;
    }
    if (ag_strcasecmp(cmd, "SAVE") == 0 || ag_strcasecmp(cmd, "SAVEAS") == 0) {
        strip_quotes(arg);
        if (arg[0]) ag_strlcpy(app->img.filename, arg, sizeof(app->img.filename));
        return ag_save_xcf(&app->img, app->img.filename) ? 0 : 10;
    }
    if (ag_strcasecmp(cmd, "EXPORT") == 0 || ag_strcasecmp(cmd, "EXPORTDT") == 0 ||
        ag_strcasecmp(cmd, "EXPORTPNG") == 0 || ag_strcasecmp(cmd, "EXPORTILBM") == 0 ||
        ag_strcasecmp(cmd, "EXPORTBMP") == 0 || ag_strcasecmp(cmd, "EXPORTTGA") == 0 ||
        ag_strcasecmp(cmd, "EXPORTPPM") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        ag_img_composite(&app->img);
        return ag_export_image(app, arg) ? 0 : 10;
    }
    if (ag_strcasecmp(cmd, "EXPORTSEL") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return ag_dt_export_selection(app, arg) ? 0 : 10;
    }
    if (ag_strcasecmp(cmd, "EXPORTFTXT") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return ag_dt_export_ftxt(app, arg) ? 0 : 10;
    }

    /* ---- Edit & Full Clipboard ---- */
    if (ag_strcasecmp(cmd, "UNDO") == 0) { ag_exec_cmd(app, AG_CMD_UNDO); return 0; }
    if (ag_strcasecmp(cmd, "REDO") == 0) { ag_exec_cmd(app, AG_CMD_REDO); return 0; }
    if (ag_strcasecmp(cmd, "CUT") == 0) { ag_exec_cmd(app, AG_CMD_CUT); return 0; }
    if (ag_strcasecmp(cmd, "COPY") == 0) { ag_exec_cmd(app, AG_CMD_COPY); return 0; }
    if (ag_strcasecmp(cmd, "COPYVISIBLE") == 0) { ag_exec_cmd(app, AG_CMD_COPY_VISIBLE); return 0; }
    if (ag_strcasecmp(cmd, "PASTE") == 0) { ag_exec_cmd(app, AG_CMD_PASTE); return 0; }
    if (ag_strcasecmp(cmd, "PASTEINTO") == 0) { ag_exec_cmd(app, AG_CMD_PASTE_INTO); return 0; }
    if (ag_strcasecmp(cmd, "PASTETEXT") == 0) { ag_exec_cmd(app, AG_CMD_PASTE_TEXT); return 0; }
    if (ag_strcasecmp(cmd, "CLEARCLIP") == 0) { ag_exec_cmd(app, AG_CMD_CLIP_CLEAR); return 0; }
    if (ag_strcasecmp(cmd, "CLIPUNIT") == 0) {
        if (arg[0]) {
            app->opts.clip_unit = ag_clamp(atoi(arg), 0, 9);
            app->dirty_render = 1;
        }
        if (reply && reply_cap) snprintf(reply, reply_cap, "%d", app->opts.clip_unit);
        return 0;
    }
    if (ag_strcasecmp(cmd, "CLEAR") == 0) { ag_exec_cmd(app, AG_CMD_CLEAR); return 0; }
    if (ag_strcasecmp(cmd, "FILLFG") == 0) { ag_exec_cmd(app, AG_CMD_FILL_FG); return 0; }
    if (ag_strcasecmp(cmd, "FILLBG") == 0) { ag_exec_cmd(app, AG_CMD_FILL_BG); return 0; }

    /* ---- Selection ---- */
    if (ag_strcasecmp(cmd, "SELECTALL") == 0) { ag_exec_cmd(app, AG_CMD_SEL_ALL); return 0; }
    if (ag_strcasecmp(cmd, "SELECTNONE") == 0) { ag_exec_cmd(app, AG_CMD_SEL_NONE); return 0; }
    if (ag_strcasecmp(cmd, "SELECTINVERT") == 0) { ag_exec_cmd(app, AG_CMD_SEL_INVERT); return 0; }
    if (ag_strcasecmp(cmd, "SELECTRECT") == 0) {
        int x0, y0, x1, y1;
        if (sscanf(arg, "%d %d %d %d", &x0, &y0, &x1, &y1) != 4) return 20;
        ag_sel_rect(&app->img, x0, y0, x1, y1);
        app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "SELECTELLIPSE") == 0) {
        int x0, y0, x1, y1;
        if (sscanf(arg, "%d %d %d %d", &x0, &y0, &x1, &y1) != 4) return 20;
        ag_sel_ellipse(&app->img, x0, y0, x1, y1);
        app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "CROP") == 0) { ag_exec_cmd(app, AG_CMD_SEL_CROP); return 0; }

    /* ---- View & Enhanced Scaling ---- */
    if (ag_strcasecmp(cmd, "ZOOM") == 0) {
        if (ag_strcasecmp(arg, "FIT") == 0) ag_exec_cmd(app, AG_CMD_ZOOM_FIT);
        else if (ag_strcasecmp(arg, "FITWIDTH") == 0) ag_exec_cmd(app, AG_CMD_ZOOM_FIT_WIDTH);
        else if (ag_strcasecmp(arg, "FITSEL") == 0) ag_exec_cmd(app, AG_CMD_ZOOM_FIT_SEL);
        else if (arg[0]) {
            app->zoom_pct = ag_clamp(atoi(arg), 25, 800);
            app->dirty_render = 1;
        }
        if (reply && reply_cap) snprintf(reply, reply_cap, "%d", app->zoom_pct);
        return 0;
    }
    if (ag_strcasecmp(cmd, "SCALING") == 0 || ag_strcasecmp(cmd, "ENHANCEDSCALING") == 0) {
        if (ag_strcasecmp(arg, "SMOOTH") == 0 || ag_strcasecmp(arg, "BILINEAR") == 0 || ag_strcasecmp(arg, "ON") == 0 || strcmp(arg, "1") == 0) {
            app->opts.enhanced_scaling = 1;
        } else if (ag_strcasecmp(arg, "NEAREST") == 0 || ag_strcasecmp(arg, "PIXEL") == 0 || ag_strcasecmp(arg, "OFF") == 0 || strcmp(arg, "0") == 0) {
            app->opts.enhanced_scaling = 0;
        } else if (!arg[0]) {
            app->opts.enhanced_scaling = !app->opts.enhanced_scaling;
        }
        app->dirty_render = 1;
        if (reply && reply_cap) ag_strlcpy(reply, app->opts.enhanced_scaling ? "SMOOTH" : "NEAREST", reply_cap);
        return 0;
    }
    if (ag_strcasecmp(cmd, "DPI") == 0) {
        if (arg[0]) {
            app->opts.screen_dpi = ag_clamp(atoi(arg), 36, 288);
            app->dirty_render = 1;
        }
        if (reply && reply_cap) snprintf(reply, reply_cap, "%d", app->opts.screen_dpi);
        return 0;
    }
    if (ag_strcasecmp(cmd, "ASPECT2X") == 0) {
        if (ag_strcasecmp(arg, "ON") == 0 || strcmp(arg, "1") == 0) app->opts.aspect_2x = 1;
        else if (ag_strcasecmp(arg, "OFF") == 0 || strcmp(arg, "0") == 0) app->opts.aspect_2x = 0;
        else app->opts.aspect_2x = !app->opts.aspect_2x;
        app->dirty_render = 1;
        if (reply && reply_cap) ag_strlcpy(reply, app->opts.aspect_2x ? "ON" : "OFF", reply_cap);
        return 0;
    }

    /* ---- Image Transforms ---- */
    if (ag_strcasecmp(cmd, "FLIPH") == 0) { ag_exec_cmd(app, AG_CMD_IMG_FLIP_H); return 0; }
    if (ag_strcasecmp(cmd, "FLIPV") == 0) { ag_exec_cmd(app, AG_CMD_IMG_FLIP_V); return 0; }
    if (ag_strcasecmp(cmd, "ROTATECW") == 0) { ag_exec_cmd(app, AG_CMD_IMG_ROTATE_CW); return 0; }
    if (ag_strcasecmp(cmd, "ROTATECCW") == 0) { ag_exec_cmd(app, AG_CMD_IMG_ROTATE_CCW); return 0; }
    if (ag_strcasecmp(cmd, "SCALE") == 0) {
        int nw, nh;
        if (sscanf(arg, "%d %d", &nw, &nh) != 2) return 20;
        if (!ag_img_scale(&app->img, nw, nh)) return 10;
        ag_undo_clear(app);
        app->dirty_composite = 1; app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "FLATTEN") == 0) { ag_exec_cmd(app, AG_CMD_IMG_FLATTEN); return 0; }

    /* ---- Layers ---- */
    if (ag_strcasecmp(cmd, "NEWLAYER") == 0) {
        strip_quotes(arg);
        if (ag_layer_add_raster(&app->img, arg[0] ? arg : "ARexx Layer", 0) < 0) return 10;
        app->dirty_composite = 1; app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "NEWVECTORLAYER") == 0) {
        ag_exec_cmd(app, AG_CMD_LAYER_NEW_VECTOR);
        return 0;
    }
    if (ag_strcasecmp(cmd, "NEWTEXTLAYER") == 0) {
        strip_quotes(arg);
        if (ag_layer_add_text(&app->img, "ARexx Text", arg[0] ? arg : "AmiGimp ARexx",
                              24, app->img.h - 36, 2, app->tool.fg_color) < 0) return 10;
        app->dirty_composite = 1; app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "DUPLICATELAYER") == 0) { ag_exec_cmd(app, AG_CMD_LAYER_DUP); return 0; }
    if (ag_strcasecmp(cmd, "DELETELAYER") == 0) { ag_exec_cmd(app, AG_CMD_LAYER_DEL); return 0; }
    if (ag_strcasecmp(cmd, "SELECTLAYER") == 0) {
        int idx = atoi(arg);
        if (idx < 0 || idx >= app->img.layer_count) return 20;
        app->img.active_layer = idx;
        app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "LAYEROPACITY") == 0) {
        int pct = ag_clamp(atoi(arg), 0, 100);
        app->img.layers[app->img.active_layer].opacity = (pct * 255) / 100;
        app->dirty_composite = 1; app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "RASTERIZE") == 0) { ag_exec_cmd(app, AG_CMD_LAYER_RASTERIZE); return 0; }
    if (ag_strcasecmp(cmd, "REVERTRASTERIZE") == 0) { ag_exec_cmd(app, AG_CMD_LAYER_REVERT_RAST); return 0; }

    /* ---- Colors, Tools & Paint ---- */
    if (ag_strcasecmp(cmd, "SETFG") == 0) {
        app->tool.fg_color = parse_hex_color(arg, app->tool.fg_color);
        app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "SETBG") == 0) {
        app->tool.bg_color = parse_hex_color(arg, app->tool.bg_color);
        app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "SWAPCOLORS") == 0) { ag_exec_cmd(app, AG_CMD_COL_SWAP_FGBG); return 0; }
    if (ag_strcasecmp(cmd, "BRUSHSIZE") == 0) {
        app->tool.brush_size = ag_clamp(atoi(arg), 1, 64);
        app->dirty_render = 1;
        return 0;
    }
    if (ag_strcasecmp(cmd, "PAINTSTROKE") == 0) {
        int x0, y0, x1, y1;
        if (sscanf(arg, "%d %d %d %d", &x0, &y0, &x1, &y1) != 4) return 20;
        ag_undo_push(app, "ARexx Stroke");
        ag_paint_stroke(app, x0, y0, x1, y1);
        return 0;
    }
    if (ag_strcasecmp(cmd, "BUCKETFILL") == 0) {
        int x, y;
        if (sscanf(arg, "%d %d", &x, &y) != 2) return 20;
        ag_undo_push(app, "ARexx Fill");
        ag_paint_bucket(app, x, y, app->tool.fg_color);
        return 0;
    }

    /* ---- Colors & Filters ---- */
    if (ag_strcasecmp(cmd, "BRIGHTNESS") == 0) {
        ag_exec_cmd(app, atoi(arg) >= 0 ? AG_CMD_COL_BRIGHT_UP : AG_CMD_COL_BRIGHT_DN);
        return 0;
    }
    if (ag_strcasecmp(cmd, "CONTRAST") == 0) { ag_exec_cmd(app, AG_CMD_COL_CONTRAST_UP); return 0; }
    if (ag_strcasecmp(cmd, "VIBRANCE") == 0) { ag_exec_cmd(app, AG_CMD_COL_VIBRANCE_UP); return 0; }
    if (ag_strcasecmp(cmd, "INVERT") == 0) { ag_exec_cmd(app, AG_CMD_COL_INVERT); return 0; }
    if (ag_strcasecmp(cmd, "DESATURATE") == 0) { ag_exec_cmd(app, AG_CMD_COL_DESATURATE); return 0; }
    if (ag_strcasecmp(cmd, "SEPIA") == 0) { ag_exec_cmd(app, AG_CMD_COL_SEPIA); return 0; }
    if (ag_strcasecmp(cmd, "AUTOLEVELS") == 0) { ag_exec_cmd(app, AG_CMD_COL_AUTO_LEVELS); return 0; }
    if (ag_strcasecmp(cmd, "FILTER") == 0) {
        if (ag_strcasecmp(arg, "BLUR") == 0) ag_exec_cmd(app, AG_CMD_FLT_BLUR);
        else if (ag_strcasecmp(arg, "SHARPEN") == 0) ag_exec_cmd(app, AG_CMD_FLT_SHARPEN);
        else if (ag_strcasecmp(arg, "EMBOSS") == 0) ag_exec_cmd(app, AG_CMD_FLT_EMBOSS);
        else if (ag_strcasecmp(arg, "EDGE") == 0) ag_exec_cmd(app, AG_CMD_FLT_EDGE);
        else if (ag_strcasecmp(arg, "POSTERIZE") == 0) ag_exec_cmd(app, AG_CMD_FLT_POSTERIZE);
        else if (ag_strcasecmp(arg, "PIXELIZE") == 0) ag_exec_cmd(app, AG_CMD_FLT_PIXELIZE);
        else if (ag_strcasecmp(arg, "NOISE") == 0) ag_exec_cmd(app, AG_CMD_FLT_NOISE);
        else if (ag_strcasecmp(arg, "VIGNETTE") == 0) ag_exec_cmd(app, AG_CMD_FLT_VIGNETTE);
        else if (ag_strcasecmp(arg, "SHADOW") == 0) ag_exec_cmd(app, AG_CMD_FLT_DROP_SHADOW);
        else return 20;
        return 0;
    }
    if (ag_strcasecmp(cmd, "NDETOGGLE") == 0) { ag_exec_cmd(app, AG_CMD_FLT_NDE_TOGGLE); return 0; }
    if (ag_strcasecmp(cmd, "NDECLEAR") == 0) { ag_exec_cmd(app, AG_CMD_FLT_NDE_CLEAR); return 0; }

    /* ---- Queries (ARexx RESULT) ---- */
    if (ag_strcasecmp(cmd, "GETWIDTH") == 0) {
        if (reply && reply_cap) snprintf(reply, reply_cap, "%d", app->img.w);
        return 0;
    }
    if (ag_strcasecmp(cmd, "GETHEIGHT") == 0) {
        if (reply && reply_cap) snprintf(reply, reply_cap, "%d", app->img.h);
        return 0;
    }
    if (ag_strcasecmp(cmd, "GETLAYERS") == 0) {
        if (reply && reply_cap) snprintf(reply, reply_cap, "%d", app->img.layer_count);
        return 0;
    }
    if (ag_strcasecmp(cmd, "GETZOOM") == 0) {
        if (reply && reply_cap) snprintf(reply, reply_cap, "%d", app->zoom_pct);
        return 0;
    }
    if (ag_strcasecmp(cmd, "GETINFO") == 0) {
        if (reply && reply_cap) {
            snprintf(reply, reply_cap, "%.48s %dx%d layers=%d zoom=%d%% scale=%s port=%s",
                     app->img.filename, app->img.w, app->img.h, app->img.layer_count,
                     app->zoom_pct, app->opts.enhanced_scaling ? "SMOOTH" : "NEAREST",
                     app->opts.arexx_port);
        }
        return 0;
    }
    if (ag_strcasecmp(cmd, "VERSION") == 0) {
        if (reply && reply_cap) snprintf(reply, reply_cap, "AmiGimp %s (%s)", AG_VERSION, AG_DATE);
        return 0;
    }
    if (ag_strcasecmp(cmd, "QUIT") == 0) {
        app->running = 0;
        return 0;
    }

    return 100;
}

int ag_arexx_run_file(AgApp *app, const char *path, char *reply, size_t reply_cap)
{
    FILE *fp;
    char line[512];
    int last_rc = 0;
    if (!app || !path) return 20;
    fp = fopen(path, "r");
    if (!fp) return 10;
    while (fgets(line, sizeof(line), fp)) {
        int rc = ag_arexx_exec(app, line, reply, reply_cap);
        if (rc != 0) last_rc = rc;
    }
    fclose(fp);
    snprintf(app->status_msg, sizeof(app->status_msg), "ARexx script done (RC=%d): %.48s", last_rc, path);
    app->dirty_composite = 1;
    app->dirty_render = 1;
    return last_rc;
}

void ag_arexx_run_macro(AgApp *app, int macro_idx)
{
    char reply[128];
    if (!app) return;
    switch (macro_idx) {
    case 1:
        ag_arexx_exec(app, "SEPIA", reply, sizeof(reply));
        ag_arexx_exec(app, "FILTER VIGNETTE", reply, sizeof(reply));
        ag_strlcpy(app->status_msg, "ARexx Macro 1: Vintage Sepia + Vignette", sizeof(app->status_msg));
        break;
    case 2:
        ag_arexx_exec(app, "FILTER PIXELIZE", reply, sizeof(reply));
        ag_arexx_exec(app, "VIBRANCE", reply, sizeof(reply));
        ag_strlcpy(app->status_msg, "ARexx Macro 2: Retro Amiga Pixelize + Vibrance", sizeof(app->status_msg));
        break;
    case 3:
        ag_arexx_exec(app, "NEWTEXTLAYER \"Rendered by AmiGimp 3.2\"", reply, sizeof(reply));
        ag_strlcpy(app->status_msg, "ARexx Macro 3: Added Watermark Text Layer", sizeof(app->status_msg));
        break;
    case 4:
        ag_arexx_exec(app, "SCALING SMOOTH", reply, sizeof(reply));
        ag_arexx_exec(app, "ZOOM FIT", reply, sizeof(reply));
        ag_strlcpy(app->status_msg, "ARexx Macro 4: Smooth Scaling + Fit Window", sizeof(app->status_msg));
        break;
    default:
        break;
    }
    app->dirty_composite = 1;
    app->dirty_render = 1;
}
