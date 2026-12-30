#define _GNU_SOURCE
#include "aw_common.h"
#include "aw_media.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <lexbor/html/parser.h>
#include <lexbor/html/interfaces/document.h>
#include <lexbor/dom/interfaces/node.h>
#include <lexbor/dom/interfaces/element.h>
#include <lexbor/dom/interfaces/attr.h>
#include <lexbor/dom/interfaces/text.h>
#include "aw_fast_ascii.h"

/* ==================== Slab Arena ==================== */
void *aw_arena_alloc(aw_arena_t *a, size_t n) {
    if (!a || n == 0) return NULL;
    size_t aligned = (n + 3U) & ~3U;
    aw_arena_slab_t *s = a->head;
    if (!s || s->cap - s->used < aligned) {
        size_t cap = aligned > 4096U ? aligned : 4096U;
        s = (aw_arena_slab_t *)malloc(sizeof(aw_arena_slab_t) + cap);
        if (!s) return NULL;
        s->next = a->head;
        s->used = 0;
        s->cap = cap;
        a->head = s;
        a->total_bytes += sizeof(aw_arena_slab_t) + cap;
    }
    void *ptr = s->data + s->used;
    s->used += aligned;
    return ptr;
}

char *aw_arena_strdup_n(aw_arena_t *a, const char *s, size_t len) {
    if (!a || !s || len == 0) return NULL;
    char *p = (char *)aw_arena_alloc(a, len + 1U);
    if (!p) return NULL;
    memcpy(p, s, len);
    p[len] = 0;
    return p;
}

char *aw_arena_strdup(aw_arena_t *a, const char *s) {
    if (!s || !s[0]) return NULL;
    return aw_arena_strdup_n(a, s, strlen(s));
}

void aw_arena_free(aw_arena_t *a) {
    if (!a) return;
    aw_arena_slab_t *s = a->head;
    while (s) {
        aw_arena_slab_t *nx = s->next;
        free(s);
        s = nx;
    }
    a->head = NULL;
    a->total_bytes = 0;
}

/* ==================== Dynamic Tab Arrays ==================== */
static int aw_cap_nodes(aw_app_t *app) { return (app && app->max_nodes > 0) ? app->max_nodes : AW_MAX_NODES_DEF; }
static int aw_cap_rules(aw_app_t *app) { return (app && app->max_rules > 0) ? app->max_rules : AW_MAX_RULES_DEF; }
static int aw_cap_boxes(aw_app_t *app) { return (app && app->max_boxes > 0) ? app->max_boxes : AW_MAX_BOXES_DEF; }

static bool aw_ensure_nodes(aw_app_t *app, aw_tab_t *tab) {
    int limit = aw_cap_nodes(app);
    if (tab->node_count >= limit) return false;
    if (tab->node_count < tab->node_cap) return true;
    int nc = tab->node_cap ? tab->node_cap * 2 : 64;
    if (nc > limit) nc = limit;
    aw_dom_node_t *np = (aw_dom_node_t *)realloc(tab->nodes, (size_t)nc * sizeof(aw_dom_node_t));
    if (!np) return false;
    tab->nodes = np;
    tab->node_cap = nc;
    return true;
}

static bool aw_ensure_rules(aw_app_t *app, aw_tab_t *tab) {
    int limit = aw_cap_rules(app);
    if (tab->rule_count >= limit) return false;
    if (tab->rule_count < tab->rule_cap) return true;
    int nc = tab->rule_cap ? tab->rule_cap * 2 : 64;
    if (nc > limit) nc = limit;
    aw_css_rule_t *rp = (aw_css_rule_t *)realloc(tab->rules, (size_t)nc * sizeof(aw_css_rule_t));
    if (!rp) return false;
    tab->rules = rp;
    tab->rule_cap = nc;
    return true;
}

static bool aw_ensure_boxes(aw_app_t *app, aw_tab_t *tab) {
    int limit = aw_cap_boxes(app);
    if (tab->box_count >= limit) return false;
    if (tab->box_count < tab->box_cap) return true;
    int nc = tab->box_cap ? tab->box_cap * 2 : 128;
    if (nc > limit) nc = limit;
    aw_layout_box_t *bp = (aw_layout_box_t *)realloc(tab->boxes, (size_t)nc * sizeof(aw_layout_box_t));
    if (!bp) return false;
    tab->boxes = bp;
    tab->box_cap = nc;
    return true;
}

static void aw_reset_rule_buckets(aw_tab_t *tab) {
    for (int i = 0; i < AW_CSS_BUCKETS; i++) {
        tab->tag_buckets[i] = -1;
        tab->cls_buckets[i] = -1;
        tab->id_buckets[i]  = -1;
    }
    tab->univ_head = -1;
}

void aw_tab_shed_layout(aw_tab_t *tab) {
    if (!tab) return;
    free(tab->boxes);
    tab->boxes = NULL;
    tab->box_count = 0;
    tab->box_cap = 0;
    tab->chunk_min_y = NULL;
    tab->chunk_max_y = NULL;
    tab->chunk_count = 0;
    aw_arena_free(&tab->layout_arena);
    tab->layout_valid = false;
}

void aw_tab_clear_doc(aw_tab_t *tab) {
    if (!tab) return;
    aw_tab_shed_layout(tab);
    free(tab->nodes);
    tab->nodes = NULL;
    tab->node_count = 0;
    tab->node_cap = 0;
    free(tab->rules);
    tab->rules = NULL;
    tab->rule_count = 0;
    tab->rule_cap = 0;
    aw_reset_rule_buckets(tab);
    tab->var_count = 0;
    memset(tab->vars, 0, sizeof(tab->vars));
    free(tab->forms);
    tab->forms = NULL;
    tab->form_count = 0;
    aw_tab_clear_media(tab);
    tab->focused_field = -1;
    aw_arena_free(&tab->doc_arena);
    tab->content_h = 0;
    tab->scroll_y = 0;
    tab->layout_vw = 0;
    /* Standard web light canvas defaults; dark internal pages override via body CSS */
    tab->page_bg   = 0xFFFFFFFFU;
    tab->page_fg   = 0xFF1A202CU;
    tab->page_link = 0xFF1A0DABU;
}

void aw_tab_free_all(aw_tab_t *tab) {
    if (!tab) return;
    aw_tab_clear_doc(tab);
    if (tab->history) {
        for (int i = 0; i < tab->hist_len; i++) free(tab->history[i]);
        free(tab->history);
        tab->history = NULL;
    }
    tab->hist_len = 0;
    tab->hist_pos = 0;
    tab->hist_cap = 0;
}

/* ==================== String, Hash & Charset Helpers ==================== */
static uint32_t aw_hash_ci_n(const char *s, size_t n) {
    uint32_t h = 2166136261U;
    if (!s) return 0U;
    for (size_t i = 0; i < n; i++) {
        h ^= (uint32_t)(unsigned char)tolower((unsigned char)s[i]);
        h *= 16777619U;
    }
    return h;
}

static uint32_t aw_hash_ci(const char *s) {
    return s ? aw_hash_ci_n(s, strlen(s)) : 0U;
}

static uint32_t aw_hash_cs_n(const char *s, size_t n) {
    uint32_t h = 2166136261U;
    if (!s) return 0U;
    for (size_t i = 0; i < n; i++) {
        h ^= (uint32_t)(unsigned char)s[i];
        h *= 16777619U;
    }
    return h;
}

static uint32_t aw_hash_cs(const char *s) {
    return s ? aw_hash_cs_n(s, strlen(s)) : 0U;
}

static void aw_trim_inplace(char *s) {
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = 0;
    size_t i = 0;
    while (s[i] && isspace((unsigned char)s[i])) i++;
    if (i > 0) memmove(s, s + i, n - i + 1);
}

static void aw_trim_slice(const char **p, size_t *len) {
    const char *s = *p;
    size_t n = *len;
    while (n > 0 && isspace((unsigned char)*s)) { s++; n--; }
    while (n > 0 && isspace((unsigned char)s[n - 1])) n--;
    *p = s;
    *len = n;
}

static char *aw_latin1_to_utf8(const char *src, size_t len, size_t *out_len) {
    static const uint16_t cp1252[32] = {
        0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
        0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
    };
    char *dst = (char *)malloc(len * 3U + 1U);
    if (!dst) return NULL;
    size_t o = 0;
    for (size_t i = 0; i < len; i++) {
        uint8_t b = (uint8_t)src[i];
        uint32_t cp = (b >= 0x80 && b <= 0x9F) ? cp1252[b - 0x80] : (uint32_t)b;
        if (cp < 0x80) dst[o++] = (char)cp;
        else if (cp < 0x800) {
            dst[o++] = (char)(0xC0 | (cp >> 6));
            dst[o++] = (char)(0x80 | (cp & 0x3F));
        } else {
            dst[o++] = (char)(0xE0 | (cp >> 12));
            dst[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            dst[o++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    dst[o] = 0;
    if (out_len) *out_len = o;
    return dst;
}

static bool aw_color_is_light(uint32_t c) {
    uint32_t r = (c >> 16) & 0xFFU;
    uint32_t g = (c >> 8) & 0xFFU;
    uint32_t b = c & 0xFFU;
    return (r * 299U + g * 587U + b * 114U) >= 128000U;
}

/* ==================== CSS Color & Length Parsers ==================== */
typedef struct aw_named_color {
    const char *name;
    uint32_t    argb;
} aw_named_color_t;

static const aw_named_color_t g_css_colors[] = {
    { "aliceblue",            0xFFF0F8FFU }, { "aqua",                 0xFF00FFFFU },
    { "aquamarine",           0xFF7FFFD4U }, { "azure",                0xFFF0FFFFU },
    { "beige",                0xFFF5F5DCU }, { "black",                0xFF000000U },
    { "blue",                 0xFF0000FFU }, { "blueviolet",           0xFF8A2BE2U },
    { "brown",                0xFFA52A2AU }, { "cadetblue",            0xFF5F9EA0U },
    { "chocolate",            0xFFD2691EU }, { "coral",                0xFFFF7F50U },
    { "cornflowerblue",       0xFF6495EDU }, { "crimson",              0xFFDC143CU },
    { "cyan",                 0xFF00FFFFU }, { "darkblue",             0xFF00008BU },
    { "darkcyan",             0xFF008B8BU }, { "darkgray",             0xFFA9A9A9U },
    { "darkgreen",            0xFF006400U }, { "darkgrey",             0xFFA9A9A9U },
    { "darkorange",           0xFFFF8C00U }, { "darkred",              0xFF8B0000U },
    { "darkslategray",        0xFF2F4F4FU }, { "deepskyblue",          0xFF00BFFFU },
    { "dimgray",              0xFF696969U }, { "dodgerblue",           0xFF1E90FFU },
    { "firebrick",            0xFFB22222U }, { "floralwhite",          0xFFFFFAF0U },
    { "forestgreen",          0xFF228B22U }, { "fuchsia",              0xFFFF00FFU },
    { "gainsboro",            0xFFDCDCDCU }, { "ghostwhite",           0xFFF8F8FFU },
    { "gold",                 0xFFFFD700U }, { "goldenrod",            0xFFDAA520U },
    { "gray",                 0xFF808080U }, { "green",                0xFF008000U },
    { "grey",                 0xFF808080U }, { "honeydew",             0xFFF0FFF0U },
    { "hotpink",              0xFFFF69B4U }, { "indianred",            0xFFCD5C5CU },
    { "indigo",               0xFF4B0082U }, { "ivory",                0xFFFFFFF0U },
    { "khaki",                0xFFF0E68CU }, { "lavender",             0xFFE6E6FAU },
    { "lightblue",            0xFFADD8E6U }, { "lightcoral",           0xFFF08080U },
    { "lightcyan",            0xFFE0FFFFU }, { "lightgray",            0xFFD3D3D3U },
    { "lightgreen",           0xFF90EE90U }, { "lightgrey",            0xFFD3D3D3U },
    { "lightyellow",          0xFFFFFFE0U }, { "lime",                 0xFF00FF00U },
    { "limegreen",            0xFF32CD32U }, { "linen",                0xFFFAF0E6U },
    { "magenta",              0xFFFF00FFU }, { "maroon",               0xFF800000U },
    { "mediumblue",           0xFF0000CDU }, { "midnightblue",         0xFF191970U },
    { "mintcream",            0xFFF5FFFAU }, { "mistyrose",            0xFFFFE4E1U },
    { "navy",                 0xFF000080U }, { "oldlace",              0xFFFDF5E6U },
    { "olive",                0xFF808000U }, { "orange",               0xFFFFA500U },
    { "orangered",            0xFFFF4500U }, { "orchid",               0xFFDA70D6U },
    { "palegreen",            0xFF98FB98U }, { "paleturquoise",        0xFFAFEEEEU },
    { "peru",                 0xFFCD853FU }, { "pink",                 0xFFFFC0CBU },
    { "plum",                 0xFFDDA0DDU }, { "purple",               0xFF800080U },
    { "rebeccapurple",        0xFF663399U }, { "red",                  0xFFFF0000U },
    { "royalblue",            0xFF4169E1U }, { "saddlebrown",          0xFF8B4513U },
    { "salmon",               0xFFFA8072U }, { "seagreen",             0xFF2E8B57U },
    { "seashell",             0xFFFFF5EEU }, { "sienna",               0xFFA0522DU },
    { "silver",               0xFFC0C0C0U }, { "skyblue",              0xFF87CEEBU },
    { "slateblue",            0xFF6A5ACDU }, { "slategray",            0xFF708090U },
    { "slategrey",            0xFF708090U }, { "snow",                 0xFFFFFAFAU },
    { "steelblue",            0xFF4682B4U }, { "tan",                  0xFFD2B48CU },
    { "teal",                 0xFF008080U }, { "tomato",               0xFFFF6347U },
    { "turquoise",            0xFF40E0D0U }, { "violet",               0xFFEE82EEU },
    { "wheat",                0xFFF5DEB3U }, { "white",                0xFFFFFFFFU },
    { "whitesmoke",           0xFFF5F5F5U }, { "yellow",               0xFFFFFF00U },
    { "yellowgreen",          0xFF9ACD32U }
};

static int aw_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static uint32_t aw_hsl_to_argb(double h, double s, double l, double a) {
    h = fmod(h, 360.0);
    if (h < 0.0) h += 360.0;
    if (s < 0.0) s = 0.0;
    if (s > 1.0) s = 1.0;
    if (l < 0.0) l = 0.0;
    if (l > 1.0) l = 1.0;
    if (a < 0.0) a = 0.0;
    if (a > 1.0) a = 1.0;
    double c = (1.0 - fabs(2.0 * l - 1.0)) * s;
    double x = c * (1.0 - fabs(fmod(h / 60.0, 2.0) - 1.0));
    double m = l - c / 2.0;
    double r = 0, g = 0, b = 0;
    if (h < 60.0)       { r = c; g = x; }
    else if (h < 120.0) { r = x; g = c; }
    else if (h < 180.0) { g = c; b = x; }
    else if (h < 240.0) { g = x; b = c; }
    else if (h < 300.0) { r = x; b = c; }
    else                { r = c; b = x; }
    return aw_argb((uint8_t)(a * 255.0 + 0.5),
                   (uint8_t)((r + m) * 255.0 + 0.5),
                   (uint8_t)((g + m) * 255.0 + 0.5),
                   (uint8_t)((b + m) * 255.0 + 0.5));
}

static uint32_t aw_parse_color(const char *s, bool *ok) {
    if (ok) *ok = false;
    if (!s) return 0U;
    while (isspace((unsigned char)*s)) s++;
    if (!*s) return 0U;
    /* Strip trailing !important or whitespace into local buffer */
    char buf[128];
    size_t bl = 0;
    while (s[bl] && bl + 1 < sizeof(buf)) { buf[bl] = s[bl]; bl++; }
    buf[bl] = 0;
    char *imp = strcasestr(buf, "!important");
    if (imp) *imp = 0;
    aw_trim_inplace(buf);
    if (!buf[0]) return 0U;

    if (strcasecmp(buf, "transparent") == 0) {
        if (ok) *ok = true;
        return 0x00000000U;
    }
    if (strcasecmp(buf, "inherit") == 0 || strcasecmp(buf, "initial") == 0 ||
        strcasecmp(buf, "unset") == 0 || strcasecmp(buf, "none") == 0) {
        return 0U;
    }
    if (buf[0] == '#') {
        size_t n = 0;
        while (aw_hex_val(buf[1 + n]) >= 0) n++;
        if (n == 3) {
            int r = aw_hex_val(buf[1]), g = aw_hex_val(buf[2]), b = aw_hex_val(buf[3]);
            if (ok) *ok = true;
            return aw_argb(0xFF, (uint8_t)(r * 17), (uint8_t)(g * 17), (uint8_t)(b * 17));
        }
        if (n == 4) {
            int r = aw_hex_val(buf[1]), g = aw_hex_val(buf[2]), b = aw_hex_val(buf[3]), a = aw_hex_val(buf[4]);
            if (ok) *ok = true;
            return aw_argb((uint8_t)(a * 17), (uint8_t)(r * 17), (uint8_t)(g * 17), (uint8_t)(b * 17));
        }
        if (n == 6 || n == 8) {
            unsigned long v = strtoul(buf + 1, NULL, 16);
            if (ok) *ok = true;
            if (n == 6) return 0xFF000000U | (uint32_t)(v & 0xFFFFFFU);
            return aw_argb((uint8_t)(v & 0xFFU),
                           (uint8_t)((v >> 24) & 0xFFU),
                           (uint8_t)((v >> 16) & 0xFFU),
                           (uint8_t)((v >> 8) & 0xFFU));
        }
        return 0U;
    }
    if (strncasecmp(buf, "rgb(", 4) == 0 || strncasecmp(buf, "rgba(", 5) == 0) {
        const char *p = strchr(buf, '(');
        if (!p) return 0U;
        p++;
        double vals[4] = { 0, 0, 0, 1.0 };
        bool pct[4] = { false, false, false, false };
        int vc = 0;
        while (*p && *p != ')' && vc < 4) {
            while (*p && (*p == ' ' || *p == ',' || *p == '/' || *p == '\t')) p++;
            if (!*p || *p == ')') break;
            char *ep = NULL;
            vals[vc] = strtod(p, &ep);
            if (ep == p) break;
            p = ep;
            if (*p == '%') { pct[vc] = true; p++; }
            vc++;
        }
        if (vc >= 3) {
            int r = (int)(pct[0] ? vals[0] * 2.55 : vals[0]);
            int g = (int)(pct[1] ? vals[1] * 2.55 : vals[1]);
            int b = (int)(pct[2] ? vals[2] * 2.55 : vals[2]);
            double ad = (vc >= 4) ? (pct[3] ? vals[3] / 100.0 : vals[3]) : 1.0;
            if (r < 0) r = 0;
            if (r > 255) r = 255;
            if (g < 0) g = 0;
            if (g > 255) g = 255;
            if (b < 0) b = 0;
            if (b > 255) b = 255;
            if (ad < 0.0) ad = 0.0;
            if (ad > 1.0) ad = 1.0;
            if (ok) *ok = true;
            return aw_argb((uint8_t)(ad * 255.0 + 0.5), (uint8_t)r, (uint8_t)g, (uint8_t)b);
        }
        return 0U;
    }
    if (strncasecmp(buf, "hsl(", 4) == 0 || strncasecmp(buf, "hsla(", 5) == 0) {
        const char *p = strchr(buf, '(');
        if (!p) return 0U;
        p++;
        double vals[4] = { 0, 0, 0, 1.0 };
        bool pct[4] = { false, false, false, false };
        int vc = 0;
        while (*p && *p != ')' && vc < 4) {
            while (*p && (*p == ' ' || *p == ',' || *p == '/' || *p == '\t')) p++;
            if (!*p || *p == ')') break;
            char *ep = NULL;
            vals[vc] = strtod(p, &ep);
            if (ep == p) break;
            p = ep;
            while (isalpha((unsigned char)*p)) p++; /* deg, turn, etc. */
            if (*p == '%') { pct[vc] = true; p++; }
            vc++;
        }
        if (vc >= 3) {
            double s_v = pct[1] ? vals[1] / 100.0 : vals[1];
            double l_v = pct[2] ? vals[2] / 100.0 : vals[2];
            double a_v = (vc >= 4) ? (pct[3] ? vals[3] / 100.0 : vals[3]) : 1.0;
            if (ok) *ok = true;
            return aw_hsl_to_argb(vals[0], s_v, l_v, a_v);
        }
        return 0U;
    }
    /* Binary search sorted named color table */
    int lo = 0, hi = (int)(sizeof(g_css_colors) / sizeof(g_css_colors[0])) - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        int cmp = strcasecmp(buf, g_css_colors[mid].name);
        if (cmp == 0) {
            if (ok) *ok = true;
            return g_css_colors[mid].argb;
        }
        if (cmp < 0) hi = mid - 1;
        else lo = mid + 1;
    }
    return 0U;
}

static bool aw_parse_single_len(const char *s, int cur_px, int vw, int vh,
                                int16_t *out_px, uint8_t *out_pct, bool *out_auto) {
    if (out_auto) *out_auto = false;
    if (out_pct) *out_pct = 0;
    if (out_px) *out_px = 0;
    if (!s) return false;
    while (isspace((unsigned char)*s)) s++;
    if (!*s) return false;
    if (strncasecmp(s, "auto", 4) == 0 && (!s[4] || isspace((unsigned char)s[4]))) {
        if (out_auto) *out_auto = true;
        return true;
    }
    if (strncasecmp(s, "none", 4) == 0) return false;
    char *ep = NULL;
    double v = strtod(s, &ep);
    if (ep == s) return false;
    if (cur_px <= 0) cur_px = 14;
    if (vw <= 0) vw = AW_DEFAULT_W;
    if (vh <= 0) vh = 500;
    if (*ep == '%') {
        if (out_pct) {
            int p = (int)(v + 0.5);
            if (p < 0) p = 0;
            if (p > 100) p = 100;
            *out_pct = (uint8_t)p;
        }
        if (out_px) {
            int px = (int)(v * vw / 100.0 + 0.5);
            if (px > 4096) px = 4096;
            if (px < -4096) px = -4096;
            *out_px = (int16_t)px;
        }
        return true;
    }
    double px = v;
    if (strncasecmp(ep, "rem", 3) == 0) px = v * 15.0;
    else if (strncasecmp(ep, "em", 2) == 0) px = v * (double)cur_px;
    else if (strncasecmp(ep, "pt", 2) == 0) px = v * 1.3333;
    else if (strncasecmp(ep, "vw", 2) == 0) px = v * (double)vw / 100.0;
    else if (strncasecmp(ep, "vh", 2) == 0) px = v * (double)vh / 100.0;
    else if (strncasecmp(ep, "vmin", 4) == 0) px = v * (double)(vw < vh ? vw : vh) / 100.0;
    else if (strncasecmp(ep, "vmax", 4) == 0) px = v * (double)(vw > vh ? vw : vh) / 100.0;
    else if (strncasecmp(ep, "ch", 2) == 0) px = v * (double)cur_px * 0.55;
    else if (strncasecmp(ep, "ex", 2) == 0) px = v * (double)cur_px * 0.5;
    else if (strncasecmp(ep, "cm", 2) == 0) px = v * 37.8;
    else if (strncasecmp(ep, "mm", 2) == 0) px = v * 3.78;
    else if (strncasecmp(ep, "in", 2) == 0) px = v * 96.0;
    if (px > 4096.0) px = 4096.0;
    if (px < -4096.0) px = -4096.0;
    if (out_px) *out_px = (int16_t)(px >= 0 ? px + 0.5 : px - 0.5);
    return true;
}

static bool aw_eval_math_term(const char **pp, int cur_px, int vw, int vh, double *out);

static bool aw_eval_math_expr(const char **pp, int cur_px, int vw, int vh, double *out) {
    double acc = 0.0;
    if (!aw_eval_math_term(pp, cur_px, vw, vh, &acc)) return false;
    while (**pp) {
        while (isspace((unsigned char)**pp)) (*pp)++;
        char op = **pp;
        if (op != '+' && op != '-') break;
        (*pp)++;
        double rhs = 0.0;
        if (!aw_eval_math_term(pp, cur_px, vw, vh, &rhs)) break;
        acc = (op == '+') ? (acc + rhs) : (acc - rhs);
    }
    *out = acc;
    return true;
}

static bool aw_eval_math_term(const char **pp, int cur_px, int vw, int vh, double *out) {
    const char *p = *pp;
    while (isspace((unsigned char)*p)) p++;
    double lhs = 0.0;
    if (*p == '(') {
        p++;
        if (!aw_eval_math_expr(&p, cur_px, vw, vh, &lhs)) return false;
        while (isspace((unsigned char)*p)) p++;
        if (*p == ')') p++;
    } else {
        char *ep = NULL;
        double v = strtod(p, &ep);
        if (ep == p) return false;
        p = ep;
        if (*p == '%') { lhs = v * (double)vw / 100.0; p++; }
        else if (strncasecmp(p, "rem", 3) == 0) { lhs = v * 15.0; p += 3; }
        else if (strncasecmp(p, "em", 2) == 0)  { lhs = v * (double)cur_px; p += 2; }
        else if (strncasecmp(p, "px", 2) == 0)  { lhs = v; p += 2; }
        else if (strncasecmp(p, "pt", 2) == 0)  { lhs = v * 1.3333; p += 2; }
        else if (strncasecmp(p, "vw", 2) == 0)  { lhs = v * (double)vw / 100.0; p += 2; }
        else if (strncasecmp(p, "vh", 2) == 0)  { lhs = v * (double)vh / 100.0; p += 2; }
        else if (strncasecmp(p, "ch", 2) == 0)  { lhs = v * (double)cur_px * 0.55; p += 2; }
        else lhs = v;
    }
    while (*p) {
        const char *q = p;
        while (isspace((unsigned char)*q)) q++;
        char op = *q;
        if (op != '*' && op != '/') break;
        q++;
        double rhs = 0.0;
        if (!aw_eval_math_term(&q, cur_px, vw, vh, &rhs)) break;
        if (op == '*') lhs *= rhs;
        else if (fabs(rhs) > 1e-6) lhs /= rhs;
        p = q;
    }
    *pp = p;
    *out = lhs;
    return true;
}

static bool aw_parse_length(const char *s, int cur_px, int vw, int vh,
                            int16_t *out_px, uint8_t *out_pct, bool *out_auto) {
    if (out_auto) *out_auto = false;
    if (out_pct) *out_pct = 0;
    if (out_px) *out_px = 0;
    if (!s) return false;
    while (isspace((unsigned char)*s)) s++;
    if (!*s) return false;
    if (cur_px <= 0) cur_px = 14;
    if (vw <= 0) vw = AW_DEFAULT_W;
    if (vh <= 0) vh = 500;
    if (strncasecmp(s, "calc(", 5) == 0) {
        const char *p = s + 5;
        double v = 0.0;
        if (!aw_eval_math_expr(&p, cur_px, vw, vh, &v)) return false;
        if (v > 4096.0) v = 4096.0;
        if (v < -4096.0) v = -4096.0;
        if (out_px) *out_px = (int16_t)(v >= 0 ? v + 0.5 : v - 0.5);
        return true;
    }
    if (strncasecmp(s, "min(", 4) == 0 || strncasecmp(s, "max(", 4) == 0 || strncasecmp(s, "clamp(", 6) == 0) {
        bool is_min = (s[1] == 'i' || s[1] == 'I');
        bool is_clamp = (s[0] == 'c' || s[0] == 'C');
        const char *p = strchr(s, '(');
        if (!p) return false;
        p++;
        double vals[3] = { 0, 0, 0 };
        int vc = 0;
        while (*p && *p != ')' && vc < 3) {
            if (!aw_eval_math_expr(&p, cur_px, vw, vh, &vals[vc])) break;
            vc++;
            while (isspace((unsigned char)*p)) p++;
            if (*p == ',') p++;
            else break;
        }
        if (vc == 0) return false;
        double v = vals[0];
        if (is_clamp && vc == 3) {
            v = vals[1];
            if (v < vals[0]) v = vals[0];
            if (v > vals[2]) v = vals[2];
        } else {
            for (int i = 1; i < vc; i++) {
                if (is_min ? (vals[i] < v) : (vals[i] > v)) v = vals[i];
            }
        }
        if (v > 4096.0) v = 4096.0;
        if (v < -4096.0) v = -4096.0;
        if (out_px) *out_px = (int16_t)(v >= 0 ? v + 0.5 : v - 0.5);
        return true;
    }
    return aw_parse_single_len(s, cur_px, vw, vh, out_px, out_pct, out_auto);
}

static int aw_split_ws_tokens(const char *s, char tok[][64], int max_tok) {
    int cnt = 0;
    const char *p = s;
    while (*p && cnt < max_tok) {
        while (isspace((unsigned char)*p)) p++;
        if (!*p) break;
        size_t k = 0;
        int paren = 0;
        while (*p && k + 1 < 64 && (paren > 0 || !isspace((unsigned char)*p))) {
            if (*p == '(') paren++;
            else if (*p == ')' && paren > 0) paren--;
            tok[cnt][k++] = *p++;
        }
        tok[cnt][k] = 0;
        cnt++;
    }
    return cnt;
}

/* ==================== CSS Custom Properties (var(--x)) ==================== */
static void aw_css_set_var(aw_tab_t *tab, const char *name, size_t nlen, const char *val, size_t vlen) {
    if (!tab || nlen < 3 || nlen > 64 || vlen > 256) return;
    for (int i = 0; i < tab->var_count; i++) {
        if (tab->vars[i].name && strlen(tab->vars[i].name) == nlen &&
            strncmp(tab->vars[i].name, name, nlen) == 0) {
            tab->vars[i].value = aw_arena_strdup_n(&tab->doc_arena, val, vlen);
            return;
        }
    }
    if (tab->var_count >= AW_CSS_MAX_VARS) return;
    tab->vars[tab->var_count].name  = aw_arena_strdup_n(&tab->doc_arena, name, nlen);
    tab->vars[tab->var_count].value = aw_arena_strdup_n(&tab->doc_arena, val, vlen);
    tab->var_count++;
}

static const char *aw_css_get_var(const aw_tab_t *tab, const char *name, size_t nlen) {
    if (!tab || !name || nlen < 2) return NULL;
    for (int i = 0; i < tab->var_count; i++) {
        if (tab->vars[i].name && strlen(tab->vars[i].name) == nlen &&
            strncmp(tab->vars[i].name, name, nlen) == 0) {
            return tab->vars[i].value;
        }
    }
    return NULL;
}

static void aw_css_expand_vars(const aw_tab_t *tab, const char *in, char *out, size_t cap, int depth) {
    if (!in || !out || cap == 0) return;
    size_t o = 0;
    const char *p = in;
    while (*p && o + 1 < cap) {
        if (depth < 6 && strncasecmp(p, "var(", 4) == 0) {
            const char *q = p + 4;
            while (isspace((unsigned char)*q)) q++;
            const char *ns = q;
            while (*q && *q != ',' && *q != ')' && !isspace((unsigned char)*q)) q++;
            size_t nlen = (size_t)(q - ns);
            while (*q && *q != ',' && *q != ')') q++;
            const char *fb = NULL;
            size_t fblen = 0;
            int parens = 1;
            const char *end = q;
            if (*q == ',') {
                fb = q + 1;
                const char *r = fb;
                while (*r && parens > 0) {
                    if (*r == '(') parens++;
                    else if (*r == ')') { parens--; if (parens == 0) break; }
                    r++;
                }
                fblen = (size_t)(r - fb);
                end = (*r == ')') ? r + 1 : r;
            } else {
                if (*q == ')') end = q + 1;
            }
            const char *val = aw_css_get_var(tab, ns, nlen);
            if (val && val[0]) {
                char tmp[256];
                aw_css_expand_vars(tab, val, tmp, sizeof(tmp), depth + 1);
                size_t tl = strlen(tmp);
                if (o + tl >= cap) tl = cap - 1 - o;
                memcpy(out + o, tmp, tl);
                o += tl;
            } else if (fb && fblen > 0) {
                char fbuf[256], tmp[256];
                size_t fl = fblen < sizeof(fbuf) - 1 ? fblen : sizeof(fbuf) - 1;
                memcpy(fbuf, fb, fl);
                fbuf[fl] = 0;
                aw_trim_inplace(fbuf);
                aw_css_expand_vars(tab, fbuf, tmp, sizeof(tmp), depth + 1);
                size_t tl = strlen(tmp);
                if (o + tl >= cap) tl = cap - 1 - o;
                memcpy(out + o, tmp, tl);
                o += tl;
            }
            p = end;
            continue;
        }
        out[o++] = *p++;
    }
    out[o] = 0;
}

/* ==================== CSS Declaration Parser ==================== */
static void aw_parse_border_shorthand(const char *val, aw_css_style_t *st, int side_mask,
                                      uint64_t *set_bits, int vw, int vh) {
    /* side_mask: bit0=T, bit1=R, bit2=B, bit3=L */
    if (strcasecmp(val, "none") == 0 || strcasecmp(val, "hidden") == 0 ||
        strcmp(val, "0") == 0 || strcasecmp(val, "0px") == 0 ||
        strcasecmp(val, "0pt") == 0 || strcasecmp(val, "0em") == 0 ||
        strcasecmp(val, "0rem") == 0) {
        if (side_mask & 1) { st->border_top = 0; *set_bits |= AW_CSS_SET_BORDER_T; }
        if (side_mask & 2) { st->border_right = 0; *set_bits |= AW_CSS_SET_BORDER_R; }
        if (side_mask & 4) { st->border_bottom = 0; *set_bits |= AW_CSS_SET_BORDER_B; }
        if (side_mask & 8) { st->border_left = 0; *set_bits |= AW_CSS_SET_BORDER_L; }
        return;
    }
    char toks[6][64];
    int n = aw_split_ws_tokens(val, toks, 6);
    int bw = 1;
    bool have_w = false;
    for (int i = 0; i < n; i++) {
        if (strcasecmp(toks[i], "solid") == 0)  { st->border_style = AW_BSTYLE_SOLID;  *set_bits |= AW_CSS_SET_BORDER_STYLE; continue; }
        if (strcasecmp(toks[i], "dashed") == 0) { st->border_style = AW_BSTYLE_DASHED; *set_bits |= AW_CSS_SET_BORDER_STYLE; continue; }
        if (strcasecmp(toks[i], "dotted") == 0) { st->border_style = AW_BSTYLE_DOTTED; *set_bits |= AW_CSS_SET_BORDER_STYLE; continue; }
        if (strcasecmp(toks[i], "double") == 0) { st->border_style = AW_BSTYLE_DOUBLE; *set_bits |= AW_CSS_SET_BORDER_STYLE; continue; }
        if (strcasecmp(toks[i], "none") == 0 || strcasecmp(toks[i], "hidden") == 0) { bw = 0; have_w = true; continue; }
        if (strcasecmp(toks[i], "thin") == 0)   { bw = 1; have_w = true; continue; }
        if (strcasecmp(toks[i], "medium") == 0) { bw = 2; have_w = true; continue; }
        if (strcasecmp(toks[i], "thick") == 0)  { bw = 3; have_w = true; continue; }
        if (strcasecmp(toks[i], "currentColor") == 0) { *set_bits |= AW_CSS_SET_BDR_CURRENT; continue; }
        bool ok = false;
        uint32_t c = aw_parse_color(toks[i], &ok);
        if (ok) {
            st->border_color = c;
            *set_bits |= AW_CSS_SET_BORDER_COLOR;
            continue;
        }
        int16_t px = 0;
        if (!have_w && aw_parse_length(toks[i], 14, vw, vh, &px, NULL, NULL)) {
            bw = px < 0 ? 0 : (px > 12 ? 12 : px);
            have_w = true;
        }
    }
    if (side_mask & 1) { st->border_top = (uint8_t)bw; *set_bits |= AW_CSS_SET_BORDER_T; }
    if (side_mask & 2) { st->border_right = (uint8_t)bw; *set_bits |= AW_CSS_SET_BORDER_R; }
    if (side_mask & 4) { st->border_bottom = (uint8_t)bw; *set_bits |= AW_CSS_SET_BORDER_B; }
    if (side_mask & 8) { st->border_left = (uint8_t)bw; *set_bits |= AW_CSS_SET_BORDER_L; }
}

static bool aw_extract_gradient(const char *val, uint32_t *c1, uint32_t *c2, uint8_t *dir) {
    const char *lg = strcasestr(val, "linear-gradient(");
    if (!lg) lg = strcasestr(val, "repeating-linear-gradient(");
    if (!lg) return false;
    const char *p = strchr(lg, '(');
    if (!p) return false;
    p++;
    uint8_t gdir = AW_GRAD_TO_BOTTOM;
    uint32_t stops[2] = { 0, 0 };
    int sc = 0;
    int depth = 1;
    const char *end = p;
    while (*end && depth > 0) {
        if (*end == '(') depth++;
        else if (*end == ')') { depth--; if (depth == 0) break; }
        end++;
    }
    const char *q = p;
    while (q < end && sc < 2) {
        const char *comma = q;
        int par = 0;
        while (comma < end) {
            if (*comma == '(') par++;
            else if (*comma == ')' && par > 0) par--;
            else if (*comma == ',' && par == 0) break;
            comma++;
        }
        char seg[128];
        size_t sl = (size_t)(comma - q);
        if (sl >= sizeof(seg)) sl = sizeof(seg) - 1;
        memcpy(seg, q, sl); seg[sl] = 0;
        aw_trim_inplace(seg);
        if (sc == 0 && strncasecmp(seg, "to ", 3) == 0) {
            if (strcasestr(seg, "right") && strcasestr(seg, "bottom")) gdir = AW_GRAD_TO_BR;
            else if (strcasestr(seg, "right")) gdir = AW_GRAD_TO_RIGHT;
            else if (strcasestr(seg, "left"))  gdir = AW_GRAD_TO_LEFT;
            else if (strcasestr(seg, "top"))   gdir = AW_GRAD_TO_TOP;
            else gdir = AW_GRAD_TO_BOTTOM;
        } else if (sc == 0 && strcasestr(seg, "deg")) {
            double ang = strtod(seg, NULL);
            while (ang < 0) ang += 360.0;
            ang = fmod(ang, 360.0);
            if (ang >= 45.0 && ang < 135.0) gdir = AW_GRAD_TO_RIGHT;
            else if (ang >= 135.0 && ang < 225.0) gdir = AW_GRAD_TO_BOTTOM;
            else if (ang >= 225.0 && ang < 315.0) gdir = AW_GRAD_TO_LEFT;
            else gdir = AW_GRAD_TO_TOP;
        } else {
            /* Parse first color token (ignoring trailing percentage stop like "50%") */
            char ctok[64];
            size_t k = 0;
            int par2 = 0;
            const char *t = seg;
            while (*t && k + 1 < sizeof(ctok) && (par2 > 0 || !isspace((unsigned char)*t))) {
                if (*t == '(') par2++;
                else if (*t == ')' && par2 > 0) par2--;
                ctok[k++] = *t++;
            }
            ctok[k] = 0;
            bool ok = false;
            uint32_t col = aw_parse_color(ctok, &ok);
            if (ok) stops[sc++] = col;
        }
        q = (comma < end) ? comma + 1 : end;
    }
    if (sc >= 1) {
        *c1 = stops[0];
        *c2 = (sc >= 2) ? stops[1] : stops[0];
        *dir = gdir;
        return true;
    }
    return false;
}

static bool aw_extract_bg_color(const char *val, uint32_t *out) {
    bool ok = false;
    uint32_t c = aw_parse_color(val, &ok);
    if (ok) { *out = c; return true; }
    uint32_t c1 = 0, c2 = 0; uint8_t gd = 0;
    if (aw_extract_gradient(val, &c1, &c2, &gd)) { *out = c1; return true; }
    char toks[8][64];
    int n = aw_split_ws_tokens(val, toks, 8);
    for (int i = 0; i < n; i++) {
        if (strncasecmp(toks[i], "url(", 4) == 0) continue;
        c = aw_parse_color(toks[i], &ok);
        if (ok) { *out = c; return true; }
    }
    return false;
}

static bool aw_parse_shadow(const char *val, int cur_px, int vw, int vh,
                            int8_t *ox, int8_t *oy, uint8_t *oblur, uint32_t *ocol) {
    if (!val || !*val || strcasecmp(val, "none") == 0) {
        if (ox) *ox = 0;
        if (oy) *oy = 0;
        if (oblur) *oblur = 0;
        if (ocol) *ocol = 0;
        return true;
    }
    /* First shadow layer before any top-level comma */
    char seg[128];
    size_t sl = 0;
    int par = 0;
    for (const char *p = val; *p && sl + 1 < sizeof(seg); p++) {
        if (*p == '(') par++;
        else if (*p == ')' && par > 0) par--;
        else if (*p == ',' && par == 0) break;
        seg[sl++] = *p;
    }
    seg[sl] = 0;
    char toks[8][64];
    int n = aw_split_ws_tokens(seg, toks, 8);
    int nums[4] = { 0, 0, 0, 0 }, nc = 0;
    uint32_t col = 0x33000000U;
    for (int i = 0; i < n; i++) {
        if (strcasecmp(toks[i], "inset") == 0) continue;
        bool ok = false;
        uint32_t c = aw_parse_color(toks[i], &ok);
        if (ok) { col = c; continue; }
        int16_t px = 0;
        if (nc < 4 && aw_parse_length(toks[i], cur_px, vw, vh, &px, NULL, NULL)) {
            nums[nc++] = px;
        }
    }
    if (nc < 2) return false;
    int sx = nums[0], sy = nums[1], sb = (nc >= 3) ? nums[2] : 0;
    if (sx < -24) sx = -24;
    if (sx > 24) sx = 24;
    if (sy < -24) sy = -24;
    if (sy > 24) sy = 24;
    if (sb < 0) sb = 0;
    if (sb > 24) sb = 24;
    if (ox) *ox = (int8_t)sx;
    if (oy) *oy = (int8_t)sy;
    if (oblur) *oblur = (uint8_t)sb;
    if (ocol) *ocol = col;
    return true;
}

static void aw_parse_box_quad(const char *val, int cur_px, int vw, int vh,
                              int16_t *t, int16_t *r, int16_t *b, int16_t *l,
                              uint8_t *auto_mask, bool is_margin) {
    char toks[4][64];
    int n = aw_split_ws_tokens(val, toks, 4);
    if (n <= 0) return;
    int16_t vals[4] = { 0, 0, 0, 0 };
    bool autos[4] = { false, false, false, false };
    for (int i = 0; i < n; i++) {
        aw_parse_length(toks[i], cur_px, vw, vh, &vals[i], NULL, &autos[i]);
        if (vals[i] < -120) vals[i] = -120;
        if (vals[i] > 240) vals[i] = 240;
    }
    if (n == 1) {
        *t = *r = *b = *l = vals[0];
        if (is_margin && auto_mask) *auto_mask = autos[0] ? (AW_MAR_AUTO_LEFT | AW_MAR_AUTO_RIGHT) : 0;
    } else if (n == 2) {
        *t = *b = vals[0]; *r = *l = vals[1];
        if (is_margin && auto_mask) *auto_mask = autos[1] ? (AW_MAR_AUTO_LEFT | AW_MAR_AUTO_RIGHT) : 0;
    } else if (n == 3) {
        *t = vals[0]; *r = *l = vals[1]; *b = vals[2];
        if (is_margin && auto_mask) *auto_mask = autos[1] ? (AW_MAR_AUTO_LEFT | AW_MAR_AUTO_RIGHT) : 0;
    } else {
        *t = vals[0]; *r = vals[1]; *b = vals[2]; *l = vals[3];
        if (is_margin && auto_mask) {
            *auto_mask = (uint8_t)((autos[3] ? AW_MAR_AUTO_LEFT : 0) | (autos[1] ? AW_MAR_AUTO_RIGHT : 0));
        }
    }
}

static void aw_parse_grid_cols(const char *val, aw_css_style_t *st, int cur_px, int vw, int vh) {
    memset(st->grid_fr, 0, sizeof(st->grid_fr));
    st->grid_auto_fit = 0;
    st->grid_min_px = 0;
    const char *rep = strcasestr(val, "repeat(");
    if (rep) {
        const char *arg = rep + 7;
        while (isspace((unsigned char)*arg)) arg++;
        int cols = 0;
        if (strncasecmp(arg, "auto-fit", 8) == 0 || strncasecmp(arg, "auto-fill", 9) == 0) {
            st->grid_auto_fit = 1;
            const char *mm = strcasestr(arg, "minmax(");
            if (mm) {
                int16_t mn = 0;
                if (aw_parse_length(mm + 7, cur_px, vw, vh, &mn, NULL, NULL) && mn >= 40) {
                    st->grid_min_px = (uint16_t)mn;
                }
            }
            st->grid_cols = 1;
            st->grid_fr[0] = 1;
            st->set_mask |= AW_CSS_SET_GRID_COLS;
            return;
        }
        cols = atoi(arg);
        if (cols >= 1 && cols <= 12) {
            st->grid_cols = (uint8_t)cols;
            for (int i = 0; i < cols && i < 8; i++) st->grid_fr[i] = 1;
            st->set_mask |= AW_CSS_SET_GRID_COLS;
        }
        return;
    }
    char toks[12][64];
    int cols = aw_split_ws_tokens(val, toks, 12);
    if (cols >= 1 && cols <= 12) {
        st->grid_cols = (uint8_t)cols;
        for (int i = 0; i < cols && i < 8; i++) {
            const char *fr = strcasestr(toks[i], "fr");
            if (fr && fr > toks[i]) {
                int w = atoi(toks[i]);
                st->grid_fr[i] = (uint8_t)(w >= 1 && w <= 12 ? w : 1);
            } else if (strncasecmp(toks[i], "minmax(", 7) == 0) {
                int16_t mn = 0;
                if (aw_parse_length(toks[i] + 7, cur_px, vw, vh, &mn, NULL, NULL) && mn >= 40 && st->grid_min_px == 0) {
                    st->grid_min_px = (uint16_t)mn;
                }
                st->grid_fr[i] = 1;
            } else {
                st->grid_fr[i] = 1;
            }
        }
        st->set_mask |= AW_CSS_SET_GRID_COLS;
    }
}

static void aw_parse_decls(aw_tab_t *tab, const char *decls, size_t len,
                           aw_css_style_t *st, bool save_vars, int vw, int vh) {
    if (!decls || len == 0 || !st) return;
    const char *p = decls;
    const char *end = decls + len;
    while (p < end) {
        while (p < end && (isspace((unsigned char)*p) || *p == ';')) p++;
        if (p >= end) break;
        const char *colon = p;
        while (colon < end && *colon != ':' && *colon != ';') colon++;
        if (colon >= end || *colon != ':') {
            p = (colon < end) ? colon + 1 : end;
            continue;
        }
        const char *name_p = p;
        size_t name_l = (size_t)(colon - p);
        aw_trim_slice(&name_p, &name_l);

        const char *vp = colon + 1;
        const char *semi = vp;
        int par = 0;
        char qch = 0;
        while (semi < end) {
            char ch = *semi;
            if (qch) { if (ch == qch) qch = 0; }
            else if (ch == '"' || ch == '\'') qch = ch;
            else if (ch == '(') par++;
            else if (ch == ')' && par > 0) par--;
            else if (ch == ';' && par == 0) break;
            semi++;
        }
        size_t vl = (size_t)(semi - vp);
        aw_trim_slice(&vp, &vl);
        p = (semi < end) ? semi + 1 : end;
        if (name_l == 0 || vl == 0) continue;

        /* CSS custom property declaration (--foo: val) */
        if (name_l >= 3 && name_p[0] == '-' && name_p[1] == '-') {
            if (save_vars && tab) aw_css_set_var(tab, name_p, name_l, vp, vl);
            continue;
        }

        char prop[48], raw_val[256], val[256];
        size_t pk = name_l < sizeof(prop) - 1 ? name_l : sizeof(prop) - 1;
        memcpy(prop, name_p, pk); prop[pk] = 0;
        size_t vk = vl < sizeof(raw_val) - 1 ? vl : sizeof(raw_val) - 1;
        memcpy(raw_val, vp, vk); raw_val[vk] = 0;
        bool is_imp = false;
        char *imp = strcasestr(raw_val, "!important");
        if (imp) { *imp = 0; is_imp = true; }
        aw_trim_inplace(raw_val);
        aw_css_expand_vars(tab, raw_val, val, sizeof(val), 0);
        aw_trim_inplace(val);
        if (!val[0]) continue;

        uint64_t new_bits = 0;
        uint64_t prev_mask = st->set_mask;
        int cur_px = st->font_px ? (int)st->font_px : 14;

        if (strcasecmp(prop, "background-color") == 0 || strcasecmp(prop, "background") == 0) {
            uint32_t g1 = 0, g2 = 0; uint8_t gd = 0;
            if (aw_extract_gradient(val, &g1, &g2, &gd)) {
                st->bg = g1; st->bg2 = g2; st->grad_dir = gd;
                new_bits |= AW_CSS_SET_BG | AW_CSS_SET_GRADIENT;
            } else {
                uint32_t c = 0;
                if (aw_extract_bg_color(val, &c)) {
                    st->bg = c;
                    new_bits |= AW_CSS_SET_BG;
                    if (strcasecmp(prop, "background") == 0) { st->bg2 = c; }
                }
            }
        } else if (strcasecmp(prop, "background-image") == 0) {
            uint32_t g1 = 0, g2 = 0; uint8_t gd = 0;
            if (aw_extract_gradient(val, &g1, &g2, &gd)) {
                st->bg = g1; st->bg2 = g2; st->grad_dir = gd;
                new_bits |= AW_CSS_SET_BG | AW_CSS_SET_GRADIENT;
            }
        } else if (strcasecmp(prop, "color") == 0) {
            bool ok = false;
            uint32_t c = aw_parse_color(val, &ok);
            if (ok && (c >> 24) != 0) { st->fg = c; new_bits |= AW_CSS_SET_FG; }
        } else if (strcasecmp(prop, "border-color") == 0 || strcasecmp(prop, "outline-color") == 0) {
            if (strcasecmp(val, "currentColor") == 0) {
                new_bits |= AW_CSS_SET_BDR_CURRENT;
            } else {
                bool ok = false;
                uint32_t c = aw_parse_color(val, &ok);
                if (ok) { st->border_color = c; new_bits |= AW_CSS_SET_BORDER_COLOR; }
            }
        } else if (strcasecmp(prop, "border-style") == 0) {
            new_bits |= AW_CSS_SET_BORDER_STYLE;
            if (strcasestr(val, "dashed")) st->border_style = AW_BSTYLE_DASHED;
            else if (strcasestr(val, "dotted")) st->border_style = AW_BSTYLE_DOTTED;
            else if (strcasestr(val, "double")) st->border_style = AW_BSTYLE_DOUBLE;
            else if (strcasestr(val, "none") || strcasestr(val, "hidden")) {
                st->border_style = AW_BSTYLE_NONE;
                st->border_top = st->border_right = st->border_bottom = st->border_left = 0;
                new_bits |= AW_CSS_SET_BORDER_T | AW_CSS_SET_BORDER_R | AW_CSS_SET_BORDER_B | AW_CSS_SET_BORDER_L;
            } else st->border_style = AW_BSTYLE_SOLID;
        } else if (strcasecmp(prop, "border") == 0 || strcasecmp(prop, "outline") == 0) {
            aw_parse_border_shorthand(val, st, 0x0F, &new_bits, vw, vh);
        } else if (strcasecmp(prop, "border-top") == 0) {
            aw_parse_border_shorthand(val, st, 0x01, &new_bits, vw, vh);
        } else if (strcasecmp(prop, "border-right") == 0) {
            aw_parse_border_shorthand(val, st, 0x02, &new_bits, vw, vh);
        } else if (strcasecmp(prop, "border-bottom") == 0) {
            aw_parse_border_shorthand(val, st, 0x04, &new_bits, vw, vh);
        } else if (strcasecmp(prop, "border-left") == 0) {
            aw_parse_border_shorthand(val, st, 0x08, &new_bits, vw, vh);
        } else if (strcasecmp(prop, "border-width") == 0) {
            int16_t px = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, NULL, NULL)) {
                uint8_t bw = (uint8_t)(px < 0 ? 0 : (px > 12 ? 12 : px));
                st->border_top = st->border_right = st->border_bottom = st->border_left = bw;
                new_bits |= AW_CSS_SET_BORDER_T | AW_CSS_SET_BORDER_R | AW_CSS_SET_BORDER_B | AW_CSS_SET_BORDER_L;
            }
        } else if (strcasecmp(prop, "border-radius") == 0) {
            int16_t px = 0; uint8_t pct = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, &pct, NULL)) {
                if (pct >= 50) {
                    st->border_radius = 24;
                    st->rad_pct = 1;
                } else {
                    if (px < 0) px = 0;
                    if (px > 32) px = 32;
                    st->border_radius = (uint8_t)px;
                    st->rad_pct = 0;
                }
                new_bits |= AW_CSS_SET_BORDER_RAD;
            }
        } else if (strcasecmp(prop, "box-shadow") == 0) {
            if (aw_parse_shadow(val, cur_px, vw, vh, &st->shadow_x, &st->shadow_y,
                                &st->shadow_blur, &st->shadow_color)) {
                new_bits |= AW_CSS_SET_BOX_SHADOW;
            }
        } else if (strcasecmp(prop, "text-shadow") == 0) {
            uint8_t dummy = 0;
            if (aw_parse_shadow(val, cur_px, vw, vh, &st->text_shadow_x, &st->text_shadow_y,
                                &dummy, &st->text_shadow_color)) {
                new_bits |= AW_CSS_SET_TEXT_SHADOW;
            }
        } else if (strcasecmp(prop, "box-sizing") == 0) {
            st->box_sizing = strcasestr(val, "border-box") ? 1U : 0U;
            new_bits |= AW_CSS_SET_BOX_SIZING;
        } else if (strcasecmp(prop, "overflow") == 0 || strcasecmp(prop, "overflow-x") == 0 || strcasecmp(prop, "overflow-y") == 0) {
            st->overflow_hidden = (strcasestr(val, "hidden") || strcasestr(val, "clip")) ? 1U : 0U;
            new_bits |= AW_CSS_SET_OVERFLOW;
        } else if (strcasecmp(prop, "position") == 0) {
            new_bits |= AW_CSS_SET_POSITION;
            if (strcasecmp(val, "relative") == 0) st->position = AW_POS_RELATIVE;
            else if (strcasecmp(val, "absolute") == 0) st->position = AW_POS_ABSOLUTE;
            else if (strcasecmp(val, "fixed") == 0 || strcasecmp(val, "sticky") == 0) st->position = AW_POS_FIXED;
            else st->position = AW_POS_STATIC;
        } else if (strcasecmp(prop, "top") == 0) {
            if (aw_parse_length(val, cur_px, vw, vh, &st->pos_top, NULL, NULL)) new_bits |= AW_CSS_SET_POS_TOP;
        } else if (strcasecmp(prop, "right") == 0) {
            if (aw_parse_length(val, cur_px, vw, vh, &st->pos_right, NULL, NULL)) new_bits |= AW_CSS_SET_POS_RIGHT;
        } else if (strcasecmp(prop, "bottom") == 0) {
            if (aw_parse_length(val, cur_px, vw, vh, &st->pos_bottom, NULL, NULL)) new_bits |= AW_CSS_SET_POS_BOTTOM;
        } else if (strcasecmp(prop, "left") == 0) {
            if (aw_parse_length(val, cur_px, vw, vh, &st->pos_left, NULL, NULL)) new_bits |= AW_CSS_SET_POS_LEFT;
        } else if (strcasecmp(prop, "inset") == 0) {
            int16_t t = 0, r = 0, b = 0, l = 0;
            aw_parse_box_quad(val, cur_px, vw, vh, &t, &r, &b, &l, NULL, false);
            st->pos_top = t; st->pos_right = r; st->pos_bottom = b; st->pos_left = l;
            new_bits |= AW_CSS_SET_POS_TOP | AW_CSS_SET_POS_RIGHT | AW_CSS_SET_POS_BOTTOM | AW_CSS_SET_POS_LEFT;
        } else if (strcasecmp(prop, "z-index") == 0) {
            if (strcasecmp(val, "auto") != 0) {
                int z = atoi(val);
                if (z < -100) z = -100;
                if (z > 1000) z = 1000;
                st->z_index = (int16_t)z;
                new_bits |= AW_CSS_SET_ZINDEX;
            }
        } else if (strcasecmp(prop, "font-size") == 0) {
            if (strcasecmp(val, "xx-small") == 0)     { st->font_px = 10; new_bits |= AW_CSS_SET_FONT_PX; }
            else if (strcasecmp(val, "x-small") == 0) { st->font_px = 11; new_bits |= AW_CSS_SET_FONT_PX; }
            else if (strcasecmp(val, "small") == 0)   { st->font_px = 12; new_bits |= AW_CSS_SET_FONT_PX; }
            else if (strcasecmp(val, "medium") == 0)  { st->font_px = 14; new_bits |= AW_CSS_SET_FONT_PX; }
            else if (strcasecmp(val, "large") == 0)   { st->font_px = 18; new_bits |= AW_CSS_SET_FONT_PX; }
            else if (strcasecmp(val, "x-large") == 0) { st->font_px = 22; new_bits |= AW_CSS_SET_FONT_PX; }
            else if (strcasecmp(val, "xx-large") == 0){ st->font_px = 28; new_bits |= AW_CSS_SET_FONT_PX; }
            else {
                int16_t px = 0; uint8_t pct = 0;
                if (aw_parse_length(val, cur_px, vw, vh, &px, &pct, NULL)) {
                    int fpx = pct ? (cur_px * pct / 100) : px;
                    if (fpx < 10) fpx = 10;
                    if (fpx > 40) fpx = 40;
                    st->font_px = (uint16_t)fpx;
                    new_bits |= AW_CSS_SET_FONT_PX;
                }
            }
        } else if (strcasecmp(prop, "line-height") == 0) {
            char *ep = NULL;
            double v = strtod(val, &ep);
            if (ep != val) {
                int lh = 0;
                if (*ep == 0) lh = (int)(v * cur_px + 0.5);
                else if (*ep == '%') lh = (int)(v * cur_px / 100.0 + 0.5);
                else { int16_t px = 0; aw_parse_length(val, cur_px, vw, vh, &px, NULL, NULL); lh = px; }
                if (lh >= 10 && lh <= 72) { st->line_height_px = (uint16_t)lh; new_bits |= AW_CSS_SET_LINE_H; }
            }
        } else if (strcasecmp(prop, "letter-spacing") == 0) {
            int16_t px = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, NULL, NULL)) {
                if (px < -4) px = -4;
                if (px > 12) px = 12;
                st->letter_spacing = (int8_t)px;
                new_bits |= AW_CSS_SET_LETTER_SP;
            }
        } else if (strcasecmp(prop, "text-indent") == 0) {
            int16_t px = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, NULL, NULL)) {
                if (px < -100) px = -100;
                if (px > 200) px = 200;
                st->text_indent = px;
                new_bits |= AW_CSS_SET_TEXT_INDENT;
            }
        } else if (strcasecmp(prop, "font-weight") == 0) {
            new_bits |= AW_CSS_SET_FONT_BOLD;
            if (strcasestr(val, "bold") || atoi(val) >= 600) st->font_flags |= AW_FONT_BOLD;
            else st->font_flags &= (uint16_t)~AW_FONT_BOLD;
        } else if (strcasecmp(prop, "font-style") == 0) {
            new_bits |= AW_CSS_SET_FONT_ITALIC;
            if (strcasestr(val, "italic") || strcasestr(val, "oblique")) st->font_flags |= AW_FONT_ITALIC;
            else st->font_flags &= (uint16_t)~AW_FONT_ITALIC;
        } else if (strcasecmp(prop, "font-family") == 0) {
            if (strcasestr(val, "mono") || strcasestr(val, "courier") || strcasestr(val, "consolas") || strcasestr(val, "fira code")) {
                st->font_flags |= AW_FONT_MONO; st->font_flags &= (uint16_t)~AW_FONT_SERIF;
                new_bits |= AW_CSS_SET_FONT_MONO | AW_CSS_SET_FONT_SERIF;
            } else if (strcasestr(val, "serif") && !strcasestr(val, "sans-serif")) {
                st->font_flags |= AW_FONT_SERIF; st->font_flags &= (uint16_t)~AW_FONT_MONO;
                new_bits |= AW_CSS_SET_FONT_MONO | AW_CSS_SET_FONT_SERIF;
            } else {
                st->font_flags &= (uint16_t)~(AW_FONT_MONO | AW_FONT_SERIF);
                new_bits |= AW_CSS_SET_FONT_MONO | AW_CSS_SET_FONT_SERIF;
            }
        } else if (strcasecmp(prop, "font") == 0) {
            if (strcasestr(val, "bold")) { st->font_flags |= AW_FONT_BOLD; new_bits |= AW_CSS_SET_FONT_BOLD; }
            if (strcasestr(val, "italic")) { st->font_flags |= AW_FONT_ITALIC; new_bits |= AW_CSS_SET_FONT_ITALIC; }
            if (strcasestr(val, "mono") || strcasestr(val, "courier")) {
                st->font_flags |= AW_FONT_MONO; new_bits |= AW_CSS_SET_FONT_MONO;
            }
            const char *q = val;
            while (*q) {
                if (isdigit((unsigned char)*q)) {
                    char *ep = NULL;
                    (void)strtod(q, &ep);
                    if (strncasecmp(ep, "px", 2) == 0 || strncasecmp(ep, "pt", 2) == 0 ||
                        strncasecmp(ep, "em", 2) == 0 || strncasecmp(ep, "rem", 3) == 0) {
                        int16_t px = 0;
                        if (aw_parse_length(q, cur_px, vw, vh, &px, NULL, NULL) && px >= 10 && px <= 40) {
                            st->font_px = (uint16_t)px; new_bits |= AW_CSS_SET_FONT_PX;
                        }
                        break;
                    }
                    q = ep;
                } else q++;
            }
        } else if (strcasecmp(prop, "text-decoration") == 0 || strcasecmp(prop, "text-decoration-line") == 0) {
            new_bits |= AW_CSS_SET_TEXT_DEC;
            st->font_flags &= (uint16_t)~(AW_FONT_UNDERLINE | AW_FONT_STRIKE | AW_FONT_NO_UNDERLINE | AW_FONT_OVERLINE);
            if (strcasestr(val, "none")) st->font_flags |= AW_FONT_NO_UNDERLINE;
            if (strcasestr(val, "underline")) st->font_flags |= AW_FONT_UNDERLINE;
            if (strcasestr(val, "line-through")) st->font_flags |= AW_FONT_STRIKE;
            if (strcasestr(val, "overline")) st->font_flags |= AW_FONT_OVERLINE;
        } else if (strcasecmp(prop, "text-transform") == 0) {
            new_bits |= AW_CSS_SET_TEXT_XFORM;
            st->font_flags &= (uint16_t)~(AW_FONT_UPPERCASE | AW_FONT_LOWERCASE | AW_FONT_CAPITALIZE);
            if (strcasestr(val, "uppercase")) st->font_flags |= AW_FONT_UPPERCASE;
            else if (strcasestr(val, "lowercase")) st->font_flags |= AW_FONT_LOWERCASE;
            else if (strcasestr(val, "capitalize")) st->font_flags |= AW_FONT_CAPITALIZE;
        } else if (strcasecmp(prop, "white-space") == 0) {
            new_bits |= AW_CSS_SET_WHITE_SPACE;
            st->font_flags &= (uint16_t)~(AW_FONT_NOWRAP | AW_FONT_PRE);
            if (strcasestr(val, "nowrap")) st->font_flags |= AW_FONT_NOWRAP;
            else if (strcasestr(val, "pre")) st->font_flags |= AW_FONT_PRE;
        } else if (strcasecmp(prop, "text-align") == 0) {
            new_bits |= AW_CSS_SET_ALIGN;
            if (strcasecmp(val, "center") == 0) st->align = 1;
            else if (strcasecmp(val, "right") == 0 || strcasecmp(val, "end") == 0) st->align = 2;
            else st->align = 0;
        } else if (strcasecmp(prop, "display") == 0) {
            new_bits |= AW_CSS_SET_DISPLAY;
            if (strcasecmp(val, "none") == 0) st->display = AW_DISP_NONE;
            else if (strcasecmp(val, "inline-flex") == 0) st->display = AW_DISP_INLINE_FLEX;
            else if (strcasecmp(val, "flex") == 0) st->display = AW_DISP_FLEX;
            else if (strcasecmp(val, "grid") == 0 || strcasecmp(val, "inline-grid") == 0) st->display = AW_DISP_GRID;
            else if (strcasecmp(val, "inline-block") == 0) st->display = AW_DISP_INLINE_BLOCK;
            else if (strcasecmp(val, "inline") == 0) st->display = AW_DISP_INLINE;
            else if (strcasecmp(val, "table-row") == 0) st->display = AW_DISP_TABLE_ROW;
            else if (strcasecmp(val, "table-cell") == 0) st->display = AW_DISP_TABLE_CELL;
            else if (strcasecmp(val, "table") == 0) st->display = AW_DISP_TABLE;
            else if (strcasecmp(val, "list-item") == 0) st->display = AW_DISP_LIST_ITEM;
            else st->display = AW_DISP_BLOCK;
        } else if (strcasecmp(prop, "visibility") == 0) {
            new_bits |= AW_CSS_SET_VISIBILITY;
            st->visibility_hidden = (strcasecmp(val, "hidden") == 0 || strcasecmp(val, "collapse") == 0) ? 1U : 0U;
        } else if (strcasecmp(prop, "opacity") == 0) {
            double op = strtod(val, NULL);
            if (op < 0.0) op = 0.0;
            if (op > 1.0) op = 1.0;
            st->opacity = (uint8_t)(op * 255.0 + 0.5);
            new_bits |= AW_CSS_SET_OPACITY;
        } else if (strcasecmp(prop, "float") == 0) {
            new_bits |= AW_CSS_SET_FLOAT;
            if (strcasecmp(val, "left") == 0) st->float_mode = AW_FLOAT_LEFT;
            else if (strcasecmp(val, "right") == 0) st->float_mode = AW_FLOAT_RIGHT;
            else st->float_mode = AW_FLOAT_NONE;
        } else if (strcasecmp(prop, "clear") == 0) {
            new_bits |= AW_CSS_SET_CLEAR;
            if (strcasecmp(val, "both") == 0) st->clear_mode = AW_CLEAR_BOTH;
            else if (strcasecmp(val, "left") == 0) st->clear_mode = AW_CLEAR_LEFT;
            else if (strcasecmp(val, "right") == 0) st->clear_mode = AW_CLEAR_RIGHT;
            else st->clear_mode = AW_CLEAR_NONE;
        } else if (strcasecmp(prop, "list-style") == 0 || strcasecmp(prop, "list-style-type") == 0) {
            new_bits |= AW_CSS_SET_LIST_STYLE;
            if (strcasestr(val, "none")) { st->list_style_none = 1; st->list_style_type = AW_LIST_NONE; }
            else if (strcasestr(val, "decimal")) { st->list_style_none = 0; st->list_style_type = AW_LIST_DECIMAL; }
            else if (strcasestr(val, "lower-alpha") || strcasestr(val, "lower-latin")) { st->list_style_none = 0; st->list_style_type = AW_LIST_LOWER_ALPHA; }
            else if (strcasestr(val, "upper-alpha") || strcasestr(val, "upper-latin")) { st->list_style_none = 0; st->list_style_type = AW_LIST_UPPER_ALPHA; }
            else if (strcasestr(val, "square")) { st->list_style_none = 0; st->list_style_type = AW_LIST_SQUARE; }
            else if (strcasestr(val, "circle")) { st->list_style_none = 0; st->list_style_type = AW_LIST_CIRCLE; }
            else { st->list_style_none = 0; st->list_style_type = AW_LIST_DISC; }
        } else if (strcasecmp(prop, "margin") == 0) {
            aw_parse_box_quad(val, cur_px, vw, vh, &st->mar_top, &st->mar_right,
                              &st->mar_bottom, &st->mar_left, &st->mar_auto_mask, true);
            new_bits |= AW_CSS_SET_MAR_T | AW_CSS_SET_MAR_R | AW_CSS_SET_MAR_B | AW_CSS_SET_MAR_L | AW_CSS_SET_MAR_AUTO;
        } else if (strcasecmp(prop, "margin-inline") == 0) {
            char toks[2][64]; int n = aw_split_ws_tokens(val, toks, 2);
            if (n >= 1) {
                bool al = false, ar = false;
                aw_parse_length(toks[0], cur_px, vw, vh, &st->mar_left, NULL, &al);
                aw_parse_length(n >= 2 ? toks[1] : toks[0], cur_px, vw, vh, &st->mar_right, NULL, &ar);
                st->mar_auto_mask = (uint8_t)((al ? AW_MAR_AUTO_LEFT : 0) | (ar ? AW_MAR_AUTO_RIGHT : 0));
                new_bits |= AW_CSS_SET_MAR_L | AW_CSS_SET_MAR_R | AW_CSS_SET_MAR_AUTO;
            }
        } else if (strcasecmp(prop, "margin-block") == 0) {
            char toks[2][64]; int n = aw_split_ws_tokens(val, toks, 2);
            if (n >= 1) {
                aw_parse_length(toks[0], cur_px, vw, vh, &st->mar_top, NULL, NULL);
                aw_parse_length(n >= 2 ? toks[1] : toks[0], cur_px, vw, vh, &st->mar_bottom, NULL, NULL);
                new_bits |= AW_CSS_SET_MAR_T | AW_CSS_SET_MAR_B;
            }
        } else if (strcasecmp(prop, "margin-top") == 0) {
            aw_parse_length(val, cur_px, vw, vh, &st->mar_top, NULL, NULL);
            new_bits |= AW_CSS_SET_MAR_T;
        } else if (strcasecmp(prop, "margin-bottom") == 0) {
            aw_parse_length(val, cur_px, vw, vh, &st->mar_bottom, NULL, NULL);
            new_bits |= AW_CSS_SET_MAR_B;
        } else if (strcasecmp(prop, "margin-left") == 0) {
            bool is_auto = false;
            aw_parse_length(val, cur_px, vw, vh, &st->mar_left, NULL, &is_auto);
            if (is_auto) st->mar_auto_mask |= AW_MAR_AUTO_LEFT;
            else st->mar_auto_mask &= (uint8_t)~AW_MAR_AUTO_LEFT;
            new_bits |= AW_CSS_SET_MAR_L | AW_CSS_SET_MAR_AUTO;
        } else if (strcasecmp(prop, "margin-right") == 0) {
            bool is_auto = false;
            aw_parse_length(val, cur_px, vw, vh, &st->mar_right, NULL, &is_auto);
            if (is_auto) st->mar_auto_mask |= AW_MAR_AUTO_RIGHT;
            else st->mar_auto_mask &= (uint8_t)~AW_MAR_AUTO_RIGHT;
            new_bits |= AW_CSS_SET_MAR_R | AW_CSS_SET_MAR_AUTO;
        } else if (strcasecmp(prop, "padding") == 0) {
            aw_parse_box_quad(val, cur_px, vw, vh, &st->pad_top, &st->pad_right,
                              &st->pad_bottom, &st->pad_left, NULL, false);
            new_bits |= AW_CSS_SET_PAD_T | AW_CSS_SET_PAD_R | AW_CSS_SET_PAD_B | AW_CSS_SET_PAD_L;
        } else if (strcasecmp(prop, "padding-inline") == 0) {
            char toks[2][64]; int n = aw_split_ws_tokens(val, toks, 2);
            if (n >= 1) {
                aw_parse_length(toks[0], cur_px, vw, vh, &st->pad_left, NULL, NULL);
                aw_parse_length(n >= 2 ? toks[1] : toks[0], cur_px, vw, vh, &st->pad_right, NULL, NULL);
                new_bits |= AW_CSS_SET_PAD_L | AW_CSS_SET_PAD_R;
            }
        } else if (strcasecmp(prop, "padding-block") == 0) {
            char toks[2][64]; int n = aw_split_ws_tokens(val, toks, 2);
            if (n >= 1) {
                aw_parse_length(toks[0], cur_px, vw, vh, &st->pad_top, NULL, NULL);
                aw_parse_length(n >= 2 ? toks[1] : toks[0], cur_px, vw, vh, &st->pad_bottom, NULL, NULL);
                new_bits |= AW_CSS_SET_PAD_T | AW_CSS_SET_PAD_B;
            }
        } else if (strcasecmp(prop, "padding-top") == 0) {
            aw_parse_length(val, cur_px, vw, vh, &st->pad_top, NULL, NULL);
            new_bits |= AW_CSS_SET_PAD_T;
        } else if (strcasecmp(prop, "padding-bottom") == 0) {
            aw_parse_length(val, cur_px, vw, vh, &st->pad_bottom, NULL, NULL);
            new_bits |= AW_CSS_SET_PAD_B;
        } else if (strcasecmp(prop, "padding-left") == 0) {
            aw_parse_length(val, cur_px, vw, vh, &st->pad_left, NULL, NULL);
            new_bits |= AW_CSS_SET_PAD_L;
        } else if (strcasecmp(prop, "padding-right") == 0) {
            aw_parse_length(val, cur_px, vw, vh, &st->pad_right, NULL, NULL);
            new_bits |= AW_CSS_SET_PAD_R;
        } else if (strcasecmp(prop, "width") == 0) {
            bool is_auto = false; int16_t px = 0; uint8_t pct = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, &pct, &is_auto) && !is_auto) {
                st->width_px = pct ? 0 : px;
                st->width_pct = pct;
                new_bits |= AW_CSS_SET_WIDTH;
            }
        } else if (strcasecmp(prop, "max-width") == 0) {
            bool is_auto = false; int16_t px = 0; uint8_t pct = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, &pct, &is_auto) && !is_auto) {
                st->max_width_px = pct ? 0 : px;
                st->max_width_pct = pct;
                new_bits |= AW_CSS_SET_MAX_WIDTH;
            }
        } else if (strcasecmp(prop, "min-width") == 0) {
            int16_t px = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, NULL, NULL)) {
                st->min_width_px = px; new_bits |= AW_CSS_SET_MIN_WIDTH;
            }
        } else if (strcasecmp(prop, "height") == 0) {
            bool is_auto = false; int16_t px = 0; uint8_t pct = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, &pct, &is_auto) && !is_auto && !pct && px > 0) {
                st->height_px = px; new_bits |= AW_CSS_SET_HEIGHT;
            }
        } else if (strcasecmp(prop, "min-height") == 0) {
            int16_t px = 0; uint8_t pct = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, &pct, NULL) && !pct && px > 0) {
                st->min_height_px = px; new_bits |= AW_CSS_SET_MIN_HEIGHT;
            }
        } else if (strcasecmp(prop, "flex-direction") == 0) {
            new_bits |= AW_CSS_SET_FLEX_DIR;
            st->flex_dir = strcasestr(val, "column") ? 1U : 0U;
        } else if (strcasecmp(prop, "flex-wrap") == 0) {
            new_bits |= AW_CSS_SET_FLEX_WRAP;
            st->flex_wrap = (strcasestr(val, "wrap") && !strcasestr(val, "nowrap")) ? 1U : 0U;
        } else if (strcasecmp(prop, "flex-flow") == 0) {
            new_bits |= AW_CSS_SET_FLEX_DIR | AW_CSS_SET_FLEX_WRAP;
            st->flex_dir = strcasestr(val, "column") ? 1U : 0U;
            st->flex_wrap = (strcasestr(val, "wrap") && !strcasestr(val, "nowrap")) ? 1U : 0U;
        } else if (strcasecmp(prop, "justify-content") == 0 || strcasecmp(prop, "place-content") == 0) {
            new_bits |= AW_CSS_SET_JUSTIFY;
            if (strcasestr(val, "space-between")) st->justify = AW_JUSTIFY_BETWEEN;
            else if (strcasestr(val, "space-evenly")) st->justify = AW_JUSTIFY_EVENLY;
            else if (strcasestr(val, "space-around")) st->justify = AW_JUSTIFY_AROUND;
            else if (strcasestr(val, "center")) st->justify = AW_JUSTIFY_CENTER;
            else if (strcasestr(val, "end") || strcasestr(val, "right")) st->justify = AW_JUSTIFY_END;
            else st->justify = AW_JUSTIFY_START;
        } else if (strcasecmp(prop, "align-items") == 0 || strcasecmp(prop, "place-items") == 0) {
            new_bits |= AW_CSS_SET_ALIGN_ITEMS;
            if (strcasestr(val, "center")) st->align_items = AW_ALIGN_CENTER;
            else if (strcasestr(val, "end")) st->align_items = AW_ALIGN_END;
            else if (strcasestr(val, "start") || strcasestr(val, "baseline")) st->align_items = AW_ALIGN_START;
            else st->align_items = AW_ALIGN_STRETCH;
        } else if (strcasecmp(prop, "align-self") == 0) {
            new_bits |= AW_CSS_SET_ALIGN_SELF;
            if (strcasestr(val, "center")) st->align_self = 2;
            else if (strcasestr(val, "end")) st->align_self = 3;
            else if (strcasestr(val, "start")) st->align_self = 1;
            else if (strcasestr(val, "stretch")) st->align_self = 4;
            else st->align_self = 0;
        } else if (strcasecmp(prop, "flex-grow") == 0) {
            int g = atoi(val);
            st->flex_grow = (uint8_t)(g < 0 ? 0 : (g > 16 ? 16 : g));
            new_bits |= AW_CSS_SET_FLEX_GROW;
        } else if (strcasecmp(prop, "flex-basis") == 0) {
            bool is_auto = false; int16_t px = 0; uint8_t pct = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, &pct, &is_auto) && !is_auto) {
                st->flex_basis_px = pct ? 0 : px;
                st->flex_basis_pct = pct;
                new_bits |= AW_CSS_SET_FLEX_BASIS;
            }
        } else if (strcasecmp(prop, "flex") == 0) {
            char toks[3][64]; int n = aw_split_ws_tokens(val, toks, 3);
            if (n >= 1 && strcasecmp(toks[0], "none") == 0) {
                st->flex_grow = 0; new_bits |= AW_CSS_SET_FLEX_GROW;
            } else if (n >= 1 && strcasecmp(toks[0], "auto") == 0) {
                st->flex_grow = 1; new_bits |= AW_CSS_SET_FLEX_GROW;
            } else if (n >= 1) {
                int g = atoi(toks[0]);
                if (g >= 0 && g <= 16) { st->flex_grow = (uint8_t)g; new_bits |= AW_CSS_SET_FLEX_GROW; }
                if (n >= 3) {
                    bool is_auto = false; int16_t px = 0; uint8_t pct = 0;
                    if (aw_parse_length(toks[2], cur_px, vw, vh, &px, &pct, &is_auto) && !is_auto) {
                        st->flex_basis_px = pct ? 0 : px;
                        st->flex_basis_pct = pct;
                        new_bits |= AW_CSS_SET_FLEX_BASIS;
                    }
                }
            }
        } else if (strcasecmp(prop, "gap") == 0 || strcasecmp(prop, "grid-gap") == 0) {
            char toks[2][64]; int n = aw_split_ws_tokens(val, toks, 2);
            int16_t g1 = 0, g2 = 0;
            if (n >= 1 && aw_parse_length(toks[0], cur_px, vw, vh, &g1, NULL, NULL)) {
                if (g1 < 0) g1 = 0;
                if (g1 > 64) g1 = 64;
                st->row_gap_px = g1;
                if (n >= 2 && aw_parse_length(toks[1], cur_px, vw, vh, &g2, NULL, NULL)) {
                    if (g2 < 0) g2 = 0;
                    if (g2 > 64) g2 = 64;
                    st->gap_px = g2;
                } else {
                    st->gap_px = g1;
                }
                new_bits |= AW_CSS_SET_GAP | AW_CSS_SET_ROW_GAP;
            }
        } else if (strcasecmp(prop, "column-gap") == 0 || strcasecmp(prop, "grid-column-gap") == 0) {
            int16_t px = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, NULL, NULL)) {
                if (px < 0) px = 0;
                if (px > 64) px = 64;
                st->gap_px = px; new_bits |= AW_CSS_SET_GAP;
            }
        } else if (strcasecmp(prop, "row-gap") == 0 || strcasecmp(prop, "grid-row-gap") == 0) {
            int16_t px = 0;
            if (aw_parse_length(val, cur_px, vw, vh, &px, NULL, NULL)) {
                if (px < 0) px = 0;
                if (px > 64) px = 64;
                st->row_gap_px = px; new_bits |= AW_CSS_SET_ROW_GAP;
            }
        } else if (strcasecmp(prop, "grid-template-columns") == 0) {
            aw_parse_grid_cols(val, st, cur_px, vw, vh);
            if (st->set_mask & AW_CSS_SET_GRID_COLS) new_bits |= AW_CSS_SET_GRID_COLS;
        } else if (strcasecmp(prop, "grid-column") == 0) {
            const char *sp = strcasestr(val, "span");
            if (sp) {
                int s = atoi(sp + 4);
                if (s >= 1 && s <= 12) { st->grid_col_span = (uint8_t)s; new_bits |= AW_CSS_SET_GRID_SPAN; }
            }
        }

        if (new_bits) {
            st->set_mask = prev_mask | new_bits;
            if (is_imp) st->important_mask |= new_bits;
        }
    }
}

/* ==================== Selector Parser & Hash Index ==================== */
static bool aw_is_ident_ch(unsigned char c) {
    return isalnum(c) || c == '-' || c == '_';
}

static bool aw_parse_nth(const char *s, size_t len, int8_t *out_a, int8_t *out_b) {
    char buf[32];
    size_t k = 0;
    for (size_t i = 0; i < len && k + 1 < sizeof(buf); i++) {
        if (!isspace((unsigned char)s[i])) buf[k++] = (char)tolower((unsigned char)s[i]);
    }
    buf[k] = 0;
    if (!buf[0]) return false;
    if (strcmp(buf, "odd") == 0)  { *out_a = 2; *out_b = 1; return true; }
    if (strcmp(buf, "even") == 0) { *out_a = 2; *out_b = 0; return true; }
    const char *np = strchr(buf, 'n');
    if (!np) {
        *out_a = 0;
        *out_b = (int8_t)atoi(buf);
        return true;
    }
    if (np == buf) *out_a = 1;
    else if (np == buf + 1 && buf[0] == '+') *out_a = 1;
    else if (np == buf + 1 && buf[0] == '-') *out_a = -1;
    else *out_a = (int8_t)atoi(buf);
    *out_b = np[1] ? (int8_t)atoi(np + 1) : 0;
    return true;
}

static bool aw_parse_simple_selector(aw_tab_t *tab, const char *s, size_t len,
                                     aw_sel_part_t *part, uint32_t *spec, bool arena_alloc) {
    memset(part, 0, sizeof(*part));
    const char *p = s;
    const char *end = s + len;
    uint32_t ids = 0, clss = 0, tags = 0;

    while (p < end) {
        if (*p == '*') {
            part->universal = 1;
            p++;
        } else if (*p == '#') {
            p++;
            const char *st = p;
            while (p < end && aw_is_ident_ch((unsigned char)*p)) p++;
            if (p == st) return false;
            size_t l = (size_t)(p - st);
            part->id = arena_alloc ? aw_arena_strdup_n(&tab->doc_arena, st, l) : strndup(st, l);
            part->id_hash = aw_hash_cs_n(st, l);
            ids++;
        } else if (*p == '.') {
            if (part->cls1 && part->cls2) return false;
            p++;
            const char *st = p;
            while (p < end && aw_is_ident_ch((unsigned char)*p)) p++;
            if (p == st) return false;
            size_t l = (size_t)(p - st);
            char *cs = arena_alloc ? aw_arena_strdup_n(&tab->doc_arena, st, l) : strndup(st, l);
            if (!part->cls1) {
                part->cls1 = cs;
                part->cls1_hash = aw_hash_cs_n(st, l);
            } else {
                part->cls2 = cs;
            }
            clss++;
        } else if (*p == '[') {
            if (part->attr_name) return false;
            p++;
            const char *rb = (const char *)memchr(p, ']', (size_t)(end - p));
            if (!rb) return false;
            const char *eq = (const char *)memchr(p, '=', (size_t)(rb - p));
            const char *an = p;
            size_t al = eq ? (size_t)(eq - p) : (size_t)(rb - p);
            aw_trim_slice(&an, &al);
            uint8_t op = eq ? AW_ATTROP_EQ : AW_ATTROP_EXISTS;
            if (eq && al > 0) {
                char oc = an[al - 1];
                if (oc == '~') { op = AW_ATTROP_WORD; al--; }
                else if (oc == '^') { op = AW_ATTROP_PREFIX; al--; }
                else if (oc == '$') { op = AW_ATTROP_SUFFIX; al--; }
                else if (oc == '*') { op = AW_ATTROP_SUBSTR; al--; }
                else if (oc == '|') { op = AW_ATTROP_DASH; al--; }
            }
            aw_trim_slice(&an, &al);
            part->attr_op = op;
            if (al > 0) part->attr_name = arena_alloc ? aw_arena_strdup_n(&tab->doc_arena, an, al) : strndup(an, al);
            if (eq) {
                const char *av = eq + 1;
                size_t avl = (size_t)(rb - av);
                aw_trim_slice(&av, &avl);
                if (avl >= 2 && (av[avl - 1] == 'i' || av[avl - 1] == 'I') &&
                    (isspace((unsigned char)av[avl - 2]) || av[avl - 2] == '"' || av[avl - 2] == '\'')) {
                    part->attr_ci = 1;
                    avl--;
                    aw_trim_slice(&av, &avl);
                }
                if (avl >= 2 && (av[0] == '"' || av[0] == '\'') && av[avl - 1] == av[0]) { av++; avl -= 2; }
                if (avl > 0) part->attr_val = arena_alloc ? aw_arena_strdup_n(&tab->doc_arena, av, avl) : strndup(av, avl);
            }
            clss++;
            p = rb + 1;
        } else if (*p == ':') {
            p++;
            if (p < end && *p == ':') return false; /* pseudo-elements like ::before/::after */
            const char *ps = p;
            while (p < end && aw_is_ident_ch((unsigned char)*p)) p++;
            size_t pl = (size_t)(p - ps);
            const char *arg_s = NULL;
            size_t arg_l = 0;
            if (p < end && *p == '(') {
                int par = 1;
                p++;
                arg_s = p;
                while (p < end && par > 0) { if (*p == '(') par++; else if (*p == ')') { par--; if (par == 0) break; } p++; }
                arg_l = (size_t)(p - arg_s);
                if (p < end && *p == ')') p++;
                aw_trim_slice(&arg_s, &arg_l);
            }
            if (pl == 4 && strncasecmp(ps, "root", 4) == 0) {
                part->pseudo = AW_PSEUDO_ROOT; clss++;
            } else if (pl == 11 && strncasecmp(ps, "first-child", 11) == 0) {
                part->pseudo = AW_PSEUDO_FIRST_CHILD; clss++;
            } else if (pl == 10 && strncasecmp(ps, "last-child", 10) == 0) {
                part->pseudo = AW_PSEUDO_LAST_CHILD; clss++;
            } else if (pl == 10 && strncasecmp(ps, "only-child", 10) == 0) {
                part->pseudo = AW_PSEUDO_ONLY_CHILD; clss++;
            } else if (pl == 5 && strncasecmp(ps, "empty", 5) == 0) {
                part->pseudo = AW_PSEUDO_EMPTY; clss++;
            } else if (pl == 9 && strncasecmp(ps, "nth-child", 9) == 0 && arg_s && arg_l > 0) {
                if (aw_parse_nth(arg_s, arg_l, &part->nth_a, &part->nth_b)) {
                    part->pseudo = AW_PSEUDO_NTH_CHILD; clss++;
                } else return false;
            } else if (pl == 14 && strncasecmp(ps, "nth-last-child", 14) == 0 && arg_s && arg_l > 0) {
                if (aw_parse_nth(arg_s, arg_l, &part->nth_a, &part->nth_b)) {
                    part->pseudo = AW_PSEUDO_NTH_LAST; clss++;
                } else return false;
            } else if (pl == 3 && strncasecmp(ps, "not", 3) == 0 && arg_s && arg_l > 0) {
                if (arg_s[0] == '.' && arg_l > 1) {
                    part->pseudo = AW_PSEUDO_NOT_CLS;
                    part->not_val = arena_alloc ? aw_arena_strdup_n(&tab->doc_arena, arg_s + 1, arg_l - 1) : strndup(arg_s + 1, arg_l - 1);
                    clss++;
                } else if (arg_s[0] == '#' && arg_l > 1) {
                    part->pseudo = AW_PSEUDO_NOT_ID;
                    part->not_val = arena_alloc ? aw_arena_strdup_n(&tab->doc_arena, arg_s + 1, arg_l - 1) : strndup(arg_s + 1, arg_l - 1);
                    ids++;
                } else if (aw_is_ident_ch((unsigned char)arg_s[0])) {
                    part->pseudo = AW_PSEUDO_NOT_TAG;
                    part->not_val = arena_alloc ? aw_arena_strdup_n(&tab->doc_arena, arg_s, arg_l) : strndup(arg_s, arg_l);
                    tags++;
                } else {
                    return false;
                }
            } else if (pl == 4 && strncasecmp(ps, "link", 4) == 0) {
                clss++;
            } else if (pl == 2 && strncasecmp(ps, "is", 2) == 0 && arg_s && arg_l > 0) {
                /* Simple :is(tag|.cls) fallback on first branch */
                const char *cm = (const char *)memchr(arg_s, ',', arg_l);
                size_t fl = cm ? (size_t)(cm - arg_s) : arg_l;
                aw_trim_slice(&arg_s, &fl);
                if (arg_s[0] == '.' && fl > 1 && !part->cls1) {
                    part->cls1 = arena_alloc ? aw_arena_strdup_n(&tab->doc_arena, arg_s + 1, fl - 1) : strndup(arg_s + 1, fl - 1);
                    part->cls1_hash = aw_hash_cs_n(arg_s + 1, fl - 1);
                    clss++;
                } else if (aw_is_ident_ch((unsigned char)arg_s[0]) && !part->tag) {
                    part->tag = arena_alloc ? aw_arena_strdup_n(&tab->doc_arena, arg_s, fl) : strndup(arg_s, fl);
                    part->tag_hash = aw_hash_ci_n(arg_s, fl);
                    tags++;
                } else return false;
            } else if (pl == 5 && strncasecmp(ps, "where", 5) == 0) {
                part->universal = 1; /* zero specificity */
            } else {
                /* Reject dynamic pseudo-classes (:hover, :active, :focus, :visited, :checked) */
                return false;
            }
        } else if (aw_is_ident_ch((unsigned char)*p)) {
            const char *st = p;
            while (p < end && aw_is_ident_ch((unsigned char)*p)) p++;
            size_t l = (size_t)(p - st);
            part->tag = arena_alloc ? aw_arena_strdup_n(&tab->doc_arena, st, l) : strndup(st, l);
            part->tag_hash = aw_hash_ci_n(st, l);
            tags++;
        } else {
            return false;
        }
    }
    if (!part->tag && !part->id && !part->cls1 && !part->attr_name && !part->pseudo && !part->universal) {
        return false;
    }
    if (spec) *spec += (ids << 16) | (clss << 8) | tags;
    return true;
}

static bool aw_parse_selector_chain(aw_tab_t *tab, const char *sel, size_t len,
                                    aw_css_rule_t *out, bool arena_alloc) {
    memset(out, 0, sizeof(*out));
    aw_trim_slice(&sel, &len);
    if (len == 0) return false;
    const char *p = sel;
    const char *end = sel + len;
    int count = 0;
    uint32_t spec = 0;

    while (p < end && count < AW_SEL_MAX_PARTS) {
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p >= end) break;
        const char *st = p;
        int brk = 0, par = 0;
        while (p < end) {
            char c = *p;
            if (c == '[') brk++;
            else if (c == ']' && brk > 0) brk--;
            else if (c == '(') par++;
            else if (c == ')' && par > 0) par--;
            else if (brk == 0 && par == 0 && (isspace((unsigned char)c) || c == '>' || c == '+' || c == '~')) break;
            p++;
        }
        if (p == st) {
            p++;
            continue;
        }
        if (!aw_parse_simple_selector(tab, st, (size_t)(p - st), &out->parts[count], &spec, arena_alloc)) {
            return false;
        }
        while (p < end && isspace((unsigned char)*p)) p++;
        uint8_t comb = AW_COMB_DESCENDANT;
        if (p < end && *p == '>') { comb = AW_COMB_CHILD; p++; }
        else if (p < end && *p == '+') { comb = AW_COMB_ADJ_SIBLING; p++; }
        else if (p < end && *p == '~') { comb = AW_COMB_GEN_SIBLING; p++; }
        out->parts[count].combinator = comb;
        count++;
    }
    if (count == 0) return false;
    if (p < end) return false;
    out->part_count = (uint8_t)count;
    out->specificity = spec;
    return true;
}

static void aw_free_temp_rule(aw_css_rule_t *r) {
    for (int i = 0; i < r->part_count; i++) {
        free((void *)r->parts[i].tag);
        free((void *)r->parts[i].id);
        free((void *)r->parts[i].cls1);
        free((void *)r->parts[i].cls2);
        free((void *)r->parts[i].attr_name);
        free((void *)r->parts[i].attr_val);
        free((void *)r->parts[i].not_val);
    }
}

static void aw_index_rule(aw_tab_t *tab, int rule_idx) {
    aw_css_rule_t *r = &tab->rules[rule_idx];
    const aw_sel_part_t *subj = &r->parts[r->part_count - 1];
    if (subj->id) {
        uint32_t b = subj->id_hash & (AW_CSS_BUCKETS - 1);
        r->next_in_bucket = tab->id_buckets[b];
        tab->id_buckets[b] = (int16_t)rule_idx;
    } else if (subj->cls1) {
        uint32_t b = subj->cls1_hash & (AW_CSS_BUCKETS - 1);
        r->next_in_bucket = tab->cls_buckets[b];
        tab->cls_buckets[b] = (int16_t)rule_idx;
    } else if (subj->tag) {
        uint32_t b = subj->tag_hash & (AW_CSS_BUCKETS - 1);
        r->next_in_bucket = tab->tag_buckets[b];
        tab->tag_buckets[b] = (int16_t)rule_idx;
    } else {
        r->next_in_bucket = tab->univ_head;
        tab->univ_head = (int16_t)rule_idx;
    }
}

/* ==================== @media Evaluator & Stylesheet Parser ==================== */
static bool aw_eval_single_media_query(const char *q, size_t len, int viewport_w) {
    int viewport_h = 500;
    char buf[256];
    size_t k = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    memcpy(buf, q, k); buf[k] = 0;
    aw_trim_inplace(buf);
    if (!buf[0]) return true;

    bool negate = false;
    const char *p = buf;
    if (strncasecmp(p, "not ", 4) == 0) { negate = true; p += 4; }
    else if (strncasecmp(p, "only ", 5) == 0) { p += 5; }

    bool res = true;
    if (strncasecmp(p, "print", 5) == 0 && (!p[5] || isspace((unsigned char)p[5]))) res = false;
    else if (strncasecmp(p, "speech", 6) == 0 && (!p[6] || isspace((unsigned char)p[6]))) res = false;
    else if (strncasecmp(p, "aural", 5) == 0 && (!p[5] || isspace((unsigned char)p[5]))) res = false;

    if (res && strcasestr(p, "prefers-color-scheme")) {
        if (strcasestr(p, "dark")) res = false;
        else if (strcasestr(p, "light")) res = true;
    }
    if (res && strcasestr(p, "prefers-contrast") && strcasestr(p, "more")) res = false;
    if (res && strcasestr(p, "prefers-reduced-motion") && strcasestr(p, "reduce")) res = false;
    if (res && strcasestr(p, "orientation")) {
        if (strcasestr(p, "portrait") && viewport_w >= viewport_h) res = false;
        if (strcasestr(p, "landscape") && viewport_w < viewport_h) res = false;
    }

    const char *mw = strcasestr(p, "max-width");
    if (res && mw) {
        const char *col = strchr(mw, ':');
        if (col) {
            int16_t px = 0;
            if (aw_parse_length(col + 1, 14, viewport_w, viewport_h, &px, NULL, NULL) && px > 0) {
                if (viewport_w > px) res = false;
            }
        }
    }
    const char *mnw = strcasestr(p, "min-width");
    if (res && mnw) {
        const char *col = strchr(mnw, ':');
        if (col) {
            int16_t px = 0;
            if (aw_parse_length(col + 1, 14, viewport_w, viewport_h, &px, NULL, NULL) && px > 0) {
                if (viewport_w < px) res = false;
            }
        }
    }
    const char *mh = strcasestr(p, "max-height");
    if (res && mh) {
        const char *col = strchr(mh, ':');
        if (col) {
            int16_t px = 0;
            if (aw_parse_length(col + 1, 14, viewport_w, viewport_h, &px, NULL, NULL) && px > 0) {
                if (viewport_h > px) res = false;
            }
        }
    }
    const char *mnh = strcasestr(p, "min-height");
    if (res && mnh) {
        const char *col = strchr(mnh, ':');
        if (col) {
            int16_t px = 0;
            if (aw_parse_length(col + 1, 14, viewport_w, viewport_h, &px, NULL, NULL) && px > 0) {
                if (viewport_h < px) res = false;
            }
        }
    }
    return negate ? !res : res;
}

static bool aw_eval_media_list(const char *cond, size_t len, int viewport_w) {
    if (len == 0) return true;
    const char *p = cond;
    const char *end = cond + len;
    while (p < end) {
        const char *comma = (const char *)memchr(p, ',', (size_t)(end - p));
        size_t ql = comma ? (size_t)(comma - p) : (size_t)(end - p);
        if (aw_eval_single_media_query(p, ql, viewport_w)) return true;
        if (!comma) break;
        p = comma + 1;
    }
    return false;
}

static const char *aw_skip_css_block(const char *p, const char *end) {
    /* p points at '{' */
    int depth = 0;
    char qch = 0;
    while (p < end) {
        char c = *p;
        if (qch) { if (c == qch) qch = 0; }
        else if (c == '"' || c == '\'') qch = c;
        else if (c == '/' && p + 1 < end && p[1] == '*') {
            p += 2;
            while (p + 1 < end && !(p[0] == '*' && p[1] == '/')) p++;
            if (p + 1 < end) p += 2;
            continue;
        } else if (c == '{') depth++;
        else if (c == '}') {
            depth--;
            if (depth <= 0) return p + 1;
        }
        p++;
    }
    return end;
}

static char *aw_strip_css_comments(const char *css, size_t len, size_t *out_len) {
    char *dst = (char *)malloc(len + 1U);
    if (!dst) return NULL;
    size_t o = 0;
    char qch = 0;
    for (size_t i = 0; i < len; i++) {
        char c = css[i];
        if (qch) {
            dst[o++] = c;
            if (c == qch && (i == 0 || css[i - 1] != '\\')) qch = 0;
        } else if (c == '"' || c == '\'') {
            qch = c;
            dst[o++] = c;
        } else if (c == '/' && i + 1 < len && css[i + 1] == '*') {
            i += 2;
            while (i + 1 < len && !(css[i] == '*' && css[i + 1] == '/')) i++;
            i++; /* loop increments past '/' */
            dst[o++] = ' ';
        } else {
            dst[o++] = c;
        }
    }
    dst[o] = 0;
    if (out_len) *out_len = o;
    return dst;
}

static void aw_css_parse_clean(aw_app_t *app, aw_tab_t *tab, const char *p, const char *end,
                               int viewport_w, int depth) {
    if (!tab || depth > 6) return;
    if (viewport_w <= 0) viewport_w = AW_DEFAULT_W;
    int rule_cap = aw_cap_rules(app);

    while (p < end) {
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p >= end) break;

        /* At-rules (@media, @supports, @layer, @keyframes, @font-face, @import, ...) */
        if (*p == '@') {
            const char *st = p;
            while (p < end && *p != '{' && *p != ';') p++;
            if (p >= end) break;
            if (*p == ';') { p++; continue; }
            const char *body_open = p;
            const char *after = aw_skip_css_block(body_open, end);
            const char *inner_end = (after > body_open + 1 && after[-1] == '}') ? after - 1 : after;

            size_t hdr_len = (size_t)(body_open - st);
            if (hdr_len >= 6 && strncasecmp(st, "@media", 6) == 0) {
                const char *cond = st + 6;
                size_t clen = hdr_len - 6;
                if (aw_eval_media_list(cond, clen, viewport_w)) {
                    aw_css_parse_clean(app, tab, body_open + 1, inner_end, viewport_w, depth + 1);
                }
            } else if (hdr_len >= 9 && strncasecmp(st, "@supports", 9) == 0) {
                char shdr[160];
                size_t sl = hdr_len - 9;
                if (sl >= sizeof(shdr)) sl = sizeof(shdr) - 1U;
                memcpy(shdr, st + 9, sl);
                shdr[sl] = '\0';
                bool reject = (strcasestr(shdr, "not(") != NULL || strcasestr(shdr, "not (") != NULL) &&
                              (strcasestr(shdr, "flex") != NULL || strcasestr(shdr, "grid") != NULL);
                if (!reject) {
                    aw_css_parse_clean(app, tab, body_open + 1, inner_end, viewport_w, depth + 1);
                }
            } else if (hdr_len >= 6 && strncasecmp(st, "@layer", 6) == 0) {
                aw_css_parse_clean(app, tab, body_open + 1, inner_end, viewport_w, depth + 1);
            }
            /* @keyframes, @font-face, @page, @property skipped cleanly */
            p = after;
            continue;
        }

        const char *sel_start = p;
        const char *ob = p;
        while (ob < end && *ob != '{' && *ob != '}') ob++;
        if (ob >= end) break;
        if (*ob == '}') { p = ob + 1; continue; }
        const char *cb = aw_skip_css_block(ob, end);
        const char *decl_end = (cb > ob + 1 && cb[-1] == '}') ? cb - 1 : cb;

        size_t slen = (size_t)(ob - sel_start);
        size_t dlen = (size_t)(decl_end - (ob + 1));
        if (slen > 0 && dlen > 0 && tab->rule_count < rule_cap) {
            /* Parse declarations once (saving custom props only when a standalone selector is :root, html, or body) */
            bool might_save_vars = false;
            const char *sp = sel_start;
            const char *send = sel_start + slen;
            {
                const char *vp = sp;
                while (vp < send) {
                    const char *vc = vp;
                    int vbrk = 0, vpar = 0;
                    while (vc < send) {
                        if (*vc == '[') vbrk++;
                        else if (*vc == ']' && vbrk > 0) vbrk--;
                        else if (*vc == '(') vpar++;
                        else if (*vc == ')' && vpar > 0) vpar--;
                        else if (*vc == ',' && vbrk == 0 && vpar == 0) break;
                        vc++;
                    }
                    const char *ts = vp;
                    const char *te = vc;
                    while (ts < te && isspace((unsigned char)*ts)) ts++;
                    while (te > ts && isspace((unsigned char)te[-1])) te--;
                    size_t tl = (size_t)(te - ts);
                    if ((tl == 5 && strncasecmp(ts, ":root", 5) == 0) ||
                        (tl == 4 && strncasecmp(ts, "html", 4) == 0) ||
                        (tl == 4 && strncasecmp(ts, "body", 4) == 0)) {
                        might_save_vars = true;
                        break;
                    }
                    vp = (vc < send) ? vc + 1 : send;
                }
            }
            aw_css_style_t base_st;
            memset(&base_st, 0, sizeof(base_st));
            base_st.opacity = 255;
            aw_parse_decls(tab, ob + 1, dlen, &base_st, might_save_vars, viewport_w, 500);

            if (base_st.set_mask != 0) {
                /* Comma-separated selector list */
                while (sp < send && tab->rule_count < rule_cap) {
                    const char *comma = sp;
                    int brk = 0, par = 0;
                    while (comma < send) {
                        if (*comma == '[') brk++;
                        else if (*comma == ']' && brk > 0) brk--;
                        else if (*comma == '(') par++;
                        else if (*comma == ')' && par > 0) par--;
                        else if (*comma == ',' && brk == 0 && par == 0) break;
                        comma++;
                    }
                    size_t one_len = (size_t)(comma - sp);
                    if (one_len > 0 && one_len < 160 && aw_ensure_rules(app, tab)) {
                        aw_css_rule_t *r = &tab->rules[tab->rule_count];
                        if (aw_parse_selector_chain(tab, sp, one_len, r, true)) {
                            r->order = (uint16_t)tab->rule_count;
                            r->st = base_st;
                            r->next_in_bucket = -1;
                            aw_index_rule(tab, tab->rule_count);
                            tab->rule_count++;
                        }
                    }
                    sp = (comma < send) ? comma + 1 : send;
                }
            }
        }
        p = cb;
    }
}

static void aw_css_prescan_vars(aw_tab_t *tab, const char *p, const char *end) {
    if (!tab || !p) return;
    while (p < end) {
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p >= end) break;
        if (*p == '@') {
            while (p < end && *p != '{' && *p != ';') p++;
            if (p >= end) break;
            if (*p == ';') { p++; continue; }
            p = aw_skip_css_block(p, end);
            continue;
        }
        const char *sel = p;
        while (p < end && *p != '{' && *p != '}') p++;
        if (p >= end) break;
        if (*p == '}') { p++; continue; }
        const char *ob = p;
        const char *cb = aw_skip_css_block(ob, end);
        const char *de = (cb > ob + 1 && cb[-1] == '}') ? cb - 1 : cb;
        size_t sl = (size_t)(ob - sel);
        char sbuf[96];
        size_t cp = sl < sizeof(sbuf) - 1 ? sl : sizeof(sbuf) - 1;
        memcpy(sbuf, sel, cp); sbuf[cp] = 0;
        if (strcasestr(sbuf, ":root") || strcasestr(sbuf, "html") || strcasestr(sbuf, "body")) {
            const char *dp = ob + 1;
            while (dp < de) {
                while (dp < de && (isspace((unsigned char)*dp) || *dp == ';')) dp++;
                const char *col = dp;
                while (col < de && *col != ':' && *col != ';') col++;
                if (col >= de || *col != ':') { dp = (col < de) ? col + 1 : de; continue; }
                const char *np = dp; size_t nl = (size_t)(col - dp);
                aw_trim_slice(&np, &nl);
                const char *vp = col + 1;
                const char *semi = vp;
                int par = 0;
                while (semi < de) {
                    if (*semi == '(') par++;
                    else if (*semi == ')' && par > 0) par--;
                    else if (*semi == ';' && par == 0) break;
                    semi++;
                }
                size_t vl = (size_t)(semi - vp);
                aw_trim_slice(&vp, &vl);
                if (nl >= 3 && np[0] == '-' && np[1] == '-' && vl > 0) {
                    aw_css_set_var(tab, np, nl, vp, vl);
                }
                dp = (semi < de) ? semi + 1 : de;
            }
        }
        p = cb;
    }
}

void aw_css_parse_sheet_with_vw(aw_tab_t *tab, const char *css, size_t len, int viewport_w) {
    if (!tab || !css || len == 0) return;
    size_t clen = 0;
    char *clean = aw_strip_css_comments(css, len, &clen);
    if (!clean) return;
    aw_css_prescan_vars(tab, clean, clean + clen);
    aw_css_parse_clean(NULL, tab, clean, clean + clen, viewport_w, 0);
    free(clean);
}

void aw_css_parse_sheet(aw_app_t *app, aw_tab_t *tab, const char *css, size_t len) {
    int vw = (app && app->win_w > 0) ? app->win_w : AW_DEFAULT_W;
    if (!tab || !css || len == 0) return;
    size_t clen = 0;
    char *clean = aw_strip_css_comments(css, len, &clen);
    if (!clean) return;
    aw_css_prescan_vars(tab, clean, clean + clen);
    aw_css_parse_clean(app, tab, clean, clean + clen, vw, 0);
    free(clean);
}

/* ==================== Tag Classification Helpers ==================== */
static bool aw_is_block_tag(const char *t) {
    static const char *const k_blocks[] = {
        "html", "body", "main", "header", "footer", "nav", "section", "article", "aside",
        "div", "p", "h1", "h2", "h3", "h4", "h5", "h6", "ul", "ol", "li", "dl", "dt", "dd",
        "blockquote", "pre", "form", "table", "thead", "tbody", "tfoot", "tr", "hr",
        "center", "figure", "figcaption", "fieldset", "details", "summary", "address", "hgroup",
        NULL
    };
    for (int i = 0; k_blocks[i]; i++) {
        if (strcasecmp(t, k_blocks[i]) == 0) return true;
    }
    return false;
}

static bool aw_is_skip_tag(const char *t) {
    return strcasecmp(t, "head") == 0 || strcasecmp(t, "script") == 0 ||
           strcasecmp(t, "style") == 0 || strcasecmp(t, "title") == 0 ||
           strcasecmp(t, "meta") == 0 || strcasecmp(t, "link") == 0 ||
           strcasecmp(t, "noscript") == 0 || strcasecmp(t, "template") == 0;
}

static bool aw_is_spacer_img(const aw_dom_node_t *n) {
    if (!n || !n->src || !n->src[0]) return true;
    /* ALLOW data:image/ URIs (inline base64 PNG/GIF/WebP/SVG icons & logos!) */
    if (strncasecmp(n->src, "data:", 5) == 0) {
        return strncasecmp(n->src, "data:image/", 11) != 0;
    }
    if (strcasestr(n->src, "spacer.gif") || strcasestr(n->src, "pixel.gif") ||
        strcasestr(n->src, "1x1") || strcasestr(n->src, "cleardot") ||
        strcasestr(n->src, "blank.gif") || strcasestr(n->src, "transparent.png")) {
        return true;
    }
    if (n->width_attr && n->height_attr && atoi(n->width_attr) == 1 && atoi(n->height_attr) == 1) {
        return true;
    }
    return false;
}

/* ==================== Lexbor HTML5 Parser + Deferred Parallel CSS ==================== */
#define AW_MAX_STYLESHEETS 24

typedef struct aw_sheet_ref {
    bool  is_inline;
    char *data; /* inline CSS copy OR resolved external URL */
    size_t len;
} aw_sheet_ref_t;

typedef struct aw_parse_ctx {
    aw_app_t      *app;
    aw_tab_t      *tab;
    const char    *raw_html;
    size_t         raw_len;
    size_t         svg_cursor;
    int16_t       *last_child;
    int            node_cap;
    int            cur_form_node;
    char           cur_form_action[AW_MAX_URL];
    char           cur_form_method[8];
    aw_sheet_ref_t sheets[AW_MAX_STYLESHEETS];
    int            sheet_count;
} aw_parse_ctx_t;

static uint32_t aw_parse_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static bool aw_is_ws_drop_parent(const char *tag) {
    if (!tag || !tag[0]) return true;
    static const char *const k_drop[] = {
        "document", "html", "head", "table", "thead", "tbody", "tfoot",
        "tr", "colgroup", "ul", "ol", "dl", "select", "optgroup", "menu", NULL
    };
    for (int i = 0; k_drop[i]; i++) {
        if (strcasecmp(tag, k_drop[i]) == 0) return true;
    }
    return false;
}

static bool aw_lxb_sibling_is_block(lxb_dom_node_t *nd) {
    if (!nd || nd->type != LXB_DOM_NODE_TYPE_ELEMENT) return false;
    size_t nl = 0;
    const lxb_char_t *nm = lxb_dom_element_local_name(lxb_dom_interface_element(nd), &nl);
    if (!nm || nl == 0 || nl >= 24) return false;
    char t[24];
    memcpy(t, nm, nl);
    t[nl] = 0;
    return aw_is_block_tag(t) || strcasecmp(t, "td") == 0 || strcasecmp(t, "th") == 0;
}

static int aw_add_dom_node_opt(aw_app_t *app, aw_tab_t *tab, int parent, bool is_text,
                               const char *tag, int16_t *last_child, int lc_cap) {
    if (!aw_ensure_nodes(app, tab)) return -1;
    int idx = tab->node_count++;
    aw_dom_node_t *n = &tab->nodes[idx];
    memset(n, 0, sizeof(*n));
    n->id_num = (int16_t)idx;
    n->parent = (int16_t)parent;
    n->first_child = -1;
    n->next_sibling = -1;
    n->is_text = is_text ? 1U : 0U;
    n->tag = aw_arena_strdup(&tab->doc_arena, tag ? tag : "");
    n->tag_hash = (!is_text && n->tag) ? aw_hash_ci(n->tag) : 0U;
    n->comp.opacity = 255;
    if (parent >= 0) {
        aw_dom_node_t *p = &tab->nodes[parent];
        if (p->first_child < 0) {
            p->first_child = (int16_t)idx;
        } else if (last_child && parent < lc_cap && last_child[parent] >= 0) {
            tab->nodes[last_child[parent]].next_sibling = (int16_t)idx;
        } else {
            int s = p->first_child;
            while (tab->nodes[s].next_sibling >= 0) s = tab->nodes[s].next_sibling;
            tab->nodes[s].next_sibling = (int16_t)idx;
        }
        if (last_child && parent < lc_cap) last_child[parent] = (int16_t)idx;
    }
    return idx;
}

static int aw_add_dom_node(aw_app_t *app, aw_tab_t *tab, int parent, bool is_text, const char *tag) {
    return aw_add_dom_node_opt(app, tab, parent, is_text, tag, NULL, 0);
}

static int aw_register_form_field(aw_parse_ctx_t *pc, int node_idx, const char *tag,
                                  const char *name, const char *val, const char *itype) {
    aw_tab_t *tab = pc->tab;
    if (!tab->forms) {
        tab->forms = (aw_form_field_t *)calloc(AW_MAX_FORM_FIELDS, sizeof(aw_form_field_t));
        if (!tab->forms) return -1;
    }
    if (tab->form_count >= AW_MAX_FORM_FIELDS) return -1;
    int fi = tab->form_count++;
    aw_form_field_t *ff = &tab->forms[fi];
    memset(ff, 0, sizeof(*ff));
    ff->form_node = (int16_t)pc->cur_form_node;
    ff->field_node = (int16_t)node_idx;
    snprintf(ff->action, sizeof(ff->action), "%s", pc->cur_form_action);
    snprintf(ff->method, sizeof(ff->method), "%s", pc->cur_form_method[0] ? pc->cur_form_method : "GET");
    snprintf(ff->name, sizeof(ff->name), "%s", name ? name : "");
    snprintf(ff->value, sizeof(ff->value), "%s", val ? val : "");
    snprintf(ff->input_type, sizeof(ff->input_type), "%s", itype && itype[0] ? itype : "text");
    if (strcasecmp(tag, "button") == 0 ||
        strcasecmp(ff->input_type, "submit") == 0 ||
        strcasecmp(ff->input_type, "button") == 0) {
        ff->is_submit = true;
    }
    if (strcasecmp(ff->input_type, "password") == 0) ff->is_password = true;
    return fi;
}

static void aw_walk_lexbor(aw_parse_ctx_t *pc, lxb_dom_node_t *ln, int parent) {
    aw_app_t *app = pc->app;
    aw_tab_t *tab = pc->tab;
    for (lxb_dom_node_t *ch = ln->first_child; ch; ch = ch->next) {
        if (tab->node_count >= pc->node_cap) return;
        if (ch->type == LXB_DOM_NODE_TYPE_TEXT) {
            lxb_dom_character_data_t *cd = lxb_dom_interface_character_data(ch);
            const lxb_char_t *t = cd ? cd->data.data : NULL;
            size_t tlen = cd ? cd->data.length : 0;
            if (t && tlen > 0) {
                const char *ptag = (parent >= 0 && tab->nodes[parent].tag) ? tab->nodes[parent].tag : "";
                if (strcasecmp(ptag, "style") == 0) continue;
                bool in_pre = (strcasecmp(ptag, "pre") == 0 || strcasecmp(ptag, "script") == 0);
                if (!in_pre) {
                    bool all_ws = true;
                    for (size_t k = 0; k < tlen; k++) {
                        if (!isspace((unsigned char)t[k])) { all_ws = false; break; }
                    }
                    if (all_ws) {
                        if (!ch->prev || !ch->next || aw_is_ws_drop_parent(ptag) ||
                            aw_lxb_sibling_is_block(ch->prev) || aw_lxb_sibling_is_block(ch->next)) {
                            continue;
                        }
                        int idx = aw_add_dom_node_opt(app, tab, parent, true, "#text", pc->last_child, pc->node_cap);
                        if (idx >= 0) {
                            tab->nodes[idx].text = aw_arena_strdup_n(&tab->doc_arena, " ", 1);
                            tab->nodes[idx].text_len = 1;
                        }
                        continue;
                    }
                }
                int idx = aw_add_dom_node_opt(app, tab, parent, true, "#text", pc->last_child, pc->node_cap);
                if (idx >= 0) {
                    tab->nodes[idx].text = aw_arena_strdup_n(&tab->doc_arena, (const char *)t, tlen);
                    tab->nodes[idx].text_len = (uint32_t)tlen;
                }
            }
        } else if (ch->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            lxb_dom_element_t *el = lxb_dom_interface_element(ch);
            size_t nlen = 0;
            const lxb_char_t *nm = lxb_dom_element_local_name(el, &nlen);
            char tag[24] = "";
            if (nm && nlen > 0) {
                size_t k = nlen < sizeof(tag) - 1 ? nlen : sizeof(tag) - 1;
                memcpy(tag, nm, k);
                tag[k] = 0;
            }
            if (strcasecmp(tag, "meta") == 0 || strcasecmp(tag, "noscript") == 0) continue;

            int idx = aw_add_dom_node_opt(app, tab, parent, false, tag, pc->last_child, pc->node_cap);
            if (idx < 0) return;
            aw_dom_node_t *dn = &tab->nodes[idx];

            const char *rel_ptr = NULL; size_t rel_len = 0;
            const char *meth_ptr = NULL; size_t meth_len = 0;
            const char *btext_ptr = NULL; size_t btext_len = 0;
            const char *blink_ptr = NULL; size_t blink_len = 0;
            bool is_body = (strcasecmp(tag, "body") == 0);
            bool is_link = (strcasecmp(tag, "link") == 0);
            bool is_form = (strcasecmp(tag, "form") == 0);

            /* Single-pass attribute iteration (replaces 19 linear scans per node!) */
            for (lxb_dom_attr_t *a = lxb_dom_element_first_attribute(el); a; a = lxb_dom_element_next_attribute(a)) {
                size_t al = 0, vl = 0;
                const lxb_char_t *an = lxb_dom_attr_local_name(a, &al);
                const lxb_char_t *av = lxb_dom_attr_value(a, &vl);
                if (!an || al == 0) continue;
                const char *ns = (const char *)an;
                if (al == 8 && strncasecmp(ns, "disabled", 8) == 0) { dn->bool_attrs |= AW_ATTR_DISABLED; continue; }
                if (al == 7 && strncasecmp(ns, "checked", 7) == 0)  { dn->bool_attrs |= AW_ATTR_CHECKED; continue; }
                if (al == 8 && strncasecmp(ns, "selected", 8) == 0) { dn->bool_attrs |= AW_ATTR_SELECTED; continue; }
                if (al == 8 && strncasecmp(ns, "readonly", 8) == 0) { dn->bool_attrs |= AW_ATTR_READONLY; continue; }
                if (al == 8 && strncasecmp(ns, "required", 8) == 0) { dn->bool_attrs |= AW_ATTR_REQUIRED; continue; }
                if (!av || vl == 0) continue;
                if (vl > 4096U) vl = 4096U;
                const char *vs = (const char *)av;
                switch (al) {
                    case 2:
                        if (strncasecmp(ns, "id", 2) == 0) {
                            dn->id_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                            dn->id_hash = dn->id_attr ? aw_hash_cs(dn->id_attr) : 0U;
                        }
                        break;
                    case 3:
                        if (strncasecmp(ns, "src", 3) == 0) dn->src = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "alt", 3) == 0) dn->alt = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "dir", 3) == 0) dn->dir_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (is_link && strncasecmp(ns, "rel", 3) == 0) { rel_ptr = vs; rel_len = vl; }
                        break;
                    case 4:
                        if (strncasecmp(ns, "href", 4) == 0) dn->href = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "type", 4) == 0) dn->script_type = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "name", 4) == 0) dn->name_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "size", 4) == 0) dn->size_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "role", 4) == 0) dn->role_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "lang", 4) == 0) dn->lang_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (is_body && strncasecmp(ns, "text", 4) == 0) { btext_ptr = vs; btext_len = vl; }
                        else if (is_body && strncasecmp(ns, "link", 4) == 0) { blink_ptr = vs; blink_len = vl; }
                        break;
                    case 5:
                        if (strncasecmp(ns, "class", 5) == 0) dn->class_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "style", 5) == 0) dn->style_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "color", 5) == 0) dn->color_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "align", 5) == 0) dn->align_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "width", 5) == 0) dn->width_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "value", 5) == 0) dn->value_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "title", 5) == 0) dn->title_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        break;
                    case 6:
                        if (strncasecmp(ns, "height", 6) == 0) dn->height_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "action", 6) == 0) dn->action_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "poster", 6) == 0) dn->value_attr = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "srcset", 6) == 0 && !dn->src) {
                            size_t ul = 0;
                            while (ul < vl && vs[ul] != ' ' && vs[ul] != ',') ul++;
                            if (ul > 0) dn->src = aw_arena_strdup_n(&tab->doc_arena, vs, ul);
                        }
                        else if (is_form && strncasecmp(ns, "method", 6) == 0) { meth_ptr = vs; meth_len = vl; }
                        break;
                    case 7:
                        if (strncasecmp(ns, "bgcolor", 7) == 0) dn->bgcolor = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        else if (strncasecmp(ns, "colspan", 7) == 0) {
                            char cb[16];
                            size_t ck = vl < 15 ? vl : 15;
                            memcpy(cb, vs, ck); cb[ck] = 0;
                            int cv = atoi(cb);
                            dn->colspan = (cv > 1 && cv <= 32) ? (uint8_t)cv : 1U;
                        }
                        break;
                    case 11:
                        if (strncasecmp(ns, "placeholder", 11) == 0) {
                            dn->placeholder = aw_arena_strdup_n(&tab->doc_arena, vs, vl);
                        }
                        break;
                    default: break;
                }
            }

            if (is_body) {
                bool ok = false;
                if (dn->bgcolor) {
                    uint32_t c = aw_parse_color(dn->bgcolor, &ok);
                    if (ok && (c >> 24) != 0) tab->page_bg = c;
                }
                if (btext_ptr && btext_len > 0 && btext_len < 48) {
                    char tb[48]; memcpy(tb, btext_ptr, btext_len); tb[btext_len] = 0;
                    uint32_t c = aw_parse_color(tb, &ok);
                    if (ok) tab->page_fg = c;
                } else if (!aw_color_is_light(tab->page_bg)) {
                    tab->page_fg = 0xFFE8EEF6U;
                }
                if (blink_ptr && blink_len > 0 && blink_len < 48) {
                    char lb[48]; memcpy(lb, blink_ptr, blink_len); lb[blink_len] = 0;
                    uint32_t c = aw_parse_color(lb, &ok);
                    if (ok) tab->page_link = c;
                } else if (!aw_color_is_light(tab->page_bg)) {
                    tab->page_link = 0xFF63B3EDU;
                }
            } else if (strcasecmp(tag, "title") == 0) {
                size_t tl = 0;
                const lxb_char_t *tv = lxb_dom_node_text_content(ch, &tl);
                if (tv && tl > 0) {
                    size_t k = tl < sizeof(tab->title) - 1 ? tl : sizeof(tab->title) - 1;
                    memcpy(tab->title, tv, k);
                    tab->title[k] = 0;
                    aw_trim_inplace(tab->title);
                }
            } else if (strcasecmp(tag, "style") == 0) {
                size_t sl = 0;
                const lxb_char_t *sv = lxb_dom_node_text_content(ch, &sl);
                if (sv && sl > 0 && pc->sheet_count < AW_MAX_STYLESHEETS) {
                    char *cp = (char *)malloc(sl + 1U);
                    if (cp) {
                        memcpy(cp, sv, sl); cp[sl] = 0;
                        pc->sheets[pc->sheet_count].is_inline = true;
                        pc->sheets[pc->sheet_count].data = cp;
                        pc->sheets[pc->sheet_count].len = sl;
                        pc->sheet_count++;
                    }
                }
                continue;
            } else if (is_link && dn->href && dn->href[0]) {
                if (rel_ptr && rel_len == 10 && strncasecmp(rel_ptr, "stylesheet", 10) == 0 &&
                    pc->sheet_count < AW_MAX_STYLESHEETS) {
                    char full[AW_MAX_URL];
                    aw_resolve_url(tab->url, dn->href, full, sizeof(full));
                    pc->sheets[pc->sheet_count].is_inline = false;
                    pc->sheets[pc->sheet_count].data = strdup(full);
                    pc->sheets[pc->sheet_count].len = strlen(full);
                    pc->sheet_count++;
                }
                continue;
            } else if (is_form) {
                int saved_fn = pc->cur_form_node;
                char saved_act[AW_MAX_URL], saved_meth[8];
                snprintf(saved_act, sizeof(saved_act), "%s", pc->cur_form_action);
                snprintf(saved_meth, sizeof(saved_meth), "%s", pc->cur_form_method);
                pc->cur_form_node = idx;
                snprintf(pc->cur_form_action, sizeof(pc->cur_form_action), "%s", dn->action_attr ? dn->action_attr : "");
                strcpy(pc->cur_form_method, (meth_ptr && meth_len == 4 && strncasecmp(meth_ptr, "POST", 4) == 0) ? "POST" : "GET");
                aw_walk_lexbor(pc, ch, idx);
                pc->cur_form_node = saved_fn;
                snprintf(pc->cur_form_action, sizeof(pc->cur_form_action), "%s", saved_act);
                snprintf(pc->cur_form_method, sizeof(pc->cur_form_method), "%s", saved_meth);
                continue;
            } else if (strcasecmp(tag, "input") == 0 || strcasecmp(tag, "button") == 0) {
                aw_register_form_field(pc, idx, tag, dn->name_attr, dn->value_attr, dn->script_type);
            } else if (strcasecmp(tag, "textarea") == 0) {
                int fi = aw_register_form_field(pc, idx, tag, dn->name_attr, dn->value_attr, "textarea");
                aw_walk_lexbor(pc, ch, idx);
                if (fi >= 0 && tab->forms && !tab->forms[fi].value[0]) {
                    aw_dom_get_text(tab, idx, tab->forms[fi].value, sizeof(tab->forms[fi].value));
                }
                continue;
            } else if (strcasecmp(tag, "select") == 0) {
                int fi = aw_register_form_field(pc, idx, tag, dn->name_attr, "", "select");
                aw_walk_lexbor(pc, ch, idx);
                if (fi >= 0 && tab->forms) {
                    bool found_sel = false;
                    char first_val[192] = "";
                    for (lxb_dom_node_t *opt = ch->first_child; opt; opt = opt->next) {
                        if (opt->type != LXB_DOM_NODE_TYPE_ELEMENT) continue;
                        lxb_dom_element_t *oel = lxb_dom_interface_element(opt);
                        size_t onl = 0;
                        const lxb_char_t *onm = lxb_dom_element_local_name(oel, &onl);
                        if (!onm || onl != 6 || strncasecmp((const char *)onm, "option", 6) != 0) continue;
                        size_t ovl = 0, osl = 0, otl = 0;
                        const lxb_char_t *ov = lxb_dom_element_get_attribute(oel, (const lxb_char_t *)"value", 5, &ovl);
                        const lxb_char_t *os = lxb_dom_element_get_attribute(oel, (const lxb_char_t *)"selected", 8, &osl);
                        char val_buf[192] = "";
                        if (ov && ovl > 0) {
                            size_t cpy = ovl < sizeof(val_buf) - 1 ? ovl : sizeof(val_buf) - 1;
                            memcpy(val_buf, ov, cpy); val_buf[cpy] = 0;
                        } else {
                            const lxb_char_t *ot = lxb_dom_node_text_content(opt, &otl);
                            if (ot && otl > 0) {
                                size_t cpy = otl < sizeof(val_buf) - 1 ? otl : sizeof(val_buf) - 1;
                                memcpy(val_buf, ot, cpy); val_buf[cpy] = 0;
                            }
                        }
                        if (!first_val[0] && val_buf[0]) snprintf(first_val, sizeof(first_val), "%s", val_buf);
                        if (os != NULL) {
                            snprintf(tab->forms[fi].value, sizeof(tab->forms[fi].value), "%s", val_buf);
                            found_sel = true;
                            break;
                        }
                    }
                    if (!found_sel && first_val[0]) snprintf(tab->forms[fi].value, sizeof(tab->forms[fi].value), "%s", first_val);
                }
                continue;
            } else if (strcasecmp(tag, "svg") == 0) {
                if (pc->raw_html && pc->svg_cursor < pc->raw_len) {
                    const char *sp = strcasestr(pc->raw_html + pc->svg_cursor, "<svg");
                    const char *ep = sp ? strcasestr(sp, "</svg>") : NULL;
                    if (sp && ep) {
                        size_t sl = (size_t)((ep + 6) - sp);
                        if (sl <= 24576U) {
                            tab->nodes[idx].text = aw_arena_strdup_n(&tab->doc_arena, sp, sl);
                            tab->nodes[idx].text_len = (uint32_t)sl;
                        }
                        pc->svg_cursor = (size_t)((ep + 6) - pc->raw_html);
                    }
                }
                continue;
            }
            aw_walk_lexbor(pc, ch, idx);
        }
    }
}

int aw_dom_parse_html_cs(aw_app_t *app, aw_tab_t *tab, const char *html, size_t len, const char *content_type) {
    aw_tab_clear_doc(tab);
    snprintf(tab->title, sizeof(tab->title), "AmigaWeb");

    uint32_t t0 = aw_parse_now_ms();
    char *conv = NULL;
    const char *src = html ? html : "";
    size_t slen = len;
    if (content_type && (strcasestr(content_type, "iso-8859") ||
                         strcasestr(content_type, "latin1") ||
                         strcasestr(content_type, "windows-1252"))) {
        size_t cl = 0;
        conv = aw_latin1_to_utf8(src, slen, &cl);
        if (conv) { src = conv; slen = cl; }
    }

    lxb_html_document_t *doc = lxb_html_document_create();
    if (!doc) { free(conv); return -1; }
    lxb_status_t st = lxb_html_document_parse(doc, (const lxb_char_t *)src, slen);
    if (st != LXB_STATUS_OK) {
        lxb_html_document_destroy(doc);
        free(conv);
        return -1;
    }
    uint32_t t1 = aw_parse_now_ms();

    int node_cap = aw_cap_nodes(app);
    int16_t *last_child = (int16_t *)malloc((size_t)node_cap * sizeof(int16_t));
    if (last_child) {
        for (int i = 0; i < node_cap; i++) last_child[i] = -1;
    }
    int root = aw_add_dom_node_opt(app, tab, -1, false, "document", last_child, node_cap);
    aw_parse_ctx_t pc;
    memset(&pc, 0, sizeof(pc));
    pc.app = app;
    pc.tab = tab;
    pc.raw_html = src;
    pc.raw_len = slen;
    pc.last_child = last_child;
    pc.node_cap = node_cap;
    pc.cur_form_node = -1;
    aw_walk_lexbor(&pc, lxb_dom_interface_node(doc), root);
    free(last_child);
    lxb_html_document_destroy(doc);
    free(conv);
    uint32_t t2 = aw_parse_now_ms();

    /* Parallel prefetch of cross-origin external <link rel="stylesheet"> CSS URLs */
    const char *ext_urls[AW_MAX_STYLESHEETS];
    int ext_cnt = 0;
    for (int i = 0; i < pc.sheet_count; i++) {
        if (!pc.sheets[i].is_inline && pc.sheets[i].data) {
            ext_urls[ext_cnt++] = pc.sheets[i].data;
        }
    }
    if (app && ext_cnt > 0) {
        aw_net_prefetch_batch(app, ext_urls, ext_cnt);
    }
    /* Parse stylesheets in exact document order */
    for (int i = 0; i < pc.sheet_count; i++) {
        if (pc.sheets[i].is_inline) {
            aw_css_parse_sheet(app, tab, pc.sheets[i].data, pc.sheets[i].len);
        } else if (app && pc.sheets[i].data) {
            aw_net_resp_t resp;
            if (aw_net_fetch_sub(app, pc.sheets[i].data, &resp) == 0 && resp.body) {
                aw_css_parse_sheet(app, tab, (const char *)resp.body, resp.body_len);
            }
            aw_net_resp_free(&resp);
        }
        free(pc.sheets[i].data);
    }
    uint32_t t3 = aw_parse_now_ms();
    if (app && app->perf_stats) {
        fprintf(stderr, "[AMIGAWEB-PARSE] lxb_ms=%u walk_ms=%u css_ms=%u sheets=%d\n",
                (unsigned)(t1 - t0), (unsigned)(t2 - t1), (unsigned)(t3 - t2), pc.sheet_count);
        fflush(stderr);
    }
    return 0;
}

int aw_dom_parse_html(aw_app_t *app, aw_tab_t *tab, const char *html, size_t len) {
    return aw_dom_parse_html_cs(app, tab, html, len, NULL);
}

/* ==================== DOM Query / Text Helpers ==================== */
static bool aw_class_contains_tok(const char *class_attr, const char *tok, size_t tlen) {
    if (!class_attr || !tok || tlen == 0) return false;
    const char *p = class_attr;
    while (*p) {
        while (isspace((unsigned char)*p)) p++;
        const char *st = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        size_t l = (size_t)(p - st);
        if (l == tlen && strncmp(st, tok, tlen) == 0) return true;
    }
    return false;
}

static bool aw_class_contains(const char *class_attr, const char *tok) {
    return tok ? aw_class_contains_tok(class_attr, tok, strlen(tok)) : false;
}

static const char *aw_node_attr_by_name(const aw_dom_node_t *n, const char *name) {
    if (!n || !name) return NULL;
    if (strcasecmp(name, "id") == 0) return n->id_attr;
    if (strcasecmp(name, "class") == 0) return n->class_attr;
    if (strcasecmp(name, "href") == 0) return n->href;
    if (strcasecmp(name, "src") == 0) return n->src;
    if (strcasecmp(name, "alt") == 0) return n->alt;
    if (strcasecmp(name, "type") == 0) return n->script_type;
    if (strcasecmp(name, "name") == 0) return n->name_attr;
    if (strcasecmp(name, "value") == 0) return n->value_attr;
    if (strcasecmp(name, "align") == 0) return n->align_attr;
    if (strcasecmp(name, "style") == 0) return n->style_attr;
    if (strcasecmp(name, "placeholder") == 0) return n->placeholder;
    if (strcasecmp(name, "role") == 0) return n->role_attr;
    if (strcasecmp(name, "title") == 0) return n->title_attr;
    if (strcasecmp(name, "dir") == 0) return n->dir_attr;
    if (strcasecmp(name, "lang") == 0) return n->lang_attr;
    if (strcasecmp(name, "disabled") == 0) return (n->bool_attrs & AW_ATTR_DISABLED) ? "" : NULL;
    if (strcasecmp(name, "checked") == 0)  return (n->bool_attrs & AW_ATTR_CHECKED) ? "" : NULL;
    if (strcasecmp(name, "selected") == 0) return (n->bool_attrs & AW_ATTR_SELECTED) ? "" : NULL;
    if (strcasecmp(name, "readonly") == 0) return (n->bool_attrs & AW_ATTR_READONLY) ? "" : NULL;
    if (strcasecmp(name, "required") == 0) return (n->bool_attrs & AW_ATTR_REQUIRED) ? "" : NULL;
    return NULL;
}

static bool aw_match_attr_op(const char *av, const char *want, uint8_t op, bool ci) {
    if (!av) return false;
    if (op == AW_ATTROP_EXISTS || !want) return true;
    size_t al = strlen(av), wl = strlen(want);
    if (op == AW_ATTROP_EQ) {
        return ci ? (strcasecmp(av, want) == 0) : (strcmp(av, want) == 0);
    }
    if (op == AW_ATTROP_PREFIX) {
        if (al < wl) return false;
        return ci ? (strncasecmp(av, want, wl) == 0) : (strncmp(av, want, wl) == 0);
    }
    if (op == AW_ATTROP_SUFFIX) {
        if (al < wl) return false;
        return ci ? (strcasecmp(av + al - wl, want) == 0) : (strcmp(av + al - wl, want) == 0);
    }
    if (op == AW_ATTROP_SUBSTR) {
        return ci ? (strcasestr(av, want) != NULL) : (strstr(av, want) != NULL);
    }
    if (op == AW_ATTROP_WORD) {
        const char *p = av;
        while (*p) {
            while (isspace((unsigned char)*p)) p++;
            const char *st = p;
            while (*p && !isspace((unsigned char)*p)) p++;
            size_t tl = (size_t)(p - st);
            if (tl == wl && (ci ? (strncasecmp(st, want, wl) == 0) : (strncmp(st, want, wl) == 0))) return true;
        }
        return false;
    }
    if (op == AW_ATTROP_DASH) {
        if (al == wl) return ci ? (strcasecmp(av, want) == 0) : (strcmp(av, want) == 0);
        if (al > wl && av[wl] == '-') return ci ? (strncasecmp(av, want, wl) == 0) : (strncmp(av, want, wl) == 0);
        return false;
    }
    return false;
}

static bool aw_match_nth(int pos1, int8_t a, int8_t b) {
    if (a == 0) return pos1 == b;
    int diff = pos1 - b;
    if (a > 0) return diff >= 0 && (diff % a) == 0;
    return diff <= 0 && (diff % (-a)) == 0;
}

static bool aw_part_matches_node(const aw_tab_t *tab, int node_idx, const aw_sel_part_t *part) {
    const aw_dom_node_t *n = &tab->nodes[node_idx];
    if (n->is_text) return false;
    if (part->tag) {
        if (n->tag_hash != part->tag_hash || !n->tag || strcasecmp(n->tag, part->tag) != 0) return false;
    }
    if (part->id) {
        if (n->id_hash != part->id_hash || !n->id_attr || strcmp(n->id_attr, part->id) != 0) return false;
    }
    if (part->cls1 && !aw_class_contains(n->class_attr, part->cls1)) return false;
    if (part->cls2 && !aw_class_contains(n->class_attr, part->cls2)) return false;
    if (part->attr_name) {
        const char *av = aw_node_attr_by_name(n, part->attr_name);
        if (!aw_match_attr_op(av, part->attr_val, part->attr_op, part->attr_ci != 0)) return false;
    }
    if (part->pseudo == AW_PSEUDO_ROOT) {
        if (!n->tag || strcasecmp(n->tag, "html") != 0) return false;
    } else if (part->pseudo == AW_PSEUDO_FIRST_CHILD) {
        int p = n->parent;
        if (p < 0) return false;
        int c = tab->nodes[p].first_child;
        while (c >= 0 && tab->nodes[c].is_text) c = tab->nodes[c].next_sibling;
        if (c != node_idx) return false;
    } else if (part->pseudo == AW_PSEUDO_LAST_CHILD) {
        int c = n->next_sibling;
        while (c >= 0 && tab->nodes[c].is_text) c = tab->nodes[c].next_sibling;
        if (c >= 0) return false;
    } else if (part->pseudo == AW_PSEUDO_ONLY_CHILD) {
        int p = n->parent;
        if (p < 0) return false;
        int cnt = 0;
        for (int c = tab->nodes[p].first_child; c >= 0; c = tab->nodes[c].next_sibling) {
            if (!tab->nodes[c].is_text && ++cnt > 1) return false;
        }
        if (cnt != 1) return false;
    } else if (part->pseudo == AW_PSEUDO_EMPTY) {
        for (int c = n->first_child; c >= 0; c = tab->nodes[c].next_sibling) {
            if (!tab->nodes[c].is_text) return false;
            if (tab->nodes[c].text_len > 0) return false;
        }
    } else if (part->pseudo == AW_PSEUDO_NTH_CHILD || part->pseudo == AW_PSEUDO_NTH_LAST) {
        int p = n->parent;
        if (p < 0) return false;
        int idx1 = 0, total = 0;
        for (int c = tab->nodes[p].first_child; c >= 0; c = tab->nodes[c].next_sibling) {
            if (tab->nodes[c].is_text) continue;
            total++;
            if (c == node_idx) idx1 = total;
        }
        int pos = (part->pseudo == AW_PSEUDO_NTH_CHILD) ? idx1 : (total - idx1 + 1);
        if (!aw_match_nth(pos, part->nth_a, part->nth_b)) return false;
    } else if (part->pseudo == AW_PSEUDO_NOT_TAG && part->not_val) {
        if (n->tag && strcasecmp(n->tag, part->not_val) == 0) return false;
    } else if (part->pseudo == AW_PSEUDO_NOT_CLS && part->not_val) {
        if (aw_class_contains(n->class_attr, part->not_val)) return false;
    } else if (part->pseudo == AW_PSEUDO_NOT_ID && part->not_val) {
        if (n->id_attr && strcmp(n->id_attr, part->not_val) == 0) return false;
    }
    return true;
}

static int aw_prev_elem_sibling(const aw_tab_t *tab, int node_idx) {
    int p = tab->nodes[node_idx].parent;
    if (p < 0) return -1;
    int prev = -1;
    for (int c = tab->nodes[p].first_child; c >= 0; c = tab->nodes[c].next_sibling) {
        if (c == node_idx) return prev;
        if (!tab->nodes[c].is_text) prev = c;
    }
    return -1;
}

static bool aw_rule_matches_node(const aw_tab_t *tab, int node_idx, const aw_css_rule_t *r) {
    if (!tab || !r || r->part_count == 0 || node_idx < 0 || node_idx >= tab->node_count) return false;
    int pi = r->part_count - 1;
    if (!aw_part_matches_node(tab, node_idx, &r->parts[pi])) return false;
    int cur = node_idx;
    while (pi > 0) {
        pi--;
        uint8_t comb = r->parts[pi].combinator;
        if (comb == AW_COMB_CHILD) {
            cur = tab->nodes[cur].parent;
            if (cur < 0 || !aw_part_matches_node(tab, cur, &r->parts[pi])) return false;
        } else if (comb == AW_COMB_ADJ_SIBLING) {
            cur = aw_prev_elem_sibling(tab, cur);
            if (cur < 0 || !aw_part_matches_node(tab, cur, &r->parts[pi])) return false;
        } else if (comb == AW_COMB_GEN_SIBLING) {
            bool found = false;
            int prev = aw_prev_elem_sibling(tab, cur);
            while (prev >= 0) {
                if (aw_part_matches_node(tab, prev, &r->parts[pi])) {
                    cur = prev;
                    found = true;
                    break;
                }
                prev = aw_prev_elem_sibling(tab, prev);
            }
            if (!found) return false;
        } else {
            cur = tab->nodes[cur].parent;
            bool found = false;
            while (cur >= 0) {
                if (aw_part_matches_node(tab, cur, &r->parts[pi])) {
                    found = true;
                    break;
                }
                cur = tab->nodes[cur].parent;
            }
            if (!found) return false;
        }
    }
    return true;
}

int aw_dom_find_by_id(aw_tab_t *tab, const char *id) {
    if (!tab || !id || !id[0]) return -1;
    uint32_t h = aw_hash_cs(id);
    for (int i = 0; i < tab->node_count; i++) {
        if (!tab->nodes[i].is_text && tab->nodes[i].id_hash == h &&
            tab->nodes[i].id_attr && strcmp(tab->nodes[i].id_attr, id) == 0) return i;
    }
    return -1;
}

int aw_dom_find_all_selector(aw_tab_t *tab, const char *sel, int *out_indices, int max_out) {
    if (!tab || !sel || !sel[0] || max_out <= 0) return 0;
    aw_css_rule_t tmp;
    if (!aw_parse_selector_chain(tab, sel, strlen(sel), &tmp, false)) return 0;
    int found = 0;
    for (int i = 0; i < tab->node_count && found < max_out; i++) {
        if (!tab->nodes[i].is_text && aw_rule_matches_node(tab, i, &tmp)) {
            if (out_indices) out_indices[found] = i;
            found++;
        }
    }
    aw_free_temp_rule(&tmp);
    return found;
}

int aw_dom_find_selector(aw_tab_t *tab, const char *sel) {
    int idx = -1;
    return aw_dom_find_all_selector(tab, sel, &idx, 1) > 0 ? idx : -1;
}

void aw_dom_set_text(aw_tab_t *tab, int node_idx, const char *text) {
    if (!tab || node_idx < 0 || node_idx >= tab->node_count) return;
    const char *s = text ? text : "";
    size_t sl = strlen(s);
    aw_dom_node_t *n = &tab->nodes[node_idx];
    if (n->is_text) {
        n->text = aw_arena_strdup_n(&tab->doc_arena, s, sl);
        n->text_len = (uint32_t)sl;
        return;
    }
    if (n->first_child >= 0 && tab->nodes[n->first_child].is_text) {
        aw_dom_node_t *c = &tab->nodes[n->first_child];
        c->text = aw_arena_strdup_n(&tab->doc_arena, s, sl);
        c->text_len = (uint32_t)sl;
        c->next_sibling = -1;
    } else {
        int c = aw_add_dom_node(NULL, tab, node_idx, true, "#text");
        if (c >= 0) {
            tab->nodes[c].text = aw_arena_strdup_n(&tab->doc_arena, s, sl);
            tab->nodes[c].text_len = (uint32_t)sl;
            tab->nodes[node_idx].first_child = (int16_t)c;
        }
    }
}

static void aw_dom_get_text_rec(aw_tab_t *tab, int node_idx, char *out, size_t *pos, size_t cap) {
    if (node_idx < 0 || node_idx >= tab->node_count || *pos + 1U >= cap) return;
    aw_dom_node_t *n = &tab->nodes[node_idx];
    if (!n->is_text && n->tag &&
        (strcasecmp(n->tag, "script") == 0 || strcasecmp(n->tag, "style") == 0)) {
        return;
    }
    if (n->is_text && n->text) {
        size_t avail = cap - 1U - *pos;
        size_t tl = n->text_len ? (size_t)n->text_len : strlen(n->text);
        if (tl > avail) tl = avail;
        if (tl > 0) {
            memcpy(out + *pos, n->text, tl);
            *pos += tl;
            out[*pos] = 0;
        }
        return;
    }
    for (int c = n->first_child; c >= 0 && *pos + 1U < cap; c = tab->nodes[c].next_sibling) {
        aw_dom_get_text_rec(tab, c, out, pos, cap);
    }
}

void aw_dom_get_text(aw_tab_t *tab, int node_idx, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = 0;
    if (!tab || node_idx < 0 || node_idx >= tab->node_count) return;
    size_t pos = 0;
    aw_dom_node_t *n = &tab->nodes[node_idx];
    if (n->is_text) {
        aw_dom_get_text_rec(tab, node_idx, out, &pos, cap);
        return;
    }
    for (int c = n->first_child; c >= 0 && pos + 1U < cap; c = tab->nodes[c].next_sibling) {
        aw_dom_get_text_rec(tab, c, out, &pos, cap);
    }
}

/* ==================== Style Cascade (Hash-Bucketed + Specificity) ==================== */
static void aw_merge_style(aw_css_style_t *dst, const aw_css_style_t *src, bool only_imp) {
    uint64_t m = only_imp ? (src->set_mask & src->important_mask)
                          : (src->set_mask & ~dst->important_mask);
    if (!m) return;
    if (m & AW_CSS_SET_BG) {
        dst->bg = src->bg;
        dst->set_mask |= AW_CSS_SET_BG;
        if (!(src->set_mask & AW_CSS_SET_GRADIENT)) {
            dst->set_mask &= ~AW_CSS_SET_GRADIENT;
            dst->bg2 = src->bg;
        }
    }
    if (m & AW_CSS_SET_GRADIENT)      { dst->bg2 = src->bg2; dst->grad_dir = src->grad_dir; dst->set_mask |= AW_CSS_SET_GRADIENT; }
    if (m & AW_CSS_SET_FG)            { dst->fg = src->fg; dst->set_mask |= AW_CSS_SET_FG; }
    if (m & AW_CSS_SET_BORDER_COLOR)  { dst->border_color = src->border_color; dst->set_mask |= AW_CSS_SET_BORDER_COLOR; dst->set_mask &= ~AW_CSS_SET_BDR_CURRENT; }
    if (m & AW_CSS_SET_BDR_CURRENT)   { dst->set_mask |= AW_CSS_SET_BDR_CURRENT; dst->set_mask &= ~AW_CSS_SET_BORDER_COLOR; }
    if (m & AW_CSS_SET_BORDER_T)      { dst->border_top = src->border_top; dst->set_mask |= AW_CSS_SET_BORDER_T; }
    if (m & AW_CSS_SET_BORDER_R)      { dst->border_right = src->border_right; dst->set_mask |= AW_CSS_SET_BORDER_R; }
    if (m & AW_CSS_SET_BORDER_B)      { dst->border_bottom = src->border_bottom; dst->set_mask |= AW_CSS_SET_BORDER_B; }
    if (m & AW_CSS_SET_BORDER_L)      { dst->border_left = src->border_left; dst->set_mask |= AW_CSS_SET_BORDER_L; }
    if (m & AW_CSS_SET_BORDER_RAD)    { dst->border_radius = src->border_radius; dst->rad_pct = src->rad_pct; dst->set_mask |= AW_CSS_SET_BORDER_RAD; }
    if (m & AW_CSS_SET_BORDER_STYLE)  { dst->border_style = src->border_style; dst->set_mask |= AW_CSS_SET_BORDER_STYLE; }
    if (m & AW_CSS_SET_BOX_SHADOW)    { dst->shadow_x = src->shadow_x; dst->shadow_y = src->shadow_y; dst->shadow_blur = src->shadow_blur; dst->shadow_color = src->shadow_color; dst->set_mask |= AW_CSS_SET_BOX_SHADOW; }
    if (m & AW_CSS_SET_TEXT_SHADOW)   { dst->text_shadow_x = src->text_shadow_x; dst->text_shadow_y = src->text_shadow_y; dst->text_shadow_color = src->text_shadow_color; dst->set_mask |= AW_CSS_SET_TEXT_SHADOW; }
    if (m & AW_CSS_SET_FONT_PX)       { dst->font_px = src->font_px; dst->set_mask |= AW_CSS_SET_FONT_PX; }
    if (m & AW_CSS_SET_LINE_H)        { dst->line_height_px = src->line_height_px; dst->set_mask |= AW_CSS_SET_LINE_H; }
    if (m & AW_CSS_SET_LETTER_SP)     { dst->letter_spacing = src->letter_spacing; dst->set_mask |= AW_CSS_SET_LETTER_SP; }
    if (m & AW_CSS_SET_TEXT_INDENT)   { dst->text_indent = src->text_indent; dst->set_mask |= AW_CSS_SET_TEXT_INDENT; }
    if (m & AW_CSS_SET_FONT_BOLD) {
        dst->font_flags = (uint16_t)((dst->font_flags & ~AW_FONT_BOLD) | (src->font_flags & AW_FONT_BOLD));
        dst->set_mask |= AW_CSS_SET_FONT_BOLD;
    }
    if (m & AW_CSS_SET_FONT_ITALIC) {
        dst->font_flags = (uint16_t)((dst->font_flags & ~AW_FONT_ITALIC) | (src->font_flags & AW_FONT_ITALIC));
        dst->set_mask |= AW_CSS_SET_FONT_ITALIC;
    }
    if (m & AW_CSS_SET_FONT_MONO) {
        dst->font_flags = (uint16_t)((dst->font_flags & ~AW_FONT_MONO) | (src->font_flags & AW_FONT_MONO));
        dst->set_mask |= AW_CSS_SET_FONT_MONO;
    }
    if (m & AW_CSS_SET_FONT_SERIF) {
        dst->font_flags = (uint16_t)((dst->font_flags & ~AW_FONT_SERIF) | (src->font_flags & AW_FONT_SERIF));
        dst->set_mask |= AW_CSS_SET_FONT_SERIF;
    }
    if (m & AW_CSS_SET_TEXT_DEC) {
        dst->font_flags = (uint16_t)((dst->font_flags & ~(AW_FONT_UNDERLINE | AW_FONT_STRIKE | AW_FONT_NO_UNDERLINE | AW_FONT_OVERLINE)) |
                                     (src->font_flags & (AW_FONT_UNDERLINE | AW_FONT_STRIKE | AW_FONT_NO_UNDERLINE | AW_FONT_OVERLINE)));
        dst->set_mask |= AW_CSS_SET_TEXT_DEC;
    }
    if (m & AW_CSS_SET_TEXT_XFORM) {
        dst->font_flags = (uint16_t)((dst->font_flags & ~(AW_FONT_UPPERCASE | AW_FONT_LOWERCASE | AW_FONT_CAPITALIZE)) |
                                     (src->font_flags & (AW_FONT_UPPERCASE | AW_FONT_LOWERCASE | AW_FONT_CAPITALIZE)));
        dst->set_mask |= AW_CSS_SET_TEXT_XFORM;
    }
    if (m & AW_CSS_SET_WHITE_SPACE) {
        dst->font_flags = (uint16_t)((dst->font_flags & ~(AW_FONT_NOWRAP | AW_FONT_PRE)) |
                                     (src->font_flags & (AW_FONT_NOWRAP | AW_FONT_PRE)));
        dst->set_mask |= AW_CSS_SET_WHITE_SPACE;
    }
    if (m & AW_CSS_SET_ALIGN)         { dst->align = src->align; dst->set_mask |= AW_CSS_SET_ALIGN; }
    if (m & AW_CSS_SET_PAD_T)         { dst->pad_top = src->pad_top; dst->set_mask |= AW_CSS_SET_PAD_T; }
    if (m & AW_CSS_SET_PAD_R)         { dst->pad_right = src->pad_right; dst->set_mask |= AW_CSS_SET_PAD_R; }
    if (m & AW_CSS_SET_PAD_B)         { dst->pad_bottom = src->pad_bottom; dst->set_mask |= AW_CSS_SET_PAD_B; }
    if (m & AW_CSS_SET_PAD_L)         { dst->pad_left = src->pad_left; dst->set_mask |= AW_CSS_SET_PAD_L; }
    if (m & AW_CSS_SET_MAR_T)         { dst->mar_top = src->mar_top; dst->set_mask |= AW_CSS_SET_MAR_T; }
    if (m & AW_CSS_SET_MAR_R)         { dst->mar_right = src->mar_right; dst->set_mask |= AW_CSS_SET_MAR_R; }
    if (m & AW_CSS_SET_MAR_B)         { dst->mar_bottom = src->mar_bottom; dst->set_mask |= AW_CSS_SET_MAR_B; }
    if (m & AW_CSS_SET_MAR_L)         { dst->mar_left = src->mar_left; dst->set_mask |= AW_CSS_SET_MAR_L; }
    if (m & AW_CSS_SET_MAR_AUTO)      { dst->mar_auto_mask = src->mar_auto_mask; dst->set_mask |= AW_CSS_SET_MAR_AUTO; }
    if (m & AW_CSS_SET_WIDTH)         { dst->width_px = src->width_px; dst->width_pct = src->width_pct; dst->set_mask |= AW_CSS_SET_WIDTH; }
    if (m & AW_CSS_SET_MAX_WIDTH)     { dst->max_width_px = src->max_width_px; dst->max_width_pct = src->max_width_pct; dst->set_mask |= AW_CSS_SET_MAX_WIDTH; }
    if (m & AW_CSS_SET_MIN_WIDTH)     { dst->min_width_px = src->min_width_px; dst->set_mask |= AW_CSS_SET_MIN_WIDTH; }
    if (m & AW_CSS_SET_HEIGHT)        { dst->height_px = src->height_px; dst->set_mask |= AW_CSS_SET_HEIGHT; }
    if (m & AW_CSS_SET_MIN_HEIGHT)    { dst->min_height_px = src->min_height_px; dst->set_mask |= AW_CSS_SET_MIN_HEIGHT; }
    if (m & AW_CSS_SET_DISPLAY)       { dst->display = src->display; dst->set_mask |= AW_CSS_SET_DISPLAY; }
    if (m & AW_CSS_SET_VISIBILITY)    { dst->visibility_hidden = src->visibility_hidden; dst->set_mask |= AW_CSS_SET_VISIBILITY; }
    if (m & AW_CSS_SET_FLOAT)         { dst->float_mode = src->float_mode; dst->set_mask |= AW_CSS_SET_FLOAT; }
    if (m & AW_CSS_SET_CLEAR)         { dst->clear_mode = src->clear_mode; dst->set_mask |= AW_CSS_SET_CLEAR; }
    if (m & AW_CSS_SET_LIST_STYLE)    { dst->list_style_none = src->list_style_none; dst->list_style_type = src->list_style_type; dst->set_mask |= AW_CSS_SET_LIST_STYLE; }
    if (m & AW_CSS_SET_OPACITY)       { dst->opacity = src->opacity; dst->set_mask |= AW_CSS_SET_OPACITY; }
    if (m & AW_CSS_SET_POSITION)      { dst->position = src->position; dst->set_mask |= AW_CSS_SET_POSITION; }
    if (m & AW_CSS_SET_POS_TOP)       { dst->pos_top = src->pos_top; dst->set_mask |= AW_CSS_SET_POS_TOP; }
    if (m & AW_CSS_SET_POS_RIGHT)     { dst->pos_right = src->pos_right; dst->set_mask |= AW_CSS_SET_POS_RIGHT; }
    if (m & AW_CSS_SET_POS_BOTTOM)    { dst->pos_bottom = src->pos_bottom; dst->set_mask |= AW_CSS_SET_POS_BOTTOM; }
    if (m & AW_CSS_SET_POS_LEFT)      { dst->pos_left = src->pos_left; dst->set_mask |= AW_CSS_SET_POS_LEFT; }
    if (m & AW_CSS_SET_ZINDEX)        { dst->z_index = src->z_index; dst->set_mask |= AW_CSS_SET_ZINDEX; }
    if (m & AW_CSS_SET_OVERFLOW)      { dst->overflow_hidden = src->overflow_hidden; dst->set_mask |= AW_CSS_SET_OVERFLOW; }
    if (m & AW_CSS_SET_BOX_SIZING)    { dst->box_sizing = src->box_sizing; dst->set_mask |= AW_CSS_SET_BOX_SIZING; }
    if (m & AW_CSS_SET_FLEX_DIR)      { dst->flex_dir = src->flex_dir; dst->set_mask |= AW_CSS_SET_FLEX_DIR; }
    if (m & AW_CSS_SET_FLEX_WRAP)     { dst->flex_wrap = src->flex_wrap; dst->set_mask |= AW_CSS_SET_FLEX_WRAP; }
    if (m & AW_CSS_SET_JUSTIFY)       { dst->justify = src->justify; dst->set_mask |= AW_CSS_SET_JUSTIFY; }
    if (m & AW_CSS_SET_ALIGN_ITEMS)   { dst->align_items = src->align_items; dst->set_mask |= AW_CSS_SET_ALIGN_ITEMS; }
    if (m & AW_CSS_SET_ALIGN_SELF)    { dst->align_self = src->align_self; dst->set_mask |= AW_CSS_SET_ALIGN_SELF; }
    if (m & AW_CSS_SET_FLEX_GROW)     { dst->flex_grow = src->flex_grow; dst->set_mask |= AW_CSS_SET_FLEX_GROW; }
    if (m & AW_CSS_SET_FLEX_BASIS)    { dst->flex_basis_px = src->flex_basis_px; dst->flex_basis_pct = src->flex_basis_pct; dst->set_mask |= AW_CSS_SET_FLEX_BASIS; }
    if (m & AW_CSS_SET_GAP)           { dst->gap_px = src->gap_px; dst->set_mask |= AW_CSS_SET_GAP; }
    if (m & AW_CSS_SET_ROW_GAP)       { dst->row_gap_px = src->row_gap_px; dst->set_mask |= AW_CSS_SET_ROW_GAP; }
    if (m & AW_CSS_SET_GRID_SPAN)     { dst->grid_col_span = src->grid_col_span; dst->set_mask |= AW_CSS_SET_GRID_SPAN; }
    if (m & AW_CSS_SET_GRID_COLS) {
        dst->grid_cols = src->grid_cols;
        dst->grid_auto_fit = src->grid_auto_fit;
        dst->grid_min_px = src->grid_min_px;
        memcpy(dst->grid_fr, src->grid_fr, sizeof(dst->grid_fr));
        dst->set_mask |= AW_CSS_SET_GRID_COLS;
    }
    if (only_imp) dst->important_mask |= m;
}

static uint8_t aw_default_display(const char *tag) {
    if (!tag) return AW_DISP_INLINE;
    if (strcasecmp(tag, "li") == 0) return AW_DISP_LIST_ITEM;
    if (strcasecmp(tag, "table") == 0) return AW_DISP_TABLE;
    if (strcasecmp(tag, "tr") == 0) return AW_DISP_TABLE_ROW;
    if (strcasecmp(tag, "td") == 0 || strcasecmp(tag, "th") == 0) return AW_DISP_TABLE_CELL;
    if (strcasecmp(tag, "input") == 0 || strcasecmp(tag, "button") == 0 ||
        strcasecmp(tag, "select") == 0 || strcasecmp(tag, "img") == 0 ||
        strcasecmp(tag, "svg") == 0) return AW_DISP_INLINE_BLOCK;
    if (aw_is_block_tag(tag)) return AW_DISP_BLOCK;
    return AW_DISP_INLINE;
}

static void aw_collect_bucket_matches(const aw_tab_t *tab, int node_idx, int head,
                                      int *matches, int *mcount, int max_m) {
    for (int ri = head; ri >= 0 && *mcount < max_m; ri = tab->rules[ri].next_in_bucket) {
        if (aw_rule_matches_node(tab, node_idx, &tab->rules[ri])) {
            matches[(*mcount)++] = ri;
        }
    }
}

static void aw_compute_style(aw_tab_t *tab, int node_idx, int vw, aw_css_style_t *out) {
    memset(out, 0, sizeof(*out));
    out->opacity = 255;
    out->font_px = 14;
    if (!tab || node_idx < 0 || node_idx >= tab->node_count) return;
    const aw_dom_node_t *n = &tab->nodes[node_idx];
    if (n->is_text) return;
    const char *tag = n->tag ? n->tag : "";

    /* 1. User-agent defaults */
    out->display = aw_default_display(tag);
    if (strcasecmp(tag, "h1") == 0)      { out->font_px = 24; out->font_flags |= AW_FONT_BOLD; out->mar_top = 12; out->mar_bottom = 8; }
    else if (strcasecmp(tag, "h2") == 0) { out->font_px = 19; out->font_flags |= AW_FONT_BOLD; out->mar_top = 10; out->mar_bottom = 6; }
    else if (strcasecmp(tag, "h3") == 0) { out->font_px = 16; out->font_flags |= AW_FONT_BOLD; out->mar_top = 8;  out->mar_bottom = 4; }
    else if (strcasecmp(tag, "h4") == 0 || strcasecmp(tag, "h5") == 0 || strcasecmp(tag, "h6") == 0) {
        out->font_px = 14; out->font_flags |= AW_FONT_BOLD; out->mar_top = 6; out->mar_bottom = 3;
    } else if (strcasecmp(tag, "p") == 0) { out->mar_top = 6; out->mar_bottom = 8; }
    else if (strcasecmp(tag, "blockquote") == 0) { out->mar_top = 6; out->mar_bottom = 6; out->pad_left = 12; out->border_left = 3; out->border_color = 0xFF94A3B8U; }
    else if (strcasecmp(tag, "ul") == 0) { out->mar_top = 4; out->mar_bottom = 6; out->pad_left = 20; out->list_style_type = AW_LIST_DISC; }
    else if (strcasecmp(tag, "ol") == 0) { out->mar_top = 4; out->mar_bottom = 6; out->pad_left = 22; out->list_style_type = AW_LIST_DECIMAL; }
    else if (strcasecmp(tag, "pre") == 0) { out->font_flags |= AW_FONT_MONO | AW_FONT_PRE; out->pad_top = out->pad_bottom = out->pad_left = out->pad_right = 6; out->mar_top = out->mar_bottom = 6; }
    else if (strcasecmp(tag, "code") == 0 || strcasecmp(tag, "kbd") == 0 || strcasecmp(tag, "tt") == 0) { out->font_flags |= AW_FONT_MONO; }
    else if (strcasecmp(tag, "b") == 0 || strcasecmp(tag, "strong") == 0 || strcasecmp(tag, "th") == 0) { out->font_flags |= AW_FONT_BOLD; }
    else if (strcasecmp(tag, "i") == 0 || strcasecmp(tag, "em") == 0 || strcasecmp(tag, "cite") == 0) { out->font_flags |= AW_FONT_ITALIC; }
    else if (strcasecmp(tag, "u") == 0) { out->font_flags |= AW_FONT_UNDERLINE; }
    else if (strcasecmp(tag, "s") == 0 || strcasecmp(tag, "del") == 0 || strcasecmp(tag, "strike") == 0) { out->font_flags |= AW_FONT_STRIKE; }
    else if (strcasecmp(tag, "small") == 0 || strcasecmp(tag, "sub") == 0 || strcasecmp(tag, "sup") == 0) { out->font_px = 12; }
    else if (strcasecmp(tag, "center") == 0) { out->align = 1; out->set_mask |= AW_CSS_SET_ALIGN; }
    else if (strcasecmp(tag, "a") == 0 && n->href) { out->fg = tab->page_link; out->set_mask |= AW_CSS_SET_FG; out->font_flags |= AW_FONT_UNDERLINE; }

    /* 2. Hash-bucketed rule lookup */
    int matches[96];
    int mcount = 0;
    aw_collect_bucket_matches(tab, node_idx, tab->univ_head, matches, &mcount, 96);
    if (tag[0]) {
        uint32_t tb = n->tag_hash & (AW_CSS_BUCKETS - 1);
        aw_collect_bucket_matches(tab, node_idx, tab->tag_buckets[tb], matches, &mcount, 96);
    }
    if (n->id_attr && n->id_attr[0]) {
        uint32_t ib = n->id_hash & (AW_CSS_BUCKETS - 1);
        aw_collect_bucket_matches(tab, node_idx, tab->id_buckets[ib], matches, &mcount, 96);
    }
    if (n->class_attr && n->class_attr[0]) {
        const char *cp = n->class_attr;
        uint32_t seen_b[6];
        int seen_n = 0;
        while (*cp && mcount < 96) {
            while (isspace((unsigned char)*cp)) cp++;
            const char *st = cp;
            while (*cp && !isspace((unsigned char)*cp)) cp++;
            if (cp > st) {
                uint32_t cb = aw_hash_cs_n(st, (size_t)(cp - st)) & (AW_CSS_BUCKETS - 1);
                bool dup = false;
                for (int k = 0; k < seen_n; k++) if (seen_b[k] == cb) { dup = true; break; }
                if (!dup) {
                    if (seen_n < 6) seen_b[seen_n++] = cb;
                    aw_collect_bucket_matches(tab, node_idx, tab->cls_buckets[cb], matches, &mcount, 96);
                }
            }
        }
    }
    /* Insertion sort matched rules by (specificity, order) */
    for (int i = 1; i < mcount; i++) {
        int key = matches[i];
        uint32_t kspec = tab->rules[key].specificity;
        uint16_t kord = tab->rules[key].order;
        int j = i - 1;
        while (j >= 0 && (tab->rules[matches[j]].specificity > kspec ||
               (tab->rules[matches[j]].specificity == kspec && tab->rules[matches[j]].order > kord))) {
            matches[j + 1] = matches[j];
            j--;
        }
        matches[j + 1] = key;
    }
    /* Normal declarations pass */
    for (int i = 0; i < mcount; i++) aw_merge_style(out, &tab->rules[matches[i]].st, false);
    /* !important declarations pass (higher priority than normal inline too) */
    for (int i = 0; i < mcount; i++) aw_merge_style(out, &tab->rules[matches[i]].st, true);

    /* 3. Legacy HTML presentational attributes (do not override !important) */
    if (n->bgcolor && !(out->important_mask & AW_CSS_SET_BG)) {
        bool ok = false;
        uint32_t c = aw_parse_color(n->bgcolor, &ok);
        if (ok && (c >> 24) != 0) { out->bg = c; out->set_mask |= AW_CSS_SET_BG; }
    }
    if (n->color_attr && !(out->important_mask & AW_CSS_SET_FG)) {
        bool ok = false;
        uint32_t c = aw_parse_color(n->color_attr, &ok);
        if (ok && (c >> 24) != 0) { out->fg = c; out->set_mask |= AW_CSS_SET_FG; }
    }
    if (n->align_attr && !(out->important_mask & AW_CSS_SET_ALIGN)) {
        if (strcasecmp(n->align_attr, "center") == 0) { out->align = 1; out->set_mask |= AW_CSS_SET_ALIGN; }
        else if (strcasecmp(n->align_attr, "right") == 0) { out->align = 2; out->set_mask |= AW_CSS_SET_ALIGN; }
    }
    if (n->width_attr && !(out->set_mask & AW_CSS_SET_WIDTH)) {
        int16_t px = 0; uint8_t pct = 0;
        if (aw_parse_length(n->width_attr, out->font_px, vw, 500, &px, &pct, NULL) && (px > 0 || pct > 0)) {
            out->width_px = pct ? 0 : px;
            out->width_pct = pct;
            out->set_mask |= AW_CSS_SET_WIDTH;
        }
    }

    /* 4. Inline style="" wins over normal stylesheet rules; inline !important wins over all */
    if (n->style_attr && n->style_attr[0]) {
        aw_css_style_t inl;
        memset(&inl, 0, sizeof(inl));
        inl.opacity = 255;
        inl.font_px = out->font_px;
        aw_parse_decls(tab, n->style_attr, strlen(n->style_attr), &inl, true, vw, 500);
        aw_merge_style(out, &inl, false);
        aw_merge_style(out, &inl, true);
    }
    /* Body/html background & foreground propagate to page canvas */
    if (strcasecmp(tag, "body") == 0 || strcasecmp(tag, "html") == 0) {
        if ((out->set_mask & AW_CSS_SET_BG) && (out->bg >> 24) > 0) {
            tab->page_bg = out->bg;
            if (!(out->set_mask & AW_CSS_SET_FG)) {
                tab->page_fg = aw_color_is_light(tab->page_bg) ? 0xFF1A202CU : 0xFFE8EEF6U;
                tab->page_link = aw_color_is_light(tab->page_bg) ? 0xFF1A0DABU : 0xFF63B3EDU;
            }
        }
        if (out->set_mask & AW_CSS_SET_FG) tab->page_fg = out->fg;
    }
}

/* ==================== Layout Box Emitter ==================== */
static aw_layout_box_t *aw_push_box(aw_app_t *app, aw_tab_t *tab, int32_t x, int32_t y,
                                    int32_t w, int32_t h, int node_idx) {
    if (!aw_ensure_boxes(app, tab)) return NULL;
    aw_layout_box_t *b = &tab->boxes[tab->box_count++];
    memset(b, 0, sizeof(*b));
    b->x = x; b->y = y; b->w = w; b->h = h;
    b->node_idx = (int16_t)node_idx;
    b->img_idx = -1;
    b->font_size = 14;
    b->opacity = 255;
    return b;
}

static void aw_box_apply_style(aw_layout_box_t *b, const aw_css_style_t *st, uint32_t fg) {
    b->fg = fg;
    b->font_size = (uint8_t)(st->font_px ? st->font_px : 14);
    b->font_flags = st->font_flags;
    b->opacity = st->opacity ? st->opacity : 255;
    b->border_radius = st->rad_pct ? 255 : st->border_radius;
    b->border_style = st->border_style;
    b->letter_spacing = st->letter_spacing;
    if (st->z_index > 0) b->z_order = (uint8_t)(st->z_index > 255 ? 255 : st->z_index);
    if (st->font_flags & AW_FONT_BOLD) b->flags |= AW_BOX_BOLD;
    if (st->font_flags & AW_FONT_MONO) b->flags |= AW_BOX_MONO;
    if (st->font_flags & AW_FONT_UNDERLINE) b->flags |= AW_BOX_UNDERLINE;
    if (st->font_flags & AW_FONT_NO_UNDERLINE) b->flags |= AW_BOX_NO_UNDERLINE;
    if (st->font_flags & AW_FONT_STRIKE) b->flags |= AW_BOX_STRIKE;
    if ((st->set_mask & AW_CSS_SET_BG) && (st->bg >> 24) > 0) {
        b->flags |= AW_BOX_HAS_BG;
        b->bg = st->bg;
    }
    if ((st->set_mask & AW_CSS_SET_GRADIENT) && (st->bg2 >> 24) > 0) {
        b->flags |= AW_BOX_HAS_BG | AW_BOX_HAS_GRADIENT;
        b->bg = st->bg;
        b->bg2 = st->bg2;
        b->grad_dir = st->grad_dir;
    }
    if ((st->set_mask & AW_CSS_SET_BOX_SHADOW) && (st->shadow_color >> 24) > 0) {
        b->shadow_color = st->shadow_color;
        b->shadow_x = st->shadow_x;
        b->shadow_y = st->shadow_y;
        b->shadow_blur = st->shadow_blur;
    }
    if ((st->set_mask & AW_CSS_SET_TEXT_SHADOW) && (st->text_shadow_color >> 24) > 0) {
        b->text_shadow_color = st->text_shadow_color;
        b->text_shadow_x = st->text_shadow_x;
        b->text_shadow_y = st->text_shadow_y;
    }
    if (st->border_top || st->border_right || st->border_bottom || st->border_left) {
        b->flags |= AW_BOX_HAS_BORDER;
        b->border_top = st->border_top;
        b->border_right = st->border_right;
        b->border_bottom = st->border_bottom;
        b->border_left = st->border_left;
        b->border_w = st->border_top ? st->border_top :
                      (st->border_bottom ? st->border_bottom :
                       (st->border_left ? st->border_left : st->border_right));
        if (st->set_mask & AW_CSS_SET_BDR_CURRENT) b->border_color = fg;
        else b->border_color = (st->set_mask & AW_CSS_SET_BORDER_COLOR) ? st->border_color : 0xFFCBD5E1U;
    }
}

static int aw_find_form_field_idx(aw_tab_t *tab, int node_idx) {
    if (!tab || !tab->forms) return -1;
    for (int i = 0; i < tab->form_count; i++) {
        if (tab->forms[i].field_node == node_idx) return i;
    }
    return -1;
}

static int aw_measure_str_safe(const char *s, size_t len, int px, uint16_t ff) {
    if (!s || len == 0) return 0;
    return aw_measure_text(s, len, px, ff);
}

/* ==================== Inline Formatting Context (IFC) ==================== */
#define AW_MAX_LINE_ITEMS 128

static void aw_shift_boxes(aw_tab_t *tab, int from_bi, int to_bi, int dx, int dy);

typedef struct aw_inline_item {
    int32_t  box_idx;
    int32_t  child_bi0;
    int32_t  child_bi1;
    int32_t  w, h;
} aw_inline_item_t;

typedef struct aw_layout_ctx {
    aw_app_t *app;
    aw_tab_t *tab;
    int       vw;
    int       zoom;
    int       left;
    int       right;
    int       cur_y;
    int       max_y;
    int       img_fetched;
    int       max_imgs;
    uint32_t  img_deadline_ms;
    /* Active floats */
    int       float_l_w, float_l_end;
    int       float_r_w, float_r_end;
    /* Inherited inline state */
    uint32_t  fg;
    uint16_t  font_px;
    uint16_t  font_flags;
    uint8_t   align;
    uint8_t   list_style_type;
    int16_t   list_counter;
    int8_t    letter_spacing;
    int8_t    text_shadow_x, text_shadow_y;
    uint32_t  text_shadow_color;
    int16_t   pending_indent;
    /* Active overflow: hidden clip rect (active when clip_y1 > clip_y0) */
    int32_t   clip_x0, clip_y0, clip_x1, clip_y1;
    const char *href;
    /* Active inline line buffer */
    int       line_x;
    int       line_h;
    aw_inline_item_t line_items[AW_MAX_LINE_ITEMS];
    int       line_cnt;
    bool      line_has_non_ws;
} aw_layout_ctx_t;

static int aw_scaled_px(int px, int zoom) {
    int v = (px * zoom) / 100;
    if (v < 10) v = 10;
    if (v > 40) v = 40;
    return v;
}

static int aw_eff_left(const aw_layout_ctx_t *lc) {
    return lc->left + ((lc->cur_y < lc->float_l_end) ? lc->float_l_w : 0);
}
static int aw_eff_right(const aw_layout_ctx_t *lc) {
    int r = lc->right - ((lc->cur_y < lc->float_r_end) ? lc->float_r_w : 0);
    return r > aw_eff_left(lc) + 40 ? r : aw_eff_left(lc) + 40;
}

static void aw_inline_flush(aw_layout_ctx_t *lc) {
    if (lc->line_cnt == 0) return;
    int el = aw_eff_left(lc);
    int er = aw_eff_right(lc);
    int avail = er - el;
    int used_w = lc->line_x - el;
    int dx = 0;
    if (lc->align == 1 && used_w < avail) dx = (avail - used_w) / 2;
    else if (lc->align == 2 && used_w < avail) dx = avail - used_w;

    int lh = lc->line_h > 0 ? lc->line_h : (lc->font_px + 6);
    for (int i = 0; i < lc->line_cnt; i++) {
        int bi = lc->line_items[i].box_idx;
        int dy = (lh - lc->line_items[i].h) / 2;
        if (dy < 0) dy = 0;
        if (bi >= 0 && bi < lc->tab->box_count) {
            aw_layout_box_t *b = &lc->tab->boxes[bi];
            b->x += dx;
            b->y += dy;
        }
        int c0 = lc->line_items[i].child_bi0;
        int c1 = lc->line_items[i].child_bi1;
        if (c1 > c0) {
            aw_shift_boxes(lc->tab, c0, c1, dx, dy);
        }
    }
    lc->cur_y += lh;
    if (lc->cur_y > lc->max_y) lc->max_y = lc->cur_y;
    lc->line_x = aw_eff_left(lc);
    lc->line_h = 0;
    lc->line_cnt = 0;
    lc->line_has_non_ws = false;
}

static void aw_inline_add_box(aw_layout_ctx_t *lc, int bi, int w, int h) {
    if (bi < 0) return;
    int el = aw_eff_left(lc);
    int er = aw_eff_right(lc);
    if (lc->line_cnt > 0 && lc->line_x + w > er && !(lc->font_flags & AW_FONT_NOWRAP)) {
        aw_inline_flush(lc);
        el = aw_eff_left(lc);
    }
    if (lc->line_cnt == 0) lc->line_x = el;
    aw_layout_box_t *b = &lc->tab->boxes[bi];
    b->x = lc->line_x;
    b->y = lc->cur_y;
    b->w = w;
    b->h = h;
    if (lc->line_cnt < AW_MAX_LINE_ITEMS) {
        lc->line_items[lc->line_cnt].box_idx = bi;
        lc->line_items[lc->line_cnt].child_bi0 = 0;
        lc->line_items[lc->line_cnt].child_bi1 = 0;
        lc->line_items[lc->line_cnt].w = w;
        lc->line_items[lc->line_cnt].h = h;
        lc->line_cnt++;
    }
    lc->line_x += w;
    if (h > lc->line_h) lc->line_h = h;
    if (w > 0) lc->line_has_non_ws = true;
}

static void aw_emit_inline_text(aw_layout_ctx_t *lc, const char *raw, size_t rlen,
                                int node_idx, const aw_css_style_t *st_opt) {
    if (!raw || rlen == 0) return;
    bool is_pre = (lc->font_flags & AW_FONT_PRE) != 0;
    int px = aw_scaled_px((int)lc->font_px, lc->zoom);
    int lh = (st_opt && st_opt->line_height_px) ? (int)st_opt->line_height_px : (px + (px >= 18 ? 8 : 6));
    if (lh < px + 4) lh = px + 4;

    /* Collapse ASCII whitespace unless in <pre> */
    char *norm = (char *)malloc(rlen + 2U);
    if (!norm) return;
    size_t nl = 0;
    bool prev_sp = !lc->line_has_non_ws;
    bool word_start = !lc->line_has_non_ws;
    for (size_t i = 0; i < rlen; i++) {
        unsigned char c = (unsigned char)raw[i];
        if (!is_pre && isspace(c)) {
            if (!prev_sp) { norm[nl++] = ' '; prev_sp = true; }
            word_start = true;
        } else {
            if ((lc->font_flags & AW_FONT_UPPERCASE) && c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
            else if ((lc->font_flags & AW_FONT_LOWERCASE) && c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
            else if ((lc->font_flags & AW_FONT_CAPITALIZE) && word_start && c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
            norm[nl++] = (char)c;
            prev_sp = false;
            word_start = (c == '-' || c == '/' || c == '(');
        }
    }
    norm[nl] = 0;
    if (nl == 0) { free(norm); return; }

    /* Emit word-wrapped inline runs with real glyph widths */
    size_t pos = 0;
    while (pos < nl) {
        if (is_pre && norm[pos] == '\n') {
            aw_inline_flush(lc);
            lc->cur_y += 0;
            pos++;
            continue;
        }
        if (lc->line_cnt == 0) {
            while (pos < nl && !is_pre && norm[pos] == ' ') pos++;
            if (pos >= nl) break;
            lc->line_x = aw_eff_left(lc);
            if (lc->pending_indent != 0) {
                lc->line_x += lc->pending_indent;
                lc->pending_indent = 0;
            }
        }
        int er = aw_eff_right(lc);
        int avail = er - lc->line_x;
        if (avail < 24 && lc->line_cnt > 0) {
            aw_inline_flush(lc);
            continue;
        }
        /* Greedily fit whole words onto the current line */
        size_t fit = pos;
        size_t scan = pos;
        int acc_w = 0;
        while (scan < nl) {
            if (is_pre && norm[scan] == '\n') break;
            size_t ws = scan;
            while (ws < nl && norm[ws] == ' ') ws++;
            size_t we = ws;
            while (we < nl && norm[we] != ' ' && (!is_pre || norm[we] != '\n')) we++;
            if (we == scan) break;
            int chunk_w = aw_measure_str_safe(norm + scan, we - scan, px, lc->font_flags);
            if (lc->letter_spacing > 0) chunk_w += (int)(we - scan) * lc->letter_spacing;
            if (acc_w + chunk_w <= avail) {
                acc_w += chunk_w;
                fit = we;
                scan = we;
            } else if (lc->line_cnt == 0 && fit == pos) {
                /* Single word wider than line: fit as many chars as possible */
                size_t ch_end = pos;
                int cw_sum = 0;
                while (ch_end < we) {
                    size_t step = 1;
                    unsigned char uc = (unsigned char)norm[ch_end];
                    if ((uc & 0xE0) == 0xC0) step = 2;
                    else if ((uc & 0xF0) == 0xE0) step = 3;
                    else if ((uc & 0xF8) == 0xF0) step = 4;
                    if (ch_end + step > we) step = we - ch_end;
                    int cw = aw_measure_str_safe(norm + ch_end, step, px, lc->font_flags);
                    if (cw_sum + cw > avail && ch_end > pos) break;
                    cw_sum += cw;
                    ch_end += step;
                }
                acc_w = cw_sum;
                fit = ch_end > pos ? ch_end : we;
                break;
            } else {
                break;
            }
        }
        if (fit == pos) {
            if (lc->line_cnt > 0) { aw_inline_flush(lc); continue; }
            break;
        }
        size_t run_len = fit - pos;
        /* Trim trailing space when wrapping onto next line */
        size_t emit_len = run_len;
        bool will_wrap = (fit < nl && !(is_pre && norm[fit] == '\n'));
        if (will_wrap) {
            while (emit_len > 0 && norm[pos + emit_len - 1] == ' ') emit_len--;
        }
        if (emit_len > 0) {
            int rw = aw_measure_str_safe(norm + pos, emit_len, px, lc->font_flags);
            if (lc->letter_spacing > 0) rw += (int)emit_len * lc->letter_spacing;
            if (rw < 1) rw = 1;
            aw_layout_box_t *b = aw_push_box(lc->app, lc->tab, lc->line_x, lc->cur_y, rw, lh, node_idx);
            if (b) {
                int bi = lc->tab->box_count - 1;
                b->flags |= AW_BOX_INLINE_RUN;
                b->fg = lc->fg;
                b->font_size = (uint8_t)px;
                b->font_flags = lc->font_flags;
                b->letter_spacing = lc->letter_spacing;
                if (lc->text_shadow_color >> 24) {
                    b->text_shadow_color = lc->text_shadow_color;
                    b->text_shadow_x = lc->text_shadow_x;
                    b->text_shadow_y = lc->text_shadow_y;
                }
                if (lc->clip_y1 > lc->clip_y0) {
                    b->clip_x0 = lc->clip_x0; b->clip_y0 = lc->clip_y0;
                    b->clip_x1 = lc->clip_x1; b->clip_y1 = lc->clip_y1;
                }
                if (lc->font_flags & AW_FONT_BOLD) b->flags |= AW_BOX_BOLD;
                if (lc->font_flags & AW_FONT_MONO) b->flags |= AW_BOX_MONO;
                if (lc->font_flags & AW_FONT_UNDERLINE) b->flags |= AW_BOX_UNDERLINE;
                if (lc->font_flags & AW_FONT_NO_UNDERLINE) b->flags |= AW_BOX_NO_UNDERLINE;
                if (lc->font_flags & AW_FONT_STRIKE) b->flags |= AW_BOX_STRIKE;
                if (st_opt && (st_opt->set_mask & AW_CSS_SET_BG) && (st_opt->bg >> 24) > 0) {
                    b->flags |= AW_BOX_HAS_BG;
                    b->bg = st_opt->bg;
                }
                if (lc->href && lc->href[0]) {
                    b->flags |= AW_BOX_IS_LINK;
                    b->href = aw_arena_strdup(&lc->tab->layout_arena, lc->href);
                }
                b->text = aw_arena_strdup_n(&lc->tab->layout_arena, norm + pos, emit_len);
                if (lc->line_cnt < AW_MAX_LINE_ITEMS) {
                    lc->line_items[lc->line_cnt].box_idx = bi;
                    lc->line_items[lc->line_cnt].w = rw;
                    lc->line_items[lc->line_cnt].h = lh;
                    lc->line_cnt++;
                }
                lc->line_x += rw;
                if (lh > lc->line_h) lc->line_h = lh;
                lc->line_has_non_ws = true;
            }
        }
        pos = fit;
        if (will_wrap) aw_inline_flush(lc);
    }
    free(norm);
}

static void aw_layout_node(aw_layout_ctx_t *lc, int node_idx, int depth);

static int aw_load_node_image(aw_layout_ctx_t *lc, const aw_dom_node_t *dn, int *out_w, int *out_h) {
    *out_w = 0; *out_h = 0;
    if (!dn) return -1;
    if (dn->tag && strcasecmp(dn->tag, "svg") == 0 && dn->text) {
        char skey[64];
        snprintf(skey, sizeof(skey), "inline_svg_%d", (int)dn->id_num);
        int ci = aw_img_cache_get(lc->app, skey);
        if (ci >= 0) { *out_w = lc->app->img_cache[ci].w; *out_h = lc->app->img_cache[ci].h; return ci; }
        uint32_t *argb = NULL; int iw = 0, ih = 0;
        if (aw_decode_svg_bytes(dn->text, &argb, &iw, &ih) == 0 && argb) {
            ci = aw_img_cache_put(lc->app, skey, argb, iw, ih);
            if (ci >= 0) { *out_w = lc->app->img_cache[ci].w; *out_h = lc->app->img_cache[ci].h; }
            return ci;
        }
        return -1;
    }
    if (aw_is_spacer_img(dn)) return -1;
    /* Handle data:image/ URIs directly in memory */
    if (strncasecmp(dn->src, "data:", 5) == 0) {
        return aw_decode_data_uri_image(lc->app, dn->src, out_w, out_h);
    }
    char full[AW_MAX_URL];
    aw_resolve_url(lc->tab->url, dn->src, full, sizeof(full));
    int ci = aw_img_cache_get(lc->app, full);
    if (ci >= 0) { *out_w = lc->app->img_cache[ci].w; *out_h = lc->app->img_cache[ci].h; return ci; }
    if (lc->img_fetched >= lc->max_imgs) return -1;
    if (lc->img_deadline_ms && (int32_t)(lc->img_deadline_ms - aw_parse_now_ms()) <= 0) return -1;
    lc->img_fetched++;
    aw_net_resp_t ir;
    uint32_t ti0 = (lc->app && lc->app->perf_stats) ? aw_parse_now_ms() : 0;
    if (aw_net_fetch_sub(lc->app, full, &ir) == 0 && ir.body && ir.body_len > 0) {
        uint32_t ti1 = (lc->app && lc->app->perf_stats) ? aw_parse_now_ms() : 0;
        /* Try multi-frame animated GIF87a/89a or animated WebP first */
        if (ir.body_len >= 14 && (memcmp(ir.body, "GIF87a", 6) == 0 || memcmp(ir.body, "GIF89a", 6) == 0)) {
            aw_anim_frame_t *frames = NULL; int fc = 0, fw = 0, fh = 0;
            if (aw_dec_gif_anim(ir.body, ir.body_len, &frames, &fc, &fw, &fh) == 0 && frames && fc > 0) {
                ci = aw_img_cache_put_anim(lc->app, full, frames, fc, fw, fh);
                if (ci >= 0) { *out_w = lc->app->img_cache[ci].w; *out_h = lc->app->img_cache[ci].h; }
                if (lc->app->perf_stats) { fprintf(stderr, "[AW-IMG] %s net=%ums dec=%ums fc=%d\n", full, (unsigned)(ti1-ti0), (unsigned)(aw_parse_now_ms()-ti1), fc); fflush(stderr); }
                aw_net_resp_free(&ir);
                return ci;
            }
        }
        if (ir.body_len >= 20 && memcmp(ir.body, "RIFF", 4) == 0 && memcmp(ir.body + 8, "WEBP", 4) == 0) {
            aw_anim_frame_t *frames = NULL; int fc = 0, fw = 0, fh = 0;
            if (aw_dec_webp_anim(ir.body, ir.body_len, &frames, &fc, &fw, &fh) == 0 && frames && fc > 1) {
                ci = aw_img_cache_put_anim(lc->app, full, frames, fc, fw, fh);
                if (ci >= 0) { *out_w = lc->app->img_cache[ci].w; *out_h = lc->app->img_cache[ci].h; }
                if (lc->app->perf_stats) { fprintf(stderr, "[AW-IMG] %s net=%ums dec=%ums fc=%d\n", full, (unsigned)(ti1-ti0), (unsigned)(aw_parse_now_ms()-ti1), fc); fflush(stderr); }
                aw_net_resp_free(&ir);
                return ci;
            }
        }
        uint32_t *argb = NULL; int iw = 0, ih = 0;
        if (aw_decode_image_bytes(ir.body, ir.body_len, full, &argb, &iw, &ih) == 0 && argb) {
            ci = aw_img_cache_put(lc->app, full, argb, iw, ih);
            if (ci >= 0) { *out_w = lc->app->img_cache[ci].w; *out_h = lc->app->img_cache[ci].h; }
        }
        if (lc->app->perf_stats) { fprintf(stderr, "[AW-IMG] %s net=%ums dec=%ums ci=%d (%dx%d)\n", full, (unsigned)(ti1-ti0), (unsigned)(aw_parse_now_ms()-ti1), ci, *out_w, *out_h); fflush(stderr); }
    }
    aw_net_resp_free(&ir);
    return ci;
}

static void aw_layout_media(aw_layout_ctx_t *lc, int node_idx, const aw_css_style_t *st, uint8_t kind) {
    aw_tab_t *tab = lc->tab;
    aw_dom_node_t *dn = &tab->nodes[node_idx];
    if (tab->media_count >= AW_MAX_MEDIA) return;

    /* Resolve src attribute OR best child <source src="..." type="..."> */
    const char *raw_src = (dn->src && dn->src[0]) ? dn->src : NULL;
    if (!raw_src) {
        const char *fallback_src = NULL;
        for (int c = dn->first_child; c >= 0; c = tab->nodes[c].next_sibling) {
            aw_dom_node_t *cn = &tab->nodes[c];
            if (!cn->is_text && cn->tag && strcasecmp(cn->tag, "source") == 0 && cn->src && cn->src[0]) {
                if (!fallback_src) fallback_src = cn->src;
                const char *tp = cn->script_type ? cn->script_type : "";
                if (kind == AW_MEDIA_VIDEO &&
                    (strcasestr(tp, "mp4") || strcasestr(tp, "webm") ||
                     strcasestr(cn->src, ".mp4") || strcasestr(cn->src, ".webm"))) {
                    raw_src = cn->src; break;
                }
                if (kind == AW_MEDIA_AUDIO &&
                    (strcasestr(tp, "mpeg") || strcasestr(tp, "mp3") || strcasestr(tp, "flac") ||
                     strcasestr(tp, "ogg") || strcasestr(tp, "wav") ||
                     strcasestr(cn->src, ".mp3") || strcasestr(cn->src, ".flac") ||
                     strcasestr(cn->src, ".ogg") || strcasestr(cn->src, ".wav"))) {
                    raw_src = cn->src; break;
                }
            }
        }
        if (!raw_src) raw_src = fallback_src;
    }

    int mi = tab->media_count++;
    aw_media_slot_t *ms = &tab->media[mi];
    memset(ms, 0, sizeof(*ms));
    ms->used = true;
    ms->kind = kind;
    ms->poster_idx = -1;
    ms->loop = true;
    if (raw_src && raw_src[0]) {
        aw_resolve_url(tab->url, raw_src, ms->src, sizeof(ms->src));
    }
    if (dn->value_attr && dn->value_attr[0]) {
        char pfull[AW_MAX_URL];
        aw_resolve_url(tab->url, dn->value_attr, pfull, sizeof(pfull));
        int pi = aw_img_cache_get(lc->app, pfull);
        if (pi < 0 && lc->img_fetched < lc->max_imgs) {
            lc->img_fetched++;
            aw_net_resp_t pr;
            if (aw_net_fetch_sub(lc->app, pfull, &pr) == 0 && pr.body && pr.body_len > 0) {
                uint32_t *pargb = NULL; int pw = 0, ph = 0;
                if (aw_decode_image_bytes(pr.body, pr.body_len, pfull, &pargb, &pw, &ph) == 0 && pargb) {
                    pi = aw_img_cache_put(lc->app, pfull, pargb, pw, ph);
                }
            }
            aw_net_resp_free(&pr);
        }
        ms->poster_idx = pi;
    }
    if (ms->src[0]) {
        aw_net_resp_t mr;
        uint32_t tm0 = (lc->app && lc->app->perf_stats) ? aw_parse_now_ms() : 0;
        if (aw_net_fetch_sub(lc->app, ms->src, &mr) == 0 && mr.body && mr.body_len > 0) {
            uint32_t tm1 = (lc->app && lc->app->perf_stats) ? aw_parse_now_ms() : 0;
            int mrc = aw_media_load_bytes(ms->src, mr.body, mr.body_len, ms);
            if (lc->app->perf_stats) {
                fprintf(stderr, "[AW-MEDIA] %s net=%ums dec=%ums rc=%d dt=%s vc=%s ac=%s %dx%d fc=%d pcm=%lu\n",
                        ms->src, (unsigned)(tm1-tm0), (unsigned)(aw_parse_now_ms()-tm1), mrc,
                        ms->dt_name, ms->vcodec, ms->acodec, ms->orig_w, ms->orig_h, ms->frame_count, (unsigned long)ms->pcm16_frames);
                fflush(stderr);
            }
        }
        aw_net_resp_free(&mr);
    }
    if (ms->duration_ms == 0) ms->duration_ms = 1000U;
    if (!ms->dt_name[0] && ms->src[0]) {
        const char *dot = strrchr(ms->src, '.');
        if (dot) snprintf(ms->dt_name, sizeof(ms->dt_name), "%s", dot + 1);
    }

    aw_inline_flush(lc);
    int avail = aw_eff_right(lc) - aw_eff_left(lc);
    int bw = (kind == AW_MEDIA_VIDEO) ? 320 : 340;
    if (dn->width_attr && atoi(dn->width_attr) > 0) bw = atoi(dn->width_attr);
    if (st->width_px > 0) bw = st->width_px;
    if (bw > avail) bw = avail;
    if (bw < 180) bw = avail < 180 ? avail : 180;
    int bh = (kind == AW_MEDIA_VIDEO) ? 210 : 76;
    if (kind == AW_MEDIA_VIDEO && ms->orig_w > 0 && ms->orig_h > 0 && !(st->height_px > 0)) {
        bh = (bw * ms->orig_h) / ms->orig_w + 28;
        if (bh < 120) bh = 120;
        if (bh > 320) bh = 320;
    }
    if (dn->height_attr && atoi(dn->height_attr) > 0) bh = atoi(dn->height_attr);
    if (st->height_px > 0) bh = st->height_px;
    if (st->mar_top > 0) lc->cur_y += st->mar_top;
    int bx = aw_eff_left(lc);
    if (lc->align == 1 && bw < avail) bx += (avail - bw) / 2;
    aw_layout_box_t *b = aw_push_box(lc->app, tab, bx, lc->cur_y, bw, bh, node_idx);
    if (b) {
        b->flags |= AW_BOX_IS_MEDIA;
        b->img_idx = (int16_t)mi;
        b->clip_x0 = lc->clip_x0; b->clip_y0 = lc->clip_y0;
        b->clip_x1 = lc->clip_x1; b->clip_y1 = lc->clip_y1;
    }
    lc->cur_y += bh + (st->mar_bottom > 0 ? st->mar_bottom : 6);
    if (lc->cur_y > lc->max_y) lc->max_y = lc->cur_y;
}

static void aw_layout_inline_control(aw_layout_ctx_t *lc, int node_idx, const aw_css_style_t *st) {
    aw_dom_node_t *dn = &lc->tab->nodes[node_idx];
    const char *tag = dn->tag ? dn->tag : "";
    int px = aw_scaled_px((int)lc->font_px, lc->zoom);
    if (strcasecmp(tag, "img") == 0 || strcasecmp(tag, "svg") == 0) {
        int iw = 0, ih = 0;
        int ci = aw_load_node_image(lc, dn, &iw, &ih);
        if (ci >= 0 && iw > 0 && ih > 0) {
            int max_w = aw_eff_right(lc) - aw_eff_left(lc);
            if (st->width_px > 0 && st->height_px > 0) {
                iw = st->width_px;
                ih = st->height_px;
            } else if (st->width_px > 0) {
                ih = ih * st->width_px / iw;
                iw = st->width_px;
            } else if (st->height_px > 0) {
                iw = iw * st->height_px / ih;
                ih = st->height_px;
            }
            if (iw > max_w && max_w > 24) { ih = ih * max_w / iw; iw = max_w; }
            if (iw < 1) iw = 1;
            if (ih < 1) ih = 1;
            aw_layout_box_t *b = aw_push_box(lc->app, lc->tab, lc->line_x, lc->cur_y, iw, ih, node_idx);
            if (b) {
                int bi = lc->tab->box_count - 1;
                b->flags |= AW_BOX_IS_IMAGE;
                b->img_idx = (int16_t)ci;
                b->clip_x0 = lc->clip_x0; b->clip_y0 = lc->clip_y0;
                b->clip_x1 = lc->clip_x1; b->clip_y1 = lc->clip_y1;
                if (st->rad_pct) b->border_radius = 255;
                else if (st->border_radius) b->border_radius = st->border_radius;
                if ((st->set_mask & AW_CSS_SET_BOX_SHADOW) && (st->shadow_color >> 24) > 0) {
                    b->shadow_color = st->shadow_color;
                    b->shadow_x = st->shadow_x; b->shadow_y = st->shadow_y;
                    b->shadow_blur = st->shadow_blur;
                }
                if (lc->href && lc->href[0]) {
                    b->flags |= AW_BOX_IS_LINK;
                    b->href = aw_arena_strdup(&lc->tab->layout_arena, lc->href);
                }
                aw_inline_add_box(lc, bi, iw + 2, ih + 2);
            }
        } else if (dn->alt && dn->alt[0]) {
            aw_emit_inline_text(lc, dn->alt, strlen(dn->alt), node_idx, st);
        }
        return;
    }

    int fi = aw_find_form_field_idx(lc->tab, node_idx);
    if (fi >= 0 && strcasecmp(lc->tab->forms[fi].input_type, "hidden") == 0) return;
    bool is_btn = (strcasecmp(tag, "button") == 0) ||
                  (fi >= 0 && lc->tab->forms[fi].is_submit);
    char label[192] = "";
    if (fi >= 0 && lc->tab->forms[fi].value[0]) {
        snprintf(label, sizeof(label), "%s", lc->tab->forms[fi].value);
    } else if (dn->value_attr && dn->value_attr[0]) {
        snprintf(label, sizeof(label), "%s", dn->value_attr);
    } else if (strcasecmp(tag, "button") == 0) {
        aw_dom_get_text(lc->tab, node_idx, label, sizeof(label));
        aw_trim_inplace(label);
    }
    if (is_btn && !label[0]) strcpy(label, "Submit");
    if (!is_btn && !label[0] && dn->placeholder) {
        snprintf(label, sizeof(label), "%s", dn->placeholder);
    }
    if (is_btn) {
        int tw = aw_measure_str_safe(label, strlen(label), px, lc->font_flags);
        int bw = (st->width_px > 0) ? st->width_px : (tw + 24);
        int max_w = aw_eff_right(lc) - aw_eff_left(lc);
        if (bw > max_w) bw = max_w;
        int bh = (st->height_px > 0) ? st->height_px : (px + 14);
        aw_layout_box_t *b = aw_push_box(lc->app, lc->tab, lc->line_x, lc->cur_y, bw, bh, node_idx);
        if (b) {
            int bi = lc->tab->box_count - 1;
            uint64_t bmask = AW_CSS_SET_BORDER_T | AW_CSS_SET_BORDER_R | AW_CSS_SET_BORDER_B | AW_CSS_SET_BORDER_L;
            bool css_no_border = ((st->set_mask & bmask) != 0) &&
                                 !(st->border_top || st->border_right || st->border_bottom || st->border_left);
            b->flags |= AW_BOX_IS_BUTTON | AW_BOX_HAS_BG | AW_BOX_CENTER | AW_BOX_NO_UNDERLINE;
            b->img_idx = (int16_t)fi;
            b->bg = (st->set_mask & AW_CSS_SET_BG) ? st->bg : 0xFFF1F5F9U;
            b->fg = (st->set_mask & AW_CSS_SET_FG) ? st->fg : 0xFF1E293BU;
            b->font_flags = lc->font_flags;
            b->letter_spacing = st->letter_spacing ? st->letter_spacing : lc->letter_spacing;
            b->clip_x0 = lc->clip_x0; b->clip_y0 = lc->clip_y0;
            b->clip_x1 = lc->clip_x1; b->clip_y1 = lc->clip_y1;
            if ((st->set_mask & AW_CSS_SET_GRADIENT) && (st->bg2 >> 24) > 0) {
                b->flags |= AW_BOX_HAS_GRADIENT;
                b->bg = st->bg; b->bg2 = st->bg2; b->grad_dir = st->grad_dir;
            }
            if ((st->set_mask & AW_CSS_SET_BOX_SHADOW) && (st->shadow_color >> 24) > 0) {
                b->shadow_color = st->shadow_color;
                b->shadow_x = st->shadow_x; b->shadow_y = st->shadow_y;
                b->shadow_blur = st->shadow_blur;
            }
            if ((st->set_mask & AW_CSS_SET_TEXT_SHADOW) && (st->text_shadow_color >> 24) > 0) {
                b->text_shadow_color = st->text_shadow_color;
                b->text_shadow_x = st->text_shadow_x; b->text_shadow_y = st->text_shadow_y;
            }
            if (!css_no_border && st->border_style != AW_BSTYLE_NONE) {
                b->flags |= AW_BOX_HAS_BORDER;
                b->border_style = st->border_style;
                if (st->set_mask & AW_CSS_SET_BDR_CURRENT) b->border_color = b->fg;
                else b->border_color = (st->set_mask & AW_CSS_SET_BORDER_COLOR) ? st->border_color : 0xFFCBD5E1U;
                b->border_top = st->border_top ? st->border_top : 1;
                b->border_right = st->border_right ? st->border_right : 1;
                b->border_bottom = st->border_bottom ? st->border_bottom : 1;
                b->border_left = st->border_left ? st->border_left : 1;
                b->border_w = b->border_top;
            }
            b->border_radius = st->rad_pct ? 255 : (st->border_radius ? st->border_radius : 4);
            b->font_size = (uint8_t)px;
            b->text = aw_arena_strdup(&lc->tab->layout_arena, label);
            aw_inline_add_box(lc, bi, bw + 6, bh + 4);
        }
    } else {
        int iw = 220;
        if (st->width_px > 0) iw = st->width_px;
        else if (dn->size_attr) { int sz = atoi(dn->size_attr); if (sz > 0) iw = sz * 8 + 16; }
        int max_w = aw_eff_right(lc) - aw_eff_left(lc);
        if (iw > max_w - 8) iw = max_w - 8;
        if (iw < 60) iw = 60;
        int ih = (st->height_px > 0) ? st->height_px : (px + 14);
        aw_layout_box_t *b = aw_push_box(lc->app, lc->tab, lc->line_x, lc->cur_y, iw, ih, node_idx);
        if (b) {
            int bi = lc->tab->box_count - 1;
            uint64_t bmask = AW_CSS_SET_BORDER_T | AW_CSS_SET_BORDER_R | AW_CSS_SET_BORDER_B | AW_CSS_SET_BORDER_L;
            bool css_no_border = ((st->set_mask & bmask) != 0) &&
                                 !(st->border_top || st->border_right || st->border_bottom || st->border_left);
            b->flags |= AW_BOX_IS_INPUT | AW_BOX_HAS_BG;
            b->img_idx = (int16_t)fi;
            b->bg = (st->set_mask & AW_CSS_SET_BG) ? st->bg : 0xFFFFFFFFU;
            b->fg = (st->set_mask & AW_CSS_SET_FG) ? st->fg : 0xFF0F172AU;
            b->clip_x0 = lc->clip_x0; b->clip_y0 = lc->clip_y0;
            b->clip_x1 = lc->clip_x1; b->clip_y1 = lc->clip_y1;
            if ((st->set_mask & AW_CSS_SET_BOX_SHADOW) && (st->shadow_color >> 24) > 0) {
                b->shadow_color = st->shadow_color;
                b->shadow_x = st->shadow_x; b->shadow_y = st->shadow_y;
                b->shadow_blur = st->shadow_blur;
            }
            if (!css_no_border && st->border_style != AW_BSTYLE_NONE) {
                b->flags |= AW_BOX_HAS_BORDER;
                b->border_style = st->border_style;
                if (st->set_mask & AW_CSS_SET_BDR_CURRENT) b->border_color = b->fg;
                else b->border_color = (st->set_mask & AW_CSS_SET_BORDER_COLOR) ? st->border_color : 0xFF94A3B8U;
                b->border_top = st->border_top ? st->border_top : 1;
                b->border_right = st->border_right ? st->border_right : 1;
                b->border_bottom = st->border_bottom ? st->border_bottom : 1;
                b->border_left = st->border_left ? st->border_left : 1;
                b->border_w = b->border_top;
            }
            b->border_radius = st->rad_pct ? 255 : (st->border_radius ? st->border_radius : 4);
            b->font_size = (uint8_t)px;
            b->text = aw_arena_strdup(&lc->tab->layout_arena, label);
            aw_inline_add_box(lc, bi, iw + 6, ih + 4);
        }
    }
}

/* ==================== Flexbox, Grid & Two-Pass Table Layout ==================== */
static int aw_compute_box_width(const aw_css_style_t *st, int avail_w) {
    int w = avail_w;
    if (st->set_mask & AW_CSS_SET_WIDTH) {
        if (st->width_pct > 0) w = (avail_w * st->width_pct) / 100;
        else if (st->width_px > 0) w = st->width_px;
    }
    if (st->set_mask & AW_CSS_SET_MAX_WIDTH) {
        int mw = st->max_width_pct > 0 ? (avail_w * st->max_width_pct) / 100 : st->max_width_px;
        if (mw > 0 && w > mw) w = mw;
    }
    if ((st->set_mask & AW_CSS_SET_MIN_WIDTH) && st->min_width_px > 0 && w < st->min_width_px) {
        w = st->min_width_px;
    }
    if (w > avail_w) w = avail_w;
    if (w < 24) w = avail_w < 24 ? avail_w : 24;
    return w;
}

static int aw_estimate_pref_width(aw_tab_t *tab, int node_idx, int zoom, int max_w, int depth) {
    if (depth > 4 || node_idx < 0 || node_idx >= tab->node_count) return 48;
    aw_dom_node_t *dn = &tab->nodes[node_idx];
    if (dn->is_text) {
        size_t tl = dn->text_len ? (size_t)dn->text_len : (dn->text ? strlen(dn->text) : 0);
        int px = aw_scaled_px(14, zoom);
        int cw = (px * 55) / 100;
        if (cw < 4) cw = 4;
        int w = (int)tl * cw;
        return w < max_w ? w : max_w;
    }
    const aw_css_style_t *st = &dn->comp;
    if (st->display == AW_DISP_NONE) return 0;
    if (st->width_px > 0) return st->width_px < max_w ? st->width_px : max_w;
    const char *tag = dn->tag ? dn->tag : "";
    if (strcasecmp(tag, "img") == 0) {
        int iw = dn->width_attr ? atoi(dn->width_attr) : 32;
        return iw > 0 && iw < max_w ? iw + 6 : 38;
    }
    if (strcasecmp(tag, "input") == 0) {
        const char *tp = dn->script_type ? dn->script_type : "text";
        if (strcasecmp(tp, "hidden") == 0) return 0;
        if (strcasecmp(tp, "checkbox") == 0 || strcasecmp(tp, "radio") == 0) return 20;
        if (strcasecmp(tp, "submit") == 0 || strcasecmp(tp, "button") == 0 || strcasecmp(tp, "reset") == 0) {
            const char *lbl = (dn->value_attr && dn->value_attr[0]) ? dn->value_attr : "Submit";
            int bw = (int)strlen(lbl) * 8 + 24;
            if (bw < 64) bw = 64;
            return bw < max_w ? bw : max_w;
        }
        return dn->size_attr ? atoi(dn->size_attr) * 8 + 20 : 180;
    }
    if (strcasecmp(tag, "button") == 0) {
        char buf[64]; aw_dom_get_text(tab, node_idx, buf, sizeof(buf)); aw_trim_inplace(buf);
        int bw = (int)strlen(buf) * 8 + 24;
        return bw < max_w ? bw : max_w;
    }
    int sum = 0;
    for (int c = dn->first_child; c >= 0; c = tab->nodes[c].next_sibling) {
        sum += aw_estimate_pref_width(tab, c, zoom, max_w, depth + 1);
        if (sum >= max_w) return max_w;
    }
    sum += st->pad_left + st->pad_right + st->border_left + st->border_right + 4;
    if (sum < 24) sum = 24;
    return sum < max_w ? sum : max_w;
}

static void aw_shift_boxes(aw_tab_t *tab, int from_bi, int to_bi, int dx, int dy) {
    if (dx == 0 && dy == 0) return;
    for (int i = from_bi; i < to_bi && i < tab->box_count; i++) {
        tab->boxes[i].x += dx;
        tab->boxes[i].y += dy;
    }
}

static void aw_layout_flex(aw_layout_ctx_t *lc, int node_idx, const aw_css_style_t *st, int depth) {
    aw_dom_node_t *dn = &lc->tab->nodes[node_idx];
    int el = lc->left, er = lc->right;
    int avail = er - el;
    int gap = st->gap_px > 0 ? st->gap_px : 0;
    int rgap = st->row_gap_px > 0 ? st->row_gap_px : gap;

    int children[64];
    int ccnt = 0;
    for (int c = dn->first_child; c >= 0 && ccnt < 64; c = lc->tab->nodes[c].next_sibling) {
        aw_dom_node_t *cn = &lc->tab->nodes[c];
        if (cn->is_text) {
            bool all_ws = true;
            const char *t = cn->text ? cn->text : "";
            for (size_t k = 0; t[k]; k++) if (!isspace((unsigned char)t[k])) { all_ws = false; break; }
            if (all_ws) continue;
        } else if (cn->comp.display == AW_DISP_NONE || (cn->tag && aw_is_skip_tag(cn->tag))) {
            continue;
        }
        children[ccnt++] = c;
    }
    if (ccnt == 0) return;

    if (st->flex_dir == 1) { /* column */
        for (int i = 0; i < ccnt; i++) {
            aw_dom_node_t *cn = &lc->tab->nodes[children[i]];
            int bi0 = lc->tab->box_count;
            int y0 = lc->cur_y;
            aw_layout_node(lc, children[i], depth + 1);
            aw_inline_flush(lc);
            uint8_t al = (!cn->is_text && cn->comp.align_self) ? (uint8_t)(cn->comp.align_self == 4 ? AW_ALIGN_STRETCH : cn->comp.align_self) : st->align_items;
            if ((al == AW_ALIGN_CENTER || al == AW_ALIGN_END) && lc->tab->box_count > bi0) {
                int min_x = 99999, max_x = -99999;
                for (int k = bi0; k < lc->tab->box_count; k++) {
                    if (lc->tab->boxes[k].x < min_x) min_x = lc->tab->boxes[k].x;
                    if (lc->tab->boxes[k].x + lc->tab->boxes[k].w > max_x) max_x = lc->tab->boxes[k].x + lc->tab->boxes[k].w;
                }
                int cw = max_x - min_x;
                if (cw > 0 && cw < avail) {
                    int dx = (al == AW_ALIGN_CENTER) ? (avail - cw) / 2 : (avail - cw);
                    aw_shift_boxes(lc->tab, bi0, lc->tab->box_count, dx, 0);
                }
            }
            if (lc->cur_y > y0 && i + 1 < ccnt) lc->cur_y += rgap;
        }
        return;
    }

    /* Row flex with wrapping, flex-grow, flex-basis, justify-content, align-items, align-self, auto-margin push */
    int pref[64], grow[64];
    int total_pref = 0, total_grow = 0;
    for (int i = 0; i < ccnt; i++) {
        aw_dom_node_t *cn = &lc->tab->nodes[children[i]];
        if (!cn->is_text && (cn->comp.set_mask & AW_CSS_SET_FLEX_BASIS)) {
            pref[i] = cn->comp.flex_basis_pct > 0 ? (avail * cn->comp.flex_basis_pct) / 100 : cn->comp.flex_basis_px;
            if (pref[i] < 16) pref[i] = 16;
        } else {
            pref[i] = aw_estimate_pref_width(lc->tab, children[i], lc->zoom, avail, 0);
        }
        grow[i] = cn->is_text ? 0 : (int)cn->comp.flex_grow;
        total_pref += pref[i];
        total_grow += grow[i];
    }
    int total_gaps = gap * (ccnt - 1);

    int row_start = 0;
    while (row_start < ccnt) {
        int row_end = row_start;
        int row_w = 0;
        int row_grow = 0;
        while (row_end < ccnt) {
            int add_g = (row_end > row_start) ? gap : 0;
            if (st->flex_wrap && row_end > row_start && row_w + add_g + pref[row_end] > avail) break;
            row_w += add_g + pref[row_end];
            row_grow += grow[row_end];
            row_end++;
        }
        int rcnt = row_end - row_start;
        int extra = avail - row_w;
        int item_w[64];
        for (int i = 0; i < rcnt; i++) {
            int idx = row_start + i;
            if (extra > 0 && row_grow > 0) {
                item_w[i] = pref[idx] + (extra * grow[idx]) / row_grow;
            } else if (extra < 0 && row_w > total_gaps && !st->flex_wrap) {
                int avail_no_gap = avail - gap * (rcnt - 1);
                if (avail_no_gap < rcnt * 24) avail_no_gap = rcnt * 24;
                int sum_p = 0;
                for (int k = 0; k < rcnt; k++) sum_p += pref[row_start + k];
                item_w[i] = sum_p > 0 ? (pref[idx] * avail_no_gap) / sum_p : (avail_no_gap / rcnt);
            } else {
                item_w[i] = pref[idx];
            }
        }
        int used = gap * (rcnt - 1);
        for (int i = 0; i < rcnt; i++) used += item_w[i];
        int rem = avail - used;
        /* Check for margin-left: auto push inside flex row (classic navbar right-align) */
        int auto_push_idx = -1;
        if (rem > 0) {
            for (int i = 0; i < rcnt; i++) {
                aw_dom_node_t *cn = &lc->tab->nodes[children[row_start + i]];
                if (!cn->is_text && (cn->comp.mar_auto_mask & AW_MAR_AUTO_LEFT)) {
                    auto_push_idx = i;
                    break;
                }
            }
        }
        int cx = el;
        int extra_gap = 0;
        if (rem > 0 && auto_push_idx < 0) {
            if (st->justify == AW_JUSTIFY_CENTER) cx += rem / 2;
            else if (st->justify == AW_JUSTIFY_END) cx += rem;
            else if (st->justify == AW_JUSTIFY_BETWEEN && rcnt > 1) extra_gap = rem / (rcnt - 1);
            else if (st->justify == AW_JUSTIFY_AROUND && rcnt > 0) {
                extra_gap = rem / rcnt;
                cx += extra_gap / 2;
            } else if (st->justify == AW_JUSTIFY_EVENLY && rcnt > 0) {
                extra_gap = rem / (rcnt + 1);
                cx += extra_gap;
            }
        }
        (void)total_pref; (void)total_grow;
        int row_y0 = lc->cur_y;
        int row_h = 0;
        int bstart[64], bend[64], ih[64];
        for (int i = 0; i < rcnt; i++) {
            if (i == auto_push_idx && rem > 0) cx += rem;
            aw_layout_ctx_t sub = *lc;
            sub.left = cx;
            sub.right = cx + item_w[i];
            sub.line_x = cx;
            sub.cur_y = row_y0;
            sub.line_cnt = 0;
            sub.line_h = 0;
            sub.line_has_non_ws = false;
            sub.float_l_w = sub.float_r_w = 0;
            bstart[i] = lc->tab->box_count;
            aw_dom_node_t *fn = &lc->tab->nodes[children[row_start + i]];
            uint8_t saved_disp = fn->is_text ? 0 : fn->comp.display;
            if (!fn->is_text && fn->comp.display == AW_DISP_INLINE &&
                ((fn->comp.set_mask & (AW_CSS_SET_BG | AW_CSS_SET_GRADIENT | AW_CSS_SET_BOX_SHADOW |
                                       AW_CSS_SET_BORDER_T | AW_CSS_SET_BORDER_R | AW_CSS_SET_BORDER_B | AW_CSS_SET_BORDER_L |
                                       AW_CSS_SET_WIDTH | AW_CSS_SET_HEIGHT | AW_CSS_SET_PAD_L | AW_CSS_SET_PAD_R)) != 0)) {
                fn->comp.display = AW_DISP_INLINE_BLOCK;
            }
            aw_layout_node(&sub, children[row_start + i], depth + 1);
            aw_inline_flush(&sub);
            if (!fn->is_text) fn->comp.display = saved_disp;
            bend[i] = lc->tab->box_count;
            ih[i] = sub.cur_y - row_y0;
            if (ih[i] > row_h) row_h = ih[i];
            lc->img_fetched = sub.img_fetched;
            if (sub.max_y > lc->max_y) lc->max_y = sub.max_y;
            cx += item_w[i] + gap + extra_gap;
        }
        for (int i = 0; i < rcnt; i++) {
            aw_dom_node_t *cn = &lc->tab->nodes[children[row_start + i]];
            uint8_t al = (!cn->is_text && cn->comp.align_self) ? (uint8_t)(cn->comp.align_self == 4 ? AW_ALIGN_STRETCH : cn->comp.align_self) : st->align_items;
            if (al == AW_ALIGN_CENTER || al == AW_ALIGN_END) {
                int dy = (al == AW_ALIGN_CENTER) ? (row_h - ih[i]) / 2 : (row_h - ih[i]);
                if (dy > 0) aw_shift_boxes(lc->tab, bstart[i], bend[i], 0, dy);
            }
        }
        lc->cur_y = row_y0 + row_h + (row_end < ccnt ? rgap : 0);
        if (lc->cur_y > lc->max_y) lc->max_y = lc->cur_y;
        row_start = row_end;
    }
}

static void aw_layout_grid(aw_layout_ctx_t *lc, int node_idx, const aw_css_style_t *st, int depth) {
    aw_dom_node_t *dn = &lc->tab->nodes[node_idx];
    int gap = st->gap_px > 0 ? st->gap_px : 8;
    int rgap = st->row_gap_px > 0 ? st->row_gap_px : gap;
    int avail = lc->right - lc->left;
    int cols = st->grid_cols >= 1 ? st->grid_cols : 2;
    if (st->grid_auto_fit && st->grid_min_px >= 40) {
        int fit = (avail + gap) / (st->grid_min_px + gap);
        if (fit < 1) fit = 1;
        if (fit > 12) fit = 12;
        cols = fit;
    }
    if (cols > 12) cols = 12;

    int col_w[12], col_x[12];
    int total_fr = 0;
    for (int k = 0; k < cols; k++) {
        int fr = (k < 8 && st->grid_fr[k] > 0) ? (int)st->grid_fr[k] : 1;
        total_fr += fr;
    }
    if (total_fr < 1) total_fr = cols;
    int track_avail = avail - gap * (cols - 1);
    if (track_avail < cols * 40) track_avail = cols * 40;
    int xacc = lc->left;
    for (int k = 0; k < cols; k++) {
        int fr = (k < 8 && st->grid_fr[k] > 0) ? (int)st->grid_fr[k] : 1;
        col_x[k] = xacc;
        col_w[k] = (track_avail * fr) / total_fr;
        if (k == cols - 1) col_w[k] = (lc->left + avail) - xacc;
        if (col_w[k] < 24) col_w[k] = 24;
        xacc += col_w[k] + gap;
    }

    int children[64], ccnt = 0;
    for (int c = dn->first_child; c >= 0 && ccnt < 64; c = lc->tab->nodes[c].next_sibling) {
        if (lc->tab->nodes[c].is_text) continue;
        if (lc->tab->nodes[c].comp.display == AW_DISP_NONE) continue;
        children[ccnt++] = c;
    }
    int i = 0;
    while (i < ccnt) {
        int row_y0 = lc->cur_y;
        int row_h = 0;
        int col = 0;
        while (i < ccnt && col < cols) {
            aw_dom_node_t *cn = &lc->tab->nodes[children[i]];
            int span = (cn->comp.grid_col_span >= 1) ? cn->comp.grid_col_span : 1;
            if (span > cols - col) span = cols - col;
            if (col > 0 && span > cols - col) break;
            int cw = 0;
            for (int s = 0; s < span; s++) cw += col_w[col + s] + (s > 0 ? gap : 0);
            aw_layout_ctx_t sub = *lc;
            sub.left = col_x[col];
            sub.right = col_x[col] + cw;
            sub.line_x = sub.left;
            sub.cur_y = row_y0;
            sub.line_cnt = 0;
            sub.line_h = 0;
            sub.line_has_non_ws = false;
            sub.float_l_w = sub.float_r_w = 0;
            aw_layout_node(&sub, children[i], depth + 1);
            aw_inline_flush(&sub);
            int h = sub.cur_y - row_y0;
            if (h > row_h) row_h = h;
            lc->img_fetched = sub.img_fetched;
            if (sub.max_y > lc->max_y) lc->max_y = sub.max_y;
            col += span;
            i++;
        }
        lc->cur_y = row_y0 + row_h + (i < ccnt ? rgap : 0);
        if (lc->cur_y > lc->max_y) lc->max_y = lc->cur_y;
    }
}

static void aw_collect_table_rows(aw_tab_t *tab, int node_idx, int *rows, int *rcnt, int max_r) {
    for (int c = tab->nodes[node_idx].first_child; c >= 0 && *rcnt < max_r; c = tab->nodes[c].next_sibling) {
        aw_dom_node_t *cn = &tab->nodes[c];
        if (cn->is_text || !cn->tag) continue;
        if (strcasecmp(cn->tag, "tr") == 0) rows[(*rcnt)++] = c;
        else if (strcasecmp(cn->tag, "thead") == 0 || strcasecmp(cn->tag, "tbody") == 0 ||
                 strcasecmp(cn->tag, "tfoot") == 0) {
            aw_collect_table_rows(tab, c, rows, rcnt, max_r);
        }
    }
}

static void aw_layout_table(aw_layout_ctx_t *lc, int node_idx, int depth) {
    aw_tab_t *tab = lc->tab;
    int rows[128], rcnt = 0;
    aw_collect_table_rows(tab, node_idx, rows, &rcnt, 128);
    if (rcnt == 0) return;

    int table_w = lc->right - lc->left;
    int max_cols = 1;
    int col_pref[32];
    memset(col_pref, 0, sizeof(col_pref));

    /* Pass 1: measure preferred column widths across up to 24 sample rows */
    int sample_r = rcnt < 24 ? rcnt : 24;
    for (int r = 0; r < sample_r; r++) {
        int col = 0;
        for (int c = tab->nodes[rows[r]].first_child; c >= 0 && col < 32; c = tab->nodes[c].next_sibling) {
            aw_dom_node_t *cn = &tab->nodes[c];
            if (cn->is_text || !cn->tag || (strcasecmp(cn->tag, "td") != 0 && strcasecmp(cn->tag, "th") != 0)) continue;
            int span = cn->colspan > 1 ? cn->colspan : 1;
            if (span == 1) {
                int pw = aw_estimate_pref_width(tab, c, lc->zoom, table_w, 0) + 12;
                if (cn->comp.set_mask & AW_CSS_SET_WIDTH) {
                    if (cn->comp.width_pct > 0) {
                        int pct_w = (table_w * cn->comp.width_pct) / 100;
                        if (pct_w > pw) pw = pct_w;
                    } else if (cn->comp.width_px > 0 && cn->comp.width_px > pw) {
                        pw = cn->comp.width_px;
                    }
                }
                if (pw > col_pref[col]) col_pref[col] = pw;
            }
            col += span;
        }
        if (col > max_cols) max_cols = col;
    }
    if (max_cols > 32) max_cols = 32;

    int sum_pref = 0;
    for (int i = 0; i < max_cols; i++) {
        if (col_pref[i] < 24) col_pref[i] = 24;
        sum_pref += col_pref[i];
    }
    int col_w[32];
    int assigned = 0;
    for (int i = 0; i < max_cols; i++) {
        if (sum_pref <= table_w) {
            col_w[i] = col_pref[i] + (table_w - sum_pref) / max_cols;
        } else {
            col_w[i] = (col_pref[i] * table_w) / sum_pref;
            if (col_w[i] < 24) col_w[i] = 24;
        }
        assigned += col_w[i];
    }
    if (assigned > 0 && max_cols > 0 && assigned != table_w) {
        col_w[max_cols - 1] += (table_w - assigned);
        if (col_w[max_cols - 1] < 20) col_w[max_cols - 1] = 20;
    }

    /* Pass 2: recursively lay out every cell with full block+inline engine */
    for (int r = 0; r < rcnt; r++) {
        aw_dom_node_t *rn = &tab->nodes[rows[r]];
        uint8_t row_align = (rn->comp.set_mask & AW_CSS_SET_ALIGN) ? rn->comp.align : lc->align;
        int row_y0 = lc->cur_y;
        int row_h = 0;
        int col = 0;
        int cx = lc->left;
        int row_bg_bi = -1;
        if ((rn->comp.set_mask & AW_CSS_SET_BG) && (rn->comp.bg >> 24) > 0) {
            aw_layout_box_t *rb = aw_push_box(lc->app, tab, lc->left, row_y0, table_w, 16, rows[r]);
            if (rb) {
                row_bg_bi = tab->box_count - 1;
                rb->flags |= AW_BOX_HAS_BG;
                rb->bg = rn->comp.bg;
            }
        }
        for (int c = rn->first_child; c >= 0 && col < max_cols; c = tab->nodes[c].next_sibling) {
            aw_dom_node_t *cn = &tab->nodes[c];
            if (cn->is_text || !cn->tag || (strcasecmp(cn->tag, "td") != 0 && strcasecmp(cn->tag, "th") != 0)) continue;
            int span = cn->colspan > 1 ? cn->colspan : 1;
            if (col + span > max_cols) span = max_cols - col;
            int cw = 0;
            for (int k = 0; k < span; k++) cw += col_w[col + k];
            int pad_l = cn->comp.pad_left ? cn->comp.pad_left : 4;
            int pad_r = cn->comp.pad_right ? cn->comp.pad_right : 4;
            int pad_t = cn->comp.pad_top ? cn->comp.pad_top : 3;
            int pad_b = cn->comp.pad_bottom ? cn->comp.pad_bottom : 3;
            int cell_bg_bi = -1;
            if (((cn->comp.set_mask & AW_CSS_SET_BG) && (cn->comp.bg >> 24) > 0) ||
                cn->comp.border_top || cn->comp.border_bottom || cn->comp.border_left || cn->comp.border_right) {
                aw_layout_box_t *cb = aw_push_box(lc->app, tab, cx, row_y0, cw, 16, c);
                if (cb) {
                    cell_bg_bi = tab->box_count - 1;
                    aw_box_apply_style(cb, &cn->comp, tab->page_fg);
                }
            }
            aw_layout_ctx_t sub = *lc;
            sub.left = cx + pad_l;
            sub.right = cx + cw - pad_r;
            if (sub.right < sub.left + 16) sub.right = sub.left + 16;
            sub.line_x = sub.left;
            sub.cur_y = row_y0 + pad_t;
            sub.line_cnt = 0;
            sub.line_h = 0;
            sub.line_has_non_ws = false;
            sub.float_l_w = sub.float_r_w = 0;
            sub.fg = (cn->comp.set_mask & AW_CSS_SET_FG) ? cn->comp.fg : lc->fg;
            sub.font_px = cn->comp.font_px ? cn->comp.font_px : lc->font_px;
            sub.font_flags = (uint16_t)(lc->font_flags | cn->comp.font_flags);
            sub.align = (cn->comp.set_mask & AW_CSS_SET_ALIGN) ? cn->comp.align : row_align;
            for (int ch = cn->first_child; ch >= 0; ch = tab->nodes[ch].next_sibling) {
                aw_layout_node(&sub, ch, depth + 1);
            }
            aw_inline_flush(&sub);
            int ch_h = (sub.cur_y - row_y0) + pad_b;
            if (ch_h < 18) ch_h = 18;
            if (ch_h > row_h) row_h = ch_h;
            if (cell_bg_bi >= 0) tab->boxes[cell_bg_bi].h = ch_h;
            lc->img_fetched = sub.img_fetched;
            cx += cw;
            col += span;
        }
        if (row_bg_bi >= 0) tab->boxes[row_bg_bi].h = row_h;
        lc->cur_y = row_y0 + row_h;
        if (lc->cur_y > lc->max_y) lc->max_y = lc->cur_y;
    }
}

static void aw_layout_node(aw_layout_ctx_t *lc, int node_idx, int depth) {
    aw_tab_t *tab = lc->tab;
    if (depth > 48 || node_idx < 0 || node_idx >= tab->node_count || tab->box_count >= aw_cap_boxes(lc->app)) {
        return;
    }
    aw_dom_node_t *dn = &tab->nodes[node_idx];
    if (dn->is_text) {
        if (dn->text && dn->text[0]) {
            aw_emit_inline_text(lc, dn->text, dn->text_len ? dn->text_len : strlen(dn->text), node_idx, NULL);
        }
        return;
    }
    const char *tag = dn->tag ? dn->tag : "";
    if (aw_is_skip_tag(tag)) return;
    if (strcasecmp(tag, "br") == 0) {
        int prev_cnt = lc->line_cnt;
        aw_inline_flush(lc);
        if (prev_cnt == 0) lc->cur_y += aw_scaled_px((int)lc->font_px, lc->zoom) + 4;
        return;
    }
    const aw_css_style_t *st = &dn->comp;
    if (st->display == AW_DISP_NONE || st->visibility_hidden) return;

    /* Save inherited inline state */
    uint32_t old_fg = lc->fg;
    uint16_t old_px = lc->font_px;
    uint16_t old_ff = lc->font_flags;
    uint8_t  old_al = lc->align;
    uint8_t  old_lst = lc->list_style_type;
    int16_t  old_lcnt = lc->list_counter;
    int8_t   old_ls = lc->letter_spacing;
    int8_t   old_tsx = lc->text_shadow_x, old_tsy = lc->text_shadow_y;
    uint32_t old_tsc = lc->text_shadow_color;
    int32_t  old_cx0 = lc->clip_x0, old_cy0 = lc->clip_y0, old_cx1 = lc->clip_x1, old_cy1 = lc->clip_y1;
    const char *old_href = lc->href;

    if (st->set_mask & AW_CSS_SET_FG) lc->fg = st->fg;
    if (st->set_mask & AW_CSS_SET_FONT_PX) lc->font_px = st->font_px;
    else if (strcasecmp(tag, "h1") == 0 || strcasecmp(tag, "h2") == 0 || strcasecmp(tag, "h3") == 0 ||
             strcasecmp(tag, "small") == 0) lc->font_px = st->font_px;
    if (st->font_flags & AW_FONT_BOLD) lc->font_flags |= AW_FONT_BOLD;
    else if (st->set_mask & AW_CSS_SET_FONT_BOLD) lc->font_flags &= (uint16_t)~AW_FONT_BOLD;
    if (st->font_flags & AW_FONT_ITALIC) lc->font_flags |= AW_FONT_ITALIC;
    else if (st->set_mask & AW_CSS_SET_FONT_ITALIC) lc->font_flags &= (uint16_t)~AW_FONT_ITALIC;
    if (st->font_flags & AW_FONT_MONO) { lc->font_flags |= AW_FONT_MONO; lc->font_flags &= (uint16_t)~AW_FONT_SERIF; }
    if (st->font_flags & AW_FONT_SERIF) { lc->font_flags |= AW_FONT_SERIF; lc->font_flags &= (uint16_t)~AW_FONT_MONO; }
    if (st->font_flags & AW_FONT_PRE) lc->font_flags |= AW_FONT_PRE;
    if (st->font_flags & AW_FONT_NOWRAP) lc->font_flags |= AW_FONT_NOWRAP;
    if (st->set_mask & AW_CSS_SET_TEXT_XFORM) {
        lc->font_flags &= (uint16_t)~(AW_FONT_UPPERCASE | AW_FONT_LOWERCASE | AW_FONT_CAPITALIZE);
        lc->font_flags |= (uint16_t)(st->font_flags & (AW_FONT_UPPERCASE | AW_FONT_LOWERCASE | AW_FONT_CAPITALIZE));
    }
    if (st->font_flags & AW_FONT_UNDERLINE) { lc->font_flags |= AW_FONT_UNDERLINE; lc->font_flags &= (uint16_t)~AW_FONT_NO_UNDERLINE; }
    if (st->font_flags & AW_FONT_NO_UNDERLINE) { lc->font_flags |= AW_FONT_NO_UNDERLINE; lc->font_flags &= (uint16_t)~AW_FONT_UNDERLINE; }
    if (st->font_flags & AW_FONT_OVERLINE) lc->font_flags |= AW_FONT_OVERLINE;
    if (st->font_flags & AW_FONT_STRIKE) lc->font_flags |= AW_FONT_STRIKE;
    if (st->set_mask & AW_CSS_SET_LETTER_SP) lc->letter_spacing = st->letter_spacing;
    if (st->set_mask & AW_CSS_SET_TEXT_SHADOW) {
        lc->text_shadow_color = st->text_shadow_color;
        lc->text_shadow_x = st->text_shadow_x;
        lc->text_shadow_y = st->text_shadow_y;
    }
    if (st->set_mask & AW_CSS_SET_ALIGN) lc->align = st->align;
    else if (strcasecmp(tag, "center") == 0) lc->align = 1;
    if (st->set_mask & AW_CSS_SET_LIST_STYLE) lc->list_style_type = st->list_style_type;
    if (strcasecmp(tag, "ol") == 0) {
        lc->list_style_type = (st->set_mask & AW_CSS_SET_LIST_STYLE) ? st->list_style_type : AW_LIST_DECIMAL;
        lc->list_counter = 0;
    } else if (strcasecmp(tag, "ul") == 0) {
        lc->list_style_type = (st->set_mask & AW_CSS_SET_LIST_STYLE) ? st->list_style_type : AW_LIST_DISC;
        lc->list_counter = 0;
    }
    if (strcasecmp(tag, "a") == 0 && dn->href && dn->href[0]) {
        lc->href = dn->href;
        if (!(st->set_mask & AW_CSS_SET_FG)) lc->fg = tab->page_link;
        if (!(st->font_flags & AW_FONT_NO_UNDERLINE)) lc->font_flags |= AW_FONT_UNDERLINE;
    }

    /* HTML5 <video>, <audio>, and <picture> elements */
    if (strcasecmp(tag, "video") == 0) {
        aw_layout_media(lc, node_idx, st, AW_MEDIA_VIDEO);
        goto restore;
    }
    if (strcasecmp(tag, "audio") == 0) {
        aw_layout_media(lc, node_idx, st, AW_MEDIA_AUDIO);
        goto restore;
    }
    if (strcasecmp(tag, "picture") == 0) {
        const char *best_src = NULL;
        int img_child = -1;
        for (int c = dn->first_child; c >= 0; c = tab->nodes[c].next_sibling) {
            aw_dom_node_t *cn = &tab->nodes[c];
            if (cn->is_text || !cn->tag) continue;
            if (strcasecmp(cn->tag, "source") == 0 && cn->src && cn->src[0]) {
                const char *tp = cn->script_type ? cn->script_type : "";
                if (!best_src || strcasestr(tp, "webp") || strcasestr(tp, "svg") ||
                    strcasestr(tp, "png") || strcasestr(tp, "gif")) {
                    best_src = cn->src;
                }
            } else if (strcasecmp(cn->tag, "img") == 0) {
                img_child = c;
            }
        }
        if (img_child >= 0) {
            const char *saved = tab->nodes[img_child].src;
            if (best_src) tab->nodes[img_child].src = best_src;
            aw_layout_node(lc, img_child, depth + 1);
            tab->nodes[img_child].src = saved;
        }
        goto restore;
    }
    if (strcasecmp(tag, "source") == 0) goto restore;

    /* Inline replaced elements / form controls */
    if (strcasecmp(tag, "img") == 0 || strcasecmp(tag, "svg") == 0 ||
        strcasecmp(tag, "input") == 0 || strcasecmp(tag, "button") == 0 ||
        strcasecmp(tag, "select") == 0) {
        if (st->display == AW_DISP_BLOCK) aw_inline_flush(lc);
        aw_layout_inline_control(lc, node_idx, st);
        if (st->display == AW_DISP_BLOCK) aw_inline_flush(lc);
        goto restore;
    }

    /* Horizontal rule */
    if (strcasecmp(tag, "hr") == 0) {
        aw_inline_flush(lc);
        lc->cur_y += 6;
        aw_layout_box_t *b = aw_push_box(lc->app, tab, aw_eff_left(lc), lc->cur_y,
                                         aw_eff_right(lc) - aw_eff_left(lc), 2, node_idx);
        if (b) {
            b->flags |= AW_BOX_HAS_BG | AW_BOX_HR;
            b->bg = (st->set_mask & AW_CSS_SET_BORDER_COLOR) ? st->border_color : 0xFF94A3B8U;
        }
        lc->cur_y += 8;
        goto restore;
    }

    /* Inline-block element (e.g. nav pills, badges, cards-in-row) */
    if (st->display == AW_DISP_INLINE_BLOCK || st->display == AW_DISP_INLINE_FLEX) {
        int max_w = aw_eff_right(lc) - aw_eff_left(lc);
        int iw = (st->width_px > 0) ? st->width_px : aw_estimate_pref_width(tab, node_idx, lc->zoom, max_w, 0);
        if (iw > max_w) iw = max_w;
        int pad_l = st->pad_left, pad_r = st->pad_right, pad_t = st->pad_top, pad_b = st->pad_bottom;
        int bl = st->border_left, br = st->border_right, bt = st->border_top, bb = st->border_bottom;
        int bg_bi = -1;
        if (((st->set_mask & AW_CSS_SET_BG) && (st->bg >> 24) > 0) ||
            (st->set_mask & AW_CSS_SET_GRADIENT) ||
            (st->set_mask & AW_CSS_SET_BOX_SHADOW) || bl || br || bt || bb) {
            aw_layout_box_t *bgb = aw_push_box(lc->app, tab, lc->line_x, lc->cur_y, iw, 20, node_idx);
            if (bgb) { bg_bi = tab->box_count - 1; aw_box_apply_style(bgb, st, lc->fg); }
        }
        int bi0 = tab->box_count;
        aw_layout_ctx_t sub = *lc;
        sub.left = 0; sub.right = iw - pad_l - pad_r - bl - br;
        if (sub.right < 16) sub.right = 16;
        sub.line_x = 0; sub.cur_y = 0; sub.line_cnt = 0; sub.line_h = 0; sub.line_has_non_ws = false;
        sub.float_l_w = sub.float_r_w = 0;
        if (st->display == AW_DISP_INLINE_FLEX) aw_layout_flex(&sub, node_idx, st, depth + 1);
        else {
            for (int c = dn->first_child; c >= 0; c = tab->nodes[c].next_sibling) aw_layout_node(&sub, c, depth + 1);
            aw_inline_flush(&sub);
        }
        int ih = sub.cur_y + pad_t + pad_b + bt + bb;
        if (st->height_px > 0 && ih < st->height_px) ih = st->height_px;
        if (st->min_height_px > 0 && ih < st->min_height_px) ih = st->min_height_px;
        if (ih < 18 && !(st->set_mask & AW_CSS_SET_HEIGHT)) ih = 18;
        if (ih < 4) ih = 4;
        int bi1 = tab->box_count;
        int target_x = lc->line_x;
        int target_y = lc->cur_y;
        if (lc->line_cnt > 0 && lc->line_x + iw + st->mar_left + st->mar_right > aw_eff_right(lc)) {
            aw_inline_flush(lc);
            target_x = aw_eff_left(lc);
            target_y = lc->cur_y;
        }
        target_x += st->mar_left;
        if (st->position == AW_POS_RELATIVE) {
            if (st->set_mask & AW_CSS_SET_POS_LEFT) target_x += st->pos_left;
            else if (st->set_mask & AW_CSS_SET_POS_RIGHT) target_x -= st->pos_right;
            if (st->set_mask & AW_CSS_SET_POS_TOP) target_y += st->pos_top;
            else if (st->set_mask & AW_CSS_SET_POS_BOTTOM) target_y -= st->pos_bottom;
        }
        if (bg_bi >= 0) {
            tab->boxes[bg_bi].x = target_x;
            tab->boxes[bg_bi].y = target_y;
            tab->boxes[bg_bi].w = iw;
            tab->boxes[bg_bi].h = ih;
        }
        aw_shift_boxes(tab, bi0, bi1, target_x + pad_l + bl, target_y + pad_t + bt);
        lc->line_x = target_x + iw + st->mar_right;
        if (ih > lc->line_h) lc->line_h = ih;
        if (lc->line_cnt < AW_MAX_LINE_ITEMS) {
            lc->line_items[lc->line_cnt].box_idx = bg_bi;
            lc->line_items[lc->line_cnt].child_bi0 = bi0;
            lc->line_items[lc->line_cnt].child_bi1 = bi1;
            lc->line_items[lc->line_cnt].w = iw;
            lc->line_items[lc->line_cnt].h = ih;
            lc->line_cnt++;
        }
        lc->img_fetched = sub.img_fetched;
        lc->line_has_non_ws = true;
        goto restore;
    }

    /* Regular inline element (<span>, <a>, <b>, <i>, <code>, <label>, etc.) */
    if (st->display == AW_DISP_INLINE) {
        if (st->mar_left > 0 && lc->line_cnt > 0) lc->line_x += st->mar_left;
        for (int c = dn->first_child; c >= 0; c = tab->nodes[c].next_sibling) {
            aw_layout_node(lc, c, depth + 1);
        }
        if (st->mar_right > 0 && lc->line_cnt > 0) lc->line_x += st->mar_right;
        goto restore;
    }

    /* Block-level element */
    aw_inline_flush(lc);

    /* Out-of-flow position: absolute / fixed (placed without advancing sibling flow) */
    if (st->position == AW_POS_ABSOLUTE || st->position == AW_POS_FIXED) {
        int avail = lc->right - lc->left;
        int pw = (st->width_px > 0) ? st->width_px : ((st->width_pct > 0) ? (avail * st->width_pct) / 100 : (avail / 2));
        if (pw > avail) pw = avail;
        if (pw < 32) pw = 32;
        int px = (st->set_mask & AW_CSS_SET_POS_LEFT) ? (lc->left + st->pos_left)
               : ((st->set_mask & AW_CSS_SET_POS_RIGHT) ? (lc->right - pw - st->pos_right) : lc->left);
        int py = (st->set_mask & AW_CSS_SET_POS_TOP) ? (lc->cur_y + st->pos_top) : lc->cur_y;
        int bg_bi = -1;
        if (((st->set_mask & AW_CSS_SET_BG) && (st->bg >> 24) > 0) ||
            (st->set_mask & AW_CSS_SET_GRADIENT) ||
            (st->set_mask & AW_CSS_SET_BOX_SHADOW) ||
            st->border_top || st->border_right || st->border_bottom || st->border_left) {
            aw_layout_box_t *bgb = aw_push_box(lc->app, tab, px, py, pw, 20, node_idx);
            if (bgb) { bg_bi = tab->box_count - 1; aw_box_apply_style(bgb, st, lc->fg); }
        }
        aw_layout_ctx_t sub = *lc;
        sub.left = px + st->border_left + st->pad_left;
        sub.right = px + pw - st->border_right - st->pad_right;
        if (sub.right < sub.left + 16) sub.right = sub.left + 16;
        sub.line_x = sub.left;
        sub.cur_y = py + st->border_top + st->pad_top;
        sub.line_cnt = 0; sub.line_h = 0; sub.line_has_non_ws = false;
        for (int c = dn->first_child; c >= 0; c = tab->nodes[c].next_sibling) aw_layout_node(&sub, c, depth + 1);
        aw_inline_flush(&sub);
        int ph = (sub.cur_y - py) + st->pad_bottom + st->border_bottom;
        if (st->height_px > 0 && ph < st->height_px) ph = st->height_px;
        if (bg_bi >= 0) tab->boxes[bg_bi].h = ph > 2 ? ph : 2;
        if (py + ph > lc->max_y) lc->max_y = py + ph;
        lc->img_fetched = sub.img_fetched;
        goto restore;
    }

    /* Clear floats */
    if (st->clear_mode == AW_CLEAR_LEFT || st->clear_mode == AW_CLEAR_BOTH) {
        if (lc->cur_y < lc->float_l_end) lc->cur_y = lc->float_l_end;
    }
    if (st->clear_mode == AW_CLEAR_RIGHT || st->clear_mode == AW_CLEAR_BOTH) {
        if (lc->cur_y < lc->float_r_end) lc->cur_y = lc->float_r_end;
    }

    /* Float left / right box */
    if (st->float_mode == AW_FLOAT_LEFT || st->float_mode == AW_FLOAT_RIGHT) {
        int avail = lc->right - lc->left;
        int fw = aw_compute_box_width(st, avail / 2 > 120 ? avail / 2 : avail);
        int fx = (st->float_mode == AW_FLOAT_LEFT) ? lc->left : (lc->right - fw);
        int fy = lc->cur_y;
        aw_layout_ctx_t sub = *lc;
        sub.left = fx + st->pad_left;
        sub.right = fx + fw - st->pad_right;
        sub.line_x = sub.left;
        sub.cur_y = fy + st->pad_top;
        sub.line_cnt = 0; sub.line_h = 0; sub.line_has_non_ws = false;
        for (int c = dn->first_child; c >= 0; c = tab->nodes[c].next_sibling) aw_layout_node(&sub, c, depth + 1);
        aw_inline_flush(&sub);
        int fh = sub.cur_y - fy + st->pad_bottom;
        if (st->float_mode == AW_FLOAT_LEFT) { lc->float_l_w = fw + 8; lc->float_l_end = fy + fh; }
        else { lc->float_r_w = fw + 8; lc->float_r_end = fy + fh; }
        if (fy + fh > lc->max_y) lc->max_y = fy + fh;
        lc->img_fetched = sub.img_fetched;
        goto restore;
    }

    int el = aw_eff_left(lc);
    int er = aw_eff_right(lc);
    int pad_t = st->pad_top, pad_r = st->pad_right, pad_b = st->pad_bottom, pad_l = st->pad_left;
    int bt = st->border_top, br = st->border_right, bb = st->border_bottom, bl = st->border_left;
    int avail_w = er - el - (st->mar_auto_mask ? 0 : (st->mar_left + st->mar_right));
    if (avail_w < 32) avail_w = 32;
    int box_w = aw_compute_box_width(st, avail_w);
    if ((st->set_mask & AW_CSS_SET_BOX_SIZING) && st->box_sizing == 0 && (st->set_mask & AW_CSS_SET_WIDTH)) {
        int exp_w = box_w + pad_l + pad_r + bl + br;
        if (exp_w <= er - el) box_w = exp_w;
    }
    int box_x = el + ((st->mar_auto_mask & AW_MAR_AUTO_LEFT) ? 0 : st->mar_left);

    /* Horizontal centering via margin: auto! */
    if ((st->mar_auto_mask & AW_MAR_AUTO_LEFT) && (st->mar_auto_mask & AW_MAR_AUTO_RIGHT) && box_w < er - el) {
        box_x = el + ((er - el) - box_w) / 2;
    } else if ((st->mar_auto_mask & AW_MAR_AUTO_LEFT) && box_w < er - el) {
        box_x = er - box_w;
    } else if (old_al == 1 && box_w < er - el && !(st->set_mask & AW_CSS_SET_WIDTH)) {
        box_x = el;
    }

    if (st->mar_top > 0) lc->cur_y += st->mar_top;
    int box_y = lc->cur_y;
    int rel_bi0 = tab->box_count;

    /* Reserve background/border/shadow box if visible */
    int bg_bi = -1;
    bool has_bg = (((st->set_mask & AW_CSS_SET_BG) && (st->bg >> 24) > 0) ||
                   ((st->set_mask & AW_CSS_SET_GRADIENT) && (st->bg2 >> 24) > 0)) &&
                  strcasecmp(tag, "html") != 0 && strcasecmp(tag, "body") != 0;
    bool has_sh = ((st->set_mask & AW_CSS_SET_BOX_SHADOW) && (st->shadow_color >> 24) > 0);
    bool has_bdr = (bt || br || bb || bl);
    if (has_bg || has_bdr || has_sh) {
        aw_layout_box_t *bgb = aw_push_box(lc->app, tab, box_x, box_y, box_w, 16, node_idx);
        if (bgb) {
            bg_bi = tab->box_count - 1;
            aw_box_apply_style(bgb, st, lc->fg);
            if (lc->clip_y1 > lc->clip_y0) {
                bgb->clip_x0 = lc->clip_x0; bgb->clip_y0 = lc->clip_y0;
                bgb->clip_x1 = lc->clip_x1; bgb->clip_y1 = lc->clip_y1;
            }
        }
    }

    int old_left = lc->left, old_right = lc->right, old_lx = lc->line_x;
    lc->left = box_x + bl + pad_l;
    lc->right = box_x + box_w - br - pad_r;
    if (lc->right < lc->left + 20) lc->right = lc->left + 20;
    lc->line_x = lc->left;
    lc->cur_y = box_y + bt + pad_t;
    if (st->set_mask & AW_CSS_SET_TEXT_INDENT) lc->pending_indent = st->text_indent;

    /* Activate overflow: hidden clip region at the padding edge when bounded */
    if (st->overflow_hidden && st->height_px > 0) {
        int nx0 = box_x + bl;
        int ny0 = box_y + bt;
        int nx1 = box_x + box_w - br;
        int ny1 = box_y + st->height_px - bb;
        if (lc->clip_y1 > lc->clip_y0) {
            if (lc->clip_x0 > nx0) nx0 = lc->clip_x0;
            if (lc->clip_y0 > ny0) ny0 = lc->clip_y0;
            if (lc->clip_x1 > lc->clip_x0 && lc->clip_x1 < nx1) nx1 = lc->clip_x1;
            if (lc->clip_y1 < ny1) ny1 = lc->clip_y1;
        }
        lc->clip_x0 = nx0; lc->clip_y0 = ny0;
        lc->clip_x1 = nx1; lc->clip_y1 = ny1;
    }

    /* List item marker (bullet / circle / square / decimal / lower-alpha / upper-alpha) */
    if (strcasecmp(tag, "li") == 0 && !st->list_style_none) {
        bool parent_no_list = (dn->parent >= 0 && tab->nodes[dn->parent].comp.list_style_none);
        if (!parent_no_list) {
            uint8_t lt = (st->set_mask & AW_CSS_SET_LIST_STYLE) ? st->list_style_type : old_lst;
            lc->list_counter++;
            char mk[16];
            if (lt == AW_LIST_DECIMAL) snprintf(mk, sizeof(mk), "%d. ", (int)lc->list_counter);
            else if (lt == AW_LIST_LOWER_ALPHA) snprintf(mk, sizeof(mk), "%c. ", (char)('a' + ((lc->list_counter - 1) % 26)));
            else if (lt == AW_LIST_UPPER_ALPHA) snprintf(mk, sizeof(mk), "%c. ", (char)('A' + ((lc->list_counter - 1) % 26)));
            else if (lt == AW_LIST_SQUARE) strcpy(mk, "\xE2\x96\xAA ");
            else if (lt == AW_LIST_CIRCLE) strcpy(mk, "\xE2\x97\xA6 ");
            else strcpy(mk, "\xE2\x80\xA2 ");
            aw_emit_inline_text(lc, mk, strlen(mk), node_idx, NULL);
        }
    }

    if (st->display == AW_DISP_FLEX) {
        aw_layout_flex(lc, node_idx, st, depth + 1);
    } else if (st->display == AW_DISP_GRID) {
        aw_layout_grid(lc, node_idx, st, depth + 1);
    } else if (strcasecmp(tag, "table") == 0 || st->display == AW_DISP_TABLE) {
        aw_layout_table(lc, node_idx, depth + 1);
    } else {
        for (int c = dn->first_child; c >= 0; c = tab->nodes[c].next_sibling) {
            aw_layout_node(lc, c, depth + 1);
        }
    }
    aw_inline_flush(lc);

    lc->cur_y += pad_b + bb;
    if (st->overflow_hidden && st->height_px > 0) {
        lc->cur_y = box_y + st->height_px;
    } else if (st->height_px > 0 && lc->cur_y - box_y < st->height_px) {
        lc->cur_y = box_y + st->height_px;
    }
    if (st->min_height_px > 0 && lc->cur_y - box_y < st->min_height_px) {
        lc->cur_y = box_y + st->min_height_px;
    }
    /* Vertically center content when line-height fills a fixed-height box (e.g. avatar badge) */
    if (st->height_px > 0 && st->line_height_px >= st->height_px - bt - bb - 8) {
        int cbi0 = (bg_bi >= 0) ? (bg_bi + 1) : rel_bi0;
        if (tab->box_count > cbi0) {
            int min_y = 999999, max_y = -999999;
            for (int k = cbi0; k < tab->box_count; k++) {
                if (tab->boxes[k].y < min_y) min_y = tab->boxes[k].y;
                if (tab->boxes[k].y + tab->boxes[k].h > max_y) max_y = tab->boxes[k].y + tab->boxes[k].h;
            }
            int inner_h = st->height_px - bt - bb;
            int content_h = max_y - min_y;
            if (content_h > 0 && content_h < inner_h) {
                int target_top = box_y + bt + (inner_h - content_h) / 2;
                int dy = target_top - min_y;
                if (dy != 0) aw_shift_boxes(tab, cbi0, tab->box_count, 0, dy);
            }
        }
    }
    if (bg_bi >= 0) {
        int bh = lc->cur_y - box_y;
        tab->boxes[bg_bi].h = bh > 2 ? bh : 2;
    }
    /* Apply position: relative visual offset without shifting flow */
    if (st->position == AW_POS_RELATIVE) {
        int dx = 0, dy = 0;
        if (st->set_mask & AW_CSS_SET_POS_LEFT) dx = st->pos_left;
        else if (st->set_mask & AW_CSS_SET_POS_RIGHT) dx = -st->pos_right;
        if (st->set_mask & AW_CSS_SET_POS_TOP) dy = st->pos_top;
        else if (st->set_mask & AW_CSS_SET_POS_BOTTOM) dy = -st->pos_bottom;
        if (dx || dy) aw_shift_boxes(tab, rel_bi0, tab->box_count, dx, dy);
    }
    if (st->mar_bottom > 0) lc->cur_y += st->mar_bottom;
    if (lc->cur_y > lc->max_y) lc->max_y = lc->cur_y;

    lc->left = old_left;
    lc->right = old_right;
    lc->line_x = old_lx;

restore:
    lc->fg = old_fg;
    lc->font_px = old_px;
    lc->font_flags = old_ff;
    lc->align = old_al;
    lc->list_style_type = old_lst;
    lc->list_counter = (strcasecmp(tag, "li") == 0) ? lc->list_counter : old_lcnt;
    lc->letter_spacing = old_ls;
    lc->text_shadow_x = old_tsx;
    lc->text_shadow_y = old_tsy;
    lc->text_shadow_color = old_tsc;
    lc->clip_x0 = old_cx0; lc->clip_y0 = old_cy0;
    lc->clip_x1 = old_cx1; lc->clip_y1 = old_cy1;
    lc->href = old_href;
}

static void aw_collect_image_urls(aw_tab_t *tab, int node_idx, const char **urls, int *cnt, int max_cnt) {
    if (node_idx < 0 || node_idx >= tab->node_count || *cnt >= max_cnt) return;
    const aw_dom_node_t *n = &tab->nodes[node_idx];
    if (n->is_text) return;
    if (n->comp.display == AW_DISP_NONE || (n->tag && aw_is_skip_tag(n->tag))) return;
    if (n->tag && n->src && n->src[0] && strncasecmp(n->src, "data:", 5) != 0) {
        bool want = false;
        if (strcasecmp(n->tag, "img") == 0 && !aw_is_spacer_img(n)) want = true;
        else if (strcasecmp(n->tag, "source") == 0 || strcasecmp(n->tag, "video") == 0 ||
                 strcasecmp(n->tag, "audio") == 0) want = true;
        if (want) {
            char full[AW_MAX_URL];
            aw_resolve_url(tab->url, n->src, full, sizeof(full));
            if (strncasecmp(full, "http://", 7) == 0 || strncasecmp(full, "https://", 8) == 0) {
                urls[(*cnt)++] = aw_arena_strdup(&tab->layout_arena, full);
            }
        }
    }
    for (int c = n->first_child; c >= 0 && *cnt < max_cnt; c = tab->nodes[c].next_sibling) {
        aw_collect_image_urls(tab, c, urls, cnt, max_cnt);
    }
}

void aw_layout_tab(aw_app_t *app, aw_tab_t *tab, int view_w) {
    if (!tab) return;
    aw_tab_shed_layout(tab);
    if (view_w < 240) view_w = AW_DEFAULT_W;
    tab->layout_vw = view_w;

    uint32_t t0 = aw_parse_now_ms();
    /* Compute styles for all element nodes (hash-bucketed, fast!) */
    for (int i = 0; i < tab->node_count; i++) {
        if (!tab->nodes[i].is_text) aw_compute_style(tab, i, view_w, &tab->nodes[i].comp);
    }

    int body = aw_dom_find_selector(tab, "body");
    if (body < 0) body = 0;
    uint32_t t1 = aw_parse_now_ms();

    /* Prefetch visible HTTP(S) page images & media (capped at 16) */
    int max_imgs = (app && app->max_page_imgs > 0) ? app->max_page_imgs : 16;
    if (max_imgs > 16) max_imgs = 16;
    if (app && max_imgs > 0) {
        const char *img_urls[16];
        int img_cnt = 0;
        aw_collect_image_urls(tab, body, img_urls, &img_cnt, max_imgs);
        if (img_cnt > 0) aw_net_prefetch_batch(app, img_urls, img_cnt);
    }
    uint32_t t2 = aw_parse_now_ms();

    aw_layout_ctx_t lc;
    memset(&lc, 0, sizeof(lc));
    lc.app = app;
    lc.tab = tab;
    lc.vw = view_w;
    lc.zoom = (app && app->zoom_pct >= 80 && app->zoom_pct <= 150) ? app->zoom_pct : 100;
    lc.left = 12;
    lc.right = view_w - 22;
    lc.line_x = lc.left;
    lc.cur_y = 8;
    lc.max_y = 8;
    lc.max_imgs = max_imgs;
    bool is_local_page = (tab->url[0] && (strncasecmp(tab->url, "file://", 7) == 0 ||
                          strstr(tab->url, "://10.0.2.2") != NULL ||
                          strstr(tab->url, "://127.0.0.1") != NULL ||
                          strstr(tab->url, "://localhost") != NULL));
    lc.img_deadline_ms = t2 + (is_local_page ? 120000U : 14000U);
    lc.fg = tab->page_fg;
    lc.font_px = 14;
    aw_layout_node(&lc, body, 0);
    aw_inline_flush(&lc);
    uint32_t t3 = aw_parse_now_ms();

    if (app && app->perf_stats) {
        fprintf(stderr, "[AMIGAWEB-LAYOUT] style_ms=%u pf_ms=%u tree_ms=%u imgs=%d\n",
                (unsigned)(t1 - t0), (unsigned)(t2 - t1), (unsigned)(t3 - t2), lc.img_fetched);
        fflush(stderr);
    }

    if (tab->box_count > 0) {
        int nchunks = (tab->box_count + AW_BOX_CHUNK - 1) / AW_BOX_CHUNK;
        int32_t *cmin = (int32_t *)aw_arena_alloc(&tab->layout_arena, (size_t)nchunks * sizeof(int32_t));
        int32_t *cmax = (int32_t *)aw_arena_alloc(&tab->layout_arena, (size_t)nchunks * sizeof(int32_t));
        if (cmin && cmax) {
            for (int c = 0; c < nchunks; c++) {
                int i0 = c * AW_BOX_CHUNK;
                int i1 = i0 + AW_BOX_CHUNK;
                if (i1 > tab->box_count) i1 = tab->box_count;
                int32_t mny = tab->boxes[i0].y;
                int32_t mxy = tab->boxes[i0].y + tab->boxes[i0].h;
                for (int i = i0 + 1; i < i1; i++) {
                    int32_t by0 = tab->boxes[i].y;
                    int32_t by1 = by0 + tab->boxes[i].h;
                    if (by0 < mny) mny = by0;
                    if (by1 > mxy) mxy = by1;
                }
                cmin[c] = mny;
                cmax[c] = mxy;
            }
            tab->chunk_min_y = cmin;
            tab->chunk_max_y = cmax;
            tab->chunk_count = nchunks;
        }
    }

    tab->content_h = lc.max_y + 24;
    tab->layout_valid = true;
}

void aw_dom_dump(aw_tab_t *tab) {
    if (!tab) return;
    printf("[AMIGAWEB-DOM] title='%s' nodes=%d rules=%d boxes=%d vars=%d\n",
           tab->title, tab->node_count, tab->rule_count, tab->box_count, tab->var_count);
    for (int i = 0; i < tab->box_count && i < 64; i++) {
        aw_layout_box_t *b = &tab->boxes[i];
        printf("  box[%d] (%d,%d %dx%d) fl=0x%x ff=0x%x fg=#%06x txt='%.96s'\n",
               i, b->x, b->y, b->w, b->h, b->flags, b->font_flags, b->fg & 0xFFFFFFU, b->text ? b->text : "");
    }
    fflush(stdout);
}
