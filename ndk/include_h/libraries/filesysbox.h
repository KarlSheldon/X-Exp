/* Clean-room public header for filesysbox.library v54.2 */
#ifndef LIBRARIES_FILESYSBOX_H
#define LIBRARIES_FILESYSBOX_H

#include <exec/types.h>
#include <exec/ports.h>
#include <utility/tagitem.h>

#define FILESYSBOX_VERSION 54
#define FILESYSBOX_NAME    "filesysbox.library"
#define FUSE_VERSION       26

#define FBXQMM_MOUNT_NAME    1
#define FBXQMM_MOUNT_CONTROL 2
#define FBXQMM_FSSM          3
#define FBXQMM_ENVIRON       4

#define FBXT_FSFLAGS                 (TAG_USER + 1)
#define FBXT_FSSM                    (TAG_USER + 2)
#define FBXT_DOSTYPE                 (TAG_USER + 3)
#define FBXT_GET_CONTEXT             (TAG_USER + 4)
#define FBXT_ACTIVE_UPDATE_TIMEOUT   (TAG_USER + 5)
#define FBXT_INACTIVE_UPDATE_TIMEOUT (TAG_USER + 6)
#define FBXT_GMT_OFFSET              (TAG_USER + 101)

struct FbxFS;

#ifdef __cplusplus
extern "C" {
#endif

APTR          FbxQueryMountMsg(struct Message *msg, LONG attr);
struct FbxFS *FbxSetupFS(struct Message *msg, const struct TagItem *tags, APTR ops, LONG opssize, APTR udata);
LONG          FbxEventLoop(struct FbxFS *fs);
VOID          FbxCleanupFS(struct FbxFS *fs);
VOID          FbxReturnMountMsg(struct Message *msg, LONG r1, LONG r2);
LONG          FbxFuseVersion(void);
LONG          FbxVersion(void);
VOID          FbxSetSignalCallback(struct FbxFS *fs, APTR func, ULONG signals);
APTR          FbxInstallTimerCallback(struct FbxFS *fs, APTR func, ULONG period);
VOID          FbxUninstallTimerCallback(struct FbxFS *fs, APTR cb);
VOID          FbxSignalDiskChange(struct FbxFS *fs);
VOID          FbxCopyStringBSTRToC(BPTR src, STRPTR dst, ULONG size);
VOID          FbxCopyStringCToBSTR(CONST_STRPTR src, BPTR dst, ULONG size);
VOID          FbxQueryFS(struct FbxFS *fs, struct TagItem *tags);

#ifdef __cplusplus
}
#endif

#endif /* LIBRARIES_FILESYSBOX_H */
