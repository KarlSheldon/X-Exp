#ifndef CLIB_CYBERGRAPHICS_PROTOS_H
#define CLIB_CYBERGRAPHICS_PROTOS_H

/*
** $VER: cybergraphics_protos.h 52.0 (29.12.2026)
** Clean-room C prototypes for cybergraphics.library v41-v52
*/

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef EXEC_LISTS_H
#include <exec/lists.h>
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
#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif
#ifndef UTILITY_HOOKS_H
#include <utility/hooks.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

BOOL IsCyberModeID(ULONG displayID);
ULONG BestCModeIDTagList(struct TagItem *bestModeIDTags);
ULONG BestCModeIDTags(Tag tag1, ...);
ULONG CModeRequestTagList(APTR modeRequest, struct TagItem *modeRequestTags);
ULONG CModeRequestTags(APTR modeRequest, Tag tag1, ...);
struct List *AllocCModeListTagList(struct TagItem *modeListTags);
struct List *AllocCModeListTags(Tag tag1, ...);
VOID FreeCModeList(struct List *modeList);
LONG ScalePixelArray(APTR srcRect, UWORD srcW, UWORD srcH, UWORD srcMod,
                     struct RastPort *rp, UWORD destX, UWORD destY,
                     UWORD destW, UWORD destH, UBYTE srcFormat);
ULONG GetCyberMapAttr(struct BitMap *cyberGfxBitmap, ULONG cyberAttrTag);
ULONG GetCyberIDAttr(ULONG cyberIDAttr, ULONG cyberDisplayModeID);
ULONG ReadRGBPixel(struct RastPort *rp, UWORD x, UWORD y);
LONG WriteRGBPixel(struct RastPort *rp, UWORD x, UWORD y, ULONG argb);
ULONG ReadPixelArray(APTR destRect, UWORD destX, UWORD destY, UWORD destMod,
                     struct RastPort *rp, UWORD srcX, UWORD srcY,
                     UWORD sizeX, UWORD sizeY, UBYTE destFormat);
ULONG WritePixelArray(APTR srcRect, UWORD srcX, UWORD srcY, UWORD srcMod,
                      struct RastPort *rp, UWORD destX, UWORD destY,
                      UWORD sizeX, UWORD sizeY, UBYTE srcFormat);
ULONG MovePixelArray(UWORD srcX, UWORD srcY, struct RastPort *rp,
                     UWORD destX, UWORD destY, UWORD sizeX, UWORD sizeY);
ULONG InvertPixelArray(struct RastPort *rp, UWORD destX, UWORD destY,
                       UWORD sizeX, UWORD sizeY);
ULONG FillPixelArray(struct RastPort *rp, UWORD destX, UWORD destY,
                     UWORD sizeX, UWORD sizeY, ULONG argb);
VOID DoCDrawMethodTagList(struct Hook *hook, struct RastPort *rp, struct TagItem *tags);
VOID DoCDrawMethodTags(struct Hook *hook, struct RastPort *rp, Tag tag1, ...);
VOID CVideoCtrlTagList(struct ViewPort *vp, struct TagItem *tags);
VOID CVideoCtrlTags(struct ViewPort *vp, Tag tag1, ...);
APTR LockBitMapTagList(APTR bm, struct TagItem *tags);
APTR LockBitMapTags(APTR bm, Tag tag1, ...);
VOID UnLockBitMap(APTR handle);
VOID UnLockBitMapTagList(APTR handle, struct TagItem *tags);
VOID UnLockBitMapTags(APTR handle, Tag tag1, ...);
ULONG ExtractColor(struct RastPort *rp, struct BitMap *bm, ULONG colour,
                   ULONG srcX, ULONG srcY, ULONG width, ULONG height);
ULONG WriteLUTPixelArray(APTR srcRect, UWORD srcX, UWORD srcY, UWORD srcMod,
                         struct RastPort *rp, APTR colorTab,
                         UWORD destX, UWORD destY, UWORD sizeX, UWORD sizeY,
                         UBYTE ctabFmt);

/* V43-V52 extended functions */
ULONG WritePixelArrayAlpha(APTR srcRect, UWORD srcX, UWORD srcY, UWORD srcMod,
                           struct RastPort *rp, UWORD destX, UWORD destY,
                           UWORD sizeX, UWORD sizeY, ULONG globalAlpha);
VOID BltTemplateAlpha(UBYTE *srcTemplate, LONG srcX, LONG srcMod,
                      struct RastPort *rp, LONG destX, LONG destY,
                      LONG sizeX, LONG sizeY);
VOID ProcessPixelArray(struct RastPort *rp, ULONG destX, ULONG destY,
                       ULONG sizeX, ULONG sizeY, ULONG operation,
                       LONG value, struct TagItem *tags);
VOID ProcessPixelArrayTags(struct RastPort *rp, ULONG destX, ULONG destY,
                           ULONG sizeX, ULONG sizeY, ULONG operation,
                           LONG value, Tag tag1, ...);
ULONG BltBitMapAlpha(struct BitMap *srcBM, WORD srcX, WORD srcY,
                     struct BitMap *dstBM, WORD dstX, WORD dstY,
                     WORD sizeX, WORD sizeY, struct TagItem *tags);
ULONG BltBitMapAlphaTags(struct BitMap *srcBM, WORD srcX, WORD srcY,
                         struct BitMap *dstBM, WORD dstX, WORD dstY,
                         WORD sizeX, WORD sizeY, Tag tag1, ...);
ULONG BltBitMapRastPortAlpha(struct BitMap *srcBM, WORD srcX, WORD srcY,
                             struct RastPort *dstRP, WORD dstX, WORD dstY,
                             WORD sizeX, WORD sizeY, struct TagItem *tags);
ULONG BltBitMapRastPortAlphaTags(struct BitMap *srcBM, WORD srcX, WORD srcY,
                                 struct RastPort *dstRP, WORD dstX, WORD dstY,
                                 WORD sizeX, WORD sizeY, Tag tag1, ...);
LONG ScalePixelArrayAlpha(APTR srcRect, UWORD srcW, UWORD srcH, UWORD srcMod,
                          struct RastPort *rp, UWORD destX, UWORD destY,
                          UWORD destW, UWORD destH, ULONG globalAlpha);
LONG ScaleMapRastPortAlpha(struct BitMap *srcBM, ULONG srcX, ULONG srcY,
                           ULONG srcW, ULONG srcH, struct RastPort *rp,
                           ULONG destX, ULONG destY, ULONG destW, ULONG destH,
                           struct TagItem *tags);
LONG ScaleMapRastPortAlphaTags(struct BitMap *srcBM, ULONG srcX, ULONG srcY,
                               ULONG srcW, ULONG srcH, struct RastPort *rp,
                               ULONG destX, ULONG destY, ULONG destW, ULONG destH,
                               Tag tag1, ...);

#ifdef __cplusplus
}
#endif

#endif /* CLIB_CYBERGRAPHICS_PROTOS_H */
