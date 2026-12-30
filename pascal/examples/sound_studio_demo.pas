program SoundStudioDemo;
{ Demonstrates SoundFX synthesis + echo/LPF, 4-ch ProTracker MOD mixing via
  ptreplay.library, MIDI note dispatch, AHI playback, and audio input capture + RMS. }
uses Audio, AHI, SoundFX, ModPlayer, Midi, AudioInput;

const
  FRAMES = 512;

var
  SfxBuf, CapBuf, ModRaw, ModOut: Pointer;
  SfxLib, ModH: Pointer;
  RmsSfx, RmsCap, RmsMod: LongInt;
  CapBytes, MidiSt, Mixed: LongInt;
  P: ^Byte;
  i: LongInt;
begin
  GetMem(SfxBuf, FRAMES * 4);
  GetMem(CapBuf, FRAMES * 4);
  GetMem(ModRaw, 1084 + 1024 + 64);
  GetMem(ModOut, 256 * 4);

  { 1. SoundFX synthesis + echo + lowpass }
  SfxLib := OpenSoundFX;
  SFXGenWave(SfxBuf, FRAMES, 440, SFX_WAVE_SINE, AUDIO_RATE_22K);
  SFXEcho(SfxBuf, FRAMES, 64, 40);
  SFXLowPass(SfxBuf, FRAMES, 180);
  RmsSfx := AudioCalcRMS(SfxBuf, FRAMES);

  { 2. Build minimal valid M.K. 4-ch MOD in memory & mix via ptreplay.library }
  FillChar(ModRaw^, 1084 + 1024 + 64, 0);
  P := ModRaw;
  Inc(P, 20 + 22); P^ := 0; Inc(P); P^ := 32; { sample 1 len = 32 words (64 bytes) }
  Inc(P, 2); P^ := 64;                        { sample 1 vol = 64 }
  P := ModRaw; Inc(P, 950); P^ := 1;          { song_len = 1 }
  P := ModRaw; Inc(P, 1080);
  P^ := Ord('M'); Inc(P); P^ := Ord('.'); Inc(P); P^ := Ord('K'); Inc(P); P^ := Ord('.');
  { Pattern 0 row 0 ch 0: sample 1 (hi=0, lo=1), period $1AC (428, C-2) }
  P := ModRaw; Inc(P, 1084);
  P^ := $01; Inc(P); P^ := $AC; Inc(P); P^ := $10; Inc(P); P^ := $00;
  { Sample 1 waveform (64 bytes) }
  P := ModRaw; Inc(P, 1084 + 1024);
  for i := 0 to 63 do
  begin
    if (i and 8) <> 0 then P^ := 90 else P^ := 166;
    Inc(P);
  end;
  ModH := ModSetup(ModRaw);
  Mixed := 0;
  RmsMod := 0;
  if ModH <> nil then
  begin
    Mixed := ModMixPCM(ModH, ModOut, 256);
    RmsMod := AudioCalcRMS(ModOut, 256 * 2);
    ModFree(ModH);
  end;

  { 3. MIDI + AHI playback & input capture }
  MidiSt := MidiStatus;
  MidiSendNote(0, 60, 100);
  AHIPlayPCM(SfxBuf, FRAMES * 2, AUDIO_RATE_22K);
  CapBytes := AudioCaptureS16(CapBuf, FRAMES * 4, AUDIO_RATE_22K);
  RmsCap := AudioCaptureRMS(CapBuf, FRAMES * 2);

  WriteLn('SOUND_STUDIO_OK sfx_lib=', (SfxLib <> nil),
          ' rms_sfx=', RmsSfx, ' mod_mixed=', Mixed, ' rms_mod=', RmsMod,
          ' midi=', MidiSt, ' cap=', CapBytes, ' rms_cap=', RmsCap,
          ' rec=', AHICanRecord);

  FreeMem(ModOut, 256 * 4);
  FreeMem(ModRaw, 1084 + 1024 + 64);
  FreeMem(CapBuf, FRAMES * 4);
  FreeMem(SfxBuf, FRAMES * 4);
end.
