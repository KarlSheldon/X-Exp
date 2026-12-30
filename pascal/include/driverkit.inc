{ driverkit.inc - Clean-Room Amiga Device Driver & Shared Library Template Types }
const
  RTC_MATCHWORD = $4AFC;
  NT_LIBRARY    = 9;
  NT_DEVICE     = 3;

  CMD_INVALID   = 0;
  CMD_RESET     = 1;
  CMD_READ      = 2;
  CMD_WRITE     = 3;
  CMD_UPDATE    = 4;
  CMD_CLEAR     = 5;
  CMD_STOP      = 6;
  CMD_START     = 7;
  CMD_FLUSH     = 8;

type
  TDriverRomTag = record
    MatchWord: Cardinal;
    MatchTag: Cardinal;
    EndSkip: Cardinal;
    MetaFlags: Cardinal;
  end;
