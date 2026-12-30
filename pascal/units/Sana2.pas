unit Sana2;
interface
uses Network;

function  Sana2QueryDevice(InfoPtr: Pointer): LongInt; external name 'bp7_sana2_query';
procedure Sana2GetMACStr(var OutMAC: ShortString); external name 'bp7_sana2_mac_str';

implementation
end.
