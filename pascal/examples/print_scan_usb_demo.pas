program PrintScanUSBDemo;
{ Demonstrates SystemExt (CPU/MMU), HighMem, DataTypes, Commodities, Locale,
  Keymap, Printing, Scanning, and USB (poseidon.library + xHCI enum). }
uses SystemExt, MuManual, HighMem, DataTypes, Commodities, Locale, Keymap,
     Printing, Scanning, USB;

var
  CI: TCPUInfo;
  MI: THighMemInfo;
  PS: TPrinterStatus;
  SS: TScannerStatus;
  UsbCount: LongInt;
  ScanPx: LongInt;
  UsbName: ShortString;
  PPsd, PMmu, PDt, PCx, PLoc, PKm: Pointer;
begin
  QueryCPUInfo(@CI);
  QueryMemInfo(@MI);
  PMmu := OpenMMULib;
  PDt  := OpenDataTypes;
  PCx  := OpenCommodities;
  PLoc := OpenLocaleLib;
  PKm  := OpenKeymapLib;
  PPsd := OpenPoseidon;

  PrinterGetStatus(@PS);
  ScannerGetStatus(@SS);
  ScanPx := ScannerPreviewPixels;
  UsbCount := USBDeviceCount;
  USBDeviceName(1, UsbName);

  WriteLn('IO_USB_DEMO_OK hmem=', MI.HMemTotalMiB,
          ' prn_on=', PS.Online, ' scan_dpi=', SS.DPI, ' scan_px=', ScanPx,
          ' usb_cnt=', UsbCount, ' usb1=', UsbName,
          ' psd=', (PPsd <> nil), ' mmu=', (PMmu <> nil),
          ' dt=', (PDt <> nil), ' cx=', (PCx <> nil),
          ' loc=', (PLoc <> nil), ' km=', (PKm <> nil));
end.
