unit USB;
interface
uses Exec;

{$I usb.inc}

function  OpenPoseidon: Pointer; external name 'bp7_usb_open_poseidon';
function  USBDeviceCount: LongInt; external name 'bp7_usb_device_count';
function  USBDeviceIDs(Index: LongInt): Cardinal; external name 'bp7_usb_device_ids';
procedure USBDeviceName(Index: LongInt; var OutName: ShortString); external name 'bp7_usb_device_name';
function  USBEnumAll(OutBuf: Pointer; MaxDevs: LongInt): LongInt; external name 'bp7_usb_enum_all';

implementation
end.
