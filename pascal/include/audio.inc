{ audio.inc - Sound, AHI, SoundFX, ProTracker MOD, MIDI & Input Constants }
const
  AUDIO_RATE_8K   = 8000;
  AUDIO_RATE_11K  = 11025;
  AUDIO_RATE_22K  = 22050;
  AUDIO_RATE_44K  = 44100;
  AUDIO_RATE_48K  = 48000;

  SFX_WAVE_SINE     = 0;
  SFX_WAVE_SQUARE   = 1;
  SFX_WAVE_SAW      = 2;
  SFX_WAVE_TRIANGLE = 3;
  SFX_WAVE_NOISE    = 4;

  MIDI_NOTE_ON  = $90;
  MIDI_NOTE_OFF = $80;
  MIDI_PROG_CHG = $C0;
  MIDI_CTRL_CHG = $B0;

  PTREPLAY_NAME     = 'ptreplay.library';
  AMIGASOUNDFX_NAME = 'amigasoundfx.library';

type
  TMidiEvent = record
    Status: Byte;
    Data1: Byte;
    Data2: Byte;
    Channel: Byte;
  end;
