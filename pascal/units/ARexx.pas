unit ARexx;
interface

{$I arexx.inc}

function OpenRexxSysLib: Pointer; external name 'bp7_rexx_open_lib';
function RexxSendCmd(const PortName, Cmd: ShortString; var OutRes: ShortString): LongInt; external name 'bp7_rexx_send_cmd';
function RexxExecInline(const Script: ShortString; var OutRes: ShortString): LongInt; external name 'bp7_rexx_exec_inline';
function RexxPortOpen(const BaseName: ShortString; var OutPortName: ShortString): LongInt; external name 'bp7_rexx_port_open';
function RexxPortPoll(Handle: LongInt; var OutCmd: ShortString): LongInt; external name 'bp7_rexx_port_poll';
function RexxPortReply(Handle, MsgID, RC: LongInt; const ResStr: ShortString): LongInt; external name 'bp7_rexx_port_reply';
function RexxPortClose(Handle: LongInt): LongInt; external name 'bp7_rexx_port_close';

implementation
end.
