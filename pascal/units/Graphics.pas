unit Graphics;
interface
uses Exec;

{$I amiga_types.inc}
{$I lvo_offsets.inc}

const
  GRAPHICS_NAME = 'graphics.library';

  { Draw modes }
  JAM1       = 0;
  JAM2       = 1;
  COMPLEMENT = 2;
  INVERSVID  = 4;

  { Common ARGB colors }
  COL_BLACK   = $FF000000;
  COL_WHITE   = $FFFFFFFF;
  COL_RED     = $FFFF3344;
  COL_GREEN   = $FF33EE66;
  COL_BLUE    = $FF3388FF;
  COL_CYAN    = $FF00E0E0;
  COL_MAGENTA = $FFFF44DD;
  COL_YELLOW  = $FFFFEE44;
  COL_ORANGE  = $FFFF9922;
  COL_GRAY    = $FF88909A;
  COL_NAVY    = $FF102040;
  COL_AMIGA   = $FF0055AA;

function  OpenGraphics: Pointer;
procedure CloseGraphics;
function  MakeARGB(A, R, G, B: Byte): Cardinal;

{ Amiga graphics.library RastPort primitives }
procedure SetAPen(RP: Pointer; Pen: Cardinal); external name 'bp7_gfx_set_apen';
procedure SetBPen(RP: Pointer; Pen: Cardinal); external name 'bp7_gfx_set_bpen';
procedure SetDrMd(RP: Pointer; Mode: Cardinal); external name 'bp7_gfx_set_drmd';
procedure GfxMove(RP: Pointer; X, Y: LongInt); external name 'bp7_gfx_move';
procedure GfxDraw(RP: Pointer; X, Y: LongInt); external name 'bp7_gfx_draw';
procedure RectFill(RP: Pointer; XMin, YMin, XMax, YMax: LongInt); external name 'bp7_gfx_rect_fill';
function  WritePixel(RP: Pointer; X, Y: LongInt): LongInt; external name 'bp7_gfx_write_pixel';
function  ReadPixel(RP: Pointer; X, Y: LongInt): LongInt; external name 'bp7_gfx_read_pixel';
procedure GfxText(RP: Pointer; const TextStr: ShortString); external name 'bp7_gfx_text';

{ Portable RTG ARGB Canvas helpers (works on -Tamiga & -Tposix) }
procedure RtgClear(DstBuf: Pointer; W, H: LongInt; ARGB: Cardinal); external name 'bp7_rtg_clear';
procedure RtgFillRect(DstBuf: Pointer; DW, DH, X, Y, RW, RH: LongInt; ARGB: Cardinal); external name 'bp7_rtg_fill_rect';
procedure RtgDrawLine(DstBuf: Pointer; DW, DH, X0, Y0, X1, Y1: LongInt; ARGB: Cardinal); external name 'bp7_rtg_draw_line';
procedure RtgDrawText(DstBuf: Pointer; DW, DH, X, Y: LongInt; const S: ShortString; ARGB: Cardinal; Scale: LongInt); external name 'bp7_rtg_draw_text';

implementation

function OpenGraphics: Pointer; external name 'bp7_gfx_open_base';
procedure CloseGraphics; external name 'bp7_gfx_close_base';

function MakeARGB(A, R, G, B: Byte): Cardinal;
begin
  MakeARGB := (Cardinal(A) shl 24) or (Cardinal(R) shl 16) or (Cardinal(G) shl 8) or Cardinal(B);
end;

end.
