#include "wb_port.h"
#include "libraries/amigaguide.h"

/* Clean-room amigaguide.library v40.1 hypertext parser & Intuition renderer */

ag_doc_t *ag_load_memory(const char *name, const char *text, int len) {
    if (!text || len <= 0) return NULL;
    ag_doc_t *doc = (ag_doc_t *)wb_zalloc(sizeof(ag_doc_t));
    if (!doc) return NULL;
    wb_strncpy(doc->database, name ? name : "AmigaGuide", sizeof(doc->database) - 1);
    doc->raw = (char *)wb_malloc((size_t)len + 1);
    wb_memcpy(doc->raw, text, (size_t)len);
    doc->raw[len] = 0; doc->raw_len = len;

    int pos = 0;
    while (pos < len && doc->node_count < AG_MAX_NODES) {
        int ls = pos;
        while (pos < len && text[pos] != '\n') pos++;
        int ll = pos - ls;
        if (pos < len) pos++;
        if (ll >= 10 && wb_strnicmp(text + ls, "@database ", 10) == 0) {
            int l = ll - 10; if (l > 63) l = 63;
            wb_memcpy(doc->database, text + ls + 10, (size_t)l); doc->database[l] = 0;
        } else if (ll >= 6 && wb_strnicmp(text + ls, "@node ", 6) == 0) {
            ag_node_t *nd = &doc->nodes[doc->node_count++];
            int p = ls + 6, k = 0;
            while (p < ls + ll && text[p] == ' ') p++;
            while (p < ls + ll && text[p] != ' ' && text[p] != '\r' && k < 47) nd->name[k++] = text[p++];
            nd->name[k] = 0;
            while (p < ls + ll && (text[p] == ' ' || text[p] == '"')) p++;
            int tk = 0;
            while (p < ls + ll && text[p] != '"' && text[p] != '\r' && tk < 63) nd->title[tk++] = text[p++];
            nd->title[tk] = 0;
            if (!nd->title[0]) wb_strcpy(nd->title, nd->name);
            nd->start_off = pos;
            nd->end_off = len;
        } else if (ll >= 8 && wb_strnicmp(text + ls, "@endnode", 8) == 0 && doc->node_count > 0) {
            doc->nodes[doc->node_count - 1].end_off = ls;
        }
    }
    if (doc->node_count == 0) {
        wb_strcpy(doc->nodes[0].name, "MAIN");
        wb_strcpy(doc->nodes[0].title, doc->database);
        doc->nodes[0].start_off = 0; doc->nodes[0].end_off = len;
        doc->node_count = 1;
    }
    return doc;
}

ag_doc_t *ag_load_file(const char *path) {
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(path, &buf, &len) != 0) return NULL;
    ag_doc_t *doc = ag_load_memory(path, (const char *)buf, (int)len);
    wb_free(buf);
    return doc;
}

void ag_free(ag_doc_t *doc) {
    if (!doc) return;
    if (doc->raw) wb_free(doc->raw);
    wb_free(doc);
}

BOOL ag_goto_node(ag_doc_t *doc, const char *name) {
    if (!doc || !name) return FALSE;
    for (int i = 0; i < doc->node_count; i++) {
        if (wb_stricmp(doc->nodes[i].name, name) == 0) {
            if (doc->hist_top < 16) doc->history[doc->hist_top++] = doc->cur_node;
            doc->cur_node = i;
            doc->scroll_y = 0;
            return TRUE;
        }
    }
    return FALSE;
}

BOOL ag_retrace(ag_doc_t *doc) {
    if (!doc || doc->hist_top <= 0) return FALSE;
    doc->cur_node = doc->history[--doc->hist_top];
    doc->scroll_y = 0;
    return TRUE;
}
void ag_next(ag_doc_t *doc) {
    if (doc && doc->cur_node + 1 < doc->node_count) {
        if (doc->hist_top < 16) doc->history[doc->hist_top++] = doc->cur_node;
        doc->cur_node++; doc->scroll_y = 0;
    }
}
void ag_prev(ag_doc_t *doc) {
    if (doc && doc->cur_node > 0) {
        if (doc->hist_top < 16) doc->history[doc->hist_top++] = doc->cur_node;
        doc->cur_node--; doc->scroll_y = 0;
    }
}

void ag_render(ag_doc_t *doc, struct RastPort *rp, LONG x, LONG y, LONG w, LONG h) {
    if (!doc || !rp || doc->cur_node < 0 || doc->cur_node >= doc->node_count) return;
    doc->cur_link_count = 0;
    gfx_fill_rect_argb(rp, x, y, w, h, 0xFFF5F5F0U);
    ag_node_t *nd = &doc->nodes[doc->cur_node];
    gfx_fill_rect_argb(rp, x, y, w, 20, 0xFF3B67A2U);
    gfx_draw_text_argb(rp, x + 8, y + 14, nd->title, -1, 0xFFFFFFFFU, 0, FALSE);
    LONG py = y + 36 - doc->scroll_y;
    int pos = nd->start_off;
    while (pos < nd->end_off && py < y + h + 16) {
        int ls = pos;
        while (pos < nd->end_off && doc->raw[pos] != '\n') pos++;
        int ll = pos - ls;
        if (pos < nd->end_off) pos++;
        if (ll > 0 && doc->raw[ls] == '@') {
            if (wb_strnicmp(doc->raw + ls, "@title", 6) == 0) continue;
        }
        LONG px = x + 10;
        int i = 0;
        while (i < ll) {
            if (i + 3 < ll && doc->raw[ls + i] == '@' && doc->raw[ls + i + 1] == '{' && doc->raw[ls + i + 2] == '"') {
                int j = i + 3;
                char lbl[48], tgt[48]; int lc = 0, tc = 0;
                while (j < ll && doc->raw[ls + j] != '"' && lc < 47) lbl[lc++] = doc->raw[ls + j++];
                lbl[lc] = 0;
                if (j < ll && doc->raw[ls + j] == '"') j++;
                while (j < ll && doc->raw[ls + j] != '}') {
                    if (wb_strnicmp(doc->raw + ls + j, "link ", 5) == 0) {
                        j += 5;
                        while (j < ll && doc->raw[ls + j] == ' ') j++;
                        while (j < ll && doc->raw[ls + j] != '}' && doc->raw[ls + j] != ' ' && tc < 47) tgt[tc++] = doc->raw[ls + j++];
                        tgt[tc] = 0;
                    } else j++;
                }
                if (j < ll && doc->raw[ls + j] == '}') j++;
                WORD bw = (WORD)(TextLength(rp, lbl, (ULONG)lc) + 12);
                if (py >= y + 20) {
                    gfx_fill_rect_argb(rp, px, py - 12, bw, 16, 0xFFDCDCF0U);
                    gfx_draw_bevel(rp, px, py - 12, bw, 16, FALSE, 0xFFFFFFFFU, 0xFF224488U);
                    gfx_draw_text_argb(rp, px + 6, py, lbl, lc, 0xFF003388U, 0, FALSE);
                    if (doc->cur_link_count < AG_MAX_LINKS) {
                        ag_link_t *lk = &doc->cur_links[doc->cur_link_count++];
                        wb_strcpy(lk->label, lbl); wb_strcpy(lk->target, tgt[0] ? tgt : lbl);
                        lk->x = (WORD)px; lk->y = (WORD)(py - 12); lk->w = bw; lk->h = 16;
                    }
                }
                px += bw + 4;
                i = j;
            } else {
                int s = i;
                while (i < ll && !(i + 2 < ll && doc->raw[ls + i] == '@' && doc->raw[ls + i + 1] == '{')) i++;
                int slen = i - s;
                if (py >= y + 20 && slen > 0) {
                    gfx_draw_text_argb(rp, px, py, doc->raw + ls + s, slen, 0xFF101010U, 0, FALSE);
                    px += TextLength(rp, doc->raw + ls + s, (ULONG)slen);
                }
            }
        }
        py += (rp->TxHeight > 0 ? rp->TxHeight + 5 : 15);
    }
}

BOOL ag_click(ag_doc_t *doc, LONG mx, LONG my) {
    if (!doc) return FALSE;
    for (int i = 0; i < doc->cur_link_count; i++) {
        ag_link_t *lk = &doc->cur_links[i];
        if (mx >= lk->x && mx < lk->x + lk->w && my >= lk->y && my < lk->y + lk->h) {
            return ag_goto_node(doc, lk->target);
        }
    }
    return FALSE;
}

static LONG g_ag_lock = 0;
LONG LockAmigaGuideBase(APTR handle) { (void)handle; return ++g_ag_lock; }
void UnlockAmigaGuideBase(LONG key)  { (void)key; if (g_ag_lock > 0) g_ag_lock--; }
struct ag_nag {
    BPTR   nag_Lock;
    STRPTR nag_Name;
};

APTR OpenAmigaGuideA(APTR nag_p, const struct TagItem *tags) {
    (void)tags;
    struct ag_nag *nag = (struct ag_nag *)nag_p;
    if (!nag || !nag->nag_Name || !nag->nag_Name[0]) return NULL;
    return ag_load_file(nag->nag_Name);
}
void CloseAmigaGuide(APTR cl) { if (cl) ag_free((ag_doc_t *)cl); }
LONG GetAmigaGuideAttr(Tag tag, APTR handle, ULONG *storage) {
    ag_doc_t *doc = (ag_doc_t *)handle;
    if (!doc) {
        if (storage) *storage = 0;
        return 0;
    }
    if (storage) {
        if (tag == 0x80020001UL) *storage = (ULONG)doc->cur_node;
        else if (tag == 0x80020002UL) *storage = (ULONG)doc->node_count;
        else *storage = (ULONG)(uintptr_t)doc->database;
    }
    return 1;
}
STRPTR GetAmigaGuideString(LONG id) {
    switch (id) {
        case 1:  return (STRPTR)"Contents";
        case 2:  return (STRPTR)"Index";
        case 3:  return (STRPTR)"Help";
        case 4:  return (STRPTR)"Retrace";
        case 5:  return (STRPTR)"Browse <";
        case 6:  return (STRPTR)"Browse >";
        case 7:  return (STRPTR)"AmigaGuide";
        case 8:  return (STRPTR)"Close";
        case 9:  return (STRPTR)"Open...";
        case 10: return (STRPTR)"Save As...";
        case 11: return (STRPTR)"Print";
        case 12: return (STRPTR)"Quit";
        case 13: return (STRPTR)"Could not open database";
        case 14: return (STRPTR)"Node not found";
        default: return (STRPTR)"AmigaGuide";
    }
}

typedef struct ag_msg_node {
    struct Message msg;
    ULONG          agm_Type;
    APTR           agm_Data;
    struct ag_msg_node *next;
} ag_msg_node_t;
static ag_msg_node_t *g_ag_msg_q = NULL;
static ULONG g_ag_sig_mask = (1UL << 16);

APTR OpenAmigaGuideAsyncA(APTR nag, const struct TagItem *attrs) {
    return OpenAmigaGuideA(nag, attrs);
}
ULONG AmigaGuideSignal(APTR cl) {
    return cl ? g_ag_sig_mask : 0U;
}
APTR GetAmigaGuideMsg(APTR cl) {
    (void)cl;
    if (!g_ag_msg_q) return NULL;
    ag_msg_node_t *m = g_ag_msg_q;
    g_ag_msg_q = m->next;
    m->next = NULL;
    return m;
}
void ReplyAmigaGuideMsg(APTR amsg) {
    ag_msg_node_t *m = (ag_msg_node_t *)amsg;
    if (m) wb_free(m);
}
LONG  SendAmigaGuideCmdA(APTR cl, const char *cmd, const struct TagItem *attrs) {
    (void)attrs;
    ag_doc_t *doc = (ag_doc_t *)cl;
    if (!doc || !cmd || !cmd[0]) return 0;
    while (*cmd == ' ' || *cmd == '\t') cmd++;
    if (wb_strnicmp(cmd, "LINK ", 5) == 0) {
        const char *t = cmd + 5;
        while (*t == ' ') t++;
        return ag_goto_node(doc, t) ? 1 : 0;
    }
    if (wb_stricmp(cmd, "NEXT") == 0) { ag_next(doc); return 1; }
    if (wb_stricmp(cmd, "PREV") == 0) { ag_prev(doc); return 1; }
    if (wb_stricmp(cmd, "RETRACE") == 0) { return ag_retrace(doc) ? 1 : 0; }
    return 0;
}

