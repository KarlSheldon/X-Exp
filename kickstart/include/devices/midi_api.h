#ifndef DEVICES_MIDI_API_H
#define DEVICES_MIDI_API_H

#include "exec/types.h"
#include "utility/tagitem.h"
#include <stdint.h>

/* Clean-room USB-MIDI 1.0, midi.device v40.1, CAMD v40.1 & SMF DataType API
 * Freestanding & MSVC C11 safe (zero floats, zero VLAs, zero POSIX deps). */

/* Forward declarations */
struct Task;
struct Hook;
struct Image;
struct IORequest;
struct dt_object;

/* ==================== USB-MIDI 1.0 Event Packet (4-byte BE) ==================== */
#define USB_MIDI_CIN_MISC         0x00U
#define USB_MIDI_CIN_CABLE_EVT    0x01U
#define USB_MIDI_CIN_SYSCOM2      0x02U
#define USB_MIDI_CIN_SYSCOM3      0x03U
#define USB_MIDI_CIN_SYSEX_START  0x04U
#define USB_MIDI_CIN_SYSEX_END1   0x05U
#define USB_MIDI_CIN_SYSEX_END2   0x06U
#define USB_MIDI_CIN_SYSEX_END3   0x07U
#define USB_MIDI_CIN_NOTE_OFF     0x08U
#define USB_MIDI_CIN_NOTE_ON      0x09U
#define USB_MIDI_CIN_POLY_PRESS   0x0AU
#define USB_MIDI_CIN_CTRL_CHANGE  0x0BU
#define USB_MIDI_CIN_PROG_CHANGE  0x0CU
#define USB_MIDI_CIN_CHAN_PRESS   0x0DU
#define USB_MIDI_CIN_PITCH_BEND   0x0EU
#define USB_MIDI_CIN_SINGLE_BYTE  0x0FU

static inline uint32_t usb_midi_pack_pkt(uint8_t cable, uint8_t cin, uint8_t b0, uint8_t b1, uint8_t b2) {
    return (((uint32_t)((cable & 0x0FU) << 4) | (uint32_t)(cin & 0x0FU)) << 24) |
           ((uint32_t)b0 << 16) | ((uint32_t)b1 << 8) | (uint32_t)b2;
}

/* ==================== midi.device v40.1 Commands ==================== */
#define MIDI_CMD_GETINFO      0x8001U
#define MIDI_CMD_SETTHRU      0x8002U
#define MIDI_CMD_GETSTATS     0x8003U
#define MIDI_CMD_INJECT       0x8004U
#define MIDI_CMD_SETLOOPBACK  0x8005U

/* Stateful raw MIDI byte stream <-> 4-byte USB-MIDI Event Packet converter */
typedef struct midi_stream_parser {
    uint8_t cable;
    uint8_t running_status;
    uint8_t data[3];
    uint8_t count;
    uint8_t expected;
    uint8_t in_sysex;
    uint8_t sysex_buf[3];
    uint8_t sysex_len;
} midi_stream_parser_t;

typedef struct midi_prefs {
    uint8_t  thru_enable;
    uint8_t  loopback_enable;
    uint8_t  sysex_thru;
    uint8_t  in_cable;
    uint8_t  out_cable;
    uint8_t  auto_usb_out;
    uint8_t  synth_volume;    /* 0..100 */
    uint8_t  pad0;
    uint16_t chan_mask;       /* bit0..bit15 = ch 1..16 */
    uint16_t pad1;
} midi_prefs_t;

typedef struct midi_stats {
    uint8_t  hw_present;
    uint8_t  usb_hw;
    uint8_t  thru_on;
    uint8_t  loopback_on;
    uint32_t tx_packets;
    uint32_t rx_packets;
    uint32_t thru_packets;
    char     dev_info[128];
} midi_stats_t;

/* Core USB-MIDI & parser APIs */
void     midi_parser_init(midi_stream_parser_t *p, uint8_t cable);
int      midi_parser_feed(midi_stream_parser_t *p, uint8_t byte, uint32_t *out_pkt);
uint8_t  usb_midi_packet_len(uint32_t pkt);
uint32_t usb_midi_pack_msg(uint8_t cable, uint8_t status, uint8_t d1, uint8_t d2);

void     midi_subsystem_init(void);
void     midi_prefs_get(midi_prefs_t *out);
void     midi_prefs_set(const midi_prefs_t *in);
int      midi_prefs_load(void);
int      midi_prefs_save(BOOL save_envarc);
void     midi_get_stats(midi_stats_t *out);
void     midi_reset_hw(void);
void     midi_set_thru(BOOL on);
void     midi_set_loopback(BOOL on);
int      midi_usb_send_packet(uint32_t pkt);
int      midi_usb_recv_packet(uint32_t *out_pkt);
int      midi_usb_inject_rx(uint32_t pkt);
uint32_t midi_usb_read_tx_capture(uint32_t *out, uint32_t max_pkts);
int      midi_usb_send_bytes(uint8_t cable, const uint8_t *buf, uint32_t len);
int      midi_usb_recv_bytes(uint8_t *buf, uint32_t max_len);
void     midi_send_test_note(uint8_t cable, uint8_t ch, uint8_t note, uint8_t vel);
void     midi_send_test_sysex(uint8_t cable);
LONG     midi_dev_dispatch(struct IORequest *ior);

/* SMF / RIFF-RMID DataType decoder & USB-MIDI streamer */
int      dt_decode_midi(const UBYTE *data, ULONG len, struct dt_object *out);
int      midi_play_smf_to_usb(const UBYTE *data, ULONG len, uint8_t cable, uint32_t *out_events);

#ifndef PFS3_FREESTANDING
void     midi_host_reset(void);
#endif

/* ==================== CAMD v40.1 Compatibility Layer ==================== */
#ifndef MIDI_CAMD_H
#define MIDI_CAMD_H

enum {
    CD_Linkages = 0,
    CD_NLocks   = 1
};

typedef union {
    ULONG l[2];
    UBYTE b[4];
} MidiMsg;

#define mm_Msg    l[0]
#define mm_Time   l[1]
#define mm_Status b[0]
#define mm_Data1  b[1]
#define mm_Data2  b[2]
#define mm_Port   b[3]
#define mm_Data   b

struct MidiCluster {
    struct Node mcl_Node;
    WORD        mcl_Participants;
    struct List mcl_Receivers;
    struct List mcl_Senders;
    WORD        mcl_PublicParticipants;
    UWORD       mcl_Flags;
};

struct MidiLink {
    struct Node         ml_Node;
    WORD                ml_Pad;
    struct MinNode      ml_OwnerNode;
    struct MidiNode    *ml_MidiNode;
    struct MidiCluster *ml_Location;
    char               *ml_ClusterComment;
    UBYTE               ml_Flags;
    UBYTE               ml_PortID;
    UWORD               ml_ChannelMask;
    ULONG               ml_EventTypeMask;
    union {
        UBYTE b[4];
        ULONG sxf_Packed;
    } ml_SysExFilter;
    APTR                ml_ParserData;
    APTR                ml_UserData;
};

struct MidiNode {
    struct Node     mi_Node;
    UWORD           mi_ClientType;
    struct Image   *mi_Image;
    struct MinList  mi_OutLinks;
    struct MinList  mi_InLinks;
    struct Task    *mi_SigTask;
    struct Hook    *mi_ReceiveHook;
    struct Hook    *mi_ParticipantHook;
    BYTE            mi_ReceiveSigBit;
    BYTE            mi_ParticipantSigBit;
    UBYTE           mi_ErrFilter;
    UBYTE           mi_Alignment[1];
    ULONG          *mi_TimeStamp;
    ULONG           mi_MsgQueueSize;
    ULONG           mi_SysExQueueSize;
};

struct ClusterNotifyNode {
    struct MinNode cnn_Node;
    struct Task   *cnn_Task;
    BYTE           cnn_SigBit;
    UBYTE          pad[3];
};

enum {
    MLTYPE_Receiver = 0,
    MLTYPE_Sender   = 1,
    MLTYPE_NTypes   = 2
};

#define MLF_Sender      (1U << 0)
#define MLF_PartChange  (1U << 1)
#define MLF_PrivateLink (1U << 2)
#define MLF_DeviceLink  (1U << 3)

#define MLINK_Base         (TAG_USER + 65U)
#define MLINK_Location     (MLINK_Base + 0U)
#define MLINK_ChannelMask  (MLINK_Base + 1U)
#define MLINK_EventMask    (MLINK_Base + 2U)
#define MLINK_UserData     (MLINK_Base + 3U)
#define MLINK_Comment      (MLINK_Base + 4U)
#define MLINK_PortID       (MLINK_Base + 5U)
#define MLINK_Private      (MLINK_Base + 6U)
#define MLINK_Priority     (MLINK_Base + 7U)
#define MLINK_SysExFilter  (MLINK_Base + 8U)
#define MLINK_SysExFilterX (MLINK_Base + 9U)
#define MLINK_Parse        (MLINK_Base + 10U)
#define MLINK_Reserved     (MLINK_Base + 11U)
#define MLINK_ErrorCode    (MLINK_Base + 12U)
#define MLINK_Name         (MLINK_Base + 13U)

#define MIDI_Base          (TAG_USER + 65U)
#define MIDI_Name          (MIDI_Base + 0U)
#define MIDI_SignalTask    (MIDI_Base + 1U)
#define MIDI_RecvHook      (MIDI_Base + 2U)
#define MIDI_PartHook      (MIDI_Base + 3U)
#define MIDI_RecvSignal    (MIDI_Base + 4U)
#define MIDI_PartSignal    (MIDI_Base + 5U)
#define MIDI_MsgQueue      (MIDI_Base + 6U)
#define MIDI_SysExSize     (MIDI_Base + 7U)
#define MIDI_TimeStamp     (MIDI_Base + 8U)
#define MIDI_ErrFilter     (MIDI_Base + 9U)
#define MIDI_ClientType    (MIDI_Base + 10U)
#define MIDI_Image         (MIDI_Base + 11U)
#define MIDI_ErrorCode     (MIDI_Base + 12U)

#define CMF_Note       (1UL << 0)
#define CMF_Prog       (1UL << 1)
#define CMF_PitchBend  (1UL << 2)
#define CMF_Ctrl       (0x3FUL << 3)
#define CMF_Mode       (1UL << 9)
#define CMF_ChanPress  (1UL << 10)
#define CMF_PolyPress  (1UL << 11)
#define CMF_RealTime   (1UL << 12)
#define CMF_SysCom     (1UL << 13)
#define CMF_SysEx      (1UL << 14)
#define CMF_All        0x7FFFUL

#define CMEF_MsgErr       (1UL << 0)
#define CMEF_BufferFull   (1UL << 1)
#define CMEF_SysExFull    (1UL << 2)
#define CMEF_ParseMem     (1UL << 3)
#define CMEF_RecvErr      (1UL << 4)
#define CMEF_RecvOverflow (1UL << 5)
#define CMEF_SysExTooBig  (1UL << 6)
#endif /* MIDI_CAMD_H */

struct MidiDeviceData;

/* CAMD v40.1 library functions (34 LVOs -30..-228) */
#if !defined(_INLINE_CAMD_H) && !defined(CLIB_CAMD_PROTOS_H)
APTR                LockCAMD(ULONG locknum);
void                UnlockCAMD(APTR lock);
struct MidiNode    *CreateMidiA(const struct TagItem *tags);
void                DeleteMidi(struct MidiNode *mn);
BOOL                SetMidiAttrsA(struct MidiNode *mn, const struct TagItem *tags);
ULONG               GetMidiAttrsA(struct MidiNode *mn, const struct TagItem *tags);
struct MidiNode    *NextMidi(struct MidiNode *mn);
struct MidiNode    *FindMidi(CONST_STRPTR name);
void                FlushMidi(struct MidiNode *mn);
struct MidiLink    *AddMidiLinkA(struct MidiNode *mn, LONG type, const struct TagItem *tags);
void                RemoveMidiLink(struct MidiLink *ml);
BOOL                SetMidiLinkAttrsA(struct MidiLink *ml, const struct TagItem *tags);
ULONG               GetMidiLinkAttrsA(struct MidiLink *ml, const struct TagItem *tags);
struct MidiLink    *NextClusterLink(struct MidiCluster *mc, struct MidiLink *ml, LONG type);
struct MidiLink    *NextMidiLink(struct MidiNode *mn, struct MidiLink *ml, LONG type);
BOOL                MidiLinkConnected(struct MidiLink *ml);
struct MidiCluster *NextCluster(struct MidiCluster *mc);
struct MidiCluster *FindCluster(CONST_STRPTR name);
void                PutMidi(struct MidiLink *ml, LONG msgdata);
BOOL                GetMidi(struct MidiNode *mn, MidiMsg *msg);
BOOL                WaitMidi(struct MidiNode *mn, MidiMsg *msg);
void                PutSysEx(struct MidiLink *ml, UBYTE *buffer);
ULONG               GetSysEx(struct MidiNode *mn, UBYTE *buffer, ULONG length);
ULONG               QuerySysEx(struct MidiNode *mn);
void                SkipSysEx(struct MidiNode *mn);
UBYTE               GetMidiErr(struct MidiNode *mn);
WORD                MidiMsgType(MidiMsg *msg);
WORD                MidiMsgLen(ULONG status);
void                ParseMidi(struct MidiLink *ml, UBYTE *buffer, ULONG length);
struct MidiDeviceData *OpenMidiDevice(UBYTE *name);
void                CloseMidiDevice(struct MidiDeviceData *mdd);
int                 RethinkCAMD(void);
void                StartClusterNotify(struct ClusterNotifyNode *node);
void                EndClusterNotify(struct ClusterNotifyNode *node);
#endif /* !_INLINE_CAMD_H && !CLIB_CAMD_PROTOS_H */

#endif /* DEVICES_MIDI_API_H */
