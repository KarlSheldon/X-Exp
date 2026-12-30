/* Example 12: Clean-room disk-loadable MUI external custom class (DemoGauge.mcc).
 * Demonstrates AmigaOS Hunk shared library format (RTC_MATCHWORD 0x4AFC,
 * RTF_AUTOINIT, MCC_Query at LVO -30) calling muimaster.library & graphics.library. */
#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/resident.h>
#include <exec/nodes.h>
#include <intuition/classes.h>
#include <utility/tagitem.h>
#include <libraries/mui.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/muimaster.h>

struct ExecBase *SysBase = NULL;
struct Library *MUIMasterBase = NULL;
struct GfxBase *GfxBase = NULL;
struct Library *UtilityBase = NULL;

extern unsigned long __amiga_call_hook(void *hook, void *obj, void *msg);
static unsigned long DoSuperMethodA(void *cl, void *obj, void *msg) {
    if (!cl || !msg) return 0;
    void *sup = ((void **)cl)[6];
    return sup ? __amiga_call_hook(sup, obj, msg) : 0;
}

void *memset(void *dst, int c, unsigned long n) {
    unsigned char *p = (unsigned char *)dst;
    while (n--) *p++ = (unsigned char)c;
    return dst;
}

#define MUIA_DemoGauge_Current 0x8042F101UL
#define MUIA_DemoGauge_Max     0x8042F102UL
#define MUIA_DemoGauge_Label   0x8042F103UL

typedef struct DemoGaugeData {
    ULONG current;
    ULONG max_val;
    char  label[48];
} DemoGaugeData;

static struct MUI_CustomClass *g_mcc = NULL;

/* Standalone Hunk .mcc startup (_start returns -1 if invoked from CLI),
 * plus LVO/Hook trampolines and Amiga register-ABI library vector stubs. */
__asm__(
    ".section .text._start, \"ax\", @progbits\n"
    ".global _start\n"
    "_start:\n"
    "    moveq   #-1, %d0\n"
    "    rts\n"
    ".section .text, \"ax\", @progbits\n"
    ".global __amiga_lvo_call\n"
    "__amiga_lvo_call:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  48(%sp), %a6\n"
    "    move.l  %a6, %a0\n"
    "    add.l   52(%sp), %a0\n"
    "    move.l  56(%sp), %a1\n"
    "    pea     .Ldgret(%pc)\n"
    "    move.l  %a0, -(%sp)\n"
    "    movem.l (%a1), %d0-%d7/%a0-%a5\n"
    "    rts\n"
    ".Ldgret:\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
    ".global __amiga_call_hook\n"
    "__amiga_call_hook:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  48(%sp), %a0\n"
    "    move.l  52(%sp), %a2\n"
    "    move.l  56(%sp), %a1\n"
    "    move.l  8(%a0), %a3\n"
    "    move.l  %a1, -(%sp)\n"
    "    move.l  %a2, -(%sp)\n"
    "    move.l  %a0, -(%sp)\n"
    "    jsr     (%a3)\n"
    "    lea     12(%sp), %sp\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
    ".global _dg_init_entry\n"
    "_dg_init_entry:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  %a6, -(%sp)\n"
    "    move.l  %a0, -(%sp)\n"
    "    move.l  %d0, -(%sp)\n"
    "    jsr     dg_init\n"
    "    lea     12(%sp), %sp\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
    ".global _dg_open_entry\n"
    "_dg_open_entry:\n"
    "    move.l  %a6, %d0\n"
    "    addq.w  #1, 32(%a6)\n"
    "    rts\n"
    ".global _dg_close_entry\n"
    "_dg_close_entry:\n"
    "    subq.w  #1, 32(%a6)\n"
    "    moveq   #0, %d0\n"
    "    rts\n"
    ".global _dg_expunge_entry\n"
    "_dg_expunge_entry:\n"
    "    moveq   #0, %d0\n"
    "    rts\n"
    ".global _dg_extfunc\n"
    "_dg_extfunc:\n"
    "    moveq   #0, %d0\n"
    "    rts\n"
    ".global _dg_query_entry\n"
    "_dg_query_entry:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  %d0, -(%sp)\n"
    "    jsr     dg_query\n"
    "    addq.l  #4, %sp\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
);

extern void _dg_init_entry(void);
extern void _dg_open_entry(void);
extern void _dg_close_entry(void);
extern void _dg_expunge_entry(void);
extern void _dg_extfunc(void);
extern void _dg_query_entry(void);

static void dg_copy_str(char *dst, const char *src, int cap) {
    int i = 0;
    if (!src) { dst[0] = '\0'; return; }
    while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static void dg_fmt_pct(char *buf, ULONG pct, const char *lbl) {
    int pos = 0;
    if (lbl && lbl[0]) {
        for (int i = 0; lbl[i] && pos < 34; i++) buf[pos++] = lbl[i];
        buf[pos++] = ' ';
    }
    char num[12];
    int ni = 0;
    if (pct == 0) num[ni++] = '0';
    else {
        while (pct > 0 && ni < 10) { num[ni++] = (char)('0' + (pct % 10)); pct /= 10; }
    }
    while (ni > 0) buf[pos++] = num[--ni];
    buf[pos++] = '%';
    buf[pos] = '\0';
}

static ULONG dg_dispatch(struct IClass *cl, Object *obj, Msg msg) {
    ULONG mid = ((ULONG *)msg)[0];

    if (mid == OM_NEW) {
        obj = (Object *)DoSuperMethodA(cl, obj, msg);
        if (!obj) return 0;
        DemoGaugeData *d = (DemoGaugeData *)INST_DATA(cl, obj);
        d->current = 50;
        d->max_val = 100;
        dg_copy_str(d->label, "DemoGauge.mcc", sizeof(d->label));
        struct opSet *os = (struct opSet *)msg;
        struct TagItem *p = os->ops_AttrList, *ti;
        while (p && p->ti_Tag != TAG_DONE) {
            if (p->ti_Tag == TAG_MORE) { p = (struct TagItem *)p->ti_Data; continue; }
            ti = p++;
            if (ti->ti_Tag == MUIA_DemoGauge_Current) d->current = ti->ti_Data;
            else if (ti->ti_Tag == MUIA_DemoGauge_Max && ti->ti_Data) d->max_val = ti->ti_Data;
            else if (ti->ti_Tag == MUIA_DemoGauge_Label && ti->ti_Data) dg_copy_str(d->label, (const char *)ti->ti_Data, sizeof(d->label));
        }
        if (d->current > d->max_val) d->current = d->max_val;
        return (ULONG)(uintptr_t)obj;
    }

    DemoGaugeData *d = (DemoGaugeData *)INST_DATA(cl, obj);

    if (mid == OM_SET || mid == OM_UPDATE) {
        struct opSet *os = (struct opSet *)msg;
        struct TagItem *p = os->ops_AttrList;
        int changed = 0;
        while (p && p->ti_Tag != TAG_DONE) {
            if (p->ti_Tag == TAG_MORE) { p = (struct TagItem *)p->ti_Data; continue; }
            struct TagItem *ti = p++;
            if (ti->ti_Tag == MUIA_DemoGauge_Current) { d->current = ti->ti_Data; changed = 1; }
            else if (ti->ti_Tag == MUIA_DemoGauge_Max && ti->ti_Data) { d->max_val = ti->ti_Data; changed = 1; }
            else if (ti->ti_Tag == MUIA_DemoGauge_Label && ti->ti_Data) { dg_copy_str(d->label, (const char *)ti->ti_Data, sizeof(d->label)); changed = 1; }
        }
        if (d->current > d->max_val) d->current = d->max_val;
        if (changed && MUIMasterBase) MUI_Redraw(obj, MADF_DRAWOBJECT);
        return DoSuperMethodA(cl, obj, msg);
    }

    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_Storage) {
            if (og->opg_AttrID == MUIA_DemoGauge_Current) { *og->opg_Storage = d->current; return 1; }
            if (og->opg_AttrID == MUIA_DemoGauge_Max)     { *og->opg_Storage = d->max_val; return 1; }
            if (og->opg_AttrID == MUIA_DemoGauge_Label)   { *og->opg_Storage = (ULONG)(uintptr_t)d->label; return 1; }
        }
        return DoSuperMethodA(cl, obj, msg);
    }

    if (mid == MUIM_AskMinMax) {
        DoSuperMethodA(cl, obj, msg);
        struct MUIP_AskMinMax *ma = (struct MUIP_AskMinMax *)msg;
        ma->MinMaxInfo->MinWidth  += 120;
        ma->MinMaxInfo->MinHeight += 22;
        ma->MinMaxInfo->DefWidth  += 220;
        ma->MinMaxInfo->DefHeight += 24;
        ma->MinMaxInfo->MaxWidth  = 2048;
        ma->MinMaxInfo->MaxHeight += 32;
        return 0;
    }

    if (mid == MUIM_Draw) {
        DoSuperMethodA(cl, obj, msg);
        struct MUI_AreaData *ad = muiAreaData(obj);
        if (!ad || !ad->mad_RenderInfo || !ad->mad_RenderInfo->mri_RastPort || !GfxBase) return 0;
        struct RastPort *rp = ad->mad_RenderInfo->mri_RastPort;
        LONG x = ad->mad_Box.Left;
        LONG y = ad->mad_Box.Top;
        LONG w = ad->mad_Box.Width;
        LONG h = ad->mad_Box.Height;
        if (w < 8 || h < 8) return 0;

        /* Dark slate trough */
        SetAPen(rp, 1);
        RectFill(rp, x, y, x + w - 1, y + h - 1);

        /* Segmented teal / amber meter bar */
        ULONG pct = d->max_val ? (d->current * 100UL) / d->max_val : 0UL;
        if (pct > 100UL) pct = 100UL;
        LONG inner_w = w - 4;
        LONG segs = 12;
        LONG lit = (LONG)((pct * (ULONG)segs + 50UL) / 100UL);
        LONG sw = (inner_w - (segs - 1) * 2) / segs;
        if (sw < 2) sw = 2;
        for (LONG i = 0; i < segs; i++) {
            LONG sx = x + 2 + i * (sw + 2);
            if (sx + sw > x + w - 2) break;
            if (i < lit) SetAPen(rp, (i >= 9) ? 6 : 3);
            else SetAPen(rp, 0);
            RectFill(rp, sx, y + 2, sx + sw - 1, y + h - 3);
        }

        /* Overlay label + percentage */
        char txt[64];
        dg_fmt_pct(txt, pct, d->label);
        int tl = 0; while (txt[tl]) tl++;
        SetAPen(rp, 2);
        Move(rp, x + 8, y + (h / 2) + 3);
        Text(rp, (STRPTR)txt, (ULONG)tl);
        return 0;
    }

    return DoSuperMethodA(cl, obj, msg);
}

struct Library *dg_init(struct Library *lib, APTR seglist, struct Library *sysbase) {
    (void)seglist;
    SysBase = (struct ExecBase *)sysbase;
    MUIMasterBase = OpenLibrary((STRPTR)"muimaster.library", 19);
    GfxBase = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 39);
    UtilityBase = OpenLibrary((STRPTR)"utility.library", 39);
    if (!MUIMasterBase) return NULL;
    g_mcc = MUI_CreateCustomClass(lib, (CONST_STRPTR)MUIC_Area, NULL,
                                  sizeof(DemoGaugeData), (APTR)dg_dispatch);
    if (!g_mcc) return NULL;
    return lib;
}

struct MUI_CustomClass *dg_query(LONG which) {
    return (which == 0) ? g_mcc : NULL;
}

static const char g_dg_name[] __attribute__((section(".rodata"))) = "DemoGauge.mcc";
static const char g_dg_id[]   __attribute__((section(".rodata"))) = "DemoGauge.mcc 20.1 (24.12.2026) Clean-Room External MCC";

static const ULONG g_dg_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_dg_open_entry,
    (ULONG)_dg_close_entry,
    (ULONG)_dg_expunge_entry,
    (ULONG)_dg_extfunc,
    (ULONG)_dg_query_entry,
    0xFFFFFFFFUL
};

static const ULONG g_dg_autoinit[4] __attribute__((used, section(".text.romtag"))) = {
    sizeof(struct Library),
    (ULONG)g_dg_functable,
    0UL,
    (ULONG)_dg_init_entry
};

static const struct Resident g_dg_romtag __attribute__((used, section(".text.romtag"))) = {
    RTC_MATCHWORD,
    (struct Resident *)&g_dg_romtag,
    (APTR)(&g_dg_romtag + 1),
    RTF_AUTOINIT,
    20,
    NT_LIBRARY,
    0,
    (STRPTR)g_dg_name,
    (STRPTR)g_dg_id,
    (APTR)g_dg_autoinit
};
