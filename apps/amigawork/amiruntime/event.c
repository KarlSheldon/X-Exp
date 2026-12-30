#include <stdlib.h>
#include <string.h>
#include "ami_event.h"

static int deadline_reached(unsigned long deadline, unsigned long now)
{
    return (long)(deadline - now) <= 0;
}

int ae_init(ae_loop *loop, unsigned long capacity)
{
    if (!loop || !capacity || capacity > AE_MAX_TIMERS) return 0;
    memset(loop, 0, sizeof(*loop));
    loop->items = (ae_timer *)calloc(capacity, sizeof(ae_timer));
    if (!loop->items) return 0;
    loop->capacity = capacity;
    loop->next_id = 1;
    return 1;
}

static int id_in_use(const ae_loop *loop, ae_id id)
{
    unsigned long i;
    for (i = 0; i < loop->capacity; ++i) {
        if (loop->items[i].active && loop->items[i].id == id) return 1;
    }
    return 0;
}

static ae_id next_id(ae_loop *loop)
{
    unsigned long attempts;
    for (attempts = 0; attempts <= loop->capacity; ++attempts) {
        ae_id id = loop->next_id++;
        if (!loop->next_id) loop->next_id = 1;
        if (id && !id_in_use(loop, id)) return id;
    }
    return 0;
}

ae_id ae_after(ae_loop *loop, unsigned long delay, ae_callback fn, void *ctx)
{
    unsigned long i;
    if (!loop || !loop->items || !fn || delay > 0x7fffffffUL) return 0;
    for (i = 0; i < loop->capacity; ++i) {
        if (!loop->items[i].active) {
            ae_id id = next_id(loop);
            if (!id) return 0;
            loop->items[i].id = id;
            loop->items[i].due = loop->now + delay;
            loop->items[i].fn = fn;
            loop->items[i].ctx = ctx;
            loop->items[i].active = 1;
            return id;
        }
    }
    return 0;
}

int ae_cancel(ae_loop *loop, ae_id id)
{
    unsigned long i;
    if (!loop || !loop->items || !id) return 0;
    for (i = 0; i < loop->capacity; ++i) {
        if (loop->items[i].active && loop->items[i].id == id) {
            memset(&loop->items[i], 0, sizeof(loop->items[i]));
            return 1;
        }
    }
    return 0;
}

unsigned long ae_due(const ae_loop *loop, unsigned long now)
{
    unsigned long i;
    unsigned long count = 0;
    if (!loop || !loop->items) return 0;
    for (i = 0; i < loop->capacity; ++i) {
        if (loop->items[i].active && deadline_reached(loop->items[i].due, now)) {
            ++count;
        }
    }
    return count;
}

void ae_step(ae_loop *loop, unsigned long now)
{
    if (!loop || !loop->items) return;
    loop->now = now;
    for (;;) {
        ae_timer selected;
        unsigned long i;
        long selected_index = -1;
        memset(&selected, 0, sizeof(selected));
        for (i = 0; i < loop->capacity; ++i) {
            ae_timer *candidate = &loop->items[i];
            if (!candidate->active || !deadline_reached(candidate->due, now)) continue;
            if (selected_index < 0 ||
                (long)(candidate->due - selected.due) < 0 ||
                (candidate->due == selected.due && candidate->id < selected.id)) {
                selected = *candidate;
                selected_index = (long)i;
            }
        }
        if (selected_index < 0) break;
        memset(&loop->items[selected_index], 0, sizeof(loop->items[selected_index]));
        loop->now = selected.due;
        selected.fn(selected.ctx);
    }
    loop->now = now;
}

void ae_free(ae_loop *loop)
{
    if (!loop) return;
    free(loop->items);
    memset(loop, 0, sizeof(*loop));
}
