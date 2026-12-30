#ifndef LIBRARIES_PICASSO96_H
#define LIBRARIES_PICASSO96_H

/* Clean-room Picasso96API v2 header for AmigaOS68k Native Development Kit (GCC 13.3.0). */

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef EXEC_LISTS_H
#include <exec/lists.h>
#endif
#ifndef EXEC_NODES_H
#include <exec/nodes.h>
#endif
#ifndef EXEC_PORTS_H
#include <exec/ports.h>
#endif
#ifndef GRAPHICS_GFX_H
#include <graphics/gfx.h>
#endif
#ifndef GRAPHICS_RASTPORT_H
#include <graphics/rastport.h>
#endif
#ifndef GRAPHICS_VIEW_H
#include <graphics/view.h>
#endif
#ifndef GRAPHICS_DISPLAYINFO_H
#include <graphics/displayinfo.h>
#endif
#ifndef INTUITION_INTUITION_H
#include <intuition/intuition.h>
#endif
#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif

#define P96NAME "Picasso96API.library"

typedef ULONG RGBFTYPE;

enum enRGBFormat {
    RGBFB_NONE = 0,
    RGBFB_CLUT,
    RGBFB_R8G8B8,
    RGBFB_B8G8R8,
    RGBFB_R5G6B5PC,
    RGBFB_R5G5B5PC,
    RGBFB_A8R8G8B8,
    RGBFB_A8B8G8R8,
    RGBFB_R8G8B8A8,
    RGBFB_B8G8R8A8,
    RGBFB_R5G6B5,
    RGBFB_R5G5B5,
    RGBFB_B5G6R5PC,
    RGBFB_B5G5R5PC,
    RGBFB_YUV422CGX,
    RGBFB_YUV411,
    RGBFB_YUV411PC,
    RGBFB_YUV422,
    RGBFB_YUV422PC,
    RGBFB_YUV422PA,
    RGBFB_YUV422PAPC,
    RGBFB_MaxFormats
};

#define RGBFF_NONE       (1UL << RGBFB_NONE)
#define RGBFF_CLUT       (1UL << RGBFB_CLUT)
#define RGBFF_R8G8B8     (1UL << RGBFB_R8G8B8)
#define RGBFF_B8G8R8     (1UL << RGBFB_B8G8R8)
#define RGBFF_R5G6B5PC   (1UL << RGBFB_R5G6B5PC)
#define RGBFF_R5G5B5PC   (1UL << RGBFB_R5G5B5PC)
#define RGBFF_A8R8G8B8   (1UL << RGBFB_A8R8G8B8)
#define RGBFF_A8B8G8R8   (1UL << RGBFB_A8B8G8R8)
#define RGBFF_R8G8B8A8   (1UL << RGBFB_R8G8B8A8)
#define RGBFF_B8G8R8A8   (1UL << RGBFB_B8G8R8A8)
#define RGBFF_R5G6B5     (1UL << RGBFB_R5G6B5)
#define RGBFF_R5G5B5     (1UL << RGBFB_R5G5B5)
#define RGBFF_B5G6R5PC   (1UL << RGBFB_B5G6R5PC)
#define RGBFF_B5G5R5PC   (1UL << RGBFB_B5G5R5PC)
#define RGBFF_YUV422CGX  (1UL << RGBFB_YUV422CGX)
#define RGBFF_YUV422     (1UL << RGBFB_YUV422)
#define RGBFF_YUV422PC   (1UL << RGBFB_YUV422PC)
#define RGBFF_HICOLOR    (RGBFF_R5G6B5PC | RGBFF_R5G5B5PC | RGBFF_R5G6B5 | RGBFF_R5G5B5 | RGBFF_B5G6R5PC | RGBFF_B5G5R5PC)
#define RGBFF_TRUECOLOR  (RGBFF_R8G8B8 | RGBFF_B8G8R8)
#define RGBFF_TRUEALPHA  (RGBFF_A8R8G8B8 | RGBFF_A8B8G8R8 | RGBFF_R8G8B8A8 | RGBFF_B8G8R8A8)

struct RenderInfo {
    APTR     Memory;
    WORD     BytesPerRow;
    WORD     pad;
    RGBFTYPE RGBFormat;
};

struct TrueColorInfo {
    ULONG  PixelDistance;
    ULONG  BytesPerRow;
    UBYTE *RedData;
    UBYTE *GreenData;
    UBYTE *BlueData;
};

struct P96Mode {
    struct Node Node;
    char        Description[32];
    UWORD       Width;
    UWORD       Height;
    UWORD       Depth;
    ULONG       DisplayID;
};

/* BitMap attributes */
#define P96BMA_WIDTH       0UL
#define P96BMA_HEIGHT      1UL
#define P96BMA_DEPTH       2UL
#define P96BMA_MEMORY      3UL
#define P96BMA_BYTESPERROW 4UL
#define P96BMA_BYTESPERPIXEL 5UL
#define P96BMA_BITSPERPIXEL  6UL
#define P96BMA_RGBFORMAT   7UL
#define P96BMA_ISP96       8UL
#define P96BMA_ISCYBER     9UL
#define P96BMA_WIDTHALIGNED  10UL
#define P96BMA_HEIGHTALIGNED 11UL
#define P96BMA_DISPLAYABLE 12UL

/* ModeID attributes */
#define P96IDA_WIDTH        0UL
#define P96IDA_HEIGHT       1UL
#define P96IDA_DEPTH        2UL
#define P96IDA_DISPLAYID    3UL
#define P96IDA_BYTESPERPIXEL 4UL
#define P96IDA_BITSPERPIXEL 5UL
#define P96IDA_RGBFORMAT    6UL
#define P96IDA_ISP96        7UL
#define P96IDA_NOMINALWIDTH 8UL
#define P96IDA_NOMINALHEIGHT 9UL
#define P96IDA_MODENAME     10UL
#define P96IDA_ISCYBER      11UL

/* BestModeID tags */
#define P96BIDTAG_Dummy          (TAG_USER + 96UL)
#define P96BIDTAG_FormatsAllowed (P96BIDTAG_Dummy + 1UL)
#define P96BIDTAG_FormatsForbidden (P96BIDTAG_Dummy + 2UL)
#define P96BIDTAG_NominalWidth   (P96BIDTAG_Dummy + 3UL)
#define P96BIDTAG_NominalHeight  (P96BIDTAG_Dummy + 4UL)
#define P96BIDTAG_Depth          (P96BIDTAG_Dummy + 5UL)
#define P96BIDTAG_VideoCompatible (P96BIDTAG_Dummy + 6UL)
#define P96BIDTAG_BoardID        (P96BIDTAG_Dummy + 7UL)
#define P96BIDTAG_Source         (P96BIDTAG_Dummy + 8UL)

/* Mode list / requester tags */
#define P96MA_Dummy              (TAG_USER + 0x10000UL + 96UL)
#define P96MA_MinWidth           (P96MA_Dummy + 1UL)
#define P96MA_MinHeight          (P96MA_Dummy + 2UL)
#define P96MA_MinDepth           (P96MA_Dummy + 3UL)
#define P96MA_MaxWidth           (P96MA_Dummy + 4UL)
#define P96MA_MaxHeight          (P96MA_Dummy + 5UL)
#define P96MA_MaxDepth           (P96MA_Dummy + 6UL)
#define P96MA_DisplayID          (P96MA_Dummy + 7UL)
#define P96MA_FormatsAllowed     (P96MA_Dummy + 8UL)
#define P96MA_FormatsForbidden   (P96MA_Dummy + 9UL)
#define P96MA_WindowTitle        (P96MA_Dummy + 10UL)
#define P96MA_OKText             (P96MA_Dummy + 11UL)
#define P96MA_CancelText         (P96MA_Dummy + 12UL)
#define P96MA_ShowFormats        (P96MA_Dummy + 13UL)

/* OpenScreen tags */
#define P96SA_Dummy              (TAG_USER + 0x20000UL + 96UL)
#define P96SA_Left               (P96SA_Dummy + 1UL)
#define P96SA_Top                (P96SA_Dummy + 2UL)
#define P96SA_Width              (P96SA_Dummy + 3UL)
#define P96SA_Height             (P96SA_Dummy + 4UL)
#define P96SA_Depth              (P96SA_Dummy + 5UL)
#define P96SA_DetailPen          (P96SA_Dummy + 6UL)
#define P96SA_BlockPen           (P96SA_Dummy + 7UL)
#define P96SA_Title              (P96SA_Dummy + 8UL)
#define P96SA_Colors             (P96SA_Dummy + 9UL)
#define P96SA_ErrorCode          (P96SA_Dummy + 10UL)
#define P96SA_Font               (P96SA_Dummy + 11UL)
#define P96SA_SysFont            (P96SA_Dummy + 12UL)
#define P96SA_Type               (P96SA_Dummy + 13UL)
#define P96SA_BitMap             (P96SA_Dummy + 14UL)
#define P96SA_PubName            (P96SA_Dummy + 15UL)
#define P96SA_PubSig             (P96SA_Dummy + 16UL)
#define P96SA_PubTask            (P96SA_Dummy + 17UL)
#define P96SA_DisplayID          (P96SA_Dummy + 18UL)
#define P96SA_DClip              (P96SA_Dummy + 19UL)
#define P96SA_Overscan           (P96SA_Dummy + 20UL)
#define P96SA_Obsolete1          (P96SA_Dummy + 21UL)
#define P96SA_ShowTitle          (P96SA_Dummy + 22UL)
#define P96SA_Behind             (P96SA_Dummy + 23UL)
#define P96SA_Quiet              (P96SA_Dummy + 24UL)
#define P96SA_AutoScroll         (P96SA_Dummy + 25UL)
#define P96SA_Pens               (P96SA_Dummy + 26UL)
#define P96SA_SharePens          (P96SA_Dummy + 27UL)
#define P96SA_BackFill           (P96SA_Dummy + 28UL)
#define P96SA_Colors32           (P96SA_Dummy + 29UL)
#define P96SA_VideoControl       (P96SA_Dummy + 30UL)
#define P96SA_RGBFormat          (P96SA_Dummy + 31UL)
#define P96SA_NoSprite           (P96SA_Dummy + 32UL)
#define P96SA_NoMemory           (P96SA_Dummy + 33UL)
#define P96SA_RenderFunc         (P96SA_Dummy + 34UL)
#define P96SA_SaveFunc           (P96SA_Dummy + 35UL)
#define P96SA_UserData           (P96SA_Dummy + 36UL)
#define P96SA_Alignment          (P96SA_Dummy + 37UL)
#define P96SA_FixedScreen        (P96SA_Dummy + 38UL)
#define P96SA_HalfHeight         (P96SA_Dummy + 39UL)
#define P96SA_ConstantBytesPerRow (P96SA_Dummy + 40UL)

/* PIP tags */
#define P96PIP_Dummy         (TAG_USER + 0x30000UL + 96UL)
#define P96PIP_SourceFormat  (P96PIP_Dummy + 1UL)
#define P96PIP_SourceBitMap  (P96PIP_Dummy + 2UL)
#define P96PIP_SourceRPort   (P96PIP_Dummy + 3UL)
#define P96PIP_SourceWidth   (P96PIP_Dummy + 4UL)
#define P96PIP_SourceHeight  (P96PIP_Dummy + 5UL)
#define P96PIP_Type          (P96PIP_Dummy + 6UL)
#define P96PIP_ErrorCode     (P96PIP_Dummy + 7UL)
#define P96PIP_Brightness    (P96PIP_Dummy + 8UL)
#define P96PIP_Left          (P96PIP_Dummy + 9UL)
#define P96PIP_Top           (P96PIP_Dummy + 10UL)
#define P96PIP_Width         (P96PIP_Dummy + 11UL)
#define P96PIP_Height        (P96PIP_Dummy + 12UL)
#define P96PIP_Relativity    (P96PIP_Dummy + 13UL)
#define P96PIP_ClipLeft      (P96PIP_Dummy + 24UL)
#define P96PIP_ClipTop       (P96PIP_Dummy + 25UL)
#define P96PIP_ClipWidth     (P96PIP_Dummy + 26UL)
#define P96PIP_ClipHeight    (P96PIP_Dummy + 27UL)

#define PIPT_MemoryWindow 0UL
#define PIPT_VideoWindow  1UL

#define PIPERR_NOMEMORY      1L
#define PIPERR_ATTACHFAIL    2L
#define PIPERR_NOTAVAILABLE  3L
#define PIPERR_OUTOFPENS     4L
#define PIPERR_BADDIMENSIONS 5L
#define PIPERR_NOWINDOW      6L

/* RTG & Board data tags */
#define P96RD_Dummy            (TAG_USER + 0x40000UL + 96UL)
#define P96RD_NumberOfBoards   (P96RD_Dummy + 1UL)

#define P96BD_Dummy             (TAG_USER + 0x50000UL + 96UL)
#define P96BD_BoardName         (P96BD_Dummy + 1UL)
#define P96BD_ChipName          (P96BD_Dummy + 2UL)
#define P96BD_TotalMemory       (P96BD_Dummy + 4UL)
#define P96BD_FreeMemory        (P96BD_Dummy + 5UL)
#define P96BD_LargestFreeMemory (P96BD_Dummy + 6UL)
#define P96BD_MonitorSwitch     (P96BD_Dummy + 7UL)
#define P96BD_RGBFormats        (P96BD_Dummy + 8UL)
#define P96BD_MemoryClock       (P96BD_Dummy + 9UL)

/* PicassoIV Zorro III IDs */
#define PICASSOIV_MANUF_ID  2167
#define PICASSOIV_PROD_ID   24
#define PICASSOIV_VRAM_BASE 0x40000000UL
#define PICASSOIV_VRAM_SIZE (16UL * 1024UL * 1024UL)

#endif /* LIBRARIES_PICASSO96_H */
