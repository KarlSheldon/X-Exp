program Engine3DDemo;
{ Composites a crisp 2D vector panel (AA lines, gradients, Bezier ribbon,
  rotated star) alongside a Z-buffered 3D scene (multi-color lit cube,
  emerald pyramid, cyan sphere) + Warp3D driver query. }
uses Graphics, Gfx2D, VectorGfx, Warp3D, Gfx3D{$IFDEF POSIX}, Intuition{$ENDIF};

const
  WIN_W = 600;
  WIN_H = 360;

var
  Canvas: Pointer;
  W3D, AV: Pointer;
  DrvFlags, Tris: Cardinal;
  {$IFDEF POSIX}
  WinH: LongInt;
  EvBuf: array[0..7] of Cardinal;
  Frame: LongInt;
  {$ENDIF}
  k: LongInt;
  Ang: Double;
begin
  W3D := OpenWarp3D;
  AV := OpenAmigaVector;
  DrvFlags := W3DQueryDriver;

  GetMem(Canvas, WIN_W * WIN_H * 4);
  FillGradientRect(Canvas, WIN_W, WIN_H, 0, 0, WIN_W, WIN_H, $FF0B1426, $FF152544, G2D_GRAD_VERT);
  RtgFillRect(Canvas, WIN_W, WIN_H, 0, 0, WIN_W, 30, $FF1B3A6B);
  RtgDrawText(Canvas, WIN_W, WIN_H, 16, 10, 'BP7/FPC 2D VECTOR & 3D Z-BUFFER ENGINE (68060 FPU)', COL_WHITE, 1);

  { Left panel: 2D primitives & cubic Bezier vector artwork }
  DrawRoundRect(Canvas, WIN_W, WIN_H, 16, 44, 210, 276, 12, $FF101E36, G2D_FILL);
  DrawRoundRect(Canvas, WIN_W, WIN_H, 16, 44, 210, 276, 12, $FF3A78C2, G2D_STROKE);
  RtgDrawText(Canvas, WIN_W, WIN_H, 28, 56, '2D VECTOR & BEZIER', COL_CYAN, 1);
  FillGradientRect(Canvas, WIN_W, WIN_H, 28, 76, 186, 42, $FFDD3366, $FFFFBB22, G2D_GRAD_HORIZ);
  DrawCircle(Canvas, WIN_W, WIN_H, 74, 158, 28, $FF22BBEE, G2D_FILL);
  DrawCircle(Canvas, WIN_W, WIN_H, 74, 158, 33, COL_WHITE, G2D_STROKE);
  DrawEllipse(Canvas, WIN_W, WIN_H, 164, 158, 42, 22, $FF33EE88, G2D_FILL);
  DrawLineAA(Canvas, WIN_W, WIN_H, 28, 206, 212, 232, COL_YELLOW);
  DrawLineAA(Canvas, WIN_W, WIN_H, 28, 232, 212, 206, COL_MAGENTA);

  VecIdentity;
  VecTranslate(120.0, 278.0);
  VecBeginPath;
  VecMoveTo(-78.0, 12.0);
  VecCurveTo(-40.0, -48.0, 40.0, -48.0, 78.0, 12.0);
  VecStrokePath(Canvas, WIN_W, WIN_H, COL_CYAN, 0);

  for k := 0 to 5 do
  begin
    Ang := k * 0.523598;
    VecIdentity;
    VecTranslate(120.0, 272.0);
    VecRotate(Ang);
    VecBeginPath;
    VecMoveTo(-24.0, 0.0);
    VecLineTo(24.0, 0.0);
    VecStrokePath(Canvas, WIN_W, WIN_H, $FFFFAA33, 0);
  end;

  { Right panel: Z-buffered lit 3D scene }
  DrawRoundRect(Canvas, WIN_W, WIN_H, 240, 44, 344, 276, 12, $FF09101E, G2D_FILL);
  DrawRoundRect(Canvas, WIN_W, WIN_H, 240, 44, 344, 276, 12, $FF44AAEE, G2D_STROKE);
  RtgDrawText(Canvas, WIN_W, WIN_H, 254, 56, '3D WARP3D + Z-BUFFER SCENE', COL_YELLOW, 1);

  if G3DInit(Canvas, WIN_W, WIN_H) <> 0 then
  begin
    G3DSetViewport(246, 72, 332, 242);
    G3DSetCamera(4.6, 260.0);
    G3DClearZ;
    G3DSetWireframe(G3D_SHADED);
    G3DDrawCube(-0.95, 0.10, 0.10, 1.30, 0.55, 0.72, 0.15, 0);
    G3DDrawPyramid(1.05, 0.25, 0.35, 1.25, 0.25, -0.55, 0.0, $FF33EE77);
    G3DDrawSphere(0.15, -0.95, -0.35, 0.62, 12, $FF33CCFF);
    Tris := G3DTrisDrawn;
    G3DShutdown;
  end
  else
    Tris := 0;

  RtgFillRect(Canvas, WIN_W, WIN_H, 0, WIN_H - 26, WIN_W, 26, $FF142238);
  RtgDrawText(Canvas, WIN_W, WIN_H, 16, WIN_H - 17, 'CUBE + PYRAMID + SPHERE  Z-BUFFER OK  WARP3D + AMIGAVECTOR', COL_WHITE, 1);

  WriteLn('ENGINE_3D_DEMO_OK tris=', Tris, ' w3d_flags=', DrvFlags, ' av=', (AV <> nil), ' w3d=', (W3D <> nil));

  {$IFDEF POSIX}
  if ParamCount > 0 then
  begin
    WinH := WBOpenWindow('BP7 2D Vector & 3D Engine', WIN_W, WIN_H, 0);
    if WinH >= 0 then
    begin
      WBBlitWindow(WinH, Canvas, WIN_W, WIN_H);
      WriteLn('[PAS2D3D-READY]');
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

  FreeMem(Canvas, WIN_W * WIN_H * 4);
end.
