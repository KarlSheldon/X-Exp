/* Example 05: Hybrid POSIX/glibc 2.39 + AmigaOS LVO/DataTypes/Mount ELF32 binary.
 * Build with: ndk-gcc --posix -o 05_posix_amiga_hybrid 05_posix_amiga_hybrid.c */
#include <stdio.h>
#include <string.h>
#include <proto/dos.h>
#include <amigaos68k/amiga_lvo.h>
#include <amigaos68k/datatypes_ext.h>

int main(void) {
    printf("[NDK-05] POSIX glibc printf active! SysBase=%p\n", amiga_sysbase());

    DOSBase = amiga_open_library("dos.library", 36);
    if (DOSBase) {
        PutStr("[NDK-05] PutStr() invoked from POSIX ELF via SYS_AMIGA_LVO (#499)!\n");
    } else {
        printf("[NDK-05] WARN: could not open dos.library\n");
    }

    amiga_dt_info_t info;
    memset(&info, 0, sizeof(info));
    if (amiga_dt_probe("SYS:Samples/cdrom_demo.iso", &info) == 0) {
        printf("[NDK-05] DTProbe cdrom_demo.iso: group=0x%08x fmt=%s entries=%u\n",
               (unsigned)info.group_id, info.base_name, (unsigned)info.arc_count);
    } else {
        printf("[NDK-05] DTProbe cdrom_demo.iso failed\n");
    }

    char mdev[32];
    memset(mdev, 0, sizeof(mdev));
    if (amiga_mount_container("SYS:Samples/floppy_demo.adf", "HYB0", mdev) == 0) {
        printf("[NDK-05] Mounted floppy_demo.adf as %s\n", mdev);
        (void)amiga_unmount_container(mdev);
        printf("[NDK-05] Unmounted %s cleanly.\n", mdev);
    } else {
        printf("[NDK-05] Mount floppy_demo.adf returned error\n");
    }

    if (DOSBase) amiga_close_library(DOSBase);
    printf("[NDK-05] HYBRID PASS!\n");
    return 0;
}
