/* Clean-room public header for candogfx.library v1.0 */
#ifndef LIBRARIES_CANDOGFX_H
#define LIBRARIES_CANDOGFX_H

#include <exec/types.h>
#include <exec/libraries.h>

struct CanDoBrush {
    ULONG  cb_Magic;
    UWORD  cb_Width;
    UWORD  cb_Height;
    UWORD  cb_Depth;
    UWORD  cb_NumColors;
    ULONG  cb_ViewModes;
    APTR   cb_BitMap;
    UWORD *cb_Palette;
    UBYTE *cb_Pixels;
};

#define CG_WIPE_NONE   0
#define CG_WIPE_LEFT   1
#define CG_WIPE_RIGHT  2
#define CG_WIPE_UP     3
#define CG_WIPE_DOWN   4
#define CG_WIPE_CENTER 5

#define CG_TXT_NORMAL  0
#define CG_TXT_SHADOW  1
#define CG_TXT_OUTLINE 2
#define CG_TXT_EMBOSS  3

#ifdef __cplusplus
extern "C" {
#endif

struct CanDoBrush *LoadBrush(CONST_STRPTR name);
VOID FreeBrush(struct CanDoBrush *br);
APTR AllocBrushBitMap(ULONG width, ULONG height, ULONG depth);
VOID FreeBrushBitMap(APTR bm);
LONG DrawBrush(struct CanDoBrush *br, APTR rp, LONG x, LONG y);
LONG ScaleBitMap(APTR src, APTR dst, ULONG sw, ULONG sh, ULONG dw, ULONG dh);
LONG LoadPalette(APTR vp, const UWORD *colors, LONG count);
LONG FadePalette(APTR vp, const UWORD *src, LONG count, LONG level);
LONG CyclePalette(APTR vp, LONG start, LONG end, LONG dir);
LONG WipeRect(APTR rp, LONG left, LONG top, LONG w, LONG h, LONG mode);
LONG DrawStyledText(APTR rp, CONST_STRPTR text, LONG x, LONG y, ULONG fgpen, ULONG style);
LONG DrawBevelBox(APTR rp, LONG x, LONG y, LONG w, LONG h, LONG recessed);
LONG DrawRoundedRect(APTR rp, LONG x, LONG y, LONG w, LONG h, ULONG pen);
LONG GetPixel(APTR rp, LONG x, LONG y);
LONG SetPixel(APTR rp, LONG x, LONG y, ULONG pen);
LONG RemapBrush(struct CanDoBrush *br, const UBYTE *lut);
LONG GetBrushInfo(struct CanDoBrush *br, ULONG *out4);
VOID ResetEffects(void);
ULONG GetGfxCaps(void);

#ifdef __cplusplus
}
#endif

#endif /* LIBRARIES_CANDOGFX_H */
