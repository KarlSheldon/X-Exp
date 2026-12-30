unit Dialogs;
{$MODE TP}
interface
uses Objects, Drivers, Views;

type
  PStaticText = ^TStaticText;
  TStaticText = object(TView)
    Text: String[120];
    constructor Init(Bounds: TRect; AText: String);
    procedure Draw; virtual;
  end;

  PButton = ^TButton;
  TButton = object(TView)
    Caption: String[40];
    Command: Word;
    constructor Init(Bounds: TRect; ACaption: String; ACommand: Word);
    procedure Draw; virtual;
  end;

  PDialog = ^TDialog;
  TDialog = object(TWindow)
    constructor Init(Bounds: TRect; ATitle: String);
    procedure Draw; virtual;
  end;

implementation

constructor TStaticText.Init(Bounds: TRect; AText: String);
begin
  inherited Init(Bounds);
  Text := AText;
end;

procedure TStaticText.Draw;
begin
  WriteLn('  [TV Label] ', Text);
end;

constructor TButton.Init(Bounds: TRect; ACaption: String; ACommand: Word);
begin
  inherited Init(Bounds);
  Caption := ACaption;
  Command := ACommand;
end;

procedure TButton.Draw;
begin
  WriteLn('  [TV Button] [ ', Caption, ' ] (cmd=', Command, ')');
end;

constructor TDialog.Init(Bounds: TRect; ATitle: String);
begin
  inherited Init(Bounds, ATitle, 0);
end;

procedure TDialog.Draw;
begin
  WriteLn('[TV Dialog] ', Title, ' (', Size.X, 'x', Size.Y, ')');
  inherited Draw;
end;

end.
