/* Clean-room asyncio.library v40.6 (on-disk Amiga Hunk shared library).
 * Buffered double-buffer-compatible async I/O over dos.library.
 * LVOs:
 *   -30 OpenAsync       -36 OpenAsyncFromFH  -42 CloseAsync      -48 SeekAsync
 *   -54 ReadAsync       -60 WriteAsync       -66 ReadCharAsync   -72 WriteCharAsync
 *   -78 ReadLineAsync   -84 WriteLineAsync   -90 FGetsAsync      -96 FGetsLenAsync
 *   -102 PeekAsync
 */
#include "aminet_lib_common.h"

#define MODE_READ      0
#define MODE_WRITE     1
#define MODE_APPEND    2

typedef struct {
    BPTR  af_File;
    LONG  af_Mode;
    UBYTE *af_Buf;
    ULONG af_BufSize;
    ULONG af_Pos;
    ULONG af_Filled;
    BOOL  af_OwnFH;
    BOOL  af_Dirty;
} async_file_t;

static struct Library *g_dos = NULL;

struct Library *aio_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 40;
    lib->lib_Revision = 6;
    g_dos = am_OpenLibrary("dos.library", 36);
    return lib;
}

static void aio_flush(async_file_t *af) {
    if (af && af->af_Dirty && af->af_Pos > 0 && g_dos) {
        (void)am_dos_Write(g_dos, af->af_File, af->af_Buf, (LONG)af->af_Pos);
        af->af_Pos = 0;
        af->af_Dirty = FALSE;
    }
}

static async_file_t *aio_wrap(BPTR fh, LONG mode, ULONG bufSize, BOOL own) {
    if (!fh) return NULL;
    if (bufSize < 1024) bufSize = 8192;
    async_file_t *af = (async_file_t *)am_AllocMem(sizeof(*af), MEMF_PUBLIC | MEMF_CLEAR);
    if (!af) { if (own && g_dos) am_dos_Close(g_dos, fh); return NULL; }
    af->af_Buf = (UBYTE *)am_AllocMem(bufSize, MEMF_PUBLIC);
    if (!af->af_Buf) {
        am_FreeMem(af, sizeof(*af));
        if (own && g_dos) am_dos_Close(g_dos, fh);
        return NULL;
    }
    af->af_File = fh;
    af->af_Mode = mode;
    af->af_BufSize = bufSize;
    af->af_OwnFH = own;
    return af;
}

APTR c_OpenAsync(CONST_STRPTR name, LONG mode, LONG bufSize) {
    if (!g_dos || !name) return NULL;
    LONG dm = (mode == MODE_READ) ? 1005 : (mode == MODE_WRITE ? 1006 : 1004);
    BPTR fh = am_dos_Open(g_dos, name, dm);
    if (!fh) return NULL;
    if (mode == MODE_APPEND) am_dos_Seek(g_dos, fh, 0, 1);
    return aio_wrap(fh, mode, (ULONG)(bufSize > 0 ? bufSize : 8192), TRUE);
}

APTR c_OpenAsyncFromFH(BPTR fh, LONG mode, LONG bufSize) {
    return aio_wrap(fh, mode, (ULONG)(bufSize > 0 ? bufSize : 8192), FALSE);
}

LONG c_CloseAsync(async_file_t *af) {
    if (!af) return 0;
    aio_flush(af);
    LONG rc = 0;
    if (af->af_OwnFH && g_dos && af->af_File) rc = am_dos_Close(g_dos, af->af_File);
    if (af->af_Buf) am_FreeMem(af->af_Buf, af->af_BufSize);
    am_FreeMem(af, sizeof(*af));
    return rc;
}

LONG c_SeekAsync(async_file_t *af, LONG pos, LONG mode) {
    if (!af || !g_dos) return -1;
    aio_flush(af);
    LONG cur = am_dos_Seek(g_dos, af->af_File, 0, 0);
    if (af->af_Mode == MODE_READ && af->af_Filled > af->af_Pos) {
        cur -= (LONG)(af->af_Filled - af->af_Pos);
    }
    af->af_Pos = 0;
    af->af_Filled = 0;
    if (mode == 0 /* MODE_CURRENT */) {
        (void)am_dos_Seek(g_dos, af->af_File, cur + pos, -1);
    } else if (mode < 0 /* MODE_START */) {
        (void)am_dos_Seek(g_dos, af->af_File, pos, -1);
    } else {
        (void)am_dos_Seek(g_dos, af->af_File, pos, 1);
    }
    return cur;
}

LONG c_ReadAsync(async_file_t *af, UBYTE *buf, LONG len) {
    if (!af || !buf || len < 0 || !g_dos) return -1;
    LONG total = 0;
    while (total < len) {
        if (af->af_Pos >= af->af_Filled) {
            LONG n = am_dos_Read(g_dos, af->af_File, af->af_Buf, (LONG)af->af_BufSize);
            if (n <= 0) break;
            af->af_Pos = 0;
            af->af_Filled = (ULONG)n;
        }
        LONG avail = (LONG)(af->af_Filled - af->af_Pos);
        LONG take = (len - total < avail) ? (len - total) : avail;
        memcpy(buf + total, af->af_Buf + af->af_Pos, (unsigned long)take);
        af->af_Pos += (ULONG)take;
        total += take;
    }
    return total;
}

LONG c_WriteAsync(async_file_t *af, const UBYTE *buf, LONG len) {
    if (!af || !buf || len < 0 || !g_dos) return -1;
    LONG total = 0;
    while (total < len) {
        LONG space = (LONG)(af->af_BufSize - af->af_Pos);
        LONG take = (len - total < space) ? (len - total) : space;
        memcpy(af->af_Buf + af->af_Pos, buf + total, (unsigned long)take);
        af->af_Pos += (ULONG)take;
        af->af_Dirty = TRUE;
        total += take;
        if (af->af_Pos >= af->af_BufSize) aio_flush(af);
    }
    return total;
}

LONG c_ReadCharAsync(async_file_t *af) {
    UBYTE c = 0;
    return (c_ReadAsync(af, &c, 1) == 1) ? (LONG)c : -1;
}

LONG c_WriteCharAsync(async_file_t *af, LONG ch) {
    UBYTE c = (UBYTE)(ch & 0xFF);
    return (c_WriteAsync(af, &c, 1) == 1) ? (LONG)c : -1;
}

LONG c_ReadLineAsync(async_file_t *af, STRPTR buf, LONG size) {
    if (!af || !buf || size <= 0) return -1;
    LONG i = 0;
    while (i + 1 < size) {
        LONG c = c_ReadCharAsync(af);
        if (c < 0) break;
        buf[i++] = (char)c;
        if (c == '\n') break;
    }
    buf[i] = '\0';
    return i;
}

LONG c_WriteLineAsync(async_file_t *af, CONST_STRPTR s) {
    if (!af || !s) return -1;
    LONG n = (LONG)am_strlen(s);
    if (c_WriteAsync(af, (const UBYTE *)s, n) != n) return -1;
    return n;
}

STRPTR c_FGetsAsync(async_file_t *af, STRPTR buf, LONG size) {
    return (c_ReadLineAsync(af, buf, size) > 0) ? buf : NULL;
}

STRPTR c_FGetsLenAsync(async_file_t *af, STRPTR buf, LONG size, LONG *len_out) {
    LONG n = c_ReadLineAsync(af, buf, size);
    if (len_out) *len_out = n;
    return (n > 0) ? buf : NULL;
}

LONG c_PeekAsync(async_file_t *af, UBYTE *buf, LONG len) {
    if (!af || !buf || len <= 0 || !g_dos) return -1;
    if (af->af_Pos >= af->af_Filled) {
        LONG n = am_dos_Read(g_dos, af->af_File, af->af_Buf, (LONG)af->af_BufSize);
        if (n <= 0) return 0;
        af->af_Pos = 0;
        af->af_Filled = (ULONG)n;
    }
    LONG avail = (LONG)(af->af_Filled - af->af_Pos);
    if (len > avail) len = avail;
    memcpy(buf, af->af_Buf + af->af_Pos, (unsigned long)len);
    return len;
}

AMINET_LIB_BASE_STUBS(aio, aio_init)
LVO_FN3(_aio_open,     c_OpenAsync,       "%a0", "%d0", "%d1")
LVO_FN3(_aio_openfh,   c_OpenAsyncFromFH, "%d0", "%d1", "%d2")
LVO_FN1(_aio_close,    c_CloseAsync,      "%a0")
LVO_FN3(_aio_seek,     c_SeekAsync,       "%a0", "%d0", "%d1")
LVO_FN3(_aio_read,     c_ReadAsync,       "%a0", "%a1", "%d0")
LVO_FN3(_aio_write,    c_WriteAsync,      "%a0", "%a1", "%d0")
LVO_FN1(_aio_readch,   c_ReadCharAsync,   "%a0")
LVO_FN2(_aio_writech,  c_WriteCharAsync,  "%a0", "%d0")
LVO_FN3(_aio_readln,   c_ReadLineAsync,   "%a0", "%a1", "%d0")
LVO_FN2(_aio_writeln,  c_WriteLineAsync,  "%a0", "%a1")
LVO_FN3(_aio_fgets,    c_FGetsAsync,      "%a0", "%a1", "%d0")
LVO_FN4(_aio_fgetslen, c_FGetsLenAsync,   "%a0", "%a1", "%d0", "%a2")
LVO_FN3(_aio_peek,     c_PeekAsync,       "%a0", "%a1", "%d0")

static const ULONG g_aio_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_aio_open_entry, (ULONG)_aio_close_entry, (ULONG)_aio_expunge_entry, (ULONG)_aio_extfunc_entry,
    (ULONG)_aio_open,     /* -30 */
    (ULONG)_aio_openfh,   /* -36 */
    (ULONG)_aio_close,    /* -42 */
    (ULONG)_aio_seek,     /* -48 */
    (ULONG)_aio_read,     /* -54 */
    (ULONG)_aio_write,    /* -60 */
    (ULONG)_aio_readch,   /* -66 */
    (ULONG)_aio_writech,  /* -72 */
    (ULONG)_aio_readln,   /* -78 */
    (ULONG)_aio_writeln,  /* -84 */
    (ULONG)_aio_fgets,    /* -90 */
    (ULONG)_aio_fgetslen, /* -96 */
    (ULONG)_aio_peek,     /* -102 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(aio, "asyncio.library", "asyncio 40.6 (Clean-Room)", 40)
