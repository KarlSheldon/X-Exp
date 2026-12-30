# USB-MIDI 1.0, `midi.device`, `camd.library` & MIDI DataType

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

AmigaOS68k provides a clean-room USB-MIDI 1.0 stack spanning the host xHCI microkernel driver, a paravirtualized `PV_MIDI` bridge, `midi.device` v40.1, `camd.library` v40.1, the SMF/RMID DataType (`midi.datatype`), Workbench preferences (`SYS:Prefs/MIDI`), and AmigaDOS CLI utilities.

## Architecture

1. **Host USB-MIDI Driver (`host_ukernel/drivers/usb_midi.c`)**
   - Binds USB Audio/MIDI Streaming class `0x01` / subclass `0x03` devices via `xhci_usb.c` Bulk IN/OUT endpoints using standard 4-byte USB-MIDI 1.0 Event Packets (Cable Number + Code Index Number + up to 3 payload bytes).
   - Provides a built-in `virtual-usb-midi` fallback backend when no physical USB-MIDI interface is attached (including under QEMU, which has no built-in emulated USB-MIDI device).
   - Maintains 256-entry RX FIFO, 256-entry TX capture ring, hardware-level MIDI THROUGH forwarding (`IN -> THRU -> OUT`), and optional soft loopback.

2. **Paravirt MMIO Register Window (`PV_MIDI_BASE = 0xFF00A000`)**
   - `0x00`: Status (bit 0 present, bit 1 USB HW, bit 2 RX ready, bit 3 THRU on, bit 4 loopback)
   - `0x04`: TX Event Packet, `0x08`: RX Event Packet, `0x0C`: Command (`1..7`)
   - `0x10..0x1C`: `ARG0`, `BUF_PA`, `LEN`, `RES`
   - `0x20..0x28`: `TX_CNT`, `RX_CNT`, `THRU_CNT`

3. **`midi.device` v40.1**
   - Standard commands: `CMD_READ`, `CMD_WRITE`, `CMD_FLUSH`, `CMD_RESET`.
   - Extended commands (`<amigaos68k/midi_usb.h>` / `<devices/midi_api.h>`):
     - `MIDI_CMD_GETINFO` (`0x8001`): fills `midi_stats_t`
     - `MIDI_CMD_SETTHRU` (`0x8002`): enables/disables hardware MIDI THROUGH (`io_Offset`)
     - `MIDI_CMD_GETSTATS` (`0x8003`): fills `midi_stats_t`
     - `MIDI_CMD_INJECT` (`0x8004`): injects raw bytes or 4-byte packet into RX FIFO
     - `MIDI_CMD_SETLOOPBACK` (`0x8005`): toggles internal soft loopback

4. **`camd.library` v40.1 (34 LVOs, `-30..-228`)**
   - Pre-registered clusters: `usbmidi.in.0`, `usbmidi.out.0`, `usbmidi.thru.0`, `in.0`, `out.0`.
   - Supports `LockCAMD`/`UnlockCAMD`, `CreateMidiA`/`DeleteMidi`, `AddMidiLinkA`/`RemoveMidiLink`, `NextCluster`/`FindCluster`, `PutMidi`/`GetMidi`/`WaitMidi`, `PutSysEx`/`GetSysEx`/`QuerySysEx`/`SkipSysEx`, `MidiMsgType`/`MidiMsgLen`, `ParseMidi`, `OpenMidiDevice`/`CloseMidiDevice`, `RethinkCAMD`, and cluster notifications.
   - NDK headers: `<midi/camd.h>`, `<proto/camd.h>`, `<inline/camd.h>`, `<amigaos68k/midi_usb.h>`, and `NDK:Examples/AmigaOS68k/08_midi_camd_demo.c`.

5. **MIDI DataType (`SYS:Devs/DataTypes/MIDI`, `GID_SOUND`, ID `MIDI`)**
   - Recognizes Standard MIDI Files (`MThd`, Format 0/1/2) and RIFF-RMID (`RMID`/`data`) for `.mid`, `.midi`, `.smf`, `.rmi`.
   - Exposes `MDTA_MidiFormat`, `MDTA_MidiTracks`, `MDTA_MidiBPM`, and `MDTA_MidiEvents` via `GetDTAttrsA()`.
   - Includes a clean-room integer polyphonic General MIDI synthesizer (12 voices, 22050 Hz stereo, 128-note LUT) for local playback in MultiView, plus a `[MIDI Out]` button that streams the raw SMF sequence over USB-MIDI.

## CLI & Workbench Tools

- `MidiCtl STATUS | THRU ON|OFF | LOOPBACK ON|OFF | INJECT <hex...> | CAPTURE | TESTNOTE [note] [vel] [ch] | TESTSYSEX | RESET`
- `MidiPlay <file.mid> [USB|AUDIO|BOTH]`
- `MidiPrefs` (`SYS:Prefs/MIDI`, `Tools -> MIDI Prefs`, persisted in `ENV:/ENVARC:Sys/midi.prefs`)
- Sample file: `SYS:Samples/demo_song.mid` (SMF Type 1, 3 tracks, 120 BPM, 480 PPQ).
