unit AHI;
interface
uses Audio;

function AHIDefaultRate: LongInt; external name 'bp7_ahi_default_rate';
function AHICanRecord: LongInt; external name 'bp7_ahi_can_record';
function AHIPlayPCM(Buf: Pointer; Bytes, RateHz: Cardinal): LongInt; external name 'bp7_aud_play_s16';

implementation
end.
