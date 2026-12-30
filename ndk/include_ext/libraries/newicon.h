/* Clean-room newicon.h for AmI x64 v0.7 (newicon.library v40.1) */
#ifndef LIBRARIES_NEWICON_H
#define LIBRARIES_NEWICON_H
#include <exec/types.h>
#include <exec/libraries.h>
#define NEWICONNAME "newicon.library"
struct ChunkyImage {
    UWORD Width, Height, NumColors, Flags;
    UBYTE *Palette, *ChunkyData;
};
struct NewDiskObject {
    APTR ndo_StdObject;
    struct ChunkyImage *ndo_NormalImage;
    struct ChunkyImage *ndo_SelectedImage;
};
#endif
