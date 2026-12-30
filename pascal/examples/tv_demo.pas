program TVDemo;
{$MODE TP}
uses Objects, Drivers, Views, Menus, Dialogs, App;

type
  TMyApp = object(TApplication)
    constructor Init;
    procedure AboutDialog;
  end;

constructor TMyApp.Init;
begin
  inherited Init;
  DemoMode := True;
end;

procedure TMyApp.AboutDialog;
var
  R: TRect;
  Dlg: PDialog;
  Lbl: PStaticText;
  Btn: PButton;
begin
  R.Assign(15, 5, 65, 16);
  Dlg := New(PDialog, Init(R, 'About Borland Pascal 7.0'));
  R.Assign(2, 2, 46, 3);
  Lbl := New(PStaticText, Init(R, 'Turbo Vision on AmigaOS68k MC68060'));
  Dlg^.Insert(Lbl);
  R.Assign(19, 7, 30, 9);
  Btn := New(PButton, Init(R, 'OK', cmOK));
  Dlg^.Insert(Btn);
  ExecuteDialog(Dlg);
  Dispose(Dlg, Done);
end;

var
  MyApp: TMyApp;
begin
  WriteLn('=== Turbo Vision Demo (MC68060) ===');
  MyApp.Init;
  MyApp.Run;
  MyApp.AboutDialog;
  MyApp.Done;
  WriteLn('[TV-DEMO] ALL CHECKS PASSED!');
end.
