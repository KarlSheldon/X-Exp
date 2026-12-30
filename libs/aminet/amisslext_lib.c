/* Clean-room amisslext.library v5.27 (companion extension library for AmiSSL v5).
 * Staged into SYS:Libs/AmiSSL/amisslext.library (0 B ROM cost).
 */
#include "aminet_lib_common.h"

ULONG c_ext_ver(void) { return (5U << 16) | 27U; }

struct Library *amisslext_init(struct Library *lib, APTR seglist, struct Library *sysbase) {
    (void)seglist; (void)sysbase;
    lib->lib_Version = 5;
    lib->lib_Revision = 27;
    return lib;
}

AMINET_LIB_BASE_STUBS(amisslext, amisslext_init)
LVO_FN0(_ax_ver, c_ext_ver)

static const APTR g_amisslext_functable[] __attribute__((section(".rodata"))) = {
    (APTR)_amisslext_open_entry,
    (APTR)_amisslext_close_entry,
    (APTR)_amisslext_expunge_entry,
    (APTR)_amisslext_extfunc_entry,
    (APTR)_ax_ver,
    (APTR)0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG(amisslext, "amisslext.library", "amisslext 5.27 (AmI x64 AmiSSL v5 ext)", 5)
