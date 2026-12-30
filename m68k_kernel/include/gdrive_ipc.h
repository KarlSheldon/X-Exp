#ifndef AMIGAOS68K_GDRIVE_IPC_H
#define AMIGAOS68K_GDRIVE_IPC_H

#include <stdint.h>

/* Shared ABI between m68k_kernel/vfs/gdrive_vfs.c (SYS_AMIGA_LVO ops 16..23)
 * and user-space /usr/sbin/gdrived. Fixed-size fields only. */
#define GD_SYS_AMIGA_LVO   499

#define GD_IPC_MOUNT       16
#define GD_IPC_UNMOUNT     17
#define GD_IPC_CLEAR_TREE  18
#define GD_IPC_PUT_NODE    19
#define GD_IPC_POP_OP      20
#define GD_IPC_ACK_OP      21
#define GD_IPC_STATUS      22
#define GD_IPC_SET_QUOTA   23

#define GD_OP_CREATE       1U
#define GD_OP_WRITE        2U
#define GD_OP_MKDIR        3U
#define GD_OP_RENAME       4U
#define GD_OP_DELETE       5U

#define GD_MAX_PAYLOAD_BYTES (4U * 1024U * 1024U)
#define GD_PRELOAD_MAX_BYTES (256U * 1024U)

typedef struct {
    char     label[36];
    char     email[96];
    char     api_base[192];
    uint32_t total_hi;
    uint32_t total_lo;
    uint32_t used_hi;
    uint32_t used_lo;
    uint32_t auto_sync;
} gdrive_ipc_mount_t;

typedef struct {
    char     file_id[64];
    char     path[192];
    char     mime[64];
    uint32_t size;
    uint32_t mtime;
    uint32_t is_dir;
    uint32_t loaded;
    uint32_t data_va;
    uint32_t data_len;
} gdrive_ipc_node_t;

typedef struct {
    uint32_t op;
    uint32_t is_dir;
    uint32_t size;
    uint32_t data_va;
    uint32_t data_cap;
    uint32_t data_len;
    char     file_id[64];
    char     parent_id[64];
    char     path[192];
    char     new_path[192];
    char     new_parent_id[64];
} gdrive_ipc_op_t;

typedef struct {
    char     path[192];
    char     assigned_id[64];
    uint32_t ok;
} gdrive_ipc_ack_t;

typedef struct {
    uint32_t mounted;
    uint32_t node_cnt;
    uint32_t pending_ops;
    uint32_t auto_sync;
    uint32_t total_hi;
    uint32_t total_lo;
    uint32_t used_hi;
    uint32_t used_lo;
    uint32_t last_sync_sec;
    char     label[36];
    char     email[96];
    char     api_base[192];
} gdrive_ipc_status_t;

typedef struct {
    uint32_t total_hi;
    uint32_t total_lo;
    uint32_t used_hi;
    uint32_t used_lo;
} gdrive_ipc_quota_t;

#endif /* AMIGAOS68K_GDRIVE_IPC_H */
