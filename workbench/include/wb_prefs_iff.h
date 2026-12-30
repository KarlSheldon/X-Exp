#ifndef WB_PREFS_IFF_H
#define WB_PREFS_IFF_H

#include "exec/types.h"
#include "libraries/iffparse.h"
#include "workbench_apps.h"

/* Canonical NDK 3.2R4 FORM PREF chunk IDs */
#define WB_ID_PREF  MAKE_ID('P','R','E','F')
#define WB_ID_PRHD  MAKE_ID('P','R','H','D')
#define WB_ID_FONT  MAKE_ID('F','O','N','T')
#define WB_ID_PALT  MAKE_ID('P','A','L','T')
#define WB_ID_PTRN  MAKE_ID('P','T','R','N')
#define WB_ID_SCRM  MAKE_ID('S','C','R','M')
#define WB_ID_OSCN  MAKE_ID('O','S','C','N')
#define WB_ID_PNTR  MAKE_ID('P','N','T','R')
#define WB_ID_INPT  MAKE_ID('I','N','P','T')
#define WB_ID_LCLE  MAKE_ID('L','C','L','E')
#define WB_ID_ICTL  MAKE_ID('I','C','T','L')
#define WB_ID_WBNC  MAKE_ID('W','B','N','C')
#define WB_ID_WBTF  MAKE_ID('W','B','T','F')
#define WB_ID_PTXT  MAKE_ID('P','T','X','T')
#define WB_ID_PUNT  MAKE_ID('P','U','N','T')
#define WB_ID_PDEV  MAKE_ID('P','D','E','V')
#define WB_ID_PRNT  MAKE_ID('P','R','N','T')
#define WB_ID_PGFX  MAKE_ID('P','G','F','X')
#define WB_ID_PSPD  MAKE_ID('P','S','P','D')
#define WB_ID_SOND  MAKE_ID('S','O','N','D')
#define WB_ID_SERL  MAKE_ID('S','E','R','L')
#define WB_ID_ASL   MAKE_ID('A','S','L',' ')
#define WB_ID_RACT  MAKE_ID('R','A','C','T')
#define WB_ID_THME  MAKE_ID('T','H','M','E')
#define WB_ID_ICST  MAKE_ID('I','C','S','T')
#define WB_ID_MMNU  MAKE_ID('M','M','N','U')

/* Exact NDK 3.2R4 m68k struct byte sizes */
#define WB_SZ_PRHD   6U
#define WB_SZ_FONT   156U
#define WB_SZ_PALT   400U
#define WB_SZ_PTRN   24U
#define WB_SZ_PTRN_DATA 64U
#define WB_SZ_SCRM   28U
#define WB_SZ_OSCN   36U
#define WB_SZ_PNTR   32U
#define WB_SZ_INPT   44U
#define WB_SZ_LCLE   860U
#define WB_SZ_CTRY   504U
#define WB_SZ_ICTL   38U
#define WB_SZ_WBNC   50U
#define WB_SZ_PTXT   64U
#define WB_SZ_PUNT   56U
#define WB_SZ_PDEV   52U
#define WB_SZ_PGFX   38U
#define WB_SZ_PSPD   124U
#define WB_SZ_SOND   284U
#define WB_SZ_SERL   34U
#define WB_SZ_ASL    26U
#define WB_SZ_RACT   546U
#define WB_SZ_THME   32U
#define WB_SZ_ICST   64U
#define WB_SZ_MMNU   32U

/* Font chunk fp_Type constants */
#define WB_FP_WBFONT     0U
#define WB_FP_SYSFONT    1U
#define WB_FP_SCREENFONT 2U

/* WBPattern chunk wbp_Which constants */
#define WB_PAT_ROOT      0U
#define WB_PAT_DRAWER    1U
#define WB_PAT_SCREEN    2U

/* Overscan magic */
#define WB_OSCAN_MAGIC   0xFEDCBA89U

/* Prefs header writer helper */
LONG wb_pref_write_prhd(struct IFFHandle *iff, UBYTE ver, UBYTE type, ULONG flags);

/* Save/load all 17 canonical FORM PREF files (host + m68k freestanding safe).
 * Return 0 on success, negative on error. */
int wb_pref_save_font(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_font(const char *path, wb_prefs_state_t *st);

int wb_pref_save_palette(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_palette(const char *path, wb_prefs_state_t *st);

int wb_pref_save_wbpattern(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_wbpattern(const char *path, wb_prefs_state_t *st);

int wb_pref_save_screenmode(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_screenmode(const char *path, wb_prefs_state_t *st);

int wb_pref_save_overscan(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_overscan(const char *path, wb_prefs_state_t *st);

int wb_pref_save_pointer(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_pointer(const char *path, wb_prefs_state_t *st);

int wb_pref_save_input(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_input(const char *path, wb_prefs_state_t *st);

int wb_pref_save_locale(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_locale(const char *path, wb_prefs_state_t *st);

int wb_pref_save_icontrol(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_icontrol(const char *path, wb_prefs_state_t *st);

int wb_pref_save_workbench(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_workbench(const char *path, wb_prefs_state_t *st);

int wb_pref_save_printer_ex(const char *path, const wb_prefs_state_t *st,
                            UBYTE paper_size, UBYTE quality,
                            UBYTE left_margin, UBYTE right_margin,
                            const void *prnt_raw, ULONG prnt_sz);
int wb_pref_load_printer_ex(const char *path, wb_prefs_state_t *st,
                            UBYTE *out_paper_size, UBYTE *out_quality,
                            void *prnt_raw_out, ULONG prnt_cap, ULONG *prnt_got);

int wb_pref_save_printergfx(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_printergfx(const char *path, wb_prefs_state_t *st);

int wb_pref_save_printerps(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_printerps(const char *path, wb_prefs_state_t *st);

int wb_pref_save_sound(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_sound(const char *path, wb_prefs_state_t *st);

int wb_pref_save_serial(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_serial(const char *path, wb_prefs_state_t *st);

int wb_pref_save_asl(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_asl(const char *path, wb_prefs_state_t *st);

int wb_pref_save_reaction(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_reaction(const char *path, wb_prefs_state_t *st);

int wb_pref_save_theme(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_theme(const char *path, wb_prefs_state_t *st);

int wb_pref_save_iconset(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_iconset(const char *path, wb_prefs_state_t *st);

int wb_pref_save_menu(const char *path, const wb_prefs_state_t *st);
int wb_pref_load_menu(const char *path, wb_prefs_state_t *st);

/* Generic helper to write a single FORM PREF to both ENV:Sys/ and optionally ENVARC:Sys/ */
int wb_pref_ensure_parent_dir(const char *path);

/* Checksum / inspection helper for tests & CLI */
int wb_pref_has_valid_prhd(const char *path, ULONG expected_chunk_id, ULONG min_chunk_sz);

#endif
