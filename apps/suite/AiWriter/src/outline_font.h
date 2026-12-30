#ifndef AIWITER_OUTLINE_FONT_H
#define AIWITER_OUTLINE_FONT_H

#include <stddef.h>
#include <stdint.h>

struct FwTextAttr;

#define FW_MAX_FONTS 64

enum {
    FW_FONTTYPE_BITMAP      = 0,
    FW_FONTTYPE_TRUETYPE    = 1,
    FW_FONTTYPE_OPENTYPE    = 2,
    FW_FONTTYPE_INTELLIFONT = 3,
    FW_FONTTYPE_BULLET      = 4,
    FW_FONTTYPE_AMIGAFONT   = 5
};

typedef struct FwGlyphBitmap {
    int left;
    int top;
    int width;
    int height;
    int advance_x;
    const uint8_t *alpha; /* 8-bit coverage 0..255, owned by per-face LRU cache */
} FwGlyphBitmap;

typedef struct FwFontInfo {
    int  id;
    int  kind;
    int  upem;
    int  ascender;
    int  descender;
    int  is_fixed;
    int  num_glyphs;
    char name[48];
    char path[256];
} FwFontInfo;

void fw_fonts_init(void);
void fw_fonts_shutdown(void);
int  fw_fonts_count(void);
int  fw_fonts_get_info(int font_id, FwFontInfo *out);
const char *fw_fonts_name(int font_id);
const char *fw_fonts_kind_tag(int kind);
int  fw_fonts_is_outline(int font_id);
int  fw_fonts_find_by_name(const char *name);
int  fw_fonts_open_file(const char *path);
int  fw_fonts_open_amiga(const char *font_name, int pref_ysize);
int  fw_fonts_register_wb_textfont(void *textfont_ptr, const char *override_name);
int  fw_fonts_scan_dir(const char *dir);
void fw_fonts_scan_defaults(const char *pref_drawer);

int32_t fw_fonts_measure_char_dp(const struct FwTextAttr *a, char ch);
int32_t fw_fonts_kern_dp(const struct FwTextAttr *a, char prev_ch, char ch);
int  fw_fonts_render_glyph(const struct FwTextAttr *a, char ch, int zoom_pct, FwGlyphBitmap *out);

#endif /* AIWITER_OUTLINE_FONT_H */
