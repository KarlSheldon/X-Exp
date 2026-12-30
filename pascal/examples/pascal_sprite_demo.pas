program PascalSpriteDemo;
{ Genuine Borland/Free Pascal Sprite & Blitter Demo for AmI x64 v0.7.
  Demonstrates 4 classic 2-bitplane Amiga sprites (RtgSprDecodeClassic),
  4 RTG multi-color saucer/orb sprites (Gfx2D DrawCircle), live Z-sorted
  compositing, hardware/RTG collision detection, and Blitter minterm/alpha/scale.
  Compiles cleanly for BOTH bpc -Tamiga (AmigaDOS Hunk) and -Tposix (ELF32). }
uses Graphics, Gfx2D, Blitter, Sprites{$IFDEF POSIX}, Intuition{$ENDIF};

const
  WIN_W = 560;
  WIN_H = 360;
  ARENA_TOP = 34;
  ARENA_BOT = 290;
  NUM_SPR = 8;

var
  Canvas, BgBuf, TileSrc: Pointer;
  GpuInfo: TGfxGPUInfo;
  GpuName: ShortString;
  SinTab: array[0..63] of LongInt;
  SprIds: array[0..7] of LongInt;
  SprShipWords: array[0..17] of Word;
  SprDiamWords: array[0..17] of Word;
  PlayerX, PlayerY: LongInt;
  TotalHits, CurHit: LongInt;
  Tick, Frames, i: LongInt;
  Paused: Boolean;
  P: Pointer;
  {$IFDEF POSIX}
  WinH, EvRc, TargetFrames: LongInt;
  EvBuf: array[0..7] of Cardinal;
  QuitFlag: Boolean;
  KeyCh: Cardinal;
  {$ENDIF}

procedure InitSinTab;
begin
  SinTab[0]  :=    0; SinTab[1]  :=   10; SinTab[2]  :=   20; SinTab[3]  :=   29;
  SinTab[4]  :=   38; SinTab[5]  :=   47; SinTab[6]  :=   56; SinTab[7]  :=   63;
  SinTab[8]  :=   71; SinTab[9]  :=   77; SinTab[10] :=   83; SinTab[11] :=   88;
  SinTab[12] :=   92; SinTab[13] :=   96; SinTab[14] :=   98; SinTab[15] :=  100;
  SinTab[16] :=  100; SinTab[17] :=  100; SinTab[18] :=   98; SinTab[19] :=   96;
  SinTab[20] :=   92; SinTab[21] :=   88; SinTab[22] :=   83; SinTab[23] :=   77;
  SinTab[24] :=   71; SinTab[25] :=   63; SinTab[26] :=   56; SinTab[27] :=   47;
  SinTab[28] :=   38; SinTab[29] :=   29; SinTab[30] :=   20; SinTab[31] :=   10;
  SinTab[32] :=    0; SinTab[33] :=  -10; SinTab[34] :=  -20; SinTab[35] :=  -29;
  SinTab[36] :=  -38; SinTab[37] :=  -47; SinTab[38] :=  -56; SinTab[39] :=  -63;
  SinTab[40] :=  -71; SinTab[41] :=  -77; SinTab[42] :=  -83; SinTab[43] :=  -88;
  SinTab[44] :=  -92; SinTab[45] :=  -96; SinTab[46] :=  -98; SinTab[47] := -100;
  SinTab[48] := -100; SinTab[49] := -100; SinTab[50] :=  -98; SinTab[51] :=  -96;
  SinTab[52] :=  -92; SinTab[53] :=  -88; SinTab[54] :=  -83; SinTab[55] :=  -77;
  SinTab[56] :=  -71; SinTab[57] :=  -63; SinTab[58] :=  -56; SinTab[59] :=  -47;
  SinTab[60] :=  -38; SinTab[61] :=  -29; SinTab[62] :=  -20; SinTab[63] :=  -10;
end;

procedure BuildClassicPatterns;
begin
  { Classic Amiga 2-bitplane spaceship sprite (8 rows + 2 control words) }
  SprShipWords[0] := 0; SprShipWords[1] := 0;
  SprShipWords[2] := $0180; SprShipWords[3] := $0000;
  SprShipWords[4] := $03C0; SprShipWords[5] := $0180;
  SprShipWords[6] := $07E0; SprShipWords[7] := $03C0;
  SprShipWords[8] := $0FF0; SprShipWords[9] := $0660;
  SprShipWords[10] := $3FFC; SprShipWords[11] := $0FF0;
  SprShipWords[12] := $7FFE; SprShipWords[13] := $1818;
  SprShipWords[14] := $3FFC; SprShipWords[15] := $07E0;
  SprShipWords[16] := $0C30; SprShipWords[17] := $0000;

  { Classic Amiga 2-bitplane diamond/beacon sprite }
  SprDiamWords[0] := 0; SprDiamWords[1] := 0;
  SprDiamWords[2] := $0180; SprDiamWords[3] := $0180;
  SprDiamWords[4] := $03C0; SprDiamWords[5] := $07E0;
  SprDiamWords[6] := $07E0; SprDiamWords[7] := $0FF0;
  SprDiamWords[8] := $1FF8; SprDiamWords[9] := $3FFC;
  SprDiamWords[10] := $1FF8; SprDiamWords[11] := $3FFC;
  SprDiamWords[12] := $07E0; SprDiamWords[13] := $0FF0;
  SprDiamWords[14] := $03C0; SprDiamWords[15] := $07E0;
  SprDiamWords[16] := $0180; SprDiamWords[17] := $0180;
end;

procedure BuildTile;
begin
  RtgClear(TileSrc, 36, 26, $FF142848);
  RtgFillRect(TileSrc, 36, 26, 2, 2, 32, 22, $FF2874C8);
  RtgFillRect(TileSrc, 36, 26, 8, 6, 20, 14, $FF44E899);
  RtgDrawLine(TileSrc, 36, 26, 0, 0, 35, 25, COL_WHITE);
  RtgDrawLine(TileSrc, 36, 26, 35, 0, 0, 25, COL_YELLOW);
end;

procedure BuildBackdrop;
var
  k, sx: LongInt;
begin
  { Pre-render gradient sky, perspective grid, HUD banner & blitter comparison strip once }
  FillGradientRect(BgBuf, WIN_W, WIN_H, 0, ARENA_TOP, WIN_W, ARENA_BOT - ARENA_TOP,
                   $FF091224, $FF12284A, 1);
  for k := 0 to 13 do
  begin
    sx := k * 44;
    RtgDrawLine(BgBuf, WIN_W, WIN_H, sx, 224, (sx - 280) * 2 + 280, ARENA_BOT - 1, $FF1E4C78);
  end;
  RtgDrawLine(BgBuf, WIN_W, WIN_H, 0, 224, WIN_W - 1, 224, $FF33AACC);
  RtgDrawLine(BgBuf, WIN_W, WIN_H, 0, 240, WIN_W - 1, 240, $FF226688);
  RtgDrawLine(BgBuf, WIN_W, WIN_H, 0, 262, WIN_W - 1, 262, $FF225577);

  { Top HUD banner }
  RtgFillRect(BgBuf, WIN_W, WIN_H, 0, 0, WIN_W, ARENA_TOP, $FF162C50);
  RtgFillRect(BgBuf, WIN_W, WIN_H, 0, ARENA_TOP - 2, WIN_W, 2, $FF44DDFF);
  RtgDrawText(BgBuf, WIN_W, WIN_H, 10, 7, 'AI XBENCH PASCAL SPRITE ENGINE (BP7/FPC)', COL_WHITE, 1);
  RtgDrawText(BgBuf, WIN_W, WIN_H, 10, 20, GpuName, $FF88FFBB, 1);

  { Bottom Blitter strip }
  RtgFillRect(BgBuf, WIN_W, WIN_H, 0, ARENA_BOT, WIN_W, WIN_H - ARENA_BOT, $FF121C2C);
  RtgFillRect(BgBuf, WIN_W, WIN_H, 0, ARENA_BOT, WIN_W, 2, $FF35507A);
  RtgBlitMinterm(TileSrc, 36, 26, 0, 0, BgBuf, WIN_W, WIN_H, 12, 298, 36, 26, BLT_MINTERM_COPY);
  RtgBlitMinterm(TileSrc, 36, 26, 0, 0, BgBuf, WIN_W, WIN_H, 58, 298, 36, 26, BLT_MINTERM_XOR);
  RtgBlitMinterm(TileSrc, 36, 26, 0, 0, BgBuf, WIN_W, WIN_H, 104, 298, 36, 26, BLT_MINTERM_INV_SRC);
  RtgBlitAlpha(TileSrc, 36, 26, BgBuf, WIN_W, WIN_H, 150, 298, 160);
  RtgBlitScale(TileSrc, 36, 26, BgBuf, WIN_W, WIN_H, 198, 298, 72, 26);
  RtgDrawText(BgBuf, WIN_W, WIN_H, 286, 304, '4 Classic + 4 RTG Gfx2D Sprites', $FFE0E8F8, 1);
  RtgDrawText(BgBuf, WIN_W, WIN_H, 286, 317, 'Blitter: CPY XOR INV ALPHA 2X', $FF88CCFF, 1);
  RtgDrawText(BgBuf, WIN_W, WIN_H, 12, 340, 'Click:Move Ship   Space:Pause   ESC/Q:Quit', $FFFFDD66, 1);
end;

procedure BuildSprites;
var
  k: LongInt;
begin
  { Slots 0..3: Classic Amiga 2-bitplane sprites decoded to RTG }
  for k := 0 to 3 do
  begin
    SprIds[k] := RtgSprAlloc(16, 8, nil);
    RtgSprSetMasks(SprIds[k], 1, 1, k + 1);
    RtgSprSetActive(SprIds[k], True);
    if k = 0 then
      RtgSprDecodeClassic(SprIds[k], @SprShipWords[0], 8, $FF44EEFF, $FF2288FF, $FFFFFFFF)
    else if k = 1 then
      RtgSprDecodeClassic(SprIds[k], @SprDiamWords[0], 8, $FFFFDD44, $FFFF8822, $FFFFFFFF)
    else if k = 2 then
      RtgSprDecodeClassic(SprIds[k], @SprDiamWords[0], 8, $FFFF55DD, $FF9922CC, $FFFFFFFF)
    else
      RtgSprDecodeClassic(SprIds[k], @SprDiamWords[0], 8, $FF44FF99, $FF119955, $FFFFFFFF);
  end;

  { Slots 4..7: 28x28 RTG multi-color orb/saucer sprites drawn with Gfx2D }
  for k := 4 to 7 do
  begin
    SprIds[k] := RtgSprAlloc(28, 28, nil);
    RtgSprSetMasks(SprIds[k], 1, 1, k + 1);
    RtgSprSetActive(SprIds[k], True);
    P := RtgSprPixels(SprIds[k]);
    if P <> nil then
    begin
      RtgClear(P, 28, 28, $00000000);
      if k = 4 then
      begin
        DrawCircle(P, 28, 28, 14, 14, 12, $FFDD3355, 1);
        DrawCircle(P, 28, 28, 11, 10, 4, $FFFFCCAA, 1);
      end
      else if k = 5 then
      begin
        DrawCircle(P, 28, 28, 14, 14, 12, $FF2288EE, 1);
        DrawCircle(P, 28, 28, 11, 10, 4, $FFCCEEFF, 1);
      end
      else if k = 6 then
      begin
        DrawCircle(P, 28, 28, 14, 14, 12, $FF22CC77, 1);
        RtgFillRect(P, 28, 28, 6, 12, 16, 4, $FFDDFFEE);
      end
      else
      begin
        DrawCircle(P, 28, 28, 14, 14, 12, $FFFFAA22, 1);
        DrawCircle(P, 28, 28, 14, 14, 6, $FFFFFF99, 1);
      end;
    end;
  end;
end;

procedure RenderFrame(Step: LongInt);
var
  k, ang, ox, oy, sx, sy: LongInt;
begin
  { Fast copy of pre-rendered sky/grid/HUD/blitter backdrop }
  RtgBlitMinterm(BgBuf, WIN_W, WIN_H, 0, 0, Canvas, WIN_W, WIN_H, 0, 0, WIN_W, WIN_H, BLT_MINTERM_COPY);

  { Deterministic animated starfield }
  for k := 0 to 23 do
  begin
    sx := ((k * 97 + Step * ((k and 3) + 1)) mod (WIN_W - 4)) + 2;
    sy := ARENA_TOP + 8 + ((k * 53) mod 180);
    RtgFillRect(Canvas, WIN_W, WIN_H, sx, sy, 2, 2, $FFCCE4FF);
  end;

  { Animate 8 sprites (player ship + 3 classic + 4 RTG orbs) }
  RtgSprMove(SprIds[0], PlayerX, PlayerY);
  for k := 1 to 3 do
  begin
    ang := (Step * 2 + k * 21) and 63;
    ox := 280 + (SinTab[ang] * 180) div 100;
    oy := 125 + (SinTab[(ang + 16) and 63] * 60) div 100;
    RtgSprMove(SprIds[k], ox, oy);
  end;
  for k := 4 to 7 do
  begin
    ang := (Step + (k - 4) * 16) and 63;
    ox := 280 + (SinTab[(ang + 16) and 63] * 140) div 100;
    oy := 162 + (SinTab[(ang * 2) and 63] * 68) div 100;
    RtgSprMove(SprIds[k], ox, oy);
  end;

  RtgSprDrawAll(Canvas, WIN_W, WIN_H);

  { Check collisions between player ship and orbiting sprites }
  CurHit := 0;
  for k := 1 to 7 do
  begin
    if RtgSprCollide(SprIds[0], SprIds[k]) <> 0 then
    begin
      CurHit := 1;
      TotalHits := TotalHits + 1;
    end;
  end;
  if CurHit <> 0 then
    RtgDrawText(Canvas, WIN_W, WIN_H, 412, 44, 'COLLISION: HIT!', $FFFF6666, 1)
  else
    RtgDrawText(Canvas, WIN_W, WIN_H, 412, 44, 'COLLISION: CLEAR', $FF66FF99, 1);
end;

begin
  InitSinTab;
  BuildClassicPatterns;
  PlayerX := 260;
  PlayerY := 148;
  TotalHits := 0;
  CurHit := 0;
  Tick := 0;
  Frames := 0;
  Paused := False;

  GpuName := 'GPU: ';
  GetGfxGPUInfo(GpuInfo);
  i := 0;
  while (i < 46) and (GpuInfo.Name[i] <> #0) do
  begin
    GpuName := GpuName + GpuInfo.Name[i];
    i := i + 1;
  end;
  if i = 0 then GpuName := 'GPU: UEFI GOP RTG';

  GetMem(Canvas, WIN_W * WIN_H * 4);
  GetMem(BgBuf, WIN_W * WIN_H * 4);
  GetMem(TileSrc, 36 * 26 * 4);
  BuildTile;
  BuildBackdrop;
  BuildSprites;

  {$IFDEF POSIX}
  TargetFrames := 0;
  if ParamCount > 0 then TargetFrames := 24;
  WinH := WBOpenWindow('Pascal Sprite & Blitter Demo', WIN_W, WIN_H, 0);
  if WinH >= 0 then
  begin
    RenderFrame(Tick);
    WBBlitWindow(WinH, Canvas, WIN_W, WIN_H);
    QuitFlag := False;
    while not QuitFlag do
    begin
      EvRc := WBPollEvent(WinH, @EvBuf[0], 20);
      if EvRc < 0 then Break;
      while EvRc > 0 do
      begin
        if EvBuf[0] = WB_EV_CLOSE then
          QuitFlag := True
        else if EvBuf[0] = WB_EV_MOUSE_DOWN then
        begin
          PlayerX := LongInt(EvBuf[1]) - 8;
          PlayerY := LongInt(EvBuf[2]) - 4;
          if PlayerY < ARENA_TOP + 4 then PlayerY := ARENA_TOP + 4;
          if PlayerY > ARENA_BOT - 18 then PlayerY := ARENA_BOT - 18;
        end
        else if EvBuf[0] = WB_EV_KEY then
        begin
          KeyCh := EvBuf[3] and $FF;
          if (KeyCh = 27) or (KeyCh = 113) or (KeyCh = 81) then
            QuitFlag := True
          else if KeyCh = 32 then
            Paused := not Paused;
        end;
        if QuitFlag then Break;
        EvRc := WBPollEvent(WinH, @EvBuf[0], 0);
      end;
      if QuitFlag then Break;
      if not Paused then
      begin
        Tick := Tick + 1;
        Frames := Frames + 1;
        RenderFrame(Tick);
        WBBlitWindow(WinH, Canvas, WIN_W, WIN_H);
        if (TargetFrames > 0) and (Frames >= TargetFrames) then Break;
      end;
    end;
    WBCloseWindow(WinH);
  end;
  WriteLn('PASCAL_SPRITES_OK mode=POSIX frames=', Frames, ' sprites=', NUM_SPR, ' hits=', TotalHits);
  {$ELSE}
  for i := 1 to 8 do
  begin
    Tick := i;
    Frames := i;
    RenderFrame(Tick);
  end;
  WriteLn('PASCAL_SPRITES_OK mode=HUNK frames=', Frames, ' sprites=', NUM_SPR, ' hits=', TotalHits);
  {$ENDIF}

  for i := 0 to 7 do RtgSprFree(SprIds[i]);
  FreeMem(TileSrc, 36 * 26 * 4);
  FreeMem(BgBuf, WIN_W * WIN_H * 4);
  FreeMem(Canvas, WIN_W * WIN_H * 4);
end.
