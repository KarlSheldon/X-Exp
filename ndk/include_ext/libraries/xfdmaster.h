/* Clean-room xfdmaster.h for AmI x64 v0.7 (xfdmaster.library v39.15) */
#ifndef LIBRARIES_XFDMASTER_H
#define LIBRARIES_XFDMASTER_H
#include <exec/types.h>
#define XFDM_NAME "xfdmaster.library"
#define XFDOBJ_BUFFERINFO  1UL
#define XFDOBJ_SEGMENTINFO 2UL
#define XFDOBJ_LINKERINFO  3UL
#define XFDOBJ_SCANNODE    4UL
#define XFDOBJ_SCANHOOK    5UL
#define XFDERR_OK            0U
#define XFDERR_NOMEMORY      1U
#define XFDERR_UNKNOWN       4U
#define XFDERR_NOSOURCE      5U
#define XFDERR_BADHUNK       7U
#define XFDERR_CORRUPTEDDATA 8U
#define XFDERR_NOHUNKHEADER  0x1001U
struct xfdBufferInfo {
    APTR xfdbi_SourceBuffer; ULONG xfdbi_SourceBufLen; APTR xfdbi_Slave;
    STRPTR xfdbi_PackerName; UWORD xfdbi_PackerFlags; UWORD xfdbi_Error;
    APTR xfdbi_TargetBuffer; ULONG xfdbi_TargetBufMemType;
    ULONG xfdbi_TargetBufLen; ULONG xfdbi_TargetBufSaveLen;
    ULONG xfdbi_DecrAddress; ULONG xfdbi_JmpAddress; APTR xfdbi_Special;
    UWORD xfdbi_Flags; UWORD xfdbi_Reserved0;
    ULONG xfdbi_MinTargetLen; ULONG xfdbi_FinalTargetLen;
    APTR xfdbi_UserTargetBuf; ULONG xfdbi_UserTargetBufLen; ULONG xfdbi_MinSourceLen;
};
#endif
