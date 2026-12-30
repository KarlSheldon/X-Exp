#ifndef AIXOPUS_H
#define AIXOPUS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <sys/types.h>

#define OPUS_INIT_W       1000
#define OPUS_INIT_H       660
#define OPUS_CHROME_H     56   /* 22px window menu bar + 34px GlowIcon toolbar */
#define OPUS_MIN_W        720
#define OPUS_MIN_H        460
#define OPUS_CHAR_W       8
#define OPUS_CHAR_H       16

#define OPUS_MAX_PATH     512
#define OPUS_MAX_NAME     128
#define OPUS_MAX_ENTRIES  1024
#define OPUS_MAX_HIST     24

#define OPUS_BANK_PAGES   4
#define OPUS_BANK_ROWS    2
#define OPUS_BANK_COLS    8
#define OPUS_BANK_PER_PG  (OPUS_BANK_ROWS * OPUS_BANK_COLS)  /* 16 */
#define OPUS_BANK_TOTAL   (OPUS_BANK_PAGES * OPUS_BANK_PER_PG) /* 64 */

#define OPUS_ENV_CFG      "/ram/ENV/Sys/aixopus.cfg"
#define OPUS_ENVARC_CFG   "/sys/Prefs/Env-Archive/Sys/aixopus.cfg"
#define OPUS_ENV_DIR      "/ram/ENV/Sys"
#define OPUS_ENVARC_DIR   "/sys/Prefs/Env-Archive/Sys"

/* Button action types */
#define OPUS_ACT_BUILTIN  0
#define OPUS_ACT_SHELL    1
#define OPUS_ACT_AREXX    2
#define OPUS_ACT_APP      3

/* Button flags */
#define OPUS_BF_RESCAN_SRC  0x01U
#define OPUS_BF_RESCAN_DST  0x02U
#define OPUS_BF_CONFIRM     0x04U
#define OPUS_BF_BG          0x08U

/* Sort modes */
#define OPUS_SORT_NAME    0
#define OPUS_SORT_SIZE    1
#define OPUS_SORT_DATE    2
#define OPUS_SORT_TYPE    3

/* Top toolbar tile IDs */
enum {
    OTB_PARENT = 1,
    OTB_RELOAD,
    OTB_SWAP,
    OTB_COPY,
    OTB_MOVE,
    OTB_MKDIR,
    OTB_DELETE,
    OTB_VIEW,
    OTB_EDIT_BANK,
    OTB_SAVE_CFG
};

/* Classic Directory Opus 4 / OS 3.2 modern dark-slate palette */
#define COL_BG          0xFF1A222EU
#define COL_PANEL_BG    0xFF101722U
#define COL_PANEL_ALT   0xFF151E2CU
#define COL_PANE_SRC_HD 0xFF0E4F8AU
#define COL_PANE_DST_HD 0xFF283446U
#define COL_PANE_SRC_BD 0xFF38BDF8U
#define COL_PANE_DST_BD 0xFF475569U
#define COL_PATH_BG     0xFF0B111AU
#define COL_PATH_FOC    0xFF0F2544U
#define COL_VOL_BG      0xFF232F40U
#define COL_TEXT        0xFFE5EDF7U
#define COL_TEXT_DIM    0xFF94A3B8U
#define COL_TEXT_DIR    0xFF7DD3FCU
#define COL_TEXT_EXE    0xFF86EFACU
#define COL_TEXT_ARC    0xFFFCD34DU
#define COL_TEXT_LNK    0xFFC4B5FDU
#define COL_SEL_BG      0xFF1D4ED8U
#define COL_SEL_FG      0xFFFFFFFFU
#define COL_CUR_BD      0xFFF59E0BU
#define COL_BEVEL_HI    0xFF64748BU
#define COL_BEVEL_LO    0xFF090D14U
#define COL_STATUS_BG   0xFF111827U
#define COL_MODAL_BG    0xFF1F2937U
#define COL_MODAL_HDR   0xFF0F172AU
#define COL_FIELD_BG    0xFF0B1220U
#define COL_FIELD_FOC   0xFF102A4CU
#define COL_EDIT_GLOW   0xFFF59E0BU
#define COL_OK          0xFF22C55EU
#define COL_WARN        0xFFF59E0BU
#define COL_ERR         0xFFEF4444U

/* Preset button color swatches (DOpus classic style) */
#define OPUS_SWATCH_CNT 8
extern const uint32_t g_opus_swatches[OPUS_SWATCH_CNT];
extern const char    *g_opus_swatch_names[OPUS_SWATCH_CNT];

typedef struct {
    char     name[OPUS_MAX_NAME];
    uint64_t size;
    int64_t  mtime;
    uint32_t mode;
    uint8_t  is_dir;
    uint8_t  is_link;
    uint8_t  is_exec;
    uint8_t  selected;
} opus_entry_t;

typedef struct {
    char         path[OPUS_MAX_PATH];
    char         path_edit[OPUS_MAX_PATH];
    int          path_focused;
    opus_entry_t entries[OPUS_MAX_ENTRIES];
    int          count;
    int          scroll;
    int          cursor;
    int          sort_mode;
    int          sort_desc;
    int          show_hidden;
    uint64_t     total_bytes;
    uint64_t     sel_bytes;
    int          sel_count;
    uint64_t     free_bytes;
    int          last_click_row;
    uint32_t     last_click_ms;
    char         hist[OPUS_MAX_HIST][OPUS_MAX_PATH];
    int          hist_len;
    int          hist_pos;
} opus_pane_t;

typedef struct {
    char     label[20];
    uint8_t  type;        /* OPUS_ACT_* */
    uint8_t  flags;       /* OPUS_BF_* */
    uint8_t  color_idx;   /* 0..OPUS_SWATCH_CNT-1 */
    uint8_t  pad;
    char     cmd[256];
} opus_btn_t;

/* Modal types */
enum {
    MODAL_NONE = 0,
    MODAL_PROMPT,
    MODAL_CONFIRM,
    MODAL_BTN_EDIT,
    MODAL_VIEWER,
    MODAL_PROTECT,
    MODAL_ABOUT
};

/* Prompt action IDs */
enum {
    PRM_NONE = 0,
    PRM_MKDIR,
    PRM_RENAME,
    PRM_COPY_AS,
    PRM_SELECT_PAT,
    PRM_FIND,
    PRM_SHELL_CMD,
    PRM_AREXX_CMD,
    PRM_ARCHIVE_ZIP,
    PRM_ARCHIVE_LHA,
    PRM_GOTO_PATH
};

/* Confirm action IDs */
enum {
    CFM_NONE = 0,
    CFM_DELETE,
    CFM_RESET_BANK,
    CFM_EXEC_BTN
};

typedef struct {
    int x, y, w, h, id, aux;
} opus_hit_t;

#define OPUS_MAX_HITS 220

typedef struct {
    opus_pane_t pane[2];
    int         active;         /* 0 = left, 1 = right */
    opus_btn_t  btns[OPUS_BANK_TOTAL];
    int         bank_page;      /* 0..OPUS_BANK_PAGES-1 */
    int         edit_bank_mode; /* 1 = clicking bank button edits it */
    int         cfg_dirty;
    int         running;
    int         needs_redraw;
    int         win;
    int         rx_h;
    char        rx_name[32];
    char        status[220];
    uint32_t    status_col;

    /* Modal state */
    int         modal;
    int         modal_focus;
    int         prm_kind;
    char        modal_title[64];
    char        modal_prompt[96];
    char        modal_buf[256];
    int         cfm_kind;
    int         cfm_aux;

    /* Button Editor modal working copy */
    int         edit_btn_idx;
    opus_btn_t  edit_btn_tmp;

    /* Viewer modal */
    char       *view_buf;
    size_t      view_len;
    int         view_hex;
    int         view_scroll;
    char        view_path[OPUS_MAX_PATH];
    char        view_info[160];

    /* Protect modal */
    char        prot_path[OPUS_MAX_PATH];
    uint32_t    prot_mode;

    /* Hit boxes */
    opus_hit_t  hits[OPUS_MAX_HITS];
    int         hit_cnt;
} opus_app_t;

/* Core engine (opus_core.c) */
void     opus_init_default_banks(opus_app_t *app);
int      opus_load_config(opus_app_t *app);
int      opus_save_config(opus_app_t *app, int save_envarc);
void     opus_pane_set_path(opus_pane_t *p, const char *path, int push_hist);
void     opus_pane_rescan(opus_pane_t *p);
void     opus_pane_parent(opus_pane_t *p);
void     opus_pane_recalc_sel(opus_pane_t *p);
void     opus_pane_select_all(opus_pane_t *p, int mode); /* 1=all, 0=none, 2=invert */
int      opus_pane_select_pattern(opus_pane_t *p, const char *pat);
int      opus_pane_first_sel(const opus_pane_t *p);
void     opus_join_path(const char *dir, const char *name, char *out, size_t cap);
void     opus_amiga_to_posix(const char *in, char *out, size_t cap);
void     opus_fmt_size(uint64_t sz, char *out, size_t cap);
void     opus_fmt_mode(uint32_t mode, uint8_t is_dir, char *out, size_t cap);
void     opus_fmt_date(int64_t t, char *out, size_t cap);
void     opus_set_status(opus_app_t *app, uint32_t col, const char *fmt, ...);

int      opus_op_copy(opus_app_t *app, const char *dest_override_name);
int      opus_op_move(opus_app_t *app);
int      opus_op_clone(opus_app_t *app);
int      opus_op_rename(opus_app_t *app, const char *new_name);
int      opus_op_mkdir(opus_app_t *app, const char *name);
int      opus_op_delete(opus_app_t *app);
int      opus_op_getsize(opus_app_t *app);
int      opus_op_touch(opus_app_t *app);
int      opus_op_archive(opus_app_t *app, const char *fmt, const char *arc_name);
int      opus_op_extract(opus_app_t *app);
int      opus_op_find(opus_app_t *app, const char *pat);
int      opus_op_info(opus_app_t *app);
int      opus_op_open_viewer(opus_app_t *app, int hex_mode);
int      opus_op_open_selected(opus_app_t *app);

void     opus_expand_cmd(const opus_app_t *app, const char *tpl, char *out, size_t cap);
int      opus_exec_button(opus_app_t *app, int btn_idx, int skip_confirm);
int      opus_exec_builtin(opus_app_t *app, const char *cmd);
int      opus_exec_shell(opus_app_t *app, const char *cmd, int bg);
int      opus_exec_arexx(opus_app_t *app, const char *cmd);
int      opus_exec_app(opus_app_t *app, const char *cmd, int bg);
int      opus_handle_rexx_cmd(opus_app_t *app, const char *cmd, char *res, size_t res_cap);

/* GUI helpers (opus_gui.c) */
void     opus_open_btn_editor(opus_app_t *app, int btn_idx);
void     opus_open_prompt(opus_app_t *app, int kind, const char *title, const char *prompt, const char *initial);
void     opus_open_confirm(opus_app_t *app, int kind, int aux, const char *title, const char *msg);
void     opus_open_protect(opus_app_t *app);
void     opus_render(opus_app_t *app);

#endif /* AIXOPUS_H */
