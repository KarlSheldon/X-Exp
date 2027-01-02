#include "wb_port.h"
#include "datatypes/datatypes.h"
#include "intuition/intuition.h"
#include "libraries/iffparse.h"
#include "libraries/printer_pdf.h"
#include "devices/midi_api.h"
#ifdef PFS3_FREESTANDING
#include "xexp_guest.h"
#endif

/* Clean-room AmigaOS datatypes.library v47.5: 171 registered DataTypes
 *   Core/Modern/Web (58) + Retro/PC/UNIX (55) + EA IFF-85 (4) + Aminet util/dtype (54) */

#define MAX_DT_TYPES 256
static struct DataType g_dts[MAX_DT_TYPES];
static int g_dt_cnt = 0;

static void reg_dt(const char *name, const char *base, const char *pat, ULONG gid, ULONG id) {
    if (g_dt_cnt >= MAX_DT_TYPES) return;
    struct DataType *dt = &g_dts[g_dt_cnt++];
    wb_memset(dt, 0, sizeof(*dt));
    wb_strncpy(dt->dtn_Header.dth_Name, name, 31);
    wb_strncpy(dt->dtn_Header.dth_BaseName, base, 23);
    wb_strncpy(dt->dtn_Header.dth_Pattern, pat, 47);
    dt->dtn_Header.dth_GroupID = gid;
    dt->dtn_Header.dth_ID = id;
    dt->dtn_Node.ln_Name = dt->dtn_Header.dth_Name;
}

void datatypes_init(void) {
    if (g_dt_cnt > 0) return;
    reg_dt("IFF ILBM Picture",  "ilbm",       "*.ilbm|*.iff",           GID_PICTURE,   MAKE_ID('I','L','B','M')); /* 0 */
    reg_dt("PNG Picture",       "png",        "*.png",                  GID_PICTURE,   MAKE_ID('P','N','G',' ')); /* 1 */
    reg_dt("Windows BMP",       "bmp",        "*.bmp",                  GID_PICTURE,   MAKE_ID('B','M','P',' ')); /* 2 */
    reg_dt("JPEG Picture",      "jpeg",       "*.jpg|*.jpeg",           GID_PICTURE,   MAKE_ID('J','P','E','G')); /* 3 */
    reg_dt("ASCII Text",        "ascii",      "*.txt|*.c|*.h",          GID_TEXT,      MAKE_ID('F','T','X','T')); /* 4 */
    reg_dt("AmigaGuide",        "amigaguide", "*.guide",                GID_DOCUMENT,  MAKE_ID('G','U','I','D')); /* 5 */
    reg_dt("IFF 8SVX Sound",    "8svx",       "*.8svx",                 GID_SOUND,     MAKE_ID('8','S','V','X')); /* 6 */
    reg_dt("WAVE Sound",        "wav",        "*.wav",                  GID_SOUND,     MAKE_ID('W','A','V','E')); /* 7 */
    reg_dt("IFF ANIM",          "anim",       "*.anim",                 GID_ANIMATION, MAKE_ID('A','N','I','M')); /* 8 */
    reg_dt("PDF Document",      "pdf",        "*.pdf",                  GID_DOCUMENT,  MAKE_ID('P','D','F',' ')); /* 9 */
    reg_dt("GIF Picture/Anim",  "gif",        "*.gif",                  GID_PICTURE,   MAKE_ID('G','I','F',' ')); /* 10 */
    reg_dt("WebP Picture",      "webp",       "*.webp",                 GID_PICTURE,   MAKE_ID('W','E','B','P')); /* 11 */
    reg_dt("Truevision TGA",    "tga",        "*.tga",                  GID_PICTURE,   MAKE_ID('T','G','A',' ')); /* 12 */
    reg_dt("Netpbm PNM",        "pnm",        "*.pbm|*.pgm|*.ppm|*.pnm",GID_PICTURE,   MAKE_ID('P','N','M',' ')); /* 13 */
    reg_dt("QOI Picture",       "qoi",        "*.qoi",                  GID_PICTURE,   MAKE_ID('Q','O','I',' ')); /* 14 */
    reg_dt("Windows Icon",      "ico",        "*.ico",                  GID_PICTURE,   MAKE_ID('I','C','O',' ')); /* 15 */
    reg_dt("MP3 Audio",         "mp3",        "*.mp3",                  GID_SOUND,     MAKE_ID('M','P','3',' ')); /* 16 */
    reg_dt("MP2 Audio",         "mp2",        "*.mp2",                  GID_SOUND,     MAKE_ID('M','P','2',' ')); /* 17 */
    reg_dt("FLAC Audio",        "flac",       "*.flac",                 GID_SOUND,     MAKE_ID('F','L','A','C')); /* 18 */
    reg_dt("AIFF Audio",        "aiff",       "*.aiff|*.aif|*.aifc",    GID_SOUND,     MAKE_ID('A','I','F','F')); /* 19 */
    reg_dt("Sun AU Audio",      "au",         "*.au|*.snd",             GID_SOUND,     MAKE_ID('A','U',' ',' ')); /* 20 */
    reg_dt("AVI Movie",         "avi",        "*.avi",                  GID_MOVIE,     MAKE_ID('A','V','I',' ')); /* 21 */
    reg_dt("MPEG-1 Video",      "mpg",        "*.mpg|*.mpeg|*.m1v",     GID_MOVIE,     MAKE_ID('M','P','E','G')); /* 22 */
    reg_dt("MP4 Movie",         "mp4",        "*.mp4|*.m4v|*.mov|*.m4a",GID_MOVIE,     MAKE_ID('M','P','4',' ')); /* 23 */
    reg_dt("ZIP Archive",       "zip",        "*.zip",                  GID_ARCHIVE,   MAKE_ID('Z','I','P',' ')); /* 24 */
    reg_dt("7-Zip Archive",     "7z",         "*.7z|*.7zip",            GID_ARCHIVE,   MAKE_ID('7','Z',' ',' ')); /* 25 */
    reg_dt("GZIP Archive",      "gzip",       "*.gz|*.tgz",             GID_ARCHIVE,   MAKE_ID('G','Z','I','P')); /* 26 */
    reg_dt("TAR Archive",       "tar",        "*.tar",                  GID_ARCHIVE,   MAKE_ID('T','A','R',' ')); /* 27 */
    reg_dt("LHA/LZH Archive",   "lha",        "*.lha|*.lzh",            GID_ARCHIVE,   MAKE_ID('L','H','A',' ')); /* 28 */
    reg_dt("RAR Archive",       "rar",        "*.rar",                  GID_ARCHIVE,   MAKE_ID('R','A','R',' ')); /* 29 */
    reg_dt("BZip2 Archive",     "bzip2",      "*.bz2|*.tbz2",           GID_ARCHIVE,   MAKE_ID('B','Z','P','2')); /* 30 */
    reg_dt("XZ/LZMA2 Archive",  "xz",         "*.xz|*.txz",             GID_ARCHIVE,   MAKE_ID('X','Z',' ',' ')); /* 31 */
    reg_dt("LHZ Archive",       "lhz",        "*.lhz",                  GID_ARCHIVE,   MAKE_ID('L','H','Z',' ')); /* 32 */
    reg_dt("Amiga ADF Floppy",  "adf",        "*.adf",                  GID_DISKIMAGE, MAKE_ID('A','D','F',' ')); /* 33 */
    reg_dt("Amiga ADZ Floppy",  "adz",        "*.adz",                  GID_DISKIMAGE, MAKE_ID('A','D','Z',' ')); /* 34 */
    reg_dt("Amiga HDF Disk",    "hdf",        "*.hdf",                  GID_DISKIMAGE, MAKE_ID('H','D','F',' ')); /* 35 */
    reg_dt("ISO 9660 CD Image", "iso",        "*.iso",                  GID_DISKIMAGE, MAKE_ID('I','S','O',' ')); /* 36 */
    reg_dt("BIN/CUE CD Image",  "bincue",     "*.bin|*.cue",            GID_DISKIMAGE, MAKE_ID('C','U','E',' ')); /* 37 */
    reg_dt("PC Disk Image",     "diskimg",    "*.img|*.ima|*.raw",      GID_DISKIMAGE, MAKE_ID('I','M','G',' ')); /* 38 */
    reg_dt("Standard MIDI",     "midi",       "*.mid|*.midi|*.smf|*.rmi", GID_SOUND,   MAKE_ID('M','I','D','I')); /* 39 */
    reg_dt("HTML Document",     "html",       "*.html|*.htm",           GID_DOCUMENT,  MAKE_ID('H','T','M','L')); /* 40 */
    reg_dt("CSS Stylesheet",    "css",        "*.css",                  GID_TEXT,      MAKE_ID('C','S','S',' ')); /* 41 */
    reg_dt("JavaScript Source", "js",         "*.js|*.mjs|*.cjs",       GID_TEXT,      MAKE_ID('J','S',' ',' ')); /* 42 */
    reg_dt("JSON Data",         "json",       "*.json",                 GID_TEXT,      MAKE_ID('J','S','O','N')); /* 43 */
    reg_dt("XML/RSS/Atom Doc",  "xml",        "*.xml|*.xhtml|*.rss|*.atom", GID_DOCUMENT, MAKE_ID('X','M','L',' ')); /* 44 */
    reg_dt("SVG Vector Image",  "svg",        "*.svg|*.svgz",           GID_PICTURE,   MAKE_ID('S','V','G',' ')); /* 45 */
    reg_dt("WOFF 1.0 Web Font", "woff",       "*.woff",                 GID_PICTURE,   MAKE_ID('W','O','F','F')); /* 46 */
    reg_dt("WOFF 2.0 Web Font", "woff2",      "*.woff2",                GID_DOCUMENT,  MAKE_ID('W','O','F','2')); /* 47 */
    reg_dt("Ogg Vorbis/Opus",   "ogg",        "*.ogg|*.oga|*.opus",     GID_SOUND,     MAKE_ID('O','G','G',' ')); /* 48 */
    reg_dt("WebM Movie",        "webm",       "*.webm",                 GID_MOVIE,     MAKE_ID('W','E','B','M')); /* 49 */
    reg_dt("Brotli Stream",     "brotli",     "*.br",                   GID_ARCHIVE,   MAKE_ID('B','R','O','T')); /* 50 */
    reg_dt("WebAssembly Module","wasm",       "*.wasm",                 GID_SYSTEM,    MAKE_ID('W','A','S','M')); /* 51 */
    reg_dt("MHTML Web Archive", "mhtml",      "*.mht|*.mhtml",          GID_DOCUMENT,  MAKE_ID('M','H','T','M')); /* 52 */
    reg_dt("Markdown Document", "markdown",   "*.md|*.markdown",        GID_DOCUMENT,  MAKE_ID('M','K','D','N')); /* 53 */
    reg_dt("Office Document",   "office",     "*.docx|*.xlsx|*.pptx|*.rtf", GID_DOCUMENT, MAKE_ID('O','F','F','C')); /* 54 */
    reg_dt("SQLite Database",   "sqlite",     "*.sqlite|*.sqlite3|*.db", GID_DOCUMENT, MAKE_ID('S','Q','L','3')); /* 55 */
    reg_dt("CSV/TSV Table",     "csv",        "*.csv|*.tsv",            GID_TEXT,      MAKE_ID('C','S','V',' ')); /* 56 */
    reg_dt("YAML/TOML Config",  "yaml",       "*.yaml|*.yml|*.toml",    GID_TEXT,      MAKE_ID('Y','A','M','L')); /* 57 */
    /* Amiga (10) */
    reg_dt("Amiga ACBM Picture","acbm",       "*.acbm",                 GID_PICTURE,   MAKE_ID('A','C','B','M')); /* 58 */
    reg_dt("Amiga Icon",        "amigaicon",  "*.info",                 GID_PICTURE,   MAKE_ID('I','C','O','N')); /* 59 */
    reg_dt("IFF FTXT Text",     "ftxt",       "*.ftxt",                 GID_TEXT,      MAKE_ID('I','F','T','X')); /* 60 */
    reg_dt("Amiga Tracker MOD", "mod",        "*.mod|*.med|*.s3m|*.xm|*.it", GID_SOUND,MAKE_ID('M','O','D',' ')); /* 61 */
    reg_dt("IFF 16SV/MAUD",     "16sv",       "*.16sv|*.maud",          GID_SOUND,     MAKE_ID('1','6','S','V')); /* 62 */
    reg_dt("Amiga DMS Disk",    "dms",        "*.dms",                  GID_DISKIMAGE, MAKE_ID('D','M','S',' ')); /* 63 */
    reg_dt("Amiga XPK/PP20",    "xpk",        "*.xpk|*.pp|*.pp20",      GID_ARCHIVE,   MAKE_ID('X','P','K','F')); /* 64 */
    reg_dt("Amiga Hunk Binary", "hunk",       "*.hunk|*.o",             GID_SYSTEM,    MAKE_ID('H','U','N','K')); /* 65 */
    reg_dt("Amiga Bitmap Font", "amigafont",  "*.font|*.otag",          GID_TEXT,      MAKE_ID('F','O','N','T')); /* 66 */
    reg_dt("IFF SMUS/DR2D",     "smus",       "*.smus|*.dr2d",          GID_DOCUMENT,  MAKE_ID('S','M','U','S')); /* 67 */
    /* Atari (8) */
    reg_dt("Atari DEGAS Pic",   "degas",      "*.pi1|*.pi2|*.pi3|*.pc1|*.pc2|*.pc3", GID_PICTURE, MAKE_ID('D','G','A','S')); /* 68 */
    reg_dt("Atari NEOchrome",   "neo",        "*.neo",                  GID_PICTURE,   MAKE_ID('N','E','O',' ')); /* 69 */
    reg_dt("Atari GEM IMG",     "gemimg",     "*.ximg|*.gem",           GID_PICTURE,   MAKE_ID('G','I','M','G')); /* 70 */
    reg_dt("Atari YM/SNDH",     "ym",         "*.ym|*.sndh",            GID_SOUND,     MAKE_ID('Y','M',' ',' ')); /* 71 */
    reg_dt("Atari ST Disk",     "atarist",    "*.st|*.msa|*.stx",       GID_DISKIMAGE, MAKE_ID('A','T','S','T')); /* 72 */
    reg_dt("Atari 8-bit ATR",   "atr",        "*.atr|*.xex",            GID_DISKIMAGE, MAKE_ID('A','T','R',' ')); /* 73 */
    reg_dt("Atari TOS Program", "tos",        "*.tos|*.ttp|*.acc",      GID_SYSTEM,    MAKE_ID('T','O','S',' ')); /* 74 */
    reg_dt("Atari ARC/ZOO/ARJ", "atariarc",   "*.arc|*.zoo|*.arj",      GID_ARCHIVE,   MAKE_ID('A','A','R','C')); /* 75 */
    /* Apple Mac (9) */
    reg_dt("Mac PICT Image",    "pict",       "*.pict|*.pct|*.pic",     GID_PICTURE,   MAKE_ID('P','I','C','T')); /* 76 */
    reg_dt("MacPaint Image",    "macpaint",   "*.pntg|*.mac|*.pnt",     GID_PICTURE,   MAKE_ID('P','N','T','G')); /* 77 */
    reg_dt("Apple ICNS Icon",   "icns",       "*.icns",                 GID_PICTURE,   MAKE_ID('I','C','N','S')); /* 78 */
    reg_dt("Apple CAF Audio",   "caf",        "*.caf",                  GID_SOUND,     MAKE_ID('C','A','F',' ')); /* 79 */
    reg_dt("Mac SIT/HQX/MBin",  "macbin",     "*.sit|*.hqx",            GID_ARCHIVE,   MAKE_ID('M','B','I','N')); /* 80 */
    reg_dt("Apple DMG/HFS Disk","dmg",        "*.dmg|*.dc42|*.dsk",     GID_DISKIMAGE, MAKE_ID('D','M','G',' ')); /* 81 */
    reg_dt("Apple Mach-O Bin",  "macho",      "*.dylib|*.macho|*.bundle", GID_SYSTEM,  MAKE_ID('M','C','H','O')); /* 82 */
    reg_dt("Apple Plist Doc",   "plist",      "*.plist",                GID_DOCUMENT,  MAKE_ID('P','L','S','T')); /* 83 */
    reg_dt("Mac Resource Fork", "rsrc",       "*.rsrc|*.as",            GID_SYSTEM,    MAKE_ID('R','S','R','C')); /* 84 */
    /* Commodore (7) */
    reg_dt("C64 Koala/Doodle",  "koala",      "*.koa|*.kla|*.ocp|*.ddl",GID_PICTURE,   MAKE_ID('K','O','A',' ')); /* 85 */
    reg_dt("C64 SID Music",     "sid",        "*.sid|*.psid|*.rsid",    GID_SOUND,     MAKE_ID('S','I','D',' ')); /* 86 */
    reg_dt("CBM D64/D71/D81",   "d64",        "*.d64|*.d71|*.d81",      GID_DISKIMAGE, MAKE_ID('D','6','4',' ')); /* 87 */
    reg_dt("C64 T64/TAP Tape",  "t64",        "*.t64|*.tap",            GID_ARCHIVE,   MAKE_ID('T','6','4',' ')); /* 88 */
    reg_dt("C64 PRG/P00/CRT",   "c64prg",     "*.p00|*.crt|*.prg",      GID_SYSTEM,    MAKE_ID('P','0','0',' ')); /* 89 */
    reg_dt("Commodore PETSCII", "petscii",    "*.pet|*.seq|*.petscii",  GID_TEXT,      MAKE_ID('P','E','T','S')); /* 90 */
    reg_dt("CBM Lynx Archive",  "cbmarc",     "*.lnx",                  GID_ARCHIVE,   MAKE_ID('L','N','X',' ')); /* 91 */
    /* MS-DOS (7) */
    reg_dt("DOS PCX Picture",   "pcx",        "*.pcx",                  GID_PICTURE,   MAKE_ID('P','C','X',' ')); /* 92 */
    reg_dt("Autodesk FLI/FLC",  "fli",        "*.fli|*.flc",            GID_ANIMATION, MAKE_ID('F','L','I',' ')); /* 93 */
    reg_dt("Creative VOC Sound","voc",        "*.voc",                  GID_SOUND,     MAKE_ID('V','O','C',' ')); /* 94 */
    reg_dt("ANSI/NFO/DIZ Art",  "ansi",       "*.ans|*.nfo|*.diz",      GID_PICTURE,   MAKE_ID('A','N','S','I')); /* 95 */
    reg_dt("DOS MZ/COM/LE/LX",  "dosexe",     "*.exe|*.com|*.le|*.lx",  GID_SYSTEM,    MAKE_ID('M','Z','E','X')); /* 96 */
    reg_dt("dBASE/WordPerfect", "dbf",        "*.dbf|*.wpd|*.wp",       GID_DOCUMENT,  MAKE_ID('D','B','F',' ')); /* 97 */
    reg_dt("DOS CAB/PAK/WAD",   "dosarc",     "*.cab|*.pak|*.wad",      GID_ARCHIVE,   MAKE_ID('C','A','B',' ')); /* 98 */
    /* MS Windows (7) */
    reg_dt("TIFF Picture",      "tiff",       "*.tif|*.tiff",           GID_PICTURE,   MAKE_ID('T','I','F','F')); /* 99 */
    reg_dt("Windows CUR/ANI",   "cur",        "*.cur|*.ani",            GID_PICTURE,   MAKE_ID('C','U','R',' ')); /* 100 */
    reg_dt("Windows WMF/EMF",   "wmf",        "*.wmf|*.emf",            GID_PICTURE,   MAKE_ID('W','M','F',' ')); /* 101 */
    reg_dt("Windows PE/NE Bin", "pe",         "*.dll|*.sys|*.ocx",      GID_SYSTEM,    MAKE_ID('P','E','3','2')); /* 102 */
    reg_dt("MS OLE2 Document",  "ole2",       "*.doc|*.xls|*.ppt|*.msg",GID_DOCUMENT,  MAKE_ID('O','L','E','2')); /* 103 */
    reg_dt("Windows Meta/Help", "winmeta",    "*.lnk|*.chm|*.hlp|*.ini|*.inf|*.reg", GID_DOCUMENT, MAKE_ID('W','M','E','T')); /* 104 */
    reg_dt("VM VHD/VMDK/VDI",   "vhd",        "*.vhd|*.vhdx|*.vmdk|*.vdi", GID_DISKIMAGE, MAKE_ID('V','H','D',' ')); /* 105 */
    /* Linux / UNIX (7) */
    reg_dt("X11 XPM/XBM Image", "xpm",        "*.xpm|*.xbm",            GID_PICTURE,   MAKE_ID('X','P','M',' ')); /* 106 */
    reg_dt("UNIX ELF Binary",   "elf",        "*.elf|*.so",             GID_SYSTEM,    MAKE_ID('E','L','F',' ')); /* 107 */
    reg_dt("Debian DEB/AR Pkg", "deb",        "*.deb|*.ar|*.a",         GID_ARCHIVE,   MAKE_ID('D','E','B',' ')); /* 108 */
    reg_dt("Red Hat RPM Pkg",   "rpm",        "*.rpm",                  GID_ARCHIVE,   MAKE_ID('R','P','M',' ')); /* 109 */
    reg_dt("UNIX CPIO Archive", "cpio",       "*.cpio",                 GID_ARCHIVE,   MAKE_ID('C','P','I','O')); /* 110 */
    reg_dt("Zstd/LZ4/LZMA",     "zstd",       "*.zst|*.zstd|*.lz4|*.lzma", GID_ARCHIVE,MAKE_ID('Z','S','T','D')); /* 111 */
    reg_dt("Linux Man/Cfg/Diff","linuxdoc",   "*.desktop|*.service|*.diff|*.patch|*.sh|*.1", GID_TEXT, MAKE_ID('L','D','O','C')); /* 112 */
    /* EA IFF 85 Addenda & Universal Containers */
    reg_dt("IFF HEAD Outline",  "head",       "*.head",                 GID_DOCUMENT,  MAKE_ID('H','E','A','D')); /* 113 */
    reg_dt("IFF WORD Document", "word",       "*.word|*.pw",            GID_DOCUMENT,  MAKE_ID('W','O','R','D')); /* 114 */
    reg_dt("IFF PREF Settings", "pref",       "*.prefs|*.pref",         GID_DOCUMENT,  MAKE_ID('P','R','E','F')); /* 115 */
    reg_dt("IFF LIST/CAT",      "iff",        "*.iff|*.scrap",          GID_DOCUMENT,  MAKE_ID('L','I','S','T')); /* 116 */
    /* Aminet util/dtype Expansion v47.5 (54 types: 117..170) */
    reg_dt("IFF FAXX Fax",      "faxx",       "*.fax|*.faxx",           GID_PICTURE,   MAKE_ID('F','A','X','X')); /* 117 */
    reg_dt("IFF DEEP Image",    "deep",       "*.deep|*.tvpp",          GID_PICTURE,   MAKE_ID('D','E','E','P')); /* 118 */
    reg_dt("IFF RGFX RTG",      "rgfx",       "*.rgfx",                 GID_PICTURE,   MAKE_ID('R','G','F','X')); /* 119 */
    reg_dt("IFF RGBN/RGB8",     "rgbx",       "*.rgbn|*.rgb8",          GID_PICTURE,   MAKE_ID('R','G','B','8')); /* 120 */
    reg_dt("IFF YUVN VLab",     "yuvn",       "*.yuvn|*.yuv",           GID_PICTURE,   MAKE_ID('Y','U','V','N')); /* 121 */
    reg_dt("IFF NAIL Thumb",    "nail",       "*.nail",                 GID_PICTURE,   MAKE_ID('N','A','I','L')); /* 122 */
    reg_dt("IFF PBM Chunky",    "iffpbm",     "*.lbm|*.iffpbm",         GID_PICTURE,   MAKE_ID('P','B','M',' ')); /* 123 */
    reg_dt("REKO Cardset",      "reko",       "*.reko|*.rkp",           GID_PICTURE,   MAKE_ID('R','E','K','O')); /* 124 */
    reg_dt("Adobe Photoshop",   "psd",        "*.psd",                  GID_PICTURE,   MAKE_ID('P','S','D',' ')); /* 125 */
    reg_dt("DirectDraw DDS",    "dds",        "*.dds",                  GID_PICTURE,   MAKE_ID('D','D','S',' ')); /* 126 */
    reg_dt("Sun Raster Image",  "sunraster",  "*.ras|*.sun|*.im8",      GID_PICTURE,   MAKE_ID('S','U','N','R')); /* 127 */
    reg_dt("SGI Iris RGB",      "sgi",        "*.sgi|*.rgb|*.bw",       GID_PICTURE,   MAKE_ID('S','G','I',' ')); /* 128 */
    reg_dt("QRT/POV-Ray Image", "qrt",        "*.qrt|*.dis",            GID_PICTURE,   MAKE_ID('Q','R','T',' ')); /* 129 */
    reg_dt("MS Paint MSP",      "msp",        "*.msp",                  GID_PICTURE,   MAKE_ID('M','S','P',' ')); /* 130 */
    reg_dt("WAP WBMP Bitmap",   "wbmp",       "*.wbmp",                 GID_PICTURE,   MAKE_ID('W','B','M','P')); /* 131 */
    reg_dt("ZX Spectrum SCR",   "zxscr",      "*.scr",                  GID_PICTURE,   MAKE_ID('Z','X','S','C')); /* 132 */
    reg_dt("RISC OS Sprite",    "riscossprite","*.spr|*.ff9",           GID_PICTURE,   MAKE_ID('R','O','S','P')); /* 133 */
    reg_dt("Sinclair QL Pic",   "ql",         "*.ql|*.pic4|*.pic8",     GID_PICTURE,   MAKE_ID('Q','L','P','C')); /* 134 */
    reg_dt("PalmPilot IMGV",    "palmimg",    "*.imgv",                 GID_PICTURE,   MAKE_ID('P','L','M','I')); /* 135 */
    reg_dt("Kodak PhotoCD",     "pcd",        "*.pcd",                  GID_PICTURE,   MAKE_ID('P','C','D',' ')); /* 136 */
    reg_dt("JPEG 2000 Image",   "jp2",        "*.jp2|*.j2k|*.jpc",      GID_PICTURE,   MAKE_ID('J','P','2',' ')); /* 137 */
    reg_dt("AVIF AV1 Image",    "avif",       "*.avif|*.avis",          GID_PICTURE,   MAKE_ID('A','V','I','F')); /* 138 */
    reg_dt("HEIC/HEIF Image",   "heic",       "*.heic|*.heif",          GID_PICTURE,   MAKE_ID('H','E','I','C')); /* 139 */
    reg_dt("JPEG XL Image",     "jxl",        "*.jxl",                  GID_PICTURE,   MAKE_ID('J','X','L',' ')); /* 140 */
    reg_dt("Canon CR2 RAW",     "cr2",        "*.cr2",                  GID_PICTURE,   MAKE_ID('C','R','2',' ')); /* 141 */
    reg_dt("WordPerfect WPG",   "wpg",        "*.wpg",                  GID_PICTURE,   MAKE_ID('W','P','G',' ')); /* 142 */
    reg_dt("BeBox Screen Dump", "bescreen",   "*.bescr|*.be",           GID_PICTURE,   MAKE_ID('B','E','S','C')); /* 143 */
    reg_dt("AutoCAD DXF",       "dxf",        "*.dxf",                  GID_PICTURE,   MAKE_ID('D','X','F',' ')); /* 144 */
    reg_dt("XFig Vector",       "xfig",       "*.fig",                  GID_PICTURE,   MAKE_ID('X','F','I','G')); /* 145 */
    reg_dt("AMF/CGM Metafile",  "amf",        "*.amf|*.cgm",            GID_PICTURE,   MAKE_ID('A','M','F',' ')); /* 146 */
    reg_dt("PostScript/EPS",    "postscript", "*.ps|*.eps",             GID_PICTURE,   MAKE_ID('P','S',' ',' ')); /* 147 */
    reg_dt("Viewdata/Teletext", "vtx",        "*.vtx|*.ep1|*.tti",      GID_PICTURE,   MAKE_ID('V','T','X',' ')); /* 148 */
    reg_dt("QOA Audio",         "qoa",        "*.qoa",                  GID_SOUND,     MAKE_ID('Q','O','A',' ')); /* 149 */
    reg_dt("WavPack Audio",     "wavpack",    "*.wv",                   GID_SOUND,     MAKE_ID('W','V','P','K')); /* 150 */
    reg_dt("3GPP AMR Audio",    "amr",        "*.amr|*.awb",            GID_SOUND,     MAKE_ID('A','M','R',' ')); /* 151 */
    reg_dt("AAC ADTS Audio",    "aac",        "*.aac",                  GID_SOUND,     MAKE_ID('A','A','C',' ')); /* 152 */
    reg_dt("Bonk Audio",        "bonk",       "*.bonk",                 GID_SOUND,     MAKE_ID('B','O','N','K')); /* 153 */
    reg_dt("Westwood AUD",      "aud",        "*.aud",                  GID_SOUND,     MAKE_ID('A','U','D',' ')); /* 154 */
    reg_dt("SampleVision SMP",  "smp",        "*.smp",                  GID_SOUND,     MAKE_ID('S','M','P',' ')); /* 155 */
    reg_dt("Yamaha TX16W",      "tx16w",      "*.w01|*.txw",            GID_SOUND,     MAKE_ID('T','X','1','6')); /* 156 */
    reg_dt("MaxonMagic HSN",    "hsn",        "*.hsn",                  GID_SOUND,     MAKE_ID('H','S','N','D')); /* 157 */
    reg_dt("Apple Mac snd",     "macsnd",     "*.sndr|*.msnd",          GID_SOUND,     MAKE_ID('M','S','N','D')); /* 158 */
    reg_dt("IFF RSND Sound",    "rsnd",       "*.rsnd",                 GID_SOUND,     MAKE_ID('R','S','N','D')); /* 159 */
    reg_dt("CDXL Video+Audio",  "cdxl",       "*.cdxl|*.xl",            GID_ANIMATION, MAKE_ID('C','D','X','L')); /* 160 */
    reg_dt("IFF FILM Anim",     "film",       "*.film",                 GID_ANIMATION, MAKE_ID('F','I','L','M')); /* 161 */
    reg_dt("MNG/JNG Anim",      "mng",        "*.mng|*.jng",            GID_ANIMATION, MAKE_ID('M','N','G',' ')); /* 162 */
    reg_dt("DFA Animation",     "dfa",        "*.dfa",                  GID_ANIMATION, MAKE_ID('D','F','A',' ')); /* 163 */
    reg_dt("Binary Hex View",   "binary",     "*.dat|*.rom|*.rawbin",   GID_SYSTEM,    MAKE_ID('B','I','N',' ')); /* 164 */
    reg_dt("Directory Listing", "directory",  "*",                      GID_DOCUMENT,  MAKE_ID('D','I','R',' ')); /* 165 */
    reg_dt("DocDataTypes Doc",  "docdt",      "*.pdb|*.ws|*.sam|*.psi|*.mcw", GID_DOCUMENT, MAKE_ID('D','O','C','D')); /* 166 */
    reg_dt("Amiga LZX Archive", "lzx",        "*.lzx",                  GID_ARCHIVE,   MAKE_ID('L','Z','X',' ')); /* 167 */
    reg_dt("IFF CTLG Catalog",  "catalog",    "*.catalog|*.ctlg",       GID_DOCUMENT,  MAKE_ID('C','T','L','G')); /* 168 */
    reg_dt("TrueType/OTF Font", "ttf",        "*.ttf|*.otf",            GID_PICTURE,   MAKE_ID('T','T','F',' ')); /* 169 */
    reg_dt("Script Listing",    "script",     "*.rexx|*.rx|*.dos",      GID_TEXT,      MAKE_ID('S','C','R','P')); /* 170 */
}

int datatypes_refresh(const char *dir) {
    (void)dir;
    g_dt_cnt = 0;
    datatypes_init();
    return g_dt_cnt;
}
int datatypes_count(void) { datatypes_init(); return g_dt_cnt; }
const struct DataType *datatypes_get(int idx) {
    datatypes_init();
    return (idx >= 0 && idx < g_dt_cnt) ? &g_dts[idx] : NULL;
}

static int ext_is(const char *nm, const char *ext) {
    if (!nm) return 0;
    size_t nl = wb_strlen(nm), el = wb_strlen(ext);
    return nl >= el && wb_stricmp(nm + nl - el, ext) == 0;
}

static inline UBYTE clamp_u8(int v) { return (UBYTE)(v < 0 ? 0 : (v > 255 ? 255 : v)); }
static inline int16_t clamp_s16(int32_t v) { return (int16_t)(v < -32768 ? -32768 : (v > 32767 ? 32767 : v)); }

/* ==================== Shared Helpers: CRC-32, Scale, YCbCr, Video/Audio ==================== */
ULONG dt_crc32(const UBYTE *data, ULONG len) {
    static const ULONG lut[16] = {
        0x00000000U, 0x1DB71064U, 0x3B6E20C8U, 0x26D930ACU,
        0x76DC4190U, 0x6B6B51F4U, 0x4DB26158U, 0x5005713CU,
        0xEDB88320U, 0xF00F9344U, 0xD6D6A3E8U, 0xCB61B38CU,
        0x9B64C2B0U, 0x86D3D2D4U, 0xA00AE278U, 0xBDBDF21CU
    };
    ULONG c = 0xFFFFFFFFU;
    for (ULONG i = 0; i < len; i++) {
        c = lut[(c ^ data[i]) & 0x0FU] ^ (c >> 4);
        c = lut[(c ^ (data[i] >> 4)) & 0x0FU] ^ (c >> 4);
    }
    return c ^ 0xFFFFFFFFU;
}

void dt_scale_argb_fit(const ULONG *src, ULONG sw, ULONG sh, ULONG max_w, ULONG max_h,
                       ULONG **out_px, ULONG *out_w, ULONG *out_h) {
    if (!src || !sw || !sh) { *out_px = NULL; *out_w = 0; *out_h = 0; return; }
    ULONG dw = sw, dh = sh;
    if (max_w > 0 && dw > max_w) { dh = (dh * max_w) / dw; dw = max_w; }
    if (max_h > 0 && dh > max_h) { dw = (dw * max_h) / dh; dh = max_h; }
    if (dw == 0) dw = 1;
    if (dh == 0) dh = 1;
    ULONG *dst = (ULONG *)wb_malloc((size_t)dw * (size_t)dh * 4U);
    if (!dst) { *out_px = NULL; *out_w = 0; *out_h = 0; return; }
#ifdef PFS3_FREESTANDING
    if (dw * dh >= 128U && xexp_ready(XEXP_CAP_DATATYPES)) {
        if (xexp_k_call(XEXP_OP_DT_SCALE_BILINEAR, src, dst, sw, sh, dw, dh, 0, 0, 0, 0) == 0U) {
            *out_px = dst;
            *out_w = dw;
            *out_h = dh;
            return;
        }
    }
#endif
    if (sw < 32768U) {
        ULONG step_x = (sw << 16) / dw;
        for (ULONG y = 0; y < dh; y++) {
            ULONG sy = (y * sh) / dh;
            const ULONG *sr = src + sy * sw;
            ULONG *dr = dst + y * dw;
            ULONG sx_fp = 0;
            for (ULONG x = 0; x < dw; x++, sx_fp += step_x) {
                dr[x] = sr[sx_fp >> 16];
            }
        }
    } else {
        for (ULONG y = 0; y < dh; y++) {
            ULONG sy = (y * sh) / dh;
            const ULONG *sr = src + sy * sw;
            ULONG *dr = dst + y * dw;
            for (ULONG x = 0; x < dw; x++) {
                dr[x] = sr[(x * sw) / dw];
            }
        }
    }
    *out_px = dst;
    *out_w = dw;
    *out_h = dh;
}

void dt_ycbcr_to_argb_fit(const UBYTE *y_plane, ULONG y_stride,
                          const UBYTE *u_plane, const UBYTE *v_plane, ULONG uv_stride,
                          ULONG w, ULONG h, BOOL is_420,
                          ULONG **out_px, ULONG *out_w, ULONG *out_h) {
    ULONG dw = w, dh = h;
    if (dw > 320U) { dh = (dh * 320U) / dw; dw = 320U; }
    if (dh > 240U) { dw = (dw * 240U) / dh; dh = 240U; }
    if (!dw) dw = 1;
    if (!dh) dh = 1;
    ULONG *dst = (ULONG *)wb_malloc((size_t)dw * (size_t)dh * 4U);
    if (!dst) { *out_px = NULL; *out_w = 0; *out_h = 0; return; }
    ULONG step_x = (w < 32768U) ? ((w << 16) / dw) : 0U;
    for (ULONG dy = 0; dy < dh; dy++) {
        ULONG sy = (dy * h) / dh;
        ULONG cy = is_420 ? (sy >> 1) : sy;
        const UBYTE *yr = y_plane + sy * y_stride;
        const UBYTE *ur = u_plane + cy * uv_stride;
        const UBYTE *vr = v_plane + cy * uv_stride;
        ULONG *dr = dst + dy * dw;
        ULONG sx_fp = 0;
        for (ULONG dx = 0; dx < dw; dx++, sx_fp += step_x) {
            ULONG sx = step_x ? (sx_fp >> 16) : ((dx * w) / dw);
            ULONG cx = sx >> 1;
            int yy = (int)yr[sx] - 16;
            int cb = (int)ur[cx] - 128;
            int cr = (int)vr[cx] - 128;
            int c = 298 * yy;
            int r = (c + 409 * cr + 128) >> 8;
            int g = (c - 100 * cb - 208 * cr + 128) >> 8;
            int b = (c + 516 * cb + 128) >> 8;
            dr[dx] = 0xFF000000U | ((ULONG)clamp_u8(r) << 16) | ((ULONG)clamp_u8(g) << 8) | clamp_u8(b);
        }
    }
    *out_px = dst;
    *out_w = dw;
    *out_h = dh;
}

int dt_push_video_frame(dt_object_t *out, ULONG *argb, ULONG w, ULONG h, ULONG *used_bytes) {
    if (!out || !argb || !w || !h) return -1;
    ULONG fb = w * h * 4U;
    if (out->anim_count >= DT_ANIM_MAX_FRAMES) { wb_free(argb); return -1; }
    if (used_bytes && (*used_bytes + fb > DT_VIDEO_MAX_BYTES) && out->anim_count > 0) {
        wb_free(argb);
        return -1;
    }
    out->anim_frames[out->anim_count].w = w;
    out->anim_frames[out->anim_count].h = h;
    out->anim_frames[out->anim_count].argb = argb;
    if (out->anim_count == 0) {
        out->pic_w = w;
        out->pic_h = h;
        out->pic_argb = argb;
    }
    out->anim_count++;
    if (used_bytes) *used_bytes += fb;
    return 0;
}

void dt_pcm16_set(dt_object_t *out, const int16_t *pcm, ULONG frames, ULONG rate, UBYTE ch, BOOL force_16bit) {
    if (!out || !pcm || !frames) return;
    if (ch != 2) ch = 1;
    if (frames > DT_AUDIO_MAX_FRAMES) frames = DT_AUDIO_MAX_FRAMES;
    if (out->pcm16) { wb_free(out->pcm16); out->pcm16 = NULL; }
    if (out->pcm_samples) { wb_free(out->pcm_samples); out->pcm_samples = NULL; }
    out->pcm_rate = rate ? rate : 22050U;
    out->pcm_ch = ch;
    out->pcm_bits = force_16bit ? 16 : 8;
    out->pcm_len = frames;
    out->pcm_samples = (UBYTE *)wb_malloc(frames);
    if (out->pcm_samples) {
        for (ULONG i = 0; i < frames; i++) {
            int32_t s = (ch == 2) ? (((int32_t)pcm[i * 2] + (int32_t)pcm[i * 2 + 1]) >> 1) : (int32_t)pcm[i];
            int v = (s >> 8) + 128;
            out->pcm_samples[i] = clamp_u8(v);
        }
    }
    if (force_16bit) {
        ULONG bytes = frames * (ULONG)ch * 2U;
        out->pcm16 = (int16_t *)wb_malloc(bytes);
        if (out->pcm16) {
            wb_memcpy(out->pcm16, pcm, bytes);
            out->pcm16_frames = frames;
            out->pcm16_ch = ch;
        }
    } else {
        out->pcm16_frames = 0;
        out->pcm16_ch = 0;
    }
    if (out->pcm_rate > 0 && out->duration_ms == 0) {
        out->duration_ms = (ULONG)(((uint64_t)frames * 1000ULL) / (uint64_t)out->pcm_rate);
    }
}

/* ==================== 1. IFF ILBM Decoder (EA IFF 85 Full Spec) ==================== */
typedef struct iff_shared_props {
    const UBYTE *bmhd; ULONG bmhd_sz;
    const UBYTE *cmap; ULONG cmap_sz;
    const UBYTE *camg; ULONG camg_sz;
    const UBYTE *grab; ULONG grab_sz;
    const UBYTE *sprt; ULONG sprt_sz;
    const UBYTE *vhdr; ULONG vhdr_sz;
    const UBYTE *chan; ULONG chan_sz;
    const UBYTE *pan;  ULONG pan_sz;
    const UBYTE *name; ULONG name_sz;
    const UBYTE *auth; ULONG auth_sz;
    const UBYTE *copy; ULONG copy_sz;
    const UBYTE *anno; ULONG anno_sz;
    const UBYTE *fver; ULONG fver_sz;
} iff_shared_props_t;

static void iff_copy_str(char *dst, size_t cap, const UBYTE *src, ULONG sz) {
    if (!dst || cap == 0 || !src || sz == 0) return;
    ULONG n = (sz < cap - 1U) ? sz : (ULONG)(cap - 1U);
    wb_memcpy(dst, src, n);
    dst[n] = '\0';
}

static void iff_apply_meta(dt_object_t *out, ULONG cid, const UBYTE *p, ULONG csz) {
    if (!out || !p || csz == 0) return;
    if (cid == ID_NAME) iff_copy_str(out->meta_title, sizeof(out->meta_title), p, csz);
    else if (cid == ID_AUTH) iff_copy_str(out->meta_artist, sizeof(out->meta_artist), p, csz);
    else if (cid == ID_COPY) iff_copy_str(out->iff_copyright, sizeof(out->iff_copyright), p, csz);
    else if (cid == ID_ANNO) iff_copy_str(out->iff_anno, sizeof(out->iff_anno), p, csz);
    else if (cid == ID_FVER) iff_copy_str(out->iff_fver, sizeof(out->iff_fver), p, csz);
}

static void iff_apply_shared_meta(dt_object_t *out, const iff_shared_props_t *sp) {
    if (!out || !sp) return;
    if (sp->name && !out->meta_title[0]) iff_copy_str(out->meta_title, sizeof(out->meta_title), sp->name, sp->name_sz);
    if (sp->auth && !out->meta_artist[0]) iff_copy_str(out->meta_artist, sizeof(out->meta_artist), sp->auth, sp->auth_sz);
    if (sp->copy && !out->iff_copyright[0]) iff_copy_str(out->iff_copyright, sizeof(out->iff_copyright), sp->copy, sp->copy_sz);
    if (sp->anno && !out->iff_anno[0]) iff_copy_str(out->iff_anno, sizeof(out->iff_anno), sp->anno, sp->anno_sz);
    if (sp->fver && !out->iff_fver[0]) iff_copy_str(out->iff_fver, sizeof(out->iff_fver), sp->fver, sp->fver_sz);
}

static ULONG byterun1_decode_adv(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dlen, ULONG *src_used) {
#ifdef PFS3_FREESTANDING
    if (!src_used && dlen >= 64U && xexp_ready(XEXP_CAP_DATATYPES)) {
        uint32_t r = xexp_k_call(XEXP_OP_DT_BYTERUN1, src, dst, slen, dlen, 0, 0, 0, 0, 0, 0);
        if (r != 0xFFFFFFFFU) return r;
    }
#endif
    ULONG sp = 0, dp = 0;
    while (sp < slen && dp < dlen) {
        int8_t n = (int8_t)src[sp++];
        if (n >= 0) {
            ULONG cnt = (ULONG)n + 1U;
            while (cnt-- && sp < slen && dp < dlen) dst[dp++] = src[sp++];
        } else if (n > -128) {
            ULONG cnt = (ULONG)(-n) + 1U;
            if (sp >= slen) break;
            UBYTE v = src[sp++];
            while (cnt-- && dp < dlen) dst[dp++] = v;
        }
    }
    if (src_used) *src_used = sp;
    return dp;
}

static void ilbm_build_palette(const UBYTE *cmap, ULONG cmap_sz, ULONG camg, UBYTE nplanes, ULONG pal[256]) {
    for (int i = 0; i < 256; i++) pal[i] = 0xFF000000U | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i;
    if (!cmap || cmap_sz < 3) return;
    int nc = (int)(cmap_sz / 3U);
    if (nc > 256) nc = 256;
    /* EA IFF 85: detect 4-bit OCS/ECS left-justified palettes (all low nibbles 0) */
    BOOL ocs4 = TRUE;
    for (int i = 0; i < nc * 3; i++) {
        if (cmap[i] & 0x0FU) { ocs4 = FALSE; break; }
    }
    for (int i = 0; i < nc; i++) {
        ULONG r = cmap[i * 3], g = cmap[i * 3 + 1], b = cmap[i * 3 + 2];
        if (ocs4) { r |= (r >> 4); g |= (g >> 4); b |= (b >> 4); }
        pal[i] = 0xFF000000U | (r << 16) | (g << 8) | b;
    }
    if ((camg & 0x80U) && nplanes == 6) {
        for (int i = 0; i < 32; i++) {
            ULONG c = pal[i];
            pal[32 + i] = 0xFF000000U | (((c >> 16) & 0xFEU) >> 1 << 16) |
                          (((c >> 8) & 0xFEU) >> 1 << 8) | ((c & 0xFEU) >> 1);
        }
    }
}

static ULONG *ilbm_planar_to_argb(const UBYTE *raw, UWORD w, UWORD h, UBYTE nplanes,
                                  UBYTE masking, UWORD transp, ULONG camg, const ULONG pal[256]) {
    ULONG row_bytes = (((ULONG)w + 15U) / 16U) * 2U;
    ULONG stride_planes = (ULONG)nplanes + (masking == mskHasMask ? 1U : 0U);
    ULONG *argb = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!argb) return NULL;
    BOOL is_ham = (camg & 0x800U) != 0 && (nplanes == 6 || nplanes == 8);
#ifdef PFS3_FREESTANDING
    if (!is_ham && masking == mskNone && nplanes >= 1 && nplanes <= 8 && w >= 16 &&
        xexp_ready(XEXP_CAP_DATATYPES)) {
        UBYTE *pbuf = (UBYTE *)wb_malloc(1024U + (size_t)w);
        if (pbuf) {
            wb_memcpy(pbuf, pal, 1024U);
            BOOL xok = TRUE;
            for (UWORD y = 0; y < h; y++) {
                const UBYTE *rbase = raw + (ULONG)y * row_bytes * stride_planes;
                if (xexp_k_call(XEXP_OP_DT_PLANAR_TO_CHUNKY, rbase, pbuf + 1024U,
                                w, nplanes, row_bytes, 0, 0, 0, 0, 0) != 0U ||
                    xexp_k_call(XEXP_OP_DT_CLUT8_TO_ARGB, pbuf, argb + (ULONG)y * w,
                                w, 0, 0, 0, 0, 0, 0, 0) != 0U) {
                    xok = FALSE;
                    break;
                }
            }
            wb_free(pbuf);
            if (xok) return argb;
        }
    }
#endif
    for (UWORD y = 0; y < h; y++) {
        const UBYTE *rbase = raw + (ULONG)y * row_bytes * stride_planes;
        ULONG cur_rgb = pal[0];
        for (UWORD x = 0; x < w; x++) {
            ULONG alpha = 0xFF000000U;
            if (masking == mskHasMask) {
                if (!(rbase[(ULONG)nplanes * row_bytes + (x >> 3)] & (0x80U >> (x & 7))))
                    alpha = 0x00000000U;
            }
            if (nplanes == 24 || nplanes == 32) {
                ULONG r = 0, g = 0, b = 0, a = 0xFFU;
                for (int bp = 0; bp < 8; bp++) {
                    UBYTE bit = (UBYTE)(0x80U >> (x & 7));
                    if (rbase[(ULONG)bp * row_bytes + (x >> 3)] & bit) r |= (1U << bp);
                    if (rbase[(ULONG)(bp + 8) * row_bytes + (x >> 3)] & bit) g |= (1U << bp);
                    if (rbase[(ULONG)(bp + 16) * row_bytes + (x >> 3)] & bit) b |= (1U << bp);
                }
                if (nplanes == 32) {
                    a = 0;
                    for (int bp = 0; bp < 8; bp++) {
                        if (rbase[(ULONG)(bp + 24) * row_bytes + (x >> 3)] & (0x80U >> (x & 7))) a |= (1U << bp);
                    }
                    alpha = (a << 24);
                }
                argb[(ULONG)y * w + x] = alpha | (r << 16) | (g << 8) | b;
            } else {
                ULONG val = 0;
                for (int bp = 0; bp < nplanes; bp++) {
                    if (rbase[(ULONG)bp * row_bytes + (x >> 3)] & (0x80U >> (x & 7))) val |= (1U << bp);
                }
                if (is_ham) {
                    int shift = (nplanes == 8) ? 6 : 4;
                    ULONG ctrl = val >> shift, dat = val & ((1U << shift) - 1U);
                    ULONG d8 = (nplanes == 8) ? (dat << 2) : (dat * 17U);
                    if (ctrl == 0) cur_rgb = pal[dat];
                    else if (ctrl == 1) cur_rgb = (cur_rgb & 0xFFFFFF00U) | d8;
                    else if (ctrl == 2) cur_rgb = (cur_rgb & 0xFF00FFFFU) | (d8 << 16);
                    else                cur_rgb = (cur_rgb & 0xFFFF00FFU) | (d8 << 8);
                    argb[(ULONG)y * w + x] = (cur_rgb & 0x00FFFFFFU) | alpha;
                } else {
                    if (masking == mskHasTransparentColor && val == (ULONG)transp) alpha = 0x00000000U;
                    argb[(ULONG)y * w + x] = (pal[val & 255U] & 0x00FFFFFFU) | alpha;
                }
            }
        }
    }
    return argb;
}

static int decode_ilbm_form_ex(const UBYTE *form_data, ULONG form_len, const iff_shared_props_t *props,
                               dt_object_t *meta_out, ULONG *out_w, ULONG *out_h, ULONG **out_argb) {
    const UBYTE *bmhd = props ? props->bmhd : NULL;
    ULONG bmhd_sz = props ? props->bmhd_sz : 0;
    const UBYTE *cmap = props ? props->cmap : NULL;
    ULONG cmap_sz = props ? props->cmap_sz : 0;
    const UBYTE *body = NULL;
    ULONG body_sz = 0;
    ULONG camg = (props && props->camg && props->camg_sz >= 4) ? wb_be32(props->camg) : 0;
    if (meta_out && props) {
        iff_apply_shared_meta(meta_out, props);
        if (props->grab && props->grab_sz >= 4) {
            meta_out->iff_grab_x = (WORD)wb_be16(props->grab);
            meta_out->iff_grab_y = (WORD)wb_be16(props->grab + 2);
        }
        if (props->sprt && props->sprt_sz >= 2) meta_out->iff_sprt = wb_be16(props->sprt);
    }
    ULONG p = 0;
    while (p + 8 <= form_len) {
        ULONG cid = wb_be32(form_data + p);
        ULONG csz = wb_be32(form_data + p + 4);
        p += 8;
        if (p + csz > form_len) break;
        if (cid == ID_BMHD) { bmhd = form_data + p; bmhd_sz = csz; }
        else if (cid == ID_CMAP) { cmap = form_data + p; cmap_sz = csz; }
        else if (cid == ID_CAMG && csz >= 4) { camg = wb_be32(form_data + p); }
        else if (cid == ID_GRAB && csz >= 4 && meta_out) {
            meta_out->iff_grab_x = (WORD)wb_be16(form_data + p);
            meta_out->iff_grab_y = (WORD)wb_be16(form_data + p + 2);
        } else if (cid == ID_SPRT && csz >= 2 && meta_out) {
            meta_out->iff_sprt = wb_be16(form_data + p);
        } else if (cid == ID_CRNG && csz >= 8 && meta_out && meta_out->iff_crng_count < 8) {
            struct CRange *cr = &meta_out->iff_crng[meta_out->iff_crng_count++];
            cr->pad1   = (WORD)wb_be16(form_data + p);
            cr->rate   = (WORD)wb_be16(form_data + p + 2);
            cr->active = (WORD)wb_be16(form_data + p + 4);
            cr->low    = form_data[p + 6];
            cr->high   = form_data[p + 7];
        } else if (cid == ID_CCRT && csz >= 14 && meta_out && meta_out->iff_crng_count < 8) {
            struct CRange *cr = &meta_out->iff_crng[meta_out->iff_crng_count++];
            WORD dir = (WORD)wb_be16(form_data + p);
            cr->active = (dir != 0) ? 1 : 0;
            cr->low    = form_data[p + 2];
            cr->high   = form_data[p + 3];
            cr->rate   = (dir != 0) ? 16384 / 4 : 0;
        } else if (cid == ID_BODY) { body = form_data + p; body_sz = csz; }
        else if (meta_out) { iff_apply_meta(meta_out, cid, form_data + p, csz); }
        p += csz; if (csz & 1) p++;
    }
    if (!bmhd || bmhd_sz < 16 || !body) return -1;
    UWORD w = wb_be16(bmhd + 0), h = wb_be16(bmhd + 2);
    UBYTE nplanes = bmhd[8], masking = bmhd[9], comp = bmhd[10];
    UWORD transp = wb_be16(bmhd + 12);
    if (w == 0 || h == 0 || w > 2048 || h > 2048 || (nplanes != 24 && nplanes != 32 && nplanes > 8)) return -1;

    if (meta_out) {
        meta_out->iff_has_bmhd = TRUE;
        meta_out->iff_bmhd.w = w; meta_out->iff_bmhd.h = h;
        meta_out->iff_bmhd.x = (WORD)wb_be16(bmhd + 4);
        meta_out->iff_bmhd.y = (WORD)wb_be16(bmhd + 6);
        meta_out->iff_bmhd.nPlanes = nplanes;
        meta_out->iff_bmhd.masking = masking;
        meta_out->iff_bmhd.compression = comp;
        meta_out->iff_bmhd.transparentColor = transp;
        meta_out->iff_bmhd.xAspect = bmhd[14];
        meta_out->iff_bmhd.yAspect = bmhd[15];
        if (bmhd_sz >= 20) {
            meta_out->iff_bmhd.pageWidth = (WORD)wb_be16(bmhd + 16);
            meta_out->iff_bmhd.pageHeight = (WORD)wb_be16(bmhd + 18);
        }
        meta_out->iff_camg = camg;
    }

    ULONG row_bytes = (((ULONG)w + 15U) / 16U) * 2U;
    ULONG stride_planes = (ULONG)nplanes + (masking == mskHasMask ? 1U : 0U);
    ULONG uncomp_sz = row_bytes * stride_planes * (ULONG)h;
    UBYTE *raw = (UBYTE *)body;
    BOOL owns_raw = FALSE;
    if (comp == cmpByteRun1) {
        raw = (UBYTE *)wb_zalloc(uncomp_sz);
        if (!raw) return -1;
        /* Per-row ByteRun1 unpacking (EA IFF 85 rule: runs do not cross row boundaries) */
        ULONG sp = 0;
        for (UWORD y = 0; y < h && sp < body_sz; y++) {
            for (ULONG pl = 0; pl < stride_planes && sp < body_sz; pl++) {
                ULONG used = 0;
                byterun1_decode_adv(body + sp, body_sz - sp,
                                    raw + ((ULONG)y * stride_planes + pl) * row_bytes,
                                    row_bytes, &used);
                sp += used;
            }
        }
        owns_raw = TRUE;
    } else if (body_sz < uncomp_sz) {
        return -1;
    }

    ULONG pal[256];
    ilbm_build_palette(cmap, cmap_sz, camg, nplanes, pal);
    ULONG *argb = ilbm_planar_to_argb(raw, w, h, nplanes, masking, transp, camg, pal);
    if (owns_raw) wb_free(raw);
    if (!argb) return -1;
    *out_w = w; *out_h = h; *out_argb = argb;
    return 0;
}

static int decode_ilbm_form(const UBYTE *form_data, ULONG form_len, ULONG *out_w, ULONG *out_h, ULONG **out_argb) {
    return decode_ilbm_form_ex(form_data, form_len, NULL, NULL, out_w, out_h, out_argb);
}

int dt_decode_ilbm(const UBYTE *data, ULONG len, dt_object_t *out) {
    if (!data || len < 12 || wb_be32(data) != ID_FORM || wb_be32(data + 8) != ID_ILBM) return -1;
    ULONG fsz = wb_be32(data + 4);
    if (fsz < 4) return -1;
    if (fsz + 8 > len) fsz = len - 8;
    if (decode_ilbm_form_ex(data + 12, fsz - 4, NULL, out, &out->pic_w, &out->pic_h, &out->pic_argb) != 0) return -1;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

/* ==================== 2. Windows BMP & DIB Decoder ==================== */
static int decode_bmp_dib(const UBYTE *dib, ULONG dib_len, const UBYTE *px, ULONG px_len,
                          BOOL is_ico_half_h, ULONG *out_w, ULONG *out_h, ULONG **out_argb) {
    if (!dib || dib_len < 40) return -1;
    ULONG hdr_sz = wb_le32(dib);
    if (hdr_sz < 40 || hdr_sz > dib_len) return -1;
    int32_t w = (int32_t)wb_le32(dib + 4);
    int32_t h = (int32_t)wb_le32(dib + 8);
    if (is_ico_half_h && h > 0) h /= 2;
    UWORD bpp = wb_le16(dib + 14);
    ULONG comp = wb_le32(dib + 16);
    BOOL top_down = (h < 0);
    if (top_down) h = -h;
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) return -1;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32) return -1;
    if (comp != 0 && comp != 3) return -1;

    ULONG row_sz = (((ULONG)w * bpp + 31U) / 32U) * 4U;
    if (row_sz * (ULONG)h > px_len) return -1;
    ULONG *argb = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!argb) return -1;
    const UBYTE *pal = dib + hdr_sz;
    ULONG pal_entries = (bpp <= 8) ? (1U << bpp) : 0;
    ULONG and_off = row_sz * (ULONG)h;
    ULONG and_row = (((ULONG)w + 31U) / 32U) * 4U;
    BOOL has_and = is_ico_half_h && (and_off + and_row * (ULONG)h <= px_len);
    BOOL any_alpha = FALSE;

    for (int32_t y = 0; y < h; y++) {
        int32_t sy = top_down ? y : (h - 1 - y);
        const UBYTE *src = px + (ULONG)sy * row_sz;
        ULONG *dst = argb + (ULONG)y * (ULONG)w;
        for (int32_t x = 0; x < w; x++) {
            ULONG c = 0xFF000000U;
            if (bpp == 24) {
                c = 0xFF000000U | ((ULONG)src[x*3+2] << 16) | ((ULONG)src[x*3+1] << 8) | src[x*3];
            } else if (bpp == 32) {
                UBYTE a = src[x*4+3];
                if (a != 0) any_alpha = TRUE;
                c = ((ULONG)a << 24) | ((ULONG)src[x*4+2] << 16) | ((ULONG)src[x*4+1] << 8) | src[x*4];
            } else if (bpp == 8 && (hdr_sz + (ULONG)src[x] * 4U + 4U) <= dib_len) {
                ULONG idx = src[x];
                c = 0xFF000000U | ((ULONG)pal[idx*4+2] << 16) | ((ULONG)pal[idx*4+1] << 8) | pal[idx*4];
            } else if (bpp == 4) {
                ULONG idx = (x & 1) ? (src[x >> 1] & 0x0FU) : (src[x >> 1] >> 4);
                if (idx < pal_entries && (hdr_sz + idx * 4U + 4U) <= dib_len)
                    c = 0xFF000000U | ((ULONG)pal[idx*4+2] << 16) | ((ULONG)pal[idx*4+1] << 8) | pal[idx*4];
            } else if (bpp == 1) {
                ULONG idx = (src[x >> 3] >> (7 - (x & 7))) & 1U;
                if (idx < pal_entries && (hdr_sz + idx * 4U + 4U) <= dib_len)
                    c = 0xFF000000U | ((ULONG)pal[idx*4+2] << 16) | ((ULONG)pal[idx*4+1] << 8) | pal[idx*4];
                else
                    c = idx ? 0xFFFFFFFFU : 0xFF000000U;
            }
            dst[x] = c;
        }
    }
    if (bpp == 32 && !any_alpha) {
        for (ULONG i = 0; i < (ULONG)w * (ULONG)h; i++) argb[i] |= 0xFF000000U;
    }
    if (has_and && !(bpp == 32 && any_alpha)) {
        for (int32_t y = 0; y < h; y++) {
            int32_t sy = top_down ? y : (h - 1 - y);
            const UBYTE *ar = px + and_off + (ULONG)sy * and_row;
            for (int32_t x = 0; x < w; x++) {
                if ((ar[x >> 3] >> (7 - (x & 7))) & 1U) argb[(ULONG)y * (ULONG)w + (ULONG)x] &= 0x00FFFFFFU;
            }
        }
    }
    *out_w = (ULONG)w; *out_h = (ULONG)h; *out_argb = argb;
    return 0;
}

int dt_decode_bmp(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 54 || d[0] != 'B' || d[1] != 'M') return -1;
    ULONG px_off = wb_le32(d + 10);
    if (px_off >= len || px_off < 54) return -1;
    if (decode_bmp_dib(d + 14, px_off - 14, d + px_off, len - px_off, FALSE,
                       &out->pic_w, &out->pic_h, &out->pic_argb) != 0) return -1;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

/* ==================== 3. Clean-Room RFC 1951 DEFLATE + Upgraded PNG Decoder ==================== */
typedef struct bit_rdr { const UBYTE *b; ULONG len, pos, bitbuf; int bitcnt; } bit_rdr_t;
static ULONG br_bits(bit_rdr_t *r, int n) {
    while (r->bitcnt < n) {
        ULONG byte = (r->pos < r->len) ? r->b[r->pos++] : 0;
        r->bitbuf |= byte << r->bitcnt;
        r->bitcnt += 8;
    }
    ULONG v = (n >= 32) ? r->bitbuf : (r->bitbuf & ((1U << n) - 1U));
    r->bitbuf >>= n; r->bitcnt -= n;
    return v;
}
typedef struct huff_tbl { int cnt[16]; int sym[320]; } huff_tbl_t;
static void huff_build(huff_tbl_t *ht, const int *lens, int n) {
    int offs[16]; wb_memset(ht->cnt, 0, sizeof(ht->cnt));
    for (int i = 0; i < n; i++) if (lens[i] > 0 && lens[i] < 16) ht->cnt[lens[i]]++;
    offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + ht->cnt[i];
    for (int i = 0; i < n; i++) if (lens[i] > 0 && lens[i] < 16) ht->sym[offs[lens[i]]++] = i;
}
static int huff_decode(bit_rdr_t *r, const huff_tbl_t *ht) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        code |= (int)br_bits(r, 1);
        int cnt = ht->cnt[len];
        if (code - cnt < first) return ht->sym[index + (code - first)];
        index += cnt; first += cnt; first <<= 1; code <<= 1;
    }
    return -1;
}

int dt_inflate_raw(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dcap, ULONG *out_len) {
    if (!src || !dst) return -1;
    bit_rdr_t br = { src, slen, 0, 0, 0 };
    static const int len_base[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const int len_ext[29]  = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const int dst_base[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const int dst_ext[30]  = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    static const int cl_order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};

    ULONG op = 0;
    for (;;) {
        ULONG bfinal = br_bits(&br, 1);
        ULONG btype  = br_bits(&br, 2);
        if (btype == 0) {
            br.bitbuf = 0; br.bitcnt = 0;
            if (br.pos + 4 > br.len) return -1;
            ULONG blen = wb_le16(br.b + br.pos); br.pos += 4;
            if (br.pos + blen > br.len || op + blen > dcap) return -1;
            wb_memcpy(dst + op, br.b + br.pos, blen);
            br.pos += blen; op += blen;
        } else if (btype == 1 || btype == 2) {
            huff_tbl_t lit_t, dst_t;
            int ll[288], dl[32];
            if (btype == 1) {
                for (int i = 0; i <= 143; i++) ll[i] = 8;
                for (int i = 144; i <= 255; i++) ll[i] = 9;
                for (int i = 256; i <= 279; i++) ll[i] = 7;
                for (int i = 280; i <= 287; i++) ll[i] = 8;
                for (int i = 0; i < 32; i++) dl[i] = 5;
                huff_build(&lit_t, ll, 288);
                huff_build(&dst_t, dl, 32);
            } else {
                int hlit = (int)br_bits(&br, 5) + 257;
                int hdist = (int)br_bits(&br, 5) + 1;
                int hclen = (int)br_bits(&br, 4) + 4;
                int cl[19]; wb_memset(cl, 0, sizeof(cl));
                for (int i = 0; i < hclen; i++) cl[cl_order[i]] = (int)br_bits(&br, 3);
                huff_tbl_t clt; huff_build(&clt, cl, 19);
                int all[320]; int tot = hlit + hdist; int k = 0;
                wb_memset(all, 0, sizeof(all));
                while (k < tot) {
                    int s = huff_decode(&br, &clt);
                    if (s < 0) return -1;
                    if (s < 16) all[k++] = s;
                    else if (s == 16) {
                        int rep = (int)br_bits(&br, 2) + 3;
                        int val = k > 0 ? all[k - 1] : 0;
                        while (rep-- && k < tot) all[k++] = val;
                    } else if (s == 17) {
                        int rep = (int)br_bits(&br, 3) + 3;
                        while (rep-- && k < tot) all[k++] = 0;
                    } else {
                        int rep = (int)br_bits(&br, 7) + 11;
                        while (rep-- && k < tot) all[k++] = 0;
                    }
                }
                huff_build(&lit_t, all, hlit);
                huff_build(&dst_t, all + hlit, hdist);
            }
            for (;;) {
                int sym = huff_decode(&br, &lit_t);
                if (sym < 0) return -1;
                if (sym < 256) { if (op < dcap) dst[op++] = (UBYTE)sym; }
                else if (sym == 256) break;
                else {
                    int li = sym - 257; if (li < 0 || li >= 29) return -1;
                    ULONG mlen = (ULONG)len_base[li] + br_bits(&br, len_ext[li]);
                    int ds = huff_decode(&br, &dst_t); if (ds < 0 || ds >= 30) return -1;
                    ULONG dist = (ULONG)dst_base[ds] + br_bits(&br, dst_ext[ds]);
                    if (dist == 0 || dist > op) return -1;
                    while (mlen-- && op < dcap) { dst[op] = dst[op - dist]; op++; }
                }
            }
        } else return -1;
        if (bfinal) break;
    }
    if (out_len) *out_len = op;
    return 0;
}

int wb_inflate_zlib(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dcap, ULONG *out_len) {
    if (!src || slen < 6) return -1;
    return dt_inflate_raw(src + 2, slen - 2, dst, dcap, out_len);
}

static UBYTE paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = p - a; if (pa < 0) pa = -pa;
    int pb = p - b; if (pb < 0) pb = -pb;
    int pc = p - c; if (pc < 0) pc = -pc;
    if (pa <= pb && pa <= pc) return (UBYTE)a;
    if (pb <= pc) return (UBYTE)b;
    return (UBYTE)c;
}

static void png_unfilter_pass(UBYTE *buf, ULONG rows, ULONG stride, ULONG fbytes) {
    for (ULONG y = 0; y < rows; y++) {
        UBYTE *row = buf + y * (stride + 1U) + 1U;
        UBYTE ft = buf[y * (stride + 1U)];
        UBYTE *prev = (y > 0) ? (buf + (y - 1U) * (stride + 1U) + 1U) : NULL;
        for (ULONG x = 0; x < stride; x++) {
            int a = (x >= fbytes) ? row[x - fbytes] : 0;
            int b = prev ? prev[x] : 0;
            int c = (prev && x >= fbytes) ? prev[x - fbytes] : 0;
            if (ft == 1) row[x] = (UBYTE)(row[x] + a);
            else if (ft == 2) row[x] = (UBYTE)(row[x] + b);
            else if (ft == 3) row[x] = (UBYTE)(row[x] + ((a + b) >> 1));
            else if (ft == 4) row[x] = (UBYTE)(row[x] + paeth(a, b, c));
        }
    }
}

static ULONG png_sample_pixel(const UBYTE *row, ULONG x, UBYTE bd, UBYTE ct,
                              const UBYTE *plte, ULONG plte_sz, const UBYTE *trns, ULONG trns_sz) {
    if (ct == 3) {
        ULONG idx = 0;
        if (bd == 8) idx = row[x];
        else if (bd == 4) idx = (x & 1) ? (row[x >> 1] & 0x0FU) : (row[x >> 1] >> 4);
        else if (bd == 2) idx = (row[x >> 2] >> (6 - (x & 3) * 2)) & 0x03U;
        else if (bd == 1) idx = (row[x >> 3] >> (7 - (x & 7))) & 0x01U;
        ULONG r = 0, g = 0, b = 0, a = 255;
        if (plte && idx * 3U + 2U < plte_sz) {
            r = plte[idx * 3U]; g = plte[idx * 3U + 1U]; b = plte[idx * 3U + 2U];
        }
        if (trns && idx < trns_sz) a = trns[idx];
        return (a << 24) | (r << 16) | (g << 8) | b;
    } else if (ct == 0) {
        ULONG raw_v = 0, v = 0, a = 255;
        if (bd == 16) { raw_v = wb_be16(row + x * 2U); v = raw_v >> 8; }
        else if (bd == 8) { raw_v = row[x]; v = raw_v; }
        else if (bd == 4) { raw_v = (x & 1) ? (row[x >> 1] & 0x0FU) : (row[x >> 1] >> 4); v = raw_v * 17U; }
        else if (bd == 2) { raw_v = (row[x >> 2] >> (6 - (x & 3) * 2)) & 0x03U; v = raw_v * 85U; }
        else if (bd == 1) { raw_v = (row[x >> 3] >> (7 - (x & 7))) & 0x01U; v = raw_v ? 255U : 0U; }
        if (trns && trns_sz >= 2 && raw_v == wb_be16(trns)) a = 0;
        return (a << 24) | (v << 16) | (v << 8) | v;
    } else if (ct == 4) {
        ULONG v = (bd == 16) ? row[x * 4U] : row[x * 2U];
        ULONG a = (bd == 16) ? row[x * 4U + 2U] : row[x * 2U + 1U];
        return (a << 24) | (v << 16) | (v << 8) | v;
    } else if (ct == 2) {
        ULONG r, g, b, a = 255;
        ULONG rr, gg, bb;
        if (bd == 16) {
            rr = wb_be16(row + x * 6U); gg = wb_be16(row + x * 6U + 2U); bb = wb_be16(row + x * 6U + 4U);
            r = rr >> 8; g = gg >> 8; b = bb >> 8;
        } else {
            rr = row[x * 3U]; gg = row[x * 3U + 1U]; bb = row[x * 3U + 2U];
            r = rr; g = gg; b = bb;
        }
        if (trns && trns_sz >= 6 && rr == wb_be16(trns) && gg == wb_be16(trns + 2) && bb == wb_be16(trns + 4)) a = 0;
        return (a << 24) | (r << 16) | (g << 8) | b;
    } else { /* ct == 6 */
        if (bd == 16) {
            return ((ULONG)row[x*8U+6U] << 24) | ((ULONG)row[x*8U] << 16) | ((ULONG)row[x*8U+2U] << 8) | row[x*8U+4U];
        }
        return ((ULONG)row[x*4U+3U] << 24) | ((ULONG)row[x*4U] << 16) | ((ULONG)row[x*4U+1U] << 8) | row[x*4U+2U];
    }
}

int dt_decode_png(const UBYTE *d, ULONG len, dt_object_t *out) {
    static const UBYTE sig[8] = {137,80,78,71,13,10,26,10};
    if (!d || len < 33 || wb_memcmp(d, sig, 8) != 0) return -1;
    ULONG w = 0, h = 0; UBYTE bd = 0, ct = 0, interlace = 0;
    const UBYTE *plte = NULL, *trns = NULL; ULONG plte_sz = 0, trns_sz = 0;
    UBYTE *idat = NULL; ULONG idat_sz = 0, idat_cap = 0;
    ULONG p = 8;
    while (p + 12 <= len) {
        ULONG csz = wb_be32(d + p);
        ULONG cid = wb_be32(d + p + 4);
        p += 8;
        if (p + csz + 4 > len) break;
        if (cid == MAKE_ID('I','H','D','R') && csz >= 13) {
            w = wb_be32(d + p); h = wb_be32(d + p + 4);
            bd = d[p + 8]; ct = d[p + 9]; interlace = d[p + 12];
        } else if (cid == MAKE_ID('P','L','T','E')) {
            plte = d + p; plte_sz = csz;
        } else if (cid == MAKE_ID('t','R','N','S')) {
            trns = d + p; trns_sz = csz;
        } else if (cid == MAKE_ID('I','D','A','T')) {
            if (idat_sz + csz > idat_cap) {
                ULONG nc = (idat_cap ? idat_cap * 2U : 4096U);
                while (nc < idat_sz + csz) nc *= 2U;
                UBYTE *nb = (UBYTE *)wb_malloc(nc);
                if (!nb) { if (idat) wb_free(idat); return -1; }
                if (idat) { wb_memcpy(nb, idat, idat_sz); wb_free(idat); }
                idat = nb; idat_cap = nc;
            }
            wb_memcpy(idat + idat_sz, d + p, csz);
            idat_sz += csz;
        } else if (cid == MAKE_ID('I','E','N','D')) break;
        p += csz + 4;
    }
    if (!w || !h || w > 2048 || h > 2048 || !idat) { if (idat) wb_free(idat); return -1; }
    if (bd != 1 && bd != 2 && bd != 4 && bd != 8 && bd != 16) { wb_free(idat); return -1; }
    ULONG ch_cnt = (ct == 6) ? 4U : ((ct == 2) ? 3U : ((ct == 4) ? 2U : 1U));
    ULONG bits_per_px = ch_cnt * (ULONG)bd;
    ULONG fbytes = (bits_per_px + 7U) / 8U;

    static const UBYTE a7_x0[7] = {0,4,0,2,0,1,0};
    static const UBYTE a7_y0[7] = {0,0,4,0,2,0,1};
    static const UBYTE a7_dx[7] = {8,8,4,4,2,2,1};
    static const UBYTE a7_dy[7] = {8,8,8,4,4,2,2};

    ULONG raw_cap = 0;
    if (interlace == 1) {
        for (int pass = 0; pass < 7; pass++) {
            if (w <= a7_x0[pass] || h <= a7_y0[pass]) continue;
            ULONG pw = (w - a7_x0[pass] + a7_dx[pass] - 1U) / a7_dx[pass];
            ULONG ph = (h - a7_y0[pass] + a7_dy[pass] - 1U) / a7_dy[pass];
            raw_cap += (((pw * bits_per_px) + 7U) / 8U + 1U) * ph;
        }
    } else {
        raw_cap = (((w * bits_per_px) + 7U) / 8U + 1U) * h;
    }
    UBYTE *raw = (UBYTE *)wb_zalloc(raw_cap);
    if (!raw) { wb_free(idat); return -1; }
    ULONG got = 0;
    int rc = wb_inflate_zlib(idat, idat_sz, raw, raw_cap, &got);
    wb_free(idat);
    if (rc != 0) { wb_free(raw); return -1; }

    ULONG ds = 1U;
    if (w * h > 1024U * 768U || w > 1024U || h > 1024U) ds = 2U;
    if ((w / ds) * (h / ds) > 1024U * 768U || (w / ds) > 1024U || (h / ds) > 1024U) ds = 4U;
    ULONG ow = (w + ds - 1U) / ds;
    ULONG oh = (h + ds - 1U) / ds;
    ULONG *argb = (ULONG *)wb_zalloc((size_t)ow * (size_t)oh * 4U);
    if (!argb) { wb_free(raw); return -1; }

    if (interlace == 1) {
        ULONG off = 0;
        for (int pass = 0; pass < 7; pass++) {
            if (w <= a7_x0[pass] || h <= a7_y0[pass]) continue;
            ULONG pw = (w - a7_x0[pass] + a7_dx[pass] - 1U) / a7_dx[pass];
            ULONG ph = (h - a7_y0[pass] + a7_dy[pass] - 1U) / a7_dy[pass];
            ULONG pstride = (pw * bits_per_px + 7U) / 8U;
            png_unfilter_pass(raw + off, ph, pstride, fbytes);
            for (ULONG py = 0; py < ph; py++) {
                ULONG dy = a7_y0[pass] + py * a7_dy[pass];
                if (dy % ds != 0) continue;
                const UBYTE *row = raw + off + py * (pstride + 1U) + 1U;
                for (ULONG px = 0; px < pw; px++) {
                    ULONG dx = a7_x0[pass] + px * a7_dx[pass];
                    if (dx % ds != 0) continue;
                    argb[(dy / ds) * ow + (dx / ds)] = png_sample_pixel(row, px, bd, ct, plte, plte_sz, trns, trns_sz);
                }
            }
            off += (pstride + 1U) * ph;
        }
    } else {
        ULONG stride = (w * bits_per_px + 7U) / 8U;
        png_unfilter_pass(raw, h, stride, fbytes);
        for (ULONG oy = 0; oy < oh; oy++) {
            ULONG sy = oy * ds;
            if (sy >= h) sy = h - 1U;
            const UBYTE *row = raw + sy * (stride + 1U) + 1U;
            for (ULONG ox = 0; ox < ow; ox++) {
                ULONG sx = ox * ds;
                if (sx >= w) sx = w - 1U;
                argb[oy * ow + ox] = png_sample_pixel(row, sx, bd, ct, plte, plte_sz, trns, trns_sz);
            }
        }
    }
    wb_free(raw);
    out->orig_w = w; out->orig_h = h;
    out->pic_w = ow; out->pic_h = oh; out->pic_argb = argb;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

/* ==================== 4. Clean-Room JPEG Decoder (SOF0/SOF1/SOF2 Progressive, DRI/RST, Annex K) ==================== */
static const UBYTE g_jzig[64] = {
    0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,
    35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63
};
static const int16_t g_idct_cos[8][8] = {
    { 362, 362, 362, 362, 362, 362, 362, 362 },
    { 502, 426, 284, 100,-100,-284,-426,-502 },
    { 473, 196,-196,-473,-473,-196, 196, 473 },
    { 426,-100,-502,-284, 284, 502, 100,-426 },
    { 362,-362,-362, 362, 362,-362,-362, 362 },
    { 284,-502, 100, 426,-426,-100, 502,-284 },
    { 196,-473, 473,-196,-196, 473,-473, 196 },
    { 100,-284, 426,-502, 502,-426, 284,-100 },
};

/* ISO/IEC 10918-1 Annex K Standard Huffman Tables for MJPEG */
static const UBYTE g_mjpeg_dc_l_bits[16] = {0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0};
static const UBYTE g_mjpeg_dc_l_vals[12] = {0,1,2,3,4,5,6,7,8,9,10,11};
static const UBYTE g_mjpeg_dc_c_bits[16] = {0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0};
static const UBYTE g_mjpeg_dc_c_vals[12] = {0,1,2,3,4,5,6,7,8,9,10,11};
static const UBYTE g_mjpeg_ac_l_bits[16] = {0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7d};
static const UBYTE g_mjpeg_ac_l_vals[162] = {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,
    0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,
    0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,
    0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
    0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
    0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,
    0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
    0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,
    0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9,0xfa
};
static const UBYTE g_mjpeg_ac_c_bits[16] = {0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,0x77};
static const UBYTE g_mjpeg_ac_c_vals[162] = {
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,
    0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,
    0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,
    0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,
    0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,
    0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,
    0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,
    0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,
    0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,
    0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9,0xfa
};

typedef struct jhuff { int minc[17], maxc[17], valptr[17]; UBYTE vals[256]; BOOL valid; } jhuff_t;
static void jhuff_build(jhuff_t *ht, const UBYTE bits[16], const UBYTE *vals, int max_vals) {
    int code = 0, idx = 0;
    for (int l = 1; l <= 16; l++) {
        int cnt = bits[l - 1];
        if (cnt > 0) {
            ht->minc[l] = code;
            ht->valptr[l] = idx;
            code += cnt;
            ht->maxc[l] = code - 1;
            idx += cnt;
        } else { ht->minc[l] = 0; ht->maxc[l] = -1; ht->valptr[l] = 0; }
        code <<= 1;
    }
    if (idx > max_vals) idx = max_vals;
    if (idx > 256) idx = 256;
    wb_memcpy(ht->vals, vals, (size_t)idx);
    ht->valid = TRUE;
}

typedef struct jbit { const UBYTE *d; ULONG len, pos, buf; int cnt; BOOL hit_marker; } jbit_t;
static int jbit_next(jbit_t *jb) {
    if (jb->cnt == 0) {
        if (jb->pos >= jb->len || jb->hit_marker) return 0;
        UBYTE b = jb->d[jb->pos++];
        if (b == 0xFF) {
            if (jb->pos < jb->len) {
                UBYTE nx = jb->d[jb->pos];
                if (nx == 0x00) jb->pos++;
                else { jb->hit_marker = TRUE; jb->pos--; return 0; }
            }
        }
        jb->buf = b; jb->cnt = 8;
    }
    jb->cnt--;
    return (int)((jb->buf >> jb->cnt) & 1U);
}
static int jbit_recv(jbit_t *jb, int n) {
    int v = 0; for (int i = 0; i < n; i++) v = (v << 1) | jbit_next(jb);
    return v;
}
static int jbit_extend(int v, int t) {
    return (t > 0 && v < (1 << (t - 1))) ? (v - ((1 << t) - 1)) : v;
}
static void jbit_consume_rst(jbit_t *jb) {
    jb->cnt = 0; jb->buf = 0; jb->hit_marker = FALSE;
    while (jb->pos < jb->len && jb->d[jb->pos] != 0xFF) jb->pos++;
    while (jb->pos < jb->len && jb->d[jb->pos] == 0xFF) jb->pos++;
    if (jb->pos < jb->len && jb->d[jb->pos] >= 0xD0 && jb->d[jb->pos] <= 0xD7) jb->pos++;
}
static int jhuff_dec(jbit_t *jb, const jhuff_t *ht) {
    int code = 0;
    for (int l = 1; l <= 16; l++) {
        code = (code << 1) | jbit_next(jb);
        if (ht->maxc[l] >= 0 && code <= ht->maxc[l]) {
            int idx = ht->valptr[l] + (code - ht->minc[l]);
            return ht->vals[idx & 255];
        }
    }
    return 0;
}
static void jidct_8x8(const int32_t coeff[64], int16_t out[64]) {
    int32_t tmp[64];
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            int32_t sum = 0;
            for (int u = 0; u < 8; u++) sum += coeff[y * 8 + u] * g_idct_cos[u][x];
            tmp[y * 8 + x] = (sum + 512) >> 10;
        }
    }
    for (int x = 0; x < 8; x++) {
        for (int y = 0; y < 8; y++) {
            int32_t sum = 0;
            for (int v = 0; v < 8; v++) sum += tmp[v * 8 + x] * g_idct_cos[v][y];
            int32_t val = ((sum + 512) >> 10) + 128;
            if (val < 0) val = 0;
            if (val > 255) val = 255;
            out[y * 8 + x] = (int16_t)val;
        }
    }
}

typedef struct jcomp {
    int id, hs, vs, qid, dc_id, ac_id, prev_dc;
    int bx, by;
    int16_t *blocks; /* used in SOF2 progressive mode */
} jcomp_t;

static void jdecode_prog_block(jbit_t *jb, int16_t *blk, const jhuff_t *dc_ht, const jhuff_t *ac_ht,
                               jcomp_t *cp, int ss, int se, int ah, int al, int *eobrun) {
    if (ss == 0 && se == 0) {
        if (ah == 0) {
            int t = jhuff_dec(jb, dc_ht);
            int diff = jbit_extend(jbit_recv(jb, t & 15), t & 15);
            cp->prev_dc += diff;
            blk[0] = (int16_t)(cp->prev_dc * (1 << al));
        } else {
            if (jbit_next(jb)) blk[0] = (int16_t)(blk[0] | (1 << al));
        }
        return;
    }
    if (ah == 0) {
        if (*eobrun > 0) { (*eobrun)--; return; }
        for (int k = ss; k <= se; ) {
            int rs = jhuff_dec(jb, ac_ht);
            int r = rs >> 4, s = rs & 15;
            if (s == 0) {
                if (r == 15) { k += 16; continue; }
                *eobrun = (1 << r) + (r ? jbit_recv(jb, r) : 0) - 1;
                break;
            }
            k += r;
            if (k <= se && k < 64) blk[k] = (int16_t)(jbit_extend(jbit_recv(jb, s), s) * (1 << al));
            k++;
        }
    } else {
        int bit = 1 << al;
        int k = ss;
        if (*eobrun == 0) {
            for (; k <= se; k++) {
                int rs = jhuff_dec(jb, ac_ht);
                int r = rs >> 4, s = rs & 15;
                int v = 0;
                if (s == 1) v = jbit_next(jb) ? bit : -bit;
                else if (s == 0 && r < 15) {
                    *eobrun = (1 << r) + (r ? jbit_recv(jb, r) : 0);
                    break;
                } else if (s != 0) break;
                while (k <= se) {
                    if (blk[k] != 0) {
                        if (jbit_next(jb) && (blk[k] & bit) == 0)
                            blk[k] = (int16_t)(blk[k] > 0 ? blk[k] + bit : blk[k] - bit);
                    } else {
                        if (r == 0) break;
                        r--;
                    }
                    k++;
                }
                if (v != 0 && k <= se) blk[k] = (int16_t)v;
            }
        }
        if (*eobrun > 0) {
            for (; k <= se; k++) {
                if (blk[k] != 0 && jbit_next(jb) && (blk[k] & bit) == 0)
                    blk[k] = (int16_t)(blk[k] > 0 ? blk[k] + bit : blk[k] - bit);
            }
            (*eobrun)--;
        }
    }
}

static ULONG j_ycc_to_argb(int ncomp, int yy, int cb, int cr, int kk, int adobe_tf) {
    if (ncomp == 1) {
        UBYTE g = clamp_u8(yy);
        return 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g;
    }
    if (ncomp == 4) {
        int r, g, b;
        if (adobe_tf == 2) { /* YCCK */
            int c = yy + ((1436 * (cr - 128)) >> 10);
            int m = yy - ((352 * (cb - 128) + 731 * (cr - 128)) >> 10);
            int yv = yy + ((1815 * (cb - 128)) >> 10);
            r = (255 - clamp_u8(c)) * kk / 255;
            g = (255 - clamp_u8(m)) * kk / 255;
            b = (255 - clamp_u8(yv)) * kk / 255;
        } else {
            r = (yy * kk) / 255;
            g = (cb * kk) / 255;
            b = (cr * kk) / 255;
        }
        return 0xFF000000U | ((ULONG)clamp_u8(r) << 16) | ((ULONG)clamp_u8(g) << 8) | clamp_u8(b);
    }
    cb -= 128; cr -= 128;
    int rr = yy + ((1436 * cr) >> 10);
    int gg = yy - ((352 * cb + 731 * cr) >> 10);
    int bb = yy + ((1815 * cb) >> 10);
    return 0xFF000000U | ((ULONG)clamp_u8(rr) << 16) | ((ULONG)clamp_u8(gg) << 8) | clamp_u8(bb);
}

int dt_decode_jpeg_opts(const UBYTE *d, ULONG len, dt_object_t *out, BOOL allow_default_dht) {
    if (!d || len < 4 || d[0] != 0xFF || d[1] != 0xD8) return -1;
    int32_t qt[4][64]; wb_memset(qt, 0, sizeof(qt));
    jhuff_t dht_dc[4], dht_ac[4]; wb_memset(dht_dc, 0, sizeof(dht_dc)); wb_memset(dht_ac, 0, sizeof(dht_ac));
    ULONG w = 0, h = 0; int ncomp = 0; BOOL progressive = FALSE;
    int dri = 0, adobe_tf = -1;
    jcomp_t comp[4]; wb_memset(comp, 0, sizeof(comp));
    ULONG p = 2; int max_h = 1, max_v = 1, mcu_w = 8, mcu_h = 8, mcus_x = 0, mcus_y = 0;
    BOOL alloc_prog = FALSE;

    while (p + 2 <= len) {
        if (d[p++] != 0xFF) continue;
        while (p < len && d[p] == 0xFF) p++;
        if (p >= len) break;
        UBYTE mk = d[p++];
        if (mk == 0xD9) break;
        if (mk == 0x00 || (mk >= 0xD0 && mk <= 0xD7)) continue;
        if (p + 2 > len) break;
        ULONG mlen = wb_be16(d + p); p += 2;
        if (mlen < 2 || p + mlen - 2 > len) break;
        const UBYTE *seg = d + p; ULONG sl = mlen - 2;
        if (mk == 0xEE && sl >= 12 && wb_memcmp(seg, "Adobe", 5) == 0) {
            adobe_tf = seg[11];
        } else if (mk == 0xDD && sl >= 2) {
            dri = wb_be16(seg);
        } else if (mk == 0xDB) {
            ULONG q = 0;
            while (q + 65 <= sl) {
                int pq = seg[q] >> 4, tid = seg[q] & 3; q++;
                for (int i = 0; i < 64 && q + (pq ? 1U : 0U) < sl; i++) {
                    qt[tid][i] = pq ? (int32_t)wb_be16(seg + q) : (int32_t)seg[q];
                    q += pq ? 2 : 1;
                }
            }
        } else if (mk == 0xC0 || mk == 0xC1 || mk == 0xC2) {
            if (sl < 6) return -1;
            progressive = (mk == 0xC2);
            h = wb_be16(seg + 1); w = wb_be16(seg + 3); ncomp = seg[5];
            if (ncomp > 4) ncomp = 4;
            if (!w || !h || w > 2048 || h > 2048 || ncomp <= 0) return -1;
            max_h = 1; max_v = 1;
            for (int c = 0; c < ncomp && 6 + c * 3 + 3 <= (int)sl; c++) {
                comp[c].id = seg[6 + c * 3];
                comp[c].hs = seg[6 + c * 3 + 1] >> 4;
                comp[c].vs = seg[6 + c * 3 + 1] & 15;
                if (!comp[c].hs) comp[c].hs = 1;
                if (!comp[c].vs) comp[c].vs = 1;
                comp[c].qid = seg[6 + c * 3 + 2] & 3;
                if (comp[c].hs > max_h) max_h = comp[c].hs;
                if (comp[c].vs > max_v) max_v = comp[c].vs;
            }
            mcu_w = max_h * 8; mcu_h = max_v * 8;
            mcus_x = ((int)w + mcu_w - 1) / mcu_w;
            mcus_y = ((int)h + mcu_h - 1) / mcu_h;
        } else if (mk == 0xC4) {
            ULONG q = 0;
            while (q + 17 <= sl) {
                int tc = seg[q] >> 4, th = seg[q] & 3; q++;
                jhuff_t *ht = tc ? &dht_ac[th] : &dht_dc[th];
                UBYTE bits[16]; int tot = 0;
                for (int l = 0; l < 16; l++) { bits[l] = seg[q++]; tot += bits[l]; }
                if (q + (ULONG)tot > sl) break;
                jhuff_build(ht, bits, seg + q, tot);
                q += (ULONG)tot;
            }
        } else if (mk == 0xDA) {
            if (!w || !h || !ncomp || sl < 4) break;
            if (allow_default_dht && !dht_dc[0].valid) {
                jhuff_build(&dht_dc[0], g_mjpeg_dc_l_bits, g_mjpeg_dc_l_vals, 12);
                jhuff_build(&dht_dc[1], g_mjpeg_dc_c_bits, g_mjpeg_dc_c_vals, 12);
                jhuff_build(&dht_ac[0], g_mjpeg_ac_l_bits, g_mjpeg_ac_l_vals, 162);
                jhuff_build(&dht_ac[1], g_mjpeg_ac_c_bits, g_mjpeg_ac_c_vals, 162);
            }
            int ns = seg[0];
            int scan_comp[4];
            for (int s = 0; s < ns && 1 + s * 2 + 2 <= (int)sl; s++) {
                int cid = seg[1 + s * 2];
                scan_comp[s] = 0;
                for (int c = 0; c < ncomp; c++) {
                    if (comp[c].id == cid) {
                        comp[c].dc_id = seg[2 + s * 2] >> 4;
                        comp[c].ac_id = seg[2 + s * 2] & 3;
                        comp[c].prev_dc = 0;
                        scan_comp[s] = c;
                        break;
                    }
                }
            }
            int ss = seg[1 + ns * 2];
            int se = seg[2 + ns * 2];
            int ah = seg[3 + ns * 2] >> 4;
            int al = seg[3 + ns * 2] & 15;
            ULONG sos_off = p + sl;
            jbit_t jb = { d, len, sos_off, 0, 0, FALSE };

            if (!progressive) {
                ULONG ds = (w * h > 1024U * 768U || w > 1024U || h > 1024U) ? 2U : 1U;
                ULONG ow = (w + ds - 1U) / ds, oh = (h + ds - 1U) / ds;
                ULONG *argb = (ULONG *)wb_zalloc((size_t)ow * (size_t)oh * 4U);
                if (!argb) return -1;
                int16_t yblk[4][64], cbblk[4][64], crblk[4][64], kblk[4][64];
                for (int b = 0; b < 4; b++) {
                    for (int i = 0; i < 64; i++) {
                        cbblk[b][i] = 128; crblk[b][i] = 128; kblk[b][i] = 255;
                    }
                }
                int mcu_idx = 0;
                for (int my = 0; my < mcus_y; my++) {
                    for (int mx = 0; mx < mcus_x; mx++) {
                        if (dri > 0 && mcu_idx > 0 && (mcu_idx % dri) == 0) {
                            jbit_consume_rst(&jb);
                            for (int c = 0; c < ncomp; c++) comp[c].prev_dc = 0;
                        }
                        mcu_idx++;
                        for (int c = 0; c < ncomp; c++) {
                            int nb = comp[c].hs * comp[c].vs;
                            for (int bi = 0; bi < nb; bi++) {
                                int32_t coeff[64]; wb_memset(coeff, 0, sizeof(coeff));
                                int t = jhuff_dec(&jb, &dht_dc[comp[c].dc_id & 3]);
                                int diff = jbit_extend(jbit_recv(&jb, t & 15), t & 15);
                                comp[c].prev_dc += diff;
                                coeff[0] = comp[c].prev_dc * qt[comp[c].qid][0];
                                for (int k = 1; k < 64; ) {
                                    int rs = jhuff_dec(&jb, &dht_ac[comp[c].ac_id & 3]);
                                    if (rs == 0x00) break;
                                    if (rs == 0xF0) { k += 16; continue; }
                                    int r = rs >> 4, s = rs & 15;
                                    k += r;
                                    if (k < 64) coeff[g_jzig[k]] = jbit_extend(jbit_recv(&jb, s), s) * qt[comp[c].qid][k];
                                    k++;
                                }
                                int16_t pix[64]; jidct_8x8(coeff, pix);
                                if (c == 0 && bi < 4) wb_memcpy(yblk[bi], pix, sizeof(pix));
                                else if (c == 1 && bi < 4) wb_memcpy(cbblk[bi], pix, sizeof(pix));
                                else if (c == 2 && bi < 4) wb_memcpy(crblk[bi], pix, sizeof(pix));
                                else if (c == 3 && bi < 4) wb_memcpy(kblk[bi], pix, sizeof(pix));
                            }
                        }
                        for (int py = 0; py < mcu_h; py++) {
                            ULONG dy = (ULONG)(my * mcu_h + py); if (dy >= h || (dy % ds) != 0) continue;
                            for (int px = 0; px < mcu_w; px++) {
                                ULONG dx = (ULONG)(mx * mcu_w + px); if (dx >= w || (dx % ds) != 0) continue;
                                int s0x = (px * comp[0].hs) / max_h;
                                int s0y = (py * comp[0].vs) / max_v;
                                int b0 = (s0y >> 3) * comp[0].hs + (s0x >> 3);
                                int yy = yblk[b0 & 3][(s0y & 7) * 8 + (s0x & 7)];
                                int cb = 128, cr = 128, kk = 255;
                                if (ncomp > 1) {
                                    int sx = (px * comp[1].hs) / max_h;
                                    int sy = (py * comp[1].vs) / max_v;
                                    int b1 = (sy >> 3) * comp[1].hs + (sx >> 3);
                                    cb = cbblk[b1 & 3][(sy & 7) * 8 + (sx & 7)];
                                }
                                if (ncomp > 2) {
                                    int sx = (px * comp[2].hs) / max_h;
                                    int sy = (py * comp[2].vs) / max_v;
                                    int b2 = (sy >> 3) * comp[2].hs + (sx >> 3);
                                    cr = crblk[b2 & 3][(sy & 7) * 8 + (sx & 7)];
                                }
                                if (ncomp > 3) {
                                    int sx = (px * comp[3].hs) / max_h;
                                    int sy = (py * comp[3].vs) / max_v;
                                    int b3 = (sy >> 3) * comp[3].hs + (sx >> 3);
                                    kk = kblk[b3 & 3][(sy & 7) * 8 + (sx & 7)];
                                }
                                argb[(dy / ds) * ow + (dx / ds)] = j_ycc_to_argb(
                                    ncomp, yy, cb, cr, kk, adobe_tf);
                            }
                        }
                    }
                }
                out->orig_w = w; out->orig_h = h;
                out->pic_w = ow; out->pic_h = oh; out->pic_argb = argb;
                out->dt_GroupID = GID_PICTURE;
                return 0;
            } else {
                if (!alloc_prog) {
                    for (int c = 0; c < ncomp; c++) {
                        comp[c].bx = mcus_x * comp[c].hs;
                        comp[c].by = mcus_y * comp[c].vs;
                        size_t sz = (size_t)comp[c].bx * (size_t)comp[c].by * 64U * sizeof(int16_t);
                        comp[c].blocks = (int16_t *)wb_zalloc(sz);
                        if (!comp[c].blocks) {
                            for (int k = 0; k < c; k++) wb_free(comp[k].blocks);
                            return -1;
                        }
                    }
                    alloc_prog = TRUE;
                }
                int eobrun = 0, rst_cnt = 0;
                if (ns == 1) {
                    jcomp_t *cp = &comp[scan_comp[0]];
                    int bw = ((int)w * cp->hs + max_h - 1) / max_h;
                    int bh = ((int)h * cp->vs + max_v - 1) / max_v;
                    int bx = (bw + 7) / 8, by = (bh + 7) / 8;
                    for (int y = 0; y < by; y++) {
                        for (int x = 0; x < bx; x++) {
                            if (dri > 0 && rst_cnt > 0 && (rst_cnt % dri) == 0) {
                                jbit_consume_rst(&jb); cp->prev_dc = 0; eobrun = 0;
                            }
                            rst_cnt++;
                            int16_t *blk = cp->blocks + (size_t)(y * cp->bx + x) * 64U;
                            jdecode_prog_block(&jb, blk, &dht_dc[cp->dc_id & 3], &dht_ac[cp->ac_id & 3],
                                               cp, ss, se, ah, al, &eobrun);
                        }
                    }
                } else {
                    for (int my = 0; my < mcus_y; my++) {
                        for (int mx = 0; mx < mcus_x; mx++) {
                            if (dri > 0 && rst_cnt > 0 && (rst_cnt % dri) == 0) {
                                jbit_consume_rst(&jb);
                                for (int s = 0; s < ns; s++) comp[scan_comp[s]].prev_dc = 0;
                                eobrun = 0;
                            }
                            rst_cnt++;
                            for (int s = 0; s < ns; s++) {
                                jcomp_t *cp = &comp[scan_comp[s]];
                                for (int v = 0; v < cp->vs; v++) {
                                    for (int u = 0; u < cp->hs; u++) {
                                        int bx = mx * cp->hs + u, by = my * cp->vs + v;
                                        int16_t *blk = cp->blocks + (size_t)(by * cp->bx + bx) * 64U;
                                        jdecode_prog_block(&jb, blk, &dht_dc[cp->dc_id & 3], &dht_ac[cp->ac_id & 3],
                                                           cp, ss, se, ah, al, &eobrun);
                                    }
                                }
                            }
                        }
                    }
                }
                /* Advance p past scan entropy data to next marker */
                p = jb.pos;
                while (p + 1 < len) {
                    if (d[p] == 0xFF && d[p + 1] != 0x00 && !(d[p + 1] >= 0xD0 && d[p + 1] <= 0xD7) && d[p + 1] != 0xFF)
                        break;
                    p++;
                }
                continue;
            }
        }
        p += sl;
    }

    if (progressive && alloc_prog && w > 0 && h > 0) {
        ULONG ds = (w * h > 1024U * 768U || w > 1024U || h > 1024U) ? 2U : 1U;
        ULONG ow = (w + ds - 1U) / ds, oh = (h + ds - 1U) / ds;
        ULONG *argb = (ULONG *)wb_zalloc((size_t)ow * (size_t)oh * 4U);
        if (!argb) { for (int c = 0; c < ncomp; c++) wb_free(comp[c].blocks); return -1; }
        /* IDCT each component into plane buffer */
        UBYTE *planes[4] = { NULL, NULL, NULL, NULL };
        int pw_c[4], ph_c[4];
        for (int c = 0; c < ncomp; c++) {
            pw_c[c] = comp[c].bx * 8;
            ph_c[c] = comp[c].by * 8;
            planes[c] = (UBYTE *)wb_malloc((size_t)pw_c[c] * (size_t)ph_c[c]);
            if (!planes[c]) {
                for (int k = 0; k < c; k++) wb_free(planes[k]);
                for (int k = 0; k < ncomp; k++) wb_free(comp[k].blocks);
                wb_free(argb);
                return -1;
            }
            for (int by = 0; by < comp[c].by; by++) {
                for (int bx = 0; bx < comp[c].bx; bx++) {
                    int16_t *zz = comp[c].blocks + (size_t)(by * comp[c].bx + bx) * 64U;
                    int32_t coeff[64];
                    for (int k = 0; k < 64; k++) coeff[g_jzig[k]] = (int32_t)zz[k] * qt[comp[c].qid][k];
                    int16_t pix[64]; jidct_8x8(coeff, pix);
                    for (int py = 0; py < 8; py++) {
                        UBYTE *dr = planes[c] + (size_t)(by * 8 + py) * (size_t)pw_c[c] + (size_t)(bx * 8);
                        for (int px = 0; px < 8; px++) dr[px] = (UBYTE)pix[py * 8 + px];
                    }
                }
            }
            wb_free(comp[c].blocks); comp[c].blocks = NULL;
        }
        for (ULONG oy = 0; oy < oh; oy++) {
            ULONG sy = oy * ds; if (sy >= h) sy = h - 1U;
            for (ULONG ox = 0; ox < ow; ox++) {
                ULONG sx = ox * ds; if (sx >= w) sx = w - 1U;
                int yy = planes[0][sy * (ULONG)pw_c[0] + sx];
                int cb = (ncomp > 1) ? planes[1][((sy * (ULONG)comp[1].vs) / (ULONG)max_v) * (ULONG)pw_c[1] + ((sx * (ULONG)comp[1].hs) / (ULONG)max_h)] : 128;
                int cr = (ncomp > 2) ? planes[2][((sy * (ULONG)comp[2].vs) / (ULONG)max_v) * (ULONG)pw_c[2] + ((sx * (ULONG)comp[2].hs) / (ULONG)max_h)] : 128;
                int kk = (ncomp > 3) ? planes[3][((sy * (ULONG)comp[3].vs) / (ULONG)max_v) * (ULONG)pw_c[3] + ((sx * (ULONG)comp[3].hs) / (ULONG)max_h)] : 255;
                argb[oy * ow + ox] = j_ycc_to_argb(ncomp, yy, cb, cr, kk, adobe_tf);
            }
        }
        for (int c = 0; c < ncomp; c++) wb_free(planes[c]);
        out->orig_w = w; out->orig_h = h;
        out->pic_w = ow; out->pic_h = oh; out->pic_argb = argb;
        out->dt_GroupID = GID_PICTURE;
        return 0;
    }
    return -1;
}

int dt_decode_jpeg(const UBYTE *d, ULONG len, dt_object_t *out) {
    return dt_decode_jpeg_opts(d, len, out, TRUE);
}

/* ==================== 5. Clean-Room GIF87a/89a Decoder (LZW, GCE, Animated) ==================== */
static int gif_lzw_decode(const UBYTE *src, ULONG slen, UBYTE min_cs, UBYTE *dst, ULONG dcap) {
    int clear_code = 1 << min_cs, eoi_code = clear_code + 1;
    int code_sz = min_cs + 1, next_code = eoi_code + 1;
    int16_t *prefix = (int16_t *)wb_malloc(4096 * sizeof(int16_t));
    UBYTE *suffix = (UBYTE *)wb_malloc(4096);
    UBYTE *stk = (UBYTE *)wb_malloc(4096);
    if (!prefix || !suffix || !stk) {
        if (prefix) wb_free(prefix);
        if (suffix) wb_free(suffix);
        if (stk) wb_free(stk);
        return -1;
    }
    for (int i = 0; i < clear_code; i++) { prefix[i] = -1; suffix[i] = (UBYTE)i; }
    ULONG bitbuf = 0, sp = 0, op = 0; int bitcnt = 0;
    int old_code = -1; UBYTE first = 0;
    while (op < dcap) {
        while (bitcnt < code_sz && sp < slen) {
            bitbuf |= ((ULONG)src[sp++]) << bitcnt;
            bitcnt += 8;
        }
        if (bitcnt < code_sz) break;
        int code = (int)(bitbuf & ((1U << code_sz) - 1U));
        bitbuf >>= code_sz; bitcnt -= code_sz;
        if (code == clear_code) {
            code_sz = min_cs + 1;
            next_code = eoi_code + 1;
            old_code = -1;
            continue;
        }
        if (code == eoi_code) break;
        int c = code, top = 0;
        if (code >= next_code) {
            if (old_code < 0) break;
            stk[top++] = first;
            c = old_code;
        }
        while (c >= clear_code && top < 4096) {
            stk[top++] = suffix[c];
            c = prefix[c];
        }
        if (c < 0 || c >= clear_code || top >= 4096) break;
        first = suffix[c];
        stk[top++] = first;
        while (top > 0 && op < dcap) dst[op++] = stk[--top];
        if (old_code >= 0 && next_code < 4096) {
            prefix[next_code] = (int16_t)old_code;
            suffix[next_code] = first;
            next_code++;
            if (next_code == (1 << code_sz) && code_sz < 12) code_sz++;
        }
        old_code = code;
    }
    wb_free(prefix); wb_free(suffix); wb_free(stk);
    return (int)op;
}

int dt_decode_gif(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 14 || (wb_memcmp(d, "GIF87a", 6) != 0 && wb_memcmp(d, "GIF89a", 6) != 0)) return -1;
    ULONG sw = wb_le16(d + 6), sh = wb_le16(d + 8);
    UBYTE packed = d[10];
    if (!sw || !sh || sw > 1024 || sh > 1024) return -1;
    ULONG p = 13;
    ULONG gpal[256]; wb_memset(gpal, 0, sizeof(gpal));
    if (packed & 0x80U) {
        int gcnt = 1 << ((packed & 7U) + 1U);
        for (int i = 0; i < gcnt && p + 3 <= len; i++, p += 3)
            gpal[i] = 0xFF000000U | ((ULONG)d[p] << 16) | ((ULONG)d[p+1] << 8) | d[p+2];
    }
    ULONG *canvas = (ULONG *)wb_zalloc((size_t)sw * (size_t)sh * 4U);
    if (!canvas) return -1;
    int trans_idx = -1, disposal = 0, delay_cs = 10, first_delay = 0;
    ULONG used_bytes = 0;

    while (p < len) {
        UBYTE blk = d[p++];
        if (blk == 0x3B) break;
        if (blk == 0x21) {
            if (p >= len) break;
            UBYTE lbl = d[p++];
            if (lbl == 0xF9 && p < len && d[p] >= 4 && p + 5 <= len) {
                UBYTE gp = d[p + 1];
                disposal = (gp >> 2) & 7;
                delay_cs = wb_le16(d + p + 2);
                trans_idx = (gp & 1) ? (int)d[p + 4] : -1;
                if (first_delay == 0 && delay_cs > 0) first_delay = delay_cs;
            }
            while (p < len) {
                UBYTE sb = d[p++];
                if (sb == 0) break;
                p += sb;
            }
        } else if (blk == 0x2C) {
            if (p + 9 > len) break;
            ULONG ix = wb_le16(d + p), iy = wb_le16(d + p + 2);
            ULONG iw = wb_le16(d + p + 4), ih = wb_le16(d + p + 6);
            UBYTE ip = d[p + 8]; p += 9;
            ULONG lpal[256]; wb_memcpy(lpal, gpal, sizeof(gpal));
            if (ip & 0x80U) {
                int lcnt = 1 << ((ip & 7U) + 1U);
                for (int i = 0; i < lcnt && p + 3 <= len; i++, p += 3)
                    lpal[i] = 0xFF000000U | ((ULONG)d[p] << 16) | ((ULONG)d[p+1] << 8) | d[p+2];
            }
            if (p >= len) break;
            UBYTE min_cs = d[p++];
            if (min_cs < 2 || min_cs > 8) break;
            /* Concatenate sub-blocks */
            UBYTE *lzw = NULL; ULONG lsz = 0, lcap = 0;
            while (p < len) {
                UBYTE sb = d[p++];
                if (sb == 0) break;
                if (p + sb > len) break;
                if (lsz + sb > lcap) {
                    ULONG nc = lcap ? lcap * 2U : 1024U;
                    while (nc < lsz + sb) nc *= 2U;
                    UBYTE *nb = (UBYTE *)wb_malloc(nc);
                    if (!nb) break;
                    if (lzw) { wb_memcpy(nb, lzw, lsz); wb_free(lzw); }
                    lzw = nb; lcap = nc;
                }
                wb_memcpy(lzw + lsz, d + p, sb);
                lsz += sb; p += sb;
            }
            ULONG *saved = NULL;
            if (disposal == 3) {
                saved = (ULONG *)wb_malloc((size_t)sw * (size_t)sh * 4U);
                if (saved) wb_memcpy(saved, canvas, (size_t)sw * (size_t)sh * 4U);
            }
            UBYTE *idxbuf = (UBYTE *)wb_zalloc((size_t)iw * (size_t)ih);
            if (lzw && idxbuf) {
                gif_lzw_decode(lzw, lsz, min_cs, idxbuf, iw * ih);
                BOOL interlaced = (ip & 0x40U) != 0;
                static const UBYTE g_s[4] = {0,4,2,1}, g_d[4] = {8,8,4,2};
                ULONG sy = 0;
                if (!interlaced) {
                    for (ULONG y = 0; y < ih; y++) {
                        if (iy + y >= sh) continue;
                        for (ULONG x = 0; x < iw; x++) {
                            if (ix + x >= sw) continue;
                            UBYTE ci = idxbuf[y * iw + x];
                            if ((int)ci != trans_idx) canvas[(iy + y) * sw + (ix + x)] = lpal[ci];
                        }
                    }
                } else {
                    for (int pass = 0; pass < 4; pass++) {
                        for (ULONG dy = g_s[pass]; dy < ih && sy < ih; dy += g_d[pass], sy++) {
                            if (iy + dy >= sh) continue;
                            for (ULONG x = 0; x < iw; x++) {
                                if (ix + x >= sw) continue;
                                UBYTE ci = idxbuf[sy * iw + x];
                                if ((int)ci != trans_idx) canvas[(iy + dy) * sw + (ix + x)] = lpal[ci];
                            }
                        }
                    }
                }
                ULONG *frame = (ULONG *)wb_malloc((size_t)sw * (size_t)sh * 4U);
                if (frame) {
                    wb_memcpy(frame, canvas, (size_t)sw * (size_t)sh * 4U);
                    dt_push_video_frame(out, frame, sw, sh, &used_bytes);
                }
            }
            if (lzw) wb_free(lzw);
            if (idxbuf) wb_free(idxbuf);
            if (disposal == 2) {
                for (ULONG y = 0; y < ih && iy + y < sh; y++)
                    for (ULONG x = 0; x < iw && ix + x < sw; x++)
                        canvas[(iy + y) * sw + (ix + x)] = 0;
            } else if (disposal == 3 && saved) {
                wb_memcpy(canvas, saved, (size_t)sw * (size_t)sh * 4U);
            }
            if (saved) wb_free(saved);
            trans_idx = -1; disposal = 0; delay_cs = 10;
        }
    }
    wb_free(canvas);
    if (out->anim_count == 0) return -1;
    out->orig_w = sw; out->orig_h = sh;
    if (out->anim_count == 1) {
        out->pic_argb = out->anim_frames[0].argb;
        out->pic_w = sw; out->pic_h = sh;
        out->anim_frames[0].argb = NULL;
        out->anim_count = 0;
        out->dt_GroupID = GID_PICTURE;
    } else {
        out->anim_fps = (first_delay > 0) ? (100U / (ULONG)first_delay) : 10U;
        if (!out->anim_fps) out->anim_fps = 1U;
        out->dt_GroupID = GID_ANIMATION;
    }
    return 0;
}

/* ==================== 6. Clean-Room WebP (VP8L Lossless) Decoder ==================== */
typedef struct wbr { const UBYTE *d; ULONG len, pos; uint64_t buf; int cnt; } wbr_t;
static ULONG wbr_bits(wbr_t *r, int n) {
    while (r->cnt < n) {
        uint64_t b = (r->pos < r->len) ? r->d[r->pos++] : 0;
        r->buf |= b << r->cnt;
        r->cnt += 8;
    }
    ULONG v = (n >= 32) ? (ULONG)r->buf : (ULONG)(r->buf & ((1ULL << n) - 1ULL));
    r->buf >>= n; r->cnt -= n;
    return v;
}
typedef struct whuff {
    int max_len;
    int simple_n, simple_sym[2];
    int *cnt, *sym, nsym;
} whuff_t;
static void whuff_free(whuff_t *h) {
    if (h->cnt) wb_free(h->cnt);
    if (h->sym) wb_free(h->sym);
    h->cnt = NULL; h->sym = NULL;
}
static int whuff_build_from_lens(whuff_t *h, const int *lens, int n) {
    wb_memset(h, 0, sizeof(*h));
    int ml = 0, nz = 0, last = 0;
    for (int i = 0; i < n; i++) {
        if (lens[i] > 0) { if (lens[i] > ml) ml = lens[i]; nz++; last = i; }
    }
    if (nz == 0) { h->simple_n = 1; h->simple_sym[0] = 0; return 0; }
    if (nz == 1) { h->simple_n = 1; h->simple_sym[0] = last; return 0; }
    if (ml > 15) ml = 15;
    h->max_len = ml; h->nsym = n;
    h->cnt = (int *)wb_zalloc((size_t)(ml + 2) * sizeof(int));
    h->sym = (int *)wb_zalloc((size_t)(nz + 1) * sizeof(int));
    int *offs = (int *)wb_zalloc((size_t)(ml + 2) * sizeof(int));
    if (!h->cnt || !h->sym || !offs) { if (offs) wb_free(offs); whuff_free(h); return -1; }
    for (int i = 0; i < n; i++) if (lens[i] > 0 && lens[i] <= ml) h->cnt[lens[i]]++;
    int sum = 0;
    for (int l = 1; l <= ml; l++) { offs[l] = sum; sum += h->cnt[l]; }
    for (int i = 0; i < n; i++) if (lens[i] > 0 && lens[i] <= ml) h->sym[offs[lens[i]]++] = i;
    wb_free(offs);
    return 0;
}
static int whuff_dec(wbr_t *r, const whuff_t *h) {
    if (h->simple_n == 1) return h->simple_sym[0];
    if (h->simple_n == 2) return h->simple_sym[wbr_bits(r, 1) & 1];
    int code = 0, first = 0, idx = 0;
    for (int l = 1; l <= h->max_len; l++) {
        code = (code << 1) | (int)wbr_bits(r, 1);
        int c = h->cnt[l];
        if (code - c < first) return h->sym[idx + (code - first)];
        idx += c; first = (first + c) << 1;
    }
    return 0;
}
static int whuff_read(wbr_t *r, whuff_t *h, int alphabet_sz) {
    wb_memset(h, 0, sizeof(*h));
    if (wbr_bits(r, 1)) { /* simple code */
        int n = (int)wbr_bits(r, 1) + 1;
        int is_first_8 = (int)wbr_bits(r, 1);
        h->simple_n = n;
        h->simple_sym[0] = (int)wbr_bits(r, is_first_8 ? 8 : 1);
        if (n == 2) h->simple_sym[1] = (int)wbr_bits(r, 8);
        return 0;
    }
    static const int cl_ord[19] = {17,18,0,1,2,3,4,5,16,6,7,8,9,10,11,12,13,14,15};
    int ncl = (int)wbr_bits(r, 4) + 4;
    int cl_lens[19]; wb_memset(cl_lens, 0, sizeof(cl_lens));
    for (int i = 0; i < ncl; i++) cl_lens[cl_ord[i]] = (int)wbr_bits(r, 3);
    whuff_t clh; whuff_build_from_lens(&clh, cl_lens, 19);
    int max_sym = alphabet_sz;
    if (wbr_bits(r, 1)) {
        int nb = 2 + 2 * (int)wbr_bits(r, 3);
        max_sym = 2 + (int)wbr_bits(r, nb);
        if (max_sym > alphabet_sz) max_sym = alphabet_sz;
    }
    int *lens = (int *)wb_zalloc((size_t)alphabet_sz * sizeof(int));
    if (!lens) { whuff_free(&clh); return -1; }
    int prev = 8, sym = 0;
    while (sym < alphabet_sz && max_sym > 0) {
        int code = whuff_dec(r, &clh);
        max_sym--;
        if (code < 16) { lens[sym++] = code; if (code != 0) prev = code; }
        else if (code == 16) {
            int rep = (int)wbr_bits(r, 2) + 3;
            while (rep-- && sym < alphabet_sz) lens[sym++] = prev;
        } else if (code == 17) {
            int rep = (int)wbr_bits(r, 3) + 3;
            while (rep-- && sym < alphabet_sz) lens[sym++] = 0;
        } else {
            int rep = (int)wbr_bits(r, 7) + 11;
            while (rep-- && sym < alphabet_sz) lens[sym++] = 0;
        }
    }
    whuff_free(&clh);
    int rc = whuff_build_from_lens(h, lens, alphabet_sz);
    wb_free(lens);
    return rc;
}

static int vp8l_prefix_val(wbr_t *r, int code) {
    if (code < 4) return code + 1;
    int extra = (code - 2) >> 1;
    int off = (2 + (code & 1)) << extra;
    return off + (int)wbr_bits(r, extra) + 1;
}

static int vp8l_decode_image(wbr_t *r, ULONG w, ULONG h, BOOL top_level, ULONG *out_px);

typedef struct vp8l_tf {
    int type, bits;
    ULONG w, h;
    ULONG *data;
} vp8l_tf_t;

static int vp8l_decode_image(wbr_t *r, ULONG w, ULONG h, BOOL top_level, ULONG *out_px) {
    vp8l_tf_t tfs[4]; int ntf = 0; wb_memset(tfs, 0, sizeof(tfs));
    ULONG cur_w = w;
    while (top_level && wbr_bits(r, 1)) {
        if (ntf >= 4) break;
        vp8l_tf_t *t = &tfs[ntf++];
        t->type = (int)wbr_bits(r, 2);
        if (t->type == 0 || t->type == 1) {
            t->bits = (int)wbr_bits(r, 3) + 2;
            t->w = (cur_w + (1U << t->bits) - 1U) >> t->bits;
            t->h = (h + (1U << t->bits) - 1U) >> t->bits;
            t->data = (ULONG *)wb_zalloc((size_t)t->w * (size_t)t->h * 4U);
            if (!t->data || vp8l_decode_image(r, t->w, t->h, FALSE, t->data) != 0) goto fail;
        } else if (t->type == 3) {
            ULONG ncol = wbr_bits(r, 8) + 1U;
            t->w = ncol; t->h = 1;
            t->data = (ULONG *)wb_zalloc((size_t)ncol * 4U);
            if (!t->data || vp8l_decode_image(r, ncol, 1, FALSE, t->data) != 0) goto fail;
            for (ULONG i = 1; i < ncol; i++) {
                ULONG p = t->data[i - 1], c = t->data[i];
                ULONG a = ((p >> 24) + (c >> 24)) & 255U;
                ULONG rr = (((p >> 16) & 255U) + ((c >> 16) & 255U)) & 255U;
                ULONG gg = (((p >> 8) & 255U) + ((c >> 8) & 255U)) & 255U;
                ULONG bb = ((p & 255U) + (c & 255U)) & 255U;
                t->data[i] = (a << 24) | (rr << 16) | (gg << 8) | bb;
            }
            t->bits = (ncol <= 2) ? 3 : (ncol <= 4) ? 2 : (ncol <= 16) ? 1 : 0;
            cur_w = (cur_w + (1U << t->bits) - 1U) >> t->bits;
        }
    }
    int cc_bits = 0; ULONG *cc = NULL;
    if (wbr_bits(r, 1)) {
        cc_bits = (int)wbr_bits(r, 4);
        if (cc_bits >= 1 && cc_bits <= 11) cc = (ULONG *)wb_zalloc((size_t)(1U << cc_bits) * 4U);
    }
    int hbits = 0, nhuff = 1; ULONG hbw = 1; ULONG *hmap = NULL;
    if (top_level && wbr_bits(r, 1)) {
        hbits = (int)wbr_bits(r, 3) + 2;
        hbw = (cur_w + (1U << hbits) - 1U) >> hbits;
        ULONG hbh = (h + (1U << hbits) - 1U) >> hbits;
        hmap = (ULONG *)wb_zalloc((size_t)hbw * (size_t)hbh * 4U);
        if (!hmap || vp8l_decode_image(r, hbw, hbh, FALSE, hmap) != 0) { if (cc) wb_free(cc); if (hmap) wb_free(hmap); goto fail; }
        for (ULONG i = 0; i < hbw * hbh; i++) {
            int g = (int)((hmap[i] >> 8) & 0xFFFFU);
            hmap[i] = (ULONG)g;
            if (g + 1 > nhuff) nhuff = g + 1;
        }
    }
    whuff_t *ht = (whuff_t *)wb_zalloc((size_t)nhuff * 5U * sizeof(whuff_t));
    if (!ht) { if (cc) wb_free(cc); if (hmap) wb_free(hmap); goto fail; }
    int g_sz = 256 + 24 + (cc_bits ? (1 << cc_bits) : 0);
    for (int i = 0; i < nhuff; i++) {
        whuff_read(r, &ht[i * 5 + 0], g_sz);
        whuff_read(r, &ht[i * 5 + 1], 256);
        whuff_read(r, &ht[i * 5 + 2], 256);
        whuff_read(r, &ht[i * 5 + 3], 256);
        whuff_read(r, &ht[i * 5 + 4], 40);
    }
    static const int8_t dmap[120][2] = {
        {0,1},{1,0},{1,1},{-1,1},{0,2},{2,0},{1,2},{-1,2},{2,1},{-2,1},{2,2},{-2,2},{0,3},{3,0},{1,3},{-1,3},
        {3,1},{-3,1},{2,3},{-2,3},{3,2},{-3,2},{0,4},{4,0},{1,4},{-1,4},{4,1},{-4,1},{3,3},{-3,3},{2,4},{-2,4},
        {4,2},{-4,2},{0,5},{3,4},{-3,4},{4,3},{-4,3},{5,0},{1,5},{-1,5},{5,1},{-5,1},{2,5},{-2,5},{5,2},{-5,2},
        {4,4},{-4,4},{3,5},{-3,5},{5,3},{-5,3},{0,6},{6,0},{1,6},{-1,6},{6,1},{-6,1},{2,6},{-2,6},{6,2},{-6,2},
        {4,5},{-4,5},{5,4},{-5,4},{3,6},{-3,6},{6,3},{-6,3},{0,7},{7,0},{1,7},{-1,7},{5,5},{-5,5},{7,1},{-7,1},
        {4,6},{-4,6},{6,4},{-6,4},{2,7},{-2,7},{7,2},{-7,2},{3,7},{-3,7},{7,3},{-7,3},{5,6},{-5,6},{6,5},{-6,5},
        {8,0},{4,7},{-4,7},{7,4},{-7,4},{8,1},{8,2},{6,6},{-6,6},{8,3},{5,7},{-5,7},{7,5},{-7,5},{8,4},{6,7},
        {-6,7},{7,6},{-7,6},{8,5},{7,7},{-7,7},{8,6},{8,7}
    };
    ULONG total = cur_w * h;
    ULONG *pxbuf = (cur_w == w) ? out_px : (ULONG *)wb_zalloc((size_t)total * 4U);
    if (!pxbuf) goto fail_h;
    for (ULONG pos = 0; pos < total; ) {
        int gi = 0;
        if (hmap) {
            ULONG x = pos % cur_w, y = pos / cur_w;
            gi = (int)hmap[(y >> hbits) * hbw + (x >> hbits)];
        }
        const whuff_t *hg = &ht[gi * 5];
        int gsym = whuff_dec(r, &hg[0]);
        if (gsym < 256) {
            int rsym = whuff_dec(r, &hg[1]);
            int bsym = whuff_dec(r, &hg[2]);
            int asym = whuff_dec(r, &hg[3]);
            ULONG argb = ((ULONG)asym << 24) | ((ULONG)rsym << 16) | ((ULONG)gsym << 8) | (ULONG)bsym;
            pxbuf[pos++] = argb;
            if (cc) cc[(0x1FE35A7BU * argb) >> (32 - cc_bits)] = argb;
        } else if (gsym < 256 + 24) {
            int mlen = vp8l_prefix_val(r, gsym - 256);
            int dcode = whuff_dec(r, &hg[4]);
            int dc = vp8l_prefix_val(r, dcode);
            ULONG dist = 1;
            if (dc <= 120) {
                int dd = dmap[dc - 1][1] * (int)cur_w + dmap[dc - 1][0];
                dist = (dd < 1) ? 1U : (ULONG)dd;
            } else dist = (ULONG)(dc - 120);
            for (int k = 0; k < mlen && pos < total; k++) {
                ULONG argb = (dist <= pos) ? pxbuf[pos - dist] : 0;
                pxbuf[pos++] = argb;
                if (cc) cc[(0x1FE35A7BU * argb) >> (32 - cc_bits)] = argb;
            }
        } else if (cc) {
            ULONG argb = cc[(gsym - 280) & ((1U << cc_bits) - 1U)];
            pxbuf[pos++] = argb;
        } else { pos++; }
    }
    for (int i = 0; i < nhuff * 5; i++) whuff_free(&ht[i]);
    wb_free(ht);
    if (cc) wb_free(cc);
    if (hmap) wb_free(hmap);

    /* Apply inverse transforms in reverse order */
    for (int i = ntf - 1; i >= 0; i--) {
        vp8l_tf_t *t = &tfs[i];
        if (t->type == 2) { /* SubtractGreen */
            for (ULONG k = 0; k < cur_w * h; k++) {
                ULONG c = pxbuf[k], g = (c >> 8) & 255U;
                ULONG rr = (((c >> 16) & 255U) + g) & 255U;
                ULONG bb = ((c & 255U) + g) & 255U;
                pxbuf[k] = (c & 0xFF00FF00U) | (rr << 16) | bb;
            }
        } else if (t->type == 1) { /* CrossColor */
            for (ULONG y = 0; y < h; y++) {
                for (ULONG x = 0; x < cur_w; x++) {
                    ULONG m = t->data[(y >> t->bits) * t->w + (x >> t->bits)];
                    int g2r = (int)(int8_t)(m & 255U), g2b = (int)(int8_t)((m >> 8) & 255U), r2b = (int)(int8_t)((m >> 16) & 255U);
                    ULONG c = pxbuf[y * cur_w + x];
                    int rr = (int)((c >> 16) & 255U), gg = (int)((c >> 8) & 255U), bb = (int)(c & 255U);
                    rr = (rr + ((g2r * (int)(int8_t)gg) >> 5)) & 255;
                    bb = (bb + ((g2b * (int)(int8_t)gg) >> 5) + ((r2b * (int)(int8_t)rr) >> 5)) & 255;
                    pxbuf[y * cur_w + x] = (c & 0xFF00FF00U) | ((ULONG)rr << 16) | (ULONG)bb;
                }
            }
        } else if (t->type == 0) { /* Predictor */
            for (ULONG y = 0; y < h; y++) {
                for (ULONG x = 0; x < cur_w; x++) {
                    ULONG pred = 0xFF000000U;
                    if (x == 0 && y == 0) pred = 0xFF000000U;
                    else if (y == 0) pred = pxbuf[x - 1];
                    else if (x == 0) pred = pxbuf[(y - 1) * cur_w];
                    else {
                        int pm = (int)((t->data[(y >> t->bits) * t->w + (x >> t->bits)] >> 8) & 15U);
                        ULONG L = pxbuf[y * cur_w + x - 1], T = pxbuf[(y - 1) * cur_w + x];
                        ULONG TL = pxbuf[(y - 1) * cur_w + x - 1];
                        ULONG TR = (x + 1 < cur_w) ? pxbuf[(y - 1) * cur_w + x + 1] : pxbuf[y * cur_w];
                        if (pm == 1) pred = L;
                        else if (pm == 2) pred = T;
                        else if (pm == 3) pred = TR;
                        else if (pm == 4) pred = TL;
                        else if (pm == 5 || pm == 6 || pm == 7 || pm == 8 || pm == 9 || pm == 10 || pm == 11 || pm == 12 || pm == 13) {
                            ULONG res = 0;
                            for (int sh = 0; sh <= 24; sh += 8) {
                                int a = (int)((L >> sh) & 255U), b = (int)((T >> sh) & 255U);
                                int c = (int)((TL >> sh) & 255U), dd = (int)((TR >> sh) & 255U), v = a;
                                if (pm == 5) v = (((a + dd) >> 1) + b) >> 1;
                                else if (pm == 6) v = (a + c) >> 1;
                                else if (pm == 7) v = (a + b) >> 1;
                                else if (pm == 8) v = (c + b) >> 1;
                                else if (pm == 9) v = (b + dd) >> 1;
                                else if (pm == 10) v = (((a + c) >> 1) + ((b + dd) >> 1)) >> 1;
                                else if (pm == 11) {
                                    int pa = b - c; if (pa < 0) pa = -pa;
                                    int pb = a - c; if (pb < 0) pb = -pb;
                                    v = (pa <= pb) ? a : b;
                                } else if (pm == 12) v = clamp_u8(a + b - c);
                                else { int av = (a + b) >> 1; v = clamp_u8(av + ((av - c) >> 1)); }
                                res |= ((ULONG)(v & 255U)) << sh;
                            }
                            pred = res;
                        }
                    }
                    ULONG c = pxbuf[y * cur_w + x];
                    ULONG out_c = 0;
                    for (int sh = 0; sh <= 24; sh += 8)
                        out_c |= ((((c >> sh) & 255U) + ((pred >> sh) & 255U)) & 255U) << sh;
                    pxbuf[y * cur_w + x] = out_c;
                }
            }
        } else if (t->type == 3) { /* ColorIndexing unpack */
            int bits = t->bits, mask = (1 << (8 >> bits)) - 1;
            int per_px = 1 << bits;
            for (ULONG y = 0; y < h; y++) {
                for (ULONG x = 0; x < w; x++) {
                    ULONG packed_px = pxbuf[y * cur_w + (x >> bits)];
                    ULONG g = (packed_px >> 8) & 255U;
                    ULONG idx = (g >> ((x & (ULONG)(per_px - 1)) * (8U >> bits))) & (ULONG)mask;
                    out_px[y * w + x] = (idx < t->w) ? t->data[idx] : 0;
                }
            }
            if (pxbuf != out_px) wb_free(pxbuf);
            pxbuf = out_px;
            cur_w = w;
        }
        if (t->data) wb_free(t->data);
    }
    if (pxbuf != out_px) { wb_memcpy(out_px, pxbuf, (size_t)w * (size_t)h * 4U); wb_free(pxbuf); }
    return 0;

fail_h:
    for (int i = 0; i < nhuff * 5; i++) whuff_free(&ht[i]);
    wb_free(ht);
    if (cc) wb_free(cc);
    if (hmap) wb_free(hmap);
fail:
    for (int i = 0; i < ntf; i++) if (tfs[i].data) wb_free(tfs[i].data);
    return -1;
}

int dt_decode_webp(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 16 || wb_memcmp(d, "RIFF", 4) != 0 || wb_memcmp(d + 8, "WEBP", 4) != 0) return -1;
    ULONG p = 12;
    while (p + 8 <= len) {
        ULONG csz = wb_le32(d + p + 4);
        if (p + 8 + csz > len) break;
        if (wb_memcmp(d + p, "VP8L", 4) == 0 && csz >= 5 && d[p + 8] == 0x2F) {
            wbr_t br = { d + p + 9, csz - 1, 0, 0, 0 };
            ULONG bits = wbr_bits(&br, 32);
            ULONG w = (bits & 0x3FFFU) + 1U;
            ULONG h = ((bits >> 14) & 0x3FFFU) + 1U;
            /* alpha_is_used = (bits >> 28) & 1; version = (bits >> 29) & 7 */
            if (!w || !h || w > 1024 || h > 1024) return -1;
            ULONG *px = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
            if (!px) return -1;
            if (vp8l_decode_image(&br, w, h, TRUE, px) != 0) { wb_free(px); return -1; }
            out->orig_w = w; out->orig_h = h;
            out->pic_w = w; out->pic_h = h; out->pic_argb = px;
            out->dt_GroupID = GID_PICTURE;
            return 0;
        }
        p += 8 + csz + (csz & 1);
    }
    return -1;
}

/* ==================== 7. TGA / PNM / QOI / ICO Picture Decoders ==================== */
static ULONG tga_read_px(const UBYTE *s, int bpp, const UBYTE *cmap, int cmap_len, int cmap_bpp) {
    if (bpp == 32) return ((ULONG)s[3] << 24) | ((ULONG)s[2] << 16) | ((ULONG)s[1] << 8) | s[0];
    if (bpp == 24) return 0xFF000000U | ((ULONG)s[2] << 16) | ((ULONG)s[1] << 8) | s[0];
    if (bpp == 16 || bpp == 15) {
        UWORD v = wb_le16(s);
        ULONG r = ((v >> 10) & 31U) * 255U / 31U, g = ((v >> 5) & 31U) * 255U / 31U, b = (v & 31U) * 255U / 31U;
        return 0xFF000000U | (r << 16) | (g << 8) | b;
    }
    if (cmap && s[0] < cmap_len) {
        int cb = cmap_bpp / 8;
        const UBYTE *cp = cmap + s[0] * cb;
        if (cb == 4) return ((ULONG)cp[3] << 24) | ((ULONG)cp[2] << 16) | ((ULONG)cp[1] << 8) | cp[0];
        if (cb == 3) return 0xFF000000U | ((ULONG)cp[2] << 16) | ((ULONG)cp[1] << 8) | cp[0];
    }
    ULONG v = s[0];
    return 0xFF000000U | (v << 16) | (v << 8) | v;
}

int dt_decode_tga(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 18) return -1;
    UBYTE id_len = d[0], cmap_type = d[1], img_type = d[2];
    UWORD cmap_len = wb_le16(d + 5); UBYTE cmap_bpp = d[7];
    UWORD w = wb_le16(d + 12), h = wb_le16(d + 14);
    UBYTE bpp = d[16], desc = d[17];
    if (img_type != 1 && img_type != 2 && img_type != 3 && img_type != 9 && img_type != 10 && img_type != 11) return -1;
    if (!w || !h || w > 1024 || h > 1024 || (bpp != 8 && bpp != 15 && bpp != 16 && bpp != 24 && bpp != 32)) return -1;
    ULONG p = 18U + id_len;
    const UBYTE *cmap = NULL;
    if (cmap_type == 1) {
        ULONG csz = (ULONG)cmap_len * (ULONG)(cmap_bpp / 8);
        if (p + csz > len) return -1;
        cmap = d + p; p += csz;
    }
    ULONG *argb = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!argb) return -1;
    int bypp = (bpp + 7) / 8;
    BOOL rle = (img_type >= 9);
    BOOL top_down = (desc & 0x20U) != 0;
    ULONG total = (ULONG)w * (ULONG)h, i = 0;
    while (i < total && p < len) {
        if (!rle) {
            if (p + (ULONG)bypp > len) break;
            ULONG y = i / w, x = i % w;
            ULONG dy = top_down ? y : (h - 1U - y);
            argb[dy * w + x] = tga_read_px(d + p, bpp, cmap, cmap_len, cmap_bpp);
            p += (ULONG)bypp; i++;
        } else {
            UBYTE pkt = d[p++];
            ULONG cnt = (ULONG)(pkt & 0x7FU) + 1U;
            if (pkt & 0x80U) {
                if (p + (ULONG)bypp > len) break;
                ULONG c = tga_read_px(d + p, bpp, cmap, cmap_len, cmap_bpp);
                p += (ULONG)bypp;
                while (cnt-- && i < total) {
                    ULONG y = i / w, x = i % w, dy = top_down ? y : (h - 1U - y);
                    argb[dy * w + x] = c; i++;
                }
            } else {
                while (cnt-- && i < total && p + (ULONG)bypp <= len) {
                    ULONG y = i / w, x = i % w, dy = top_down ? y : (h - 1U - y);
                    argb[dy * w + x] = tga_read_px(d + p, bpp, cmap, cmap_len, cmap_bpp);
                    p += (ULONG)bypp; i++;
                }
            }
        }
    }
    out->pic_w = w; out->pic_h = h; out->pic_argb = argb;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

static int pnm_next_int(const UBYTE *d, ULONG len, ULONG *pos) {
    while (*pos < len) {
        UBYTE c = d[*pos];
        if (c == '#') { while (*pos < len && d[*pos] != '\n') (*pos)++; continue; }
        if (c > ' ') break;
        (*pos)++;
    }
    if (*pos >= len) return -1;
    int v = 0;
    while (*pos < len && d[*pos] >= '0' && d[*pos] <= '9') {
        v = v * 10 + (int)(d[*pos] - '0');
        (*pos)++;
    }
    return v;
}

int dt_decode_pnm(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 7 || d[0] != 'P' || d[1] < '1' || d[1] > '6' || (d[2] != ' ' && d[2] != '\t' && d[2] != '\r' && d[2] != '\n')) return -1;
    int fmt = d[1] - '0';
    ULONG p = 2;
    int w = pnm_next_int(d, len, &p), h = pnm_next_int(d, len, &p);
    int maxv = (fmt == 1 || fmt == 4) ? 1 : pnm_next_int(d, len, &p);
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024 || maxv <= 0) return -1;
    if (fmt >= 4 && p < len) p++;
    ULONG *argb = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!argb) return -1;
    if (fmt == 6) {
        for (int i = 0; i < w * h && p + 3 <= len; i++, p += 3)
            argb[i] = 0xFF000000U | (((ULONG)d[p] * 255U / (ULONG)maxv) << 16) | (((ULONG)d[p+1] * 255U / (ULONG)maxv) << 8) | ((ULONG)d[p+2] * 255U / (ULONG)maxv);
    } else if (fmt == 5) {
        for (int i = 0; i < w * h && p < len; i++, p++) {
            ULONG v = (ULONG)d[p] * 255U / (ULONG)maxv;
            argb[i] = 0xFF000000U | (v << 16) | (v << 8) | v;
        }
    } else if (fmt == 4) {
        ULONG rb = ((ULONG)w + 7U) / 8U;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                ULONG idx = p + (ULONG)y * rb + (ULONG)(x >> 3);
                int bit = (idx < len) ? ((d[idx] >> (7 - (x & 7))) & 1) : 0;
                argb[y * w + x] = bit ? 0xFF000000U : 0xFFFFFFFFU;
            }
    } else if (fmt == 3) {
        for (int i = 0; i < w * h; i++) {
            int r = pnm_next_int(d, len, &p), g = pnm_next_int(d, len, &p), b = pnm_next_int(d, len, &p);
            if (r < 0 || g < 0 || b < 0) break;
            argb[i] = 0xFF000000U | (((ULONG)r * 255U / (ULONG)maxv) << 16) | (((ULONG)g * 255U / (ULONG)maxv) << 8) | ((ULONG)b * 255U / (ULONG)maxv);
        }
    } else if (fmt == 2) {
        for (int i = 0; i < w * h; i++) {
            int v = pnm_next_int(d, len, &p); if (v < 0) break;
            ULONG g = (ULONG)v * 255U / (ULONG)maxv;
            argb[i] = 0xFF000000U | (g << 16) | (g << 8) | g;
        }
    } else {
        for (int i = 0; i < w * h; i++) {
            int v = pnm_next_int(d, len, &p); if (v < 0) break;
            argb[i] = v ? 0xFF000000U : 0xFFFFFFFFU;
        }
    }
    out->pic_w = (ULONG)w; out->pic_h = (ULONG)h; out->pic_argb = argb;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

int dt_decode_qoi(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 22 || wb_memcmp(d, "qoif", 4) != 0) return -1;
    ULONG w = wb_be32(d + 4), h = wb_be32(d + 8);
    if (!w || !h || w > 1024 || h > 1024) return -1;
    ULONG *argb = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!argb) return -1;
    UBYTE idx[64][4]; wb_memset(idx, 0, sizeof(idx));
    UBYTE r = 0, g = 0, b = 0, a = 255;
    ULONG p = 14, total = w * h; int run = 0;
    for (ULONG i = 0; i < total; i++) {
        if (run > 0) run--;
        else if (p < len - 8) {
            UBYTE b1 = d[p++];
            if (b1 == 0xFE && p + 3 <= len) { r = d[p++]; g = d[p++]; b = d[p++]; }
            else if (b1 == 0xFF && p + 4 <= len) { r = d[p++]; g = d[p++]; b = d[p++]; a = d[p++]; }
            else if ((b1 & 0xC0U) == 0x00) { r = idx[b1][0]; g = idx[b1][1]; b = idx[b1][2]; a = idx[b1][3]; }
            else if ((b1 & 0xC0U) == 0x40) {
                r = (UBYTE)(r + ((b1 >> 4) & 3) - 2);
                g = (UBYTE)(g + ((b1 >> 2) & 3) - 2);
                b = (UBYTE)(b + (b1 & 3) - 2);
            } else if ((b1 & 0xC0U) == 0x80 && p < len) {
                UBYTE b2 = d[p++];
                int dg = (int)(b1 & 0x3FU) - 32;
                r = (UBYTE)(r + dg - 8 + ((b2 >> 4) & 15));
                g = (UBYTE)(g + dg);
                b = (UBYTE)(b + dg - 8 + (b2 & 15));
            } else if ((b1 & 0xC0U) == 0xC0) run = (int)(b1 & 0x3FU);
            int hi = (r * 3 + g * 5 + b * 7 + a * 11) & 63;
            idx[hi][0] = r; idx[hi][1] = g; idx[hi][2] = b; idx[hi][3] = a;
        }
        argb[i] = ((ULONG)a << 24) | ((ULONG)r << 16) | ((ULONG)g << 8) | b;
    }
    out->pic_w = w; out->pic_h = h; out->pic_argb = argb;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

int dt_decode_ico(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 22 || wb_le16(d) != 0 || wb_le16(d + 2) != 1) return -1;
    UWORD cnt = wb_le16(d + 4);
    if (!cnt || 6U + (ULONG)cnt * 16U > len) return -1;
    int best = -1; ULONG best_sz = 0;
    for (UWORD i = 0; i < cnt; i++) {
        const UBYTE *e = d + 6 + i * 16;
        ULONG ew = e[0] ? e[0] : 256U, eh = e[1] ? e[1] : 256U;
        ULONG off = wb_le32(e + 12), sz = wb_le32(e + 8);
        if (off + sz <= len && ew * eh > best_sz) { best_sz = ew * eh; best = (int)i; }
    }
    if (best < 0) return -1;
    const UBYTE *e = d + 6 + best * 16;
    ULONG sz = wb_le32(e + 8), off = wb_le32(e + 12);
    if (sz >= 8 && d[off] == 137 && d[off + 1] == 'P') return dt_decode_png(d + off, sz, out);
    if (sz >= 40) {
        ULONG hdr_sz = wb_le32(d + off);
        UWORD bpp = wb_le16(d + off + 14);
        ULONG pal_sz = (bpp <= 8) ? ((1U << bpp) * 4U) : 0U;
        if (hdr_sz + pal_sz <= sz) {
            if (decode_bmp_dib(d + off, hdr_sz + pal_sz, d + off + hdr_sz + pal_sz,
                               sz - hdr_sz - pal_sz, TRUE, &out->pic_w, &out->pic_h, &out->pic_argb) == 0) {
                out->dt_GroupID = GID_PICTURE;
                return 0;
            }
        }
    }
    return -1;
}

/* ==================== 8. Sound Decoders (8SVX, WAV+, AIFF, AU) ==================== */
static int dt_decode_8svx_ex(const UBYTE *d, ULONG len, const iff_shared_props_t *props, dt_object_t *out) {
    if (!d || len < 12 || wb_be32(d) != ID_FORM || wb_be32(d + 8) != ID_8SVX) return -1;
    ULONG p = 12, end = 8 + wb_be32(d + 4); if (end > len) end = len;
    const UBYTE *vhdr = props ? props->vhdr : NULL;
    ULONG vhdr_sz = props ? props->vhdr_sz : 0;
    ULONG chan = (props && props->chan && props->chan_sz >= 4) ? wb_be32(props->chan) : 0;
    LONG  pan  = (props && props->pan  && props->pan_sz  >= 4) ? (LONG)wb_be32(props->pan) : 0;
    const UBYTE *body = NULL; ULONG bsz = 0;
    if (props) iff_apply_shared_meta(out, props);
    while (p + 8 <= end) {
        ULONG cid = wb_be32(d + p), csz = wb_be32(d + p + 4); p += 8;
        if (p + csz > end) break;
        if (cid == ID_VHDR) { vhdr = d + p; vhdr_sz = csz; }
        else if (cid == ID_CHAN && csz >= 4) { chan = wb_be32(d + p); }
        else if (cid == ID_PAN  && csz >= 4) { pan  = (LONG)wb_be32(d + p); }
        else if (cid == ID_BODY) { body = d + p; bsz = csz; }
        else iff_apply_meta(out, cid, d + p, csz);
        p += csz; if (csz & 1) p++;
    }
    if (!body || !bsz) return -1;
    ULONG rate = 8000, oneshot = 0, repeat = 0;
    UBYTE octaves = 1, comp = 0;
    LONG volume = 0x10000L;
    if (vhdr && vhdr_sz >= 16) {
        oneshot = wb_be32(vhdr + 0);
        repeat  = wb_be32(vhdr + 4);
        rate    = wb_be16(vhdr + 12);
        octaves = vhdr[14] ? vhdr[14] : 1;
        comp    = vhdr[15];
        if (vhdr_sz >= 20) volume = (LONG)wb_be32(vhdr + 16);
    }
    out->iff_oneshot = oneshot;
    out->iff_repeat  = repeat;
    out->iff_octaves = octaves;
    out->iff_volume  = volume;
    out->iff_chan    = chan;
    out->iff_pan     = pan;
    out->pcm_rate = rate ? rate : 8000;
    out->pcm_bits = 8;

    static const int8_t fib[16] = {-34,-21,-13,-8,-5,-3,-2,-1,0,1,2,3,5,8,13,21};
    UBYTE *dec = NULL;
    ULONG dlen = 0;
    if (comp == cmpFibDelta) {
        if (bsz < 2) return -1;
        dlen = (bsz - 2U) * 2U;
        if (dlen > DT_AUDIO_MAX_FRAMES * 2U) dlen = DT_AUDIO_MAX_FRAMES * 2U;
        if (dlen == 0) return -1;
        dec = (UBYTE *)wb_malloc(dlen);
        if (!dec) return -1;
        int8_t v = (int8_t)body[1]; ULONG o = 0;
        for (ULONG i = 2; i < bsz && o + 1 < dlen; i++) {
            v = (int8_t)(v + fib[body[i] >> 4]);  dec[o++] = (UBYTE)(v + 128);
            v = (int8_t)(v + fib[body[i] & 15]);  dec[o++] = (UBYTE)(v + 128);
        }
        dlen = o;
    } else {
        dlen = bsz;
        if (dlen > DT_AUDIO_MAX_FRAMES * 2U) dlen = DT_AUDIO_MAX_FRAMES * 2U;
        dec = (UBYTE *)wb_malloc(dlen);
        if (!dec) return -1;
        for (ULONG i = 0; i < dlen; i++) dec[i] = (UBYTE)((int8_t)body[i] + 128);
    }

    if (chan == 6U && dlen >= 2U) {
        /* EA IFF 85 8SVX Stereo: first half = left, second half = right */
        ULONG frames = dlen / 2U;
        if (frames > DT_AUDIO_MAX_FRAMES) frames = DT_AUDIO_MAX_FRAMES;
        out->pcm_ch = 2;
        out->pcm_len = frames;
        out->pcm_samples = (UBYTE *)wb_malloc(frames);
        if (!out->pcm_samples) { wb_free(dec); return -1; }
        int16_t *pcm16 = (int16_t *)wb_malloc(frames * 2U * sizeof(int16_t));
        for (ULONG i = 0; i < frames; i++) {
            int l = (int)dec[i] - 128;
            int r = (int)dec[frames + i] - 128;
            out->pcm_samples[i] = (UBYTE)(((l + r) / 2) + 128);
            if (pcm16) {
                pcm16[i * 2]     = (int16_t)(l << 8);
                pcm16[i * 2 + 1] = (int16_t)(r << 8);
            }
        }
        if (pcm16) {
            dt_pcm16_set(out, pcm16, frames, out->pcm_rate, 2, TRUE);
            wb_free(pcm16);
        }
        wb_free(dec);
    } else {
        out->pcm_ch = 1;
        out->pcm_len = dlen;
        out->pcm_samples = dec;
    }
    out->dt_GroupID = GID_SOUND;
    wb_strcpy(out->audio_codec, "8SVX");
    return 0;
}

int dt_decode_8svx(const UBYTE *d, ULONG len, dt_object_t *out) {
    return dt_decode_8svx_ex(d, len, NULL, out);
}

static int16_t ulaw_decode_s16(UBYTE u) {
    u = (UBYTE)~u;
    int t = ((u & 0x0F) << 3) + 0x84;
    t <<= (u & 0x70) >> 4;
    return (int16_t)((u & 0x80) ? (0x84 - t) : (t - 0x84));
}
static int16_t alaw_decode_s16(UBYTE a) {
    a ^= 0x55;
    int t = (a & 0x0F) << 4;
    int seg = (a & 0x70) >> 4;
    if (seg == 0) t += 8;
    else if (seg == 1) t += 0x108;
    else { t += 0x108; t <<= (seg - 1); }
    return (int16_t)((a & 0x80) ? t : -t);
}
static int16_t f32le_to_s16(const UBYTE *p) {
    ULONG u = wb_le32(p);
    int sign = (u >> 31) & 1;
    int exp = (int)((u >> 23) & 0xFFU) - 127;
    int32_t mant = (int32_t)((u & 0x7FFFFFU) | 0x800000U);
    if (exp < -15) return 0;
    if (exp >= 0) return sign ? -32767 : 32767;
    int sh = 8 - exp; /* 23 - 15 - exp */
    int32_t v = mant >> sh;
    return clamp_s16(sign ? -v : v);
}

int dt_decode_wav(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 44 || wb_memcmp(d, "RIFF", 4) != 0 || wb_memcmp(d + 8, "WAVE", 4) != 0) return -1;
    ULONG p = 12, rate = 22050; UWORD fmt = 1, ch = 1, block_align = 1, bits = 8;
    const UBYTE *pcm = NULL; ULONG plen = 0;
    while (p + 8 <= len) {
        ULONG csz = wb_le32(d + p + 4);
        if (wb_memcmp(d + p, "fmt ", 4) == 0 && csz >= 16 && p + 8 + csz <= len) {
            fmt = wb_le16(d + p + 8);
            ch = wb_le16(d + p + 10);
            rate = wb_le32(d + p + 12);
            block_align = wb_le16(d + p + 20);
            bits = wb_le16(d + p + 22);
            if (fmt == 0xFFFE && csz >= 40) fmt = wb_le16(d + p + 32);
        } else if (wb_memcmp(d + p, "data", 4) == 0) {
            pcm = d + p + 8; plen = (p + 8 + csz <= len) ? csz : (len - p - 8);
        }
        p += 8 + csz + (csz & 1);
    }
    if (!pcm || !plen || !ch) return -1;
    if (fmt == 0x0011) {
        if (dt_decode_ima_adpcm_wav(pcm, plen, ch, block_align, rate, out) != 0) return -1;
        out->dt_GroupID = GID_SOUND;
        wb_strcpy(out->audio_codec, "IMA-ADPCM");
        return 0;
    }
    /* Preserve exact 8-bit 1ch path for test_audio_qemu.sh */
    if (fmt == 1 && bits == 8 && ch == 1) {
        out->pcm_samples = (UBYTE *)wb_malloc(plen);
        if (!out->pcm_samples) return -1;
        wb_memcpy(out->pcm_samples, pcm, plen);
        out->pcm_len = plen; out->pcm_rate = rate; out->pcm_bits = 8; out->pcm_ch = 1;
        out->pcm16 = NULL; out->pcm16_frames = 0; out->pcm16_ch = 0;
        out->dt_GroupID = GID_SOUND;
        wb_strcpy(out->audio_codec, "PCM8");
        return 0;
    }
    ULONG bps = (fmt == 6 || fmt == 7) ? 1U : (ULONG)((bits + 7U) / 8U);
    if (!bps) bps = 1;
    ULONG fsz = (ULONG)ch * bps;
    ULONG nframes = plen / fsz;
    if (nframes > DT_AUDIO_MAX_FRAMES) nframes = DT_AUDIO_MAX_FRAMES;
    if (!nframes) return -1;
    UBYTE och = (ch >= 2) ? 2 : 1;
    int16_t *s16 = (int16_t *)wb_malloc((size_t)nframes * (size_t)och * 2U);
    if (!s16) return -1;
    for (ULONG i = 0; i < nframes; i++) {
        for (UBYTE c = 0; c < och; c++) {
            const UBYTE *sp = pcm + i * fsz + (ULONG)c * bps;
            int16_t v = 0;
            if (fmt == 1 && bits == 8) v = (int16_t)(((int)sp[0] - 128) << 8);
            else if (fmt == 1 && bits == 16) v = (int16_t)wb_le16(sp);
            else if (fmt == 1 && bits == 24) v = (int16_t)((int32_t)(((ULONG)sp[2] << 24) | ((ULONG)sp[1] << 16) | ((ULONG)sp[0] << 8)) >> 16);
            else if (fmt == 1 && bits == 32) v = (int16_t)((int32_t)wb_le32(sp) >> 16);
            else if (fmt == 3 && bits == 32) v = f32le_to_s16(sp);
            else if (fmt == 6) v = alaw_decode_s16(sp[0]);
            else if (fmt == 7) v = ulaw_decode_s16(sp[0]);
            s16[i * och + c] = v;
        }
    }
    dt_pcm16_set(out, s16, nframes, rate, och, TRUE);
    wb_free(s16);
    wb_strcpy(out->audio_codec, fmt == 3 ? "FLOAT32" : (fmt == 6 ? "ALAW" : (fmt == 7 ? "ULAW" : "PCM")));
    out->dt_GroupID = GID_SOUND;
    return 0;
}

static ULONG aiff_ext80_to_u32(const UBYTE *p) {
    int exp = (int)(wb_be16(p) & 0x7FFFU) - 16383;
    ULONG hi = wb_be32(p + 2);
    if (exp < 0) return 0;
    if (exp >= 31) return 48000U;
    return hi >> (31 - exp);
}

int dt_decode_aiff(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 12 || wb_be32(d) != ID_FORM) return -1;
    ULONG fid = wb_be32(d + 8);
    if (fid != MAKE_ID('A','I','F','F') && fid != MAKE_ID('A','I','F','C')) return -1;
    ULONG p = 12, end = 8 + wb_be32(d + 4); if (end > len) end = len;
    UWORD ch = 0, bits = 0; ULONG rate = 44100, ssnd_sz = 0; const UBYTE *ssnd = NULL;
    while (p + 8 <= end) {
        ULONG cid = wb_be32(d + p), csz = wb_be32(d + p + 4); p += 8;
        if (p + csz > end) break;
        if (cid == MAKE_ID('C','O','M','M') && csz >= 18) {
            ch = wb_be16(d + p); bits = wb_be16(d + p + 6); rate = aiff_ext80_to_u32(d + p + 8);
        } else if (cid == MAKE_ID('S','S','N','D') && csz >= 8) {
            ULONG off = wb_be32(d + p);
            if (8U + off < csz) { ssnd = d + p + 8U + off; ssnd_sz = csz - 8U - off; }
        }
        p += csz; if (csz & 1) p++;
    }
    if (!ssnd || !ch || !bits) return -1;
    ULONG bps = (ULONG)((bits + 7U) / 8U), fsz = (ULONG)ch * bps;
    ULONG nframes = ssnd_sz / fsz;
    if (nframes > DT_AUDIO_MAX_FRAMES) nframes = DT_AUDIO_MAX_FRAMES;
    if (!nframes) return -1;
    UBYTE och = (ch >= 2) ? 2 : 1;
    int16_t *s16 = (int16_t *)wb_malloc((size_t)nframes * (size_t)och * 2U);
    if (!s16) return -1;
    for (ULONG i = 0; i < nframes; i++) {
        for (UBYTE c = 0; c < och; c++) {
            const UBYTE *sp = ssnd + i * fsz + (ULONG)c * bps;
            int16_t v = 0;
            if (bits == 8) v = (int16_t)((int8_t)sp[0] << 8);
            else if (bits == 16) v = (int16_t)wb_be16(sp);
            else if (bits == 24) v = (int16_t)((int32_t)(((ULONG)sp[0] << 24) | ((ULONG)sp[1] << 16) | ((ULONG)sp[2] << 8)) >> 16);
            s16[i * och + c] = v;
        }
    }
    dt_pcm16_set(out, s16, nframes, rate ? rate : 44100U, och, TRUE);
    wb_free(s16);
    wb_strcpy(out->audio_codec, "AIFF");
    out->dt_GroupID = GID_SOUND;
    return 0;
}

int dt_decode_au(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 24 || wb_memcmp(d, ".snd", 4) != 0) return -1;
    ULONG off = wb_be32(d + 4), dsz = wb_be32(d + 8);
    ULONG enc = wb_be32(d + 12), rate = wb_be32(d + 16), ch = wb_be32(d + 20);
    if (off >= len || !ch) return -1;
    ULONG avail = len - off;
    if (dsz != 0xFFFFFFFFU && dsz < avail) avail = dsz;
    ULONG bps = (enc == 1 || enc == 2 || enc == 27) ? 1U : (enc == 3 ? 2U : (enc == 4 ? 3U : 4U));
    ULONG fsz = ch * bps;
    ULONG nframes = avail / fsz;
    if (nframes > DT_AUDIO_MAX_FRAMES) nframes = DT_AUDIO_MAX_FRAMES;
    if (!nframes) return -1;
    UBYTE och = (ch >= 2) ? 2 : 1;
    int16_t *s16 = (int16_t *)wb_malloc((size_t)nframes * (size_t)och * 2U);
    if (!s16) return -1;
    for (ULONG i = 0; i < nframes; i++) {
        for (UBYTE c = 0; c < och; c++) {
            const UBYTE *sp = d + off + i * fsz + (ULONG)c * bps;
            int16_t v = 0;
            if (enc == 1) v = ulaw_decode_s16(sp[0]);
            else if (enc == 27) v = alaw_decode_s16(sp[0]);
            else if (enc == 2) v = (int16_t)((int8_t)sp[0] << 8);
            else if (enc == 3) v = (int16_t)wb_be16(sp);
            else if (enc == 4) v = (int16_t)((int32_t)(((ULONG)sp[0] << 24) | ((ULONG)sp[1] << 16) | ((ULONG)sp[2] << 8)) >> 16);
            else if (enc == 5) v = (int16_t)((int32_t)wb_be32(sp) >> 16);
            s16[i * och + c] = v;
        }
    }
    dt_pcm16_set(out, s16, nframes, rate ? rate : 8000U, och, TRUE);
    wb_free(s16);
    wb_strcpy(out->audio_codec, "AU");
    out->dt_GroupID = GID_SOUND;
    return 0;
}

/* ==================== 9. IFF ANIM Decoder (Methods 0/1/2/3/5 + ANHD) ==================== */
static void anim_apply_long_delta(UBYTE *planes, ULONG plane_sz, UBYTE nplanes,
                                  const UBYTE *dlta, ULONG dlta_sz) {
    if (dlta_sz < 32) return;
    ULONG np = (nplanes < 8) ? nplanes : 8;
    for (ULONG pl = 0; pl < np; pl++) {
        ULONG off = wb_be32(dlta + pl * 4U);
        if (off == 0 || off >= dlta_sz) continue;
        UBYTE *dst = planes + pl * plane_sz;
        ULONG sp = off, di = 0;
        while (sp + 2 <= dlta_sz) {
            int16_t op = (int16_t)wb_be16(dlta + sp); sp += 2;
            if (op == -1) break; /* 0xFFFF terminator per EA IFF 85 ANIM spec */
            if (op >= 0) {
                di += (ULONG)op * 4U;
                if (sp + 4 > dlta_sz) break;
                if (di + 4 <= plane_sz) wb_memcpy(dst + di, dlta + sp, 4);
                sp += 4; di += 4;
            } else {
                di += (ULONG)(-(op + 2)) * 4U;
                if (sp + 2 > dlta_sz) break;
                UWORD cnt = wb_be16(dlta + sp); sp += 2;
                for (UWORD k = 0; k < cnt && sp + 4 <= dlta_sz; k++) {
                    if (di + 4 <= plane_sz) wb_memcpy(dst + di, dlta + sp, 4);
                    sp += 4; di += 4;
                }
            }
        }
    }
}

static void anim_apply_short_delta(UBYTE *planes, ULONG plane_sz, UBYTE nplanes,
                                   const UBYTE *dlta, ULONG dlta_sz) {
    if (dlta_sz < 32) return;
    ULONG np = (nplanes < 8) ? nplanes : 8;
    for (ULONG pl = 0; pl < np; pl++) {
        ULONG off = wb_be32(dlta + pl * 4U);
        if (off == 0 || off >= dlta_sz) continue;
        UBYTE *dst = planes + pl * plane_sz;
        ULONG sp = off, di = 0;
        while (sp + 2 <= dlta_sz) {
            int16_t op = (int16_t)wb_be16(dlta + sp); sp += 2;
            if (op == -1) break;
            if (op >= 0) {
                di += (ULONG)op * 2U;
                if (sp + 2 > dlta_sz) break;
                if (di + 2 <= plane_sz) wb_memcpy(dst + di, dlta + sp, 2);
                sp += 2; di += 2;
            } else {
                di += (ULONG)(-(op + 2)) * 2U;
                if (sp + 2 > dlta_sz) break;
                UWORD cnt = wb_be16(dlta + sp); sp += 2;
                for (UWORD k = 0; k < cnt && sp + 2 <= dlta_sz; k++) {
                    if (di + 2 <= plane_sz) wb_memcpy(dst + di, dlta + sp, 2);
                    sp += 2; di += 2;
                }
            }
        }
    }
}

static void anim_apply_byte_vert(UBYTE *planes, ULONG row_bytes, UWORD h, UBYTE nplanes,
                                 const UBYTE *dlta, ULONG dlta_sz) {
    if (dlta_sz < 64) return;
    ULONG plane_sz = row_bytes * (ULONG)h;
    ULONG np = (nplanes < 8) ? nplanes : 8;
    for (ULONG pl = 0; pl < np; pl++) {
        ULONG off = wb_be32(dlta + pl * 4U);
        if (off == 0 || off >= dlta_sz) continue;
        UBYTE *pdst = planes + pl * plane_sz;
        ULONG sp = off;
        for (ULONG col = 0; col < row_bytes && sp < dlta_sz; col++) {
            UBYTE op_cnt = dlta[sp++];
            ULONG y = 0;
            for (UBYTE k = 0; k < op_cnt && sp < dlta_sz; k++) {
                UBYTE op = dlta[sp++];
                if (op == 0) {
                    if (sp + 2 > dlta_sz) break;
                    UBYTE cnt = dlta[sp++], val = dlta[sp++];
                    while (cnt-- && y < h) { pdst[y * row_bytes + col] = val; y++; }
                } else if (op & 0x80U) {
                    UBYTE cnt = op & 0x7FU;
                    while (cnt-- && sp < dlta_sz && y < h) { pdst[y * row_bytes + col] = dlta[sp++]; y++; }
                } else {
                    y += op;
                }
            }
        }
    }
}

/* Convert contiguous plane-major buffer to interleaved row-major for ilbm_planar_to_argb */
static ULONG *anim_planes_to_argb(const UBYTE *cplanes, UWORD w, UWORD h, UBYTE nplanes,
                                  ULONG camg, const ULONG pal[256]) {
    ULONG row_bytes = (((ULONG)w + 15U) / 16U) * 2U;
    ULONG plane_sz = row_bytes * (ULONG)h;
    UBYTE *ilv = (UBYTE *)wb_malloc(plane_sz * (ULONG)nplanes);
    if (!ilv) return NULL;
    for (UWORD y = 0; y < h; y++) {
        for (ULONG pl = 0; pl < nplanes; pl++) {
            wb_memcpy(ilv + ((ULONG)y * nplanes + pl) * row_bytes,
                      cplanes + pl * plane_sz + (ULONG)y * row_bytes, row_bytes);
        }
    }
    ULONG *px = ilbm_planar_to_argb(ilv, w, h, nplanes, mskNone, 0, camg, pal);
    wb_free(ilv);
    return px;
}

int dt_decode_anim(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 12 || wb_be32(d) != ID_FORM || wb_be32(d + 8) != ID_ANIM) return -1;
    ULONG p = 12, end = 8 + wb_be32(d + 4); if (end > len) end = len;
    ULONG used = 0, total_jiffies = 0, timed_frames = 0;
    UWORD aw = 0, ah = 0; UBYTE nplanes = 0;
    ULONG row_bytes = 0, plane_sz = 0, frame_sz = 0, camg = 0;
    ULONG pal[256];
    for (int i = 0; i < 256; i++) pal[i] = 0xFF000000U | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i;
    UBYTE *bufs[2] = { NULL, NULL };
    int fidx = 0;

    while (p + 12 <= end && out->anim_count < DT_ANIM_MAX_FRAMES) {
        ULONG cid = wb_be32(d + p), csz = wb_be32(d + p + 4);
        if (cid == ID_FORM && wb_be32(d + p + 8) == ID_ILBM && p + 8 + csz <= end && csz >= 4) {
            const UBYTE *fd = d + p + 12;
            ULONG flen = csz - 4;
            const UBYTE *bmhd = NULL, *cmap = NULL, *body = NULL, *anhd = NULL, *dlta = NULL;
            ULONG bmhd_sz = 0, cmap_sz = 0, body_sz = 0, anhd_sz = 0, dlta_sz = 0;
            ULONG q = 0;
            while (q + 8 <= flen) {
                ULONG scid = wb_be32(fd + q), scsz = wb_be32(fd + q + 4); q += 8;
                if (q + scsz > flen) break;
                if (scid == ID_BMHD) { bmhd = fd + q; bmhd_sz = scsz; }
                else if (scid == ID_CMAP) { cmap = fd + q; cmap_sz = scsz; }
                else if (scid == ID_CAMG && scsz >= 4) { camg = wb_be32(fd + q); }
                else if (scid == ID_BODY) { body = fd + q; body_sz = scsz; }
                else if (scid == ID_ANHD) { anhd = fd + q; anhd_sz = scsz; }
                else if (scid == ID_DLTA) { dlta = fd + q; dlta_sz = scsz; }
                else iff_apply_meta(out, scid, fd + q, scsz);
                q += scsz; if (scsz & 1) q++;
            }
            if (cmap) ilbm_build_palette(cmap, cmap_sz, camg, nplanes ? nplanes : 8, pal);

            if (body && bmhd && bmhd_sz >= 16 && !bufs[0]) {
                /* Initial keyframe FORM ILBM */
                aw = wb_be16(bmhd + 0); ah = wb_be16(bmhd + 2);
                nplanes = bmhd[8];
                UBYTE masking = bmhd[9], comp = bmhd[10];
                if (aw > 0 && ah > 0 && aw <= 1024 && ah <= 1024 && nplanes > 0 && nplanes <= 8) {
                    ilbm_build_palette(cmap, cmap_sz, camg, nplanes, pal);
                    row_bytes = (((ULONG)aw + 15U) / 16U) * 2U;
                    plane_sz = row_bytes * (ULONG)ah;
                    frame_sz = plane_sz * (ULONG)nplanes;
                    ULONG stride_planes = (ULONG)nplanes + (masking == mskHasMask ? 1U : 0U);
                    UBYTE *ilv = (UBYTE *)wb_zalloc(row_bytes * stride_planes * (ULONG)ah);
                    bufs[0] = (UBYTE *)wb_zalloc(frame_sz);
                    bufs[1] = (UBYTE *)wb_zalloc(frame_sz);
                    if (ilv && bufs[0] && bufs[1]) {
                        if (comp == cmpByteRun1) {
                            ULONG sp = 0;
                            for (UWORD y = 0; y < ah && sp < body_sz; y++) {
                                for (ULONG pl = 0; pl < stride_planes && sp < body_sz; pl++) {
                                    ULONG su = 0;
                                    byterun1_decode_adv(body + sp, body_sz - sp,
                                                        ilv + ((ULONG)y * stride_planes + pl) * row_bytes,
                                                        row_bytes, &su);
                                    sp += su;
                                }
                            }
                        } else {
                            ULONG cp = (body_sz < row_bytes * stride_planes * ah) ? body_sz : (row_bytes * stride_planes * ah);
                            wb_memcpy(ilv, body, cp);
                        }
                        for (UWORD y = 0; y < ah; y++) {
                            for (ULONG pl = 0; pl < nplanes; pl++) {
                                wb_memcpy(bufs[0] + pl * plane_sz + (ULONG)y * row_bytes,
                                          ilv + ((ULONG)y * stride_planes + pl) * row_bytes, row_bytes);
                            }
                        }
                        wb_memcpy(bufs[1], bufs[0], frame_sz);
                        ULONG *px = ilbm_planar_to_argb(ilv, aw, ah, nplanes, masking, wb_be16(bmhd + 12), camg, pal);
                        if (px) dt_push_video_frame(out, px, aw, ah, &used);
                        fidx = 1;
                    }
                    if (ilv) wb_free(ilv);
                }
            } else if (bufs[0] && bufs[1] && anhd && anhd_sz >= 20) {
                /* Delta frame (ANHD + DLTA or BODY) */
                UBYTE op = anhd[0];
                ULONG reltime = wb_be32(anhd + 14);
                UBYTE interleave = (anhd_sz >= 19) ? anhd[18] : 0;
                if (reltime > 0 && reltime < 600) { total_jiffies += reltime; timed_frames++; }
                UBYTE *dst = bufs[fidx & 1];
                if (interleave == 1) wb_memcpy(dst, bufs[(fidx - 1) & 1], frame_sz);
                if (op == 0 && body) {
                    ULONG cp = (body_sz < frame_sz) ? body_sz : frame_sz;
                    wb_memcpy(dst, body, cp);
                } else if (op == 1 && (dlta || body)) {
                    const UBYTE *xd = dlta ? dlta : body;
                    ULONG xs = dlta ? dlta_sz : body_sz;
                    ULONG cp = (xs < frame_sz) ? xs : frame_sz;
                    for (ULONG i = 0; i < cp; i++) dst[i] ^= xd[i];
                } else if (op == 2 && dlta) {
                    anim_apply_long_delta(dst, plane_sz, nplanes, dlta, dlta_sz);
                } else if (op == 3 && dlta) {
                    anim_apply_short_delta(dst, plane_sz, nplanes, dlta, dlta_sz);
                } else if (op == 5 && dlta) {
                    anim_apply_byte_vert(dst, row_bytes, ah, nplanes, dlta, dlta_sz);
                }
                ULONG *px = anim_planes_to_argb(dst, aw, ah, nplanes, camg, pal);
                if (px) dt_push_video_frame(out, px, aw, ah, &used);
                fidx++;
            } else if (body && bmhd) {
                /* Full independent ILBM frame */
                ULONG w = 0, h = 0, *px = NULL;
                if (decode_ilbm_form(fd, flen, &w, &h, &px) == 0) {
                    dt_push_video_frame(out, px, w, h, &used);
                }
            }
        }
        p += 8 + csz + (csz & 1);
    }
    if (bufs[0]) wb_free(bufs[0]);
    if (bufs[1]) wb_free(bufs[1]);
    if (out->anim_count == 0) return -1;
    out->orig_w = out->pic_w; out->orig_h = out->pic_h;
    if (timed_frames > 0 && total_jiffies > 0) {
        ULONG avg_j = total_jiffies / timed_frames;
        out->anim_fps = avg_j ? (60U / avg_j) : 12;
        if (out->anim_fps < 1) out->anim_fps = 1;
        if (out->anim_fps > 60) out->anim_fps = 60;
        out->duration_ms = (total_jiffies * 1000U) / 60U;
    } else {
        out->anim_fps = 8;
    }
    out->dt_GroupID = GID_ANIMATION;
    wb_strcpy(out->video_codec, "ANIM");
    return 0;
}

/* ==================== 9b. EA IFF 85 LIST / CAT Container & FORM PREF ==================== */
int dt_decode_pref(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || wb_be32(d) != ID_FORM || wb_be32(d + 8) != ID_PREF) return -1;
    ULONG p = 12, end = 8 + wb_be32(d + 4); if (end > len) end = len;
    char *txt = (char *)wb_malloc(1024);
    if (!txt) return -1;
    int off = wb_snprintf(txt, 1024, "Amiga IFF PREF Settings\n");
    while (p + 8 <= end && off < 940) {
        ULONG cid = wb_be32(d + p), csz = wb_be32(d + p + 4); p += 8;
        if (p + csz > end) break;
        char cs[5]; cs[0] = (char)(cid >> 24); cs[1] = (char)(cid >> 16);
        cs[2] = (char)(cid >> 8); cs[3] = (char)cid; cs[4] = '\0';
        off += wb_snprintf(txt + off, (size_t)(1024 - off), "  Chunk '%s' (%u bytes)\n", cs, (unsigned)csz);
        if (cid == MAKE_ID('P','R','H','D') && csz >= 2) {
            off += wb_snprintf(txt + off, (size_t)(1024 - off), "    Version: %u  Flags: 0x%02X\n",
                               (unsigned)d[p], (unsigned)d[p + 1]);
        }
        iff_apply_meta(out, cid, d + p, csz);
        p += csz; if (csz & 1) p++;
    }
    out->text_buf = txt; out->text_len = (ULONG)wb_strlen(txt);
    out->dt_GroupID = GID_DOCUMENT;
    return 0;
}

static void collect_iff_prop(const UBYTE *pd, ULONG plen, iff_shared_props_t *sp) {
    ULONG q = 0;
    while (q + 8 <= plen) {
        ULONG cid = wb_be32(pd + q), csz = wb_be32(pd + q + 4); q += 8;
        if (q + csz > plen) break;
        if (cid == ID_BMHD) { sp->bmhd = pd + q; sp->bmhd_sz = csz; }
        else if (cid == ID_CMAP) { sp->cmap = pd + q; sp->cmap_sz = csz; }
        else if (cid == ID_CAMG) { sp->camg = pd + q; sp->camg_sz = csz; }
        else if (cid == ID_GRAB) { sp->grab = pd + q; sp->grab_sz = csz; }
        else if (cid == ID_SPRT) { sp->sprt = pd + q; sp->sprt_sz = csz; }
        else if (cid == ID_VHDR) { sp->vhdr = pd + q; sp->vhdr_sz = csz; }
        else if (cid == ID_CHAN) { sp->chan = pd + q; sp->chan_sz = csz; }
        else if (cid == ID_PAN)  { sp->pan  = pd + q; sp->pan_sz  = csz; }
        else if (cid == ID_NAME) { sp->name = pd + q; sp->name_sz = csz; }
        else if (cid == ID_AUTH) { sp->auth = pd + q; sp->auth_sz = csz; }
        else if (cid == ID_COPY) { sp->copy = pd + q; sp->copy_sz = csz; }
        else if (cid == ID_ANNO) { sp->anno = pd + q; sp->anno_sz = csz; }
        else if (cid == ID_FVER) { sp->fver = pd + q; sp->fver_sz = csz; }
        q += csz; if (csz & 1) q++;
    }
}

int dt_decode_iff_container(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    (void)name;
    if (!d || !out || len < 12) return -1;
    ULONG top_id = wb_be32(d);
    if (top_id != ID_LIST && top_id != ID_CAT) return -1;
    ULONG top_sz = wb_be32(d + 4);
    if (top_sz < 4) return -1;
    ULONG end = 8 + top_sz; if (end > len) end = len;
    out->iff_is_container = (top_id == ID_LIST) ? 1 : 2;

    iff_shared_props_t prop_ilbm, prop_8svx;
    wb_memset(&prop_ilbm, 0, sizeof(prop_ilbm));
    wb_memset(&prop_8svx, 0, sizeof(prop_8svx));

    ULONG used = 0;
    ULONG p = 12;
    while (p + 8 <= end) {
        ULONG cid = wb_be32(d + p), csz = wb_be32(d + p + 4);
        if (p + 8 + csz > end) break;
        if (cid == ID_PROP && top_id == ID_LIST && csz >= 4) {
            ULONG ptype = wb_be32(d + p + 8);
            if (ptype == ID_ILBM || ptype == ID_ACBM) collect_iff_prop(d + p + 12, csz - 4, &prop_ilbm);
            else if (ptype == ID_8SVX) collect_iff_prop(d + p + 12, csz - 4, &prop_8svx);
        } else if (cid == ID_FORM && csz >= 4) {
            ULONG ftype = wb_be32(d + p + 8);
            if (ftype == ID_ILBM) {
                ULONG w = 0, h = 0, *px = NULL;
                if (decode_ilbm_form_ex(d + p + 12, csz - 4, &prop_ilbm, out, &w, &h, &px) == 0) {
                    dt_push_video_frame(out, px, w, h, &used);
                }
            } else if (ftype == ID_8SVX && !out->pcm_samples) {
                (void)dt_decode_8svx_ex(d + p, 8 + csz, &prop_8svx, out);
            } else if (ftype == ID_ANIM && out->anim_count == 0) {
                (void)dt_decode_anim(d + p, 8 + csz, out);
            } else if (ftype == ID_FTXT && !out->text_buf) {
                (void)dt_decode_ftxt(d + p, 8 + csz, out);
            } else if (ftype == ID_SMUS && !out->text_buf) {
                (void)dt_decode_smus_dr2d(d + p, 8 + csz, out);
            } else if (ftype == ID_HEAD && !out->text_buf) {
                (void)dt_decode_head(d + p, 8 + csz, out);
            } else if (ftype == ID_WORD && !out->text_buf) {
                (void)dt_decode_word(d + p, 8 + csz, out);
            }
        } else if ((cid == ID_LIST || cid == ID_CAT) && csz >= 4 && !out->pic_argb && !out->pcm_samples && !out->text_buf) {
            (void)dt_decode_iff_container(d + p, 8 + csz, name, out);
        }
        p += 8 + csz + (csz & 1);
    }

    if (out->anim_count > 1) {
        out->dt_GroupID = GID_ANIMATION;
        out->anim_fps = out->anim_fps ? out->anim_fps : 4;
        return 0;
    }
    if (out->anim_count == 1) {
        out->dt_GroupID = GID_PICTURE;
        return 0;
    }
    if (out->pcm_samples || out->text_buf || out->pic_argb) return 0;
    return -1;
}

/* ==================== 10. PDF 1.4 Document / Graphics Decoder ==================== */
int dt_decode_pdf(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 16 || wb_memcmp(d, "%PDF-", 5) != 0) return -1;
    prn_pdf_result_t info;
    ULONG *px = NULL;
    uint32_t pw = 0, ph = 0;
    char *txt = NULL;
    uint32_t tlen = 0;
    if (prn_pdf_decode_preview(d, len, &info, &px, &pw, &ph, &txt, &tlen) != 0) return -1;
    if (px && pw > 0 && ph > 0) {
        out->pic_w = pw; out->pic_h = ph; out->pic_argb = px;
        out->dt_GroupID = GID_PICTURE;
        if (txt) wb_free(txt);
        return 0;
    }
    if (txt) {
        out->text_buf = txt; out->text_len = tlen;
        out->dt_GroupID = GID_TEXT;
        return 0;
    }
    return -1;
}

/* ==================== Public DataTypes API ==================== */
struct DataType *ObtainDataTypeA(ULONG type, APTR handle, const struct TagItem *attrs) {
    (void)type; (void)attrs; datatypes_init();
    const char *nm = (const char *)handle;
    if (!nm) return NULL;
    if (ext_is(nm, ".ilbm") || ext_is(nm, ".iff")) return &g_dts[0];
    if (ext_is(nm, ".png")) return &g_dts[1];
    if (ext_is(nm, ".bmp")) return &g_dts[2];
    if (ext_is(nm, ".jpg") || ext_is(nm, ".jpeg")) return &g_dts[3];
    if (ext_is(nm, ".guide")) return &g_dts[5];
    if (ext_is(nm, ".8svx")) return &g_dts[6];
    if (ext_is(nm, ".wav")) return &g_dts[7];
    if (ext_is(nm, ".anim")) return &g_dts[8];
    if (ext_is(nm, ".pdf")) return &g_dts[9];
    if (ext_is(nm, ".gif")) return &g_dts[10];
    if (ext_is(nm, ".webp")) return &g_dts[11];
    if (ext_is(nm, ".tga")) return &g_dts[12];
    if (ext_is(nm, ".pbm") || ext_is(nm, ".pgm") || ext_is(nm, ".ppm") || ext_is(nm, ".pnm")) return &g_dts[13];
    if (ext_is(nm, ".qoi")) return &g_dts[14];
    if (ext_is(nm, ".ico")) return &g_dts[15];
    if (ext_is(nm, ".mp3")) return &g_dts[16];
    if (ext_is(nm, ".mp2")) return &g_dts[17];
    if (ext_is(nm, ".flac")) return &g_dts[18];
    if (ext_is(nm, ".aiff") || ext_is(nm, ".aif") || ext_is(nm, ".aifc")) return &g_dts[19];
    if (ext_is(nm, ".au") || ext_is(nm, ".snd")) return &g_dts[20];
    if (ext_is(nm, ".avi")) return &g_dts[21];
    if (ext_is(nm, ".mpg") || ext_is(nm, ".mpeg") || ext_is(nm, ".m1v")) return &g_dts[22];
    if (ext_is(nm, ".mp4") || ext_is(nm, ".m4v") || ext_is(nm, ".mov") || ext_is(nm, ".m4a")) return &g_dts[23];
    if (ext_is(nm, ".zip")) return &g_dts[24];
    if (ext_is(nm, ".7z") || ext_is(nm, ".7zip")) return &g_dts[25];
    if (ext_is(nm, ".gz") || ext_is(nm, ".tgz")) return &g_dts[26];
    if (ext_is(nm, ".tar")) return &g_dts[27];
    if (ext_is(nm, ".lha") || ext_is(nm, ".lzh")) return &g_dts[28];
    if (ext_is(nm, ".rar")) return &g_dts[29];
    if (ext_is(nm, ".bz2") || ext_is(nm, ".tbz2")) return &g_dts[30];
    if (ext_is(nm, ".xz") || ext_is(nm, ".txz")) return &g_dts[31];
    if (ext_is(nm, ".lhz")) return &g_dts[32];
    if (ext_is(nm, ".adf")) return &g_dts[33];
    if (ext_is(nm, ".adz")) return &g_dts[34];
    if (ext_is(nm, ".hdf")) return &g_dts[35];
    if (ext_is(nm, ".iso")) return &g_dts[36];
    if (ext_is(nm, ".bin") || ext_is(nm, ".cue")) return &g_dts[37];
    if (ext_is(nm, ".img") || ext_is(nm, ".ima") || ext_is(nm, ".raw")) return &g_dts[38];
    if (ext_is(nm, ".mid") || ext_is(nm, ".midi") || ext_is(nm, ".smf") || ext_is(nm, ".rmi")) return &g_dts[39];
    if (ext_is(nm, ".html") || ext_is(nm, ".htm")) return &g_dts[40];
    if (ext_is(nm, ".css")) return &g_dts[41];
    if (ext_is(nm, ".js") || ext_is(nm, ".mjs") || ext_is(nm, ".cjs")) return &g_dts[42];
    if (ext_is(nm, ".json")) return &g_dts[43];
    if (ext_is(nm, ".xml") || ext_is(nm, ".xhtml") || ext_is(nm, ".rss") || ext_is(nm, ".atom")) return &g_dts[44];
    if (ext_is(nm, ".svg") || ext_is(nm, ".svgz")) return &g_dts[45];
    if (ext_is(nm, ".woff")) return &g_dts[46];
    if (ext_is(nm, ".woff2")) return &g_dts[47];
    if (ext_is(nm, ".ogg") || ext_is(nm, ".oga") || ext_is(nm, ".opus")) return &g_dts[48];
    if (ext_is(nm, ".webm")) return &g_dts[49];
    if (ext_is(nm, ".br")) return &g_dts[50];
    if (ext_is(nm, ".wasm")) return &g_dts[51];
    if (ext_is(nm, ".mht") || ext_is(nm, ".mhtml")) return &g_dts[52];
    if (ext_is(nm, ".md") || ext_is(nm, ".markdown")) return &g_dts[53];
    if (ext_is(nm, ".docx") || ext_is(nm, ".xlsx") || ext_is(nm, ".pptx") || ext_is(nm, ".rtf")) return &g_dts[54];
    if (ext_is(nm, ".sqlite") || ext_is(nm, ".sqlite3") || ext_is(nm, ".db")) return &g_dts[55];
    if (ext_is(nm, ".csv") || ext_is(nm, ".tsv")) return &g_dts[56];
    if (ext_is(nm, ".yaml") || ext_is(nm, ".yml") || ext_is(nm, ".toml")) return &g_dts[57];
    /* Amiga (10) */
    if (ext_is(nm, ".acbm")) return &g_dts[58];
    if (ext_is(nm, ".info")) return &g_dts[59];
    if (ext_is(nm, ".ftxt")) return &g_dts[60];
    if (ext_is(nm, ".mod") || ext_is(nm, ".med") || ext_is(nm, ".s3m") || ext_is(nm, ".xm") || ext_is(nm, ".it")) return &g_dts[61];
    if (ext_is(nm, ".16sv") || ext_is(nm, ".maud")) return &g_dts[62];
    if (ext_is(nm, ".dms")) return &g_dts[63];
    if (ext_is(nm, ".xpk") || ext_is(nm, ".pp") || ext_is(nm, ".pp20")) return &g_dts[64];
    if (ext_is(nm, ".hunk") || ext_is(nm, ".o")) return &g_dts[65];
    if (ext_is(nm, ".font") || ext_is(nm, ".otag")) return &g_dts[66];
    if (ext_is(nm, ".smus") || ext_is(nm, ".dr2d")) return &g_dts[67];
    /* Atari (8) */
    if (ext_is(nm, ".pi1") || ext_is(nm, ".pi2") || ext_is(nm, ".pi3") || ext_is(nm, ".pc1") || ext_is(nm, ".pc2") || ext_is(nm, ".pc3")) return &g_dts[68];
    if (ext_is(nm, ".neo")) return &g_dts[69];
    if (ext_is(nm, ".ximg") || ext_is(nm, ".gem")) return &g_dts[70];
    if (ext_is(nm, ".ym") || ext_is(nm, ".sndh")) return &g_dts[71];
    if (ext_is(nm, ".st") || ext_is(nm, ".msa") || ext_is(nm, ".stx")) return &g_dts[72];
    if (ext_is(nm, ".atr") || ext_is(nm, ".xex")) return &g_dts[73];
    if (ext_is(nm, ".tos") || ext_is(nm, ".ttp") || ext_is(nm, ".acc")) return &g_dts[74];
    if (ext_is(nm, ".arc") || ext_is(nm, ".zoo") || ext_is(nm, ".arj")) return &g_dts[75];
    /* Apple Mac (9) */
    if (ext_is(nm, ".pict") || ext_is(nm, ".pct") || ext_is(nm, ".pic")) return &g_dts[76];
    if (ext_is(nm, ".pntg") || ext_is(nm, ".mac") || ext_is(nm, ".pnt")) return &g_dts[77];
    if (ext_is(nm, ".icns")) return &g_dts[78];
    if (ext_is(nm, ".caf")) return &g_dts[79];
    if (ext_is(nm, ".sit") || ext_is(nm, ".hqx")) return &g_dts[80];
    if (ext_is(nm, ".dmg") || ext_is(nm, ".dc42") || ext_is(nm, ".dsk")) return &g_dts[81];
    if (ext_is(nm, ".dylib") || ext_is(nm, ".macho") || ext_is(nm, ".bundle")) return &g_dts[82];
    if (ext_is(nm, ".plist")) return &g_dts[83];
    if (ext_is(nm, ".rsrc") || ext_is(nm, ".as")) return &g_dts[84];
    /* Commodore (7) */
    if (ext_is(nm, ".koa") || ext_is(nm, ".kla") || ext_is(nm, ".ocp") || ext_is(nm, ".ddl")) return &g_dts[85];
    if (ext_is(nm, ".sid") || ext_is(nm, ".psid") || ext_is(nm, ".rsid")) return &g_dts[86];
    if (ext_is(nm, ".d64") || ext_is(nm, ".d71") || ext_is(nm, ".d81")) return &g_dts[87];
    if (ext_is(nm, ".t64") || ext_is(nm, ".tap")) return &g_dts[88];
    if (ext_is(nm, ".p00") || ext_is(nm, ".crt") || ext_is(nm, ".prg")) return &g_dts[89];
    if (ext_is(nm, ".pet") || ext_is(nm, ".seq") || ext_is(nm, ".petscii")) return &g_dts[90];
    if (ext_is(nm, ".lnx")) return &g_dts[91];
    /* MS-DOS (7) */
    if (ext_is(nm, ".pcx")) return &g_dts[92];
    if (ext_is(nm, ".fli") || ext_is(nm, ".flc")) return &g_dts[93];
    if (ext_is(nm, ".voc")) return &g_dts[94];
    if (ext_is(nm, ".ans") || ext_is(nm, ".nfo") || ext_is(nm, ".diz")) return &g_dts[95];
    if (ext_is(nm, ".exe") || ext_is(nm, ".com") || ext_is(nm, ".le") || ext_is(nm, ".lx")) return &g_dts[96];
    if (ext_is(nm, ".dbf") || ext_is(nm, ".wpd") || ext_is(nm, ".wp")) return &g_dts[97];
    if (ext_is(nm, ".cab") || ext_is(nm, ".pak") || ext_is(nm, ".wad")) return &g_dts[98];
    /* MS Windows (7) */
    if (ext_is(nm, ".tif") || ext_is(nm, ".tiff")) return &g_dts[99];
    if (ext_is(nm, ".cur") || ext_is(nm, ".ani")) return &g_dts[100];
    if (ext_is(nm, ".wmf") || ext_is(nm, ".emf")) return &g_dts[101];
    if (ext_is(nm, ".dll") || ext_is(nm, ".sys") || ext_is(nm, ".ocx")) return &g_dts[102];
    if (ext_is(nm, ".doc") || ext_is(nm, ".xls") || ext_is(nm, ".ppt") || ext_is(nm, ".msg")) return &g_dts[103];
    if (ext_is(nm, ".lnk") || ext_is(nm, ".chm") || ext_is(nm, ".hlp") || ext_is(nm, ".ini") || ext_is(nm, ".inf") || ext_is(nm, ".reg")) return &g_dts[104];
    if (ext_is(nm, ".vhd") || ext_is(nm, ".vhdx") || ext_is(nm, ".vmdk") || ext_is(nm, ".vdi")) return &g_dts[105];
    /* Linux / UNIX (7) */
    if (ext_is(nm, ".xpm") || ext_is(nm, ".xbm")) return &g_dts[106];
    if (ext_is(nm, ".elf") || ext_is(nm, ".so")) return &g_dts[107];
    if (ext_is(nm, ".deb") || ext_is(nm, ".ar") || ext_is(nm, ".a")) return &g_dts[108];
    if (ext_is(nm, ".rpm")) return &g_dts[109];
    if (ext_is(nm, ".cpio")) return &g_dts[110];
    if (ext_is(nm, ".zst") || ext_is(nm, ".zstd") || ext_is(nm, ".lz4") || ext_is(nm, ".lzma")) return &g_dts[111];
    if (ext_is(nm, ".desktop") || ext_is(nm, ".service") || ext_is(nm, ".diff") || ext_is(nm, ".patch") || ext_is(nm, ".sh") || ext_is(nm, ".1")) return &g_dts[112];
    /* EA IFF-85 Addenda (113..115) */
    if (ext_is(nm, ".head")) return &g_dts[113];
    if (ext_is(nm, ".word") || ext_is(nm, ".pw")) return &g_dts[114];
    if (ext_is(nm, ".prefs") || ext_is(nm, ".pref")) return &g_dts[115];
    /* Aminet util/dtype Expansion v47.5 (117..170) */
    if (ext_is(nm, ".fax") || ext_is(nm, ".faxx")) return &g_dts[117];
    if (ext_is(nm, ".deep") || ext_is(nm, ".tvpp")) return &g_dts[118];
    if (ext_is(nm, ".rgfx")) return &g_dts[119];
    if (ext_is(nm, ".rgbn") || ext_is(nm, ".rgb8")) return &g_dts[120];
    if (ext_is(nm, ".yuvn") || ext_is(nm, ".yuv")) return &g_dts[121];
    if (ext_is(nm, ".nail")) return &g_dts[122];
    if (ext_is(nm, ".lbm") || ext_is(nm, ".iffpbm")) return &g_dts[123];
    if (ext_is(nm, ".reko") || ext_is(nm, ".rkp")) return &g_dts[124];
    if (ext_is(nm, ".psd")) return &g_dts[125];
    if (ext_is(nm, ".dds")) return &g_dts[126];
    if (ext_is(nm, ".ras") || ext_is(nm, ".sun") || ext_is(nm, ".im8")) return &g_dts[127];
    if (ext_is(nm, ".sgi") || ext_is(nm, ".rgb") || ext_is(nm, ".bw")) return &g_dts[128];
    if (ext_is(nm, ".qrt") || ext_is(nm, ".dis")) return &g_dts[129];
    if (ext_is(nm, ".msp")) return &g_dts[130];
    if (ext_is(nm, ".wbmp")) return &g_dts[131];
    if (ext_is(nm, ".scr")) return &g_dts[132];
    if (ext_is(nm, ".spr") || ext_is(nm, ".ff9")) return &g_dts[133];
    if (ext_is(nm, ".ql") || ext_is(nm, ".pic4") || ext_is(nm, ".pic8")) return &g_dts[134];
    if (ext_is(nm, ".imgv")) return &g_dts[135];
    if (ext_is(nm, ".pcd")) return &g_dts[136];
    if (ext_is(nm, ".jp2") || ext_is(nm, ".j2k") || ext_is(nm, ".jpc")) return &g_dts[137];
    if (ext_is(nm, ".avif") || ext_is(nm, ".avis")) return &g_dts[138];
    if (ext_is(nm, ".heic") || ext_is(nm, ".heif")) return &g_dts[139];
    if (ext_is(nm, ".jxl")) return &g_dts[140];
    if (ext_is(nm, ".cr2")) return &g_dts[141];
    if (ext_is(nm, ".wpg")) return &g_dts[142];
    if (ext_is(nm, ".bescr") || ext_is(nm, ".be")) return &g_dts[143];
    if (ext_is(nm, ".dxf")) return &g_dts[144];
    if (ext_is(nm, ".fig")) return &g_dts[145];
    if (ext_is(nm, ".amf") || ext_is(nm, ".cgm")) return &g_dts[146];
    if (ext_is(nm, ".ps") || ext_is(nm, ".eps")) return &g_dts[147];
    if (ext_is(nm, ".vtx") || ext_is(nm, ".ep1") || ext_is(nm, ".tti")) return &g_dts[148];
    if (ext_is(nm, ".qoa")) return &g_dts[149];
    if (ext_is(nm, ".wv")) return &g_dts[150];
    if (ext_is(nm, ".amr") || ext_is(nm, ".awb")) return &g_dts[151];
    if (ext_is(nm, ".aac")) return &g_dts[152];
    if (ext_is(nm, ".bonk")) return &g_dts[153];
    if (ext_is(nm, ".aud")) return &g_dts[154];
    if (ext_is(nm, ".smp")) return &g_dts[155];
    if (ext_is(nm, ".w01") || ext_is(nm, ".txw")) return &g_dts[156];
    if (ext_is(nm, ".hsn")) return &g_dts[157];
    if (ext_is(nm, ".sndr") || ext_is(nm, ".msnd")) return &g_dts[158];
    if (ext_is(nm, ".rsnd")) return &g_dts[159];
    if (ext_is(nm, ".cdxl") || ext_is(nm, ".xl")) return &g_dts[160];
    if (ext_is(nm, ".film")) return &g_dts[161];
    if (ext_is(nm, ".mng") || ext_is(nm, ".jng")) return &g_dts[162];
    if (ext_is(nm, ".dfa")) return &g_dts[163];
    if (ext_is(nm, ".dat") || ext_is(nm, ".rom") || ext_is(nm, ".rawbin")) return &g_dts[164];
    if (ext_is(nm, ".pdb") || ext_is(nm, ".ws") || ext_is(nm, ".sam") || ext_is(nm, ".psi") || ext_is(nm, ".mcw")) return &g_dts[166];
    if (ext_is(nm, ".lzx")) return &g_dts[167];
    if (ext_is(nm, ".catalog") || ext_is(nm, ".ctlg")) return &g_dts[168];
    if (ext_is(nm, ".ttf") || ext_is(nm, ".otf")) return &g_dts[169];
    if (ext_is(nm, ".rexx") || ext_is(nm, ".rx") || ext_is(nm, ".dos")) return &g_dts[170];
    return &g_dts[4];
}
void ReleaseDataType(struct DataType *dt) { (void)dt; }

/* NDK 3.2R4 binary-compatible struct DataType/DataTypeHeader wrapper for Hunk LVO -36 */
typedef struct {
    STRPTR dth_Name;
    STRPTR dth_BaseName;
    STRPTR dth_Pattern;
    WORD  *dth_Mask;
    ULONG  dth_GroupID;
    ULONG  dth_ID;
    WORD   dth_MaskLen;
    WORD   dth_Pad;
    UWORD  dth_Flags;
    UWORD  dth_Priority;
} ndk_dth_t;

typedef struct {
    struct Node      dtn_Node1;
    struct Node      dtn_Node2;
    ndk_dth_t       *dtn_Header;
    struct List      dtn_ToolList;
    STRPTR           dtn_FunctionName;
    struct TagItem  *dtn_AttrList;
    ULONG            dtn_Length;
} ndk_dt_t;

static ndk_dth_t g_ndk_dth[MAX_DT_TYPES];
static ndk_dt_t  g_ndk_dt[MAX_DT_TYPES];

void *ObtainDataTypeA_NDK(ULONG type, APTR handle, const struct TagItem *attrs) {
    APTR resolved = handle;
    if (type == DTST_FILE) {
        if (!handle) return NULL;
#ifdef __m68k__
        char pbuf[256];
        extern BOOL dos_NameFromLock(BPTR lock_b, STRPTR buf, LONG len);
        if (!dos_NameFromLock((BPTR)(uintptr_t)handle, pbuf, (LONG)sizeof(pbuf))) return NULL;
        resolved = pbuf;
#endif
    } else if (type != 0) {
        /* DTST_RAM / DTST_CLIPBOARD / DTST_HOTLINK / DTST_MEMORY are not C strings */
        return NULL;
    }
    struct DataType *dt = ObtainDataTypeA(type, resolved, attrs);
    if (!dt) return NULL;
    int idx = (int)(dt - g_dts);
    if (idx < 0 || idx >= MAX_DT_TYPES) return NULL;
    ndk_dth_t *h = &g_ndk_dth[idx];
    ndk_dt_t  *n = &g_ndk_dt[idx];
    h->dth_Name     = dt->dtn_Header.dth_Name;
    h->dth_BaseName = dt->dtn_Header.dth_BaseName;
    h->dth_Pattern  = dt->dtn_Header.dth_Pattern;
    h->dth_Mask     = NULL;
    h->dth_GroupID  = dt->dtn_Header.dth_GroupID;
    h->dth_ID       = dt->dtn_Header.dth_ID;
    h->dth_MaskLen  = 0;
    h->dth_Pad      = 0;
    h->dth_Flags    = 0;
    h->dth_Priority = 0;
    wb_memset(n, 0, sizeof(*n));
    n->dtn_Node1.ln_Name = dt->dtn_Header.dth_Name;
    n->dtn_Header = h;
    n->dtn_ToolList.lh_Head     = (struct Node *)&n->dtn_ToolList.lh_Tail;
    n->dtn_ToolList.lh_Tail     = NULL;
    n->dtn_ToolList.lh_TailPred = (struct Node *)&n->dtn_ToolList.lh_Head;
    n->dtn_Length = (ULONG)sizeof(*n);
    return n;
}

static void dt_finish(dt_object_t *o, const char *base, ULONG id) {
    wb_strcpy(o->dt_Type.dtn_Header.dth_BaseName, base);
    o->dt_Type.dtn_Header.dth_GroupID = o->dt_GroupID;
    o->dt_Type.dtn_Header.dth_ID = id;
}

static int dt_is_raw_cd_bin(const UBYTE *b, ULONG len) {
    static const UBYTE sync[12] = { 0,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0 };
    return (len >= 2352U * 17U && wb_memcmp(b, sync, 12) == 0 &&
            (wb_memcmp(b + 16U * 2352U + 17U, "CD001", 5) == 0 ||
             wb_memcmp(b + 16U * 2352U + 25U, "CD001", 5) == 0));
}

static int dt_parse_cue_bin_name(const char *cue_text, ULONG len, char *out_bin, size_t out_sz) {
    if (!cue_text || len < 6 || !out_bin || out_sz < 4) return -1;
    const char *p = cue_text;
    const char *end = cue_text + len;
    while (p + 5 < end) {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (p + 5 < end && wb_strnicmp(p, "FILE ", 5) == 0) {
            p += 5;
            while (p < end && (*p == ' ' || *p == '\t')) p++;
            size_t op = 0;
            if (p < end && *p == '"') {
                p++;
                while (p < end && *p != '"' && op + 1 < out_sz) out_bin[op++] = *p++;
            } else {
                while (p < end && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && op + 1 < out_sz)
                    out_bin[op++] = *p++;
            }
            out_bin[op] = 0;
            return op > 0 ? 0 : -1;
        }
        while (p < end && *p != '\n') p++;
    }
    return -1;
}

dt_object_t *dt_open_memory(const char *name, const UBYTE *buf, ULONG len) {
    if (!buf || len == 0) return NULL;
    dt_object_t *o = (dt_object_t *)wb_zalloc(sizeof(dt_object_t));
    if (!o) return NULL;
    wb_strncpy(o->dt_Name, name ? name : "memory", sizeof(o->dt_Name) - 1);

    /* Strict magic-signature detection order */
    if (len >= 12 && wb_be32(buf) == ID_FORM) {
        ULONG fid = wb_be32(buf + 8);
        if (fid == MAKE_ID('I','L','B','M') && dt_decode_ilbm(buf, len, o) == 0) { dt_finish(o, "ilbm", fid); return o; }
        if (fid == MAKE_ID('A','N','I','M') && dt_decode_anim(buf, len, o) == 0) { dt_finish(o, "anim", fid); return o; }
        if (fid == MAKE_ID('8','S','V','X') && dt_decode_8svx(buf, len, o) == 0) { dt_finish(o, "8svx", fid); return o; }
        if ((fid == MAKE_ID('A','I','F','F') || fid == MAKE_ID('A','I','F','C')) && dt_decode_aiff(buf, len, o) == 0) {
            dt_finish(o, "aiff", MAKE_ID('A','I','F','F')); return o;
        }
        if (fid == MAKE_ID('A','C','B','M') && dt_decode_acbm(buf, len, o) == 0) { dt_finish(o, "acbm", fid); return o; }
        if (fid == MAKE_ID('I','C','O','N') && dt_decode_amiga_icon(buf, len, o) == 0) { dt_finish(o, "amigaicon", fid); return o; }
        if (fid == MAKE_ID('F','T','X','T') && dt_decode_ftxt(buf, len, o) == 0) { dt_finish(o, "ftxt", MAKE_ID('I','F','T','X')); return o; }
        if ((fid == MAKE_ID('1','6','S','V') || fid == MAKE_ID('M','A','U','D')) && dt_decode_16sv(buf, len, o) == 0) {
            dt_finish(o, "16sv", MAKE_ID('1','6','S','V')); return o;
        }
        if ((fid == MAKE_ID('S','M','U','S') || fid == MAKE_ID('D','R','2','D')) && dt_decode_smus_dr2d(buf, len, o) == 0) {
            dt_finish(o, "smus", MAKE_ID('S','M','U','S')); return o;
        }
        if (fid == ID_HEAD && dt_decode_head(buf, len, o) == 0) { dt_finish(o, "head", ID_HEAD); return o; }
        if (fid == ID_WORD && dt_decode_word(buf, len, o) == 0) { dt_finish(o, "word", ID_WORD); return o; }
        if (fid == ID_PREF && dt_decode_pref(buf, len, o) == 0) { dt_finish(o, "pref", ID_PREF); return o; }
        if (fid == MAKE_ID('F','A','X','X') && dt_decode_faxx(buf, len, o) == 0) { dt_finish(o, "faxx", fid); return o; }
        if (fid == MAKE_ID('D','E','E','P') && dt_decode_deep(buf, len, o) == 0) { dt_finish(o, "deep", fid); return o; }
        if (fid == MAKE_ID('R','G','F','X') && dt_decode_rgfx(buf, len, o) == 0) { dt_finish(o, "rgfx", fid); return o; }
        if ((fid == MAKE_ID('R','G','B','N') || fid == MAKE_ID('R','G','B','8')) && dt_decode_rgbx(buf, len, o) == 0) { dt_finish(o, "rgbx", MAKE_ID('R','G','B','8')); return o; }
        if (fid == MAKE_ID('Y','U','V','N') && dt_decode_yuvn(buf, len, o) == 0) { dt_finish(o, "yuvn", fid); return o; }
        if (fid == MAKE_ID('N','A','I','L') && dt_decode_nail(buf, len, o) == 0) { dt_finish(o, "nail", fid); return o; }
        if (fid == MAKE_ID('P','B','M',' ') && dt_decode_iffpbm(buf, len, o) == 0) { dt_finish(o, "iffpbm", fid); return o; }
        if (fid == MAKE_ID('R','S','N','D') && dt_decode_rsnd(buf, len, o) == 0) { dt_finish(o, "rsnd", fid); return o; }
        if (fid == MAKE_ID('F','I','L','M') && dt_decode_film(buf, len, o) == 0) { dt_finish(o, "film", fid); return o; }
        if (fid == MAKE_ID('C','T','L','G') && dt_decode_catalog(buf, len, o) == 0) { dt_finish(o, "catalog", fid); return o; }
    }
    if (len >= 12 && (wb_be32(buf) == ID_LIST || wb_be32(buf) == ID_CAT)) {
        if (dt_decode_iff_container(buf, len, name, o) == 0) {
            dt_finish(o, "iff", wb_be32(buf)); return o;
        }
    }
    if (len >= 8 && buf[0] == 137 && buf[1] == 'P' && buf[2] == 'N' && buf[3] == 'G') {
        if (dt_decode_png(buf, len, o) == 0) { dt_finish(o, "png", MAKE_ID('P','N','G',' ')); return o; }
    }
    if (len >= 6 && (wb_memcmp(buf, "GIF87a", 6) == 0 || wb_memcmp(buf, "GIF89a", 6) == 0)) {
        if (dt_decode_gif(buf, len, o) == 0) { dt_finish(o, "gif", MAKE_ID('G','I','F',' ')); return o; }
    }
    if (len >= 12 && wb_memcmp(buf, "RIFF", 4) == 0) {
        if (wb_memcmp(buf + 8, "WAVE", 4) == 0 && dt_decode_wav(buf, len, o) == 0) { dt_finish(o, "wav", MAKE_ID('W','A','V','E')); return o; }
        if (wb_memcmp(buf + 8, "AVI ", 4) == 0 && dt_decode_avi(buf, len, o) == 0) { dt_finish(o, "avi", MAKE_ID('A','V','I',' ')); return o; }
        if (wb_memcmp(buf + 8, "WEBP", 4) == 0 && dt_decode_webp(buf, len, o) == 0) { dt_finish(o, "webp", MAKE_ID('W','E','B','P')); return o; }
        if (wb_memcmp(buf + 8, "RMID", 4) == 0 && dt_decode_midi(buf, len, o) == 0) { dt_finish(o, "midi", MAKE_ID('M','I','D','I')); return o; }
        if (wb_memcmp(buf + 8, "ACON", 4) == 0 && dt_decode_cur_ani(buf, len, o) == 0) { dt_finish(o, "cur", MAKE_ID('C','U','R',' ')); return o; }
    }
    if (len >= 14 && wb_memcmp(buf, "MThd", 4) == 0) {
        if (dt_decode_midi(buf, len, o) == 0) { dt_finish(o, "midi", MAKE_ID('M','I','D','I')); return o; }
    }
    if (len >= 54 && buf[0] == 'B' && buf[1] == 'M') {
        if (dt_decode_bmp(buf, len, o) == 0) { dt_finish(o, "bmp", MAKE_ID('B','M','P',' ')); return o; }
    }
    if (len >= 4 && buf[0] == 0xFF && buf[1] == 0xD8) {
        if (dt_decode_jpeg(buf, len, o) == 0) { dt_finish(o, "jpeg", MAKE_ID('J','P','E','G')); return o; }
    }
    if (len >= 22 && wb_memcmp(buf, "qoif", 4) == 0) {
        if (dt_decode_qoi(buf, len, o) == 0) { dt_finish(o, "qoi", MAKE_ID('Q','O','I',' ')); return o; }
    }
    if (len >= 16 && wb_memcmp(buf, "%PDF-", 5) == 0) {
        if (dt_decode_pdf(buf, len, o) == 0) { dt_finish(o, "pdf", MAKE_ID('P','D','F',' ')); return o; }
    }
    if (len >= 42 && wb_memcmp(buf, "fLaC", 4) == 0) {
        if (dt_decode_flac(buf, len, o) == 0) { dt_finish(o, "flac", MAKE_ID('F','L','A','C')); return o; }
    }
    if (len >= 24 && wb_memcmp(buf, ".snd", 4) == 0) {
        if (dt_decode_au(buf, len, o) == 0) { dt_finish(o, "au", MAKE_ID('A','U',' ',' ')); return o; }
    }
    if (len >= 12 && (wb_memcmp(buf + 4, "ftyp", 4) == 0 || wb_memcmp(buf + 4, "moov", 4) == 0)) {
        if (len >= 16 && wb_memcmp(buf + 4, "ftyp", 4) == 0) {
            if (dt_decode_avif(buf, len, o) == 0) { dt_finish(o, "avif", MAKE_ID('A','V','I','F')); return o; }
            if (dt_decode_heic(buf, len, o) == 0) { dt_finish(o, "heic", MAKE_ID('H','E','I','C')); return o; }
        }
        if (dt_decode_mp4(buf, len, o) == 0) { dt_finish(o, "mp4", MAKE_ID('M','P','4',' ')); return o; }
    }
    if (len >= 4 && buf[0] == 0x00 && buf[1] == 0x00 && buf[2] == 0x01 && (buf[3] == 0xBA || buf[3] == 0xB3)) {
        if (dt_decode_mpg(buf, len, o) == 0) { dt_finish(o, "mpg", MAKE_ID('M','P','E','G')); return o; }
    }
    if (len >= 22 && buf[0] == 'P' && buf[1] == 'K' && (buf[2] == 3 || buf[2] == 5)) {
        if ((ext_is(name, ".docx") || ext_is(name, ".xlsx") || ext_is(name, ".pptx")) &&
            dt_decode_office(buf, len, o) == 0) {
            dt_finish(o, "office", MAKE_ID('O','F','F','C')); return o;
        }
        if (dt_decode_zip(buf, len, o) == 0) { dt_finish(o, "zip", MAKE_ID('Z','I','P',' ')); return o; }
    }
    if (len >= 32 && buf[0] == '7' && buf[1] == 'z' && buf[2] == 0xBC && buf[3] == 0xAF && buf[4] == 0x27 && buf[5] == 0x1C) {
        if (dt_decode_7z(buf, len, o) == 0) { dt_finish(o, "7z", MAKE_ID('7','Z',' ',' ')); return o; }
    }
    if (len >= 14 && wb_memcmp(buf, "Rar!\x1A\x07", 6) == 0) {
        if (dt_decode_rar(buf, len, o) == 0) { dt_finish(o, "rar", MAKE_ID('R','A','R',' ')); return o; }
    }
    if (len >= 14 && buf[0] == 'B' && buf[1] == 'Z' && buf[2] == 'h' && buf[3] >= '1' && buf[3] <= '9') {
        if (dt_decode_bzip2(buf, len, o) == 0) {
            dt_finish(o, wb_strstr(o->arc_format, "tar") ? "tar.bz2" : "bzip2", MAKE_ID('B','Z','P','2'));
            return o;
        }
    }
    if (len >= 32 && buf[0] == 0xFD && buf[1] == '7' && buf[2] == 'z' && buf[3] == 'X' && buf[4] == 'Z' && buf[5] == 0x00) {
        if (dt_decode_xz(buf, len, o) == 0) {
            dt_finish(o, wb_strstr(o->arc_format, "tar") ? "tar.xz" : "xz", MAKE_ID('X','Z',' ',' '));
            return o;
        }
    }
    if (len >= 18 && buf[0] == 0x1F && buf[1] == 0x8B) {
        if (ext_is(name, ".adz") && dt_decode_diskimage(buf, len, name, o) == 0) {
            dt_finish(o, "adz", MAKE_ID('A','D','Z',' '));
            return o;
        }
        if (dt_decode_gzip(buf, len, o) == 0) {
            dt_finish(o, wb_strstr(o->arc_format, "tar") ? "tar.gz" : "gzip", MAKE_ID('G','Z','I','P'));
            return o;
        }
    }
    if (len >= 512 && wb_memcmp(buf + 257, "ustar", 5) == 0) {
        if (dt_decode_tar(buf, len, o) == 0) { dt_finish(o, "tar", MAKE_ID('T','A','R',' ')); return o; }
    }
    if (len >= 22 && buf[2] == '-' && buf[3] == 'l' && buf[4] == 'h' && buf[6] == '-') {
        if (ext_is(name, ".lhz")) {
            if (dt_decode_lhz(buf, len, o) == 0) { dt_finish(o, "lhz", MAKE_ID('L','H','Z',' ')); return o; }
        } else {
            if (dt_decode_lha(buf, len, o) == 0) { dt_finish(o, "lha", MAKE_ID('L','H','A',' ')); return o; }
        }
    }
    /* Disk Image detection (ISO / raw BIN+CUE / ADF / HDF / IMG) */
    if ((len >= 17U * 2048U && wb_memcmp(buf + 16U * 2048U + 1U, "CD001", 5) == 0) || ext_is(name, ".iso")) {
        if (dt_decode_diskimage(buf, len, name, o) == 0) { dt_finish(o, "iso", MAKE_ID('I','S','O',' ')); return o; }
    }
    if (dt_is_raw_cd_bin(buf, len) || ext_is(name, ".bin")) {
        if (dt_decode_diskimage(buf, len, name, o) == 0) { dt_finish(o, "bincue", MAKE_ID('C','U','E',' ')); return o; }
    }
    if (len >= 512 && ((wb_memcmp(buf, "DOS", 3) == 0 && buf[3] <= 7) ||
                       (wb_memcmp(buf, "PFS", 3) == 0 && buf[3] <= 3) ||
                       wb_memcmp(buf, "RDSK", 4) == 0 ||
                       ext_is(name, ".adf") || ext_is(name, ".hdf"))) {
        if (dt_decode_diskimage(buf, len, name, o) == 0) {
            BOOL is_adf = (wb_strcmp(o->disk_format, "ADF") == 0);
            dt_finish(o, is_adf ? "adf" : "hdf", is_adf ? MAKE_ID('A','D','F',' ') : MAKE_ID('H','D','F',' '));
            return o;
        }
    }
    if (len >= 512 && (ext_is(name, ".img") || ext_is(name, ".ima") || ext_is(name, ".raw"))) {
        if (dt_decode_diskimage(buf, len, name, o) == 0) { dt_finish(o, "diskimg", MAKE_ID('I','M','G',' ')); return o; }
    }
    /* Strong cross-platform binary magics (Amiga / Atari / Mac / Commodore / DOS / Windows / Linux) */
    if ((ext_is(name, ".ximg") || ext_is(name, ".gem") || ext_is(name, ".img")) && len >= 16) {
        if (dt_decode_gemimg(buf, len, o) == 0) { dt_finish(o, "gemimg", MAKE_ID('G','I','M','G')); return o; }
    }
    if (len >= 2 && buf[0] == 0xE3 && buf[1] == 0x10 && dt_decode_amiga_icon(buf, len, o) == 0) {
        dt_finish(o, "amigaicon", MAKE_ID('I','C','O','N')); return o;
    }
    if (len >= 56 && wb_memcmp(buf, "DMS!", 4) == 0 && dt_decode_dms(buf, len, o) == 0) {
        dt_finish(o, "dms", MAKE_ID('D','M','S',' ')); return o;
    }
    if (len >= 12 && (wb_memcmp(buf, "XPKF", 4) == 0 || wb_memcmp(buf, "PP20", 4) == 0 || wb_memcmp(buf, "PX20", 4) == 0) &&
        dt_decode_xpk(buf, len, o) == 0) {
        dt_finish(o, "xpk", MAKE_ID('X','P','K','F')); return o;
    }
    if (len >= 24 && wb_be32(buf) == 0x000003F3U && dt_decode_hunk(buf, len, o) == 0) {
        dt_finish(o, "hunk", MAKE_ID('H','U','N','K')); return o;
    }
    if (len >= 8 && (wb_be16(buf) == 0x0F00U || wb_be16(buf) == 0x0F02U || wb_be32(buf) == 0x80001001U ||
                     ext_is(name, ".font") || ext_is(name, ".otag")) &&
        dt_decode_amigafont(buf, len, o) == 0) {
        dt_finish(o, "amigafont", MAKE_ID('F','O','N','T')); return o;
    }
    if (len >= 28 && wb_be16(buf) == 0x601AU && (ext_is(name, ".tos") || ext_is(name, ".prg") || ext_is(name, ".ttp") || ext_is(name, ".acc")) &&
        dt_decode_tos(buf, len, o) == 0) {
        dt_finish(o, "tos", MAKE_ID('T','O','S',' ')); return o;
    }
    if (len >= 28 && wb_be16(buf) == 0x601AU && dt_decode_tos(buf, len, o) == 0) {
        dt_finish(o, "tos", MAKE_ID('T','O','S',' ')); return o;
    }
    if (len >= 12 && ((buf[0] == 'Y' && buf[1] == 'M' && buf[2] >= '2' && buf[2] <= '6' && buf[3] == '!') ||
                      (len >= 16 && wb_memcmp(buf + 12, "SNDH", 4) == 0) ||
                      ext_is(name, ".ym") || ext_is(name, ".sndh")) &&
        dt_decode_ym(buf, len, o) == 0) {
        dt_finish(o, "ym", MAKE_ID('Y','M',' ',' ')); return o;
    }
    if (len >= 16 && buf[0] == 0x96 && buf[1] == 0x02 && dt_decode_atr(buf, len, o) == 0) {
        dt_finish(o, "atr", MAKE_ID('A','T','R',' ')); return o;
    }
    if (len >= 16 && buf[0] == 0xFF && buf[1] == 0xFF && ext_is(name, ".xex") && dt_decode_atr(buf, len, o) == 0) {
        dt_finish(o, "atr", MAKE_ID('A','T','R',' ')); return o;
    }
    if (len >= 12 && ((buf[0] == 0x0E && buf[1] == 0x0F) || wb_memcmp(buf, "STX", 3) == 0 || wb_memcmp(buf, "RSY", 3) == 0 ||
                      ext_is(name, ".msa") || ext_is(name, ".stx") || ext_is(name, ".st")) &&
        dt_decode_atarist_disk(buf, len, name, o) == 0) {
        dt_finish(o, "atarist", MAKE_ID('A','T','S','T')); return o;
    }
    if ((ext_is(name, ".pi1") || ext_is(name, ".pi2") || ext_is(name, ".pi3") ||
         ext_is(name, ".pc1") || ext_is(name, ".pc2") || ext_is(name, ".pc3")) &&
        dt_decode_degas(buf, len, o) == 0) {
        dt_finish(o, "degas", MAKE_ID('D','G','A','S')); return o;
    }
    if (ext_is(name, ".neo") && dt_decode_neo(buf, len, o) == 0) {
        dt_finish(o, "neo", MAKE_ID('N','E','O',' ')); return o;
    }
    if (len >= 16 && wb_memcmp(buf, "icns", 4) == 0 && dt_decode_icns(buf, len, o) == 0) {
        dt_finish(o, "icns", MAKE_ID('I','C','N','S')); return o;
    }
    if (len >= 16 && wb_memcmp(buf, "caff", 4) == 0 && dt_decode_caf(buf, len, o) == 0) {
        dt_finish(o, "caf", MAKE_ID('C','A','F',' ')); return o;
    }
    if (len >= 8 && wb_memcmp(buf, "bplist00", 8) == 0 && dt_decode_plist(buf, len, o) == 0) {
        dt_finish(o, "plist", MAKE_ID('P','L','S','T')); return o;
    }
    if (len >= 28 && (wb_be32(buf) == 0xFEEDFACEU || wb_be32(buf) == 0xCEFAEDFEU ||
                      wb_be32(buf) == 0xFEEDFACFU || wb_be32(buf) == 0xCFFAEDFEU ||
                      wb_be32(buf) == 0xCAFEBABEU) &&
        dt_decode_macho(buf, len, o) == 0) {
        dt_finish(o, "macho", MAKE_ID('M','C','H','O')); return o;
    }
    if (len >= 26 && (wb_be32(buf) == 0x00051600U || wb_be32(buf) == 0x00051607U || ext_is(name, ".rsrc") || ext_is(name, ".as")) &&
        dt_decode_rsrc(buf, len, o) == 0) {
        dt_finish(o, "rsrc", MAKE_ID('R','S','R','C')); return o;
    }
    if ((len >= 512 && wb_memcmp(buf + len - 512, "koly", 4) == 0) ||
        ext_is(name, ".dmg") || ext_is(name, ".dc42") || ext_is(name, ".dsk")) {
        if (dt_decode_dmg(buf, len, name, o) == 0) { dt_finish(o, "dmg", MAKE_ID('D','M','G',' ')); return o; }
    }
    if (len >= 12 && (wb_memcmp(buf, "PSID", 4) == 0 || wb_memcmp(buf, "RSID", 4) == 0) &&
        dt_decode_sid(buf, len, o) == 0) {
        dt_finish(o, "sid", MAKE_ID('S','I','D',' ')); return o;
    }
    if ((len == 174848U || len == 175531U || len == 349696U || len == 819200U ||
         ext_is(name, ".d64") || ext_is(name, ".d71") || ext_is(name, ".d81")) &&
        dt_decode_d64(buf, len, name, o) == 0) {
        dt_finish(o, "d64", MAKE_ID('D','6','4',' ')); return o;
    }
    if (len >= 20 && (wb_memcmp(buf, "C64 tape", 8) == 0 || wb_memcmp(buf, "C64S", 4) == 0 ||
                      wb_memcmp(buf, "C64-TAPE-RAW", 12) == 0 || ext_is(name, ".t64") || ext_is(name, ".tap")) &&
        dt_decode_t64(buf, len, o) == 0) {
        dt_finish(o, "t64", MAKE_ID('T','6','4',' ')); return o;
    }
    if ((ext_is(name, ".p00") || ext_is(name, ".crt") || ext_is(name, ".prg") ||
         (len >= 26 && wb_memcmp(buf, "C64File\0", 8) == 0) ||
         (len >= 64 && wb_memcmp(buf, "C64 CARTRIDGE", 13) == 0)) &&
        dt_decode_c64prg(buf, len, name, o) == 0) {
        dt_finish(o, "c64prg", MAKE_ID('P','0','0',' ')); return o;
    }
    if ((len == 10003U || len == 9002U || len == 9218U ||
         ext_is(name, ".koa") || ext_is(name, ".kla") || ext_is(name, ".ocp") || ext_is(name, ".ddl")) &&
        dt_decode_koala(buf, len, o) == 0) {
        dt_finish(o, "koala", MAKE_ID('K','O','A',' ')); return o;
    }
    if ((ext_is(name, ".lnx")) && dt_decode_cbm_arc(buf, len, o) == 0) {
        dt_finish(o, "cbmarc", MAKE_ID('L','N','X',' ')); return o;
    }
    if (len >= 128 && buf[0] == 0x0A && buf[1] <= 5 && buf[2] <= 1 &&
        (buf[3] == 1 || buf[3] == 2 || buf[3] == 4 || buf[3] == 8) &&
        dt_decode_pcx(buf, len, o) == 0) {
        dt_finish(o, "pcx", MAKE_ID('P','C','X',' ')); return o;
    }
    if (len >= 128 && (buf[4] == 0x11 || buf[4] == 0x12) && buf[5] == 0xAF &&
        dt_decode_fli(buf, len, o) == 0) {
        dt_finish(o, "fli", MAKE_ID('F','L','I',' ')); return o;
    }
    if (len >= 26 && wb_memcmp(buf, "Creative Voice File\x1A", 20) == 0 &&
        dt_decode_voc(buf, len, o) == 0) {
        dt_finish(o, "voc", MAKE_ID('V','O','C',' ')); return o;
    }
    if (len >= 16 && buf[0] == 0xFF && buf[1] == 'W' && buf[2] == 'P' && buf[3] == 'C' && buf[9] == 0x16U &&
        dt_decode_wpg(buf, len, o) == 0) {
        dt_finish(o, "wpg", MAKE_ID('W','P','G',' ')); return o;
    }
    if (len >= 16 && ((buf[0] == 0xFF && buf[1] == 'W' && buf[2] == 'P' && buf[3] == 'C') || ext_is(name, ".dbf") || ext_is(name, ".wpd") || ext_is(name, ".wp")) &&
        dt_decode_dbf(buf, len, o) == 0) {
        dt_finish(o, "dbf", MAKE_ID('D','B','F',' ')); return o;
    }
    if (len >= 12 && (wb_memcmp(buf, "MSCF", 4) == 0 || wb_memcmp(buf, "PACK", 4) == 0 ||
                      wb_memcmp(buf, "IWAD", 4) == 0 || wb_memcmp(buf, "PWAD", 4) == 0) &&
        dt_decode_dos_arc(buf, len, o) == 0) {
        dt_finish(o, "dosarc", MAKE_ID('C','A','B',' ')); return o;
    }
    if (len >= 16 && buf[0] == 'I' && buf[1] == 'I' && buf[2] == 0x2A && buf[3] == 0x00 &&
        wb_memcmp(buf + 8, "CR\x02\x00", 4) == 0 && dt_decode_cr2(buf, len, o) == 0) {
        dt_finish(o, "cr2", MAKE_ID('C','R','2',' ')); return o;
    }
    if (len >= 8 && ((buf[0] == 'I' && buf[1] == 'I' && buf[2] == 0x2A && buf[3] == 0x00) ||
                     (buf[0] == 'M' && buf[1] == 'M' && buf[2] == 0x00 && buf[3] == 0x2A)) &&
        dt_decode_tiff(buf, len, o) == 0) {
        dt_finish(o, "tiff", MAKE_ID('T','I','F','F')); return o;
    }
    if (len >= 22 && buf[0] == 0 && buf[1] == 0 && buf[2] == 2 && buf[3] == 0 &&
        dt_decode_cur_ani(buf, len, o) == 0) {
        dt_finish(o, "cur", MAKE_ID('C','U','R',' ')); return o;
    }
    if (len >= 22 && ((buf[0] == 0xD7 && buf[1] == 0xCD && buf[2] == 0xC6 && buf[3] == 0x9A) ||
                      (len >= 44 && wb_memcmp(buf + 40, " EMF", 4) == 0) ||
                      ext_is(name, ".wmf") || ext_is(name, ".emf")) &&
        dt_decode_wmf_emf(buf, len, o) == 0) {
        dt_finish(o, "wmf", MAKE_ID('W','M','F',' ')); return o;
    }
    if (len >= 28 && ((buf[0] == 'M' && buf[1] == 'Z') || (buf[0] == 'Z' && buf[1] == 'M'))) {
        if (dt_decode_pe(buf, len, o) == 0) { dt_finish(o, "pe", MAKE_ID('P','E','3','2')); return o; }
        if (dt_decode_dosexe(buf, len, name, o) == 0) { dt_finish(o, "dosexe", MAKE_ID('M','Z','E','X')); return o; }
    }
    if (len >= 512 && buf[0] == 0xD0 && buf[1] == 0xCF && buf[2] == 0x11 && buf[3] == 0xE0 &&
        buf[4] == 0xA1 && buf[5] == 0xB1 && buf[6] == 0x1A && buf[7] == 0xE1 &&
        dt_decode_ole2(buf, len, o) == 0) {
        dt_finish(o, "ole2", MAKE_ID('O','L','E','2')); return o;
    }
    if (len >= 16 && ((buf[0] == 0x4C && buf[1] == 0x00 && buf[2] == 0x00 && buf[3] == 0x00) ||
                      wb_memcmp(buf, "ITSF", 4) == 0 ||
                      (buf[0] == 0x3F && buf[1] == 0x5F && buf[2] == 0x03 && buf[3] == 0x00)) &&
        dt_decode_winmeta(buf, len, name, o) == 0) {
        dt_finish(o, "winmeta", MAKE_ID('W','M','E','T')); return o;
    }
    if ((len >= 512 && (wb_memcmp(buf + len - 512, "conectix", 8) == 0 || wb_memcmp(buf, "conectix", 8) == 0)) ||
        (len >= 64 && (wb_memcmp(buf, "KDMV", 4) == 0 || wb_memcmp(buf, "<<< Oracle VM VirtualBox", 24) == 0))) {
        if (dt_decode_vhd(buf, len, name, o) == 0) { dt_finish(o, "vhd", MAKE_ID('V','H','D',' ')); return o; }
    }
    if (len >= 52 && buf[0] == 0x7F && buf[1] == 'E' && buf[2] == 'L' && buf[3] == 'F' &&
        dt_decode_elf(buf, len, o) == 0) {
        dt_finish(o, "elf", MAKE_ID('E','L','F',' ')); return o;
    }
    if (len >= 68 && wb_memcmp(buf, "!<arch>\n", 8) == 0 &&
        dt_decode_deb_ar(buf, len, name, o) == 0) {
        dt_finish(o, "deb", MAKE_ID('D','E','B',' ')); return o;
    }
    if (len >= 96 && wb_be32(buf) == 0xEDABEADBU &&
        dt_decode_rpm(buf, len, o) == 0) {
        dt_finish(o, "rpm", MAKE_ID('R','P','M',' ')); return o;
    }
    if (len >= 76 && (wb_memcmp(buf, "070701", 6) == 0 || wb_memcmp(buf, "070702", 6) == 0 || wb_memcmp(buf, "070707", 6) == 0) &&
        dt_decode_cpio(buf, len, o) == 0) {
        dt_finish(o, "cpio", MAKE_ID('C','P','I','O')); return o;
    }
    if (len >= 14 && ((buf[0] == 0x28 && buf[1] == 0xB5 && buf[2] == 0x2F && buf[3] == 0xFD) ||
                      (buf[0] == 0x04 && buf[1] == 0x22 && buf[2] == 0x4D && buf[3] == 0x18) ||
                      (buf[0] == 0x5D && buf[1] == 0x00 && buf[2] == 0x00 && (ext_is(name, ".lzma")))) &&
        dt_decode_zstd_lz4(buf, len, o) == 0) {
        dt_finish(o, "zstd", MAKE_ID('Z','S','T','D')); return o;
    }
    if ((ext_is(name, ".mod") || ext_is(name, ".med") || ext_is(name, ".s3m") || ext_is(name, ".xm") || ext_is(name, ".it") ||
         (len >= 1084 && (wb_memcmp(buf + 1080, "M.K.", 4) == 0 || wb_memcmp(buf + 1080, "M!K!", 4) == 0 || wb_memcmp(buf + 1080, "4CHN", 4) == 0)) ||
         (len >= 48 && (wb_memcmp(buf, "IMPM", 4) == 0 || wb_memcmp(buf, "Extended Module:", 16) == 0 || wb_memcmp(buf + 44, "SCRM", 4) == 0 || wb_memcmp(buf, "MMD", 3) == 0))) &&
        dt_decode_mod(buf, len, o) == 0) {
        dt_finish(o, "mod", MAKE_ID('M','O','D',' ')); return o;
    }
    if ((ext_is(name, ".sit") || ext_is(name, ".hqx") ||
         (len >= 22 && (wb_memcmp(buf, "SIT!", 4) == 0 || wb_memcmp(buf, "StuffIt", 7) == 0))) &&
        dt_decode_macbin(buf, len, o) == 0) {
        dt_finish(o, "macbin", MAKE_ID('M','B','I','N')); return o;
    }
    if (ext_is(name, ".pntg") || ext_is(name, ".mac") || ext_is(name, ".pnt")) {
        if (dt_decode_macpaint(buf, len, o) == 0) { dt_finish(o, "macpaint", MAKE_ID('P','N','T','G')); return o; }
    }
    if (ext_is(name, ".pict") || ext_is(name, ".pct") || ext_is(name, ".pic")) {
        if (dt_decode_pict(buf, len, o) == 0) { dt_finish(o, "pict", MAKE_ID('P','I','C','T')); return o; }
    }
    if (ext_is(name, ".com") && dt_decode_dosexe(buf, len, name, o) == 0) {
        dt_finish(o, "dosexe", MAKE_ID('M','Z','E','X')); return o;
    }
    if (ext_is(name, ".mp3") || (len >= 10 && wb_memcmp(buf, "ID3", 3) == 0) ||
        (len >= 4 && buf[0] == 0xFF && (buf[1] & 0xE0U) == 0xE0U && ((buf[1] >> 1) & 3U) == 1U)) {
        if (dt_decode_mp3(buf, len, o) == 0) { dt_finish(o, "mp3", MAKE_ID('M','P','3',' ')); return o; }
    }
    if (ext_is(name, ".mp2") || (len >= 4 && buf[0] == 0xFF && (buf[1] & 0xE0U) == 0xE0U && ((buf[1] >> 1) & 3U) == 2U)) {
        if (dt_decode_mp2(buf, len, o) == 0) { dt_finish(o, "mp2", MAKE_ID('M','P','2',' ')); return o; }
    }
    if (len >= 7 && buf[0] == 'P' && buf[1] >= '1' && buf[1] <= '6') {
        if (dt_decode_pnm(buf, len, o) == 0) { dt_finish(o, "pnm", MAKE_ID('P','N','M',' ')); return o; }
    }
    if (len >= 22 && buf[0] == 0 && buf[1] == 0 && buf[2] == 1 && buf[3] == 0 && ext_is(name, ".ico")) {
        if (dt_decode_ico(buf, len, o) == 0) { dt_finish(o, "ico", MAKE_ID('I','C','O',' ')); return o; }
    }
    if (ext_is(name, ".tga")) {
        if (dt_decode_tga(buf, len, o) == 0) { dt_finish(o, "tga", MAKE_ID('T','G','A',' ')); return o; }
    }

    /* Web Format DataTypes (strictly after binary image/audio/video/archive magics) */
    if (len >= 28 && wb_memcmp(buf, "OggS", 4) == 0) {
        if (dt_decode_ogg(buf, len, o) == 0) { dt_finish(o, "ogg", MAKE_ID('O','G','G',' ')); return o; }
    }
    if (len >= 16 && buf[0] == 0x1A && buf[1] == 0x45 && buf[2] == 0xDF && buf[3] == 0xA3 &&
        dt_decode_webm(buf, len, o) == 0) {
        dt_finish(o, "webm", MAKE_ID('W','E','B','M')); return o;
    }
    if (len >= 8 && buf[0] == 0 && buf[1] == 'a' && buf[2] == 's' && buf[3] == 'm') {
        if (dt_decode_wasm(buf, len, o) == 0) { dt_finish(o, "wasm", MAKE_ID('W','A','S','M')); return o; }
    }
    if (len >= 44 && wb_memcmp(buf, "wOFF", 4) == 0) {
        if (dt_decode_woff(buf, len, o) == 0) { dt_finish(o, "woff", MAKE_ID('W','O','F','F')); return o; }
    }
    if (len >= 48 && wb_memcmp(buf, "wOF2", 4) == 0) {
        if (dt_decode_woff2(buf, len, o) == 0) { dt_finish(o, "woff2", MAKE_ID('W','O','F','2')); return o; }
    }
    {
        ULONG scan = (len < 2048U) ? len : 2048U;
        BOOL has_mime = FALSE, has_mp = FALSE, has_svg = FALSE;
        for (ULONG i = 0; i + 4U <= scan; i++) {
            if (!has_svg && buf[i] == '<' && (buf[i + 1] == 's' || buf[i + 1] == 'S') &&
                (buf[i + 2] == 'v' || buf[i + 2] == 'V') && (buf[i + 3] == 'g' || buf[i + 3] == 'G'))
                has_svg = TRUE;
            if (!has_mime && i + 13U <= scan && wb_strnicmp((const char *)buf + i, "MIME-Version:", 13) == 0)
                has_mime = TRUE;
            if (!has_mp && i + 17U <= scan && wb_strnicmp((const char *)buf + i, "multipart/related", 17) == 0)
                has_mp = TRUE;
        }
        if (ext_is(name, ".mht") || ext_is(name, ".mhtml") || (len >= 20 && has_mime && has_mp)) {
            if (dt_decode_mhtml(buf, len, o) == 0) { dt_finish(o, "mhtml", MAKE_ID('M','H','T','M')); return o; }
        }
        if (ext_is(name, ".html") || ext_is(name, ".htm") ||
            (len >= 10 && (wb_strnicmp((const char *)buf, "<!doctype html", 14) == 0 || wb_strnicmp((const char *)buf, "<html", 5) == 0))) {
            if (dt_decode_html(buf, len, o) == 0) { dt_finish(o, "html", MAKE_ID('H','T','M','L')); return o; }
        }
        if (ext_is(name, ".svgz") || ext_is(name, ".svg") || (len >= 8 && has_svg)) {
            if (dt_decode_svg(buf, len, o) == 0) { dt_finish(o, "svg", MAKE_ID('S','V','G',' ')); return o; }
        }
    }
    if (ext_is(name, ".plist") || (len >= 12 && dt_decode_plist(buf, len, o) == 0)) {
        if (o->text_buf || dt_decode_plist(buf, len, o) == 0) { dt_finish(o, "plist", MAKE_ID('P','L','S','T')); return o; }
    }
    if (ext_is(name, ".xml") || ext_is(name, ".xhtml") || ext_is(name, ".rss") || ext_is(name, ".atom") ||
        (len >= 6 && wb_strnicmp((const char *)buf, "<?xml", 5) == 0)) {
        if (dt_decode_xml(buf, len, o) == 0) { dt_finish(o, "xml", MAKE_ID('X','M','L',' ')); return o; }
    }
    if (ext_is(name, ".css")) {
        if (dt_decode_css(buf, len, o) == 0) { dt_finish(o, "css", MAKE_ID('C','S','S',' ')); return o; }
    }
    if (ext_is(name, ".js") || ext_is(name, ".mjs") || ext_is(name, ".cjs")) {
        if (dt_decode_js(buf, len, o) == 0) { dt_finish(o, "js", MAKE_ID('J','S',' ',' ')); return o; }
    }
    if (ext_is(name, ".json")) {
        if (dt_decode_json(buf, len, o) == 0) { dt_finish(o, "json", MAKE_ID('J','S','O','N')); return o; }
    }
    if (ext_is(name, ".br")) {
        if (dt_decode_brotli(buf, len, o) == 0) { dt_finish(o, "brotli", MAKE_ID('B','R','O','T')); return o; }
    }
    if (len >= 100 && wb_memcmp(buf, "SQLite format 3\0", 16) == 0) {
        if (dt_decode_sqlite(buf, len, o) == 0) { dt_finish(o, "sqlite", MAKE_ID('S','Q','L','3')); return o; }
    }
    if (ext_is(name, ".rtf") || (len >= 6 && wb_strnicmp((const char *)buf, "{\\rtf", 5) == 0)) {
        if (dt_decode_office(buf, len, o) == 0) { dt_finish(o, "office", MAKE_ID('O','F','F','C')); return o; }
    }
    if (ext_is(name, ".md") || ext_is(name, ".markdown")) {
        if (dt_decode_markdown(buf, len, o) == 0) { dt_finish(o, "markdown", MAKE_ID('M','K','D','N')); return o; }
    }
    if (ext_is(name, ".csv") || ext_is(name, ".tsv")) {
        if (dt_decode_csv(buf, len, o) == 0) { dt_finish(o, "csv", MAKE_ID('C','S','V',' ')); return o; }
    }
    if (ext_is(name, ".yaml") || ext_is(name, ".yml") || ext_is(name, ".toml")) {
        if (dt_decode_yaml(buf, len, o) == 0) { dt_finish(o, "yaml", MAKE_ID('Y','A','M','L')); return o; }
    }
    /* Remaining cross-platform archives (ARC/ZOO/ARJ), raster text (XPM/XBM/ANSI), configs & PETSCII */
    if ((ext_is(name, ".arc") || ext_is(name, ".zoo") || ext_is(name, ".arj") ||
         (len >= 29 && buf[0] == 0x1A && buf[1] <= 9) ||
         (len >= 34 && wb_memcmp(buf + 20, "\xDC\xA7\xC4\xFD", 4) == 0) ||
         (len >= 32 && buf[0] == 0x60 && buf[1] == 0xEA)) &&
        dt_decode_atari_arc(buf, len, o) == 0 && o->arc_count > 0) {
        dt_finish(o, "atariarc", MAKE_ID('A','A','R','C')); return o;
    }
    if (ext_is(name, ".xpm") || ext_is(name, ".xbm") ||
        (len >= 16 && dt_decode_xpm_xbm(buf, len, name, o) == 0)) {
        if (o->pic_argb || dt_decode_xpm_xbm(buf, len, name, o) == 0) { dt_finish(o, "xpm", MAKE_ID('X','P','M',' ')); return o; }
    }
    if (ext_is(name, ".ans") || ext_is(name, ".nfo") || ext_is(name, ".diz") ||
        (len >= 128 && wb_memcmp(buf + len - 128, "SAUCE00", 7) == 0)) {
        if (dt_decode_ansi(buf, len, name, o) == 0) { dt_finish(o, "ansi", MAKE_ID('A','N','S','I')); return o; }
    }
    if (ext_is(name, ".ini") || ext_is(name, ".inf") || ext_is(name, ".reg")) {
        if (dt_decode_winmeta(buf, len, name, o) == 0) { dt_finish(o, "winmeta", MAKE_ID('W','M','E','T')); return o; }
    }
    if (ext_is(name, ".pet") || ext_is(name, ".seq") || ext_is(name, ".petscii")) {
        if (dt_decode_petscii(buf, len, o) == 0) { dt_finish(o, "petscii", MAKE_ID('P','E','T','S')); return o; }
    }

    /* Aminet util/dtype v47.5 strong binary magics & extension-assisted decoders */
    if (len >= 26 && (wb_memcmp(buf, "REKO", 4) == 0 || wb_memcmp(buf, "PCREKO", 6) == 0) &&
        dt_decode_reko(buf, len, o) == 0) { dt_finish(o, "reko", MAKE_ID('R','E','K','O')); return o; }
    if (len >= 26 && wb_memcmp(buf, "8BPS", 4) == 0 &&
        dt_decode_psd(buf, len, o) == 0) { dt_finish(o, "psd", MAKE_ID('P','S','D',' ')); return o; }
    if (len >= 128 && wb_memcmp(buf, "DDS ", 4) == 0 &&
        dt_decode_dds(buf, len, o) == 0) { dt_finish(o, "dds", MAKE_ID('D','D','S',' ')); return o; }
    if (len >= 32 && wb_be32(buf) == 0x59A66A95U &&
        dt_decode_sunraster(buf, len, o) == 0) { dt_finish(o, "sunraster", MAKE_ID('S','U','N','R')); return o; }
    if (len >= 512 && wb_be16(buf) == 0x01DAU &&
        dt_decode_sgi(buf, len, o) == 0) { dt_finish(o, "sgi", MAKE_ID('S','G','I',' ')); return o; }
    if (len >= 32 && (wb_memcmp(buf, "DanM", 4) == 0 || wb_memcmp(buf, "LinS", 4) == 0) &&
        dt_decode_msp(buf, len, o) == 0) { dt_finish(o, "msp", MAKE_ID('M','S','P',' ')); return o; }
    if (len >= 16 && ((len >= 12 && wb_memcmp(buf, "\x00\x00\x00\x0CjP  ", 8) == 0) ||
                      (buf[0] == 0xFF && buf[1] == 0x4F && buf[2] == 0xFF && buf[3] == 0x51)) &&
        dt_decode_jp2(buf, len, o) == 0) { dt_finish(o, "jp2", MAKE_ID('J','P','2',' ')); return o; }
    if (len >= 8 && ((buf[0] == 0xFF && buf[1] == 0x0A && ext_is(name, ".jxl")) ||
                     (len >= 12 && wb_memcmp(buf, "\x00\x00\x00\x0CJXL ", 8) == 0)) &&
        dt_decode_jxl(buf, len, o) == 0) { dt_finish(o, "jxl", MAKE_ID('J','X','L',' ')); return o; }
    if (len >= 16 && wb_memcmp(buf, "BeSc", 4) == 0 &&
        dt_decode_bescreen(buf, len, o) == 0) { dt_finish(o, "bescreen", MAKE_ID('B','E','S','C')); return o; }
    if (len >= 16 && wb_memcmp(buf, "qoaf", 4) == 0 &&
        dt_decode_qoa(buf, len, o) == 0) { dt_finish(o, "qoa", MAKE_ID('Q','O','A',' ')); return o; }
    if (len >= 32 && wb_memcmp(buf, "wvpk", 4) == 0 &&
        dt_decode_wavpack(buf, len, o) == 0) { dt_finish(o, "wavpack", MAKE_ID('W','V','P','K')); return o; }
    if (len >= 8 && (wb_memcmp(buf, "#!AMR\n", 6) == 0 || (len >= 9 && wb_memcmp(buf, "#!AMR-WB\n", 9) == 0)) &&
        dt_decode_amr(buf, len, o) == 0) { dt_finish(o, "amr", MAKE_ID('A','M','R',' ')); return o; }
    if (len >= 22 && buf[0] == 0 && wb_memcmp(buf + 1, "BONK", 4) == 0 &&
        dt_decode_bonk(buf, len, o) == 0) { dt_finish(o, "bonk", MAKE_ID('B','O','N','K')); return o; }
    if (len >= 116 && wb_memcmp(buf, "SOUND SAMPLE DATA ", 18) == 0 &&
        dt_decode_smp(buf, len, o) == 0) { dt_finish(o, "smp", MAKE_ID('S','M','P',' ')); return o; }
    if (len >= 35 && wb_memcmp(buf, "LM8953", 6) == 0 &&
        dt_decode_tx16w(buf, len, o) == 0) { dt_finish(o, "tx16w", MAKE_ID('T','X','1','6')); return o; }
    if (len >= 20 && wb_memcmp(buf, "HSND", 4) == 0 &&
        dt_decode_hsn(buf, len, o) == 0) { dt_finish(o, "hsn", MAKE_ID('H','S','N','D')); return o; }
    if (len >= 16 && (wb_memcmp(buf, "\x8AMNG\r\n\x1A\n", 8) == 0 || wb_memcmp(buf, "\x8BJNG\r\n\x1A\n", 8) == 0) &&
        dt_decode_mng(buf, len, o) == 0) { dt_finish(o, "mng", MAKE_ID('M','N','G',' ')); return o; }
    if (len >= 16 && wb_memcmp(buf, "DFIA", 4) == 0 &&
        dt_decode_dfa(buf, len, o) == 0) { dt_finish(o, "dfa", MAKE_ID('D','F','A',' ')); return o; }
    if (len >= 10 && wb_memcmp(buf, "LZX\0", 4) == 0 &&
        dt_decode_lzx(buf, len, o) == 0) { dt_finish(o, "lzx", MAKE_ID('L','Z','X',' ')); return o; }
    if (len >= 16 && (wb_memcmp(buf, "AMF ", 4) == 0 || wb_memcmp(buf, "BEGMF", 5) == 0) &&
        dt_decode_amf(buf, len, o) == 0) { dt_finish(o, "amf", MAKE_ID('A','M','F',' ')); return o; }
    if (len >= 10 && wb_memcmp(buf, "#FIG ", 5) == 0 &&
        dt_decode_xfig(buf, len, o) == 0) { dt_finish(o, "xfig", MAKE_ID('X','F','I','G')); return o; }
    if (len >= 10 && wb_memcmp(buf, "%!PS", 4) == 0 &&
        dt_decode_postscript(buf, len, o) == 0) { dt_finish(o, "postscript", MAKE_ID('P','S',' ',' ')); return o; }
    if (len >= 16 && (wb_be32(buf) == 0x00010000U || wb_be32(buf) == MAKE_ID('O','T','T','O') || wb_be32(buf) == MAKE_ID('t','r','u','e')) &&
        (ext_is(name, ".ttf") || ext_is(name, ".otf") || (wb_be16(buf + 4) >= 4 && wb_be16(buf + 4) <= 64)) &&
        dt_decode_ttf(buf, len, o) == 0) { dt_finish(o, "ttf", MAKE_ID('T','T','F',' ')); return o; }
    if (ext_is(name, ".qrt") || ext_is(name, ".dis")) {
        if (dt_decode_qrt(buf, len, o) == 0) { dt_finish(o, "qrt", MAKE_ID('Q','R','T',' ')); return o; }
    }
    if (ext_is(name, ".wbmp") && dt_decode_wbmp(buf, len, o) == 0) { dt_finish(o, "wbmp", MAKE_ID('W','B','M','P')); return o; }
    if (ext_is(name, ".scr") && dt_decode_zxscr(buf, len, o) == 0) { dt_finish(o, "zxscr", MAKE_ID('Z','X','S','C')); return o; }
    if ((ext_is(name, ".spr") || ext_is(name, ".ff9")) && dt_decode_riscossprite(buf, len, o) == 0) {
        dt_finish(o, "riscossprite", MAKE_ID('R','O','S','P')); return o;
    }
    if ((ext_is(name, ".ql") || ext_is(name, ".pic4") || ext_is(name, ".pic8")) && dt_decode_ql(buf, len, name, o) == 0) {
        dt_finish(o, "ql", MAKE_ID('Q','L','P','C')); return o;
    }
    if (len >= 96 && (wb_memcmp(buf + 60, "TEXtREAd", 8) == 0)) {
        if (dt_decode_docdt(buf, len, name, o) == 0) { dt_finish(o, "docdt", MAKE_ID('D','O','C','D')); return o; }
    }
    if (ext_is(name, ".imgv") || (len >= 96 && (wb_memcmp(buf + 60, "View", 4) == 0 || wb_memcmp(buf + 60, "imgv", 4) == 0))) {
        if (dt_decode_palmimg(buf, len, o) == 0) { dt_finish(o, "palmimg", MAKE_ID('P','L','M','I')); return o; }
    }
    if ((ext_is(name, ".pcd") || (len >= 2056 && wb_memcmp(buf + 2048, "PCD_IPI", 7) == 0)) &&
        dt_decode_pcd(buf, len, o) == 0) { dt_finish(o, "pcd", MAKE_ID('P','C','D',' ')); return o; }
    if (ext_is(name, ".dxf") && dt_decode_dxf(buf, len, o) == 0) { dt_finish(o, "dxf", MAKE_ID('D','X','F',' ')); return o; }
    if ((ext_is(name, ".vtx") || ext_is(name, ".ep1") || ext_is(name, ".tti")) && dt_decode_vtx(buf, len, o) == 0) {
        dt_finish(o, "vtx", MAKE_ID('V','T','X',' ')); return o;
    }
    if ((ext_is(name, ".aac") || (len >= 7 && buf[0] == 0xFF && (buf[1] & 0xF6U) == 0xF0U)) &&
        dt_decode_aac(buf, len, o) == 0) { dt_finish(o, "aac", MAKE_ID('A','A','C',' ')); return o; }
    if (ext_is(name, ".aud") && dt_decode_aud(buf, len, o) == 0) { dt_finish(o, "aud", MAKE_ID('A','U','D',' ')); return o; }
    if ((ext_is(name, ".sndr") || ext_is(name, ".msnd")) && dt_decode_macsnd(buf, len, o) == 0) {
        dt_finish(o, "macsnd", MAKE_ID('M','S','N','D')); return o;
    }
    if ((ext_is(name, ".cdxl") || ext_is(name, ".xl")) && dt_decode_cdxl(buf, len, o) == 0) {
        dt_finish(o, "cdxl", MAKE_ID('C','D','X','L')); return o;
    }
    if ((ext_is(name, ".ws") || ext_is(name, ".sam") || ext_is(name, ".psi") || ext_is(name, ".mcw")) &&
        dt_decode_docdt(buf, len, name, o) == 0) { dt_finish(o, "docdt", MAKE_ID('D','O','C','D')); return o; }
    if ((ext_is(name, ".rexx") || ext_is(name, ".rx") || ext_is(name, ".dos")) &&
        dt_decode_script(buf, len, name, o) == 0) { dt_finish(o, "script", MAKE_ID('S','C','R','P')); return o; }
    if (dt_decode_linux_doc(buf, len, name, o) == 0) {
        dt_finish(o, "linuxdoc", MAKE_ID('L','D','O','C')); return o;
    }
    if (ext_is(name, ".dat") || ext_is(name, ".rom") || ext_is(name, ".rawbin")) {
        if (dt_decode_binary(buf, len, name, o) == 0) { dt_finish(o, "binary", MAKE_ID('B','I','N',' ')); return o; }
    }
    {
        /* Detect non-ASCII binary payloads for ABinaryDT fallback */
        ULONG scan = (len < 512U) ? len : 512U;
        ULONG ctrl = 0;
        BOOL has_nul = FALSE;
        for (ULONG i = 0; i < scan; i++) {
            UBYTE b = buf[i];
            if (b == 0) { has_nul = TRUE; break; }
            if (b < 32 && b != '\t' && b != '\r' && b != '\n' && b != 0x0C && b != 0x1B) ctrl++;
        }
        if ((has_nul || (scan > 0 && ctrl * 100U > scan * 15U)) && !ext_is(name, ".txt") && !ext_is(name, ".guide") &&
            dt_decode_binary(buf, len, name, o) == 0) {
            dt_finish(o, "binary", MAKE_ID('B','I','N',' ')); return o;
        }
    }

    /* Fallback: Text / AmigaGuide */
    o->text_buf = (char *)wb_malloc(len + 1);
    wb_memcpy(o->text_buf, buf, len);
    o->text_buf[len] = 0; o->text_len = len;
    if (ext_is(name, ".guide") || wb_strstr(o->text_buf, "@database")) {
        o->is_amigaguide = TRUE;
        o->dt_GroupID = GID_DOCUMENT;
        dt_finish(o, "amigaguide", MAKE_ID('G','U','I','D'));
    } else {
        o->dt_GroupID = GID_TEXT;
        dt_finish(o, "ascii", MAKE_ID('F','T','X','T'));
    }
    return o;
}

dt_object_t *NewDTObjectA(const char *name, const struct TagItem *attrs) {
    ULONG src_type = DTST_FILE;
    const UBYTE *mem_ptr = NULL;
    ULONG mem_len = 0;
    if (attrs) {
        struct TagItem *p = (struct TagItem *)attrs, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == DTA_SourceType) src_type = (ULONG)ti->ti_Data;
            else if (ti->ti_Tag == DTA_MemoryPtr) mem_ptr = (const UBYTE *)(uintptr_t)ti->ti_Data;
            else if (ti->ti_Tag == DTA_MemoryLen) mem_len = (ULONG)ti->ti_Data;
        }
    }
    if (src_type == DTST_MEMORY && mem_ptr && mem_len > 0) {
        return dt_open_memory(name ? name : "memory.dat", mem_ptr, mem_len);
    }
    if (!name) return NULL;
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(name, &buf, &len) != 0) {
        dt_object_t *dobj = (dt_object_t *)wb_zalloc(sizeof(dt_object_t));
        if (dobj) {
            wb_strncpy(dobj->dt_Name, name, sizeof(dobj->dt_Name) - 1);
            if (dt_decode_directory(name, dobj) == 0) {
                dt_finish(dobj, "directory", MAKE_ID('D','I','R',' '));
                return dobj;
            }
            wb_free(dobj);
        }
        return NULL;
    }
    if (ext_is(name, ".cue")) {
        char bin_rel[128];
        if (dt_parse_cue_bin_name((const char *)buf, len, bin_rel, sizeof(bin_rel)) == 0) {
            char bin_path[256];
            const char *last_sep = NULL;
            for (const char *s = name; *s; s++) if (*s == '/' || *s == ':' || *s == '\\') last_sep = s;
            if (last_sep) {
                size_t dlen = (size_t)(last_sep - name + 1);
                if (dlen < sizeof(bin_path) - 1) {
                    wb_memcpy(bin_path, name, dlen);
                    wb_strncpy(bin_path + dlen, bin_rel, sizeof(bin_path) - dlen - 1);
                    bin_path[sizeof(bin_path) - 1] = 0;
                }
            } else {
                wb_strncpy(bin_path, bin_rel, sizeof(bin_path) - 1);
                bin_path[sizeof(bin_path) - 1] = 0;
            }
            UBYTE *bbuf = NULL; ULONG blen = 0;
            if (wb_file_read_all(bin_path, &bbuf, &blen) == 0) {
                dt_object_t *o = dt_open_memory(name, bbuf, blen);
                wb_free(bbuf);
                wb_free(buf);
                return o;
            }
        }
    }
    dt_object_t *o = dt_open_memory(name, buf, len);
    wb_free(buf);
    return o;
}

void DisposeDTObject(dt_object_t *o) {
    if (!o) return;
    if (o->anim_count > 0) {
        for (int i = 0; i < o->anim_count; i++) if (o->anim_frames[i].argb) wb_free(o->anim_frames[i].argb);
    } else if (o->pic_argb) wb_free(o->pic_argb);
    if (o->text_buf) wb_free(o->text_buf);
    if (o->pcm_samples) wb_free(o->pcm_samples);
    if (o->pcm16) wb_free(o->pcm16);
    if (o->arc_entries) wb_free(o->arc_entries);
    if (o->midi_raw) wb_free(o->midi_raw);
    wb_free(o);
}

ULONG GetDTAttrsA(dt_object_t *o, struct TagItem *attrs) {
    if (!o || !attrs) return 0;
    ULONG n = 0;
    struct TagItem *p = attrs, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (ti->ti_Tag == DTA_GroupID && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->dt_GroupID; n++; }
        else if (ti->ti_Tag == PDTA_BitMapHeader && ti->ti_Data) { *(struct BitMapHeader **)(uintptr_t)ti->ti_Data = o->iff_has_bmhd ? &o->iff_bmhd : NULL; n++; }
        else if (ti->ti_Tag == PDTA_ARGB32 && ti->ti_Data) { *(ULONG **)(uintptr_t)ti->ti_Data = o->pic_argb; n++; }
        else if (ti->ti_Tag == PDTA_Width && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->pic_w; n++; }
        else if (ti->ti_Tag == PDTA_Height && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->pic_h; n++; }
        else if (ti->ti_Tag == TDTA_Buffer && ti->ti_Data) { *(char **)(uintptr_t)ti->ti_Data = o->text_buf; n++; }
        else if (ti->ti_Tag == TDTA_BufferLen && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->text_len; n++; }
        else if (ti->ti_Tag == SDTA_Sample && ti->ti_Data) { *(UBYTE **)(uintptr_t)ti->ti_Data = o->pcm_samples; n++; }
        else if (ti->ti_Tag == SDTA_SampleLength && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->pcm_len; n++; }
        else if (ti->ti_Tag == SDTA_SamplesPerSec && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->pcm_rate; n++; }
        else if (ti->ti_Tag == SDTA_PCM16 && ti->ti_Data) { *(int16_t **)(uintptr_t)ti->ti_Data = o->pcm16; n++; }
        else if (ti->ti_Tag == SDTA_PCM16Frames && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->pcm16_frames; n++; }
        else if (ti->ti_Tag == SDTA_PCM16Channels && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = (ULONG)o->pcm16_ch; n++; }
        else if (ti->ti_Tag == ADTA_Frames && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = (ULONG)o->anim_count; n++; }
        else if (ti->ti_Tag == ADTA_FramesPerSecond && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->anim_fps; n++; }
        else if (ti->ti_Tag == ADTA_FrameArray && ti->ti_Data) { *(dt_frame_t **)(uintptr_t)ti->ti_Data = o->anim_frames; n++; }
        else if (ti->ti_Tag == MDTA_Width && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->orig_w ? o->orig_w : o->pic_w; n++; }
        else if (ti->ti_Tag == MDTA_Height && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->orig_h ? o->orig_h : o->pic_h; n++; }
        else if (ti->ti_Tag == MDTA_FPS && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->anim_fps; n++; }
        else if (ti->ti_Tag == MDTA_VideoFrames && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = (ULONG)o->anim_count; n++; }
        else if (ti->ti_Tag == MDTA_DurationMs && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->duration_ms; n++; }
        else if (ti->ti_Tag == MDTA_VideoCodec && ti->ti_Data) { *(const char **)(uintptr_t)ti->ti_Data = o->video_codec; n++; }
        else if (ti->ti_Tag == MDTA_AudioCodec && ti->ti_Data) { *(const char **)(uintptr_t)ti->ti_Data = o->audio_codec; n++; }
        else if (ti->ti_Tag == MDTA_MidiFormat && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = (ULONG)o->midi_format; n++; }
        else if (ti->ti_Tag == MDTA_MidiTracks && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = (ULONG)o->midi_tracks; n++; }
        else if (ti->ti_Tag == MDTA_MidiBPM && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = (ULONG)o->midi_bpm; n++; }
        else if (ti->ti_Tag == MDTA_MidiEvents && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->midi_events; n++; }
        else if (ti->ti_Tag == ARDTA_EntryCount && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = (ULONG)o->arc_count; n++; }
        else if (ti->ti_Tag == ARDTA_Entries && ti->ti_Data) { *(dt_arc_entry_t **)(uintptr_t)ti->ti_Data = o->arc_entries; n++; }
        else if (ti->ti_Tag == DIDTA_DiskFormat && ti->ti_Data) { *(const char **)(uintptr_t)ti->ti_Data = o->disk_format; n++; }
        else if (ti->ti_Tag == DIDTA_Filesystem && ti->ti_Data) { *(const char **)(uintptr_t)ti->ti_Data = o->disk_fs; n++; }
        else if (ti->ti_Tag == DIDTA_VolumeLabel && ti->ti_Data) { *(const char **)(uintptr_t)ti->ti_Data = o->disk_label; n++; }
        else if (ti->ti_Tag == DIDTA_Sectors && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->disk_sectors; n++; }
        else if (ti->ti_Tag == DIDTA_SectorSize && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = o->disk_sector_size; n++; }
        else if (ti->ti_Tag == DIDTA_Partitions && ti->ti_Data) { *(ULONG *)(uintptr_t)ti->ti_Data = (ULONG)o->disk_partitions; n++; }
        else if (ti->ti_Tag == DIDTA_MountedDev && ti->ti_Data) { *(const char **)(uintptr_t)ti->ti_Data = o->mounted_dev; n++; }
    }
    return n;
}

void dt_play_sound(const dt_object_t *dto) {
#ifdef PFS3_FREESTANDING
    if (!dto) return;
    if (dto->pcm16 && dto->pcm16_frames && dto->pcm_bits >= 16) {
        ULONG ch = (dto->pcm16_ch == 2) ? 2U : 1U;
        ULONG bytes = dto->pcm16_frames * ch * 2U;
        pv_w32(KPV_AUD_BASE + 0x04, dto->pcm_rate ? dto->pcm_rate : 44100U);
        pv_w32(KPV_AUD_BASE + 0x08, (ch << 8) | 16U);
        pv_w32(KPV_AUD_BASE + 0x00, 1); /* open */
        pv_w32(KPV_AUD_BASE + 0x0C, k68_pv_buf_to_pa(dto->pcm16));
        pv_w32(KPV_AUD_BASE + 0x10, bytes);
        pv_w32(KPV_AUD_BASE + 0x00, 2); /* write_pcm */
        pv_w32(KPV_AUD_BASE + 0x00, 3); /* close */
        return;
    }
    if (!dto->pcm_samples || !dto->pcm_len) return;
    pv_w32(KPV_AUD_BASE + 0x04, dto->pcm_rate ? dto->pcm_rate : 11025U);
    pv_w32(KPV_AUD_BASE + 0x08, (1U << 8) | 8U); /* 1 ch, 8-bit */
    pv_w32(KPV_AUD_BASE + 0x00, 1); /* open */
    pv_w32(KPV_AUD_BASE + 0x0C, k68_pv_buf_to_pa(dto->pcm_samples));
    pv_w32(KPV_AUD_BASE + 0x10, dto->pcm_len);
    pv_w32(KPV_AUD_BASE + 0x00, 2); /* write_pcm */
    pv_w32(KPV_AUD_BASE + 0x00, 3); /* close */
#else
    (void)dto;
#endif
}

void dt_stop_sound(void) {
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_AUD_BASE + 0x00, 4); /* stop / abort active DMA immediately */
#endif
}

extern ULONG SetAttrsA(APTR obj, const struct TagItem *tags);
extern ULONG DoMethodA(APTR obj, ULONG *message);

ULONG SetDTAttrsA(APTR obj, APTR win, APTR req, const struct TagItem *attrs) {
    (void)win; (void)req;
    return obj && attrs ? SetAttrsA(obj, attrs) : 0U;
}

LONG AddDTObject(APTR win, APTR req, APTR obj, LONG pos) {
    (void)req;
    if (!win || !obj) return -1L;
    struct Window *w = (struct Window *)win;
    struct Gadget *g = (struct Gadget *)obj;
    LONG idx = 0;
    struct Gadget **pp = &w->FirstGadget;
    while (*pp && (pos < 0 || idx < pos)) { pp = &(*pp)->NextGadget; idx++; }
    g->NextGadget = *pp;
    *pp = g;
    return idx;
}

void RefreshDTObjectA(APTR obj, APTR win, APTR req, const struct TagItem *attrs) {
    (void)req; (void)attrs;
    if (!obj || !win) return;
    ULONG msg[4] = { 0x00000201U /* GM_RENDER */, 0U, (ULONG)(uintptr_t)((struct Window *)win)->RPort, 0U };
    (void)DoMethodA(obj, msg);
#ifdef PFS3_FREESTANDING
    intuition_redraw_window((struct Window *)win);
#endif
}

ULONG DoDTMethodA(APTR obj, APTR win, APTR req, APTR msg) {
    (void)win; (void)req;
    return (obj && msg) ? DoMethodA(obj, (ULONG *)msg) : 0U;
}

LONG RemoveDTObject(APTR win, APTR obj) {
    if (!win || !obj) return -1L;
    struct Window *w = (struct Window *)win;
    struct Gadget **pp = &w->FirstGadget;
    LONG idx = 0;
    while (*pp) {
        if (*pp == (struct Gadget *)obj) {
            *pp = (*pp)->NextGadget;
            ((struct Gadget *)obj)->NextGadget = NULL;
            return idx;
        }
        pp = &(*pp)->NextGadget;
        idx++;
    }
    return -1L;
}
