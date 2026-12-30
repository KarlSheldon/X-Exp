#ifndef AMIGAWEB_COMMON_H
#define AMIGAWEB_COMMON_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define AW_MAX_TABS          8
#define AW_MAX_HISTORY      16
#define AW_MAX_URL         512
#define AW_MAX_TITLE       128
#define AW_MAX_CONSOLE      48
#define AW_MAX_NETLOG       48
#define AW_MAX_DOWNLOADS    16
#define AW_MAX_BOOKMARKS    16
#define AW_MAX_BOXES_HIGH 8192
#define AW_MAX_BOXES_DEF  4096
#define AW_MAX_BOXES_LOW  1024
#define AW_MAX_LINKS       512
#define AW_MAX_RULES_HIGH 4096
#define AW_MAX_RULES_DEF  2048
#define AW_MAX_RULES_LOW   512
#define AW_MAX_NODES_HIGH 8192
#define AW_MAX_NODES_DEF  4096
#define AW_MAX_NODES_LOW  1024
#define AW_MAX_FORM_FIELDS  32
#define AW_IMG_CACHE_SLOTS  48
#define AW_IMG_CACHE_HIGH  (16U * 1024U * 1024U)
#define AW_IMG_CACHE_DEF   (6U * 1024U * 1024U)
#define AW_IMG_CACHE_LOW   (1U * 1024U * 1024U)
#define AW_IMG_MAX_W       860
#define AW_IMG_MAX_H       600

#define AW_HTTP_CACHE_SLOTS     32
#define AW_HTTP_CACHE_HIGH     (8U * 1024U * 1024U)
#define AW_HTTP_CACHE_DEF      (3U * 1024U * 1024U)
#define AW_HTTP_CACHE_LOW      (512U * 1024U)
#define AW_HTTP_CACHE_MAX_ITEM (1024U * 1024U)
#define AW_HTTP_CACHE_ITEM_DEF (512U * 1024U)
#define AW_HTTP_CACHE_ITEM_LOW (128U * 1024U)
#define AW_HTTP_CACHE_TTL_SEC   300U

#define AW_JS_ENGINE_QJS    0
#define AW_JS_ENGINE_MUJS   1
#define AW_JS_ENGINE_OFF    2

#define AW_DEFAULT_W       900
#define AW_DEFAULT_H       620
#define AW_TABBAR_H         28
#define AW_NAVBAR_H         36
#define AW_FINDBAR_H        30
#define AW_CHROME_TOP       (AW_TABBAR_H + AW_NAVBAR_H) /* 64 */
#define AW_STATUS_H         22
#define AW_SHELF_H          34
#define AW_DEVTOOLS_H      170
#define AW_BOX_CHUNK        64

#define AW_SEARCH_GOOGLE     0
#define AW_SEARCH_DUCKDUCKGO 1
#define AW_SEARCH_AMINET     2
#define AW_SEARCH_WIKIPEDIA  3
#define AW_SEARCH_COUNT      4

#define AW_MENU_COUNT        6

/* toolbar.library v47.1 docked top icon toolbar tile IDs */
#define AW_TB_BACK           1
#define AW_TB_FWD            2
#define AW_TB_RELOAD         3
#define AW_TB_HOME           4
#define AW_TB_NEWTAB         5
#define AW_TB_FIND           6
#define AW_TB_ZOOMOUT        7
#define AW_TB_ZOOMIN         8
#define AW_TB_FAVS           9
#define AW_TB_SAVE          10
#define AW_TB_PRINT         11
#define AW_TB_DL            12
#define AW_TB_DEVTOOLS      13
#define AW_TB_ABOUT         14

/* Full-width Omnibox inside y = AW_TABBAR_H .. AW_CHROME_TOP */
#define AW_OMNI_X            8
#define AW_OMNI_Y           (AW_TABBAR_H + 4)
#define AW_OMNI_H           28
#define AW_OMNI_W(win_w)    (((win_w) - 16) < 200 ? 200 : ((win_w) - 16))
#define AW_OMNI_PROTO_W     48
#define AW_OMNI_ENG_OFF     56
#define AW_OMNI_ENG_W       34
#define AW_OMNI_GO_W        34
#define AW_OMNI_STAR_W      24

#define AW_FAV_PANEL_W      330
#define AW_FAV_PANEL_MAX_H  360
#define AW_FAV_ROW_H        26
#define AW_DL_PANEL_W       390
#define AW_DL_PANEL_MAX_H   360
#define AW_DL_ROW_H         28

#define AW_STR(p) ((p) ? (p) : "")

/* Slab arena for compact O(slabs) document/layout string ownership */
typedef struct aw_arena_slab {
    struct aw_arena_slab *next;
    size_t used;
    size_t cap;
    uint8_t data[];
} aw_arena_slab_t;

typedef struct aw_arena {
    aw_arena_slab_t *head;
    size_t total_bytes;
} aw_arena_t;

void *aw_arena_alloc(aw_arena_t *a, size_t n);
char *aw_arena_strdup_n(aw_arena_t *a, const char *s, size_t len);
char *aw_arena_strdup(aw_arena_t *a, const char *s);
void  aw_arena_free(aw_arena_t *a);

static inline uint32_t aw_argb(uint8_t a, uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

typedef struct aw_net_resp {
    long     status;
    char     http_ver[16];
    char     content_type[96];
    char     content_enc[32];
    char     final_url[AW_MAX_URL];
    char     err[256];
    uint8_t *body;
    size_t   body_len;
    uint32_t elapsed_ms;
    bool     is_tls;
} aw_net_resp_t;

typedef struct aw_console_entry {
    char level; /* 'I'=log, 'W'=warn, 'E'=error, 'L'=lua, 'M'=wasm */
    char text[224];
} aw_console_entry_t;

typedef struct aw_netlog_entry {
    char method[8];
    char url[160];
    long status;
    char proto[12];
    char enc[16];
    size_t bytes;
    uint32_t ms;
} aw_netlog_entry_t;

typedef struct aw_download_entry {
    char filename[96];
    char full_path[256];
    size_t bytes;
    bool ok;
    char status[48];
} aw_download_entry_t;

/* Expanded CSS2.1/3 style bitmask (64-bit) */
#define AW_CSS_SET_BG            (1ULL << 0)
#define AW_CSS_SET_FG            (1ULL << 1)
#define AW_CSS_SET_BORDER_COLOR  (1ULL << 2)
#define AW_CSS_SET_BORDER_T      (1ULL << 3)
#define AW_CSS_SET_BORDER_R      (1ULL << 4)
#define AW_CSS_SET_BORDER_B      (1ULL << 5)
#define AW_CSS_SET_BORDER_L      (1ULL << 6)
#define AW_CSS_SET_BORDER_RAD    (1ULL << 7)
#define AW_CSS_SET_FONT_PX       (1ULL << 8)
#define AW_CSS_SET_LINE_H        (1ULL << 9)
#define AW_CSS_SET_FONT_BOLD     (1ULL << 10)
#define AW_CSS_SET_FONT_ITALIC   (1ULL << 11)
#define AW_CSS_SET_FONT_MONO     (1ULL << 12)
#define AW_CSS_SET_FONT_SERIF    (1ULL << 13)
#define AW_CSS_SET_TEXT_DEC      (1ULL << 14)
#define AW_CSS_SET_ALIGN         (1ULL << 15)
#define AW_CSS_SET_PAD_T         (1ULL << 16)
#define AW_CSS_SET_PAD_R         (1ULL << 17)
#define AW_CSS_SET_PAD_B         (1ULL << 18)
#define AW_CSS_SET_PAD_L         (1ULL << 19)
#define AW_CSS_SET_MAR_T         (1ULL << 20)
#define AW_CSS_SET_MAR_R         (1ULL << 21)
#define AW_CSS_SET_MAR_B         (1ULL << 22)
#define AW_CSS_SET_MAR_L         (1ULL << 23)
#define AW_CSS_SET_MAR_AUTO      (1ULL << 24)
#define AW_CSS_SET_WIDTH         (1ULL << 25)
#define AW_CSS_SET_MAX_WIDTH     (1ULL << 26)
#define AW_CSS_SET_MIN_WIDTH     (1ULL << 27)
#define AW_CSS_SET_HEIGHT        (1ULL << 28)
#define AW_CSS_SET_DISPLAY       (1ULL << 29)
#define AW_CSS_SET_VISIBILITY    (1ULL << 30)
#define AW_CSS_SET_FLOAT         (1ULL << 31)
#define AW_CSS_SET_CLEAR         (1ULL << 32)
#define AW_CSS_SET_LIST_STYLE    (1ULL << 33)
#define AW_CSS_SET_OPACITY       (1ULL << 34)
#define AW_CSS_SET_FLEX_DIR      (1ULL << 35)
#define AW_CSS_SET_FLEX_WRAP     (1ULL << 36)
#define AW_CSS_SET_JUSTIFY       (1ULL << 37)
#define AW_CSS_SET_ALIGN_ITEMS   (1ULL << 38)
#define AW_CSS_SET_FLEX_GROW     (1ULL << 39)
#define AW_CSS_SET_GAP           (1ULL << 40)
#define AW_CSS_SET_GRID_COLS     (1ULL << 41)
#define AW_CSS_SET_WHITE_SPACE   (1ULL << 42)
#define AW_CSS_SET_TEXT_XFORM    (1ULL << 43)
#define AW_CSS_SET_GRADIENT      (1ULL << 44)
#define AW_CSS_SET_BOX_SHADOW    (1ULL << 45)
#define AW_CSS_SET_TEXT_SHADOW   (1ULL << 46)
#define AW_CSS_SET_BORDER_STYLE  (1ULL << 47)
#define AW_CSS_SET_POSITION      (1ULL << 48)
#define AW_CSS_SET_POS_TOP       (1ULL << 49)
#define AW_CSS_SET_POS_RIGHT     (1ULL << 50)
#define AW_CSS_SET_POS_BOTTOM    (1ULL << 51)
#define AW_CSS_SET_POS_LEFT      (1ULL << 52)
#define AW_CSS_SET_ZINDEX        (1ULL << 53)
#define AW_CSS_SET_OVERFLOW      (1ULL << 54)
#define AW_CSS_SET_BOX_SIZING    (1ULL << 55)
#define AW_CSS_SET_FLEX_BASIS    (1ULL << 56)
#define AW_CSS_SET_ALIGN_SELF    (1ULL << 57)
#define AW_CSS_SET_LETTER_SP     (1ULL << 58)
#define AW_CSS_SET_TEXT_INDENT   (1ULL << 59)
#define AW_CSS_SET_GRID_SPAN     (1ULL << 60)
#define AW_CSS_SET_ROW_GAP       (1ULL << 61)
#define AW_CSS_SET_BDR_CURRENT   (1ULL << 62)
#define AW_CSS_SET_MIN_HEIGHT    (1ULL << 63)

/* Font flags shared between CSS style and layout boxes */
#define AW_FONT_BOLD         (1U << 0)
#define AW_FONT_ITALIC       (1U << 1)
#define AW_FONT_MONO         (1U << 2)
#define AW_FONT_SERIF        (1U << 3)
#define AW_FONT_UNDERLINE    (1U << 4)
#define AW_FONT_STRIKE       (1U << 5)
#define AW_FONT_NO_UNDERLINE (1U << 6)
#define AW_FONT_NOWRAP       (1U << 7)
#define AW_FONT_PRE          (1U << 8)
#define AW_FONT_UPPERCASE    (1U << 9)
#define AW_FONT_LOWERCASE    (1U << 10)
#define AW_FONT_CAPITALIZE   (1U << 11)
#define AW_FONT_OVERLINE     (1U << 12)

/* CSS display values */
#define AW_DISP_AUTO         0
#define AW_DISP_BLOCK        1
#define AW_DISP_INLINE       2
#define AW_DISP_INLINE_BLOCK 3
#define AW_DISP_FLEX         4
#define AW_DISP_INLINE_FLEX  5
#define AW_DISP_GRID         6
#define AW_DISP_TABLE        7
#define AW_DISP_TABLE_ROW    8
#define AW_DISP_TABLE_CELL   9
#define AW_DISP_LIST_ITEM    10
#define AW_DISP_NONE         11

/* CSS list-style-type values */
#define AW_LIST_DISC         0
#define AW_LIST_NONE         1
#define AW_LIST_CIRCLE       2
#define AW_LIST_SQUARE       3
#define AW_LIST_DECIMAL      4
#define AW_LIST_LOWER_ALPHA  5
#define AW_LIST_UPPER_ALPHA  6

/* CSS border-style values */
#define AW_BSTYLE_SOLID      0
#define AW_BSTYLE_DASHED     1
#define AW_BSTYLE_DOTTED     2
#define AW_BSTYLE_DOUBLE     3
#define AW_BSTYLE_NONE       4

/* CSS position values */
#define AW_POS_STATIC        0
#define AW_POS_RELATIVE      1
#define AW_POS_ABSOLUTE      2
#define AW_POS_FIXED         3

/* CSS gradient direction */
#define AW_GRAD_TO_BOTTOM    0
#define AW_GRAD_TO_RIGHT     1
#define AW_GRAD_TO_TOP       2
#define AW_GRAD_TO_LEFT      3
#define AW_GRAD_TO_BR        4

/* Margin auto mask */
#define AW_MAR_AUTO_LEFT     (1U << 0)
#define AW_MAR_AUTO_RIGHT    (1U << 1)

/* Float / Clear modes */
#define AW_FLOAT_NONE        0
#define AW_FLOAT_LEFT        1
#define AW_FLOAT_RIGHT       2
#define AW_CLEAR_NONE        0
#define AW_CLEAR_LEFT        1
#define AW_CLEAR_RIGHT       2
#define AW_CLEAR_BOTH        3

/* Flex justify-content / align-items / align-self */
#define AW_JUSTIFY_START     0
#define AW_JUSTIFY_CENTER    1
#define AW_JUSTIFY_END       2
#define AW_JUSTIFY_BETWEEN   3
#define AW_JUSTIFY_AROUND    4
#define AW_JUSTIFY_EVENLY    5
#define AW_ALIGN_STRETCH     0
#define AW_ALIGN_START       1
#define AW_ALIGN_CENTER      2
#define AW_ALIGN_END         3

/* Selector pseudo-classes */
#define AW_PSEUDO_NONE        0
#define AW_PSEUDO_ROOT        1
#define AW_PSEUDO_FIRST_CHILD 2
#define AW_PSEUDO_LAST_CHILD  3
#define AW_PSEUDO_ONLY_CHILD  4
#define AW_PSEUDO_EMPTY       5
#define AW_PSEUDO_NTH_CHILD   6
#define AW_PSEUDO_NTH_LAST    7
#define AW_PSEUDO_NOT_TAG     8
#define AW_PSEUDO_NOT_CLS     9
#define AW_PSEUDO_NOT_ID      10

/* Selector attribute operators */
#define AW_ATTROP_EXISTS      0
#define AW_ATTROP_EQ          1
#define AW_ATTROP_WORD        2
#define AW_ATTROP_PREFIX      3
#define AW_ATTROP_SUFFIX      4
#define AW_ATTROP_SUBSTR      5
#define AW_ATTROP_DASH        6

/* Selector combinators */
#define AW_COMB_DESCENDANT   0
#define AW_COMB_CHILD        1
#define AW_COMB_ADJ_SIBLING  2
#define AW_COMB_GEN_SIBLING  3

/* Boolean DOM attrs for [disabled], [checked], etc. */
#define AW_ATTR_DISABLED     (1U << 0)
#define AW_ATTR_CHECKED      (1U << 1)
#define AW_ATTR_SELECTED     (1U << 2)
#define AW_ATTR_READONLY     (1U << 3)
#define AW_ATTR_REQUIRED     (1U << 4)

#define AW_CSS_BUCKETS       64
#define AW_CSS_MAX_VARS      192
#define AW_SEL_MAX_PARTS     6

/* Legacy convenience flag compatibility (mapped to expanded fields) */
#define AW_CSS_HAS_BG       AW_CSS_SET_BG
#define AW_CSS_HAS_FG       AW_CSS_SET_FG

typedef struct aw_css_style {
    uint64_t set_mask;
    uint64_t important_mask;
    uint32_t bg;
    uint32_t bg2;            /* gradient end stop */
    uint32_t fg;
    uint32_t border_color;
    uint32_t shadow_color;
    uint32_t text_shadow_color;
    uint16_t font_px;
    uint16_t line_height_px;
    uint16_t font_flags;
    uint8_t  align;          /* 0=left, 1=center, 2=right */
    uint8_t  display;
    int16_t  pad_top, pad_right, pad_bottom, pad_left;
    int16_t  mar_top, mar_right, mar_bottom, mar_left;
    uint8_t  mar_auto_mask;
    uint8_t  border_top, border_right, border_bottom, border_left;
    uint8_t  border_radius;
    uint8_t  border_style;   /* AW_BSTYLE_* */
    uint8_t  visibility_hidden;
    uint8_t  float_mode;
    uint8_t  clear_mode;
    uint8_t  list_style_none;
    uint8_t  list_style_type;/* AW_LIST_* */
    uint8_t  opacity;        /* 0..255, default 255 */
    uint8_t  grad_dir;       /* AW_GRAD_* */
    uint8_t  position;       /* AW_POS_* */
    uint8_t  overflow_hidden;
    uint8_t  box_sizing;     /* 0=content-box, 1=border-box */
    int8_t   shadow_x, shadow_y;
    uint8_t  shadow_blur;
    int8_t   text_shadow_x, text_shadow_y;
    int8_t   letter_spacing;
    int16_t  text_indent;
    int16_t  pos_top, pos_right, pos_bottom, pos_left;
    int16_t  z_index;
    int16_t  width_px, max_width_px, min_width_px, height_px, min_height_px;
    uint8_t  width_pct, max_width_pct; /* 0=unset, 1..100 */
    uint8_t  flex_dir;       /* 0=row, 1=column */
    uint8_t  flex_wrap;      /* 0=nowrap, 1=wrap */
    uint8_t  justify;        /* AW_JUSTIFY_* */
    uint8_t  align_items;    /* AW_ALIGN_* */
    uint8_t  align_self;     /* 0=auto, 1=start, 2=center, 3=end, 4=stretch */
    uint8_t  flex_grow;
    int16_t  flex_basis_px;
    uint8_t  flex_basis_pct;
    uint8_t  grid_cols;
    uint8_t  grid_auto_fit;
    uint8_t  grid_col_span;
    uint8_t  grid_fr[8];     /* fractional weights for up to 8 tracks */
    uint16_t grid_min_px;    /* minmax(min, 1fr) track minimum width */
    int16_t  gap_px;
    int16_t  row_gap_px;
    uint8_t  rad_pct;        /* 1 when border-radius >= 50% (pill/circle) */
} aw_css_style_t;

typedef struct aw_sel_part {
    const char *tag;       /* doc_arena, nullable */
    const char *id;        /* doc_arena, nullable */
    const char *cls1;      /* doc_arena, nullable */
    const char *cls2;      /* doc_arena, nullable */
    const char *attr_name; /* doc_arena, nullable */
    const char *attr_val;  /* doc_arena, nullable */
    const char *not_val;   /* doc_arena, nullable (for :not(...)) */
    uint8_t     pseudo;    /* AW_PSEUDO_* */
    uint8_t     attr_op;   /* AW_ATTROP_* */
    uint8_t     attr_ci;   /* 1 for [attr=val i] */
    uint8_t     universal;
    uint8_t     combinator;/* combinator to the RIGHT (next) part: AW_COMB_* */
    int8_t      nth_a;     /* An+B for :nth-child / :nth-last-child */
    int8_t      nth_b;
    uint8_t     pad;
    uint32_t    tag_hash;
    uint32_t    id_hash;
    uint32_t    cls1_hash;
} aw_sel_part_t;

/* CSS rule with compound/descendant/child/sibling selector and hash-bucket link */
typedef struct aw_css_rule {
    aw_sel_part_t  parts[AW_SEL_MAX_PARTS];
    uint8_t        part_count;
    uint8_t        pad[3];
    uint32_t       specificity;
    uint16_t       order;
    int16_t        next_in_bucket;
    aw_css_style_t st;
} aw_css_rule_t;

typedef struct aw_css_var {
    const char *name;  /* doc_arena (includes "--") */
    const char *value; /* doc_arena */
} aw_css_var_t;

/* Compact DOM node with precomputed tag/id hashes and HTML form/table attrs */
typedef struct aw_dom_node {
    int16_t  id_num;
    int16_t  parent;
    int16_t  first_child;
    int16_t  next_sibling;
    uint8_t  is_text;
    uint8_t  colspan;
    uint8_t  bool_attrs;   /* AW_ATTR_* bitmask */
    uint8_t  pad;
    uint32_t text_len;
    uint32_t tag_hash;
    uint32_t id_hash;
    const char *tag;         /* doc_arena */
    const char *id_attr;     /* doc_arena, nullable */
    const char *class_attr;  /* doc_arena, nullable */
    const char *href;        /* doc_arena, nullable */
    const char *src;         /* doc_arena, nullable */
    const char *alt;         /* doc_arena, nullable */
    const char *style_attr;  /* doc_arena, nullable */
    const char *script_type; /* doc_arena, nullable */
    const char *bgcolor;     /* doc_arena, nullable */
    const char *color_attr;  /* doc_arena, nullable */
    const char *align_attr;  /* doc_arena, nullable */
    const char *width_attr;  /* doc_arena, nullable */
    const char *height_attr; /* doc_arena, nullable */
    const char *size_attr;   /* doc_arena, nullable */
    const char *name_attr;   /* doc_arena, nullable */
    const char *value_attr;  /* doc_arena, nullable */
    const char *action_attr; /* doc_arena, nullable */
    const char *placeholder; /* doc_arena, nullable */
    const char *role_attr;   /* doc_arena, nullable */
    const char *title_attr;  /* doc_arena, nullable */
    const char *dir_attr;    /* doc_arena, nullable */
    const char *lang_attr;   /* doc_arena, nullable */
    const char *text;        /* doc_arena, nullable */
    aw_css_style_t comp;
} aw_dom_node_t;

/* Interactive HTML form field bound to a tab */
typedef struct aw_form_field {
    int16_t form_node;
    int16_t field_node;
    char    action[AW_MAX_URL];
    char    name[48];
    char    value[192];
    char    input_type[24];
    char    method[8];
    bool    is_submit;
    bool    is_password;
} aw_form_field_t;

/* Layout box flags */
#define AW_BOX_HAS_BG       (1U << 0)
#define AW_BOX_HAS_BORDER   (1U << 1)
#define AW_BOX_BOLD         (1U << 2)
#define AW_BOX_IS_LINK      (1U << 3)
#define AW_BOX_IS_IMAGE     (1U << 4)
#define AW_BOX_MONO         (1U << 5)
#define AW_BOX_IS_INPUT     (1U << 6)
#define AW_BOX_IS_BUTTON    (1U << 7)
#define AW_BOX_CENTER       (1U << 8)
#define AW_BOX_RIGHT        (1U << 9)
#define AW_BOX_INLINE_RUN   (1U << 10)
#define AW_BOX_STRIKE       (1U << 11)
#define AW_BOX_UNDERLINE    (1U << 12)
#define AW_BOX_NO_UNDERLINE (1U << 13)
#define AW_BOX_HR           (1U << 14)
#define AW_BOX_HAS_GRADIENT (1U << 15)
#define AW_BOX_IS_MEDIA     (1U << 16)

#define AW_MAX_ANIM_FRAMES  24
#define AW_MAX_MEDIA         8

#define AW_MEDIA_AUDIO       1
#define AW_MEDIA_VIDEO       2

typedef struct aw_anim_frame {
    uint32_t *argb;
    uint16_t  delay_ms;
    uint16_t  w, h;
} aw_anim_frame_t;

typedef struct aw_media_slot {
    bool      used;
    uint8_t   kind;       /* AW_MEDIA_AUDIO or AW_MEDIA_VIDEO */
    bool      playing;
    bool      muted;
    bool      autoplay;
    bool      loop;
    char      src[AW_MAX_URL];
    char      title[96];
    char      artist[64];
    char      vcodec[24];
    char      acodec[24];
    char      dt_name[24];
    int       orig_w, orig_h;
    int       fps;
    uint32_t  duration_ms;
    uint32_t  pos_ms;
    uint32_t  last_tick_ms;
    /* Decoded video frames (ARGB32) */
    int              frame_count;
    int              frame_cur;
    aw_anim_frame_t *frames;
    /* Decoded 16-bit signed interleaved PCM */
    int16_t  *pcm16;
    uint32_t  pcm16_frames;
    uint32_t  pcm_rate;
    uint8_t   pcm_ch;
    /* Cached poster image index in img_cache (-1 if none) */
    int       poster_idx;
} aw_media_slot_t;

typedef struct aw_layout_box {
    int32_t  x, y, w, h;
    int32_t  clip_x0, clip_y0, clip_x1, clip_y1; /* active when clip_y1 > clip_y0 */
    int16_t  node_idx;
    int16_t  img_idx; /* index into app->img_cache[] OR form field idx OR tab->media[] */
    uint32_t flags;
    uint16_t font_flags;
    uint16_t flags_pad;
    uint8_t  border_w;
    uint8_t  border_top, border_right, border_bottom, border_left;
    uint8_t  border_radius;
    uint8_t  border_style; /* AW_BSTYLE_* */
    uint8_t  grad_dir;     /* AW_GRAD_* */
    uint8_t  font_size;
    uint8_t  opacity;
    int8_t   shadow_x, shadow_y;
    uint8_t  shadow_blur;
    int8_t   letter_spacing;
    int8_t   text_shadow_x, text_shadow_y;
    uint8_t  z_order;
    uint32_t bg;
    uint32_t bg2;
    uint32_t border_color;
    uint32_t shadow_color;
    uint32_t text_shadow_color;
    uint32_t fg;
    const char *text; /* layout_arena, nullable */
    const char *href; /* layout_arena, nullable */
} aw_layout_box_t;

/* Shared LRU image cache entry on aw_app_t (supports animated GIF/WebP frames) */
typedef struct aw_img_entry {
    char            *key;
    uint32_t        *argb;
    int              w, h;
    size_t           bytes;
    uint32_t         last_tick;
    bool             opaque;
    int              anim_count;
    int              anim_cur;
    uint32_t         anim_next_ms;
    aw_anim_frame_t *anim_frames;
} aw_img_entry_t;

/* Shared bounded LRU HTTP response cache entry on aw_app_t */
typedef struct aw_http_cache_entry {
    char     *url;
    char     *ctype;
    char     *cenc;
    uint8_t  *body;
    size_t    body_len;
    long      status;
    uint32_t  last_tick;
    uint32_t  created_sec;
    bool      is_tls;
} aw_http_cache_entry_t;

/* Dynamic tab */
typedef struct aw_tab {
    bool     used;
    bool     is_tls;
    bool     layout_valid;
    char     url[AW_MAX_URL];
    char     title[AW_MAX_TITLE];
    char   **history;
    int      hist_scroll[AW_MAX_HISTORY];
    int      hist_len;
    int      hist_pos;
    int      hist_cap;
    int      scroll_y;
    int      content_h;
    int      layout_vw;
    long     last_status;
    char     http_ver[16];
    char     status_msg[128];
    uint32_t page_bg;
    uint32_t page_fg;
    uint32_t page_link;
    int      focused_field;
    int      form_count;
    aw_form_field_t *forms;
    int              media_count;
    aw_media_slot_t  media[AW_MAX_MEDIA];

    aw_arena_t doc_arena;
    aw_arena_t layout_arena;

    aw_dom_node_t   *nodes;
    int              node_count;
    int              node_cap;
    aw_css_rule_t   *rules;
    int              rule_count;
    int              rule_cap;
    int16_t          tag_buckets[AW_CSS_BUCKETS];
    int16_t          cls_buckets[AW_CSS_BUCKETS];
    int16_t          id_buckets[AW_CSS_BUCKETS];
    int16_t          univ_head;
    aw_css_var_t     vars[AW_CSS_MAX_VARS];
    int              var_count;
    aw_layout_box_t *boxes;
    int              box_count;
    int              box_cap;
    int32_t         *chunk_min_y;
    int32_t         *chunk_max_y;
    int              chunk_count;
} aw_tab_t;

typedef struct aw_mem_stats {
    size_t   app_struct_bytes;
    size_t   arena_doc_bytes;
    size_t   arena_layout_bytes;
    size_t   array_bytes;
    size_t   img_cache_bytes;
    size_t   http_cache_bytes;
    size_t   glyph_cache_bytes;
    size_t   heap_used;
    size_t   heap_free;
    size_t   mmap_bytes;
    int      total_nodes;
    int      total_rules;
    int      total_boxes;
    int      img_slots_used;
    int      http_slots_used;
    uint32_t img_hits;
    uint32_t img_evictions;
    uint32_t http_hits;
    uint32_t http_misses;
    uint32_t http_evictions;
    uint32_t glyph_hits;
    uint32_t glyph_misses;
    uint32_t last_render_ms;
    uint32_t last_blit_ms;
    uint32_t exec_free_bytes;
    uint32_t hmem_total_mib;
    uint32_t hmem_free_mib;
    uint32_t rad_count;
    uint32_t rad_hits;
    int      inactive_shed;
} aw_mem_stats_t;

typedef struct aw_app {
    int       win_w, win_h;
    int       wb_win;
    uint32_t *fb;

    aw_tab_t  tabs[AW_MAX_TABS];
    int       tab_count;
    int       active_tab;

    aw_img_entry_t img_cache[AW_IMG_CACHE_SLOTS];
    size_t         img_cache_bytes;
    size_t         img_cache_budget;
    uint32_t       img_cache_tick;
    uint32_t       img_cache_hits;
    uint32_t       img_cache_evictions;

    aw_http_cache_entry_t http_cache[AW_HTTP_CACHE_SLOTS];
    size_t                http_cache_bytes;
    size_t                http_cache_budget;
    size_t                http_item_cap;
    uint32_t              http_cache_tick;
    uint32_t              http_cache_hits;
    uint32_t              http_cache_misses;
    uint32_t              http_cache_evictions;

    /* Dynamically scaled caps from system memory */
    int      max_nodes;
    int      max_boxes;
    int      max_rules;
    int      max_page_imgs;
    size_t   js_mem_limit;
    bool     high_mem;

    uint32_t  last_render_ms;
    uint32_t  last_blit_ms;
    uint32_t  exec_free_bytes;
    uint32_t  hmem_total_mib;
    uint32_t  hmem_free_mib;
    uint32_t  rad_count;
    uint32_t  rad_cache_hits;
    char      rad_cache_dir[48];

    bool url_focused;
    char url_edit[AW_MAX_URL];
    bool show_devtools;
    int  devtools_tab; /* 0 = Console, 1 = Network, 2 = Memory */
    bool show_bookmarks;
    bool show_downloads; /* Floating Downloads List panel */
    bool show_about;     /* About AmigaWeb 2.1 modal card */
    bool show_find;      /* Find-in-Page bar */
    bool find_focused;
    char find_query[96];
    int  find_matches;
    int  find_cur;
    int  find_box_idx;
    char hover_url[192];
    bool sb_dragging;
    int  sb_drag_off;
    uint32_t tb_state_mask;
    int  search_engine;  /* AW_SEARCH_* (default 0 = Google) */
    int  zoom_pct;       /* 80..150, default 100 */
    char     toast_msg[128];
    uint32_t toast_until_ms;
    bool insecure_tls;
    bool use_full_ca;
    bool use_http2;
    bool low_mem;
    bool mem_stats;
    bool perf_stats;
    bool no_cache;
    int  js_engine; /* AW_JS_ENGINE_* */
    bool no_spawn;
    bool headless;
    bool running;
    bool dirty;
    char ready_marker[96];
    int  hold_ms;

    /* Live async-feel loading progress & cooperative multitasking state */
    bool     load_active;
    bool     load_in_layout;
    bool     load_cancel;
    int      load_pct;
    uint32_t load_phase;
    uint32_t load_last_paint_ms;
    unsigned long load_dl_now;
    unsigned long load_dl_total;
    char     load_stage[64];
    char     pending_url[AW_MAX_URL];

    /* Internet Prefs & User-Agent spoofing (ENVARC:Sys/internet.ini) */
    int      ua_profile;          /* 0=AmigaWeb, 1=Chrome, 2=Firefox, 3=Edge */
    int      net_connect_timeout; /* seconds (default 15) */
    int      net_xfer_timeout;    /* seconds (default 45) */
    char     net_proxy[160];
    char     net_dns[64];
    char     home_url[AW_MAX_URL];

    aw_console_entry_t  console[AW_MAX_CONSOLE];
    int                 console_count;
    aw_netlog_entry_t   netlog[AW_MAX_NETLOG];
    int                 netlog_count;
    aw_download_entry_t downloads[AW_MAX_DOWNLOADS];
    int                 download_count;

    char bookmarks[AW_MAX_BOOKMARKS][2][160];
    int  bookmark_count;
    char downloads_dir_amiga[160];
    char downloads_dir_posix[192];
} aw_app_t;

static inline int aw_viewport_top(const aw_app_t *app) {
    return AW_CHROME_TOP + ((app && app->show_find) ? AW_FINDBAR_H : 0);
}

/* Logging, memory & helpers (aw_main.c) */
void aw_log_console(aw_app_t *app, char level, const char *msg);
void aw_log_net(aw_app_t *app, const char *method, const char *url,
                long status, const char *proto, const char *enc, size_t bytes, uint32_t ms);
void aw_refresh_downloads_dir(aw_app_t *app);
void aw_resolve_url(const char *base, const char *rel, char *out, size_t cap);
void aw_collect_mem_stats(aw_app_t *app, aw_mem_stats_t *st);
void aw_trim_memory(aw_app_t *app, bool clear_images);
void aw_print_mem_stats(aw_app_t *app);
const char *aw_search_engine_name(int idx);
const char *aw_search_engine_tag(int idx);
bool        aw_is_favourite(const aw_app_t *app, const char *url);
void        aw_record_download(aw_app_t *app, const char *fname, const char *full_path,
                               size_t bytes, bool ok, const char *status);
void        aw_find_update(aw_app_t *app, bool jump_first);
void        aw_find_step(aw_app_t *app, int delta);
int         aw_save_current_page(aw_app_t *app, char *out_path, size_t cap, size_t *out_bytes);
int         aw_print_current_page(aw_app_t *app);
int         aw_ui_pump_load(aw_app_t *app, int pct, unsigned long dl_now,
                            unsigned long dl_total, const char *stage);
void        aw_render_status_bar(aw_app_t *app, uint32_t render_ms);
const char *aw_user_agent_str(const aw_app_t *app);
const char *aw_ua_profile_name(int ua_profile);

/* Network & Bounded HTTP Cache (aw_net.c) */
int  aw_net_init(void);
void aw_net_shutdown(void);
void aw_http_cache_clear(aw_app_t *app);
int  aw_net_fetch(aw_app_t *app, const char *url, const char *method,
                  const char *body_in, size_t body_in_len, aw_net_resp_t *out);
int  aw_net_fetch_sub(aw_app_t *app, const char *url, aw_net_resp_t *out);
void aw_net_prefetch_batch(aw_app_t *app, const char **urls, int count);
void aw_net_resp_free(aw_net_resp_t *r);
int  aw_net_download(aw_app_t *app, const char *url, char *saved_path, size_t cap, size_t *out_bytes);
int  aw_net_ws_roundtrip(aw_app_t *app, const char *ws_url, const char *msg, char *reply, size_t cap);
void aw_map_local_path(const char *url, char *out, size_t cap);

/* DOM / CSS / Layout (aw_dom_css.c) */
void aw_tab_clear_doc(aw_tab_t *tab);
void aw_tab_shed_layout(aw_tab_t *tab);
void aw_tab_free_all(aw_tab_t *tab);
int  aw_dom_parse_html(aw_app_t *app, aw_tab_t *tab, const char *html, size_t len);
int  aw_dom_parse_html_cs(aw_app_t *app, aw_tab_t *tab, const char *html, size_t len, const char *content_type);
int  aw_dom_find_by_id(aw_tab_t *tab, const char *id);
int  aw_dom_find_selector(aw_tab_t *tab, const char *sel);
int  aw_dom_find_all_selector(aw_tab_t *tab, const char *sel, int *out_indices, int max_out);
void aw_dom_set_text(aw_tab_t *tab, int node_idx, const char *text);
void aw_dom_get_text(aw_tab_t *tab, int node_idx, char *out, size_t cap);
void aw_dom_dump(aw_tab_t *tab);
void aw_css_parse_sheet(aw_app_t *app, aw_tab_t *tab, const char *css, size_t len);
void aw_css_parse_sheet_with_vw(aw_tab_t *tab, const char *css, size_t len, int viewport_w);
void aw_layout_tab(aw_app_t *app, aw_tab_t *tab, int view_w);

/* Document & Protocol Formatters (aw_doc_formats.c) */
char *aw_markdown_to_html(const char *md, size_t len, const char *title);
char *aw_json_to_html(const char *json, size_t len, const char *title);
char *aw_csv_to_html(const char *csv, size_t len, char delim, const char *title);
char *aw_pdf_to_html(aw_app_t *app, const uint8_t *pdf, size_t len, const char *url);
char *aw_ftp_listing_to_html(const char *base_url, const char *listing, size_t len);
char *aw_dir_to_html(const char *display_url, const char *posix_dir);
char *aw_dt_to_html(const char *display_url, const char *dt_name, const char *text);
char *aw_about_page_html(aw_app_t *app, const char *page);

/* Scripting: QuickJS-NG + AmiJS/MuJS + Wasm3 + Lua 5.4 (aw_script.c) */
void aw_run_page_scripts(aw_app_t *app, aw_tab_t *tab);

/* Rendering, Glyph Cache & Shared LRU Image Cache (aw_render.c) */
int  aw_render_init(void);
void aw_render_shutdown(void);
void aw_glyph_cache_clear(void);
void aw_glyph_cache_stats(uint32_t *hits, uint32_t *misses, size_t *bytes);
int  aw_measure_char(uint32_t cp, int px, uint16_t font_flags);
int  aw_measure_text(const char *s, size_t len, int px, uint16_t font_flags);
int  aw_img_cache_get(aw_app_t *app, const char *key);
int  aw_img_cache_put(aw_app_t *app, const char *key, uint32_t *argb, int w, int h);
void aw_img_cache_clear(aw_app_t *app);
int  aw_decode_image_bytes(const uint8_t *data, size_t len, const char *hint,
                           uint32_t **out_argb, int *out_w, int *out_h);
int  aw_decode_data_uri_image(aw_app_t *app, const char *uri, int *out_w, int *out_h);
int  aw_decode_svg_bytes(const char *svg_text, uint32_t **out_argb, int *out_w, int *out_h);
void aw_render_frame(aw_app_t *app);
const char *aw_hit_test_link(aw_tab_t *tab, int vx, int vy);
int  aw_hit_test_box(aw_tab_t *tab, int vx, int vy);

/* Tab management (aw_main.c) */
int  aw_tab_new(aw_app_t *app, const char *url);
void aw_tab_close(aw_app_t *app, int idx);
void aw_tab_switch(aw_app_t *app, int idx);
int  aw_navigate(aw_app_t *app, aw_tab_t *tab, const char *url, bool push_hist);

#endif /* AMIGAWEB_COMMON_H */
