unit Dos;
interface
const
  ReadOnly  = $01;
  Hidden    = $02;
  SysFile   = $04;
  VolumeID  = $08;
  Directory = $10;
  Archive   = $20;
  AnyFile   = $3F;

type
  SearchRec = record
    Fill: array[0..4] of LongInt;
    Attr: Byte;
    Pad1: Byte;
    Pad2: Word;
    Time: LongInt;
    Size: LongInt;
    Name: String[255];
    DirHandle: LongInt;
    Pad3: array[0..5] of LongInt;
  end;

procedure GetDate(var Year, Month, Day, DayOfWeek: Word); external name 'bp7_dos_getdate';
procedure GetTime(var Hour, Minute, Second, Sec100: Word); external name 'bp7_dos_gettime';
procedure FindFirst(const Path: String; Attr: Word; var F: SearchRec); external name 'bp7_dos_findfirst';
procedure FindNext(var F: SearchRec); external name 'bp7_dos_findnext';
procedure Exec(const Path, CmdLine: String); external name 'bp7_dos_exec';
function  DosError: LongInt; external name 'bp7_dos_error';
function  GetEnv(const Name: String): String;

implementation

procedure _dos_getenv_raw(const Name: String; var Dst: String; MaxLen: LongInt); external name 'bp7_dos_getenv';

function GetEnv(const Name: String): String;
var
  Buf: String;
begin
  _dos_getenv_raw(Name, Buf, 255);
  GetEnv := Buf;
end;

end.
