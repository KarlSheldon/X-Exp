unit Views;
{$MODE TP}
interface
uses Objects, Drivers;

const
  cmQuit   = 1;
  cmClose  = 2;
  cmOK     = 10;
  cmCancel = 11;
  cmHelp   = 12;

type
  PView = ^TView;
  TView = object(TObjBase)
    Origin: TPoint;
    Size: TPoint;
    Title: String[80];
    State: Word;
    constructor Init(Bounds: TRect);
    destructor Done; virtual;
    procedure Draw; virtual;
    procedure HandleEvent(var Event: TEvent); virtual;
    procedure GetBounds(var Bounds: TRect);
  end;

  PGroup = ^TGroup;
  TGroup = object(TView)
    Children: array[0..15] of PView;
    ChildCount: LongInt;
    constructor Init(Bounds: TRect);
    destructor Done; virtual;
    procedure Insert(V: PView); virtual;
    procedure Draw; virtual;
    procedure HandleEvent(var Event: TEvent); virtual;
  end;

  PWindow = ^TWindow;
  TWindow = object(TGroup)
    constructor Init(Bounds: TRect; ATitle: String; ANumber: LongInt);
    procedure Draw; virtual;
  end;

implementation

constructor TView.Init(Bounds: TRect);
begin
  inherited Init;
  Origin.X := Bounds.A.X;
  Origin.Y := Bounds.A.Y;
  Size.X := Bounds.B.X - Bounds.A.X;
  Size.Y := Bounds.B.Y - Bounds.A.Y;
  Title := '';
  State := 1;
end;

destructor TView.Done;
begin
  inherited Done;
end;

procedure TView.Draw;
begin
end;

procedure TView.HandleEvent(var Event: TEvent);
begin
end;

procedure TView.GetBounds(var Bounds: TRect);
begin
  Bounds.Assign(Origin.X, Origin.Y, Origin.X + Size.X, Origin.Y + Size.Y);
end;

constructor TGroup.Init(Bounds: TRect);
var
  I: LongInt;
begin
  inherited Init(Bounds);
  ChildCount := 0;
  for I := 0 to 15 do Children[I] := nil;
end;

destructor TGroup.Done;
begin
  inherited Done;
end;

procedure TGroup.Insert(V: PView);
begin
  if (V <> nil) and (ChildCount < 16) then
  begin
    Children[ChildCount] := V;
    Inc(ChildCount);
  end;
end;

procedure TGroup.Draw;
var
  I: LongInt;
begin
  for I := 0 to ChildCount - 1 do
    if Children[I] <> nil then Children[I]^.Draw;
end;

procedure TGroup.HandleEvent(var Event: TEvent);
var
  I: LongInt;
begin
  for I := 0 to ChildCount - 1 do
    if Children[I] <> nil then Children[I]^.HandleEvent(Event);
end;

constructor TWindow.Init(Bounds: TRect; ATitle: String; ANumber: LongInt);
begin
  inherited Init(Bounds);
  Title := ATitle;
end;

procedure TWindow.Draw;
begin
  WriteLn('[TV Window] ', Title, ' (', Size.X, 'x', Size.Y, ')');
  inherited Draw;
end;

end.
