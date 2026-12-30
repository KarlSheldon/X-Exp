#ifndef AIXPACKER_H
#define AIXPACKER_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define AIXPACKER_VERSION "1.0"

typedef enum aix_fmt {
    FMT_UNKNOWN = 0,
    FMT_ZIP,
    FMT_7Z,
    FMT_LHA,
    FMT_LHZ,
    FMT_RAR,
    FMT_TAR,
    FMT_TAR_GZ,
    FMT_TAR_BZ2,
    FMT_TAR_XZ,
    FMT_TAR_ZST,
    FMT_GZ,
    FMT_BZ2,
    FMT_XZ,
    FMT_ZST,
    FMT_DMS,
    FMT_PP20,
    FMT_XPK
} aix_fmt_t;

typedef struct aix_buf {
    uint8_t *data;
    size_t   len;
    size_t   cap;
} aix_buf_t;

typedef struct aix_item {
    char     *name;       /* normalized relative archive entry name */
    uint8_t  *data;       /* NULL for directories */
    size_t    len;
    uint32_t  mode;
    uint32_t  mtime;
    bool      is_dir;
} aix_item_t;

typedef struct aix_entry {
    char      name[256];
    uint64_t  uncomp_size;
    uint64_t  comp_size;
    uint32_t  crc32;
    char      method[20];
    bool      is_dir;
    uint8_t  *data;       /* populated only on extract/test if requested */
} aix_entry_t;

typedef struct aix_opts {
    int       level;      /* 0=store, 1..9 compression level (default 6) */
    bool      recurse;
    bool      overwrite;
    bool      verbose;
    bool      quiet;
    bool      keep_input;
    bool      flat;       /* 'e' command: strip directory path */
    bool      test_only;
    bool      list_only;
    bool      info_only;
    const char *dest_dir;
    const char *password;
    const char *exclude_pat;
} aix_opts_t;

/* Buffer & endian helpers */
int  aix_buf_reserve(aix_buf_t *b, size_t add);
int  aix_buf_put(aix_buf_t *b, const void *src, size_t n);
int  aix_buf_put_u8(aix_buf_t *b, uint8_t v);
void aix_buf_free(aix_buf_t *b);

static inline uint16_t rd_le16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint16_t rd_be16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static inline uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static inline void wr_le16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void wr_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline void wr_be16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static inline void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

/* Checksums */
uint32_t aix_crc32(const uint8_t *d, size_t n);
uint32_t aix_crc32_update(uint32_t crc, const uint8_t *d, size_t n);
uint16_t aix_crc16_arc(const uint8_t *d, size_t n);   /* LHA CRC-16 (poly 0xA001) */
uint16_t aix_crc16_ccitt(const uint8_t *d, size_t n); /* DMS CRC-16 (poly 0xA001 / DMS table) */

/* File & path helpers */
uint8_t *aix_read_file(const char *path, size_t *out_len);
int      aix_write_file(const char *path, const uint8_t *data, size_t len, bool overwrite);
int      aix_mkdir_p(const char *path);
bool     aix_sanitize_rel(const char *in, char *out, size_t cap, bool flat);
int      aix_write_extracted(const char *dest_dir, const char *raw_name, bool is_dir,
                             const uint8_t *data, size_t len, const aix_opts_t *opt);
const char *aix_basename(const char *p);
int      aix_strcasecmp(const char *a, const char *b);
int      aix_strncasecmp(const char *a, const char *b, size_t n);
const char *aix_fmt_name(aix_fmt_t f);
aix_fmt_t aix_fmt_from_str(const char *s);
aix_fmt_t aix_detect_fmt_mem(const uint8_t *d, size_t len, const char *name_hint);

/* Standard codecs (ZIP, 7z, TAR, GZ, BZ2, XZ, ZST) */
int aix_zip_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n);
int aix_zip_create(const aix_item_t *items, int count, const aix_opts_t *opt, aix_buf_t *out);

int aix_7z_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n);
int aix_7z_create(const aix_item_t *items, int count, const aix_opts_t *opt, aix_buf_t *out);

int aix_tar_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n);
int aix_tar_create(const aix_item_t *items, int count, aix_buf_t *out);

int aix_gz_compress(const uint8_t *in, size_t len, const char *fname, int level, aix_buf_t *out);
int aix_gz_decompress(const uint8_t *in, size_t len, aix_buf_t *out, char *fname, size_t fn_cap);

int aix_bz2_compress(const uint8_t *in, size_t len, int level, aix_buf_t *out);
int aix_bz2_decompress(const uint8_t *in, size_t len, aix_buf_t *out);

int aix_xz_compress(const uint8_t *in, size_t len, int level, aix_buf_t *out);
int aix_xz_decompress(const uint8_t *in, size_t len, aix_buf_t *out);

int aix_zst_compress(const uint8_t *in, size_t len, int level, aix_buf_t *out);
int aix_zst_decompress(const uint8_t *in, size_t len, aix_buf_t *out);

/* Amiga & RAR codecs (LHA/LZH/LHZ, RAR5, DMS, PowerPacker PP20, XPK) */
int aix_lha_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n);
int aix_lha_create(const aix_item_t *items, int count, const aix_opts_t *opt, aix_buf_t *out);

int aix_rar_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n);
int aix_rar_create(const aix_item_t *items, int count, const aix_opts_t *opt, aix_buf_t *out);

int aix_dms_read(const uint8_t *d, size_t len, const char *dest_file_or_dir, const aix_opts_t *opt, int *out_n);
int aix_dms_create(const uint8_t *adf, size_t adf_len, const char *label, const aix_opts_t *opt, aix_buf_t *out);

int aix_pp20_decompress(const uint8_t *in, size_t len, aix_buf_t *out);
int aix_pp20_compress(const uint8_t *in, size_t len, int level, aix_buf_t *out);
int aix_xpk_info(const uint8_t *in, size_t len, const aix_opts_t *opt);

#endif /* AIXPACKER_H */
