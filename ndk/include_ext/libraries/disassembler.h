/* Clean-room disassembler.h for AmI x64 v0.7 (disassembler.library v40.5) */
#ifndef LIBRARIES_DISASSEMBLER_H
#define LIBRARIES_DISASSEMBLER_H
#include <exec/types.h>
#define DISASSEMBLER_NAME "disassembler.library"
struct DisData {
    APTR ds_From; APTR ds_UpTo; APTR ds_PC;
    void *ds_PutProc; APTR ds_UserData; APTR ds_UserBase;
    UWORD ds_Truncate; UWORD ds_reserved;
};
#endif
