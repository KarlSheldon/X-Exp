/* Clean-room amiga.lib runtime for AmigaOS68k Hunk executables (GCC 13.3.0). */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

extern unsigned long __amiga_lvo_call(void *base, long neg_lvo, const unsigned long *regs14);
extern int main(int argc, char **argv);

void *SysBase = NULL;
void *DOSBase = NULL;

struct amiga_node {
    struct amiga_node *ln_Succ;
    struct amiga_node *ln_Pred;
    uint8_t ln_Type;
    int8_t  ln_Pri;
    char   *ln_Name;
};

struct amiga_list {
    struct amiga_node *lh_Head;
    struct amiga_node *lh_Tail;
    struct amiga_node *lh_TailPred;
    uint8_t lh_Type;
    uint8_t l_pad;
};

struct amiga_msgport {
    struct amiga_node mp_Node;
    uint8_t mp_Flags;
    uint8_t mp_SigBit;
    void   *mp_SigTask;
    struct amiga_list mp_MsgList;
};

struct amiga_message {
    struct amiga_node mn_Node;
    struct amiga_msgport *mn_ReplyPort;
    uint16_t mn_Length;
};

struct amiga_ioreq {
    struct amiga_message io_Message;
    void *io_Device;
    void *io_Unit;
    uint16_t io_Command;
    uint8_t io_Flags;
    int8_t io_Error;
};

static void *exec_open_lib(const char *name, unsigned long ver) {
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[0] = ver;
    r[9] = (unsigned long)(uintptr_t)name; /* A1 */
    return (void *)(uintptr_t)__amiga_lvo_call(SysBase, -552, r);
}

static void exec_close_lib(void *lib) {
    if (!lib) return;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[9] = (unsigned long)(uintptr_t)lib; /* A1 */
    (void)__amiga_lvo_call(SysBase, -414, r);
}

static void *exec_alloc_mem(unsigned long sz, unsigned long flags) {
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[0] = sz;
    r[1] = flags;
    return (void *)(uintptr_t)__amiga_lvo_call(SysBase, -198, r);
}

static void exec_free_mem(void *p, unsigned long sz) {
    if (!p || !sz) return;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[9] = (unsigned long)(uintptr_t)p;
    r[0] = sz;
    (void)__amiga_lvo_call(SysBase, -210, r);
}

int __amiga_crt_start(const char *arg_ptr, unsigned long arg_len) {
    /* Detect Workbench startup: Process->pr_CLI (offset 172) == 0 */
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    unsigned char *proc = (unsigned char *)(uintptr_t)__amiga_lvo_call(SysBase, -294, r); /* FindTask(NULL) */
    unsigned long pr_cli = proc ? *(unsigned long *)(proc + 172) : 1UL;
    if (proc && pr_cli == 0UL) {
        void *mp = (void *)(proc + 92); /* pr_MsgPort */
        for (int i = 0; i < 14; i++) r[i] = 0;
        r[8] = (unsigned long)(uintptr_t)mp;
        (void)__amiga_lvo_call(SysBase, -384, r); /* WaitPort */
        for (int i = 0; i < 14; i++) r[i] = 0;
        r[8] = (unsigned long)(uintptr_t)mp;
        void *wbmsg = (void *)(uintptr_t)__amiga_lvo_call(SysBase, -372, r); /* GetMsg */
        DOSBase = exec_open_lib("dos.library", 36);
        int rc = main(0, (char **)wbmsg);
        if (DOSBase) {
            exec_close_lib(DOSBase);
            DOSBase = NULL;
        }
        if (wbmsg) {
            for (int i = 0; i < 14; i++) r[i] = 0;
            (void)__amiga_lvo_call(SysBase, -132, r); /* Forbid */
            for (int i = 0; i < 14; i++) r[i] = 0;
            r[9] = (unsigned long)(uintptr_t)wbmsg;
            (void)__amiga_lvo_call(SysBase, -378, r); /* ReplyMsg */
        }
        return rc;
    }

    char cmd_copy[512];
    char *argv[33];
    int argc = 0;
    argv[argc++] = (char *)"amiga_prog";
    if (arg_ptr && arg_len > 0) {
        unsigned long n = arg_len < sizeof(cmd_copy) - 1U ? arg_len : sizeof(cmd_copy) - 1U;
        for (unsigned long i = 0; i < n; i++) {
            char c = arg_ptr[i];
            if (c == '\n' || c == '\r' || c == '\0') { n = i; break; }
            cmd_copy[i] = c;
        }
        cmd_copy[n] = '\0';
        char *s = cmd_copy;
        while (*s && argc < 32) {
            while (*s == ' ' || *s == '\t') s++;
            if (!*s) break;
            if (*s == '"') {
                s++;
                argv[argc++] = s;
                while (*s && *s != '"') s++;
                if (*s) *s++ = '\0';
            } else {
                argv[argc++] = s;
                while (*s && *s != ' ' && *s != '\t') s++;
                if (*s) *s++ = '\0';
            }
        }
    }
    argv[argc] = NULL;

    DOSBase = exec_open_lib("dos.library", 36);
    int rc = main(argc, argv);
    if (DOSBase) {
        exec_close_lib(DOSBase);
        DOSBase = NULL;
    }
    return rc;
}

void NewList(struct amiga_list *list) {
    if (!list) return;
    list->lh_Head = (struct amiga_node *)&list->lh_Tail;
    list->lh_Tail = NULL;
    list->lh_TailPred = (struct amiga_node *)&list->lh_Head;
}

void *CreateExtIO(struct amiga_msgport *port, long size) {
    if (!port || size < (long)sizeof(struct amiga_ioreq)) return NULL;
    struct amiga_ioreq *io = (struct amiga_ioreq *)exec_alloc_mem((unsigned long)size, 0x00010001UL);
    if (!io) return NULL;
    io->io_Message.mn_Node.ln_Type = 5; /* NT_MESSAGE */
    io->io_Message.mn_Length = (uint16_t)size;
    io->io_Message.mn_ReplyPort = port;
    return io;
}

void DeleteExtIO(void *io) {
    if (!io) return;
    struct amiga_ioreq *r = (struct amiga_ioreq *)io;
    unsigned long sz = r->io_Message.mn_Length ? r->io_Message.mn_Length : sizeof(struct amiga_ioreq);
    exec_free_mem(io, sz);
}

void *CreateStdIO(struct amiga_msgport *port) { return CreateExtIO(port, 48); }
void DeleteStdIO(void *io) { DeleteExtIO(io); }

void *CreatePort(const char *name, long pri) {
    struct amiga_msgport *mp = (struct amiga_msgport *)exec_alloc_mem(sizeof(struct amiga_msgport), 0x00010001UL);
    if (!mp) return NULL;
    mp->mp_Node.ln_Type = 4; /* NT_MSGPORT */
    mp->mp_Node.ln_Pri = (int8_t)pri;
    mp->mp_Node.ln_Name = (char *)name;
    NewList(&mp->mp_MsgList);
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[0] = (unsigned long)-1;
    long sig = (long)__amiga_lvo_call(SysBase, -330, r); /* AllocSignal */
    mp->mp_SigBit = (uint8_t)(sig >= 0 ? sig : 0);
    mp->mp_Flags = 0; /* PA_SIGNAL */
    return mp;
}

void DeletePort(struct amiga_msgport *mp) {
    if (!mp) return;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[0] = mp->mp_SigBit;
    (void)__amiga_lvo_call(SysBase, -336, r); /* FreeSignal */
    exec_free_mem(mp, sizeof(struct amiga_msgport));
}

void BeginIO(void *ioreq) {
    if (!ioreq) return;
    struct amiga_ioreq *io = (struct amiga_ioreq *)ioreq;
    if (!io->io_Device) return;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[9] = (unsigned long)(uintptr_t)ioreq; /* A1 */
    (void)__amiga_lvo_call(io->io_Device, -30, r); /* DEV_BEGINIO */
}

#ifdef __m68k__
extern unsigned long __amiga_call_hook(void *hook, void *obj, void *msg);
#endif

unsigned long CallHookPkt(void *hook, void *obj, void *msg) {
    if (!hook) return 0;
    unsigned long *hp = (unsigned long *)hook;
    if (!hp[2]) return 0; /* h_Entry */
#ifdef __m68k__
    return __amiga_call_hook(hook, obj, msg);
#else
    typedef unsigned long (*hfn_t)(void *, void *, void *);
    return ((hfn_t)(uintptr_t)hp[2])(hook, obj, msg);
#endif
}

unsigned long CallHook(void *hook, void *obj, ...) {
    unsigned long msg[16];
    va_list ap;
    va_start(ap, obj);
    for (int i = 0; i < 16; i++) msg[i] = va_arg(ap, unsigned long);
    va_end(ap);
    return CallHookPkt(hook, obj, msg);
}

unsigned long CoerceMethodA(void *cl, void *obj, void *msg) {
    if (!cl || !msg) return 0;
    return CallHookPkt(cl, obj, msg);
}

unsigned long CoerceMethod(void *cl, void *obj, unsigned long method_id, ...) {
    unsigned long args[16];
    args[0] = method_id;
    va_list ap;
    va_start(ap, method_id);
    for (int i = 1; i < 16; i++) args[i] = va_arg(ap, unsigned long);
    va_end(ap);
    return CoerceMethodA(cl, obj, args);
}

unsigned long DoSuperMethodA(void *cl, void *obj, void *msg) {
    if (!cl || !msg) return 0;
    /* struct IClass: Hook(16) + Reserved(4) + cl_Super(4) => offset 24 (slot 6 on 32-bit m68k) */
    void *sup = ((void **)cl)[6];
    if (!sup) return 0;
    return CallHookPkt(sup, obj, msg);
}

unsigned long DoSuperMethod(void *cl, void *obj, unsigned long method_id, ...) {
    unsigned long args[16];
    args[0] = method_id;
    va_list ap;
    va_start(ap, method_id);
    for (int i = 1; i < 16; i++) args[i] = va_arg(ap, unsigned long);
    va_end(ap);
    return DoSuperMethodA(cl, obj, args);
}

unsigned long SetSuperAttrs(void *cl, void *obj, unsigned long tag1, ...) {
    unsigned long tv[130];
    unsigned long ti = 0;
    va_list ap;
    va_start(ap, tag1);
    unsigned long t = tag1;
    while (ti < 128UL) {
        tv[ti++] = t;
        if (t == 0UL) break;
        tv[ti++] = va_arg(ap, unsigned long);
        if (t == 2UL) break;
        t = va_arg(ap, unsigned long);
    }
    tv[128] = 0; tv[129] = 0;
    va_end(ap);
    struct { unsigned long mid; void *attrs; void *ginfo; } op = { 0x103UL /* OM_SET */, tv, NULL };
    return DoSuperMethodA(cl, obj, &op);
}

unsigned long DoSuperNew(void *cl, void *obj, unsigned long tag1, ...) {
    unsigned long tv[130];
    unsigned long ti = 0;
    va_list ap;
    va_start(ap, tag1);
    unsigned long t = tag1;
    while (ti < 128UL) {
        tv[ti++] = t;
        if (t == 0UL) break;
        tv[ti++] = va_arg(ap, unsigned long);
        if (t == 2UL) break;
        t = va_arg(ap, unsigned long);
    }
    tv[128] = 0; tv[129] = 0;
    va_end(ap);
    struct { unsigned long mid; void *attrs; void *ginfo; } op = { 0x101UL /* OM_NEW */, tv, NULL };
    return DoSuperMethodA(cl, obj, &op);
}

unsigned long DoMethodA(void *obj, void *msg) {
    if (!obj || !msg) return 0;
    void **cl = *((void ***)obj - 1);
    if (!cl) return 0;
    return CallHookPkt(cl, obj, msg);
}

unsigned long DoMethod(void *obj, unsigned long method_id, ...) {
    unsigned long args[16];
    args[0] = method_id;
    va_list ap;
    va_start(ap, method_id);
    for (int i = 1; i < 16; i++) args[i] = va_arg(ap, unsigned long);
    va_end(ap);
    return DoMethodA(obj, args);
}

static uint32_t g_rand_state = 0x12345678U;
unsigned long FastRand(unsigned long seed) {
    uint32_t s = seed ? (uint32_t)seed : g_rand_state;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    g_rand_state = s;
    return s;
}

unsigned short RangeRand(unsigned long max_val) {
    if (!max_val) return 0;
    return (unsigned short)(FastRand(0) % max_val);
}

size_t amiga_strlen(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

int amiga_strcmp(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

void *amiga_memcpy(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d;
    const uint8_t *ss = (const uint8_t *)s;
    while (n--) *dd++ = *ss++;
    return d;
}

void *amiga_memset(void *d, int c, size_t n) {
    uint8_t *dd = (uint8_t *)d;
    while (n--) *dd++ = (uint8_t)c;
    return d;
}

void *memcpy(void *d, const void *s, size_t n) { return amiga_memcpy(d, s, n); }
void *memset(void *d, int c, size_t n) { return amiga_memset(d, c, n); }
size_t strlen(const char *s) { return amiga_strlen(s); }
