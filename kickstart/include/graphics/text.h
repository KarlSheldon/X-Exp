#ifndef GRAPHICS_TEXT_H
#define GRAPHICS_TEXT_H
#include "exec/types.h"
#include "graphics/gfx.h"

#define FS_NORMAL       0x00U
#define FSF_UNDERLINED  0x01U
#define FSF_BOLD        0x02U
#define FSF_ITALIC      0x04U
#define FSF_EXTENDED    0x08U
#define FSF_COLORFONT   0x40U
#define FSF_TAGGED      0x80U

#define FPF_ROMFONT     0x01U
#define FPF_DISKFONT    0x02U
#define FPF_REVPATH     0x04U
#define FPF_TALLDOT     0x08U
#define FPF_WIDEDOT     0x10U
#define FPF_PROPORTIONAL 0x20U
#define FPF_DESIGNED    0x40U
#define FPF_REMOVED     0x80U

#define CT_COLORFONT    0x0001U

/* Clean-room font engine kinds */
#define FONTKIND_BITMAP      0
#define FONTKIND_INTELLIFONT 1
#define FONTKIND_TRUETYPE    2
#define FONTKIND_OPENTYPE    3
#define FONTKIND_BDF_PSF     4

struct TextAttr {
    STRPTR ta_Name;
    UWORD  ta_YSize;
    UBYTE  ta_Style;
    UBYTE  ta_Flags;
};

struct TTextAttr {
    STRPTR tta_Name;
    UWORD  tta_YSize;
    UBYTE  tta_Style;
    UBYTE  tta_Flags;
    struct TagItem *tta_Tags;
};

struct TextExtent {
    UWORD te_Width;
    UWORD te_Height;
    struct Rectangle te_Extent;
};

/* Cached anti-aliased glyph bitmap returned by all font engines */
typedef struct wb_glyph {
    ULONG codepoint;
    UWORD px_size;
    UBYTE style;
    UBYTE valid;
    WORD  left;       /* x bearing relative to pen */
    WORD  top;        /* pixels above baseline */
    UWORD width;
    UWORD height;
    WORD  advance_x;  /* integer pixel advance */
    UBYTE *alpha;     /* width * height, 0..255 coverage */
    ULONG stamp;      /* LRU stamp */
} wb_glyph_t;

struct TextFont {
    struct Message tf_Message;
    UWORD  tf_YSize;
    UBYTE  tf_Style;
    UBYTE  tf_Flags;
    UWORD  tf_XSize;
    UWORD  tf_Baseline;
    UWORD  tf_BoldSmear;
    UWORD  tf_Accessors;
    UBYTE  tf_LoChar;
    UBYTE  tf_HiChar;
    APTR   tf_CharData;
    UWORD  tf_Modulo;
    APTR   tf_CharLoc;
    APTR   tf_CharSpace;
    APTR   tf_CharKern;
    /* Clean-room unified engine extension */
    UBYTE  tf_FontKind;      /* FONTKIND_* */
    UBYTE  tf_OwnsData;
    char   tf_FontName[64];
    APTR   tf_EngineData;    /* internal outline font handle */
    void (*tf_EngineClose)(APTR);
    const wb_glyph_t *(*tf_RenderGlyph)(struct TextFont *tf, ULONG cp, UBYTE style);
    WORD (*tf_KernPair)(struct TextFont *tf, ULONG left_cp, ULONG right_cp);
    /* Appended metadata (preserves binary prefix above) */
    UWORD  tf_NumGlyphs;
    UWORD  tf_Upem;
    char   tf_FamilyName[48];
    char   tf_StyleName[24];
};

struct RastPort;
void wb_font_reg_native(struct TextFont *tf);
void wb_font_unreg_native(struct TextFont *tf);
BOOL wb_font_is_native(const struct TextFont *tf);
struct TextFont *OpenFont(const struct TextAttr *ta);
void CloseFont(struct TextFont *tf);
void AddFont(struct TextFont *tf);
void RemFont(struct TextFont *tf);
void StripFont(struct TextFont *tf);
ULONG ExtendFont(struct TextFont *tf, const struct TagItem *fontTags);
ULONG AskSoftStyle(struct RastPort *rp);
ULONG SetSoftStyle(struct RastPort *rp, ULONG style, ULONG enable);
WORD TextLength(struct RastPort *rp, const char *str, ULONG count);
void TextExtent(struct RastPort *rp, const char *str, ULONG count, struct TextExtent *te);
void FontExtent(const struct TextFont *tf, struct TextExtent *te);
ULONG TextFit(struct RastPort *rp, const char *str, ULONG strLen, struct TextExtent *te,
              const struct TextExtent *constrainingExtent, LONG strDirection,
              ULONG constrainingBitWidth, ULONG constrainingBitHeight);

#endif
