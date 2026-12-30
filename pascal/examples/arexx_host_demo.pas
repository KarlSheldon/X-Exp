program ARexxHostDemo;
{ Demonstrates opening rexxsyslib.library, creating an ARexx host port,
  evaluating an inline ARexx script (RETURN 6 * 7 -> 42), and closing cleanly. }
uses ARexx;

var
  RxLib: Pointer;
  PortH, RC, CmdID: LongInt;
  PortName, EvalRes, CmdBuf: ShortString;
begin
  RxLib := OpenRexxSysLib;
  PortH := RexxPortOpen('PASCALHOST', PortName);
  RC := RexxExecInline('RETURN 6 * 7', EvalRes);
  CmdID := RexxPortPoll(PortH, CmdBuf);
  if PortH >= 0 then
    RexxPortClose(PortH);

  WriteLn('AREXX_HOST_OK lib=', (RxLib <> nil),
          ' port=', PortName, ' rc=', RC, ' eval=', EvalRes, ' poll=', CmdID);
end.
