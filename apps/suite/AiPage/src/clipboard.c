#include "ap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Full Amiga IFF Clipboard support (units 0..9):
 *   - Copies/cuts Text boxes as IFF FORM FTXT (CHRS)
 *   - Copies/cuts Graphic boxes as IFF FORM ILBM
 *   - Mirrors selected box internally for rich DTP box duplication
 *   - Pastes external Amiga clipboard FTXT text, ILBM graphics, or DataTypes DTST_CLIPBOARD pictures
 */

static uint32_t fnv1a(const uint8_t *d, size_t n)
{
    uint32_t h = 2166136261U;
    size_t i;
    for (i = 0; i < n; i++) { h ^= d[i]; h *= 16777619U; }
    return h;
}

static int build_ftxt(const char *txt, int len, uint8_t **out, size_t *out_len)
{
    size_t pad = (size_t)len & 1U;
    size_t total = 20U + (size_t)len + pad;
    uint8_t *buf = (uint8_t *)malloc(total);
    if (!buf) return 0;
    memcpy(buf, "FORM", 4);
    fw_write_be32(buf + 4, (uint32_t)(12U + (size_t)len + pad));
    memcpy(buf + 8, "FTXT", 4);
    memcpy(buf + 12, "CHRS", 4);
    fw_write_be32(buf + 16, (uint32_t)len);
    if (len > 0) memcpy(buf + 20, txt, (size_t)len);
    if (pad) buf[20 + len] = 0;
    *out = buf;
    *out_len = total;
    return 1;
}

static int parse_ftxt(const uint8_t *data, size_t len, char **out_txt, int *out_len)
{
    size_t pos = 12, tlen = 0;
    char *buf;
    if (len < 12 || memcmp(data, "FORM", 4) != 0 || memcmp(data + 8, "FTXT", 4) != 0) return 0;
    buf = (char *)malloc(len + 1);
    if (!buf) return 0;
    while (pos + 8 <= len) {
        uint32_t clen = fw_read_be32(data + pos + 4);
        if (pos + 8 + clen > len) break;
        if (memcmp(data + pos, "CHRS", 4) == 0) {
            memcpy(buf + tlen, data + pos + 8, clen);
            tlen += clen;
        }
        pos += 8 + clen + (clen & 1U);
    }
    buf[tlen] = '\0';
    *out_txt = buf;
    *out_len = (int)tlen;
    return 1;
}

int ap_clip_copy(ApApp *app)
{
    ApBox *b;
    if (!app) return 0;
    b = ap_doc_selected_box(&app->doc);
    if (!b) return 0;

    /* If editing text with a selection or copying a text box, copy FTXT */
    if (b->type == AP_BOX_TEXT && b->text) {
        const char *src = b->text;
        int slen = b->text_len;
        if (app->doc.text_edit_active && app->doc.sel_anchor >= 0 &&
            app->doc.sel_anchor != app->doc.caret_pos) {
            int a = app->doc.sel_anchor < app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
            int e = app->doc.sel_anchor > app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
            if (a < 0) a = 0;
            if (e > b->text_len) e = b->text_len;
            src = b->text + a;
            slen = e - a;
        }
        free(app->doc.clip_text);
        app->doc.clip_text = (char *)malloc((size_t)slen + 1);
        if (app->doc.clip_text) {
            if (slen > 0) memcpy(app->doc.clip_text, src, (size_t)slen);
            app->doc.clip_text[slen] = '\0';
            app->doc.clip_text_len = slen;
        }
        if (app->plat_clip_write) {
            uint8_t *iff = NULL;
            size_t ilen = 0;
            if (build_ftxt(src, slen, &iff, &ilen)) {
                app->plat_clip_write(app->prefs.clip_unit, iff, ilen);
                app->doc.clip_os_hash = fnv1a(iff, ilen);
                free(iff);
            }
        }
    } else if (b->type == AP_BOX_GRAPHIC && b->ilbm_raw && b->ilbm_raw_len > 0) {
        if (app->plat_clip_write) {
            app->plat_clip_write(app->prefs.clip_unit, b->ilbm_raw, b->ilbm_raw_len);
            app->doc.clip_os_hash = fnv1a(b->ilbm_raw, b->ilbm_raw_len);
        }
    }

    if (!app->doc.text_edit_active) {
        ap_box_copy_deep(&app->doc.clip_box, b);
        app->doc.clip_has_box = 1;
    }
    ap_set_status(app, "Copied to Clipboard Unit %d", app->prefs.clip_unit);
    return 1;
}

int ap_clip_cut(ApApp *app)
{
    ApBox *b;
    if (!app) return 0;
    b = ap_doc_selected_box(&app->doc);
    if (!b || b->locked) return 0;
    ap_clip_copy(app);
    ap_doc_push_undo(&app->doc);
    if (app->doc.text_edit_active && b->type == AP_BOX_TEXT &&
        app->doc.sel_anchor >= 0 && app->doc.sel_anchor != app->doc.caret_pos) {
        int a = app->doc.sel_anchor < app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
        int e = app->doc.sel_anchor > app->doc.caret_pos ? app->doc.sel_anchor : app->doc.caret_pos;
        ap_box_delete_range(b, a, e - a);
        app->doc.caret_pos = a;
        app->doc.sel_anchor = -1;
    } else {
        ApPage *pg = ap_doc_active_page(&app->doc);
        ap_page_delete_box(pg, b->id);
        app->doc.sel_box_id = 0;
        app->doc.text_edit_active = 0;
    }
    app->doc.modified = 1;
    app->dirty_render = 1;
    ap_set_status(app, "Cut to Clipboard Unit %d", app->prefs.clip_unit);
    return 1;
}

int ap_clip_paste(ApApp *app, int plain_only)
{
    uint8_t *os_data = NULL;
    size_t os_len = 0;
    int external_clip = 0;
    ApPage *pg;

    if (!app) return 0;
    pg = ap_doc_active_page(&app->doc);
    if (!pg) return 0;

    if (app->plat_clip_read && app->plat_clip_read(app->prefs.clip_unit, &os_data, &os_len) && os_data && os_len >= 12) {
        uint32_t h = fnv1a(os_data, os_len);
        if (h != app->doc.clip_os_hash || !app->doc.clip_has_box) {
            external_clip = 1;
        }
    }

    if (external_clip && os_data) {
        /* External IFF FTXT */
        char *txt = NULL;
        int tlen = 0;
        if (parse_ftxt(os_data, os_len, &txt, &tlen)) {
            ApBox *b = ap_doc_selected_box(&app->doc);
            ap_doc_push_undo(&app->doc);
            if (b && b->type == AP_BOX_TEXT && app->doc.text_edit_active) {
                ap_box_insert_text(b, app->doc.caret_pos, txt, tlen);
                app->doc.caret_pos += tlen;
            } else {
                ApBox *nb = ap_page_add_box(&app->doc, pg, AP_BOX_TEXT,
                                            pg->margin_l + 180, pg->margin_t + 180, 3000, 2200);
                if (nb) {
                    ap_box_set_text(nb, txt, tlen);
                    app->doc.sel_box_id = nb->id;
                }
            }
            free(txt);
            free(os_data);
            app->doc.modified = 1;
            app->dirty_render = 1;
            ap_set_status(app, "Pasted FTXT from Clipboard Unit %d", app->prefs.clip_unit);
            return 1;
        }
        /* External IFF ILBM */
        if (!plain_only && memcmp(os_data, "FORM", 4) == 0 &&
            (memcmp(os_data + 8, "ILBM", 4) == 0 || memcmp(os_data + 8, "PBM ", 4) == 0)) {
            uint32_t *argb = NULL;
            int w = 0, h = 0;
            if (fw_ilbm_decode(os_data, os_len, &argb, &w, &h)) {
                ApBox *nb;
                ap_doc_push_undo(&app->doc);
                nb = ap_page_add_box(&app->doc, pg, AP_BOX_GRAPHIC,
                                     pg->margin_l + 180, pg->margin_t + 180, 2400, 1800);
                if (nb) {
                    nb->argb = argb;
                    nb->img_w = w;
                    nb->img_h = h;
                    nb->ilbm_raw = os_data;
                    nb->ilbm_raw_len = os_len;
                    app->doc.sel_box_id = nb->id;
                    os_data = NULL;
                } else {
                    free(argb);
                }
                free(os_data);
                app->doc.modified = 1;
                app->dirty_render = 1;
                ap_set_status(app, "Pasted ILBM graphic from Clipboard Unit %d", app->prefs.clip_unit);
                return 1;
            }
        }
    }
    free(os_data);

    /* DataTypes DTST_CLIPBOARD picture fallback */
    if (!plain_only && !app->doc.clip_has_box && app->plat_dt_load_clip_picture) {
        uint32_t *argb = NULL;
        int w = 0, h = 0;
        if (app->plat_dt_load_clip_picture(app->prefs.clip_unit, &argb, &w, &h)) {
            ApBox *nb;
            ap_doc_push_undo(&app->doc);
            nb = ap_page_add_box(&app->doc, pg, AP_BOX_GRAPHIC,
                                 pg->margin_l + 180, pg->margin_t + 180, 2400, 1800);
            if (nb) {
                nb->argb = argb;
                nb->img_w = w;
                nb->img_h = h;
                fw_ilbm_encode(argb, w, h, &nb->ilbm_raw, &nb->ilbm_raw_len);
                app->doc.sel_box_id = nb->id;
            } else {
                free(argb);
            }
            app->doc.modified = 1;
            app->dirty_render = 1;
            ap_set_status(app, "Pasted DataType picture from Clipboard Unit %d", app->prefs.clip_unit);
            return 1;
        }
    }

    /* Internal text paste if editing text or plain_only */
    if ((app->doc.text_edit_active || plain_only) && app->doc.clip_text && app->doc.clip_text_len > 0) {
        ApBox *b = ap_doc_selected_box(&app->doc);
        ap_doc_push_undo(&app->doc);
        if (b && b->type == AP_BOX_TEXT) {
            ap_box_insert_text(b, app->doc.caret_pos, app->doc.clip_text, app->doc.clip_text_len);
            app->doc.caret_pos += app->doc.clip_text_len;
        } else {
            ApBox *nb = ap_page_add_box(&app->doc, pg, AP_BOX_TEXT,
                                        pg->margin_l + 180, pg->margin_t + 180, 3000, 2000);
            if (nb) {
                ap_box_set_text(nb, app->doc.clip_text, app->doc.clip_text_len);
                app->doc.sel_box_id = nb->id;
            }
        }
        app->doc.modified = 1;
        app->dirty_render = 1;
        ap_set_status(app, "Pasted text");
        return 1;
    }

    /* Internal rich DTP box paste */
    if (app->doc.clip_has_box) {
        ApBox *nb;
        ap_doc_push_undo(&app->doc);
        nb = ap_page_add_box(&app->doc, pg, app->doc.clip_box.type,
                             app->doc.clip_box.x + 180, app->doc.clip_box.y + 180,
                             app->doc.clip_box.w, app->doc.clip_box.h);
        if (nb) {
            uint32_t nid = nb->id;
            ap_box_copy_deep(nb, &app->doc.clip_box);
            nb->id = nid;
            nb->x += 180;
            nb->y += 180;
            nb->next_link_id = 0;
            nb->prev_link_id = 0;
            app->doc.sel_box_id = nb->id;
            app->doc.modified = 1;
            app->dirty_render = 1;
            ap_set_status(app, "Pasted DTP box");
            return 1;
        }
    }

    ap_set_status(app, "Clipboard Unit %d is empty", app->prefs.clip_unit);
    return 0;
}

void ap_clip_clear(ApApp *app)
{
    if (!app) return;
    free(app->doc.clip_text);
    app->doc.clip_text = NULL;
    app->doc.clip_text_len = 0;
    ap_box_free_contents(&app->doc.clip_box);
    app->doc.clip_has_box = 0;
    app->doc.clip_os_hash = 0;
    if (app->plat_clip_write) {
        uint8_t *empty = NULL;
        size_t elen = 0;
        if (build_ftxt("", 0, &empty, &elen)) {
            app->plat_clip_write(app->prefs.clip_unit, empty, elen);
            free(empty);
        }
    }
    ap_set_status(app, "Cleared Clipboard Unit %d", app->prefs.clip_unit);
}
