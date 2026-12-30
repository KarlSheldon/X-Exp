unit Strings;
interface

function StrLen(S: PChar): LongInt; external name 'bp7_pchar_len';
function StrCopy(Dest, Src: PChar): PChar; external name 'bp7_pchar_copy';
function StrComp(S1, S2: PChar): LongInt; external name 'bp7_pchar_comp';
function StrPCopy(Dest: PChar; const Src: String): PChar; external name 'bp7_sstr_to_pchar';
function StrPas(S: PChar): String;

implementation

procedure _pchar_to_sstr(P: PChar; var Dst: String; MaxLen: LongInt); external name 'bp7_pchar_to_sstr';

function StrPas(S: PChar): String;
var
  Buf: String;
begin
  _pchar_to_sstr(S, Buf, 255);
  StrPas := Buf;
end;

end.
