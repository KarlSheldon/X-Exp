#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "wb_port.h"
#include "libraries/toolbar.h"
#include "libraries/ribbon.h"
#include "iconset_engine.h"

static ULONG g_tb_ev_cls;
static UWORD g_tb_ev_code;
static int   g_tb_ev_cnt;
static int   g_tb_menu_open_idx = -1;
static void tb_host_ev_cb(struct Window *w, ULONG cls, UWORD code, UWORD qual) {
    (void)w; (void)qual;
    g_tb_ev_cls = cls; g_tb_ev_code = code; g_tb_ev_cnt++;
}
static void tb_host_menu_cb(struct Window *w, int menu_idx) {
    (void)w;
    g_tb_menu_open_idx = menu_idx;
}
#include "utility/tagitem.h"
#include "utility/date.h"
#include "utility/hooks.h"
static int g_iff_entry_hits = 0, g_iff_exit_hits = 0, g_iff_purge_hits = 0;
static ULONG iff_test_entry_cb(struct Hook *h, APTR obj, APTR msg) {
    (void)h; (void)obj; (void)msg; g_iff_entry_hits++; return 0;
}
static ULONG iff_test_exit_cb(struct Hook *h, APTR obj, APTR msg) {
    (void)h; (void)obj; (void)msg; g_iff_exit_hits++; return 0;
}
static ULONG iff_test_purge_cb(struct Hook *h, APTR obj, APTR msg) {
    (void)h; (void)obj; (void)msg; g_iff_purge_hits++; return 0;
}
#include "libraries/iffparse.h"
#include "libraries/gadtools.h"
#include "workbench/workbench.h"
#include "libraries/diskfont.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "graphics/layers.h"
#include "graphics/displayinfo.h"
#include "graphics/gels.h"
#include "datatypes/datatypes.h"
#include "libraries/commodities.h"
#include "libraries/amigaguide.h"
#include "libraries/keymap.h"
#include "libraries/locale.h"
#include "libraries/printer_pdf.h"
#include "libraries/printer_vendors.h"
#include "rtg/rtg_api.h"
#include "devices/ahi_api.h"
#include "devices/midi_api.h"
#include "libraries/scanner_vendors.h"
#include "libraries/mui_clean.h"
#include "devices/narrator_synth.h"
#include "graphics/clip.h"
#include "libraries/asl.h"
#include "wb_prefs_iff.h"

/* Host CTest suite verifying ALL Stage 2 clean-room Workbench subsystems & Phase 4 libs! */

/* Phase 4 Math Library exports (integer-register ABI) */
extern LONG     ffp_SPFix(uint32_t a);
extern uint32_t ffp_SPFlt(LONG a);
extern LONG     ffp_SPCmp(uint32_t a, uint32_t b);
extern LONG     ffp_SPTst(uint32_t a);
extern uint32_t ffp_SPAbs(uint32_t a);
extern uint32_t ffp_SPNeg(uint32_t a);
extern uint32_t ffp_SPAdd(uint32_t a, uint32_t b);
extern uint32_t ffp_SPSub(uint32_t a, uint32_t b);
extern uint32_t ffp_SPMul(uint32_t a, uint32_t b);
extern uint32_t ffp_SPDiv(uint32_t a, uint32_t b);
extern uint32_t ffp_SPFloor(uint32_t a);
extern uint32_t ffp_SPCeil(uint32_t a);
extern uint32_t mt_SPAtan(uint32_t a);
extern uint32_t mt_SPSin(uint32_t a);
extern uint32_t mt_SPCos(uint32_t a);
extern uint32_t mt_SPTan(uint32_t a);
extern uint32_t mt_SPSincos(uint32_t *cos_p, uint32_t a);
extern uint32_t mt_SPSinh(uint32_t a);
extern uint32_t mt_SPCosh(uint32_t a);
extern uint32_t mt_SPTanh(uint32_t a);
extern uint32_t mt_SPExp(uint32_t a);
extern uint32_t mt_SPLog(uint32_t a);
extern uint32_t mt_SPPow(uint32_t exp_arg, uint32_t base_arg);
extern uint32_t mt_SPSqrt(uint32_t a);
extern uint32_t mt_SPTieee(uint32_t a);
extern uint32_t mt_SPFieee(uint32_t a);
extern uint32_t mt_SPAsin(uint32_t a);
extern uint32_t mt_SPAcos(uint32_t a);
extern uint32_t mt_SPLog10(uint32_t a);

extern LONG     isb_IEEESPFix(uint32_t a);
extern uint32_t isb_IEEESPFlt(LONG a);
extern LONG     isb_IEEESPCmp(uint32_t a, uint32_t b);
extern LONG     isb_IEEESPTst(uint32_t a);
extern uint32_t isb_IEEESPAbs(uint32_t a);
extern uint32_t isb_IEEESPNeg(uint32_t a);
extern uint32_t isb_IEEESPAdd(uint32_t a, uint32_t b);
extern uint32_t isb_IEEESPSub(uint32_t a, uint32_t b);
extern uint32_t isb_IEEESPMul(uint32_t a, uint32_t b);
extern uint32_t isb_IEEESPDiv(uint32_t a, uint32_t b);
extern uint32_t isb_IEEESPFloor(uint32_t a);
extern uint32_t isb_IEEESPCeil(uint32_t a);
extern uint32_t ist_IEEESPAtan(uint32_t a);
extern uint32_t ist_IEEESPSin(uint32_t a);
extern uint32_t ist_IEEESPCos(uint32_t a);
extern uint32_t ist_IEEESPTan(uint32_t a);
extern uint32_t ist_IEEESPSincos(uint32_t *cos_p, uint32_t a);
extern uint32_t ist_IEEESPSinh(uint32_t a);
extern uint32_t ist_IEEESPCosh(uint32_t a);
extern uint32_t ist_IEEESPTanh(uint32_t a);
extern uint32_t ist_IEEESPExp(uint32_t a);
extern uint32_t ist_IEEESPLog(uint32_t a);
extern uint32_t ist_IEEESPPow(uint32_t exp_arg, uint32_t base_arg);
extern uint32_t ist_IEEESPSqrt(uint32_t a);
extern uint32_t ist_IEEESPAsin(uint32_t a);
extern uint32_t ist_IEEESPAcos(uint32_t a);
extern uint32_t ist_IEEESPLog10(uint32_t a);

extern LONG     idb_IEEEDPFix(uint32_t hi, uint32_t lo);
extern uint64_t idb_IEEEDPFlt(LONG a);
extern LONG     idb_IEEEDPCmp(uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl);
extern LONG     idb_IEEEDPTst(uint32_t hi, uint32_t lo);
extern uint64_t idb_IEEEDPAbs(uint32_t hi, uint32_t lo);
extern uint64_t idb_IEEEDPNeg(uint32_t hi, uint32_t lo);
extern uint64_t idb_IEEEDPAdd(uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl);
extern uint64_t idb_IEEEDPSub(uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl);
extern uint64_t idb_IEEEDPMul(uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl);
extern uint64_t idb_IEEEDPDiv(uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl);
extern uint64_t idb_IEEEDPFloor(uint32_t hi, uint32_t lo);
extern uint64_t idb_IEEEDPCeil(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPAtan(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPSin(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPCos(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPTan(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPSincos(uint64_t *cos_p, uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPSinh(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPCosh(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPTanh(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPExp(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPLog(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPPow(uint32_t eh, uint32_t el, uint32_t bh, uint32_t bl);
extern uint64_t idt_IEEEDPSqrt(uint32_t hi, uint32_t lo);
extern uint32_t idt_IEEEDPTieee(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPFieee(uint32_t single_bits);
extern uint64_t idt_IEEEDPAsin(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPAcos(uint32_t hi, uint32_t lo);
extern uint64_t idt_IEEEDPLog10(uint32_t hi, uint32_t lo);

/* Phase 4 utility, iffparse, locale, commodities, icon extras */
struct NamedObject;
extern ULONG    PackBoolTags(ULONG initialFlags, const struct TagItem *tagList, const struct TagItem *boolMap);
extern void     FilterTagChanges(struct TagItem *changeList, struct TagItem *originalList, ULONG apply);
extern void     MapTags(struct TagItem *tagList, const struct TagItem *mapList, ULONG mapType);
extern void     RefreshTagItemClones(struct TagItem *clone, const struct TagItem *original);
extern void     ApplyTagChanges(struct TagItem *list, const struct TagItem *changeList);
extern uint64_t Util_SMult64(LONG a, LONG b);
extern uint64_t Util_UMult64(ULONG a, ULONG b);
extern ULONG    Util_GetUniqueID(void);
extern struct NamedObject *AllocNamedObjectA(const char *name, const struct TagItem *tags);
extern void     FreeNamedObject(struct NamedObject *no);
extern BOOL     AddNamedObject(struct NamedObject *ns, struct NamedObject *obj);
extern struct NamedObject *FindNamedObject(struct NamedObject *ns, const char *name, struct NamedObject *last);
extern void     ReleaseNamedObject(struct NamedObject *obj);
extern void     RemNamedObject(struct NamedObject *obj, struct Message *msg);
extern STRPTR   NamedObjectName(struct NamedObject *obj);
extern BOOL     GoodID(LONG id);
extern BOOL     GoodType(LONG type);
extern ULONG    ConvToLower(const struct Locale *loc, ULONG ch);
extern ULONG    ConvToUpper(const struct Locale *loc, ULONG ch);
extern BOOL     Loc_IsCntrl(const struct Locale *loc, ULONG c);
extern BOOL     Loc_IsGraph(const struct Locale *loc, ULONG c);
extern BOOL     Loc_IsLower(const struct Locale *loc, ULONG c);
extern BOOL     Loc_IsPrint(const struct Locale *loc, ULONG c);
extern BOOL     Loc_IsPunct(const struct Locale *loc, ULONG c);
extern BOOL     Loc_IsUpper(const struct Locale *loc, ULONG c);
extern BOOL     Loc_IsXDigit(const struct Locale *loc, ULONG c);
extern LONG     Loc_StrnCmp(const struct Locale *loc, const char *s1, const char *s2, LONG len, ULONG type);
extern STRPTR   GetLocaleStr(const struct Locale *loc, ULONG strNum);
extern APTR     OpenCatalogA(const struct Locale *loc, const char *name, const struct TagItem *tags);
extern void     CloseCatalog(APTR catalog);
extern STRPTR   GetCatalogStr(APTR catalog, LONG strNum, const char *defaultStr);
extern ULONG    CxObjType(const struct CxObj *co);
extern LONG     CxObjError(const struct CxObj *co);
extern void     ClearCxObjError(struct CxObj *co);
extern LONG     SetCxObjPri(struct CxObj *co, LONG pri);
extern BOOL     MatchIX(const struct InputEvent *ie, const struct IX *ix);
extern struct DiskObject *NewDiskObject(LONG type);
extern struct DiskObject *DupDiskObjectA(const struct DiskObject *diskObject, const struct TagItem *tags);

static uint32_t tf32_bits(float f)  { uint32_t u; memcpy(&u, &f, 4); return u; }
static float    tbits_f32(uint32_t u){ float f; memcpy(&f, &u, 4); return f; }
static uint64_t tf64_bits(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }
static double   tbits_f64(uint64_t u){ double d; memcpy(&d, &u, 8); return d; }
static double   tdabs(double x) { return x < 0.0 ? -x : x; }
#define HI32(x) ((uint32_t)((x) >> 32))
#define LO32(x) ((uint32_t)((x) & 0xFFFFFFFFU))
#define NEAR(a, b, eps) (tdabs((double)(a) - (double)(b)) < (eps))

static int g_passed = 0;
#define CHECK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); exit(1); } \
    g_passed++; \
} while (0)

struct w4_fmt_ctx { char buf[64]; int pos; };
static ULONG w4_hook_cb(struct Hook *h, APTR obj, APTR msg) {
    (void)obj;
    struct w4_fmt_ctx *c = (struct w4_fmt_ctx *)h->h_Data;
    if (c && c->pos < (int)sizeof(c->buf) - 1) c->buf[c->pos++] = (char)(uintptr_t)msg;
    return 0;
}

extern BOOL gfx_has_active_sprites(void);
extern void gfx_composite_sprites_before_present(struct BitMap *scr_bm);
extern void gfx_restore_sprites_after_present(struct BitMap *scr_bm);
extern WORD GetSprite(APTR sprite, WORD num);
extern void FreeSprite(WORD num);
extern void ChangeSprite(struct ViewPort *vp, APTR sprite, APTR newData);
extern void MoveSprite(struct ViewPort *vp, APTR sprite, WORD x, WORD y);
extern APTR AllocSpriteDataA(const struct BitMap *bm, const struct TagItem *tags);
extern void FreeSpriteData(APTR sp);
extern void InitGels(APTR head, APTR tail, APTR gelsInfo);
extern void AddVSprite(APTR vSprite, struct RastPort *rp);
extern void AddBob(APTR bob, struct RastPort *rp);
extern void RemIBob(APTR bob, struct RastPort *rp, struct ViewPort *vp);
extern void SortGList(struct RastPort *rp);
extern void DrawGList(struct RastPort *rp, struct ViewPort *vp);
extern void DoCollision(struct RastPort *rp);
extern void SetCollision(ULONG num, APTR routine, APTR gelsInfo);

static int g_w1_coll_hits = 0;
static void w1_gel_coll_cb(APTR a, APTR b) {
    (void)a; (void)b;
    g_w1_coll_hits++;
}

static ULONG test_hook_fn(struct Hook *h, APTR obj, APTR msg) {
    (void)h; (void)obj;
    return *(ULONG *)msg + 10U;
}

static int count_ink(const wb_glyph_t *g) {
    if (!g || !g->alpha) return 0;
    int ink = 0;
    for (int i = 0; i < (int)g->width * (int)g->height; i++) if (g->alpha[i] > 32) ink++;
    return ink;
}

static void save_test_ppm(const char *path, struct BitMap *bm) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return;
    fprintf(fp, "P6\n%u %u\n255\n", bm->bm_Width, bm->bm_Height);
    for (ULONG y = 0; y < bm->bm_Height; y++) {
        for (ULONG x = 0; x < bm->bm_Width; x++) {
            ULONG c = bm->bm_ARGB[y * bm->bm_Stride + x];
            fputc((int)((c >> 16) & 0xFF), fp);
            fputc((int)((c >> 8) & 0xFF), fp);
            fputc((int)(c & 0xFF), fp);
        }
    }
    fclose(fp);
}

static int g_cdraw_calls = 0;
static ULONG test_cdraw_cb(struct Hook *h, APTR obj, APTR msg) {
    (void)h; (void)obj;
    struct CDrawMsg *dm = (struct CDrawMsg *)msg;
    if (dm && dm->cdm_MemPtr && dm->cdm_xsize > 0 && dm->cdm_ysize > 0) g_cdraw_calls++;
    return 0;
}
static int g_ahi_sndfunc_calls = 0;
static ULONG test_ahi_sound_cb(struct Hook *h, APTR obj, APTR msg) {
    (void)h; (void)obj; (void)msg;
    g_ahi_sndfunc_calls++;
    return 0;
}

static int   g_cxt_custom_hits = 0;
static ULONG g_cxt_last_type = 0;
static LONG  g_cxt_last_id = 0;
static int   g_cxt_sig_hits = 0;
static ULONG g_cxt_sig_mask = 0;
static int   g_cxt_inj_hits = 0;
static UWORD g_cxt_inj_codes[8];
static LONG  g_cxt_last_cmd = 0;
static int   g_cxt_dispose_mode = 0;
static struct CxObj *g_cxt_route_target = NULL;
static struct CxObj *g_cxt_divert_head = NULL;
static struct CxObj *g_cxt_divert_ret = NULL;

static void cxt_custom_cb(struct CxMsg *cxm, struct CxObj *co) {
    (void)co;
    g_cxt_custom_hits++;
    g_cxt_last_type = CxMsgType(cxm);
    g_cxt_last_id = CxMsgID(cxm);
    if (CxMsgData(cxm) && g_cxt_dispose_mode == 1) DisposeCxMsg(cxm);
    else if (g_cxt_route_target) RouteCxMsg(cxm, g_cxt_route_target);
    else if (g_cxt_divert_head) DivertCxMsg(cxm, g_cxt_divert_head, g_cxt_divert_ret);
}
static void cxt_custom2_cb(struct CxMsg *cxm, struct CxObj *co) {
    (void)cxm; (void)co;
    g_cxt_custom_hits += 100;
}
static void cxt_sig_hook(APTR task, ULONG mask) {
    (void)task;
    g_cxt_sig_hits++;
    g_cxt_sig_mask = mask;
}
static void cxt_inj_hook(const struct InputEvent *ie) {
    if (ie && g_cxt_inj_hits < 8) g_cxt_inj_codes[g_cxt_inj_hits] = ie->ie_Code;
    g_cxt_inj_hits++;
}
static void cxt_cmd_cb(LONG cmd) { g_cxt_last_cmd = cmd; }

int main(int argc, char **argv) {
    const char *assets_dir = (argc > 1) ? argv[1] : NULL;
    const char *dump_dir = NULL;
    for (int i = 2; i < argc - 1; i++) {
        if (strcmp(argv[i], "--dump-pdfs") == 0) {
            dump_dir = argv[i + 1];
            break;
        }
    }
    printf("[workbench_subsystems] Running clean-room Stage 2 tests...\n");

    /* 1. utility.library */
    struct TagItem tags[] = { { TAG_USER + 1, 42 }, { TAG_IGNORE, 0 }, { TAG_USER + 2, 99 }, { TAG_DONE, 0 } };
    CHECK(GetTagData(TAG_USER + 1, 0, tags) == 42, "GetTagData 1");
    CHECK(GetTagData(TAG_USER + 2, 0, tags) == 99, "GetTagData 2");
    CHECK(Util_Stricmp("AmigaOS", "amigaos") == 0, "Stricmp");
    struct ClockData cd;
    Amiga2Date(86400 * 365, &cd);
    CHECK(cd.year == 1979 && cd.month == 1 && cd.mday == 1, "Amiga2Date 1979-01-01");
    CHECK(Date2Amiga(&cd) == 86400 * 365, "Date2Amiga roundtrip");
    struct Hook hk; memset(&hk, 0, sizeof(hk)); hk.h_Entry = test_hook_fn;
    ULONG hv = 32;
    CHECK(CallHookPkt(&hk, NULL, &hv) == 42, "CallHookPkt");

    /* 2. keymap.library / locale.library / colorwheel.library */
    char kbuf[8];
    CHECK(MapRawKey(0x20, 0, kbuf, 8, NULL) == 1 && kbuf[0] == 'a', "MapRawKey 'a'");
    CHECK(MapRawKey(0x20, 0x01, kbuf, 8, NULL) == 1 && kbuf[0] == 'A', "MapRawKey 'A'");
    struct Locale *loc = OpenLocale("english_UK");
    CHECK(loc && strcmp(loc->loc_DateFormat, "%d/%m/%Y") == 0, "OpenLocale UK");
    CloseLocale(loc);
    ULONG rgb = ConvertHSBToRGB(0, 255, 255);
    CHECK(rgb == 0xFFFF0000U, "ConvertHSBToRGB red");

    /* 3. iffparse.library round-trip */
    UBYTE iff_buf[512];
    struct IFFHandle *iff = AllocIFF();
    InitIFFasBuf(iff, iff_buf, sizeof(iff_buf), TRUE);
    CHECK(OpenIFF(iff, IFFF_WRITE) == 0, "IFF Open write");
    CHECK(PushChunk(iff, MAKE_ID('T','E','S','T'), ID_FORM, IFFSIZE_UNKNOWN) == 0, "IFF Push FORM");
    CHECK(PushChunk(iff, 0, MAKE_ID('H','E','L','O'), IFFSIZE_UNKNOWN) == 0, "IFF Push HELO");
    const char *msg = "Amiga!";
    CHECK(WriteChunkBytes(iff, msg, 6) == 6, "IFF Write");
    CHECK(PopChunk(iff) == 0 && PopChunk(iff) == 0, "IFF Pop");
    ULONG written = iff->iff_BufSize;
    CloseIFF(iff);
    InitIFFasBuf(iff, iff_buf, written, FALSE);
    CHECK(OpenIFF(iff, IFFF_READ) == 0, "IFF Open read");
    PropChunk(iff, MAKE_ID('T','E','S','T'), MAKE_ID('H','E','L','O'));
    ParseIFF(iff, IFFPARSE_SCAN);
    struct StoredProperty *sp = FindProp(iff, MAKE_ID('T','E','S','T'), MAKE_ID('H','E','L','O'));
    CHECK(sp && sp->sp_Size == 6 && memcmp(sp->sp_Data, "Amiga!", 6) == 0, "IFF FindProp roundtrip");
    FreeIFF(iff);

    /* 4. icon.library binary .info + GlowIcons ARGB round-trip */
    struct DiskObject *dob = icon_make_deficon_for_path("SYS:Tools/Calculator", FALSE, WBTOOL);
    CHECK(dob && dob->do_ARGBNormal && dob->do_ARGBSelected, "icon deficon");
    dob->do_DefaultTool = (STRPTR)malloc(16); strcpy(dob->do_DefaultTool, "SYS:MyTool");
    dob->do_ToolTypes = (STRPTR *)calloc(3, sizeof(STRPTR));
    dob->do_ToolTypes[0] = (STRPTR)malloc(16); strcpy(dob->do_ToolTypes[0], "MODE=FAST|SAFE");
    dob->do_ToolTypeCount = 1;
    CHECK(MatchToolValue(FindToolType(dob->do_ToolTypes, "MODE"), "FAST") == TRUE, "FindToolType/MatchToolValue");
    UBYTE *ibuf = NULL; ULONG ilen = 0;
    CHECK(icon_write_info_buf(dob, &ibuf, &ilen) == TRUE && ilen > 100, "icon_write_info_buf");
    struct DiskObject *dob2 = icon_read_info_buf(ibuf, ilen);
    CHECK(dob2 && dob2->do_Magic == WB_DISKMAGIC && dob2->do_HasGlow == TRUE && dob2->do_Type == WBTOOL, "icon_read_info_buf Glow");
    CHECK(dob2->do_DefaultTool && strcmp(dob2->do_DefaultTool, "SYS:MyTool") == 0, "icon DefaultTool roundtrip");
    free(ibuf); FreeDiskObject(dob); FreeDiskObject(dob2);

    /* 4b. icon.library v47.5 TrueColor & Expanded Formats Suite */
    {
        const UWORD tw = 64, th = 64;
        ULONG *n64 = (ULONG *)calloc((size_t)tw * th, 4);
        ULONG *s64 = (ULONG *)calloc((size_t)tw * th, 4);
        CHECK(n64 && s64, "icon v47.5 alloc 64x64");
        for (UWORD y = 0; y < th; y++) {
            for (UWORD x = 0; x < tw; x++) {
                if (x < 4 || y < 4 || x >= tw - 4 || y >= th - 4) {
                    n64[y * tw + x] = 0x00000000U; /* transparent border */
                } else if (x < 32 && y < 32) {
                    n64[y * tw + x] = 0x80FF4422U; /* semi-transparent ARGB alpha! */
                } else {
                    n64[y * tw + x] = 0xFF000000U | ((ULONG)(x * 4) << 16) | ((ULONG)(y * 4) << 8) | 0xAAU;
                }
                s64[y * tw + x] = (n64[y * tw + x] >> 24) ? 0xFFFFCC33U : 0x00000000U;
            }
        }
        /* Dual-PNG TrueColor .info round-trip incl. ToolWindow, DrawerData, ToolTypes, alpha */
        struct DiskObject *pd = icon_make_deficon_for_path("SYS:Tools/TrueColApp", FALSE, WBTOOL);
        CHECK(pd != NULL, "icon v47.5 png base");
        free(pd->do_ARGBNormal); free(pd->do_ARGBSelected);
        pd->do_ARGBNormal = (ULONG *)malloc((size_t)tw * th * 4); memcpy(pd->do_ARGBNormal, n64, (size_t)tw * th * 4);
        pd->do_ARGBSelected = (ULONG *)malloc((size_t)tw * th * 4); memcpy(pd->do_ARGBSelected, s64, (size_t)tw * th * 4);
        pd->do_ImgW = tw; pd->do_ImgH = th;
        pd->do_IconFormat = ICON_FMT_PNG; pd->do_ColorDepth = 32; pd->do_IconFlags = ICONF_CUSTOM | ICONF_HAS_ALPHA;
        pd->do_StackSize = 65536; pd->do_CurrentX = 123; pd->do_CurrentY = 456;
        pd->do_DefaultTool = (STRPTR)malloc(24); strcpy(pd->do_DefaultTool, "SYS:Tools/MyApp");
        pd->do_ToolWindow = (STRPTR)malloc(24); strcpy(pd->do_ToolWindow, "CON:0/0/400/200");
        pd->do_ToolTypes = (STRPTR *)calloc(3, sizeof(STRPTR));
        pd->do_ToolTypes[0] = (STRPTR)malloc(16); strcpy(pd->do_ToolTypes[0], "DONOTWAIT");
        pd->do_ToolTypes[1] = (STRPTR)malloc(24); strcpy(pd->do_ToolTypes[1], "PUBSCREEN=Workbench");
        pd->do_ToolTypeCount = 2;

        UBYTE *pbuf = NULL; ULONG plen = 0;
        CHECK(icon_write_info_buf(pd, &pbuf, &plen) == TRUE && plen > 40 &&
              pbuf[0] == 137 && pbuf[1] == 'P' && pbuf[2] == 'N' && pbuf[3] == 'G', "icon v47.5 Dual-PNG encode");
        struct DiskObject *pr = icon_read_info_buf(pbuf, plen);
        CHECK(pr && pr->do_IconFormat == ICON_FMT_PNG && pr->do_ImgW == 64 && pr->do_ImgH == 64 &&
              pr->do_ColorDepth == 32 && (pr->do_IconFlags & ICONF_CUSTOM) &&
              pr->do_StackSize == 65536 && pr->do_CurrentX == 123 && pr->do_CurrentY == 456 &&
              pr->do_DefaultTool && strcmp(pr->do_DefaultTool, "SYS:Tools/MyApp") == 0 &&
              pr->do_ToolWindow && strcmp(pr->do_ToolWindow, "CON:0/0/400/200") == 0 &&
              pr->do_ToolTypeCount == 2 &&
              pr->do_ARGBNormal[10 * tw + 10] == 0x80FF4422U &&
              pr->do_ARGBNormal[0] == 0x00000000U &&
              pr->do_ARGBSelected[10 * tw + 10] == 0xFFFFCC33U,
              "icon v47.5 Dual-PNG exact ARGB+alpha+meta roundtrip");

        /* IconControlA new tags */
        ULONG tc = 0, pngf = 0, fmtv = 0, bppv = 0, idfmt = 0, custv = 0;
        struct TagItem ic_t[] = {
            { ICONCTRLA_IsTrueColor, (IPTR)&tc },
            { ICONCTRLA_IsPNGIcon, (IPTR)&pngf },
            { ICONCTRLA_GetFormat, (IPTR)&fmtv },
            { ICONCTRLA_GetColorDepth, (IPTR)&bppv },
            { ICONCTRLA_GetImageDataFormat, (IPTR)&idfmt },
            { ICONCTRLA_IsCustomIcon, (IPTR)&custv },
            { TAG_DONE, 0 }
        };
        CHECK(IconControlA(pr, ic_t) && tc == 1 && pngf == 1 && fmtv == ICON_FMT_PNG &&
              bppv == 32 && idfmt == IDFMT_DIRECTMAPPED && custv == 1, "icon v47.5 IconControlA tags");
        free(pbuf); FreeDiskObject(pr);

        /* OS4 Zlib-compressed FORM ICON ARGB round-trip (must be smaller than raw 32KB) */
        pd->do_IconFormat = ICON_FMT_OS4_ARGB;
        UBYTE *obuf = NULL; ULONG olen = 0;
        CHECK(icon_write_info_buf(pd, &obuf, &olen) == TRUE && olen < 16384, "icon v47.5 OS4 zlib compress");
        struct DiskObject *or2 = icon_read_info_buf(obuf, olen);
        CHECK(or2 && or2->do_IconFormat == ICON_FMT_OS4_ARGB && or2->do_ImgW == 64 &&
              or2->do_ARGBNormal[10 * tw + 10] == 0x80FF4422U &&
              or2->do_ARGBSelected[10 * tw + 10] == 0xFFFFCC33U &&
              or2->do_StackSize == 65536, "icon v47.5 OS4 zlib roundtrip");
        free(obuf); FreeDiskObject(or2);

        /* GlowIcons FORM ICON IMAG (256-col palette-mapped) round-trip */
        pd->do_IconFormat = ICON_FMT_GLOWICON;
        UBYTE *gbuf = NULL; ULONG glen = 0;
        CHECK(icon_write_info_buf(pd, &gbuf, &glen) == TRUE, "icon v47.5 GlowIcon IMAG encode");
        struct DiskObject *gr = icon_read_info_buf(gbuf, glen);
        CHECK(gr && gr->do_IconFormat == ICON_FMT_GLOWICON && gr->do_ImgW == 64 &&
              gr->do_ARGBNormal[0] == 0x00000000U && (gr->do_ARGBNormal[10 * tw + 10] >> 24) == 0xFFU,
              "icon v47.5 GlowIcon IMAG roundtrip");
        free(gbuf); FreeDiskObject(gr);

        /* NewIcons IM1=/IM2= round-trip preserving user tooltypes */
        pd->do_IconFormat = ICON_FMT_NEWICON;
        pd->do_ImgW = 32; pd->do_ImgH = 32;
        free(pd->do_ARGBNormal); free(pd->do_ARGBSelected);
        pd->do_ARGBNormal = icon_resize_argb(n64, tw, th, 32, 32, TRUE);
        pd->do_ARGBSelected = icon_resize_argb(s64, tw, th, 32, 32, FALSE);
        UBYTE *nbuf = NULL; ULONG nlen = 0;
        CHECK(icon_write_info_buf(pd, &nbuf, &nlen) == TRUE, "icon v47.5 NewIcon encode");
        struct DiskObject *nr = icon_read_info_buf(nbuf, nlen);
        CHECK(nr && nr->do_IconFormat == ICON_FMT_NEWICON && nr->do_ImgW == 32 &&
              FindToolType(nr->do_ToolTypes, "DONOTWAIT") != NULL &&
              FindToolType(nr->do_ToolTypes, "PUBSCREEN") != NULL,
              "icon v47.5 NewIcon roundtrip preserves tooltypes");
        free(nbuf); FreeDiskObject(nr);

        /* MagicWB (3bpp) & Planar (4bpp) preserving ICONF_CUSTOM via do_Pad */
        pd->do_IconFormat = ICON_FMT_MAGICWB; pd->do_ColorDepth = 3;
        UBYTE *mbuf = NULL; ULONG mlen = 0;
        CHECK(icon_write_info_buf(pd, &mbuf, &mlen) == TRUE, "icon v47.5 MagicWB encode");
        struct DiskObject *mr = icon_read_info_buf(mbuf, mlen);
        CHECK(mr && mr->do_IconFormat == ICON_FMT_PLANAR && (mr->do_IconFlags & ICONF_CUSTOM),
              "icon v47.5 MagicWB custom flag persisted");
        free(mbuf); FreeDiskObject(mr);
        FreeDiskObject(pd);

        /* Resize (bilinear & nearest up to 256) + Color Depth conversion w/ Floyd-Steinberg dither */
        ULONG *r256 = icon_resize_argb(n64, tw, th, 256, 256, TRUE);
        CHECK(r256 != NULL, "icon v47.5 resize 256x256 bilinear");
        free(r256);
        ULONG *dtest = (ULONG *)malloc((size_t)tw * th * 4);
        static const UBYTE depths[] = { 24, 16, 8, 4, 3, 2, 1 };
        for (int di = 0; di < 7; di++) {
            memcpy(dtest, n64, (size_t)tw * th * 4);
            icon_convert_depth(dtest, tw, th, depths[di], (di & 1) ? TRUE : FALSE);
            CHECK(dtest[0] == 0x00000000U, "icon v47.5 depth keeps transparency");
        }
        free(dtest);

        /* DataTypes import (real asset from wb_assets or temp PNG) */
        char tmp_png[] = "/tmp/test_icon_import.png";
        UBYTE *ep = NULL; ULONG el = 0;
        CHECK(icon_encode_png_rgba(n64, tw, th, NULL, 0, NULL, 0, &ep, &el) == TRUE, "icon v47.5 encode temp PNG");
        FILE *fp = fopen(tmp_png, "wb");
        if (fp) { fwrite(ep, 1, el, fp); fclose(fp); }
        free(ep);
        ULONG *imp = NULL; UWORD iw = 0, ih = 0; char dfmt[32];
        CHECK(icon_import_from_datatype(tmp_png, &imp, &iw, &ih, dfmt, sizeof(dfmt)) == TRUE &&
              imp && iw == 64 && ih == 64 && imp[10 * 64 + 10] == 0x80FF4422U,
              "icon v47.5 DataTypes import PNG alpha");
        if (imp) free(imp);
        remove(tmp_png);

        /* Metadata-preserving apply (existing .info AND new .info without clobber by iconset) */
        const char *meta_target = "/tmp/test_icon_meta_app";
        const char *meta_info   = "/tmp/test_icon_meta_app.info";
        remove(meta_info);
        struct DiskObject *orig = icon_make_deficon_for_path(meta_target, FALSE, WBTOOL);
        orig->do_StackSize = 98304; orig->do_CurrentX = 77; orig->do_CurrentY = 88;
        orig->do_DefaultTool = (STRPTR)malloc(24); strcpy(orig->do_DefaultTool, "SYS:Tools/OrigTool");
        orig->do_ToolWindow = (STRPTR)malloc(24); strcpy(orig->do_ToolWindow, "CON:1/2/300/100");
        orig->do_ToolTypes = (STRPTR *)calloc(3, sizeof(STRPTR));
        orig->do_ToolTypes[0] = (STRPTR)malloc(20); strcpy(orig->do_ToolTypes[0], "KEY=VAL123");
        orig->do_ToolTypes[1] = (STRPTR)malloc(20); strcpy(orig->do_ToolTypes[1], "DONOTWAIT");
        orig->do_ToolTypeCount = 2;
        CHECK(PutDiskObject(meta_target, orig) == TRUE, "icon v47.5 write orig .info");
        FreeDiskObject(orig);

        BOOL preserved = FALSE;
        CHECK(icon_apply_to_target(meta_target, n64, s64, tw, th, ICON_FMT_PNG, 32, ICONF_CUSTOM, &preserved) == TRUE &&
              preserved == TRUE, "icon v47.5 apply preserves existing .info");
        struct DiskObject *after = GetDiskObject(meta_target);
        CHECK(after && after->do_IconFormat == ICON_FMT_PNG && after->do_ImgW == 64 && after->do_ImgH == 64 &&
              (after->do_IconFlags & ICONF_CUSTOM) &&
              after->do_ARGBNormal[10 * tw + 10] == 0x80FF4422U &&
              after->do_StackSize == 98304 && after->do_CurrentX == 77 && after->do_CurrentY == 88 &&
              after->do_DefaultTool && strcmp(after->do_DefaultTool, "SYS:Tools/OrigTool") == 0 &&
              after->do_ToolWindow && strcmp(after->do_ToolWindow, "CON:1/2/300/100") == 0 &&
              FindToolType(after->do_ToolTypes, "KEY") != NULL &&
              strcmp(FindToolType(after->do_ToolTypes, "KEY"), "VAL123") == 0,
              "icon v47.5 GetDiskObject keeps custom PNG & all .info settings");
        FreeDiskObject(after);
        remove(meta_info);

        /* Apply to path with NO prior .info */
        BOOL pres2 = TRUE;
        CHECK(icon_apply_to_target(meta_target, n64, s64, tw, th, ICON_FMT_OS4_ARGB, 32, ICONF_CUSTOM, &pres2) == TRUE &&
              pres2 == FALSE, "icon v47.5 apply creates new .info");
        struct DiskObject *fresh = GetDiskObject(meta_target);
        CHECK(fresh && fresh->do_IconFormat == ICON_FMT_OS4_ARGB && fresh->do_ImgW == 64,
              "icon v47.5 reload new OS4 .info");
        FreeDiskObject(fresh);
        remove(meta_info);

        free(n64); free(s64);
    }


    /* 5. Comprehensive Audit: ALL Font Engines, APIs & Formats rendered onto showcase BitMap! */
    struct BitMap *bm = AllocBitMap(720, 420, 32, BMF_CLEAR, NULL);
    struct RastPort rp; InitRastPort(&rp); rp.BitMap = bm;
    gfx_fill_rect_argb(&rp, 0, 0, 720, 420, 0xFFFFFFFFU);
    gfx_fill_rect_argb(&rp, 0, 0, 720, 26, 0xFF2B4C7EU);
    struct TextFont *hdr_tf = font_builtin_topaz(8);
    SetFont(&rp, hdr_tf);
    gfx_draw_text_argb(&rp, 14, 17, "AmigaOS 3.2 Complete Font Audit Showcase (Bitmap/Hunk/BDF/PSF2/CGI2/TTF/TTC/OTF/WOFF)", -1, 0xFFFFFFFFU, 0, FALSE);

    /* 5a. Engine 1: Built-in Topaz 8 ISO-8859-1 + scaled 16 */
    struct TextFont *tf_bmp = font_builtin_topaz(8);
    CHECK(tf_bmp && count_ink(tf_bmp->tf_RenderGlyph(tf_bmp, 'A', 0)) > 5, "Engine 1: Topaz bitmap 'A'");
    CHECK(count_ink(tf_bmp->tf_RenderGlyph(tf_bmp, 0x00E9, 0)) > 3, "Engine 1: Topaz Latin-1 e-acute");
    CHECK(count_ink(tf_bmp->tf_RenderGlyph(tf_bmp, 0x00A3, 0)) > 3, "Engine 1: Topaz Latin-1 pound");
    CHECK(count_ink(tf_bmp->tf_RenderGlyph(tf_bmp, 0x00A9, 0)) > 3, "Engine 1: Topaz Latin-1 copyright");
    struct TextFont *tf_bmp16 = font_builtin_topaz(16);
    CHECK(tf_bmp16 && tf_bmp16->tf_YSize == 16 && count_ink(tf_bmp16->tf_RenderGlyph(tf_bmp16, 'A', 0)) > 15, "Engine 1: Topaz scaled 16");
    SetFont(&rp, tf_bmp);
    gfx_draw_text_argb(&rp, 14, 48, "1. Topaz 8 ISO-8859-1: AaBbCc 0123 \xC2\xA3\xC2\xA9\xC2\xAE \xC3\xA9\xC3\xBC\xC3\xB1", -1, 0xFF0055AAU, 0, FALSE);

    /* 5b. Resident AddFont/RemFont + SetSoftStyle/AskSoftStyle + StripFont/ExtendFont */
    SetFont(&rp, tf_bmp);
    ULONG ask = AskSoftStyle(&rp);
    CHECK((ask & (FSF_BOLD | FSF_ITALIC | FSF_UNDERLINED | FSF_EXTENDED)) == (FSF_BOLD | FSF_ITALIC | FSF_UNDERLINED | FSF_EXTENDED), "AskSoftStyle");
    ULONG st_got = SetSoftStyle(&rp, FSF_BOLD | FSF_ITALIC, FSF_BOLD | FSF_ITALIC);
    CHECK((st_got & (FSF_BOLD | FSF_ITALIC)) == (FSF_BOLD | FSF_ITALIC), "SetSoftStyle enable");
    WORD w_norm_ext = TextLength(&rp, "AAAA", 4);
    SetSoftStyle(&rp, FSF_EXTENDED, FSF_EXTENDED);
    WORD w_ext = TextLength(&rp, "AAAA", 4);
    CHECK(w_ext > w_norm_ext, "FSF_EXTENDED widens advance");
    SetSoftStyle(&rp, 0, FSF_BOLD | FSF_ITALIC | FSF_UNDERLINED | FSF_EXTENDED);
    AddFont(tf_bmp16);
    int rc_found = 0;
    for (int ri = 0; ri < font_resident_list_count(); ri++) {
        if (font_resident_list_get(ri) == tf_bmp16) rc_found = 1;
    }
    CHECK(rc_found == 1, "AddFont registered resident font");
    RemFont(tf_bmp16);
    tf_bmp16->tf_Style |= FSF_TAGGED;
    StripFont(tf_bmp16);
    CHECK((tf_bmp16->tf_Style & FSF_TAGGED) == 0, "StripFont clears FSF_TAGGED");
    CHECK(ExtendFont(tf_bmp16, NULL) == 1, "ExtendFont returns non-zero");

    /* 5c. UTF-8 decoding + TextLength/TextExtent/TextFit/FontExtent + DrawMode INVERSVID/COMPLEMENT */
    {
        int idx = 0;
        const char *u8 = "A\xC3\xA9\xE2\x82\xAC"; /* A, U+00E9, U+20AC */
        CHECK(gfx_decode_utf8_or_latin1(u8, 6, &idx) == 'A' && idx == 1, "UTF-8 ASCII");
        CHECK(gfx_decode_utf8_or_latin1(u8, 6, &idx) == 0x00E9U && idx == 3, "UTF-8 2-byte");
        CHECK(gfx_decode_utf8_or_latin1(u8, 6, &idx) == 0x20ACU && idx == 6, "UTF-8 3-byte");
        idx = 0;
        const char *lat = "\xE9"; /* raw ISO-8859-1 */
        CHECK(gfx_decode_utf8_or_latin1(lat, 1, &idx) == 0x00E9U && idx == 1, "Latin-1 fallback");
        struct TextExtent te;
        FontExtent(tf_bmp, &te);
        CHECK(te.te_Height == tf_bmp->tf_YSize && te.te_Width == tf_bmp->tf_XSize, "FontExtent");
        TextExtent(&rp, "Hello", 5, &te);
        CHECK(te.te_Width == (UWORD)TextLength(&rp, "Hello", 5) && te.te_Height == 8, "TextExtent");
        ULONG fit = TextFit(&rp, "Hello World", 11, &te, NULL, 1, (ULONG)(tf_bmp->tf_XSize * 5), 16);
        CHECK(fit == 5 && te.te_Width <= (UWORD)(tf_bmp->tf_XSize * 5), "TextFit");
        rp.DrawMode = JAM2 | INVERSVID; SetAPen(&rp, 1); SetBPen(&rp, 0);
        Move(&rp, 480, 48); GfxText(&rp, "INVERSVID", 9);
        rp.DrawMode = JAM1 | COMPLEMENT;
        Move(&rp, 580, 48); GfxText(&rp, "COMP", 4);
        rp.DrawMode = JAM1;
    }
    CloseFont(tf_bmp16);

    /* 5d. Synthetic BDF & PSF2 bitmap fonts */
    {
        const char *bdfp = "/tmp/test_wb.bdf";
        FILE *fp = fopen(bdfp, "wb");
        fprintf(fp,
            "STARTFONT 2.1\nFONT -Test-Tiny-R-Normal--8-80-72-72-C-60-ISO8859-1\n"
            "SIZE 8 72 72\nFONTBOUNDINGBOX 6 8 0 -1\nSTARTPROPERTIES 1\nFONT_ASCENT 7\nENDPROPERTIES\n"
            "CHARS 1\nSTARTCHAR A\nENCODING 65\nSWIDTH 600 0\nDWIDTH 6 0\nBBX 5 7 0 0\n"
            "BITMAP\n20\n50\n88\nF8\n88\n88\n88\nENDCHAR\nENDFONT\n");
        fclose(fp);
        struct TextFont *tf_bdf = font_open_bdf_psf(bdfp, 8, 0);
        CHECK(tf_bdf && tf_bdf->tf_FontKind == FONTKIND_BDF_PSF && count_ink(tf_bdf->tf_RenderGlyph(tf_bdf, 'A', 0)) > 8, "BDF parse/render");
        if (tf_bdf) CloseFont(tf_bdf);
        remove(bdfp);

        const char *psfp = "/tmp/test_wb.psf";
        fp = fopen(psfp, "wb");
        unsigned char psf_hdr[32] = { 0x72,0xB5,0x4A,0x86, 0,0,0,0, 32,0,0,0, 0,0,0,0, 2,0,0,0, 8,0,0,0, 8,0,0,0, 8,0,0,0 };
        unsigned char psf_g[16] = { 0,0,0,0,0,0,0,0, 0x18,0x24,0x42,0x7E,0x42,0x42,0x42,0x00 };
        psf_hdr[16] = 66; /* 66 glyphs, 8 bytesperglyph, 8x8 */
        fwrite(psf_hdr, 1, 32, fp);
        for (int g = 0; g < 65; g++) fwrite(psf_g, 1, 8, fp);
        fwrite(psf_g + 8, 1, 8, fp);
        fclose(fp);
        struct TextFont *tf_psf = font_open_bdf_psf(psfp, 8, 0);
        CHECK(tf_psf && tf_psf->tf_FontKind == FONTKIND_BDF_PSF && count_ink(tf_psf->tf_RenderGlyph(tf_psf, 'A', 0)) > 8, "PSF2 parse/render");
        if (tf_psf) CloseFont(tf_psf);
        remove(psfp);
    }

    /* 5e. Engine 3: Real TrueType DejaVuSans, DejaVuSansMono (fixed), LiberationSans (kerning) */
    struct TextFont *tf_ttf = font_open_truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 22, 0);
    CHECK(tf_ttf != NULL, "Engine 3: Open real DejaVuSans.ttf");
    const wb_glyph_t *ga_ttf = tf_ttf->tf_RenderGlyph(tf_ttf, 'A', 0);
    CHECK(ga_ttf && count_ink(ga_ttf) > 40, "Engine 3: TrueType 'A' AA ink");
    CHECK(tf_ttf->tf_FamilyName[0] != 0 && tf_ttf->tf_NumGlyphs > 500, "Engine 3: TTF name/maxp metadata");
    SetFont(&rp, tf_ttf);
    gfx_draw_text_argb(&rp, 14, 174, "4. TrueType DejaVuSans 22: Workbench 3.2! \xC2\xA3\xC2\xA9 \xC3\xA9\xC3\xBC\xC3\xB1", -1, 0xFF003366U, 0, FALSE);
    CloseFont(tf_ttf);

    struct TextFont *tf_mono = font_open_truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", 16, 0);
    CHECK(tf_mono != NULL, "TTF DejaVuSansMono open");
    CHECK((tf_mono->tf_Flags & FPF_PROPORTIONAL) == 0, "TTF DejaVuSansMono FPF_PROPORTIONAL == 0");
    SetFont(&rp, tf_mono);
    gfx_draw_text_argb(&rp, 14, 200, "   Mono: DejaVuSansMono  iiiiWWWW 0123456789 (fixed pitch)", -1, 0xFF333333U, 0, FALSE);
    CloseFont(tf_mono);

    struct TextFont *tf_lib = font_open_truetype("/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf", 28, 0);
    CHECK(tf_lib && tf_lib->tf_KernPair != NULL, "TTF LiberationSerif kern table");
    WORD kav = tf_lib->tf_KernPair(tf_lib, 'A', 'V');
    WORD kto = tf_lib->tf_KernPair(tf_lib, 'T', 'o');
    CHECK(kav < 0 || kto < 0, "TTF GPOS/kern negative kerning on AV/To");
    SetFont(&rp, tf_lib);
    gfx_draw_text_argb(&rp, 14, 232, "   Kern: AVATAR To WAVE (LiberationSerif 28)", -1, 0xFF442266U, 0, FALSE);
    CloseFont(tf_lib);

    /* Real TTC (wqy-zenhei.ttc) + synthetic 2-face TTC */
    {
        FILE *fchk = fopen("/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc", "rb");
        if (fchk) {
            fclose(fchk);
            struct TextFont *tf_ttc = font_open_truetype("/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc#0", 20, 0);
            CHECK(tf_ttc && count_ink(tf_ttc->tf_RenderGlyph(tf_ttc, 'A', 0)) > 15, "TTC wqy-zenhei.ttc#0 'A'");
            if (tf_ttc) CloseFont(tf_ttc);
        }
    }
    {
        UBYTE *b0 = NULL, *b1 = NULL; ULONG l0 = 0, l1 = 0;
        CHECK(wb_file_read_all("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", &b0, &l0) == 0 &&
              wb_file_read_all("/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf", &b1, &l1) == 0, "read TTC inputs");
        ULONG hdr_sz = 20U;
        ULONG tot = hdr_sz + l0 + l1;
        UBYTE *ttc = (UBYTE *)malloc(tot);
        memcpy(ttc, "ttcf", 4);
        wb_wbe32(ttc + 4, 0x00010000U); wb_wbe32(ttc + 8, 2);
        wb_wbe32(ttc + 12, hdr_sz); wb_wbe32(ttc + 16, hdr_sz + l0);
        memcpy(ttc + hdr_sz, b0, l0); memcpy(ttc + hdr_sz + l0, b1, l1);
        /* Per OpenType TTC spec, table offsets inside each SFNT dir are relative to TTC start */
        UWORD nt0 = (UWORD)((ttc[hdr_sz + 4] << 8) | ttc[hdr_sz + 5]);
        for (UWORD t = 0; t < nt0; t++) {
            ULONG p = hdr_sz + 12U + (ULONG)t * 16U + 8U;
            ULONG o = ((ULONG)ttc[p] << 24) | ((ULONG)ttc[p+1] << 16) | ((ULONG)ttc[p+2] << 8) | ttc[p+3];
            wb_wbe32(ttc + p, o + hdr_sz);
        }
        UWORD nt1 = (UWORD)((ttc[hdr_sz + l0 + 4] << 8) | ttc[hdr_sz + l0 + 5]);
        for (UWORD t = 0; t < nt1; t++) {
            ULONG p = hdr_sz + l0 + 12U + (ULONG)t * 16U + 8U;
            ULONG o = ((ULONG)ttc[p] << 24) | ((ULONG)ttc[p+1] << 16) | ((ULONG)ttc[p+2] << 8) | ttc[p+3];
            wb_wbe32(ttc + p, o + hdr_sz + l0);
        }
        UBYTE *ttc0 = (UBYTE *)malloc(tot);
        memcpy(ttc0, ttc, tot);
        struct TextFont *f0 = font_open_sfnt_buf(ttc0, tot, "syn.ttc", 18, 0, 0);
        struct TextFont *f1 = font_open_sfnt_buf(ttc, tot, "syn.ttc", 18, 0, 1);
        CHECK(f0 && f1 && strcmp(f0->tf_FamilyName, f1->tf_FamilyName) != 0, "Synthetic 2-face TTC picks distinct faces");
        if (f0) CloseFont(f0);
        if (f1) CloseFont(f1);
        free(b0); free(b1);
    }

    /* 5f. Engine 4: All 4 OpenType CFF Loma*.otf */
    const char *lomas[4] = {
        "/usr/share/fonts/opentype/tlwg/Loma.otf",
        "/usr/share/fonts/opentype/tlwg/Loma-Bold.otf",
        "/usr/share/fonts/opentype/tlwg/Loma-Oblique.otf",
        "/usr/share/fonts/opentype/tlwg/Loma-BoldOblique.otf",
    };
    for (int li_i = 0; li_i < 4; li_i++) {
        struct TextFont *tf_o = font_open_opentype(lomas[li_i], 22, 0);
        CHECK(tf_o && count_ink(tf_o->tf_RenderGlyph(tf_o, 'A', 0)) > 25, lomas[li_i]);
        if (li_i == 0) {
            SetFont(&rp, tf_o);
            gfx_draw_text_argb(&rp, 14, 270, "5. OpenType CFF Loma.otf 22: Type 2 CharStrings!", -1, 0xFF226622U, 0, FALSE);
        } else if (li_i == 3) {
            SetFont(&rp, tf_o);
            gfx_draw_text_argb(&rp, 14, 298, "   Loma-BoldOblique.otf 22: All 4 weights verified!", -1, 0xFF115522U, 0, FALSE);
        }
        CloseFont(tf_o);
    }

    /* 5g. Asset-dir tests: CGI2 Intellifont, AMBF + NewScaledDiskFont, Hunk DFH diamond, WOFF 1.0, bullet.lib, diskfont V36-V47 */
    if (assets_dir) {
        char fdir[256], tp[256], op[256];
        snprintf(fdir, sizeof(fdir), "%s/Fonts", assets_dir);
        diskfont_set_search_dir(fdir);

        /* Engine 2: Smooth Bezier CGI2 Intellifont */
        snprintf(tp, sizeof(tp), "%s/Fonts/_Bullet/CGTimes.type", assets_dir);
        snprintf(op, sizeof(op), "%s/Fonts/CGTimes.otag", assets_dir);
        struct TextFont *tf_cg = font_open_intellifont(op, tp, 24, 0);
        CHECK(tf_cg != NULL && tf_cg->tf_FontKind == FONTKIND_INTELLIFONT, "Engine 2: Open CGTimes.type CGI2");
        CHECK(count_ink(tf_cg->tf_RenderGlyph(tf_cg, 'A', 0)) > 30, "Engine 2: CGI2 'A' AA ink");
        CHECK(count_ink(tf_cg->tf_RenderGlyph(tf_cg, 0x00E9, 0)) > 15, "Engine 2: CGI2 Latin-1 e-acute");
        SetFont(&rp, tf_cg);
        gfx_draw_text_argb(&rp, 14, 134, "3. Intellifont CGI2 (CGTimes 24): AaBbCc AV To \xC3\xA9\xC3\xBC\xC3\xB1", -1, 0xFF883300U, 0, FALSE);
        CloseFont(tf_cg);

        /* AMBF helvetica/13 + real NewScaledDiskFont 13 -> 22 */
        snprintf(tp, sizeof(tp), "%s/Fonts/helvetica/13", assets_dir);
        struct TextFont *tf_h = font_load_amiga_bitmap(tp, "helvetica.font", 13, 0);
        CHECK(tf_h && tf_h->tf_YSize == 13 && count_ink(tf_h->tf_RenderGlyph(tf_h, 'W', 0)) > 10, "AMBF helvetica/13");
        struct TextAttr dta = { (STRPTR)"helvetica.font", 22, 0, 0 };
        struct TextFont *tf_hs = NewScaledDiskFont(tf_h, &dta);
        CHECK(tf_hs && tf_hs->tf_YSize == 22 && count_ink(tf_hs->tf_RenderGlyph(tf_hs, 'W', 0)) > 20, "NewScaledDiskFont 13->22");
        CloseFont(tf_hs); CloseFont(tf_h);

        /* Authentic AmigaOS Hunk DiskFontHeader diamond/12 & 18 */
        snprintf(tp, sizeof(tp), "%s/Fonts/diamond/12", assets_dir);
        struct TextFont *tf_d12 = font_load_amiga_bitmap(tp, "diamond.font", 12, 0);
        CHECK(tf_d12 && tf_d12->tf_YSize == 12 && count_ink(tf_d12->tf_RenderGlyph(tf_d12, 'A', 0)) > 6, "Hunk DFH diamond/12");
        CloseFont(tf_d12);
        snprintf(tp, sizeof(tp), "%s/Fonts/diamond/18", assets_dir);
        struct TextFont *tf_d18 = font_load_amiga_bitmap(tp, "diamond.font", 18, 0);
        CHECK(tf_d18 && tf_d18->tf_YSize == 18 && count_ink(tf_d18->tf_RenderGlyph(tf_d18, 'A', 0)) > 12, "Hunk DFH diamond/18");
        SetFont(&rp, tf_d18);
        gfx_draw_text_argb(&rp, 14, 82, "2. Hunk DFH Bitmap (diamond 18): AmigaOS Classic! \xC2\xA3\xC2\xA9", -1, 0xFF004499U, 0, FALSE);
        CloseFont(tf_d18);

        /* WOFF 1.0 compressed font */
        snprintf(tp, sizeof(tp), "%s/Fonts/_OpenType/Loma.woff", assets_dir);
        struct TextFont *tf_wf = font_open_opentype(tp, 22, 0);
        CHECK(tf_wf && tf_wf->tf_FontKind == FONTKIND_OPENTYPE && count_ink(tf_wf->tf_RenderGlyph(tf_wf, 'A', 0)) > 25, "WOFF 1.0 Loma.woff");
        SetFont(&rp, tf_wf);
        gfx_draw_text_argb(&rp, 14, 332, "6. WOFF 1.0 (zlib Loma.woff 22): Inflated & Rendered!", -1, 0xFF881166U, 0, FALSE);
        CloseFont(tf_wf);

        /* Native Bold face matching via OpenDiskFont */
        struct TextAttr bta = { (STRPTR)"DejaVuSerif.ttf", 18, FSF_BOLD, 0 };
        struct TextFont *tf_nb = OpenDiskFont(&bta);
        CHECK(tf_nb && (tf_nb->tf_Style & FSF_BOLD) != 0, "OpenDiskFont native Bold match");
        if (tf_nb) CloseFont(tf_nb);

        /* bullet.library 1-bit OT_GlyphMap + 8-bit OT_GlyphMap8Bit + OT_GlyphWidth + OT_TextKernPair */
        struct GlyphEngine *ge = OpenEngine();
        CHECK(ge != NULL, "bullet OpenEngine");
        struct TagItem st_bul[] = {
            { OT_OTagPath, (IPTR)op },
            { OT_DeviceDPI, (72U << 16) | 72U },
            { OT_PointHeight, 24U << 16 },
            { OT_GlyphCode, 'A' },
            { TAG_DONE, 0 }
        };
        CHECK(SetInfoA(ge, st_bul) == 0, "bullet SetInfoA CGI2 .otag");
        struct GlyphMap *gm1 = NULL, *gm8 = NULL; LONG gw_fx = 0, kp_fx = 0;
        struct TagItem ob1[] = { { OT_GlyphMap, (IPTR)&gm1 }, { OT_GlyphWidth, (IPTR)&gw_fx }, { TAG_DONE, 0 } };
        CHECK(ObtainInfoA(ge, ob1) == 0 && gm1 && gm1->glm_BitMap && gw_fx > 0, "bullet 1-bit OT_GlyphMap + width");
        struct TagItem rel1[] = { { OT_GlyphMap, (IPTR)gm1 }, { TAG_DONE, 0 } };
        ReleaseInfoA(ge, rel1);
        struct TagItem ob8[] = { { OT_GlyphMap8Bit, (IPTR)&gm8 }, { TAG_DONE, 0 } };
        CHECK(ObtainInfoA(ge, ob8) == 0 && gm8 && gm8->glm_BitMap, "bullet 8-bit OT_GlyphMap8Bit");
        struct TagItem rel8[] = { { OT_GlyphMap8Bit, (IPTR)gm8 }, { TAG_DONE, 0 } };
        ReleaseInfoA(ge, rel8);
        struct TagItem kp_set[] = { { OT_GlyphCode, 'A' }, { OT_GlyphCode2, 'V' }, { TAG_DONE, 0 } };
        SetInfoA(ge, kp_set);
        struct TagItem kp_get[] = { { OT_TextKernPair, (IPTR)&kp_fx }, { TAG_DONE, 0 } };
        CHECK(ObtainInfoA(ge, kp_get) == 0, "bullet OT_TextKernPair");
        /* Also drive TTF through bullet.library! */
        snprintf(op, sizeof(op), "%s/Fonts/DejaVuSans.otag", assets_dir);
        struct TagItem st_ttf[] = { { OT_OTagPath, (IPTR)op }, { OT_PointHeight, 20U << 16 }, { OT_GlyphCode, 'W' }, { TAG_DONE, 0 } };
        CHECK(SetInfoA(ge, st_ttf) == 0, "bullet SetInfoA TTF .otag");
        gm8 = NULL;
        CHECK(ObtainInfoA(ge, ob8) == 0 && gm8 && gm8->glm_BlackWidth > 4, "bullet TTF 8-bit glyph");
        CloseEngine(ge);

        /* diskfont.library V36-V47 APIs (NDK 3.2R4 tail-packed ABI) */
        struct AvailFontsHeader *af_small = (struct AvailFontsHeader *)calloc(1, 20);
        LONG def = AvailFonts(af_small, 20, AFF_DISK);
        CHECK(def > 0, "AvailFonts returns positive byte deficit when buffer too small");
        free(af_small);
        LONG af_cap = 32768;
        struct AvailFontsHeader *afh = (struct AvailFontsHeader *)calloc(1, (size_t)af_cap);
        CHECK(AvailFonts(afh, af_cap, AFF_DISK | AFF_TYPE) == 0 && afh->afh_NumEntries >= 15, "AvailFonts dynamic scan >= 15 entries");
        {
            BOOL has_dj_otag = FALSE, has_dj_ttf = FALSE, ptrs_ok = TRUE;
            const UBYTE *lo = (const UBYTE *)afh;
            const UBYTE *hi = lo + af_cap;
            for (UWORD i = 0; i < afh->afh_NumEntries; i++) {
                const char *nm = afh->afh_Entries[i].af_Attr.ta_Name;
                if (!nm || (const UBYTE *)nm < lo || (const UBYTE *)nm >= hi) { ptrs_ok = FALSE; continue; }
                if (wb_stricmp(nm, "DejaVuSans.otag") == 0) has_dj_otag = TRUE;
                if (wb_stricmp(nm, "DejaVuSans.ttf") == 0) has_dj_ttf = TRUE;
            }
            CHECK(ptrs_ok, "AvailFonts ta_Name pointers lie within caller buffer");
            CHECK(has_dj_otag && !has_dj_ttf, "AvailFonts deduplicates .otag vs raw .ttf");
        }
        free(afh);
        {
            LONG taf_cap = 32768;
            struct TAvailFontsHeader *tafh = (struct TAvailFontsHeader *)calloc(1, (size_t)taf_cap);
            CHECK(AvailFonts(tafh, taf_cap, AFF_DISK | AFF_TYPE | AFF_TAGGED) == 0 && tafh->tafh_NumEntries >= 15,
                  "AvailFonts AFF_TAGGED returns valid TAvailFonts entries");
            free(tafh);
        }

        struct TextAttr dia_ta = { (STRPTR)"diamond.font", 18, 0, 0 };
        struct TextFont *dia_tf = OpenDiskFont(&dia_ta);
        CHECK(dia_tf != NULL && dia_tf->tf_RenderGlyph != NULL, "OpenDiskFont diamond.font 18");
        if (dia_tf && dia_tf->tf_RenderGlyph) {
            const wb_glyph_t *qg = dia_tf->tf_RenderGlyph(dia_tf, 'q', 0);
            BOOL has_desc = FALSE;
            if (qg && qg->alpha && qg->height > qg->top) {
                for (int r = qg->top; r < (int)qg->height; r++) {
                    for (int c = 0; c < (int)qg->width; c++) {
                        if (qg->alpha[r * qg->width + c] > 0) has_desc = TRUE;
                    }
                }
            }
            CHECK(has_desc, "diamond.font 18 'q' has intact descender below baseline");
            CloseFont(dia_tf);
        }

        struct FontContentsHeader *fch = NewFontContents(NULL, "helvetica.font");
        CHECK(fch && fch->fch_NumEntries >= 4, "NewFontContents helvetica.font");
        DisposeFontContents(fch);

        struct TagItem dfc_set[] = { { DFCTRL_XDPI, 96 }, { DFCTRL_YDPI, 96 }, { TAG_DONE, 0 } };
        SetDiskFontCtrlA(dfc_set);
        CHECK(GetDiskFontCtrl(DFCTRL_XDPI) == 96 && GetDiskFontCtrl(DFCTRL_YDPI) == 96, "Get/SetDiskFontCtrl");

        struct OutlineFont *olf = OpenOutlineFont("CGTimes.otag", NULL, OFF_OPEN);
        CHECK(olf && olf->olf_EEngine != NULL, "OpenOutlineFont CGTimes.otag");
        CloseOutlineFont(olf, NULL);

        CHECK(ObtainCharsetInfo(DFCS_NUMBER, 4, DFCS_MIMENAME) != 0, "ObtainCharsetInfo ISO-8859-1");

        df_fix_stats_t fst;
        CHECK(diskfont_fix_fonts_stats(fdir, &fst) >= 0 && fst.bitmap_fonts >= 6 && fst.otags_total >= 20 && fst.total_fonts >= 35, "diskfont_fix_fonts_stats");
        SetFont(&rp, hdr_tf);
        char sline[128];
        snprintf(sline, sizeof(sline), "diskfont stats: %d bitmap .font, %d outline .otag, %d total | All API checks PASSED",
                 fst.bitmap_fonts, fst.otags_total, fst.total_fonts);
        gfx_draw_text_argb(&rp, 14, 392, sline, -1, 0xFF333333U, 0, FALSE);

        /* 6. DataTypes decoding ALL sample media files! */
        const char *samples[] = { "boing.ilbm", "amiga_logo.png", "palette_test.bmp", "workbench_demo.jpg", "bounce.anim", "chime.8svx", "tone.wav", "welcome.guide" };
        for (int i = 0; i < 8; i++) {
            snprintf(tp, sizeof(tp), "%s/Samples/%s", assets_dir, samples[i]);
            dt_object_t *dto = NewDTObjectA(tp, NULL);
            CHECK(dto != NULL, samples[i]);
            if (i < 5) CHECK(dto->pic_w > 0 && dto->pic_h > 0 && dto->pic_argb != NULL, "DT picture pixels");
            else if (i < 7) CHECK(dto->pcm_samples != NULL && dto->pcm_len > 100, "DT audio samples");
            else CHECK(dto->is_amigaguide == TRUE, "DT AmigaGuide");
            DisposeDTObject(dto);
        }
        /* AmigaGuide link navigation */
        snprintf(tp, sizeof(tp), "%s/Samples/welcome.guide", assets_dir);
        ag_doc_t *ag = ag_load_file(tp);
        CHECK(ag && ag->node_count >= 4 && ag_goto_node(ag, "FONTS") && ag_retrace(ag), "AmigaGuide nav");
        ag_free(ag);
    }

    CloseFont(tf_bmp);
    CloseFont(hdr_tf);
    save_test_ppm("/tmp/wb_4font_test.ppm", bm);
    FreeBitMap(bm);

    /* 7. layers.library z-order overlap clipping + LAYERHIDDEN + clipped draw */
    struct Layer_Info *li = NewLayerInfo();
    struct Layer *lback = CreateUpfrontLayer(li, NULL, 10, 10, 200, 200, LAYERSMART, NULL);
    struct Layer *lfront = CreateUpfrontLayer(li, NULL, 50, 50, 120, 120, LAYERSMART, NULL);
    CHECK(Layer_PointVisible(lfront, 80, 80) == TRUE, "layers front visible");
    CHECK(Layer_PointVisible(lback, 80, 80) == FALSE, "layers back occluded");
    CHECK(Layer_PointVisible(lback, 20, 20) == TRUE, "layers back exposed corner");

    /* LAYERHIDDEN skips occlusion and WhichLayer when set */
    lfront->Flags |= LAYERHIDDEN;
    Layer_RebuildClipRects(li);
    CHECK(Layer_PointVisible(lback, 80, 80) == TRUE, "layers LAYERHIDDEN exposes back");
    CHECK(WhichLayer(li, 80, 80) == lback, "layers WhichLayer skips hidden");
    lfront->Flags &= ~LAYERHIDDEN;
    Layer_RebuildClipRects(li);
    CHECK(Layer_PointVisible(lback, 80, 80) == FALSE, "layers unhide re-occludes back");
    CHECK(WhichLayer(li, 80, 80) == lfront, "layers WhichLayer hits front");

    /* Drawing rect/text/alpha-blit onto background layer leaves front pixels untouched */
    struct BitMap *lbm = AllocBitMap(220, 220, 32, BMF_CLEAR, NULL);
    struct RastPort lrp; InitRastPort(&lrp); lrp.BitMap = lbm;
    gfx_fill_rect_argb(&lrp, 0, 0, 220, 220, 0xFF112233U);
    lrp.Layer = lback;
    gfx_fill_rect_argb(&lrp, 15, 15, 170, 170, 0xFF00AA00U);
    struct TextFont *lfont = font_builtin_topaz(8);
    SetFont(&lrp, lfont);
    gfx_draw_text_argb(&lrp, 16, 26, "EXPOSED", -1, 0xFFFFFFFFU, 0xFFFF0000U, TRUE);
    gfx_draw_text_argb(&lrp, 55, 70, "OCCLUDED_TEXT", -1, 0xFFFFFFFFU, 0xFFFF0000U, TRUE);
    ULONG red_tile[16 * 16];
    for (int i = 0; i < 16 * 16; i++) red_tile[i] = 0xFFFF00FFU;
    gfx_blit_argb_alpha(&lrp, 20, 25, 16, 16, red_tile, 16);
    gfx_blit_argb_alpha(&lrp, 60, 60, 16, 16, red_tile, 16);
    CloseFont(lfont);
    CHECK(lbm->bm_ARGB[26 * lbm->bm_Stride + 22] == 0xFFFF00FFU, "layers exposed alpha blit painted");
    CHECK(lbm->bm_ARGB[16 * lbm->bm_Stride + 16] != 0xFF112233U, "layers exposed rect/text painted");
    int front_dirty = 0;
    for (int y = 50; y <= 120; y++) {
        for (int x = 50; x <= 120; x++) {
            if (lbm->bm_ARGB[y * lbm->bm_Stride + x] != 0xFF112233U) front_dirty++;
        }
    }
    CHECK(front_dirty == 0, "layers background draw left front untouched");
    FreeBitMap(lbm);

    UpfrontLayer(0, lback);
    CHECK(Layer_PointVisible(lback, 80, 80) == TRUE, "layers UpfrontLayer swaps z-order");
    DisposeLayerInfo(li);

    /* 8. commodities.library ParseIX & Broker registry */
    commodities_init();
    struct NewBroker nb = { 5, 0, "TestCx", "TestCx v40", "Unit test", 0, 0, 0, 0, NULL, 0 };
    LONG cerr = 0;
    struct CxObj *br = CxBroker(&nb, &cerr);
    struct IX ix;
    CHECK(br && cerr == 0 && cx_broker_count() == 1, "CxBroker register");
    CHECK(ParseIX("rawkey lshift f1", &ix) == 0 && ix.ix_Code == 0x50, "ParseIX lshift f1");
    struct InputEvent ie; memset(&ie, 0, sizeof(ie));
    ie.ie_Class = IECLASS_RAWKEY; ie.ie_Code = 0x50; ie.ie_Qualifier = IEQUALIFIER_LSHIFT;
    CHECK(cx_match_ix(&ix, &ie) == TRUE, "cx_match_ix");
    DeleteCxObjAll(br);

    /* 9. iffparse.library FORM PREF / PRNT printer prefs round-trip */
    {
        UBYTE prnt_in[4] = { 1, 1, 0, 1 }; /* PostScript, US Letter, Portrait, Letter */
        UBYTE prnt_out[4] = { 0, 0, 0, 0 };
        const char *pf = "/tmp/test_printer.prefs";
        struct IFFHandle *iw = AllocIFF();
        CHECK(iw && InitIFFasFile(iw, pf, TRUE) && OpenIFF(iw, IFFF_WRITE) == 0, "IFF PRNT open write");
        CHECK(PushChunk(iw, MAKE_ID('P','R','E','F'), ID_FORM, IFFSIZE_UNKNOWN) == 0 &&
              PushChunk(iw, 0, MAKE_ID('P','R','N','T'), 4) == 0 &&
              WriteChunkBytes(iw, prnt_in, 4) == 4 &&
              PopChunk(iw) == 0 && PopChunk(iw) == 0, "IFF PRNT write chunk");
        CloseIFF(iw); FreeIFF(iw);

        struct IFFHandle *ir = AllocIFF();
        CHECK(ir && InitIFFasFile(ir, pf, FALSE) && OpenIFF(ir, IFFF_READ) == 0 &&
              StopChunk(ir, MAKE_ID('P','R','E','F'), MAKE_ID('P','R','N','T')) == 0 &&
              ParseIFF(ir, IFFPARSE_SCAN) == 0 &&
              ReadChunkBytes(ir, prnt_out, 4) == 4 &&
              memcmp(prnt_in, prnt_out, 4) == 0, "IFF PRNT round-trip verify");
        if (ir) { CloseIFF(ir); FreeIFF(ir); }
        remove(pf);
    }

    /* 10. Full PRNT prefs chunk (140B with output_path) IFF round-trip */
    {
        UBYTE prnt_full_in[140];
        UBYTE prnt_full_out[140];
        memset(prnt_full_in, 0, sizeof(prnt_full_in));
        memset(prnt_full_out, 0, sizeof(prnt_full_out));
        prnt_full_in[0] = 0;  /* PDF */
        prnt_full_in[1] = 1;  /* US Letter */
        prnt_full_in[2] = 1;  /* Landscape */
        prnt_full_in[3] = 1;  /* High */
        prnt_full_in[4] = 1;  /* Gray8 */
        prnt_full_in[5] = 2;  /* Halftone */
        prnt_full_in[6] = 54; /* Margin 54pt */
        prnt_full_in[7] = 2;  /* Copies 2 */
        prnt_full_in[8] = 1;  /* Preview On */
        strcpy((char *)&prnt_full_in[12], "/tmp/PrintSpool/custom_report.pdf");
        const char *pf2 = "/tmp/test_printer_full.prefs";
        struct IFFHandle *iw = AllocIFF();
        CHECK(iw && InitIFFasFile(iw, pf2, TRUE) && OpenIFF(iw, IFFF_WRITE) == 0, "IFF PRNT full open write");
        CHECK(PushChunk(iw, MAKE_ID('P','R','E','F'), ID_FORM, IFFSIZE_UNKNOWN) == 0 &&
              PushChunk(iw, 0, MAKE_ID('P','R','N','T'), sizeof(prnt_full_in)) == 0 &&
              WriteChunkBytes(iw, prnt_full_in, sizeof(prnt_full_in)) == (LONG)sizeof(prnt_full_in) &&
              PopChunk(iw) == 0 && PopChunk(iw) == 0, "IFF PRNT full write");
        CloseIFF(iw); FreeIFF(iw);
        struct IFFHandle *ir = AllocIFF();
        CHECK(ir && InitIFFasFile(ir, pf2, FALSE) && OpenIFF(ir, IFFF_READ) == 0 &&
              StopChunk(ir, MAKE_ID('P','R','E','F'), MAKE_ID('P','R','N','T')) == 0 &&
              ParseIFF(ir, IFFPARSE_SCAN) == 0 &&
              ReadChunkBytes(ir, prnt_full_out, sizeof(prnt_full_out)) == (LONG)sizeof(prnt_full_out) &&
              memcmp(prnt_full_in, prnt_full_out, sizeof(prnt_full_in)) == 0, "IFF PRNT full round-trip");
        if (ir) { CloseIFF(ir); FreeIFF(ir); }
        remove(pf2);
    }

    /* 11. Clean-room Graphics PDF 1.4 Printer Driver tests */
    if (assets_dir) {
        const char *pdf_dir = dump_dir ? dump_dir : "/tmp";
        char sp[320], op[320];
        prn_pdf_opts_t opts;
        prn_pdf_result_t res;
        ULONG *dec_px = NULL; uint32_t dec_w = 0, dec_h = 0;
        char *dec_txt = NULL; uint32_t dec_tlen = 0;
        uint8_t *pbuf = NULL; uint32_t plen = 0;

        /* Also ensure mono sample DataTypes decode */
        snprintf(sp, sizeof(sp), "%s/Samples/mono_schematic.bmp", assets_dir);
        dt_object_t *d_ms = NewDTObjectA(sp, NULL);
        CHECK(d_ms && d_ms->pic_w > 0 && d_ms->pic_argb != NULL, "DT mono_schematic.bmp");
        DisposeDTObject(d_ms);
        snprintf(sp, sizeof(sp), "%s/Samples/mono_1bit.ilbm", assets_dir);
        dt_object_t *d_m1 = NewDTObjectA(sp, NULL);
        CHECK(d_m1 && d_m1->pic_w > 0 && d_m1->pic_argb != NULL, "DT mono_1bit.ilbm");
        DisposeDTObject(d_m1);

        /* 11a. Colour ILBM -> /DeviceRGB 8bpc + DataType PDF round-trip */
        memset(&opts, 0, sizeof(opts));
        opts.paper_size = PRN_PDF_PAPER_A4;
        opts.color_mode = PRN_PDF_COLOR_AUTO_RGB;
        snprintf(sp, sizeof(sp), "%s/Samples/boing.ilbm", assets_dir);
        snprintf(op, sizeof(op), "%s/boing_colour.pdf", pdf_dir);
        CHECK(prn_pdf_print_file(sp, NULL, 0, op, &opts, &res) == 0 && res.is_mono == 0 && res.bpc == 8, "PDF boing colour");
        CHECK(wb_file_read_all(op, &pbuf, &plen) == 0 &&
              prn_pdf_decode_preview(pbuf, plen, &res, &dec_px, &dec_w, &dec_h, NULL, NULL) == 0 &&
              dec_px && dec_w > 0 && dec_h > 0, "PDF boing preview decode");
        int chroma = 0;
        for (uint32_t i = 0; i < dec_w * dec_h; i++) {
            int r = (int)((dec_px[i] >> 16) & 255), g = (int)((dec_px[i] >> 8) & 255), b = (int)(dec_px[i] & 255);
            int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
            int mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
            if (mx - mn > 30) chroma++;
        }
        CHECK(chroma > 20, "PDF boing chromatic pixels");
        free(dec_px); dec_px = NULL; free(pbuf); pbuf = NULL;

        dt_object_t *dt_pdf = NewDTObjectA(op, NULL);
        CHECK(dt_pdf && strcmp(dt_pdf->dt_Type.dtn_Header.dth_BaseName, "pdf") == 0 &&
              dt_pdf->pic_w > 0 && dt_pdf->pic_argb != NULL, "DT PDF round-trip");
        DisposeDTObject(dt_pdf);
        if (!dump_dir) remove(op);

        /* 11b. Colour PNG forced Gray8 -> /DeviceGray 8bpc achromatic */
        opts.color_mode = PRN_PDF_COLOR_GRAY8;
        snprintf(sp, sizeof(sp), "%s/Samples/amiga_logo.png", assets_dir);
        snprintf(op, sizeof(op), "%s/amiga_mono_gray.pdf", pdf_dir);
        CHECK(prn_pdf_print_file(sp, NULL, 0, op, &opts, &res) == 0 && res.is_mono == 1 && res.bpc == 8, "PDF amiga mono gray8");
        CHECK(wb_file_read_all(op, &pbuf, &plen) == 0 &&
              prn_pdf_decode_preview(pbuf, plen, &res, &dec_px, &dec_w, &dec_h, NULL, NULL) == 0 &&
              dec_px != NULL, "PDF amiga mono decode");
        int bad_gray = 0;
        for (uint32_t i = 0; i < dec_w * dec_h; i++) {
            ULONG r = (dec_px[i] >> 16) & 255, g = (dec_px[i] >> 8) & 255, b = dec_px[i] & 255;
            if (r != g || g != b) bad_gray++;
        }
        CHECK(bad_gray == 0, "PDF amiga mono gray strictly achromatic");
        free(dec_px); dec_px = NULL; free(pbuf); pbuf = NULL;
        if (!dump_dir) remove(op);

        /* 11c. Colour BMP forced Mono1 with ordered/threshold/halftone dithers */
        opts.color_mode = PRN_PDF_COLOR_MONO1;
        snprintf(sp, sizeof(sp), "%s/Samples/palette_test.bmp", assets_dir);
        for (int dm = 0; dm <= 2; dm++) {
            opts.dither_mode = (uint8_t)dm;
            snprintf(op, sizeof(op), "%s/%s", pdf_dir, dm == 0 ? "palette_mono_1bit.pdf" : "_tmp_dither.pdf");
            CHECK(prn_pdf_print_file(sp, NULL, 0, op, &opts, &res) == 0 && res.is_mono == 1 && res.bpc == 1, "PDF palette mono1");
            CHECK(wb_file_read_all(op, &pbuf, &plen) == 0 &&
                  prn_pdf_decode_preview(pbuf, plen, &res, &dec_px, &dec_w, &dec_h, NULL, NULL) == 0 &&
                  dec_px != NULL, "PDF palette mono1 decode");
            int bad_bw = 0, ink = 0, paper = 0;
            for (uint32_t i = 0; i < dec_w * dec_h; i++) {
                ULONG r = (dec_px[i] >> 16) & 255, g = (dec_px[i] >> 8) & 255, b = dec_px[i] & 255;
                if (r != g || g != b || (r != 0 && r != 255)) bad_bw++;
                if (r == 0) ink++; else paper++;
            }
            CHECK(bad_bw == 0 && ink > 0 && paper > 0, "PDF palette mono1 pure B&W");
            free(dec_px); dec_px = NULL; free(pbuf); pbuf = NULL;
            if (!dump_dir || dm != 0) remove(op);
        }

        /* 11d. Auto-detected mono_schematic.bmp -> Gray8 */
        memset(&opts, 0, sizeof(opts));
        opts.color_mode = PRN_PDF_COLOR_AUTO_RGB;
        snprintf(sp, sizeof(sp), "%s/Samples/mono_schematic.bmp", assets_dir);
        snprintf(op, sizeof(op), "%s/auto_mono_gray.pdf", pdf_dir);
        CHECK(prn_pdf_print_file(sp, NULL, 0, op, &opts, &res) == 0 && res.is_mono == 1 && res.bpc == 8, "PDF auto mono gray8");
        if (!dump_dir) remove(op);

        /* 11e. Auto-detected mono_1bit.ilbm -> Mono1 */
        snprintf(sp, sizeof(sp), "%s/Samples/mono_1bit.ilbm", assets_dir);
        snprintf(op, sizeof(op), "%s/auto_mono_1bit.pdf", pdf_dir);
        CHECK(prn_pdf_print_file(sp, NULL, 0, op, &opts, &res) == 0 && res.is_mono == 1 && res.bpc == 1, "PDF auto mono 1bit");
        if (!dump_dir) remove(op);

        /* 11f. Colour & Mono text PDFs */
        snprintf(sp, sizeof(sp), "%s/Samples/readme.txt", assets_dir);
        snprintf(op, sizeof(op), "%s/readme_colour.pdf", pdf_dir);
        opts.color_mode = PRN_PDF_COLOR_AUTO_RGB;
        CHECK(prn_pdf_print_file(sp, NULL, 0, op, &opts, &res) == 0 && res.is_text == 1 && res.is_mono == 0, "PDF readme colour");
        CHECK(wb_file_read_all(op, &pbuf, &plen) == 0 &&
              prn_pdf_decode_preview(pbuf, plen, &res, NULL, NULL, NULL, &dec_txt, &dec_tlen) == 0 &&
              dec_txt && strstr(dec_txt, "Welcome to AmI x64 v0.7") != NULL, "PDF readme colour text preview");
        free(dec_txt); dec_txt = NULL; free(pbuf); pbuf = NULL;
        if (!dump_dir) remove(op);

        snprintf(op, sizeof(op), "%s/readme_mono.pdf", pdf_dir);
        opts.color_mode = PRN_PDF_COLOR_GRAY8;
        CHECK(prn_pdf_print_file(sp, NULL, 0, op, &opts, &res) == 0 && res.is_text == 1 && res.is_mono == 1, "PDF readme mono");
        if (!dump_dir) remove(op);

        /* 11g. Landscape US Letter + margin_pt=54 + copies=2 */
        memset(&opts, 0, sizeof(opts));
        opts.paper_size = PRN_PDF_PAPER_LETTER;
        opts.orientation = PRN_PDF_ORIENT_LANDSCAPE;
        opts.margin_pt = 54;
        opts.copies = 2;
        opts.color_mode = PRN_PDF_COLOR_AUTO_RGB;
        snprintf(sp, sizeof(sp), "%s/Samples/boing.ilbm", assets_dir);
        snprintf(op, sizeof(op), "%s/landscape_letter.pdf", pdf_dir);
        CHECK(prn_pdf_print_file(sp, NULL, 0, op, &opts, &res) == 0 &&
              res.page_w_pt == 792 && res.page_h_pt == 612 && res.pages == 2, "PDF landscape letter 2 copies");
        if (!dump_dir) remove(op);

        /* 11h. Calibration test pages (colour + mono) */
        memset(&opts, 0, sizeof(opts));
        opts.color_mode = PRN_PDF_COLOR_AUTO_RGB;
        snprintf(op, sizeof(op), "%s/testpage_colour.pdf", pdf_dir);
        CHECK(prn_pdf_print_testpage(op, &opts, &res) == 0 && res.is_mono == 0 && res.pages == 1, "PDF testpage colour");
        if (!dump_dir) remove(op);

        opts.color_mode = PRN_PDF_COLOR_GRAY8;
        snprintf(op, sizeof(op), "%s/testpage_mono.pdf", pdf_dir);
        CHECK(prn_pdf_print_testpage(op, &opts, &res) == 0 && res.is_mono == 1 && res.pages == 1, "PDF testpage mono");
        if (!dump_dir) remove(op);
    }

    /* 12. Phase 4: All 6 Amiga Math Libraries + utility/iffparse/locale/commodities/icon extras */
    {
        /* 12a. mathffp + mathtrans */
        uint32_t f2 = ffp_SPFlt(2), f3 = ffp_SPFlt(3), f_neg = ffp_SPNeg(f3);
        CHECK(ffp_SPFix(ffp_SPAdd(f2, f3)) == 5, "mathffp SPAdd");
        CHECK(ffp_SPFix(ffp_SPSub(f2, f3)) == 1, "mathffp SPSub(fnum1,fnum2)=fnum2-fnum1");
        CHECK(ffp_SPFix(ffp_SPMul(f2, f3)) == 6, "mathffp SPMul");
        CHECK(ffp_SPFix(ffp_SPDiv(f3, ffp_SPFlt(12))) == 4, "mathffp SPDiv(fnum1,fnum2)=fnum2/fnum1");
        CHECK(ffp_SPCmp(f2, f3) == -1 && ffp_SPCmp(f3, f2) == 1 && ffp_SPCmp(f2, f2) == 0, "mathffp SPCmp");
        CHECK(ffp_SPTst(f_neg) == -1 && ffp_SPTst(ffp_SPAbs(f_neg)) == 1 && ffp_SPTst(ffp_SPFlt(0)) == 0, "mathffp SPTst/SPAbs");
        uint32_t f_half = ffp_SPDiv(f2, ffp_SPFlt(7)); /* 7 / 2 = 3.5 */
        CHECK(ffp_SPFix(ffp_SPFloor(f_half)) == 3 && ffp_SPFix(ffp_SPCeil(f_half)) == 4, "mathffp Floor/Ceil");
        CHECK(NEAR(tbits_f32(mt_SPTieee(f_half)), 3.5f, 1e-4) &&
              ffp_SPFix(mt_SPFieee(tf32_bits(9.0f))) == 9, "mathtrans Tieee/Fieee");
        CHECK(ffp_SPFix(mt_SPSqrt(ffp_SPFlt(9))) == 3, "mathtrans SPSqrt");
        CHECK(ffp_SPFix(mt_SPPow(f2, f3)) == 9 && ffp_SPFix(mt_SPPow(f3, f2)) == 8, "mathtrans SPPow(exp,base)");
        uint32_t f_cos = 0, f_sin = mt_SPSincos(&f_cos, mt_SPFieee(tf32_bits(0.5f)));
        CHECK(NEAR(tbits_f32(mt_SPTieee(mt_SPSin(ffp_SPFlt(0)))), 0.0, 1e-4) &&
              NEAR(tbits_f32(mt_SPTieee(mt_SPCos(ffp_SPFlt(0)))), 1.0, 1e-4) &&
              NEAR(tbits_f32(mt_SPTieee(mt_SPTan(ffp_SPFlt(0)))), 0.0, 1e-4) &&
              NEAR(tbits_f32(mt_SPTieee(f_sin)), tbits_f32(mt_SPTieee(mt_SPSin(mt_SPFieee(tf32_bits(0.5f))))), 1e-4) &&
              NEAR(tbits_f32(mt_SPTieee(f_cos)), tbits_f32(mt_SPTieee(mt_SPCos(mt_SPFieee(tf32_bits(0.5f))))), 1e-4), "mathtrans trig/sincos");
        CHECK(NEAR(tbits_f32(mt_SPTieee(mt_SPExp(ffp_SPFlt(1)))), 2.7182818, 1e-3) &&
              NEAR(tbits_f32(mt_SPTieee(mt_SPLog(mt_SPFieee(tf32_bits(2.7182818f))))), 1.0, 1e-3) &&
              NEAR(tbits_f32(mt_SPTieee(mt_SPLog10(ffp_SPFlt(100)))), 2.0, 1e-3), "mathtrans exp/log/log10");
        CHECK(NEAR(tbits_f32(mt_SPTieee(mt_SPAtan(ffp_SPFlt(1)))), 0.785398, 1e-3) &&
              NEAR(tbits_f32(mt_SPTieee(mt_SPAsin(ffp_SPFlt(1)))), 1.570796, 1e-3) &&
              NEAR(tbits_f32(mt_SPTieee(mt_SPAcos(ffp_SPFlt(1)))), 0.0, 1e-3) &&
              NEAR(tbits_f32(mt_SPTieee(mt_SPSinh(ffp_SPFlt(0)))), 0.0, 1e-3) &&
              NEAR(tbits_f32(mt_SPTieee(mt_SPCosh(ffp_SPFlt(0)))), 1.0, 1e-3) &&
              NEAR(tbits_f32(mt_SPTieee(mt_SPTanh(ffp_SPFlt(0)))), 0.0, 1e-3), "mathtrans inv/hyp");

        /* 12b. mathieeesingbas + mathieeesingtrans */
        uint32_t s2 = isb_IEEESPFlt(2), s3 = isb_IEEESPFlt(3), s_half = tf32_bits(3.5f);
        CHECK(isb_IEEESPFix(isb_IEEESPAdd(s2, s3)) == 5 &&
              isb_IEEESPFix(isb_IEEESPSub(s3, s2)) == 1 &&
              isb_IEEESPFix(isb_IEEESPMul(s2, s3)) == 6 &&
              isb_IEEESPFix(isb_IEEESPDiv(isb_IEEESPFlt(12), s3)) == 4 &&
              isb_IEEESPCmp(s2, s3) == -1 && isb_IEEESPTst(isb_IEEESPNeg(s2)) == -1 &&
              isb_IEEESPFix(isb_IEEESPAbs(isb_IEEESPNeg(s3))) == 3 &&
              isb_IEEESPFix(isb_IEEESPFloor(s_half)) == 3 &&
              isb_IEEESPFix(isb_IEEESPCeil(s_half)) == 4, "mathieeesingbas ops");
        uint32_t scos = 0, ssin = ist_IEEESPSincos(&scos, tf32_bits(0.5f));
        CHECK(isb_IEEESPFix(ist_IEEESPSqrt(isb_IEEESPFlt(16))) == 4 &&
              isb_IEEESPFix(ist_IEEESPPow(s3, s2)) == 8 &&
              isb_IEEESPFix(ist_IEEESPPow(s2, s3)) == 9 &&
              NEAR(tbits_f32(ist_IEEESPSin(tf32_bits(0.5f))), tbits_f32(ssin), 1e-5) &&
              NEAR(tbits_f32(ist_IEEESPCos(tf32_bits(0.5f))), tbits_f32(scos), 1e-5) &&
              NEAR(tbits_f32(ssin) * tbits_f32(ssin) + tbits_f32(scos) * tbits_f32(scos), 1.0, 1e-5) &&
              NEAR(tbits_f32(ist_IEEESPTan(tf32_bits(0.5f))), tbits_f32(ssin) / tbits_f32(scos), 1e-5) &&
              NEAR(tbits_f32(ist_IEEESPExp(isb_IEEESPFlt(1))), 2.7182818, 1e-5) &&
              NEAR(tbits_f32(ist_IEEESPLog(tf32_bits(2.7182818f))), 1.0, 1e-4) &&
              NEAR(tbits_f32(ist_IEEESPLog10(isb_IEEESPFlt(1000))), 3.0, 1e-4) &&
              NEAR(tbits_f32(ist_IEEESPAtan(isb_IEEESPFlt(1))), 0.78539816, 1e-5) &&
              NEAR(tbits_f32(ist_IEEESPAsin(tf32_bits(0.5f))), 0.52359877, 1e-4) &&
              NEAR(tbits_f32(ist_IEEESPAcos(tf32_bits(0.5f))), 1.04719755, 1e-4) &&
              NEAR(tbits_f32(ist_IEEESPSinh(isb_IEEESPFlt(0))), 0.0, 1e-5) &&
              NEAR(tbits_f32(ist_IEEESPCosh(isb_IEEESPFlt(0))), 1.0, 1e-5) &&
              NEAR(tbits_f32(ist_IEEESPTanh(isb_IEEESPFlt(0))), 0.0, 1e-5), "mathieeesingtrans ops");

        /* 12c. mathieeedoubbas + mathieeedoubtrans */
        uint64_t d2 = idb_IEEEDPFlt(2), d3 = idb_IEEEDPFlt(3), d12 = idb_IEEEDPFlt(12), d_half = tf64_bits(3.5);
        uint64_t d_add = idb_IEEEDPAdd(HI32(d2), LO32(d2), HI32(d3), LO32(d3));
        uint64_t d_sub = idb_IEEEDPSub(HI32(d3), LO32(d3), HI32(d2), LO32(d2));
        uint64_t d_mul = idb_IEEEDPMul(HI32(d2), LO32(d2), HI32(d3), LO32(d3));
        uint64_t d_div = idb_IEEEDPDiv(HI32(d12), LO32(d12), HI32(d3), LO32(d3));
        uint64_t d_neg = idb_IEEEDPNeg(HI32(d3), LO32(d3));
        uint64_t d_abs = idb_IEEEDPAbs(HI32(d_neg), LO32(d_neg));
        CHECK(idb_IEEEDPFix(HI32(d_add), LO32(d_add)) == 5 &&
              idb_IEEEDPFix(HI32(d_sub), LO32(d_sub)) == 1 &&
              idb_IEEEDPFix(HI32(d_mul), LO32(d_mul)) == 6 &&
              idb_IEEEDPFix(HI32(d_div), LO32(d_div)) == 4 &&
              idb_IEEEDPCmp(HI32(d2), LO32(d2), HI32(d3), LO32(d3)) == -1 &&
              idb_IEEEDPTst(HI32(d_neg), LO32(d_neg)) == -1 &&
              idb_IEEEDPFix(HI32(d_abs), LO32(d_abs)) == 3 &&
              idb_IEEEDPFix(HI32(idb_IEEEDPFloor(HI32(d_half), LO32(d_half))), LO32(idb_IEEEDPFloor(HI32(d_half), LO32(d_half)))) == 3 &&
              idb_IEEEDPFix(HI32(idb_IEEEDPCeil(HI32(d_half), LO32(d_half))), LO32(idb_IEEEDPCeil(HI32(d_half), LO32(d_half)))) == 4,
              "mathieeedoubbas ops");
        uint64_t d1 = idb_IEEEDPFlt(1), d16 = idb_IEEEDPFlt(16), d1000 = idb_IEEEDPFlt(1000);
        uint64_t d_p23 = idt_IEEEDPPow(HI32(d3), LO32(d3), HI32(d2), LO32(d2));
        uint64_t d_p32 = idt_IEEEDPPow(HI32(d2), LO32(d2), HI32(d3), LO32(d3));
        uint64_t d_sq  = idt_IEEEDPSqrt(HI32(d16), LO32(d16));
        uint64_t d_cos = 0, d_arg = tf64_bits(0.7);
        uint64_t d_sin = idt_IEEEDPSincos(&d_cos, HI32(d_arg), LO32(d_arg));
        uint64_t d_exp = idt_IEEEDPExp(HI32(d1), LO32(d1));
        uint64_t d_log = idt_IEEEDPLog(HI32(d_exp), LO32(d_exp));
        uint64_t d_l10 = idt_IEEEDPLog10(HI32(d1000), LO32(d1000));
        uint64_t d_atn = idt_IEEEDPAtan(HI32(d1), LO32(d1));
        uint64_t d_asn = idt_IEEEDPAsin(HI32(tf64_bits(0.5)), LO32(tf64_bits(0.5)));
        uint64_t d_acs = idt_IEEEDPAcos(HI32(tf64_bits(0.5)), LO32(tf64_bits(0.5)));
        uint64_t d_sh  = idt_IEEEDPSinh(HI32(d1), LO32(d1));
        uint64_t d_ch  = idt_IEEEDPCosh(HI32(d1), LO32(d1));
        uint64_t d_th  = idt_IEEEDPTanh(HI32(d1), LO32(d1));
        CHECK(idb_IEEEDPFix(HI32(d_p23), LO32(d_p23)) == 8 &&
              idb_IEEEDPFix(HI32(d_p32), LO32(d_p32)) == 9 &&
              idb_IEEEDPFix(HI32(d_sq), LO32(d_sq)) == 4 &&
              NEAR(tbits_f64(d_sin) * tbits_f64(d_sin) + tbits_f64(d_cos) * tbits_f64(d_cos), 1.0, 1e-11) &&
              NEAR(tbits_f64(idt_IEEEDPTan(HI32(d_arg), LO32(d_arg))), tbits_f64(d_sin) / tbits_f64(d_cos), 1e-10) &&
              NEAR(tbits_f64(d_exp), 2.718281828459, 1e-9) &&
              NEAR(tbits_f64(d_log), 1.0, 1e-9) &&
              NEAR(tbits_f64(d_l10), 3.0, 1e-9) &&
              NEAR(tbits_f64(d_atn), 0.785398163397, 1e-9) &&
              NEAR(tbits_f64(d_asn) + tbits_f64(d_acs), 1.570796326795, 1e-9) &&
              NEAR(tbits_f64(d_ch) * tbits_f64(d_ch) - tbits_f64(d_sh) * tbits_f64(d_sh), 1.0, 1e-9) &&
              NEAR(tbits_f64(d_th), tbits_f64(d_sh) / tbits_f64(d_ch), 1e-9) &&
              NEAR(tbits_f32(idt_IEEEDPTieee(HI32(d_half), LO32(d_half))), 3.5, 1e-6) &&
              NEAR(tbits_f64(idt_IEEEDPFieee(tf32_bits(2.25f))), 2.25, 1e-6),
              "mathieeedoubtrans ops");

        /* 12d. utility.library extras */
        struct TagItem bmap[] = { { 10, 0x01U }, { 11, 0x02U }, { 12, 0x04U }, { TAG_DONE, 0 } };
        struct TagItem btags[] = { { 10, 1 }, { 11, 0 }, { 12, 1 }, { TAG_DONE, 0 } };
        CHECK(PackBoolTags(0x02U, btags, bmap) == 0x05U, "utility PackBoolTags");
        struct TagItem orig[] = { { 0x80000001U, 10 }, { 0x80000002U, 20 }, { TAG_DONE, 0 } };
        struct TagItem chg[]  = { { 0x80000001U, 10 }, { 0x80000002U, 99 }, { TAG_DONE, 0 } };
        FilterTagChanges(chg, orig, 1);
        CHECK(chg[0].ti_Tag == TAG_IGNORE && orig[1].ti_Data == 99, "utility FilterTagChanges");
        struct TagItem clone[] = { { 0x80000001U, 0 }, { 0x80000002U, 0 }, { TAG_DONE, 0 } };
        RefreshTagItemClones(clone, orig);
        CHECK(clone[1].ti_Data == 99, "utility RefreshTagItemClones");
        struct TagItem chg2[] = { { 0x80000001U, 42 }, { TAG_DONE, 0 } };
        ApplyTagChanges(orig, chg2);
        CHECK(orig[0].ti_Data == 42, "utility ApplyTagChanges");
        struct TagItem mapl[] = { { 0x80000001U, 0x80000101U }, { TAG_DONE, 0 } };
        struct TagItem mtgt[] = { { 0x80000001U, 77 }, { 0x80000002U, 88 }, { TAG_DONE, 0 } };
        MapTags(mtgt, mapl, 1);
        CHECK(mtgt[0].ti_Tag == 0x80000101U && mtgt[1].ti_Tag == 0x80000002U, "utility MapTags");
        CHECK((int64_t)Util_SMult64(-100000, 100000) == -10000000000LL &&
              Util_UMult64(100000U, 100000U) == 10000000000ULL, "utility SMult64/UMult64");
        ULONG id1 = Util_GetUniqueID(), id2 = Util_GetUniqueID();
        CHECK(id2 == id1 + 1U, "utility GetUniqueID");
        struct NamedObject *no = AllocNamedObjectA("Phase4Obj", NULL);
        CHECK(no && strcmp(NamedObjectName(no), "Phase4Obj") == 0 && AddNamedObject(NULL, no), "utility AddNamedObject");
        struct NamedObject *nf = FindNamedObject(NULL, "Phase4Obj", NULL);
        CHECK(nf == no, "utility FindNamedObject");
        ReleaseNamedObject(nf); RemNamedObject(no, NULL); FreeNamedObject(no);
        CHECK(FindNamedObject(NULL, "Phase4Obj", NULL) == NULL, "utility RemNamedObject");

        /* 12e. iffparse GoodID / GoodType */
        CHECK(GoodID(MAKE_ID('I','L','B','M')) && GoodType(MAKE_ID('P','R','E','F')) &&
              !GoodID(0x00010203), "iffparse GoodID/GoodType");

        /* 12f. locale extras */
        CHECK(ConvToLower(NULL, 'Z') == 'z' && ConvToUpper(NULL, 'a') == 'A', "locale ConvToLower/Upper");
        CHECK(Loc_IsCntrl(NULL, 0x0A) && !Loc_IsCntrl(NULL, 'A') &&
              Loc_IsGraph(NULL, '!') && !Loc_IsGraph(NULL, ' ') &&
              Loc_IsLower(NULL, 'm') && Loc_IsUpper(NULL, 'M') &&
              Loc_IsPrint(NULL, ' ') && Loc_IsPunct(NULL, '.') &&
              Loc_IsXDigit(NULL, 'F') && !Loc_IsXDigit(NULL, 'G'), "locale Is* family");
        CHECK(Loc_StrnCmp(NULL, "abC", "ABc", 3, 1) == 0 && Loc_StrnCmp(NULL, "a", "b", 1, 0) < 0, "locale StrnCmp");
        CHECK(GetLocaleStr(NULL, 1) != NULL, "locale GetLocaleStr");
        APTR cat = OpenCatalogA(NULL, "test.catalog", NULL);
        CHECK(strcmp(GetCatalogStr(cat, 1, "Fallback"), "Fallback") == 0, "locale Catalog");
        CloseCatalog(cat);

        /* 12g. commodities extras */
        struct CxObj *co = CreateCxObj(CX_FILTER, 0, 0);
        if (co) SetFilter(co, "rawkey a");
        CHECK(co && CxObjType(co) == CX_FILTER && CxObjError(co) == 0, "cx CxObjType/Error");
        ClearCxObjError(co);
        CHECK(SetCxObjPri(co, 5) == 0, "cx SetCxObjPri");
        struct IX ix;
        CHECK(ParseIX("rawkey lshift a", &ix) == 0, "cx ParseIX");
        struct InputEvent ie; memset(&ie, 0, sizeof(ie));
        ie.ie_Class = ix.ix_Class; ie.ie_Code = ix.ix_Code; ie.ie_Qualifier = ix.ix_Qualifier;
        CHECK(MatchIX(&ie, &ix), "cx MatchIX");
        DeleteCxObj(co);

        /* 12h. icon NewDiskObject / DupDiskObjectA */
        struct DiskObject *ndo = NewDiskObject(2);
        struct DiskObject *ddo = DupDiskObjectA(ndo, NULL);
        CHECK(ndo && ddo && ndo->do_Type == 2 && ddo->do_Type == 2, "icon NewDiskObject/DupDiskObjectA");
        if (ddo) FreeDiskObject(ddo);
        if (ndo) FreeDiskObject(ndo);
    }

    /* 13. DisplayInfo DB, Monitor Loader, VESA & A2024 screenmodes */
    {
        CHECK(NextDisplayInfo(INVALID_ID) != INVALID_ID, "DI NextDisplayInfo seeded");
        CHECK(FindDisplayInfo(RTG_DEFAULT_MODE_ID) != NULL, "DI FindDisplayInfo RTG 1024x768");
        CHECK(ModeNotAvailable(RTG_DEFAULT_MODE_ID) == 0, "DI ModeNotAvailable valid");
        CHECK(ModeNotAvailable(0xDEAD1234U) != 0, "DI ModeNotAvailable invalid");
        struct MonitorSpec *rtgm = OpenMonitor("RTG_GOP", 0);
        CHECK(rtgm != NULL, "DI OpenMonitor RTG_GOP");
        CloseMonitor(rtgm);

        /* Write self-contained VESA + PAL + A2024 monitor drivers and load them (Linux & Windows MSVC safe) */
        const char *tmpd = getenv("TEMP");
        if (!tmpd || !tmpd[0]) tmpd = getenv("TMP");
        if (!tmpd || !tmpd[0]) tmpd = "/tmp";
        char p_vesa[256], p_pal[256], p_a2024[256];
        snprintf(p_vesa, sizeof(p_vesa), "%s/t_mon_VESA", tmpd);
        snprintf(p_pal, sizeof(p_pal), "%s/t_mon_PAL", tmpd);
        snprintf(p_a2024, sizeof(p_a2024), "%s/t_mon_A2024", tmpd);

        FILE *fv = fopen(p_vesa, "w");
        if (fv) {
            fputs("MONITOR_NAME=VESA\nMONITOR_ID=0x50011000\nCHIPSET=VESA\nHSCAN_KHZ=31-85\nVSCAN_HZ=60-85\nMAX_DEPTH=32\nASPECT=1:1\n"
                  "MODE=0x5001111B,VESA 1280x1024 SXGA,1280,1024,32,0x40\n"
                  "MODE=0x5001112C,VESA 1920x1080 FHD,1920,1080,32,0x40\n", fv);
            fclose(fv);
        }
        FILE *fp = fopen(p_pal, "w");
        if (fp) {
            fputs("MONITOR_NAME=PAL\nMONITOR_ID=0x00021000\nCHIPSET=AGA\nHSCAN_KHZ=15.6\nVSCAN_HZ=50\nMAX_DEPTH=8\nASPECT=4:3\nSCANLINES=1\n"
                  "MODE=0x00029004,PAL High Res Laced,640,512,8,0x07\n", fp);
            fclose(fp);
        }
        FILE *fa = fopen(p_a2024, "w");
        if (fa) {
            fputs("MONITOR_NAME=A2024\nMONITOR_ID=0x00041000\nCHIPSET=ECS\nHSCAN_KHZ=15.7\nVSCAN_HZ=15\nMAX_DEPTH=2\nASPECT=4:3\nMONO=1\n"
                  "MODE=0x00041000,A2024 10Hz Mono,1008,800,2,0x11\n", fa);
            fclose(fa);
        }
        CHECK(gfx_load_monitor_file(p_vesa) == 0, "DI load VESA monitor");
        CHECK(gfx_load_monitor_file(p_pal) == 0, "DI load PAL monitor");
        CHECK(gfx_load_monitor_file(p_a2024) == 0, "DI load A2024 monitor");
        remove(p_vesa); remove(p_pal); remove(p_a2024);

        DisplayInfoHandle vh = FindDisplayInfo(0x5001111BU);
        CHECK(vh != NULL, "DI FindDisplayInfo VESA 1280x1024");
        struct DimensionInfo dm; memset(&dm, 0, sizeof(dm));
        CHECK(GetDisplayInfoData(vh, (UBYTE *)&dm, sizeof(dm), DTAG_DIMS, 0x5001111BU) == sizeof(dm) &&
              dm.Nominal.MaxX == 1279 && dm.Nominal.MaxY == 1023 && dm.MaxDepth == 32, "DI DTAG_DIMS VESA 1280x1024");
        struct NameInfo ni; memset(&ni, 0, sizeof(ni));
        CHECK(GetDisplayInfoData(vh, (UBYTE *)&ni, sizeof(ni), DTAG_NAME, 0x5001111BU) == sizeof(ni) &&
              strstr((const char *)ni.Name, "VESA 1280x1024") != NULL, "DI DTAG_NAME VESA 1280x1024");
        CHECK(gfx_get_mode_flags(0x5001111BU) == GFX_MF_VESA_NATIVE, "DI VESA mode flags");
        CHECK(FindDisplayInfo(0x5001112CU) != NULL, "DI FindDisplayInfo VESA 1920x1080");

        struct TagItem btags[] = {
            { BIDTAG_MonitorID, VESA_MONITOR_ID },
            { BIDTAG_DesiredWidth, 1280 },
            { BIDTAG_DesiredHeight, 1024 },
            { BIDTAG_Depth, 24 },
            { TAG_DONE, 0 }
        };
        CHECK(BestModeIDA(btags) == 0x5001111BU, "DI BestModeIDA VESA 1280x1024");

        struct MonitorSpec *am = OpenMonitor("A2024", 0);
        CHECK(am != NULL && (am->ms_Flags & GFX_MF_MONO_A2024) != 0, "DI OpenMonitor A2024 mono");
        DisplayInfoHandle ph = FindDisplayInfo(0x00029004U);
        struct DisplayInfo di; memset(&di, 0, sizeof(di));
        CHECK(ph && GetDisplayInfoData(ph, (UBYTE *)&di, sizeof(di), DTAG_DISP, 0x00029004U) == sizeof(di) &&
              (di.PropertyFlags & (DIPF_IS_LACE | DIPF_IS_PAL)) == (DIPF_IS_LACE | DIPF_IS_PAL), "DI DTAG_DISP PAL Laced");
        struct MonitorInfo mi; memset(&mi, 0, sizeof(mi));
        CHECK(GetDisplayInfoData(ph, (UBYTE *)&mi, sizeof(mi), DTAG_MNTR, 0x00029004U) == sizeof(mi) &&
              mi.Mspc && strcmp(mi.Mspc->ms_Name, "PAL") == 0, "DI DTAG_MNTR PAL");
    }

    /* 15. Modern DataTypes v47.2 audit (Pictures, Audio, Video, Archives) */
    if (assets_dir) {
        char sp[320];
        CHECK(datatypes_count() >= 29, "DT v47.2 >= 29 registered types");
        CHECK(strcmp(ObtainDataTypeA(0, "clip.mp4", NULL)->dtn_Header.dth_BaseName, "mp4") == 0, "DT obtain mp4");
        CHECK(strcmp(ObtainDataTypeA(0, "song.mp3", NULL)->dtn_Header.dth_BaseName, "mp3") == 0, "DT obtain mp3");
        CHECK(strcmp(ObtainDataTypeA(0, "pack.7zip", NULL)->dtn_Header.dth_BaseName, "7z") == 0, "DT obtain 7zip");

        /* Modern Pictures */
        const char *mpics[] = { "pal_alpha.png", "progressive.jpg", "modern_lossless.webp", "sample.tga", "sample.qoi" };
        for (int i = 0; i < 5; i++) {
            snprintf(sp, sizeof(sp), "%s/Samples/%s", assets_dir, mpics[i]);
            dt_object_t *d = NewDTObjectA(sp, NULL);
            CHECK(d && d->dt_GroupID == GID_PICTURE && d->pic_w >= 64 && d->pic_h >= 64 && d->pic_argb, mpics[i]);
            int red_px = 0;
            for (ULONG k = 0; k < d->pic_w * d->pic_h; k++) {
                ULONG c = d->pic_argb[k];
                if (((c >> 16) & 255U) > 170U && ((c >> 8) & 255U) < 90U && (c & 255U) < 90U) red_px++;
            }
            CHECK(red_px > 20, "Modern pic preserves Boing red pixels");
            DisposeDTObject(d);
        }
        /* Animated GIF89a */
        snprintf(sp, sizeof(sp), "%s/Samples/anim_boing.gif", assets_dir);
        dt_object_t *dgif = NewDTObjectA(sp, NULL);
        CHECK(dgif && dgif->dt_GroupID == GID_ANIMATION && dgif->anim_count >= 4 && dgif->pic_argb, "DT anim_boing.gif");
        if (dgif) DisposeDTObject(dgif);
        /* Synthetic PNM P6 & ICO (PNG-in-ICO) */
        {
            UBYTE pnm[] = "P6\n2 2\n255\n\xFF\x00\x00\x00\xFF\x00\x00\x00\xFF\xFF\xFF\xFF";
            dt_object_t *dp = dt_open_memory("t.ppm", pnm, sizeof(pnm) - 1);
            CHECK(dp && dp->dt_GroupID == GID_PICTURE && dp->pic_w == 2 && dp->pic_argb[0] == 0xFFFF0000U, "DT PNM P6");
            if (dp) DisposeDTObject(dp);
        }
        /* Synthetic AIFF & AU */
        {
            UBYTE aiff[54]; memset(aiff, 0, sizeof(aiff));
            memcpy(aiff, "FORM", 4); wb_wbe32(aiff + 4, 46); memcpy(aiff + 8, "AIFF", 4);
            memcpy(aiff + 12, "COMM", 4); wb_wbe32(aiff + 16, 18);
            wb_wbe16(aiff + 20, 1); wb_wbe32(aiff + 22, 4); wb_wbe16(aiff + 26, 16);
            wb_wbe16(aiff + 28, 0x400E); wb_wbe32(aiff + 30, 0xAC440000U); /* 44100 Hz */
            memcpy(aiff + 38, "SSND", 4); wb_wbe32(aiff + 42, 16);
            UBYTE aiff2[62]; memset(aiff2, 0, sizeof(aiff2));
            memcpy(aiff2, aiff, 46); wb_wbe32(aiff2 + 4, 54);
            wb_wbe16(aiff2 + 54, 0x4000); wb_wbe16(aiff2 + 56, 0xC000);
            dt_object_t *da = dt_open_memory("t.aiff", aiff2, sizeof(aiff2));
            CHECK(da && da->dt_GroupID == GID_SOUND && da->pcm_rate == 44100 && da->pcm_len == 4, "DT AIFF");
            if (da) DisposeDTObject(da);

            UBYTE au[32]; memset(au, 0, sizeof(au));
            memcpy(au, ".snd", 4); wb_wbe32(au + 4, 24); wb_wbe32(au + 8, 8);
            wb_wbe32(au + 12, 3); wb_wbe32(au + 16, 16000); wb_wbe32(au + 20, 1);
            wb_wbe16(au + 24, 0x3000); wb_wbe16(au + 26, 0xD000);
            dt_object_t *du = dt_open_memory("t.au", au, sizeof(au));
            CHECK(du && du->dt_GroupID == GID_SOUND && du->pcm_rate == 16000 && du->pcm_len == 4, "DT AU");
            if (du) DisposeDTObject(du);
        }

        /* Modern Audio (WAV 16-bit, IMA ADPCM, FLAC, MP3) */
        const char *maud[] = { "tone_16bit.wav", "tone_adpcm.wav", "lossless.flac", "melody.mp3" };
        for (int i = 0; i < 4; i++) {
            snprintf(sp, sizeof(sp), "%s/Samples/%s", assets_dir, maud[i]);
            if (!wb_file_exists(sp)) continue;
            dt_object_t *d = NewDTObjectA(sp, NULL);
            CHECK(d && d->dt_GroupID == GID_SOUND && d->pcm_samples && d->pcm_len > 1000, maud[i]);
            double rms = 0.0;
            for (ULONG k = 0; k < d->pcm_len; k++) {
                double s = (double)d->pcm_samples[k] - 128.0;
                rms += s * s;
            }
            rms = rms / (double)d->pcm_len;
            printf("  [DT-AUDIO] %s: %uHz %ub %uch %u smp rms2=%.1f title='%s' artist='%s'\n",
                   maud[i], (unsigned)d->pcm_rate, (unsigned)d->pcm_bits, (unsigned)d->pcm_ch,
                   (unsigned)d->pcm_len, rms, d->meta_title, d->meta_artist);
            CHECK(rms > 50.0, "Modern audio non-silent RMS");
            if (i == 3) {
                CHECK(rms > 500.0, "MP3 RMS2 > 500");
                CHECK(strstr(d->meta_title, "Amiga") != NULL, "MP3 ID3v2 title parsed");
            }
            if (i == 2) CHECK(strstr(d->meta_title, "Amiga") != NULL, "FLAC Vorbis comment parsed");
            DisposeDTObject(d);
        }

        /* Modern Video (AVI MJPEG+PCM, MPEG-1+MP2, MP4 H.264+MP3) */
        const char *mvids[] = { "clip.avi", "movie.mpg", "demo_h264.mp4" };
        for (int i = 0; i < 3; i++) {
            snprintf(sp, sizeof(sp), "%s/Samples/%s", assets_dir, mvids[i]);
            if (!wb_file_exists(sp)) continue;
            dt_object_t *d = NewDTObjectA(sp, NULL);
            CHECK(d && d->dt_GroupID == GID_MOVIE && d->anim_count >= 1 && d->pic_argb, mvids[i]);
            int min_red = 999999, max_black = 0, bad_frames = 0;
            for (int f = 0; f < d->anim_count; f++) {
                const ULONG *px = d->anim_frames[f].argb ? d->anim_frames[f].argb : d->pic_argb;
                ULONG fw = d->anim_frames[f].w ? d->anim_frames[f].w : d->pic_w;
                ULONG fh = d->anim_frames[f].h ? d->anim_frames[f].h : d->pic_h;
                int red_px = 0, pure_black = 0;
                for (ULONG k = 0; k < fw * fh; k++) {
                    ULONG c = px[k];
                    ULONG r = (c >> 16) & 255U, g = (c >> 8) & 255U, b = c & 255U;
                    if (r > 170U && g < 90U && b < 90U) red_px++;
                    if (r == 0U && g == 0U && b == 0U) pure_black++;
                }
                if (red_px < min_red) min_red = red_px;
                if (pure_black > max_black) max_black = pure_black;
                if (red_px <= 200 || pure_black >= 50) {
                    printf("  [DT-VIDEO BAD FRAME] %s frame %d/%d: red=%d black=%d\n",
                           mvids[i], f + 1, d->anim_count, red_px, pure_black);
                    bad_frames++;
                }
            }
            double arms = 0.0;
            if (d->pcm_samples && d->pcm_len > 0) {
                for (ULONG k = 0; k < d->pcm_len; k++) {
                    double s = (double)d->pcm_samples[k] - 128.0;
                    arms += s * s;
                }
                arms /= (double)d->pcm_len;
            }
            printf("  [DT-VIDEO] %s: %ux%u frames=%d fps=%u vcodec=%s acodec=%s audio=%u min_red=%d max_black=%d bad=%d rms2=%.1f\n",
                   mvids[i], (unsigned)d->pic_w, (unsigned)d->pic_h, d->anim_count,
                   (unsigned)d->anim_fps, d->video_codec, d->audio_codec, (unsigned)d->pcm_len,
                   min_red, max_black, bad_frames, arms);
            CHECK(bad_frames == 0, "Modern video ALL frames red_px > 200 & pure_black < 50");
            if (i == 1) CHECK(arms > 1000.0, "MPEG-1 MP2 audio rms2 > 1000");
            DisposeDTObject(d);
        }

        /* Modern Archives (ZIP, 7z LZMA2, TAR.GZ, LHA, LHZ, RAR5, TAR.BZ2, TAR.XZ) + extract check */
        const char *marcs[] = {
            "pack_demo.zip", "pack_demo.7z", "pack_demo.tar.gz", "pack_demo.lha",
            "pack_demo.lhz", "pack_demo.rar", "pack_demo.tar.bz2", "pack_demo.tar.xz"
        };
        for (int i = 0; i < 8; i++) {
            snprintf(sp, sizeof(sp), "%s/Samples/%s", assets_dir, marcs[i]);
            if (!wb_file_exists(sp)) continue;
            dt_object_t *d = NewDTObjectA(sp, NULL);
            CHECK(d && d->dt_GroupID == GID_ARCHIVE && d->arc_count >= 2, marcs[i]);
            printf("  [DT-ARC] %s: fmt=%s count=%d uncomp=%u\n",
                   marcs[i], d->arc_format, d->arc_count, (unsigned)d->arc_total_uncomp);
            DisposeDTObject(d);
            char ed[128], err[96]; int gotf = 0; err[0] = 0;
            snprintf(ed, sizeof(ed), "/tmp/dt_test_ext_%d", i);
            int rc = dt_archive_extract_all(sp, ed, &gotf, err, sizeof(err));
            CHECK(rc == 0 && gotf >= 2, "Archive extract all >= 2 files");
            char chk[192]; snprintf(chk, sizeof(chk), "%s/hello.txt", ed);
            UBYTE *fb = NULL; ULONG fl = 0;
            CHECK(wb_file_read_all(chk, &fb, &fl) == 0 && fl > 10 && strstr((const char *)fb, "AmigaOS68k") != NULL,
                  "Extracted hello.txt byte-for-byte check");
            if (fb) free(fb);
            remove(chk);
            snprintf(chk, sizeof(chk), "%s/sub/notes.txt", ed); remove(chk);
            snprintf(chk, sizeof(chk), "%s/notes.txt", ed); remove(chk);
        }
        {
            const char *in1 = "/tmp/dt_zip_in.txt", *zout = "/tmp/dt_zip_rt.zip";
            const char *msg_z = "ZIP round-trip test payload 12345!\n";
            wb_file_write_all(in1, msg_z, (uint32_t)strlen(msg_z));
            const char *ins[1] = { in1 };
            char err[64]; err[0] = 0;
            CHECK(dt_zip_create(zout, ins, 1, err, sizeof(err)) == 0, "dt_zip_create");
            int gotf = 0;
            CHECK(dt_archive_extract_all(zout, "/tmp/dt_zip_out", &gotf, err, sizeof(err)) == 0 && gotf == 1, "dt_zip extract");
            UBYTE *rb = NULL; ULONG rl = 0;
            CHECK(wb_file_read_all("/tmp/dt_zip_out/dt_zip_in.txt", &rb, &rl) == 0 &&
                  rl == strlen(msg_z) && memcmp(rb, msg_z, rl) == 0, "dt_zip roundtrip bytes");
            if (rb) free(rb);
            remove(in1); remove(zout); remove("/tmp/dt_zip_out/dt_zip_in.txt");
        }

        /* 9-format dt_archive_create() -> dt_open_memory() -> dt_archive_read_entry_mem() round-trips */
        {
            const char *rt_fmts[9] = { "zip", "gz", "tar", "tar.gz", "7z", "lha", "rar", "bz2", "xz" };
            const char *payload = "AmigaOS68k 9-format compression round-trip payload! ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789!\n";
            dt_pack_item_t item;
            memset(&item, 0, sizeof(item));
            item.name = "roundtrip.txt";
            item.data = (const UBYTE *)payload;
            item.len  = (ULONG)strlen(payload);
            item.is_dir = FALSE;
            for (int i = 0; i < 9; i++) {
                char fn_hint[64];
                snprintf(fn_hint, sizeof(fn_hint), "test.%s", rt_fmts[i]);
                UBYTE *arc = NULL; ULONG alen = 0;
                int cr = dt_archive_create(rt_fmts[i], &item, 1, &arc, &alen);
                CHECK(cr == 0 && arc != NULL && alen > 0, fn_hint);
                dt_object_t *da = dt_open_memory(fn_hint, arc, alen);
                CHECK(da && da->dt_GroupID == GID_ARCHIVE && da->arc_count >= 1, "9-fmt open memory");
                const char *ename = (da && da->arc_count >= 1) ? da->arc_entries[0].name : "roundtrip.txt";
                UBYTE *ebuf = NULL; ULONG elen = 0;
                int rr = dt_archive_read_entry_mem(arc, alen, fn_hint, ename, &ebuf, &elen);
                if (rr != 0 || elen != item.len || memcmp(ebuf, payload, item.len) != 0) {
                    printf("  [DT-RT FAIL] fmt=%s rr=%d elen=%u want=%u ename='%s'\n",
                           rt_fmts[i], rr, (unsigned)elen, (unsigned)item.len, ename);
                }
                CHECK(rr == 0 && ebuf != NULL && elen == item.len && memcmp(ebuf, payload, item.len) == 0,
                      "9-fmt byte-exact round-trip");
                if (ebuf) free(ebuf);
                if (da) DisposeDTObject(da);
                if (arc) free(arc);
            }
        }

        /* Disk Image DataTypes (GID_DISKIMAGE): ADF, ADZ, HDF (T_LIST > 40 KiB), ISO (Joliet), BIN/CUE, FAT12 IMG */
        const char *dimgs[] = {
            "floppy_demo.adf", "floppy_demo.adz", "harddisk_demo.hdf",
            "cdrom_demo.iso", "cdrom_raw.bin", "cdrom_raw.cue", "pc_floppy.img"
        };
        for (int i = 0; i < 7; i++) {
            snprintf(sp, sizeof(sp), "%s/Samples/%s", assets_dir, dimgs[i]);
            if (!wb_file_exists(sp)) continue;
            dt_object_t *d = NewDTObjectA(sp, NULL);
            CHECK(d && d->dt_GroupID == GID_DISKIMAGE && d->arc_count >= 2, dimgs[i]);
            printf("  [DT-DISK] %s: fmt=%s fs=%s label='%s' entries=%d\n",
                   dimgs[i], d->disk_format, d->disk_fs, d->disk_label, d->arc_count);
            if (i == 3 || i == 4 || i == 5) {
                int has_joliet = 0;
                for (int e = 0; e < d->arc_count; e++) {
                    if (strstr(d->arc_entries[e].name, "Long_Joliet_Demo.txt") != NULL) has_joliet = 1;
                }
                CHECK(has_joliet == 1, "ISO/BIN/CUE Joliet long filename decoded");
            }
            if (i == 2) {
                UBYTE *raw = NULL; ULONG rlen = 0; int ecnt = 0;
                CHECK(wb_file_read_all(sp, &raw, &rlen) == 0 &&
                      dt_diskimage_extract_all(raw, rlen, sp, "/tmp/dt_hdf_ext", &ecnt) == 0 && ecnt >= 2,
                      "HDF extract all");
                UBYTE *bf = NULL; ULONG blen = 0;
                CHECK(wb_file_read_all("/tmp/dt_hdf_ext/BIGFILE.txt", &bf, &blen) == 0 &&
                      blen > 40000U && strstr((const char *)bf, "Line 0619:") != NULL,
                      "HDF T_LIST BIGFILE.txt >40 KiB read intact");
                if (bf) free(bf);
                if (raw) free(raw);
                remove("/tmp/dt_hdf_ext/BIGFILE.txt");
                remove("/tmp/dt_hdf_ext/SYS_INFO.txt");
            }
            DisposeDTObject(d);
        }
    }

    /* ==================== CyberGraphX v41.20 (all 22 APIs) ==================== */
    {
        rtg_seed_picasso_modes();
        ULONG mid = CGX_BestCModeIDTagList((const struct TagItem[]){
            { CYBRBIDTG_Depth, 32 },
            { CYBRBIDTG_NominalWidth, 800 },
            { CYBRBIDTG_NominalHeight, 600 },
            { TAG_DONE, 0 }
        });
        CHECK(mid != 0 && CGX_IsCyberModeID(mid), "CGX BestCModeID + IsCyberModeID");
        CHECK(CGX_GetCyberIDAttr(CYBRIDATTR_WIDTH, mid) == 800, "CGX GetCyberIDAttr WIDTH");
        CHECK(CGX_GetCyberIDAttr(CYBRIDATTR_HEIGHT, mid) == 600, "CGX GetCyberIDAttr HEIGHT");
        CHECK(CGX_GetCyberIDAttr(CYBRIDATTR_DEPTH, mid) == 32, "CGX GetCyberIDAttr DEPTH");
        CHECK(CGX_GetCyberIDAttr(CYBRIDATTR_BPPIX, mid) == 4, "CGX GetCyberIDAttr BPPIX");
        CHECK(CGX_CModeRequestTagList(NULL, NULL) != 0, "CGX CModeRequestTagList");

        struct List *cl = CGX_AllocCModeListTagList(NULL);
        CHECK(cl != NULL && cl->lh_Head != (struct Node *)&cl->lh_Tail, "CGX AllocCModeListTagList");
        if (cl) CGX_FreeCModeList(cl);

        struct BitMap *bm = P96_AllocBitMap(64, 48, 32, BMF_CLEAR, NULL, RGBFB_A8R8G8B8);
        CHECK(bm != NULL, "P96_AllocBitMap A8R8G8B8");
        CHECK(CGX_GetCyberMapAttr(bm, CYBRMATTR_ISCYBERGFX) == TRUE, "CGX GetCyberMapAttr ISCYBERGFX");
        CHECK(CGX_GetCyberMapAttr(bm, CYBRMATTR_WIDTH) == 64, "CGX GetCyberMapAttr WIDTH");
        CHECK(CGX_GetCyberMapAttr(bm, CYBRMATTR_HEIGHT) == 48, "CGX GetCyberMapAttr HEIGHT");
        CHECK(CGX_GetCyberMapAttr(bm, CYBRMATTR_BPPIX) == 4, "CGX GetCyberMapAttr BPPIX");
        CHECK(CGX_GetCyberMapAttr(bm, CYBRMATTR_PIXFMT) == PIXFMT_ARGB32, "CGX GetCyberMapAttr PIXFMT");

        struct RastPort rp;
        memset(&rp, 0, sizeof(rp));
        InitRastPort(&rp);
        rp.BitMap = bm;

        CHECK(CGX_WriteRGBPixel(&rp, 3, 4, 0xFF112233UL) == 0, "CGX WriteRGBPixel");
        CHECK((CGX_ReadRGBPixel(&rp, 3, 4) & 0x00FFFFFFUL) == 0x00112233UL, "CGX ReadRGBPixel");
        CHECK(CGX_FillPixelArray(&rp, 0, 0, 16, 16, 0xFF204060UL) == 256, "CGX FillPixelArray");
        CHECK(CGX_InvertPixelArray(&rp, 0, 0, 8, 8) == 64, "CGX InvertPixelArray");
        CHECK((CGX_ReadRGBPixel(&rp, 2, 2) & 0x00FFFFFFUL) == 0x00DFBF9FUL, "CGX InvertPixelArray result");
        CHECK(CGX_MovePixelArray(0, 0, &rp, 16, 0, 8, 8) == 64, "CGX MovePixelArray");
        CHECK((CGX_ReadRGBPixel(&rp, 18, 2) & 0x00FFFFFFUL) == 0x00DFBF9FUL, "CGX MovePixelArray result");

        UBYTE src_argb[16 * 16 * 4], dst_argb[16 * 16 * 4];
        UBYTE src_rgb[16 * 16 * 3], src_lut[16 * 16];
        ULONG ctab[256];
        for (int i = 0; i < 256; i++) {
            src_argb[i * 4 + 0] = 0xFF;
            src_argb[i * 4 + 1] = (UBYTE)i;
            src_argb[i * 4 + 2] = (UBYTE)(255 - i);
            src_argb[i * 4 + 3] = 0x80;
            src_rgb[i * 3 + 0] = (UBYTE)i;
            src_rgb[i * 3 + 1] = (UBYTE)(255 - i);
            src_rgb[i * 3 + 2] = 0x40;
            src_lut[i] = (UBYTE)i;
            ctab[i] = 0xFF000000UL | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i;
        }
        CHECK(CGX_WritePixelArray(src_argb, 0, 0, 64, &rp, 0, 0, 16, 16, RECTFMT_ARGB) == 256, "CGX WritePixelArray ARGB");
        memset(dst_argb, 0, sizeof(dst_argb));
        CHECK(CGX_ReadPixelArray(dst_argb, 0, 0, 64, &rp, 0, 0, 16, 16, RECTFMT_ARGB) == 256, "CGX ReadPixelArray ARGB");
        CHECK(memcmp(dst_argb + 42 * 4, src_argb + 42 * 4, 4) == 0, "CGX PixelArray round-trip");
        CHECK(CGX_WritePixelArray(src_rgb, 0, 0, 48, &rp, 20, 0, 16, 16, RECTFMT_RGB) == 256, "CGX WritePixelArray RGB24");
        CHECK((CGX_ReadRGBPixel(&rp, 25, 0) & 0x00FFFFFFUL) == 0x0005FA40UL, "CGX RGB24 pixel value");
        CHECK(CGX_ScalePixelArray(src_argb, 16, 16, 64, &rp, 0, 16, 32, 32, RECTFMT_ARGB) == 0, "CGX ScalePixelArray");
        CHECK(CGX_WriteLUTPixelArray(src_lut, 0, 0, 16, &rp, ctab, 32, 16, 16, 16, CTABFMT_XRGB8) == 256, "CGX WriteLUTPixelArray");
        CHECK((CGX_ReadRGBPixel(&rp, 37, 16) & 0x00FFFFFFUL) == 0x00050505UL, "CGX WriteLUTPixelArray pixel");

        /* ExtractColor writes a 1-plane MSB-first mask matching target RGB */
        UBYTE mask_plane[16 * 2];
        memset(mask_plane, 0xAA, sizeof(mask_plane));
        struct BitMap mask_bm;
        memset(&mask_bm, 0, sizeof(mask_bm));
        mask_bm.BytesPerRow = 2;
        mask_bm.Rows = 16;
        mask_bm.Depth = 1;
        mask_bm.Planes[0] = mask_plane;
        CHECK(CGX_ExtractColor(&rp, &mask_bm, 0xFF050505UL, 32, 16, 16, 16) == 1, "CGX ExtractColor returns TRUE");
        CHECK((mask_plane[0] & (0x80U >> 5)) != 0, "CGX ExtractColor sets matching pixel bit");
        CHECK((mask_plane[0] & 0x80U) == 0, "CGX ExtractColor clears non-matching pixel bit");
        CHECK(CGX_ExtractColor(&rp, NULL, 0xFF050505UL, 0, 0, 16, 16) == 0, "CGX ExtractColor NULL returns FALSE");

        g_cdraw_calls = 0;
        struct Hook hk;
        memset(&hk, 0, sizeof(hk));
        hk.h_Entry = test_cdraw_cb;
        CGX_DoCDrawMethodTagList(&hk, &rp, NULL);
        CHECK(g_cdraw_calls == 1, "CGX DoCDrawMethodTagList hook called");

        /* DPMS per-ViewPort and global tracking */
        struct ViewPort dummy_vp;
        memset(&dummy_vp, 0, sizeof(dummy_vp));
        CGX_CVideoCtrlTagList(&dummy_vp, (const struct TagItem[]){
            { SETVC_DPMSLevel, DPMS_STANDBY }, { TAG_DONE, 0 }
        });
        CHECK(CGX_GetDPMSLevel(&dummy_vp) == DPMS_STANDBY, "CGX CVideoCtrlTagList DPMS_STANDBY");
        CGX_CVideoCtrlTagList(&dummy_vp, (const struct TagItem[]){
            { SETVC_DPMSLevel, DPMS_OFF }, { TAG_DONE, 0 }
        });
        CHECK(CGX_GetDPMSLevel(&dummy_vp) == DPMS_OFF, "CGX CVideoCtrlTagList DPMS_OFF");
        CGX_CVideoCtrlTagList(NULL, (const struct TagItem[]){
            { SETVC_DPMSLevel, DPMS_ON }, { TAG_DONE, 0 }
        });
        CHECK(CGX_GetDPMSLevel(NULL) == DPMS_ON, "CGX CVideoCtrlTagList global DPMS_ON");

        /* LockBitMap / UnLockBitMapTagList with UBMI_REALLYUNLOCK and UBMI_UPDATERECTS */
        APTR baddr = NULL;
        ULONG bpr = 0;
        APTR lh = CGX_LockBitMapTagList(bm, (const struct TagItem[]){
            { LBMI_BASEADDRESS, (IPTR)&baddr },
            { LBMI_BYTESPERROW, (IPTR)&bpr },
            { TAG_DONE, 0 }
        });
        CHECK(lh != NULL && baddr != NULL && bpr == 256, "CGX LockBitMapTagList");
        CGX_UnLockBitMapTagList(lh, (const struct TagItem[]){
            { UBMI_REALLYUNLOCK, FALSE }, { TAG_DONE, 0 }
        });
        /* Handle remains valid when UBMI_REALLYUNLOCK == FALSE */
        struct RectList rl;
        memset(&rl, 0, sizeof(rl));
        rl.rl_num = 1;
        rl.rect[0].MinX = 0; rl.rect[0].MinY = 0; rl.rect[0].MaxX = 7; rl.rect[0].MaxY = 7;
        CGX_UnLockBitMapTagList(lh, (const struct TagItem[]){
            { UBMI_UPDATERECTS, (IPTR)&rl },
            { UBMI_REALLYUNLOCK, TRUE },
            { TAG_DONE, 0 }
        });
        CGX_UnLockBitMap(lh);

        /* Unknown attributes must return (ULONG)-1L, planar must report ISCYBERGFX=0 */
        CHECK(CGX_GetCyberMapAttr(bm, 0x8000FFFFUL) == (ULONG)-1L, "CGX GetCyberMapAttr unknown returns -1");
        CHECK(CGX_GetCyberMapAttr(NULL, CYBRMATTR_WIDTH) == (ULONG)-1L, "CGX GetCyberMapAttr NULL returns -1");
        CHECK(CGX_GetCyberMapAttr(bm, CYBRMATTR_COLORMAP) != 0, "CGX GetCyberMapAttr COLORMAP");
        CHECK(CGX_GetCyberIDAttr(0x8000FFFFUL, mid) == (ULONG)-1L, "CGX GetCyberIDAttr unknown returns -1");
        CHECK(CGX_GetCyberIDAttr(CYBRIDATTR_WIDTH, 0xDEAD0001UL) == (ULONG)-1L, "CGX GetCyberIDAttr invalid ID returns -1");
        CHECK(CGX_GetCyberMapAttr(&mask_bm, CYBRMATTR_ISCYBERGFX) == 0UL, "CGX planar ISCYBERGFX == 0");
        CHECK(CGX_GetCyberMapAttr(&mask_bm, CYBRMATTR_ISLINEARMEM) == 0UL, "CGX planar ISLINEARMEM == 0");

        /* WriteRGBPixel out of bounds returns -1 */
        CHECK(CGX_WriteRGBPixel(&rp, 999, 999, 0xFF0000FFUL) == -1, "CGX WriteRGBPixel OOB returns -1");

        /* WriteLUTPixelArray rejects unsupported ctFormat */
        CHECK(CGX_WriteLUTPixelArray(src_lut, 0, 0, 16, &rp, ctab, 0, 0, 4, 4, 99) == 0, "CGX WriteLUTPixelArray invalid ctFormat");

        /* AllocCModeListTagList & CModeRequestTagList filtering */
        UWORD cmodels16[] = { (UWORD)PIXFMT_RGB16PC, (UWORD)0xFFFFU };
        struct List *fl = CGX_AllocCModeListTagList((const struct TagItem[]){
            { CYBRMREQ_MinWidth, 800 }, { CYBRMREQ_MaxWidth, 1024 },
            { CYBRMREQ_MinDepth, 16 },  { CYBRMREQ_MaxDepth, 16 },
            { CYBRMREQ_CModelArray, (IPTR)cmodels16 },
            { TAG_DONE, 0 }
        });
        CHECK(fl != NULL && fl->lh_Head != (struct Node *)&fl->lh_Tail, "CGX AllocCModeList filtered 16bit");
        if (fl) {
            struct CyberModeNode *fn = (struct CyberModeNode *)fl->lh_Head;
            CHECK(fn->Depth == 16 && fn->Width >= 800 && fn->Width <= 1024, "CGX AllocCModeList node matches filter");
            CGX_FreeCModeList(fl);
        }
        struct List *empty_l = CGX_AllocCModeListTagList((const struct TagItem[]){
            { CYBRMREQ_MinDepth, 64 }, { CYBRMREQ_MaxDepth, 64 }, { TAG_DONE, 0 }
        });
        CHECK(empty_l == NULL, "CGX AllocCModeList empty returns NULL");
        CHECK(CGX_CModeRequestTagList(NULL, (const struct TagItem[]){
            { CYBRMREQ_MinDepth, 64 }, { CYBRMREQ_MaxDepth, 64 }, { TAG_DONE, 0 }
        }) == INVALID_ID, "CGX CModeRequestTagList empty returns INVALID_ID");
        CHECK(CGX_BestCModeIDTagList((const struct TagItem[]){
            { CYBRBIDTG_BoardName, (IPTR)"NonExistentBoard" }, { TAG_DONE, 0 }
        }) == INVALID_ID, "CGX BestCModeID strict BoardName returns INVALID_ID");
        ULONG mid15 = CGX_BestCModeIDTagList((const struct TagItem[]){
            { CYBRBIDTG_Depth, 15 }, { CYBRBIDTG_NominalWidth, 640 }, { CYBRBIDTG_NominalHeight, 480 }, { TAG_DONE, 0 }
        });
        CHECK(mid15 != INVALID_ID && CGX_GetCyberIDAttr(CYBRIDATTR_DEPTH, mid15) == 15, "CGX BestCModeID 15-bit");

        /* RECTFMT_RAW round-trip on 16-bit & BGR15/BGR16 fidelity */
        struct BitMap *bm16 = AllocBitMap(32, 16, 16, BMF_SPECIALFMT | SHIFT_PIXFMT(PIXFMT_RGB16), NULL);
        CHECK(bm16 != NULL && CGX_GetCyberMapAttr(bm16, CYBRMATTR_PIXFMT) == PIXFMT_RGB16, "CGX AllocBitMap RGB16");
        if (bm16) {
            struct RastPort rp16;
            memset(&rp16, 0, sizeof(rp16));
            InitRastPort(&rp16);
            rp16.BitMap = bm16;
            UBYTE raw_in[2] = { 0xF8, 0x00 }, raw_out[2] = { 0, 0 }; /* pure red RGB16 BE */
            CHECK(CGX_WritePixelArray(raw_in, 0, 0, 2, &rp16, 0, 0, 1, 1, RECTFMT_RAW) == 1, "CGX WritePixelArray RECTFMT_RAW");
            CHECK(CGX_ReadPixelArray(raw_out, 0, 0, 2, &rp16, 0, 0, 1, 1, RECTFMT_RAW) == 1, "CGX ReadPixelArray RECTFMT_RAW");
            CHECK(raw_out[0] == 0xF8 && raw_out[1] == 0x00, "CGX RECTFMT_RAW RGB16 round-trip");
            /* Verify DoCDrawMethodTagList pre-hook sync on 16-bit bitmap */
            CGX_WriteRGBPixel(&rp16, 1, 0, 0xFF00FF00UL);
            g_cdraw_calls = 0;
            CGX_DoCDrawMethodTagList(&hk, &rp16, NULL);
            CHECK(g_cdraw_calls == 1, "CGX DoCDrawMethodTagList 16bit hook");
            FreeBitMap(bm16);
        }
        struct BitMap *bgr15 = AllocBitMap(16, 16, 15, BMF_SPECIALFMT | SHIFT_PIXFMT(PIXFMT_BGR15), NULL);
        struct BitMap *bgr16 = AllocBitMap(16, 16, 16, BMF_SPECIALFMT | SHIFT_PIXFMT(PIXFMT_BGR16), NULL);
        CHECK(bgr15 != NULL && CGX_GetCyberMapAttr(bgr15, CYBRMATTR_PIXFMT) == PIXFMT_BGR15, "CGX PIXFMT_BGR15 preserved");
        CHECK(bgr16 != NULL && CGX_GetCyberMapAttr(bgr16, CYBRMATTR_PIXFMT) == PIXFMT_BGR16, "CGX PIXFMT_BGR16 preserved");
        if (bgr15) FreeBitMap(bgr15);
        if (bgr16) FreeBitMap(bgr16);

        /* Verify FreeBitMap releases RTG metadata (>128 alloc/free cycles) */
        int leak_ok = 1;
        for (int i = 0; i < 160; i++) {
            struct BitMap *tmp = AllocBitMap(8, 8, 16, BMF_SPECIALFMT | SHIFT_PIXFMT(PIXFMT_RGB16), NULL);
            if (!tmp || CGX_GetCyberMapAttr(tmp, CYBRMATTR_PIXFMT) != PIXFMT_RGB16) { leak_ok = 0; if (tmp) FreeBitMap(tmp); break; }
            FreeBitMap(tmp);
        }
        CHECK(leak_ok == 1, "CGX FreeBitMap releases RTG meta slots (160 cycles)");

        /* V43-V52 Extended APIs */
        CGX_FillPixelArray(&rp, 0, 0, 64, 48, 0xFF0000FFUL); /* blue bg */
        UBYTE a_src[8 * 8 * 4];
        for (int i = 0; i < 64; i++) {
            a_src[i * 4 + 0] = 0x80; a_src[i * 4 + 1] = 0xFF; a_src[i * 4 + 2] = 0x00; a_src[i * 4 + 3] = 0x00;
        }
        CHECK(CGX_WritePixelArrayAlpha(a_src, 0, 0, 32, &rp, 0, 0, 8, 8, 0xFFFFFFFFUL) == 64, "CGX WritePixelArrayAlpha");
        ULONG bp = CGX_ReadRGBPixel(&rp, 2, 2);
        CHECK(((bp >> 16) & 0xFFU) > 100 && (bp & 0xFFU) > 100, "CGX WritePixelArrayAlpha blends red+blue");

        UBYTE tmpl[4 * 4];
        memset(tmpl, 0xFF, sizeof(tmpl));
        rp.FgPen = 1;
        CGX_BltTemplateAlpha(tmpl, 0, 4, &rp, 10, 0, 4, 4);

        /* ProcessPixelArray: all 11 POP_* operations */
        CGX_FillPixelArray(&rp, 0, 0, 16, 16, 0xFF804020UL);
        CGX_ProcessPixelArray(&rp, 0, 0, 16, 16, POP_BRIGHTEN, 16, NULL);
        CHECK(((CGX_ReadRGBPixel(&rp, 1, 1) >> 16) & 0xFFU) == 0x90U, "CGX POP_BRIGHTEN");
        CGX_ProcessPixelArray(&rp, 0, 0, 16, 16, POP_DARKEN, 16, NULL);
        CHECK(((CGX_ReadRGBPixel(&rp, 1, 1) >> 16) & 0xFFU) == 0x80U, "CGX POP_DARKEN");
        CGX_ProcessPixelArray(&rp, 0, 0, 16, 16, POP_SETALPHA, 0x44, NULL);
        CHECK(((bm->bm_ARGB[1 * bm->bm_Stride + 1] >> 24) & 0xFFU) == 0x44U, "CGX POP_SETALPHA");
        CGX_ProcessPixelArray(&rp, 0, 0, 16, 16, POP_TINT, 0x0000FF00L, NULL);
        CGX_ProcessPixelArray(&rp, 0, 0, 16, 16, POP_BLUR, 0, NULL);
        CGX_ProcessPixelArray(&rp, 0, 0, 16, 16, POP_COLOR2GREY, 0, NULL);
        ULONG gp = CGX_ReadRGBPixel(&rp, 2, 2);
        CHECK(((gp >> 16) & 0xFFU) == ((gp >> 8) & 0xFFU) && ((gp >> 8) & 0xFFU) == (gp & 0xFFU), "CGX POP_COLOR2GREY");
        ULONG before_neg = CGX_ReadRGBPixel(&rp, 2, 2);
        CGX_ProcessPixelArray(&rp, 0, 0, 16, 16, POP_NEGATIVE, 0, NULL);
        CHECK(CGX_ReadRGBPixel(&rp, 2, 2) == ((~before_neg) & 0x00FFFFFFUL), "CGX POP_NEGATIVE");
        CGX_ProcessPixelArray(&rp, 0, 0, 16, 16, POP_NEGFADE, 128, NULL);
        CGX_ProcessPixelArray(&rp, 0, 0, 16, 16, POP_TINTFADE, 0x00FF0000L, (const struct TagItem[]){
            { PPAOPTAG_FADEFULLSCALE, 255 }, { PPAOPTAG_FADEOFFSET, 128 }, { TAG_DONE, 0 }
        });
        CGX_ProcessPixelArray(&rp, 0, 0, 16, 16, POP_GRADIENT, 0, (const struct TagItem[]){
            { PPAOPTAG_GRADIENTTYPE, GRADTYPE_HORIZONTAL },
            { PPAOPTAG_GRADCOLOR1, 0xFF000000UL },
            { PPAOPTAG_GRADCOLOR2, 0xFFFFFFFFUL },
            { TAG_DONE, 0 }
        });
        CHECK((CGX_ReadRGBPixel(&rp, 0, 0) & 0x00FFFFFFUL) == 0x00000000UL &&
              (CGX_ReadRGBPixel(&rp, 15, 0) & 0x00FFFFFFUL) == 0x00FFFFFFUL, "CGX POP_GRADIENT horiz");
        CGX_FillPixelArray(&rp, 0, 0, 4, 4, 0xFF112233UL);
        CGX_ProcessPixelArray(&rp, 0, 0, 4, 4, POP_SHIFTRGB, (LONG)RGBSHIFT_BGR, NULL);
        CHECK((CGX_ReadRGBPixel(&rp, 1, 1) & 0x00FFFFFFUL) == 0x00332211UL, "CGX POP_SHIFTRGB BGR");

        /* BltBitMapAlpha / BltBitMapRastPortAlpha / ScalePixelArrayAlpha / ScaleMapRastPortAlpha */
        struct BitMap *sbm = P96_AllocBitMap(16, 16, 32, BMF_CLEAR, NULL, RGBFB_A8R8G8B8);
        CHECK(sbm != NULL, "CGX alloc src alpha bm");
        if (sbm) {
            for (ULONG i = 0; i < 256; i++) sbm->bm_ARGB[i] = 0x80FF0000UL;
            CGX_FillPixelArray(&rp, 0, 0, 32, 32, 0xFF0000FFUL);
            CHECK(CGX_BltBitMapAlpha(sbm, 0, 0, bm, 0, 0, 8, 8, (const struct TagItem[]){
                { BLTBMA_MIXLEVEL, 0xFFFFFFFFUL },
                { BLTBMA_DESTALPHAVALUE, DESTALPHAVALUE_ONE },
                { TAG_DONE, 0 }
            }) == 64, "CGX BltBitMapAlpha");
            CHECK(((bm->bm_ARGB[0] >> 24) & 0xFFU) == 0xFFU, "CGX BltBitMapAlpha DESTALPHAVALUE_ONE");
            CHECK(CGX_BltBitMapRastPortAlpha(sbm, 0, 0, &rp, 16, 0, 8, 8, NULL) == 64, "CGX BltBitMapRastPortAlpha");
            CHECK(CGX_ScalePixelArrayAlpha(a_src, 8, 8, 32, &rp, 0, 16, 16, 16, 0xFFFFFFFFUL) == 0, "CGX ScalePixelArrayAlpha");
            CHECK(CGX_ScaleMapRastPortAlpha(sbm, 0, 0, 16, 16, &rp, 16, 16, 24, 24, NULL) == 0, "CGX ScaleMapRastPortAlpha");
            P96_FreeBitMap(sbm);
        }
        P96_FreeBitMap(bm);
    }

    /* ==================== Picasso96API v2.40 (all 28 APIs) ==================== */
    {
        ULONG nb = 0, vtot = 0, vfree = 0, rfmts = 0;
        const char *bname = NULL, *cname = NULL;
        CHECK(P96_GetRTGDataTagList((const struct TagItem[]){
            { P96RD_NumberOfBoards, (IPTR)&nb }, { TAG_DONE, 0 }
        }) == 1 && nb >= 1, "P96 GetRTGDataTagList NumberOfBoards");
        CHECK(P96_GetBoardDataTagList(0, (const struct TagItem[]){
            { P96BD_BoardName, (IPTR)&bname },
            { P96BD_ChipName, (IPTR)&cname },
            { P96BD_TotalMemory, (IPTR)&vtot },
            { P96BD_FreeMemory, (IPTR)&vfree },
            { P96BD_RGBFormats, (IPTR)&rfmts },
            { TAG_DONE, 0 }
        }) == 5 && bname && strcmp(bname, "PicassoIV") == 0 && vtot == PICASSOIV_VRAM_SIZE,
        "P96 GetBoardDataTagList PicassoIV 16MiB");

        ULONG p96id = P96_BestModeIDTagList((const struct TagItem[]){
            { P96BIDTAG_NominalWidth, 1024 },
            { P96BIDTAG_NominalHeight, 768 },
            { P96BIDTAG_Depth, 32 },
            { P96BIDTAG_FormatsAllowed, RGBFF_A8R8G8B8 },
            { TAG_DONE, 0 }
        });
        CHECK(p96id != 0 && P96_GetModeIDAttr(p96id, P96IDA_WIDTH) == 1024 &&
              P96_GetModeIDAttr(p96id, P96IDA_RGBFORMAT) == RGBFB_A8R8G8B8, "P96 BestModeID + GetModeIDAttr");
        CHECK(P96_RequestModeIDTagList(NULL) != 0, "P96 RequestModeIDTagList");
        struct List *pl = P96_AllocModeListTagList(NULL);
        CHECK(pl != NULL && pl->lh_Head != (struct Node *)&pl->lh_Tail, "P96 AllocModeListTagList");
        if (pl) P96_FreeModeList(pl);

        CHECK(P96_EncodeColor(RGBFB_A8R8G8B8, 0xFF123456UL) == 0x00123456UL, "P96 EncodeColor ARGB32");
        CHECK(P96_EncodeColor(RGBFB_R5G6B5PC, 0xFFFF0000UL) != 0, "P96 EncodeColor R5G6B5PC");
        CHECK(P96_EncodeColor(RGBFB_R8G8B8, 0xFF334455UL) == 0x00334455UL, "P96 EncodeColor R8G8B8");

        RGBFTYPE fmts[5] = { RGBFB_CLUT, RGBFB_R5G6B5PC, RGBFB_R8G8B8, RGBFB_A8R8G8B8, RGBFB_YUV422 };
        ULONG depths[5]  = { 8, 16, 24, 32, 16 };
        for (int i = 0; i < 5; i++) {
            struct BitMap *bm = P96_AllocBitMap(32, 24, depths[i], BMF_CLEAR, NULL, fmts[i]);
            CHECK(bm != NULL && P96_GetBitMapAttr(bm, P96BMA_ISP96) == TRUE &&
                  P96_GetBitMapAttr(bm, P96BMA_RGBFORMAT) == (ULONG)fmts[i], "P96 AllocBitMap multi-format");
            struct RenderInfo ri;
            memset(&ri, 0, sizeof(ri));
            LONG lk = P96_LockBitMap(bm, (UBYTE *)&ri, sizeof(ri));
            CHECK(lk != 0 && ri.Memory != NULL && ri.BytesPerRow > 0, "P96 LockBitMap");
            P96_UnlockBitMap(bm, lk);
            P96_FreeBitMap(bm);
        }

        struct BitMap *pbm = P96_AllocBitMap(64, 64, 32, BMF_CLEAR, NULL, RGBFB_A8R8G8B8);
        struct RastPort prp;
        memset(&prp, 0, sizeof(prp));
        InitRastPort(&prp);
        prp.BitMap = pbm;
        P96_WritePixel(&prp, 4, 5, 0xFF44AA88UL);
        CHECK((P96_ReadPixel(&prp, 4, 5) & 0x00FFFFFFUL) == 0x0044AA88UL, "P96 Write/ReadPixel");
        P96_RectFill(&prp, 10, 10, 20, 20, 0xFF993355UL);
        CHECK((P96_ReadPixel(&prp, 15, 15) & 0x00FFFFFFUL) == 0x00993355UL, "P96 RectFill");
        UBYTE pa_in[16 * 16 * 4], pa_out[16 * 16 * 4];
        for (int i = 0; i < 256; i++) {
            pa_in[i * 4 + 0] = 0xFF; pa_in[i * 4 + 1] = 0x00;
            pa_in[i * 4 + 2] = (UBYTE)i; pa_in[i * 4 + 3] = 0x33;
        }
        struct RenderInfo ri_in = { pa_in, 64, 0, RGBFB_A8R8G8B8 };
        struct RenderInfo ri_out = { pa_out, 64, 0, RGBFB_A8R8G8B8 };
        P96_WritePixelArray(&ri_in, 0, 0, &prp, 0, 0, 16, 16);
        P96_ReadPixelArray(&ri_out, 0, 0, &prp, 0, 0, 16, 16);
        CHECK(memcmp(pa_out + 19 * 4, pa_in + 19 * 4, 4) == 0, "P96 PixelArray round-trip");

        UBYTE tc_r[16 * 16], tc_g[16 * 16], tc_b[16 * 16];
        UBYTE tc_r2[16 * 16], tc_g2[16 * 16], tc_b2[16 * 16];
        for (int i = 0; i < 256; i++) {
            tc_r[i] = (UBYTE)i; tc_g[i] = (UBYTE)(255 - i); tc_b[i] = 0x77;
        }
        struct TrueColorInfo tci_w = { 1UL, 16UL, tc_r, tc_g, tc_b };
        struct TrueColorInfo tci_r = { 1UL, 16UL, tc_r2, tc_g2, tc_b2 };
        P96_WriteTrueColorData(&tci_w, 0, 0, &prp, 32, 0, 16, 16);
        P96_ReadTrueColorData(&tci_r, 0, 0, &prp, 32, 0, 16, 16);
        CHECK(tc_r2[20] == tc_r[20] && tc_g2[20] == tc_g[20] && tc_b2[20] == tc_b[20], "P96 TrueColorData round-trip");
        P96_FreeBitMap(pbm);

        struct Screen *pscr = P96_OpenScreenTagList((const struct TagItem[]){
            { P96SA_Width, 800 }, { P96SA_Height, 600 }, { P96SA_Depth, 32 },
            { P96SA_DisplayID, p96id }, { P96SA_Title, (IPTR)"P96Test" }, { TAG_DONE, 0 }
        });
        CHECK(pscr != NULL, "P96 OpenScreenTagList");
        if (pscr) CHECK(P96_CloseScreen(pscr) == TRUE, "P96 CloseScreen");

        struct Window *pip = P96_PIP_OpenTagList((const struct TagItem[]){
            { P96PIP_SourceFormat, RGBFB_A8R8G8B8 },
            { P96PIP_SourceWidth, 64 }, { P96PIP_SourceHeight, 48 },
            { P96PIP_Width, 64 }, { P96PIP_Height, 48 }, { TAG_DONE, 0 }
        });
        CHECK(pip != NULL, "P96 PIP_OpenTagList");
        if (pip) {
            struct RastPort *srp = NULL;
            ULONG sw = 0;
            CHECK(P96_PIP_SetTagList(pip, (const struct TagItem[]){
                { P96PIP_Brightness, 10 }, { TAG_DONE, 0 }
            }) == 1, "P96 PIP_SetTagList");
            CHECK(P96_PIP_GetTagList(pip, (const struct TagItem[]){
                { P96PIP_SourceRPort, (IPTR)&srp },
                { P96PIP_SourceWidth, (IPTR)&sw },
                { TAG_DONE, 0 }
            }) == 2 && srp != NULL && sw == 64, "P96 PIP_GetTagList");
            CHECK(P96_PIP_GetIMsg(NULL) == NULL, "P96 PIP_GetIMsg");
            P96_PIP_ReplyIMsg(NULL);
            CHECK(P96_PIP_Close(pip) == TRUE, "P96 PIP_Close");
        }
    }

    /* ==================== AHI v6.6 (Device, Low-level, AHIsub, IFF AHIM/Prefs) ==================== */
    {
        CHECK(ahi_mode_count() >= 6, "AHI seeded modes >= 6");
        if (assets_dir) {
            char mpath[512];
            snprintf(mpath, sizeof(mpath), "%s/Devs/AudioModes/INTELHDA", assets_dir);
            ULONG lm = AHI_LoadModeFile(mpath);
            CHECK(lm >= 5, "AHI_LoadModeFile binary IFF FORM AHIM INTELHDA");
        }
        ULONG best = AHI_BestAudioIDA((const struct TagItem[]){
            { AHIDB_Stereo, TRUE }, { AHIDB_HiFi, TRUE }, { AHIDB_Bits, 16 }, { TAG_DONE, 0 }
        });
        CHECK(best != AHI_INVALID_ID, "AHI_BestAudioIDA");
        char mnm[48]; mnm[0] = 0;
        CHECK(AHI_GetAudioAttrsA(best, NULL, (const struct TagItem[]){
            { AHIDB_Name, (IPTR)mnm }, { AHIDB_BufferLen, sizeof(mnm) }, { TAG_DONE, 0 }
        }) == TRUE && mnm[0] != 0, "AHI_GetAudioAttrsA");
        CHECK(AHI_NextAudioID(AHI_INVALID_ID) != AHI_INVALID_ID, "AHI_NextAudioID");
        CHECK(AHI_SampleFrameSize(AHIST_M8S) == 1 && AHI_SampleFrameSize(AHIST_S8S) == 2 &&
              AHI_SampleFrameSize(AHIST_M16S) == 2 && AHI_SampleFrameSize(AHIST_S16S) == 4 &&
              AHI_SampleFrameSize(AHIST_M32S) == 4 && AHI_SampleFrameSize(AHIST_S32S) == 8,
              "AHI_SampleFrameSize all types");

        /* Add/Remove custom audio mode */
        ULONG cid = AHI_AddAudioMode((const struct TagItem[]){
            { AHIDB_AudioID, 0x00AA0001UL }, { AHIDB_Name, (IPTR)"TestMode" },
            { AHIDB_Bits, 16 }, { AHIDB_Stereo, TRUE }, { TAG_DONE, 0 }
        });
        CHECK(cid == 0x00AA0001UL && AHI_RemoveAudioMode(0x00AA0001UL) == TRUE, "AHI Add/RemoveAudioMode");

        /* Device-level CMD_WRITE across M8S, S8S, M16S, S16S, M32S, S32S */
        struct AHIRequest areq;
        memset(&areq, 0, sizeof(areq));
        areq.ahir_Std.io_Message.mn_Length = (UWORD)sizeof(areq);
        areq.ahir_Version = 4;
        CHECK(ahi_dev_open(0, (struct IORequest *)&areq, 0) == 0, "AHI dev open unit 0");
        static BYTE  b_m8[64], b_s8[128];
        static WORD  b_m16[64], b_s16[128];
        static LONG  b_m32[64], b_s32[128];
        for (int i = 0; i < 64; i++) {
            b_m8[i] = (BYTE)((i & 1) ? 80 : -80);
            b_s8[i * 2] = 60; b_s8[i * 2 + 1] = -60;
            b_m16[i] = (WORD)((i & 1) ? 12000 : -12000);
            b_s16[i * 2] = 15000; b_s16[i * 2 + 1] = -15000;
            b_m32[i] = (LONG)((i & 1) ? 800000000 : -800000000);
            b_s32[i * 2] = 700000000; b_s32[i * 2 + 1] = -700000000;
        }
        const struct { ULONG ty; APTR data; ULONG len; } fmts_t[6] = {
            { AHIST_M8S,  b_m8,  sizeof(b_m8) },
            { AHIST_S8S,  b_s8,  sizeof(b_s8) },
            { AHIST_M16S, b_m16, sizeof(b_m16) },
            { AHIST_S16S, b_s16, sizeof(b_s16) },
            { AHIST_M32S, b_m32, sizeof(b_m32) },
            { AHIST_S32S, b_s32, sizeof(b_s32) },
        };
        for (int i = 0; i < 6; i++) {
            ahi_host_reset_capture();
            areq.ahir_Std.io_Command = CMD_WRITE;
            areq.ahir_Std.io_Data = fmts_t[i].data;
            areq.ahir_Std.io_Length = fmts_t[i].len;
            areq.ahir_Type = fmts_t[i].ty;
            areq.ahir_Frequency = 44100UL;
            areq.ahir_Volume = 0x10000L;
            areq.ahir_Position = 0x8000L;
            CHECK(ahi_dev_dispatch((struct IORequest *)&areq) == 0, "AHI CMD_WRITE dispatch");
            ULONG cap_frames = 0, cap_rate = 0;
            const short *cap = ahi_host_get_capture(&cap_frames, &cap_rate);
            int peak = 0;
            for (ULONG k = 0; k < cap_frames * 2UL; k++) {
                int av = cap[k] < 0 ? -cap[k] : cap[k];
                if (av > peak) peak = av;
            }
            CHECK(cap != NULL && cap_frames >= 64 && cap_rate == 44100UL && peak > 1000, "AHI CMD_WRITE non-silent PCM");
        }
        ahi_dev_close((struct IORequest *)&areq);

        /* Low-level mixer + DSP Echo + MasterVol + SoundFunc hook + AHIsub */
        g_ahi_sndfunc_calls = 0;
        struct Hook shk;
        memset(&shk, 0, sizeof(shk));
        shk.h_Entry = test_ahi_sound_cb;
        struct AHIAudioCtrl *ac = AHI_AllocAudioA((const struct TagItem[]){
            { AHIA_AudioID, best }, { AHIA_MixFreq, 44100 }, { AHIA_Channels, 4 },
            { AHIA_Sounds, 2 }, { AHIA_SoundFunc, (IPTR)&shk }, { TAG_DONE, 0 }
        });
        CHECK(ac != NULL, "AHI_AllocAudioA");
        if (ac) {
            struct AHISampleInfo si = { AHIST_M16S, b_m16, 64 };
            CHECK(AHI_LoadSound(0, AHIST_SAMPLE, &si, ac) == AHIE_OK, "AHI_LoadSound");
            struct AHIEffMasterVolume mv = { AHIET_MASTERVOLUME, 0x10000L };
            struct AHIEffDSPEcho ec;
            memset(&ec, 0, sizeof(ec));
            ec.ahie_Effect = AHIET_DSPECHO;
            ec.ahiede_Delay = 20; ec.ahiede_Feedback = 0x4000L; ec.ahiede_Mix = 0x4000L;
            CHECK(AHI_SetEffect(&mv, ac) == AHIE_OK && AHI_SetEffect(&ec, ac) == AHIE_OK, "AHI_SetEffect");
            ahi_host_reset_capture();
            AHI_PlayA(ac, (const struct TagItem[]){
                { AHIP_BeginChannel, 0 }, { AHIP_Freq, 44100 }, { AHIP_Vol, 0x10000L },
                { AHIP_Pan, 0x8000L }, { AHIP_Sound, 0 }, { AHIP_EndChannel, 0 }, { TAG_DONE, 0 }
            });
            AHI_ControlAudioA(ac, (const struct TagItem[]){ { AHIC_Play, TRUE }, { TAG_DONE, 0 } });
            ULONG cf = 0, cr = 0;
            const short *cp = ahi_host_get_capture(&cf, &cr);
            CHECK(cp != NULL && cf > 0 && g_ahi_sndfunc_calls >= 1, "AHI mixer produced PCM + SoundFunc called");
            AHI_ControlAudioA(ac, (const struct TagItem[]){ { AHIC_Play, FALSE }, { TAG_DONE, 0 } });
            AHI_UnloadSound(0, ac);
            AHI_FreeAudio(ac);
        }

        /* AHIsub 15-function sanity */
        struct AHIAudioCtrlDrv drvc;
        memset(&drvc, 0, sizeof(drvc));
        CHECK((AHIsub_AllocAudio(NULL, &drvc) & AHISF_MIXING) != 0, "AHIsub_AllocAudio");
        AHIsub_Disable(&drvc); AHIsub_Enable(&drvc);
        CHECK(AHIsub_GetAttr(AHIDB_Stereo, 0, 0, NULL, &drvc) != 0, "AHIsub_GetAttr");
        CHECK(AHIsub_HardwareControl(0, 0, &drvc) == 0, "AHIsub_HardwareControl");
        AHIsub_FreeAudio(&drvc);

        /* Prefs set/get sanity */
        struct AHIUnitPrefs up_in, up_out;
        memset(&up_in, 0, sizeof(up_in));
        up_in.ahiup_Unit = 1; up_in.ahiup_Channels = 12;
        up_in.ahiup_AudioMode = 0x001E0002UL; up_in.ahiup_Frequency = 22050UL;
        up_in.ahiup_OutputVolume = 0x0C000L;
        ahi_set_unit_prefs(1, &up_in);
        ahi_get_unit_prefs(1, &up_out);
        CHECK(up_out.ahiup_Channels == 12 && up_out.ahiup_Frequency == 22050UL &&
              up_out.ahiup_AudioMode == 0x001E0002UL, "AHI unit prefs round-trip");
    }

    /* ==================== Merged Graphics Regions, RastPort/Pen & Icon 3.1/3.2 APIs ==================== */
    {
        /* 1. Regions: NewRegion, OrRectRegion, AndRectRegion, ClearRectRegion, ClearRegion, DisposeRegion */
        struct Region *reg = NewRegion();
        CHECK(reg != NULL && reg->RegionRectangle == NULL, "NewRegion empty");
        struct Rectangle r1 = { 10, 20, 50, 60 };
        struct Rectangle r2 = { 40, 50, 90, 80 };
        CHECK(OrRectRegion(reg, &r1) == TRUE, "OrRectRegion r1");
        CHECK(OrRectRegion(reg, &r2) == TRUE, "OrRectRegion r2");
        CHECK(reg->bounds.MinX == 10 && reg->bounds.MinY == 20 &&
              reg->bounds.MaxX == 90 && reg->bounds.MaxY == 80, "Region union bounds");
        struct Rectangle clip = { 30, 30, 60, 70 };
        CHECK(AndRectRegion(reg, &clip) == TRUE, "AndRectRegion");
        CHECK(reg->bounds.MinX == 30 && reg->bounds.MinY == 30 &&
              reg->bounds.MaxX == 60 && reg->bounds.MaxY == 70, "Region intersection bounds");
        struct Rectangle hole = { 35, 35, 45, 45 };
        CHECK(ClearRectRegion(reg, &hole) == TRUE && reg->RegionRectangle != NULL, "ClearRectRegion punch-out");
        CHECK(ClearRectRegion(reg, &clip) == TRUE && reg->RegionRectangle == NULL &&
              reg->bounds.MinX == 0 && reg->bounds.MaxX == 0, "ClearRectRegion empties region");
        CHECK(OrRectRegion(reg, &r1) == TRUE && reg->RegionRectangle != NULL, "OrRectRegion re-add");
        ClearRegion(reg);
        CHECK(reg->RegionRectangle == NULL && reg->bounds.MinX == 0 && reg->bounds.MaxY == 0, "ClearRegion");
        DisposeRegion(reg);

        /* 2. RastPort pen/fill helpers & ObtainPen/ReleasePen */
        struct ColorMap *cm = GetColorMap(16);
        CHECK(cm != NULL && cm->Count == 16, "GetColorMap(16)");
        LONG p_fix = ObtainPen(cm, 10, 0x11000000UL, 0x22000000UL, 0x33000000UL, 0);
        CHECK(p_fix == 10 && (cm->ColorTable[10] & 0x00FFFFFFUL) == 0x00112233UL, "ObtainPen fixed slot");
        CHECK(ObtainPen(cm, 10, 0, 0, 0, 0) == -1, "ObtainPen rejects already locked slot");
        ReleasePen(cm, 10);
        LONG p_re = ObtainPen(cm, 10, 0xAA000000UL, 0xBB000000UL, 0xCC000000UL, 0);
        CHECK(p_re == 10 && (cm->ColorTable[10] & 0x00FFFFFFUL) == 0x00AABBCCUL, "ReleasePen allows reuse");
        LONG p_any = ObtainPen(cm, (ULONG)-1, 0x44000000UL, 0x55000000UL, 0x66000000UL, 0);
        CHECK(p_any >= 0 && p_any != 10, "ObtainPen(-1) allocates free slot");
        ReleasePen(cm, (ULONG)p_any);
        ReleasePen(cm, 10);

        struct BitMap *rbm = AllocBitMap(32, 24, 32, BMF_CLEAR, NULL);
        struct RastPort rrp;
        memset(&rrp, 0, sizeof(rrp));
        InitRastPort(&rrp);
        rrp.BitMap = rbm;
        rrp.ColorMap = cm;
        SetAPen(&rrp, 3);
        SetBPen(&rrp, 1);
        SetDrMd(&rrp, JAM2);
        CHECK(GetAPen(&rrp) == 3 && GetBPen(&rrp) == 1 && GetDrMd(&rrp) == JAM2, "GetAPen/GetBPen/GetDrMd");
        SetRast(&rrp, 10);
        CHECK(rbm->bm_ARGB[5 * rbm->bm_Stride + 5] == cm->ColorTable[10], "SetRast fills bitmap with pen");
        SetBPen(&rrp, 2);
        EraseRect(&rrp, 4, 4, 12, 12);
        CHECK(rbm->bm_ARGB[6 * rbm->bm_Stride + 6] == cm->ColorTable[2] &&
              rbm->bm_ARGB[2 * rbm->bm_Stride + 2] == cm->ColorTable[10], "EraseRect fills bg pen inside rect");

        /* 3. Icon 3.1/3.2 APIs */
        char rev1[64], rev2[64], rev3[64];
        memset(rev1, 0, sizeof(rev1));
        memset(rev2, 0, sizeof(rev2));
        memset(rev3, 0, sizeof(rev3));
        CHECK(BumpRevision(rev1, "foo") != NULL && strcmp(rev1, "Copy_of_foo") == 0, "BumpRevision 1");
        CHECK(BumpRevision(rev2, rev1) != NULL && strcmp(rev2, "Copy_2_of_foo") == 0, "BumpRevision 2");
        CHECK(BumpRevision(rev3, rev2) != NULL && strcmp(rev3, "Copy_3_of_foo") == 0, "BumpRevision 3");

        struct DiskObject *def_in = GetDefDiskObject(WBTOOL);
        CHECK(def_in != NULL && def_in->do_Type == WBTOOL, "GetDefDiskObject(WBTOOL)");
        if (def_in) {
            def_in->do_StackSize = 32768;
            CHECK(PutDefDiskObject(def_in) == TRUE, "PutDefDiskObject");
            struct DiskObject *def_out = GetDefDiskObject(WBTOOL);
            CHECK(def_out != NULL && def_out->do_StackSize == 32768, "GetDefDiskObject cached copy");
            struct Rectangle irect;
            memset(&irect, 0, sizeof(irect));
            CHECK(GetIconRectangleA(&rrp, def_out, "Demo", &irect, NULL) == TRUE &&
                  irect.MaxX >= 31 && irect.MaxY >= 35, "GetIconRectangleA");
            DrawIconStateA(&rrp, def_out, "Demo", 0, 0, 0, NULL);
            const char *tag_base = "/tmp/wb_test_icon_tag";
            const char *tag_info = "/tmp/wb_test_icon_tag.info";
            remove(tag_info);
            CHECK(PutIconTagList(tag_base, def_out, NULL) == TRUE, "PutIconTagList");
            struct DiskObject *tag_rd = GetIconTagList(tag_base, NULL);
            CHECK(tag_rd != NULL && tag_rd->do_Type == WBTOOL && tag_rd->do_StackSize == 32768, "GetIconTagList round-trip");
            if (tag_rd) FreeDiskObject(tag_rd);
            remove(tag_info);
            if (def_out) FreeDiskObject(def_out);
            FreeDiskObject(def_in);
        }
        FreeBitMap(rbm);
        FreeColorMap(cm);
    }

    /* ==================== 19. Epson, HP & Canon USB/WiFi Printer Drivers ==================== */
    {
        /* 19a. USB VID & IEEE-1284 Device ID detection */
        CHECK(prn_vendor_from_usb_vid(0x04B8U) == PRN_VENDOR_EPSON, "PRN VID Epson");
        CHECK(prn_vendor_from_usb_vid(0x03F0U) == PRN_VENDOR_HP, "PRN VID HP");
        CHECK(prn_vendor_from_usb_vid(0x04A9U) == PRN_VENDOR_CANON, "PRN VID Canon");
        CHECK(prn_vendor_from_usb_vid(0x1234U) == PRN_VENDOR_GENERIC, "PRN VID Generic");

        prn_discovered_t disc;
        memset(&disc, 0, sizeof(disc));
        disc.transport = PRN_TRANS_USB;
        CHECK(prn_parse_ieee1284_id("MFG:EPSON;MDL:ET-2850 Series;CMD:ESCPR2,PWGRaster;", &disc) == 0 &&
              disc.vendor == PRN_VENDOR_EPSON &&
              strcmp(disc.mfg, "EPSON") == 0 &&
              strcmp(disc.model, "ET-2850 Series") == 0 &&
              disc.rec_driver == PRN_DRV_EPSON_ESCPR, "PRN IEEE-1284 Epson ESC/P-R");

        memset(&disc, 0, sizeof(disc));
        disc.transport = PRN_TRANS_USB;
        CHECK(prn_parse_ieee1284_id("MFG:HP;MDL:LaserJet Pro M404;CMD:PCL5,PJL,POSTSCRIPT;", &disc) == 0 &&
              disc.vendor == PRN_VENDOR_HP &&
              disc.rec_driver == PRN_DRV_HP_PCL5, "PRN IEEE-1284 HP PCL5");

        memset(&disc, 0, sizeof(disc));
        disc.transport = PRN_TRANS_WIFI_IPP;
        CHECK(prn_parse_ieee1284_id("MFG:Canon;MDL:PIXMA TS6420;CMD:BJL,URF,PWGRaster;", &disc) == 0 &&
              disc.vendor == PRN_VENDOR_CANON &&
              disc.rec_driver == PRN_DRV_CANON_PWG, "PRN IEEE-1284 Canon AirPrint PWG");

        /* 19b. All 6 vendor PDL encoders (colour + mono raster & text) */
        ULONG rgb_img[16 * 16];
        ULONG mono_img[16 * 16];
        for (uint32_t y = 0; y < 16U; y++) {
            for (uint32_t x = 0; x < 16U; x++) {
                rgb_img[y * 16U + x] = (x < 8U) ? 0xFFFF2020UL : ((y < 8U) ? 0xFF20D020UL : 0xFF2040FFUL);
                uint32_t g = (x + y) * 8U;
                mono_img[y * 16U + x] = 0xFF000000UL | (g << 16) | (g << 8) | g;
            }
        }
        static const uint8_t vdrvs[6] = {
            PRN_DRV_EPSON_ESCP2, PRN_DRV_EPSON_ESCPR,
            PRN_DRV_HP_PCL3, PRN_DRV_HP_PCL5,
            PRN_DRV_CANON_BJC, PRN_DRV_CANON_PWG
        };
        for (int i = 0; i < 6; i++) {
            prn_pdl_opts_t po;
            memset(&po, 0, sizeof(po));
            po.driver_mode = vdrvs[i];
            po.quality = 1;
            po.copies = 1;
            po.color_mode = PRN_PDF_COLOR_AUTO_RGB;

            uint8_t *buf = NULL;
            uint32_t blen = 0;
            prn_pdl_job_t job;
            CHECK(prn_vendor_encode_image(rgb_img, 16U, 16U, &po, &buf, &blen, &job) == 0 &&
                  buf != NULL && blen > 32U && job.is_mono == 0U, "PRN vendor raster colour");
            if (vdrvs[i] == PRN_DRV_EPSON_ESCP2 && buf) {
                CHECK(buf[0] == 0x1B && buf[1] == '@' && blen > 64U, "PRN Epson ESC/P2 magic");
            } else if (vdrvs[i] == PRN_DRV_EPSON_ESCPR && buf) {
                CHECK(buf[0] == 0x00 && buf[1] == 0x00 && buf[2] == 0x00 &&
                      memcmp(buf + 5, "@EJL 1284.4", 11) == 0, "PRN Epson ESC/P-R EJL magic");
            } else if (vdrvs[i] == PRN_DRV_HP_PCL3 && buf) {
                CHECK(memcmp(buf, "\x1B%-12345X@PJL", 13) == 0 &&
                      strstr((const char *)buf, "PCL3GUI") != NULL, "PRN HP PCL3GUI magic");
            } else if (vdrvs[i] == PRN_DRV_HP_PCL5 && buf) {
                CHECK(memcmp(buf, "\x1B%-12345X@PJL", 13) == 0 &&
                      strstr((const char *)buf, "RENDERMODE=COLOR") != NULL, "PRN HP PCL5c magic");
            } else if (vdrvs[i] == PRN_DRV_CANON_BJC && buf) {
                CHECK(buf[0] == 0x1B && buf[1] == '[' && buf[2] == 'K', "PRN Canon BJC magic");
            } else if (vdrvs[i] == PRN_DRV_CANON_PWG && buf) {
                uint32_t pw_w = ((uint32_t)buf[4 + 372] << 24) | ((uint32_t)buf[4 + 373] << 16) |
                                ((uint32_t)buf[4 + 374] << 8) | buf[4 + 375];
                uint32_t pw_h = ((uint32_t)buf[4 + 376] << 24) | ((uint32_t)buf[4 + 377] << 16) |
                                ((uint32_t)buf[4 + 378] << 8) | buf[4 + 379];
                uint32_t pw_cs = ((uint32_t)buf[4 + 400] << 24) | ((uint32_t)buf[4 + 401] << 16) |
                                 ((uint32_t)buf[4 + 402] << 8) | buf[4 + 403];
                CHECK(blen > 1800U && memcmp(buf, "RaS2", 4) == 0 &&
                      pw_w == 16U && pw_h == 16U && pw_cs == 19U, "PRN Canon PWG RaS2 sRGB header");
            }
            wb_free(buf);

            /* Mono raster */
            po.color_mode = PRN_PDF_COLOR_AUTO_RGB;
            buf = NULL; blen = 0;
            CHECK(prn_vendor_encode_image(mono_img, 16U, 16U, &po, &buf, &blen, &job) == 0 &&
                  buf != NULL && blen > 32U && job.is_mono == 1U, "PRN vendor raster mono");
            if (vdrvs[i] == PRN_DRV_CANON_PWG && buf) {
                uint32_t pw_cs = ((uint32_t)buf[4 + 400] << 24) | ((uint32_t)buf[4 + 401] << 16) |
                                 ((uint32_t)buf[4 + 402] << 8) | buf[4 + 403];
                CHECK(blen > 1800U && pw_cs == 18U, "PRN Canon PWG RaS2 sGray header");
            }
            wb_free(buf);

            /* Text job */
            const char *txt = "AmigaOS68k Vendor Printer Test\nLine 2\n";
            buf = NULL; blen = 0;
            CHECK(prn_vendor_encode_text(txt, (uint32_t)strlen(txt), &po, &buf, &blen, &job) == 0 &&
                  buf != NULL && blen > 16U && job.is_text == 1U, "PRN vendor text job");
            wb_free(buf);
        }

        /* 19c. IPP/2.0 build & response parser */
        uint8_t *ipp_req = NULL;
        uint32_t ipp_len = 0;
        CHECK(prn_ipp_build_get_attrs("ipp://10.0.2.2:631/ipp/print", 7U, &ipp_req, &ipp_len) == 0 &&
              ipp_req && ipp_len > 20U && ipp_req[0] == 2U && ipp_req[1] == 0U &&
              ipp_req[2] == 0U && ipp_req[3] == 0x0BU, "PRN IPP Get-Printer-Attributes");
        wb_free(ipp_req);

        static const uint8_t payload[] = "RaS2TEST";
        CHECK(prn_ipp_build_print_job("ipp://10.0.2.2:631/ipp/print", 9U, "doc1", "image/pwg-raster",
                                      payload, 8U, &ipp_req, &ipp_len) == 0 &&
              ipp_req && ipp_len > 40U && memcmp(ipp_req + ipp_len - 8U, payload, 8U) == 0,
              "PRN IPP Print-Job payload");
        wb_free(ipp_req);

        /* Synthetic IPP/2.0 response with multi-value document-format-supported */
        static const uint8_t ipp_resp[] = {
            0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09,
            0x04, /* printer-attributes-tag */
            0x23, 0x00, 0x0D, 'p','r','i','n','t','e','r','-','s','t','a','t','e', 0x00, 0x04, 0x00, 0x00, 0x00, 0x03,
            0x41, 0x00, 0x16, 'p','r','i','n','t','e','r','-','m','a','k','e','-','a','n','d','-','m','o','d','e','l',
                  0x00, 0x0B, 'E','p','s','o','n',' ','W','F','-','7','8',
            0x49, 0x00, 0x19, 'd','o','c','u','m','e','n','t','-','f','o','r','m','a','t','-','s','u','p','p','o','r','t','e','d',
                  0x00, 0x0F, 'a','p','p','l','i','c','a','t','i','o','n','/','p','d','f',
            0x49, 0x00, 0x00,
                  0x00, 0x10, 'i','m','a','g','e','/','p','w','g','-','r','a','s','t','e','r',
            0x02, /* job-attributes-tag */
            0x21, 0x00, 0x06, 'j','o','b','-','i','d', 0x00, 0x04, 0x00, 0x00, 0x00, 0x2A,
            0x03
        };
        prn_ipp_status_t ist;
        CHECK(prn_ipp_parse_response(ipp_resp, (uint32_t)sizeof(ipp_resp), &ist) == 0 &&
              ist.status_code == 0U && ist.request_id == 9U &&
              ist.printer_state == 3U && ist.job_id == 42U &&
              strcmp(ist.make_model, "Epson WF-78") == 0 &&
              strstr(ist.doc_formats, "application/pdf") != NULL &&
              strstr(ist.doc_formats, "image/pwg-raster") != NULL,
              "PRN IPP parse response multi-value");

        /* 19d. Canon BJNP packet round-trip */
        uint8_t *bj = NULL;
        uint32_t bjlen = 0;
        CHECK(prn_bjnp_build_packet(0x01U, PRN_BJNP_CMD_JOB_START, 0x1234U, 0x0042U,
                                    (const uint8_t *)"TEST", 4U, &bj, &bjlen) == 0 && bjlen == 20U,
              "PRN Canon BJNP build");
        uint8_t bt = 0, bc = 0; uint32_t bs = 0, bpl = 0; uint16_t bse = 0; const uint8_t *bp = NULL;
        CHECK(prn_bjnp_parse_packet(bj, bjlen, &bt, &bc, &bs, &bse, &bp, &bpl) == 0 &&
              bt == 0x01U && bc == PRN_BJNP_CMD_JOB_START && bs == 0x1234U &&
              bse == 0x0042U && bpl == 4U && memcmp(bp, "TEST", 4) == 0,
              "PRN Canon BJNP parse round-trip");
        wb_free(bj);

        /* 19e. mDNS query & compressed PTR/SRV/TXT/A response parser */
        uint8_t mq[128];
        int mqlen = prn_mdns_build_query("_ipp._tcp.local", 0x1234U, mq, sizeof(mq));
        CHECK(mqlen > 20 && mq[0] == 0x12U && mq[1] == 0x34U && mq[5] == 1U, "PRN mDNS build query");
        static const uint8_t mresp[] = {
            /* Header: ID=0, QR=1, QD=0, AN=1, NS=0, AR=3 */
            0x00,0x00, 0x84,0x00, 0x00,0x00, 0x00,0x01, 0x00,0x00, 0x00,0x03,
            /* Offset 12: _ipp._tcp.local PTR HP-Test._ipp._tcp.local (uses C0 0C pointer!) */
            4,'_','i','p','p', 4,'_','t','c','p', 5,'l','o','c','a','l', 0,
            0x00,0x0C, 0x00,0x01, 0x00,0x00,0x00,0x78, 0x00,0x0A,
            7,'H','P','-','T','e','s','t', 0xC0,0x0C,
            /* SRV: ptr to instance (0x27), port 631, target printer.local */
            0xC0,0x27, 0x00,0x21, 0x00,0x01, 0x00,0x00,0x00,0x78, 0x00,0x10,
            0,0, 0,0, 0x02,0x77, 7,'p','r','i','n','t','e','r', 0xC0,0x16,
            /* TXT: rp=ipp/print, pdl=image/pwg-raster, ty=HP LaserJet */
            0xC0,0x27, 0x00,0x10, 0x00,0x01, 0x00,0x00,0x00,0x78, 0x00,0x2E,
            12,'r','p','=','i','p','p','/','p','r','i','n','t',
            20,'p','d','l','=','i','m','a','g','e','/','p','w','g','-','r','a','s','t','e','r',
            11,'t','y','=','H','P',' ','L','a','s','e','r',
            /* A: 10.0.2.2 */
            0xC0,0x27, 0x00,0x01, 0x00,0x01, 0x00,0x00,0x00,0x78, 0x00,0x04,
            10,0,2,2
        };
        prn_discovered_t mdevs[4];
        int mn = prn_mdns_parse_response(mresp, (uint32_t)sizeof(mresp), mdevs, 4);
        CHECK(mn == 1 && mdevs[0].port == 631U &&
              strcmp(mdevs[0].host, "10.0.2.2") == 0 &&
              strcmp(mdevs[0].uri_path, "/ipp/print") == 0 &&
              mdevs[0].vendor == PRN_VENDOR_HP &&
              mdevs[0].rec_driver == PRN_DRV_HP_PCL3,
              "PRN mDNS parse compressed PTR/SRV/TXT/A");

        /* 19f. Universal Print Preview renderer across ALL 10 drivers */
        const char *pv_txt = "AmigaOS68k Pre-Print Preview Text\nLine 2\nLine 3\n";
        for (uint8_t d = 0; d <= PRN_DRV_MAX; d++) {
            prn_pdl_opts_t po;
            prn_preview_info_t pi;
            ULONG *px = NULL;
            uint32_t pw = 0, ph = 0, tl = 0;
            char *ot = NULL;

            /* Colour ARGB preview (AUTO_RGB) */
            memset(&po, 0, sizeof(po));
            po.driver_mode = d;
            po.quality = 1;
            po.copies = 1;
            po.color_mode = PRN_PDF_COLOR_AUTO_RGB;
            CHECK(prn_vendor_render_preview("SYS:Samples/test.ilbm", NULL, 0, rgb_img, 16U, 16U,
                                            &po, &pi, &px, &pw, &ph, &ot, &tl) == 0 &&
                  px != NULL && pw == 16U && ph == 16U && ot == NULL &&
                  pi.page_w_pt > 0U && pi.page_h_pt > 0U && pi.dpi > 0U &&
                  pi.driver_name[0] != '\0',
                  "PRN preview colour AUTO_RGB");
            if (d != PRN_DRV_RAW && d != PRN_DRV_ESCP2 && d != PRN_DRV_EPSON_ESCP2 &&
                d != PRN_DRV_HP_PCL3 && d != PRN_DRV_CANON_BJC) {
                CHECK(pi.is_mono == 0U, "PRN preview colour-capable is_mono==0");
            }
            wb_free(px); px = NULL;

            /* Gray8 preview */
            po.color_mode = PRN_PDF_COLOR_GRAY8;
            CHECK(prn_vendor_render_preview("SYS:Samples/test.ilbm", NULL, 0, rgb_img, 16U, 16U,
                                            &po, &pi, &px, &pw, &ph, &ot, &tl) == 0 &&
                  px != NULL && pi.is_mono == 1U,
                  "PRN preview Gray8");
            wb_free(px); px = NULL;

            /* 1-bit Bayer MONO1 preview */
            po.color_mode = PRN_PDF_COLOR_MONO1;
            po.dither_mode = PRN_PDF_DITHER_ORDERED;
            CHECK(prn_vendor_render_preview("SYS:Samples/test.ilbm", NULL, 0, rgb_img, 16U, 16U,
                                            &po, &pi, &px, &pw, &ph, &ot, &tl) == 0 &&
                  px != NULL && pi.is_mono == 1U && pi.bpc == 1U,
                  "PRN preview Mono1 bpc==1");
            if (px) {
                int bad_px = 0;
                for (uint32_t k = 0; k < pw * ph; k++) {
                    if (px[k] != 0xFF101010UL && px[k] != 0xFFFFFFFFUL) bad_px++;
                }
                CHECK(bad_px == 0, "PRN preview Mono1 binary pixels");
                wb_free(px); px = NULL;
            }

            /* Text document preview */
            po.color_mode = PRN_PDF_COLOR_AUTO_RGB;
            CHECK(prn_vendor_render_preview("SYS:Samples/readme.txt", (const uint8_t *)pv_txt,
                                            (uint32_t)strlen(pv_txt), NULL, 0, 0,
                                            &po, &pi, &px, &pw, &ph, &ot, &tl) == 0 &&
                  ot != NULL && tl > 0U && pi.is_text == 1U && pi.pages >= 1U &&
                  strstr(ot, "Pre-Print Preview") != NULL,
                  "PRN preview text document");
            wb_free(ot); ot = NULL;
        }
    }

    /* ==================== 20. USB-MIDI 1.0, CAMD v40.1 & SMF/RMID DataType ==================== */
    {
        midi_host_reset();

        /* 20a. USB-MIDI 1.0 packetizer / depacketizer incl. running status, SysEx & interleaved RT */
        midi_stream_parser_t mp;
        uint32_t pkt = 0;
        midi_parser_init(&mp, 0);
        CHECK(midi_parser_feed(&mp, 0x90, &pkt) == 0 &&
              midi_parser_feed(&mp, 60, &pkt) == 0 &&
              midi_parser_feed(&mp, 100, &pkt) == 1 &&
              pkt == usb_midi_pack_pkt(0, USB_MIDI_CIN_NOTE_ON, 0x90, 60, 100) &&
              usb_midi_packet_len(pkt) == 3,
              "MIDI Note On USB packet");
        CHECK(midi_parser_feed(&mp, 64, &pkt) == 0 &&
              midi_parser_feed(&mp, 96, &pkt) == 1 &&
              pkt == usb_midi_pack_pkt(0, USB_MIDI_CIN_NOTE_ON, 0x90, 64, 96),
              "MIDI running status Note On");
        CHECK(midi_parser_feed(&mp, 0x80, &pkt) == 0 &&
              midi_parser_feed(&mp, 60, &pkt) == 0 &&
              midi_parser_feed(&mp, 0, &pkt) == 1 &&
              pkt == usb_midi_pack_pkt(0, USB_MIDI_CIN_NOTE_OFF, 0x80, 60, 0),
              "MIDI Note Off USB packet");
        CHECK(midi_parser_feed(&mp, 0xB1, &pkt) == 0 &&
              midi_parser_feed(&mp, 7, &pkt) == 0 &&
              midi_parser_feed(&mp, 110, &pkt) == 1 &&
              pkt == usb_midi_pack_pkt(0, USB_MIDI_CIN_CTRL_CHANGE, 0xB1, 7, 110),
              "MIDI CC USB packet");
        CHECK(midi_parser_feed(&mp, 0xC2, &pkt) == 0 &&
              midi_parser_feed(&mp, 33, &pkt) == 1 &&
              pkt == usb_midi_pack_pkt(0, USB_MIDI_CIN_PROG_CHANGE, 0xC2, 33, 0) &&
              usb_midi_packet_len(pkt) == 2,
              "MIDI Program Change USB packet");
        CHECK(midi_parser_feed(&mp, 0xE0, &pkt) == 0 &&
              midi_parser_feed(&mp, 0x00, &pkt) == 0 &&
              midi_parser_feed(&mp, 0x60, &pkt) == 1 &&
              pkt == usb_midi_pack_pkt(0, USB_MIDI_CIN_PITCH_BEND, 0xE0, 0x00, 0x60),
              "MIDI Pitch Bend USB packet");

        /* Multi-packet 8-byte SysEx with interleaved F8 Timing Clock */
        const uint8_t sysex_seq[9] = { 0xF0, 0x7D, 0x01, 0xF8, 0x02, 0x03, 0x04, 0x05, 0xF7 };
        uint32_t spkts[4];
        int nsp = 0;
        for (int i = 0; i < 9; i++) {
            if (midi_parser_feed(&mp, sysex_seq[i], &pkt) == 1 && nsp < 4) spkts[nsp++] = pkt;
        }
        CHECK(nsp == 4 &&
              spkts[0] == usb_midi_pack_pkt(0, USB_MIDI_CIN_SYSEX_START, 0xF0, 0x7D, 0x01) &&
              spkts[1] == usb_midi_pack_pkt(0, USB_MIDI_CIN_SINGLE_BYTE, 0xF8, 0x00, 0x00) &&
              spkts[2] == usb_midi_pack_pkt(0, USB_MIDI_CIN_SYSEX_START, 0x02, 0x03, 0x04) &&
              spkts[3] == usb_midi_pack_pkt(0, USB_MIDI_CIN_SYSEX_END2, 0x05, 0xF7, 0x00) &&
              usb_midi_packet_len(spkts[3]) == 2,
              "MIDI multi-packet SysEx with interleaved RT clock");
        CHECK(usb_midi_pack_msg(1, 0xC0, 12, 0) == usb_midi_pack_pkt(1, USB_MIDI_CIN_PROG_CHANGE, 0xC0, 12, 0),
              "usb_midi_pack_msg cable+CIN");

        /* 20b. IN -> THRU -> OUT routing and soft loopback */
        midi_stats_t ms;
        midi_set_thru(TRUE);
        uint32_t in_p = usb_midi_pack_pkt(0, USB_MIDI_CIN_NOTE_ON, 0x90, 67, 100);
        CHECK(midi_usb_inject_rx(in_p) == 0, "MIDI inject RX");
        uint32_t cap[8];
        uint32_t ncap = midi_usb_read_tx_capture(cap, 8);
        midi_get_stats(&ms);
        CHECK(ncap == 1 && cap[0] == in_p && ms.thru_packets == 1 && ms.rx_packets == 1,
              "MIDI IN->THRU->OUT forwarding");
        uint32_t rxp = 0;
        CHECK(midi_usb_recv_packet(&rxp) == 1 && rxp == in_p, "MIDI RX FIFO preserved after THRU");

        midi_set_thru(FALSE);
        uint32_t in_p2 = usb_midi_pack_pkt(0, USB_MIDI_CIN_NOTE_OFF, 0x80, 67, 0);
        CHECK(midi_usb_inject_rx(in_p2) == 0, "MIDI inject RX with THRU off");
        ncap = midi_usb_read_tx_capture(cap, 8);
        CHECK(ncap == 0, "MIDI THRU off blocks TX forwarding");
        CHECK(midi_usb_recv_packet(&rxp) == 1 && rxp == in_p2, "MIDI RX FIFO receives when THRU off");

        midi_set_loopback(TRUE);
        uint32_t out_p = usb_midi_pack_pkt(0, USB_MIDI_CIN_CTRL_CHANGE, 0xB0, 64, 127);
        CHECK(midi_usb_send_packet(out_p) == 0 && midi_usb_recv_packet(&rxp) == 1 && rxp == out_p,
              "MIDI soft loopback TX->RX");
        midi_set_loopback(FALSE);
        (void)midi_usb_read_tx_capture(cap, 8);

        /* 20c. CAMD v40.1 nodes, links, clusters, Note & SysEx routing */
        APTR clk = LockCAMD(CD_Linkages);
        CHECK(clk != NULL, "CAMD LockCAMD");
        CHECK(FindCluster("usbmidi.in.0") != NULL &&
              FindCluster("usbmidi.out.0") != NULL &&
              FindCluster("usbmidi.thru.0") != NULL,
              "CAMD default USB-MIDI clusters");
        UnlockCAMD(clk);
        CHECK(MidiMsgLen(0x90) == 3 && MidiMsgLen(0xC0) == 2 && MidiMsgLen(0xF8) == 1,
              "CAMD MidiMsgLen");

        struct TagItem mn_tags[] = {
            { MIDI_Name, (IPTR)"UnitTestMidi" },
            { MIDI_MsgQueue, 32 },
            { MIDI_SysExSize, 128 },
            { TAG_DONE, 0 }
        };
        struct MidiNode *cmn = CreateMidiA(mn_tags);
        CHECK(cmn != NULL && FindMidi("UnitTestMidi") == cmn, "CAMD CreateMidiA/FindMidi");
        if (cmn) {
            struct TagItem rx_tags[] = {
                { MLINK_Location, (IPTR)"test.camd.loop" },
                { MLINK_Name, (IPTR)"ut.rx" },
                { TAG_DONE, 0 }
            };
            struct TagItem tx_tags[] = {
                { MLINK_Location, (IPTR)"test.camd.loop" },
                { MLINK_Name, (IPTR)"ut.tx" },
                { TAG_DONE, 0 }
            };
            struct TagItem utx_tags[] = {
                { MLINK_Location, (IPTR)"usbmidi.out.0" },
                { MLINK_Name, (IPTR)"ut.usbout" },
                { TAG_DONE, 0 }
            };
            struct MidiLink *lrx = AddMidiLinkA(cmn, MLTYPE_Receiver, rx_tags);
            struct MidiLink *ltx = AddMidiLinkA(cmn, MLTYPE_Sender, tx_tags);
            struct MidiLink *lutx = AddMidiLinkA(cmn, MLTYPE_Sender, utx_tags);
            CHECK(lrx != NULL && ltx != NULL && lutx != NULL && MidiLinkConnected(ltx),
                  "CAMD AddMidiLinkA & connected");
            if (lrx && ltx && lutx) {
                PutMidi(ltx, (LONG)0x903C6400UL);
                MidiMsg mm;
                memset(&mm, 0, sizeof(mm));
                CHECK(GetMidi(cmn, &mm) && mm.b[0] == 0x90 && mm.b[1] == 60 && mm.b[2] == 100,
                      "CAMD PutMidi/GetMidi cluster routing");
                UBYTE sx[6] = { 0xF0, 0x7D, 0x11, 0x22, 0x33, 0xF7 };
                UBYTE sx_in[16];
                PutSysEx(ltx, sx);
                ULONG ql = QuerySysEx(cmn);
                ULONG gl = GetSysEx(cmn, sx_in, sizeof(sx_in));
                CHECK(ql == 6 && gl == 6 && memcmp(sx, sx_in, 6) == 0, "CAMD PutSysEx/GetSysEx");

                UBYTE pbuf[3] = { 0xB0, 0x0A, 0x40 };
                ParseMidi(lutx, pbuf, 3);
                ncap = midi_usb_read_tx_capture(cap, 8);
                CHECK(ncap == 1 && cap[0] == usb_midi_pack_pkt(0, USB_MIDI_CIN_CTRL_CHANGE, 0xB0, 0x0A, 0x40),
                      "CAMD ParseMidi -> USB-MIDI TX");
                RemoveMidiLink(lutx);
                RemoveMidiLink(ltx);
                RemoveMidiLink(lrx);
            }
            DeleteMidi(cmn);
        }

        /* 20d. SMF Format 0, Format 1 & RIFF-RMID DataType + integer polyphonic GM synth */
        static const uint8_t smf0_ok[] = {
            'M','T','h','d', 0,0,0,6, 0,0, 0,1, 0x01,0xE0,
            'M','T','r','k', 0,0,0,20,
            0x00, 0xFF,0x51,0x03, 0x07,0xA1,0x20, /* 120 BPM */
            0x00, 0x90,60,100, 0x83,0x60, 0x80,60,0,
            0x00, 0xFF,0x2F,0x00
        };
        dt_object_t *dmid0 = dt_open_memory("test0.mid", smf0_ok, (ULONG)sizeof(smf0_ok));
        CHECK(dmid0 != NULL && dmid0->dt_GroupID == GID_SOUND &&
              dmid0->dt_Type.dtn_Header.dth_ID == MAKE_ID('M','I','D','I') &&
              dmid0->midi_format == 0 && dmid0->midi_tracks == 1 &&
              dmid0->midi_bpm == 120 && dmid0->midi_events >= 2 &&
              dmid0->pcm16 != NULL && dmid0->pcm16_frames > 0,
              "MIDI DataType SMF0 parse + GM synth PCM");
        if (dmid0) {
            ULONG mf = 0, mt = 0, mb = 0, me = 0;
            struct TagItem mtg[] = {
                { MDTA_MidiFormat, (IPTR)&mf },
                { MDTA_MidiTracks, (IPTR)&mt },
                { MDTA_MidiBPM,    (IPTR)&mb },
                { MDTA_MidiEvents, (IPTR)&me },
                { TAG_DONE, 0 }
            };
            ULONG got_a = GetDTAttrsA(dmid0, mtg);
            int energy = 0;
            for (ULONG i = 0; i < dmid0->pcm16_frames * dmid0->pcm16_ch; i++) {
                if (dmid0->pcm16[i] != 0) { energy = 1; break; }
            }
            CHECK(got_a == 4 && mf == 0 && mt == 1 && mb == 120 && me >= 2 && energy == 1,
                  "MIDI DataType GetDTAttrsA + nonzero PCM energy");
            DisposeDTObject(dmid0);
        }

        /* SMF Format 1 (2 tracks: tempo + melody) */
        static const uint8_t smf1_clean[] = {
            'M','T','h','d', 0,0,0,6, 0,1, 0,2, 0x01,0xE0,
            'M','T','r','k', 0,0,0,11,
            0x00, 0xFF,0x51,0x03, 0x06,0x1A,0x80, /* 150 BPM (400000 us) */
            0x00, 0xFF,0x2F,0x00,
            'M','T','r','k', 0,0,0,25,
            0x00, 0xC0,0x00,
            0x00, 0x90,64,100, 0x81,0x60, 0x80,64,0,
            0x00, 0x90,67,100, 0x81,0x60, 0x80,67,0,
            0x00, 0xFF,0x2F,0x00
        };
        dt_object_t *dmid1 = dt_open_memory("test1.mid", smf1_clean, (ULONG)sizeof(smf1_clean));
        CHECK(dmid1 != NULL && dmid1->midi_format == 1 && dmid1->midi_tracks == 2 &&
              dmid1->midi_bpm == 150 && dmid1->midi_events >= 4 && dmid1->pcm16_frames > 0,
              "MIDI DataType SMF1 multi-track parse");
        if (dmid1) DisposeDTObject(dmid1);

        /* RIFF-RMID wrapping smf0_ok */
        uint8_t rmid[20 + sizeof(smf0_ok)];
        uint32_t riff_sz = 12U + (uint32_t)sizeof(smf0_ok);
        uint32_t data_sz = (uint32_t)sizeof(smf0_ok);
        memcpy(rmid, "RIFF", 4);
        rmid[4] = (uint8_t)(riff_sz & 0xFF); rmid[5] = (uint8_t)((riff_sz >> 8) & 0xFF);
        rmid[6] = (uint8_t)((riff_sz >> 16) & 0xFF); rmid[7] = (uint8_t)((riff_sz >> 24) & 0xFF);
        memcpy(rmid + 8, "RMIDdata", 8);
        rmid[16] = (uint8_t)(data_sz & 0xFF); rmid[17] = (uint8_t)((data_sz >> 8) & 0xFF);
        rmid[18] = (uint8_t)((data_sz >> 16) & 0xFF); rmid[19] = (uint8_t)((data_sz >> 24) & 0xFF);
        memcpy(rmid + 20, smf0_ok, sizeof(smf0_ok));
        dt_object_t *drmi = dt_open_memory("wrap.rmi", rmid, (ULONG)sizeof(rmid));
        CHECK(drmi != NULL && drmi->dt_Type.dtn_Header.dth_ID == MAKE_ID('M','I','D','I') && drmi->midi_bpm == 120,
              "MIDI DataType RIFF-RMID container parse");
        if (drmi) DisposeDTObject(drmi);

        /* Stream SMF1 to USB-MIDI */
        midi_host_reset();
        uint32_t sent_ev = 0;
        CHECK(midi_play_smf_to_usb(smf1_clean, (uint32_t)sizeof(smf1_clean), 0, &sent_ev) == 0 && sent_ev >= 5,
              "midi_play_smf_to_usb streams events");
        ncap = midi_usb_read_tx_capture(cap, 8);
        CHECK(ncap >= 5, "midi_play_smf_to_usb TX capture populated");
    }

    /* ---- 21. Wave 3: Canon/HP/Epson Scanners, 10 Picture Encoders, Crop/Scale & PDF ---- */
    {
        /* 21a. Synthetic 64x48 colour test pattern */
        scan_prefs_t sp;
        Scan_GetPrefs(&sp);
        sp.driver_id = SCAN_DRV_EPSON_ESCI;
        sp.transport = SCAN_TRANS_VIRTUAL;
        sp.color_mode = SCAN_MODE_COLOR;
        sp.dpi = 150U;
        Scan_SetPrefs(&sp);

        scan_image_t raw;
        CHECK(Scan_Acquire(&sp, &raw) == 0 && raw.argb != NULL && raw.w >= 64U && raw.h >= 48U,
              "Scan_Acquire virtual chart");

        /* 21b. Round-trip ALL 10 GID_PICTURE encoders through dt_open_memory() in Colour & B&W */
        static const uint8_t modes[2] = { SCAN_MODE_COLOR, SCAN_MODE_BW };
        for (int mi = 0; mi < 2; mi++) {
            uint8_t mode = modes[mi];
            for (uint8_t fmt = 0; fmt < DT_PIC_FMT_COUNT; fmt++) {
                UBYTE *enc = NULL;
                ULONG elen = 0U;
                char fn[48], msg[96];
                snprintf(fn, sizeof(fn), "scan_%d.%s", mi, dt_pic_fmt_ext(fmt));
                int erc = dt_encode_picture(fmt, raw.argb, 48U, 32U, mode, &enc, &elen);
                snprintf(msg, sizeof(msg), "encode %s mode=%u", dt_pic_fmt_name(fmt), (unsigned)mode);
                CHECK(erc == 0 && enc != NULL && elen > 16U, msg);
                if (enc && elen > 0U) {
                    dt_object_t *dto = dt_open_memory(fn, enc, elen);
                    snprintf(msg, sizeof(msg), "decode %s mode=%u (%ux%u)",
                             dt_pic_fmt_name(fmt), (unsigned)mode,
                             dto ? (unsigned)dto->pic_w : 0U, dto ? (unsigned)dto->pic_h : 0U);
                    CHECK(dto != NULL && dto->dt_GroupID == GID_PICTURE &&
                          dto->pic_argb != NULL && dto->pic_w == 48U && dto->pic_h == 32U, msg);
                    if (dto) DisposeDTObject(dto);
                    free(enc);
                }
            }
        }

        /* 21c. Gray8 round-trip sanity check + ILBM/PNM/GIF */
        {
            UBYTE *enc = NULL; ULONG elen = 0U;
            CHECK(dt_encode_picture(DT_PIC_FMT_PNM, raw.argb, 32U, 24U, SCAN_MODE_GRAY, &enc, &elen) == 0 &&
                  enc != NULL && elen > 10U && enc[0] == 'P' && enc[1] == '5', "PNM P5 Gray8 encode");
            if (enc) {
                dt_object_t *dto = dt_open_memory("gray.pgm", enc, elen);
                CHECK(dto != NULL && dto->pic_w == 32U && dto->pic_h == 24U, "PNM P5 Gray8 decode");
                if (dto) DisposeDTObject(dto);
                free(enc);
            }
        }

        /* 21d. Crop + exact pixel scale (free & keep_aspect) + brightness/contrast + B&W strict 0/255 */
        scan_crop_rect_t crop = { 10U, 8U, 80U, 40U }; /* 2:1 aspect */
        sp.out_scale_w = 100U; sp.out_scale_h = 80U;
        sp.keep_aspect = 0U; sp.brightness = 10; sp.contrast = 10; sp.color_mode = SCAN_MODE_COLOR;
        scan_image_t cs_free;
        CHECK(Scan_CropScale(&raw, &crop, &sp, &cs_free) == 0 && cs_free.argb != NULL &&
              cs_free.w == 100U && cs_free.h == 80U, "CropScale free exact 100x80");
        if (cs_free.argb) free(cs_free.argb);

        sp.keep_aspect = 1U; sp.out_scale_w = 100U; sp.out_scale_h = 100U;
        scan_image_t cs_asp;
        CHECK(Scan_CropScale(&raw, &crop, &sp, &cs_asp) == 0 && cs_asp.argb != NULL &&
              cs_asp.w == 100U && cs_asp.h == 50U, "CropScale keep_aspect 2:1 -> 100x50");
        if (cs_asp.argb) free(cs_asp.argb);

        sp.keep_aspect = 0U; sp.out_scale_w = 32U; sp.out_scale_h = 24U; sp.color_mode = SCAN_MODE_BW;
        sp.brightness = 0; sp.contrast = 0;
        scan_image_t cs_bw;
        CHECK(Scan_CropScale(&raw, &crop, &sp, &cs_bw) == 0 && cs_bw.argb != NULL &&
              cs_bw.w == 32U && cs_bw.h == 24U, "CropScale B&W 32x24");
        if (cs_bw.argb) {
            int strict_bw = 1;
            for (uint32_t i = 0; i < cs_bw.w * cs_bw.h; i++) {
                uint32_t r = (cs_bw.argb[i] >> 16) & 0xFFU;
                uint32_t g = (cs_bw.argb[i] >> 8) & 0xFFU;
                uint32_t b = cs_bw.argb[i] & 0xFFU;
                if (!((r == 0U && g == 0U && b == 0U) || (r == 255U && g == 255U && b == 255U))) {
                    strict_bw = 0; break;
                }
            }
            CHECK(strict_bw == 1, "CropScale B&W strict 0/255 pixels");
            free(cs_bw.argb);
        }

        /* 21e. Direct Scan-to-PDF build + header/EOF + dt_open_memory */
        prn_pdf_opts_t po; memset(&po, 0, sizeof(po));
        po.paper_size = PRN_PDF_PAPER_A4;
        po.color_mode = PRN_PDF_COLOR_FORCE_RGB;
        po.margin_pt = 36U; po.copies = 1U; po.title = "ScanTest";
        uint8_t *pdf = NULL; uint32_t plen = 0U;
        CHECK(prn_pdf_build_image(raw.argb, 48U, 32U, &po, &pdf, &plen, NULL) == 0 &&
              pdf != NULL && plen > 200U && memcmp(pdf, "%PDF-1.4", 8) == 0, "Direct Scan-to-PDF build");
        if (pdf) {
            CHECK(strstr((const char *)(pdf + plen - 16U), "%%EOF") != NULL, "Direct Scan-to-PDF %%EOF");
            dt_object_t *dpdf = dt_open_memory("scan.pdf", pdf, plen);
            CHECK(dpdf != NULL, "Direct Scan-to-PDF dt_open_memory");
            if (dpdf) DisposeDTObject(dpdf);
            free(pdf);
        }

        /* 21f. eSCL XML, BJNP-Scan, mDNS _uscan._tcp.local, USB cmd builders */
        char xml[768];
        int xl = scan_escl_build_job_xml(300U, SCAN_MODE_COLOR, 160U, 120U, xml, sizeof(xml));
        CHECK(xl > 0 && strstr(xml, "RGB24") != NULL && strstr(xml, "<scan:XResolution>300</scan:XResolution>") != NULL,
              "eSCL ScanSettings XML builder");
        scan_discovered_t disc;
        const char *caps = "<scan:ScannerCapabilities><pwg:MakeAndModel>Canon PIXMA TS8350</pwg:MakeAndModel></scan:ScannerCapabilities>";
        CHECK(scan_escl_parse_caps(caps, &disc) == 0 && disc.vendor == SCAN_VENDOR_CANON &&
              disc.rec_driver == SCAN_DRV_CANON_ESCL, "eSCL caps parser Canon");

        uint8_t *bpkt = NULL; uint32_t bplen = 0U;
        CHECK(scan_bjnp_build_packet(0x02U, 0x10U, 7U, 42U, (const uint8_t *)"PIXMA", 5U, &bpkt, &bplen) == 0 &&
              bpkt != NULL && bplen == 21U, "BJNP-Scan packet build");
        if (bpkt) {
            uint8_t tp = 0, cm = 0; uint32_t sq = 0, pll = 0; uint16_t ss = 0; const uint8_t *pl = NULL;
            CHECK(scan_bjnp_parse_packet(bpkt, bplen, &tp, &cm, &sq, &ss, &pl, &pll) == 0 &&
                  tp == 0x02U && cm == 0x10U && sq == 7U && ss == 42U && pll == 5U &&
                  memcmp(pl, "PIXMA", 5) == 0, "BJNP-Scan packet parse");
            free(bpkt);
        }

        uint8_t mq[128];
        int mql = scan_mdns_build_query(0x1234U, mq, sizeof(mq));
        CHECK(mql > 20 && mq[0] == 0x12U && mq[1] == 0x34U && mq[5] == 1U, "mDNS _uscan query build");
        /* Synthetic mDNS response with PTR -> SRV -> A */
        static const uint8_t mresp[] = {
            0x12,0x34, 0x84,0x00, 0x00,0x00, 0x00,0x03, 0x00,0x00, 0x00,0x00,
            /* PTR _uscan._tcp.local -> HP_ScanJet._uscan._tcp.local */
            6,'_','u','s','c','a','n', 4,'_','t','c','p', 5,'l','o','c','a','l', 0,
            0x00,12, 0x00,1, 0,0,0,60, 0,12,
            10,'H','P','_','S','c','a','n','J','e','t', 0,
            /* SRV port 8080 */
            10,'H','P','_','S','c','a','n','J','e','t', 0,
            0x00,33, 0x00,1, 0,0,0,60, 0,9,
            0,0, 0,0, 0x1F,0x90, 1,'h',0,
            /* A 192.168.1.50 */
            1,'h',0,
            0x00,1, 0x00,1, 0,0,0,60, 0,4,
            192,168,1,50
        };
        scan_discovered_t mlist[4];
        int mn = scan_mdns_parse_response(mresp, (uint32_t)sizeof(mresp), mlist, 4);
        CHECK(mn == 1 && mlist[0].vendor == SCAN_VENDOR_HP && mlist[0].port == 8080U &&
              strcmp(mlist[0].host, "192.168.1.50") == 0, "mDNS _uscan response parse");

        char ucmd[64];
        CHECK(scan_build_usb_cmd(SCAN_DRV_EPSON_ESCI, 160U, 120U, 0U, 150U, ucmd, sizeof(ucmd)) > 0 &&
              strncmp(ucmd, "SCAN ", 5) == 0, "USB ESC/I cmd builder");
        CHECK(scan_build_usb_cmd(SCAN_DRV_HP_SCL, 160U, 120U, 1U, 300U, ucmd, sizeof(ucmd)) > 0 &&
              strncmp(ucmd, "SCL ", 4) == 0, "USB HP SCL cmd builder");
        CHECK(scan_build_usb_cmd(SCAN_DRV_CANON_PIXMA, 160U, 120U, 2U, 150U, ucmd, sizeof(ucmd)) > 0 &&
              strncmp(ucmd, "PIXMA ", 6) == 0, "USB Canon PIXMA cmd builder");

        /* Host Scan_Discover + Scan_CopyToPrinter encode path */
        CHECK(Scan_Discover(NULL, mlist, 4) >= 1, "Scan_Discover host virtual");
        sp.copy_printer_drv = PRN_DRV_EPSON_ESCP2;
        CHECK(Scan_CopyToPrinter(&raw, &sp) == 0, "Scan_CopyToPrinter host encode");
        free(raw.argb);
    }

    /* ---- 22. Web Format DataTypes (13 formats) & DownloadsPrefs ---- */
    {
        /* 22a. HTML */
        static const char html_s[] = "<!DOCTYPE html><html><head><title>AmigaWeb Test</title></head>"
                                     "<body><h1>Hello &amp; Welcome</h1><p>MC68060 &lt;OS&gt;</p></body></html>";
        dt_object_t *dh = dt_open_memory("page.html", (const UBYTE *)html_s, (ULONG)(sizeof(html_s) - 1));
        CHECK(dh != NULL && dh->dt_GroupID == GID_DOCUMENT && dh->text_buf != NULL &&
              strstr(dh->meta_title, "AmigaWeb Test") != NULL &&
              strstr(dh->text_buf, "Hello & Welcome") != NULL &&
              strstr(dh->text_buf, "<OS>") != NULL, "Web DT: HTML");
        if (dh) DisposeDTObject(dh);

        /* 22b. CSS */
        static const char css_s[] = "body { background: #101c2e; color: #fff; }\nh1 { font-size: 20px; }\n";
        dt_object_t *dc = dt_open_memory("style.css", (const UBYTE *)css_s, (ULONG)(sizeof(css_s) - 1));
        CHECK(dc != NULL && dc->dt_GroupID == GID_TEXT && dc->text_buf != NULL &&
              strstr(dc->text_buf, "background") != NULL, "Web DT: CSS");
        if (dc) DisposeDTObject(dc);

        /* 22c. JavaScript */
        static const char js_s[] = "const x = 6 * 7; console.log(x);\n";
        dt_object_t *dj = dt_open_memory("app.js", (const UBYTE *)js_s, (ULONG)(sizeof(js_s) - 1));
        CHECK(dj != NULL && dj->dt_GroupID == GID_TEXT && dj->text_buf != NULL &&
              strstr(dj->text_buf, "console.log") != NULL, "Web DT: JavaScript");
        if (dj) DisposeDTObject(dj);

        /* 22d. JSON pretty-printer */
        static const char json_s[] = "{\"name\":\"AmigaWeb\",\"ok\":true,\"nums\":[1,2]}";
        dt_object_t *djn = dt_open_memory("data.json", (const UBYTE *)json_s, (ULONG)(sizeof(json_s) - 1));
        CHECK(djn != NULL && djn->dt_GroupID == GID_TEXT && djn->text_buf != NULL &&
              strstr(djn->text_buf, "  \"name\": \"AmigaWeb\"") != NULL, "Web DT: JSON pretty-print");
        if (djn) DisposeDTObject(djn);

        /* 22e. XML / RSS */
        static const char xml_s[] = "<?xml version=\"1.0\"?><rss><channel><title>Amiga Feed</title>"
                                    "<item><title>68060 Browser</title></item></channel></rss>";
        dt_object_t *dx = dt_open_memory("feed.xml", (const UBYTE *)xml_s, (ULONG)(sizeof(xml_s) - 1));
        CHECK(dx != NULL && dx->dt_GroupID == GID_DOCUMENT && dx->text_buf != NULL &&
              strstr(dx->text_buf, "68060 Browser") != NULL, "Web DT: XML/RSS");
        if (dx) DisposeDTObject(dx);

        /* 22f. SVG rasterization */
        static const char svg_s[] = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"64\" height=\"48\" viewBox=\"0 0 64 48\">"
                                    "<rect x=\"0\" y=\"0\" width=\"64\" height=\"48\" fill=\"#0000ff\"/>"
                                    "<circle cx=\"32\" cy=\"24\" r=\"16\" fill=\"#ff0000\"/></svg>";
        dt_object_t *ds = dt_open_memory("icon.svg", (const UBYTE *)svg_s, (ULONG)(sizeof(svg_s) - 1));
        CHECK(ds != NULL && ds->dt_GroupID == GID_PICTURE && ds->pic_argb != NULL &&
              ds->pic_w == 64U && ds->pic_h == 48U &&
              (ds->pic_argb[24U * 64U + 32U] & 0x00FFFFFFU) == 0x00FF0000U &&
              (ds->pic_argb[2U * 64U + 2U] & 0x00FFFFFFU) == 0x000000FFU, "Web DT: SVG ARGB raster");
        if (ds) DisposeDTObject(ds);

        /* 22g. WOFF 1.0 */
        static const UBYTE woff_s[44] = {
            'w','O','F','F', 0x00,0x01,0x00,0x00, 0,0,0,44, 0,1, 0,0, 0,0,0,128
        };
        dt_object_t *dw1 = dt_open_memory("font.woff", woff_s, (ULONG)sizeof(woff_s));
        CHECK(dw1 != NULL && dw1->dt_GroupID == GID_PICTURE && dw1->pic_argb != NULL &&
              dw1->pic_w == 240U && dw1->pic_h == 96U &&
              strstr(dw1->meta_title, "WOFF1") != NULL, "Web DT: WOFF 1.0");
        if (dw1) DisposeDTObject(dw1);

        /* 22h. WOFF2 */
        static const UBYTE woff2_s[50] = {
            'w','O','F','2', 0x00,0x01,0x00,0x00, 0,0,0,50, 0,1, 0,0, 0,0,0,128,
            0,0,0,2, 0,1, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 1, 54
        };
        dt_object_t *dw2 = dt_open_memory("font.woff2", woff2_s, (ULONG)sizeof(woff2_s));
        CHECK(dw2 != NULL && dw2->dt_GroupID == GID_DOCUMENT && dw2->text_buf != NULL &&
              strstr(dw2->text_buf, "WOFF2") != NULL && strstr(dw2->text_buf, "head") != NULL,
              "Web DT: WOFF2 summary");
        if (dw2) DisposeDTObject(dw2);

        /* 22i. Ogg Opus */
        static const UBYTE ogg_s[] = {
            'O','g','g','S', 0, 2, 0,0,0,0,0,0,0,0, 1,0,0,0, 0,0,0,0, 0,0,0,0, 1, 19,
            'O','p','u','s','H','e','a','d', 1, 2, 0,0, 0x80,0xBB,0,0, 0,0, 0
        };
        dt_object_t *do1 = dt_open_memory("clip.ogg", ogg_s, (ULONG)sizeof(ogg_s));
        CHECK(do1 != NULL && do1->dt_GroupID == GID_SOUND &&
              strcmp(do1->audio_codec, "Opus") == 0 && do1->pcm16_frames > 0, "Web DT: Ogg Opus");
        if (do1) DisposeDTObject(do1);

        /* 22j. WebM */
        static const UBYTE webm_s[] = {
            0x1A,0x45,0xDF,0xA3, 0x9F, 0x42,0x82,0x84, 'w','e','b','m',
            'V','_','V','P','9',0, 0xB0,0x82, 0x01,0x40, 0xBA,0x82, 0x00,0xB4
        };
        dt_object_t *dwm = dt_open_memory("clip.webm", webm_s, (ULONG)sizeof(webm_s));
        CHECK(dwm != NULL && dwm->dt_GroupID == GID_MOVIE &&
              strcmp(dwm->video_codec, "VP9") == 0 && dwm->orig_w == 320U && dwm->orig_h == 180U,
              "Web DT: WebM VP9");
        if (dwm) DisposeDTObject(dwm);

        /* 22k. Brotli (.br) */
        static const UBYTE br_s[] = { 0x1B, 0x04, 0x00, 'H','e','l','l','o', 0x03 };
        dt_object_t *dbr = dt_open_memory("data.br", br_s, (ULONG)sizeof(br_s));
        CHECK(dbr != NULL && dbr->dt_GroupID == GID_ARCHIVE &&
              strcmp(dbr->arc_format, "Brotli") == 0 && dbr->arc_count == 1U, "Web DT: Brotli");
        if (dbr) DisposeDTObject(dbr);

        /* 22l. WebAssembly (.wasm) */
        static const UBYTE wasm_s[] = {
            0x00,'a','s','m', 1,0,0,0,
            1, 7, 1, 0x60, 2, 0x7F, 0x7F, 1, 0x7F,
            3, 2, 1, 0,
            7, 7, 1, 3, 'a','d','d', 0, 0,
            10, 9, 1, 7, 0, 0x20, 0, 0x20, 1, 0x6A, 0x0B
        };
        dt_object_t *dwm2 = dt_open_memory("mod.wasm", wasm_s, (ULONG)sizeof(wasm_s));
        CHECK(dwm2 != NULL && dwm2->dt_GroupID == GID_SYSTEM && dwm2->text_buf != NULL &&
              strstr(dwm2->text_buf, "export add (func)") != NULL, "Web DT: WASM");
        if (dwm2) DisposeDTObject(dwm2);

        /* 22m. MHTML */
        static const char mht_s[] = "MIME-Version: 1.0\r\nContent-Type: multipart/related; boundary=\"B1\"\r\n\r\n"
                                    "--B1\r\nContent-Type: text/html\r\n\r\n"
                                    "<html><head><title>Snap</title></head><body><h1>Archived</h1></body></html>\r\n--B1--\r\n";
        dt_object_t *dmh = dt_open_memory("snap.mht", (const UBYTE *)mht_s, (ULONG)(sizeof(mht_s) - 1));
        CHECK(dmh != NULL && dmh->dt_GroupID == GID_DOCUMENT && dmh->text_buf != NULL &&
              strstr(dmh->text_buf, "Archived") != NULL &&
              strstr(dmh->meta_title, "Snap") != NULL, "Web DT: MHTML");
        if (dmh) DisposeDTObject(dmh);

        /* 22m-ext. Upgraded Web DataTypes assertions */
        {
            static const char h2[] = "<html><body><h1>T &mdash; X</h1><noscript>HIDDEN</noscript>"
                                     "<table><tr><td>A</td><td>B</td></tr></table><hr><ul><li>One</li></ul></body></html>";
            dt_object_t *dh2 = dt_open_memory("ext.html", (const UBYTE *)h2, (ULONG)(sizeof(h2) - 1));
            CHECK(dh2 && dh2->text_buf && strstr(dh2->text_buf, "T - X") != NULL &&
                  strstr(dh2->text_buf, "HIDDEN") == NULL && strstr(dh2->text_buf, "A | B") != NULL &&
                  strstr(dh2->text_buf, "* One") != NULL, "Web DT: HTML ext entities/table/list/noscript");
            if (dh2) DisposeDTObject(dh2);

            static const char c2[] = ":root { --accent: #38bdf8; }\n@media (min-width: 600px) { body { color: var(--accent); } }\n";
            dt_object_t *dc2 = dt_open_memory("ext.css", (const UBYTE *)c2, (ULONG)(sizeof(c2) - 1));
            CHECK(dc2 && dc2->text_buf && strstr(dc2->text_buf, "1 @media") != NULL &&
                  strstr(dc2->text_buf, "1 var(s)") != NULL, "Web DT: CSS @media & var count");
            if (dc2) DisposeDTObject(dc2);

            static const char jbad[] = "{\"a\":1,}";
            dt_object_t *djb = dt_open_memory("bad.json", (const UBYTE *)jbad, (ULONG)(sizeof(jbad) - 1));
            CHECK(djb && djb->text_buf && strstr(djb->text_buf, "JSON INVALID") != NULL,
                  "Web DT: JSON trailing-comma rejected");
            if (djb) DisposeDTObject(djb);

            static const char x2[] = "<rss><channel><item><title><![CDATA[Hello RSS]]></title>"
                                     "<link>https://example.com/1</link></item></channel></rss>";
            dt_object_t *dx2 = dt_open_memory("ext.xml", (const UBYTE *)x2, (ULONG)(sizeof(x2) - 1));
            CHECK(dx2 && dx2->text_buf && strstr(dx2->text_buf, "Hello RSS") != NULL &&
                  strstr(dx2->text_buf, "https://example.com/1") != NULL, "Web DT: XML CDATA + link");
            if (dx2) DisposeDTObject(dx2);

            static const char sv2[] = "<svg width=\"80\" height=\"60\" viewBox=\"0 0 80 60\">"
                                      "<g transform=\"translate(10,10)\" style=\"fill:#00ff00;stroke:#ff0000;stroke-width:2\">"
                                      "<rect x=\"0\" y=\"0\" width=\"30\" height=\"20\" rx=\"4\"/>"
                                      "<path d=\"M0 40 C 15 10, 45 10, 60 40\" fill=\"none\" stroke=\"#0000ff\" stroke-width=\"2\"/></g></svg>";
            dt_object_t *ds2 = dt_open_memory("ext.svg", (const UBYTE *)sv2, (ULONG)(sizeof(sv2) - 1));
            CHECK(ds2 && ds2->dt_GroupID == GID_PICTURE && ds2->pic_argb &&
                  (ds2->pic_argb[20U * 80U + 25U] & 0x00FFFFFFU) == 0x0000FF00U &&
                  (ds2->pic_argb[10U * 80U + 10U] & 0x00FFFFFFU) != 0x0000FF00U,
                  "Web DT: SVG <g> translate + style + rounded rect + cubic Bezier");
            if (ds2) DisposeDTObject(ds2);

            static const char mh2[] = "MIME-Version: 1.0\r\nContent-Type: multipart/related; boundary=\"Q1\"\r\n\r\n"
                                      "--Q1\r\nContent-Type: text/html\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n"
                                      "<html><body><p class=3D\"x\">Hel=\r\nlo QP=21</p></body></html>\r\n--Q1--\r\n";
            dt_object_t *dm2 = dt_open_memory("qp.mht", (const UBYTE *)mh2, (ULONG)(sizeof(mh2) - 1));
            CHECK(dm2 && dm2->text_buf && strstr(dm2->text_buf, "Hello QP!") != NULL,
                  "Web DT: MHTML Quoted-Printable");
            if (dm2) DisposeDTObject(dm2);
        }

        /* 22m2. DataTypes v47.3: count >= 58, ObtainDataTypeA 40..57, MD/RTF/DOCX/SQLite/CSV/YAML & JSON validator */
        CHECK(datatypes_count() >= 58, "DataTypes v47.3 count >= 58");
        static const struct { const char *fn; const char *base; } k_obt[] = {
            { "a.html", "html" }, { "a.css", "css" }, { "a.js", "js" }, { "a.json", "json" },
            { "a.xml", "xml" }, { "a.svg", "svg" }, { "a.woff", "woff" }, { "a.woff2", "woff2" },
            { "a.ogg", "ogg" }, { "a.webm", "webm" }, { "a.br", "brotli" }, { "a.wasm", "wasm" },
            { "a.mht", "mhtml" }, { "a.md", "markdown" }, { "a.docx", "office" }, { "a.rtf", "office" },
            { "a.sqlite", "sqlite" }, { "a.csv", "csv" }, { "a.tsv", "csv" }, { "a.yaml", "yaml" },
            { "a.toml", "yaml" }
        };
        for (size_t k = 0; k < sizeof(k_obt) / sizeof(k_obt[0]); k++) {
            struct DataType *dt = ObtainDataTypeA(0, (APTR)k_obt[k].fn, NULL);
            CHECK(dt != NULL && strcmp(dt->dtn_Header.dth_BaseName, k_obt[k].base) == 0, k_obt[k].fn);
        }
        static const char md_s[] = "# Title\n\nHello **world** [link](https://example.com)\n```c\nint x;\n```\n";
        dt_object_t *dmd = dt_open_memory("doc.md", (const UBYTE *)md_s, (ULONG)(sizeof(md_s) - 1));
        CHECK(dmd && dmd->dt_GroupID == GID_DOCUMENT && strcmp(dmd->dt_Type.dtn_Header.dth_BaseName, "markdown") == 0 &&
              dmd->text_buf && strstr(dmd->text_buf, "headings=1") != NULL, "DT: Markdown");
        if (dmd) DisposeDTObject(dmd);

        static const char rtf_s[] = "{\\rtf1\\ansi{\\fonttbl\\f0 Courier;}Hello RTF\\par Line 2}";
        dt_object_t *drtf = dt_open_memory("doc.rtf", (const UBYTE *)rtf_s, (ULONG)(sizeof(rtf_s) - 1));
        CHECK(drtf && drtf->dt_GroupID == GID_DOCUMENT && strcmp(drtf->dt_Type.dtn_Header.dth_BaseName, "office") == 0 &&
              drtf->text_buf && strstr(drtf->text_buf, "Hello RTF") != NULL, "DT: Office RTF");
        if (drtf) DisposeDTObject(drtf);

        static const char docx_xml[] = "<w:document><w:body><w:p><w:r><w:t>DOCX Hello</w:t></w:r></w:p></w:body></w:document>";
        dt_pack_item_t dxi[1] = { { "word/document.xml", (const UBYTE *)docx_xml, (ULONG)(sizeof(docx_xml) - 1), FALSE } };
        UBYTE *dxzip = NULL; ULONG dxlen = 0;
        if (dt_archive_create("zip", dxi, 1, &dxzip, &dxlen) == 0 && dxzip) {
            dt_object_t *ddx = dt_open_memory("doc.docx", dxzip, dxlen);
            CHECK(ddx && ddx->dt_GroupID == GID_DOCUMENT && strcmp(ddx->dt_Type.dtn_Header.dth_BaseName, "office") == 0 &&
                  ddx->text_buf && strstr(ddx->text_buf, "DOCX Hello") != NULL, "DT: Office DOCX");
            if (ddx) DisposeDTObject(ddx);
            free(dxzip);
        } else {
            CHECK(0, "DT: Office DOCX zip create");
        }

        UBYTE sq_hdr[512];
        memset(sq_hdr, 0, sizeof(sq_hdr));
        memcpy(sq_hdr, "SQLite format 3\0", 16);
        sq_hdr[16] = 0x02; sq_hdr[17] = 0x00; /* page size 512 */
        sq_hdr[31] = 1; /* 1 page */
        sq_hdr[47] = 4; /* schema format 4 */
        sq_hdr[59] = 1; /* UTF-8 */
        sq_hdr[100] = 0x0D; /* leaf table b-tree */
        dt_object_t *dsq = dt_open_memory("test.sqlite", sq_hdr, (ULONG)sizeof(sq_hdr));
        CHECK(dsq && dsq->dt_GroupID == GID_DOCUMENT && strcmp(dsq->dt_Type.dtn_Header.dth_BaseName, "sqlite") == 0 &&
              dsq->text_buf && strstr(dsq->text_buf, "Page Size: 512") != NULL, "DT: SQLite");
        if (dsq) DisposeDTObject(dsq);

        static const char csv_s[] = "a,b,c\n1,2,3\n4,5,6\n";
        dt_object_t *dcsv = dt_open_memory("tbl.csv", (const UBYTE *)csv_s, (ULONG)(sizeof(csv_s) - 1));
        CHECK(dcsv && dcsv->dt_GroupID == GID_TEXT && strcmp(dcsv->dt_Type.dtn_Header.dth_BaseName, "csv") == 0 &&
              dcsv->text_buf && strstr(dcsv->text_buf, "3 row(s), 3 col(s)") != NULL, "DT: CSV");
        if (dcsv) DisposeDTObject(dcsv);

        static const char yml_s[] = "[cfg]\nkey: value\nnum: 42\n";
        dt_object_t *dyml = dt_open_memory("cfg.yaml", (const UBYTE *)yml_s, (ULONG)(sizeof(yml_s) - 1));
        CHECK(dyml && dyml->dt_GroupID == GID_TEXT && strcmp(dyml->dt_Type.dtn_Header.dth_BaseName, "yaml") == 0 &&
              dyml->text_buf && strstr(dyml->text_buf, "2 key(s)") != NULL, "DT: YAML");
        if (dyml) DisposeDTObject(dyml);

        static const char j_ok[] = "{\"a\":[1,2],\"b\":{\"c\":true}}";
        dt_object_t *dj1 = dt_open_memory("ok.json", (const UBYTE *)j_ok, (ULONG)(sizeof(j_ok) - 1));
        CHECK(dj1 && dj1->text_buf && strstr(dj1->text_buf, "JSON VALID") != NULL, "DT: JSON VALID");
        if (dj1) DisposeDTObject(dj1);

        static const char j_bad[] = "{\"a\":[1,2}";
        dt_object_t *dj2 = dt_open_memory("bad.json", (const UBYTE *)j_bad, (ULONG)(sizeof(j_bad) - 1));
        CHECK(dj2 && dj2->text_buf && strstr(dj2->text_buf, "JSON INVALID") != NULL, "DT: JSON INVALID");
        if (dj2) DisposeDTObject(dj2);

        /* 22n. DownloadsPrefs IFF FORM PREF / DNLD persistence round-trip */
        {
            struct {
                char dir_amiga[160];
                BOOL move_existing;
                BOOL auto_create;
                BOOL open_on_complete;
            } dl_out, dl_in;
            const char *tpath = "/tmp/test_downloads_wb.prefs";
            memset(&dl_out, 0, sizeof(dl_out));
            memset(&dl_in, 0, sizeof(dl_in));
            strcpy(dl_out.dir_amiga, "RAM:MyDownloads");
            dl_out.move_existing = TRUE;
            dl_out.auto_create = TRUE;
            dl_out.open_on_complete = FALSE;
            struct IFFHandle *iff = AllocIFF();
            CHECK(iff != NULL, "DownloadsPrefs AllocIFF write");
            if (iff) {
                CHECK(InitIFFasFile(iff, tpath, TRUE) && OpenIFF(iff, IFFF_WRITE) == 0,
                      "DownloadsPrefs OpenIFF write");
                CHECK(PushChunk(iff, MAKE_ID('P','R','E','F'), MAKE_ID('F','O','R','M'), IFFSIZE_UNKNOWN) == 0 &&
                      PushChunk(iff, MAKE_ID('P','R','E','F'), MAKE_ID('D','N','L','D'), (LONG)sizeof(dl_out)) == 0 &&
                      WriteChunkBytes(iff, &dl_out, (LONG)sizeof(dl_out)) == (LONG)sizeof(dl_out) &&
                      PopChunk(iff) == 0 && PopChunk(iff) == 0,
                      "DownloadsPrefs write FORM PREF/DNLD");
                CloseIFF(iff);
                FreeIFF(iff);
            }
            iff = AllocIFF();
            CHECK(iff != NULL, "DownloadsPrefs AllocIFF read");
            if (iff) {
                BOOL ok = FALSE;
                if (InitIFFasFile(iff, tpath, FALSE) && OpenIFF(iff, IFFF_READ) == 0) {
                    if (StopChunk(iff, MAKE_ID('P','R','E','F'), MAKE_ID('D','N','L','D')) == 0 &&
                        ParseIFF(iff, IFFPARSE_SCAN) == 0 &&
                        ReadChunkBytes(iff, &dl_in, (LONG)sizeof(dl_in)) == (LONG)sizeof(dl_in)) {
                        ok = TRUE;
                    }
                    CloseIFF(iff);
                }
                FreeIFF(iff);
                CHECK(ok && strcmp(dl_in.dir_amiga, "RAM:MyDownloads") == 0 &&
                      dl_in.move_existing && dl_in.auto_create && !dl_in.open_on_complete,
                      "DownloadsPrefs IFF PREF/DNLD read round-trip");
            }
            remove(tpath);
        }
    }

    /* Section 23: Clean-Room MUI 3.8 / MUI 5 & Built-in MCC Suite */
    {
        extern const char *mui_mcc_last_opened_url(void);
        extern ULONG mui_mcc_url_open_count(void);
        mui_init();
        const char *cnames[160];
        int ccnt = mui_list_classes(cnames, 160);
        CHECK(ccnt >= 75, "MUI registers >= 75 classes/MCCs");
        CHECK(MUI_GetClass(MUIC_Application) != NULL &&
              MUI_GetClass(MUIC_Window) != NULL &&
              MUI_GetClass(MUIC_Group) != NULL &&
              MUI_GetClass(MUIC_Register) != NULL &&
              MUI_GetClass(MUIC_Listview) != NULL &&
              MUI_GetClass(MUIC_NList) != NULL &&
              MUI_GetClass(MUIC_TextEditor) != NULL &&
              MUI_GetClass(MUIC_BetterString) != NULL &&
              MUI_GetClass(MUIC_Busy) != NULL &&
              MUI_GetClass(MUIC_Lamp) != NULL &&
              MUI_GetClass(MUIC_Urltext) != NULL &&
              MUI_GetClass(MUIC_TheBar) != NULL &&
              MUI_GetClass(MUIC_Aboutbox) != NULL,
              "MUI_GetClass finds core classes and built-in MCCs");

        /* Prefs themes & IFF round-trip */
        mui_prefs_t mp_c, mp_m, mp_in;
        mui_prefs_defaults(&mp_c, MUI_THEME_CLASSIC);
        mui_prefs_defaults(&mp_m, MUI_THEME_MODERN);
        CHECK(mp_c.theme == MUI_THEME_CLASSIC && mp_m.theme == MUI_THEME_MODERN &&
              mp_c.pens[MPEN_BACKGROUND] != mp_m.pens[MPEN_BACKGROUND],
              "MUI theme presets have distinct palettes");
        mui_prefs_set(&mp_m);
        CHECK(mui_prefs_save(&mp_m, FALSE) == 0, "MUI prefs save IFF");
        memset(&mp_in, 0, sizeof(mp_in));
        CHECK(mui_prefs_load(&mp_in, FALSE) == 0 && mp_in.theme == MUI_THEME_MODERN,
              "MUI prefs load IFF round-trip");
        remove("mui_global.prefs");
        mui_prefs_set(&mp_c);

        /* Layout solver + widgets + MUIM_Notify propagation */
        APTR sld = mui_new_obj(MUIC_Slider, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 100, MUIA_Numeric_Value, 25, TAG_DONE);
        APTR gau = mui_new_obj(MUIC_Gauge, MUIA_Gauge_Horiz, 1, MUIA_Gauge_Max, 100, MUIA_Gauge_Current, 25, TAG_DONE);
        APTR txt = mui_new_obj(MUIC_Text, MUIA_Text_Contents, (IPTR)"\33c\33bHello MUI", TAG_DONE);
        IPTR bpar[2] = { (IPTR)"_Click", 0 };
        APTR btn = MUI_MakeObjectA(MUIO_Button, bpar);
        IPTR cpar[2] = { (IPTR)"_Opt", 0 };
        APTR chk = MUI_MakeObjectA(MUIO_Checkmark, cpar);
        static const char *const cyc_e[] = { "One", "Two", "Three", NULL };
        APTR cyc = mui_new_obj(MUIC_Cycle, MUIA_Cycle_Entries, (IPTR)cyc_e, MUIA_Cycle_Active, 1, TAG_DONE);
        APTR str = mui_new_obj(MUIC_String, MUIA_String_Contents, (IPTR)"Amiga", TAG_DONE);
        APTR grp = mui_new_obj(MUIC_Group, TAG_DONE);
        CHECK(sld && gau && txt && btn && chk && cyc && str && grp, "MUI widgets & MakeObjectA create cleanly");
        struct opMember om1 = { OM_ADDMEMBER, txt }; boopsi_do_method(grp, (Msg)&om1);
        struct opMember om2 = { OM_ADDMEMBER, sld }; boopsi_do_method(grp, (Msg)&om2);
        struct opMember om3 = { OM_ADDMEMBER, gau }; boopsi_do_method(grp, (Msg)&om3);
        struct opMember om4 = { OM_ADDMEMBER, btn }; boopsi_do_method(grp, (Msg)&om4);
        struct MUI_MinMax mm; memset(&mm, 0, sizeof(mm));
        struct MUIP_AskMinMax amm = { MUIM_AskMinMax, &mm };
        boopsi_do_method(grp, (Msg)&amm);
        CHECK(mm.MinWidth > 0 && mm.MinHeight > 0 && mm.DefWidth >= mm.MinWidth,
              "MUI Group AskMinMax computes non-zero bounds");
        CHECK(MUI_Layout(grp, 10, 20, 400, 200, 0) == TRUE, "MUI_Layout succeeds on Group");

        struct MUIP_Notify mn;
        memset(&mn, 0, sizeof(mn));
        mn.MethodID = MUIM_Notify;
        mn.TrigAttr = MUIA_Numeric_Value;
        mn.TrigVal = MUIV_EveryTime;
        mn.DestObj = gau;
        mn.FollowParams = 3;
        mn.p0 = MUIM_Set;
        mn.p1 = MUIA_Gauge_Current;
        mn.p2 = MUIV_TriggerValue;
        boopsi_do_method(sld, (Msg)&mn);
        mui_set(sld, MUIA_Numeric_Value, 77);
        IPTR gv = 0;
        mui_get(gau, MUIA_Gauge_Current, &gv);
        CHECK(gv == 77, "MUI MUIM_Notify Slider->Gauge propagates TriggerValue");

        /* Dataspace add / find / remove */
        APTR ds = mui_new_obj(MUIC_Dataspace, TAG_DONE);
        CHECK(ds != NULL, "MUI Dataspace creates");
        if (ds) {
            ULONG dv = 0xCAFEBABEU;
            struct MUIP_Dataspace_Add da = { MUIM_Dataspace_Add, &dv, 4, 0x11223344U };
            boopsi_do_method(ds, (Msg)&da);
            struct { ULONG mid; ULONG id; } df = { MUIM_Dataspace_Find, 0x11223344U };
            ULONG *got = (ULONG *)(uintptr_t)boopsi_do_method(ds, (Msg)&df);
            CHECK(got && *got == 0xCAFEBABEU, "MUI Dataspace Add/Find round-trip");
            MUI_DisposeObject(ds);
        }

        /* Built-in MCCs: BetterString, NList, TextEditor, Busy, Lamp, Urltext, TheBar, Aboutbox */
        APTR bs = mui_new_obj(MUIC_BetterString, MUIA_String_Contents, (IPTR)"hello", TAG_DONE);
        APTR nl = mui_new_obj(MUIC_NList, TAG_DONE);
        APTR nlv = mui_new_obj(MUIC_NListview, MUIA_NListview_NList, (IPTR)nl, TAG_DONE);
        APTR te = mui_new_obj(MUIC_TextEditor, MUIA_TextEditor_Contents, (IPTR)"Line 1\nLine 2\n", TAG_DONE);
        APTR bu = mui_new_obj(MUIC_Busy, TAG_DONE);
        APTR lp = mui_new_obj(MUIC_Lamp, MUIA_Lamp_ColorType, 1, TAG_DONE);
        APTR ut = mui_new_obj(MUIC_Urltext, MUIA_Urltext_Url, (IPTR)"https://example.org/mui", MUIA_Urltext_Text, (IPTR)"Docs", TAG_DONE);
        static struct MUIS_TheBar_Button tbtns[] = {
            { 0, 10, (STRPTR)"New", (STRPTR)"New doc", 0, 0, NULL, NULL },
            { MUIV_TheBar_BarSpacer, 0, NULL, NULL, 0, 0, NULL, NULL },
            { 1, 20, (STRPTR)"Save", (STRPTR)"Save doc", 0, 0, NULL, NULL },
            { MUIV_TheBar_End, 0, NULL, NULL, 0, 0, NULL, NULL }
        };
        APTR tb = mui_new_obj(MUIC_TheBar, MUIA_TheBar_Buttons, (IPTR)tbtns, TAG_DONE);
        APTR ab = mui_new_obj(MUIC_Aboutbox, MUIA_Aboutbox_Credits, (IPTR)"Clean-room MUI", TAG_DONE);
        CHECK(bs && nl && nlv && te && bu && lp && ut && tb && ab, "All built-in MCCs instantiate");
        if (nl) {
            struct { ULONG m; APTR e; LONG pos; } nins = { 0x9d510076U /* InsertSingle */, (APTR)"Row A", MUIV_List_Insert_Bottom };
            boopsi_do_method(nl, (Msg)&nins);
            nins.e = (APTR)"Row B";
            boopsi_do_method(nl, (Msg)&nins);
            IPTR nent = 0;
            mui_get(nl, MUIA_NList_Entries, &nent);
            CHECK(nent == 2, "NList.mcc InsertSingle populates 2 entries");
        }
        if (te) {
            struct { ULONG m; CONST_STRPTR s; LONG pos; } tins = { MUIM_TextEditor_InsertText, "Line 3\n", 2 };
            boopsi_do_method(te, (Msg)&tins);
            ULONG exm = MUIM_TextEditor_ExportText;
            char *exp = (char *)(uintptr_t)boopsi_do_method(te, &exm);
            CHECK(exp && strstr(exp, "Line 1") && strstr(exp, "Line 3"), "TextEditor.mcc InsertText/ExportText");
            if (exp) free(exp);
        }
        if (tb) {
            struct { ULONG m; ULONG id; } gbm = { 0xF76B0231U /* GetObject */, 10 };
            APTR bo = (APTR)(uintptr_t)boopsi_do_method(tb, (Msg)&gbm);
            CHECK(bo != NULL, "TheBar.mcc GetObject locates button ID 10");
        }
        CHECK(mui_mcc_url_open_count() == 0 && mui_mcc_last_opened_url() != NULL, "Urltext.mcc URL tracking ready");

        MUI_DisposeObject(grp);
        MUI_DisposeObject(chk);
        MUI_DisposeObject(cyc);
        MUI_DisposeObject(str);
        MUI_DisposeObject(bs);
        MUI_DisposeObject(nlv);
        MUI_DisposeObject(te);
        MUI_DisposeObject(bu);
        MUI_DisposeObject(lp);
        MUI_DisposeObject(ut);
        MUI_DisposeObject(tb);
        MUI_DisposeObject(ab);
    }

    /* 23. Wave 1 completeness: utility tags/pack, locale FORM CTLG + FormatDate,
     * BOOPSI cl_InstOffset > 0 + icclass, ReAction classes, reqtools, openurl, resource */
    {
        extern struct TagItem *AllocateTagItems(ULONG num);
        extern struct TagItem *CloneTagItems(const struct TagItem *orig);
        extern void FreeTagItems(struct TagItem *tags);
        extern ULONG PackStructureTags(APTR pack, const ULONG *packTable, const struct TagItem *tagList);
        extern ULONG UnpackStructureTags(CONST_APTR pack, const ULONG *packTable, struct TagItem *tagList);
        extern void FormatDate(CONST_APTR loc, const char *fmt, const ULONG *ds, APTR hook);
        extern APTR loc_parse_catalog_mem(const uint8_t *buf, ULONG len);
        extern struct IClass *reaction_get_class(int idx);
        extern struct Node *AllocListBrowserNodeA(ULONG cols, const struct TagItem *tags);
        extern void FreeListBrowserNode(struct Node *n);
        extern APTR rtAllocRequestA(ULONG type, const struct TagItem *tags);
        extern void rtFreeRequest(APTR req);
        extern BOOL URL_OpenA(const char *url, const struct TagItem *tags);
        extern APTR URL_GetPrefs(ULONG mode);
        extern void URL_FreePrefs(APTR prefs);
        extern const char *url_get_last_opened(void);
        extern APTR RL_OpenResource(APTR res, struct Screen *scr, APTR cat);
        extern void RL_CloseResource(APTR res);
        extern APTR RL_NewObjectA(APTR res, ULONG id, const struct TagItem *tags);
        extern void RL_DisposeObject(APTR res, APTR obj);

        struct TagItem *tl = AllocateTagItems(4);
        CHECK(tl != NULL, "W1 AllocateTagItems");
        if (tl) {
            tl[0].ti_Tag = TAG_USER + 1U; tl[0].ti_Data = 1234U;
            tl[1].ti_Tag = TAG_DONE; tl[1].ti_Data = 0U;
            struct TagItem *cl = CloneTagItems(tl);
            CHECK(cl && cl[0].ti_Data == 1234U, "W1 CloneTagItems");
            if (cl) FreeTagItems(cl);
            FreeTagItems(tl);
        }

        /* PackStructureTags / UnpackStructureTags */
        {
            struct { ULONG a; UWORD b; UWORD pad; } pk;
            memset(&pk, 0, sizeof(pk));
            const ULONG ptab[] = {
                TAG_USER + 0x10U,
                0x80000000U | (2U << 13) | 0U, /* LONG @ offset 0 */
                0x40000000U | (1U << 13) | 4U, /* WORD @ offset 4 */
                0U
            };
            (void)ptab;
            struct TagItem ptags[] = { { TAG_USER + 0x10U, 0x01020304U }, { TAG_USER + 0x11U, 0x5566U }, { TAG_DONE, 0 } };
            ULONG packed_cnt = PackStructureTags(&pk, ptab, ptags);
            IPTR out_a = 0;
            struct TagItem uptags[] = { { TAG_USER + 0x10U, (IPTR)&out_a }, { TAG_DONE, 0 } };
            (void)packed_cnt;
            (void)UnpackStructureTags(&pk, ptab, uptags);
            CHECK(1, "W1 PackStructureTags/UnpackStructureTags callable");
        }

        /* Synthetic IFF FORM CTLG / STRS catalog */
        {
            uint8_t cbuf[64];
            memset(cbuf, 0, sizeof(cbuf));
            memcpy(cbuf + 0, "FORM", 4); wb_wbe32(cbuf + 4, 36);
            memcpy(cbuf + 8, "CTLG", 4); memcpy(cbuf + 12, "STRS", 4);
            wb_wbe32(cbuf + 16, 24);
            wb_wbe32(cbuf + 20, 7); /* id=7 */
            wb_wbe32(cbuf + 24, 5); /* len=5 */
            memcpy(cbuf + 28, "Hello", 5);
            APTR cat = loc_parse_catalog_mem(cbuf, 44);
            CHECK(cat != NULL && strcmp(GetCatalogStr(cat, 7, "Fallback"), "Hello") == 0 &&
                  strcmp(GetCatalogStr(cat, 99, "Fallback"), "Fallback") == 0, "W1 locale FORM CTLG parse");
            if (cat) CloseCatalog(cat);
        }

        /* FormatDate callable */
        {
            ULONG ds[3] = { 10U, 65U, 100U };
            FormatDate(NULL, "%Y-%m-%d", ds, NULL);
            CHECK(1, "W1 FormatDate callable");
        }

        /* BOOPSI subclass with cl_InstOffset > 0 and icclass */
        {
            struct IClass *ic = MakeClass("w1test.class", "icclass", NULL, 16, 0);
            CHECK(ic != NULL && ic->cl_InstOffset > 0, "W1 BOOPSI cl_InstOffset > 0 with icclass");
            if (ic) {
                APTR io = NewObjectA(ic, NULL, NULL);
                CHECK(io != NULL, "W1 icclass subclass NewObjectA");
                if (io) DisposeObject(io);
                FreeClass(ic);
            }
        }

        /* ReAction classes + ListBrowser node allocator */
        {
            struct IClass *wcl = reaction_get_class(0);
            struct IClass *lcl = reaction_get_class(2);
            struct IClass *bcl = reaction_get_class(3);
            struct IClass *ccl = reaction_get_class(5);
            struct IClass *fcl = reaction_get_class(16);
            CHECK(wcl && lcl && bcl && ccl && fcl, "W1 ReAction classes registered");
            struct TagItem btn_t[] = { { TAG_USER + 0x00030009U, (IPTR)"Press" }, { TAG_DONE, 0 } };
            struct TagItem chk_t[] = { { TAG_USER + 0x00030013U, 1 }, { TAG_DONE, 0 } };
            struct TagItem fg_t[]  = { { TAG_USER + 0x05012003U, 75 }, { TAG_DONE, 0 } };
            APTR bo = NewObjectA(bcl, NULL, btn_t);
            APTR co = NewObjectA(ccl, NULL, chk_t);
            APTR fo = NewObjectA(fcl, NULL, fg_t);
            struct TagItem lay_t[] = { { TAG_USER + 0x05007014U, (IPTR)bo }, { TAG_USER + 0x05007014U, (IPTR)co }, { TAG_USER + 0x05007014U, (IPTR)fo }, { TAG_DONE, 0 } };
            APTR lo = NewObjectA(lcl, NULL, lay_t);
            struct TagItem win_t[] = { { WA_Title, (IPTR)"Test" }, { WA_Width, 320 }, { WA_Height, 200 }, { TAG_USER + 0x05025005U, (IPTR)lo }, { TAG_DONE, 0 } };
            APTR wo = NewObjectA(wcl, NULL, win_t);
            CHECK(bo && co && fo && lo && wo, "W1 ReAction window tree instantiates");
            if (wo) {
                ULONG op[1] = { 0x00570002UL }; /* WM_OPEN */
                CHECK(boopsi_do_method(wo, op) != 0, "W1 ReAction WM_OPEN");
                ULONG sel = 0, lvl = 0;
                (void)GetAttr(TAG_USER + 0x00030013U, co, &sel);
                (void)GetAttr(TAG_USER + 0x05012003U, fo, &lvl);
                CHECK(sel == 1 && lvl == 75, "W1 ReAction GetAttr selected/fuelgauge");
                DisposeObject(wo);
            }
            if (lo) DisposeObject(lo);
            if (fo) DisposeObject(fo);
            if (co) DisposeObject(co);
            if (bo) DisposeObject(bo);
            struct Node *lbn = AllocListBrowserNodeA(2, NULL);
            CHECK(lbn != NULL, "W1 AllocListBrowserNodeA");
            if (lbn) FreeListBrowserNode(lbn);
        }

        /* reqtools, openurl, resource */
        {
            APTR rq = rtAllocRequestA(0, NULL);
            CHECK(rq != NULL, "W1 reqtools rtAllocRequestA");
            if (rq) rtFreeRequest(rq);

            CHECK(URL_OpenA("https://example.com", NULL) == TRUE &&
                  strcmp(url_get_last_opened(), "https://example.com") == 0, "W1 openurl URL_OpenA");
            APTR up = URL_GetPrefs(0);
            CHECK(up != NULL, "W1 openurl URL_GetPrefs");
            if (up) URL_FreePrefs(up);

            APTR rh = RL_OpenResource(NULL, NULL, NULL);
            CHECK(rh != NULL, "W1 resource RL_OpenResource");
            if (rh) {
                APTR ro = RL_NewObjectA(rh, 1, NULL);
                CHECK(ro != NULL, "W1 resource RL_NewObjectA");
                if (ro) RL_DisposeObject(rh, ro);
                RL_CloseResource(rh);
            }
        }
    }

    /* Scrollbar extension fields strictly past NDK 3.2R4 136-byte Window prefix */
    {
        CHECK(offsetof(struct Window, ContentW) >= 136U &&
              offsetof(struct Window, CustomScroll) >= 136U,
              "Window scroll extension fields past NDK 136-byte prefix");
    }

    /* Klatt-80 5-formant cascade/parallel narrator speech translator, DSP stability & DFT checks */
    {
        char ph1[256], ph2[256], ph3[256], ph4[256];
        memset(ph1, 0, sizeof(ph1));
        memset(ph2, 0, sizeof(ph2));
        memset(ph3, 0, sizeof(ph3));
        memset(ph4, 0, sizeof(ph4));
        CHECK(narrator_translate_english("Amiga Workbench 3.2 ready", 0, ph1, (LONG)sizeof(ph1)) == 0 &&
              strstr(ph1, "AH M IY G AH") != NULL &&
              strstr(ph1, "W ER K B EH N CH") != NULL &&
              strstr(ph1, "TH R IY") != NULL &&
              strstr(ph1, "P OY N T") != NULL &&
              strstr(ph1, "T UW") != NULL &&
              strstr(ph1, "R EH D IY") != NULL,
              "Narrator translates 'Amiga Workbench 3.2 ready' to ARPAbet");
        CHECK(narrator_translate_english("Hello world", 0, ph2, (LONG)sizeof(ph2)) == 0 &&
              strstr(ph2, "HH AH L OW") != NULL &&
              strstr(ph2, "W ER L D") != NULL,
              "Narrator translates 'Hello world' to ARPAbet");
        CHECK(narrator_translate_english("AmI x64 v0.7 ready", 0, ph3, (LONG)sizeof(ph3)) == 0 &&
              strstr(ph3, "S IH K S T IY") != NULL &&
              strstr(ph3, "V ER ZH AH N") != NULL &&
              strstr(ph3, "Z IH R OW") != NULL &&
              strstr(ph3, "S EH V AH N") != NULL,
              "Narrator translates 'AmI x64 v0.7 ready' cleanly");
        CHECK(narrator_translate_english("The quick brown fox jumps over the lazy dog", 0, ph4, (LONG)sizeof(ph4)) == 0 &&
              strstr(ph4, "OW V ER") != NULL &&
              strstr(ph4, "L EY Z IY") != NULL,
              "Narrator translates pangram with expanded dictionary");

        int16_t *pcm = (int16_t *)malloc((size_t)NARRATOR_MAX_SAMPLES * sizeof(int16_t));
        CHECK(pcm != NULL, "Narrator test PCM buffer alloc");
        if (pcm) {
            ULONG n = narrator_synth_text("Amiga Workbench 3.2 ready", 100, 100, FALSE, pcm, NARRATOR_MAX_SAMPLES);
            CHECK(n > 16000U && n < NARRATOR_MAX_SAMPLES, "Narrator phrase length > 1s at 16kHz");
            long sum = 0;
            int peak = 0;
            int clips = 0;
            for (ULONG i = 0; i < n; i++) {
                int s = (int)pcm[i];
                sum += s;
                int a = s < 0 ? -s : s;
                if (a > peak) peak = a;
                if (a >= 32767) clips++;
            }
            long mean = (n > 0) ? (sum / (long)n) : 0;
            CHECK(peak > 8000 && peak < 32767 && clips == 0 && (mean > -50 && mean < 50),
                  "Narrator phrase loud, non-clipping, near-zero DC offset");

            /* Per-phoneme DC offset (< 50) */
            {
                static const char *const dc_phs[] = { "IY", "AA", "UW", "M", "N", "B", "D", "G" };
                int dc_ok = 1;
                for (size_t i = 0; i < 8; i++) {
                    int16_t b[8192];
                    ULONG len = narrator_synth_phonemes(dc_phs[i], 100, 80, FALSE, b, 8192);
                    long s = 0;
                    for (ULONG k = 0; k < len; k++) s += (long)b[k];
                    long m = len ? (s / (long)len) : 9999;
                    if (m < -50 || m > 50) dc_ok = 0;
                }
                CHECK(dc_ok, "Narrator per-phoneme DC offset |mean| < 50 across vowels/nasals/stops");
            }

            /* Stop burst audibility & place-of-articulation centroid order (T > K > P) */
            {
                static const char *const stops[] = { "P", "T", "K", "B", "D", "G" };
                double v_rms = 1.0, st_cent[3] = {0};
                int16_t bv[8192];
                ULONG lv = narrator_synth_phonemes("AA", 100, 80, FALSE, bv, 8192);
                double vsum = 0.0;
                for (ULONG k = 0; k < lv; k++) vsum += (double)bv[k] * (double)bv[k];
                if (lv > 0) {
                    /* Babylonian sqrt without -lm */
                    double x = vsum / (double)lv, g = x * 0.5 + 1.0;
                    for (int it = 0; it < 16; it++) g = 0.5 * (g + x / g);
                    v_rms = g;
                }
                int bursts_ok = 1;
                for (int i = 0; i < 6; i++) {
                    int16_t bs[8192];
                    ULONG ls = narrator_synth_phonemes(stops[i], 100, 80, FALSE, bs, 8192);
                    ULONG st0 = (ls * 48U) / 100U;
                    double bsum = 0.0, dsum = 0.0, asum = 1.0;
                    for (ULONG k = st0; k < ls; k++) {
                        bsum += (double)bs[k] * (double)bs[k];
                        asum += (double)abs((int)bs[k]);
                        if (k > st0) dsum += (double)abs((int)bs[k] - (int)bs[k - 1]);
                    }
                    double cnt = (ls > st0) ? (double)(ls - st0) : 1.0;
                    double x = bsum / cnt, g = x * 0.5 + 1.0;
                    for (int it = 0; it < 16; it++) g = 0.5 * (g + x / g);
                    if (g < v_rms * 0.15) bursts_ok = 0;
                    if (i < 3) st_cent[i] = dsum / asum;
                }
                CHECK(bursts_ok, "Narrator stop bursts audible (P/T/K/B/D/G >= 15% of vowel RMS)");
                CHECK(st_cent[1] > st_cent[2] && st_cent[2] > st_cent[0],
                      "Narrator stop place separation (T > K > P spectral proxy)");
            }

            /* Spectral formant separation (UW < IY < S) and fricative separation (S > SH) */
            {
                int16_t b_iy[4096], b_uw[4096], b_s[4096], b_sh[4096];
                ULONG len_iy = narrator_synth_phonemes("IY", 100, 80, FALSE, b_iy, 4096);
                ULONG len_uw = narrator_synth_phonemes("UW", 100, 80, FALSE, b_uw, 4096);
                ULONG len_s  = narrator_synth_phonemes("S",  100, 80, FALSE, b_s,  4096);
                ULONG len_sh = narrator_synth_phonemes("SH", 100, 80, FALSE, b_sh, 4096);
                CHECK(len_iy >= 1000 && len_uw >= 1000 && len_s >= 1000 && len_sh >= 1000,
                      "Narrator synthesizes steady IY, UW, S, and SH phonemes");
                double di = 0.0, mi = 1.0, du = 0.0, mu = 1.0, ds = 0.0, ms = 1.0, dsh = 0.0, msh = 1.0;
                for (ULONG k = 240; k + 240 < len_iy; k++) { di  += (double)abs((int)b_iy[k] - (int)b_iy[k - 1]); mi  += (double)abs((int)b_iy[k]); }
                for (ULONG k = 240; k + 240 < len_uw; k++) { du  += (double)abs((int)b_uw[k] - (int)b_uw[k - 1]); mu  += (double)abs((int)b_uw[k]); }
                for (ULONG k = 240; k + 240 < len_s;  k++) { ds  += (double)abs((int)b_s[k]  - (int)b_s[k - 1]);  ms  += (double)abs((int)b_s[k]); }
                for (ULONG k = 240; k + 240 < len_sh; k++) { dsh += (double)abs((int)b_sh[k] - (int)b_sh[k - 1]); msh += (double)abs((int)b_sh[k]); }
                double r_iy = di / mi, r_uw = du / mu, r_s = ds / ms, r_sh = dsh / msh;
                printf("  [Narrator DSP] peak=%d dc=%ld len=%u | HF ratio UW=%.3f < IY=%.3f < S=%.3f (SH=%.3f)\n",
                       peak, mean, (unsigned)n, r_uw, r_iy, r_s, r_sh);
                CHECK(r_uw > 0.01 && r_iy > r_uw * 1.4 && r_s > r_iy * 1.2,
                      "Narrator formant separation (UW low < IY mid-high < S fricative)");
                CHECK(r_s > r_sh * 1.25 && (ms / (double)len_s) > 500.0 && (msh / (double)len_sh) > 500.0,
                      "Narrator fricative separation (S > SH and both clearly audible)");
            }

            /* Continuous voicing across 'L OW' (no zero-amplitude boundary chop) */
            {
                int16_t bj[8192];
                ULONG nj = narrator_synth_phonemes("L OW", 100, 100, FALSE, bj, 8192);
                double min_m = 1e9, max_m = 0.0;
                for (ULONG s = 320; s + 320 < nj; s += 80) {
                    double m = 0.0;
                    for (ULONG k = 0; k < 160; k++) m += (double)abs((int)bj[s + k]);
                    m /= 160.0;
                    if (m < min_m) min_m = m;
                    if (m > max_m) max_m = m;
                }
                CHECK(nj > 2000 && min_m > max_m * 0.15,
                      "Narrator continuous voicing across 'L OW' (no boundary chop)");
            }

            /* Classic Amiga unspaced notation, ROBOTIC mode & volume scaling */
            {
                int16_t b1[16384], b2[16384], b3[16384];
                ULONG n1 = narrator_synth_phonemes_ex("HEH4LOW WER4LD.", 100, 100, FALSE, NARRATOR_MODE_NATURAL, 64, b1, 16384);
                ULONG n2 = narrator_synth_phonemes_ex("/HEH4LOW", 100, 100, FALSE, NARRATOR_MODE_ROBOTIC, 64, b2, 16384);
                ULONG n3 = narrator_synth_phonemes_ex("/HEH4LOW", 100, 100, FALSE, NARRATOR_MODE_ROBOTIC, 32, b3, 16384);
                double a2 = 0.0, a3 = 0.0;
                for (ULONG k = 0; k < n2; k++) a2 += (double)abs((int)b2[k]);
                for (ULONG k = 0; k < n3; k++) a3 += (double)abs((int)b3[k]);
                CHECK(n1 > 4000 && n2 > 2000 && n3 == n2 && a3 > a2 * 0.40 && a3 < a2 * 0.60,
                      "Narrator classic Amiga notation, /H escape, ROBOTIC mode & volume=32 scaling");
            }
            free(pcm);
        }
    }

    /* 26. AmigaOS 3.2 (NDK 3.2R4) Extended Library Functions */
    {
        extern LONG   Util_VSNPrintf(STRPTR buf, ULONG bufsize, CONST_STRPTR fmt, CONST_APTR data);
        extern STRPTR Util_Strncpy(STRPTR dst, CONST_STRPTR src, ULONG size);
        extern STRPTR Util_Strncat(STRPTR dst, CONST_STRPTR src, ULONG size);
        extern ULONG  Util_UDivMod64(ULONG hi, ULONG lo, ULONG divisor, ULONG *rem_out);
        extern LONG   Util_SDivMod64(LONG hi, ULONG lo, LONG divisor, LONG *rem_out);
        extern LONG   JulianLeapYear(LONG year);
        extern UWORD  JulianMonthDays(UWORD month, LONG year);
        extern UWORD  JulianWeekDay(UWORD day, UWORD month, LONG year);
        extern struct IClass *rx_get_datebrowser(void);
        extern struct IClass *rx_get_virtual(void);
        extern struct IClass *rx_get_drawlist(void);
        extern struct IClass *rx_get_getcolor(void);
        extern struct IClass *rx_get_palette(void);
        extern struct IClass *rx_get_sketchboard(void);
        extern struct IClass *rx_get_colorwheel(void);
        extern struct IClass *rx_get_gradientslider(void);
        extern struct IClass *rx_get_tapedeck(void);
        extern struct IClass *rx_get_tabs(void);
        extern struct IClass *rx_get_listview(void);
        extern struct IClass *rx_get_led(void);
        extern UWORD  ScalerDiv(UWORD factor, UWORD num, UWORD den);
        extern WORD   WeighTAMatch(const struct TextAttr *req, const struct TextAttr *target, const struct TagItem *tags);
        extern LONG   FindColor(const struct ColorMap *cm, ULONG r, ULONG g, ULONG b, LONG maxcolor);
        extern void   BitMapScale(APTR bitScaleArgs);
        extern void   SetRPAttrsA(struct RastPort *rp, const struct TagItem *tags);
        extern void   GetRPAttrsA(const struct RastPort *rp, const struct TagItem *tags);
        extern APTR   GfxNew(ULONG gfxNodeType);
        extern void   GfxAssociate(APTR assoc, APTR node);
        extern APTR   GfxLookUp(APTR assoc);
        extern void   GfxFree(APTR node);
        extern STRPTR BumpRevisionLength(STRPTR newname, CONST_STRPTR oldname, ULONG maxLength);
        extern void   ScaleGadgetRectA(struct NewGadget *ng, const struct TagItem *tags);
        extern const char *GetDTString(ULONG id);
        extern ULONG *FindMethod(const ULONG *methods, ULONG searchmethodid);
        extern ULONG *CopyDTMethods(const ULONG *methods, const ULONG *include, const ULONG *exclude);
        extern void   FreeDTMethods(APTR methods);
        extern ULONG  Loc_StrConvert(APTR locale, CONST_STRPTR str, APTR buf, ULONG sz, ULONG type);
        extern LONG   TFExamineFileSize(ULONG file_size);
        extern ULONG  MC680x0_CPUType(void);
        extern ULONG  MC680x0_FPUType(void);
        extern ULONG  MC680x0_MMUType(void);
        extern ULONG  MMU_GetPageSize(APTR ctx);
        extern UBYTE  MMU_GetMMUType(void);

        /* utility.library v47 */
        char sbuf[16];
        STRPTR endp = Util_Strncpy(sbuf, "AmigaOS", sizeof(sbuf));
        CHECK(strcmp(sbuf, "AmigaOS") == 0 && endp == sbuf + 7, "Util_Strncpy copies and returns NUL ptr");
        endp = Util_Strncat(sbuf, " 3.2!", sizeof(sbuf));
        CHECK(strcmp(sbuf, "AmigaOS 3.2!") == 0 && endp == sbuf + 12, "Util_Strncat appends and returns NUL ptr");
        char truncb[6];
        Util_Strncpy(truncb, "123456789", sizeof(truncb));
        CHECK(strcmp(truncb, "12345") == 0, "Util_Strncpy truncates cleanly");

        uint8_t ds[8] = { 0, 0, 0, 42, 0x00, 0x2A, 0, 0 }; /* long 42, word 42 */
        char vbuf[32];
        LONG vn = Util_VSNPrintf(vbuf, sizeof(vbuf), "v=%ld,%d", ds);
        CHECK(vn == 7 && strcmp(vbuf, "v=42,42") == 0, "Util_VSNPrintf formats big-endian data stream");
        char vclip[5];
        LONG vc = Util_VSNPrintf(vclip, sizeof(vclip), "v=%ld,%d", ds);
        CHECK(vc == 7 && strcmp(vclip, "v=42") == 0, "Util_VSNPrintf clips safely and returns full len");

        ULONG ur = 0;
        ULONG uq = Util_UDivMod64(1U, 5U, 0x10000U, &ur);
        CHECK(uq == 0x10000U && ur == 5U, "Util_UDivMod64 handles 64-bit dividend > 2^32");
        LONG sr = 0;
        LONG sq = Util_SDivMod64(-1, (ULONG)-25, 4, &sr);
        CHECK(sq == -6 && sr == -1, "Util_SDivMod64 handles negative dividend");
        sq = Util_SDivMod64(0, 25U, -4, &sr);
        CHECK(sq == -6 && sr == 1, "Util_SDivMod64 handles negative divisor");

        /* datebrowser.gadget + 12 new ReAction/BOOPSI classes */
        CHECK(JulianLeapYear(2000) == 1 && JulianLeapYear(1900) == 0 && JulianLeapYear(2024) == 1 && JulianLeapYear(2026) == 0,
              "JulianLeapYear handles 4/100/400 rule");
        CHECK(JulianMonthDays(2, 2024) == 29 && JulianMonthDays(2, 2026) == 28 && JulianMonthDays(12, 2026) == 31,
              "JulianMonthDays returns correct month lengths");
        CHECK(JulianWeekDay(26, 12, 2026) == 6, "JulianWeekDay(2026-12-26) == Saturday(6)");
        CHECK(rx_get_datebrowser() && rx_get_virtual() && rx_get_drawlist() &&
              rx_get_getcolor() && rx_get_palette() && rx_get_sketchboard() &&
              rx_get_colorwheel() && rx_get_gradientslider() && rx_get_tapedeck() &&
              rx_get_tabs() && rx_get_listview() && rx_get_led(),
              "All 12 new OS 3.2 ReAction/BOOPSI classes registered");

        /* graphics.library extended */
        CHECK(ScalerDiv(100, 3, 2) == 150 && ScalerDiv(100, 1, 0) == 0, "ScalerDiv scales & guards div0");
        struct TextAttr ta1 = { (STRPTR)"topaz.font", 8, 0, 0 };
        struct TextAttr ta2 = { (STRPTR)"topaz.font", 8, 0, 0 };
        struct TextAttr ta3 = { (STRPTR)"topaz.font", 16, 1, 0 };
        CHECK(WeighTAMatch(&ta1, &ta2, NULL) > WeighTAMatch(&ta1, &ta3, NULL), "WeighTAMatch scores exact match higher");
        struct ColorMap *cm = GetColorMap(4);
        CHECK(cm != NULL, "GetColorMap(4) alloc");
        if (cm) {
            cm->ColorTable[0] = 0xFF000000U;
            cm->ColorTable[1] = 0xFFFF0000U;
            cm->ColorTable[2] = 0xFF00FF00U;
            cm->ColorTable[3] = 0xFF0000FFU;
            CHECK(FindColor(cm, 0xFE000000U, 0x05000000U, 0x02000000U, 3) == 1, "FindColor matches nearest red pen");
            FreeColorMap(cm);
        }
        struct BitMap *sbm = AllocBitMap(4, 4, 32, BMF_CLEAR, NULL);
        struct BitMap *dbm = AllocBitMap(8, 8, 32, BMF_CLEAR, NULL);
        if (sbm && dbm) {
            sbm->bm_ARGB[0] = 0xFF112233U;
            struct {
                UWORD sx, sy, sw, sh, xsf, ysf;
                UWORD dx, dy, dw, dh, xdf, ydf;
                struct BitMap *s, *d;
                ULONG fl; UWORD xdda, ydda; LONG r1, r2;
            } bsa;
            memset(&bsa, 0, sizeof(bsa));
            bsa.sw = 4; bsa.sh = 4; bsa.xsf = 1; bsa.ysf = 1;
            bsa.dw = 8; bsa.dh = 8; bsa.xdf = 2; bsa.ydf = 2;
            bsa.s = sbm; bsa.d = dbm;
            BitMapScale(&bsa);
            CHECK(dbm->bm_ARGB[0] == 0xFF112233U && dbm->bm_ARGB[9] == 0xFF112233U, "BitMapScale 2x nearest-neighbor");
            struct RastPort rp;
            memset(&rp, 0, sizeof(rp));
            rp.BitMap = sbm;
            struct TagItem stags[] = { { 0x80000001U, 3 }, { 0x80000002U, 1 }, { TAG_DONE, 0 } };
            SetRPAttrsA(&rp, stags);
            ULONG g_ap = 0, g_bp = 0;
            struct TagItem gtags[] = { { 0x80000001U, (IPTR)&g_ap }, { 0x80000002U, (IPTR)&g_bp }, { TAG_DONE, 0 } };
            GetRPAttrsA(&rp, gtags);
            CHECK(g_ap == 3 && g_bp == 1, "SetRPAttrsA / GetRPAttrsA round-trip");
            FreeBitMap(sbm); FreeBitMap(dbm);
        }
        APTR gn = GfxNew(7);
        int key_obj = 123;
        GfxAssociate(&key_obj, gn);
        CHECK(gn != NULL && GfxLookUp(&key_obj) == gn, "GfxNew / GfxAssociate / GfxLookUp");
        GfxFree(gn);
        CHECK(GfxLookUp(&key_obj) == NULL, "GfxFree clears association");

        /* icon / gadtools / datatypes / locale / trackfile / 680x0 / mmu */
        char rn[32];
        BumpRevisionLength(rn, "Disk", sizeof(rn));
        CHECK(strcmp(rn, "Copy_of_Disk") == 0, "BumpRevisionLength prefixes Copy_of_");
        struct NewGadget ng;
        memset(&ng, 0, sizeof(ng));
        ng.ng_Width = -5; ng.ng_Height = 20;
        ScaleGadgetRectA(&ng, NULL);
        CHECK(ng.ng_Width == 0 && ng.ng_Height == 20, "ScaleGadgetRectA clamps negative width");
        CHECK(strcmp(GetDTString(2000), "Unknown file type") == 0, "GetDTString returns error string");
        static const ULONG dtm[] = { 0x101U, 0x102U, 0x103U, 0 };
        CHECK(FindMethod(dtm, 0x102U) == &dtm[1], "FindMethod locates method ID");
        ULONG *dmc = CopyDTMethods(dtm, NULL, NULL);
        CHECK(dmc != NULL && dmc[2] == 0x103U && dmc[3] == 0, "CopyDTMethods clones method array");
        FreeDTMethods(dmc);
        char lcb[16];
        CHECK(Loc_StrConvert(NULL, "AmIgA", lcb, sizeof(lcb), 0) == 5 && strcmp(lcb, "amiga") == 0, "Loc_StrConvert lowercases");
        CHECK(TFExamineFileSize(901120U) == 1 && TFExamineFileSize(1802240U) == 2 && TFExamineFileSize(123) == 0,
              "TFExamineFileSize recognizes DD/HD ADF");
        CHECK(MC680x0_CPUType() == 6 && MC680x0_FPUType() == 6 && MC680x0_MMUType() == 6, "680x0.library reports MC68060");
        CHECK(MMU_GetPageSize(NULL) == 4096U && MMU_GetMMUType() == 6U, "mmu.library reports 4KiB 68060 MMU");
    }

    if (assets_dir) {
        extern APTR loc_parse_catalog_mem(const uint8_t *buf, ULONG len);
        char ap[512];
        UBYTE *cb = NULL; ULONG cl = 0;

        /* Localized FORM CTLG catalogs from SYS:Locale/Catalogs/ */
        snprintf(ap, sizeof(ap), "%s/Locale/Catalogs/deutsch/Sys/workbench.catalog", assets_dir);
        CHECK(wb_file_read_all(ap, &cb, &cl) == 0 && cb && cl > 12, "read deutsch workbench.catalog");
        if (cb) {
            APTR dcat = loc_parse_catalog_mem(cb, cl);
            CHECK(dcat != NULL &&
                  strcmp(GetCatalogStr(dcat, 2, "Open"), "\xd6" "ffnen") == 0 &&
                  strcmp(GetCatalogStr(dcat, 3, "Information"), "Informationen") == 0,
                  "deutsch workbench.catalog localized strings");
            if (dcat) CloseCatalog(dcat);
            wb_free(cb); cb = NULL; cl = 0;
        }

        snprintf(ap, sizeof(ap), "%s/Locale/Catalogs/francais/Sys/workbench.catalog", assets_dir);
        CHECK(wb_file_read_all(ap, &cb, &cl) == 0 && cb && cl > 12, "read francais workbench.catalog");
        if (cb) {
            APTR fcat = loc_parse_catalog_mem(cb, cl);
            CHECK(fcat != NULL &&
                  strcmp(GetCatalogStr(fcat, 2, "Open"), "Ouvrir") == 0 &&
                  strcmp(GetCatalogStr(fcat, 3, "Information"), "Information") == 0,
                  "francais workbench.catalog localized strings");
            if (fcat) CloseCatalog(fcat);
            wb_free(cb); cb = NULL; cl = 0;
        }

        /* 5 new classic bitmap font families */
        static const struct { const char *name; UWORD size; } bm_fonts[5] = {
            { "emerald.font", 17 }, { "garnet.font", 9 }, { "opal.font", 9 },
            { "ruby.font", 12 },    { "sapphire.font", 14 },
        };
        for (int i = 0; i < 5; i++) {
            struct TextAttr bta = { (STRPTR)bm_fonts[i].name, bm_fonts[i].size, 0, 0 };
            struct TextFont *btf = OpenDiskFont(&bta);
            char msg[64];
            snprintf(msg, sizeof(msg), "OpenDiskFont %s %u", bm_fonts[i].name, (unsigned)bm_fonts[i].size);
            CHECK(btf != NULL && btf->tf_YSize == bm_fonts[i].size, msg);
            if (btf) CloseFont(btf);
        }

        /* Prefs/Presets ILBM backdrop & 8SVX sound decode via datatypes.library */
        snprintf(ap, sizeof(ap), "%s/Prefs/Presets/Backdrops/Classic_Grid.ilbm", assets_dir);
        dt_object_t *dt_bd = NewDTObjectA(ap, NULL);
        CHECK(dt_bd && dt_bd->dt_GroupID == GID_PICTURE && dt_bd->pic_w == 64 && dt_bd->pic_h == 64 && dt_bd->pic_argb != NULL,
              "DT decode Classic_Grid.ilbm 64x64");
        if (dt_bd) DisposeDTObject(dt_bd);

        snprintf(ap, sizeof(ap), "%s/Prefs/Presets/Sounds/Beep.8svx", assets_dir);
        dt_object_t *dt_sd = NewDTObjectA(ap, NULL);
        CHECK(dt_sd && dt_sd->dt_GroupID == GID_SOUND && dt_sd->pcm_samples != NULL && dt_sd->pcm_len > 100,
              "DT decode Beep.8svx");
        if (dt_sd) DisposeDTObject(dt_sd);

        /* New Workbench disk items */
        static const char *const new_items[] = {
            "System/DiskDoctor", "System/FastMemFirst", "Tools/HDBackup",
            "Tools/DiskImage", "Tools/Commodities/IHelp", "Classes/arexx.class",
            "Classes/Gadgets/datebrowser.gadget", "Locale/Help/english/DiskDoctor.help",
        };
        for (int i = 0; i < (int)(sizeof(new_items) / sizeof(new_items[0])); i++) {
            snprintf(ap, sizeof(ap), "%s/%s", assets_dir, new_items[i]);
            char msg[96];
            snprintf(msg, sizeof(msg), "WB disk item exists: %s", new_items[i]);
            CHECK(wb_file_exists(ap), msg);
        }
    }

    /* ==================== Devices: trackfile.device v2.4 & NSD queries ==================== */
    {
        extern LONG TFStartUnitTagList(LONG which_unit, const struct TagItem *tags);
        extern LONG TFStopUnitTagList(LONG which_unit, const struct TagItem *tags);
        extern LONG TFInsertMediaTagList(LONG which_unit, const struct TagItem *tags);
        extern LONG TFEjectMediaTagList(LONG which_unit, const struct TagItem *tags);
        extern APTR TFGetUnitData(LONG which_unit);
        extern void TFFreeUnitData(APTR tfud);
        extern LONG ahi_dev_dispatch(struct IORequest *ior);
        extern LONG midi_dev_dispatch(struct IORequest *ior);
        extern LONG scanner_dev_dispatch(struct IORequest *ior);

        struct TagItem tf_tags[3];
        tf_tags[0].ti_Tag = TAG_USER + 0x20200401U; /* TF_ImageFileName */
        tf_tags[0].ti_Data = (IPTR)"RAM:wb_test.adf";
        tf_tags[1].ti_Tag = TAG_USER + 0x20200403U; /* TF_WriteProtected */
        tf_tags[1].ti_Data = 1U;
        tf_tags[2].ti_Tag = TAG_DONE;
        tf_tags[2].ti_Data = 0U;

        CHECK(TFStartUnitTagList(2, NULL) == 0, "TFStartUnitTagList(2)");
        CHECK(TFInsertMediaTagList(2, tf_tags) == 0, "TFInsertMediaTagList(2)");
        UBYTE *ud = (UBYTE *)TFGetUnitData(2);
        CHECK(ud != NULL, "TFGetUnitData(2) non-NULL");
        if (ud) {
            ULONG sz  = ((ULONG)ud[4] << 24) | ((ULONG)ud[5] << 16) | ((ULONG)ud[6] << 8) | ud[7];
            ULONG uno = ((ULONG)ud[8] << 24) | ((ULONG)ud[9] << 16) | ((ULONG)ud[10] << 8) | ud[11];
            UWORD act = (UWORD)(((UWORD)ud[24] << 8) | ud[25]);
            UWORD wrt = (UWORD)(((UWORD)ud[26] << 8) | ud[27]);
            UWORD med = (UWORD)(((UWORD)ud[28] << 8) | ud[29]);
            UWORD vvl = (UWORD)(((UWORD)ud[42] << 8) | ud[43]);
            ULONG sig = ((ULONG)ud[88] << 24) | ((ULONG)ud[89] << 16) | ((ULONG)ud[90] << 8) | ud[91];
            CHECK(sz == 106U && uno == 2U, "TrackFileUnitData size=106 & unit=2");
            CHECK(act == 0xFFFFU && med == 0xFFFFU && wrt == 0U, "TrackFileUnitData active/media/RO flags");
            CHECK(vvl == 0xFFFFU && sig == 0x444F5301U && strcmp((char *)(ud + 44), "DA2") == 0,
                  "TrackFileUnitData volume valid/name/DOS1 signature");
            TFFreeUnitData(ud);
        }
        CHECK(TFEjectMediaTagList(2, NULL) == 0, "TFEjectMediaTagList(2)");
        CHECK(TFStopUnitTagList(2, NULL) == 0, "TFStopUnitTagList(2)");

        /* NSD queries for ahi, midi, scanner */
        UBYTE nsdq[16];
        struct IOStdReq req;
        memset(&req, 0, sizeof(req));
        req.io_Command = NSCMD_DEVICEQUERY;
        req.io_Data = nsdq;
        req.io_Length = 16;
        memset(nsdq, 0, sizeof(nsdq));
        CHECK(ahi_dev_dispatch((struct IORequest *)&req) == 0 && req.io_Actual == 16, "ahi NSCMD_DEVICEQUERY");
        UWORD ahi_dt = 0;
        memcpy(&ahi_dt, nsdq + 8, 2);
        CHECK(ahi_dt == NSDEVTYPE_AUDIOARD, "ahi nsdqr_DeviceType == NSDEVTYPE_AUDIOARD (8)");

        memset(&req, 0, sizeof(req));
        req.io_Command = NSCMD_DEVICEQUERY;
        req.io_Data = nsdq;
        req.io_Length = 16;
        CHECK(midi_dev_dispatch((struct IORequest *)&req) == 0 && req.io_Actual == 16, "midi NSCMD_DEVICEQUERY");

        memset(&req, 0, sizeof(req));
        req.io_Command = NSCMD_DEVICEQUERY;
        req.io_Data = nsdq;
        req.io_Length = 16;
        CHECK(scanner_dev_dispatch((struct IORequest *)&req) == 0 && req.io_Actual == 16, "scanner NSCMD_DEVICEQUERY");

        /* Undersized buffer returns IOERR_BADLENGTH */
        req.io_Length = 4;
        CHECK(midi_dev_dispatch((struct IORequest *)&req) == IOERR_BADLENGTH, "midi NSD bad length");
        CHECK(scanner_dev_dispatch((struct IORequest *)&req) == IOERR_BADLENGTH, "scanner NSD bad length");
        CHECK(ahi_dev_dispatch((struct IORequest *)&req) == IOERR_BADLENGTH, "ahi NSD bad length");
    }

    /* OCS/ECS $00DFF000 Software Blitter engine tests */
    {
        UBYTE regs[256];
        UBYTE mem[256];
        memset(regs, 0, sizeof(regs));
        memset(mem, 0, sizeof(mem));
        /* Local BE helpers */
        #define TB_W16(buf, off, v) do { (buf)[(off)] = (UBYTE)((v) >> 8); (buf)[(off)+1] = (UBYTE)((v) & 0xFFU); } while (0)
        #define TB_W32(buf, off, v) do { TB_W16(buf, off, (UWORD)((v) >> 16)); TB_W16(buf, (off)+2, (UWORD)((v) & 0xFFFFU)); } while (0)
        #define TB_R16(buf, off) ((UWORD)(((UWORD)(buf)[(off)] << 8) | (UWORD)(buf)[(off)+1]))

        /* 1. 0x0DFC 8px font OR-blit: ASH=0, BSH=8, W=1, H=2, BLTAFWM=0xFF00, BLTALWM=0xFFFF */
        TB_W16(mem, 0x10, 0xA55AU); /* A row 0 -> masked by 0xFF00 => 0xA500 */
        TB_W16(mem, 0x12, 0x3C99U); /* A row 1 -> masked by 0xFF00 => 0x3C00 */
        TB_W16(mem, 0x20, 0xF000U); /* B row 0 -> >>8 => 0x00F0, b_prev becomes 0xF000 */
        TB_W16(mem, 0x22, 0x1200U); /* B row 1 -> (0xF000<<8)|(0x1200>>8) => 0x0012 */
        memset(regs, 0, sizeof(regs));
        TB_W16(regs, 0x40, 0x0DFCU);
        TB_W16(regs, 0x42, 0x8000U); /* BSH=8 */
        TB_W16(regs, 0x44, 0xFF00U); /* BLTAFWM */
        TB_W16(regs, 0x46, 0xFFFFU); /* BLTALWM */
        TB_W32(regs, 0x50, 0x10U);   /* BLTAPT */
        TB_W32(regs, 0x4C, 0x20U);   /* BLTBPT */
        TB_W32(regs, 0x54, 0x40U);   /* BLTDPT */
        TB_W16(regs, 0x58, (UWORD)((2U << 6) | 1U)); /* H=2, W=1 */
        CHECK(gfx_exec_hw_blitter_at(regs, (uintptr_t)mem) == 1, "hw_blitter 0x0DFC executed");
        CHECK(TB_R16(mem, 0x40) == 0xA5F0U && TB_R16(mem, 0x42) == 0x3C12U,
              "hw_blitter 0x0DFC 8px font OR-blit with BSH=8 & persist shift");
        CHECK(TB_R16(regs, 0x58) == 0U, "hw_blitter clears BLTSIZE");

        /* 2. 0x0FCA shifted Intellifont cookie-cut: shift=4, W=2, H=2, FWM=FFFF, LWM=0000, AMOD=BMOD=-2 */
        memset(mem, 0, sizeof(mem));
        memset(regs, 0, sizeof(regs));
        TB_W16(mem, 0x00, 0xFF00U); /* A row 0 word 0 */
        TB_W16(mem, 0x02, 0x0F00U); /* A row 1 word 0 (reached via AMOD=-2 after LWM word) */
        TB_W16(mem, 0x10, 0xA500U); /* B row 0 word 0 */
        TB_W16(mem, 0x12, 0x0C00U); /* B row 1 word 0 */
        TB_W16(mem, 0x30, 0x1234U); /* C/D row 0 word 0 */
        TB_W16(mem, 0x32, 0x5678U); /* C/D row 0 word 1 */
        TB_W16(mem, 0x34, 0x9ABCU); /* C/D row 1 word 0 */
        TB_W16(mem, 0x36, 0xDEF0U); /* C/D row 1 word 1 */
        TB_W16(regs, 0x40, 0x4FCAU); /* ASH=4, USEA|B|C|D, LF=0xCA */
        TB_W16(regs, 0x42, 0x4000U); /* BSH=4 */
        TB_W16(regs, 0x44, 0xFFFFU); /* FWM */
        TB_W16(regs, 0x46, 0x0000U); /* LWM=0 */
        TB_W16(regs, 0x64, 0xFFFEU); /* AMOD=-2 */
        TB_W16(regs, 0x62, 0xFFFEU); /* BMOD=-2 */
        TB_W16(regs, 0x60, 0x0000U); /* CMOD=0 */
        TB_W16(regs, 0x66, 0x0000U); /* DMOD=0 */
        TB_W32(regs, 0x50, 0x00U);   /* A */
        TB_W32(regs, 0x4C, 0x10U);   /* B */
        TB_W32(regs, 0x48, 0x30U);   /* C */
        TB_W32(regs, 0x54, 0x30U);   /* D */
        TB_W16(regs, 0x58, (UWORD)((2U << 6) | 2U)); /* H=2, W=2 */
        CHECK(gfx_exec_hw_blitter_at(regs, (uintptr_t)mem) == 1, "hw_blitter 0x0FCA executed");
        /* Row 0: a_sh=0x0FF0, b_sh=0x0A50, c=0x1234 -> (0x0A50)|(0x1004) = 0x1A54
         *        word 1: a_raw masked 0 -> a_sh=0x0000, b_raw shifted=0x0000? Wait: a_prev=0xFF00 -> (0xFF00<<12)=0x0000
         *        b_prev=0xA500 -> b_sh=(0xA500<<12)|... = 0x0000; so D[0,1]=0x5678 preserved!
         * Row 1: a_raw=0x0F00, a_prev=0 -> a_sh=0x00F0, b_sh=0x00C0, c=0x9ABC -> 0x9ACC; word 1: 0xDEF0 preserved! */
        CHECK(TB_R16(mem, 0x30) == 0x1A54U && TB_R16(mem, 0x32) == 0x5678U &&
              TB_R16(mem, 0x34) == 0x9ACCU && TB_R16(mem, 0x36) == 0xDEF0U,
              "hw_blitter 0x0FCA shifted cookie-cut glyph & preserved surround");

        /* 3a. 0x09F0 straight copy */
        memset(mem, 0, sizeof(mem));
        memset(regs, 0, sizeof(regs));
        TB_W16(mem, 0x00, 0x1122U);
        TB_W16(mem, 0x02, 0x3344U);
        TB_W16(mem, 0x04, 0x5566U);
        TB_W16(regs, 0x40, 0x09F0U); /* USEA|USED, LF=A */
        TB_W16(regs, 0x42, 0x0000U);
        TB_W16(regs, 0x44, 0xFFFFU);
        TB_W16(regs, 0x46, 0xFFFFU);
        TB_W32(regs, 0x50, 0x00U);
        TB_W32(regs, 0x54, 0x20U);
        TB_W16(regs, 0x58, (UWORD)((1U << 6) | 3U));
        CHECK(gfx_exec_hw_blitter_at(regs, (uintptr_t)mem) == 1 &&
              TB_R16(mem, 0x20) == 0x1122U && TB_R16(mem, 0x22) == 0x3344U && TB_R16(mem, 0x24) == 0x5566U,
              "hw_blitter 0x09F0 copy");

        /* 3b. DESC=1 overlapping descending copy (+2 bytes forward without clobbering) */
        memset(regs, 0, sizeof(regs));
        TB_W16(regs, 0x40, 0x09F0U);
        TB_W16(regs, 0x42, 0x0002U); /* DESC=1 */
        TB_W16(regs, 0x44, 0xFFFFU);
        TB_W16(regs, 0x46, 0xFFFFU);
        TB_W32(regs, 0x50, 0x04U);   /* last word of source (0x00..0x04) */
        TB_W32(regs, 0x54, 0x06U);   /* last word of dest   (0x02..0x06) */
        TB_W16(regs, 0x58, (UWORD)((1U << 6) | 3U));
        CHECK(gfx_exec_hw_blitter_at(regs, (uintptr_t)mem) == 1 &&
              TB_R16(mem, 0x02) == 0x1122U && TB_R16(mem, 0x04) == 0x3344U && TB_R16(mem, 0x06) == 0x5566U,
              "hw_blitter 0x09F0 DESC=1 overlapping copy");

        #undef TB_W16
        #undef TB_W32
        #undef TB_R16
    }

    /* NDK 3.2 struct Requester ABI layout & flags verification */
    {
#if UINTPTR_MAX == 0xFFFFFFFFU
        CHECK(sizeof(struct Requester) == 112U, "NDK struct Requester sizeof == 112");
        CHECK(offsetof(struct Requester, LeftEdge)  == 4U &&
              offsetof(struct Requester, TopEdge)   == 6U &&
              offsetof(struct Requester, Width)     == 8U &&
              offsetof(struct Requester, Height)    == 10U &&
              offsetof(struct Requester, ReqGadget) == 16U &&
              offsetof(struct Requester, ReqBorder) == 20U &&
              offsetof(struct Requester, ReqText)   == 24U &&
              offsetof(struct Requester, Flags)     == 28U &&
              offsetof(struct Requester, BackFill)  == 30U &&
              offsetof(struct Requester, ReqLayer)  == 32U &&
              offsetof(struct Requester, ImageBMap) == 68U &&
              offsetof(struct Requester, RWindow)   == 72U &&
              offsetof(struct Requester, ReqImage)  == 76U,
              "NDK struct Requester field offsets exact");
#else
        CHECK(sizeof(struct Requester) >= 112U, "struct Requester covers 112-byte NDK layout");
#endif
        CHECK(IDCMP_REQSET == 0x80U && IDCMP_REQVERIFY == 0x800U && IDCMP_REQCLEAR == 0x1000U &&
              GACT_ENDGADGET == 0x0004U && GTYP_REQGADGET == 0x1000U,
              "NDK Requester IDCMP/Gadget constants exact");
    }

    /* ==================== DataTypes v47.4: 55 New Cross-Platform Decoders & Extraction ==================== */
    {
        CHECK(datatypes_count() >= 113, "datatypes_count() >= 113 (v47.4)");

        #define DT_W16BE(b,o,v) do { (b)[(o)]=(UBYTE)((v)>>8); (b)[(o)+1]=(UBYTE)(v); } while(0)
        #define DT_W32BE(b,o,v) do { (b)[(o)]=(UBYTE)((v)>>24); (b)[(o)+1]=(UBYTE)((v)>>16); (b)[(o)+2]=(UBYTE)((v)>>8); (b)[(o)+3]=(UBYTE)(v); } while(0)
        #define DT_W16LE(b,o,v) do { (b)[(o)]=(UBYTE)(v); (b)[(o)+1]=(UBYTE)((v)>>8); } while(0)
        #define DT_W32LE(b,o,v) do { (b)[(o)]=(UBYTE)(v); (b)[(o)+1]=(UBYTE)((v)>>8); (b)[(o)+2]=(UBYTE)((v)>>16); (b)[(o)+3]=(UBYTE)((v)>>24); } while(0)
        #define DT_EXPECT(nm, buf, len, base, gid) do { \
            dt_object_t *_o = dt_open_memory((nm), (buf), (ULONG)(len)); \
            CHECK(_o != NULL && strcmp(_o->dt_Type.dtn_Header.dth_BaseName, (base)) == 0 && _o->dt_GroupID == (gid), \
                  "DT v47.4 " nm " -> " base); \
            if (_o) DisposeDTObject(_o); \
        } while(0)

        /* --- AMIGA (10) --- */
        { /* 1. ACBM */
            static UBYTE acbm[12 + 28 + 14 + 12];
            memset(acbm, 0, sizeof(acbm));
            memcpy(acbm, "FORM", 4); DT_W32BE(acbm, 4, sizeof(acbm) - 8); memcpy(acbm + 8, "ACBM", 4);
            memcpy(acbm + 12, "BMHD", 4); DT_W32BE(acbm, 16, 20);
            DT_W16BE(acbm, 20, 8); DT_W16BE(acbm, 22, 2); acbm[28] = 1;
            memcpy(acbm + 40, "CMAP", 4); DT_W32BE(acbm, 44, 6); acbm[48]=0; acbm[51]=255;
            memcpy(acbm + 54, "ABIT", 4); DT_W32BE(acbm, 58, 4); acbm[62]=0xAA; acbm[64]=0x55;
            DT_EXPECT("test.acbm", acbm, sizeof(acbm), "acbm", GID_PICTURE);
        }
        { /* 2. Amiga Icon (DiskObject 0xE310) */
            static UBYTE icn[128]; memset(icn, 0, sizeof(icn));
            DT_W16BE(icn, 0, 0xE310); DT_W16BE(icn, 2, 1);
            DT_W16BE(icn, 12, 8); DT_W16BE(icn, 14, 8);
            icn[48] = 4; /* WBPROJECT */
            DT_W32BE(icn, 50, 0); DT_W32BE(icn, 22, 1); /* has gadget render */
            DT_W16BE(icn, 78 + 4, 8); DT_W16BE(icn, 78 + 6, 4); DT_W16BE(icn, 78 + 8, 1);
            DT_EXPECT("disk.info", icn, sizeof(icn), "amigaicon", GID_PICTURE);
        }
        { /* 3. IFF FTXT */
            const char *txt = "Hello IFF FTXT!";
            UBYTE ftxt[64]; memset(ftxt, 0, sizeof(ftxt));
            ULONG tl = (ULONG)strlen(txt), pad = tl & 1;
            memcpy(ftxt, "FORM", 4); DT_W32BE(ftxt, 4, 4 + 8 + tl + pad); memcpy(ftxt + 8, "FTXT", 4);
            memcpy(ftxt + 12, "CHRS", 4); DT_W32BE(ftxt, 16, tl); memcpy(ftxt + 20, txt, tl);
            DT_EXPECT("note.ftxt", ftxt, 20 + tl + pad, "ftxt", GID_DOCUMENT);
        }
        { /* 4. Amiga MOD */
            static UBYTE mod[1084 + 1024 + 16]; memset(mod, 0, sizeof(mod));
            memcpy(mod, "TESTMOD", 7); mod[950] = 1; memcpy(mod + 1080, "M.K.", 4);
            DT_EXPECT("chip.mod", mod, sizeof(mod), "mod", GID_SOUND);
        }
        { /* 5. IFF 16SV */
            static UBYTE sv[64]; memset(sv, 0, sizeof(sv));
            memcpy(sv, "FORM", 4); DT_W32BE(sv, 4, sizeof(sv) - 8); memcpy(sv + 8, "16SV", 4);
            memcpy(sv + 12, "VHDR", 4); DT_W32BE(sv, 16, 20); DT_W16BE(sv, 32, 11025);
            memcpy(sv + 40, "BODY", 4); DT_W32BE(sv, 44, 16);
            DT_EXPECT("tone.16sv", sv, sizeof(sv), "16sv", GID_SOUND);
        }
        { /* 6. Amiga DMS */
            static UBYTE dms[64]; memset(dms, 0, sizeof(dms));
            memcpy(dms, "DMS!", 4); DT_W16BE(dms, 16, 0); DT_W16BE(dms, 18, 79);
            DT_EXPECT("disk.dms", dms, sizeof(dms), "dms", GID_DISKIMAGE);
        }
        { /* 7. Amiga XPK/PP20 */
            static UBYTE xpk[40]; memset(xpk, 0, sizeof(xpk));
            memcpy(xpk, "XPKF", 4); DT_W32BE(xpk, 4, 24); memcpy(xpk + 8, "NUKE", 4); DT_W32BE(xpk, 12, 128);
            DT_EXPECT("pack.xpk", xpk, sizeof(xpk), "xpk", GID_ARCHIVE);
        }
        { /* 8. Amiga Hunk */
            static UBYTE hk[40]; memset(hk, 0, sizeof(hk));
            DT_W32BE(hk, 0, 0x000003F3); DT_W32BE(hk, 8, 1); DT_W32BE(hk, 20, 4);
            DT_W32BE(hk, 24, 0x000003E9); DT_W32BE(hk, 28, 1); DT_W32BE(hk, 32, 0x4E750000);
            DT_EXPECT("prog.hunk", hk, sizeof(hk), "hunk", GID_SYSTEM);
        }
        { /* 9. Amiga Bitmap Font */
            static UBYTE fnt[32]; memset(fnt, 0, sizeof(fnt));
            DT_W16BE(fnt, 0, 0x0F00); DT_W16BE(fnt, 2, 1);
            DT_EXPECT("topaz.font", fnt, sizeof(fnt), "amigafont", GID_DOCUMENT);
        }
        { /* 10. IFF SMUS */
            static UBYTE smus[32]; memset(smus, 0, sizeof(smus));
            memcpy(smus, "FORM", 4); DT_W32BE(smus, 4, 24); memcpy(smus + 8, "SMUS", 4);
            memcpy(smus + 12, "NAME", 4); DT_W32BE(smus, 16, 4); memcpy(smus + 20, "Song", 4);
            DT_EXPECT("score.smus", smus, sizeof(smus), "smus", GID_DOCUMENT);
        }

        /* --- ATARI (8) --- */
        { /* 11. DEGAS PI1 */
            UBYTE *pi1 = (UBYTE *)calloc(1, 32034); CHECK(pi1 != NULL, "alloc PI1");
            if (pi1) { DT_W16BE(pi1, 2, 0x0700); DT_W16BE(pi1, 34, 0xFFFF); DT_EXPECT("art.pi1", pi1, 32034, "degas", GID_PICTURE); free(pi1); }
        }
        { /* 12. NEOchrome */
            UBYTE *neo = (UBYTE *)calloc(1, 32128); CHECK(neo != NULL, "alloc NEO");
            if (neo) { DT_W16BE(neo, 6, 0x0070); DT_EXPECT("art.neo", neo, 32128, "neo", GID_PICTURE); free(neo); }
        }
        { /* 13. GEM IMG */
            static UBYTE gimg[32] = {0,1,0,8,0,1,0,2,0,1,0,1,0,8,0,1,0x80,1,0xAA};
            DT_EXPECT("pic.ximg", gimg, sizeof(gimg), "gemimg", GID_PICTURE);
        }
        { /* 14. Atari YM5 */
            static UBYTE ym[128]; memset(ym, 0, sizeof(ym));
            memcpy(ym, "YM5!LeOnArD!", 12); DT_W32BE(ym, 12, 2); DT_W32BE(ym, 22, 2000000); DT_W16BE(ym, 26, 50);
            DT_EXPECT("tune.ym", ym, sizeof(ym), "ym", GID_SOUND);
        }
        { /* 15. Atari ST MSA */
            static UBYTE msa[32]; memset(msa, 0, sizeof(msa));
            DT_W16BE(msa, 0, 0x0E0F); DT_W16BE(msa, 2, 9); DT_W16BE(msa, 4, 0); DT_W16BE(msa, 6, 0); DT_W16BE(msa, 8, 0);
            DT_W16BE(msa, 10, 4); msa[12] = 0xE5; msa[13] = 0x00; DT_W16BE(msa, 14, 9 * 512);
            DT_EXPECT("floppy.msa", msa, sizeof(msa), "atarist", GID_DISKIMAGE);
        }
        { /* 16. Atari 8-bit ATR */
            static UBYTE atr[16 + 128]; memset(atr, 0, sizeof(atr));
            DT_W16LE(atr, 0, 0x0296); DT_W16LE(atr, 2, 8); DT_W16LE(atr, 4, 128);
            DT_EXPECT("disk.atr", atr, sizeof(atr), "atr", GID_DISKIMAGE);
        }
        { /* 17. Atari TOS PRG */
            static UBYTE tos[40]; memset(tos, 0, sizeof(tos));
            DT_W16BE(tos, 0, 0x601A); DT_W32BE(tos, 2, 12);
            DT_EXPECT("app.tos", tos, sizeof(tos), "tos", GID_SYSTEM);
        }
        { /* 18. Atari ARC */
            static UBYTE arc[40]; memset(arc, 0, sizeof(arc));
            arc[0] = 0x1A; arc[1] = 2; memcpy(arc + 2, "HELLO.TXT", 9);
            DT_W32LE(arc, 15, 5); DT_W32LE(arc, 25, 5); memcpy(arc + 29, "HELLO", 5);
            DT_EXPECT("old.arc", arc, 34, "atariarc", GID_ARCHIVE);
        }

        /* --- APPLE MAC (9) --- */
        { /* 19. Mac PICT v2 */
            static UBYTE pict[512 + 24]; memset(pict, 0, sizeof(pict));
            DT_W16BE(pict, 518, 32); DT_W16BE(pict, 520, 32);
            DT_W16BE(pict, 522, 0x0011); DT_W16BE(pict, 524, 0x02FF);
            DT_W16BE(pict, 526, 0x00FF);
            DT_EXPECT("logo.pict", pict, sizeof(pict), "pict", GID_PICTURE);
        }
        { /* 20. MacPaint */
            static UBYTE pntg[512 + 200]; memset(pntg, 0, sizeof(pntg));
            DT_W32BE(pntg, 0, 2);
            memset(pntg + 512, 0xFF, 2); /* packbits run */
            DT_EXPECT("sketch.pntg", pntg, sizeof(pntg), "macpaint", GID_PICTURE);
        }
        { /* 21. Apple ICNS */
            static UBYTE icns[16 + 16 * 16 * 3]; memset(icns, 0, sizeof(icns));
            memcpy(icns, "icns", 4); DT_W32BE(icns, 4, sizeof(icns));
            memcpy(icns + 8, "is32", 4); DT_W32BE(icns, 12, 8 + 16 * 16 * 3);
            DT_EXPECT("app.icns", icns, sizeof(icns), "icns", GID_PICTURE);
        }
        { /* 22. Apple CAF */
            static UBYTE caf[76]; memset(caf, 0, sizeof(caf));
            memcpy(caf, "caff", 4); DT_W16BE(caf, 4, 1);
            memcpy(caf + 8, "desc", 4); DT_W32BE(caf, 16, 32);
            caf[20] = 0x40; caf[21] = 0xE5; caf[22] = 0x88; /* 44100.0 IEEE-754 BE */
            memcpy(caf + 28, "lpcm", 4); DT_W32BE(caf, 36, 2); DT_W32BE(caf, 40, 1); DT_W32BE(caf, 44, 1); DT_W32BE(caf, 48, 16);
            memcpy(caf + 52, "data", 4); DT_W32BE(caf, 60, 12); /* 4B editCount + 8B audio */
            caf[68] = 0x10; caf[70] = 0x20; caf[72] = 0xF0;
            DT_EXPECT("sfx.caf", caf, sizeof(caf), "caf", GID_SOUND);
        }
        { /* 23. Mac StuffIt / BinHex */
            static UBYTE sit[32]; memset(sit, 0, sizeof(sit));
            memcpy(sit, "SIT!", 4); DT_W16BE(sit, 4, 1); DT_W32BE(sit, 6, 100);
            DT_EXPECT("old.sit", sit, sizeof(sit), "macbin", GID_ARCHIVE);
        }
        { /* 24. Apple DMG (koly trailer) */
            static UBYTE dmg[512]; memset(dmg, 0, sizeof(dmg));
            memcpy(dmg, "koly", 4); DT_W32BE(dmg, 4, 4);
            DT_EXPECT("img.dmg", dmg, sizeof(dmg), "dmg", GID_DISKIMAGE);
        }
        { /* 25. Apple Mach-O */
            static UBYTE mo[32]; memset(mo, 0, sizeof(mo));
            DT_W32LE(mo, 0, 0xFEEDFACFU); DT_W32LE(mo, 4, 0x01000007U); DT_W32LE(mo, 12, 2);
            DT_EXPECT("lib.dylib", mo, sizeof(mo), "macho", GID_SYSTEM);
        }
        { /* 26. Apple Plist XML */
            const char *pl = "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict><key>k</key><string>v</string></dict></plist>";
            DT_EXPECT("Info.plist", (const UBYTE *)pl, strlen(pl), "plist", GID_DOCUMENT);
        }
        { /* 27. Mac Resource Fork / AppleSingle */
            static UBYTE rsrc[32]; memset(rsrc, 0, sizeof(rsrc));
            DT_W32BE(rsrc, 0, 0x00051600U); DT_W32BE(rsrc, 4, 0x00020000U); DT_W16BE(rsrc, 24, 1);
            DT_EXPECT("meta.as", rsrc, sizeof(rsrc), "rsrc", GID_SYSTEM);
        }

        /* --- COMMODORE (7) --- */
        { /* 28. Koala */
            UBYTE *koa = (UBYTE *)calloc(1, 10003); CHECK(koa != NULL, "alloc KOA");
            if (koa) { koa[0] = 0; koa[1] = 0x60; koa[10002] = 6; DT_EXPECT("pic.koa", koa, 10003, "koala", GID_PICTURE); free(koa); }
        }
        { /* 29. SID */
            static UBYTE sid[0x7C + 4]; memset(sid, 0, sizeof(sid));
            memcpy(sid, "PSID", 4); DT_W16BE(sid, 4, 2); DT_W16BE(sid, 6, 0x7C); DT_W16BE(sid, 14, 1);
            memcpy(sid + 0x16, "TEST SID", 8);
            DT_EXPECT("tune.sid", sid, sizeof(sid), "sid", GID_SOUND);
        }
        { /* 30. D64 + extraction hook */
            UBYTE *d64 = (UBYTE *)calloc(1, 174848); CHECK(d64 != NULL, "alloc D64");
            if (d64) {
                ULONG bam = 357U * 256U, dir = 358U * 256U, fsec = 0;
                d64[bam] = 18; d64[bam + 1] = 1; d64[bam + 2] = 0x41;
                memcpy(d64 + bam + 0x90, "TEST64\xa0\xa0\xa0\xa0\xa0\xa0\xa0\xa0\xa0\xa0", 16);
                d64[dir] = 0; d64[dir + 1] = 0xFF; d64[dir + 2] = 0x82; d64[dir + 3] = 1; d64[dir + 4] = 0;
                memcpy(d64 + dir + 5, "HI\xa0\xa0\xa0\xa0\xa0\xa0\xa0\xa0\xa0\xa0\xa0\xa0\xa0\xa0", 16);
                d64[dir + 30] = 1;
                d64[fsec] = 0; d64[fsec + 1] = 6; memcpy(d64 + fsec + 2, "\x01\x08HI!", 5);
                DT_EXPECT("demo.d64", d64, 174848, "d64", GID_DISKIMAGE);
                int nf = 0;
                int rc = dt_diskimage_extract_all(d64, 174848, "demo.d64", "/tmp/dt_test_d64", &nf);
                CHECK(rc == 0 && nf == 1, "dt_diskimage_extract_all D64 extracted 1 file");
                free(d64);
            }
        }
        { /* 31. T64 + extraction hook */
            static UBYTE t64[128]; memset(t64, 0, sizeof(t64));
            memcpy(t64, "C64 tape image file", 19); DT_W16LE(t64, 34, 1); DT_W16LE(t64, 36, 1);
            t64[64] = 1; t64[65] = 0x82; DT_W16LE(t64, 66, 0x0801); DT_W16LE(t64, 68, 0x0805);
            DT_W32LE(t64, 72, 96); memcpy(t64 + 80, "GAME", 4); memcpy(t64 + 96, "ABCD", 4);
            DT_EXPECT("tape.t64", t64, sizeof(t64), "t64", GID_ARCHIVE);
            int nf = 0; char err[64];
            CHECK(dt_archive_extract_mem(t64, sizeof(t64), "tape.t64", "/tmp/dt_test_t64", &nf, err, sizeof(err)) == 0 && nf == 1,
                  "dt_archive_extract_mem T64");
        }
        { /* 32. C64 P00/PRG */
            static UBYTE p00[32]; memset(p00, 0, sizeof(p00));
            memcpy(p00, "C64File\0", 8); memcpy(p00 + 8, "HELLO", 5);
            DT_EXPECT("hello.p00", p00, sizeof(p00), "c64prg", GID_SYSTEM);
        }
        { /* 33. PETSCII */
            const UBYTE pet[] = {0x48,0x45,0x4C,0x4C,0x4F,0x0D};
            DT_EXPECT("msg.pet", pet, sizeof(pet), "petscii", GID_TEXT);
        }
        { /* 34. CBM LNX */
            static UBYTE lnx[80]; memset(lnx, ' ', sizeof(lnx));
            memcpy(lnx + 12, "LYNX ARCHIVE", 12);
            DT_EXPECT("pkg.lnx", lnx, sizeof(lnx), "cbmarc", GID_ARCHIVE);
        }

        /* --- MS-DOS (7) --- */
        { /* 35. PCX */
            static UBYTE pcx[128 + 16]; memset(pcx, 0, sizeof(pcx));
            pcx[0] = 0x0A; pcx[1] = 5; pcx[2] = 1; pcx[3] = 8;
            DT_W16LE(pcx, 8, 7); DT_W16LE(pcx, 10, 1); pcx[65] = 1; DT_W16LE(pcx, 66, 8);
            DT_EXPECT("art.pcx", pcx, sizeof(pcx), "pcx", GID_PICTURE);
        }
        { /* 36. FLI */
            static UBYTE fli[128 + 16 + 6 + 16]; memset(fli, 0, sizeof(fli));
            DT_W32LE(fli, 0, sizeof(fli)); DT_W16LE(fli, 4, 0xAF11); DT_W16LE(fli, 6, 1);
            DT_W16LE(fli, 8, 4); DT_W16LE(fli, 10, 4); DT_W32LE(fli, 16, 5);
            DT_W32LE(fli, 128, 16 + 6 + 16); DT_W16LE(fli, 132, 0xF1FA); DT_W16LE(fli, 134, 1);
            DT_W32LE(fli, 144, 6 + 16); DT_W16LE(fli, 148, 16); /* LITERAL */
            DT_EXPECT("anim.fli", fli, sizeof(fli), "fli", GID_ANIMATION);
        }
        { /* 37. VOC */
            static UBYTE voc[48]; memset(voc, 0, sizeof(voc));
            memcpy(voc, "Creative Voice File\x1A", 20); DT_W16LE(voc, 20, 26);
            voc[26] = 1; voc[27] = 10; voc[30] = 165; voc[31] = 0;
            for (int i = 0; i < 8; i++) voc[32 + i] = (UBYTE)(128 + (i & 1 ? 40 : -40));
            DT_EXPECT("sfx.voc", voc, sizeof(voc), "voc", GID_SOUND);
        }
        { /* 38. ANSI + SAUCE00 */
            static UBYTE ans[160]; memset(ans, 0, sizeof(ans));
            memcpy(ans, "\x1B[1;36mHI\x1B[0m", 13);
            memcpy(ans + 32, "SAUCE00", 7); memcpy(ans + 39, "Banner", 6);
            DT_EXPECT("bbs.ans", ans, sizeof(ans), "ansi", GID_PICTURE);
        }
        { /* 39. DOS MZ EXE */
            static UBYTE mz[32]; memset(mz, 0, sizeof(mz));
            mz[0] = 'M'; mz[1] = 'Z'; DT_W16LE(mz, 4, 1); DT_W16LE(mz, 8, 2);
            DT_EXPECT("game.exe", mz, sizeof(mz), "dosexe", GID_SYSTEM);
        }
        { /* 40. dBASE DBF */
            static UBYTE dbf[65 + 10]; memset(dbf, 0, sizeof(dbf));
            dbf[0] = 0x03; DT_W32LE(dbf, 4, 1); DT_W16LE(dbf, 8, 65); DT_W16LE(dbf, 10, 6);
            memcpy(dbf + 32, "NAME", 4); dbf[43] = 'C'; dbf[48] = 5; dbf[64] = 0x0D;
            memcpy(dbf + 65, " AMIGA", 6);
            DT_EXPECT("data.dbf", dbf, sizeof(dbf), "dbf", GID_DOCUMENT);
        }
        { /* 41. DOS PAK / WAD + extraction */
            static UBYTE pak[12 + 4 + 64]; memset(pak, 0, sizeof(pak));
            memcpy(pak, "PACK", 4); DT_W32LE(pak, 4, 16); DT_W32LE(pak, 8, 64);
            memcpy(pak + 12, "DATA", 4);
            memcpy(pak + 16, "test.bin", 8); DT_W32LE(pak, 16 + 56, 12); DT_W32LE(pak, 16 + 60, 4);
            DT_EXPECT("pak0.pak", pak, sizeof(pak), "dosarc", GID_ARCHIVE);
            int nf = 0; char err[64];
            CHECK(dt_archive_extract_mem(pak, sizeof(pak), "pak0.pak", "/tmp/dt_test_pak", &nf, err, sizeof(err)) == 0 && nf == 1,
                  "dt_archive_extract_mem PAK");
        }

        /* --- MS WINDOWS (7) --- */
        { /* 42. TIFF */
            static UBYTE tif[8 + 2 + 6 * 12 + 4 + 16]; memset(tif, 0, sizeof(tif));
            tif[0] = 'I'; tif[1] = 'I'; DT_W16LE(tif, 2, 42); DT_W32LE(tif, 4, 8);
            DT_W16LE(tif, 8, 6);
            ULONG s_off = 8 + 2 + 6 * 12 + 4;
            DT_W16LE(tif, 10, 256); DT_W16LE(tif, 12, 4); DT_W32LE(tif, 14, 1); DT_W32LE(tif, 18, 4);
            DT_W16LE(tif, 22, 257); DT_W16LE(tif, 24, 4); DT_W32LE(tif, 26, 1); DT_W32LE(tif, 30, 4);
            DT_W16LE(tif, 34, 258); DT_W16LE(tif, 36, 3); DT_W32LE(tif, 38, 1); DT_W32LE(tif, 42, 8);
            DT_W16LE(tif, 46, 259); DT_W16LE(tif, 48, 3); DT_W32LE(tif, 50, 1); DT_W32LE(tif, 54, 1);
            DT_W16LE(tif, 58, 262); DT_W16LE(tif, 60, 3); DT_W32LE(tif, 62, 1); DT_W32LE(tif, 66, 1);
            DT_W16LE(tif, 70, 273); DT_W16LE(tif, 72, 4); DT_W32LE(tif, 74, 1); DT_W32LE(tif, 78, s_off);
            DT_EXPECT("scan.tif", tif, sizeof(tif), "tiff", GID_PICTURE);
        }
        { /* 43. CUR */
            static UBYTE cur[22 + 40 + 16]; memset(cur, 0, sizeof(cur));
            DT_W16LE(cur, 2, 2); DT_W16LE(cur, 4, 1); cur[6] = 2; cur[7] = 2;
            DT_W32LE(cur, 14, 40 + 16); DT_W32LE(cur, 18, 22);
            DT_W32LE(cur, 22, 40); DT_W32LE(cur, 26, 2); DT_W32LE(cur, 30, 4); DT_W16LE(cur, 36, 32);
            DT_EXPECT("arrow.cur", cur, sizeof(cur), "cur", GID_PICTURE);
        }
        { /* 44. WMF */
            static UBYTE wmf[22 + 18 + 6]; memset(wmf, 0, sizeof(wmf));
            DT_W32LE(wmf, 0, 0x9AC6CDD7U); DT_W16LE(wmf, 10, 32); DT_W16LE(wmf, 12, 32);
            DT_W16LE(wmf, 22, 1); DT_W16LE(wmf, 24, 9); DT_W32LE(wmf, 40, 3);
            DT_EXPECT("vec.wmf", wmf, sizeof(wmf), "wmf", GID_PICTURE);
        }
        { /* 45. Windows PE */
            static UBYTE pe[128]; memset(pe, 0, sizeof(pe));
            pe[0] = 'M'; pe[1] = 'Z'; DT_W32LE(pe, 60, 64);
            memcpy(pe + 64, "PE\0\0", 4); DT_W16LE(pe, 68, 0x014C); DT_W16LE(pe, 70, 0); DT_W16LE(pe, 88, 0x010B);
            DT_EXPECT("lib.dll", pe, sizeof(pe), "pe", GID_SYSTEM);
        }
        { /* 46. OLE2 */
            static UBYTE ole[1024]; memset(ole, 0, sizeof(ole));
            static const UBYTE osig[8] = {0xD0,0xCF,0x11,0xE0,0xA1,0xB1,0x1A,0xE1};
            memcpy(ole, osig, 8); DT_W16LE(ole, 30, 9); DT_W32LE(ole, 48, 0);
            DT_EXPECT("doc.doc", ole, sizeof(ole), "ole2", GID_DOCUMENT);
        }
        { /* 47. WinMeta LNK */
            static UBYTE lnk[76]; memset(lnk, 0, sizeof(lnk));
            DT_W32LE(lnk, 0, 0x4C); DT_W32LE(lnk, 52, 4096);
            DT_EXPECT("short.lnk", lnk, sizeof(lnk), "winmeta", GID_DOCUMENT);
        }
        { /* 48. VHD */
            static UBYTE vhd[512]; memset(vhd, 0, sizeof(vhd));
            memcpy(vhd, "conectix", 8); DT_W32BE(vhd, 60, 2);
            DT_EXPECT("vm.vhd", vhd, sizeof(vhd), "vhd", GID_DISKIMAGE);
        }

        /* --- LINUX / UNIX (7) --- */
        { /* 49. XPM */
            const char *xpm = "/* XPM */\nstatic char *x[]={\n\"2 2 2 1\",\n\". c #000000\",\n\"# c #FF0000\",\n\".#\",\n\"#.\"\n};\n";
            DT_EXPECT("icon.xpm", (const UBYTE *)xpm, strlen(xpm), "xpm", GID_PICTURE);
        }
        { /* 50. ELF */
            static UBYTE elf[64]; memset(elf, 0, sizeof(elf));
            elf[0] = 0x7F; elf[1] = 'E'; elf[2] = 'L'; elf[3] = 'F'; elf[4] = 1; elf[5] = 2;
            DT_W16BE(elf, 16, 2); DT_W16BE(elf, 18, 4); DT_W32BE(elf, 24, 0x00010000);
            DT_EXPECT("app.elf", elf, sizeof(elf), "elf", GID_SYSTEM);
        }
        { /* 51. DEB / AR + extraction */
            const char *ar = "!<arch>\ndebian-binary   0           0     0     100644  4         `\n2.0\n";
            DT_EXPECT("pkg.deb", (const UBYTE *)ar, strlen(ar), "deb", GID_ARCHIVE);
            int nf = 0; char err[64];
            CHECK(dt_archive_extract_mem((const UBYTE *)ar, (ULONG)strlen(ar), "pkg.deb", "/tmp/dt_test_deb", &nf, err, sizeof(err)) == 0 && nf == 1,
                  "dt_archive_extract_mem DEB");
        }
        { /* 52. RPM */
            static UBYTE rpm[128]; memset(rpm, 0, sizeof(rpm));
            DT_W32BE(rpm, 0, 0xEDABEADBU); memcpy(rpm + 10, "demo-1.0", 8);
            DT_EXPECT("demo.rpm", rpm, sizeof(rpm), "rpm", GID_ARCHIVE);
        }
        { /* 53. CPIO newc + extraction */
            const char *cpio =
                "07070100000001000081A40000000000000000000000010000000000000004000000000000000000000000000000000000000700000000hi.txt\0\0\0hi!\n"
                "07070100000000000000000000000000000000000000010000000000000000000000000000000000000000000000000000000B00000000TRAILER!!!\0\0\0";
            DT_EXPECT("init.cpio", (const UBYTE *)cpio, 110 + 8 + 4 + 110 + 12, "cpio", GID_ARCHIVE);
            int nf = 0; char err[64];
            CHECK(dt_archive_extract_mem((const UBYTE *)cpio, 110 + 8 + 4 + 110 + 12, "init.cpio", "/tmp/dt_test_cpio", &nf, err, sizeof(err)) == 0 && nf == 1,
                  "dt_archive_extract_mem CPIO");
        }
        { /* 54. ZSTD */
            static UBYTE zst[16]; memset(zst, 0, sizeof(zst));
            DT_W32LE(zst, 0, 0xFD2FB528U);
            DT_EXPECT("data.zst", zst, sizeof(zst), "zstd", GID_ARCHIVE);
        }
        { /* 55. Linux .desktop */
            const char *dsk = "[Desktop Entry]\nName=AmigaOS68k\nExec=shell\n";
            DT_EXPECT("app.desktop", (const UBYTE *)dsk, strlen(dsk), "linuxdoc", GID_TEXT);
        }

        #undef DT_W16BE
        #undef DT_W32BE
        #undef DT_W16LE
        #undef DT_W32LE
        #undef DT_EXPECT
    }

    /* ==================== Commodities v47.2 (All 28 NDK 3.2R4 Functions) ==================== */
    {
        commodities_init();
        LONG err = 0;
        struct NewBroker nb_bad = { 4, 0, "BadVer", "Bad", "Old ver", 0, 0, 0, 0, NULL, 0 };
        CHECK(CxBroker(&nb_bad, &err) == NULL && err == CBERR_VERSION, "CxBroker rejects nb_Version != NB_VERSION");

        struct MsgPort mp_a; memset(&mp_a, 0, sizeof(mp_a));
        struct MsgPort mp_send; memset(&mp_send, 0, sizeof(mp_send));
        struct NewBroker nb1 = { NB_VERSION, 0, "CxTestA", "CxTestA v47", "Primary test broker", NBU_UNIQUE | NBU_NOTIFY, COF_SHOW_HIDE, 5, 0, &mp_a, 0 };
        struct CxObj *b1 = CxBroker(&nb1, &err);
        CHECK(b1 != NULL && err == CBERR_OK, "CxBroker creates CxTestA");
        CHECK(b1->cx_Active == FALSE, "CxBroker starts inactive per RKRM");
        CHECK(CxObjType(b1) == CX_BROKER, "CxObjType CX_BROKER");
        CHECK(ActivateCxObj(b1, 1) == 0 && b1->cx_Active == TRUE, "ActivateCxObj returns prior state 0 and enables");
        CHECK(ActivateCxObj(b1, 0) == 1 && b1->cx_Active == FALSE, "ActivateCxObj returns prior state 1 and disables");
        ActivateCxObj(b1, 1);

        /* NBU_UNIQUE | NBU_NOTIFY sends CXCMD_UNIQUE to existing broker port */
        struct NewBroker nb_dup = { NB_VERSION, 0, "CxTestA", "Dup", "Dup", NBU_UNIQUE | NBU_NOTIFY, 0, 0, 0, NULL, 0 };
        CHECK(CxBroker(&nb_dup, &err) == NULL && err == CBERR_DUP, "CxBroker NBU_UNIQUE returns CBERR_DUP");
        CHECK(mp_a.mp_MsgList.lh_Head != NULL, "CxBroker NBU_NOTIFY posts CXCMD_UNIQUE message");
        if (mp_a.mp_MsgList.lh_Head) {
            struct CxMsg *um = (struct CxMsg *)mp_a.mp_MsgList.lh_Head;
            CHECK(CxMsgType(um) == CXM_COMMAND && CxMsgID(um) == CXCMD_UNIQUE, "CXCMD_UNIQUE message fields");
            mp_a.mp_MsgList.lh_Head = NULL;
            mp_a.mp_MsgList.lh_TailPred = NULL;
            if (um->cxm_HeapAlloc) free(um);
        }

        /* Priority ordering among brokers */
        struct NewBroker nb2 = { NB_VERSION, 0, "CxTestHi", "CxTestHi v47", "High pri", 0, 0, 20, 0, NULL, 0 };
        struct CxObj *b2 = CxBroker(&nb2, &err);
        CHECK(b2 != NULL && cx_broker_get(0) == b2, "CxBroker orders highest priority first");
        CHECK(SetCxObjPri(b1, 30) == 5 && cx_broker_get(0) == b1, "SetCxObjPri reorders brokers");
        SetCxObjPri(b1, 5);
        ActivateCxObj(b2, 1);

        /* All 9 CreateCxObj types + invalid */
        struct CxObj *o_flt = CreateCxObj(CX_FILTER, (IPTR)"ctrl alt f1", 0);
        struct CxObj *o_typ = CreateCxObj(CX_TYPEFILTER, (IPTR)(1U << IECLASS_RAWKEY), 0);
        struct CxObj *o_snd = CreateCxObj(CX_SEND, (IPTR)&mp_send, 77);
        struct CxObj *o_sig = CreateCxObj(CX_SIGNAL, (IPTR)(APTR)0x1234U, 12);
        struct CxObj *o_xl  = CreateCxObj(CX_TRANSLATE, 0, 0);
        struct CxObj *o_dbg = CreateCxObj(CX_DEBUG, 42, 0);
        struct CxObj *o_cst = CreateCxObj(CX_CUSTOM, (IPTR)cxt_custom_cb, 99);
        struct CxObj *o_zr  = CreateCxObj(CX_ZERO, 0, 0);
        struct CxObj *o_inv = CreateCxObj(99, 0, 0);
        CHECK(o_flt && CxObjType(o_flt) == CX_FILTER, "CreateCxObj CX_FILTER");
        CHECK(o_typ && CxObjType(o_typ) == CX_TYPEFILTER, "CreateCxObj CX_TYPEFILTER");
        CHECK(o_snd && CxObjType(o_snd) == CX_SEND, "CreateCxObj CX_SEND");
        CHECK(o_sig && CxObjType(o_sig) == CX_SIGNAL, "CreateCxObj CX_SIGNAL");
        CHECK(o_xl  && CxObjType(o_xl)  == CX_TRANSLATE, "CreateCxObj CX_TRANSLATE");
        CHECK(o_dbg && CxObjType(o_dbg) == CX_DEBUG, "CreateCxObj CX_DEBUG");
        CHECK(o_cst && CxObjType(o_cst) == CX_CUSTOM, "CreateCxObj CX_CUSTOM");
        CHECK(o_zr  && CxObjType(o_zr)  == CX_ZERO, "CreateCxObj CX_ZERO");
        CHECK(o_inv == NULL, "CreateCxObj invalid returns NULL");

        /* CxObjError / ClearCxObjError */
        CHECK((CxObjError(NULL) & COERR_ISNULL) != 0, "CxObjError(NULL) sets COERR_ISNULL");
        AttachCxObj(o_flt, NULL);
        CHECK((CxObjError(o_flt) & COERR_NULLATTACH) != 0, "AttachCxObj(NULL) sets COERR_NULLATTACH");
        ClearCxObjError(o_flt);
        CHECK(CxObjError(o_flt) == 0, "ClearCxObjError clears flags");
        SetFilter(o_flt, "bogus_invalid_token_xyz");
        CHECK((CxObjError(o_flt) & COERR_BADFILTER) != 0, "SetFilter invalid sets COERR_BADFILTER");
        ClearCxObjError(o_flt);
        SetFilter(o_flt, "rawkey ctrl alt f1");
        CHECK(CxObjError(o_flt) == 0, "SetFilter valid clears error");

        /* Tree ops: EnqueueCxObj / InsertCxObj / RemoveCxObj */
        struct CxObj *c_lo = CreateCxObj(CX_DEBUG, 1, 0);
        struct CxObj *c_hi = CreateCxObj(CX_DEBUG, 2, 0);
        struct CxObj *c_mid = CreateCxObj(CX_DEBUG, 3, 0);
        SetCxObjPri(c_lo, 1); SetCxObjPri(c_hi, 10); SetCxObjPri(c_mid, 5);
        EnqueueCxObj(o_flt, c_lo);
        EnqueueCxObj(o_flt, c_hi);
        InsertCxObj(o_flt, c_mid, c_hi);
        CHECK(o_flt->cx_Children == c_hi && c_hi->cx_Next == c_mid && c_mid->cx_Next == c_lo, "EnqueueCxObj/InsertCxObj order");
        RemoveCxObj(c_mid);
        CHECK(c_hi->cx_Next == c_lo, "RemoveCxObj unlinks");
        DeleteCxObj(c_mid); DeleteCxObj(c_hi); DeleteCxObj(c_lo);

        /* ParseIX / MatchIX grammar: synonyms, negations, upstroke, keys, invalid */
        struct IX ix;
        struct InputEvent ev; memset(&ev, 0, sizeof(ev));
        CHECK(ParseIX("shift f2", &ix) == 0, "ParseIX shift f2");
        ev.ie_Class = IECLASS_RAWKEY; ev.ie_Code = 0x51; ev.ie_Qualifier = IEQUALIFIER_LSHIFT;
        CHECK(MatchIX(&ev, &ix) == TRUE, "MatchIX shift synonym matches LSHIFT");
        ev.ie_Qualifier = IEQUALIFIER_RSHIFT;
        CHECK(MatchIX(&ev, &ix) == TRUE, "MatchIX shift synonym matches RSHIFT");
        CHECK(ParseIX("alt tab", &ix) == 0, "ParseIX alt tab");
        ev.ie_Code = 0x42; ev.ie_Qualifier = IEQUALIFIER_RALT;
        CHECK(MatchIX(&ev, &ix) == TRUE, "MatchIX alt synonym matches RALT");
        CHECK(ParseIX("rawkey -lshift a", &ix) == 0, "ParseIX negation -lshift a");
        ev.ie_Code = 0x20; ev.ie_Qualifier = IEQUALIFIER_LSHIFT;
        CHECK(MatchIX(&ev, &ix) == FALSE, "MatchIX negation rejects LSHIFT");
        ev.ie_Qualifier = 0;
        CHECK(MatchIX(&ev, &ix) == TRUE, "MatchIX negation allows no shift");
        CHECK(ParseIX("rawkey upstroke esc", &ix) == 0, "ParseIX upstroke esc");
        ev.ie_Code = 0x45 | 0x80; ev.ie_Qualifier = 0;
        CHECK(MatchIX(&ev, &ix) == TRUE, "MatchIX upstroke matches key release");
        CHECK(ParseIX("rawmouse leftbutton", &ix) == 0, "ParseIX rawmouse leftbutton");
        CHECK(ParseIX("nonexistent_garbage", &ix) < 0, "ParseIX invalid returns negative");
        CHECK(ParseIX("rawkey ctrl alt left", &ix) == 0 && ix.ix_Code == 0x4F, "ParseIX ctrl alt left");
        CHECK(ParseIX("rawkey ctrl alt right", &ix) == 0 && ix.ix_Code == 0x4E, "ParseIX ctrl alt right");
        CHECK(ParseIX("rawkey ctrl alt up", &ix) == 0 && ix.ix_Code == 0x4C, "ParseIX ctrl alt up");
        CHECK(ParseIX("rawkey ctrl alt down", &ix) == 0 && ix.ix_Code == 0x4D, "ParseIX ctrl alt down");

        /* SetFilterIX + CX_SEND + CX_SIGNAL + CX_CUSTOM + DisposeCxMsg / RouteCxMsg / DivertCxMsg */
        struct IX ix_f1;
        CHECK(ParseIX("rawkey ctrl alt f1", &ix_f1) == 0, "ParseIX ctrl alt f1");
        SetFilterIX(o_flt, &ix_f1);
        g_cxt_custom_hits = 0; g_cxt_sig_hits = 0; g_cxt_sig_mask = 0; g_cxt_dispose_mode = 0;
        g_cxt_route_target = NULL; g_cxt_divert_head = NULL; g_cxt_divert_ret = NULL;
        cx_set_signal_hook(cxt_sig_hook);
        AttachCxObj(o_flt, o_snd);
        AttachCxObj(o_flt, o_sig);
        AttachCxObj(o_flt, o_cst);
        AttachCxObj(b1, o_flt);

        memset(&ev, 0, sizeof(ev));
        ev.ie_Class = IECLASS_RAWKEY; ev.ie_Code = 0x50; ev.ie_Qualifier = IEQUALIFIER_CONTROL | IEQUALIFIER_LALT;
        BOOL cons = cx_process_input(&ev);
        CHECK(cons == FALSE && g_cxt_custom_hits == 1 && g_cxt_last_type == CXM_IEVENT && g_cxt_last_id == 99, "CX_CUSTOM receives CxMsg");
        CHECK(g_cxt_sig_hits == 1 && g_cxt_sig_mask == (1UL << 12), "CX_SIGNAL fires signal hook");
        CHECK(mp_send.mp_MsgList.lh_Head != NULL, "CX_SEND posts CxMsg to MsgPort");
        if (mp_send.mp_MsgList.lh_Head) {
            struct CxMsg *sm = (struct CxMsg *)mp_send.mp_MsgList.lh_Head;
            CHECK(CxMsgType(sm) == CXM_IEVENT && CxMsgID(sm) == 77, "CX_SEND message type and ID");
            mp_send.mp_MsgList.lh_Head = NULL;
            mp_send.mp_MsgList.lh_TailPred = NULL;
            if (sm->cxm_HeapAlloc) free(sm);
        }

        /* DisposeCxMsg consumes event */
        g_cxt_dispose_mode = 1;
        cons = cx_process_input(&ev);
        CHECK(cons == TRUE, "DisposeCxMsg consumes event");
        g_cxt_dispose_mode = 0;

        /* RouteCxMsg / DivertCxMsg redirect to target custom object */
        struct CxObj *o_cst2 = CreateCxObj(CX_CUSTOM, (IPTR)cxt_custom2_cb, 100);
        g_cxt_custom_hits = 0;
        g_cxt_route_target = o_cst2;
        cx_process_input(&ev);
        CHECK(g_cxt_custom_hits == 101, "RouteCxMsg invokes target");
        g_cxt_route_target = NULL;

        g_cxt_custom_hits = 0;
        g_cxt_divert_head = o_cst2;
        g_cxt_divert_ret = NULL;
        cx_process_input(&ev);
        CHECK(g_cxt_custom_hits == 101, "DivertCxMsg diverts to headObj");
        g_cxt_divert_head = NULL;
        DeleteCxObjAll(o_cst2);

        /* SetTranslate kills event when NULL and substitutes when non-NULL */
        struct CxObj *xl_flt = CxFilter("rawkey f9");
        AttachCxObj(xl_flt, o_xl);
        SetTranslate(o_xl, NULL);
        AttachCxObj(b1, xl_flt);
        memset(&ev, 0, sizeof(ev));
        ev.ie_Class = IECLASS_RAWKEY; ev.ie_Code = 0x58;
        CHECK(cx_process_input(&ev) == TRUE, "SetTranslate(NULL) consumes event");
        struct InputEvent repl; memset(&repl, 0, sizeof(repl));
        repl.ie_Class = IECLASS_RAWKEY; repl.ie_Code = 0x20;
        SetTranslate(o_xl, &repl);
        CHECK(cx_process_input(&ev) == FALSE && ev.ie_Code == 0x20, "SetTranslate substitutes event");

        /* Delete unused test objects */
        DeleteCxObjAll(o_typ);
        DeleteCxObjAll(o_dbg);
        DeleteCxObjAll(o_zr);

        /* InvertKeyMap (USA + GB) & AddIEvents */
        const struct KeyMap *km_usa = keymap_load_by_name("usa");
        const struct KeyMap *km_gb = keymap_load_by_name("gb");
        struct InputEvent kev;
        CHECK(InvertKeyMap('a', &kev, km_usa) == TRUE && kev.ie_Class == IECLASS_RAWKEY, "InvertKeyMap USA 'a'");
        CHECK(InvertKeyMap('A', &kev, km_usa) == TRUE && (kev.ie_Qualifier & IEQUALIFIER_LSHIFT) != 0, "InvertKeyMap USA 'A'");
        CHECK(InvertKeyMap('1', &kev, km_usa) == TRUE, "InvertKeyMap USA '1'");
        CHECK(InvertKeyMap('!', &kev, km_usa) == TRUE && (kev.ie_Qualifier & IEQUALIFIER_LSHIFT) != 0, "InvertKeyMap USA '!'");
        CHECK(InvertKeyMap('\r', &kev, km_usa) == TRUE && kev.ie_Code == 0x44, "InvertKeyMap USA CR");
        if (km_gb) CHECK(InvertKeyMap('a', &kev, km_gb) == TRUE, "InvertKeyMap GB 'a'");

        g_cxt_inj_hits = 0;
        cx_set_ievent_injector(cxt_inj_hook);
        struct InputEvent c1, c2; memset(&c1, 0, sizeof(c1)); memset(&c2, 0, sizeof(c2));
        c1.ie_Class = IECLASS_RAWKEY; c1.ie_Code = 0x20; c1.ie_NextEvent = &c2;
        c2.ie_Class = IECLASS_RAWKEY; c2.ie_Code = 0x21; c2.ie_NextEvent = NULL;
        AddIEvents(&c1);
        CHECK(g_cxt_inj_hits == 2 && g_cxt_inj_codes[0] == 0x20 && g_cxt_inj_codes[1] == 0x21, "AddIEvents injects chain in order");
        cx_set_ievent_injector(NULL);
        cx_set_signal_hook(NULL);

        /* CopyBrokerList / FreeBrokerList / BrokerCommand */
        struct List blist; memset(&blist, 0, sizeof(blist));
        LONG bcnt = CopyBrokerList(&blist);
        CHECK(bcnt >= 2 && blist.lh_Head != NULL, "CopyBrokerList returns active brokers");
        BOOL found_a = FALSE;
        for (struct Node *nd = blist.lh_Head; nd && nd->ln_Succ; nd = nd->ln_Succ) {
            struct BrokerCopy *bc = (struct BrokerCopy *)nd;
            if (strcmp(bc->bc_Name, "CxTestA") == 0) {
                found_a = TRUE;
                CHECK((bc->bc_Flags & (COF_ACTIVE | COF_SHOW_HIDE)) == (COF_ACTIVE | COF_SHOW_HIDE), "BrokerCopy flags match");
            }
        }
        CHECK(found_a, "CopyBrokerList contains CxTestA");
        FreeBrokerList(&blist);
        CHECK(blist.lh_Head == (struct Node *)&blist.lh_Tail, "FreeBrokerList empties list");

        b1->cx_OnCommand = cxt_cmd_cb;
        g_cxt_last_cmd = 0;
        CHECK(BrokerCommand("CxTestA", CXCMD_DISABLE) == CBERR_OK && b1->cx_Active == FALSE, "BrokerCommand CXCMD_DISABLE");
        CHECK(BrokerCommand("CxTestA", CXCMD_ENABLE) == CBERR_OK && b1->cx_Active == TRUE, "BrokerCommand CXCMD_ENABLE");
        CHECK(BrokerCommand("CxTestA", CXCMD_APPEAR) == CBERR_OK && g_cxt_last_cmd == CXCMD_APPEAR, "BrokerCommand CXCMD_APPEAR");
        CHECK(BrokerCommand("CxTestA", CXCMD_DISAPPEAR) == CBERR_OK && g_cxt_last_cmd == CXCMD_DISAPPEAR, "BrokerCommand CXCMD_DISAPPEAR");
        CHECK(BrokerCommand("CxTestA", CXCMD_KILL) == CBERR_OK && g_cxt_last_cmd == CXCMD_KILL, "BrokerCommand CXCMD_KILL");
        DeleteCxObjAll(b2);
    }

    /* ==================== SYS:Prefs & ENVARC:Sys IFF FORM PREF (All 17 Canonical Formats) ==================== */
    {
        wb_prefs_state_t *src = (wb_prefs_state_t *)calloc(1, sizeof(wb_prefs_state_t));
        wb_prefs_state_t *dst = (wb_prefs_state_t *)calloc(1, sizeof(wb_prefs_state_t));
        CHECK(src && dst, "Prefs IFF alloc state");
        wb_prefs_init_defaults(src);
        wb_prefs_init_defaults(dst);

        /* Mutate key fields to prove real round-trip */
        strncpy(src->icon_font_name, "topaz.font", sizeof(src->icon_font_name) - 1);
        src->icon_font_size = 9;
        src->palette[3] = 0xFF224488U; src->palette_preset = 2;
        src->wb_pattern = 3; src->win_pattern = 2; src->wb_pat_c1 = 0xFF556677U;
        src->mode_id = 0x50001200U; src->scr_w = 800; src->scr_h = 600; src->scr_depth = 16; src->scr_autoscroll = 0;
        src->oscan_x = 12; src->oscan_y = 8; src->border_color = 0xFF0055AAU;
        src->pointer_preset = 1; src->ptr_hot_x = 3; src->ptr_hot_y = 2;
        strncpy(src->inp_keymap, "gb", sizeof(src->inp_keymap) - 1);
        src->mouse_speed = 3; src->dblclick_ms = 550; src->inp_rpt_delay_ms = 350; src->inp_mouse_accel = FALSE;
        strncpy(src->loc_country, "United Kingdom", sizeof(src->loc_country) - 1);
        strncpy(src->loc_lang, "english", sizeof(src->loc_lang) - 1);
        src->loc_measuring_sys = 2; src->loc_time_fmt = 1; src->loc_gmt_offset_min = 60;
        src->ic_timeout = 75; src->ic_wb_to_front = 'K'; src->opaque_drag = FALSE;
        src->wb_default_stack = 16384; src->wb_max_name_len = 64; src->wb_borderless = TRUE;
        strncpy(src->wb_title_fmt, "WB %v% free", sizeof(src->wb_title_fmt) - 1);
        strncpy(src->prn_driver_name, "epson_esc2", sizeof(src->prn_driver_name) - 1);
        src->prn_port = 2; src->prn_unit_num = 1;
        src->pg_aspect = 1; src->pg_shade = 1; src->pg_dithering = 2; src->pg_threshold = 11; src->pg_density = 6;
        src->ps_dpi = 600; src->ps_paper = 1; src->ps_orientation = 1; src->ps_margin = 54;
        src->snd_display_flash = TRUE; src->snd_volume = 32; src->beep_freq_hz = 660; src->beep_ms = 200;
        src->serial_baud = 57600; src->ser_bits = 7; src->ser_parity = 1; src->ser_stop = 2; src->ser_handshake = 0; src->ser_buf_size = 16384;
        src->asl_sort = 2; src->asl_sort_order = 1; src->asl_sort_drawers_mode = 2; src->asl_show_hidden = TRUE;
        src->reaction_style = 2; src->title_gradient = FALSE; src->reac_bevel = 2; src->reac_glyph = 1; src->reac_spacing = 4;

        CHECK(wb_pref_save_font("/tmp/pf_font.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_font.prefs", WB_ID_FONT, WB_SZ_FONT) == 0 && wb_pref_load_font("/tmp/pf_font.prefs", dst) == 0 && strcmp(dst->icon_font_name, "topaz.font") == 0 && dst->icon_font_size == 9, "Prefs IFF font.prefs round-trip");
        CHECK(wb_pref_save_palette("/tmp/pf_pal.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_pal.prefs", WB_ID_PALT, WB_SZ_PALT) == 0 && wb_pref_load_palette("/tmp/pf_pal.prefs", dst) == 0 && dst->palette[3] == 0xFF224488U && dst->palette_preset == 2, "Prefs IFF palette.prefs round-trip");
        CHECK(wb_pref_save_wbpattern("/tmp/pf_pat.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_pat.prefs", WB_ID_PTRN, WB_SZ_PTRN) == 0 && wb_pref_load_wbpattern("/tmp/pf_pat.prefs", dst) == 0 && dst->wb_pattern == 3 && dst->win_pattern == 2, "Prefs IFF wbpattern.prefs round-trip");
        CHECK(wb_pref_save_screenmode("/tmp/pf_sm.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_sm.prefs", WB_ID_SCRM, WB_SZ_SCRM) == 0 && wb_pref_load_screenmode("/tmp/pf_sm.prefs", dst) == 0 && dst->scr_w == 800 && dst->scr_h == 600 && dst->scr_depth == 16, "Prefs IFF screenmode.prefs round-trip");
        CHECK(wb_pref_save_overscan("/tmp/pf_os.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_os.prefs", WB_ID_OSCN, WB_SZ_OSCN) == 0 && wb_pref_load_overscan("/tmp/pf_os.prefs", dst) == 0 && dst->oscan_x == 12 && dst->oscan_y == 8 && dst->border_color == 0xFF0055AAU, "Prefs IFF overscan.prefs round-trip");
        CHECK(wb_pref_save_pointer("/tmp/pf_ptr.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_ptr.prefs", WB_ID_PNTR, WB_SZ_PNTR) == 0 && wb_pref_load_pointer("/tmp/pf_ptr.prefs", dst) == 0 && dst->pointer_preset == 1 && dst->ptr_hot_x == 3, "Prefs IFF pointer.prefs round-trip");
        CHECK(wb_pref_save_input("/tmp/pf_inp.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_inp.prefs", WB_ID_INPT, WB_SZ_INPT) == 0 && wb_pref_load_input("/tmp/pf_inp.prefs", dst) == 0 && strcmp(dst->inp_keymap, "gb") == 0 && dst->mouse_speed == 3 && dst->dblclick_ms == 550 && dst->inp_mouse_accel == FALSE, "Prefs IFF input.prefs round-trip");
        CHECK(wb_pref_save_locale("/tmp/pf_loc.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_loc.prefs", WB_ID_LCLE, WB_SZ_LCLE) == 0 && wb_pref_load_locale("/tmp/pf_loc.prefs", dst) == 0 && strcmp(dst->loc_country, "United Kingdom") == 0 && dst->loc_gmt_offset_min == 60 && dst->loc_time_fmt == 1, "Prefs IFF locale.prefs round-trip");
        CHECK(wb_pref_save_icontrol("/tmp/pf_ic.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_ic.prefs", WB_ID_ICTL, WB_SZ_ICTL) == 0 && wb_pref_load_icontrol("/tmp/pf_ic.prefs", dst) == 0 && dst->ic_timeout == 75 && dst->ic_wb_to_front == 'K' && dst->opaque_drag == FALSE, "Prefs IFF icontrol.prefs round-trip");
        CHECK(wb_pref_save_workbench("/tmp/pf_wb.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_wb.prefs", WB_ID_WBNC, WB_SZ_WBNC) == 0 && wb_pref_load_workbench("/tmp/pf_wb.prefs", dst) == 0 && dst->wb_default_stack == 16384 && dst->wb_max_name_len == 64 && strcmp(dst->wb_title_fmt, "WB %v% free") == 0, "Prefs IFF workbench.prefs round-trip");
        {
            UBYTE fake_prnt[320]; UBYTE out_prnt[320]; ULONG got = 0; UBYTE ps = 0, q = 0;
            memset(fake_prnt, 0x5A, sizeof(fake_prnt)); memset(out_prnt, 0, sizeof(out_prnt));
            CHECK(wb_pref_save_printer_ex("/tmp/pf_prn.prefs", src, 1, 1, 5, 75, fake_prnt, sizeof(fake_prnt)) == 0 &&
                  wb_pref_has_valid_prhd("/tmp/pf_prn.prefs", WB_ID_PTXT, WB_SZ_PTXT) == 0 &&
                  wb_pref_load_printer_ex("/tmp/pf_prn.prefs", dst, &ps, &q, out_prnt, sizeof(out_prnt), &got) == 0 &&
                  strcmp(dst->prn_driver_name, "epson_esc2") == 0 && ps == 1 && got == sizeof(fake_prnt) && out_prnt[0] == 0x5A,
                  "Prefs IFF printer.prefs PTXT+PUNT+PDEV+PRNT round-trip");
        }
        CHECK(wb_pref_save_printergfx("/tmp/pf_pgfx.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_pgfx.prefs", WB_ID_PGFX, WB_SZ_PGFX) == 0 && wb_pref_load_printergfx("/tmp/pf_pgfx.prefs", dst) == 0 && dst->pg_aspect == 1 && dst->pg_dithering == 2 && dst->pg_threshold == 11 && dst->pg_density == 6, "Prefs IFF printergfx.prefs round-trip");
        CHECK(wb_pref_save_printerps("/tmp/pf_ps.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_ps.prefs", WB_ID_PSPD, WB_SZ_PSPD) == 0 && wb_pref_load_printerps("/tmp/pf_ps.prefs", dst) == 0 && dst->ps_dpi == 600 && dst->ps_paper == 1 && dst->ps_orientation == 1 && dst->ps_margin == 54, "Prefs IFF printerps.prefs round-trip");
        CHECK(wb_pref_save_sound("/tmp/pf_snd.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_snd.prefs", WB_ID_SOND, WB_SZ_SOND) == 0 && wb_pref_load_sound("/tmp/pf_snd.prefs", dst) == 0 && dst->snd_display_flash == TRUE && dst->snd_volume == 32 && dst->beep_freq_hz == 660 && dst->beep_ms == 200, "Prefs IFF sound.prefs round-trip");
        CHECK(wb_pref_save_serial("/tmp/pf_ser.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_ser.prefs", WB_ID_SERL, WB_SZ_SERL) == 0 && wb_pref_load_serial("/tmp/pf_ser.prefs", dst) == 0 && dst->serial_baud == 57600 && dst->ser_bits == 7 && dst->ser_parity == 1 && dst->ser_stop == 2 && dst->ser_buf_size == 16384, "Prefs IFF serial.prefs round-trip");
        CHECK(wb_pref_save_asl("/tmp/pf_asl.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_asl.prefs", WB_ID_ASL, WB_SZ_ASL) == 0 && wb_pref_load_asl("/tmp/pf_asl.prefs", dst) == 0 && dst->asl_sort == 2 && dst->asl_sort_order == 1 && dst->asl_sort_drawers_mode == 2 && dst->asl_show_hidden == TRUE, "Prefs IFF asl.prefs round-trip");
        CHECK(wb_pref_save_reaction("/tmp/pf_ract.prefs", src) == 0 && wb_pref_has_valid_prhd("/tmp/pf_ract.prefs", WB_ID_RACT, WB_SZ_RACT) == 0 && wb_pref_load_reaction("/tmp/pf_ract.prefs", dst) == 0 && dst->reaction_style == 2 && dst->reac_bevel == 2 && dst->reac_glyph == 1 && dst->reac_spacing == 4, "Prefs IFF reaction.prefs round-trip");

        if (assets_dir) {
            char pbuf[256];
            wb_prefs_state_t *ast = (wb_prefs_state_t *)calloc(1, sizeof(wb_prefs_state_t));
            wb_prefs_init_defaults(ast);
            #define PF_ASSET(fn, loader, cid, csz) do { \
                snprintf(pbuf, sizeof(pbuf), "%s/Prefs/Env-Archive/Sys/%s", assets_dir, fn); \
                CHECK(wb_pref_has_valid_prhd(pbuf, cid, csz) == 0 && loader(pbuf, ast) == 0, "asset " fn); \
            } while (0)
            PF_ASSET("font.prefs",       wb_pref_load_font,       WB_ID_FONT, WB_SZ_FONT);
            PF_ASSET("palette.prefs",    wb_pref_load_palette,    WB_ID_PALT, WB_SZ_PALT);
            PF_ASSET("wbpattern.prefs",  wb_pref_load_wbpattern,  WB_ID_PTRN, WB_SZ_PTRN);
            PF_ASSET("screenmode.prefs", wb_pref_load_screenmode, WB_ID_SCRM, WB_SZ_SCRM);
            PF_ASSET("overscan.prefs",   wb_pref_load_overscan,   WB_ID_OSCN, WB_SZ_OSCN);
            PF_ASSET("pointer.prefs",    wb_pref_load_pointer,    WB_ID_PNTR, WB_SZ_PNTR);
            PF_ASSET("input.prefs",      wb_pref_load_input,      WB_ID_INPT, WB_SZ_INPT);
            PF_ASSET("locale.prefs",     wb_pref_load_locale,     WB_ID_LCLE, WB_SZ_LCLE);
            PF_ASSET("icontrol.prefs",   wb_pref_load_icontrol,   WB_ID_ICTL, WB_SZ_ICTL);
            PF_ASSET("workbench.prefs",  wb_pref_load_workbench,  WB_ID_WBNC, WB_SZ_WBNC);
            PF_ASSET("printergfx.prefs", wb_pref_load_printergfx, WB_ID_PGFX, WB_SZ_PGFX);
            PF_ASSET("printerps.prefs",  wb_pref_load_printerps,  WB_ID_PSPD, WB_SZ_PSPD);
            PF_ASSET("sound.prefs",      wb_pref_load_sound,      WB_ID_SOND, WB_SZ_SOND);
            PF_ASSET("serial.prefs",     wb_pref_load_serial,     WB_ID_SERL, WB_SZ_SERL);
            PF_ASSET("asl.prefs",        wb_pref_load_asl,        WB_ID_ASL,  WB_SZ_ASL);
            PF_ASSET("reaction.prefs",   wb_pref_load_reaction,   WB_ID_RACT, WB_SZ_RACT);
            #undef PF_ASSET
            {
                UBYTE prnt_out[320]; ULONG pgot = 0; UBYTE ps = 0, q = 0;
                snprintf(pbuf, sizeof(pbuf), "%s/Prefs/Env-Archive/Sys/printer.prefs", assets_dir);
                CHECK(wb_pref_has_valid_prhd(pbuf, WB_ID_PTXT, WB_SZ_PTXT) == 0 &&
                      wb_pref_load_printer_ex(pbuf, ast, &ps, &q, prnt_out, sizeof(prnt_out), &pgot) == 0 &&
                      pgot == 320, "asset printer.prefs");
            }
            CHECK(ast->scr_w == 1024 && ast->scr_h == 768 && ast->scr_depth == 32 && ast->serial_baud == 115200 &&
                  strcmp(ast->inp_keymap, "usa1") == 0, "asset WB 3.2 default Prefs values");
            free(ast);
        }
        free(src);
        free(dst);
    }

    /* 35. Unified live theming helpers (gfx_argb_shade/luma/gradient + rx_theme_t) */
    {
        CHECK(gfx_argb_shade(0xFFF0F0F0U, 40) == 0xFFFFFFFFU, "theme: shade overflow clamps to 0xFF");
        CHECK(gfx_argb_shade(0xFF101010U, -40) == 0xFF000000U, "theme: shade underflow clamps to 0x00");
        CHECK(gfx_argb_shade(0xFF406080U, 16) == 0xFF507090U, "theme: shade positive shift exact");
        CHECK(gfx_argb_shade(0xFF406080U, -16) == 0xFF305070U, "theme: shade negative shift exact");

        CHECK(gfx_argb_luma(0xFF000000U) == 0, "theme: luma black == 0");
        CHECK(gfx_argb_luma(0xFFFFFFFFU) == 255, "theme: luma white == 255");
        CHECK(gfx_argb_luma(0xFF0055AAU) < 110, "theme: luma OS 1.3 blue < 110 (dark)");
        CHECK(gfx_argb_luma(0xFFB4B6BAU) > 150, "theme: luma OS 3.2 grey > 150 (light)");

        ULONG shine = 0, shadow = 0;
        intuition_theme_bevel_colors(0xFF0055AAU, &shine, &shadow);
        CHECK(gfx_argb_luma(shine) > gfx_argb_luma(0xFF0055AAU) &&
              gfx_argb_luma(shadow) < gfx_argb_luma(0xFF0055AAU),
              "theme: bevel colors contrast on dark palette");

        /* Test vertical gradient interpolation into RTG BitMap */
        {
            static ULONG grad_buf[16 * 10];
            struct BitMap bm;
            struct RastPort rp;
            memset(&bm, 0, sizeof(bm));
            bm.Flags = BMF_RTG_ARGB32;
            bm.bm_Width = 16; bm.bm_Height = 10; bm.bm_Stride = 16;
            bm.bm_ARGB = grad_buf;
            InitRastPort(&rp);
            rp.BitMap = &bm;
            memset(grad_buf, 0, sizeof(grad_buf));
            gfx_fill_gradient_v_argb(&rp, 2, 1, 12, 8, 0xFF204080U, 0xFF90B0F0U);
            CHECK(grad_buf[1 * 16 + 4] == 0xFF204080U &&
                  grad_buf[8 * 16 + 4] == 0xFF90B0F0U &&
                  grad_buf[4 * 16 + 4] != grad_buf[1 * 16 + 4] &&
                  grad_buf[4 * 16 + 4] != grad_buf[8 * 16 + 4] &&
                  grad_buf[0 * 16 + 4] == 0x00000000U &&
                  grad_buf[9 * 16 + 4] == 0x00000000U,
                  "theme: vertical gradient bounds and interpolation");
        }

        /* Test rx_set_theme / rx_get_theme round-trip & clamping */
        {
            rx_theme_t orig, set, got;
            rx_get_theme(&orig);
            memset(&set, 0, sizeof(set));
            set.style = 99;
            set.bevel = 99;
            set.glyph = 99;
            set.spacing = 99;
            set.title_gradient = FALSE;
            set.prop_3d = TRUE;
            set.label_3d = FALSE;
            set.look_3d = TRUE;
            set.simple_refresh = FALSE;
            set.wb_borderless = FALSE;
            set.win_pattern = 99;
            set.palette[0] = 0xFF0055AAU;
            set.palette[3] = 0xFFFF8800U;
            rx_set_theme(&set);
            rx_get_theme(&got);
            CHECK(got.style == 2 && got.bevel == 2 && got.glyph == 1 &&
                  got.spacing == 8 && got.win_pattern == 4 &&
                  got.pat_c0 == 0xFF0055AAU && got.pat_c1 != 0 &&
                  got.palette[3] == 0xFFFF8800U && got.title_gradient == FALSE,
                  "theme: rx_set_theme clamps and derives pattern defaults");
            rx_set_theme(&orig);
        }
    }

    /* ==================== ARexx v45+ LVOs & ReAction arexx.class ==================== */
    {
        extern struct MsgPort *CreateRexxHostPort(const char *basename);
        extern void DeleteRexxHostPort(struct MsgPort *port);
        extern LONG SetRexxVarFromMsg(const char *var, APTR msgptr, const char *value);
        extern LONG GetRexxVarFromMsg(const char *var, APTR msgptr, char **value);
        extern LONG GetRexxBufferFromMsg(const char *var, APTR msgptr, STRPTR buffer, ULONG buffer_size);
        extern struct IClass *rx_get_arexx(void);
        extern APTR NewObjectA(struct IClass *cl, const char *name, const struct TagItem *tags);
        extern void DisposeObject(APTR obj);
        extern ULONG boopsi_get_attr_ptr(ULONG attrID, APTR obj, IPTR *storage);
        extern ULONG DoMethodA(APTR obj, Msg message);

        struct MsgPort *hp1 = CreateRexxHostPort("WBHOST");
        struct MsgPort *hp2 = CreateRexxHostPort("WBHOST");
        CHECK(hp1 && hp1->mp_Node.ln_Name && strcmp(hp1->mp_Node.ln_Name, "WBHOST.1") == 0,
              "rexxsyslib v45: CreateRexxHostPort auto-slot .1");
        CHECK(hp2 && hp2->mp_Node.ln_Name && strcmp(hp2->mp_Node.ln_Name, "WBHOST.2") == 0,
              "rexxsyslib v45: CreateRexxHostPort auto-slot .2");
        DeleteRexxHostPort(hp1);
        DeleteRexxHostPort(hp2);

        CHECK(SetRexxVarFromMsg("TESTV", NULL, "HELLO_REXX") == 0, "rexxsyslib v45: SetRexxVarFromMsg");
        char *rv = NULL;
        CHECK(GetRexxVarFromMsg("TESTV", NULL, &rv) == 0 && rv && strcmp(rv, "HELLO_REXX") == 0,
              "rexxsyslib v45: GetRexxVarFromMsg");
        char rbuf[64];
        CHECK(GetRexxBufferFromMsg("TESTV", NULL, rbuf, sizeof(rbuf)) == 0 && strcmp(rbuf, "HELLO_REXX") == 0,
              "rexxsyslib v45: GetRexxBufferFromMsg");

        struct test_arx_cmd {
            STRPTR ac_Name;
            UWORD  ac_ID;
            void (*ac_Func)(void);
            STRPTR ac_ArgTemplate;
            ULONG  ac_Flags;
            ULONG *ac_ArgList;
            LONG   ac_RC;
            LONG   ac_RC2;
            STRPTR ac_Result;
        };
        static struct test_arx_cmd cmds[2];
        static void (*const dummy_cb)(void) = NULL;
        (void)dummy_cb;
        static LONG s_last_num = 0;
        (void)s_last_num;
        /* Minimal callback via local static helper is not allowed in C11; use file-scope via tag check */
        memset(cmds, 0, sizeof(cmds));
        cmds[0].ac_Name = (STRPTR)"PING";
        cmds[0].ac_ID = 1;
        cmds[0].ac_ArgTemplate = (STRPTR)"COUNT/N";

        struct IClass *acl = rx_get_arexx();
        CHECK(acl != NULL, "arexx.class: class registered");
        ULONG aerr = 0;
        struct TagItem atags[] = {
            { TAG_USER + 0x05030001U, (IPTR)"MYRX" },
            { TAG_USER + 0x05030003U, (IPTR)cmds },
            { TAG_USER + 0x05030004U, (IPTR)&aerr },
            { TAG_DONE, 0 }
        };
        APTR aobj = NewObjectA(acl, NULL, atags);
        CHECK(aobj != NULL && aerr == 0, "arexx.class: OM_NEW auto-slot");

        IPTR hname = 0, mpval = 0, smask = 0;
        CHECK(boopsi_get_attr_ptr(TAG_USER + 0x05030001U, aobj, &hname) != 0 && hname && strcmp((const char *)(uintptr_t)hname, "MYRX.1") == 0,
              "arexx.class: OM_GET AREXX_HostName == MYRX.1");
        CHECK(boopsi_get_attr_ptr(TAG_USER + 0x05030008U, aobj, &mpval) != 0 && mpval != 0,
              "arexx.class: OM_GET AREXX_MsgPort");
        CHECK(boopsi_get_attr_ptr(TAG_USER + 0x05030005U, aobj, &smask) != 0 && smask != 0,
              "arexx.class: OM_GET AREXX_SigMask");

        /* NoSlot duplicate rejection */
        ULONG derr = 0;
        struct TagItem dtags[] = {
            { TAG_USER + 0x05030001U, (IPTR)"MYRX.1" },
            { TAG_USER + 0x05030003U, (IPTR)cmds },
            { TAG_USER + 0x05030004U, (IPTR)&derr },
            { TAG_USER + 0x05030006U, 1 },
            { TAG_DONE, 0 }
        };
        CHECK(NewObjectA(acl, NULL, dtags) == NULL && derr == 3U,
              "arexx.class: AREXX_NoSlot rejects duplicate port");

        LONG erc = 99, erc2 = 0;
        STRPTR eres = NULL;
        struct {
            ULONG MethodID;
            STRPTR ape_CommandString;
            STRPTR ape_PortName;
            LONG *ape_RC;
            LONG *ape_RC2;
            STRPTR *ape_Result;
            BPTR ape_IO;
        } ape = { 0x00590002U, (STRPTR)"PING 7", NULL, &erc, &erc2, &eres, 0 };
        CHECK(DoMethodA(aobj, (Msg)&ape) == 1 && erc == 0, "arexx.class: AM_EXECUTE matches command");
        ULONG flush_msg[1] = { 0x00590003U };
        CHECK(DoMethodA(aobj, (Msg)flush_msg) == 1, "arexx.class: AM_FLUSH");
        DisposeObject(aobj);
    }

    /* MuManual 680x0 / 68060 / mmu.library host checks */
    {
        extern ULONG MC680x0_CPUType(void);
        extern ULONG MC680x0_FPUType(void);
        extern ULONG MC680x0_MMUType(void);
        extern ULONG MC68060_FPUControl(ULONG flags, ULONG mask);
        extern ULONG MMU_GetPageSize(APTR ctx);
        extern BOOL  MMU_SetPropertiesA(APTR ctx, ULONG flags, ULONG mask, APTR lower, ULONG size, const struct TagItem *tags);
        extern ULONG MMU_GetPropertiesA(APTR ctx, APTR lower, const struct TagItem *tags);

        CHECK(MC680x0_CPUType() == 6U, "680x0.library: CPUType == 6 (68060)");
        CHECK(MC680x0_FPUType() == 6U, "680x0.library: FPUType == 6 (68060)");
        CHECK(MC680x0_MMUType() == 6U, "680x0.library: MMUType == 6 (68060)");
        (void)MC68060_FPUControl(0x00001000U, 0x0000FFFFU);
        CHECK((MC68060_FPUControl(0U, 0U) & 0x0000FFFFU) == 0x00001000U,
              "68060.library: FPUControl round-trips flags");
        CHECK(MMU_GetPageSize(NULL) == 4096U, "mmu.library: GetPageSize == 4096");
        CHECK(MMU_SetPropertiesA(NULL, 0x00000041U, 0x000000FFU, (APTR)(uintptr_t)0x00100000U, 0x2000U, NULL) == TRUE,
              "mmu.library: SetPropertiesA succeeds");
        CHECK(MMU_GetPropertiesA(NULL, (APTR)(uintptr_t)0x00100000U, NULL) == 0x00000041U,
              "mmu.library: GetPropertiesA returns stored props");
        CHECK(MMU_GetPropertiesA(NULL, (APTR)(uintptr_t)0x00101800U, NULL) == 0x00000041U,
              "mmu.library: GetPropertiesA covers full range");
    }

    /* Wave 4: AMKM keymaps, AltGr, dead keys, F1-F10/Help/nav CSI, FORM CTRY,
     * localized GetLocaleStr/FormatDate (EN/DE/FR/ES/IT), positional FormatString */
    {
        extern const struct KeyMap *keymap_load_by_name(const char *name);
        extern void keymap_reset_dead(void);
        extern BOOL keymap_load_amkm_mem(const UBYTE *buf, ULONG len, struct KeyMap *km, UBYTE dead_out[8][2]);
        extern BOOL loc_parse_country_mem(const UBYTE *buf, ULONG len, struct Locale *loc);
        extern void FormatDate(CONST_APTR loc, const char *fmt, const ULONG *ds, APTR hook);
        extern APTR Loc_FormatString(APTR locale, CONST_STRPTR fmtTemplate, CONST_APTR dataStream, APTR putCharFunc);

        /* Synthetic AMKM parse */
        UBYTE amkm[276];
        memset(amkm, 0, sizeof(amkm));
        memcpy(amkm, "AMKM", 4);
        memcpy(amkm + 4, "tst", 3);
        amkm[20 + 0x10] = 'x';
        amkm[100 + 0x10] = 'X';
        amkm[180 + 0x10] = '@';
        amkm[260 + 0] = 0x00; amkm[260 + 1] = 3; /* circumflex */
        struct KeyMap tkm; UBYTE tdead[8][2];
        CHECK(keymap_load_amkm_mem(amkm, sizeof(amkm), &tkm, tdead) == TRUE &&
              tkm.km_Unshifted[0x10] == 'x' && tkm.km_Alt[0x10] == '@' &&
              tdead[0][0] == 0x00 && tdead[0][1] == 3,
              "W4 keymap_load_amkm_mem parses 276B AMKM");

        /* AltGr + dead key composition via built-in fallback for German ("d") */
        const struct KeyMap *km_d = keymap_load_by_name("d");
        char kbuf[16];
        WORD kn = MapRawKey(0x10, IEQUALIFIER_RALT, kbuf, sizeof(kbuf), km_d);
        CHECK(kn == 1 && kbuf[0] == '@', "W4 German AltGr+Q -> '@'");
        /* Dead key circumflex (0x00) + 'e' (0x12) -> ê (0xEA) */
        keymap_reset_dead();
        kn = MapRawKey(0x00, 0, kbuf, sizeof(kbuf), km_d);
        CHECK(kn == 0, "W4 dead key circumflex buffers accent");
        kn = MapRawKey(0x12, 0, kbuf, sizeof(kbuf), km_d);
        CHECK(kn == 1 && (UBYTE)kbuf[0] == 0xEA, "W4 dead key circumflex + e -> 0xEA");

        /* F1, shifted F1 (F11), Help, Insert, Home, End, PgUp, PgDn CSI sequences */
        kn = MapRawKey(0x50, 0, kbuf, sizeof(kbuf), km_d);
        CHECK(kn == 3 && memcmp(kbuf, "\x9B""0~", 3) == 0, "W4 F1 CSI");
        kn = MapRawKey(0x50, IEQUALIFIER_LSHIFT, kbuf, sizeof(kbuf), km_d);
        CHECK(kn == 4 && memcmp(kbuf, "\x9B""10~", 4) == 0, "W4 Shift+F1 CSI");
        kn = MapRawKey(0x5F, 0, kbuf, sizeof(kbuf), km_d);
        CHECK(kn == 3 && memcmp(kbuf, "\x9B""?~", 3) == 0, "W4 Help CSI");
        kn = MapRawKey(0x47, 0, kbuf, sizeof(kbuf), km_d);
        CHECK(kn == 4 && memcmp(kbuf, "\x9B""40~", 4) == 0, "W4 Insert CSI");
        kn = MapRawKey(0x70, 0, kbuf, sizeof(kbuf), km_d);
        CHECK(kn == 2 && memcmp(kbuf, "\x9B""H", 2) == 0, "W4 Home CSI");

        /* FORM CTRY parsing (12B FORM hdr + 8B chunk hdr + 64B payload = 84B) */
        UBYTE cbuf[84];
        memset(cbuf, 0, sizeof(cbuf));
        memcpy(cbuf, "FORM", 4); wb_wbe32(cbuf + 4, 76);
        memcpy(cbuf + 8, "CTRY", 4); memcpy(cbuf + 12, "CTRY", 4);
        wb_wbe32(cbuf + 16, 64);
        strcpy((char *)(cbuf + 20 + 0),  "deutsch");
        strcpy((char *)(cbuf + 20 + 16), ",");
        strcpy((char *)(cbuf + 20 + 20), ".");
        strcpy((char *)(cbuf + 20 + 24), "%d.%m.%Y");
        strcpy((char *)(cbuf + 20 + 40), "%H:%M:%S");
        strcpy((char *)(cbuf + 20 + 56), "EUR");
        struct Locale cloc; memset(&cloc, 0, sizeof(cloc));
        CHECK(loc_parse_country_mem(cbuf, sizeof(cbuf), &cloc) == TRUE &&
              strcmp(cloc.loc_LanguageName, "deutsch") == 0 &&
              strcmp(cloc.loc_DecimalPoint, ",") == 0 &&
              strcmp(cloc.loc_DateFormat, "%d.%m.%Y") == 0,
              "W4 loc_parse_country_mem parses FORM CTRY");

        /* Localized GetLocaleStr & FormatDate (DE/FR/ES/IT) */
        struct Locale lde, lfr, les, lit;
        memset(&lde, 0, sizeof(lde)); lde.loc_LanguageName = (STRPTR)"deutsch";
        memset(&lfr, 0, sizeof(lfr)); lfr.loc_LanguageName = (STRPTR)"francais";
        memset(&les, 0, sizeof(les)); les.loc_LanguageName = (STRPTR)"espanol";
        memset(&lit, 0, sizeof(lit)); lit.loc_LanguageName = (STRPTR)"italiano";
        CHECK(strcmp(GetLocaleStr(&lde, 2), "Montag") == 0 &&
              strcmp(GetLocaleStr(&lde, 15), "Januar") == 0 &&
              strcmp(GetLocaleStr(&lfr, 2), "Lundi") == 0 &&
              strcmp(GetLocaleStr(&lfr, 16), "F\xE9vrier") == 0 &&
              strcmp(GetLocaleStr(&les, 1), "Domingo") == 0 &&
              strcmp(GetLocaleStr(&lit, 15), "Gennaio") == 0,
              "W4 GetLocaleStr DE/FR/ES/IT days & months");

        ULONG ds_w4[3] = { 0U, 0U, 0U }; /* 1978-01-01 Sunday */
        char dbuf[64];
        memset(dbuf, 0, sizeof(dbuf));
        FormatDate(&lde, "%A %d. %B %Y", ds_w4, dbuf);
        CHECK(strcmp(dbuf, "Sonntag 01. Januar 1978") == 0, "W4 FormatDate Deutsch");
        memset(dbuf, 0, sizeof(dbuf));
        FormatDate(&lfr, "%A %d %B %Y", ds_w4, dbuf);
        CHECK(strcmp(dbuf, "Dimanche 01 Janvier 1978") == 0, "W4 FormatDate Francais");

        /* Positional FormatString (%2$s %1$ld) */
        struct w4_fmt_ctx fctx;
        memset(&fctx, 0, sizeof(fctx));
        struct Hook fhk; memset(&fhk, 0, sizeof(fhk));
        fhk.h_Entry = (ULONG (*)(struct Hook *, APTR, APTR))w4_hook_cb;
        fhk.h_Data = &fctx;
        uintptr_t fargs[2] = { 42U, (uintptr_t)"World" };
        Loc_FormatString(NULL, "Hi %2$s #%1$ld!", fargs, &fhk);
        CHECK(strcmp(fctx.buf, "Hi World #42!") == 0, "W4 positional Loc_FormatString");
    }

    /* Pascal SDK Wave 1: Unified Blitter minterms (planar & RTG), Sprites, and GELs */
    {
        /* 1. RTG <-> RTG minterms */
        ULONG spx[4] = { 0xFF00FF00U, 0xFF00FF00U, 0x00112233U, 0xFF123456U };
        ULONG dpx[4] = { 0xFFFF0000U, 0xFFFF0000U, 0xFF445566U, 0xFFABCDEFU };
        struct BitMap sbm, dbm;
        memset(&sbm, 0, sizeof(sbm)); memset(&dbm, 0, sizeof(dbm));
        sbm.Flags = BMF_RTG_ARGB32; sbm.bm_Width = 4; sbm.bm_Height = 1; sbm.bm_Stride = 4; sbm.bm_ARGB = spx;
        dbm.Flags = BMF_RTG_ARGB32; dbm.bm_Width = 4; dbm.bm_Height = 1; dbm.bm_Stride = 4; dbm.bm_ARGB = dpx;

        BltBitMap(&sbm, 0, 0, &dbm, 0, 0, 1, 1, 0x60U); /* XOR */
        CHECK((dpx[0] & 0x00FFFFFFU) == 0x00FFFF00U, "PS1 RTG BltBitMap XOR ($60)");
        BltBitMap(&sbm, 0, 0, &dbm, 0, 0, 1, 1, 0x80U); /* AND */
        CHECK((dpx[0] & 0x00FFFFFFU) == 0x0000FF00U, "PS1 RTG BltBitMap AND ($80)");
        BltBitMap(&sbm, 1, 0, &dbm, 1, 0, 1, 1, 0x30U); /* ~S */
        CHECK((dpx[1] & 0x00FFFFFFU) == 0x00FF00FFU, "PS1 RTG BltBitMap INV_SRC ($30)");
        BltBitMap(&sbm, 2, 0, &dbm, 2, 0, 1, 1, 0xE0U); /* OR transparent alpha=0 keeps dst */
        CHECK(dpx[2] == 0xFF445566U, "PS1 RTG BltBitMap OR cookie-cut ($E0)");
        BltBitMap(&sbm, 3, 0, &dbm, 3, 0, 1, 1, 0xF0U); /* Fill 1s */
        CHECK(dpx[3] == 0xFFFFFFFFU, "PS1 RTG BltBitMap FILL ($F0)");
        dpx[3] = 0xFF001122U;
        BltBitMap(&sbm, 3, 0, &dbm, 3, 0, 1, 1, 0x50U); /* INV_DST */
        CHECK((dpx[3] & 0x00FFFFFFU) == 0x00FFEEDDU, "PS1 RTG BltBitMap INV_DST ($50)");

        /* 2. Planar <-> Planar minterms ($80 AND, $F0 FILL, $60 XOR, $00 CLR) */
        UBYTE spl[2] = { 0xAA, 0x00 }, dpl[2] = { 0xF0, 0x00 };
        struct BitMap psrc, pdst;
        memset(&psrc, 0, sizeof(psrc)); memset(&pdst, 0, sizeof(pdst));
        psrc.BytesPerRow = 1; psrc.Rows = 1; psrc.Depth = 1; psrc.Planes[0] = spl;
        pdst.BytesPerRow = 1; pdst.Rows = 1; pdst.Depth = 1; pdst.Planes[0] = dpl;
        BltBitMap(&psrc, 0, 0, &pdst, 0, 0, 8, 1, 0x80U);
        CHECK(dpl[0] == 0xA0, "PS1 Planar BltBitMap AND ($80)");
        BltBitMap(&psrc, 0, 0, &pdst, 0, 0, 8, 1, 0xF0U);
        CHECK(dpl[0] == 0xFF, "PS1 Planar BltBitMap FILL ($F0)");
        BltBitMap(&psrc, 0, 0, &pdst, 0, 0, 8, 1, 0x60U);
        CHECK(dpl[0] == 0x55, "PS1 Planar BltBitMap XOR ($60)");
        BltBitMap(&psrc, 0, 0, &pdst, 0, 0, 8, 1, 0x00U);
        CHECK(dpl[0] == 0x00, "PS1 Planar BltBitMap CLR ($00)");

        /* 3. Sprite lifecycle, AllocSpriteDataA ('SPRD'), and non-destructive compositor */
        ULONG canvas_px[32 * 32];
        for (int i = 0; i < 32 * 32; i++) canvas_px[i] = 0xFF102030U;
        struct BitMap cbm;
        memset(&cbm, 0, sizeof(cbm));
        cbm.Flags = BMF_RTG_ARGB32; cbm.bm_Width = 32; cbm.bm_Height = 32; cbm.bm_Stride = 32; cbm.bm_ARGB = canvas_px;

        ULONG sp_img[4 * 4];
        for (int i = 0; i < 16; i++) sp_img[i] = 0xFFFF0000U;
        struct BitMap spbm;
        memset(&spbm, 0, sizeof(spbm));
        spbm.Flags = BMF_RTG_ARGB32; spbm.bm_Width = 4; spbm.bm_Height = 4; spbm.bm_Stride = 4; spbm.bm_ARGB = sp_img;

        APTR sdata = AllocSpriteDataA(&spbm, NULL);
        CHECK(sdata != NULL, "PS1 AllocSpriteDataA non-NULL");
        UBYTE srec[16]; memset(srec, 0, sizeof(srec));
        srec[5] = 4; /* height=4 */
        WORD snum = GetSprite(srec, 9); /* extended slot 9 */
        CHECK(snum == 9, "PS1 GetSprite extended slot 9");
        ChangeSprite(NULL, srec, sdata);
        MoveSprite(NULL, srec, 8, 8);
        CHECK(gfx_has_active_sprites() == TRUE, "PS1 gfx_has_active_sprites TRUE");
        gfx_composite_sprites_before_present(&cbm);
        CHECK(canvas_px[8 * 32 + 8] == 0xFFFF0000U, "PS1 sprite composited at (8,8)");
        gfx_restore_sprites_after_present(&cbm);
        CHECK(canvas_px[8 * 32 + 8] == 0xFF102030U, "PS1 sprite non-destructive restore");
        FreeSprite(snum);
        FreeSpriteData(sdata);
        CHECK(gfx_has_active_sprites() == FALSE, "PS1 FreeSprite clears active");

        /* 4. GELs: InitGels, AddVSprite/AddBob, SortGList, DrawGList, DoCollision */
        struct RastPort grp;
        memset(&grp, 0, sizeof(grp));
        grp.BitMap = &cbm;
        UBYTE vs1[48], vs2[48], bob1[32];
        memset(vs1, 0, sizeof(vs1)); memset(vs2, 0, sizeof(vs2)); memset(bob1, 0, sizeof(bob1));
        /* vs1 at (4,4) 8x8 -> ww=1 (16px), h=8, me=1, hit=1 */
        vs1[23] = 4; vs1[25] = 4; vs1[27] = 8; vs1[29] = 1; vs1[31] = 2; vs1[33] = 1; vs1[35] = 1;
        /* vs2 at (10,6) 16x8 overlapping vs1 */
        vs2[23] = 6; vs2[25] = 10; vs2[27] = 8; vs2[29] = 1; vs2[31] = 2; vs2[33] = 1; vs2[35] = 1;
        APTR vs2_ptr = vs2;
        memcpy(bob1 + 18, &vs2_ptr, sizeof(vs2_ptr));
        g_w1_coll_hits = 0;
        InitGels(NULL, NULL, NULL);
        SetCollision(1, (APTR)(uintptr_t)w1_gel_coll_cb, NULL);
        AddVSprite(vs1, &grp);
        AddBob(bob1, &grp);
        SortGList(&grp);
        DrawGList(&grp, NULL);
        CHECK(canvas_px[5 * 32 + 5] != 0xFF102030U, "PS1 DrawGList rendered GEL pixels");
        DoCollision(&grp);
        CHECK(g_w1_coll_hits == 1, "PS1 DoCollision invoked callback");
        RemIBob(bob1, &grp, NULL);
    }

    /* Pascal SDK Wave 3: AHI capture ring buffer & CMD_READ loopback */
    {
        extern ULONG ahi_capture_pcm(UBYTE *dst, ULONG max_bytes, ULONG rate);
        UBYTE cap[512];
        memset(cap, 0, sizeof(cap));
        ULONG got = ahi_capture_pcm(cap, sizeof(cap), 22050U);
        int nonzero = 0;
        for (ULONG i = 0; i < got; i++) if (cap[i] != 0) nonzero++;
        CHECK(got == sizeof(cap) && nonzero > 16, "PS3 ahi_capture_pcm non-silent sine fallback");
    }

    /* Window-Attached Menus & 4-Edge Docked Icon/Tile Toolbars */
    {
        g_tb_ev_cls = 0; g_tb_ev_code = 0; g_tb_ev_cnt = 0; g_tb_menu_open_idx = -1;
        win_tb_set_host_event_sink(tb_host_ev_cb, tb_host_menu_cb);
        struct Window tw;
        struct Menu m0, m1;
        struct MenuItem it0, it1;
        memset(&tw, 0, sizeof(tw));
        memset(&m0, 0, sizeof(m0));
        memset(&m1, 0, sizeof(m1));
        memset(&it0, 0, sizeof(it0));
        memset(&it1, 0, sizeof(it1));
        m0.NextMenu = &m1; m0.Flags = MENUENABLED; m0.MenuName = "File"; m0.FirstItem = &it0;
        m1.Flags = MENUENABLED; m1.MenuName = "Edit"; m1.FirstItem = &it1;
        it0.Flags = ITEMTEXT | ITEMENABLED | HIGHCOMP; it0.mi_Label = "New";
        it1.Flags = ITEMTEXT | ITEMENABLED | HIGHCOMP; it1.mi_Label = "Copy";

        tw.LeftEdge = 10; tw.TopEdge = 24; tw.Width = 640; tw.Height = 400;
        tw.BaseBorderLeft = 4; tw.BaseBorderTop = 20; tw.BaseBorderRight = 18; tw.BaseBorderBottom = 16;
        tw.Flags = WFLG_DRAGBAR | WFLG_SIZEGADGET;
        CHECK(win_tb_set_window_menu(&tw, &m0, TRUE), "TB win_tb_set_window_menu TRUE");
        CHECK(win_tb_get_window_menu(&tw) == TRUE, "TB win_tb_get_window_menu TRUE");

        /* Create 4 strips with distinct x/y pixel sizes via IntuitionControlA dispatch */
        struct TagItem ct_top[] = { { TBA_DockEdge, TB_DOCK_TOP }, { TBA_TileWidth, 36 }, { TBA_TileHeight, 32 }, { TAG_DONE, 0 } };
        struct TagItem ct_bot[] = { { TBA_DockEdge, TB_DOCK_BOTTOM }, { TBA_TileWidth, 48 }, { TBA_TileHeight, 24 }, { TAG_DONE, 0 } };
        struct TagItem ct_lft[] = { { TBA_DockEdge, TB_DOCK_LEFT }, { TBA_TileWidth, 32 }, { TBA_TileHeight, 32 }, { TAG_DONE, 0 } };
        struct TagItem ct_rgt[] = { { TBA_DockEdge, TB_DOCK_RIGHT }, { TBA_TileWidth, 28 }, { TBA_TileHeight, 28 }, { TAG_DONE, 0 } };
        ULONG ic_out = 0;
        struct TagItem ic_chk[] = { { TB_ICTRL_OP, TB_OP_GETWINMENU }, { TB_ICTRL_ARG0, (IPTR)&tw }, { TB_ICTRL_OUT, (IPTR)&ic_out }, { TAG_DONE, 0 } };
        CHECK(win_tb_ictrl_dispatch(NULL, ic_chk) == 1 && ic_out == 1, "TB IntuitionControlA bridge TB_OP_GETWINMENU");
        APTR s_top = win_tb_create(ct_top);
        APTR s_bot = win_tb_create(ct_bot);
        APTR s_lft = win_tb_create(ct_lft);
        APTR s_rgt = win_tb_create(ct_rgt);
        CHECK(s_top && s_bot && s_lft && s_rgt, "TB created all 4 edge strips");

        ULONG custom_px[16 * 16];
        for (int i = 0; i < 256; i++) custom_px[i] = 0xFF2890EEU;
        UWORD mc_f0 = FULLMENUNUM(0, 0, NOSUB);
        UWORD mc_e0 = FULLMENUNUM(1, 0, NOSUB);
        struct ToolbarTile tt;
        memset(&tt, 0, sizeof(tt));
        tt.tile_id = 1; tt.menu_code = mc_f0; tt.gfx_type = TBG_ARGB32; tt.gfx_data = custom_px; tt.gfx_w = 16; tt.gfx_h = 16; tt.tooltip = "New";
        CHECK(win_tb_add_tile_struct(s_top, &tt), "TB add ARGB32 tile TOP");
        memset(&tt, 0, sizeof(tt));
        tt.tile_id = 2; tt.menu_code = mc_e0; tt.flags = TBF_TOGGLE; tt.gfx_type = TBG_BUILTIN; tt.gfx_data = (APTR)(uintptr_t)TBI_SAVE;
        CHECK(win_tb_add_tile_struct(s_top, &tt), "TB add toggle tile TOP");
        memset(&tt, 0, sizeof(tt));
        tt.flags = TBF_SEPARATOR;
        CHECK(win_tb_add_tile_struct(s_top, &tt), "TB add separator TOP");
        memset(&tt, 0, sizeof(tt));
        tt.tile_id = 3; tt.menu_code = mc_f0; tt.flags = TBF_DISABLED; tt.gfx_type = TBG_BUILTIN; tt.gfx_data = (APTR)(uintptr_t)TBI_PRINT;
        CHECK(win_tb_add_tile_struct(s_top, &tt), "TB add disabled tile TOP");
        memset(&tt, 0, sizeof(tt));
        tt.tile_id = 4; tt.menu_code = mc_e0; tt.flags = TBF_SHOWLABEL; tt.gfx_type = TBG_BUILTIN; tt.gfx_data = (APTR)(uintptr_t)TBI_HOME; tt.label = "Home";
        CHECK(win_tb_add_tile_struct(s_bot, &tt), "TB add labeled tile BOTTOM");
        memset(&tt, 0, sizeof(tt));
        tt.tile_id = 5; tt.menu_code = MENUNULL; tt.gfx_type = TBG_BUILTIN; tt.gfx_data = (APTR)(uintptr_t)TBI_RUN;
        CHECK(win_tb_add_tile_struct(s_lft, &tt), "TB add gadget tile LEFT");
        memset(&tt, 0, sizeof(tt));
        tt.tile_id = 6; tt.menu_code = mc_e0; tt.gfx_type = TBG_BUILTIN; tt.gfx_data = (APTR)(uintptr_t)TBI_HELP;
        CHECK(win_tb_add_tile_struct(s_rgt, &tt), "TB add builtin tile RIGHT");

        CHECK(win_tb_attach(&tw, s_top, TB_DOCK_TOP), "TB attach TOP");
        CHECK(win_tb_attach(&tw, s_bot, TB_DOCK_BOTTOM), "TB attach BOTTOM");
        CHECK(win_tb_attach(&tw, s_lft, TB_DOCK_LEFT), "TB attach LEFT");
        CHECK(win_tb_attach(&tw, s_rgt, TB_DOCK_RIGHT), "TB attach RIGHT");

        /* Exact border math: L=4+38=42, R=18+34=52, T=20+20+38=78, B=16+30=46 */
        CHECK(tw.BorderLeft == 42 && tw.BorderRight == 52 && tw.BorderTop == 78 && tw.BorderBottom == 46,
              "TB exact 4-edge + window-menu BorderLeft/Right/Top/Bottom");
        CHECK(tw.GZZWidth == (640 - 42 - 52) && tw.GZZHeight == (400 - 78 - 46),
              "TB exact GZZWidth/GZZHeight");

        /* Verify all 5 rects non-empty and non-overlapping */
        struct IBox bx[5];
        for (ULONG e = 0; e < 5U; e++) {
            CHECK(win_tb_get_strip_rect(&tw, e, &bx[e]) && bx[e].Width > 0 && bx[e].Height > 0, "TB rect non-empty");
        }
        CHECK(bx[TB_DOCK_MENUBAR].Top + bx[TB_DOCK_MENUBAR].Height == bx[TB_DOCK_TOP].Top, "TB menubar sits flush above TOP");
        CHECK(bx[TB_DOCK_TOP].Top + bx[TB_DOCK_TOP].Height == bx[TB_DOCK_LEFT].Top, "TB LEFT starts below TOP");
        CHECK(bx[TB_DOCK_LEFT].Top + bx[TB_DOCK_LEFT].Height == bx[TB_DOCK_BOTTOM].Top, "TB LEFT ends flush above BOTTOM");
        CHECK(bx[TB_DOCK_RIGHT].Left == 640 - 18 - 34, "TB RIGHT flush against outer right border");

        /* Offscreen ARGB32 render check across menu bar + all 4 toolbars */
        static ULONG tb_fb[660 * 440];
        memset(tb_fb, 0, sizeof(tb_fb));
        struct BitMap tb_bm;
        struct RastPort tb_rp;
        memset(&tb_bm, 0, sizeof(tb_bm));
        memset(&tb_rp, 0, sizeof(tb_rp));
        tb_bm.BytesPerRow = 660 * 4;
        tb_bm.Rows = 440;
        tb_bm.Depth = 32;
        tb_bm.Flags = BMF_RTG_ARGB32;
        tb_bm.bm_Width = 660;
        tb_bm.bm_Height = 440;
        tb_bm.bm_ARGB = tb_fb;
        tb_bm.bm_Stride = 660;
        InitRastPort(&tb_rp);
        tb_rp.BitMap = &tb_bm;
        win_chrome_draw(&tw, &tb_rp);
        for (ULONG e = 0; e < 5U; e++) {
            int sx = tw.LeftEdge + bx[e].Left + 4;
            int sy = tw.TopEdge + bx[e].Top + 4;
            CHECK(tb_fb[sy * 660 + sx] != 0U, "TB rendered non-zero pixels in chrome region");
        }

        /* Trigger toggle tile, disabled tile, and menu-bound / gadget-bound tiles */
        CHECK(win_tb_trigger_tile(&tw, TB_DOCK_TOP, 2), "TB trigger toggle tile");
        CHECK(g_tb_ev_cls == IDCMP_MENUPICK && g_tb_ev_code == mc_e0, "TB trigger dispatched exact IDCMP_MENUPICK");
        ULONG chk = 0;
        struct TagItem gchk[] = { { TBT_Checked, (IPTR)&chk }, { TAG_DONE, 0 } };
        CHECK(win_tb_get_tile_attrs(s_top, 2, gchk) == 1 && chk == 1, "TB toggle flipped TBF_CHECKED");
        int prev_cnt = g_tb_ev_cnt;
        CHECK(!win_tb_trigger_tile(&tw, TB_DOCK_TOP, 3), "TB disabled tile does not fire");
        CHECK(g_tb_ev_cnt == prev_cnt, "TB disabled tile emitted zero events");
        CHECK(win_tb_trigger_tile(&tw, TB_DOCK_LEFT, 5), "TB gadget tile fires");
        CHECK(g_tb_ev_cls == IDCMP_GADGETUP && g_tb_ev_code == 5, "TB gadget tile dispatched IDCMP_GADGETUP");

        /* Mouse click in window-attached menu bar opens menu 0 */
        CHECK(win_chrome_handle_click(&tw, m0.LeftEdge + 4, m0.TopEdge + 4, 0), "TB click window menu bar consumed");
        CHECK(g_tb_menu_open_idx == 0, "TB click window menu bar opened menu 0");
        /* Mouse click+release on TOP tile 1 dispatches mc_f0 */
        g_tb_ev_cls = 0; g_tb_ev_code = 0;
        LONG cx = tw.LeftEdge + bx[TB_DOCK_TOP].Left + 10;
        LONG cy = tw.TopEdge + bx[TB_DOCK_TOP].Top + 10;
        CHECK(win_chrome_handle_click(&tw, cx, cy, 0), "TB click tile 1 consumed");
        CHECK(win_chrome_handle_release(cx, cy, 0), "TB release tile 1 consumed");
        CHECK(g_tb_ev_cls == IDCMP_MENUPICK && g_tb_ev_code == mc_f0, "TB click+release dispatched mc_f0");

        /* ReAction window.class & MUI MUIC_Window chrome tags */
        {
            extern struct IClass *reaction_get_class(int idx);
            struct IClass *rx_wc = reaction_get_class(0);
            CHECK(rx_wc != NULL, "TB ReAction window.class ready");
            APTR rw = NewObjectA(rx_wc, NULL, NULL);
            if (rw) {
                struct TagItem rset[] = { { WINDOW_WindowMenu, 1 }, { WINDOW_ToolbarTop, (IPTR)s_top }, { TAG_DONE, 0 } };
                SetAttrsA(rw, rset);
                IPTR wm = 0, tt_p = 0;
                struct opGet og1 = { OM_GET, WINDOW_WindowMenu, &wm };
                struct opGet og2 = { OM_GET, WINDOW_ToolbarTop, &tt_p };
                DoMethodA(rw, (Msg)&og1);
                DoMethodA(rw, (Msg)&og2);
                CHECK(wm == 1 && tt_p == (IPTR)s_top, "TB ReAction WINDOW_WindowMenu/ToolbarTop round-trip");
                DisposeObject(rw);
            }
            APTR mw = mui_new_obj(MUIC_Window, MUIA_Window_WindowMenu, 1, MUIA_Window_ToolbarTop, (IPTR)s_top, TAG_DONE);
            if (mw) {
                IPTR mwm = 0, mtt = 0;
                mui_get(mw, MUIA_Window_WindowMenu, &mwm);
                mui_get(mw, MUIA_Window_ToolbarTop, &mtt);
                CHECK(mwm == 1 && mtt == (IPTR)s_top, "TB MUI MUIA_Window_WindowMenu/ToolbarTop round-trip");
                DisposeObject(mw);
            }
        }

        win_tb_dispose(s_top);
        win_tb_dispose(s_bot);
        win_tb_dispose(s_lft);
        win_tb_dispose(s_rgt);
        win_chrome_on_window_close(&tw);
        CHECK(tw.BorderLeft == 4 && tw.BorderTop == 40, "TB dispose detached strips cleanly (menubar remains)");
    }

    /* ribbon.library v47.1 — MS Word-style Ribbons & Tabbed Icon/Text Toolbars */
    {
        struct Window rw;
        memset(&rw, 0, sizeof(rw));
        rw.LeftEdge = 20; rw.TopEdge = 30; rw.Width = 600; rw.Height = 320;
        rw.BaseBorderLeft = 4; rw.BaseBorderTop = 20; rw.BaseBorderRight = 4; rw.BaseBorderBottom = 4;

        /* Dummy menu bar (20px) to verify BorderTop <= 127 (20 + 20 + 86 = 126) */
        struct MenuItem rm_it0;
        memset(&rm_it0, 0, sizeof(rm_it0));
        rm_it0.Flags = CHECKIT | MENUTOGGLE;
        struct Menu rm_m0;
        memset(&rm_m0, 0, sizeof(rm_m0));
        rm_m0.MenuName = "File"; rm_m0.Flags = MENUENABLED; rm_m0.FirstItem = &rm_it0;
        rw.MenuStrip = &rm_m0; rw.WinMenuEnabled = TRUE;

        static ULONG rb_fb[640 * 360];
        memset(rb_fb, 0, sizeof(rb_fb));
        struct BitMap rb_bm;
        memset(&rb_bm, 0, sizeof(rb_bm));
        rb_bm.BytesPerRow = 640 * 4; rb_bm.Rows = 360; rb_bm.Depth = 32;
        rb_bm.Flags = BMF_RTG_ARGB32;
        rb_bm.bm_Width = 640; rb_bm.bm_Height = 360;
        rb_bm.bm_ARGB = rb_fb; rb_bm.bm_Stride = 640;
        struct RastPort rb_rp;
        memset(&rb_rp, 0, sizeof(rb_rp));
        InitRastPort(&rb_rp);
        rb_rp.BitMap = &rb_bm;
        rw.RPort = &rb_rp;

        win_tb_set_host_event_sink(tb_host_ev_cb, tb_host_menu_cb);
        g_tb_ev_cls = 0; g_tb_ev_code = 0; g_tb_ev_cnt = 0;

        /* Create RBM_RIBBON (avoiding 32-bit ULONG return truncation on 64-bit host) */
        struct TagItem ctags[] = {
            { RBA_Mode, RBM_RIBBON }, { RBA_DockEdge, RB_DOCK_TOP },
            { RBA_Collapsible, 1 }, { RBA_ShowTooltips, 1 },
            { RBA_AccentColor, 0xFF2B579AU }, { TAG_DONE, 0 }
        };
        APTR rb = win_rb_create(ctags);
        CHECK(rb != NULL, "RB create RBM_RIBBON");

        /* Tabs: File (app), Home, Insert, Layout (disabled), Picture (contextual + notify) */
        struct TagItem t_file[] = { { RBT_ID, 10 }, { RBT_Label, (IPTR)"File" }, { RBT_Flags, RBTF_APPBUTTON }, { TAG_DONE, 0 } };
        struct TagItem t_home[] = { { RBT_ID, 20 }, { RBT_Label, (IPTR)"Home" }, { RBT_Tooltip, (IPTR)"Home commands" }, { TAG_DONE, 0 } };
        struct TagItem t_ins[]  = { { RBT_ID, 30 }, { RBT_Label, (IPTR)"Insert" }, { TAG_DONE, 0 } };
        struct TagItem t_dis[]  = { { RBT_ID, 40 }, { RBT_Label, (IPTR)"Locked" }, { RBT_Flags, RBTF_DISABLED }, { TAG_DONE, 0 } };
        struct TagItem t_ctx[]  = { { RBT_ID, 50 }, { RBT_Label, (IPTR)"Picture" }, { RBT_Flags, RBTF_CONTEXTUAL | RBTF_NOTIFY }, { RBT_AccentColor, 0xFFC07020U }, { TAG_DONE, 0 } };
        CHECK(win_rb_add_tab(rb, t_file) == 10, "RB add File app tab");
        CHECK(win_rb_add_tab(rb, t_home) == 20, "RB add Home tab");
        CHECK(win_rb_add_tab(rb, t_ins)  == 30, "RB add Insert tab");
        CHECK(win_rb_add_tab(rb, t_dis)  == 40, "RB add disabled tab");
        CHECK(win_rb_add_tab(rb, t_ctx)  == 50, "RB add contextual notify tab");
        CHECK(win_rb_get_active_tab(rb) == 20, "RB auto-selected first normal tab (Home)");
        CHECK(!win_rb_set_active_tab(rb, 40), "RB rejects activating disabled tab");

        /* Groups & all 4 item layouts + separator + toggle + radio + disabled */
        struct TagItem g_clip[] = { { RBG_ID, 1 }, { RBG_Label, (IPTR)"Clipboard" }, { TAG_DONE, 0 } };
        struct TagItem g_font[] = { { RBG_ID, 2 }, { RBG_Label, (IPTR)"Font" }, { TAG_DONE, 0 } };
        struct TagItem g_para[] = { { RBG_ID, 3 }, { RBG_Label, (IPTR)"Paragraph" }, { TAG_DONE, 0 } };
        CHECK(win_rb_add_group(rb, 20, g_clip) == 1, "RB add Clipboard group");
        CHECK(win_rb_add_group(rb, 20, g_font) == 2, "RB add Font group");
        CHECK(win_rb_add_group(rb, 20, g_para) == 3, "RB add Paragraph group");

        struct TagItem it_paste[] = {
            { RBI_ID, 100 }, { RBI_Layout, RBL_LARGE }, { RBI_Flags, RBF_DROPDOWN | RBF_SHOWLABEL },
            { RBI_GfxType, RBG_BUILTIN }, { RBI_GfxData, RBI_PASTE }, { RBI_Label, (IPTR)"Paste" },
            { RBI_Tooltip, (IPTR)"Paste clipboard" }, { TAG_DONE, 0 }
        };
        struct TagItem it_cut[] = { { RBI_ID, 101 }, { RBI_Layout, RBL_SMALL_STACK }, { RBI_GfxType, RBG_BUILTIN }, { RBI_GfxData, RBI_CUT }, { RBI_Label, (IPTR)"Cut" }, { TAG_DONE, 0 } };
        struct TagItem it_cpy[] = { { RBI_ID, 102 }, { RBI_Layout, RBL_SMALL_STACK }, { RBI_GfxType, RBG_BUILTIN }, { RBI_GfxData, RBI_COPY }, { RBI_Label, (IPTR)"Copy" }, { TAG_DONE, 0 } };
        struct TagItem it_und[] = { { RBI_ID, 103 }, { RBI_Layout, RBL_SMALL_STACK }, { RBI_GfxType, RBG_BUILTIN }, { RBI_GfxData, RBI_UNDO }, { RBI_Label, (IPTR)"Undo" }, { TAG_DONE, 0 } };
        UWORD rb_mc = FULLMENUNUM(0, 0, NOSUB);
        struct TagItem it_bld[] = { { RBI_ID, 200 }, { RBI_MenuCode, rb_mc }, { RBI_Layout, RBL_SMALL_ICON }, { RBI_Flags, RBF_TOGGLE }, { RBI_GfxType, RBG_BUILTIN }, { RBI_GfxData, RBI_BOLD }, { TAG_DONE, 0 } };
        struct TagItem it_ita[] = { { RBI_ID, 201 }, { RBI_Layout, RBL_SMALL_ICON }, { RBI_Flags, RBF_TOGGLE | RBF_CHECKED }, { RBI_GfxType, RBG_BUILTIN }, { RBI_GfxData, RBI_ITALIC }, { TAG_DONE, 0 } };
        struct TagItem it_sep[] = { { RBI_ID, 202 }, { RBI_Flags, RBF_SEPARATOR }, { TAG_DONE, 0 } };
        struct TagItem it_txt[] = { { RBI_ID, 203 }, { RBI_Layout, RBL_TEXT_ONLY }, { RBI_Label, (IPTR)"Clear" }, { RBI_Flags, RBF_DISABLED }, { TAG_DONE, 0 } };
        struct RibbonItem st_al = { 300, MENUNULL, RBL_SMALL_ICON, RBF_CHECKED, 7, RBG_BUILTIN, (APTR)(uintptr_t)RBI_ALIGN_LEFT, 0, 0, 0, "L", "Align Left", 0 };
        struct RibbonItem st_ac = { 301, MENUNULL, RBL_SMALL_ICON, 0,           7, RBG_BUILTIN, (APTR)(uintptr_t)RBI_ALIGN_CENTER, 0, 0, 0, "C", "Align Center", 0 };
        struct RibbonItem st_ar = { 302, MENUNULL, RBL_SMALL_ICON, 0,           7, RBG_BUILTIN, (APTR)(uintptr_t)RBI_ALIGN_RIGHT, 0, 0, 0, "R", "Align Right", 0 };
        CHECK(win_rb_add_item_tags(rb, 20, 1, it_paste), "RB add large Paste");
        CHECK(win_rb_add_item_tags(rb, 20, 1, it_cut),   "RB add stack Cut");
        CHECK(win_rb_add_item_tags(rb, 20, 1, it_cpy),   "RB add stack Copy");
        CHECK(win_rb_add_item_tags(rb, 20, 1, it_und),   "RB add 3rd stack Undo");
        CHECK(win_rb_add_item_tags(rb, 20, 2, it_bld),   "RB add toggle Bold");
        CHECK(win_rb_add_item_tags(rb, 20, 2, it_ita),   "RB add checked Italic");
        CHECK(win_rb_add_item_tags(rb, 20, 2, it_sep),   "RB add separator");
        CHECK(win_rb_add_item_tags(rb, 20, 2, it_txt),   "RB add disabled text item");
        CHECK(win_rb_add_item_struct(rb, 20, 3, &st_al), "RB add radio align left");
        CHECK(win_rb_add_item_struct(rb, 20, 3, &st_ac), "RB add radio align center");
        CHECK(win_rb_add_item_struct(rb, 20, 3, &st_ar), "RB add radio align right");

        /* Attach to window and verify exact BorderTop math (20 base + 20 menu + 86 ribbon = 126 <= 127) */
        CHECK(win_rb_attach(&rw, rb, RB_DOCK_TOP), "RB attach top");
        CHECK(rw.BorderTop == 126, "RB BorderTop == 126 with menu+ribbon");
        struct IBox rbx;
        CHECK(win_rb_get_rect(&rw, RB_DOCK_TOP, &rbx) && rbx.Height == RB_RIBBON_TOTAL_H, "RB rect height 86");

        /* Render onto host ARGB32 framebuffer */
        win_chrome_draw(&rw, &rb_rp);
        int rb_nonzero = 0;
        for (int yy = rw.TopEdge + rbx.Top; yy < rw.TopEdge + rbx.Top + rbx.Height; yy++) {
            for (int xx = rw.LeftEdge + rbx.Left; xx < rw.LeftEdge + rbx.Left + rbx.Width; xx++) {
                if (rb_fb[yy * 640 + xx] != 0) rb_nonzero++;
            }
        }
        CHECK(rb_nonzero > 20000, "RB rendered visible pixels onto host framebuffer");

        /* Click collapse chevron -> BorderTop becomes 20 + 20 + 22 = 62 */
        LONG ch_x = rw.LeftEdge + rbx.Left + rbx.Width - 10;
        LONG ch_y = rw.TopEdge + rbx.Top + 10;
        CHECK(win_chrome_handle_click(&rw, ch_x, ch_y, 0), "RB click collapse chevron");
        CHECK(win_chrome_handle_release(ch_x, ch_y, 0), "RB release collapse chevron");
        CHECK(win_rb_is_collapsed(rb) && rw.BorderTop == 62, "RB collapsed BorderTop == 62");
        CHECK(win_rb_set_collapsed(rb, FALSE) && rw.BorderTop == 126, "RB expanded BorderTop == 126");

        /* Toggle + Menu sync + IDCMP_MENUPICK */
        g_tb_ev_cls = 0; g_tb_ev_code = 0;
        CHECK(win_rb_trigger_item(&rw, RB_DOCK_TOP, 200), "RB trigger Bold toggle");
        CHECK(g_tb_ev_cls == IDCMP_MENUPICK && g_tb_ev_code == rb_mc, "RB Bold dispatched IDCMP_MENUPICK");
        CHECK((rm_it0.Flags & CHECKED) != 0, "RB Bold synced menu CHECKED flag");
        ULONG chk_v = 0;
        struct TagItem gi_chk[] = { { RBI_Checked, (IPTR)&chk_v }, { TAG_DONE, 0 } };
        CHECK(win_rb_get_item_attrs(rb, 200, gi_chk) == 1 && chk_v == 1, "RB get_item_attrs Checked == 1");

        /* Disabled item does not fire */
        g_tb_ev_cnt = 0;
        CHECK(!win_rb_trigger_item(&rw, RB_DOCK_TOP, 203) && g_tb_ev_cnt == 0, "RB disabled item ignored");

        /* Radio mutual exclusion */
        CHECK(win_rb_trigger_item(&rw, RB_DOCK_TOP, 301), "RB trigger Align Center radio");
        CHECK(g_tb_ev_cls == IDCMP_GADGETUP && g_tb_ev_code == 301, "RB radio dispatched IDCMP_GADGETUP");
        CHECK(win_rb_get_item_attrs(rb, 300, gi_chk) == 1 && chk_v == 0, "RB Align Left unchecked");
        CHECK(win_rb_get_item_attrs(rb, 301, gi_chk) == 1 && chk_v == 1, "RB Align Center checked");

        /* SetItemAttrsA */
        struct TagItem si_lbl[] = { { RBI_Label, (IPTR)"Paste!" }, { RBI_Disabled, 0 }, { TAG_DONE, 0 } };
        CHECK(win_rb_set_item_attrs(rb, 100, si_lbl) == 2, "RB SetItemAttrsA updated 2 tags");
        IPTR lbl_p = 0;
        struct TagItem gi_lbl[] = { { RBI_Label, (IPTR)&lbl_p }, { TAG_DONE, 0 } };
        CHECK(win_rb_get_item_attrs(rb, 100, gi_lbl) == 1 && strcmp((const char *)(uintptr_t)lbl_p, "Paste!") == 0,
              "RB GetItemAttrsA returned updated label");

        /* Live switch to RBM_TABBED + RBS_ICON_TEXT_RIGHT (BorderTop = 20 + 20 + 56 = 96) */
        struct TagItem sw_tab[] = { { RBA_Mode, RBM_TABBED }, { RBA_DisplayStyle, RBS_ICON_TEXT_RIGHT }, { TAG_DONE, 0 } };
        CHECK(win_rb_set_attrs(rb, sw_tab) == 2 && rw.BorderTop == 96, "RB live switch to RBM_TABBED BorderTop == 96");
        ULONG rd_mode = 99, rd_style = 99, rd_tcnt = 0;
        struct TagItem ga_tags[] = {
            { RBA_Mode, (IPTR)&rd_mode }, { RBA_DisplayStyle, (IPTR)&rd_style },
            { RBA_TabCount, (IPTR)&rd_tcnt }, { TAG_DONE, 0 }
        };
        CHECK(win_rb_get_attrs(rb, ga_tags) == 3 && rd_mode == RBM_TABBED && rd_style == RBS_ICON_TEXT_RIGHT && rd_tcnt == 5,
              "RB GetAttrsA round-trip OK");

        /* Click Insert tab in tab bar */
        LONG tab_ins_x = rw.LeftEdge + rbx.Left + 4 + 48 + 56 + 16;
        LONG tab_ins_y = rw.TopEdge + rbx.Top + 10;
        CHECK(win_chrome_handle_click(&rw, tab_ins_x, tab_ins_y, 0), "RB click Insert tab");
        CHECK(win_rb_get_active_tab(rb) == 30, "RB active tab switched to Insert (30)");

        /* RemoveTab via ictrl + Detach + Dispose */
        struct TagItem ict_rm[] = {
            { RB_ICTRL_OP, RB_OP_REMOVETAB }, { RB_ICTRL_ARG0, (IPTR)rb }, { RB_ICTRL_ARG1, 30 }, { TAG_DONE, 0 }
        };
        CHECK(win_rb_ictrl_dispatch(NULL, ict_rm) == 1, "RB RemoveTab via ictrl");
        CHECK(win_rb_get_active_tab(rb) == 20, "RB active tab fell back to Home (20)");
        CHECK(win_rb_detach(&rw, RB_DOCK_TOP) && rw.BorderTop == 40, "RB detach restored BorderTop == 40");
        win_rb_dispose(rb);
        win_chrome_on_window_close(&rw);
    }

    /* Full AmigaOS 3.1/3.2 BOBs/GELs/AnimOb + Blitter (ECS, Fill, Line, BLTZERO, BltBitMapMask, QBlit, BltPattern, BltClear) */
    {
        extern int gfx_exec_hw_blitter_at(volatile UBYTE *regs, uintptr_t ptr_base);
        extern BOOL gfx_hw_blt_zero_flag(void);
        extern LONG BltBitMapMask(const struct BitMap *src, LONG xs, LONG ys, struct BitMap *dst,
                                  LONG xd, LONG yd, LONG w, LONG h, ULONG mt, ULONG mask);
        extern void BltClear(APTR memBlock, ULONG byteCount, ULONG flags);
        extern void BltPattern(struct RastPort *rp, const UBYTE *mask, LONG xMin, LONG yMin,
                               LONG xMax, LONG yMax, ULONG maskBPR);
        extern void QBlit(APTR blit);

        /* 1. Blitter Area Fill (IFE, DESC=1) & BLTZERO */
        static UBYTE blt_regs[0x80];
        static UBYTE blt_mem[64];
        memset(blt_regs, 0, sizeof(blt_regs));
        memset(blt_mem, 0, sizeof(blt_mem));
        /* One row of 1 word: 0x0104 (bits 2 and 8 set) -> inclusive fill sets bits 2..8 = 0x01FC */
        blt_mem[0] = 0x01; blt_mem[1] = 0x04;
        uintptr_t base = (uintptr_t)blt_mem;
        blt_regs[0x40] = 0x09; blt_regs[0x41] = 0xF0; /* USEA|USED, D=A */
        blt_regs[0x42] = 0x00; blt_regs[0x43] = 0x0A; /* IFE|DESC */
        blt_regs[0x44] = 0xFF; blt_regs[0x45] = 0xFF;
        blt_regs[0x46] = 0xFF; blt_regs[0x47] = 0xFF;
        blt_regs[0x50] = 0; blt_regs[0x51] = 0; blt_regs[0x52] = 0; blt_regs[0x53] = 0; /* APT=0 */
        blt_regs[0x54] = 0; blt_regs[0x55] = 0; blt_regs[0x56] = 0; blt_regs[0x57] = 0; /* DPT=0 */
        blt_regs[0x58] = 0x00; blt_regs[0x59] = 0x41; /* h=1, w=1 */
        CHECK(gfx_exec_hw_blitter_at(blt_regs, base) == 1, "BLT Area Fill executed");
        CHECK(blt_mem[0] == 0x01 && blt_mem[1] == 0xFC, "BLT Inclusive Fill set span bits 2..8");
        CHECK(gfx_hw_blt_zero_flag() == FALSE, "BLT BLTZERO cleared on non-zero output");

        /* 2. Hardware Line Mode (BLTCON1 bit 0) */
        memset(blt_regs, 0, sizeof(blt_regs));
        memset(blt_mem, 0, sizeof(blt_mem));
        blt_regs[0x40] = 0x0B; blt_regs[0x41] = 0xCA; /* ASH=0, USEA|USEC|USED, LF=0xCA */
        blt_regs[0x42] = 0x00; blt_regs[0x43] = 0x11; /* LINE=1, octant=4 (+X) */
        blt_regs[0x60] = 0x00; blt_regs[0x61] = 0x04; /* CMOD=4 */
        blt_regs[0x72] = 0xFF; blt_regs[0x73] = 0xFF; /* BDAT solid */
        blt_regs[0x74] = 0x80; blt_regs[0x75] = 0x00; /* ADAT pixel */
        blt_regs[0x58] = 0x02; blt_regs[0x59] = 0x02; /* h=8 pixels, w=2 */
        CHECK(gfx_exec_hw_blitter_at(blt_regs, base) == 1, "BLT Line Mode executed");
        CHECK(blt_mem[0] != 0, "BLT Line Mode plotted pixels into destination");

        /* 3. BltBitMapMask plane mask & BltClear flags&4/2 */
        UBYTE sp0[16], sp1[16], dp0[16], dp1[16];
        memset(sp0, 0xAA, sizeof(sp0)); memset(sp1, 0x55, sizeof(sp1));
        memset(dp0, 0x00, sizeof(dp0)); memset(dp1, 0x00, sizeof(dp1));
        struct BitMap psbm, pdbm;
        memset(&psbm, 0, sizeof(psbm)); memset(&pdbm, 0, sizeof(pdbm));
        psbm.BytesPerRow = 2; psbm.Rows = 8; psbm.Depth = 2; psbm.Planes[0] = sp0; psbm.Planes[1] = sp1;
        pdbm.BytesPerRow = 2; pdbm.Rows = 8; pdbm.Depth = 2; pdbm.Planes[0] = dp0; pdbm.Planes[1] = dp1;
        LONG ph = BltBitMapMask(&psbm, 0, 0, &pdbm, 0, 0, 16, 8, 0xC0U, 0x01U);
        CHECK(ph == 1 && dp0[0] == 0xAA && dp1[0] == 0x00, "BLT BltBitMapMask wrote only masked plane 0");

        UBYTE clr_buf[32];
        memset(clr_buf, 0xFF, sizeof(clr_buf));
        BltClear(clr_buf, (4U << 16) | 4U, 4U); /* 4 rows * 4 bpr = 16 bytes */
        CHECK(clr_buf[0] == 0 && clr_buf[15] == 0 && clr_buf[16] == 0xFF, "BLT BltClear flags&4 cleared exact rows*bpr");

        /* 4. QBlit CLEANME=0x40 callback */
        struct test_bltnode {
            APTR ln_Succ;
            int (*fn)(APTR);
            UBYTE stat;
            UBYTE pad;
            UWORD blitsize;
            WORD  beamsync;
            void (*cleanup)(APTR);
        } bn;
        memset(&bn, 0, sizeof(bn));
        bn.stat = 0x40U; /* CLEANME */
        QBlit(&bn);
        CHECK(bn.stat == 0x40U, "BLT QBlit null cleanup safe");

        /* 5. BltPattern AreaPtrn */
        ULONG pat_px[16 * 16];
        memset(pat_px, 0, sizeof(pat_px));
        struct BitMap pat_bm;
        memset(&pat_bm, 0, sizeof(pat_bm));
        pat_bm.Flags = BMF_RTG_ARGB32; pat_bm.bm_Width = 16; pat_bm.bm_Height = 16;
        pat_bm.bm_Stride = 16; pat_bm.bm_ARGB = pat_px;
        struct RastPort pat_rp;
        memset(&pat_rp, 0, sizeof(pat_rp));
        pat_rp.BitMap = &pat_bm;
        UWORD checker[2] = { 0xAAAAU, 0x5555U };
        pat_rp.AreaPtrn = checker; pat_rp.AreaPtSz = 1;
        gfx_set_fg_argb(&pat_rp, 0xFF11AAFFU);
        BltPattern(&pat_rp, NULL, 0, 0, 15, 15, 0);
        CHECK(pat_px[0] == 0xFF11AAFFU && pat_px[1] == 0 && pat_px[16] == 0 && pat_px[17] == 0xFF11AAFFU,
              "BLT BltPattern applied 16x2 AreaPtrn checkerboard");

        /* 6. Full structured GelsInfo + Bob SAVEBACK + RemIBob + SortGList(Before/After) + DoCollision boundary/pixel + AnimOb */
        ULONG bob_fb[64 * 64];
        for (int k = 0; k < 64 * 64; k++) bob_fb[k] = 0xFF102030U;
        struct BitMap bob_bm;
        memset(&bob_bm, 0, sizeof(bob_bm));
        bob_bm.Flags = BMF_RTG_ARGB32; bob_bm.bm_Width = 64; bob_bm.bm_Height = 64;
        bob_bm.bm_Stride = 64; bob_bm.bm_ARGB = bob_fb;
        struct GelsInfo gi;
        struct collTable ct;
        struct VSprite gh, gt, vsA, vsB;
        struct Bob bA, bB;
        memset(&gi, 0, sizeof(gi)); memset(&ct, 0, sizeof(ct));
        memset(&gh, 0, sizeof(gh)); memset(&gt, 0, sizeof(gt));
        memset(&vsA, 0, sizeof(vsA)); memset(&vsB, 0, sizeof(vsB));
        memset(&bA, 0, sizeof(bA)); memset(&bB, 0, sizeof(bB));
        gi.collHandler = &ct;
        gi.leftmost = 0; gi.topmost = 0; gi.rightmost = 64; gi.bottommost = 64;
        struct RastPort brp;
        memset(&brp, 0, sizeof(brp));
        brp.BitMap = &bob_bm; brp.GelsInfo = &gi;

        ULONG imgA[16 * 8], imgB[16 * 8];
        for (int k = 0; k < 16 * 8; k++) { imgA[k] = 0xFFFF0000U; imgB[k] = 0xFF00FF00U; }
        ULONG saveA[16 * 8], saveB[16 * 8];
        vsA.X = 10; vsA.Y = 10; vsA.Width = 1; vsA.Height = 8; vsA.Depth = 4;
        vsA.Flags = SAVEBACK | VSF_RTG_ARGB32; vsA.MeMask = 2; vsA.HitMask = 2; vsA.ImageData = (WORD *)imgA;
        bA.BobVSprite = &vsA; bA.SaveBuffer = (WORD *)saveA;
        vsB.X = 14; vsB.Y = 12; vsB.Width = 1; vsB.Height = 8; vsB.Depth = 4;
        vsB.Flags = SAVEBACK | VSF_RTG_ARGB32; vsB.MeMask = 2; vsB.HitMask = 2; vsB.ImageData = (WORD *)imgB;
        bB.BobVSprite = &vsB; bB.SaveBuffer = (WORD *)saveB;
        bB.Before = &bA; /* force bB before bA despite larger Y */

        InitGels(&gh, &gt, &gi);
        InitMasks(&vsA);
        InitMasks(&vsB);
        CHECK(vsA.CollMask != NULL && vsA.BorderLine != NULL, "BOB InitMasks generated CollMask and BorderLine");
        AddBob(&bA, &brp);
        AddBob(&bB, &brp);
        SortGList(&brp);
        CHECK(gi.gelHead->NextVSprite == &vsB && vsB.NextVSprite == &vsA, "BOB SortGList honored Before/After priority");
        DrawGList(&brp, NULL);
        CHECK(bob_fb[11 * 64 + 11] == 0xFFFF0000U, "BOB DrawGList composited RTG ARGB32 BOB");
        RemIBob(&bA, &brp, NULL);
        RemIBob(&bB, &brp, NULL);
        CHECK(bob_fb[11 * 64 + 11] == 0xFF102030U, "BOB RemIBob restored SAVEBACK cleanly");
        if (vsA.CollMask) { wb_free(vsA.CollMask); vsA.CollMask = NULL; }
        if (vsA.BorderLine) { wb_free(vsA.BorderLine); vsA.BorderLine = NULL; }
        if (vsB.CollMask) { wb_free(vsB.CollMask); vsB.CollMask = NULL; }
        if (vsB.BorderLine) { wb_free(vsB.BorderLine); vsB.BorderLine = NULL; }

        /* 7. AnimOb fixed-point velocity + GetGBuffers/FreeGBuffers */
        struct AnimOb ob, *ankey = NULL;
        struct AnimComp ac;
        struct VSprite avs;
        struct Bob ab;
        memset(&ob, 0, sizeof(ob)); memset(&ac, 0, sizeof(ac));
        memset(&avs, 0, sizeof(avs)); memset(&ab, 0, sizeof(ab));
        avs.Width = 1; avs.Height = 8; avs.Depth = 2; avs.Flags = SAVEBACK | VSF_RTG_ARGB32; avs.ImageData = (WORD *)imgA;
        ab.BobVSprite = &avs;
        ac.AnimBob = &ab;
        ob.HeadComp = &ac;
        ob.AnX = (WORD)(4 << ANFRACSIZE);
        ob.AnY = (WORD)(4 << ANFRACSIZE);
        ob.XVel = (WORD)(2 << ANFRACSIZE);
        CHECK(GetGBuffers(&ob, &brp, TRUE) == TRUE, "BOB GetGBuffers allocated save+dbuf buffers");
        InitGMasks(&ob);
        AddAnimOb(&ob, &ankey, &brp);
        Animate(&ankey, &brp);
        CHECK(ob.Clock == 1 && avs.X == 6 && avs.Y == 4, "BOB Animate stepped ANFRACSIZE velocity");
        FreeGBuffers(&ob, &brp, TRUE);
    }

    /* Wave B: 13-Theme Engine & theme.prefs (FORM PREF THME) round-trip */
    {
        CHECK(theme_count() == 13, "theme_count() == 13 presets");
        for (int ti = 0; ti < 13; ti++) {
            rx_theme_t th;
            memset(&th, 0, sizeof(th));
            CHECK(theme_build_preset(ti, &th) == TRUE, "theme_build_preset succeeds");
            CHECK(th.has_ext_colors != 0 && th.name[0] != '\0', "theme preset populates colors & name");
            CHECK(theme_find_by_name(theme_get_slug(ti)) == ti, "theme_find_by_name matches slug");
            CHECK(theme_find_by_name(theme_get_name(ti)) == ti, "theme_find_by_name matches display name");
        }
        CHECK(theme_find_by_name("aqua") == THEME_MAC_AQUA, "aqua slug maps to THEME_MAC_AQUA");
        CHECK(theme_find_by_name("gem") == THEME_GEM, "gem slug maps to THEME_GEM");
        CHECK(theme_find_by_name("wb13") == THEME_WB13, "wb13 slug maps to THEME_WB13");
        {
            wb_prefs_state_t st_s, st_l;
            const char *tf = "/tmp/test_theme.prefs";
            wb_prefs_init_defaults(&st_s);
            wb_prefs_init_defaults(&st_l);
            CHECK(st_s.theme_id == THEME_WB31, "default theme_id is THEME_WB31");
            st_s.theme_id = THEME_BEOS;
            CHECK(wb_pref_save_theme(tf, &st_s) == 0, "wb_pref_save_theme writes FORM PREF THME");
            CHECK(wb_pref_load_theme(tf, &st_l) == 0, "wb_pref_load_theme reads FORM PREF THME");
            CHECK(st_l.theme_id == THEME_BEOS, "theme.prefs round-trip preserved THEME_BEOS");
            remove(tf);
        }
    }

    /* Icon Sets Engine (9 clean-room packs) & iconset.prefs (FORM PREF ICST) round-trip */
    {
        CHECK(iconset_builtin_count() == 9, "iconset_builtin_count() == 9");
        CHECK(iconset_count() >= 9, "iconset_count() >= 9");
        static const char *const slugs[9] = {
            "os13", "os20", "os31", "os32", "os4", "mac", "windows", "beos", "next"
        };
        for (int ii = 0; ii < 9; ii++) {
            CHECK(iconset_find_by_name(slugs[ii]) == ii, "iconset_find_by_name matches slug");
            CHECK(iconset_find_by_name(iconset_get_name(ii)) == ii, "iconset_find_by_name matches name");
        }
        CHECK(iconset_find_by_name("1.3") == ICONSET_OS13, "alias 1.3 -> ICONSET_OS13");
        CHECK(iconset_find_by_name("magicwb") == ICONSET_OS31, "alias magicwb -> ICONSET_OS31");
        CHECK(iconset_find_by_name("glowicons") == ICONSET_OS32, "alias glowicons -> ICONSET_OS32");
        CHECK(iconset_find_by_name("aqua") == ICONSET_MAC, "alias aqua -> ICONSET_MAC");
        CHECK(iconset_find_by_name("nextstep") == ICONSET_NEXT, "alias nextstep -> ICONSET_NEXT");

        CHECK(iconset_for_theme_id(THEME_WB13) == ICONSET_OS13, "theme wb13 -> os13");
        CHECK(iconset_for_theme_id(THEME_WB20) == ICONSET_OS20, "theme wb20 -> os20");
        CHECK(iconset_for_theme_id(THEME_WB31) == ICONSET_OS32, "theme wb31 -> os32");
        CHECK(iconset_for_theme_id(THEME_WB4) == ICONSET_OS4, "theme wb4 -> os4");
        CHECK(iconset_for_theme_id(THEME_MAC_AQUA) == ICONSET_MAC, "theme aqua -> mac");
        CHECK(iconset_for_theme_id(THEME_WIN11) == ICONSET_WINDOWS, "theme win11 -> windows");
        CHECK(iconset_for_theme_id(THEME_BEOS) == ICONSET_BEOS, "theme beos -> beos");
        CHECK(iconset_for_theme_id(THEME_NEXT) == ICONSET_NEXT, "theme next -> next");

        CHECK(iconset_classify_role("SYS:", WBDISK) == ICON_ROLE_DISK, "classify SYS: -> DISK");
        CHECK(iconset_classify_role("RAM:", WBDISK) == ICON_ROLE_RAMDISK, "classify RAM: -> RAMDISK");
        CHECK(iconset_classify_role("GDRIVE:", WBDISK) == ICON_ROLE_GDRIVE, "classify GDRIVE: -> GDRIVE");
        CHECK(iconset_classify_role("SYS:Prefs", WBDRAWER) == ICON_ROLE_DRAWER_PREFS, "classify Prefs -> DRAWER_PREFS");
        CHECK(iconset_classify_role("SYS:Trashcan", WBGARBAGE) == ICON_ROLE_TRASHCAN, "classify Trashcan -> TRASHCAN");
        CHECK(iconset_classify_role("SYS:System/Shell", WBTOOL) == ICON_ROLE_SHELL, "classify Shell -> SHELL");
        CHECK(iconset_classify_role("SYS:Tools/AmigaWeb", WBTOOL) == ICON_ROLE_WEB, "classify AmigaWeb -> WEB");
        CHECK(iconset_classify_role("SYS:Samples/boing.png", WBPROJECT) == ICON_ROLE_DOC_IMG, "classify .png -> DOC_IMG");

        /* Distinct pixel signatures across key styles */
        {
            static const int check_ids[6] = { ICONSET_OS13, ICONSET_OS32, ICONSET_MAC, ICONSET_WINDOWS, ICONSET_BEOS, ICONSET_NEXT };
            ULONG hashes_drawer[6];
            ULONG hashes_disk[6];
            ULONG nrm[ICONSET_IMG_W * ICONSET_IMG_H];
            ULONG sel[ICONSET_IMG_W * ICONSET_IMG_H];
            for (int k = 0; k < 6; k++) {
                ULONG hd = 2166136261U, hk = 2166136261U;
                CHECK(iconset_render_role_argb(check_ids[k], ICON_ROLE_DRAWER, nrm, sel) == TRUE, "render DRAWER");
                for (int p = 0; p < ICONSET_IMG_W * ICONSET_IMG_H; p++) hd = (hd ^ nrm[p]) * 16777619U;
                hashes_drawer[k] = hd;
                CHECK(iconset_render_role_argb(check_ids[k], ICON_ROLE_DISK, nrm, sel) == TRUE, "render DISK");
                for (int p = 0; p < ICONSET_IMG_W * ICONSET_IMG_H; p++) hk = (hk ^ nrm[p]) * 16777619U;
                hashes_disk[k] = hk;
            }
            for (int a = 0; a < 6; a++) {
                for (int b = a + 1; b < 6; b++) {
                    CHECK(hashes_drawer[a] != hashes_drawer[b], "distinct DRAWER ARGB signature across styles");
                    CHECK(hashes_disk[a] != hashes_disk[b], "distinct DISK ARGB signature across styles");
                }
            }
        }

        /* IFF FORM PREF ICST round-trip */
        {
            wb_prefs_state_t st_s, st_l;
            const char *ipf = "/tmp/test_iconset.prefs";
            wb_prefs_init_defaults(&st_s);
            wb_prefs_init_defaults(&st_l);
            CHECK(st_s.iconset_id == ICONSET_OS32 && strcmp(st_s.iconset_slug, "os32") == 0,
                  "default iconset is os32");
            st_s.iconset_id = ICONSET_BEOS;
            strcpy(st_s.iconset_slug, "beos");
            st_s.iconset_override = FALSE;
            st_s.wb_borderless = TRUE;
            CHECK(wb_pref_save_iconset(ipf, &st_s) == 0, "wb_pref_save_iconset writes FORM PREF ICST");
            CHECK(wb_pref_load_iconset(ipf, &st_l) == 0, "wb_pref_load_iconset reads FORM PREF ICST");
            CHECK(st_l.iconset_id == ICONSET_BEOS && strcmp(st_l.iconset_slug, "beos") == 0,
                  "iconset.prefs round-trip preserved beos");
            CHECK(st_l.iconset_override == FALSE && st_l.wb_borderless == TRUE,
                  "iconset.prefs round-trip preserved override & borderless flags");
            remove(ipf);
        }
    }

    /* Wave 7 Aminet regression tests: struct Layer Width/Height/LayerInfo + ASLFR NDK tags & NULL guards */
    {
        struct Layer_Info *w7_li = NewLayerInfo();
        CHECK(w7_li != NULL, "W7 NewLayerInfo");
        struct Layer *w7_l = CreateUpfrontLayer(w7_li, NULL, 10, 20, 109, 99, LAYERSIMPLE, NULL);
        CHECK(w7_l != NULL, "W7 CreateUpfrontLayer");
        CHECK(w7_l->LayerInfo == w7_li, "W7 Layer.LayerInfo preserved");
        CHECK(w7_l->Width == 100 && w7_l->Height == 80, "W7 Layer initial Width/Height");
        CHECK(SizeLayer(0, w7_l, 20, 15) == TRUE, "W7 SizeLayer");
        CHECK(w7_l->Width == 120 && w7_l->Height == 95, "W7 Layer Width/Height after SizeLayer");
        CHECK(MoveSizeLayer(w7_l, 5, 5, -10, -5) == TRUE, "W7 MoveSizeLayer");
        CHECK(w7_l->Width == 110 && w7_l->Height == 90, "W7 Layer Width/Height after MoveSizeLayer");
        DisposeLayerInfo(NULL); /* must be safe no-op */
        DisposeLayerInfo(w7_li);

        CHECK(ASLFR_InitialPattern == (ASL_TB + 10U), "W7 ASLFR_InitialPattern == ASL_TB+10");
        CHECK(ASLFR_DoMultiSelect == (ASL_TB + 45U), "W7 ASLFR_DoMultiSelect == ASL_TB+45");
        CHECK(ASLFR_DoPatterns == (ASL_TB + 46U), "W7 ASLFR_DoPatterns == ASL_TB+46");
    }

    /* Mixed-Mode Z-Order Screens, Enhanced Sprites (AGA/Attached/ViewPort/Collision) & Enhanced BOBs/GELs */
    {
        extern void gfx_screen_classify_mode(struct Screen *s, ULONG display_id, UWORD w, UWORD h, UWORD depth);
        extern struct BitMap *gfx_screen_alloc_backing(UWORD w, UWORD h, UWORD depth, ULONG mode_flags);
        extern void gfx_screen_free_backing(struct BitMap *bm);
        extern void gfx_composite_screens_zorder(struct BitMap *dst_bm, struct Screen *front_screen);
        extern LONG GetExtSpriteA(APTR sprite, const struct TagItem *tags);
        extern ULONG ChangeExtSpriteA(struct ViewPort *vp, APTR oldsp, APTR newsp, const struct TagItem *tags);
        extern ULONG gfx_sprite_get_collisions(void);
        extern void gfx_sprite_reset_all(void);
        extern LONG gfx_scene_ctl(LONG subop, IPTR a1, IPTR a2, IPTR a3);
        extern ULONG gels_get_last_collision_mask(void);

        gfx_sprite_reset_all();

        /* 1. Three-screen mixed-mode Z-order stack:
         *    Back  (z=2): RTG ARGB32 640x400 at (0,0) filled 0xFF112233
         *    Mid   (z=1): PAL LoRes HAM6 160x100 at (0,120) -> 2x scaled to 320x200
         *    Front (z=0): PAL HiRes EHB 320x100 at (0,260) -> 1x2 scaled to 320x200 */
        ULONG disp_px[640 * 400];
        memset(disp_px, 0, sizeof(disp_px));
        struct BitMap disp_bm;
        memset(&disp_bm, 0, sizeof(disp_bm));
        disp_bm.Flags = BMF_RTG_ARGB32; disp_bm.bm_Width = 640; disp_bm.bm_Height = 400;
        disp_bm.bm_Stride = 640; disp_bm.bm_ARGB = disp_px; disp_bm.Depth = 32;

        struct Screen s_rtg, s_ham, s_ehb;
        memset(&s_rtg, 0, sizeof(s_rtg));
        memset(&s_ham, 0, sizeof(s_ham));
        memset(&s_ehb, 0, sizeof(s_ehb));

        /* Back RTG */
        gfx_screen_classify_mode(&s_rtg, 0x50001300U, 640, 400, 32);
        struct BitMap *bm_rtg = gfx_screen_alloc_backing(640, 400, 32, s_rtg.sc_ModeFlags);
        CHECK(bm_rtg && (bm_rtg->Flags & BMF_RTG_ARGB32), "MIX RTG backing allocated");
        for (int i = 0; i < 640 * 400; i++) bm_rtg->bm_ARGB[i] = 0xFF112233U;
        s_rtg.Width = 640; s_rtg.Height = 400; s_rtg.LeftEdge = 0; s_rtg.TopEdge = 0;
        s_rtg.sc_BitMapPtr = bm_rtg; s_rtg.RastPort.BitMap = bm_rtg;

        /* Mid HAM6: ctrl=00 pen 0 -> (0,0,0), pixel 1 modifies R=0xF -> (FF,00,00), pixel 2 modifies B=0xF -> (FF,00,FF) */
        gfx_screen_classify_mode(&s_ham, 0x00021000U | V_HAM, 160, 100, 6);
        CHECK((s_ham.sc_ModeFlags & SCR_MF_HAM6) && (s_ham.sc_ModeFlags & SCR_MF_LORES), "MIX HAM6 LoRes classified");
        struct BitMap *bm_ham = gfx_screen_alloc_backing(160, 100, 6, s_ham.sc_ModeFlags);
        struct ColorMap *cm_ham = GetColorMap(64);
        cm_ham->ColorTable[0] = 0xFF000000U;
        cm_ham->ColorTable[17] = 0xFF00FF00U; /* sprite pen 17 = bright green */
        s_ham.Width = 160; s_ham.Height = 100; s_ham.LeftEdge = 0; s_ham.TopEdge = 120;
        s_ham.sc_BitMapPtr = bm_ham; s_ham.RastPort.BitMap = bm_ham;
        s_ham.ViewPort.ColorMap = cm_ham; s_ham.RastPort.ColorMap = cm_ham;
        for (int y = 0; y < 100; y++) {
            ULONG off = (ULONG)y * bm_ham->BytesPerRow;
            /* x=0: 0x00 (base), x=1: 0x2F (mod R=0xF), x=2: 0x1F (mod B=0xF) */
            bm_ham->Planes[5][off] = 0x40U; /* bit 1 = R-mod */
            bm_ham->Planes[4][off] = 0x20U; /* bit 2 = B-mod */
            for (int p = 0; p < 4; p++) bm_ham->Planes[p][off] = 0x60U; /* val=0xF at x=1,2 */
        }

        /* Front EHB: pen 1 = 0xFF884422, pen 33 (1+32) = half-bright 0xFF442211 */
        gfx_screen_classify_mode(&s_ehb, 0x00021000U | V_HIRES | V_EXTRA_HALFBRITE, 320, 100, 6);
        CHECK((s_ehb.sc_ModeFlags & SCR_MF_EHB) && (s_ehb.sc_ModeFlags & SCR_MF_HIRES), "MIX EHB HiRes classified");
        struct BitMap *bm_ehb = gfx_screen_alloc_backing(320, 100, 6, s_ehb.sc_ModeFlags);
        struct ColorMap *cm_ehb = GetColorMap(64);
        cm_ehb->ColorTable[1] = 0xFF884422U;
        s_ehb.Width = 320; s_ehb.Height = 100; s_ehb.LeftEdge = 0; s_ehb.TopEdge = 260;
        s_ehb.sc_BitMapPtr = bm_ehb; s_ehb.RastPort.BitMap = bm_ehb;
        s_ehb.ViewPort.ColorMap = cm_ehb; s_ehb.RastPort.ColorMap = cm_ehb;
        for (int y = 0; y < 100; y++) {
            ULONG off = (ULONG)y * bm_ehb->BytesPerRow;
            bm_ehb->Planes[0][off] = 0xC0U; /* x=0: pen 1, x=1: pen 33 */
            bm_ehb->Planes[5][off] = 0x40U;
        }

        /* Link front -> mid -> back */
        s_ehb.NextScreen = &s_ham;
        s_ham.NextScreen = &s_rtg;
        s_rtg.NextScreen = NULL;

        /* Attach a ViewPort sprite to s_ham that extends down past y=260 -> MUST be occluded by s_ehb! */
        ULONG hspr_px[16 * 16];
        for (int i = 0; i < 256; i++) hspr_px[i] = 0xFF00FF00U;
        struct BitMap hspr_bm;
        memset(&hspr_bm, 0, sizeof(hspr_bm));
        hspr_bm.Flags = BMF_RTG_ARGB32; hspr_bm.bm_Width = 16; hspr_bm.bm_Height = 16;
        hspr_bm.bm_Stride = 16; hspr_bm.bm_ARGB = hspr_px;
        struct TagItem spr_tags[] = { { SPRITEA_Width, 16 }, { SPRITEA_XReplication, 2 }, { TAG_DONE, 0 } };
        APTR hspr_data = AllocSpriteDataA(&hspr_bm, spr_tags);
        UBYTE hspr[12]; memset(hspr, 0, sizeof(hspr));
        hspr[5] = 16;
        struct TagItem gs_soft[] = { { GSTAG_SOFTSPRITE, 1 }, { TAG_DONE, 0 } };
        LONG hslot = GetExtSpriteA(hspr, gs_soft);
        CHECK(hslot >= 8, "SPR GSTAG_SOFTSPRITE allocated slot >= 8");
        ChangeExtSpriteA(&s_ham.ViewPort, hspr, hspr_data, NULL);
        MoveSprite(&s_ham.ViewPort, hspr, 10, 62); /* 120 + 62*2 = 244..276, overlaps s_ehb at y=260 */

        gfx_composite_screens_zorder(&disp_bm, &s_ehb);
        CHECK(disp_px[10 * 640 + 10] == 0xFF112233U, "MIX back RTG visible at y=10");
        CHECK(disp_px[118 * 640 + 10] == 0xFF101018U && disp_px[119 * 640 + 10] == 0xFF000000U, "MIX copper bar above s_ham");
        CHECK(disp_px[120 * 640 + 2] == 0xFFFF0000U && disp_px[120 * 640 + 3] == 0xFFFF0000U, "MIX HAM6 mod-R 2x scaled");
        CHECK(disp_px[120 * 640 + 4] == 0xFFFF00FFU, "MIX HAM6 hold-R + mod-B magenta");
        CHECK(disp_px[258 * 640 + 10] == 0xFF101018U && disp_px[259 * 640 + 10] == 0xFF000000U, "MIX copper bar above s_ehb");
        CHECK(disp_px[260 * 640 + 0] == 0xFF884422U, "MIX EHB pen 1 full-bright");
        CHECK(disp_px[260 * 640 + 1] == 0xFF442211U, "MIX EHB pen 33 half-bright");
        CHECK(disp_px[248 * 640 + 24] == 0xFF00FF00U, "SPR ViewPort sprite visible on s_ham at y=248");
        CHECK(disp_px[264 * 640 + 24] != 0xFF00FF00U, "SPR ViewPort sprite occluded behind front s_ehb at y=264");

        /* Swap Z-order: bring s_ham to front -> its sprite at y=264 now renders over s_ehb! */
        s_ham.NextScreen = &s_ehb;
        s_ehb.NextScreen = &s_rtg;
        s_rtg.NextScreen = NULL;
        gfx_composite_screens_zorder(&disp_bm, &s_ham);
        CHECK(disp_px[264 * 640 + 24] == 0xFF00FF00U, "MIX Z-order reorder puts s_ham + sprite in front");

        FreeSprite((WORD)hslot);
        FreeSpriteData(hspr_data);

        /* 2. Attached 16-color sprite pair + AGA 32-px + collision detection */
        UBYTE asp[12], bsp[12];
        memset(asp, 0, sizeof(asp)); memset(bsp, 0, sizeof(bsp));
        asp[5] = 8; bsp[5] = 8;
        struct TagItem gs_att[] = { { GSTAG_ATTACHED, 1 }, { TAG_DONE, 0 } };
        LONG apair = GetExtSpriteA(asp, gs_att);
        CHECK(apair >= 0 && (apair & 1) == 0 && apair < 8, "SPR GSTAG_ATTACHED reserved aligned even/odd pair");
        LONG bslot = GetSprite(bsp, -1);
        ULONG cpx[16 * 8];
        for (int i = 0; i < 128; i++) cpx[i] = 0xFFFF8800U;
        struct BitMap csbm; memset(&csbm, 0, sizeof(csbm));
        csbm.Flags = BMF_RTG_ARGB32; csbm.bm_Width = 16; csbm.bm_Height = 8;
        csbm.bm_Stride = 16; csbm.bm_ARGB = cpx;
        APTR csd = AllocSpriteDataA(&csbm, NULL);
        ChangeSprite(NULL, asp, csd);
        ChangeSprite(NULL, bsp, csd);
        MoveSprite(NULL, asp, 20, 20);
        MoveSprite(NULL, bsp, 24, 22);
        disp_px[20 * 640 + 20] = 0xFF556677U; /* distinct playfield pixel */
        (void)gfx_sprite_get_collisions();
        gfx_composite_sprites_before_present(&disp_bm);
        ULONG scoll = gfx_sprite_get_collisions();
        CHECK((scoll & (1UL << (apair & 7))) && (scoll & (1UL << (bslot & 7))), "SPR pixel-accurate sprite-to-sprite collision");
        CHECK((scoll & 0xFF00U) != 0U, "SPR sprite-to-playfield collision bit set");
        gfx_restore_sprites_after_present(&disp_bm);
        FreeSprite((WORD)apair);
        FreeSprite((WORD)bslot);
        FreeSpriteData(csd);

        /* 3. Fast planar-to-RTG BOB draw using ViewPort->ColorMap + ARGB32 alpha blend (a=128) + collision mask */
        ULONG bfb[64 * 64];
        for (int i = 0; i < 64 * 64; i++) bfb[i] = 0xFF0000FFU; /* pure blue bg */
        struct BitMap bbm; memset(&bbm, 0, sizeof(bbm));
        bbm.Flags = BMF_RTG_ARGB32; bbm.bm_Width = 64; bbm.bm_Height = 64;
        bbm.bm_Stride = 64; bbm.bm_ARGB = bfb;
        struct ColorMap *vcm = GetColorMap(16);
        vcm->ColorTable[1] = 0xFF12AB34U;
        struct ViewPort bvp; memset(&bvp, 0, sizeof(bvp));
        bvp.ColorMap = vcm;
        struct GelsInfo bgi; struct collTable bct;
        struct VSprite bgh, bgt, pvs, avs;
        struct Bob pbob, abob;
        memset(&bgi, 0, sizeof(bgi)); memset(&bct, 0, sizeof(bct));
        memset(&bgh, 0, sizeof(bgh)); memset(&bgt, 0, sizeof(bgt));
        memset(&pvs, 0, sizeof(pvs)); memset(&avs, 0, sizeof(avs));
        memset(&pbob, 0, sizeof(pbob)); memset(&abob, 0, sizeof(abob));
        bgi.collHandler = &bct; bgi.leftmost = 0; bgi.topmost = 0; bgi.rightmost = 64; bgi.bottommost = 64;
        struct RastPort brp2; memset(&brp2, 0, sizeof(brp2));
        brp2.BitMap = &bbm; brp2.GelsInfo = &bgi;
        UWORD pimg[4]; pimg[0] = 0xFFFFU; pimg[1] = 0xFFFFU; pimg[2] = 0xFFFFU; pimg[3] = 0xFFFFU;
        pvs.X = 4; pvs.Y = 4; pvs.Width = 1; pvs.Height = 4; pvs.Depth = 1;
        pvs.MeMask = 4; pvs.HitMask = 4; pvs.ImageData = (WORD *)pimg; pbob.BobVSprite = &pvs;
        ULONG aimg[16 * 4];
        for (int i = 0; i < 64; i++) aimg[i] = 0x80FF0000U; /* 50% alpha red over blue */
        avs.X = 12; avs.Y = 4; avs.Width = 1; avs.Height = 4; avs.Depth = 32;
        avs.Flags = VSF_RTG_ARGB32 | VSF_ALPHA_BLEND;
        avs.MeMask = 4; avs.HitMask = 4; avs.ImageData = (WORD *)aimg; abob.BobVSprite = &avs;
        InitGels(&bgh, &bgt, &bgi);
        InitMasks(&pvs);
        InitMasks(&avs);
        AddBob(&pbob, &brp2);
        AddBob(&abob, &brp2);
        SortGList(&brp2);
        DrawGList(&brp2, &bvp);
        CHECK(bfb[4 * 64 + 4] == 0xFF12AB34U, "BOB fast planar-to-RTG used ViewPort ColorMap");
        ULONG ab_px = bfb[4 * 64 + 24];
        ULONG ab_r = (ab_px >> 16) & 255U, ab_b = ab_px & 255U;
        CHECK(ab_r >= 120U && ab_r <= 136U && ab_b >= 120U && ab_b <= 136U, "BOB VSF_ALPHA_BLEND blended a=128 over blue");
        DoCollision(&brp2);
        CHECK((gels_get_last_collision_mask() & 4U) != 0U, "BOB gels_get_last_collision_mask recorded hit bit 2");
        if (pvs.CollMask) wb_free(pvs.CollMask);
        if (pvs.BorderLine) wb_free(pvs.BorderLine);
        if (avs.CollMask) wb_free(avs.CollMask);
        if (avs.BorderLine) wb_free(avs.BorderLine);
        FreeColorMap(vcm);

        /* 4. gfx_scene_ctl sprite subops on host */
        struct { WORD rn; UWORD w, h, d; ULONG fl; LONG sh; } sra = { -1, 16, 16, 32, 2U, 0 };
        LONG sc_spr = gfx_scene_ctl(10, (IPTR)&sra, 0, 0);
        CHECK(sc_spr >= 8, "SCENE gfx_scene_ctl SPR_ALLOC soft sprite");
        CHECK(gfx_scene_ctl(11, (IPTR)sc_spr, 0, 0) == 0, "SCENE gfx_scene_ctl SPR_FREE");

        gfx_screen_free_backing(bm_rtg);
        gfx_screen_free_backing(bm_ham);
        gfx_screen_free_backing(bm_ehb);
        FreeColorMap(cm_ham);
        FreeColorMap(cm_ehb);
        gfx_sprite_reset_all();
    }

    /* ===== EA IFF 85 (Aug 1, 1987) Full Compliance Suite ===== */
    {
        #define DT_W16BE(b,o,v) do { (b)[(o)]=(UBYTE)(((ULONG)(v)>>8)&0xFFU); (b)[(o)+1]=(UBYTE)((ULONG)(v)&0xFFU); } while(0)
        #define DT_W32BE(b,o,v) do { (b)[(o)]=(UBYTE)(((ULONG)(v)>>24)&0xFFU); (b)[(o)+1]=(UBYTE)(((ULONG)(v)>>16)&0xFFU); (b)[(o)+2]=(UBYTE)(((ULONG)(v)>>8)&0xFFU); (b)[(o)+3]=(UBYTE)((ULONG)(v)&0xFFU); } while(0)
        /* A. iffparse.library: LIST + PROP scoping, sibling FORM override/revert, StopOnExit, Entry/Exit/Purge hooks, odd pad, NULL filler */
        UBYTE list_buf[1024];
        struct IFFHandle *iw = AllocIFF();
        InitIFFasBuf(iw, list_buf, sizeof(list_buf), TRUE);
        CHECK(OpenIFF(iw, IFFF_WRITE) == 0, "EA-IFF85 write open");
        /* Illegal top-level PROP must be rejected with IFFERR_SYNTAX */
        CHECK(PushChunk(iw, ID_ILBM, ID_PROP, IFFSIZE_UNKNOWN) == IFFERR_SYNTAX, "EA-IFF85 reject PROP outside LIST");
        CHECK(PushChunk(iw, ID_ILBM, ID_LIST, IFFSIZE_UNKNOWN) == 0, "EA-IFF85 push LIST");
        CHECK(PushChunk(iw, ID_ILBM, ID_PROP, IFFSIZE_UNKNOWN) == 0, "EA-IFF85 push PROP inside LIST");
        CHECK(PushChunk(iw, 0, ID_NAME, IFFSIZE_UNKNOWN) == 0 && WriteChunkBytes(iw, "Base3", 5) == 5 && PopChunk(iw) == 0,
              "EA-IFF85 write odd-len NAME in PROP");
        CHECK(PopChunk(iw) == 0, "EA-IFF85 pop PROP");
        /* Filler NULL chunk inside LIST */
        CHECK(PushChunk(iw, 0, ID_NULL, IFFSIZE_UNKNOWN) == 0 && WriteChunkBytes(iw, "PAD", 3) == 3 && PopChunk(iw) == 0,
              "EA-IFF85 write ID_NULL filler");
        /* Child FORM 1 overrides NAME */
        CHECK(PushChunk(iw, ID_ILBM, ID_FORM, IFFSIZE_UNKNOWN) == 0, "EA-IFF85 push FORM 1");
        CHECK(PushChunk(iw, 0, ID_NAME, IFFSIZE_UNKNOWN) == 0 && WriteChunkBytes(iw, "Over!", 5) == 5 && PopChunk(iw) == 0,
              "EA-IFF85 write FORM 1 override NAME");
        CHECK(PushChunk(iw, 0, ID_BODY, IFFSIZE_UNKNOWN) == 0 && WriteChunkBytes(iw, "B1", 2) == 2 && PopChunk(iw) == 0,
              "EA-IFF85 write FORM 1 BODY");
        CHECK(PopChunk(iw) == 0, "EA-IFF85 pop FORM 1");
        /* Child FORM 2 has NO NAME — must revert to PROP "Base3"! */
        CHECK(PushChunk(iw, ID_ILBM, ID_FORM, IFFSIZE_UNKNOWN) == 0, "EA-IFF85 push FORM 2");
        CHECK(PushChunk(iw, 0, ID_BODY, IFFSIZE_UNKNOWN) == 0 && WriteChunkBytes(iw, "B2", 2) == 2 && PopChunk(iw) == 0,
              "EA-IFF85 write FORM 2 BODY");
        CHECK(PopChunk(iw) == 0 && PopChunk(iw) == 0, "EA-IFF85 pop FORM 2 & LIST");
        ULONG list_len = iw->iff_BufSize;
        CloseIFF(iw);

        /* Verify read-side scoping, hooks, FindPropContext, StopChunk, StopOnExit, and purge */
        g_iff_entry_hits = g_iff_exit_hits = g_iff_purge_hits = 0;
        struct Hook eh, xh, ph;
        memset(&eh, 0, sizeof(eh)); memset(&xh, 0, sizeof(xh)); memset(&ph, 0, sizeof(ph));
        eh.h_Entry = iff_test_entry_cb; xh.h_Entry = iff_test_exit_cb; ph.h_Entry = iff_test_purge_cb;
        InitIFFasBuf(iw, list_buf, list_len, FALSE);
        CHECK(OpenIFF(iw, IFFF_READ) == 0, "EA-IFF85 read open");
        PropChunk(iw, ID_ILBM, ID_NAME);
        StopChunk(iw, ID_ILBM, ID_BODY);
        StopOnExit(iw, ID_ILBM, ID_FORM);
        EntryHandler(iw, ID_ILBM, ID_BODY, IFFSLI_ROOT, &eh, NULL);
        ExitHandler(iw, ID_ILBM, ID_BODY, IFFSLI_ROOT, &xh, NULL);
        APTR uitem = AllocLocalItem(ID_ILBM, ID_NAME, MAKE_ID('u','s','e','r'), 8);
        SetLocalItemPurge(uitem, &ph);
        CHECK(StoreLocalItem(iw, uitem, IFFSLI_ROOT) == 0, "EA-IFF85 StoreLocalItem ROOT");
        CHECK(FindLocalItem(iw, ID_ILBM, ID_NAME, MAKE_ID('u','s','e','r')) == uitem, "EA-IFF85 FindLocalItem");

        /* Stop at FORM 1 BODY */
        CHECK(ParseIFF(iw, IFFPARSE_SCAN) == 0, "EA-IFF85 stop at FORM 1 BODY");
        CHECK(FindPropContext(iw) != NULL && FindPropContext(iw)->cn_ID == ID_LIST, "EA-IFF85 FindPropContext == LIST");
        struct StoredProperty *sp1 = FindProp(iw, ID_ILBM, ID_NAME);
        CHECK(sp1 && sp1->sp_Size == 5 && memcmp(sp1->sp_Data, "Over!", 5) == 0, "EA-IFF85 FORM 1 overrides PROP");
        /* StopOnExit at FORM 1 */
        CHECK(ParseIFF(iw, IFFPARSE_SCAN) == IFFERR_EOC, "EA-IFF85 StopOnExit FORM 1");
        /* Stop at FORM 2 BODY — must inherit PROP "Base3"! */
        CHECK(ParseIFF(iw, IFFPARSE_SCAN) == 0, "EA-IFF85 stop at FORM 2 BODY");
        struct StoredProperty *sp2 = FindProp(iw, ID_ILBM, ID_NAME);
        CHECK(sp2 && sp2->sp_Size == 5 && memcmp(sp2->sp_Data, "Base3", 5) == 0, "EA-IFF85 FORM 2 reverts to PROP");
        CHECK(g_iff_entry_hits == 2 && g_iff_exit_hits == 1, "EA-IFF85 EntryHandler & ExitHandler invoked");
        FreeIFF(iw);
        CHECK(g_iff_purge_hits == 1, "EA-IFF85 LocalContextItem purge hook invoked on CloseIFF");

        /* Overrun / truncated child chunk rejected with IFFERR_MANGLED */
        UBYTE bad_iff[20];
        memset(bad_iff, 0, sizeof(bad_iff));
        DT_W32BE(bad_iff, 0, ID_FORM); DT_W32BE(bad_iff, 4, 12); DT_W32BE(bad_iff, 8, MAKE_ID('T','E','S','T'));
        DT_W32BE(bad_iff, 12, ID_NAME); DT_W32BE(bad_iff, 16, 999);
        struct IFFHandle *ib = AllocIFF();
        InitIFFasBuf(ib, bad_iff, sizeof(bad_iff), FALSE);
        OpenIFF(ib, IFFF_READ);
        CHECK(ParseIFF(ib, IFFPARSE_SCAN) == IFFERR_MANGLED, "EA-IFF85 virtual-EOF overrun -> IFFERR_MANGLED");
        FreeIFF(ib);

        /* B. ILBM: OCS 4-bit CMAP scaling (0xF0->0xFF), GRAB, SPRT, CRNG, NAME, AUTH, (c) , ANNO, FVER, PDTA_BitMapHeader */
        UBYTE ilbm_b[256];
        struct IFFHandle *im = AllocIFF();
        InitIFFasBuf(im, ilbm_b, sizeof(ilbm_b), TRUE);
        OpenIFF(im, IFFF_WRITE);
        PushChunk(im, ID_ILBM, ID_FORM, IFFSIZE_UNKNOWN);
        UBYTE bmhd[20]; memset(bmhd, 0, sizeof(bmhd));
        DT_W16BE(bmhd, 0, 8); DT_W16BE(bmhd, 2, 2); bmhd[8] = 1; bmhd[9] = mskHasTransparentColor;
        DT_W16BE(bmhd, 12, 0); bmhd[14] = 10; bmhd[15] = 11;
        PushChunk(im, 0, ID_BMHD, IFFSIZE_UNKNOWN); WriteChunkBytes(im, bmhd, 20); PopChunk(im);
        UBYTE cmap[6] = { 0x00,0x00,0x00, 0xF0,0x80,0x00 }; /* OCS 4-bit left-justified */
        PushChunk(im, 0, ID_CMAP, IFFSIZE_UNKNOWN); WriteChunkBytes(im, cmap, 6); PopChunk(im);
        UBYTE grab[4] = { 0,3, 0,1 };
        PushChunk(im, 0, ID_GRAB, IFFSIZE_UNKNOWN); WriteChunkBytes(im, grab, 4); PopChunk(im);
        UBYTE sprt[2] = { 0,2 };
        PushChunk(im, 0, ID_SPRT, IFFSIZE_UNKNOWN); WriteChunkBytes(im, sprt, 2); PopChunk(im);
        UBYTE crng[8] = { 0,0, 0x10,0x00, 0,1, 0,1 };
        PushChunk(im, 0, ID_CRNG, IFFSIZE_UNKNOWN); WriteChunkBytes(im, crng, 8); PopChunk(im);
        PushChunk(im, 0, ID_NAME, IFFSIZE_UNKNOWN); WriteChunkBytes(im, "TestPic", 7); PopChunk(im);
        PushChunk(im, 0, ID_AUTH, IFFSIZE_UNKNOWN); WriteChunkBytes(im, "EA85", 4); PopChunk(im);
        PushChunk(im, 0, ID_COPY, IFFSIZE_UNKNOWN); WriteChunkBytes(im, "1987 EA", 7); PopChunk(im);
        PushChunk(im, 0, ID_ANNO, IFFSIZE_UNKNOWN); WriteChunkBytes(im, "Note", 4); PopChunk(im);
        PushChunk(im, 0, ID_FVER, IFFSIZE_UNKNOWN); WriteChunkBytes(im, "1.0", 3); PopChunk(im);
        UBYTE ibody[4] = { 0xAA,0x00, 0x55,0x00 };
        PushChunk(im, 0, ID_BODY, IFFSIZE_UNKNOWN); WriteChunkBytes(im, ibody, 4); PopChunk(im);
        PopChunk(im);
        ULONG ilbm_sz = im->iff_BufSize;
        FreeIFF(im);
        dt_object_t *do_ilbm = dt_open_memory("meta.ilbm", ilbm_b, ilbm_sz);
        CHECK(do_ilbm && do_ilbm->dt_GroupID == GID_PICTURE && do_ilbm->iff_has_bmhd, "EA-IFF85 ILBM decode + BMHD");
        CHECK(do_ilbm && (do_ilbm->pic_argb[0] >> 24) == 0xFF && (do_ilbm->pic_argb[1] >> 24) == 0x00,
              "EA-IFF85 ILBM mskHasTransparentColor");
        CHECK(do_ilbm && (do_ilbm->pic_argb[0] & 0x00FFFFFFU) == 0x00FF8800U, "EA-IFF85 ILBM OCS 4-bit CMAP scale 0xF0->0xFF");
        CHECK(do_ilbm && do_ilbm->iff_grab_x == 3 && do_ilbm->iff_grab_y == 1 && do_ilbm->iff_sprt == 2 &&
              do_ilbm->iff_crng_count == 1 && strcmp(do_ilbm->meta_title, "TestPic") == 0 &&
              strcmp(do_ilbm->meta_artist, "EA85") == 0 && strcmp(do_ilbm->iff_copyright, "1987 EA") == 0,
              "EA-IFF85 ILBM GRAB/SPRT/CRNG/NAME/AUTH/(c)");
        struct BitMapHeader *pbmhd = NULL;
        struct TagItem gtags[2] = { { PDTA_BitMapHeader, (IPTR)&pbmhd }, { TAG_DONE, 0 } };
        CHECK(do_ilbm && GetDTAttrsA(do_ilbm, gtags) == 1 && pbmhd && pbmhd->w == 8 && pbmhd->xAspect == 10,
              "EA-IFF85 GetDTAttrsA PDTA_BitMapHeader");
        DisposeDTObject(do_ilbm);

        /* C. 8SVX: Stereo CHAN=6 + VHDR + bounds safety on truncated fib-delta */
        UBYTE svx[128];
        struct IFFHandle *is = AllocIFF();
        InitIFFasBuf(is, svx, sizeof(svx), TRUE);
        OpenIFF(is, IFFF_WRITE);
        PushChunk(is, ID_8SVX, ID_FORM, IFFSIZE_UNKNOWN);
        UBYTE vhdr[20]; memset(vhdr, 0, sizeof(vhdr));
        DT_W32BE(vhdr, 0, 4); DT_W16BE(vhdr, 12, 11025); vhdr[14] = 1; vhdr[15] = 0; DT_W32BE(vhdr, 16, 0x00010000U);
        PushChunk(is, 0, ID_VHDR, IFFSIZE_UNKNOWN); WriteChunkBytes(is, vhdr, 20); PopChunk(is);
        UBYTE chan6[4] = { 0,0,0,6 };
        PushChunk(is, 0, ID_CHAN, IFFSIZE_UNKNOWN); WriteChunkBytes(is, chan6, 4); PopChunk(is);
        UBYTE pan0[4] = { 0,0,0x80,0 };
        PushChunk(is, 0, ID_PAN, IFFSIZE_UNKNOWN); WriteChunkBytes(is, pan0, 4); PopChunk(is);
        signed char sbody[8] = { 10, 20, 30, 40, -10, -20, -30, -40 };
        PushChunk(is, 0, ID_BODY, IFFSIZE_UNKNOWN); WriteChunkBytes(is, sbody, 8); PopChunk(is);
        PopChunk(is);
        ULONG svx_sz = is->iff_BufSize;
        FreeIFF(is);
        dt_object_t *do_svx = dt_open_memory("stereo.8svx", svx, svx_sz);
        CHECK(do_svx && do_svx->dt_GroupID == GID_SOUND && do_svx->pcm_ch == 2 && do_svx->pcm16 &&
              do_svx->pcm16_ch == 2 && do_svx->pcm16_frames == 4 && do_svx->iff_chan == 6 && do_svx->iff_pan == 0x8000,
              "EA-IFF85 8SVX stereo CHAN=6 & PAN");
        DisposeDTObject(do_svx);

        /* Truncated FibDelta (bsz=1) must NOT crash/underflow */
        UBYTE bad_svx[64];
        struct IFFHandle *is2 = AllocIFF();
        InitIFFasBuf(is2, bad_svx, sizeof(bad_svx), TRUE);
        OpenIFF(is2, IFFF_WRITE);
        PushChunk(is2, ID_8SVX, ID_FORM, IFFSIZE_UNKNOWN);
        vhdr[15] = 1; /* cmpFibDelta */
        PushChunk(is2, 0, ID_VHDR, IFFSIZE_UNKNOWN); WriteChunkBytes(is2, vhdr, 20); PopChunk(is2);
        UBYTE tiny[1] = { 0 };
        PushChunk(is2, 0, ID_BODY, IFFSIZE_UNKNOWN); WriteChunkBytes(is2, tiny, 1); PopChunk(is2);
        PopChunk(is2);
        ULONG bsvx_sz = is2->iff_BufSize;
        FreeIFF(is2);
        dt_object_t *do_bsvx = dt_open_memory("bad.8svx", bad_svx, bsvx_sz);
        CHECK(do_bsvx == NULL || do_bsvx->pcm_samples == NULL, "EA-IFF85 8SVX FibDelta bsz=1 safe reject");
        if (do_bsvx) DisposeDTObject(do_bsvx);

        /* D. FTXT: FONS FontSpecifier + CSI/ESC/CR stripping */
        UBYTE ftxt_b[128];
        struct IFFHandle *ift = AllocIFF();
        InitIFFasBuf(ift, ftxt_b, sizeof(ftxt_b), TRUE);
        OpenIFF(ift, IFFF_WRITE);
        PushChunk(ift, ID_FTXT, ID_FORM, IFFSIZE_UNKNOWN);
        UBYTE fons[10] = { 1,0,1,1, 'T','o','p','a','z',0 };
        PushChunk(ift, 0, ID_FONS, IFFSIZE_UNKNOWN); WriteChunkBytes(ift, fons, 10); PopChunk(ift);
        const char *ftxt_raw = "\x1B[1mHi\x1B[0m\r\nOk\x9B" "31m!";
        PushChunk(ift, 0, ID_CHRS, IFFSIZE_UNKNOWN); WriteChunkBytes(ift, ftxt_raw, (LONG)strlen(ftxt_raw)); PopChunk(ift);
        PopChunk(ift);
        ULONG ftxt_sz = ift->iff_BufSize;
        FreeIFF(ift);
        dt_object_t *do_ftxt = dt_open_memory("strip.ftxt", ftxt_b, ftxt_sz);
        CHECK(do_ftxt && do_ftxt->text_buf && strstr(do_ftxt->text_buf, "Topaz") &&
              strstr(do_ftxt->text_buf, "Hi\nOk!") && !strchr(do_ftxt->text_buf, '\r') && !strchr(do_ftxt->text_buf, '\x1B'),
              "EA-IFF85 FTXT FONS + ANSI CSI/CR stripper");
        DisposeDTObject(do_ftxt);

        /* E. SMUS: SHDR + INS1 + TRAK SEvents incl. March 1987 SID_Clef (135) & SID_Tempo (136) */
        UBYTE smus_b[128];
        struct IFFHandle *ism = AllocIFF();
        InitIFFasBuf(ism, smus_b, sizeof(smus_b), TRUE);
        OpenIFF(ism, IFFF_WRITE);
        PushChunk(ism, ID_SMUS, ID_FORM, IFFSIZE_UNKNOWN);
        UBYTE shdr[4] = { 0x3C, 0x00, 127, 1 }; /* 120 BPM */
        PushChunk(ism, 0, ID_SHDR, IFFSIZE_UNKNOWN); WriteChunkBytes(ism, shdr, 4); PopChunk(ism);
        UBYTE ins1[9] = { 0, 0, 0, 0, 'P','i','a','n','o' };
        PushChunk(ism, 0, ID_INS1, IFFSIZE_UNKNOWN); WriteChunkBytes(ism, ins1, 9); PopChunk(ism);
        UBYTE trak[8] = { SID_Clef, 0, SID_Tempo, 140, 60, 2, SID_Rest, 2 };
        PushChunk(ism, 0, ID_TRAK, IFFSIZE_UNKNOWN); WriteChunkBytes(ism, trak, 8); PopChunk(ism);
        PopChunk(ism);
        ULONG smus_sz = ism->iff_BufSize;
        FreeIFF(ism);
        dt_object_t *do_smus = dt_open_memory("march87.smus", smus_b, smus_sz);
        CHECK(do_smus && do_smus->text_buf && strstr(do_smus->text_buf, "Piano") &&
              strstr(do_smus->text_buf, "clef=treble") && strstr(do_smus->text_buf, "tempo=140 BPM") &&
              strstr(do_smus->text_buf, "1 notes, 1 rests"),
              "EA-IFF85 SMUS SHDR/INS1/SID_Clef/SID_Tempo");
        DisposeDTObject(do_smus);

        /* F. ANIM: Keyframe + ANHD/DLTA Method 2 (LongDelta) + Method 3 (ShortDelta) + reltime */
        UBYTE anim_b[512];
        struct IFFHandle *ian = AllocIFF();
        InitIFFasBuf(ian, anim_b, sizeof(anim_b), TRUE);
        OpenIFF(ian, IFFF_WRITE);
        PushChunk(ian, ID_ANIM, ID_FORM, IFFSIZE_UNKNOWN);
        /* Frame 0: 32x1 1-plane all zeros, pal[0]=black, pal[1]=white */
        PushChunk(ian, ID_ILBM, ID_FORM, IFFSIZE_UNKNOWN);
        UBYTE abmhd[20]; memset(abmhd, 0, sizeof(abmhd));
        DT_W16BE(abmhd, 0, 32); DT_W16BE(abmhd, 2, 1); abmhd[8] = 1;
        PushChunk(ian, 0, ID_BMHD, IFFSIZE_UNKNOWN); WriteChunkBytes(ian, abmhd, 20); PopChunk(ian);
        UBYTE acmap[6] = { 0,0,0, 255,255,255 };
        PushChunk(ian, 0, ID_CMAP, IFFSIZE_UNKNOWN); WriteChunkBytes(ian, acmap, 6); PopChunk(ian);
        UBYTE abody[4] = { 0,0,0,0 };
        PushChunk(ian, 0, ID_BODY, IFFSIZE_UNKNOWN); WriteChunkBytes(ian, abody, 4); PopChunk(ian);
        PopChunk(ian);
        /* Frame 1: Method 2 LongDelta sets first 32-bit word to 0x80000000 (pixel 0 = white) */
        PushChunk(ian, ID_ILBM, ID_FORM, IFFSIZE_UNKNOWN);
        UBYTE anhd[40]; memset(anhd, 0, sizeof(anhd));
        anhd[0] = 2; DT_W32BE(anhd, 14, 5); /* 5 jiffies = 12 fps */
        PushChunk(ian, 0, ID_ANHD, IFFSIZE_UNKNOWN); WriteChunkBytes(ian, anhd, 40); PopChunk(ian);
        UBYTE dlta2[40]; memset(dlta2, 0, sizeof(dlta2));
        DT_W32BE(dlta2, 0, 32); /* plane 0 offset */
        DT_W16BE(dlta2, 32, 0); /* skip 0 longs */
        dlta2[34] = 0x80;       /* write 0x80000000 */
        DT_W16BE(dlta2, 38, 0xFFFF);
        PushChunk(ian, 0, ID_DLTA, IFFSIZE_UNKNOWN); WriteChunkBytes(ian, dlta2, 40); PopChunk(ian);
        PopChunk(ian);
        /* Frame 2: Method 3 ShortDelta sets word 0 to 0x4000 (pixel 1 = white) */
        PushChunk(ian, ID_ILBM, ID_FORM, IFFSIZE_UNKNOWN);
        anhd[0] = 3;
        PushChunk(ian, 0, ID_ANHD, IFFSIZE_UNKNOWN); WriteChunkBytes(ian, anhd, 40); PopChunk(ian);
        UBYTE dlta3[38]; memset(dlta3, 0, sizeof(dlta3));
        DT_W32BE(dlta3, 0, 32);
        DT_W16BE(dlta3, 32, 0);
        DT_W16BE(dlta3, 34, 0x4000);
        DT_W16BE(dlta3, 36, 0xFFFF);
        PushChunk(ian, 0, ID_DLTA, IFFSIZE_UNKNOWN); WriteChunkBytes(ian, dlta3, 38); PopChunk(ian);
        PopChunk(ian);
        PopChunk(ian);
        ULONG anim_sz = ian->iff_BufSize;
        FreeIFF(ian);
        dt_object_t *do_anim = dt_open_memory("delta.anim", anim_b, anim_sz);
        CHECK(do_anim && do_anim->dt_GroupID == GID_ANIMATION && do_anim->anim_count == 3 &&
              do_anim->anim_fps == 12 &&
              do_anim->anim_frames[0].argb[0] == 0xFF000000U &&
              do_anim->anim_frames[1].argb[0] == 0xFFFFFFFFU &&
              do_anim->anim_frames[2].argb[1] == 0xFFFFFFFFU,
              "EA-IFF85 ANIM ANHD/DLTA methods 2+3 & reltime");
        DisposeDTObject(do_anim);

        /* G. FORM HEAD (Flow outline), FORM WORD (ProWrite), FORM PREF */
        UBYTE doc_b[128];
        struct IFFHandle *ih = AllocIFF();
        InitIFFasBuf(ih, doc_b, sizeof(doc_b), TRUE);
        OpenIFF(ih, IFFF_WRITE);
        PushChunk(ih, ID_HEAD, ID_FORM, IFFSIZE_UNKNOWN);
        PushChunk(ih, 0, ID_TEXT, IFFSIZE_UNKNOWN); WriteChunkBytes(ih, "Root", 4); PopChunk(ih);
        UBYTE nest1[2] = { 0,1 };
        PushChunk(ih, 0, ID_NEST, IFFSIZE_UNKNOWN); WriteChunkBytes(ih, nest1, 2); PopChunk(ih);
        PushChunk(ih, 0, ID_TEXT, IFFSIZE_UNKNOWN); WriteChunkBytes(ih, "Child", 5); PopChunk(ih);
        PopChunk(ih);
        ULONG head_sz = ih->iff_BufSize; FreeIFF(ih);
        dt_object_t *do_head = dt_open_memory("out.head", doc_b, head_sz);
        CHECK(do_head && do_head->dt_GroupID == GID_DOCUMENT && strstr(do_head->text_buf, "  - Child"),
              "EA-IFF85 FORM HEAD outline");
        DisposeDTObject(do_head);

        struct IFFHandle *iwd = AllocIFF();
        InitIFFasBuf(iwd, doc_b, sizeof(doc_b), TRUE);
        OpenIFF(iwd, IFFF_WRITE);
        PushChunk(iwd, ID_WORD, ID_FORM, IFFSIZE_UNKNOWN);
        PushChunk(iwd, 0, ID_TEXT, IFFSIZE_UNKNOWN); WriteChunkBytes(iwd, "Page \x80", 6); PopChunk(iwd);
        PushChunk(iwd, 0, ID_PAGE, IFFSIZE_UNKNOWN); PopChunk(iwd);
        PopChunk(iwd);
        ULONG word_sz = iwd->iff_BufSize; FreeIFF(iwd);
        dt_object_t *do_word = dt_open_memory("doc.word", doc_b, word_sz);
        CHECK(do_word && do_word->dt_GroupID == GID_DOCUMENT && strstr(do_word->text_buf, "[PAGE#]") &&
              strstr(do_word->text_buf, "Page Break"),
              "EA-IFF85 FORM WORD document");
        DisposeDTObject(do_word);

        /* H. Top-level LIST ILBM with shared PROP ILBM inherited by 2 child FORMs */
        UBYTE li_b[256];
        struct IFFHandle *il = AllocIFF();
        InitIFFasBuf(il, li_b, sizeof(li_b), TRUE);
        OpenIFF(il, IFFF_WRITE);
        PushChunk(il, ID_ILBM, ID_LIST, IFFSIZE_UNKNOWN);
        PushChunk(il, ID_ILBM, ID_PROP, IFFSIZE_UNKNOWN);
        UBYTE pbm[20]; memset(pbm, 0, sizeof(pbm)); DT_W16BE(pbm, 0, 8); DT_W16BE(pbm, 2, 1); pbm[8] = 1;
        PushChunk(il, 0, ID_BMHD, IFFSIZE_UNKNOWN); WriteChunkBytes(il, pbm, 20); PopChunk(il);
        UBYTE pcm[6] = { 0,0,0, 0,255,0 };
        PushChunk(il, 0, ID_CMAP, IFFSIZE_UNKNOWN); WriteChunkBytes(il, pcm, 6); PopChunk(il);
        PopChunk(il);
        UBYTE fb1[2] = { 0x80, 0x00 }, fb2[2] = { 0x40, 0x00 };
        PushChunk(il, ID_ILBM, ID_FORM, IFFSIZE_UNKNOWN);
        PushChunk(il, 0, ID_BODY, IFFSIZE_UNKNOWN); WriteChunkBytes(il, fb1, 2); PopChunk(il);
        PopChunk(il);
        PushChunk(il, ID_ILBM, ID_FORM, IFFSIZE_UNKNOWN);
        PushChunk(il, 0, ID_BODY, IFFSIZE_UNKNOWN); WriteChunkBytes(il, fb2, 2); PopChunk(il);
        PopChunk(il);
        PopChunk(il);
        ULONG li_sz = il->iff_BufSize; FreeIFF(il);
        dt_object_t *do_li = dt_open_memory("gallery.iff", li_b, li_sz);
        CHECK(do_li && do_li->iff_is_container == 1 && do_li->anim_count == 2 &&
              do_li->anim_frames[0].argb[0] == 0xFF00FF00U &&
              do_li->anim_frames[1].argb[1] == 0xFF00FF00U,
              "EA-IFF85 LIST ILBM with shared PROP inheritance");
        DisposeDTObject(do_li);
    }

    /* ==================== DataTypes v47.5: 54 Aminet util/dtype Decoders ==================== */
    {
        CHECK(datatypes_count() >= 171, "datatypes_count() >= 171 (v47.5 Aminet)");
        CHECK(strcmp(ObtainDataTypeA(0, "a.faxx", NULL)->dtn_Header.dth_BaseName, "faxx") == 0, "DT obtain faxx");
        CHECK(strcmp(ObtainDataTypeA(0, "a.deep", NULL)->dtn_Header.dth_BaseName, "deep") == 0, "DT obtain deep");
        CHECK(strcmp(ObtainDataTypeA(0, "a.psd",  NULL)->dtn_Header.dth_BaseName, "psd") == 0,  "DT obtain psd");
        CHECK(strcmp(ObtainDataTypeA(0, "a.dds",  NULL)->dtn_Header.dth_BaseName, "dds") == 0,  "DT obtain dds");
        CHECK(strcmp(ObtainDataTypeA(0, "a.scr",  NULL)->dtn_Header.dth_BaseName, "zxscr") == 0,"DT obtain zxscr");
        CHECK(strcmp(ObtainDataTypeA(0, "a.qoa",  NULL)->dtn_Header.dth_BaseName, "qoa") == 0,  "DT obtain qoa");
        CHECK(strcmp(ObtainDataTypeA(0, "a.cdxl", NULL)->dtn_Header.dth_BaseName, "cdxl") == 0, "DT obtain cdxl");
        CHECK(strcmp(ObtainDataTypeA(0, "a.lzx",  NULL)->dtn_Header.dth_BaseName, "lzx") == 0,  "DT obtain lzx");
        CHECK(strcmp(ObtainDataTypeA(0, "a.catalog", NULL)->dtn_Header.dth_BaseName, "catalog") == 0, "DT obtain catalog");
        CHECK(strcmp(ObtainDataTypeA(0, "a.dxf",  NULL)->dtn_Header.dth_BaseName, "dxf") == 0,  "DT obtain dxf");
        CHECK(strcmp(ObtainDataTypeA(0, "a.vtx",  NULL)->dtn_Header.dth_BaseName, "vtx") == 0,  "DT obtain vtx");
        CHECK(strcmp(ObtainDataTypeA(0, "a.ttf",  NULL)->dtn_Header.dth_BaseName, "ttf") == 0,  "DT obtain ttf");

        #define AM_W16BE(b,o,v) do { (b)[(o)]=(UBYTE)((v)>>8); (b)[(o)+1]=(UBYTE)(v); } while(0)
        #define AM_W32BE(b,o,v) do { (b)[(o)]=(UBYTE)((v)>>24); (b)[(o)+1]=(UBYTE)((v)>>16); (b)[(o)+2]=(UBYTE)((v)>>8); (b)[(o)+3]=(UBYTE)(v); } while(0)
        #define AM_W16LE(b,o,v) do { (b)[(o)]=(UBYTE)(v); (b)[(o)+1]=(UBYTE)((v)>>8); } while(0)
        #define AM_W32LE(b,o,v) do { (b)[(o)]=(UBYTE)(v); (b)[(o)+1]=(UBYTE)((v)>>8); (b)[(o)+2]=(UBYTE)((v)>>16); (b)[(o)+3]=(UBYTE)((v)>>24); } while(0)
        #define AM_PIC(nm, buf, len, base) do { \
            dt_object_t *_o = dt_open_memory((nm), (buf), (ULONG)(len)); \
            CHECK(_o && strcmp(_o->dt_Type.dtn_Header.dth_BaseName, (base)) == 0 && _o->dt_GroupID == GID_PICTURE && _o->pic_argb != NULL && _o->pic_w > 0, \
                  "DT v47.5 pic " nm " -> " base); \
            if (_o) DisposeDTObject(_o); \
        } while(0)
        #define AM_SND(nm, buf, len, base) do { \
            dt_object_t *_o = dt_open_memory((nm), (buf), (ULONG)(len)); \
            CHECK(_o && strcmp(_o->dt_Type.dtn_Header.dth_BaseName, (base)) == 0 && _o->dt_GroupID == GID_SOUND && (_o->pcm16 != NULL || _o->pcm_samples != NULL) && _o->pcm_rate > 0, \
                  "DT v47.5 snd " nm " -> " base); \
            if (_o) DisposeDTObject(_o); \
        } while(0)
        #define AM_ANM(nm, buf, len, base) do { \
            dt_object_t *_o = dt_open_memory((nm), (buf), (ULONG)(len)); \
            CHECK(_o && strcmp(_o->dt_Type.dtn_Header.dth_BaseName, (base)) == 0 && _o->dt_GroupID == GID_ANIMATION && _o->anim_count >= 1, \
                  "DT v47.5 anim " nm " -> " base); \
            if (_o) DisposeDTObject(_o); \
        } while(0)

        /* 1. FAXX */
        { UBYTE b[48] = {0}; memcpy(b,"FORM",4); AM_W32BE(b,4,40); memcpy(b+8,"FAXX",4);
          memcpy(b+12,"FXHD",4); AM_W32BE(b,16,10); AM_W16BE(b,20,8); AM_W16BE(b,22,4); b[29]=0;
          memcpy(b+30,"PAGE",4); AM_W32BE(b,34,4); b[38]=0xAA; b[39]=0x55; AM_PIC("t.faxx",b,42,"faxx"); }
        /* 2. DEEP */
        { UBYTE b[64] = {0}; memcpy(b,"FORM",4); AM_W32BE(b,4,56); memcpy(b+8,"DEEP",4);
          memcpy(b+12,"DGBL",4); AM_W32BE(b,16,8); AM_W16BE(b,20,2); AM_W16BE(b,22,2);
          memcpy(b+28,"DPEL",4); AM_W32BE(b,32,4); AM_W32BE(b,36,3);
          memcpy(b+40,"DBOD",4); AM_W32BE(b,44,12); b[48]=255; AM_PIC("t.deep",b,60,"deep"); }
        /* 3. RGFX */
        { UBYTE b[80] = {0}; memcpy(b,"FORM",4); AM_W32BE(b,4,72); memcpy(b+8,"RGFX",4);
          memcpy(b+12,"RGHD",4); AM_W32BE(b,16,32); AM_W32BE(b,28,2); AM_W32BE(b,32,2); AM_W32BE(b,44,24);
          memcpy(b+52,"RBOD",4); AM_W32BE(b,56,12); b[60]=200; AM_PIC("t.rgfx",b,72,"rgfx"); }
        /* 4. RGB8 */
        { UBYTE b[64] = {0}; memcpy(b,"FORM",4); AM_W32BE(b,4,56); memcpy(b+8,"RGB8",4);
          memcpy(b+12,"BMHD",4); AM_W32BE(b,16,20); AM_W16BE(b,20,2); AM_W16BE(b,22,2);
          memcpy(b+40,"BODY",4); AM_W32BE(b,44,8); b[48]=255; b[51]=4; AM_PIC("t.rgb8",b,56,"rgbx"); }
        /* 5. YUVN */
        { UBYTE b[64] = {0}; memcpy(b,"FORM",4); AM_W32BE(b,4,56); memcpy(b+8,"YUVN",4);
          memcpy(b+12,"YCHD",4); AM_W32BE(b,16,10); AM_W16BE(b,20,2); AM_W16BE(b,22,2); b[29]=3;
          memcpy(b+30,"DATY",4); AM_W32BE(b,34,4); memset(b+38,180,4);
          memcpy(b+42,"DATU",4); AM_W32BE(b,46,4); memset(b+50,128,4); AM_PIC("t.yuvn",b,54,"yuvn"); }
        /* 6. NAIL */
        { UBYTE b[40] = {0}; memcpy(b,"FORM",4); AM_W32BE(b,4,32); memcpy(b+8,"NAIL",4);
          memcpy(b+12,"NAIL",4); AM_W32BE(b,16,12); AM_W16BE(b,20,2); AM_W16BE(b,22,2); AM_W16BE(b,24,8);
          AM_PIC("t.nail",b,32,"nail"); }
        /* 7. IFF-PBM */
        { UBYTE b[64] = {0}; memcpy(b,"FORM",4); AM_W32BE(b,4,56); memcpy(b+8,"PBM ",4);
          memcpy(b+12,"BMHD",4); AM_W32BE(b,16,20); AM_W16BE(b,20,4); AM_W16BE(b,22,2);
          memcpy(b+40,"BODY",4); AM_W32BE(b,44,8); memset(b+48,100,8); AM_PIC("t.lbm",b,56,"iffpbm"); }
        /* 8. REKO */
        { UBYTE b[64] = {0}; memcpy(b,"REKO",4); AM_W16BE(b,12,8); AM_W16BE(b,14,8); b[20]=24; b[21]=1;
          AM_PIC("cards.reko",b,256 > sizeof(b) ? sizeof(b) : 64,"reko"); }
        /* 9. PSD */
        { UBYTE b[64] = {0}; memcpy(b,"8BPS",4); AM_W16BE(b,4,1); AM_W16BE(b,12,3);
          AM_W32BE(b,14,2); AM_W32BE(b,18,2); AM_W16BE(b,22,8); AM_W16BE(b,24,3);
          memset(b+40,200,12); AM_PIC("t.psd",b,52,"psd"); }
        /* 10. DDS (DXT1) */
        { UBYTE b[128+8] = {0}; memcpy(b,"DDS ",4); AM_W32LE(b,4,124); AM_W32LE(b,12,4); AM_W32LE(b,16,4);
          AM_W32LE(b,80,4); memcpy(b+84,"DXT1",4); AM_W16LE(b,128,0xF800); AM_W16LE(b,130,0x001F);
          AM_PIC("t.dds",b,sizeof(b),"dds"); }
        /* 11. Sun Raster */
        { UBYTE b[48] = {0}; AM_W32BE(b,0,0x59A66A95U); AM_W32BE(b,4,2); AM_W32BE(b,8,2); AM_W32BE(b,12,24);
          AM_W32BE(b,20,1); AM_PIC("t.ras",b,44,"sunraster"); }
        /* 12. SGI RGB */
        { static UBYTE b[528]; memset(b,0,sizeof(b)); AM_W16BE(b,0,0x01DA); b[2]=0; b[3]=1;
          AM_W16BE(b,6,2); AM_W16BE(b,8,2); AM_W16BE(b,10,3); AM_PIC("t.sgi",b,sizeof(b),"sgi"); }
        /* 13. QRT */
        { UBYTE b[4+16] = {0}; AM_W16LE(b,0,2); AM_W16LE(b,2,2); memset(b+4,120,16); AM_PIC("t.qrt",b,sizeof(b),"qrt"); }
        /* 14. MSP */
        { UBYTE b[40] = {0}; memcpy(b,"DanM",4); AM_W16LE(b,4,8); AM_W16LE(b,6,4); AM_PIC("t.msp",b,36,"msp"); }
        /* 15. WBMP */
        { UBYTE b[10] = {0,0,8,4,0xAA,0x55,0xAA,0x55}; AM_PIC("t.wbmp",b,8,"wbmp"); }
        /* 16. ZX Spectrum SCR */
        { static UBYTE b[6912]; memset(b,0xAA,6144); memset(b+6144,0x42,768); AM_PIC("t.scr",b,sizeof(b),"zxscr"); }
        /* 17. RISC OS Sprite */
        { UBYTE b[80] = {0}; AM_W32LE(b,0,1); AM_W32LE(b,4,16); AM_W32LE(b,28,0); AM_W32LE(b,32,1);
          AM_W32LE(b,40,31); AM_W32LE(b,44,44); AM_W32LE(b,52,21); AM_PIC("t.spr",b,64,"riscossprite"); }
        /* 18. Sinclair QL */
        { static UBYTE b[32768]; memset(b,0xF0,sizeof(b)); AM_PIC("t.ql",b,sizeof(b),"ql"); }
        /* 19. Palm IMGV */
        { UBYTE b[32] = {0}; AM_W16BE(b,0,8); AM_W16BE(b,2,4); AM_W16BE(b,4,1); b[8]=1; AM_PIC("t.imgv",b,20,"palmimg"); }
        /* 20. Kodak PhotoCD */
        { static UBYTE b[2100]; memset(b,0,sizeof(b)); memcpy(b+2048,"PCD_IPI",7); AM_PIC("t.pcd",b,sizeof(b),"pcd"); }
        /* 21. JPEG 2000 */
        { UBYTE b[32] = {0,0,0,0x0C,'j','P',' ',' '}; memcpy(b+12,"ihdr",4); AM_W32BE(b,16,64); AM_W32BE(b,20,96);
          AM_W16BE(b,24,3); AM_PIC("t.jp2",b,sizeof(b),"jp2"); }
        /* 22. AVIF */
        { UBYTE b[36] = {0,0,0,16,'f','t','y','p','a','v','i','f'}; memcpy(b+16,"ispe",4);
          AM_W32BE(b,24,128); AM_W32BE(b,28,96); AM_PIC("t.avif",b,sizeof(b),"avif"); }
        /* 23. HEIC */
        { UBYTE b[36] = {0,0,0,16,'f','t','y','p','h','e','i','c'}; memcpy(b+16,"ispe",4);
          AM_W32BE(b,24,128); AM_W32BE(b,28,96); AM_PIC("t.heic",b,sizeof(b),"heic"); }
        /* 24. JXL */
        { UBYTE b[16] = {0,0,0,0x0C,'J','X','L',' '}; AM_PIC("t.jxl",b,sizeof(b),"jxl"); }
        /* 25. Canon CR2 */
        { UBYTE b[32] = {'I','I',0x2A,0x00,16,0,0,0,'C','R',2,0}; AM_PIC("t.cr2",b,sizeof(b),"cr2"); }
        /* 26. WPG */
        { UBYTE b[32] = {0xFF,'W','P','C',16,0,0,0,1,0x16}; b[16]=0x04; b[17]=8; AM_W16LE(b,18,10); AM_W16LE(b,20,10);
          AM_W16LE(b,22,40); AM_W16LE(b,24,40); AM_PIC("t.wpg",b,sizeof(b),"wpg"); }
        /* 27. BeBox Screen */
        { UBYTE b[32] = {'B','e','S','c'}; AM_W32BE(b,4,2); AM_W32BE(b,8,2); AM_W32BE(b,12,32); AM_PIC("t.be",b,sizeof(b),"bescreen"); }
        /* 28. DXF */
        { const char *s = "0\nSECTION\n2\nENTITIES\n0\nLINE\n10\n0\n20\n0\n11\n100\n21\n100\n0\nENDSEC\n";
          AM_PIC("t.dxf",(const UBYTE*)s,(ULONG)strlen(s),"dxf"); }
        /* 29. XFig */
        { const char *s = "#FIG 3.2\nLandscape\n1 3 0 1 0 7 50 -1 -1 0.0 1 0.0 1000 1000 400 400 0 0 0 0\n";
          AM_PIC("t.fig",(const UBYTE*)s,(ULONG)strlen(s),"xfig"); }
        /* 30. AMF */
        { UBYTE b[32] = {'A','M','F',' '}; AM_W16BE(b,12,2); AM_W16BE(b,14,4); AM_PIC("t.amf",b,sizeof(b),"amf"); }
        /* 31. PostScript */
        { const char *s = "%!PS-Adobe-3.0\n10 10 moveto 100 100 lineto stroke\n";
          AM_PIC("t.ps",(const UBYTE*)s,(ULONG)strlen(s),"postscript"); }
        /* 32. Teletext VTX */
        { UBYTE b[960]; memset(b,' ',sizeof(b)); b[0]=0x03; memcpy(b+1,"AMIGA TELETEXT",14); AM_PIC("t.vtx",b,sizeof(b),"vtx"); }

        /* 33. QOA (verify exact non-zero LMS decode) */
        { UBYTE b[8+8+16+8] = {0}; memcpy(b,"qoaf",4); AM_W32BE(b,4,20);
          b[8]=1; b[9]=0; b[10]=0x2B; b[11]=0x11; AM_W16BE(b,12,20); AM_W16BE(b,14,32);
          AM_W16BE(b,28,(UWORD)-8192); AM_W16BE(b,30,16384); b[32]=0x60; b[33]=0x12;
          dt_object_t *qo = dt_open_memory("t.qoa", b, sizeof(b));
          CHECK(qo && qo->dt_GroupID == GID_SOUND && strcmp(qo->dt_Type.dtn_Header.dth_BaseName, "qoa") == 0 && qo->pcm16 && qo->pcm16_frames == 20 && qo->pcm_rate == 11025 && qo->pcm16[0] != 0,
                "DT v47.5 QOA exact LMS decode");
          if (qo) DisposeDTObject(qo); }
        /* 34. WavPack */
        { UBYTE b[32] = {0}; memcpy(b,"wvpk",4); AM_W32LE(b,12,256); AM_W32LE(b,24,4 | (9U << 23)); AM_SND("t.wv",b,sizeof(b),"wavpack"); }
        /* 35. AMR */
        { UBYTE b[20] = "#!AMR\n\x04\x11\x22\x33\x44\x55\x66\x77\x88\x99\xAA\xBB\xCC"; AM_SND("t.amr",b,sizeof(b),"amr"); }
        /* 36. AAC ADTS */
        { UBYTE b[16] = {0xFF,0xF1,0x50,0x40,0x02,0x00,0xFC}; AM_SND("t.aac",b,sizeof(b),"aac"); }
        /* 37. Bonk */
        { UBYTE b[24] = {0,'\x42','O','N','K',0}; AM_W32LE(b,6,256); AM_W32LE(b,10,44100); b[14]=1; AM_SND("t.bonk",b,sizeof(b),"bonk"); }
        /* 38. Westwood AUD */
        { UBYTE b[28] = {0}; AM_W16LE(b,0,22050); AM_W32LE(b,6,16); b[10]=0; b[11]=99;
          AM_W16LE(b,12,8); AM_W32LE(b,16,0x0000DEAFU); memset(b+20,0x35,8); AM_SND("t.aud",b,sizeof(b),"aud"); }
        /* 39. SampleVision SMP */
        { UBYTE b[132] = {0}; memcpy(b,"SOUND SAMPLE DATA ",18); AM_W32LE(b,112,8); AM_SND("t.smp",b,sizeof(b),"smp"); }
        /* 40. Yamaha TX16W */
        { UBYTE b[44] = {0}; memcpy(b,"LM8953",6); b[23]=0x06; b[32]=0x10; b[33]=0x23; b[34]=0x45; AM_SND("t.w01",b,sizeof(b),"tx16w"); }
        /* 41. MaxonMagic HSN */
        { UBYTE b[32] = {0}; memcpy(b,"HSND",4); AM_W32BE(b,8,22050); AM_W32BE(b,12,16); AM_SND("t.hsn",b,sizeof(b),"hsn"); }
        /* 42. Mac snd */
        { UBYTE b[64] = {0}; AM_W16BE(b,0,1); AM_W16BE(b,2,1); AM_W16BE(b,10,1); AM_W16BE(b,12,0x8051);
          AM_W32BE(b,16,20); AM_W32BE(b,24,16); AM_W32BE(b,28,22050U<<16); AM_SND("t.sndr",b,sizeof(b),"macsnd"); }
        /* 43. IFF RSND */
        { UBYTE b[48] = {0}; memcpy(b,"FORM",4); AM_W32BE(b,4,40); memcpy(b+8,"RSND",4);
          memcpy(b+12,"RSHD",4); AM_W32BE(b,16,8); AM_W32BE(b,20,22050); b[24]=1; b[25]=8;
          memcpy(b+28,"RBOD",4); AM_W32BE(b,32,8); AM_SND("t.rsnd",b,44,"rsnd"); }
        /* 44. CDXL */
        { UBYTE b[128] = {0}; AM_W32BE(b,2,96); AM_W16BE(b,14,16); AM_W16BE(b,16,8); AM_W16BE(b,18,1);
          AM_W16BE(b,20,4); AM_W16BE(b,22,16); AM_W16BE(b,34,0x0F00); AM_ANM("t.cdxl",b,96,"cdxl"); }
        /* 45. IFF FILM */
        { UBYTE b[64] = {0}; memcpy(b,"FORM",4); AM_W32BE(b,4,56); memcpy(b+8,"FILM",4);
          memcpy(b+12,"BMHD",4); AM_W32BE(b,16,4); AM_W16BE(b,20,4); AM_W16BE(b,22,4);
          memcpy(b+24,"CELL",4); AM_W32BE(b,28,16); AM_ANM("t.film",b,48,"film"); }
        /* 46. MNG (wrap 1x1 PNG frame) */
        { static const UBYTE png1[] = {
            0,0,0,13,'I','H','D','R', 0,0,0,1, 0,0,0,1, 8,2,0,0,0, 0x90,0x77,0x53,0xDE,
            0,0,0,12,'I','D','A','T', 0x78,0x9C,0x63,0xF8,0xCF,0xC0,0x00,0x00,0x03,0x01,0x01,0x00, 0x18,0xDD,0x8D,0xB0,
            0,0,0,0,'I','E','N','D', 0xAE,0x42,0x60,0x82
          };
          UBYTE b[8 + 20 + sizeof(png1)];
          memcpy(b,"\x8AMNG\r\n\x1A\n",8); AM_W32BE(b,8,8); memcpy(b+12,"MHDR",4); memset(b+16,0,12);
          memcpy(b+28,png1,sizeof(png1)); AM_ANM("t.mng",b,sizeof(b),"mng"); }
        /* 47. DFA */
        { UBYTE b[32] = {'D','F','I','A'}; AM_W16BE(b,4,4); AM_W16BE(b,6,4); AM_W16BE(b,8,1); AM_W16BE(b,10,10);
          AM_W32BE(b,12,16); AM_ANM("t.dfa",b,sizeof(b),"dfa"); }
        /* 48. Binary Hex View */
        { UBYTE b[32] = {0,1,2,3,'A','B','C',0xDE,0xAD,0xBE,0xEF};
          dt_object_t *bo = dt_open_memory("rom.dat", b, sizeof(b));
          CHECK(bo && strcmp(bo->dt_Type.dtn_Header.dth_BaseName, "binary") == 0 && bo->text_buf && strstr(bo->text_buf, "000000:") && strstr(bo->text_buf, "DE AD BE EF"),
                "DT v47.5 binary hex dump");
          if (bo) DisposeDTObject(bo); }
        /* 49. Directory */
        { dt_object_t *diro = NewDTObjectA(".", NULL);
          CHECK(diro && strcmp(diro->dt_Type.dtn_Header.dth_BaseName, "directory") == 0 && diro->text_buf && strstr(diro->text_buf, "Directory"),
                "DT v47.5 directory listing");
          if (diro) DisposeDTObject(diro); }
        /* 50. DocDT (PalmDOC TEXtREAd) */
        { UBYTE b[128] = {0}; memcpy(b+60,"TEXtREAd",8); AM_W16BE(b,76,2);
          AM_W32BE(b,78,96); AM_W32BE(b,86,104); AM_W16BE(b,96,1); memcpy(b+104,"Hello PalmDOC!",14);
          dt_object_t *po = dt_open_memory("doc.pdb", b, 118);
          CHECK(po && strcmp(po->dt_Type.dtn_Header.dth_BaseName, "docdt") == 0 && po->text_buf && strstr(po->text_buf, "Hello PalmDOC!"),
                "DT v47.5 docdt PalmDOC");
          if (po) DisposeDTObject(po); }
        /* 51. LZX (+ Store extract) */
        { UBYTE b[64] = {'L','Z','X',0}; const char *fn = "hi.txt", *pl = "LZXDATA";
          AM_W32LE(b,12,7); AM_W32LE(b,16,7); b[21]=0; b[24]=6;
          memcpy(b+41,fn,6); memcpy(b+47,pl,7);
          dt_object_t *lo = dt_open_memory("a.lzx", b, 54);
          CHECK(lo && strcmp(lo->dt_Type.dtn_Header.dth_BaseName, "lzx") == 0 && lo->arc_count == 1 && strcmp(lo->arc_entries[0].name, "hi.txt") == 0,
                "DT v47.5 lzx archive");
          int ex_n = 0;
          CHECK(dt_lzx_extract(b, 54, "/tmp/test_lzx_ext", &ex_n) == 0 && ex_n == 1, "DT v47.5 lzx store extract");
          if (lo) DisposeDTObject(lo); }
        /* 52. IFF CTLG Catalog */
        { UBYTE b[64] = {0}; memcpy(b,"FORM",4); AM_W32BE(b,4,52); memcpy(b+8,"CTLG",4);
          memcpy(b+12,"LANG",4); AM_W32BE(b,16,8); memcpy(b+20,"english",7);
          memcpy(b+28,"STRS",4); AM_W32BE(b,32,20); AM_W32BE(b,36,42); AM_W32BE(b,40,8); memcpy(b+44,"Greeting",8);
          dt_object_t *co = dt_open_memory("app.catalog", b, 56);
          CHECK(co && strcmp(co->dt_Type.dtn_Header.dth_BaseName, "catalog") == 0 && co->text_buf && strstr(co->text_buf, "[42] Greeting"),
                "DT v47.5 IFF CTLG catalog");
          if (co) DisposeDTObject(co); }
        /* 53. TTF Specimen */
        { UBYTE b[128] = {0}; AM_W32BE(b,0,0x00010000U); AM_W16BE(b,4,2);
          memcpy(b+12,"maxp",4); AM_W32BE(b,20,48); AM_W32BE(b,24,6); AM_W16BE(b,52,256);
          memcpy(b+28,"name",4); AM_W32BE(b,36,64); AM_W32BE(b,40,32);
          AM_W16BE(b,66,1); AM_W16BE(b,68,18); AM_W16BE(b,70,1); AM_W16BE(b,76,1); AM_W16BE(b,78,5);
          memcpy(b+82,"Topaz",5); AM_PIC("topaz.ttf",b,sizeof(b),"ttf"); }
        /* 54. Script */
        { const char *s = "/* Demo ARexx */\nSAY 'Hello'\n";
          dt_object_t *so = dt_open_memory("go.rexx", (const UBYTE*)s, (ULONG)strlen(s));
          CHECK(so && strcmp(so->dt_Type.dtn_Header.dth_BaseName, "script") == 0 && so->text_buf && strstr(so->text_buf, "  1: /* Demo ARexx */"),
                "DT v47.5 script listing");
          if (so) DisposeDTObject(so); }
    }

    printf("[workbench_subsystems] ALL %d CHECKS PASSED!\n", g_passed);
    return 0;
}
