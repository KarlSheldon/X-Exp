unit Drivers;
{$MODE TP}
interface
uses Objects;

const
  evNothing   = $0000;
  evMouseDown = $0001;
  evMouseUp   = $0002;
  evMouseMove = $0004;
  evKeyDown   = $0010;
  evCommand   = $0100;
  evBroadcast = $0200;

  kbEsc       = $011B;
  kbEnter     = $1C0D;
  kbAltX      = $2D00;
  kbF1        = $3B00;
  kbF2        = $3C00;
  kbF5        = $3F00;
  kbF9        = $4300;
  kbF10       = $4400;
  kbCtrlF9    = $6600;

type
  TEvent = record
    What: Word;
    Pad: Word;
    KeyCode: Word;
    Command: Word;
    InfoPtr: Pointer;
    Where: TPoint;
  end;

implementation
end.
