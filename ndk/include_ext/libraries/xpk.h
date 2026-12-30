#ifndef LIBRARIES_XPK_H
#define LIBRARIES_XPK_H
#include <exec/types.h>
#include <utility/tagitem.h>
#define XPKNAME          "xpkmaster.library"
#define XPK_TAG_BASE     (TAG_USER + 0x58504B00UL)
#define XPK_InName       (XPK_TAG_BASE + 0x01UL)
#define XPK_InBuf        (XPK_TAG_BASE + 0x02UL)
#define XPK_InLen        (XPK_TAG_BASE + 0x03UL)
#define XPK_OutName      (XPK_TAG_BASE + 0x11UL)
#define XPK_OutBuf       (XPK_TAG_BASE + 0x12UL)
#define XPK_OutBufLen    (XPK_TAG_BASE + 0x13UL)
#define XPK_GetOutLen    (XPK_TAG_BASE + 0x14UL)
#define XPK_GetOutBuf    (XPK_TAG_BASE + 0x15UL)
#define XPK_PackMethod   (XPK_TAG_BASE + 0x20UL)
#define XPK_PackersQuery (XPK_TAG_BASE + 0x30UL)
struct XpkFib { ULONG xf_Type, xf_CSize, xf_USize, xf_ID, xf_Flags; char xf_Head[16]; };
struct XpkPackerList { ULONG xpl_NumPackers; char xpl_Packers[16][6]; };
#endif
