#ifndef CYBERGRAPHX_CYBERGRAPHICS_H
#define CYBERGRAPHX_CYBERGRAPHICS_H

/*
** $VER: cybergraphics.h 52.0 (29.12.2026)
** Clean-room CyberGraphX v41-v52 include for AmI x64 / AmigaOS 68k
*/

#ifndef EXEC_LISTS_H
#include <exec/lists.h>
#endif

#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif

#ifndef GRAPHICS_GFX_H
#include <graphics/gfx.h>
#endif

#ifndef GRAPHICS_DISPLAYINFO_H
#include <graphics/displayinfo.h>
#endif

#define CYBERGFXNAME             "cybergraphics.library"
#define CYBERGFX_INCLUDE_VERSION (52UL)

struct CyberModeNode {
    struct Node     Node;
    char            ModeText[DISPLAYNAMELEN];
    ULONG           DisplayID;
    UWORD           Width;
    UWORD           Height;
    UWORD           Depth;
    struct TagItem *DisplayTagList;
};

/* Parameters for GetCyberMapAttr() */
#define CYBRMATTR_XMOD        (0x80000001UL)
#define CYBRMATTR_BPPIX       (0x80000002UL)
#define CYBRMATTR_DISPADR     (0x80000003UL)
#define CYBRMATTR_PIXFMT      (0x80000004UL)
#define CYBRMATTR_WIDTH       (0x80000005UL)
#define CYBRMATTR_HEIGHT      (0x80000006UL)
#define CYBRMATTR_DEPTH       (0x80000007UL)
#define CYBRMATTR_ISCYBERGFX  (0x80000008UL)
#define CYBRMATTR_ISLINEARMEM (0x80000009UL)
#define CYBRMATTR_COLORMAP    (0x8000000AUL)

/* Parameters for GetCyberIDAttr() */
#define CYBRIDATTR_PIXFMT     (0x80000001UL)
#define CYBRIDATTR_WIDTH      (0x80000002UL)
#define CYBRIDATTR_HEIGHT     (0x80000003UL)
#define CYBRIDATTR_DEPTH      (0x80000004UL)
#define CYBRIDATTR_BPPIX      (0x80000005UL)

/* Tags for CModeRequestTagList() / AllocCModeListTagList() */
#define CYBRMREQ_TB           (TAG_USER + 0x40000UL)
#define CYBRMREQ_MinDepth     (CYBRMREQ_TB + 0UL)
#define CYBRMREQ_MaxDepth     (CYBRMREQ_TB + 1UL)
#define CYBRMREQ_MinWidth     (CYBRMREQ_TB + 2UL)
#define CYBRMREQ_MaxWidth     (CYBRMREQ_TB + 3UL)
#define CYBRMREQ_MinHeight    (CYBRMREQ_TB + 4UL)
#define CYBRMREQ_MaxHeight    (CYBRMREQ_TB + 5UL)
#define CYBRMREQ_CModelArray  (CYBRMREQ_TB + 6UL)
#define CYBRMREQ_WinTitle     (CYBRMREQ_TB + 20UL)
#define CYBRMREQ_OKText       (CYBRMREQ_TB + 21UL)
#define CYBRMREQ_CancelText   (CYBRMREQ_TB + 22UL)
#define CYBRMREQ_Screen       (CYBRMREQ_TB + 30UL)

/* Tags for BestCModeIDTagList() */
#define CYBRBIDTG_TB            (TAG_USER + 0x50000UL)
#define CYBRBIDTG_Depth         (CYBRBIDTG_TB + 0UL)
#define CYBRBIDTG_NominalWidth  (CYBRBIDTG_TB + 1UL)
#define CYBRBIDTG_NominalHeight (CYBRBIDTG_TB + 2UL)
#define CYBRBIDTG_MonitorID     (CYBRBIDTG_TB + 3UL)
#define CYBRBIDTG_BoardName     (CYBRBIDTG_TB + 5UL)

/* Pixel formats */
#define PIXFMT_LUT8    (0UL)
#define PIXFMT_RGB15   (1UL)
#define PIXFMT_RGB15X  (2UL)
#define PIXFMT_BGR15   (2UL)
#define PIXFMT_RGB15PC (3UL)
#define PIXFMT_BGR15PC (4UL)
#define PIXFMT_RGB16   (5UL)
#define PIXFMT_BGR16   (6UL)
#define PIXFMT_RGB16PC (7UL)
#define PIXFMT_BGR16PC (8UL)
#define PIXFMT_RGB24   (9UL)
#define PIXFMT_BGR24   (10UL)
#define PIXFMT_ARGB32  (11UL)
#define PIXFMT_BGRA32  (12UL)
#define PIXFMT_RGBA32  (13UL)

/* Source/dest rectangle formats for PixelArray calls */
#define RECTFMT_RGB   (0UL)
#define RECTFMT_RGBA  (1UL)
#define RECTFMT_ARGB  (2UL)
#define RECTFMT_LUT8  (3UL)
#define RECTFMT_GREY8 (4UL)
#define RECTFMT_RAW   (5UL)

/* Parameters for CVideoCtrlTagList() */
#define SETVC_DPMSLevel (0x88002001UL)
#define DPMS_ON         (0UL)
#define DPMS_STANDBY    (1UL)
#define DPMS_SUSPEND    (2UL)
#define DPMS_OFF        (3UL)

/* Tags for LockBitMapTagList() */
#define LBMI_WIDTH       (0x84001001UL)
#define LBMI_HEIGHT      (0x84001002UL)
#define LBMI_DEPTH       (0x84001003UL)
#define LBMI_PIXFMT      (0x84001004UL)
#define LBMI_BYTESPERPIX (0x84001005UL)
#define LBMI_BYTESPERROW (0x84001006UL)
#define LBMI_BASEADDRESS (0x84001007UL)

/* Tags for UnLockBitMapTagList() */
#define UBMI_UPDATERECTS  (0x85001001UL)
#define UBMI_REALLYUNLOCK (0x85001002UL)

struct RectList {
    struct RectList *rl_next;
    ULONG            rl_num;
    struct Rectangle rect[1];
};

struct CDrawMsg {
    APTR  cdm_MemPtr;
    ULONG cdm_offx;
    ULONG cdm_offy;
    ULONG cdm_xsize;
    ULONG cdm_ysize;
    UWORD cdm_BytesPerRow;
    UWORD cdm_BytesPerPix;
    UWORD cdm_ColorModel;
};

/* Colour Table source formats for WriteLUTPixelArray() */
#define CTABFMT_XRGB8 (0UL)

/* Extended AllocBitMap() flags */
#ifndef BMB_ROOTMAP
#define BMB_ROOTMAP (5UL)
#define BMF_ROOTMAP (1UL << BMB_ROOTMAP)
#endif

#ifndef BMB_SPECIALFMT
#define BMB_SPECIALFMT (7UL)
#define BMF_SPECIALFMT (1UL << BMB_SPECIALFMT)
#endif

#ifndef BMB_3DTARGET
#define BMB_3DTARGET (8UL)
#define BMF_3DTARGET (1UL << BMB_3DTARGET)
#endif

#define SHIFT_PIXFMT(fmt) (((ULONG)(fmt)) << 24UL)
#define BMF_REQUESTVMEM   (BMF_MINPLANES | BMF_DISPLAYABLE)

/* Operations for ProcessPixelArray() (v50) */
#define POP_BRIGHTEN   (0UL)
#define POP_DARKEN     (1UL)
#define POP_SETALPHA   (2UL)
#define POP_TINT       (3UL)
#define POP_BLUR       (4UL)
#define POP_COLOR2GREY (5UL)
#define POP_NEGATIVE   (6UL)
#define POP_NEGFADE    (7UL)
#define POP_TINTFADE   (8UL)
#define POP_GRADIENT   (9UL)
#define POP_SHIFTRGB   (10UL)

/* Values for POP_SHIFTRGB */
#define RGBSHIFT_BGR (1UL)
#define RGBSHIFT_BRG (2UL)
#define RGBSHIFT_GBR (3UL)
#define RGBSHIFT_GRB (4UL)
#define RGBSHIFT_RBG (5UL)

/* Tags for ProcessPixelArray() ops */
#define PPAOPTAG_FADEFULLSCALE (0x85231020UL)
#define PPAOPTAG_FADEOFFSET    (0x85231021UL)
#define PPAOPTAG_GRADIENTTYPE  (0x85231022UL)

#define GRADTYPE_HORIZONTAL   (0UL)
#define GRADTYPE_VERTICAL     (1UL)
#define GRADTYPE_RECTANGLE    (2UL)
#define GRADTYPE_LINEAR_ANGLE (3UL)
#define GRADTYPE_RADIAL       (4UL)
#define GRADIENT_NUMTYPES     (2UL)

#define PPAOPTAG_GRADCOLOR1    (0x85231023UL)
#define PPAOPTAG_GRADCOLOR2    (0x85231024UL)
#define PPAOPTAG_GRADFULLSCALE PPAOPTAG_FADEFULLSCALE
#define PPAOPTAG_GRADOFFSET    PPAOPTAG_FADEOFFSET
#define PPAOPTAG_RGBMASK       (0x85231025UL)
#define PPAOPTAG_GRADSYMCENTER (0x85231026UL)

/* Tags for BltBitMap(RastPort)Alpha() (v50) */
#define BLTBMA_MIXLEVEL       (0x88802000UL)
#define BLTBMA_USESOURCEALPHA (0x88802001UL)
#define BLTBMA_GLOBALALPHA    BLTBMA_MIXLEVEL
#define BLTBMA_DESTALPHAVALUE (0x88802002UL)

#define DESTALPHAVALUE_UNDEFINED (0UL)
#define DESTALPHAVALUE_ONE       (1UL)
#define DESTALPHAVALUE_USESOURCE (2UL)
#define DESTALPHAVALUE_USEDEST   (3UL)

#endif /* CYBERGRAPHX_CYBERGRAPHICS_H */
