/* Clean-room reqtools.h reference header for AmI x64 v0.7 */
#ifndef LIBRARIES_REQTOOLS_H
#define LIBRARIES_REQTOOLS_H
#include <exec/types.h>
#include <utility/tagitem.h>
#define REQTOOLSNAME "reqtools.library"
#define REQTOOLSVERSION 38
#define RT_FILEREQ 0
#define RT_REQINFO 1
#define RT_FONTREQ 2
#define RT_SCREENMODEREQ 3
struct rtFileRequester { char *Dir; ULONG Flags; };
struct rtFontRequester { ULONG Flags; };
struct rtScreenModeRequester { ULONG DisplayID; UWORD DisplayWidth; UWORD DisplayHeight; UWORD DisplayDepth; };
#endif
