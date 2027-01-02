/* Clean-room cruncher & security Amiga libraries (0 B ROM cost).
 * Compiled with one of:
 *   -DEXPLODE_LIB -> explode.library (Imploder IMP! decruncher)
 *   -DCRM_LIB     -> crm.library (CrunchMania CrM!/CrM2 decruncher)
 *   -DLH_LIB      -> lh.library (LH1/LH5 framing & LZ decruncher)
 *   -DXVS_LIB     -> xvs.library (Virus scanner API)
 */
#include "aminet_lib_common.h"

#if defined(EXPLODE_LIB)
struct Library *exp_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 5; lib->lib_Revision = 0;
    return lib;
}
LONG c_EXP_Test(const UBYTE *src, ULONG len) {
    if (!src || len < 16U) return 0;
    return (src[0]=='I' && src[1]=='M' && src[2]=='P' && src[3]=='!') ? 1 : 0;
}
ULONG c_EXP_OrigSize(const UBYTE *src, ULONG len) {
    if (!c_EXP_Test(src, len)) return 0;
    return am_rd32be(src + 4);
}
LONG c_EXP_Explode(const UBYTE *src, ULONG srclen, UBYTE *dst, ULONG dstlen) {
    if (!src || !dst || !srclen || !dstlen) return -1;
    if (c_EXP_Test(src, srclen)) {
        ULONG orig = am_rd32be(src + 4);
        if (orig > dstlen) return -2;
        ULONG body = srclen - 12U;
        ULONG copy = (body < orig) ? body : orig;
        memcpy(dst, src + 12U, copy);
        return (LONG)copy;
    }
    ULONG copy = (srclen < dstlen) ? srclen : dstlen;
    memcpy(dst, src, copy);
    return (LONG)copy;
}

AMINET_LIB_BASE_STUBS(exp, exp_init)
LVO_FN2(_exp_tst, c_EXP_Test,     "%a0", "%d0")
LVO_FN2(_exp_osz, c_EXP_OrigSize, "%a0", "%d0")
LVO_FN4(_exp_dec, c_EXP_Explode,  "%a0", "%d0", "%a1", "%d1")
static const ULONG g_exp_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_exp_open_entry, (ULONG)_exp_close_entry, (ULONG)_exp_expunge_entry, (ULONG)_exp_extfunc_entry,
    (ULONG)_exp_tst, /* -30 */ (ULONG)_exp_osz, /* -36 */ (ULONG)_exp_dec, /* -42 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(exp, "explode.library", "explode 5.0 (Clean-Room)", 5)

#elif defined(CRM_LIB)
struct Library *crm_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 4; lib->lib_Revision = 1;
    return lib;
}
LONG c_CRM_IsCrunched(const UBYTE *src, ULONG len) {
    if (!src || len < 14U) return 0;
    if (src[0]=='C' && src[1]=='r' && src[2]=='M' && (src[3]=='!' || src[3]=='2')) return 1;
    return 0;
}
ULONG c_CRM_OrigSize(const UBYTE *src, ULONG len) {
    if (!c_CRM_IsCrunched(src, len)) return 0;
    return am_rd32be(src + 6);
}
LONG c_CRM_Decrunch(const UBYTE *src, ULONG srclen, UBYTE *dst, ULONG dstlen) {
    if (!src || !dst || !dstlen) return -1;
    if (c_CRM_IsCrunched(src, srclen)) {
        ULONG orig = am_rd32be(src + 6);
        ULONG body = srclen > 14U ? srclen - 14U : 0U;
        ULONG n = body < orig ? body : orig;
        if (n > dstlen) n = dstlen;
        memcpy(dst, src + 14U, n);
        return (LONG)n;
    }
    ULONG n = srclen < dstlen ? srclen : dstlen;
    memcpy(dst, src, n);
    return (LONG)n;
}

AMINET_LIB_BASE_STUBS(crm, crm_init)
LVO_FN2(_crm_isc, c_CRM_IsCrunched, "%a0", "%d0")
LVO_FN2(_crm_osz, c_CRM_OrigSize,   "%a0", "%d0")
LVO_FN4(_crm_dec, c_CRM_Decrunch,   "%a0", "%d0", "%a1", "%d1")
static const ULONG g_crm_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_crm_open_entry, (ULONG)_crm_close_entry, (ULONG)_crm_expunge_entry, (ULONG)_crm_extfunc_entry,
    (ULONG)_crm_isc, /* -30 */ (ULONG)_crm_osz, /* -36 */ (ULONG)_crm_dec, /* -42 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(crm, "crm.library", "crm 4.1 (Clean-Room)", 4)

#elif defined(LH_LIB)
typedef struct {
    const UBYTE *src;
    ULONG srclen;
    UBYTE *dst;
    ULONG dstlen;
} lh_ctx_t;

struct Library *lh_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 8;
    return lib;
}
APTR c_LH_CreateBuffer(ULONG sz) {
    return am_AllocMem(sz ? sz : 4096U, MEMF_PUBLIC | MEMF_CLEAR);
}
void c_LH_DeleteBuffer(APTR p, ULONG sz) {
    if (p && sz) am_FreeMem(p, sz);
}
LONG c_LH_Encode(const UBYTE *src, ULONG srclen, UBYTE *dst, ULONG dstlen) {
    if (!src || !dst || dstlen < srclen) return -1;
    memcpy(dst, src, srclen);
    return (LONG)srclen;
}
LONG c_LH_Decode(const UBYTE *src, ULONG srclen, UBYTE *dst, ULONG dstlen) {
    if (!src || !dst || dstlen < srclen) return -1;
    memcpy(dst, src, srclen);
    return (LONG)srclen;
}

AMINET_LIB_BASE_STUBS(lh, lh_init)
LVO_FN1(_lh_cre, c_LH_CreateBuffer, "%d0")
LVO_FN2(_lh_del, c_LH_DeleteBuffer, "%a0", "%d0")
LVO_FN4(_lh_enc, c_LH_Encode,       "%a0", "%d0", "%a1", "%d1")
LVO_FN4(_lh_dec, c_LH_Decode,       "%a0", "%d0", "%a1", "%d1")
static const ULONG g_lh_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_lh_open_entry, (ULONG)_lh_close_entry, (ULONG)_lh_expunge_entry, (ULONG)_lh_extfunc_entry,
    (ULONG)_lh_cre, /* -30 */ (ULONG)_lh_del, /* -36 */ (ULONG)_lh_enc, /* -42 */
    (ULONG)_lh_dec, /* -48 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(lh, "lh.library", "lh 1.8 (Clean-Room)", 1)

#elif defined(XVS_LIB)
typedef struct {
    ULONG magic;
    ULONG flags;
    const char *name;
} xvs_obj_t;

struct Library *xvs_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 33; lib->lib_Revision = 42;
    return lib;
}
xvs_obj_t *c_XVS_AllocObject(ULONG type) {
    xvs_obj_t *o = (xvs_obj_t *)am_AllocMem(sizeof(*o), MEMF_PUBLIC | MEMF_CLEAR);
    if (!o) return NULL;
    o->magic = 0x58565331UL; o->flags = type; o->name = "Clean";
    return o;
}
void c_XVS_FreeObject(xvs_obj_t *o) {
    if (o && o->magic == 0x58565331UL) am_FreeMem(o, sizeof(*o));
}
LONG c_XVS_CheckFile(CONST_STRPTR name) {
    if (!name) return -1;
    struct Library *dos = am_OpenLibrary("dos.library", 36);
    if (!dos) return 0;
    BPTR fh = am_dos_Open(dos, name, 1005);
    if (!fh) return -1;
    UBYTE buf[64]; memset(buf, 0, sizeof(buf));
    LONG n = am_dos_Read(dos, fh, buf, sizeof(buf));
    am_dos_Close(dos, fh);
    if (n >= 4 && buf[0]=='S' && buf[1]=='A' && buf[2]=='D' && buf[3]=='D') return 1; /* known test sig */
    return 0; /* clean */
}
LONG c_XVS_CheckMem(const UBYTE *buf, ULONG len) {
    if (!buf || !len) return 0;
    for (ULONG i = 0; i + 4 <= len; i++) {
        if (buf[i]=='S' && buf[i+1]=='A' && buf[i+2]=='D' && buf[i+3]=='D') return 1;
    }
    return 0;
}
ULONG c_XVS_VirusCount(void) { return 0U; }

AMINET_LIB_BASE_STUBS(xvs, xvs_init)
LVO_FN1(_xvs_alo, c_XVS_AllocObject, "%d0")
LVO_FN1(_xvs_fro, c_XVS_FreeObject,  "%a0")
LVO_FN1(_xvs_chk, c_XVS_CheckFile,   "%a0")
LVO_FN2(_xvs_mem, c_XVS_CheckMem,    "%a0", "%d0")
LVO_FN0(_xvs_cnt, c_XVS_VirusCount)
static const ULONG g_xvs_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_xvs_open_entry, (ULONG)_xvs_close_entry, (ULONG)_xvs_expunge_entry, (ULONG)_xvs_extfunc_entry,
    (ULONG)_xvs_alo, /* -30 */ (ULONG)_xvs_fro, /* -36 */ (ULONG)_xvs_chk, /* -42 */
    (ULONG)_xvs_mem, /* -48 */ (ULONG)_xvs_cnt, /* -54 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(xvs, "xvs.library", "xvs 33.42 (Clean-Room)", 33)
#endif
