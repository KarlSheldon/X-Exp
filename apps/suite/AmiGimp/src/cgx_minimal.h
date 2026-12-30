#ifndef AIWITER_CGX_MINIMAL_H
#define AIWITER_CGX_MINIMAL_H

#include <exec/types.h>
#include <exec/libraries.h>
#include <graphics/rastport.h>
#include <utility/tagitem.h>

#define CYBERGFXNAME "cybergraphics.library"

#define CYBRIDATTR_WIDTH  (0x80000002UL)
#define CYBRIDATTR_HEIGHT (0x80000003UL)
#define CYBRIDATTR_DEPTH  (0x80000004UL)

#define CYBRBIDTG_TB            (TAG_USER + 0x50000)
#define CYBRBIDTG_Depth         (CYBRBIDTG_TB + 0)
#define CYBRBIDTG_NominalWidth  (CYBRBIDTG_TB + 1)
#define CYBRBIDTG_NominalHeight (CYBRBIDTG_TB + 2)

#define RECTFMT_ARGB 2UL

/* CyberGraphX v40+ m68k LVO inline calls (matching phase5 CyberGraphX 41.18 ABI) */
#ifdef __AMIGA__

static inline ULONG fw_cgx_BestCModeIDTagList(struct Library *base, struct TagItem *tags)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register struct TagItem *a0 __asm("a0") = tags;
    __asm volatile ("jsr a6@(-0x3c)"
        : "=r" (result), "+r" (a0)
        : "r" (a6)
        : "d1", "a1", "cc", "memory");
    return result;
}

static inline ULONG fw_cgx_GetCyberIDAttr(struct Library *base, ULONG attr, ULONG mode)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register ULONG d0 __asm("d0") = attr;
    register ULONG d1 __asm("d1") = mode;
    __asm volatile ("jsr a6@(-0x66)"
        : "=r" (result), "+r" (d1)
        : "r" (a6), "0" (d0)
        : "a0", "a1", "cc", "memory");
    return result;
}

static inline ULONG fw_cgx_WritePixelArray(struct Library *base,
                                           APTR src, UWORD sx, UWORD sy,
                                           UWORD src_mod, struct RastPort *rp,
                                           UWORD dx, UWORD dy, UWORD w, UWORD h,
                                           UBYTE fmt)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register APTR a0 __asm("a0") = src;
    register UWORD d0 __asm("d0") = sx;
    register UWORD d1 __asm("d1") = sy;
    register UWORD d2 __asm("d2") = src_mod;
    register struct RastPort *a1 __asm("a1") = rp;
    register UWORD d3 __asm("d3") = dx;
    register UWORD d4 __asm("d4") = dy;
    register UWORD d5 __asm("d5") = w;
    register UWORD d6 __asm("d6") = h;
    register UBYTE d7 __asm("d7") = fmt;
    __asm volatile ("jsr a6@(-0x7e)"
        : "=r" (result), "+r" (a0), "+r" (d1), "+r" (d2),
          "+r" (a1), "+r" (d3), "+r" (d4), "+r" (d5), "+r" (d6), "+r" (d7)
        : "r" (a6), "0" (d0)
        : "cc", "memory");
    return result;
}

#endif /* __AMIGA__ */

#endif /* AIWITER_CGX_MINIMAL_H */
