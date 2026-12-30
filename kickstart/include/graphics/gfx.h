#ifndef GRAPHICS_GFX_H
#define GRAPHICS_GFX_H
#include "exec/types.h"

struct Rectangle {
    WORD MinX, MinY;
    WORD MaxX, MaxY;
};

struct Rect32 {
    LONG MinX, MinY;
    LONG MaxX, MaxY;
};

struct tPoint {
    WORD x, y;
};
typedef struct tPoint Point;

struct BitMap {
    UWORD  BytesPerRow;
    UWORD  Rows;
    UBYTE  Flags;
    UBYTE  Depth;
    UWORD  pad;
    UBYTE *Planes[8];
    /* Clean-room RTG extension: direct big-endian ARGB32 pixel buffer */
    ULONG  bm_Width;
    ULONG  bm_Height;
    ULONG  bm_Stride;
    ULONG *bm_ARGB;
    BOOL   bm_OwnsARGB;
};

#define BMF_CLEAR       0x01U
#define BMF_DISPLAYABLE 0x02U
#define BMF_INTERLEAVED 0x04U
#define BMF_STANDARD    0x08U
#define BMF_RTG_ARGB32  0x80U

struct RegionRectangle {
    struct RegionRectangle *Next;
    struct RegionRectangle *Prev;
    struct Rectangle bounds;
};

struct Region {
    struct Rectangle bounds;
    struct RegionRectangle *RegionRectangle;
};

struct Region *NewRegion(void);
void DisposeRegion(struct Region *region);
BOOL OrRectRegion(struct Region *region, const struct Rectangle *rect);
BOOL AndRectRegion(struct Region *region, const struct Rectangle *rect);
BOOL ClearRectRegion(struct Region *region, const struct Rectangle *rect);
void ClearRegion(struct Region *region);

struct BitMap *AllocBitMap(ULONG sizex, ULONG sizey, ULONG depth, ULONG flags, struct BitMap *friend_bm);
void FreeBitMap(struct BitMap *bm);
void InitBitMap(struct BitMap *bm, LONG depth, LONG width, LONG height);

/* OCS/ECS/AGA $00DFF000 software Blitter engine (host-testable) */
int  gfx_exec_hw_blitter_at(volatile UBYTE *regs, uintptr_t ptr_base);
void gfx_flush_hw_blitter(void);
BOOL gfx_hw_blt_zero_flag(void);

/* Hardware GPU capabilities / telemetry query (Intel/AMD/NVIDIA/.kmod) */
#define GFX_GPU_CAP_WC_VRAM      (1U << 0)
#define GFX_GPU_CAP_HW_BLIT_2D   (1U << 1)
#define GFX_GPU_CAP_HW_FILL_2D   (1U << 2)
#define GFX_GPU_CAP_HW_VSYNC     (1U << 3)
#define GFX_GPU_CAP_HW_CURSOR    (1U << 4)
#define GFX_GPU_CAP_HW_MODESET   (1U << 5)
#define GFX_GPU_CAP_FAST_BE_BLIT (1U << 6)
#define GFX_GPU_CAP_HW_MASK_BLIT (1U << 7)

struct GfxGPUInfo {
    UWORD vendor_id;
    UWORD device_id;
    ULONG caps;
    ULONG vram_mb;
    char  name[64];
};

BOOL gfx_query_gpu_info(struct GfxGPUInfo *out);
void gfx_wait_vblank(void);

#endif
