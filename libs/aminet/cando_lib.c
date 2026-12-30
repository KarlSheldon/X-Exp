/* Clean-room cando.library v3.0 (on-disk Amiga Hunk shared library).
 * Runtime support for thin CanDo v3 executables (which locate their embedded
 * IFF FORM....DECK hunk in the calling task's SegList and call LVO -30).
 * 17 public LVOs (-30..-126).
 * 0 B ROM cost — staged into SYS:Libs/cando.library.
 */
#include "aminet_lib_common.h"

/* Exact 46-byte CanDoBase layout */
struct CanDoBase {
    struct Library  Lib;            /*  0..33 */
    APTR            SegList;        /* 34..37 */
    struct Library *DOSBase;        /* 38..41 */
    struct Library *IntuitionBase;  /* 42..45 */
};

_Static_assert(sizeof(struct CanDoBase) == 46, "CanDoBase must be 46 bytes");

/* Intuition / GadTools / Graphics constants (exact AmigaOS NDK values) */
#define NDK_WA_DUMMY    (TAG_USER + 99U)
#define WA_Left         (NDK_WA_DUMMY + 0x01U)
#define WA_Top          (NDK_WA_DUMMY + 0x02U)
#define WA_Width        (NDK_WA_DUMMY + 0x03U)
#define WA_Height       (NDK_WA_DUMMY + 0x04U)
#define WA_IDCMP        (NDK_WA_DUMMY + 0x07U)
#define WA_Flags        (NDK_WA_DUMMY + 0x08U)
#define WA_Gadgets      (NDK_WA_DUMMY + 0x09U)
#define WA_Title        (NDK_WA_DUMMY + 0x0BU)
#define WA_PubScreen    (NDK_WA_DUMMY + 0x16U)
#define WA_DragBar      (NDK_WA_DUMMY + 0x1FU)
#define WA_DepthGadget  (NDK_WA_DUMMY + 0x20U)
#define WA_CloseGadget  (NDK_WA_DUMMY + 0x21U)
#define WA_Activate     (NDK_WA_DUMMY + 0x26U)
#define WA_SmartRefresh (NDK_WA_DUMMY + 0x2AU)

#define IDCMP_REFRESHWINDOW 0x00000004UL
#define IDCMP_GADGETUP      0x00000040UL
#define IDCMP_CLOSEWINDOW   0x00000200UL
#define IDCMP_VANILLAKEY    0x00200000UL

#define BUTTON_KIND 1UL
#define PLACETEXT_IN 0x0010UL

#define MEMF_CHIP 0x0002U
#define MEMF_FAST 0x0004U

#define SIGBREAKF_CTRL_C 0x00001000UL

struct NewGadget {
    WORD ng_LeftEdge, ng_TopEdge;
    WORD ng_Width, ng_Height;
    UBYTE *ng_GadgetText;
    APTR ng_TextAttr;
    UWORD ng_GadgetID;
    ULONG ng_Flags;
    APTR ng_VisualInfo;
    APTR ng_UserData;
};

struct CDIntuiMessage {
    struct Message im_Msg;
    ULONG Class;
    UWORD Code;
    UWORD Qualifier;
    APTR  IAddress;
    WORD  MouseX;
    WORD  MouseY;
    ULONG Seconds;
    ULONG Micros;
    APTR  IDCMPWindow;
    APTR  SpecialLink;
};

struct CDGadget {
    struct CDGadget *NextGadget;
    WORD LeftEdge, TopEdge;
    WORD Width, Height;
    UWORD Flags;
    UWORD Activation;
    UWORD GadgetType;
    APTR  GadgetRender;
    APTR  SelectRender;
    APTR  GadgetText;
    LONG  MutualExclude;
    APTR  SpecialInfo;
    UWORD GadgetID;
    APTR  UserData;
};

struct CDWindow {
    struct CDWindow *NextWindow;
    WORD LeftEdge, TopEdge;
    WORD Width, Height;
    WORD MouseY, MouseX;
    WORD MinWidth, MinHeight;
    UWORD MaxWidth, MaxHeight;
    ULONG Flags;
    APTR MenuStrip;
    UBYTE *Title;
    APTR FirstRequest;
    APTR DMRequest;
    BYTE ReqCount;
    APTR WScreen;
    APTR RPort;
    BYTE BorderLeft, BorderTop, BorderRight, BorderBottom;
    APTR BorderRPort;
    struct CDGadget *FirstGadget;
    APTR Parent, Descendant;
    UWORD *Pointer;
    BYTE PtrHeight, PtrWidth;
    BYTE XOffset, YOffset;
    ULONG IDCMPFlags;
    struct MsgPort *UserPort;
    /* ... rest not accessed */
};

struct CDScreen {
    struct CDScreen *NextScreen;
    struct CDWindow *FirstWindow;
    WORD LeftEdge, TopEdge;
    WORD Width, Height;
    WORD MouseY, MouseX;
    UWORD Flags;
    UBYTE *Title;
    UBYTE *DefaultTitle;
    BYTE BarHeight, BarVBorder, BarHBorder, MenuVBorder, MenuHBorder;
    BYTE WBorTop, WBorLeft, WBorRight, WBorBottom;
    APTR Font;
    /* ... rest not accessed */
};

/* Clean-room parsed deck metadata */
#define CD_MAX_CARDS   16
#define CD_MAX_BUTTONS 8
#define CD_MAX_VARS    16

struct CanDoDeck {
    ULONG magic; /* 'CDDK' */
    char  path[128];
    char  name[64];
    char  anno[64];
    char  title[64];
    WORD  win_left;
    WORD  win_top;
    WORD  win_width;
    WORD  win_height;
    ULONG card_count;
    ULONG active_card;
    char  cards[CD_MAX_CARDS][32];
    ULONG btn_count;
    char  buttons[CD_MAX_BUTTONS][32];
    ULONG audio_hunks;
    ULONG image_hunks;
    UBYTE *owned_buf;
    ULONG owned_len;
    const UBYTE *raw;
    ULONG raw_len;
};

#define CDDK_MAGIC 0x4344444BUL

struct CDVar {
    char key[32];
    char val[64];
    int  used;
};

static struct CanDoBase *g_cd = NULL;
static struct Library   *g_gfx = NULL;
static struct Library   *g_gt = NULL;
static struct CanDoDeck *g_active_deck = NULL;
static struct CDVar      g_vars[CD_MAX_VARS];
static APTR              g_callback = NULL;

/* Exec / Intuition / Graphics / GadTools helpers */
static inline APTR cd_FindTask(void) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    return (APTR)(uintptr_t)__amiga_lvo_call(g_sysbase, -294, &r);
}
static inline ULONG cd_AvailMem(ULONG reqs) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = reqs;
    return __amiga_lvo_call(g_sysbase, -216, &r);
}
static inline ULONG cd_Wait(ULONG sigmask) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = sigmask;
    return __amiga_lvo_call(g_sysbase, -318, &r);
}
static inline APTR cd_LockPubScreen(CONST_STRPTR name) {
    if (!g_cd || !g_cd->IntuitionBase) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_cd->IntuitionBase, -510, &r);
}
static inline void cd_UnlockPubScreen(CONST_STRPTR name, APTR scr) {
    if (!g_cd || !g_cd->IntuitionBase || !scr) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    r.a[1] = (ULONG)(uintptr_t)scr;
    (void)__amiga_lvo_call(g_cd->IntuitionBase, -516, &r);
}
static inline struct CDWindow *cd_OpenWindowTagList(struct TagItem *tags) {
    if (!g_cd || !g_cd->IntuitionBase) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)tags;
    return (struct CDWindow *)(uintptr_t)__amiga_lvo_call(g_cd->IntuitionBase, -606, &r);
}
static inline void cd_CloseWindow(struct CDWindow *win) {
    if (!g_cd || !g_cd->IntuitionBase || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    (void)__amiga_lvo_call(g_cd->IntuitionBase, -72, &r);
}
static inline APTR cd_GetVisualInfoA(APTR scr) {
    if (!g_gt || !scr) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)scr;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_gt, -126, &r);
}
static inline void cd_FreeVisualInfo(APTR vi) {
    if (!g_gt || !vi) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)vi;
    (void)__amiga_lvo_call(g_gt, -132, &r);
}
static inline APTR cd_CreateContext(struct CDGadget **glistp) {
    if (!g_gt || !glistp) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)glistp;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_gt, -114, &r);
}
static inline APTR cd_CreateGadgetA(ULONG kind, APTR prev, struct NewGadget *ng, struct TagItem *tags) {
    if (!g_gt || !prev || !ng) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = kind;
    r.a[0] = (ULONG)(uintptr_t)prev;
    r.a[1] = (ULONG)(uintptr_t)ng;
    r.a[2] = (ULONG)(uintptr_t)tags;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_gt, -30, &r);
}
static inline void cd_FreeGadgets(APTR glist) {
    if (!g_gt || !glist) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)glist;
    (void)__amiga_lvo_call(g_gt, -36, &r);
}
static inline struct CDIntuiMessage *cd_GT_GetIMsg(struct MsgPort *mp) {
    if (!g_gt || !mp) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)mp;
    return (struct CDIntuiMessage *)(uintptr_t)__amiga_lvo_call(g_gt, -72, &r);
}
static inline void cd_GT_ReplyIMsg(struct CDIntuiMessage *im) {
    if (!g_gt || !im) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)im;
    (void)__amiga_lvo_call(g_gt, -78, &r);
}
static inline void cd_GT_RefreshWindow(struct CDWindow *win) {
    if (!g_gt || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    (void)__amiga_lvo_call(g_gt, -84, &r);
}
static inline void cd_GT_BeginRefresh(struct CDWindow *win) {
    if (!g_gt || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    (void)__amiga_lvo_call(g_gt, -90, &r);
}
static inline void cd_GT_EndRefresh(struct CDWindow *win, LONG complete) {
    if (!g_gt || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win; r.d[0] = (ULONG)complete;
    (void)__amiga_lvo_call(g_gt, -96, &r);
}
static inline void cd_SetAPen(APTR rp, ULONG pen) {
    if (!g_gfx || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = pen;
    (void)__amiga_lvo_call(g_gfx, -342, &r);
}
static inline void cd_SetBPen(APTR rp, ULONG pen) {
    if (!g_gfx || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = pen;
    (void)__amiga_lvo_call(g_gfx, -348, &r);
}
static inline void cd_SetDrMd(APTR rp, ULONG md) {
    if (!g_gfx || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = md;
    (void)__amiga_lvo_call(g_gfx, -354, &r);
}
static inline void cd_RectFill(APTR rp, LONG x1, LONG y1, LONG x2, LONG y2) {
    if (!g_gfx || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp;
    r.d[0] = (ULONG)x1; r.d[1] = (ULONG)y1;
    r.d[2] = (ULONG)x2; r.d[3] = (ULONG)y2;
    (void)__amiga_lvo_call(g_gfx, -306, &r);
}
static inline void cd_Move(APTR rp, LONG x, LONG y) {
    if (!g_gfx || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)y;
    (void)__amiga_lvo_call(g_gfx, -240, &r);
}
static inline void cd_Text(APTR rp, CONST_STRPTR s, ULONG len) {
    if (!g_gfx || !rp || !s || !len) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.a[0] = (ULONG)(uintptr_t)s; r.d[0] = len;
    (void)__amiga_lvo_call(g_gfx, -60, &r);
}
static inline void cd_Draw(APTR rp, LONG x, LONG y) {
    if (!g_gfx || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)y;
    (void)__amiga_lvo_call(g_gfx, -246, &r);
}

static void cd_draw_str(APTR rp, LONG x, LONG y, ULONG pen, CONST_STRPTR s) {
    if (!s || !s[0]) return;
    cd_SetAPen(rp, pen);
    cd_Move(rp, x, y);
    cd_Text(rp, s, am_strlen(s));
}

static void cd_format_kb(ULONG bytes, char *out, ULONG out_sz) {
    char num[16];
    am_ultoa(bytes / 1024U, num, 10);
    am_strncpy(out, num, out_sz);
    if (am_strlen(out) + 4 < out_sz) am_strcat(out, " KB");
}

struct Library *cando_init(struct CanDoBase *cb, APTR seg, struct Library *sysbase) {
    g_sysbase = sysbase;
    g_cd = cb;
    cb->Lib.lib_Version = 3;
    cb->Lib.lib_Revision = 0;
    cb->SegList = seg;
    cb->DOSBase = am_OpenLibrary("dos.library", 36);
    cb->IntuitionBase = am_OpenLibrary("intuition.library", 36);
    g_gfx = am_OpenLibrary("graphics.library", 36);
    g_gt = am_OpenLibrary("gadtools.library", 36);
    memset(g_vars, 0, sizeof(g_vars));
    g_active_deck = NULL;
    g_callback = NULL;
    return &cb->Lib;
}

/* ==================== Clean-Room IFF FORM....DECK Parser ==================== */

static void cd_add_button_unique(struct CanDoDeck *d, const char *label) {
    if (!d || !label || !label[0] || d->btn_count >= CD_MAX_BUTTONS) return;
    ULONG len = am_strlen(label);
    if (len < 2 || len > 24) return;
    for (ULONG i = 0; i < d->btn_count; i++) {
        if (am_stricmp(d->buttons[i], label) == 0) return;
    }
    am_strncpy(d->buttons[d->btn_count], label, sizeof(d->buttons[0]));
    d->btn_count++;
}

static int cd_parse_u16_pair_after_marker(const UBYTE *p, ULONG rem, UWORD *a, UWORD *b) {
    int found = 0;
    UWORD vals[2] = { 0, 0 };
    for (ULONG i = 0; i + 4 <= rem && found < 2; i++) {
        if (p[i] == 0x01 && p[i + 1] == 0x08) {
            vals[found++] = am_rd16be(p + i + 2);
            i += 3;
        }
    }
    if (found == 2) {
        *a = vals[0];
        *b = vals[1];
        return 1;
    }
    return 0;
}

static void cd_copy_cstr(char *dst, ULONG dst_sz, const UBYTE *src, ULONG max_src) {
    ULONG n = 0;
    while (n + 1 < dst_sz && n < max_src && src[n] != 0) {
        UBYTE c = src[n];
        dst[n] = (c >= 0x20 && c <= 0x7E) ? (char)c : ' ';
        n++;
    }
    dst[n] = '\0';
}

static int cd_has_substr_icase(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    for (ULONG i = 0; hay[i]; i++) {
        ULONG j = 0;
        while (hay[i + j] && needle[j] &&
               am_tolower(hay[i + j]) == am_tolower(needle[j])) {
            j++;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

static int cd_is_likely_button_label(const char *s) {
    if (!s) return 0;
    ULONG l = am_strlen(s);
    if (l < 3 || l > 20) return 0;
    /* Filter out internal tokens/script keywords */
    if (cd_has_substr_icase(s, "routine") || cd_has_substr_icase(s, "userwindow") ||
        cd_has_substr_icase(s, "button_") || cd_has_substr_icase(s, "menuitem") ||
        cd_has_substr_icase(s, "timer_") || cd_has_substr_icase(s, "proportional") ||
        cd_has_substr_icase(s, "topaz") || cd_has_substr_icase(s, "thinpaz") ||
        cd_has_substr_icase(s, "buffer") || cd_has_substr_icase(s, "=") ||
        cd_has_substr_icase(s, "(") || cd_has_substr_icase(s, "||") ||
        cd_has_substr_icase(s, ":")) {
        return 0;
    }
    return 1;
}

static void cd_parse_reso(struct CanDoDeck *d, const UBYTE *reso, ULONG rlen) {
    for (ULONG i = 0; i + 4 <= rlen; i++) {
        /* 0xC3A1: card name */
        if (reso[i] == 0xC3 && reso[i + 1] == 0xA1 && d->card_count < CD_MAX_CARDS) {
            cd_copy_cstr(d->cards[d->card_count], sizeof(d->cards[0]),
                         reso + i + 2, rlen - (i + 2));
            if (d->cards[d->card_count][0]) d->card_count++;
            continue;
        }
        /* Window property record tags inside UserWindow */
        if (i + 8 <= rlen && reso[i] == 0x00 && reso[i + 1] == 0x00 && reso[i + 2] == 0x02) {
            UBYTE sub = reso[i + 3];
            ULONG rem = rlen - (i + 4);
            if (sub == 0x79 && d->win_left == 0 && d->win_top == 0 && rem >= 12) {
                UWORD x = 0, y = 0;
                if (cd_parse_u16_pair_after_marker(reso + i + 4, rem < 24 ? rem : 24, &x, &y)) {
                    if (x < 1024 && y < 768) { d->win_left = (WORD)x; d->win_top = (WORD)y; }
                }
            } else if (sub == 0x7F && d->win_width == 0 && d->win_height == 0 && rem >= 12) {
                UWORD w = 0, h = 0;
                if (cd_parse_u16_pair_after_marker(reso + i + 4, rem < 24 ? rem : 24, &w, &h)) {
                    if (w >= 64 && w <= 1024 && h >= 48 && h <= 768) {
                        d->win_width = (WORD)w;
                        d->win_height = (WORD)h;
                    }
                }
            } else if (sub == 0x86 && d->title[0] == '\0' && rem >= 8) {
                /* Find 0x0003 string tag shortly after 0x00000286 */
                for (ULONG k = 0; k + 4 < (rem < 16 ? rem : 16); k++) {
                    if (reso[i + 4 + k] == 0x00 && reso[i + 4 + k + 1] == 0x03) {
                        cd_copy_cstr(d->title, sizeof(d->title),
                                     reso + i + 4 + k + 2, rlen - (i + 4 + k + 2));
                        break;
                    }
                }
            }
        }
    }

    /* Extract concise button labels from RESO 0x0003 string records */
    for (ULONG i = 0; i + 6 <= rlen && d->btn_count < 4; i++) {
        if (reso[i] == 0x00 && reso[i + 1] == 0x03) {
            char tmp[32];
            cd_copy_cstr(tmp, sizeof(tmp), reso + i + 2, rlen - (i + 2));
            if (d->title[0] && am_stricmp(tmp, d->title) == 0) continue;
            if (cd_is_likely_button_label(tmp)) {
                if (cd_has_substr_icase(tmp, "start") ||
                    cd_has_substr_icase(tmp, "quit") ||
                    cd_has_substr_icase(tmp, "close") ||
                    cd_has_substr_icase(tmp, "change") ||
                    cd_has_substr_icase(tmp, "goto") ||
                    cd_has_substr_icase(tmp, "fonts") ||
                    cd_has_substr_icase(tmp, "about") ||
                    cd_has_substr_icase(tmp, "help") ||
                    cd_has_substr_icase(tmp, "open") ||
                    cd_has_substr_icase(tmp, "save")) {
                    cd_add_button_unique(d, tmp);
                }
            }
        }
    }
    if (d->btn_count == 0) {
        cd_add_button_unique(d, "Info");
    }
    /* Always ensure an explicit Close/Quit button exists */
    int has_quit = 0;
    for (ULONG i = 0; i < d->btn_count; i++) {
        if (am_stricmp(d->buttons[i], "Quit") == 0 ||
            am_stricmp(d->buttons[i], "Quit.") == 0 ||
            am_stricmp(d->buttons[i], "Close") == 0) {
            has_quit = 1;
            break;
        }
    }
    if (!has_quit && d->btn_count < CD_MAX_BUTTONS) {
        cd_add_button_unique(d, "Close");
    }
}

static struct CanDoDeck *cd_parse_deck(const UBYTE *buf, ULONG len) {
    if (!buf || len < 12) return NULL;
    if (buf[0] != 'F' || buf[1] != 'O' || buf[2] != 'R' || buf[3] != 'M' ||
        buf[8] != 'D' || buf[9] != 'E' || buf[10] != 'C' || buf[11] != 'K') {
        return NULL;
    }
    struct CanDoDeck *d = (struct CanDoDeck *)am_AllocMem(sizeof(*d), MEMF_PUBLIC | MEMF_CLEAR);
    if (!d) return NULL;
    d->magic = CDDK_MAGIC;
    d->raw = buf;
    d->raw_len = len;

    ULONG name_idx = 0;
    ULONG pos = 12;
    while (pos + 8 <= len) {
        ULONG tag = am_rd32be(buf + pos);
        ULONG csz = am_rd32be(buf + pos + 4);
        pos += 8;
        if (pos + csz > len) break;
        if (tag == 0x4E414D45UL) { /* NAME */
            if (name_idx == 0) cd_copy_cstr(d->path, sizeof(d->path), buf + pos, csz);
            else if (name_idx == 1) cd_copy_cstr(d->name, sizeof(d->name), buf + pos, csz);
            name_idx++;
        } else if (tag == 0x414E4E4FUL) { /* ANNO */
            cd_copy_cstr(d->anno, sizeof(d->anno), buf + pos, csz);
        } else if (tag == 0x5245534FUL) { /* RESO */
            cd_parse_reso(d, buf + pos, csz);
        }
        pos += csz + (csz & 1U);
    }
    if (d->name[0] == '\0') {
        if (d->title[0]) am_strncpy(d->name, d->title, sizeof(d->name));
        else am_strcpy(d->name, "CanDo Deck");
    }
    if (d->title[0] == '\0') am_strncpy(d->title, d->name, sizeof(d->title));
    if (d->btn_count == 0) cd_add_button_unique(d, "Close");
    return d;
}

static void cd_free_deck(struct CanDoDeck *d) {
    if (!d || d->magic != CDDK_MAGIC) return;
    if (d->owned_buf && d->owned_len) am_FreeMem(d->owned_buf, d->owned_len);
    d->magic = 0;
    if (g_active_deck == d) g_active_deck = NULL;
    am_FreeMem(d, sizeof(*d));
}

/* Locate embedded FORM....DECK hunk inside caller's SegList BPTR chain */
static const UBYTE *cd_find_embedded_deck(BPTR start_seg, ULONG *deck_len_out,
                                          ULONG *audio_cnt, ULONG *image_cnt) {
    const UBYTE *deck = NULL;
    ULONG dlen = 0, ac = 0, ic = 0;
    BPTR seg = start_seg;
    int guard = 0;
    while (seg && guard++ < 64) {
        ULONG addr = seg << 2;
        if (addr < 0x1000U || addr >= 0xF8000000U) break;
        const ULONG *hdr = (const ULONG *)(uintptr_t)addr;
        BPTR next = hdr[0];
        ULONG total = *(hdr - 1);
        const UBYTE *payload = (const UBYTE *)(hdr + 1);
        ULONG plen = (total > 8U && total <= 4U * 1024U * 1024U) ? (total - 8U) : 0U;
        if (plen >= 12U &&
            payload[0] == 'F' && payload[1] == 'O' && payload[2] == 'R' && payload[3] == 'M') {
            if (payload[8] == 'D' && payload[9] == 'E' && payload[10] == 'C' && payload[11] == 'K') {
                if (!deck) { deck = payload; dlen = plen; }
            } else if (payload[8] == '8' && payload[9] == 'S' && payload[10] == 'V' && payload[11] == 'X') {
                ac++;
            } else if (payload[8] == 'I' && payload[9] == 'L' && payload[10] == 'B' && payload[11] == 'M') {
                ic++;
            }
        }
        seg = next;
    }
    if (deck_len_out) *deck_len_out = dlen;
    if (audio_cnt) *audio_cnt = ac;
    if (image_cnt) *image_cnt = ic;
    return deck;
}

static struct CanDoDeck *cd_load_deck_file(CONST_STRPTR path) {
    if (!g_cd || !g_cd->DOSBase || !path || !path[0]) return NULL;
    BPTR fh = am_dos_Open(g_cd->DOSBase, path, 1005);
    if (!fh) return NULL;
    am_dos_Seek(g_cd->DOSBase, fh, 0, 1);
    LONG fsz = am_dos_Seek(g_cd->DOSBase, fh, 0, -1);
    if (fsz < 12 || fsz > 4 * 1024 * 1024) {
        am_dos_Close(g_cd->DOSBase, fh);
        return NULL;
    }
    UBYTE *buf = (UBYTE *)am_AllocMem((ULONG)fsz, MEMF_PUBLIC);
    if (!buf) { am_dos_Close(g_cd->DOSBase, fh); return NULL; }
    LONG got = am_dos_Read(g_cd->DOSBase, fh, buf, fsz);
    am_dos_Close(g_cd->DOSBase, fh);
    if (got != fsz) { am_FreeMem(buf, (ULONG)fsz); return NULL; }
    struct CanDoDeck *d = cd_parse_deck(buf, (ULONG)fsz);
    if (!d) { am_FreeMem(buf, (ULONG)fsz); return NULL; }
    d->owned_buf = buf;
    d->owned_len = (ULONG)fsz;
    return d;
}

static void cd_render_deck_panel(struct CDWindow *win, struct CanDoDeck *d, const char *status_line) {
    if (!win || !win->RPort || !d) return;
    APTR rp = win->RPort;
    LONG lx = (LONG)win->BorderLeft + 8;
    LONG ty = (LONG)win->BorderTop + 6;
    LONG rw = (LONG)win->Width - (LONG)win->BorderLeft - (LONG)win->BorderRight - 16;
    LONG rh = (LONG)win->Height - (LONG)win->BorderTop - (LONG)win->BorderBottom - 36;
    if (rw < 80) rw = 80;
    if (rh < 52) rh = 52;

    cd_SetDrMd(rp, 0 /* JAM1 */);
    cd_SetAPen(rp, 0);
    cd_RectFill(rp, lx, ty, lx + rw - 1, ty + rh - 1);

    /* Crisp beveled content frame */
    cd_SetAPen(rp, 2);
    cd_Move(rp, lx, ty + rh - 1); cd_Draw(rp, lx, ty); cd_Draw(rp, lx + rw - 1, ty);
    cd_SetAPen(rp, 1);
    cd_Move(rp, lx + rw - 1, ty + 1); cd_Draw(rp, lx + rw - 1, ty + rh - 1); cd_Draw(rp, lx + 1, ty + rh - 1);

    char line[96];
    char num[16];
    LONG y = ty + 14;

    /* Deck heading */
    am_strcpy(line, "Deck: ");
    am_strcat(line, d->name);
    cd_draw_str(rp, lx + 8, y, 1, line);
    y += 12;

    /* Active card */
    am_strcpy(line, "Card: ");
    if (d->card_count > 0 && d->active_card < d->card_count) am_strcat(line, d->cards[d->active_card]);
    else am_strcat(line, "Card_1");
    cd_draw_str(rp, lx + 8, y, 1, line);
    y += 12;

    /* Resources summary */
    am_strcpy(line, "Resources: ");
    am_ultoa(d->card_count ? d->card_count : 1, num, 10);
    am_strcat(line, num); am_strcat(line, " card, ");
    am_ultoa(d->audio_hunks, num, 10);
    am_strcat(line, num); am_strcat(line, " 8SVX, ");
    am_ultoa(d->image_hunks, num, 10);
    am_strcat(line, num); am_strcat(line, " ILBM");
    cd_draw_str(rp, lx + 8, y, 1, line);
    y += 14;

    /* Context-aware readout for known deck utilities */
    if (cd_has_substr_icase(d->name, "mem") || cd_has_substr_icase(d->title, "mem")) {
        char chip[24], fast[24];
        cd_format_kb(cd_AvailMem(MEMF_CHIP), chip, sizeof(chip));
        cd_format_kb(cd_AvailMem(MEMF_FAST), fast, sizeof(fast));
        am_strcpy(line, "Chip: "); am_strcat(line, chip);
        am_strcat(line, "   Fast: "); am_strcat(line, fast);
        cd_draw_str(rp, lx + 8, y, 3, line);
        y += 12;
    } else if (cd_has_substr_icase(d->name, "font") || cd_has_substr_icase(d->title, "font")) {
        cd_draw_str(rp, lx + 8, y, 3, "Fonts: SYS:Fonts  (topaz/8 ready)");
        y += 12;
    } else if (d->anno[0]) {
        am_strcpy(line, "Format: "); am_strcat(line, d->anno);
        cd_draw_str(rp, lx + 8, y, 3, line);
        y += 12;
    }

    if (status_line && status_line[0] && y < ty + rh - 6) {
        cd_draw_str(rp, lx + 8, ty + rh - 8, 1, status_line);
    }
}

/* LVO -30: CanDoRunDeck(d0=arglen, a0=argptr, d3=wb_msg, a6=CanDoBase) */
LONG c_CanDoRunDeck(LONG arglen, STRPTR argptr, APTR wb_msg, struct CanDoBase *cb) {
    if (!cb) cb = g_cd;
    if (!cb || !cb->IntuitionBase || !g_gfx || !g_gt) return 20;

    BPTR seg = 0;
    const UBYTE *pr = (const UBYTE *)cd_FindTask();
    BPTR cli_b = pr ? *(const BPTR *)(pr + 172) : 0; /* Process->pr_CLI */
    if (cli_b) {
        const UBYTE *cli = (const UBYTE *)(uintptr_t)(cli_b << 2);
        seg = *(const BPTR *)(cli + 60); /* CommandLineInterface->cli_Module */
    } else if (wb_msg) {
        /* WBStartup->sm_Segment is at offset +24 (only valid when pr_CLI == 0!) */
        seg = *(const BPTR *)((const UBYTE *)wb_msg + 24);
    }
    if (!seg && pr) {
        /* Process->pr_SegList is at offset +128 */
        BPTR seglist_b = *(const BPTR *)(pr + 128);
        if (seglist_b) {
            const BPTR *arr = (const BPTR *)(uintptr_t)(seglist_b << 2);
            seg = arr[3];
        }
    }

    ULONG deck_len = 0, audio_cnt = 0, image_cnt = 0;
    const UBYTE *deck_buf = seg ? cd_find_embedded_deck(seg, &deck_len, &audio_cnt, &image_cnt) : NULL;
    struct CanDoDeck *deck = deck_buf ? cd_parse_deck(deck_buf, deck_len) : NULL;

    /* Fallback: load .deck file passed on CLI */
    if (!deck && argptr && arglen > 0) {
        char fname[128];
        LONG n = arglen;
        if (n >= (LONG)sizeof(fname)) n = (LONG)sizeof(fname) - 1;
        LONG start = 0;
        while (start < n && (argptr[start] == ' ' || argptr[start] == '\t' || argptr[start] == '"')) start++;
        LONG out = 0;
        while (start < n && argptr[start] != '\n' && argptr[start] != '\r' && argptr[start] != '"') {
            fname[out++] = argptr[start++];
        }
        while (out > 0 && fname[out - 1] == ' ') out--;
        fname[out] = '\0';
        if (out > 0) deck = cd_load_deck_file(fname);
    }

    if (!deck) {
        /* Nothing loadable — return cleanly without crashing */
        return 0;
    }
    deck->audio_hunks = audio_cnt;
    deck->image_hunks = image_cnt;
    g_active_deck = deck;

    struct CDScreen *scr = (struct CDScreen *)cd_LockPubScreen(NULL);
    if (!scr) { cd_free_deck(deck); return 20; }
    APTR vi = cd_GetVisualInfoA(scr);
    if (!vi) { cd_UnlockPubScreen(NULL, scr); cd_free_deck(deck); return 20; }

    WORD ww = deck->win_width;
    WORD wh = deck->win_height;
    if (ww < 300) ww = 340;
    if (ww > 560) ww = 560;
    if (wh < 140) wh = 160;
    if (wh > 320) wh = 320;
    if (ww > scr->Width - 20) ww = (WORD)(scr->Width - 20);
    if (wh > scr->Height - 30) wh = (WORD)(scr->Height - 30);

    WORD wl = deck->win_left > 0 ? deck->win_left : 64;
    WORD wt = deck->win_top > 0 ? deck->win_top : 36;
    if (wl + ww > scr->Width) wl = (WORD)((scr->Width - ww) / 2);
    if (wt + wh > scr->Height) wt = (WORD)((scr->Height - wh) / 2);
    if (wl < 0) wl = 0;
    if (wt < 14) wt = 14;

    struct CDGadget *glist = NULL;
    APTR gad = cd_CreateContext(&glist);
    ULONG nbtns = deck->btn_count;
    if (nbtns > 4) nbtns = 4;
    if (nbtns == 0) { cd_add_button_unique(deck, "Close"); nbtns = 1; }

    WORD inner_l = (WORD)(scr->WBorLeft + 8);
    WORD inner_w = (WORD)(ww - scr->WBorLeft - scr->WBorRight - 16);
    WORD gap = 6;
    WORD bw = (WORD)((inner_w - (WORD)(nbtns - 1) * gap) / (WORD)nbtns);
    if (bw < 52) bw = 52;
    WORD by = (WORD)(wh - scr->WBorBottom - 26);

    for (ULONG i = 0; i < nbtns && gad; i++) {
        struct NewGadget ng;
        memset(&ng, 0, sizeof(ng));
        ng.ng_LeftEdge = (WORD)(inner_l + (WORD)i * (bw + gap));
        ng.ng_TopEdge = by;
        ng.ng_Width = bw;
        ng.ng_Height = 18;
        ng.ng_GadgetText = (UBYTE *)deck->buttons[i];
        ng.ng_TextAttr = scr->Font;
        ng.ng_GadgetID = (UWORD)(i + 1);
        ng.ng_Flags = PLACETEXT_IN;
        ng.ng_VisualInfo = vi;
        gad = cd_CreateGadgetA(BUTTON_KIND, gad, &ng, NULL);
    }

    struct TagItem wtags[12];
    wtags[0].ti_Tag = WA_Left;         wtags[0].ti_Data = (ULONG)(UWORD)wl;
    wtags[1].ti_Tag = WA_Top;          wtags[1].ti_Data = (ULONG)(UWORD)wt;
    wtags[2].ti_Tag = WA_Width;        wtags[2].ti_Data = (ULONG)(UWORD)ww;
    wtags[3].ti_Tag = WA_Height;       wtags[3].ti_Data = (ULONG)(UWORD)wh;
    wtags[4].ti_Tag = WA_Title;        wtags[4].ti_Data = (ULONG)(uintptr_t)deck->title;
    wtags[5].ti_Tag = WA_PubScreen;    wtags[5].ti_Data = (ULONG)(uintptr_t)scr;
    wtags[6].ti_Tag = WA_Gadgets;      wtags[6].ti_Data = (ULONG)(uintptr_t)glist;
    wtags[7].ti_Tag = WA_CloseGadget;  wtags[7].ti_Data = TRUE;
    wtags[8].ti_Tag = WA_DragBar;      wtags[8].ti_Data = TRUE;
    wtags[9].ti_Tag = WA_DepthGadget;  wtags[9].ti_Data = TRUE;
    wtags[10].ti_Tag = WA_IDCMP;       wtags[10].ti_Data = IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_VANILLAKEY | IDCMP_REFRESHWINDOW;
    wtags[11].ti_Tag = TAG_DONE;       wtags[11].ti_Data = 0;

    struct CDWindow *win = cd_OpenWindowTagList(wtags);
    if (win) {
        cd_GT_RefreshWindow(win);
        char status[64];
        am_strcpy(status, "CanDo v3 Deck Ready (AmI x64 Clean-Room)");
        cd_render_deck_panel(win, deck, status);

        ULONG wsig = (win->UserPort) ? (1UL << win->UserPort->mp_SigBit) : 0UL;
        int running = 1;
        while (running) {
            ULONG sigs = cd_Wait(wsig | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C) {
                running = 0;
                break;
            }
            struct CDIntuiMessage *im;
            while ((im = cd_GT_GetIMsg(win->UserPort)) != NULL) {
                ULONG cls = im->Class;
                UWORD code = im->Code;
                APTR iaddr = im->IAddress;
                cd_GT_ReplyIMsg(im);

                if (cls == IDCMP_CLOSEWINDOW) {
                    running = 0;
                } else if (cls == IDCMP_VANILLAKEY && (code == 27 || code == 'q' || code == 'Q')) {
                    running = 0;
                } else if (cls == IDCMP_REFRESHWINDOW) {
                    cd_GT_BeginRefresh(win);
                    cd_render_deck_panel(win, deck, status);
                    cd_GT_EndRefresh(win, TRUE);
                } else if (cls == IDCMP_GADGETUP && iaddr) {
                    struct CDGadget *g = (struct CDGadget *)iaddr;
                    ULONG idx = (g->GadgetID > 0) ? (ULONG)(g->GadgetID - 1) : 0;
                    if (idx < nbtns) {
                        const char *lbl = deck->buttons[idx];
                        if (am_stricmp(lbl, "Quit") == 0 ||
                            am_stricmp(lbl, "Quit.") == 0 ||
                            am_stricmp(lbl, "Close") == 0) {
                            running = 0;
                        } else {
                            am_strcpy(status, "Action: ");
                            am_strcat(status, lbl);
                            cd_render_deck_panel(win, deck, status);
                        }
                    }
                }
            }
        }
        cd_CloseWindow(win);
    }

    if (glist) cd_FreeGadgets(glist);
    cd_FreeVisualInfo(vi);
    cd_UnlockPubScreen(NULL, scr);
    cd_free_deck(deck);
    return 0;
}

/* ==================== Extended Public LVOs (-36..-126) ==================== */

APTR c_LoadDeck(CONST_STRPTR path) {
    return cd_load_deck_file(path);
}

void c_UnloadDeck(APTR deck) {
    cd_free_deck((struct CanDoDeck *)deck);
}

LONG c_GetDeckInfo(APTR deck, ULONG *out4) {
    struct CanDoDeck *d = (struct CanDoDeck *)deck;
    if (!d) d = g_active_deck;
    if (!d || d->magic != CDDK_MAGIC) return 0;
    if (out4) {
        out4[0] = d->card_count;
        out4[1] = d->btn_count;
        out4[2] = d->audio_hunks;
        out4[3] = d->image_hunks;
    }
    return 1;
}

LONG c_SwitchCard(APTR deck, ULONG card_idx) {
    struct CanDoDeck *d = (struct CanDoDeck *)deck;
    if (!d) d = g_active_deck;
    if (!d || d->magic != CDDK_MAGIC) return 0;
    if (card_idx >= d->card_count && d->card_count > 0) return 0;
    d->active_card = card_idx;
    return 1;
}

LONG c_SetCanDoVar(CONST_STRPTR key, CONST_STRPTR val) {
    if (!key || !key[0]) return 0;
    int free_idx = -1;
    for (int i = 0; i < CD_MAX_VARS; i++) {
        if (g_vars[i].used && am_stricmp(g_vars[i].key, key) == 0) {
            am_strncpy(g_vars[i].val, val ? val : "", sizeof(g_vars[i].val));
            return 1;
        }
        if (!g_vars[i].used && free_idx < 0) free_idx = i;
    }
    if (free_idx >= 0) {
        g_vars[free_idx].used = 1;
        am_strncpy(g_vars[free_idx].key, key, sizeof(g_vars[free_idx].key));
        am_strncpy(g_vars[free_idx].val, val ? val : "", sizeof(g_vars[free_idx].val));
        return 1;
    }
    return 0;
}

STRPTR c_GetCanDoVar(CONST_STRPTR key) {
    if (!key || !key[0]) return NULL;
    for (int i = 0; i < CD_MAX_VARS; i++) {
        if (g_vars[i].used && am_stricmp(g_vars[i].key, key) == 0) {
            return g_vars[i].val;
        }
    }
    return NULL;
}

APTR c_FindResource(APTR deck, CONST_STRPTR name) {
    struct CanDoDeck *d = (struct CanDoDeck *)deck;
    if (!d) d = g_active_deck;
    if (!d || d->magic != CDDK_MAGIC || !name) return NULL;
    for (ULONG i = 0; i < d->card_count; i++) {
        if (am_stricmp(d->cards[i], name) == 0) return d->cards[i];
    }
    return NULL;
}

LONG c_PlayDeckSound(CONST_STRPTR path) {
    if (!path || !path[0]) return 0;
    struct Library *im = am_OpenLibrary("inovamusic.library", 3);
    if (!im) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)path;
    r.d[0] = 0;
    LONG rc = (LONG)(WORD)__amiga_lvo_call(im, -30, &r);
    am_CloseLibrary(im);
    return (rc == 0) ? 1 : 0;
}

APTR c_ShowDeckBrush(CONST_STRPTR path) {
    if (!path || !path[0]) return NULL;
    struct Library *cg = am_OpenLibrary("candogfx.library", 1);
    if (!cg) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)path;
    APTR br = (APTR)(uintptr_t)__amiga_lvo_call(cg, -30, &r);
    am_CloseLibrary(cg);
    return br;
}

typedef LONG (*cd_evt_cb_t)(ULONG evt_id, APTR data);

LONG c_DispatchEvent(ULONG evt_id, APTR data) {
    if (!g_callback) return 0;
    return ((cd_evt_cb_t)g_callback)(evt_id, data);
}

LONG c_SendARexxCmd(CONST_STRPTR cmd) {
    if (!cmd || !cmd[0] || !g_cd || !g_cd->DOSBase) return 0;
    char buf[256];
    am_strcpy(buf, "RX ");
    ULONG pos = 3;
    for (ULONG i = 0; cmd[i] && pos + 1 < sizeof(buf); i++) {
        buf[pos++] = cmd[i];
    }
    buf[pos] = '\0';
    return am_dos_Execute(g_cd->DOSBase, buf, 0, 0) ? 1 : 0;
}

APTR c_RegisterCallback(APTR fn) {
    APTR old = g_callback;
    g_callback = fn;
    return old;
}

struct Library *c_OpenCanDoGfx(void) {
    return am_OpenLibrary("candogfx.library", 1);
}

struct Library *c_OpenInovaMusic(void) {
    return am_OpenLibrary("inovamusic.library", 3);
}

ULONG c_GetCanDoVersion(void) {
    return (3UL << 16) | 0UL;
}

void c_ResetRuntime(void) {
    memset(g_vars, 0, sizeof(g_vars));
    g_callback = NULL;
}

AMINET_LIB_BASE_STUBS(cando, cando_init)
LVO_FN4(_cd_rundeck,    c_CanDoRunDeck,     "%d0", "%a0", "%d3", "%a6")
LVO_FN1(_cd_loaddeck,   c_LoadDeck,         "%a0")
LVO_FN1(_cd_unloaddeck, c_UnloadDeck,       "%a0")
LVO_FN2(_cd_deckinfo,   c_GetDeckInfo,      "%a0", "%a1")
LVO_FN2(_cd_switchcard, c_SwitchCard,       "%a0", "%d0")
LVO_FN2(_cd_setvar,     c_SetCanDoVar,      "%a0", "%a1")
LVO_FN1(_cd_getvar,     c_GetCanDoVar,      "%a0")
LVO_FN2(_cd_findres,    c_FindResource,     "%a0", "%a1")
LVO_FN1(_cd_playsnd,    c_PlayDeckSound,    "%a0")
LVO_FN1(_cd_showbrush,  c_ShowDeckBrush,    "%a0")
LVO_FN2(_cd_dispatch,   c_DispatchEvent,    "%d0", "%a0")
LVO_FN1(_cd_arexx,      c_SendARexxCmd,     "%a0")
LVO_FN1(_cd_regcb,      c_RegisterCallback, "%a0")
LVO_FN0(_cd_opencgfx,   c_OpenCanDoGfx)
LVO_FN0(_cd_openinova,  c_OpenInovaMusic)
LVO_FN0(_cd_version,    c_GetCanDoVersion)
LVO_FN0(_cd_reset,      c_ResetRuntime)

static const ULONG g_cando_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_cando_open_entry, (ULONG)_cando_close_entry, (ULONG)_cando_expunge_entry, (ULONG)_cando_extfunc_entry,
    (ULONG)_cd_rundeck,    /* -30  */
    (ULONG)_cd_loaddeck,   /* -36  */
    (ULONG)_cd_unloaddeck, /* -42  */
    (ULONG)_cd_deckinfo,   /* -48  */
    (ULONG)_cd_switchcard, /* -54  */
    (ULONG)_cd_setvar,     /* -60  */
    (ULONG)_cd_getvar,     /* -66  */
    (ULONG)_cd_findres,    /* -72  */
    (ULONG)_cd_playsnd,    /* -78  */
    (ULONG)_cd_showbrush,  /* -84  */
    (ULONG)_cd_dispatch,   /* -90  */
    (ULONG)_cd_arexx,      /* -96  */
    (ULONG)_cd_regcb,      /* -102 */
    (ULONG)_cd_opencgfx,   /* -108 */
    (ULONG)_cd_openinova,  /* -114 */
    (ULONG)_cd_version,    /* -120 */
    (ULONG)_cd_reset,      /* -126 */
    0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG_EX(cando, "cando.library",
                     "cando 3.0 (28.12.2026) AmI x64 Clean-Room\r\n",
                     3, sizeof(struct CanDoBase))
