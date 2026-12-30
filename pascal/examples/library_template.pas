program LibraryTemplate;
{ Minimal AmigaOS68k shared library skeleton using DriverKit. }
uses Exec, DriverKit;

var
  RT: TDriverRomTag;
  TaskPtr: Pointer;
begin
  BuildRomTag(@RT, 0, 1, NT_LIBRARY);
  TaskPtr := FindTask;
  WriteLn('LIBRARY_TEMPLATE_OK magic=', (RT.MatchWord shr 16), ' task=', (TaskPtr <> nil));
end.
