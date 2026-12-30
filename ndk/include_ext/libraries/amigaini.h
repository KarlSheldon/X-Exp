/* Clean-room amigaini.h for AmI x64 v0.7 (amigaini.library v6.0) */
#ifndef LIBRARIES_AMIGAINI_H
#define LIBRARIES_AMIGAINI_H
#include <exec/types.h>
#define AMIGAININAME "amigaini.library"
#define AMIGAINI_VMIN 6
struct amigaini {
    char *filename; LONG error; char **list; LONG length;
    LONG groupstart; LONG groupend; STRPTR paramstr; STRPTR arraystr;
    LONG arraytype; LONG casesense;
};
#define INIE_Ok 0
#define INIV_Type_Int 0
#define INIV_Type_Str 1
#endif
