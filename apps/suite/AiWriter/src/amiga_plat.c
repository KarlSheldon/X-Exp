#ifdef __AMIGA__

#include "fw.h"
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

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Embedded AmigaDOS version & stack cookies */
const char fw_ver_cookie[]   = "$VER: AiWriter " FW_VERSION " (" FW_DATE ") Amiga 68060 (toolbar.library RTG/AGA)";
const char fw_stack_cookie[] = "$STACK:262144";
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
static int            s_amiga_own_gfx = 0;

/* Complete 9-menu AiWriter menu strip */
static struct NewMenu fw_newmenu[] = {
    { NM_TITLE, (STRPTR)"Project", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"New",             (STRPTR)"N", 0, 0, (APTR)FW_CMD_NEW },
    { NM_ITEM,  (STRPTR)"Open...",         (STRPTR)"O", 0, 0, (APTR)FW_CMD_OPEN },
    { NM_ITEM,  (STRPTR)"Save",            (STRPTR)"S", 0, 0, (APTR)FW_CMD_SAVE },
    { NM_ITEM,  (STRPTR)"Save As...",      (STRPTR)"W", 0, 0, (APTR)FW_CMD_SAVEAS },
    { NM_ITEM,  (STRPTR)"Save As Format",  0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"Word (.docx)...", 0,           0, 0, (APTR)FW_CMD_SAVE_DOCX },
    { NM_SUB,   (STRPTR)"OpenDoc (.odt)...", 0,         0, 0, (APTR)FW_CMD_SAVE_ODT },
    { NM_SUB,   (STRPTR)"Rich Text (.rtf)...", 0,       0, 0, (APTR)FW_CMD_SAVE_RTF },
    { NM_SUB,   (STRPTR)"HTML5 (.html)...", 0,          0, 0, (APTR)FW_CMD_SAVE_HTML },
    { NM_SUB,   (STRPTR)"Markdown (.md)...", 0,         0, 0, (APTR)FW_CMD_SAVE_MD },
    { NM_SUB,   (STRPTR)"AmigaGuide (.guide)...", 0,    0, 0, (APTR)FW_CMD_SAVE_GUIDE },
    { NM_ITEM,  (STRPTR)"Export",          0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"PDF (.pdf)...",   0,           0, 0, (APTR)FW_CMD_EXPORT_PDF },
    { NM_SUB,   (STRPTR)"PostScript (.ps)", 0,          0, 0, (APTR)FW_CMD_EXPORT_PS },
    { NM_SUB,   (STRPTR)"Plain ASCII (.txt)", 0,        0, 0, (APTR)FW_CMD_EXPORT_ASCII },
    { NM_SUB,   (STRPTR)"IFF FTXT (.ftxt)", 0,          0, 0, (APTR)FW_CMD_EXPORT_FTXT },
    { NM_ITEM,  (STRPTR)"Import",          0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"Any DataType / File...", (STRPTR)"E", 0, 0, (APTR)FW_CMD_IMPORT_FILE },
    { NM_SUB,   (STRPTR)"Text / Document...",     0,           0, 0, (APTR)FW_CMD_IMPORT_TEXT },
    { NM_SUB,   (STRPTR)"Graphic (ILBM/PNG/DT)...", 0,         0, 0, (APTR)FW_CMD_INSERT_ILBM },
    { NM_SUB,   (STRPTR)"Table / Sheet...",       (STRPTR)"T", 0, 0, (APTR)FW_CMD_IMPORT_TABLE },
    { NM_ITEM,  NM_BARLABEL,               0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Print...",        (STRPTR)"P", 0, 0, (APTR)FW_CMD_PRINT },
    { NM_ITEM,  (STRPTR)"Print Merge...",  0,           0, 0, (APTR)FW_CMD_PRINT_MERGE },
    { NM_ITEM,  (STRPTR)"Page Setup...",   0,           0, 0, (APTR)FW_CMD_PAGE_SETUP },
    { NM_ITEM,  (STRPTR)"Preferences...",  0,           0, 0, (APTR)FW_CMD_PREFS_DISPLAY },
    { NM_ITEM,  (STRPTR)"About...",        0,           0, 0, (APTR)FW_CMD_ABOUT },
    { NM_ITEM,  (STRPTR)"Quit",            (STRPTR)"Q", 0, 0, (APTR)FW_CMD_QUIT },

    { NM_TITLE, (STRPTR)"Edit", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Undo",            (STRPTR)"Z", 0, 0, (APTR)FW_CMD_UNDO },
    { NM_ITEM,  NM_BARLABEL,               0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Cut",             (STRPTR)"X", 0, 0, (APTR)FW_CMD_CUT },
    { NM_ITEM,  (STRPTR)"Copy",            (STRPTR)"C", 0, 0, (APTR)FW_CMD_COPY },
    { NM_ITEM,  (STRPTR)"Paste",           (STRPTR)"V", 0, 0, (APTR)FW_CMD_PASTE },
    { NM_ITEM,  (STRPTR)"Paste Special",   0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"Paste Special...", (STRPTR)"H", 0, 0, (APTR)FW_CMD_PASTE_SPECIAL },
    { NM_SUB,   (STRPTR)"Paste Plain Text", 0,           0, 0, (APTR)FW_CMD_PASTE_PLAIN },
    { NM_SUB,   (STRPTR)"Paste Formatting Only", 0,      0, 0, (APTR)FW_CMD_PASTE_STYLE },
    { NM_SUB,   (STRPTR)"Paste As Table",   0,           0, 0, (APTR)FW_CMD_PASTE_TABLE },
    { NM_SUB,   (STRPTR)"Paste Smart (Auto)", 0,        0, 0, (APTR)FW_CMD_PASTE_SMART },
    { NM_ITEM,  (STRPTR)"Copy Special",    0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"Append Copy",     0,           0, 0, (APTR)FW_CMD_COPY_APPEND },
    { NM_SUB,   (STRPTR)"Append Cut",      0,           0, 0, (APTR)FW_CMD_CUT_APPEND },
    { NM_SUB,   (STRPTR)"Copy As Plain Text", 0,        0, 0, (APTR)FW_CMD_COPY_AS_PLAIN },
    { NM_SUB,   (STRPTR)"Copy As HTML",    0,           0, 0, (APTR)FW_CMD_COPY_AS_HTML },
    { NM_SUB,   (STRPTR)"Copy As Markdown", 0,          0, 0, (APTR)FW_CMD_COPY_AS_MD },
    { NM_SUB,   (STRPTR)"Copy As RTF",     0,           0, 0, (APTR)FW_CMD_COPY_AS_RTF },
    { NM_ITEM,  (STRPTR)"Clipboard",       0,           0, 0, 0 },
    { NM_SUB,   (STRPTR)"Clipboard Manager...", (STRPTR)"Y", 0, 0, (APTR)FW_CMD_CLIP_MANAGER },
    { NM_SUB,   (STRPTR)"Load Clipboard File...", 0,    0, 0, (APTR)FW_CMD_CLIP_IMPORT_FILE },
    { NM_SUB,   (STRPTR)"Save Clipboard File...", 0,    0, 0, (APTR)FW_CMD_CLIP_EXPORT_FILE },
    { NM_SUB,   (STRPTR)"Next Unit (0-9)", 0,           0, 0, (APTR)FW_CMD_CLIP_UNIT_CYCLE },
    { NM_SUB,   (STRPTR)"Unit 0",          0,           0, 0, (APTR)FW_CMD_CLIP_UNIT_0 },
    { NM_SUB,   (STRPTR)"Unit 1",          0,           0, 0, (APTR)FW_CMD_CLIP_UNIT_1 },
    { NM_SUB,   (STRPTR)"Unit 2",          0,           0, 0, (APTR)FW_CMD_CLIP_UNIT_2 },
    { NM_SUB,   (STRPTR)"Unit 3",          0,           0, 0, (APTR)FW_CMD_CLIP_UNIT_3 },
    { NM_SUB,   (STRPTR)"Clear Clipboard", 0,           0, 0, (APTR)FW_CMD_CLIP_CLEAR },
    { NM_ITEM,  (STRPTR)"Clear",           0,           0, 0, (APTR)FW_CMD_CLEAR },
    { NM_ITEM,  (STRPTR)"Select All",      (STRPTR)"A", 0, 0, (APTR)FW_CMD_SELECT_ALL },
    { NM_ITEM,  NM_BARLABEL,               0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Insert Date",     (STRPTR)"3", 0, 0, (APTR)FW_CMD_INSERT_DATE },
    { NM_ITEM,  (STRPTR)"Insert Time",     (STRPTR)"5", 0, 0, (APTR)FW_CMD_INSERT_TIME },
    { NM_ITEM,  (STRPTR)"Insert Page #",   (STRPTR)"7", 0, 0, (APTR)FW_CMD_INSERT_PAGENO },
    { NM_ITEM,  (STRPTR)"Insert Merge...", (STRPTR)"8", 0, 0, (APTR)FW_CMD_INSERT_MERGE },
    { NM_ITEM,  (STRPTR)"Update Date",     (STRPTR)"4", 0, 0, (APTR)FW_CMD_UPDATE_DATE },
    { NM_ITEM,  (STRPTR)"Update Time",     (STRPTR)"6", 0, 0, (APTR)FW_CMD_UPDATE_TIME },
    { NM_ITEM,  (STRPTR)"Copy Ruler",      (STRPTR)"0", 0, 0, (APTR)FW_CMD_COPY_RULER },
    { NM_ITEM,  (STRPTR)"Paste Ruler",     (STRPTR)"1", 0, 0, (APTR)FW_CMD_PASTE_RULER },

    { NM_TITLE, (STRPTR)"Page", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Fit Page Width",  0,           0, 0, (APTR)FW_CMD_VIEW_FIT_WIDTH },
    { NM_ITEM,  (STRPTR)"Fit Whole Page",  0,           0, 0, (APTR)FW_CMD_VIEW_FIT_PAGE },
    { NM_ITEM,  NM_BARLABEL,               0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"View 25%",        0,           0, 0, (APTR)FW_CMD_VIEW_25 },
    { NM_ITEM,  (STRPTR)"View 50%",        0,           0, 0, (APTR)FW_CMD_VIEW_50 },
    { NM_ITEM,  (STRPTR)"View 75%",        0,           0, 0, (APTR)FW_CMD_VIEW_75 },
    { NM_ITEM,  (STRPTR)"View 100%",       0,           0, 0, (APTR)FW_CMD_VIEW_100 },
    { NM_ITEM,  (STRPTR)"View 125%",       0,           0, 0, (APTR)FW_CMD_VIEW_125 },
    { NM_ITEM,  (STRPTR)"View 150%",       0,           0, 0, (APTR)FW_CMD_VIEW_150 },
    { NM_ITEM,  (STRPTR)"View 200%",       0,           0, 0, (APTR)FW_CMD_VIEW_200 },
    { NM_ITEM,  (STRPTR)"View 300%",       0,           0, 0, (APTR)FW_CMD_VIEW_300 },
    { NM_ITEM,  (STRPTR)"View 400%",       0,           0, 0, (APTR)FW_CMD_VIEW_400 },
    { NM_ITEM,  NM_BARLABEL,               0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Insert Break",    (STRPTR)"L", 0, 0, (APTR)FW_CMD_INSERT_PB },
    { NM_ITEM,  (STRPTR)"Remove Break",    0,           0, 0, (APTR)FW_CMD_REMOVE_PB },
    { NM_ITEM,  (STRPTR)"Go To Page...",   (STRPTR)"G", 0, 0, (APTR)FW_CMD_GOTO_PAGE },
    { NM_ITEM,  NM_BARLABEL,               0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Body Page",       0,           0, 0, (APTR)FW_CMD_SEC_BODY },
    { NM_ITEM,  (STRPTR)"Left Master",     0,           0, 0, (APTR)FW_CMD_SEC_LMASTER },
    { NM_ITEM,  (STRPTR)"Right Master",    0,           0, 0, (APTR)FW_CMD_SEC_RMASTER },
    { NM_ITEM,  (STRPTR)"Header",          0,           0, 0, (APTR)FW_CMD_SEC_HEADER },
    { NM_ITEM,  (STRPTR)"Footer",          0,           0, 0, (APTR)FW_CMD_SEC_FOOTER },
    { NM_ITEM,  (STRPTR)"Cycle Rulers",    0,           0, 0, (APTR)FW_CMD_CYCLE_RULER },

    { NM_TITLE, (STRPTR)"Toolbars", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Tabbed Toolbars", 0, CHECKIT | MENUTOGGLE, 0, (APTR)FW_CMD_TOGGLE_TB_TABBED },
    { NM_ITEM,  NM_BARLABEL,               0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Action Toolbar",  0, CHECKIT | MENUTOGGLE | CHECKED, 0, (APTR)FW_CMD_TOGGLE_TB_ACTION },
    { NM_ITEM,  (STRPTR)"Format Toolbar",  0, CHECKIT | MENUTOGGLE | CHECKED, 0, (APTR)FW_CMD_TOGGLE_TB_FORMAT },
    { NM_ITEM,  (STRPTR)"Drawing Toolbar", 0, CHECKIT | MENUTOGGLE | CHECKED, 0, (APTR)FW_CMD_TOGGLE_TB_DRAW },
    { NM_ITEM,  NM_BARLABEL,               0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Show All Toolbars", 0, 0, 0, (APTR)FW_CMD_TB_SHOW_ALL },
    { NM_ITEM,  (STRPTR)"Hide All Toolbars", 0, 0, 0, (APTR)FW_CMD_TB_HIDE_ALL },

    { NM_TITLE, (STRPTR)"Text", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Open Font...",    (STRPTR)"=", 0, 0, (APTR)FW_CMD_FONT_OPEN },
    { NM_ITEM,  (STRPTR)"Font Picker...",    0,           0, 0, (APTR)FW_CMD_FONT_PICKER },
    { NM_ITEM,  (STRPTR)"Workbench Font...", (STRPTR)"-", 0, 0, (APTR)FW_CMD_FONT_WORKBENCH },
    { NM_ITEM,  NM_BARLABEL,               0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"SoftSerif",       0,           0, 0, (APTR)FW_CMD_FONT_SERIF },
    { NM_ITEM,  (STRPTR)"SoftSans",        0,           0, 0, (APTR)FW_CMD_FONT_SANS },
    { NM_ITEM,  (STRPTR)"Topaz",           0,           0, 0, (APTR)FW_CMD_FONT_TOPAZ },
    { NM_ITEM,  (STRPTR)"Courier",         0,           0, 0, (APTR)FW_CMD_FONT_COURIER },
    { NM_ITEM,  NM_BARLABEL,               0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Normal",          0,           0, 0, (APTR)FW_CMD_STYLE_NORMAL },
    { NM_ITEM,  (STRPTR)"Bold",            (STRPTR)"B", 0, 0, (APTR)FW_CMD_STYLE_BOLD },
    { NM_ITEM,  (STRPTR)"Italic",          (STRPTR)"I", 0, 0, (APTR)FW_CMD_STYLE_ITALIC },
    { NM_ITEM,  (STRPTR)"Underline",       (STRPTR)"U", 0, 0, (APTR)FW_CMD_STYLE_UNDER },
    { NM_ITEM,  (STRPTR)"StrikeThru",      0,           0, 0, (APTR)FW_CMD_STYLE_STRIKE },
    { NM_ITEM,  NM_BARLABEL,               0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Type Specs...",   0,           0, 0, (APTR)FW_CMD_TYPE_SPECS },
    { NM_ITEM,  (STRPTR)"Paragraph...",    0,           0, 0, (APTR)FW_CMD_PARAGRAPH },

    { NM_TITLE, (STRPTR)"Graphics", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Insert Graphic...", 0,         0, 0, (APTR)FW_CMD_INSERT_ILBM },
    { NM_ITEM,  (STRPTR)"Insert Table/Sheet...", 0,     0, 0, (APTR)FW_CMD_IMPORT_TABLE },
    { NM_ITEM,  (STRPTR)"Settings...",     0,           0, 0, (APTR)FW_CMD_GFX_SETTINGS },
    { NM_ITEM,  (STRPTR)"Bring To Front",  (STRPTR)"J", 0, 0, (APTR)FW_CMD_GFX_FRONT },
    { NM_ITEM,  (STRPTR)"Send To Back",    (STRPTR)"K", 0, 0, (APTR)FW_CMD_GFX_BACK },
    { NM_ITEM,  (STRPTR)"Lock",            0,           0, 0, (APTR)FW_CMD_GFX_LOCK },
    { NM_ITEM,  (STRPTR)"Unlock",          0,           0, 0, (APTR)FW_CMD_GFX_UNLOCK },
    { NM_ITEM,  (STRPTR)"Delete Object",   0,           0, 0, (APTR)FW_CMD_GFX_DELETE },

    { NM_TITLE, (STRPTR)"Extras", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Find...",         (STRPTR)"F", 0, 0, (APTR)FW_CMD_FIND },
    { NM_ITEM,  (STRPTR)"Replace...",      (STRPTR)"R", 0, 0, (APTR)FW_CMD_REPLACE },
    { NM_ITEM,  (STRPTR)"Speller...",           (STRPTR)"[", 0, 0, (APTR)FW_CMD_SPELLER },
    { NM_ITEM,  (STRPTR)"Check Spelling Inline", 0,          0, 0, (APTR)FW_CMD_SPELL_CHECK_NOW },
    { NM_ITEM,  (STRPTR)"Clear Spell Marks",     0,          0, 0, (APTR)FW_CMD_SPELL_CLEAR_MARKS },
    { NM_ITEM,  (STRPTR)"Live Spell Check (UK)", 0, CHECKIT | MENUTOGGLE | CHECKED, 0, (APTR)FW_CMD_TOGGLE_LIVE_SPELL },
    { NM_ITEM,  (STRPTR)"Thesaurus...",         (STRPTR)"]", 0, 0, (APTR)FW_CMD_THESAURUS },
    { NM_ITEM,  (STRPTR)"Sort Ascending",  0,           0, 0, (APTR)FW_CMD_SORT_ASC },
    { NM_ITEM,  (STRPTR)"Sort Descending", 0,           0, 0, (APTR)FW_CMD_SORT_DESC },
    { NM_ITEM,  (STRPTR)"Statistics...",   0,           0, 0, (APTR)FW_CMD_STATS },
    { NM_ITEM,  (STRPTR)"Help (F1)",       0,           0, 0, (APTR)FW_CMD_HELP },

    { NM_TITLE, (STRPTR)"Styles", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Define...",       0, 0, 0, (APTR)FW_CMD_STYLE_DEFINE },
    { NM_ITEM,  NM_BARLABEL,               0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"No Style",        0, 0, 0, (APTR)(FW_CMD_APPLY_STYLE_0 + 0) },
    { NM_ITEM,  (STRPTR)"Body Text",       0, 0, 0, (APTR)(FW_CMD_APPLY_STYLE_0 + 1) },
    { NM_ITEM,  (STRPTR)"Headline",        0, 0, 0, (APTR)(FW_CMD_APPLY_STYLE_0 + 2) },
    { NM_ITEM,  (STRPTR)"Subhead 1",       0, 0, 0, (APTR)(FW_CMD_APPLY_STYLE_0 + 3) },
    { NM_ITEM,  (STRPTR)"Subhead 2",       0, 0, 0, (APTR)(FW_CMD_APPLY_STYLE_0 + 4) },
    { NM_ITEM,  (STRPTR)"Promote Outline", 0, 0, 0, (APTR)FW_CMD_OUTLINE_PROMOTE },
    { NM_ITEM,  (STRPTR)"Demote Outline",  0, 0, 0, (APTR)FW_CMD_OUTLINE_DEMOTE },

    { NM_TITLE, (STRPTR)"ARexx", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"ARexx Console...", (STRPTR)"D", 0, 0, (APTR)FW_CMD_AREXX_CONSOLE },
    { NM_ITEM,  (STRPTR)"Run Script...",    (STRPTR)"M", 0, 0, (APTR)FW_CMD_AREXX_OTHER },
    { NM_ITEM,  NM_BARLABEL,                0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Record Macro",     0, CHECKIT | MENUTOGGLE, 0, (APTR)FW_CMD_AREXX_REC_TOGGLE },
    { NM_ITEM,  (STRPTR)"Play Recorded",    0,           0, 0, (APTR)FW_CMD_AREXX_REC_PLAY },
    { NM_ITEM,  (STRPTR)"Save Recorded...", 0,           0, 0, (APTR)FW_CMD_AREXX_REC_SAVE },
    { NM_ITEM,  NM_BARLABEL,                0,           0, 0, 0 },
    { NM_ITEM,  (STRPTR)"AMacro_1",         0,           0, 0, (APTR)FW_CMD_AREXX_M1 },
    { NM_ITEM,  (STRPTR)"AMacro_2",         0,           0, 0, (APTR)FW_CMD_AREXX_M2 },
    { NM_ITEM,  (STRPTR)"AMacro_3",         0,           0, 0, (APTR)FW_CMD_AREXX_M3 },
    { NM_ITEM,  (STRPTR)"AMacro_4",         0,           0, 0, (APTR)FW_CMD_AREXX_M4 },
    { NM_ITEM,  (STRPTR)"AMacro_5",         0,           0, 0, (APTR)FW_CMD_AREXX_M5 },

    { NM_END, NULL, 0, 0, 0, 0 }
};

typedef struct FwAmigaCtx {
    struct Screen *screen;
    struct Screen *pub_screen;
    struct Window *window;
    APTR           vi;
    struct Menu   *menu_strip;
    APTR           tb_top;
    int            last_tb_action_vis;
    int            is_rtg;
    int            own_screen;
    uint8_t       *chunky_buf;
    size_t         chunky_cap;
    char           title_buf[160];
    struct MsgPort *rexx_port;
    char           rexx_port_name[48];
    int            pending_rexx_replies;
} FwAmigaCtx;

void fw_plat_get_datetime(char *date_out, size_t dcap, char *time_out, size_t tcap)
{
    struct DateTime dt;
    char day[32], dstr[32], tstr[32];
    if (DOSBase) {
        DateStamp(&dt.dat_Stamp);
        dt.dat_Format  = FORMAT_USA;
        dt.dat_Flags   = 0;
        dt.dat_StrDay  = (UBYTE *)day;
        dt.dat_StrDate = (UBYTE *)dstr;
        dt.dat_StrTime = (UBYTE *)tstr;
        if (DateToStr(&dt)) {
            if (date_out && dcap) fw_strlcpy(date_out, dstr, dcap);
            if (time_out && tcap) fw_strlcpy(time_out, tstr, tcap);
            return;
        }
    }
    if (date_out && dcap) fw_strlcpy(date_out, FW_DATE, dcap);
    if (time_out && tcap) fw_strlcpy(time_out, "12:00", tcap);
}

int fw_plat_file_exists(const char *path)
{
    BPTR lock;
    if (!path || !*path || !DOSBase) return 0;
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (lock) { UnLock(lock); return 1; }
    return 0;
}

int fw_plat_backup_file(const char *path)
{
    char bak[300];
    if (!path || !*path || !DOSBase) return 0;
    snprintf(bak, sizeof(bak), "%s.BAK", path);
    DeleteFile((CONST_STRPTR)bak);
    return Rename((CONST_STRPTR)path, (CONST_STRPTR)bak) ? 1 : 0;
}

int fw_plat_list_dir(const char *dir, FwDirEntry *out, int max_out)
{
    BPTR lock;
    struct FileInfoBlock *fib;
    int cnt = 0;
    if (!DOSBase || !out || max_out <= 0) return 0;
    lock = Lock((CONST_STRPTR)(dir && *dir && strcmp(dir, ".") != 0 ? dir : ""), ACCESS_READ);
    if (!lock) return 0;
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (!fib) { UnLock(lock); return 0; }
    if (Examine(lock, fib) && fib->fib_DirEntryType > 0) {
        while (cnt < max_out && ExNext(lock, fib)) {
            fw_strlcpy(out[cnt].name, (const char *)fib->fib_FileName, sizeof(out[cnt].name));
            out[cnt].is_dir = fib->fib_DirEntryType > 0 ? 1 : 0;
            out[cnt].size = (uint32_t)fib->fib_Size;
            cnt++;
        }
    }
    FreeDosObject(DOS_FIB, fib);
    UnLock(lock);
    return cnt;
}

int fw_plat_parse_workbench(void *wbstartup, FwOptions *opts, FwPrefs *prefs)
{
    struct WBStartup *wbs = (struct WBStartup *)wbstartup;
    struct Library *IconBase;
    static char wb_doc_buf[512];
    static char wb_port_buf[48];
    if (!wbs || !opts) return 0;

    /* Do NOT call ReplyMsg on wbs! libnix handles returning WBStartup on exit. */
    IconBase = OpenLibrary((CONST_STRPTR)"icon.library", 36);
    if (IconBase) {
        struct WBArg *arg = &wbs->sm_ArgList[0];
        BPTR old_dir = 0;
        struct DiskObject *dobj;
        if (wbs->sm_NumArgs > 1 && wbs->sm_ArgList[1].wa_Name) {
            arg = &wbs->sm_ArgList[1];
            fw_strlcpy(wb_doc_buf, (const char *)arg->wa_Name, sizeof(wb_doc_buf));
            opts->input_file = wb_doc_buf;
        }
        if (arg->wa_Lock) old_dir = CurrentDir(arg->wa_Lock);
        dobj = GetDiskObject((CONST_STRPTR)(arg->wa_Name ? (const char *)arg->wa_Name : FW_APP_NAME));
        if (dobj && dobj->do_ToolTypes) {
            STRPTR val;
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"SCREEN");
            if (val) {
                if (MatchToolValue(val, (STRPTR)"RTG") || MatchToolValue(val, (STRPTR)"CL")) opts->display_mode = FW_DISP_RTG;
                else if (MatchToolValue(val, (STRPTR)"AGA") || MatchToolValue(val, (STRPTR)"CN")) opts->display_mode = FW_DISP_AGA;
                else opts->display_mode = FW_DISP_WB;
            }
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"WIDTH");
            if (val) opts->req_width = atoi((const char *)val);
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"HEIGHT");
            if (val) opts->req_height = atoi((const char *)val);
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"ZOOM");
            if (val) {
                if (MatchToolValue(val, (STRPTR)"FITWIDTH")) opts->init_fit_mode = FW_FIT_WIDTH;
                else if (MatchToolValue(val, (STRPTR)"FITPAGE")) opts->init_fit_mode = FW_FIT_PAGE;
                else {
                    int zp = atoi((const char *)val);
                    if (zp >= 25 && zp <= 400) opts->init_zoom = zp;
                }
            }
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"DPI");
            if (val) {
                int dv = atoi((const char *)val);
                if (dv >= 36 && dv <= 288) { opts->init_dpi_x = dv; opts->init_dpi_y = dv; }
            }
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"TOOLBAR");
            if (val && MatchToolValue(val, (STRPTR)"NO")) opts->use_toolbar = 0;
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"ACTIONBAR");
            if (val && MatchToolValue(val, (STRPTR)"NO")) opts->hide_tb_action = 1;
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"FORMATBAR");
            if (val && MatchToolValue(val, (STRPTR)"NO")) opts->hide_tb_format = 1;
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"DRAWBAR");
            if (val && MatchToolValue(val, (STRPTR)"NO")) opts->hide_tb_draw = 1;
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"TABBEDBARS");
            if (val && MatchToolValue(val, (STRPTR)"YES")) opts->init_tabbed_tb = 1;
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"LIVESPELL");
            if (val) {
                if (MatchToolValue(val, (STRPTR)"NO") || MatchToolValue(val, (STRPTR)"OFF") || MatchToolValue(val, (STRPTR)"MANUAL"))
                    opts->init_live_spell = 0;
                else if (MatchToolValue(val, (STRPTR)"YES") || MatchToolValue(val, (STRPTR)"ON") || MatchToolValue(val, (STRPTR)"LIVE"))
                    opts->init_live_spell = 1;
            }
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"WINMENU");
            if (val && MatchToolValue(val, (STRPTR)"NO")) opts->use_winmenu = 0;
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"PORTNAME");
            if (val && val[0]) {
                fw_strlcpy(wb_port_buf, (const char *)val, sizeof(wb_port_buf));
                opts->arexx_port_opt = wb_port_buf;
            }
            if (prefs) {
                val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"CLIPUNIT");
                if (val) {
                    int cu = atoi((const char *)val);
                    if (cu >= 0 && cu <= 9) {
                        opts->init_clip_unit = cu;
                        prefs->clip_unit = (uint8_t)cu;
                    }
                }
                val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"DOCDRAWER");
                if (val) fw_strlcpy(prefs->doc_drawer, (const char *)val, sizeof(prefs->doc_drawer));
                val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"GFXDRAWER");
                if (val) fw_strlcpy(prefs->gfx_drawer, (const char *)val, sizeof(prefs->gfx_drawer));
                val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"MACRODRAWER");
                if (val) fw_strlcpy(prefs->macro_drawer, (const char *)val, sizeof(prefs->macro_drawer));
                val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"FONTDRAWER");
                if (val) fw_strlcpy(prefs->font_drawer, (const char *)val, sizeof(prefs->font_drawer));
                if (FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"MAKEBACKUP")) prefs->make_backup = 1;
                if (FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"NOICON")) prefs->no_icon = 1;
            }
            FreeDiskObject(dobj);
        }
        if (arg->wa_Lock) CurrentDir(old_dir);
        CloseLibrary(IconBase);
    }
    return 1;
}

int fw_plat_file_dialog(FwApp *app, int save_mode, const char *title,
                        const char *init_dir, char *out_path, size_t out_cap)
{
    FwAmigaCtx *ctx = app ? (FwAmigaCtx *)app->plat_ctx : NULL;
    struct FileRequester *req;
    int res = -1;
    if (!AslBase) AslBase = OpenLibrary((CONST_STRPTR)"asl.library", 37);
    if (!AslBase || !ctx || !ctx->window) return -1;
    req = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_Window, (ULONG)ctx->window,
        ASLFR_TitleText, (ULONG)(title ? title : "Select File"),
        ASLFR_InitialDrawer, (ULONG)(init_dir && strcmp(init_dir, ".") != 0 ? init_dir : ""),
        ASLFR_DoSaveMode, save_mode ? TRUE : FALSE,
        TAG_DONE);
    if (!req) return -1;
    if (AslRequest(req, NULL)) {
        if (req->fr_Drawer && req->fr_Drawer[0]) {
            size_t dl = strlen((const char *)req->fr_Drawer);
            if (req->fr_Drawer[dl - 1] == ':' || req->fr_Drawer[dl - 1] == '/')
                snprintf(out_path, out_cap, "%s%s", (const char *)req->fr_Drawer, (const char *)req->fr_File);
            else
                snprintf(out_path, out_cap, "%s/%s", (const char *)req->fr_Drawer, (const char *)req->fr_File);
        } else {
            fw_strlcpy(out_path, (const char *)req->fr_File, out_cap);
        }
        res = 1;
    } else {
        res = 0;
    }
    FreeAslRequest(req);
    return res;
}

static int amiga_font_dialog_cb(FwApp *app, char *out_name, size_t name_cap,
                                int *out_size, uint8_t *out_style)
{
    FwAmigaCtx *ctx = app ? (FwAmigaCtx *)app->plat_ctx : NULL;
    struct FontRequester *req;
    int res = 0;
    const char *init_nm = fw_fonts_name((int)app->doc.cur_attr.font_id);
    char init_buf[80];
    ULONG init_sz = (out_size && *out_size >= 6 && *out_size <= 96) ? (ULONG)*out_size : 12UL;
    UBYTE init_st = 0;

    if (!AslBase) AslBase = OpenLibrary((CONST_STRPTR)"asl.library", 37);
    if (!AslBase || !ctx || !ctx->window || !out_name || name_cap == 0) return 0;

    if (out_style) {
        if (*out_style & FW_STYLE_BOLD)      init_st |= FSF_BOLD;
        if (*out_style & FW_STYLE_ITALIC)    init_st |= FSF_ITALIC;
        if (*out_style & FW_STYLE_UNDERLINE) init_st |= FSF_UNDERLINED;
    }
    if (init_nm && init_nm[0]) snprintf(init_buf, sizeof(init_buf), "%s.font", init_nm);
    else fw_strlcpy(init_buf, "topaz.font", sizeof(init_buf));

    req = (struct FontRequester *)AllocAslRequestTags(ASL_FontRequest,
        ASLFO_Window, (ULONG)ctx->window,
        ASLFO_TitleText, (ULONG)"Select Workbench / Intuition Font",
        ASLFO_InitialName, (ULONG)init_buf,
        ASLFO_InitialSize, init_sz,
        ASLFO_InitialStyle, (ULONG)init_st,
        ASLFO_DoStyle, TRUE,
        ASLFO_MinHeight, 6,
        ASLFO_MaxHeight, 96,
        TAG_DONE);
    if (!req) return 0;

    if (AslRequest(req, NULL)) {
        if (req->fo_Attr.ta_Name) {
            fw_strlcpy(out_name, (const char *)req->fo_Attr.ta_Name, name_cap);
        }
        if (out_size && req->fo_Attr.ta_YSize >= 6 && req->fo_Attr.ta_YSize <= 96) {
            *out_size = (int)req->fo_Attr.ta_YSize;
        }
        if (out_style) {
            uint8_t st = 0;
            if (req->fo_Attr.ta_Style & FSF_BOLD)       st |= FW_STYLE_BOLD;
            if (req->fo_Attr.ta_Style & FSF_ITALIC)     st |= FW_STYLE_ITALIC;
            if (req->fo_Attr.ta_Style & FSF_UNDERLINED) st |= FW_STYLE_UNDERLINE;
            *out_style = st;
        }
        res = 1;
    }
    FreeAslRequest(req);
    return res;
}

static void sync_toolbar_menu_checks(FwApp *app, FwAmigaCtx *ctx)
{
    struct Menu *m;
    if (!ctx || !ctx->menu_strip) return;
    if (ctx->window && !ToolbarBase) ClearMenuStrip(ctx->window);
    for (m = ctx->menu_strip; m; m = m->NextMenu) {
        struct MenuItem *mi;
        for (mi = m->FirstItem; mi; mi = mi->NextItem) {
            int cmd = (int)(uintptr_t)GTMENUITEM_USERDATA(mi);
            if (cmd == FW_CMD_TOGGLE_TB_TABBED) {
                if (app->prefs.tabbed_toolbars) mi->Flags |= CHECKED;
                else mi->Flags &= (UWORD)~CHECKED;
            } else if (cmd == FW_CMD_TOGGLE_TB_ACTION) {
                if (app->prefs.show_tb_action) mi->Flags |= CHECKED;
                else mi->Flags &= (UWORD)~CHECKED;
            } else if (cmd == FW_CMD_TOGGLE_TB_FORMAT) {
                if (app->prefs.show_tb_format) mi->Flags |= CHECKED;
                else mi->Flags &= (UWORD)~CHECKED;
            } else if (cmd == FW_CMD_TOGGLE_TB_DRAW) {
                if (app->prefs.show_tb_draw) mi->Flags |= CHECKED;
                else mi->Flags &= (UWORD)~CHECKED;
            } else if (cmd == FW_CMD_TOGGLE_LIVE_SPELL) {
                if (app->prefs.live_spell) mi->Flags |= CHECKED;
                else mi->Flags &= (UWORD)~CHECKED;
            } else if (cmd == FW_CMD_AREXX_REC_TOGGLE) {
                if (app->arexx_rec_active) mi->Flags |= CHECKED;
                else mi->Flags &= (UWORD)~CHECKED;
            }
        }
    }
    if (ctx->window && !ToolbarBase) ResetMenuStrip(ctx->window, ctx->menu_strip);
}

static void sync_chrome_cb(FwApp *app)
{
    FwAmigaCtx *ctx = (FwAmigaCtx *)app->plat_ctx;
    if (!ctx || !ctx->window) return;
    snprintf(ctx->title_buf, sizeof(ctx->title_buf), "%.120s - %s%s",
             app->doc.filename, fw_section_name(app->doc.active_sec),
             app->doc.modified ? " *" : "");
    SetWindowTitles(ctx->window, (CONST_STRPTR)ctx->title_buf, (CONST_STRPTR)"AiWriter 1.0 (Amiga 68060)");
    sync_toolbar_menu_checks(app, ctx);
    if (ToolbarBase && ctx->tb_top) {
        struct TagItem t[2];
        int want_vis = (!app->prefs.tabbed_toolbars && app->prefs.show_tb_action) ? 1 : 0;
        t[0].ti_Tag = TBT_Checked; t[1].ti_Tag = TAG_DONE; t[1].ti_Data = 0;
        t[0].ti_Data = (app->doc.cur_attr.style_flags & FW_STYLE_BOLD) ? 1 : 0;
        fw_tb_SetTileAttrsA(ToolbarBase, ctx->tb_top, FW_CMD_STYLE_BOLD, t);
        t[0].ti_Data = (app->doc.cur_attr.style_flags & FW_STYLE_ITALIC) ? 1 : 0;
        fw_tb_SetTileAttrsA(ToolbarBase, ctx->tb_top, FW_CMD_STYLE_ITALIC, t);
        t[0].ti_Data = (app->doc.cur_attr.style_flags & FW_STYLE_UNDERLINE) ? 1 : 0;
        fw_tb_SetTileAttrsA(ToolbarBase, ctx->tb_top, FW_CMD_STYLE_UNDER, t);
        if (ctx->last_tb_action_vis != want_vis) {
            fw_tb_SetVisible(ToolbarBase, ctx->window, TB_DOCK_TOP, (ULONG)want_vis);
            fw_tb_RefreshWindowChrome(ToolbarBase, ctx->window);
            ctx->last_tb_action_vis = want_vis;
            app->win_w = ctx->window->Width - ctx->window->BorderLeft - ctx->window->BorderRight;
            app->win_h = ctx->window->Height - ctx->window->BorderTop - ctx->window->BorderBottom;
            if (app->win_w < 320) app->win_w = 320;
            if (app->win_h < 200) app->win_h = 200;
            app->dirty_render = 1;
        }
    }
}

static void add_tile(APTR strip, UWORD id, UWORD flags, UWORD gtype, APTR gdata, const char *tip)
{
    struct FwToolbarTile tile;
    memset(&tile, 0, sizeof(tile));
    tile.tile_id   = id;
    tile.menu_code = 0xFFFFU; /* MENUNULL -> delivers IDCMP_GADGETUP with Code = tile_id */
    tile.flags     = flags;
    tile.gfx_type  = gtype;
    tile.gfx_data  = gdata;
    tile.gfx_w     = (gtype == TBG_ARGB32) ? FW_ICON_DIM : 0;
    tile.gfx_h     = (gtype == TBG_ARGB32) ? FW_ICON_DIM : 0;
    tile.tooltip   = tip;
    fw_tb_AddTileStruct(ToolbarBase, strip, &tile);
}

static void setup_toolbar_library(FwApp *app, FwAmigaCtx *ctx)
{
    struct TagItem tags[6];
    struct IBox box;
    if (!app->opts.use_toolbar) return;
    ToolbarBase = OpenLibrary((CONST_STRPTR)TOOLBARNAME, TOOLBAR_VERSION);
    if (!ToolbarBase) return;

    if (app->opts.use_winmenu && ctx->menu_strip) {
        fw_tb_SetWindowMenu(ToolbarBase, ctx->window, ctx->menu_strip, TRUE);
    }

    /* Top docked action strip (18 tiles <= TB_MAX_TILES=24) */
    tags[0].ti_Tag = TBA_DockEdge;   tags[0].ti_Data = TB_DOCK_TOP;
    tags[1].ti_Tag = TBA_TileWidth;  tags[1].ti_Data = 26;
    tags[2].ti_Tag = TBA_TileHeight; tags[2].ti_Data = 26;
    tags[3].ti_Tag = TBA_Padding;    tags[3].ti_Data = 2;
    tags[4].ti_Tag = TBA_Spacing;    tags[4].ti_Data = 2;
    tags[5].ti_Tag = TAG_DONE;       tags[5].ti_Data = 0;
    ctx->tb_top = fw_tb_CreateA(ToolbarBase, tags);
    if (ctx->tb_top) {
        add_tile(ctx->tb_top, FW_CMD_NEW,          0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_NEW,     "New Document");
        add_tile(ctx->tb_top, FW_CMD_OPEN,         0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_OPEN,    "Open Document");
        add_tile(ctx->tb_top, FW_CMD_SAVE,         0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_SAVE,    "Save Document");
        add_tile(ctx->tb_top, FW_CMD_PRINT,        0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_PRINT,   "Print / Export");
        add_tile(ctx->tb_top, 0,       TBF_SEPARATOR, TBG_NONE,    NULL, NULL);
        add_tile(ctx->tb_top, FW_CMD_CUT,          0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_CUT,     "Cut");
        add_tile(ctx->tb_top, FW_CMD_COPY,         0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_COPY,    "Copy");
        add_tile(ctx->tb_top, FW_CMD_PASTE,        0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_PASTE,   "Paste");
        add_tile(ctx->tb_top, FW_CMD_UNDO,         0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_UNDO,    "Undo");
        add_tile(ctx->tb_top, 0,       TBF_SEPARATOR, TBG_NONE,    NULL, NULL);
        add_tile(ctx->tb_top, FW_CMD_STYLE_BOLD,   TBF_TOGGLE, TBG_ARGB32, fw_get_toolbar_icon(FW_ICON_BOLD),   "Bold");
        add_tile(ctx->tb_top, FW_CMD_STYLE_ITALIC, TBF_TOGGLE, TBG_ARGB32, fw_get_toolbar_icon(FW_ICON_ITALIC), "Italic");
        add_tile(ctx->tb_top, FW_CMD_STYLE_UNDER,  TBF_TOGGLE, TBG_ARGB32, fw_get_toolbar_icon(FW_ICON_UNDER),  "Underline");
        add_tile(ctx->tb_top, 0,       TBF_SEPARATOR, TBG_NONE,    NULL, NULL);
        add_tile(ctx->tb_top, FW_CMD_FIND,         0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_SEARCH,  "Find / Replace");
        add_tile(ctx->tb_top, FW_CMD_SPELLER,      0, TBG_ARGB32,  fw_get_toolbar_icon(FW_ICON_SPELL), "Speller");
        add_tile(ctx->tb_top, FW_CMD_ZOOM_OUT,     0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_ZOOMOUT, "Zoom Out");
        add_tile(ctx->tb_top, FW_CMD_ZOOM_IN,      0, TBG_BUILTIN, (APTR)(uintptr_t)TBI_ZOOMIN,  "Zoom In");
        fw_tb_AttachWindow(ToolbarBase, ctx->window, ctx->tb_top, TB_DOCK_TOP);
        ctx->last_tb_action_vis = 1;
        if (app->prefs.tabbed_toolbars || !app->prefs.show_tb_action) {
            fw_tb_SetVisible(ToolbarBase, ctx->window, TB_DOCK_TOP, 0);
            ctx->last_tb_action_vis = 0;
        }
    }

    fw_tb_RefreshWindowChrome(ToolbarBase, ctx->window);
    if (fw_tb_GetStripRect(ToolbarBase, ctx->window, TB_DOCK_TOP, &box) && box.Width > 0) {
        app->native_toolbar_active = 1;
    } else {
        app->native_toolbar_active = 1;
    }
}

static void present_fb(FwApp *app, FwAmigaCtx *ctx)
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
        /* 4-bit/8-bit AGA/planar chunky presentation using basic Amiga pen quantization */
        size_t need = (size_t)cw * (size_t)ch;
        size_t i;
        if (!ctx->chunky_buf || ctx->chunky_cap < need) {
            free(ctx->chunky_buf);
            ctx->chunky_buf = (uint8_t *)malloc(need);
            ctx->chunky_cap = need;
        }
        if (ctx->chunky_buf) {
            for (i = 0; i < need; i++) {
                uint32_t px = app->fb[i];
                uint32_t r = (px >> 16) & 0xFFU;
                uint32_t g = (px >> 8) & 0xFFU;
                uint32_t b = px & 0xFFU;
                uint32_t lum = (r * 30 + g * 59 + b * 11) / 100;
                uint8_t pen = 0;
                if (b > r + 40 && b > g + 20) pen = 3;      /* Amiga blue */
                else if (r > g + 45 && r > b + 45) pen = 4; /* Red */
                else if (g > r + 35 && g > b + 35) pen = 5; /* Green */
                else if (lum > 220) pen = 2;                /* White */
                else if (lum > 140) pen = 0;                /* Light Grey */
                else if (lum > 70) pen = 6;                 /* Dark Grey */
                else pen = 1;                               /* Black */
                ctx->chunky_buf[i] = pen;
            }
            WriteChunkyPixels(ctx->window->RPort, dx, dy, dx + cw - 1, dy + ch - 1, ctx->chunky_buf, cw);
        }
    }
}

static int translate_rawkey(UWORD code)
{
    switch (code) {
        case 0x4F: return FW_KEY_LEFT;
        case 0x4E: return FW_KEY_RIGHT;
        case 0x4C: return FW_KEY_UP;
        case 0x4D: return FW_KEY_DOWN;
        case 0x41: return FW_KEY_BACKSPACE;
        case 0x46: return FW_KEY_DELETE;
        case 0x44: return FW_KEY_RETURN;
        case 0x42: return FW_KEY_TAB;
        case 0x45: return FW_KEY_ESC;
        case 0x50: return FW_KEY_F1;
        case 0x51: return FW_KEY_F2;
        case 0x52: return FW_KEY_F3;
        case 0x53: return FW_KEY_F4;
        case 0x54: return FW_KEY_F5;
        case 0x56: return FW_KEY_F7;
        default:   return FW_KEY_NONE;
    }
}

/* ==================== Native rexxsyslib.library ARexx Host ==================== */
static void uppercase_copy(char *dst, size_t cap, const char *src)
{
    size_t i = 0;
    if (!dst || cap == 0) return;
    while (src && src[i] && i + 1 < cap) {
        dst[i] = (char)toupper((unsigned char)src[i]);
        i++;
    }
    dst[i] = '\0';
}

static void setup_arexx_port(FwApp *app, FwAmigaCtx *ctx)
{
    char base[36];
    int has_dot = 0, i;
    struct MsgPort *port;

    ctx->rexx_port = NULL;
    ctx->pending_rexx_replies = 0;
    app->arexx_port_active = 0;
    app->arexx_rexxmast_avail = 0;

    if (!RexxSysBase) {
        RexxSysBase = (struct RxsLib *)OpenLibrary((CONST_STRPTR)RXSNAME, 36);
    }
    if (!RexxSysBase) return;

    if (app->opts.arexx_port_opt && app->opts.arexx_port_opt[0]) {
        uppercase_copy(base, sizeof(base), app->opts.arexx_port_opt);
    } else {
        fw_strlcpy(base, "AIWITER", sizeof(base));
    }
    has_dot = (strchr(base, '.') != NULL);

    port = CreateMsgPort();
    if (!port) return;

    Forbid();
    if (has_dot && !FindPort((CONST_STRPTR)base)) {
        fw_strlcpy(ctx->rexx_port_name, base, sizeof(ctx->rexx_port_name));
    } else {
        ctx->rexx_port_name[0] = '\0';
        for (i = 1; i <= 99; i++) {
            char cand[48];
            snprintf(cand, sizeof(cand), "%s.%d", base, i);
            if (!FindPort((CONST_STRPTR)cand)) {
                fw_strlcpy(ctx->rexx_port_name, cand, sizeof(ctx->rexx_port_name));
                break;
            }
        }
    }
    if (ctx->rexx_port_name[0]) {
        port->mp_Node.ln_Name = ctx->rexx_port_name;
        port->mp_Node.ln_Pri  = 0;
        AddPort(port);
        ctx->rexx_port = port;
        app->arexx_port_active = 1;
        fw_strlcpy(app->arexx_port_name, ctx->rexx_port_name, sizeof(app->arexx_port_name));
    }
    app->arexx_rexxmast_avail = (FindPort((CONST_STRPTR)"REXX") != NULL) ? 1 : 0;
    Permit();

    if (!ctx->rexx_port) {
        DeleteMsgPort(port);
    }
}

static void handle_arexx_port(FwApp *app, FwAmigaCtx *ctx)
{
    struct Message *msg;
    if (!ctx || !ctx->rexx_port) return;

    while ((msg = GetMsg(ctx->rexx_port)) != NULL) {
        struct RexxMsg *rmsg = (struct RexxMsg *)msg;
        if (msg->mn_Node.ln_Type == NT_REPLYMSG) {
            if (ctx->pending_rexx_replies > 0) ctx->pending_rexx_replies--;
            if (RexxSysBase && IsRexxMsg(rmsg)) {
                app->arexx_last_rc = (int)rmsg->rm_Result1;
                fw_ui_set_status(app, "ARexx script done (RC=%ld)", (long)rmsg->rm_Result1);
                if (ARG0(rmsg)) DeleteArgstring((UBYTE *)ARG0(rmsg));
                DeleteRexxMsg(rmsg);
            }
            continue;
        }
        if (RexxSysBase && IsRexxMsg(rmsg)) {
            int rc = 0;
            char reply[256] = "";
            if ((rmsg->rm_Action & RXCODEMASK) == RXCOMM && ARG0(rmsg)) {
                app->arexx_cur_msg = rmsg;
                rc = fw_arexx_exec(app, (const char *)ARG0(rmsg), reply, sizeof(reply));
                fw_arexx_log_add(app, (const char *)ARG0(rmsg), rc, reply);
                app->arexx_cur_msg = NULL;
            } else {
                rc = 10;
            }
            rmsg->rm_Result1 = (LONG)rc;
            rmsg->rm_Result2 = 0;
            /* CRITICAL: Only return argstring in rm_Result2 when rm_Result1 == 0! */
            if (rc == 0 && (rmsg->rm_Action & RXFF_RESULT) && reply[0]) {
                STRPTR arg = CreateArgstring((CONST_STRPTR)reply, (ULONG)strlen(reply));
                if (arg) rmsg->rm_Result2 = (LONG)arg;
            }
            ReplyMsg(msg);
            fw_ui_sync_chrome(app);
        } else {
            ReplyMsg(msg);
        }
    }
}

static void teardown_arexx_port(FwApp *app, FwAmigaCtx *ctx)
{
    struct Message *msg;
    if (!ctx) return;
    if (ctx->rexx_port) {
        ULONG rexx_sig = 1UL << ctx->rexx_port->mp_SigBit;
        while (ctx->pending_rexx_replies > 0) {
            ULONG got = Wait(rexx_sig | SIGBREAKF_CTRL_C);
            if (got & SIGBREAKF_CTRL_C) break;
            while ((msg = GetMsg(ctx->rexx_port)) != NULL) {
                struct RexxMsg *rmsg = (struct RexxMsg *)msg;
                if (msg->mn_Node.ln_Type == NT_REPLYMSG) {
                    if (ctx->pending_rexx_replies > 0) ctx->pending_rexx_replies--;
                    if (RexxSysBase && IsRexxMsg(rmsg)) {
                        if (ARG0(rmsg)) DeleteArgstring((UBYTE *)ARG0(rmsg));
                        DeleteRexxMsg(rmsg);
                    }
                } else {
                    if (RexxSysBase && IsRexxMsg(rmsg)) {
                        rmsg->rm_Result1 = 20;
                        rmsg->rm_Result2 = 0;
                    }
                    ReplyMsg(msg);
                }
            }
        }
        Forbid();
        RemPort(ctx->rexx_port);
        while ((msg = GetMsg(ctx->rexx_port)) != NULL) {
            if (msg->mn_Node.ln_Type == NT_REPLYMSG) {
                struct RexxMsg *rmsg = (struct RexxMsg *)msg;
                if (ctx->pending_rexx_replies > 0) ctx->pending_rexx_replies--;
                if (RexxSysBase && IsRexxMsg(rmsg)) {
                    if (ARG0(rmsg)) DeleteArgstring((UBYTE *)ARG0(rmsg));
                    DeleteRexxMsg(rmsg);
                }
            } else {
                struct RexxMsg *rmsg = (struct RexxMsg *)msg;
                if (RexxSysBase && IsRexxMsg(rmsg)) {
                    rmsg->rm_Result1 = 20;
                    rmsg->rm_Result2 = 0;
                }
                ReplyMsg(msg);
            }
        }
        Permit();
        DeleteMsgPort(ctx->rexx_port);
        ctx->rexx_port = NULL;
    }
    app->arexx_port_active = 0;
    app->arexx_cur_msg = NULL;
    if (ctx->pending_rexx_replies == 0 && RexxSysBase) {
        CloseLibrary((struct Library *)RexxSysBase);
        RexxSysBase = NULL;
    }
}

int fw_plat_run_gui(FwApp *app)
{
    FwAmigaCtx ctx;
    ULONG mode_id = (ULONG)INVALID_ID;
    int req_w = app->opts.req_width > 0 ? app->opts.req_width : 800;
    int req_h = app->opts.req_height > 0 ? app->opts.req_height : 600;
    int want_wb = (app->opts.display_mode == FW_DISP_WB || app->opts.display_mode == FW_DISP_AUTO);

    memset(&ctx, 0, sizeof(ctx));
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    GadToolsBase = OpenLibrary((CONST_STRPTR)"gadtools.library", 37);
    if (!GfxBase || !IntuitionBase || !GadToolsBase) {
        fprintf(stderr, "AiWriter requires AmigaOS 3.1+ graphics/intuition/gadtools libraries\n");
        goto cleanup;
    }
    CyberGfxBase = OpenLibrary((CONST_STRPTR)CYBERGFXNAME, 40);

    if (want_wb) {
        ctx.pub_screen = LockPubScreen(NULL);
        if (ctx.pub_screen) {
            ctx.screen = ctx.pub_screen;
            ctx.is_rtg = (CyberGfxBase != NULL);
            if (req_w > ctx.screen->Width) req_w = ctx.screen->Width;
            if (req_h > ctx.screen->Height - ctx.screen->BarHeight - 2)
                req_h = ctx.screen->Height - ctx.screen->BarHeight - 2;
        }
    }

    if (!ctx.screen && (app->opts.display_mode == FW_DISP_RTG || app->opts.display_mode == FW_DISP_CL) && CyberGfxBase) {
        struct TagItem tags[4];
        static const ULONG depths[] = { 32, 24, 16, 0 };
        int i;
        for (i = 0; depths[i]; i++) {
            tags[0].ti_Tag = CYBRBIDTG_NominalWidth;  tags[0].ti_Data = (ULONG)req_w;
            tags[1].ti_Tag = CYBRBIDTG_NominalHeight; tags[1].ti_Data = (ULONG)req_h;
            tags[2].ti_Tag = CYBRBIDTG_Depth;         tags[2].ti_Data = depths[i];
            tags[3].ti_Tag = TAG_DONE;                tags[3].ti_Data = 0;
            mode_id = fw_cgx_BestCModeIDTagList(CyberGfxBase, tags);
            if (mode_id != (ULONG)INVALID_ID) break;
        }
        if (mode_id != (ULONG)INVALID_ID) {
            ULONG aw = fw_cgx_GetCyberIDAttr(CyberGfxBase, CYBRIDATTR_WIDTH, mode_id);
            ULONG ah = fw_cgx_GetCyberIDAttr(CyberGfxBase, CYBRIDATTR_HEIGHT, mode_id);
            ULONG ad = fw_cgx_GetCyberIDAttr(CyberGfxBase, CYBRIDATTR_DEPTH, mode_id);
            ctx.screen = OpenScreenTags(NULL,
                SA_Width, aw, SA_Height, ah, SA_Depth, ad, SA_DisplayID, mode_id,
                SA_Title, (ULONG)"AiWriter 1.0 (Amiga 68060 RTG)",
                SA_ShowTitle, TRUE, SA_AutoScroll, TRUE, TAG_DONE);
            if (ctx.screen) { ctx.own_screen = 1; ctx.is_rtg = 1; req_w = (int)aw; req_h = (int)ah - ctx.screen->BarHeight - 2; }
        }
    }

    if (!ctx.screen) {
        static ULONG aga_pal[1 + 8 * 3 + 1] = {
            (8UL << 16) | 0UL,
            0xAEAEAEAE, 0xAEAEAEAE, 0xAEAEAEAE, /* 0: Grey chrome */
            0x10101010, 0x10101010, 0x10101010, /* 1: Black */
            0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, /* 2: White */
            0x55555555, 0x77777777, 0xAAAAAAAA, /* 3: Amiga blue */
            0xBBBBBBBB, 0x28282828, 0x28282828, /* 4: Red */
            0x20202020, 0x78787878, 0x38383838, /* 5: Green */
            0x78787878, 0x80808080, 0x8C8C8C8C, /* 6: Pasteboard grey */
            0xE8E8E8E8, 0xC4C4C4C4, 0x40404040, /* 7: Gold */
            0
        };
        int lace = (app->opts.display_mode != FW_DISP_CN);
        mode_id = lace ? HIRESLACE_KEY : HIRES_KEY;
        req_w = 640; req_h = lace ? 480 : 240;
        ctx.screen = OpenScreenTags(NULL,
            SA_Width, req_w, SA_Height, lace ? 512 : 256, SA_Depth, 3,
            SA_DisplayID, mode_id, SA_Title, (ULONG)"AiWriter 1.0 (Amiga 68060 AGA)",
            SA_ShowTitle, TRUE, TAG_DONE);
        if (ctx.screen) {
            ctx.own_screen = 1;
            ctx.is_rtg = 0;
            if (!lace && app->opts.init_dpi_x == 0 && app->opts.init_dpi_y == 0) {
                app->prefs.screen_dpi_x = 72;
                app->prefs.screen_dpi_y = 36;
            }
            LoadRGB32(&ctx.screen->ViewPort, aga_pal);
        }
    }

    if (!ctx.screen) goto cleanup;

    ctx.window = OpenWindowTags(NULL,
        WA_Left, 0,
        WA_Top, ctx.screen->BarHeight + 1,
        WA_Width, req_w,
        WA_Height, req_h,
        WA_MinWidth, 480,
        WA_MinHeight, 320,
        WA_MaxWidth, ctx.screen->Width,
        WA_MaxHeight, ctx.screen->Height,
        WA_CustomScreen, ctx.own_screen ? (ULONG)ctx.screen : 0,
        WA_PubScreen, ctx.own_screen ? 0 : (ULONG)ctx.screen,
        WA_Title, (ULONG)"Untitled - Main (Body)",
        WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_SizeGadget, TRUE,
        WA_Activate, TRUE, WA_NewLookMenus, TRUE, WA_ReportMouse, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_MENUPICK | IDCMP_GADGETUP |
                  IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_RAWKEY |
                  IDCMP_VANILLAKEY | IDCMP_NEWSIZE | IDCMP_REFRESHWINDOW,
        TAG_DONE);
    if (!ctx.window) goto cleanup;

    ctx.vi = GetVisualInfoA(ctx.screen, NULL);
    if (ctx.vi) {
        ctx.menu_strip = CreateMenusA(fw_newmenu, NULL);
        if (ctx.menu_strip && LayoutMenusA(ctx.menu_strip, ctx.vi, NULL)) {
            SetMenuStrip(ctx.window, ctx.menu_strip);
        }
    }

    app->plat_ctx = &ctx;
    app->on_chrome_sync = sync_chrome_cb;
    app->on_file_dialog = fw_plat_file_dialog;
    app->on_font_dialog = amiga_font_dialog_cb;
    if (ctx.screen && ctx.screen->RastPort.Font) {
        fw_fonts_register_wb_textfont(ctx.screen->RastPort.Font, NULL);
    } else if (GfxBase && GfxBase->DefaultFont) {
        fw_fonts_register_wb_textfont(GfxBase->DefaultFont, NULL);
    }

    setup_toolbar_library(app, &ctx);
    setup_arexx_port(app, &ctx);
    app->win_w = ctx.window->Width - ctx.window->BorderLeft - ctx.window->BorderRight;
    app->win_h = ctx.window->Height - ctx.window->BorderTop - ctx.window->BorderBottom;
    if (app->win_w < 320) app->win_w = 320;
    if (app->win_h < 200) app->win_h = 200;

    sync_chrome_cb(app);
    fw_render(app);
    present_fb(app, &ctx);

    while (app->running) {
        struct IntuiMessage *im;
        ULONG win_sig = 1UL << ctx.window->UserPort->mp_SigBit;
        ULONG rexx_sig = ctx.rexx_port ? (1UL << ctx.rexx_port->mp_SigBit) : 0UL;
        ULONG got = Wait(win_sig | rexx_sig | SIGBREAKF_CTRL_C);
        if (got & SIGBREAKF_CTRL_C) {
            app->running = 0;
        }
        while ((im = (struct IntuiMessage *)GetMsg(ctx.window->UserPort)) != NULL) {
            ULONG cls = im->Class;
            UWORD code = im->Code;
            UWORD qual = im->Qualifier;
            int mx = im->MouseX - ctx.window->BorderLeft;
            int my = im->MouseY - ctx.window->BorderTop;
            ReplyMsg((struct Message *)im);

            if (cls == IDCMP_CLOSEWINDOW) {
                app->running = 0;
            } else if (cls == IDCMP_NEWSIZE) {
                app->win_w = ctx.window->Width - ctx.window->BorderLeft - ctx.window->BorderRight;
                app->win_h = ctx.window->Height - ctx.window->BorderTop - ctx.window->BorderBottom;
                app->dirty_render = 1;
            } else if (cls == IDCMP_REFRESHWINDOW) {
                BeginRefresh(ctx.window); EndRefresh(ctx.window, TRUE);
                app->dirty_render = 1;
            } else if (cls == IDCMP_MENUPICK) {
                UWORD mn = code;
                while (mn != MENUNULL && ctx.menu_strip) {
                    struct MenuItem *mi = ItemAddress(ctx.menu_strip, mn);
                    if (!mi) break;
                    fw_exec_command(app, (int)(uintptr_t)GTMENUITEM_USERDATA(mi));
                    mn = mi->NextSelect;
                }
            } else if (cls == IDCMP_GADGETUP) {
                if (code >= 100 && code < 960) fw_exec_command(app, (int)code);
            } else if (cls == IDCMP_MOUSEBUTTONS) {
                int shift = (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
                if (code == SELECTDOWN) fw_ui_mouse_down(app, mx, my, 0, shift, 0);
                else if (code == SELECTUP) fw_ui_mouse_up(app, mx, my);
            } else if (cls == IDCMP_MOUSEMOVE) {
                fw_ui_mouse_move(app, mx, my);
            } else if (cls == IDCMP_RAWKEY) {
                int sk = translate_rawkey(code);
                if (sk != FW_KEY_NONE) {
                    fw_ui_key_down(app, 0, sk,
                        (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0,
                        (qual & IEQUALIFIER_CONTROL) != 0,
                        (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) != 0,
                        (qual & IEQUALIFIER_RCOMMAND) != 0);
                }
            } else if (cls == IDCMP_VANILLAKEY) {
                if (code >= 32 && code < 127) {
                    fw_ui_key_down(app, (int)code, FW_KEY_NONE, 0, 0, 0,
                        (qual & IEQUALIFIER_RCOMMAND) != 0);
                }
            }
        }
        if (ctx.rexx_port && (got & rexx_sig)) {
            handle_arexx_port(app, &ctx);
        }
        if (!app->arexx_gui_locked && app->dirty_render && app->running) {
            fw_render(app);
            present_fb(app, &ctx);
        }
    }

cleanup:
    teardown_arexx_port(app, &ctx);
    if (ctx.window && ToolbarBase) {
        if (ctx.tb_top) { fw_tb_DetachWindow(ToolbarBase, ctx.window, TB_DOCK_TOP); fw_tb_Dispose(ToolbarBase, ctx.tb_top); }
        fw_tb_SetWindowMenu(ToolbarBase, ctx.window, NULL, FALSE);
    }
    if (ctx.window) {
        if (ctx.menu_strip) ClearMenuStrip(ctx.window);
        CloseWindow(ctx.window);
    }
    if (ctx.menu_strip) FreeMenus(ctx.menu_strip);
    if (ctx.vi) FreeVisualInfo(ctx.vi);
    if (ctx.pub_screen) UnlockPubScreen(NULL, ctx.pub_screen);
    else if (ctx.own_screen && ctx.screen) CloseScreen(ctx.screen);
    free(ctx.chunky_buf);
    if (AslBase) { CloseLibrary(AslBase); AslBase = NULL; }
    if (ToolbarBase) { CloseLibrary(ToolbarBase); ToolbarBase = NULL; }
    if (CyberGfxBase) { CloseLibrary(CyberGfxBase); CyberGfxBase = NULL; }
    if (GadToolsBase) { CloseLibrary(GadToolsBase); GadToolsBase = NULL; }
    if (IntuitionBase) { CloseLibrary((struct Library *)IntuitionBase); IntuitionBase = NULL; }
    if (GfxBase) { CloseLibrary((struct Library *)GfxBase); GfxBase = NULL; }
    s_amiga_own_gfx = 0;
    return 0;
}

/* ==================== Native iffparse.library Clipboard ==================== */
typedef struct AmigaClipSlot {
    uint8_t *data;
    size_t   len;
} AmigaClipSlot;

static AmigaClipSlot g_amiga_clip_fb[10];

static int ensure_iffparse(void)
{
    if (!IFFParseBase) IFFParseBase = OpenLibrary((CONST_STRPTR)"iffparse.library", 37);
    return IFFParseBase != NULL;
}

static int ensure_datatypes(void)
{
    if (!DataTypesBase) DataTypesBase = OpenLibrary((CONST_STRPTR)"datatypes.library", 39);
    return DataTypesBase != NULL;
}

static void clip_fb_write(int unit, const uint8_t *data, size_t len)
{
    if (unit < 0 || unit > 9) unit = 0;
    free(g_amiga_clip_fb[unit].data);
    g_amiga_clip_fb[unit].data = NULL;
    g_amiga_clip_fb[unit].len = 0;
    if (data && len > 0) {
        g_amiga_clip_fb[unit].data = (uint8_t *)malloc(len);
        if (g_amiga_clip_fb[unit].data) {
            memcpy(g_amiga_clip_fb[unit].data, data, len);
            g_amiga_clip_fb[unit].len = len;
        }
    }
}

static int clip_fb_read(int unit, uint8_t **out_iff, size_t *out_len)
{
    if (unit < 0 || unit > 9) unit = 0;
    if (g_amiga_clip_fb[unit].data && g_amiga_clip_fb[unit].len > 0) {
        uint8_t *cp = (uint8_t *)malloc(g_amiga_clip_fb[unit].len);
        if (!cp) return 0;
        memcpy(cp, g_amiga_clip_fb[unit].data, g_amiga_clip_fb[unit].len);
        *out_iff = cp;
        *out_len = g_amiga_clip_fb[unit].len;
        return 1;
    }
    return 0;
}

int fw_plat_clip_write(int unit, const uint8_t *iff_data, size_t iff_len)
{
    struct IFFHandle *iff;
    struct ClipboardHandle *cbh;
    int ok = 0;
    if (unit < 0 || unit > 9) unit = 0;
    if (!iff_data || iff_len < 12 || memcmp(iff_data, "FORM", 4) != 0) return 0;

    if (ensure_iffparse()) {
        iff = AllocIFF();
        if (iff) {
            cbh = OpenClipboard((LONG)unit);
            if (cbh) {
                iff->iff_Stream = (ULONG)cbh;
                InitIFFasClip(iff);
                if (OpenIFF(iff, IFFF_WRITE) == 0) {
                    LONG ftype = (LONG)fw_read_be32(iff_data + 8);
                    size_t pos = 12;
                    if (PushChunk(iff, ftype, ID_FORM, IFFSIZE_UNKNOWN) == 0) {
                        ok = 1;
                        while (pos + 8 <= iff_len) {
                            LONG cid = (LONG)fw_read_be32(iff_data + pos);
                            uint32_t clen = fw_read_be32(iff_data + pos + 4);
                            if (pos + 8 + clen > iff_len) break;
                            if (PushChunk(iff, 0, cid, (LONG)clen) == 0) {
                                if (clen > 0) WriteChunkBytes(iff, (APTR)(iff_data + pos + 8), (LONG)clen);
                                PopChunk(iff);
                            } else {
                                ok = 0;
                                break;
                            }
                            pos += 8 + clen + (clen & 1U);
                        }
                        if (PopChunk(iff) != 0) ok = 0;
                    }
                    CloseIFF(iff);
                }
                CloseClipboard(cbh);
            }
            FreeIFF(iff);
        }
    }
    /* Always mirror to fallback buffer if clipboard.device is unavailable (e.g. vamos) */
    if (!ok) {
        clip_fb_write(unit, iff_data, iff_len);
        ok = 1;
    } else {
        clip_fb_write(unit, NULL, 0);
    }
    return ok;
}

int fw_plat_clip_read(int unit, uint8_t **out_iff, size_t *out_len)
{
    struct IFFHandle *iff;
    struct ClipboardHandle *cbh;
    uint8_t *buf = NULL;
    size_t len = 0, cap = 0;
    int got_form = 0;
    if (!out_iff || !out_len) return 0;
    *out_iff = NULL;
    *out_len = 0;
    if (unit < 0 || unit > 9) unit = 0;

    if (ensure_iffparse()) {
        iff = AllocIFF();
        if (iff) {
            cbh = OpenClipboard((LONG)unit);
            if (cbh) {
                iff->iff_Stream = (ULONG)cbh;
                InitIFFasClip(iff);
                if (OpenIFF(iff, IFFF_READ) == 0) {
                    LONG err;
                    int form_depth = 0;
                    int cur_depth = 0;
                    for (;;) {
                        struct ContextNode *cn;
                        err = ParseIFF(iff, IFFPARSE_RAWSTEP);
                        if (err == IFFERR_EOC) {
                            if (cur_depth > 0) cur_depth--;
                            if (got_form && cur_depth < form_depth) break;
                            continue;
                        }
                        if (err != 0) break;
                        cn = CurrentChunk(iff);
                        if (!cn) continue;
                        cur_depth++;
                        if (cn->cn_ID == ID_CAT || cn->cn_ID == ID_LIST) {
                            /* Enter CAT/LIST container to inspect nested FORMs */
                            continue;
                        }
                        if (cn->cn_ID == ID_FORM && !got_form) {
                            LONG t = cn->cn_Type;
                            int is_pref = (t == (LONG)0x46545854U /* FTXT */ ||
                                           t == (LONG)0x494C424DU /* ILBM */ ||
                                           t == (LONG)0x50424D20U /* PBM  */ ||
                                           t == (LONG)0x41574752U /* AWGR */);
                            if (is_pref || !buf) {
                                free(buf);
                                cap = 4096;
                                buf = (uint8_t *)malloc(cap);
                                if (!buf) break;
                                memcpy(buf, "FORM", 4);
                                fw_write_be32(buf + 4, 4);
                                fw_write_be32(buf + 8, (uint32_t)t);
                                len = 12;
                                got_form = is_pref ? 1 : 0;
                                form_depth = cur_depth;
                            }
                        } else if (got_form && cur_depth == form_depth + 1 &&
                                   cn->cn_ID != ID_FORM && cn->cn_Size >= 0) {
                            size_t csz = (size_t)cn->cn_Size;
                            size_t pad = csz & 1U;
                            if (len + 8 + csz + pad > 8U * 1024U * 1024U) break;
                            if (len + 8 + csz + pad > cap) {
                                size_t nc = cap ? cap * 2 : 4096;
                                uint8_t *nb;
                                while (nc < len + 8 + csz + pad) nc *= 2;
                                nb = (uint8_t *)realloc(buf, nc);
                                if (!nb) break;
                                buf = nb; cap = nc;
                            }
                            fw_write_be32(buf + len, (uint32_t)cn->cn_ID);
                            fw_write_be32(buf + len + 4, (uint32_t)csz);
                            len += 8;
                            if (csz > 0) {
                                LONG rd = ReadChunkBytes(iff, buf + len, (LONG)csz);
                                if (rd > 0) len += (size_t)rd;
                            }
                            if (pad) buf[len++] = 0;
                        }
                    }
                    CloseIFF(iff);
                }
                CloseClipboard(cbh);
            }
            FreeIFF(iff);
        }
    }
    if (got_form && buf && len >= 12) {
        fw_write_be32(buf + 4, (uint32_t)(len - 8));
        *out_iff = buf;
        *out_len = len;
        return 1;
    }
    free(buf);
    return clip_fb_read(unit, out_iff, out_len);
}

int fw_plat_clip_inspect(int unit, char *form_id_out, size_t *size_out)
{
    uint8_t *iff = NULL;
    size_t len = 0;
    if (form_id_out) form_id_out[0] = '\0';
    if (size_out) *size_out = 0;
    if (!fw_plat_clip_read(unit, &iff, &len) || !iff || len < 12 || memcmp(iff, "FORM", 4) != 0) {
        free(iff);
        return 0;
    }
    if (form_id_out) {
        form_id_out[0] = (char)iff[8];
        form_id_out[1] = (char)iff[9];
        form_id_out[2] = (char)iff[10];
        form_id_out[3] = (char)iff[11];
        form_id_out[4] = '\0';
    }
    if (size_out) *size_out = len;
    free(iff);
    return 1;
}

void fw_plat_clip_clear(int unit)
{
    static const uint8_t empty_ftxt[12] = { 'F','O','R','M', 0,0,0,4, 'F','T','X','T' };
    if (unit < 0 || unit > 9) unit = 0;
    clip_fb_write(unit, NULL, 0);
    if (ensure_iffparse()) {
        fw_plat_clip_write(unit, empty_ftxt, sizeof(empty_ftxt));
        clip_fb_write(unit, NULL, 0);
    }
}

/* ==================== Native datatypes.library Importers ==================== */
int fw_plat_dt_probe(const char *path, char *group_out, size_t gcap, char *name_out, size_t ncap)
{
    BPTR lock;
    struct DataType *dt;
    if (group_out && gcap) group_out[0] = '\0';
    if (name_out && ncap) name_out[0] = '\0';
    if (!path || !*path || !DOSBase || !ensure_datatypes()) return 0;
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (!lock) return 0;
    dt = ObtainDataTypeA(DTST_FILE, (APTR)lock, NULL);
    if (dt && dt->dtn_Header) {
        ULONG gid = dt->dtn_Header->dth_GroupID;
        if (group_out && gcap >= 5) {
            group_out[0] = (char)((gid >> 24) & 0xFFU);
            group_out[1] = (char)((gid >> 16) & 0xFFU);
            group_out[2] = (char)((gid >> 8)  & 0xFFU);
            group_out[3] = (char)(gid         & 0xFFU);
            group_out[4] = '\0';
        }
        if (name_out && ncap && dt->dtn_Header->dth_Name) {
            fw_strlcpy(name_out, (const char *)dt->dtn_Header->dth_Name, ncap);
        }
        ReleaseDataType(dt);
        UnLock(lock);
        return 1;
    }
    if (dt) ReleaseDataType(dt);
    UnLock(lock);
    return 0;
}

static int extract_dt_picture(Object *obj, uint32_t **out_argb, int *out_w, int *out_h)
{
    struct BitMapHeader *bmhd = NULL;
    struct BitMap *bm = NULL;
    struct ColorRegister *cregs = NULL;
    ULONG num_colors = 0;
    int w, h, ok = 0;
    uint32_t *argb;

    if (!obj) return 0;
    DoDTMethod(obj, NULL, NULL, DTM_PROCLAYOUT, NULL, 1);
    GetDTAttrs(obj,
        PDTA_BitMapHeader, (ULONG)&bmhd,
        PDTA_BitMap, (ULONG)&bm,
        PDTA_ColorRegisters, (ULONG)&cregs,
        PDTA_NumColors, (ULONG)&num_colors,
        TAG_DONE);
    if (!bmhd || bmhd->bmh_Width == 0 || bmhd->bmh_Height == 0 ||
        bmhd->bmh_Width > 4096 || bmhd->bmh_Height > 4096) {
        return 0;
    }
    w = (int)bmhd->bmh_Width;
    h = (int)bmhd->bmh_Height;
    argb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!argb) return 0;

    /* Try V43 direct ARGB read first */
    {
        struct pdtBlitPixelArray pa;
        memset(&pa, 0, sizeof(pa));
        pa.MethodID = PDTM_READPIXELARRAY;
        pa.pbpa_PixelData = argb;
        pa.pbpa_PixelFormat = PBPAFMT_ARGB;
        pa.pbpa_PixelArrayMod = (ULONG)w * 4U;
        pa.pbpa_Left = 0;
        pa.pbpa_Top = 0;
        pa.pbpa_Width = (ULONG)w;
        pa.pbpa_Height = (ULONG)h;
        if (DoDTMethodA(obj, NULL, NULL, (Msg)&pa) != 0) {
            size_t pi, pcnt = (size_t)w * (size_t)h;
            for (pi = 0; pi < pcnt; pi++) argb[pi] |= 0xFF000000U;
            ok = 1;
        }
    }

    /* Fallback to V42 BitMap + ColorRegisters */
    if (!ok && bm) {
        if (!GfxBase) {
            GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
            if (GfxBase) s_amiga_own_gfx = 1;
        }
        if (GfxBase) {
            struct RastPort rp;
            int y, x;
            InitRastPort(&rp);
            rp.BitMap = bm;
            for (y = 0; y < h; y++) {
                for (x = 0; x < w; x++) {
                    ULONG pen = ReadPixel(&rp, (LONG)x, (LONG)y);
                    uint32_t r = pen, g = pen, b = pen;
                    if (cregs && pen < num_colors) {
                        r = cregs[pen].red;
                        g = cregs[pen].green;
                        b = cregs[pen].blue;
                    }
                    argb[(size_t)y * (size_t)w + (size_t)x] = 0xFF000000U | (r << 16) | (g << 8) | b;
                }
            }
            ok = 1;
        }
    }

    if (ok) {
        *out_argb = argb;
        *out_w = w;
        *out_h = h;
        return 1;
    }
    free(argb);
    return 0;
}

int fw_plat_dt_load_picture(const char *path, uint32_t **out_argb, int *out_w, int *out_h)
{
    Object *obj;
    int ok;
    if (!path || !*path || !out_argb || !out_w || !out_h || !ensure_datatypes()) return 0;
    *out_argb = NULL; *out_w = 0; *out_h = 0;
    obj = NewDTObject((CONST_STRPTR)path,
        DTA_SourceType, DTST_FILE,
        DTA_GroupID, GID_PICTURE,
        PDTA_Remap, FALSE,
        PDTA_DestMode, PMODE_V43,
        TAG_DONE);
    if (!obj) return 0;
    ok = extract_dt_picture(obj, out_argb, out_w, out_h);
    DisposeDTObject(obj);
    return ok;
}

int fw_plat_dt_load_text(const char *path, char **out_text, size_t *out_len)
{
    Object *obj;
    STRPTR tbuf = NULL;
    ULONG tlen = 0;
    int ok = 0;
    if (!path || !*path || !out_text || !out_len || !ensure_datatypes()) return 0;
    *out_text = NULL; *out_len = 0;
    obj = NewDTObject((CONST_STRPTR)path,
        DTA_SourceType, DTST_FILE,
        DTA_GroupID, GID_TEXT,
        TAG_DONE);
    if (!obj) return 0;
    GetDTAttrs(obj,
        TDTA_Buffer, (ULONG)&tbuf,
        TDTA_BufferLen, (ULONG)&tlen,
        TAG_DONE);
    if (tbuf && tlen > 0 && tlen <= 8U * 1024U * 1024U) {
        char *cp = (char *)malloc((size_t)tlen + 1);
        if (cp) {
            memcpy(cp, tbuf, (size_t)tlen);
            cp[tlen] = '\0';
            *out_text = cp;
            *out_len = (size_t)tlen;
            ok = 1;
        }
    }
    DisposeDTObject(obj);
    return ok;
}

int fw_plat_dt_clip_picture(int unit, uint32_t **out_argb, int *out_w, int *out_h)
{
    Object *obj;
    int ok;
    if (!out_argb || !out_w || !out_h || !ensure_datatypes()) return 0;
    *out_argb = NULL; *out_w = 0; *out_h = 0;
    obj = NewDTObject((CONST_STRPTR)(uintptr_t)(unit >= 0 && unit <= 9 ? unit : 0),
        DTA_SourceType, DTST_CLIPBOARD,
        DTA_GroupID, GID_PICTURE,
        PDTA_Remap, FALSE,
        PDTA_DestMode, PMODE_V43,
        TAG_DONE);
    if (!obj) return 0;
    ok = extract_dt_picture(obj, out_argb, out_w, out_h);
    DisposeDTObject(obj);
    return ok;
}

int fw_plat_arexx_set_var(FwApp *app, const char *name, const char *val)
{
    char uname[96];
    struct RexxMsg *rmsg;
    if (!app || !name || !name[0] || !val || !app->arexx_cur_msg || !RexxSysBase) return 0;
    rmsg = (struct RexxMsg *)app->arexx_cur_msg;
    if (!IsRexxMsg(rmsg)) return 0;
    uppercase_copy(uname, sizeof(uname), name);
    return (SetRexxVar(rmsg, (CONST_STRPTR)uname, (CONST_STRPTR)val, (LONG)strlen(val)) == 0) ? 1 : 0;
}

int fw_plat_arexx_get_var(FwApp *app, const char *name, char *out, size_t cap)
{
    char uname[96];
    STRPTR res = NULL;
    struct RexxMsg *rmsg;
    if (out && cap) out[0] = '\0';
    if (!app || !name || !name[0] || !out || cap == 0 || !app->arexx_cur_msg || !RexxSysBase) return 0;
    rmsg = (struct RexxMsg *)app->arexx_cur_msg;
    if (!IsRexxMsg(rmsg)) return 0;
    uppercase_copy(uname, sizeof(uname), name);
    if (GetRexxVar((CONST struct RexxMsg *)rmsg, (CONST_STRPTR)uname, &res) == 0 && res) {
        fw_strlcpy(out, (const char *)res, cap);
        return 1;
    }
    return 0;
}

int fw_plat_arexx_launch(FwApp *app, const char *script_or_cmd, int is_string)
{
    FwAmigaCtx *ctx;
    struct MsgPort *rexx_port;
    struct RexxMsg *rmsg;
    STRPTR arg;
    if (!app || !script_or_cmd || !script_or_cmd[0] || !RexxSysBase) return 0;
    ctx = (FwAmigaCtx *)app->plat_ctx;
    if (!ctx || !ctx->rexx_port) return 0;

    Forbid();
    rexx_port = FindPort((CONST_STRPTR)"REXX");
    if (!rexx_port) {
        app->arexx_rexxmast_avail = 0;
        Permit();
        return 0;
    }
    app->arexx_rexxmast_avail = 1;
    rmsg = CreateRexxMsg(ctx->rexx_port, (CONST_STRPTR)"rexx", (CONST_STRPTR)ctx->rexx_port_name);
    if (!rmsg) {
        Permit();
        return 0;
    }
    arg = CreateArgstring((CONST_STRPTR)script_or_cmd, (ULONG)strlen(script_or_cmd));
    if (!arg) {
        DeleteRexxMsg(rmsg);
        Permit();
        return 0;
    }
    ARG0(rmsg) = arg;
    rmsg->rm_Action = RXCOMM | (is_string ? RXFF_STRING : 0);
    PutMsg(rexx_port, (struct Message *)rmsg);
    ctx->pending_rexx_replies++;
    Permit();
    return 1;
}

void fw_plat_arexx_window_op(FwApp *app, int op)
{
    FwAmigaCtx *ctx = app ? (FwAmigaCtx *)app->plat_ctx : NULL;
    if (!ctx || !IntuitionBase) return;
    switch (op) {
        case 1: if (ctx->screen) ScreenToFront(ctx->screen); break;
        case 2: if (ctx->screen) ScreenToBack(ctx->screen); break;
        case 3: if (ctx->window) WindowToFront(ctx->window); break;
        case 4: if (ctx->window) WindowToBack(ctx->window); break;
        case 5: DisplayBeep(ctx->screen); break;
        default: break;
    }
}

void fw_plat_shutdown(void)
{
    int i;
    for (i = 0; i < 10; i++) {
        free(g_amiga_clip_fb[i].data);
        g_amiga_clip_fb[i].data = NULL;
        g_amiga_clip_fb[i].len = 0;
    }
    if (DataTypesBase) { CloseLibrary(DataTypesBase); DataTypesBase = NULL; }
    if (IFFParseBase) { CloseLibrary(IFFParseBase); IFFParseBase = NULL; }
    if (s_amiga_own_gfx && GfxBase) { CloseLibrary((struct Library *)GfxBase); GfxBase = NULL; s_amiga_own_gfx = 0; }
}

#endif /* __AMIGA__ */
