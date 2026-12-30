program Vector2DDemo;
{ Demonstrates 2D AA primitives, rounded rects, gradients, ellipses, affine
  transforms, and cubic Bezier vector paths. Works on -Tamiga & -Tposix. }
uses Graphics, Gfx2D, VectorGfx;

const
  W = 320;
  H = 200;

var
  Buf: Pointer;
  AV: Pointer;
  i: LongInt;
  Ang: Double;
begin
  AV := OpenAmigaVector;
  GetMem(Buf, W * H * 4);
  FillGradientRect(Buf, W, H, 0, 0, W, H, $FF122240, $FF0A1424, G2D_GRAD_VERT);
  DrawRoundRect(Buf, W, H, 12, 12, W - 24, H - 24, 14, $FF1D3557, G2D_FILL);
  DrawRoundRect(Buf, W, H, 12, 12, W - 24, H - 24, 14, COL_CYAN, G2D_STROKE);
  DrawCircle(Buf, W, H, 80, 100, 38, $FFFF6633, G2D_FILL);
  DrawCircle(Buf, W, H, 80, 100, 44, COL_WHITE, G2D_STROKE);
  DrawEllipse(Buf, W, H, 180, 100, 48, 28, $FF33CC99, G2D_FILL);

  VecIdentity;
  VecTranslate(250.0, 100.0);
  VecBeginPath;
  VecMoveTo(-35.0, 25.0);
  VecCurveTo(-20.0, -45.0, 20.0, -45.0, 35.0, 25.0);
  VecStrokePath(Buf, W, H, COL_YELLOW, 0);

  for i := 0 to 5 do
  begin
    Ang := i * 0.52;
    VecIdentity;
    VecTranslate(160.0, 100.0);
    VecRotate(Ang);
    VecBeginPath;
    VecMoveTo(-18.0, 0.0);
    VecLineTo(18.0, 0.0);
    VecStrokePath(Buf, W, H, COL_MAGENTA, 0);
  end;

  WriteLn('VECTOR_2D_DEMO_OK av_open=', (AV <> nil));
  FreeMem(Buf, W * H * 4);
end.
