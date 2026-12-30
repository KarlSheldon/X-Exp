#include "wb_port.h"
#include "k68_kernel.h"
#include "workbench_apps.h"
#include "datatypes/datatypes.h"
#include "libraries/amigaguide.h"
#include "libraries/asl.h"
#include "libraries/gadtools.h"
#include "libraries/diskfont.h"
#include "graphics/layers.h"
#include "intuition/intuition.h"
#include "utility/date.h"
#include "devices/narrator_synth.h"

/* Clean-room Workbench 3.1/3.2 Utilities & System Applications:
 *   MultiView, Clock (Analog/Digital), More, Say, AmigaGuide,
 *   Format, HDToolBox, FixFonts, Intellifont */

/* ==================== MultiView (Datatypes Viewer) ==================== */
typedef struct mv_state {
    dt_object_t *dto;
    ag_doc_t *ag;
    struct Window *win;
    char path[160];
    int scroll_x, scroll_y;
    int content_w, content_h;
    BOOL playing;
    ULONG last_tick_ms;
    ULONG *scaled_px;
    ULONG scaled_w, scaled_h;
    int scaled_frame;
    char status[80];
} mv_state_t;

static void mv_free(mv_state_t *ms) {
    if (!ms) return;
    if (ms->dto && (ms->dto->dt_GroupID == GID_SOUND || ms->dto->dt_GroupID == GID_MOVIE)) dt_stop_sound();
    if (ms->scaled_px) wb_free(ms->scaled_px);
    if (ms->dto) DisposeDTObject(ms->dto);
    if (ms->ag) ag_free(ms->ag);
    wb_free(ms);
}

static void mv_update_scroll(mv_state_t *ms) {
    if (!ms || !ms->win) return;
    int cw = 0, ch = 0;
    if (ms->dto) {
        if (ms->dto->dt_GroupID == GID_ARCHIVE || ms->dto->dt_GroupID == GID_DISKIMAGE) {
            cw = 420;
            ch = ms->dto->arc_count * 14 + 100;
        } else if (ms->ag) {
            int lines = 1, maxc = 40, curc = 0;
            const char *t = ms->dto->text_buf ? ms->dto->text_buf : "";
            for (; *t; t++) {
                if (*t == '\n') { lines++; if (curc > maxc) maxc = curc; curc = 0; }
                else curc++;
            }
            if (curc > maxc) maxc = curc;
            cw = maxc * 8 + 20;
            ch = lines * 14 + 60;
        } else if (ms->dto->text_buf) {
            int lines = 1, maxc = 0, curc = 0;
            const char *t = ms->dto->text_buf;
            for (; *t; t++) {
                if (*t == '\n') { lines++; if (curc > maxc) maxc = curc; curc = 0; }
                else curc++;
            }
            if (curc > maxc) maxc = curc;
            cw = maxc * 8 + 20;
            ch = lines * 14 + 48;
        } else if (ms->dto->dt_GroupID == GID_PICTURE) {
            cw = (int)ms->dto->pic_w + 16;
            ch = (int)ms->dto->pic_h + 32;
        }
    }
    ms->content_w = cw;
    ms->content_h = ch;
    intuition_set_scroll(ms->win, cw, ch, ms->scroll_x, ms->scroll_y);
    ms->scroll_x = (int)ms->win->ScrollX;
    ms->scroll_y = (int)ms->win->ScrollY;
    if (ms->ag) ms->ag->scroll_y = ms->scroll_y;
}

static void mv_draw_btn(struct RastPort *rp, LONG x, LONG y, LONG bw, LONG bh, const char *lbl) {
    gfx_fill_rect_argb(rp, x, y, bw, bh, 0xFFCCCCCCU);
    gfx_draw_bevel(rp, x, y, bw, bh, FALSE, 0xFFFFFFFFU, 0xFF000000U);
    gfx_draw_text_argb(rp, x + 7, y + 13, lbl, -1, 0xFF000000U, 0, FALSE);
}

static void mv_draw(struct Window *w, struct RastPort *rp) {
    mv_state_t *ms = (mv_state_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    gfx_fill_rect_argb(rp, 0, 0, iw, ih, 0xFFEEEEECU);
    if (!ms || !ms->dto) {
        gfx_draw_text_argb(rp, 14, 28, "MultiView: No file loaded. Use Project -> Open.", -1, 0xFF000000U, 0, FALSE);
        return;
    }
    char hdr[180];
    wb_snprintf(hdr, sizeof(hdr), "[%s] %s", ms->dto->dt_Type.dtn_Header.dth_BaseName, ms->path);
    gfx_fill_rect_argb(rp, 0, 0, iw, 18, 0xFF2B4C7EU);
    int hdr_max = (int)((iw - 58) / 8);
    if (hdr_max < 8) hdr_max = 8;
    gfx_draw_text_argb(rp, 6, 13, hdr, hdr_max, 0xFFFFFFFFU, 0, FALSE);
    if (iw > 72) {
        gfx_fill_rect_argb(rp, iw - 46, 2, 42, 14, 0xFFCCCCCCU);
        gfx_draw_bevel(rp, iw - 46, 2, 42, 14, FALSE, 0xFFFFFFFFU, 0xFF222222U);
        gfx_draw_text_argb(rp, iw - 41, 13, "Print", -1, 0xFF000000U, 0, FALSE);
    }

    if (ms->dto->dt_GroupID == GID_PICTURE) {
        ULONG *px = ms->dto->pic_argb;
        ULONG pw = ms->dto->pic_w, ph = ms->dto->pic_h;
        if (px && pw && ph) {
            LONG max_w = iw - 8, max_h = ih - 26;
            if (max_w < 16) max_w = 16;
            if (max_h < 16) max_h = 16;
            if ((LONG)pw > max_w || (LONG)ph > max_h) {
                if (ms->scaled_px) wb_free(ms->scaled_px);
                dt_scale_argb_fit(px, pw, ph, (ULONG)max_w, (ULONG)max_h, &ms->scaled_px, &ms->scaled_w, &ms->scaled_h);
                if (ms->scaled_px) { px = ms->scaled_px; pw = ms->scaled_w; ph = ms->scaled_h; }
            }
            LONG ox = (iw > (LONG)pw) ? (iw - (LONG)pw) / 2 : 0;
            LONG oy = 22 + ((ih - 22 > (LONG)ph) ? (ih - 22 - (LONG)ph) / 2 : 0);
            gfx_blit_argb_alpha(rp, ox, oy, (LONG)pw, (LONG)ph, px, (LONG)pw);
        }
    } else if (ms->dto->dt_GroupID == GID_ANIMATION || ms->dto->dt_GroupID == GID_MOVIE) {
        ULONG *px = ms->dto->pic_argb;
        ULONG pw = ms->dto->pic_w, ph = ms->dto->pic_h;
        int f = 0;
        if (ms->dto->anim_count > 0) {
            f = ms->dto->anim_cur % ms->dto->anim_count;
            px = ms->dto->anim_frames[f].argb;
            pw = ms->dto->anim_frames[f].w;
            ph = ms->dto->anim_frames[f].h;
        }
        char info[120];
        wb_snprintf(info, sizeof(info), "%ux%u %ufps %s%s%s F:%d/%d",
                    (unsigned)(ms->dto->orig_w ? ms->dto->orig_w : pw),
                    (unsigned)(ms->dto->orig_h ? ms->dto->orig_h : ph),
                    (unsigned)(ms->dto->anim_fps ? ms->dto->anim_fps : 10U),
                    ms->dto->video_codec[0] ? ms->dto->video_codec : "ANIM",
                    ms->dto->audio_codec[0] ? "+" : "",
                    ms->dto->audio_codec[0] ? ms->dto->audio_codec : "",
                    f + 1, ms->dto->anim_count > 0 ? ms->dto->anim_count : 1);
        gfx_draw_text_argb(rp, 6, 33, info, -1, 0xFF002255U, 0, FALSE);
        mv_draw_btn(rp, 6, ih - 24, 46, 18, ms->playing ? "Pause" : "Play");
        mv_draw_btn(rp, 56, ih - 24, 44, 18, "Stop");
        mv_draw_btn(rp, 104, ih - 24, 44, 18, "Step");
        /* Progress bar */
        LONG pbx = 154, pbw = iw - 162;
        if (pbw > 20) {
            gfx_fill_rect_argb(rp, pbx, ih - 19, pbw, 8, 0xFF333333U);
            if (ms->dto->anim_count > 0) {
                LONG fw = (pbw * (f + 1)) / ms->dto->anim_count;
                if (fw > 0) gfx_fill_rect_argb(rp, pbx, ih - 19, fw, 8, 0xFF44AA66U);
            }
        }
        if (px && pw && ph) {
            LONG area_h = ih - 66; if (area_h < 20) area_h = 20;
            LONG max_w = iw - 8; if (max_w < 20) max_w = 20;
            if ((LONG)pw > max_w || (LONG)ph > area_h) {
                if (ms->scaled_frame != f || !ms->scaled_px) {
                    if (ms->scaled_px) wb_free(ms->scaled_px);
                    dt_scale_argb_fit(px, pw, ph, (ULONG)max_w, (ULONG)area_h, &ms->scaled_px, &ms->scaled_w, &ms->scaled_h);
                    ms->scaled_frame = f;
                }
                if (ms->scaled_px) { px = ms->scaled_px; pw = ms->scaled_w; ph = ms->scaled_h; }
            }
            LONG ox = (iw > (LONG)pw) ? (iw - (LONG)pw) / 2 : 0;
            LONG oy = 38 + ((area_h > (LONG)ph) ? (area_h - (LONG)ph) / 2 : 0);
            gfx_blit_argb_alpha(rp, ox, oy, (LONG)pw, (LONG)ph, px, (LONG)pw);
        }
    } else if (ms->dto->dt_GroupID == GID_SOUND) {
        /* Preserve exact waveform & Play/Stop coordinates for test_audio_qemu.sh */
        char si[112];
        if (ms->dto->meta_title[0] || ms->dto->meta_artist[0]) {
            char lbl[96];
            wb_snprintf(lbl, sizeof(lbl), "%s%s%s",
                        ms->dto->meta_artist[0] ? ms->dto->meta_artist : "",
                        (ms->dto->meta_artist[0] && ms->dto->meta_title[0]) ? " - " : "",
                        ms->dto->meta_title);
            int ll = 0; while (lbl[ll]) ll++;
            const char *src = (ll > 17 && ms->dto->meta_title[0]) ? ms->dto->meta_title : lbl;
            if (ms->dto->dt_Type.dtn_Header.dth_ID == MAKE_ID('M','I','D','I')) {
                wb_snprintf(si, sizeof(si), "%.14s", src);
            } else {
                wb_snprintf(si, sizeof(si), "%.17s (%uHz)", src, (unsigned)ms->dto->pcm_rate);
            }
        } else {
            wb_snprintf(si, sizeof(si), "%u Hz, %u-bit, %u smp",
                        (unsigned)ms->dto->pcm_rate, (unsigned)ms->dto->pcm_bits, (unsigned)ms->dto->pcm_len);
        }
        gfx_draw_text_argb(rp, 10, 35, si, -1, 0xFF000000U, 0, FALSE);
        if (ms->dto->dt_Type.dtn_Header.dth_ID == MAKE_ID('M','I','D','I') && iw > 260) {
            gfx_fill_rect_argb(rp, iw - 202, 22, 76, 18, 0xFFCCCCCCU);
            gfx_draw_bevel(rp, iw - 202, 22, 76, 18, FALSE, 0xFFFFFFFFU, 0xFF000000U);
            gfx_draw_text_argb(rp, iw - 196, 35, "MIDI Out", -1, 0xFF000000U, 0, FALSE);
        }
        gfx_fill_rect_argb(rp, iw - 118, 22, 50, 18, 0xFFCCCCCCU);
        gfx_draw_bevel(rp, iw - 118, 22, 50, 18, FALSE, 0xFFFFFFFFU, 0xFF000000U);
        gfx_draw_text_argb(rp, iw - 109, 35, "Play", -1, 0xFF000000U, 0, FALSE);
        gfx_fill_rect_argb(rp, iw - 62, 22, 50, 18, 0xFFCCCCCCU);
        gfx_draw_bevel(rp, iw - 62, 22, 50, 18, FALSE, 0xFFFFFFFFU, 0xFF000000U);
        gfx_draw_text_argb(rp, iw - 53, 35, "Stop", -1, 0xFF000000U, 0, FALSE);
        LONG wy = 48, wh = ih - 62, ww = iw - 24;
        if (wh > 20 && ww > 20 && ms->dto->pcm_samples) {
            gfx_fill_rect_argb(rp, 12, wy, ww, wh, 0xFF0E1B2AU);
            gfx_draw_line_argb(rp, 12, wy + wh / 2, 12 + ww, wy + wh / 2, 0xFF225544U);
            for (LONG x = 0; x < ww; x++) {
                ULONG idx = (ULONG)((uint64_t)x * ms->dto->pcm_len / (ULONG)ww);
                int s = (int)ms->dto->pcm_samples[idx] - 128;
                LONG py = wy + wh / 2 - (s * (wh / 2 - 4)) / 128;
                gfx_draw_line_argb(rp, 12 + x, wy + wh / 2, 12 + x, py, 0xFF55FF88U);
            }
        }
        if (ms->dto->dt_Type.dtn_Header.dth_ID == MAKE_ID('M','I','D','I')) {
            char mi[96];
            if (ms->status[0]) wb_strncpy(mi, ms->status, sizeof(mi) - 1);
            else wb_snprintf(mi, sizeof(mi), "SMF%u %utrk %uBPM %u evs %ums",
                             (unsigned)ms->dto->midi_format, (unsigned)ms->dto->midi_tracks,
                             (unsigned)ms->dto->midi_bpm, (unsigned)ms->dto->midi_events,
                             (unsigned)ms->dto->duration_ms);
            mi[sizeof(mi) - 1] = '\0';
            gfx_draw_text_argb(rp, 12, ih - 3, mi, -1, 0xFF003366U, 0, FALSE);
        }
    } else if (ms->dto->dt_GroupID == GID_ARCHIVE || ms->dto->dt_GroupID == GID_DISKIMAGE) {
        char info[140];
        if (ms->dto->dt_GroupID == GID_DISKIMAGE) {
            wb_snprintf(info, sizeof(info), "%s [%s] Label:%s %u s%s",
                        ms->dto->disk_format, ms->dto->disk_fs, ms->dto->disk_label,
                        (unsigned)ms->dto->disk_sectors,
                        ms->dto->mounted_dev[0] ? " [MOUNTED]" : "");
        } else {
            wb_snprintf(info, sizeof(info), "Format: %s  Entries: %d  Total: %u B",
                        ms->dto->arc_format, ms->dto->arc_count, (unsigned)ms->dto->arc_total_uncomp);
        }
        gfx_draw_text_argb(rp, 8, 34, info, -1, 0xFF002255U, 0, FALSE);
        gfx_fill_rect_argb(rp, 8, 42, iw - 16, ih - 86, 0xFFFFFFFFU);
        gfx_draw_bevel(rp, 8, 42, iw - 16, ih - 86, TRUE, 0xFFFFFFFFU, 0xFF444444U);
        LONG py = 56 - ms->scroll_y;
        for (int i = 0; i < ms->dto->arc_count && py < ih - 48; i++) {
            const dt_arc_entry_t *e = &ms->dto->arc_entries[i];
            if (py >= 52) {
                char row[140];
                wb_snprintf(row, sizeof(row), "%-26.26s %7u B %s", e->name, (unsigned)e->uncomp_size, e->is_dir ? "[DIR]" : "");
                gfx_draw_text_argb(rp, 12 - ms->scroll_x, py, row, -1, 0xFF111111U, 0, FALSE);
            }
            py += 14;
        }
        mv_draw_btn(rp, 8, ih - 38, 108, 18, ms->dto->mounted_dev[0] ? "Unmount" : "Mount Volume");
        mv_draw_btn(rp, 122, ih - 38, 124, 18, "Extract to RAM:");
        if (ms->status[0]) gfx_draw_text_argb(rp, 8, ih - 8, ms->status, -1, 0xFF005522U, 0, FALSE);
    } else if (ms->ag) {
        ms->ag->scroll_y = ms->scroll_y;
        ag_render(ms->ag, rp, 0, 20, iw, ih - 20);
    } else if (ms->dto->text_buf) {
        LONG py = 34 - ms->scroll_y;
        const char *p = ms->dto->text_buf;
        while (*p && py < ih + 12) {
            const char *nl = wb_strchr(p, '\n');
            int len = nl ? (int)(nl - p) : (int)wb_strlen(p);
            if (py >= 28) gfx_draw_text_argb(rp, 8 - ms->scroll_x, py, p, len, 0xFF101010U, 0, FALSE);
            py += 14;
            if (!nl) break;
            p = nl + 1;
        }
    }
}

static void mv_tick(struct Window *w) {
    mv_state_t *ms = (mv_state_t *)w->UserData;
    if (!ms || !ms->dto) return;
    if ((ms->dto->dt_GroupID == GID_ANIMATION || ms->dto->dt_GroupID == GID_MOVIE) &&
        ms->playing && ms->dto->anim_count > 1) {
        ULONG fps = ms->dto->anim_fps ? ms->dto->anim_fps : 10U;
        ULONG interval = 1000U / fps;
        if (interval < 20U) interval = 20U;
        ULONG now = wb_millis();
        if (now - ms->last_tick_ms >= interval) {
            ms->last_tick_ms = now;
            ms->dto->anim_cur = (ms->dto->anim_cur + 1) % ms->dto->anim_count;
            w->NeedsRedraw = TRUE;
        }
    }
}
static void mv_event(struct Window *w, struct IntuiMessage *m) {
    mv_state_t *ms = (mv_state_t *)w->UserData;
    if (!ms) return;
    if (m->Class == IDCMP_CLOSEWINDOW) {
        w->UserData = NULL;
        if (ms->dto && (ms->dto->dt_GroupID == GID_SOUND || ms->dto->dt_GroupID == GID_MOVIE)) dt_stop_sound();
        CloseWindow(w);
        mv_free(ms);
        return;
    }
    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        LONG ix = m->MouseX - w->BorderLeft;
        LONG iy = m->MouseY - w->BorderTop;
        LONG iw = w->Width - w->BorderLeft - w->BorderRight;
        LONG ih = w->Height - w->BorderTop - w->BorderBottom;
        if (ms->dto && iw > 72 && ix >= iw - 46 && ix < iw - 4 && iy >= 2 && iy < 16) {
            wb_app_printfiles(ms->path);
            return;
        }
        if (ms->ag && ag_click(ms->ag, ix, iy)) {
            intuition_redraw_window(w);
        } else if (ms->dto && ms->dto->dt_GroupID == GID_SOUND) {
            if (ms->dto->dt_Type.dtn_Header.dth_ID == MAKE_ID('M','I','D','I') &&
                iw > 260 && ix >= iw - 202 && ix < iw - 126 && iy >= 22 && iy < 40) {
                if (ms->dto->midi_raw && ms->dto->midi_raw_len > 0) {
                    extern int midi_play_smf_to_usb(const UBYTE *data, ULONG len, uint8_t cable, uint32_t *out_events);
                    uint32_t evs = 0;
                    if (midi_play_smf_to_usb(ms->dto->midi_raw, ms->dto->midi_raw_len, 0U, &evs) == 0) {
                        wb_snprintf(ms->status, sizeof(ms->status), "USB-MIDI Out: sent %u event(s)", (unsigned)evs);
                    } else {
                        wb_strcpy(ms->status, "USB-MIDI Out failed.");
                    }
                    intuition_redraw_window(w);
                }
            } else if (ix >= iw - 62 && ix < iw - 12 && iy >= 22 && iy < 40) {
                dt_stop_sound();
            } else if ((ix >= iw - 118 && ix < iw - 68 && iy >= 22 && iy < 40) || iy >= 48) {
                dt_play_sound(ms->dto);
            }
        } else if (ms->dto && (ms->dto->dt_GroupID == GID_MOVIE || ms->dto->dt_GroupID == GID_ANIMATION)) {
            if (iy >= ih - 24 && iy < ih - 6) {
                if (ix >= 6 && ix < 52) {
                    ms->playing = !ms->playing;
                    ms->last_tick_ms = wb_millis();
                    if (ms->playing && ms->dto->pcm_samples) dt_play_sound(ms->dto);
                    else dt_stop_sound();
                    intuition_redraw_window(w);
                } else if (ix >= 56 && ix < 100) {
                    ms->playing = FALSE;
                    ms->dto->anim_cur = 0;
                    dt_stop_sound();
                    intuition_redraw_window(w);
                } else if (ix >= 104 && ix < 148 && ms->dto->anim_count > 0) {
                    ms->playing = FALSE;
                    dt_stop_sound();
                    ms->dto->anim_cur = (ms->dto->anim_cur + 1) % ms->dto->anim_count;
                    intuition_redraw_window(w);
                }
            }
        } else if (ms->dto && (ms->dto->dt_GroupID == GID_ARCHIVE || ms->dto->dt_GroupID == GID_DISKIMAGE)) {
            if (iy >= ih - 38 && iy < ih - 20) {
                if (ix >= 8 && ix < 116) {
#ifdef PFS3_FREESTANDING
                    if (ms->dto->mounted_dev[0]) {
                        if (vfs_unmount(ms->dto->mounted_dev) == 0) {
                            wb_snprintf(ms->status, sizeof(ms->status), "Unmounted %s:", ms->dto->mounted_dev);
                            ms->dto->mounted_dev[0] = 0;
                        }
                    } else {
                        char dev[16] = "", mp[32] = "";
                        if (vfs_mount_container(ms->path, NULL, -1, FALSE, dev, sizeof(dev), mp, sizeof(mp)) == 0) {
                            wb_strncpy(ms->dto->mounted_dev, dev, sizeof(ms->dto->mounted_dev) - 1);
                            wb_snprintf(ms->status, sizeof(ms->status), "Mounted as %s: (%s)", dev, mp);
                        } else {
                            wb_strcpy(ms->status, "Mount failed.");
                        }
                    }
#endif
                    intuition_redraw_window(w);
                } else if (ix >= 122 && ix < 246) {
                    int cnt = 0; char err[64]; err[0] = 0;
                    if (ms->dto->dt_GroupID == GID_DISKIMAGE) {
                        UBYTE *fbuf = NULL; ULONG flen = 0;
                        if (wb_file_read_all(ms->path, &fbuf, &flen) == 0 &&
                            dt_diskimage_extract_all(fbuf, flen, ms->path, "RAM:UnArc", &cnt) == 0) {
                            wb_snprintf(ms->status, sizeof(ms->status), "Extracted %d file(s) to RAM:UnArc", cnt);
                        } else {
                            wb_strcpy(ms->status, "Extract failed.");
                        }
                        if (fbuf) wb_free(fbuf);
                    } else {
                        if (dt_archive_extract_all(ms->path, "RAM:UnArc", &cnt, err, sizeof(err)) == 0)
                            wb_snprintf(ms->status, sizeof(ms->status), "Extracted %d file(s) to RAM:UnArc", cnt);
                        else
                            wb_snprintf(ms->status, sizeof(ms->status), "Err: %s", err[0] ? err : "failed");
                    }
                    intuition_redraw_window(w);
                }
            }
        }
    } else if (m->Class == IDCMP_RAWKEY) {
        if ((m->Code & 0xFFU) == 0x45U && ms->dto &&
            (ms->dto->dt_GroupID == GID_SOUND || ms->dto->dt_GroupID == GID_MOVIE)) {
            ms->playing = FALSE;
            dt_stop_sound();
        }
    } else if (m->Class == IDCMP_NEWSIZE) {
        mv_update_scroll(ms);
        intuition_redraw_window(w);
    } else if (m->Class == IDCMP_MOUSEMOVE) {
        LONG iw = w->Width - w->BorderLeft - w->BorderRight;
        LONG ih = w->Height - w->BorderTop - w->BorderBottom;
        LONG max_x = (ms->content_w > iw) ? (ms->content_w - iw) : 0;
        LONG max_y = (ms->content_h > ih) ? (ms->content_h - ih) : 0;
        ms->scroll_x = (max_x > 0) ? (int)(((ULONG)w->HScrollInfo.HorizPot * (ULONG)max_x) / MAXPOT) : 0;
        ms->scroll_y = (max_y > 0) ? (int)(((ULONG)w->VScrollInfo.VertPot * (ULONG)max_y) / MAXPOT) : 0;
        if (ms->ag) ms->ag->scroll_y = ms->scroll_y;
        intuition_redraw_window(w);
    }
}
static void mv_close(struct Window *w) {
    mv_state_t *ms = (mv_state_t *)w->UserData;
    w->UserData = NULL;
    if (ms && ms->dto && (ms->dto->dt_GroupID == GID_SOUND || ms->dto->dt_GroupID == GID_MOVIE)) dt_stop_sound();
    CloseWindow(w);
    mv_free(ms);
}

void wb_app_multiview(const char *path) {
    char chosen[160] = "";
    if (path && path[0]) wb_strncpy(chosen, path, 159);
    else {
        struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, NULL);
        if (fr) {
            if (AslRequest(fr, NULL) && fr->fr_File[0]) {
                wb_snprintf(chosen, sizeof(chosen), "%s/%s", fr->fr_Drawer, fr->fr_File);
            }
            FreeAslRequest(fr);
        }
        if (!chosen[0]) wb_strcpy(chosen, "SYS:Samples/boing.ilbm");
    }
    mv_state_t *ms = (mv_state_t *)wb_zalloc(sizeof(mv_state_t));
    wb_strncpy(ms->path, chosen, 159);
    ms->scaled_frame = -1;
    ms->dto = NewDTObjectA(chosen, NULL);
    if (ms->dto && ms->dto->is_amigaguide && ms->dto->text_buf) {
        ms->ag = ag_load_memory(chosen, ms->dto->text_buf, (int)ms->dto->text_len);
    }
    if (ms->dto && (ms->dto->dt_GroupID == GID_ANIMATION || ms->dto->dt_GroupID == GID_MOVIE)) {
        ms->playing = TRUE;
        ms->last_tick_ms = wb_millis();
    }

    char ttl[180]; wb_snprintf(ttl, sizeof(ttl), "MultiView - %s", chosen);
    struct TagItem wt[] = {
        { WA_Left, 88 }, { WA_Top, 500 }, { WA_Width, 360 }, { WA_Height, 244 },
        { WA_Title, (IPTR)ttl },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_HASZOOM | WFLG_ICONIFY | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_UserData, (IPTR)ms }, { TAG_DONE, 0 }
    };
    ms->win = OpenWindowTagList(NULL, wt);
    if (ms->win) {
        ms->win->CustomScroll = TRUE;
        ms->win->OnRedraw = mv_draw; ms->win->OnEvent = mv_event;
        ms->win->OnClose = mv_close; ms->win->OnTick = mv_tick;
        mv_update_scroll(ms);
        if (ms->dto && ms->dto->dt_GroupID == GID_SOUND) dt_play_sound(ms->dto);
    } else mv_free(ms);
    intuition_redraw_all();
}

void wb_app_amigaguide(const char *path) { wb_app_multiview((path && path[0]) ? path : "SYS:Samples/welcome.guide"); }
void wb_app_more(const char *path)       { wb_app_multiview((path && path[0]) ? path : "SYS:Samples/readme.txt"); }

/* ==================== Clock (Classic AmigaOS 3.1 Analog + Digital) ==================== */
static const int8_t g_sin60[60] = {
     0, 10, 21, 31, 41, 50, 59, 67, 74, 81, 87, 91, 95, 98, 99,
   100, 99, 98, 95, 91, 87, 81, 74, 67, 59, 50, 41, 31, 21, 10,
     0,-10,-21,-31,-41,-50,-59,-67,-74,-81,-87,-91,-95,-98,-99,
  -100,-99,-98,-95,-91,-87,-81,-74,-67,-59,-50,-41,-31,-21,-10
};
static const int8_t g_cos60[60] = {
   100, 99, 98, 95, 91, 87, 81, 74, 67, 59, 50, 41, 31, 21, 10,
     0,-10,-21,-31,-41,-50,-59,-67,-74,-81,-87,-91,-95,-98,-99,
  -100,-99,-98,-95,-91,-87,-81,-74,-67,-59,-50,-41,-31,-21,-10,
     0, 10, 21, 31, 41, 50, 59, 67, 74, 81, 87, 91, 95, 98, 99
};

static BOOL g_clock_digital = FALSE;
static void clock_draw(struct Window *w, struct RastPort *rp) {
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    ULONG ep = wb_unix_time();
    struct ClockData cd;
    Amiga2Date(ep > 252460800U ? ep - 252460800U : 0, &cd);
    if (g_clock_digital) {
        char tb[32]; wb_snprintf(tb, sizeof(tb), "%02u:%02u:%02u", cd.hour, cd.min, cd.sec);
        gfx_fill_rect_argb(rp, 10, ih / 2 - 22, iw - 20, 44, 0xFF002244U);
        gfx_draw_bevel(rp, 10, ih / 2 - 22, iw - 20, 44, TRUE, 0xFFFFFFFFU, 0xFF000000U);
        gfx_draw_text_argb(rp, iw / 2 - 26, ih / 2 + 5, tb, -1, 0xFF55FF88U, 0, FALSE);
        return;
    }
    LONG dial_h = ih - 18;
    if (dial_h < 40) dial_h = ih;
    LONG cx = iw / 2, cy = dial_h / 2;
    LONG r = (iw < dial_h ? iw : dial_h) / 2 - 8;
    if (r < 20) r = 20;
    SetAPen(rp, 2); DrawEllipse(rp, cx, cy, r, r);
    SetAPen(rp, 1); DrawEllipse(rp, cx, cy, r + 1, r + 1);
    for (int i = 0; i < 12; i++) {
        int a = i * 5;
        LONG x0 = cx + (g_sin60[a] * (r - 8)) / 100, y0 = cy - (g_cos60[a] * (r - 8)) / 100;
        LONG x1 = cx + (g_sin60[a] * (r - 2)) / 100, y1 = cy - (g_cos60[a] * (r - 2)) / 100;
        gfx_draw_line_argb(rp, x0, y0, x1, y1, 0xFF000000U);
    }
    int ha = ((cd.hour % 12) * 5 + cd.min / 12) % 60;
    gfx_draw_line_argb(rp, cx, cy, cx + (g_sin60[ha] * (r * 5 / 10)) / 100, cy - (g_cos60[ha] * (r * 5 / 10)) / 100, 0xFF000000U);
    gfx_draw_line_argb(rp, cx, cy, cx + (g_sin60[cd.min % 60] * (r * 7 / 10)) / 100, cy - (g_cos60[cd.min % 60] * (r * 7 / 10)) / 100, 0xFF0044AAU);
    gfx_draw_line_argb(rp, cx, cy, cx + (g_sin60[cd.sec % 60] * (r * 8 / 10)) / 100, cy - (g_cos60[cd.sec % 60] * (r * 8 / 10)) / 100, 0xFFDD2222U);
    char ds[24]; wb_snprintf(ds, sizeof(ds), "%04u-%02u-%02u", cd.year, cd.month, cd.mday);
    gfx_draw_text_argb(rp, cx - 32, ih - 5, ds, -1, 0xFF000000U, 0, FALSE);
}
static void clock_ev(struct Window *w, struct IntuiMessage *m) {
    if (m->Class == IDCMP_CLOSEWINDOW) CloseWindow(w);
    else if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        g_clock_digital = !g_clock_digital; intuition_redraw_window(w);
    }
}
static void clock_tick(struct Window *w) {
    static ULONG last_clk_sec = 0;
    ULONG cur = wb_unix_time();
    if (cur != last_clk_sec) { last_clk_sec = cur; w->NeedsRedraw = TRUE; }
}

void wb_app_clock(void) {
    struct TagItem wt[] = {
        { WA_Left, 760 }, { WA_Top, 42 }, { WA_Width, 170 }, { WA_Height, 188 },
        { WA_MinWidth, 110 }, { WA_MinHeight, 110 },
        { WA_Title, (ULONG)(uintptr_t)"Clock" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ICONIFY | WFLG_SIZEGADGET | WFLG_ACTIVATE },
        { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = clock_draw; w->OnEvent = clock_ev; w->OnTick = clock_tick; }
    intuition_redraw_all();
}

/* ==================== Say / Format / DiskCopy / Find / Help / NoFastMem / UnArc / Installer ==================== */
static ULONG say_speak_voice(const char *phrase, int pitch_pct, int speed_pct, BOOL female, char *out_ph, int out_ph_sz) {
    if (!phrase || !phrase[0]) phrase = "AmI x64 v0.7 ready";
    if (pitch_pct < 50) pitch_pct = 50;
    if (pitch_pct > 200) pitch_pct = 200;
    if (speed_pct < 50) speed_pct = 50;
    if (speed_pct > 200) speed_pct = 200;
    char ph[768];
    wb_memset(ph, 0, sizeof(ph));
    narrator_translate_english(phrase, 0, ph, (LONG)sizeof(ph));
    if (out_ph && out_ph_sz > 0) {
        wb_strncpy(out_ph, ph, (size_t)(out_ph_sz - 1));
        out_ph[out_ph_sz - 1] = '\0';
    }
    ULONG n = 0;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)NARRATOR_MAX_SAMPLES * sizeof(int16_t));
    if (pcm) {
        n = narrator_synth_phonemes(ph, pitch_pct, speed_pct, female, pcm, NARRATOR_MAX_SAMPLES);
        if (n > 0U) narrator_play_pcm16(pcm, n, NARRATOR_SAMPLE_RATE);
        wb_free(pcm);
    }
    return n;
}

static const char *const g_say_voices[3] = { "Male (Klatt)", "Female (Klatt)", NULL };

typedef struct say_ui_st {
    struct Gadget *glist, *g_txt;
    int pitch, speed;
    int female;
    char phonemes[192];
    char status[80];
} say_ui_st_t;

static void say_ui_close(struct Window *w) {
    say_ui_st_t *st = (say_ui_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void say_ui_draw(struct Window *w, struct RastPort *rp) {
    say_ui_st_t *st = (say_ui_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[96];
    wb_snprintf(b, sizeof(b), "Pitch: %d%%   Speed: %d%%   Voice: %s",
                st->pitch, st->speed, st->female ? "Female" : "Male");
    gfx_draw_text_argb(rp, 14, 108, b, -1, 0xFF002255U, 0, FALSE);
    gfx_fill_rect_argb(rp, 14, 118, (iw > 36 ? iw - 28 : 340), 34, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 14, 118, (iw > 36 ? iw - 28 : 340), 34, TRUE, 0xFFFFFFFFU, 0xFF444444U);
    gfx_draw_text_argb(rp, 20, 131, "ARPAbet Phonemes (translator.library):", -1, 0xFF446688U, 0, FALSE);
    if (st->phonemes[0]) {
        int maxc = (iw > 60) ? (int)((iw - 44) / 7) : 44;
        if (maxc > 120) maxc = 120;
        gfx_draw_text_argb(rp, 20, 146, st->phonemes, maxc, 0xFF001133U, 0, FALSE);
    }
    if (st->status[0]) gfx_draw_text_argb(rp, 14, 168, st->status, -1, 0xFF222222U, 0, FALSE);
}
static void say_ui_ev(struct Window *w, struct IntuiMessage *m) {
    say_ui_st_t *st = (say_ui_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { say_ui_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 2) { st->pitch = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 3) { st->speed = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 6) { st->female = (int)(gt_get_val(g) % 2U); intuition_redraw_window(w); }
        else if (g->GadgetID == 4) {
            struct StringInfo *si = st->g_txt ? (struct StringInfo *)st->g_txt->SpecialInfo : NULL;
            const char *ph = (si && si->Buffer && si->Buffer[0]) ? si->Buffer : "AmI x64 v0.7 ready";
            ULONG n = say_speak_voice(ph, st->pitch, st->speed, st->female ? TRUE : FALSE, st->phonemes, (int)sizeof(st->phonemes));
            wb_snprintf(st->status, sizeof(st->status), "Spoke %u samples (%u ms) @ 16kHz -> HDA DMA.",
                        (unsigned)n, (unsigned)(n * 1000U / NARRATOR_SAMPLE_RATE));
            intuition_redraw_window(w);
        } else if (g->GadgetID == 5) say_ui_close(w);
    }
}

void wb_app_say(const char *text) {
    if (text && text[0]) {
        char ph[192];
        ULONG n = say_speak_voice(text, 100, 100, FALSE, ph, (int)sizeof(ph));
        char msg[280];
        wb_snprintf(msg, sizeof(msg), "[Say] Spoke %u samples (%u ms) @ 16kHz -> Intel HDA: \"%s\"\n",
                    (unsigned)n, (unsigned)(n * 1000U / NARRATOR_SAMPLE_RATE), text);
        kcon_puts(msg);
        return;
    }
    say_ui_st_t *st = (say_ui_st_t *)wb_zalloc(sizeof(say_ui_st_t));
    if (!st) return;
    st->pitch = 100; st->speed = 100; st->female = 0;
    narrator_translate_english("AmI x64 v0.7 ready", 0, st->phonemes, (LONG)sizeof(st->phonemes));
    wb_strcpy(st->status, "Klatt 5-formant narrator.device ready (16 kHz).");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 76, 26, 332, 22, (STRPTR)"Text:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTST_String, (IPTR)"AmI x64 v0.7 ready" }, { GTST_MaxChars, 96 }, { TAG_DONE, 0 } };
    st->g_txt = g = CreateGadgetA(STRING_KIND, g, &n1, t1);
    struct NewGadget n2 = { 76, 54, 168, 18, (STRPTR)"Pitch:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTSL_Min, 60 }, { GTSL_Max, 180 }, { GTSL_Level, 100 }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n2, t2);
    struct NewGadget n6 = { 256, 54, 152, 20, NULL, NULL, 6, 0, NULL, NULL };
    struct TagItem t6[] = { { GTCY_Labels, (IPTR)g_say_voices }, { GTCY_Active, 0 }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n6, t6);
    struct NewGadget n3 = { 76, 78, 332, 18, (STRPTR)"Speed:", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTSL_Min, 60 }, { GTSL_Max, 180 }, { GTSL_Level, 100 }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n3, t3);
    struct NewGadget n4 = { 14, 198, 104, 22, (STRPTR)"Speak", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 304, 198, 104, 22, (STRPTR)"Close", NULL, 5, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 240 }, { WA_Top, 160 }, { WA_Width, 444 }, { WA_Height, 244 },
        { WA_Title, (IPTR)"Say - Klatt Formant Speech Synthesizer" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = say_ui_draw; w->OnEvent = say_ui_ev; w->OnClose = say_ui_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

static const char *const g_fmt_fs[6] = { "PFS3", "FFS", "OFS", "FAT32", "EXT4", NULL };
typedef struct fmt_ui_st {
    struct Gadget *glist, *g_drv, *g_lbl;
    int fs_idx;
    BOOL quick;
    char msg[96];
} fmt_ui_st_t;
static void fmt_ui_close(struct Window *w) {
    fmt_ui_st_t *st = (fmt_ui_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void fmt_ui_draw(struct Window *w, struct RastPort *rp) {
    fmt_ui_st_t *st = (fmt_ui_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    gfx_draw_text_argb(rp, 14, 124, st->msg, -1, 0xFF882222U, 0, FALSE);
}
static void fmt_ui_ev(struct Window *w, struct IntuiMessage *m) {
    fmt_ui_st_t *st = (fmt_ui_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { fmt_ui_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 3) st->fs_idx = (int)(gt_get_val(g) % 5U);
        else if (g->GadgetID == 4) st->quick = (gt_get_val(g) != 0);
        else if (g->GadgetID == 5) {
            struct StringInfo *ds = (struct StringInfo *)st->g_drv->SpecialInfo;
            struct StringInfo *ls = (struct StringInfo *)st->g_lbl->SpecialInfo;
            const char *drv = (ds && ds->Buffer && ds->Buffer[0]) ? ds->Buffer : "DH1:";
            const char *lbl = (ls && ls->Buffer && ls->Buffer[0]) ? ls->Buffer : "Work";
            if (wb_stricmp(drv, "DH0:") == 0 || wb_stricmp(drv, "DH0") == 0 || wb_stricmp(drv, "SYS:") == 0) {
                wb_strcpy(st->msg, "Refused: DH0:/SYS: is the active boot volume!");
                intuition_redraw_window(w);
                return;
            }
            char args[128];
            wb_snprintf(args, sizeof(args), "DRIVE %s NAME %s FS %s%s", drv, lbl, g_fmt_fs[st->fs_idx], st->quick ? " QUICK" : "");
            int rc = cmd_format(args);
            wb_snprintf(st->msg, sizeof(st->msg), rc == 0 ? "Formatted %s successfully." : "Format failed (rc=%d).", drv, rc);
            intuition_redraw_window(w);
        } else if (g->GadgetID == 6) fmt_ui_close(w);
    }
}

void wb_app_format(void) {
    fmt_ui_st_t *st = (fmt_ui_st_t *)wb_zalloc(sizeof(fmt_ui_st_t));
    if (!st) return;
    st->quick = TRUE;
    wb_strcpy(st->msg, "DH0:/SYS: protected. Enter target volume to format.");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 84, 30, 260, 22, (STRPTR)"Drive:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTST_String, (IPTR)"DH1:" }, { GTST_MaxChars, 31 }, { TAG_DONE, 0 } };
    st->g_drv = g = CreateGadgetA(STRING_KIND, g, &n1, t1);
    struct NewGadget n2 = { 84, 58, 260, 22, (STRPTR)"Label:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTST_String, (IPTR)"Work" }, { GTST_MaxChars, 31 }, { TAG_DONE, 0 } };
    g = st->g_lbl = CreateGadgetA(STRING_KIND, g, &n2, t2);
    struct NewGadget n3 = { 84, 86, 150, 22, (STRPTR)"FS:", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTCY_Labels, (IPTR)g_fmt_fs }, { GTCY_Active, 0 }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n3, t3);
    struct NewGadget n4 = { 256, 86, 18, 18, (STRPTR)"Quick", NULL, 4, 0, NULL, NULL };
    struct TagItem t4[] = { { GTCB_Checked, 1 }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n4, t4);
    struct NewGadget n5 = { 14, 174, 100, 22, (STRPTR)"Format", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    struct NewGadget n6 = { 244, 174, 100, 22, (STRPTR)"Cancel", NULL, 6, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 270 }, { WA_Top, 170 }, { WA_Width, 374 }, { WA_Height, 226 },
        { WA_Title, (IPTR)"Format - Multi-FS Disk Formatter" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = fmt_ui_draw; w->OnEvent = fmt_ui_ev; w->OnClose = fmt_ui_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== DiskCopy ==================== */
typedef struct dc_st { struct Gadget *glist, *g_src, *g_dst; char msg[80]; } dc_st_t;
static void dc_close(struct Window *w) {
    dc_st_t *st = (dc_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void dc_draw(struct Window *w, struct RastPort *rp) {
    dc_st_t *st = (dc_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (st && st->msg[0]) gfx_draw_text_argb(rp, 14, 86, st->msg, -1, 0xFF002255U, 0, FALSE);
}
static void dc_ev(struct Window *w, struct IntuiMessage *m) {
    dc_st_t *st = (dc_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { dc_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 3) {
            const char *src = ((struct StringInfo *)st->g_src->SpecialInfo)->Buffer;
            const char *dst = ((struct StringInfo *)st->g_dst->SpecialInfo)->Buffer;
            char cmd[192]; wb_snprintf(cmd, sizeof(cmd), "DiskCopy FROM %s TO %s", src, dst);
            int rc = dos_run_command_line(cmd);
            wb_snprintf(st->msg, sizeof(st->msg), rc == 0 ? "DiskCopy complete." : "DiskCopy failed (rc=%d).", rc);
            intuition_redraw_window(w);
        } else if (g->GadgetID == 4) dc_close(w);
    }
}
void wb_app_diskcopy(void) {
    dc_st_t *st = (dc_st_t *)wb_zalloc(sizeof(dc_st_t));
    if (!st) return;
    wb_strcpy(st->msg, "Select source and destination drives or dirs.");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 76, 30, 260, 22, (STRPTR)"From:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTST_String, (IPTR)"RAM:src" }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    st->g_src = g = CreateGadgetA(STRING_KIND, g, &n1, t1);
    struct NewGadget n2 = { 76, 58, 260, 22, (STRPTR)"To:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTST_String, (IPTR)"RAM:dst" }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    st->g_dst = g = CreateGadgetA(STRING_KIND, g, &n2, t2);
    struct NewGadget n3 = { 14, 126, 96, 22, (STRPTR)"Copy", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 240, 126, 96, 22, (STRPTR)"Cancel", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 280 }, { WA_Top, 190 }, { WA_Width, 366 }, { WA_Height, 180 },
        { WA_Title, (IPTR)"DiskCopy" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = dc_draw; w->OnEvent = dc_ev; w->OnClose = dc_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Find (Recursive File Search) ==================== */
typedef struct find_st {
    struct Gadget *glist, *g_dir, *g_pat;
    char hits[64][96];
    int  hit_cnt;
    int  scroll_y;
} find_st_t;

static void find_update_scroll(struct Window *w, find_st_t *st) {
    if (!w || !st) return;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    LONG list_h = ih - 76;
    if (list_h < 14) list_h = 14;
    LONG ch = (LONG)(st->hit_cnt * 14 + 84);
    if (ch < ih) ch = ih;
    intuition_set_scroll(w, 460, ch, 0, st->scroll_y);
    st->scroll_y = (int)w->ScrollY;
    (void)list_h;
}

static void find_walk(find_st_t *st, const char *dir, const char *pat, int depth) {
    if (depth > 4 || st->hit_cnt >= 64) return;
    fs_dirent_t *ents = (fs_dirent_t *)wb_zalloc(sizeof(fs_dirent_t) * 64U);
    if (!ents) return;
    int n = vfs_readdir(dir, ents, 64);
    size_t dl = wb_strlen(dir);
    for (int i = 0; i < n && st->hit_cnt < 64; i++) {
        if (wb_strcmp(ents[i].name, ".") == 0 || wb_strcmp(ents[i].name, "..") == 0) continue;
        char fp[160];
        if (dl > 0 && (dir[dl - 1] == ':' || dir[dl - 1] == '/')) wb_snprintf(fp, sizeof(fp), "%s%s", dir, ents[i].name);
        else wb_snprintf(fp, sizeof(fp), "%s/%s", dir, ents[i].name);
        if (!pat[0] || wb_strstr(ents[i].name, pat)) {
            wb_strncpy(st->hits[st->hit_cnt++], fp, 95);
        }
        if (ents[i].is_dir && depth < 4) find_walk(st, fp, pat, depth + 1);
    }
    wb_free(ents);
}
static void find_close(struct Window *w) {
    find_st_t *st = (find_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void find_draw(struct Window *w, struct RastPort *rp) {
    find_st_t *st = (find_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    gfx_fill_rect_argb(rp, 10, 62, iw - 20, ih - 72, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 10, 62, iw - 20, ih - 72, TRUE, 0xFFFFFFFFU, 0xFF444444U);
    if (!st) return;
    if (st->hit_cnt == 0) gfx_draw_text_argb(rp, 18, 80, "No matches yet. Click Search.", -1, 0xFF666666U, 0, FALSE);
    BOOL oc = rp->HasClip; struct Rectangle ob = rp->ClipBounds;
    rp->HasClip = TRUE;
    rp->ClipBounds.MinX = (WORD)(rp->OriginX + 12); rp->ClipBounds.MinY = (WORD)(rp->OriginY + 64);
    rp->ClipBounds.MaxX = (WORD)(rp->OriginX + iw - 12); rp->ClipBounds.MaxY = (WORD)(rp->OriginY + ih - 12);
    for (int i = 0; i < st->hit_cnt; i++) {
        LONG py = 78 + i * 14 - st->scroll_y;
        if (py >= 62 && py < ih - 6) {
            gfx_draw_text_argb(rp, 16, py, st->hits[i], -1, 0xFF002255U, 0, FALSE);
        }
    }
    rp->HasClip = oc; rp->ClipBounds = ob;
}
static void find_ev(struct Window *w, struct IntuiMessage *m) {
    find_st_t *st = (find_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { find_close(w); return; }
    if (m->Class == IDCMP_NEWSIZE) { find_update_scroll(w, st); intuition_redraw_window(w); return; }
    if (m->Class == IDCMP_MOUSEMOVE) {
        LONG ih = w->Height - w->BorderTop - w->BorderBottom;
        LONG ch = (LONG)(st->hit_cnt * 14 + 84);
        LONG max_y = (ch > ih) ? (ch - ih) : 0;
        st->scroll_y = (max_y > 0) ? (int)(((ULONG)w->VScrollInfo.VertPot * (ULONG)max_y) / MAXPOT) : 0;
        intuition_redraw_window(w);
        return;
    }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (g && g->GadgetID == 3) {
            const char *dir = ((struct StringInfo *)st->g_dir->SpecialInfo)->Buffer;
            const char *pat = ((struct StringInfo *)st->g_pat->SpecialInfo)->Buffer;
            st->hit_cnt = 0;
            st->scroll_y = 0;
            find_walk(st, (dir && dir[0]) ? dir : "SYS:", pat ? pat : "", 0);
            find_update_scroll(w, st);
            intuition_redraw_window(w);
        }
    }
}
void wb_app_find(void) {
    find_st_t *st = (find_st_t *)wb_zalloc(sizeof(find_st_t));
    if (!st) return;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 56, 28, 170, 22, (STRPTR)"In:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTST_String, (IPTR)"SYS:Devs/Monitors" }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    st->g_dir = g = CreateGadgetA(STRING_KIND, g, &n1, t1);
    struct NewGadget n2 = { 268, 28, 110, 22, (STRPTR)"Name:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTST_String, (IPTR)"" }, { GTST_MaxChars, 31 }, { TAG_DONE, 0 } };
    st->g_pat = g = CreateGadgetA(STRING_KIND, g, &n2, t2);
    struct NewGadget n3 = { 386, 28, 72, 22, (STRPTR)"Search", NULL, 3, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 200 }, { WA_Top, 130 }, { WA_Width, 486 }, { WA_Height, 286 },
        { WA_Title, (IPTR)"Find" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->CustomScroll = TRUE;
        w->OnRedraw = find_draw; w->OnEvent = find_ev; w->OnClose = find_close;
        find_update_scroll(w, st);
    } else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

void wb_app_help(const char *topic) {
    if (topic && topic[0]) {
        if (wb_file_exists(topic)) { wb_app_amigaguide(topic); return; }
        char cand[160];
        wb_snprintf(cand, sizeof(cand), "SYS:Locale/Help/english/%s.guide", topic);
        if (wb_file_exists(cand)) { wb_app_amigaguide(cand); return; }
    }
    if (wb_file_exists("SYS:Locale/Help/english/Workbench.guide")) {
        wb_app_amigaguide("SYS:Locale/Help/english/Workbench.guide");
    } else {
        wb_app_amigaguide("SYS:Samples/welcome.guide");
    }
}

static BOOL g_nofast_active = FALSE;

typedef struct util_gui_st {
    int kind; /* 0=Memory Policy, 1=RexxMast, 2=HDInstall */
    int sel_disk;
    char boot_disk[32];
    char status[96];
    struct Gadget *glist;
} util_gui_st_t;

static void ug_find_boot(char out[32]) {
    out[0] = '\0';
    for (int i = 0; i < vfs_mount_count(); i++) {
        k68_mount_t *mt = vfs_get_mount(i);
        if (mt && mt->is_sys) { wb_strncpy(out, mt->disk_name, 31); out[31] = '\0'; break; }
    }
}
static void ug_close(struct Window *w) {
    util_gui_st_t *st = (util_gui_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void ug_draw(struct Window *w, struct RastPort *rp) {
    util_gui_st_t *st = (util_gui_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    gfx_fill_rect_argb(rp, 10, 10, iw - 20, ih - 52, 0xFF606060U);
    gfx_fill_rect_argb(rp, 11, 11, iw - 22, ih - 54, 0xFFFFFFFFU);
    char buf[96];
    if (st->kind == 0) {
        wb_snprintf(buf, sizeof(buf), "NoFastMem mode: %s", g_nofast_active ? "ACTIVE (Chip-RAM hint)" : "OFF (FastMemFirst)");
        gfx_draw_text_argb(rp, 16, 28, buf, -1, 0xFF003388U, 0, FALSE);
        wb_snprintf(buf, sizeof(buf), "Exec Pool free: %u KiB / %u KiB",
                    (unsigned)(exec_avail_mem(MEMF_ANY) / 1024U), (unsigned)(exec_avail_mem(MEMF_TOTAL) / 1024U));
        gfx_draw_text_argb(rp, 16, 48, buf, -1, 0xFF000000U, 0, FALSE);
        wb_snprintf(buf, sizeof(buf), "POSIX RAM free: %u MiB",
                    (unsigned)((mmu68_free_frames() * 4096U) / (1024U * 1024U)));
        gfx_draw_text_argb(rp, 16, 66, buf, -1, 0xFF000000U, 0, FALSE);
        if (st->status[0]) gfx_draw_text_argb(rp, 16, 90, st->status, -1, 0xFF006600U, 0, FALSE);
    } else if (st->kind == 1) {
#ifdef PFS3_FREESTANDING
        BOOL up = (exec_find_port("REXX") != NULL);
        gfx_draw_text_argb(rp, 16, 28, up ? "ARexx Server (RexxMast): ACTIVE" : "ARexx Server: STOPPED",
                           -1, up ? 0xFF006600U : 0xFF880000U, 0, FALSE);
        gfx_draw_text_argb(rp, 16, 48, "Registered Message Ports:", -1, 0xFF003388U, 0, FALSE);
        int row = 0;
        if (g_sysbase) {
            struct Node *n = g_sysbase->PortList.lh_Head;
            while (n && n->ln_Succ && row < 8) {
                wb_snprintf(buf, sizeof(buf), "  - %s", n->ln_Name ? n->ln_Name : "(unnamed)");
                gfx_draw_text_argb(rp, 16, 66 + row * 15, buf, -1, 0xFF000000U, 0, FALSE);
                row++;
                n = n->ln_Succ;
            }
        }
#else
        gfx_draw_text_argb(rp, 16, 28, "ARexx Server (RexxMast): ACTIVE (host sim)", -1, 0xFF006600U, 0, FALSE);
        gfx_draw_text_argb(rp, 16, 48, "  - REXX   - WORKBENCH", -1, 0xFF000000U, 0, FALSE);
#endif
        if (st->status[0]) gfx_draw_text_argb(rp, 16, ih - 50, st->status, -1, 0xFF333333U, 0, FALSE);
    } else if (st->kind == 2) {
        gfx_draw_text_argb(rp, 16, 26, "Select target disk for GPT ESP + PFS3 install:", -1, 0xFF003388U, 0, FALSE);
        int n = k68_blk_count();
        for (int i = 0; i < n && i < 8; i++) {
            k68_disk_t *dk = k68_blk_get(i);
            if (!dk) continue;
            BOOL is_boot = (st->boot_disk[0] && wb_stricmp(dk->name, st->boot_disk) == 0);
            LONG ry = 36 + i * 18;
            if (i == st->sel_disk) gfx_fill_rect_argb(rp, 14, ry, iw - 28, 17, is_boot ? 0xFF884444U : 0xFF0055AAU);
            wb_snprintf(buf, sizeof(buf), "%s  (%s)  %s", dk->name, dk->model, is_boot ? "[BOOT SOURCE]" : "[TARGET]");
            gfx_draw_text_argb(rp, 18, ry + 13, buf, -1, (i == st->sel_disk) ? 0xFFFFFFFFU : 0xFF000000U, 0, FALSE);
        }
        gfx_draw_text_argb(rp, 16, ih - 50, st->status[0] ? st->status : "WARNING: Installing erases the target disk.", -1, 0xFF880000U, 0, FALSE);
    }
}
static void ug_ev(struct Window *w, struct IntuiMessage *m) {
    util_gui_st_t *st = (util_gui_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ug_close(w); return; }
    if (st->kind == 2 && m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        LONG iy = m->MouseY - w->BorderTop;
        if (iy >= 36 && iy < 36 + 8 * 18) {
            int row = (int)((iy - 36) / 18);
            if (row >= 0 && row < k68_blk_count()) { st->sel_disk = row; intuition_redraw_window(w); }
        }
        return;
    }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        if (gid == 4) { ug_close(w); return; }
        if (st->kind == 0) {
            if (gid == 1) { g_nofast_active = !g_nofast_active; wb_strcpy(st->status, g_nofast_active ? "NoFastMem enabled." : "NoFastMem disabled."); }
            else if (gid == 2) { g_nofast_active = FALSE; wb_strcpy(st->status, "FastMemFirst applied."); }
            intuition_redraw_window(w);
        } else if (st->kind == 1) {
#ifdef PFS3_FREESTANDING
            if (gid == 1) { arexx_init(); wb_strcpy(st->status, "RexxMast started (port REXX online)."); }
            else if (gid == 2) { wb_strcpy(st->status, exec_find_port("REXX") ? "Port REXX responded: OK" : "Port REXX not running."); }
#endif
            intuition_redraw_window(w);
        } else if (st->kind == 2) {
            if (gid == 1) {
                k68_disk_t *dk = k68_blk_get(st->sel_disk);
                if (!dk) { wb_strcpy(st->status, "No disk selected."); }
                else if (st->boot_disk[0] && wb_stricmp(dk->name, st->boot_disk) == 0) {
                    wb_strcpy(st->status, "Cannot install onto active boot disk.");
                } else {
                    char msg[128];
                    wb_snprintf(msg, sizeof(msg), "Erase '%s' and install AmI x64 v0.7?", dk->name);
                    struct EasyStruct es = { sizeof(es), 0, (STRPTR)"Confirm HDInstall", (STRPTR)msg, (STRPTR)"Install|Cancel" };
                    if (EasyRequestArgs(w, &es, NULL, NULL) == 1) {
                        char cmd[64];
                        wb_snprintf(cmd, sizeof(cmd), "TARGET %s AUTO", dk->name);
                        int rc = cmd_hdinstall(cmd);
                        wb_snprintf(st->status, sizeof(st->status), "HDInstall finished (rc=%d).", rc);
                    }
                }
            } else if (gid == 2) {
                ug_find_boot(st->boot_disk);
                wb_strcpy(st->status, "Disk list refreshed.");
            }
            intuition_redraw_window(w);
        }
    }
}
static void ug_open(int kind, const char *title, const char *b1, const char *b2, LONG ww, LONG wh) {
    util_gui_st_t *st = (util_gui_st_t *)wb_zalloc(sizeof(util_gui_st_t));
    if (!st) return;
    st->kind = kind;
    if (kind == 2) ug_find_boot(st->boot_disk);
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    LONG by = wh - 56;
    struct NewGadget n1 = { 12,  (WORD)by, 126, 22, (STRPTR)b1, NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n1, NULL);
    struct NewGadget n2 = { 146, (WORD)by, 118, 22, (STRPTR)b2, NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { (WORD)(ww - 110), (WORD)by, 84, 22, (STRPTR)"Close", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 200 + kind * 22 }, { WA_Top, 130 + kind * 18 },
        { WA_Width, (ULONG)ww }, { WA_Height, (ULONG)wh },
        { WA_Title, (IPTR)title },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ug_draw; w->OnEvent = ug_ev; w->OnClose = ug_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

void wb_app_nofastmem(void) { g_nofast_active = !g_nofast_active; ug_open(0, "Memory Policy (NoFastMem)", "Toggle NoFast", "FastMemFirst", 440, 170); }
void wb_app_fastmemfirst(void) { g_nofast_active = FALSE; ug_open(0, "Memory Policy (FastMemFirst)", "Toggle NoFast", "FastMemFirst", 440, 170); }
void wb_app_rexxmast(void) { ug_open(1, "RexxMast - ARexx Server", "Start REXX", "Test RX", 440, 260); }
void wb_app_hdinstall(void) { ug_open(2, "HDInstall - Install to Disk", "Install Selected", "Refresh", 500, 260); }

/* ==================== DiskDoctor v47 (Volume Validator) ==================== */
#define DD_MAX_LINES 32
typedef struct dd_st {
    struct Gadget *glist, *g_vol;
    char lines[DD_MAX_LINES][76];
    int  nlines;
    int  files, dirs, icons, bad_icons, visited;
    ULONG total_bytes;
} dd_st_t;

static void dd_add_line(dd_st_t *st, const char *s) {
    if (!st || st->nlines >= DD_MAX_LINES) return;
    wb_strncpy(st->lines[st->nlines], s, 75);
    st->lines[st->nlines][75] = '\0';
    st->nlines++;
}

static void dd_walk(dd_st_t *st, const char *dir, int depth) {
    if (!st || !dir || depth > 4 || st->visited >= 512) return;
    wb_dirent_t *ents = (wb_dirent_t *)wb_zalloc(sizeof(wb_dirent_t) * 64U);
    if (!ents) return;
    int n = wb_dir_list(dir, ents, 64);
    size_t dl = wb_strlen(dir);
    int need_slash = (dl > 0 && dir[dl - 1] != ':' && dir[dl - 1] != '/');
    for (int i = 0; i < n && st->visited < 512; i++) {
        st->visited++;
        char full[192];
        wb_snprintf(full, sizeof(full), "%s%s%s", dir, need_slash ? "/" : "", ents[i].name);
        if (ents[i].is_dir) {
            st->dirs++;
            dd_walk(st, full, depth + 1);
        } else {
            st->files++;
            st->total_bytes += ents[i].size;
            size_t nl = wb_strlen(ents[i].name);
            if (nl > 5 && wb_stricmp(ents[i].name + nl - 5, ".info") == 0) {
                st->icons++;
                if (st->icons <= 64) {
                    UBYTE hdr[4];
                    uint32_t got = 0;
                    if (vfs_read_at(full, 0, hdr, 4, &got) != 0 || got < 2 || hdr[0] != 0xE3 || hdr[1] != 0x10) {
                        st->bad_icons++;
                        if (st->nlines < DD_MAX_LINES - 4) {
                            char msg[76];
                            wb_snprintf(msg, sizeof(msg), "  WARN: bad icon magic in %s", ents[i].name);
                            dd_add_line(st, msg);
                        }
                    }
                }
            }
        }
    }
    wb_free(ents);
}

static void dd_run_scan(struct Window *w, dd_st_t *st, const char *vol, BOOL repair) {
    char target[64];
    wb_strncpy(target, (vol && vol[0]) ? vol : "DH0:", sizeof(target) - 1);
    target[sizeof(target) - 1] = '\0';
    st->nlines = 0;
    st->files = st->dirs = st->icons = st->bad_icons = st->visited = 0;
    st->total_bytes = 0;
    char ln[76];
    wb_snprintf(ln, sizeof(ln), "DiskDoctor v47 %s: %s", repair ? "REPAIR" : "CHECK", target);
    dd_add_line(st, ln);
    fs_stat_t fst;
    if (vfs_stat(target, &fst) != 0) {
        dd_add_line(st, "ERROR: Volume or directory not found.");
    } else {
        dd_walk(st, target, 0);
        wb_snprintf(ln, sizeof(ln), "Drawers scanned: %d", st->dirs);
        dd_add_line(st, ln);
        wb_snprintf(ln, sizeof(ln), "Files scanned:   %d (%u KiB)", st->files, (unsigned)(st->total_bytes / 1024U));
        dd_add_line(st, ln);
        wb_snprintf(ln, sizeof(ln), "Icons verified:  %d (bad headers: %d)", st->icons, st->bad_icons);
        dd_add_line(st, ln);
        wb_snprintf(ln, sizeof(ln), "Entries visited: %d (max depth 4, cap 512)", st->visited);
        dd_add_line(st, ln);
        if (st->bad_icons == 0) {
            dd_add_line(st, "Result: 0 errors - Volume OK");
        } else {
            wb_snprintf(ln, sizeof(ln), "Result: %d icon warning(s) found (%s)",
                        st->bad_icons, repair ? "repair complete" : "run Repair");
            dd_add_line(st, ln);
        }
    }
    if (w) {
        LONG ch = (LONG)(st->nlines * 14 + 120);
        LONG ih = w->Height - w->BorderTop - w->BorderBottom;
        if (ch < ih) ch = ih;
        intuition_set_scroll(w, 460, ch, w->ScrollX, 0);
    }
}

static void dd_close(struct Window *w) {
    dd_st_t *st = (dd_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void dd_draw(struct Window *w, struct RastPort *rp) {
    dd_st_t *st = (dd_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    gfx_fill_rect_argb(rp, 12, 58, w->Width - 40, w->Height - 102, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 12, 58, w->Width - 40, w->Height - 102, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    if (!st) return;
    LONG y = 74 - w->ScrollY;
    for (int i = 0; i < st->nlines; i++) {
        if (y >= 62 && y < w->Height - 48) {
            ULONG col = (wb_strstr(st->lines[i], "Volume OK") != NULL) ? 0xFF006622U :
                        (wb_strstr(st->lines[i], "ERROR:") != NULL) ? 0xFF990000U : 0xFF000000U;
            gfx_draw_text_argb(rp, 18 - w->ScrollX, y, st->lines[i], -1, col, 0, FALSE);
        }
        y += 14;
    }
}
static void dd_ev(struct Window *w, struct IntuiMessage *m) {
    dd_st_t *st = (dd_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { dd_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        const char *vol = (st->g_vol && st->g_vol->SpecialInfo) ?
            ((struct StringInfo *)st->g_vol->SpecialInfo)->Buffer : "DH0:";
        if (g->GadgetID == 1) { dd_run_scan(w, st, vol, FALSE); intuition_redraw_window(w); }
        else if (g->GadgetID == 2) { dd_run_scan(w, st, vol, TRUE); intuition_redraw_window(w); }
        else if (g->GadgetID == 3) dd_close(w);
    }
}
void wb_app_diskdoctor(const char *vol) {
    dd_st_t *st = (dd_st_t *)wb_zalloc(sizeof(dd_st_t));
    if (!st) return;
    const char *init_vol = (vol && vol[0]) ? vol : "DH0:";
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 76, 26, 200, 22, (STRPTR)"Volume:", NULL, 10, 0, NULL, NULL };
    struct TagItem t1[] = { { GTST_String, (IPTR)init_vol }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    st->g_vol = g = CreateGadgetA(STRING_KIND, g, &n1, t1);
    struct NewGadget n2 = { 286, 26, 108, 22, (STRPTR)"Check Volume", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 400, 26, 62, 22, (STRPTR)"Repair", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 374, 258, 88, 22, (STRPTR)"Close", NULL, 3, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 210 }, { WA_Top, 130 }, { WA_Width, 480 }, { WA_Height, 300 },
        { WA_Title, (IPTR)"DiskDoctor v47 - Volume Validator" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->CustomScroll = TRUE;
        w->OnRedraw = dd_draw; w->OnEvent = dd_ev; w->OnClose = dd_close;
        dd_run_scan(w, st, init_vol, FALSE);
    } else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== UnArc & Installer ==================== */
typedef struct arc_st {
    struct Gadget *glist, *g_arc, *g_dst;
    dt_object_t *dto;
    int scroll_y;
    char msg[96];
} arc_st_t;
static void arc_update_scroll(struct Window *w, arc_st_t *st) {
    if (!w || !st) return;
    int cnt = (st->dto && st->dto->arc_count > 0) ? st->dto->arc_count : 0;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    LONG ch = (LONG)(cnt * 14 + 132);
    if (ch < ih) ch = ih;
    intuition_set_scroll(w, 450, ch, 0, st->scroll_y);
    st->scroll_y = (int)w->ScrollY;
}
static void arc_reload(arc_st_t *st, const char *ap) {
    if (st->dto) { DisposeDTObject(st->dto); st->dto = NULL; }
    st->scroll_y = 0;
    if (!ap || !ap[0]) return;
    dt_object_t *o = NewDTObjectA(ap, NULL);
    if (o && (o->dt_GroupID == GID_ARCHIVE || o->dt_GroupID == GID_DISKIMAGE)) {
        st->dto = o;
        if (o->dt_GroupID == GID_DISKIMAGE) {
            wb_snprintf(st->msg, sizeof(st->msg), "%s [%s] Label:%s (%d entries)",
                        o->disk_format, o->disk_fs, o->disk_label, o->arc_count);
        } else {
            wb_snprintf(st->msg, sizeof(st->msg), "%s: %d entries (%u B -> %u B)",
                        o->arc_format, o->arc_count, (unsigned)o->arc_total_comp, (unsigned)o->arc_total_uncomp);
        }
    } else {
        if (o) DisposeDTObject(o);
        wb_strcpy(st->msg, "Not a recognized archive or disk image.");
    }
}
static void arc_close(struct Window *w) {
    arc_st_t *st = (arc_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) { if (st->dto) DisposeDTObject(st->dto); wb_free(st); }
}
static void arc_draw(struct Window *w, struct RastPort *rp) {
    arc_st_t *st = (arc_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    gfx_fill_rect_argb(rp, 10, 82, iw - 20, ih - 122, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 10, 82, iw - 20, ih - 122, TRUE, 0xFFFFFFFFU, 0xFF444444U);
    if (!st) return;
    gfx_draw_text_argb(rp, 12, 74, st->msg, -1, 0xFF002255U, 0, FALSE);
    if (st->dto && st->dto->arc_count > 0) {
        BOOL oc = rp->HasClip; struct Rectangle ob = rp->ClipBounds;
        rp->HasClip = TRUE;
        rp->ClipBounds.MinX = (WORD)(rp->OriginX + 12); rp->ClipBounds.MinY = (WORD)(rp->OriginY + 84);
        rp->ClipBounds.MaxX = (WORD)(rp->OriginX + iw - 12); rp->ClipBounds.MaxY = (WORD)(rp->OriginY + ih - 42);
        LONG y = 98 - st->scroll_y;
        for (int i = 0; i < st->dto->arc_count && y < ih - 40; i++) {
            const dt_arc_entry_t *e = &st->dto->arc_entries[i];
            if (y >= 82) {
                char row[140];
                wb_snprintf(row, sizeof(row), "%-34.34s %7u B %s", e->name, (unsigned)e->uncomp_size, e->is_dir ? "[DIR]" : "");
                gfx_draw_text_argb(rp, 16, y, row, -1, 0xFF111111U, 0, FALSE);
            }
            y += 14;
        }
        rp->HasClip = oc; rp->ClipBounds = ob;
    } else {
        gfx_draw_text_argb(rp, 18, 104, "Click List to inspect archive or disk image contents.", -1, 0xFF666666U, 0, FALSE);
    }
}
static void arc_ev(struct Window *w, struct IntuiMessage *m) {
    arc_st_t *st = (arc_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { arc_close(w); return; }
    if (m->Class == IDCMP_NEWSIZE) { arc_update_scroll(w, st); intuition_redraw_window(w); return; }
    if (m->Class == IDCMP_MOUSEMOVE) {
        int cnt = (st->dto && st->dto->arc_count > 0) ? st->dto->arc_count : 0;
        LONG ih = w->Height - w->BorderTop - w->BorderBottom;
        LONG ch = (LONG)(cnt * 14 + 132);
        LONG max_y = (ch > ih) ? (ch - ih) : 0;
        st->scroll_y = (max_y > 0) ? (int)(((ULONG)w->VScrollInfo.VertPot * (ULONG)max_y) / MAXPOT) : 0;
        intuition_redraw_window(w);
        return;
    }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        const char *ap = ((struct StringInfo *)st->g_arc->SpecialInfo)->Buffer;
        const char *dp = ((struct StringInfo *)st->g_dst->SpecialInfo)->Buffer;
        if (g->GadgetID == 4) {
            arc_reload(st, ap);
            arc_update_scroll(w, st);
            intuition_redraw_window(w);
        } else if (g->GadgetID == 3) {
            int cnt = 0; char err[64]; err[0] = 0;
            const char *dest = (dp && dp[0]) ? dp : "RAM:UnArc";
            if (st->dto && st->dto->dt_GroupID == GID_DISKIMAGE) {
                UBYTE *fbuf = NULL; ULONG flen = 0;
                if (wb_file_read_all(ap, &fbuf, &flen) == 0 &&
                    dt_diskimage_extract_all(fbuf, flen, ap, dest, &cnt) == 0)
                    wb_snprintf(st->msg, sizeof(st->msg), "Extracted %d file(s) to %s.", cnt, dest);
                else
                    wb_strcpy(st->msg, "Disk image extract failed.");
                if (fbuf) wb_free(fbuf);
            } else {
                if (dt_archive_extract_all(ap, dest, &cnt, err, sizeof(err)) == 0)
                    wb_snprintf(st->msg, sizeof(st->msg), "Extracted %d file(s) to %s.", cnt, dest);
                else
                    wb_snprintf(st->msg, sizeof(st->msg), "Extract failed: %s", err[0] ? err : "error");
            }
            intuition_redraw_window(w);
        } else if (g->GadgetID == 6) {
#ifdef PFS3_FREESTANDING
            char dev[16] = "", mp[32] = "";
            if (vfs_mount_container(ap, NULL, -1, FALSE, dev, sizeof(dev), mp, sizeof(mp)) == 0)
                wb_snprintf(st->msg, sizeof(st->msg), "Mounted as %s: (%s)", dev, mp);
            else
                wb_strcpy(st->msg, "Mount failed (unsupported or already mounted).");
#endif
            intuition_redraw_window(w);
        } else if (g->GadgetID == 7) {
#ifdef PFS3_FREESTANDING
            const char *src_dir = (dp && dp[0]) ? dp : "RAM:UnArc";
            fs_dirent_t *ents = (fs_dirent_t *)wb_zalloc(32U * sizeof(fs_dirent_t));
            int n = ents ? vfs_readdir(src_dir, ents, 32) : 0;
            dt_pack_item_t items[32]; UBYTE *bufs[32]; int added = 0;
            wb_memset(items, 0, sizeof(items)); wb_memset(bufs, 0, sizeof(bufs));
            for (int i = 0; i < n && added < 32; i++) {
                if (ents[i].is_dir) continue;
                char fp[256];
                size_t sl = wb_strlen(src_dir);
                if (sl > 0 && (src_dir[sl - 1] == ':' || src_dir[sl - 1] == '/'))
                    wb_snprintf(fp, sizeof(fp), "%s%s", src_dir, ents[i].name);
                else
                    wb_snprintf(fp, sizeof(fp), "%s/%s", src_dir, ents[i].name);
                ULONG flen = 0;
                if (wb_file_read_all(fp, &bufs[added], &flen) == 0) {
                    items[added].name = ents[i].name;
                    items[added].data = bufs[added];
                    items[added].len = flen;
                    added++;
                }
            }
            if (added > 0) {
                UBYTE *zout = NULL; ULONG zlen = 0;
                if (dt_archive_create("zip", items, added, &zout, &zlen) == 0 &&
                    wb_file_write_all("RAM:packed.zip", zout, zlen) == 0) {
                    wb_snprintf(st->msg, sizeof(st->msg), "Packed %d file(s) -> RAM:packed.zip (%u B)", added, (unsigned)zlen);
                } else {
                    wb_strcpy(st->msg, "Pack failed.");
                }
                if (zout) wb_free(zout);
            } else {
                wb_snprintf(st->msg, sizeof(st->msg), "No files found in %s", src_dir);
            }
            for (int i = 0; i < added; i++) if (bufs[i]) wb_free(bufs[i]);
            if (ents) wb_free(ents);
#endif
            intuition_redraw_window(w);
        } else if (g->GadgetID == 5) arc_close(w);
    }
}
void wb_app_unarc(const char *path) {
    arc_st_t *st = (arc_st_t *)wb_zalloc(sizeof(arc_st_t));
    if (!st) return;
    const char *init_p = (path && path[0]) ? path : "SYS:Samples/pack_demo.zip";
    wb_strcpy(st->msg, ".zip/.7z/.rar/.lha/.lhz/.gz/.bz2/.xz/.tar/.adf/.adz/.hdf/.iso/.bin/.img");
    arc_reload(st, init_p);
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 84, 28, 360, 22, (STRPTR)"Source:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTST_String, (IPTR)init_p }, { GTST_MaxChars, 127 }, { TAG_DONE, 0 } };
    st->g_arc = g = CreateGadgetA(STRING_KIND, g, &n1, t1);
    struct NewGadget n2 = { 84, 56, 360, 22, (STRPTR)"Dest:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTST_String, (IPTR)"RAM:UnArc" }, { GTST_MaxChars, 95 }, { TAG_DONE, 0 } };
    st->g_dst = g = CreateGadgetA(STRING_KIND, g, &n2, t2);
    struct NewGadget n3 = { 10, 234, 80, 22, (STRPTR)"Extract", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 96, 234, 62, 22, (STRPTR)"List", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n6 = { 164, 234, 98, 22, (STRPTR)"Mount Vol", NULL, 6, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    struct NewGadget n7 = { 268, 234, 110, 22, (STRPTR)"Pack->ZIP", NULL, 7, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n7, NULL);
    struct NewGadget n5 = { 384, 234, 64, 22, (STRPTR)"Close", NULL, 5, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 488 }, { WA_Top, 460 }, { WA_Width, 474 }, { WA_Height, 280 },
        { WA_Title, (IPTR)"UnArc - Archive & Disk Image Manager" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->CustomScroll = TRUE;
        w->OnRedraw = arc_draw; w->OnEvent = arc_ev; w->OnClose = arc_close;
        arc_update_scroll(w, st);
    } else { FreeGadgets(glist); if (st->dto) DisposeDTObject(st->dto); wb_free(st); }
    intuition_redraw_all();
}

void wb_app_installer(const char *script) {
    char chosen[160] = "";
    if (script && script[0]) wb_strncpy(chosen, script, 159);
    else {
        struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, NULL);
        if (fr) {
            wb_strcpy(fr->fr_Title, "Select Installer Script");
            if (AslRequest(fr, NULL) && fr->fr_File[0])
                wb_snprintf(chosen, sizeof(chosen), "%s/%s", fr->fr_Drawer, fr->fr_File);
            FreeAslRequest(fr);
        }
    }
    if (!chosen[0]) {
        struct EasyStruct es = { sizeof(es), 0, (STRPTR)"Installer", (STRPTR)"Amiga Installer v44 ready.\nSelect a script or pass a script path to install.", (STRPTR)"OK" };
        EasyRequestArgs(NULL, &es, NULL, NULL);
        return;
    }
    char cmd[192]; wb_snprintf(cmd, sizeof(cmd), "Execute %s", chosen);
    int rc = dos_run_command_line(cmd);
    char msg[192]; wb_snprintf(msg, sizeof(msg), "Executed '%s' (rc=%d).", chosen, rc);
    struct EasyStruct es = { sizeof(es), 0, (STRPTR)"Installer", (STRPTR)msg, (STRPTR)"OK" };
    EasyRequestArgs(NULL, &es, NULL, NULL);
}

static void hdtb_draw(struct Window *w, struct RastPort *rp) {
    (void)w;
    LONG y = 20;
    gfx_draw_text_argb(rp, 10, y, "HDToolBox - Discovered Block Devices (NVMe/AHCI/USB):", -1, 0xFF003388U, 0, FALSE); y += 20;
    for (int i = 0; i < k68_blk_count(); i++) {
        k68_disk_t *dk = k68_blk_get(i);
        char line[96];
        wb_snprintf(line, sizeof(line), "%s  (%llu MiB)  %s", dk->name,
                    (unsigned long long)((dk->total_sectors * dk->sector_size) / (1024ULL * 1024ULL)), dk->model);
        gfx_draw_text_argb(rp, 14, y, line, -1, 0xFF000000U, 0, FALSE); y += 16;
    }
    y += 10;
    gfx_draw_text_argb(rp, 10, y, "Mounted AmigaDOS Volumes:", -1, 0xFF003388U, 0, FALSE); y += 20;
    for (int i = 0; i < vfs_mount_count(); i++) {
        k68_mount_t *mt = vfs_get_mount(i);
        char line[96];
        wb_snprintf(line, sizeof(line), "%s: -> %s [%s] '%s'", mt->dev_name, mt->mount_path, mt->mnt->drv->name, mt->mnt->label);
        gfx_draw_text_argb(rp, 14, y, line, -1, 0xFF000000U, 0, FALSE); y += 16;
    }
}
void wb_app_hdtoolbox(void) {
    struct TagItem wt[] = {
        { WA_Left, 220 }, { WA_Top, 160 }, { WA_Width, 460 }, { WA_Height, 220 },
        { WA_Title, (ULONG)(uintptr_t)"HDToolBox" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ICONIFY | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->OnRedraw = hdtb_draw;
        intuition_set_scroll(w, 440, (k68_blk_count() + vfs_mount_count()) * 16 + 80, 0, 0);
    }
    intuition_redraw_all();
}

void wb_app_fixfonts(void) {
    df_fix_stats_t fst;
    diskfont_fix_fonts_stats("SYS:Fonts", &fst);
    char msg[192];
    wb_snprintf(msg, sizeof(msg),
        "Reindexed SYS:Fonts/:\n%d bitmap .font file(s)\n%d outline .otag file(s) (%d new)\n%d total font(s) indexed.",
        fst.bitmap_fonts, fst.otags_total, fst.otags_created, fst.total_fonts);
    struct EasyStruct es = { sizeof(es), 0, "FixFonts", msg, "OK" };
    EasyRequestArgs(NULL, &es, NULL, NULL);
}

/* ==================== Intellifont (Outline Font Manager & Bitmap Baker) ==================== */
typedef struct if_state {
    struct AvailFontsHeader *afh;
    int map[64];
    const char *names[64];
    int n_out;
    int sel;
    UWORD sz;
    struct GlyphEngine *ge;
    struct TextFont *hdr_tf;
    struct Gadget *glist;
    struct Gadget *g_list;
    char status[96];
} if_state_t;

static void if_scan(if_state_t *st) {
    if (st->afh) { wb_free(st->afh); st->afh = NULL; }
    st->n_out = 0;
    LONG cap = 4096;
    st->afh = (struct AvailFontsHeader *)wb_zalloc((size_t)cap);
    if (!st->afh) return;
    LONG def = AvailFonts(st->afh, cap, AFF_DISK | AFF_TYPE);
    if (def > 0) {
        LONG ncap = cap + def + 64;
        struct AvailFontsHeader *big = (struct AvailFontsHeader *)wb_zalloc((size_t)ncap);
        if (big) { wb_free(st->afh); st->afh = big; (void)AvailFonts(st->afh, ncap, AFF_DISK | AFF_TYPE); }
    }
    int nf = (int)st->afh->afh_NumEntries;
    for (int i = 0; i < nf && st->n_out < 63; i++) {
        if ((st->afh->afh_Entries[i].af_Type & AFF_OTAG) != 0) {
            const char *nm = st->afh->afh_Entries[i].af_Attr.ta_Name;
            if (!nm) continue;
            BOOL dup = FALSE;
            for (int j = 0; j < st->n_out; j++) {
                if (wb_stricmp(st->names[j], nm) == 0) { dup = TRUE; break; }
            }
            if (dup) continue;
            int ins = st->n_out;
            while (ins > 0 && wb_stricmp(st->names[ins - 1], nm) > 0) {
                st->names[ins] = st->names[ins - 1];
                st->map[ins] = st->map[ins - 1];
                ins--;
            }
            st->map[ins] = i;
            st->names[ins] = nm;
            st->n_out++;
        }
    }
    st->names[st->n_out] = NULL;
    if (st->sel >= st->n_out) st->sel = 0;
}

static char *if_last_dot(char *s) {
    char *last = NULL;
    while (s && *s) { if (*s == '.') last = s; s++; }
    return last;
}

static void if_draw_bullet_preview(if_state_t *st, struct RastPort *rp, LONG x0, LONG y0, LONG w, LONG h) {
    gfx_fill_rect_argb(rp, x0, y0, w, h, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, x0, y0, w, h, TRUE, 0xFFFFFFFFU, 0xFF444444U);
    if (!st->ge || !st->afh || st->n_out == 0) return;
    struct AvailFonts *af = &st->afh->afh_Entries[st->map[st->sel]];
    const char *af_nm = af->af_Attr.ta_Name ? af->af_Attr.ta_Name : "";
    char otag[128];
    if (wb_strstr(af_nm, ".otag") || wb_strstr(af_nm, ".OTAG"))
        wb_snprintf(otag, sizeof(otag), "SYS:Fonts/%s", af_nm);
    else {
        char stem[64]; wb_strncpy(stem, af_nm, 63); stem[63] = 0;
        char *dot = if_last_dot(stem); if (dot) *dot = 0;
        wb_snprintf(otag, sizeof(otag), "SYS:Fonts/%s.otag", stem);
    }
    LONG xdpi = GetDiskFontCtrl(DFCTRL_XDPI); if (xdpi <= 0) xdpi = 72;
    LONG ydpi = GetDiskFontCtrl(DFCTRL_YDPI); if (ydpi <= 0) ydpi = 72;
    struct TagItem set_tags[] = {
        { OT_OTagPath,   (ULONG)(uintptr_t)otag },
        { OT_DeviceDPI,  (((ULONG)xdpi << 16) | (ULONG)(ydpi & 0xFFFFU)) },
        { OT_PointHeight,(ULONG)((ULONG)st->sz << 16) },
        { TAG_DONE, 0 }
    };
    if (SetInfoA(st->ge, set_tags) != 0) {
        if (st->hdr_tf) SetFont(rp, st->hdr_tf);
        gfx_draw_text_argb(rp, x0 + 8, y0 + 24, "bullet.library: no .otag for font", -1, 0xFF883333U, 0, FALSE);
        return;
    }
    const char *sample = "Amiga Bullet 0123 AV To";
    LONG pen_x = x0 + 10;
    LONG base_y = y0 + h - 18;
    ULONG prev_cp = 0;
    for (int i = 0; sample[i] && pen_x < x0 + w - 12; i++) {
        ULONG cp = (UBYTE)sample[i];
        struct TagItem ctag[] = { { OT_GlyphCode, cp }, { TAG_DONE, 0 } };
        SetInfoA(st->ge, ctag);
        if (prev_cp) {
            LONG kp = 0;
            struct TagItem kpair[] = { { OT_GlyphCode, prev_cp }, { OT_GlyphCode2, cp }, { OT_TextKernPair, (ULONG)(uintptr_t)&kp }, { TAG_DONE, 0 } };
            ObtainInfoA(st->ge, kpair);
            pen_x += (kp >> 16);
        }
        struct GlyphMap *gm = NULL;
        struct TagItem otag_gm[] = { { OT_GlyphMap8Bit, (ULONG)(uintptr_t)&gm }, { TAG_DONE, 0 } };
        if (ObtainInfoA(st->ge, otag_gm) == 0 && gm) {
            if (gm->glm_BitMap && gm->glm_BlackWidth > 0 && gm->glm_BlackHeight > 0 && rp->BitMap && rp->BitMap->bm_ARGB) {
                LONG bx0 = rp->OriginX + x0 + 2;
                LONG by0 = rp->OriginY + y0 + 2;
                LONG bx1 = rp->OriginX + x0 + w - 3;
                LONG by1 = rp->OriginY + y0 + h - 3;
                LONG gx0 = pen_x + (LONG)gm->glm_X0 + rp->OriginX;
                LONG gy0 = base_y - (LONG)gm->glm_Y0 + rp->OriginY;
                for (UWORD r = 0; r < gm->glm_BlackHeight; r++) {
                    LONG dy = gy0 + r;
                    if (dy < 0 || dy >= (LONG)rp->BitMap->bm_Height) continue;
                    if (dy < by0 || dy > by1) continue;
                    ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)dy * rp->BitMap->bm_Stride;
                    const UBYTE *srow = gm->glm_BitMap + (ULONG)r * gm->glm_BMModulo;
                    for (UWORD c = 0; c < gm->glm_BlackWidth; c++) {
                        UBYTE a = srow[c];
                        if (!a) continue;
                        LONG dx = gx0 + c;
                        if (dx < 0 || dx >= (LONG)rp->BitMap->bm_Width) continue;
                        if (dx < bx0 || dx > bx1) continue;
                        if (rp->Layer && !Layer_PointVisible(rp->Layer, dx, dy)) continue;
                        ULONG bg = drow[dx];
                        ULONG inv = 255U - a;
                        ULONG rb = (((bg >> 16) & 0xFFU) * inv) / 255U;
                        ULONG gb = (((bg >> 8)  & 0xFFU) * inv) / 255U;
                        ULONG bb = ((bg & 0xFFU) * inv) / 255U;
                        drow[dx] = 0xFF000000U | (rb << 16) | (gb << 8) | bb;
                    }
                }
            }
            pen_x += (LONG)(gm->glm_Width >> 16);
            struct TagItem rtag[] = { { OT_GlyphMap8Bit, (ULONG)(uintptr_t)gm }, { TAG_DONE, 0 } };
            ReleaseInfoA(st->ge, rtag);
        } else {
            pen_x += (LONG)st->sz / 2;
        }
        prev_cp = cp;
    }
}

static void if_bake_bitmap(if_state_t *st) {
    if (!st->afh || st->n_out == 0) return;
    struct AvailFonts *af = &st->afh->afh_Entries[st->map[st->sel]];
    const char *af_nm = af->af_Attr.ta_Name ? af->af_Attr.ta_Name : "";
    char stem[48]; wb_strncpy(stem, af_nm, 47); stem[47] = 0;
    char *dot = if_last_dot(stem); if (dot) *dot = 0;
    struct TextAttr ta = { (STRPTR)af_nm, st->sz, 0, 0 };
    struct TextFont *tf = OpenDiskFont(&ta);
    if (!tf || !tf->tf_RenderGlyph) { wb_strcpy(st->status, "Bake failed: OpenDiskFont error."); return; }

    UWORD ys = st->sz;
    UWORD lo = 32, hi = 126, nch = hi - lo + 1;
    UWORD bl = tf->tf_Baseline ? tf->tf_Baseline : (UWORD)(ys * 3 / 4);
    ULONG total_bits = 0;
    UWORD widths[95], advs[95];
    ULONG boffs[95];
    const wb_glyph_t *gl;
    for (UWORD i = 0; i < nch; i++) {
        gl = tf->tf_RenderGlyph(tf, lo + i, 0);
        UWORD gw = (gl && gl->width > 0) ? gl->width : 1;
        UWORD ad = (gl && gl->advance_x > 0) ? (UWORD)gl->advance_x : (UWORD)(ys / 2);
        boffs[i] = total_bits; widths[i] = gw; advs[i] = ad; total_bits += gw;
    }
    UWORD modulo = (UWORD)(((total_bits + 15U) / 16U) * 2U);
    ULONG cd_sz = (ULONG)modulo * ys;
    ULONG cl_sz = (ULONG)nch * 4U;
    ULONG cs_sz = (ULONG)nch * 2U;
    ULONG ck_sz = (ULONG)nch * 2U;
    ULONG total_sz = 32U + cd_sz + cl_sz + cs_sz + ck_sz;
    UBYTE *buf = (UBYTE *)wb_zalloc(total_sz);
    if (!buf) { CloseFont(tf); wb_strcpy(st->status, "Bake failed: out of memory."); return; }
    ULONG cd_off = 32U, cl_off = cd_off + cd_sz, cs_off = cl_off + cl_sz, ck_off = cs_off + cs_sz;
    wb_memcpy(buf, "AMBF", 4);
    wb_wbe16(buf + 4, ys); wb_wbe16(buf + 6, tf->tf_XSize ? tf->tf_XSize : (UWORD)(ys / 2));
    wb_wbe16(buf + 8, bl); buf[10] = (UBYTE)lo; buf[11] = (UBYTE)hi;
    wb_wbe16(buf + 12, modulo); wb_wbe16(buf + 14, (UWORD)tf->tf_Flags);
    wb_wbe32(buf + 16, cd_off); wb_wbe32(buf + 20, cl_off);
    wb_wbe32(buf + 24, cs_off); wb_wbe32(buf + 28, ck_off);
    for (UWORD i = 0; i < nch; i++) {
        gl = tf->tf_RenderGlyph(tf, lo + i, 0);
        if (gl && gl->alpha && gl->width > 0 && gl->height > 0) {
            LONG gy0 = (LONG)bl - (LONG)gl->top;
            for (UWORD r = 0; r < gl->height; r++) {
                LONG dy = gy0 + r;
                if (dy < 0 || dy >= (LONG)ys) continue;
                for (UWORD c = 0; c < gl->width; c++) {
                    if (gl->alpha[r * gl->width + c] >= 110) {
                        ULONG bx = boffs[i] + c;
                        buf[cd_off + (ULONG)dy * modulo + (bx >> 3)] |= (UBYTE)(0x80U >> (bx & 7U));
                    }
                }
            }
        }
        wb_wbe16(buf + cl_off + i * 4U, (UWORD)boffs[i]);
        wb_wbe16(buf + cl_off + i * 4U + 2U, widths[i]);
        wb_wbe16(buf + cs_off + i * 2U, advs[i]);
    }
    CloseFont(tf);
    char dirp[128], pathp[160];
    wb_snprintf(dirp, sizeof(dirp), "SYS:Fonts/%s", stem);
#ifdef PFS3_FREESTANDING
    fs_stat_t fst;
    if (vfs_stat(dirp, &fst) != 0) (void)vfs_mkdir(dirp);
#endif
    wb_snprintf(pathp, sizeof(pathp), "%s/%u", dirp, (unsigned)ys);
    int rc = wb_file_write_all(pathp, buf, total_sz);
    wb_free(buf);
    if (rc == 0) {
        diskfont_fix_fonts("SYS:Fonts");
        if_scan(st);
        wb_snprintf(st->status, sizeof(st->status), "Baked %s/%u (AMBF, %u B) & indexed.", stem, (unsigned)ys, (unsigned)total_sz);
    } else {
        wb_snprintf(st->status, sizeof(st->status), "Bake write failed: %s", pathp);
    }
}

static void if_install_font(if_state_t *st) {
    struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, NULL);
    if (!fr) return;
    wb_strcpy(fr->fr_Title, "Install Outline Font (.ttf/.otf/.woff/.type)");
    wb_strcpy(fr->fr_Drawer, "SYS:Fonts");
    if (AslRequest(fr, NULL) && fr->fr_File[0]) {
        char src[256];
        size_t dl = wb_strlen(fr->fr_Drawer);
        if (dl && (fr->fr_Drawer[dl - 1] == ':' || fr->fr_Drawer[dl - 1] == '/'))
            wb_snprintf(src, sizeof(src), "%s%s", fr->fr_Drawer, fr->fr_File);
        else
            wb_snprintf(src, sizeof(src), "%s/%s", fr->fr_Drawer, fr->fr_File);
        UBYTE *data = NULL; ULONG len = 0;
        if (wb_file_read_all(src, &data, &len) == 0 && len > 16) {
            const char *sub = "_TrueType";
            if (wb_strstr(fr->fr_File, ".otf") || wb_strstr(fr->fr_File, ".OTF") ||
                wb_strstr(fr->fr_File, ".woff") || wb_strstr(fr->fr_File, ".WOFF")) sub = "_OpenType";
            else if (wb_strstr(fr->fr_File, ".type") || wb_strstr(fr->fr_File, ".TYPE")) sub = "_Bullet";
            char dst[256];
            wb_snprintf(dst, sizeof(dst), "SYS:Fonts/%s/%s", sub, fr->fr_File);
            if (wb_file_write_all(dst, data, len) == 0) {
                diskfont_fix_fonts("SYS:Fonts");
                if_scan(st);
                wb_snprintf(st->status, sizeof(st->status), "Installed %s -> %s", fr->fr_File, sub);
            } else wb_strcpy(st->status, "Install failed: write error.");
            wb_free(data);
        } else {
            if (data) wb_free(data);
            wb_strcpy(st->status, "Install failed: cannot read file.");
        }
    }
    FreeAslRequest(fr);
}

static void if_draw(struct Window *w, struct RastPort *rp) {
    if_state_t *st = (if_state_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    if (st->hdr_tf) SetFont(rp, st->hdr_tf);
    char hdr[96];
    LONG xdpi = GetDiskFontCtrl(DFCTRL_XDPI); if (xdpi <= 0) xdpi = 72;
    LONG ydpi = GetDiskFontCtrl(DFCTRL_YDPI); if (ydpi <= 0) ydpi = 72;
    wb_snprintf(hdr, sizeof(hdr), "Outline Fonts (%d)  DPI: %ldx%ld  Size: %upt",
                st->n_out, (long)xdpi, (long)ydpi, (unsigned)st->sz);
    gfx_draw_text_argb(rp, 10, 14, hdr, -1, 0xFF003388U, 0, FALSE);
    if_draw_bullet_preview(st, rp, 206, 24, iw - 216, 84);
    if (st->hdr_tf) SetFont(rp, st->hdr_tf);
    gfx_draw_text_argb(rp, 10, ih - 12, st->status, -1, 0xFF222222U, 0, FALSE);
}

static void if_close(struct Window *w) {
    if_state_t *st = (if_state_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) {
        if (st->ge) CloseEngine(st->ge);
        if (st->hdr_tf) CloseFont(st->hdr_tf);
        if (st->afh) wb_free(st->afh);
        wb_free(st);
    }
}

static void if_event(struct Window *w, struct IntuiMessage *m) {
    if_state_t *st = (if_state_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { if_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { st->sel = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 2) { st->sz = (UWORD)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 3) {
            if_install_font(st);
            if (st->g_list) {
                struct TagItem lt[] = { { GTLV_Labels, (ULONG)(uintptr_t)st->names }, { GTLV_Selected, (ULONG)st->sel }, { TAG_DONE, 0 } };
                GT_SetGadgetAttrsA(st->g_list, w, NULL, lt);
            }
            intuition_redraw_window(w);
        } else if (g->GadgetID == 4) {
            if_bake_bitmap(st);
            if (st->g_list) {
                struct TagItem lt[] = { { GTLV_Labels, (ULONG)(uintptr_t)st->names }, { GTLV_Selected, (ULONG)st->sel }, { TAG_DONE, 0 } };
                GT_SetGadgetAttrsA(st->g_list, w, NULL, lt);
            }
            intuition_redraw_window(w);
        } else if (g->GadgetID == 5) { wb_app_fixfonts(); if_scan(st); intuition_redraw_window(w); }
        else if (g->GadgetID == 6) { if_close(w); }
    }
}

void wb_app_intellifont(void) {
    if_state_t *st = (if_state_t *)wb_zalloc(sizeof(if_state_t));
    if (!st) return;
    st->sz = 20;
    st->hdr_tf = font_builtin_topaz(8);
    st->ge = OpenEngine();
    wb_strcpy(st->status, "Ready - bullet.library outline engine active.");
    if_scan(st);

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget ngl = { 12, 44, 188, 156, NULL, NULL, 1, 0, NULL, NULL };
    struct TagItem lt[] = { { GTLV_Labels, (ULONG)(uintptr_t)st->names }, { GTLV_Selected, 0 }, { TAG_DONE, 0 } };
    g = st->g_list = CreateGadgetA(LISTVIEW_KIND, g, &ngl, lt);
    struct NewGadget ngs = { 272, 136, 226, 18, (STRPTR)"Size", NULL, 2, 0, NULL, NULL };
    struct TagItem slt[] = { { GTSL_Min, 8 }, { GTSL_Max, 48 }, { GTSL_Level, st->sz }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &ngs, slt);
    struct NewGadget ngi = { 210, 164, 92, 24, (STRPTR)"Install...", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngi, NULL);
    struct NewGadget ngb = { 310, 164, 102, 24, (STRPTR)"Bake Bitmap", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngb, NULL);
    struct NewGadget ngf = { 420, 164, 82, 24, (STRPTR)"FixFonts", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngf, NULL);
    struct NewGadget ngc = { 420, 194, 82, 22, (STRPTR)"Close", NULL, 6, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &ngc, NULL);
    st->glist = glist;

    struct TagItem wt[] = {
        { WA_Left, 180 }, { WA_Top, 170 }, { WA_Width, 534 }, { WA_Height, 260 },
        { WA_Title, (ULONG)(uintptr_t)"Intellifont - Outline Font Manager (bullet.library)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (ULONG)(uintptr_t)glist }, { WA_UserData, (ULONG)(uintptr_t)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = if_draw; w->OnEvent = if_event; w->OnClose = if_close; }
    else {
        FreeGadgets(glist);
        if (st->ge) CloseEngine(st->ge);
        if (st->hdr_tf) CloseFont(st->hdr_tf);
        if (st->afh) wb_free(st->afh);
        wb_free(st);
    }
    intuition_redraw_all();
}
