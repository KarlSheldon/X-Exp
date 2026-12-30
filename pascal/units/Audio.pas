unit Audio;
interface

{$I audio.inc}

function AudioPlayS16(Buf: Pointer; Bytes, RateHz: Cardinal): LongInt; external name 'bp7_aud_play_s16';
function AudioCalcRMS(Buf: Pointer; Samples: LongInt): LongInt; external name 'bp7_aud_calc_rms';

implementation
end.
