/* Clean-room ttengine.h for AmI x64 v0.7 (ttengine.library v7.2) */
#ifndef LIBRARIES_TTENGINE_H
#define LIBRARIES_TTENGINE_H
#include <exec/types.h>
#define TTENGINENAME "ttengine.library"
#define TT_FontFile   0x6EDA0000UL
#define TT_FontStyle  0x6EDA0001UL
#define TT_FamilyTable 0x6EDA0002UL
#define TT_FontSize   0x6EDA0003UL
#define TT_FontWeight 0x6EDA0004UL
#define TT_Antialias  0x6EDA000FUL
#define TT_Encoding   0x6EDA0010UL
#define TT_FontName   0x6EDA0011UL
#define TT_FamilyName 0x6EDA0012UL
struct TT_Pixmap { ULONG ttp_Size, ttp_Width, ttp_Height; UBYTE *ttp_Data; };
#endif
