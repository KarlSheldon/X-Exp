#ifndef GRAPHICS_LAYERS_H
#define GRAPHICS_LAYERS_H
#include "exec/types.h"
#include "graphics/clip.h"

struct Layer_Info *NewLayerInfo(void);
void DisposeLayerInfo(struct Layer_Info *li);
struct Layer *CreateUpfrontLayer(struct Layer_Info *li, struct BitMap *bm, LONG x0, LONG y0, LONG x1, LONG y1, LONG flags, struct BitMap *bm2);
struct Layer *CreateBehindLayer(struct Layer_Info *li, struct BitMap *bm, LONG x0, LONG y0, LONG x1, LONG y1, LONG flags, struct BitMap *bm2);
BOOL DeleteLayer(LONG dummy, struct Layer *layer);
BOOL UpfrontLayer(LONG dummy, struct Layer *layer);
BOOL BehindLayer(LONG dummy, struct Layer *layer);
BOOL MoveLayer(LONG dummy, struct Layer *layer, LONG dx, LONG dy);
BOOL SizeLayer(LONG dummy, struct Layer *layer, LONG dx, LONG dy);
BOOL MoveSizeLayer(struct Layer *layer, LONG dx, LONG dy, LONG dw, LONG dh);
void ScrollLayer(LONG dummy, struct Layer *layer, LONG dx, LONG dy);
struct Layer *WhichLayer(struct Layer_Info *li, LONG x, LONG y);
void LockLayer(LONG dummy, struct Layer *layer);
void UnlockLayer(struct Layer *layer);
void LockLayerRom(struct Layer *layer);
void UnlockLayerRom(struct Layer *layer);
void LockLayers(struct Layer_Info *li);
void UnlockLayers(struct Layer_Info *li);
BOOL BeginUpdate(struct Layer *layer);
void EndUpdate(struct Layer *layer, BOOL flag);
struct Region *InstallClipRegion(struct Layer *layer, struct Region *region);
void Layer_RebuildClipRects(struct Layer_Info *li);
BOOL Layer_PointVisible(const struct Layer *layer, LONG x, LONG y);

#endif
