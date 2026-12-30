/* Clean-room iff.h for AmI x64 v0.7 (iff.library v23.2) */
#ifndef LIBRARIES_IFF_H
#define LIBRARIES_IFF_H
#include <exec/types.h>
#define IFFNAME "iff.library"
#define IFFL_MODE_READ  0UL
#define IFFL_MODE_WRITE 1UL
#define IFFL_COMPR_NONE     0x0000UL
#define IFFL_COMPR_BYTERUN1 0x0001UL
#define IFFL_MAKE_ID(a,b,c,d) (((ULONG)(a)<<24)|((ULONG)(b)<<16)|((ULONG)(c)<<8)|(ULONG)(d))
struct IFFL_Chunk { LONG ckID; LONG ckSize; };
struct IFFL_BMHD {
    UWORD w, h; WORD x, y; UBYTE nPlanes, masking, compression, pad1;
    UWORD transparentColor; UBYTE xAspect, yAspect; WORD pageWidth, pageHeight;
};
#endif
