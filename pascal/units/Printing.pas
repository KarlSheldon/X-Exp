unit Printing;
interface
uses Devices;

{$I printing.inc}

function PrinterGetStatus(OutPtr: Pointer): LongInt; external name 'bp7_prn_get_status';
function PrinterPrintTestPage: LongInt; external name 'bp7_prn_print_test';

implementation
end.
