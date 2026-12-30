#include "ag.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_layers_and_gimp32_non_destructive(void)
{
    AgApp *app = (AgApp *)malloc(sizeof(AgApp));
    int vidx, tidx;
    assert(app != NULL);
    ag_app_init(app);

    assert(app->img.w == 480 && app->img.h == 320);
    assert(app->img.layer_count >= 4);

    vidx = ag_layer_add_vector(&app->img, "TestVec", AG_VEC_RECT, 10, 10, 80, 60, 0xFFFF0000U, 0xFF00FF00U, 2);
    assert(vidx >= 0);
    assert(app->img.layers[vidx].type == AG_LAYER_VECTOR);
    assert(app->img.layers[vidx].rasterized == 0);
    assert(app->img.layers[vidx].pixels[30 * 480 + 30] == 0xFF00FF00U);

    app->img.active_layer = vidx;
    ag_exec_cmd(app, AG_CMD_FLT_BLUR);
    assert(app->img.layers[vidx].nde_filter == AG_NDE_BLUR);
    assert(app->img.layers[vidx].nde_enabled == 1);

    ag_exec_cmd(app, AG_CMD_LAYER_RASTERIZE);
    assert(app->img.layers[vidx].rasterized == 1);
    ag_exec_cmd(app, AG_CMD_LAYER_REVERT_RAST);
    assert(app->img.layers[vidx].rasterized == 0);

    tidx = ag_layer_add_text(&app->img, "TestTxt", "HELLO", 20, 20, 2, 0xFFFFFFFFU);
    assert(tidx >= 0);
    assert(app->img.layers[tidx].type == AG_LAYER_TEXT);

    ag_img_composite(&app->img);
    ag_app_free(app);
    free(app);
    printf("[PASS] layers & GIMP 3.2 non-destructive workflow\n");
}

static void test_painting_overwrite_selection_undo(void)
{
    AgApp *app = (AgApp *)malloc(sizeof(AgApp));
    uint32_t before, after;
    assert(app != NULL);
    ag_app_init(app);

    app->img.active_layer = 0;
    app->tool.active_tool = AG_TOOL_BRUSH;
    app->tool.paint_mode  = AG_BLEND_OVERWRITE;
    app->tool.fg_color    = 0xFF112233U;
    app->tool.brush_size  = 10;

    before = app->img.layers[0].pixels[50 * 480 + 50];
    ag_undo_push(app, "Paint Stroke");
    ag_paint_stroke(app, 40, 50, 60, 50);
    after = app->img.layers[0].pixels[50 * 480 + 50];
    assert(after == 0xFF112233U);
    assert(after != before);

    assert(ag_undo_perform(app) == 1);
    assert(app->img.layers[0].pixels[50 * 480 + 50] == before);
    assert(ag_redo_perform(app) == 1);
    assert(app->img.layers[0].pixels[50 * 480 + 50] == after);

    ag_sel_rect(&app->img, 10, 10, 30, 30);
    assert(app->img.sel.active == 1);
    assert(app->img.sel.mask[20 * 480 + 20] == 255);
    assert(app->img.sel.mask[5 * 480 + 5] == 0);

    ag_app_free(app);
    free(app);
    printf("[PASS] painting, Overwrite mode, selection & undo/redo\n");
}

static void test_arexx_and_enhanced_scaling(void)
{
    AgApp *app = (AgApp *)malloc(sizeof(AgApp));
    char reply[256];
    assert(app != NULL);
    ag_app_init(app);

    /* ARexx queries & commands */
    assert(ag_arexx_exec(app, "GETWIDTH", reply, sizeof(reply)) == 0);
    assert(strcmp(reply, "480") == 0);
    assert(ag_arexx_exec(app, "SCALING NEAREST", reply, sizeof(reply)) == 0);
    assert(app->opts.enhanced_scaling == 0 && strcmp(reply, "NEAREST") == 0);
    assert(ag_arexx_exec(app, "SCALING SMOOTH", reply, sizeof(reply)) == 0);
    assert(app->opts.enhanced_scaling == 1 && strcmp(reply, "SMOOTH") == 0);
    assert(ag_arexx_exec(app, "DPI 120", reply, sizeof(reply)) == 0);
    assert(app->opts.screen_dpi == 120 && strcmp(reply, "120") == 0);
    assert(ag_arexx_exec(app, "ASPECT2X ON", reply, sizeof(reply)) == 0);
    assert(app->opts.aspect_2x == 1);
    assert(ag_arexx_exec(app, "ZOOM 150", reply, sizeof(reply)) == 0);
    assert(app->zoom_pct == 150);

    /* Render with 16.8 bilinear enhanced scaling + 2:1 aspect + 120 DPI */
    ag_render_app(app);
    assert(app->fb != NULL && app->fb_w == 1024 && app->fb_h == 680);

    /* Run ARexx script file */
    assert(ag_arexx_run_file(app, "support/Rexx/Demo_ARexx.rexx", reply, sizeof(reply)) == 0);

    ag_app_free(app);
    free(app);
    printf("[PASS] ARexx commands/scripts & enhanced 16.8 bilinear scaling\n");
}

static void test_full_clipboard_and_datatypes(void)
{
    AgApp *app = (AgApp *)malloc(sizeof(AgApp));
    AgImage loaded;
    uint32_t *argb = NULL;
    uint8_t *ilbm = NULL;
    size_t ilbm_len = 0;
    int w = 0, h = 0;
    int prev_layers;

    assert(app != NULL);
    ag_app_init(app);
    ag_plat_run(app); /* wire host clipboard hooks */
    ag_img_composite(&app->img);

    /* Full Clipboard: Copy Selection -> Paste as New Layer -> Copy Text Layer FTXT -> Paste Text */
    ag_sel_rect(&app->img, 20, 20, 99, 79);
    assert(ag_clip_copy(app, 1) == 1);
    assert(app->clip.w == 80 && app->clip.h == 60);
    prev_layers = app->img.layer_count;
    assert(ag_clip_paste(app, 0) == 1);
    assert(app->img.layer_count == prev_layers + 1);

    /* Copy Text Layer as IFF FTXT & Paste Text */
    ag_layer_add_text(&app->img, "ClipTxt", "AMIGA CLIP", 10, 10, 2, 0xFFFFFFFFU);
    assert(ag_clip_copy(app, 0) == 1);
    assert(app->clip.text && strcmp(app->clip.text, "AMIGA CLIP") == 0);
    assert(ag_clip_paste_text(app) == 1);

    /* DataTypes PNG round-trip (encode + pure-C RFC 1951 PNG decode!) */
    assert(ag_save_png(app->img.composite, app->img.w, app->img.h, "build/host/test_dt.png") == 1);
    assert(ag_dt_import_any(app, "build/host/test_dt.png") == 1);
    assert(app->img.w == 480 && app->img.h == 320);

    /* DataTypes Selection export + IFF FTXT export/import */
    ag_sel_rect(&app->img, 10, 10, 73, 57);
    assert(ag_dt_export_selection(app, "build/host/test_sel.ilbm") == 1);
    assert(ag_dt_export_ftxt(app, "build/host/test_txt.ftxt") == 1);
    assert(ag_dt_import_text(app, "build/host/test_txt.ftxt") == 1);

    /* XCF + ILBM + BMP + TGA round-trip */
    assert(ag_save_xcf(&app->img, "build/host/test.xcf") == 1);
    memset(&loaded, 0, sizeof(loaded));
    assert(ag_load_xcf(&loaded, "build/host/test.xcf") == 1);
    assert(loaded.w == app->img.w && loaded.h == app->img.h);
    ag_img_free(&loaded);

    assert(ag_ilbm_encode_24(app->img.composite, app->img.w, app->img.h, &ilbm, &ilbm_len) == 1);
    assert(ag_ilbm_decode(ilbm, ilbm_len, &argb, &w, &h) == 1);
    assert(w == app->img.w && h == app->img.h);
    free(argb); free(ilbm);

    ag_app_free(app);
    free(app);
    printf("[PASS] full IFF clipboard (ILBM/FTXT) & DataTypes PNG/ILBM/FTXT/Sel I/O\n");
}

int main(void)
{
    test_layers_and_gimp32_non_destructive();
    test_painting_overwrite_selection_undo();
    test_arexx_and_enhanced_scaling();
    test_full_clipboard_and_datatypes();
    printf("All AmiGimp 3.2.1 regression tests PASSED!\n");
    return 0;
}
