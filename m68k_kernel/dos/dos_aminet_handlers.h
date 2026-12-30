/* Clean-room extended Aminet-compatible DOS device handlers.
 * Linked into .text ROM (preserving tight .extrom budget) with minimal
 * dispatch hooks in kickstart/libs/dos_lib.c.
 */
#ifndef DOS_AMINET_HANDLERS_H
#define DOS_AMINET_HANDLERS_H

#include "k68_kernel.h"

/* Returns 1 if name belongs to a non-filesystem extended stream handler. */
int dos_ext_is_nonfs(const char *name);

/* Device classification for dos_DeviceProc():
 *   0 = not an extended handler
 *   1 = NIL-like (NULL DeviceProc task)
 *   2 = console-like (ConsoleTask)
 *   3 = filesystem/stream/root-like (FileSysTask)
 */
int dos_ext_device_class(const char *dev);

/* Appends all extended handler device entries to DosList (LDF_DEVICES). */
void dos_ext_push_doslist(void (*push_fn)(const char *name, LONG type, APTR task, BPTR startup),
                          int (*has_fn)(const char *name),
                          APTR con_t, APTR fs_t);

/* Extended Open() dispatch.
 * Returns:
 *   >= 0  : allocated ext_id handled by dos_ext_read/write/seek/close
 *   -1    : not matched by extended handlers
 *   -2    : matched alias handled by dos_lib.c fast-path flags
 *   -3    : matched and failed (caller should return 0; ioerr already set)
 */
int dos_ext_open(const char *name, LONG mode,
                 int *is_con_out, int *is_raw_out,
                 int *is_nil_out, int *is_prt_out,
                 uint64_t *size_out);

LONG dos_ext_read(int ext_id, void *buf, LONG len, uint64_t *pos, int *eof);
LONG dos_ext_write(int ext_id, const void *buf, LONG len, uint64_t *pos);
LONG dos_ext_seek(int ext_id, LONG offset, LONG mode, uint64_t *pos, uint64_t size);
void dos_ext_close(int ext_id);

/* ROOT: / PROC: / ARC: virtual directory helpers. */
int dos_ext_is_root_path(const char *name);
int dos_ext_root_fill_entries(fs_dirent_t *ents, int max_ents);
int dos_ext_is_vdir_path(const char *name);
int dos_ext_vdir_fill_entries(const char *path, fs_dirent_t *ents, int max_ents);

#endif /* DOS_AMINET_HANDLERS_H */
