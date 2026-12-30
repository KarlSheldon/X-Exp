' AmigaBasic AHI Audio (BEEP, WAVE, SOUND) & Narrator Speech (TRANSLATE$, SAY) Demo
PRINT "Playing BEEP chime via AHI (ahi.device v4+)..."
BEEP

' Custom 256-sample waveform for voice 0
DIM Wave%(255)
FOR I = 0 TO 255
    Wave%(I) = INT(SIN(I * 6.2831853 / 256.0) * 120.0)
NEXT I
WAVE 0, Wave%
SOUND 440, 10, 200, 0
WAVE 0, SIN

' Multi-voice chord using SOUND WAIT / SOUND RESUME
PRINT "Playing C-major chord via SOUND WAIT / SOUND RESUME..."
SOUND WAIT
SOUND 261.63, 12, 180, 0
SOUND 329.63, 12, 180, 1
SOUND 392.00, 12, 180, 2
SOUND RESUME

' Speech via translator.library (with fallback) and narrator.device
PH$ = TRANSLATE$("Hello Amiga 68060")
PRINT "Phonemes: "; PH$
SAY PH$

' SAY with 9-element mode array:
' (pitch, mode, rate, sex, sampfreq, volume, channel, async, mouths)
DIM Mode%(8)
Mode%(0) = 130
Mode%(1) = 0
Mode%(2) = 160
Mode%(3) = 0
Mode%(4) = 22200
Mode%(5) = 64
Mode%(6) = 0
Mode%(7) = 0
Mode%(8) = 0
SAY PH$, Mode%

PRINT "Audio/Speech demo completed cleanly."
END
