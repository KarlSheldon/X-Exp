program FPCModern;
{$MODE OBJFPC}{$H+}
uses SysUtils;

type
  generic TBox<T> = class
  private
    FVal: T;
  public
    property Value: T read FVal write FVal;
  end;

  TIntBox = specialize TBox<LongInt>;

  TAnimal = class
  private
    FName: String;
  public
    constructor Create(const AName: String);
    destructor Destroy; override;
    function Speak: String; virtual;
    property Name: String read FName write FName;
  end;

  TDog = class(TAnimal)
  public
    function Speak: String; override;
    function Fetch: String;
  end;

constructor TAnimal.Create(const AName: String);
begin
  FName := AName;
end;

destructor TAnimal.Destroy;
begin
end;

function TAnimal.Speak: String;
begin
  Result := '...';
end;

function TDog.Speak: String;
begin
  Result := FName + ': Woof!';
end;

function TDog.Fetch: String;
begin
  Result := 'Ball';
end;

procedure DoubleOut(X: LongInt; out Y: LongInt);
begin
  Y := X * 2;
end;

var
  A: TAnimal;
  D: TDog;
  Box: TIntBox;
  S: String;
  OutVal, Errors: LongInt;
  Caught, FinRan: Boolean;
begin
  Errors := 0;
  WriteLn('=== Free Pascal 3.2.2 OBJFPC (MC68060) ===');

  { 1. Class inheritance, override, property, is/as, AnsiString }
  A := TDog.Create('Rex');
  S := A.Speak;
  WriteLn('Speak=', S, ' Class=', A.ClassName);
  if S <> 'Rex: Woof!' then Inc(Errors);
  if not (A is TDog) then Inc(Errors);
  if not (A is TAnimal) then Inc(Errors);
  D := A as TDog;
  if D.Fetch <> 'Ball' then Inc(Errors);
  D.Name := 'Max';
  if A.Speak <> 'Max: Woof!' then Inc(Errors);
  A.Free;

  { 2. out param & SysUtils helpers }
  DoubleOut(21, OutVal);
  if OutVal <> 42 then Inc(Errors);
  if UpperCase('amiga') <> 'AMIGA' then Inc(Errors);
  if IntToStr(42) <> '42' then Inc(Errors);

  { 3. try..except..finally + raise }
  Caught := False;
  FinRan := False;
  try
    try
      raise CreateException('Boom68k');
    except
      on E: Exception do
      begin
        WriteLn('Caught: ', E.Message);
        if E.Message = 'Boom68k' then Caught := True;
      end;
    end;
  finally
    FinRan := True;
  end;
  if not Caught then Inc(Errors);
  if not FinRan then Inc(Errors);

  { 4. Generics }
  Box := TIntBox.Create;
  Box.Value := 777;
  WriteLn('Generic TIntBox=', Box.Value);
  if Box.Value <> 777 then Inc(Errors);
  Box.Free;

  if Errors = 0 then
    WriteLn('[FPC-MODERN] ALL CHECKS PASSED!')
  else
  begin
    WriteLn('[FPC-MODERN] FAILED errors=', Errors);
    Halt(1);
  end;
end.
