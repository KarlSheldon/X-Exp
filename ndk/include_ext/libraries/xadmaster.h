/* Clean-room xadmaster.h for AmI x64 v0.7 (xadmaster.library v13.1) */
#ifndef LIBRARIES_XADMASTER_H
#define LIBRARIES_XADMASTER_H
#include <exec/types.h>
#include <utility/tagitem.h>
#define XADNAME "xadmaster.library"
#define XAD_INSIZE        (TAG_USER + 1U)
#define XAD_INFILENAME    (TAG_USER + 2U)
#define XAD_INFILEHANDLE  (TAG_USER + 3U)
#define XAD_INMEMORY      (TAG_USER + 4U)
#define XAD_OUTSIZE       (TAG_USER + 10U)
#define XAD_OUTFILENAME   (TAG_USER + 11U)
#define XAD_OUTFILEHANDLE (TAG_USER + 12U)
#define XAD_OUTMEMORY     (TAG_USER + 13U)
#define XAD_OBJNAMESIZE   (TAG_USER + 20U)
#define XAD_ENTRYNUMBER   (TAG_USER + 52U)
#define XADOBJ_ARCHIVEINFO 1UL
#define XADOBJ_FILEINFO    2UL
#define XADERR_OK          0L
#endif
