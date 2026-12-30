#ifndef GRAPHICS_GELS_H
#define GRAPHICS_GELS_H
#include <exec/types.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <graphics/view.h>

/* Clean-room AmigaOS 3.1/3.2 GELs (VSprite / Bob / AnimOb / Collision) definitions.
 * Matches classic NDK 3.2 offsets on 32-bit MC68060, plus VSF_RTG_ARGB32 extension. */

#define SUSERFLAGS      0x00FFU
#define VSPRITE         0x0001U
#define SAVEBACK        0x0002U
#define OVERLAY         0x0004U
#define MUSTDRAW        0x0008U
#define VSF_RTG_ARGB32  0x0080U
#define BACKSAVED       0x0100U
#define BOBUPDATE       0x0200U
#define GELGONE         0x0400U
#define VSOVERFLOW      0x0800U

#define BUSERFLAGS      0x00FFU
#define SAVEBOB         0x0001U
#define BOBISCOMP       0x0002U
#define BWAITING        0x0100U
#define BDRAWN          0x0200U
#define BOBSAWAY        0x0400U
#define BOBNIX          0x0800U
#define SAVEPRESERVE    0x1000U
#define OUTSTEP         0x2000U

#define ANFRACSIZE      6
#define RINGTRIGGER     0x0001U

#define TOPHIT          0x0001U
#define BOTTOMHIT       0x0002U
#define LEFTHIT         0x0004U
#define RIGHTHIT        0x0008U

struct Bob;
struct VSprite;
struct AnimOb;
struct AnimComp;

struct VSprite {
    struct VSprite *NextVSprite;
    struct VSprite *PrevVSprite;
    struct VSprite *DrawPath;
    struct VSprite *ClearPath;
    WORD            OldY;
    WORD            OldX;
    WORD            Flags;
    WORD            Y;
    WORD            X;
    WORD            Height;
    WORD            Width;
    WORD            Depth;
    WORD            MeMask;
    WORD            HitMask;
    WORD           *ImageData;
    WORD           *BorderLine;
    WORD           *CollMask;
    WORD           *SprColors;
    struct Bob     *VSBob;
    BYTE            PlanePick;
    BYTE            PlaneOnOff;
    WORD            VUserExt;
};

struct DBufPacket {
    WORD            BufY;
    WORD            BufX;
    struct VSprite *BufPath;
    WORD           *BufBuffer;
};

struct Bob {
    WORD               Flags;
    WORD              *SaveBuffer;
    WORD              *ImageShadow;
    struct Bob        *Before;
    struct Bob        *After;
    struct VSprite    *BobVSprite;
    struct AnimComp   *BobComp;
    struct DBufPacket *DBuffer;
    WORD               BUserExt;
};

struct collTable {
    void (*collPtrs[16])(struct VSprite *, struct VSprite *);
};

/* struct GelsInfo is defined in <graphics/rastport.h> */

struct AnimComp {
    WORD             Flags;
    WORD             Timer;
    WORD             TimeSet;
    struct AnimComp *NextComp;
    struct AnimComp *PrevComp;
    struct AnimComp *NextSeq;
    struct AnimComp *PrevSeq;
    WORD           (*AnimCRoutine)(struct AnimComp *);
    WORD             YTrans;
    WORD             XTrans;
    struct AnimOb   *HeadOb;
    struct Bob      *AnimBob;
};

struct AnimOb {
    struct AnimOb   *NextOb;
    struct AnimOb   *PrevOb;
    WORD             Clock;
    WORD             AnOldY;
    WORD             AnOldX;
    WORD             AnY;
    WORD             AnX;
    WORD             YVel;
    WORD             XVel;
    WORD             YAccel;
    WORD             XAccel;
    WORD             RingYTrans;
    WORD             RingXTrans;
    WORD           (*AnimORoutine)(struct AnimOb *);
    struct AnimComp *HeadComp;
    WORD             AUserExt;
};

#define RemBob(b) ((b)->Flags |= (WORD)BOBSAWAY)

#endif /* GRAPHICS_GELS_H */
