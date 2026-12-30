#ifdef __AMIGA__

#include "ap.h"
#include "cgx_minimal.h"
#include "toolbar_minimal.h"

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/asl.h>
#include <proto/icon.h>
#include <proto/iffparse.h>
#include <proto/datatypes.h>
#include <proto/rexxsyslib.h>
#include <clib/alib_protos.h>
#include <dos/dos.h>
#include <dos/datetime.h>
#include <exec/memory.h>
#include <graphics/modeid.h>
#include <graphics/rastport.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <libraries/gadtools.h>
#include <libraries/asl.h>
#include <libraries/iffparse.h>
#include <devices/clipboard.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#include <datatypes/textclass.h>
#include <rexx/rxslib.h>
#include <rexx/storage.h>
#include <rexx/errors.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char ap_ver_cookie[]   = "$VER: AiPage " AP_VERSION " (" AP_DATE ") Amiga 68060 (toolbar.library RTG/AGA ARexx)";
const char ap_stack_cookie[] = "$STACK:262144";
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

/* Complete 6-menu Professional Page 2.0 + Toolbars menu strip */
static struct NewMenu ap_newmenu[] = {
    { NM_TITLE, (STRPTR)"Project", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"New",                      (STRPTR)"N", 0, 0, (APTR)AP_CMD_NEW },
    { NM_ITEM,  (STRPTR)"Open...",                  (STRPTR)"O", 0, 0, (APTR)AP_CMD_OPEN },
    { NM_ITEM,  (STRPTR)"Save",                     (STRPTR)"S", 0, 0, (APTR)AP_CMD_SAVE },
    { NM_ITEM,  (STRPTR)"Save As...",               (STRPTR)"W", 0, 0, (APTR)AP_CMD_SAVE_AS },
    { NM_ITEM,  (STRPTR)"Save As Format",           0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"Microsoft Word (.docx)...",0,           0, 0, (APTR)AP_CMD_SAVE_DOCX },
    { NM_SUB,   (STRPTR)"Rich Text (.rtf)...",      0,           0, 0, (APTR)AP_CMD_SAVE_RTF },
    { NM_ITEM,  (STRPTR)"Export",                   0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"PDF Document (.pdf)...",   0,           0, 0, (APTR)AP_CMD_EXPORT_PDF_DOC },
    { NM_SUB,   (STRPTR)"PDF Current Sheet...",     0,           0, 0, (APTR)AP_CMD_EXPORT_PDF_PAGE },
    { NM_SUB,   (STRPTR)"PDF Selection...",         0,           0, 0, (APTR)AP_CMD_EXPORT_PDF_SEL },
    { NM_SUB,   (STRPTR)"DataType Graphic...",      0,           0, 0, (APTR)AP_CMD_EXPORT_DT_IMG },
    { NM_SUB,   (STRPTR)"IFF FTXT Text...",         0,           0, 0, (APTR)AP_CMD_EXPORT_DT_TXT },
    { NM_ITEM,  (STRPTR)"Import",                   0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"Any DataType / File...",   (STRPTR)"E", 0, 0, (APTR)AP_CMD_IMPORT_ANY },
    { NM_SUB,   (STRPTR)"Graphic (ILBM/PNG/BMP/DT)...", 0,       0, 0, (APTR)AP_CMD_IMPORT_GFX },
    { NM_SUB,   (STRPTR)"Text / Article...",        0,           0, 0, (APTR)AP_CMD_IMPORT_TEXT },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Run ARexx Macro...",       (STRPTR)"R", 0, 0, (APTR)AP_CMD_REXX_RUN },
    { NM_ITEM,  (STRPTR)"Information...",           (STRPTR)"I", 0, 0, (APTR)AP_CMD_DOC_INFO },
    { NM_ITEM,  (STRPTR)"Output / Print PDF...",    (STRPTR)"P", 0, 0, (APTR)AP_CMD_PRINT },
    { NM_ITEM,  (STRPTR)"Help...",                  0,           0, 0, (APTR)AP_CMD_HELP },
    { NM_ITEM,  (STRPTR)"About AiPage...",          0,           0, 0, (APTR)AP_CMD_ABOUT },
    { NM_ITEM,  (STRPTR)"Quit",                     (STRPTR)"Q", 0, 0, (APTR)AP_CMD_QUIT },

    { NM_TITLE, (STRPTR)"Page", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Add Page After",           0,           0, 0, (APTR)AP_CMD_PAGE_ADD },
    { NM_ITEM,  (STRPTR)"Insert Page Before",       0,           0, 0, (APTR)AP_CMD_PAGE_INSERT_BEFORE },
    { NM_ITEM,  (STRPTR)"Delete Page",              0,           0, 0, (APTR)AP_CMD_PAGE_DELETE },
    { NM_ITEM,  (STRPTR)"Go To Page...",            (STRPTR)"G", 0, 0, (APTR)AP_CMD_PAGE_GOTO },
    { NM_ITEM,  (STRPTR)"Alter Page Setup...",      0,           0, 0, (APTR)AP_CMD_PAGE_SETUP },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Make Template",            0,           0, 0, (APTR)AP_CMD_PAGE_MAKE_TMPL },
    { NM_ITEM,  (STRPTR)"Edit Body Page",           0,           0, 0, (APTR)AP_CMD_PAGE_EDIT_BODY },
    { NM_ITEM,  (STRPTR)"Edit Odd Template",        0,           0, 0, (APTR)AP_CMD_PAGE_EDIT_TMPL_ODD },
    { NM_ITEM,  (STRPTR)"Edit Even Template",       0,           0, 0, (APTR)AP_CMD_PAGE_EDIT_TMPL_EVEN },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Fit Page Width",           0,           0, 0, (APTR)AP_CMD_VIEW_FIT_WIDTH },
    { NM_ITEM,  (STRPTR)"Fit Whole Page",           0,           0, 0, (APTR)AP_CMD_VIEW_FIT_PAGE },
    { NM_ITEM,  (STRPTR)"Fit Selection",            0,           0, 0, (APTR)AP_CMD_VIEW_FIT_SEL },
    { NM_ITEM,  (STRPTR)"View 25%",                 0,           0, 0, (APTR)AP_CMD_VIEW_25 },
    { NM_ITEM,  (STRPTR)"View 50%",                 0,           0, 0, (APTR)AP_CMD_VIEW_50 },
    { NM_ITEM,  (STRPTR)"View 75%",                 0,           0, 0, (APTR)AP_CMD_VIEW_75 },
    { NM_ITEM,  (STRPTR)"View 100%",                0,           0, 0, (APTR)AP_CMD_VIEW_100 },
    { NM_ITEM,  (STRPTR)"View 125%",                0,           0, 0, (APTR)AP_CMD_VIEW_125 },
    { NM_ITEM,  (STRPTR)"View 150%",                0,           0, 0, (APTR)AP_CMD_VIEW_150 },
    { NM_ITEM,  (STRPTR)"View 200%",                0,           0, 0, (APTR)AP_CMD_VIEW_200 },
    { NM_ITEM,  (STRPTR)"View 300%",                0,           0, 0, (APTR)AP_CMD_VIEW_300 },
    { NM_ITEM,  (STRPTR)"View 400%",                0,           0, 0, (APTR)AP_CMD_VIEW_400 },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Cycle Screen DPI",         0,           0, 0, (APTR)AP_CMD_DPI_CYCLE },
    { NM_ITEM,  (STRPTR)"AGA 2:1 Aspect Ratio",     0,           0, 0, (APTR)AP_CMD_TOGGLE_ASPECT_2X },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Toggle Rulers",            0,           0, 0, (APTR)AP_CMD_TOGGLE_RULERS },
    { NM_ITEM,  (STRPTR)"Toggle Grid",              0,           0, 0, (APTR)AP_CMD_TOGGLE_GRID },
    { NM_ITEM,  (STRPTR)"Snap to Grid",             0,           0, 0, (APTR)AP_CMD_TOGGLE_SNAP },

    { NM_TITLE, (STRPTR)"Box", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Insert Text Block",        (STRPTR)"T", 0, 0, (APTR)AP_CMD_BOX_NEW_TEXT },
    { NM_ITEM,  (STRPTR)"Insert Graphic Box",       (STRPTR)"K", 0, 0, (APTR)AP_CMD_BOX_NEW_GFX },
    { NM_ITEM,  (STRPTR)"Insert Rule / Line",       0,           0, 0, (APTR)AP_CMD_BOX_NEW_LINE },
    { NM_ITEM,  (STRPTR)"Insert Shaded Rect",       0,           0, 0, (APTR)AP_CMD_BOX_NEW_RECT },
    { NM_ITEM,  (STRPTR)"Insert Oval",              0,           0, 0, (APTR)AP_CMD_BOX_NEW_OVAL },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Show Active",              0,           0, 0, (APTR)AP_CMD_BOX_SHOW_ACTIVE },
    { NM_ITEM,  (STRPTR)"Clone Active",             (STRPTR)"H", 0, 0, (APTR)AP_CMD_BOX_CLONE },
    { NM_ITEM,  (STRPTR)"Delete Active",            0,           0, 0, (APTR)AP_CMD_BOX_DELETE },
    { NM_ITEM,  (STRPTR)"Alter Active...",          0,           0, 0, (APTR)AP_CMD_BOX_ALTER },
    { NM_ITEM,  (STRPTR)"Mop Contents",             0,           0, 0, (APTR)AP_CMD_BOX_MOP },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Box to Front",             (STRPTR)"F", 0, 0, (APTR)AP_CMD_BOX_TO_FRONT },
    { NM_ITEM,  (STRPTR)"Box to Back",              (STRPTR)"B", 0, 0, (APTR)AP_CMD_BOX_TO_BACK },
    { NM_ITEM,  (STRPTR)"Link Text Boxes",          0,           0, 0, (APTR)AP_CMD_BOX_LINK },
    { NM_ITEM,  (STRPTR)"Unlink Box",               0,           0, 0, (APTR)AP_CMD_BOX_UNLINK },
    { NM_ITEM,  (STRPTR)"Lock / Unlock",            0,           0, 0, (APTR)AP_CMD_BOX_LOCK },
    { NM_ITEM,  (STRPTR)"Toggle Text Wrap",         0,           0, 0, (APTR)AP_CMD_BOX_WRAP },

    { NM_TITLE, (STRPTR)"Style", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Open Outline Font...",     (STRPTR)"=", 0, 0, (APTR)AP_CMD_FONT_OPEN },
    { NM_ITEM,  (STRPTR)"Font Picker...",           0,           0, 0, (APTR)AP_CMD_FONT_PICKER },
    { NM_ITEM,  (STRPTR)"Workbench Font...",        (STRPTR)"-", 0, 0, (APTR)AP_CMD_FONT_WORKBENCH },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Plain",                    0,           0, 0, (APTR)AP_CMD_STYLE_PLAIN },
    { NM_ITEM,  (STRPTR)"Bold",                     0,           0, 0, (APTR)AP_CMD_STYLE_BOLD },
    { NM_ITEM,  (STRPTR)"Italic",                   0,           0, 0, (APTR)AP_CMD_STYLE_ITALIC },
    { NM_ITEM,  (STRPTR)"Underline",                0,           0, 0, (APTR)AP_CMD_STYLE_UNDER },
    { NM_ITEM,  (STRPTR)"Strikethrough",            0,           0, 0, (APTR)AP_CMD_STYLE_STRIKE },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Align Left",               0,           0, 0, (APTR)AP_CMD_ALIGN_LEFT },
    { NM_ITEM,  (STRPTR)"Align Center",             0,           0, 0, (APTR)AP_CMD_ALIGN_CENTER },
    { NM_ITEM,  (STRPTR)"Align Right",              0,           0, 0, (APTR)AP_CMD_ALIGN_RIGHT },
    { NM_ITEM,  (STRPTR)"Justify",                  0,           0, 0, (APTR)AP_CMD_ALIGN_JUSTIFY },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Tag: Body Text",           0,           0, 0, (APTR)AP_CMD_TAG_BODY },
    { NM_ITEM,  (STRPTR)"Tag: Headline",            0,           0, 0, (APTR)AP_CMD_TAG_HEADLINE },
    { NM_ITEM,  (STRPTR)"Tag: Subhead",             0,           0, 0, (APTR)AP_CMD_TAG_SUBHEAD },
    { NM_ITEM,  (STRPTR)"Tag: Pull Quote",          0,           0, 0, (APTR)AP_CMD_TAG_QUOTE },
    { NM_ITEM,  (STRPTR)"Tag: Caption",             0,           0, 0, (APTR)AP_CMD_TAG_CAPTION },

    { NM_TITLE, (STRPTR)"Edit", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Undo",                     (STRPTR)"Z", 0, 0, (APTR)AP_CMD_UNDO },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Cut",                      (STRPTR)"X", 0, 0, (APTR)AP_CMD_CUT },
    { NM_ITEM,  (STRPTR)"Copy",                     (STRPTR)"C", 0, 0, (APTR)AP_CMD_COPY },
    { NM_ITEM,  (STRPTR)"Paste",                    (STRPTR)"V", 0, 0, (APTR)AP_CMD_PASTE },
    { NM_ITEM,  (STRPTR)"Paste Plain Text",         0,           0, 0, (APTR)AP_CMD_PASTE_PLAIN },
    { NM_ITEM,  (STRPTR)"Cycle Clipboard Unit (0-9)",0,          0, 0, (APTR)AP_CMD_CLIP_UNIT_CYCLE },
    { NM_ITEM,  (STRPTR)"Clear Clipboard",          0,           0, 0, (APTR)AP_CMD_CLIP_CLEAR },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Select All",               (STRPTR)"A", 0, 0, (APTR)AP_CMD_SELECT_ALL },
    { NM_ITEM,  (STRPTR)"Find Text...",             0,           0, 0, (APTR)AP_CMD_FIND },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Check Spelling (Post-Work)...", (STRPTR)"L", 0, 0, (APTR)AP_CMD_SPELL_CHECK },
    { NM_ITEM,  (STRPTR)"Live Spell Check (UK)",    0, CHECKIT | MENUTOGGLE | CHECKED, 0, (APTR)AP_CMD_SPELL_TOGGLE_LIVE },
    { NM_ITEM,  (STRPTR)"Clear Spell Marks",        0,           0, 0, (APTR)AP_CMD_SPELL_CLEAR },
    { NM_ITEM,  NM_BARLABEL,                        0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Insert Date",              0,           0, 0, (APTR)AP_CMD_INSERT_DATE },
    { NM_ITEM,  (STRPTR)"Insert Page #",            0,           0, 0, (APTR)AP_CMD_INSERT_PAGENO },

    { NM_TITLE, (STRPTR)"Toolbars", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Tabbed Toolbars",          0, CHECKIT | MENUTOGGLE | CHECKED, 0, (APTR)AP_CMD_TB_TABBED },
    { NM_ITEM,  NM_BARLABEL,                        0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Tab: File & View",         0, 0, 0, (APTR)AP_CMD_TB_TAB_FILE },
    { NM_ITEM,  (STRPTR)"Tab: Tools",               0, 0, 0, (APTR)AP_CMD_TB_TAB_TOOLS },
    { NM_ITEM,  (STRPTR)"Tab: Typography",          0, 0, 0, (APTR)AP_CMD_TB_TAB_TYPE },
    { NM_ITEM,  (STRPTR)"Tab: Insert & Export",     0, 0, 0, (APTR)AP_CMD_TB_TAB_INSERT },
    { NM_ITEM,  NM_BARLABEL,                        0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Show All Toolbars",        0, 0, 0, (APTR)AP_CMD_TB_SHOW_ALL },
    { NM_ITEM,  (STRPTR)"Hide All Toolbars",        0, 0, 0, (APTR)AP_CMD_TB_HIDE_ALL },

    { NM_END, NULL, 0, 0, 0, 0 }
};

typedef struct ApAmigaCtx {
    struct Screen  *screen;
    int             own_screen;
    int             is_rtg;
    struct Window  *window;
    APTR            visual_info;
    struct Menu    *menu_strip;
    APTR            tb_top;
    struct MsgPort *rexx_port;
    char            rexx_name[48];
    int             rexx_pending;
    uint8_t        *chunky_buf;
    size_t          chunky_cap;
    char            title_buf[192];
    ULONG           last_sec;
    ULONG           last_mic;
    int             last_mx;
    int             last_my;
} ApAmigaCtx;

/* ---- Directory listing for outline_font.c ---- */
int fw_plat_list_dir(const char *dir, FwDirEntry *entries, int max_entries)
{
    BPTR lock;
    struct FileInfoBlock *fib;
    int cnt = 0;
    if (!dir || !entries || max_entries <= 0) return 0;
    lock = Lock((CONST_STRPTR)dir, ACCESS_READ);
    if (!lock) return 0;
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (fib && Examine(lock, fib)) {
        while (ExNext(lock, fib) && cnt < max_entries) {
            fw_strlcpy(entries[cnt].name, (const char *)fib->fib_FileName, sizeof(entries[cnt].name));
            entries[cnt].is_dir = (fib->fib_DirEntryType > 0) ? 1 : 0;
            entries[cnt].size   = (long)fib->fib_Size;
            cnt++;
        }
    }
    if (fib) FreeDosObject(DOS_FIB, fib);
    UnLock(lock);
    return cnt;
}

/* ---- Native AmigaOS Clipboard (iffparse.library units 0..9) ---- */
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
            ULONG form_type = fw_read_be32(data + 8);
            if (PushChunk(iff, form_type, ID_FORM, IFFSIZE_UNKNOWN) == 0) {
                size_t pos = 12;
                ok = 1;
                while (pos + 8 <= len) {
                    ULONG cid = fw_read_be32(data + pos);
                    ULONG clen = fw_read_be32(data + pos + 4);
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
    uint8_t *buf = NULL;
    size_t blen = 0, bcap = 0;
    ULONG form_type = 0;
    if (!IFFParseBase || !out || !out_len) return 0;
    *out = NULL; *out_len = 0;
    if (unit < 0 || unit > 9) unit = 0;
    iff = AllocIFF();
    if (!iff) return 0;
    iff->iff_Stream = (ULONG)OpenClipboard((ULONG)unit);
    if (iff->iff_Stream) {
        InitIFFasClip(iff);
        if (OpenIFF(iff, IFFF_READ) == 0) {
            LONG err;
            /* Reserve 12-byte FORM header */
            bcap = 4096;
            buf = (uint8_t *)malloc(bcap);
            blen = 12;
            while (buf && (err = ParseIFF(iff, IFFPARSE_RAWSTEP)) != IFFERR_EOF) {
                struct ContextNode *cn = CurrentChunk(iff);
                if (err == IFFERR_EOC || !cn) continue;
                if (cn->cn_ID == ID_FORM) { form_type = cn->cn_Type; continue; }
                if (cn->cn_Size > 0 && cn->cn_Size < 8 * 1024 * 1024) {
                    size_t pad = (size_t)cn->cn_Size & 1U;
                    size_t need = blen + 8 + (size_t)cn->cn_Size + pad;
                    if (need > bcap) {
                        size_t nc = bcap * 2;
                        while (nc < need) nc *= 2;
                        uint8_t *nb = (uint8_t *)realloc(buf, nc);
                        if (!nb) { free(buf); buf = NULL; break; }
                        buf = nb; bcap = nc;
                    }
                    fw_write_be32(buf + blen, cn->cn_ID);
                    fw_write_be32(buf + blen + 4, (uint32_t)cn->cn_Size);
                    ReadChunkBytes(iff, buf + blen + 8, cn->cn_Size);
                    blen += 8 + (size_t)cn->cn_Size;
                    if (pad) buf[blen++] = 0;
                }
            }
            CloseIFF(iff);
        }
        CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    }
    FreeIFF(iff);
    if (buf && blen > 12 && form_type != 0) {
        memcpy(buf, "FORM", 4);
        fw_write_be32(buf + 4, (uint32_t)(blen - 8));
        fw_write_be32(buf + 8, form_type);
        *out = buf;
        *out_len = blen;
        return 1;
    }
    free(buf);
    return 0;
}

/* ---- Native AmigaOS DataTypes picture & text loaders ---- */
static int amiga_dt_load_picture_src(ULONG src_type, APTR src_name, uint32_t **out_argb, int *out_w, int *out_h)
{
    Object *obj;
    struct BitMapHeader *bmhd = NULL;
    uint32_t *px;
    if (!DataTypesBase || !out_argb || !out_w || !out_h) return 0;
    obj = NewDTObject(src_name,
                      DTA_SourceType, src_type,
                      DTA_GroupID, GID_PICTURE,
                      PDTA_DestMode, PMODE_V43,
                      PDTA_Remap, FALSE,
                      TAG_DONE);
    if (!obj) return 0;
    if (GetDTAttrs(obj, PDTA_BitMapHeader, (ULONG)&bmhd, TAG_DONE) && bmhd &&
        bmhd->bmh_Width > 0 && bmhd->bmh_Height > 0 &&
        bmhd->bmh_Width <= 2048 && bmhd->bmh_Height <= 2048) {
        int w = (int)bmhd->bmh_Width;
        int h = (int)bmhd->bmh_Height;
        px = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
        if (px) {
            struct pdtBlitPixelArray bpa;
            memset(&bpa, 0, sizeof(bpa));
            bpa.MethodID          = PDTM_READPIXELARRAY;
            bpa.pbpa_PixelData    = px;
            bpa.pbpa_PixelFormat  = PBPAFMT_ARGB;
            bpa.pbpa_PixelArrayMod= (ULONG)(w * 4);
            bpa.pbpa_Left         = 0;
            bpa.pbpa_Top          = 0;
            bpa.pbpa_Width        = (ULONG)w;
            bpa.pbpa_Height       = (ULONG)h;
            DoMethodA(obj, (Msg)&bpa);
            *out_argb = px;
            *out_w = w;
            *out_h = h;
            DisposeDTObject(obj);
            return 1;
        }
    }
    DisposeDTObject(obj);
    return 0;
}

static int amiga_dt_load_picture(const char *path, uint32_t **out_argb, int *out_w, int *out_h)
{
    return amiga_dt_load_picture_src(DTST_FILE, (APTR)path, out_argb, out_w, out_h);
}

static int amiga_dt_load_clip_picture(int unit, uint32_t **out_argb, int *out_w, int *out_h)
{
    return amiga_dt_load_picture_src(DTST_CLIPBOARD, (APTR)(uintptr_t)unit, out_argb, out_w, out_h);
}

static int amiga_dt_load_text(const char *path, char **out_text, size_t *out_len)
{
    Object *obj;
    STRPTR buf = NULL;
    ULONG blen = 0;
    if (!DataTypesBase || !path || !out_text || !out_len) return 0;
    obj = NewDTObject((APTR)path, DTA_SourceType, DTST_FILE, DTA_GroupID, GID_TEXT, TAG_DONE);
    if (!obj) return 0;
    if (GetDTAttrs(obj, TDTA_Buffer, (ULONG)&buf, TDTA_BufferLen, (ULONG)&blen, TAG_DONE) && buf && blen > 0) {
        char *copy = (char *)malloc(blen + 1);
        if (copy) {
            memcpy(copy, buf, blen);
            copy[blen] = '\0';
            *out_text = copy;
            *out_len = (size_t)blen;
            DisposeDTObject(obj);
            return 1;
        }
    }
    DisposeDTObject(obj);
    return 0;
}

/* ---- ASL File & Font Requesters ---- */
static int amiga_file_req(ApApp *app, int is_save, const char *title,
                          const char *dir, const char *def_file,
                          char *out_path, size_t out_cap)
{
    ApAmigaCtx *ctx = (ApAmigaCtx *)app->plat_ctx;
    struct FileRequester *fr;
    int ok = 0;
    if (!AslBase || !ctx || !ctx->window) return 0;
    fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_Window, (ULONG)ctx->window,
        ASLFR_TitleText, (ULONG)(title ? title : "Select File"),
        ASLFR_InitialDrawer, (ULONG)(dir ? dir : ""),
        ASLFR_InitialFile, (ULONG)(def_file ? def_file : ""),
        ASLFR_DoSaveMode, is_save ? TRUE : FALSE,
        TAG_DONE);
    if (!fr) return 0;
    if (AslRequest(fr, NULL) && fr->fr_File && fr->fr_File[0]) {
        if (fr->fr_Drawer && fr->fr_Drawer[0]) {
            size_t dl = strlen((const char *)fr->fr_Drawer);
            char sep = (fr->fr_Drawer[dl - 1] == ':' || fr->fr_Drawer[dl - 1] == '/') ? '\0' : '/';
            if (sep) snprintf(out_path, out_cap, "%s/%s", (const char *)fr->fr_Drawer, (const char *)fr->fr_File);
            else snprintf(out_path, out_cap, "%s%s", (const char *)fr->fr_Drawer, (const char *)fr->fr_File);
        } else {
            fw_strlcpy(out_path, (const char *)fr->fr_File, out_cap);
        }
        ok = 1;
    }
    FreeAslRequest(fr);
    return ok;
}

static int amiga_font_req(ApApp *app, char *out_name, size_t name_cap, int *out_size)
{
    ApAmigaCtx *ctx = (ApAmigaCtx *)app->plat_ctx;
    struct FontRequester *fr;
    int ok = 0;
    if (!AslBase || !ctx || !ctx->window) return 0;
    fr = (struct FontRequester *)AllocAslRequestTags(ASL_FontRequest,
        ASLFO_Window, (ULONG)ctx->window,
        ASLFO_TitleText, (ULONG)"Select Workbench / Intuition Font",
        TAG_DONE);
    if (!fr) return 0;
    if (AslRequest(fr, NULL) && fr->fo_Attr.ta_Name) {
        fw_strlcpy(out_name, (const char *)fr->fo_Attr.ta_Name, name_cap);
        if (out_size) *out_size = (int)fr->fo_Attr.ta_YSize;
        ok = 1;
    }
    FreeAslRequest(fr);
    return ok;
}

static void amiga_get_date_str(char *buf, size_t cap)
{
    struct DateTime dt;
    char dstr[32], tstr[32];
    memset(&dt, 0, sizeof(dt));
    DateStamp(&dt.dat_Stamp);
    dt.dat_Format = FORMAT_DOS;
    dt.dat_StrDate = (UBYTE *)dstr;
    dt.dat_StrTime = (UBYTE *)tstr;
    if (DateToStr(&dt)) fw_strlcpy(buf, dstr, cap);
    else fw_strlcpy(buf, AP_DATE, cap);
}

/* ---- toolbar.library v47 setup (window-attached menus + optional docked strip) ---- */
static void add_tb_tile(APTR strip, UWORD id, UWORD flags, UWORD gtype, APTR gdata, const char *tip)
{
    struct FwToolbarTile tile;
    memset(&tile, 0, sizeof(tile));
    tile.tile_id   = id;
    tile.menu_code = 0xFFFFU;
    tile.flags     = flags;
    tile.gfx_type  = gtype;
    tile.gfx_data  = gdata;
    tile.gfx_w     = (gtype == TBG_ARGB32) ? AP_ICON_DIM : 0;
    tile.gfx_h     = (gtype == TBG_ARGB32) ? AP_ICON_DIM : 0;
    tile.tooltip   = tip;
    fw_tb_AddTileStruct(ToolbarBase, strip, &tile);
}

static void setup_toolbar_lib(ApApp *app, ApAmigaCtx *ctx)
{
    struct TagItem tags[6];
    if (!app->opts.use_toolbar) return;
    ToolbarBase = OpenLibrary((CONST_STRPTR)TOOLBARNAME, TOOLBAR_VERSION);
    if (!ToolbarBase) return;

    if (app->opts.use_winmenu && ctx->menu_strip) {
        fw_tb_SetWindowMenu(ToolbarBase, ctx->window, ctx->menu_strip, TRUE);
    }

    tags[0].ti_Tag = TBA_DockEdge;   tags[0].ti_Data = TB_DOCK_TOP;
    tags[1].ti_Tag = TBA_TileWidth;  tags[1].ti_Data = 24;
    tags[2].ti_Tag = TBA_TileHeight; tags[2].ti_Data = 24;
    tags[3].ti_Tag = TBA_Padding;    tags[3].ti_Data = 2;
    tags[4].ti_Tag = TBA_Spacing;    tags[4].ti_Data = 2;
    tags[5].ti_Tag = TAG_DONE;       tags[5].ti_Data = 0;
    ctx->tb_top = fw_tb_CreateA(ToolbarBase, tags);
    if (ctx->tb_top) {
        add_tb_tile(ctx->tb_top, AP_CMD_NEW,             0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_NEW,    "New Publication");
        add_tb_tile(ctx->tb_top, AP_CMD_OPEN,            0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_OPEN,   "Open (.aipg)");
        add_tb_tile(ctx->tb_top, AP_CMD_SAVE,            0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_SAVE,   "Save (.aipg)");
        add_tb_tile(ctx->tb_top, AP_CMD_EXPORT_PDF_PAGE, 0, TBG_ARGB32,  (APTR)ap_get_toolbar_icon(AP_ICON_PDF),  "Export PDF");
        add_tb_tile(ctx->tb_top, AP_CMD_SAVE_DOCX,       0, TBG_ARGB32,  (APTR)ap_get_toolbar_icon(AP_ICON_WORD), "Save Word .docx");
        add_tb_tile(ctx->tb_top, 0,          TBF_SEPARATOR, TBG_NONE,    NULL, NULL);
        add_tb_tile(ctx->tb_top, AP_CMD_CUT,             0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_CUT,    "Cut");
        add_tb_tile(ctx->tb_top, AP_CMD_COPY,            0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_COPY,   "Copy");
        add_tb_tile(ctx->tb_top, AP_CMD_PASTE,           0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_PASTE,  "Paste");
        add_tb_tile(ctx->tb_top, AP_CMD_UNDO,            0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_UNDO,   "Undo");
        add_tb_tile(ctx->tb_top, 0,          TBF_SEPARATOR, TBG_NONE,    NULL, NULL);
        add_tb_tile(ctx->tb_top, AP_CMD_BOX_NEW_TEXT,    0, TBG_ARGB32,  (APTR)ap_get_toolbar_icon(AP_ICON_TEXTBOX), "Insert Text Box");
        add_tb_tile(ctx->tb_top, AP_CMD_BOX_NEW_GFX,     0, TBG_ARGB32,  (APTR)ap_get_toolbar_icon(AP_ICON_GFXBOX),  "Insert Graphic Box");
        add_tb_tile(ctx->tb_top, AP_CMD_ZOOM_OUT,        0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_ZOOMOUT,"Zoom Out");
        add_tb_tile(ctx->tb_top, AP_CMD_ZOOM_IN,         0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_ZOOMIN, "Zoom In");
        fw_tb_AttachWindow(ToolbarBase, ctx->window, ctx->tb_top, TB_DOCK_TOP);
        if (app->prefs.tabbed_toolbars) {
            /* Keep window-attached menus active; hide duplicate strip while tabbed bar is active */
            fw_tb_SetVisible(ToolbarBase, ctx->window, TB_DOCK_TOP, 0);
        }
    }
    fw_tb_RefreshWindowChrome(ToolbarBase, ctx->window);
    app->native_toolbar_active = 1;
}

static void sync_chrome_cb(ApApp *app)
{
    ApAmigaCtx *ctx = (ApAmigaCtx *)app->plat_ctx;
    if (!ctx || !ctx->window) return;
    snprintf(ctx->title_buf, sizeof(ctx->title_buf), "AiPage 2.0 - %.96s [Page %d/%d]%s",
             app->doc.filename, app->doc.cur_page + 1, app->doc.page_count,
             app->doc.modified ? " *" : "");
    SetWindowTitles(ctx->window, (CONST_STRPTR)ctx->title_buf, (CONST_STRPTR)"AiPage 2.0 (Amiga 68060)");
}

static void present_fb(ApApp *app, ApAmigaCtx *ctx)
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
                uint32_t lum = (r * 30 + g * 59 + b * 11) / 100;
                if (b > r + 40 && b > g + 20) ctx->chunky_buf[i] = 3;
                else if (lum > 210) ctx->chunky_buf[i] = 2;
                else if (lum < 80)  ctx->chunky_buf[i] = 1;
                else                ctx->chunky_buf[i] = 0;
            }
            WriteChunkyPixels(ctx->window->RPort, (UWORD)dx, (UWORD)dy,
                              (UWORD)(dx + cw - 1), (UWORD)(dy + ch - 1),
                              ctx->chunky_buf, (ULONG)cw);
        }
    }
}

/* ---- Native AmigaOS ARexx Host Port & Macro Launcher ---- */
static void amiga_rexx_open(ApApp *app, ApAmigaCtx *ctx)
{
    int idx;
    if (!RexxSysBase) return;
    ctx->rexx_port = CreateMsgPort();
    if (!ctx->rexx_port) return;

    Forbid();
    if (app->opts.rexx_port[0] && !FindPort((CONST_STRPTR)app->opts.rexx_port)) {
        fw_strlcpy(ctx->rexx_name, app->opts.rexx_port, sizeof(ctx->rexx_name));
    } else {
        for (idx = 1; idx <= 99; idx++) {
            snprintf(ctx->rexx_name, sizeof(ctx->rexx_name), "AIPAGE.%d", idx);
            if (!FindPort((CONST_STRPTR)ctx->rexx_name)) break;
        }
    }
    ctx->rexx_port->mp_Node.ln_Name = ctx->rexx_name;
    ctx->rexx_port->mp_Node.ln_Pri  = 0;
    AddPort(ctx->rexx_port);
    Permit();

    fw_strlcpy(app->rexx_port_name, ctx->rexx_name, sizeof(app->rexx_port_name));
}

static int amiga_rexx_exec(ApApp *app, const char *script_path)
{
    ApAmigaCtx *ctx = (ApAmigaCtx *)app->plat_ctx;
    struct MsgPort *rexx_master;
    struct RexxMsg *rmsg;
    if (!RexxSysBase || !ctx || !ctx->rexx_port || !script_path || !script_path[0]) return 0;

    rmsg = CreateRexxMsg(ctx->rexx_port, (CONST_STRPTR)"rexx", (CONST_STRPTR)ctx->rexx_name);
    if (!rmsg) return 0;
    rmsg->rm_Action = RXCOMM;
    rmsg->rm_Args[0] = (STRPTR)CreateArgstring((CONST_STRPTR)script_path, (ULONG)strlen(script_path));
    if (!rmsg->rm_Args[0]) {
        DeleteRexxMsg(rmsg);
        return 0;
    }

    Forbid();
    rexx_master = FindPort((CONST_STRPTR)"REXX");
    if (rexx_master) {
        PutMsg(rexx_master, (struct Message *)rmsg);
        ctx->rexx_pending++;
    }
    Permit();

    if (!rexx_master) {
        DeleteArgstring((UBYTE *)rmsg->rm_Args[0]);
        DeleteRexxMsg(rmsg);
        return 0; /* Fall back to built-in ARexx script runner */
    }
    ap_set_status(app, "Dispatched ARexx macro to RexxMast: %s", script_path);
    return 1;
}

static void amiga_rexx_drain(ApApp *app, ApAmigaCtx *ctx)
{
    struct RexxMsg *rmsg;
    if (!ctx->rexx_port || !RexxSysBase) return;
    while ((rmsg = (struct RexxMsg *)GetMsg(ctx->rexx_port)) != NULL) {
        if (rmsg->rm_Node.mn_Node.ln_Type == NT_REPLYMSG) {
            if (rmsg->rm_Args[0]) DeleteArgstring((UBYTE *)rmsg->rm_Args[0]);
            DeleteRexxMsg(rmsg);
            if (ctx->rexx_pending > 0) ctx->rexx_pending--;
        } else {
            char res[512];
            int rc = AP_REXX_ERROR;
            res[0] = '\0';
            if ((rmsg->rm_Action & RXCODEMASK) == RXCOMM && rmsg->rm_Args[0]) {
                rc = ap_rexx_dispatch(app, (const char *)rmsg->rm_Args[0], res, sizeof(res));
            }
            rmsg->rm_Result1 = (LONG)rc;
            if (rc == AP_REXX_OK && (rmsg->rm_Action & RXFF_RESULT) && res[0]) {
                rmsg->rm_Result2 = (LONG)CreateArgstring((CONST_STRPTR)res, (ULONG)strlen(res));
            } else {
                rmsg->rm_Result2 = 0;
            }
            ReplyMsg((struct Message *)rmsg);
        }
    }
}

static void amiga_rexx_close(ApAmigaCtx *ctx)
{
    struct RexxMsg *rmsg;
    if (!ctx->rexx_port) return;

    /* Wait for any pending outgoing RexxMast script replies */
    while (ctx->rexx_pending > 0) {
        WaitPort(ctx->rexx_port);
        while ((rmsg = (struct RexxMsg *)GetMsg(ctx->rexx_port)) != NULL) {
            if (rmsg->rm_Node.mn_Node.ln_Type == NT_REPLYMSG) {
                if (rmsg->rm_Args[0]) DeleteArgstring((UBYTE *)rmsg->rm_Args[0]);
                DeleteRexxMsg(rmsg);
                if (ctx->rexx_pending > 0) ctx->rexx_pending--;
            } else {
                rmsg->rm_Result1 = RC_FATAL;
                rmsg->rm_Result2 = 0;
                ReplyMsg((struct Message *)rmsg);
            }
        }
    }

    Forbid();
    RemPort(ctx->rexx_port);
    while ((rmsg = (struct RexxMsg *)GetMsg(ctx->rexx_port)) != NULL) {
        rmsg->rm_Result1 = RC_FATAL;
        rmsg->rm_Result2 = 0;
        ReplyMsg((struct Message *)rmsg);
    }
    Permit();

    DeleteMsgPort(ctx->rexx_port);
    ctx->rexx_port = NULL;
}

int ap_plat_run(ApApp *app)
{
    ApAmigaCtx ctx;
    memset(&ctx, 0, sizeof(ctx));

    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    GfxBase       = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
    GadToolsBase  = OpenLibrary((CONST_STRPTR)"gadtools.library", 39);
    CyberGfxBase  = OpenLibrary((CONST_STRPTR)"cybergraphics.library", 40);
    AslBase       = OpenLibrary((CONST_STRPTR)"asl.library", 38);
    IFFParseBase  = OpenLibrary((CONST_STRPTR)"iffparse.library", 37);
    DataTypesBase = OpenLibrary((CONST_STRPTR)"datatypes.library", 39);
    RexxSysBase   = (struct RxsLib *)OpenLibrary((CONST_STRPTR)"rexxsyslib.library", 36);

    if (!IntuitionBase || !GfxBase || !GadToolsBase) {
        printf("AiPage 2.0 requires AmigaOS 3.1+ (Kickstart v39+).\n");
        goto cleanup;
    }

    ctx.screen = LockPubScreen(NULL);
    if (!ctx.screen) goto cleanup;

    /* Register live Workbench/Intuition screen font into AiPage font manager */
    if (ctx.screen->RastPort.Font) {
        fw_fonts_register_wb_textfont(ctx.screen->RastPort.Font, NULL);
    }

    if (CyberGfxBase &&
        fw_cgx_GetCyberIDAttr(CyberGfxBase, CYBRIDATTR_DEPTH, GetVPModeID(&ctx.screen->ViewPort)) > 8) {
        ctx.is_rtg = 1;
    }

    /* Automatic AGA/PAL/NTSC non-laced 2:1 pixel aspect ratio detection */
    if (app->opts.aspect_override < 0 && !ctx.is_rtg &&
        ctx.screen->Width >= 600 && ctx.screen->Height <= 300) {
        app->prefs.aspect_2x = 1;
    }

    {
        int ww = app->opts.win_w > 320 ? app->opts.win_w : (ctx.screen->Width - 20);
        int wh = app->opts.win_h > 200 ? app->opts.win_h : (ctx.screen->Height - 30);
        if (ww > ctx.screen->Width)  ww = ctx.screen->Width;
        if (wh > ctx.screen->Height) wh = ctx.screen->Height;
        ctx.window = OpenWindowTags(NULL,
            WA_PubScreen, (ULONG)ctx.screen,
            WA_Left, 0, WA_Top, ctx.screen->BarHeight + 1,
            WA_Width, ww, WA_Height, wh,
            WA_MinWidth, 480, WA_MinHeight, 300,
            WA_MaxWidth, ctx.screen->Width, WA_MaxHeight, ctx.screen->Height,
            WA_Title, (ULONG)"AiPage 2.0",
            WA_ScreenTitle, (ULONG)"AiPage 2.0 (Amiga 68060 DTP)",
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
        ctx.menu_strip = CreateMenusA(ap_newmenu, NULL);
        if (ctx.menu_strip) {
            LayoutMenusA(ctx.menu_strip, ctx.visual_info, NULL);
            SetMenuStrip(ctx.window, ctx.menu_strip);
        }
    }

    app->plat_ctx                 = &ctx;
    app->plat_file_req            = amiga_file_req;
    app->plat_font_req            = amiga_font_req;
    app->plat_sync_chrome         = sync_chrome_cb;
    app->plat_get_date_str        = amiga_get_date_str;
    app->plat_clip_write          = amiga_clip_write;
    app->plat_clip_read           = amiga_clip_read;
    app->plat_dt_load_picture     = amiga_dt_load_picture;
    app->plat_dt_load_text        = amiga_dt_load_text;
    app->plat_dt_load_clip_picture= amiga_dt_load_clip_picture;
    app->plat_rexx_exec           = amiga_rexx_exec;

    amiga_rexx_open(app, &ctx);
    setup_toolbar_lib(app, &ctx);

    app->win_w = ctx.window->Width - ctx.window->BorderLeft - ctx.window->BorderRight;
    app->win_h = ctx.window->Height - ctx.window->BorderTop - ctx.window->BorderBottom;
    if (app->fit_mode != 0) ap_compute_fit_zoom(app);
    else ap_clamp_scroll(app);
    sync_chrome_cb(app);

    while (app->running) {
        struct IntuiMessage *im;
        ULONG win_mask  = 1UL << ctx.window->UserPort->mp_SigBit;
        ULONG rexx_mask = ctx.rexx_port ? (1UL << ctx.rexx_port->mp_SigBit) : 0UL;
        ULONG sigs;
        if (app->dirty_render) {
            ap_render_app(app);
            present_fb(app, &ctx);
        }
        sigs = Wait(win_mask | rexx_mask);
        if (rexx_mask && (sigs & rexx_mask)) {
            amiga_rexx_drain(app, &ctx);
        }
        while ((im = (struct IntuiMessage *)GetMsg(ctx.window->UserPort)) != NULL) {
            ULONG cls = im->Class;
            UWORD code = im->Code;
            UWORD qual = im->Qualifier;
            WORD  mx = im->MouseX - ctx.window->BorderLeft;
            WORD  my = im->MouseY - ctx.window->BorderTop;
            ULONG sec = im->Seconds, mic = im->Micros;
            ReplyMsg((struct Message *)im);

            uint32_t mods = 0;
            if (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) mods |= AP_MOD_SHIFT;
            if (qual & IEQUALIFIER_CONTROL) mods |= AP_MOD_CTRL;
            if (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) mods |= AP_MOD_ALT;
            if (qual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) mods |= AP_MOD_AMIGA;

            if (cls == IDCMP_CLOSEWINDOW) {
                app->running = 0;
            } else if (cls == IDCMP_NEWSIZE) {
                app->win_w = ctx.window->Width - ctx.window->BorderLeft - ctx.window->BorderRight;
                app->win_h = ctx.window->Height - ctx.window->BorderTop - ctx.window->BorderBottom;
                if (app->fit_mode != 0) ap_compute_fit_zoom(app);
                else ap_clamp_scroll(app);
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
                    if (cmd > 0) ap_exec_cmd(app, cmd);
                    mnum = mi->NextSelect;
                }
            } else if (cls == IDCMP_GADGETUP) {
                if (code >= 100 && code < 800) ap_exec_cmd(app, (int)code);
            } else if (cls == IDCMP_MOUSEBUTTONS) {
                if (code == SELECTDOWN) {
                    int dbl = DoubleClick(ctx.last_sec, ctx.last_mic, sec, mic) &&
                              abs(mx - ctx.last_mx) < 6 && abs(my - ctx.last_my) < 6;
                    ctx.last_sec = sec; ctx.last_mic = mic;
                    ctx.last_mx = mx;   ctx.last_my = my;
                    ap_handle_mouse_down(app, mx, my, 0, dbl, mods);
                } else if (code == SELECTUP) {
                    ap_handle_mouse_up(app, mx, my, 0);
                }
            } else if (cls == IDCMP_MOUSEMOVE) {
                ap_handle_mouse_move(app, mx, my, mods);
            } else if (cls == IDCMP_VANILLAKEY) {
                if (code == 8) ap_handle_key(app, AP_KEY_BACKSPACE, 0, mods);
                else if (code == 13) ap_handle_key(app, AP_KEY_RETURN, 0, mods);
                else if (code == 27) ap_handle_key(app, AP_KEY_ESC, 0, mods);
                else if (code == 127) ap_handle_key(app, AP_KEY_DELETE, 0, mods);
                else if (code >= 32 && code < 127) ap_handle_key(app, AP_KEY_NONE, (char)code, mods);
            } else if (cls == IDCMP_RAWKEY) {
                if (code == 0x4F) ap_handle_key(app, AP_KEY_LEFT, 0, mods);
                else if (code == 0x4E) ap_handle_key(app, AP_KEY_RIGHT, 0, mods);
                else if (code == 0x4C) ap_handle_key(app, AP_KEY_UP, 0, mods);
                else if (code == 0x4D) ap_handle_key(app, AP_KEY_DOWN, 0, mods);
                else if (code == 0x46) ap_handle_key(app, AP_KEY_DELETE, 0, mods);
            }
        }
    }

cleanup:
    amiga_rexx_close(&ctx);
    if (ToolbarBase && ctx.window) {
        if (ctx.tb_top) {
            fw_tb_DetachWindow(ToolbarBase, ctx.window, TB_DOCK_TOP);
            fw_tb_Dispose(ToolbarBase, ctx.tb_top);
        }
        fw_tb_SetWindowMenu(ToolbarBase, ctx.window, NULL, FALSE);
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
