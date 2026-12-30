{ blitter.inc - Unified Amiga Blitter Minterm Constants (Planar & RTG) }
const
  BLT_MINTERM_CLEAR   = $00;  { D = 0 }
  BLT_MINTERM_INV_SRC = $30;  { D = ~S }
  BLT_MINTERM_INV_DST = $50;  { D = ~D }
  BLT_MINTERM_XOR     = $60;  { D = S xor D }
  BLT_MINTERM_AND     = $80;  { D = S and D }
  BLT_MINTERM_COPY    = $C0;  { D = S }
  BLT_MINTERM_OR      = $E0;  { D = S or D (cookie-cut on transparent pen/alpha) }
  BLT_MINTERM_FILL    = $F0;  { D = 1 (all ones / white) }

  { Draw modes (SetDrMd) }
  GFX_JAM1       = 0;
  GFX_JAM2       = 1;
  GFX_COMPLEMENT = 2;
  GFX_INVERSVID  = 4;

  { BlitNode flags }
  BLT_CLEANME    = $40;

  { GPU Hardware Capability Flags }
  GPU_CAP_WC_VRAM      = $00000001;
  GPU_CAP_HW_2D_BLIT   = $00000002;
  GPU_CAP_HW_2D_FILL   = $00000004;
  GPU_CAP_HW_VSYNC     = $00000008;
  GPU_CAP_FAST_BE_BLIT = $00000010;
  GPU_CAP_INTEL_BCS    = $00000020;
  GPU_CAP_AMD_SDMA     = $00000040;
  GPU_CAP_NVIDIA_NV2D  = $00000080;

type
  TGfxGPUInfo = record
    VendorId: Word;
    DeviceId: Word;
    Caps: Cardinal;
    VramMB: Cardinal;
    Name: array[0..63] of Char;
  end;

  TBlitNode = record
    ln_Succ: Pointer;
    fn: Pointer;
    stat: Byte;
    pad: Byte;
    blitsize: Word;
    beamsync: Word;
    cleanup: Pointer;
  end;
