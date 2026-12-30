unit Crt;
interface
const
  Black        = 0;
  Blue         = 1;
  Green        = 2;
  Cyan         = 3;
  Red          = 4;
  Magenta      = 5;
  Brown        = 6;
  LightGray    = 7;
  DarkGray     = 8;
  LightBlue    = 9;
  LightGreen   = 10;
  LightCyan    = 11;
  LightRed     = 12;
  LightMagenta = 13;
  Yellow       = 14;
  White        = 15;

procedure ClrScr; external name 'bp7_crt_clrscr';
procedure ClrEol; external name 'bp7_crt_clreol';
procedure GotoXY(X, Y: LongInt); external name 'bp7_crt_gotoxy';
procedure TextColor(Color: LongInt); external name 'bp7_crt_textcolor';
procedure TextBackground(Color: LongInt); external name 'bp7_crt_textbackground';
procedure NormVideo; external name 'bp7_crt_normvideo';
procedure HighVideo; external name 'bp7_crt_highvideo';
procedure LowVideo; external name 'bp7_crt_lowvideo';
function  KeyPressed: Boolean; external name 'bp7_crt_keypressed';
function  ReadKey: Char; external name 'bp7_crt_readkey';
procedure Delay(MS: LongInt); external name 'bp7_crt_delay';
function  WhereX: LongInt; external name 'bp7_crt_wherex';
function  WhereY: LongInt; external name 'bp7_crt_wherey';

implementation
end.
