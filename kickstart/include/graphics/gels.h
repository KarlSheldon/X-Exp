#ifndef GRAPHICS_GELS_H
#define GRAPHICS_GELS_H
#include "exec/types.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "graphics/view.h"

/* Clean-room AmigaOS 3.1/3.2 GELs (VSprite / Bob / AnimOb / Collision) definitions.
 * Struct field offsets match classic NDK 3.2 layouts on 32-bit big-endian MC68060. */

/* VSprite Flags */
#define SUSERFLAGS      0x00FFU
#define VSPRITE         0x0001U
#define SAVEBACK        0x0002U
#define OVERLAY         0x0004U
#define MUSTDRAW        0x0008U
#define VSF_RTG_ARGB32  0x0080U /* Clean-room extension: ImageData points to ARGB32 pixels */
#define BACKSAVED       0x0100U
#define BOBUPDATE       0x0200U
#define GELGONE         0x0400U
#define VSOVERFLOW      0x0800U
#define VSF_ALPHA_BLEND 0x4000U /* Clean-room extension: per-pixel ARGB32 alpha blending */

/* Bob Flags */
#define BUSERFLAGS      0x00FFU
#define SAVEBOB         0x0001U
#define BOBISCOMP       0x0002U
#define BWAITING        0x0100U
#define BDRAWN          0x0200U
#define BOBSAWAY        0x0400U
#define BOBNIX          0x0800U
#define SAVEPRESERVE    0x1000U
#define OUTSTEP         0x2000U

/* AnimComp / AnimOb Flags & Fixed-Point Shift */
#define ANFRACSIZE      6
#define RINGTRIGGER     0x0001U

/* Boundary Collision Bits (collHandler[0]) */
#define TOPHIT          0x0001U
#define BOTTOMHIT       0x0002U
#define LEFTHIT         0x0004U
#define RIGHTHIT        0x0008U

struct Bob;
struct VSprite;
struct AnimOb;
struct AnimComp;

struct VSprite {
    struct VSprite *NextVSprite; /*  0 */
    struct VSprite *PrevVSprite; /*  4 */
    struct VSprite *DrawPath;    /*  8 */
    struct VSprite *ClearPath;   /* 12 */
    WORD            OldY;        /* 16 */
    WORD            OldX;        /* 18 */
    WORD            Flags;       /* 20 */
    WORD            Y;           /* 22 */
    WORD            X;           /* 24 */
    WORD            Height;      /* 26 */
    WORD            Width;       /* 28 (in 16-bit words) */
    WORD            Depth;       /* 30 */
    WORD            MeMask;      /* 32 */
    WORD            HitMask;     /* 34 */
    WORD           *ImageData;   /* 36 */
    WORD           *BorderLine;  /* 40 */
    WORD           *CollMask;    /* 44 */
    WORD           *SprColors;   /* 48 */
    struct Bob     *VSBob;       /* 52 */
    BYTE            PlanePick;   /* 56 */
    BYTE            PlaneOnOff;  /* 57 */
    WORD            VUserExt;    /* 58 */
};                               /* 60 bytes */

struct DBufPacket {
    WORD            BufY;        /*  0 */
    WORD            BufX;        /*  2 */
    struct VSprite *BufPath;     /*  4 */
    WORD           *BufBuffer;   /*  8 */
};                               /* 12 bytes */

struct Bob {
    WORD               Flags;       /*  0 */
    WORD              *SaveBuffer;  /*  2 */
    WORD              *ImageShadow; /*  6 */
    struct Bob        *Before;      /* 10 */
    struct Bob        *After;       /* 14 */
    struct VSprite    *BobVSprite;  /* 18 */
    struct AnimComp   *BobComp;     /* 22 */
    struct DBufPacket *DBuffer;     /* 26 */
    WORD               BUserExt;    /* 30 */
};                                  /* 32 bytes */

struct collTable {
    void (*collPtrs[16])(struct VSprite *, struct VSprite *);
};

struct GelsInfo {
    BYTE              sprRsrvd;     /*  0 */
    UBYTE             Flags;        /*  1 */
    struct VSprite   *gelHead;      /*  2 */
    struct VSprite   *gelTail;      /*  6 */
    WORD             *nextLine;     /* 10 */
    WORD            **lastColor;    /* 14 */
    struct collTable *collHandler;  /* 18 */
    WORD              leftmost;     /* 22 */
    WORD              rightmost;    /* 24 */
    WORD              topmost;      /* 26 */
    WORD              bottommost;   /* 28 */
    APTR              firstBlissObj;/* 30 */
    APTR              lastBlissObj; /* 34 */
};                                  /* 38 bytes */

struct AnimComp {
    WORD             Flags;        /*  0 */
    WORD             Timer;        /*  2 */
    WORD             TimeSet;      /*  4 */
    struct AnimComp *NextComp;     /*  6 */
    struct AnimComp *PrevComp;     /* 10 */
    struct AnimComp *NextSeq;      /* 14 */
    struct AnimComp *PrevSeq;      /* 18 */
    WORD           (*AnimCRoutine)(struct AnimComp *); /* 22 */
    WORD             YTrans;       /* 26 */
    WORD             XTrans;       /* 28 */
    struct AnimOb   *HeadOb;       /* 30 */
    struct Bob      *AnimBob;      /* 34 */
};                                 /* 38 bytes */

struct AnimOb {
    struct AnimOb   *NextOb;       /*  0 */
    struct AnimOb   *PrevOb;       /*  4 */
    WORD             Clock;        /*  8 */
    WORD             AnOldY;       /* 10 */
    WORD             AnOldX;       /* 12 */
    WORD             AnY;          /* 14 */
    WORD             AnX;          /* 16 */
    WORD             YVel;         /* 18 */
    WORD             XVel;         /* 20 */
    WORD             YAccel;       /* 22 */
    WORD             XAccel;       /* 24 */
    WORD             RingYTrans;   /* 26 */
    WORD             RingXTrans;   /* 28 */
    WORD           (*AnimORoutine)(struct AnimOb *); /* 30 */
    struct AnimComp *HeadComp;     /* 34 */
    WORD             AUserExt;     /* 38 */
};                                 /* 40 bytes */

#define RemBob(b) ((b)->Flags |= (WORD)BOBSAWAY)

/* GELs / BOBs / AnimOb APIs */
void InitGels(APTR head, APTR tail, APTR gelsInfo);
void InitMasks(APTR vSprite);
void AddVSprite(APTR vSprite, struct RastPort *rp);
void RemVSprite(APTR vSprite);
void AddBob(APTR bob, struct RastPort *rp);
void RemIBob(APTR bob, struct RastPort *rp, struct ViewPort *vp);
void SortGList(struct RastPort *rp);
void DrawGList(struct RastPort *rp, struct ViewPort *vp);
void SetCollision(ULONG num, APTR routine, APTR gelsInfo);
void DoCollision(struct RastPort *rp);
void AddAnimOb(APTR anOb, APTR anKey, struct RastPort *rp);
void Animate(APTR anKey, struct RastPort *rp);
BOOL GetGBuffers(APTR anOb, struct RastPort *rp, BOOL dbuf);
void FreeGBuffers(APTR anOb, struct RastPort *rp, BOOL dbuf);
void InitGMasks(APTR anOb);

#endif /* GRAPHICS_GELS_H */
