#ifdef __AMIGA__

#include "aisheet.h"
#include "cgx_minimal.h"
#include "toolbar_minimal.h"

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/asl.h>
#include <proto/diskfont.h>
#include <proto/iffparse.h>
#include <proto/datatypes.h>
#include <proto/rexxsyslib.h>
#include <dos/dos.h>
#include <dos/datetime.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <graphics/displayinfo.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <libraries/asl.h>
#include <libraries/diskfont.h>
#include <libraries/iffparse.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#include <datatypes/textclass.h>
#include <rexx/rxslib.h>
#include <rexx/storage.h>
#include <rexx/errors.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Embedded AmigaDOS version & stack cookies */
const char as_ver_cookie[]   = "$VER: AiSheet " AS_VERSION " (" AS_DATE ") Amiga 68060 (Final Calc English Edition)";
const char as_stack_cookie[] = "$STACK:262144";
unsigned long __stack = 262144;

struct IntuitionBase *IntuitionBase = NULL;
struct GfxBase       *GfxBase       = NULL;
struct Library       *GadToolsBase  = NULL;
struct Library       *CyberGfxBase  = NULL;
struct Library       *ToolbarBase   = NULL;
struct Library       *AslBase       = NULL;
struct Library       *DiskfontBase  = NULL;
struct Library       *IFFParseBase  = NULL;
struct Library       *DataTypesBase = NULL;
struct RxsLib        *RexxSysBase   = NULL;

#ifndef MAKE_ID
#define MAKE_ID(a,b,c,d) (((ULONG)(a)<<24)|((ULONG)(b)<<16)|((ULONG)(c)<<8)|(ULONG)(d))
#endif

/* Complete 9-menu AiSheet (Final Calc English) menu strip */
static struct NewMenu as_newmenu[] = {
    { NM_TITLE, (STRPTR)"Project", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"New",                    (STRPTR)"N", 0, 0, (APTR)AS_CMD_NEW },
    { NM_ITEM,  (STRPTR)"Open...",                (STRPTR)"O", 0, 0, (APTR)AS_CMD_OPEN },
    { NM_ITEM,  (STRPTR)"Save",                   (STRPTR)"S", 0, 0, (APTR)AS_CMD_SAVE },
    { NM_ITEM,  (STRPTR)"Save As...",             (STRPTR)"W", 0, 0, (APTR)AS_CMD_SAVEAS },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Save As Excel (.xlsx)...",0,          0, 0, (APTR)AS_CMD_SAVE_XLSX },
    { NM_ITEM,  (STRPTR)"Save As Excel (.xls)...", 0,          0, 0, (APTR)AS_CMD_SAVE_XLS },
    { NM_ITEM,  (STRPTR)"Save As Lotus 1-2-3...", 0,           0, 0, (APTR)AS_CMD_SAVE_WK1 },
    { NM_ITEM,  (STRPTR)"Save As OpenDoc (.ods)...",0,         0, 0, (APTR)AS_CMD_SAVE_ODS },
    { NM_ITEM,  (STRPTR)"Save As SYLK (.slk)...", 0,           0, 0, (APTR)AS_CMD_SAVE_SLK },
    { NM_ITEM,  (STRPTR)"Save As DIF (.dif)...",  0,           0, 0, (APTR)AS_CMD_SAVE_DIF },
    { NM_ITEM,  (STRPTR)"Save As Excel XML...",   0,           0, 0, (APTR)AS_CMD_SAVE_XML },
    { NM_ITEM,  (STRPTR)"Save As HTML Table...",  0,           0, 0, (APTR)AS_CMD_SAVE_HTML },
    { NM_ITEM,  (STRPTR)"Save As JSON...",        0,           0, 0, (APTR)AS_CMD_SAVE_JSON },
    { NM_ITEM,  (STRPTR)"Save As CSV...",         0,           0, 0, (APTR)AS_CMD_SAVE_CSV },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Export Sheet as PDF...", 0,           0, 0, (APTR)AS_CMD_EXPORT_PDF_SHEET },
    { NM_ITEM,  (STRPTR)"Export Selection PDF...",0,           0, 0, (APTR)AS_CMD_EXPORT_PDF_SEL },
    { NM_ITEM,  (STRPTR)"Import DataType Image...",0,          0, 0, (APTR)AS_CMD_DT_IMPORT_GFX },
    { NM_ITEM,  (STRPTR)"Import DataType Text...",0,           0, 0, (APTR)AS_CMD_DT_IMPORT_TEXT },
    { NM_ITEM,  (STRPTR)"Export DataType ILBM...",0,           0, 0, (APTR)AS_CMD_DT_EXPORT_ILBM },
    { NM_ITEM,  (STRPTR)"Export DataType FTXT...",0,           0, 0, (APTR)AS_CMD_DT_EXPORT_FTXT },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"About AiSheet...",       0,           0, 0, (APTR)AS_CMD_ABOUT },
    { NM_ITEM,  (STRPTR)"Quit",                   (STRPTR)"Q", 0, 0, (APTR)AS_CMD_QUIT },

    { NM_TITLE, (STRPTR)"Edit", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Undo",                   (STRPTR)"Z", 0, 0, (APTR)AS_CMD_UNDO },
    { NM_ITEM,  (STRPTR)"Redo",                   (STRPTR)"Y", 0, 0, (APTR)AS_CMD_REDO },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Cut",                    (STRPTR)"X", 0, 0, (APTR)AS_CMD_CUT },
    { NM_ITEM,  (STRPTR)"Copy",                   (STRPTR)"C", 0, 0, (APTR)AS_CMD_COPY },
    { NM_ITEM,  (STRPTR)"Copy Selection as CSV",  0,           0, 0, (APTR)AS_CMD_CLIP_COPY_CSV },
    { NM_ITEM,  (STRPTR)"Copy Selection as ILBM", 0,           0, 0, (APTR)AS_CMD_CLIP_COPY_ILBM },
    { NM_ITEM,  (STRPTR)"Paste",                  (STRPTR)"V", 0, 0, (APTR)AS_CMD_PASTE },
    { NM_ITEM,  (STRPTR)"Paste Values Only",      0,           0, 0, (APTR)AS_CMD_PASTE_VALUES },
    { NM_ITEM,  (STRPTR)"Paste Formulas Only",    0,           0, 0, (APTR)AS_CMD_PASTE_FORMULAS },
    { NM_ITEM,  (STRPTR)"Paste Formats Only",     0,           0, 0, (APTR)AS_CMD_PASTE_FORMATS },
    { NM_ITEM,  (STRPTR)"Paste Transpose",        0,           0, 0, (APTR)AS_CMD_PASTE_TRANSPOSE },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Clipboard History...",   0,           0, 0, (APTR)AS_CMD_CLIP_HISTORY },
    { NM_ITEM,  (STRPTR)"Cycle Clipboard Unit (0-9)", 0,       0, 0, (APTR)AS_CMD_CLIP_UNIT_CYCLE },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Clear",                  0,           0, 0, (APTR)AS_CMD_CLEAR_CELLS },
    { NM_ITEM,  (STRPTR)"Select All",             (STRPTR)"A", 0, 0, (APTR)AS_CMD_SELECT_ALL },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Find...",                (STRPTR)"F", 0, 0, (APTR)AS_CMD_FIND },
    { NM_ITEM,  (STRPTR)"Go To Cell...",          (STRPTR)"G", 0, 0, (APTR)AS_CMD_GOTO_CELL },

    { NM_TITLE, (STRPTR)"View", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Fit Sheet Width",        0,           0, 0, (APTR)AS_CMD_ZOOM_FIT_WIDTH },
    { NM_ITEM,  (STRPTR)"Fit Whole Sheet",        0,           0, 0, (APTR)AS_CMD_ZOOM_FIT_SHEET },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Zoom In",                (STRPTR)"+", 0, 0, (APTR)AS_CMD_ZOOM_IN },
    { NM_ITEM,  (STRPTR)"Zoom Out",               (STRPTR)"-", 0, 0, (APTR)AS_CMD_ZOOM_OUT },
    { NM_ITEM,  (STRPTR)"Zoom 50%",               0,           0, 0, (APTR)AS_CMD_ZOOM_50 },
    { NM_ITEM,  (STRPTR)"Zoom 75%",               0,           0, 0, (APTR)AS_CMD_ZOOM_75 },
    { NM_ITEM,  (STRPTR)"Zoom 100%",              (STRPTR)"0", 0, 0, (APTR)AS_CMD_ZOOM_100 },
    { NM_ITEM,  (STRPTR)"Zoom 125%",              0,           0, 0, (APTR)AS_CMD_ZOOM_125 },
    { NM_ITEM,  (STRPTR)"Zoom 150%",              0,           0, 0, (APTR)AS_CMD_ZOOM_150 },
    { NM_ITEM,  (STRPTR)"Zoom 200%",              0,           0, 0, (APTR)AS_CMD_ZOOM_200 },
    { NM_ITEM,  (STRPTR)"Zoom 400%",              0,           0, 0, (APTR)AS_CMD_ZOOM_400 },
    { NM_ITEM,  (STRPTR)"Cycle DPI (72/96/120/144)", 0,        0, 0, (APTR)AS_CMD_DPI_CYCLE },
    { NM_ITEM,  (STRPTR)"Screen Scale: Auto",     0,           0, 0, (APTR)AS_CMD_SCR_SCALE_AUTO },
    { NM_ITEM,  (STRPTR)"Screen Scale: 75% (Compact)", 0,      0, 0, (APTR)AS_CMD_SCR_SCALE_75 },
    { NM_ITEM,  (STRPTR)"Screen Scale: 100%",     0,           0, 0, (APTR)AS_CMD_SCR_SCALE_100 },
    { NM_ITEM,  (STRPTR)"Screen Scale: 125%",     0,           0, 0, (APTR)AS_CMD_SCR_SCALE_125 },
    { NM_ITEM,  (STRPTR)"Screen Scale: 150%",     0,           0, 0, (APTR)AS_CMD_SCR_SCALE_150 },
    { NM_ITEM,  (STRPTR)"Screen Scale: 200%",     0,           0, 0, (APTR)AS_CMD_SCR_SCALE_200 },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Show Gridlines",         0, CHECKIT | MENUTOGGLE | CHECKED, 0, (APTR)AS_CMD_TOGGLE_GRID },
    { NM_ITEM,  (STRPTR)"Show Formulas",          0, CHECKIT | MENUTOGGLE, 0, (APTR)AS_CMD_TOGGLE_FORMULAS },
    { NM_ITEM,  (STRPTR)"Freeze Panes",           0, 0, 0, (APTR)AS_CMD_FREEZE_PANES },
    { NM_ITEM,  (STRPTR)"Unfreeze Panes",         0, 0, 0, (APTR)AS_CMD_UNFREEZE_PANES },

    { NM_TITLE, (STRPTR)"Toolbars", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Tabbed Toolbars",        0, CHECKIT | MENUTOGGLE | CHECKED, 0, (APTR)AS_CMD_TOGGLE_TB_TABBED },
    { NM_ITEM,  NM_BARLABEL,                      0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Home Tab",               0, 0, 0, (APTR)AS_CMD_TB_TAB_HOME },
    { NM_ITEM,  (STRPTR)"Format Tab",             0, 0, 0, (APTR)AS_CMD_TB_TAB_FORMAT },
    { NM_ITEM,  (STRPTR)"Insert Tab",             0, 0, 0, (APTR)AS_CMD_TB_TAB_INSERT },
    { NM_ITEM,  (STRPTR)"Data Tab",               0, 0, 0, (APTR)AS_CMD_TB_TAB_DATA },
    { NM_ITEM,  NM_BARLABEL,                      0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Show Toolbars",          0, 0, 0, (APTR)AS_CMD_TB_SHOW_ALL },
    { NM_ITEM,  (STRPTR)"Hide Toolbars",          0, 0, 0, (APTR)AS_CMD_TB_HIDE_ALL },

    { NM_TITLE, (STRPTR)"Format", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Workbench / Outline Font...", 0,      0, 0, (APTR)AS_CMD_FONT_OPEN },
    { NM_ITEM,  (STRPTR)"Font Picker...",         0,           0, 0, (APTR)AS_CMD_FONT_PICKER },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Bold",                   (STRPTR)"B", 0, 0, (APTR)AS_CMD_STYLE_BOLD },
    { NM_ITEM,  (STRPTR)"Italic",                 (STRPTR)"I", 0, 0, (APTR)AS_CMD_STYLE_ITALIC },
    { NM_ITEM,  (STRPTR)"Underline",              (STRPTR)"U", 0, 0, (APTR)AS_CMD_STYLE_UNDER },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Align Left",             0,           0, 0, (APTR)AS_CMD_ALIGN_LEFT },
    { NM_ITEM,  (STRPTR)"Align Center",           0,           0, 0, (APTR)AS_CMD_ALIGN_CENTER },
    { NM_ITEM,  (STRPTR)"Align Right",            0,           0, 0, (APTR)AS_CMD_ALIGN_RIGHT },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"General",                0,           0, 0, (APTR)AS_CMD_NFMT_GENERAL },
    { NM_ITEM,  (STRPTR)"Fixed (0.00)",           0,           0, 0, (APTR)AS_CMD_NFMT_FIXED },
    { NM_ITEM,  (STRPTR)"Currency",               0,           0, 0, (APTR)AS_CMD_NFMT_CURRENCY },
    { NM_ITEM,  (STRPTR)"Percent (%)",            0,           0, 0, (APTR)AS_CMD_NFMT_PERCENT },
    { NM_ITEM,  (STRPTR)"Comma (1,000)",          0,           0, 0, (APTR)AS_CMD_NFMT_COMMA },
    { NM_ITEM,  (STRPTR)"Date (YYYY-MM-DD)",      0,           0, 0, (APTR)AS_CMD_NFMT_DATE },
    { NM_ITEM,  (STRPTR)"Cell Borders",           0,           0, 0, (APTR)AS_CMD_BORDER_ALL },

    { NM_TITLE, (STRPTR)"Sheet", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Add Sheet",              0,           0, 0, (APTR)AS_CMD_SHEET_ADD },
    { NM_ITEM,  (STRPTR)"Delete Sheet",           0,           0, 0, (APTR)AS_CMD_SHEET_DEL },
    { NM_ITEM,  (STRPTR)"Rename Sheet...",        0,           0, 0, (APTR)AS_CMD_SHEET_RENAME },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Insert Row",             0,           0, 0, (APTR)AS_CMD_ROW_INSERT },
    { NM_ITEM,  (STRPTR)"Delete Row",             0,           0, 0, (APTR)AS_CMD_ROW_DELETE },
    { NM_ITEM,  (STRPTR)"Insert Column",          0,           0, 0, (APTR)AS_CMD_COL_INSERT },
    { NM_ITEM,  (STRPTR)"Delete Column",          0,           0, 0, (APTR)AS_CMD_COL_DELETE },

    { NM_TITLE, (STRPTR)"Data", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Recalculate (F9)",       (STRPTR)"R", 0, 0, (APTR)AS_CMD_RECALC },
    { NM_ITEM,  (STRPTR)"Auto Recalculate",       0, CHECKIT | MENUTOGGLE | CHECKED, 0, (APTR)AS_CMD_TOGGLE_AUTOCALC },
    { NM_ITEM,  (STRPTR)"AutoSum Selection",      0,           0, 0, (APTR)AS_CMD_AUTOSUM },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Sort Ascending (A-Z)",   0,           0, 0, (APTR)AS_CMD_SORT_ASC },
    { NM_ITEM,  (STRPTR)"Sort Descending (Z-A)",  0,           0, 0, (APTR)AS_CMD_SORT_DESC },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Fill Down",              (STRPTR)"D", 0, 0, (APTR)AS_CMD_FILL_DOWN },
    { NM_ITEM,  (STRPTR)"Fill Right",             0,           0, 0, (APTR)AS_CMD_FILL_RIGHT },
    { NM_ITEM,  (STRPTR)"Remove Duplicates",      0,           0, 0, (APTR)AS_CMD_REMOVE_DUPES },
    { NM_ITEM,  (STRPTR)"Text to Columns (,)",    0,           0, 0, (APTR)AS_CMD_TEXT_TO_COLS },
    { NM_ITEM,  (STRPTR)"Transpose Selection",    0,           0, 0, (APTR)AS_CMD_TRANSPOSE },

    { NM_TITLE, (STRPTR)"Insert", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Graphic (ILBM/DataType)...", 0,       0, 0, (APTR)AS_CMD_INS_IMAGE },
    { NM_ITEM,  (STRPTR)"Editable Text Block",    0,           0, 0, (APTR)AS_CMD_INS_TEXTBLOCK },
    { NM_ITEM,  (STRPTR)"Edit Selected Text Block",0,          0, 0, (APTR)AS_CMD_OBJ_EDIT_TEXT },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Bar Chart from Selection",0,          0, 0, (APTR)AS_CMD_INS_CHART_BAR },
    { NM_ITEM,  (STRPTR)"Line Chart from Selection",0,         0, 0, (APTR)AS_CMD_INS_CHART_LINE },
    { NM_ITEM,  (STRPTR)"Pie Chart from Selection",0,          0, 0, (APTR)AS_CMD_INS_CHART_PIE },
    { NM_ITEM,  NM_BARLABEL,                      0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Bring Object to Front",  0,           0, 0, (APTR)AS_CMD_OBJ_FRONT },
    { NM_ITEM,  (STRPTR)"Send Object to Back",    0,           0, 0, (APTR)AS_CMD_OBJ_BACK },
    { NM_ITEM,  (STRPTR)"Delete Selected Object", 0,           0, 0, (APTR)AS_CMD_OBJ_DELETE },

    { NM_TITLE, (STRPTR)"ARexx", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Execute ARexx Script...", 0,          0, 0, (APTR)AS_CMD_AREXX_RUN },
    { NM_ITEM,  (STRPTR)"Run ARexx Command...",    0,          0, 0, (APTR)AS_CMD_AREXX_CMD },
    { NM_ITEM,  (STRPTR)"Show ARexx Port Name",    0,          0, 0, (APTR)AS_CMD_AREXX_PORT },
    { NM_ITEM,  NM_BARLABEL,                       0,          0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Help (F1)",               0,          0, 0, (APTR)AS_CMD_HELP },

    { NM_END, NULL, 0, 0, 0, 0 }
};

typedef struct AsAmigaCtx {
    struct Screen  *screen;
    struct Screen  *pub_screen;
    struct Window  *window;
    APTR            vi;
    struct Menu    *menu_strip;
    APTR            tb_top;
    struct MsgPort *rexx_port;
    char            rexx_port_name[32];
    int             rexx_pending;
    int             is_rtg;
    int             own_screen;
    uint8_t        *chunky_buf;
    size_t          chunky_cap;
    char            title_buf[160];
} AsAmigaCtx;

size_t as_plat_avail_mem(void)
{
    return (size_t)AvailMem(MEMF_ANY);
}

void as_plat_get_date(int *year, int *month, int *day)
{
    struct DateStamp ds;
    DateStamp(&ds);
    /* Amiga epoch is 1978-01-01 */
    long days = ds.ds_Days;
    int y = 1978 + (int)(days / 365);
    int rem = (int)(days % 365);
    int m = (rem / 30) + 1; if (m > 12) m = 12;
    int d = (rem % 30) + 1; if (d > 31) d = 31;
    if (year) *year = y;
    if (month) *month = m;
    if (day) *day = d;
}

int as_plat_file_exists(const char *path)
{
    BPTR lock;
    if (!path || !*path || !DOSBase) return 0;
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (lock) { UnLock(lock); return 1; }
    return 0;
}

/* ==================== Amiga Clipboard (iffparse.library / clipboard.device) ==================== */

static int g_clip_unit = 0;

void as_plat_clip_set_unit(int unit)
{
    if (unit < 0) unit = 0;
    if (unit > 9) unit %= 10;
    g_clip_unit = unit;
}

int as_plat_clip_get_unit(void)
{
    return g_clip_unit;
}

int as_plat_clip_write_text(const char *text)
{
    if (!IFFParseBase || !text) return 0;
    struct IFFHandle *iff = AllocIFF();
    if (!iff) return 0;
    iff->iff_Stream = (ULONG)OpenClipboard((ULONG)g_clip_unit);
    if (!iff->iff_Stream) { FreeIFF(iff); return 0; }
    InitIFFasClip(iff);
    int ok = 0;
    if (OpenIFF(iff, IFFF_WRITE) == 0) {
        if (PushChunk(iff, MAKE_ID('F','T','X','T'), ID_FORM, IFFSIZE_UNKNOWN) == 0) {
            if (PushChunk(iff, 0, MAKE_ID('C','H','R','S'), IFFSIZE_UNKNOWN) == 0) {
                LONG len = (LONG)strlen(text);
                if (WriteChunkBytes(iff, (APTR)text, len) == len) ok = 1;
                PopChunk(iff);
            }
            PopChunk(iff);
        }
        CloseIFF(iff);
    }
    CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    FreeIFF(iff);
    return ok;
}

char *as_plat_clip_read_text(void)
{
    if (!IFFParseBase) return NULL;
    struct IFFHandle *iff = AllocIFF();
    if (!iff) return NULL;
    iff->iff_Stream = (ULONG)OpenClipboard((ULONG)g_clip_unit);
    if (!iff->iff_Stream) { FreeIFF(iff); return NULL; }
    InitIFFasClip(iff);
    char *out = NULL;
    size_t len = 0, cap = 0;
    if (OpenIFF(iff, IFFF_READ) == 0) {
        if (StopChunk(iff, MAKE_ID('F','T','X','T'), MAKE_ID('C','H','R','S')) == 0) {
            while (ParseIFF(iff, IFFPARSE_SCAN) == 0) {
                struct ContextNode *cn = CurrentChunk(iff);
                if (cn && cn->cn_Type == MAKE_ID('F','T','X','T') && cn->cn_ID == MAKE_ID('C','H','R','S')) {
                    size_t csz = (size_t)cn->cn_Size;
                    if (len + csz + 1 > cap) {
                        cap = len + csz + 64;
                        char *no = (char *)realloc(out, cap);
                        if (!no) break;
                        out = no;
                    }
                    LONG rd = ReadChunkBytes(iff, out + len, (LONG)csz);
                    if (rd > 0) { len += (size_t)rd; out[len] = '\0'; }
                }
            }
        }
        CloseIFF(iff);
    }
    CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    FreeIFF(iff);
    return out;
}

int as_plat_clip_write_ilbm(const uint32_t *argb, int w, int h)
{
    if (!IFFParseBase || !argb) return 0;
    uint8_t *buf = NULL; size_t blen = 0;
    if (!as_img_encode_ilbm_mem(argb, w, h, &buf, &blen)) return 0;
    struct IFFHandle *iff = AllocIFF();
    int ok = 0;
    if (iff) {
        iff->iff_Stream = (ULONG)OpenClipboard((ULONG)g_clip_unit);
        if (iff->iff_Stream) {
            InitIFFasClip(iff);
            if (OpenIFF(iff, IFFF_WRITE) == 0) {
                /* Write raw ILBM chunks inside FORM ILBM */
                if (PushChunk(iff, MAKE_ID('I','L','B','M'), ID_FORM, IFFSIZE_UNKNOWN) == 0) {
                    size_t pos = 12;
                    while (pos + 8 <= blen) {
                        ULONG id = ((ULONG)buf[pos] << 24) | ((ULONG)buf[pos+1] << 16) |
                                   ((ULONG)buf[pos+2] << 8) | buf[pos+3];
                        ULONG sz = ((ULONG)buf[pos+4] << 24) | ((ULONG)buf[pos+5] << 16) |
                                   ((ULONG)buf[pos+6] << 8) | buf[pos+7];
                        pos += 8;
                        if (pos + sz > blen) break;
                        if (PushChunk(iff, 0, id, sz) == 0) {
                            WriteChunkBytes(iff, buf + pos, (LONG)sz);
                            PopChunk(iff);
                        }
                        pos += sz + (sz & 1U);
                    }
                    PopChunk(iff);
                    ok = 1;
                }
                CloseIFF(iff);
            }
            CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
        }
        FreeIFF(iff);
    }
    free(buf);
    return ok;
}

static int clip_read_ilbm_iffparse(uint32_t **argb_out, int *w_out, int *h_out)
{
    if (!IFFParseBase || !argb_out || !w_out || !h_out) return 0;
    struct IFFHandle *iff = AllocIFF();
    if (!iff) return 0;
    iff->iff_Stream = (ULONG)OpenClipboard((ULONG)g_clip_unit);
    if (!iff->iff_Stream) { FreeIFF(iff); return 0; }
    InitIFFasClip(iff);

    uint8_t *buf = NULL;
    size_t len = 0, cap = 0;
    int ok = 0;
    if (OpenIFF(iff, IFFF_READ) == 0) {
        static const LONG stops[8] = {
            MAKE_ID('I','L','B','M'), MAKE_ID('B','M','H','D'),
            MAKE_ID('I','L','B','M'), MAKE_ID('C','M','A','P'),
            MAKE_ID('I','L','B','M'), MAKE_ID('C','A','M','G'),
            MAKE_ID('I','L','B','M'), MAKE_ID('B','O','D','Y')
        };
        if (StopChunks(iff, (LONG *)stops, 4) == 0) {
            cap = 4096;
            buf = (uint8_t *)malloc(cap);
            if (buf) {
                memcpy(buf, "FORM\0\0\0\0ILBM", 12);
                len = 12;
                while (ParseIFF(iff, IFFPARSE_SCAN) == 0) {
                    struct ContextNode *cn = CurrentChunk(iff);
                    if (!cn || cn->cn_Type != MAKE_ID('I','L','B','M') || cn->cn_Size <= 0) continue;
                    size_t csz = (size_t)cn->cn_Size;
                    size_t pad = csz & 1U;
                    if (len + 8 + csz + pad > 8U * 1024U * 1024U) break;
                    if (len + 8 + csz + pad > cap) {
                        size_t ncap = cap * 2;
                        while (ncap < len + 8 + csz + pad) ncap *= 2;
                        uint8_t *nb = (uint8_t *)realloc(buf, ncap);
                        if (!nb) break;
                        buf = nb; cap = ncap;
                    }
                    ULONG id = (ULONG)cn->cn_ID;
                    buf[len++] = (uint8_t)((id >> 24) & 0xFF);
                    buf[len++] = (uint8_t)((id >> 16) & 0xFF);
                    buf[len++] = (uint8_t)((id >> 8) & 0xFF);
                    buf[len++] = (uint8_t)(id & 0xFF);
                    buf[len++] = (uint8_t)((csz >> 24) & 0xFF);
                    buf[len++] = (uint8_t)((csz >> 16) & 0xFF);
                    buf[len++] = (uint8_t)((csz >> 8) & 0xFF);
                    buf[len++] = (uint8_t)(csz & 0xFF);
                    LONG rd = ReadChunkBytes(iff, buf + len, (LONG)csz);
                    if (rd == (LONG)csz) {
                        len += csz;
                        if (pad) buf[len++] = 0;
                    } else {
                        len -= 8;
                    }
                }
                if (len > 12) {
                    uint32_t fsz = (uint32_t)(len - 8);
                    buf[4] = (uint8_t)((fsz >> 24) & 0xFF);
                    buf[5] = (uint8_t)((fsz >> 16) & 0xFF);
                    buf[6] = (uint8_t)((fsz >> 8) & 0xFF);
                    buf[7] = (uint8_t)(fsz & 0xFF);
                    ok = as_img_decode_ilbm_mem(buf, len, argb_out, w_out, h_out);
                }
            }
        }
        CloseIFF(iff);
    }
    free(buf);
    CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    FreeIFF(iff);
    return ok;
}

int as_plat_clip_read_ilbm(uint32_t **argb_out, int *w_out, int *h_out)
{
    if (!argb_out || !w_out || !h_out) return 0;
    /* Unit 0: try DataTypes DTST_CLIPBOARD first (supports PNG/JPEG/GIF/ILBM via DataTypes) */
    if (g_clip_unit == 0 && DataTypesBase) {
        Object *dto = NewDTObject((APTR)0,
            DTA_SourceType, DTST_CLIPBOARD,
            DTA_GroupID, GID_PICTURE,
            PDTA_DestMode, PMODE_V43,
            PDTA_Remap, FALSE,
            TAG_DONE);
        if (dto) {
            int ok = 0;
            struct BitMapHeader *bmhd = NULL;
            if (DoDTMethod(dto, NULL, NULL, DTM_PROCLAYOUT, NULL, TRUE)) {
                GetDTAttrs(dto, PDTA_BitMapHeader, (ULONG)&bmhd, TAG_DONE);
                if (bmhd && bmhd->bmh_Width > 0 && bmhd->bmh_Height > 0 &&
                    bmhd->bmh_Width <= 2048 && bmhd->bmh_Height <= 2048) {
                    int w = bmhd->bmh_Width, h = bmhd->bmh_Height;
                    uint32_t *argb = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
                    if (argb) {
                        DoDTMethod(dto, NULL, NULL, PDTM_READPIXELARRAY, argb, PBPAFMT_ARGB,
                                   (ULONG)(w * 4), 0, 0, (ULONG)w, (ULONG)h);
                        for (int i = 0; i < w * h; i++) argb[i] |= 0xFF000000U;
                        *argb_out = argb; *w_out = w; *h_out = h;
                        ok = 1;
                    }
                }
            }
            DisposeDTObject(dto);
            if (ok) return 1;
        }
    }
    /* Direct iffparse.library FORM ILBM fallback (works on all units 0-9 & OS 3.1+) */
    return clip_read_ilbm_iffparse(argb_out, w_out, h_out);
}

/* ==================== Amiga DataTypes (datatypes.library v39+) ==================== */

int as_plat_dt_import_image(const char *path, uint32_t **argb_out, int *w_out, int *h_out)
{
    if (!DataTypesBase || !path || !argb_out || !w_out || !h_out) return 0;
    Object *dto = NewDTObject((APTR)path,
        DTA_SourceType, DTST_FILE,
        DTA_GroupID, GID_PICTURE,
        PDTA_DestMode, PMODE_V43,
        PDTA_Remap, FALSE,
        TAG_DONE);
    if (!dto) return 0;
    int ok = 0;
    struct BitMapHeader *bmhd = NULL;
    if (DoDTMethod(dto, NULL, NULL, DTM_PROCLAYOUT, NULL, TRUE)) {
        GetDTAttrs(dto, PDTA_BitMapHeader, (ULONG)&bmhd, TAG_DONE);
        if (bmhd && bmhd->bmh_Width > 0 && bmhd->bmh_Height > 0 && bmhd->bmh_Width <= 4096 && bmhd->bmh_Height <= 4096) {
            int w = bmhd->bmh_Width, h = bmhd->bmh_Height;
            uint32_t *argb = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
            if (argb) {
                DoDTMethod(dto, NULL, NULL, PDTM_READPIXELARRAY, argb, PBPAFMT_ARGB, (ULONG)(w * 4), 0, 0, (ULONG)w, (ULONG)h);
                for (int i = 0; i < w * h; i++) argb[i] |= 0xFF000000U;
                *argb_out = argb; *w_out = w; *h_out = h;
                ok = 1;
            }
        }
    }
    DisposeDTObject(dto);
    return ok;
}

int as_plat_dt_import_text(const char *path, char **text_out)
{
    if (text_out) *text_out = NULL;
    if (!DataTypesBase || !path || !text_out) return 0;
    Object *dto = NewDTObject((APTR)path,
        DTA_SourceType, DTST_FILE,
        DTA_GroupID, GID_TEXT,
        TAG_DONE);
    if (!dto) return 0;
    STRPTR buf = NULL;
    ULONG blen = 0;
    GetDTAttrs(dto, TDTA_Buffer, (ULONG)&buf, TDTA_BufferLen, (ULONG)&blen, TAG_DONE);
    int ok = 0;
    if (buf && blen > 0) {
        char *cp = (char *)malloc(blen + 1);
        if (cp) {
            memcpy(cp, buf, blen);
            cp[blen] = '\0';
            *text_out = cp;
            ok = 1;
        }
    }
    DisposeDTObject(dto);
    return ok;
}

int as_plat_dt_export_image(const char *path, const uint32_t *argb, int w, int h)
{
    return as_img_save_ilbm(path, argb, w, h);
}

int as_plat_dt_export_text(const char *path, const char *text)
{
    (void)path; (void)text;
    return 0; /* io_formats.c writes spec-compliant IFF FORM FTXT directly */
}

/* ==================== Intuition / Workbench DiskFont Support ==================== */

int as_plat_wb_font_scan(void (*cb)(const char *name, int size, void *ud), void *ud)
{
    if (!DiskfontBase || !cb) return 0;
    int count = 0;

    /* Dynamically enumerate all installed ROM, Disk, and Scalable Workbench fonts via AvailFonts() */
    ULONG bufsz = 4096;
    for (int tries = 0; tries < 3; tries++) {
        struct AvailFontsHeader *afh = (struct AvailFontsHeader *)calloc(1, bufsz);
        if (!afh) break;
        LONG rem = AvailFonts((STRPTR)afh, (LONG)bufsz, AFF_MEMORY | AFF_DISK | AFF_SCALED);
        if (rem == 0) {
            UWORD n = afh->afh_NumEntries;
            const struct AvailFonts *ents = (const struct AvailFonts *)(afh + 1);
            char seen[24][48];
            int nseen = 0;
            for (UWORD i = 0; i < n && nseen < 24; i++) {
                const char *fn = (const char *)ents[i].af_Attr.ta_Name;
                int sz = (int)ents[i].af_Attr.ta_YSize;
                if (!fn || !*fn) continue;
                if (sz < 6 || sz > 48) sz = 11;
                int dup = 0;
                for (int j = 0; j < nseen; j++) {
                    if (as_strcasecmp(seen[j], fn) == 0) { dup = 1; break; }
                }
                if (dup) continue;
                as_strlcpy(seen[nseen++], fn, sizeof(seen[0]));
                cb(fn, sz, ud);
                count++;
            }
            free(afh);
            break;
        }
        free(afh);
        if (rem > 0) bufsz += (ULONG)rem + 512;
        else break;
    }

    /* Fallback to standard Workbench fonts if AvailFonts returned none */
    if (count == 0) {
        static const char *common[] = { "topaz.font", "helvetica.font", "times.font", "courier.font", "xen.font", NULL };
        for (int i = 0; common[i]; i++) {
            struct TextAttr ta;
            ta.ta_Name = (STRPTR)common[i];
            ta.ta_YSize = (i == 0) ? 8 : 11;
            ta.ta_Style = FS_NORMAL;
            ta.ta_Flags = FPF_DISKFONT | FPF_ROMFONT;
            struct TextFont *tf = OpenDiskFont(&ta);
            if (tf) {
                CloseFont(tf);
                cb(common[i], (int)ta.ta_YSize, ud);
                count++;
            }
        }
    }
    return count;
}

void *as_plat_wb_font_open(const char *name, int size)
{
    if (!name || !*name) return NULL;
    struct TextAttr ta;
    ta.ta_Name = (STRPTR)name;
    ta.ta_YSize = (UWORD)(size > 0 ? size : 8);
    ta.ta_Style = FS_NORMAL;
    ta.ta_Flags = FPF_DISKFONT | FPF_ROMFONT;
    struct TextFont *tf = NULL;
    if (DiskfontBase) tf = OpenDiskFont(&ta);
    if (!tf && GfxBase) tf = OpenFont(&ta);
    return (void *)tf;
}

void as_plat_wb_font_close(void *handle)
{
    if (handle && GfxBase) CloseFont((struct TextFont *)handle);
}

int as_plat_wb_font_render(void *handle, char ch, uint8_t style_flags,
                           uint8_t **alpha_out, int *w_out, int *h_out,
                           int *left_out, int *top_out, int *adv_out)
{
    struct TextFont *tf = (struct TextFont *)handle;
    if (!tf || !GfxBase) return 0;
    int h = tf->tf_YSize;
    int maxw = tf->tf_XSize * 2 + 12;
    if (h < 4 || h > 160 || maxw > 256) return 0;

    struct BitMap *bm = AllocBitMap((ULONG)maxw, (ULONG)h, 1, BMF_CLEAR, NULL);
    if (!bm) return 0;
    struct RastPort rp;
    InitRastPort(&rp);
    rp.BitMap = bm;
    SetFont(&rp, tf);
    ULONG sf = FS_NORMAL;
    if (style_flags & AS_STYLE_BOLD)      sf |= FSF_BOLD;
    if (style_flags & AS_STYLE_ITALIC)    sf |= FSF_ITALIC;
    if (style_flags & AS_STYLE_UNDERLINE) sf |= FSF_UNDERLINED;
    SetSoftStyle(&rp, sf, AskSoftStyle(&rp));
    SetAPen(&rp, 1);
    SetDrMd(&rp, JAM1);
    Move(&rp, 1, tf->tf_Baseline);
    char s[2] = { ch, 0 };
    int adv = TextLength(&rp, (CONST_STRPTR)s, 1);
    Text(&rp, (CONST_STRPTR)s, 1);
    WaitBlit();

    int w = adv + 4;
    if (w > maxw) w = maxw;
    uint8_t *alpha = (uint8_t *)calloc((size_t)w * (size_t)h, 1);
    if (alpha && bm->Planes[0]) {
        const uint8_t *plane = (const uint8_t *)bm->Planes[0];
        for (int y = 0; y < h; y++) {
            const uint8_t *row = plane + (size_t)y * bm->BytesPerRow;
            for (int x = 0; x < w; x++) {
                if (row[x >> 3] & (0x80 >> (x & 7))) alpha[y * w + x] = 255;
            }
        }
    }
    FreeBitMap(bm);
    if (!alpha) return 0;
    *alpha_out = alpha;
    *w_out = w;
    *h_out = h;
    *left_out = -1;
    *top_out = tf->tf_Baseline;
    *adv_out = adv > 0 ? adv : tf->tf_XSize;
    return 1;
}

/* ==================== Native toolbar.library v47 Top Dock ==================== */

static void build_native_toolbar(AsApp *app, AsAmigaCtx *ctx)
{
    if (!ToolbarBase || !app->use_toolbar_lib || !ctx->window) return;
    struct TagItem tags[6];
    tags[0].ti_Tag = TBA_DockEdge;   tags[0].ti_Data = TB_DOCK_TOP;
    tags[1].ti_Tag = TBA_TileWidth;  tags[1].ti_Data = 24;
    tags[2].ti_Tag = TBA_TileHeight; tags[2].ti_Data = 24;
    tags[3].ti_Tag = TBA_Padding;    tags[3].ti_Data = 2;
    tags[4].ti_Tag = TBA_Spacing;    tags[4].ti_Data = 2;
    tags[5].ti_Tag = TAG_DONE;       tags[5].ti_Data = 0;

    ctx->tb_top = as_tb_CreateA(ToolbarBase, tags);
    if (!ctx->tb_top) return;

    static const struct { uint16_t cmd; int icon; const char *tip; } tiles[] = {
        { AS_CMD_NEW,              AS_ICON_NEW,      "New Workbook" },
        { AS_CMD_OPEN,             AS_ICON_OPEN,     "Open Spreadsheet" },
        { AS_CMD_SAVE,             AS_ICON_SAVE,     "Save Workbook" },
        { AS_CMD_EXPORT_PDF_SHEET, AS_ICON_PDF,      "Export PDF" },
        { AS_CMD_CUT,              AS_ICON_CUT,      "Cut" },
        { AS_CMD_COPY,             AS_ICON_COPY,     "Copy" },
        { AS_CMD_PASTE,            AS_ICON_PASTE,    "Paste" },
        { AS_CMD_UNDO,             AS_ICON_UNDO,     "Undo" },
        { AS_CMD_AUTOSUM,          AS_ICON_SUM,      "AutoSum" },
        { AS_CMD_STYLE_BOLD,       AS_ICON_BOLD,     "Bold" },
        { AS_CMD_STYLE_ITALIC,     AS_ICON_ITALIC,   "Italic" },
        { AS_CMD_INS_IMAGE,        AS_ICON_GFX,      "Insert Graphic" },
        { AS_CMD_INS_TEXTBLOCK,    AS_ICON_TEXTBOX,  "Insert Text Block" },
        { AS_CMD_INS_CHART_BAR,    AS_ICON_CHART,    "Insert Bar Chart" },
        { AS_CMD_RECALC,           AS_ICON_RECALC,   "Recalculate" },
        { 0, 0, NULL }
    };
    for (int i = 0; tiles[i].cmd != 0; i++) {
        struct AsToolbarTile t;
        memset(&t, 0, sizeof(t));
        t.tile_id = tiles[i].cmd;
        t.gfx_type = TBG_ARGB32;
        t.gfx_data = as_get_toolbar_icon(tiles[i].icon);
        t.gfx_w = AS_ICON_DIM;
        t.gfx_h = AS_ICON_DIM;
        t.tooltip = tiles[i].tip;
        as_tb_AddTileStruct(ToolbarBase, ctx->tb_top, &t);
    }
    if (as_tb_AttachWindow(ToolbarBase, ctx->window, ctx->tb_top, TB_DOCK_TOP)) {
        app->native_tb_height = 0; /* Docked outside client area */
    }
}

void as_plat_sync_toolbar(AsApp *app)
{
    AsAmigaCtx *ctx = (AsAmigaCtx *)app->plat;
    if (!ctx || !ToolbarBase || !ctx->window || !ctx->tb_top) return;
    as_tb_RefreshWindow(ToolbarBase, ctx->window);
}

/* ==================== Screen / Window Init & Event Loop ==================== */

int as_plat_init(AsApp *app)
{
    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    GfxBase       = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
    GadToolsBase  = OpenLibrary((CONST_STRPTR)"gadtools.library", 39);
    AslBase       = OpenLibrary((CONST_STRPTR)"asl.library", 39);
    DiskfontBase  = OpenLibrary((CONST_STRPTR)"diskfont.library", 36);
    IFFParseBase  = OpenLibrary((CONST_STRPTR)"iffparse.library", 37);
    DataTypesBase = OpenLibrary((CONST_STRPTR)"datatypes.library", 39);
    CyberGfxBase  = OpenLibrary((CONST_STRPTR)CYBERGFXNAME, 40);
    RexxSysBase   = (struct RxsLib *)OpenLibrary((CONST_STRPTR)"rexxsyslib.library", 36);
    if (app->use_toolbar_lib) {
        ToolbarBase = OpenLibrary((CONST_STRPTR)TOOLBARNAME, TOOLBAR_VERSION);
    }
    if (!IntuitionBase || !GfxBase || !GadToolsBase) return 0;

    AsAmigaCtx *ctx = (AsAmigaCtx *)calloc(1, sizeof(AsAmigaCtx));
    if (!ctx) return 0;
    app->plat = ctx;

    if (app->disp_mode == AS_DISP_RTG && CyberGfxBase) {
        struct TagItem mtags[4] = {
            { CYBRBIDTG_Depth, 32 },
            { CYBRBIDTG_NominalWidth, (ULONG)app->win_w },
            { CYBRBIDTG_NominalHeight, (ULONG)app->win_h },
            { TAG_DONE, 0 }
        };
        ULONG mode_id = as_cgx_BestCModeIDTagList(CyberGfxBase, mtags);
        if (mode_id != (ULONG)INVALID_ID) {
            ctx->screen = OpenScreenTags(NULL,
                SA_DisplayID, mode_id,
                SA_Width, app->win_w,
                SA_Height, app->win_h,
                SA_Depth, 24,
                SA_Title, (ULONG)AS_TITLE,
                SA_SharePens, TRUE,
                TAG_DONE);
            if (ctx->screen) { ctx->own_screen = 1; ctx->is_rtg = 1; }
        }
    } else if (app->disp_mode == AS_DISP_AGA) {
        ctx->screen = OpenScreenTags(NULL,
            SA_DisplayID, HIRESLACE_KEY,
            SA_Width, 640, SA_Height, 512, SA_Depth, 4,
            SA_Title, (ULONG)AS_TITLE,
            SA_SharePens, TRUE,
            TAG_DONE);
        if (ctx->screen) ctx->own_screen = 1;
    }

    if (!ctx->screen) {
        ctx->pub_screen = LockPubScreen(NULL);
        ctx->screen = ctx->pub_screen;
        if (CyberGfxBase && ctx->screen && ctx->screen->RastPort.BitMap) {
            ctx->is_rtg = 1;
        }
    }
    if (!ctx->screen) return 0;

    /* Auto-detect Amiga screen pixel aspect ratio (e.g. 640x256 HIRES non-interlaced vs square RTG) */
    if (GfxBase && app->dpi_x == 96 && app->dpi_y == 96) {
        ULONG mid = GetVPModeID(&ctx->screen->ViewPort);
        if (mid != (ULONG)INVALID_ID) {
            struct DisplayInfo di;
            if (GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof(di), DTAG_DISP, mid) >= sizeof(di)) {
                if (di.Resolution.x > 0 && di.Resolution.y > 0 && di.Resolution.x != di.Resolution.y) {
                    int dy = (app->dpi_x * (int)di.Resolution.x) / (int)di.Resolution.y;
                    if (dy < 36) dy = 36;
                    if (dy > 288) dy = 288;
                    app->dpi_y = dy;
                }
            }
        }
    }

    ctx->vi = GetVisualInfoA(ctx->screen, NULL);
    ctx->menu_strip = CreateMenusA(as_newmenu, NULL);
    if (ctx->menu_strip && ctx->vi) LayoutMenusA(ctx->menu_strip, ctx->vi, NULL);

    as_strlcpy(ctx->title_buf, AS_TITLE, sizeof(ctx->title_buf));
    int scr_w = ctx->screen->Width > 0 ? ctx->screen->Width : 800;
    int scr_h = ctx->screen->Height > 0 ? ctx->screen->Height : 600;
    int top_y = ctx->own_screen ? 12 : (ctx->screen->BarHeight > 0 ? ctx->screen->BarHeight + 1 : 20);
    int init_w = app->win_w;
    int init_h = app->win_h;
    if (init_w > scr_w) init_w = scr_w;
    if (init_h > scr_h - top_y) init_h = scr_h - top_y;
    if (init_w < 320) init_w = 320;
    if (init_h < 200) init_h = 200;

    ctx->window = OpenWindowTags(NULL,
        WA_CustomScreen, (ULONG)ctx->screen,
        WA_Left, 0, WA_Top, top_y,
        WA_Width, init_w, WA_Height, init_h,
        WA_MinWidth, 320, WA_MinHeight, 200,
        WA_MaxWidth, (ULONG)~0UL, WA_MaxHeight, (ULONG)~0UL,
        WA_Title, (ULONG)ctx->title_buf,
        WA_Flags, WFLG_SIZEGADGET | WFLG_DRAGBAR | WFLG_DEPTHGADGET |
                  WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_NEWLOOKMENUS | WFLG_REPORTMOUSE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_NEWSIZE | IDCMP_REFRESHWINDOW |
                  IDCMP_MENUPICK | IDCMP_VANILLAKEY | IDCMP_RAWKEY |
                  IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE,
        (ToolbarBase && app->use_win_menu) ? WA_WindowMenu : TAG_IGNORE, (ULONG)ctx->menu_strip,
        TAG_DONE);
    if (!ctx->window) return 0;

    if (ctx->menu_strip) SetMenuStrip(ctx->window, ctx->menu_strip);
    build_native_toolbar(app, ctx);

    app->win_w = ctx->window->Width - ctx->window->BorderLeft - ctx->window->BorderRight;
    app->win_h = ctx->window->Height - ctx->window->BorderTop - ctx->window->BorderBottom;

    /* Create unique public AmigaOS ARexx host MsgPort (AISHEET.1, AISHEET.2, ...) */
    ctx->rexx_port = CreateMsgPort();
    if (ctx->rexx_port) {
        const char *base = app->arexx_port[0] ? app->arexx_port : "AISHEET";
        Forbid();
        for (int idx = 1; idx <= 99; idx++) {
            snprintf(ctx->rexx_port_name, sizeof(ctx->rexx_port_name), "%s.%d", base, idx);
            if (!FindPort((CONST_STRPTR)ctx->rexx_port_name)) {
                ctx->rexx_port->mp_Node.ln_Name = (char *)ctx->rexx_port_name;
                ctx->rexx_port->mp_Node.ln_Pri  = 0;
                AddPort(ctx->rexx_port);
                break;
            }
        }
        Permit();
        as_strlcpy(app->arexx_port, ctx->rexx_port_name, sizeof(app->arexx_port));
    }
    return 1;
}

void as_plat_shutdown(AsApp *app)
{
    AsAmigaCtx *ctx = (AsAmigaCtx *)app->plat;
    if (ctx) {
        if (ctx->rexx_port) {
            Forbid();
            if (ctx->rexx_port->mp_Node.ln_Name) RemPort(ctx->rexx_port);
            struct Message *m;
            while ((m = GetMsg(ctx->rexx_port)) != NULL) {
                if (m->mn_Node.ln_Type == NT_REPLYMSG) {
                    if (RexxSysBase) {
                        struct RexxMsg *rm = (struct RexxMsg *)m;
                        if (rm->rm_Args[0]) DeleteArgstring((UBYTE *)rm->rm_Args[0]);
                        DeleteRexxMsg(rm);
                    }
                } else {
                    struct RexxMsg *rm = (struct RexxMsg *)m;
                    rm->rm_Result1 = RC_FATAL;
                    rm->rm_Result2 = 0;
                    ReplyMsg(m);
                }
            }
            Permit();
            DeleteMsgPort(ctx->rexx_port);
            ctx->rexx_port = NULL;
        }
        if (ctx->tb_top && ToolbarBase) {
            if (ctx->window) as_tb_DetachWindow(ToolbarBase, ctx->window, TB_DOCK_TOP);
            as_tb_Dispose(ToolbarBase, ctx->tb_top);
        }
        if (ctx->window) {
            if (ctx->menu_strip) ClearMenuStrip(ctx->window);
            CloseWindow(ctx->window);
        }
        if (ctx->menu_strip) FreeMenus(ctx->menu_strip);
        if (ctx->vi) FreeVisualInfo(ctx->vi);
        if (ctx->own_screen && ctx->screen) CloseScreen(ctx->screen);
        else if (ctx->pub_screen) UnlockPubScreen(NULL, ctx->pub_screen);
        free(ctx->chunky_buf);
        free(ctx);
        app->plat = NULL;
    }
    if (RexxSysBase)   { CloseLibrary((struct Library *)RexxSysBase); RexxSysBase = NULL; }
    if (ToolbarBase)   CloseLibrary(ToolbarBase);
    if (CyberGfxBase)  CloseLibrary(CyberGfxBase);
    if (DataTypesBase) CloseLibrary(DataTypesBase);
    if (IFFParseBase)  CloseLibrary(IFFParseBase);
    if (DiskfontBase)  CloseLibrary(DiskfontBase);
    if (AslBase)       CloseLibrary(AslBase);
    if (GadToolsBase)  CloseLibrary(GadToolsBase);
    if (GfxBase)       CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
}

void as_plat_present(AsApp *app)
{
    AsAmigaCtx *ctx = (AsAmigaCtx *)app->plat;
    if (!ctx || !ctx->window || !app->fb) return;
    int bw = ctx->window->Width - ctx->window->BorderLeft - ctx->window->BorderRight;
    int bh = ctx->window->Height - ctx->window->BorderTop - ctx->window->BorderBottom;
    int w = (app->fb_w < bw) ? app->fb_w : bw;
    int h = (app->fb_h < bh) ? app->fb_h : bh;
    if (w <= 0 || h <= 0) return;

    if (ctx->is_rtg && CyberGfxBase) {
        as_cgx_WritePixelArray(CyberGfxBase, app->fb, 0, 0, (UWORD)(app->fb_w * 4),
                               ctx->window->RPort,
                               (UWORD)ctx->window->BorderLeft, (UWORD)ctx->window->BorderTop,
                               (UWORD)w, (UWORD)h, RECTFMT_ARGB);
    } else {
        /* 4-pen Workbench/AGA fallback via WriteChunkyPixels */
        size_t need = (size_t)w * (size_t)h;
        if (need > ctx->chunky_cap) {
            free(ctx->chunky_buf);
            ctx->chunky_buf = (uint8_t *)malloc(need);
            ctx->chunky_cap = ctx->chunky_buf ? need : 0;
        }
        if (ctx->chunky_buf) {
            static const int bayer4[4][4] = {
                { -24,  +8, -16, +16 },
                { +24,  -8, +32,   0 },
                { -12, +20, -20, +12 },
                { +36,  +4, +28,  -4 }
            };
            for (int y = 0; y < h; y++) {
                const uint32_t *src = app->fb + (size_t)y * app->fb_w;
                uint8_t *dst = ctx->chunky_buf + (size_t)y * w;
                const int *brow = bayer4[y & 3];
                for (int x = 0; x < w; x++) {
                    uint32_t px = src[x];
                    int r = (px >> 16) & 0xFF, g = (px >> 8) & 0xFF, b = px & 0xFF;
                    int luma = (r * 30 + g * 59 + b * 11) / 100 + brow[x & 3];
                    if (b > r + 35 && b > g + 15) dst[x] = 3; /* Amiga Blue accent */
                    else if (luma > 205) dst[x] = 2;          /* White */
                    else if (luma < 92)  dst[x] = 1;          /* Black */
                    else dst[x] = 0;                          /* Workbench Grey */
                }
            }
            WriteChunkyPixels(ctx->window->RPort,
                              ctx->window->BorderLeft, ctx->window->BorderTop,
                              ctx->window->BorderLeft + w - 1, ctx->window->BorderTop + h - 1,
                              ctx->chunky_buf, w);
        }
    }
}

static int handle_arexx_port(AsApp *app, AsAmigaCtx *ctx, AsEvent *ev)
{
    if (!ctx || !ctx->rexx_port) return 0;
    struct Message *msg = GetMsg(ctx->rexx_port);
    if (!msg) return 0;

    if (msg->mn_Node.ln_Type == NT_REPLYMSG) {
        /* Reply to an outbound script launched via as_plat_arexx_run_script */
        if (RexxSysBase) {
            struct RexxMsg *rm = (struct RexxMsg *)msg;
            if (rm->rm_Args[0]) DeleteArgstring((UBYTE *)rm->rm_Args[0]);
            DeleteRexxMsg(rm);
        }
        if (ctx->rexx_pending > 0) ctx->rexx_pending--;
        ev->type = AS_EV_REDRAW;
        return 1;
    }

    struct RexxMsg *rm = (struct RexxMsg *)msg;
    const char *cmdline = (rm->rm_Args[0]) ? (const char *)rm->rm_Args[0] : "";
    char reply[512];
    reply[0] = '\0';
    int ok = as_ui_exec_arexx_line(app, cmdline, reply, sizeof(reply));
    rm->rm_Result1 = ok ? RC_OK : RC_ERROR;
    rm->rm_Result2 = 0;
    if (ok && (rm->rm_Action & RXFF_RESULT) && reply[0] && RexxSysBase) {
        rm->rm_Result2 = (LONG)CreateArgstring((CONST_STRPTR)reply, (ULONG)strlen(reply));
    }
    ReplyMsg((struct Message *)rm);
    ev->type = app->running ? AS_EV_REDRAW : AS_EV_QUIT;
    return 1;
}

int as_plat_poll_event(AsApp *app, AsEvent *ev)
{
    AsAmigaCtx *ctx = (AsAmigaCtx *)app->plat;
    if (!ctx || !ctx->window || !ev) return 0;
    memset(ev, 0, sizeof(*ev));

    /* Check pending ARexx messages first */
    if (handle_arexx_port(app, ctx, ev)) return 1;

    struct IntuiMessage *im = (struct IntuiMessage *)GetMsg(ctx->window->UserPort);
    if (!im) {
        ULONG win_sig  = 1UL << ctx->window->UserPort->mp_SigBit;
        ULONG rexx_sig = ctx->rexx_port ? (1UL << ctx->rexx_port->mp_SigBit) : 0;
        ULONG got = Wait(win_sig | rexx_sig);
        if ((got & rexx_sig) && handle_arexx_port(app, ctx, ev)) return 1;
        im = (struct IntuiMessage *)GetMsg(ctx->window->UserPort);
        if (!im) return 0;
    }

    ULONG cls = im->Class;
    UWORD code = im->Code;
    UWORD qual = im->Qualifier;
    WORD mx = im->MouseX - ctx->window->BorderLeft;
    WORD my = im->MouseY - ctx->window->BorderTop;
    ReplyMsg((struct Message *)im);

    if (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ev->mod |= AS_MOD_SHIFT;
    if (qual & IEQUALIFIER_CONTROL) ev->mod |= AS_MOD_CTRL;
    if (qual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) ev->mod |= AS_MOD_AMIGA;

    switch (cls) {
        case IDCMP_CLOSEWINDOW:
            ev->type = AS_EV_QUIT;
            return 1;
        case IDCMP_NEWSIZE:
            ev->type = AS_EV_RESIZE;
            ev->w = ctx->window->Width - ctx->window->BorderLeft - ctx->window->BorderRight;
            ev->h = ctx->window->Height - ctx->window->BorderTop - ctx->window->BorderBottom;
            return 1;
        case IDCMP_REFRESHWINDOW:
            BeginRefresh(ctx->window);
            EndRefresh(ctx->window, TRUE);
            ev->type = AS_EV_REDRAW;
            return 1;
        case IDCMP_MENUPICK:
            if (code != MENUNULL && ctx->menu_strip) {
                struct MenuItem *mi = ItemAddress(ctx->menu_strip, code);
                if (mi) {
                    ev->type = AS_EV_MENU;
                    ev->cmd = (int)(uintptr_t)GTMENUITEM_USERDATA(mi);
                    return 1;
                }
            }
            return 0;
        case IDCMP_MOUSEBUTTONS:
            ev->x = mx; ev->y = my;
            if (code == SELECTDOWN) { ev->type = AS_EV_MOUSEDOWN; ev->button = 1; return 1; }
            if (code == SELECTUP)   { ev->type = AS_EV_MOUSEUP;   ev->button = 1; return 1; }
            return 0;
        case IDCMP_MOUSEMOVE:
            ev->type = AS_EV_MOUSEMOVE; ev->x = mx; ev->y = my;
            return 1;
        case IDCMP_VANILLAKEY:
            ev->type = AS_EV_KEY;
            if (code == 8) ev->key = AS_KEY_BACKSPACE;
            else if (code == 9) ev->key = AS_KEY_TAB;
            else if (code == 13) ev->key = AS_KEY_RETURN;
            else if (code == 27) ev->key = AS_KEY_ESC;
            else if (code == 127) ev->key = AS_KEY_DELETE;
            else ev->key = code;
            return 1;
        case IDCMP_RAWKEY:
            ev->type = AS_EV_KEY;
            if (code == 0x4C) ev->key = AS_KEY_UP;
            else if (code == 0x4D) ev->key = AS_KEY_DOWN;
            else if (code == 0x4F) ev->key = AS_KEY_LEFT;
            else if (code == 0x4E) ev->key = AS_KEY_RIGHT;
            else if (code == 0x50) ev->key = AS_KEY_F1;
            else if (code == 0x51) ev->key = AS_KEY_F2;
            else if (code == 0x58) ev->key = AS_KEY_F9;
            else return 0;
            return 1;
        default:
            return 0;
    }
}

void as_plat_set_title(AsApp *app, const char *title)
{
    AsAmigaCtx *ctx = (AsAmigaCtx *)app->plat;
    if (!ctx || !ctx->window || !title) return;
    as_strlcpy(ctx->title_buf, title, sizeof(ctx->title_buf));
    SetWindowTitles(ctx->window, (CONST_STRPTR)ctx->title_buf, (CONST_STRPTR)-1);
}

int as_plat_file_dialog(AsApp *app, const char *title, int save, char *path_out, size_t cap)
{
    AsAmigaCtx *ctx = (AsAmigaCtx *)app->plat;
    if (!AslBase || !path_out || cap == 0) return 0;
    struct FileRequester *fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_Window, (ULONG)(ctx ? ctx->window : NULL),
        ASLFR_TitleText, (ULONG)(title ? title : "Select File"),
        ASLFR_DoSaveMode, save ? TRUE : FALSE,
        TAG_DONE);
    if (!fr) return 0;
    int ok = 0;
    if (AslRequest(fr, NULL)) {
        char buf[384];
        as_strlcpy(buf, fr->fr_Drawer ? (const char *)fr->fr_Drawer : "", sizeof(buf));
        if (AddPart((STRPTR)buf, (CONST_STRPTR)fr->fr_File, sizeof(buf))) {
            as_strlcpy(path_out, buf, cap);
            ok = 1;
        }
    }
    FreeAslRequest(fr);
    return ok;
}

int as_plat_font_dialog(AsApp *app, char *font_name_out, size_t cap, int *size_out)
{
    AsAmigaCtx *ctx = (AsAmigaCtx *)app->plat;
    if (!AslBase || !font_name_out || cap == 0) return 0;
    struct FontRequester *fr = (struct FontRequester *)AllocAslRequestTags(ASL_FontRequest,
        ASLFO_Window, (ULONG)(ctx ? ctx->window : NULL),
        ASLFO_TitleText, (ULONG)"Select Intuition / Workbench Font",
        TAG_DONE);
    if (!fr) return 0;
    int ok = 0;
    if (AslRequest(fr, NULL) && fr->fo_Attr.ta_Name) {
        as_strlcpy(font_name_out, (const char *)fr->fo_Attr.ta_Name, cap);
        if (size_out) *size_out = (int)fr->fo_Attr.ta_YSize;
        ok = 1;
    }
    FreeAslRequest(fr);
    return ok;
}

int as_plat_arexx_run_script(AsApp *app, const char *path)
{
    AsAmigaCtx *ctx = app ? (AsAmigaCtx *)app->plat : NULL;
    if (!app || !path || !*path) return 0;
    if (RexxSysBase && ctx && ctx->rexx_port) {
        struct RexxMsg *rm = CreateRexxMsg(ctx->rexx_port, (CONST_STRPTR)"rexx",
                                           (CONST_STRPTR)ctx->rexx_port_name);
        if (rm) {
            rm->rm_Action = RXCOMM;
            rm->rm_Args[0] = (STRPTR)CreateArgstring((CONST_STRPTR)path, (ULONG)strlen(path));
            if (rm->rm_Args[0]) {
                Forbid();
                struct MsgPort *rexx_master = FindPort((CONST_STRPTR)"REXX");
                if (rexx_master) {
                    PutMsg(rexx_master, (struct Message *)rm);
                    ctx->rexx_pending++;
                    Permit();
                    return 1;
                }
                Permit();
                DeleteArgstring((UBYTE *)rm->rm_Args[0]);
            }
            DeleteRexxMsg(rm);
        }
    }
    /* Graceful fallback if RexxMast is not running: execute via built-in batch interpreter */
    return as_ui_exec_arexx_file(app, path);
}

#endif /* __AMIGA__ */
