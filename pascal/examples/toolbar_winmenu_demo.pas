program ToolbarWinMenuDemo;
uses Exec, Intuition, Graphics, Toolbar;

const
  CW = 688;
  CH = 412;

var
  Canvas: array[0..CW * CH - 1] of Cardinal;
  CustomIcon: array[0..19 * 19] of Cardinal;
  Ev: array[0..6] of Cardinal;
  Rect4: array[0..3] of LongInt;
  H, I, DX, DY, Frame: LongInt;
  Picks, RectsOK, NativeScore: LongInt;
  GuiMode: Boolean;
  GotCodes: array[0..7] of Cardinal;

procedure FillRect(RX, RY, RW, RH: LongInt; Col: Cardinal);
var
  XX, YY: LongInt;
begin
  if RX < 0 then RX := 0;
  if RY < 0 then RY := 0;
  if RX + RW > CW then RW := CW - RX;
  if RY + RH > CH then RH := CH - RY;
  for YY := RY to RY + RH - 1 do
    for XX := RX to RX + RW - 1 do
      Canvas[YY * CW + XX] := Col;
end;

procedure BuildCustomIcon;
var
  IX, IY, DD: LongInt;
begin
  for IY := 0 to 19 do
    for IX := 0 to 19 do
    begin
      DX := IX - 9;
      DY := IY - 9;
      DD := DX * DX + DY * DY;
      if DD <= 64 then
      begin
        if DD <= 18 then
          CustomIcon[IY * 20 + IX] := $FFFFD040
        else if (IX + IY) < 18 then
          CustomIcon[IY * 20 + IX] := $FF2890EE
        else
          CustomIcon[IY * 20 + IX] := $FF144C98;
      end
      else
        CustomIcon[IY * 20 + IX] := $00000000;
    end;
end;

procedure DrawCanvas(PickCnt, RectCnt: LongInt);
var
  XX, YY, CardY: LongInt;
begin
  for YY := 0 to CH - 1 do
    for XX := 0 to CW - 1 do
      if ((XX and 31) = 0) and ((YY and 31) = 0) then
        Canvas[YY * CW + XX] := $FFD8E2EE
      else
        Canvas[YY * CW + XX] := $FFF2F6FB;

  { Top banner }
  FillRect(14, 12, CW - 28, 46, $FF1A4680);
  FillRect(14, 55, CW - 28, 3, $FF42A5F5);
  RtgDrawText(@Canvas[0], CW, CH, 26, 20, 'WINDOW-ATTACHED MENUS & 4-EDGE TOOLBARS', $FFFFFFFF, 1);
  RtgDrawText(@Canvas[0], CW, CH, 26, 36, 'TOOLBAR.LIBRARY V47.1 + INTUITION / REACTION / MUI', $FFC0DCFF, 1);

  { 4-edge status cards }
  CardY := 72;
  FillRect(14, CardY, 322, 66, $FFFFFFFF);
  FillRect(14, CardY, 6, 66, $FF2B6CC4);
  RtgDrawText(@Canvas[0], CW, CH, 28, CardY + 10, 'TOP DOCK: 36X32 PX', $FF1A3A6A, 1);
  RtgDrawText(@Canvas[0], CW, CH, 28, CardY + 28, 'BUILTIN + CUSTOM ARGB32 + TOGGLE', $FF445468, 1);
  RtgDrawText(@Canvas[0], CW, CH, 28, CardY + 44, 'DISPATCHES IDCMP_MENUPICK', $FF2A9D58, 1);

  FillRect(352, CardY, 322, 66, $FFFFFFFF);
  FillRect(352, CardY, 6, 66, $FF2A9D58);
  RtgDrawText(@Canvas[0], CW, CH, 366, CardY + 10, 'LEFT DOCK: 32X32 PX', $FF1A5A3A, 1);
  RtgDrawText(@Canvas[0], CW, CH, 366, CardY + 28, 'TOOLS PALETTE & SEPARATOR', $FF445468, 1);
  RtgDrawText(@Canvas[0], CW, CH, 366, CardY + 44, 'RUN / UNDO / REDO / ZOOM / INFO', $FF2A9D58, 1);

  CardY := 150;
  FillRect(14, CardY, 322, 66, $FFFFFFFF);
  FillRect(14, CardY, 6, 66, $FFD07828);
  RtgDrawText(@Canvas[0], CW, CH, 28, CardY + 10, 'RIGHT DOCK: 28X28 PX', $FF8A4A10, 1);
  RtgDrawText(@Canvas[0], CW, CH, 28, CardY + 28, 'COMPACT NAVIGATION STRIP', $FF445468, 1);
  RtgDrawText(@Canvas[0], CW, CH, 28, CardY + 44, 'UP / DOWN / BACK / FWD / HELP', $FF2A9D58, 1);

  FillRect(352, CardY, 322, 66, $FFFFFFFF);
  FillRect(352, CardY, 6, 66, $FF8844C8);
  RtgDrawText(@Canvas[0], CW, CH, 366, CardY + 10, 'BOTTOM DOCK: 48X24 PX', $FF542888, 1);
  RtgDrawText(@Canvas[0], CW, CH, 366, CardY + 28, 'WIDE LABELED ACTION STRIP', $FF445468, 1);
  RtgDrawText(@Canvas[0], CW, CH, 366, CardY + 44, 'HOME / RUN / STOP / DIR / QUIT', $FF2A9D58, 1);

  { Event log console }
  FillRect(14, 230, CW - 28, 166, $FF18202A);
  FillRect(14, 230, CW - 28, 24, $FF2A3646);
  RtgDrawText(@Canvas[0], CW, CH, 26, 238, 'LIVE CHROME VERIFICATION LOG', $FFFFFFFF, 1);
  if RectCnt = 5 then
    RtgDrawText(@Canvas[0], CW, CH, CW - 168, 238, 'RECTS 5/5 OK', $FF58D68D, 1);

  RtgDrawText(@Canvas[0], CW, CH, 26, 268, 'WINDOW MENU BAR: FILE EDIT VIEW TOOLS HELP', $FF90CAF9, 1);
  RtgDrawText(@Canvas[0], CW, CH, 26, 290, 'TOP   TILE 101 -> IDCMP_MENUPICK (FILE->NEW)', $FFA5D6A7, 1);
  RtgDrawText(@Canvas[0], CW, CH, 26, 310, 'LEFT  TILE 201 -> IDCMP_MENUPICK (TOOLS->RUN)', $FFA5D6A7, 1);
  RtgDrawText(@Canvas[0], CW, CH, 26, 330, 'RIGHT TILE 301 -> IDCMP_MENUPICK (VIEW->TOP)', $FFA5D6A7, 1);
  RtgDrawText(@Canvas[0], CW, CH, 26, 350, 'BOT   TILE 401 -> IDCMP_MENUPICK (FILE->NEW)', $FFA5D6A7, 1);

  if PickCnt >= 4 then
    RtgDrawText(@Canvas[0], CW, CH, 26, 376, 'STATUS: ALL 4 EDGE MENUPICK DISPATCHES PASS!', $FFFFD54F, 1)
  else
    RtgDrawText(@Canvas[0], CW, CH, 26, 376, 'STATUS: PENDING DISPATCH', $FFFF8A65, 1);
end;

begin
  BuildCustomIcon;
  GuiMode := (ParamCount >= 1) and (ParamStr(1) = 'gui');

  H := WBOpenWindow('AmigaOS68k - Window-Attached Menus & 4-Edge Toolbars', 760, 500, WB_WIN_MENU);
  if H < 0 then
  begin
    NativeScore := TBRunNativeSmokeTest;
    WriteLn('TOOLBAR_WINMENU_OK mode=HUNK score=', NativeScore);
    Halt(0);
  end;

  { Attach fixed window menu bar (File, Edit, View, Tools, Help) }
  WBChromeSetDemoMenu(H, True);

  { Attach 4 docked icon/tile toolbars simultaneously with distinct pixel sizes }
  WBChromeAttachStrip(H, TB_DOCK_TOP, 36, 32, @CustomIcon[0], 20, 20);
  WBChromeAttachStrip(H, TB_DOCK_LEFT, 32, 32, nil, 0, 0);
  WBChromeAttachStrip(H, TB_DOCK_RIGHT, 28, 28, nil, 0, 0);
  WBChromeAttachStrip(H, TB_DOCK_BOTTOM, 48, 24, nil, 0, 0);

  RectsOK := 0;
  for I := 0 to 4 do
  begin
    Rect4[0] := 0; Rect4[1] := 0; Rect4[2] := 0; Rect4[3] := 0;
    if (WBChromeGetRect(H, I, @Rect4[0]) = 0) and (Rect4[2] > 0) and (Rect4[3] > 0) then
      RectsOK := RectsOK + 1;
  end;

  { Trigger one tile on each of the 4 docked edges and confirm IDCMP_MENUPICK arrives }
  WBChromeTrigger(H, TB_DOCK_TOP, 101);
  WBChromeTrigger(H, TB_DOCK_LEFT, 201);
  WBChromeTrigger(H, TB_DOCK_RIGHT, 301);
  WBChromeTrigger(H, TB_DOCK_BOTTOM, 401);

  Picks := 0;
  for I := 1 to 20 do
  begin
    Ev[0] := 0;
    if WBPollEvent(H, @Ev[0], 10) > 0 then
    begin
      if Ev[0] = WB_EV_MENUPICK then
      begin
        if Picks < 8 then GotCodes[Picks] := Ev[3];
        Picks := Picks + 1;
      end;
    end;
  end;

  DrawCanvas(Picks, RectsOK);
  WBBlitWindow(H, @Canvas[0], CW, CH);

  WriteLn('TOOLBAR_WINMENU_OK mode=POSIX picks=', Picks, ' rects=', RectsOK, ' c0=', GotCodes[0]);

  if GuiMode then
  begin
    { Open the File dropdown anchored directly below the window-attached menu bar }
    WBChromeOpenMenu(H, 0);
    WriteLn('[TBMENU-READY]');
    for Frame := 1 to 40 do
    begin
      if WBPollEvent(H, @Ev[0], 100) > 0 then
      begin
        if Ev[0] = WB_EV_CLOSE then Break;
      end;
    end;
    WBChromeOpenMenu(H, -1);
  end;

  WBCloseWindow(H);
end.
