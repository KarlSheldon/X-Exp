{ network.inc - TCP/IP, Local Sockets, SANA-II & Internet Constants and Types }
const
  AF_INET_NET  = 2;
  SOCK_STREAM  = 1;
  SOCK_DGRAM   = 2;

  IPADDR_LOOPBACK = $7F000001;

  S2_WIRE_ETHERNET = 1;
  S2_ONLINE        = 1;

  BSDSOCKET_NAME = 'bsdsocket.library';
  AMIGANET_DEV   = 'amiganet.device';

type
  TSana2Info = record
    MTU: Cardinal;
    BPS: Cardinal;
    HWType: Cardinal;
    Flags: Cardinal;
    MAC: array[0..5] of Byte;
    Pad: array[0..1] of Byte;
  end;
