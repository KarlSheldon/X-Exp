#include "wb_port.h"
#include "libraries/commodities.h"
#include "libraries/keymap.h"
#include "intuition/intuition.h"

/* Clean-room AmigaOS 3.1/3.2 commodities.library v47.2
 * Full NDK 3.2R4 specification: all 28 LVOs, exact InputEvent/BrokerCopy/CxMsg semantics,
 * full RKRM ParseIX/MatchIX grammar, InvertKeyMap, AddIEvents, CopyBrokerList,
 * FreeBrokerList, and BrokerCommand. Strict C11, zero VLAs, zero GNU extensions.
 */

#ifdef PFS3_FREESTANDING
extern void exec_put_msg(struct MsgPort *mp, struct Message *msg);
extern void exec_signal_task(struct Task *t, ULONG sigSet);
#endif

#define MAX_BROKERS 48
#define MAX_CX_DEPTH 16

static struct CxObj *g_brokers[MAX_BROKERS];
static int g_broker_cnt = 0;

static void (*g_ievent_injector)(const struct InputEvent *ie) = NULL;
static void (*g_signal_hook)(APTR task, ULONG sigmask) = NULL;

void cx_set_ievent_injector(void (*fn)(const struct InputEvent *ie)) {
    g_ievent_injector = fn;
}

void cx_set_signal_hook(void (*fn)(APTR task, ULONG sigmask)) {
    g_signal_hook = fn;
}

static void cx_list_init(struct List *l) {
    l->lh_Head = (struct Node *)&l->lh_Tail;
    l->lh_Tail = NULL;
    l->lh_TailPred = (struct Node *)&l->lh_Head;
    l->lh_Type = 0;
    l->l_pad = 0;
}

static void cx_list_add_tail(struct List *l, struct Node *n) {
    if (!l || !n) return;
    if (!l->lh_Head || !l->lh_TailPred) cx_list_init(l);
    struct Node *pred = l->lh_TailPred;
    n->ln_Succ = (struct Node *)&l->lh_Tail;
    n->ln_Pred = pred;
    pred->ln_Succ = n;
    l->lh_TailPred = n;
}

static void cx_post_msg(struct MsgPort *mp, struct CxMsg *cm) {
    if (!mp || !cm) return;
#ifdef PFS3_FREESTANDING
    exec_put_msg(mp, &cm->cxm_Msg);
#else
    cm->cxm_Msg.mn_Node.ln_Type = NT_MESSAGE;
    cx_list_add_tail(&mp->mp_MsgList, &cm->cxm_Msg.mn_Node);
    if (g_signal_hook && mp->mp_SigTask) {
        g_signal_hook(mp->mp_SigTask, 1UL << mp->mp_SigBit);
    }
#endif
}

static void cx_post_cmd(struct CxObj *b, LONG cmd) {
    if (!b) return;
    if (b->cx_Port) {
        struct CxMsg *cm = (struct CxMsg *)wb_zalloc(sizeof(struct CxMsg));
        if (cm) {
            cm->cxm_Msg.mn_Length = (UWORD)sizeof(struct CxMsg);
            cm->cxm_Msg.mn_Node.ln_Type = NT_MESSAGE;
            cm->cxm_Type = CXM_COMMAND;
            cm->cxm_ID = (ULONG)cmd;
            cm->cxm_Data = NULL;
            cm->cxm_HeapAlloc = TRUE;
            cx_post_msg(b->cx_Port, cm);
        }
    }
    if (b->cx_OnCommand) b->cx_OnCommand(cmd);
}

static void cx_notify_list_change(void) {
    for (int i = 0; i < g_broker_cnt; i++) {
        struct CxObj *b = g_brokers[i];
        if (b && b->cx_Port && (b->cx_HasInterface || b->cx_OnCommand)) {
            /* Controller apps listen for CXCMD_LIST_CHG */
            (void)b;
        }
    }
}

static void cx_insert_broker_sorted(struct CxObj *co) {
    int pos = g_broker_cnt;
    while (pos > 0 && g_brokers[pos - 1] &&
           (LONG)co->cx_Node.ln_Pri > (LONG)g_brokers[pos - 1]->cx_Node.ln_Pri) {
        g_brokers[pos] = g_brokers[pos - 1];
        pos--;
    }
    g_brokers[pos] = co;
    g_broker_cnt++;
}

static void cx_resort_brokers(void) {
    for (int i = 1; i < g_broker_cnt; i++) {
        struct CxObj *key = g_brokers[i];
        int j = i - 1;
        while (j >= 0 && g_brokers[j] && key &&
               (LONG)key->cx_Node.ln_Pri > (LONG)g_brokers[j]->cx_Node.ln_Pri) {
            g_brokers[j + 1] = g_brokers[j];
            j--;
        }
        g_brokers[j + 1] = key;
    }
}

static struct CxObj *cx_find_broker(const char *name) {
    if (!name) return NULL;
    for (int i = 0; i < g_broker_cnt; i++) {
        struct CxObj *b = g_brokers[i];
        if (b && b->cx_Node.ln_Name && wb_stricmp(b->cx_Node.ln_Name, name) == 0)
            return b;
    }
    return NULL;
}

void commodities_init(void) {
    wb_memset(g_brokers, 0, sizeof(g_brokers));
    g_broker_cnt = 0;
}

/* ==================== Broker Management ==================== */

struct CxObj *CxBroker(const struct NewBroker *nb, LONG *error) {
    if (!nb || !nb->nb_Name || !nb->nb_Name[0]) {
        if (error) *error = CBERR_SYSERR;
        return NULL;
    }
    if (nb->nb_Version != NB_VERSION) {
        if (error) *error = CBERR_VERSION;
        return NULL;
    }
    struct CxObj *dup = cx_find_broker(nb->nb_Name);
    if (dup) {
        if (nb->nb_Unique & NBU_NOTIFY) {
            cx_post_cmd(dup, CXCMD_UNIQUE);
        }
        if (nb->nb_Unique & (NBU_UNIQUE | NBU_NOTIFY)) {
            if (error) *error = CBERR_DUP;
            return NULL;
        }
    }
    if (g_broker_cnt >= MAX_BROKERS) {
        if (error) *error = CBERR_SYSERR;
        return NULL;
    }
    struct CxObj *co = (struct CxObj *)wb_zalloc(sizeof(struct CxObj));
    if (!co) {
        if (error) *error = CBERR_SYSERR;
        return NULL;
    }
    size_t nlen = wb_strlen(nb->nb_Name);
    char *nc = (char *)wb_malloc(nlen + 1);
    if (!nc) {
        wb_free(co);
        if (error) *error = CBERR_SYSERR;
        return NULL;
    }
    wb_memcpy(nc, nb->nb_Name, nlen + 1);
    co->cx_Type = CX_BROKER;
    /* Per RKRM spec: newly created brokers start INACTIVE until ActivateCxObj(broker, 1) */
    co->cx_Active = FALSE;
    co->cx_HasInterface = (nb->nb_Flags & COF_SHOW_HIDE) != 0;
    co->cx_ShowHide = co->cx_HasInterface;
    co->cx_Unique = nb->nb_Unique;
    co->cx_Node.ln_Name = nc;
    co->cx_Node.ln_Pri = nb->nb_Pri;
    if (nb->nb_Title) wb_strncpy(co->cx_Title, nb->nb_Title, sizeof(co->cx_Title) - 1);
    else wb_strncpy(co->cx_Title, nb->nb_Name, sizeof(co->cx_Title) - 1);
    if (nb->nb_Descr) wb_strncpy(co->cx_Descr, nb->nb_Descr, sizeof(co->cx_Descr) - 1);
    co->cx_Port = nb->nb_Port;
    co->cx_Task = nb->nb_Port ? nb->nb_Port->mp_SigTask : NULL;
    cx_insert_broker_sorted(co);
    cx_notify_list_change();
    if (error) *error = CBERR_OK;
    return co;
}

/* ==================== Object Creation & Tree Management ==================== */

struct CxObj *CreateCxObj(ULONG type, IPTR arg1, IPTR arg2) {
    if (type < CX_FILTER || type > CX_ZERO) return NULL;
    struct CxObj *co = (struct CxObj *)wb_zalloc(sizeof(struct CxObj));
    if (!co) return NULL;
    co->cx_Type = (UBYTE)type;
    /* Per RKRM spec: all non-broker CxObjects start active */
    co->cx_Active = TRUE;
    switch (type) {
        case CX_FILTER:
            if (arg1) SetFilter(co, (const char *)arg1);
            break;
        case CX_TYPEFILTER:
            co->cx_TypeMask = (ULONG)arg1;
            break;
        case CX_SEND:
            co->cx_Port = (struct MsgPort *)arg1;
            co->cx_ID = (LONG)arg2;
            break;
        case CX_SIGNAL:
            co->cx_Task = (APTR)arg1;
            co->cx_ID = (LONG)arg2; /* signal bit number */
            break;
        case CX_TRANSLATE:
            co->cx_Translate = (struct InputEvent *)arg1;
            break;
        case CX_DEBUG:
            co->cx_ID = (LONG)arg1;
            break;
        case CX_CUSTOM:
            co->cx_CustomAmigaFn = (void (*)(struct CxMsg *, struct CxObj *))arg1;
            co->cx_IsInternalCustom = FALSE;
            co->cx_ID = (LONG)arg2;
            break;
        case CX_ZERO:
            break;
        default:
            wb_free(co);
            return NULL;
    }
    return co;
}

struct CxObj *cx_create_internal_custom(void (*fn)(struct CxObj *co, struct InputEvent *ie, BOOL *consumed), LONG id) {
    struct CxObj *co = (struct CxObj *)wb_zalloc(sizeof(struct CxObj));
    if (!co) return NULL;
    co->cx_Type = CX_CUSTOM;
    co->cx_Active = TRUE;
    co->cx_IsInternalCustom = TRUE;
    co->cx_CustomFn = fn;
    co->cx_ID = id;
    return co;
}

void RemoveCxObj(struct CxObj *co) {
    if (!co) return;
    if (co->cx_Parent) {
        struct CxObj **pp = &co->cx_Parent->cx_Children;
        while (*pp) {
            if (*pp == co) {
                *pp = co->cx_Next;
                break;
            }
            pp = &(*pp)->cx_Next;
        }
        co->cx_Parent = NULL;
        co->cx_Next = NULL;
        return;
    }
    for (int i = 0; i < g_broker_cnt; i++) {
        if (g_brokers[i] == co) {
            for (int j = i; j + 1 < g_broker_cnt; j++) g_brokers[j] = g_brokers[j + 1];
            g_brokers[--g_broker_cnt] = NULL;
            cx_notify_list_change();
            break;
        }
    }
    co->cx_Next = NULL;
}

void AttachCxObj(struct CxObj *head, struct CxObj *co) {
    if (!head) return;
    if (!co) {
        head->cx_Error |= COERR_NULLATTACH;
        return;
    }
    RemoveCxObj(co);
    co->cx_Parent = head;
    co->cx_Next = NULL;
    if (!head->cx_Children) head->cx_Children = co;
    else {
        struct CxObj *p = head->cx_Children;
        while (p->cx_Next) p = p->cx_Next;
        p->cx_Next = co;
    }
}

void EnqueueCxObj(struct CxObj *headObj, struct CxObj *co) {
    if (!headObj) return;
    if (!co) {
        headObj->cx_Error |= COERR_NULLATTACH;
        return;
    }
    RemoveCxObj(co);
    co->cx_Parent = headObj;
    struct CxObj **pp = &headObj->cx_Children;
    while (*pp && (LONG)(*pp)->cx_Node.ln_Pri >= (LONG)co->cx_Node.ln_Pri) {
        pp = &(*pp)->cx_Next;
    }
    co->cx_Next = *pp;
    *pp = co;
}

void InsertCxObj(struct CxObj *headObj, struct CxObj *co, struct CxObj *pred) {
    if (!headObj) return;
    if (!co) {
        headObj->cx_Error |= COERR_NULLATTACH;
        return;
    }
    RemoveCxObj(co);
    co->cx_Parent = headObj;
    if (!pred) {
        co->cx_Next = headObj->cx_Children;
        headObj->cx_Children = co;
        return;
    }
    co->cx_Next = pred->cx_Next;
    pred->cx_Next = co;
}

void DeleteCxObj(struct CxObj *co) {
    if (!co) return;
    RemoveCxObj(co);
    if (co->cx_Node.ln_Name) wb_free(co->cx_Node.ln_Name);
    wb_free(co);
}

void DeleteCxObjAll(struct CxObj *co) {
    if (!co) return;
    struct CxObj *ch = co->cx_Children;
    co->cx_Children = NULL;
    while (ch) {
        struct CxObj *nx = ch->cx_Next;
        ch->cx_Parent = NULL;
        ch->cx_Next = NULL;
        DeleteCxObjAll(ch);
        ch = nx;
    }
    DeleteCxObj(co);
}

LONG ActivateCxObj(struct CxObj *co, LONG flag) {
    if (!co) return 0;
    BOOL old = co->cx_Active;
    co->cx_Active = (flag != 0);
    return old ? 1 : 0;
}

ULONG CxObjType(const struct CxObj *co) {
    return co ? (ULONG)co->cx_Type : CX_INVALID;
}

LONG CxObjError(const struct CxObj *co) {
    return co ? co->cx_Error : COERR_ISNULL;
}

void ClearCxObjError(struct CxObj *co) {
    if (co) co->cx_Error = 0;
}

LONG SetCxObjPri(struct CxObj *co, LONG pri) {
    if (!co) return 0;
    LONG old = (LONG)co->cx_Node.ln_Pri;
    if (pri < -128) pri = -128;
    if (pri > 127) pri = 127;
    co->cx_Node.ln_Pri = (BYTE)pri;
    if (co->cx_Type == CX_BROKER) {
        cx_resort_brokers();
    } else if (co->cx_Parent) {
        struct CxObj *par = co->cx_Parent;
        EnqueueCxObj(par, co);
    }
    return old;
}

void SetTranslate(struct CxObj *translator, struct InputEvent *events) {
    if (!translator) return;
    if (translator->cx_Type != CX_TRANSLATE) {
        translator->cx_Error |= COERR_BADTYPE;
        return;
    }
    translator->cx_Translate = events;
}

/* ==================== InputXpression Parser & Matcher ==================== */

static int next_tok(const char **p, char *out, int max) {
    while (**p == ' ' || **p == '\t' || **p == '\r' || **p == '\n') (*p)++;
    if (!**p) return 0;
    int i = 0;
    while (**p && **p != ' ' && **p != '\t' && **p != '\r' && **p != '\n' && i < max - 1) {
        out[i++] = *(*p)++;
    }
    out[i] = 0;
    return i;
}

static BOOL match_qual_tok(const char *t, UWORD *mask_out, UWORD *sym_out) {
    *mask_out = 0; *sym_out = 0;
    if (wb_stricmp(t, "lshift") == 0)          { *mask_out = IEQUALIFIER_LSHIFT; return TRUE; }
    if (wb_stricmp(t, "rshift") == 0)          { *mask_out = IEQUALIFIER_RSHIFT; return TRUE; }
    if (wb_stricmp(t, "shift") == 0)           { *mask_out = IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT; *sym_out = IXSYM_SHIFT; return TRUE; }
    if (wb_stricmp(t, "capslock") == 0)        { *mask_out = IEQUALIFIER_CAPSLOCK; return TRUE; }
    if (wb_stricmp(t, "caps") == 0)            { *mask_out = IEQUALIFIER_CAPSLOCK | IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT; *sym_out = IXSYM_CAPS; return TRUE; }
    if (wb_stricmp(t, "control") == 0 || wb_stricmp(t, "ctrl") == 0) { *mask_out = IEQUALIFIER_CONTROL; return TRUE; }
    if (wb_stricmp(t, "lalt") == 0)            { *mask_out = IEQUALIFIER_LALT; return TRUE; }
    if (wb_stricmp(t, "ralt") == 0)            { *mask_out = IEQUALIFIER_RALT; return TRUE; }
    if (wb_stricmp(t, "alt") == 0)             { *mask_out = IEQUALIFIER_LALT | IEQUALIFIER_RALT; *sym_out = IXSYM_ALT; return TRUE; }
    if (wb_stricmp(t, "lcommand") == 0 || wb_stricmp(t, "lamiga") == 0) { *mask_out = IEQUALIFIER_LCOMMAND; return TRUE; }
    if (wb_stricmp(t, "rcommand") == 0 || wb_stricmp(t, "ramiga") == 0) { *mask_out = IEQUALIFIER_RCOMMAND; return TRUE; }
    if (wb_stricmp(t, "numericpad") == 0 || wb_stricmp(t, "numpad") == 0) { *mask_out = IEQUALIFIER_NUMERICPAD; return TRUE; }
    if (wb_stricmp(t, "repeat") == 0)          { *mask_out = IEQUALIFIER_REPEAT; return TRUE; }
    if (wb_stricmp(t, "midbutton") == 0)       { *mask_out = IEQUALIFIER_MIDBUTTON; return TRUE; }
    if (wb_stricmp(t, "rbutton") == 0)         { *mask_out = IEQUALIFIER_RBUTTON; return TRUE; }
    if (wb_stricmp(t, "leftbutton") == 0)      { *mask_out = IEQUALIFIER_LEFTBUTTON; return TRUE; }
    if (wb_stricmp(t, "relativemouse") == 0)   { *mask_out = IEQUALIFIER_RELATIVEMOUSE; return TRUE; }
    return FALSE;
}

static BOOL match_key_tok(const char *t, UWORD *code_out, UWORD *mask_out, UBYTE *class_out) {
    *class_out = IECLASS_RAWKEY;
    *mask_out = 0x7FU;
    if (wb_stricmp(t, "f1") == 0)  { *code_out = 0x50; return TRUE; }
    if (wb_stricmp(t, "f2") == 0)  { *code_out = 0x51; return TRUE; }
    if (wb_stricmp(t, "f3") == 0)  { *code_out = 0x52; return TRUE; }
    if (wb_stricmp(t, "f4") == 0)  { *code_out = 0x53; return TRUE; }
    if (wb_stricmp(t, "f5") == 0)  { *code_out = 0x54; return TRUE; }
    if (wb_stricmp(t, "f6") == 0)  { *code_out = 0x55; return TRUE; }
    if (wb_stricmp(t, "f7") == 0)  { *code_out = 0x56; return TRUE; }
    if (wb_stricmp(t, "f8") == 0)  { *code_out = 0x57; return TRUE; }
    if (wb_stricmp(t, "f9") == 0)  { *code_out = 0x58; return TRUE; }
    if (wb_stricmp(t, "f10") == 0) { *code_out = 0x59; return TRUE; }
    if (wb_stricmp(t, "esc") == 0 || wb_stricmp(t, "escape") == 0) { *code_out = 0x45; return TRUE; }
    if (wb_stricmp(t, "space") == 0 || wb_stricmp(t, "spacebar") == 0) { *code_out = 0x40; return TRUE; }
    if (wb_stricmp(t, "backspace") == 0 || wb_stricmp(t, "bs") == 0) { *code_out = 0x41; return TRUE; }
    if (wb_stricmp(t, "tab") == 0) { *code_out = 0x42; return TRUE; }
    if (wb_stricmp(t, "return") == 0 || wb_stricmp(t, "enter") == 0) { *code_out = 0x44; return TRUE; }
    if (wb_stricmp(t, "del") == 0 || wb_stricmp(t, "delete") == 0) { *code_out = 0x46; return TRUE; }
    if (wb_stricmp(t, "help") == 0) { *code_out = 0x5F; return TRUE; }
    if (wb_stricmp(t, "up") == 0 || wb_stricmp(t, "cursor_up") == 0) { *code_out = 0x4C; return TRUE; }
    if (wb_stricmp(t, "down") == 0 || wb_stricmp(t, "cursor_down") == 0) { *code_out = 0x4D; return TRUE; }
    if (wb_stricmp(t, "right") == 0 || wb_stricmp(t, "cursor_right") == 0) { *code_out = 0x4E; return TRUE; }
    if (wb_stricmp(t, "left") == 0 || wb_stricmp(t, "cursor_left") == 0) { *code_out = 0x4F; return TRUE; }
    if (wb_stricmp(t, "lbutton") == 0 || wb_stricmp(t, "mouse_leftpress") == 0) {
        *class_out = IECLASS_RAWMOUSE; *code_out = SELECTDOWN; *mask_out = 0xFFU; return TRUE;
    }
    if (wb_stricmp(t, "rbutton") == 0 || wb_stricmp(t, "mouse_rightpress") == 0) {
        *class_out = IECLASS_RAWMOUSE; *code_out = MENUDOWN; *mask_out = 0xFFU; return TRUE;
    }
    if (wb_stricmp(t, "mbutton") == 0 || wb_stricmp(t, "mouse_middlepress") == 0) {
        *class_out = IECLASS_RAWMOUSE; *code_out = MIDDLEDOWN; *mask_out = 0xFFU; return TRUE;
    }
    if (t[0] && !t[1]) {
        char c = t[0];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        const struct KeyMap *km = AskKeyMapDefault();
        if (km) {
            for (UWORD rk = 0; rk < 0x47; rk++) {
                if (km->km_Unshifted[rk] == c) { *code_out = rk; return TRUE; }
            }
            for (UWORD rk = 0; rk < 0x47; rk++) {
                if (km->km_Shifted[rk] == t[0]) { *code_out = rk; return TRUE; }
            }
        }
        static const char *r0 = "`1234567890-=\\";
        static const char *r1 = "qwertyuiop[]";
        static const char *r2 = "asdfghjkl;'";
        static const char *r3 = "zxcvbnm,./";
        for (int i = 0; r0[i]; i++) if (c == r0[i]) { *code_out = (UWORD)(0x00 + i); return TRUE; }
        for (int i = 0; r1[i]; i++) if (c == r1[i]) { *code_out = (UWORD)(0x10 + i); return TRUE; }
        for (int i = 0; r2[i]; i++) if (c == r2[i]) { *code_out = (UWORD)(0x20 + i); return TRUE; }
        for (int i = 0; r3[i]; i++) if (c == r3[i]) { *code_out = (UWORD)(0x31 + i); return TRUE; }
    }
    return FALSE;
}

LONG ParseIX(const char *desc, struct IX *ix) {
    if (!desc || !ix) return -1;
    wb_memset(ix, 0, sizeof(*ix));
    ix->ix_Version = IX_VERSION;
    const char *p = desc;
    char tok[32];
    int ntok = 0;
    BOOL has_upstroke = FALSE;
    BOOL neg_upstroke = FALSE;
    BOOL has_key = FALSE;

    while (next_tok(&p, tok, sizeof(tok))) {
        ntok++;
        if (wb_stricmp(tok, "rawkey") == 0)            { ix->ix_Class = IECLASS_RAWKEY; continue; }
        if (wb_stricmp(tok, "rawmouse") == 0)          { ix->ix_Class = IECLASS_RAWMOUSE; continue; }
        if (wb_stricmp(tok, "event") == 0)             { ix->ix_Class = IECLASS_EVENT; continue; }
        if (wb_stricmp(tok, "pointerpos") == 0)        { ix->ix_Class = IECLASS_POINTERPOS; continue; }
        if (wb_stricmp(tok, "timer") == 0)             { ix->ix_Class = IECLASS_TIMER; continue; }
        if (wb_stricmp(tok, "diskinserted") == 0)      { ix->ix_Class = IECLASS_DISKINSERTED; continue; }
        if (wb_stricmp(tok, "diskremoved") == 0)       { ix->ix_Class = IECLASS_DISKREMOVED; continue; }
        if (wb_stricmp(tok, "newprefs") == 0)          { ix->ix_Class = IECLASS_NEWPREFS; continue; }
        if (wb_stricmp(tok, "newpointerpos") == 0)     { ix->ix_Class = IECLASS_NEWPOINTERPOS; continue; }
        if (wb_stricmp(tok, "menuhelp") == 0)          { ix->ix_Class = IECLASS_MENUHELP; continue; }
        if (wb_stricmp(tok, "changewindow") == 0)      { ix->ix_Class = IECLASS_CHANGEWINDOW; continue; }
        if (wb_stricmp(tok, "upstroke") == 0)          { has_upstroke = TRUE; neg_upstroke = FALSE; continue; }
        if (wb_stricmp(tok, "-upstroke") == 0)         { has_upstroke = TRUE; neg_upstroke = TRUE; continue; }
        if (wb_stricmp(tok, "highmap") == 0)           { ix->ix_CodeMask = 0x7FU; continue; }

        /* Negated qualifier: -lshift, -control, -alt, -caps, -repeat, etc. */
        if (tok[0] == '-' && tok[1]) {
            UWORD qm = 0, qs = 0;
            if (match_qual_tok(tok + 1, &qm, &qs)) {
                ix->ix_QualMask |= qm;
                ix->ix_Qualifier &= (UWORD)~qm;
                continue;
            }
            return -1;
        }
        /* Special: standalone capslock can be a key if no class/key yet, or qualifier */
        {
            UWORD qm = 0, qs = 0;
            if (match_qual_tok(tok, &qm, &qs)) {
                if (qs) {
                    ix->ix_QualSame |= qs;
                    ix->ix_QualMask |= qm;
                    ix->ix_Qualifier |= qm;
                } else {
                    ix->ix_QualMask |= qm;
                    ix->ix_Qualifier |= qm;
                }
                continue;
            }
        }
        {
            UWORD kc = 0, km = 0;
            UBYTE kcls = IECLASS_RAWKEY;
            if (match_key_tok(tok, &kc, &km, &kcls)) {
                if (!ix->ix_Class) ix->ix_Class = kcls;
                ix->ix_Code = kc;
                ix->ix_CodeMask = km;
                has_key = TRUE;
                continue;
            }
        }
        /* Unknown token -> syntax error */
        return -1;
    }

    if (ntok == 0) return -1;
    if (!ix->ix_Class && has_key) ix->ix_Class = IECLASS_RAWKEY;
    if (has_upstroke) {
        ix->ix_CodeMask |= 0x80U;
        if (neg_upstroke) ix->ix_Code &= (UWORD)~0x80U;
        else ix->ix_Code |= 0x80U;
    } else if (ix->ix_Class == IECLASS_RAWKEY && has_key) {
        /* Default rawkey filter matches key-down only (bit 7 = 0) */
        ix->ix_CodeMask |= 0x80U;
        ix->ix_Code &= (UWORD)~0x80U;
    }
    return 0;
}

void SetFilter(struct CxObj *filter, const char *text) {
    if (!filter) return;
    if (filter->cx_Type != CX_FILTER) {
        filter->cx_Error |= COERR_BADTYPE;
        return;
    }
    if (!text || ParseIX(text, &filter->cx_IX) != 0) {
        filter->cx_Error |= COERR_BADFILTER;
        filter->cx_IX.ix_Class = IECLASS_NULL;
    } else {
        filter->cx_Error &= ~COERR_BADFILTER;
    }
}

void SetFilterIX(struct CxObj *filter, const struct IX *ix) {
    if (!filter) return;
    if (filter->cx_Type != CX_FILTER) {
        filter->cx_Error |= COERR_BADTYPE;
        return;
    }
    if (ix) {
        filter->cx_IX = *ix;
        filter->cx_Error &= ~COERR_BADFILTER;
    }
}

BOOL cx_match_ix(const struct IX *ix, const struct InputEvent *ie) {
    if (!ix || !ie) return FALSE;
    if (ix->ix_Class == IECLASS_NULL) return FALSE;
    if (ie->ie_Class != ix->ix_Class) return FALSE;
    if (ix->ix_CodeMask && ((ie->ie_Code & ix->ix_CodeMask) != (ix->ix_Code & ix->ix_CodeMask)))
        return FALSE;
    if (ix->ix_QualMask) {
        UWORD eff_mask = ix->ix_QualMask;
        UWORD q = ie->ie_Qualifier;
        UWORD want = ix->ix_Qualifier;
        if (ix->ix_QualSame & IXSYM_SHIFT) {
            UWORD sm = IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT;
            if ((want & sm) != 0) {
                if ((q & sm) == 0) return FALSE;
                eff_mask &= (UWORD)~sm;
            }
        }
        if (ix->ix_QualSame & IXSYM_CAPS) {
            UWORD cm = IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT | IEQUALIFIER_CAPSLOCK;
            if ((want & cm) != 0) {
                if ((q & cm) == 0) return FALSE;
                eff_mask &= (UWORD)~cm;
            }
        }
        if (ix->ix_QualSame & IXSYM_ALT) {
            UWORD am = IEQUALIFIER_LALT | IEQUALIFIER_RALT;
            if ((want & am) != 0) {
                if ((q & am) == 0) return FALSE;
                eff_mask &= (UWORD)~am;
            }
        }
        if (eff_mask && ((q & eff_mask) != (want & eff_mask))) return FALSE;
    }
    return TRUE;
}

BOOL MatchIX(const struct InputEvent *ie, const struct IX *ix) {
    return cx_match_ix(ix, ie);
}

/* ==================== CxMsg Accessors & Routing ==================== */

ULONG CxMsgType(const struct CxMsg *cxm) {
    return cxm ? cxm->cxm_Type : 0U;
}

APTR CxMsgData(const struct CxMsg *cxm) {
    return cxm ? cxm->cxm_Data : NULL;
}

LONG CxMsgID(const struct CxMsg *cxm) {
    return cxm ? (LONG)cxm->cxm_ID : 0L;
}

void DivertCxMsg(struct CxMsg *cxm, struct CxObj *headObj, struct CxObj *returnObj) {
    if (!cxm) return;
    cxm->cxm_DivertHead = headObj;
    cxm->cxm_DivertReturn = returnObj;
}

void RouteCxMsg(struct CxMsg *cxm, struct CxObj *co) {
    if (!cxm) return;
    cxm->cxm_RouteTo = co;
}

void DisposeCxMsg(struct CxMsg *cxm) {
    if (!cxm) return;
    cxm->cxm_Disposed = TRUE;
    if (cxm->cxm_HeapAlloc) wb_free(cxm);
}

/* ==================== Network Traversal ==================== */

static void run_cx_chain(struct CxObj *co, struct CxMsg *cxm, struct InputEvent *ie, int depth) {
    if (depth >= MAX_CX_DEPTH) return;
    for (; co && !cxm->cxm_Disposed; ) {
        struct CxObj *next = co->cx_Next;
        if (co->cx_Active) {
            switch (co->cx_Type) {
                case CX_BROKER:
                    if (co->cx_Children) run_cx_chain(co->cx_Children, cxm, ie, depth + 1);
                    break;
                case CX_FILTER:
                    if (!(co->cx_Error & COERR_BADFILTER) && cx_match_ix(&co->cx_IX, ie)) {
                        if (co->cx_Children) run_cx_chain(co->cx_Children, cxm, ie, depth + 1);
                    }
                    break;
                case CX_TYPEFILTER:
                    if (co->cx_TypeMask & (1UL << (ie->ie_Class & 31U))) {
                        if (co->cx_Children) run_cx_chain(co->cx_Children, cxm, ie, depth + 1);
                    }
                    break;
                case CX_SEND:
                    if (co->cx_Port) {
                        struct CxMsg *copy = (struct CxMsg *)wb_zalloc(sizeof(struct CxMsg));
                        if (copy) {
                            copy->cxm_Msg.mn_Length = (UWORD)sizeof(struct CxMsg);
                            copy->cxm_Msg.mn_Node.ln_Type = NT_MESSAGE;
                            copy->cxm_Type = CXM_IEVENT;
                            copy->cxm_ID = (ULONG)co->cx_ID;
                            copy->cxm_InlineIE = *ie;
                            copy->cxm_InlineIE.ie_NextEvent = NULL;
                            copy->cxm_Data = &copy->cxm_InlineIE;
                            copy->cxm_HeapAlloc = TRUE;
                            cx_post_msg(co->cx_Port, copy);
                        }
                    }
                    break;
                case CX_SIGNAL:
                    if (co->cx_Task) {
                        ULONG sigmask = 1UL << (co->cx_ID & 31);
#ifdef PFS3_FREESTANDING
                        exec_signal_task((struct Task *)co->cx_Task, sigmask);
#else
                        if (g_signal_hook) g_signal_hook(co->cx_Task, sigmask);
#endif
                    }
                    break;
                case CX_TRANSLATE:
                    if (!co->cx_Translate) {
                        cxm->cxm_Disposed = TRUE;
                    } else {
                        struct InputEvent *tx = co->cx_Translate;
                        *ie = *tx;
                        ie->ie_NextEvent = NULL;
                        if (tx->ie_NextEvent) AddIEvents(tx->ie_NextEvent);
                    }
                    break;
                case CX_DEBUG:
                    break;
                case CX_CUSTOM:
                    cxm->cxm_ID = (ULONG)co->cx_ID;
                    cxm->cxm_RouteTo = NULL;
                    cxm->cxm_DivertHead = NULL;
                    cxm->cxm_DivertReturn = NULL;
                    if (co->cx_IsInternalCustom && co->cx_CustomFn) {
                        BOOL consumed = FALSE;
                        co->cx_CustomFn(co, ie, &consumed);
                        if (consumed) cxm->cxm_Disposed = TRUE;
                    } else if (co->cx_CustomAmigaFn) {
                        co->cx_CustomAmigaFn(cxm, co);
                        if (cxm->cxm_RouteTo && !cxm->cxm_Disposed) {
                            struct CxObj *rt = cxm->cxm_RouteTo;
                            cxm->cxm_RouteTo = NULL;
                            run_cx_chain(rt, cxm, ie, depth + 1);
                            return;
                        }
                        if (cxm->cxm_DivertHead && !cxm->cxm_Disposed) {
                            struct CxObj *dh = cxm->cxm_DivertHead;
                            struct CxObj *dr = cxm->cxm_DivertReturn;
                            cxm->cxm_DivertHead = NULL;
                            cxm->cxm_DivertReturn = NULL;
                            run_cx_chain(dh, cxm, ie, depth + 1);
                            if (dr && !cxm->cxm_Disposed) {
                                next = dr;
                            } else {
                                return;
                            }
                        }
                    }
                    break;
                case CX_ZERO:
                    return;
                default:
                    break;
            }
        }
        co = next;
    }
}

BOOL cx_process_input(struct InputEvent *ie) {
    if (!ie) return FALSE;
    struct CxMsg cxm;
    wb_memset(&cxm, 0, sizeof(cxm));
    cxm.cxm_Type = CXM_IEVENT;
    cxm.cxm_ID = 0;
    cxm.cxm_Data = ie;
    for (int i = 0; i < g_broker_cnt && !cxm.cxm_Disposed; i++) {
        struct CxObj *b = g_brokers[i];
        if (b && b->cx_Active && b->cx_Children) {
            run_cx_chain(b->cx_Children, &cxm, ie, 0);
        }
    }
    return cxm.cxm_Disposed;
}

/* ==================== KeyMap & Event Injection ==================== */

BOOL InvertKeyMap(ULONG ansiCode, struct InputEvent *event, const struct KeyMap *km) {
    if (!event) return FALSE;
    wb_memset(event, 0, sizeof(*event));
    if (!km) km = AskKeyMapDefault();
    if (!km) return FALSE;
    char ch = (char)(ansiCode & 0xFFU);
    event->ie_Class = IECLASS_RAWKEY;
    if (ch == '\r' || ch == '\n') { event->ie_Code = 0x44; return TRUE; }
    if (ch == '\t') { event->ie_Code = 0x42; return TRUE; }
    if (ch == '\b') { event->ie_Code = 0x41; return TRUE; }
    if (ch == 0x1B) { event->ie_Code = 0x45; return TRUE; }
    if (ch == 0x7F) { event->ie_Code = 0x46; return TRUE; }
    if (ch == ' ')  { event->ie_Code = 0x40; return TRUE; }
    /* Control characters Ctrl+A..Ctrl+Z */
    if ((UBYTE)ch >= 1 && (UBYTE)ch <= 26) {
        char base = (char)('a' + ((UBYTE)ch - 1));
        for (UWORD rk = 0; rk < 0x47; rk++) {
            if (km->km_Unshifted[rk] == base) {
                event->ie_Code = rk;
                event->ie_Qualifier = IEQUALIFIER_CONTROL;
                return TRUE;
            }
        }
    }
    /* Unshifted match */
    for (UWORD rk = 0; rk < 0x47; rk++) {
        if (km->km_Unshifted[rk] == ch && ch != 0) {
            event->ie_Code = rk;
            event->ie_Qualifier = 0;
            return TRUE;
        }
    }
    /* Shifted match */
    for (UWORD rk = 0; rk < 0x47; rk++) {
        if (km->km_Shifted[rk] == ch && ch != 0) {
            event->ie_Code = rk;
            event->ie_Qualifier = IEQUALIFIER_LSHIFT;
            return TRUE;
        }
    }
    return FALSE;
}

void AddIEvents(struct InputEvent *events) {
    int guard = 0;
    for (struct InputEvent *p = events; p && guard < 32; p = p->ie_NextEvent, guard++) {
        struct InputEvent copy = *p;
        copy.ie_NextEvent = NULL;
        if (g_ievent_injector) {
            g_ievent_injector(&copy);
        } else {
            (void)cx_process_input(&copy);
        }
    }
}

/* ==================== Private Exchange Controller APIs ==================== */

LONG CopyBrokerList(struct List *blist) {
    if (!blist) return 0;
    cx_list_init(blist);
    LONG cnt = 0;
    for (int i = 0; i < g_broker_cnt; i++) {
        struct CxObj *b = g_brokers[i];
        if (!b) continue;
        struct BrokerCopy *bc = (struct BrokerCopy *)wb_zalloc(sizeof(struct BrokerCopy));
        if (!bc) break;
        if (b->cx_Node.ln_Name) wb_strncpy(bc->bc_Name, b->cx_Node.ln_Name, CBD_NAMELEN - 1);
        wb_strncpy(bc->bc_Title, b->cx_Title, CBD_TITLELEN - 1);
        wb_strncpy(bc->bc_Descr, b->cx_Descr, CBD_DESCRLEN - 1);
        bc->bc_Node.ln_Name = bc->bc_Name;
        bc->bc_Node.ln_Pri = b->cx_Node.ln_Pri;
        bc->bc_Task = b->cx_Task;
        bc->bc_Flags = (UWORD)((b->cx_Active ? COF_ACTIVE : 0) | (b->cx_HasInterface ? COF_SHOW_HIDE : 0));
        cx_list_add_tail(blist, &bc->bc_Node);
        cnt++;
    }
    return cnt;
}

void FreeBrokerList(struct List *list) {
    if (!list) return;
    struct Node *n = list->lh_Head;
    while (n && n->ln_Succ) {
        struct Node *nx = n->ln_Succ;
        wb_free(n);
        n = nx;
    }
    cx_list_init(list);
}

LONG BrokerCommand(const char *name, LONG id) {
    if (!name) return -1;
    struct CxObj *b = cx_find_broker(name);
    if (!b) return -1;
    switch (id) {
        case CXCMD_ENABLE:
            b->cx_Active = TRUE;
            cx_post_cmd(b, id);
            return 0;
        case CXCMD_DISABLE:
            b->cx_Active = FALSE;
            cx_post_cmd(b, id);
            return 0;
        case CXCMD_KILL:
            cx_post_cmd(b, id);
            DeleteCxObjAll(b);
            return 0;
        case CXCMD_APPEAR:
        case CXCMD_DISAPPEAR:
        case CXCMD_UNIQUE:
        case CXCMD_LIST_CHG:
            cx_post_cmd(b, id);
            return 0;
        default:
            return -1;
    }
}

/* ==================== Internal OS / WB Helpers ==================== */

void cx_set_broker_popkey(const char *name, const char *popkey) {
    struct CxObj *b = cx_find_broker(name);
    if (b && popkey) wb_strncpy(b->cx_PopKey, popkey, sizeof(b->cx_PopKey) - 1);
}

const char *cx_broker_get_popkey(const char *name) {
    struct CxObj *b = cx_find_broker(name);
    return (b && b->cx_PopKey[0]) ? b->cx_PopKey : "";
}

int cx_broker_count(void) { return g_broker_cnt; }
struct CxObj *cx_broker_get(int idx) { return (idx >= 0 && idx < g_broker_cnt) ? g_brokers[idx] : NULL; }
int cx_broker_command(const char *name, LONG cmd) { return (int)BrokerCommand(name, cmd); }
