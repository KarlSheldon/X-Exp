#ifndef AMIGAOS68K_RTG_API_H
#define AMIGAOS68K_RTG_API_H

/* Clean-room CyberGraphX v41.20 + Picasso96API v2.40 + rtg.library v40.3994 definitions.
 * Matches canonical AmigaOS 68k public ABI tag values, constants, and struct offsets. */

#include "exec/types.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "graphics/view.h"
#include "graphics/displayinfo.h"
#include "utility/tagitem.h"
#include "utility/hooks.h"

/* ==================== CyberGraphX v41 Constants & Structs ==================== */
#define CYBERGFXNAME              "cybergraphics.library"
#define CYBERGFX_INCLUDE_VERSION  52UL

#define CYBRMATTR_XMOD         0x80000001UL
#define CYBRMATTR_BPPIX        0x80000002UL
#define CYBRMATTR_DISPADR      0x80000003UL
#define CYBRMATTR_PIXFMT       0x80000004UL
#define CYBRMATTR_WIDTH        0x80000005UL
#define CYBRMATTR_HEIGHT       0x80000006UL
#define CYBRMATTR_DEPTH        0x80000007UL
#define CYBRMATTR_ISCYBERGFX   0x80000008UL
#define CYBRMATTR_ISLINEARMEM  0x80000009UL
#define CYBRMATTR_COLORMAP     0x8000000AUL

#define CYBRIDATTR_PIXFMT      0x80000001UL
#define CYBRIDATTR_WIDTH       0x80000002UL
#define CYBRIDATTR_HEIGHT      0x80000003UL
#define CYBRIDATTR_DEPTH       0x80000004UL
#define CYBRIDATTR_BPPIX       0x80000005UL

#define CYBRMREQ_TB            (TAG_USER + 0x40000UL)
#define CYBRMREQ_MinDepth      (CYBRMREQ_TB + 0UL)
#define CYBRMREQ_MaxDepth      (CYBRMREQ_TB + 1UL)
#define CYBRMREQ_MinWidth      (CYBRMREQ_TB + 2UL)
#define CYBRMREQ_MaxWidth      (CYBRMREQ_TB + 3UL)
#define CYBRMREQ_MinHeight     (CYBRMREQ_TB + 4UL)
#define CYBRMREQ_MaxHeight     (CYBRMREQ_TB + 5UL)
#define CYBRMREQ_CModelArray   (CYBRMREQ_TB + 6UL)
#define CYBRMREQ_WinTitle      (CYBRMREQ_TB + 20UL)
#define CYBRMREQ_OKText        (CYBRMREQ_TB + 21UL)
#define CYBRMREQ_CancelText    (CYBRMREQ_TB + 22UL)
#define CYBRMREQ_Screen        (CYBRMREQ_TB + 30UL)

#define CYBRBIDTG_TB            (TAG_USER + 0x50000UL)
#define CYBRBIDTG_Depth         (CYBRBIDTG_TB + 0UL)
#define CYBRBIDTG_NominalWidth  (CYBRBIDTG_TB + 1UL)
#define CYBRBIDTG_NominalHeight (CYBRBIDTG_TB + 2UL)
#define CYBRBIDTG_MonitorID     (CYBRBIDTG_TB + 3UL)
#define CYBRBIDTG_BoardName     (CYBRBIDTG_TB + 5UL)

#define PIXFMT_LUT8     0UL
#define PIXFMT_RGB15    1UL
#define PIXFMT_RGB15X   2UL
#define PIXFMT_BGR15    2UL
#define PIXFMT_RGB15PC  3UL
#define PIXFMT_BGR15PC  4UL
#define PIXFMT_RGB16    5UL
#define PIXFMT_BGR16    6UL
#define PIXFMT_RGB16PC  7UL
#define PIXFMT_BGR16PC  8UL
#define PIXFMT_RGB24    9UL
#define PIXFMT_BGR24    10UL
#define PIXFMT_ARGB32   11UL
#define PIXFMT_BGRA32   12UL
#define PIXFMT_RGBA32   13UL

#define RECTFMT_RGB     0UL
#define RECTFMT_RGBA    1UL
#define RECTFMT_ARGB    2UL
#define RECTFMT_LUT8    3UL
#define RECTFMT_GREY8   4UL
#define RECTFMT_RAW     5UL

#define CTABFMT_XRGB8   0UL

#define SETVC_DPMSLevel 0x88002001UL
#define DPMS_ON         0UL
#define DPMS_STANDBY    1UL
#define DPMS_SUSPEND    2UL
#define DPMS_OFF        3UL

#define LBMI_WIDTH       0x84001001UL
#define LBMI_HEIGHT      0x84001002UL
#define LBMI_DEPTH       0x84001003UL
#define LBMI_PIXFMT      0x84001004UL
#define LBMI_BYTESPERPIX 0x84001005UL
#define LBMI_BYTESPERROW 0x84001006UL
#define LBMI_BASEADDRESS 0x84001007UL

#define UBMI_UPDATERECTS  0x85001001UL
#define UBMI_REALLYUNLOCK 0x85001002UL

struct RectList {
    struct RectList *rl_next;
    ULONG            rl_num;
    struct Rectangle rect[1];
};

#ifndef BMB_ROOTMAP
#define BMB_ROOTMAP 5UL
#define BMF_ROOTMAP (1UL << BMB_ROOTMAP)
#endif
#ifndef BMF_SPECIALFMT
#define BMB_SPECIALFMT 7UL
#define BMF_SPECIALFMT (1UL << BMB_SPECIALFMT)
#endif
#ifndef BMB_3DTARGET
#define BMB_3DTARGET 8UL
#define BMF_3DTARGET (1UL << BMB_3DTARGET)
#endif
#define SHIFT_PIXFMT(fmt) (((ULONG)(fmt)) << 24UL)
#define BMF_REQUESTVMEM   (BMF_MINPLANES | BMF_DISPLAYABLE)

/* ProcessPixelArray() operations & tags (v50) */
#define POP_BRIGHTEN   0UL
#define POP_DARKEN     1UL
#define POP_SETALPHA   2UL
#define POP_TINT       3UL
#define POP_BLUR       4UL
#define POP_COLOR2GREY 5UL
#define POP_NEGATIVE   6UL
#define POP_NEGFADE    7UL
#define POP_TINTFADE   8UL
#define POP_GRADIENT   9UL
#define POP_SHIFTRGB   10UL

#define RGBSHIFT_BGR 1UL
#define RGBSHIFT_BRG 2UL
#define RGBSHIFT_GBR 3UL
#define RGBSHIFT_GRB 4UL
#define RGBSHIFT_RBG 5UL

#define PPAOPTAG_FADEFULLSCALE 0x85231020UL
#define PPAOPTAG_FADEOFFSET    0x85231021UL
#define PPAOPTAG_GRADIENTTYPE  0x85231022UL

#define GRADTYPE_HORIZONTAL   0UL
#define GRADTYPE_VERTICAL     1UL
#define GRADTYPE_RECTANGLE    2UL
#define GRADTYPE_LINEAR_ANGLE 3UL
#define GRADTYPE_RADIAL       4UL
#define GRADIENT_NUMTYPES     2UL

#define PPAOPTAG_GRADCOLOR1    0x85231023UL
#define PPAOPTAG_GRADCOLOR2    0x85231024UL
#define PPAOPTAG_GRADFULLSCALE PPAOPTAG_FADEFULLSCALE
#define PPAOPTAG_GRADOFFSET    PPAOPTAG_FADEOFFSET
#define PPAOPTAG_RGBMASK       0x85231025UL
#define PPAOPTAG_GRADSYMCENTER 0x85231026UL

/* BltBitMap(RastPort)Alpha() tags (v50) */
#define BLTBMA_MIXLEVEL       0x88802000UL
#define BLTBMA_USESOURCEALPHA 0x88802001UL
#define BLTBMA_GLOBALALPHA    BLTBMA_MIXLEVEL
#define BLTBMA_DESTALPHAVALUE 0x88802002UL

#define DESTALPHAVALUE_UNDEFINED 0UL
#define DESTALPHAVALUE_ONE       1UL
#define DESTALPHAVALUE_USESOURCE 2UL
#define DESTALPHAVALUE_USEDEST   3UL

struct CyberModeNode {
    struct Node     Node;
    char            ModeText[DISPLAYNAMELEN];
    ULONG           DisplayID;
    UWORD           Width;
    UWORD           Height;
    UWORD           Depth;
    struct TagItem *DisplayTagList;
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

/* ==================== Picasso96API v2 Constants & Structs ==================== */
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

#define BMF_USERPRIVATE  0x8000UL

#define P96BMA_WIDTH           0UL
#define P96BMA_HEIGHT          1UL
#define P96BMA_DEPTH           2UL
#define P96BMA_MEMORY          3UL
#define P96BMA_BYTESPERROW     4UL
#define P96BMA_BYTESPERPIXEL   5UL
#define P96BMA_BITSPERPIXEL    6UL
#define P96BMA_RGBFORMAT       7UL
#define P96BMA_ISP96           8UL
#define P96BMA_ISONBOARD       9UL
#define P96BMA_BOARDMEMBASE    10UL
#define P96BMA_BOARDIOBASE     11UL
#define P96BMA_BOARDMEMIOBASE  12UL

#define P96IDA_WIDTH              0UL
#define P96IDA_HEIGHT             1UL
#define P96IDA_DEPTH              2UL
#define P96IDA_BYTESPERPIXEL      3UL
#define P96IDA_BITSPERPIXEL       4UL
#define P96IDA_RGBFORMAT          5UL
#define P96IDA_ISP96              6UL
#define P96IDA_BOARDNUMBER        7UL
#define P96IDA_STDBYTESPERROW     8UL
#define P96IDA_BOARDNAME          9UL
#define P96IDA_COMPATIBLEFORMATS  10UL
#define P96IDA_VIDEOCOMPATIBLE    11UL
#define P96IDA_PABLOIVCOMPATIBLE  12UL
#define P96IDA_PALOMAIVCOMPATIBLE 13UL

#define P96BIDTAG_Dummy              (TAG_USER + 96UL)
#define P96BIDTAG_FormatsAllowed     (P96BIDTAG_Dummy + 1UL)
#define P96BIDTAG_FormatsForbidden   (P96BIDTAG_Dummy + 2UL)
#define P96BIDTAG_NominalWidth       (P96BIDTAG_Dummy + 3UL)
#define P96BIDTAG_NominalHeight      (P96BIDTAG_Dummy + 4UL)
#define P96BIDTAG_Depth              (P96BIDTAG_Dummy + 5UL)
#define P96BIDTAG_VideoCompatible    (P96BIDTAG_Dummy + 6UL)
#define P96BIDTAG_PabloIVCompatible  (P96BIDTAG_Dummy + 7UL)
#define P96BIDTAG_PalomaIVCompatible (P96BIDTAG_Dummy + 8UL)

#define P96MA_Dummy             (TAG_USER + 0x10000UL + 96UL)
#define P96MA_MinWidth          (P96MA_Dummy + 1UL)
#define P96MA_MinHeight         (P96MA_Dummy + 2UL)
#define P96MA_MinDepth          (P96MA_Dummy + 3UL)
#define P96MA_MaxWidth          (P96MA_Dummy + 4UL)
#define P96MA_MaxHeight         (P96MA_Dummy + 5UL)
#define P96MA_MaxDepth          (P96MA_Dummy + 6UL)
#define P96MA_DisplayID         (P96MA_Dummy + 7UL)
#define P96MA_FormatsAllowed    (P96MA_Dummy + 8UL)
#define P96MA_FormatsForbidden  (P96MA_Dummy + 9UL)
#define P96MA_WindowTitle       (P96MA_Dummy + 10UL)
#define P96MA_OKText            (P96MA_Dummy + 11UL)
#define P96MA_CancelText        (P96MA_Dummy + 12UL)
#define P96MA_Window            (P96MA_Dummy + 13UL)
#define P96MA_PubScreenName     (P96MA_Dummy + 14UL)
#define P96MA_Screen            (P96MA_Dummy + 15UL)

#define P96SA_Dummy             (TAG_USER + 0x20000UL + 96UL)
#define P96SA_Left              (P96SA_Dummy + 1UL)
#define P96SA_Top               (P96SA_Dummy + 2UL)
#define P96SA_Width             (P96SA_Dummy + 3UL)
#define P96SA_Height            (P96SA_Dummy + 4UL)
#define P96SA_Depth             (P96SA_Dummy + 5UL)
#define P96SA_Title             (P96SA_Dummy + 8UL)
#define P96SA_DisplayID         (P96SA_Dummy + 18UL)
#define P96SA_ShowTitle         (P96SA_Dummy + 20UL)
#define P96SA_RGBFormat         (P96SA_Dummy + 29UL)
#define P96SA_ErrorCode         (P96SA_Dummy + 10UL)

#define MODENAMELENGTH 48
struct P96Mode {
    struct Node Node;
    char        Description[MODENAMELENGTH];
    UWORD       Width;
    UWORD       Height;
    UWORD       Depth;
    ULONG       DisplayID;
};

struct RenderInfo {
    APTR     Memory;
    WORD     BytesPerRow;
    UWORD    pad;
    RGBFTYPE RGBFormat;
};

struct TrueColorInfo {
    ULONG  PixelDistance;
    ULONG  BytesPerRow;
    UBYTE *RedData;
    UBYTE *GreenData;
    UBYTE *BlueData;
};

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

/* PicassoIV Zorro III Autoconfig IDs (Village Tronic) */
#define PICASSOIV_MANUF_ID  2167
#define PICASSOIV_PROD_ID   24
#define PICASSOIV_VRAM_BASE 0x40000000UL
#define PICASSOIV_VRAM_SIZE (16UL * 1024UL * 1024UL)

/* Internal hooks called by graphics.library AllocBitMap / FreeBitMap */
void rtg_attach_bitmap_from_alloc(struct BitMap *bm, ULONG flags, struct BitMap *friend_bm);
void rtg_detach_bitmap_on_free(struct BitMap *bm);
void rtg_seed_picasso_modes(void);
const char *rtg_rgbformat_name(RGBFTYPE fmt);
ULONG rtg_pixfmt_to_rgbfb(ULONG pixfmt);
ULONG rtg_rgbfb_to_pixfmt(RGBFTYPE fmt);
UBYTE rtg_rgbfb_bpp(RGBFTYPE fmt);

/* CyberGraphX v52.0 (29 public functions) */
BOOL         CGX_IsCyberModeID(ULONG displayID);
ULONG        CGX_BestCModeIDTagList(const struct TagItem *tags);
ULONG        CGX_CModeRequestTagList(APTR requester, const struct TagItem *tags);
struct List *CGX_AllocCModeListTagList(const struct TagItem *tags);
void         CGX_FreeCModeList(struct List *list);
LONG         CGX_ScalePixelArray(APTR srcRect, UWORD srcW, UWORD srcH, UWORD srcMod,
                                 struct RastPort *rp, UWORD destX, UWORD destY,
                                 UWORD destW, UWORD destH, UBYTE srcFormat);
ULONG        CGX_GetCyberMapAttr(struct BitMap *bm, ULONG attr);
ULONG        CGX_GetCyberIDAttr(ULONG attr, ULONG displayID);
ULONG        CGX_ReadRGBPixel(struct RastPort *rp, UWORD x, UWORD y);
LONG         CGX_WriteRGBPixel(struct RastPort *rp, UWORD x, UWORD y, ULONG argb);
ULONG        CGX_ReadPixelArray(APTR destRect, UWORD destX, UWORD destY, UWORD destMod,
                                struct RastPort *rp, UWORD srcX, UWORD srcY,
                                UWORD sizeX, UWORD sizeY, UBYTE destFormat);
ULONG        CGX_WritePixelArray(APTR srcRect, UWORD srcX, UWORD srcY, UWORD srcMod,
                                 struct RastPort *rp, UWORD destX, UWORD destY,
                                 UWORD sizeX, UWORD sizeY, UBYTE srcFormat);
ULONG        CGX_MovePixelArray(UWORD srcX, UWORD srcY, struct RastPort *rp,
                                UWORD destX, UWORD destY, UWORD sizeX, UWORD sizeY);
ULONG        CGX_InvertPixelArray(struct RastPort *rp, UWORD destX, UWORD destY,
                                  UWORD sizeX, UWORD sizeY);
ULONG        CGX_FillPixelArray(struct RastPort *rp, UWORD destX, UWORD destY,
                                UWORD sizeX, UWORD sizeY, ULONG argb);
void         CGX_DoCDrawMethodTagList(struct Hook *hook, struct RastPort *rp,
                                      const struct TagItem *tags);
void         CGX_CVideoCtrlTagList(struct ViewPort *vp, const struct TagItem *tags);
ULONG        CGX_GetDPMSLevel(struct ViewPort *vp);
APTR         CGX_LockBitMapTagList(APTR bm, const struct TagItem *tags);
void         CGX_UnLockBitMap(APTR handle);
void         CGX_UnLockBitMapTagList(APTR handle, const struct TagItem *tags);
ULONG        CGX_ExtractColor(struct RastPort *rp, struct BitMap *bm, ULONG color,
                              ULONG srcX, ULONG srcY, ULONG width, ULONG height);
ULONG        CGX_WriteLUTPixelArray(APTR srcRect, UWORD srcX, UWORD srcY, UWORD srcMod,
                                    struct RastPort *rp, APTR colorTab,
                                    UWORD destX, UWORD destY, UWORD sizeX, UWORD sizeY,
                                    UBYTE ctFormat);
/* V43-V52 extended functions */
ULONG        CGX_WritePixelArrayAlpha(APTR srcRect, UWORD srcX, UWORD srcY, UWORD srcMod,
                                      struct RastPort *rp, UWORD destX, UWORD destY,
                                      UWORD sizeX, UWORD sizeY, ULONG globalAlpha);
void         CGX_BltTemplateAlpha(UBYTE *srcTemplate, LONG srcX, LONG srcMod,
                                  struct RastPort *rp, LONG destX, LONG destY,
                                  LONG sizeX, LONG sizeY);
void         CGX_ProcessPixelArray(struct RastPort *rp, ULONG destX, ULONG destY,
                                   ULONG sizeX, ULONG sizeY, ULONG operation,
                                   LONG value, const struct TagItem *tags);
ULONG        CGX_BltBitMapAlpha(struct BitMap *srcBM, WORD srcX, WORD srcY,
                                struct BitMap *dstBM, WORD dstX, WORD dstY,
                                WORD sizeX, WORD sizeY, const struct TagItem *tags);
ULONG        CGX_BltBitMapRastPortAlpha(struct BitMap *srcBM, WORD srcX, WORD srcY,
                                        struct RastPort *dstRP, WORD dstX, WORD dstY,
                                        WORD sizeX, WORD sizeY, const struct TagItem *tags);
LONG         CGX_ScalePixelArrayAlpha(APTR srcRect, UWORD srcW, UWORD srcH, UWORD srcMod,
                                      struct RastPort *rp, UWORD destX, UWORD destY,
                                      UWORD destW, UWORD destH, ULONG globalAlpha);
LONG         CGX_ScaleMapRastPortAlpha(struct BitMap *srcBM, ULONG srcX, ULONG srcY,
                                       ULONG srcW, ULONG srcH, struct RastPort *rp,
                                       ULONG destX, ULONG destY, ULONG destW, ULONG destH,
                                       const struct TagItem *tags);

/* Picasso96API v2.40 (28 functions) */
struct BitMap *P96_AllocBitMap(ULONG sizeX, ULONG sizeY, ULONG depth, ULONG flags,
                               struct BitMap *friend_bm, RGBFTYPE rgbFormat);
void           P96_FreeBitMap(struct BitMap *bm);
ULONG          P96_GetBitMapAttr(struct BitMap *bm, ULONG attr);
LONG           P96_LockBitMap(struct BitMap *bm, UBYTE *buf, ULONG size);
void           P96_UnlockBitMap(struct BitMap *bm, LONG lock);
ULONG          P96_BestModeIDTagList(const struct TagItem *tags);
ULONG          P96_RequestModeIDTagList(const struct TagItem *tags);
struct List   *P96_AllocModeListTagList(const struct TagItem *tags);
void           P96_FreeModeList(struct List *list);
ULONG          P96_GetModeIDAttr(ULONG displayID, ULONG attr);
APTR           P96_OpenScreenTagList(const struct TagItem *tags);
BOOL           P96_CloseScreen(APTR scr);
void           P96_WritePixelArray(struct RenderInfo *ri, UWORD srcX, UWORD srcY,
                                   struct RastPort *rp, UWORD destX, UWORD destY,
                                   UWORD sizeX, UWORD sizeY);
void           P96_ReadPixelArray(struct RenderInfo *ri, UWORD destX, UWORD destY,
                                  struct RastPort *rp, UWORD srcX, UWORD srcY,
                                  UWORD sizeX, UWORD sizeY);
ULONG          P96_WritePixel(struct RastPort *rp, UWORD x, UWORD y, ULONG color);
ULONG          P96_ReadPixel(struct RastPort *rp, UWORD x, UWORD y);
void           P96_RectFill(struct RastPort *rp, UWORD minX, UWORD minY,
                            UWORD maxX, UWORD maxY, ULONG argb);
void           P96_WriteTrueColorData(struct TrueColorInfo *tci, UWORD srcX, UWORD srcY,
                                      struct RastPort *rp, UWORD destX, UWORD destY,
                                      UWORD sizeX, UWORD sizeY);
void           P96_ReadTrueColorData(struct TrueColorInfo *tci, UWORD destX, UWORD destY,
                                     struct RastPort *rp, UWORD srcX, UWORD srcY,
                                     UWORD sizeX, UWORD sizeY);
APTR           P96_PIP_OpenTagList(const struct TagItem *tags);
BOOL           P96_PIP_Close(APTR win);
LONG           P96_PIP_SetTagList(APTR win, const struct TagItem *tags);
LONG           P96_PIP_GetTagList(APTR win, const struct TagItem *tags);
APTR           P96_PIP_GetIMsg(APTR port);
void           P96_PIP_ReplyIMsg(APTR imsg);
LONG           P96_GetRTGDataTagList(const struct TagItem *tags);
LONG           P96_GetBoardDataTagList(ULONG boardNum, const struct TagItem *tags);
ULONG          P96_EncodeColor(RGBFTYPE rgbFormat, ULONG color);

#endif /* AMIGAOS68K_RTG_API_H */
