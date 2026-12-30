#include "fw.h"
#include "font_data.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

void fw_layout_init(FwLayout *lay)
{
    memset(lay, 0, sizeof(*lay));
    lay->page_count = 1;
    lay->dirty = 1;
}

void fw_layout_free(FwLayout *lay)
{
    if (!lay) return;
    free(lay->lines);
    lay->lines = NULL;
    lay->line_count = 0;
    lay->line_cap = 0;
    lay->page_count = 1;
}

static FwLayoutLine *push_line(FwLayout *lay)
{
    if (lay->line_count >= lay->line_cap) {
        int ncap = lay->line_cap ? lay->line_cap * 2 : 64;
        FwLayoutLine *nl = (FwLayoutLine *)realloc(lay->lines, (size_t)ncap * sizeof(FwLayoutLine));
        if (!nl) return NULL;
        lay->lines = nl;
        lay->line_cap = ncap;
    }
    memset(&lay->lines[lay->line_count], 0, sizeof(FwLayoutLine));
    return &lay->lines[lay->line_count++];
}

int32_t fw_measure_char_dp(const FwTextAttr *a, char ch)
{
    return fw_fonts_measure_char_dp(a, ch);
}

static int32_t line_height_for_para(const FwDocument *doc, const FwParagraph *p, int s, int e, int32_t *out_asc)
{
    int max_pt = 12;
    int var_pt = 0;
    int i;
    int32_t h_dp;
    if (s == e && p->len > 0) {
        int idx = s < p->len ? s : p->len - 1;
        const FwTextAttr *a = &doc->attrs.items[p->attr_ids[idx]];
        max_pt = a->size_pt;
        var_pt = a->leading_pt;
    } else if (s == e) {
        max_pt = 12;
        var_pt = 0;
    } else {
        for (i = s; i < e; i++) {
            const FwTextAttr *a = &doc->attrs.items[p->attr_ids[i]];
            if (a->size_pt > max_pt) max_pt = a->size_pt;
            if (a->leading_pt > var_pt) var_pt = a->leading_pt;
        }
    }
    if (max_pt < 6) max_pt = 6;
    switch (p->fmt.spacing) {
        case FW_SPACE_15:     h_dp = (int32_t)(max_pt * 18); break; /* 1.8x */
        case FW_SPACE_DOUBLE: h_dp = (int32_t)(max_pt * 24); break; /* 2.4x */
        case FW_SPACE_VAR:    h_dp = (int32_t)((var_pt > 0 ? var_pt : max_pt + 2) * 10); break;
        default:              h_dp = (int32_t)(max_pt * 13); break; /* 1.3x single */
    }
    if (out_asc) *out_asc = (int32_t)(max_pt * 9);
    return h_dp;
}

static int find_tab_stop(const FwParaFmt *fmt, int32_t cur_x_dp, int32_t *out_pos_dp, uint8_t *out_align)
{
    int i;
    int32_t best = 0;
    int found = 0;
    uint8_t best_al = FW_TAB_LEFT;
    for (i = 0; i < fmt->tab_count; i++) {
        int32_t tp = fmt->tabs[i].pos_dp;
        if (tp > cur_x_dp + 10 && (!found || tp < best)) {
            best = tp;
            best_al = fmt->tabs[i].align;
            found = 1;
        }
    }
    if (found) {
        if (out_pos_dp) *out_pos_dp = best;
        if (out_align) *out_align = best_al;
        return 1;
    }
    /* Default tab stop every 0.5 inch (360 dp) */
    {
        int32_t nxt = ((cur_x_dp / 360) + 1) * 360;
        if (out_pos_dp) *out_pos_dp = nxt;
        if (out_align) *out_align = FW_TAB_LEFT;
        return 1;
    }
}

int32_t fw_layout_next_tab_dp(const FwDocument *doc, const FwParagraph *p, int end_col, int tab_idx, int32_t cur_x_dp)
{
    int32_t nxt = cur_x_dp + 360;
    uint8_t al = FW_TAB_LEFT;
    if (!doc || !p) return nxt;
    find_tab_stop(&p->fmt, cur_x_dp, &nxt, &al);
    if (al == FW_TAB_LEFT || tab_idx < 0 || tab_idx >= end_col) {
        return nxt;
    }
    {
        int k = tab_idx + 1;
        int32_t seg_w = 0, dec_w = 0;
        int saw_dot = 0;
        char sprev = 0;
        while (k < end_col && p->text[k] != '\t') {
            const FwTextAttr *ka = &doc->attrs.items[p->attr_ids[k]];
            int32_t cw = fw_measure_char_dp(ka, p->text[k]);
            if (sprev && p->attr_ids[k] == p->attr_ids[k - 1]) cw += fw_fonts_kern_dp(ka, sprev, p->text[k]);
            seg_w += cw;
            if (!saw_dot && p->text[k] == '.') saw_dot = 1;
            if (!saw_dot) dec_w += cw;
            sprev = p->text[k];
            k++;
        }
        if (al == FW_TAB_RIGHT) return (nxt - seg_w > cur_x_dp) ? nxt - seg_w : cur_x_dp + 40;
        if (al == FW_TAB_CENTER) return (nxt - seg_w / 2 > cur_x_dp) ? nxt - seg_w / 2 : cur_x_dp + 40;
        if (al == FW_TAB_DECIMAL) return (nxt - dec_w > cur_x_dp) ? nxt - dec_w : cur_x_dp + 40;
    }
    return nxt;
}

int32_t fw_measure_text_dp(const FwDocument *doc, const FwParagraph *p, int s, int e, int page_num_1based)
{
    int32_t x = 0;
    int i = s;
    char prev_ch = 0;
    while (i < e) {
        if (p->text[i] == FW_FIELD_START) {
            char exp[96];
            const FwTextAttr *a = &doc->attrs.items[p->attr_ids[i]];
            int j = i + 1;
            int elen;
            const char *ep;
            while (j < e && p->text[j] != FW_FIELD_END) j++;
            if (j < e && p->text[j] == FW_FIELD_END) j++;
            fw_doc_expand_text(doc, page_num_1based, p->text + i, j - i, exp, sizeof(exp));
            elen = (int)strlen(exp);
            for (ep = exp; elen > 0; ep++, elen--) {
                if (prev_ch) x += fw_fonts_kern_dp(a, prev_ch, *ep);
                x += fw_measure_char_dp(a, *ep);
                prev_ch = *ep;
            }
            i = j;
        } else if (p->text[i] == '\t') {
            int32_t nxt = x + 360;
            uint8_t al = FW_TAB_LEFT;
            find_tab_stop(&p->fmt, x, &nxt, &al);
            if (al == FW_TAB_LEFT) {
                x = nxt;
            } else {
                /* Measure segment after tab up to next tab or end */
                int k = i + 1;
                int32_t seg_w = 0, dec_w = 0;
                int saw_dot = 0;
                char sprev = 0;
                while (k < e && p->text[k] != '\t') {
                    const FwTextAttr *ka = &doc->attrs.items[p->attr_ids[k]];
                    int32_t cw = fw_measure_char_dp(ka, p->text[k]);
                    if (sprev && p->attr_ids[k] == p->attr_ids[k - 1]) cw += fw_fonts_kern_dp(ka, sprev, p->text[k]);
                    seg_w += cw;
                    if (!saw_dot && p->text[k] == '.') saw_dot = 1;
                    if (!saw_dot) dec_w += cw;
                    sprev = p->text[k];
                    k++;
                }
                if (al == FW_TAB_RIGHT) x = (nxt - seg_w > x) ? nxt - seg_w : x + 40;
                else if (al == FW_TAB_CENTER) x = (nxt - seg_w / 2 > x) ? nxt - seg_w / 2 : x + 40;
                else if (al == FW_TAB_DECIMAL) x = (nxt - dec_w > x) ? nxt - dec_w : x + 40;
            }
            prev_ch = 0;
            i++;
        } else {
            const FwTextAttr *a = &doc->attrs.items[p->attr_ids[i]];
            if (prev_ch && i > s && p->attr_ids[i] == p->attr_ids[i - 1]) {
                x += fw_fonts_kern_dp(a, prev_ch, p->text[i]);
            }
            x += fw_measure_char_dp(a, p->text[i]);
            prev_ch = p->text[i];
            i++;
        }
    }
    return x;
}

static int is_vowel(char c)
{
    c = (char)tolower((unsigned char)c);
    return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u';
}

static void layout_section(FwLayout *lay, const FwDocument *doc, int sec_idx,
                           int32_t area_x, int32_t area_y, int32_t area_w, int32_t area_h,
                           int cols, int32_t col_gap, int allow_multipage)
{
    const FwSection *sec = &doc->secs[sec_idx];
    int32_t col_w = (cols > 1) ? ((area_w - col_gap * (cols - 1)) / cols) : area_w;
    int page = 0;
    int col = 0;
    int32_t cur_y = area_y;
    int p;
    if (col_w < 720) col_w = 720;

    for (p = 0; p < sec->count; p++) {
        const FwParagraph *par = &sec->paras[p];
        int pos = 0;
        int first_line = 1;

        if (allow_multipage && par->fmt.page_break_before && !(page == 0 && col == 0 && cur_y == area_y)) {
            if (col + 1 < cols) { col++; cur_y = area_y; }
            else { page++; col = 0; cur_y = area_y; }
        }

        if (par->fmt.table_flags & FW_TBL_ROW) {
            int32_t asc = 0, lh;
            int32_t tbl_w = (par->fmt.tab_count > 0) ? par->fmt.tabs[par->fmt.tab_count - 1].pos_dp : col_w;
            FwLayoutLine *ln;
            if (tbl_w < 720) tbl_w = col_w;
            lh = line_height_for_para(doc, par, 0, par->len, &asc) + 40;
            asc += 20;
            if (allow_multipage && cur_y + lh > area_y + area_h && cur_y > area_y) {
                if (col + 1 < cols) { col++; cur_y = area_y; }
                else { page++; col = 0; cur_y = area_y; }
            }
            ln = push_line(lay);
            if (!ln) return;
            ln->sec_idx   = sec_idx;
            ln->page_idx  = page;
            ln->col_idx   = col;
            ln->para_idx  = p;
            ln->start_col = 0;
            ln->end_col   = par->len;
            ln->x_dp      = area_x + col * (col_w + col_gap) + par->fmt.left_margin;
            ln->y_dp      = cur_y;
            ln->width_dp  = tbl_w;
            ln->height_dp = lh;
            ln->ascent_dp = asc;
            ln->is_last_in_para = 1;
            cur_y += lh;
            if (allow_multipage && page + 1 > lay->page_count) lay->page_count = page + 1;
            continue;
        }

        do {
            int32_t lm = par->fmt.left_margin;
            int32_t rm = par->fmt.right_margin;
            int32_t indent = first_line ? par->fmt.first_indent : 0;
            int32_t line_w;
            int32_t max_w = col_w;
            int start = pos;
            int end = pos;
            int last_break = -1;
            int32_t x = 0;
            int32_t asc = 0, lh;
            FwLayoutLine *ln;

            if (rm <= 0 || rm > max_w) rm = max_w;
            if (lm < 0) lm = 0;
            if (lm + indent < 0) indent = -lm;
            line_w = rm - (lm + indent);
            if (line_w < 720) line_w = 720;

            while (end < par->len) {
                int step_end = end + 1;
                int32_t cw;
                if (par->text[end] == FW_FIELD_START) {
                    while (step_end < par->len && par->text[step_end] != FW_FIELD_END) step_end++;
                    if (step_end < par->len) step_end++;
                    cw = fw_measure_text_dp(doc, par, end, step_end, page + doc->setup.first_page_num);
                } else {
                    const FwTextAttr *ea = &doc->attrs.items[par->attr_ids[end]];
                    cw = fw_measure_char_dp(ea, par->text[end]);
                    if (end > start && par->text[end - 1] != FW_FIELD_END &&
                        par->attr_ids[end] == par->attr_ids[end - 1]) {
                        cw += fw_fonts_kern_dp(ea, par->text[end - 1], par->text[end]);
                    }
                }
                if (par->text[end] == ' ' || par->text[end] == '-') {
                    last_break = step_end;
                }
                if (x + cw > line_w && end > start) {
                    if (last_break > start) {
                        end = last_break;
                    } else if (par->fmt.hyphen_on && (end - start) > 6 && x >= line_w - par->fmt.hot_zone) {
                        /* Soft syllable hyphenation point inside hot zone */
                        int h;
                        for (h = end - 2; h > start + 2; h--) {
                            if (is_vowel(par->text[h]) && isalpha((unsigned char)par->text[h + 1])) {
                                end = h + 1;
                                break;
                            }
                        }
                    }
                    break;
                }
                x += cw;
                end = step_end;
            }

            lh = line_height_for_para(doc, par, start, end, &asc);
            if (allow_multipage && cur_y + lh > area_y + area_h && cur_y > area_y) {
                if (col + 1 < cols) { col++; cur_y = area_y; }
                else { page++; col = 0; cur_y = area_y; }
            }

            ln = push_line(lay);
            if (!ln) return;
            ln->sec_idx   = sec_idx;
            ln->page_idx  = page;
            ln->col_idx   = col;
            ln->para_idx  = p;
            ln->start_col = start;
            ln->end_col   = end;
            ln->x_dp      = area_x + col * (col_w + col_gap) + lm + indent;
            ln->y_dp      = cur_y;
            ln->width_dp  = line_w;
            ln->height_dp = lh;
            ln->ascent_dp = asc;
            ln->is_last_in_para = (uint8_t)(end >= par->len);

            if (par->fmt.align == FW_ALIGN_FULL && !ln->is_last_in_para) {
                int sc = 0, trim_e = end, k;
                int32_t tw;
                while (trim_e > start && par->text[trim_e - 1] == ' ') trim_e--;
                tw = fw_measure_text_dp(doc, par, start, trim_e, page + doc->setup.first_page_num);
                for (k = start; k < trim_e; k++) {
                    if (par->text[k] == ' ') sc++;
                }
                if (sc > 0 && line_w > tw) {
                    ln->extra_space_dp = line_w - tw;
                    ln->space_count = sc;
                }
            }

            cur_y += lh;
            pos = end;
            first_line = 0;
        } while (pos < par->len);

        if (allow_multipage && page + 1 > lay->page_count) {
            lay->page_count = page + 1;
        }
    }
    if (allow_multipage && page + 1 > lay->page_count) {
        lay->page_count = page + 1;
    }
}

void fw_layout_compute(FwLayout *lay, const FwDocument *doc)
{
    const FwPageSetup *s = &doc->setup;
    int32_t pw = s->landscape ? s->page_h : s->page_w;
    int32_t ph = s->landscape ? s->page_w : s->page_h;
    int32_t body_x = s->margin_left;
    int32_t body_y = s->margin_top + s->header_h;
    int32_t body_w = pw - s->margin_left - s->margin_right;
    int32_t body_h = ph - s->margin_top - s->margin_bottom - s->header_h - s->footer_h;
    int cols = s->columns >= 1 && s->columns <= 4 ? s->columns : 1;

    lay->line_count = 0;
    lay->page_count = 1;
    if (body_w < 1440) body_w = 1440;
    if (body_h < 1440) body_h = 1440;

    layout_section(lay, doc, FW_SEC_BODY, body_x, body_y, body_w, body_h, cols, s->col_gap, 1);
    layout_section(lay, doc, FW_SEC_HEADER, s->margin_left, s->margin_top, body_w, s->header_h > 120 ? s->header_h : 300, 1, 0, 0);
    layout_section(lay, doc, FW_SEC_FOOTER, s->margin_left, ph - s->margin_bottom - (s->footer_h > 120 ? s->footer_h : 300), body_w, s->footer_h > 120 ? s->footer_h : 300, 1, 0, 0);
    layout_section(lay, doc, FW_SEC_LMASTER, s->margin_left, s->margin_top, body_w, ph - s->margin_top - s->margin_bottom, 1, 0, 0);
    layout_section(lay, doc, FW_SEC_RMASTER, s->margin_left, s->margin_top, body_w, ph - s->margin_top - s->margin_bottom, 1, 0, 0);
    lay->dirty = 0;
}

int fw_layout_pos_to_point(const FwLayout *lay, const FwDocument *doc, int sec, int para, int col,
                           int *out_page, int32_t *out_x_dp, int32_t *out_y_dp, int32_t *out_h_dp, int *out_line_no)
{
    int i;
    for (i = 0; i < lay->line_count; i++) {
        const FwLayoutLine *ln = &lay->lines[i];
        if (ln->sec_idx != sec || ln->para_idx != para) continue;
        if ((col >= ln->start_col && col < ln->end_col) ||
            (ln->is_last_in_para && col >= ln->start_col && col <= ln->end_col)) {
            const FwParagraph *par = &doc->secs[sec].paras[para];
            int32_t line_tw = fw_measure_text_dp(doc, par, ln->start_col, ln->end_col, ln->page_idx + doc->setup.first_page_num);
            int32_t off_x = fw_measure_text_dp(doc, par, ln->start_col, col, ln->page_idx + doc->setup.first_page_num);
            int32_t align_dx = 0;
            if (par->fmt.align == FW_ALIGN_CENTER && ln->width_dp > line_tw) align_dx = (ln->width_dp - line_tw) / 2;
            else if (par->fmt.align == FW_ALIGN_RIGHT && ln->width_dp > line_tw) align_dx = ln->width_dp - line_tw;
            if (out_page) *out_page = ln->page_idx;
            if (out_x_dp) *out_x_dp = ln->x_dp + align_dx + off_x;
            if (out_y_dp) *out_y_dp = ln->y_dp;
            if (out_h_dp) *out_h_dp = ln->height_dp;
            if (out_line_no) *out_line_no = i + 1;
            return 1;
        }
    }
    if (out_page) *out_page = 0;
    if (out_x_dp) *out_x_dp = doc->setup.margin_left;
    if (out_y_dp) *out_y_dp = doc->setup.margin_top + doc->setup.header_h;
    if (out_h_dp) *out_h_dp = 156;
    if (out_line_no) *out_line_no = 1;
    return 0;
}

int fw_layout_point_to_pos(const FwLayout *lay, const FwDocument *doc, int sec, int page,
                           int32_t px_dp, int32_t py_dp, int *out_para, int *out_col)
{
    int i, best = -1;
    int32_t best_dist = 0x7FFFFFFF;
    for (i = 0; i < lay->line_count; i++) {
        const FwLayoutLine *ln = &lay->lines[i];
        int32_t dy = 0, dx = 0;
        if (ln->sec_idx != sec) continue;
        if (sec == FW_SEC_BODY && ln->page_idx != page) continue;
        if (py_dp < ln->y_dp) dy = ln->y_dp - py_dp;
        else if (py_dp >= ln->y_dp + ln->height_dp) dy = py_dp - (ln->y_dp + ln->height_dp);
        if (px_dp < ln->x_dp) dx = ln->x_dp - px_dp;
        else if (px_dp > ln->x_dp + ln->width_dp) dx = px_dp - (ln->x_dp + ln->width_dp);
        if (dy * 16 + dx < best_dist) {
            best_dist = dy * 16 + dx;
            best = i;
        }
    }
    if (best < 0) {
        if (out_para) *out_para = 0;
        if (out_col) *out_col = 0;
        return 0;
    }
    {
        const FwLayoutLine *ln = &lay->lines[best];
        const FwParagraph *par = &doc->secs[sec].paras[ln->para_idx];
        int32_t line_tw = fw_measure_text_dp(doc, par, ln->start_col, ln->end_col, ln->page_idx + doc->setup.first_page_num);
        int32_t align_dx = 0;
        int32_t rel_x;
        int c;
        if (par->fmt.align == FW_ALIGN_CENTER && ln->width_dp > line_tw) align_dx = (ln->width_dp - line_tw) / 2;
        else if (par->fmt.align == FW_ALIGN_RIGHT && ln->width_dp > line_tw) align_dx = ln->width_dp - line_tw;
        rel_x = px_dp - (ln->x_dp + align_dx);
        if (rel_x <= 0) {
            *out_para = ln->para_idx;
            *out_col = ln->start_col;
            return 1;
        }
        c = ln->start_col;
        while (c < ln->end_col) {
            int nxt = c + 1;
            int32_t w_here;
            if (par->text[c] == FW_FIELD_START) {
                while (nxt < ln->end_col && par->text[nxt] != FW_FIELD_END) nxt++;
                if (nxt < ln->end_col) nxt++;
            }
            w_here = fw_measure_text_dp(doc, par, ln->start_col, nxt, ln->page_idx + doc->setup.first_page_num);
            if (rel_x < w_here - 20) break;
            c = nxt;
        }
        *out_para = ln->para_idx;
        *out_col = c;
    }
    return 1;
}
