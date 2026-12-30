# AmigaOS68k Google Drive System Disk Connector

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

Clean-room Google Drive system disk integration mounting a Google Drive account as a live AmigaDOS volume (`GDRIVE:` / `GD0:`) and POSIX mount point (`/mnt/gdrive`) backed by strict-TLS OAuth 2.0 + Google Drive v3 REST.

## Architecture

```
+----------------------------------------------------------------------+
|  Workbench 3.2 Desktop / AmI x64 Shell / POSIX Applications             |
|   - Cloud Disk icon ("GDRIVE:", show_all = TRUE via DefIcons)        |
|   - GDrivePrefs Workbench GUI (SYS:Prefs/GDrive) & MountGDrive CLI   |
|   - Standard AmigaDOS (Dir, List, Type, Copy, MakeDir, Rename, Del)  |
|   - Standard POSIX (ls, cat, shell redirection, open/read/write)     |
+----------------------------------------------------------------------+
|  Kernel VFS Provider: m68k_kernel/vfs/gdrive_vfs.c                   |
|   - FS_TYPE_GDRIVE (17)                                              |
|   - Dual mount: GDRIVE: (alias GD0:, GoogleDrive:) + /mnt/gdrive     |
|   - In-memory tree cache (up to 256 KiB preload, 4 MiB max payload)  |
|   - Pending writeback queue (CREATE, WRITE, MKDIR, RENAME, DELETE)   |
+----------------------------------------------------------------------+
|  SYS_AMIGA_LVO (#499) Bridge: ops 16..23 (gdrive_ipc.h)              |
+----------------------------------------------------------------------+
|  User-Space Sync Daemon: /usr/sbin/gdrived (tools/gdrived/gdrived.c) |
|   - libcurl 8.11.1 + mbedTLS 3.6.2 (strict TLS CA verification)      |
|   - OAuth 2.0 refresh token & Device Authorization flow              |
|   - Google Drive v3 REST: /about, /files, alt=media, Docs export     |
+----------------------------------------------------------------------+
```

## Configuration (`ENVARC:GDrive/config.ini`)

Both `GDrivePrefs` and `/usr/sbin/gdrived` share `ENVARC:GDrive/config.ini`:

| Key | Purpose |
| --- | --- |
| `api_base` | Drive v3 REST API base URL (default `https://www.googleapis.com/drive/v3`) |
| `upload_base` | Multipart/media upload endpoint base URL |
| `token_url` | OAuth 2.0 token endpoint URL |
| `client_id` / `client_secret` | OAuth 2.0 desktop/device client credentials |
| `refresh_token` | Persisted OAuth 2.0 refresh token |
| `label` | Volume label displayed on Workbench desktop (default `GDRIVE`) |
| `cacert` | Custom PEM CA bundle path for strict TLS verification (optional override of system bundle) |
| `auto_sync` | `1` to enable automatic writeback syncing, `0` for manual `SYNC` |
| `insecure` | Leave `0` for strict TLS verification (default) |

## Kernel ↔ Daemon IPC (`m68k_kernel/include/gdrive_ipc.h`)

Uses `SYS_AMIGA_LVO` (`#499`) with fixed-size structs:

| `op` (`d1`) | Constant | Payload Struct | Purpose |
| --- | --- | --- | --- |
| `16` | `GD_IPC_MOUNT` | `gdrive_ipc_mount_t` | Register & mount `GDRIVE:` / `GD0:` / `/mnt/gdrive` with quota & account email |
| `17` | `GD_IPC_UNMOUNT` | — | Unmount volume and clear desktop Cloud Disk icon |
| `18` | `GD_IPC_CLEAR_TREE` | — | Clear cached directory tree before full refresh |
| `19` | `GD_IPC_PUT_NODE` | `gdrive_ipc_node_t` | Insert/update file or directory node (optional preloaded content pointer) |
| `20` | `GD_IPC_POP_OP` | `gdrive_ipc_op_t` | Pop next pending VFS mutation (`CREATE`, `WRITE`, `MKDIR`, `RENAME`, `DELETE`) |
| `21` | `GD_IPC_ACK_OP` | `gdrive_ipc_ack_t` | Acknowledge remote completion & assign Drive `file_id` to newly created nodes |
| `22` | `GD_IPC_STATUS` | `gdrive_ipc_status_t` | Query mount state, node count, pending ops, quota, last sync time, email |
| `23` | `GD_IPC_SET_QUOTA` | `gdrive_ipc_quota_t` | Update Drive total/used storage quota |

## CLI & Workbench Usage

```sh
# Direct daemon usage
/usr/sbin/gdrived --device-auth   # Interactive OAuth 2.0 device authorization flow
/usr/sbin/gdrived --mount         # Authenticate, fetch tree, mount GDRIVE: / /mnt/gdrive
/usr/sbin/gdrived --sync          # Push pending writes/mkdirs/renames/deletes & refresh
/usr/sbin/gdrived --fetch <path>  # Lazy-download file content (>256 KiB preload threshold)
/usr/sbin/gdrived --status        # Print mount state, quota, node count & pending ops
/usr/sbin/gdrived --unmount       # Unmount GDRIVE: and /mnt/gdrive

# AmigaDOS wrappers & Workbench Preferences GUI
MountGDrive                       # Mount (or pass --sync / --unmount / --status)
GDrivePrefs                       # Open Workbench Google Drive Preferences GUI
GDrivePrefs STATUS                # CLI status query (also SHOW, MOUNT, SYNC, UNMOUNT, OPEN)
```

Once mounted, `GDRIVE:` appears on Workbench 3.2 as a **Cloud Disk** icon with `show_all = TRUE`, so all remote files and Google Docs exports appear immediately via DefIcons without needing `.info` sidecars.

## Verification

Run the end-to-end strict-TLS QEMU test suite (starts a local ECDSA P-256 HTTPS mock Drive v3 + OAuth 2.0 server with custom CA cert and zero `--insecure` flags):

```sh
python3 -u scripts/test_gdrive_qemu.sh
```

Verifies: `POST /oauth2/token`, `GET /about`, `GET /files`, `alt=media`, Google Doc export, AmigaDOS `Info`/`Dir`/`List`/`Type`, POSIX `ls`/`cat`/redirection, `MakeDir`, `Copy`, `Rename`, `Delete`, `Pending Ops: 0`, `UNMOUNT`, exact renamed byte payload + parent ID, and captures `gdrive_workbench_mount.png` with 0 `[68060 MMU FAULT]`.
