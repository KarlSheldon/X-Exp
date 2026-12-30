/* Clean-room ELF32 (m68k ET_EXEC with -Wl,-q) to AmigaDOS Hunk converter.
 * Pure C11, zero VLAs, zero compiler extensions, MSVC-compatible. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ELF_MAGIC0 0x7FU
#define ELF_CLASS32 1U
#define ELF_DATA2MSB 2U
#define ET_EXEC 2U
#define EM_68K 4U

#define SHT_PROGBITS 1U
#define SHT_SYMTAB   2U
#define SHT_STRTAB   3U
#define SHT_RELA     4U
#define SHT_NOBITS   8U

#define SHF_ALLOC    2U
#define SHN_UNDEF    0U
#define SHN_ABS      0xFFF1U

#define R_68K_NONE   0U
#define R_68K_32     1U
#define R_68K_16     2U
#define R_68K_8      3U
#define R_68K_PC32   4U
#define R_68K_PC16   5U
#define R_68K_PC8    6U

#define HUNK_CODE    0x000003E9U
#define HUNK_DATA    0x000003EAU
#define HUNK_BSS     0x000003EBU
#define HUNK_RELOC32 0x000003ECU
#define HUNK_END     0x000003F2U
#define HUNK_HEADER  0x000003F3U

static uint16_t rbe16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t rbe32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static void wbe32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFU);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8) & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

static void put_be32(FILE *fp, uint32_t v) {
    uint8_t b[4];
    wbe32(b, v);
    fwrite(b, 1, 4, fp);
}

typedef struct {
    uint32_t target_hunk;
    uint32_t offset;
} reloc_ent_t;

typedef struct {
    uint32_t type;       /* HUNK_CODE, HUNK_DATA, HUNK_BSS */
    uint32_t sec_idx;
    uint32_t sh_addr;
    uint32_t size;
    uint32_t pad_size;
    uint8_t *data;
    reloc_ent_t *relocs;
    size_t reloc_cnt;
    size_t reloc_cap;
} out_hunk_t;

static int add_reloc(out_hunk_t *h, uint32_t target, uint32_t off) {
    if (h->reloc_cnt == h->reloc_cap) {
        size_t nc = h->reloc_cap ? h->reloc_cap * 2U : 64U;
        reloc_ent_t *nr = (reloc_ent_t *)realloc(h->relocs, nc * sizeof(reloc_ent_t));
        if (!nr) return -1;
        h->relocs = nr;
        h->reloc_cap = nc;
    }
    h->relocs[h->reloc_cnt].target_hunk = target;
    h->relocs[h->reloc_cnt].offset = off;
    h->reloc_cnt++;
    return 0;
}

static uint8_t *read_file_all(const char *path, size_t *out_sz) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long lsz = ftell(fp);
    if (lsz <= 0) { fclose(fp); return NULL; }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return NULL; }
    size_t sz = (size_t)lsz;
    uint8_t *buf = (uint8_t *)malloc(sz);
    if (!buf) { fclose(fp); return NULL; }
    if (fread(buf, 1, sz, fp) != sz) { free(buf); fclose(fp); return NULL; }
    fclose(fp);
    *out_sz = sz;
    return buf;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "Usage: elf2hunk <input.elf> <output.hunk>\n");
        return 1;
    }
    const char *in_path = argv[1];
    const char *out_path = argv[2];
    size_t esz = 0;
    uint8_t *elf = read_file_all(in_path, &esz);
    if (!elf || esz < 52U) {
        fprintf(stderr, "elf2hunk: cannot read '%s'\n", in_path);
        free(elf);
        return 1;
    }
    if (elf[0] != ELF_MAGIC0 || elf[1] != 'E' || elf[2] != 'L' || elf[3] != 'F' ||
        elf[4] != ELF_CLASS32 || elf[5] != ELF_DATA2MSB) {
        fprintf(stderr, "elf2hunk: not a big-endian ELF32 file\n");
        free(elf);
        return 1;
    }
    uint16_t e_type = rbe16(elf + 16);
    uint16_t e_mach = rbe16(elf + 18);
    if (e_type != ET_EXEC || e_mach != EM_68K) {
        fprintf(stderr, "elf2hunk: expected m68k ET_EXEC (type=%u mach=%u)\n",
                (unsigned)e_type, (unsigned)e_mach);
        free(elf);
        return 1;
    }
    uint32_t e_shoff = rbe32(elf + 32);
    uint16_t e_shentsize = rbe16(elf + 46);
    uint16_t e_shnum = rbe16(elf + 48);
    uint16_t e_shstrndx = rbe16(elf + 50);
    if (e_shnum == 0 || e_shentsize < 40U ||
        (size_t)e_shoff + (size_t)e_shnum * (size_t)e_shentsize > esz) {
        fprintf(stderr, "elf2hunk: invalid section header table\n");
        free(elf);
        return 1;
    }
    const uint8_t *sh_str_hdr = elf + e_shoff + (size_t)e_shstrndx * e_shentsize;
    uint32_t shstr_off = (e_shstrndx < e_shnum) ? rbe32(sh_str_hdr + 16) : 0;
    uint32_t shstr_sz  = (e_shstrndx < e_shnum) ? rbe32(sh_str_hdr + 20) : 0;
    if ((size_t)shstr_off + shstr_sz > esz) {
        fprintf(stderr, "elf2hunk: invalid shstrtab\n");
        free(elf);
        return 1;
    }

    int *sec_to_hunk = (int *)malloc((size_t)e_shnum * sizeof(int));
    uint32_t *sec_addr = (uint32_t *)calloc((size_t)e_shnum, sizeof(uint32_t));
    if (!sec_to_hunk || !sec_addr) {
        fprintf(stderr, "elf2hunk: out of memory\n");
        free(sec_to_hunk); free(sec_addr); free(elf);
        return 1;
    }
    for (uint16_t i = 0; i < e_shnum; i++) sec_to_hunk[i] = -1;

    out_hunk_t hunks[3];
    memset(hunks, 0, sizeof(hunks));
    uint32_t nhunks = 0;

    int sec_text = -1, sec_data = -1, sec_bss = -1;
    for (uint16_t i = 1; i < e_shnum; i++) {
        const uint8_t *sh = elf + e_shoff + (size_t)i * e_shentsize;
        uint32_t nm_off = rbe32(sh + 0);
        uint32_t stype  = rbe32(sh + 4);
        uint32_t sflags = rbe32(sh + 8);
        uint32_t saddr  = rbe32(sh + 12);
        uint32_t ssz    = rbe32(sh + 20);
        const char *sname = (nm_off < shstr_sz) ? (const char *)(elf + shstr_off + nm_off) : "";
        sec_addr[i] = saddr;
        if (!(sflags & SHF_ALLOC) || ssz == 0) continue;
        if (strcmp(sname, ".text") == 0 && stype == SHT_PROGBITS) {
            sec_text = (int)i;
        } else if (strcmp(sname, ".data") == 0 && stype == SHT_PROGBITS) {
            sec_data = (int)i;
        } else if (strcmp(sname, ".bss") == 0 && stype == SHT_NOBITS) {
            sec_bss = (int)i;
        } else {
            fprintf(stderr, "elf2hunk: warning: unmapped alloc section '%s' (size %u)\n", sname, (unsigned)ssz);
        }
    }
    if (sec_text < 0) {
        fprintf(stderr, "elf2hunk: missing .text section (use amiga_hunk.ld)\n");
        free(sec_to_hunk); free(sec_addr); free(elf);
        return 1;
    }

    int init_secs[3] = { sec_text, sec_data, sec_bss };
    uint32_t init_types[3] = { HUNK_CODE, HUNK_DATA, HUNK_BSS };
    int rc = 0;
    for (int k = 0; k < 3; k++) {
        int si = init_secs[k];
        if (si < 0) continue;
        const uint8_t *sh = elf + e_shoff + (size_t)si * e_shentsize;
        uint32_t saddr = rbe32(sh + 12);
        uint32_t soff  = rbe32(sh + 16);
        uint32_t ssz   = rbe32(sh + 20);
        uint32_t psz   = (ssz + 3U) & ~3U;
        out_hunk_t *oh = &hunks[nhunks];
        oh->type = init_types[k];
        oh->sec_idx = (uint32_t)si;
        oh->sh_addr = saddr;
        oh->size = ssz;
        oh->pad_size = psz;
        if (oh->type != HUNK_BSS) {
            if ((size_t)soff + ssz > esz) {
                fprintf(stderr, "elf2hunk: section %d truncated\n", si);
                rc = 1;
                goto done;
            }
            oh->data = (uint8_t *)calloc(1, psz ? psz : 4U);
            if (!oh->data) { fprintf(stderr, "elf2hunk: OOM\n"); rc = 1; goto done; }
            memcpy(oh->data, elf + soff, ssz);
        }
        sec_to_hunk[si] = (int)nhunks;
        nhunks++;
    }

    /* Process SHT_RELA sections emitted by ld -q */
    for (uint16_t i = 1; i < e_shnum; i++) {
        const uint8_t *sh = elf + e_shoff + (size_t)i * e_shentsize;
        uint32_t stype = rbe32(sh + 4);
        if (stype != SHT_RELA) continue;
        uint32_t roff = rbe32(sh + 16);
        uint32_t rsz  = rbe32(sh + 20);
        uint32_t sym_si = rbe32(sh + 24);
        uint32_t tgt_si = rbe32(sh + 28);
        uint32_t entsz  = rbe32(sh + 36);
        if (tgt_si >= e_shnum || sec_to_hunk[tgt_si] < 0) continue;
        if (sym_si >= e_shnum || entsz < 12U || (size_t)roff + rsz > esz) continue;

        int src_hidx = sec_to_hunk[tgt_si];
        out_hunk_t *src_h = &hunks[src_hidx];
        if (src_h->type == HUNK_BSS || !src_h->data) continue;

        const uint8_t *sym_sh = elf + e_shoff + (size_t)sym_si * e_shentsize;
        if (rbe32(sym_sh + 4) != SHT_SYMTAB) continue;
        uint32_t sym_off = rbe32(sym_sh + 16);
        uint32_t sym_sz  = rbe32(sym_sh + 20);
        uint32_t sym_es  = rbe32(sym_sh + 36);
        if (sym_es < 16U || (size_t)sym_off + sym_sz > esz) continue;
        uint32_t sym_cnt = sym_sz / sym_es;

        uint32_t nrel = rsz / entsz;
        for (uint32_t r = 0; r < nrel; r++) {
            const uint8_t *re = elf + roff + (size_t)r * entsz;
            uint32_t r_offset = rbe32(re + 0);
            if (sec_addr[tgt_si] != 0U && r_offset >= sec_addr[tgt_si]) {
                r_offset -= sec_addr[tgt_si];
            }
            uint32_t r_info   = rbe32(re + 4);
            int32_t  r_addend = (int32_t)rbe32(re + 8);
            uint32_t rtype = r_info & 0xFFU;
            uint32_t sidx  = r_info >> 8;
            if (rtype == R_68K_NONE) continue;
            if (sidx >= sym_cnt) {
                fprintf(stderr, "elf2hunk: bad symbol index %u\n", (unsigned)sidx);
                rc = 1;
                goto done;
            }
            const uint8_t *sym = elf + sym_off + (size_t)sidx * sym_es;
            uint32_t st_value = rbe32(sym + 4);
            uint16_t st_shndx = rbe16(sym + 14);

            if (rtype == R_68K_32) {
                if (st_shndx == SHN_UNDEF || st_shndx == SHN_ABS) continue;
                if (st_shndx >= e_shnum || sec_to_hunk[st_shndx] < 0) {
                    fprintf(stderr, "elf2hunk: R_68K_32 targets unmapped section %u (sym=%u)\n",
                            (unsigned)st_shndx, (unsigned)sidx);
                    rc = 1;
                    goto done;
                }
                int th = sec_to_hunk[st_shndx];
                int64_t toff64 = (int64_t)st_value + (int64_t)r_addend - (int64_t)sec_addr[st_shndx];
                if (r_offset + 4U > src_h->pad_size) {
                    fprintf(stderr, "elf2hunk: R_68K_32 offset out of range: 0x%x\n", (unsigned)r_offset);
                    rc = 1;
                    goto done;
                }
                wbe32(src_h->data + r_offset, (uint32_t)toff64);
                if (add_reloc(src_h, (uint32_t)th, r_offset) != 0) {
                    fprintf(stderr, "elf2hunk: OOM recording reloc\n");
                    rc = 1;
                    goto done;
                }
            } else if (rtype == R_68K_PC32 || rtype == R_68K_PC16 || rtype == R_68K_PC8) {
                if (st_shndx != SHN_UNDEF && st_shndx != SHN_ABS &&
                    st_shndx < e_shnum && sec_to_hunk[st_shndx] >= 0 &&
                    sec_to_hunk[st_shndx] != src_hidx) {
                    fprintf(stderr, "elf2hunk: cross-hunk PC-relative reloc type %u not supported\n",
                            (unsigned)rtype);
                    rc = 1;
                    goto done;
                }
            } else if (rtype == R_68K_16 || rtype == R_68K_8) {
                if (st_shndx != SHN_ABS && st_shndx != SHN_UNDEF) {
                    fprintf(stderr, "elf2hunk: unsupported absolute narrow reloc type %u\n", (unsigned)rtype);
                    rc = 1;
                    goto done;
                }
            }
        }
    }

    FILE *out = fopen(out_path, "wb");
    if (!out) {
        fprintf(stderr, "elf2hunk: cannot open output '%s'\n", out_path);
        rc = 1;
        goto done;
    }
    put_be32(out, HUNK_HEADER);
    put_be32(out, 0);          /* no resident library names */
    put_be32(out, nhunks);     /* table size */
    put_be32(out, 0);          /* first hunk */
    put_be32(out, nhunks - 1U);/* last hunk */
    for (uint32_t h = 0; h < nhunks; h++) {
        put_be32(out, hunks[h].pad_size / 4U);
    }
    for (uint32_t h = 0; h < nhunks; h++) {
        out_hunk_t *oh = &hunks[h];
        uint32_t nl = oh->pad_size / 4U;
        put_be32(out, oh->type);
        put_be32(out, nl);
        if (oh->type == HUNK_BSS) {
            put_be32(out, HUNK_END);
            continue;
        }
        if (oh->pad_size > 0) fwrite(oh->data, 1, oh->pad_size, out);
        if (oh->reloc_cnt > 0) {
            int wrote_hdr = 0;
            for (uint32_t t = 0; t < nhunks; t++) {
                uint32_t cnt = 0;
                for (size_t r = 0; r < oh->reloc_cnt; r++) {
                    if (oh->relocs[r].target_hunk == t) cnt++;
                }
                if (!cnt) continue;
                if (!wrote_hdr) {
                    put_be32(out, HUNK_RELOC32);
                    wrote_hdr = 1;
                }
                put_be32(out, cnt);
                put_be32(out, t);
                for (size_t r = 0; r < oh->reloc_cnt; r++) {
                    if (oh->relocs[r].target_hunk == t) put_be32(out, oh->relocs[r].offset);
                }
            }
            if (wrote_hdr) put_be32(out, 0);
        }
        put_be32(out, HUNK_END);
    }
    fclose(out);

done:
    for (int k = 0; k < 3; k++) {
        free(hunks[k].data);
        free(hunks[k].relocs);
    }
    free(sec_to_hunk);
    free(sec_addr);
    free(elf);
    return rc;
}
