program BobsBlitterGpuDemo;
{ Demonstrates AmigaOS 3.1/3.2 BOBs/GELs, upgraded Blitter ops, and
  hardware GPU info/acceleration (Intel/AMD/NVIDIA/PAT-WC/RTG).
  Compiles for both bpc -Tamiga and fpc -Tposix gui. }
uses Graphics, Blitter, Sprites{$IFDEF POSIX}, Intuition{$ENDIF};

const
  WIN_W = 540;
  WIN_H = 300;
  BOB_SZ = 32;

var
  Canvas, TileSrc: Pointer;
  GpuInfo: TGfxGPUInfo;
  GpuOk: Boolean;
  GpuFlag: LongInt;
  BobIds: array[0..3] of LongInt;
  ClassicWords: array[0..17] of Word;
  HitCount: LongInt;
  {$IFDEF POSIX}
  WinH: LongInt;
  EvBuf: array[0..7] of Cardinal;
  Frame: LongInt;
  {$ENDIF}
  i: LongInt;
  P: Pointer;
  GpuName: ShortString;

procedure BuildClassicBob;
begin
  ClassicWords[0] := 0; ClassicWords[1] := 0;
  ClassicWords[2] := $03C0; ClassicWords[3] := $0180;
  ClassicWords[4] := $0FF0; ClassicWords[5] := $07E0;
  ClassicWords[6] := $3FFC; ClassicWords[7] := $1FF8;
  ClassicWords[8] := $7FFE; ClassicWords[9] := $3FFC;
  ClassicWords[10] := $7FFE; ClassicWords[11] := $3FFC;
  ClassicWords[12] := $3FFC; ClassicWords[13] := $1FF8;
  ClassicWords[14] := $0FF0; ClassicWords[15] := $07E0;
  ClassicWords[16] := $03C0; ClassicWords[17] := $0180;
end;

procedure BuildTile;
begin
  RtgClear(TileSrc, 48, 32, $FF1A2B4C);
  RtgFillRect(TileSrc, 48, 32, 3, 3, 42, 26, $FF2E7AD1);
  RtgFillRect(TileSrc, 48, 32, 10, 8, 28, 16, $FF55E6A5);
  RtgDrawLine(TileSrc, 48, 32, 0, 0, 47, 31, COL_WHITE);
  RtgDrawLine(TileSrc, 48, 32, 47, 0, 0, 31, COL_YELLOW);
end;

procedure RenderFrame(Step: LongInt);
var
  k: LongInt;
begin
  RtgClear(Canvas, WIN_W, WIN_H, $FF0F1826);
  { Header banner }
  RtgFillRect(Canvas, WIN_W, WIN_H, 0, 0, WIN_W, 38, $FF1C355C);
  RtgFillRect(Canvas, WIN_W, WIN_H, 0, 36, WIN_W, 2, $FF44AAFF);
  RtgDrawText(Canvas, WIN_W, WIN_H, 12, 8, 'AmigaOS68k BOBs / Blitter / GPU Accel', COL_WHITE, 1);
  RtgDrawText(Canvas, WIN_W, WIN_H, 12, 22, GpuName, $FF88FFBB, 1);

  { Blitter minterm strip }
  RtgBlitMinterm(TileSrc, 48, 32, 0, 0, Canvas, WIN_W, WIN_H, 14, 52, 48, 32, BLT_MINTERM_COPY);
  RtgBlitMinterm(TileSrc, 48, 32, 0, 0, Canvas, WIN_W, WIN_H, 74, 52, 48, 32, BLT_MINTERM_INV_SRC);
  RtgBlitMinterm(TileSrc, 48, 32, 0, 0, Canvas, WIN_W, WIN_H, 134, 52, 48, 32, BLT_MINTERM_XOR);
  RtgBlitMinterm(TileSrc, 48, 32, 0, 0, Canvas, WIN_W, WIN_H, 194, 52, 48, 32, BLT_MINTERM_OR);
  RtgBlitScale(TileSrc, 48, 32, Canvas, WIN_W, WIN_H, 260, 50, 96, 36);
  RtgBlitAlpha(TileSrc, 48, 32, Canvas, WIN_W, WIN_H, 374, 52, 170);
  RtgBlitColorKey(TileSrc, 48, 32, Canvas, WIN_W, WIN_H, 434, 52, $001A2B4C);
  RtgDrawText(Canvas, WIN_W, WIN_H, 14, 92, 'COPY   INV    XOR    OR     SCALE 2x     ALPHA  KEY', $FFBBCCDD, 1);

  { Playfield for BOBs }
  RtgFillRect(Canvas, WIN_W, WIN_H, 14, 110, WIN_W - 28, 170, $FF182438);
  for k := 0 to 12 do
    RtgDrawLine(Canvas, WIN_W, WIN_H, 14 + k * 42, 110, 14 + k * 42, 279, $FF22334D);
  for k := 0 to 4 do
    RtgDrawLine(Canvas, WIN_W, WIN_H, 14, 110 + k * 42, WIN_W - 15, 110 + k * 42, $FF22334D);

  RtgSprMove(BobIds[0], 60 + Step * 18, 140);
  RtgSprMove(BobIds[1], 140 - Step * 6, 152);
  RtgSprMove(BobIds[2], 240 + Step * 10, 180);
  RtgSprMove(BobIds[3], 360 - Step * 14, 148);
  RtgSprDrawAll(Canvas, WIN_W, WIN_H);

  RtgDrawText(Canvas, WIN_W, WIN_H, 20, 262, 'BOB Collision + Z-Order + PAT-WC/BCS/SDMA/NV2D Ready', $FFFFDD66, 1);
end;

begin
  GpuOk := GetGfxGPUInfo(GpuInfo);
  if GpuOk then GpuFlag := 1 else GpuFlag := 0;
  GpuName := 'GPU: ';
  i := 0;
  while (i < 52) and (GpuInfo.Name[i] <> #0) do
  begin
    GpuName := GpuName + GpuInfo.Name[i];
    i := i + 1;
  end;
  if i = 0 then GpuName := 'GPU: UEFI GOP RTG';

  GetMem(Canvas, WIN_W * WIN_H * 4);
  GetMem(TileSrc, 48 * 32 * 4);
  BuildClassicBob;
  BuildTile;

  for i := 0 to 3 do
  begin
    BobIds[i] := RtgSprAlloc(BOB_SZ, BOB_SZ, nil);
    RtgSprSetMasks(BobIds[i], 1, 1, i + 1);
    RtgSprSetActive(BobIds[i], True);
    P := RtgSprPixels(BobIds[i]);
    if P <> nil then
    begin
      RtgClear(P, BOB_SZ, BOB_SZ, $00000000);
      if i = 0 then
      begin
        RtgFillRect(P, BOB_SZ, BOB_SZ, 2, 2, 28, 28, $FFCC3344);
        RtgFillRect(P, BOB_SZ, BOB_SZ, 8, 8, 16, 16, $FFFFDD44);
      end
      else if i = 2 then
      begin
        RtgFillRect(P, BOB_SZ, BOB_SZ, 2, 2, 28, 28, $FF33BB66);
        RtgFillRect(P, BOB_SZ, BOB_SZ, 8, 8, 16, 16, $FFDDFF66);
      end
      else
      begin
        RtgSprDecodeClassic(BobIds[i], @ClassicWords[0], 8, $FF44DDFF, $FF2288FF, $FFFFFFFF);
      end;
    end;
  end;

  HitCount := 0;
  RenderFrame(3);
  HitCount := RtgSprCollide(BobIds[0], BobIds[1]);

  {$IFDEF POSIX}
  WriteLn('BOBS_BLITTER_GPU_OK mode=POSIX gpu_ok=', GpuFlag, ' vram_mb=', GpuInfo.VramMB, ' hit=', HitCount, ' ', GpuName);
  if ParamCount > 0 then
  begin
    WinH := WBOpenWindow('BOBs / Blitter / GPU Demo', WIN_W, WIN_H, 0);
    if WinH >= 0 then
    begin
      WBBlitWindow(WinH, Canvas, WIN_W, WIN_H);
      WriteLn('[BOBGPU-READY]');
      for Frame := 1 to 20 do
      begin
        if WBPollEvent(WinH, @EvBuf[0], 100) > 0 then
        begin
          if EvBuf[0] = 1 then Break;
        end;
      end;
      WBCloseWindow(WinH);
    end;
  end;
  {$ELSE}
  WriteLn('BOBS_BLITTER_GPU_OK mode=HUNK gpu_ok=', GpuFlag, ' vram_mb=', GpuInfo.VramMB, ' hit=', HitCount, ' ', GpuName);
  {$ENDIF}

  for i := 0 to 3 do RtgSprFree(BobIds[i]);
  FreeMem(TileSrc, 48 * 32 * 4);
  FreeMem(Canvas, WIN_W * WIN_H * 4);
end.
