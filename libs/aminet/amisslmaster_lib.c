/* Clean-room amisslmaster.library v5.27 (exact AmiSSL v5 FD ABI: 6 LVOs -30..-60).
 * Supports legacy InitAmiSSLMaster/OpenAmiSSL AND modern OpenAmiSSLTagList!
 * 0 B ROM cost — staged into SYS:Libs/amisslmaster.library.
 */
#include "aminet_lib_common.h"

#define AmiSSL_SocketBase         (TAG_USER + 0x01U)
#define AmiSSL_UsesOpenSSLStructs (TAG_USER + 0x0CU)
#define AmiSSL_GetAmiSSLBase      (TAG_USER + 0x0DU)
#define AmiSSL_GetAmiSSLExtBase   (TAG_USER + 0x0EU)
#define AmiSSL_InitAmiSSL         (TAG_USER + 0x10U)

struct AmiSSLMasterBase {
    struct Library lib;
    struct Library *sysbase;
    struct Library *amissl_base;
    struct Library *amisslext_base;
    LONG            api_version;
    LONG            uses_openssl_structs;
};

static struct AmiSSLMasterBase *g_am = NULL;

struct Library *am_open_v5(void) {
    if (!g_am) return NULL;
    if (g_am->amissl_base) return g_am->amissl_base;
    static const char *const paths[4] = {
        "LIBS:AmiSSL/amissl_v5.library",
        "AmiSSL:Libs/amissl_v5.library",
        "LIBS:amissl_v5.library",
        "amissl_v5.library"
    };
    for (int i = 0; i < 4; i++) {
        struct Library *b = am_OpenLibrary(paths[i], 0);
        if (b) { g_am->amissl_base = b; return b; }
    }
    return NULL;
}

struct Library *am_open_ext(void) {
    if (!g_am) return NULL;
    if (g_am->amisslext_base) return g_am->amisslext_base;
    static const char *const paths[3] = {
        "LIBS:AmiSSL/amisslext.library",
        "AmiSSL:Libs/amisslext.library",
        "amisslext.library"
    };
    for (int i = 0; i < 3; i++) {
        struct Library *b = am_OpenLibrary(paths[i], 0);
        if (b) { g_am->amisslext_base = b; return b; }
    }
    return NULL;
}

/* -30: InitAmiSSLMaster(APIVersion d0, UsesOpenSSLStructs d1) -> BOOL */
LONG c_init_master(LONG api_ver, LONG uses_structs) {
    if (!g_am) return FALSE;
    if (api_ver < 1 || api_ver > 64) return FALSE;
    g_am->api_version = api_ver;
    g_am->uses_openssl_structs = uses_structs;
    return TRUE;
}

/* -36: OpenAmiSSL() -> struct Library * */
ULONG c_open_amissl(void) {
    struct Library *b = am_open_v5();
    return (ULONG)(uintptr_t)b;
}

/* -42: CloseAmiSSL() */
void c_close_amissl(void) {
    if (g_am && g_am->amissl_base) {
        am_CloseLibrary(g_am->amissl_base);
        g_am->amissl_base = NULL;
    }
}

/* -48: OpenAmiSSLCipher(Cipher d0) -> struct Library * */
ULONG c_open_cipher(LONG cipher) {
    (void)cipher;
    return c_open_amissl();
}

/* -54: CloseAmiSSLCipher(CipherBase a0) */
void c_close_cipher(APTR base) {
    (void)base;
}

/* -60: OpenAmiSSLTagList(APIVersion d0, struct TagItem *tagList a0) -> LONG (0 = success) */
LONG c_open_taglist(LONG api_ver, struct TagItem *tags) {
    if (!g_am) return 1;
    if (api_ver < 1 || api_ver > 64) return 2;
    g_am->api_version = api_ver;
    struct Library **out_base = NULL;
    struct Library **out_ext  = NULL;
    LONG do_init = 1;
    const struct TagItem *t = tags;
    int hops = 0;
    while (t && hops++ < 64) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += 1 + t->ti_Data; continue; }
        if (t->ti_Tag == AmiSSL_GetAmiSSLBase) out_base = (struct Library **)(uintptr_t)t->ti_Data;
        else if (t->ti_Tag == AmiSSL_GetAmiSSLExtBase) out_ext = (struct Library **)(uintptr_t)t->ti_Data;
        else if (t->ti_Tag == AmiSSL_InitAmiSSL) do_init = (LONG)t->ti_Data;
        else if (t->ti_Tag == AmiSSL_UsesOpenSSLStructs) g_am->uses_openssl_structs = (LONG)t->ti_Data;
        t++;
    }
    struct Library *ab = am_open_v5();
    if (!ab) return 3;
    struct Library *eb = am_open_ext();
    if (out_base) *out_base = ab;
    if (out_ext)  *out_ext  = eb;
    if (do_init && tags) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)tags;
        __amiga_lvo_call(ab, -36, &r); /* InitAmiSSLA(tagList) */
    }
    return 0; /* AmiSSL v5: 0 = success */
}

struct Library *amisslmaster_init(struct Library *lib, APTR seglist, struct Library *sysbase) {
    (void)seglist;
    g_sysbase = sysbase;
    g_am = (struct AmiSSLMasterBase *)lib;
    g_am->sysbase = sysbase;
    g_am->amissl_base = NULL;
    g_am->amisslext_base = NULL;
    g_am->api_version = 46; /* AMISSL_V362 */
    g_am->uses_openssl_structs = TRUE;
    lib->lib_Version = 5;
    lib->lib_Revision = 27;
    return lib;
}

AMINET_LIB_BASE_STUBS(amisslmaster, amisslmaster_init)
LVO_FN2(_am_init,    c_init_master,  "%d0", "%d1")
LVO_FN0(_am_open,    c_open_amissl)
LVO_FN0(_am_close,   c_close_amissl)
LVO_FN1(_am_opencip, c_open_cipher,  "%d0")
LVO_FN1(_am_clscip,  c_close_cipher, "%a0")
LVO_FN2(_am_opentag, c_open_taglist, "%d0", "%a0")

static const APTR g_amisslmaster_functable[] __attribute__((section(".rodata"))) = {
    (APTR)_amisslmaster_open_entry,
    (APTR)_amisslmaster_close_entry,
    (APTR)_amisslmaster_expunge_entry,
    (APTR)_amisslmaster_extfunc_entry,
    (APTR)_am_init,    /* -30 InitAmiSSLMaster */
    (APTR)_am_open,    /* -36 OpenAmiSSL */
    (APTR)_am_close,   /* -42 CloseAmiSSL */
    (APTR)_am_opencip, /* -48 OpenAmiSSLCipher */
    (APTR)_am_clscip,  /* -54 CloseAmiSSLCipher */
    (APTR)_am_opentag, /* -60 OpenAmiSSLTagList */
    (APTR)0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG_EX(amisslmaster, "amisslmaster.library", "amisslmaster 5.27 (AmI x64 mbedTLS 3.6.2)", 5, sizeof(struct AmiSSLMasterBase))
