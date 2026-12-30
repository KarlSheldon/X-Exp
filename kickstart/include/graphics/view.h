#ifndef GRAPHICS_VIEW_H
#define GRAPHICS_VIEW_H
#include "exec/types.h"
#include "graphics/gfx.h"

struct ColorMap {
    UBYTE Flags;
    UBYTE Type;
    UWORD Count;
    ULONG *ColorTable;   /* ARGB32 entries (clean-room RTG) */
    UBYTE *PenLocked;
};

struct ViewPort {
    struct ViewPort *Next;
    struct ColorMap *ColorMap;
    APTR  DspIns;
    APTR  SprIns;
    APTR  ClrIns;
    APTR  UCopIns;
    WORD  DWidth, DHeight;
    WORD  DxOffset, DyOffset;
    UWORD Modes;
    UBYTE SpritePriorities;
    UBYTE ExtendedModes;
    APTR  RasInfo;
};

/* Classic Amiga ViewPort->Modes / DisplayID key bits */
#define V_LACE            0x0004U
#define V_SUPERHIRES      0x0020U
#define V_EXTRA_HALFBRITE 0x0080U
#define V_DUALPF          0x0400U
#define V_HAM             0x0800U
#define V_SPRITES         0x4000U
#define V_HIRES           0x8000U

struct RasInfo {
    struct RasInfo *Next;
    struct BitMap  *BitMap;
    WORD            RxOffset, RyOffset;
};

struct View {
    APTR             LOFCprList;
    APTR             SHFCprList;
    WORD             DyOffset, DxOffset;
    UWORD            Modes;
    struct ViewPort *ViewPort;
};

struct DBufInfo {
    APTR  dbi_Link1;
    ULONG dbi_Count1;
    UBYTE dbi_SafeMessage[20];
    APTR  dbi_UserData1;
    APTR  dbi_Link2;
    ULONG dbi_Count2;
    UBYTE dbi_DispMessage[20];
    APTR  dbi_UserData2;
    ULONG dbi_MatchLong;
    APTR  dbi_CopPtr1;
    APTR  dbi_CopPtr2;
    APTR  dbi_CopPtr3;
    UWORD dbi_BeamPos1;
    UWORD dbi_BeamPos2;
};

struct SimpleSprite {
    UWORD *posctldata;
    UWORD  height;
    UWORD  x, y;
    UWORD  num;
};

struct ExtSprite {
    struct SimpleSprite es_SimpleSprite;
    UWORD               es_wordwidth;
    UWORD               es_flags;
};

/* AllocSpriteDataA tags (AmigaOS 3.x NDK exact values) */
#define SPRITEA_Width          0x81000000U
#define SPRITEA_XReplication   0x81000002U
#define SPRITEA_YReplication   0x81000004U
#define SPRITEA_OutputHeight   0x81000006U
#define SPRITEA_Attached       0x81000008U
#define SPRITEA_OldDataFormat  0x8100000AU

/* GetExtSpriteA tags (AmigaOS 3.x NDK exact values) */
#define GSTAG_SPRITE_NUM       0x82000020U
#define GSTAG_ATTACHED         0x82000022U
#define GSTAG_SOFTSPRITE       0x82000024U
#define GSTAG_SCANNED          0x82000026U

struct ColorMap *GetColorMap(LONG entries);
void FreeColorMap(struct ColorMap *cm);
void SetRGB32(struct ViewPort *vp, ULONG n, ULONG r, ULONG g, ULONG b);
void GetRGB32(const struct ColorMap *cm, ULONG firstcolor, ULONG ncolors, ULONG *table);
LONG ObtainBestPenA(struct ColorMap *cm, ULONG r, ULONG g, ULONG b, const struct TagItem *tags);
void ReleasePen(struct ColorMap *cm, ULONG n);

#endif
