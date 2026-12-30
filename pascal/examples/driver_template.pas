program DriverTemplate;
{ Minimal AmigaOS68k Exec device driver skeleton using DriverKit. }
uses Exec, Devices, DriverKit;

var
  RT: TDriverRomTag;
  RC: LongInt;
begin
  BuildRomTag(@RT, 0, 1, NT_DEVICE);
  RC := DriverIOReply(0, 64);
  WriteLn('DRIVER_TEMPLATE_OK magic=', (RT.MatchWord shr 16), ' rc=', RC);
end.
