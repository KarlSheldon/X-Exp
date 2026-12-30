#ifdef __AMIGA__

#include "gfx.h"
#include "cgx_minimal.h"

#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <graphics/modeid.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct IntuitionBase *IntuitionBase = NULL;
struct GfxBase *GfxBase = NULL;
struct Library *CyberGfxBase = NULL;
struct Library *GadToolsBase = NULL;

typedef struct AbAmigaPlat {
    struct Screen *screen;
    struct Window *window;
    uint32_t *argb_buf;
    ULONG *palette32;
    int screen_w;
    int screen_h;
    int scale;
    int off_x;
    int off_y;
    int has_menu;
    APTR vi;
    struct Menu *menu_strip;
} AbAmigaPlat;

/* Intuition GadTools pull-down menu strip for AmigaBasic IDE (RTG & AGA) */
static struct NewMenu ide_newmenu[] = {
    { NM_TITLE, (STRPTR)"Project",      0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"New",          (STRPTR)"N", 0, 0, (APTR)101 },
    { NM_ITEM,  (STRPTR)"Open...",      (STRPTR)"O", 0, 0, (APTR)102 },
    { NM_ITEM,  (STRPTR)"Save",         (STRPTR)"S", 0, 0, (APTR)103 },
    { NM_ITEM,  (STRPTR)"Save As...",   0,           0, 0, (APTR)104 },
    { NM_ITEM,  NM_BARLABEL,            0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Quit",         (STRPTR)"Q", 0, 0, (APTR)109 },

    { NM_TITLE, (STRPTR)"Edit",         0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Cut Line",     (STRPTR)"X", 0, 0, (APTR)201 },
    { NM_ITEM,  (STRPTR)"Copy Line",    (STRPTR)"C", 0, 0, (APTR)202 },
    { NM_ITEM,  (STRPTR)"Paste",        (STRPTR)"V", 0, 0, (APTR)203 },
    { NM_ITEM,  (STRPTR)"Clear Line",   0,           0, 0, (APTR)205 },

    { NM_TITLE, (STRPTR)"Search",       0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Find...",      (STRPTR)"F", 0, 0, (APTR)204 },
    { NM_ITEM,  (STRPTR)"Find Next",    (STRPTR)"G", 0, 0, (APTR)206 },

    { NM_TITLE, (STRPTR)"Run",          0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Start (F5)",   (STRPTR)"R", 0, 0, (APTR)301 },
    { NM_ITEM,  (STRPTR)"Step (F8)",    0,           0, 0, (APTR)302 },
    { NM_ITEM,  (STRPTR)"Continue",     0,           0, 0, (APTR)307 },
    { NM_ITEM,  (STRPTR)"Stop",         0,           0, 0, (APTR)303 },
    { NM_ITEM,  (STRPTR)"Toggle Break", (STRPTR)"B", 0, 0, (APTR)304 },
    { NM_ITEM,  (STRPTR)"Check Syntax", 0,           0, 0, (APTR)308 },

    { NM_TITLE, (STRPTR)"Windows",      0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Variables (F6)", 0, 0, 0, (APTR)305 },
    { NM_ITEM,  (STRPTR)"Output (F10)",   0, 0, 0, (APTR)306 },
    { NM_ITEM,  (STRPTR)"Online Help (F1)", 0, 0, 0, (APTR)501 },
    { NM_ITEM,  (STRPTR)"Help Index",       0, 0, 0, (APTR)503 },
    { NM_ITEM,  (STRPTR)"About",            0, 0, 0, (APTR)502 },

    { NM_TITLE, (STRPTR)"Display",      0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Cycle Theme",  0, 0, 0, (APTR)402 },
    { NM_ITEM,  (STRPTR)"RTG/AGA Info", 0, 0, 0, (APTR)401 },

    { NM_TITLE, (STRPTR)"GitHub",       0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Configure...", (STRPTR)"K", 0, 0, (APTR)601 },
    { NM_ITEM,  (STRPTR)"Browse/Pull...", (STRPTR)"G", 0, 0, (APTR)602 },
    { NM_ITEM,  (STRPTR)"Push/Commit...", (STRPTR)"P", 0, 0, (APTR)603 },
    { NM_ITEM,  NM_BARLABEL,            0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Test Conn",    0, 0, 0, (APTR)604 },
    { NM_ITEM,  (STRPTR)"Status",       0, 0, 0, (APTR)605 },

    { NM_END, NULL, 0, 0, 0, 0 }
};

static int open_libs(int need_rtg, char *errbuf, size_t errcap)
{
    if (!GfxBase) {
        GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 40);
    }
    if (!IntuitionBase) {
        IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    }
    if (!GfxBase || !IntuitionBase) {
        if (errbuf && errcap) {
            snprintf(errbuf, errcap, "AmigaOS 3.1 graphics.library v40 and intuition.library v39 required");
        }
        return 0;
    }
    if (need_rtg) {
        if (!CyberGfxBase) {
            CyberGfxBase = OpenLibrary((CONST_STRPTR)CYBERGFXNAME, 40);
        }
        if (!CyberGfxBase) {
            if (errbuf && errcap) {
                snprintf(errbuf, errcap, "RTG requires cybergraphics.library v40 or newer");
            }
            return 0;
        }
    }
    return 1;
}

static void close_libs(void)
{
    if (GadToolsBase) {
        CloseLibrary(GadToolsBase);
        GadToolsBase = NULL;
    }
    if (CyberGfxBase) {
        CloseLibrary(CyberGfxBase);
        CyberGfxBase = NULL;
    }
    if (IntuitionBase) {
        CloseLibrary((struct Library *)IntuitionBase);
        IntuitionBase = NULL;
    }
    if (GfxBase) {
        CloseLibrary((struct Library *)GfxBase);
        GfxBase = NULL;
    }
}

static void attach_ide_menus(AbAmigaPlat *plat)
{
    if (!plat || !plat->screen || !plat->window) return;
    if (!GadToolsBase) {
        GadToolsBase = OpenLibrary((CONST_STRPTR)"gadtools.library", 37);
    }
    if (!GadToolsBase) {
        plat->window->Flags |= WFLG_RMBTRAP;
        return;
    }
    plat->vi = GetVisualInfoA(plat->screen, NULL);
    if (!plat->vi) {
        plat->window->Flags |= WFLG_RMBTRAP;
        return;
    }
    plat->menu_strip = CreateMenusA(ide_newmenu, NULL);
    if (!plat->menu_strip || !LayoutMenusA(plat->menu_strip, plat->vi, NULL)) {
        if (plat->menu_strip) {
            FreeMenus(plat->menu_strip);
            plat->menu_strip = NULL;
        }
        FreeVisualInfo(plat->vi);
        plat->vi = NULL;
        plat->window->Flags |= WFLG_RMBTRAP;
        return;
    }
    if (SetMenuStrip(plat->window, plat->menu_strip)) {
        plat->has_menu = 1;
    } else {
        FreeMenus(plat->menu_strip);
        plat->menu_strip = NULL;
        FreeVisualInfo(plat->vi);
        plat->vi = NULL;
        plat->window->Flags |= WFLG_RMBTRAP;
    }
}

static int try_open_rtg(GfxContext *g, AbAmigaPlat *plat, int req_w, int req_h,
                        int is_ide, const char *title, char *errbuf, size_t errcap)
{
    struct TagItem tags[4];
    ULONG mode = (ULONG)INVALID_ID;
    ULONG actual_w, actual_h, actual_d;
    static const ULONG try_depths[] = { 32, 24, 16, 0 };
    int i;
    int target_w = req_w > 0 ? req_w : 640;
    int target_h = req_h > 0 ? req_h : 480;

    if (!open_libs(1, errbuf, errcap)) return -1;

    for (i = 0; try_depths[i] != 0; ++i) {
        tags[0].ti_Tag = CYBRBIDTG_NominalWidth;
        tags[0].ti_Data = (ULONG)target_w;
        tags[1].ti_Tag = CYBRBIDTG_NominalHeight;
        tags[1].ti_Data = (ULONG)target_h;
        tags[2].ti_Tag = CYBRBIDTG_Depth;
        tags[2].ti_Data = try_depths[i];
        tags[3].ti_Tag = TAG_DONE;
        tags[3].ti_Data = 0;
        mode = ab_cgx_BestCModeIDTagList(CyberGfxBase, tags);
        if (mode != (ULONG)INVALID_ID) break;
    }
    if (mode == (ULONG)INVALID_ID && (target_w < 640 || target_h < 480)) {
        target_w = 640;
        target_h = 480;
        for (i = 0; try_depths[i] != 0; ++i) {
            tags[0].ti_Tag = CYBRBIDTG_NominalWidth;
            tags[0].ti_Data = (ULONG)target_w;
            tags[1].ti_Tag = CYBRBIDTG_NominalHeight;
            tags[1].ti_Data = (ULONG)target_h;
            tags[2].ti_Tag = CYBRBIDTG_Depth;
            tags[2].ti_Data = try_depths[i];
            tags[3].ti_Tag = TAG_DONE;
            tags[3].ti_Data = 0;
            mode = ab_cgx_BestCModeIDTagList(CyberGfxBase, tags);
            if (mode != (ULONG)INVALID_ID) break;
        }
    }
    if (mode == (ULONG)INVALID_ID) {
        if (errbuf && errcap) {
            snprintf(errbuf, errcap, "CyberGraphX found no 32/24/16-bit RTG mode for %dx%d", target_w, target_h);
        }
        return -1;
    }

    actual_w = ab_cgx_GetCyberIDAttr(CyberGfxBase, CYBRIDATTR_WIDTH, mode);
    actual_h = ab_cgx_GetCyberIDAttr(CyberGfxBase, CYBRIDATTR_HEIGHT, mode);
    actual_d = ab_cgx_GetCyberIDAttr(CyberGfxBase, CYBRIDATTR_DEPTH, mode);
    if (actual_w == 0 || actual_h == 0 || actual_d < 16 || actual_w * 4UL > 65535UL) {
        if (errbuf && errcap) {
            snprintf(errbuf, errcap, "CyberGraphX returned incompatible mode %lux%lux%lu",
                     (unsigned long)actual_w, (unsigned long)actual_h, (unsigned long)actual_d);
        }
        return -1;
    }

    plat->screen = OpenScreenTags(NULL,
        SA_Width, actual_w,
        SA_Height, actual_h,
        SA_Depth, actual_d,
        SA_DisplayID, mode,
        SA_Title, (ULONG)(title ? title : "AmigaBasic"),
        SA_Quiet, is_ide ? FALSE : TRUE,
        SA_ShowTitle, is_ide ? TRUE : FALSE,
        SA_AutoScroll, TRUE,
        TAG_DONE);
    if (!plat->screen) {
        if (errbuf && errcap) {
            snprintf(errbuf, errcap, "OpenScreenTags failed for RTG %lux%lux%lu",
                     (unsigned long)actual_w, (unsigned long)actual_h, (unsigned long)actual_d);
        }
        return -1;
    }

    plat->window = OpenWindowTags(NULL,
        WA_Left, 0,
        WA_Top, is_ide ? plat->screen->BarHeight + 1 : 0,
        WA_Width, actual_w,
        WA_Height, is_ide ? (actual_h - plat->screen->BarHeight - 1) : actual_h,
        WA_CustomScreen, (ULONG)plat->screen,
        WA_Borderless, TRUE,
        WA_Backdrop, TRUE,
        WA_Activate, TRUE,
        WA_RMBTrap, is_ide ? FALSE : TRUE,
        WA_NoCareRefresh, TRUE,
        WA_ReportMouse, TRUE,
        WA_IDCMP, IDCMP_RAWKEY | IDCMP_VANILLAKEY | IDCMP_MOUSEBUTTONS |
                  IDCMP_MOUSEMOVE | IDCMP_MENUPICK | IDCMP_CLOSEWINDOW,
        TAG_DONE);
    if (!plat->window) {
        CloseScreen(plat->screen);
        plat->screen = NULL;
        if (errbuf && errcap) snprintf(errbuf, errcap, "OpenWindowTags failed on RTG screen");
        return -1;
    }

    plat->screen_w = (int)actual_w;
    plat->screen_h = is_ide ? (int)(actual_h - plat->screen->BarHeight - 1) : (int)actual_h;
    plat->scale = 1;
    if (!is_ide && plat->screen_w >= g->width * 2 && plat->screen_h >= g->height * 2) {
        plat->scale = 2;
    }
    plat->off_x = (plat->screen_w - g->width * plat->scale) / 2;
    plat->off_y = (plat->screen_h - g->height * plat->scale) / 2;
    if (plat->off_x < 0) plat->off_x = 0;
    if (plat->off_y < 0) plat->off_y = 0;

    if (is_ide) {
        if (plat->screen_w != g->width || plat->screen_h != g->height) {
            gfx_resize(g, plat->screen_w, plat->screen_h, 8);
        }
        plat->off_x = 0;
        plat->off_y = 0;
        plat->scale = 1;
    }

    plat->argb_buf = (uint32_t *)malloc((size_t)(g->width * plat->scale) *
                                        (size_t)(g->height * plat->scale) * sizeof(uint32_t));
    if (!plat->argb_buf) {
        CloseWindow(plat->window); plat->window = NULL;
        CloseScreen(plat->screen); plat->screen = NULL;
        if (errbuf && errcap) snprintf(errbuf, errcap, "Out of memory allocating RTG ARGB buffer");
        return -1;
    }

    g->backend_active = GFX_DISPLAY_RTG;
    g->open = 1;
    g->is_ide = is_ide;
    snprintf(g->mode_desc, sizeof(g->mode_desc), "RTG %lux%lux%lu",
             (unsigned long)actual_w, (unsigned long)actual_h, (unsigned long)actual_d);
    if (is_ide) {
        attach_ide_menus(plat);
    }
    return 0;
}

static int try_open_aga(GfxContext *g, AbAmigaPlat *plat, int req_w, int req_h,
                        int req_d, int is_ide, const char *title,
                        char *errbuf, size_t errcap)
{
    ULONG mode_id;
    int depth = req_d > 0 ? req_d : 8;
    int w = req_w > 0 ? req_w : 640;
    int h = req_h > 0 ? req_h : (is_ide ? 512 : 256);

    if (!open_libs(0, errbuf, errcap)) return -1;

    if (depth < 4) depth = 4;
    if (depth > 8) depth = 8;

    if (w <= 320) {
        w = 320;
        h = (h <= 200) ? 200 : 256;
        mode_id = LORES_KEY;
    } else if (h <= 256) {
        w = 640;
        h = 256;
        mode_id = HIRES_KEY;
    } else {
        w = 640;
        h = 512;
        mode_id = HIRESLACE_KEY;
    }

    plat->palette32 = (ULONG *)calloc(256U * 3U + 2U, sizeof(ULONG));
    if (!plat->palette32) {
        if (errbuf && errcap) snprintf(errbuf, errcap, "Out of memory allocating AGA palette");
        return -1;
    }

    plat->screen = OpenScreenTags(NULL,
        SA_Width, (ULONG)w,
        SA_Height, (ULONG)h,
        SA_Depth, (ULONG)depth,
        SA_DisplayID, mode_id,
        SA_Title, (ULONG)(title ? title : "AmigaBasic"),
        SA_Quiet, is_ide ? FALSE : TRUE,
        SA_ShowTitle, is_ide ? TRUE : FALSE,
        SA_Interleaved, TRUE,
        SA_AutoScroll, TRUE,
        TAG_DONE);
    if (!plat->screen) {
        free(plat->palette32);
        plat->palette32 = NULL;
        if (errbuf && errcap) snprintf(errbuf, errcap, "OpenScreenTags failed for AGA %dx%dx%d", w, h, depth);
        return -1;
    }

    plat->window = OpenWindowTags(NULL,
        WA_Left, 0,
        WA_Top, is_ide ? plat->screen->BarHeight + 1 : 0,
        WA_Width, (ULONG)w,
        WA_Height, is_ide ? (ULONG)(h - plat->screen->BarHeight - 1) : (ULONG)h,
        WA_CustomScreen, (ULONG)plat->screen,
        WA_Borderless, TRUE,
        WA_Backdrop, TRUE,
        WA_Activate, TRUE,
        WA_RMBTrap, is_ide ? FALSE : TRUE,
        WA_NoCareRefresh, TRUE,
        WA_ReportMouse, TRUE,
        WA_IDCMP, IDCMP_RAWKEY | IDCMP_VANILLAKEY | IDCMP_MOUSEBUTTONS |
                  IDCMP_MOUSEMOVE | IDCMP_MENUPICK | IDCMP_CLOSEWINDOW,
        TAG_DONE);
    if (!plat->window) {
        CloseScreen(plat->screen); plat->screen = NULL;
        free(plat->palette32); plat->palette32 = NULL;
        if (errbuf && errcap) snprintf(errbuf, errcap, "OpenWindowTags failed on AGA screen");
        return -1;
    }

    plat->screen_w = w;
    plat->screen_h = is_ide ? (int)(h - plat->screen->BarHeight - 1) : h;
    if (g->width != plat->screen_w || g->height != plat->screen_h) {
        gfx_resize(g, plat->screen_w, plat->screen_h, depth);
    } else {
        g->depth = depth;
    }
    plat->scale = 1;
    plat->off_x = 0;
    plat->off_y = 0;
    g->backend_active = GFX_DISPLAY_AGA;
    g->open = 1;
    g->is_ide = is_ide;
    snprintf(g->mode_desc, sizeof(g->mode_desc), "AGA %dx%dx%d", w, h, depth);
    gfx_plat_sync_palette(g);
    if (is_ide) {
        attach_ide_menus(plat);
    }
    return 0;
}

int gfx_plat_open(GfxContext *g, int display_pref, int width, int height,
                  int depth, int is_ide, const char *title,
                  char *errbuf, size_t errcap)
{
    AbAmigaPlat *plat;
    int rc = -1;
    if (errbuf && errcap) errbuf[0] = '\0';
    plat = (AbAmigaPlat *)calloc(1, sizeof(AbAmigaPlat));
    if (!plat) {
        if (errbuf && errcap) snprintf(errbuf, errcap, "Out of memory");
        return -1;
    }
    g->platform = plat;

    if (display_pref == GFX_DISPLAY_RTG) {
        rc = try_open_rtg(g, plat, width, height, is_ide, title, errbuf, errcap);
    } else if (display_pref == GFX_DISPLAY_AGA) {
        rc = try_open_aga(g, plat, width, height, depth, is_ide, title, errbuf, errcap);
    } else {
        rc = try_open_rtg(g, plat, width, height, is_ide, title, errbuf, errcap);
        if (rc < 0) {
            if (CyberGfxBase) { CloseLibrary(CyberGfxBase); CyberGfxBase = NULL; }
            rc = try_open_aga(g, plat, width, height, depth, is_ide, title, errbuf, errcap);
        }
    }

    if (rc < 0) {
        free(plat->argb_buf);
        free(plat->palette32);
        free(plat);
        g->platform = NULL;
        close_libs();
        return -1;
    }
    return 0;
}

void gfx_plat_close(GfxContext *g)
{
    AbAmigaPlat *plat;
    if (!g) return;
    plat = (AbAmigaPlat *)g->platform;
    if (plat) {
        if (plat->window) {
            if (plat->has_menu) {
                ClearMenuStrip(plat->window);
                plat->has_menu = 0;
            }
            CloseWindow(plat->window);
            plat->window = NULL;
        }
        if (plat->menu_strip) {
            FreeMenus(plat->menu_strip);
            plat->menu_strip = NULL;
        }
        if (plat->vi) {
            FreeVisualInfo(plat->vi);
            plat->vi = NULL;
        }
        if (plat->screen) {
            CloseScreen(plat->screen);
            plat->screen = NULL;
        }
        free(plat->argb_buf);
        free(plat->palette32);
        free(plat);
        g->platform = NULL;
    }
    g->open = 0;
    close_libs();
}

void gfx_plat_sync_palette(GfxContext *g)
{
    AbAmigaPlat *plat;
    int i, count;
    if (!g || !g->platform) return;
    plat = (AbAmigaPlat *)g->platform;
    if (g->backend_active == GFX_DISPLAY_AGA && plat->screen && plat->palette32) {
        count = 1 << (g->depth > 8 ? 8 : g->depth);
        if (count > 256) count = 256;
        plat->palette32[0] = ((ULONG)count << 16);
        for (i = 0; i < count; ++i) {
            uint32_t c = g->palette_argb[i];
            ULONG r = (c >> 16) & 0xffUL;
            ULONG gr = (c >> 8) & 0xffUL;
            ULONG b = c & 0xffUL;
            plat->palette32[1 + i * 3]     = r * 0x01010101UL;
            plat->palette32[1 + i * 3 + 1] = gr * 0x01010101UL;
            plat->palette32[1 + i * 3 + 2] = b * 0x01010101UL;
        }
        plat->palette32[1 + count * 3] = 0UL;
        LoadRGB32(&plat->screen->ViewPort, plat->palette32);
    }
}

void gfx_plat_present(GfxContext *g)
{
    AbAmigaPlat *plat;
    if (!g || !g->open || !g->platform) return;
    plat = (AbAmigaPlat *)g->platform;
    if (!plat->window) return;

    if (g->backend_active == GFX_DISPLAY_RTG && CyberGfxBase && plat->argb_buf) {
        int y, x;
        int sw = g->width * plat->scale;
        int sh = g->height * plat->scale;
        if (plat->scale == 1) {
            int total = g->width * g->height;
            for (x = 0; x < total; ++x) {
                plat->argb_buf[x] = g->palette_argb[g->fb[x]];
            }
        } else {
            for (y = 0; y < g->height; ++y) {
                uint32_t *row0 = plat->argb_buf + (y * 2) * sw;
                uint32_t *row1 = row0 + sw;
                for (x = 0; x < g->width; ++x) {
                    uint32_t c = g->palette_argb[g->fb[y * g->width + x]];
                    row0[x * 2] = row0[x * 2 + 1] = c;
                    row1[x * 2] = row1[x * 2 + 1] = c;
                }
            }
        }
        (void)ab_cgx_WritePixelArray(CyberGfxBase, plat->argb_buf, 0, 0,
                                     (UWORD)(sw * 4), plat->window->RPort,
                                     (UWORD)plat->off_x, (UWORD)plat->off_y,
                                     (UWORD)sw, (UWORD)sh, RECTFMT_ARGB);
    } else if (g->backend_active == GFX_DISPLAY_AGA && GfxBase) {
        WriteChunkyPixels(plat->window->RPort, 0, 0,
                          (LONG)(g->width - 1), (LONG)(g->height - 1),
                          (UBYTE *)g->fb, (LONG)g->width);
    }
    WaitTOF();
}

static int translate_rawkey(UWORD code)
{
    switch (code) {
    case 0x4C: return GFX_KEY_UP;
    case 0x4D: return GFX_KEY_DOWN;
    case 0x4E: return GFX_KEY_RIGHT;
    case 0x4F: return GFX_KEY_LEFT;
    case 0x46: return GFX_KEY_DELETE;
    case 0x5F: return GFX_KEY_HELP;
    case 0x50: return GFX_KEY_F1;
    case 0x51: return GFX_KEY_F2;
    case 0x52: return GFX_KEY_F3;
    case 0x53: return GFX_KEY_F4;
    case 0x54: return GFX_KEY_F5;
    case 0x55: return GFX_KEY_F6;
    case 0x56: return GFX_KEY_F7;
    case 0x57: return GFX_KEY_F8;
    case 0x58: return GFX_KEY_F9;
    case 0x59: return GFX_KEY_F10;
    case 0x45: return 27;
    case 0x44: return '\r';
    case 0x41: return '\b';
    case 0x42: return '\t';
    default:   return 0;
    }
}

int gfx_plat_poll_event(GfxContext *g, GfxEvent *ev)
{
    AbAmigaPlat *plat;
    struct IntuiMessage *msg;
    if (!ev) return 0;
    memset(ev, 0, sizeof(*ev));
    if (!g || !g->platform) return 0;
    plat = (AbAmigaPlat *)g->platform;
    if (!plat->window) return 0;

    while ((msg = (struct IntuiMessage *)GetMsg(plat->window->UserPort)) != NULL) {
        ULONG cls = msg->Class;
        UWORD code = msg->Code;
        UWORD qual = msg->Qualifier;
        WORD mx = msg->MouseX;
        WORD my = msg->MouseY;
        ReplyMsg((struct Message *)msg);

        int mods = 0;
        if (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) mods |= GFX_MOD_SHIFT;
        if (qual & IEQUALIFIER_CONTROL) mods |= GFX_MOD_CTRL;
        if (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) mods |= GFX_MOD_ALT;
        if (qual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) mods |= GFX_MOD_AMIGA;

        if (cls == IDCMP_CLOSEWINDOW) {
            ev->type = GFX_EVT_CLOSE;
            return 1;
        }
        if (cls == IDCMP_MENUPICK && plat->menu_strip && code != MENUNULL) {
            struct MenuItem *item = ItemAddress(plat->menu_strip, (ULONG)code);
            if (item) {
                ev->type = GFX_EVT_MENU;
                ev->menu_id = (int)(uintptr_t)GTMENUITEM_USERDATA(item);
                return 1;
            }
        }
        if (cls == IDCMP_VANILLAKEY && code > 0) {
            ev->type = GFX_EVT_KEY;
            ev->key = (int)code;
            ev->mods = mods;
            return 1;
        }
        if (cls == IDCMP_RAWKEY && !(code & 0x80)) {
            int vk = translate_rawkey(code);
            if (vk >= 256) {
                ev->type = GFX_EVT_KEY;
                ev->key = vk;
                ev->mods = mods;
                return 1;
            }
        }
        if (cls == IDCMP_MOUSEBUTTONS) {
            ev->x = (mx - plat->off_x) / plat->scale;
            ev->y = (my - plat->off_y) / plat->scale;
            g->mouse_x = ev->x;
            g->mouse_y = ev->y;
            if (code == SELECTDOWN) {
                ev->type = GFX_EVT_MOUSE_DOWN;
                ev->button = 0;
                g->mouse_btn = 1;
                g->mouse_down_x = ev->x;
                g->mouse_down_y = ev->y;
                g->mouse_status = 1;
                return 1;
            }
            if (code == SELECTUP) {
                ev->type = GFX_EVT_MOUSE_UP;
                ev->button = 0;
                g->mouse_btn = 0;
                g->mouse_status = 0;
                return 1;
            }
            if (code == MENUDOWN) {
                ev->type = GFX_EVT_MOUSE_DOWN;
                ev->button = 1;
                return 1;
            }
        }
        if (cls == IDCMP_MOUSEMOVE) {
            ev->type = GFX_EVT_MOUSE_MOVE;
            ev->x = (mx - plat->off_x) / plat->scale;
            ev->y = (my - plat->off_y) / plat->scale;
            g->mouse_x = ev->x;
            g->mouse_y = ev->y;
            return 1;
        }
    }
    return 0;
}

int gfx_plat_wait_event(GfxContext *g, GfxEvent *ev, int timeout_ms)
{
    AbAmigaPlat *plat;
    int waited = 0;
    if (gfx_plat_poll_event(g, ev)) return 1;
    if (!g || !g->platform) return 0;
    plat = (AbAmigaPlat *)g->platform;
    if (!plat->window) return 0;
    while (waited < timeout_ms || timeout_ms < 0) {
        WaitTOF();
        waited += 20;
        if (gfx_plat_poll_event(g, ev)) return 1;
    }
    return 0;
}

#endif /* __AMIGA__ */
