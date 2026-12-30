#ifndef LIBRARIES_PRINTER_PDF_H
#define LIBRARIES_PRINTER_PDF_H

#include "exec/types.h"
#include <stdint.h>

/* Clean-room Graphics PDF 1.4 Printer Driver API
 * Supports both colour (RGB24 /DeviceRGB) and monochrome (8-bit /DeviceGray
 * and 1-bit Bayer-dithered /DeviceGray) image and multi-page text PDFs, with
 * standard /RunLengthDecode compression and round-trip preview decoding. */

#define PRN_PDF_PAPER_A4       0U  /* 595 x 842 pt */
#define PRN_PDF_PAPER_LETTER   1U  /* 612 x 792 pt */
#define PRN_PDF_PAPER_FANFOLD  2U  /* 612 x 792 pt */

#define PRN_PDF_ORIENT_PORTRAIT   0U
#define PRN_PDF_ORIENT_LANDSCAPE  1U

#define PRN_PDF_COLOR_AUTO_RGB   0U  /* Auto: RGB24 if chromatic, Gray8 if gray, Mono1 if pure B&W */
#define PRN_PDF_COLOR_GRAY8      1U  /* Force monochrome 8-bit grayscale */
#define PRN_PDF_COLOR_MONO1      2U  /* Force monochrome 1-bit B&W (ordered/threshold/halftone) */
#define PRN_PDF_COLOR_FORCE_RGB  3U  /* Force 24-bit DeviceRGB */

#define PRN_PDF_DITHER_ORDERED   0U  /* 4x4 Bayer ordered dither */
#define PRN_PDF_DITHER_THRESHOLD 1U  /* Flat 50% (128) threshold */
#define PRN_PDF_DITHER_HALFTONE  2U  /* 4x4 clustered-dot halftone */

typedef struct prn_pdf_opts {
    uint8_t     paper_size;
    uint8_t     orientation;
    uint8_t     quality;     /* 0=Draft, 1=Letter/High */
    uint8_t     color_mode;  /* PRN_PDF_COLOR_* */
    uint8_t     dither_mode; /* PRN_PDF_DITHER_* */
    uint8_t     margin_pt;   /* 0=default 36pt; clamped 12..90 */
    uint8_t     copies;      /* 0/1=1 copy; clamped 1..5 */
    uint8_t     pad0;
    const char *title;
} prn_pdf_opts_t;

typedef struct prn_pdf_result {
    uint32_t pdf_bytes;
    uint32_t page_w_pt;
    uint32_t page_h_pt;
    uint32_t img_w;
    uint32_t img_h;
    uint8_t  is_mono;     /* 1 = /DeviceGray (or mono text), 0 = /DeviceRGB */
    uint8_t  bpc;         /* 1 or 8 */
    uint8_t  is_text;     /* 1 = text PDF, 0 = raster graphics PDF */
    uint8_t  compressed;  /* 1 = /RunLengthDecode used */
    uint16_t pages;
    uint16_t pad;
    char     title[96];
} prn_pdf_result_t;

int prn_pdf_build_image(const ULONG *argb, uint32_t w, uint32_t h,
                        const prn_pdf_opts_t *opts,
                        uint8_t **out_pdf, uint32_t *out_len,
                        prn_pdf_result_t *res);

int prn_pdf_build_text(const char *text, uint32_t len,
                       const prn_pdf_opts_t *opts,
                       uint8_t **out_pdf, uint32_t *out_len,
                       prn_pdf_result_t *res);

int prn_pdf_print_file(const char *src_path, const uint8_t *raw_data, uint32_t raw_len,
                       const char *out_pdf_path, const prn_pdf_opts_t *opts,
                       prn_pdf_result_t *res);

int prn_pdf_build_testpage_argb(ULONG **out_argb, uint32_t *out_w, uint32_t *out_h);

int prn_pdf_print_testpage(const char *out_pdf_path, const prn_pdf_opts_t *opts,
                           prn_pdf_result_t *res);

int prn_pdf_inspect(const uint8_t *pdf, uint32_t len, prn_pdf_result_t *out_info);

int prn_pdf_decode_preview(const uint8_t *pdf, uint32_t len,
                           prn_pdf_result_t *out_info,
                           ULONG **out_argb, uint32_t *out_w, uint32_t *out_h,
                           char **out_text, uint32_t *out_text_len);

const char *prn_pdf_color_label(uint8_t is_mono, uint8_t bpc);

#endif /* LIBRARIES_PRINTER_PDF_H */
