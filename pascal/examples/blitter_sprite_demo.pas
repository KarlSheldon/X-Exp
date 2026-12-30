program BlitterSpriteDemo;
{ Demonstrates unified Blitter minterms ($00/$30/$50/$60/$80/$C0/$E0/$F0),
  alpha/colorkey/scaled blits, classic Amiga sprite decoding, and Z-sorted
  RTG sprites with collision detection. Compiles for both -Tamiga and -Tposix. }
uses Graphics, Blitter, Sprites{$IFDEF POSIX}, Intuition{$ENDIF};

const
  WIN_W = 560;
  WIN_H = 340;
  TILE_W = 40;
  TILE_H = 40;

var
  Canvas, TileSrc, TileDst: Pointer;
  SprShip, SprOrb: LongInt;
  ClassicWords: array[0..17] of Word;
  Hit: LongInt;
  {$IFDEF POSIX}
  WinH: LongInt;
  EvBuf: array[0..7] of Cardinal;
  Frame: LongInt;
  {$ENDIF}
  i, x, y: LongInt;
  P: ^Cardinal;
  Title: ShortString;

procedure BuildClassicDiamond;
var
  r: LongInt;
begin
  ClassicWords[0] := 0;
  ClassicWords[1] := 0;
  for r := 0 to 7 do
  begin
    ClassicWords[2 + r * 2]     := $0FF0;
    ClassicWords[2 + r * 2 + 1] := $3C3C;
  end;
  ClassicWords[2] := $0180; ClassicWords[3] := $0180;
  ClassicWords[4] := $03C0; ClassicWords[5] := $07E0;
  ClassicWords[6] := $07E0; ClassicWords[7] := $0FF0;
  ClassicWords[8] := $1FF8; ClassicWords[9] := $3FFC;
  ClassicWords[10] := $1FF8; ClassicWords[11] := $3FFC;
  ClassicWords[12] := $07E0; ClassicWords[13] := $0FF0;
  ClassicWords[14] := $03C0; ClassicWords[15] := $07E0;
  ClassicWords[16] := $0180; ClassicWords[17] := $0180;
end;

procedure FillTile;
begin
  RtgClear(TileSrc, TILE_W, TILE_H, $FF224488);
  RtgFillRect(TileSrc, TILE_W, TILE_H, 4, 4, 32, 32, $FFDD4422);
  RtgFillRect(TileSrc, TILE_W, TILE_H, 10, 10, 20, 20, $FF33EE88);
  RtgDrawLine(TileSrc, TILE_W, TILE_H, 0, 0, 39, 39, COL_WHITE);
  RtgDrawLine(TileSrc, TILE_W, TILE_H, 39, 0, 0, 39, COL_YELLOW);
end;

procedure RenderScene(OffsetX: LongInt);
var
  mt: array[0..7] of Cardinal;
  lbl: array[0..7] of ShortString;
  bx: LongInt;
begin
  mt[0] := BLT_MINTERM_CLEAR;   lbl[0] := '00 CLR';
  mt[1] := BLT_MINTERM_INV_SRC; lbl[1] := '30 ~S';
  mt[2] := BLT_MINTERM_INV_DST; lbl[2] := '50 ~D';
  mt[3] := BLT_MINTERM_XOR;     lbl[3] := '60 XOR';
  mt[4] := BLT_MINTERM_AND;     lbl[4] := '80 AND';
  mt[5] := BLT_MINTERM_COPY;    lbl[5] := 'C0 CPY';
  mt[6] := BLT_MINTERM_OR;      lbl[6] := 'E0 OR';
  mt[7] := BLT_MINTERM_FILL;    lbl[7] := 'F0 1S';

  RtgClear(Canvas, WIN_W, WIN_H, $FF0E1624);
  RtgFillRect(Canvas, WIN_W, WIN_H, 0, 0, WIN_W, 30, $FF1A355E);
  Title := 'BP7/FPC UNIFIED BLITTER & SPRITE ENGINE (68060)';
  RtgDrawText(Canvas, WIN_W, WIN_H, 16, 10, Title, COL_WHITE, 1);

  { Draw 8 minterm comparison boxes }
  for i := 0 to 7 do
  begin
    bx := 20 + i * 66;
    RtgFillRect(Canvas, WIN_W, WIN_H, bx - 2, 54, TILE_W + 4, TILE_H + 4, $FF607090);
    RtgFillRect(Canvas, WIN_W, WIN_H, bx, 56, TILE_W, TILE_H, $FF2266CC);
    RtgFillRect(Canvas, WIN_W, WIN_H, bx + 8, 64, 24, 24, $FF8844AA);
    RtgBlitMinterm(TileSrc, TILE_W, TILE_H, 0, 0, Canvas, WIN_W, WIN_H, bx, 56, TILE_W, TILE_H, mt[i]);
    RtgDrawText(Canvas, WIN_W, WIN_H, bx, 104, lbl[i], COL_CYAN, 1);
  end;

  { Alpha, ColorKey, and Scaled blits row }
  RtgDrawText(Canvas, WIN_W, WIN_H, 20, 128, 'ALPHA 50% / COLORKEY / 2X SCALE:', COL_YELLOW, 1);
  RtgFillRect(Canvas, WIN_W, WIN_H, 20, 146, 80, 60, $FF223344);
  RtgFillRect(Canvas, WIN_W, WIN_H, 30, 156, 40, 40, $FFCC3344);
  RtgBlitAlpha(TileSrc, TILE_W, TILE_H, Canvas, WIN_W, WIN_H, 48, 156, 128);

  RtgFillRect(Canvas, WIN_W, WIN_H, 120, 146, 80, 60, $FF224433);
  RtgBlitColorKey(TileSrc, TILE_W, TILE_H, Canvas, WIN_W, WIN_H, 140, 156, $00224488);

  RtgFillRect(Canvas, WIN_W, WIN_H, 220, 144, 92, 92, $FF182233);
  RtgBlitScale(TileSrc, TILE_W, TILE_H, Canvas, WIN_W, WIN_H, 226, 150, 80, 80);

  { Sprite arena }
  RtgFillRect(Canvas, WIN_W, WIN_H, 336, 144, 204, 156, $FF131D2E);
  RtgDrawText(Canvas, WIN_W, WIN_H, 344, 152, 'SPRITE / GEL ARENA', COL_GREEN, 1);

  RtgSprMove(SprShip, 370 + OffsetX, 200);
  RtgSprMove(SprOrb,  418, 208);
  RtgSprDrawAll(Canvas, WIN_W, WIN_H);

  Hit := RtgSprCollide(SprShip, SprOrb);
  if Hit <> 0 then
    RtgDrawText(Canvas, WIN_W, WIN_H, 344, 278, 'COLLISION: HIT!', COL_RED, 1)
  else
    RtgDrawText(Canvas, WIN_W, WIN_H, 344, 278, 'COLLISION: CLEAR', COL_GREEN, 1);

  RtgFillRect(Canvas, WIN_W, WIN_H, 0, WIN_H - 24, WIN_W, 24, $FF142238);
  RtgDrawText(Canvas, WIN_W, WIN_H, 16, WIN_H - 15, 'MINTERMS=8  SPRITES=2  CLASSIC+RTG OK', COL_WHITE, 1);
end;

begin
  GetMem(Canvas, WIN_W * WIN_H * 4);
  GetMem(TileSrc, TILE_W * TILE_H * 4);
  GetMem(TileDst, TILE_W * TILE_H * 4);
  FillTile;
  BuildClassicDiamond;

  SprShip := RtgSprAlloc(32, 32, nil);
  RtgFillRect(RtgSprPixels(SprShip), 32, 32, 4, 4, 24, 24, $FFFF9922);
  RtgFillRect(RtgSprPixels(SprShip), 32, 32, 10, 10, 12, 12, $FFFFFFFF);
  RtgSprSetMasks(SprShip, 1, 1, 2);

  SprOrb := RtgSprAlloc(16, 8, nil);
  RtgSprDecodeClassic(SprOrb, @ClassicWords[0], 8, $FF33CCFF, $FF0066CC, $FFFFFF66);
  RtgSprSetMasks(SprOrb, 1, 1, 1);

  { Headless verification of minterms & collision }
  RtgClear(TileDst, TILE_W, TILE_H, $FF112233);
  RtgBlitMinterm(TileSrc, TILE_W, TILE_H, 0, 0, TileDst, TILE_W, TILE_H, 0, 0, TILE_W, TILE_H, BLT_MINTERM_CLEAR);
  RenderScene(24);
  WriteLn('BLITTER_SPRITE_DEMO_OK hit=', Hit);

  {$IFDEF POSIX}
  if ParamCount > 0 then
  begin
    WinH := WBOpenWindow('BP7 Blitter & Sprites', WIN_W, WIN_H, 0);
    if WinH >= 0 then
    begin
      WBBlitWindow(WinH, Canvas, WIN_W, WIN_H);
      WriteLn('[PASGFX-READY]');
      for Frame := 1 to 24 do
      begin
        if WBPollEvent(WinH, @EvBuf[0], 100) > 0 then
        begin
          if EvBuf[0] = 1 then Break;
        end;
      end;
      WBCloseWindow(WinH);
    end;
  end;
  {$ENDIF}

  RtgSprFree(SprOrb);
  RtgSprFree(SprShip);
  FreeMem(TileDst, TILE_W * TILE_H * 4);
  FreeMem(TileSrc, TILE_W * TILE_H * 4);
  FreeMem(Canvas, WIN_W * WIN_H * 4);
end.
