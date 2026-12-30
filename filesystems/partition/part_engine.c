#include "vfs_fs.h"

/* Clean-room Partition Table Engine: GPT, MBR, and Amiga RDB (RDSK/PART/FSHD/LSEG) */

static void mem_z(void *p, size_t n) { uint8_t *b = (uint8_t *)p; while (n--) *b++ = 0; }
static void mem_c(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d; const uint8_t *ss = (const uint8_t *)s;
    while (n--) *dd++ = *ss++;
}
static size_t s_len(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }

uint32_t part_crc32(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320U : 0U);
        }
    }
    return ~crc;
}

static uint32_t rdb_checksum_calc(const uint8_t *blk, uint32_t sum_longs) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i < sum_longs; i++) {
        if (i == 2) continue; /* skip checksum field */
        sum += fs_rd32be(blk + i * 4);
    }
    return (uint32_t)(0U - sum);
}

/* Well-known GPT Partition Type GUIDs (mixed-endian on-disk layout) */
static const uint8_t GUID_ESP[16] = {
    0x28,0x73,0x2A,0xC1, 0x1F,0xF8, 0xD2,0x11, 0xBA,0x4B, 0x00,0xA0,0xC9,0x3E,0xC9,0x3B
};
static const uint8_t GUID_LINUX[16] = {
    0xAF,0x3D,0xC6,0x0F, 0x83,0x84, 0x72,0x47, 0x8E,0x79, 0x3D,0x69,0xD8,0x47,0x7D,0xE4
};
static const uint8_t GUID_MS_DATA[16] = {
    0xA2,0xA0,0xD0,0xEB, 0xE5,0xB9, 0x33,0x44, 0x87,0xC0, 0x68,0xB6,0xB7,0x26,0x99,0xC7
};
static const uint8_t GUID_AMIGA_PFS3[16] = {
    0x50,0x46,0x53,0x33, 0x41,0x4D, 0x49,0x47, 0x41,0x4F, 0x53,0x36,0x38,0x30,0x36,0x30
};
static const uint8_t GUID_APPLE_HFS[16] = {
    0x00,0x53,0x46,0x48, 0x00,0x00, 0xAA,0x11, 0xAA,0x11, 0x00,0x30,0x65,0x43,0xEC,0xAC
};
static const uint8_t GUID_APPLE_APFS[16] = {
    0xEF,0x57,0x34,0x7C, 0x00,0x00, 0xAA,0x11, 0xAA,0x11, 0x00,0x30,0x65,0x43,0xEC,0xAC
};

static int guid_eq(const uint8_t *a, const uint8_t *b) {
    for (int i = 0; i < 16; i++) if (a[i] != b[i]) return 0;
    return 1;
}
static int guid_zero(const uint8_t *a) {
    for (int i = 0; i < 16; i++) if (a[i]) return 0;
    return 1;
}

static void gpt_name_decode(const uint8_t *utf16, char *out) {
    int i = 0;
    for (; i < 35; i++) {
        uint16_t ch = fs_rd16le(utf16 + i * 2);
        if (ch == 0) break;
        out[i] = (ch < 128) ? (char)ch : '_';
    }
    out[i] = '\0';
}

static void gpt_name_encode(const char *src, uint8_t *utf16) {
    mem_z(utf16, 72);
    for (int i = 0; i < 35 && src[i]; i++) {
        fs_wr16le(utf16 + i * 2, (uint16_t)(uint8_t)src[i]);
    }
}

int part_read(fs_bdev_t *bd, part_table_t *out) {
    uint8_t sec[512];
    mem_z(out, sizeof(*out));
    out->disk_sectors = bd->total_sectors;
    out->sector_size  = bd->sector_size ? bd->sector_size : 512;

    /* 1. Check Amiga RDB (RDSK in sectors 0..15) */
    for (uint32_t s = 0; s < 16 && s < bd->total_sectors; s++) {
        if (bd->read(bd, s, 1, sec) != 0) break;
        if (sec[0] == 'R' && sec[1] == 'D' && sec[2] == 'S' && sec[3] == 'K') {
            out->scheme = PART_SCHEME_RDB;
            uint32_t cyl_blks = fs_rd32be(sec + 16) * fs_rd32be(sec + 20); /* heads * secs_per_trk */
            if (cyl_blks == 0) cyl_blks = 1;
            uint32_t pblk = fs_rd32be(sec + 28); /* rdb_PartitionList */
            while (pblk != 0xFFFFFFFFU && out->count < PART_MAX_ENTRIES) {
                uint8_t pb[512];
                if (bd->read(bd, pblk, 1, pb) != 0) break;
                if (pb[0] != 'P' || pb[1] != 'A' || pb[2] != 'R' || pb[3] != 'T') break;
                part_entry_t *e = &out->entries[out->count++];
                uint8_t dlen = pb[36];
                if (dlen > 31) dlen = 31;
                mem_c(e->name, pb + 37, dlen);
                e->name[dlen] = '\0';
                /* DosEnvec at offset 128 */
                uint32_t surfaces = fs_rd32be(pb + 128 + 3 * 4);
                uint32_t bpt      = fs_rd32be(pb + 128 + 5 * 4);
                uint32_t low_cyl  = fs_rd32be(pb + 128 + 9 * 4);
                uint32_t hi_cyl   = fs_rd32be(pb + 128 + 10 * 4);
                uint32_t cblks    = (surfaces && bpt) ? (surfaces * bpt) : cyl_blks;
                e->start_lba   = (uint64_t)low_cyl * cblks;
                e->num_sectors = (uint64_t)(hi_cyl - low_cyl + 1U) * cblks;
                e->dos_type    = fs_rd32be(pb + 128 + 16 * 4);
                e->bootable    = (fs_rd32be(pb + 20) & 1U) ? 1 : 0;
                pblk = fs_rd32be(pb + 16); /* pb_Next */
            }
            return 0;
        }
    }

    /* 2. Check GPT Header at LBA 1 */
    if (bd->total_sectors > 2 && bd->read(bd, 1, 1, sec) == 0 &&
        sec[0]=='E' && sec[1]=='F' && sec[2]=='I' && sec[3]==' ' &&
        sec[4]=='P' && sec[5]=='A' && sec[6]=='R' && sec[7]=='T') {
        out->scheme = PART_SCHEME_GPT;
        uint64_t ent_lba  = fs_rd64le(sec + 72);
        uint32_t num_ents = fs_rd32le(sec + 80);
        uint32_t ent_sz   = fs_rd32le(sec + 84);
        if (ent_sz < 128) ent_sz = 128;
        uint32_t per_sec = 512 / ent_sz;
        uint32_t secs_to_read = (num_ents + per_sec - 1) / per_sec;
        for (uint32_t si = 0; si < secs_to_read && out->count < PART_MAX_ENTRIES; si++) {
            uint8_t eb[512];
            if (bd->read(bd, ent_lba + si, 1, eb) != 0) break;
            for (uint32_t j = 0; j < per_sec && out->count < PART_MAX_ENTRIES; j++) {
                const uint8_t *p = eb + j * ent_sz;
                if (guid_zero(p)) continue;
                part_entry_t *e = &out->entries[out->count++];
                mem_c(e->type_guid, p, 16);
                e->start_lba   = fs_rd64le(p + 32);
                uint64_t end_l = fs_rd64le(p + 40);
                e->num_sectors = (end_l >= e->start_lba) ? (end_l - e->start_lba + 1ULL) : 0;
                uint64_t attrs = fs_rd64le(p + 48);
                e->bootable    = (attrs & (1ULL << 2)) ? 1 : 0;
                gpt_name_decode(p + 56, e->name);
                if (guid_eq(p, GUID_ESP)) e->role = PART_ROLE_ESP;
                else if (guid_eq(p, GUID_AMIGA_PFS3)) e->role = PART_ROLE_SYS;
                else if (guid_eq(p, GUID_LINUX)) e->role = PART_ROLE_LINUX;
                else if (guid_eq(p, GUID_MS_DATA)) e->role = PART_ROLE_WIN;
                else if (guid_eq(p, GUID_APPLE_HFS) || guid_eq(p, GUID_APPLE_APFS)) e->role = PART_ROLE_APPLE;
            }
        }
        return 0;
    }

    /* 3. Check MBR at LBA 0 */
    if (bd->read(bd, 0, 1, sec) == 0 && sec[510] == 0x55 && sec[511] == 0xAA) {
        int found = 0;
        for (int i = 0; i < 4 && out->count < PART_MAX_ENTRIES; i++) {
            const uint8_t *p = sec + 446 + i * 16;
            uint8_t ptype = p[4];
            if (ptype == 0) continue;
            found = 1;
            uint32_t start = fs_rd32le(p + 8);
            uint32_t cnt   = fs_rd32le(p + 12);
            if (ptype == 0x05 || ptype == 0x0F) {
                /* Extended MBR chain (EBR) */
                uint32_t ebr_base = start, ebr_cur = start;
                for (int k = 0; k < 16 && out->count < PART_MAX_ENTRIES; k++) {
                    uint8_t ebr[512];
                    if (bd->read(bd, ebr_cur, 1, ebr) != 0) break;
                    if (ebr[510] != 0x55 || ebr[511] != 0xAA) break;
                    const uint8_t *lp = ebr + 446;
                    if (lp[4]) {
                        part_entry_t *e = &out->entries[out->count++];
                        e->mbr_type = lp[4];
                        e->start_lba = (uint64_t)ebr_cur + fs_rd32le(lp + 8);
                        e->num_sectors = fs_rd32le(lp + 12);
                        e->name[0] = 'L'; e->name[1] = (char)('0' + k); e->name[2] = '\0';
                    }
                    const uint8_t *np = ebr + 446 + 16;
                    if (np[4] == 0) break;
                    ebr_cur = ebr_base + fs_rd32le(np + 8);
                }
            } else {
                part_entry_t *e = &out->entries[out->count++];
                e->mbr_type    = ptype;
                e->bootable    = (p[0] == 0x80) ? 1 : 0;
                e->start_lba   = start;
                e->num_sectors = cnt;
                e->name[0] = 'P'; e->name[1] = (char)('1' + i); e->name[2] = '\0';
            }
        }
        if (found) { out->scheme = PART_SCHEME_MBR; return 0; }
    }

    out->scheme = PART_SCHEME_NONE;
    return 0;
}

int part_write(fs_bdev_t *bd, const part_table_t *pt) {
    uint8_t sec[512];
    if (pt->scheme == PART_SCHEME_MBR) {
        mem_z(sec, 512);
        for (int i = 0; i < pt->count && i < 4; i++) {
            uint8_t *p = sec + 446 + i * 16;
            const part_entry_t *e = &pt->entries[i];
            p[0] = e->bootable ? 0x80 : 0x00;
            p[4] = e->mbr_type ? e->mbr_type : 0x0C;
            fs_wr32le(p + 8,  (uint32_t)e->start_lba);
            fs_wr32le(p + 12, (uint32_t)e->num_sectors);
        }
        sec[510] = 0x55; sec[511] = 0xAA;
        return bd->write(bd, 0, 1, sec);
    }

    if (pt->scheme == PART_SCHEME_GPT) {
        /* 1. Protective MBR at LBA 0 */
        mem_z(sec, 512);
        sec[446 + 4] = 0xEE;
        fs_wr32le(sec + 446 + 8, 1);
        uint64_t pmbr_sz = (bd->total_sectors > 0xFFFFFFFFULL) ? 0xFFFFFFFFULL : (bd->total_sectors - 1ULL);
        fs_wr32le(sec + 446 + 12, (uint32_t)pmbr_sz);
        sec[510] = 0x55; sec[511] = 0xAA;
        if (bd->write(bd, 0, 1, sec) != 0) return -1;

        /* 2. Build 128-entry partition array (32 sectors = 16 KiB) */
        uint8_t ents[32 * 512];
        mem_z(ents, sizeof(ents));
        for (int i = 0; i < pt->count && i < 128; i++) {
            const part_entry_t *e = &pt->entries[i];
            uint8_t *p = ents + i * 128;
            if (!guid_zero(e->type_guid)) mem_c(p, e->type_guid, 16);
            else if (e->role == PART_ROLE_ESP)   mem_c(p, GUID_ESP, 16);
            else if (e->role == PART_ROLE_SYS)   mem_c(p, GUID_AMIGA_PFS3, 16);
            else if (e->role == PART_ROLE_LINUX) mem_c(p, GUID_LINUX, 16);
            else if (e->role == PART_ROLE_APPLE) mem_c(p, GUID_APPLE_HFS, 16);
            else mem_c(p, GUID_MS_DATA, 16);

            /* Deterministic unique partition GUID */
            uint32_t seed = part_crc32(e->name, s_len(e->name)) ^ (uint32_t)(i * 0x9E3779B9U + 1);
            fs_wr32le(p + 16, seed);
            fs_wr32le(p + 20, (uint32_t)e->start_lba ^ 0xA6806001U);
            fs_wr32le(p + 24, (uint32_t)e->num_sectors);
            fs_wr32le(p + 28, 0x414D4947U);

            fs_wr64le(p + 32, e->start_lba);
            fs_wr64le(p + 40, e->start_lba + e->num_sectors - 1ULL);
            fs_wr64le(p + 48, e->bootable ? (1ULL << 2) : 0ULL);
            gpt_name_encode(e->name, p + 56);
        }
        uint32_t ents_crc = part_crc32(ents, sizeof(ents));
        if (bd->write(bd, 2, 32, ents) != 0) return -1;

        uint64_t last_lba = bd->total_sectors - 1ULL;
        uint64_t backup_ents_lba = last_lba - 32ULL;
        if (bd->total_sectors > 68) bd->write(bd, backup_ents_lba, 32, ents);

        /* Primary GPT Header at LBA 1 */
        mem_z(sec, 512);
        mem_c(sec, "EFI PART", 8);
        fs_wr32le(sec + 8,  0x00010000U); /* rev 1.0 */
        fs_wr32le(sec + 12, 92);          /* header size */
        fs_wr64le(sec + 24, 1);           /* current LBA */
        fs_wr64le(sec + 32, last_lba);    /* backup LBA */
        fs_wr64le(sec + 40, 34);          /* first usable LBA */
        fs_wr64le(sec + 48, last_lba - 33ULL); /* last usable LBA */
        fs_wr32le(sec + 56, 0x68060A51U);
        fs_wr32le(sec + 60, 0x414D4947U);
        fs_wr32le(sec + 64, 0x31333030U);
        fs_wr32le(sec + 68, (uint32_t)bd->total_sectors);
        fs_wr64le(sec + 72, 2);           /* entries start LBA */
        fs_wr32le(sec + 80, 128);         /* entry count */
        fs_wr32le(sec + 84, 128);         /* entry size */
        fs_wr32le(sec + 88, ents_crc);
        fs_wr32le(sec + 16, part_crc32(sec, 92));
        if (bd->write(bd, 1, 1, sec) != 0) return -1;

        /* Backup GPT Header at last LBA */
        if (bd->total_sectors > 68) {
            fs_wr32le(sec + 16, 0);
            fs_wr64le(sec + 24, last_lba);
            fs_wr64le(sec + 32, 1);
            fs_wr64le(sec + 72, backup_ents_lba);
            fs_wr32le(sec + 16, part_crc32(sec, 92));
            bd->write(bd, last_lba, 1, sec);
        }
        return 0;
    }

    if (pt->scheme == PART_SCHEME_RDB) {
        /* Write Amiga Rigid Disk Block (RDSK) at LBA 0 + PART blocks at LBA 1..N */
        uint32_t Heads = 16, SecsPerTrk = 63;
        uint32_t CylBlks = Heads * SecsPerTrk;
        uint32_t Cyls = (uint32_t)(bd->total_sectors / CylBlks);
        if (Cyls == 0) { Heads = 1; SecsPerTrk = 64; CylBlks = 64; Cyls = (uint32_t)(bd->total_sectors / 64); }

        mem_z(sec, 512);
        mem_c(sec, "RDSK", 4);
        fs_wr32be(sec + 4, 64);              /* summed longs */
        fs_wr32be(sec + 12, 7);              /* host ID */
        fs_wr32be(sec + 16, SecsPerTrk);
        fs_wr32be(sec + 20, Heads);          /* actually heads/surfaces */
        fs_wr32be(sec + 28, pt->count > 0 ? 1U : 0xFFFFFFFFU); /* rdb_PartitionList */
        fs_wr32be(sec + 32, 0xFFFFFFFFU);    /* FileSysHeaderList */
        fs_wr32be(sec + 64, Cyls);           /* rdb_Cylinders */
        fs_wr32be(sec + 68, SecsPerTrk);
        fs_wr32be(sec + 72, Heads);
        fs_wr32be(sec + 88, 0);              /* LoCylinder */
        fs_wr32be(sec + 92, Cyls ? Cyls - 1 : 0);
        fs_wr32be(sec + 128, CylBlks);
        fs_wr32be(sec + 132, 1);             /* rdb_RDBBlocksLo..Hi */
        fs_wr32be(sec + 136, (uint32_t)(CylBlks * 2 - 1));
        fs_wr32be(sec + 8, rdb_checksum_calc(sec, 64));
        if (bd->write(bd, 0, 1, sec) != 0) return -1;

        for (int i = 0; i < pt->count && i < 16; i++) {
            const part_entry_t *e = &pt->entries[i];
            mem_z(sec, 512);
            mem_c(sec, "PART", 4);
            fs_wr32be(sec + 4, 64);
            fs_wr32be(sec + 16, (i + 1 < pt->count) ? (uint32_t)(i + 2) : 0xFFFFFFFFU);
            fs_wr32be(sec + 20, e->bootable ? 1U : 0U);
            uint8_t nlen = (uint8_t)s_len(e->name);
            if (nlen > 31) nlen = 31;
            sec[36] = nlen;
            mem_c(sec + 37, e->name, nlen);
            /* DosEnvec at 128 */
            uint32_t lo = (uint32_t)(e->start_lba / CylBlks);
            uint32_t hi = (uint32_t)((e->start_lba + e->num_sectors - 1) / CylBlks);
            fs_wr32be(sec + 128 + 0*4, 16);        /* table size */
            fs_wr32be(sec + 128 + 1*4, 128);       /* size of block in longs */
            fs_wr32be(sec + 128 + 3*4, Heads);
            fs_wr32be(sec + 128 + 4*4, 1);
            fs_wr32be(sec + 128 + 5*4, SecsPerTrk);
            fs_wr32be(sec + 128 + 6*4, 2);
            fs_wr32be(sec + 128 + 9*4, lo);
            fs_wr32be(sec + 128 + 10*4, hi);
            fs_wr32be(sec + 128 + 11*4, 64);       /* numBuffers */
            fs_wr32be(sec + 128 + 16*4, e->dos_type ? e->dos_type : 0x50465303U); /* 'PFS\3' */
            fs_wr32be(sec + 8, rdb_checksum_calc(sec, 64));
            if (bd->write(bd, (uint64_t)(i + 1), 1, sec) != 0) return -1;
        }
        return 0;
    }

    return -1;
}

void part_fill_entry_defaults(part_entry_t *e, int fs_type, int role_override) {
    if (!e) return;
    mem_z(e->type_guid, 16);
    switch (fs_type) {
        case FS_TYPE_PFS3:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_SYS);
            e->mbr_type = 0x76;
            e->dos_type = 0x50465303U; /* 'PFS\3' */
            mem_c(e->type_guid, GUID_AMIGA_PFS3, 16);
            break;
        case FS_TYPE_OFS:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_DATA);
            e->mbr_type = 0x76;
            e->dos_type = 0x444F5300U; /* 'DOS\0' */
            mem_c(e->type_guid, GUID_AMIGA_PFS3, 16);
            break;
        case FS_TYPE_FFS:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_DATA);
            e->mbr_type = 0x76;
            e->dos_type = 0x444F5303U; /* 'DOS\3' */
            mem_c(e->type_guid, GUID_AMIGA_PFS3, 16);
            break;
        case FS_TYPE_FAT12:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_WIN);
            e->mbr_type = 0x01;
            e->dos_type = 0x4D534400U; /* 'MSD\0' */
            mem_c(e->type_guid, GUID_MS_DATA, 16);
            break;
        case FS_TYPE_FAT16:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_WIN);
            e->mbr_type = 0x06;
            e->dos_type = 0x4D534400U; /* 'MSD\0' */
            mem_c(e->type_guid, GUID_MS_DATA, 16);
            break;
        case FS_TYPE_FAT32:
            if (role_override == PART_ROLE_ESP) {
                e->role = PART_ROLE_ESP;
                e->mbr_type = 0xEF;
                mem_c(e->type_guid, GUID_ESP, 16);
            } else {
                e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_WIN);
                e->mbr_type = 0x0C;
                mem_c(e->type_guid, GUID_MS_DATA, 16);
            }
            e->dos_type = 0x46415432U; /* 'FAT2' */
            break;
        case FS_TYPE_EXFAT:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_WIN);
            e->mbr_type = 0x07;
            e->dos_type = 0x45584654U; /* 'EXFT' */
            mem_c(e->type_guid, GUID_MS_DATA, 16);
            break;
        case FS_TYPE_NTFS:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_WIN);
            e->mbr_type = 0x07;
            e->dos_type = 0x4E544653U; /* 'NTFS' */
            mem_c(e->type_guid, GUID_MS_DATA, 16);
            break;
        case FS_TYPE_EXT2:
        case FS_TYPE_EXT3:
        case FS_TYPE_EXT4:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_LINUX);
            e->mbr_type = 0x83;
            e->dos_type = 0x45585434U; /* 'EXT4' */
            mem_c(e->type_guid, GUID_LINUX, 16);
            break;
        case FS_TYPE_HFS:
        case FS_TYPE_HFSPLUS:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_APPLE);
            e->mbr_type = 0xAF;
            e->dos_type = 0x4846532BU; /* 'HFS+' */
            mem_c(e->type_guid, GUID_APPLE_HFS, 16);
            break;
        case FS_TYPE_APFS:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_APPLE);
            e->mbr_type = 0xAF;
            e->dos_type = 0x41504653U; /* 'APFS' */
            mem_c(e->type_guid, GUID_APPLE_APFS, 16);
            break;
        default:
            e->role = (uint8_t)(role_override >= 0 ? role_override : PART_ROLE_DATA);
            e->mbr_type = 0x0C;
            e->dos_type = 0x50465303U;
            mem_c(e->type_guid, GUID_MS_DATA, 16);
            break;
    }
}

