#ifdef __AMIGA__

#include "ag.h"
#include "cgx_minimal.h"
#include "toolbar_minimal.h"

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/asl.h>
#include <proto/iffparse.h>
#include <proto/datatypes.h>
#include <proto/rexxsyslib.h>
#include <clib/alib_protos.h>
#include <dos/dos.h>
#include <exec/memory.h>
#include <graphics/modeid.h>
#include <graphics/rastport.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <libraries/asl.h>
#include <libraries/iffparse.h>
#include <devices/clipboard.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#include <datatypes/textclass.h>
#include <rexx/storage.h>
#include <rexx/rxslib.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char ag_ver_cookie[]   = "$VER: AmiGimp " AG_VERSION " (" AG_DATE ") Amiga 68060 (GIMP 3.2 / ARexx / DT / toolbar.library)";
const char ag_stack_cookie[] = "$STACK:262144";
unsigned long __stack = 262144;

struct IntuitionBase *IntuitionBase = NULL;
struct GfxBase       *GfxBase       = NULL;
struct Library       *GadToolsBase  = NULL;
struct Library       *CyberGfxBase  = NULL;
struct Library       *ToolbarBase   = NULL;
struct Library       *AslBase       = NULL;
struct Library       *IFFParseBase  = NULL;
struct Library       *DataTypesBase = NULL;
struct RxsLib        *RexxSysBase   = NULL;

/* Full GIMP 3.2 + ARexx + DataTypes + Enhanced Scaling Menu Strip */
static struct NewMenu ag_newmenu[] = {
    { NM_TITLE, (STRPTR)"File", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"New...",                       (STRPTR)"N", 0, 0, (APTR)AG_CMD_NEW },
    { NM_ITEM,  (STRPTR)"Open...",                      (STRPTR)"O", 0, 0, (APTR)AG_CMD_OPEN },
    { NM_ITEM,  (STRPTR)"Save (.xcf)",                  (STRPTR)"S", 0, 0, (APTR)AG_CMD_SAVE_XCF },
    { NM_ITEM,  (STRPTR)"Save As...",                   (STRPTR)"W", 0, 0, (APTR)AG_CMD_SAVE_AS },
    { NM_ITEM,  (STRPTR)"Import DataType",              0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"Any Image / DataType...",      (STRPTR)"E", 0, 0, (APTR)AG_CMD_IMPORT_DT },
    { NM_SUB,   (STRPTR)"Text / IFF FTXT Layer...",     0,           0, 0, (APTR)AG_CMD_IMPORT_DT_TEXT },
    { NM_ITEM,  (STRPTR)"Export DataType",              0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"PNG (.png)...",                0,           0, 0, (APTR)AG_CMD_EXPORT_PNG },
    { NM_SUB,   (STRPTR)"Amiga IFF ILBM...",            0,           0, 0, (APTR)AG_CMD_EXPORT_ILBM },
    { NM_SUB,   (STRPTR)"Windows BMP (.bmp)...",        0,           0, 0, (APTR)AG_CMD_EXPORT_BMP },
    { NM_SUB,   (STRPTR)"Truevision TGA...",            0,           0, 0, (APTR)AG_CMD_EXPORT_TGA },
    { NM_SUB,   (STRPTR)"Portable Pixmap...",           0,           0, 0, (APTR)AG_CMD_EXPORT_PPM },
    { NM_SUB,   (STRPTR)"Export Selection...",          0,           0, 0, (APTR)AG_CMD_EXPORT_DT_SEL },
    { NM_SUB,   (STRPTR)"Export IFF FTXT Text...",      0,           0, 0, (APTR)AG_CMD_EXPORT_DT_TXT },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Image Properties",             (STRPTR)"I", 0, 0, (APTR)AG_CMD_DOC_INFO },
    { NM_ITEM,  (STRPTR)"About AmiGimp 3.2",            0,           0, 0, (APTR)AG_CMD_ABOUT },
    { NM_ITEM,  (STRPTR)"Quit",                         (STRPTR)"Q", 0, 0, (APTR)AG_CMD_QUIT },

    { NM_TITLE, (STRPTR)"Edit", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Undo",                         (STRPTR)"Z", 0, 0, (APTR)AG_CMD_UNDO },
    { NM_ITEM,  (STRPTR)"Redo",                         (STRPTR)"Y", 0, 0, (APTR)AG_CMD_REDO },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Cut (IFF Clip)",               (STRPTR)"X", 0, 0, (APTR)AG_CMD_CUT },
    { NM_ITEM,  (STRPTR)"Copy (IFF Clip)",              (STRPTR)"C", 0, 0, (APTR)AG_CMD_COPY },
    { NM_ITEM,  (STRPTR)"Copy Visible",                 0,           0, 0, (APTR)AG_CMD_COPY_VISIBLE },
    { NM_ITEM,  (STRPTR)"Paste as New Layer",           (STRPTR)"V", 0, 0, (APTR)AG_CMD_PASTE },
    { NM_ITEM,  (STRPTR)"Paste into Active Layer",      0,           0, 0, (APTR)AG_CMD_PASTE_INTO },
    { NM_ITEM,  (STRPTR)"Paste Clipboard Text Layer",   0,           0, 0, (APTR)AG_CMD_PASTE_TEXT },
    { NM_ITEM,  (STRPTR)"Cycle Clipboard Unit (0-9)",   0,           0, 0, (APTR)AG_CMD_CLIP_UNIT_CYCLE },
    { NM_ITEM,  (STRPTR)"Clipboard Info",               0,           0, 0, (APTR)AG_CMD_CLIP_INFO },
    { NM_ITEM,  (STRPTR)"Clear Clipboard",              0,           0, 0, (APTR)AG_CMD_CLIP_CLEAR },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Clear",                        0,           0, 0, (APTR)AG_CMD_CLEAR },
    { NM_ITEM,  (STRPTR)"Fill with FG Color",           0,           0, 0, (APTR)AG_CMD_FILL_FG },
    { NM_ITEM,  (STRPTR)"Fill with BG Color",           0,           0, 0, (APTR)AG_CMD_FILL_BG },

    { NM_TITLE, (STRPTR)"Select", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"All",                          (STRPTR)"A", 0, 0, (APTR)AG_CMD_SEL_ALL },
    { NM_ITEM,  (STRPTR)"None",                         0,           0, 0, (APTR)AG_CMD_SEL_NONE },
    { NM_ITEM,  (STRPTR)"Invert",                       0,           0, 0, (APTR)AG_CMD_SEL_INVERT },
    { NM_ITEM,  (STRPTR)"Crop to Selection",            0,           0, 0, (APTR)AG_CMD_SEL_CROP },

    { NM_TITLE, (STRPTR)"View", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Zoom In",                      (STRPTR)"+", 0, 0, (APTR)AG_CMD_ZOOM_IN },
    { NM_ITEM,  (STRPTR)"Zoom Out",                     (STRPTR)"-", 0, 0, (APTR)AG_CMD_ZOOM_OUT },
    { NM_ITEM,  (STRPTR)"Zoom 100%",                    (STRPTR)"1", 0, 0, (APTR)AG_CMD_ZOOM_100 },
    { NM_ITEM,  (STRPTR)"Zoom 200%",                    0,           0, 0, (APTR)AG_CMD_ZOOM_200 },
    { NM_ITEM,  (STRPTR)"Zoom 400%",                    0,           0, 0, (APTR)AG_CMD_ZOOM_400 },
    { NM_ITEM,  (STRPTR)"Fit Image in Window",          0,           0, 0, (APTR)AG_CMD_ZOOM_FIT },
    { NM_ITEM,  (STRPTR)"Fit Image Width",              0,           0, 0, (APTR)AG_CMD_ZOOM_FIT_WIDTH },
    { NM_ITEM,  (STRPTR)"Fit Selection",                0,           0, 0, (APTR)AG_CMD_ZOOM_FIT_SEL },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Enhanced Bilinear Scaling",    0,           CHECKIT | MENUTOGGLE | CHECKED, 0, (APTR)AG_CMD_TOGGLE_ENHANCED_SCALE },
    { NM_ITEM,  (STRPTR)"Cycle Screen DPI (72..144)",   0,           0, 0, (APTR)AG_CMD_DPI_CYCLE },
    { NM_ITEM,  (STRPTR)"AGA 2:1 Aspect Ratio",         0,           CHECKIT | MENUTOGGLE, 0, (APTR)AG_CMD_TOGGLE_ASPECT_2X },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Show Grid",                    0,           0, 0, (APTR)AG_CMD_TOGGLE_GRID },
    { NM_ITEM,  (STRPTR)"Show Rulers",                  0,           0, 0, (APTR)AG_CMD_TOGGLE_RULERS },
    { NM_ITEM,  (STRPTR)"Toggle Ribbon Bar",            0,           0, 0, (APTR)AG_CMD_TOGGLE_RIBBON },
    { NM_ITEM,  (STRPTR)"Hide/Show Docks",              0,           0, 0, (APTR)AG_CMD_TOGGLE_DOCKS },

    { NM_TITLE, (STRPTR)"Image", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Flip Horizontally",            0,           0, 0, (APTR)AG_CMD_IMG_FLIP_H },
    { NM_ITEM,  (STRPTR)"Flip Vertically",              0,           0, 0, (APTR)AG_CMD_IMG_FLIP_V },
    { NM_ITEM,  (STRPTR)"Rotate 90 CW",                 0,           0, 0, (APTR)AG_CMD_IMG_ROTATE_CW },
    { NM_ITEM,  (STRPTR)"Rotate 90 CCW",                0,           0, 0, (APTR)AG_CMD_IMG_ROTATE_CCW },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Scale 50%",                    0,           0, 0, (APTR)AG_CMD_IMG_SCALE_HALF },
    { NM_ITEM,  (STRPTR)"Scale 200%",                   0,           0, 0, (APTR)AG_CMD_IMG_SCALE_DOUBLE },
    { NM_ITEM,  (STRPTR)"Flatten Image",                0,           0, 0, (APTR)AG_CMD_IMG_FLATTEN },

    { NM_TITLE, (STRPTR)"Layer", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"New Raster Layer",             (STRPTR)"L", 0, 0, (APTR)AG_CMD_LAYER_NEW },
    { NM_ITEM,  (STRPTR)"New Vector Layer",             0,           0, 0, (APTR)AG_CMD_LAYER_NEW_VECTOR },
    { NM_ITEM,  (STRPTR)"New Text Layer",               0,           0, 0, (APTR)AG_CMD_LAYER_NEW_TEXT },
    { NM_ITEM,  (STRPTR)"Duplicate Layer",              (STRPTR)"D", 0, 0, (APTR)AG_CMD_LAYER_DUP },
    { NM_ITEM,  (STRPTR)"Delete Layer",                 0,           0, 0, (APTR)AG_CMD_LAYER_DEL },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Raise Layer",                  0,           0, 0, (APTR)AG_CMD_LAYER_UP },
    { NM_ITEM,  (STRPTR)"Lower Layer",                  0,           0, 0, (APTR)AG_CMD_LAYER_DOWN },
    { NM_ITEM,  (STRPTR)"Merge Down",                   0,           0, 0, (APTR)AG_CMD_LAYER_MERGE_DOWN },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Rasterize Layer",              0,           0, 0, (APTR)AG_CMD_LAYER_RASTERIZE },
    { NM_ITEM,  (STRPTR)"Revert Rasterize",             0,           0, 0, (APTR)AG_CMD_LAYER_REVERT_RAST },
    { NM_ITEM,  (STRPTR)"Cycle Blend Mode",             0,           0, 0, (APTR)AG_CMD_LAYER_CYCLE_BLEND },

    { NM_TITLE, (STRPTR)"Colors", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Brightness +",                 0,           0, 0, (APTR)AG_CMD_COL_BRIGHT_UP },
    { NM_ITEM,  (STRPTR)"Brightness -",                 0,           0, 0, (APTR)AG_CMD_COL_BRIGHT_DN },
    { NM_ITEM,  (STRPTR)"Contrast +",                   0,           0, 0, (APTR)AG_CMD_COL_CONTRAST_UP },
    { NM_ITEM,  (STRPTR)"Vibrance + (3.2)",             0,           0, 0, (APTR)AG_CMD_COL_VIBRANCE_UP },
    { NM_ITEM,  (STRPTR)"Auto Levels",                  0,           0, 0, (APTR)AG_CMD_COL_AUTO_LEVELS },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Invert",                       0,           0, 0, (APTR)AG_CMD_COL_INVERT },
    { NM_ITEM,  (STRPTR)"Desaturate",                   0,           0, 0, (APTR)AG_CMD_COL_DESATURATE },
    { NM_ITEM,  (STRPTR)"Sepia Tone",                   0,           0, 0, (APTR)AG_CMD_COL_SEPIA },
    { NM_ITEM,  (STRPTR)"Threshold",                    0,           0, 0, (APTR)AG_CMD_COL_THRESHOLD },

    { NM_TITLE, (STRPTR)"Filters", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Gaussian Blur",                0,           0, 0, (APTR)AG_CMD_FLT_BLUR },
    { NM_ITEM,  (STRPTR)"Sharpen",                      0,           0, 0, (APTR)AG_CMD_FLT_SHARPEN },
    { NM_ITEM,  (STRPTR)"Emboss",                       0,           0, 0, (APTR)AG_CMD_FLT_EMBOSS },
    { NM_ITEM,  (STRPTR)"Sobel Edge Detect",            0,           0, 0, (APTR)AG_CMD_FLT_EDGE },
    { NM_ITEM,  (STRPTR)"Posterize",                    0,           0, 0, (APTR)AG_CMD_FLT_POSTERIZE },
    { NM_ITEM,  (STRPTR)"Pixelize",                     0,           0, 0, (APTR)AG_CMD_FLT_PIXELIZE },
    { NM_ITEM,  (STRPTR)"RGB Noise",                    0,           0, 0, (APTR)AG_CMD_FLT_NOISE },
    { NM_ITEM,  (STRPTR)"Vignette",                     0,           0, 0, (APTR)AG_CMD_FLT_VIGNETTE },
    { NM_ITEM,  (STRPTR)"Drop Shadow",                  0,           0, 0, (APTR)AG_CMD_FLT_DROP_SHADOW },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Toggle NDE Filter",            0,           0, 0, (APTR)AG_CMD_FLT_NDE_TOGGLE },
    { NM_ITEM,  (STRPTR)"Clear NDE Filter",             0,           0, 0, (APTR)AG_CMD_FLT_NDE_CLEAR },

    { NM_TITLE, (STRPTR)"ARexx", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Run ARexx Script...",          (STRPTR)"M", 0, 0, (APTR)AG_CMD_AREXX_RUN },
    { NM_ITEM,  NM_BARLABEL,                            0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Macro 1: Vintage Sepia",       0,           0, 0, (APTR)AG_CMD_AREXX_M1 },
    { NM_ITEM,  (STRPTR)"Macro 2: Retro Pixelize",      0,           0, 0, (APTR)AG_CMD_AREXX_M2 },
    { NM_ITEM,  (STRPTR)"Macro 3: Add Watermark",       0,           0, 0, (APTR)AG_CMD_AREXX_M3 },
    { NM_ITEM,  (STRPTR)"Macro 4: Smooth Fit",          0,           0, 0, (APTR)AG_CMD_AREXX_M4 },

    { NM_END, NULL, 0, 0, 0, 0 }
};

typedef struct AgAmigaCtx {
    struct Screen  *screen;
    int             is_rtg;
    struct Window  *window;
    APTR            visual_info;
    struct Menu    *menu_strip;
    APTR            tb_top;
    struct MsgPort *rexx_port;
    char            rexx_name[32];
    uint8_t        *chunky_buf;
    size_t          chunky_cap;
    char            title_buf[192];
    ULONG           last_sec;
    ULONG           last_mic;
    int             last_mx;
    int             last_my;
} AgAmigaCtx;

/* ---- ASL File Requester ---- */
static int amiga_file_req(AgApp *app, const char *title, int save, char *out_path, size_t cap)
{
    AgAmigaCtx *ctx = (AgAmigaCtx *)app->plat_ctx;
    struct FileRequester *fr;
    int ok = 0;
    if (!AslBase || !out_path || cap < 2) return 0;
    fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_Window,       (ULONG)(ctx ? ctx->window : NULL),
        ASLFR_TitleText,    (ULONG)(title ? title : "AmiGimp File"),
        ASLFR_DoSaveMode,   (ULONG)(save ? TRUE : FALSE),
        ASLFR_InitialFile,  (ULONG)out_path,
        TAG_DONE);
    if (!fr) return 0;
    if (AslRequest(fr, NULL)) {
        ag_strlcpy(out_path, (const char *)fr->fr_Drawer, cap);
        if (AddPart((STRPTR)out_path, (CONST_STRPTR)fr->fr_File, (ULONG)cap)) ok = 1;
    }
    FreeAslRequest(fr);
    return ok;
}

/* ---- Native AmigaOS IFF Clipboard (units 0..9) ---- */
static int amiga_clip_write(int unit, const uint8_t *data, size_t len)
{
    struct IFFHandle *iff;
    int ok = 0;
    if (!IFFParseBase || !data || len < 12) return 0;
    if (unit < 0 || unit > 9) unit = 0;
    iff = AllocIFF();
    if (!iff) return 0;
    iff->iff_Stream = (ULONG)OpenClipboard((ULONG)unit);
    if (iff->iff_Stream) {
        InitIFFasClip(iff);
        if (OpenIFF(iff, IFFF_WRITE) == 0) {
            ULONG form_type = ag_read_be32(data + 8);
            if (PushChunk(iff, form_type, ID_FORM, IFFSIZE_UNKNOWN) == 0) {
                size_t pos = 12;
                ok = 1;
                while (pos + 8 <= len) {
                    ULONG cid = ag_read_be32(data + pos);
                    ULONG clen = ag_read_be32(data + pos + 4);
                    pos += 8;
                    if (pos + clen > len) break;
                    if (PushChunk(iff, 0, cid, clen) == 0) {
                        WriteChunkBytes(iff, (APTR)(data + pos), (LONG)clen);
                        PopChunk(iff);
                    }
                    pos += clen + (clen & 1U);
                }
                PopChunk(iff);
            }
            CloseIFF(iff);
        }
        CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    }
    FreeIFF(iff);
    return ok;
}

static int amiga_clip_read(int unit, uint8_t **out, size_t *out_len)
{
    struct IFFHandle *iff;
    int ok = 0;
    *out = NULL; *out_len = 0;
    if (!IFFParseBase) return 0;
    if (unit < 0 || unit > 9) unit = 0;
    iff = AllocIFF();
    if (!iff) return 0;
    iff->iff_Stream = (ULONG)OpenClipboard((ULONG)unit);
    if (iff->iff_Stream) {
        InitIFFasClip(iff);
        if (OpenIFF(iff, IFFF_READ) == 0) {
            struct ContextNode *cn;
            if (ParseIFF(iff, IFFPARSE_STEP) == 0 && (cn = CurrentChunk(iff)) != NULL && cn->cn_ID == ID_FORM) {
                size_t cap = 65536, pos = 12;
                uint8_t *buf = (uint8_t *)malloc(cap);
                if (buf) {
                    memcpy(buf, "FORM", 4);
                    ag_write_be32(buf + 8, cn->cn_Type);
                    while (ParseIFF(iff, IFFPARSE_STEP) == 0) {
                        cn = CurrentChunk(iff);
                        if (!cn || cn->cn_ID == ID_FORM) continue;
                        if (pos + 8 + (size_t)cn->cn_Size + 2 > cap) {
                            cap = (pos + (size_t)cn->cn_Size + 16384) * 2;
                            buf = (uint8_t *)realloc(buf, cap);
                            if (!buf) break;
                        }
                        ag_write_be32(buf + pos, cn->cn_ID);
                        ag_write_be32(buf + pos + 4, (uint32_t)cn->cn_Size);
                        ReadChunkBytes(iff, buf + pos + 8, cn->cn_Size);
                        pos += 8 + (size_t)cn->cn_Size;
                        if (cn->cn_Size & 1) buf[pos++] = 0;
                    }
                    if (buf && pos > 12) {
                        ag_write_be32(buf + 4, (uint32_t)(pos - 8));
                        *out = buf; *out_len = pos;
                        ok = 1;
                    } else {
                        free(buf);
                    }
                }
            }
            CloseIFF(iff);
        }
        CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    }
    FreeIFF(iff);
    return ok;
}

/* ---- Native AmigaOS DataTypes Loaders (GID_PICTURE, GID_TEXT, DTST_CLIPBOARD) ---- */
static int dt_read_picture_obj(Object *obj, uint32_t **out_argb, int *out_w, int *out_h)
{
    struct BitMapHeader *bmhd = NULL;
    int ok = 0;
    if (!obj) return 0;
    if (GetDTAttrs(obj, PDTA_BitMapHeader, (ULONG)&bmhd, TAG_DONE) && bmhd &&
        bmhd->bmh_Width > 0 && bmhd->bmh_Height > 0 &&
        bmhd->bmh_Width <= AG_MAX_IMG_W && bmhd->bmh_Height <= AG_MAX_IMG_H) {
        int w = bmhd->bmh_Width, h = bmhd->bmh_Height;
        uint32_t *buf = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
        if (buf) {
            struct pdtBlitPixelArray msg;
            memset(&msg, 0, sizeof(msg));
            msg.MethodID           = PDTM_READPIXELARRAY;
            msg.pbpa_PixelData     = buf;
            msg.pbpa_PixelFormat   = PBPAFMT_ARGB;
            msg.pbpa_PixelArrayMod = (ULONG)(w * 4);
            msg.pbpa_Width         = (ULONG)w;
            msg.pbpa_Height        = (ULONG)h;
            DoMethodA(obj, (Msg)&msg);
            *out_argb = buf; *out_w = w; *out_h = h;
            ok = 1;
        }
    }
    DisposeDTObject(obj);
    return ok;
}

static int amiga_dt_load_picture(const char *path, uint32_t **out_argb, int *out_w, int *out_h)
{
    Object *obj;
    if (!DataTypesBase || !path || !out_argb || !out_w || !out_h) return 0;
    obj = NewDTObject((APTR)path, DTA_GroupID, GID_PICTURE, PDTA_DestMode, PMODE_V43, TAG_DONE);
    return dt_read_picture_obj(obj, out_argb, out_w, out_h);
}

static int amiga_dt_load_clip_picture(int unit, uint32_t **out_argb, int *out_w, int *out_h)
{
    Object *obj;
    if (!DataTypesBase || !out_argb || !out_w || !out_h) return 0;
    obj = NewDTObject((APTR)(uintptr_t)unit,
                      DTA_SourceType, DTST_CLIPBOARD,
                      DTA_GroupID, GID_PICTURE,
                      PDTA_DestMode, PMODE_V43,
                      TAG_DONE);
    return dt_read_picture_obj(obj, out_argb, out_w, out_h);
}

static int amiga_dt_load_text(const char *path, char **out_text, size_t *out_len)
{
    Object *obj;
    STRPTR buf = NULL;
    ULONG blen = 0;
    int ok = 0;
    if (!DataTypesBase || !path || !out_text || !out_len) return 0;
    *out_text = NULL; *out_len = 0;
    obj = NewDTObject((APTR)path, DTA_GroupID, GID_TEXT, TAG_DONE);
    if (!obj) return 0;
    if (GetDTAttrs(obj, TDTA_Buffer, (ULONG)&buf, TDTA_BufferLen, (ULONG)&blen, TAG_DONE) && buf && blen > 0) {
        char *copy = (char *)malloc((size_t)blen + 1);
        if (copy) {
            memcpy(copy, buf, (size_t)blen);
            copy[blen] = '\0';
            *out_text = copy;
            *out_len = (size_t)blen;
            ok = 1;
        }
    }
    DisposeDTObject(obj);
    return ok;
}

/* ---- Public AmigaOS ARexx Port (AMIGIMP.1 .. AMIGIMP.9) ---- */
static void setup_arexx_port(AgApp *app, AgAmigaCtx *ctx)
{
    int idx;
    RexxSysBase = (struct RxsLib *)OpenLibrary((CONST_STRPTR)"rexxsyslib.library", 36);
    if (!RexxSysBase) return;
    ctx->rexx_port = CreateMsgPort();
    if (!ctx->rexx_port) return;

    Forbid();
    for (idx = 1; idx <= 9; idx++) {
        snprintf(ctx->rexx_name, sizeof(ctx->rexx_name), "AMIGIMP.%d", idx);
        if (!FindPort((CONST_STRPTR)ctx->rexx_name)) {
            ctx->rexx_port->mp_Node.ln_Name = ctx->rexx_name;
            ctx->rexx_port->mp_Node.ln_Pri  = 0;
            AddPort(ctx->rexx_port);
            ag_strlcpy(app->opts.arexx_port, ctx->rexx_name, sizeof(app->opts.arexx_port));
            break;
        }
    }
    Permit();
}

static void handle_arexx_messages(AgApp *app, AgAmigaCtx *ctx)
{
    struct RexxMsg *rmsg;
    if (!ctx->rexx_port) return;
    while ((rmsg = (struct RexxMsg *)GetMsg(ctx->rexx_port)) != NULL) {
        char reply[256];
        int rc = 0;
        reply[0] = '\0';
        if ((rmsg->rm_Action & RXCODEMASK) == RXCOMM && rmsg->rm_Args[0]) {
            rc = ag_arexx_exec(app, (const char *)rmsg->rm_Args[0], reply, sizeof(reply));
        }
        rmsg->rm_Result1 = rc;
        rmsg->rm_Result2 = 0;
        if (rc == 0 && (rmsg->rm_Action & RXFF_RESULT) && reply[0] && RexxSysBase) {
            rmsg->rm_Result2 = (LONG)CreateArgstring((CONST_STRPTR)reply, (ULONG)strlen(reply));
        }
        ReplyMsg((struct Message *)rmsg);
    }
}

/* ---- toolbar.library v47.1 Icon+Text Ribbon & Window Menus Setup ---- */
static void add_tb_tile(APTR strip, UWORD id, UWORD flags, UWORD gtype, APTR gdata, const char *label, const char *tip)
{
    struct AgToolbarTile tile;
    memset(&tile, 0, sizeof(tile));
    tile.tile_id   = id;
    tile.menu_code = 0xFFFFU;
    tile.flags     = flags | (label ? TBF_SHOWLABEL : 0);
    tile.gfx_type  = gtype;
    tile.gfx_data  = gdata;
    tile.gfx_w     = (gtype == TBG_ARGB32) ? AG_ICON_DIM : 0;
    tile.gfx_h     = (gtype == TBG_ARGB32) ? AG_ICON_DIM : 0;
    tile.label     = label;
    tile.tooltip   = tip;
    ag_tb_AddTileStruct(ToolbarBase, strip, &tile);
}

static void setup_toolbar_lib(AgApp *app, AgAmigaCtx *ctx)
{
    struct TagItem tags[7];
    if (!app->opts.use_toolbar) return;
    ToolbarBase = OpenLibrary((CONST_STRPTR)TOOLBARNAME, TOOLBAR_VERSION);
    if (!ToolbarBase) return;

    if (app->opts.use_winmenu && ctx->menu_strip) {
        ag_tb_SetWindowMenu(ToolbarBase, ctx->window, ctx->menu_strip, TRUE);
    }

    tags[0].ti_Tag = TBA_DockEdge;   tags[0].ti_Data = TB_DOCK_TOP;
    tags[1].ti_Tag = TBA_TileWidth;  tags[1].ti_Data = 44;
    tags[2].ti_Tag = TBA_TileHeight; tags[2].ti_Data = 30;
    tags[3].ti_Tag = TBA_Padding;    tags[3].ti_Data = 2;
    tags[4].ti_Tag = TBA_Spacing;    tags[4].ti_Data = 2;
    tags[5].ti_Tag = TBA_BgColor;    tags[5].ti_Data = 0xFF383C44UL;
    tags[6].ti_Tag = TAG_DONE;       tags[6].ti_Data = 0;

    ctx->tb_top = ag_tb_CreateA(ToolbarBase, tags);
    if (ctx->tb_top) {
        add_tb_tile(ctx->tb_top, AG_CMD_NEW,                  0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_NEW,  "New",   "New Image");
        add_tb_tile(ctx->tb_top, AG_CMD_IMPORT_DT,            0, TBG_ARGB32,  (APTR)ag_get_icon(AG_ICON_IMPORT), "ImpDT", "Import DataType");
        add_tb_tile(ctx->tb_top, AG_CMD_SAVE_XCF,             0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_SAVE, "Save",  "Save XCF");
        add_tb_tile(ctx->tb_top, AG_CMD_EXPORT_PNG,           0, TBG_ARGB32,  (APTR)ag_get_icon(AG_ICON_EXPORT), "Export","Export PNG/DT");
        add_tb_tile(ctx->tb_top, 0,               TBF_SEPARATOR, TBG_NONE,    NULL, NULL, NULL);
        add_tb_tile(ctx->tb_top, AG_CMD_COPY,                 0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_COPY, "Copy",  "Copy IFF Clip");
        add_tb_tile(ctx->tb_top, AG_CMD_PASTE,                0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_PASTE,"Paste", "Paste IFF Clip");
        add_tb_tile(ctx->tb_top, AG_CMD_UNDO,                 0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_UNDO, "Undo",  "Undo");
        add_tb_tile(ctx->tb_top, 0,               TBF_SEPARATOR, TBG_NONE,    NULL, NULL, NULL);
        add_tb_tile(ctx->tb_top, AG_CMD_TOOL_BASE + AG_TOOL_BRUSH, 0, TBG_ARGB32, (APTR)ag_get_icon(AG_ICON_BRUSH), "Brush", "Paintbrush");
        add_tb_tile(ctx->tb_top, AG_CMD_TOOL_BASE + AG_TOOL_PATH,  0, TBG_ARGB32, (APTR)ag_get_icon(AG_ICON_PATH),  "Vector","Vector Layer");
        add_tb_tile(ctx->tb_top, AG_CMD_TOGGLE_ENHANCED_SCALE,     0, TBG_ARGB32, (APTR)ag_get_icon(AG_ICON_SCALE_SMOOTH), "Scale", "Enhanced Scaling");
        add_tb_tile(ctx->tb_top, AG_CMD_AREXX_RUN,                 0, TBG_ARGB32, (APTR)ag_get_icon(AG_ICON_AREXX), "ARexx", "Run ARexx Script");
        ag_tb_AttachWindow(ToolbarBase, ctx->window, ctx->tb_top, TB_DOCK_TOP);
    }
    ag_tb_RefreshWindowChrome(ToolbarBase, ctx->window);
    app->native_toolbar_active = 1;
}

static void sync_chrome_cb(AgApp *app)
{
    AgAmigaCtx *ctx = (AgAmigaCtx *)app->plat_ctx;
    if (!ctx || !ctx->window) return;
    snprintf(ctx->title_buf, sizeof(ctx->title_buf), "AmiGimp 3.2 [%s] - %.64s (%dx%d)%s",
             app->opts.arexx_port, app->img.filename, app->img.w, app->img.h,
             app->img.modified ? " *" : "");
    SetWindowTitles(ctx->window, (CONST_STRPTR)ctx->title_buf, (CONST_STRPTR)"AmiGimp 3.2 (Amiga 68060)");
}

static void present_fb(AgApp *app, AgAmigaCtx *ctx)
{
    int dx = ctx->window->BorderLeft;
    int dy = ctx->window->BorderTop;
    int cw = app->win_w;
    int ch = app->win_h;
    if (cw <= 0 || ch <= 0 || !app->fb) return;

    if (ctx->is_rtg && CyberGfxBase) {
        fw_cgx_WritePixelArray(CyberGfxBase, app->fb, 0, 0, (UWORD)(cw * 4),
                               ctx->window->RPort, (UWORD)dx, (UWORD)dy,
                               (UWORD)cw, (UWORD)ch, RECTFMT_ARGB);
    } else {
        size_t need = (size_t)cw * (size_t)ch, i;
        if (!ctx->chunky_buf || ctx->chunky_cap < need) {
            free(ctx->chunky_buf);
            ctx->chunky_buf = (uint8_t *)malloc(need);
            ctx->chunky_cap = need;
        }
        if (ctx->chunky_buf) {
            for (i = 0; i < need; i++) {
                uint32_t px = app->fb[i];
                uint32_t r = (px >> 16) & 0xFFU, g = (px >> 8) & 0xFFU, b = px & 0xFFU;
                uint32_t lum = (r * 30U + g * 59U + b * 11U) / 100U;
                if (b > r + 40U && b > g + 20U) ctx->chunky_buf[i] = 3;
                else if (lum > 180U)            ctx->chunky_buf[i] = 2;
                else if (lum < 60U)             ctx->chunky_buf[i] = 1;
                else                            ctx->chunky_buf[i] = 0;
            }
            WriteChunkyPixels(ctx->window->RPort, (UWORD)dx, (UWORD)dy,
                              (UWORD)(dx + cw - 1), (UWORD)(dy + ch - 1),
                              ctx->chunky_buf, (ULONG)cw);
        }
    }
}

int ag_plat_run(AgApp *app)
{
    AgAmigaCtx ctx;
    ULONG win_sig, rexx_sig;
    memset(&ctx, 0, sizeof(ctx));

    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    GfxBase       = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
    GadToolsBase  = OpenLibrary((CONST_STRPTR)"gadtools.library", 39);
    CyberGfxBase  = OpenLibrary((CONST_STRPTR)"cybergraphics.library", 40);
    AslBase       = OpenLibrary((CONST_STRPTR)"asl.library", 38);
    IFFParseBase  = OpenLibrary((CONST_STRPTR)"iffparse.library", 37);
    DataTypesBase = OpenLibrary((CONST_STRPTR)"datatypes.library", 39);

    if (!IntuitionBase || !GfxBase || !GadToolsBase) {
        printf("AmiGimp 3.2 requires AmigaOS 3.1+ (Kickstart v39+).\n");
        goto cleanup;
    }

    ctx.screen = LockPubScreen(NULL);
    if (!ctx.screen) goto cleanup;

    if (CyberGfxBase &&
        fw_cgx_GetCyberIDAttr(CyberGfxBase, CYBRIDATTR_DEPTH, GetVPModeID(&ctx.screen->ViewPort)) > 8) {
        ctx.is_rtg = 1;
    }

    /* Automatic AGA/PAL/NTSC non-laced 2:1 pixel aspect ratio detection */
    if (app->opts.aspect_override < 0 && !ctx.is_rtg &&
        ctx.screen->Width >= 600 && ctx.screen->Height <= 300) {
        app->opts.aspect_2x = 1;
    }

    {
        int ww = app->opts.win_w > 320 ? app->opts.win_w : (ctx.screen->Width - 16);
        int wh = app->opts.win_h > 200 ? app->opts.win_h : (ctx.screen->Height - 28);
        if (ww > ctx.screen->Width)  ww = ctx.screen->Width;
        if (wh > ctx.screen->Height) wh = ctx.screen->Height;
        ctx.window = OpenWindowTags(NULL,
            WA_PubScreen, (ULONG)ctx.screen,
            WA_Left, 0, WA_Top, ctx.screen->BarHeight + 1,
            WA_Width, ww, WA_Height, wh,
            WA_MinWidth, 480, WA_MinHeight, 300,
            WA_MaxWidth, ctx.screen->Width, WA_MaxHeight, ctx.screen->Height,
            WA_Title, (ULONG)"AmiGimp 3.2",
            WA_ScreenTitle, (ULONG)"AmiGimp 3.2 (Amiga 68060)",
            WA_Flags, WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_DRAGBAR |
                      WFLG_SIZEGADGET | WFLG_ACTIVATE | WFLG_NEWLOOKMENUS | WFLG_REPORTMOUSE,
            WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_NEWSIZE | IDCMP_REFRESHWINDOW |
                      IDCMP_MENUPICK | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS |
                      IDCMP_MOUSEMOVE | IDCMP_VANILLAKEY | IDCMP_RAWKEY,
            TAG_DONE);
    }
    if (!ctx.window) goto cleanup;

    ctx.visual_info = GetVisualInfoA(ctx.screen, NULL);
    if (ctx.visual_info) {
        ctx.menu_strip = CreateMenusA(ag_newmenu, NULL);
        if (ctx.menu_strip) {
            LayoutMenusA(ctx.menu_strip, ctx.visual_info, NULL);
            SetMenuStrip(ctx.window, ctx.menu_strip);
        }
    }

    app->plat_ctx                  = &ctx;
    app->plat_file_req             = amiga_file_req;
    app->plat_sync_chrome          = sync_chrome_cb;
    app->plat_clip_write           = amiga_clip_write;
    app->plat_clip_read            = amiga_clip_read;
    app->plat_dt_load_picture      = amiga_dt_load_picture;
    app->plat_dt_load_text         = amiga_dt_load_text;
    app->plat_dt_load_clip_picture = amiga_dt_load_clip_picture;

    setup_arexx_port(app, &ctx);
    setup_toolbar_lib(app, &ctx);

    app->win_w = ctx.window->Width - ctx.window->BorderLeft - ctx.window->BorderRight;
    app->win_h = ctx.window->Height - ctx.window->BorderTop - ctx.window->BorderBottom;
    sync_chrome_cb(app);

    win_sig  = 1UL << ctx.window->UserPort->mp_SigBit;
    rexx_sig = ctx.rexx_port ? (1UL << ctx.rexx_port->mp_SigBit) : 0UL;

    while (app->running) {
        struct IntuiMessage *im;
        ULONG sigs;
        if (app->dirty_render) {
            ag_render_app(app);
            present_fb(app, &ctx);
        }
        sigs = Wait(win_sig | rexx_sig);
        if (rexx_sig && (sigs & rexx_sig)) {
            handle_arexx_messages(app, &ctx);
        }
        if (sigs & win_sig) {
            while ((im = (struct IntuiMessage *)GetMsg(ctx.window->UserPort)) != NULL) {
                ULONG cls = im->Class;
                UWORD code = im->Code;
                UWORD qual = im->Qualifier;
                WORD  mx = im->MouseX - ctx.window->BorderLeft;
                WORD  my = im->MouseY - ctx.window->BorderTop;
                ULONG sec = im->Seconds, mic = im->Micros;
                ReplyMsg((struct Message *)im);

                uint32_t mods = 0;
                if (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) mods |= AG_MOD_SHIFT;
                if (qual & IEQUALIFIER_CONTROL) mods |= AG_MOD_CTRL;
                if (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) mods |= AG_MOD_ALT;
                if (qual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) mods |= AG_MOD_AMIGA;

                if (cls == IDCMP_CLOSEWINDOW) {
                    app->running = 0;
                } else if (cls == IDCMP_NEWSIZE) {
                    app->win_w = ctx.window->Width - ctx.window->BorderLeft - ctx.window->BorderRight;
                    app->win_h = ctx.window->Height - ctx.window->BorderTop - ctx.window->BorderBottom;
                    app->dirty_render = 1;
                } else if (cls == IDCMP_REFRESHWINDOW) {
                    BeginRefresh(ctx.window);
                    EndRefresh(ctx.window, TRUE);
                    app->dirty_render = 1;
                } else if (cls == IDCMP_MENUPICK) {
                    UWORD mnum = code;
                    while (mnum != MENUNULL) {
                        struct MenuItem *mi = ItemAddress(ctx.menu_strip, mnum);
                        if (!mi) break;
                        int cmd = (int)(uintptr_t)GTMENUITEM_USERDATA(mi);
                        if (cmd > 0) ag_exec_cmd(app, cmd);
                        mnum = mi->NextSelect;
                    }
                } else if (cls == IDCMP_GADGETUP) {
                    if (code >= 100 && code < 800) ag_exec_cmd(app, (int)code);
                } else if (cls == IDCMP_MOUSEBUTTONS) {
                    if (code == SELECTDOWN) {
                        int dbl = DoubleClick(ctx.last_sec, ctx.last_mic, sec, mic) &&
                                  abs(mx - ctx.last_mx) < 6 && abs(my - ctx.last_my) < 6;
                        ctx.last_sec = sec; ctx.last_mic = mic;
                        ctx.last_mx = mx;   ctx.last_my = my;
                        ag_handle_mouse_down(app, mx, my, 0, dbl, mods);
                    } else if (code == SELECTUP) {
                        ag_handle_mouse_up(app, mx, my, 0);
                    }
                } else if (cls == IDCMP_MOUSEMOVE) {
                    ag_handle_mouse_move(app, mx, my, mods);
                } else if (cls == IDCMP_VANILLAKEY) {
                    if (code == 9) ag_handle_key(app, AG_KEY_TAB, 0, mods);
                    else if (code == 8) ag_handle_key(app, AG_KEY_BACKSPACE, 0, mods);
                    else if (code == 13) ag_handle_key(app, AG_KEY_RETURN, 0, mods);
                    else if (code == 27) ag_handle_key(app, AG_KEY_ESC, 0, mods);
                    else if (code == 127) ag_handle_key(app, AG_KEY_DELETE, 0, mods);
                    else if (code >= 32 && code < 127) ag_handle_key(app, AG_KEY_NONE, (char)code, mods);
                } else if (cls == IDCMP_RAWKEY) {
                    if (code == 0x4F) ag_handle_key(app, AG_KEY_LEFT, 0, mods);
                    else if (code == 0x4E) ag_handle_key(app, AG_KEY_RIGHT, 0, mods);
                    else if (code == 0x4C) ag_handle_key(app, AG_KEY_UP, 0, mods);
                    else if (code == 0x4D) ag_handle_key(app, AG_KEY_DOWN, 0, mods);
                    else if (code == 0x46) ag_handle_key(app, AG_KEY_DELETE, 0, mods);
                }
            }
        }
    }

cleanup:
    if (ctx.rexx_port) {
        Forbid();
        if (ctx.rexx_port->mp_Node.ln_Name) RemPort(ctx.rexx_port);
        handle_arexx_messages(app, &ctx);
        Permit();
        DeleteMsgPort(ctx.rexx_port);
    }
    if (ToolbarBase && ctx.window) {
        if (ctx.tb_top) {
            ag_tb_DetachWindow(ToolbarBase, ctx.window, TB_DOCK_TOP);
            ag_tb_Dispose(ToolbarBase, ctx.tb_top);
        }
        ag_tb_SetWindowMenu(ToolbarBase, ctx.window, NULL, FALSE);
    }
    if (ctx.window) {
        if (ctx.menu_strip) ClearMenuStrip(ctx.window);
        CloseWindow(ctx.window);
    }
    if (ctx.menu_strip) FreeMenus(ctx.menu_strip);
    if (ctx.visual_info) FreeVisualInfo(ctx.visual_info);
    if (ctx.screen) UnlockPubScreen(NULL, ctx.screen);
    free(ctx.chunky_buf);
    if (RexxSysBase)   CloseLibrary((struct Library *)RexxSysBase);
    if (ToolbarBase)   CloseLibrary(ToolbarBase);
    if (DataTypesBase) CloseLibrary(DataTypesBase);
    if (IFFParseBase)  CloseLibrary(IFFParseBase);
    if (AslBase)       CloseLibrary(AslBase);
    if (CyberGfxBase)  CloseLibrary(CyberGfxBase);
    if (GadToolsBase)  CloseLibrary(GadToolsBase);
    if (GfxBase)       CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    return 0;
}

#endif /* __AMIGA__ */
