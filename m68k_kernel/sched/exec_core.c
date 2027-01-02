#include "k68_kernel.h"
#include "devices/amiga_devices.h"
#include "libraries/printer_pdf.h"
#include "libraries/iffparse.h"
#include "workbench_apps.h"
#include "k68_net.h"

/* Clean-room Amiga Exec v47 Core & Kickstart 3.1/3.2 Library/Device/Resource Registry
 * Populates AbsExecBase at $00000004, authentic Exec lists, MsgPorts, Pools, Semaphores,
 * RomTag/Resident table, ramlib on-demand loader, OpenLibrary/OpenDevice/OpenResource,
 * and genuine m68k negative-offset JMP LVO jump tables! */

typedef struct lvo_ent {
    UWORD off;
    APTR  fn;
} lvo_ent_t;

extern void lvo_exec_allocmem(void);
extern void lvo_exec_freemem(void);
extern void lvo_exec_availmem(void);
extern void lvo_exec_openlib(void);
extern void lvo_exec_closelib(void);
extern void lvo_exec_stub_ok(void);
extern void lvo_dos_puts(void);

/* Stage 2 legacy trampolines (entry.S) */
extern void lvo_util_stricmp(void);
extern void lvo_gfx_openfont(void);
extern void lvo_gfx_closefont(void);
extern void lvo_gfx_setapen(void);
extern void lvo_gfx_rectfill(void);
extern void lvo_layers_newinfo(void);
extern void lvo_int_openwin(void);
extern void lvo_int_closewin(void);
extern void lvo_int_openscr(void);
extern void lvo_int_closescr(void);
extern void lvo_gt_getvi(void);
extern void lvo_gt_createctx(void);
extern void lvo_asl_alloc(void);
extern void lvo_asl_free(void);
extern void lvo_df_open(void);
extern void lvo_df_avail(void);
extern void lvo_bullet_open(void);
extern void lvo_bullet_close(void);
extern void lvo_icon_getdef(void);
extern void lvo_icon_free(void);
extern void lvo_iff_alloc(void);
extern void lvo_iff_free(void);
extern void lvo_dt_obtain(void);
extern void lvo_cx_parseix(void);
extern void lvo_km_default(void);
extern void lvo_loc_open(void);
extern void lvo_loc_close(void);
extern void lvo_wb_addicon(void);
extern void lvo_bsd_socket(void);
extern void lvo_bsd_bind(void);
extern void lvo_bsd_listen(void);
extern void lvo_bsd_accept(void);
extern void lvo_bsd_connect(void);
extern void lvo_bsd_sendto(void);
extern void lvo_bsd_send(void);
extern void lvo_bsd_recvfrom(void);
extern void lvo_bsd_recv(void);
extern void lvo_bsd_shutdown(void);
extern void lvo_bsd_setsockopt(void);
extern void lvo_bsd_getsockopt(void);
extern void lvo_bsd_getsockname(void);
extern void lvo_bsd_getpeername(void);
extern void lvo_bsd_ioctlsocket(void);
extern void lvo_bsd_closesocket(void);
extern void lvo_bsd_errno(void);
extern void lvo_bsd_inet_ntoa(void);
extern void lvo_bsd_inet_addr(void);
extern void lvo_bsd_gethostbyname(void);
extern void lvo_bsd_gethostname(void);
extern void lvo_bsd_gethostid(void);

/* Phase 4 trampolines (kickstart/libs/lvo_trampolines.S) */
extern void lvo2_exec_findres(void), lvo2_exec_initres(void);
extern void lvo2_exec_disable(void), lvo2_exec_enable(void);
extern void lvo2_exec_forbid(void), lvo2_exec_permit(void);
extern void k68_task_switch_asm(uint32_t *save_sp, uint32_t new_sp);
extern void k68_task_trampoline(void);
extern void lvo2_exec_insert(void), lvo2_exec_addhead(void), lvo2_exec_addtail(void);
extern void lvo2_exec_remove(void), lvo2_exec_remhead(void), lvo2_exec_remtail(void);
extern void lvo2_exec_enqueue(void), lvo2_exec_findname(void);
extern void lvo2_exec_findtask(void), lvo2_exec_settaskpri(void), lvo2_exec_setsig(void);
extern void lvo2_exec_wait(void), lvo2_exec_signal(void), lvo2_exec_allocsig(void), lvo2_exec_freesig(void);
extern void lvo2_exec_addport(void), lvo2_exec_remport(void), lvo2_exec_putmsg(void);
extern void lvo2_exec_getmsg(void), lvo2_exec_replymsg(void), lvo2_exec_waitport(void), lvo2_exec_findport(void);
extern void lvo2_exec_addlib(void), lvo2_exec_remlib(void), lvo2_exec_oldopenlib(void);
extern void lvo2_exec_setfunc(void), lvo2_exec_sumlib(void);
extern void lvo2_exec_adddev(void), lvo2_exec_remdev(void), lvo2_exec_opendev(void), lvo2_exec_closedev(void);
extern void lvo2_exec_doio(void), lvo2_exec_beginio(void), lvo2_exec_sendio(void), lvo2_exec_checkio(void), lvo2_exec_waitio(void), lvo2_exec_abortio(void);
extern void lvo2_exec_addres(void), lvo2_exec_remres(void), lvo2_exec_openres(void);
extern void lvo2_exec_rawdofmt(void), lvo2_exec_typeofmem(void);
extern void lvo2_exec_initsem(void), lvo2_exec_obtsem(void), lvo2_exec_relsem(void), lvo2_exec_attsem(void);
extern void lvo2_exec_findsem(void), lvo2_exec_addsem(void), lvo2_exec_remsem(void);
extern void lvo2_exec_copymem(void), lvo2_exec_cacheclru(void), lvo2_exec_cachectrl(void);
extern void lvo2_exec_createio(void), lvo2_exec_deleteio(void), lvo2_exec_createport(void), lvo2_exec_deleteport(void);
extern void lvo2_exec_allocvec(void), lvo2_exec_freevec(void);
extern void lvo2_exec_createpool(void), lvo2_exec_deletepool(void), lvo2_exec_allocpool(void), lvo2_exec_freepool(void);
extern void lvo2_exec_taggedopen(void), lvo2_exec_newminlist(void);

extern void lvo2_dos_open(void), lvo2_dos_close(void), lvo2_dos_read(void), lvo2_dos_write(void);
extern void lvo2_dos_input(void), lvo2_dos_output(void), lvo2_dos_seek(void);
extern void lvo2_dos_delete(void), lvo2_dos_rename(void), lvo2_dos_lock(void), lvo2_dos_unlock(void), lvo2_dos_duplock(void);
extern void lvo2_dos_examine(void), lvo2_dos_exnext(void), lvo2_dos_info(void), lvo2_dos_createdir(void), lvo2_dos_currentdir(void);
extern void lvo2_dos_ioerr(void), lvo2_dos_loadseg(void), lvo2_dos_unloadseg(void);
extern void lvo2_dos_setprot(void), lvo2_dos_setcomment(void), lvo2_dos_datestamp(void), lvo2_dos_delay(void);
extern void lvo2_dos_isinter(void), lvo2_dos_parentdir(void), lvo2_dos_execute(void);
extern void lvo2_dos_selin(void), lvo2_dos_selout(void), lvo2_dos_fgetc(void), lvo2_dos_fputc(void), lvo2_dos_ungetc(void);
extern void lvo2_dos_fread(void), lvo2_dos_fwrite(void), lvo2_dos_fgets(void), lvo2_dos_fputs(void);
extern void lvo2_dos_vfprintf(void), lvo2_dos_flush(void), lvo2_dos_setfiledate(void), lvo2_dos_examinefh(void);
extern void lvo2_dos_namefromlk(void), lvo2_dos_setioerr(void), lvo2_dos_fault(void), lvo2_dos_printfault(void);
extern void lvo2_dos_samelock(void), lvo2_dos_systags(void);
extern void lvo2_dos_assignlock(void), lvo2_dos_assignpath(void), lvo2_dos_assignadd(void), lvo2_dos_remassign(void);
extern void lvo2_dos_datetostr(void), lvo2_dos_strtodate(void), lvo2_dos_cmpdates(void);
extern void lvo2_dos_readargs(void), lvo2_dos_findarg(void), lvo2_dos_freeargs(void);
extern void lvo2_dos_matchfirst(void), lvo2_dos_matchnext(void), lvo2_dos_matchend(void);
extern void lvo2_dos_parsepat(void), lvo2_dos_matchpat(void);
extern void lvo2_dos_filepart(void), lvo2_dos_pathpart(void), lvo2_dos_addpart(void);
extern void lvo2_dos_setvar(void), lvo2_dos_getvar(void), lvo2_dos_delvar(void), lvo2_dos_findvar(void);
extern void lvo2_dos_writechars(void), lvo2_dos_vprintf(void), lvo2_dos_parsepatnc(void), lvo2_dos_matchpatnc(void);
extern void lvo2_dos_strtolong(void), lvo2_dos_getfilesize(void), lvo2_dos_chpos(void);

extern void lvo2_util_findtag(void), lvo2_util_gettag(void), lvo2_util_packbool(void), lvo2_util_nexttag(void);
extern void lvo2_util_filterchg(void), lvo2_util_maptags(void), lvo2_util_refclone(void), lvo2_util_taginarr(void);
extern void lvo2_util_filtertag(void), lvo2_util_callhook(void), lvo2_util_amiga2date(void), lvo2_util_date2amiga(void);
extern void lvo2_util_checkdate(void), lvo2_util_smult32(void), lvo2_util_umult32(void);
extern void lvo2_util_sdivmod32(void), lvo2_util_udivmod32(void), lvo2_util_strnicmp(void);
extern void lvo2_util_toupper(void), lvo2_util_tolower(void), lvo2_util_applytag(void);
extern void lvo2_util_smult64(void), lvo2_util_umult64(void), lvo2_util_uniqueid(void);
extern void lvo2_util_allocno(void), lvo2_util_addno(void), lvo2_util_findno(void), lvo2_util_freeno(void);
extern void lvo2_util_noname(void), lvo2_util_relno(void), lvo2_util_remno(void);

extern void lvo2_ffp_fix(void), lvo2_ffp_flt(void), lvo2_ffp_cmp(void), lvo2_ffp_tst(void);
extern void lvo2_ffp_abs(void), lvo2_ffp_neg(void), lvo2_ffp_add(void), lvo2_ffp_sub(void);
extern void lvo2_ffp_mul(void), lvo2_ffp_div(void), lvo2_ffp_floor(void), lvo2_ffp_ceil(void);
extern void lvo2_mt_atan(void), lvo2_mt_sin(void), lvo2_mt_cos(void), lvo2_mt_tan(void), lvo2_mt_sincos(void);
extern void lvo2_mt_sinh(void), lvo2_mt_cosh(void), lvo2_mt_tanh(void), lvo2_mt_exp(void), lvo2_mt_log(void);
extern void lvo2_mt_pow(void), lvo2_mt_sqrt(void), lvo2_mt_tieee(void), lvo2_mt_fieee(void);
extern void lvo2_mt_asin(void), lvo2_mt_acos(void), lvo2_mt_log10(void);
extern void lvo2_isb_fix(void), lvo2_isb_flt(void), lvo2_isb_cmp(void), lvo2_isb_tst(void);
extern void lvo2_isb_abs(void), lvo2_isb_neg(void), lvo2_isb_add(void), lvo2_isb_sub(void);
extern void lvo2_isb_mul(void), lvo2_isb_div(void), lvo2_isb_floor(void), lvo2_isb_ceil(void);
extern void lvo2_ist_atan(void), lvo2_ist_sin(void), lvo2_ist_cos(void), lvo2_ist_tan(void), lvo2_ist_sincos(void);
extern void lvo2_ist_sinh(void), lvo2_ist_cosh(void), lvo2_ist_tanh(void), lvo2_ist_exp(void), lvo2_ist_log(void);
extern void lvo2_ist_pow(void), lvo2_ist_sqrt(void), lvo2_ist_tieee(void), lvo2_ist_fieee(void);
extern void lvo2_ist_asin(void), lvo2_ist_acos(void), lvo2_ist_log10(void);
extern void lvo2_idb_fix(void), lvo2_idb_flt(void), lvo2_idb_cmp(void), lvo2_idb_tst(void);
extern void lvo2_idb_abs(void), lvo2_idb_neg(void), lvo2_idb_add(void), lvo2_idb_sub(void);
extern void lvo2_idb_mul(void), lvo2_idb_div(void), lvo2_idb_floor(void), lvo2_idb_ceil(void);
extern void lvo2_idt_atan(void), lvo2_idt_sin(void), lvo2_idt_cos(void), lvo2_idt_tan(void), lvo2_idt_sincos(void);
extern void lvo2_idt_sinh(void), lvo2_idt_cosh(void), lvo2_idt_tanh(void), lvo2_idt_exp(void), lvo2_idt_log(void);
extern void lvo2_idt_pow(void), lvo2_idt_sqrt(void), lvo2_idt_tieee(void), lvo2_idt_fieee(void);
extern void lvo2_idt_asin(void), lvo2_idt_acos(void), lvo2_idt_log10(void);

extern void lvo2_gfx_allocbm(void), lvo2_gfx_freebm(void), lvo2_gfx_getbmattr(void), lvo2_gfx_initbm(void);
extern void lvo2_gfx_getcm(void), lvo2_gfx_freecm(void), lvo2_gfx_setrgb32(void), lvo2_gfx_setrgb4(void);
extern void lvo2_gfx_getrgb4(void), lvo2_gfx_loadrgb4(void), lvo2_gfx_obtbest(void), lvo2_gfx_relpen(void);
extern void lvo2_gfx_initrp(void), lvo2_gfx_setbpen(void), lvo2_gfx_setdrmd(void), lvo2_gfx_setfont(void);
extern void lvo2_gfx_move(void), lvo2_gfx_draw(void), lvo2_gfx_text(void), lvo2_gfx_textlen(void), lvo2_gfx_bestmode(void);
extern void lvo2_gfx_openmon(void), lvo2_gfx_closemon(void), lvo2_gfx_finddi(void), lvo2_gfx_nextdi(void);
extern void lvo2_gfx_getdid(void), lvo2_gfx_getvpmid(void), lvo2_gfx_modena(void);
extern void lvo2_gfx_asksoft(void), lvo2_gfx_setsoft(void), lvo2_gfx_addfont(void), lvo2_gfx_remfont(void);
extern void lvo2_gfx_textext(void), lvo2_gfx_textfit(void), lvo2_gfx_fontext(void), lvo2_gfx_extfont(void), lvo2_gfx_stripfnt(void);
extern void lvo2_gfx_bltbm(void), lvo2_gfx_writepx(void), lvo2_gfx_readpx(void), lvo2_gfx_bltbmrp(void);
extern void lvo2_gfx_clipblit(void), lvo2_gfx_getrgb32(void), lvo2_gfx_loadrgb32(void), lvo2_gfx_wrchunky(void);
extern void lvo2_cgx_iscyber(void), lvo2_cgx_bestid(void), lvo2_cgx_modereq(void), lvo2_cgx_alloclist(void), lvo2_cgx_freelist(void);
extern void lvo2_cgx_scale(void), lvo2_cgx_mapattr(void), lvo2_cgx_idattr(void), lvo2_cgx_readrgb(void), lvo2_cgx_writergb(void);
extern void lvo2_cgx_readpa(void), lvo2_cgx_writepa(void), lvo2_cgx_movepa(void), lvo2_cgx_invertpa(void), lvo2_cgx_fillpa(void);
extern void lvo2_cgx_cdraw(void), lvo2_cgx_vidctrl(void), lvo2_cgx_lockbm(void), lvo2_cgx_unlockbm(void), lvo2_cgx_unlockbmt(void);
extern void lvo2_cgx_extract(void), lvo2_cgx_writelut(void);
extern void lvo2_cgx_writepaa(void), lvo2_cgx_blttmpla(void), lvo2_cgx_procpa(void), lvo2_cgx_bltbma(void);
extern void lvo2_cgx_bltbmrpa(void), lvo2_cgx_scalepaa(void), lvo2_cgx_scalemrpa(void);
extern void lvo2_p96_allocbm(void), lvo2_p96_freebm(void), lvo2_p96_getbmattr(void), lvo2_p96_lockbm(void), lvo2_p96_unlockbm(void);
extern void lvo2_p96_bestid(void), lvo2_p96_reqid(void), lvo2_p96_alloclist(void), lvo2_p96_freelist(void), lvo2_p96_idattr(void);
extern void lvo2_p96_openscr(void), lvo2_p96_closescr(void), lvo2_p96_writepa(void), lvo2_p96_readpa(void), lvo2_p96_writepx(void);
extern void lvo2_p96_readpx(void), lvo2_p96_rectfill(void), lvo2_p96_writetc(void), lvo2_p96_readtc(void);
extern void lvo2_p96_pipopen(void), lvo2_p96_pipclose(void), lvo2_p96_pipset(void), lvo2_p96_pipget(void);
extern void lvo2_p96_pipgetmsg(void), lvo2_p96_piprepmsg(void), lvo2_p96_getrtg(void), lvo2_p96_getboard(void), lvo2_p96_encode(void);
extern void lvo2_ahi_alloc(void), lvo2_ahi_free(void), lvo2_ahi_ctrl(void), lvo2_ahi_setvol(void), lvo2_ahi_setfreq(void);
extern void lvo2_ahi_setsnd(void), lvo2_ahi_seteff(void), lvo2_ahi_loadsnd(void), lvo2_ahi_unloadsnd(void), lvo2_ahi_nextid(void);
extern void lvo2_ahi_getattrs(void), lvo2_ahi_bestid(void), lvo2_ahi_allocreq(void), lvo2_ahi_req(void), lvo2_ahi_freereq(void);
extern void lvo2_ahi_play(void), lvo2_ahi_framesz(void), lvo2_ahi_addmode(void), lvo2_ahi_remmode(void), lvo2_ahi_loadfile(void);
extern void lvo2_ahisub_alloc(void), lvo2_ahisub_free(void), lvo2_ahisub_dis(void), lvo2_ahisub_en(void), lvo2_ahisub_start(void);
extern void lvo2_ahisub_upd(void), lvo2_ahisub_stop(void), lvo2_ahisub_setvol(void), lvo2_ahisub_setfreq(void), lvo2_ahisub_setsnd(void);
extern void lvo2_ahisub_seteff(void), lvo2_ahisub_load(void), lvo2_ahisub_unload(void), lvo2_ahisub_getattr(void), lvo2_ahisub_hwctrl(void);
extern void lvo2_camd_lock(void), lvo2_camd_unlock(void), lvo2_camd_createmidi(void), lvo2_camd_delmidi(void);
extern void lvo2_camd_setmidi(void), lvo2_camd_getmidi(void), lvo2_camd_nextmidi(void), lvo2_camd_findmidi(void);
extern void lvo2_camd_flushmidi(void), lvo2_camd_addlink(void), lvo2_camd_remlink(void), lvo2_camd_setlink(void);
extern void lvo2_camd_getlink(void), lvo2_camd_nextcllk(void), lvo2_camd_nextmdlk(void), lvo2_camd_lkconn(void);
extern void lvo2_camd_nextcl(void), lvo2_camd_findcl(void), lvo2_camd_putmidi(void), lvo2_camd_getmidi_m(void);
extern void lvo2_camd_waitmidi(void), lvo2_camd_putsysex(void), lvo2_camd_getsysex(void), lvo2_camd_qsysex(void);
extern void lvo2_camd_skipsysex(void), lvo2_camd_geterr(void), lvo2_camd_msgtype(void), lvo2_camd_msglen(void);
extern void lvo2_camd_parsemidi(void), lvo2_camd_opendev(void), lvo2_camd_closedev(void), lvo2_camd_rethink(void);
extern void lvo2_camd_startnot(void), lvo2_camd_endnot(void);
extern void lvo2_scan_getprefs(void), lvo2_scan_setprefs(void), lvo2_scan_discover(void), lvo2_scan_acquire(void);
extern void lvo2_scan_cropscale(void), lvo2_scan_savefmt(void), lvo2_scan_savepdf(void), lvo2_scan_copyprn(void);
extern void lvo2_df_newfc(void), lvo2_df_dispfc(void), lvo2_df_scaled(void), lvo2_df_getctrl(void), lvo2_df_setctrl(void);
extern void lvo2_df_eopen(void), lvo2_df_eclose(void), lvo2_df_eset(void), lvo2_df_eobtain(void), lvo2_df_erelease(void);
extern void lvo2_df_openout(void), lvo2_df_closeout(void), lvo2_df_writefc(void), lvo2_df_charset(void);
extern void lvo2_bul_setinfo(void), lvo2_bul_obtain(void), lvo2_bul_release(void);
extern void lvo2_lay_dispose(void), lvo2_lay_del(void), lvo2_lay_upfront(void), lvo2_lay_behind(void);
extern void lvo2_lay_which(void), lvo2_lay_lockinfo(void), lvo2_lay_unlockinf(void);
extern void lvo2_int_lockpub(void), lvo2_int_unlockpub(void), lvo2_int_getdri(void), lvo2_int_freedri(void);
extern void lvo2_int_openscr_o(void), lvo2_int_openwin_o(void), lvo2_int_makeclass(void), lvo2_int_freeclass(void);
extern void lvo2_int_newobj(void), lvo2_int_dispobj(void), lvo2_int_setattrs(void), lvo2_int_getattr(void);
extern void lvo2_int_modidcmp(void), lvo2_int_setwt(void), lvo2_int_winfront(void), lvo2_int_winback(void);
extern void lvo2_int_actwin(void), lvo2_int_easyreq(void);
extern void lvo2_int_clrmenu(void), lvo2_int_curtime(void), lvo2_int_beep(void), lvo2_int_dblclk(void);
extern void lvo2_int_itemaddr(void), lvo2_int_offmenu(void), lvo2_int_movewin(void), lvo2_int_onmenu(void);
extern void lvo2_int_scrback(void), lvo2_int_scrfront(void), lvo2_int_setmenu(void), lvo2_int_sizewin(void);
extern void lvo2_int_winlim(void), lvo2_int_begref(void), lvo2_int_endref(void), lvo2_int_refwinf(void);
extern void lvo2_int_chgbox(void), lvo2_int_setgadattrs(void), lvo2_int_nextobj(void), lvo2_int_addclass(void);
extern void lvo2_int_resetmenu(void), lvo2_int_remclass(void);
extern void lvo2_mui_newobj(void), lvo2_mui_dispobj(void), lvo2_mui_req(void), lvo2_mui_allocasl(void);
extern void lvo2_mui_aslreq(void), lvo2_mui_freeasl(void), lvo2_mui_err(void), lvo2_mui_seterr(void);
extern void lvo2_mui_getclass(void), lvo2_mui_freeclass(void), lvo2_mui_reqidcmp(void), lvo2_mui_rejidcmp(void);
extern void lvo2_mui_redraw(void), lvo2_mui_createmcc(void), lvo2_mui_deletemcc(void), lvo2_mui_makeobj(void);
extern void lvo2_mui_layout(void), lvo2_mui_obtpen(void), lvo2_mui_relpen(void), lvo2_mui_addclip(void);
extern void lvo2_mui_remclip(void), lvo2_mui_addcliprgn(void), lvo2_mui_remcliprgn(void), lvo2_mui_begref(void);
extern void lvo2_mui_endref(void), lvo2_mui_show(void), lvo2_mui_hide(void), lvo2_mui_layoutobj(void), lvo2_mui_offset(void);
extern void lvo2_hm_getinfo(void), lvo2_hm_alloc(void), lvo2_hm_free(void), lvo2_hm_read(void);
extern void lvo2_hm_write(void), lvo2_hm_zero(void), lvo2_hm_selbank(void), lvo2_hm_curbank(void);
extern void lvo2_hm_bankcnt(void), lvo2_hm_winptr(void), lvo2_hm_createrad(void), lvo2_hm_removerad(void);
extern void lvo2_gt_creategad(void), lvo2_gt_freegads(void), lvo2_gt_setattrs(void);
extern void lvo2_gt_createmen(void), lvo2_gt_freemen(void), lvo2_gt_laymenus(void), lvo2_gt_bevel(void), lvo2_gt_freevi(void);
extern void lvo2_asl_req(void);
extern void lvo2_icon_getdo(void), lvo2_icon_getdonew(void), lvo2_icon_putdo(void), lvo2_icon_deldo(void);
extern void lvo2_icon_newdo(void), lvo2_icon_dupdo(void), lvo2_icon_findtt(void), lvo2_icon_matchtv(void);
extern void lvo2_iff_open(void), lvo2_iff_close(void), lvo2_iff_parse(void), lvo2_iff_push(void), lvo2_iff_pop(void);
extern void lvo2_iff_read(void), lvo2_iff_write(void), lvo2_iff_prop(void), lvo2_iff_findprop(void);
extern void lvo2_iff_stop(void), lvo2_iff_coll(void), lvo2_iff_findcoll(void);
extern void lvo2_iff_curchunk(void), lvo2_iff_parchunk(void), lvo2_iff_idtostr(void);
extern void lvo2_iff_goodid(void), lvo2_iff_goodtype(void), lvo2_iff_initdos(void), lvo2_iff_initclip(void);
extern void lvo2_iff_openclip(void), lvo2_iff_closeclip(void);
extern void lvo2_dt_release(void), lvo2_dt_newobj(void), lvo2_dt_dispose(void), lvo2_dt_getattrs(void);
extern void lvo2_cx_create(void), lvo2_cx_broker(void), lvo2_cx_attach(void), lvo2_cx_remove(void);
extern void lvo2_cx_delete(void), lvo2_cx_delall(void), lvo2_cx_activate(void), lvo2_cx_type(void);
extern void lvo2_cx_setflt(void), lvo2_cx_setfltix(void), lvo2_cx_matchix(void);
extern void lvo2_ag_lock(void), lvo2_ag_unlock(void), lvo2_ag_open(void), lvo2_ag_close(void), lvo2_ag_getstr(void);
extern void lvo2_km_setdef(void);
extern void lvo2_loc_tolower(void), lvo2_loc_toupper(void), lvo2_loc_getstr(void);
extern void lvo2_loc_isalnum(void), lvo2_loc_isalpha(void), lvo2_loc_isdigit(void), lvo2_loc_isspace(void);
extern void lvo2_loc_strncmp(void), lvo2_loc_opencat(void), lvo2_loc_closecat(void), lvo2_loc_getcatstr(void);
extern void lvo2_wb_rmicon(void), lvo2_wb_addwin(void), lvo2_wb_rmwin(void), lvo2_wb_addmenu(void), lvo2_wb_rmmenu(void), lvo2_wb_openobj(void);
extern void lvo2_cw_hsb2rgb(void), lvo2_cw_rgb2hsb(void);
extern void lvo2_exp_alloccd(void), lvo2_exp_addcd(void), lvo2_exp_findcd(void), lvo2_exp_freecd(void);
extern void lvo2_exp_makedos(void), lvo2_exp_adddos(void), lvo2_exp_getcb(void), lvo2_exp_setcb(void);
extern void lvo2_ll_readjoy(void), lvo2_ll_getlang(void), lvo2_ll_getkey(void), lvo2_ll_querykeys(void), lvo2_ll_elapsed(void), lvo2_ll_sysctrl(void);
extern void lvo2_nv_getcopy(void), lvo2_nv_free(void), lvo2_nv_store(void), lvo2_nv_del(void), lvo2_nv_info(void);
extern void lvo2_rt_lock(void), lvo2_rt_unlock(void), lvo2_rt_createpl(void), lvo2_rt_deletepl(void);
extern void lvo2_rt_setpl(void), lvo2_rt_setcond(void), lvo2_rt_nextcond(void), lvo2_rt_findcond(void), lvo2_rt_getpl(void);
extern void lvo2_trans_xlate(void);
extern void lvo2_tmr_addtime(void), lvo2_tmr_subtime(void), lvo2_tmr_cmptime(void), lvo2_tmr_readeclk(void), lvo2_tmr_getsystm(void);
extern void lvo2_con_rawkey(void);
extern void lvo2_bc_reset(void), lvo2_bc_read(void), lvo2_bc_write(void);
extern void lvo2_bm_obtain(void), lvo2_bm_release(void), lvo2_bm_read(void), lvo2_bm_write(void);
extern void lvo2_misc_alloc(void), lvo2_misc_free(void);
extern void lvo2_pot_alloc(void), lvo2_pot_free(void), lvo2_pot_write(void);
extern void lvo2_cia_add(void), lvo2_cia_rem(void), lvo2_cia_able(void), lvo2_cia_set(void);
extern void lvo2_dsk_alloc(void), lvo2_dsk_free(void), lvo2_dsk_get(void), lvo2_dsk_give(void), lvo2_dsk_getid(void), lvo2_dsk_readid(void);
extern void lvo2_crd_own(void), lvo2_crd_rel(void), lvo2_crd_map(void), lvo2_crd_xip(void);
extern void lvo2_bsd_waitsel(void), lvo2_bsd_setsigs(void), lvo2_bsd_dtablesz(void), lvo2_bsd_seterrp(void), lvo2_bsd_sbtags(void);
extern void lvo3_bsd_obtain(void), lvo3_bsd_release(void), lvo3_bsd_relcopy(void);
extern void lvo3_bsd_lnaof(void), lvo3_bsd_netof(void), lvo3_bsd_makeaddr(void), lvo3_bsd_inetnet(void);
extern void lvo3_bsd_ghba(void), lvo3_bsd_gnbyname(void), lvo3_bsd_gnbyaddr(void);
extern void lvo3_bsd_gsbyname(void), lvo3_bsd_gsbyport(void), lvo3_bsd_gpbyname(void), lvo3_bsd_gpbynum(void);
extern void lvo3_bsd_vsyslog(void), lvo3_bsd_dup2(void), lvo3_bsd_sendmsg(void), lvo3_bsd_recvmsg(void), lvo3_bsd_getevents(void);
extern void lvo3_bsd_bpf_open(void), lvo3_bsd_bpf_close(void), lvo3_bsd_bpf_read(void), lvo3_bsd_bpf_write(void);
extern void lvo3_bsd_bpf_nmask(void), lvo3_bsd_bpf_imask(void), lvo3_bsd_bpf_ioctl(void), lvo3_bsd_bpf_wait(void);
extern void lvo3_bsd_addroute(void), lvo3_bsd_delroute(void), lvo3_bsd_chgroute(void), lvo3_bsd_freeroute(void), lvo3_bsd_getroute(void);
extern void lvo3_bsd_addif(void), lvo3_bsd_cfgif(void), lvo3_bsd_reliflist(void), lvo3_bsd_obtiflist(void), lvo3_bsd_qryif(void);
extern void lvo3_bsd_craam(void), lvo3_bsd_delaam(void), lvo3_bsd_begincfg(void), lvo3_bsd_abortcfg(void);
extern void lvo3_bsd_addmon(void), lvo3_bsd_remmon(void), lvo3_bsd_getstats(void);
extern void lvo3_bsd_adddns(void), lvo3_bsd_remdns(void), lvo3_bsd_reldnslist(void), lvo3_bsd_obtdnslist(void);
extern void lvo3_bsd_setnetent(void), lvo3_bsd_endnetent(void), lvo3_bsd_getnetent(void);
extern void lvo3_bsd_setprotoent(void), lvo3_bsd_endprotoent(void), lvo3_bsd_getprotoent(void);
extern void lvo3_bsd_setservent(void), lvo3_bsd_endservent(void), lvo3_bsd_getservent(void);
extern void lvo3_bsd_inet_aton(void), lvo3_bsd_inet_ntop(void), lvo3_bsd_inet_pton(void), lvo3_bsd_inlocal(void), lvo3_bsd_incanfwd(void);
extern void lvo3_bsd_m_copym(void), lvo3_bsd_m_copyback(void), lvo3_bsd_m_copydata(void), lvo3_bsd_m_free(void), lvo3_bsd_m_freem(void);
extern void lvo3_bsd_m_get(void), lvo3_bsd_m_gethdr(void), lvo3_bsd_m_prepend(void), lvo3_bsd_m_cat(void), lvo3_bsd_m_adj(void), lvo3_bsd_m_pullup(void);
extern void lvo3_bsd_procissrv(void), lvo3_bsd_obtsrvsock(void), lvo3_bsd_getdefdom(void), lvo3_bsd_setdefdom(void);
extern void lvo3_bsd_obtrsdata(void), lvo3_bsd_relrsdata(void), lvo3_bsd_chgrsdata(void), lvo3_bsd_remif(void);
extern void lvo3_bsd_ghbn_r(void), lvo3_bsd_ghba_r(void);
extern void lvo3_bsd_ipf_open(void), lvo3_bsd_ipf_close(void), lvo3_bsd_ipf_ioctl(void), lvo3_bsd_ipf_lread(void);
extern void lvo3_bsd_ipf_lwait(void), lvo3_bsd_ipf_nmask(void), lvo3_bsd_ipf_imask(void);
extern void lvo3_bsd_freeai(void), lvo3_bsd_getai(void), lvo3_bsd_gaistr(void), lvo3_bsd_getni(void);
extern void lvo2_rxs_createarg(void), lvo2_rxs_deletearg(void), lvo2_rxs_lenarg(void);
extern void lvo2_rxs_createmsg(void), lvo2_rxs_deletemsg(void), lvo2_rxs_clearmsg(void), lvo2_rxs_fillmsg(void), lvo2_rxs_ismsg(void);
extern void lvo2_rxs_lockbase(void), lvo2_rxs_unlockbase(void);
extern int  arexx_try_dispatch_port_msg(struct MsgPort *mp, struct Message *msg);
extern void lvo2_rx_window(void), lvo2_rx_requester(void), lvo2_rx_layout(void), lvo2_rx_button(void);
extern void lvo2_rx_string(void), lvo2_rx_checkbox(void), lvo2_rx_chooser(void), lvo2_rx_listbrowser(void);
extern void lvo2_rx_integer(void), lvo2_rx_clicktab(void), lvo2_rx_scroller(void), lvo2_rx_slider(void);
extern void lvo2_rx_bevel(void), lvo2_rx_label(void), lvo2_rx_bitmap(void), lvo2_rx_penmap(void);
extern void lvo2_rx_fuelgauge(void), lvo2_rx_radiobutton(void), lvo2_rx_space(void), lvo2_rx_speedbar(void);
extern void lvo2_rx_getfile(void), lvo2_rx_getfont(void), lvo2_rx_getscreenmode(void), lvo2_rx_texteditor(void);
extern void lvo2_rx_glyph(void), lvo2_rx_arexx(void);
extern void lvo2_lay_actgad(void), lvo2_lay_flush(void), lvo2_lay_rethink(void), lvo2_lay_limits(void);
extern void lvo2_lay_pageclass(void), lvo2_lay_setpage(void), lvo2_lay_refpage(void);
extern void lvo2_ch_allocnode(void), lvo2_ch_freenode(void), lvo2_ch_setnode(void), lvo2_ch_getnode(void);
extern void lvo2_ch_show(void), lvo2_ch_hide(void);
extern void lvo2_ct_allocnode(void), lvo2_ct_freenode(void), lvo2_ct_setnode(void), lvo2_ct_getnode(void);
extern void lvo2_lb_allocnode(void), lvo2_lb_freenode(void), lvo2_lb_setnode(void), lvo2_lb_getnode(void);
extern void lvo2_lb_selall(void), lvo2_lb_showch(void), lvo2_lb_hidech(void), lvo2_lb_showall(void), lvo2_lb_hideall(void);
extern void lvo2_lb_freelist(void), lvo2_lb_alloccol(void), lvo2_lb_setcol(void), lvo2_lb_getcol(void), lvo2_lb_freecol(void), lvo2_lb_clrall(void);
extern void lvo2_rb_allocnode(void), lvo2_rb_freenode(void), lvo2_rb_setnode(void), lvo2_rb_getnode(void);
extern void lvo2_sb_allocnode(void), lvo2_sb_freenode(void), lvo2_sb_setnode(void), lvo2_sb_getnode(void);
extern void lvo2_te_hilite(void);

extern void lvo2_int_addgad(void), lvo2_int_clrptr(void), lvo2_int_closewb(void), lvo2_int_drawborder(void);
extern void lvo2_int_drawimage(void), lvo2_int_modprop(void), lvo2_int_offgad(void), lvo2_int_ongad(void);
extern void lvo2_int_openwb(void), lvo2_int_printitext(void), lvo2_int_refgads(void), lvo2_int_remgad(void);
extern void lvo2_int_repmouse(void), lvo2_int_setptr(void), lvo2_int_showtitle(void), lvo2_int_viewaddr(void);
extern void lvo2_int_vpaddr(void), lvo2_int_itlen(void), lvo2_int_wbback(void), lvo2_int_wbfront(void);
extern void lvo2_int_autoreq(void), lvo2_int_allocrem(void), lvo2_int_freerem(void), lvo2_int_lockibase(void);
extern void lvo2_int_unlockibase(void), lvo2_int_getscrdata(void), lvo2_int_refglist(void), lvo2_int_addglist(void);
extern void lvo2_int_remglist(void), lvo2_int_actgad(void), lvo2_int_newmodprop(void), lvo2_int_zipwin(void);
extern void lvo2_int_getdefpub(void), lvo2_int_buildez(void), lvo2_int_sysreqh(void), lvo2_int_drawimgst(void);
extern void lvo2_int_dogadmeth(void), lvo2_int_setwinptr(void);

extern void lvo2_gfx_cleareol(void), lvo2_gfx_clearscr(void), lvo2_gfx_drawell(void), lvo2_gfx_setrast(void);
extern void lvo2_gfx_areamove(void), lvo2_gfx_areadraw(void), lvo2_gfx_areaend(void), lvo2_gfx_initarea(void);
extern void lvo2_gfx_scrollrp(void), lvo2_gfx_waitbovp(void), lvo2_gfx_locklrom(void), lvo2_gfx_unlocklrom(void);
extern void lvo2_gfx_andrectrgn(void), lvo2_gfx_orrectrgn(void), lvo2_gfx_newrgn(void), lvo2_gfx_clrrectrgn(void);
extern void lvo2_gfx_clrrgn(void), lvo2_gfx_disprgn(void), lvo2_gfx_setrgb4cm(void), lvo2_gfx_eraserect(void);
extern void lvo2_gfx_getapen(void), lvo2_gfx_getbpen(void), lvo2_gfx_getdrmd(void), lvo2_gfx_getolpen(void);
extern void lvo2_gfx_setabpendrmd(void);

extern void lvo2_dos_devproc(void), lvo2_dos_vfwritef(void), lvo2_dos_setvbuf(void), lvo2_dos_exall(void);
extern void lvo2_dos_chgmode(void), lvo2_dos_getcontask(void), lvo2_dos_setcontask(void), lvo2_dos_getfstask(void);
extern void lvo2_dos_setfstask(void), lvo2_dos_getdevproc(void), lvo2_dos_freedevproc(void), lvo2_dos_readitem(void);
extern void lvo2_dos_startnot(void), lvo2_dos_endnot(void), lvo2_dos_exallend(void), lvo2_dos_setowner(void);

extern void lvo2_lay_cr_up(void), lvo2_lay_cr_bh(void), lvo2_lay_move(void), lvo2_lay_size(void);
extern void lvo2_lay_scroll(void), lvo2_lay_begupd(void), lvo2_lay_endupd(void), lvo2_lay_lock(void);
extern void lvo2_lay_unlock(void), lvo2_lay_lockall(void), lvo2_lay_unlockall(void), lvo2_lay_instclip(void);
extern void lvo2_lay_movesize(void);

extern void lvo2_icon_freefl(void), lvo2_icon_addfl(void), lvo2_icon_bumprev(void);
extern void lvo2_icon_gettag(void), lvo2_icon_puttag(void);

extern void lvo2_exec_initstruct(void), lvo2_exec_makelib(void), lvo2_exec_makefuncs(void);
extern void lvo2_exec_allocate(void), lvo2_exec_deallocate(void), lvo2_exec_allocabs(void);
extern void lvo2_exec_allocentry(void), lvo2_exec_freeentry(void);
extern void lvo2_exec_addtask(void), lvo2_exec_remtask(void);
extern void lvo2_exec_obtsemlist(void), lvo2_exec_relsemlist(void), lvo2_exec_stackswap(void);

extern void lvo2_dos_exit(void), lvo2_dos_createproc(void), lvo2_dos_waitforchar(void), lvo2_dos_allocobj(void), lvo2_dos_freeobj(void);
extern void lvo2_dos_duplkfh(void), lvo2_dos_openfromlk(void), lvo2_dos_parentfh(void), lvo2_dos_namefromfh(void);
extern void lvo2_dos_splitname(void), lvo2_dos_setmode(void), lvo2_dos_readlink(void), lvo2_dos_makelink(void);
extern void lvo2_dos_setfilesize(void), lvo2_dos_errorrep(void), lvo2_dos_cli(void), lvo2_dos_createnewproc(void);
extern void lvo2_dos_runcmd(void), lvo2_dos_getargstr(void), lvo2_dos_setargstr(void);
extern void lvo2_dos_findcliproc(void), lvo2_dos_maxcli(void), lvo2_dos_setcurdirname(void), lvo2_dos_getcurdirname(void);
extern void lvo2_dos_setprogname(void), lvo2_dos_getprogname(void), lvo2_dos_setprompt(void), lvo2_dos_getprompt(void);
extern void lvo2_dos_setprogdir(void), lvo2_dos_getprogdir(void), lvo2_dos_assignlate(void);
extern void lvo2_dos_lockdl(void), lvo2_dos_unlockdl(void), lvo2_dos_attlockdl(void);
extern void lvo2_dos_finddose(void), lvo2_dos_nextdose(void), lvo2_dos_makedose(void), lvo2_dos_freedose(void);
extern void lvo2_dos_isfs(void), lvo2_dos_relabel(void), lvo2_dos_inhibit(void), lvo2_dos_addbufs(void);
extern void lvo2_dos_newloadseg(void), lvo2_dos_checksig(void), lvo2_dos_samedev(void);
extern void lvo2_dos_getcurdir(void), lvo2_dos_puterrstr(void), lvo2_dos_errout(void), lvo2_dos_selerr(void);

extern void lvo2_util_alloctags(void), lvo2_util_clonetags(void), lvo2_util_freetags(void);
extern void lvo2_util_packstruct(void), lvo2_util_unpackstruct(void), lvo2_util_attremno(void);
extern void lvo2_km_maprawkey(void), lvo2_km_mapansi(void);
extern void lvo2_asl_allocfr(void), lvo2_asl_freefr(void), lvo2_asl_reqfile(void);
extern void lvo2_gfx_blttmpl(void), lvo2_gfx_waitblit(void), lvo2_gfx_waittof(void);
extern void lvo2_gfx_bltclear(void), lvo2_gfx_bltpat(void), lvo2_gfx_polydraw(void);
extern void lvo2_gfx_ownblit(void), lvo2_gfx_disownblit(void), lvo2_gfx_allocrast(void), lvo2_gfx_freerast(void);
extern void lvo2_gfx_rdpxline8(void), lvo2_gfx_wrpxline8(void), lvo2_gfx_rdpxarr8(void), lvo2_gfx_wrpxarr8(void);
extern void lvo2_gfx_obtpen(void);
extern void lvo2_gt_layitems(void), lvo2_gt_getimsg(void), lvo2_gt_repimsg(void);
extern void lvo2_gt_refwin(void), lvo2_gt_begref(void), lvo2_gt_endref(void);
extern void lvo2_gt_fltimsg(void), lvo2_gt_postimsg(void), lvo2_gt_getattrs(void);
extern void lvo2_loc_fmtdate(void), lvo2_loc_iscntrl(void), lvo2_loc_isgraph(void);
extern void lvo2_loc_islower(void), lvo2_loc_isprint(void), lvo2_loc_ispunct(void);
extern void lvo2_loc_isupper(void), lvo2_loc_isxdigit(void);
extern void lvo2_iff_readrec(void), lvo2_iff_writerec(void), lvo2_iff_props(void), lvo2_iff_stops(void), lvo2_iff_colls(void);
extern void lvo2_iff_initiff(void);
extern void lvo2_icon_putdef(void), lvo2_icon_ctrl(void);
extern void lvo2_wb_update(void), lvo2_wb_info(void), lvo2_wb_closeobj(void), lvo2_wb_ctrl(void);
extern void lvo2_dt_setattrs(void), lvo2_dt_addobj(void), lvo2_dt_refobj(void), lvo2_dt_domethod(void), lvo2_dt_remobj(void);
extern void lvo2_ag_openasync(void), lvo2_ag_sig(void), lvo2_ag_getmsg(void), lvo2_ag_repmsg(void), lvo2_ag_sendcmd(void);
extern void lvo2_inp_peekqual(void);

extern void lvo2_rtq_alloc(void), lvo2_rtq_free(void), lvo2_rtq_freebuf(void), lvo2_rtq_chgattr(void);
extern void lvo2_rtq_filereq(void), lvo2_rtq_freefl(void), lvo2_rtq_ezreq(void), lvo2_rtq_getstr(void);
extern void lvo2_rtq_getlong(void), lvo2_rtq_fontreq(void), lvo2_rtq_palreq(void), lvo2_rtq_smreq(void);
extern void lvo2_url_open(void), lvo2_url_getprefs(void), lvo2_url_freeprefs(void), lvo2_url_setprefs(void), lvo2_url_launchprefs(void);
extern void lvo2_res_open(void), lvo2_res_close(void), lvo2_res_newobj(void), lvo2_res_dispobj(void);
extern void lvo2_res_newgrp(void), lvo2_res_dispgrp(void), lvo2_res_getarr(void);

/* OS 3.2 Complete NDK 3.2R4 LVO trampolines */
extern void lvo2_util_vsnprintf(void), lvo2_util_strncpy(void), lvo2_util_strncat(void);
extern void lvo2_util_sdivmod64(void), lvo2_util_udivmod64(void);
extern void lvo2_exec_supervisor(void), lvo2_exec_setsr(void), lvo2_exec_getcc(void);
extern void lvo2_exec_initcode(void), lvo2_exec_alert(void), lvo2_exec_debug(void);
extern void lvo2_exec_superstate(void), lvo2_exec_userstate(void), lvo2_exec_setintvec(void);
extern void lvo2_exec_addintsrv(void), lvo2_exec_remintsrv(void), lvo2_exec_cause(void);
extern void lvo2_exec_setexcept(void), lvo2_exec_alloctrap(void), lvo2_exec_freetrap(void);
extern void lvo2_exec_procure(void), lvo2_exec_vacate(void), lvo2_exec_sumkick(void);
extern void lvo2_exec_addmemlist(void), lvo2_exec_coldreboot(void);
extern void lvo2_exec_cachepre(void), lvo2_exec_cachepost(void);
extern void lvo2_exec_addmemh(void), lvo2_exec_remmemh(void), lvo2_exec_obtqvec(void);
extern void lvo2_dos_dopkt(void), lvo2_dos_sendpkt(void), lvo2_dos_waitpkt(void);
extern void lvo2_dos_replypkt(void), lvo2_dos_abortpkt(void);
extern void lvo2_dos_lockrec(void), lvo2_dos_lockrecs(void), lvo2_dos_unlockrec(void), lvo2_dos_unlockrecs(void);
extern void lvo2_dos_remdose(void), lvo2_dos_adddose(void), lvo2_dos_format(void);
extern void lvo2_dos_intloadseg(void), lvo2_dos_intunloadseg(void);
extern void lvo2_dos_addseg(void), lvo2_dos_findseg(void), lvo2_dos_remseg(void);
extern void lvo2_dos_cliinitnew(void), lvo2_dos_cliinitrun(void), lvo2_dos_volreqhook(void);
extern void lvo2_dos_doshellmeth(void), lvo2_dos_scanstack(void);
extern void lvo2_gfx_addbob(void), lvo2_gfx_addvsprite(void), lvo2_gfx_docollision(void);
extern void lvo2_gfx_drawglist(void), lvo2_gfx_initgels(void), lvo2_gfx_initmasks(void);
extern void lvo2_gfx_remibob(void), lvo2_gfx_remvsprite(void), lvo2_gfx_setcoll(void);
extern void lvo2_gfx_sortglist(void), lvo2_gfx_addanimob(void), lvo2_gfx_animate(void);
extern void lvo2_gfx_getgbuff(void), lvo2_gfx_initgmasks(void), lvo2_gfx_areaell(void);
extern void lvo2_gfx_initvport(void), lvo2_gfx_mrgcop(void), lvo2_gfx_makevport(void);
extern void lvo2_gfx_loadview(void), lvo2_gfx_qblit(void), lvo2_gfx_qbsblit(void);
extern void lvo2_gfx_flood(void), lvo2_gfx_initview(void), lvo2_gfx_cbump(void);
extern void lvo2_gfx_cmove(void), lvo2_gfx_cwait(void), lvo2_gfx_vbeampos(void);
extern void lvo2_gfx_getsprite(void), lvo2_gfx_freesprite(void), lvo2_gfx_chgsprite(void), lvo2_gfx_movsprite(void);
extern void lvo2_gfx_syncsbm(void), lvo2_gfx_copysbm(void), lvo2_gfx_inittmpras(void), lvo2_gfx_askfont(void);
extern void lvo2_gfx_freevpcl(void), lvo2_gfx_freecopl(void), lvo2_gfx_xorrectrgn(void), lvo2_gfx_freecprl(void);
extern void lvo2_gfx_scrollvp(void), lvo2_gfx_ucopinit(void), lvo2_gfx_freegbuff(void);
extern void lvo2_gfx_orrgnrgn(void), lvo2_gfx_xorrgnrgn(void), lvo2_gfx_andrgnrgn(void);
extern void lvo2_gfx_bltmaskrp(void), lvo2_gfx_attlocklrom(void);
extern void lvo2_gfx_gfxnew(void), lvo2_gfx_gfxfree(void), lvo2_gfx_gfxassoc(void);
extern void lvo2_gfx_bmscale(void), lvo2_gfx_scalerdiv(void), lvo2_gfx_gfxlookup(void);
extern void lvo2_gfx_vidctrl(void), lvo2_gfx_weightam(void), lvo2_gfx_calcivg(void);
extern void lvo2_gfx_attpalex(void), lvo2_gfx_setchiprev(void), lvo2_gfx_getextspr(void);
extern void lvo2_gfx_coercemode(void), lvo2_gfx_chgvpbm(void), lvo2_gfx_allocdbuf(void), lvo2_gfx_freedbuf(void);
extern void lvo2_gfx_setolpen(void), lvo2_gfx_setwritemsk(void), lvo2_gfx_setmaxpen(void), lvo2_gfx_setrgb32cm(void);
extern void lvo2_gfx_scrollrpbf(void), lvo2_gfx_findcolor(void), lvo2_gfx_allocsprdata(void);
extern void lvo2_gfx_chgextspr(void), lvo2_gfx_freesprdata(void), lvo2_gfx_setrpattrs(void), lvo2_gfx_getrpattrs(void);
extern void lvo2_lay_init(void), lvo2_lay_swapbits(void), lvo2_lay_fatten(void), lvo2_lay_thin(void);
extern void lvo2_lay_moveinfront(void), lvo2_lay_cruphook(void), lvo2_lay_crbhhook(void);
extern void lvo2_lay_insthook(void), lvo2_lay_instlihook(void), lvo2_lay_sortcr(void), lvo2_lay_dohookcr(void);
extern void lvo2_lay_occluded(void), lvo2_lay_hide(void), lvo2_lay_show(void), lvo2_lay_setbounds(void);
extern void lvo2_int_openint(void), lvo2_int_intuition(void), lvo2_int_clrdmreq(void), lvo2_int_dispalert(void);
extern void lvo2_int_endreq(void), lvo2_int_getdefprefs(void), lvo2_int_getprefs(void), lvo2_int_initreq(void);
extern void lvo2_int_movescr(void), lvo2_int_request(void), lvo2_int_setdmreq(void), lvo2_int_setprefs(void);
extern void lvo2_int_buildsysreq(void), lvo2_int_freesysreq(void), lvo2_int_makescr(void);
extern void lvo2_int_remakedisp(void), lvo2_int_rethinkdisp(void), lvo2_int_alohawb(void);
extern void lvo2_int_queryoscan(void), lvo2_int_movwinfront(void), lvo2_int_setedithook(void), lvo2_int_setmouseq(void);
extern void lvo2_int_lockpublist(void), lvo2_int_unlkpublist(void), lvo2_int_nextpubscr(void);
extern void lvo2_int_setdefpub(void), lvo2_int_setpubmodes(void), lvo2_int_pubscrstat(void);
extern void lvo2_int_obtgirp(void), lvo2_int_relgirp(void), lvo2_int_gadmouse(void);
extern void lvo2_int_ptinimage(void), lvo2_int_eraseimage(void), lvo2_int_allocscrbuf(void);
extern void lvo2_int_freescrbuf(void), lvo2_int_chgscrbuf(void), lvo2_int_scrdepth(void), lvo2_int_scrpos(void);
extern void lvo2_int_scrollwinr(void), lvo2_int_lendmenus(void), lvo2_int_timedalert(void);
extern void lvo2_int_helpctrl(void), lvo2_int_showwin(void), lvo2_int_hidewin(void), lvo2_int_intctrl(void);
extern void lvo2_ag_setctx(void), lvo2_ag_sendctx(void), lvo2_ag_setattrs(void), lvo2_ag_getattr(void);
extern void lvo2_ag_loadxref(void), lvo2_ag_expungexref(void), lvo2_ag_addhost(void), lvo2_ag_remhost(void);
extern void lvo2_asl_abort(void), lvo2_asl_activate(void);
extern void lvo2_cx_objerr(void), lvo2_cx_clrobjerr(void), lvo2_cx_setpri(void), lvo2_cx_enq(void), lvo2_cx_ins(void);
extern void lvo2_cx_setxlate(void), lvo2_cx_msgtype(void), lvo2_cx_msgdata(void), lvo2_cx_msgid(void);
extern void lvo2_cx_divert(void), lvo2_cx_route(void), lvo2_cx_disposemsg(void), lvo2_cx_invkeymap(void), lvo2_cx_addievents(void);
extern void lvo2_cx_copybrokers(void), lvo2_cx_freebrokers(void), lvo2_cx_brokercmd(void);
extern void lvo2_dt_asynclayout(void), lvo2_dt_getmethods(void), lvo2_dt_gettrigmeth(void), lvo2_dt_print(void);
extern void lvo2_dt_getstr(void), lvo2_dt_findmeth(void), lvo2_dt_findtrig(void), lvo2_dt_copymeth(void);
extern void lvo2_dt_copytrig(void), lvo2_dt_freemeth(void), lvo2_dt_trigflags(void), lvo2_dt_save(void), lvo2_dt_startdrag(void);
extern void lvo2_dtc_obtain(void);
extern void lvo2_df_writehdr(void), lvo2_gt_setdesfont(void), lvo2_gt_scalegad(void);
extern void lvo2_icon_freealloc(void), lvo2_icon_freefree(void), lvo2_icon_drawstate(void);
extern void lvo2_icon_getrect(void), lvo2_icon_layout(void), lvo2_icon_chselcol(void), lvo2_icon_bumprevlen(void);
extern void lvo2_iff_entryh(void), lvo2_iff_exith(void), lvo2_iff_stoponexit(void), lvo2_iff_findpropctx(void);
extern void lvo2_iff_alloclocal(void), lvo2_iff_localdata(void), lvo2_iff_setpurge(void), lvo2_iff_freelocal(void);
extern void lvo2_iff_findlocal(void), lvo2_iff_storelocal(void), lvo2_iff_storeinctx(void);
extern void lvo2_loc_fmtstr(void), lvo2_loc_parsedate(void), lvo2_loc_strconv(void);
extern void lvo2_wb_adddz(void), lvo2_wb_remdz(void), lvo2_wb_chgsel(void), lvo2_wb_makevis(void), lvo2_wb_whichobj(void);
extern void lvo2_rxs_crhost(void), lvo2_rxs_delhost(void), lvo2_rxs_getvar(void), lvo2_rxs_setvar(void);
extern void lvo2_rxs_launch(void), lvo2_rxs_freemsg(void), lvo2_rxs_getbuf(void);
extern void lvo2_exp_addboot(void), lvo2_exp_allocbm(void), lvo2_exp_allocexp(void), lvo2_exp_cfgboard(void);
extern void lvo2_exp_cfgchain(void), lvo2_exp_freebm(void), lvo2_exp_freeexp(void), lvo2_exp_rdbyte(void);
extern void lvo2_exp_rdrom(void), lvo2_exp_remcd(void), lvo2_exp_wrbyte(void), lvo2_exp_obtbind(void), lvo2_exp_relbind(void);
extern void lvo2_ll_addkbint(void), lvo2_ll_remkbint(void), lvo2_ll_addtmrint(void), lvo2_ll_remtmrint(void);
extern void lvo2_ll_stoptmrint(void), lvo2_ll_strttmrint(void), lvo2_ll_addvbint(void), lvo2_ll_remvbint(void), lvo2_ll_setjoyattrs(void);
extern void lvo2_nv_getlist(void), lvo2_nv_setprot(void), lvo2_rt_extsync(void), lvo2_con_cdinh(void);
extern void lvo2_rd_killrad0(void), lvo2_rd_killrad(void);
extern void lvo2_crd_begacc(void), lvo2_crd_endacc(void), lvo2_crd_rdstat(void), lvo2_crd_rstrem(void);
extern void lvo2_crd_miscctrl(void), lvo2_crd_accspeed(void), lvo2_crd_progv(void), lvo2_crd_rstcard(void);
extern void lvo2_crd_copytuple(void), lvo2_crd_devtuple(void), lvo2_crd_forcechg(void), lvo2_crd_chgcnt(void), lvo2_crd_iface(void);
extern void lvo2_tf_start(void), lvo2_tf_stop(void), lvo2_tf_insert(void), lvo2_tf_eject(void);
extern void lvo2_tf_getdata(void), lvo2_tf_freedata(void), lvo2_tf_chgunit(void), lvo2_tf_examsize(void);
extern void lvo2_rx_datebrowser(void), lvo2_db_weekday(void), lvo2_db_monthdays(void), lvo2_db_leapyear(void);
extern void lvo2_rx_virtual(void), lvo2_vt_refresh(void), lvo2_vt_rethink(void);
extern void lvo2_rx_drawlist(void), lvo2_rx_getcolor(void), lvo2_rx_palette(void), lvo2_rx_sketchboard(void);
extern void lvo2_rx_page(void), lvo2_rx_colorwheel(void), lvo2_rx_gradslider(void), lvo2_rx_tapedeck(void);
extern void lvo2_rx_tabs(void), lvo2_rx_listview(void), lvo2_rx_led(void);
extern void lvo2_cpu_cputype(void), lvo2_cpu_fputype(void), lvo2_cpu_mmutype(void), lvo2_cpu_setfpue(void), lvo2_cpu_fpuctrl(void);
extern void lvo2_mmu_allocaligned(void), lvo2_mmu_getmap(void), lvo2_mmu_relmap(void), lvo2_mmu_getpgsz(void), lvo2_mmu_gettype(void);
extern void lvo2_mmu_lockctx(void), lvo2_mmu_unlkctx(void), lvo2_mmu_setprops(void), lvo2_mmu_getprops(void), lvo2_mmu_rebuild(void);
extern void lvo2_mmu_crctx(void), lvo2_mmu_delctx(void), lvo2_mmu_allocline(void), lvo2_mmu_physloc(void);
extern void lvo2_mmu_superctx(void), lvo2_mmu_defctx(void), lvo2_mmu_curctx(void);

extern struct FileSysResource *sys_get_filesysres(void);
extern void *k68_call_lib_init(void *fn, uint32_t d0_arg, void *a0_arg, void *a6_base);
extern void *k68_call_lib_lvo(void *lib_base, int32_t lvo_off, uint32_t d0_arg, uint32_t d1_arg, void *a1_arg);

#ifdef __m68k__
_Static_assert(offsetof(struct ExecBase, ThisTask) == 276, "ExecBase.ThisTask != 276");
_Static_assert(offsetof(struct ExecBase, AttnFlags) == 296, "ExecBase.AttnFlags != 296");
_Static_assert(offsetof(struct ExecBase, LibList) == 378, "ExecBase.LibList != 378");
_Static_assert(offsetof(struct ExecBase, VBlankFrequency) == 530, "ExecBase.VBlankFrequency != 530");
_Static_assert(offsetof(struct ExecBase, ex_EClockFrequency) == 568, "ExecBase.ex_EClockFrequency != 568");
_Static_assert(sizeof(struct Task) == 92, "sizeof(Task) != 92");
_Static_assert(sizeof(struct MsgPort) == 34, "sizeof(MsgPort) != 34");
_Static_assert(offsetof(struct Process, pr_MsgPort) == 92, "Process.pr_MsgPort != 92");
_Static_assert(offsetof(struct Process, pr_CLI) == 172, "Process.pr_CLI != 172");
_Static_assert(sizeof(struct Process) == 228, "sizeof(Process) != 228");
#endif

struct ExecBase *g_sysbase = NULL;
static _Alignas(4) struct Process g_root_proc;
static _Alignas(4) struct CommandLineInterface g_root_cli;
static _Alignas(4) uint32_t g_cli_setname_w[16];
static _Alignas(4) uint32_t g_cli_cmdname_w[16];
static _Alignas(4) uint32_t g_cli_prompt_w[16];

struct Process *exec_root_process(void) { return &g_root_proc; }

#define MAX_RESIDENTS 128
static struct Resident g_residents[MAX_RESIDENTS];
static int g_resident_cnt = 0;

/* ==================== Exec Lists ==================== */

void exec_new_list(struct List *l, UBYTE type) {
    l->lh_Head = (struct Node *)&l->lh_Tail;
    l->lh_Tail = NULL;
    l->lh_TailPred = (struct Node *)&l->lh_Head;
    l->lh_Type = type;
    l->l_pad = 0;
}

void exec_new_minlist(struct MinList *ml) {
    if (!ml) return;
    ml->mlh_Head = (struct MinNode *)&ml->mlh_Tail;
    ml->mlh_Tail = NULL;
    ml->mlh_TailPred = (struct MinNode *)&ml->mlh_Head;
}

void exec_add_tail(struct List *l, struct Node *n) {
    if (!l || !n) return;
    struct Node *pred = l->lh_TailPred;
    n->ln_Succ = (struct Node *)&l->lh_Tail;
    n->ln_Pred = pred;
    pred->ln_Succ = n;
    l->lh_TailPred = n;
}

void exec_add_head(struct List *l, struct Node *n) {
    if (!l || !n) return;
    struct Node *succ = l->lh_Head;
    n->ln_Succ = succ;
    n->ln_Pred = (struct Node *)&l->lh_Head;
    succ->ln_Pred = n;
    l->lh_Head = n;
}

void exec_insert_node(struct List *l, struct Node *n, struct Node *pred) {
    if (!l || !n) return;
    if (!pred) { exec_add_head(l, n); return; }
    n->ln_Succ = pred->ln_Succ;
    n->ln_Pred = pred;
    if (pred->ln_Succ) pred->ln_Succ->ln_Pred = n;
    pred->ln_Succ = n;
}

void exec_remove(struct Node *n) {
    if (n && n->ln_Pred && n->ln_Succ) {
        n->ln_Pred->ln_Succ = n->ln_Succ;
        n->ln_Succ->ln_Pred = n->ln_Pred;
    }
}

struct Node *exec_rem_head(struct List *l) {
    if (!l || !l->lh_Head || !l->lh_Head->ln_Succ) return NULL;
    struct Node *n = l->lh_Head;
    exec_remove(n);
    return n;
}

struct Node *exec_rem_tail(struct List *l) {
    if (!l || !l->lh_TailPred || !l->lh_TailPred->ln_Pred) return NULL;
    struct Node *n = l->lh_TailPred;
    exec_remove(n);
    return n;
}

void exec_enqueue_node(struct List *l, struct Node *n) {
    if (!l || !n) return;
    struct Node *pred = (struct Node *)&l->lh_Head;
    for (struct Node *c = l->lh_Head; c && c->ln_Succ; c = c->ln_Succ) {
        if (c->ln_Pri < n->ln_Pri) break;
        pred = c;
    }
    exec_insert_node(l, n, pred);
}

struct Node *exec_find_name(struct List *l, const char *name) {
    if (!l || !name) return NULL;
    for (struct Node *n = l->lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
        if (n->ln_Name && k68_stricmp(n->ln_Name, name) == 0) return n;
    }
    return NULL;
}

/* ==================== Cooperative Exec Task Scheduler ==================== */
#define EXEC_MAX_TASKS 32
enum {
    SCHED_UNUSED  = 0,
    SCHED_READY   = 1,
    SCHED_RUNNING = 2,
    SCHED_WAITING = 3,
    SCHED_ZOMBIE  = 4
};

typedef struct exec_sched_slot {
    struct Task    *task;
    uint32_t        sp;
    uint8_t        *owned_stk;
    uint32_t        owned_stk_sz;
    struct Task    *owned_task;
    uint32_t       *owned_segarr;
    BPTR            unload_seg;
    uint8_t         state;
    uint8_t         is_root;
    uint8_t         is_kthread;
    BYTE            saved_tdnest;
    BYTE            saved_idnest;
    UWORD           saved_ipl;
    ULONG           wait_mask;
    struct MsgPort *wait_port;
    char            cwd[192];
    LONG            ioerr;
    char            argbuf[128];
} exec_sched_slot_t;

static exec_sched_slot_t g_sched[EXEC_MAX_TASKS];
static int g_cur_slot = 0;
static int g_sched_inited = 0;

static void exec_sched_ensure_root(void) {
    if (g_sched_inited) return;
    k68_memset(g_sched, 0, sizeof(g_sched));
    g_sched[0].task = &g_root_proc.pr_Task;
    g_sched[0].state = SCHED_RUNNING;
    g_sched[0].is_root = 1;
    g_sched[0].saved_tdnest = -1;
    g_sched[0].saved_idnest = -1;
    g_sched[0].saved_ipl = 0;
    g_cur_slot = 0;
    g_sched_inited = 1;
}

static void exec_sched_reap_zombies(int cur_idx) {
    for (int i = 1; i < EXEC_MAX_TASKS; i++) {
        if (i == cur_idx || g_sched[i].state != SCHED_ZOMBIE) continue;
        exec_sched_slot_t *s = &g_sched[i];
        if (s->task && s->task->tc_Node.ln_Succ && s->task->tc_Node.ln_Pred) {
            exec_remove(&s->task->tc_Node);
        }
        if (s->owned_stk && s->owned_stk_sz) {
            exec_free_mem(s->owned_stk, s->owned_stk_sz);
        }
        if (s->owned_task) {
            exec_free_mem(s->owned_task, (ULONG)sizeof(struct Task));
        }
        if (s->owned_segarr) {
            exec_free_mem(s->owned_segarr, 16U);
        }
        if (s->unload_seg) {
            dos_UnLoadSeg(s->unload_seg);
        }
        k68_memset(s, 0, sizeof(*s));
    }
}

static void exec_sched_wake_check(void) {
    for (int i = 0; i < EXEC_MAX_TASKS; i++) {
        exec_sched_slot_t *s = &g_sched[i];
        if (s->state != SCHED_WAITING || !s->task) continue;
        if (s->wait_mask && (s->task->tc_SigRecvd & s->wait_mask)) {
            s->state = SCHED_READY;
        } else if (s->wait_port &&
                   s->wait_port->mp_MsgList.lh_Head &&
                   s->wait_port->mp_MsgList.lh_Head->ln_Succ) {
            s->state = SCHED_READY;
        }
    }
}

static int exec_sched_pick_next(int cur_idx) {
    exec_sched_wake_check();
    int best = -1;
    int best_pri = -129;
    for (int step = 1; step < EXEC_MAX_TASKS; step++) {
        int i = (cur_idx + step) % EXEC_MAX_TASKS;
        if (g_sched[i].state != SCHED_READY || !g_sched[i].task) continue;
        int pri = (int)g_sched[i].task->tc_Node.ln_Pri;
        if (best < 0 || pri > best_pri) {
            best = i;
            best_pri = pri;
        }
    }
    return best;
}

static void exec_sched_switch_to(int next_idx) {
    if (next_idx < 0 || next_idx >= EXEC_MAX_TASKS || next_idx == g_cur_slot) return;
    int old = g_cur_slot;
    g_sched[old].saved_tdnest = g_sysbase->TDNestCnt;
    g_sched[old].saved_idnest = g_sysbase->IDNestCnt;
    dos_task_ctx_save(g_sched[old].cwd, sizeof(g_sched[old].cwd), &g_sched[old].ioerr);
    g_cur_slot = next_idx;
    g_sched[next_idx].state = SCHED_RUNNING;
    g_sysbase->ThisTask = g_sched[next_idx].task;
    g_sysbase->TDNestCnt = g_sched[next_idx].saved_tdnest;
    g_sysbase->IDNestCnt = g_sched[next_idx].saved_idnest;
#ifdef __m68k__
    {
        uint16_t sr = 0;
        __asm__ volatile("move.w %%sr, %0" : "=d"(sr));
        uint16_t target_ipl = (g_sysbase->IDNestCnt >= 0) ? 0x0700U : (uint16_t)(g_sched[next_idx].saved_ipl & 0x0700U);
        sr = (uint16_t)((sr & ~0x0700U) | target_ipl);
        __asm__ volatile("move.w %0, %%sr" :: "d"(sr) : "cc");
    }
#endif
    dos_task_ctx_restore(g_sched[next_idx].cwd, g_sched[next_idx].ioerr);
    k68_task_switch_asm(&g_sched[old].sp, g_sched[next_idx].sp);
    exec_sched_reap_zombies(g_cur_slot);
}

int exec_has_other_tasks(void) {
    exec_sched_ensure_root();
    for (int i = 0; i < EXEC_MAX_TASKS; i++) {
        if (i == g_cur_slot) continue;
        if (g_sched[i].state == SCHED_READY || g_sched[i].state == SCHED_WAITING) return 1;
    }
    return 0;
}

int exec_is_root_task(void) {
    exec_sched_ensure_root();
    return (g_cur_slot == 0 || g_sched[g_cur_slot].is_root) ? 1 : 0;
}

int exec_yield(void) {
    exec_sched_ensure_root();
    if (!g_sysbase || g_sysbase->TDNestCnt >= 0 || g_sysbase->IDNestCnt >= 0) return 0;
    int next = exec_sched_pick_next(g_cur_slot);
    if (next < 0) return 0;
    g_sched[g_cur_slot].state = SCHED_READY;
    exec_sched_switch_to(next);
    return 1;
}

int exec_yield_any(void) {
    static int g_rr_cursor = 0;
    exec_sched_ensure_root();
    if (!g_sysbase || g_sysbase->TDNestCnt >= 0 || g_sysbase->IDNestCnt >= 0) return 0;
    exec_sched_wake_check();
    int next = -1;
    for (int step = 1; step <= EXEC_MAX_TASKS; step++) {
        int i = (g_rr_cursor + step) % EXEC_MAX_TASKS;
        if (i == g_cur_slot) continue;
        if (g_sched[i].state == SCHED_READY && g_sched[i].task) {
            next = i;
            break;
        }
    }
    if (next < 0) return 0;
    g_rr_cursor = next;
    g_sched[g_cur_slot].state = SCHED_READY;
    exec_sched_switch_to(next);
    return 1;
}

void exec_coop_yield_if_due(uint32_t quantum_ms) {
    static uint32_t s_cnt = 0U;
    static uint32_t s_last_ms = 0U;
    if ((++s_cnt & 63U) != 0U) return;
    if (!g_sched_inited || !g_sysbase || g_sysbase->TDNestCnt >= 0 || g_sysbase->IDNestCnt >= 0) return;
    if (!exec_has_other_tasks()) return;
    uint32_t now = pv_r32(KPV_RTC_BASE + 0x08);
    if ((uint32_t)(now - s_last_ms) >= quantum_ms) {
        s_last_ms = now;
        (void)exec_yield();
    }
}

extern void k68_kthread_trampoline(void);

struct Task *exec_spawn_kernel_task(const char *name, BYTE pri, uint32_t stack_sz,
                                    void (*entry_fn)(void *arg), void *arg) {
    if (!entry_fn) return NULL;
    if (stack_sz < 16384U) stack_sz = 16384U;
    exec_sched_ensure_root();
    exec_sched_reap_zombies(g_cur_slot);
    int idx = -1;
    for (int i = 1; i < EXEC_MAX_TASKS; i++) {
        if (g_sched[i].state == SCHED_UNUSED) { idx = i; break; }
    }
    if (idx < 0) return NULL;
    struct Task *t = (struct Task *)exec_alloc_mem((ULONG)sizeof(struct Task), MEMF_PUBLIC | MEMF_CLEAR);
    if (!t) return NULL;
    uint8_t *stk = (uint8_t *)exec_alloc_mem(stack_sz, MEMF_PUBLIC | MEMF_CLEAR);
    if (!stk) {
        exec_free_mem(t, (ULONG)sizeof(struct Task));
        return NULL;
    }
    t->tc_Node.ln_Type = NT_TASK;
    t->tc_Node.ln_Pri  = pri;
    t->tc_Node.ln_Name = (char *)name;
    t->tc_SigAlloc     = 0x0000FFFFU;
    t->tc_SPLower      = stk;
    t->tc_SPUpper      = stk + stack_sz;
    t->tc_SPReg        = stk + stack_sz - 16U;

    exec_sched_slot_t *s = &g_sched[idx];
    k68_memset(s, 0, sizeof(*s));
    s->task         = t;
    s->owned_stk    = stk;
    s->owned_stk_sz = stack_sz;
    s->owned_task   = t;
    s->state        = SCHED_READY;
    s->is_root      = 0;
    s->is_kthread   = 1;
    s->saved_tdnest = -1;
    s->saved_idnest = -1;
    s->saved_ipl = 0;
    dos_task_ctx_save(s->cwd, sizeof(s->cwd), &s->ioerr);
    s->ioerr = 0;

    uint32_t *sp = (uint32_t *)(stk + stack_sz - 16U);
    sp -= 12;
    sp[0]  = 0;                                             /* d2 */
    sp[1]  = 0;                                             /* d3 */
    sp[2]  = 0;                                             /* d4 */
    sp[3]  = 0;                                             /* d5 */
    sp[4]  = 0;                                             /* d6 */
    sp[5]  = 0;                                             /* d7 */
    sp[6]  = (uint32_t)(uintptr_t)entry_fn;                 /* a2: C entry */
    sp[7]  = 0;                                             /* a3 */
    sp[8]  = (uint32_t)(uintptr_t)arg;                      /* a4: arg */
    sp[9]  = 0;                                             /* a5 */
    sp[10] = (uint32_t)(uintptr_t)g_sysbase;                /* a6: SysBase */
    sp[11] = (uint32_t)(uintptr_t)k68_kthread_trampoline;   /* rts target */
    s->sp  = (uint32_t)(uintptr_t)sp;

    exec_enqueue_node(&g_sysbase->TaskReady, &t->tc_Node);
    return t;
}

static void exec_resched_if_higher(void) {
    if (!g_sysbase || g_sysbase->TDNestCnt >= 0 || g_sysbase->IDNestCnt >= 0) return;
    exec_sched_wake_check();
    int cur_pri = g_sched[g_cur_slot].task ? (int)g_sched[g_cur_slot].task->tc_Node.ln_Pri : 0;
    int best = -1;
    int best_pri = cur_pri;
    for (int step = 1; step < EXEC_MAX_TASKS; step++) {
        int i = (g_cur_slot + step) % EXEC_MAX_TASKS;
        if (g_sched[i].state != SCHED_READY || !g_sched[i].task) continue;
        int pri = (int)g_sched[i].task->tc_Node.ln_Pri;
        if (pri > best_pri) {
            best = i;
            best_pri = pri;
        }
    }
    if (best >= 0) {
        g_sched[g_cur_slot].state = SCHED_READY;
        exec_sched_switch_to(best);
    }
}

void exec_forbid(void) {
    exec_sched_ensure_root();
    if (g_sysbase) {
        if (g_sysbase->TDNestCnt < 127) g_sysbase->TDNestCnt++;
        if (g_sysbase->ThisTask) g_sysbase->ThisTask->tc_TDNestCnt = g_sysbase->TDNestCnt;
    }
}

void exec_permit(void) {
    exec_sched_ensure_root();
    if (g_sysbase && g_sysbase->TDNestCnt >= 0) {
        g_sysbase->TDNestCnt--;
        if (g_sysbase->ThisTask) g_sysbase->ThisTask->tc_TDNestCnt = g_sysbase->TDNestCnt;
        if (g_sysbase->TDNestCnt < 0) exec_resched_if_higher();
    }
}

void exec_disable(void) {
    exec_sched_ensure_root();
    if (!g_sysbase) return;
    if (g_sysbase->IDNestCnt < 0) {
#ifdef __m68k__
        uint16_t sr = 0;
        __asm__ volatile("move.w %%sr, %0" : "=d"(sr));
        g_sched[g_cur_slot].saved_ipl = (UWORD)(sr & 0x0700U);
        __asm__ volatile("ori.w #0x0700, %%sr" ::: "cc");
#else
        g_sched[g_cur_slot].saved_ipl = 0;
#endif
    }
    if (g_sysbase->IDNestCnt < 127) g_sysbase->IDNestCnt++;
    if (g_sysbase->ThisTask) g_sysbase->ThisTask->tc_IDNestCnt = g_sysbase->IDNestCnt;
}

void exec_enable(void) {
    exec_sched_ensure_root();
    if (!g_sysbase || g_sysbase->IDNestCnt < 0) return;
    g_sysbase->IDNestCnt--;
    if (g_sysbase->ThisTask) g_sysbase->ThisTask->tc_IDNestCnt = g_sysbase->IDNestCnt;
    if (g_sysbase->IDNestCnt < 0) {
#ifdef __m68k__
        uint16_t sr = 0;
        __asm__ volatile("move.w %%sr, %0" : "=d"(sr));
        sr = (uint16_t)((sr & ~0x0700U) | (g_sched[g_cur_slot].saved_ipl & 0x0700U));
        __asm__ volatile("move.w %0, %%sr" :: "d"(sr) : "cc");
#endif
        exec_resched_if_higher();
    }
}

int exec_sched_spawn_process(struct Process *child, void *entry_pc,
                             uint8_t *stk, uint32_t ssz, uint32_t *segarr,
                             const char *arg_ptr, uint32_t arg_len,
                             BPTR unload_seg) {
    if (!child || !entry_pc || !stk || ssz < 1024U) return -1;
    exec_sched_ensure_root();
    exec_sched_reap_zombies(g_cur_slot);
    int idx = -1;
    for (int i = 1; i < EXEC_MAX_TASKS; i++) {
        if (g_sched[i].state == SCHED_UNUSED) { idx = i; break; }
    }
    if (idx < 0) return -1;
    exec_sched_slot_t *s = &g_sched[idx];
    k68_memset(s, 0, sizeof(*s));
    s->task = &child->pr_Task;
    s->owned_stk = stk;
    s->owned_stk_sz = ssz;
    s->owned_segarr = segarr;
    s->unload_seg = unload_seg;
    s->state = SCHED_READY;
    s->is_root = 0;
    s->saved_tdnest = -1;
    s->saved_idnest = -1;
    s->saved_ipl = 0;
    dos_task_ctx_save(s->cwd, sizeof(s->cwd), &s->ioerr);
    s->ioerr = 0;

    uint32_t al = arg_len;
    if (arg_ptr && al > 0) {
        if (al > sizeof(s->argbuf) - 1U) al = (uint32_t)(sizeof(s->argbuf) - 1U);
        k68_memcpy(s->argbuf, arg_ptr, al);
        s->argbuf[al] = '\0';
    } else {
        s->argbuf[0] = '\n';
        s->argbuf[1] = '\0';
        al = 1U;
    }

    uint32_t *sp = (uint32_t *)(stk + ssz - 16U);
    sp -= 12;
    sp[0]  = al;                                          /* d2: arg_len */
    sp[1]  = (ssz > 256U) ? (ssz - 256U) : ssz;           /* d3: usable stack size */
    sp[2]  = 0;                                           /* d4 */
    sp[3]  = 0;                                           /* d5 */
    sp[4]  = 0;                                           /* d6 */
    sp[5]  = 0;                                           /* d7 */
    sp[6]  = (uint32_t)(uintptr_t)entry_pc;               /* a2: entry PC */
    sp[7]  = 0;                                           /* a3 */
    sp[8]  = (uint32_t)(uintptr_t)s->argbuf;              /* a4: arg_ptr */
    sp[9]  = 0;                                           /* a5 */
    sp[10] = (uint32_t)(uintptr_t)g_sysbase;              /* a6: SysBase */
    sp[11] = (uint32_t)(uintptr_t)k68_task_trampoline;    /* rts target */
    s->sp = (uint32_t)(uintptr_t)sp;

    exec_enqueue_node(&g_sysbase->TaskReady, &child->pr_Task.tc_Node);
    return 0;
}

extern void intuition_poll_input(void);
extern void intuition_process_tick(void);
extern BOOL intuition_has_userport_windows(void);

void exec_delay_ms(uint32_t ms) {
    exec_sched_ensure_root();
    uint32_t start = pv_r32(KPV_RTC_BASE + 0x08);
    BYTE saved_td = g_sysbase ? g_sysbase->TDNestCnt : -1;
    for (;;) {
        uint32_t elapsed = pv_r32(KPV_RTC_BASE + 0x08) - start;
        if (elapsed >= ms) break;
        int next = exec_sched_pick_next(g_cur_slot);
        if (next >= 0) {
            g_sched[g_cur_slot].state = SCHED_READY;
            if (g_sysbase) g_sysbase->TDNestCnt = -1;
            exec_sched_switch_to(next);
            if (g_sysbase) g_sysbase->TDNestCnt = saved_td;
        } else {
            if (mui_has_active_apps() || intuition_has_userport_windows() || reaction_has_active_windows()) {
                intuition_poll_input();
                intuition_process_tick();
                mui_tick_all();
            }
            net_poll();
        }
    }
}

void exec_task_finish(LONG rc) {
    (void)rc;
    exec_sched_ensure_root();
    if (g_sched[g_cur_slot].is_root) return;
    g_sched[g_cur_slot].state = SCHED_ZOMBIE;
    for (;;) {
        int next = exec_sched_pick_next(g_cur_slot);
        if (next >= 0) {
            exec_sched_switch_to(next);
        }
        intuition_poll_input();
        intuition_process_tick();
        mui_tick_all();
        net_poll();
        if (exec_sched_pick_next(g_cur_slot) < 0 && g_sched[0].state == SCHED_WAITING) {
            exec_sched_switch_to(0);
        }
    }
}

/* ==================== Tasks, Signals & Semaphores ==================== */
struct Task *exec_find_task(const char *name) {
    exec_sched_ensure_root();
    if (!name) return g_sysbase->ThisTask ? g_sysbase->ThisTask : &g_root_proc.pr_Task;
    if (g_sysbase->ThisTask && g_sysbase->ThisTask->tc_Node.ln_Name &&
        k68_stricmp(name, g_sysbase->ThisTask->tc_Node.ln_Name) == 0) {
        return g_sysbase->ThisTask;
    }
    if (g_root_proc.pr_Task.tc_Node.ln_Name && k68_stricmp(name, g_root_proc.pr_Task.tc_Node.ln_Name) == 0)
        return &g_root_proc.pr_Task;
    for (int i = 0; i < EXEC_MAX_TASKS; i++) {
        if (g_sched[i].state == SCHED_UNUSED || g_sched[i].state == SCHED_ZOMBIE || !g_sched[i].task) continue;
        if (g_sched[i].task->tc_Node.ln_Name &&
            k68_stricmp(name, g_sched[i].task->tc_Node.ln_Name) == 0) {
            return g_sched[i].task;
        }
    }
    return (struct Task *)exec_find_name(&g_sysbase->TaskReady, name);
}

APTR exec_add_task(struct Task *task, APTR initPC, APTR finalPC) {
    (void)initPC; (void)finalPC;
    if (!task) return NULL;
    if (task->tc_Node.ln_Type == 0) task->tc_Node.ln_Type = NT_TASK;
    if (task->tc_SigAlloc == 0) task->tc_SigAlloc = 0x0000FFFFU;
    exec_enqueue_node(&g_sysbase->TaskReady, &task->tc_Node);
    return task;
}

void exec_rem_task(struct Task *task) {
    exec_sched_ensure_root();
    if (!task || task == g_sysbase->ThisTask) {
        if (!exec_is_root_task()) exec_task_finish(0);
        return;
    }
    if (task == &g_root_proc.pr_Task) return;
    if (task->tc_Node.ln_Succ && task->tc_Node.ln_Pred) exec_remove(&task->tc_Node);
    for (int i = 1; i < EXEC_MAX_TASKS; i++) {
        if (g_sched[i].task == task && g_sched[i].state != SCHED_UNUSED) {
            g_sched[i].state = SCHED_ZOMBIE;
            exec_sched_reap_zombies(g_cur_slot);
            break;
        }
    }
}

BYTE exec_set_task_pri(struct Task *t, LONG pri) {
    if (!t) return 0;
    BYTE old = t->tc_Node.ln_Pri;
    t->tc_Node.ln_Pri = (BYTE)pri;
    return old;
}

ULONG exec_set_signal(ULONG newSigs, ULONG sigMask) {
    struct Task *t = g_sysbase->ThisTask ? g_sysbase->ThisTask : &g_root_proc.pr_Task;
    ULONG old = t->tc_SigRecvd;
    t->tc_SigRecvd = (old & ~sigMask) | (newSigs & sigMask);
    return old;
}

ULONG exec_wait_sig(ULONG sigSet) {
    exec_sched_ensure_root();
    struct Task *t = g_sysbase->ThisTask ? g_sysbase->ThisTask : &g_root_proc.pr_Task;
    if (sigSet == 0) return 0;
    ULONG got = t->tc_SigRecvd & sigSet;
    if (got) {
        t->tc_SigRecvd &= ~got;
        return got;
    }
    int has_ui = (mui_has_active_apps() || intuition_has_userport_windows() || reaction_has_active_windows());
    if (has_ui || exec_has_other_tasks()) {
        if (has_ui) {
            extern void gfx_present(void);
            gfx_present();
        }
        BYTE saved_td = g_sysbase->TDNestCnt;
        for (;;) {
            g_sched[g_cur_slot].state = SCHED_WAITING;
            g_sched[g_cur_slot].wait_mask = sigSet;
            g_sched[g_cur_slot].wait_port = NULL;
            int next = exec_sched_pick_next(g_cur_slot);
            if (next >= 0) {
                g_sysbase->TDNestCnt = -1;
                exec_sched_switch_to(next);
                g_sysbase->TDNestCnt = saved_td;
            }
            g_sched[g_cur_slot].state = SCHED_RUNNING;
            g_sched[g_cur_slot].wait_mask = 0;

            got = t->tc_SigRecvd & sigSet;
            if (got) {
                t->tc_SigRecvd &= ~got;
                return got;
            }

            extern int kcon_serial_try_getc(void);
            int ch = kcon_try_getc();
            if (ch < 0) ch = kcon_serial_try_getc();
            if (ch == 0x03) { /* Ctrl-C -> SIGBREAKF_CTRL_C */
                t->tc_SigRecvd |= (1UL << 12);
                if (!(sigSet & (1UL << 12))) {
                    extern void intuition_close_sig_window(ULONG sigSet);
                    intuition_close_sig_window(sigSet);
                }
            }
            intuition_poll_input();
            intuition_process_tick();
            mui_tick_all();
            net_poll();

            got = t->tc_SigRecvd & sigSet;
            if (got) {
                t->tc_SigRecvd &= ~got;
                return got;
            }
            has_ui = (mui_has_active_apps() || intuition_has_userport_windows() || reaction_has_active_windows());
            if (!has_ui && !exec_has_other_tasks()) return 0;
        }
    }
    return 0;
}

void exec_signal_task(struct Task *t, ULONG sigSet) {
    if (!t) return;
    t->tc_SigRecvd |= sigSet;
    if (!g_sched_inited) return;
    int woke_higher = 0;
    struct Task *cur = g_sysbase ? g_sysbase->ThisTask : NULL;
    for (int i = 0; i < EXEC_MAX_TASKS; i++) {
        exec_sched_slot_t *s = &g_sched[i];
        if (s->task == t && s->state == SCHED_WAITING && (s->wait_mask & sigSet)) {
            s->state = SCHED_READY;
            if (cur && (int)t->tc_Node.ln_Pri > (int)cur->tc_Node.ln_Pri) woke_higher = 1;
        }
    }
    if (woke_higher && g_sysbase && g_sysbase->TDNestCnt < 0 && g_sysbase->IDNestCnt < 0) {
        (void)exec_yield();
    }
}

LONG exec_alloc_signal(LONG sigNum) {
    struct Task *t = g_sysbase->ThisTask ? g_sysbase->ThisTask : &g_root_proc.pr_Task;
    LONG s = (LONG)(signed char)(sigNum & 0xFF);
    if (s >= 0 && s < 32) {
        ULONG bit = 1UL << s;
        if (t->tc_SigAlloc & bit) return -1;
        t->tc_SigAlloc |= bit;
        return s;
    }
    for (int i = 31; i >= 16; i--) {
        ULONG bit = 1UL << i;
        if (!(t->tc_SigAlloc & bit)) { t->tc_SigAlloc |= bit; return i; }
    }
    return -1;
}

void exec_free_signal(LONG sigNum) {
    struct Task *t = g_sysbase->ThisTask ? g_sysbase->ThisTask : &g_root_proc.pr_Task;
    if (sigNum >= 0 && sigNum < 32) t->tc_SigAlloc &= ~(1UL << sigNum);
}

void exec_init_semaphore(struct SignalSemaphore *ss) {
    if (!ss) return;
    k68_memset(ss, 0, sizeof(*ss));
    ss->ss_Link.ln_Type = NT_SIGNALSEM;
    exec_new_minlist(&ss->ss_WaitQueue);
    ss->ss_QueueCount = -1;
}

void exec_obtain_semaphore(struct SignalSemaphore *ss) {
    if (!ss) return;
    ss->ss_Owner = g_sysbase->ThisTask ? g_sysbase->ThisTask : &g_root_proc.pr_Task;
    ss->ss_NestCount++;
    ss->ss_QueueCount++;
}

void exec_release_semaphore(struct SignalSemaphore *ss) {
    if (!ss) return;
    if (ss->ss_NestCount > 0) ss->ss_NestCount--;
    if (ss->ss_QueueCount >= 0) ss->ss_QueueCount--;
    if (ss->ss_NestCount == 0) ss->ss_Owner = NULL;
}

LONG exec_attempt_semaphore(struct SignalSemaphore *ss) {
    if (!ss) return 0;
    struct Task *me = g_sysbase->ThisTask ? g_sysbase->ThisTask : &g_root_proc.pr_Task;
    if (ss->ss_Owner && ss->ss_Owner != me) return 0;
    ss->ss_Owner = me;
    ss->ss_NestCount++;
    ss->ss_QueueCount++;
    return 1;
}

void exec_obtain_sem_list(struct List *sigList) {
    if (!sigList) return;
    for (struct Node *n = sigList->lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
        exec_obtain_semaphore((struct SignalSemaphore *)n);
    }
}

void exec_release_sem_list(struct List *sigList) {
    if (!sigList) return;
    for (struct Node *n = sigList->lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
        exec_release_semaphore((struct SignalSemaphore *)n);
    }
}

struct SignalSemaphore *exec_find_semaphore(const char *name) {
    return (struct SignalSemaphore *)exec_find_name(&g_sysbase->SemaphoreList, name);
}
void exec_add_semaphore(struct SignalSemaphore *ss) {
    if (!ss) return;
    exec_init_semaphore(ss);
    exec_enqueue_node(&g_sysbase->SemaphoreList, &ss->ss_Link);
}
void exec_rem_semaphore(struct SignalSemaphore *ss) {
    if (ss) exec_remove(&ss->ss_Link);
}

/* ==================== InitStruct, MakeFunctions, MakeLibrary, MemHeader/MemList ==================== */
void exec_init_struct(const uint8_t *initTable, uint8_t *memory, ULONG size) {
    if (!initTable || !memory) return;
    if (size) k68_memset(memory, 0, size);
    const uint8_t *p = initTable;
    ULONG off = 0;
    while (*p != 0x00U) {
        uint8_t cmd = *p++;
        uint8_t dest_mode = (cmd >> 6) & 3U;
        uint8_t type = (cmd >> 4) & 3U;
        ULONG count = (cmd & 0x0FU) + 1U;
        ULONG unit = (type == 0) ? 4U : ((type == 1) ? 2U : 1U);
        if (dest_mode == 2U) {
            off = *p++;
            if ((uintptr_t)p & 1U) p++;
        } else if (dest_mode == 3U) {
            off = ((ULONG)p[0] << 16) | ((ULONG)p[1] << 8) | (ULONG)p[2];
            p += 3;
            if ((uintptr_t)p & 1U) p++;
        }
        /* dest_mode 0: sequential from running off; dest_mode 1: repeat 1 value from running off */
        if (dest_mode == 1U) {
            for (ULONG i = 0; i < count; i++) {
                k68_memcpy(memory + off, p, unit);
                off += unit;
            }
            p += unit;
        } else {
            for (ULONG i = 0; i < count; i++) {
                k68_memcpy(memory + off, p, unit);
                off += unit;
                p += unit;
            }
        }
        if ((uintptr_t)p & 1U) p++;
    }
}

ULONG exec_make_functions(uint8_t *target, const void *funcArray, const void *funcDispBase) {
    if (!target || !funcArray) return 0;
    ULONG n = 0;
    if (funcDispBase) {
        const int16_t *wo = (const int16_t *)funcArray;
        const uint8_t *base = (const uint8_t *)funcDispBase;
        while ((uint16_t)wo[n] != 0xFFFFU && n < 512U) {
            uint32_t addr = (uint32_t)(uintptr_t)(base + wo[n]);
            uint8_t *slot = target - (n + 1U) * 6U;
            slot[0] = 0x4E; slot[1] = 0xF9;
            fs_wr32be(slot + 2, addr);
            n++;
        }
    } else {
        const uint32_t *ptrs = (const uint32_t *)funcArray;
        if (fs_rd16be((const uint8_t *)funcArray) == 0xFFFFU) {
            const int16_t *wo = (const int16_t *)funcArray + 1;
            const uint8_t *base = (const uint8_t *)funcArray;
            while ((uint16_t)wo[n] != 0xFFFFU && n < 512U) {
                uint32_t addr = (uint32_t)(uintptr_t)(base + wo[n]);
                uint8_t *slot = target - (n + 1U) * 6U;
                slot[0] = 0x4E; slot[1] = 0xF9;
                fs_wr32be(slot + 2, addr);
                n++;
            }
        } else {
            while (ptrs[n] != 0xFFFFFFFFU && n < 512U) {
                uint8_t *slot = target - (n + 1U) * 6U;
                slot[0] = 0x4E; slot[1] = 0xF9;
                fs_wr32be(slot + 2, ptrs[n]);
                n++;
            }
        }
    }
    return n * 6U;
}

struct Library *exec_make_library(const void *funcInit, const uint8_t *structInit,
                                  void *libInit, ULONG dataSize, ULONG segList) {
    ULONG nfuncs = 0;
    if (funcInit) {
        if (fs_rd16be((const uint8_t *)funcInit) == 0xFFFFU) {
            const int16_t *wo = (const int16_t *)funcInit + 1;
            while ((uint16_t)wo[nfuncs] != 0xFFFFU && nfuncs < 512U) nfuncs++;
        } else {
            const uint32_t *ptrs = (const uint32_t *)funcInit;
            while (ptrs[nfuncs] != 0xFFFFFFFFU && nfuncs < 512U) nfuncs++;
        }
    }
    ULONG neg_sz = (nfuncs * 6U + 3U) & ~3U;
    if (neg_sz < 6U) neg_sz = 6U;
    ULONG pos_sz = (dataSize < sizeof(struct Library)) ? sizeof(struct Library) : dataSize;
    uint8_t *raw = (uint8_t *)exec_alloc_mem(neg_sz + pos_sz, MEMF_PUBLIC | MEMF_CLEAR);
    if (!raw) return NULL;
    struct Library *lib = (struct Library *)(raw + neg_sz);
    if (funcInit) (void)exec_make_functions((uint8_t *)lib, funcInit, NULL);
    lib->lib_NegSize = (UWORD)neg_sz;
    lib->lib_PosSize = (UWORD)pos_sz;
    if (structInit) exec_init_struct(structInit, (uint8_t *)lib, pos_sz);
    k68_pflusha_asm();
    pv_w32(KPV_CPUCTL_BASE + KPV_CPUCTL_FLUSH, 3U);
    if (libInit) {
        lib = (struct Library *)k68_call_lib_init(libInit, (uint32_t)(uintptr_t)lib,
                                                  (void *)(uintptr_t)segList, (void *)g_sysbase);
    }
    return lib;
}

APTR exec_allocate(struct MemHeader *mh, ULONG byteSize) {
    if (!mh || byteSize == 0) return NULL;
    ULONG sz = (byteSize + 7U) & ~7U;
    struct MemChunk **pp = &mh->mh_First;
    while (*pp) {
        struct MemChunk *c = *pp;
        if (c->mc_Bytes >= sz) {
            APTR ret = (APTR)c;
            if (c->mc_Bytes == sz) {
                *pp = c->mc_Next;
            } else {
                struct MemChunk *rem = (struct MemChunk *)((uint8_t *)c + sz);
                rem->mc_Next = c->mc_Next;
                rem->mc_Bytes = c->mc_Bytes - sz;
                *pp = rem;
            }
            mh->mh_Free -= sz;
            return ret;
        }
        pp = &c->mc_Next;
    }
    return NULL;
}

void exec_deallocate(struct MemHeader *mh, APTR memBlock, ULONG byteSize) {
    if (!mh || !memBlock || byteSize == 0) return;
    ULONG sz = (byteSize + 7U) & ~7U;
    uint8_t *blk = (uint8_t *)memBlock;
    struct MemChunk **pp = &mh->mh_First;
    struct MemChunk *prev = NULL;
    while (*pp && (uint8_t *)(*pp) < blk) {
        prev = *pp;
        pp = &(*pp)->mc_Next;
    }
    struct MemChunk *cur = (struct MemChunk *)blk;
    cur->mc_Bytes = sz;
    cur->mc_Next = *pp;
    *pp = cur;
    mh->mh_Free += sz;
    if (cur->mc_Next && (uint8_t *)cur + cur->mc_Bytes == (uint8_t *)cur->mc_Next) {
        cur->mc_Bytes += cur->mc_Next->mc_Bytes;
        cur->mc_Next = cur->mc_Next->mc_Next;
    }
    if (prev && (uint8_t *)prev + prev->mc_Bytes == (uint8_t *)cur) {
        prev->mc_Bytes += cur->mc_Bytes;
        prev->mc_Next = cur->mc_Next;
    }
}

APTR exec_alloc_abs(ULONG byteSize, APTR location) {
    (void)byteSize;
    uint32_t a = (uint32_t)(uintptr_t)location;
    if ((a >= K68_SHARED_EXEC_VA && a < K68_SHARED_EXEC_VA + K68_SHARED_EXEC_SZ) ||
        (a >= 0x00100000U && a < 0x00E00000U)) {
        return location;
    }
    return NULL;
}

struct MemList *exec_alloc_entry(const struct MemList *entry) {
    if (!entry) return NULL;
    ULONG n = entry->ml_NumEntries;
    ULONG hdr_sz = (ULONG)offsetof(struct MemList, ml_ME) + n * (ULONG)sizeof(struct MemEntry);
    struct MemList *out = (struct MemList *)exec_alloc_mem(hdr_sz, MEMF_PUBLIC | MEMF_CLEAR);
    if (!out) return (struct MemList *)(uintptr_t)(0x80000000U | MEMF_PUBLIC);
    out->ml_NumEntries = (UWORD)n;
    for (ULONG i = 0; i < n; i++) {
        ULONG reqs = entry->ml_ME[i].me_Un.meu_Reqs;
        ULONG len  = entry->ml_ME[i].me_Length;
        APTR p = len ? exec_alloc_mem(len, reqs) : NULL;
        if (len && !p) {
            for (ULONG j = 0; j < i; j++) {
                if (out->ml_ME[j].me_Un.meu_Addr && out->ml_ME[j].me_Length)
                    exec_free_mem(out->ml_ME[j].me_Un.meu_Addr, out->ml_ME[j].me_Length);
            }
            exec_free_mem(out, hdr_sz);
            return (struct MemList *)(uintptr_t)(0x80000000U | reqs);
        }
        out->ml_ME[i].me_Un.meu_Addr = p;
        out->ml_ME[i].me_Length = len;
    }
    return out;
}

void exec_free_entry(struct MemList *entry) {
    if (!entry) return;
    ULONG n = entry->ml_NumEntries;
    for (ULONG i = 0; i < n; i++) {
        if (entry->ml_ME[i].me_Un.meu_Addr && entry->ml_ME[i].me_Length) {
            exec_free_mem(entry->ml_ME[i].me_Un.meu_Addr, entry->ml_ME[i].me_Length);
        }
    }
    ULONG hdr_sz = (ULONG)offsetof(struct MemList, ml_ME) + n * (ULONG)sizeof(struct MemEntry);
    exec_free_mem(entry, hdr_sz);
}

/* ==================== Exec Pools, CopyMem, TypeOfMem & Cache ==================== */
typedef struct exec_pool_blk {
    struct exec_pool_blk *next;
    ULONG size;
} exec_pool_blk_t;

typedef struct exec_pool {
    uint32_t         magic;
    ULONG            flags;
    ULONG            puddle_sz;
    ULONG            thresh_sz;
    exec_pool_blk_t *blocks;
} exec_pool_t;

APTR exec_create_pool(ULONG memFlags, ULONG puddleSize, ULONG threshSize) {
    exec_pool_t *pl = (exec_pool_t *)exec_alloc_mem(sizeof(*pl), MEMF_PUBLIC | MEMF_CLEAR);
    if (!pl) return NULL;
    pl->magic = 0x504F4F4CU;
    pl->flags = memFlags;
    pl->puddle_sz = puddleSize;
    pl->thresh_sz = threshSize;
    return pl;
}

void exec_delete_pool(APTR poolHeader) {
    exec_pool_t *pl = (exec_pool_t *)poolHeader;
    if (!pl || pl->magic != 0x504F4F4CU) return;
    exec_pool_blk_t *b = pl->blocks;
    while (b) {
        exec_pool_blk_t *nx = b->next;
        exec_free_mem(b, b->size);
        b = nx;
    }
    pl->magic = 0;
    exec_free_mem(pl, sizeof(*pl));
}

APTR exec_alloc_pooled(APTR poolHeader, ULONG memSize) {
    exec_pool_t *pl = (exec_pool_t *)poolHeader;
    if (!pl || pl->magic != 0x504F4F4CU || memSize == 0) return NULL;
    ULONG tot = (ULONG)sizeof(exec_pool_blk_t) + ((memSize + 7U) & ~7U);
    exec_pool_blk_t *b = (exec_pool_blk_t *)exec_alloc_mem(tot, pl->flags);
    if (!b) return NULL;
    b->size = tot;
    b->next = pl->blocks;
    pl->blocks = b;
    return (APTR)(b + 1);
}

void exec_free_pooled(APTR poolHeader, APTR mem, ULONG memSize) {
    (void)memSize;
    exec_pool_t *pl = (exec_pool_t *)poolHeader;
    if (!pl || pl->magic != 0x504F4F4CU || !mem) return;
    exec_pool_blk_t *target = ((exec_pool_blk_t *)mem) - 1;
    exec_pool_blk_t **pp = &pl->blocks;
    while (*pp) {
        if (*pp == target) {
            *pp = target->next;
            exec_free_mem(target, target->size);
            return;
        }
        pp = &(*pp)->next;
    }
}

void exec_copy_mem(CONST_APTR src, APTR dst, ULONG size) {
    if (src && dst && size) k68_memcpy(dst, src, size);
}

ULONG exec_type_of_mem(CONST_APTR addr) {
    uint32_t a = (uint32_t)(uintptr_t)addr;
    if (a >= K68_SHARED_EXEC_VA && a < K68_SHARED_EXEC_VA + K68_SHARED_EXEC_SZ) return MEMF_PUBLIC | MEMF_FAST | MEMF_LOCAL;
    if (a >= 0x00100000U && a < 0x00E00000U) return MEMF_PUBLIC | MEMF_CHIP | MEMF_LOCAL;
    return 0;
}

void  exec_cache_clear_u(void) {
    k68_pflusha_asm();
    pv_w32(KPV_CPUCTL_BASE + KPV_CPUCTL_FLUSH, 3U);
}
ULONG exec_cache_control(ULONG bits, ULONG mask) { (void)bits; (void)mask; return 0x00008001U; }

/* ==================== Exec Message Ports & IORequests ==================== */
struct MsgPort *exec_create_sys_port(const char *name, BYTE pri) {
    struct MsgPort *mp = (struct MsgPort *)exec_alloc_mem(sizeof(struct MsgPort), MEMF_PUBLIC | MEMF_CLEAR);
    if (!mp) return NULL;
    if (name) {
        char *nc = (char *)exec_alloc_mem((ULONG)k68_strlen(name) + 1, MEMF_PUBLIC);
        if (!nc) { exec_free_mem(mp, sizeof(struct MsgPort)); return NULL; }
        k68_strcpy(nc, name);
        mp->mp_Node.ln_Name = nc;
    }
    mp->mp_Node.ln_Type = NT_MSGPORT;
    mp->mp_Node.ln_Pri = pri;
    mp->mp_Flags = 2U; /* PA_IGNORE — does not consume task user signal bits */
    mp->mp_SigBit = 0;
    mp->mp_SigTask = NULL;
    exec_new_list(&mp->mp_MsgList, NT_MESSAGE);
    if (name) exec_add_tail(&g_sysbase->PortList, &mp->mp_Node);
    return mp;
}

struct MsgPort *exec_create_port(const char *name, BYTE pri) {
    LONG sb = exec_alloc_signal(-1);
    if (sb < 0) return NULL;
    struct MsgPort *mp = (struct MsgPort *)exec_alloc_mem(sizeof(struct MsgPort), MEMF_PUBLIC | MEMF_CLEAR);
    if (!mp) { exec_free_signal(sb); return NULL; }
    if (name) {
        char *nc = (char *)exec_alloc_mem((ULONG)k68_strlen(name) + 1, MEMF_PUBLIC);
        if (!nc) {
            exec_free_mem(mp, sizeof(struct MsgPort));
            exec_free_signal(sb);
            return NULL;
        }
        k68_strcpy(nc, name);
        mp->mp_Node.ln_Name = nc;
    }
    mp->mp_Node.ln_Type = NT_MSGPORT;
    mp->mp_Node.ln_Pri = pri;
    mp->mp_Flags = 0; /* PA_SIGNAL */
    mp->mp_SigBit = (UBYTE)sb;
    mp->mp_SigTask = g_sysbase->ThisTask ? g_sysbase->ThisTask : &g_root_proc.pr_Task;
    exec_new_list(&mp->mp_MsgList, NT_MESSAGE);
    if (name) exec_add_tail(&g_sysbase->PortList, &mp->mp_Node);
    return mp;
}

struct MsgPort *exec_create_msgport(void) { return exec_create_port(NULL, 0); }
void exec_delete_port(struct MsgPort *mp) {
    if (!mp) return;
    if (mp->mp_Node.ln_Name) exec_remove(&mp->mp_Node);
    if (mp->mp_Flags == 0 /* PA_SIGNAL */ && mp->mp_SigBit >= 16) exec_free_signal((LONG)mp->mp_SigBit);
    exec_free_mem(mp, sizeof(struct MsgPort));
}
void exec_delete_msgport(struct MsgPort *mp) { exec_delete_port(mp); }
void exec_add_port(struct MsgPort *mp) {
    if (!mp) return;
    exec_new_list(&mp->mp_MsgList, NT_MESSAGE);
    exec_enqueue_node(&g_sysbase->PortList, &mp->mp_Node);
}
void exec_rem_port(struct MsgPort *mp) { if (mp) exec_remove(&mp->mp_Node); }
struct MsgPort *exec_find_port(const char *name) { return (struct MsgPort *)exec_find_name(&g_sysbase->PortList, name); }

void exec_put_msg(struct MsgPort *mp, struct Message *msg) {
    if (!mp || !msg) return;
    extern int dos_try_dispatch_packet(struct MsgPort *mp, struct Message *msg);
    if (dos_try_dispatch_packet(mp, msg)) return;
    if (!mp->mp_MsgList.lh_Head || !mp->mp_MsgList.lh_TailPred) {
        exec_new_list(&mp->mp_MsgList, NT_MESSAGE);
    }
    exec_add_tail(&mp->mp_MsgList, &msg->mn_Node);
    if (arexx_try_dispatch_port_msg(mp, msg)) return;
    if (g_sched_inited) {
        for (int i = 0; i < EXEC_MAX_TASKS; i++) {
            if (g_sched[i].state == SCHED_WAITING && g_sched[i].wait_port == mp) {
                g_sched[i].state = SCHED_READY;
            }
        }
    }
    if (mp->mp_Flags == 0 && mp->mp_SigTask && mp->mp_SigBit < 32) {
        exec_signal_task((struct Task *)mp->mp_SigTask, 1UL << mp->mp_SigBit);
    }
}
struct Message *exec_get_msg(struct MsgPort *mp) {
    if (!mp) return NULL;
    struct Node *n = mp->mp_MsgList.lh_Head;
    if (!n || !n->ln_Succ) return NULL;
    exec_remove(n);
    return (struct Message *)n;
}
struct Message *exec_wait_port(struct MsgPort *mp) {
    if (!mp) return NULL;
    exec_sched_ensure_root();
    if (!mp->mp_MsgList.lh_Head || !mp->mp_MsgList.lh_TailPred) {
        exec_new_list(&mp->mp_MsgList, NT_MESSAGE);
    }
    if ((!mp->mp_MsgList.lh_Head || !mp->mp_MsgList.lh_Head->ln_Succ) &&
        (mui_has_active_apps() || intuition_has_userport_windows() || reaction_has_active_windows())) {
        extern void gfx_present(void);
        gfx_present();
    }
    BYTE saved_td = g_sysbase->TDNestCnt;
    while (!mp->mp_MsgList.lh_Head || !mp->mp_MsgList.lh_Head->ln_Succ) {
        g_sched[g_cur_slot].state = SCHED_WAITING;
        g_sched[g_cur_slot].wait_port = mp;
        g_sched[g_cur_slot].wait_mask = (mp->mp_Flags == 0 && mp->mp_SigBit < 32) ? (1UL << mp->mp_SigBit) : 0U;
        int next = exec_sched_pick_next(g_cur_slot);
        if (next >= 0) {
            g_sysbase->TDNestCnt = -1;
            exec_sched_switch_to(next);
            g_sysbase->TDNestCnt = saved_td;
        }
        g_sched[g_cur_slot].state = SCHED_RUNNING;
        g_sched[g_cur_slot].wait_port = NULL;
        g_sched[g_cur_slot].wait_mask = 0U;
        if (mp->mp_MsgList.lh_Head && mp->mp_MsgList.lh_Head->ln_Succ) {
            break;
        }

        extern int kcon_serial_try_getc(void);
        int ch = kcon_try_getc();
        if (ch < 0) ch = kcon_serial_try_getc();
        if (ch == 0x03) { /* Ctrl-C closes matching window or breaks WaitPort safely */
            extern void intuition_close_port_window(struct MsgPort *mp);
            intuition_close_port_window(mp);
            if (mp->mp_MsgList.lh_Head && mp->mp_MsgList.lh_Head->ln_Succ) {
                break;
            }
            struct Task *t = g_sysbase->ThisTask ? g_sysbase->ThisTask : &g_root_proc.pr_Task;
            t->tc_SigRecvd |= (1UL << 12);
            return NULL;
        }
        if (mui_has_active_apps() || intuition_has_userport_windows() || reaction_has_active_windows()) {
            intuition_poll_input();
            intuition_process_tick();
            mui_tick_all();
        }
        net_poll();
    }
    return (struct Message *)mp->mp_MsgList.lh_Head;
}
void exec_reply_msg(struct Message *msg) {
    if (!msg) return;
    if (msg->mn_ReplyPort) exec_put_msg(msg->mn_ReplyPort, msg);
}

APTR exec_create_ioreq(struct MsgPort *replyPort, ULONG size) {
    if (!replyPort || size < sizeof(struct IORequest)) return NULL;
    struct IORequest *ior = (struct IORequest *)exec_alloc_mem(size, MEMF_PUBLIC | MEMF_CLEAR);
    if (!ior) return NULL;
    ior->io_Message.mn_ReplyPort = replyPort;
    ior->io_Message.mn_Length = (UWORD)size;
    ior->io_Message.mn_Node.ln_Type = 7; /* NT_REPLYMSG */
    return ior;
}
void exec_delete_ioreq(APTR ior) {
    if (!ior) return;
    struct IORequest *r = (struct IORequest *)ior;
    exec_free_mem(r, r->io_Message.mn_Length ? r->io_Message.mn_Length : sizeof(struct IORequest));
}

/* ==================== Residents (RomTag) & Devices/Resources ==================== */
void exec_register_resident(const char *name, const char *id, UBYTE ver, UBYTE type, BYTE pri) {
    if (g_resident_cnt >= MAX_RESIDENTS || !name) return;
    struct Resident *rt = &g_residents[g_resident_cnt++];
    k68_memset(rt, 0, sizeof(*rt));
    rt->rt_MatchWord = RTC_MATCHWORD;
    rt->rt_MatchTag  = rt;
    rt->rt_EndSkip   = rt + 1;
    rt->rt_Flags     = RTF_COLDSTART;
    rt->rt_Version   = ver;
    rt->rt_Type      = type;
    rt->rt_Pri       = pri;
    rt->rt_Name      = (char *)name;
    rt->rt_IdString  = (char *)(id ? id : name);
    rt->rt_Init      = NULL;
}

struct Resident *exec_find_resident(const char *name) {
    if (!name) return NULL;
    for (int i = 0; i < g_resident_cnt; i++) {
        if (g_residents[i].rt_Name && k68_stricmp(g_residents[i].rt_Name, name) == 0) {
            return &g_residents[i];
        }
    }
    return NULL;
}

APTR exec_init_resident(struct Resident *res, ULONG segList) {
    (void)segList;
    if (!res || !res->rt_Name) return NULL;
    return exec_find_name(&g_sysbase->LibList, res->rt_Name);
}

extern LONG ahi_dev_open(ULONG unit, struct IORequest *ior, ULONG flags);
extern void ahi_dev_close(struct IORequest *ior);
extern LONG ahi_dev_abort(struct IORequest *ior);

LONG exec_open_device(const char *devName, ULONG unitNum, struct IORequest *ior, ULONG flags) {
    if (!devName || !ior) return IOERR_OPENFAIL;
    const char *lookup = devName;
    if (k68_strnicmp(lookup, "DEVS:", 5) == 0) lookup += 5;
    else if (k68_strnicmp(lookup, "SYS:Devs/", 9) == 0) lookup += 9;
    const char *base = lookup;
    for (const char *q = lookup; *q; q++) if (*q == '/' || *q == ':') base = q + 1;
    struct Node *n = exec_find_name(&g_sysbase->DeviceList, lookup);
    if (!n && base != lookup) n = exec_find_name(&g_sysbase->DeviceList, base);
    if (!n) {
        char probes[6][128];
        int pcnt = 0;
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "DEVS:%s", lookup);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "SYS:Devs/%s", lookup);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "DEVS:Networks/%s", base);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "SYS:Devs/Networks/%s", base);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "PROGDIR:Devs/%s", lookup);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "PROGDIR:Devs/Networks/%s", base);
        for (int pi = 0; pi < pcnt; pi++) {
            fs_stat_t st;
            if (vfs_stat(probes[pi], &st) != 0 || (st.mode & FS_MODE_IFDIR)) continue;
            uint8_t magic[4]; uint32_t mn = 0;
            if (vfs_read_all(probes[pi], magic, 4, &mn) == 0 && mn >= 4 &&
                fs_rd32be(magic) == 0x000003F3U) {
                struct Device *loaded = hunk_load_device(probes[pi]);
                if (loaded) {
                    loaded->dd_Library.lib_Flags |= LIBF_DISK_HUNK;
                    n = &loaded->dd_Library.lib_Node;
                    break;
                }
            }
        }
    }
    if (!n) {
        ior->io_Device = (struct Device *)(uintptr_t)0xFFFFFFFFUL;
        ior->io_Unit   = (struct Unit *)(uintptr_t)0xFFFFFFFFUL;
        ior->io_Error  = (BYTE)IOERR_OPENFAIL;
        return IOERR_OPENFAIL;
    }
    struct Device *dev = (struct Device *)n;
    if (dev->dd_Library.lib_Flags & LIBF_DISK_HUNK) {
        LONG rc = (LONG)(uintptr_t)k68_call_lib_lvo(dev, -6, unitNum, flags, ior);
        if (rc != 0) {
            ior->io_Device = (struct Device *)(uintptr_t)0xFFFFFFFFUL;
            ior->io_Unit   = (struct Unit *)(uintptr_t)0xFFFFFFFFUL;
            ior->io_Error  = (BYTE)rc;
            return rc;
        }
        ior->io_Device = dev;
        ior->io_Error  = 0;
        ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
        return 0;
    }
    if (k68_stricmp(lookup, "ahi.device") == 0) {
        if (ahi_dev_open(unitNum, ior, flags) != 0) {
            LONG err = ior->io_Error ? (LONG)ior->io_Error : IOERR_OPENFAIL;
            ior->io_Device = (struct Device *)(uintptr_t)0xFFFFFFFFUL;
            ior->io_Unit   = (struct Unit *)(uintptr_t)0xFFFFFFFFUL;
            ior->io_Error  = (BYTE)err;
            return err;
        }
    } else if (k68_stricmp(lookup, "audio.device") == 0) {
        ior->io_Device = dev;
        ior->io_Error = 0;
        ior->io_Unit = NULL;
        if ((ior->io_Message.mn_Length == 0U || ior->io_Message.mn_Length >= 42U) &&
            fs_rd32be(((const UBYTE *)ior) + 38) != 0U) {
            UBYTE old_flags = ior->io_Flags;
            ior->io_Flags = (UBYTE)(old_flags | ADIOF_NOWAIT | IOF_QUICK);
            ior->io_Command = 32U; /* ADCMD_ALLOCATE */
            LONG arc = sys_dev_dispatch("audio.device", ior);
            if (arc != 0) {
                ior->io_Device = (struct Device *)(uintptr_t)0xFFFFFFFFUL;
                ior->io_Unit   = (struct Unit *)(uintptr_t)0xFFFFFFFFUL;
                ior->io_Error  = (BYTE)arc;
                return arc;
            }
        }
    } else {
        LONG urc = sys_dev_open_unit(lookup, dev, unitNum, ior, flags);
        if (urc != 0) {
            ior->io_Device = (struct Device *)(uintptr_t)0xFFFFFFFFUL;
            ior->io_Unit   = (struct Unit *)(uintptr_t)0xFFFFFFFFUL;
            ior->io_Error  = (BYTE)urc;
            return urc;
        }
        ior->io_Error = 0;
    }
    dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev;
    ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
    return 0;
}

void exec_close_device(struct IORequest *ior) {
    if (!ior || !ior->io_Device ||
        ior->io_Device == (struct Device *)(uintptr_t)0xFFFFFFFFUL) {
        return;
    }
    if (ior->io_Device->dd_Library.lib_Flags & LIBF_DISK_HUNK) {
        (void)k68_call_lib_lvo(ior->io_Device, -12, 0, 0, ior);
        ior->io_Device = (struct Device *)(uintptr_t)0xFFFFFFFFUL;
        ior->io_Unit   = (struct Unit *)(uintptr_t)0xFFFFFFFFUL;
        return;
    }
    const char *dname = ior->io_Device->dd_Library.lib_Node.ln_Name;
    if (dname) {
        if (k68_stricmp(dname, "ahi.device") == 0) {
            ahi_dev_close(ior);
        } else if (k68_stricmp(dname, "audio.device") == 0) {
            audio_dev_close(ior);
        } else {
            sys_dev_close_unit(dname, ior->io_Device, ior);
        }
    }
    if (ior->io_Device->dd_Library.lib_OpenCnt > 0) ior->io_Device->dd_Library.lib_OpenCnt--;
    ior->io_Device = (struct Device *)(uintptr_t)0xFFFFFFFFUL;
    ior->io_Unit   = (struct Unit *)(uintptr_t)0xFFFFFFFFUL;
}

/* Lightweight async timer queue for SendIO/CheckIO/AbortIO/WaitIO compliance */
#define MAX_ASYNC_TMRS 16
typedef struct {
    struct IORequest *ior;
    uint32_t start_ms;
    uint32_t dur_ms;
    uint8_t  active;
} async_tmr_slot_t;
static async_tmr_slot_t g_async_tmrs[MAX_ASYNC_TMRS];

static int async_tmr_find(const struct IORequest *ior) {
    for (int i = 0; i < MAX_ASYNC_TMRS; i++) {
        if (g_async_tmrs[i].active && g_async_tmrs[i].ior == ior) return i;
    }
    return -1;
}

static uint32_t timer_dur_ms_for_ior(const struct IORequest *ior) {
    const struct timerequest *tr = (const struct timerequest *)ior;
    ULONG unit = sys_dev_unit_num(ior->io_Unit);
    if (unit == UNIT_WAITUNTIL) {
        struct k68_timeval now;
        timer_GetSysTime(&now);
        if (tr->tr_time.tv_secs < now.tv_secs ||
            (tr->tr_time.tv_secs == now.tv_secs && tr->tr_time.tv_micro <= now.tv_micro)) {
            return 0U;
        }
        uint32_t ds = tr->tr_time.tv_secs - now.tv_secs;
        int32_t dm = (int32_t)tr->tr_time.tv_micro - (int32_t)now.tv_micro;
        if (dm < 0) { ds--; dm += 1000000; }
        uint32_t ms = ds * 1000U + (uint32_t)(dm / 1000);
        return (ms > 10000U) ? 10000U : ms;
    }
    if (unit == UNIT_WAITECLOCK) {
        struct EClockVal ev;
        (void)timer_ReadEClock(&ev);
        uint64_t cur = ((uint64_t)ev.ev_hi << 32) | (uint64_t)ev.ev_lo;
        uint64_t tgt = ((uint64_t)tr->tr_time.tv_secs << 32) | (uint64_t)tr->tr_time.tv_micro;
        if (tgt <= cur) return 0U;
        uint64_t ms = (tgt - cur) / 715ULL;
        return (ms > 10000ULL) ? 10000U : (uint32_t)ms;
    }
    uint32_t ms = tr->tr_time.tv_secs * 1000U + tr->tr_time.tv_micro / 1000U;
    return (ms > 10000U) ? 10000U : ms;
}

static void async_tmr_poll_one(int idx) {
    if (idx < 0 || idx >= MAX_ASYNC_TMRS || !g_async_tmrs[idx].active) return;
    uint32_t now = pv_r32(KPV_RTC_BASE + 0x08);
    if ((uint32_t)(now - g_async_tmrs[idx].start_ms) >= g_async_tmrs[idx].dur_ms) {
        struct IORequest *ior = g_async_tmrs[idx].ior;
        g_async_tmrs[idx].active = 0;
        g_async_tmrs[idx].ior = NULL;
        if (ior) {
            struct timerequest *tr = (struct timerequest *)ior;
            tr->tr_time.tv_secs = 0U;
            tr->tr_time.tv_micro = 0U;
            ior->io_Error = 0;
            ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
            if (ior->io_Message.mn_ReplyPort) exec_reply_msg(&ior->io_Message);
        }
    }
}

LONG exec_do_io(struct IORequest *ior) {
    if (!ior || !ior->io_Device ||
        ior->io_Device == (struct Device *)(uintptr_t)0xFFFFFFFFUL ||
        !ior->io_Device->dd_Library.lib_Node.ln_Name) {
        return IOERR_OPENFAIL;
    }
    ior->io_Flags |= IOF_QUICK;
    if (ior->io_Device->dd_Library.lib_Flags & LIBF_DISK_HUNK) {
        (void)k68_call_lib_lvo(ior->io_Device, -30, 0, 0, ior);
        if (!(ior->io_Flags & IOF_QUICK)) {
            return exec_wait_io(ior);
        }
        ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
        return (LONG)ior->io_Error;
    }
    ior->io_Message.mn_Node.ln_Type = 0;
    LONG rc = sys_dev_dispatch(ior->io_Device->dd_Library.lib_Node.ln_Name, ior);
    if (ior->io_Message.mn_Node.ln_Type == NT_MESSAGE) {
        return exec_wait_io(ior);
    }
    ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
    return rc;
}

void exec_begin_io(struct IORequest *ior) {
    if (!ior || !ior->io_Device ||
        ior->io_Device == (struct Device *)(uintptr_t)0xFFFFFFFFUL) {
        return;
    }
    if (ior->io_Device->dd_Library.lib_Flags & LIBF_DISK_HUNK) {
        (void)k68_call_lib_lvo(ior->io_Device, -30, 0, 0, ior);
        return;
    }
    const char *dname = ior->io_Device->dd_Library.lib_Node.ln_Name;
    if (dname && !(ior->io_Flags & IOF_QUICK) &&
        k68_stricmp(dname, "timer.device") == 0 && ior->io_Command == 9U /* TR_ADDREQUEST */) {
        uint32_t dur_ms = timer_dur_ms_for_ior(ior);
        if (dur_ms > 0U) {
            int slot = async_tmr_find(ior);
            if (slot < 0) {
                for (int i = 0; i < MAX_ASYNC_TMRS; i++) {
                    if (!g_async_tmrs[i].active) { slot = i; break; }
                }
            }
            if (slot >= 0) {
                g_async_tmrs[slot].ior = ior;
                g_async_tmrs[slot].start_ms = pv_r32(KPV_RTC_BASE + 0x08);
                g_async_tmrs[slot].dur_ms = dur_ms;
                g_async_tmrs[slot].active = 1;
                ior->io_Error = 0;
                ior->io_Message.mn_Node.ln_Type = NT_MESSAGE;
                return;
            }
        }
    }
    ior->io_Message.mn_Node.ln_Type = 0;
    if (dname) {
        (void)sys_dev_dispatch(dname, ior);
    }
    if (ior->io_Message.mn_Node.ln_Type == NT_MESSAGE) {
        return;
    }
    if (ior->io_Flags & IOF_QUICK) {
        ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
        return;
    }
    ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
    if (ior->io_Message.mn_ReplyPort) {
        exec_reply_msg(&ior->io_Message);
    }
}

void exec_send_io(struct IORequest *ior) {
    if (!ior || !ior->io_Device ||
        ior->io_Device == (struct Device *)(uintptr_t)0xFFFFFFFFUL) {
        return;
    }
    ior->io_Flags &= (UBYTE)~IOF_QUICK;
    if (ior->io_Device->dd_Library.lib_Flags & LIBF_DISK_HUNK) {
        (void)k68_call_lib_lvo(ior->io_Device, -30, 0, 0, ior);
        return;
    }
    const char *dname = ior->io_Device->dd_Library.lib_Node.ln_Name;
    if (dname && k68_stricmp(dname, "timer.device") == 0 && ior->io_Command == 9U /* TR_ADDREQUEST */) {
        uint32_t dur_ms = timer_dur_ms_for_ior(ior);
        if (dur_ms > 0U) {
            int slot = async_tmr_find(ior);
            if (slot < 0) {
                for (int i = 0; i < MAX_ASYNC_TMRS; i++) {
                    if (!g_async_tmrs[i].active) { slot = i; break; }
                }
            }
            if (slot >= 0) {
                g_async_tmrs[slot].ior = ior;
                g_async_tmrs[slot].start_ms = pv_r32(KPV_RTC_BASE + 0x08);
                g_async_tmrs[slot].dur_ms = dur_ms;
                g_async_tmrs[slot].active = 1;
                ior->io_Error = 0;
                ior->io_Message.mn_Node.ln_Type = NT_MESSAGE;
                return;
            }
        }
    }
    ior->io_Message.mn_Node.ln_Type = 0;
    if (dname) {
        (void)sys_dev_dispatch(dname, ior);
    }
    if (ior->io_Message.mn_Node.ln_Type == NT_MESSAGE) {
        return;
    }
    ior->io_Flags &= (UBYTE)~IOF_QUICK;
    ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
    if (ior->io_Message.mn_ReplyPort) {
        exec_reply_msg(&ior->io_Message);
    }
}

struct IORequest *exec_check_io(struct IORequest *ior) {
    if (!ior) return NULL;
    int slot = async_tmr_find(ior);
    if (slot >= 0) {
        async_tmr_poll_one(slot);
        if (g_async_tmrs[slot].active) return NULL;
    }
    if (!(ior->io_Flags & IOF_QUICK) && ior->io_Message.mn_Node.ln_Type == NT_MESSAGE) {
        return NULL;
    }
    return ior;
}

LONG exec_wait_io(struct IORequest *ior) {
    if (!ior) return -1;
    int slot = async_tmr_find(ior);
    if (slot >= 0) {
        while (g_async_tmrs[slot].active) {
            async_tmr_poll_one(slot);
        }
    }
    if (!(ior->io_Flags & IOF_QUICK) && ior->io_Message.mn_ReplyPort) {
        struct MsgPort *rp = ior->io_Message.mn_ReplyPort;
        struct Node *target = &ior->io_Message.mn_Node;
        for (struct Node *n = rp->mp_MsgList.lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
            if (n == target) {
                exec_remove(target);
                break;
            }
        }
    }
    return (LONG)ior->io_Error;
}

LONG exec_abort_io(struct IORequest *ior) {
    if (!ior || !ior->io_Device) return 0;
    if (ior->io_Device != (struct Device *)(uintptr_t)0xFFFFFFFFUL &&
        ior->io_Device->dd_Library.lib_Node.ln_Name &&
        k68_stricmp(ior->io_Device->dd_Library.lib_Node.ln_Name, "audio.device") == 0) {
        return audio_dev_abort_io(ior);
    }
    int slot = async_tmr_find(ior);
    if (slot >= 0) {
        g_async_tmrs[slot].active = 0;
        g_async_tmrs[slot].ior = NULL;
        ior->io_Error = (BYTE)(-2); /* IOERR_ABORTED */
        ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
        if (ior->io_Message.mn_ReplyPort) exec_reply_msg(&ior->io_Message);
        return -2;
    }
    if (ior->io_Device->dd_Library.lib_Flags & LIBF_DISK_HUNK) {
        return (LONG)(uintptr_t)k68_call_lib_lvo(ior->io_Device, -36, 0, 0, ior);
    }
    if (ior->io_Device->dd_Library.lib_Node.ln_Name &&
        k68_stricmp(ior->io_Device->dd_Library.lib_Node.ln_Name, "ahi.device") == 0) {
        return ahi_dev_abort(ior);
    }
    return 0;
}

APTR exec_open_resource(const char *resName) {
    if (!resName) return NULL;
    if (k68_stricmp(resName, "FileSystem.resource") == 0 ||
        k68_stricmp(resName, "filesysres.resource") == 0) {
        return sys_get_filesysres();
    }
    return exec_find_name(&g_sysbase->ResourceList, resName);
}

/* ==================== RawDoFmt (m68k D0=ch, A3=data, A2=PutChProc) ==================== */
static void call_putch(APTR proc, uint8_t ch, APTR *pdata_io) {
    if (!proc) return;
#ifdef __m68k__
    register uint32_t d0 __asm__("d0") = ch;
    register APTR a2 __asm__("a2") = proc;
    register APTR a3 __asm__("a3") = *pdata_io;
    __asm__ volatile(
        "movem.l %%d2-%%d7/%%a2/%%a4-%%a6,-(%%sp)\n\t"
        "jsr (%%a2)\n\t"
        "movem.l (%%sp)+,%%d2-%%d7/%%a2/%%a4-%%a6"
        : "+d"(d0), "+a"(a3)
        : "a"(a2)
        : "d1", "a0", "a1", "cc", "memory"
    );
    *pdata_io = a3;
#else
    (void)ch; (void)pdata_io;
#endif
}

APTR exec_raw_do_fmt(const char *fmt, APTR dataStream, APTR putChProc, APTR putChData) {
    if (!fmt || !putChProc) return dataStream;
    const uint8_t *ds = (const uint8_t *)dataStream;
    APTR pdata = putChData;
    for (const char *p = fmt; *p; ) {
        if (*p != '%') { call_putch(putChProc, (uint8_t)*p++, &pdata); continue; }
        p++;
        if (*p == '%') { call_putch(putChProc, '%', &pdata); p++; continue; }
        char pad = ' ';
        int left_align = 0, width = 0, prec = -1, is_long = 0;
        if (*p == '-') { left_align = 1; p++; }
        if (*p == '0' && !left_align) { pad = '0'; p++; }
        while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); p++; }
        if (*p == '.') {
            p++;
            prec = 0;
            while (*p >= '0' && *p <= '9') { prec = prec * 10 + (*p - '0'); p++; }
        }
        if (*p == 'l') { is_long = 1; p++; }
        char spec = *p ? *p++ : '\0';
        char tmp[32];
        tmp[0] = '\0';
        if (spec == 's' || spec == 'b') {
            const char *s = "";
            int slen = 0;
            if (spec == 'b') {
                uint32_t bp = ds ? fs_rd32be(ds) : 0; ds += 4;
                if (bp) {
                    const uint8_t *b = (const uint8_t *)((uintptr_t)bp << 2);
                    slen = (int)b[0];
                    s = (const char *)(b + 1);
                }
            } else {
                uint32_t sp = ds ? fs_rd32be(ds) : 0; ds += 4;
                s = sp ? (const char *)(uintptr_t)sp : "";
                while (s[slen]) slen++;
            }
            if (prec >= 0 && prec < slen) slen = prec;
            if (!left_align) {
                for (int i = slen; i < width; i++) call_putch(putChProc, ' ', &pdata);
            }
            for (int i = 0; i < slen; i++) call_putch(putChProc, (uint8_t)s[i], &pdata);
            if (left_align) {
                for (int i = slen; i < width; i++) call_putch(putChProc, ' ', &pdata);
            }
            continue;
        } else if (spec == 'c') {
            uint32_t cv = is_long ? fs_rd32be(ds) : (uint32_t)fs_rd16be(ds);
            ds += is_long ? 4 : 2;
            call_putch(putChProc, (uint8_t)(cv & 0xFFU), &pdata);
            continue;
        } else if (spec == 'd' || spec == 'u' || spec == 'x' || spec == 'X') {
            uint32_t val;
            if (is_long) { val = fs_rd32be(ds); ds += 4; }
            else {
                uint16_t w = fs_rd16be(ds); ds += 2;
                val = (spec == 'd') ? (uint32_t)(int32_t)(int16_t)w : (uint32_t)w;
            }
            if (spec == 'd') k68_snprintf(tmp, sizeof(tmp), "%d", (int32_t)val);
            else if (spec == 'u') k68_snprintf(tmp, sizeof(tmp), "%u", val);
            else k68_snprintf(tmp, sizeof(tmp), spec == 'X' ? "%X" : "%x", val);
            int tl = (int)k68_strlen(tmp);
            if (prec > 0 && tl < prec) {
                int nz = prec - tl;
                if (nz > (int)sizeof(tmp) - tl - 1) nz = (int)sizeof(tmp) - tl - 1;
                if (nz > 0) {
                    for (int i = tl; i >= 0; i--) tmp[i + nz] = tmp[i];
                    for (int i = 0; i < nz; i++) tmp[i] = '0';
                    tl += nz;
                }
            }
            if (!left_align) {
                for (int i = tl; i < width; i++) call_putch(putChProc, (uint8_t)pad, &pdata);
            }
            for (int i = 0; i < tl; i++) call_putch(putChProc, (uint8_t)tmp[i], &pdata);
            if (left_align) {
                for (int i = tl; i < width; i++) call_putch(putChProc, ' ', &pdata);
            }
        }
    }
    call_putch(putChProc, 0, &pdata);
    return (APTR)ds;
}

/* ==================== LVO Jump Table Helpers ==================== */
static void set_lvo(uint8_t *lib_base, int lvo_offset, APTR target_fn) {
    uint8_t *slot = lib_base - lvo_offset;
    uint32_t addr = (uint32_t)(uintptr_t)target_fn;
    slot[0] = 0x4E; slot[1] = 0xF9; /* JMP (addr).L */
    slot[2] = (uint8_t)(addr >> 24);
    slot[3] = (uint8_t)(addr >> 16);
    slot[4] = (uint8_t)(addr >> 8);
    slot[5] = (uint8_t)addr;
}

static void apply_lvos(uint8_t *base, UWORD neg_sz, const lvo_ent_t *tbl, size_t cnt) {
    for (size_t i = 0; i < cnt; i++) {
        if (tbl[i].off >= 6 && tbl[i].off <= neg_sz && tbl[i].fn) {
            set_lvo(base, tbl[i].off, tbl[i].fn);
        }
    }
}

#define SET_LVOS(base, neg, arr) apply_lvos((base), (neg), (arr), sizeof(arr)/sizeof((arr)[0]))

APTR exec_set_function(struct Library *lib, LONG lvo, APTR newFn) {
    if (!lib || !newFn) return NULL;
    int off = (lvo < 0) ? (int)(-lvo) : (int)lvo;
    if (off < 6 || off > (int)lib->lib_NegSize) return NULL;
    uint8_t *slot = (uint8_t *)lib - off;
    if (slot[0] != 0x4EU || slot[1] != 0xF9U) return NULL;
    APTR old = (APTR)(uintptr_t)fs_rd32be(slot + 2);
    set_lvo((uint8_t *)lib, off, newFn);
    k68_pflusha_asm();
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_CPUCTL_BASE + KPV_CPUCTL_FLUSH, 3U);
#endif
    (void)exec_sum_library(lib);
    return old;
}

ULONG exec_sum_library(struct Library *lib) {
    if (!lib) return 0;
    const uint16_t *w = (const uint16_t *)((uint8_t *)lib - lib->lib_NegSize);
    size_t n = lib->lib_NegSize / 2U;
    uint32_t sum = 0;
    for (size_t i = 0; i < n; i++) sum += w[i];
    lib->lib_Sum = sum;
    return sum;
}

static uint8_t *g_int_base_ptr = NULL;
static uint8_t *g_gfx_base_ptr = NULL;

struct Window;
struct Screen;
struct TextFont;

void exec_sync_lib_bases(struct Window *act_win, struct Screen *act_scr,
                         struct Screen *first_scr, WORD mx, WORD my,
                         ULONG sec, ULONG usec, struct TextFont *def_font,
                         WORD scr_w, WORD scr_h) {
    if (g_int_base_ptr) {
        fs_wr32be(g_int_base_ptr + 52, (uint32_t)(uintptr_t)act_win);
        fs_wr32be(g_int_base_ptr + 56, (uint32_t)(uintptr_t)act_scr);
        fs_wr32be(g_int_base_ptr + 60, (uint32_t)(uintptr_t)first_scr);
        fs_wr16be(g_int_base_ptr + 68, (uint16_t)my);
        fs_wr16be(g_int_base_ptr + 70, (uint16_t)mx);
        fs_wr32be(g_int_base_ptr + 72, sec);
        fs_wr32be(g_int_base_ptr + 76, usec);
    }
    if (g_gfx_base_ptr) {
        if (def_font) fs_wr32be(g_gfx_base_ptr + 154, (uint32_t)(uintptr_t)def_font);
        uint16_t gw = (scr_w > 0) ? (uint16_t)scr_w : 1024U;
        uint16_t gh = (scr_h > 0) ? (uint16_t)scr_h : 768U;
        uint16_t nrows = (gh >= 512U) ? (uint16_t)(gh / 2U) : gh;
        fs_wr16be(g_gfx_base_ptr + 206, 0x0004U); /* DisplayFlags: PAL */
        fs_wr16be(g_gfx_base_ptr + 212, gh);      /* MaxDisplayRow */
        fs_wr16be(g_gfx_base_ptr + 214, gw);      /* MaxDisplayColumn */
        fs_wr16be(g_gfx_base_ptr + 216, nrows);   /* NormalDisplayRows (interlaced = 2*nrows) */
        fs_wr16be(g_gfx_base_ptr + 218, gw);      /* NormalDisplayColumns */
        fs_wr16be(g_gfx_base_ptr + 220, 1142U);   /* NormalDPMX (dots/meter, standard PAL) */
        fs_wr16be(g_gfx_base_ptr + 222, 1200U);   /* NormalDPMY (dots/meter, standard PAL) */
        g_gfx_base_ptr[236] = 0x0FU;              /* ChipRevBits0: BIG_BLITS|HR_AGNUS|HR_DENISE|AA_ALICE (AGA) */
        g_gfx_base_ptr[237] = 0x0FU;              /* ChipRevBits */
        g_gfx_base_ptr[238] = 0x03U;              /* MemType: BANDWIDTH_4X */
    }
}

static struct Library *alloc_lib_with_lvos(const char *name, UWORD ver, UWORD rev,
                                           const char *id, UWORD neg_sz, UBYTE ntype) {
    UWORD pos_sz = (UWORD)sizeof(struct Library);
    if (k68_stricmp(name, "intuition.library") == 0)     pos_sz = 96;
    else if (k68_stricmp(name, "graphics.library") == 0) pos_sz = 512;
    else if (k68_stricmp(name, "dos.library") == 0)      pos_sz = 96;
    else if (k68_stricmp(name, "reqtools.library") == 0) pos_sz = 96;
    else if (k68_stricmp(name, "printer.device") == 0)   pos_sz = (UWORD)sizeof(struct PrinterData);
    uint8_t *raw = (uint8_t *)exec_alloc_mem(neg_sz + pos_sz + 64, MEMF_PUBLIC | MEMF_CLEAR);
    if (!raw) return NULL;
    struct Library *lib = (struct Library *)(raw + neg_sz);
    for (int off = 6; off <= (int)neg_sz; off += 6) set_lvo((uint8_t *)lib, off, (APTR)lvo_exec_stub_ok);
    char *nc = (char *)exec_alloc_mem((ULONG)k68_strlen(name) + 1, MEMF_PUBLIC);
    k68_strcpy(nc, name);
    char *ic = (char *)exec_alloc_mem((ULONG)k68_strlen(id) + 1, MEMF_PUBLIC);
    k68_strcpy(ic, id);
    lib->lib_Node.ln_Type = ntype;
    lib->lib_Node.ln_Name = nc;
    lib->lib_NegSize  = neg_sz;
    lib->lib_PosSize  = pos_sz;
    lib->lib_Version  = ver;
    lib->lib_Revision = rev;
    lib->lib_IdString = ic;
    lib->lib_OpenCnt  = 1;
    if (k68_stricmp(name, "intuition.library") == 0)     g_int_base_ptr = (uint8_t *)lib;
    else if (k68_stricmp(name, "graphics.library") == 0) g_gfx_base_ptr = (uint8_t *)lib;
    return lib;
}

/* ==================== Additional AmigaOS 3.1/3.2 exec.library LVOs ==================== */
static struct Interrupt *g_int_vectors[16];
static struct Interrupt *g_int_servers[16];
static struct Interrupt *g_mem_handlers[16];
static ULONG g_trap_alloc_mask = 0;
static ULONG g_quick_vec_next = 64;

void exec_init_code(ULONG startClass, ULONG version) {
    (void)startClass; (void)version;
}
void exec_alert(ULONG alertNum) {
    kcon_printf("[EXEC] Alert(0x%08X)\n", (unsigned)alertNum);
}
void exec_debug(ULONG flags) {
    kcon_printf("[EXEC] Debug(0x%08X)\n", (unsigned)flags);
}
APTR exec_super_state(void) { return NULL; }
void exec_user_state(APTR sysStack) { (void)sysStack; }

struct Interrupt *exec_set_int_vector(LONG intNum, struct Interrupt *isr) {
    if (intNum < 0 || intNum >= 16) return NULL;
    struct Interrupt *old = g_int_vectors[intNum];
    g_int_vectors[intNum] = isr;
    return old;
}
void exec_add_int_server(LONG intNum, struct Interrupt *isr) {
    if (intNum < 0 || intNum >= 16 || !isr) return;
    isr->is_Node.ln_Succ = (struct Node *)g_int_servers[intNum];
    g_int_servers[intNum] = isr;
}
void exec_rem_int_server(LONG intNum, struct Interrupt *isr) {
    if (intNum < 0 || intNum >= 16 || !isr) return;
    struct Interrupt **pp = &g_int_servers[intNum];
    while (*pp) {
        if (*pp == isr) { *pp = (struct Interrupt *)isr->is_Node.ln_Succ; return; }
        pp = (struct Interrupt **)&((*pp)->is_Node.ln_Succ);
    }
}
void exec_cause(struct Interrupt *isr) {
    if (!isr || !isr->is_Code) return;
    typedef void (*isr_fn_t)(void);
    isr_fn_t fn = (isr_fn_t)isr->is_Code;
    fn();
}
ULONG exec_set_except(ULONG newSigs, ULONG sigSet) {
    if (!g_sysbase || !g_sysbase->ThisTask) return 0;
    struct Task *t = g_sysbase->ThisTask;
    ULONG old = t->tc_SigExcept;
    t->tc_SigExcept = (old & ~sigSet) | (newSigs & sigSet);
    return old;
}
LONG exec_alloc_trap(LONG trapNum) {
    if (trapNum >= 0 && trapNum < 16) {
        ULONG bit = 1U << (ULONG)trapNum;
        if (g_trap_alloc_mask & bit) return -1;
        g_trap_alloc_mask |= bit;
        return trapNum;
    }
    for (LONG i = 15; i >= 0; i--) {
        ULONG bit = 1U << (ULONG)i;
        if (!(g_trap_alloc_mask & bit)) { g_trap_alloc_mask |= bit; return i; }
    }
    return -1;
}
void exec_free_trap(LONG trapNum) {
    if (trapNum >= 0 && trapNum < 16) g_trap_alloc_mask &= ~(1U << (ULONG)trapNum);
}
void exec_procure(struct SignalSemaphore *ss, struct Message *bm) {
    if (!ss) return;
    exec_obtain_semaphore(ss);
    if (bm && bm->mn_ReplyPort) exec_put_msg(bm->mn_ReplyPort, bm);
}
void exec_vacate(struct SignalSemaphore *ss, struct Message *bm) {
    (void)bm;
    if (ss) exec_release_semaphore(ss);
}
ULONG exec_sum_kick_data(void) { return 0; }
void exec_add_mem_list(ULONG size, ULONG attrs, LONG pri, APTR base, STRPTR name) {
    if (!base || size < 64U || !g_sysbase) return;
    struct MemHeader *mh = (struct MemHeader *)exec_alloc_mem(sizeof(struct MemHeader), MEMF_PUBLIC | MEMF_CLEAR);
    if (!mh) return;
    mh->mh_Node.ln_Type = 10; /* NT_MEMORY */
    mh->mh_Node.ln_Pri = (BYTE)pri;
    mh->mh_Node.ln_Name = name;
    mh->mh_Attributes = (UWORD)attrs;
    mh->mh_Lower = base;
    mh->mh_Upper = (APTR)((uint8_t *)base + size);
    mh->mh_Free = size;
    exec_add_tail(&g_sysbase->MemList, &mh->mh_Node);
}
void exec_cold_reboot(void) {
    kcon_printf("[EXEC] ColdReboot() requested\n");
}
APTR exec_cache_pre_dma(APTR addr, ULONG *len, ULONG flags) {
    (void)len; (void)flags;
    return addr;
}
void exec_cache_post_dma(APTR addr, ULONG *len, ULONG flags) {
    (void)addr; (void)len; (void)flags;
    exec_cache_clear_u();
}
void exec_add_mem_handler(struct Interrupt *mh) {
    if (!mh) return;
    for (int i = 0; i < 16; i++) {
        if (!g_mem_handlers[i]) { g_mem_handlers[i] = mh; return; }
    }
}
void exec_rem_mem_handler(struct Interrupt *mh) {
    if (!mh) return;
    for (int i = 0; i < 16; i++) {
        if (g_mem_handlers[i] == mh) { g_mem_handlers[i] = NULL; return; }
    }
}
ULONG exec_obtain_quick_vector(APTR code) {
    (void)code;
    if (g_quick_vec_next >= 256U) return 0;
    return g_quick_vec_next++;
}


static const lvo_ent_t g_exec_lvos[] = {
    { 78,  (APTR)lvo2_exec_initstruct },{ 84,  (APTR)lvo2_exec_makelib },
    { 90,  (APTR)lvo2_exec_makefuncs }, { 96,  (APTR)lvo2_exec_findres },
    { 102, (APTR)lvo2_exec_initres },   { 120, (APTR)lvo2_exec_disable },
    { 126, (APTR)lvo2_exec_enable },    { 132, (APTR)lvo2_exec_forbid },
    { 138, (APTR)lvo2_exec_permit },    { 186, (APTR)lvo2_exec_allocate },
    { 192, (APTR)lvo2_exec_deallocate },{ 198, (APTR)lvo_exec_allocmem },
    { 204, (APTR)lvo2_exec_allocabs },  { 210, (APTR)lvo_exec_freemem },
    { 216, (APTR)lvo_exec_availmem },   { 222, (APTR)lvo2_exec_allocentry },
    { 228, (APTR)lvo2_exec_freeentry }, { 234, (APTR)lvo2_exec_insert },
    { 240, (APTR)lvo2_exec_addhead },   { 246, (APTR)lvo2_exec_addtail },
    { 252, (APTR)lvo2_exec_remove },    { 258, (APTR)lvo2_exec_remhead },
    { 264, (APTR)lvo2_exec_remtail },   { 270, (APTR)lvo2_exec_enqueue },
    { 276, (APTR)lvo2_exec_findname },  { 282, (APTR)lvo2_exec_addtask },
    { 288, (APTR)lvo2_exec_remtask },   { 294, (APTR)lvo2_exec_findtask },
    { 300, (APTR)lvo2_exec_settaskpri },{ 306, (APTR)lvo2_exec_setsig },
    { 318, (APTR)lvo2_exec_wait },      { 324, (APTR)lvo2_exec_signal },
    { 330, (APTR)lvo2_exec_allocsig },  { 336, (APTR)lvo2_exec_freesig },
    { 354, (APTR)lvo2_exec_addport },   { 360, (APTR)lvo2_exec_remport },
    { 366, (APTR)lvo2_exec_putmsg },    { 372, (APTR)lvo2_exec_getmsg },
    { 378, (APTR)lvo2_exec_replymsg },  { 384, (APTR)lvo2_exec_waitport },
    { 390, (APTR)lvo2_exec_findport },  { 396, (APTR)lvo2_exec_addlib },
    { 402, (APTR)lvo2_exec_remlib },    { 408, (APTR)lvo2_exec_oldopenlib },
    { 414, (APTR)lvo_exec_closelib },   { 420, (APTR)lvo2_exec_setfunc },
    { 426, (APTR)lvo2_exec_sumlib },    { 432, (APTR)lvo2_exec_adddev },
    { 438, (APTR)lvo2_exec_remdev },    { 444, (APTR)lvo2_exec_opendev },
    { 450, (APTR)lvo2_exec_closedev },  { 456, (APTR)lvo2_exec_doio },
    { 462, (APTR)lvo2_exec_sendio },    { 468, (APTR)lvo2_exec_checkio },
    { 474, (APTR)lvo2_exec_waitio },    { 480, (APTR)lvo2_exec_abortio },
    { 486, (APTR)lvo2_exec_addres },    { 492, (APTR)lvo2_exec_remres },
    { 498, (APTR)lvo2_exec_openres },   { 522, (APTR)lvo2_exec_rawdofmt },
    { 534, (APTR)lvo2_exec_typeofmem }, { 552, (APTR)lvo_exec_openlib },
    { 558, (APTR)lvo2_exec_initsem },   { 564, (APTR)lvo2_exec_obtsem },
    { 570, (APTR)lvo2_exec_relsem },    { 576, (APTR)lvo2_exec_attsem },
    { 582, (APTR)lvo2_exec_obtsemlist },{ 588, (APTR)lvo2_exec_relsemlist },
    { 594, (APTR)lvo2_exec_findsem },   { 600, (APTR)lvo2_exec_addsem },
    { 606, (APTR)lvo2_exec_remsem },    { 624, (APTR)lvo2_exec_copymem },
    { 630, (APTR)lvo2_exec_copymem },   { 636, (APTR)lvo2_exec_cacheclru },
    { 642, (APTR)lvo2_exec_cacheclru }, { 648, (APTR)lvo2_exec_cachectrl },
    { 654, (APTR)lvo2_exec_createio },  { 660, (APTR)lvo2_exec_deleteio },
    { 666, (APTR)lvo2_exec_createport },{ 672, (APTR)lvo2_exec_deleteport },
    { 678, (APTR)lvo2_exec_obtsem },    { 684, (APTR)lvo2_exec_allocvec },
    { 690, (APTR)lvo2_exec_freevec },   { 696, (APTR)lvo2_exec_createpool },
    { 702, (APTR)lvo2_exec_deletepool },{ 708, (APTR)lvo2_exec_allocpool },
    { 714, (APTR)lvo2_exec_freepool },  { 720, (APTR)lvo2_exec_attsem },
    { 732, (APTR)lvo2_exec_stackswap }, { 762, (APTR)lvo2_exec_cachepre },
    { 768, (APTR)lvo2_exec_cachepost }, { 810, (APTR)lvo2_exec_taggedopen },
    { 828, (APTR)lvo2_exec_newminlist },
    { 30,  (APTR)lvo2_exec_supervisor },{ 72,  (APTR)lvo2_exec_initcode },
    { 108, (APTR)lvo2_exec_alert },     { 114, (APTR)lvo2_exec_debug },
    { 144, (APTR)lvo2_exec_setsr },     { 150, (APTR)lvo2_exec_superstate },
    { 156, (APTR)lvo2_exec_userstate }, { 162, (APTR)lvo2_exec_setintvec },
    { 168, (APTR)lvo2_exec_addintsrv }, { 174, (APTR)lvo2_exec_remintsrv },
    { 180, (APTR)lvo2_exec_cause },     { 312, (APTR)lvo2_exec_setexcept },
    { 342, (APTR)lvo2_exec_alloctrap }, { 348, (APTR)lvo2_exec_freetrap },
    { 528, (APTR)lvo2_exec_getcc },     { 540, (APTR)lvo2_exec_procure },
    { 546, (APTR)lvo2_exec_vacate },    { 612, (APTR)lvo2_exec_sumkick },
    { 618, (APTR)lvo2_exec_addmemlist },{ 726, (APTR)lvo2_exec_coldreboot },
    { 774, (APTR)lvo2_exec_addmemh },   { 780, (APTR)lvo2_exec_remmemh },
    { 786, (APTR)lvo2_exec_obtqvec },
};

void exec_init(void) {
    UWORD neg = 840;
    uint8_t *raw = (uint8_t *)exec_alloc_mem(neg + sizeof(struct ExecBase), MEMF_PUBLIC | MEMF_CLEAR);
    g_sysbase = (struct ExecBase *)(raw + neg);
    for (int off = 6; off <= (int)neg; off += 6) set_lvo((uint8_t *)g_sysbase, off, (APTR)lvo_exec_stub_ok);
    SET_LVOS((uint8_t *)g_sysbase, neg, g_exec_lvos);

    k68_memset(&g_root_proc, 0, sizeof(g_root_proc));
    k68_memset(&g_root_cli, 0, sizeof(g_root_cli));
    k68_memset(g_cli_setname_w, 0, sizeof(g_cli_setname_w));
    k68_memset(g_cli_cmdname_w, 0, sizeof(g_cli_cmdname_w));
    k68_memset(g_cli_prompt_w, 0, sizeof(g_cli_prompt_w));
    {
        uint8_t *sn = (uint8_t *)g_cli_setname_w;
        sn[0] = 4; sn[1] = 'S'; sn[2] = 'Y'; sn[3] = 'S'; sn[4] = ':';
        uint8_t *pr = (uint8_t *)g_cli_prompt_w;
        pr[0] = 5; pr[1] = '%'; pr[2] = 'S'; pr[3] = '>'; pr[4] = ' '; pr[5] = '\0';
    }
    g_root_proc.pr_Task.tc_Node.ln_Type = NT_PROCESS;
    g_root_proc.pr_Task.tc_Node.ln_Name = "AmigaDOS Shell";
    g_root_proc.pr_Task.tc_SigAlloc = 0x0000FFFFU;
    exec_new_list(&g_root_proc.pr_Task.tc_MemEntry, 10 /* NT_MEMORY */);
    g_root_proc.pr_MsgPort.mp_Node.ln_Type = NT_MSGPORT;
    g_root_proc.pr_MsgPort.mp_Flags = 0; /* PA_SIGNAL */
    g_root_proc.pr_MsgPort.mp_SigBit = 8;
    g_root_proc.pr_MsgPort.mp_SigTask = &g_root_proc.pr_Task;
    exec_new_list(&g_root_proc.pr_MsgPort.mp_MsgList, NT_MESSAGE);
    g_root_proc.pr_StackSize = 65536;
    g_root_proc.pr_TaskNum = 1;
    g_root_proc.pr_CLI = MKBADDR(&g_root_cli);
    exec_new_minlist(&g_root_proc.pr_LocalVars);
    g_root_cli.cli_SetName = MKBADDR(g_cli_setname_w);
    g_root_cli.cli_CommandName = MKBADDR(g_cli_cmdname_w);
    g_root_cli.cli_Prompt = MKBADDR(g_cli_prompt_w);
    g_root_cli.cli_DefaultStack = 16384;
    g_root_cli.cli_Interactive = -1;

    g_sysbase->LibNode.lib_Node.ln_Type = NT_LIBRARY;
    g_sysbase->LibNode.lib_Node.ln_Name = "exec.library";
    g_sysbase->LibNode.lib_NegSize  = neg;
    g_sysbase->LibNode.lib_PosSize  = sizeof(struct ExecBase);
    g_sysbase->LibNode.lib_Version  = 47;
    g_sysbase->LibNode.lib_Revision = 10;
    g_sysbase->LibNode.lib_IdString = "exec 47.10 (Clean-Room AmigaOS68k)";
    g_sysbase->SoftVer   = 47;
    g_sysbase->MaxLocMem = K68_SHARED_EXEC_SZ;
    g_sysbase->AttnFlags = AFF_68010|AFF_68020|AFF_68030|AFF_68040|AFF_68060|AFF_68881|AFF_68882|AFF_FPU40;
    g_sysbase->ThisTask  = &g_root_proc.pr_Task;
    g_sysbase->VBlankFrequency = 50;
    g_sysbase->PowerSupplyFrequency = 50;
    g_sysbase->ex_EClockFrequency = 709379U;
    g_sysbase->TDNestCnt = -1;
    g_sysbase->IDNestCnt = -1;

    exec_new_list(&g_sysbase->MemList, 0);
    exec_new_list(&g_sysbase->ResourceList, NT_RESOURCE);
    exec_new_list(&g_sysbase->DeviceList, NT_DEVICE);
    exec_new_list(&g_sysbase->IntrList, 0);
    exec_new_list(&g_sysbase->LibList, NT_LIBRARY);
    exec_new_list(&g_sysbase->PortList, NT_MSGPORT);
    exec_new_list(&g_sysbase->TaskReady, NT_TASK);
    exec_new_list(&g_sysbase->TaskWait, NT_TASK);
    exec_new_list(&g_sysbase->SemaphoreList, NT_SIGNALSEM);

    exec_add_tail(&g_sysbase->LibList, &g_sysbase->LibNode.lib_Node);
    exec_add_tail(&g_sysbase->TaskReady, &g_root_proc.pr_Task.tc_Node);
    exec_register_resident("exec.library", "exec 47.10", 47, NT_LIBRARY, 100);
    exec_register_resident("ramlib", "ramlib 40.2", 40, NT_TASK, 0);

    volatile uintptr_t abs_exec = ABS_EXEC_BASE_ADDR;
    *(volatile uint32_t *)abs_exec = (uint32_t)(uintptr_t)g_sysbase;
    dos_lib_init();
    extern APTR dos_GetConsoleTask(void);
    extern APTR dos_GetFileSysTask(void);
    g_root_proc.pr_ConsoleTask    = dos_GetConsoleTask();
    g_root_proc.pr_FileSystemTask = dos_GetFileSysTask();
    g_root_proc.pr_CIS = dos_Input();
    g_root_proc.pr_COS = dos_Output();
    g_root_cli.cli_StandardInput  = g_root_cli.cli_CurrentInput  = g_root_proc.pr_CIS;
    g_root_cli.cli_StandardOutput = g_root_cli.cli_CurrentOutput = g_root_proc.pr_COS;
}

static const lvo_ent_t g_dos_lvos[] = {
    { 30, (APTR)lvo2_dos_open },        { 36, (APTR)lvo2_dos_close },
    { 42, (APTR)lvo2_dos_read },        { 48, (APTR)lvo2_dos_write },
    { 54, (APTR)lvo2_dos_input },       { 60, (APTR)lvo2_dos_output },
    { 66, (APTR)lvo2_dos_seek },        { 72, (APTR)lvo2_dos_delete },
    { 78, (APTR)lvo2_dos_rename },      { 84, (APTR)lvo2_dos_lock },
    { 90, (APTR)lvo2_dos_unlock },      { 96, (APTR)lvo2_dos_duplock },
    { 102, (APTR)lvo2_dos_examine },    { 108, (APTR)lvo2_dos_exnext },
    { 114, (APTR)lvo2_dos_info },       { 120, (APTR)lvo2_dos_createdir },
    { 126, (APTR)lvo2_dos_currentdir }, { 132, (APTR)lvo2_dos_ioerr },
    { 138, (APTR)lvo2_dos_createproc }, { 144, (APTR)lvo2_dos_exit },
    { 150, (APTR)lvo2_dos_loadseg },
    { 156, (APTR)lvo2_dos_unloadseg },  { 180, (APTR)lvo2_dos_setcomment },
    { 186, (APTR)lvo2_dos_setprot },    { 192, (APTR)lvo2_dos_datestamp },
    { 198, (APTR)lvo2_dos_delay },      { 204, (APTR)lvo2_dos_waitforchar },
    { 210, (APTR)lvo2_dos_parentdir },  { 216, (APTR)lvo2_dos_isinter },
    { 222, (APTR)lvo2_dos_execute },    { 228, (APTR)lvo2_dos_allocobj },
    { 234, (APTR)lvo2_dos_freeobj },    { 294, (APTR)lvo2_dos_selin },
    { 300, (APTR)lvo2_dos_selout },     { 306, (APTR)lvo2_dos_fgetc },
    { 312, (APTR)lvo2_dos_fputc },      { 318, (APTR)lvo2_dos_ungetc },
    { 324, (APTR)lvo2_dos_fread },      { 330, (APTR)lvo2_dos_fwrite },
    { 336, (APTR)lvo2_dos_fgets },      { 342, (APTR)lvo2_dos_fputs },
    { 354, (APTR)lvo2_dos_vfprintf },   { 360, (APTR)lvo2_dos_flush },
    { 372, (APTR)lvo2_dos_duplkfh },    { 378, (APTR)lvo2_dos_openfromlk },
    { 384, (APTR)lvo2_dos_parentfh },   { 390, (APTR)lvo2_dos_examinefh },
    { 396, (APTR)lvo2_dos_setfiledate },{ 402, (APTR)lvo2_dos_namefromlk },
    { 408, (APTR)lvo2_dos_namefromfh }, { 414, (APTR)lvo2_dos_splitname },
    { 420, (APTR)lvo2_dos_samelock },   { 426, (APTR)lvo2_dos_setmode },
    { 438, (APTR)lvo2_dos_readlink },   { 444, (APTR)lvo2_dos_makelink },
    { 456, (APTR)lvo2_dos_setfilesize },{ 462, (APTR)lvo2_dos_setioerr },
    { 468, (APTR)lvo2_dos_fault },      { 474, (APTR)lvo2_dos_printfault },
    { 480, (APTR)lvo2_dos_errorrep },   { 492, (APTR)lvo2_dos_cli },
    { 498, (APTR)lvo2_dos_createnewproc },{ 504, (APTR)lvo2_dos_runcmd },
    { 534, (APTR)lvo2_dos_getargstr },  { 540, (APTR)lvo2_dos_setargstr },
    { 546, (APTR)lvo2_dos_findcliproc },{ 552, (APTR)lvo2_dos_maxcli },
    { 558, (APTR)lvo2_dos_setcurdirname },{ 564, (APTR)lvo2_dos_getcurdirname },
    { 570, (APTR)lvo2_dos_setprogname },{ 576, (APTR)lvo2_dos_getprogname },
    { 582, (APTR)lvo2_dos_setprompt },  { 588, (APTR)lvo2_dos_getprompt },
    { 594, (APTR)lvo2_dos_setprogdir }, { 600, (APTR)lvo2_dos_getprogdir },
    { 606, (APTR)lvo2_dos_systags },    { 612, (APTR)lvo2_dos_assignlock },
    { 618, (APTR)lvo2_dos_assignlate }, { 624, (APTR)lvo2_dos_assignpath },
    { 630, (APTR)lvo2_dos_assignadd },  { 636, (APTR)lvo2_dos_remassign },
    { 654, (APTR)lvo2_dos_lockdl },     { 660, (APTR)lvo2_dos_unlockdl },
    { 666, (APTR)lvo2_dos_attlockdl },  { 684, (APTR)lvo2_dos_finddose },
    { 690, (APTR)lvo2_dos_nextdose },   { 696, (APTR)lvo2_dos_makedose },
    { 702, (APTR)lvo2_dos_freedose },   { 708, (APTR)lvo2_dos_isfs },
    { 720, (APTR)lvo2_dos_relabel },    { 726, (APTR)lvo2_dos_inhibit },
    { 732, (APTR)lvo2_dos_addbufs },    { 738, (APTR)lvo2_dos_cmpdates },
    { 744, (APTR)lvo2_dos_datetostr },  { 750, (APTR)lvo2_dos_strtodate },
    { 768, (APTR)lvo2_dos_newloadseg }, { 792, (APTR)lvo2_dos_checksig },
    { 798, (APTR)lvo2_dos_readargs },   { 804, (APTR)lvo2_dos_findarg },
    { 816, (APTR)lvo2_dos_strtolong },  { 822, (APTR)lvo2_dos_matchfirst },
    { 828, (APTR)lvo2_dos_matchnext },  { 834, (APTR)lvo2_dos_matchend },
    { 840, (APTR)lvo2_dos_parsepat },   { 846, (APTR)lvo2_dos_matchpat },
    { 858, (APTR)lvo2_dos_freeargs },   { 870, (APTR)lvo2_dos_filepart },
    { 876, (APTR)lvo2_dos_pathpart },   { 882, (APTR)lvo2_dos_addpart },
    { 900, (APTR)lvo2_dos_setvar },     { 906, (APTR)lvo2_dos_getvar },
    { 912, (APTR)lvo2_dos_delvar },     { 918, (APTR)lvo2_dos_findvar },
    { 942, (APTR)lvo2_dos_writechars }, { 948, (APTR)lvo_dos_puts },
    { 954, (APTR)lvo2_dos_vprintf },    { 966, (APTR)lvo2_dos_parsepatnc },
    { 972, (APTR)lvo2_dos_matchpatnc }, { 984, (APTR)lvo2_dos_samedev },
    { 1026, (APTR)lvo2_dos_getcurdir }, { 1032, (APTR)lvo2_dos_getfilesize },
    { 1038, (APTR)lvo2_dos_chpos },     { 1128, (APTR)lvo2_dos_puterrstr },
    { 1134, (APTR)lvo2_dos_errout },    { 1140, (APTR)lvo2_dos_selerr },
    { 174, (APTR)lvo2_dos_devproc },    { 348, (APTR)lvo2_dos_vfwritef },
    { 366, (APTR)lvo2_dos_setvbuf },    { 432, (APTR)lvo2_dos_exall },
    { 450, (APTR)lvo2_dos_chgmode },    { 510, (APTR)lvo2_dos_getcontask },
    { 516, (APTR)lvo2_dos_setcontask }, { 522, (APTR)lvo2_dos_getfstask },
    { 528, (APTR)lvo2_dos_setfstask },  { 642, (APTR)lvo2_dos_getdevproc },
    { 648, (APTR)lvo2_dos_freedevproc },{ 810, (APTR)lvo2_dos_readitem },
    { 888, (APTR)lvo2_dos_startnot },   { 894, (APTR)lvo2_dos_endnot },
    { 990, (APTR)lvo2_dos_exallend },   { 996, (APTR)lvo2_dos_setowner },
    { 240, (APTR)lvo2_dos_dopkt },      { 246, (APTR)lvo2_dos_sendpkt },
    { 252, (APTR)lvo2_dos_waitpkt },    { 258, (APTR)lvo2_dos_replypkt },
    { 264, (APTR)lvo2_dos_abortpkt },   { 270, (APTR)lvo2_dos_lockrec },
    { 276, (APTR)lvo2_dos_lockrecs },   { 282, (APTR)lvo2_dos_unlockrec },
    { 288, (APTR)lvo2_dos_unlockrecs }, { 672, (APTR)lvo2_dos_remdose },
    { 678, (APTR)lvo2_dos_adddose },    { 714, (APTR)lvo2_dos_format },
    { 756, (APTR)lvo2_dos_intloadseg }, { 762, (APTR)lvo2_dos_intunloadseg },
    { 774, (APTR)lvo2_dos_addseg },     { 780, (APTR)lvo2_dos_findseg },
    { 786, (APTR)lvo2_dos_remseg },     { 930, (APTR)lvo2_dos_cliinitnew },
    { 936, (APTR)lvo2_dos_cliinitrun }, { 1014,(APTR)lvo2_dos_volreqhook },
    { 1152,(APTR)lvo2_dos_doshellmeth },{ 1158,(APTR)lvo2_dos_scanstack },
};

static const lvo_ent_t g_util_lvos[] = {
    { 30, (APTR)lvo2_util_findtag },    { 36, (APTR)lvo2_util_gettag },
    { 42, (APTR)lvo2_util_packbool },   { 48, (APTR)lvo2_util_nexttag },
    { 54, (APTR)lvo2_util_filterchg },  { 60, (APTR)lvo2_util_maptags },
    { 66, (APTR)lvo2_util_alloctags },  { 72, (APTR)lvo2_util_clonetags },
    { 78, (APTR)lvo2_util_freetags },   { 84, (APTR)lvo2_util_refclone },
    { 90, (APTR)lvo2_util_taginarr },   { 96, (APTR)lvo2_util_filtertag },
    { 102, (APTR)lvo2_util_callhook },  { 120, (APTR)lvo2_util_amiga2date },
    { 126, (APTR)lvo2_util_date2amiga },{ 132, (APTR)lvo2_util_checkdate },
    { 138, (APTR)lvo2_util_smult32 },   { 144, (APTR)lvo2_util_umult32 },
    { 150, (APTR)lvo2_util_sdivmod32 }, { 156, (APTR)lvo2_util_udivmod32 },
    { 162, (APTR)lvo_util_stricmp },    { 168, (APTR)lvo2_util_strnicmp },
    { 174, (APTR)lvo2_util_toupper },   { 180, (APTR)lvo2_util_tolower },
    { 186, (APTR)lvo2_util_applytag },  { 198, (APTR)lvo2_util_smult64 },
    { 204, (APTR)lvo2_util_umult64 },   { 210, (APTR)lvo2_util_packstruct },
    { 216, (APTR)lvo2_util_unpackstruct },{ 222, (APTR)lvo2_util_addno },
    { 228, (APTR)lvo2_util_allocno },   { 234, (APTR)lvo2_util_attremno },
    { 240, (APTR)lvo2_util_findno },    { 246, (APTR)lvo2_util_freeno },
    { 252, (APTR)lvo2_util_noname },    { 258, (APTR)lvo2_util_relno },
    { 264, (APTR)lvo2_util_remno },     { 270, (APTR)lvo2_util_uniqueid },
    { 312, (APTR)lvo2_util_vsnprintf }, { 438, (APTR)lvo2_util_strncpy },
    { 444, (APTR)lvo2_util_strncat },   { 450, (APTR)lvo2_util_sdivmod64 },
    { 456, (APTR)lvo2_util_udivmod64 },
};

static const lvo_ent_t g_ffp_lvos[] = {
    { 30, (APTR)lvo2_ffp_fix }, { 36, (APTR)lvo2_ffp_flt }, { 42, (APTR)lvo2_ffp_cmp }, { 48, (APTR)lvo2_ffp_tst },
    { 54, (APTR)lvo2_ffp_abs }, { 60, (APTR)lvo2_ffp_neg }, { 66, (APTR)lvo2_ffp_add }, { 72, (APTR)lvo2_ffp_sub },
    { 78, (APTR)lvo2_ffp_mul }, { 84, (APTR)lvo2_ffp_div }, { 90, (APTR)lvo2_ffp_floor }, { 96, (APTR)lvo2_ffp_ceil },
};
static const lvo_ent_t g_mt_lvos[] = {
    { 30, (APTR)lvo2_mt_atan }, { 36, (APTR)lvo2_mt_sin }, { 42, (APTR)lvo2_mt_cos }, { 48, (APTR)lvo2_mt_tan },
    { 54, (APTR)lvo2_mt_sincos }, { 60, (APTR)lvo2_mt_sinh }, { 66, (APTR)lvo2_mt_cosh }, { 72, (APTR)lvo2_mt_tanh },
    { 78, (APTR)lvo2_mt_exp }, { 84, (APTR)lvo2_mt_log }, { 90, (APTR)lvo2_mt_pow }, { 96, (APTR)lvo2_mt_sqrt },
    { 102, (APTR)lvo2_mt_tieee }, { 108, (APTR)lvo2_mt_fieee }, { 114, (APTR)lvo2_mt_asin }, { 120, (APTR)lvo2_mt_acos },
    { 126, (APTR)lvo2_mt_log10 },
};
static const lvo_ent_t g_isb_lvos[] = {
    { 30, (APTR)lvo2_isb_fix }, { 36, (APTR)lvo2_isb_flt }, { 42, (APTR)lvo2_isb_cmp }, { 48, (APTR)lvo2_isb_tst },
    { 54, (APTR)lvo2_isb_abs }, { 60, (APTR)lvo2_isb_neg }, { 66, (APTR)lvo2_isb_add }, { 72, (APTR)lvo2_isb_sub },
    { 78, (APTR)lvo2_isb_mul }, { 84, (APTR)lvo2_isb_div }, { 90, (APTR)lvo2_isb_floor }, { 96, (APTR)lvo2_isb_ceil },
};
static const lvo_ent_t g_ist_lvos[] = {
    { 30, (APTR)lvo2_ist_atan }, { 36, (APTR)lvo2_ist_sin }, { 42, (APTR)lvo2_ist_cos }, { 48, (APTR)lvo2_ist_tan },
    { 54, (APTR)lvo2_ist_sincos }, { 60, (APTR)lvo2_ist_sinh }, { 66, (APTR)lvo2_ist_cosh }, { 72, (APTR)lvo2_ist_tanh },
    { 78, (APTR)lvo2_ist_exp }, { 84, (APTR)lvo2_ist_log }, { 90, (APTR)lvo2_ist_pow }, { 96, (APTR)lvo2_ist_sqrt },
    { 102, (APTR)lvo2_ist_tieee }, { 108, (APTR)lvo2_ist_fieee }, { 114, (APTR)lvo2_ist_asin }, { 120, (APTR)lvo2_ist_acos },
    { 126, (APTR)lvo2_ist_log10 },
};
static const lvo_ent_t g_idb_lvos[] = {
    { 30, (APTR)lvo2_idb_fix }, { 36, (APTR)lvo2_idb_flt }, { 42, (APTR)lvo2_idb_cmp }, { 48, (APTR)lvo2_idb_tst },
    { 54, (APTR)lvo2_idb_abs }, { 60, (APTR)lvo2_idb_neg }, { 66, (APTR)lvo2_idb_add }, { 72, (APTR)lvo2_idb_sub },
    { 78, (APTR)lvo2_idb_mul }, { 84, (APTR)lvo2_idb_div }, { 90, (APTR)lvo2_idb_floor }, { 96, (APTR)lvo2_idb_ceil },
};
static const lvo_ent_t g_idt_lvos[] = {
    { 30, (APTR)lvo2_idt_atan }, { 36, (APTR)lvo2_idt_sin }, { 42, (APTR)lvo2_idt_cos }, { 48, (APTR)lvo2_idt_tan },
    { 54, (APTR)lvo2_idt_sincos }, { 60, (APTR)lvo2_idt_sinh }, { 66, (APTR)lvo2_idt_cosh }, { 72, (APTR)lvo2_idt_tanh },
    { 78, (APTR)lvo2_idt_exp }, { 84, (APTR)lvo2_idt_log }, { 90, (APTR)lvo2_idt_pow }, { 96, (APTR)lvo2_idt_sqrt },
    { 102, (APTR)lvo2_idt_tieee }, { 108, (APTR)lvo2_idt_fieee }, { 114, (APTR)lvo2_idt_asin }, { 120, (APTR)lvo2_idt_acos },
    { 126, (APTR)lvo2_idt_log10 },
};

static const lvo_ent_t g_gfx_lvos[] = {
    { 60, (APTR)lvo2_gfx_text },     { 54, (APTR)lvo2_gfx_textlen },
    { 66, (APTR)lvo2_gfx_setfont },  { 72, (APTR)lvo_gfx_openfont },
    { 78, (APTR)lvo_gfx_closefont }, { 198, (APTR)lvo2_gfx_initrp },
    { 240, (APTR)lvo2_gfx_move },    { 246, (APTR)lvo2_gfx_draw },
    { 288, (APTR)lvo2_gfx_setrgb4 }, { 306, (APTR)lvo_gfx_rectfill },
    { 342, (APTR)lvo_gfx_setapen },  { 348, (APTR)lvo2_gfx_setbpen },
    { 354, (APTR)lvo2_gfx_setdrmd }, { 390, (APTR)lvo2_gfx_initbm },
    { 570, (APTR)lvo2_gfx_getcm },   { 576, (APTR)lvo2_gfx_freecm },
    { 582, (APTR)lvo2_gfx_getrgb4 }, { 192, (APTR)lvo2_gfx_loadrgb4 },
    { 852, (APTR)lvo2_gfx_setrgb32 },{ 918, (APTR)lvo2_gfx_allocbm },
    { 924, (APTR)lvo2_gfx_freebm },  { 840, (APTR)lvo2_gfx_obtbest },
    { 948, (APTR)lvo2_gfx_relpen },  { 954, (APTR)lvo2_gfx_obtpen },
    { 960, (APTR)lvo2_gfx_getbmattr },
    { 1050, (APTR)lvo2_gfx_bestmode },
    { 714, (APTR)lvo2_gfx_openmon }, { 720, (APTR)lvo2_gfx_closemon },
    { 726, (APTR)lvo2_gfx_finddi },  { 732, (APTR)lvo2_gfx_nextdi },
    { 756, (APTR)lvo2_gfx_getdid },  { 792, (APTR)lvo2_gfx_getvpmid },
    { 798, (APTR)lvo2_gfx_modena },
    { 84, (APTR)lvo2_gfx_asksoft },  { 90, (APTR)lvo2_gfx_setsoft },
    { 480, (APTR)lvo2_gfx_addfont }, { 486, (APTR)lvo2_gfx_remfont },
    { 690, (APTR)lvo2_gfx_textext }, { 696, (APTR)lvo2_gfx_textfit },
    { 762, (APTR)lvo2_gfx_fontext }, { 816, (APTR)lvo2_gfx_extfont },
    { 822, (APTR)lvo2_gfx_stripfnt },
    { 30,  (APTR)lvo2_gfx_bltbm },   { 36,  (APTR)lvo2_gfx_blttmpl },
    { 228, (APTR)lvo2_gfx_waitblit },{ 270, (APTR)lvo2_gfx_waittof },
    { 300, (APTR)lvo2_gfx_bltclear },{ 312, (APTR)lvo2_gfx_bltpat },
    { 318, (APTR)lvo2_gfx_readpx },  { 324, (APTR)lvo2_gfx_writepx },
    { 336, (APTR)lvo2_gfx_polydraw },{ 456, (APTR)lvo2_gfx_ownblit },
    { 462, (APTR)lvo2_gfx_disownblit },{ 492, (APTR)lvo2_gfx_allocrast },
    { 498, (APTR)lvo2_gfx_freerast },{ 552, (APTR)lvo2_gfx_clipblit },
    { 606, (APTR)lvo2_gfx_bltbmrp }, { 768, (APTR)lvo2_gfx_rdpxline8 },
    { 774, (APTR)lvo2_gfx_wrpxline8 },{ 780, (APTR)lvo2_gfx_rdpxarr8 },
    { 786, (APTR)lvo2_gfx_wrpxarr8 },{ 882, (APTR)lvo2_gfx_loadrgb32 },
    { 900, (APTR)lvo2_gfx_getrgb32 },{ 1056,(APTR)lvo2_gfx_wrchunky },
    { 42,  (APTR)lvo2_gfx_cleareol },{ 48,  (APTR)lvo2_gfx_clearscr },
    { 180, (APTR)lvo2_gfx_drawell }, { 234, (APTR)lvo2_gfx_setrast },
    { 252, (APTR)lvo2_gfx_areamove },{ 258, (APTR)lvo2_gfx_areadraw },
    { 264, (APTR)lvo2_gfx_areaend }, { 282, (APTR)lvo2_gfx_initarea },
    { 396, (APTR)lvo2_gfx_scrollrp },{ 402, (APTR)lvo2_gfx_waitbovp },
    { 432, (APTR)lvo2_gfx_locklrom },{ 438, (APTR)lvo2_gfx_unlocklrom },
    { 504, (APTR)lvo2_gfx_andrectrgn },{ 510,(APTR)lvo2_gfx_orrectrgn },
    { 516, (APTR)lvo2_gfx_newrgn },  { 522, (APTR)lvo2_gfx_clrrectrgn },
    { 528, (APTR)lvo2_gfx_clrrgn },  { 534, (APTR)lvo2_gfx_disprgn },
    { 630, (APTR)lvo2_gfx_setrgb4cm },{ 810,(APTR)lvo2_gfx_eraserect },
    { 858, (APTR)lvo2_gfx_getapen }, { 864, (APTR)lvo2_gfx_getbpen },
    { 870, (APTR)lvo2_gfx_getdrmd }, { 876, (APTR)lvo2_gfx_getolpen },
    { 894, (APTR)lvo2_gfx_setabpendrmd },
    { 96,  (APTR)lvo2_gfx_addbob },     { 102, (APTR)lvo2_gfx_addvsprite },
    { 108, (APTR)lvo2_gfx_docollision },{ 114, (APTR)lvo2_gfx_drawglist },
    { 120, (APTR)lvo2_gfx_initgels },   { 126, (APTR)lvo2_gfx_initmasks },
    { 132, (APTR)lvo2_gfx_remibob },    { 138, (APTR)lvo2_gfx_remvsprite },
    { 144, (APTR)lvo2_gfx_setcoll },    { 150, (APTR)lvo2_gfx_sortglist },
    { 156, (APTR)lvo2_gfx_addanimob },  { 162, (APTR)lvo2_gfx_animate },
    { 168, (APTR)lvo2_gfx_getgbuff },   { 174, (APTR)lvo2_gfx_initgmasks },
    { 186, (APTR)lvo2_gfx_areaell },    { 204, (APTR)lvo2_gfx_initvport },
    { 210, (APTR)lvo2_gfx_mrgcop },     { 216, (APTR)lvo2_gfx_makevport },
    { 222, (APTR)lvo2_gfx_loadview },   { 276, (APTR)lvo2_gfx_qblit },
    { 294, (APTR)lvo2_gfx_qbsblit },    { 330, (APTR)lvo2_gfx_flood },
    { 360, (APTR)lvo2_gfx_initview },   { 366, (APTR)lvo2_gfx_cbump },
    { 372, (APTR)lvo2_gfx_cmove },      { 378, (APTR)lvo2_gfx_cwait },
    { 384, (APTR)lvo2_gfx_vbeampos },   { 408, (APTR)lvo2_gfx_getsprite },
    { 414, (APTR)lvo2_gfx_freesprite }, { 420, (APTR)lvo2_gfx_chgsprite },
    { 426, (APTR)lvo2_gfx_movsprite },  { 444, (APTR)lvo2_gfx_syncsbm },
    { 450, (APTR)lvo2_gfx_copysbm },    { 468, (APTR)lvo2_gfx_inittmpras },
    { 474, (APTR)lvo2_gfx_askfont },    { 540, (APTR)lvo2_gfx_freevpcl },
    { 546, (APTR)lvo2_gfx_freecopl },   { 558, (APTR)lvo2_gfx_xorrectrgn },
    { 564, (APTR)lvo2_gfx_freecprl },   { 588, (APTR)lvo2_gfx_scrollvp },
    { 594, (APTR)lvo2_gfx_ucopinit },   { 600, (APTR)lvo2_gfx_freegbuff },
    { 612, (APTR)lvo2_gfx_orrgnrgn },   { 618, (APTR)lvo2_gfx_xorrgnrgn },
    { 624, (APTR)lvo2_gfx_andrgnrgn },  { 636, (APTR)lvo2_gfx_bltmaskrp },
    { 654, (APTR)lvo2_gfx_attlocklrom },{ 660, (APTR)lvo2_gfx_gfxnew },
    { 666, (APTR)lvo2_gfx_gfxfree },    { 672, (APTR)lvo2_gfx_gfxassoc },
    { 678, (APTR)lvo2_gfx_bmscale },    { 684, (APTR)lvo2_gfx_scalerdiv },
    { 702, (APTR)lvo2_gfx_gfxlookup },  { 708, (APTR)lvo2_gfx_vidctrl },
    { 804, (APTR)lvo2_gfx_weightam },   { 828, (APTR)lvo2_gfx_calcivg },
    { 834, (APTR)lvo2_gfx_attpalex },   { 888, (APTR)lvo2_gfx_setchiprev },
    { 930, (APTR)lvo2_gfx_getextspr },  { 936, (APTR)lvo2_gfx_coercemode },
    { 942, (APTR)lvo2_gfx_chgvpbm },    { 966, (APTR)lvo2_gfx_allocdbuf },
    { 972, (APTR)lvo2_gfx_freedbuf },   { 978, (APTR)lvo2_gfx_setolpen },
    { 984, (APTR)lvo2_gfx_setwritemsk },{ 990, (APTR)lvo2_gfx_setmaxpen },
    { 996, (APTR)lvo2_gfx_setrgb32cm }, { 1002,(APTR)lvo2_gfx_scrollrpbf },
    { 1008,(APTR)lvo2_gfx_findcolor },  { 1020,(APTR)lvo2_gfx_allocsprdata },
    { 1026,(APTR)lvo2_gfx_chgextspr },  { 1032,(APTR)lvo2_gfx_freesprdata },
    { 1038,(APTR)lvo2_gfx_setrpattrs }, { 1044,(APTR)lvo2_gfx_getrpattrs },
};

static const lvo_ent_t g_cgx_lvos[] = {
    { 54,  (APTR)lvo2_cgx_iscyber },   { 60,  (APTR)lvo2_cgx_bestid },
    { 66,  (APTR)lvo2_cgx_modereq },   { 72,  (APTR)lvo2_cgx_alloclist },
    { 78,  (APTR)lvo2_cgx_freelist },  { 90,  (APTR)lvo2_cgx_scale },
    { 96,  (APTR)lvo2_cgx_mapattr },   { 102, (APTR)lvo2_cgx_idattr },
    { 108, (APTR)lvo2_cgx_readrgb },   { 114, (APTR)lvo2_cgx_writergb },
    { 120, (APTR)lvo2_cgx_readpa },    { 126, (APTR)lvo2_cgx_writepa },
    { 132, (APTR)lvo2_cgx_movepa },    { 144, (APTR)lvo2_cgx_invertpa },
    { 150, (APTR)lvo2_cgx_fillpa },    { 156, (APTR)lvo2_cgx_cdraw },
    { 162, (APTR)lvo2_cgx_vidctrl },   { 168, (APTR)lvo2_cgx_lockbm },
    { 174, (APTR)lvo2_cgx_unlockbm },  { 180, (APTR)lvo2_cgx_unlockbmt },
    { 186, (APTR)lvo2_cgx_extract },   { 198, (APTR)lvo2_cgx_writelut },
    { 216, (APTR)lvo2_cgx_writepaa },  { 222, (APTR)lvo2_cgx_blttmpla },
    { 228, (APTR)lvo2_cgx_procpa },    { 234, (APTR)lvo2_cgx_bltbma },
    { 240, (APTR)lvo2_cgx_bltbmrpa },  { 252, (APTR)lvo2_cgx_scalepaa },
    { 258, (APTR)lvo2_cgx_scalemrpa },
};

static const lvo_ent_t g_p96_lvos[] = {
    { 30,  (APTR)lvo2_p96_allocbm },   { 36,  (APTR)lvo2_p96_freebm },
    { 42,  (APTR)lvo2_p96_getbmattr }, { 48,  (APTR)lvo2_p96_lockbm },
    { 54,  (APTR)lvo2_p96_unlockbm },  { 60,  (APTR)lvo2_p96_bestid },
    { 66,  (APTR)lvo2_p96_reqid },     { 72,  (APTR)lvo2_p96_alloclist },
    { 78,  (APTR)lvo2_p96_freelist },  { 84,  (APTR)lvo2_p96_idattr },
    { 90,  (APTR)lvo2_p96_openscr },   { 96,  (APTR)lvo2_p96_closescr },
    { 102, (APTR)lvo2_p96_writepa },   { 108, (APTR)lvo2_p96_readpa },
    { 114, (APTR)lvo2_p96_writepx },   { 120, (APTR)lvo2_p96_readpx },
    { 126, (APTR)lvo2_p96_rectfill },  { 132, (APTR)lvo2_p96_writetc },
    { 138, (APTR)lvo2_p96_readtc },    { 144, (APTR)lvo2_p96_pipopen },
    { 150, (APTR)lvo2_p96_pipclose },  { 156, (APTR)lvo2_p96_pipset },
    { 162, (APTR)lvo2_p96_pipget },    { 168, (APTR)lvo2_p96_pipgetmsg },
    { 174, (APTR)lvo2_p96_piprepmsg }, { 180, (APTR)lvo2_p96_getrtg },
    { 186, (APTR)lvo2_p96_getboard },  { 192, (APTR)lvo2_p96_encode },
};

static const lvo_ent_t g_ahi_lvos[] = {
    { 42,  (APTR)lvo2_ahi_alloc },     { 48,  (APTR)lvo2_ahi_free },
    { 60,  (APTR)lvo2_ahi_ctrl },      { 66,  (APTR)lvo2_ahi_setvol },
    { 72,  (APTR)lvo2_ahi_setfreq },   { 78,  (APTR)lvo2_ahi_setsnd },
    { 84,  (APTR)lvo2_ahi_seteff },    { 90,  (APTR)lvo2_ahi_loadsnd },
    { 96,  (APTR)lvo2_ahi_unloadsnd }, { 102, (APTR)lvo2_ahi_nextid },
    { 108, (APTR)lvo2_ahi_getattrs },  { 114, (APTR)lvo2_ahi_bestid },
    { 120, (APTR)lvo2_ahi_allocreq },  { 126, (APTR)lvo2_ahi_req },
    { 132, (APTR)lvo2_ahi_freereq },   { 138, (APTR)lvo2_ahi_play },
    { 144, (APTR)lvo2_ahi_framesz },   { 150, (APTR)lvo2_ahi_addmode },
    { 156, (APTR)lvo2_ahi_remmode },   { 162, (APTR)lvo2_ahi_loadfile },
};

static const lvo_ent_t g_ahisub_lvos[] = {
    { 30,  (APTR)lvo2_ahisub_alloc },   { 36,  (APTR)lvo2_ahisub_free },
    { 42,  (APTR)lvo2_ahisub_dis },     { 48,  (APTR)lvo2_ahisub_en },
    { 54,  (APTR)lvo2_ahisub_start },   { 60,  (APTR)lvo2_ahisub_upd },
    { 66,  (APTR)lvo2_ahisub_stop },    { 72,  (APTR)lvo2_ahisub_setvol },
    { 78,  (APTR)lvo2_ahisub_setfreq }, { 84,  (APTR)lvo2_ahisub_setsnd },
    { 90,  (APTR)lvo2_ahisub_seteff },  { 96,  (APTR)lvo2_ahisub_load },
    { 102, (APTR)lvo2_ahisub_unload },  { 108, (APTR)lvo2_ahisub_getattr },
    { 114, (APTR)lvo2_ahisub_hwctrl },
};

static const lvo_ent_t g_camd_lvos[] = {
    { 30,  (APTR)lvo2_camd_lock },       { 36,  (APTR)lvo2_camd_unlock },
    { 42,  (APTR)lvo2_camd_createmidi }, { 48,  (APTR)lvo2_camd_delmidi },
    { 54,  (APTR)lvo2_camd_setmidi },    { 60,  (APTR)lvo2_camd_getmidi },
    { 66,  (APTR)lvo2_camd_nextmidi },   { 72,  (APTR)lvo2_camd_findmidi },
    { 78,  (APTR)lvo2_camd_flushmidi },  { 84,  (APTR)lvo2_camd_addlink },
    { 90,  (APTR)lvo2_camd_remlink },    { 96,  (APTR)lvo2_camd_setlink },
    { 102, (APTR)lvo2_camd_getlink },    { 108, (APTR)lvo2_camd_nextcllk },
    { 114, (APTR)lvo2_camd_nextmdlk },   { 120, (APTR)lvo2_camd_lkconn },
    { 126, (APTR)lvo2_camd_nextcl },     { 132, (APTR)lvo2_camd_findcl },
    { 138, (APTR)lvo2_camd_putmidi },    { 144, (APTR)lvo2_camd_getmidi_m },
    { 150, (APTR)lvo2_camd_waitmidi },   { 156, (APTR)lvo2_camd_putsysex },
    { 162, (APTR)lvo2_camd_getsysex },   { 168, (APTR)lvo2_camd_qsysex },
    { 174, (APTR)lvo2_camd_skipsysex },  { 180, (APTR)lvo2_camd_geterr },
    { 186, (APTR)lvo2_camd_msgtype },    { 192, (APTR)lvo2_camd_msglen },
    { 198, (APTR)lvo2_camd_parsemidi },  { 204, (APTR)lvo2_camd_opendev },
    { 210, (APTR)lvo2_camd_closedev },   { 216, (APTR)lvo2_camd_rethink },
    { 222, (APTR)lvo2_camd_startnot },   { 228, (APTR)lvo2_camd_endnot },
};

static const lvo_ent_t g_scanner_lvos[] = {
    { 42, (APTR)lvo2_scan_getprefs },  { 48, (APTR)lvo2_scan_setprefs },
    { 54, (APTR)lvo2_scan_discover },  { 60, (APTR)lvo2_scan_acquire },
    { 66, (APTR)lvo2_scan_cropscale }, { 72, (APTR)lvo2_scan_savefmt },
    { 78, (APTR)lvo2_scan_savepdf },   { 84, (APTR)lvo2_scan_copyprn },
};

static const lvo_ent_t g_df_lvos[] = {
    { 30, (APTR)lvo_df_open },       { 36, (APTR)lvo_df_avail },
    { 42, (APTR)lvo2_df_newfc },     { 48, (APTR)lvo2_df_dispfc },
    { 54, (APTR)lvo2_df_scaled },    { 60, (APTR)lvo2_df_getctrl },
    { 66, (APTR)lvo2_df_setctrl },    { 72, (APTR)lvo2_df_eopen },
    { 78, (APTR)lvo2_df_eclose },    { 84, (APTR)lvo2_df_eset },
    { 90, (APTR)lvo2_df_eobtain },   { 96, (APTR)lvo2_df_erelease },
    { 102, (APTR)lvo2_df_openout },  { 108, (APTR)lvo2_df_closeout },
    { 114, (APTR)lvo2_df_writefc },  { 120, (APTR)lvo2_df_writehdr },
    { 126, (APTR)lvo2_df_charset },
};

static const lvo_ent_t g_bullet_lvos[] = {
    { 30, (APTR)lvo_bullet_open },   { 36, (APTR)lvo_bullet_close },
    { 42, (APTR)lvo2_bul_setinfo },  { 48, (APTR)lvo2_bul_obtain },
    { 54, (APTR)lvo2_bul_release },
};

static const lvo_ent_t g_layers_lvos[] = {
    { 48, (APTR)lvo2_lay_upfront },  { 54, (APTR)lvo2_lay_behind },
    { 90, (APTR)lvo2_lay_del },      { 120, (APTR)lvo2_lay_lockinfo },
    { 132, (APTR)lvo2_lay_which },   { 138, (APTR)lvo2_lay_unlockinf },
    { 144, (APTR)lvo_layers_newinfo },{ 150, (APTR)lvo2_lay_dispose },
    { 36, (APTR)lvo2_lay_cr_up },    { 42, (APTR)lvo2_lay_cr_bh },
    { 60, (APTR)lvo2_lay_move },     { 66, (APTR)lvo2_lay_size },
    { 72, (APTR)lvo2_lay_scroll },   { 78, (APTR)lvo2_lay_begupd },
    { 84, (APTR)lvo2_lay_endupd },   { 96, (APTR)lvo2_lay_lock },
    { 102, (APTR)lvo2_lay_unlock },  { 108, (APTR)lvo2_lay_lockall },
    { 114, (APTR)lvo2_lay_unlockall },{ 174, (APTR)lvo2_lay_instclip },
    { 180, (APTR)lvo2_lay_movesize },
    { 30,  (APTR)lvo2_lay_init },       { 126, (APTR)lvo2_lay_swapbits },
    { 156, (APTR)lvo2_lay_fatten },     { 162, (APTR)lvo2_lay_thin },
    { 168, (APTR)lvo2_lay_moveinfront },{ 186, (APTR)lvo2_lay_cruphook },
    { 192, (APTR)lvo2_lay_crbhhook },   { 198, (APTR)lvo2_lay_insthook },
    { 204, (APTR)lvo2_lay_instlihook }, { 210, (APTR)lvo2_lay_sortcr },
    { 216, (APTR)lvo2_lay_dohookcr },   { 222, (APTR)lvo2_lay_occluded },
    { 228, (APTR)lvo2_lay_hide },       { 234, (APTR)lvo2_lay_show },
    { 240, (APTR)lvo2_lay_setbounds },
};

static const lvo_ent_t g_int_lvos[] = {
    { 54, (APTR)lvo2_int_clrmenu },  { 66, (APTR)lvo_int_closescr },
    { 72, (APTR)lvo_int_closewin },  { 84, (APTR)lvo2_int_curtime },
    { 96, (APTR)lvo2_int_beep },     { 102, (APTR)lvo2_int_dblclk },
    { 144, (APTR)lvo2_int_itemaddr },{ 150, (APTR)lvo2_int_modidcmp },
    { 168, (APTR)lvo2_int_movewin }, { 180, (APTR)lvo2_int_offmenu },
    { 192, (APTR)lvo2_int_onmenu },  { 198, (APTR)lvo2_int_openscr_o },
    { 204, (APTR)lvo2_int_openwin_o },{ 246, (APTR)lvo2_int_scrback },
    { 252, (APTR)lvo2_int_scrfront },{ 264, (APTR)lvo2_int_setmenu },
    { 276, (APTR)lvo2_int_setwt },   { 288, (APTR)lvo2_int_sizewin },
    { 306, (APTR)lvo2_int_winback }, { 312, (APTR)lvo2_int_winfront },
    { 318, (APTR)lvo2_int_winlim },  { 354, (APTR)lvo2_int_begref },
    { 366, (APTR)lvo2_int_endref },  { 450, (APTR)lvo2_int_actwin },
    { 456, (APTR)lvo2_int_refwinf }, { 486, (APTR)lvo2_int_chgbox },
    { 510, (APTR)lvo2_int_lockpub }, { 516, (APTR)lvo2_int_unlockpub },
    { 588, (APTR)lvo2_int_easyreq }, { 606, (APTR)lvo_int_openwin },
    { 612, (APTR)lvo_int_openscr },  { 636, (APTR)lvo2_int_newobj },
    { 642, (APTR)lvo2_int_dispobj }, { 648, (APTR)lvo2_int_setattrs },
    { 654, (APTR)lvo2_int_getattr }, { 660, (APTR)lvo2_int_setgadattrs },
    { 666, (APTR)lvo2_int_nextobj }, { 678, (APTR)lvo2_int_makeclass },
    { 684, (APTR)lvo2_int_addclass },{ 690, (APTR)lvo2_int_getdri },
    { 696, (APTR)lvo2_int_freedri }, { 702, (APTR)lvo2_int_resetmenu },
    { 708, (APTR)lvo2_int_remclass },{ 714, (APTR)lvo2_int_freeclass },
    { 42, (APTR)lvo2_int_addgad },   { 60, (APTR)lvo2_int_clrptr },
    { 78, (APTR)lvo2_int_closewb },  { 108, (APTR)lvo2_int_drawborder },
    { 114, (APTR)lvo2_int_drawimage },{ 156, (APTR)lvo2_int_modprop },
    { 174, (APTR)lvo2_int_offgad },  { 186, (APTR)lvo2_int_ongad },
    { 210, (APTR)lvo2_int_openwb },  { 216, (APTR)lvo2_int_printitext },
    { 222, (APTR)lvo2_int_refgads }, { 228, (APTR)lvo2_int_remgad },
    { 234, (APTR)lvo2_int_repmouse },{ 270, (APTR)lvo2_int_setptr },
    { 282, (APTR)lvo2_int_showtitle },{ 294, (APTR)lvo2_int_viewaddr },
    { 300, (APTR)lvo2_int_vpaddr },  { 330, (APTR)lvo2_int_itlen },
    { 336, (APTR)lvo2_int_wbback },  { 342, (APTR)lvo2_int_wbfront },
    { 348, (APTR)lvo2_int_autoreq }, { 396, (APTR)lvo2_int_allocrem },
    { 408, (APTR)lvo2_int_freerem }, { 414, (APTR)lvo2_int_lockibase },
    { 420, (APTR)lvo2_int_unlockibase },{ 426, (APTR)lvo2_int_getscrdata },
    { 432, (APTR)lvo2_int_refglist },{ 438, (APTR)lvo2_int_addglist },
    { 444, (APTR)lvo2_int_remglist },{ 462, (APTR)lvo2_int_actgad },
    { 468, (APTR)lvo2_int_newmodprop },{ 504, (APTR)lvo2_int_zipwin },
    { 582, (APTR)lvo2_int_getdefpub },{ 594, (APTR)lvo2_int_buildez },
    { 600, (APTR)lvo2_int_sysreqh }, { 618, (APTR)lvo2_int_drawimgst },
    { 810, (APTR)lvo2_int_dogadmeth },{ 816, (APTR)lvo2_int_setwinptr },
    { 30,  (APTR)lvo2_int_openint },    { 36,  (APTR)lvo2_int_intuition },
    { 48,  (APTR)lvo2_int_clrdmreq },   { 90,  (APTR)lvo2_int_dispalert },
    { 120, (APTR)lvo2_int_endreq },     { 126, (APTR)lvo2_int_getdefprefs },
    { 132, (APTR)lvo2_int_getprefs },   { 138, (APTR)lvo2_int_initreq },
    { 162, (APTR)lvo2_int_movescr },    { 240, (APTR)lvo2_int_request },
    { 258, (APTR)lvo2_int_setdmreq },   { 324, (APTR)lvo2_int_setprefs },
    { 360, (APTR)lvo2_int_buildsysreq },{ 372, (APTR)lvo2_int_freesysreq },
    { 378, (APTR)lvo2_int_makescr },    { 384, (APTR)lvo2_int_remakedisp },
    { 390, (APTR)lvo2_int_rethinkdisp },{ 402, (APTR)lvo2_int_alohawb },
    { 474, (APTR)lvo2_int_queryoscan }, { 480, (APTR)lvo2_int_movwinfront },
    { 492, (APTR)lvo2_int_setedithook },{ 498, (APTR)lvo2_int_setmouseq },
    { 522, (APTR)lvo2_int_lockpublist },{ 528, (APTR)lvo2_int_unlkpublist },
    { 534, (APTR)lvo2_int_nextpubscr }, { 540, (APTR)lvo2_int_setdefpub },
    { 546, (APTR)lvo2_int_setpubmodes },{ 552, (APTR)lvo2_int_pubscrstat },
    { 558, (APTR)lvo2_int_obtgirp },    { 564, (APTR)lvo2_int_relgirp },
    { 570, (APTR)lvo2_int_gadmouse },   { 624, (APTR)lvo2_int_ptinimage },
    { 630, (APTR)lvo2_int_eraseimage }, { 768, (APTR)lvo2_int_allocscrbuf },
    { 774, (APTR)lvo2_int_freescrbuf }, { 780, (APTR)lvo2_int_chgscrbuf },
    { 786, (APTR)lvo2_int_scrdepth },   { 792, (APTR)lvo2_int_scrpos },
    { 798, (APTR)lvo2_int_scrollwinr }, { 804, (APTR)lvo2_int_lendmenus },
    { 822, (APTR)lvo2_int_timedalert }, { 828, (APTR)lvo2_int_helpctrl },
    { 834, (APTR)lvo2_int_showwin },    { 840, (APTR)lvo2_int_hidewin },
    { 1212,(APTR)lvo2_int_intctrl },
};

static const lvo_ent_t g_mui_lvos[] = {
    { 30,  (APTR)lvo2_mui_newobj },    { 36,  (APTR)lvo2_mui_dispobj },
    { 42,  (APTR)lvo2_mui_req },       { 48,  (APTR)lvo2_mui_allocasl },
    { 54,  (APTR)lvo2_mui_aslreq },    { 60,  (APTR)lvo2_mui_freeasl },
    { 66,  (APTR)lvo2_mui_err },       { 72,  (APTR)lvo2_mui_seterr },
    { 78,  (APTR)lvo2_mui_getclass },  { 84,  (APTR)lvo2_mui_freeclass },
    { 90,  (APTR)lvo2_mui_reqidcmp },  { 96,  (APTR)lvo2_mui_rejidcmp },
    { 102, (APTR)lvo2_mui_redraw },    { 108, (APTR)lvo2_mui_createmcc },
    { 114, (APTR)lvo2_mui_deletemcc }, { 120, (APTR)lvo2_mui_makeobj },
    { 126, (APTR)lvo2_mui_layout },    { 156, (APTR)lvo2_mui_obtpen },
    { 162, (APTR)lvo2_mui_relpen },    { 168, (APTR)lvo2_mui_addclip },
    { 174, (APTR)lvo2_mui_remclip },   { 180, (APTR)lvo2_mui_addcliprgn },
    { 186, (APTR)lvo2_mui_remcliprgn },{ 192, (APTR)lvo2_mui_begref },
    { 198, (APTR)lvo2_mui_endref },    { 216, (APTR)lvo2_mui_show },
    { 222, (APTR)lvo2_mui_hide },      { 228, (APTR)lvo2_mui_layoutobj },
    { 234, (APTR)lvo2_mui_offset },
};

static const lvo_ent_t g_hmem_lvos[] = {
    { 30, (APTR)lvo2_hm_getinfo },  { 36, (APTR)lvo2_hm_alloc },
    { 42, (APTR)lvo2_hm_free },     { 48, (APTR)lvo2_hm_read },
    { 54, (APTR)lvo2_hm_write },    { 60, (APTR)lvo2_hm_zero },
    { 66, (APTR)lvo2_hm_selbank },  { 72, (APTR)lvo2_hm_curbank },
    { 78, (APTR)lvo2_hm_bankcnt },  { 84, (APTR)lvo2_hm_winptr },
    { 90, (APTR)lvo2_hm_createrad },{ 96, (APTR)lvo2_hm_removerad },
};

static const lvo_ent_t g_gt_lvos[] = {
    { 30, (APTR)lvo2_gt_creategad }, { 36, (APTR)lvo2_gt_freegads },
    { 42, (APTR)lvo2_gt_setattrs },  { 48, (APTR)lvo2_gt_createmen },
    { 54, (APTR)lvo2_gt_freemen },   { 60, (APTR)lvo2_gt_layitems },
    { 66, (APTR)lvo2_gt_laymenus },  { 72, (APTR)lvo2_gt_getimsg },
    { 78, (APTR)lvo2_gt_repimsg },   { 84, (APTR)lvo2_gt_refwin },
    { 90, (APTR)lvo2_gt_begref },    { 96, (APTR)lvo2_gt_endref },
    { 102, (APTR)lvo2_gt_fltimsg },  { 108, (APTR)lvo2_gt_postimsg },
    { 114, (APTR)lvo_gt_createctx }, { 120, (APTR)lvo2_gt_bevel },
    { 126, (APTR)lvo_gt_getvi },     { 132, (APTR)lvo2_gt_freevi },
    { 138, (APTR)lvo2_gt_setdesfont }, { 144, (APTR)lvo2_gt_scalegad },
    { 174, (APTR)lvo2_gt_getattrs },
};

static const lvo_ent_t g_icon_lvos[] = {
    { 78, (APTR)lvo2_icon_getdo },   { 84, (APTR)lvo2_icon_putdo },
    { 90, (APTR)lvo_icon_free },     { 96, (APTR)lvo2_icon_findtt },
    { 102, (APTR)lvo2_icon_matchtv },{ 120, (APTR)lvo_icon_getdef },
    { 126, (APTR)lvo2_icon_putdef }, { 132, (APTR)lvo2_icon_getdonew },
    { 138, (APTR)lvo2_icon_deldo },  { 150, (APTR)lvo2_icon_dupdo },
    { 156, (APTR)lvo2_icon_ctrl },   { 174, (APTR)lvo2_icon_newdo },
    { 54, (APTR)lvo2_icon_freefl },  { 72, (APTR)lvo2_icon_addfl },
    { 108, (APTR)lvo2_icon_bumprev },{ 180, (APTR)lvo2_icon_gettag },
    { 186, (APTR)lvo2_icon_puttag },
    { 114, (APTR)lvo2_icon_freealloc },{ 144, (APTR)lvo2_icon_freefree },
    { 162, (APTR)lvo2_icon_drawstate },{ 168, (APTR)lvo2_icon_getrect },
    { 192, (APTR)lvo2_icon_layout },   { 198, (APTR)lvo2_icon_chselcol },
    { 204, (APTR)lvo2_icon_bumprevlen },
};

static const lvo_ent_t g_iff_lvos[] = {
    { 30, (APTR)lvo_iff_alloc },     { 36, (APTR)lvo2_iff_open },
    { 42, (APTR)lvo2_iff_parse },    { 48, (APTR)lvo2_iff_close },
    { 54, (APTR)lvo_iff_free },      { 60, (APTR)lvo2_iff_read },
    { 66, (APTR)lvo2_iff_write },    { 72, (APTR)lvo2_iff_readrec },
    { 78, (APTR)lvo2_iff_writerec }, { 84, (APTR)lvo2_iff_push },
    { 90, (APTR)lvo2_iff_pop },      { 114, (APTR)lvo2_iff_prop },
    { 120, (APTR)lvo2_iff_props },   { 126, (APTR)lvo2_iff_stop },
    { 132, (APTR)lvo2_iff_stops },   { 138, (APTR)lvo2_iff_coll },
    { 144, (APTR)lvo2_iff_colls },   { 156, (APTR)lvo2_iff_findprop },
    { 162, (APTR)lvo2_iff_findcoll },{ 174, (APTR)lvo2_iff_curchunk },
    { 180, (APTR)lvo2_iff_parchunk },{ 228, (APTR)lvo2_iff_initiff },
    { 234, (APTR)lvo2_iff_initdos }, { 240, (APTR)lvo2_iff_initclip },
    { 246, (APTR)lvo2_iff_openclip },{ 252, (APTR)lvo2_iff_closeclip },
    { 258, (APTR)lvo2_iff_goodid },  { 264, (APTR)lvo2_iff_goodtype },
    { 270, (APTR)lvo2_iff_idtostr },
    { 102, (APTR)lvo2_iff_entryh },     { 108, (APTR)lvo2_iff_exith },
    { 150, (APTR)lvo2_iff_stoponexit }, { 168, (APTR)lvo2_iff_findpropctx },
    { 186, (APTR)lvo2_iff_alloclocal }, { 192, (APTR)lvo2_iff_localdata },
    { 198, (APTR)lvo2_iff_setpurge },   { 204, (APTR)lvo2_iff_freelocal },
    { 210, (APTR)lvo2_iff_findlocal },  { 216, (APTR)lvo2_iff_storelocal },
    { 222, (APTR)lvo2_iff_storeinctx },
};

static const lvo_ent_t g_cx_lvos[] = {
    { 30, (APTR)lvo2_cx_create },    { 36, (APTR)lvo2_cx_broker },
    { 42, (APTR)lvo2_cx_activate },  { 48, (APTR)lvo2_cx_delete },
    { 54, (APTR)lvo2_cx_delall },    { 60, (APTR)lvo2_cx_type },
    { 84, (APTR)lvo2_cx_attach },    { 102, (APTR)lvo2_cx_remove },
    { 120, (APTR)lvo2_cx_setflt },   { 126, (APTR)lvo2_cx_setfltix },
    { 132, (APTR)lvo_cx_parseix },   { 204, (APTR)lvo2_cx_matchix },
    { 66,  (APTR)lvo2_cx_objerr },   { 72,  (APTR)lvo2_cx_clrobjerr },
    { 78,  (APTR)lvo2_cx_setpri },   { 90,  (APTR)lvo2_cx_enq },
    { 96,  (APTR)lvo2_cx_ins },      { 114, (APTR)lvo2_cx_setxlate },
    { 138, (APTR)lvo2_cx_msgtype },  { 144, (APTR)lvo2_cx_msgdata },
    { 150, (APTR)lvo2_cx_msgid },    { 156, (APTR)lvo2_cx_divert },
    { 162, (APTR)lvo2_cx_route },    { 168, (APTR)lvo2_cx_disposemsg },
    { 174, (APTR)lvo2_cx_invkeymap },{ 180, (APTR)lvo2_cx_addievents },
    { 186, (APTR)lvo2_cx_copybrokers },{ 192, (APTR)lvo2_cx_freebrokers },
    { 198, (APTR)lvo2_cx_brokercmd },
};

static const lvo_ent_t g_loc_lvos[] = {
    { 36, (APTR)lvo2_loc_closecat }, { 42, (APTR)lvo_loc_close },
    { 48, (APTR)lvo2_loc_tolower },  { 54, (APTR)lvo2_loc_toupper },
    { 60, (APTR)lvo2_loc_fmtdate },  { 72, (APTR)lvo2_loc_getcatstr },
    { 78, (APTR)lvo2_loc_getstr },   { 84, (APTR)lvo2_loc_isalnum },
    { 90, (APTR)lvo2_loc_isalpha },  { 96, (APTR)lvo2_loc_iscntrl },
    { 102, (APTR)lvo2_loc_isdigit }, { 108, (APTR)lvo2_loc_isgraph },
    { 114, (APTR)lvo2_loc_islower }, { 120, (APTR)lvo2_loc_isprint },
    { 126, (APTR)lvo2_loc_ispunct }, { 132, (APTR)lvo2_loc_isspace },
    { 138, (APTR)lvo2_loc_isupper }, { 144, (APTR)lvo2_loc_isxdigit },
    { 150, (APTR)lvo2_loc_opencat }, { 156, (APTR)lvo_loc_open },
    { 66,  (APTR)lvo2_loc_fmtstr },  { 162, (APTR)lvo2_loc_parsedate },
    { 174, (APTR)lvo2_loc_strconv }, { 180, (APTR)lvo2_loc_strncmp },
};

static const lvo_ent_t g_bsd_lvos[] = {
    { 30,  (APTR)lvo_bsd_socket },      { 36,  (APTR)lvo_bsd_bind },
    { 42,  (APTR)lvo_bsd_listen },      { 48,  (APTR)lvo_bsd_accept },
    { 54,  (APTR)lvo_bsd_connect },     { 60,  (APTR)lvo_bsd_sendto },
    { 66,  (APTR)lvo_bsd_send },        { 72,  (APTR)lvo_bsd_recvfrom },
    { 78,  (APTR)lvo_bsd_recv },        { 84,  (APTR)lvo_bsd_shutdown },
    { 90,  (APTR)lvo_bsd_setsockopt },  { 96,  (APTR)lvo_bsd_getsockopt },
    { 102, (APTR)lvo_bsd_getsockname }, { 108, (APTR)lvo_bsd_getpeername },
    { 114, (APTR)lvo_bsd_ioctlsocket }, { 120, (APTR)lvo_bsd_closesocket },
    { 126, (APTR)lvo2_bsd_waitsel },    { 132, (APTR)lvo2_bsd_setsigs },
    { 138, (APTR)lvo2_bsd_dtablesz },   { 144, (APTR)lvo3_bsd_obtain },
    { 150, (APTR)lvo3_bsd_release },    { 156, (APTR)lvo3_bsd_relcopy },
    { 162, (APTR)lvo_bsd_errno },       { 168, (APTR)lvo2_bsd_seterrp },
    { 174, (APTR)lvo_bsd_inet_ntoa },   { 180, (APTR)lvo_bsd_inet_addr },
    { 186, (APTR)lvo3_bsd_lnaof },      { 192, (APTR)lvo3_bsd_netof },
    { 198, (APTR)lvo3_bsd_makeaddr },   { 204, (APTR)lvo3_bsd_inetnet },
    { 210, (APTR)lvo_bsd_gethostbyname },{ 216, (APTR)lvo3_bsd_ghba },
    { 222, (APTR)lvo3_bsd_gnbyname },   { 228, (APTR)lvo3_bsd_gnbyaddr },
    { 234, (APTR)lvo3_bsd_gsbyname },   { 240, (APTR)lvo3_bsd_gsbyport },
    { 246, (APTR)lvo3_bsd_gpbyname },   { 252, (APTR)lvo3_bsd_gpbynum },
    { 258, (APTR)lvo3_bsd_vsyslog },    { 264, (APTR)lvo3_bsd_dup2 },
    { 270, (APTR)lvo3_bsd_sendmsg },    { 276, (APTR)lvo3_bsd_recvmsg },
    { 282, (APTR)lvo_bsd_gethostname }, { 288, (APTR)lvo_bsd_gethostid },
    { 294, (APTR)lvo2_bsd_sbtags },     { 300, (APTR)lvo3_bsd_getevents },
    /* -306..-360: 10 reserved slots */
    { 366, (APTR)lvo3_bsd_bpf_open },   { 372, (APTR)lvo3_bsd_bpf_close },
    { 378, (APTR)lvo3_bsd_bpf_read },   { 384, (APTR)lvo3_bsd_bpf_write },
    { 390, (APTR)lvo3_bsd_bpf_nmask },  { 396, (APTR)lvo3_bsd_bpf_imask },
    { 402, (APTR)lvo3_bsd_bpf_ioctl },  { 408, (APTR)lvo3_bsd_bpf_wait },
    { 414, (APTR)lvo3_bsd_addroute },   { 420, (APTR)lvo3_bsd_delroute },
    { 426, (APTR)lvo3_bsd_chgroute },   { 432, (APTR)lvo3_bsd_freeroute },
    { 438, (APTR)lvo3_bsd_getroute },   { 444, (APTR)lvo3_bsd_addif },
    { 450, (APTR)lvo3_bsd_cfgif },      { 456, (APTR)lvo3_bsd_reliflist },
    { 462, (APTR)lvo3_bsd_obtiflist },  { 468, (APTR)lvo3_bsd_qryif },
    { 474, (APTR)lvo3_bsd_craam },      { 480, (APTR)lvo3_bsd_delaam },
    { 486, (APTR)lvo3_bsd_begincfg },   { 492, (APTR)lvo3_bsd_abortcfg },
    { 498, (APTR)lvo3_bsd_addmon },     { 504, (APTR)lvo3_bsd_remmon },
    { 510, (APTR)lvo3_bsd_getstats },   { 516, (APTR)lvo3_bsd_adddns },
    { 522, (APTR)lvo3_bsd_remdns },     { 528, (APTR)lvo3_bsd_reldnslist },
    { 534, (APTR)lvo3_bsd_obtdnslist }, { 540, (APTR)lvo3_bsd_setnetent },
    { 546, (APTR)lvo3_bsd_endnetent },  { 552, (APTR)lvo3_bsd_getnetent },
    { 558, (APTR)lvo3_bsd_setprotoent },{ 564, (APTR)lvo3_bsd_endprotoent },
    { 570, (APTR)lvo3_bsd_getprotoent },{ 576, (APTR)lvo3_bsd_setservent },
    { 582, (APTR)lvo3_bsd_endservent }, { 588, (APTR)lvo3_bsd_getservent },
    { 594, (APTR)lvo3_bsd_inet_aton },  { 600, (APTR)lvo3_bsd_inet_ntop },
    { 606, (APTR)lvo3_bsd_inet_pton },  { 612, (APTR)lvo3_bsd_inlocal },
    { 618, (APTR)lvo3_bsd_incanfwd },   { 624, (APTR)lvo3_bsd_m_copym },
    { 630, (APTR)lvo3_bsd_m_copyback }, { 636, (APTR)lvo3_bsd_m_copydata },
    { 642, (APTR)lvo3_bsd_m_free },     { 648, (APTR)lvo3_bsd_m_freem },
    { 654, (APTR)lvo3_bsd_m_get },      { 660, (APTR)lvo3_bsd_m_gethdr },
    { 666, (APTR)lvo3_bsd_m_prepend },  { 672, (APTR)lvo3_bsd_m_cat },
    { 678, (APTR)lvo3_bsd_m_adj },      { 684, (APTR)lvo3_bsd_m_pullup },
    { 690, (APTR)lvo3_bsd_procissrv },  { 696, (APTR)lvo3_bsd_obtsrvsock },
    { 702, (APTR)lvo3_bsd_getdefdom },  { 708, (APTR)lvo3_bsd_setdefdom },
    { 714, (APTR)lvo3_bsd_obtrsdata },  { 720, (APTR)lvo3_bsd_relrsdata },
    { 726, (APTR)lvo3_bsd_chgrsdata },  { 732, (APTR)lvo3_bsd_remif },
    { 738, (APTR)lvo3_bsd_ghbn_r },     { 744, (APTR)lvo3_bsd_ghba_r },
    /* -750, -756: 2 reserved slots */
    { 762, (APTR)lvo3_bsd_ipf_open },   { 768, (APTR)lvo3_bsd_ipf_close },
    { 774, (APTR)lvo3_bsd_ipf_ioctl },  { 780, (APTR)lvo3_bsd_ipf_lread },
    { 786, (APTR)lvo3_bsd_ipf_lwait },  { 792, (APTR)lvo3_bsd_ipf_nmask },
    { 798, (APTR)lvo3_bsd_ipf_imask },  { 804, (APTR)lvo3_bsd_freeai },
    { 810, (APTR)lvo3_bsd_getai },      { 816, (APTR)lvo3_bsd_gaistr },
    { 822, (APTR)lvo3_bsd_getni },
};

static const lvo_ent_t g_exp_lvos[] = {
    { 30, (APTR)lvo2_exp_addcd },   { 48, (APTR)lvo2_exp_alloccd },
    { 72, (APTR)lvo2_exp_findcd },  { 84, (APTR)lvo2_exp_freecd },
    { 132, (APTR)lvo2_exp_setcb },  { 138, (APTR)lvo2_exp_getcb },
    { 144, (APTR)lvo2_exp_makedos },{ 150, (APTR)lvo2_exp_adddos },
    { 36,  (APTR)lvo2_exp_addboot },{ 42,  (APTR)lvo2_exp_allocbm },
    { 54,  (APTR)lvo2_exp_allocexp },{ 60, (APTR)lvo2_exp_cfgboard },
    { 66,  (APTR)lvo2_exp_cfgchain },{ 78, (APTR)lvo2_exp_freebm },
    { 90,  (APTR)lvo2_exp_freeexp }, { 96, (APTR)lvo2_exp_rdbyte },
    { 102, (APTR)lvo2_exp_rdrom },  { 108, (APTR)lvo2_exp_remcd },
    { 114, (APTR)lvo2_exp_wrbyte }, { 120, (APTR)lvo2_exp_obtbind },
    { 126, (APTR)lvo2_exp_relbind },
};
static const lvo_ent_t g_ll_lvos[] = {
    { 30, (APTR)lvo2_ll_readjoy }, { 36, (APTR)lvo2_ll_getlang },
    { 48, (APTR)lvo2_ll_getkey },  { 54, (APTR)lvo2_ll_querykeys },
    { 72, (APTR)lvo2_ll_sysctrl }, { 102, (APTR)lvo2_ll_elapsed },
    { 60, (APTR)lvo2_ll_addkbint },{ 66,  (APTR)lvo2_ll_remkbint },
    { 78, (APTR)lvo2_ll_addtmrint },{ 84, (APTR)lvo2_ll_remtmrint },
    { 90, (APTR)lvo2_ll_stoptmrint },{ 96,(APTR)lvo2_ll_strttmrint },
    { 108,(APTR)lvo2_ll_addvbint },{ 114, (APTR)lvo2_ll_remvbint },
    { 132,(APTR)lvo2_ll_setjoyattrs },
};
static const lvo_ent_t g_nv_lvos[] = {
    { 30, (APTR)lvo2_nv_getcopy }, { 36, (APTR)lvo2_nv_free },
    { 42, (APTR)lvo2_nv_store },   { 48, (APTR)lvo2_nv_del },
    { 54, (APTR)lvo2_nv_info }, { 60, (APTR)lvo2_nv_getlist }, { 66, (APTR)lvo2_nv_setprot },
};
static const lvo_ent_t g_rt_lvos[] = {
    { 30, (APTR)lvo2_rt_lock },    { 36, (APTR)lvo2_rt_unlock },
    { 42, (APTR)lvo2_rt_createpl },{ 48, (APTR)lvo2_rt_deletepl },
    { 54, (APTR)lvo2_rt_setpl },   { 60, (APTR)lvo2_rt_setcond },
    { 72, (APTR)lvo2_rt_nextcond },
    { 66, (APTR)lvo2_rt_extsync }, { 78, (APTR)lvo2_rt_findcond }, { 84, (APTR)lvo2_rt_getpl },
};

static const lvo_ent_t g_rtq_lvos[] = {
    { 30, (APTR)lvo2_rtq_alloc },   { 36, (APTR)lvo2_rtq_free },
    { 42, (APTR)lvo2_rtq_freebuf }, { 48, (APTR)lvo2_rtq_chgattr },
    { 54, (APTR)lvo2_rtq_filereq }, { 60, (APTR)lvo2_rtq_freefl },
    { 66, (APTR)lvo2_rtq_ezreq },   { 72, (APTR)lvo2_rtq_getstr },
    { 78, (APTR)lvo2_rtq_getlong }, { 96, (APTR)lvo2_rtq_fontreq },
    { 102, (APTR)lvo2_rtq_palreq }, { 150, (APTR)lvo2_rtq_smreq },
};

static const lvo_ent_t g_url_lvos[] = {
    { 30, (APTR)lvo2_url_open },     { 36, (APTR)lvo2_url_getprefs },
    { 42, (APTR)lvo2_url_freeprefs },{ 48, (APTR)lvo2_url_setprefs },
    { 66, (APTR)lvo2_url_launchprefs },
};

static const lvo_ent_t g_res_lvos[] = {
    { 30, (APTR)lvo2_res_open },    { 36, (APTR)lvo2_res_close },
    { 42, (APTR)lvo2_res_newobj },  { 48, (APTR)lvo2_res_dispobj },
    { 54, (APTR)lvo2_res_newgrp },  { 60, (APTR)lvo2_res_dispgrp },
    { 66, (APTR)lvo2_res_getarr },
};

static const lvo_ent_t g_rx_layout_aux[] = {
    { 30, (APTR)lvo2_rx_layout },    { 36, (APTR)lvo2_lay_actgad },
    { 42, (APTR)lvo2_lay_flush },    { 48, (APTR)lvo2_lay_rethink },
    { 54, (APTR)lvo2_lay_limits },   { 60, (APTR)lvo2_lay_pageclass },
    { 66, (APTR)lvo2_lay_setpage },  { 72, (APTR)lvo2_lay_refpage },
};
static const lvo_ent_t g_rx_chooser_aux[] = {
    { 30, (APTR)lvo2_rx_chooser },   { 36, (APTR)lvo2_ch_allocnode },
    { 42, (APTR)lvo2_ch_freenode },  { 48, (APTR)lvo2_ch_setnode },
    { 54, (APTR)lvo2_ch_getnode },   { 60, (APTR)lvo2_ch_show },
    { 66, (APTR)lvo2_ch_hide },
};
static const lvo_ent_t g_rx_clicktab_aux[] = {
    { 30, (APTR)lvo2_rx_clicktab },  { 36, (APTR)lvo2_ct_allocnode },
    { 42, (APTR)lvo2_ct_freenode },  { 48, (APTR)lvo2_ct_setnode },
    { 54, (APTR)lvo2_ct_getnode },
};
static const lvo_ent_t g_rx_lb_aux[] = {
    { 30, (APTR)lvo2_rx_listbrowser },{ 36, (APTR)lvo2_lb_allocnode },
    { 42, (APTR)lvo2_lb_freenode },   { 48, (APTR)lvo2_lb_setnode },
    { 54, (APTR)lvo2_lb_getnode },    { 60, (APTR)lvo2_lb_selall },
    { 66, (APTR)lvo2_lb_showch },     { 72, (APTR)lvo2_lb_hidech },
    { 78, (APTR)lvo2_lb_showall },    { 84, (APTR)lvo2_lb_hideall },
    { 90, (APTR)lvo2_lb_freelist },   { 96, (APTR)lvo2_lb_alloccol },
    { 102, (APTR)lvo2_lb_setcol },    { 108, (APTR)lvo2_lb_getcol },
    { 114, (APTR)lvo2_lb_freecol },   { 120, (APTR)lvo2_lb_clrall },
};
static const lvo_ent_t g_rx_rb_aux[] = {
    { 30, (APTR)lvo2_rx_radiobutton },{ 36, (APTR)lvo2_rb_allocnode },
    { 42, (APTR)lvo2_rb_freenode },   { 48, (APTR)lvo2_rb_setnode },
    { 54, (APTR)lvo2_rb_getnode },
};
static const lvo_ent_t g_rx_sb_aux[] = {
    { 30, (APTR)lvo2_rx_speedbar },   { 36, (APTR)lvo2_sb_allocnode },
    { 42, (APTR)lvo2_sb_freenode },   { 48, (APTR)lvo2_sb_setnode },
    { 54, (APTR)lvo2_sb_getnode },
};

static const lvo_ent_t g_rx_getters[] = {
    { 0, (APTR)lvo2_rx_window },      { 0, (APTR)lvo2_rx_requester },
    { 0, (APTR)lvo2_rx_layout },      { 0, (APTR)lvo2_rx_button },
    { 0, (APTR)lvo2_rx_string },      { 0, (APTR)lvo2_rx_checkbox },
    { 0, (APTR)lvo2_rx_chooser },     { 0, (APTR)lvo2_rx_listbrowser },
    { 0, (APTR)lvo2_rx_integer },     { 0, (APTR)lvo2_rx_clicktab },
    { 0, (APTR)lvo2_rx_scroller },    { 0, (APTR)lvo2_rx_slider },
    { 0, (APTR)lvo2_rx_bevel },       { 0, (APTR)lvo2_rx_label },
    { 0, (APTR)lvo2_rx_bitmap },      { 0, (APTR)lvo2_rx_penmap },
    { 0, (APTR)lvo2_rx_fuelgauge },   { 0, (APTR)lvo2_rx_radiobutton },
    { 0, (APTR)lvo2_rx_space },       { 0, (APTR)lvo2_rx_speedbar },
    { 0, (APTR)lvo2_rx_getfile },     { 0, (APTR)lvo2_rx_getfont },
    { 0, (APTR)lvo2_rx_getscreenmode },{ 0, (APTR)lvo2_rx_texteditor },
    { 0, (APTR)lvo2_rx_glyph },       { 0, (APTR)lvo2_rx_arexx },
    { 0, (APTR)lvo2_rx_page },        { 0, (APTR)lvo2_rx_datebrowser },
    { 0, (APTR)lvo2_rx_virtual },     { 0, (APTR)lvo2_rx_drawlist },
    { 0, (APTR)lvo2_rx_getcolor },    { 0, (APTR)lvo2_rx_palette },
    { 0, (APTR)lvo2_rx_sketchboard }, { 0, (APTR)lvo2_rx_colorwheel },
    { 0, (APTR)lvo2_rx_gradslider },  { 0, (APTR)lvo2_rx_tapedeck },
    { 0, (APTR)lvo2_rx_tabs },        { 0, (APTR)lvo2_rx_listview },
    { 0, (APTR)lvo2_rx_led },
};
static const char *const g_rx_names[39] = {
    "window.class","requester.class","gadgets/layout.gadget","gadgets/button.gadget",
    "gadgets/string.gadget","gadgets/checkbox.gadget","gadgets/chooser.gadget","gadgets/listbrowser.gadget",
    "gadgets/integer.gadget","gadgets/clicktab.gadget","gadgets/scroller.gadget","gadgets/slider.gadget",
    "images/bevel.image","images/label.image","images/bitmap.image","images/penmap.image",
    "gadgets/fuelgauge.gadget","gadgets/radiobutton.gadget","gadgets/space.gadget","gadgets/speedbar.gadget",
    "gadgets/getfile.gadget","gadgets/getfont.gadget","gadgets/getscreenmode.gadget","gadgets/texteditor.gadget",
    "images/glyph.image","arexx.class","gadgets/page.gadget",
    "gadgets/datebrowser.gadget","gadgets/virtual.gadget","images/drawlist.image",
    "gadgets/getcolor.gadget","gadgets/palette.gadget","gadgets/sketchboard.gadget",
    "gadgets/colorwheel.gadget","gadgets/gradientslider.gadget","gadgets/tapedeck.gadget",
    "gadgets/tabs.gadget","gadgets/listview.gadget","images/led.image",
};

static const lvo_ent_t g_rx_datebrowser_aux[] = {
    { 30, (APTR)lvo2_rx_datebrowser }, { 36, (APTR)lvo2_db_weekday },
    { 42, (APTR)lvo2_db_monthdays },   { 48, (APTR)lvo2_db_leapyear },
};
static const lvo_ent_t g_rx_virtual_aux[] = {
    { 30, (APTR)lvo2_rx_virtual }, { 36, (APTR)lvo2_vt_refresh }, { 42, (APTR)lvo2_vt_rethink },
};
static const lvo_ent_t g_trackfile_lvos[] = {
    { 42, (APTR)lvo2_tf_start },   { 48, (APTR)lvo2_tf_stop },
    { 54, (APTR)lvo2_tf_insert },  { 60, (APTR)lvo2_tf_eject },
    { 66, (APTR)lvo2_tf_getdata }, { 72, (APTR)lvo2_tf_freedata },
    { 78, (APTR)lvo2_tf_chgunit }, { 84, (APTR)lvo2_tf_examsize },
};
static const lvo_ent_t g_680x0_lvos[] = {
    { 30, (APTR)lvo2_cpu_cputype }, { 36, (APTR)lvo2_cpu_fputype },
    { 42, (APTR)lvo2_cpu_mmutype }, { 48, (APTR)lvo2_cpu_setfpue },
};
static const lvo_ent_t g_mmu_lvos[] = {
    { 30,  (APTR)lvo2_mmu_allocaligned }, { 36,  (APTR)lvo2_mmu_getmap },
    { 42,  (APTR)lvo2_mmu_relmap },       { 48,  (APTR)lvo2_mmu_getpgsz },
    { 54,  (APTR)lvo2_mmu_gettype },      { 72,  (APTR)lvo2_mmu_lockctx },
    { 78,  (APTR)lvo2_mmu_unlkctx },      { 84,  (APTR)lvo2_mmu_setprops },
    { 90,  (APTR)lvo2_mmu_getprops },     { 96,  (APTR)lvo2_mmu_rebuild },
    { 114, (APTR)lvo2_mmu_crctx },        { 120, (APTR)lvo2_mmu_delctx },
    { 132, (APTR)lvo2_mmu_allocline },    { 138, (APTR)lvo2_mmu_physloc },
    { 144, (APTR)lvo2_mmu_superctx },     { 150, (APTR)lvo2_mmu_defctx },
    { 240, (APTR)lvo2_mmu_curctx },
};
static const lvo_ent_t g_rxs_lvos[] = {
    { 126, (APTR)lvo2_rxs_createarg }, { 132, (APTR)lvo2_rxs_deletearg },
    { 138, (APTR)lvo2_rxs_lenarg },    { 144, (APTR)lvo2_rxs_createmsg },
    { 150, (APTR)lvo2_rxs_deletemsg }, { 156, (APTR)lvo2_rxs_clearmsg },
    { 162, (APTR)lvo2_rxs_fillmsg },   { 168, (APTR)lvo2_rxs_ismsg },
    { 450, (APTR)lvo2_rxs_lockbase },  { 456, (APTR)lvo2_rxs_unlockbase },
    { 480, (APTR)lvo2_rxs_crhost },    { 486, (APTR)lvo2_rxs_delhost },
    { 492, (APTR)lvo2_rxs_getvar },    { 498, (APTR)lvo2_rxs_setvar },
    { 504, (APTR)lvo2_rxs_launch },    { 510, (APTR)lvo2_rxs_freemsg },
    { 516, (APTR)lvo2_rxs_getbuf },
};

void exec_register_library(const char *name, UWORD ver, UWORD rev, const char *id, APTR lvo_table, UWORD neg_sz) {
    (void)lvo_table;
    UWORD nsz = neg_sz ? neg_sz : 360;
    struct Library *lib = alloc_lib_with_lvos(name, ver, rev, id, nsz, NT_LIBRARY);
    if (!lib) return;
    uint8_t *b = (uint8_t *)lib;
    if      (k68_stricmp(name, "dos.library") == 0)               SET_LVOS(b, nsz, g_dos_lvos);
    else if (k68_stricmp(name, "utility.library") == 0)           SET_LVOS(b, nsz, g_util_lvos);
    else if (k68_stricmp(name, "mathffp.library") == 0)           SET_LVOS(b, nsz, g_ffp_lvos);
    else if (k68_stricmp(name, "mathtrans.library") == 0)         SET_LVOS(b, nsz, g_mt_lvos);
    else if (k68_stricmp(name, "mathieeesingbas.library") == 0)   SET_LVOS(b, nsz, g_isb_lvos);
    else if (k68_stricmp(name, "mathieeesingtrans.library") == 0) SET_LVOS(b, nsz, g_ist_lvos);
    else if (k68_stricmp(name, "mathieeedoubbas.library") == 0)   SET_LVOS(b, nsz, g_idb_lvos);
    else if (k68_stricmp(name, "mathieeedoubtrans.library") == 0) SET_LVOS(b, nsz, g_idt_lvos);
    else if (k68_stricmp(name, "graphics.library") == 0)          SET_LVOS(b, nsz, g_gfx_lvos);
    else if (k68_stricmp(name, "layers.library") == 0)            SET_LVOS(b, nsz, g_layers_lvos);
    else if (k68_stricmp(name, "intuition.library") == 0)         SET_LVOS(b, nsz, g_int_lvos);
    else if (k68_stricmp(name, "gadtools.library") == 0)          SET_LVOS(b, nsz, g_gt_lvos);
    else if (k68_stricmp(name, "asl.library") == 0) {
        set_lvo(b,30,(APTR)lvo2_asl_allocfr); set_lvo(b,36,(APTR)lvo2_asl_freefr); set_lvo(b,42,(APTR)lvo2_asl_reqfile);
        set_lvo(b,48,(APTR)lvo_asl_alloc); set_lvo(b,54,(APTR)lvo_asl_free); set_lvo(b,60,(APTR)lvo2_asl_req);
        set_lvo(b,78,(APTR)lvo2_asl_abort); set_lvo(b,84,(APTR)lvo2_asl_activate);
    }
    else if (k68_stricmp(name, "diskfont.library") == 0)          SET_LVOS(b, nsz, g_df_lvos);
    else if (k68_stricmp(name, "bullet.library") == 0)            SET_LVOS(b, nsz, g_bullet_lvos);
    else if (k68_stricmp(name, "icon.library") == 0)              SET_LVOS(b, nsz, g_icon_lvos);
    else if (k68_stricmp(name, "iffparse.library") == 0)          SET_LVOS(b, nsz, g_iff_lvos);
    else if (k68_stricmp(name, "datatypes.library") == 0) {
        set_lvo(b,36,(APTR)lvo_dt_obtain); set_lvo(b,42,(APTR)lvo2_dt_release); set_lvo(b,48,(APTR)lvo2_dt_newobj);
        set_lvo(b,54,(APTR)lvo2_dt_dispose); set_lvo(b,60,(APTR)lvo2_dt_setattrs); set_lvo(b,66,(APTR)lvo2_dt_getattrs);
        set_lvo(b,72,(APTR)lvo2_dt_addobj); set_lvo(b,78,(APTR)lvo2_dt_refobj); set_lvo(b,90,(APTR)lvo2_dt_domethod);
        set_lvo(b,96,(APTR)lvo2_dt_remobj);
        set_lvo(b,84,(APTR)lvo2_dt_asynclayout); set_lvo(b,102,(APTR)lvo2_dt_getmethods);
        set_lvo(b,108,(APTR)lvo2_dt_gettrigmeth); set_lvo(b,114,(APTR)lvo2_dt_print);
        set_lvo(b,138,(APTR)lvo2_dt_getstr); set_lvo(b,258,(APTR)lvo2_dt_findmeth);
        set_lvo(b,264,(APTR)lvo2_dt_findtrig); set_lvo(b,270,(APTR)lvo2_dt_copymeth);
        set_lvo(b,276,(APTR)lvo2_dt_copytrig); set_lvo(b,282,(APTR)lvo2_dt_freemeth);
        set_lvo(b,288,(APTR)lvo2_dt_trigflags); set_lvo(b,294,(APTR)lvo2_dt_save);
        set_lvo(b,300,(APTR)lvo2_dt_startdrag);
    }
    else if (k68_stricmp(name, "commodities.library") == 0)       SET_LVOS(b, nsz, g_cx_lvos);
    else if (k68_stricmp(name, "amigaguide.library") == 0) {
        set_lvo(b,36,(APTR)lvo2_ag_lock); set_lvo(b,42,(APTR)lvo2_ag_unlock); set_lvo(b,54,(APTR)lvo2_ag_open);
        set_lvo(b,60,(APTR)lvo2_ag_openasync); set_lvo(b,66,(APTR)lvo2_ag_close); set_lvo(b,72,(APTR)lvo2_ag_sig);
        set_lvo(b,78,(APTR)lvo2_ag_getmsg); set_lvo(b,84,(APTR)lvo2_ag_repmsg); set_lvo(b,102,(APTR)lvo2_ag_sendcmd);
        set_lvo(b,90,(APTR)lvo2_ag_setctx); set_lvo(b,96,(APTR)lvo2_ag_sendctx);
        set_lvo(b,108,(APTR)lvo2_ag_setattrs); set_lvo(b,114,(APTR)lvo2_ag_getattr);
        set_lvo(b,126,(APTR)lvo2_ag_loadxref); set_lvo(b,132,(APTR)lvo2_ag_expungexref);
        set_lvo(b,138,(APTR)lvo2_ag_addhost); set_lvo(b,144,(APTR)lvo2_ag_remhost);
        set_lvo(b,210,(APTR)lvo2_ag_getstr);
    }
    else if (k68_stricmp(name, "keymap.library") == 0) {
        set_lvo(b,30,(APTR)lvo2_km_setdef); set_lvo(b,36,(APTR)lvo_km_default);
        set_lvo(b,42,(APTR)lvo2_km_maprawkey); set_lvo(b,48,(APTR)lvo2_km_mapansi);
    }
    else if (k68_stricmp(name, "locale.library") == 0)            SET_LVOS(b, nsz, g_loc_lvos);
    else if (k68_stricmp(name, "workbench.library") == 0) {
        set_lvo(b,30,(APTR)lvo2_wb_update); set_lvo(b,48,(APTR)lvo2_wb_addwin); set_lvo(b,54,(APTR)lvo2_wb_rmwin);
        set_lvo(b,60,(APTR)lvo_wb_addicon); set_lvo(b,66,(APTR)lvo2_wb_rmicon); set_lvo(b,72,(APTR)lvo2_wb_addmenu);
        set_lvo(b,78,(APTR)lvo2_wb_rmmenu); set_lvo(b,90,(APTR)lvo2_wb_info); set_lvo(b,96,(APTR)lvo2_wb_openobj);
        set_lvo(b,102,(APTR)lvo2_wb_closeobj); set_lvo(b,108,(APTR)lvo2_wb_ctrl);
        set_lvo(b,114,(APTR)lvo2_wb_adddz); set_lvo(b,120,(APTR)lvo2_wb_remdz);
        set_lvo(b,126,(APTR)lvo2_wb_chgsel); set_lvo(b,132,(APTR)lvo2_wb_makevis);
        set_lvo(b,138,(APTR)lvo2_wb_whichobj);
    }
    else if (k68_stricmp(name, "colorwheel.library") == 0)        { set_lvo(b,30,(APTR)lvo2_cw_hsb2rgb); set_lvo(b,36,(APTR)lvo2_cw_rgb2hsb); }
    else if (k68_stricmp(name, "expansion.library") == 0)         SET_LVOS(b, nsz, g_exp_lvos);
    else if (k68_stricmp(name, "lowlevel.library") == 0)          SET_LVOS(b, nsz, g_ll_lvos);
    else if (k68_stricmp(name, "nonvolatile.library") == 0)       SET_LVOS(b, nsz, g_nv_lvos);
    else if (k68_stricmp(name, "realtime.library") == 0)          SET_LVOS(b, nsz, g_rt_lvos);
    else if (k68_stricmp(name, "translator.library") == 0)        { set_lvo(b,30,(APTR)lvo2_trans_xlate); }
    else if (k68_stricmp(name, "bsdsocket.library") == 0)         SET_LVOS(b, nsz, g_bsd_lvos);
    else if (k68_stricmp(name, "rexxsyslib.library") == 0)        SET_LVOS(b, nsz, g_rxs_lvos);
    else if (k68_stricmp(name, "cybergraphics.library") == 0)     SET_LVOS(b, nsz, g_cgx_lvos);
    else if (k68_stricmp(name, "Picasso96API.library") == 0 ||
             k68_stricmp(name, "rtg.library") == 0 ||
             k68_stricmp(name, "Picasso96/rtg.library") == 0)     SET_LVOS(b, nsz, g_p96_lvos);
    else if (k68_stricmp(name, "DEVS:AHI/intelhda.audio") == 0 ||
             k68_stricmp(name, "ahi/intelhda.audio") == 0)        SET_LVOS(b, nsz, g_ahisub_lvos);
    else if (k68_stricmp(name, "camd.library") == 0)               SET_LVOS(b, nsz, g_camd_lvos);
    else if (k68_stricmp(name, "muimaster.library") == 0)          SET_LVOS(b, nsz, g_mui_lvos);
    else if (k68_stricmp(name, "highmem.library") == 0)            SET_LVOS(b, nsz, g_hmem_lvos);
    else if (k68_stricmp(name, "reqtools.library") == 0)           SET_LVOS(b, nsz, g_rtq_lvos);
    else if (k68_stricmp(name, "openurl.library") == 0)            SET_LVOS(b, nsz, g_url_lvos);
    else if (k68_stricmp(name, "resource.library") == 0)           SET_LVOS(b, nsz, g_res_lvos);
    else if (k68_stricmp(name, "gadgets/layout.gadget") == 0)      SET_LVOS(b, nsz, g_rx_layout_aux);
    else if (k68_stricmp(name, "gadgets/chooser.gadget") == 0)     SET_LVOS(b, nsz, g_rx_chooser_aux);
    else if (k68_stricmp(name, "gadgets/clicktab.gadget") == 0)    SET_LVOS(b, nsz, g_rx_clicktab_aux);
    else if (k68_stricmp(name, "gadgets/listbrowser.gadget") == 0) SET_LVOS(b, nsz, g_rx_lb_aux);
    else if (k68_stricmp(name, "gadgets/radiobutton.gadget") == 0) SET_LVOS(b, nsz, g_rx_rb_aux);
    else if (k68_stricmp(name, "gadgets/speedbar.gadget") == 0)    SET_LVOS(b, nsz, g_rx_sb_aux);
    else if (k68_stricmp(name, "gadgets/texteditor.gadget") == 0)  { set_lvo(b, 30, (APTR)lvo2_rx_texteditor); set_lvo(b, 36, (APTR)lvo2_te_hilite); }
    else if (k68_stricmp(name, "gadgets/datebrowser.gadget") == 0) SET_LVOS(b, nsz, g_rx_datebrowser_aux);
    else if (k68_stricmp(name, "gadgets/virtual.gadget") == 0)     SET_LVOS(b, nsz, g_rx_virtual_aux);
    else if (k68_stricmp(name, "680x0.library") == 0)              SET_LVOS(b, nsz, g_680x0_lvos);
    else if (k68_stricmp(name, "68060.library") == 0 ||
             k68_stricmp(name, "68040.library") == 0)              { set_lvo(b, 222, (APTR)lvo2_cpu_fpuctrl); }
    else if (k68_stricmp(name, "mmu.library") == 0)                SET_LVOS(b, nsz, g_mmu_lvos);
    else if (k68_stricmp(name, "dtclass.library") == 0 ||
             k68_stricmp(name, "datatypes/picture.datatype") == 0 ||
             k68_stricmp(name, "datatypes/text.datatype") == 0 ||
             k68_stricmp(name, "datatypes/sound.datatype") == 0 ||
             k68_stricmp(name, "datatypes/animation.datatype") == 0 ||
             k68_stricmp(name, "datatypes/amigaguide.datatype") == 0) { set_lvo(b, 30, (APTR)lvo2_dtc_obtain); }
    else {
        for (int i = 0; i < 39; i++) {
            if (k68_stricmp(name, g_rx_names[i]) == 0) { set_lvo(b, 30, g_rx_getters[i].fn); break; }
        }
    }
    exec_add_tail(&g_sysbase->LibList, &lib->lib_Node);
    exec_register_resident(lib->lib_Node.ln_Name, lib->lib_IdString, (UBYTE)ver, NT_LIBRARY, 0);
}

void exec_register_device(const char *name, UWORD ver, UWORD rev, const char *id) {
    UWORD nsz = 60;
    if (k68_stricmp(name, "timer.device") == 0) nsz = 72;
    else if (k68_stricmp(name, "ahi.device") == 0) nsz = 180;
    else if (k68_stricmp(name, "scanner.device") == 0) nsz = 96;
    else if (k68_stricmp(name, "trackfile.device") == 0) nsz = 96;
    struct Library *dev = alloc_lib_with_lvos(name, ver, rev, id, nsz, NT_DEVICE);
    if (!dev) return;
    uint8_t *b = (uint8_t *)dev;
    set_lvo(b, 30, (APTR)lvo2_exec_beginio);
    set_lvo(b, 36, (APTR)lvo2_exec_abortio);
    if (k68_stricmp(name, "timer.device") == 0) {
        set_lvo(b, 42, (APTR)lvo2_tmr_addtime);
        set_lvo(b, 48, (APTR)lvo2_tmr_subtime);
        set_lvo(b, 54, (APTR)lvo2_tmr_cmptime);
        set_lvo(b, 60, (APTR)lvo2_tmr_readeclk);
        set_lvo(b, 66, (APTR)lvo2_tmr_getsystm);
    } else if (k68_stricmp(name, "console.device") == 0) {
        set_lvo(b, 42, (APTR)lvo2_con_cdinh);
        set_lvo(b, 48, (APTR)lvo2_con_rawkey);
    } else if (k68_stricmp(name, "ramdrive.device") == 0) {
        set_lvo(b, 42, (APTR)lvo2_rd_killrad0);
        set_lvo(b, 48, (APTR)lvo2_rd_killrad);
    } else if (k68_stricmp(name, "trackfile.device") == 0) {
        SET_LVOS(b, nsz, g_trackfile_lvos);
    } else if (k68_stricmp(name, "input.device") == 0) {
        set_lvo(b, 42, (APTR)lvo2_inp_peekqual);
    } else if (k68_stricmp(name, "ahi.device") == 0) {
        SET_LVOS(b, nsz, g_ahi_lvos);
    } else if (k68_stricmp(name, "scanner.device") == 0) {
        SET_LVOS(b, nsz, g_scanner_lvos);
    }
    sys_dev_init_base(name, (struct Device *)dev);
    exec_add_tail(&g_sysbase->DeviceList, &dev->lib_Node);
}

void exec_register_resource(const char *name, UWORD ver, UWORD rev, const char *id) {
    UWORD nsz = (k68_stricmp(name, "card.resource") == 0) ? 108 : 48;
    struct Library *res = alloc_lib_with_lvos(name, ver, rev, id, nsz, NT_RESOURCE);
    if (!res) return;
    uint8_t *b = (uint8_t *)res;
    if (k68_stricmp(name, "battclock.resource") == 0) {
        set_lvo(b, 6, (APTR)lvo2_bc_reset); set_lvo(b, 12, (APTR)lvo2_bc_read); set_lvo(b, 18, (APTR)lvo2_bc_write);
    } else if (k68_stricmp(name, "battmem.resource") == 0) {
        set_lvo(b, 6, (APTR)lvo2_bm_obtain); set_lvo(b, 12, (APTR)lvo2_bm_release); set_lvo(b, 18, (APTR)lvo2_bm_read); set_lvo(b, 24, (APTR)lvo2_bm_write);
    } else if (k68_stricmp(name, "misc.resource") == 0) {
        set_lvo(b, 6, (APTR)lvo2_misc_alloc); set_lvo(b, 12, (APTR)lvo2_misc_free);
    } else if (k68_stricmp(name, "potgo.resource") == 0) {
        set_lvo(b, 6, (APTR)lvo2_pot_alloc); set_lvo(b, 12, (APTR)lvo2_pot_free); set_lvo(b, 18, (APTR)lvo2_pot_write);
    } else if (k68_stricmp(name, "ciaa.resource") == 0 || k68_stricmp(name, "ciab.resource") == 0 || k68_stricmp(name, "cia.resource") == 0) {
        set_lvo(b, 6, (APTR)lvo2_cia_add); set_lvo(b, 12, (APTR)lvo2_cia_rem); set_lvo(b, 18, (APTR)lvo2_cia_able); set_lvo(b, 24, (APTR)lvo2_cia_set);
    } else if (k68_stricmp(name, "disk.resource") == 0) {
        set_lvo(b, 6, (APTR)lvo2_dsk_alloc); set_lvo(b, 12, (APTR)lvo2_dsk_free); set_lvo(b, 18, (APTR)lvo2_dsk_get); set_lvo(b, 24, (APTR)lvo2_dsk_give); set_lvo(b, 30, (APTR)lvo2_dsk_getid); set_lvo(b, 36, (APTR)lvo2_dsk_readid);
    } else if (k68_stricmp(name, "card.resource") == 0) {
        set_lvo(b, 6, (APTR)lvo2_crd_own); set_lvo(b, 12, (APTR)lvo2_crd_rel); set_lvo(b, 18, (APTR)lvo2_crd_map);
        set_lvo(b, 24, (APTR)lvo2_crd_begacc); set_lvo(b, 30, (APTR)lvo2_crd_endacc); set_lvo(b, 36, (APTR)lvo2_crd_rdstat);
        set_lvo(b, 42, (APTR)lvo2_crd_rstrem); set_lvo(b, 48, (APTR)lvo2_crd_miscctrl); set_lvo(b, 54, (APTR)lvo2_crd_accspeed);
        set_lvo(b, 60, (APTR)lvo2_crd_progv); set_lvo(b, 66, (APTR)lvo2_crd_rstcard); set_lvo(b, 72, (APTR)lvo2_crd_copytuple);
        set_lvo(b, 78, (APTR)lvo2_crd_devtuple); set_lvo(b, 84, (APTR)lvo2_crd_xip); set_lvo(b, 90, (APTR)lvo2_crd_forcechg);
        set_lvo(b, 96, (APTR)lvo2_crd_chgcnt); set_lvo(b, 102, (APTR)lvo2_crd_iface);
    }
    exec_add_tail(&g_sysbase->ResourceList, &res->lib_Node);
}

void exec_add_library(struct Library *lib) { if (lib) exec_add_tail(&g_sysbase->LibList, &lib->lib_Node); }
void exec_rem_library(struct Library *lib) { if (lib) exec_remove(&lib->lib_Node); }
void exec_add_device(struct Device *dev)   { if (dev) exec_add_tail(&g_sysbase->DeviceList, &dev->dd_Library.lib_Node); }
void exec_rem_device(struct Device *dev)   { if (dev) exec_remove(&dev->dd_Library.lib_Node); }
void exec_add_resource(APTR res)           { if (res) exec_add_tail(&g_sysbase->ResourceList, (struct Node *)res); }
void exec_rem_resource(APTR res)           { if (res) exec_remove((struct Node *)res); }

struct Library *exec_open_library(const char *name, ULONG ver) {
    if (!name) return NULL;
    const char *lookup = name;
    if (k68_strnicmp(lookup, "LIBS:", 5) == 0) lookup += 5;
    else if (k68_strnicmp(lookup, "MUI:Libs/", 9) == 0) lookup += 9;
    else if (k68_strnicmp(lookup, "CLASSES:", 8) == 0) lookup += 8;
    else if (k68_strnicmp(lookup, "SYS:Classes/", 12) == 0) lookup += 12;
    else if (k68_strnicmp(lookup, "DEVS:", 5) == 0) lookup += 5;
    const char *base = lookup;
    for (const char *q = lookup; *q; q++) if (*q == '/' || *q == ':') base = q + 1;
    struct Node *n = exec_find_name(&g_sysbase->LibList, lookup);
    /* ClassAct 2.0/3.3 legacy alias: popcycle.gadget -> chooser.gadget */
    if (!n && (k68_stricmp(lookup, "gadgets/popcycle.gadget") == 0 || k68_stricmp(base, "popcycle.gadget") == 0)) {
        n = exec_find_name(&g_sysbase->LibList, "gadgets/chooser.gadget");
    }
    if (!n && base != lookup) n = exec_find_name(&g_sysbase->LibList, base);
    if (!n && lookup != name) n = exec_find_name(&g_sysbase->LibList, name);
    if (!n) {
        char alt[96];
        size_t bl = k68_strlen(base);
        if (bl > 7 && k68_stricmp(base + bl - 7, ".gadget") == 0) {
            k68_snprintf(alt, sizeof(alt), "gadgets/%s", base);
            n = exec_find_name(&g_sysbase->LibList, alt);
        } else if (bl > 6 && k68_stricmp(base + bl - 6, ".image") == 0) {
            k68_snprintf(alt, sizeof(alt), "images/%s", base);
            n = exec_find_name(&g_sysbase->LibList, alt);
        }
    }
    if (!n) {
        /* ramlib-style on-demand loader for genuine Hunk .library / .mcc / .class files */
        char probes[17][128];
        int pcnt = 0;
        for (const char *q = name; *q; q++) {
            if (*q == ':') { k68_snprintf(probes[pcnt++], sizeof(probes[0]), "%s", name); break; }
        }
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "PROGDIR:Classes/%s", lookup);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "PROGDIR:Libs/%s", lookup);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "PROGDIR:%s", lookup);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "LIBS:%s", lookup);
        if (base != lookup) k68_snprintf(probes[pcnt++], sizeof(probes[0]), "LIBS:%s", base);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "LIBS:AmiSSL/%s", base);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "AmiSSL:Libs/%s", base);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "LIBS:Compressors/%s", base);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "MUI:Libs/%s", lookup);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "MUI:Libs/mui/%s", base);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "LIBS:mui/%s", base);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "SYS:Classes/%s", lookup);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "CLASSES:%s", lookup);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "SYS:Classes/Gadgets/%s", base);
        k68_snprintf(probes[pcnt++], sizeof(probes[0]), "SYS:Classes/Images/%s", base);
        if (g_cwd[0]) {
            size_t cl = k68_strlen(g_cwd);
            if (cl > 0 && (g_cwd[cl - 1] == '/' || g_cwd[cl - 1] == ':'))
                k68_snprintf(probes[pcnt++], sizeof(probes[0]), "%s%s", g_cwd, lookup);
            else
                k68_snprintf(probes[pcnt++], sizeof(probes[0]), "%s/%s", g_cwd, lookup);
        } else {
            k68_snprintf(probes[pcnt++], sizeof(probes[0]), "%s", lookup);
        }
        for (int pi = 0; pi < pcnt; pi++) {
            fs_stat_t st;
            if (vfs_stat(probes[pi], &st) != 0 || (st.mode & FS_MODE_IFDIR)) continue;
            uint8_t magic[4];
            uint32_t mn = 0;
            if (vfs_read_all(probes[pi], magic, 4, &mn) == 0 && mn >= 4 &&
                fs_rd32be(magic) == 0x000003F3U) {
                struct Library *loaded = hunk_load_library(probes[pi]);
                if (loaded) {
                    loaded->lib_Flags |= LIBF_DISK_HUNK;
                    n = &loaded->lib_Node;
                    break;
                }
            }
        }
    }
    struct Library *res = NULL;
    if (n) {
        struct Library *lib = (struct Library *)n;
        if (ver == 0 || lib->lib_Version >= ver) {
            if (lib->lib_Flags & LIBF_DISK_HUNK) {
                res = (struct Library *)k68_call_lib_lvo(lib, -6, ver, 0, NULL);
            } else {
                lib->lib_OpenCnt++;
                res = lib;
            }
        }
    }
    return res;
}

struct Library *exec_old_open_library(const char *name) {
    return exec_open_library(name, 0);
}

struct Library *exec_tagged_open_lib(LONG tag) {
    static const char *const map[] = {
        NULL, "graphics.library", "layers.library", "intuition.library",
        "dos.library", "icon.library", "expansion.library", "utility.library",
        "keymap.library", "gadtools.library", "workbench.library"
    };
    if (tag >= 1 && tag <= 10) return exec_open_library(map[tag], 0);
    return NULL;
}

void exec_close_library(struct Library *lib) {
    if (!lib) return;
    if (lib->lib_Flags & LIBF_DISK_HUNK) {
        (void)k68_call_lib_lvo(lib, -12, 0, 0, NULL);
        return;
    }
    if (lib->lib_OpenCnt > 0) lib->lib_OpenCnt--;
}

void exec_expunge_unused_libs(void) {
    if (!g_sysbase) return;
    struct Node *n = g_sysbase->LibList.lh_Head;
    while (n && n->ln_Succ) {
        struct Node *nx = n->ln_Succ;
        struct Library *lib = (struct Library *)n;
        if ((lib->lib_Flags & LIBF_DISK_HUNK) && lib->lib_OpenCnt == 0) {
            (void)k68_call_lib_lvo(lib, -18, 0, 0, NULL);
        }
        n = nx;
    }
}

/* Register ALL Kickstart 3.1 / 3.2 (v40-v47) Libraries, Devices, Resources & ReAction Classes */
void kickstart_register_all_modules(void) {
    exec_register_library("dos.library",               47, 4,  "dos 47.4 (OS3.2)",       NULL, 1164);
    exec_register_library("utility.library",           47, 3,  "utility 47.3 (OS3.2)",   NULL, 468);
    exec_register_library("expansion.library",         47, 1,  "expansion 47.1 (OS3.2)", NULL, 240);
    exec_register_library("rexxsyslib.library",        47, 1,  "rexxsyslib 47.1 (OS3.2)",NULL, 528);
    exec_register_library("mathffp.library",           47, 1,  "mathffp 47.1 (OS3.2)",   NULL, 180);
    exec_register_library("mathtrans.library",         47, 1,  "mathtrans 47.1 (OS3.2)", NULL, 180);
    exec_register_library("mathieeesingbas.library",   47, 1,  "mathieeesingbas 47.1 (OS3.2)", NULL, 180);
    exec_register_library("mathieeesingtrans.library", 47, 1,  "mathieeesingtrans 47.1 (OS3.2)", NULL, 180);
    exec_register_library("mathieeedoubbas.library",   47, 1,  "mathieeedoubbas 47.1 (OS3.2)", NULL, 180);
    exec_register_library("mathieeedoubtrans.library", 47, 1,  "mathieeedoubtrans 47.1 (OS3.2)", NULL, 180);
    exec_register_library("locale.library",            47, 2,  "locale 47.2 (OS3.2)",    NULL, 240);
    exec_register_library("keymap.library",            47, 1,  "keymap 47.1 (OS3.2)",    NULL, 120);
    exec_register_library("iffparse.library",          47, 1,  "iffparse 47.1 (OS3.2)",  NULL, 300);
    exec_register_library("diskfont.library",          47, 3,  "diskfont 47.3 (Bmp/CG/TTF/OTF)", NULL, 180);
    exec_register_library("icon.library",              47, 5,  "icon 47.5 (TrueColor/PNG/OS4/Glow/NewIcon/Planar)", NULL, 240);
    exec_register_library("version.library",           47, 3,  "version 47.3",           NULL, 60);
    exec_register_library("realtime.library",          47, 1,  "realtime 47.1 (OS3.2)",  NULL, 120);
    exec_register_library("translator.library",        47, 1,  "translator 47.1 (OS3.2)",NULL, 60);
    exec_register_library("lowlevel.library",          47, 1,  "lowlevel 47.1 (OS3.2)",  NULL, 144);
    exec_register_library("nonvolatile.library",       47, 1,  "nonvolatile 47.1 (OS3.2)",NULL, 120);
    exec_register_library("graphics.library",          47, 7,  "graphics 47.7 (OS3.2 RTG32)", NULL, 1140);
    exec_register_library("layers.library",            47, 2,  "layers 47.2 (OS3.2)",    NULL, 240);
    exec_register_library("intuition.library",         47, 20, "intuition 47.20 (OS3.2)",NULL, 1236);
    {
        uint8_t *dosb = (uint8_t *)exec_find_name(&g_sysbase->LibList, "dos.library");
        if (dosb) {
            uint8_t *root_node = (uint8_t *)exec_alloc_vec(64, MEMF_PUBLIC | MEMF_CLEAR);
            uint8_t *dos_info  = (uint8_t *)exec_alloc_vec(64, MEMF_PUBLIC | MEMF_CLEAR);
            if (root_node && dos_info) {
                fs_wr32be(root_node + 0x18, ((uint32_t)(uintptr_t)dos_info) >> 2); /* rn_Info = BPTR(DosInfo) */
                fs_wr32be(dosb + 0x22, (uint32_t)(uintptr_t)root_node);              /* dl_Root */
            }
            fs_wr32be(dosb + 0x3E, (uint32_t)(uintptr_t)exec_find_name(&g_sysbase->LibList, "utility.library"));
            fs_wr32be(dosb + 0x42, (uint32_t)(uintptr_t)exec_find_name(&g_sysbase->LibList, "intuition.library"));
        }
    }
    exec_register_library("workbench.library",         47, 10, "workbench 47.10 (OS3.2)",NULL, 240);
    exec_register_library("gadtools.library",          47, 2,  "gadtools 47.2 (OS3.2)",  NULL, 240);
    exec_register_library("asl.library",               47, 2,  "asl 47.2 (OS3.2)",       NULL, 120);
    exec_register_library("commodities.library",       47, 2,  "commodities 47.2 (OS3.2)",NULL, 240);
    exec_register_library("datatypes.library",         47, 5,  "datatypes 47.5 (171 types: Core/Web/Retro/IFF85/Aminet)", NULL, 300);
    exec_register_library("amigaguide.library",        47, 1,  "amigaguide 47.1 (OS3.2)",NULL, 240);
    exec_register_library("bullet.library",            47, 1,  "bullet 47.1 (OS3.2 Intellifont)", NULL, 120);
    exec_register_library("colorwheel.library",        47, 1,  "colorwheel 47.1 (OS3.2)",NULL, 60);
    exec_register_library("bsdsocket.library",         4,  307,"bsdsocket 4.307 (Roadshow/AmiTCP/Miami)",NULL, 864);
    exec_register_library("cybergraphics.library",     52, 0,  "cybergraphics 52.0 (RTG)", NULL, 264);
    exec_register_library("Picasso96API.library",      2,  40, "Picasso96API 2.40 (RTG)",   NULL, 210);
    exec_register_library("rtg.library",               40, 3994,"rtg 40.3994 (Picasso96)",  NULL, 210);
    exec_register_library("Picasso96/rtg.library",     40, 3994,"rtg 40.3994 (Picasso96)",  NULL, 210);
    exec_register_library("Picasso96/emulation.library",41,400,"emulation 41.400 (Picasso96)", NULL, 120);
    exec_register_library("Picasso96/PicassoIV.card",  7,  47, "PicassoIV.card 7.47 (GD5446/GOP)", NULL, 120);
    exec_register_library("Picasso96/uaegfx.card",     3,  10, "uaegfx.card 3.10 (RTG-GOP)", NULL, 120);
    exec_register_library("DEVS:AHI/intelhda.audio",   6,  6,  "intelhda.audio 6.6 (AHIsub)", NULL, 132);
    exec_register_library("ahi/intelhda.audio",        6,  6,  "intelhda.audio 6.6 (AHIsub)", NULL, 132);
    exec_register_library("camd.library",              40, 1,  "camd 40.1 (USB-MIDI)", NULL, 240);
    exec_register_library("muimaster.library",         20, 60, "muimaster 20.68060 (MUI 3.8/5)", NULL, 240);
    exec_register_library("highmem.library",           1,  0,  "highmem 1.0 (PC >4GiB/Bank/RAD)", NULL, 102);
    exec_register_library("680x0.library",             40, 2,  "680x0 40.2 (Clean-Room)", NULL, 60);
    exec_register_library("68060.library",             46, 15, "68060 46.15 (Clean-Room)", NULL, 240);
    exec_register_library("68040.library",             46, 15, "68040 46.15 (Clean-Room)", NULL, 240);
    exec_register_library("mmu.library",               46, 15, "mmu 46.15 (Clean-Room)", NULL, 264);
    exec_register_library("dtclass.library",           47, 3,  "dtclass 47.3 (OS3.2)", NULL, 48);
    exec_register_library("datatypes/picture.datatype",47, 3,  "picture.datatype 47.3", NULL, 48);
    exec_register_library("datatypes/text.datatype",   47, 3,  "text.datatype 47.3", NULL, 48);
    exec_register_library("datatypes/sound.datatype",  47, 3,  "sound.datatype 47.3", NULL, 48);
    exec_register_library("datatypes/animation.datatype",47,3, "animation.datatype 47.3", NULL, 48);
    exec_register_library("datatypes/amigaguide.datatype",47,3,"amigaguide.datatype 47.3", NULL, 48);
    exec_register_library("reqtools.library",          38, 1436,"reqtools 38.1436 (Clean-Room)", NULL, 156);
    {
        uint8_t *rtb = (uint8_t *)exec_find_name(&g_sysbase->LibList, "reqtools.library");
        if (rtb) {
            fs_wr32be(rtb + 0x2A, (uint32_t)(uintptr_t)exec_find_name(&g_sysbase->LibList, "intuition.library"));
            fs_wr32be(rtb + 0x2E, (uint32_t)(uintptr_t)exec_find_name(&g_sysbase->LibList, "graphics.library"));
            fs_wr32be(rtb + 0x32, (uint32_t)(uintptr_t)exec_find_name(&g_sysbase->LibList, "dos.library"));
            fs_wr32be(rtb + 0x36, (uint32_t)(uintptr_t)exec_find_name(&g_sysbase->LibList, "gadtools.library"));
            fs_wr32be(rtb + 0x3A, (uint32_t)(uintptr_t)exec_find_name(&g_sysbase->LibList, "utility.library"));
        }
    }
    exec_register_library("openurl.library",           7,  11, "openurl 7.11 (AmigaWeb)", NULL, 120);
    exec_register_library("resource.library",          47, 1,  "resource 47.1 (OS3.2 ReAction)", NULL, 96);

    exec_register_device("timer.device",     47, 1, "timer 47.1 (OS3.2)");
    exec_register_device("scsi.device",      47, 12,"scsi 47.12 (NVMe/SATA/USB TD64)");
    exec_register_device("pcblk.device",     47, 1, "pcblk 47.1 (Paravirt Block)");
    exec_register_device("amiganet.device",  4,  1, "amiganet 4.1 (SANA-II e1000/virtio)");
    exec_register_device("trackdisk.device", 47, 1, "trackdisk 47.1 (OS3.2)");
    exec_register_device("ramdrive.device",  47, 1, "ramdrive 47.1 (OS3.2)");
    exec_register_device("trackfile.device", 2,  4, "trackfile 2.4 (OS3.2 Virtual ADF/HDF)");
    exec_register_device("console.device",   47, 2, "console 47.2 (GOP+ANSI+Serial)");
    exec_register_device("input.device",     47, 1, "input 47.1 (OS3.2)");
    exec_register_device("keyboard.device",  47, 1, "keyboard 47.1 (USB HID)");
    exec_register_device("gameport.device",  47, 1, "gameport 47.1 (USB HID Mouse/Pad)");
    exec_register_device("audio.device",     47, 1, "audio 47.1 (Intel HDA)");
    exec_register_device("ahi.device",       6,  6, "ahi 6.6 (Intel HDA AHIsub)");
    exec_register_device("narrator.device",  37, 7, "narrator 37.7 (Klatt Formant Speech)");
    exec_register_device("midi.device",      47, 1, "midi 47.1 (USB-MIDI)");
    exec_register_device("printer.device",   47, 2, "printer 47.2 (PDF/Spooler)");
    exec_register_device("scanner.device",   47, 1, "scanner 47.1 (Epson/HP/Canon USB+WiFi)");
    exec_register_device("serial.device",    47, 1, "serial 47.1 (COM1)");
    exec_register_device("parallel.device",  47, 1, "parallel 47.1 (OS3.2)");
    exec_register_device("clipboard.device", 47, 1, "clipboard 47.1 (OS3.2)");
    exec_register_device("cd.device",        47, 1, "cd 47.1 (ISO9660/CDDA)");
    exec_register_device("mfm.device",       47, 1, "mfm 47.1 (CrossDOS PC Floppy)");
    exec_register_device("carddisk.device",  47, 1, "carddisk 47.1 (PCMCIA SRAM Disk)");
    exec_register_device("ahci.device",      47, 1, "ahci 47.1 (SATA AHCI TD64/NSD64)");
    exec_register_device("nvme.device",      47, 1, "nvme 47.1 (PCIe NVMe TD64/NSD64)");
    exec_register_device("usbscsi.device",   47, 1, "usbscsi 47.1 (USB Mass Storage TD64/NSD64)");
    exec_register_device("usbhid.device",    47, 1, "usbhid 47.1 (USB HID Keyboard/Mouse/Pad)");
    exec_register_device("lpr.device",       47, 1, "lpr 47.1 (Network LPR/RAW-9100 Printer)");
    exec_register_device("nullmodem.device", 47, 1, "nullmodem 47.1 (Virtual Loopback Serial)");
    exec_register_device("telser.device",    47, 1, "telser 47.1 (Virtual Hayes AT TCP Modem)");

    exec_register_resource("battclock.resource",  40, 1, "battclock 40.1");
    exec_register_resource("battmem.resource",    40, 1, "battmem 40.1");
    exec_register_resource("cia.resource",        40, 1, "cia 40.1");
    exec_register_resource("ciaa.resource",       40, 1, "ciaa 40.1");
    exec_register_resource("ciab.resource",       40, 1, "ciab 40.1");
    exec_register_resource("misc.resource",       40, 1, "misc 40.1");
    exec_register_resource("potgo.resource",      40, 1, "potgo 40.1");
    exec_register_resource("disk.resource",       40, 1, "disk 40.1");
    exec_register_resource("FileSystem.resource", 40, 1, "FileSystem 40.1");
    exec_register_resource("card.resource",       40, 1, "card 40.1");

    sys_libs_register_all();
}


/* ==================== Clean-Room printer.device Spooler (Default: Graphics PDF 1.4) ==================== */
static k68_prn_prefs_t g_prn_prefs = {
    PRN_DRV_PDF, 0, 0, 1,
    PRN_COLOR_AUTO_RGB, 0, 36, 1, 1,
    { 0, 0, 0 },
    "/tmp/PrintSpool/output.pdf",
    PRN_TRANS_FILE, 0, PRN_PORT_IPP,
    "", "/ipp/print", ""
};
static bool             g_prn_redirect_file = false;
static uint32_t         g_prn_job_seq = 0;
static char             g_prn_last_path[160] = "/tmp/PrintSpool/output.pdf";
static char             g_prn_last_src[160] = "";
static k68_prn_prefs_t  g_prn_last_prefs;
static bool             g_prn_has_last_prefs = false;
static prn_pdf_result_t g_prn_last_res;
static bool             g_prn_has_last = false;

static uint16_t prn_default_port_for_trans(uint8_t trans) {
    if (trans == PRN_TRANS_WIFI_RAW9100) return PRN_PORT_RAW9100;
    if (trans == PRN_TRANS_WIFI_BJNP)    return PRN_PORT_BJNP;
    return PRN_PORT_IPP;
}

void prn_reset_default_prefs(k68_prn_prefs_t *out) {
    if (!out) return;
    k68_memset(out, 0, sizeof(*out));
    out->driver_mode = PRN_DRV_PDF;
    out->paper_size  = 0;
    out->orientation = 0;
    out->quality     = 1;
    out->color_mode  = PRN_COLOR_AUTO_RGB;
    out->dither_mode = 0;
    out->margin_pt   = 36;
    out->copies      = 1;
    out->preview     = 1;
    k68_strcpy(out->output_path, "/tmp/PrintSpool/output.pdf");
    out->transport   = PRN_TRANS_FILE;
    out->wifi_proto  = 0;
    out->net_port    = PRN_PORT_IPP;
    out->net_host[0] = '\0';
    k68_strcpy(out->ipp_path, "/ipp/print");
    out->model_hint[0] = '\0';
}

void prn_get_prefs(k68_prn_prefs_t *out) {
    if (out) *out = g_prn_prefs;
}

void prn_set_prefs(const k68_prn_prefs_t *in) {
    if (!in) return;
    g_prn_prefs.driver_mode = (in->driver_mode <= PRN_DRV_MAX) ? in->driver_mode : PRN_DRV_PDF;
    g_prn_prefs.paper_size  = (in->paper_size <= 2) ? in->paper_size : 0;
    g_prn_prefs.orientation = (in->orientation <= 1) ? in->orientation : 0;
    g_prn_prefs.quality     = (in->quality <= 1) ? in->quality : 1;
    g_prn_prefs.color_mode  = (in->color_mode <= PRN_COLOR_FORCE_RGB) ? in->color_mode : PRN_COLOR_AUTO_RGB;
    g_prn_prefs.dither_mode = (in->dither_mode <= 2) ? in->dither_mode : 0;
    g_prn_prefs.margin_pt   = (in->margin_pt >= 12 && in->margin_pt <= 90) ? in->margin_pt : 36;
    g_prn_prefs.copies      = (in->copies >= 1 && in->copies <= 5) ? in->copies : 1;
    g_prn_prefs.preview     = in->preview ? 1 : 0;
    if (in->output_path[0]) {
        k68_strncpy(g_prn_prefs.output_path, in->output_path, sizeof(g_prn_prefs.output_path) - 1);
        g_prn_prefs.output_path[sizeof(g_prn_prefs.output_path) - 1] = '\0';
    } else if (!g_prn_prefs.output_path[0]) {
        k68_strcpy(g_prn_prefs.output_path, "/tmp/PrintSpool/output.pdf");
    }
    g_prn_prefs.transport  = (in->transport <= PRN_TRANS_MAX) ? in->transport : PRN_TRANS_FILE;
    g_prn_prefs.wifi_proto = in->wifi_proto;
    g_prn_prefs.net_port   = in->net_port ? in->net_port : prn_default_port_for_trans(g_prn_prefs.transport);
    k68_strncpy(g_prn_prefs.net_host, in->net_host, sizeof(g_prn_prefs.net_host) - 1);
    g_prn_prefs.net_host[sizeof(g_prn_prefs.net_host) - 1] = '\0';
    if (in->ipp_path[0]) {
        k68_strncpy(g_prn_prefs.ipp_path, in->ipp_path, sizeof(g_prn_prefs.ipp_path) - 1);
        g_prn_prefs.ipp_path[sizeof(g_prn_prefs.ipp_path) - 1] = '\0';
    } else {
        k68_strcpy(g_prn_prefs.ipp_path, "/ipp/print");
    }
    k68_strncpy(g_prn_prefs.model_hint, in->model_hint, sizeof(g_prn_prefs.model_hint) - 1);
    g_prn_prefs.model_hint[sizeof(g_prn_prefs.model_hint) - 1] = '\0';
}

int prn_save_prefs_iff(const k68_prn_prefs_t *in) {
    extern int wb_pref_save_printer_ex(const char *path, const void *st,
                                       uint8_t paper_size, uint8_t quality,
                                       uint8_t left_margin, uint8_t right_margin,
                                       const void *prnt_raw, uint32_t prnt_sz);
    extern struct wb_prefs_state g_wb_prefs;
    k68_prn_prefs_t p = in ? *in : g_prn_prefs;
    prn_set_prefs(&p);
    int r1 = wb_pref_save_printer_ex("ENV:Sys/printer.prefs", &g_wb_prefs,
                                     p.paper_size, p.quality, 5, 75,
                                     &g_prn_prefs, (uint32_t)sizeof(g_prn_prefs));
    int r2 = wb_pref_save_printer_ex("ENVARC:Sys/printer.prefs", &g_wb_prefs,
                                     p.paper_size, p.quality, 5, 75,
                                     &g_prn_prefs, (uint32_t)sizeof(g_prn_prefs));
    return (r1 == 0 && r2 == 0) ? 0 : -1;
}

void prn_get_last_job(char *path_out, size_t path_sz, struct prn_pdf_result *res_out) {
    if (path_out && path_sz > 0) {
        k68_strncpy(path_out, g_prn_last_path, path_sz - 1);
        path_out[path_sz - 1] = '\0';
    }
    if (res_out) {
        if (g_prn_has_last) *res_out = g_prn_last_res;
        else k68_memset(res_out, 0, sizeof(*res_out));
    }
}

static void prn_record_last(const char *src_path, const char *out_path, const k68_prn_prefs_t *pp) {
    if (out_path && out_path[0]) {
        k68_strncpy(g_prn_last_path, out_path, sizeof(g_prn_last_path) - 1);
        g_prn_last_path[sizeof(g_prn_last_path) - 1] = '\0';
    }
    if (src_path && src_path[0]) {
        k68_strncpy(g_prn_last_src, src_path, sizeof(g_prn_last_src) - 1);
        g_prn_last_src[sizeof(g_prn_last_src) - 1] = '\0';
    } else if (out_path && out_path[0]) {
        k68_strncpy(g_prn_last_src, out_path, sizeof(g_prn_last_src) - 1);
        g_prn_last_src[sizeof(g_prn_last_src) - 1] = '\0';
    }
    if (pp) {
        g_prn_last_prefs = *pp;
        g_prn_has_last_prefs = true;
    }
}

void prn_get_last_source(char *src_out, size_t src_sz, k68_prn_prefs_t *prefs_out) {
    if (src_out && src_sz > 0) {
        const char *s = g_prn_last_src[0] ? g_prn_last_src : g_prn_last_path;
        k68_strncpy(src_out, s, src_sz - 1);
        src_out[src_sz - 1] = '\0';
    }
    if (prefs_out) {
        *prefs_out = g_prn_has_last_prefs ? g_prn_last_prefs : g_prn_prefs;
    }
}

bool prn_toggle_cmd_redirect(void) {
    g_prn_redirect_file = !g_prn_redirect_file;
    return g_prn_redirect_file;
}

void prn_get_stats(uint32_t *out_bytes, uint32_t *out_jobs, bool *out_redirect) {
    if (out_bytes) *out_bytes = pv_r32(KPV_PRN_BASE + 0x14);
    if (out_jobs)  *out_jobs  = pv_r32(KPV_PRN_BASE + 0x18);
    if (out_redirect) *out_redirect = g_prn_redirect_file;
}

static void prn_send_buf(const uint8_t *data, uint32_t len) {
    if (g_prn_redirect_file || !data || len == 0) return;
    static uint8_t tx_chunk[4096];
    uint32_t done = 0;
    while (done < len) {
        uint32_t ch = len - done;
        if (ch > sizeof(tx_chunk)) ch = sizeof(tx_chunk);
        k68_memcpy(tx_chunk, data + done, ch);
        pv_w32(KPV_PRN_BASE + 0x08, (uint32_t)(uintptr_t)tx_chunk);
        pv_w32(KPV_PRN_BASE + 0x0C, ch);
        pv_w32(KPV_PRN_BASE + 0x10, 1); /* WRITE_BUF */
        done += ch;
    }
}

static void prn_send_file_head(const char *path) {
    if (g_prn_redirect_file || !path) return;
    uint8_t head[4096];
    uint32_t rd = 0;
    if (vfs_read_at(path, 0, head, sizeof(head), &rd) == 0 && rd > 0) {
        prn_send_buf(head, rd);
    }
    pv_w32(KPV_PRN_BASE + 0x10, 3); /* FLUSH_JOB */
}

static int prn_dispatch_transport(const k68_prn_prefs_t *pp, const char *job_name,
                                  const uint8_t *data, uint32_t len,
                                  char *tinfo_out, size_t tinfo_sz) {
    if (!pp || !data || len == 0) return -1;
    if (pp->transport == PRN_TRANS_FILE) {
        uint32_t head_n = (len > 4096U) ? 4096U : len;
        prn_send_buf(data, head_n);
        if (!g_prn_redirect_file) pv_w32(KPV_PRN_BASE + 0x10, 3); /* FLUSH_JOB */
        if (tinfo_out && tinfo_sz) k68_snprintf(tinfo_out, tinfo_sz, "via=FILE");
        return 0;
    }
    if (pp->transport == PRN_TRANS_USB) {
        prn_send_buf(data, len);
        pv_w32(KPV_PRN_BASE + 0x10, 3); /* FLUSH_JOB */
        uint32_t st = pv_r32(KPV_PRN_BASE + 0x04);
        if (tinfo_out && tinfo_sz) {
            k68_snprintf(tinfo_out, tinfo_sz, "via=USB(%uB,%s)", len, st == 0 ? "OK" : "ERR");
        }
        return (st == 0) ? 0 : -1;
    }
    if (!pp->net_host[0]) {
        if (tinfo_out && tinfo_sz) k68_snprintf(tinfo_out, tinfo_sz, "via=ERR(no-host)");
        return -1;
    }
    if (pp->transport == PRN_TRANS_WIFI_IPP) {
        prn_ipp_status_t ist;
        k68_memset(&ist, 0, sizeof(ist));
        uint16_t port = pp->net_port ? pp->net_port : PRN_PORT_IPP;
        int rc = prn_wifi_ipp_print(pp->net_host, port, pp->ipp_path,
                                    prn_vendor_mime_type(pp->driver_mode),
                                    job_name ? job_name : "AmigaOS68k",
                                    data, len, &ist);
        if (tinfo_out && tinfo_sz) {
            k68_snprintf(tinfo_out, tinfo_sz, "via=IPP(%s:%u,st=0x%04x,job=%u)",
                         pp->net_host, (unsigned)port, (unsigned)ist.status_code, (unsigned)ist.job_id);
        }
        return rc;
    }
    if (pp->transport == PRN_TRANS_WIFI_RAW9100) {
        uint16_t port = pp->net_port ? pp->net_port : PRN_PORT_RAW9100;
        int rc = prn_wifi_raw9100_send(pp->net_host, port, data, len);
        if (tinfo_out && tinfo_sz) {
            k68_snprintf(tinfo_out, tinfo_sz, "via=RAW9100(%s:%u,%uB,%s)",
                         pp->net_host, (unsigned)port, len, rc == 0 ? "OK" : "ERR");
        }
        return rc;
    }
    if (pp->transport == PRN_TRANS_WIFI_BJNP) {
        uint16_t port = pp->net_port ? pp->net_port : PRN_PORT_BJNP;
        int rc = prn_wifi_bjnp_print(pp->net_host, port, job_name ? job_name : "AmigaOS68k", data, len);
        if (tinfo_out && tinfo_sz) {
            k68_snprintf(tinfo_out, tinfo_sz, "via=BJNP(%s:%u,%uB,%s)",
                         pp->net_host, (unsigned)port, len, rc == 0 ? "OK" : "ERR");
        }
        return rc;
    }
    return -1;
}

static int prn_dispatch_file(const k68_prn_prefs_t *pp, const char *job_name,
                             const char *path, char *tinfo_out, size_t tinfo_sz) {
    if (!pp || !path) return -1;
    if (pp->transport == PRN_TRANS_FILE) {
        prn_send_file_head(path);
        if (tinfo_out && tinfo_sz) k68_snprintf(tinfo_out, tinfo_sz, "via=FILE");
        return 0;
    }
    fs_stat_t st;
    if (vfs_stat(path, &st) != 0 || st.size > (4U * 1024U * 1024U)) return -1;
    uint32_t sz = (uint32_t)st.size;
    uint8_t *buf = (uint8_t *)k68_malloc(sz ? sz : 1U);
    if (!buf) return -1;
    uint32_t got = 0;
    int rc = -1;
    if (vfs_read_all(path, buf, sz, &got) == 0 && got > 0) {
        rc = prn_dispatch_transport(pp, job_name, buf, got, tinfo_out, tinfo_sz);
    }
    k68_free(buf);
    return rc;
}

static void prn_ensure_spool_dir(char *dir_out, size_t dir_sz) {
    fs_stat_t st;
    if (vfs_stat("/tmp/PrintSpool", &st) == 0 || vfs_mkdir("/tmp/PrintSpool") == 0) {
        k68_strncpy(dir_out, "/tmp/PrintSpool", dir_sz - 1);
        dir_out[dir_sz - 1] = '\0';
        return;
    }
    if (vfs_stat("T:PrintSpool", &st) != 0) (void)vfs_mkdir("T:PrintSpool");
    k68_strncpy(dir_out, "T:PrintSpool", dir_sz - 1);
    dir_out[dir_sz - 1] = '\0';
}

static void prn_ensure_parent_dir(const char *path) {
    if (!path || !path[0]) return;
    char dir[48];
    if (k68_strncmp(path, "/tmp/PrintSpool/", 16) == 0 || k68_strncmp(path, "T:PrintSpool/", 13) == 0) {
        prn_ensure_spool_dir(dir, sizeof(dir));
        return;
    }
    char parent[160];
    k68_strncpy(parent, path, sizeof(parent) - 1);
    parent[sizeof(parent) - 1] = '\0';
    char *last = NULL;
    for (char *p = parent; *p; p++) if (*p == '/') last = p;
    if (last && last != parent) {
        *last = '\0';
        fs_stat_t st;
        if (vfs_stat(parent, &st) != 0) (void)vfs_mkdir(parent);
    }
}

static void prn_fill_pdf_opts(const k68_prn_prefs_t *pp, const char *title, prn_pdf_opts_t *out) {
    k68_memset(out, 0, sizeof(*out));
    out->paper_size  = pp->paper_size;
    out->orientation = pp->orientation;
    out->quality     = pp->quality;
    out->color_mode  = pp->color_mode;
    out->dither_mode = pp->dither_mode;
    out->margin_pt   = pp->margin_pt ? pp->margin_pt : 36;
    out->copies      = pp->copies ? pp->copies : 1;
    out->title       = title;
}

static void prn_fill_pdl_opts(const k68_prn_prefs_t *pp, const char *title, prn_pdl_opts_t *out) {
    k68_memset(out, 0, sizeof(*out));
    out->driver_mode = pp->driver_mode;
    out->paper_size  = pp->paper_size;
    out->orientation = pp->orientation;
    out->quality     = pp->quality;
    out->color_mode  = pp->color_mode;
    out->dither_mode = pp->dither_mode;
    out->margin_pt   = pp->margin_pt ? pp->margin_pt : 36;
    out->copies      = pp->copies ? pp->copies : 1;
    out->title       = title;
}

static const char *prn_drv_name(uint8_t d) {
    return prn_vendor_driver_name(d);
}

static bool prn_is_vendor_drv(uint8_t d) {
    return (d >= PRN_DRV_EPSON_ESCP2 && d <= PRN_DRV_CANON_PWG);
}

int prn_reset(char *status_out, size_t status_sz) {
    pv_w32(KPV_PRN_BASE + 0x10, 2); /* RESET/INIT */
    uint32_t st = pv_r32(KPV_PRN_BASE + 0x04);
    uint32_t tb = pv_r32(KPV_PRN_BASE + 0x14);
    uint32_t jb = pv_r32(KPV_PRN_BASE + 0x18);
    if (status_out && status_sz > 0) {
        k68_snprintf(status_out, status_sz,
                     "printer.device reset: status=%s drv=%s trans=%s jobs=%u total=%u B",
                     st == 0 ? "ONLINE" : "OFFLINE",
                     prn_drv_name(g_prn_prefs.driver_mode),
                     prn_vendor_transport_name(g_prn_prefs.transport),
                     jb, tb);
    }
    return (st == 0) ? 0 : -1;
}

int prn_resolve_effective_target(k68_prn_prefs_t *pp, char *status_out, size_t status_sz) {
    if (!pp) return 0;
    if (!pp->output_path[0]) {
        k68_strcpy(pp->output_path, "/tmp/PrintSpool/output.pdf");
    }
    prn_discovered_t udev;
    k68_memset(&udev, 0, sizeof(udev));
    int usb_ok = (prn_usb_query_device(&udev) == 0);
    if (pp->transport == PRN_TRANS_USB && !usb_ok) {
        pp->transport   = PRN_TRANS_FILE;
        pp->driver_mode = PRN_DRV_PDF;
        if (status_out && status_sz) {
            k68_snprintf(status_out, status_sz,
                         "No USB printer detected - defaulting to PDF Print (%s)", pp->output_path);
        }
        return 1;
    }
    if (pp->transport >= PRN_TRANS_WIFI_IPP && !pp->net_host[0]) {
        pp->transport   = PRN_TRANS_FILE;
        pp->driver_mode = PRN_DRV_PDF;
        if (status_out && status_sz) {
            k68_snprintf(status_out, status_sz,
                         "No WiFi printer configured - defaulting to PDF Print (%s)", pp->output_path);
        }
        return 1;
    }
    if (!usb_ok && pp->transport == PRN_TRANS_FILE && !pp->net_host[0]) {
        if (status_out && status_sz) {
            k68_snprintf(status_out, status_sz,
                         "No printer detected - PDF Print default (%s)", pp->output_path);
        }
        return 0;
    }
    if (usb_ok && pp->transport == PRN_TRANS_USB && status_out && status_sz) {
        k68_snprintf(status_out, status_sz,
                     "USB printer ready: %s (%s)",
                     udev.model[0] ? udev.model : prn_vendor_name(udev.vendor),
                     prn_vendor_driver_name(pp->driver_mode));
    }
    return 0;
}

int prn_write_job_ex(const char *src_path, const uint8_t *raw_data, uint32_t raw_len,
                     const char *out_override, const k68_prn_prefs_t *prefs_override,
                     char *out_path_used, size_t out_path_sz,
                     struct prn_pdf_result *res_out,
                     char *summary_out, size_t summary_sz) {
    k68_prn_prefs_t pp = prefs_override ? *prefs_override : g_prn_prefs;
    char fb_note[160] = "";
    int fell_back = prn_resolve_effective_target(&pp, fb_note, sizeof(fb_note));
    (void)fell_back;
    uint32_t job_id = ++g_prn_job_seq;
    char tinfo[96] = "via=FILE";

    if (pp.driver_mode == PRN_DRV_PDF) {
        char dir[48], out_path[160];
        if (out_override && out_override[0]) {
            k68_strncpy(out_path, out_override, sizeof(out_path) - 1);
            out_path[sizeof(out_path) - 1] = '\0';
            prn_ensure_parent_dir(out_path);
        } else if (pp.output_path[0]) {
            k68_strncpy(out_path, pp.output_path, sizeof(out_path) - 1);
            out_path[sizeof(out_path) - 1] = '\0';
            prn_ensure_parent_dir(out_path);
        } else {
            prn_ensure_spool_dir(dir, sizeof(dir));
            k68_snprintf(out_path, sizeof(out_path), "%s/job_%04u.pdf", dir, job_id);
        }

        prn_pdf_opts_t popts;
        prn_fill_pdf_opts(&pp, src_path ? src_path : "Document", &popts);
        prn_pdf_result_t res;
        k68_memset(&res, 0, sizeof(res));
        if (prn_pdf_print_file(src_path, raw_data, raw_len, out_path, &popts, &res) != 0) {
            if (summary_out && summary_sz) {
                k68_snprintf(summary_out, summary_sz, "PrintFiles: failed to print PDF from %s -> %s",
                             src_path ? src_path : "(memory)", out_path);
            }
            return -1;
        }
        int trc = prn_dispatch_file(&pp, src_path ? src_path : "Document", out_path, tinfo, sizeof(tinfo));
        prn_record_last(src_path, out_path, &pp);
        g_prn_last_res = res;
        g_prn_has_last = true;
        if (out_path_used && out_path_sz) {
            k68_strncpy(out_path_used, out_path, out_path_sz - 1);
            out_path_used[out_path_sz - 1] = '\0';
        }
        if (res_out) *res_out = res;
        uint32_t tb = pv_r32(KPV_PRN_BASE + 0x14);
        uint32_t jb = pv_r32(KPV_PRN_BASE + 0x18);
        if (summary_out && summary_sz) {
            k68_snprintf(summary_out, summary_sz,
                         "Job #%u [PDF %s] %u B (%ux%u pt, %u pg) -> %s %s (kmod jobs=%u total=%u B)",
                         job_id, prn_pdf_color_label(res.is_mono, res.bpc),
                         res.pdf_bytes, res.page_w_pt, res.page_h_pt, (unsigned)res.pages,
                         out_path, tinfo, jb, tb);
        }
        return trc;
    }

    if (prn_is_vendor_drv(pp.driver_mode)) {
        char dir[48], out_path[160];
        if (out_override && out_override[0]) {
            k68_strncpy(out_path, out_override, sizeof(out_path) - 1);
            out_path[sizeof(out_path) - 1] = '\0';
            prn_ensure_parent_dir(out_path);
        } else {
            prn_ensure_spool_dir(dir, sizeof(dir));
            k68_snprintf(out_path, sizeof(out_path), "%s/job_%04u.%s",
                         dir, job_id, prn_vendor_driver_ext(pp.driver_mode));
        }
        prn_pdl_opts_t popts;
        prn_fill_pdl_opts(&pp, src_path ? src_path : "Document", &popts);
        uint8_t *enc = NULL;
        uint32_t enc_len = 0;
        prn_pdl_job_t job;
        if (prn_vendor_encode_file(src_path, raw_data, raw_len, &popts, &enc, &enc_len, &job) != 0 || !enc) {
            if (summary_out && summary_sz) {
                k68_snprintf(summary_out, summary_sz, "PrintFiles: failed encoding %s for %s",
                             src_path ? src_path : "(memory)", prn_drv_name(pp.driver_mode));
            }
            return -1;
        }
        (void)vfs_write_all(out_path, enc, enc_len);
        int trc = prn_dispatch_transport(&pp, src_path ? src_path : "Document", enc, enc_len, tinfo, sizeof(tinfo));
        prn_record_last(src_path, out_path, &pp);
        k68_free(enc);
        if (out_path_used && out_path_sz) {
            k68_strncpy(out_path_used, out_path, out_path_sz - 1);
            out_path_used[out_path_sz - 1] = '\0';
        }
        uint32_t tb = pv_r32(KPV_PRN_BASE + 0x14);
        uint32_t jb = pv_r32(KPV_PRN_BASE + 0x18);
        if (summary_out && summary_sz) {
            k68_snprintf(summary_out, summary_sz,
                         "Job #%u [%s %s] %u B -> %s %s (kmod jobs=%u total=%u B)",
                         job_id, prn_drv_name(pp.driver_mode),
                         job.is_mono ? "Mono" : "Colour",
                         enc_len, out_path, tinfo, jb, tb);
        }
        return trc;
    }

    uint8_t *owned = NULL;
    const uint8_t *data = raw_data;
    uint32_t len = raw_len;
    if (!data && src_path && src_path[0]) {
        fs_stat_t st;
        if (vfs_stat(src_path, &st) != 0 || !(st.mode & FS_MODE_IFREG)) {
            if (summary_out && summary_sz) k68_snprintf(summary_out, summary_sz, "PrintFiles: file not found: %s", src_path);
            return -1;
        }
        len = (st.size > 32768ULL) ? 32768U : (uint32_t)st.size;
        owned = (uint8_t *)k68_malloc(len + 1U);
        if (!owned) return -1;
        uint32_t rd = 0;
        if (vfs_read_at(src_path, 0, owned, len, &rd) != 0) { k68_free(owned); return -1; }
        len = rd;
        data = owned;
    }
    if (!data) return -1;

    char dir[48], out_path[160];
    if (out_override && out_override[0]) {
        k68_strncpy(out_path, out_override, sizeof(out_path) - 1);
        out_path[sizeof(out_path) - 1] = '\0';
        prn_ensure_parent_dir(out_path);
    } else {
        prn_ensure_spool_dir(dir, sizeof(dir));
        const char *ext = (pp.driver_mode == PRN_DRV_PS) ? "ps" :
                          (pp.driver_mode == PRN_DRV_ESCP2) ? "escp" : "txt";
        k68_snprintf(out_path, sizeof(out_path), "%s/job_%04u.%s", dir, job_id, ext);
    }

    uint32_t cap = len + 256U;
    uint8_t *fmt = (uint8_t *)k68_malloc(cap);
    if (!fmt) { if (owned) k68_free(owned); return -1; }
    uint32_t flen = 0;

    if (pp.driver_mode == PRN_DRV_ESCP2) {
        /* Generic ESC/P2 */
        fmt[flen++] = 0x1B; fmt[flen++] = '@';
        fmt[flen++] = 0x1B; fmt[flen++] = 'x'; fmt[flen++] = (uint8_t)(pp.quality ? 1 : 0);
        k68_memcpy(fmt + flen, data, len); flen += len;
        fmt[flen++] = '\r'; fmt[flen++] = '\n'; fmt[flen++] = '\f';
    } else if (pp.driver_mode == PRN_DRV_PS) {
        /* PostScript Level 2 wrapper */
        const char *hdr = "%!PS-Adobe-2.0\n%%Creator: AmigaOS68k printer.device 40.2\n/Courier findfont 10 scalefont setfont\n72 720 moveto\n(";
        uint32_t hl = (uint32_t)k68_strlen(hdr);
        k68_memcpy(fmt, hdr, hl); flen = hl;
        for (uint32_t i = 0; i < len && flen + 64U < cap; i++) {
            uint8_t c = data[i];
            if (c == '(' || c == ')' || c == '\\') { fmt[flen++] = '\\'; fmt[flen++] = c; }
            else if (c == '\n') {
                const char *nl = ") show\n0 -12 rmoveto\n(";
                uint32_t nl_l = (uint32_t)k68_strlen(nl);
                if (flen + nl_l + 32U >= cap) break;
                k68_memcpy(fmt + flen, nl, nl_l); flen += nl_l;
            } else if (c >= 32 && c < 127) fmt[flen++] = c;
        }
        const char *ftr = ") show\nshowpage\n%%EOF\n";
        uint32_t ftr_l = (uint32_t)k68_strlen(ftr);
        if (flen + ftr_l < cap) { k68_memcpy(fmt + flen, ftr, ftr_l); flen += ftr_l; }
    } else {
        k68_memcpy(fmt, data, len); flen = len;
    }

    (void)vfs_write_all(out_path, fmt, flen);
    int trc = prn_dispatch_transport(&pp, src_path ? src_path : "Document", fmt, flen, tinfo, sizeof(tinfo));
    prn_record_last(src_path, out_path, &pp);

    if (out_path_used && out_path_sz) {
        k68_strncpy(out_path_used, out_path, out_path_sz - 1);
        out_path_used[out_path_sz - 1] = '\0';
    }
    uint32_t tb = pv_r32(KPV_PRN_BASE + 0x14);
    uint32_t jb = pv_r32(KPV_PRN_BASE + 0x18);
    if (summary_out && summary_sz) {
        const char *mode_s = (pp.driver_mode == PRN_DRV_PS) ? "PostScript" :
                             (pp.driver_mode == PRN_DRV_ESCP2) ? "ESC/P2" : "RawText";
        k68_snprintf(summary_out, summary_sz,
                     "Job #%u [%s] %u B -> %s %s (kmod jobs=%u total=%u B)",
                     job_id, mode_s, flen, out_path, tinfo, jb, tb);
    }
    k68_free(fmt);
    if (owned) k68_free(owned);
    return trc;
}

int prn_write_job(const char *src_path, const uint8_t *raw_data, uint32_t raw_len,
                  char *summary_out, size_t summary_sz) {
    return prn_write_job_ex(src_path, raw_data, raw_len, NULL, NULL, NULL, 0, NULL, summary_out, summary_sz);
}

int prn_graphic_dump_ex(const uint32_t *argb, uint32_t w, uint32_t h,
                        const char *out_override, const k68_prn_prefs_t *prefs_override,
                        char *out_path_used, size_t out_path_sz,
                        struct prn_pdf_result *res_out,
                        char *summary_out, size_t summary_sz) {
    if (!argb || w == 0 || h == 0) return -1;
    k68_prn_prefs_t pp = prefs_override ? *prefs_override : g_prn_prefs;
    (void)prn_resolve_effective_target(&pp, NULL, 0);
    char dir[48], out_path[160], tinfo[96] = "via=FILE";

    if (pp.driver_mode == PRN_DRV_PDF) {
        if (out_override && out_override[0]) {
            k68_strncpy(out_path, out_override, sizeof(out_path) - 1);
            out_path[sizeof(out_path) - 1] = '\0';
            prn_ensure_parent_dir(out_path);
        } else {
            prn_ensure_spool_dir(dir, sizeof(dir));
            k68_snprintf(out_path, sizeof(out_path), "%s/graphic_dump.pdf", dir);
        }
        prn_pdf_opts_t popts;
        prn_fill_pdf_opts(&pp, "Screen GraphicDump", &popts);
        uint8_t *pdf = NULL;
        uint32_t pdf_len = 0;
        prn_pdf_result_t res;
        k68_memset(&res, 0, sizeof(res));
        if (prn_pdf_build_image((const ULONG *)argb, w, h, &popts, &pdf, &pdf_len, &res) != 0 || !pdf) {
            if (summary_out && summary_sz) k68_snprintf(summary_out, summary_sz, "GraphicDump: PDF encode failed");
            return -1;
        }
        int wrc = vfs_write_all(out_path, pdf, pdf_len);
        int trc = prn_dispatch_transport(&pp, "GraphicDump", pdf, pdf_len, tinfo, sizeof(tinfo));
        k68_free(pdf);
        if (wrc != 0) {
            if (summary_out && summary_sz) k68_snprintf(summary_out, summary_sz, "GraphicDump: write failed (%s)", out_path);
            return -1;
        }
        prn_record_last(NULL, out_path, &pp);
        g_prn_last_res = res;
        g_prn_has_last = true;
        if (out_path_used && out_path_sz) {
            k68_strncpy(out_path_used, out_path, out_path_sz - 1);
            out_path_used[out_path_sz - 1] = '\0';
        }
        if (res_out) *res_out = res;
        uint32_t tb = pv_r32(KPV_PRN_BASE + 0x14);
        uint32_t jb = pv_r32(KPV_PRN_BASE + 0x18);
        if (summary_out && summary_sz) {
            k68_snprintf(summary_out, summary_sz,
                         "GraphicDump: [PDF %s] %ux%u (%u B, %u pg) -> %s %s (kmod jobs=%u total=%u B)",
                         prn_pdf_color_label(res.is_mono, res.bpc), w, h, res.pdf_bytes,
                         (unsigned)res.pages, out_path, tinfo, jb, tb);
        }
        return trc;
    }

    if (prn_is_vendor_drv(pp.driver_mode)) {
        if (out_override && out_override[0]) {
            k68_strncpy(out_path, out_override, sizeof(out_path) - 1);
            out_path[sizeof(out_path) - 1] = '\0';
            prn_ensure_parent_dir(out_path);
        } else {
            prn_ensure_spool_dir(dir, sizeof(dir));
            k68_snprintf(out_path, sizeof(out_path), "%s/graphic_dump.%s",
                         dir, prn_vendor_driver_ext(pp.driver_mode));
        }
        prn_pdl_opts_t popts;
        prn_fill_pdl_opts(&pp, "Screen GraphicDump", &popts);
        uint8_t *enc = NULL;
        uint32_t enc_len = 0;
        prn_pdl_job_t job;
        if (prn_vendor_encode_image((const ULONG *)argb, w, h, &popts, &enc, &enc_len, &job) != 0 || !enc) {
            if (summary_out && summary_sz) k68_snprintf(summary_out, summary_sz, "GraphicDump: vendor encode failed");
            return -1;
        }
        (void)vfs_write_all(out_path, enc, enc_len);
        int trc = prn_dispatch_transport(&pp, "GraphicDump", enc, enc_len, tinfo, sizeof(tinfo));
        prn_record_last(NULL, out_path, &pp);
        k68_free(enc);
        if (out_path_used && out_path_sz) {
            k68_strncpy(out_path_used, out_path, out_path_sz - 1);
            out_path_used[out_path_sz - 1] = '\0';
        }
        uint32_t tb = pv_r32(KPV_PRN_BASE + 0x14);
        uint32_t jb = pv_r32(KPV_PRN_BASE + 0x18);
        if (summary_out && summary_sz) {
            k68_snprintf(summary_out, summary_sz,
                         "GraphicDump: [%s %s] %ux%u (%u B) -> %s %s (kmod jobs=%u total=%u B)",
                         prn_drv_name(pp.driver_mode), job.is_mono ? "Mono" : "Colour",
                         job.img_w, job.img_h, enc_len, out_path, tinfo, jb, tb);
        }
        return trc;
    }

    if (out_override && out_override[0]) {
        k68_strncpy(out_path, out_override, sizeof(out_path) - 1);
        out_path[sizeof(out_path) - 1] = '\0';
        prn_ensure_parent_dir(out_path);
    } else {
        prn_ensure_spool_dir(dir, sizeof(dir));
        k68_snprintf(out_path, sizeof(out_path), "%s/graphic_dump.ppm", dir);
    }

    char hdr[64];
    k68_snprintf(hdr, sizeof(hdr), "P6\n%u %u\n255\n", w, h);
    uint32_t hl = (uint32_t)k68_strlen(hdr);
    uint32_t row_bytes = w * 3U;
    uint32_t tot_bytes = hl + row_bytes * h;

    uint32_t wr = 0;
    if (vfs_write_at(out_path, 0, hdr, hl, &wr) != 0) {
        if (summary_out && summary_sz) k68_snprintf(summary_out, summary_sz, "GraphicDump: write failed (%s)", out_path);
        return -1;
    }
    uint8_t *row = (uint8_t *)k68_malloc(row_bytes);
    if (!row) return -1;
    uint64_t off = hl;
    for (uint32_t y = 0; y < h; y++) {
        const uint32_t *sp = argb + (size_t)y * w;
        uint8_t *dp = row;
        for (uint32_t x = 0; x < w; x++) {
            uint32_t px = sp[x];
            *dp++ = (uint8_t)((px >> 16) & 0xFFU);
            *dp++ = (uint8_t)((px >> 8) & 0xFFU);
            *dp++ = (uint8_t)(px & 0xFFU);
        }
        if (vfs_write_at(out_path, off, row, row_bytes, &wr) != 0 || wr != row_bytes) break;
        off += row_bytes;
    }
    k68_free(row);

    prn_send_buf((const uint8_t *)hdr, hl);
    if (!g_prn_redirect_file) pv_w32(KPV_PRN_BASE + 0x10, 3); /* FLUSH_JOB */
    if (out_path_used && out_path_sz) {
        k68_strncpy(out_path_used, out_path, out_path_sz - 1);
        out_path_used[out_path_sz - 1] = '\0';
    }
    uint32_t tb = pv_r32(KPV_PRN_BASE + 0x14);
    uint32_t jb = pv_r32(KPV_PRN_BASE + 0x18);
    if (summary_out && summary_sz) {
        k68_snprintf(summary_out, summary_sz,
                     "GraphicDump: %ux%u PPM (%u B) -> %s (kmod jobs=%u total=%u B)",
                     w, h, tot_bytes, out_path, jb, tb);
    }
    return 0;
}

int prn_graphic_dump(const uint32_t *argb, uint32_t w, uint32_t h,
                     char *summary_out, size_t summary_sz) {
    return prn_graphic_dump_ex(argb, w, h, NULL, NULL, NULL, 0, NULL, summary_out, summary_sz);
}

int prn_print_test_page(const char *out_override, const k68_prn_prefs_t *prefs_override,
                        char *out_path_used, size_t out_path_sz,
                        struct prn_pdf_result *res_out,
                        char *summary_out, size_t summary_sz) {
    k68_prn_prefs_t pp = prefs_override ? *prefs_override : g_prn_prefs;
    (void)prn_resolve_effective_target(&pp, NULL, 0);
    char tinfo[96] = "via=FILE";
    if (prn_is_vendor_drv(pp.driver_mode)) {
        char dir[48], out_path[160];
        if (out_override && out_override[0]) {
            k68_strncpy(out_path, out_override, sizeof(out_path) - 1);
            out_path[sizeof(out_path) - 1] = '\0';
            prn_ensure_parent_dir(out_path);
        } else {
            prn_ensure_spool_dir(dir, sizeof(dir));
            k68_snprintf(out_path, sizeof(out_path), "%s/testpage.%s",
                         dir, prn_vendor_driver_ext(pp.driver_mode));
        }
        ULONG *px = NULL;
        uint32_t pw = 0, ph = 0;
        if (prn_pdf_build_testpage_argb(&px, &pw, &ph) != 0 || !px) return -1;
        prn_pdl_opts_t popts;
        prn_fill_pdl_opts(&pp, "Printer Test Page", &popts);
        uint8_t *enc = NULL;
        uint32_t enc_len = 0;
        prn_pdl_job_t job;
        int rc = prn_vendor_encode_image(px, pw, ph, &popts, &enc, &enc_len, &job);
        k68_free(px);
        if (rc != 0 || !enc) return -1;
        (void)vfs_write_all(out_path, enc, enc_len);
        int trc = prn_dispatch_transport(&pp, "TestPage", enc, enc_len, tinfo, sizeof(tinfo));
        prn_record_last(NULL, out_path, &pp);
        k68_free(enc);
        if (out_path_used && out_path_sz) {
            k68_strncpy(out_path_used, out_path, out_path_sz - 1);
            out_path_used[out_path_sz - 1] = '\0';
        }
        if (summary_out && summary_sz) {
            k68_snprintf(summary_out, summary_sz,
                         "TestPage [%s %s] %u B -> %s %s",
                         prn_drv_name(pp.driver_mode), job.is_mono ? "Mono" : "Colour",
                         enc_len, out_path, tinfo);
        }
        return trc;
    }

    char out_path[160];
    if (out_override && out_override[0]) {
        k68_strncpy(out_path, out_override, sizeof(out_path) - 1);
        out_path[sizeof(out_path) - 1] = '\0';
    } else if (pp.output_path[0]) {
        k68_strncpy(out_path, pp.output_path, sizeof(out_path) - 1);
        out_path[sizeof(out_path) - 1] = '\0';
    } else {
        k68_strcpy(out_path, "/tmp/PrintSpool/testpage.pdf");
    }
    prn_ensure_parent_dir(out_path);
    prn_pdf_opts_t popts;
    prn_fill_pdf_opts(&pp, "Printer Test Page", &popts);
    prn_pdf_result_t res;
    k68_memset(&res, 0, sizeof(res));
    if (prn_pdf_print_testpage(out_path, &popts, &res) != 0) {
        if (summary_out && summary_sz) k68_snprintf(summary_out, summary_sz, "TestPage: failed writing %s", out_path);
        return -1;
    }
    int trc = prn_dispatch_file(&pp, "TestPage", out_path, tinfo, sizeof(tinfo));
    prn_record_last(NULL, out_path, &pp);
    g_prn_last_res = res;
    g_prn_has_last = true;
    if (out_path_used && out_path_sz) {
        k68_strncpy(out_path_used, out_path, out_path_sz - 1);
        out_path_used[out_path_sz - 1] = '\0';
    }
    if (res_out) *res_out = res;
    if (summary_out && summary_sz) {
        k68_snprintf(summary_out, summary_sz,
                     "TestPage [PDF %s] %u B (%ux%u pt, %u pg) -> %s %s",
                     prn_pdf_color_label(res.is_mono, res.bpc),
                     res.pdf_bytes, res.page_w_pt, res.page_h_pt, (unsigned)res.pages,
                     out_path, tinfo);
    }
    return trc;
}

static const char *prn_next_tok(const char **p, char *tok, size_t tok_sz) {
    const char *s = *p;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) { *p = s; tok[0] = '\0'; return NULL; }
    size_t i = 0;
    if (*s == '"') {
        s++;
        while (*s && *s != '"' && i + 1 < tok_sz) tok[i++] = *s++;
        if (*s == '"') s++;
    } else {
        while (*s && *s != ' ' && *s != '\t' && i + 1 < tok_sz) tok[i++] = *s++;
    }
    tok[i] = '\0';
    *p = s;
    return tok;
}

static void prn_apply_cli_tokens(const char *args, char *src_out, size_t src_sz,
                                 char *out_out, size_t out_sz, k68_prn_prefs_t *pp,
                                 bool *do_save, bool *do_reset, bool *do_testpage, bool *do_show,
                                 bool *do_drivers, bool *do_discover, bool *do_status,
                                 bool *do_request, char *disc_host, size_t disc_sz) {
    const char *p = args ? args : "";
    char tok[160], val[160];
    while (prn_next_tok(&p, tok, sizeof(tok))) {
        if ((k68_stricmp(tok, "TO") == 0 || k68_stricmp(tok, "OUT") == 0 || k68_stricmp(tok, "FILE") == 0) &&
            prn_next_tok(&p, val, sizeof(val))) {
            if (out_out && out_sz) { k68_strncpy(out_out, val, out_sz - 1); out_out[out_sz - 1] = '\0'; }
        } else if (k68_stricmp(tok, "DRIVER") == 0 && prn_next_tok(&p, val, sizeof(val))) {
            if (k68_stricmp(val, "PDF") == 0) pp->driver_mode = PRN_DRV_PDF;
            else if (k68_stricmp(val, "ESCP2") == 0 || k68_stricmp(val, "ESCP") == 0) pp->driver_mode = PRN_DRV_ESCP2;
            else if (k68_stricmp(val, "PS") == 0 || k68_stricmp(val, "POSTSCRIPT") == 0) pp->driver_mode = PRN_DRV_PS;
            else if (k68_stricmp(val, "RAW") == 0 || k68_stricmp(val, "TEXT") == 0) pp->driver_mode = PRN_DRV_RAW;
            else if (k68_stricmp(val, "EPSON_ESCP2") == 0 || k68_stricmp(val, "EPSON") == 0) pp->driver_mode = PRN_DRV_EPSON_ESCP2;
            else if (k68_stricmp(val, "EPSON_ESCPR") == 0 || k68_stricmp(val, "ESCPR") == 0) pp->driver_mode = PRN_DRV_EPSON_ESCPR;
            else if (k68_stricmp(val, "HP_PCL3") == 0 || k68_stricmp(val, "PCL3") == 0 || k68_stricmp(val, "DESKJET") == 0) pp->driver_mode = PRN_DRV_HP_PCL3;
            else if (k68_stricmp(val, "HP_PCL5") == 0 || k68_stricmp(val, "PCL5") == 0 || k68_stricmp(val, "LASERJET") == 0) pp->driver_mode = PRN_DRV_HP_PCL5;
            else if (k68_stricmp(val, "CANON_BJC") == 0 || k68_stricmp(val, "CANON") == 0 || k68_stricmp(val, "BJC") == 0 || k68_stricmp(val, "PIXMA") == 0) pp->driver_mode = PRN_DRV_CANON_BJC;
            else if (k68_stricmp(val, "CANON_PWG") == 0 || k68_stricmp(val, "PWG") == 0 || k68_stricmp(val, "AIRPRINT") == 0) pp->driver_mode = PRN_DRV_CANON_PWG;
        } else if ((k68_stricmp(tok, "TRANSPORT") == 0 || k68_stricmp(tok, "PORT") == 0) &&
                   prn_next_tok(&p, val, sizeof(val))) {
            if (k68_stricmp(val, "FILE") == 0 || k68_stricmp(val, "SPOOL") == 0) pp->transport = PRN_TRANS_FILE;
            else if (k68_stricmp(val, "USB") == 0) pp->transport = PRN_TRANS_USB;
            else if (k68_stricmp(val, "IPP") == 0 || k68_stricmp(val, "WIFI_IPP") == 0) {
                pp->transport = PRN_TRANS_WIFI_IPP;
                pp->net_port = PRN_PORT_IPP;
            } else if (k68_stricmp(val, "RAW9100") == 0 || k68_stricmp(val, "TCP9100") == 0 || k68_stricmp(val, "WIFI_RAW") == 0) {
                pp->transport = PRN_TRANS_WIFI_RAW9100;
                pp->net_port = PRN_PORT_RAW9100;
            } else if (k68_stricmp(val, "BJNP") == 0 || k68_stricmp(val, "WIFI_BJNP") == 0) {
                pp->transport = PRN_TRANS_WIFI_BJNP;
                pp->net_port = PRN_PORT_BJNP;
            }
        } else if ((k68_stricmp(tok, "HOST") == 0 || k68_stricmp(tok, "IP") == 0) &&
                   prn_next_tok(&p, val, sizeof(val))) {
            k68_strncpy(pp->net_host, val, sizeof(pp->net_host) - 1);
            pp->net_host[sizeof(pp->net_host) - 1] = '\0';
        } else if (k68_stricmp(tok, "NETPORT") == 0 && prn_next_tok(&p, val, sizeof(val))) {
            int np = k68_atoi(val);
            if (np > 0 && np < 65536) pp->net_port = (uint16_t)np;
        } else if ((k68_stricmp(tok, "URI") == 0 || k68_stricmp(tok, "IPPPPATH") == 0) &&
                   prn_next_tok(&p, val, sizeof(val))) {
            k68_strncpy(pp->ipp_path, val, sizeof(pp->ipp_path) - 1);
            pp->ipp_path[sizeof(pp->ipp_path) - 1] = '\0';
        } else if (k68_stricmp(tok, "COLOR") == 0 || k68_stricmp(tok, "COLOUR") == 0) {
            pp->color_mode = PRN_COLOR_AUTO_RGB;
        } else if (k68_stricmp(tok, "RGB") == 0) {
            pp->color_mode = PRN_COLOR_FORCE_RGB;
        } else if (k68_stricmp(tok, "MONO") == 0 || k68_stricmp(tok, "GRAY") == 0 || k68_stricmp(tok, "GREY") == 0) {
            pp->color_mode = PRN_COLOR_GRAY8;
        } else if (k68_stricmp(tok, "BW") == 0 || k68_stricmp(tok, "MONO1") == 0) {
            pp->color_mode = PRN_COLOR_MONO1;
        } else if (k68_stricmp(tok, "DITHER") == 0 && prn_next_tok(&p, val, sizeof(val))) {
            if (k68_stricmp(val, "THRESHOLD") == 0) pp->dither_mode = 1;
            else if (k68_stricmp(val, "HALFTONE") == 0) pp->dither_mode = 2;
            else pp->dither_mode = 0;
        } else if (k68_stricmp(tok, "PAPER") == 0 && prn_next_tok(&p, val, sizeof(val))) {
            if (k68_stricmp(val, "LETTER") == 0) pp->paper_size = 1;
            else if (k68_stricmp(val, "FANFOLD") == 0) pp->paper_size = 2;
            else pp->paper_size = 0;
        } else if (k68_stricmp(tok, "PORTRAIT") == 0) {
            pp->orientation = 0;
        } else if (k68_stricmp(tok, "LANDSCAPE") == 0) {
            pp->orientation = 1;
        } else if (k68_stricmp(tok, "DRAFT") == 0) {
            pp->quality = 0;
        } else if (k68_stricmp(tok, "HIGH") == 0 || k68_stricmp(tok, "LETTERQ") == 0) {
            pp->quality = 1;
        } else if (k68_stricmp(tok, "MARGIN") == 0 && prn_next_tok(&p, val, sizeof(val))) {
            int m = k68_atoi(val);
            if (m >= 12 && m <= 90) pp->margin_pt = (uint8_t)m;
        } else if (k68_stricmp(tok, "COPIES") == 0 && prn_next_tok(&p, val, sizeof(val))) {
            int c = k68_atoi(val);
            if (c >= 1 && c <= 5) pp->copies = (uint8_t)c;
        } else if (k68_stricmp(tok, "PREVIEW") == 0) {
            const char *save = p;
            if (prn_next_tok(&p, val, sizeof(val))) {
                if (k68_stricmp(val, "OFF") == 0 || k68_stricmp(val, "0") == 0) pp->preview = 0;
                else if (k68_stricmp(val, "ON") == 0 || k68_stricmp(val, "1") == 0) pp->preview = 1;
                else { pp->preview = 1; p = save; }
            } else pp->preview = 1;
        } else if (k68_stricmp(tok, "NOPREVIEW") == 0) {
            pp->preview = 0;
        } else if (k68_stricmp(tok, "SAVE") == 0 && do_save) {
            *do_save = true;
        } else if (k68_stricmp(tok, "RESET") == 0 && do_reset) {
            *do_reset = true;
        } else if (k68_stricmp(tok, "TESTPAGE") == 0 && do_testpage) {
            *do_testpage = true;
        } else if (k68_stricmp(tok, "SHOW") == 0 && do_show) {
            *do_show = true;
        } else if (k68_stricmp(tok, "DRIVERS") == 0 && do_drivers) {
            *do_drivers = true;
        } else if (k68_stricmp(tok, "STATUS") == 0 && do_status) {
            *do_status = true;
        } else if ((k68_stricmp(tok, "REQUEST") == 0 || k68_stricmp(tok, "DIALOG") == 0 ||
                    k68_stricmp(tok, "PROMPT") == 0) && do_request) {
            *do_request = true;
        } else if (k68_stricmp(tok, "DISCOVER") == 0 && do_discover) {
            *do_discover = true;
            const char *save = p;
            if (prn_next_tok(&p, val, sizeof(val)) && disc_host && disc_sz) {
                if (k68_stricmp(val, "SAVE") == 0 || k68_stricmp(val, "SHOW") == 0 ||
                    k68_stricmp(val, "TESTPAGE") == 0) {
                    p = save;
                } else {
                    k68_strncpy(disc_host, val, disc_sz - 1);
                    disc_host[disc_sz - 1] = '\0';
                }
            }
        } else if (src_out && src_sz && !src_out[0]) {
            k68_strncpy(src_out, tok, src_sz - 1);
            src_out[src_sz - 1] = '\0';
        }
    }
}

int cmd_initprinter(const char *args) {
    (void)args;
    char msg[192];
    int rc = prn_reset(msg, sizeof(msg));
    kcon_printf("%s\n", msg);
    return rc == 0 ? 0 : 10;
}

int cmd_printfiles(const char *args) {
    k68_prn_prefs_t pp;
    prn_get_prefs(&pp);
    char src[160] = "", out[160] = "";
    bool do_request = false;
    const char *a = args ? args : "";
    while (*a == ' ' || *a == '\t') a++;
    prn_apply_cli_tokens(a, src, sizeof(src), out, sizeof(out), &pp,
                         NULL, NULL, NULL, NULL, NULL, NULL, NULL, &do_request, NULL, 0);
    if (!src[0]) k68_strcpy(src, "SYS:Samples/readme.txt");
    if (out[0]) {
        k68_strncpy(pp.output_path, out, sizeof(pp.output_path) - 1);
        pp.output_path[sizeof(pp.output_path) - 1] = '\0';
    }
    if (wb_desktop_is_running() && (do_request || !*a)) {
        wb_app_print_requester(src, NULL, 0, 0, src, &pp, FALSE, FALSE);
        kcon_printf("PrintRequester: opened preview & output settings for %s [%s via %s] (click Print to send)\n",
                    src, prn_drv_name(pp.driver_mode), prn_vendor_transport_name(pp.transport));
        return 0;
    }
    char used[160] = "", msg[320];
    prn_pdf_result_t res;
    int rc = prn_write_job_ex(src, NULL, 0, out[0] ? out : NULL, &pp, used, sizeof(used), &res, msg, sizeof(msg));
    kcon_printf("%s\n", msg);
    if (rc == 0 && pp.preview && wb_desktop_is_running()) {
        wb_app_print_requester(src, NULL, 0, 0, src, &pp, FALSE, TRUE);
    }
    return rc == 0 ? 0 : 10;
}

int cmd_graphicdump(const char *args) {
    extern const unsigned long *gfx_get_screen_pixels(unsigned long *out_w, unsigned long *out_h);
    k68_prn_prefs_t pp;
    prn_get_prefs(&pp);
    char out[160] = "";
    bool do_request = false;
    prn_apply_cli_tokens(args, NULL, 0, out, sizeof(out), &pp,
                         NULL, NULL, NULL, NULL, NULL, NULL, NULL, &do_request, NULL, 0);
    if (out[0]) {
        k68_strncpy(pp.output_path, out, sizeof(pp.output_path) - 1);
        pp.output_path[sizeof(pp.output_path) - 1] = '\0';
    }
    unsigned long w = 0, h = 0;
    const unsigned long *px = gfx_get_screen_pixels(&w, &h);
    if (wb_desktop_is_running() && do_request) {
        wb_app_print_requester(NULL, (const ULONG *)px, (ULONG)w, (ULONG)h, "Screen GraphicDump", &pp, FALSE, FALSE);
        kcon_printf("PrintRequester: opened preview & output settings for GraphicDump [%s via %s] (click Print to send)\n",
                    prn_drv_name(pp.driver_mode), prn_vendor_transport_name(pp.transport));
        return 0;
    }
    char used[160] = "", msg[320];
    prn_pdf_result_t res;
    int rc = prn_graphic_dump_ex((const uint32_t *)px, (uint32_t)w, (uint32_t)h,
                                 out[0] ? out : NULL, &pp, used, sizeof(used), &res, msg, sizeof(msg));
    kcon_printf("%s\n", msg);
    if (rc == 0 && pp.preview && wb_desktop_is_running()) {
        wb_app_print_requester(NULL, (const ULONG *)px, (ULONG)w, (ULONG)h, "Screen GraphicDump", &pp, FALSE, TRUE);
    }
    return rc == 0 ? 0 : 10;
}

int cmd_printpreview(const char *args) {
    const char *p = args ? args : "";
    while (*p == ' ' || *p == '\t') p++;
    char path[160] = "";
    k68_prn_prefs_t pp;
    prn_get_last_source(path, sizeof(path), &pp);
    if (*p) {
        k68_strncpy(path, p, sizeof(path) - 1);
        path[sizeof(path) - 1] = '\0';
        prn_get_prefs(&pp);
    }
    if (wb_desktop_is_running()) {
        wb_app_print_requester(path, NULL, 0, 0, path, &pp, FALSE, TRUE);
        kcon_printf("PrintPreview: opened %s [%s]\n", path, prn_drv_name(pp.driver_mode));
    } else {
        kcon_printf("PrintPreview: %s (start Workbench to view GUI preview)\n", path);
    }
    return 0;
}

int cmd_printdialog(const char *args) {
    k68_prn_prefs_t pp;
    prn_get_prefs(&pp);
    char src[160] = "", out[160] = "";
    bool do_request = false;
    prn_apply_cli_tokens(args, src, sizeof(src), out, sizeof(out), &pp,
                         NULL, NULL, NULL, NULL, NULL, NULL, NULL, &do_request, NULL, 0);
    if (!src[0]) k68_strcpy(src, "SYS:Samples/boing.ilbm");
    if (out[0]) {
        k68_strncpy(pp.output_path, out, sizeof(pp.output_path) - 1);
        pp.output_path[sizeof(pp.output_path) - 1] = '\0';
    }
    if (wb_desktop_is_running()) {
        wb_app_print_requester(src, NULL, 0, 0, src, &pp, FALSE, FALSE);
        kcon_printf("PrintRequester: opened preview & output settings for %s [%s via %s] (click Print to send)\n",
                    src, prn_drv_name(pp.driver_mode), prn_vendor_transport_name(pp.transport));
    } else {
        kcon_printf("PrintDialog: start Workbench to view preview & output settings requester\n");
    }
    return 0;
}

static void prn_print_settings(const k68_prn_prefs_t *pp) {
    static const char *const cn[4] = { "Colour (Auto RGB/Mono)", "Mono (8-bit Gray)", "Mono (1-bit B&W)", "Force RGB24" };
    static const char *const dn[3] = { "Ordered (Bayer 4x4)", "Threshold (50%)", "Halftone (Cluster)" };
    static const char *const pn[3] = { "A4 (595x842 pt)", "US Letter (612x792 pt)", "Fanfold (612x792 pt)" };
    uint32_t tb = 0, jb = 0; bool redir = false;
    prn_get_stats(&tb, &jb, &redir);
    kcon_printf("=== Printer Preferences (printer.device v40.2) ===\n");
    kcon_printf("  Driver:    %s\n", prn_drv_name(pp->driver_mode));
    kcon_printf("  Transport: %s\n", prn_vendor_transport_name(pp->transport));
    kcon_printf("  Host/Port: %s:%u%s\n", pp->net_host[0] ? pp->net_host : "(none)",
                (unsigned)(pp->net_port ? pp->net_port : PRN_PORT_IPP),
                (pp->transport == PRN_TRANS_WIFI_IPP && pp->ipp_path[0]) ? pp->ipp_path : "");
    kcon_printf("  Color:     %s\n", cn[pp->color_mode & 3U]);
    kcon_printf("  Dither:    %s\n", dn[pp->dither_mode <= 2 ? pp->dither_mode : 0]);
    kcon_printf("  Paper:     %s\n", pn[pp->paper_size <= 2 ? pp->paper_size : 0]);
    kcon_printf("  Orient:    %s\n", pp->orientation ? "Landscape" : "Portrait");
    kcon_printf("  Quality:   %s\n", pp->quality ? "Letter / High (300 DPI)" : "Draft (150 DPI)");
    kcon_printf("  Margin:    %u pt\n", (unsigned)(pp->margin_pt ? pp->margin_pt : 36));
    kcon_printf("  Copies:    %u\n", (unsigned)(pp->copies ? pp->copies : 1));
    kcon_printf("  Preview:   %s\n", pp->preview ? "ON" : "OFF");
    kcon_printf("  PDF File:  %s\n", pp->output_path[0] ? pp->output_path : "/tmp/PrintSpool/output.pdf");
    kcon_printf("  Status:    ONLINE (jobs=%u total=%u B redirect=%s)\n", jb, tb, redir ? "FILE" : "KMOD");
}

int cmd_printerprefs(const char *args) {
    const char *p = args ? args : "";
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) {
        if (wb_desktop_is_running()) wb_app_prefs_printer();
        prn_print_settings(&g_prn_prefs);
        return 0;
    }
    k68_prn_prefs_t pp = g_prn_prefs;
    char out[160] = "", disc_host[64] = "";
    bool do_save = false, do_reset = false, do_testpage = false, do_show = false;
    bool do_drivers = false, do_discover = false, do_status = false, do_request = false;
    prn_apply_cli_tokens(p, NULL, 0, out, sizeof(out), &pp,
                         &do_save, &do_reset, &do_testpage, &do_show,
                         &do_drivers, &do_discover, &do_status, &do_request,
                         disc_host, sizeof(disc_host));
    if (do_drivers) {
        kcon_printf("Available Printer Drivers (printer.device v40.2):\n");
        for (uint8_t i = 0; i <= PRN_DRV_MAX; i++) {
            kcon_printf("  [%u] %-20s ext=.%-5s mime=%s\n",
                        (unsigned)i, prn_vendor_driver_name(i),
                        prn_vendor_driver_ext(i), prn_vendor_mime_type(i));
        }
        return 0;
    }
    if (do_discover) {
        prn_discovered_t devs[8];
        int n = prn_discover_all(disc_host[0] ? disc_host : pp.net_host, devs, 8);
        kcon_printf("Discovered Printers (%d):\n", n);
        for (int i = 0; i < n; i++) {
            kcon_printf("  [%d] %s | %s | %s:%u%s | vid=%04X pid=%04X | rec=%s | %s\n",
                        i, prn_vendor_transport_name(devs[i].transport),
                        prn_vendor_name(devs[i].vendor),
                        devs[i].host[0] ? devs[i].host : "local",
                        (unsigned)devs[i].port,
                        devs[i].uri_path[0] ? devs[i].uri_path : "",
                        (unsigned)devs[i].usb_vid, (unsigned)devs[i].usb_pid,
                        prn_vendor_driver_name(devs[i].rec_driver),
                        devs[i].model[0] ? devs[i].model : devs[i].raw_id);
        }
        return 0;
    }
    if (do_status) {
        prn_discovered_t udev;
        if (prn_usb_query_device(&udev) == 0) {
            kcon_printf("Local/USB: %s vid=%04X pid=%04X vendor=%s status=0x%02X online=%u id=%s\n",
                        prn_vendor_transport_name(udev.transport),
                        (unsigned)udev.usb_vid, (unsigned)udev.usb_pid,
                        prn_vendor_name(udev.vendor), (unsigned)udev.status_byte,
                        (unsigned)udev.online, udev.raw_id);
        }
        if (pp.transport == PRN_TRANS_WIFI_IPP && pp.net_host[0]) {
            prn_ipp_status_t ist;
            if (prn_wifi_ipp_query(pp.net_host, pp.net_port, pp.ipp_path, &ist) == 0) {
                kcon_printf("WiFi IPP:  %s:%u%s state=%u name=%s model=%s fmts=%s\n",
                            pp.net_host, (unsigned)pp.net_port, pp.ipp_path,
                            (unsigned)ist.printer_state, ist.printer_name,
                            ist.make_model, ist.doc_formats);
            } else {
                kcon_printf("WiFi IPP:  %s:%u%s UNREACHABLE\n", pp.net_host, (unsigned)pp.net_port, pp.ipp_path);
            }
        }
        prn_print_settings(&g_prn_prefs);
        return 0;
    }
    if (do_reset) prn_reset_default_prefs(&pp);
    if (out[0]) {
        k68_strncpy(pp.output_path, out, sizeof(pp.output_path) - 1);
        pp.output_path[sizeof(pp.output_path) - 1] = '\0';
    }
    prn_set_prefs(&pp);
    if (do_save) {
        int sr = prn_save_prefs_iff(&pp);
        kcon_printf("PrinterPrefs: %s ENVARC:Sys/printer.prefs\n", sr == 0 ? "saved" : "failed to save");
    }
    if (do_testpage) {
        if (do_request && wb_desktop_is_running()) {
            wb_app_print_requester(NULL, NULL, 0, 0, "Printer Test Page", &pp, TRUE, FALSE);
            kcon_printf("PrintRequester: opened preview & output settings for TestPage [%s via %s] (click Print to send)\n",
                        prn_drv_name(pp.driver_mode), prn_vendor_transport_name(pp.transport));
            return 0;
        }
        char used[160] = "", msg[320];
        prn_pdf_result_t res;
        int tr = prn_print_test_page(out[0] ? out : NULL, &pp, used, sizeof(used), &res, msg, sizeof(msg));
        kcon_printf("%s\n", msg);
        if (tr == 0 && pp.preview && wb_desktop_is_running()) {
            wb_app_print_requester(NULL, NULL, 0, 0, "Printer Test Page", &pp, TRUE, TRUE);
        }
        return tr == 0 ? 0 : 10;
    }
    if (do_show || !do_testpage) prn_print_settings(&g_prn_prefs);
    return 0;
}
