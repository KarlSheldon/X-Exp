/* Clean-room POSIX <-> AmigaOS68k hybrid bridge library (libamiga_elf.a).
 * Routes __amiga_lvo_call(), library open/close, container mount/unmount, and
 * DataType probing through Linux/m68k syscall #499 (SYS_AMIGA_LVO). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "amigaos68k/amiga_lvo.h"

#define SYS_AMIGA_LVO 499L

void *SysBase = 0;
void *DOSBase = 0;

static long amiga_sys5(long op, long a1, long a2, long a3, long a4) {
    register long d0 __asm__("d0") = SYS_AMIGA_LVO;
    register long d1 __asm__("d1") = op;
    register long d2 __asm__("d2") = a1;
    register long d3 __asm__("d3") = a2;
    register long d4 __asm__("d4") = a3;
    register long d5 __asm__("d5") = a4;
    __asm__ volatile(
        "trap #0"
        : "+d"(d0)
        : "d"(d1), "d"(d2), "d"(d3), "d"(d4), "d"(d5)
        : "memory"
    );
    return d0;
}

void *amiga_sysbase(void) {
    void *b = (void *)(uintptr_t)amiga_sys5(6, 0, 0, 0, 0);
    if (b) SysBase = b;
    return b;
}

void *amiga_open_library(const char *name, unsigned long version) {
    if (!SysBase) (void)amiga_sysbase();
    return (void *)(uintptr_t)amiga_sys5(0, (long)(uintptr_t)name, (long)version, 0, 0);
}

void amiga_close_library(void *lib_base) {
    if (lib_base) (void)amiga_sys5(1, (long)(uintptr_t)lib_base, 0, 0, 0);
}

unsigned long __amiga_lvo_call(void *base, long neg_lvo, const unsigned long *regs14) {
    unsigned long tmp[14];
    for (int i = 0; i < 14; i++) tmp[i] = regs14[i];
    return (unsigned long)amiga_sys5(2, (long)(uintptr_t)base, neg_lvo,
                                     (long)(uintptr_t)tmp, (long)0xFFFFFFFFUL);
}

int amiga_mount_container(const char *image_path, const char *dev_hint, char out_dev[32]) {
    return (int)amiga_sys5(3, (long)(uintptr_t)image_path,
                           (long)(uintptr_t)dev_hint,
                           (long)(uintptr_t)out_dev, 0);
}

int amiga_unmount_container(const char *dev_or_path) {
    return (int)amiga_sys5(4, (long)(uintptr_t)dev_or_path, 0, 0, 0);
}

int amiga_dt_probe(const char *path, amiga_dt_info_t *out_info) {
    return (int)amiga_sys5(5, (long)(uintptr_t)path,
                           (long)(uintptr_t)out_info, 0, 0);
}

int amiga_wb_win_open(const char *title, unsigned long w, unsigned long h, unsigned long flags) {
    unsigned long wh = ((w & 0xFFFFUL) << 16) | (h & 0xFFFFUL);
    return (int)amiga_sys5(7, (long)(uintptr_t)title, (long)wh, (long)flags, 0);
}

int amiga_wb_win_open_at(const char *title, long x, long y, unsigned long w, unsigned long h, unsigned long flags) {
    unsigned long wh = ((w & 0xFFFFUL) << 16) | (h & 0xFFFFUL);
    unsigned long xy = (((unsigned long)x & 0xFFFFUL) << 16) | ((unsigned long)y & 0xFFFFUL);
    return (int)amiga_sys5(7, (long)(uintptr_t)title, (long)wh, (long)(flags | AMIGA_WB_WIN_POS), (long)xy);
}

int amiga_wb_win_blit(int handle, const uint32_t *argb, unsigned long w, unsigned long h) {
    return (int)amiga_sys5(8, (long)handle, (long)(uintptr_t)argb, (long)w, (long)h);
}

int amiga_wb_win_poll_event(int handle, amiga_wb_event_t *out_ev, unsigned long wait_ms) {
    return (int)amiga_sys5(9, (long)handle, (long)(uintptr_t)out_ev, (long)wait_ms, 0);
}

int amiga_wb_win_set_title(int handle, const char *title) {
    return (int)amiga_sys5(10, (long)handle, (long)(uintptr_t)title, 0, 0);
}

int amiga_wb_win_set_size(int handle, unsigned long w, unsigned long h) {
    return (int)amiga_sys5(AMIGA_LVO_WB_WIN_RESIZE, (long)handle, (long)w, (long)h, 0);
}

int amiga_wb_win_close(int handle) {
    return (int)amiga_sys5(11, (long)handle, 0, 0, 0);
}

int amiga_wb_open_file(const char *path) {
    return (int)amiga_sys5(12, (long)(uintptr_t)path, 0, 0, 0);
}

int amiga_wb_open_drawer(const char *path) {
    return (int)amiga_sys5(12, (long)(uintptr_t)path, 1, 0, 0);
}

int amiga_downloads_get_dir(char *out_buf, unsigned long cap, int posix_mode) {
    return (int)amiga_sys5(13, (long)(uintptr_t)out_buf, (long)cap, (long)posix_mode, 0);
}

int amiga_downloads_set_dir(const char *new_path, int move_existing) {
    return (int)amiga_sys5(14, (long)(uintptr_t)new_path, (long)move_existing, 0, 0);
}

int amiga_dt_decode_argb(const char *path, amiga_dt_info_t *out_info, uint32_t *out_argb, unsigned long max_bytes) {
    return (int)amiga_sys5(15, (long)(uintptr_t)path, (long)(uintptr_t)out_info,
                           (long)(uintptr_t)out_argb, (long)max_bytes);
}

int amiga_mem_query(amiga_mem_info_t *out) {
    return (int)amiga_sys5(24, (long)(uintptr_t)out, 0, 0, 0);
}

int amiga_cpu_query(amiga_cpu_info_t *out) {
    return (int)amiga_sys5(31, (long)(uintptr_t)out, 0, 0, 0);
}

int amiga_audio_ctl(int subop, void *buf, unsigned long len, unsigned long rate) {
    return (int)amiga_sys5(32, (long)subop, (long)(uintptr_t)buf, (long)len, (long)rate);
}

int amiga_net_ctl(int subop, void *arg1, void *arg2) {
    return (int)amiga_sys5(33, (long)subop, (long)(uintptr_t)arg1, (long)(uintptr_t)arg2, 0);
}

int amiga_printer_ctl(int subop, void *out_buf) {
    return (int)amiga_sys5(34, (long)subop, (long)(uintptr_t)out_buf, 0, 0);
}

int amiga_scanner_ctl(int subop, void *out_buf) {
    return (int)amiga_sys5(35, (long)subop, (long)(uintptr_t)out_buf, 0, 0);
}

int amiga_usb_enum(void *out_buf, unsigned long max_devs) {
    return (int)amiga_sys5(36, (long)(uintptr_t)out_buf, (long)max_devs, 0, 0);
}

int amiga_dt_decode_text(const char *path, amiga_dt_info_t *out_info, char *out_text, unsigned long max_bytes) {
    return (int)amiga_sys5(25, (long)(uintptr_t)path, (long)(uintptr_t)out_info,
                           (long)(uintptr_t)out_text, (long)max_bytes);
}

int amiga_wb_print_window(int handle, const char *job_title, unsigned long y_off, unsigned long crop_h) {
    return (int)amiga_sys5(26, (long)handle, (long)(uintptr_t)job_title, (long)y_off, (long)crop_h);
}

int amiga_wb_print_file(const char *path) {
    return (int)amiga_sys5(26, -1L, (long)(uintptr_t)path, 0, 0);
}

int amiga_rexx_send(const char *port_name, const char *cmd, char *res_out, unsigned long res_cap) {
    return (int)amiga_sys5(27, (long)(uintptr_t)port_name, (long)(uintptr_t)cmd,
                           (long)(uintptr_t)res_out, (long)res_cap);
}

int amiga_rexx_exec(const char *script_or_path, int is_file, const char *argstr, char *res_out, unsigned long res_cap) {
    unsigned long flags = (is_file ? 0x80000000UL : 0UL) | (res_cap & 0xFFFFUL);
    return (int)amiga_sys5(28, (long)(uintptr_t)script_or_path, (long)(uintptr_t)argstr,
                           (long)(uintptr_t)res_out, (long)flags);
}

int amiga_rexx_port_open(const char *base_name, char *out_port_name, unsigned long cap) {
    return (int)amiga_sys5(29, (long)(uintptr_t)base_name, (long)(uintptr_t)out_port_name,
                           (long)cap, 0);
}

int amiga_rexx_port_close(int handle) {
    return (int)amiga_sys5(29, 0, (long)handle, 0, 0);
}

int amiga_rexx_port_poll(int handle, char *cmd_out, unsigned long cmd_cap) {
    return (int)amiga_sys5(30, (long)handle, (long)(uintptr_t)cmd_out, (long)cmd_cap, 0);
}

int amiga_rexx_port_reply(int handle, int msg_id, int rc, const char *result_str) {
    unsigned long tag = (((unsigned long)(msg_id & 0xFFFF)) << 16) | ((unsigned long)(rc & 0xFFFF));
    if (tag == 0) return -1;
    return (int)amiga_sys5(30, (long)handle, (long)(uintptr_t)result_str, 0, (long)tag);
}

int amiga_wb_win_chrome(int handle, int subop, void *arg1, unsigned long arg2) {
    return (int)amiga_sys5(37, (long)handle, (long)subop, (long)(uintptr_t)arg1, (long)arg2);
}

int amiga_gpu_ctl(int subop, void *arg1, unsigned long arg2) {
    return (int)amiga_sys5(38, (long)subop, (long)(uintptr_t)arg1, (long)arg2, 0);
}

int amiga_mem_list_tasks(amiga_task_mem_info_t *out, unsigned long max_tasks) {
    return (int)amiga_sys5(39, 0, (long)(uintptr_t)out, (long)max_tasks, 0);
}

int amiga_mem_read(long pid, unsigned long addr, void *dst, unsigned long len) {
    amiga_mem_rw_req_t req;
    req.pid  = (int32_t)pid;
    req.addr = (uint32_t)addr;
    req.buf  = (uint32_t)(uintptr_t)dst;
    req.len  = (uint32_t)len;
    return (int)amiga_sys5(39, 1, (long)(uintptr_t)&req, 0, 0);
}

int amiga_mem_write(long pid, unsigned long addr, const void *src, unsigned long len) {
    amiga_mem_rw_req_t req;
    req.pid  = (int32_t)pid;
    req.addr = (uint32_t)addr;
    req.buf  = (uint32_t)(uintptr_t)src;
    req.len  = (uint32_t)len;
    return (int)amiga_sys5(39, 2, (long)(uintptr_t)&req, 0, 0);
}

int amiga_gfx_scene_ctl(int subop, unsigned long a1, unsigned long a2, unsigned long a3) {
    return (int)amiga_sys5(40, (long)subop, (long)a1, (long)a2, (long)a3);
}

int amiga_gfx_scr_open(const amiga_gfx_scr_open_t *req) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_SCR_OPEN, (unsigned long)(uintptr_t)req, 0, 0);
}

int amiga_gfx_scr_close(int handle) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_SCR_CLOSE, (unsigned long)handle, 0, 0);
}

int amiga_gfx_scr_depth(int handle, unsigned long flags) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_SCR_DEPTH, (unsigned long)handle, flags, 0);
}

int amiga_gfx_scr_move(int handle, int x, int y, unsigned long spos_flags) {
    unsigned long xy = (((unsigned long)x & 0xFFFFUL) << 16) | ((unsigned long)y & 0xFFFFUL);
    return amiga_gfx_scene_ctl(AMIGA_GFX_SCR_MOVE, (unsigned long)handle, xy, spos_flags);
}

int amiga_gfx_scr_set_palette(int handle, unsigned long start_pen, unsigned long count, const uint32_t *argb) {
    amiga_gfx_scr_pal_t rq;
    rq.handle = handle;
    rq.start_pen = (uint16_t)start_pen;
    rq.count = (uint16_t)count;
    rq.argb_ptr = (uint32_t)(uintptr_t)argb;
    return amiga_gfx_scene_ctl(AMIGA_GFX_SCR_SET_PALETTE, (unsigned long)(uintptr_t)&rq, 0, 0);
}

int amiga_gfx_scr_blit(int handle, int x, int y, unsigned long w, unsigned long h, int fmt, const void *src) {
    amiga_gfx_scr_blit_t rq;
    rq.handle = handle;
    rq.x = (int16_t)x; rq.y = (int16_t)y;
    rq.w = (uint16_t)w; rq.h = (uint16_t)h;
    rq.fmt = (uint16_t)fmt; rq.pad = 0;
    rq.src_ptr = (uint32_t)(uintptr_t)src;
    return amiga_gfx_scene_ctl(AMIGA_GFX_SCR_BLIT_RECT, (unsigned long)(uintptr_t)&rq, 0, 0);
}

int amiga_gfx_scr_query_stack(amiga_gfx_scr_info_t *out, unsigned long max_screens) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_SCR_QUERY_STACK, (unsigned long)(uintptr_t)out, max_screens, 0);
}

int amiga_gfx_scr_poll_event(int handle, amiga_wb_event_t *out_ev, unsigned long wait_ms) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_SCR_POLL_EVENT, (unsigned long)(uintptr_t)out_ev, (unsigned long)handle, wait_ms);
}

int amiga_gfx_scr_is_front(int handle) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_SCR_IS_FRONT, (unsigned long)handle, 0, 0);
}

int amiga_gfx_spr_alloc(const amiga_gfx_spr_alloc_t *req) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_SPR_ALLOC, (unsigned long)(uintptr_t)req, 0, 0);
}

int amiga_gfx_spr_free(int slot) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_SPR_FREE, (unsigned long)slot, 0, 0);
}

int amiga_gfx_spr_set_pixels(int slot, int fmt, const void *src, const uint32_t *pal16) {
    amiga_gfx_spr_pixels_t rq;
    rq.slot = slot;
    rq.fmt = (uint16_t)fmt;
    rq.has_pal = pal16 ? 1U : 0U;
    rq.src_ptr = (uint32_t)(uintptr_t)src;
    rq.pal16_ptr = (uint32_t)(uintptr_t)pal16;
    return amiga_gfx_scene_ctl(AMIGA_GFX_SPR_SET_PIXELS, (unsigned long)(uintptr_t)&rq, 0, 0);
}

int amiga_gfx_spr_move(const amiga_gfx_spr_move_t *req) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_SPR_MOVE, (unsigned long)(uintptr_t)req, 0, 0);
}

int amiga_gfx_spr_show(int slot, int visible) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_SPR_SHOW, (unsigned long)slot, (unsigned long)visible, 0);
}

unsigned long amiga_gfx_spr_collisions(int clear) {
    return (unsigned long)amiga_gfx_scene_ctl(AMIGA_GFX_SPR_COLLISIONS, (unsigned long)clear, 0, 0);
}

int amiga_gfx_bob_create(const amiga_gfx_bob_create_t *req) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_BOB_CREATE, (unsigned long)(uintptr_t)req, 0, 0);
}

int amiga_gfx_bob_destroy(int handle) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_BOB_DESTROY, (unsigned long)handle, 0, 0);
}

int amiga_gfx_bob_set_pixels(int handle, const void *src) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_BOB_SET_PIXELS, (unsigned long)handle, (unsigned long)(uintptr_t)src, 0UL);
}

int amiga_gfx_bob_update(const amiga_gfx_bob_update_t *req) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_BOB_UPDATE, (unsigned long)(uintptr_t)req, 0, 0);
}

int amiga_gfx_bob_draw_all(int screen_handle) {
    return amiga_gfx_scene_ctl(AMIGA_GFX_BOB_DRAW_ALL, (unsigned long)screen_handle, 0, 0);
}

unsigned long amiga_gfx_bob_collisions(void) {
    return (unsigned long)amiga_gfx_scene_ctl(AMIGA_GFX_BOB_COLLISIONS, 0, 0, 0);
}

int amiga_wb_menu_ctl(int subop, int a, int b, int c) {
    return (int)amiga_sys5(AMIGA_LVO_WB_MENU_CTL, (long)subop, (long)a, (long)b, (long)c);
}

int amiga_clip_write_ex(int unit, const void *data, unsigned long len, unsigned long flags, const char *source_app) {
    amiga_clip_rw_t rw;
    rw.unit = unit;
    rw.offset = 0;
    rw.len = (uint32_t)len;
    rw.flags = (uint32_t)flags;
    rw.buf_va = (uint32_t)(uintptr_t)data;
    rw.info_va = 0;
    int i = 0;
    if (source_app) {
        while (i < 31 && source_app[i]) { rw.source_app[i] = source_app[i]; i++; }
    }
    rw.source_app[i] = '\0';
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_WRITE, (long)(uintptr_t)&rw, 0, 0);
}

int amiga_clip_write(int unit, const void *data, unsigned long len) {
    return amiga_clip_write_ex(unit, data, len, 0UL, "ELF App");
}

int amiga_clip_read_ex(int unit, unsigned long offset, void *data, unsigned long len, unsigned long flags, amiga_clip_info_t *out_info) {
    amiga_clip_rw_t rw;
    rw.unit = unit;
    rw.offset = (uint32_t)offset;
    rw.len = (uint32_t)len;
    rw.flags = (uint32_t)flags;
    rw.buf_va = (uint32_t)(uintptr_t)data;
    rw.info_va = (uint32_t)(uintptr_t)out_info;
    rw.source_app[0] = '\0';
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_READ, (long)(uintptr_t)&rw, 0, 0);
}

int amiga_clip_read(int unit, void *data, unsigned long len) {
    return amiga_clip_read_ex(unit, 0UL, data, len, 0UL, 0);
}

int amiga_clip_clear(int unit) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_CLEAR, (long)unit, 0, 0);
}

int amiga_clip_get_info(int unit, amiga_clip_info_t *out) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_GET_INFO, (long)unit, (long)(uintptr_t)out, 0);
}

int amiga_clip_hist_count(void) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_HIST_COUNT, 0, 0, 0);
}

int amiga_clip_hist_get_meta(int idx, amiga_clip_hist_entry_t *out) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_HIST_META, (long)idx, (long)(uintptr_t)out, 0);
}

int amiga_clip_hist_read_data(uint32_t entry_id, void *dst, unsigned long cap) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_HIST_READ, (long)entry_id, (long)(uintptr_t)dst, (long)cap);
}

int amiga_clip_hist_activate(uint32_t entry_id, int target_unit) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_HIST_ACTIVATE, (long)entry_id, (long)target_unit, 0);
}

int amiga_clip_hist_set_pin(uint32_t entry_id, int pinned) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_HIST_PIN, (long)entry_id, (long)(pinned ? 1 : 0), 0);
}

int amiga_clip_hist_delete(int32_t entry_id) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_HIST_DELETE, (long)entry_id, 0, 0);
}

int amiga_clip_get_prefs(amiga_clip_prefs_t *out) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_GET_PREFS, (long)(uintptr_t)out, 0, 0);
}

int amiga_clip_set_prefs(const amiga_clip_prefs_t *in, int save_envarc) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_SET_PREFS, (long)(uintptr_t)in, (long)(save_envarc ? 1 : 0), 0);
}

int amiga_clip_inject_text(const char *txt, unsigned long len) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_INJECT_TEXT, (long)(uintptr_t)txt, (long)len, 0);
}

int amiga_clip_sync_disk(int save) {
    return (int)amiga_sys5(AMIGA_LVO_CLIP_CTL, AMIGA_CLIP_OP_SYNC_DISK, (long)(save ? 1 : 0), 0, 0);
}

int amiga_wb_file_req_ex(int mode, unsigned long flags, const char *title,
                         const char *init_dir, const char *init_file,
                         const char *pattern, char *out_path, unsigned long out_cap) {
    if (!out_path || out_cap == 0) return 0;
    out_path[0] = '\0';
    amiga_file_req_ex_t req;
    memset(&req, 0, sizeof(req));
    req.mode    = (int32_t)mode;
    req.flags   = (uint32_t)flags;
    req.out_cap = (uint32_t)out_cap;
    req.out_va  = (uint32_t)(uintptr_t)out_path;
    if (title && title[0]) snprintf(req.title, sizeof(req.title), "%s", title);
    if (init_dir && init_dir[0]) snprintf(req.init_dir, sizeof(req.init_dir), "%s", init_dir);
    if (init_file && init_file[0]) snprintf(req.init_file, sizeof(req.init_file), "%s", init_file);
    if (pattern && pattern[0]) snprintf(req.pattern, sizeof(req.pattern), "%s", pattern);
    return (int)amiga_sys5(AMIGA_LVO_WB_FILE_REQ_EX, (long)(uintptr_t)&req, 0, 0, 0);
}

int amiga_wb_open_file_dialog(const char *title, const char *init_dir,
                              const char *pattern, char *out_path, unsigned long out_cap) {
    return amiga_wb_file_req_ex(AMIGA_FREQ_MODE_OPEN, 0,
                                (title && title[0]) ? title : "Open File",
                                init_dir, "", pattern, out_path, out_cap);
}

int amiga_wb_save_file_dialog(const char *title, const char *init_dir,
                              const char *init_file, const char *pattern,
                              char *out_path, unsigned long out_cap) {
    return amiga_wb_file_req_ex(AMIGA_FREQ_MODE_SAVE, 0,
                                (title && title[0]) ? title : "Save File",
                                init_dir, init_file, pattern, out_path, out_cap);
}

int amiga_wb_select_folder_dialog(const char *title, const char *init_dir,
                                  char *out_path, unsigned long out_cap) {
    return amiga_wb_file_req_ex(AMIGA_FREQ_MODE_FOLDER, 0,
                                (title && title[0]) ? title : "Select Folder",
                                init_dir, "", "", out_path, out_cap);
}

int amiga_wb_file_req(const char *title, int is_save, const char *init_dir,
                      const char *init_file, char *out_path, unsigned long out_cap) {
    return amiga_wb_file_req_ex(is_save ? AMIGA_FREQ_MODE_SAVE : AMIGA_FREQ_MODE_OPEN, 0,
                                title, init_dir, init_file, "#?", out_path, out_cap);
}

int amiga_xexp_call(amiga_xexp_req_t *req) {
    if (!req) return -1;
    return (int)amiga_sys5(56L, (long)(uintptr_t)req, 0, 0, 0);
}

int amiga_xexp_stats(amiga_xexp_stats_t *out) {
    if (!out) return -1;
    return (int)amiga_sys5(57L, (long)(uintptr_t)out, 0, 0, 0);
}

unsigned int amiga_bridge_version(void) {
    return 0x00010000U;
}

unsigned int amiga_mesa_read_reg(unsigned int off) {
    return amiga_mesa_rd(off);
}

int amiga_mesa_write_reg(unsigned int off, unsigned int val) {
    return amiga_mesa_wr(off, val);
}
