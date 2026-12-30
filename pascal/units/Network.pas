unit Network;
interface

{$I network.inc}

function  OpenBSDSocket: Pointer; external name 'bp7_net_open_bsd';
function  NetSocket(Domain, SType, Proto: LongInt): LongInt; external name 'bp7_net_socket';
function  NetClose(FD: LongInt): LongInt; external name 'bp7_net_close';
function  NetBindLoopback(FD, Port: LongInt): LongInt; external name 'bp7_net_bind_loopback';
function  NetListen(FD, Backlog: LongInt): LongInt; external name 'bp7_net_listen';
function  NetAccept(FD: LongInt): LongInt; external name 'bp7_net_accept';
function  NetConnectIPv4(FD: LongInt; IPv4Host: Cardinal; Port: LongInt): LongInt; external name 'bp7_net_connect_ipv4';
function  NetSend(FD: LongInt; Buf: Pointer; Len: LongInt): LongInt; external name 'bp7_net_send';
function  NetRecv(FD: LongInt; Buf: Pointer; Len: LongInt): LongInt; external name 'bp7_net_recv';
function  NetSendToLoopback(FD: LongInt; Buf: Pointer; Len, Port: LongInt): LongInt; external name 'bp7_net_sendto_loopback';
function  NetRecvFrom(FD: LongInt; Buf: Pointer; Len: LongInt): LongInt; external name 'bp7_net_recvfrom';
function  NetParseIPv4(const S: ShortString): Cardinal; external name 'bp7_net_parse_ipv4';
procedure NetFormatIPv4(IPv4Host: Cardinal; var OutStr: ShortString); external name 'bp7_net_format_ipv4';
function  NetLoopbackTest(Port: LongInt): LongInt; external name 'bp7_net_local_loopback_test';

implementation
end.
