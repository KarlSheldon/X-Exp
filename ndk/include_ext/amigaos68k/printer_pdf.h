#ifndef AMIGAOS68K_PRINTER_PDF_H
#define AMIGAOS68K_PRINTER_PDF_H

#include <stdint.h>

/* AmigaOS68k Default Graphics PDF 1.4 Printer Driver Preferences (FORM PREF/PRNT) */
#define PRN_DRV_GRAPHICS_PDF 0U
#define PRN_DRV_ESCP2        1U
#define PRN_DRV_POSTSCRIPT   2U
#define PRN_DRV_RAW_TEXT     3U

#define PRN_PAPER_A4         0U
#define PRN_PAPER_LETTER     1U
#define PRN_PAPER_FANFOLD    2U

#define PRN_COLOR_AUTO_RGB   0U
#define PRN_COLOR_GRAY8      1U
#define PRN_COLOR_MONO1      2U
#define PRN_COLOR_FORCE_RGB  3U

#define PRN_DITHER_BAYER     0U
#define PRN_DITHER_THRESHOLD 1U
#define PRN_DITHER_HALFTONE  2U

typedef struct amiga_prn_prefs {
    uint8_t driver_mode;
    uint8_t paper_size;
    uint8_t orientation;
    uint8_t quality;
    uint8_t color_mode;
    uint8_t dither_mode;
    uint8_t margin_pt;
    uint8_t copies;
    uint8_t preview;
    uint8_t reserved[3];
    char    output_path[128]; /* Default: "/tmp/PrintSpool/output.pdf" */
} amiga_prn_prefs_t;

#endif /* AMIGAOS68K_PRINTER_PDF_H */
