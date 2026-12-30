{ printing.inc - Printer.device & Vendor Driver Constants }
const
  PRN_DRV_PDF          = 0;
  PRN_DRV_EPSON_9PIN   = 4;
  PRN_DRV_EPSON_24PIN  = 5;
  PRN_DRV_HP_PCL       = 6;
  PRN_DRV_CANON_BJC    = 7;

  PRN_TRANS_FILE       = 0;
  PRN_TRANS_USB        = 1;
  PRN_TRANS_WIFI_IPP   = 2;
  PRN_TRANS_RAW_9100   = 3;
  PRN_TRANS_BJNP       = 4;

type
  TPrinterStatus = record
    DriverMode: Byte;
    Transport: Byte;
    PaperSize: Byte;
    Orientation: Byte;
    Quality: Byte;
    ColorMode: Byte;
    Copies: Byte;
    Online: Byte;
    NetPort: Word;
    Pad: Word;
  end;
