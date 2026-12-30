#include "ag.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *ag_tool_name(AgTool t)
{
    static const char *names[AG_TOOL_COUNT] = {
        "Move", "Rect Select", "Ellipse Select", "Free Select", "Fuzzy Wand",
        "Crop", "Color Picker", "Zoom", "Bucket Fill", "Gradient",
        "Paintbrush", "Pencil", "Airbrush", "Eraser", "Clone Stamp",
        "Smudge", "Dodge/Burn", "Paths (Vector)", "Text Tool"
    };
    if (t < 0 || t >= AG_TOOL_COUNT) return "Tool";
    return names[t];
}

const char *ag_blend_name(AgBlendMode m)
{
    static const char *names[AG_BLEND_COUNT] = {
        "Normal", "Multiply", "Screen", "Overlay", "Darken",
        "Lighten", "Diff", "Add", "Subtract", "Overwrite"
    };
    if (m < 0 || m >= AG_BLEND_COUNT) return "Normal";
    return names[m];
}

const char *ag_nde_name(AgNdeFilter f)
{
    switch (f) {
    case AG_NDE_BLUR:            return "Gaussian Blur";
    case AG_NDE_SHARPEN:         return "Sharpen";
    case AG_NDE_BRIGHT_CONTRAST: return "Bright/Contrast";
    case AG_NDE_VIBRANCE:        return "Vibrance";
    case AG_NDE_SEPIA:           return "Sepia";
    case AG_NDE_INVERT:          return "Invert";
    case AG_NDE_DESATURATE:      return "Desaturate";
    case AG_NDE_EMBOSS:          return "Emboss";
    case AG_NDE_EDGE:            return "Edge Detect";
    case AG_NDE_POSTERIZE:       return "Posterize";
    case AG_NDE_PIXELIZE:        return "Pixelize";
    case AG_NDE_VIGNETTE:        return "Vignette";
    default:                     return "None";
    }
}

static int pt_in(AgRect r, int x, int y)
{
    return (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h);
}

static int screen_to_canvas(AgApp *app, int mx, int my, int *out_cx, int *out_cy)
{
    int tab_h = 20;
    int ruler = app->opts.show_rulers ? 16 : 0;
    int vx = app->rc_canvas_area.x + ruler;
    int vy = app->rc_canvas_area.y + tab_h + ruler;
    int vw = app->rc_canvas_area.w - ruler;
    int vh = app->rc_canvas_area.h - tab_h - ruler;
    int dpi_scale = app->opts.screen_dpi > 0 ? app->opts.screen_dpi : 96;
    int disp_w = (int)((int64_t)app->img.w * app->zoom_pct * dpi_scale / (100 * 96));
    int disp_h = (int)((int64_t)app->img.h * app->zoom_pct * dpi_scale / (100 * 96));
    int ox, oy;
    if (app->opts.aspect_2x) disp_h = disp_h / 2;
    if (disp_w < 1) disp_w = 1;
    if (disp_h < 1) disp_h = 1;
    ox = vx + (vw - disp_w) / 2 - app->pan_x;
    oy = vy + (vh - disp_h) / 2 - app->pan_y;

    *out_cx = (int)((int64_t)(mx - ox) * app->img.w / disp_w);
    *out_cy = (int)((int64_t)(my - oy) * app->img.h / disp_h);
    return (mx >= vx && mx < vx + vw && my >= vy && my < vy + vh);
}

static void fit_zoom(AgApp *app, int width_only, int selection_only)
{
    int vw = app->rc_canvas_area.w - 32;
    int vh = app->rc_canvas_area.h - 52;
    int tw = app->img.w, th = app->img.h;
    int zx, zy, z;
    if (selection_only && app->img.sel.active) {
        tw = app->img.sel.x1 - app->img.sel.x0 + 1;
        th = app->img.sel.y1 - app->img.sel.y0 + 1;
    }
    if (vw < 32 || vh < 32 || tw <= 0 || th <= 0) return;
    zx = (vw * 100) / tw;
    zy = (vh * 100) / th;
    z = width_only ? zx : (zx < zy ? zx : zy);
    app->zoom_pct = ag_clamp(z, 25, 800);
    app->pan_x = 0;
    app->pan_y = 0;
}

static const int s_zoom_steps[] = { 25, 33, 50, 67, 75, 100, 125, 150, 200, 300, 400, 600, 800 };

static int next_zoom(int cur, int dir)
{
    int n = (int)(sizeof(s_zoom_steps) / sizeof(s_zoom_steps[0])), i;
    if (dir > 0) {
        for (i = 0; i < n; i++) if (s_zoom_steps[i] > cur) return s_zoom_steps[i];
        return s_zoom_steps[n - 1];
    }
    for (i = n - 1; i >= 0; i--) if (s_zoom_steps[i] < cur) return s_zoom_steps[i];
    return s_zoom_steps[0];
}

/* ---- Central Command Dispatcher ---- */

void ag_exec_cmd(AgApp *app, int cmd)
{
    char path[AG_MAX_PATH];
    char reply[128];
    if (!app) return;

    if (cmd >= AG_CMD_TOOL_BASE && cmd < AG_CMD_TOOL_BASE + AG_TOOL_COUNT) {
        app->tool.active_tool = (AgTool)(cmd - AG_CMD_TOOL_BASE);
        snprintf(app->status_msg, sizeof(app->status_msg), "Tool: %s", ag_tool_name(app->tool.active_tool));
        app->dirty_render = 1;
        return;
    }

    switch (cmd) {
    case AG_CMD_NEW:
        ag_img_create(&app->img, 480, 320, app->tool.bg_color);
        ag_undo_clear(app);
        ag_undo_push(app, "New Image");
        ag_strlcpy(app->status_msg, "Created new 480x320 RGB image", sizeof(app->status_msg));
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_OPEN:
    case AG_CMD_IMPORT_DT:
        path[0] = '\0';
        if (app->plat_file_req && app->plat_file_req(app, "Open / Import DataType (XCF/PNG/ILBM/BMP/TGA/FTXT)", 0, path, sizeof(path))) {
            if (ag_dt_import_any(app, path)) {
                snprintf(app->status_msg, sizeof(app->status_msg), "Imported: %.60s", path);
            } else {
                snprintf(app->status_msg, sizeof(app->status_msg), "Failed to import: %.54s", path);
            }
        }
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_IMPORT_DT_TEXT:
        path[0] = '\0';
        if (app->plat_file_req && app->plat_file_req(app, "Import Text / IFF FTXT DataType", 0, path, sizeof(path))) {
            ag_dt_import_text(app, path);
        }
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_SAVE_XCF:
        if (!app->img.filename[0]) {
            if (!app->plat_file_req || !app->plat_file_req(app, "Save Image As (.xcf)...", 1, path, sizeof(path))) break;
            ag_strlcpy(app->img.filename, path, sizeof(app->img.filename));
        }
        if (ag_save_xcf(&app->img, app->img.filename)) {
            app->img.modified = 0;
            snprintf(app->status_msg, sizeof(app->status_msg), "Saved XCF: %.60s", app->img.filename);
        } else {
            snprintf(app->status_msg, sizeof(app->status_msg), "Failed to save: %.56s", app->img.filename);
        }
        app->dirty_render = 1;
        break;
    case AG_CMD_SAVE_AS:
        ag_strlcpy(path, app->img.filename, sizeof(path));
        if (app->plat_file_req && app->plat_file_req(app, "Save GIMP XCF As...", 1, path, sizeof(path))) {
            ag_strlcpy(app->img.filename, path, sizeof(app->img.filename));
            if (ag_save_xcf(&app->img, path)) {
                app->img.modified = 0;
                snprintf(app->status_msg, sizeof(app->status_msg), "Saved: %.60s", path);
            }
        }
        app->dirty_render = 1;
        break;
    case AG_CMD_EXPORT_PNG:
    case AG_CMD_EXPORT_ILBM:
    case AG_CMD_EXPORT_BMP:
    case AG_CMD_EXPORT_PPM:
    case AG_CMD_EXPORT_TGA: {
        const char *ext = (cmd == AG_CMD_EXPORT_PNG) ? "export.png" :
                          (cmd == AG_CMD_EXPORT_ILBM) ? "export.ilbm" :
                          (cmd == AG_CMD_EXPORT_BMP) ? "export.bmp" :
                          (cmd == AG_CMD_EXPORT_TGA) ? "export.tga" : "export.ppm";
        ag_strlcpy(path, ext, sizeof(path));
        if (app->plat_file_req) {
            if (!app->plat_file_req(app, "Export DataType Image As...", 1, path, sizeof(path))) break;
        }
        ag_img_composite(&app->img);
        if (ag_export_image(app, path)) {
            snprintf(app->status_msg, sizeof(app->status_msg), "Exported: %.60s", path);
        } else {
            snprintf(app->status_msg, sizeof(app->status_msg), "Export failed: %.54s", path);
        }
        app->dirty_render = 1;
        break;
    }
    case AG_CMD_EXPORT_DT_SEL:
        ag_strlcpy(path, "selection.ilbm", sizeof(path));
        if (app->plat_file_req && !app->plat_file_req(app, "Export Selection DataType...", 1, path, sizeof(path))) break;
        if (ag_dt_export_selection(app, path)) {
            snprintf(app->status_msg, sizeof(app->status_msg), "Exported Selection: %.52s", path);
        }
        app->dirty_render = 1;
        break;
    case AG_CMD_EXPORT_DT_TXT:
        ag_strlcpy(path, "layer_text.ftxt", sizeof(path));
        if (app->plat_file_req && !app->plat_file_req(app, "Export IFF FTXT Text...", 1, path, sizeof(path))) break;
        if (ag_dt_export_ftxt(app, path)) {
            snprintf(app->status_msg, sizeof(app->status_msg), "Exported IFF FTXT: %.52s", path);
        }
        app->dirty_render = 1;
        break;
    case AG_CMD_ABOUT:
        snprintf(app->status_msg, sizeof(app->status_msg),
                 "AmiGimp %s (68060 / ARexx %s / toolbar.library v47)", AG_VERSION, app->opts.arexx_port);
        app->dirty_render = 1;
        break;
    case AG_CMD_DOC_INFO:
        snprintf(app->status_msg, sizeof(app->status_msg),
                 "%.36s %dx%d L:%d Scale:%s DPI:%d",
                 app->img.filename, app->img.w, app->img.h, app->img.layer_count,
                 app->opts.enhanced_scaling ? "Smooth" : "Pixel", app->opts.screen_dpi);
        app->dirty_render = 1;
        break;
    case AG_CMD_QUIT:
        app->running = 0;
        break;

    /* Edit & Full Clipboard */
    case AG_CMD_UNDO: ag_undo_perform(app); break;
    case AG_CMD_REDO: ag_redo_perform(app); break;
    case AG_CMD_COPY:         ag_clip_copy(app, 0); break;
    case AG_CMD_COPY_VISIBLE: ag_clip_copy(app, 1); break;
    case AG_CMD_CUT:          ag_clip_cut(app); break;
    case AG_CMD_PASTE:        ag_clip_paste(app, 0); break;
    case AG_CMD_PASTE_INTO:   ag_clip_paste(app, 1); break;
    case AG_CMD_PASTE_TEXT:   ag_clip_paste_text(app); break;
    case AG_CMD_CLIP_UNIT_CYCLE:
        app->opts.clip_unit = (app->opts.clip_unit + 1) % 10;
        snprintf(app->status_msg, sizeof(app->status_msg), "IFF Clipboard Unit: %d", app->opts.clip_unit);
        app->dirty_render = 1;
        break;
    case AG_CMD_CLIP_CLEAR: ag_clip_clear(app); break;
    case AG_CMD_CLIP_INFO:
        ag_clip_info(app, app->status_msg, sizeof(app->status_msg));
        app->dirty_render = 1;
        break;
    case AG_CMD_CLEAR:
    case AG_CMD_FILL_FG:
    case AG_CMD_FILL_BG: {
        AgLayer *ly = &app->img.layers[app->img.active_layer];
        uint32_t fill = (cmd == AG_CMD_CLEAR) ? 0x00000000U :
                        (cmd == AG_CMD_FILL_FG) ? app->tool.fg_color : app->tool.bg_color;
        size_t n = (size_t)ly->w * (size_t)ly->h, i;
        if (ly->type != AG_LAYER_RASTER && !ly->rasterized) {
            ag_strlcpy(app->status_msg, "Rasterize layer first", sizeof(app->status_msg));
            break;
        }
        ag_undo_push(app, cmd == AG_CMD_CLEAR ? "Clear" : "Fill");
        for (i = 0; i < n; i++) {
            if (!app->img.sel.active || app->img.sel.mask[i]) ly->pixels[i] = fill;
        }
        app->img.modified = 1; app->dirty_composite = 1; app->dirty_render = 1;
        break;
    }

    /* Select */
    case AG_CMD_SEL_ALL:
        ag_sel_all(&app->img);
        ag_strlcpy(app->status_msg, "Selected All", sizeof(app->status_msg));
        app->dirty_render = 1;
        break;
    case AG_CMD_SEL_NONE:
        ag_sel_clear(&app->img);
        ag_strlcpy(app->status_msg, "Selection Cleared", sizeof(app->status_msg));
        app->dirty_render = 1;
        break;
    case AG_CMD_SEL_INVERT:
        ag_sel_invert(&app->img);
        ag_strlcpy(app->status_msg, "Selection Inverted", sizeof(app->status_msg));
        app->dirty_render = 1;
        break;
    case AG_CMD_SEL_CROP:
        if (app->img.sel.active) {
            if (ag_img_crop(&app->img, app->img.sel.x0, app->img.sel.y0, app->img.sel.x1, app->img.sel.y1)) {
                ag_undo_clear(app);
                ag_strlcpy(app->status_msg, "Cropped to Selection", sizeof(app->status_msg));
                app->dirty_composite = 1; app->dirty_render = 1;
            }
        }
        break;

    /* View & Enhanced On-Screen Scaling */
    case AG_CMD_ZOOM_IN:        app->zoom_pct = next_zoom(app->zoom_pct, 1);  app->dirty_render = 1; break;
    case AG_CMD_ZOOM_OUT:       app->zoom_pct = next_zoom(app->zoom_pct, -1); app->dirty_render = 1; break;
    case AG_CMD_ZOOM_100:       app->zoom_pct = 100; app->pan_x = 0; app->pan_y = 0; app->dirty_render = 1; break;
    case AG_CMD_ZOOM_200:       app->zoom_pct = 200; app->dirty_render = 1; break;
    case AG_CMD_ZOOM_400:       app->zoom_pct = 400; app->dirty_render = 1; break;
    case AG_CMD_ZOOM_FIT:       fit_zoom(app, 0, 0); app->dirty_render = 1; break;
    case AG_CMD_ZOOM_FIT_WIDTH: fit_zoom(app, 1, 0); app->dirty_render = 1; break;
    case AG_CMD_ZOOM_FIT_SEL:   fit_zoom(app, 0, 1); app->dirty_render = 1; break;
    case AG_CMD_TOGGLE_ENHANCED_SCALE:
        app->opts.enhanced_scaling = !app->opts.enhanced_scaling;
        snprintf(app->status_msg, sizeof(app->status_msg), "On-Screen Scaling: %s",
                 app->opts.enhanced_scaling ? "Enhanced 16.8 Bilinear Smooth" : "Nearest Pixel-Exact");
        app->dirty_render = 1;
        break;
    case AG_CMD_DPI_CYCLE:
        if (app->opts.screen_dpi == 72) app->opts.screen_dpi = 96;
        else if (app->opts.screen_dpi == 96) app->opts.screen_dpi = 120;
        else if (app->opts.screen_dpi == 120) app->opts.screen_dpi = 144;
        else app->opts.screen_dpi = 72;
        snprintf(app->status_msg, sizeof(app->status_msg), "Screen DPI Scaling: %d DPI", app->opts.screen_dpi);
        app->dirty_render = 1;
        break;
    case AG_CMD_TOGGLE_ASPECT_2X:
        app->opts.aspect_2x = !app->opts.aspect_2x;
        snprintf(app->status_msg, sizeof(app->status_msg), "AGA 2:1 Aspect Ratio Correction: %s",
                 app->opts.aspect_2x ? "ON" : "OFF");
        app->dirty_render = 1;
        break;
    case AG_CMD_TOGGLE_GRID:   app->opts.show_grid   = !app->opts.show_grid;   app->dirty_render = 1; break;
    case AG_CMD_TOGGLE_RULERS: app->opts.show_rulers = !app->opts.show_rulers; app->dirty_render = 1; break;
    case AG_CMD_TOGGLE_DOCKS:  app->opts.show_docks  = !app->opts.show_docks;  app->dirty_render = 1; break;
    case AG_CMD_TOGGLE_RIBBON: app->opts.show_ribbon = !app->opts.show_ribbon; app->dirty_render = 1; break;

    /* Image */
    case AG_CMD_IMG_FLIP_H: ag_img_flip(&app->img, 1); app->dirty_composite = 1; app->dirty_render = 1; break;
    case AG_CMD_IMG_FLIP_V: ag_img_flip(&app->img, 0); app->dirty_composite = 1; app->dirty_render = 1; break;
    case AG_CMD_IMG_ROTATE_CW:  ag_img_rotate90(&app->img, 1); app->dirty_composite = 1; app->dirty_render = 1; break;
    case AG_CMD_IMG_ROTATE_CCW: ag_img_rotate90(&app->img, 0); app->dirty_composite = 1; app->dirty_render = 1; break;
    case AG_CMD_IMG_SCALE_HALF:
        if (ag_img_scale(&app->img, app->img.w / 2, app->img.h / 2)) {
            ag_undo_clear(app); app->dirty_composite = 1; app->dirty_render = 1;
        }
        break;
    case AG_CMD_IMG_SCALE_DOUBLE:
        if (ag_img_scale(&app->img, app->img.w * 2, app->img.h * 2)) {
            ag_undo_clear(app); app->dirty_composite = 1; app->dirty_render = 1;
        }
        break;
    case AG_CMD_IMG_FLATTEN:
        ag_img_flatten(&app->img);
        ag_strlcpy(app->status_msg, "Flattened all layers", sizeof(app->status_msg));
        app->dirty_composite = 1; app->dirty_render = 1;
        break;

    /* Layers */
    case AG_CMD_LAYER_NEW:
        ag_layer_add_raster(&app->img, "New Layer", 0x00000000U);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_NEW_VECTOR:
        ag_layer_add_vector(&app->img, "Vector Shape", AG_VEC_ELLIPSE,
                            app->img.w / 4, app->img.h / 4, (app->img.w * 3) / 4, (app->img.h * 3) / 4,
                            app->tool.fg_color, 0x44000000U | (app->tool.bg_color & 0x00FFFFFFU), 3);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_NEW_TEXT:
        ag_layer_add_text(&app->img, "Text Layer", "GIMP 3.2", 32, app->img.h / 2, 2, app->tool.fg_color);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_DUP:
        ag_layer_duplicate(&app->img, app->img.active_layer);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_DEL:
        ag_layer_delete(&app->img, app->img.active_layer);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_UP:
        ag_layer_move(&app->img, app->img.active_layer, 1);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_DOWN:
        ag_layer_move(&app->img, app->img.active_layer, -1);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_MERGE_DOWN:
        ag_layer_merge_down(&app->img, app->img.active_layer);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_TOGGLE_VIS:
        app->img.layers[app->img.active_layer].visible = !app->img.layers[app->img.active_layer].visible;
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_RASTERIZE:
        app->img.layers[app->img.active_layer].rasterized = 1;
        ag_strlcpy(app->status_msg, "Layer Rasterized (editable with paint tools)", sizeof(app->status_msg));
        app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_REVERT_RAST:
        if (app->img.layers[app->img.active_layer].type != AG_LAYER_RASTER) {
            app->img.layers[app->img.active_layer].rasterized = 0;
            ag_layer_rerender_procedural(&app->img.layers[app->img.active_layer]);
            ag_strlcpy(app->status_msg, "Reverted Rasterize (non-destructive restored)", sizeof(app->status_msg));
            app->dirty_composite = 1; app->dirty_render = 1;
        }
        break;
    case AG_CMD_LAYER_CYCLE_BLEND:
        app->img.layers[app->img.active_layer].blend =
            (AgBlendMode)((app->img.layers[app->img.active_layer].blend + 1) % AG_BLEND_COUNT);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_OPACITY_UP:
        app->img.layers[app->img.active_layer].opacity = ag_clamp(app->img.layers[app->img.active_layer].opacity + 25, 0, 255);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;
    case AG_CMD_LAYER_OPACITY_DN:
        app->img.layers[app->img.active_layer].opacity = ag_clamp(app->img.layers[app->img.active_layer].opacity - 25, 0, 255);
        app->dirty_composite = 1; app->dirty_render = 1;
        break;

    /* Colors */
    case AG_CMD_COL_SWAP_FGBG: {
        uint32_t t = app->tool.fg_color;
        app->tool.fg_color = app->tool.bg_color;
        app->tool.bg_color = t;
        app->dirty_render = 1;
        break;
    }
    case AG_CMD_COL_RESET_FGBG:
        app->tool.fg_color = 0xFF000000U;
        app->tool.bg_color = 0xFFFFFFFFU;
        app->dirty_render = 1;
        break;
    case AG_CMD_COL_BRIGHT_UP:
    case AG_CMD_COL_BRIGHT_DN:
    case AG_CMD_COL_CONTRAST_UP:
    case AG_CMD_COL_VIBRANCE_UP:
    case AG_CMD_COL_INVERT:
    case AG_CMD_COL_DESATURATE:
    case AG_CMD_COL_AUTO_LEVELS:
    case AG_CMD_COL_SEPIA:
    case AG_CMD_COL_THRESHOLD:
        ag_apply_color_op(app, cmd);
        break;

    /* Filters */
    case AG_CMD_FLT_BLUR:
    case AG_CMD_FLT_SHARPEN:
    case AG_CMD_FLT_EMBOSS:
    case AG_CMD_FLT_EDGE:
    case AG_CMD_FLT_POSTERIZE:
    case AG_CMD_FLT_PIXELIZE:
    case AG_CMD_FLT_NOISE:
    case AG_CMD_FLT_VIGNETTE:
    case AG_CMD_FLT_DROP_SHADOW:
    case AG_CMD_FLT_NDE_TOGGLE:
    case AG_CMD_FLT_NDE_CLEAR:
        ag_apply_filter_cmd(app, cmd);
        break;

    /* Ribbon Tabs */
    case AG_CMD_TAB_FILE:    app->ribbon_tab = AG_TAB_FILE;    app->dirty_render = 1; break;
    case AG_CMD_TAB_PAINT:   app->ribbon_tab = AG_TAB_PAINT;   app->dirty_render = 1; break;
    case AG_CMD_TAB_SELECT:  app->ribbon_tab = AG_TAB_SELECT;  app->dirty_render = 1; break;
    case AG_CMD_TAB_LAYERS:  app->ribbon_tab = AG_TAB_LAYERS;  app->dirty_render = 1; break;
    case AG_CMD_TAB_FILTERS: app->ribbon_tab = AG_TAB_FILTERS; app->dirty_render = 1; break;

    /* ARexx */
    case AG_CMD_AREXX_RUN:
        ag_strlcpy(path, "Rexx/demo.rexx", sizeof(path));
        if (app->plat_file_req && app->plat_file_req(app, "Run ARexx Script (.rexx)", 0, path, sizeof(path))) {
            ag_arexx_run_file(app, path, reply, sizeof(reply));
        } else {
            ag_arexx_run_macro(app, 1);
        }
        break;
    case AG_CMD_AREXX_M1: ag_arexx_run_macro(app, 1); break;
    case AG_CMD_AREXX_M2: ag_arexx_run_macro(app, 2); break;
    case AG_CMD_AREXX_M3: ag_arexx_run_macro(app, 3); break;
    case AG_CMD_AREXX_M4: ag_arexx_run_macro(app, 4); break;
    default:
        break;
    }

    if (app->plat_sync_chrome) app->plat_sync_chrome(app);
}

/* ---- Interactive Mouse & Keyboard Handling ---- */

void ag_handle_mouse_down(AgApp *app, int mx, int my, int btn, int dbl, uint32_t mods)
{
    int cx = 0, cy = 0;
    (void)dbl;
    if (!app) return;

    /* Ribbon Tabs (with 16x16 icon widths) */
    if (app->opts.show_ribbon && pt_in(app->rc_ribbon_tabs, mx, my)) {
        static const int tab_w[AG_TAB_COUNT] = { 122, 130, 146, 154, 138 };
        int x = 4, i;
        for (i = 0; i < AG_TAB_COUNT; i++) {
            if (mx >= x && mx < x + tab_w[i]) {
                app->ribbon_tab = (AgRibbonTab)i;
                app->dirty_render = 1;
                return;
            }
            x += tab_w[i] + 2;
        }
        return;
    }

    /* Ribbon Icon+Text Buttons */
    if (app->opts.show_ribbon && pt_in(app->rc_ribbon_bar, mx, my)) {
        static const int cmds_file[]   = { AG_CMD_NEW, AG_CMD_OPEN, AG_CMD_SAVE_XCF, AG_CMD_SAVE_AS, AG_CMD_IMPORT_DT, AG_CMD_EXPORT_PNG, AG_CMD_EXPORT_ILBM, AG_CMD_CUT, AG_CMD_COPY, AG_CMD_PASTE, AG_CMD_CLIP_UNIT_CYCLE, AG_CMD_UNDO, AG_CMD_REDO, AG_CMD_TOGGLE_ENHANCED_SCALE, AG_CMD_AREXX_RUN, AG_CMD_TOGGLE_GRID };
        static const int cmds_paint[]  = { AG_CMD_TOOL_BASE+AG_TOOL_BRUSH, AG_CMD_TOOL_BASE+AG_TOOL_PENCIL, AG_CMD_TOOL_BASE+AG_TOOL_AIRBRUSH, AG_CMD_TOOL_BASE+AG_TOOL_ERASER, AG_CMD_TOOL_BASE+AG_TOOL_BUCKET, AG_CMD_TOOL_BASE+AG_TOOL_GRADIENT, AG_CMD_TOOL_BASE+AG_TOOL_CLONE, AG_CMD_TOOL_BASE+AG_TOOL_SMUDGE, AG_CMD_TOOL_BASE+AG_TOOL_DODGE, AG_CMD_TOOL_BASE+AG_TOOL_PATH, AG_CMD_TOOL_BASE+AG_TOOL_TEXT, AG_CMD_TOOL_BASE+AG_TOOL_EYEDROP, AG_CMD_COL_SWAP_FGBG, AG_CMD_AREXX_M3 };
        static const int cmds_select[] = { AG_CMD_TOOL_BASE+AG_TOOL_RECT_SEL, AG_CMD_TOOL_BASE+AG_TOOL_ELLIPSE_SEL, AG_CMD_TOOL_BASE+AG_TOOL_LASSO_SEL, AG_CMD_TOOL_BASE+AG_TOOL_WAND_SEL, AG_CMD_SEL_ALL, AG_CMD_SEL_NONE, AG_CMD_SEL_INVERT, AG_CMD_EXPORT_DT_SEL, AG_CMD_TOOL_BASE+AG_TOOL_CROP, AG_CMD_TOOL_BASE+AG_TOOL_MOVE, AG_CMD_IMG_FLIP_H, AG_CMD_IMG_FLIP_V, AG_CMD_IMG_ROTATE_CW, AG_CMD_IMG_SCALE_HALF };
        static const int cmds_layers[] = { AG_CMD_LAYER_NEW, AG_CMD_LAYER_NEW_VECTOR, AG_CMD_LAYER_NEW_TEXT, AG_CMD_LAYER_DUP, AG_CMD_LAYER_DEL, AG_CMD_LAYER_RASTERIZE, AG_CMD_IMG_FLATTEN, AG_CMD_COL_BRIGHT_UP, AG_CMD_COL_CONTRAST_UP, AG_CMD_COL_VIBRANCE_UP, AG_CMD_COL_INVERT, AG_CMD_COL_DESATURATE, AG_CMD_COL_AUTO_LEVELS };
        static const int cmds_flt[]    = { AG_CMD_FLT_BLUR, AG_CMD_FLT_SHARPEN, AG_CMD_FLT_EMBOSS, AG_CMD_FLT_EDGE, AG_CMD_FLT_POSTERIZE, AG_CMD_FLT_PIXELIZE, AG_CMD_FLT_NOISE, AG_CMD_COL_SEPIA, AG_CMD_FLT_VIGNETTE, AG_CMD_FLT_DROP_SHADOW, AG_CMD_FLT_NDE_TOGGLE, AG_CMD_FLT_NDE_CLEAR, AG_CMD_AREXX_M1 };
        const int *arr = cmds_paint;
        int cnt = 14;
        int idx = (mx - 4) / 57;
        if (app->ribbon_tab == AG_TAB_FILE)        { arr = cmds_file;   cnt = 16; }
        else if (app->ribbon_tab == AG_TAB_SELECT) { arr = cmds_select; cnt = 14; }
        else if (app->ribbon_tab == AG_TAB_LAYERS) { arr = cmds_layers; cnt = 13; }
        else if (app->ribbon_tab == AG_TAB_FILTERS){ arr = cmds_flt;    cnt = 13; }
        if (idx >= 0 && idx < cnt) ag_exec_cmd(app, arr[idx]);
        return;
    }

    /* Status bar scaling, DPI & zoom controls */
    if (pt_in(app->rc_status_bar, mx, my)) {
        int sx = app->rc_status_bar.w - 284;
        int zx = app->rc_status_bar.w - 160;
        if (mx >= sx && mx < sx + 58)            ag_exec_cmd(app, AG_CMD_TOGGLE_ENHANCED_SCALE);
        else if (mx >= sx + 62 && mx < sx + 114) ag_exec_cmd(app, AG_CMD_DPI_CYCLE);
        else if (mx >= zx && mx < zx + 22)       ag_exec_cmd(app, AG_CMD_ZOOM_OUT);
        else if (mx >= zx + 25 && mx < zx + 73)  ag_exec_cmd(app, AG_CMD_ZOOM_100);
        else if (mx >= zx + 76 && mx < zx + 98)  ag_exec_cmd(app, AG_CMD_ZOOM_IN);
        else if (mx >= zx + 102 && mx < zx + 150)ag_exec_cmd(app, AG_CMD_ZOOM_FIT);
        return;
    }

    /* Left Dock: Toolbox & Tool Options */
    if (app->opts.show_docks && pt_in(app->rc_toolbox, mx, my)) {
        int cols = app->rc_left_dock.w < 156 ? 3 : 4;
        int bw = app->rc_left_dock.w < 156 ? 36 : 34;
        int bh = 24;
        int swy = app->rc_toolbox.y + app->rc_toolbox.h - 42;
        if (my >= swy) {
            int swx = app->rc_toolbox.x + 12;
            if (mx >= swx + 50 && mx < swx + 96) {
                if (my < swy + 18) ag_exec_cmd(app, AG_CMD_COL_SWAP_FGBG);
                else ag_exec_cmd(app, AG_CMD_COL_RESET_FGBG);
            }
            return;
        }
        {
            int col = (mx - (app->rc_toolbox.x + 8)) / (bw + 4);
            int row = (my - (app->rc_toolbox.y + 22)) / (bh + 3);
            int tid = row * cols + col;
            if (col >= 0 && col < cols && row >= 0 && tid >= 0 && tid < AG_TOOL_COUNT) {
                ag_exec_cmd(app, AG_CMD_TOOL_BASE + tid);
            }
        }
        return;
    }

    if (app->opts.show_docks && pt_in(app->rc_toolopts, mx, my)) {
        int oy = app->rc_toolopts.y;
        int ox = app->rc_toolopts.x + 6;
        int ow = app->rc_toolopts.w - 14;
        int rel = ag_clamp(mx - ox, 0, ow);
        if (my >= oy + 24 && my < oy + 42) {
            app->tool.paint_mode = (AgBlendMode)((app->tool.paint_mode + 1) % AG_BLEND_COUNT);
        } else if (my >= oy + 48 && my < oy + 64) {
            app->tool.opacity = ag_clamp((rel * 100) / ow, 1, 100);
        } else if (my >= oy + 70 && my < oy + 86) {
            app->tool.brush_size = ag_clamp((rel * 64) / ow, 1, 64);
        } else if (my >= oy + 92 && my < oy + 108) {
            app->tool.hardness = ag_clamp((rel * 100) / ow, 0, 100);
        } else if (my >= oy + 114 && my < oy + 130) {
            app->tool.tolerance = ag_clamp((rel * 255) / ow, 0, 255);
        } else if (my >= oy + 138 && my < oy + 156) {
            app->tool.brush_shape = (AgBrushShape)((app->tool.brush_shape + 1) % AG_BRUSH_COUNT);
        }
        app->dirty_render = 1;
        return;
    }

    /* Right Dock: Upper */
    if (app->opts.show_docks && pt_in(app->rc_upper_dock, mx, my)) {
        int rx = app->rc_upper_dock.x, uy = app->rc_upper_dock.y;
        int rw = app->rc_upper_dock.w, uh = app->rc_upper_dock.h;
        if (my < uy + 21) {
            int t = ((mx - rx) * 4) / rw;
            app->upper_dock = (AgUpperDockTab)ag_clamp(t, 0, 3);
            app->dirty_render = 1;
            return;
        }
        if (app->upper_dock == AG_DOCK_LAYERS) {
            if (my >= uy + 24 && my < uy + 40) {
                ag_exec_cmd(app, AG_CMD_LAYER_CYCLE_BLEND);
            } else if (my >= uy + 44 && my < uy + 60) {
                int rel = ag_clamp(mx - (rx + 6), 0, rw - 12);
                app->img.layers[app->img.active_layer].opacity = (rel * 255) / (rw - 12);
                app->dirty_composite = 1; app->dirty_render = 1;
            } else if (my >= uy + uh - 22) {
                static const int lcmds[6] = {
                    AG_CMD_LAYER_NEW, AG_CMD_LAYER_NEW_VECTOR, AG_CMD_LAYER_NEW_TEXT,
                    AG_CMD_LAYER_DUP, AG_CMD_LAYER_UP, AG_CMD_LAYER_DEL
                };
                int bi = ((mx - (rx + 4)) * 6) / (rw - 8);
                if (bi >= 0 && bi < 6) ag_exec_cmd(app, lcmds[bi]);
            } else if (my >= uy + 64) {
                int row = (my - (uy + 64)) / 26;
                int li = app->img.layer_count - 1 - row;
                if (li >= 0 && li < app->img.layer_count) {
                    if (mx >= rx + 7 && mx < rx + 24) {
                        app->img.layers[li].visible = !app->img.layers[li].visible;
                        app->dirty_composite = 1;
                    } else if (mods & AG_MOD_SHIFT) {
                        if (app->img.sel_layers_mask == 0)
                            app->img.sel_layers_mask = (1U << app->img.active_layer);
                        app->img.sel_layers_mask ^= (1U << li);
                        if (app->img.sel_layers_mask == 0)
                            app->img.sel_layers_mask = (1U << li);
                        app->img.active_layer = li;
                    } else {
                        app->img.active_layer = li;
                        app->img.sel_layers_mask = (1U << li);
                    }
                    app->dirty_render = 1;
                }
            }
        } else if (app->upper_dock == AG_DOCK_CHANNELS) {
            int ch = (my - (uy + 26)) / 28;
            if (ch >= 0 && ch < 4) {
                app->img.chan_vis[ch] = !app->img.chan_vis[ch];
                app->dirty_composite = 1; app->dirty_render = 1;
            }
        } else if (app->upper_dock == AG_DOCK_HISTORY) {
            int hi = (my - (uy + 26)) / 18;
            if (hi >= 0 && hi < app->undo_count) ag_undo_jump(app, hi + 1);
        }
        return;
    }

    /* Right Dock: Lower */
    if (app->opts.show_docks && pt_in(app->rc_lower_dock, mx, my)) {
        int rx = app->rc_lower_dock.x, ly = app->rc_lower_dock.y, rw = app->rc_lower_dock.w;
        if (my < ly + 21) {
            int t = ((mx - rx) * 4) / rw;
            app->lower_dock = (AgLowerDockTab)ag_clamp(t, 0, 3);
            app->dirty_render = 1;
            return;
        }
        if (app->lower_dock == AG_LDOCK_COLORS) {
            int rel = ag_clamp(mx - (rx + 8), 0, rw - 16);
            int val = (rel * 255) / (rw - 16);
            uint32_t c = app->tool.fg_color;
            if (my >= ly + 28 && my < ly + 44)      c = (c & 0xFF00FFFFU) | ((uint32_t)val << 16);
            else if (my >= ly + 50 && my < ly + 66) c = (c & 0xFFFF00FFU) | ((uint32_t)val << 8);
            else if (my >= ly + 72 && my < ly + 88) c = (c & 0xFFFFFF00U) | (uint32_t)val;
            app->tool.fg_color = c;
            app->dirty_render = 1;
        } else if (app->lower_dock == AG_LDOCK_BRUSHES) {
            int col = (mx - (rx + 8)) / 50;
            int row = (my - (ly + 28)) / 44;
            int bi = row * 4 + col;
            if (col >= 0 && col < 4 && row >= 0 && bi >= 0 && bi < AG_BRUSH_COUNT) {
                app->tool.brush_shape = (AgBrushShape)bi;
                app->dirty_render = 1;
            }
        } else if (app->lower_dock == AG_LDOCK_SWATCHES) {
            int col = (mx - (rx + 8)) / 25;
            int row = (my - (ly + 28)) / 25;
            int si = row * 8 + col;
            if (col >= 0 && col < 8 && row >= 0 && si >= 0 && si < AG_PALETTE_SIZE) {
                if (btn == 1 || (mods & AG_MOD_SHIFT)) app->tool.bg_color = app->palette[si];
                else app->tool.fg_color = app->palette[si];
                app->dirty_render = 1;
            }
        }
        return;
    }

    /* Canvas Interaction */
    if (screen_to_canvas(app, mx, my, &cx, &cy)) {
        app->cursor_cx = cx; app->cursor_cy = cy;
        app->drag_start_cx = cx; app->drag_start_cy = cy;
        app->drag_last_cx = cx;  app->drag_last_cy = cy;
        app->dragging = 1;

        switch (app->tool.active_tool) {
        case AG_TOOL_EYEDROP:
            if (cx >= 0 && cy >= 0 && cx < app->img.w && cy < app->img.h) {
                uint32_t picked = app->img.composite[(size_t)cy * (size_t)app->img.w + (size_t)cx];
                if (mods & AG_MOD_SHIFT) app->tool.bg_color = picked | 0xFF000000U;
                else app->tool.fg_color = picked | 0xFF000000U;
                app->dirty_render = 1;
            }
            app->dragging = 0;
            break;
        case AG_TOOL_ZOOM:
            ag_exec_cmd(app, (mods & AG_MOD_SHIFT) ? AG_CMD_ZOOM_OUT : AG_CMD_ZOOM_IN);
            app->dragging = 0;
            break;
        case AG_TOOL_BUCKET:
            ag_undo_push(app, "Bucket Fill");
            ag_paint_bucket(app, cx, cy, app->tool.fg_color);
            app->dragging = 0;
            break;
        case AG_TOOL_WAND_SEL:
            ag_sel_wand(&app->img, cx, cy, app->tool.tolerance);
            app->dirty_render = 1;
            app->dragging = 0;
            break;
        case AG_TOOL_CLONE:
            if (mods & AG_MOD_CTRL) {
                app->tool.clone_src_x = cx;
                app->tool.clone_src_y = cy;
                app->tool.clone_set = 1;
                snprintf(app->status_msg, sizeof(app->status_msg), "Clone source set (%d,%d)", cx, cy);
                app->dragging = 0; app->dirty_render = 1;
                break;
            }
            /* fallthrough */
        case AG_TOOL_BRUSH:
        case AG_TOOL_PENCIL:
        case AG_TOOL_AIRBRUSH:
        case AG_TOOL_ERASER:
        case AG_TOOL_SMUDGE:
        case AG_TOOL_DODGE:
            ag_undo_push(app, ag_tool_name(app->tool.active_tool));
            ag_paint_dab(app, cx, cy);
            app->drag_mode = 1;
            break;
        case AG_TOOL_MOVE: {
            int hit = -1;
            for (int li = app->img.layer_count - 1; li >= 0; li--) {
                AgLayer *ly = &app->img.layers[li];
                if (!ly->visible || !ly->pixels) continue;
                int lx = cx - ly->offset_x;
                int ly_y = cy - ly->offset_y;
                if (lx >= 0 && lx < ly->w && ly_y >= 0 && ly_y < ly->h) {
                    uint32_t px = ly->pixels[(size_t)ly_y * (size_t)ly->w + (size_t)lx];
                    if ((px >> 24) > 16U) { hit = li; break; }
                }
            }
            if (hit >= 0) {
                if (mods & AG_MOD_SHIFT) {
                    if (app->img.sel_layers_mask == 0)
                        app->img.sel_layers_mask = (1U << app->img.active_layer);
                    app->img.sel_layers_mask ^= (1U << hit);
                    if (app->img.sel_layers_mask == 0)
                        app->img.sel_layers_mask = (1U << hit);
                    app->img.active_layer = hit;
                } else {
                    if (!(app->img.sel_layers_mask & (1U << hit)))
                        app->img.sel_layers_mask = (1U << hit);
                    app->img.active_layer = hit;
                }
            }
            app->dirty_render = 1;
            app->drag_mode = 3;
            break;
        }
        case AG_TOOL_RECT_SEL:
        case AG_TOOL_ELLIPSE_SEL:
        case AG_TOOL_LASSO_SEL:
        case AG_TOOL_CROP:
        case AG_TOOL_GRADIENT:
        case AG_TOOL_PATH:
            app->drag_mode = 2;
            break;
        case AG_TOOL_TEXT:
            ag_layer_add_text(&app->img, "Text Layer", "AmiGimp 3.2", cx, cy, 2, app->tool.fg_color);
            app->dirty_composite = 1; app->dirty_render = 1;
            app->dragging = 0;
            break;
        default:
            break;
        }
    }
}

void ag_handle_mouse_move(AgApp *app, int mx, int my, uint32_t mods)
{
    int cx = 0, cy = 0;
    (void)mods;
    if (!app) return;
    app->cursor_in_canvas = screen_to_canvas(app, mx, my, &cx, &cy);
    app->cursor_cx = cx;
    app->cursor_cy = cy;

    extern int ag_set_hover_pos(int mx, int my);
    if (ag_set_hover_pos(mx, my)) app->dirty_render = 1;
    if (!app->dragging) return;

    if (app->drag_mode == 1) {
        ag_paint_stroke(app, app->drag_last_cx, app->drag_last_cy, cx, cy);
        app->drag_last_cx = cx;
        app->drag_last_cy = cy;
    } else if (app->drag_mode == 3 && app->img.layer_count > 0) {
        int dcx = cx - app->drag_last_cx;
        int dcy = cy - app->drag_last_cy;
        uint32_t mask = app->img.sel_layers_mask ? app->img.sel_layers_mask : (1U << app->img.active_layer);
        for (int li = 0; li < app->img.layer_count; li++) {
            if ((mask & (1U << li)) && !app->img.layers[li].locked) {
                app->img.layers[li].offset_x += dcx;
                app->img.layers[li].offset_y += dcy;
            }
        }
        app->drag_last_cx = cx;
        app->drag_last_cy = cy;
        app->dirty_composite = 1;
        app->dirty_render = 1;
    }
}

void ag_handle_mouse_up(AgApp *app, int mx, int my, int btn)
{
    int cx = 0, cy = 0;
    (void)btn;
    if (!app || !app->dragging) return;
    screen_to_canvas(app, mx, my, &cx, &cy);

    if (app->drag_mode == 2) {
        if (app->tool.active_tool == AG_TOOL_RECT_SEL || app->tool.active_tool == AG_TOOL_LASSO_SEL) {
            ag_sel_rect(&app->img, app->drag_start_cx, app->drag_start_cy, cx, cy);
        } else if (app->tool.active_tool == AG_TOOL_ELLIPSE_SEL) {
            ag_sel_ellipse(&app->img, app->drag_start_cx, app->drag_start_cy, cx, cy);
        } else if (app->tool.active_tool == AG_TOOL_CROP) {
            if (ag_img_crop(&app->img, app->drag_start_cx, app->drag_start_cy, cx, cy)) {
                ag_undo_clear(app);
                app->dirty_composite = 1;
            }
        } else if (app->tool.active_tool == AG_TOOL_GRADIENT) {
            ag_undo_push(app, "Gradient");
            ag_paint_gradient(app, app->drag_start_cx, app->drag_start_cy, cx, cy);
        } else if (app->tool.active_tool == AG_TOOL_PATH) {
            ag_layer_add_vector(&app->img, "Vector Path", AG_VEC_RECT,
                                app->drag_start_cx, app->drag_start_cy, cx, cy,
                                app->tool.fg_color, 0x66000000U | (app->tool.bg_color & 0x00FFFFFFU), 3);
            app->dirty_composite = 1;
        }
        app->dirty_render = 1;
    }

    app->dragging = 0;
    app->drag_mode = 0;
}

void ag_handle_key(AgApp *app, int special_key, char ch, uint32_t mods)
{
    if (!app) return;
    if (special_key == AG_KEY_TAB) {
        ag_exec_cmd(app, AG_CMD_TOGGLE_DOCKS);
        return;
    }
    if (special_key == AG_KEY_DELETE) {
        ag_exec_cmd(app, AG_CMD_CLEAR);
        return;
    }
    if (special_key == AG_KEY_ESC) {
        ag_exec_cmd(app, AG_CMD_SEL_NONE);
        return;
    }

    if ((mods & (AG_MOD_CTRL | AG_MOD_AMIGA)) == 0) {
        switch (ch) {
        case 'm': case 'M': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_MOVE); break;
        case 'r': case 'R': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_RECT_SEL); break;
        case 'e': case 'E': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_ELLIPSE_SEL); break;
        case 'f': case 'F': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_LASSO_SEL); break;
        case 'u': case 'U': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_WAND_SEL); break;
        case 'o': case 'O': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_EYEDROP); break;
        case 'b': case 'B': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_PATH); break;
        case 'p': case 'P': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_BRUSH); break;
        case 'n': case 'N': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_PENCIL); break;
        case 'a': case 'A': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_AIRBRUSH); break;
        case 'g': case 'G': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_GRADIENT); break;
        case 't': case 'T': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_TEXT); break;
        case 'c': case 'C': ag_exec_cmd(app, AG_CMD_TOOL_BASE + AG_TOOL_CLONE); break;
        case 'x': case 'X': ag_exec_cmd(app, AG_CMD_COL_SWAP_FGBG); break;
        case 'd': case 'D': ag_exec_cmd(app, AG_CMD_COL_RESET_FGBG); break;
        case '+': case '=': ag_exec_cmd(app, AG_CMD_ZOOM_IN); break;
        case '-':           ag_exec_cmd(app, AG_CMD_ZOOM_OUT); break;
        case '1':           ag_exec_cmd(app, AG_CMD_ZOOM_100); break;
        case '[':
            app->tool.brush_size = ag_clamp(app->tool.brush_size - 2, 1, 64);
            app->dirty_render = 1;
            break;
        case ']':
            app->tool.brush_size = ag_clamp(app->tool.brush_size + 2, 1, 64);
            app->dirty_render = 1;
            break;
        default:
            break;
        }
    } else {
        if (ch == 'z' || ch == 'Z') ag_exec_cmd(app, AG_CMD_UNDO);
        else if (ch == 'y' || ch == 'Y') ag_exec_cmd(app, AG_CMD_REDO);
        else if (ch == 's' || ch == 'S') ag_exec_cmd(app, AG_CMD_SAVE_XCF);
        else if (ch == 'q' || ch == 'Q') ag_exec_cmd(app, AG_CMD_QUIT);
    }
}
