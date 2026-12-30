#ifndef REXX_STORAGE_H
#define REXX_STORAGE_H

#include "exec/types.h"

/* Clean-room AmigaOS 3.1/3.2 ARexx storage.h structures (exact NDK offsets) */

struct RexxArg {
    LONG  ra_Size;      /* total allocation size (8 + len + 1) */
    UWORD ra_Length;    /* string length (excluding NUL) */
    UBYTE ra_Flags;     /* NSB_STRING etc. */
    UBYTE ra_Hash;      /* 8-bit sum hash */
    char  ra_Buff[8];   /* argstring pointer points here (offset +8) */
};

#define NSB_STRING  (1U << 0)
#define ARGSTRING(ra) ((STRPTR)((ra)->ra_Buff))
#define ARGLEN(arg)   (((const struct RexxArg *)((const UBYTE *)(arg) - 8))->ra_Length)

/* Exact 128-byte NDK RexxMsg layout on 32-bit m68k */
struct RexxMsg {
    struct Message  rm_Node;      /* 0..19 */
    APTR            rm_TaskBlock; /* 20..23 */
    APTR            rm_LibBase;   /* 24..27 */
    LONG            rm_Action;    /* 28..31 */
    LONG            rm_Result1;   /* 32..35 */
    LONG            rm_Result2;   /* 36..39 */
    STRPTR          rm_Args[16];  /* 40..103 */
    struct MsgPort *rm_PassPort;  /* 104..107 */
    STRPTR          rm_CommAddr;  /* 108..111 */
    STRPTR          rm_FileExt;   /* 112..115 */
    LONG            rm_Stdin;     /* 116..119 */
    LONG            rm_Stdout;    /* 120..123 */
    LONG            rm_avail;     /* 124..127 */
};

#define RXCOMM       0x01000000L
#define RXFUNC       0x02000000L
#define RXFF_NOIO    (1L << 16)
#define RXFF_RESULT  (1L << 17)
#define RXFF_STRING  (1L << 18)
#define RXFF_NONRET  (1L << 20)

/* rexxsyslib.library v36.23 functions */
STRPTR          rxs_CreateArgstring(const char *str, ULONG length);
void            rxs_DeleteArgstring(STRPTR argstring);
LONG            rxs_LengthArgstring(const char *argstring);
struct RexxMsg *rxs_CreateRexxMsg(struct MsgPort *port, const char *extension, const char *host);
void            rxs_DeleteRexxMsg(struct RexxMsg *packet);
void            rxs_ClearRexxMsg(struct RexxMsg *msgptr, ULONG count);
BOOL            rxs_FillRexxMsg(struct RexxMsg *msgptr, ULONG count, ULONG mask);
BOOL            rxs_IsRexxMsg(const struct RexxMsg *msgptr);
ULONG           rxs_LockRexxBase(ULONG resource);
void            rxs_UnlockRexxBase(ULONG resource);

/* Dynamic ARexx host port handler callback */
typedef int (*arexx_port_handler_fn)(const char *port_name, const char *cmd, int want_res,
                                     char *res_out, size_t rsz, void *user_data);

/* Kernel PutMsg hook & dynamic host port registry */
int             arexx_try_dispatch_port_msg(struct MsgPort *mp, struct Message *msg);
struct MsgPort *arexx_register_port(const char *name, arexx_port_handler_fn fn, void *user_data);
void            arexx_unregister_port(const char *name);
int             arexx_register_async_port(struct MsgPort *mp);
void            arexx_unregister_async_port(struct MsgPort *mp);
int             arexx_is_async_port(const struct MsgPort *mp);
int             arexx_host_port_count(void);
int             arexx_get_active_var(const char *name, char *out, size_t osz);
int             arexx_set_active_var(const char *name, const char *val);
int             arexx_exec_string(const char *script, const char *argstr, char *result_out, size_t res_sz);
int             arexx_exec_file(const char *path, const char *argstr, char *result_out, size_t res_sz);
int             arexx_send_to_port_ex(const char *port_name, const char *cmd, int want_res,
                                      char *res_out, size_t rsz);

#endif /* REXX_STORAGE_H */
