unit Menus;
{$MODE TP}
interface
uses Objects, Drivers, Views;

type
  PMenuBar = ^TMenuBar;
  TMenuBar = object(TView)
    ItemsText: String[120];
    constructor Init(Bounds: TRect; AItems: String);
    procedure Draw; virtual;
  end;

  PStatusLine = ^TStatusLine;
  TStatusLine = object(TView)
    StatusText: String[120];
    constructor Init(Bounds: TRect; AText: String);
    procedure Draw; virtual;
  end;

implementation

constructor TMenuBar.Init(Bounds: TRect; AItems: String);
begin
  inherited Init(Bounds);
  ItemsText := AItems;
end;

procedure TMenuBar.Draw;
begin
  WriteLn('[TV MenuBar] ', ItemsText);
end;

constructor TStatusLine.Init(Bounds: TRect; AText: String);
begin
  inherited Init(Bounds);
  StatusText := AText;
end;

procedure TStatusLine.Draw;
begin
  WriteLn('[TV StatusLine] ', StatusText);
end;

end.
