/* Clean-room shared runtime helper for on-disk AmigaOS Hunk .library ports.
 * Zero ROM footprint: compiled as standalone Hunk shared libraries via elf2hunk.
 */
#ifndef AMINET_LIB_COMMON_H
#define AMINET_LIB_COMMON_H

#include <stdint.h>

typedef uint8_t  UBYTE;
typedef int8_t   BYTE;
typedef uint16_t UWORD;
typedef int16_t  WORD;
typedef uint32_t ULONG;
typedef int32_t  LONG;
typedef uint32_t BPTR;
typedef void    *APTR;
typedef char    *STRPTR;
typedef const char *CONST_STRPTR;
typedef int32_t  BOOL;

#ifndef NULL
#define NULL ((void *)0)
#endif
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#define RTC_MATCHWORD 0x4AFCU
#define RTF_AUTOINIT  0x80U
#define NT_LIBRARY    9U
#define MEMF_PUBLIC   0x0001U
#define MEMF_CLEAR    0x10000U
#define TAG_DONE      0U
#define TAG_IGNORE    1U
#define TAG_MORE      2U
#define TAG_SKIP      3U
#define TAG_USER      0x80000000U

struct Node {
    struct Node *ln_Succ;
    struct Node *ln_Pred;
    UBYTE ln_Type;
    BYTE  ln_Pri;
    char *ln_Name;
};

struct MinNode {
    struct MinNode *mln_Succ;
    struct MinNode *mln_Pred;
};

struct List {
    struct Node *lh_Head;
    struct Node *lh_Tail;
    struct Node *lh_TailPred;
    UBYTE lh_Type;
    UBYTE l_pad;
};

struct Library {
    struct Node lib_Node;
    UBYTE lib_Flags;
    UBYTE lib_pad;
    UWORD lib_NegSize;
    UWORD lib_PosSize;
    UWORD lib_Version;
    UWORD lib_Revision;
    char *lib_IdString;
    ULONG lib_Sum;
    UWORD lib_OpenCnt;
};

struct Resident {
    UWORD rt_MatchWord;
    struct Resident *rt_MatchTag;
    APTR  rt_EndSkip;
    UBYTE rt_Flags;
    UBYTE rt_Version;
    UBYTE rt_Type;
    BYTE  rt_Pri;
    char *rt_Name;
    char *rt_IdString;
    APTR  rt_Init;
};

struct TagItem {
    ULONG ti_Tag;
    ULONG ti_Data;
};

struct MsgPort {
    struct Node mp_Node;
    UBYTE mp_Flags;
    UBYTE mp_SigBit;
    APTR  mp_SigTask;
    struct List mp_MsgList;
};

struct Message {
    struct Node mn_Node;
    struct MsgPort *mn_ReplyPort;
    UWORD mn_Length;
};

typedef struct {
    ULONG d[8];
    ULONG a[6]; /* a0..a5 */
} am_regs_t;

extern ULONG __amiga_lvo_call(APTR base, LONG lvo, const am_regs_t *regs);

/* Standalone freestanding libc helpers */
void *memset(void *dst, int c, unsigned long n) {
    unsigned char *p = (unsigned char *)dst;
    while (n--) *p++ = (unsigned char)c;
    return dst;
}
void *memcpy(void *dst, const void *src, unsigned long n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n--) *d++ = *s++;
    return dst;
}
static inline void *am_memmove(void *dst, const void *src, unsigned long n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if (d == s || !n) return dst;
    if (d < s) { while (n--) *d++ = *s++; }
    else { d += n; s += n; while (n--) *--d = *--s; }
    return dst;
}
static inline int am_memcmp(const void *a, const void *b, unsigned long n) {
    const unsigned char *pa = (const unsigned char *)a;
    const unsigned char *pb = (const unsigned char *)b;
    for (unsigned long i = 0; i < n; i++) {
        if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    }
    return 0;
}
static inline unsigned long am_strlen(const char *s) {
    unsigned long n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}
static inline int am_strcmp(const char *a, const char *b) {
    if (!a) return b ? -1 : 0;
    if (!b) return 1;
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static inline char am_tolower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}
static inline int am_stricmp(const char *a, const char *b) {
    if (!a) return b ? -1 : 0;
    if (!b) return 1;
    while (*a && am_tolower(*a) == am_tolower(*b)) { a++; b++; }
    return (unsigned char)am_tolower(*a) - (unsigned char)am_tolower(*b);
}
static inline void am_strncpy(char *dst, const char *src, unsigned long n) {
    if (!dst || !n) return;
    unsigned long i = 0;
    if (src) {
        for (; i + 1 < n && src[i]; i++) dst[i] = src[i];
    }
    dst[i] = '\0';
}
static inline void am_strcpy(char *dst, const char *src) {
    if (!dst) return;
    if (!src) { *dst = '\0'; return; }
    while ((*dst++ = *src++) != '\0') {}
}
static inline char *am_strcat(char *dst, const char *src) {
    char *d = dst;
    while (*d) d++;
    if (src) while ((*d++ = *src++) != '\0') {}
    return dst;
}
static inline void am_ultoa(ULONG v, char *buf, int base) {
    static const char dig[] = "0123456789ABCDEF";
    char tmp[16];
    int n = 0;
    if (v == 0) { buf[0] = '0'; buf[1] = '\0'; return; }
    while (v > 0 && n < 15) { tmp[n++] = dig[v % (ULONG)base]; v /= (ULONG)base; }
    for (int i = 0; i < n; i++) buf[i] = tmp[n - 1 - i];
    buf[n] = '\0';
}
static inline LONG am_atoi(const char *s) {
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') s++;
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') s++;
    LONG v = 0;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s++ - '0'); }
    return neg ? -v : v;
}

static inline ULONG am_tag_get(const struct TagItem *tags, ULONG tag, ULONG def) {
    const struct TagItem *t = tags;
    int guard = 0;
    while (t && guard++ < 256) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += (LONG)t->ti_Data + 1; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; continue; }
        if (t->ti_Tag == tag) return t->ti_Data;
        t++;
    }
    return def;
}

static inline ULONG am_rd32be(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3];
}
static inline void am_wr32be(UBYTE *p, ULONG v) {
    p[0] = (UBYTE)(v >> 24); p[1] = (UBYTE)(v >> 16);
    p[2] = (UBYTE)(v >> 8);  p[3] = (UBYTE)v;
}
static inline UWORD am_rd16be(const UBYTE *p) {
    return (UWORD)(((UWORD)p[0] << 8) | (UWORD)p[1]);
}
static inline void am_wr16be(UBYTE *p, UWORD v) {
    p[0] = (UBYTE)(v >> 8); p[1] = (UBYTE)v;
}

/* Exec / DOS inline LVO helpers (requires global `struct Library *g_sysbase;`) */
static struct Library *g_sysbase = NULL;

static inline APTR am_AllocMem(ULONG sz, ULONG flags) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = sz; r.d[1] = flags;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_sysbase, -198, &r);
}
static inline void am_FreeMem(APTR p, ULONG sz) {
    if (!p || !sz) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)p; r.d[0] = sz;
    (void)__amiga_lvo_call(g_sysbase, -210, &r);
}
static inline struct Library *am_OpenLibrary(CONST_STRPTR name, ULONG ver) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)name; r.d[0] = ver;
    return (struct Library *)(uintptr_t)__amiga_lvo_call(g_sysbase, -552, &r);
}
static inline void am_CloseLibrary(struct Library *lib) {
    if (!lib) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)lib;
    (void)__amiga_lvo_call(g_sysbase, -414, &r);
}
static inline void am_NewList(struct List *l) {
    l->lh_Head = (struct Node *)&l->lh_Tail;
    l->lh_Tail = NULL;
    l->lh_TailPred = (struct Node *)&l->lh_Head;
}
static inline void am_PutMsg(struct MsgPort *port, struct Message *msg) {
    if (!port || !msg) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)port;
    r.a[1] = (ULONG)(uintptr_t)msg;
    (void)__amiga_lvo_call(g_sysbase, -366, &r);
}

/* DOS helpers (caller passes dosbase) */
static inline BPTR am_dos_Open(struct Library *dos, CONST_STRPTR name, LONG mode) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name; r.d[2] = (ULONG)mode;
    return (BPTR)__amiga_lvo_call(dos, -30, &r);
}
static inline LONG am_dos_Close(struct Library *dos, BPTR fh) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh;
    return (LONG)__amiga_lvo_call(dos, -36, &r);
}
static inline LONG am_dos_Read(struct Library *dos, BPTR fh, APTR buf, LONG len) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh; r.d[2] = (ULONG)(uintptr_t)buf; r.d[3] = (ULONG)len;
    return (LONG)__amiga_lvo_call(dos, -42, &r);
}
static inline LONG am_dos_Write(struct Library *dos, BPTR fh, const void *buf, LONG len) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh; r.d[2] = (ULONG)(uintptr_t)buf; r.d[3] = (ULONG)len;
    return (LONG)__amiga_lvo_call(dos, -48, &r);
}
static inline LONG am_dos_Seek(struct Library *dos, BPTR fh, LONG pos, LONG mode) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh; r.d[2] = (ULONG)pos; r.d[3] = (ULONG)mode;
    return (LONG)__amiga_lvo_call(dos, -66, &r);
}
static inline LONG am_dos_DeleteFile(struct Library *dos, CONST_STRPTR name) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name;
    return (LONG)__amiga_lvo_call(dos, -72, &r);
}
static inline LONG am_dos_Rename(struct Library *dos, CONST_STRPTR o, CONST_STRPTR n) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)o; r.d[2] = (ULONG)(uintptr_t)n;
    return (LONG)__amiga_lvo_call(dos, -78, &r);
}
static inline BPTR am_dos_CreateDir(struct Library *dos, CONST_STRPTR name) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name;
    return (BPTR)__amiga_lvo_call(dos, -120, &r);
}
static inline BPTR am_dos_Lock(struct Library *dos, CONST_STRPTR name, LONG mode) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name; r.d[2] = (ULONG)mode;
    return (BPTR)__amiga_lvo_call(dos, -84, &r);
}
static inline void am_dos_UnLock(struct Library *dos, BPTR lock) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lock;
    (void)__amiga_lvo_call(dos, -90, &r);
}
static inline LONG am_dos_Examine(struct Library *dos, BPTR lock, APTR fib) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lock; r.d[2] = (ULONG)(uintptr_t)fib;
    return (LONG)__amiga_lvo_call(dos, -102, &r);
}
static inline LONG am_dos_GetVar(struct Library *dos, CONST_STRPTR name, STRPTR buf, LONG sz, LONG fl) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name; r.d[2] = (ULONG)(uintptr_t)buf; r.d[3] = (ULONG)sz; r.d[4] = (ULONG)fl;
    return (LONG)__amiga_lvo_call(dos, -906, &r);
}
static inline LONG am_dos_SetVar(struct Library *dos, CONST_STRPTR name, CONST_STRPTR buf, LONG sz, LONG fl) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name; r.d[2] = (ULONG)(uintptr_t)buf; r.d[3] = (ULONG)sz; r.d[4] = (ULONG)fl;
    return (LONG)__amiga_lvo_call(dos, -900, &r);
}
static inline LONG am_dos_DeleteVar(struct Library *dos, CONST_STRPTR name, LONG fl) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name; r.d[2] = (ULONG)fl;
    return (LONG)__amiga_lvo_call(dos, -912, &r);
}
static inline LONG am_dos_Execute(struct Library *dos, CONST_STRPTR cmd, BPTR in, BPTR out) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)cmd; r.d[2] = in; r.d[3] = out;
    return (LONG)__amiga_lvo_call(dos, -222, &r);
}
static inline void am_dos_Delay(struct Library *dos, LONG ticks) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)ticks;
    (void)__amiga_lvo_call(dos, -198, &r);
}
static inline APTR am_dos_DateStamp(struct Library *dos, APTR ds) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)ds;
    return (APTR)(uintptr_t)__amiga_lvo_call(dos, -192, &r);
}

/* Standard entry & LVO call trampoline emitted once per .library */
#define AMINET_LIB_BASE_STUBS(prefix, init_c_fn) \
__asm__( \
    ".section .text._start, \"ax\", @progbits\n" \
    ".global _start\n" \
    "_start:\n" \
    "    moveq   #-1, %d0\n" \
    "    rts\n" \
    ".section .text, \"ax\", @progbits\n" \
    ".global __amiga_lvo_call\n" \
    "__amiga_lvo_call:\n" \
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n" \
    "    move.l  48(%sp), %a6\n" \
    "    move.l  %a6, %a0\n" \
    "    add.l   52(%sp), %a0\n" \
    "    move.l  56(%sp), %a1\n" \
    "    pea     .Lret_" #prefix "(%pc)\n" \
    "    move.l  %a0, -(%sp)\n" \
    "    movem.l (%a1), %d0-%d7/%a0-%a5\n" \
    "    rts\n" \
    ".Lret_" #prefix ":\n" \
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n" \
    "    rts\n" \
    ".global _" #prefix "_init_entry\n" \
    "_" #prefix "_init_entry:\n" \
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n" \
    "    move.l  %a6, -(%sp)\n" \
    "    move.l  %a0, -(%sp)\n" \
    "    move.l  %d0, -(%sp)\n" \
    "    jsr     " #init_c_fn "\n" \
    "    lea     12(%sp), %sp\n" \
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n" \
    "    rts\n" \
    ".global _" #prefix "_open_entry\n" \
    "_" #prefix "_open_entry:\n" \
    "    addq.w  #1, 32(%a6)\n" \
    "    move.l  %a6, %d0\n" \
    "    rts\n" \
    ".global _" #prefix "_close_entry\n" \
    "_" #prefix "_close_entry:\n" \
    "    subq.w  #1, 32(%a6)\n" \
    "    moveq   #0, %d0\n" \
    "    rts\n" \
    ".global _" #prefix "_expunge_entry\n" \
    "_" #prefix "_expunge_entry:\n" \
    "    moveq   #0, %d0\n" \
    "    rts\n" \
    ".global _" #prefix "_extfunc_entry\n" \
    "_" #prefix "_extfunc_entry:\n" \
    "    moveq   #0, %d0\n" \
    "    rts\n" \
); \
extern void _##prefix##_init_entry(void); \
extern void _##prefix##_open_entry(void); \
extern void _##prefix##_close_entry(void); \
extern void _##prefix##_expunge_entry(void); \
extern void _##prefix##_extfunc_entry(void);

#define AMINET_LIB_ROMTAG_EX(prefix, lib_name, lib_id, lib_ver, base_sz) \
static const char g_##prefix##_name[] __attribute__((section(".rodata"))) = lib_name; \
static const char g_##prefix##_id[]   __attribute__((section(".rodata"))) = lib_id; \
static const ULONG g_##prefix##_autoinit[4] __attribute__((used, section(".text.romtag"))) = { \
    (ULONG)(base_sz), \
    (ULONG)g_##prefix##_functable, \
    0UL, \
    (ULONG)_##prefix##_init_entry \
}; \
static const struct Resident g_##prefix##_romtag __attribute__((used, section(".text.romtag"))) = { \
    RTC_MATCHWORD, \
    (struct Resident *)&g_##prefix##_romtag, \
    (APTR)(&g_##prefix##_romtag + 1), \
    RTF_AUTOINIT, \
    (lib_ver), \
    NT_LIBRARY, \
    0, \
    (STRPTR)g_##prefix##_name, \
    (STRPTR)g_##prefix##_id, \
    (APTR)g_##prefix##_autoinit \
};

#define AMINET_LIB_ROMTAG(prefix, lib_name, lib_id, lib_ver) \
    AMINET_LIB_ROMTAG_EX(prefix, lib_name, lib_id, lib_ver, sizeof(struct Library))

/* Helpers for defining Amiga register-ABI LVO wrappers cleanly */
#define LVO_FN1(sname, cfn, r1) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
            "move.l " r1 ",-(%sp)\njsr " #cfn "\naddq.l #4,%sp\n" \
            "movem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");
#define LVO_FN2(sname, cfn, r1, r2) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
            "move.l " r2 ",-(%sp)\nmove.l " r1 ",-(%sp)\njsr " #cfn "\naddq.l #8,%sp\n" \
            "movem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");
#define LVO_FN3(sname, cfn, r1, r2, r3) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
            "move.l " r3 ",-(%sp)\nmove.l " r2 ",-(%sp)\nmove.l " r1 ",-(%sp)\njsr " #cfn "\nlea 12(%sp),%sp\n" \
            "movem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");
#define LVO_FN4(sname, cfn, r1, r2, r3, r4) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
            "move.l " r4 ",-(%sp)\nmove.l " r3 ",-(%sp)\nmove.l " r2 ",-(%sp)\nmove.l " r1 ",-(%sp)\njsr " #cfn "\nlea 16(%sp),%sp\n" \
            "movem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");
#define LVO_FN5(sname, cfn, r1, r2, r3, r4, r5) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
            "move.l " r5 ",-(%sp)\nmove.l " r4 ",-(%sp)\nmove.l " r3 ",-(%sp)\nmove.l " r2 ",-(%sp)\nmove.l " r1 ",-(%sp)\njsr " #cfn "\nlea 20(%sp),%sp\n" \
            "movem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");
#define LVO_FN6(sname, cfn, r1, r2, r3, r4, r5, r6) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
            "move.l " r6 ",-(%sp)\nmove.l " r5 ",-(%sp)\nmove.l " r4 ",-(%sp)\nmove.l " r3 ",-(%sp)\nmove.l " r2 ",-(%sp)\nmove.l " r1 ",-(%sp)\njsr " #cfn "\nlea 24(%sp),%sp\n" \
            "movem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");
#define LVO_FN7(sname, cfn, r1, r2, r3, r4, r5, r6, r7) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
            "move.l " r7 ",-(%sp)\nmove.l " r6 ",-(%sp)\nmove.l " r5 ",-(%sp)\nmove.l " r4 ",-(%sp)\nmove.l " r3 ",-(%sp)\nmove.l " r2 ",-(%sp)\nmove.l " r1 ",-(%sp)\njsr " #cfn "\nlea 28(%sp),%sp\n" \
            "movem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");
#define LVO_FN8(sname, cfn, r1, r2, r3, r4, r5, r6, r7, r8) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
            "move.l " r8 ",-(%sp)\nmove.l " r7 ",-(%sp)\nmove.l " r6 ",-(%sp)\nmove.l " r5 ",-(%sp)\nmove.l " r4 ",-(%sp)\nmove.l " r3 ",-(%sp)\nmove.l " r2 ",-(%sp)\nmove.l " r1 ",-(%sp)\njsr " #cfn "\nlea 32(%sp),%sp\n" \
            "movem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");
#define LVO_FN9(sname, cfn, r1, r2, r3, r4, r5, r6, r7, r8, r9) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
            "move.l " r9 ",-(%sp)\nmove.l " r8 ",-(%sp)\nmove.l " r7 ",-(%sp)\nmove.l " r6 ",-(%sp)\nmove.l " r5 ",-(%sp)\nmove.l " r4 ",-(%sp)\nmove.l " r3 ",-(%sp)\nmove.l " r2 ",-(%sp)\nmove.l " r1 ",-(%sp)\njsr " #cfn "\nlea 36(%sp),%sp\n" \
            "movem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");
#define LVO_FN0(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\njsr " #cfn "\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

#endif /* AMINET_LIB_COMMON_H */
