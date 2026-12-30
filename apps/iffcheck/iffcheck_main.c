/*
 * iffcheck / iffinfo - EA IFF 85 Validator & Chunk Tree Inspector
 * Clean-room implementation matching the August 1, 1987 EA IFF 85 Standard.
 *
 * Usage:
 *   iffcheck [-q] [-v] <file.iff> [...]
 *   iffinfo  [-q] [-v] <file.iff> [...]
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define MAKE_ID(a,b,c,d) (((uint32_t)(uint8_t)(a)<<24)|((uint32_t)(uint8_t)(b)<<16)|((uint32_t)(uint8_t)(c)<<8)|((uint32_t)(uint8_t)(d)))

static uint32_t r32be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint16_t r16be(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static void id_str(uint32_t id, char out[5]) {
    out[0] = (char)((id >> 24) & 0xFF);
    out[1] = (char)((id >> 16) & 0xFF);
    out[2] = (char)((id >> 8) & 0xFF);
    out[3] = (char)(id & 0xFF);
    out[4] = '\0';
}
static int good_id(uint32_t id) {
    if (id == MAKE_ID(' ',' ',' ',' ')) return 1;
    for (int i = 0; i < 4; i++) {
        uint8_t c = (uint8_t)((id >> (24 - i * 8)) & 0xFF);
        if (c < 0x20 || c > 0x7E) return 0;
    }
    return ((id >> 24) & 0xFF) != ' ';
}
static int good_type(uint32_t id) {
    if (!good_id(id)) return 0;
    for (int i = 0; i < 4; i++) {
        uint8_t c = (uint8_t)((id >> (24 - i * 8)) & 0xFF);
        if (c == ' ' && i < 3) return 0;
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')) return 0;
    }
    return 1;
}
static int is_container(uint32_t id) {
    return id == MAKE_ID('F','O','R','M') || id == MAKE_ID('L','I','S','T') ||
           id == MAKE_ID('C','A','T',' ') || id == MAKE_ID('P','R','O','P');
}

typedef struct check_state {
    int quiet;
    int verbose;
    int errors;
    int warnings;
    int chunks;
} check_state_t;

static void print_chunk_detail(uint32_t id, const uint8_t *p, uint32_t sz, int depth, check_state_t *st) {
    if (st->quiet) return;
    char pad[64];
    int pl = depth * 2; if (pl > 60) pl = 60;
    memset(pad, ' ', (size_t)pl); pad[pl] = '\0';

    if (id == MAKE_ID('B','M','H','D') && sz >= 16) {
        static const char *msk[4] = { "none", "hasMask", "transparentColor", "lasso" };
        static const char *cmp[2] = { "none", "ByteRun1" };
        uint8_t m = p[9], c = p[10];
        printf("%s    %ux%u, %u planes, mask=%s, comp=%s, aspect=%u:%u",
               pad, (unsigned)r16be(p), (unsigned)r16be(p + 2), (unsigned)p[8],
               (m < 4) ? msk[m] : "?", (c < 2) ? cmp[c] : "?",
               (unsigned)p[14], (unsigned)p[15]);
        if (sz >= 20) printf(", page=%ux%u", (unsigned)r16be(p + 16), (unsigned)r16be(p + 18));
        printf("\n");
    } else if (id == MAKE_ID('C','M','A','P')) {
        printf("%s    %u RGB palette entries%s\n", pad, (unsigned)(sz / 3U),
               (sz % 3U) ? " (non-multiple of 3!)" : "");
    } else if (id == MAKE_ID('C','A','M','G') && sz >= 4) {
        uint32_t m = r32be(p);
        printf("%s    mode=0x%08X%s%s%s%s\n", pad, (unsigned)m,
               (m & 0x8000U) ? " HIRES" : "", (m & 0x0004U) ? " LACE" : "",
               (m & 0x0080U) ? " EHB" : "", (m & 0x0800U) ? " HAM" : "");
    } else if (id == MAKE_ID('G','R','A','B') && sz >= 4) {
        printf("%s    hotspot=(%d, %d)\n", pad, (int)(int16_t)r16be(p), (int)(int16_t)r16be(p + 2));
    } else if (id == MAKE_ID('C','R','N','G') && sz >= 8) {
        printf("%s    regs=%u..%u rate=%d active=%d\n", pad,
               (unsigned)p[6], (unsigned)p[7], (int)(int16_t)r16be(p + 2), (int)(int16_t)r16be(p + 4));
    } else if (id == MAKE_ID('S','P','R','T') && sz >= 2) {
        printf("%s    sprite precedence=%u\n", pad, (unsigned)r16be(p));
    } else if (id == MAKE_ID('V','H','D','R') && sz >= 16) {
        printf("%s    oneShot=%u repeat=%u hiCycle=%u rate=%u Hz octaves=%u comp=%u",
               pad, (unsigned)r32be(p), (unsigned)r32be(p + 4), (unsigned)r32be(p + 8),
               (unsigned)r16be(p + 12), (unsigned)p[14], (unsigned)p[15]);
        if (sz >= 20) printf(" vol=0x%X", (unsigned)r32be(p + 16));
        printf("\n");
    } else if (id == MAKE_ID('C','H','A','N') && sz >= 4) {
        uint32_t ch = r32be(p);
        printf("%s    channel=%s (0x%X)\n", pad,
               ch == 6 ? "STEREO" : ch == 4 ? "RIGHT" : ch == 2 ? "LEFT" : "UNKNOWN", (unsigned)ch);
    } else if (id == MAKE_ID('P','A','N',' ') && sz >= 4) {
        printf("%s    pan=0x%08X\n", pad, (unsigned)r32be(p));
    } else if (id == MAKE_ID('S','H','D','R') && sz >= 4) {
        uint16_t t = r16be(p);
        printf("%s    tempo=%u (~%u BPM) volume=%u tracks=%u\n", pad,
               (unsigned)t, (unsigned)(t / 128U), (unsigned)p[2], (unsigned)p[3]);
    } else if (id == MAKE_ID('I','N','S','1') && sz >= 4) {
        printf("%s    reg=%u type=%u name=\"%.*s\"\n", pad,
               (unsigned)p[0], (unsigned)p[1], (int)(sz - 4), (const char *)(p + 4));
    } else if (id == MAKE_ID('T','R','A','K')) {
        uint32_t notes = 0, rests = 0, clefs = 0, tempos = 0;
        for (uint32_t i = 0; i + 1 < sz; i += 2) {
            uint8_t sid = p[i];
            if (sid <= 127) notes++;
            else if (sid == 128) rests++;
            else if (sid == 135) clefs++;
            else if (sid == 136) tempos++;
        }
        printf("%s    %u SEvents (%u notes, %u rests, %u clefs, %u tempos)\n", pad,
               (unsigned)(sz / 2U), (unsigned)notes, (unsigned)rests, (unsigned)clefs, (unsigned)tempos);
    } else if (id == MAKE_ID('A','N','H','D') && sz >= 20) {
        static const char *ops[6] = { "Direct", "XOR", "LongDelta", "ShortDelta", "ShortVert", "ByteVert" };
        uint8_t op = p[0];
        printf("%s    op=%u (%s) %ux%u reltime=%u jiffies interleave=%u\n", pad,
               (unsigned)op, (op < 6) ? ops[op] : "?", (unsigned)r16be(p + 2), (unsigned)r16be(p + 4),
               (unsigned)r32be(p + 14), (unsigned)p[18]);
    } else if (id == MAKE_ID('F','O','N','S') && sz >= 4) {
        printf("%s    id=%u %s %s name=\"%.*s\"\n", pad, (unsigned)p[0],
               p[2] ? "prop" : "mono", p[3] ? "serif" : "sans",
               (int)(sz - 4), (const char *)(p + 4));
    } else if (id == MAKE_ID('N','E','S','T') && sz >= 2) {
        printf("%s    level=%u\n", pad, (unsigned)r16be(p));
    } else if (id == MAKE_ID('N','A','M','E') || id == MAKE_ID('A','U','T','H') ||
               id == MAKE_ID('(','c',')',' ') || id == MAKE_ID('A','N','N','O') ||
               id == MAKE_ID('F','V','E','R') || (st->verbose && (id == MAKE_ID('C','H','R','S') || id == MAKE_ID('T','E','X','T')))) {
        uint32_t show = (sz > 64) ? 64 : sz;
        printf("%s    \"%.*s%s\"\n", pad, (int)show, (const char *)p, sz > 64 ? "..." : "");
    }
}

static void walk_iff(const uint8_t *buf, uint32_t off, uint32_t end, uint32_t parent_id, int depth, check_state_t *st) {
    char sp[64];
    int pl = depth * 2; if (pl > 60) pl = 60;
    memset(sp, ' ', (size_t)pl); sp[pl] = '\0';
    int seen_non_prop = 0;
    int has_bmhd = 0, has_body = 0, has_abit = 0, has_vhdr = 0, has_shdr = 0;
    uint32_t form_type = 0;

    while (off < end) {
        if (off + 8 > end) {
            fprintf(stderr, "ERROR: Truncated chunk header at offset 0x%X (only %u bytes left)\n",
                    (unsigned)off, (unsigned)(end - off));
            st->errors++;
            return;
        }
        uint32_t cid = r32be(buf + off);
        uint32_t csz = r32be(buf + off + 4);
        char cs[5]; id_str(cid, cs);
        st->chunks++;
        if (!good_id(cid)) {
            fprintf(stderr, "ERROR: Invalid chunk ID 0x%08X at offset 0x%X\n", (unsigned)cid, (unsigned)off);
            st->errors++;
        }
        if (off + 8 + csz > end) {
            fprintf(stderr, "ERROR: Chunk '%s' at 0x%X claims %u bytes (exceeds container end 0x%X)\n",
                    cs, (unsigned)off, (unsigned)csz, (unsigned)end);
            st->errors++;
            return;
        }
        if (depth == 0 && cid != MAKE_ID('F','O','R','M') && cid != MAKE_ID('L','I','S','T') && cid != MAKE_ID('C','A','T',' ')) {
            fprintf(stderr, "ERROR: Top-level chunk '%s' must be FORM, LIST, or CAT \n", cs);
            st->errors++;
        }
        if (is_container(cid)) {
            if (csz < 4) {
                fprintf(stderr, "ERROR: Container '%s' at 0x%X has size %u < 4\n", cs, (unsigned)off, (unsigned)csz);
                st->errors++;
                return;
            }
            uint32_t ftype = r32be(buf + off + 8);
            char ts[5]; id_str(ftype, ts);
            if (!good_type(ftype)) {
                fprintf(stderr, "WARNING: Non-standard container type '%s' (0x%08X) at 0x%X\n", ts, (unsigned)ftype, (unsigned)off);
                st->warnings++;
            }
            if (cid == MAKE_ID('P','R','O','P')) {
                if (parent_id != MAKE_ID('L','I','S','T')) {
                    fprintf(stderr, "ERROR: PROP '%s' at 0x%X is illegal outside LIST\n", ts, (unsigned)off);
                    st->errors++;
                } else if (seen_non_prop) {
                    fprintf(stderr, "WARNING: PROP '%s' at 0x%X appears after FORM/LIST/CAT inside LIST\n", ts, (unsigned)off);
                    st->warnings++;
                }
            } else {
                seen_non_prop = 1;
            }
            if (!st->quiet) {
                printf("%s%s '%s'  size=%u  (0x%X)\n", sp, cs, ts, (unsigned)csz, (unsigned)off);
            }
            if (depth < 16) {
                walk_iff(buf, off + 12, off + 8 + csz, cid, depth + 1, st);
            } else {
                fprintf(stderr, "ERROR: Nesting depth > 16 at 0x%X\n", (unsigned)off);
                st->errors++;
            }
            form_type = ftype;
            (void)form_type;
        } else {
            if (cid == MAKE_ID('B','M','H','D')) has_bmhd = 1;
            if (cid == MAKE_ID('B','O','D','Y')) has_body = 1;
            if (cid == MAKE_ID('A','B','I','T')) has_abit = 1;
            if (cid == MAKE_ID('V','H','D','R')) has_vhdr = 1;
            if (cid == MAKE_ID('S','H','D','R')) has_shdr = 1;
            if (!st->quiet) {
                printf("%s.%s  size=%u  (0x%X)%s\n", sp, cs, (unsigned)csz, (unsigned)off,
                       (csz & 1) ? " [pad]" : "");
            }
            print_chunk_detail(cid, buf + off + 8, csz, depth, st);
        }
        uint32_t next = off + 8 + csz;
        if (csz & 1) {
            if (next >= end && depth > 0) {
                fprintf(stderr, "WARNING: Odd chunk '%s' missing pad byte before container end at 0x%X\n", cs, (unsigned)next);
                st->warnings++;
            } else if (next < end && buf[next] != 0) {
                fprintf(stderr, "WARNING: Non-zero pad byte (0x%02X) after '%s' at 0x%X\n",
                        (unsigned)buf[next], cs, (unsigned)next);
                st->warnings++;
            }
            next++;
        }
        off = next;
    }
    (void)has_bmhd; (void)has_body; (void)has_abit; (void)has_vhdr; (void)has_shdr;
}

static int check_file(const char *path, int quiet, int verbose) {
    FILE *fp = fopen(path, "rb");
    if (!fp) { fprintf(stderr, "iffcheck: cannot open '%s'\n", path); return 2; }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 12) { fclose(fp); fprintf(stderr, "ERROR: '%s' too small (%ld bytes) for EA IFF 85\n", path, sz); return 1; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(fp); return 2; }
    if ((long)fread(buf, 1, (size_t)sz, fp) != sz) { free(buf); fclose(fp); return 2; }
    fclose(fp);

    check_state_t st = { quiet, verbose, 0, 0, 0 };
    if (!quiet) printf("=== %s (%ld bytes) ===\n", path, sz);
    uint32_t top_sz = r32be(buf + 4);
    uint32_t end = (top_sz + 8U <= (uint32_t)sz) ? (top_sz + 8U + (top_sz & 1U)) : (uint32_t)sz;
    walk_iff(buf, 0, end, 0, 0, &st);
    if (top_sz + 8U + (top_sz & 1U) < (uint32_t)sz) {
        if (!quiet) printf("  Note: %u trailing byte(s) after top-level IFF chunk (ignored per EA IFF 85)\n",
                           (unsigned)((uint32_t)sz - (top_sz + 8U + (top_sz & 1U))));
    }
    if (!quiet) {
        printf("Result: %s (%d chunk(s), %d error(s), %d warning(s))\n",
               st.errors ? "INVALID" : "OK", st.chunks, st.errors, st.warnings);
    }
    free(buf);
    return st.errors ? 1 : 0;
}

int main(int argc, char **argv) {
    int quiet = 0, verbose = 0, rc = 0, files = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-q") == 0) quiet = 1;
        else if (strcmp(argv[i], "-v") == 0) verbose = 1;
        else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: iffcheck [-q] [-v] <file.iff> [...]\n");
            printf("EA IFF 85 (1987) validator & chunk tree inspector (alias: iffinfo)\n");
            return 0;
        } else {
            files++;
            int r = check_file(argv[i], quiet, verbose);
            if (r > rc) rc = r;
        }
    }
    if (!files) {
        fprintf(stderr, "Usage: iffcheck [-q] [-v] <file.iff> [...]\n");
        return 1;
    }
    return rc;
}
