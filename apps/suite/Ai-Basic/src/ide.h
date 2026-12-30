#ifndef ABASIC_IDE_H
#define ABASIC_IDE_H

#include "abasic.h"
#include "gfx.h"
#include "github.h"
#include "help.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum IdeTheme {
    IDE_THEME_CLASSIC = 0, /* Classic ABasiC Blue */
    IDE_THEME_WB31    = 1, /* Workbench 3.1 Grey */
    IDE_THEME_DARK    = 2  /* Modern Dark Slate */
} IdeTheme;

typedef enum IdeDialog {
    IDE_DLG_NONE = 0,
    IDE_DLG_OPEN,
    IDE_DLG_SAVE,
    IDE_DLG_FIND,
    IDE_DLG_RENUM,
    IDE_DLG_VARS,
    IDE_DLG_HELP,
    IDE_DLG_ABOUT,
    IDE_DLG_GH_CFG,
    IDE_DLG_GH_BROWSE,
    IDE_DLG_GH_PUSH
} IdeDialog;

#define IDE_CONSOLE_LINES 128
#define IDE_MAX_DIR_ITEMS 128

typedef struct IdeDirEntry {
    char name[64];
    int is_dir;
    uint32_t size;
} IdeDirEntry;

typedef struct IdeState {
    AbState *ab;
    GfxContext *gfx;
    int running;
    int focus_console;  /* 0 = editor, 1 = immediate/console */
    int theme;          /* IdeTheme */
    int show_gfx_out;   /* 1 = displaying BASIC graphics output screen */
    IdeDialog dialog;

    /* Editor buffer state (mirrors AbState lines for clean editing) */
    int cur_line;       /* 0-based index into ab->lines */
    int cur_col;
    int scroll_row;
    int scroll_col;
    char edit_buf[ABASIC_MAX_LINE_LEN + 1];
    int edit_dirty;
    int sel_active;
    int sel_anchor_line;
    int sel_anchor_col;
    int sel_dragging;
    char clipboard[ABASIC_MAX_LINE_LEN + 1];
    int is_new_line_input;
    uint32_t next_auto_line;

    /* Console / immediate pane */
    char console_lines[IDE_CONSOLE_LINES][128];
    int console_count;
    int console_scroll;
    char cmd_buf[256];
    int cmd_pos;

    /* Dialog state */
    char dlg_input[256];
    int dlg_pos;
    char dlg_dir[256];
    IdeDirEntry dir_items[IDE_MAX_DIR_ITEMS];
    int dir_count;
    int dir_sel;

    /* GitHub integration state */
    GhConfig gh_cfg;
    GhEntry gh_items[GH_MAX_ITEMS];
    int gh_count;
    int gh_sel;
    char gh_dir[256];
    int gh_field;
    char gh_push_path[256];
    char gh_commit_msg[160];
    char gh_status_msg[160];

    /* Online Help browser state */
    int  help_cat;
    char help_query[64];
    int  help_matches[HELP_MAX_RESULTS];
    int  help_count;
    int  help_sel;
    int  help_scroll;

    /* Saved IDE framebuffer while showing BASIC output */
    uint8_t *ide_fb_backup;
    uint8_t *out_fb_backup;
    int out_w, out_h;
    int has_out_backup;

    /* Layout geometry (computed on open/resize) */
    int toolbar_h;
    int status_h;
    int split_y;
} IdeState;

int  ide_run(AbState *st, const AbRunOptions *opts);
void ide_init_state(IdeState *ide, AbState *st, GfxContext *g);
void ide_console_append(IdeState *ide, const char *text, size_t len);
void ide_sync_edit_buf_from_line(IdeState *ide);
void ide_commit_edit_buf(IdeState *ide);
void ide_render(IdeState *ide);
int  ide_handle_event(IdeState *ide, const GfxEvent *ev);

#ifdef __cplusplus
}
#endif

#endif /* ABASIC_IDE_H */
