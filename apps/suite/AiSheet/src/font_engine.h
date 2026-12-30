#ifndef AISHEET_FONT_ENGINE_H
#define AISHEET_FONT_ENGINE_H

#include <stddef.h>
#include <stdint.h>

#define AS_MAX_FONTS 48

enum {
    AS_FONTTYPE_BITMAP      = 0, /* Built-in fallback bitmap (Topaz/SoftSans/SoftSerif/Courier) */
    AS_FONTTYPE_TRUETYPE    = 1, /* TrueType (.ttf / .ttc) */
    AS_FONTTYPE_OPENTYPE    = 2, /* OpenType CFF (.otf) */
    AS_FONTTYPE_INTELLIFONT = 3, /* Compugraphic Intellifont (.type / .otag) */
    AS_FONTTYPE_BULLET      = 4, /* Native AmigaOS bullet.library v39+ */
    AS_FONTTYPE_WORKBENCH   = 5  /* Native AmigaOS Intuition / Workbench diskfont.library */
};

typedef struct AsGlyphBitmap {
    int            left;
    int            top;
    int            width;
    int            height;
    int            advance_x;
    const uint8_t *alpha; /* 8-bit coverage 0..255 */
} AsGlyphBitmap;

typedef struct AsFontInfo {
    int  id;
    int  kind;
    int  upem;
    int  ascender;
    int  descender;
    int  is_fixed;
    int  is_bold;
    int  is_italic;
    int  num_glyphs;
    int  wb_size;
    char name[48];
    char path[256];
} AsFontInfo;

void        as_fonts_init(void);
void        as_fonts_shutdown(void);
int         as_fonts_count(void);
int         as_fonts_get_info(int font_id, AsFontInfo *out);
const char *as_fonts_name(int font_id);
const char *as_fonts_kind_tag(int kind);
int         as_fonts_find_by_name(const char *name);
int         as_fonts_open_file(const char *path);
int         as_fonts_register_wb(const char *font_name, int size);
int         as_fonts_scan_dir(const char *dir);
void        as_fonts_scan_defaults(const char *pref_drawer);

uint32_t    as_utf8_next(const char **p);
int         as_fonts_kerning(int font_id, int pt_size, uint32_t prev_cp, uint32_t cp, int zoom_pct);
int         as_fonts_measure_text(int font_id, int pt_size, uint8_t style_flags,
                                  const char *text, int zoom_pct);
int         as_fonts_render_glyph_cp(int font_id, int pt_size, uint8_t style_flags,
                                     uint32_t cp, int zoom_pct, AsGlyphBitmap *out);
int         as_fonts_render_glyph(int font_id, int pt_size, uint8_t style_flags,
                                  char ch, int zoom_pct, AsGlyphBitmap *out);

#endif /* AISHEET_FONT_ENGINE_H */
