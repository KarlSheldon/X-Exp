/* Clean-room rexxsupport.library v34.9 (on-disk Amiga Hunk shared library).
 * Standard ARexx function dispatch at LVO -30 Query(rm, result_out) -> rc.
 * Implements ALLOCMEM, FREEMEM, OPENPORT, CLOSEPORT, GETPKT, WAITPKT,
 * GETARG, REPLY, SHOWDIR, SHOWLIST, STATEF, MAKEDIR, DELETE, RENAME,
 * DELAY, BADDR, NEXT, NULL, FORBID, PERMIT.
 */
#include "aminet_lib_common.h"

#define ACCESS_READ_MODE (-2)
#define LDF_DEVICES      0x0004U
#define LDF_VOLUMES      0x0008U
#define LDF_ASSIGNS      0x0010U
#define LDF_READ         0x0001U

typedef struct {
    struct Message rm_Node;
    APTR   rm_TaskBlock;
    APTR   rm_LibBase;
    LONG   rm_Action;
    LONG   rm_Result1;
    LONG   rm_Result2;
    STRPTR rm_Args[16];
} rexx_msg_t;

typedef struct {
    int             used;
    char            name[40];
    char           *name_copy;
    struct MsgPort *port;
} rx_sup_port_t;

static struct Library *g_dos = NULL;
static struct Library *g_rxs = NULL;
static rx_sup_port_t   g_ports[16];

struct Library *rxsup_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 34;
    lib->lib_Revision = 9;
    g_dos = am_OpenLibrary("dos.library", 36);
    g_rxs = am_OpenLibrary("rexxsyslib.library", 36);
    memset(g_ports, 0, sizeof(g_ports));
    return lib;
}

static char rxsup_up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }

static STRPTR rxsup_mkarg(const char *s) {
    if (!g_rxs) return NULL;
    const char *src = s ? s : "";
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)src;
    r.d[0] = (ULONG)am_strlen(src);
    return (STRPTR)(uintptr_t)__amiga_lvo_call(g_rxs, -126 /* CreateArgstring */, &r);
}

static ULONG rxsup_parse_hex(const char *s) {
    if (!s) return 0U;
    while (*s == ' ' || *s == '\t') s++;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    else if (s[0] == '$') s++;
    ULONG v = 0U;
    while (*s) {
        char c = *s++;
        ULONG d;
        if (c >= '0' && c <= '9') d = (ULONG)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (ULONG)(10 + c - 'a');
        else if (c >= 'A' && c <= 'F') d = (ULONG)(10 + c - 'A');
        else break;
        v = (v << 4) | d;
    }
    return v;
}

static void rxsup_fmt_hex8(ULONG v, char *buf) {
    static const char hx[] = "0123456789ABCDEF";
    for (int i = 7; i >= 0; i--) {
        buf[i] = hx[v & 0x0FU];
        v >>= 4;
    }
    buf[8] = '\0';
}

static void rxsup_append_item(char *out, ULONG cap, const char *item, char sep) {
    if (!item || !item[0]) return;
    ULONG cur = am_strlen(out);
    ULONG ilen = am_strlen(item);
    if (cur > 0) {
        if (cur + 1U + ilen >= cap) return;
        out[cur++] = sep;
        out[cur] = '\0';
    } else if (ilen >= cap) {
        return;
    }
    memcpy(out + cur, item, ilen + 1U);
}

static void rxsup_append_u32(char *out, ULONG cap, ULONG v) {
    char tmp[16];
    am_ultoa(v, tmp, 10);
    ULONG cur = am_strlen(out);
    ULONG tl = am_strlen(tmp);
    if (cur + tl < cap) memcpy(out + cur, tmp, tl + 1U);
}

static struct MsgPort *rxsup_find_port(const char *name) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)name;
    return (struct MsgPort *)(uintptr_t)__amiga_lvo_call(g_sysbase, -390 /* FindPort */, &r);
}

static struct MsgPort *rxsup_create_msgport(void) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    return (struct MsgPort *)(uintptr_t)__amiga_lvo_call(g_sysbase, -666 /* CreateMsgPort */, &r);
}

static void rxsup_delete_msgport(struct MsgPort *mp) {
    if (!mp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)mp;
    (void)__amiga_lvo_call(g_sysbase, -672 /* DeleteMsgPort */, &r);
}

static void rxsup_add_port(struct MsgPort *mp) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)mp;
    (void)__amiga_lvo_call(g_sysbase, -354 /* AddPort */, &r);
}

static void rxsup_rem_port(struct MsgPort *mp) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)mp;
    (void)__amiga_lvo_call(g_sysbase, -360 /* RemPort */, &r);
}

static struct Message *rxsup_get_msg(struct MsgPort *mp) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)mp;
    return (struct Message *)(uintptr_t)__amiga_lvo_call(g_sysbase, -372 /* GetMsg */, &r);
}

static void rxsup_reply_msg(struct Message *m) {
    if (!m) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)m;
    (void)__amiga_lvo_call(g_sysbase, -378 /* ReplyMsg */, &r);
}

static LONG rxsup_exnext(BPTR lock, APTR fib) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lock;
    r.d[2] = (ULONG)(uintptr_t)fib;
    return (LONG)__amiga_lvo_call(g_dos, -108 /* ExNext */, &r);
}

static APTR rxsup_lock_doslist(ULONG flags) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = flags;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_dos, -654 /* LockDosList */, &r);
}

static void rxsup_unlock_doslist(ULONG flags) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = flags;
    (void)__amiga_lvo_call(g_dos, -660 /* UnLockDosList */, &r);
}

static APTR rxsup_next_dosentry(APTR dl, ULONG flags) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)dl;
    r.d[2] = flags;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_dos, -690 /* NextDosEntry */, &r);
}

static void rxsup_forbid(void) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    (void)__amiga_lvo_call(g_sysbase, -132 /* Forbid */, &r);
}

static void rxsup_permit(void) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    (void)__amiga_lvo_call(g_sysbase, -138 /* Permit */, &r);
}

LONG c_RXSUP_Query(rexx_msg_t *rm, STRPTR *result_out) {
    if (!rm || !result_out || !rm->rm_Args[0]) return 1;
    *result_out = NULL;
    int argc = (int)(rm->rm_Action & 0x0FUL);
    const char *fn = rm->rm_Args[0];
    const char *a1 = (argc >= 1 && rm->rm_Args[1]) ? rm->rm_Args[1] : "";
    const char *a2 = (argc >= 2 && rm->rm_Args[2]) ? rm->rm_Args[2] : "";
    const char *a3 = (argc >= 3 && rm->rm_Args[3]) ? rm->rm_Args[3] : "";
    char buf[1024];
    buf[0] = '\0';

    if (am_stricmp(fn, "ALLOCMEM") == 0) {
        LONG sz = am_atoi(a1);
        ULONG attr = (argc >= 2 && a2[0]) ? rxsup_parse_hex(a2) : MEMF_CLEAR;
        if (attr == 0U) attr = MEMF_CLEAR;
        if (sz <= 0 || sz > 16777216) {
            *result_out = rxsup_mkarg("00000000");
            return 0;
        }
        APTR mem = am_AllocMem((ULONG)sz, attr);
        rxsup_fmt_hex8((ULONG)(uintptr_t)mem, buf);
        *result_out = rxsup_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "FREEMEM") == 0) {
        ULONG p = rxsup_parse_hex(a1);
        LONG sz = am_atoi(a2);
        if (p && sz > 0) am_FreeMem((APTR)(uintptr_t)p, (ULONG)sz);
        *result_out = rxsup_mkarg("1");
        return 0;
    }
    if (am_stricmp(fn, "OPENPORT") == 0) {
        if (!a1[0] || rxsup_find_port(a1)) {
            *result_out = rxsup_mkarg("0");
            return 0;
        }
        for (int i = 0; i < 16; i++) {
            if (!g_ports[i].used) {
                struct MsgPort *mp = rxsup_create_msgport();
                if (!mp) { *result_out = rxsup_mkarg("0"); return 0; }
                ULONG nl = am_strlen(a1);
                char *nc = (char *)am_AllocMem(nl + 1U, MEMF_PUBLIC | MEMF_CLEAR);
                if (!nc) { rxsup_delete_msgport(mp); *result_out = rxsup_mkarg("0"); return 0; }
                memcpy(nc, a1, nl + 1U);
                mp->mp_Node.ln_Name = nc;
                mp->mp_Node.ln_Pri = 0;
                rxsup_add_port(mp);
                g_ports[i].used = 1;
                am_strncpy(g_ports[i].name, a1, sizeof(g_ports[i].name));
                g_ports[i].name_copy = nc;
                g_ports[i].port = mp;
                *result_out = rxsup_mkarg("1");
                return 0;
            }
        }
        *result_out = rxsup_mkarg("0");
        return 0;
    }
    if (am_stricmp(fn, "CLOSEPORT") == 0) {
        for (int i = 0; i < 16; i++) {
            if (g_ports[i].used && am_stricmp(g_ports[i].name, a1) == 0) {
                struct MsgPort *mp = g_ports[i].port;
                struct Message *m;
                while ((m = rxsup_get_msg(mp)) != NULL) rxsup_reply_msg(m);
                rxsup_rem_port(mp);
                rxsup_delete_msgport(mp);
                if (g_ports[i].name_copy) {
                    am_FreeMem(g_ports[i].name_copy, am_strlen(g_ports[i].name_copy) + 1U);
                }
                memset(&g_ports[i], 0, sizeof(g_ports[i]));
                *result_out = rxsup_mkarg("1");
                return 0;
            }
        }
        *result_out = rxsup_mkarg("0");
        return 0;
    }
    if (am_stricmp(fn, "GETPKT") == 0) {
        struct MsgPort *mp = rxsup_find_port(a1);
        struct Message *m = mp ? rxsup_get_msg(mp) : NULL;
        rxsup_fmt_hex8((ULONG)(uintptr_t)m, buf);
        *result_out = rxsup_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "WAITPKT") == 0) {
        struct MsgPort *mp = rxsup_find_port(a1);
        if (!mp) { *result_out = rxsup_mkarg("0"); return 0; }
        for (int iter = 0; iter < 100; iter++) {
            if (mp->mp_MsgList.lh_Head != (struct Node *)&mp->mp_MsgList.lh_Tail) {
                *result_out = rxsup_mkarg("1");
                return 0;
            }
            if (g_dos) am_dos_Delay(g_dos, 1);
        }
        *result_out = rxsup_mkarg("0");
        return 0;
    }
    if (am_stricmp(fn, "GETARG") == 0) {
        ULONG p = rxsup_parse_hex(a1);
        int idx = (argc >= 2 && a2[0]) ? (int)am_atoi(a2) : 0;
        if (!p || idx < 0 || idx >= 16) { *result_out = rxsup_mkarg(""); return 0; }
        rexx_msg_t *pkt = (rexx_msg_t *)(uintptr_t)p;
        *result_out = rxsup_mkarg(pkt->rm_Args[idx] ? pkt->rm_Args[idx] : "");
        return 0;
    }
    if (am_stricmp(fn, "REPLY") == 0) {
        ULONG p = rxsup_parse_hex(a1);
        if (p) {
            rexx_msg_t *pkt = (rexx_msg_t *)(uintptr_t)p;
            pkt->rm_Result1 = (argc >= 2 && a2[0]) ? am_atoi(a2) : 0;
            if (argc >= 3 && a3[0]) {
                pkt->rm_Result2 = (LONG)(uintptr_t)rxsup_mkarg(a3);
            }
            rxsup_reply_msg(&pkt->rm_Node);
        }
        *result_out = rxsup_mkarg("1");
        return 0;
    }
    if (am_stricmp(fn, "SHOWDIR") == 0) {
        if (!g_dos) { *result_out = rxsup_mkarg(""); return 0; }
        char kind = (argc >= 2 && a2[0]) ? rxsup_up(a2[0]) : 'A';
        char pad = (argc >= 3 && a3[0]) ? a3[0] : ' ';
        BPTR lock = am_dos_Lock(g_dos, a1[0] ? a1 : "", ACCESS_READ_MODE);
        if (!lock) { *result_out = rxsup_mkarg(""); return 0; }
        UBYTE *fib = (UBYTE *)am_AllocMem(260U, MEMF_PUBLIC | MEMF_CLEAR);
        if (fib) {
            if (am_dos_Examine(g_dos, lock, fib)) {
                while (rxsup_exnext(lock, fib)) {
                    LONG det = (LONG)am_rd32be(fib + 4);
                    const char *nm = (const char *)(fib + 8);
                    if (!nm[0] || am_strcmp(nm, ".") == 0 || am_strcmp(nm, "..") == 0) continue;
                    if (kind == 'F' && det > 0) continue;
                    if (kind == 'D' && det < 0) continue;
                    rxsup_append_item(buf, sizeof(buf), nm, pad);
                }
            }
            am_FreeMem(fib, 260U);
        }
        am_dos_UnLock(g_dos, lock);
        *result_out = rxsup_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "SHOWLIST") == 0) {
        char opt = a1[0] ? rxsup_up(a1[0]) : 'P';
        int check_name = (argc >= 2 && a2[0]);
        char pad = (argc >= 3 && a3[0]) ? a3[0] : ' ';
        int found = 0;

        if (opt == 'A' || opt == 'V' || opt == 'H') {
            if (g_dos) {
                ULONG df = (opt == 'A') ? LDF_ASSIGNS : (opt == 'V') ? LDF_VOLUMES : LDF_DEVICES;
                LONG want_type = (opt == 'A') ? 1 : (opt == 'V') ? 2 : 0;
                ULONG flags = LDF_READ | df;
                UBYTE *e = (UBYTE *)rxsup_lock_doslist(flags);
                while (e) {
                    LONG et = (LONG)am_rd32be(e + 4);
                    if (et == want_type) {
                        ULONG dol_name = am_rd32be(e + 40);
                        if (dol_name) {
                            const UBYTE *bs = (const UBYTE *)(uintptr_t)(dol_name << 2);
                            UBYTE blen = bs[0];
                            if (blen > 0 && blen < 120U) {
                                char nm[128];
                                memcpy(nm, bs + 1, blen);
                                nm[blen] = '\0';
                                if (check_name) {
                                    if (am_stricmp(nm, a2) == 0) { found = 1; break; }
                                } else {
                                    rxsup_append_item(buf, sizeof(buf), nm, pad);
                                }
                            }
                        }
                    }
                    e = (UBYTE *)rxsup_next_dosentry(e, flags);
                }
                rxsup_unlock_doslist(flags);
            }
        } else {
            ULONG list_off = 392U; /* PortList */
            if      (opt == 'M') list_off = 322U; /* MemList */
            else if (opt == 'R') list_off = 336U; /* ResourceList */
            else if (opt == 'D') list_off = 350U; /* DeviceList */
            else if (opt == 'I') list_off = 364U; /* IntrList */
            else if (opt == 'L') list_off = 378U; /* LibList */
            else if (opt == 'P') list_off = 392U; /* PortList */
            else if (opt == 'T') list_off = 406U; /* TaskReady */
            else if (opt == 'W') list_off = 420U; /* TaskWait */
            else if (opt == 'S') list_off = 532U; /* SemaphoreList */
            struct List *lst = (struct List *)((UBYTE *)g_sysbase + list_off);
            for (struct Node *n = lst->lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
                const char *nm = n->ln_Name;
                if (!nm || !nm[0]) continue;
                if (check_name) {
                    if (am_stricmp(nm, a2) == 0) { found = 1; break; }
                } else {
                    rxsup_append_item(buf, sizeof(buf), nm, pad);
                }
            }
        }
        *result_out = rxsup_mkarg(check_name ? (found ? "1" : "0") : buf);
        return 0;
    }
    if (am_stricmp(fn, "STATEF") == 0) {
        if (!g_dos || !a1[0]) { *result_out = rxsup_mkarg(""); return 0; }
        BPTR lock = am_dos_Lock(g_dos, a1, ACCESS_READ_MODE);
        if (!lock) { *result_out = rxsup_mkarg(""); return 0; }
        UBYTE *fib = (UBYTE *)am_AllocMem(260U, MEMF_PUBLIC | MEMF_CLEAR);
        if (fib) {
            if (am_dos_Examine(g_dos, lock, fib)) {
                LONG det   = (LONG)am_rd32be(fib + 4);
                ULONG prot = am_rd32be(fib + 116);
                ULONG size = am_rd32be(fib + 124);
                ULONG blks = am_rd32be(fib + 128);
                ULONG days = am_rd32be(fib + 132);
                ULONG mins = am_rd32be(fib + 136);
                ULONG tks  = am_rd32be(fib + 140);
                const char *cmt = (const char *)(fib + 144);
                if (blks == 0U && det < 0) blks = (size + 511U) / 512U;
                char pstr[9];
                pstr[0] = (prot & 0x80U) ? 'H' : '-';
                pstr[1] = (prot & 0x40U) ? 'S' : '-';
                pstr[2] = (prot & 0x20U) ? 'P' : '-';
                pstr[3] = (prot & 0x10U) ? 'A' : '-';
                pstr[4] = (prot & 0x08U) ? '-' : 'R';
                pstr[5] = (prot & 0x04U) ? '-' : 'W';
                pstr[6] = (prot & 0x02U) ? '-' : 'E';
                pstr[7] = (prot & 0x01U) ? '-' : 'D';
                pstr[8] = '\0';
                am_strcpy(buf, det > 0 ? "DIR " : "FILE ");
                rxsup_append_u32(buf, sizeof(buf), size);
                am_strcat(buf, " ");
                rxsup_append_u32(buf, sizeof(buf), blks);
                am_strcat(buf, " ");
                am_strcat(buf, pstr);
                am_strcat(buf, " ");
                rxsup_append_u32(buf, sizeof(buf), days);
                am_strcat(buf, " ");
                rxsup_append_u32(buf, sizeof(buf), mins);
                am_strcat(buf, " ");
                rxsup_append_u32(buf, sizeof(buf), tks);
                if (cmt[0]) {
                    am_strcat(buf, " ");
                    ULONG cur = am_strlen(buf);
                    am_strncpy(buf + cur, cmt, sizeof(buf) - cur);
                }
            }
            am_FreeMem(fib, 260U);
        }
        am_dos_UnLock(g_dos, lock);
        *result_out = rxsup_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "MAKEDIR") == 0) {
        BPTR lk = (g_dos && a1[0]) ? am_dos_CreateDir(g_dos, a1) : 0;
        if (lk) am_dos_UnLock(g_dos, lk);
        *result_out = rxsup_mkarg(lk ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "DELETE") == 0) {
        LONG ok = (g_dos && a1[0]) ? am_dos_DeleteFile(g_dos, a1) : 0;
        *result_out = rxsup_mkarg(ok ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "RENAME") == 0) {
        LONG ok = (g_dos && a1[0] && a2[0]) ? am_dos_Rename(g_dos, a1, a2) : 0;
        *result_out = rxsup_mkarg(ok ? "1" : "0");
        return 0;
    }
    if (am_stricmp(fn, "DELAY") == 0) {
        LONG ticks = (argc >= 1 && a1[0]) ? am_atoi(a1) : 1;
        if (g_dos && ticks > 0) am_dos_Delay(g_dos, ticks);
        *result_out = rxsup_mkarg("1");
        return 0;
    }
    if (am_stricmp(fn, "BADDR") == 0) {
        ULONG bp = 0U;
        if (a1[0]) {
            int is_hex = 0;
            for (const char *p = a1; *p; p++) {
                if ((*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) { is_hex = 1; break; }
            }
            bp = is_hex ? rxsup_parse_hex(a1) : (ULONG)am_atoi(a1);
        }
        rxsup_fmt_hex8(bp << 2, buf);
        *result_out = rxsup_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "NEXT") == 0) {
        ULONG addr = rxsup_parse_hex(a1);
        LONG off = (argc >= 2 && a2[0]) ? am_atoi(a2) : 0;
        ULONG target = addr + (ULONG)off;
        ULONG val = (addr >= 0x1000U && target >= 0x1000U) ? am_rd32be((const UBYTE *)(uintptr_t)target) : 0U;
        rxsup_fmt_hex8(val, buf);
        *result_out = rxsup_mkarg(buf);
        return 0;
    }
    if (am_stricmp(fn, "NULL") == 0) {
        *result_out = rxsup_mkarg("00000000");
        return 0;
    }
    if (am_stricmp(fn, "FORBID") == 0) {
        rxsup_forbid();
        *result_out = rxsup_mkarg("0");
        return 0;
    }
    if (am_stricmp(fn, "PERMIT") == 0) {
        rxsup_permit();
        *result_out = rxsup_mkarg("0");
        return 0;
    }
    return 1;
}

AMINET_LIB_BASE_STUBS(rxsup, rxsup_init)
extern void _rxsup_query(void);
__asm__(
    ".section .text, \"ax\", @progbits\n"
    ".global _rxsup_query\n"
    "_rxsup_query:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  %a1, %a3\n"
    "    clr.l   -(%sp)\n"
    "    move.l  %sp, -(%sp)\n"
    "    move.l  %a0, -(%sp)\n"
    "    jsr     c_RXSUP_Query\n"
    "    addq.l  #8, %sp\n"
    "    move.l  (%sp)+, %a0\n"
    "    tst.l   %a3\n"
    "    beq.s   1f\n"
    "    move.l  %a0, (%a3)\n"
    "1:\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
);

static const ULONG g_rxsup_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_rxsup_open_entry, (ULONG)_rxsup_close_entry, (ULONG)_rxsup_expunge_entry, (ULONG)_rxsup_extfunc_entry,
    (ULONG)_rxsup_query, /* -30 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(rxsup, "rexxsupport.library", "rexxsupport 34.9 (Clean-Room)", 34)
