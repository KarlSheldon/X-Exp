#ifndef WAYLAND_UTIL_H
#define WAYLAND_UTIL_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t  wl_fixed_t;
static inline double wl_fixed_to_double(wl_fixed_t f) { return (double)f / 256.0; }
static inline int    wl_fixed_to_int(wl_fixed_t f) { return f / 256; }
static inline wl_fixed_t wl_fixed_from_int(int i) { return i * 256; }
static inline wl_fixed_t wl_fixed_from_double(double d) { return (wl_fixed_t)(d * 256.0); }

struct wl_list {
    struct wl_list *prev;
    struct wl_list *next;
};

static inline void wl_list_init(struct wl_list *list) { list->prev = list; list->next = list; }
static inline void wl_list_insert(struct wl_list *list, struct wl_list *elm) {
    elm->prev = list;
    elm->next = list->next;
    list->next = elm;
    elm->next->prev = elm;
}
static inline void wl_list_remove(struct wl_list *elm) {
    elm->prev->next = elm->next;
    elm->next->prev = elm->prev;
    elm->next = NULL;
    elm->prev = NULL;
}
static inline int wl_list_empty(const struct wl_list *list) { return list->next == list; }

struct wl_object;

#ifdef __cplusplus
}
#endif

#endif /* WAYLAND_UTIL_H */
