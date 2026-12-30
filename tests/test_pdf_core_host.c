/* Host unit test for shared PDF 1.4 engine (pdf_core.c). */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "pdf_core.h"

static int write_file(const char *path, const void *data, size_t len) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    size_t w = fwrite(data, 1, len, fp);
    fclose(fp);
    return (w == len) ? 0 : -1;
}

static int count_non_paper(const uint32_t *fb, int fw, int fh,
                           int x0, int y0, int x1, int y1, uint32_t paper) {
    int cnt = 0;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > fw) x1 = fw;
    if (y1 > fh) y1 = fh;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            if (fb[y * fw + x] != paper) cnt++;
        }
    }
    return cnt;
}

static int test_proportional_and_strokes(void) {
    float w_m = pdf_measure_text_pt("MMMM", 4, 12.0f, 0, 0, 0, 0);
    float w_i = pdf_measure_text_pt("iiii", 4, 12.0f, 0, 0, 0, 0);
    if (!(w_m > w_i * 2.5f)) {
        fprintf(stderr, "FAIL: proportional width check w_m=%.2f w_i=%.2f\n", w_m, w_i);
        return 1;
    }
    float w_cm = pdf_measure_text_pt("MMMM", 4, 12.0f, 0, 0, 1, 0);
    float w_ci = pdf_measure_text_pt("iiii", 4, 12.0f, 0, 0, 1, 0);
    if (w_cm != w_ci) {
        fprintf(stderr, "FAIL: mono width check w_cm=%.2f w_ci=%.2f\n", w_cm, w_ci);
        return 1;
    }

    /* Check '-' and '=' render non-zero ink at small pixel sizes (~9px and ~10px) */
    const char *path = "/tmp/pdf_test_strokes.pdf";
    const char *pdf =
        "%PDF-1.4\n"
        "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
        "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n"
        "3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 200 100] /Contents 4 0 R >> endobj\n"
        "4 0 obj << /Length 94 >> stream\n"
        "BT /F1 9 Tf 10 50 Tm (--- ===) Tj ET\n"
        "BT /F1 10 Tf 10 30 Tm (--- ===) Tj ET\n"
        "endstream endobj\n"
        "trailer << /Root 1 0 R >>\n%%EOF\n";
    if (write_file(path, pdf, strlen(pdf)) != 0) return 1;
    pdf_doc_t *d = pdf_doc_open(path);
    if (!d) return 1;
    uint32_t *fb = (uint32_t *)calloc(220U * 140U, 4U);
    pdf_render_opts_t opts = {100, 0, PDF_THEME_LIGHT, 0, 0, NULL, -1, -1, PDF_FIT_ACTUAL};
    pdf_render_metrics_t m;
    pdf_render_page(fb, 220, 140, 0, 0, 220, 140, d, 0, &opts, &m);
    int ink = count_non_paper(fb, 220, 140, m.page_ox + 2, m.page_oy + 2,
                              m.page_ox + m.page_pw - 2, m.page_oy + m.page_ph - 2, 0xFFFFFFFFU);
    free(fb);
    pdf_doc_close(d);
    if (ink < 20) {
        fprintf(stderr, "FAIL: '-' and '=' lost strokes at small sizes (ink=%d)\n", ink);
        return 1;
    }
    printf("  [OK] Proportional spacing (MMMM=%.2f > 2.5*iiii=%.2f) & small stroke preservation (ink=%d)\n",
           w_m, w_i, ink);
    return 0;
}

static int test_clipping_and_bleed(pdf_doc_t *doc) {
    /* 2-Up narrow viewport (vw=340) + 200% zoom: ZERO ink may bleed outside paper rect */
    const int fw = 360, fh = 500;
    uint32_t *fb = (uint32_t *)calloc((size_t)fw * (size_t)fh, 4U);
    uint32_t bg = 0xFF123456U;
    for (int i = 0; i < fw * fh; i++) fb[i] = bg;

    pdf_render_opts_t opts = {100, 0, PDF_THEME_LIGHT, 0, 0, "toolbar", -1, -1, PDF_FIT_WIDTH};
    pdf_render_metrics_t m;
    pdf_render_page(fb, fw, fh, 10, 10, 340, 480, doc, 0, &opts, &m);
    int bleed = 0;
    for (int y = 0; y < fh; y++) {
        for (int x = 0; x < fw; x++) {
            int in_paper = (x >= m.page_ox && x < m.page_ox + m.page_pw &&
                            y >= m.page_oy && y < m.page_oy + m.page_ph);
            int in_shadow = (x >= m.page_ox + 4 && x < m.page_ox + m.page_pw + 4 &&
                             y >= m.page_oy + 4 && y < m.page_oy + m.page_ph + 4);
            if (!in_paper && !in_shadow && fb[y * fw + x] != bg) bleed++;
        }
    }
    if (bleed != 0) {
        fprintf(stderr, "FAIL: 2-Up render bled %d px outside paper bounds\n", bleed);
        free(fb);
        return 1;
    }

    for (int i = 0; i < fw * fh; i++) fb[i] = bg;
    opts.zoom_pct = 200;
    pdf_render_page(fb, fw, fh, 10, 10, 340, 480, doc, 0, &opts, &m);
    for (int y = 0; y < fh; y++) {
        for (int x = 0; x < fw; x++) {
            if ((x < 10 || x >= 350 || y < 10 || y >= 490) && fb[y * fw + x] != bg) bleed++;
        }
    }
    free(fb);
    if (bleed != 0) {
        fprintf(stderr, "FAIL: 200%% zoom bled %d px outside viewport bounds\n", bleed);
        return 1;
    }
    printf("  [OK] Zero bleed outside paper (2-Up vw=340) & viewport (200%% zoom)\n");
    return 0;
}

static int test_rotations_and_links(void) {
    const char *path = "/tmp/pdf_test_rot.pdf";
    const char *pdf =
        "%PDF-1.4\n"
        "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
        "2 0 obj << /Type /Pages /Kids [3 0 R 4 0 R] /Count 2 >> endobj\n"
        "3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 200 300] /Annots [5 0 R] /Contents 6 0 R >> endobj\n"
        "4 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 200 300] /Contents 7 0 R >> endobj\n"
        "5 0 obj << /Type /Annot /Subtype /Link /Rect [20 220 120 260] /Dest [4 0 R /Fit] >> endobj\n"
        "6 0 obj << /Length 48 >> stream\n"
        "BT /F1 18 Tf 20 230 Tm (TOP LEFT) Tj ET\n"
        "endstream endobj\n"
        "7 0 obj << /Length 36 >> stream\n"
        "BT /F1 14 Tf 20 150 Tm (P2) Tj ET\n"
        "endstream endobj\n"
        "trailer << /Root 1 0 R >>\n%%EOF\n";
    if (write_file(path, pdf, strlen(pdf)) != 0) return 1;
    pdf_doc_t *d = pdf_doc_open(path);
    if (!d) return 1;

    uint32_t *fb = (uint32_t *)calloc(400U * 400U, 4U);
    int rots[4] = {0, 90, 180, 270};
    int qsums[4] = {0};
    for (int i = 0; i < 4; i++) {
        memset(fb, 0, 400U * 400U * 4U);
        pdf_render_opts_t opts = {100, rots[i], PDF_THEME_LIGHT, 0, 0, NULL, -1, -1, PDF_FIT_PAGE};
        pdf_render_metrics_t m;
        pdf_render_page(fb, 400, 400, 0, 0, 400, 400, d, 0, &opts, &m);
        if (m.rotate_deg != rots[i]) {
            fprintf(stderr, "FAIL: metrics rotate_deg=%d expected %d\n", m.rotate_deg, rots[i]);
            free(fb); pdf_doc_close(d); return 1;
        }
        /* Map link center (70, 240) into screen coords and verify pdf_hit_link() */
        float lx = 70.0f, ly = 240.0f, mw = 200.0f, mh = 300.0f;
        float ox = lx, oy = mh - ly;
        if (rots[i] == 90) { ox = ly; oy = lx; }
        else if (rots[i] == 180) { ox = mw - lx; oy = ly; }
        else if (rots[i] == 270) { ox = mh - ly; oy = mw - lx; }
        int mx = m.page_ox + (int)(ox * m.scale + 0.5f);
        int my = m.page_oy + (int)(oy * m.scale + 0.5f);
        int tgt = pdf_hit_link(d, 0, &m, mx, my);
        if (tgt != 1) {
            fprintf(stderr, "FAIL: rot=%d pdf_hit_link(%d,%d) got %d expected 1\n", rots[i], mx, my, tgt);
            free(fb); pdf_doc_close(d); return 1;
        }
        /* Record ink center-of-mass quadrant signature */
        long sx = 0, sy = 0, cnt = 0;
        for (int y = m.page_oy + 2; y < m.page_oy + m.page_ph - 2; y++) {
            for (int x = m.page_ox + 2; x < m.page_ox + m.page_pw - 2; x++) {
                if (fb[y * 400 + x] != 0xFFFFFFFFU) { sx += x; sy += y; cnt++; }
            }
        }
        if (cnt < 20) {
            fprintf(stderr, "FAIL: rot=%d sparse text ink=%ld\n", rots[i], cnt);
            free(fb); pdf_doc_close(d); return 1;
        }
        int cx = (int)(sx / cnt), cy = (int)(sy / cnt);
        qsums[i] = ((cx > 200) ? 1 : 0) | ((cy > 200) ? 2 : 0);
    }
    free(fb);
    pdf_doc_close(d);
    /* Verify all 4 rotations move the TOP-LEFT text to distinct quadrants */
    int seen = 0;
    for (int i = 0; i < 4; i++) seen |= (1 << qsums[i]);
    if (seen != 0xF) {
        fprintf(stderr, "FAIL: rotations did not land in 4 distinct quadrants: %d %d %d %d\n",
                qsums[0], qsums[1], qsums[2], qsums[3]);
        return 1;
    }
    printf("  [OK] Rotations 0/90/180/270 distinct quadrants + exact pdf_hit_link()\n");
    return 0;
}

static int test_parser_stress(void) {
    /* 1. q/Q/cm + Tm scale + W n clip path + << /MCID 0 >> BDC + BI..ID..EI + TJ */
    const char *cs =
        "q 1 0 0 -1 0 400 cm\n"
        "0 0 0 rg 10 10 100 100 re W n\n"
        "/P << /MCID 0 >> BDC\n"
        "BI /W 2 /H 1 /CS /G /BPC 8 ID \x01\x02 EI\n"
        "BT /F1 10 Tf 2 0 0 2 20 350 Tm [(Hel) -10 (lo) -200 (World)] TJ ET\n"
        "EMC Q\n"
        "BT /F1 12 Tf 20 50 Tm (AfterQ) Tj ET\n";
    char pdf[2048];
    snprintf(pdf, sizeof(pdf),
        "%%PDF-1.4\n"
        "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
        "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n"
        "3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 400 400] /Contents 4 0 R >> endobj\n"
        "4 0 obj << /Length %lu >> stream\n%sendstream endobj\n"
        "trailer << /Root 1 0 R >>\n%%%%EOF\n",
        (unsigned long)strlen(cs), cs);
    if (write_file("/tmp/pdf_test_stress.pdf", pdf, strlen(pdf)) != 0) return 1;
    pdf_doc_t *d = pdf_doc_open("/tmp/pdf_test_stress.pdf");
    if (!d) return 1;
    pdf_doc_ensure_page(d, 0);
    if (d->pages[0].num_rects != 0) {
        fprintf(stderr, "FAIL: W n clipping rect leaked %d painted rects\n", d->pages[0].num_rects);
        pdf_doc_close(d); return 1;
    }
    if (d->pages[0].num_runs < 2) {
        fprintf(stderr, "FAIL: stress PDF parsed %d runs (expected >= 2)\n", d->pages[0].num_runs);
        pdf_doc_close(d); return 1;
    }
    /* Verify Y-flip mapped 350 -> 50 and Tm scale=2 doubled font_size to 20 */
    if (d->pages[0].runs[0].y > 100.0f || d->pages[0].runs[0].font_size < 18.0f) {
        fprintf(stderr, "FAIL: cm/Tm transform wrong y=%.1f fsz=%.1f\n",
                d->pages[0].runs[0].y, d->pages[0].runs[0].font_size);
        pdf_doc_close(d); return 1;
    }
    pdf_doc_close(d);

    /* 2. Corrupt Flate stream must NOT emit garbage text runs */
    const char *bad_pdf =
        "%PDF-1.4\n"
        "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
        "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n"
        "3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Contents 4 0 R >> endobj\n"
        "4 0 obj << /Filter /FlateDecode /Length 12 >> stream\n"
        "\xDE\xAD\xBE\xEF\x01\x02\x03\x04\x05\x06\x07\x08"
        "endstream endobj\n"
        "trailer << /Root 1 0 R >>\n%%EOF\n";
    if (write_file("/tmp/pdf_test_badflate.pdf", bad_pdf, strlen(bad_pdf)) != 0) return 1;
    d = pdf_doc_open("/tmp/pdf_test_badflate.pdf");
    if (!d) return 1;
    pdf_doc_ensure_page(d, 0);
    if (d->pages[0].num_runs != 0 || d->pages[0].num_rects != 0) {
        fprintf(stderr, "FAIL: corrupt Flate leaked %d runs / %d rects\n",
                d->pages[0].num_runs, d->pages[0].num_rects);
        pdf_doc_close(d); return 1;
    }
    pdf_doc_close(d);

    /* 3. RLE stream */
    const char *rle_plain = "BT /F1 12 Tf 10 10 Tm (RLEOK) Tj ET";
    unsigned char rle_enc[128];
    size_t rp = 0;
    size_t rlen = strlen(rle_plain);
    rle_enc[rp++] = (unsigned char)(rlen - 1);
    memcpy(rle_enc + rp, rle_plain, rlen); rp += rlen;
    rle_enc[rp++] = 128; /* EOD */
    FILE *fp = fopen("/tmp/pdf_test_rle.pdf", "wb");
    if (!fp) return 1;
    fprintf(fp,
        "%%PDF-1.4\n"
        "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
        "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n"
        "3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Contents 4 0 R >> endobj\n"
        "4 0 obj << /Filter /RunLengthDecode /Length %lu >> stream\n", (unsigned long)rp);
    fwrite(rle_enc, 1, rp, fp);
    fprintf(fp, "\nendstream endobj\ntrailer << /Root 1 0 R >>\n%%%%EOF\n");
    fclose(fp);
    d = pdf_doc_open("/tmp/pdf_test_rle.pdf");
    if (!d) return 1;
    pdf_doc_ensure_page(d, 0);
    int rle_ok = (d->pages[0].num_runs == 1 && strcmp(d->pages[0].runs[0].text, "RLEOK") == 0);
    pdf_doc_close(d);
    if (!rle_ok) { fprintf(stderr, "FAIL: RLE stream parse\n"); return 1; }

    /* 4. Incremental update (two trailers): last /Root must win */
    const char *inc_pdf =
        "%PDF-1.4\n"
        "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
        "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n"
        "3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Contents 4 0 R >> endobj\n"
        "4 0 obj << /Length 34 >> stream\nBT /F1 12 Tf 10 10 Tm (OLD) Tj ET\nendstream endobj\n"
        "trailer << /Root 1 0 R >>\n%%EOF\n"
        "10 0 obj << /Type /Catalog /Pages 11 0 R >> endobj\n"
        "11 0 obj << /Type /Pages /Kids [12 0 R] /Count 1 >> endobj\n"
        "12 0 obj << /Type /Page /Parent 11 0 R /MediaBox [0 0 200 200] /Contents 13 0 R >> endobj\n"
        "13 0 obj << /Length 34 >> stream\nBT /F1 12 Tf 10 10 Tm (NEW) Tj ET\nendstream endobj\n"
        "trailer << /Root 10 0 R >>\n%%EOF\n";
    if (write_file("/tmp/pdf_test_inc.pdf", inc_pdf, strlen(inc_pdf)) != 0) return 1;
    d = pdf_doc_open("/tmp/pdf_test_inc.pdf");
    if (!d) return 1;
    pdf_doc_ensure_page(d, 0);
    int inc_ok = (d->pages[0].num_runs == 1 && strcmp(d->pages[0].runs[0].text, "NEW") == 0);
    pdf_doc_close(d);
    if (!inc_ok) { fprintf(stderr, "FAIL: incremental trailer did not pick latest /Root\n"); return 1; }

    printf("  [OK] Stress parser: q/Q/cm/Tm, W n clip, BDC dict, BI/ID/EI, TJ, bad Flate, RLE, 2-trailer\n");
    return 0;
}

int main(int argc, char **argv) {
    const char *dir = (argc > 1) ? argv[1] : "docs/pdf";
    pdf_catalog_t cat;
    int n = pdf_catalog_load(dir, &cat);
    if (n != 10) {
        fprintf(stderr, "FAIL: expected 10 catalog entries, got %d\n", n);
        return 1;
    }
    printf("[PDF-CORE-TEST] Loaded catalog: %d manuals\n", n);

    for (int i = 0; i < n; i++) {
        pdf_doc_t *doc = pdf_doc_open(cat.items[i].path);
        if (!doc) {
            fprintf(stderr, "FAIL: could not open %s\n", cat.items[i].path);
            return 1;
        }
        if (doc->num_pages != cat.items[i].pages) {
            fprintf(stderr, "FAIL: %s page mismatch: parsed=%d catalog=%d\n",
                    cat.items[i].filename, doc->num_pages, cat.items[i].pages);
            pdf_doc_close(doc);
            return 1;
        }
        if (doc->num_outlines <= 0) {
            fprintf(stderr, "FAIL: %s has 0 outlines\n", cat.items[i].filename);
            pdf_doc_close(doc);
            return 1;
        }
        pdf_doc_ensure_page(doc, 0);
        if (doc->pages[0].num_runs < 10) {
            fprintf(stderr, "FAIL: %s page 0 has too few text runs (%d)\n",
                    cat.items[i].filename, doc->pages[0].num_runs);
            pdf_doc_close(doc);
            return 1;
        }
        printf("  [OK] %s: pages=%d outlines=%d p0_runs=%d p0_rects=%d p0_links=%d\n",
               cat.items[i].filename, doc->num_pages, doc->num_outlines,
               doc->pages[0].num_runs, doc->pages[0].num_rects, doc->pages[0].num_links);
        pdf_doc_close(doc);
    }

    const char *queries[] = {"toolbar.library", "amigaconv", "GDrive", "SetCPU", "AmI x64"};
    for (int q = 0; q < 5; q++) {
        pdf_search_hit_t hits[64];
        int nh = pdf_catalog_search(&cat, queries[q], hits, 64);
        if (nh <= 0) {
            fprintf(stderr, "FAIL: cross-manual search '%s' returned 0 hits\n", queries[q]);
            return 1;
        }
        printf("  [SEARCH] '%s' -> %d hit(s) (first: [%s] p.%d)\n",
               queries[q], nh, hits[0].doc_title, hits[0].page_idx + 1);
    }

    if (test_proportional_and_strokes() != 0) return 1;
    if (test_rotations_and_links() != 0) return 1;
    if (test_parser_stress() != 0) return 1;

    /* Regression test: partial search highlight on white text over dark-blue rect */
    {
        const char *hl_pdf =
            "%PDF-1.4\n"
            "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
            "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n"
            "3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 400 120] /Contents 4 0 R >> endobj\n"
            "4 0 obj << /Length 134 >> stream\n"
            "0.08 0.20 0.40 rg 10 10 380 100 re f\n"
            "BT /F2 18 Tf 1.0 1.0 1.0 rg 1 0 0 1 20 50 Tm (MATCH_WHITE_SUFFIX_TEST) Tj ET\n"
            "endstream endobj\n"
            "trailer << /Root 1 0 R >>\n%%EOF\n";
        if (write_file("/tmp/pdf_test_hlcol.pdf", hl_pdf, strlen(hl_pdf)) != 0) return 1;
        pdf_doc_t *dh = pdf_doc_open("/tmp/pdf_test_hlcol.pdf");
        if (!dh) { fprintf(stderr, "FAIL: open hlcol pdf\n"); return 1; }
        uint32_t *hfb = (uint32_t *)calloc(800U * 240U, 4U);
        pdf_render_opts_t ho = {100, 0, PDF_THEME_LIGHT, 0, 0, "MATCH", 0, 0, PDF_FIT_WIDTH};
        pdf_render_metrics_t hm;
        pdf_render_page(hfb, 800, 240, 0, 0, 800, 240, dh, 0, &ho, &hm);
        int amber_px = 0, dark_on_amber = 0, white_suffix_px = 0;
        for (int y = 0; y < 240; y++) {
            for (int x = 0; x < 800; x++) {
                uint32_t c = hfb[y * 800 + x];
                int r = (int)((c >> 16) & 0xFFU);
                int g = (int)((c >> 8) & 0xFFU);
                int b = (int)(c & 0xFFU);
                if (x < 220) {
                    if (r > 230 && g > 160 && b < 40) amber_px++;
                    if (r < 60 && g < 60 && b < 60) dark_on_amber++;
                } else if (x > 260 && x < 700) {
                    if (r > 220 && g > 220 && b > 220) white_suffix_px++;
                }
            }
        }
        free(hfb);
        pdf_doc_close(dh);
        if (amber_px < 100 || dark_on_amber < 20 || white_suffix_px < 80) {
            fprintf(stderr, "FAIL: partial highlight colors amber=%d dark=%d white_suffix=%d\n",
                    amber_px, dark_on_amber, white_suffix_px);
            return 1;
        }
        printf("  [OK] Partial highlight ink: amber=%d dark_in_hit=%d white_suffix=%d\n",
               amber_px, dark_on_amber, white_suffix_px);
    }

    /* Smoke-test page, bleed & thumbnail rendering */
    pdf_doc_t *d0 = pdf_doc_open(cat.items[0].path);
    pdf_doc_t *d9 = pdf_doc_open(cat.items[9].path);
    if (test_clipping_and_bleed(d9) != 0) { pdf_doc_close(d0); pdf_doc_close(d9); return 1; }
    uint32_t *fb = (uint32_t *)calloc(800U * 600U, 4U);
    pdf_render_opts_t opts = {100, 0, PDF_THEME_LIGHT, 0, 0, "SetCPU", -1, -1, PDF_FIT_WIDTH};
    pdf_render_metrics_t m;
    pdf_render_page(fb, 800, 600, 0, 0, 800, 600, d0, 1, &opts, &m);
    pdf_render_thumb(fb, 800, 600, 4, 4, 80, 104, d0, 0, PDF_THEME_NIGHT);
    int non_zero = 0;
    for (int i = 0; i < 800 * 600; i++) if (fb[i] != 0) non_zero++;
    free(fb);
    pdf_doc_close(d0);
    pdf_doc_close(d9);
    if (non_zero < 100000) {
        fprintf(stderr, "FAIL: render output too sparse (%d px)\n", non_zero);
        return 1;
    }
    printf("[PDF-CORE-TEST] PASS (all 10 PDFs, spacing, strokes, bleed, 4 rotations, highlight ink, stress parser OK)\n");
    return 0;
}
