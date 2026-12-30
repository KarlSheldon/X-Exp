/* Clean-room z.h for AmI x64 v0.7 (z.library v51.2) */
#ifndef LIBRARIES_Z_H
#define LIBRARIES_Z_H
#include <exec/types.h>
#define ZLIBNAME "z.library"
#define Z_NO_FLUSH 0
#define Z_FINISH 4
#define Z_OK 0
#define Z_STREAM_END 1
#define Z_STREAM_ERROR (-2)
#define Z_DATA_ERROR (-3)
#define Z_MEM_ERROR (-4)
#define Z_BUF_ERROR (-5)
typedef struct z_stream_s {
    UBYTE *next_in; ULONG avail_in; ULONG total_in;
    UBYTE *next_out; ULONG avail_out; ULONG total_out;
    char *msg; APTR state;
    APTR (*zalloc)(APTR, ULONG, ULONG);
    void (*zfree)(APTR, APTR);
    APTR opaque; LONG data_type; ULONG adler; ULONG reserved;
} z_stream;
#endif
