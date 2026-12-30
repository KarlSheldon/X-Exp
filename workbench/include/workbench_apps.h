#ifndef WORKBENCH_APPS_H
#define WORKBENCH_APPS_H
#include "exec/types.h"

/* Workbench Desktop */
int  wb_desktop_run(void);
void wb_desktop_request_quit(void);
BOOL wb_desktop_is_running(void);
void wb_desktop_open_drawer(const char *path);
void wb_desktop_open_file(const char *path);
void wb_desktop_redraw_all(void);
void wb_desktop_refresh_volumes(void);
void wb_desktop_apply_prefs(void);
void wb_desktop_set_status(const char *msg);
void wb_shell_open(void);
void wb_shell_putc(char c);
void wb_shell_clear(void);
void wb_desktop_set_show_pc_vols(BOOL show);
BOOL wb_desktop_get_show_pc_vols(void);
void wb_desktop_run_command(const char *cmd);
void wb_desktop_spawn_app(const char *bin, const char *arg);
void wb_desktop_tick_bar(void);
void wb_reconfigure_screen(ULONG mode_id, ULONG w, ULONG h, UBYTE depth, ULONG flags, WORD ox, WORD oy);

/* Utilities & System apps (SYS:Utilities/, SYS:System/) */
void wb_app_multiview(const char *path);
void wb_app_clock(void);
void wb_app_more(const char *path);
void wb_app_say(const char *text);
void wb_app_amigaguide(const char *path);
void wb_app_format(void);
#define HDTB_TAB_PARTITION 0
#define HDTB_TAB_INSTALL   1
#define HDTB_TAB_UPGRADE   2
void wb_app_hdtoolbox(void);
void wb_app_hdtoolbox_tab(int initial_tab);
int  cmd_hdtoolbox(const char *args);
void wb_app_fixfonts(void);
void wb_app_intellifont(void);
void wb_app_diskcopy(void);
void wb_app_find(void);
void wb_app_help(const char *topic);
void wb_app_nofastmem(void);
void wb_app_unarc(const char *path);
void wb_app_installer(const char *script);
void wb_app_diskdoctor(const char *vol);
void wb_app_fastmemfirst(void);

/* Tools (SYS:Tools/) */
void wb_app_calculator(void);
void wb_app_iconedit(const char *path);
void wb_app_textedit(const char *path);
void wb_app_showconfig(void);
void wb_app_keyshow(void);
void wb_app_fontviewer(void);
void wb_app_printfiles(const char *path);
void wb_app_cmd(void);
void wb_app_graphicdump(void);
void wb_app_initprinter(void);
void wb_app_print_preview(const char *pdf_path, const char *src_path, const ULONG *src_argb, ULONG src_w, ULONG src_h);
void wb_app_print_requester(const char *src_path, const ULONG *src_argb, ULONG src_w, ULONG src_h,
                            const char *job_title, const void *prefs_override,
                            BOOL is_testpage, BOOL already_printed);
void wb_app_scanner(void);
void wb_app_scanner_ex(int mode_override, int cx, int cy, int cw, int ch, int sw, int sh, BOOL open_copy_req);
void wb_app_prepcard(void);
void wb_app_lacer(void);
void wb_app_colors(void);
void wb_app_hdbackup(void);
void wb_app_diskimage(void);

/* Commodities (SYS:Tools/Commodities/) */
void wb_commodities_register_defaults(void);
void wb_commodities_ext_register(void);
BOOL wb_cx_is_active(const char *name);
BOOL wb_blanker_should_blank(ULONG idle_ms);
void wb_cx_set_broker_opts(const char *name, LONG pri, const char *popkey);
void wb_app_exchange(void);
void wb_app_blanker_prefs(void);
void wb_app_fkey_prefs(void);
void wb_app_crossdos_prefs(void);
void wb_app_deficons_prefs(void);
void wb_app_ihelp(void);
void wb_app_clicktofront_prefs(void);
void wb_app_autopoint_prefs(void);
void wb_titleclock_format(char *buf, int cap);
void wb_app_edgesnap_prefs(void);
void wb_app_winswitcher(void);
void wb_app_cliphistory(void);
void wb_app_toolsmenu(void);
void wb_app_titleclock_prefs(void);
void wb_app_mouseaccel_prefs(void);
void wb_app_mailtohandler(void);

/* Prefs (SYS:Prefs/) */
struct wb_prefs_state;
void wb_prefs_init_defaults(struct wb_prefs_state *st);
void wb_prefs_apply_all(void);
int  wb_prefs_cli(const char *pref_name, const char *args);
void wb_app_prefs_font(void);
void wb_app_prefs_menu(void);
void wb_app_prefs_usb(void);
void wb_app_prefs_network(void);
void wb_app_prefs_bluetooth(void);
void wb_app_prefs_joypad(void);
void wb_app_prefs_shares(void);
void wb_app_prefs_devicesetup(void);
void wb_app_prefs_x86apps(void);
void wb_app_prefs_mesa3d(void);
void wb_app_prefs_x11wayland(void);
void wb_app_prefs_internet(void);
void wb_app_mesa3ddemo(const char *arg);
void wb_app_taskmanager(void);
void wb_app_prefs_palette(void);
void wb_app_prefs_screenmode(void);
void wb_app_prefs_wbpattern(void);
void wb_app_prefs_pointer(void);
void wb_app_prefs_time(void);
void wb_app_prefs_input(void);
void wb_app_prefs_locale(void);
void wb_app_prefs_icontrol(void);
void wb_app_prefs_printer(void);
void wb_app_prefs_printer_gfx(void);
void wb_app_prefs_printer_ps(void);
void wb_app_prefs_overscan(void);
void wb_app_prefs_sound(void);
void wb_app_prefs_serial(void);
void wb_app_prefs_asl(void);
void wb_app_prefs_workbench(void);
void wb_app_prefs_reaction(void);
void wb_app_prefs_themes(void);
int  wb_apply_theme_id(int theme_id, BOOL save_env, BOOL save_envarc);
void wb_app_prefs_iconsets(void);
void wb_desktop_reload_icons(void);
void wb_pref_save_iconset_pair(BOOL save_envarc);
void wb_app_prefs_ahi(void);
void wb_app_prefs_midi(void);
void wb_app_prefs_scanner(void);
void wb_app_prefs_downloads(void);
void wb_app_prefs_gdrive(void);
void wb_app_prefs_picasso96mode(void);
void wb_app_prefs_mui(void);
void wb_app_mui_psi(void);
void wb_app_prefs_memory(void);
void wb_app_kmodctl(void);
void wb_app_hdinstall(void);
void wb_app_rexxmast(void);
void wb_app_aminetsearch(const char *arg);
void wb_app_aixdev(const char *arg);
void wb_app_aixasm(const char *arg);
void wb_app_aipyide(const char *arg);
void wb_app_airustide(const char *arg);
void wb_app_amigaweb(const char *url);
void wb_app_bp7ide(const char *file);
void wb_app_amigawebirc(const char *arg);
void wb_app_amitelnet(const char *arg);
void wb_app_amigaftp60(const char *arg);
void wb_app_amijs(const char *arg);
void wb_app_amiwork(const char *arg);
void wb_app_amigamarkdown(const char *file);
void wb_app_amigajson(const char *file);
void wb_app_amigapdf(const char *file);
void wb_app_aixhelp(const char *arg);
void wb_app_amidock(const char *arg);
void wb_app_sysspeed(const char *arg);
void wb_app_boingball(const char *arg);
void wb_app_bobsdemo(const char *arg);
void wb_app_pascalsprites(const char *arg);
void wb_app_memacs(const char *arg);
void wb_app_wbmenuprefs(const char *arg);
void wb_app_github(const char *arg);
void wb_app_aixopus(const char *arg);
void wb_app_aerion(const char *arg);
void wb_app_clipmanager(const char *arg);
void wb_app_clipprefs(const char *arg);
void wb_clip_inject_text(const char *txt);
void wb_app_aiwriter(const char *arg);
void wb_app_amigabasic(const char *arg);
void wb_app_aisheet(const char *arg);
void wb_app_aipage(const char *arg);
void wb_app_abasic(const char *arg);
void wb_app_amigimp(const char *arg);

/* Dynamic Workbench Menu Engine (ENV:Sys/wbmenus.cfg & ENVARC:Sys/wbmenus.cfg) */
int  wb_desktop_reload_menus(void);
int  wb_desktop_reset_menus(BOOL save_envarc);
int  wb_desktop_export_menus(const char *path);
int  wb_desktop_get_menu_summary(char *out, size_t cap);
int  wb_desktop_trigger_menu(int menu_idx, int item_idx, int sub_idx);
int  wb_desktop_show_menu(int menu_idx);

typedef struct wb_downloads_prefs {
    char dir_amiga[160];
    BOOL move_existing;
    BOOL auto_create;
    BOOL open_on_complete;
} wb_downloads_prefs_t;

extern wb_downloads_prefs_t g_downloads_prefs;
void wb_downloads_prefs_load(void);
int  wb_downloads_prefs_save(BOOL permanent);
const char *wb_downloads_get_dir(void);
void wb_downloads_get_posix_dir(char *out, size_t cap);
int  wb_downloads_relocate(const char *new_path, BOOL move_existing);

/* Global active Workbench font/theme/display config (OS 3.2 / NDK 3.2R4 complete) */
typedef struct wb_prefs_state {
    char  icon_font_name[64];
    UWORD icon_font_size;
    UBYTE icon_font_style;
    char  sys_font_name[64];
    UWORD sys_font_size;
    char  scr_font_name[64];
    UWORD scr_font_size;
    int   palette_preset; /* 0=OS3.1, 1=MagicWB, 2=OS3.2, 3=OS1.3 */
    ULONG palette[8];
    int   wb_pattern;     /* 0=solid, 1=grid, 2=dither, 3=linen, 4=stripes */
    ULONG wb_pat_c0, wb_pat_c1;
    int   win_pattern;
    int   pointer_preset; /* 0=OS3.1, 1=OS3.2, 2=Classic1.3 */
    int   mouse_speed;
    int   dblclick_ms;
    BOOL  opaque_drag;
    BOOL  show_clock_in_bar;
    char  locale_name[32];
    ULONG mode_id;
    ULONG scr_w, scr_h;
    UBYTE scr_depth;
    ULONG scr_flags;
    WORD  oscan_x, oscan_y;
    ULONG border_color;
    BOOL  backdrop;
    int   beep_freq_hz;
    int   beep_ms;
    int   serial_baud;
    int   reaction_style;
    BOOL  title_gradient;
    int   asl_sort;
    BOOL  asl_drawers_first;
    BOOL  asl_show_hidden;
    int   ps_dpi;
    int   ps_paper;
    int   ps_scale;
    int   ps_margin;
    /* --- AmigaOS 3.2 / NDK 3.2R4 extended fields --- */
    /* IControl (ICTL) */
    UWORD ic_timeout;          /* 1..100 ticks (default 50) */
    UWORD ic_metadrag;         /* IEQUALIFIER_LCOMMAND (0x0040) */
    ULONG ic_flags;            /* ICF_* (COERCE_COLORS|COERCE_LACE|SNAPTOFRONT|MODE_PROMOTE) */
    UBYTE ic_wb_to_front;      /* 'N' */
    UBYTE ic_front_to_back;    /* 'M' */
    UBYTE ic_req_true;         /* 'V' */
    UBYTE ic_req_false;        /* 'B' */
    /* Workbench (WBNC + WBTF) */
    ULONG wb_default_stack;    /* default 8192 */
    ULONG wb_type_restart_ms;  /* default 2000 */
    LONG  wb_icon_precision;   /* PRECISION_IMAGE (0) */
    UWORD wb_max_name_len;     /* default 30 */
    BOOL  wb_borderless;
    BOOL  wb_newicons;
    BOOL  wb_coloricons;
    BOOL  wb_disable_titlebar;
    BOOL  wb_show_pc_vols;
    UWORD wb_title_delay;      /* default 1 */
    UWORD wb_copy_buf_kb;      /* default 16 */
    char  wb_title_fmt[96];    /* "%v% (%e %p%)" */
    /* PrinterGfx (PGFX) */
    UWORD pg_aspect;           /* PA_HORIZONTAL=0, PA_VERTICAL=1 */
    UWORD pg_shade;            /* PS_BW=0, PS_GREYSCALE=1, PS_COLOR=2 */
    UWORD pg_image;            /* PI_POSITIVE=0, PI_NEGATIVE=1 */
    WORD  pg_threshold;        /* 1..15, default 8 */
    UBYTE pg_color_correct;    /* PCC_* bitmask */
    UBYTE pg_dimensions;       /* PD_IGNORE=0..PD_ABSOLUTE=4 */
    UWORD pg_dithering;        /* PD_ORDERED=0, PD_HALFTONE=1, PD_FLOYD=2 */
    UWORD pg_graphic_flags;    /* PGF_* */
    UBYTE pg_density;          /* 1..7, default 4 */
    UWORD pg_max_width;        /* default 0 (auto) */
    UWORD pg_max_height;       /* default 0 (auto) */
    UBYTE pg_x_offset;
    UBYTE pg_y_offset;
    /* Sound (SOND) */
    BOOL  snd_display_flash;
    BOOL  snd_audio_beep;
    UWORD snd_audio_type;      /* SPTYPE_BEEP=0, SPTYPE_SAMPLE=1 */
    UWORD snd_volume;          /* 0..64, default 48 */
    char  snd_sample_path[128];
    /* Serial (SERL) */
    UBYTE ser_bits;            /* 7 or 8, default 8 */
    UBYTE ser_parity;          /* 0=None, 1=Even, 2=Odd */
    UBYTE ser_stop;            /* 1 or 2, default 1 */
    UBYTE ser_handshake;       /* 0=XON/XOFF, 1=RTS/CTS, 2=None */
    ULONG ser_buf_size;        /* default 4096 */
    /* Input (INPT) */
    char  inp_keymap[32];      /* "usa1" */
    int   inp_rpt_delay_ms;    /* default 500 */
    int   inp_rpt_rate_ms;     /* default 40 */
    BOOL  inp_mouse_accel;
    /* Locale (LCLE) */
    char  loc_country[32];     /* "United States" */
    char  loc_lang[32];        /* "english" */
    LONG  loc_gmt_offset_min;  /* 0 */
    UBYTE loc_measuring_sys;   /* 0=ISO, 1=American, 2=Imperial */
    UBYTE loc_time_fmt;        /* 0=24h, 1=12h */
    /* ASL (ASL ) */
    UBYTE asl_sort_order;      /* 0=Asc, 1=Desc */
    UBYTE asl_sort_drawers_mode; /* 0=Mix, 1=First, 2=Last */
    /* PrinterPS (PSPD) */
    UBYTE ps_driver_mode;      /* 0=PostScript, 1=PassThrough */
    UBYTE ps_orientation;      /* 0=Portrait, 1=Landscape */
    UBYTE ps_font;             /* 0=Courier..8=Zapf */
    UBYTE ps_shading;          /* 0=BW, 1=Grey, 2=Color */
    UBYTE ps_centering;        /* 0=None..3=Both */
    UWORD ps_copies;           /* default 1 */
    /* ReAction (RACT) */
    UWORD reac_bevel;          /* 0=Thin, 1=Thick, 2=Standard */
    UWORD reac_glyph;          /* 0=Standard, 1=Simple */
    UWORD reac_spacing;        /* 0..8, default 2 */
    BOOL  reac_3d_prop;
    BOOL  reac_3d_label;
    BOOL  reac_simple_refresh;
    BOOL  reac_3d_look;
    /* Pointer (PNTR) */
    UWORD ptr_size;            /* 0=LowRes, 1=HighRes */
    WORD  ptr_hot_x, ptr_hot_y;
    /* ScreenMode (SCRM) */
    UWORD scr_autoscroll;      /* 0 or 1 */
    /* WBPattern (PTRN) */
    int   scr_pattern;
    /* Font (FONT) pen defaults */
    UBYTE font_wb_front, font_wb_back;
    UBYTE font_sys_front, font_sys_back;
    UBYTE font_scr_front, font_scr_back;
    /* PrinterTxt (PTXT) / PrinterUnit (PUNT) / PrinterDeviceUnit (PDEV) */
    char  prn_driver_name[32]; /* "generic" / "epson_esc2" / etc. */
    UBYTE prn_port;            /* 0=Parallel, 1=Serial, 2=USB, 3=WiFi */
    UWORD prn_unit_num;        /* 0 */
    char  prn_device_name[32]; /* "parallel.device" */
    /* AmI x64 13-Theme Engine (THME) */
    int   theme_id;            /* THEME_WB13 (0) .. THEME_GEM (12), default THEME_WB31 (2) */
    /* AmI x64 Icon Sets Selector (ICST) */
    int   iconset_id;          /* ICONSET_OS13 (0) .. custom, default ICONSET_OS32 (3) */
    char  iconset_slug[32];    /* "os32" etc. */
    BOOL  iconset_override;    /* TRUE = skin all .info icons, FALSE = deficons only */
    /* Font anti-alias & drop-shadow toggles (FONT chunk reserved byte) */
    BOOL  icon_font_aa;
    BOOL  icon_font_shadow;
    BOOL  sys_font_aa;
    BOOL  sys_font_shadow;
    BOOL  menu_font_aa;
    BOOL  menu_font_shadow;
    /* MagicMenu clone preferences (MMNU chunk: menu.prefs) */
    BOOL  mm_enabled;          /* Pop-up menu at mouse pointer */
    BOOL  mm_sticky;           /* Click-to-stay-open vs hold RMB */
    UBYTE mm_style;            /* 0=OS3.1 Flat, 1=MagicMenu 3D, 2=Classic Retro, 3=Modern Shadow */
    BOOL  mm_drop_shadow;      /* Drop shadow under popup boxes */
    BOOL  mm_remember_last;    /* Remember last selected menu */
    BOOL  mm_keyboard_nav;     /* Arrow/Enter/Esc menu navigation */
    UBYTE mm_highlight_style;  /* 0=Accent Bar, 1=Invert, 2=3D Raised */
    UBYTE mm_opacity_pct;      /* 70..100, default 96 */
} wb_prefs_state_t;

extern wb_prefs_state_t g_wb_prefs;
void wb_launch_named_app(const char *app_name, const char *arg);

#endif
