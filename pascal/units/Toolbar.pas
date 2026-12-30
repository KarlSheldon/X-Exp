unit Toolbar;
interface
uses Exec;
{$I toolbar.inc}

function OpenToolbarLib: Pointer; external name 'bp7_tb_open_lib';
procedure CloseToolbarLib(Base: Pointer); external name 'bp7_tb_close_lib';
function FullMenuNum(MenuIdx, ItemIdx, SubIdx: Cardinal): Cardinal;

{ AmigaDOS Hunk (toolbar.library v47) API }
function TBCreate(DockEdge, TileW, TileH, Pad, Gap: Cardinal): Pointer; external name 'bp7_tb_create';
procedure TBDispose(Strip: Pointer); external name 'bp7_tb_dispose';
function TBAddBuiltinTile(Strip: Pointer; TileID, MenuCode, Flags, IconID: Cardinal; const Tip: ShortString): Boolean; external name 'bp7_tb_add_builtin';
function TBAddArgbTile(Strip: Pointer; TileID, MenuCode, Flags: Cardinal; PixPtr: Pointer; PW, PH: Cardinal; const Tip: ShortString): Boolean; external name 'bp7_tb_add_argb';
function TBAddSeparator(Strip: Pointer): Boolean; external name 'bp7_tb_add_sep';
function TBAttachWindow(Win, Strip: Pointer; DockEdge: Cardinal): Boolean; external name 'bp7_tb_attach';
function TBDetachWindow(Win: Pointer; DockEdge: Cardinal): Boolean; external name 'bp7_tb_detach';
function TBSetWindowMenu(Win, MenuStrip: Pointer; AttachToWin: Boolean): Boolean; external name 'bp7_tb_set_win_menu';
function TBGetWindowMenuMode(Win: Pointer): Boolean; external name 'bp7_tb_get_win_menu';
function TBTriggerTile(Win: Pointer; DockEdge, TileID: Cardinal): Boolean; external name 'bp7_tb_trigger';
function TBSetVisible(Win: Pointer; DockEdge: Cardinal; Visible: Boolean): Boolean; external name 'bp7_tb_set_vis';
function TBGetStripRect(Win: Pointer; DockEdge: Cardinal; OutBox: Pointer): Boolean; external name 'bp7_tb_get_rect';

{ Dual-target Workbench Window Chrome API (used on -Tposix via SYS_AMIGA_LVO op 37) }
function WBChromeSetDemoMenu(Handle: LongInt; AttachToWin: Boolean): LongInt; external name 'bp7_wb_chrome_demo_menu';
function WBChromeAttachStrip(Handle: LongInt; DockEdge, TileW, TileH: Cardinal; CustomArgb: Pointer; CW, CH: Cardinal): LongInt; external name 'bp7_wb_chrome_demo_strip';
function WBChromeTrigger(Handle: LongInt; DockEdge, TileID: Cardinal): LongInt; external name 'bp7_wb_chrome_trigger';
function WBChromeOpenMenu(Handle: LongInt; MenuIdx: LongInt): LongInt; external name 'bp7_wb_chrome_open_menu';
function WBChromeSetVisible(Handle: LongInt; DockEdge: Cardinal; Visible: Boolean): LongInt; external name 'bp7_wb_chrome_set_vis';
function WBChromeGetRect(Handle: LongInt; DockEdge: Cardinal; OutRect4: Pointer): LongInt; external name 'bp7_wb_chrome_get_rect';

{ High-level self-test helpers for Hunk Intuition windows }
function TBRunNativeSmokeTest: LongInt; external name 'bp7_tb_native_smoke';

implementation

function FullMenuNum(MenuIdx, ItemIdx, SubIdx: Cardinal): Cardinal;
begin
  FullMenuNum := ((SubIdx and $1F) shl 11) or ((ItemIdx and $3F) shl 5) or (MenuIdx and $1F);
end;

end.
