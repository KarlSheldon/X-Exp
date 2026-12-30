#ifndef LIBRARIES_DISKFONT_H
#define LIBRARIES_DISKFONT_H
#include <stddef.h>
#include "exec/types.h"
#include "graphics/text.h"

#define FCH_ID  0x0F00U
#define TFCH_ID 0x0F02U
#define OFCH_ID 0x0F03U
#define DFH_ID  0x0F80U
#define OTAG_ID 0x80001001U

#define OT_Indirect        0x00010000U
#define OT_Level           (TAG_USER + 0x01U)
#define OT_DeviceDPI       (TAG_USER + 0x01U)
#define OT_DotSize         (TAG_USER + 0x02U)
#define OT_PointHeight     (TAG_USER + 0x08U)
#define OT_SetFactor       (TAG_USER + 0x09U)
#define OT_ShearSin        (TAG_USER + 0x0AU)
#define OT_ShearCos        (TAG_USER + 0x0BU)
#define OT_RotateSin       (TAG_USER + 0x0CU)
#define OT_RotateCos       (TAG_USER + 0x0DU)
#define OT_EmboldenX       (TAG_USER + 0x0EU)
#define OT_EmboldenY       (TAG_USER + 0x0FU)
#define OT_GlyphCode       (TAG_USER + 0x11U)
#define OT_GlyphCode2      (TAG_USER + 0x12U)
#define OT_GlyphWidth      (TAG_USER + 0x14U)
#define OT_OTagPath        (TAG_USER + 0x15U)
#define OT_OTagList        (TAG_USER + 0x16U)
#define OT_GlyphMap        (TAG_USER + 0x20U)
#define OT_GlyphMap8Bit    (TAG_USER + 0x21U)
#define OT_TextKernPair    (TAG_USER + 0x22U)
#define OT_DesignKernPair  (TAG_USER + 0x23U)
#define OT_UnderLined      (TAG_USER + 0x24U)
#define OT_FileIdent       (TAG_USER + 0x0100U)
#define OT_Engine          (TAG_USER + 0x0101U)
#define OT_Family          (TAG_USER + 0x0102U)
#define OT_SymbolSet       (TAG_USER + 0x0103U)
#define OT_StemWeight      (TAG_USER + 0x0105U)
#define OT_SlantStyle      (TAG_USER + 0x0106U)
#define OT_IsFixed         (TAG_USER + 0x0107U)
#define OT_InhibitAlgoStyle (TAG_USER + 0x0110U)
#define OT_YSizeFactor     (TAG_USER + 0x0111U)
#define OT_SpaceWidth      (TAG_USER + 0x0112U)
#define OT_AvailSizes      (TAG_USER + 0x0120U)

#define DFCTRL_BASE        (TAG_USER + 0x0B000000U)
#define DFCTRL_XDPI        (DFCTRL_BASE + 1U)
#define DFCTRL_YDPI        (DFCTRL_BASE + 2U)
#define DFCTRL_XDOTP       (DFCTRL_BASE + 3U)
#define DFCTRL_YDOTP       (DFCTRL_BASE + 4U)
#define DFCTRL_SORTMODE    (DFCTRL_BASE + 5U)
#define DFCTRL_CACHE       (DFCTRL_BASE + 6U)
#define DFCTRL_CHARSET     (DFCTRL_BASE + 7U)

#define DFCS_NUMBER        1U
#define DFCS_NAME          2U
#define DFCS_MIMENAME      3U
#define DFCS_MAPTABLE      4U

#define OFF_OPEN           0x0001U

#define AFF_MEMORY   0x0001U
#define AFF_DISK     0x0002U
#define AFF_SCALED   0x0004U
#define AFF_BITMAP   0x0008U
#define AFF_OTAG     0x0010U
#define AFF_CHARSET  0x0020U
#define AFF_TYPE     0x0040U
#define AFF_TAGGED   0x10000UL

struct FontContents {
    char  fc_FileName[256];
    UWORD fc_YSize;
    UBYTE fc_Style;
    UBYTE fc_Flags;
};

struct FontContentsHeader {
    UWORD fch_FileID;
    UWORD fch_NumEntries;
};

struct AvailFonts {
    UWORD af_Type;
    struct TextAttr af_Attr;
};

struct TAvailFonts {
    UWORD taf_Type;
    struct TTextAttr taf_Attr;
};

struct AvailFontsHeader {
    UWORD afh_NumEntries;
    struct AvailFonts afh_Entries[1];
};

struct TAvailFontsHeader {
    UWORD tafh_NumEntries;
    struct TAvailFonts tafh_Entries[1];
};

#ifdef __m68k__
_Static_assert(sizeof(struct TextAttr) == 8, "TextAttr must be 8 bytes on m68k");
_Static_assert(sizeof(struct TTextAttr) == 12, "TTextAttr must be 12 bytes on m68k");
_Static_assert(sizeof(struct AvailFonts) == 10, "AvailFonts must be 10 bytes on m68k");
_Static_assert(sizeof(struct TAvailFonts) == 14, "TAvailFonts must be 14 bytes on m68k");
_Static_assert(offsetof(struct AvailFontsHeader, afh_Entries) == 2, "AvailFontsHeader entries offset must be 2 on m68k");
_Static_assert(offsetof(struct TAvailFontsHeader, tafh_Entries) == 2, "TAvailFontsHeader entries offset must be 2 on m68k");
#endif

struct GlyphMap {
    UWORD  glm_BMModulo;
    UWORD  glm_BMRows;
    UWORD  glm_BlackLeft;
    UWORD  glm_BlackTop;
    UWORD  glm_BlackWidth;
    UWORD  glm_BlackHeight;
    LONG   glm_XOrigin;
    LONG   glm_YOrigin;
    WORD   glm_X0, glm_Y0;
    WORD   glm_X1, glm_Y1;
    LONG   glm_Width;
    UBYTE *glm_BitMap; /* 1-bit MSB (OT_GlyphMap) or 8-bit AA (OT_GlyphMap8Bit) */
};

struct GlyphEngine {
    struct Library *gle_Library;
    char  gle_Name[32];
    APTR  gle_Internal;
};

struct OutlineFont {
    struct GlyphEngine *olf_EEngine;
    struct TagItem     *olf_OTagList;
    char                olf_Name[64];
    char                olf_OTagPath[192];
    char                olf_FilePath[192];
    struct TextFont    *olf_Font;
};

typedef struct df_fix_stats {
    int bitmap_fonts;
    int otags_total;
    int otags_created;
    int total_fonts;
} df_fix_stats_t;

/* diskfont.library v47 API */
void diskfont_set_search_dir(const char *dir);
struct TextFont *OpenDiskFont(const struct TextAttr *ta);
struct TextFont *OpenDiskFontPath(const char *fullpath, UWORD ysize, UBYTE style);
LONG AvailFonts(APTR buffer, LONG bufBytes, ULONG flags);
struct FontContentsHeader *NewFontContents(APTR fontsLock, const char *fontName);
void DisposeFontContents(struct FontContentsHeader *fch);
BOOL WriteFontContents(APTR fontsLock, const char *fontName, const struct FontContentsHeader *fch);
struct TextFont *NewScaledDiskFont(struct TextFont *sourceFont, struct TextAttr *destTextAttr);
LONG GetDiskFontCtrl(LONG tagid);
void SetDiskFontCtrlA(const struct TagItem *taglist);
LONG EOpenEngine(struct GlyphEngine *ee);
void ECloseEngine(struct GlyphEngine *ee);
ULONG ESetInfoA(struct GlyphEngine *ee, const struct TagItem *taglist);
ULONG EObtainInfoA(struct GlyphEngine *ee, struct TagItem *taglist);
void EReleaseInfoA(struct GlyphEngine *ee, const struct TagItem *taglist);
struct OutlineFont *OpenOutlineFont(const char *name, struct List *list, ULONG flags);
void CloseOutlineFont(struct OutlineFont *olf, struct List *list);
IPTR ObtainCharsetInfo(ULONG knownTag, IPTR knownValue, ULONG wantedTag);
void diskfont_fix_fonts(const char *fonts_dir);
int  diskfont_fix_fonts_stats(const char *fonts_dir, df_fix_stats_t *out_stats);
int  font_resident_list_count(void);
struct TextFont *font_resident_list_get(int idx);

/* bullet.library (Compugraphic Intellifont & outline engine) API */
struct GlyphEngine *OpenEngine(void);
void CloseEngine(struct GlyphEngine *ge);
ULONG SetInfoA(struct GlyphEngine *ge, const struct TagItem *tagList);
ULONG ObtainInfoA(struct GlyphEngine *ge, struct TagItem *tagList);
void ReleaseInfoA(struct GlyphEngine *ge, const struct TagItem *tagList);

/* Internal font engine entry points (used by OpenDiskFont & unit tests) */
struct TextFont *font_builtin_topaz(UWORD ysize);
struct TextFont *font_load_amiga_bitmap(const char *path, const char *name, UWORD req_ysize, UBYTE style);
struct TextFont *font_open_bdf_psf(const char *path, UWORD req_ysize, UBYTE style);
struct TextFont *font_open_intellifont(const char *otag_path, const char *type_path, UWORD px_size, UBYTE style);
struct TextFont *font_open_truetype(const char *ttf_path, UWORD px_size, UBYTE style);
struct TextFont *font_open_opentype(const char *otf_path, UWORD px_size, UBYTE style);
struct TextFont *font_open_sfnt_buf(UBYTE *buf, ULONG len, const char *name, UWORD px_size, UBYTE style, ULONG face_idx);
void font_clear_cache_all(void);

#endif
