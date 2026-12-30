/* Clean-room MUI 3.8 / MUI 5 private widget helpers (shared by mui_widgets.c,
 * mui_lists.c and mui_mcc.c). Strictly portable C11: no VLAs, no compiler extensions. */
#ifndef MUI_WIDGET_PRIV_H
#define MUI_WIDGET_PRIV_H

#include "libraries/mui_clean.h"

/* Public MUI tags (exact values from the public libraries/mui.h ABI) that are not
 * part of the core mui_clean.h header. */
#ifndef MUIA_Popstring_OpenHook
#define MUIA_Popstring_OpenHook      0x80429d00UL
#define MUIA_Popstring_CloseHook     0x804256bfUL
#define MUIA_Popstring_Toggle        0x80422b7aUL
#endif
#ifndef MUIA_Popobject_ObjStrHook
#define MUIA_Popobject_ObjStrHook    0x8042db44UL
#define MUIA_Popobject_StrObjHook    0x8042fbe1UL
#define MUIA_Popobject_Follow        0x80424cb5UL
#define MUIA_Popobject_Light         0x8042a5a3UL
#define MUIA_Popobject_Volatile      0x804252ecUL
#define MUIA_Popobject_WindowHook    0x8042f194UL
#endif
#ifndef MUIA_Bodychunk_Body
#define MUIA_Bodychunk_Body          0x8042ca67UL
#define MUIA_Bodychunk_Compression   0x8042de5fUL
#define MUIA_Bodychunk_Depth         0x8042c392UL
#define MUIA_Bodychunk_Masking       0x80423b0eUL
#endif
#ifndef MUIA_Boopsi_MinWidth
#define MUIA_Boopsi_MinWidth         0x80428fb2UL
#define MUIA_Boopsi_MinHeight        0x80422c93UL
#define MUIA_Boopsi_MaxWidth         0x8042bcb1UL
#define MUIA_Boopsi_MaxHeight        0x8042757fUL
#define MUIA_Boopsi_TagDrawInfo      0x8042bae7UL
#define MUIA_Boopsi_TagScreen        0x8042bc71UL
#define MUIA_Boopsi_TagWindow        0x8042e11dUL
#define MUIA_Boopsi_Remember         0x8042f4bdUL
#define MUIA_Boopsi_Smart            0x8042b8d7UL
#endif
#ifndef MUIA_Listview_DefClickColumn
#define MUIA_Listview_DefClickColumn 0x8042b296UL
#define MUIA_Listview_ClickColumn    0x8042d1b3UL
#define MUIA_Listview_DragType       0x80425cd3UL
#define MUIA_Listview_ScrollerPos    0x8042b1b4UL
#endif
#ifndef MUIA_List_AutoVisible
#define MUIA_List_AutoVisible        0x8042a445UL
#define MUIA_List_DragSortable       0x80426099UL
#define MUIA_List_ShowDropMarks      0x8042c6f3UL
#define MUIA_List_AdjustWidth        0x8042354aUL
#define MUIA_List_AdjustHeight       0x8042850dUL
#define MUIA_List_MinLineHeight      0x8042d1c3UL
#define MUIA_List_Pool               0x80423431UL
#define MUIA_List_PoolPuddleSize     0x8042a4ebUL
#define MUIA_List_DropMark           0x8042aba6UL
#define MUIA_List_InsertPosition     0x8042d0cdUL
#endif
#ifndef MUIA_Numeric_RevLeftRight
#define MUIA_Numeric_RevLeftRight    0x804294a7UL
#define MUIA_Numeric_RevUpDown       0x804252ddUL
#endif
#ifndef MUIV_Pixmap_Format_CLUT8
#define MUIV_Pixmap_Format_CLUT8     0
#define MUIV_Pixmap_Format_RGB24     1
#define MUIV_Pixmap_Format_ARGB32    2
#endif
#ifndef MUIA_Pixmap_CLUT
#define MUIA_Pixmap_CLUT             0x8042042aUL
#endif
#ifndef MUIA_Scrollgroup_FreeHoriz
#define MUIA_Scrollgroup_FreeHoriz   0x804292f3UL
#define MUIA_Scrollgroup_FreeVert    0x804224f2UL
#define MUIA_Scrollgroup_UseWinBorder 0x804284c1UL
#endif
#ifndef MUIA_Virtgroup_Input
#define MUIA_Virtgroup_Input         0x80427f7eUL
#endif
#ifndef MUIA_Register_Frame
#define MUIA_Register_Frame          0x8042349bUL
#endif
#ifndef MUIA_Coloradjust_ModeID
#define MUIA_Coloradjust_ModeID      0x8042ec59UL
#endif
#ifndef MUIA_Palette_Groupable
#define MUIA_Palette_Groupable       0x80423e67UL
#endif
#ifndef MUIA_Prop_UseWinBorder
#define MUIA_Prop_UseWinBorder       0x8042deeeUL
#define MUIA_Prop_Slider             0x80429c3aUL
#define MUIA_Prop_DeltaFactor        0x80427c5eUL
#endif
#ifndef MUIA_Floattext_TabSize
#define MUIA_Floattext_TabSize       0x80427d17UL
#define MUIA_Floattext_SkipChars     0x80425c7dUL
#endif
#ifndef MUIA_Dirlist_AcceptPattern
#define MUIA_Dirlist_AcceptPattern   0x8042760aUL
#define MUIA_Dirlist_RejectPattern   0x804259c7UL
#define MUIA_Dirlist_SortDirs        0x8042bbb9UL
#define MUIA_Dirlist_SortType        0x804228bcUL
#define MUIA_Dirlist_SortHighLow     0x80421896UL
#define MUIA_Dirlist_MultiSelDirs    0x80428653UL
#define MUIA_Dirlist_RejectIcons     0x80424808UL
#endif
#ifndef MUIA_String_EditHook
#define MUIA_String_EditHook         0x80424c33UL
#define MUIA_String_LonelyEditHook   0x80421569UL
#define MUIA_String_AttachedList     0x80420fd2UL
#endif
#ifndef MUIA_Penadjust_PSIMode
#define MUIA_Penadjust_PSIMode       0x80421cbbUL
#endif
#ifndef MUIA_Popasl_Active
#define MUIA_Popasl_Active           0x80421b37UL
#define MUIA_Popasl_StartHook        0x8042b703UL
#define MUIA_Popasl_StopHook         0x8042d8d2UL
#endif
#ifndef MUIA_Title_Closable
#define MUIA_Title_Closable          0x80420402UL
#endif
#ifndef MUIA_Dirlist_NumBytes
#define MUIA_Dirlist_NumBytes        0x80429e26UL
#endif

/* Private link tags (List <-> Listview/Scrollgroup). */
#define MW_MUIA_Imagedisplay_Spec 0x8042a547UL
#define MW_TAG_LIST_VBAR   0x8049F010UL
#define MW_TAG_LIST_OWNER  0x8049F011UL

/* Raw key codes used by the input handlers. */
#define MW_RAW_UP     0x4C
#define MW_RAW_DOWN   0x4D
#define MW_RAW_RIGHT  0x4E
#define MW_RAW_LEFT   0x4F
#define MW_RAW_DEL    0x46
#define MW_RAW_HOME   0x70
#define MW_RAW_END    0x71
#define MW_RAW_WHEEL_UP   0x7A
#define MW_RAW_WHEEL_DOWN 0x7B
#define MW_RAW_PGUP   0x48
#define MW_RAW_PGDN   0x49

static inline struct RastPort *mw_rp(APTR o) {
    struct MUI_AreaData *ad = mui_ad(o);
    return ad->mad_RenderInfo ? ad->mad_RenderInfo->mri_RastPort : NULL;
}

static inline void mw_inner(APTR o, LONG *x, LONG *y, LONG *w, LONG *h) {
    struct MUI_AreaData *ad = mui_ad(o);
    *x = ad->mad_Box.Left + ad->mad_addleft;
    *y = ad->mad_Box.Top + ad->mad_addtop;
    *w = ad->mad_Box.Width - ad->mad_subwidth;
    *h = ad->mad_Box.Height - ad->mad_subheight;
    if (*w < 0) *w = 0;
    if (*h < 0) *h = 0;
}

static inline BOOL mw_inside(APTR o, LONG mx, LONG my) {
    struct MUI_AreaData *ad = mui_ad(o);
    return (mx >= ad->mad_Box.Left && mx < ad->mad_Box.Left + ad->mad_Box.Width &&
            my >= ad->mad_Box.Top && my < ad->mad_Box.Top + ad->mad_Box.Height) ? TRUE : FALSE;
}

static inline APTR mw_winobj(APTR o) {
    struct MUI_AreaData *ad = mui_ad(o);
    return ad->mad_RenderInfo ? ad->mad_RenderInfo->mri_WindowObject : NULL;
}

static inline APTR mw_appobj(APTR o) {
    struct MUI_NotifyData *nd = mui_nd(o);
    return nd->mnd_GlobalInfo ? nd->mnd_GlobalInfo->mgi_ApplicationObject : NULL;
}

static inline void mw_redraw(APTR o) {
    APTR wo = mw_winobj(o);
    if (wo) mui_win_request_redraw(wo, o);
}

static inline BOOL mw_nonotify(struct TagItem *tags) {
    struct TagItem *p = tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) if (ti->ti_Tag == MUIA_NoNotify && ti->ti_Data) return TRUE;
    return FALSE;
}

static inline LONG mw_font_h(APTR o) {
    struct RastPort *rp = mw_rp(o);
    if (rp && rp->TxHeight) return (LONG)rp->TxHeight;
    struct MUI_AreaData *ad = mui_ad(o);
    if (ad->mad_Font && ad->mad_Font->tf_YSize) return (LONG)ad->mad_Font->tf_YSize;
    return 8;
}

static inline LONG mw_text_w(APTR o, const char *s) {
    LONG w = 0, h = 0;
    struct RastPort *rp = mw_rp(o);
    if (rp) { mui_text_measure(rp, s, NULL, &w, &h); return w; }
    return (LONG)wb_strlen(s ? s : "") * 8;
}

static inline char *mw_strdup(const char *s) {
    if (!s) s = "";
    size_t n = wb_strlen(s);
    char *d = (char *)wb_malloc(n + 1);
    if (d) { wb_memcpy(d, s, n); d[n] = '\0'; }
    return d;
}

static inline void mw_set_str(char **slot, const char *s) {
    if (*slot) wb_free(*slot);
    *slot = s ? mw_strdup(s) : NULL;
}

static inline struct IClass *mw_make(const char *name, const char *super, ULONG size, boopsi_disp_t d) {
    struct IClass *cl = MakeClass((ClassID)name, (ClassID)super, NULL, size, 0);
    if (cl) {
        boopsi_set_dispatcher(cl, d);
        mui_register_class(cl);
    }
    return cl;
}

/* Set the content (inner) size of an Area subclass BEFORE passing AskMinMax to
 * the Area superclass: Area then adds frame insets to Min/Def and applies the
 * MUIA_FixWidth/MinWidth/MaxWidth overrides. Bounded maxima include insets. */
static inline void mw_minmax(APTR o, struct MUIP_AskMinMax *ma, LONG minw, LONG minh, LONG defw, LONG defh, LONG maxw, LONG maxh) {
    struct MUI_MinMax *mm = ma->MinMaxInfo;
    struct MUI_AreaData *ad = mui_ad(o);
    if (!mm) return;
    if (defw < minw) defw = minw;
    if (defh < minh) defh = minh;
    mm->MinWidth  = (WORD)minw;
    mm->MinHeight = (WORD)minh;
    mm->DefWidth  = (WORD)defw;
    mm->DefHeight = (WORD)defh;
    mm->MaxWidth  = (WORD)((maxw >= MUI_MAXMAX) ? MUI_MAXMAX : (maxw + ad->mad_subwidth));
    mm->MaxHeight = (WORD)((maxh >= MUI_MAXMAX) ? MUI_MAXMAX : (maxh + ad->mad_subheight));
}

static inline APTR mw_new_tags(const char *cls, struct TagItem *tags) {
    return MUI_NewObjectA((CONST_STRPTR)cls, tags);
}

/* Cross-file entry points */
void mui_register_list_classes(void);
APTR mui_popup_window_open(APTR owner, APTR content, const char *title);
void mui_popup_window_close(APTR owner, APTR win, BOOL dispose_content);
int  mui_string_get_contents(APTR obj, char *out, size_t cap);
void mw_prop_link(APTR prop, APTR target, Tag attr);
void mui_list_set_nlist_mode(APTR list, BOOL on);
APTR mui_list_inner(APTR listview_or_list);
void mw_prop_update_quiet(APTR prop, LONG entries, LONG visible, LONG first);

#endif
