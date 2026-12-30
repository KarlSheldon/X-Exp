unit Intuition;
interface
uses Exec;

const
  INTUITION_NAME = 'intuition.library';
  WB_EV_NONE       = 0;
  WB_EV_CLOSE      = 1;
  WB_EV_MOUSE_DOWN = 2;
  WB_EV_MOUSE_UP   = 3;
  WB_EV_KEY        = 5;
  WB_EV_RAWKEY     = 6;
  WB_EV_RESIZE     = 7;
  WB_EV_MENUPICK   = 8;
  WB_EV_TOOLBAR    = 9;
  WB_WIN_BORDERLESS = $0001;
  WB_WIN_POS        = $0002;
  WB_WIN_MENU       = $0004;

function OpenIntuition: Pointer;
function WBOpenWindow(const Title: ShortString; W, H, Flags: Cardinal): LongInt; external name 'bp7_amiga_wb_open_win';
function WBBlitWindow(Handle: LongInt; ArgbPtr: Pointer; W, H: Cardinal): LongInt; external name 'bp7_amiga_wb_blit';
function WBPollEvent(Handle: LongInt; EvPtr: Pointer; WaitMS: Cardinal): LongInt; external name 'bp7_amiga_wb_poll';
function WBCloseWindow(Handle: LongInt): LongInt; external name 'bp7_amiga_wb_close_win';

implementation

function OpenIntuition: Pointer;
begin
  OpenIntuition := OpenLibrary(INTUITION_NAME, 39);
end;

end.
