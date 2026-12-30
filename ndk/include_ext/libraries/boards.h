/* Clean-room boards.h for AmI x64 v0.7 (boards.library v3.1) */
#ifndef LIBRARIES_BOARDS_H
#define LIBRARIES_BOARDS_H
#include <exec/types.h>
#define BOARDSNAME "boards.library"
struct BoardInfo {
    APTR ConfigDev; ULONG bi_flags;
    STRPTR bi_ConfigDev, bi_ExAddress, bi_ExSize, bi_ManuID, bi_ProdID;
    STRPTR bi_ManuName, bi_ProdName, bi_cd_flags, bi_er_type, bi_er_serial;
};
#endif
