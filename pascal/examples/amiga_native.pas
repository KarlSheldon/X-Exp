program AmigaNative;
{$MODE TP}
uses Exec, AmigaDOS, Intuition;

var
  SB, IntBase: Pointer;
  FreeMemBytes: Cardinal;
begin
  WriteLn('=== Native AmigaOS68k Pascal Hunk Test ===');
  SB := GetSysBase;
  FreeMemBytes := AvailMem(MEMF_ANY);
  DOSPutStr('AmigaDOS PutStr OK from Borland Pascal!'#10);
  WriteLn('SysBase non-nil: ', SB <> nil, ' AvailMem=', FreeMemBytes);
  IntBase := OpenIntuition;
  if IntBase <> nil then
  begin
    WriteLn('Opened intuition.library OK!');
    CloseLibrary(IntBase);
  end;
  if (SB <> nil) and (FreeMemBytes > 0) and (IntBase <> nil) then
    WriteLn('[AMIGA-NATIVE] ALL CHECKS PASSED!')
  else
    Halt(1);
end.
