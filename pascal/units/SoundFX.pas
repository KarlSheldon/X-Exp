unit SoundFX;
interface
uses Exec, Audio;

function  OpenSoundFX: Pointer; external name 'bp7_sfx_open';
function  SFXGenWave(Dst: Pointer; Frames, FreqHz, WaveType, RateHz: LongInt): LongInt; external name 'bp7_sfx_gen_wave';
procedure SFXEcho(Buf: Pointer; Frames, DelaySamples, FeedbackPct: LongInt); external name 'bp7_sfx_echo';
procedure SFXLowPass(Buf: Pointer; Frames, AlphaQ8: LongInt); external name 'bp7_sfx_lowpass';
procedure SFXMixInto(Dst, Src: Pointer; Frames, GainQ8: LongInt); external name 'bp7_sfx_mix_into';

implementation
end.
