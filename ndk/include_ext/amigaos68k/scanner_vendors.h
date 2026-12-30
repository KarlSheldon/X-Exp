#ifndef LIBRARIES_SCANNER_VENDORS_H
#define LIBRARIES_SCANNER_VENDORS_H

#include "exec/types.h"
#include <stdint.h>

/* Clean-room Canon, HP & Epson USB/WiFi Scanner Driver API,
 * 10-Format Picture Encoders, Direct PDF & Copy-to-Printer Support.
 * Freestanding & MSVC C11 safe (zero floats, zero VLAs, zero POSIX deps). */

/* Scanner driver IDs */
#define SCAN_DRV_EPSON_ESCI   0U
#define SCAN_DRV_EPSON_ESCL   1U
#define SCAN_DRV_HP_SCL       2U
#define SCAN_DRV_HP_ESCL      3U
#define SCAN_DRV_CANON_PIXMA  4U
#define SCAN_DRV_CANON_ESCL   5U
#define SCAN_DRV_MAX          5U

/* Scanner transports */
#define SCAN_TRANS_USB        0U
#define SCAN_TRANS_WIFI_ESCL  1U
#define SCAN_TRANS_WIFI_BJNP  2U
#define SCAN_TRANS_VIRTUAL    3U
#define SCAN_TRANS_MAX        3U

/* Scanner vendors */
#define SCAN_VENDOR_EPSON     1U
#define SCAN_VENDOR_HP        2U
#define SCAN_VENDOR_CANON     3U

/* Scan color modes */
#define SCAN_MODE_COLOR       0U /* 24-bit RGB */
#define SCAN_MODE_GRAY        1U /* 8-bit Grayscale */
#define SCAN_MODE_BW          2U /* 1-bit B&W threshold/dither */

/* All 10 supported GID_PICTURE DataType output formats */
#define DT_PIC_FMT_PNG        0U
#define DT_PIC_FMT_JPEG       1U
#define DT_PIC_FMT_BMP        2U
#define DT_PIC_FMT_ILBM       3U
#define DT_PIC_FMT_GIF        4U
#define DT_PIC_FMT_WEBP       5U
#define DT_PIC_FMT_TGA        6U
#define DT_PIC_FMT_PNM        7U
#define DT_PIC_FMT_QOI        8U
#define DT_PIC_FMT_ICO        9U
#define DT_PIC_FMT_COUNT      10U

/* Standard scanner network ports */
#define SCAN_PORT_ESCL        8080U
#define SCAN_PORT_ESCL_STD    80U
#define SCAN_PORT_BJNP_SCAN   8612U
#define SCAN_PORT_MDNS        5353U

/* scanner.device v40.1 extended commands */
#define SCAN_CMD_GETINFO      0x8101U
#define SCAN_CMD_DISCOVER     0x8102U
#define SCAN_CMD_ACQUIRE      0x8103U
#define SCAN_CMD_GETPREFS     0x8104U
#define SCAN_CMD_SETPREFS     0x8105U

typedef struct scan_prefs {
    uint8_t  driver_id;          /* SCAN_DRV_* */
    uint8_t  transport;          /* SCAN_TRANS_* */
    uint8_t  color_mode;         /* SCAN_MODE_* */
    uint8_t  out_format;         /* DT_PIC_FMT_* */
    uint16_t dpi;                /* 75, 150, 300, 600 */
    uint16_t net_port;           /* eSCL HTTP port or BJNP 8612 */
    int8_t   brightness;         /* -50..+50 */
    int8_t   contrast;           /* -50..+50 */
    uint8_t  keep_aspect;        /* 1 = lock aspect ratio on pixel scale */
    uint8_t  preview_before_copy;/* 1 = open Print Preview & Output Requester */
    uint8_t  copy_printer_drv;   /* PRN_DRV_* (0..9) */
    uint8_t  copy_printer_trans; /* PRN_TRANS_* (0..4) */
    uint16_t copy_printer_port;  /* TCP/IPP/BJNP port for copy printer */
    uint16_t out_scale_w;        /* 0 = keep crop width */
    uint16_t out_scale_h;        /* 0 = keep crop height */
    char     net_host[64];       /* WiFi scanner IP/host */
    char     copy_printer_host[64];
    char     output_path[96];
} scan_prefs_t;

typedef struct scan_discovered {
    uint8_t  transport;          /* SCAN_TRANS_* */
    uint8_t  vendor;             /* SCAN_VENDOR_* */
    uint8_t  rec_driver;         /* SCAN_DRV_* */
    uint8_t  online;
    uint16_t usb_vid;
    uint16_t usb_pid;
    uint16_t port;
    uint16_t pad0;
    char     host[64];
    char     model[48];
    char     mfg[24];
    char     proto[24];
} scan_discovered_t;

typedef struct scan_crop_rect {
    uint32_t x;
    uint32_t y;
    uint32_t w;
    uint32_t h;
} scan_crop_rect_t;

typedef struct scan_image {
    uint32_t w;
    uint32_t h;
    uint8_t  mode;               /* SCAN_MODE_* */
    uint8_t  pad[3];
    ULONG   *argb;
} scan_image_t;

/* Metadata helpers */
const char *scan_driver_name(uint8_t driver_id);
const char *scan_transport_name(uint8_t transport);
const char *scan_mode_name(uint8_t mode);
const char *dt_pic_fmt_name(uint8_t fmt);
const char *dt_pic_fmt_ext(uint8_t fmt);
int         dt_pic_fmt_from_name(const char *name);

/* Clean-room image crop/scale/tone + 10-format DataType picture encoders */
int dt_pic_crop_scale(const ULONG *src_argb, uint32_t src_w, uint32_t src_h,
                      const scan_crop_rect_t *crop,
                      uint32_t dst_w, uint32_t dst_h, BOOL keep_aspect,
                      uint8_t color_mode, int8_t brightness, int8_t contrast,
                      ULONG **out_argb, uint32_t *out_w, uint32_t *out_h);

int dt_encode_picture(uint8_t fmt, const ULONG *argb, uint32_t w, uint32_t h,
                      uint8_t color_mode, UBYTE **out_buf, ULONG *out_len);

/* Scanner preferences, discovery, acquisition, PDF & copy-to-printer */
void scan_prefs_get(scan_prefs_t *out);
void scan_prefs_set(const scan_prefs_t *in);
int  scan_prefs_load(void);
int  scan_prefs_save(BOOL save_envarc);

int  scan_mdns_build_query(uint16_t tx_id, uint8_t *out_buf, uint32_t max_len);
int  scan_mdns_parse_response(const uint8_t *pkt, uint32_t len,
                              scan_discovered_t *out_list, int max_out);
int  scan_escl_build_job_xml(uint32_t dpi, uint8_t mode, uint32_t w, uint32_t h,
                             char *out_buf, uint32_t max_len);
int  scan_escl_parse_caps(const char *xml, scan_discovered_t *out);
int  scan_bjnp_build_packet(uint8_t type, uint8_t cmd, uint32_t seq, uint16_t sess,
                            const uint8_t *payload, uint32_t plen,
                            uint8_t **out_buf, uint32_t *out_len);
int  scan_bjnp_parse_packet(const uint8_t *buf, uint32_t len,
                            uint8_t *type_out, uint8_t *cmd_out,
                            uint32_t *seq_out, uint16_t *sess_out,
                            const uint8_t **payload_out, uint32_t *plen_out);
int  scan_build_usb_cmd(uint8_t driver_id, uint32_t w, uint32_t h,
                        uint8_t mode, uint32_t dpi, char *out_buf, uint32_t max_len);

int  scan_discover_all(const char *probe_host, uint16_t probe_port,
                       scan_discovered_t *out_list, int max_out);
int  scan_acquire_image(const scan_prefs_t *prefs, BOOL is_preview,
                        scan_image_t *out_img, char *status_out, uint32_t status_sz);
int  scan_save_format_file(const ULONG *argb, uint32_t w, uint32_t h,
                           uint8_t color_mode, uint8_t fmt, const char *path,
                           ULONG *out_bytes);
int  scan_save_pdf_file(const ULONG *argb, uint32_t w, uint32_t h,
                        uint8_t color_mode, const char *path,
                        ULONG *out_bytes);
int  scan_copy_to_printer(const ULONG *argb, uint32_t w, uint32_t h,
                          const scan_prefs_t *prefs, char *status_out, uint32_t status_sz);
LONG scanner_dev_dispatch(struct IORequest *ior);

/* scanner.device v40.1 LVO entry points (-42..-84, LVO1..LVO4) */
#ifndef _INLINE_SCANNER_H
void Scan_GetPrefs(scan_prefs_t *out);
void Scan_SetPrefs(const scan_prefs_t *in);
LONG Scan_Discover(const char *probe_host, scan_discovered_t *out_list, LONG max_out);
LONG Scan_Acquire(const scan_prefs_t *prefs, scan_image_t *out_img);
LONG Scan_CropScale(const scan_image_t *src, const scan_crop_rect_t *crop,
                    const scan_prefs_t *prefs, scan_image_t *out_img);
LONG Scan_SaveFormat(const scan_image_t *img, const char *path, ULONG fmt);
LONG Scan_SavePDF(const scan_image_t *img, const char *path);
LONG Scan_CopyToPrinter(const scan_image_t *img, const scan_prefs_t *prefs);
#endif /* !_INLINE_SCANNER_H */

#endif /* LIBRARIES_SCANNER_VENDORS_H */
