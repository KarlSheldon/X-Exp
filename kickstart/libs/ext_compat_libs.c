/* Clean-room compatibility libraries:
 *   - reqtools.library v38.1436
 *   - openurl.library v7.11
 *   - resource.library v44.1
 * Host-clean C11 (compiles for both MC68060 .extrom and host/MSVC tests).
 */
#include "wb_port.h"
#include "intuition/intuition.h"
#include "intuition/classusr.h"
#include "utility/tagitem.h"
#include "libraries/asl.h"
#include "libraries/locale.h"

/* ==================== reqtools.library v38.1436 ==================== */
#define RT_FILEREQ       0U
#define RT_REQINFO       1U
#define RT_FONTREQ       2U
#define RT_SCREENMODEREQ 3U

typedef struct rt_req_hdr {
    ULONG magic;
    ULONG type;
    ULONG size;
    APTR  buf;
    ULONG buf_sz;
    char  dir[192];
    char  title[96];
} rt_req_hdr_t;

APTR rtAllocRequestA(ULONG type, const struct TagItem *taglist) {
    (void)taglist;
    ULONG body_sz = 128U;
    if (type == RT_FILEREQ) body_sz = 256U;
    else if (type == RT_FONTREQ) body_sz = 128U;
    else if (type == RT_SCREENMODEREQ) body_sz = 128U;
    rt_req_hdr_t *h = (rt_req_hdr_t *)wb_zalloc(sizeof(rt_req_hdr_t) + body_sz);
    if (!h) return NULL;
    h->magic = 0x52545131U;
    h->type = type;
    h->size = (ULONG)sizeof(rt_req_hdr_t) + body_sz;
    return (APTR)(h + 1);
}

void rtFreeReqBuffer(APTR req) {
    if (!req) return;
    rt_req_hdr_t *h = ((rt_req_hdr_t *)req) - 1;
    if (h->magic == 0x52545131U && h->buf) {
        wb_free(h->buf);
        h->buf = NULL;
        h->buf_sz = 0;
    }
}

void rtFreeRequest(APTR req) {
    if (!req) return;
    rt_req_hdr_t *h = ((rt_req_hdr_t *)req) - 1;
    if (h->magic != 0x52545131U) return;
    rtFreeReqBuffer(req);
    h->magic = 0;
    wb_free(h);
}

ULONG rtChangeReqAttrA(APTR req, const struct TagItem *taglist) {
    if (!req || !taglist) return 0U;
    rt_req_hdr_t *h = ((rt_req_hdr_t *)req) - 1;
    if (h->magic != 0x52545131U) return 0U;
    struct TagItem *p = (struct TagItem *)taglist, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (ti->ti_Tag == (TAG_USER + 1U) && ti->ti_Data) { /* RTFI_Dir */
            wb_strncpy(h->dir, (const char *)(uintptr_t)ti->ti_Data, sizeof(h->dir) - 1);
        }
    }
    return 1U;
}

APTR rtFileRequestA(APTR filereq, char *filename, const char *title, const struct TagItem *taglist) {
    (void)taglist;
#ifdef PFS3_FREESTANDING
    APTR ar = AllocAslRequest(ASL_FileRequest, NULL);
    if (ar) {
        BOOL ok = AslRequest(ar, NULL);
        if (ok && filename) {
            struct FileRequester *fr = (struct FileRequester *)ar;
            wb_strncpy(filename, fr->fr_File, 107);
            filename[107] = '\0';
        }
        FreeAslRequest(ar);
        return ok ? filereq : NULL;
    }
#else
    (void)filename; (void)title;
#endif
    return NULL;
}

void rtFreeFileList(APTR filelist) {
    struct rt_fl_node {
        struct rt_fl_node *next;
        ULONG str_len;
        char *name;
    } *cur = (struct rt_fl_node *)filelist;
    while (cur) {
        struct rt_fl_node *nx = cur->next;
        if (cur->name) wb_free(cur->name);
        wb_free(cur);
        cur = nx;
    }
}

ULONG rtEZRequestA(const char *bodyfmt, const char *gadfmt, APTR reqinfo, APTR argarray, const struct TagItem *taglist) {
    (void)reqinfo; (void)taglist;
#ifdef PFS3_FREESTANDING
    struct EasyStruct es;
    es.es_StructSize = sizeof(es);
    es.es_Flags = 0;
    es.es_Title = (STRPTR)"Request";
    es.es_TextFormat = (STRPTR)(bodyfmt ? bodyfmt : "");
    es.es_GadgetFormat = (STRPTR)(gadfmt ? gadfmt : "OK");
    return (ULONG)EasyRequestArgs(NULL, &es, NULL, argarray);
#else
    (void)bodyfmt; (void)gadfmt; (void)argarray;
    return 1U;
#endif
}

ULONG rtGetStringA(UBYTE *buffer, ULONG maxchars, const char *title, APTR reqinfo, const struct TagItem *taglist) {
    (void)reqinfo; (void)taglist;
    if (!buffer || maxchars == 0) return 0U;
    (void)title;
    return 1U;
}

ULONG rtGetLongA(LONG *longptr, const char *title, APTR reqinfo, const struct TagItem *taglist) {
    (void)title; (void)reqinfo; (void)taglist;
    if (!longptr) return 0U;
    return 1U;
}

ULONG rtFontRequestA(APTR fontreq, const char *title, const struct TagItem *taglist) {
    (void)title; (void)taglist;
#ifdef PFS3_FREESTANDING
    APTR ar = AllocAslRequest(ASL_FontRequest, NULL);
    if (ar) {
        BOOL ok = AslRequest(ar, NULL);
        if (ok && fontreq) {
            struct FontRequester *fo = (struct FontRequester *)ar;
            rt_req_hdr_t *h = ((rt_req_hdr_t *)fontreq) - 1;
            if (h->magic == 0x52545131U) {
                wb_strncpy(h->title, fo->fo_Attr.ta_Name ? fo->fo_Attr.ta_Name : "", sizeof(h->title) - 1);
                h->title[sizeof(h->title) - 1] = '\0';
            }
        }
        FreeAslRequest(ar);
        return ok ? 1U : 0U;
    }
#else
    (void)fontreq;
#endif
    return 0U;
}

LONG rtPaletteRequestA(const char *title, APTR reqinfo, const struct TagItem *taglist) {
    (void)title; (void)reqinfo; (void)taglist;
    return 1;
}

ULONG rtScreenModeRequestA(APTR smreq, const char *title, const struct TagItem *taglist) {
    (void)title; (void)taglist;
#ifdef PFS3_FREESTANDING
    APTR ar = AllocAslRequest(ASL_ScreenModeRequest, NULL);
    if (ar) {
        BOOL ok = AslRequest(ar, NULL);
        FreeAslRequest(ar);
        return ok ? 1U : 0U;
    }
#else
    (void)smreq;
#endif
    return 0U;
}

/* ==================== openurl.library v7.11 ==================== */
static char g_last_url[256];
static ULONG g_url_prefs[16];

const char *url_get_last_opened(void) { return g_last_url; }

BOOL URL_OpenA(const char *url, const struct TagItem *tags) {
    (void)tags;
    if (!url || !url[0]) return FALSE;
    wb_strncpy(g_last_url, url, sizeof(g_last_url) - 1);
    g_last_url[sizeof(g_last_url) - 1] = '\0';
#ifdef PFS3_FREESTANDING
    if (wb_strnicmp(url, "mailto:", 7) == 0) {
        extern int dos_mailto_dispatch(const char *uri, const char *body, uint32_t body_len);
        return dos_mailto_dispatch(url, NULL, 0U) == 0 ? TRUE : FALSE;
    }
    extern int cmd_amigaweb(const char *args);
    return cmd_amigaweb(url) == 0 ? TRUE : FALSE;
#else
    return TRUE;
#endif
}

APTR URL_GetPrefs(ULONG mode) {
    (void)mode;
    ULONG *p = (ULONG *)wb_zalloc(sizeof(g_url_prefs));
    if (p) wb_memcpy(p, g_url_prefs, sizeof(g_url_prefs));
    return p;
}

void URL_FreePrefs(APTR prefs) {
    if (prefs) wb_free(prefs);
}

BOOL URL_SetPrefs(CONST_APTR prefs, ULONG flags) {
    (void)flags;
    if (!prefs) return FALSE;
    wb_memcpy(g_url_prefs, prefs, sizeof(g_url_prefs));
    return TRUE;
}

BOOL URL_LaunchPrefsAppA(const struct TagItem *tags) {
    (void)tags;
    return TRUE;
}

/* ==================== resource.library v47 (delegates to classact_ext.c) ==================== */
extern APTR  ca_rct_open(APTR res, struct Screen *scr, APTR cat);
extern void  ca_rct_close(APTR res);
extern APTR  ca_rct_new_obj(APTR res, ULONG id, const struct TagItem *tags);
extern APTR *ca_rct_new_group(APTR res, ULONG id, const struct TagItem *tags);
extern APTR *ca_rct_get_array(APTR res, APTR obj, ULONG id);

APTR RL_OpenResource(APTR res, struct Screen *scr, APTR cat) {
    return ca_rct_open(res, scr, cat);
}

void RL_CloseResource(APTR res) {
    ca_rct_close(res);
}

APTR RL_NewObjectA(APTR res, ULONG id, const struct TagItem *tags) {
    return ca_rct_new_obj(res, id, tags);
}

void RL_DisposeObject(APTR res, APTR obj) {
    (void)res;
    if (obj) DisposeObject(obj);
}

APTR *RL_NewGroupA(APTR res, ULONG id, const struct TagItem *tags) {
    return ca_rct_new_group(res, id, tags);
}

void RL_DisposeGroup(APTR res, APTR *group) {
    (void)res;
    if (group) wb_free(group);
}

APTR *RL_GetObjectArray(APTR res, APTR obj, ULONG id) {
    return ca_rct_get_array(res, obj, id);
}
