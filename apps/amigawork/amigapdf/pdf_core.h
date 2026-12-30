#ifndef AIX_PDF_CORE_H
#define AIX_PDF_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PDF_THEME_LIGHT 0
#define PDF_THEME_SEPIA 1
#define PDF_THEME_NIGHT 2

#define PDF_FIT_WIDTH   0
#define PDF_FIT_PAGE    1
#define PDF_FIT_ACTUAL  2

#define PDF_MAX_PAGES     256
#define PDF_MAX_OUTLINES  128
#define PDF_MAX_LINKS     64
#define PDF_MAX_HITS      256
#define PDF_MAX_CATALOG   32

typedef struct pdf_rect_cmd {
    float    x, y, w, h;
    uint32_t fill_argb;
    uint32_t stroke_argb;
    int      has_fill;
    int      has_stroke;
} pdf_rect_cmd_t;

typedef struct pdf_line_cmd {
    float    x0, y0, x1, y1;
    float    width;
    uint32_t argb;
} pdf_line_cmd_t;

typedef struct pdf_text_run {
    float    x, y;
    float    font_size;
    uint32_t argb;
    int      is_bold;
    int      is_mono;
    char    *text;
    int      len;
    int      is_italic;
    int      is_serif;
} pdf_text_run_t;

typedef struct pdf_link_annot {
    float x0, y0, x1, y1;
    int   target_page;
} pdf_link_annot_t;

typedef struct pdf_page_data {
    float             media_w;
    float             media_h;
    float             media_x0;
    float             media_y0;
    int               page_rot;
    int               resources_obj;
    int               loaded;
    int               num_rects;
    int               cap_rects;
    pdf_rect_cmd_t   *rects;
    int               num_lines;
    int               cap_lines;
    pdf_line_cmd_t   *lines;
    int               num_runs;
    int               cap_runs;
    pdf_text_run_t   *runs;
    int               num_links;
    pdf_link_annot_t  links[PDF_MAX_LINKS];
} pdf_page_data_t;

typedef struct pdf_outline_item {
    char title[128];
    int  page_idx;
    int  level;
} pdf_outline_item_t;

typedef struct pdf_obj_entry {
    int    obj_num;
    size_t body_off;
    size_t body_len;
} pdf_obj_entry_t;

typedef struct pdf_doc {
    char               path[256];
    char               version[16];
    char               title[160];
    char               author[96];
    char               subject[192];
    unsigned char     *raw;
    size_t             raw_len;
    int                num_objs;
    pdf_obj_entry_t   *objs;
    int                num_pages;
    int                page_obj_nums[PDF_MAX_PAGES];
    pdf_page_data_t   *pages;
    int                num_outlines;
    pdf_outline_item_t outlines[PDF_MAX_OUTLINES];
} pdf_doc_t;

typedef struct pdf_search_hit {
    int  doc_idx;
    int  page_idx;
    int  run_idx;
    int  col;
    int  len;
    char snippet[96];
    char doc_title[64];
    char doc_path[256];
} pdf_search_hit_t;

typedef struct pdf_render_opts {
    int         zoom_pct;     /* 25..400 */
    int         rotate_deg;   /* 0, 90, 180, 270 */
    int         theme;        /* PDF_THEME_* */
    int         scroll_x;
    int         scroll_y;
    const char *highlight;    /* optional case-insensitive search query */
    int         active_hit_page;
    int         active_hit_run;
    int         fit_mode;     /* PDF_FIT_* (default 0 = PDF_FIT_WIDTH) */
} pdf_render_opts_t;

typedef struct pdf_render_metrics {
    int   doc_pixel_w;
    int   doc_pixel_h;
    int   page_ox;
    int   page_oy;
    int   page_pw;
    int   page_ph;
    float scale;
    int   rotate_deg;
} pdf_render_metrics_t;

typedef struct pdf_catalog_entry {
    char filename[128];
    char path[256];
    char slug[48];
    char category[48];
    char title[128];
    int  pages;
    char summary[160];
} pdf_catalog_entry_t;

typedef struct pdf_catalog {
    int                 count;
    pdf_catalog_entry_t items[PDF_MAX_CATALOG];
} pdf_catalog_t;

pdf_doc_t *pdf_doc_open(const char *path);
void       pdf_doc_close(pdf_doc_t *doc);
int        pdf_doc_ensure_page(pdf_doc_t *doc, int page_idx);
int        pdf_doc_search(pdf_doc_t *doc, int doc_idx, const char *query,
                          pdf_search_hit_t *hits, int max_hits);
int        pdf_doc_export_text(pdf_doc_t *doc, int single_page, char *out_buf, size_t cap);

float pdf_measure_text_pt(const char *s, int len, float font_size,
                          int is_bold, int is_italic, int is_mono, int is_serif);

void pdf_render_page(uint32_t *fb, int fw, int fh, int vx, int vy, int vw, int vh,
                     pdf_doc_t *doc, int page_idx, const pdf_render_opts_t *opts,
                     pdf_render_metrics_t *out_m);
void pdf_render_thumb(uint32_t *fb, int fw, int fh, int tx, int ty, int tw, int th,
                      pdf_doc_t *doc, int page_idx, int theme);
int  pdf_hit_link(pdf_doc_t *doc, int page_idx, const pdf_render_metrics_t *m,
                  int mx, int my);

int  pdf_catalog_load(const char *dir_path, pdf_catalog_t *out_cat);
int  pdf_catalog_search(const pdf_catalog_t *cat, const char *query,
                        pdf_search_hit_t *hits, int max_hits);

#ifdef __cplusplus
}
#endif

#endif /* AIX_PDF_CORE_H */
