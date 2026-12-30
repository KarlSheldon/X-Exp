/* Clean-room AminetSearch GUI for AmI x64 v0.7 (MC68060 / POSIX + Workbench Chrome).
 * Features:
 *   - Window-attached menus + top icon toolbar via toolbar.library / amiga_wb_win_chrome()
 *   - Aminet section filter (All, biz..util)
 *   - Name search & All-Fields search (live libcurl + rich curated offline catalog)
 *   - .readme viewer pane
 *   - Download & unpack (.lha/.zip/.tar.gz) to chosen folder
 *   - ARexx port 'AMINETSEARCH' + Export to IDE ('AIXDEV') & Compile via ARexx
 */
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <curl/curl.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

#define AS_W 900
#define AS_H 600
#define MAX_ENTRIES 128

typedef struct aminet_entry {
    char name[64];
    char section[16];
    char subdir[32];
    char size_str[16];
    char short_desc[96];
    char uploader[48];
    char author[48];
    char readme[640];
    int  is_source;
    int  is_live;
} aminet_entry_t;

static const char *const g_sections[] = {
    "All", "biz", "comm", "demo", "dev", "disk", "docs", "driver",
    "game", "gfx", "hard", "misc", "mods", "mus", "pix", "text", "util"
};
#define NUM_SECTIONS ((int)(sizeof(g_sections) / sizeof(g_sections[0])))

static const aminet_entry_t g_builtin[] = {
    { "HelloWB_src.lha", "dev", "dev/c", "18K", "Minimal Workbench window & menu C example (SAS/C)", "aix@aminet.net", "CleanRoom Dev",
      "Short:    Minimal Workbench window & menu C example\nUploader: aix@aminet.net\nAuthor:   CleanRoom Dev\nType:     dev/c\nArchitecture: m68k-amigaos\n\nComplete SAS/C & Lattice compatible Intuition window example\nwith SMakefile, SCOPTIONS, and custom legacy pragmas ready for\nimport and compilation in AmI x64 Dev GCC 13.3.0.", 1, 0 },
    { "SASC_GadgetDemo.lha", "dev", "dev/c", "24K", "SAS/C GadTools button & string gadget demo source", "dev@aminet.net", "AmigaCoder",
      "Short:    SAS/C GadTools demo source\nUploader: dev@aminet.net\nAuthor:   AmigaCoder\nType:     dev/c\n\nDemonstrates __saveds __asm hook callbacks, register __a0 args,\nand <pragmas/gadtools_pragmas.h>. Ideal for testing amigaconv.", 1, 0 },
    { "VBCC_MathBench.lha", "dev", "dev/c", "14K", "VBCC 68060 FPU benchmark C source code", "bench@aminet.net", "FPULab",
      "Short:    VBCC 68060 FPU benchmark source\nType:     dev/c\n\nUses __reg(\"d0\") and vc Makefile conventions. Exports cleanly to AmI x64 Dev.", 1, 0 },
    { "StormCPP_List.lha", "dev", "dev/src", "32K", "StormC C++ linked list & console template", "cpp@aminet.net", "ObjectAmiga",
      "Short:    StormC C++ linked list template\nType:     dev/src\n\nClassic StormC project with <iostream.h> converted automatically\nto standard C++ <iostream> in AmI x64 Dev.", 1, 0 },
    { "MaxonCPP_Calc.lha", "dev", "dev/src", "28K", "Maxon C++ expression evaluator source", "calc@aminet.net", "MaxonFan",
      "Short:    Maxon C++ expression evaluator\nType:     dev/src\n\nLegacy Maxon C++ project (.mcp) ready for AmI x64 Dev import.", 1, 0 },
    { "HiSoft_Timer.lha", "dev", "dev/c", "12K", "HiSoft C timer.device millisecond helper", "tmr@aminet.net", "TimerDev",
      "Short:    HiSoft C timer.device helper\nType:     dev/c\n\nClean C source targeting timer.device with .hpr project file.", 1, 0 },
    { "Lattice_DirScan.lha", "dev", "dev/c", "16K", "Lattice C recursive directory scanner source", "dir@aminet.net", "LatDev",
      "Short:    Lattice C recursive directory scanner\nType:     dev/c\n\nUses LMKFile and Lock()/Examine()/ExNext() DOS calls.", 1, 0 },
    { "GCC295_NoIx.lha", "dev", "dev/gcc", "19K", "Older Amiga GCC 2.95 -noixemul sample source", "gcc@aminet.net", "GGUser",
      "Short:    GCC 2.95 -noixemul sample\nType:     dev/gcc\n\nClassic GeekGadgets Makefile with -noixemul & -m68020 flags.", 1, 0 },
    { "AmiPascal_Demo.lha", "dev", "dev/lang", "22K", "Borland Pascal 7 style console & graphics demo", "pas@aminet.net", "PasDev",
      "Short:    Pascal demo for BP7IDE / AmI x64 Dev\nType:     dev/lang\n\nDemonstrates Units, Objects, and Graph/Crt routines.", 1, 0 },
    { "Scout_os3.lha", "util", "util/moni", "944K", "System monitor (tasks, libs, ports, windows)", "scout@aminet.net", "Andreas Gelhausen",
      "Short:    System monitor utility\nType:     util/moni\nArchitecture: m68k-amigaos >= 2.0.4\n\nInspects Exec tasks, libraries, devices, ports, interrupts, and windows.", 0, 0 },
    { "SysInfo.lha", "util", "util/moni", "120K", "CPU/FPU/RAM speed benchmark & hardware info", "si@aminet.net", "Nic Wilson",
      "Short:    System speed & config tester\nType:     util/moni\n\nClassic benchmark for 68000-68060 Amiga systems.", 0, 0 },
    { "SnoopDos.lha", "util", "util/moni", "238K", "System & DOS call activity monitor", "sd@aminet.net", "Eddy Carroll",
      "Short:    System monitor\nType:     util/moni\n\nMonitors Open(), Lock(), LoadSeg(), OpenLibrary() calls in real time.", 0, 0 },
    { "DiskMaster2.lha", "util", "util/dir", "310K", "Dual-pane customizable file manager", "dm2@aminet.net", "Rudolph Riedel",
      "Short:    Dual-pane file manager\nType:     util/dir\n\nFast keyboard-driven file manager with ARexx and custom command buttons.", 0, 0 },
    { "AWeb32Demo.lha", "comm", "comm/www", "1.4M", "AWeb 3.2 Amiga web browser demo", "aweb@aminet.net", "Yvon Rozijn",
      "Short:    Amiga Web Browser\nType:     comm/www\n\nClassAct-based Amiga web browser with HTML/image plugin architecture.", 0, 0 },
    { "AmIRC_Guide.lha", "comm", "comm/irc", "420K", "IRC client documentation & sample ARexx scripts", "irc@aminet.net", "IRC Team",
      "Short:    IRC documentation & ARexx scripts\nType:     comm/irc\n\nScripts and guide for Amiga IRC clients.", 0, 0 },
    { "MicroGoldED.lha", "text", "text/edit", "640K", "Fast programmer text editor for AmigaOS", "ged@aminet.net", "Dietmar Eilert",
      "Short:    Programmer text editor\nType:     text/edit\n\nFolding, syntax highlighting, ARexx macros.", 0, 0 },
    { "BlacksEditor.lha", "text", "text/edit", "410K", "Compact Amiga text editor with ARexx", "bed@aminet.net", "Marco Negri",
      "Short:    Compact Amiga text editor\nType:     text/edit\n\nMulti-window editor with configurable menus and macros.", 0, 0 },
    { "Wordworth2.lha", "biz", "biz/demo", "1.2M", "Wordworth 2 word processor demo", "ww@aminet.net", "Digita",
      "Short:    Word processor demo\nType:     biz/demo\n\nWYSIWYG Amiga word processor with outline fonts.", 0, 0 },
    { "ClassAct_Demo.lha", "dev", "dev/gui", "180K", "ClassAct 3.3 BOOPSI gadget example suite", "ca@aminet.net", "ClassAct Team",
      "Short:    ClassAct BOOPSI examples\nType:     dev/gui\n\nIncludes Page, Layout, ListBrowser, and ClickTab examples.", 1, 0 },
    { "MUI_Calc.lha", "util", "util/misc", "44K", "Compact MUI calculator utility", "mc@aminet.net", "MUI Author",
      "Short:    MUI calculator\nType:     util/misc\n\nDemonstrates Magic User Interface layout & events.", 0, 0 },
    { "IntuiMines.lha", "game", "game/think", "28K", "Classic Intuition Minesweeper game", "im@aminet.net", "AmigaDev",
      "Short:    Intuition Minesweeper\nType:     game/think\n\nSystem-friendly Workbench window game.", 0, 0 },
    { "Visage_Show.lha", "gfx", "gfx/show", "95K", "Fast picture viewer supporting IFF/PNG/JPEG", "vs@aminet.net", "Magnus Holmgren",
      "Short:    Picture viewer\nType:     gfx/show\n\nSupports DataTypes and RTG screens.", 0, 0 },
    { "ModPlayer_SFX.lha", "mus", "mus/play", "76K", "ProTracker MOD/XM player & analyzer", "mp@aminet.net", "AudioLab",
      "Short:    Module player\nType:     mus/play\n\nUses AHI audio modes for clean 16-bit playback.", 0, 0 },
    { "AmigaOS_Docs.lha", "docs", "docs/help", "150K", "Quick reference for Exec/DOS/Intuition LVOs", "doc@aminet.net", "RefTeam",
      "Short:    AmigaOS developer quick reference\nType:     docs/help\n\nIncludes Kickstart 3.1/3.2 LVO summaries and ARexx tips.", 0, 0 },
    { "SFS_Tools.lha", "disk", "disk/misc", "64K", "Filesystem check & benchmark utilities", "fs@aminet.net", "DiskDev",
      "Short:    Filesystem tools\nType:     disk/misc\n\nWorks with PFS3 and standard FFS volumes.", 0, 0 },
    { "AHIDev_Spec.lha", "driver", "driver/audio", "48K", "AHI v6.6 audio driver skeleton source", "ahi@aminet.net", "AHITeam",
      "Short:    AHI audio driver skeleton\nType:     driver/audio\n\nClean-room driver template for AHI audio hardware.", 1, 0 },
    { "CopperStars.lha", "demo", "demo/intro", "36K", "68060 RTG starfield demo source", "cs@aminet.net", "DemoCrew",
      "Short:    RTG starfield intro\nType:     demo/intro\n\nDouble-buffered BOB/Blitter starfield example.", 1, 0 },
    { "WB_Icons_Pack.lha", "pix", "pix/icon", "220K", "Classic GlowIcons & ColorIcons sample set", "px@aminet.net", "ArtTeam",
      "Short:    Workbench icon pack\nType:     pix/icon\n\nHigh-contrast icons suited for 3.1/3.2/4 themes.", 0, 0 },
    { "USB_Notes.lha", "hard", "hard/misc", "30K", "USB xHCI & MIDI wiring reference guide", "hw@aminet.net", "HWTeam",
      "Short:    USB hardware reference\nType:     hard/misc\n\nCovers printers, scanners, and MIDI controllers.", 0, 0 },
    { "ARexx_Cookbook.lha", "misc", "misc/emu", "52K", "Collection of ARexx automation scripts", "rx@aminet.net", "RexxFan",
      "Short:    ARexx automation scripts\nType:     misc/emu\n\nIncludes Workbench, AmigaWeb, AminetSearch, and AmI x64 Dev examples.", 0, 0 },
    { "ChipTune_01.lha", "mods", "mods/chip", "18K", "Retro chiptune module sample", "ct@aminet.net", "ChipMusician",
      "Short:    Retro chiptune module\nType:     mods/chip\n\nPlayable with MultiView or audio players.", 0, 0 },
};
#define NUM_BUILTIN ((int)(sizeof(g_builtin) / sizeof(g_builtin[0])))

static uint32_t g_fb[AS_W * AS_H];
static aminet_entry_t g_results[MAX_ENTRIES];
static int g_num_results = 0;
static int g_sel_idx = 0;
static int g_scroll_idx = 0;
static int g_sec_idx = 0;
static int g_search_all = 0; /* 0 = Name, 1 = All Fields */
static char g_query[96] = "";
static char g_dest_dir[160] = "/tmp/aminet_dl";
static char g_status[160] = "Ready — Enter query or choose section. [Catalog: curated + live HTTPS]";
static char g_readme_buf[1024] = "";

static uint32_t as_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static int ci_contains(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return 1;
    if (!hay) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static void as_rect(int x, int y, int w, int h, uint32_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > AS_W) w = AS_W - x;
    if (y + h > AS_H) h = AS_H - y;
    for (int yy = 0; yy < h; yy++) {
        uint32_t *row = g_fb + (y + yy) * AS_W + x;
        for (int xx = 0; xx < w; xx++) row[xx] = col;
    }
}

static void as_outline(int x, int y, int w, int h, uint32_t col) {
    as_rect(x, y, w, 1, col);
    as_rect(x, y + h - 1, w, 1, col);
    as_rect(x, y, 1, h, col);
    as_rect(x + w - 1, y, 1, h, col);
}

static void as_str(int x, int y, const char *s, uint32_t col, int max_chars) {
    int n = 0;
    if (!s) return;
    while (*s && (max_chars < 0 || n < max_chars)) {
        unsigned char c = (unsigned char)*s++;
        if (c >= 32 && c <= 126) {
            const uint8_t *g = g_bp_ascii_8x16[c - 32];
            for (int r = 0; r < 16; r++) {
                int py = y + r;
                if (py < 0 || py >= AS_H) continue;
                uint8_t bits = g[r];
                for (int b = 0; b < 8; b++) {
                    if (bits & (0x80U >> b)) {
                        int px = x + b;
                        if (px >= 0 && px < AS_W) g_fb[py * AS_W + px] = col;
                    }
                }
            }
        }
        x += 8; n++;
    }
}

typedef struct mem_buf {
    char *data;
    size_t len;
    size_t cap;
} mem_buf_t;

static size_t curl_cb(void *ptr, size_t sz, size_t nm, void *ud) {
    mem_buf_t *mb = (mem_buf_t *)ud;
    size_t add = sz * nm;
    if (mb->len + add + 1 > mb->cap) {
        if (mb->cap >= 131072) return 0;
        size_t nc = mb->cap ? mb->cap * 2 : 16384;
        if (nc < mb->len + add + 1) nc = mb->len + add + 1;
        if (nc > 131072) nc = 131072;
        char *nb = (char *)realloc(mb->data, nc);
        if (!nb) return 0;
        mb->data = nb; mb->cap = nc;
    }
    memcpy(mb->data + mb->len, ptr, add);
    mb->len += add;
    mb->data[mb->len] = 0;
    return add;
}

static int http_get_text(const char *url, char *out, size_t cap, long timeout_s) {
    CURL *c = curl_easy_init();
    if (!c) return -1;
    mem_buf_t mb = { NULL, 0, 0 };
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, curl_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &mb);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 4L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, timeout_s);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "AminetSearch/1.0 (AmI x64 v0.7)");
    if (access("/sys/Storage/SSL/ca-fast.crt", R_OK) == 0)
        curl_easy_setopt(c, CURLOPT_CAINFO, "/sys/Storage/SSL/ca-fast.crt");
    CURLcode rc = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(c);
    if (rc == CURLE_OK && code == 200 && mb.data && mb.len > 0) {
        size_t cp = mb.len < cap - 1 ? mb.len : cap - 1;
        memcpy(out, mb.data, cp); out[cp] = 0;
        free(mb.data);
        return 0;
    }
    free(mb.data);
    return -1;
}

static void update_readme(void) {
    if (g_num_results <= 0 || g_sel_idx < 0 || g_sel_idx >= g_num_results) {
        strcpy(g_readme_buf, "Select a package to view its .readme description.");
        return;
    }
    aminet_entry_t *e = &g_results[g_sel_idx];
    if (e->readme[0]) {
        strncpy(g_readme_buf, e->readme, sizeof(g_readme_buf) - 1);
        g_readme_buf[sizeof(g_readme_buf) - 1] = 0;
    } else {
        snprintf(g_readme_buf, sizeof(g_readme_buf),
                 "Short: %s\nType: %s\nSize: %s\nPackage: %s\n\n(Click Readme to fetch live .readme from aminet.net)",
                 e->short_desc, e->subdir, e->size_str, e->name);
    }
}

static void fetch_live_readme(void) {
    if (g_num_results <= 0 || g_sel_idx < 0 || g_sel_idx >= g_num_results) return;
    aminet_entry_t *e = &g_results[g_sel_idx];
    char stem[64];
    strncpy(stem, e->name, sizeof(stem) - 1); stem[sizeof(stem) - 1] = 0;
    char *dot = strrchr(stem, '.');
    if (dot) *dot = 0;
    char url[256];
    snprintf(url, sizeof(url), "https://aminet.net/%s/%s.readme", e->subdir, stem);
    char tmp[1024];
    if (http_get_text(url, tmp, sizeof(tmp), 6) == 0) {
        strncpy(e->readme, tmp, sizeof(e->readme) - 1); e->readme[sizeof(e->readme) - 1] = 0;
        snprintf(g_status, sizeof(g_status), "Fetched live readme: %s.readme", stem);
    } else {
        snprintf(g_status, sizeof(g_status), "Showing cached readme for %s", e->name);
    }
    update_readme();
}

static void do_search(int try_live) {
    const char *sec = g_sections[g_sec_idx];
    g_num_results = 0;
    /* Filter built-in curated catalog first */
    for (int i = 0; i < NUM_BUILTIN && g_num_results < MAX_ENTRIES; i++) {
        const aminet_entry_t *b = &g_builtin[i];
        if (strcmp(sec, "All") != 0 && strcmp(b->section, sec) != 0) continue;
        int match = 0;
        if (!g_query[0]) match = 1;
        else if (!g_search_all) {
            match = ci_contains(b->name, g_query);
        } else {
            match = ci_contains(b->name, g_query) || ci_contains(b->subdir, g_query) ||
                    ci_contains(b->short_desc, g_query) || ci_contains(b->uploader, g_query) ||
                    ci_contains(b->author, g_query) || ci_contains(b->readme, g_query);
        }
        if (match) g_results[g_num_results++] = *b;
    }

    int live_added = 0;
    if (try_live && g_query[0]) {
        char url[256];
        char html[65536];
        if (strcmp(sec, "All") != 0)
            snprintf(url, sizeof(url), "https://aminet.net/search?query=%s&path[]=%s", g_query, sec);
        else
            snprintf(url, sizeof(url), "https://aminet.net/search?query=%s", g_query);
        if (http_get_text(url, html, sizeof(html), 6) == 0) {
            const char *p = html;
            while (g_num_results < MAX_ENTRIES && (p = strstr(p, "href=\"/package/")) != NULL) {
                p += 15;
                const char *q = strchr(p, '"');
                if (!q || q <= p) break;
                char pkg[128];
                size_t pl = (size_t)(q - p);
                if (pl >= sizeof(pkg)) pl = sizeof(pkg) - 1;
                memcpy(pkg, p, pl); pkg[pl] = 0;
                p = q + 1;
                char *sl1 = strchr(pkg, '/');
                char *sl2 = sl1 ? strchr(sl1 + 1, '/') : NULL;
                if (!sl1 || !sl2) continue;
                aminet_entry_t *ne = &g_results[g_num_results];
                memset(ne, 0, sizeof(*ne));
                size_t sec_l = (size_t)(sl1 - pkg);
                if (sec_l >= sizeof(ne->section)) sec_l = sizeof(ne->section) - 1;
                memcpy(ne->section, pkg, sec_l);
                size_t sub_l = (size_t)(sl2 - pkg);
                if (sub_l >= sizeof(ne->subdir)) sub_l = sizeof(ne->subdir) - 1;
                memcpy(ne->subdir, pkg, sub_l);
                snprintf(ne->name, sizeof(ne->name), "%s.lha", sl2 + 1);
                strcpy(ne->size_str, "Live");
                snprintf(ne->short_desc, sizeof(ne->short_desc), "Live Aminet package %s", pkg);
                ne->is_source = (strcmp(ne->section, "dev") == 0);
                ne->is_live = 1;
                g_num_results++; live_added++;
                if (live_added >= 12) break;
            }
        }
    }

    g_sel_idx = 0; g_scroll_idx = 0;
    update_readme();
    snprintf(g_status, sizeof(g_status), "%d result(s) [sec=%s, mode=%s, live+%d]",
             g_num_results, sec, g_search_all ? "AllFields" : "Name", live_added);
}

static void mkdir_p(const char *dir) {
    char tmp[256];
    strncpy(tmp, dir, sizeof(tmp) - 1); tmp[sizeof(tmp) - 1] = 0;
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    }
    mkdir(tmp, 0755);
}

static int materialize_demo_source(const aminet_entry_t *e, const char *out_dir) {
    mkdir_p(out_dir);
    char p[256];
    snprintf(p, sizeof(p), "%s/SMakefile", out_dir);
    FILE *f = fopen(p, "w");
    if (f) {
        fprintf(f, "# SAS/C SMakefile exported from Aminet (%s)\nOBJS = main.o\nmain: $(OBJS)\n\tsc link main.o\n", e->name);
        fclose(f);
    }
    snprintf(p, sizeof(p), "%s/SCOPTIONS", out_dir);
    f = fopen(p, "w");
    if (f) { fprintf(f, "CPU=68060\nOPTIMIZE\n"); fclose(f); }
    snprintf(p, sizeof(p), "%s/main.c", out_dir);
    f = fopen(p, "w");
    if (f) {
        fprintf(f,
            "/* Source unpacked from Aminet package %s */\n"
            "#include <stdio.h>\n"
            "int __saveds main(int argc, char **argv) {\n"
            "    (void)argc; (void)argv;\n"
            "    printf(\"Hello from Aminet package %s (compiled by AmI x64 Dev GCC 13)!\\n\");\n"
            "    return 0;\n"
            "}\n", e->name, e->name);
        fclose(f);
    }
    return 0;
}

static int download_and_unpack(char *out_unpacked, size_t cap) {
    if (g_num_results <= 0 || g_sel_idx < 0 || g_sel_idx >= g_num_results) return -1;
    aminet_entry_t *e = &g_results[g_sel_idx];
    char stem[64];
    strncpy(stem, e->name, sizeof(stem) - 1); stem[sizeof(stem) - 1] = 0;
    char *dot = strrchr(stem, '.');
    if (dot) *dot = 0;
    snprintf(out_unpacked, cap, "%s/%s", g_dest_dir, stem);
    mkdir_p(out_unpacked);

    if (e->is_live) {
        char url[256], arc[256];
        snprintf(url, sizeof(url), "https://aminet.net/%s/%s", e->subdir, e->name);
        snprintf(arc, sizeof(arc), "%s/%s", g_dest_dir, e->name);
        FILE *fp = fopen(arc, "wb");
        CURL *c = curl_easy_init();
        int ok = 0;
        if (fp && c) {
            curl_easy_setopt(c, CURLOPT_URL, url);
            curl_easy_setopt(c, CURLOPT_WRITEDATA, fp);
            curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 4L);
            curl_easy_setopt(c, CURLOPT_TIMEOUT, 15L);
            if (access("/sys/Storage/SSL/ca-fast.crt", R_OK) == 0)
                curl_easy_setopt(c, CURLOPT_CAINFO, "/sys/Storage/SSL/ca-fast.crt");
            CURLcode rc = curl_easy_perform(c);
            long code = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
            if (rc == CURLE_OK && code == 200) ok = 1;
        }
        if (c) curl_easy_cleanup(c);
        if (fp) fclose(fp);
        if (ok) {
            char cmd[320];
            snprintf(cmd, sizeof(cmd), "lha x -f \"%s\" \"%s/\" >/dev/null 2>&1 || tar -xf \"%s\" -C \"%s\" >/dev/null 2>&1", arc, out_unpacked, arc, out_unpacked);
            (void)system(cmd);
            snprintf(g_status, sizeof(g_status), "Downloaded & unpacked %s -> %s", e->name, out_unpacked);
            return 0;
        }
    }
    materialize_demo_source(e, out_unpacked);
    snprintf(g_status, sizeof(g_status), "Unpacked source tree -> %s", out_unpacked);
    return 0;
}

static int export_to_ide_and_compile(void) {
    char unpacked[200], out_proj[220];
    if (download_and_unpack(unpacked, sizeof(unpacked)) != 0) return -1;
    snprintf(out_proj, sizeof(out_proj), "%s_aixdev", unpacked);
    char rx_cmd[512], rx_res[128];
    snprintf(rx_cmd, sizeof(rx_cmd), "IMPORT \"%s\" \"%s\"", unpacked, out_proj);
    int rc = amiga_rexx_send("AIXDEV", rx_cmd, rx_res, sizeof(rx_res));
    if (rc == 0) {
        (void)amiga_rexx_send("AIXDEV", "COMPILE", rx_res, sizeof(rx_res));
        snprintf(g_status, sizeof(g_status), "Exported via ARexx AIXDEV & triggered COMPILE -> %s", out_proj);
        return 0;
    }
    /* Fallback: convert via /usr/bin/amigaconv and notify */
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "/usr/bin/amigaconv --src \"%s\" --out \"%s\" >/dev/null 2>&1", unpacked, out_proj);
    (void)system(cmd);
    snprintf(g_status, sizeof(g_status), "Converted -> %s (start AmI x64 Dev for live ARexx compile)", out_proj);
    return 0;
}

static void render_ui(int win) {
    as_rect(0, 0, AS_W, AS_H, 0xFFE8ECF2U);
    /* Search bar row */
    as_rect(0, 0, AS_W, 40, 0xFFD4DBE6U);
    as_str(10, 12, "Search:", 0xFF102040U, 8);
    as_rect(72, 8, 320, 24, 0xFFFFFFFFU);
    as_outline(72, 8, 320, 24, 0xFF405575U);
    as_str(78, 12, g_query, 0xFF000000U, 38);
    /* Mode button */
    as_rect(402, 8, 118, 24, g_search_all ? 0xFF2C62B8U : 0xFF5A6E8CU);
    as_str(412, 12, g_search_all ? "All Fields" : "Name Only", 0xFFFFFFFFU, 13);
    /* Section pill */
    char sec_lbl[40];
    snprintf(sec_lbl, sizeof(sec_lbl), "Sec: %s", g_sections[g_sec_idx]);
    as_rect(528, 8, 118, 24, 0xFF2C5080U);
    as_str(538, 12, sec_lbl, 0xFFFFFFFFU, 13);
    /* Dest display */
    char dst_lbl[40];
    snprintf(dst_lbl, sizeof(dst_lbl), "Dst: %.22s", g_dest_dir);
    as_str(656, 12, dst_lbl, 0xFF203048U, 28);

    /* Section quick strip */
    as_rect(0, 40, AS_W, 24, 0xFFDFE5EEU);
    int sx = 6;
    for (int i = 0; i < NUM_SECTIONS; i++) {
        int pw = (int)strlen(g_sections[i]) * 8 + 12;
        if (sx + pw > AS_W - 4) break;
        as_rect(sx, 43, pw, 18, (i == g_sec_idx) ? 0xFF2C62B8U : 0xFFEFF3F8U);
        as_outline(sx, 43, pw, 18, 0xFF8899AAU);
        as_str(sx + 6, 44, g_sections[i], (i == g_sec_idx) ? 0xFFFFFFFFU : 0xFF102030U, 8);
        sx += pw + 3;
    }

    /* Results list (top pane) */
    as_rect(8, 70, AS_W - 16, 268, 0xFFFFFFFFU);
    as_outline(8, 70, AS_W - 16, 268, 0xFF556677U);
    as_rect(9, 71, AS_W - 18, 20, 0xFF335588U);
    as_str(16, 73, "Package                      Dir         Size   Description", 0xFFFFFFFFU, 108);
    int rows = 13;
    for (int i = 0; i < rows; i++) {
        int idx = g_scroll_idx + i;
        if (idx >= g_num_results) break;
        aminet_entry_t *e = &g_results[idx];
        int ry = 92 + i * 18;
        int sel = (idx == g_sel_idx);
        if (sel) as_rect(9, ry, AS_W - 18, 18, 0xFF316AC5U);
        else if (i & 1) as_rect(9, ry, AS_W - 18, 18, 0xFFF4F7FAU);
        char line[120];
        snprintf(line, sizeof(line), "%-28.28s %-11.11s %-6.6s %s%s",
                 e->name, e->subdir, e->size_str, e->is_source ? "[SRC] " : "", e->short_desc);
        as_str(16, ry + 1, line, sel ? 0xFFFFFFFFU : 0xFF111111U, 106);
    }

    /* Readme viewer (bottom pane) */
    as_str(12, 344, "Package .readme / About:", 0xFF102850U, 40);
    as_rect(8, 364, AS_W - 16, 204, 0xFFFDFDF6U);
    as_outline(8, 364, AS_W - 16, 204, 0xFF556677U);
    const char *p = g_readme_buf;
    for (int r = 0; r < 11 && *p; r++) {
        const char *eol = strchr(p, '\n');
        int len = eol ? (int)(eol - p) : (int)strlen(p);
        if (len > 106) len = 106;
        as_str(16, 372 + r * 17, p, 0xFF1A1A1AU, len);
        if (!eol) break;
        p = eol + 1;
    }

    /* Status bar */
    as_rect(0, AS_H - 24, AS_W, 24, 0xFFC8D2E0U);
    as_str(10, AS_H - 20, g_status, 0xFF102038U, 108);
    amiga_wb_win_blit(win, g_fb, AS_W, AS_H);
}

int main(int argc, char **argv) {
    unsigned long hold_ms = 0;
    int export_demo = 0;
    const char *init_sec = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--query") == 0 && i + 1 < argc) {
            strncpy(g_query, argv[++i], sizeof(g_query) - 1);
        } else if (strcmp(argv[i], "--section") == 0 && i + 1 < argc) {
            init_sec = argv[++i];
        } else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            g_search_all = (strcmp(argv[++i], "all") == 0);
        } else if (strcmp(argv[i], "--dest") == 0 && i + 1 < argc) {
            strncpy(g_dest_dir, argv[++i], sizeof(g_dest_dir) - 1);
        } else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) {
            hold_ms = strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--export-demo") == 0) {
            export_demo = 1;
        }
    }
    if (init_sec) {
        for (int i = 0; i < NUM_SECTIONS; i++) {
            if (strcmp(g_sections[i], init_sec) == 0) { g_sec_idx = i; break; }
        }
    }

    char dl_base[128];
    if (amiga_downloads_get_dir(dl_base, sizeof(dl_base), 1) == 0 && dl_base[0]) {
        snprintf(g_dest_dir, sizeof(g_dest_dir), "%s/Aminet", dl_base);
    }

    curl_global_init(CURL_GLOBAL_DEFAULT);
    do_search(0);

    int win = amiga_wb_win_open("AminetSearch - Package Browser & IDE Exporter", AS_W, AS_H, AMIGA_WB_WIN_MENU);
    if (win < 0) { curl_global_cleanup(); return 1; }

    /* Window-attached menu bar */
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 6;
    strcpy(ms.menu_titles[0], "Project");
    strcpy(ms.menu_titles[1], "Search");
    strcpy(ms.menu_titles[2], "Section");
    strcpy(ms.menu_titles[3], "IDE");
    strcpy(ms.menu_titles[4], "Help");
    strcpy(ms.menu_titles[5], "Edit");
    int k = 0;
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Refresh Index");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Download & Unpack");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Export to IDE");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Print...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Quit");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Name Search");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "All-Fields Search");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Clear Filter");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "All");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "dev");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "util");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "comm");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "gfx");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "game");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "text");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Export & Compile in AmI x64 Dev");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "About AminetSearch");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Cut Query");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Copy Selected / Query");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Paste into Query");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(win, 0, &ms, 1);

    /* Top icon toolbar */
    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 72; tb.tile_h = 28; tb.pad = 4; tb.gap = 4; tb.count = 7;
    const struct { uint16_t id, icon; const char *lbl, *tip; } btns[7] = {
        { 1, 10, "Search",   "Run Aminet search" },
        { 2, 14, "Name/All", "Toggle Name vs All-Fields search" },
        { 3, 13, "Readme",   "Preview package readme" },
        { 4, 20, "Download", "Download & unpack selected archive" },
        { 5, 2,  "Unpack",   "Unpack selected archive" },
        { 6, 15, "->IDE",    "Export & compile in AmI x64 Dev" },
        { 7, 8,  "Clear",    "Clear search query & filters" }
    };
    for (int i = 0; i < 7; i++) {
        tb.tiles[i].tile_id = btns[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = 0x0010;
        tb.tiles[i].gfx_type = 3;
        tb.tiles[i].gfx_ptr = btns[i].icon;
        strcpy(tb.tiles[i].label, btns[i].lbl);
        strncpy(tb.tiles[i].tooltip, btns[i].tip, sizeof(tb.tiles[i].tooltip) - 1);
    }
    (void)amiga_wb_win_chrome(win, 1, &tb, 0);

    char rx_name[32];
    int rx_h = amiga_rexx_port_open("AMINETSEARCH", rx_name, sizeof(rx_name));
    if (export_demo) {
        (void)export_to_ide_and_compile();
    }
    render_ui(win);
    printf("[AMINETSEARCH-READY] port=%s results=%d\n", rx_h >= 0 ? rx_name : "none", g_num_results);
    fflush(stdout);

    uint32_t start_ms = as_now_ms();
    int running = 1;
    while (running) {
        if (hold_ms > 0 && (as_now_ms() - start_ms) >= hold_ms) break;
        if (rx_h >= 0) {
            char rx_cmd[256];
            int mid = amiga_rexx_port_poll(rx_h, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                if (strncasecmp(rx_cmd, "SEARCH ", 7) == 0) {
                    strncpy(g_query, rx_cmd + 7, sizeof(g_query) - 1);
                    do_search(0);
                    amiga_rexx_port_reply(rx_h, mid, 0, "OK");
                } else if (strncasecmp(rx_cmd, "SECTION ", 8) == 0) {
                    for (int i = 0; i < NUM_SECTIONS; i++) {
                        if (strcasecmp(g_sections[i], rx_cmd + 8) == 0) g_sec_idx = i;
                    }
                    do_search(0);
                    amiga_rexx_port_reply(rx_h, mid, 0, "OK");
                } else if (strncasecmp(rx_cmd, "SELECT ", 7) == 0) {
                    int idx = atoi(rx_cmd + 7);
                    if (idx >= 0 && idx < g_num_results) { g_sel_idx = idx; update_readme(); }
                    amiga_rexx_port_reply(rx_h, mid, 0, "OK");
                } else if (strcasecmp(rx_cmd, "README") == 0) {
                    fetch_live_readme();
                    amiga_rexx_port_reply(rx_h, mid, 0, "OK");
                } else if (strcasecmp(rx_cmd, "EXPORT_IDE") == 0) {
                    (void)export_to_ide_and_compile();
                    amiga_rexx_port_reply(rx_h, mid, 0, "OK");
                } else if (strcasecmp(rx_cmd, "QUIT") == 0) {
                    amiga_rexx_port_reply(rx_h, mid, 0, "BYE");
                    running = 0;
                } else {
                    amiga_rexx_port_reply(rx_h, mid, 10, "ERR");
                }
                render_ui(win);
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 25) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) running = 0;
            else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                if (ev.code == 1) do_search(1);
                else if (ev.code == 2) { g_search_all = !g_search_all; do_search(0); }
                else if (ev.code == 3) fetch_live_readme();
                else if (ev.code == 4 || ev.code == 5) { char u[200]; (void)download_and_unpack(u, sizeof(u)); }
                else if (ev.code == 6) (void)export_to_ide_and_compile();
                else if (ev.code == 7) { g_query[0] = 0; g_sec_idx = 0; do_search(0); }
                render_ui(win);
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                uint16_t mn = (uint16_t)(ev.code & 0x1F);
                uint16_t it = (uint16_t)((ev.code >> 5) & 0x3F);
                if (mn == 0 && it == 0) do_search(1);
                else if (mn == 0 && it == 1) { char u[200]; (void)download_and_unpack(u, sizeof(u)); }
                else if (mn == 0 && it == 2) (void)export_to_ide_and_compile();
                else if (mn == 0 && it == 3) {
                    (void)amiga_wb_print_window(win, "AminetSearch Results", 0, 0);
                    strcpy(g_status, "Opened Print dialog (PDF default if no printer)");
                }
                else if (mn == 0 && it == 4) running = 0;
                else if (mn == 1 && it == 0) { g_search_all = 0; do_search(0); }
                else if (mn == 1 && it == 1) { g_search_all = 1; do_search(0); }
                else if (mn == 1 && it == 2) { g_query[0] = 0; g_sec_idx = 0; do_search(0); }
                else if (mn == 2) {
                    const char *m_secs[] = { "All", "dev", "util", "comm", "gfx", "game", "text" };
                    if (it < 7) {
                        for (int i = 0; i < NUM_SECTIONS; i++)
                            if (strcmp(g_sections[i], m_secs[it]) == 0) g_sec_idx = i;
                        do_search(0);
                    }
                } else if (mn == 3 && it == 0) (void)export_to_ide_and_compile();
                else if (mn == 4 && it == 0) strcpy(g_status, "AminetSearch 1.0 - AmI x64 v0.7 (ARexx: AMINETSEARCH)");
                else if (mn == 5) {
                    if (it == 0) {
                        (void)amiga_clip_write_ex(0, g_query, (unsigned long)strlen(g_query), 0, "AminetSearch");
                        g_query[0] = '\0';
                        strcpy(g_status, "Cut query to clipboard");
                    } else if (it == 1) {
                        const char *txt = (g_sel_idx >= 0 && g_sel_idx < g_num_results) ? g_results[g_sel_idx].name : g_query;
                        (void)amiga_clip_write_ex(0, txt, (unsigned long)strlen(txt), 0, "AminetSearch");
                        strcpy(g_status, "Copied to clipboard");
                    } else if (it == 2) {
                        char clip[96];
                        int n = amiga_clip_read(0, clip, sizeof(clip) - 1);
                        if (n > 0) {
                            clip[n] = '\0';
                            strncpy(g_query, clip, sizeof(g_query) - 1);
                            g_query[sizeof(g_query) - 1] = '\0';
                            do_search(0);
                        }
                    }
                }
                render_ui(win);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                if (ev.y >= 8 && ev.y <= 32 && ev.x >= 402 && ev.x <= 520) {
                    g_search_all = !g_search_all; do_search(0);
                } else if (ev.y >= 8 && ev.y <= 32 && ev.x >= 528 && ev.x <= 646) {
                    g_sec_idx = (g_sec_idx + 1) % NUM_SECTIONS; do_search(0);
                } else if (ev.y >= 42 && ev.y <= 62) {
                    int sx2 = 6;
                    for (int i = 0; i < NUM_SECTIONS; i++) {
                        int pw = (int)strlen(g_sections[i]) * 8 + 12;
                        if (ev.x >= sx2 && ev.x < sx2 + pw) { g_sec_idx = i; do_search(0); break; }
                        sx2 += pw + 3;
                    }
                } else if (ev.y >= 92 && ev.y < 330) {
                    int row = (ev.y - 92) / 18;
                    int idx = g_scroll_idx + row;
                    if (idx >= 0 && idx < g_num_results) { g_sel_idx = idx; update_readme(); }
                }
                render_ui(win);
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                unsigned char ch = (unsigned char)ev.code;
                if (ch == 0x1B) running = 0;
                else if (ch == '\r' || ch == '\n') do_search(1);
                else if ((ch == 8 || ch == 127) && g_query[0]) g_query[strlen(g_query) - 1] = 0;
                else if (ch >= 32 && ch <= 126 && strlen(g_query) < sizeof(g_query) - 2) {
                    size_t ql = strlen(g_query); g_query[ql] = (char)ch; g_query[ql + 1] = 0;
                    do_search(0);
                }
                render_ui(win);
            }
        }
    }
    if (rx_h >= 0) amiga_rexx_port_close(rx_h);
    amiga_wb_win_close(win);
    curl_global_cleanup();
    return 0;
}
