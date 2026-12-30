/* Clean-room classact.library v41.2 (on-disk Amiga Hunk shared library, 0 B ROM cost).
 * Provides classic ClassAct 2.0 / 3.3 helper & convenience APIs on top of
 * native ReAction / ClassAct BOOPSI classes.
 *
 * LVOs:
 *   -30  CA_OpenWindow(a0=winObj)
 *   -36  CA_CloseWindow(a0=winObj)
 *   -42  CA_HandleInput(a0=winObj, a1=codePtr)
 *   -48  LBAddNode(a0=gad, a1=win, a2=req, a3=refNode, d0=tags)
 *   -54  LBRemNode(a0=gad, a1=win, a2=req, a3=node)
 *   -60  LBEditNode(a0=gad, a1=win, a2=req, a3=node, d0=tags)
 *   -66  ChooserLabelsA(a0=strArray)
 *   -72  FreeChooserLabels(a0=list)
 *   -78  ClickTabsA(a0=strArray)
 *   -84  FreeClickTabs(a0=list)
 *   -90  RadioButtonsA(a0=strArray)
 *   -96  FreeRadioButtons(a0=list)
 */
#include "aminet_lib_common.h"

#define WM_HANDLEINPUT 0x00570001UL
#define WM_OPEN        0x00570002UL
#define WM_CLOSE       0x00570003UL

#define LBM_ADDNODE    0x00580001UL
#define LBM_REMNODE    0x00580002UL
#define LBM_EDITNODE   0x00580003UL

#define CNA_TEXT       (TAG_USER + 0x05001501UL)
#define TNA_TEXT       (TAG_USER + 0x00010001UL)
#define RBNA_LABEL     (TAG_USER + 0x00020001UL)

static struct Library *g_intbase = NULL;
static struct Library *g_chooser = NULL;
static struct Library *g_clicktab = NULL;
static struct Library *g_radiobtn = NULL;

struct Library *ca_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 41;
    lib->lib_Revision = 2;
    g_intbase  = am_OpenLibrary("intuition.library", 39);
    g_chooser  = am_OpenLibrary("gadgets/chooser.gadget", 0);
    g_clicktab = am_OpenLibrary("gadgets/clicktab.gadget", 0);
    g_radiobtn = am_OpenLibrary("gadgets/radiobutton.gadget", 0);
    return lib;
}

static ULONG ca_domethod(APTR obj, APTR win, APTR req, ULONG *msg) {
    if (!obj || !msg || !g_intbase) return 0;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)obj;
    r.a[1] = (ULONG)(uintptr_t)win;
    r.a[2] = (ULONG)(uintptr_t)req;
    r.a[3] = (ULONG)(uintptr_t)msg;
    return __amiga_lvo_call(g_intbase, -810 /* DoGadgetMethodA */, &r);
}

APTR c_CA_OpenWindow(APTR winObj) {
    ULONG msg[2] = { WM_OPEN, 0 };
    return (APTR)(uintptr_t)ca_domethod(winObj, NULL, NULL, msg);
}

void c_CA_CloseWindow(APTR winObj) {
    ULONG msg[2] = { WM_CLOSE, 0 };
    (void)ca_domethod(winObj, NULL, NULL, msg);
}

ULONG c_CA_HandleInput(APTR winObj, UWORD *codePtr) {
    ULONG msg[2] = { WM_HANDLEINPUT, (ULONG)(uintptr_t)codePtr };
    return ca_domethod(winObj, NULL, NULL, msg);
}

ULONG c_LBAddNode(APTR gad, APTR win, APTR req, APTR refNode, APTR tags) {
    ULONG msg[5] = { LBM_ADDNODE, (ULONG)(uintptr_t)win, (ULONG)(uintptr_t)req, (ULONG)(uintptr_t)refNode, (ULONG)(uintptr_t)tags };
    return ca_domethod(gad, win, req, msg);
}

ULONG c_LBRemNode(APTR gad, APTR win, APTR req, APTR node) {
    ULONG msg[4] = { LBM_REMNODE, (ULONG)(uintptr_t)win, (ULONG)(uintptr_t)req, (ULONG)(uintptr_t)node };
    return ca_domethod(gad, win, req, msg);
}

ULONG c_LBEditNode(APTR gad, APTR win, APTR req, APTR node, APTR tags) {
    ULONG msg[5] = { LBM_EDITNODE, (ULONG)(uintptr_t)win, (ULONG)(uintptr_t)req, (ULONG)(uintptr_t)node, (ULONG)(uintptr_t)tags };
    return ca_domethod(gad, win, req, msg);
}

static struct List *ca_make_list_from_array(struct Library *cls, LONG alloc_lvo, ULONG txt_tag, const char **arr) {
    if (!arr || !g_sysbase) return NULL;
    struct List *l = (struct List *)am_AllocMem(sizeof(struct List), MEMF_PUBLIC | MEMF_CLEAR);
    if (!l) return NULL;
    l->lh_Head = (struct Node *)&l->lh_Tail;
    l->lh_TailPred = (struct Node *)&l->lh_Head;
    for (int i = 0; arr[i] != NULL; i++) {
        if (!cls) break;
        struct TagItem tags[2];
        tags[0].ti_Tag = txt_tag; tags[0].ti_Data = (ULONG)(uintptr_t)arr[i];
        tags[1].ti_Tag = TAG_DONE; tags[1].ti_Data = 0;
        am_regs_t r;
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)tags;
        struct Node *n = (struct Node *)(uintptr_t)__amiga_lvo_call(cls, alloc_lvo, &r);
        if (n) {
            struct Node *tail = (struct Node *)&l->lh_Tail;
            n->ln_Succ = tail;
            n->ln_Pred = l->lh_TailPred;
            l->lh_TailPred->ln_Succ = n;
            l->lh_TailPred = n;
        }
    }
    return l;
}

static void ca_free_list(struct List *l, struct Library *cls, LONG free_lvo) {
    if (!l) return;
    struct Node *n = l->lh_Head;
    while (n && n->ln_Succ) {
        struct Node *nx = n->ln_Succ;
        if (cls) {
            am_regs_t r;
            memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)n;
            (void)__amiga_lvo_call(cls, free_lvo, &r);
        }
        n = nx;
    }
    am_FreeMem(l, sizeof(struct List));
}

struct List *c_ChooserLabelsA(const char **arr)  { return ca_make_list_from_array(g_chooser,  -36, CNA_TEXT,   arr); }
void         c_FreeChooserLabels(struct List *l) { ca_free_list(l, g_chooser,  -42); }
struct List *c_ClickTabsA(const char **arr)      { return ca_make_list_from_array(g_clicktab, -36, TNA_TEXT,   arr); }
void         c_FreeClickTabs(struct List *l)     { ca_free_list(l, g_clicktab, -42); }
struct List *c_RadioButtonsA(const char **arr)   { return ca_make_list_from_array(g_radiobtn, -36, RBNA_LABEL, arr); }
void         c_FreeRadioButtons(struct List *l)  { ca_free_list(l, g_radiobtn, -42); }

AMINET_LIB_BASE_STUBS(ca, ca_init)
LVO_FN1(_ca_openwin,  c_CA_OpenWindow,     "%a0")
LVO_FN1(_ca_closewin, c_CA_CloseWindow,    "%a0")
LVO_FN2(_ca_handle,   c_CA_HandleInput,    "%a0", "%a1")
LVO_FN5(_ca_lbadd,    c_LBAddNode,         "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN4(_ca_lbrem,    c_LBRemNode,         "%a0", "%a1", "%a2", "%a3")
LVO_FN5(_ca_lbedit,   c_LBEditNode,        "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN1(_ca_ch_new,   c_ChooserLabelsA,    "%a0")
LVO_FN1(_ca_ch_free,  c_FreeChooserLabels, "%a0")
LVO_FN1(_ca_ct_new,   c_ClickTabsA,        "%a0")
LVO_FN1(_ca_ct_free,  c_FreeClickTabs,     "%a0")
LVO_FN1(_ca_rb_new,   c_RadioButtonsA,     "%a0")
LVO_FN1(_ca_rb_free,  c_FreeRadioButtons,  "%a0")

static const ULONG g_ca_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_ca_open_entry, (ULONG)_ca_close_entry, (ULONG)_ca_expunge_entry, (ULONG)_ca_extfunc_entry,
    (ULONG)_ca_openwin,  /* -30 */
    (ULONG)_ca_closewin, /* -36 */
    (ULONG)_ca_handle,   /* -42 */
    (ULONG)_ca_lbadd,    /* -48 */
    (ULONG)_ca_lbrem,    /* -54 */
    (ULONG)_ca_lbedit,   /* -60 */
    (ULONG)_ca_ch_new,   /* -66 */
    (ULONG)_ca_ch_free,  /* -72 */
    (ULONG)_ca_ct_new,   /* -78 */
    (ULONG)_ca_ct_free,  /* -84 */
    (ULONG)_ca_rb_new,   /* -90 */
    (ULONG)_ca_rb_free,  /* -96 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(ca, "classact.library", "classact 41.2 (ClassAct 2.0/3.3 compat)", 41)
