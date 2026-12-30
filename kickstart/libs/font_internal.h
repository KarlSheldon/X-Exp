#ifndef FONT_INTERNAL_H
#define FONT_INTERNAL_H

#include "wb_port.h"
#include "libraries/diskfont.h"

/* Shared integer 24.8 subpixel anti-aliased edge rasterizer */
typedef struct aa_edge {
    int32_t x0, y0; /* 24.8 fixed-point, y increasing downward */
    int32_t x1, y1;
} aa_edge_t;

typedef struct aa_canvas {
    aa_edge_t *edges;
    int count;
    int cap;
    int32_t cur_x, cur_y;
    int32_t start_x, start_y;
    int has_start;
} aa_canvas_t;

void aa_init(aa_canvas_t *cv);
void aa_reset(aa_canvas_t *cv);
void aa_free(aa_canvas_t *cv);
void aa_moveto(aa_canvas_t *cv, int32_t x26, int32_t y26);
void aa_lineto(aa_canvas_t *cv, int32_t x26, int32_t y26);
void aa_close(aa_canvas_t *cv);
void aa_quadto(aa_canvas_t *cv, int32_t cx, int32_t cy, int32_t ex, int32_t ey, int depth);
void aa_cubicto(aa_canvas_t *cv, int32_t c1x, int32_t c1y, int32_t c2x, int32_t c2y, int32_t ex, int32_t ey, int depth);
BOOL aa_rasterize(const aa_canvas_t *cv, int32_t advance_px, UBYTE style, wb_glyph_t *out);
BOOL aa_rasterize_ex(const aa_canvas_t *cv, int32_t advance_px, UWORD px_hint, UBYTE style, wb_glyph_t *out);

/* Shared LRU glyph cache */
#define GLYPH_CACHE_SZ 192
extern ULONG g_font_cache_gen;
typedef struct glyph_cache {
    wb_glyph_t slots[GLYPH_CACHE_SZ];
    ULONG tick;
    ULONG gen;
} glyph_cache_t;

const wb_glyph_t *gc_find(glyph_cache_t *gc, ULONG cp, UWORD px, UBYTE style);
wb_glyph_t *gc_alloc(glyph_cache_t *gc, ULONG cp, UWORD px, UBYTE style);
void gc_clear(glyph_cache_t *gc);

/* Helper to read .otag tag-list values */
BOOL otag_parse(const UBYTE *buf, ULONG len, char *out_engine, size_t eng_sz,
                char *out_family, size_t fam_sz, char *out_file, size_t file_sz);
BOOL otag_parse_ex(const UBYTE *buf, ULONG len, char *out_engine, size_t eng_sz,
                   char *out_family, size_t fam_sz, char *out_file, size_t file_sz,
                   ULONG *out_yfactor, ULONG *out_space_w, BOOL *out_is_fixed);

#endif
