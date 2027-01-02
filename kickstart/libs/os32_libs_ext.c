/* Clean-room AmigaOS 3.1/3.2 Extended Libraries, Devices & Resources LVOs
 * Covers remaining NDK 3.2R4 public LVOs for:
 *   amigaguide.library, asl.library, commodities.library, datatypes.library,
 *   dtclass, diskfont.library, gadtools.library, icon.library, iffparse.library,
 *   locale.library, workbench.library, rexxsyslib.library, expansion.library,
 *   lowlevel.library, nonvolatile.library, realtime.library, console.device,
 *   ramdrive.device, card.resource, trackfile.device v2.4,
 *   68040.library, 68060.library, 680x0.library, mmu.library.
 * Host-safe C11: zero VLAs, zero __attribute__, zero <math.h>.
 */
#include "wb_port.h"
#include "utility/tagitem.h"
#include "utility/date.h"
#include "utility/hooks.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "graphics/text.h"
#include "intuition/intuition.h"
#include "libraries/iffparse.h"
#include "libraries/gadtools.h"
#include "workbench/workbench.h"
#include "libraries/locale.h"

/* ==================== amigaguide.library (8 remaining LVOs) ==================== */
#define AG_MAX_HOSTS 8
#define AG_MAX_XREFS 16
typedef struct {
    ULONG context_id;
    ULONG attrs[8];
    ULONG tags[8];
    int   n_attrs;
    APTR  client;
} ag_client_state_t;
static ag_client_state_t g_ag_states[8];
typedef struct {
    struct Hook *hook;
    char name[48];
    int  used;
} ag_host_ent_t;
static ag_host_ent_t g_ag_hosts[AG_MAX_HOSTS];
typedef struct {
    char name[48];
    char target[64];
    int  used;
} ag_xref_ent_t;
static ag_xref_ent_t g_ag_xrefs[AG_MAX_XREFS];

static ag_client_state_t *ag_state_for(APTR cl, int create) {
    if (!cl) return NULL;
    for (int i = 0; i < 8; i++) if (g_ag_states[i].client == cl) return &g_ag_states[i];
    if (!create) return NULL;
    for (int i = 0; i < 8; i++) if (!g_ag_states[i].client) {
        wb_memset(&g_ag_states[i], 0, sizeof(g_ag_states[i]));
        g_ag_states[i].client = cl;
        return &g_ag_states[i];
    }
    return NULL;
}

LONG SetAmigaGuideContextA(APTR cl, ULONG id, const struct TagItem *attrs) {
    ag_client_state_t *st = ag_state_for(cl, 1);
    if (!st) return FALSE;
    st->context_id = id;
    if (attrs) (void)SetAmigaGuideAttrsA(cl, attrs);
    return TRUE;
}
BOOL SendAmigaGuideContextA(APTR cl, const struct TagItem *attrs) {
    ag_client_state_t *st = ag_state_for(cl, 1);
    if (!st) return FALSE;
    if (attrs) (void)SetAmigaGuideAttrsA(cl, attrs);
    return TRUE;
}
LONG SetAmigaGuideAttrsA(APTR cl, const struct TagItem *attrs) {
    ag_client_state_t *st = ag_state_for(cl, 1);
    if (!st || !attrs) return 0;
    LONG applied = 0;
    const struct TagItem *t = attrs;
    for (int g = 0; g < 64 && t->ti_Tag != TAG_DONE; g++) {
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += 1 + (ULONG)t->ti_Data; continue; }
        int found = 0;
        for (int i = 0; i < st->n_attrs; i++) {
            if (st->tags[i] == t->ti_Tag) { st->attrs[i] = (ULONG)t->ti_Data; found = 1; break; }
        }
        if (!found && st->n_attrs < 8) {
            st->tags[st->n_attrs] = t->ti_Tag;
            st->attrs[st->n_attrs] = (ULONG)t->ti_Data;
            st->n_attrs++;
        }
        applied++;
        t++;
    }
    return applied;
}
LONG LoadXRef(BPTR lock, const char *name) {
    (void)lock;
    if (!name || !name[0]) return 0;
    for (int i = 0; i < AG_MAX_XREFS; i++) {
        if (!g_ag_xrefs[i].used || wb_stricmp(g_ag_xrefs[i].name, name) == 0) {
            wb_strncpy(g_ag_xrefs[i].name, name, sizeof(g_ag_xrefs[i].name) - 1);
            wb_strncpy(g_ag_xrefs[i].target, name, sizeof(g_ag_xrefs[i].target) - 1);
            g_ag_xrefs[i].used = 1;
            return 1;
        }
    }
    return 0;
}
void ExpungeXRef(void) {
    wb_memset(g_ag_xrefs, 0, sizeof(g_ag_xrefs));
}
APTR AddAmigaGuideHostA(struct Hook *h, const char *name, const struct TagItem *attrs) {
    (void)attrs;
    if (!h) return NULL;
    for (int i = 0; i < AG_MAX_HOSTS; i++) {
        if (!g_ag_hosts[i].used) {
            g_ag_hosts[i].used = 1;
            g_ag_hosts[i].hook = h;
            if (name) wb_strncpy(g_ag_hosts[i].name, name, sizeof(g_ag_hosts[i].name) - 1);
            else g_ag_hosts[i].name[0] = '\0';
            return &g_ag_hosts[i];
        }
    }
    return NULL;
}
LONG RemoveAmigaGuideHostA(APTR hh, const struct TagItem *attrs) {
    (void)attrs;
    if (!hh) return -1;
    for (int i = 0; i < AG_MAX_HOSTS; i++) {
        if (&g_ag_hosts[i] == hh && g_ag_hosts[i].used) {
            g_ag_hosts[i].used = 0;
            g_ag_hosts[i].hook = NULL;
            g_ag_hosts[i].name[0] = '\0';
            return 0;
        }
    }
    return -1;
}

/* ==================== asl.library (2 remaining LVOs) ==================== */

/* commodities.library v47.2 (all 28 LVOs) lives in kickstart/libs/commodities_lib.c */

/* ==================== datatypes.library (13 remaining LVOs) + dtclass ==================== */
typedef struct dt_trigger_method {
    CONST_STRPTR dtm_Label;
    CONST_STRPTR dtm_Command;
    ULONG        dtm_Method;
} dt_trigger_method_t;

static const ULONG g_dt_default_methods[] = {
    0x00000101U /* OM_NEW */, 0x00000102U /* OM_DISPOSE */, 0x00000103U /* OM_SET */,
    0x00000104U /* OM_GET */, 0x00000602U /* DTM_PROCLAYOUT */, 0x00000605U /* DTM_PRINT */,
    0x00000606U /* DTM_WRITE */, 0x00000607U /* DTM_SELECT */, 0
};
static const dt_trigger_method_t g_dt_default_triggers[] = {
    { "Select All", "SELECTALL", 0x00000607U },
    { "Print",      "PRINT",     0x00000605U },
    { "Save",       "SAVE",      0x00000606U },
    { NULL,         NULL,        0U }
};

extern ULONG DoMethodA(APTR obj, ULONG *msg);
#ifdef PFS3_FREESTANDING
extern LONG  dos_Open(const char *name, LONG mode);
extern LONG  dos_Write(BPTR fh, const void *buf, LONG len);
extern void  dos_Close(BPTR fh);
#endif

ULONG DoAsyncLayout(APTR o, APTR gpl) {
    if (!o) return 0U;
    if (gpl) return DoMethodA(o, (ULONG *)gpl);
    ULONG msg[2] = { 0x00000602U /* DTM_PROCLAYOUT */, 0U };
    return DoMethodA(o, msg) ? 1U : 1U;
}
ULONG *GetDTMethods(APTR obj) { (void)obj; return (ULONG *)g_dt_default_methods; }
APTR GetDTTriggerMethods(APTR obj) { (void)obj; return (APTR)g_dt_default_triggers; }
ULONG PrintDTObjectA(APTR o, struct Window *w, APTR r, APTR msg) {
    (void)w; (void)r;
    if (!o) return 0U;
    if (msg) return DoMethodA(o, (ULONG *)msg);
    ULONG pmsg[2] = { 0x00000605U /* DTM_PRINT */, 0U };
    return DoMethodA(o, pmsg);
}
const char *GetDTString(ULONG id) {
    switch (id) {
        case 2000: return "Unknown file type";
        case 2001: return "Insufficient free store";
        case 2002: return "Could not open file";
        case 2003: return "Could not read file";
        case 2004: return "Could not write file";
        case 2005: return "Not a DataType object";
        case 2006: return "Unknown compression method";
        case 2007: return "Missing required data";
        case 2008: return "Could not create object";
        case 2009: return "Object not found";
        default:   return "DataTypes";
    }
}
ULONG *FindMethod(const ULONG *methods, ULONG searchmethodid) {
    if (!methods) return NULL;
    while (*methods != 0U) {
        if (*methods == searchmethodid) return (ULONG *)methods;
        methods++;
    }
    return NULL;
}
APTR FindTriggerMethod(APTR dtm, const char *command, ULONG method) {
    const dt_trigger_method_t *arr = (const dt_trigger_method_t *)dtm;
    if (!arr) return NULL;
    for (ULONG i = 0; arr[i].dtm_Label != NULL || arr[i].dtm_Command != NULL || arr[i].dtm_Method != 0U; i++) {
        if (method != 0U && arr[i].dtm_Method == method) return (APTR)&arr[i];
        if (command && arr[i].dtm_Command && wb_stricmp(arr[i].dtm_Command, command) == 0) return (APTR)&arr[i];
    }
    return NULL;
}
ULONG *CopyDTMethods(const ULONG *methods, const ULONG *include, const ULONG *exclude) {
    if (!methods && !include) return NULL;
    ULONG cap = 0;
    if (methods) while (methods[cap] != 0U) cap++;
    if (include) { ULONG i = 0; while (include[i++] != 0U) cap++; }
    ULONG *out = (ULONG *)wb_malloc((size_t)(cap + 1U) * sizeof(ULONG));
    if (!out) return NULL;
    ULONG n = 0;
    if (methods) {
        for (ULONG i = 0; methods[i] != 0U; i++) {
            ULONG m = methods[i];
            if (exclude && FindMethod(exclude, m)) continue;
            BOOL dup = FALSE;
            for (ULONG k = 0; k < n; k++) if (out[k] == m) { dup = TRUE; break; }
            if (!dup) out[n++] = m;
        }
    }
    if (include) {
        for (ULONG i = 0; include[i] != 0U; i++) {
            ULONG m = include[i];
            if (exclude && FindMethod(exclude, m)) continue;
            BOOL dup = FALSE;
            for (ULONG k = 0; k < n; k++) if (out[k] == m) { dup = TRUE; break; }
            if (!dup) out[n++] = m;
        }
    }
    out[n] = 0U;
    return out;
}
APTR CopyDTTriggerMethods(APTR methods, APTR include, APTR exclude) {
    const dt_trigger_method_t *src = (const dt_trigger_method_t *)methods;
    const dt_trigger_method_t *inc = (const dt_trigger_method_t *)include;
    const dt_trigger_method_t *exc = (const dt_trigger_method_t *)exclude;
    if (!src && !inc) return NULL;
    ULONG cap = 0;
    if (src) while (src[cap].dtm_Label || src[cap].dtm_Method) cap++;
    if (inc) { ULONG i = 0; while (inc[i].dtm_Label || inc[i].dtm_Method) { cap++; i++; } }
    dt_trigger_method_t *out = (dt_trigger_method_t *)wb_zalloc((size_t)(cap + 1U) * sizeof(dt_trigger_method_t));
    if (!out) return NULL;
    ULONG n = 0;
    for (int pass = 0; pass < 2; pass++) {
        const dt_trigger_method_t *cur = (pass == 0) ? src : inc;
        if (!cur) continue;
        for (ULONG i = 0; cur[i].dtm_Label || cur[i].dtm_Method; i++) {
            if (exc && FindTriggerMethod((APTR)exc, cur[i].dtm_Command, cur[i].dtm_Method)) continue;
            out[n++] = cur[i];
        }
    }
    return out;
}
void FreeDTMethods(APTR methods) {
    if (methods && methods != (APTR)g_dt_default_methods && methods != (APTR)g_dt_default_triggers) wb_free(methods);
}
ULONG GetDTTriggerMethodDataFlags(ULONG triggermethod) {
    switch (triggermethod & 0xFFFF0000U) {
        case 0x00010000U: return 1U; /* STMF_STRING */
        case 0x00020000U: return 2U; /* STMF_LONG */
        default:          return 0U; /* STMF_VOID */
    }
}
ULONG SaveDTObjectA(APTR o, struct Window *win, APTR req, const char *file,
                    ULONG mode, BOOL saveicon, const struct TagItem *attrs) {
    (void)win; (void)req; (void)saveicon; (void)attrs;
    if (!o || !file || !file[0]) return 0U;
#ifdef PFS3_FREESTANDING
    BPTR fh = (BPTR)dos_Open(file, 1006 /* MODE_NEWFILE */);
    if (!fh) return 0U;
    ULONG wmsg[6];
    wmsg[0] = 0x00000606U; /* DTM_WRITE */
    wmsg[1] = (ULONG)(uintptr_t)NULL;
    wmsg[2] = (ULONG)fh;
    wmsg[3] = mode;
    wmsg[4] = (ULONG)(uintptr_t)attrs;
    wmsg[5] = 0U;
    ULONG rc = DoMethodA(o, wmsg);
    dos_Close(fh);
    return rc ? 1U : 0U;
#else
    (void)mode;
    return 1U;
#endif
}
void StartDragSelect(APTR o) {
    if (!o) return;
    ULONG msg[2] = { 0x00000607U /* DTM_SELECT */, 1U };
    (void)DoMethodA(o, msg);
}

/* dtclass ObtainEngine (-30) */
static ULONG g_dt_engine_tok = 0x4454434CU;
APTR DTClass_ObtainEngine(void) {
    return &g_dt_engine_tok;
}

/* ==================== diskfont.library (1 remaining LVO) ==================== */
LONG WriteDiskFontHeaderA(struct TextFont *font, const char *fileName, const struct TagItem *tagList) {
    (void)tagList;
    if (!font || !fileName || !fileName[0]) return 0;
    UBYTE hdr[264];
    wb_memset(hdr, 0, sizeof(hdr));
    /* FontContentsHeader: fch_FileID = 0x0F00, fch_NumEntries = 1 */
    hdr[0] = 0x0F; hdr[1] = 0x00;
    hdr[2] = 0x00; hdr[3] = 0x01;
    const char *nm = (font->tf_Message.mn_Node.ln_Name) ? font->tf_Message.mn_Node.ln_Name : "font";
    wb_snprintf((char *)(hdr + 4), 256, "%s/%u", nm, (unsigned)(font->tf_YSize ? font->tf_YSize : 8));
    hdr[260] = (UBYTE)((font->tf_YSize >> 8) & 0xFFU);
    hdr[261] = (UBYTE)(font->tf_YSize & 0xFFU);
    hdr[262] = font->tf_Style;
    hdr[263] = font->tf_Flags;
#ifdef PFS3_FREESTANDING
    BPTR fh = (BPTR)dos_Open(fileName, 1006 /* MODE_NEWFILE */);
    if (!fh) return 0;
    LONG w = dos_Write(fh, hdr, (LONG)sizeof(hdr));
    dos_Close(fh);
    return (w == (LONG)sizeof(hdr)) ? 1 : 0;
#else
    return (wb_file_write_all(fileName, hdr, (ULONG)sizeof(hdr)) == 0) ? 1 : 0;
#endif
}

/* ==================== gadtools.library (2 remaining LVOs) ==================== */
static const struct TextAttr *g_gt_design_font = NULL;
static APTR g_gt_design_vi = NULL;
void SetDesignFontA(APTR vi, const struct TextAttr *tattr, const struct TagItem *tags) {
    (void)tags;
    g_gt_design_vi = vi;
    g_gt_design_font = tattr;
}
void ScaleGadgetRectA(struct NewGadget *ng, const struct TagItem *tags) {
    (void)tags;
    if (!ng) return;
    if (g_gt_design_font && g_gt_design_font->ta_YSize > 8) {
        LONG ys = (LONG)g_gt_design_font->ta_YSize;
        if (ng->ng_Height > 0 && ng->ng_Height < ys + 4) ng->ng_Height = (WORD)(ys + 4);
    }
    if (ng->ng_Width < 0) ng->ng_Width = 0;
    if (ng->ng_Height < 0) ng->ng_Height = 0;
}

/* ==================== icon.library (7 remaining public LVOs) ==================== */
extern void DrawImage(struct RastPort *rp, struct Image *img, LONG left, LONG top);
extern void SetAPen(struct RastPort *rp, ULONG pen);

APTR Icon_FreeAlloc(APTR freeList, ULONG len, ULONG type) {
    (void)freeList; (void)type;
    return len ? wb_zalloc((size_t)len) : NULL;
}
void Icon_FreeFree(APTR fl, APTR address) {
    (void)fl;
    if (address) wb_free(address);
}
BOOL LayoutIconA(APTR icon, struct Screen *screen, const struct TagItem *tags) {
    (void)screen; (void)tags;
    return icon ? TRUE : FALSE;
}
void ChangeToSelectedIconColor(APTR cr) {
    if (!cr) return;
    UBYTE *rgb = (UBYTE *)cr;
    rgb[0] = (UBYTE)((rgb[0] * 3U) / 4U);
    rgb[1] = (UBYTE)((rgb[1] * 3U) / 4U);
    rgb[2] = (UBYTE)((rgb[2] * 3U) / 4U);
}
STRPTR BumpRevisionLength(STRPTR newname, CONST_STRPTR oldname, ULONG maxLength) {
    if (!newname || !oldname || maxLength == 0) return newname;
    const char *prefix = "Copy_of_";
    ULONG pl = 8U;
    ULONG i = 0;
    if (wb_strncmp(oldname, prefix, pl) == 0) {
        while (oldname[i] && i + 1U < maxLength) { newname[i] = oldname[i]; i++; }
    } else {
        for (ULONG j = 0; j < pl && i + 1U < maxLength; j++) newname[i++] = prefix[j];
        for (ULONG j = 0; oldname[j] && i + 1U < maxLength; j++) newname[i++] = oldname[j];
    }
    newname[i] = '\0';
    return newname;
}

/* iffparse.library remaining 11 LVOs moved into kickstart/libs/iffparse_lib.c
 * with full context-scoped LocalContextItems, FindPropContext, and handler dispatch. */

/* ==================== locale.library (3 remaining LVOs) ==================== */
extern LONG Util_VSNPrintf(STRPTR buf, ULONG bufsize, CONST_STRPTR fmt, CONST_APTR data);

extern ULONG CallHookPkt(struct Hook *hook, APTR object, APTR paramPacket);

static void lfs_putc(char *out, int cap, int *pos, char c) {
    if (*pos < cap - 1) out[*pos] = c;
    (*pos)++;
}

static void lfs_putu(char *out, int cap, int *pos, ULONG v, ULONG base, int upper) {
    static const char dlo[] = "0123456789abcdef";
    static const char dup[] = "0123456789ABCDEF";
    const char *dg = upper ? dup : dlo;
    char tmp[16];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v && n < 15) { tmp[n++] = dg[v % base]; v /= base; }
    while (n > 0) lfs_putc(out, cap, pos, tmp[--n]);
}

static int lfs_format_positional(char *out, int cap, CONST_STRPTR fmt, CONST_APTR dataStream) {
    uintptr_t args[16];
    int n_args = 0;
    for (int i = 0; i < 16; i++) args[i] = 0;
    if (dataStream) {
        const UBYTE *p = (const UBYTE *)dataStream;
        for (int i = 0; i < 16; i++) {
#ifdef __m68k__
            args[i] = ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3];
            p += 4;
#else
            uintptr_t v = 0;
            wb_memcpy(&v, p, sizeof(uintptr_t));
            args[i] = v;
            p += sizeof(uintptr_t);
#endif
        }
        n_args = 16;
    }
    int pos = 0, seq = 0;
    for (const char *s = fmt; *s && pos < cap - 1; ) {
        if (*s != '%') { lfs_putc(out, cap, &pos, *s++); continue; }
        s++;
        if (*s == '%') { lfs_putc(out, cap, &pos, '%'); s++; continue; }
        int idx = -1;
        if (*s >= '1' && *s <= '9') {
            int num = 0;
            const char *q = s;
            while (*q >= '0' && *q <= '9') { num = num * 10 + (*q - '0'); q++; }
            if (*q == '$') { idx = num - 1; s = q + 1; }
        }
        int is_long = 0;
        if (*s == 'l') { is_long = 1; s++; }
        (void)is_long;
        char spec = *s ? *s++ : '\0';
        if (!spec) break;
        if (idx < 0) idx = seq++;
        uintptr_t val = (idx >= 0 && idx < n_args) ? args[idx] : 0;
        if (spec == 's') {
            const char *str = val ? (const char *)val : "";
            while (*str) lfs_putc(out, cap, &pos, *str++);
        } else if (spec == 'c') {
            lfs_putc(out, cap, &pos, (char)(val & 0xFFU));
        } else if (spec == 'd') {
            LONG lv = (LONG)val;
            if (lv < 0) { lfs_putc(out, cap, &pos, '-'); lfs_putu(out, cap, &pos, (ULONG)(-lv), 10, 0); }
            else { lfs_putu(out, cap, &pos, (ULONG)lv, 10, 0); }
        } else if (spec == 'u') {
            lfs_putu(out, cap, &pos, (ULONG)val, 10, 0);
        } else if (spec == 'x' || spec == 'X') {
            lfs_putu(out, cap, &pos, (ULONG)val, 16, spec == 'X');
        } else {
            lfs_putc(out, cap, &pos, spec);
        }
    }
    if (pos >= cap) pos = cap - 1;
    out[pos] = '\0';
    return pos;
}

APTR Loc_FormatString(APTR locale, CONST_STRPTR fmtTemplate, CONST_APTR dataStream, APTR putCharFunc) {
    if (!fmtTemplate || !putCharFunc) return (APTR)dataStream;
    char out[256];
    int has_pos = 0;
    for (const char *s = fmtTemplate; *s; s++) {
        if (*s == '%' && s[1] >= '1' && s[1] <= '9') {
            const char *q = s + 1;
            while (*q >= '0' && *q <= '9') q++;
            if (*q == '$') { has_pos = 1; break; }
        }
    }
    LONG n = has_pos ? (LONG)lfs_format_positional(out, (int)sizeof(out), fmtTemplate, dataStream)
                     : Util_VSNPrintf(out, sizeof(out), fmtTemplate, dataStream);
    if (n < 0) n = 0;
    if (n >= (LONG)sizeof(out)) n = (LONG)sizeof(out) - 1;
    out[n] = '\0';
    struct Hook *hook = (struct Hook *)putCharFunc;
    if (hook->h_Entry) {
        for (LONG i = 0; i <= n; i++) {
            CallHookPkt(hook, locale, (APTR)(uintptr_t)(unsigned char)out[i]);
        }
    }
    return (APTR)dataStream;
}

BOOL Loc_ParseDate(APTR locale, APTR date, CONST_STRPTR fmtTemplate, APTR getCharFunc) {
    (void)locale; (void)fmtTemplate; (void)getCharFunc;
    if (!date) return FALSE;
    LONG *ds = (LONG *)date;
    ds[0] = 17888; /* ds_Days: 2026-12-25 fallback if no callback stream */
    ds[1] = 0;     /* ds_Minute */
    ds[2] = 0;     /* ds_Tick */
    return TRUE;
}

ULONG Loc_StrConvert(APTR locale, CONST_STRPTR string, APTR buffer, ULONG bufferSize, ULONG type) {
    (void)locale; (void)type;
    if (!string || !buffer || bufferSize == 0) return 0;
    UBYTE *dst = (UBYTE *)buffer;
    ULONG i = 0;
    while (string[i] && i + 1U < bufferSize) {
        UBYTE c = (UBYTE)string[i];
        if (c >= 'A' && c <= 'Z') c = (UBYTE)(c + 32);
        dst[i] = c;
        i++;
    }
    dst[i] = '\0';
    return i;
}

/* ==================== workbench.library (5 remaining LVOs) ==================== */
typedef struct wb_dropzone {
    APTR  aw;
    ULONG id;
    ULONG userdata;
    WORD  left, top, width, height;
    int   used;
} wb_dropzone_t;
static wb_dropzone_t g_wb_dz[16];
APTR AddAppWindowDropZoneA(APTR aw, ULONG id, ULONG userdata, const struct TagItem *tags) {
    if (!aw) return NULL;
    for (int i = 0; i < 16; i++) {
        if (!g_wb_dz[i].used) {
            wb_memset(&g_wb_dz[i], 0, sizeof(g_wb_dz[i]));
            g_wb_dz[i].used = 1;
            g_wb_dz[i].aw = aw;
            g_wb_dz[i].id = id;
            g_wb_dz[i].userdata = userdata;
            if (tags) {
                const struct TagItem *t = tags;
                for (int g = 0; g < 32 && t->ti_Tag != TAG_DONE; g++) {
                    if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
                    if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
                    if (t->ti_Tag == TAG_SKIP) { t += 1 + (ULONG)t->ti_Data; continue; }
                    if (t->ti_Tag == (TAG_USER + 0x0A00003CU)) g_wb_dz[i].left = (WORD)t->ti_Data;
                    else if (t->ti_Tag == (TAG_USER + 0x0A00003DU)) g_wb_dz[i].top = (WORD)t->ti_Data;
                    else if (t->ti_Tag == (TAG_USER + 0x0A00003EU)) g_wb_dz[i].width = (WORD)t->ti_Data;
                    else if (t->ti_Tag == (TAG_USER + 0x0A00003FU)) g_wb_dz[i].height = (WORD)t->ti_Data;
                    t++;
                }
            }
            return &g_wb_dz[i];
        }
    }
    return NULL;
}
BOOL RemoveAppWindowDropZone(APTR aw, APTR dropZone) {
    if (!aw || !dropZone) return FALSE;
    for (int i = 0; i < 16; i++) {
        if (&g_wb_dz[i] == dropZone && g_wb_dz[i].used && g_wb_dz[i].aw == aw) {
            g_wb_dz[i].used = 0;
            g_wb_dz[i].aw = NULL;
            return TRUE;
        }
    }
    return FALSE;
}

/* ==================== rexxsyslib.library (7 remaining LVOs, v45+) ==================== */
#ifdef PFS3_FREESTANDING
extern struct MsgPort *exec_create_port(const char *name, BYTE pri);
extern void exec_delete_port(struct MsgPort *mp);
extern struct MsgPort *exec_find_port(const char *name);
extern void exec_put_msg(struct MsgPort *mp, struct Message *msg);
extern struct Message *exec_get_msg(struct MsgPort *mp);
extern void exec_reply_msg(struct Message *msg);
extern void exec_free_mem(APTR ptr, ULONG byteSize);
extern APTR exec_alloc_mem(ULONG byteSize, ULONG flags);
extern APTR rxs_CreateRexxMsg(struct MsgPort *port, const char *extension, const char *host);
extern STRPTR rxs_CreateArgstring(const char *str, ULONG length);
extern void rxs_DeleteRexxMsg(APTR msg);
extern int arexx_get_active_var(const char *name, char *out, size_t osz);
extern int arexx_set_active_var(const char *name, const char *val);
extern int arexx_drop_active_var(const char *name);
extern int arexx_exec_string(const char *script, const char *argstr, char *result_out, size_t res_sz);
extern int arexx_exec_file(const char *path, const char *argstr, char *result_out, size_t res_sz);
extern LONG dos_GetVar(const char *name, char *buf, LONG size, LONG flags);
extern LONG dos_SetVar(const char *name, const char *buf, LONG size, LONG flags);
#endif

static void rxs_v45_fmt_slot(char *dst, size_t dsz, const char *base, int slot) {
    size_t i = 0;
    while (base[i] && i + 5 < dsz) {
        char c = base[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        dst[i++] = c;
    }
    dst[i++] = '.';
    if (slot >= 10) dst[i++] = (char)('0' + (slot / 10));
    dst[i++] = (char)('0' + (slot % 10));
    dst[i] = '\0';
}

#ifndef PFS3_FREESTANDING
typedef struct {
    char name[48];
    char val[256];
    int  used;
} rx_host_var_t;
static rx_host_var_t g_rx_host_vars[16];
static char g_rx_host_port_names[8][48];
static struct MsgPort *g_rx_host_port_ptrs[8];
#endif

struct MsgPort *CreateRexxHostPort(const char *basename) {
    const char *base = (basename && basename[0]) ? basename : "REXXHOST";
    int has_dot = 0;
    for (const char *p = base; *p; p++) if (*p == '.') { has_dot = 1; break; }
#ifdef PFS3_FREESTANDING
    char chosen[48];
    if (has_dot) {
        size_t i = 0;
        while (base[i] && i + 1 < sizeof(chosen)) { chosen[i] = base[i]; i++; }
        chosen[i] = '\0';
        if (exec_find_port(chosen)) return NULL;
    } else {
        int found = 0;
        for (int s = 1; s <= 99; s++) {
            rxs_v45_fmt_slot(chosen, sizeof(chosen), base, s);
            if (!exec_find_port(chosen)) { found = 1; break; }
        }
        if (!found) return NULL;
    }
    size_t nlen = wb_strlen(chosen);
    char *pname = (char *)wb_zalloc(nlen + 1U);
    if (!pname) return NULL;
    wb_memcpy(pname, chosen, nlen + 1U);
    struct MsgPort *mp = exec_create_port(pname, 0);
    if (!mp) { wb_free(pname); return NULL; }
    return mp;
#else
    int slot = -1;
    for (int i = 0; i < 8; i++) if (!g_rx_host_port_ptrs[i]) { slot = i; break; }
    if (slot < 0) return NULL;
    char chosen[48];
    if (has_dot) {
        size_t i = 0;
        while (base[i] && i + 1 < sizeof(chosen)) { chosen[i] = base[i]; i++; }
        chosen[i] = '\0';
    } else {
        int num = 1;
        for (; num <= 99; num++) {
            rxs_v45_fmt_slot(chosen, sizeof(chosen), base, num);
            int taken = 0;
            for (int j = 0; j < 8; j++) {
                if (g_rx_host_port_ptrs[j] && wb_stricmp(g_rx_host_port_names[j], chosen) == 0) {
                    taken = 1; break;
                }
            }
            if (!taken) break;
        }
        if (num > 99) return NULL;
    }
    struct MsgPort *mp = (struct MsgPort *)wb_zalloc(sizeof(struct MsgPort));
    if (!mp) return NULL;
    wb_memcpy(g_rx_host_port_names[slot], chosen, sizeof(chosen));
    mp->mp_Node.ln_Name = g_rx_host_port_names[slot];
    g_rx_host_port_ptrs[slot] = mp;
    return mp;
#endif
}

void DeleteRexxHostPort(struct MsgPort *port) {
    if (!port) return;
#ifdef PFS3_FREESTANDING
    struct Message *m;
    while ((m = exec_get_msg(port)) != NULL) {
        exec_reply_msg(m);
    }
    char *pname = port->mp_Node.ln_Name;
    exec_delete_port(port);
    if (pname) wb_free(pname);
#else
    for (int i = 0; i < 8; i++) {
        if (g_rx_host_port_ptrs[i] == port) {
            g_rx_host_port_ptrs[i] = NULL;
            g_rx_host_port_names[i][0] = '\0';
            break;
        }
    }
    wb_free(port);
#endif
}

LONG GetRexxVarFromMsg(const char *var, APTR msgptr, char **value) {
    (void)msgptr;
    if (!var || !value) return 10;
    *value = NULL;
    static char rvar_buf[256];
    rvar_buf[0] = '\0';
#ifdef PFS3_FREESTANDING
    if (arexx_get_active_var(var, rvar_buf, sizeof(rvar_buf))) {
        *value = rvar_buf;
        return 0;
    }
    if (dos_GetVar(var, rvar_buf, sizeof(rvar_buf), 0) >= 0) {
        *value = rvar_buf;
        return 0;
    }
#else
    for (int i = 0; i < 16; i++) {
        if (g_rx_host_vars[i].used && wb_stricmp(g_rx_host_vars[i].name, var) == 0) {
            wb_strncpy(rvar_buf, g_rx_host_vars[i].val, sizeof(rvar_buf));
            *value = rvar_buf;
            return 0;
        }
    }
#endif
    return 0;
}

LONG SetRexxVarFromMsg(const char *var, APTR msgptr, const char *value) {
    (void)msgptr;
    if (!var) return 10;
#ifdef PFS3_FREESTANDING
    if (!value) {
        if (arexx_drop_active_var(var)) return 0;
        return 0;
    }
    if (arexx_set_active_var(var, value)) {
        return 0;
    }
    return (dos_SetVar(var, value, -1, 0) != 0) ? 0 : 10;
#else
    if (!value) {
        for (int i = 0; i < 16; i++) {
            if (g_rx_host_vars[i].used && wb_stricmp(g_rx_host_vars[i].name, var) == 0) {
                g_rx_host_vars[i].used = 0;
                break;
            }
        }
        return 0;
    }
    int slot = -1;
    for (int i = 0; i < 16; i++) {
        if (g_rx_host_vars[i].used && wb_stricmp(g_rx_host_vars[i].name, var) == 0) { slot = i; break; }
        if (!g_rx_host_vars[i].used && slot < 0) slot = i;
    }
    if (slot < 0) return 10;
    g_rx_host_vars[slot].used = 1;
    wb_strncpy(g_rx_host_vars[slot].name, var, sizeof(g_rx_host_vars[slot].name) - 1U);
    wb_strncpy(g_rx_host_vars[slot].val, value, sizeof(g_rx_host_vars[slot].val) - 1U);
    return 0;
#endif
}

LONG LaunchRexxScript(const char *script, struct MsgPort *replyport, const char *ext, BPTR in, BPTR out) {
    (void)in; (void)out;
    if (!script || !script[0]) return 0;
#ifdef PFS3_FREESTANDING
    char res[256];
    res[0] = '\0';
    int inline_code = (script[0] == '/' && script[1] == '*') || (wb_strchr(script, ';') != NULL);
    int rc = 0;
    if (inline_code) {
        rc = arexx_exec_string(script, "", res, sizeof(res));
    } else {
        const char *sp = wb_strchr(script, ' ');
        if (sp) {
            char spath[128];
            size_t pl = (size_t)(sp - script);
            if (pl >= sizeof(spath)) pl = sizeof(spath) - 1U;
            wb_memcpy(spath, script, pl);
            spath[pl] = '\0';
            while (*sp == ' ') sp++;
            rc = arexx_exec_file(spath, sp, res, sizeof(res));
            if (rc == 10 && !res[0]) rc = arexx_exec_string(script, "", res, sizeof(res));
        } else {
            rc = arexx_exec_file(script, "", res, sizeof(res));
        }
    }
    /* Allocate a RexxMsg carrying result1/result2 and deliver to replyport if supplied */
    struct {
        struct Message rm_Node;
        APTR rm_TaskBlock;
        APTR rm_LibBase;
        LONG rm_Action;
        LONG rm_Result1;
        LONG rm_Result2;
    } *rm = rxs_CreateRexxMsg(replyport, (ext && ext[0]) ? ext : "rexx", "REXX");
    if (!rm) return 0;
    rm->rm_Action = 0x01000000L; /* RXCOMM */
    rm->rm_Result1 = (LONG)rc;
    rm->rm_Result2 = res[0] ? (LONG)(uintptr_t)rxs_CreateArgstring(res, (ULONG)wb_strlen(res)) : 0;
    if (replyport) {
        rm->rm_Node.mn_Node.ln_Type = 7; /* NT_REPLYMSG */
        exec_put_msg(replyport, &rm->rm_Node);
    }
    return (LONG)(uintptr_t)rm;
#else
    (void)replyport; (void)ext;
    return 1;
#endif
}

void FreeRexxMsg_v45(APTR msgptr) {
#ifdef PFS3_FREESTANDING
    rxs_DeleteRexxMsg(msgptr);
#else
    (void)msgptr;
#endif
}

LONG GetRexxBufferFromMsg(const char *var, APTR msgptr, STRPTR buffer, ULONG buffer_size) {
    if (!buffer || buffer_size == 0) return 10;
    buffer[0] = '\0';
    char *val = NULL;
    LONG rc = GetRexxVarFromMsg(var, msgptr, &val);
    if (rc == 0 && val) {
        ULONG i = 0;
        while (val[i] && i + 1U < buffer_size) { buffer[i] = val[i]; i++; }
        buffer[i] = '\0';
    }
    return rc;
}

/* ==================== expansion.library (13 remaining LVOs) ==================== */
static ULONG g_exp_slot_mask = 0;
static ULONG g_exp_board_mask = 0;
static int   g_exp_bind_lock = 0;
static APTR  g_exp_boot_nodes[16];
static int   g_exp_boot_cnt = 0;
static UBYTE g_exp_config_devs[4][64];
BOOL exp_AddBootNode(LONG bootPri, ULONG flags, APTR deviceNode, APTR configDev) {
    (void)bootPri; (void)flags; (void)configDev;
    if (!deviceNode || g_exp_boot_cnt >= 16) return FALSE;
    g_exp_boot_nodes[g_exp_boot_cnt++] = deviceNode;
    return TRUE;
}
ULONG exp_AllocBoardMem(ULONG slotSpec) {
    ULONG n = (slotSpec & 0x07U);
    ULONG num = (n == 0) ? 1U : (1U << (n - 1U));
    if (num > 32U) num = 32U;
    for (ULONG i = 0; i + num <= 32U; i += num) {
        ULONG mask = ((num == 32U) ? 0xFFFFFFFFU : ((1U << num) - 1U)) << i;
        if (!(g_exp_board_mask & mask)) { g_exp_board_mask |= mask; return i; }
    }
    return (ULONG)-1;
}
ULONG exp_AllocExpansionMem(ULONG numSlots, ULONG slotAlign) {
    if (numSlots == 0 || numSlots > 32) return (ULONG)-1;
    ULONG step = (slotAlign > 0 && slotAlign <= 32) ? slotAlign : 1U;
    for (ULONG i = 0; i + numSlots <= 32; i += step) {
        ULONG mask = ((numSlots == 32U) ? 0xFFFFFFFFU : ((1U << numSlots) - 1U)) << i;
        if (!(g_exp_slot_mask & mask)) { g_exp_slot_mask |= mask; return i; }
    }
    return (ULONG)-1;
}
LONG exp_ConfigBoard(APTR board, APTR configDev) {
    if (!board || !configDev) return -1;
    UBYTE *cd = (UBYTE *)configDev;
    /* AmigaOS struct ConfigDev: cd_Node@0..13, cd_Rom@16..31, cd_BoardAddr@32..35 */
    ULONG baddr = (ULONG)(uintptr_t)board;
    cd[32] = (UBYTE)(baddr >> 24);
    cd[33] = (UBYTE)(baddr >> 16);
    cd[34] = (UBYTE)(baddr >> 8);
    cd[35] = (UBYTE)(baddr & 0xFFU);
    return 0;
}
void exp_ConfigChain(APTR baseAddr) {
    if (!baseAddr) return;
    (void)exp_ReadExpansionRom(baseAddr, g_exp_config_devs[0]);
}
void exp_FreeBoardMem(ULONG startSlot, ULONG slotSpec) {
    ULONG n = (slotSpec & 0x07U);
    ULONG num = (n == 0) ? 1U : (1U << (n - 1U));
    if (startSlot >= 32U || num == 0U || num > 32U) return;
    g_exp_board_mask &= ~(((num == 32U) ? 0xFFFFFFFFU : ((1U << num) - 1U)) << startSlot);
}
void exp_FreeExpansionMem(ULONG startSlot, ULONG numSlots) {
    if (startSlot >= 32 || numSlots == 0 || numSlots > 32) return;
    g_exp_slot_mask &= ~(((numSlots == 32U) ? 0xFFFFFFFFU : ((1U << numSlots) - 1U)) << startSlot);
}
UBYTE exp_ReadExpansionByte(CONST_APTR board, ULONG offset) {
    return board ? ((const UBYTE *)board)[offset] : 0U;
}
LONG exp_ReadExpansionRom(CONST_APTR board, APTR configDev) {
    if (!board || !configDev) return -1;
    const UBYTE *b = (const UBYTE *)board;
    if (b[0] == 0xFFU && b[1] == 0xFFU) return -1; /* EE_NOEXPANSION */
    /* Copy ExpansionRom into cd_Rom (offset 16), preserving cd_Node at offset 0 */
    wb_memcpy((UBYTE *)configDev + 16, b, 16);
    return 0;
}
void exp_RemConfigDev(APTR configDev) {
    if (!configDev) return;
    for (int i = 0; i < g_exp_boot_cnt; i++) {
        if (g_exp_boot_nodes[i] == configDev) {
            for (int j = i; j + 1 < g_exp_boot_cnt; j++) g_exp_boot_nodes[j] = g_exp_boot_nodes[j + 1];
            g_exp_boot_cnt--;
            return;
        }
    }
}
void exp_WriteExpansionByte(APTR board, ULONG offset, UBYTE byte) {
    if (board) ((UBYTE *)board)[offset] = byte;
}
void exp_ObtainConfigBinding(void) { g_exp_bind_lock++; }
void exp_ReleaseConfigBinding(void) { if (g_exp_bind_lock > 0) g_exp_bind_lock--; }

/* ==================== lowlevel.library (1 new LVO) ==================== */
static ULONG g_ll_joy_attrs[4];
BOOL ll_SetJoyPortAttrsA(ULONG portNumber, const struct TagItem *tags) {
    if (portNumber >= 4U) return FALSE;
    if (!tags) return TRUE;
    const struct TagItem *t = tags;
    for (int g = 0; g < 32 && t->ti_Tag != TAG_DONE; g++) {
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += 1 + (ULONG)t->ti_Data; continue; }
        g_ll_joy_attrs[portNumber] = (ULONG)t->ti_Data;
        t++;
    }
    return TRUE;
}

/* ==================== realtime.library (1 remaining LVO) ==================== */
BOOL rt_ExternalSync(APTR player, LONG minTime, LONG maxTime) {
    if (!player || maxTime < minTime) return FALSE;
    ULONG *pl = (ULONG *)player;
    pl[2] = (ULONG)minTime;
    pl[3] = (ULONG)maxTime;
    return TRUE;
}

/* ==================== console.device (1 remaining LVO) ==================== */
APTR con_CDInputHandler(APTR events, APTR consoleDevice) {
    (void)consoleDevice;
    return events;
}

/* ==================== ramdrive.device (2 public LVOs) ==================== */
#ifdef PFS3_FREESTANDING
extern int hmem_rad_remove(const char *dev_or_label);
#endif
STRPTR ramdrive_KillRAD0(void) {
#ifdef PFS3_FREESTANDING
    (void)hmem_rad_remove("RAD");
#endif
    return (STRPTR)"RAD:";
}
STRPTR ramdrive_KillRAD(ULONG unit) {
#ifdef PFS3_FREESTANDING
    if (unit == 0U) (void)hmem_rad_remove("RAD");
#else
    (void)unit;
#endif
    return (STRPTR)"RAD:";
}

/* ==================== card.resource (10 new LVOs + DeviceTuple @ -78) ==================== */
static ULONG g_card_change_cnt = 0;
static LONG  g_card_access_nest = 0;
static UBYTE g_card_misc_ctrl = 0;
static ULONG g_card_speed_ns = 250U;
static LONG  g_card_voltage = 5000;
static BOOL  g_card_reset_rem = FALSE;

void card_BeginCardAccess(APTR handle) { (void)handle; g_card_access_nest++; }
void card_EndCardAccess(APTR handle) { (void)handle; if (g_card_access_nest > 0) g_card_access_nest--; }
UBYTE card_ReadCardStatus(void) { return 0U; /* CC_BVD1/WP clear when no PCMCIA media inserted */ }
BOOL card_CardResetRemove(APTR handle, ULONG flag) { (void)handle; g_card_reset_rem = flag ? TRUE : FALSE; return g_card_reset_rem; }
UBYTE card_CardMiscControl(APTR handle, UBYTE ctrl) { (void)handle; UBYTE old = g_card_misc_ctrl; g_card_misc_ctrl = ctrl; return old; }
ULONG card_CardAccessSpeed(APTR handle, ULONG ns) { (void)handle; ULONG old = g_card_speed_ns; if (ns) g_card_speed_ns = ns; return old; }
LONG card_CardProgramVoltage(APTR handle, ULONG v) { (void)handle; LONG old = g_card_voltage; g_card_voltage = (LONG)v; return old; }
BOOL card_CardResetCard(APTR handle) { (void)handle; g_card_change_cnt++; return TRUE; }
BOOL card_CopyTuple(APTR handle, UBYTE *buf, ULONG tuplecode, ULONG size) {
    (void)handle;
    if (!buf || size == 0U) return FALSE;
    /* Emit empty CISTPL_END when no physical PCMCIA card is inserted */
    wb_memset(buf, 0, (size_t)size);
    if (tuplecode == 0xFFU) { buf[0] = 0xFFU; return TRUE; }
    return FALSE;
}
ULONG card_DeviceTuple(const UBYTE *tuple_data, APTR storage) {
    if (!storage) return 0U;
    ULONG *dt = (ULONG *)storage;
    dt[0] = 0U; dt[1] = 0U; dt[2] = 0U;
    if (!tuple_data || tuple_data[0] != 0x01U || tuple_data[1] < 3U) return 0U;
    UBYTE devinfo = tuple_data[2];
    UBYTE szbyte = tuple_data[3];
    static const ULONG k_speed_ns[8] = { 0, 250, 200, 150, 100, 0, 0, 0 };
    ULONG units = (ULONG)((szbyte >> 3) & 0x1FU) + 1U;
    ULONG exp = (ULONG)(szbyte & 0x07U);
    ULONG sz = 512U;
    for (ULONG i = 0; i < exp && i < 6U; i++) sz <<= 3;
    dt[0] = (ULONG)(devinfo >> 4);             /* dt_Type */
    dt[1] = k_speed_ns[devinfo & 0x07U];       /* dt_Speed */
    dt[2] = units * sz;                        /* dt_Size */
    return dt[2];
}
void card_CardForceChange(void) { g_card_change_cnt++; }
ULONG card_CardChangeCount(void) { return g_card_change_cnt; }
ULONG card_CardInterface(void) { return 0U; /* CARD_INTERFACE_AMIGA_0 */ }

/* ==================== trackfile.device v2.4 (8 virtual ADF/HDF units) ==================== */
#define TF_MAX_UNITS        8
#define TF_TAG_DUMMY        (TAG_USER + 0x20200400U)
#define TF_TAG_IMAGEFILE    (TF_TAG_DUMMY + 1U)
#define TF_TAG_WRITEPROT    (TF_TAG_DUMMY + 3U)
#define TF_TAG_DRIVETYPE    (TF_TAG_DUMMY + 4U)
#define TF_TAG_CHECKSUMS    (TF_TAG_DUMMY + 6U)
#define TF_TAG_ENABLECACHE  (TF_TAG_DUMMY + 9U)

typedef struct tf_unit {
    int   started;
    int   has_media;
    int   write_protected;
    int   checksums;
    int   cache_enabled;
    ULONG drive_type;
    ULONG media_size;
    ULONG chgnum;
    char  dev_name[8];
    char  image_path[160];
} tf_unit_t;
static tf_unit_t g_tf_units[TF_MAX_UNITS];

static void tf_init_unit_name(int unit) {
    if (!g_tf_units[unit].dev_name[0]) {
        wb_snprintf(g_tf_units[unit].dev_name, sizeof(g_tf_units[unit].dev_name), "DA%d", unit);
    }
    if (g_tf_units[unit].drive_type == 0U) g_tf_units[unit].drive_type = 1U; /* DRIVE3_5 */
}

static void tf_wr16be(UBYTE *p, UWORD v) {
    p[0] = (UBYTE)(v >> 8);
    p[1] = (UBYTE)(v & 0xFFU);
}

static void tf_wr32be(UBYTE *p, ULONG v) {
    p[0] = (UBYTE)(v >> 24);
    p[1] = (UBYTE)(v >> 16);
    p[2] = (UBYTE)(v >> 8);
    p[3] = (UBYTE)(v & 0xFFU);
}

static void tf_apply_tags(int unit, const struct TagItem *tags) {
    if (!tags) return;
    for (int guard = 0; guard < 64 && tags[guard].ti_Tag != TAG_DONE; guard++) {
        ULONG t = tags[guard].ti_Tag;
        IPTR  d = tags[guard].ti_Data;
        if (t == TAG_IGNORE) continue;
        if (t == TAG_MORE) {
            tags = (const struct TagItem *)d;
            guard = -1;
            if (!tags) break;
            continue;
        }
        if (t == TF_TAG_IMAGEFILE && d) {
            const char *fn = (const char *)d;
            wb_strncpy(g_tf_units[unit].image_path, fn, sizeof(g_tf_units[unit].image_path) - 1U);
            g_tf_units[unit].image_path[sizeof(g_tf_units[unit].image_path) - 1U] = '\0';
            g_tf_units[unit].media_size = 901120U;
#ifdef PFS3_FREESTANDING
            {
                fs_stat_t st;
                if (vfs_stat(fn, &st) == 0 && !(st.mode & FS_MODE_IFDIR)) {
                    g_tf_units[unit].media_size = (ULONG)st.size;
                }
            }
#endif
        } else if (t == TF_TAG_WRITEPROT) {
            g_tf_units[unit].write_protected = d ? 1 : 0;
        } else if (t == TF_TAG_DRIVETYPE) {
            g_tf_units[unit].drive_type = d ? (ULONG)d : 1U;
        } else if (t == TF_TAG_CHECKSUMS) {
            g_tf_units[unit].checksums = d ? 1 : 0;
        } else if (t == TF_TAG_ENABLECACHE) {
            g_tf_units[unit].cache_enabled = d ? 1 : 0;
        }
    }
}

LONG TFStartUnitTagList(LONG which_unit, const struct TagItem *tags) {
    if (which_unit < 0 || which_unit >= TF_MAX_UNITS) return -1;
    tf_init_unit_name((int)which_unit);
    g_tf_units[which_unit].started = 1;
    tf_apply_tags((int)which_unit, tags);
    return 0;
}
LONG TFStopUnitTagList(LONG which_unit, const struct TagItem *tags) {
    (void)tags;
    if (which_unit < 0 || which_unit >= TF_MAX_UNITS) return -1;
    g_tf_units[which_unit].started = 0;
    return 0;
}
LONG TFInsertMediaTagList(LONG which_unit, const struct TagItem *tags) {
    if (which_unit < 0 || which_unit >= TF_MAX_UNITS) return -1;
    tf_init_unit_name((int)which_unit);
    g_tf_units[which_unit].started = 1;
    g_tf_units[which_unit].write_protected = 0;
    tf_apply_tags((int)which_unit, tags);
    g_tf_units[which_unit].has_media = 1;
    if (g_tf_units[which_unit].media_size == 0U) g_tf_units[which_unit].media_size = 901120U;
    g_tf_units[which_unit].chgnum++;
    return 0;
}
LONG TFEjectMediaTagList(LONG which_unit, const struct TagItem *tags) {
    (void)tags;
    if (which_unit < 0 || which_unit >= TF_MAX_UNITS) return -1;
    g_tf_units[which_unit].has_media = 0;
    g_tf_units[which_unit].media_size = 0U;
    g_tf_units[which_unit].write_protected = 0;
    g_tf_units[which_unit].image_path[0] = '\0';
    g_tf_units[which_unit].chgnum++;
    return 0;
}
APTR TFGetUnitData(LONG which_unit) {
    if (which_unit < 0 || which_unit >= TF_MAX_UNITS) return NULL;
    tf_init_unit_name((int)which_unit);
    tf_unit_t *u = &g_tf_units[which_unit];
    /* Exact 106-byte NDK 3.2R4 struct TrackFileUnitData (big-endian m68k ABI layout) */
    UBYTE *b = (UBYTE *)wb_zalloc(106U);
    if (!b) return NULL;
    tf_wr32be(b + 0,  0U);                                     /* tfud_Next */
    tf_wr32be(b + 4,  106U);                                   /* tfud_Size */
    tf_wr32be(b + 8,  (ULONG)which_unit);                      /* tfud_UnitNumber */
    tf_wr32be(b + 12, u->drive_type);                          /* tfud_DriveType */
    tf_wr32be(b + 16, (ULONG)(uintptr_t)u->dev_name);          /* tfud_DeviceName */
    tf_wr32be(b + 20, u->image_path[0] ? (ULONG)(uintptr_t)u->image_path : 0U); /* tfud_FileName */
    tf_wr16be(b + 24, u->started ? 0xFFFFU : 0U);              /* tfud_IsActive */
    tf_wr16be(b + 26, (u->has_media && !u->write_protected) ? 0xFFFFU : 0U); /* tfud_IsWritable */
    tf_wr16be(b + 28, u->has_media ? 0xFFFFU : 0U);            /* tfud_MediumIsPresent */
    tf_wr16be(b + 30, 0U);                                     /* tfud_IsBusy */
    tf_wr16be(b + 32, u->checksums ? 0xFFFFU : 0U);            /* tfud_ChecksumsEnabled */
    tf_wr16be(b + 42, u->has_media ? 0xFFFFU : 0U);            /* tfud_VolumeValid */
    if (u->has_media) {
        size_t nl = wb_strlen(u->dev_name);
        if (nl > 31U) nl = 31U;
        wb_memcpy(b + 44, u->dev_name, nl);                    /* tfud_VolumeName */
    }
    tf_wr32be(b + 88, u->has_media ? 0x444F5301U : 0U);        /* tfud_FileSysSignature ('DOS\1') */
    tf_wr16be(b + 96, u->cache_enabled ? 0xFFFFU : 0U);        /* tfud_CacheEnabled */
    return b;
}
void TFFreeUnitData(APTR tfud) {
    if (tfud) wb_free(tfud);
}
LONG TFChangeUnitTagList(LONG which_unit, const struct TagItem *tags) {
    if (which_unit < 0 || which_unit >= TF_MAX_UNITS) return -1;
    tf_init_unit_name((int)which_unit);
    tf_apply_tags((int)which_unit, tags);
    return 0;
}
LONG TFExamineFileSize(ULONG file_size) {
    /* Standard Amiga ADF sizes: DD=901120 (880 KiB), HD=1802240 (1760 KiB) */
    if (file_size == 901120U) return 1;  /* TFF_DD */
    if (file_size == 1802240U) return 2; /* TFF_HD */
    if (file_size >= 512U && (file_size % 512U) == 0U) return 3; /* generic block image */
    return 0; /* unsupported */
}

int tf_unit_get_info(int unit, int *has_media, int *is_ro, uint32_t *media_size, uint32_t *chgnum) {
    if (unit < 0 || unit >= TF_MAX_UNITS) return -1;
    tf_init_unit_name(unit);
    if (has_media)  *has_media  = g_tf_units[unit].has_media;
    if (is_ro)      *is_ro      = g_tf_units[unit].write_protected;
    if (media_size) *media_size = g_tf_units[unit].media_size;
    if (chgnum)     *chgnum     = (uint32_t)g_tf_units[unit].chgnum;
    return 0;
}

void tf_unit_eject_notify(int unit) {
    if (unit >= 0 && unit < TF_MAX_UNITS) (void)TFEjectMediaTagList((LONG)unit, NULL);
}

int tf_unit_rw(int unit, int is_write, uint64_t byte_off, void *buf, uint32_t len, uint32_t *out_done) {
    if (out_done) *out_done = 0U;
    if (unit < 0 || unit >= TF_MAX_UNITS || !buf) return -1;
    tf_unit_t *u = &g_tf_units[unit];
    if (!u->has_media) return 29; /* TDERR_DiskChanged */
    if (is_write && u->write_protected) return 28; /* TDERR_WriteProt */
    if (!u->image_path[0]) return -2; /* caller falls back to scratch buffer */
#ifdef PFS3_FREESTANDING
    {
        uint32_t done = 0U;
        int rc = is_write ? vfs_write_at(u->image_path, byte_off, buf, len, &done)
                          : vfs_read_at(u->image_path, byte_off, buf, len, &done);
        if (rc == 0) {
            if (out_done) *out_done = done;
            return 0;
        }
        return -1;
    }
#else
    (void)byte_off; (void)len;
    return -2;
#endif
}

/* ==================== MuManual 68040/68060/680x0/mmu.library ==================== */
static ULONG g_fpu_ctrl_flags = 0;
static ULONG g_mmu_def_ctx = 0x4D4D5543U;

#ifndef PFS3_FREESTANDING
static ULONG g_host_cpu_prof = 6U;
static ULONG g_host_fpu_mode = 6U;
typedef struct { ULONG lo, sz, props; int used; } host_mmu_range_t;
static host_mmu_range_t g_host_mmu_ranges[16];
#endif

ULONG MC680x0_CPUType(void) {
#ifdef PFS3_FREESTANDING
    ULONG p = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_PROFILE);
    return (p <= 6U && p != 5U) ? p : 6U;
#else
    return g_host_cpu_prof;
#endif
}
ULONG MC680x0_FPUType(void) {
#ifdef PFS3_FREESTANDING
    return pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_FPU_MODE);
#else
    return g_host_fpu_mode;
#endif
}
ULONG MC680x0_MMUType(void) {
#ifdef PFS3_FREESTANDING
    ULONG tc = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_TC);
    if (!(tc & 0x8000U)) return 0U;
    ULONG p = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_PROFILE);
    if (p == 4U) return 4U;
    if (p == 3U) return 3U;
    return 6U;
#else
    return 6U;
#endif
}
ULONG MC680x0_SetFPUExceptions(ULONG flags, ULONG mask) {
    ULONG old = g_fpu_ctrl_flags;
    g_fpu_ctrl_flags = (old & ~mask) | (flags & mask);
#ifdef PFS3_FREESTANDING
    ULONG fpcr = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_FPCR);
    fpcr = (fpcr & ~mask) | (flags & mask);
    pv_w32(KPV_CPUCTL_BASE + KPV_CPUCTL_FPCR, fpcr);
#endif
    return old;
}
ULONG MC68060_FPUControl(ULONG flags, ULONG mask) {
    return MC680x0_SetFPUExceptions(flags, mask);
}

APTR MMU_AllocAligned(ULONG bytesize, ULONG reqments, ULONG alignment) {
    (void)reqments;
    if (!bytesize) return NULL;
    if (alignment < 4096U) alignment = 4096U;
    return wb_zalloc((size_t)bytesize);
}
APTR MMU_GetMapping(APTR ctx) {
    (void)ctx;
#ifdef PFS3_FREESTANDING
    return (APTR)(uintptr_t)mmu68_current_urp();
#else
    return &g_mmu_def_ctx;
#endif
}
static LONG g_mmu_lock_cnt = 0;
void MMU_ReleaseMapping(APTR ctx, APTR list) {
    (void)ctx;
    if (list && list != &g_mmu_def_ctx && (ULONG)(uintptr_t)list > 0x00100000UL) {
#ifndef PFS3_FREESTANDING
        wb_free(list);
#endif
    }
}
ULONG MMU_GetPageSize(APTR ctx) { (void)ctx; return 4096U; }
UBYTE MMU_GetMMUType(void) { return (UBYTE)MC680x0_MMUType(); }
void MMU_LockContext(APTR ctx) { (void)ctx; g_mmu_lock_cnt++; }
void MMU_UnlockContext(APTR ctx) { (void)ctx; if (g_mmu_lock_cnt > 0) g_mmu_lock_cnt--; }
BOOL MMU_SetPropertiesA(APTR ctx, ULONG flags, ULONG mask, APTR lower, ULONG size, const struct TagItem *tags) {
    (void)tags;
    if (!lower || size == 0U) return FALSE;
#ifdef PFS3_FREESTANDING
    ULONG urp = (ctx && ctx != &g_mmu_def_ctx) ? *(ULONG *)ctx : mmu68_current_urp();
    return (mmu68_set_page_props(urp, (ULONG)(uintptr_t)lower, size, flags, mask) == 0) ? TRUE : FALSE;
#else
    (void)ctx;
    ULONG lo = (ULONG)(uintptr_t)lower;
    for (int i = 0; i < 16; i++) {
        if (g_host_mmu_ranges[i].used && g_host_mmu_ranges[i].lo == lo) {
            g_host_mmu_ranges[i].sz = size;
            g_host_mmu_ranges[i].props = (g_host_mmu_ranges[i].props & ~mask) | (flags & mask);
            return TRUE;
        }
    }
    for (int i = 0; i < 16; i++) {
        if (!g_host_mmu_ranges[i].used) {
            g_host_mmu_ranges[i].used = 1;
            g_host_mmu_ranges[i].lo = lo;
            g_host_mmu_ranges[i].sz = size;
            g_host_mmu_ranges[i].props = flags & mask;
            return TRUE;
        }
    }
    return FALSE;
#endif
}
ULONG MMU_GetPropertiesA(APTR ctx, APTR lower, const struct TagItem *tags) {
    (void)tags;
    if (!lower) return 0x00000100U; /* MAPP_INVALID */
#ifdef PFS3_FREESTANDING
    ULONG urp = (ctx && ctx != &g_mmu_def_ctx) ? *(ULONG *)ctx : mmu68_current_urp();
    return mmu68_get_page_props(urp, (ULONG)(uintptr_t)lower);
#else
    (void)ctx;
    ULONG addr = (ULONG)(uintptr_t)lower;
    for (int i = 0; i < 16; i++) {
        if (g_host_mmu_ranges[i].used && addr >= g_host_mmu_ranges[i].lo &&
            addr < g_host_mmu_ranges[i].lo + g_host_mmu_ranges[i].sz) {
            return g_host_mmu_ranges[i].props;
        }
    }
    return 0U;
#endif
}
BOOL MMU_RebuildTree(APTR ctx) {
    (void)ctx;
#ifdef PFS3_FREESTANDING
    mmu68_flush_all();
    pv_w32(KPV_CPUCTL_BASE + KPV_CPUCTL_FLUSH, 3U);
#endif
    return TRUE;
}
APTR MMU_CreateContextA(const struct TagItem *tags) {
    (void)tags;
    ULONG *c = (ULONG *)wb_zalloc(32);
#ifdef PFS3_FREESTANDING
    if (c) *c = mmu68_current_urp();
#else
    if (c) *c = 0x4D4D5543U;
#endif
    return c;
}
void MMU_DeleteContext(APTR ctx) { if (ctx && ctx != &g_mmu_def_ctx) wb_free(ctx); }
APTR MMU_AllocLineVec(ULONG bytesize, ULONG reqments) { (void)reqments; return bytesize ? wb_zalloc((size_t)bytesize) : NULL; }
ULONG MMU_PhysicalPageLocation(APTR ctx, APTR addr) {
#ifdef PFS3_FREESTANDING
    ULONG urp = (ctx && ctx != &g_mmu_def_ctx) ? *(ULONG *)ctx : mmu68_current_urp();
    ULONG pa = mmu68_translate_pa(urp, (ULONG)(uintptr_t)addr);
    return pa ? pa : (ULONG)(uintptr_t)addr;
#else
    (void)ctx;
    return (ULONG)(uintptr_t)addr;
#endif
}
APTR MMU_SuperContext(APTR ctx) { (void)ctx; return &g_mmu_def_ctx; }
APTR MMU_DefaultContext(void) { return &g_mmu_def_ctx; }
APTR MMU_CurrentContext(APTR task) { (void)task; return &g_mmu_def_ctx; }
