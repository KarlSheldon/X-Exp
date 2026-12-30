unit AudioInput;
interface
uses Audio;

function AudioCaptureS16(Buf: Pointer; Bytes, RateHz: Cardinal): LongInt; external name 'bp7_aud_capture_s16';
function AudioCaptureRMS(Buf: Pointer; Samples: LongInt): LongInt; external name 'bp7_aud_calc_rms';

implementation
end.
