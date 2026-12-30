program HelloBP7;
{$MODE TP}
uses Objects, Strings;

type
  PShape = ^TShape;
  TShape = object(TObjBase)
    Name: String[32];
    constructor Init(AName: String);
    destructor Done; virtual;
    function Area: Real; virtual;
    function Describe: String; virtual;
  end;

  PRect = ^TRectObj;
  TRectObj = object(TShape)
    W, H: Real;
    constructor Init(AName: String; AW, AH: Real);
    function Area: Real; virtual;
    function Describe: String; virtual;
  end;

  TVarRec = record
    Tag: Integer;
    case Integer of
      1: (IVal: LongInt);
      2: (BVal: Byte);
  end;

  TCharSet = set of Char;

constructor TShape.Init(AName: String);
begin
  inherited Init;
  Name := AName;
end;

destructor TShape.Done;
begin
  inherited Done;
end;

function TShape.Area: Real;
begin
  Area := 0.0;
end;

function TShape.Describe: String;
begin
  Describe := 'Shape:' + Name;
end;

constructor TRectObj.Init(AName: String; AW, AH: Real);
begin
  inherited Init(AName);
  W := AW;
  H := AH;
end;

function TRectObj.Area: Real;
begin
  Area := W * H;
end;

function TRectObj.Describe: String;
begin
  Describe := inherited Describe + ' (Rect)';
end;

function OuterAdd(A, B: LongInt): LongInt;
  function InnerScale(X: LongInt): LongInt;
  begin
    InnerScale := X + B;
  end;
begin
  OuterAdd := InnerScale(A);
end;

procedure DoNop; inline($4E/$71);

var
  S: PShape;
  F: Text;
  Line, Msg: String;
  Digits: TCharSet;
  VR: TVarRec;
  R: Real;
  I, Sum: LongInt;
  Errors: Integer;
begin
  Errors := 0;
  WriteLn('=== Borland Pascal 7.0 with Objects (MC68060) ===');

  { 1. OOP + VMT + inherited + New/Dispose }
  S := New(PRect, Init('Box', 6.0, 7.0));
  R := S^.Area;
  WriteLn('Virtual Area: ', R:0:2, ' Desc: ', S^.Describe);
  if Abs(R - 42.0) > 0.001 then Inc(Errors);
  if S^.Describe <> 'Shape:Box (Rect)' then Inc(Errors);
  Dispose(S, Done);

  { 2. ShortString operations }
  Msg := 'Amiga' + 'OS68k';
  if Length(Msg) <> 10 then Inc(Errors);
  if Copy(Msg, 6, 5) <> 'OS68k' then Inc(Errors);
  if Pos('OS', Msg) <> 6 then Inc(Errors);
  WriteLn('ShortString: ', Msg, ' len=', Length(Msg));

  { 3. Set of Char }
  Digits := ['0'..'9', 'A'];
  if not ('7' in Digits) then Inc(Errors);
  if not ('A' in Digits) then Inc(Errors);
  if ('z' in Digits) then Inc(Errors);

  { 4. Variant record & nested proc & inline NOP }
  VR.Tag := 1;
  VR.IVal := 12345;
  if VR.IVal <> 12345 then Inc(Errors);
  Sum := 0;
  for I := 1 to 10 do Sum := Sum + I;
  if Sum <> 55 then Inc(Errors);
  if OuterAdd(30, 12) <> 42 then Inc(Errors);
  DoNop;

  { 5. FPU math }
  R := Sqrt(16.0) + Cos(0.0);
  WriteLn('FPU Sqrt(16)+Cos(0)=', R:0:2);
  if Abs(R - 5.0) > 0.001 then Inc(Errors);

  { 6. Text file I/O }
  {$IFDEF AMIGA}
  Assign(F, 'RAM:bp7_test.txt');
  {$ELSE}
  Assign(F, '/tmp/bp7_test.txt');
  {$ENDIF}
  Rewrite(F);
  WriteLn(F, 'BP7_FILE_OK');
  Close(F);
  Reset(F);
  ReadLn(F, Line);
  Close(F);
  WriteLn('File read: ', Line);
  if Line <> 'BP7_FILE_OK' then Inc(Errors);

  if Errors = 0 then
    WriteLn('[BP7-HELLO] ALL CHECKS PASSED!')
  else
  begin
    WriteLn('[BP7-HELLO] FAILED errors=', Errors);
    Halt(1);
  end;
end.
