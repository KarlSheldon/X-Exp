unit SysUtils;
{$MODE OBJFPC}{$H+}
interface

type
  EAbort = class(Exception)
  end;
  EConvertError = class(Exception)
  end;
  EDivByZero = class(Exception)
  end;
  ERangeError = class(Exception)
  end;
  EInOutError = class(Exception)
  end;
  EInvalidCast = class(Exception)
  end;

function CreateException(const Msg: String): Exception;
function ExcMessage(E: Exception): String;
function IntToStrDef(V: LongInt; const Def: String): String;
function SameText(const A, B: String): Boolean;

implementation

function CreateException(const Msg: String): Exception;
var
  E: Exception;
begin
  E := Exception.Create;
  E.Message := Msg;
  Result := E;
end;

function ExcMessage(E: Exception): String;
begin
  if E = nil then Result := ''
  else Result := E.Message;
end;

function IntToStrDef(V: LongInt; const Def: String): String;
begin
  Result := IntToStr(V);
  if Length(Result) = 0 then Result := Def;
end;

function SameText(const A, B: String): Boolean;
begin
  Result := UpperCase(A) = UpperCase(B);
end;

end.
