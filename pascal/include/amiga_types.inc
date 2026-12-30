{ amiga_types.inc - Standard AmigaOS 3.2 / MC68060 types & constants for Pascal }
const
  TAG_DONE   = 0;
  TAG_IGNORE = 1;
  TAG_MORE   = 2;
  TAG_SKIP   = 3;
  TAG_USER   = $80000000;

  AMIGA_FALSE = 0;
  AMIGA_TRUE  = 1;

  MEMF_ANY_INC     = $00000000;
  MEMF_PUBLIC_INC  = $00000001;
  MEMF_CHIP_INC    = $00000002;
  MEMF_FAST_INC    = $00000004;
  MEMF_CLEAR_INC   = $00010000;
  MEMF_LARGEST_INC = $00020000;

type
  PAPTR     = Pointer;
  PBSTR     = Cardinal;
  PBPTR     = Cardinal;
  PSTRPTR   = Pointer;
  TAmigaRegs = array[0..13] of Cardinal;

  TTagItem = record
    ti_Tag: Cardinal;
    ti_Data: Cardinal;
  end;

  TAmigaNode = record
    ln_Succ: Pointer;
    ln_Pred: Pointer;
    ln_Type: Byte;
    ln_Pri: ShortInt;
    ln_Name: Pointer;
  end;

  TAmigaList = record
    lh_Head: Pointer;
    lh_Tail: Pointer;
    lh_TailPred: Pointer;
    lh_Type: Byte;
    lh_Pad: Byte;
  end;

  TAmigaPoint = record
    x: Integer;
    y: Integer;
  end;

  TAmigaRect = record
    MinX: Integer;
    MinY: Integer;
    MaxX: Integer;
    MaxY: Integer;
  end;
