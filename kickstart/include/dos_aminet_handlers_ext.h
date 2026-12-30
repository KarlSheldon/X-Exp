/* Clean-room extended Aminet DOS device handlers (Wave 2, linked in .extrom). */
#ifndef DOS_AMINET_HANDLERS_EXT_H
#define DOS_AMINET_HANDLERS_EXT_H

#include "k68_kernel.h"

int dos_ext2_is_nonfs(const char *name);
int dos_ext2_device_class(const char *dev);
void dos_ext2_push_doslist(void (*push_fn)(const char *name, LONG type, APTR task, BPTR startup),
                           int (*has_fn)(const char *name),
                           APTR con_t, APTR fs_t);

int dos_ext2_open(const char *name, LONG mode,
                  int *is_con_out, int *is_raw_out,
                  int *is_nil_out, int *is_prt_out,
                  uint64_t *size_out);
LONG dos_ext2_read(int id, void *buf, LONG len, uint64_t *pos, int *eof);
LONG dos_ext2_write(int id, const void *buf, LONG len, uint64_t *pos);
LONG dos_ext2_seek(int id, LONG offset, LONG mode, uint64_t *pos, uint64_t size);
void dos_ext2_close(int id);

/* Returns 0=not vdir, 2=PROC:, 3=ARC:/TAR:/ZIP:/LHA:/XAD: archive root */
int dos_ext2_is_vdir_path(const char *name);
int dos_ext2_vdir_fill_entries(const char *path, fs_dirent_t *ents, int max_ents);

/* Exported by kickstart/libs/dos_lib.c */
extern void dos_resolve_path(const char *in, char *out, size_t sz);

#endif /* DOS_AMINET_HANDLERS_EXT_H */
