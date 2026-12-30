/* Clean-room cdplayer.h for AmI x64 v0.7 (cdplayer.library v37.0) */
#ifndef LIBRARIES_CDPLAYER_H
#define LIBRARIES_CDPLAYER_H
#include <exec/types.h>
#define CDPLAYERNAME "cdplayer.library"
#define CDPLAYERVERSION 37
struct CD_TOC { UBYTE cdc_NumTracks, cdc_ActTitle, cdc_Flags[100]; ULONG cdc_Addr[100]; };
struct CD_Time { ULONG cdt_TrackCurBase, cdt_TrackRemainBase, cdt_TrackCompleteBase, cdt_AllCurBase, cdt_AllRemainBase, cdt_AllCompleteBase; };
struct CD_Volume { UBYTE cdv_Chan0, cdv_Chan1, cdv_Chan2, cdv_Chan3; };
struct CD_Info { BYTE cdi_DeviceType; BOOL cdi_RemovableMedium; BYTE cdi_ANSIVersion; UBYTE cdi_VendorID[9], cdi_ProductID[17], cdi_ProductRev[5], cdi_VendorSpec[21]; };
#endif
