#include "wb_port.h"
#include "libraries/iffparse.h"

/* Clean-room EA IFF 85 iffparse.library v40.4
 * Full compliance with the August 1, 1987 EA IFF 85 Standard:
 *   - FORM / LIST / CAT / PROP nested containers with strict virtual-EOF bounds
 *   - Even-byte padding on both read and write (pad byte = 0, excluded from ckSize)
 *   - IFFSIZE_UNKNOWN write backpatching
 *   - Scoped PROP inheritance inside LIST (sibling FORM isolation)
 *   - Depth-scoped StoredProperty, CollectionItem, and LocalContextItem lists
 *   - EntryHandler / ExitHandler hook invocation & StopOnExit
 *   - FindPropContext (innermost enclosing LIST)
 *   - Clipboard read/write via OpenClipboard unit number + InitIFFasClip
 *   - ID_NULL filler handling & GoodID / GoodType validation */

typedef struct iff_handler_node {
    struct Hook *hook;
    APTR         object;
} iff_handler_node_t;

static int is_container_id(LONG id) {
    return id == ID_FORM || id == ID_LIST || id == ID_CAT || id == ID_PROP;
}

static int rule_match(const struct IFFRule *rules, int cnt, LONG type, LONG id) {
    for (int i = 0; i < cnt; i++) {
        if (rules[i].id == id && (rules[i].type == 0 || rules[i].type == type)) return 1;
    }
    return 0;
}

static int iff_ensure_cap(struct IFFHandle *iff, ULONG need) {
    if (need <= iff->iff_BufCap) return 0;
    ULONG ncap = iff->iff_BufCap ? iff->iff_BufCap * 2U : 4096U;
    while (ncap < need) ncap *= 2U;
    UBYTE *nb = (UBYTE *)wb_malloc(ncap);
    if (!nb) return IFFERR_NOMEM;
    if (iff->iff_Buf && iff->iff_BufSize > 0) wb_memcpy(nb, iff->iff_Buf, iff->iff_BufSize);
    if (iff->iff_OwnsBuf && iff->iff_Buf) wb_free(iff->iff_Buf);
    iff->iff_Buf = nb;
    iff->iff_BufCap = ncap;
    iff->iff_OwnsBuf = TRUE;
    return 0;
}

static ULONG invoke_hook(struct Hook *hook, APTR object, APTR msg) {
    if (!hook || !hook->h_Entry) return 0;
#ifdef PFS3_FREESTANDING
    return CallHookPkt(hook, object, msg);
#else
    return hook->h_Entry(hook, object, msg);
#endif
}

static void free_local_item_mem(struct LocalContextItem *lci) {
    if (!lci) return;
    if (lci->lci_PurgeHook) {
        (void)invoke_hook(lci->lci_PurgeHook, lci, lci->lci_Owner);
    }
    if (lci->lci_Data) wb_free(lci->lci_Data);
    wb_free(lci);
}

static void purge_scope_items(struct IFFHandle *iff, LONG depth, BOOL keep_top_props) {
    if (!iff) return;
    if (!keep_top_props) {
        struct StoredProperty **spp = &iff->iff_Props;
        while (*spp) {
            if ((*spp)->sp_Depth >= depth) {
                struct StoredProperty *dead = *spp;
                *spp = dead->sp_Next;
                if (dead->sp_Data) wb_free(dead->sp_Data);
                wb_free(dead);
            } else {
                spp = &(*spp)->sp_Next;
            }
        }
        struct CollectionItem **cpp = &iff->iff_Colls;
        while (*cpp) {
            if ((*cpp)->ci_Depth >= depth) {
                struct CollectionItem *dead = *cpp;
                *cpp = dead->ci_Next;
                if (dead->ci_Data) wb_free(dead->ci_Data);
                wb_free(dead);
            } else {
                cpp = &(*cpp)->ci_Next;
            }
        }
    }
    struct LocalContextItem **lpp = &iff->iff_LocalItems;
    while (*lpp) {
        if ((*lpp)->lci_Depth >= depth) {
            struct LocalContextItem *dead = *lpp;
            *lpp = (struct LocalContextItem *)dead->lci_Node.mln_Succ;
            free_local_item_mem(dead);
        } else {
            lpp = (struct LocalContextItem **)&(*lpp)->lci_Node.mln_Succ;
        }
    }
}

static void free_all_props_colls_items(struct IFFHandle *iff) {
    while (iff->iff_Props) {
        struct StoredProperty *nx = iff->iff_Props->sp_Next;
        if (iff->iff_Props->sp_Data) wb_free(iff->iff_Props->sp_Data);
        wb_free(iff->iff_Props);
        iff->iff_Props = nx;
    }
    while (iff->iff_Colls) {
        struct CollectionItem *nx = iff->iff_Colls->ci_Next;
        if (iff->iff_Colls->ci_Data) wb_free(iff->iff_Colls->ci_Data);
        wb_free(iff->iff_Colls);
        iff->iff_Colls = nx;
    }
    while (iff->iff_LocalItems) {
        struct LocalContextItem *nx = (struct LocalContextItem *)iff->iff_LocalItems->lci_Node.mln_Succ;
        free_local_item_mem(iff->iff_LocalItems);
        iff->iff_LocalItems = nx;
    }
}

struct IFFHandle *AllocIFF(void) {
    struct IFFHandle *iff = (struct IFFHandle *)wb_zalloc(sizeof(struct IFFHandle));
    if (iff) iff->iff_StackTop = -1;
    return iff;
}

void FreeIFF(struct IFFHandle *iff) {
    if (!iff) return;
    CloseIFF(iff);
    wb_free(iff);
}

void InitIFF(struct IFFHandle *iff, LONG flags, APTR streamHook) {
    if (!iff) return;
    iff->iff_Flags = (ULONG)flags;
    iff->iff_StreamHook = (struct Hook *)streamHook;
}

void InitIFFasBuf(struct IFFHandle *iff, UBYTE *buf, ULONG size, BOOL write_mode) {
    if (!iff) return;
    iff->iff_Buf = buf;
    iff->iff_BufSize = write_mode ? 0 : size;
    iff->iff_BufCap = size;
    iff->iff_Pos = 0;
    iff->iff_OwnsBuf = FALSE;
    iff->iff_IsFile = FALSE;
    iff->iff_Flags = write_mode ? IFFF_WRITE : IFFF_READ;
}

BOOL InitIFFasFile(struct IFFHandle *iff, const char *path, BOOL write_mode) {
    if (!iff || !path) return FALSE;
    wb_strncpy(iff->iff_Path, path, sizeof(iff->iff_Path) - 1);
    iff->iff_IsFile = TRUE;
    iff->iff_Flags = write_mode ? IFFF_WRITE : IFFF_READ;
    if (!write_mode) {
        UBYTE *buf = NULL; ULONG sz = 0;
        if (wb_file_read_all(path, &buf, &sz) != 0) return FALSE;
        iff->iff_Buf = buf;
        iff->iff_BufSize = sz;
        iff->iff_BufCap = sz;
        iff->iff_OwnsBuf = TRUE;
        iff->iff_Pos = 0;
    } else {
        iff->iff_Buf = NULL;
        iff->iff_BufSize = 0;
        iff->iff_BufCap = 0;
        iff->iff_OwnsBuf = TRUE;
        iff->iff_Pos = 0;
    }
    return TRUE;
}

void InitIFFasDOS(struct IFFHandle *iff) {
    if (iff) {
        iff->iff_IsFile = TRUE;
        iff->iff_Flags &= ~IFFF_CLIP;
    }
}

void InitIFFasClip(struct IFFHandle *iff) {
    if (!iff) return;
    iff->iff_Flags |= IFFF_CLIP;
    iff->iff_ClipUnit = (iff->iff_Stream > 0 && iff->iff_Stream <= 4)
        ? (UBYTE)(iff->iff_Stream - 1) : 0;
}

APTR OpenClipboard(LONG unitNumber) {
    LONG u = (unitNumber >= 0 && unitNumber < 4) ? unitNumber : 0;
    return (APTR)(uintptr_t)(u + 1);
}

void CloseClipboard(APTR clipHandle) {
    (void)clipHandle;
}

LONG OpenIFF(struct IFFHandle *iff, LONG rwMode) {
    if (!iff) return IFFERR_NOMEM;
    ULONG keep_clip = iff->iff_Flags & IFFF_CLIP;
    iff->iff_Flags = (ULONG)rwMode | keep_clip;
    iff->iff_Pos = 0;
    iff->iff_StackTop = -1;
    iff->iff_Depth = 0;
    iff->iff_AtChunkEnd = 0;
    wb_memset(iff->iff_ChunkExitPending, 0, sizeof(iff->iff_ChunkExitPending));
#ifdef PFS3_FREESTANDING
    if (iff->iff_Flags & IFFF_CLIP) {
        extern ULONG sys_clip_size(int unit);
        extern ULONG sys_clip_read(int unit, ULONG offset, void *data, ULONG len);
        int unit = (int)iff->iff_ClipUnit;
        if ((rwMode & IFFF_WRITE) == 0) {
            ULONG csz = sys_clip_size(unit);
            if (csz == 0) return IFFERR_EOF;
            if (csz > 4U * 1024U * 1024U) csz = 4U * 1024U * 1024U;
            UBYTE *cb = (UBYTE *)wb_zalloc(csz);
            if (!cb) return IFFERR_NOMEM;
            ULONG got = sys_clip_read(unit, 0, cb, csz);
            if (got == 0) { wb_free(cb); return IFFERR_EOF; }
            iff->iff_Buf = cb;
            iff->iff_BufSize = got;
            iff->iff_BufCap = csz;
            iff->iff_OwnsBuf = TRUE;
        } else {
            iff->iff_Buf = NULL;
            iff->iff_BufSize = 0;
            iff->iff_BufCap = 0;
            iff->iff_OwnsBuf = TRUE;
        }
    } else if (iff->iff_IsFile && iff->iff_Path[0] == '\0' && iff->iff_Stream != 0) {
        extern LONG dos_Read(ULONG fh_b, APTR buf, LONG len);
        if ((rwMode & IFFF_WRITE) == 0) {
            ULONG cap = 4096U, sz = 0;
            UBYTE *buf = (UBYTE *)wb_malloc(cap);
            if (!buf) return IFFERR_NOMEM;
            for (;;) {
                if (sz + 4096U > cap) {
                    ULONG ncap = cap * 2U;
                    UBYTE *nb = (UBYTE *)wb_malloc(ncap);
                    if (!nb) { wb_free(buf); return IFFERR_NOMEM; }
                    wb_memcpy(nb, buf, sz);
                    wb_free(buf);
                    buf = nb;
                    cap = ncap;
                }
                LONG r = dos_Read(iff->iff_Stream, buf + sz, 4096);
                if (r <= 0) break;
                sz += (ULONG)r;
            }
            if (sz == 0) {
                wb_free(buf);
                iff->iff_Buf = NULL;
                iff->iff_BufSize = 0;
                iff->iff_BufCap = 0;
                return IFFERR_EOF;
            }
            iff->iff_Buf = buf;
            iff->iff_BufSize = sz;
            iff->iff_BufCap = cap;
            iff->iff_OwnsBuf = TRUE;
        } else {
            iff->iff_Buf = NULL;
            iff->iff_BufSize = 0;
            iff->iff_BufCap = 0;
            iff->iff_OwnsBuf = TRUE;
        }
    }
#endif
    return 0;
}

void CloseIFF(struct IFFHandle *iff) {
    if (!iff) return;
    if ((iff->iff_Flags & IFFF_WRITE) && iff->iff_Buf && iff->iff_BufSize > 0) {
#ifdef PFS3_FREESTANDING
        if (iff->iff_Flags & IFFF_CLIP) {
            extern ULONG sys_clip_write(int unit, ULONG offset, const void *data, ULONG len);
            (void)sys_clip_write((int)iff->iff_ClipUnit, 0, iff->iff_Buf, iff->iff_BufSize);
        } else
#endif
        if (iff->iff_IsFile) {
            if (iff->iff_Path[0]) {
                wb_file_write_all(iff->iff_Path, iff->iff_Buf, iff->iff_BufSize);
            }
#ifdef PFS3_FREESTANDING
            else if (iff->iff_Stream != 0) {
                extern LONG dos_Write(ULONG fh_b, CONST_APTR buf, LONG len);
                (void)dos_Write(iff->iff_Stream, iff->iff_Buf, (LONG)iff->iff_BufSize);
            }
#endif
        }
    }
    free_all_props_colls_items(iff);
    if (iff->iff_OwnsBuf && iff->iff_Buf) {
        wb_free(iff->iff_Buf);
        iff->iff_Buf = NULL;
    }
    iff->iff_StackTop = -1;
    iff->iff_Depth = 0;
    iff->iff_AtChunkEnd = 0;
}

struct ContextNode *CurrentChunk(struct IFFHandle *iff) {
    if (!iff || iff->iff_StackTop < 0) return NULL;
    return &iff->iff_Stack[iff->iff_StackTop];
}

struct ContextNode *ParentChunk(struct ContextNode *cn) {
    if (!cn) return NULL;
    return (struct ContextNode *)cn->cn_Node.mln_Pred;
}

struct ContextNode *FindPropContext(struct IFFHandle *iff) {
    if (!iff || iff->iff_StackTop < 0) return NULL;
    for (LONG i = iff->iff_StackTop; i >= 0; i--) {
        if (iff->iff_Stack[i].cn_ID == ID_LIST) return &iff->iff_Stack[i];
    }
    return NULL;
}

STRPTR IDtoStr(LONG id, STRPTR buf) {
    if (!buf) return NULL;
    buf[0] = (char)((id >> 24) & 0xFF);
    buf[1] = (char)((id >> 16) & 0xFF);
    buf[2] = (char)((id >> 8) & 0xFF);
    buf[3] = (char)(id & 0xFF);
    buf[4] = '\0';
    return buf;
}

LONG PropChunk(struct IFFHandle *iff, LONG type, LONG id) {
    if (!iff || iff->iff_PropRuleCnt >= IFF_MAX_RULES) return IFFERR_NOMEM;
    iff->iff_PropRules[iff->iff_PropRuleCnt].type = type;
    iff->iff_PropRules[iff->iff_PropRuleCnt].id = id;
    iff->iff_PropRuleCnt++;
    return 0;
}

struct StoredProperty *FindProp(struct IFFHandle *iff, LONG type, LONG id) {
    if (!iff) return NULL;
    for (struct StoredProperty *sp = iff->iff_Props; sp; sp = sp->sp_Next) {
        if (sp->sp_ID == id && (type == 0 || sp->sp_Type == type)) return sp;
    }
    return NULL;
}

LONG StopChunk(struct IFFHandle *iff, LONG type, LONG id) {
    if (!iff || iff->iff_StopRuleCnt >= IFF_MAX_RULES) return IFFERR_NOMEM;
    iff->iff_StopRules[iff->iff_StopRuleCnt].type = type;
    iff->iff_StopRules[iff->iff_StopRuleCnt].id = id;
    iff->iff_StopRuleCnt++;
    return 0;
}

LONG StopOnExit(struct IFFHandle *iff, LONG type, LONG id) {
    if (!iff || iff->iff_StopExitRuleCnt >= IFF_MAX_RULES) return IFFERR_NOMEM;
    iff->iff_StopExitRules[iff->iff_StopExitRuleCnt].type = type;
    iff->iff_StopExitRules[iff->iff_StopExitRuleCnt].id = id;
    iff->iff_StopExitRuleCnt++;
    return 0;
}

LONG CollectionChunk(struct IFFHandle *iff, LONG type, LONG id) {
    if (!iff || iff->iff_CollRuleCnt >= IFF_MAX_RULES) return IFFERR_NOMEM;
    iff->iff_CollRules[iff->iff_CollRuleCnt].type = type;
    iff->iff_CollRules[iff->iff_CollRuleCnt].id = id;
    iff->iff_CollRuleCnt++;
    return 0;
}

struct CollectionItem *FindCollection(struct IFFHandle *iff, LONG type, LONG id) {
    if (!iff) return NULL;
    for (struct CollectionItem *ci = iff->iff_Colls; ci; ci = ci->ci_Next) {
        if (ci->ci_ID == id && (type == 0 || ci->ci_Type == type)) return ci;
    }
    return NULL;
}

/* ==================== LocalContextItem & Handlers ==================== */
APTR AllocLocalItem(LONG type, LONG id, LONG ident, LONG dataSize) {
    struct LocalContextItem *lci = (struct LocalContextItem *)wb_zalloc(sizeof(*lci));
    if (!lci) return NULL;
    lci->lci_Type = (ULONG)type;
    lci->lci_ID = (ULONG)id;
    lci->lci_Ident = (ULONG)ident;
    lci->lci_Depth = -1;
    if (dataSize > 0) {
        lci->lci_Data = wb_zalloc((size_t)dataSize);
        if (!lci->lci_Data) { wb_free(lci); return NULL; }
        lci->lci_Size = (ULONG)dataSize;
    }
    return lci;
}

APTR LocalItemData(APTR localItem) {
    struct LocalContextItem *lci = (struct LocalContextItem *)localItem;
    return lci ? lci->lci_Data : NULL;
}

void SetLocalItemPurge(APTR localItem, struct Hook *purgeHook) {
    struct LocalContextItem *lci = (struct LocalContextItem *)localItem;
    if (lci) lci->lci_PurgeHook = purgeHook;
}

void FreeLocalItem(APTR localItem) {
    struct LocalContextItem *lci = (struct LocalContextItem *)localItem;
    if (!lci) return;
    if (lci->lci_Owner) {
        struct LocalContextItem **pp = &lci->lci_Owner->iff_LocalItems;
        while (*pp) {
            if (*pp == lci) {
                *pp = (struct LocalContextItem *)lci->lci_Node.mln_Succ;
                break;
            }
            pp = (struct LocalContextItem **)&(*pp)->lci_Node.mln_Succ;
        }
    }
    free_local_item_mem(lci);
}

APTR FindLocalItem(struct IFFHandle *iff, LONG type, LONG id, LONG ident) {
    if (!iff) return NULL;
    for (struct LocalContextItem *lci = iff->iff_LocalItems; lci;
         lci = (struct LocalContextItem *)lci->lci_Node.mln_Succ) {
        if (lci->lci_Ident == (ULONG)ident &&
            (lci->lci_ID == (ULONG)id || lci->lci_ID == 0) &&
            (lci->lci_Type == (ULONG)type || lci->lci_Type == 0)) {
            return lci;
        }
    }
    return NULL;
}

static LONG store_item_depth(struct IFFHandle *iff, APTR localItem, LONG depth) {
    struct LocalContextItem *lci = (struct LocalContextItem *)localItem;
    if (!iff || !lci) return IFFERR_NOSCOPE;
    /* Detach if already linked */
    if (lci->lci_Owner == iff) {
        struct LocalContextItem **pp = &iff->iff_LocalItems;
        while (*pp) {
            if (*pp == lci) {
                *pp = (struct LocalContextItem *)lci->lci_Node.mln_Succ;
                break;
            }
            pp = (struct LocalContextItem **)&(*pp)->lci_Node.mln_Succ;
        }
    }
    lci->lci_Owner = iff;
    lci->lci_Depth = depth;
    lci->lci_Node.mln_Succ = (struct MinNode *)iff->iff_LocalItems;
    iff->iff_LocalItems = lci;
    return 0;
}

LONG StoreLocalItem(struct IFFHandle *iff, APTR localItem, LONG position) {
    if (!iff || !localItem) return IFFERR_NOSCOPE;
    LONG depth = -1;
    if (position == IFFSLI_ROOT) {
        depth = -1; /* persists for lifetime of handle */
    } else if (position == IFFSLI_PROP) {
        struct ContextNode *pc = FindPropContext(iff);
        if (!pc) return IFFERR_NOSCOPE;
        depth = (LONG)(pc - iff->iff_Stack);
    } else { /* IFFSLI_TOP (or 0 default) */
        depth = iff->iff_StackTop;
    }
    return store_item_depth(iff, localItem, depth);
}

void StoreItemInContext(struct IFFHandle *iff, APTR localItem, struct ContextNode *cn) {
    if (!iff || !localItem) return;
    LONG depth = -1;
    if (cn && cn >= &iff->iff_Stack[0] && cn <= &iff->iff_Stack[IFF_MAX_DEPTH - 1]) {
        depth = (LONG)(cn - iff->iff_Stack);
    }
    (void)store_item_depth(iff, localItem, depth);
}

LONG EntryHandler(struct IFFHandle *iff, LONG type, LONG id, LONG position,
                  struct Hook *handler, APTR object) {
    if (!iff || !handler) return IFFERR_NOSCOPE;
    APTR li = AllocLocalItem(type, id, IFFLCI_ENTRYHANDLER, (LONG)sizeof(iff_handler_node_t));
    if (!li) return IFFERR_NOMEM;
    iff_handler_node_t *hn = (iff_handler_node_t *)LocalItemData(li);
    if (hn) { hn->hook = handler; hn->object = object; }
    LONG rc = StoreLocalItem(iff, li, position);
    if (rc != 0) FreeLocalItem(li);
    return rc;
}

LONG ExitHandler(struct IFFHandle *iff, LONG type, LONG id, LONG position,
                 struct Hook *handler, APTR object) {
    if (!iff || !handler) return IFFERR_NOSCOPE;
    APTR li = AllocLocalItem(type, id, IFFLCI_EXITHANDLER, (LONG)sizeof(iff_handler_node_t));
    if (!li) return IFFERR_NOMEM;
    iff_handler_node_t *hn = (iff_handler_node_t *)LocalItemData(li);
    if (hn) { hn->hook = handler; hn->object = object; }
    LONG rc = StoreLocalItem(iff, li, position);
    if (rc != 0) FreeLocalItem(li);
    return rc;
}

static LONG fire_handlers(struct IFFHandle *iff, ULONG ident, LONG type, LONG id) {
    for (struct LocalContextItem *lci = iff->iff_LocalItems; lci;
         lci = (struct LocalContextItem *)lci->lci_Node.mln_Succ) {
        if (lci->lci_Ident == ident &&
            (lci->lci_Type == 0 || lci->lci_Type == (ULONG)type) &&
            (lci->lci_ID == 0 || lci->lci_ID == (ULONG)id)) {
            iff_handler_node_t *hn = (iff_handler_node_t *)lci->lci_Data;
            if (hn && hn->hook) {
                LONG cmd = (ident == IFFLCI_ENTRYHANDLER) ? IFFCMD_INIT : IFFCMD_CLEANUP;
                LONG pkt = cmd;
                (void)pkt;
                ULONG rc = invoke_hook(hn->hook, hn->object, &iff);
                if (rc != 0) return (LONG)rc;
            }
        }
    }
    return 0;
}

/* ==================== Chunk Push / Pop / I/O ==================== */
LONG PushChunk(struct IFFHandle *iff, LONG type, LONG id, LONG size) {
    if (!iff || iff->iff_StackTop + 1 >= IFF_MAX_DEPTH) return IFFERR_NOMEM;
    if (!(iff->iff_Flags & IFFF_WRITE)) return IFFERR_WRITE;
    /* EA IFF 85 Section 5: PROP may only appear directly inside a LIST */
    if (id == ID_PROP && (iff->iff_StackTop < 0 || iff->iff_Stack[iff->iff_StackTop].cn_ID != ID_LIST)) {
        return IFFERR_SYNTAX;
    }
    int hdr_len = is_container_id(id) ? 12 : 8;
    if (iff_ensure_cap(iff, iff->iff_Pos + (ULONG)hdr_len) != 0) return IFFERR_NOMEM;
    wb_wbe32(iff->iff_Buf + iff->iff_Pos, (ULONG)id);
    LONG sz_pos = (LONG)iff->iff_Pos + 4;
    wb_wbe32(iff->iff_Buf + iff->iff_Pos + 4, (size >= 0) ? (ULONG)size : 0U);
    iff->iff_Pos += 8;
    if (is_container_id(id)) {
        wb_wbe32(iff->iff_Buf + iff->iff_Pos, (ULONG)type);
        iff->iff_Pos += 4;
    }
    if (iff->iff_Pos > iff->iff_BufSize) iff->iff_BufSize = iff->iff_Pos;
    iff->iff_StackTop++;
    struct ContextNode *cn = &iff->iff_Stack[iff->iff_StackTop];
    wb_memset(cn, 0, sizeof(*cn));
    cn->cn_ID = id;
    cn->cn_Type = type;
    cn->cn_Size = size;
    cn->cn_Scan = 0;
    cn->cn_DataOff = (LONG)iff->iff_Pos;
    cn->cn_Node.mln_Pred = (iff->iff_StackTop > 0) ? (struct MinNode *)&iff->iff_Stack[iff->iff_StackTop - 1] : NULL;
    iff->iff_WriteSizePos[iff->iff_StackTop] = sz_pos;
    iff->iff_Depth = iff->iff_StackTop + 1;
    return 0;
}

LONG WriteChunkBytes(struct IFFHandle *iff, CONST_APTR buf, LONG numBytes) {
    if (!iff || iff->iff_StackTop < 0 || numBytes < 0) return IFFERR_WRITE;
    if (iff_ensure_cap(iff, iff->iff_Pos + (ULONG)numBytes) != 0) return IFFERR_NOMEM;
    if (numBytes > 0 && buf) wb_memcpy(iff->iff_Buf + iff->iff_Pos, buf, (size_t)numBytes);
    iff->iff_Pos += (ULONG)numBytes;
    if (iff->iff_Pos > iff->iff_BufSize) iff->iff_BufSize = iff->iff_Pos;
    iff->iff_Stack[iff->iff_StackTop].cn_Scan += numBytes;
    return numBytes;
}

LONG PopChunk(struct IFFHandle *iff) {
    if (!iff || iff->iff_StackTop < 0) return IFFERR_NOSCOPE;
    if (iff->iff_Flags & IFFF_WRITE) {
        int top = iff->iff_StackTop;
        struct ContextNode *cn = &iff->iff_Stack[top];
        ULONG payload = is_container_id(cn->cn_ID)
            ? (iff->iff_Pos - (ULONG)cn->cn_DataOff + 4U)
            : (iff->iff_Pos - (ULONG)cn->cn_DataOff);
        wb_wbe32(iff->iff_Buf + iff->iff_WriteSizePos[top], payload);
        /* Pad to even byte boundary (pad byte NOT counted in ckSize) */
        if (iff->iff_Pos & 1U) {
            if (iff_ensure_cap(iff, iff->iff_Pos + 1U) != 0) return IFFERR_NOMEM;
            iff->iff_Buf[iff->iff_Pos++] = 0;
            if (iff->iff_Pos > iff->iff_BufSize) iff->iff_BufSize = iff->iff_Pos;
        }
        iff->iff_StackTop--;
        iff->iff_Depth = iff->iff_StackTop + 1;
        return 0;
    } else {
        LONG top = iff->iff_StackTop;
        struct ContextNode *cn = &iff->iff_Stack[top];
        BOOL keep_top = (top == 0 && (iff->iff_Flags & IFFF_READ) == 0 && !is_container_id(cn->cn_ID));
        (void)keep_top;
        /* Keep props collected in a standalone top-level FORM when finishing at EOF,
         * but ALWAYS purge properties/items when exiting a nested container/FORM
         * so sibling FORMs inherit enclosing LIST PROPs cleanly! */
        BOOL is_standalone_root_exit = (top == 0 && iff->iff_AtChunkEnd == 0);
        purge_scope_items(iff, top, is_standalone_root_exit);
        ULONG end_off = (ULONG)cn->cn_DataOff + (ULONG)cn->cn_Size;
        if (cn->cn_Size & 1) end_off++;
        if (end_off > iff->iff_BufSize) end_off = iff->iff_BufSize;
        iff->iff_Pos = end_off;
        iff->iff_ChunkExitPending[top] = 0;
        iff->iff_StackTop--;
        iff->iff_Depth = iff->iff_StackTop + 1;
        iff->iff_AtChunkEnd = 0;
        return 0;
    }
}

LONG ReadChunkBytes(struct IFFHandle *iff, APTR buf, LONG numBytes) {
    if (!iff || iff->iff_StackTop < 0 || numBytes < 0) return IFFERR_READ;
    struct ContextNode *cn = &iff->iff_Stack[iff->iff_StackTop];
    LONG avail = cn->cn_Size - cn->cn_Scan;
    if (avail <= 0) return 0;
    if (numBytes > avail) numBytes = avail;
    if (iff->iff_Pos + (ULONG)numBytes > iff->iff_BufSize) {
        numBytes = (LONG)(iff->iff_BufSize - iff->iff_Pos);
    }
    if (numBytes <= 0) return 0;
    if (buf) wb_memcpy(buf, iff->iff_Buf + iff->iff_Pos, (size_t)numBytes);
    iff->iff_Pos += (ULONG)numBytes;
    cn->cn_Scan += numBytes;
    return numBytes;
}

LONG ReadChunkRecords(struct IFFHandle *iff, APTR buf, LONG bytesPerRec, LONG numRecs) {
    if (bytesPerRec <= 0 || numRecs <= 0) return 0;
    LONG got = ReadChunkBytes(iff, buf, bytesPerRec * numRecs);
    return (got > 0) ? (got / bytesPerRec) : got;
}

LONG WriteChunkRecords(struct IFFHandle *iff, CONST_APTR buf, LONG bytesPerRec, LONG numRecs) {
    if (!iff || !buf || bytesPerRec <= 0 || numRecs <= 0) return 0;
    LONG wr = WriteChunkBytes(iff, buf, bytesPerRec * numRecs);
    return (wr >= 0) ? (wr / bytesPerRec) : wr;
}

static void store_prop(struct IFFHandle *iff, LONG type, LONG id, const UBYTE *data, LONG sz, LONG depth) {
    struct StoredProperty *sp = (struct StoredProperty *)wb_zalloc(sizeof(*sp));
    if (!sp) return;
    sp->sp_Type = type;
    sp->sp_ID = id;
    sp->sp_Size = sz;
    sp->sp_Depth = depth;
    if (sz > 0) {
        sp->sp_Data = wb_malloc((size_t)sz);
        if (sp->sp_Data) wb_memcpy(sp->sp_Data, data, (size_t)sz);
    }
    sp->sp_Next = iff->iff_Props;
    iff->iff_Props = sp;
}

static void store_coll(struct IFFHandle *iff, LONG type, LONG id, const UBYTE *data, LONG sz, LONG depth) {
    struct CollectionItem *ci = (struct CollectionItem *)wb_zalloc(sizeof(*ci));
    if (!ci) return;
    ci->ci_Type = type;
    ci->ci_ID = id;
    ci->ci_Size = sz;
    ci->ci_Depth = depth;
    if (sz > 0) {
        ci->ci_Data = wb_malloc((size_t)sz);
        if (ci->ci_Data) wb_memcpy(ci->ci_Data, data, (size_t)sz);
    }
    ci->ci_Next = iff->iff_Colls;
    iff->iff_Colls = ci;
}

LONG ParseIFF(struct IFFHandle *iff, LONG control) {
    if (!iff || !iff->iff_Buf) return IFFERR_READ;
    for (;;) {
        if (iff->iff_AtChunkEnd == 2) {
            iff->iff_AtChunkEnd = 0;
            PopChunk(iff);
        } else if (iff->iff_AtChunkEnd == 1) {
            if (iff->iff_StackTop >= 0) {
                struct ContextNode *cn = &iff->iff_Stack[iff->iff_StackTop];
                LONG eh_rc = fire_handlers(iff, IFFLCI_EXITHANDLER, cn->cn_Type, cn->cn_ID);
                if (eh_rc == IFF_RETURN2CLIENT) {
                    iff->iff_AtChunkEnd = 2;
                    return IFFERR_EOC;
                }
                if (eh_rc != 0) return eh_rc;
                if (rule_match(iff->iff_StopExitRules, iff->iff_StopExitRuleCnt, cn->cn_Type, cn->cn_ID)) {
                    iff->iff_AtChunkEnd = 2;
                    return IFFERR_EOC;
                }
            }
            if (control == IFFPARSE_SCAN) {
                iff->iff_AtChunkEnd = 0;
                PopChunk(iff);
            } else {
                iff->iff_AtChunkEnd = 2;
                return IFFERR_EOC;
            }
        }
        /* Check if current container ended */
        if (iff->iff_StackTop >= 0) {
            struct ContextNode *top = &iff->iff_Stack[iff->iff_StackTop];
            ULONG end_off = (ULONG)top->cn_DataOff + (ULONG)top->cn_Size;
            if (iff->iff_Pos >= end_off) {
                LONG eh_rc = fire_handlers(iff, IFFLCI_EXITHANDLER, top->cn_Type, top->cn_ID);
                if (eh_rc == IFF_RETURN2CLIENT) {
                    iff->iff_AtChunkEnd = 2;
                    return IFFERR_EOC;
                }
                if (eh_rc != 0) return eh_rc;
                if (rule_match(iff->iff_StopExitRules, iff->iff_StopExitRuleCnt, top->cn_Type, top->cn_ID)) {
                    iff->iff_AtChunkEnd = 2;
                    return IFFERR_EOC;
                }
                if (control != IFFPARSE_SCAN) {
                    iff->iff_AtChunkEnd = 2;
                    return IFFERR_EOC;
                }
                PopChunk(iff);
                continue;
            }
        }
        /* Respect parent container virtual EOF */
        ULONG limit = iff->iff_BufSize;
        if (iff->iff_StackTop >= 0) {
            struct ContextNode *top = &iff->iff_Stack[iff->iff_StackTop];
            ULONG end_off = (ULONG)top->cn_DataOff + (ULONG)top->cn_Size;
            if (end_off < limit) limit = end_off;
        }
        if (iff->iff_Pos + 8 > limit) {
            if (iff->iff_StackTop >= 0) {
                if (iff->iff_Pos == limit) continue;
                return IFFERR_MANGLED;
            }
            return IFFERR_EOF;
        }
        LONG id = (LONG)wb_be32(iff->iff_Buf + iff->iff_Pos);
        LONG sz = (LONG)wb_be32(iff->iff_Buf + iff->iff_Pos + 4);
        if (sz < 0) return IFFERR_MANGLED;
        if (iff->iff_Pos + 8U + (ULONG)sz > limit) return IFFERR_MANGLED;
        iff->iff_Pos += 8;

        /* Top-level must be FORM, LIST, or CAT per EA IFF 85 Section 6 */
        if (iff->iff_StackTop < 0 && id != ID_FORM && id != ID_LIST && id != ID_CAT) {
            if (id == ID_NULL) {
                iff->iff_Pos += (ULONG)sz + ((ULONG)sz & 1U);
                continue;
            }
            return IFFERR_NOTIFF;
        }

        if (is_container_id(id)) {
            if (sz < 4 || iff->iff_Pos + 4 > limit) return IFFERR_MANGLED;
            /* EA IFF 85 Section 5: PROP is only legal directly inside a LIST */
            if (id == ID_PROP && (iff->iff_StackTop < 0 || iff->iff_Stack[iff->iff_StackTop].cn_ID != ID_LIST)) {
                return IFFERR_SYNTAX;
            }
            LONG type = (LONG)wb_be32(iff->iff_Buf + iff->iff_Pos);
            iff->iff_Pos += 4;
            if (iff->iff_StackTop + 1 >= IFF_MAX_DEPTH) return IFFERR_NOMEM;
            iff->iff_StackTop++;
            struct ContextNode *cn = &iff->iff_Stack[iff->iff_StackTop];
            wb_memset(cn, 0, sizeof(*cn));
            cn->cn_ID = id;
            cn->cn_Type = type;
            cn->cn_Size = sz - 4;
            cn->cn_DataOff = (LONG)iff->iff_Pos;
            cn->cn_Node.mln_Pred = (iff->iff_StackTop > 0) ? (struct MinNode *)&iff->iff_Stack[iff->iff_StackTop - 1] : NULL;
            iff->iff_Depth = iff->iff_StackTop + 1;

            LONG eh_rc = fire_handlers(iff, IFFLCI_ENTRYHANDLER, type, id);
            if (eh_rc == IFF_RETURN2CLIENT) return 0;
            if (eh_rc != 0) return eh_rc;

            if (control != IFFPARSE_SCAN) return 0;
            continue;
        }

        /* Skip EA IFF 85 filler chunks ("    ") during SCAN */
        if (id == ID_NULL && control == IFFPARSE_SCAN) {
            iff->iff_Pos += (ULONG)sz + ((ULONG)sz & 1U);
            continue;
        }

        /* Leaf chunk */
        LONG parent_depth = iff->iff_StackTop;
        LONG parent_id    = (parent_depth >= 0) ? iff->iff_Stack[parent_depth].cn_ID : 0;
        LONG parent_type  = (parent_depth >= 0) ? iff->iff_Stack[parent_depth].cn_Type : 0;
        /* If inside a PROP inside a LIST, attach stored properties to the enclosing LIST! */
        LONG prop_depth   = parent_depth;
        if (parent_id == ID_PROP && parent_depth >= 1 && iff->iff_Stack[parent_depth - 1].cn_ID == ID_LIST) {
            prop_depth = parent_depth - 1;
        }

        if (iff->iff_StackTop + 1 >= IFF_MAX_DEPTH) return IFFERR_NOMEM;
        iff->iff_StackTop++;
        struct ContextNode *cn = &iff->iff_Stack[iff->iff_StackTop];
        wb_memset(cn, 0, sizeof(*cn));
        cn->cn_ID = id;
        cn->cn_Type = parent_type;
        cn->cn_Size = sz;
        cn->cn_DataOff = (LONG)iff->iff_Pos;
        cn->cn_Node.mln_Pred = (iff->iff_StackTop > 0) ? (struct MinNode *)&iff->iff_Stack[iff->iff_StackTop - 1] : NULL;
        iff->iff_Depth = iff->iff_StackTop + 1;
        iff->iff_AtChunkEnd = 1;

        if (rule_match(iff->iff_PropRules, iff->iff_PropRuleCnt, parent_type, id)) {
            if (iff->iff_Pos + (ULONG)sz <= iff->iff_BufSize)
                store_prop(iff, parent_type, id, iff->iff_Buf + iff->iff_Pos, sz, prop_depth);
        }
        if (rule_match(iff->iff_CollRules, iff->iff_CollRuleCnt, parent_type, id)) {
            if (iff->iff_Pos + (ULONG)sz <= iff->iff_BufSize)
                store_coll(iff, parent_type, id, iff->iff_Buf + iff->iff_Pos, sz, prop_depth);
        }

        LONG eh_rc = fire_handlers(iff, IFFLCI_ENTRYHANDLER, parent_type, id);
        if (eh_rc == IFF_RETURN2CLIENT) return 0;
        if (eh_rc != 0) return eh_rc;

        if (control != IFFPARSE_SCAN || rule_match(iff->iff_StopRules, iff->iff_StopRuleCnt, parent_type, id)) {
            return 0;
        }
    }
}

BOOL GoodID(LONG id) {
    for (int i = 0; i < 4; i++) {
        UBYTE c = (UBYTE)((id >> (24 - i * 8)) & 0xFFU);
        if (c < 0x20 || c > 0x7E) return FALSE;
    }
    /* EA IFF 85: no leading spaces except ID_NULL ("    ") */
    if (id != ID_NULL && ((id >> 24) & 0xFF) == ' ') return FALSE;
    return TRUE;
}

BOOL GoodType(LONG type) {
    if (!GoodID(type)) return FALSE;
    for (int i = 0; i < 4; i++) {
        UBYTE c = (UBYTE)((type >> (24 - i * 8)) & 0xFFU);
        if (c == ' ' && i < 3) return FALSE;
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')) return FALSE;
    }
    return TRUE;
}

LONG PropChunks(struct IFFHandle *iff, const LONG *propArray, LONG numPairs) {
    for (LONG i = 0; i < numPairs; i++) {
        LONG rc = PropChunk(iff, propArray[i * 2], propArray[i * 2 + 1]);
        if (rc != 0) return rc;
    }
    return 0;
}

LONG StopChunks(struct IFFHandle *iff, const LONG *propArray, LONG numPairs) {
    for (LONG i = 0; i < numPairs; i++) {
        LONG rc = StopChunk(iff, propArray[i * 2], propArray[i * 2 + 1]);
        if (rc != 0) return rc;
    }
    return 0;
}

LONG CollectionChunks(struct IFFHandle *iff, const LONG *propArray, LONG numPairs) {
    for (LONG i = 0; i < numPairs; i++) {
        LONG rc = CollectionChunk(iff, propArray[i * 2], propArray[i * 2 + 1]);
        if (rc != 0) return rc;
    }
    return 0;
}
