{ scanning.inc - Scanner.device & Canon/HP/Epson Constants }
const
  SCAN_MODE_COLOR = 0;
  SCAN_MODE_GRAY  = 1;
  SCAN_MODE_BW    = 2;

  SCAN_TRANS_USB  = 0;
  SCAN_TRANS_WIFI = 1;

type
  TScannerStatus = record
    DriverID: Byte;
    Transport: Byte;
    ColorMode: Byte;
    OutFormat: Byte;
    DPI: Word;
    NetPort: Word;
  end;
