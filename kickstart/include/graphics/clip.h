#ifndef GRAPHICS_CLIP_H
#define GRAPHICS_CLIP_H
#include "exec/types.h"
#include "graphics/gfx.h"

struct ClipRect {
    struct ClipRect *Next;
    struct ClipRect *prev;
    struct Layer    *lobs;
    struct BitMap   *BitMap;
    struct Rectangle bounds;
    APTR _p1, _p2;
    LONG reserved;
};

#define LAYERSIMPLE      0x0001U
#define LAYERSMART       0x0002U
#define LAYERSUPER       0x0004U
#define LAYERUPDATING    0x0010U
#define LAYERBACKDROP    0x0040U
#define LAYERREFRESH     0x0080U
#define LAYER_CLIPRECTS_LOST 0x0100U
#define LAYERHIDDEN          0x0200U

struct Layer {
    struct Layer *front;                 /*   0 */
    struct Layer *back;                  /*   4 */
    struct ClipRect *ClipRect;           /*   8 */
    struct RastPort *rp;                 /*  12 */
    struct Rectangle bounds;             /*  16..23 */
    UBYTE  reserved[4];                  /*  24..27 */
    UWORD  priority;                     /*  28 */
    UWORD  Flags;                        /*  30 */
    struct BitMap *SuperBitMap;          /*  32 */
    struct ClipRect *SuperClipRect;      /*  36 */
    APTR   Window;                       /*  40 */
    WORD   Scroll_X, Scroll_Y;           /*  44, 46 */
    struct ClipRect *cr;                 /*  48 */
    struct ClipRect *cr2;                /*  52 */
    struct ClipRect *crnew;              /*  56 */
    struct ClipRect *SuperSaveClipRects; /*  60 */
    struct ClipRect *_cliprects;         /*  64 */
    struct Layer_Info *LayerInfo;        /*  68 (0x44) */
    UBYTE  Lock[46];                     /*  72..117 (struct SignalSemaphore) */
    struct Hook *BackFill;               /* 118 (0x76) */
    ULONG  reserved1;                    /* 122 */
    struct Region *ClipRegion;           /* 126 (0x7E) */
    struct Region *saveClipRects;        /* 130 */
    WORD   Width, Height;                /* 134, 136 */
    UBYTE  reserved2[18];                /* 138..155 */
    struct Region *DamageList;           /* 156 (0x9C) */
    BOOL   Locked;                       /* 160 (internal helper field) */
};

struct Layer_Info {
    struct Layer *top_layer;
    struct Layer *check_lp;
    struct ClipRect *FreeClipRects;
    LONG   Flags;
    WORD   ScreenW;
    WORD   ScreenH;
    struct Hook *BlankHook;
};

#endif
