unit App;
{$MODE TP}
interface
uses Objects, Drivers, Views, Menus;

type
  TApplication = object(TGroup)
    MenuBar: PMenuBar;
    StatusLine: PStatusLine;
    Running: Boolean;
    DemoMode: Boolean;
    constructor Init;
    destructor Done; virtual;
    procedure InitMenuBar; virtual;
    procedure InitStatusLine; virtual;
    procedure Run; virtual;
    procedure HandleEvent(var Event: TEvent); virtual;
    function  ExecuteDialog(Dlg: PView): Word;
  end;

implementation

constructor TApplication.Init;
var
  R: TRect;
begin
  R.Assign(0, 0, 80, 25);
  inherited Init(R);
  MenuBar := nil;
  StatusLine := nil;
  Running := True;
  DemoMode := False;
  InitMenuBar;
  InitStatusLine;
end;

destructor TApplication.Done;
begin
  if MenuBar <> nil then Dispose(MenuBar, Done);
  if StatusLine <> nil then Dispose(StatusLine, Done);
  inherited Done;
end;

procedure TApplication.InitMenuBar;
var
  R: TRect;
begin
  R.Assign(0, 0, 80, 1);
  MenuBar := New(PMenuBar, Init(R, 'File  Edit  Search  Run  Compile  Options  Help'));
end;

procedure TApplication.InitStatusLine;
var
  R: TRect;
begin
  R.Assign(0, 24, 80, 25);
  StatusLine := New(PStatusLine, Init(R, 'Alt+X Exit  F9 Make  Ctrl+F9 Run  F1 Help'));
end;

procedure TApplication.HandleEvent(var Event: TEvent);
begin
  inherited HandleEvent(Event);
  if (Event.What = evCommand) and (Event.Command = cmQuit) then Running := False;
end;

function TApplication.ExecuteDialog(Dlg: PView): Word;
begin
  if Dlg <> nil then Dlg^.Draw;
  ExecuteDialog := 10;
end;

procedure TApplication.Run;
var
  Ev: TEvent;
begin
  if MenuBar <> nil then MenuBar^.Draw;
  Draw;
  if StatusLine <> nil then StatusLine^.Draw;
  if DemoMode then
  begin
    Ev.What := evCommand;
    Ev.Command := cmQuit;
    HandleEvent(Ev);
  end;
end;

end.
