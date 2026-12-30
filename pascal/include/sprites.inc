{ sprites.inc - Amiga Hardware/Ext Sprite & GEL Constants and Records }
const
  MAX_CLASSIC_SPRITES = 8;
  MAX_EXT_SPRITES     = 32;

  SPR_FLAG_ATTACHED = $0080;
  VSPRITE_FLAG      = $0001;
  SAVEBACK_FLAG     = $0002;
  OVERLAY_FLAG      = $0004;
  MUSTDRAW_FLAG     = $0008;

  SPRITEA_Width         = $81000000;
  SPRITEA_XReplication  = $81000002;
  SPRITEA_YReplication  = $81000004;
  SPRITEA_OutputHeight  = $81000006;
  SPRITEA_Attached      = $81000008;
  SPRITEA_OldDataFormat = $8100000A;

type
  TSimpleSprite = record
    posctldata: Pointer;
    height: Word;
    x: Word;
    y: Word;
    num: Word;
  end;

  TVSprite = record
    NextVSprite: Pointer;
    PrevVSprite: Pointer;
    DrawPath: Pointer;
    ClearPath: Pointer;
    OldY: SmallInt;
    OldX: SmallInt;
    Flags: SmallInt;
    Y: SmallInt;
    X: SmallInt;
    Height: SmallInt;
    Width: SmallInt;
    Depth: SmallInt;
    MeMask: SmallInt;
    HitMask: SmallInt;
    ImageData: Pointer;
    BorderLine: Pointer;
    CollMask: Pointer;
    SprColors: Pointer;
    VSBob: Pointer;
    PlanePick: ShortInt;
    PlaneOnOff: ShortInt;
    VUserExt: SmallInt;
  end;

  TDBufPacket = record
    BufY: SmallInt;
    BufX: SmallInt;
    BufPath: Pointer;
    BufBuffer: Pointer;
  end;

  TBob = record
    Flags: SmallInt;
    SaveBuffer: Pointer;
    ImageShadow: Pointer;
    Before: Pointer;
    After: Pointer;
    BobVSprite: Pointer;
    BobComp: Pointer;
    DBuffer: Pointer;
    BUserExt: SmallInt;
  end;

  TGelsInfo = record
    sprRsrvd: ShortInt;
    Flags: Byte;
    gelHead: Pointer;
    gelTail: Pointer;
    nextLine: Pointer;
    lastColor: Pointer;
    collHandler: Pointer;
    leftmost: SmallInt;
    rightmost: SmallInt;
    topmost: SmallInt;
    bottommost: SmallInt;
    firstBlissObj: Pointer;
    lastBlissObj: Pointer;
  end;

  TAnimComp = record
    Flags: SmallInt;
    Timer: SmallInt;
    TimeSet: SmallInt;
    NextComp: Pointer;
    PrevComp: Pointer;
    NextSeq: Pointer;
    PrevSeq: Pointer;
    AnimCRoutine: Pointer;
    YTrans: SmallInt;
    XTrans: SmallInt;
    HeadOb: Pointer;
    AnimBob: Pointer;
  end;

  TAnimOb = record
    NextOb: Pointer;
    PrevOb: Pointer;
    Clock: SmallInt;
    AnOldY: SmallInt;
    AnOldX: SmallInt;
    AnY: SmallInt;
    AnX: SmallInt;
    YVel: SmallInt;
    XVel: SmallInt;
    YAccel: SmallInt;
    XAccel: SmallInt;
    RingYTrans: SmallInt;
    RingXTrans: SmallInt;
    AnimORoutine: Pointer;
    HeadComp: Pointer;
    AUserExt: SmallInt;
  end;

const
  BOB_SAVEBOB      = $0001;
  BOB_BOBISCOMP    = $0002;
  BOB_BDRAWN       = $0200;
  BOB_BOBSAWAY     = $0400;
  BOB_BOBNIX       = $0800;
  VSF_RTG_ARGB32   = $0080;
  ANFRACSIZE       = 6;
  RINGTRIGGER_FLAG = $0001;
  TOPHIT_FLAG      = $0001;
  BOTTOMHIT_FLAG   = $0002;
  LEFTHIT_FLAG     = $0004;
  RIGHTHIT_FLAG    = $0008;
