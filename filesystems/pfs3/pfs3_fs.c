#include "vfs_fs.h"

/* Clean-room Amiga PFS3 (Professional File System 3 - Primary System Filesystem)
 * Features:
 *   - Authentic big-endian PFS\3 (0x50465303) rootblock & magic
 *   - Full 64-bit sector addressing (TD64/NSD64 >4 GiB support)
 *   - Hierarchical directories, 107-char filenames, Amiga filenotes & protection bits
 *   - POSIX extended metadata (mode/uid/gid/mtime/symlinks) stored cleanly per inode
 *   - .deldir support, atomic root-generation commit, integrity checker (pfs3_check)
 *   - Works natively on both 68060 OS (SYS: / /) and host mkusbimg.py/tests!
 */

#define PFS3_MAGIC        0x50465303U /* "PFS\3" */
#define PFS3_EXT_MAGIC    0x50335831U /* "P3X1" inode table extension */
#define PFS3_MAX_INODES   2048U
#define PFS3_NAME_MAX     107U
#define PFS3_COMMENT_MAX  79U
#define PFS3_BLOCK_SIZE   512U

/* On-disk layout inside a PFS3 partition (sector 0..N-1):
 *   Sector 0..1 : Bootblock ("PFS\3" + checksum)
 *   Sector 2    : Primary RootBlock (big-endian, version, total_sectors, label, inode_lba, bmp_lba, data_lba, generation)
 *   Sector 3    : Backup RootBlock (mirrored atomic commit)
 *   Sector 4..  : Anode/Inode table (128 bytes/inode -> 4 inodes/sector)
 *                 Each inode holds: id, parent_id, type (0=free,1=file,2=dir,3=symlink),
 *                 mode, uid, gid, amiga_prot, mtime, size, start_sec, alloc_secs, name[108], comment[80]
 *                 (256 bytes/inode = 2 inodes/sector -> 1024 sectors for 2048 inodes)
 *   Data bitmap : 1 bit per 4 KiB cluster (8 sectors)
 *   Data clusters: contiguous / dynamically grown clusters with .deldir reservation
 */

#define PFS3_INODE_SIZE      256U
#define PFS3_INODES_PER_SEC  2U
#define PFS3_CLUSTER_SECS    8U   /* 4 KiB clusters */
#define PFS3_CLUSTER_BYTES   (PFS3_CLUSTER_SECS * PFS3_BLOCK_SIZE)

#define PFS3_TYPE_FREE       0U
#define PFS3_TYPE_FILE       1U
#define PFS3_TYPE_DIR        2U
#define PFS3_TYPE_SYMLINK    3U
#define PFS3_TYPE_DELETED    4U   /* .deldir soft-delete */

#define PFS3_EXTENT_MAX      8U
#define PFS3_HASH_BUCKETS    8192U

typedef struct {
    uint32_t generation;
    uint64_t total_sectors;
    uint32_t inode_table_lba;
    uint32_t inode_count;
    uint32_t bitmap_lba;
    uint32_t bitmap_secs;
    uint32_t data_lba;
    uint32_t total_clusters;
    uint32_t free_clusters;
    char     label[32];
    /* Cached inode table + bitmap (allocated by caller pool/heap) */
    uint8_t  *inode_buf;
    uint32_t  inode_buf_sz;
    int       inode_in_exec;
    uint8_t  *bmp_buf;
    uint8_t  *io_buf;      /* 4 KiB heap bounce buffer (keeps m68k stack small) */
    uint16_t *hash_head;   /* [PFS3_HASH_BUCKETS], 0 = empty */
    uint16_t *hash_next;   /* [inode_count], 0 = end */
    uint16_t *dir_head;    /* [inode_count], first child in dir */
    uint16_t *dir_next;    /* [inode_count], next sibling in dir */
    uint32_t  alloc_hint;
    int       defer_flush;
    int       meta_dirty;
    uint32_t  dirty_ino_lo;
    uint32_t  dirty_ino_hi;
    int       bmp_dirty;
} pfs3_priv_t;

/* Portable allocator hook so PFS3 compiles in both host libc & freestanding 68k kernel */
#ifdef PFS3_FREESTANDING
extern void    *k68_malloc(size_t n);
extern void     k68_free(void *p);
extern void    *exec_alloc_mem(uint32_t size, uint32_t flags);
extern void     exec_free_mem(void *ptr, uint32_t size);
extern uint32_t k68_rtc_now_sec(void);
#define FS_ALLOC(n)          k68_malloc(n)
#define FS_FREE(p)           k68_free(p)
#define FS_BIG_ALLOC(n)      exec_alloc_mem((uint32_t)(n), 0x00000004U) /* MEMF_FAST */
#define FS_BIG_FREE(p, sz)   exec_free_mem((p), (uint32_t)(sz))
static uint64_t pfs3_now_sec(void) { return (uint64_t)k68_rtc_now_sec(); }
#else
#include <stdlib.h>
#include <time.h>
#define FS_ALLOC(n)          calloc(1, (n))
#define FS_FREE(p)           free(p)
#define FS_BIG_ALLOC(n)      calloc(1, (n))
#define FS_BIG_FREE(p, sz)   ((void)(sz), free(p))
static uint64_t pfs3_now_sec(void) { return (uint64_t)time(NULL); }
#endif

static void p_zero(void *p, size_t n) { uint8_t *b = (uint8_t *)p; while (n--) *b++ = 0; }
static void p_copy(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d; const uint8_t *ss = (const uint8_t *)s;
    while (n--) *dd++ = *ss++;
}
static size_t p_slen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static int p_scmp_exact(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (uint8_t)*a - (uint8_t)*b;
}
static int p_scmp_ci(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a++, cb = *b++;
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return (uint8_t)ca - (uint8_t)cb;
    }
    return (uint8_t)*a - (uint8_t)*b;
}

/* Inode serialization (256 bytes big-endian): */
#define INO_OFF_TYPE     0
#define INO_OFF_PARENT   4
#define INO_OFF_MODE     8
#define INO_OFF_UID      12
#define INO_OFF_GID      16
#define INO_OFF_PROT     20
#define INO_OFF_MTIME    24
#define INO_OFF_SIZE     32
#define INO_OFF_NEXT     40
#define INO_OFF_EXT0     44  /* 4 extents x (u32 start, u32 count) = 32 bytes */
#define INO_MAX_EXTENTS  4
#define INO_OFF_NAME     76  /* 108 bytes (107 chars + NUL) */
#define INO_OFF_COMMENT  184 /* 72 bytes */

static inline uint8_t *ino_ptr(pfs3_priv_t *p, uint32_t ino) {
    return p->inode_buf + (size_t)ino * PFS3_INODE_SIZE;
}

static uint32_t pfs3_root_checksum(const uint8_t *rb) {
    uint32_t sum = 0x50465303U;
    for (int i = 0; i < 127; i++) sum = (sum * 33U) ^ fs_rd32be(rb + i * 4);
    return sum;
}

static void pfs3_mark_ino_dirty(pfs3_priv_t *p, uint32_t ino) {
    if (!p->meta_dirty) {
        p->meta_dirty = 1;
        p->dirty_ino_lo = ino;
        p->dirty_ino_hi = ino;
    } else {
        if (ino < p->dirty_ino_lo) p->dirty_ino_lo = ino;
        if (ino > p->dirty_ino_hi) p->dirty_ino_hi = ino;
    }
}

static int pfs3_flush_meta_now(fs_mount_t *m) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    if (!p->meta_dirty && !p->bmp_dirty) return 0;
    p->generation++;

    if (p->meta_dirty) {
        uint32_t s_lo = p->dirty_ino_lo / PFS3_INODES_PER_SEC;
        uint32_t s_hi = p->dirty_ino_hi / PFS3_INODES_PER_SEC;
        uint32_t max_s = (p->inode_count + PFS3_INODES_PER_SEC - 1) / PFS3_INODES_PER_SEC;
        if (s_hi >= max_s) s_hi = max_s - 1;
        if (s_lo <= s_hi) {
            uint32_t cnt = s_hi - s_lo + 1;
            if (fs_bdev_write(m->bdev, p->inode_table_lba + s_lo, cnt,
                              p->inode_buf + (size_t)s_lo * 512U) != 0) return -1;
        }
    }
    if (p->bmp_dirty) {
        if (fs_bdev_write(m->bdev, p->bitmap_lba, p->bitmap_secs, p->bmp_buf) != 0) return -1;
    }

    uint8_t rb[512];
    p_zero(rb, 512);
    fs_wr32be(rb + 0,  PFS3_MAGIC);
    fs_wr32be(rb + 4,  PFS3_EXT_MAGIC);
    fs_wr32be(rb + 8,  p->generation);
    fs_wr64be(rb + 12, p->total_sectors);
    fs_wr32be(rb + 20, p->inode_table_lba);
    fs_wr32be(rb + 24, p->inode_count);
    fs_wr32be(rb + 28, p->bitmap_lba);
    fs_wr32be(rb + 32, p->bitmap_secs);
    fs_wr32be(rb + 36, p->data_lba);
    fs_wr32be(rb + 40, p->total_clusters);
    fs_wr32be(rb + 44, p->free_clusters);
    size_t l = p_slen(p->label); if (l > 31) l = 31;
    p_copy(rb + 48, p->label, l);
    fs_wr32be(rb + 508, pfs3_root_checksum(rb));

    /* Atomic dual-rootblock commit: backup first, then primary */
    if (fs_bdev_write(m->bdev, 3, 1, rb) != 0) return -1;
    if (fs_bdev_write(m->bdev, 2, 1, rb) != 0) return -1;
    p->meta_dirty = 0;
    p->bmp_dirty = 0;
    return 0;
}

static int pfs3_flush_ino(fs_mount_t *m, uint32_t ino, int with_bmp) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    pfs3_mark_ino_dirty(p, ino);
    if (with_bmp) p->bmp_dirty = 1;
    if (p->defer_flush) return 0;
    return pfs3_flush_meta_now(m);
}

static void pfs3_set_defer_flush_op(fs_mount_t *m, int defer) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    p->defer_flush = defer;
    if (!defer) pfs3_flush_meta_now(m);
}

static int bmp_get(pfs3_priv_t *p, uint32_t cl) {
    return (p->bmp_buf[cl >> 3] >> (cl & 7)) & 1;
}
static void bmp_set(pfs3_priv_t *p, uint32_t cl, int used) {
    if (used) p->bmp_buf[cl >> 3] |= (uint8_t)(1U << (cl & 7));
    else p->bmp_buf[cl >> 3] &= (uint8_t)~(1U << (cl & 7));
    p->bmp_dirty = 1;
}

static uint32_t pfs3_alloc_clusters(pfs3_priv_t *p, uint32_t count) {
    uint32_t run = 0, start = 0;
    for (uint32_t c = 0; c < p->total_clusters; c++) {
        if (!bmp_get(p, c)) {
            if (run == 0) start = c;
            run++;
            if (run == count) {
                for (uint32_t k = 0; k < count; k++) bmp_set(p, start + k, 1);
                if (p->free_clusters >= count) p->free_clusters -= count;
                return start;
            }
        } else run = 0;
    }
    return 0xFFFFFFFFU;
}

static void pfs3_free_inode_extents(pfs3_priv_t *p, uint8_t *in) {
    uint32_t next = fs_rd32be(in + INO_OFF_NEXT);
    if (next > INO_MAX_EXTENTS) next = INO_MAX_EXTENTS;
    for (uint32_t i = 0; i < next; i++) {
        uint32_t st = fs_rd32be(in + INO_OFF_EXT0 + i * 8);
        uint32_t cnt = fs_rd32be(in + INO_OFF_EXT0 + i * 8 + 4);
        for (uint32_t k = 0; k < cnt && (st + k) < p->total_clusters; k++) {
            if (bmp_get(p, st + k)) { bmp_set(p, st + k, 0); p->free_clusters++; }
        }
    }
    fs_wr32be(in + INO_OFF_NEXT, 0);
}

static int pfs3_probe(fs_bdev_t *bd) {
    uint8_t sec[512];
    if (fs_bdev_read(bd, 0, 1, sec) != 0) return 0;
    if (fs_rd32be(sec) != PFS3_MAGIC) return 0;
    if (fs_bdev_read(bd, 2, 1, sec) != 0) return 0;
    return (fs_rd32be(sec) == PFS3_MAGIC && fs_rd32be(sec + 4) == PFS3_EXT_MAGIC);
}

static int pfs3_format(fs_bdev_t *bd, const char *label, int fs_type) {
    if (bd->total_sectors < 128) return -1;
    uint32_t ino_count = PFS3_MAX_INODES;
    if (bd->total_sectors < 4096) ino_count = 512;
    else if (fs_type != -FS_TYPE_PFS3 && bd->total_sectors >= 1048576ULL) ino_count = 32768; /* >= 512 MiB: 32K inodes (8 MiB table) */
    else if (fs_type != -FS_TYPE_PFS3 && bd->total_sectors >= 262144ULL) ino_count = 16384; /* >= 128 MiB: 16K inodes (4 MiB table) */
    uint32_t ino_lba  = 4;
    uint32_t ino_secs = (ino_count + PFS3_INODES_PER_SEC - 1) / PFS3_INODES_PER_SEC;
    uint32_t bmp_lba  = ino_lba + ino_secs;
    uint64_t avail_secs = bd->total_sectors - bmp_lba;
    uint32_t est_cl = (uint32_t)(avail_secs / PFS3_CLUSTER_SECS);
    uint32_t bmp_secs = ((est_cl + 7) / 8 + 511) / 512;
    if (bmp_secs == 0) bmp_secs = 1;
    uint32_t data_lba = bmp_lba + bmp_secs;
    if (data_lba >= bd->total_sectors) return -1;
    uint32_t total_cl = (uint32_t)((bd->total_sectors - data_lba) / PFS3_CLUSTER_SECS);

    /* Write bootblock (sectors 0..1) */
    uint8_t sec[512];
    p_zero(sec, 512);
    fs_wr32be(sec, PFS3_MAGIC);
    fs_wr32be(sec + 8, 1); /* root block hint */
    fs_bdev_write(bd, 0, 1, sec);
    p_zero(sec, 512);
    fs_bdev_write(bd, 1, 1, sec);

    /* Zero inode table & create root dir (ino 1) + .deldir (ino 2) */
    uint8_t zeros[4096];
    p_zero(zeros, sizeof(zeros));
    for (uint32_t s = 0; s < ino_secs; ) {
        uint32_t ch = ino_secs - s; if (ch > 8) ch = 8;
        fs_bdev_write(bd, ino_lba + s, ch, zeros);
        s += ch;
    }
    uint8_t root_ino_sec[512];
    p_zero(root_ino_sec, 512);
    uint8_t *r = root_ino_sec + PFS3_INODE_SIZE;
    fs_wr32be(r + INO_OFF_TYPE, PFS3_TYPE_DIR);
    fs_wr32be(r + INO_OFF_PARENT, 1);
    fs_wr32be(r + INO_OFF_MODE, FS_MODE_IFDIR | 0755U);
    p_copy(r + INO_OFF_NAME, "/", 2);
    fs_bdev_write(bd, ino_lba, 1, root_ino_sec);

    /* ino 2 = .deldir */
    p_zero(root_ino_sec, 512);
    fs_wr32be(root_ino_sec + INO_OFF_TYPE, PFS3_TYPE_DIR);
    fs_wr32be(root_ino_sec + INO_OFF_PARENT, 1);
    fs_wr32be(root_ino_sec + INO_OFF_MODE, FS_MODE_IFDIR | 0700U);
    p_copy(root_ino_sec + INO_OFF_NAME, ".deldir", 8);
    fs_bdev_write(bd, ino_lba + 1, 1, root_ino_sec);

    /* Zero bitmap */
    for (uint32_t s = 0; s < bmp_secs; ) {
        uint32_t ch = bmp_secs - s; if (ch > 8) ch = 8;
        fs_bdev_write(bd, bmp_lba + s, ch, zeros);
        s += ch;
    }

    /* Write RootBlocks (sectors 2 & 3) */
    uint8_t rb[512];
    p_zero(rb, 512);
    fs_wr32be(rb + 0,  PFS3_MAGIC);
    fs_wr32be(rb + 4,  PFS3_EXT_MAGIC);
    fs_wr32be(rb + 8,  1);
    fs_wr64be(rb + 12, bd->total_sectors);
    fs_wr32be(rb + 20, ino_lba);
    fs_wr32be(rb + 24, ino_count);
    fs_wr32be(rb + 28, bmp_lba);
    fs_wr32be(rb + 32, bmp_secs);
    fs_wr32be(rb + 36, data_lba);
    fs_wr32be(rb + 40, total_cl);
    fs_wr32be(rb + 44, total_cl);
    const char *lbl = (label && label[0]) ? label : "AmigaSys";
    size_t l = p_slen(lbl); if (l > 31) l = 31;
    p_copy(rb + 48, lbl, l);
    fs_wr32be(rb + 508, pfs3_root_checksum(rb));
    fs_bdev_write(bd, 3, 1, rb);
    fs_bdev_write(bd, 2, 1, rb);
    return 0;
}

static uint32_t pfs3_hash(uint32_t parent_ino, const char *name) {
    uint32_t h = 2166136261U;
    h ^= (parent_ino & 0xFFU); h *= 16777619U;
    h ^= ((parent_ino >> 8) & 0xFFU); h *= 16777619U;
    h ^= ((parent_ino >> 16) & 0xFFU); h *= 16777619U;
    h ^= ((parent_ino >> 24) & 0xFFU); h *= 16777619U;
    for (const char *s = name; s && *s; s++) {
        uint8_t c = (uint8_t)*s;
        if (c >= 'A' && c <= 'Z') c = (uint8_t)(c + 32);
        h ^= c;
        h *= 16777619U;
    }
    return h & (PFS3_HASH_BUCKETS - 1U);
}

static void pfs3_index_insert(pfs3_priv_t *p, uint32_t ino) {
    if (!p->hash_head || ino < 2 || ino >= p->inode_count) return;
    uint8_t *in = ino_ptr(p, ino);
    uint32_t par = fs_rd32be(in + INO_OFF_PARENT);
    const char *nm = (const char *)(in + INO_OFF_NAME);
    uint32_t h = pfs3_hash(par, nm);
    p->hash_next[ino] = p->hash_head[h];
    p->hash_head[h] = (uint16_t)ino;
    if (par < p->inode_count) {
        p->dir_next[ino] = p->dir_head[par];
        p->dir_head[par] = (uint16_t)ino;
    } else {
        p->dir_next[ino] = 0;
    }
}

static void pfs3_index_remove(pfs3_priv_t *p, uint32_t ino) {
    if (!p->hash_head || ino < 2 || ino >= p->inode_count) return;
    uint8_t *in = ino_ptr(p, ino);
    uint32_t par = fs_rd32be(in + INO_OFF_PARENT);
    const char *nm = (const char *)(in + INO_OFF_NAME);
    uint32_t h = pfs3_hash(par, nm);
    uint16_t *hp = &p->hash_head[h];
    while (*hp) {
        if (*hp == (uint16_t)ino) { *hp = p->hash_next[ino]; break; }
        hp = &p->hash_next[*hp];
    }
    p->hash_next[ino] = 0;
    if (par < p->inode_count) {
        uint16_t *dp = &p->dir_head[par];
        while (*dp) {
            if (*dp == (uint16_t)ino) { *dp = p->dir_next[ino]; break; }
            dp = &p->dir_next[*dp];
        }
    }
    p->dir_next[ino] = 0;
}

static void pfs3_index_rebuild(pfs3_priv_t *p) {
    p_zero(p->hash_head, (size_t)PFS3_HASH_BUCKETS * sizeof(uint16_t));
    p_zero(p->hash_next, (size_t)p->inode_count * sizeof(uint16_t));
    p_zero(p->dir_head,  (size_t)p->inode_count * sizeof(uint16_t));
    p_zero(p->dir_next,  (size_t)p->inode_count * sizeof(uint16_t));
    p->alloc_hint = 3;
    for (uint32_t i = 2; i < p->inode_count; i++) {
        uint32_t t = fs_rd32be(ino_ptr(p, i) + INO_OFF_TYPE);
        if (t != PFS3_TYPE_FREE && t != PFS3_TYPE_DELETED) {
            pfs3_index_insert(p, i);
        }
    }
}

static int pfs3_mount(fs_bdev_t *bd, fs_mount_t **out) {
    uint8_t rb[512];
    if (fs_bdev_read(bd, 2, 1, rb) != 0) return -1;
    if (fs_rd32be(rb) != PFS3_MAGIC || fs_rd32be(rb + 508) != pfs3_root_checksum(rb)) {
        if (fs_bdev_read(bd, 3, 1, rb) != 0) return -1;
        if (fs_rd32be(rb) != PFS3_MAGIC || fs_rd32be(rb + 508) != pfs3_root_checksum(rb)) return -1;
    }

    pfs3_priv_t *p = (pfs3_priv_t *)FS_ALLOC(sizeof(pfs3_priv_t));
    fs_mount_t *m = (fs_mount_t *)FS_ALLOC(sizeof(fs_mount_t));
    if (!p || !m) return -1;
    p_zero(p, sizeof(*p));
    p_zero(m, sizeof(*m));

    p->generation      = fs_rd32be(rb + 8);
    p->total_sectors   = fs_rd64be(rb + 12);
    p->inode_table_lba = fs_rd32be(rb + 20);
    p->inode_count     = fs_rd32be(rb + 24);
    p->bitmap_lba      = fs_rd32be(rb + 28);
    p->bitmap_secs     = fs_rd32be(rb + 32);
    p->data_lba        = fs_rd32be(rb + 36);
    p->total_clusters  = fs_rd32be(rb + 40);
    p->free_clusters   = fs_rd32be(rb + 44);
    p_copy(p->label, rb + 48, 31); p->label[31] = '\0';

    uint32_t ino_secs = (p->inode_count + PFS3_INODES_PER_SEC - 1) / PFS3_INODES_PER_SEC;
    p->inode_buf_sz = ino_secs * 512U;
    p->inode_buf = (uint8_t *)FS_BIG_ALLOC(p->inode_buf_sz);
    p->inode_in_exec = (p->inode_buf != NULL) ? 1 : 0;
    if (!p->inode_buf) p->inode_buf = (uint8_t *)FS_ALLOC(p->inode_buf_sz);
    p->bmp_buf   = (uint8_t *)FS_ALLOC((size_t)p->bitmap_secs * 512);
    p->io_buf    = (uint8_t *)FS_ALLOC(PFS3_CLUSTER_BYTES);
    if (!p->inode_buf || !p->bmp_buf || !p->io_buf) return -1;
    if (fs_bdev_read(bd, p->inode_table_lba, ino_secs, p->inode_buf) != 0) return -1;
    if (fs_bdev_read(bd, p->bitmap_lba, p->bitmap_secs, p->bmp_buf) != 0) return -1;

    if (p->inode_count <= 65535U) {
        p->hash_head = (uint16_t *)FS_ALLOC((size_t)PFS3_HASH_BUCKETS * sizeof(uint16_t));
        p->hash_next = (uint16_t *)FS_ALLOC((size_t)p->inode_count * sizeof(uint16_t));
        p->dir_head  = (uint16_t *)FS_ALLOC((size_t)p->inode_count * sizeof(uint16_t));
        p->dir_next  = (uint16_t *)FS_ALLOC((size_t)p->inode_count * sizeof(uint16_t));
        if (p->hash_head && p->hash_next && p->dir_head && p->dir_next) {
            pfs3_index_rebuild(p);
        } else {
            if (p->hash_head) FS_FREE(p->hash_head);
            if (p->hash_next) FS_FREE(p->hash_next);
            if (p->dir_head)  FS_FREE(p->dir_head);
            if (p->dir_next)  FS_FREE(p->dir_next);
            p->hash_head = p->hash_next = p->dir_head = p->dir_next = NULL;
        }
    }

    m->drv = &g_pfs3_driver;
    m->bdev = bd;
    m->fs_type = FS_TYPE_PFS3;
    m->priv = p;
    p_copy(m->label, p->label, 32);
    *out = m;
    return 0;
}

static void pfs3_unmount(fs_mount_t *m) {
    if (!m) return;
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    if (p) {
        if (p->meta_dirty || p->bmp_dirty) pfs3_flush_meta_now(m);
        if (p->inode_buf) {
            if (p->inode_in_exec) FS_BIG_FREE(p->inode_buf, p->inode_buf_sz);
            else FS_FREE(p->inode_buf);
        }
        if (p->bmp_buf) FS_FREE(p->bmp_buf);
        if (p->io_buf) FS_FREE(p->io_buf);
        if (p->hash_head) FS_FREE(p->hash_head);
        if (p->hash_next) FS_FREE(p->hash_next);
        if (p->dir_head)  FS_FREE(p->dir_head);
        if (p->dir_next)  FS_FREE(p->dir_next);
        FS_FREE(p);
    }
    FS_FREE(m);
}

static uint32_t pfs3_find_child_exact(pfs3_priv_t *p, uint32_t parent_ino, const char *name) {
    if (p->hash_head) {
        uint32_t h = pfs3_hash(parent_ino, name);
        for (uint32_t i = p->hash_head[h]; i != 0; i = p->hash_next[i]) {
            uint8_t *in = ino_ptr(p, i);
            if (fs_rd32be(in + INO_OFF_PARENT) != parent_ino) continue;
            if (p_scmp_exact((const char *)(in + INO_OFF_NAME), name) == 0) return i;
        }
        return 0;
    }
    for (uint32_t i = 2; i < p->inode_count; i++) {
        uint8_t *in = ino_ptr(p, i);
        uint32_t t = fs_rd32be(in + INO_OFF_TYPE);
        if (t == PFS3_TYPE_FREE || t == PFS3_TYPE_DELETED) continue;
        if (fs_rd32be(in + INO_OFF_PARENT) != parent_ino) continue;
        if (p_scmp_exact((const char *)(in + INO_OFF_NAME), name) == 0) return i;
    }
    return 0;
}

static uint32_t pfs3_find_child(pfs3_priv_t *p, uint32_t parent_ino, const char *name) {
    uint32_t ci_match = 0;
    if (p->hash_head) {
        uint32_t h = pfs3_hash(parent_ino, name);
        for (uint32_t i = p->hash_head[h]; i != 0; i = p->hash_next[i]) {
            uint8_t *in = ino_ptr(p, i);
            if (fs_rd32be(in + INO_OFF_PARENT) != parent_ino) continue;
            const char *en = (const char *)(in + INO_OFF_NAME);
            if (p_scmp_exact(en, name) == 0) return i;
            if (!ci_match && p_scmp_ci(en, name) == 0) ci_match = i;
        }
        return ci_match;
    }
    for (uint32_t i = 2; i < p->inode_count; i++) {
        uint8_t *in = ino_ptr(p, i);
        uint32_t t = fs_rd32be(in + INO_OFF_TYPE);
        if (t == PFS3_TYPE_FREE || t == PFS3_TYPE_DELETED) continue;
        if (fs_rd32be(in + INO_OFF_PARENT) != parent_ino) continue;
        const char *en = (const char *)(in + INO_OFF_NAME);
        if (p_scmp_exact(en, name) == 0) return i;
        if (!ci_match && p_scmp_ci(en, name) == 0) ci_match = i;
    }
    return ci_match;
}

static uint32_t pfs3_resolve_mode(pfs3_priv_t *p, const char *path, int exact) {
    while (*path == '/') path++;
    if (*path == '\0') return 1; /* root */
    uint32_t cur = 1;
    char comp[PFS3_NAME_MAX + 1];
    while (*path) {
        int len = 0;
        while (*path && *path != '/' && len < (int)PFS3_NAME_MAX) comp[len++] = *path++;
        comp[len] = '\0';
        while (*path == '/') path++;
        if (len == 0 || (len == 1 && comp[0] == '.')) continue;
        if (len == 2 && comp[0] == '.' && comp[1] == '.') {
            cur = fs_rd32be(ino_ptr(p, cur) + INO_OFF_PARENT);
            continue;
        }
        cur = exact ? pfs3_find_child_exact(p, cur, comp) : pfs3_find_child(p, cur, comp);
        if (!cur) return 0;
    }
    return cur;
}

static uint32_t pfs3_resolve(pfs3_priv_t *p, const char *path) {
    return pfs3_resolve_mode(p, path, 0);
}

static int pfs3_split_parent(pfs3_priv_t *p, const char *path, uint32_t *out_parent, char *out_name) {
    while (*path == '/') path++;
    size_t pl = p_slen(path);
    while (pl > 0 && path[pl - 1] == '/') pl--;
    if (!pl) return -22;
    char clean[512]; if (pl >= sizeof(clean)) pl = sizeof(clean) - 1;
    p_copy(clean, path, pl); clean[pl] = '\0';
    const char *last_slash = NULL;
    for (const char *s = clean; *s; s++) if (*s == '/') last_slash = s;
    if (!last_slash) {
        *out_parent = 1;
        size_t l = p_slen(clean); if (l > PFS3_NAME_MAX) l = PFS3_NAME_MAX;
        p_copy(out_name, clean, l); out_name[l] = '\0';
        return l > 0 ? 0 : -22;
    }
    char dirp[512];
    size_t dlen = (size_t)(last_slash - clean);
    if (dlen >= sizeof(dirp)) return -36;
    p_copy(dirp, clean, dlen); dirp[dlen] = '\0';
    uint32_t par = pfs3_resolve(p, dirp);
    if (!par) return -2; /* -ENOENT */
    if (fs_rd32be(ino_ptr(p, par) + INO_OFF_TYPE) != PFS3_TYPE_DIR) return -20; /* -ENOTDIR */
    *out_parent = par;
    size_t l = p_slen(last_slash + 1); if (l > PFS3_NAME_MAX) l = PFS3_NAME_MAX;
    p_copy(out_name, last_slash + 1, l); out_name[l] = '\0';
    return l > 0 ? 0 : -22;
}

static uint32_t pfs3_alloc_inode(pfs3_priv_t *p) {
    if (p->inode_count <= 3) return 0;
    uint32_t start = p->alloc_hint;
    if (start < 3 || start >= p->inode_count) start = 3;
    uint32_t span = p->inode_count - 3;
    for (uint32_t step = 0; step < span; step++) {
        uint32_t i = start + step;
        if (i >= p->inode_count) i -= span;
        uint32_t t = fs_rd32be(ino_ptr(p, i) + INO_OFF_TYPE);
        if (t == PFS3_TYPE_FREE) {
            p->alloc_hint = (i + 1 < p->inode_count) ? (i + 1) : 3;
            return i;
        }
    }
    for (uint32_t i = 3; i < p->inode_count; i++) {
        uint32_t t = fs_rd32be(ino_ptr(p, i) + INO_OFF_TYPE);
        if (t == PFS3_TYPE_DELETED) {
            p->alloc_hint = (i + 1 < p->inode_count) ? (i + 1) : 3;
            return i;
        }
    }
    return 0;
}

static void pfs3_fill_stat(pfs3_priv_t *p, uint32_t ino, fs_stat_t *st) {
    uint8_t *in = ino_ptr(p, ino);
    p_zero(st, sizeof(*st));
    st->ino = ino;
    st->mode = fs_rd32be(in + INO_OFF_MODE);
    st->uid = fs_rd32be(in + INO_OFF_UID);
    st->gid = fs_rd32be(in + INO_OFF_GID);
    st->amiga_prot = fs_rd32be(in + INO_OFF_PROT);
    st->mtime = fs_rd64be(in + INO_OFF_MTIME);
    st->size = fs_rd64be(in + INO_OFF_SIZE);
    p_copy(st->comment, in + INO_OFF_COMMENT, 71);
}

static int pfs3_stat_op(fs_mount_t *m, const char *path, fs_stat_t *st) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) return -2;
    pfs3_fill_stat(p, ino, st);
    return 0;
}

static int pfs3_stat_exact_op(fs_mount_t *m, const char *path, fs_stat_t *st, bool follow_last) {
    (void)follow_last;
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve_mode(p, path, 1);
    if (!ino) return -2;
    pfs3_fill_stat(p, ino, st);
    return 0;
}

static int pfs3_lstat_op(fs_mount_t *m, const char *path, fs_stat_t *st) {
    return pfs3_stat_op(m, path, st);
}

static int pfs3_readdir_op(fs_mount_t *m, const char *path, fs_dirent_t *entries, int max_entries) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t dir = pfs3_resolve(p, path);
    if (!dir) return -2;
    if (fs_rd32be(ino_ptr(p, dir) + INO_OFF_TYPE) != PFS3_TYPE_DIR) return -20;
    int cnt = 0;
    if (p->dir_head && dir < p->inode_count) {
        for (uint32_t i = p->dir_head[dir]; i != 0 && cnt < max_entries; i = p->dir_next[i]) {
            uint8_t *in = ino_ptr(p, i);
            uint32_t t = fs_rd32be(in + INO_OFF_TYPE);
            p_zero(&entries[cnt], sizeof(fs_dirent_t));
            entries[cnt].ino = i;
            entries[cnt].is_dir = (t == PFS3_TYPE_DIR);
            entries[cnt].is_symlink = (t == PFS3_TYPE_SYMLINK);
            entries[cnt].size = fs_rd64be(in + INO_OFF_SIZE);
            p_copy(entries[cnt].name, in + INO_OFF_NAME, PFS3_NAME_MAX);
            cnt++;
        }
        return cnt;
    }
    for (uint32_t i = 2; i < p->inode_count && cnt < max_entries; i++) {
        uint8_t *in = ino_ptr(p, i);
        uint32_t t = fs_rd32be(in + INO_OFF_TYPE);
        if (t == PFS3_TYPE_FREE || t == PFS3_TYPE_DELETED) continue;
        if (fs_rd32be(in + INO_OFF_PARENT) != dir) continue;
        p_zero(&entries[cnt], sizeof(fs_dirent_t));
        entries[cnt].ino = i;
        entries[cnt].is_dir = (t == PFS3_TYPE_DIR);
        entries[cnt].is_symlink = (t == PFS3_TYPE_SYMLINK);
        entries[cnt].size = fs_rd64be(in + INO_OFF_SIZE);
        p_copy(entries[cnt].name, in + INO_OFF_NAME, PFS3_NAME_MAX);
        cnt++;
    }
    return cnt;
}

static int pfs3_create_node(fs_mount_t *m, const char *path, uint32_t type, uint32_t mode) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t par = 0; char name[PFS3_NAME_MAX + 1];
    int sprc = pfs3_split_parent(p, path, &par, name);
    if (sprc != 0) return sprc;
    uint32_t existing = pfs3_find_child_exact(p, par, name);
    if (existing != 0) {
        return (type == PFS3_TYPE_FILE && fs_rd32be(ino_ptr(p, existing) + INO_OFF_TYPE) == PFS3_TYPE_FILE) ? 0 : -17;
    }
    uint32_t ino = pfs3_alloc_inode(p);
    if (!ino) return -28;
    uint8_t *in = ino_ptr(p, ino);
    p_zero(in, PFS3_INODE_SIZE);
    fs_wr32be(in + INO_OFF_TYPE, type);
    fs_wr32be(in + INO_OFF_PARENT, par);
    uint32_t fmt = (type == PFS3_TYPE_DIR) ? FS_MODE_IFDIR :
                   (type == PFS3_TYPE_SYMLINK ? FS_MODE_IFLNK : FS_MODE_IFREG);
    fs_wr32be(in + INO_OFF_MODE, fmt | (mode & 07777U));
    fs_wr64be(in + INO_OFF_MTIME, pfs3_now_sec());
    p_copy(in + INO_OFF_NAME, name, p_slen(name));
    pfs3_index_insert(p, ino);
    return pfs3_flush_ino(m, ino, 0);
}

static int pfs3_create_op(fs_mount_t *m, const char *path, uint32_t mode) {
    return pfs3_create_node(m, path, PFS3_TYPE_FILE, mode ? mode : 0644U);
}
static int pfs3_mkdir_op(fs_mount_t *m, const char *path, uint32_t mode) {
    return pfs3_create_node(m, path, PFS3_TYPE_DIR, mode ? mode : 0755U);
}

static int pfs3_chmod_op(fs_mount_t *m, const char *path, uint32_t mode) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) return -2;
    uint8_t *in = ino_ptr(p, ino);
    uint32_t cur = fs_rd32be(in + INO_OFF_MODE);
    fs_wr32be(in + INO_OFF_MODE, (cur & FS_MODE_IFMT) | (mode & 07777U));
    return pfs3_flush_ino(m, ino, 0);
}

static int pfs3_set_mtime_op(fs_mount_t *m, const char *path, uint64_t mtime) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) return -2;
    uint8_t *in = ino_ptr(p, ino);
    fs_wr64be(in + INO_OFF_MTIME, mtime);
    return pfs3_flush_ino(m, ino, 0);
}

static int pfs3_set_prot_op(fs_mount_t *m, const char *path, uint32_t amiga_prot) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) return -2;
    uint8_t *in = ino_ptr(p, ino);
    fs_wr32be(in + INO_OFF_PROT, amiga_prot);
    return pfs3_flush_ino(m, ino, 0);
}

static int pfs3_set_owner_op(fs_mount_t *m, const char *path, uint32_t uid, uint32_t gid) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) return -2;
    uint8_t *in = ino_ptr(p, ino);
    fs_wr32be(in + INO_OFF_UID, uid);
    fs_wr32be(in + INO_OFF_GID, gid);
    return pfs3_flush_ino(m, ino, 0);
}

static uint64_t pfs3_cluster_to_lba(pfs3_priv_t *p, uint32_t cl) {
    return (uint64_t)p->data_lba + (uint64_t)cl * PFS3_CLUSTER_SECS;
}

static int pfs3_read_file_op(fs_mount_t *m, const char *path, uint64_t off,
                             void *buf, uint32_t len, uint32_t *out_read) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) return -2; /* -ENOENT */
    uint8_t *in = ino_ptr(p, ino);
    if (fs_rd32be(in + INO_OFF_TYPE) == PFS3_TYPE_DIR) return -21; /* -EISDIR */
    uint64_t fsz = fs_rd64be(in + INO_OFF_SIZE);
    if (off >= fsz) { if (out_read) *out_read = 0; return 0; }
    if (off + len > fsz) len = (uint32_t)(fsz - off);
    uint32_t next = fs_rd32be(in + INO_OFF_NEXT);
    uint8_t *dst = (uint8_t *)buf;
    uint32_t done = 0;
    while (done < len) {
        uint64_t pos = off + done;
        uint32_t log_cl = (uint32_t)(pos / PFS3_CLUSTER_BYTES);
        uint32_t coff   = (uint32_t)(pos % PFS3_CLUSTER_BYTES);
        uint32_t phys_cl = 0xFFFFFFFFU;
        uint32_t avail_cl = 0;
        uint32_t cur = 0;
        for (uint32_t e = 0; e < next; e++) {
            uint32_t st = fs_rd32be(in + INO_OFF_EXT0 + e * 8);
            uint32_t cnt = fs_rd32be(in + INO_OFF_EXT0 + e * 8 + 4);
            if (log_cl >= cur && log_cl < cur + cnt) {
                phys_cl = st + (log_cl - cur);
                avail_cl = (cur + cnt) - log_cl;
                break;
            }
            cur += cnt;
        }
        if (phys_cl == 0xFFFFFFFFU) break;
        /* Coalesce contiguous full-cluster reads up to 32 clusters (128 KiB) directly into dst! */
        uint32_t rem = len - done;
        if (coff == 0 && rem >= PFS3_CLUSTER_BYTES) {
            uint32_t ncl = rem / PFS3_CLUSTER_BYTES;
            if (ncl > avail_cl) ncl = avail_cl;
            if (ncl > 32) ncl = 32;
            if (fs_bdev_read(m->bdev, pfs3_cluster_to_lba(p, phys_cl),
                             ncl * PFS3_CLUSTER_SECS, dst + done) != 0) return -1;
            done += ncl * PFS3_CLUSTER_BYTES;
            continue;
        }
        if (fs_bdev_read(m->bdev, pfs3_cluster_to_lba(p, phys_cl), PFS3_CLUSTER_SECS, p->io_buf) != 0) return -1;
        uint32_t chunk = PFS3_CLUSTER_BYTES - coff;
        if (chunk > rem) chunk = rem;
        p_copy(dst + done, p->io_buf + coff, chunk);
        done += chunk;
    }
    if (out_read) *out_read = done;
    return 0;
}

static int pfs3_ensure_clusters(fs_mount_t *m, uint8_t *in, uint32_t need_cl) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t next = fs_rd32be(in + INO_OFF_NEXT);
    uint32_t have = 0;
    for (uint32_t e = 0; e < next; e++) have += fs_rd32be(in + INO_OFF_EXT0 + e * 8 + 4);
    if (have >= need_cl) return 0;

    uint32_t add = need_cl - have;
    if (next > 0) {
        uint32_t st = fs_rd32be(in + INO_OFF_EXT0 + (next - 1) * 8);
        uint32_t cnt = fs_rd32be(in + INO_OFF_EXT0 + (next - 1) * 8 + 4);
        int ok = 1;
        for (uint32_t k = 0; k < add; k++) {
            if (st + cnt + k >= p->total_clusters || bmp_get(p, st + cnt + k)) { ok = 0; break; }
        }
        if (ok) {
            for (uint32_t k = 0; k < add; k++) bmp_set(p, st + cnt + k, 1);
            p->free_clusters -= add;
            fs_wr32be(in + INO_OFF_EXT0 + (next - 1) * 8 + 4, cnt + add);
            return 0;
        }
    }
    if (next < INO_MAX_EXTENTS) {
        uint32_t new_st = pfs3_alloc_clusters(p, add);
        if (new_st == 0xFFFFFFFFU) return -1;
        fs_wr32be(in + INO_OFF_EXT0 + next * 8, new_st);
        fs_wr32be(in + INO_OFF_EXT0 + next * 8 + 4, add);
        fs_wr32be(in + INO_OFF_NEXT, next + 1);
        return 0;
    }
    uint32_t new_st = pfs3_alloc_clusters(p, need_cl);
    if (new_st == 0xFFFFFFFFU) return -1;
    uint32_t dst_cl = 0;
    for (uint32_t e = 0; e < next; e++) {
        uint32_t st = fs_rd32be(in + INO_OFF_EXT0 + e * 8);
        uint32_t cnt = fs_rd32be(in + INO_OFF_EXT0 + e * 8 + 4);
        for (uint32_t k = 0; k < cnt; k++) {
            fs_bdev_read(m->bdev, pfs3_cluster_to_lba(p, st + k), PFS3_CLUSTER_SECS, p->io_buf);
            fs_bdev_write(m->bdev, pfs3_cluster_to_lba(p, new_st + dst_cl), PFS3_CLUSTER_SECS, p->io_buf);
            dst_cl++;
        }
    }
    pfs3_free_inode_extents(p, in);
    fs_wr32be(in + INO_OFF_EXT0, new_st);
    fs_wr32be(in + INO_OFF_EXT0 + 4, need_cl);
    fs_wr32be(in + INO_OFF_NEXT, 1);
    return 0;
}

static int pfs3_write_file_op(fs_mount_t *m, const char *path, uint64_t off,
                              const void *buf, uint32_t len, uint32_t *out_written) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) {
        int crc = pfs3_create_op(m, path, 0644U);
        if (crc != 0) return crc;
        ino = pfs3_resolve(p, path);
        if (!ino) return -2;
    }
    uint8_t *in = ino_ptr(p, ino);
    uint64_t end_pos = off + len;
    uint32_t need_cl = (uint32_t)((end_pos + PFS3_CLUSTER_BYTES - 1) / PFS3_CLUSTER_BYTES);
    int grew = 0;
    uint32_t old_free = p->free_clusters;
    if (need_cl > 0 && pfs3_ensure_clusters(m, in, need_cl) != 0) return -1;
    if (p->free_clusters != old_free) grew = 1;

    uint32_t next = fs_rd32be(in + INO_OFF_NEXT);
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t done = 0;
    while (done < len) {
        uint64_t pos = off + done;
        uint32_t log_cl = (uint32_t)(pos / PFS3_CLUSTER_BYTES);
        uint32_t coff   = (uint32_t)(pos % PFS3_CLUSTER_BYTES);
        uint32_t phys_cl = 0xFFFFFFFFU;
        uint32_t avail_cl = 0;
        uint32_t cur = 0;
        for (uint32_t e = 0; e < next; e++) {
            uint32_t st = fs_rd32be(in + INO_OFF_EXT0 + e * 8);
            uint32_t cnt = fs_rd32be(in + INO_OFF_EXT0 + e * 8 + 4);
            if (log_cl >= cur && log_cl < cur + cnt) {
                phys_cl = st + (log_cl - cur);
                avail_cl = (cur + cnt) - log_cl;
                break;
            }
            cur += cnt;
        }
        if (phys_cl == 0xFFFFFFFFU) break;
        uint32_t rem = len - done;
        if (coff == 0 && rem >= PFS3_CLUSTER_BYTES) {
            uint32_t ncl = rem / PFS3_CLUSTER_BYTES;
            if (ncl > avail_cl) ncl = avail_cl;
            if (ncl > 32) ncl = 32;
            if (fs_bdev_write(m->bdev, pfs3_cluster_to_lba(p, phys_cl),
                              ncl * PFS3_CLUSTER_SECS, src + done) != 0) return -1;
            done += ncl * PFS3_CLUSTER_BYTES;
            continue;
        }
        uint32_t chunk = PFS3_CLUSTER_BYTES - coff;
        if (chunk > rem) chunk = rem;
        if (chunk < PFS3_CLUSTER_BYTES) {
            fs_bdev_read(m->bdev, pfs3_cluster_to_lba(p, phys_cl), PFS3_CLUSTER_SECS, p->io_buf);
        }
        p_copy(p->io_buf + coff, src + done, chunk);
        if (fs_bdev_write(m->bdev, pfs3_cluster_to_lba(p, phys_cl), PFS3_CLUSTER_SECS, p->io_buf) != 0) return -1;
        done += chunk;
    }
    uint64_t fsz = fs_rd64be(in + INO_OFF_SIZE);
    if (off + done > fsz) fs_wr64be(in + INO_OFF_SIZE, off + done);
    fs_wr64be(in + INO_OFF_MTIME, pfs3_now_sec());
    if (out_written) *out_written = done;
    return pfs3_flush_ino(m, ino, grew);
}

static int pfs3_symlink_op(fs_mount_t *m, const char *target, const char *linkpath) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    int crc = pfs3_create_node(m, linkpath, PFS3_TYPE_SYMLINK, 0777U);
    if (crc != 0) return crc;
    uint32_t ino = pfs3_resolve(p, linkpath);
    if (!ino) return -2;
    uint32_t wr = 0;
    uint32_t tl = (uint32_t)p_slen(target);
    if (tl == 0) return 0;
    return pfs3_write_file_op(m, linkpath, 0, target, tl, &wr);
}

static int pfs3_readlink_op(fs_mount_t *m, const char *path, char *buf, uint32_t bufsz) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) return -2;
    if (fs_rd32be(ino_ptr(p, ino) + INO_OFF_TYPE) != PFS3_TYPE_SYMLINK) return -22;
    uint32_t got = 0;
    if (bufsz == 0) return 0;
    if (pfs3_read_file_op(m, path, 0, buf, bufsz - 1, &got) != 0) return -5;
    buf[got] = '\0';
    return (int)got;
}

static int pfs3_unlink_op(fs_mount_t *m, const char *path) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) return -2;
    if (ino < 3) return -21;
    uint8_t *in = ino_ptr(p, ino);
    if (fs_rd32be(in + INO_OFF_TYPE) == PFS3_TYPE_DIR) return -21; /* -EISDIR */
    pfs3_free_inode_extents(p, in);
    pfs3_index_remove(p, ino);
    fs_wr32be(in + INO_OFF_TYPE, PFS3_TYPE_DELETED);
    fs_wr32be(in + INO_OFF_PARENT, 2);
    return pfs3_flush_ino(m, ino, 1);
}

static int pfs3_rmdir_op(fs_mount_t *m, const char *path) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) return -2;
    if (ino < 3) return -16; /* -EBUSY */
    uint8_t *in = ino_ptr(p, ino);
    if (fs_rd32be(in + INO_OFF_TYPE) != PFS3_TYPE_DIR) return -20; /* -ENOTDIR */
    if (p->dir_head && ino < p->inode_count) {
        if (p->dir_head[ino] != 0) return -39; /* -ENOTEMPTY */
    } else {
        for (uint32_t i = 3; i < p->inode_count; i++) {
            uint8_t *c = ino_ptr(p, i);
            uint32_t t = fs_rd32be(c + INO_OFF_TYPE);
            if (t != PFS3_TYPE_FREE && t != PFS3_TYPE_DELETED && fs_rd32be(c + INO_OFF_PARENT) == ino) return -39;
        }
    }
    pfs3_index_remove(p, ino);
    fs_wr32be(in + INO_OFF_TYPE, PFS3_TYPE_FREE);
    if (ino < p->alloc_hint) p->alloc_hint = ino;
    return pfs3_flush_ino(m, ino, 0);
}

static int pfs3_rename_op(fs_mount_t *m, const char *oldp, const char *newp) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, oldp);
    if (!ino) return -2;
    if (ino < 3) return -16;
    uint32_t new_par = 0; char new_name[PFS3_NAME_MAX + 1];
    int sprc = pfs3_split_parent(p, newp, &new_par, new_name);
    if (sprc != 0) return sprc;
    uint8_t *src_in = ino_ptr(p, ino);
    uint32_t src_type = fs_rd32be(src_in + INO_OFF_TYPE);
    /* Prevent moving a directory into itself or any descendant */
    if (src_type == PFS3_TYPE_DIR) {
        uint32_t walk = new_par;
        for (int g = 0; g < 64 && walk >= 3; g++) {
            if (walk == ino) return -22; /* -EINVAL */
            walk = fs_rd32be(ino_ptr(p, walk) + INO_OFF_PARENT);
        }
    }
    uint32_t dst_ino = pfs3_find_child_exact(p, new_par, new_name);
    if (dst_ino >= 3 && dst_ino != ino) {
        uint8_t *dst_in = ino_ptr(p, dst_ino);
        uint32_t dst_type = fs_rd32be(dst_in + INO_OFF_TYPE);
        if (src_type != PFS3_TYPE_DIR && dst_type == PFS3_TYPE_DIR) return -21; /* -EISDIR */
        if (src_type == PFS3_TYPE_DIR && dst_type != PFS3_TYPE_DIR) return -20; /* -ENOTDIR */
        if (dst_type == PFS3_TYPE_DIR) {
            if (p->dir_head && dst_ino < p->inode_count) {
                if (p->dir_head[dst_ino] != 0) return -39; /* -ENOTEMPTY */
            }
        }
        pfs3_free_inode_extents(p, dst_in);
        pfs3_index_remove(p, dst_ino);
        fs_wr32be(dst_in + INO_OFF_TYPE, PFS3_TYPE_FREE);
        if (dst_ino < p->alloc_hint) p->alloc_hint = dst_ino;
        pfs3_mark_ino_dirty(p, dst_ino);
    }
    pfs3_index_remove(p, ino);
    fs_wr32be(src_in + INO_OFF_PARENT, new_par);
    fs_wr64be(src_in + INO_OFF_MTIME, pfs3_now_sec());
    p_zero(src_in + INO_OFF_NAME, PFS3_NAME_MAX + 1);
    p_copy(src_in + INO_OFF_NAME, new_name, p_slen(new_name));
    pfs3_index_insert(p, ino);
    return pfs3_flush_ino(m, ino, 1);
}

static int pfs3_truncate_op(fs_mount_t *m, const char *path, uint64_t sz) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (!ino) return -2;
    uint8_t *in = ino_ptr(p, ino);
    if (fs_rd32be(in + INO_OFF_TYPE) == PFS3_TYPE_DIR) return -21; /* -EISDIR */
    uint64_t cur_sz = fs_rd64be(in + INO_OFF_SIZE);
    int chg_bmp = 0;
    if (sz == 0) {
        pfs3_free_inode_extents(p, in);
        chg_bmp = 1;
    } else if (sz > cur_sz) {
        uint8_t zbuf[512];
        p_zero(zbuf, sizeof(zbuf));
        uint64_t pos = cur_sz;
        while (pos < sz) {
            uint64_t rem = sz - pos;
            uint32_t ch = (rem > sizeof(zbuf)) ? (uint32_t)sizeof(zbuf) : (uint32_t)rem;
            uint32_t wr = 0;
            if (pfs3_write_file_op(m, path, pos, zbuf, ch, &wr) != 0 || wr != ch) return -28;
            pos += ch;
        }
        return 0;
    } else if (sz < cur_sz) {
        uint32_t keep_cl = (uint32_t)((sz + PFS3_CLUSTER_BYTES - 1) / PFS3_CLUSTER_BYTES);
        uint32_t next = fs_rd32be(in + INO_OFF_NEXT);
        uint32_t seen = 0, new_next = 0;
        for (uint32_t e = 0; e < next && e < INO_MAX_EXTENTS; e++) {
            uint32_t st = fs_rd32be(in + INO_OFF_EXT0 + e * 8);
            uint32_t cnt = fs_rd32be(in + INO_OFF_EXT0 + e * 8 + 4);
            if (seen >= keep_cl) {
                for (uint32_t k = 0; k < cnt && (st + k) < p->total_clusters; k++) {
                    if (bmp_get(p, st + k)) { bmp_set(p, st + k, 0); p->free_clusters++; }
                }
                chg_bmp = 1;
            } else if (seen + cnt > keep_cl) {
                uint32_t keep_here = keep_cl - seen;
                for (uint32_t k = keep_here; k < cnt && (st + k) < p->total_clusters; k++) {
                    if (bmp_get(p, st + k)) { bmp_set(p, st + k, 0); p->free_clusters++; }
                }
                fs_wr32be(in + INO_OFF_EXT0 + new_next * 8, st);
                fs_wr32be(in + INO_OFF_EXT0 + new_next * 8 + 4, keep_here);
                new_next++;
                seen += keep_here;
                chg_bmp = 1;
            } else {
                fs_wr32be(in + INO_OFF_EXT0 + new_next * 8, st);
                fs_wr32be(in + INO_OFF_EXT0 + new_next * 8 + 4, cnt);
                new_next++;
                seen += cnt;
            }
        }
        fs_wr32be(in + INO_OFF_NEXT, new_next);
        /* Zero unused tail of the final kept cluster */
        uint32_t tail_off = (uint32_t)(sz % PFS3_CLUSTER_BYTES);
        if (tail_off > 0 && new_next > 0) {
            uint32_t last_st = fs_rd32be(in + INO_OFF_EXT0 + (new_next - 1) * 8);
            uint32_t last_cnt = fs_rd32be(in + INO_OFF_EXT0 + (new_next - 1) * 8 + 4);
            uint32_t last_cl = last_st + last_cnt - 1;
            if (fs_bdev_read(m->bdev, pfs3_cluster_to_lba(p, last_cl), PFS3_CLUSTER_SECS, p->io_buf) == 0) {
                p_zero(p->io_buf + tail_off, PFS3_CLUSTER_BYTES - tail_off);
                fs_bdev_write(m->bdev, pfs3_cluster_to_lba(p, last_cl), PFS3_CLUSTER_SECS, p->io_buf);
            }
        }
    }
    fs_wr64be(in + INO_OFF_SIZE, sz);
    fs_wr64be(in + INO_OFF_MTIME, pfs3_now_sec());
    return pfs3_flush_ino(m, ino, chg_bmp);
}

static int pfs3_set_comment_op(fs_mount_t *m, const char *path, const char *comment) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t ino = pfs3_resolve(p, path);
    if (ino < 1) return -2;
    uint8_t *in = ino_ptr(p, ino);
    p_zero(in + INO_OFF_COMMENT, 72);
    size_t l = p_slen(comment); if (l > 71) l = 71;
    p_copy(in + INO_OFF_COMMENT, comment, l);
    return pfs3_flush_ino(m, ino, 0);
}

static int pfs3_check_op(fs_bdev_t *bd) {
    fs_mount_t *m = NULL;
    if (pfs3_mount(bd, &m) != 0) return -1;
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    uint32_t used = 0;
    for (uint32_t c = 0; c < p->total_clusters; c++) if (bmp_get(p, c)) used++;
    int ok = (p->total_clusters - used == p->free_clusters) ? 0 : -1;
    pfs3_unmount(m);
    return ok;
}

static int pfs3_statfs_op(fs_mount_t *m, uint64_t *total, uint64_t *freeb, char *lbl) {
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    if (total) *total = (uint64_t)p->total_clusters * PFS3_CLUSTER_BYTES;
    if (freeb) *freeb = (uint64_t)p->free_clusters * PFS3_CLUSTER_BYTES;
    if (lbl) { p_copy(lbl, p->label, 32); }
    return 0;
}

int pfs3_set_volume_label(fs_mount_t *m, const char *label) {
    if (!m || !m->priv || !label || !label[0]) return -22;
    if (!m->drv || m->drv->fs_type != FS_TYPE_PFS3) return -95;
    pfs3_priv_t *p = (pfs3_priv_t *)m->priv;
    p_zero(p->label, 32);
    size_t l = p_slen(label);
    if (l > 31) l = 31;
    p_copy(p->label, label, l);
    p_zero(m->label, 32);
    p_copy(m->label, p->label, l);
    p->meta_dirty = 1;
    return pfs3_flush_meta_now(m);
}

const fs_driver_t g_pfs3_driver = {
    .name = "PFS3", .fs_type = FS_TYPE_PFS3, .read_only = false,
    .probe = pfs3_probe, .mount = pfs3_mount, .unmount = pfs3_unmount,
    .stat = pfs3_stat_op, .readdir = pfs3_readdir_op,
    .read_file = pfs3_read_file_op, .write_file = pfs3_write_file_op,
    .create = pfs3_create_op, .mkdir = pfs3_mkdir_op,
    .unlink = pfs3_unlink_op, .rmdir = pfs3_rmdir_op,
    .rename = pfs3_rename_op, .truncate = pfs3_truncate_op,
    .set_comment = pfs3_set_comment_op,
    .symlink = pfs3_symlink_op, .readlink = pfs3_readlink_op,
    .lstat = pfs3_lstat_op, .chmod = pfs3_chmod_op,
    .set_defer_flush = pfs3_set_defer_flush_op,
    .format = pfs3_format, .check = pfs3_check_op, .statfs = pfs3_statfs_op,
    .set_mtime = pfs3_set_mtime_op, .set_prot = pfs3_set_prot_op,
    .set_owner = pfs3_set_owner_op, .stat_exact = pfs3_stat_exact_op,
};
