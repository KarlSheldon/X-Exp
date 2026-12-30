/* Clean-room libauto.a — Automatic open/close for standard & 3rd-party Amiga libraries.
 * Built for both Amiga Hunk (freestanding) and POSIX-hybrid ELF targets.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __AMIGAOS68K_POSIX__
#include <amigaos68k/amiga_lvo.h>
static void *auto_open(const char *n, unsigned long v) { return amiga_open_library(n, v); }
static void  auto_close(void *b) { if (b) amiga_close_library(b); }
#else
extern void *SysBase;
extern unsigned long __amiga_lvo_call(void *base, long neg_lvo, const unsigned long *regs14);
static void *auto_open(const char *n, unsigned long v) {
    if (!SysBase) return NULL;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[0] = v; r[9] = (unsigned long)(uintptr_t)n;
    return (void *)(uintptr_t)__amiga_lvo_call(SysBase, -552, r);
}
static void auto_close(void *b) {
    if (!SysBase || !b) return;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[9] = (unsigned long)(uintptr_t)b;
    (void)__amiga_lvo_call(SysBase, -414, r);
}
#endif

void *IntuitionBase = NULL;
void *GfxBase = NULL;
void *GadToolsBase = NULL;
void *UtilityBase = NULL;
void *AslBase = NULL;
void *IconBase = NULL;
void *WorkbenchBase = NULL;
void *DiskfontBase = NULL;
void *DataTypesBase = NULL;
void *CxBase = NULL;
void *IFFParseBase = NULL;
void *LocaleBase = NULL;
void *RexxSysBase = NULL;
void *MUIMasterBase = NULL;
void *ClassActBase = NULL;
void *CyberGfxBase = NULL;
void *AHIBase = NULL;
void *ToolbarBase = NULL;
void *RibbonBase = NULL;
void *SocketBase = NULL;
void *ReqToolsBase = NULL;
void *XPKBase = NULL;
void *PowerPackerBase = NULL;
void *OpenURLBase = NULL;
void *IdentifyBase = NULL;
void *GuiGfxBase = NULL;
void *MiamiBase = NULL;
void *GenesisBase = NULL;
void *UserGroupBase = NULL;
void *AmiSSLMasterBase = NULL;

typedef struct auto_entry {
    void **base_ptr;
    const char *lib_name;
    unsigned long ver;
} auto_entry_t;

static const auto_entry_t g_auto_libs[] = {
    { &IntuitionBase,   "intuition.library",    36 },
    { &GfxBase,         "graphics.library",     36 },
    { &GadToolsBase,    "gadtools.library",     36 },
    { &UtilityBase,     "utility.library",      36 },
    { &AslBase,         "asl.library",          36 },
    { &IconBase,        "icon.library",         36 },
    { &WorkbenchBase,   "workbench.library",    36 },
    { &DiskfontBase,    "diskfont.library",     36 },
    { &DataTypesBase,   "datatypes.library",    39 },
    { &CxBase,          "commodities.library",  36 },
    { &IFFParseBase,    "iffparse.library",     36 },
    { &LocaleBase,      "locale.library",       38 },
    { &RexxSysBase,     "rexxsyslib.library",   36 },
    { &MUIMasterBase,   "muimaster.library",    19 },
    { &ClassActBase,    "classact.library",     40 },
    { &CyberGfxBase,    "cybergraphics.library",41 },
    { &AHIBase,         "ahi.device",           4  },
    { &ToolbarBase,     "toolbar.library",      47 },
    { &RibbonBase,      "ribbon.library",       47 },
    { &SocketBase,      "bsdsocket.library",    4  },
    { &ReqToolsBase,    "reqtools.library",     38 },
    { &XPKBase,         "xpkmaster.library",    4  },
    { &PowerPackerBase, "powerpacker.library",  35 },
    { &OpenURLBase,     "openurl.library",      1  },
    { &IdentifyBase,    "identify.library",     13 },
    { &GuiGfxBase,      "guigfx.library",       17 },
    { &MiamiBase,       "miami.library",        1  },
    { &GenesisBase,     "genesis.library",      1  },
    { &UserGroupBase,   "usergroup.library",    1  },
    { &AmiSSLMasterBase,"amisslmaster.library", 5  },
    { NULL, NULL, 0 }
};

void __amiga_auto_open_all(void) {
    for (int i = 0; g_auto_libs[i].base_ptr; i++) {
        if (!*g_auto_libs[i].base_ptr) {
            *g_auto_libs[i].base_ptr = auto_open(g_auto_libs[i].lib_name, g_auto_libs[i].ver);
        }
    }
}

void __amiga_auto_close_all(void) {
    for (int i = 0; g_auto_libs[i].base_ptr; i++) {
        if (*g_auto_libs[i].base_ptr) {
            auto_close(*g_auto_libs[i].base_ptr);
            *g_auto_libs[i].base_ptr = NULL;
        }
    }
}

void *__amiga_auto_ensure(const char *lib_name, unsigned long ver) {
    for (int i = 0; g_auto_libs[i].base_ptr; i++) {
        const char *a = g_auto_libs[i].lib_name, *b = lib_name;
        while (*a && *b && *a == *b) { a++; b++; }
        if (*a == 0 && *b == 0) {
            if (!*g_auto_libs[i].base_ptr)
                *g_auto_libs[i].base_ptr = auto_open(lib_name, ver ? ver : g_auto_libs[i].ver);
            return *g_auto_libs[i].base_ptr;
        }
    }
    return auto_open(lib_name, ver);
}
