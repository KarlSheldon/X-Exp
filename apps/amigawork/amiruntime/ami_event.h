#ifndef AMI_EVENT_H
#define AMI_EVENT_H

#ifdef __cplusplus
extern "C" {
#endif

#define AE_MAX_TIMERS 4096UL

typedef unsigned long ae_id;
typedef void (*ae_callback)(void *context);

typedef struct ae_timer {
    ae_id id;
    unsigned long due;
    ae_callback fn;
    void *ctx;
    int active;
} ae_timer;

typedef struct ae_loop {
    ae_timer *items;
    unsigned long capacity;
    unsigned long now;
    ae_id next_id;
} ae_loop;

int ae_init(ae_loop *loop, unsigned long capacity);
ae_id ae_after(ae_loop *loop, unsigned long delay, ae_callback fn, void *ctx);
int ae_cancel(ae_loop *loop, ae_id id);
unsigned long ae_due(const ae_loop *loop, unsigned long now);
void ae_step(ae_loop *loop, unsigned long now);
void ae_free(ae_loop *loop);

#ifdef __cplusplus
}
#endif
#endif
