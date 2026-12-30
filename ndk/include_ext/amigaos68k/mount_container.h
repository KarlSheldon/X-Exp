#ifndef AMIGAOS68K_MOUNT_CONTAINER_H
#define AMIGAOS68K_MOUNT_CONTAINER_H

#include "amigaos68k/amiga_lvo.h"

/* Virtual container mount CLI & POSIX API:
 *   Mount <image-or-archive> [DEVNAME] [RO]
 *   MountImage <image-or-archive> [DEVNAME]
 *   Unmount <DEV:>
 *   Assign <DEV:> DISMOUNT
 *
 * Supported disk images: .adf (OFS/FFS), .adz (gzip ADF), .hdf (FFS/PFS3/RDB),
 *   .iso (ISO 9660 + Joliet + Rock Ridge), .bin/.cue (Mode 1/2 2352B raw CD), .img (FAT/etc.)
 * Supported archive containers (ArchiveFS, FS_TYPE_ARCHIVE=16):
 *   .zip, .7z/.7zip, .tar, .tar.gz/.tgz, .tar.bz2/.tbz2, .tar.xz/.txz,
 *   .gz, .bz2, .xz, .lha, .lhz, .rar
 */
#define AMIGAOS68K_FS_TYPE_ARCHIVE 16U

#endif /* AMIGAOS68K_MOUNT_CONTAINER_H */
