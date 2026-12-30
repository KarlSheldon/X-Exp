unit Objects;
{$MODE TP}
interface

type
  TPoint = object
    X, Y: LongInt;
  end;

  TRect = object
    A, B: TPoint;
    procedure Assign(XA, YA, XB, YB: LongInt);
    procedure Copy(R: TRect);
    procedure Move(ADX, ADY: LongInt);
    procedure Grow(ADX, ADY: LongInt);
    function  Contains(P: TPoint): Boolean;
    function  Empty: Boolean;
  end;

  PObject = ^TObjBase;
  TObjBase = object
    constructor Init;
    destructor Done; virtual;
    procedure Free;
  end;

  PCollection = ^TCollection;
  TCollection = object(TObjBase)
    Items: array[0..63] of Pointer;
    Count: LongInt;
    constructor Init(ALimit, ADelta: LongInt);
    destructor Done; virtual;
    function  At(Index: LongInt): Pointer;
    procedure Insert(Item: Pointer); virtual;
    procedure DeleteAll;
  end;

implementation

procedure TRect.Assign(XA, YA, XB, YB: LongInt);
begin
  A.X := XA; A.Y := YA; B.X := XB; B.Y := YB;
end;

procedure TRect.Copy(R: TRect);
begin
  A.X := R.A.X; A.Y := R.A.Y; B.X := R.B.X; B.Y := R.B.Y;
end;

procedure TRect.Move(ADX, ADY: LongInt);
begin
  Inc(A.X, ADX); Inc(A.Y, ADY);
  Inc(B.X, ADX); Inc(B.Y, ADY);
end;

procedure TRect.Grow(ADX, ADY: LongInt);
begin
  Dec(A.X, ADX); Dec(A.Y, ADY);
  Inc(B.X, ADX); Inc(B.Y, ADY);
end;

function TRect.Contains(P: TPoint): Boolean;
begin
  Contains := (P.X >= A.X) and (P.X < B.X) and (P.Y >= A.Y) and (P.Y < B.Y);
end;

function TRect.Empty: Boolean;
begin
  Empty := (A.X >= B.X) or (A.Y >= B.Y);
end;

constructor TObjBase.Init;
begin
end;

destructor TObjBase.Done;
begin
end;

procedure TObjBase.Free;
begin
end;

constructor TCollection.Init(ALimit, ADelta: LongInt);
var
  I: LongInt;
begin
  inherited Init;
  Count := 0;
  for I := 0 to 63 do Items[I] := nil;
end;

destructor TCollection.Done;
begin
  DeleteAll;
  inherited Done;
end;

function TCollection.At(Index: LongInt): Pointer;
begin
  if (Index >= 0) and (Index < Count) then At := Items[Index]
  else At := nil;
end;

procedure TCollection.Insert(Item: Pointer);
begin
  if Count < 64 then
  begin
    Items[Count] := Item;
    Inc(Count);
  end;
end;

procedure TCollection.DeleteAll;
begin
  Count := 0;
end;

end.
