#ifndef DEVICES_AMIGA_DEVICES_H
#define DEVICES_AMIGA_DEVICES_H

/* Clean-room NDK 3.2R4 & SANA-II Rev 2/5 Exec .device structures, commands,
 * flags, error codes, and m68k ABI compile-time assertions. */

#include "exec/types.h"

/* ==================== trackdisk / block / scsi ==================== */
struct IOExtTD {
    struct IOStdReq iotd_Req;
    ULONG           iotd_Count;
    APTR            iotd_SecLabel;
};

struct DriveGeometry {
    ULONG dg_SectorSize;
    ULONG dg_TotalSectors;
    ULONG dg_Cylinders;
    ULONG dg_CylSectors;
    ULONG dg_Heads;
    ULONG dg_TrackSectors;
    ULONG dg_BufMemType;
    UBYTE dg_DeviceType;
    UBYTE dg_Flags;
    UWORD dg_Reserved;
};

#define DG_DIRECT_ACCESS     0U
#define DG_SEQUENTIAL_ACCESS 1U
#define DG_PRINTER           2U
#define DG_PROCESSOR         3U
#define DG_WORM              4U
#define DG_CDROM             5U
#define DG_SCANNER           6U
#define DG_OPTICAL_DISK      7U
#define DG_MEDIUM_CHANGER    8U
#define DG_COMMUNICATION     9U
#define DG_UNKNOWN           31U
#define DGB_REMOVABLE        0U
#define DGF_REMOVABLE        1U

#define DRIVE3_5             1U
#define DRIVE5_25            2U
#define DRIVE3_5_150RPM      3U

struct TDU_PublicUnit {
    struct Unit tdu_Unit;
    UWORD       tdu_Comp01Track;
    UWORD       tdu_Comp10Track;
    UWORD       tdu_Comp11Track;
    ULONG       tdu_StepDelay;
    ULONG       tdu_SettleDelay;
    UBYTE       tdu_RetryCnt;
    UBYTE       tdu_PubFlags;
    UWORD       tdu_CurrTrk;
    ULONG       tdu_CalibrateDelay;
    ULONG       tdu_Counter;
    ULONG       tdu_PostWriteDelay;
    ULONG       tdu_SideSelectDelay;
};

#define TDPB_NOCLICK 0U
#define TDPF_NOCLICK (1U << 0)

struct SCSICmd {
    UWORD *scsi_Data;
    ULONG  scsi_Length;
    ULONG  scsi_Actual;
    UBYTE *scsi_Command;
    UWORD  scsi_CmdLength;
    UWORD  scsi_CmdActual;
    UBYTE  scsi_Flags;
    UBYTE  scsi_Status;
    UBYTE *scsi_SenseData;
    UWORD  scsi_SenseLength;
    UWORD  scsi_SenseActual;
};

#define SCSIF_WRITE        0U
#define SCSIF_READ         1U
#define SCSIB_READ_WRITE   0U
#define SCSIF_NOSENSE      0U
#define SCSIF_AUTOSENSE    2U
#define SCSIF_OLDAUTOSENSE 6U
#define SCSIB_AUTOSENSE    1U
#define SCSIB_OLDAUTOSENSE 2U

#define HFERR_SelfUnit     40
#define HFERR_DMA          41
#define HFERR_Phase        42
#define HFERR_Parity       43
#define HFERR_SelTimeout   44
#define HFERR_BadStatus    45
#define HFERR_NoBoard      50

/* ==================== cd.device ==================== */
#define CD_MOTOR        9U
#define CD_SEEK         10U
#define CD_CHANGENUM    13U
#define CD_CHANGESTATE  14U
#define CD_PROTSTATUS   15U
#define CD_GETDRIVETYPE 18U
#define CD_GETNUMTRACKS 19U
#define CD_ADDCHANGEINT 20U
#define CD_REMCHANGEINT 21U
#define CD_GETGEOMETRY  22U
#define CD_EJECT        23U
#define CD_INFO         32U
#define CD_CONFIG       33U
#define CD_TOCMSF       34U
#define CD_TOCLSN       35U
#define CD_READXL       36U
#define CD_PLAYTRACK    37U
#define CD_PLAYMSF      38U
#define CD_PLAYLSN      39U
#define CD_PAUSE        40U
#define CD_SEARCH       41U
#define CD_QCODEMSF     42U
#define CD_QCODELSN     43U
#define CD_ATTENUATE    44U
#define CD_ADDFRAMEINT  45U
#define CD_REMFRAMEINT  46U

#define TAGCD_PLAYSPEED   0x0001U
#define TAGCD_READSPEED   0x0002U
#define TAGCD_READXLSPEED 0x0003U
#define TAGCD_SECTORSIZE  0x0004U
#define TAGCD_XLECC       0x0005U
#define TAGCD_EJECTRESET  0x0006U

#define CDSTSF_CLOSED    0x0001U
#define CDSTSF_DISK      0x0002U
#define CDSTSF_SPIN      0x0004U
#define CDSTSF_TOC       0x0008U
#define CDSTSF_CDROM     0x0010U
#define CDSTSF_PLAYING   0x0020U
#define CDSTSF_PAUSED    0x0040U
#define CDSTSF_SEARCH    0x0080U
#define CDSTSF_DIRECTION 0x0100U

#define CDERR_WriteProt    28
#define CDERR_NoDisk       29
#define CDERR_BadUnitNum   32
#define CDERR_InvalidState 37

struct CDInfo {
    UWORD PlaySpeed;
    UWORD ReadSpeed;
    UWORD ReadXLSpeed;
    UWORD SectorSize;
    UWORD XLECC;
    UWORD EjectReset;
    UWORD Reserved1[4];
    UWORD MaxSpeed;
    UWORD AudioPrecision;
    UWORD Status;
    UWORD Reserved2[4];
};

struct RMSF {
    UBYTE Reserved;
    UBYTE Minute;
    UBYTE Second;
    UBYTE Frame;
};

union LSNMSF {
    struct RMSF MSF;
    ULONG       LSN;
};

struct CDXL {
    struct MinNode Node;
    BYTE          *Buffer;
    LONG           Length;
    LONG           Actual;
    APTR           IntData;
    void         (*IntCode)(void);
};

struct TOCSummary {
    UBYTE        FirstTrack;
    UBYTE        LastTrack;
    union LSNMSF LeadOut;
};

struct TOCEntry {
    UBYTE        CtlAdr;
    UBYTE        Track;
    union LSNMSF Position;
};

struct QCode {
    UBYTE        CtlAdr;
    UBYTE        Track;
    UBYTE        Index;
    UBYTE        Zero;
    union LSNMSF TrackPosition;
    union LSNMSF DiskPosition;
};

/* ==================== clipboard.device ==================== */
#define CBERR_OBSOLETEID 1
#define PRIMARY_CLIP     0U

struct ClipboardUnitPartial {
    struct Node cu_Node;
    ULONG       cu_UnitNum;
};

struct SatisfyMsg {
    struct Message sm_Msg;
    UWORD          sm_Unit;
    LONG           sm_ClipID;
};

struct ClipHookMsg {
    ULONG chm_Type;
    LONG  chm_ChangeCmd;
    LONG  chm_ClipID;
};

/* Enhanced System-Wide Clipboard (16 units, up to 4 MiB, 64-entry history, IFF FTXT/MIME) */
#define CLIP_MAX_UNITS      16
#define CLIP_HIST_MAX       64
#define CLIP_HARD_MAX_BYTES (4U * 1024U * 1024U)

#define CLIP_FMT_EMPTY      0U
#define CLIP_FMT_TEXT       1U
#define CLIP_FMT_FTXT       2U
#define CLIP_FMT_HTML       3U
#define CLIP_FMT_ILBM       4U
#define CLIP_FMT_PNG        5U
#define CLIP_FMT_JPEG       6U
#define CLIP_FMT_AUDIO      7U
#define CLIP_FMT_PDF        8U
#define CLIP_FMT_FILES      9U
#define CLIP_FMT_BINARY     10U

#define CLIPF_PINNED        0x0001U
#define CLIPF_SENSITIVE     0x0002U
#define CLIPF_IFF           0x0004U
#define CLIPF_UNWRAP_FTXT   0x0008U
#define CLIPF_WRAP_FTXT     0x0010U
#define CLIPF_NO_HISTORY    0x0020U

struct SysClipPrefs {
    uint32_t enabled;
    uint32_t max_history;
    uint32_t max_item_kb;
    uint32_t default_unit;
    uint32_t monitor_all_units;
    uint32_t persist_history;
    uint32_t dedupe;
    uint32_t auto_ftxt_wrap;
    uint32_t auto_ftxt_unwrap;
    uint32_t strip_formatting;
    uint32_t trim_whitespace;
    uint32_t sync_posix_x11;
    uint32_t paused;
    uint32_t clear_sensitive_sec;
    uint32_t theme;
    char     hotkey[32];
    char     ignored_apps[128];
};

struct SysClipInfo {
    uint32_t unit;
    int32_t  clip_id;
    uint32_t len;
    uint32_t format;
    uint32_t flags;
    uint32_t timestamp;
    uint32_t hist_count;
    uint32_t paused;
    uint32_t total_mem_bytes;
    char     mime[32];
    char     source_app[32];
    char     preview[96];
};

struct SysClipHistEntry {
    uint32_t entry_id;
    uint32_t unit;
    uint32_t len;
    uint32_t format;
    uint32_t flags;
    uint32_t timestamp;
    uint32_t expires_sec;
    char     mime[32];
    char     source_app[32];
    char     preview[96];
};

ULONG sys_clip_size(int unit);
ULONG sys_clip_write(int unit, ULONG offset, const void *data, ULONG len);
ULONG sys_clip_write_ex(int unit, ULONG offset, const void *data, ULONG len, ULONG flags, const char *source_app);
ULONG sys_clip_read(int unit, ULONG offset, void *data, ULONG len);
ULONG sys_clip_read_ex(int unit, ULONG offset, void *data, ULONG len, ULONG flags, struct SysClipInfo *out_info);
void  sys_clip_clear(int unit);
int   sys_clip_get_info(int unit, struct SysClipInfo *out);
int   sys_clip_hist_count(void);
int   sys_clip_hist_get_meta(int idx, struct SysClipHistEntry *out);
ULONG sys_clip_hist_read_data(uint32_t entry_id, void *dst, ULONG cap);
int   sys_clip_hist_activate(uint32_t entry_id, int target_unit);
int   sys_clip_hist_set_pin(uint32_t entry_id, BOOL pinned);
int   sys_clip_hist_delete(int32_t entry_id);
void  sys_clip_get_prefs(struct SysClipPrefs *out);
int   sys_clip_set_prefs(const struct SysClipPrefs *in, BOOL save_envarc);
int   sys_clip_format_status(char *out, size_t cap);
int   sys_clip_sync_disk(BOOL save);
void  sys_clip_set_hook(void (*fn)(int unit, const void *data, ULONG len));

/* ==================== console.device ==================== */
#define CONU_LIBRARY             (-1L)
#define CONU_STANDARD            0L
#define CONU_CHARMAP             1L
#define CONU_SNIPMAP             3L
#define CONFLAG_DEFAULT          0U
#define CONFLAG_NODRAW_ON_NEWSIZE 1U

#define CD_ASKKEYMAP             9U
#define CD_SETKEYMAP             10U
#define CD_ASKDEFAULTKEYMAP      11U
#define CD_SETDEFAULTKEYMAP      12U
#define CD_SETUPSCROLLBACK       13U
#define CD_SETSCROLLBACKPOSITION 14U

/* NDK 3.2R4 32-byte KeyMap (distinct from kickstart internal libraries/keymap.h) */
struct NDKKeyMap {
    UBYTE *km_LoKeyMapTypes;
    ULONG *km_LoKeyMap;
    UBYTE *km_LoCapsable;
    UBYTE *km_LoRepeatable;
    UBYTE *km_HiKeyMapTypes;
    ULONG *km_HiKeyMap;
    UBYTE *km_HiCapsable;
    UBYTE *km_HiRepeatable;
};

#define CONUNIT_MAXTABS 80

struct ConUnit {
    struct MsgPort   cu_MP;
    APTR             cu_Window;
    WORD             cu_XCP;
    WORD             cu_YCP;
    WORD             cu_XMax;
    WORD             cu_YMax;
    WORD             cu_XRSize;
    WORD             cu_YRSize;
    WORD             cu_XROrigin;
    WORD             cu_YROrigin;
    WORD             cu_XRExtant;
    WORD             cu_YRExtant;
    WORD             cu_XMinShrink;
    WORD             cu_YMinShrink;
    WORD             cu_XCCP;
    WORD             cu_YCCP;
    struct NDKKeyMap cu_KeyMapStruct;
    UWORD            cu_TabStops[CONUNIT_MAXTABS];
    BYTE             cu_Mask;
    BYTE             cu_FgPen;
    BYTE             cu_BgPen;
    BYTE             cu_AOLPen;
    BYTE             cu_DrawMode;
    BYTE             cu_Obsolete1;
    APTR             cu_Obsolete2;
    UBYTE            cu_Minterms[8];
    APTR             cu_Font;
    UBYTE            cu_AlgoStyle;
    UBYTE            cu_TxFlags;
    UWORD            cu_TxHeight;
    UWORD            cu_TxWidth;
    UWORD            cu_TxBaseline;
    WORD             cu_TxSpacing;
    UBYTE            cu_Modes[3];
    UBYTE            cu_RawEvents[3];
};

/* ==================== input / keyboard / gameport ==================== */
#define IND_ADDHANDLER  9U
#define IND_REMHANDLER  10U
#define IND_WRITEEVENT  11U
#define IND_SETTHRESH   12U
#define IND_SETPERIOD   13U
#define IND_SETMPORT    14U
#define IND_SETMTYPE    15U
#define IND_SETMTRIG    16U
#define IND_ADDEVENT    24U

#define KBD_READEVENT       9U
#define KBD_READMATRIX      10U
#define KBD_ADDRESETHANDLER 11U
#define KBD_REMRESETHANDLER 12U
#define KBD_RESETHANDLERDONE 13U

#define GPD_READEVENT  9U
#define GPD_ASKCTYPE   10U
#define GPD_SETCTYPE   11U
#define GPD_ASKTRIGGER 12U
#define GPD_SETTRIGGER 13U

struct GamePortTrigger {
    UWORD gpt_Keys;
    UWORD gpt_Timeout;
    UWORD gpt_XDelta;
    UWORD gpt_YDelta;
};

/* ==================== serial.device ==================== */
#define SDCMD_QUERY         9U
#define SDCMD_BREAK         10U
#define SDCMD_SETPARAMS     11U
#define SER_DEFAULT_CTLCHAR 0x11130000U

#define SERB_XDISABLED  7U
#define SERF_XDISABLED  (1U << 7)
#define SERB_EOFMODE    6U
#define SERF_EOFMODE    (1U << 6)
#define SERB_SHARED     5U
#define SERF_SHARED     (1U << 5)
#define SERB_RAD_BOOGIE 4U
#define SERF_RAD_BOOGIE (1U << 4)
#define SERB_QUEUEDBRK  3U
#define SERF_QUEUEDBRK  (1U << 3)
#define SERB_7WIRE      2U
#define SERF_7WIRE      (1U << 2)
#define SERB_PARTY_ODD  1U
#define SERF_PARTY_ODD  (1U << 1)
#define SERB_PARTY_ON   0U
#define SERF_PARTY_ON   (1U << 0)

#define IO_STATB_OVERRUN    8U
#define IO_STATF_OVERRUN    (1U << 8)
#define IO_STATB_WROTEBREAK 9U
#define IO_STATF_WROTEBREAK (1U << 9)
#define IO_STATB_READBREAK  10U
#define IO_STATF_READBREAK  (1U << 10)
#define IO_STATB_XOFFWRITE  11U
#define IO_STATF_XOFFWRITE  (1U << 11)
#define IO_STATB_XOFFREAD   12U
#define IO_STATF_XOFFREAD   (1U << 12)

#define SerErr_DevBusy       1
#define SerErr_BaudMismatch  2
#define SerErr_BufErr        4
#define SerErr_InvParam      5
#define SerErr_LineErr       6
#define SerErr_ParityErr     9
#define SerErr_TimerErr      11
#define SerErr_BufOverflow   12
#define SerErr_NoDSR         13
#define SerErr_DetectedBreak 15

struct IOTArray {
    ULONG TermArray0;
    ULONG TermArray1;
};

struct IOExtSer {
    struct IOStdReq IOSer;
    ULONG           io_CtlChar;
    ULONG           io_RBufLen;
    ULONG           io_ExtFlags;
    ULONG           io_Baud;
    ULONG           io_BrkTime;
    struct IOTArray io_TermArray;
    UBYTE           io_ReadLen;
    UBYTE           io_WriteLen;
    UBYTE           io_StopBits;
    UBYTE           io_SerFlags;
    UWORD           io_Status;
};

/* ==================== parallel.device ==================== */
#define PDCMD_QUERY     9U
#define PDCMD_SETPARAMS 10U

#define PARF_SHARED     (1U << 5)
#define PARF_SLOWMODE   (1U << 4)
#define PARF_FASTMODE   (1U << 3)
#define PARF_ACKMODE    (1U << 2)
#define PARF_EOFMODE    (1U << 1)
#define IOPTF_RWDIR     (1U << 3)
#define IOPTF_PARSEL    (1U << 2)
#define IOPTF_PAPEROUT  (1U << 1)
#define IOPTF_PARBUSY   (1U << 0)

#define ParErr_DevBusy   1
#define ParErr_BufTooBig 2
#define ParErr_InvParam  3
#define ParErr_LineErr   4
#define ParErr_NotOpen   5
#define ParErr_PortReset 6
#define ParErr_InitErr   7

struct IOPArray {
    ULONG PTermArray0;
    ULONG PTermArray1;
};

struct IOExtPar {
    struct IOStdReq IOPar;
    ULONG           io_PExtFlags;
    UBYTE           io_Status;
    UBYTE           io_ParFlags;
    struct IOPArray io_PTermArray;
};

/* ==================== audio.device ==================== */
struct IOAudio {
    struct IORequest ioa_Request;
    WORD             ioa_AllocKey;
    UBYTE           *ioa_Data;
    ULONG            ioa_Length;
    UWORD            ioa_Period;
    UWORD            ioa_Volume;
    UWORD            ioa_Cycles;
    struct Message   ioa_WriteMsg;
};

/* ==================== narrator.device ==================== */
#define ND_NoMem       (-2)
#define ND_NoAudLib    (-3)
#define ND_MakeBad     (-4)
#define ND_UnitErr     (-5)
#define ND_CantAlloc   (-6)
#define ND_Unimpl      (-7)
#define ND_NoWrite     (-8)
#define ND_Expunged    (-9)
#define ND_PhonErr     (-20)
#define ND_RateErr     (-21)
#define ND_PitchErr    (-22)
#define ND_SexErr      (-23)
#define ND_ModeErr     (-24)
#define ND_FreqErr     (-25)
#define ND_VolErr      (-26)
#define ND_DCentErr    (-27)
#define ND_CentPhonErr (-28)

#define DEFPITCH    110U
#define DEFRATE     150U
#define DEFVOL      64U
#define DEFFREQ     22200U
#define DEFSEX      0U
#define DEFMODE     0U
#define DEFARTIC    100U
#define DEFCENTRAL  0U
#define DEFF0ENTHUS 32U
#define DEFPRIORITY 100

#define MINRATE     40U
#define MAXRATE     400U
#define MINPITCH    65U
#define MAXPITCH    320U
#define MINFREQ     5000U
#define MAXFREQ     28000U
#define MINVOL      0U
#define MAXVOL      64U

struct narrator_rb {
    struct IOStdReq message;
    UWORD           rate;
    UWORD           pitch;
    UWORD           mode;
    UWORD           sex;
    UBYTE          *ch_masks;
    UWORD           nm_masks;
    UWORD           volume;
    UWORD           sampfreq;
    UBYTE           mouths;
    UBYTE           chanmask;
    UBYTE           numchan;
    UBYTE           flags;
    UBYTE           F0enthusiasm;
    UBYTE           F0perturb;
    BYTE            F1adj;
    BYTE            F2adj;
    BYTE            F3adj;
    BYTE            A1adj;
    BYTE            A2adj;
    BYTE            A3adj;
    UBYTE           articulate;
    UBYTE           centralize;
    char           *centphon;
    BYTE            AVbias;
    BYTE            AFbias;
    BYTE            priority;
    BYTE            pad1;
};

struct mouth_rb {
    struct narrator_rb voice;
    UBYTE              width;
    UBYTE              height;
    UBYTE              shape;
    UBYTE              sync;
};

/* ==================== printer.device ==================== */
#define PRD_SETERRHOOK  20U
#define SPECIAL_NOPRINT 0x2000U
#define PPC_COLORGFX    0x03U
#define PPCF_EXTENDED   0x04U
#define PCC_YMCB        0x04U
#define P_OLDSTKSIZE    0x0800U
#define P_STKSIZE       0x1000U

struct IOPrtCmdReq {
    struct Message io_Message;
    struct Device *io_Device;
    struct Unit   *io_Unit;
    UWORD          io_Command;
    UBYTE          io_Flags;
    BYTE           io_Error;
    UWORD          io_PrtCommand;
    UBYTE          io_Parm0;
    UBYTE          io_Parm1;
    UBYTE          io_Parm2;
    UBYTE          io_Parm3;
};

struct IODRPReq {
    struct Message io_Message;
    struct Device *io_Device;
    struct Unit   *io_Unit;
    UWORD          io_Command;
    UBYTE          io_Flags;
    BYTE           io_Error;
    APTR           io_RastPort;
    APTR           io_ColorMap;
    ULONG          io_Modes;
    UWORD          io_SrcX;
    UWORD          io_SrcY;
    UWORD          io_SrcWidth;
    UWORD          io_SrcHeight;
    LONG           io_DestCols;
    LONG           io_DestRows;
    UWORD          io_Special;
};

struct IODRPTagsReq {
    struct Message  io_Message;
    struct Device  *io_Device;
    struct Unit    *io_Unit;
    UWORD           io_Command;
    UBYTE           io_Flags;
    BYTE            io_Error;
    APTR            io_RastPort;
    APTR            io_ColorMap;
    ULONG           io_Modes;
    UWORD           io_SrcX;
    UWORD           io_SrcY;
    UWORD           io_SrcWidth;
    UWORD           io_SrcHeight;
    LONG            io_DestCols;
    LONG            io_DestRows;
    UWORD           io_Special;
    struct TagItem *io_TagList;
};

struct IOPrtPrefsReq {
    struct Message  io_Message;
    struct Device  *io_Device;
    struct Unit    *io_Unit;
    UWORD           io_Command;
    UBYTE           io_Flags;
    BYTE            io_Error;
    struct TagItem *io_TagList;
};

struct IOPrtErrReq {
    struct Message io_Message;
    struct Device *io_Device;
    struct Unit   *io_Unit;
    UWORD          io_Command;
    UBYTE          io_Flags;
    BYTE           io_Error;
    APTR           io_Hook;
};

struct DeviceData {
    struct Library dd_Device;
    APTR           dd_Segment;
    APTR           dd_ExecBase;
    APTR           dd_CmdVectors;
    APTR           dd_CmdBytes;
    UWORD          dd_NumCommands;
};

struct PrinterExtendedData {
    STRPTR          ped_PrinterName;
    APTR            ped_Init;
    APTR            ped_Expunge;
    APTR            ped_Open;
    APTR            ped_Close;
    UBYTE           ped_PrinterClass;
    UBYTE           ped_ColorClass;
    UBYTE           ped_MaxColumns;
    UBYTE           ped_NumCharSets;
    UWORD           ped_NumRows;
    ULONG           ped_MaxXDots;
    ULONG           ped_MaxYDots;
    UWORD           ped_XDotsInch;
    UWORD           ped_YDotsInch;
    APTR            ped_Commands;
    APTR            ped_DoSpecial;
    APTR            ped_Render;
    LONG            ped_TimeoutSecs;
    APTR            ped_8BitChars;
    LONG            ped_PrintMode;
    APTR            ped_ConvFunc;
    struct TagItem *ped_TagList;
    APTR            ped_DoPreferences;
    APTR            ped_CallErrHook;
};

struct PrinterSegment {
    ULONG                      ps_NextSegment;
    ULONG                      ps_runAlert;
    UWORD                      ps_Version;
    UWORD                      ps_Revision;
    struct PrinterExtendedData ps_PED;
};

struct PrinterData {
    struct DeviceData      pd_Device;
    struct MsgPort         pd_Unit;
    BPTR                   pd_PrinterSegment;
    UWORD                  pd_PrinterType;
    struct PrinterSegment *pd_SegmentData;
    UBYTE                 *pd_PrintBuf;
    APTR                   pd_PWrite;
    APTR                   pd_PBothReady;
    union {
        struct IOExtPar pd_p0;
        struct IOExtSer pd_s0;
    } pd_ior0;
    union {
        struct IOExtPar pd_p1;
        struct IOExtSer pd_s1;
    } pd_ior1;
    struct timerequest     pd_TIOR;
    struct MsgPort         pd_IORPort;
    struct Task            pd_TC;
    UBYTE                  pd_OldStk[P_OLDSTKSIZE];
    UBYTE                  pd_Flags;
    UBYTE                  pd_pad;
    UBYTE                  pd_Preferences[232];
    UBYTE                  pd_PWaitEnabled;
    UBYTE                  pd_Flags1;
    UBYTE                  pd_Stk[P_STKSIZE];
    APTR                   pd_PUnit;
    APTR                   pd_PRead;
    APTR                   pd_CallErrHook;
    ULONG                  pd_UnitNumber;
    STRPTR                 pd_DriverName;
    APTR                   pd_PQuery;
};

/* ==================== NewStyleDevice (NSD) ==================== */
struct NSDeviceQueryResult {
    ULONG nsdqr_DevQueryFormat;
    ULONG nsdqr_SizeAvailable;
    UWORD nsdqr_DeviceType;
    UWORD nsdqr_DeviceSubType;
    APTR  nsdqr_SupportedCommands;
};

/* ==================== SANA-II Rev 2/5 (amiganet.device) ==================== */
#define SANA2_MAX_ADDR_BYTES 16U

struct IOSana2Req {
    struct IORequest ios2_Req;
    ULONG            ios2_WireError;
    ULONG            ios2_PacketType;
    UBYTE            ios2_SrcAddr[SANA2_MAX_ADDR_BYTES];
    UBYTE            ios2_DstAddr[SANA2_MAX_ADDR_BYTES];
    ULONG            ios2_DataLength;
    APTR             ios2_Data;
    APTR             ios2_StatData;
    APTR             ios2_BufferManagement;
};

struct Sana2DeviceQuery {
    ULONG SizeAvailable;
    ULONG SizeSupplied;
    ULONG DevQueryFormat;
    ULONG DeviceLevel;
    UWORD AddrFieldSize;
    ULONG MTU;
    ULONG BPS;
    ULONG HardwareType;
    ULONG RawMTU;
};

struct Sana2PacketTypeStats {
    ULONG PacketsSent;
    ULONG PacketsReceived;
    ULONG BytesSent;
    ULONG BytesReceived;
    ULONG PacketsDropped;
};

struct Sana2SpecialStatHeader {
    ULONG RecordCountMax;
    ULONG RecordCountSupplied;
};

struct Sana2DeviceStats {
    ULONG              PacketsReceived;
    ULONG              PacketsSent;
    ULONG              BadData;
    ULONG              Overruns;
    ULONG              Unused;
    ULONG              UnknownTypesReceived;
    ULONG              Reconfigurations;
    struct k68_timeval LastStart;
};

typedef struct {
    ULONG s2q_High;
    ULONG s2q_Low;
} S2QUAD;

struct Sana2ExtDeviceStats {
    ULONG              s2xds_Length;
    ULONG              s2xds_Actual;
    S2QUAD             s2xds_PacketsReceived;
    S2QUAD             s2xds_PacketsSent;
    S2QUAD             s2xds_BadData;
    S2QUAD             s2xds_Overruns;
    S2QUAD             s2xds_UnknownTypesReceived;
    S2QUAD             s2xds_Reconfigurations;
    struct k68_timeval s2xds_LastStart;
    struct k68_timeval s2xds_LastConnected;
    struct k68_timeval s2xds_LastDisconnected;
    struct k68_timeval s2xds_TimeConnected;
};

#define S2WireType_Ethernet       1U
#define S2_DEVICEQUERY            9U
#define S2_GETSTATIONADDRESS      10U
#define S2_CONFIGINTERFACE        11U
#define S2_ADDMULTICASTADDRESS    14U
#define S2_DELMULTICASTADDRESS    15U
#define S2_MULTICAST              16U
#define S2_BROADCAST              17U
#define S2_TRACKTYPE              18U
#define S2_UNTRACKTYPE            19U
#define S2_GETTYPESTATS           20U
#define S2_GETSPECIALSTATS        21U
#define S2_GETGLOBALSTATS         22U
#define S2_ONEVENT                23U
#define S2_READORPHAN             24U
#define S2_ONLINE                 25U
#define S2_OFFLINE                26U
#define S2_ADDMULTICASTADDRESSES  0xC000U
#define S2_DELMULTICASTADDRESSES  0xC001U
#define S2_GETPEERADDRESS         0xC002U
#define S2_GETDNSADDRESS          0xC003U
#define S2_GETEXTENDEDGLOBALSTATS 0xC004U
#define S2_CONNECT                0xC005U
#define S2_DISCONNECT             0xC006U
#define S2_SAMPLE_THROUGHPUT      0xC007U

#define S2ERR_NO_ERROR       0
#define S2ERR_NO_RESOURCES   1
#define S2ERR_BAD_ARGUMENT   3
#define S2ERR_BAD_STATE      4
#define S2ERR_BAD_ADDRESS    5
#define S2ERR_MTU_EXCEEDED   6
#define S2ERR_NOT_SUPPORTED  8
#define S2ERR_SOFTWARE       9
#define S2ERR_OUTOFSERVICE   10
#define S2ERR_TX_FAILURE     11

#define S2WERR_GENERIC_ERROR  0U
#define S2WERR_NOT_CONFIGURED 1U
#define S2WERR_UNIT_ONLINE    2U
#define S2WERR_UNIT_OFFLINE   3U
#define S2WERR_BAD_STATDATA   13U
#define S2WERR_NULL_POINTER   16U

/* ==================== timer.device units ==================== */
#define UNIT_MICROHZ    0U
#define UNIT_VBLANK     1U
#define UNIT_ECLOCK     2U
#define UNIT_WAITUNTIL  3U
#define UNIT_WAITECLOCK 4U

/* ==================== Compile-time m68k NDK 3.2R4 ABI checks ==================== */
#ifdef __m68k__
_Static_assert(sizeof(struct Device) == 34, "Device size");
_Static_assert(sizeof(struct Unit) == 38, "Unit size");
_Static_assert(sizeof(struct IORequest) == 32, "IORequest size");
_Static_assert(sizeof(struct IOStdReq) == 48, "IOStdReq size");
_Static_assert(sizeof(struct timerequest) == 40, "timerequest size");
_Static_assert(sizeof(struct EClockVal) == 8, "EClockVal size");
_Static_assert(sizeof(struct IOExtTD) == 56, "IOExtTD size");
_Static_assert(sizeof(struct DriveGeometry) == 32, "DriveGeometry size");
_Static_assert(sizeof(struct TDU_PublicUnit) == 72, "TDU_PublicUnit size");
_Static_assert(offsetof(struct TDU_PublicUnit, tdu_Counter) == 60, "tdu_Counter off");
_Static_assert(sizeof(struct SCSICmd) == 30, "SCSICmd size");
_Static_assert(offsetof(struct SCSICmd, scsi_SenseData) == 22, "scsi_SenseData off");
_Static_assert(offsetof(struct SCSICmd, scsi_SenseActual) == 28, "scsi_SenseActual off");
_Static_assert(sizeof(struct CDInfo) == 34, "CDInfo size");
_Static_assert(sizeof(struct CDXL) == 28, "CDXL size");
_Static_assert(sizeof(struct TOCSummary) == 6, "TOCSummary size");
_Static_assert(sizeof(struct TOCEntry) == 6, "TOCEntry size");
_Static_assert(sizeof(struct QCode) == 12, "QCode size");
_Static_assert(sizeof(struct ClipboardUnitPartial) == 18, "ClipboardUnitPartial size");
_Static_assert(offsetof(struct ClipboardUnitPartial, cu_UnitNum) == 14, "cu_UnitNum off");
_Static_assert(sizeof(struct IOClipReq) == 52, "IOClipReq size");
_Static_assert(sizeof(struct SatisfyMsg) == 26, "SatisfyMsg size");
_Static_assert(sizeof(struct ClipHookMsg) == 12, "ClipHookMsg size");
_Static_assert(sizeof(struct NDKKeyMap) == 32, "NDKKeyMap size");
_Static_assert(sizeof(struct ConUnit) == 296, "ConUnit size");
_Static_assert(offsetof(struct ConUnit, cu_Window) == 34, "cu_Window off");
_Static_assert(offsetof(struct ConUnit, cu_KeyMapStruct) == 66, "cu_KeyMapStruct off");
_Static_assert(offsetof(struct ConUnit, cu_TabStops) == 98, "cu_TabStops off");
_Static_assert(offsetof(struct ConUnit, cu_Font) == 276, "cu_Font off");
_Static_assert(offsetof(struct ConUnit, cu_Modes) == 290, "cu_Modes off");
_Static_assert(offsetof(struct ConUnit, cu_RawEvents) == 293, "cu_RawEvents off");
_Static_assert(sizeof(struct GamePortTrigger) == 8, "GamePortTrigger size");
_Static_assert(sizeof(struct IOExtSer) == 82, "IOExtSer size");
_Static_assert(offsetof(struct IOExtSer, io_Status) == 80, "IOExtSer.io_Status off");
_Static_assert(sizeof(struct IOExtPar) == 62, "IOExtPar size");
_Static_assert(offsetof(struct IOExtPar, io_Status) == 52, "IOExtPar.io_Status off");
_Static_assert(sizeof(struct IOAudio) == 68, "IOAudio size");
_Static_assert(sizeof(struct narrator_rb) == 88, "narrator_rb size");
_Static_assert(sizeof(struct mouth_rb) == 92, "mouth_rb size");
_Static_assert(offsetof(struct mouth_rb, width) == 88, "mouth_rb.width off");
_Static_assert(sizeof(struct IOPrtCmdReq) == 38, "IOPrtCmdReq size");
_Static_assert(sizeof(struct IODRPReq) == 62, "IODRPReq size");
_Static_assert(offsetof(struct IODRPReq, io_DestCols) == 52, "io_DestCols off");
_Static_assert(sizeof(struct IODRPTagsReq) == 66, "IODRPTagsReq size");
_Static_assert(sizeof(struct IOPrtPrefsReq) == 36, "IOPrtPrefsReq size");
_Static_assert(sizeof(struct IOPrtErrReq) == 36, "IOPrtErrReq size");
_Static_assert(sizeof(struct DeviceData) == 52, "DeviceData size");
_Static_assert(sizeof(struct PrinterExtendedData) == 78, "PrinterExtendedData size");
_Static_assert(sizeof(struct PrinterSegment) == 90, "PrinterSegment size");
_Static_assert(sizeof(struct PrinterData) == 6842, "PrinterData size");
_Static_assert(offsetof(struct PrinterData, pd_Unit) == 52, "pd_Unit off");
_Static_assert(offsetof(struct PrinterData, pd_SegmentData) == 92, "pd_SegmentData off");
_Static_assert(offsetof(struct PrinterData, pd_Flags) == 2486, "pd_Flags off");
_Static_assert(offsetof(struct PrinterData, pd_Preferences) == 2488, "pd_Preferences off");
_Static_assert(offsetof(struct PrinterData, pd_PWaitEnabled) == 2720, "pd_PWaitEnabled off");
_Static_assert(offsetof(struct PrinterData, pd_UnitNumber) == 6830, "pd_UnitNumber off");
_Static_assert(offsetof(struct PrinterData, pd_DriverName) == 6834, "pd_DriverName off");
_Static_assert(sizeof(struct NSDeviceQueryResult) == 16, "NSDeviceQueryResult size");
_Static_assert(sizeof(struct IOSana2Req) == 88, "IOSana2Req size");
_Static_assert(offsetof(struct IOSana2Req, ios2_WireError) == 32, "ios2_WireError off");
_Static_assert(offsetof(struct IOSana2Req, ios2_SrcAddr) == 40, "ios2_SrcAddr off");
_Static_assert(offsetof(struct IOSana2Req, ios2_DstAddr) == 56, "ios2_DstAddr off");
_Static_assert(offsetof(struct IOSana2Req, ios2_StatData) == 80, "ios2_StatData off");
_Static_assert(sizeof(struct Sana2DeviceQuery) == 34, "Sana2DeviceQuery size");
_Static_assert(sizeof(struct Sana2PacketTypeStats) == 20, "Sana2PacketTypeStats size");
_Static_assert(sizeof(struct Sana2DeviceStats) == 36, "Sana2DeviceStats size");
_Static_assert(offsetof(struct Sana2DeviceStats, Reconfigurations) == 24, "Reconfigurations off");
_Static_assert(sizeof(struct Sana2ExtDeviceStats) == 88, "Sana2ExtDeviceStats size");
#endif

#endif /* DEVICES_AMIGA_DEVICES_H */
