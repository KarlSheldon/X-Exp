/* Clean-room English-to-ARPAbet translator & Klatt-80 5-formant cascade +
 * 2-band parallel fricative/burst speech synthesizer for translator.library,
 * narrator.device, SPEAK:, and Workbench Say.
 *
 * Pure IEEE-754 float C11 (zero math.h/libm, zero VLAs, zero compiler extensions)
 * -> MC68060 Kickstart FPU80 + host GCC + MSVC clean.
 */
#include "devices/narrator_synth.h"

#ifdef PFS3_FREESTANDING
#include "k68_kernel.h"
#endif

#define NS_PI   3.14159265f
#define NS_2PI  6.28318531f
#define NS_SR   16000.0f
#define NS_INV_SR (1.0f / 16000.0f)

/* ==================== Clean-Room float Math (Zero -lm) ==================== */
static float ns_clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float ns_cosf(float x) {
    /* Range-reduce to [-pi, pi] */
    while (x > NS_PI)  x -= NS_2PI;
    while (x < -NS_PI) x += NS_2PI;
    int neg = 0;
    if (x < 0.0f) x = -x;
    if (x > 1.57079633f) { x = NS_PI - x; neg = 1; }
    float x2 = x * x;
    /* Degree-8 Taylor on [0, pi/2], max error < 2e-7 */
    float y = 1.0f + x2 * (-0.5f + x2 * (0.041666667f +
              x2 * (-0.001388889f + x2 * 0.000024802f)));
    return neg ? -y : y;
}

static float ns_sinf(float x) {
    return ns_cosf(x - 1.57079633f);
}

static float ns_expf(float x) {
    if (x < -20.0f) return 0.0f;
    if (x > 20.0f)  return 485165195.0f;
    /* exp(x) = 2^(x / ln2) with degree-5 polynomial on [-0.5, 0.5] */
    float t = x * 1.44269504f;
    int k = (t >= 0.0f) ? (int)(t + 0.5f) : (int)(t - 0.5f);
    float f = (t - (float)k) * 0.69314718f;
    float p = 1.0f + f * (1.0f + f * (0.5f + f * (0.16666667f +
              f * (0.04166667f + f * 0.00833333f))));
    if (k > 0) {
        while (k-- > 0) p *= 2.0f;
    } else if (k < 0) {
        while (k++ < 0) p *= 0.5f;
    }
    return p;
}

/* ==================== Klatt-80 Resonators (float, zero DC drift) ==================== */
typedef struct ns_res {
    float a, b, c;
    float y1, y2;
} ns_res_t;

typedef struct ns_antires {
    float inv_a, b, c;
    float x1, x2;
} ns_antires_t;

typedef struct ns_bp {
    float a, b, c;
    float x1, x2, y1, y2;
} ns_bp_t;

static void res_set(ns_res_t *rs, float freq_hz, float bw_hz) {
    freq_hz = ns_clampf(freq_hz, 100.0f, 7200.0f);
    bw_hz   = ns_clampf(bw_hz, 45.0f, 2400.0f);
    float r = ns_expf(-NS_PI * bw_hz * NS_INV_SR);
    if (r > 0.992f) r = 0.992f;
    float c = -(r * r);
    float b = 2.0f * r * ns_cosf(NS_2PI * freq_hz * NS_INV_SR);
    rs->a = 1.0f - b - c;
    rs->b = b;
    rs->c = c;
}

static float res_tick(ns_res_t *rs, float x) {
    float y = rs->a * x + rs->b * rs->y1 + rs->c * rs->y2;
    y = ns_clampf(y, -12.0f, 12.0f);
    rs->y2 = rs->y1;
    rs->y1 = y;
    return y;
}

static void antires_set(ns_antires_t *ar, float freq_hz, float bw_hz) {
    freq_hz = ns_clampf(freq_hz, 150.0f, 7200.0f);
    bw_hz   = ns_clampf(bw_hz, 60.0f, 2400.0f);
    float r = ns_expf(-NS_PI * bw_hz * NS_INV_SR);
    if (r > 0.99f) r = 0.99f;
    float c = -(r * r);
    float b = 2.0f * r * ns_cosf(NS_2PI * freq_hz * NS_INV_SR);
    float a0 = 1.0f - b - c;
    if (a0 < 0.08f) a0 = 0.08f;
    ar->inv_a = 1.0f / a0;
    ar->b = b;
    ar->c = c;
}

static float antires_tick(ns_antires_t *ar, float x) {
    float y = (x - ar->b * ar->x1 - ar->c * ar->x2) * ar->inv_a;
    ar->x2 = ar->x1;
    ar->x1 = x;
    return ns_clampf(y, -12.0f, 12.0f);
}

static void bp_set(ns_bp_t *bp, float freq_hz, float bw_hz) {
    freq_hz = ns_clampf(freq_hz, 150.0f, 7400.0f);
    bw_hz   = ns_clampf(bw_hz, 80.0f, 2800.0f);
    float r = ns_expf(-NS_PI * bw_hz * NS_INV_SR);
    if (r > 0.99f) r = 0.99f;
    float r2 = r * r;
    bp->a = 0.5f * (1.0f - r2);
    bp->b = 2.0f * r * ns_cosf(NS_2PI * freq_hz * NS_INV_SR);
    bp->c = -r2;
}

static float bp_tick(ns_bp_t *bp, float x) {
    float y = bp->a * (x - bp->x2) + bp->b * bp->y1 + bp->c * bp->y2;
    y = ns_clampf(y, -12.0f, 12.0f);
    bp->x2 = bp->x1;
    bp->x1 = x;
    bp->y2 = bp->y1;
    bp->y1 = y;
    return y;
}

/* ==================== Phoneme Parameter Table (Klatt-80 / Peterson-Barney) ==================== */
enum {
    PH_SIL = 0, PH_VOWEL = 1, PH_SONOR = 2, PH_NASAL = 3,
    PH_FRIC = 4, PH_STOP = 5, PH_AFFR = 6
};

enum {
    PLACE_NONE = 0, PLACE_LABIAL = 1, PLACE_ALVEOLAR = 2,
    PLACE_PALATAL = 3, PLACE_VELAR = 4, PLACE_GLOTTAL = 5
};

typedef struct ph_def {
    char     sym[3];
    uint8_t  dur_ms;
    uint8_t  kind;
    uint8_t  place;
    uint16_t f1, f2, f3;
    uint16_t b1, b2, b3;
    uint16_t tf1, tf2, tf3;  /* diphthong glide target (0 = steady) */
    uint16_t fnz, bnz;       /* nasal anti-resonator zero (0 = none) */
    uint8_t  av, af, ah;     /* voicing, frication, aspiration 0..255 */
    uint16_t ff1, fb1;       /* parallel noise band 1 */
    uint16_t ff2, fb2;       /* parallel noise band 2 */
} ph_def_t;

static const ph_def_t g_ph_tab[] = {
    /* 0..3: Pauses */
    { "PA", 110, PH_SIL,   PLACE_NONE,     400,1400,2500, 200,200,200,   0,   0,   0,    0,  0,   0,  0,  0, 2000, 600, 3500, 800 },
    { "SP",  45, PH_SIL,   PLACE_NONE,     400,1400,2500, 200,200,200,   0,   0,   0,    0,  0,   0,  0,  0, 2000, 600, 3500, 800 },
    { "CM", 150, PH_SIL,   PLACE_NONE,     400,1400,2500, 200,200,200,   0,   0,   0,    0,  0,   0,  0,  0, 2000, 600, 3500, 800 },
    { "PD", 220, PH_SIL,   PLACE_NONE,     400,1400,2500, 200,200,200,   0,   0,   0,    0,  0,   0,  0,  0, 2000, 600, 3500, 800 },

    /* Monophthong vowels */
    { "IY", 105, PH_VOWEL, PLACE_NONE,     270,2290,3010,  60, 100,160,   0,   0,   0,    0,  0, 215,  0,  0, 2600, 500, 3400, 700 },
    { "IH",  75, PH_VOWEL, PLACE_NONE,     390,1990,2550,  65, 100,150,   0,   0,   0,    0,  0, 215,  0,  0, 2300, 500, 3200, 700 },
    { "EH",  85, PH_VOWEL, PLACE_NONE,     530,1840,2480,  70, 105,150,   0,   0,   0,    0,  0, 220,  0,  0, 2100, 500, 3100, 700 },
    { "AE", 105, PH_VOWEL, PLACE_NONE,     660,1720,2410,  80, 110,150,   0,   0,   0,    0,  0, 225,  0,  0, 2000, 500, 3000, 700 },
    { "AA", 110, PH_VOWEL, PLACE_NONE,     730,1090,2440,  85, 105,150,   0,   0,   0,    0,  0, 230,  0,  0, 1500, 500, 2600, 700 },
    { "AO", 105, PH_VOWEL, PLACE_NONE,     570, 840,2410,  75,  95,145,   0,   0,   0,    0,  0, 225,  0,  0, 1200, 450, 2400, 650 },
    { "UH",  75, PH_VOWEL, PLACE_NONE,     440,1020,2240,  70,  95,140,   0,   0,   0,    0,  0, 215,  0,  0, 1200, 450, 2300, 650 },
    { "UW", 105, PH_VOWEL, PLACE_NONE,     300, 870,2240,  65,  85,135,   0,   0,   0,    0,  0, 220,  0,  0, 1000, 400, 2200, 600 },
    { "AH",  65, PH_VOWEL, PLACE_NONE,     600,1220,2400,  85, 110,150,   0,   0,   0,    0,  0, 210,  0,  0, 1500, 500, 2600, 700 },
    { "ER", 110, PH_VOWEL, PLACE_NONE,     490,1350,1690,  75, 100,105,   0,   0,   0,    0,  0, 215,  0,  0, 1700, 450, 2500, 650 },

    /* Diphthongs */
    { "EY", 120, PH_VOWEL, PLACE_NONE,     530,1840,2480,  70, 100,150, 340,2220,2800,    0,  0, 225,  0,  0, 2200, 500, 3200, 700 },
    { "AY", 130, PH_VOWEL, PLACE_NONE,     720,1120,2440,  80, 105,150, 350,2180,2750,    0,  0, 225,  0,  0, 1900, 500, 2900, 700 },
    { "OY", 130, PH_VOWEL, PLACE_NONE,     570, 860,2410,  75,  95,145, 360,2120,2700,    0,  0, 225,  0,  0, 1800, 500, 2800, 700 },
    { "AW", 125, PH_VOWEL, PLACE_NONE,     700,1160,2440,  80, 105,150, 340, 850,2260,    0,  0, 225,  0,  0, 1400, 500, 2500, 700 },
    { "OW", 120, PH_VOWEL, PLACE_NONE,     540, 960,2400,  75,  95,145, 320, 780,2240,    0,  0, 225,  0,  0, 1200, 450, 2300, 650 },

    /* Nasals */
    { "M",   70, PH_NASAL, PLACE_LABIAL,   260, 850,2150,  70, 180,220,   0,   0,   0,  950,180, 175,  0,  0, 1000, 500, 2200, 700 },
    { "N",   65, PH_NASAL, PLACE_ALVEOLAR, 270,1750,2600,  70, 180,220,   0,   0,   0, 1450,200, 175,  0,  0, 1600, 500, 2700, 700 },
    { "NG",  75, PH_NASAL, PLACE_VELAR,    280,1350,2400,  75, 190,230,   0,   0,   0, 2200,240, 165,  0,  0, 1300, 500, 2400, 700 },

    /* Liquids & Glides */
    { "L",   65, PH_SONOR, PLACE_ALVEOLAR, 360,1050,2650,  70, 110,170,   0,   0,   0,    0,  0, 190,  0,  0, 1400, 450, 2700, 650 },
    { "R",   70, PH_SONOR, PLACE_PALATAL,  420,1280,1580,  75, 105,115,   0,   0,   0,    0,  0, 195,  0,  0, 1500, 450, 2300, 650 },
    { "W",   65, PH_SONOR, PLACE_LABIAL,   300, 650,2200,  65,  90,140,   0,   0,   0,    0,  0, 195,  0,  0,  900, 400, 2100, 600 },
    { "Y",   65, PH_SONOR, PLACE_PALATAL,  270,2250,3000,  65,  95,150,   0,   0,   0,    0,  0, 195,  0,  0, 2400, 450, 3300, 650 },

    /* Fricatives & aspirate */
    { "S",   95, PH_FRIC,  PLACE_ALVEOLAR, 320,1800,2600, 110, 140,180,   0,   0,   0,    0,  0,   0,210,  0, 5300, 850, 6500, 800 },
    { "Z",   85, PH_FRIC,  PLACE_ALVEOLAR, 300,1800,2600,  90, 130,180,   0,   0,   0,    0,  0, 145,175,  0, 5300, 850, 6500, 800 },
    { "SH", 100, PH_FRIC,  PLACE_PALATAL,  340,1950,2550, 110, 140,180,   0,   0,   0,    0,  0,   0,220,  0, 2600, 550, 3800, 750 },
    { "ZH",  85, PH_FRIC,  PLACE_PALATAL,  310,1950,2550,  90, 130,180,   0,   0,   0,    0,  0, 150,180,  0, 2600, 550, 3800, 750 },
    { "F",   85, PH_FRIC,  PLACE_LABIAL,   350,1150,2350, 110, 140,180,   0,   0,   0,    0,  0,   0,145,  0, 2200,1100, 5000,1600 },
    { "V",   75, PH_FRIC,  PLACE_LABIAL,   290,1150,2350,  90, 130,180,   0,   0,   0,    0,  0, 155,115,  0, 2200,1100, 5000,1600 },
    { "TH",  80, PH_FRIC,  PLACE_ALVEOLAR, 350,1550,2500, 110, 140,180,   0,   0,   0,    0,  0,   0,140,  0, 3200,1300, 5600,1500 },
    { "DH",  65, PH_FRIC,  PLACE_ALVEOLAR, 300,1550,2500,  90, 130,180,   0,   0,   0,    0,  0, 155,100,  0, 3200,1300, 5600,1500 },
    { "HH",  65, PH_FRIC,  PLACE_GLOTTAL,  500,1500,2500, 120, 140,180,   0,   0,   0,    0,  0,   0,  0,210, 1500,1000, 2800,1200 },

    /* Stops (closure + release burst + VOT aspiration) */
    { "P",   85, PH_STOP,  PLACE_LABIAL,   250, 800,2100,  90, 120,160,   0,   0,   0,    0,  0,   0,210,185,  950, 550, 2100, 850 },
    { "T",   82, PH_STOP,  PLACE_ALVEOLAR, 250,1800,2650,  90, 120,160,   0,   0,   0,    0,  0,   0,240,200, 3700, 750, 5500, 950 },
    { "K",   88, PH_STOP,  PLACE_VELAR,    280,1650,2350,  90, 120,160,   0,   0,   0,    0,  0,   0,230,195, 2000, 550, 3200, 800 },
    { "B",   72, PH_STOP,  PLACE_LABIAL,   220, 800,2100,  80, 110,160,   0,   0,   0,    0,  0, 170,160,  0,  850, 550, 1900, 800 },
    { "D",   68, PH_STOP,  PLACE_ALVEOLAR, 220,1800,2650,  80, 110,160,   0,   0,   0,    0,  0, 170,180,  0, 3400, 750, 5100, 900 },
    { "G",   72, PH_STOP,  PLACE_VELAR,    240,1650,2350,  80, 110,160,   0,   0,   0,    0,  0, 170,175,  0, 1900, 550, 3000, 750 },

    /* Affricates */
    { "CH", 105, PH_AFFR,  PLACE_PALATAL,  300,1900,2550, 100, 130,170,   0,   0,   0,    0,  0,   0,230, 80, 2700, 600, 4000, 800 },
    { "JH",  95, PH_AFFR,  PLACE_PALATAL,  260,1900,2550,  90, 120,170,   0,   0,   0,    0,  0, 145,195,  0, 2700, 600, 4000, 800 },
};

#define PH_TAB_LEN (sizeof(g_ph_tab) / sizeof(g_ph_tab[0]))

static const ph_def_t *find_ph(const char *sym) {
    for (size_t i = 0; i < PH_TAB_LEN; i++) {
        if (g_ph_tab[i].sym[0] == sym[0] && g_ph_tab[i].sym[1] == sym[1]) {
            return &g_ph_tab[i];
        }
    }
    return NULL;
}

/* ==================== English-to-ARPAbet Translator ==================== */
static void emit_str(char *out, LONG outlen, LONG *o, const char *s) {
    if (!s) return;
    while (*s && *o + 2 < outlen) {
        out[(*o)++] = *s++;
    }
}

static void emit_ph(char *out, LONG outlen, LONG *o, const char *ph) {
    if (*o > 0 && out[*o - 1] != ' ' && *o + 4 < outlen) out[(*o)++] = ' ';
    emit_str(out, outlen, o, ph);
}

static char to_lower_ch(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

static BOOL is_alpha_ch(char c) {
    c = to_lower_ch(c);
    return (c >= 'a' && c <= 'z') ? TRUE : FALSE;
}

static BOOL is_vowel_ch(char c) {
    c = to_lower_ch(c);
    return (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u') ? TRUE : FALSE;
}

static BOOL word_eq(const char *w, int wlen, const char *lit) {
    int i = 0;
    while (i < wlen && lit[i]) {
        if (to_lower_ch(w[i]) != lit[i]) return FALSE;
        i++;
    }
    return (i == wlen && lit[i] == '\0') ? TRUE : FALSE;
}

typedef struct dict_ent {
    const char *word;
    const char *ph;
} dict_ent_t;

static const dict_ent_t g_dict[] = {
    { "the",       "DH AH" },       { "a",         "AH" },          { "of",        "AH V" },
    { "to",        "T UW" },        { "you",       "Y UW" },        { "your",      "Y AO R" },
    { "are",       "AA R" },        { "is",        "IH Z" },        { "was",       "W AA Z" },
    { "were",      "W ER" },        { "have",      "HH AE V" },     { "been",      "B IH N" },
    { "from",      "F R AH M" },    { "with",      "W IH DH" },     { "this",      "DH IH S" },
    { "that",      "DH AE T" },     { "there",     "DH EH R" },     { "their",     "DH EH R" },
    { "they",      "DH EY" },       { "these",     "DH IY Z" },     { "those",     "DH OW Z" },
    { "what",      "W AH T" },      { "where",     "W EH R" },      { "when",      "W EH N" },
    { "who",       "HH UW" },       { "why",       "W AY" },        { "how",       "HH AW" },
    { "will",      "W IH L" },      { "would",     "W UH D" },      { "could",     "K UH D" },
    { "should",    "SH UH D" },     { "yes",       "Y EH S" },      { "no",        "N OW" },
    { "okay",      "OW K EY" },     { "ok",        "OW K EY" },     { "please",    "P L IY Z" },
    { "hello",     "HH AH L OW" },  { "world",     "W ER L D" },    { "welcome",   "W EH L K AH M" },
    { "ai",        "EY AY" },       { "aix",       "EY AY EH K S" },{ "xbench",    "EH K S B EH N CH" },
    { "amiga",     "AH M IY G AH" },{ "amigaos",   "AH M IY G AH OW EH S" },
    { "workbench", "W ER K B EH N CH" }, { "kickstart", "K IH K S T AA R T" },
    { "system",    "S IH S T AH M" },{ "ready",    "R EH D IY" },   { "speech",    "S P IY CH" },
    { "voice",     "V OY S" },      { "audio",     "AO D IY OW" },  { "sound",     "S AW N D" },
    { "narrator",  "N AE R EY T ER" }, { "say",    "S EY" },        { "window",    "W IH N D OW" },
    { "mouse",     "M AW S" },      { "disk",      "D IH S K" },    { "drive",     "D R AY V" },
    { "file",      "F AY L" },      { "open",      "OW P AH N" },   { "close",     "K L OW Z" },
    { "test",      "T EH S T" },    { "computer",  "K AH M P Y UW T ER" },
    { "keyboard",  "K IY B AO R D" },{ "screen",   "S K R IY N" },  { "memory",    "M EH M ER IY" },
    { "version",   "V ER ZH AH N" },{ "error",     "EH R ER" },     { "warning",   "W AO R N IH NG" },
    { "complete",  "K AH M P L IY T" }, { "done",  "D AH N" },      { "point",     "P OY N T" },
    { "reaction",  "R IY AE K SH AH N" }, { "demo","D EH M OW" },   { "scroll",    "S K R OW L" },
    { "bar",       "B AA R" },      { "over",      "OW V ER" },     { "lazy",      "L EY Z IY" },
    { "good",      "G UH D" },      { "come",      "K AH M" },      { "some",      "S AH M" },
    { "get",       "G EH T" },      { "give",      "G IH V" },      { "go",        "G OW" },
    { "do",        "D UW" },        { "does",      "D AH Z" },      { "make",      "M EY K" },
    { "take",      "T EY K" },      { "time",      "T AY M" },      { "know",      "N OW" },
    { "new",       "N UW" },        { "now",       "N AW" },        { "out",       "AW T" },
    { "about",     "AH B AW T" },   { "all",       "AO L" },        { "also",      "AO L S OW" },
    { "any",       "EH N IY" },     { "many",      "M EH N IY" },   { "very",      "V EH R IY" },
    { "only",      "OW N L IY" },   { "other",     "AH DH ER" },    { "into",      "IH N T UW" },
    { "water",     "W AO T ER" },   { "work",      "W ER K" },      { "word",      "W ER D" },
    { "write",     "R AY T" },      { "read",      "R IY D" },      { "speak",     "S P IY K" },
    { "talk",      "T AO K" },      { "walk",      "W AO K" },      { "people",    "P IY P AH L" },
    { "because",   "B IH K AO Z" }, { "through",   "TH R UW" },     { "though",    "DH OW" },
    { "thought",   "TH AO T" },     { "enough",    "IH N AH F" },   { "laugh",     "L AE F" },
    { "night",     "N AY T" },      { "light",     "L AY T" },      { "right",     "R AY T" },
    { "great",     "G R EY T" },    { "break",     "B R EY K" },    { "head",      "HH EH D" },
    { "dead",      "D EH D" },      { "said",      "S EH D" },      { "says",      "S EH Z" },
    { "put",       "P UH T" },      { "full",      "F UH L" },      { "pull",      "P UH L" },
    { "push",      "P UH SH" },     { "look",      "L UH K" },      { "book",      "B UH K" },
    { "took",      "T UH K" },      { "foot",      "F UH T" },      { "boot",      "B UW T" },
    { "love",      "L AH V" },      { "move",      "M UW V" },      { "prove",     "P R UW V" },
    { "live",      "L IH V" },      { "find",      "F AY N D" },    { "kind",      "K AY N D" },
    { "mind",      "M AY N D" },    { "child",     "CH AY L D" },   { "old",       "OW L D" },
    { "cold",      "K OW L D" },    { "hold",      "HH OW L D" },   { "gold",      "G OW L D" },
    { "told",      "T OW L D" },    { "most",      "M OW S T" },    { "both",      "B OW TH" },
    { "use",       "Y UW Z" },      { "user",      "Y UW Z ER" },   { "music",     "M Y UW Z IH K" },
    { "program",   "P R OW G R AE M" }, { "kernel","K ER N AH L" }, { "driver",    "D R AY V ER" },
    { "device",    "D IH V AY S" }, { "shell",     "SH EH L" },     { "hundred",   "HH AH N D R AH D" },
    { "thousand",  "TH AW Z AH N D" },
    { "zero",      "Z IH R OW" },   { "one",       "W AH N" },      { "two",       "T UW" },
    { "three",     "TH R IY" },     { "four",      "F AO R" },      { "five",      "F AY V" },
    { "six",       "S IH K S" },    { "seven",     "S EH V AH N" }, { "eight",     "EY T" },
    { "nine",      "N AY N" },
};

static const char *const g_digit_ph[10] = {
    "Z IH R OW", "W AH N", "T UW", "TH R IY", "F AO R",
    "F AY V", "S IH K S", "S EH V AH N", "EY T", "N AY N"
};

static const char *const g_teen_ph[10] = {
    "T EH N", "IH L EH V AH N", "T W EH L V", "TH ER T IY N", "F AO R T IY N",
    "F IH F T IY N", "S IH K S T IY N", "S EH V AH N T IY N", "EY T IY N", "N AY N T IY N"
};

static const char *const g_tens_ph[8] = {
    "T W EH N T IY", "TH ER T IY", "F AO R T IY", "F IH F T IY",
    "S IH K S T IY", "S EH V AH N T IY", "EY T IY", "N AY N T IY"
};

static BOOL match_seq(const char *w, int pos, int wlen, const char *seq) {
    int i = 0;
    while (seq[i]) {
        if (pos + i >= wlen || to_lower_ch(w[pos + i]) != seq[i]) return FALSE;
        i++;
    }
    return TRUE;
}

static BOOL is_voiceless_ch(char c) {
    c = to_lower_ch(c);
    return (c == 'p' || c == 't' || c == 'k' || c == 'f' || c == 's' || c == 'c') ? TRUE : FALSE;
}

static void translate_word(const char *w, int wlen, char *out, LONG outlen, LONG *o) {
    for (size_t i = 0; i < sizeof(g_dict) / sizeof(g_dict[0]); i++) {
        if (word_eq(w, wlen, g_dict[i].word)) {
            emit_ph(out, outlen, o, g_dict[i].ph);
            return;
        }
    }
    BOOL silent_e = (wlen >= 3 && to_lower_ch(w[wlen - 1]) == 'e' &&
                     !is_vowel_ch(w[wlen - 2]) && is_vowel_ch(w[wlen - 3]));
    BOOL hard_g = (wlen >= 3 && to_lower_ch(w[0]) == 'g' &&
                   (match_seq(w, 0, wlen, "get") || match_seq(w, 0, wlen, "giv") ||
                    match_seq(w, 0, wlen, "gir") || match_seq(w, 0, wlen, "gif") ||
                    match_seq(w, 0, wlen, "gea")));
    BOOL hard_bg = match_seq(w, 0, wlen, "begin");

    int i = 0;
    while (i < wlen && *o + 6 < outlen) {
        char c = to_lower_ch(w[i]);
        char nx = (i + 1 < wlen) ? to_lower_ch(w[i + 1]) : '\0';
        int rem = wlen - i;

        /* Word-final suffixes */
        if (rem == 2 && i >= 2 && match_seq(w, i, wlen, "le") && !is_vowel_ch(w[i - 1])) {
            emit_ph(out, outlen, o, "AH L"); break;
        }
        if (rem == 2 && i >= 2 && match_seq(w, i, wlen, "ed")) {
            char pv = to_lower_ch(w[i - 1]);
            if (pv == 't' || pv == 'd') emit_ph(out, outlen, o, "IH D");
            else if (is_voiceless_ch(pv)) emit_ph(out, outlen, o, "T");
            else emit_ph(out, outlen, o, "D");
            break;
        }
        if (rem == 2 && i >= 2 && match_seq(w, i, wlen, "es")) {
            char pv = to_lower_ch(w[i - 1]);
            if (pv == 's' || pv == 'z' || pv == 'x' || pv == 'c' || pv == 'g') {
                emit_ph(out, outlen, o, "IH Z"); break;
            }
        }

        /* Multi-letter rules */
        if (match_seq(w, i, wlen, "tion"))  { emit_ph(out, outlen, o, "SH AH N"); i += 4; continue; }
        if (match_seq(w, i, wlen, "sion"))  { emit_ph(out, outlen, o, "ZH AH N"); i += 4; continue; }
        if (match_seq(w, i, wlen, "ought")) { emit_ph(out, outlen, o, "AO T");    i += 5; continue; }
        if (match_seq(w, i, wlen, "ould"))  { emit_ph(out, outlen, o, "UH D");    i += 4; continue; }
        if (match_seq(w, i, wlen, "igh"))   { emit_ph(out, outlen, o, "AY");      i += 3; continue; }
        if (match_seq(w, i, wlen, "tch"))   { emit_ph(out, outlen, o, "CH");      i += 3; continue; }
        if (match_seq(w, i, wlen, "dge"))   { emit_ph(out, outlen, o, "JH");      i += 3; continue; }
        if (match_seq(w, i, wlen, "alk"))   { emit_ph(out, outlen, o, "AO K");    i += 3; continue; }
        if (match_seq(w, i, wlen, "all"))   { emit_ph(out, outlen, o, "AO L");    i += 3; continue; }
        if (match_seq(w, i, wlen, "oor"))   { emit_ph(out, outlen, o, "AO R");    i += 3; continue; }
        if (match_seq(w, i, wlen, "air"))   { emit_ph(out, outlen, o, "EH R");    i += 3; continue; }
        if (match_seq(w, i, wlen, "ear"))   { emit_ph(out, outlen, o, "IH R");    i += 3; continue; }
        if (i == 0 && (match_seq(w, i, wlen, "kn") || match_seq(w, i, wlen, "gn"))) {
            emit_ph(out, outlen, o, "N"); i += 2; continue;
        }
        if (i == 0 && match_seq(w, i, wlen, "wr")) {
            emit_ph(out, outlen, o, "R"); i += 2; continue;
        }
        if (rem == 2 && match_seq(w, i, wlen, "mb")) {
            emit_ph(out, outlen, o, "M"); i += 2; continue;
        }
        if (match_seq(w, i, wlen, "ph"))    { emit_ph(out, outlen, o, "F");       i += 2; continue; }
        if (match_seq(w, i, wlen, "sh"))    { emit_ph(out, outlen, o, "SH");      i += 2; continue; }
        if (match_seq(w, i, wlen, "ch"))    { emit_ph(out, outlen, o, "CH");      i += 2; continue; }
        if (match_seq(w, i, wlen, "th"))    { emit_ph(out, outlen, o, (i == 0 && wlen <= 4) ? "DH" : "TH"); i += 2; continue; }
        if (match_seq(w, i, wlen, "wh"))    { emit_ph(out, outlen, o, "W");       i += 2; continue; }
        if (match_seq(w, i, wlen, "ng"))    { emit_ph(out, outlen, o, "NG");      i += 2; continue; }
        if (match_seq(w, i, wlen, "ck"))    { emit_ph(out, outlen, o, "K");       i += 2; continue; }
        if (match_seq(w, i, wlen, "qu"))    { emit_ph(out, outlen, o, "K W");     i += 2; continue; }
        if (match_seq(w, i, wlen, "ee") || match_seq(w, i, wlen, "ea") || match_seq(w, i, wlen, "ie")) {
            emit_ph(out, outlen, o, "IY"); i += 2; continue;
        }
        if (match_seq(w, i, wlen, "oo") || match_seq(w, i, wlen, "ew")) {
            emit_ph(out, outlen, o, "UW"); i += 2; continue;
        }
        if (match_seq(w, i, wlen, "ou"))    { emit_ph(out, outlen, o, "AW");      i += 2; continue; }
        if (match_seq(w, i, wlen, "ow"))    { emit_ph(out, outlen, o, (i + 2 == wlen) ? "OW" : "AW"); i += 2; continue; }
        if (match_seq(w, i, wlen, "oi") || match_seq(w, i, wlen, "oy")) { emit_ph(out, outlen, o, "OY"); i += 2; continue; }
        if (match_seq(w, i, wlen, "ai") || match_seq(w, i, wlen, "ay")) { emit_ph(out, outlen, o, "EY"); i += 2; continue; }
        if (match_seq(w, i, wlen, "au") || match_seq(w, i, wlen, "aw")) { emit_ph(out, outlen, o, "AO"); i += 2; continue; }
        if (match_seq(w, i, wlen, "oa"))    { emit_ph(out, outlen, o, "OW");      i += 2; continue; }
        if (match_seq(w, i, wlen, "ar"))    { emit_ph(out, outlen, o, "AA R");    i += 2; continue; }
        if (match_seq(w, i, wlen, "er") || match_seq(w, i, wlen, "ir") || match_seq(w, i, wlen, "ur")) {
            emit_ph(out, outlen, o, "ER"); i += 2; continue;
        }
        if (match_seq(w, i, wlen, "or"))    { emit_ph(out, outlen, o, "AO R");    i += 2; continue; }

        if (silent_e && i == wlen - 1) break;
        if (!is_vowel_ch(c) && c == nx) { i++; continue; }

        BOOL magic = (silent_e && i == wlen - 3);
        switch (c) {
            case 'a': emit_ph(out, outlen, o, magic ? "EY" : (i == wlen - 1 ? "AH" : "AE")); break;
            case 'e': emit_ph(out, outlen, o, magic ? "IY" : (i == wlen - 1 && wlen > 2 ? "IY" : "EH")); break;
            case 'i': emit_ph(out, outlen, o, magic ? "AY" : "IH"); break;
            case 'o': emit_ph(out, outlen, o, magic ? "OW" : "AA"); break;
            case 'u': emit_ph(out, outlen, o, magic ? "UW" : "AH"); break;
            case 'y': emit_ph(out, outlen, o, (i == 0) ? "Y" : (wlen <= 3 ? "AY" : "IY")); break;
            case 'b': emit_ph(out, outlen, o, "B"); break;
            case 'c': emit_ph(out, outlen, o, (nx == 'e' || nx == 'i' || nx == 'y') ? "S" : "K"); break;
            case 'd': emit_ph(out, outlen, o, "D"); break;
            case 'f': emit_ph(out, outlen, o, "F"); break;
            case 'g':
                if ((nx == 'e' || nx == 'i' || nx == 'y') &&
                    !(hard_g && i == 0) && !(hard_bg && i == 2))
                    emit_ph(out, outlen, o, "JH");
                else
                    emit_ph(out, outlen, o, "G");
                break;
            case 'h': emit_ph(out, outlen, o, "HH"); break;
            case 'j': emit_ph(out, outlen, o, "JH"); break;
            case 'k': emit_ph(out, outlen, o, "K"); break;
            case 'l': emit_ph(out, outlen, o, "L"); break;
            case 'm': emit_ph(out, outlen, o, "M"); break;
            case 'n': emit_ph(out, outlen, o, "N"); break;
            case 'p': emit_ph(out, outlen, o, "P"); break;
            case 'q': emit_ph(out, outlen, o, "K"); break;
            case 'r': emit_ph(out, outlen, o, "R"); break;
            case 's':
                if (rem == 1 && i > 0 && !is_voiceless_ch(w[i - 1]) && to_lower_ch(w[i - 1]) != 's')
                    emit_ph(out, outlen, o, "Z");
                else
                    emit_ph(out, outlen, o, "S");
                break;
            case 't': emit_ph(out, outlen, o, "T"); break;
            case 'v': emit_ph(out, outlen, o, "V"); break;
            case 'w': emit_ph(out, outlen, o, "W"); break;
            case 'x': emit_ph(out, outlen, o, "K S"); break;
            case 'z': emit_ph(out, outlen, o, "Z"); break;
            default: break;
        }
        i++;
    }
}

LONG narrator_translate_english(const char *in, LONG inlen, char *out, LONG outlen) {
    if (!in || !out || outlen <= 2) return -1;
    if (inlen <= 0) inlen = (LONG)wb_strlen(in);
    LONG o = 0;
    LONG i = 0;
    while (i < inlen && o + 4 < outlen) {
        char c = in[i];
        /* Version prefix: v0.7 -> version zero point seven */
        if (to_lower_ch(c) == 'v' && i + 1 < inlen && in[i + 1] >= '0' && in[i + 1] <= '9' &&
            (i == 0 || !is_alpha_ch(in[i - 1]))) {
            emit_ph(out, outlen, &o, "V ER ZH AH N");
            emit_str(out, outlen, &o, "  ");
            i++;
        } else if (is_alpha_ch(c)) {
            LONG start = i;
            while (i < inlen && is_alpha_ch(in[i])) i++;
            translate_word(in + start, (int)(i - start), out, outlen, &o);
        } else if (c >= '0' && c <= '9') {
            LONG dstart = i;
            while (i < inlen && in[i] >= '0' && in[i] <= '9') i++;
            LONG dlen = i - dstart;
            BOOL is_dec = ((i < inlen && in[i] == '.' && i + 1 < inlen && in[i + 1] >= '0' && in[i + 1] <= '9') ||
                           (dstart > 0 && in[dstart - 1] == '.'));
            if (dlen == 2 && !is_dec) {
                int val = (in[dstart] - '0') * 10 + (in[dstart + 1] - '0');
                if (val >= 10 && val <= 19) {
                    emit_ph(out, outlen, &o, g_teen_ph[val - 10]);
                } else if (val >= 20 && val <= 99) {
                    emit_ph(out, outlen, &o, g_tens_ph[(val / 10) - 2]);
                    if (val % 10) emit_ph(out, outlen, &o, g_digit_ph[val % 10]);
                } else {
                    emit_ph(out, outlen, &o, g_digit_ph[in[dstart] - '0']);
                    emit_ph(out, outlen, &o, g_digit_ph[in[dstart + 1] - '0']);
                }
            } else {
                for (LONG k = dstart; k < i; k++) emit_ph(out, outlen, &o, g_digit_ph[in[k] - '0']);
            }
        } else if (c == '.' && i > 0 && i + 1 < inlen &&
                   in[i - 1] >= '0' && in[i - 1] <= '9' &&
                   in[i + 1] >= '0' && in[i + 1] <= '9') {
            emit_str(out, outlen, &o, "  P OY N T  ");
            i++;
        } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (o > 0 && out[o - 1] != ' ' && out[o - 1] != ',' && out[o - 1] != '.' && out[o - 1] != '?') {
                emit_str(out, outlen, &o, "  ");
            }
            i++;
        } else if (c == ',' || c == ';' || c == ':') {
            emit_str(out, outlen, &o, ",  "); i++;
        } else if (c == '.' || c == '!') {
            emit_str(out, outlen, &o, ".  "); i++;
        } else if (c == '?') {
            emit_str(out, outlen, &o, "?  "); i++;
        } else {
            i++;
        }
    }
    while (o > 0 && out[o - 1] == ' ') o--;
    out[o] = '\0';
    return 0;
}

/* ==================== Phoneme Sequence Parser & Prosody ==================== */
#define MAX_PH_SEQ 192

typedef struct ph_ev {
    const ph_def_t *def;
    uint32_t dur_samp;
    uint8_t  stress;     /* 0..9 (3=default, >=4 primary, <=2 unstressed) */
    uint8_t  word_id;
    uint8_t  explicit_s;
    uint8_t  pad;
} ph_ev_t;

static int push_ev(ph_ev_t *seq, int n, int max_seq, const ph_def_t *def,
                   uint32_t dur_ms, int speed_pct, uint8_t stress, uint8_t wid, uint8_t exp_s) {
    if (!def || n >= max_seq) return n;
    uint32_t dur = (dur_ms * 16U * 100U) / (uint32_t)speed_pct;
    if (dur < 160U) dur = 160U;
    seq[n].def = def;
    seq[n].dur_samp = dur;
    seq[n].stress = stress;
    seq[n].word_id = wid;
    seq[n].explicit_s = exp_s;
    seq[n].pad = 0;
    return n + 1;
}

static int parse_ph_seq(const char *s, int speed_pct, ph_ev_t *seq, int max_seq, BOOL *is_question) {
    int n = 0;
    BOOL q = FALSE;
    uint8_t wid = 1;
    const char *p = s;

    while (p && *p && n < max_seq) {
        int spaces = 0;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
            spaces++; p++;
        }
        if (spaces >= 2 && n > 0 && seq[n - 1].def->kind != PH_SIL) {
            wid++;
            n = push_ev(seq, n, max_seq, &g_ph_tab[1], 40U, speed_pct, 3, 0, 0);
        }
        if (!*p || n >= max_seq) break;

        if (*p == '-') { p++; continue; }
        if (*p == '#') {
            wid++;
            n = push_ev(seq, n, max_seq, &g_ph_tab[0], 110U, speed_pct, 3, 0, 0);
            p++; continue;
        }
        if (*p == ',') {
            wid++;
            n = push_ev(seq, n, max_seq, &g_ph_tab[2], 150U, speed_pct, 3, 0, 0);
            p++; continue;
        }
        if (*p == '.' || *p == '!') {
            wid++;
            n = push_ev(seq, n, max_seq, &g_ph_tab[3], 220U, speed_pct, 3, 0, 0);
            p++; continue;
        }
        if (*p == '?') {
            wid++; q = TRUE;
            n = push_ev(seq, n, max_seq, &g_ph_tab[3], 220U, speed_pct, 3, 0, 0);
            p++; continue;
        }

        /* Classic Amiga slash escapes: /H -> HH, /C -> CH */
        if (*p == '/' && p[1]) {
            char c2 = (char)(to_lower_ch(p[1]) - 32);
            const ph_def_t *def = (c2 == 'H') ? find_ph("HH") : (c2 == 'C') ? find_ph("CH") : NULL;
            p += 2;
            uint8_t st = 3, ex = 0;
            if (*p >= '0' && *p <= '9') { st = (uint8_t)(*p - '0'); ex = 1; p++; }
            if (def) n = push_ev(seq, n, max_seq, def, def->dur_ms, speed_pct, st, wid, ex);
            continue;
        }

        if (is_alpha_ch(*p)) {
            char a = (char)(to_lower_ch(p[0]) - 32);
            char b = (p[1] && is_alpha_ch(p[1])) ? (char)(to_lower_ch(p[1]) - 32) : '\0';
            const ph_def_t *def = NULL;
            const ph_def_t *def2 = NULL;
            uint32_t dur_ov = 0;
            uint8_t st = 3, ex = 0;
            int adv = 1;

            if (b) {
                char k2[3] = { a, b, '\0' };
                /* Amiga narrator digraph aliases */
                if      (a == 'A' && b == 'X') { def = find_ph("AH"); st = 1; ex = 1; adv = 2; }
                else if (a == 'I' && b == 'X') { def = find_ph("IH"); st = 1; ex = 1; adv = 2; }
                else if (a == 'O' && b == 'H') { def = find_ph("AO"); adv = 2; }
                else if (a == 'W' && b == 'H') { def = find_ph("W");  adv = 2; }
                else if (a == 'D' && b == 'X') { def = find_ph("D");  dur_ov = 32U; adv = 2; }
                else if (a == 'N' && b == 'X') { def = find_ph("NG"); adv = 2; }
                else if (a == 'Y' && b == 'X') { def = find_ph("Y");  adv = 2; }
                else if (a == 'W' && b == 'X') { def = find_ph("W");  adv = 2; }
                else if (a == 'R' && b == 'X') { def = find_ph("R");  adv = 2; }
                else if (a == 'L' && b == 'X') { def = find_ph("L");  adv = 2; }
                else if (a == 'U' && b == 'L') { def = find_ph("AH"); def2 = find_ph("L"); adv = 2; }
                else if (a == 'U' && b == 'M') { def = find_ph("AH"); def2 = find_ph("M"); adv = 2; }
                else if (a == 'U' && b == 'N') { def = find_ph("AH"); def2 = find_ph("N"); adv = 2; }
                else if (a == 'Q' && b == 'X') { def = &g_ph_tab[1];  dur_ov = 25U; adv = 2; }
                else {
                    def = find_ph(k2);
                    if (def) adv = 2;
                }
            }
            if (!def) {
                char k1[3] = { a, '\0', '\0' };
                if (a == 'H')      { def = find_ph("HH"); adv = 1; }
                else if (a == 'Q') { def = &g_ph_tab[1]; dur_ov = 25U; adv = 1; }
                else               { def = find_ph(k1); adv = 1; }
            }
            p += adv;
            if (!def) continue;
            if (*p >= '0' && *p <= '9') { st = (uint8_t)(*p - '0'); ex = 1; p++; }
            if (def2) {
                n = push_ev(seq, n, max_seq, def, 40U, speed_pct, 1, wid, 1);
                n = push_ev(seq, n, max_seq, def2, def2->dur_ms, speed_pct, st, wid, ex);
            } else {
                n = push_ev(seq, n, max_seq, def, dur_ov ? dur_ov : def->dur_ms, speed_pct, st, wid, ex);
            }
            continue;
        }
        p++;
    }

    /* Automatic word stress for words with no explicit stress digits */
    int i = 0;
    while (i < n) {
        if (seq[i].def->kind == PH_SIL || seq[i].word_id == 0) { i++; continue; }
        int j = i;
        int has_exp = 0, first_v = -1, non_schwa_v = -1;
        while (j < n && seq[j].word_id == seq[i].word_id && seq[j].def->kind != PH_SIL) {
            if (seq[j].explicit_s) has_exp = 1;
            if (seq[j].def->kind == PH_VOWEL) {
                if (first_v < 0) first_v = j;
                if (non_schwa_v < 0 && !(seq[j].def->sym[0] == 'A' && seq[j].def->sym[1] == 'H')) {
                    non_schwa_v = j;
                }
            }
            j++;
        }
        if (!has_exp && (j - i) >= 3) {
            int sv = (non_schwa_v >= 0) ? non_schwa_v : first_v;
            if (sv >= 0) seq[sv].stress = 4;
        }
        i = j;
    }

    /* Apply stress duration scaling & +18% pre-pausal lengthening */
    for (int k = 0; k < n; k++) {
        if (seq[k].def->kind == PH_SIL) continue;
        if (seq[k].stress >= 4) {
            seq[k].dur_samp = (seq[k].dur_samp * 122U) / 100U;
        } else if (seq[k].stress <= 2) {
            seq[k].dur_samp = (seq[k].dur_samp * 80U) / 100U;
        }
        if (k + 1 == n || seq[k + 1].def->kind == PH_SIL) {
            seq[k].dur_samp = (seq[k].dur_samp * 118U) / 100U;
        }
        if (seq[k].dur_samp < 160U) seq[k].dur_samp = 160U;
    }

    if (is_question) *is_question = q;
    return n;
}

/* ==================== Glottal Source & Coarticulation Helpers ==================== */
static float lerpf(float a, float b, float t) {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    return a + (b - a) * t;
}

/* Analytical Klatt/Rosenberg glottal flow derivative with exact zero cycle integral */
static float glottal_sample(float p, BOOL female) {
    float oq = female ? 0.60f : 0.54f;
    float tp = female ? 0.42f : 0.38f;
    float ta = 0.014f;
    if (p < tp) {
        float a_open = ((oq - tp) + 0.25f * NS_PI * ta) / tp;
        return a_open * ns_sinf(NS_PI * p / tp);
    } else if (p < oq) {
        return -ns_sinf(0.5f * NS_PI * (p - tp) / (oq - tp));
    } else if (p < oq + ta) {
        return -(1.0f - (p - oq) / ta);
    }
    return 0.0f;
}

/* Compute context-adapted consonant locus formants (velars track adjacent vowel F2) */
static void consonant_locus(const ph_def_t *c, const ph_def_t *adj,
                            float *f1, float *f2, float *f3, float *burst_ff1) {
    *f1 = (float)c->f1;
    *f2 = (float)c->f2;
    *f3 = (float)c->f3;
    if (burst_ff1) *burst_ff1 = (float)c->ff1;
    if (c->place == PLACE_VELAR && adj && (adj->kind == PH_VOWEL || adj->kind == PH_SONOR)) {
        float vf2 = (float)adj->f2;
        float lf2 = ns_clampf(vf2 * 0.85f + 250.0f, 1150.0f, 2350.0f);
        *f2 = lf2;
        *f3 = ns_clampf(lf2 + 350.0f, 2000.0f, 2700.0f);
        if (burst_ff1) *burst_ff1 = ns_clampf(lf2 + 150.0f, 1400.0f, 2800.0f);
    }
}

static int32_t soft_clip16(float s) {
    if (s > 24000.0f) {
        float e = s - 24000.0f;
        s = 24000.0f + (e * 8000.0f) / (e + 16000.0f);
    } else if (s < -24000.0f) {
        float e = -s - 24000.0f;
        s = -(24000.0f + (e * 8000.0f) / (e + 16000.0f));
    }
    if (s > 32767.0f) return 32767;
    if (s < -32768.0f) return -32768;
    return (int32_t)(s >= 0.0f ? (s + 0.5f) : (s - 0.5f));
}

ULONG narrator_synth_phonemes_ex(const char *phonemes, int pitch_pct, int speed_pct,
                                 BOOL female, int mode, int volume_64,
                                 int16_t *pcm_out, ULONG max_samples) {
    if (!phonemes || !phonemes[0] || !pcm_out || max_samples == 0U) return 0U;
    if (pitch_pct < 50) pitch_pct = 50;
    if (pitch_pct > 200) pitch_pct = 200;
    if (speed_pct < 50) speed_pct = 50;
    if (speed_pct > 200) speed_pct = 200;
    if (volume_64 < 0) volume_64 = 0;
    if (volume_64 > 64) volume_64 = 64;

    ph_ev_t *seq = (ph_ev_t *)wb_zalloc(sizeof(ph_ev_t) * MAX_PH_SEQ);
    if (!seq) return 0U;
    BOOL is_question = FALSE;
    int nph = parse_ph_seq(phonemes, speed_pct, seq, MAX_PH_SEQ, &is_question);
    if (nph <= 0) { wb_free(seq); return 0U; }

    uint32_t total_samp = 0U;
    for (int i = 0; i < nph; i++) total_samp += seq[i].dur_samp;
    if (total_samp == 0U) { wb_free(seq); return 0U; }

    float base_f0 = (float)(((female ? 205U : 118U) * (uint32_t)pitch_pct) / 100U);
    base_f0 = ns_clampf(base_f0, 60.0f, 400.0f);
    float f_scale = female ? 1.15f : 1.0f;
    float vol_gain = (float)volume_64 / 64.0f;
    float breath_amt = female ? 0.045f : 0.025f;

    ns_res_t r1, r2, r3, r4, r5, rnp;
    ns_antires_t rnz;
    ns_bp_t rf1, rf2;
    wb_memset(&r1, 0, sizeof(r1));
    wb_memset(&r2, 0, sizeof(r2));
    wb_memset(&r3, 0, sizeof(r3));
    wb_memset(&r4, 0, sizeof(r4));
    wb_memset(&r5, 0, sizeof(r5));
    wb_memset(&rnp, 0, sizeof(rnp));
    wb_memset(&rnz, 0, sizeof(rnz));
    wb_memset(&rf1, 0, sizeof(rf1));
    wb_memset(&rf2, 0, sizeof(rf2));
    res_set(&r4, 3500.0f * f_scale, 250.0f);
    res_set(&r5, 4500.0f * f_scale, 350.0f);
    res_set(&rnp, 250.0f, 70.0f);
    antires_set(&rnz, 1200.0f, 200.0f);

    float glot_ph = 0.0f;
    float prev_casc = 0.0f;
    float dc_x = 0.0f, dc_y = 0.0f;
    float av_s = 0.0f, af_s = 0.0f, ah_s = 0.0f, nasal_s = 0.0f;
    uint32_t lfsr = 0xACE13579U;
    ULONG out_idx = 0U;
    uint32_t g_pos = 0U;
    const float slew = 0.025f; /* ~2.5 ms exponential smoothing (no inter-voiced dips) */

    for (int idx = 0; idx < nph && out_idx < max_samples; idx++) {
        const ph_def_t *prv = (idx > 0) ? seq[idx - 1].def : &g_ph_tab[0];
        const ph_def_t *cur = seq[idx].def;
        const ph_def_t *nxt = (idx + 1 < nph) ? seq[idx + 1].def : &g_ph_tab[0];
        uint32_t dur = seq[idx].dur_samp;
        uint8_t stress = seq[idx].stress;
        BOOL is_hh = (cur->sym[0] == 'H' && cur->sym[1] == 'H');
        BOOL next_is_vowel_or_son = (nxt->kind == PH_VOWEL || nxt->kind == PH_SONOR || nxt->kind == PH_NASAL);
        const ph_def_t *adj_v = (nxt->kind == PH_VOWEL || nxt->kind == PH_SONOR) ? nxt : prv;

        /* Precompute incoming/outgoing consonant loci for bidirectional coarticulation */
        float in_f1 = 0, in_f2 = 0, in_f3 = 0;
        float out_f1 = 0, out_f2 = 0, out_f3 = 0;
        float cur_burst_ff1 = (float)cur->ff1;
        float c_dummy1, c_dummy2, c_dummy3;
        BOOL has_in_tr = (cur->kind == PH_VOWEL || cur->kind == PH_SONOR) &&
                         (prv->kind != PH_SIL && prv->kind != PH_VOWEL);
        BOOL has_out_tr = (cur->kind == PH_VOWEL || cur->kind == PH_SONOR) &&
                          (nxt->kind != PH_SIL && nxt->kind != PH_VOWEL);
        if (has_in_tr)  consonant_locus(prv, cur, &in_f1, &in_f2, &in_f3, NULL);
        if (has_out_tr) consonant_locus(nxt, cur, &out_f1, &out_f2, &out_f3, NULL);
        if (cur->place == PLACE_VELAR) consonant_locus(cur, adj_v, &c_dummy1, &c_dummy2, &c_dummy3, &cur_burst_ff1);

        uint32_t in_len  = (prv->kind == PH_STOP || prv->kind == PH_SONOR || prv->kind == PH_AFFR) ? 576U : 416U; /* 36/26 ms */
        uint32_t out_len = 416U; /* 26 ms */
        if (in_len > dur / 2U)  in_len = dur / 2U;
        if (out_len > dur / 2U) out_len = dur / 2U;

        if (cur->fnz > 0U) antires_set(&rnz, (float)cur->fnz * f_scale, (float)cur->bnz);

        for (uint32_t pos = 0U; pos < dur && out_idx < max_samples; pos += 32U, g_pos += 32U) {
            uint32_t blk = dur - pos;
            if (blk > 32U) blk = 32U;
            if (out_idx + blk > max_samples) blk = (uint32_t)(max_samples - out_idx);

            /* Base formant targets */
            float cf1 = (float)cur->f1;
            float cf2 = (float)cur->f2;
            float cf3 = (float)cur->f3;

            if (cur->place == PLACE_VELAR && (cur->kind == PH_STOP || cur->kind == PH_NASAL)) {
                consonant_locus(cur, adj_v, &cf1, &cf2, &cf3, &cur_burst_ff1);
            }

            /* HH coarticulates directly toward following vowel across its entire duration */
            if (is_hh && (nxt->kind == PH_VOWEL || nxt->kind == PH_SONOR)) {
                float t = (float)pos / (float)(dur ? dur : 1U);
                cf1 = lerpf((float)nxt->f1 * 1.05f, (float)nxt->f1, t);
                cf2 = lerpf((float)nxt->f2, (float)nxt->f2, t);
                cf3 = lerpf((float)nxt->f3, (float)nxt->f3, t);
            }

            /* Diphthong internal glide */
            if (cur->tf1 != 0U) {
                uint32_t gstart = dur / 4U;
                if (pos > gstart && dur > gstart) {
                    float t = (float)(pos - gstart) / (float)(dur - gstart);
                    cf1 = lerpf(cf1, (float)cur->tf1, t);
                    cf2 = lerpf(cf2, (float)cur->tf2, t);
                    cf3 = lerpf(cf3, (float)cur->tf3, t);
                }
            }

            /* Incoming CV formant transition from predecessor locus */
            if (has_in_tr && pos < in_len && in_len > 0U) {
                float t = (float)pos / (float)in_len;
                cf1 = lerpf(in_f1, cf1, t);
                cf2 = lerpf(in_f2, cf2, t);
                cf3 = lerpf(in_f3, cf3, t);
            }

            /* Outgoing VC formant transition toward successor locus */
            if (has_out_tr && pos + out_len > dur && out_len > 0U) {
                float t = (float)((pos + out_len) - dur) / (float)out_len;
                cf1 = lerpf(cf1, out_f1, t);
                cf2 = lerpf(cf2, out_f2, t);
                cf3 = lerpf(cf3, out_f3, t);
            }

            /* Stop VOT formant glide toward next vowel */
            if (cur->kind == PH_STOP && next_is_vowel_or_son) {
                uint32_t c_end = (cur->av > 0) ? ((dur * 55U) / 100U) : ((dur * 48U) / 100U);
                if (pos >= c_end && dur > c_end) {
                    float t = (float)(pos - c_end) / (float)(dur - c_end);
                    cf1 = lerpf(cf1, (float)nxt->f1, t * 0.65f);
                    cf2 = lerpf(cf2, (float)nxt->f2, t * 0.65f);
                    cf3 = lerpf(cf3, (float)nxt->f3, t * 0.65f);
                }
            }

            /* Female vocal tract scaling (+15..18%) */
            if (female && cur->kind != PH_FRIC) {
                cf1 *= 1.16f; cf2 *= 1.18f; cf3 *= 1.15f;
            }

            res_set(&r1, cf1, (float)cur->b1);
            res_set(&r2, cf2, (float)cur->b2);
            res_set(&r3, cf3, (float)cur->b3);
            bp_set(&rf1, cur_burst_ff1, (float)cur->fb1);
            bp_set(&rf2, (float)cur->ff2, (float)cur->fb2);

            /* Phrase intonation + stress accent (flat in ROBOTICF0 mode) */
            float f0 = base_f0;
            if (mode != NARRATOR_MODE_ROBOTIC) {
                float prog = (float)g_pos / (float)(total_samp ? total_samp : 1U);
                f0 = base_f0 * (1.12f - 0.22f * prog);
                if (stress >= 4) f0 *= 1.14f;
                else if (stress <= 2) f0 *= 0.95f;
                if (is_question && prog > 0.70f) {
                    f0 += base_f0 * (prog - 0.70f) * 1.15f;
                }
                f0 = ns_clampf(f0, 55.0f, 440.0f);
            }
            float f0_inc = f0 * NS_INV_SR;

            /* Target AV / AF / AH / Nasal gains */
            float t_av = (float)cur->av / 255.0f;
            float t_af = (float)cur->af / 255.0f;
            float t_ah = (float)cur->ah / 255.0f;
            float t_nasal = (cur->kind == PH_NASAL) ? 1.0f : 0.0f;

            if (cur->kind == PH_STOP) {
                if (cur->av == 0) {
                    /* Voiceless P/T/K: clean closure -> crisp burst -> VOT aspiration */
                    uint32_t closure = (dur * 48U) / 100U;
                    uint32_t burst   = (dur * 62U) / 100U;
                    if (pos < closure) {
                        t_av = 0.0f; t_af = 0.0f; t_ah = 0.0f;
                    } else if (pos < burst) {
                        t_av = 0.0f;
                        t_af = ((pos - closure) < 40U) ? (t_af * 1.5f) : t_af;
                        t_ah = t_ah * 0.55f;
                    } else {
                        t_av = 0.0f; t_af = 0.0f;
                        t_ah = next_is_vowel_or_son ? t_ah : (t_ah * 0.40f);
                    }
                } else {
                    /* Voiced B/D/G: soft voice bar -> crisp voiced burst -> rapid voice ramp */
                    uint32_t closure = (dur * 55U) / 100U;
                    uint32_t burst   = (dur * 73U) / 100U;
                    if (pos < closure) {
                        t_av = 0.25f; t_af = 0.0f; t_ah = 0.0f;
                        res_set(&r1, 200.0f * f_scale, 90.0f);
                    } else if (pos < burst) {
                        t_av = 0.45f;
                        t_af = ((pos - closure) < 40U) ? (t_af * 1.4f) : t_af;
                        t_ah = 0.0f;
                    } else {
                        float rt = (float)(pos - burst) / (float)((dur > burst) ? (dur - burst) : 1U);
                        t_av = lerpf(0.45f, 0.85f, rt);
                        t_af = 0.0f; t_ah = 0.0f;
                    }
                }
            } else if (cur->kind == PH_AFFR) {
                uint32_t closure = (dur * (cur->av > 0 ? 30U : 35U)) / 100U;
                if (pos < closure) {
                    t_av = (cur->av > 0) ? 0.22f : 0.0f;
                    t_af = 0.0f; t_ah = 0.0f;
                }
            } else if (cur->kind == PH_SIL) {
                t_av = 0.0f; t_af = 0.0f; t_ah = 0.0f;
            }

            for (uint32_t i = 0U; i < blk; i++) {
                av_s    += (t_av    - av_s)    * slew;
                af_s    += (t_af    - af_s)    * slew;
                ah_s    += (t_ah    - ah_s)    * slew;
                nasal_s += (t_nasal - nasal_s) * slew;

                /* LFSR zero-mean white noise in [-1, 1] */
                uint32_t bit = ((lfsr >> 0) ^ (lfsr >> 2) ^ (lfsr >> 3) ^ (lfsr >> 5)) & 1U;
                lfsr = (lfsr >> 1) | (bit << 31);
                float noise = ((float)((int32_t)(lfsr & 0xFFFFU) - 32768)) * (1.0f / 32768.0f);

                float glot = glottal_sample(glot_ph, female);
                glot_ph += f0_inc;
                if (glot_ph >= 1.0f) glot_ph -= 1.0f;

                /* Cascade vocal tract path */
                float src_v = (glot + noise * breath_amt) * av_s * 0.32f + noise * ah_s * 0.36f;
                if (nasal_s > 0.001f) {
                    float ns_v = antires_tick(&rnz, res_tick(&rnp, src_v)) * 0.30f;
                    src_v = lerpf(src_v, ns_v, nasal_s);
                }
                float c = res_tick(&r1, src_v);
                c = res_tick(&r2, c);
                c = res_tick(&r3, c);
                c = res_tick(&r4, c);
                c = res_tick(&r5, c);

                /* Lip radiation pre-emphasis (+6 dB/oct lift so F2/F3/F4 are clear) */
                float rad = c - 0.96f * prev_casc;
                prev_casc = c;

                /* Dual-band parallel fricative / stop-burst path (opposite signs avoid notch) */
                float fric = 0.0f;
                if (af_s > 0.001f) {
                    float f1p = bp_tick(&rf1, noise);
                    float f2p = bp_tick(&rf2, noise);
                    fric = (f1p * 0.75f - f2p * 0.45f) * af_s * 0.95f;
                }

                float mix = rad * 76000.0f + fric * 20000.0f;

                /* Utterance-only edge fade (5 ms in, 10 ms out — zero inter-voiced chops!) */
                ULONG g_samp = out_idx;
                if (g_samp < 80U) mix *= (float)g_samp / 80.0f;
                else if (g_samp + 160U > total_samp && total_samp > 160U) {
                    float rem = (float)((total_samp > g_samp) ? (total_samp - g_samp) : 0U);
                    mix *= rem / 160.0f;
                }

                /* 1-pole DC blocker */
                dc_y = mix - dc_x + 0.995f * dc_y;
                dc_x = mix;
                pcm_out[out_idx++] = (int16_t)soft_clip16(dc_y * vol_gain);
            }
        }
    }

    wb_free(seq);
    return out_idx;
}

ULONG narrator_synth_phonemes(const char *phonemes, int pitch_pct, int speed_pct,
                              BOOL female, int16_t *pcm_out, ULONG max_samples) {
    return narrator_synth_phonemes_ex(phonemes, pitch_pct, speed_pct, female,
                                      NARRATOR_MODE_NATURAL, 64, pcm_out, max_samples);
}

ULONG narrator_synth_text(const char *text, int pitch_pct, int speed_pct,
                          BOOL female, int16_t *pcm_out, ULONG max_samples) {
    char ph[768];
    wb_memset(ph, 0, sizeof(ph));
    if (narrator_translate_english(text, 0, ph, (LONG)sizeof(ph)) != 0 || !ph[0]) {
        return 0U;
    }
    return narrator_synth_phonemes(ph, pitch_pct, speed_pct, female, pcm_out, max_samples);
}

void narrator_play_pcm16(const int16_t *pcm, ULONG count, ULONG rate) {
#ifdef PFS3_FREESTANDING
    if (!pcm || count == 0U) return;
    if (rate < 4000U || rate > 48000U) rate = NARRATOR_SAMPLE_RATE;
    ULONG bytes = count * 2U;
    UBYTE *le = (UBYTE *)wb_malloc(bytes);
    if (!le) return;
    for (ULONG i = 0U; i < count; i++) {
        uint16_t u = (uint16_t)pcm[i];
        le[i * 2U]      = (UBYTE)(u & 0xFFU);
        le[i * 2U + 1U] = (UBYTE)((u >> 8) & 0xFFU);
    }
    pv_w32(KPV_AUD_BASE + 0x04, rate);
    pv_w32(KPV_AUD_BASE + 0x08, (1U << 8) | 16U); /* 1 ch, 16-bit LE */
    pv_w32(KPV_AUD_BASE + 0x00, 1); /* open */
    pv_w32(KPV_AUD_BASE + 0x0C, k68_pv_buf_to_pa(le));
    pv_w32(KPV_AUD_BASE + 0x10, bytes);
    pv_w32(KPV_AUD_BASE + 0x00, 2); /* write_pcm */
    pv_w32(KPV_AUD_BASE + 0x00, 3); /* close */
    wb_free(le);
#else
    (void)pcm; (void)count; (void)rate;
#endif
}
