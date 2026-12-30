/* Clean-room freestanding helper for on-disk AmigaOS 68k Hunk .device drivers.
 * Zero ROM footprint: compiled with m68k-linux-gnu-gcc + elf2hunk into SYS:Devs/.
 */
#ifndef AMIGA_DEV_COMMON_H
#define AMIGA_DEV_COMMON_H

#include <stdint.h>

typedef uint8_t  UBYTE;
typedef int8_t   BYTE;
typedef uint16_t UWORD;
typedef int16_t  WORD;
typedef uint32_t ULONG;
typedef int32_t  LONG;
typedef uint32_t BPTR;
typedef void    *APTR;
typedef char    *STRPTR;
typedef const char *CONST_STRPTR;
typedef int32_t  BOOL;

#ifndef NULL
#define NULL ((void *)0)
#endif
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#define RTC_MATCHWORD 0x4AFCU
#define RTF_AUTOINIT  0x80U
#define NT_DEVICE     3U
#define NT_MSGPORT    4U
#define NT_MESSAGE    5U
#define NT_LIBRARY    9U
#define NT_REPLYMSG   7U

#define MEMF_PUBLIC   0x0001U
#define MEMF_CLEAR    0x10000U

#define IOF_QUICK     0x01U

#define IOERR_OPENFAIL   (-1)
#define IOERR_ABORTED    (-2)
#define IOERR_NOCMD      (-3)
#define IOERR_BADLENGTH  (-4)
#define IOERR_BADADDRESS (-5)
#define IOERR_UNITBUSY   (-6)
#define IOERR_SELFTEST   (-7)

#define CMD_INVALID   0U
#define CMD_RESET     1U
#define CMD_READ      2U
#define CMD_WRITE     3U
#define CMD_UPDATE    4U
#define CMD_CLEAR     5U
#define CMD_STOP      6U
#define CMD_START     7U
#define CMD_FLUSH     8U

#define PDCMD_QUERY     9U
#define PDCMD_SETPARAMS 10U

#define SDCMD_QUERY     9U
#define SDCMD_BREAK     10U
#define SDCMD_SETPARAMS 11U

#define SERF_PARTY_ON       0x01U
#define SERF_PARTY_ODD      0x02U
#define SER_DEFAULT_CTLCHAR 0x11130000U

#define SerErr_DevBusy       1
#define SerErr_BaudMismatch  2
#define SerErr_InvParam      5

#define NSCMD_DEVICEQUERY  0x4000U
#define NSDEVTYPE_UNKNOWN   0U
#define NSDEVTYPE_AUDIO     1U
#define NSDEVTYPE_CONSOLE   3U
#define NSDEVTYPE_INPUT     4U
#define NSDEVTYPE_TRACKDISK 5U
#define NSDEVTYPE_SANA2     7U
#define NSDEVTYPE_PRINTER   10U
#define NSDEVTYPE_SERIAL    11U
#define NSDEVTYPE_PARALLEL  12U
#define NSDEVTYPE_USB       14U

/* Trackdisk / TD64 / NSD64 / SCSI-Direct command constants */
#define TD_MOTOR            9U
#define TD_SEEK             10U
#define TD_FORMAT           11U
#define TD_REMOVE           12U
#define TD_CHANGENUM        13U
#define TD_CHANGESTATE      14U
#define TD_PROTSTATUS       15U
#define TD_GETDRIVETYPE     18U
#define TD_GETNUMTRACKS     19U
#define TD_GETGEOMETRY      22U
#define TD_EJECT            23U
#define TD_READ64           24U
#define TD_WRITE64          25U
#define TD_SEEK64           26U
#define TD_FORMAT64         27U
#define HD_SCSICMD          28U
#define NSCMD_TD_READ64     0xC000U
#define NSCMD_TD_WRITE64    0xC001U
#define NSCMD_TD_SEEK64     0xC002U
#define NSCMD_TD_FORMAT64   0xC003U

/* Custom redirection control commands shared by usbparallel / usbserial / netserial */
#define REDIRCMD_GETINFO   0x8001U /* io_Data=buf, io_Length=max -> io_Actual=len */
#define REDIRCMD_SETMODE   0x8002U /* io_Offset=mode (0=USB, 1=USBPRN, 2=TCP) */
#define REDIRCMD_SETLOOP   0x8003U /* io_Offset=0/1 loopback */
#define REDIRCMD_SETTARGET 0x8004U /* io_Data="host:port" or "host/port" */
#define REDIRCMD_FLUSHJOB  0x8005U /* flush print job */

/* Paravirtualized Host Bridge MMIO bases (DTT0 supervisor-transparent at $FF000000+) */
#define DEV_PV_PRN_BASE         0xFF006000U
#define DEV_PV_PRN_DATA         0x00U
#define DEV_PV_PRN_STATUS       0x04U
#define DEV_PV_PRN_BUF_PA       0x08U
#define DEV_PV_PRN_LEN          0x0CU
#define DEV_PV_PRN_CMD          0x10U
#define DEV_PV_PRN_TOTAL_BYTES  0x14U
#define DEV_PV_PRN_JOBS         0x18U
#define DEV_PV_PRN_RES          0x1CU

#define DEV_PV_USBSER_BASE      0xFF010000U
#define DEV_PV_USBSER_MAGIC     0x00U
#define DEV_PV_USBSER_STATUS    0x04U
#define DEV_PV_USBSER_BAUD      0x08U
#define DEV_PV_USBSER_LINE      0x0CU
#define DEV_PV_USBSER_BUF_PA    0x10U
#define DEV_PV_USBSER_LEN       0x14U
#define DEV_PV_USBSER_ARG0      0x18U
#define DEV_PV_USBSER_CMD       0x1CU
#define DEV_PV_USBSER_RES       0x20U
#define DEV_PV_USBSER_TX_CNT    0x24U
#define DEV_PV_USBSER_RX_CNT    0x28U
#define DEV_PV_USBSER_RX_AVAIL  0x2CU
#define DEV_PV_USBSER_UNIT      0x30U
#define DEV_PV_USBSER_MAGIC_VAL 0x55534552U

#define DEV_MODE_READWRITE   1004L
#define DEV_MODE_OLDFILE     1005L
#define DEV_MODE_NEWFILE     1006L
#define DEV_OFFSET_BEGINNING (-1L)
#define DEV_OFFSET_CURRENT   0L
#define DEV_OFFSET_END       1L

static inline ULONG dev_mmio_r32(ULONG addr) {
    return *(volatile ULONG *)(uintptr_t)addr;
}
static inline void dev_mmio_w32(ULONG addr, ULONG val) {
    *(volatile ULONG *)(uintptr_t)addr = val;
}

struct Node {
    struct Node *ln_Succ;
    struct Node *ln_Pred;
    UBYTE ln_Type;
    BYTE  ln_Pri;
    char *ln_Name;
};

struct List {
    struct Node *lh_Head;
    struct Node *lh_Tail;
    struct Node *lh_TailPred;
    UBYTE lh_Type;
    UBYTE l_pad;
};

struct MsgPort {
    struct Node mp_Node;
    UBYTE mp_Flags;
    UBYTE mp_SigBit;
    APTR  mp_SigTask;
    struct List mp_MsgList;
};

struct Message {
    struct Node mn_Node;
    struct MsgPort *mn_ReplyPort;
    UWORD mn_Length;
};

struct Library {
    struct Node lib_Node;
    UBYTE lib_Flags;
    UBYTE lib_pad;
    UWORD lib_NegSize;
    UWORD lib_PosSize;
    UWORD lib_Version;
    UWORD lib_Revision;
    char *lib_IdString;
    ULONG lib_Sum;
    UWORD lib_OpenCnt;
};

struct Unit {
    struct MsgPort unit_MsgPort;
    UBYTE unit_flags;
    UBYTE unit_pad;
    UWORD unit_OpenCnt;
};

struct Device {
    struct Library dd_Library;
};

struct IORequest {
    struct Message io_Message;
    struct Device *io_Device;
    struct Unit   *io_Unit;
    UWORD io_Command;
    UBYTE io_Flags;
    BYTE  io_Error;
};

struct IOStdReq {
    struct Message io_Message;
    struct Device *io_Device;
    struct Unit   *io_Unit;
    UWORD io_Command;
    UBYTE io_Flags;
    BYTE  io_Error;
    ULONG io_Actual;
    ULONG io_Length;
    APTR  io_Data;
    ULONG io_Offset;
};

struct NSDeviceQueryResult {
    ULONG  DevQueryFormat;
    ULONG  SizeAvailable;
    UWORD  DeviceType;
    UWORD  DeviceSubType;
    const UWORD *SupportedCommands;
};

struct Resident {
    UWORD rt_MatchWord;
    struct Resident *rt_MatchTag;
    APTR  rt_EndSkip;
    UBYTE rt_Flags;
    UBYTE rt_Version;
    UBYTE rt_Type;
    BYTE  rt_Pri;
    char *rt_Name;
    char *rt_IdString;
    APTR  rt_Init;
};

typedef struct {
    ULONG d[8];
    ULONG a[6]; /* a0..a5 */
} dev_regs_t;

extern ULONG __amiga_lvo_call(APTR base, LONG lvo, const dev_regs_t *regs);

/* Freestanding libc helpers */
void *memset(void *dst, int c, unsigned long n) {
    unsigned char *p = (unsigned char *)dst;
    while (n--) *p++ = (unsigned char)c;
    return dst;
}
void *memcpy(void *dst, const void *src, unsigned long n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n--) *d++ = *s++;
    return dst;
}
static inline unsigned long dev_strlen(const char *s) {
    unsigned long n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}
static inline char dev_toupper(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}
static inline int dev_strnicmp(const char *a, const char *b, unsigned long n) {
    for (unsigned long i = 0; i < n; i++) {
        char ca = a ? dev_toupper(a[i]) : 0;
        char cb = b ? dev_toupper(b[i]) : 0;
        if (ca != cb) return (unsigned char)ca - (unsigned char)cb;
        if (ca == 0) return 0;
    }
    return 0;
}
static inline void dev_strncpy(char *dst, const char *src, unsigned long n) {
    if (!dst || !n) return;
    unsigned long i = 0;
    if (src) {
        for (; i + 1 < n && src[i]; i++) dst[i] = src[i];
    }
    dst[i] = '\0';
}
static inline char *dev_append_str(char *dst, char *end, const char *s) {
    if (!s) return dst;
    while (*s && dst + 1 < end) *dst++ = *s++;
    *dst = '\0';
    return dst;
}
static inline char *dev_append_u32(char *dst, char *end, ULONG v) {
    char tmp[16];
    int i = 0;
    if (v == 0U) { tmp[i++] = '0'; }
    else { while (v > 0U && i < 15) { tmp[i++] = (char)('0' + (v % 10U)); v /= 10U; } }
    while (i > 0 && dst + 1 < end) *dst++ = tmp[--i];
    *dst = '\0';
    return dst;
}

static inline ULONG dev_rd32be(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3];
}
static inline void dev_wr32be(UBYTE *p, ULONG v) {
    p[0] = (UBYTE)((v >> 24) & 0xFFU);
    p[1] = (UBYTE)((v >> 16) & 0xFFU);
    p[2] = (UBYTE)((v >> 8) & 0xFFU);
    p[3] = (UBYTE)(v & 0xFFU);
}
static inline void dev_wr16be(UBYTE *p, UWORD v) {
    p[0] = (UBYTE)((v >> 8) & 0xFFU);
    p[1] = (UBYTE)(v & 0xFFU);
}

static inline void dev_init_unit(struct Unit *u, char *name) {
    u->unit_MsgPort.mp_Node.ln_Type = NT_MSGPORT;
    u->unit_MsgPort.mp_Node.ln_Name = name;
    u->unit_MsgPort.mp_MsgList.lh_Head = (struct Node *)&u->unit_MsgPort.mp_MsgList.lh_Tail;
    u->unit_MsgPort.mp_MsgList.lh_Tail = NULL;
    u->unit_MsgPort.mp_MsgList.lh_TailPred = (struct Node *)&u->unit_MsgPort.mp_MsgList.lh_Head;
    u->unit_MsgPort.mp_MsgList.lh_Type = NT_MESSAGE;
    u->unit_flags = 0U;
    u->unit_pad = 0U;
    u->unit_OpenCnt = 0U;
}

static inline void dev_init_ser_defaults(struct IORequest *ior, ULONG flags) {
    if (!ior || ior->io_Message.mn_Length < 82U) return;
    UBYTE *raw = (UBYTE *)ior;
    if (dev_rd32be(raw + 48) == 0U) dev_wr32be(raw + 48, SER_DEFAULT_CTLCHAR);
    if (dev_rd32be(raw + 52) == 0U) dev_wr32be(raw + 52, 512U);
    if (dev_rd32be(raw + 60) == 0U) dev_wr32be(raw + 60, 9600U);
    if (dev_rd32be(raw + 64) == 0U) dev_wr32be(raw + 64, 250000U);
    if (raw[76] == 0U) raw[76] = 8U;
    if (raw[77] == 0U) raw[77] = 8U;
    if (raw[78] == 0U) raw[78] = 1U;
    raw[79] |= (UBYTE)(flags & 0xFFU);
    raw[80] = 0U;
    raw[81] = 0U;
}

static inline void dev_init_par_defaults(struct IORequest *ior, ULONG flags) {
    if (!ior || ior->io_Message.mn_Length < 62U) return;
    UBYTE *raw = (UBYTE *)ior;
    raw[52] = 0U;
    raw[53] |= (UBYTE)(flags & 0xFFU);
}

/* Exec LVO wrappers */
static inline struct Library *dev_exec_OpenLibrary(struct Library *sys, const char *name, ULONG ver) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)name;
    r.d[0] = ver;
    return (struct Library *)(uintptr_t)__amiga_lvo_call(sys, -552, &r);
}
static inline void dev_exec_CloseLibrary(struct Library *sys, struct Library *lib) {
    if (!lib) return;
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)lib;
    (void)__amiga_lvo_call(sys, -414, &r);
}
static inline void dev_exec_ReplyMsg(struct Library *sys, struct Message *msg) {
    if (!msg) return;
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)msg;
    (void)__amiga_lvo_call(sys, -378, &r);
}
static inline APTR dev_exec_AllocMem(struct Library *sys, ULONG size, ULONG flags) {
    if (!sys || !size) return NULL;
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = size;
    r.d[1] = flags;
    return (APTR)(uintptr_t)__amiga_lvo_call(sys, -198, &r);
}
static inline void dev_exec_FreeMem(struct Library *sys, APTR ptr, ULONG size) {
    if (!sys || !ptr || !size) return;
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)ptr;
    r.d[0] = size;
    (void)__amiga_lvo_call(sys, -210, &r);
}
static inline LONG dev_exec_OpenDevice(struct Library *sys, const char *name, ULONG unit,
                                       struct IORequest *ior, ULONG flags) {
    if (!sys || !name || !ior) return IOERR_OPENFAIL;
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    r.d[0] = unit;
    r.a[1] = (ULONG)(uintptr_t)ior;
    r.d[1] = flags;
    return (LONG)__amiga_lvo_call(sys, -444, &r);
}
static inline void dev_exec_CloseDevice(struct Library *sys, struct IORequest *ior) {
    if (!sys || !ior) return;
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)ior;
    (void)__amiga_lvo_call(sys, -450, &r);
}
static inline LONG dev_exec_DoIO(struct Library *sys, struct IORequest *ior) {
    if (!sys || !ior) return IOERR_OPENFAIL;
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)ior;
    return (LONG)__amiga_lvo_call(sys, -456, &r);
}

/* DOS LVO wrappers */
static inline BPTR dev_dos_Open(struct Library *dos, const char *name, LONG mode) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name;
    r.d[2] = (ULONG)mode;
    return (BPTR)__amiga_lvo_call(dos, -30, &r);
}
static inline void dev_dos_Close(struct Library *dos, BPTR fh) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh;
    (void)__amiga_lvo_call(dos, -36, &r);
}
static inline LONG dev_dos_Read(struct Library *dos, BPTR fh, APTR buf, LONG len) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh;
    r.d[2] = (ULONG)(uintptr_t)buf;
    r.d[3] = (ULONG)len;
    return (LONG)__amiga_lvo_call(dos, -42, &r);
}
static inline LONG dev_dos_Write(struct Library *dos, BPTR fh, const void *buf, LONG len) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh;
    r.d[2] = (ULONG)(uintptr_t)buf;
    r.d[3] = (ULONG)len;
    return (LONG)__amiga_lvo_call(dos, -48, &r);
}
static inline LONG dev_dos_Seek(struct Library *dos, BPTR fh, LONG pos, LONG mode) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh;
    r.d[2] = (ULONG)pos;
    r.d[3] = (ULONG)mode;
    return (LONG)__amiga_lvo_call(dos, -66, &r);
}

/* bsdsocket.library v4 LVO wrappers (verified against entry.S) */
static inline LONG dev_bsd_socket(struct Library *bsd, LONG dom, LONG typ, LONG proto) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = (ULONG)dom; r.d[1] = (ULONG)typ; r.d[2] = (ULONG)proto;
    return (LONG)__amiga_lvo_call(bsd, -30, &r);
}
static inline LONG dev_bsd_connect(struct Library *bsd, LONG s, const void *sa, LONG alen) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = (ULONG)s; r.a[0] = (ULONG)(uintptr_t)sa; r.d[1] = (ULONG)alen;
    return (LONG)__amiga_lvo_call(bsd, -54, &r);
}
static inline LONG dev_bsd_send(struct Library *bsd, LONG s, const void *buf, LONG len, LONG flags) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = (ULONG)s; r.a[0] = (ULONG)(uintptr_t)buf; r.d[1] = (ULONG)len; r.d[2] = (ULONG)flags;
    return (LONG)__amiga_lvo_call(bsd, -66, &r);
}
static inline LONG dev_bsd_recv(struct Library *bsd, LONG s, void *buf, LONG len, LONG flags) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = (ULONG)s; r.a[0] = (ULONG)(uintptr_t)buf; r.d[1] = (ULONG)len; r.d[2] = (ULONG)flags;
    return (LONG)__amiga_lvo_call(bsd, -78, &r);
}
static inline LONG dev_bsd_close(struct Library *bsd, LONG s) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = (ULONG)s;
    return (LONG)__amiga_lvo_call(bsd, -120, &r);
}
static inline ULONG dev_bsd_inet_addr(struct Library *bsd, const char *cp) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)cp;
    return __amiga_lvo_call(bsd, -198, &r);
}
static inline APTR dev_bsd_gethostbyname(struct Library *bsd, const char *name) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    return (APTR)(uintptr_t)__amiga_lvo_call(bsd, -210, &r);
}

static inline int dev_read_env_str(struct Library *sys, const char *path, char *out, ULONG max_len) {
    if (!sys || !path || !out || max_len < 2U) return -1;
    out[0] = '\0';
    struct Library *dos = dev_exec_OpenLibrary(sys, "dos.library", 0);
    if (!dos) return -1;
    BPTR fh = dev_dos_Open(dos, path, DEV_MODE_OLDFILE);
    if (!fh) {
        dev_exec_CloseLibrary(sys, dos);
        return -1;
    }
    LONG n = dev_dos_Read(dos, fh, out, (LONG)(max_len - 1U));
    dev_dos_Close(dos, fh);
    dev_exec_CloseLibrary(sys, dos);
    if (n <= 0) { out[0] = '\0'; return -1; }
    out[n] = '\0';
    while (n > 0 && (out[n - 1] == '\r' || out[n - 1] == '\n' || out[n - 1] == ' ' || out[n - 1] == '\t')) {
        out[--n] = '\0';
    }
    return (n > 0) ? (int)n : -1;
}

static inline int dev_parse_host_port(const char *spec, char *host_out, ULONG host_sz, ULONG *port_out) {
    if (!spec || !host_out || host_sz < 2U || !port_out) return -1;
    while (*spec == ' ' || *spec == '\t') spec++;
    ULONG hi = 0;
    while (*spec && *spec != ':' && *spec != '/' && *spec != '\r' && *spec != '\n' && *spec != ' ') {
        if (hi + 1U < host_sz) host_out[hi++] = *spec;
        spec++;
    }
    host_out[hi] = '\0';
    ULONG port = 0U;
    if (*spec == ':' || *spec == '/') {
        spec++;
        while (*spec >= '0' && *spec <= '9') {
            port = port * 10U + (ULONG)(*spec++ - '0');
        }
    }
    if (hi == 0U || port == 0U || port > 65535U) return -1;
    *port_out = port;
    return 0;
}

static inline LONG dev_tcp_connect(struct Library *bsd, const char *host, ULONG port) {
    if (!bsd || !host || !host[0] || port == 0U || port > 65535U) return -1;
    ULONG ip_be = dev_bsd_inet_addr(bsd, host);
    if (ip_be == 0xFFFFFFFFU) {
        UBYTE *he = (UBYTE *)dev_bsd_gethostbyname(bsd, host);
        if (!he) return -1;
        ULONG *addr_list = (ULONG *)(uintptr_t)dev_rd32be(he + 16);
        if (!addr_list || !addr_list[0]) return -1;
        ip_be = addr_list[0];
    }
    LONG s = dev_bsd_socket(bsd, 2, 1, 0); /* AF_INET, SOCK_STREAM */
    if (s < 0) return -1;
    UBYTE sa[16];
    memset(sa, 0, sizeof(sa));
    sa[0] = 16U; /* sin_len */
    sa[1] = 2U;  /* AF_INET */
    dev_wr16be(sa + 2, (UWORD)port);
    dev_wr32be(sa + 4, ip_be);
    if (dev_bsd_connect(bsd, s, sa, 16) != 0) {
        (void)dev_bsd_close(bsd, s);
        return -1;
    }
    return s;
}

static inline void dev_fill_nsd_query(struct IOStdReq *io, UWORD dev_type, const UWORD *cmds) {
    if (!io->io_Data || io->io_Length < sizeof(struct NSDeviceQueryResult)) {
        io->io_Error = (BYTE)IOERR_BADLENGTH;
        return;
    }
    struct NSDeviceQueryResult *q = (struct NSDeviceQueryResult *)io->io_Data;
    q->DevQueryFormat = 0U;
    q->SizeAvailable = sizeof(struct NSDeviceQueryResult);
    q->DeviceType = dev_type;
    q->DeviceSubType = 0U;
    q->SupportedCommands = cmds;
    io->io_Actual = sizeof(struct NSDeviceQueryResult);
    io->io_Error = 0;
}

static inline void dev_reply_if_async(struct Library *sys, struct IORequest *ior) {
    if (!(ior->io_Flags & IOF_QUICK) && ior->io_Message.mn_ReplyPort) {
        dev_exec_ReplyMsg(sys, &ior->io_Message);
    }
}

/* Standard entry & LVO trampolines emitted once per .device binary */
#define AMIGA_DEV_BASE_STUBS(prefix, init_fn, open_fn, close_fn, beginio_fn, abortio_fn) \
__asm__( \
    ".section .text._start, \"ax\", @progbits\n" \
    ".global _start\n" \
    "_start:\n" \
    "    moveq   #-1, %d0\n" \
    "    rts\n" \
    ".section .text, \"ax\", @progbits\n" \
    ".global __amiga_lvo_call\n" \
    "__amiga_lvo_call:\n" \
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n" \
    "    move.l  48(%sp), %a6\n" \
    "    move.l  %a6, %a0\n" \
    "    add.l   52(%sp), %a0\n" \
    "    move.l  56(%sp), %a1\n" \
    "    pea     .Lret_" #prefix "(%pc)\n" \
    "    move.l  %a0, -(%sp)\n" \
    "    movem.l (%a1), %d0-%d7/%a0-%a5\n" \
    "    rts\n" \
    ".Lret_" #prefix ":\n" \
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n" \
    "    rts\n" \
    ".global _" #prefix "_init_entry\n" \
    "_" #prefix "_init_entry:\n" \
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n" \
    "    move.l  %a6, -(%sp)\n" \
    "    move.l  %a0, -(%sp)\n" \
    "    move.l  %d0, -(%sp)\n" \
    "    jsr     " #init_fn "\n" \
    "    lea     12(%sp), %sp\n" \
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n" \
    "    rts\n" \
    ".global _" #prefix "_open_entry\n" \
    "_" #prefix "_open_entry:\n" \
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n" \
    "    move.l  %d1, -(%sp)\n" \
    "    move.l  %d0, -(%sp)\n" \
    "    move.l  %a1, -(%sp)\n" \
    "    move.l  %a6, -(%sp)\n" \
    "    jsr     " #open_fn "\n" \
    "    lea     16(%sp), %sp\n" \
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n" \
    "    rts\n" \
    ".global _" #prefix "_close_entry\n" \
    "_" #prefix "_close_entry:\n" \
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n" \
    "    move.l  %a1, -(%sp)\n" \
    "    move.l  %a6, -(%sp)\n" \
    "    jsr     " #close_fn "\n" \
    "    addq.l  #8, %sp\n" \
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n" \
    "    rts\n" \
    ".global _" #prefix "_expunge_entry\n" \
    "_" #prefix "_expunge_entry:\n" \
    "    moveq   #0, %d0\n" \
    "    rts\n" \
    ".global _" #prefix "_extfunc_entry\n" \
    "_" #prefix "_extfunc_entry:\n" \
    "    moveq   #0, %d0\n" \
    "    rts\n" \
    ".global _" #prefix "_beginio_entry\n" \
    "_" #prefix "_beginio_entry:\n" \
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n" \
    "    move.l  %a1, -(%sp)\n" \
    "    move.l  %a6, -(%sp)\n" \
    "    jsr     " #beginio_fn "\n" \
    "    addq.l  #8, %sp\n" \
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n" \
    "    rts\n" \
    ".global _" #prefix "_abortio_entry\n" \
    "_" #prefix "_abortio_entry:\n" \
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n" \
    "    move.l  %a1, -(%sp)\n" \
    "    move.l  %a6, -(%sp)\n" \
    "    jsr     " #abortio_fn "\n" \
    "    addq.l  #8, %sp\n" \
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n" \
    "    rts\n" \
); \
extern void _##prefix##_init_entry(void); \
extern void _##prefix##_open_entry(void); \
extern void _##prefix##_close_entry(void); \
extern void _##prefix##_expunge_entry(void); \
extern void _##prefix##_extfunc_entry(void); \
extern void _##prefix##_beginio_entry(void); \
extern void _##prefix##_abortio_entry(void);

#define AMIGA_DEV_ROMTAG(prefix, dev_name, dev_id, dev_ver, base_sz) \
static const APTR g_##prefix##_functable[] __attribute__((section(".rodata"))) = { \
    (APTR)_##prefix##_open_entry, \
    (APTR)_##prefix##_close_entry, \
    (APTR)_##prefix##_expunge_entry, \
    (APTR)_##prefix##_extfunc_entry, \
    (APTR)_##prefix##_beginio_entry, \
    (APTR)_##prefix##_abortio_entry, \
    (APTR)0xFFFFFFFFUL \
}; \
static const char g_##prefix##_name[] __attribute__((section(".rodata"))) = dev_name; \
static const char g_##prefix##_id[]   __attribute__((section(".rodata"))) = dev_id; \
static const ULONG g_##prefix##_autoinit[4] __attribute__((used, section(".text.romtag"))) = { \
    (ULONG)(base_sz), \
    (ULONG)g_##prefix##_functable, \
    0UL, \
    (ULONG)_##prefix##_init_entry \
}; \
static const struct Resident g_##prefix##_romtag __attribute__((used, section(".text.romtag"))) = { \
    RTC_MATCHWORD, \
    (struct Resident *)&g_##prefix##_romtag, \
    (APTR)(&g_##prefix##_romtag + 1), \
    RTF_AUTOINIT, \
    (dev_ver), \
    NT_DEVICE, \
    0, \
    (STRPTR)g_##prefix##_name, \
    (STRPTR)g_##prefix##_id, \
    (APTR)g_##prefix##_autoinit \
};

#endif /* AMIGA_DEV_COMMON_H */
