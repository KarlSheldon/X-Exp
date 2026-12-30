/* Example 08: USB-MIDI 1.0 (midi.device v40.1) & CAMD v40.1 Hunk demo. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/camd.h>
#include <midi/camd.h>
#include <amigaos68k/midi_usb.h>
#include <utility/tagitem.h>

struct Library *CamdBase = NULL;

static void put_u32(ULONG v) {
    char buf[16];
    int i = 0;
    if (v == 0) { PutStr("0"); return; }
    while (v > 0 && i < 15) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) { char s[2] = { buf[--i], 0 }; PutStr(s); }
}

int main(void) {
    int fails = 0;

    CamdBase = OpenLibrary((STRPTR)"camd.library", 37);
    if (!CamdBase) {
        PutStr("[NDK-08] FAIL: OpenLibrary camd.library\n");
        return 10;
    }

    APTR lk = LockCAMD(CD_Linkages);
    struct MidiCluster *cl = NULL;
    int cl_count = 0;
    while ((cl = NextCluster(cl)) != NULL) {
        cl_count++;
        if (cl->mcl_Node.ln_Name) {
            PutStr("[NDK-08] Cluster: ");
            PutStr((CONST_STRPTR)cl->mcl_Node.ln_Name);
            PutStr("\n");
        }
    }
    struct MidiCluster *usb_out = FindCluster((CONST_STRPTR)"usbmidi.out.0");
    if (cl_count < 3 || !usb_out) {
        PutStr("[NDK-08] FAIL: expected USB-MIDI clusters\n");
        fails++;
    }
    if (lk) UnlockCAMD(lk);

    /* Validate MidiMsgLen & MidiMsgType helpers */
    if (MidiMsgLen(0x90) != 3 || MidiMsgLen(0xC0) != 2 || MidiMsgLen(0xF8) != 1) {
        PutStr("[NDK-08] FAIL: MidiMsgLen\n");
        fails++;
    }

    struct MidiNode *mn = CreateMidi(
        MIDI_Name, (ULONG)"NDK08Demo",
        MIDI_MsgQueue, 64,
        MIDI_SysExSize, 256,
        TAG_DONE);
    if (!mn) {
        PutStr("[NDK-08] FAIL: CreateMidi\n");
        fails++;
    } else {
        struct MidiLink *tx = AddMidiLink(mn, MLTYPE_Sender,
            MLINK_Location, (ULONG)"usbmidi.out.0",
            MLINK_Name, (ULONG)"ndk08.tx",
            TAG_DONE);
        struct MidiLink *rx = AddMidiLink(mn, MLTYPE_Receiver,
            MLINK_Location, (ULONG)"loop.ndk08",
            MLINK_Name, (ULONG)"ndk08.rx",
            TAG_DONE);
        struct MidiLink *ltx = AddMidiLink(mn, MLTYPE_Sender,
            MLINK_Location, (ULONG)"loop.ndk08",
            MLINK_Name, (ULONG)"ndk08.ltx",
            TAG_DONE);

        if (!tx || !rx || !ltx) {
            PutStr("[NDK-08] FAIL: AddMidiLink\n");
            fails++;
        } else {
            /* Send Note On / Note Off out to USB-MIDI */
            PutMidi(tx, (LONG)0x903C6400UL);
            PutMidi(tx, (LONG)0x803C0000UL);

            /* Verify internal cluster PutMidi/GetMidi routing */
            PutMidi(ltx, (LONG)0x90407000UL);
            MidiMsg mm;
            mm.l[0] = 0; mm.l[1] = 0;
            if (!GetMidi(mn, &mm) || mm.b[0] != 0x90 || mm.b[1] != 0x40 || mm.b[2] != 0x70) {
                PutStr("[NDK-08] FAIL: GetMidi cluster loopback\n");
                fails++;
            } else {
                PutStr("[NDK-08] CAMD PutMidi/GetMidi cluster loopback OK\n");
            }

            /* Verify SysEx send & receive */
            static UBYTE sysex_msg[6] = { 0xF0, 0x7D, 0x01, 0x02, 0x03, 0xF7 };
            UBYTE sysex_rx[16];
            PutSysEx(ltx, sysex_msg);
            ULONG qlen = QuerySysEx(mn);
            ULONG got = GetSysEx(mn, sysex_rx, sizeof(sysex_rx));
            if (qlen < 6 || got != 6 || sysex_rx[0] != 0xF0 || sysex_rx[5] != 0xF7) {
                PutStr("[NDK-08] FAIL: SysEx loopback got=");
                put_u32(got);
                PutStr("\n");
                fails++;
            } else {
                PutStr("[NDK-08] CAMD PutSysEx/GetSysEx OK (6 bytes)\n");
            }

            RemoveMidiLink(ltx);
            RemoveMidiLink(rx);
            RemoveMidiLink(tx);
        }
        DeleteMidi(mn);
    }

    CloseLibrary(CamdBase);

    /* Direct midi.device v40.1 CMD_WRITE + MIDI_CMD_SETTHRU test */
    struct MsgPort *mp = CreateMsgPort();
    struct IOStdReq *ior = mp ? (struct IOStdReq *)CreateIORequest(mp, sizeof(struct IOStdReq)) : NULL;
    if (!mp || !ior) {
        PutStr("[NDK-08] FAIL: CreateMsgPort/CreateIORequest\n");
        return 10;
    }
    if (OpenDevice((STRPTR)"midi.device", 0, (struct IORequest *)ior, 0) != 0) {
        PutStr("[NDK-08] FAIL: OpenDevice midi.device\n");
        DeleteIORequest((struct IORequest *)ior);
        DeleteMsgPort(mp);
        return 10;
    }
    ior->io_Command = MIDI_CMD_SETTHRU;
    ior->io_Offset = 1;
    ior->io_Length = 0;
    ior->io_Data = NULL;
    if (DoIO((struct IORequest *)ior) != 0) {
        PutStr("[NDK-08] FAIL: MIDI_CMD_SETTHRU\n");
        fails++;
    }
    static UBYTE raw_midi[6] = { 0x90, 64, 100, 0x80, 64, 0 };
    ior->io_Command = CMD_WRITE;
    ior->io_Data = raw_midi;
    ior->io_Length = 6;
    if (DoIO((struct IORequest *)ior) != 0 || ior->io_Actual != 6) {
        PutStr("[NDK-08] FAIL: midi.device CMD_WRITE\n");
        fails++;
    } else {
        PutStr("[NDK-08] midi.device CMD_WRITE + MIDI_CMD_SETTHRU OK\n");
    }
    CloseDevice((struct IORequest *)ior);
    DeleteIORequest((struct IORequest *)ior);
    DeleteMsgPort(mp);

    if (fails == 0) {
        PutStr("[NDK-08] MIDI CAMD + DEVICE PASS!\n");
        return 0;
    }
    PutStr("[NDK-08] FAIL count=");
    put_u32((ULONG)fails);
    PutStr("\n");
    return 10;
}
