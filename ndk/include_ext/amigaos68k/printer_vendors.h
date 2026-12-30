#ifndef LIBRARIES_PRINTER_VENDORS_H
#define LIBRARIES_PRINTER_VENDORS_H

#include "exec/types.h"
#include <stdint.h>

/* Clean-room Epson, HP, and Canon USB & WiFi Printer Driver API
 * Freestanding-safe (zero libc float/%f, zero VLAs, zero POSIX deps). */

/* Printer driver IDs (0..3 match legacy AmigaOS68k printer.prefs values) */
#define PRN_DRV_PDF          0U
#define PRN_DRV_ESCP2        1U
#define PRN_DRV_PS           2U
#define PRN_DRV_RAW          3U
#define PRN_DRV_EPSON_ESCP2  4U
#define PRN_DRV_EPSON_ESCPR  5U
#define PRN_DRV_HP_PCL3      6U
#define PRN_DRV_HP_PCL5      7U
#define PRN_DRV_CANON_BJC    8U
#define PRN_DRV_CANON_PWG    9U
#define PRN_DRV_MAX          9U

/* Printer transport IDs */
#define PRN_TRANS_FILE         0U
#define PRN_TRANS_USB          1U
#define PRN_TRANS_WIFI_IPP     2U
#define PRN_TRANS_WIFI_RAW9100 3U
#define PRN_TRANS_WIFI_BJNP    4U
#define PRN_TRANS_MAX          4U

/* Printer vendor IDs and standard USB Vendor IDs */
#define PRN_VENDOR_GENERIC   0U
#define PRN_VENDOR_EPSON     1U
#define PRN_VENDOR_HP        2U
#define PRN_VENDOR_CANON     3U

#define PRN_USB_VID_EPSON    0x04B8U
#define PRN_USB_VID_HP       0x03F0U
#define PRN_USB_VID_CANON    0x04A9U

/* Standard network printing ports */
#define PRN_PORT_IPP         631U
#define PRN_PORT_RAW9100     9100U
#define PRN_PORT_BJNP        8611U
#define PRN_PORT_MDNS        5353U

/* IPP/2.0 operation IDs */
#define PRN_IPP_OP_PRINT_JOB      0x0002U
#define PRN_IPP_OP_GET_PRN_ATTRS  0x000BU

/* Canon BJNP command codes */
#define PRN_BJNP_CMD_DISCOVER   0x01U
#define PRN_BJNP_CMD_JOB_START  0x10U
#define PRN_BJNP_CMD_JOB_END    0x11U
#define PRN_BJNP_CMD_STATUS     0x20U
#define PRN_BJNP_CMD_PRINT      0x21U

/* Vendor PDL encoder options (mirrors prn_pdf_opts_t layout) */
typedef struct prn_pdl_opts {
    uint8_t     driver_mode;  /* PRN_DRV_* */
    uint8_t     paper_size;   /* 0=A4, 1=US Letter, 2=Fanfold */
    uint8_t     orientation;  /* 0=Portrait, 1=Landscape */
    uint8_t     quality;      /* 0=Draft (150 DPI), 1=High (300 DPI) */
    uint8_t     color_mode;   /* 0=Auto RGB/Mono, 1=Gray8, 2=Mono1, 3=Force RGB */
    uint8_t     dither_mode;  /* 0=Bayer 4x4, 1=Threshold, 2=Halftone */
    uint8_t     margin_pt;    /* 12..90 pt (default 36) */
    uint8_t     copies;       /* 1..5 */
    const char *title;
} prn_pdl_opts_t;

typedef struct prn_pdl_job {
    uint8_t  driver_mode;
    uint8_t  vendor;
    uint8_t  is_mono;
    uint8_t  bpc;
    uint8_t  is_text;
    uint8_t  copies;
    uint16_t dpi;
    uint32_t img_w;
    uint32_t img_h;
    uint32_t out_bytes;
    char     fmt_name[24];
} prn_pdl_job_t;

typedef struct prn_discovered {
    uint8_t  transport;     /* PRN_TRANS_* */
    uint8_t  vendor;        /* PRN_VENDOR_* */
    uint8_t  rec_driver;    /* PRN_DRV_* */
    uint8_t  online;        /* 1=online, 0=offline/unknown */
    uint16_t usb_vid;
    uint16_t usb_pid;
    uint16_t port;
    uint8_t  status_byte;
    uint8_t  pad0;
    char     host[64];      /* IPv4/host for WiFi, "USB" or "SPOOL" otherwise */
    char     uri_path[64];  /* e.g. "/ipp/print" */
    char     mfg[32];
    char     model[48];
    char     pdl_hint[64];
    char     raw_id[192];
} prn_discovered_t;

typedef struct prn_ipp_status {
    uint16_t status_code;
    uint16_t pad0;
    uint32_t request_id;
    uint32_t printer_state; /* 3=idle, 4=processing, 5=stopped */
    uint32_t job_id;
    uint32_t job_state;
    char     doc_formats[96];
    char     state_reason[64];
    char     printer_name[64];
    char     make_model[64];
} prn_ipp_status_t;

/* Metadata & IEEE-1284 helpers */
uint8_t     prn_vendor_from_usb_vid(uint16_t vid);
uint8_t     prn_vendor_from_string(const char *s);
const char *prn_vendor_name(uint8_t vendor);
const char *prn_vendor_driver_name(uint8_t driver_mode);
const char *prn_vendor_driver_ext(uint8_t driver_mode);
const char *prn_vendor_transport_name(uint8_t transport);
const char *prn_vendor_mime_type(uint8_t driver_mode);
uint8_t     prn_recommend_driver(uint8_t vendor, const char *pdl_hint, uint8_t transport);
int         prn_parse_ieee1284_id(const char *id_str, prn_discovered_t *out);

/* Clean-room vendor PDL encoders (raster + text, colour + mono) */
int prn_vendor_encode_image(const ULONG *argb, uint32_t w, uint32_t h,
                            const prn_pdl_opts_t *opts,
                            uint8_t **out_buf, uint32_t *out_len,
                            prn_pdl_job_t *job_out);

int prn_vendor_encode_text(const char *text, uint32_t len,
                           const prn_pdl_opts_t *opts,
                           uint8_t **out_buf, uint32_t *out_len,
                           prn_pdl_job_t *job_out);

int prn_vendor_encode_file(const char *src_path, const uint8_t *raw_data, uint32_t raw_len,
                           const prn_pdl_opts_t *opts,
                           uint8_t **out_buf, uint32_t *out_len,
                           prn_pdl_job_t *job_out);

/* Universal Print Preview metadata & renderer (all 10 drivers) */
typedef struct prn_preview_info {
    uint8_t  driver_mode;
    uint8_t  is_mono;
    uint8_t  bpc;
    uint8_t  is_text;
    uint16_t dpi;
    uint16_t pages;
    uint32_t page_w_pt;
    uint32_t page_h_pt;
    uint32_t img_w;
    uint32_t img_h;
    uint32_t est_bytes;
    char     title[96];
    char     driver_name[32];
} prn_preview_info_t;

int prn_vendor_render_preview(const char *src_path, const uint8_t *raw_data, uint32_t raw_len,
                              const ULONG *src_argb, uint32_t src_w, uint32_t src_h,
                              const prn_pdl_opts_t *opts,
                              prn_preview_info_t *info_out,
                              ULONG **out_argb, uint32_t *out_w, uint32_t *out_h,
                              char **out_text, uint32_t *out_text_len);

/* Protocol codecs (available in both freestanding ROM and host unit tests) */
int prn_ipp_build_get_attrs(const char *uri, uint32_t req_id,
                            uint8_t **out_buf, uint32_t *out_len);
int prn_ipp_build_print_job(const char *uri, uint32_t req_id,
                            const char *job_name, const char *doc_format,
                            const uint8_t *doc_data, uint32_t doc_len,
                            uint8_t **out_buf, uint32_t *out_len);
int prn_ipp_parse_response(const uint8_t *buf, uint32_t len, prn_ipp_status_t *out);

int prn_bjnp_build_packet(uint8_t type, uint8_t cmd, uint32_t seq, uint16_t session_id,
                          const uint8_t *payload, uint32_t payload_len,
                          uint8_t **out_buf, uint32_t *out_len);
int prn_bjnp_parse_packet(const uint8_t *buf, uint32_t len,
                          uint8_t *type_out, uint8_t *cmd_out,
                          uint32_t *seq_out, uint16_t *session_out,
                          const uint8_t **payload_out, uint32_t *payload_len_out);

int prn_mdns_build_query(const char *service_name, uint16_t tx_id,
                         uint8_t *out_buf, uint32_t max_len);
int prn_mdns_parse_response(const uint8_t *pkt, uint32_t len,
                            prn_discovered_t *out_list, int max_out);

/* Live USB & WiFi transports (stubbed cleanly on non-freestanding host tests) */
int prn_usb_query_device(prn_discovered_t *out);
int prn_wifi_ipp_query(const char *host, uint16_t port, const char *ipp_path,
                       prn_ipp_status_t *out_status);
int prn_wifi_ipp_print(const char *host, uint16_t port, const char *ipp_path,
                       const char *doc_format, const char *job_name,
                       const uint8_t *doc_data, uint32_t doc_len,
                       prn_ipp_status_t *out_status);
int prn_wifi_raw9100_send(const char *host, uint16_t port,
                          const uint8_t *data, uint32_t len);
int prn_wifi_bjnp_query(const char *host, uint16_t port, prn_discovered_t *out_dev);
int prn_wifi_bjnp_print(const char *host, uint16_t port, const char *job_name,
                        const uint8_t *data, uint32_t len);
int prn_discover_all(const char *probe_host, prn_discovered_t *out_list, int max_out);

#endif /* LIBRARIES_PRINTER_VENDORS_H */
