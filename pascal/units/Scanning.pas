unit Scanning;
interface
uses Devices;

{$I scanning.inc}

function ScannerGetStatus(OutPtr: Pointer): LongInt; external name 'bp7_scan_get_status';
function ScannerPreviewPixels: LongInt; external name 'bp7_scan_preview_pixels';

implementation
end.
