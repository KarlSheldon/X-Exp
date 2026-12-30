#ifndef LIBRARIES_AMIGAGUIDE_H
#define LIBRARIES_AMIGAGUIDE_H
#include "exec/types.h"
#include "intuition/intuition.h"

#define AG_MAX_NODES 32
#define AG_MAX_LINKS 48

typedef struct ag_link {
    char label[48];
    char target[48];
    WORD x, y, w, h;
} ag_link_t;

typedef struct ag_node {
    char name[48];
    char title[64];
    int  start_off;
    int  end_off;
} ag_node_t;

typedef struct ag_doc {
    char database[64];
    char *raw;
    int   raw_len;
    ag_node_t nodes[AG_MAX_NODES];
    int   node_count;
    int   cur_node;
    int   history[16];
    int   hist_top;
    ag_link_t cur_links[AG_MAX_LINKS];
    int   cur_link_count;
    int   scroll_y;
} ag_doc_t;

ag_doc_t *ag_load_file(const char *path);
ag_doc_t *ag_load_memory(const char *name, const char *text, int len);
void ag_free(ag_doc_t *doc);
BOOL ag_goto_node(ag_doc_t *doc, const char *name);
BOOL ag_retrace(ag_doc_t *doc);
void ag_next(ag_doc_t *doc);
void ag_prev(ag_doc_t *doc);
void ag_render(ag_doc_t *doc, struct RastPort *rp, LONG x, LONG y, LONG w, LONG h);
BOOL ag_click(ag_doc_t *doc, LONG mx, LONG my);
void ag_open_window(const char *path);

#endif
