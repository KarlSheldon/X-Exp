#ifndef GRAPHICS_RASTPORT_H
#define GRAPHICS_RASTPORT_H
#include "exec/types.h"
#include "graphics/gfx.h"
#include "graphics/text.h"
#include "graphics/clip.h"
#include "graphics/view.h"

#define JAM1       0x00U
#define JAM2       0x01U
#define COMPLEMENT 0x02U
#define INVERSVID  0x04U

#define RP_MAX_AREA_PTS 64

struct AreaInfo {
    WORD x[RP_MAX_AREA_PTS];
    WORD y[RP_MAX_AREA_PTS];
    int  count;
    WORD start_x, start_y;
};

struct RastPort {
    struct Layer    *Layer;       /*  0 */
    struct BitMap   *BitMap;      /*  4 */
    UWORD           *AreaPtrn;    /*  8 */
    APTR             TmpRas;      /* 12 */
    struct AreaInfo *AreaInfo;    /* 16 */
    APTR             GelsInfo;    /* 20 */
    UBYTE  Mask;                  /* 24 */
    UBYTE  FgPen;                 /* 25 */
    UBYTE  BgPen;                 /* 26 */
    UBYTE  AOlPen;                /* 27 */
    BYTE   DrawMode;              /* 28 */
    BYTE   AreaPtSz;              /* 29 */
    BYTE   linpatcnt;             /* 30 */
    BYTE   dummy;                 /* 31 */
    UWORD  Flags;                 /* 32 */
    UWORD  LinePtrn;              /* 34 */
    WORD   cp_x, cp_y;            /* 36, 38 */
    UBYTE  minterms[8];           /* 40 */
    UWORD  PenWidth;              /* 48 */
    UWORD  PenHeight;             /* 50 */
    struct TextFont *Font;        /* 52 */
    UBYTE  AlgoStyle;             /* 56 */
    UBYTE  TxFlags;               /* 57 */
    UWORD  TxHeight;              /* 58 */
    UWORD  TxWidth;               /* 60 */
    UWORD  TxBaseline;            /* 62 */
    WORD   TxSpacing;             /* 64 */
    /* Clean-room RTG/clip/origin fields packed inside NDK reserved bytes 66..99 */
    APTR   RP_User;               /* 66 */
    struct ColorMap *ColorMap;    /* 70 */
    ULONG  FgARGB;                /* 74 */
    ULONG  BgARGB;                /* 78 */
    WORD   OriginX, OriginY;      /* 82, 84 */
    struct Rectangle ClipBounds;  /* 86..93 */
    UBYTE  UseFgARGB;             /* 94 */
    UBYTE  HasClip;               /* 95 */
    UBYTE  rp_pad[4];             /* 96..99 */
};

void InitRastPort(struct RastPort *rp);
void SetAPen(struct RastPort *rp, ULONG pen);
void SetBPen(struct RastPort *rp, ULONG pen);
void SetDrMd(struct RastPort *rp, ULONG drawMode);
void SetABPenDrMd(struct RastPort *rp, ULONG apen, ULONG bpen, ULONG drawMode);
void SetFont(struct RastPort *rp, struct TextFont *tf);
ULONG SetSoftStyle(struct RastPort *rp, ULONG style, ULONG enable);
ULONG AskSoftStyle(struct RastPort *rp);
void gfx_set_fg_argb(struct RastPort *rp, ULONG argb);
void gfx_set_bg_argb(struct RastPort *rp, ULONG argb);
void gfx_clear_argb_override(struct RastPort *rp);
ULONG gfx_pen_to_argb(const struct RastPort *rp, ULONG pen);

LONG WritePixel(struct RastPort *rp, LONG x, LONG y);
LONG ReadPixel(struct RastPort *rp, LONG x, LONG y);
ULONG GetAPen(const struct RastPort *rp);
ULONG GetBPen(const struct RastPort *rp);
ULONG GetDrMd(const struct RastPort *rp);
ULONG GetOutlinePen(const struct RastPort *rp);
void SetRast(struct RastPort *rp, ULONG pen);
void ClearEOL(struct RastPort *rp);
void ClearScreen(struct RastPort *rp);
void EraseRect(struct RastPort *rp, LONG xMin, LONG yMin, LONG xMax, LONG yMax);
LONG ObtainPen(struct ColorMap *cm, ULONG n, ULONG r, ULONG g, ULONG b, LONG f);
void SetRGB4CM(struct ColorMap *cm, LONG index, ULONG r, ULONG g, ULONG b);
void WaitBOVP(struct ViewPort *vp);
void Move(struct RastPort *rp, LONG x, LONG y);
void Draw(struct RastPort *rp, LONG x, LONG y);
void RectFill(struct RastPort *rp, LONG xMin, LONG yMin, LONG xMax, LONG yMax);
void gfx_fill_rect_argb(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, ULONG argb);
void gfx_draw_line_argb(struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1, ULONG argb);
void DrawEllipse(struct RastPort *rp, LONG xCenter, LONG yCenter, LONG a, LONG b);
void InitArea(struct AreaInfo *ai, APTR vectorBuffer, LONG maxVectors);
void AreaMove(struct RastPort *rp, LONG x, LONG y);
void AreaDraw(struct RastPort *rp, LONG x, LONG y);
void AreaEnd(struct RastPort *rp);
void GfxText(struct RastPort *rp, const char *str, ULONG count);
void gfx_draw_text_argb(struct RastPort *rp, LONG x, LONG y, const char *str, int count, ULONG fg_argb, ULONG bg_argb, BOOL draw_bg);
void gfx_set_text_fx(BOOL aa, BOOL shadow, ULONG shadow_argb);
void gfx_get_text_fx(BOOL *aa, BOOL *shadow, ULONG *shadow_argb);
void gfx_set_default_text_fx(BOOL aa, BOOL shadow);
ULONG gfx_decode_utf8_or_latin1(const char *str, int len, int *idx);
LONG BltBitMap(const struct BitMap *srcBM, LONG xSrc, LONG ySrc, struct BitMap *dstBM, LONG xDest, LONG yDest, LONG xSize, LONG ySize, ULONG minterm);
LONG BltBitMapMask(const struct BitMap *srcBM, LONG xSrc, LONG ySrc, struct BitMap *dstBM, LONG xDest, LONG yDest, LONG xSize, LONG ySize, ULONG minterm, ULONG mask);
void BltBitMapRastPort(const struct BitMap *srcBM, LONG xSrc, LONG ySrc, struct RastPort *dstRP, LONG xDest, LONG yDest, LONG xSize, LONG ySize, ULONG minterm);
void ClipBlit(struct RastPort *srcRP, LONG xSrc, LONG ySrc, struct RastPort *dstRP, LONG xDest, LONG yDest, LONG xSize, LONG ySize, ULONG minterm);
void ScrollRaster(struct RastPort *rp, LONG dx, LONG dy, LONG xMin, LONG yMin, LONG xMax, LONG yMax);
BOOL gfx_pv_fill_rect(ULONG *dst_buf, ULONG dst_stride, LONG dx, LONG dy, LONG w, LONG h, ULONG color_argb);
BOOL gfx_pv_blit_argb(const ULONG *src_buf, ULONG src_stride, LONG sx, LONG sy,
                      ULONG *dst_buf, ULONG dst_stride, LONG dx, LONG dy,
                      LONG w, LONG h, ULONG op_param, ULONG key_argb);
BOOL gfx_pv_blit_masked(const ULONG *src_buf, ULONG src_stride, LONG sx, LONG sy,
                        const UBYTE *mask_buf, ULONG mask_bpr, LONG mx, LONG my,
                        ULONG *dst_buf, ULONG dst_stride, LONG dx, LONG dy,
                        LONG w, LONG h, ULONG minterm);
void gfx_blit_argb_opaque(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, const ULONG *src, LONG src_stride);
void gfx_blit_argb_alpha(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, const ULONG *src, LONG src_stride);
void gfx_blit_argb_scaled(struct RastPort *rp, LONG dx, LONG dy, LONG dw, LONG dh, const ULONG *src, LONG sw, LONG sh);
void gfx_draw_bevel(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, BOOL recessed, ULONG shine, ULONG shadow);
void gfx_draw_pattern_rect(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, int pattern_id, ULONG c0, ULONG c1);
ULONG gfx_argb_shade(ULONG argb, int delta);
int gfx_argb_luma(ULONG argb);
void gfx_fill_gradient_v_argb(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, ULONG top_argb, ULONG bot_argb);

/* Host GOP compositor backbuffer management */
struct BitMap *gfx_get_screen_bm(void);
const ULONG *gfx_get_screen_pixels(ULONG *out_w, ULONG *out_h);
void gfx_init_compositor(void);
void gfx_set_palette_preset(int preset_id);
void gfx_invalidate_rect(LONG x, LONG y, LONG w, LONG h);
void gfx_present(void);
void gfx_present_full(void);
void gfx_present_full_raw(void);
void gfx_draw_rect_xor(LONG x, LONG y, LONG w, LONG h);

#endif
