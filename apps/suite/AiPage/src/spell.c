#include "ap.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* UK English Spell Checker for AiPage 2.0 (MC68060-friendly single-arena loader):
 *   - Loads Dictionaries/English_UK.dict (derived from wbritish/SCOWL) + Dictionaries/User.dict
 *   - Built-in core UK English fallback lexicon so checking works even without external files
 *   - Explicitly rejects US-only spellings and prioritises direct US -> UK suggestions
 *   - Supports both Live (in-work red wavy underlines) and Post-Work (manual scan + dialog) modes
 */

static const char *const k_core_uk[] = {
    "a","about","above","across","act","action","active","add","added","address",
    "advanced","aeroplane","after","again","against","aipage","all","allow","almost",
    "also","aluminium","always","amiga","amigaos","among","amongst","an","analyse",
    "analysed","analysing","and","another","any","app","application","are","area",
    "arexx","around","article","as","ask","at","auto","autumn","available","back",
    "backup","bar","basic","be","because","been","before","behaviour","below","best",
    "better","between","bezier","big","bilinear","binary","bitmap","block","blocks",
    "blue","body","bold","border","both","bottom","box","boxes","break","bring",
    "brochure","brochures","buffer","build","built","button","by","byline","call",
    "callout","can","cancelled","cancelling","caption","case","catalogue","centimetre",
    "centre","centred","centres","centring","cff","change","chapter","char","character",
    "characters","check","checker","checking","cheque","choose","classic","clean",
    "clear","click","clickable","clip","clipart","clipboard","clone","close","code",
    "colour","coloured","colourful","colours","column","columns","command","commands",
    "common","compact","compatible","complete","compugraphic","computer","config",
    "consistent","contains","content","contents","continuation","copy","correct",
    "correction","count","create","created","crimson","crop","cross","csv","cubic",
    "current","cursor","custom","customise","customised","cut","data","datatype",
    "datatypes","date","decimal","default","defence","define","delete","deleted",
    "demo","demonstrates","design","desktop","device","dialogue","dictionary","direct",
    "directly","directory","disk","display","divider","dock","docked","doc","document",
    "documents","docx","double","down","dpi","draft","drag","dragging","draw","drawer",
    "drawing","drive","dtp","each","edit","editable","editing","edition","editor",
    "embedded","emblem","empty","enable","end","engine","english","enhanced","enter",
    "entry","error","errors","even","every","example","exec","exit","export","extra",
    "extras","fast","favour","favourite","favourites","feature","features","fibre",
    "field","fields","file","files","fill","filtering","final","find","first","fit",
    "fixed","flavour","flow","font","fonts","footer","for","form","format","formatted",
    "formatting","fpu","frame","frames","free","from","front","full","function",
    "gadget","general","get","give","global","go","gold","good","graphic","graphics",
    "green","grey","grid","group","guide","guides","hand","hard","hardware","has",
    "have","header","headers","headline","help","here","high","highlight","holiday",
    "home","honour","how","humour","hyphen","hyphenation","icon","icons","iff","ilbm",
    "image","images","import","in","inch","inches","include","indent","index","info",
    "inheritance","inline","inner","insert","inserted","install","intellifont",
    "interface","into","intuition","is","it","italic","item","items","its","jewellery",
    "join","justification","justified","justify","kerb","kerning","key","keyboard",
    "kickstart","kilometre","kind","known","label","labour","landscape","language",
    "large","last","layout","layouts","leading","learnt","left","letter","level",
    "library","licence","light","line","lines","link","linked","list","litre","live",
    "load","loaded","local","lock","locked","loma","long","look","lookup","loop",
    "lorry","lower","machine","macro","macros","magazine","magazines","main","make",
    "manual","many","margin","margins","mark","markers","marks","master","masthead",
    "match","maths","may","measure","memory","menu","menus","merge","message","metre",
    "millimetre","mode","modern","modified","mop","more","motorola","mouse","move",
    "multi","multiple","name","native","navigation","navigator","navy","need",
    "neighbour","new","newsletter","newsletters","next","no","non","normal","not",
    "note","number","numbers","object","objects","oblique","odd","of","off","offence",
    "on","one","only","open","opentype","optimise","optimised","option","options","or",
    "orange","order","organise","organised","organisation","other","otf","outline",
    "outlines","output","oval","over","overflow","overlay","own","page","pages",
    "palette","pan","paper","paragraph","paragraphs","paste","pasteboard","path","pdf",
    "pen","percent","perfect","petrol","pic","picture","pictures","pixel","pixels",
    "place","plain","point","points","portrait","position","post","postscript","power",
    "powered","practise","precision","preferences","prefs","present","press","preview",
    "previews","print","printer","printing","processor","professional","program",
    "programme","programmes","project","publication","publications","publisher","pull",
    "pure","purple","queue","quick","quit","quote","range","rasterizer","ratio",
    "razor","read","ready","real","realise","realised","reborn","recognise",
    "recognised","record","red","reference","release","remove","rename","rendered",
    "replace","report","requester","resize","resolution","return","rich","right",
    "room","round","rounded","rtg","rtf","rule","ruler","rulers","rules","run",
    "sample","sans","save","saved","scale","scaled","scaling","scanline","screen",
    "script","scroll","scrollbar","scrollbars","seamlessly","search","second",
    "section","select","selected","selection","selector","send","sentence","serif",
    "set","setting","settings","setup","shaded","shape","shapes","sharing","sharp",
    "sheet","short","shortcut","shortcuts","show","showcase","side","sidebar","simple",
    "single","size","small","snaking","snap","soft","softsans","softserif","software",
    "sort","space","spaced","spacing","spec","special","specimen","spell","speller",
    "spelling","spelt","square","stalls","standard","start","state","statistics",
    "stats","status","stop","store","story","strike","strikethrough","string","strip",
    "studio","style","styles","subhead","subscript","suggest","suggestion",
    "suggestions","superscript","supersampled","support","supported","switching",
    "system","tab","tabbed","table","tabs","tag","tags","target","template",
    "templates","test","text","than","that","the","theatre","their","them","then",
    "there","thesaurus","these","they","this","those","through","time","title","to",
    "toggle","tool","toolbar","toolbars","toolbox","tools","tooltype","tooltypes",
    "top","topaz","total","tracking","travelled","travelling","truetype","try","ttf",
    "type","types","typeset","typography","tyre","uk","underline","undo","unified",
    "unit","units","unlock","untitled","up","update","upper","use","used","user",
    "using","value","variable","vector","version","vertical","view","welcome","well",
    "when","where","which","while","whilst","white","whole","width","window","windows",
    "with","within","without","word","words","work","workbench","workspace","wrap",
    "write","writer","writing","written","wysiwyg","yes","you","your","zone","zoom",
    NULL
};

/* Explicit US-only spellings rejected in UK English mode, paired with UK replacements */
static const struct { const char *us; const char *uk; } k_us_to_uk[] = {
    { "airplane",      "aeroplane"      },
    { "aluminum",      "aluminium"      },
    { "analyze",       "analyse"        },
    { "analyzed",      "analysed"       },
    { "analyzes",      "analyses"       },
    { "analyzing",     "analysing"      },
    { "apologize",     "apologise"      },
    { "armor",         "armour"         },
    { "artifact",      "artefact"       },
    { "behavior",      "behaviour"      },
    { "behaviors",     "behaviours"     },
    { "canceled",      "cancelled"      },
    { "canceling",     "cancelling"     },
    { "catalog",       "catalogue"      },
    { "catalogs",      "catalogues"     },
    { "center",        "centre"         },
    { "centered",      "centred"        },
    { "centering",     "centring"       },
    { "centers",       "centres"        },
    { "centimeter",    "centimetre"     },
    { "color",         "colour"         },
    { "colored",       "coloured"       },
    { "colorful",      "colourful"      },
    { "coloring",      "colouring"      },
    { "colors",        "colours"        },
    { "customize",     "customise"      },
    { "customized",    "customised"     },
    { "customizing",   "customising"    },
    { "defense",       "defence"        },
    { "dialog",        "dialogue"       },
    { "dialogs",       "dialogues"      },
    { "endeavor",      "endeavour"      },
    { "favor",         "favour"         },
    { "favorite",      "favourite"      },
    { "favorites",     "favourites"     },
    { "fiber",         "fibre"          },
    { "flavor",        "flavour"        },
    { "fulfill",       "fulfil"         },
    { "gray",          "grey"           },
    { "grays",         "greys"          },
    { "harbor",        "harbour"        },
    { "honor",         "honour"         },
    { "honored",       "honoured"       },
    { "humor",         "humour"         },
    { "jewelry",       "jewellery"      },
    { "kilometer",     "kilometre"      },
    { "labor",         "labour"         },
    { "liter",         "litre"          },
    { "liters",        "litres"         },
    { "meter",         "metre"          },
    { "meters",        "metres"         },
    { "millimeter",    "millimetre"     },
    { "modeling",      "modelling"      },
    { "neighbor",      "neighbour"      },
    { "neighbors",     "neighbours"     },
    { "offense",       "offence"        },
    { "optimize",      "optimise"       },
    { "optimized",     "optimised"      },
    { "optimizing",    "optimising"     },
    { "organization",  "organisation"   },
    { "organize",      "organise"       },
    { "organized",     "organised"      },
    { "organizing",    "organising"     },
    { "parlor",        "parlour"        },
    { "realize",       "realise"        },
    { "realized",      "realised"       },
    { "realizing",     "realising"      },
    { "recognize",     "recognise"      },
    { "recognized",    "recognised"     },
    { "recognizing",   "recognising"    },
    { "rumor",         "rumour"         },
    { "skeptic",       "sceptic"        },
    { "specialize",    "specialise"     },
    { "summarize",     "summarise"      },
    { "theater",       "theatre"        },
    { "theaters",      "theatres"       },
    { "traveled",      "travelled"      },
    { "traveling",     "travelling"     },
    { "tumor",         "tumour"         },
    { "valor",         "valour"         },
    { "vapor",         "vapour"         },
    { "vigor",         "vigour"         },
    { NULL, NULL }
};

/* Single-allocation arena for fast MC68060 dictionary lookup */
static char   *s_dict_arena = NULL;
static char  **s_dict_words = NULL;
static int     s_dict_count = 0;

static char   *s_user_words[256];
static int     s_user_count = 0;
static char   *s_ign_words[256];
static int     s_ign_count = 0;
static int     s_spell_ready = 0;

static int cmp_str_ptr(const void *a, const void *b)
{
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static void to_lower_clean(const char *in, int len, char *out, size_t cap)
{
    int i, o = 0;
    for (i = 0; i < len && (size_t)(o + 1) < cap; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalpha(c)) out[o++] = (char)tolower(c);
    }
    out[o] = '\0';
}

static int load_dict_arena(const char *path)
{
    FILE *fp = fopen(path, "rb");
    long sz;
    char *arena, *p, *end;
    int lines = 0, idx = 0;
    if (!fp) return 0;
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(fp); return 0; }
    arena = (char *)malloc((size_t)sz + 2);
    if (!arena) { fclose(fp); return 0; }
    if (fread(arena, 1, (size_t)sz, fp) != (size_t)sz) { free(arena); fclose(fp); return 0; }
    fclose(fp);
    arena[sz] = '\n';
    arena[sz + 1] = '\0';

    for (p = arena; p < arena + sz; p++) {
        if (*p == '\n') lines++;
    }
    s_dict_words = (char **)malloc((size_t)(lines + 2) * sizeof(char *));
    if (!s_dict_words) { free(arena); return 0; }

    p = arena;
    end = arena + sz;
    while (p < end) {
        char *nl = strchr(p, '\n');
        char *w = p;
        if (!nl) nl = end;
        *nl = '\0';
        if (nl > w && nl[-1] == '\r') nl[-1] = '\0';
        if (*w && isalpha((unsigned char)*w)) {
            char *q;
            for (q = w; *q; q++) *q = (char)tolower((unsigned char)*q);
            s_dict_words[idx++] = w;
        }
        p = nl + 1;
    }
    qsort(s_dict_words, (size_t)idx, sizeof(char *), cmp_str_ptr);
    s_dict_arena = arena;
    s_dict_count = idx;
    return idx;
}

static void load_user_dict(const char *path)
{
    FILE *fp = fopen(path, "rb");
    char line[64];
    if (!fp) return;
    while (fgets(line, sizeof(line), fp) && s_user_count < 256) {
        char clean[48];
        to_lower_clean(line, (int)strlen(line), clean, sizeof(clean));
        if (clean[0]) {
            s_user_words[s_user_count] = (char *)malloc(strlen(clean) + 1);
            if (s_user_words[s_user_count]) strcpy(s_user_words[s_user_count++], clean);
        }
    }
    fclose(fp);
}

void ap_spell_init(const char *dict_dir)
{
    char path[256];
    int loaded = 0;
    if (s_spell_ready) return;
    s_spell_ready = 1;
    if (dict_dir && dict_dir[0]) {
        snprintf(path, sizeof(path), "%s/English_UK.dict", dict_dir);
        loaded = load_dict_arena(path);
        snprintf(path, sizeof(path), "%s/User.dict", dict_dir);
        load_user_dict(path);
    }
    if (!loaded) loaded = load_dict_arena("Dictionaries/English_UK.dict");
#ifdef __AMIGA__
    if (!loaded) loaded = load_dict_arena("PROGDIR:Dictionaries/English_UK.dict");
#endif
    if (!loaded) loaded = load_dict_arena("support/Dictionaries/English_UK.dict");
    if (s_user_count == 0) {
        load_user_dict("Dictionaries/User.dict");
#ifdef __AMIGA__
        if (s_user_count == 0) load_user_dict("PROGDIR:Dictionaries/User.dict");
#endif
        if (s_user_count == 0) load_user_dict("support/Dictionaries/User.dict");
    }
}

void ap_spell_shutdown(void)
{
    int i;
    free(s_dict_arena); s_dict_arena = NULL;
    free(s_dict_words); s_dict_words = NULL;
    s_dict_count = 0;
    for (i = 0; i < s_user_count; i++) { free(s_user_words[i]); s_user_words[i] = NULL; }
    s_user_count = 0;
    for (i = 0; i < s_ign_count; i++) { free(s_ign_words[i]); s_ign_words[i] = NULL; }
    s_ign_count = 0;
    s_spell_ready = 0;
}

int ap_spell_dict_count(void)
{
    return s_dict_count;
}

const char *ap_spell_us_to_uk(const char *word)
{
    char low[48];
    int i;
    if (!word) return NULL;
    to_lower_clean(word, (int)strlen(word), low, sizeof(low));
    for (i = 0; k_us_to_uk[i].us; i++) {
        if (strcmp(low, k_us_to_uk[i].us) == 0) return k_us_to_uk[i].uk;
    }
    return NULL;
}

static int in_sorted_dict(const char *low)
{
    int lo = 0, hi = s_dict_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        int c = strcmp(low, s_dict_words[mid]);
        if (c == 0) return 1;
        if (c < 0) hi = mid - 1;
        else lo = mid + 1;
    }
    return 0;
}

int ap_spell_check_word(const char *word, int len)
{
    char low[48];
    int i, all_upper = 1;
    if (!word || len <= 1) return 1;
    if (len >= 46) return 1;

    /* Ignore acronyms (e.g. PDF, DOCX, IFF, ILBM, AGA, RTG, DPI) and tokens with digits */
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)word[i];
        if (isdigit(c)) return 1;
        if (islower(c)) all_upper = 0;
    }
    if (all_upper && len <= 6) return 1;

    to_lower_clean(word, len, low, sizeof(low));
    if (strlen(low) <= 1) return 1;

    /* User-learned and session-ignored words override everything */
    for (i = 0; i < s_user_count; i++) if (strcmp(low, s_user_words[i]) == 0) return 1;
    for (i = 0; i < s_ign_count; i++)  if (strcmp(low, s_ign_words[i]) == 0)  return 1;

    /* Reject explicit US-only spellings in UK English mode */
    if (ap_spell_us_to_uk(low) != NULL) return 0;

    /* Check external UK dictionary arena */
    if (s_dict_count > 0 && in_sorted_dict(low)) return 1;

    /* Check built-in core UK lexicon */
    for (i = 0; k_core_uk[i]; i++) {
        if (strcmp(low, k_core_uk[i]) == 0) return 1;
    }

    /* Simple plural / past-tense fallback against core/dict */
    {
        size_t l = strlen(low);
        if (l > 3 && low[l - 1] == 's') {
            char stem[48];
            memcpy(stem, low, l - 1); stem[l - 1] = '\0';
            if (!ap_spell_us_to_uk(stem) &&
                ((s_dict_count > 0 && in_sorted_dict(stem)) || ap_spell_check_word(stem, (int)(l - 1)))) {
                return 1;
            }
        }
    }
    return 0;
}

static int edit_dist_max2(const char *a, const char *b)
{
    int la = (int)strlen(a), lb = (int)strlen(b);
    int d[34][34];
    int i, j;
    if (abs(la - lb) > 2 || la > 32 || lb > 32) return 99;
    for (i = 0; i <= la; i++) d[i][0] = i;
    for (j = 0; j <= lb; j++) d[0][j] = j;
    for (i = 1; i <= la; i++) {
        for (j = 1; j <= lb; j++) {
            int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            int v = d[i - 1][j] + 1;
            if (d[i][j - 1] + 1 < v) v = d[i][j - 1] + 1;
            if (d[i - 1][j - 1] + cost < v) v = d[i - 1][j - 1] + cost;
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] &&
                d[i - 2][j - 2] + 1 < v) {
                v = d[i - 2][j - 2] + 1;
            }
            d[i][j] = v;
        }
    }
    return d[la][lb];
}

int ap_spell_suggest(const char *word, char out[][48], int max_out)
{
    char low[48];
    const char *uk;
    int cnt = 0, i;
    if (!word || !out || max_out <= 0) return 0;
    to_lower_clean(word, (int)strlen(word), low, sizeof(low));
    if (!low[0]) return 0;

    /* 1. Direct US -> UK replacement always goes first */
    uk = ap_spell_us_to_uk(low);
    if (uk && cnt < max_out) {
        fw_strlcpy(out[cnt++], uk, 48);
    }

    /* 2. Distance-1 and distance-2 matches from built-in core UK lexicon */
    for (i = 0; k_core_uk[i] && cnt < max_out; i++) {
        if (edit_dist_max2(low, k_core_uk[i]) <= 1) {
            int dup = 0, k;
            for (k = 0; k < cnt; k++) if (strcmp(out[k], k_core_uk[i]) == 0) dup = 1;
            if (!dup) fw_strlcpy(out[cnt++], k_core_uk[i], 48);
        }
    }

    /* 3. Distance-1 matches from external UK dictionary (same starting letter for 68060 speed) */
    if (s_dict_count > 0 && cnt < max_out) {
        for (i = 0; i < s_dict_count && cnt < max_out; i++) {
            const char *cand = s_dict_words[i];
            if (cand[0] != low[0]) continue;
            if (edit_dist_max2(low, cand) <= 1) {
                int dup = 0, k;
                for (k = 0; k < cnt; k++) if (strcmp(out[k], cand) == 0) dup = 1;
                if (!dup) fw_strlcpy(out[cnt++], cand, 48);
            }
        }
    }

    /* 4. Distance-2 fallback from core UK lexicon */
    for (i = 0; k_core_uk[i] && cnt < max_out; i++) {
        if (edit_dist_max2(low, k_core_uk[i]) == 2) {
            int dup = 0, k;
            for (k = 0; k < cnt; k++) if (strcmp(out[k], k_core_uk[i]) == 0) dup = 1;
            if (!dup) fw_strlcpy(out[cnt++], k_core_uk[i], 48);
        }
    }
    return cnt;
}

void ap_spell_ignore_word(const char *word)
{
    char low[48];
    if (!word || s_ign_count >= 256) return;
    to_lower_clean(word, (int)strlen(word), low, sizeof(low));
    if (!low[0]) return;
    s_ign_words[s_ign_count] = (char *)malloc(strlen(low) + 1);
    if (s_ign_words[s_ign_count]) strcpy(s_ign_words[s_ign_count++], low);
}

int ap_spell_learn_word(const char *word, const char *user_dict_path)
{
    char low[48];
    FILE *fp;
    if (!word || s_user_count >= 256) return 0;
    to_lower_clean(word, (int)strlen(word), low, sizeof(low));
    if (!low[0]) return 0;
    s_user_words[s_user_count] = (char *)malloc(strlen(low) + 1);
    if (s_user_words[s_user_count]) strcpy(s_user_words[s_user_count++], low);
    if (user_dict_path && user_dict_path[0]) {
        fp = fopen(user_dict_path, "ab");
        if (fp) { fprintf(fp, "%s\n", low); fclose(fp); }
    }
    return 1;
}

int ap_spell_find_next(const ApDocument *doc, int start_page, int start_box, int start_off, ApSpellHit *out)
{
    int p, bi;
    if (!doc || !out) return 0;
    memset(out, 0, sizeof(*out));
    for (p = start_page; p < doc->page_count; p++) {
        const ApPage *pg = &doc->pages[p];
        int b0 = (p == start_page) ? start_box : 0;
        for (bi = b0; bi < pg->box_count; bi++) {
            const ApBox *b = &pg->boxes[bi];
            int pos;
            if (b->type != AP_BOX_TEXT || !b->text || b->text_len <= 0) continue;
            pos = (p == start_page && bi == start_box) ? start_off : 0;
            while (pos < b->text_len) {
                while (pos < b->text_len && !isalpha((unsigned char)b->text[pos])) pos++;
                int ws = pos;
                while (pos < b->text_len && isalpha((unsigned char)b->text[pos])) pos++;
                int wl = pos - ws;
                if (wl > 1 && !ap_spell_check_word(b->text + ws, wl)) {
                    int cp = wl < 47 ? wl : 47;
                    out->page_idx = p;
                    out->box_idx  = bi;
                    out->box_id   = b->id;
                    out->offset   = ws;
                    out->length   = wl;
                    memcpy(out->word, b->text + ws, (size_t)cp);
                    out->word[cp] = '\0';
                    out->sugg_count = ap_spell_suggest(out->word, out->suggs, 5);
                    return 1;
                }
            }
        }
    }
    return 0;
}

int ap_spell_count_document_errors(const ApDocument *doc)
{
    ApSpellHit hit;
    int cnt = 0, p = 0, bi = 0, off = 0;
    while (ap_spell_find_next(doc, p, bi, off, &hit)) {
        cnt++;
        p = hit.page_idx;
        bi = hit.box_idx;
        off = hit.offset + hit.length;
    }
    return cnt;
}
