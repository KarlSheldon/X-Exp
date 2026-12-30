#include "ukernel.h"

#define MAX_KTHREADS 16

typedef struct {
    char         name[24];
    int          active;
    int          priority;
    kthread_fn_t fn;
    void        *arg;
    uint64_t    *stack;
    uint64_t     rsp;
} kthread_t;

static kthread_t g_threads[MAX_KTHREADS];
static int g_cur_thread = 0;
static int g_sched_ready = 0;
static spinlock_t g_sched_lock = {0};

void sched_init(void) {
    kmemset(g_threads, 0, sizeof(g_threads));
    kstrncpy(g_threads[0].name, "bsp_main", 24);
    g_threads[0].active = 1;
    g_threads[0].priority = 10;
    g_cur_thread = 0;
    g_sched_ready = 1;
}

int kthread_create(const char *name, kthread_fn_t fn, void *arg, int priority) {
    uint64_t f = spin_lock_irqsave(&g_sched_lock);
    for (int i = 1; i < MAX_KTHREADS; i++) {
        if (!g_threads[i].active) {
            kstrncpy(g_threads[i].name, name ? name : "worker", 24);
            g_threads[i].fn = fn;
            g_threads[i].arg = arg;
            g_threads[i].priority = priority;
            g_threads[i].active = 1;
            spin_unlock_irqrestore(&g_sched_lock, f);
            return i;
        }
    }
    spin_unlock_irqrestore(&g_sched_lock, f);
    return -1;
}

void kthread_yield(void) {
    cpu_pause();
}

void sched_tick(void) {
    if (!g_sched_ready) return;
    /* Cooperative/ticked host work hook; primary preemptive multitasking runs inside
     * the 68060 Unified POSIX + Exec Kernel driven by this tick source. */
    (void)g_cur_thread;
}

/* Lock-free/spinlock IPC ring buffers */
uk_ring_t *ipc_ring_create(uint32_t elem_size, uint32_t capacity) {
    uk_ring_t *r = (uk_ring_t *)kzalloc(sizeof(uk_ring_t));
    if (!r) return NULL;
    r->buf = (uint8_t *)kzalloc((size_t)elem_size * (size_t)capacity);
    if (!r->buf) { kfree(r); return NULL; }
    r->elem_size = elem_size;
    r->capacity  = capacity;
    return r;
}

int ipc_ring_push(uk_ring_t *r, const void *elem) {
    if (!r || !elem) return -1;
    uint64_t f = spin_lock_irqsave(&r->lock);
    uint32_t next = (r->head + 1U) % r->capacity;
    if (next == r->tail) {
        spin_unlock_irqrestore(&r->lock, f);
        return -1; /* full */
    }
    kmemcpy(r->buf + (size_t)r->head * r->elem_size, elem, r->elem_size);
    r->head = next;
    spin_unlock_irqrestore(&r->lock, f);
    return 0;
}

int ipc_ring_pop(uk_ring_t *r, void *out) {
    if (!r || !out) return -1;
    uint64_t f = spin_lock_irqsave(&r->lock);
    if (r->head == r->tail) {
        spin_unlock_irqrestore(&r->lock, f);
        return -1; /* empty */
    }
    kmemcpy(out, r->buf + (size_t)r->tail * r->elem_size, r->elem_size);
    r->tail = (r->tail + 1U) % r->capacity;
    spin_unlock_irqrestore(&r->lock, f);
    return 0;
}
