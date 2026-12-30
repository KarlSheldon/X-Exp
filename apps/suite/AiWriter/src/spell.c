#include "fw.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const fw_core_words[] = {
    "a","about","above","across","act","action","active","add","added","address",
    "advanced","aeroplane","after","again","against","aiwiter","all","allow","almost",
    "also","aluminium","always","amiga","amigaos","among","amongst","an","analyse",
    "analysed","and","another","any","app","application","are","area","arexx","around",
    "as","ask","at","attach","attached","auto","autumn","available","back","backup",
    "bar","basic","be","because","been","before","behaviour","below","best","better",
    "between","big","binary","biscuit","bitmap","block","blue","body","bold","border",
    "both","bottom","box","break","bring","buffer","build","built","button","by","call",
    "can","cancelled","cancelling","capital","caps","case","catalogue","centimetre",
    "centre","centred","centres","centring","cff","change","chapter","char","character",
    "characters","check","checker","cheque","choose","classic","clean","clear","click",
    "clip","clipart","clipboard","close","code","colour","coloured","colourful",
    "colours","column","columns","command","commands","common","compact","compatible",
    "complete","computer","config","contains","content","copy","correct","count",
    "create","created","crop","cross","csv","current","cursor","custom","customise",
    "customised","cut","data","date","decimal","default","defence","define","delete",
    "demo","demote","design","desktop","device","dialogue","dictionary","direct",
    "directory","disk","display","dock","docked","doc","document","documents","docx",
    "double","down","dpi","draft","drag","dragging","draw","drawer","drawing","drive",
    "each","edit","editing","editor","embedded","empty","enable","end","engine",
    "english","enter","entry","error","errors","every","example","exec","exit","export",
    "extra","extras","fast","favour","favourite","favourites","feature","features",
    "fibre","field","fields","file","files","fill","final","find","first","fixed",
    "flavour","flow","font","fonts","footer","for","form","format","formatted",
    "formatting","fpu","free","from","front","full","function","gadget","general","get",
    "give","global","go","good","graphic","graphics","green","grey","group","guide",
    "guides","hard","hardware","has","have","header","headers","headline","help","here",
    "high","highlight","holiday","home","honour","hot","how","humour","hyphen",
    "hyphenation","icon","icons","iff","ilbm","image","import","in","inch","inches",
    "include","indent","index","info","inline","insert","inserted","install",
    "intellifont","interface","into","intuition","is","it","italic","item","items",
    "its","jewellery","join","justification","justifications","justified","justify",
    "kerb","kerning","key","keyboard","kickstart","kilometre","kind","known","label",
    "labour","landscape","language","large","last","layout","leading","learnt","left",
    "letter","level","library","licence","light","line","lines","list","litre","load",
    "local","lock","long","look","lookup","lorry","lower","machine","macro","macros",
    "main","make","manual","many","margin","margins","mark","markers","master","match",
    "maths","may","measure","memory","menu","menus","merge","message","metre",
    "millimetre","mode","modern","modified","more","motorola","mouse","move",
    "multiple","name","native","navigation","need","neighbour","new","next","no",
    "normal","not","note","number","numbers","object","objects","oblique","of","off",
    "offence","on","one","only","open","opentype","optimise","optimised","option",
    "options","or","orange","order","organise","organised","organisation","other",
    "otf","outline","outlining","output","oval","over","own","page","pages","palette",
    "paper","paragraph","paragraphs","paste","pasteboard","path","pdf","pen","percent",
    "perfect","petrol","pic","picture","pixel","pixels","place","plain","point",
    "points","portrait","position","postscript","power","practise","preferences",
    "prefs","present","press","preview","print","printer","printing","processor",
    "program","programme","programmes","project","promote","purple","queue","quick",
    "quit","range","read","ready","real","realise","realised","recognise","recognised",
    "record","red","release","remove","rename","replace","report","requester","resize",
    "resolution","return","rich","right","room","round","rounded","rtg","rtf","rule",
    "ruler","rulers","run","sailboat","sample","sans","save","saved","scale","screen",
    "script","scripting","scroll","scrollbar","search","second","section","select",
    "selected","selection","selector","send","sentence","serif","set","setting",
    "settings","setup","shape","shapes","sheet","short","shortcut","shortcuts","show",
    "side","simple","single","size","small","snaking","soft","softsans","softserif",
    "software","sort","space","spaced","spacing","special","spell","speller",
    "spelling","spelt","square","standard","start","state","statistics","stats",
    "status","stop","store","strike","strikethrough","string","strip","style","styles",
    "subhead","subscript","suggest","suggestion","suggestions","superscript","support",
    "supported","system","tab","table","tabs","target","template","test","text","than",
    "that","the","theatre","their","them","then","there","thesaurus","these","they",
    "this","those","through","time","title","to","toggle","tool","toolbar","toolbars",
    "toolbox","tools","tooltype","tooltypes","top","topaz","total","travelled",
    "travelling","truetype","ttf","type","types","tyre","uk","underline","undo","unit",
    "units","unlock","untitled","up","update","upper","use","used","user","using",
    "value","variable","version","vertical","view","welcome","well","when","where",
    "which","while","whilst","white","width","window","windows","with","within",
    "without","word","words","work","workbench","workspace","write","writer","writing",
    "written","wysiwyg","yes","you","your","zone","zoom",
    NULL
};

/* Explicit US-only spellings rejected when checking UK English, paired with UK replacements */
static const struct { const char *us; const char *uk; } fw_us_to_uk[] = {
    { "airplane",      "aeroplane"      },
    { "aluminum",      "aluminium"      },
    { "analyze",       "analyse"        },
    { "analyzed",      "analysed"       },
    { "analyzes",      "analyses"       },
    { "analyzing",     "analysing"      },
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
    { "centimeters",   "centimetres"    },
    { "color",         "colour"         },
    { "colored",       "coloured"       },
    { "colorful",      "colourful"      },
    { "coloring",      "colouring"      },
    { "colors",        "colours"        },
    { "customize",     "customise"      },
    { "customized",    "customised"     },
    { "customizes",    "customises"     },
    { "customizing",   "customising"    },
    { "defense",       "defence"        },
    { "defenses",      "defences"       },
    { "dialog",        "dialogue"       },
    { "dialogs",       "dialogues"      },
    { "favor",         "favour"         },
    { "favored",       "favoured"       },
    { "favorite",      "favourite"      },
    { "favorites",     "favourites"     },
    { "favors",        "favours"        },
    { "fiber",         "fibre"          },
    { "fibers",        "fibres"         },
    { "flavor",        "flavour"        },
    { "flavored",      "flavoured"      },
    { "flavors",       "flavours"       },
    { "gray",          "grey"           },
    { "grays",         "greys"          },
    { "honor",         "honour"         },
    { "honored",       "honoured"       },
    { "honors",        "honours"        },
    { "humor",         "humour"         },
    { "humors",        "humours"        },
    { "jewelry",       "jewellery"      },
    { "kilometer",     "kilometre"      },
    { "kilometers",    "kilometres"     },
    { "labor",         "labour"         },
    { "labored",       "laboured"       },
    { "labors",        "labours"        },
    { "liter",         "litre"          },
    { "liters",        "litres"         },
    { "meter",         "metre"          },
    { "meters",        "metres"         },
    { "millimeter",    "millimetre"     },
    { "millimeters",   "millimetres"    },
    { "neighbor",      "neighbour"      },
    { "neighborhood",  "neighbourhood"  },
    { "neighbors",     "neighbours"     },
    { "offense",       "offence"        },
    { "offenses",      "offences"       },
    { "optimize",      "optimise"       },
    { "optimized",     "optimised"      },
    { "optimizes",     "optimises"      },
    { "optimizing",    "optimising"     },
    { "organization",  "organisation"   },
    { "organizations", "organisations"  },
    { "organize",      "organise"       },
    { "organized",     "organised"      },
    { "organizes",     "organises"      },
    { "organizing",    "organising"     },
    { "realize",       "realise"        },
    { "realized",      "realised"       },
    { "realizes",      "realises"       },
    { "realizing",     "realising"      },
    { "recognize",     "recognise"      },
    { "recognized",    "recognised"     },
    { "recognizes",    "recognises"     },
    { "recognizing",   "recognising"    },
    { "theater",       "theatre"        },
    { "theaters",      "theatres"       },
    { "traveled",      "travelled"      },
    { "traveling",     "travelling"     },
    { NULL,            NULL             }
};

static int cmp_strptr(const void *a, const void *b)
{
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return fw_strcasecmp(sa, sb);
}

static const char *find_uk_replacement(const char *w)
{
    int i;
    if (!w) return NULL;
    for (i = 0; fw_us_to_uk[i].us; i++) {
        if (fw_strcasecmp(fw_us_to_uk[i].us, w) == 0) return fw_us_to_uk[i].uk;
    }
    return NULL;
}

static int is_us_only_word(const char *w)
{
    return find_uk_replacement(w) != NULL;
}

void fw_spell_init(FwSpellDict *d)
{
    memset(d, 0, sizeof(*d));
}

void fw_spell_free(FwSpellDict *d)
{
    int i;
    if (!d) return;
    if (d->word_pool) {
        free(d->word_pool);
    } else {
        for (i = 0; i < d->word_count; i++) free(d->words[i]);
    }
    free(d->words);
    for (i = 0; i < d->user_count; i++) free(d->user_words[i]);
    free(d->user_words);
    for (i = 0; i < d->thes_count; i++) {
        free(d->thes_keys[i]);
        free(d->thes_vals[i]);
    }
    free(d->thes_keys);
    free(d->thes_vals);
    memset(d, 0, sizeof(*d));
}

static void add_word_list(char ***arr, int *cnt, int *cap, const char *w)
{
    char clean[64];
    int n = 0;
    while (*w && n < 63) {
        if (isalpha((unsigned char)*w) || *w == '\'') clean[n++] = (char)tolower((unsigned char)*w);
        w++;
    }
    clean[n] = '\0';
    if (n == 0) return;
    if (*cnt >= *cap) {
        int ncap = *cap ? *cap * 2 : 512;
        char **na = (char **)realloc(*arr, (size_t)ncap * sizeof(char *));
        if (!na) return;
        *arr = na;
        *cap = ncap;
    }
    (*arr)[(*cnt)++] = fw_strdup(clean);
}

static void add_thes_entry(FwSpellDict *d, const char *key, const char *vals)
{
    if (d->thes_count >= d->thes_cap) {
        int ncap = d->thes_cap ? d->thes_cap * 2 : 128;
        char **nk = (char **)realloc(d->thes_keys, (size_t)ncap * sizeof(char *));
        char **nv = (char **)realloc(d->thes_vals, (size_t)ncap * sizeof(char *));
        if (!nk || !nv) {
            if (nk) d->thes_keys = nk;
            if (nv) d->thes_vals = nv;
            return;
        }
        d->thes_keys = nk;
        d->thes_vals = nv;
        d->thes_cap = ncap;
    }
    d->thes_keys[d->thes_count] = fw_strdup(key);
    d->thes_vals[d->thes_count] = fw_strdup(vals);
    d->thes_count++;
}

static void load_core_fallback(FwSpellDict *d)
{
    int i;
    for (i = 0; fw_core_words[i]; i++) {
        add_word_list(&d->words, &d->word_count, &d->word_cap, fw_core_words[i]);
    }
    if (d->thes_count == 0) {
        add_thes_entry(d, "document", "file,manuscript,paper,report,record,draft");
        add_thes_entry(d, "fast", "quick,rapid,swift,speedy,brisk");
        add_thes_entry(d, "clean", "clear,crisp,neat,pure,tidy");
        add_thes_entry(d, "write", "compose,draft,author,record,pen");
        add_thes_entry(d, "edit", "revise,modify,update,amend,polish");
        add_thes_entry(d, "create", "build,produce,make,design,craft");
        add_thes_entry(d, "good", "fine,solid,strong,quality,capable");
        add_thes_entry(d, "new", "fresh,modern,recent,novel,updated");
        add_thes_entry(d, "simple", "easy,plain,clear,direct,straightforward");
        add_thes_entry(d, "power", "strength,force,capability,energy,speed");
    }
}

/* Fast single-allocation dictionary arena loader for Amiga 68060 */
static int load_dict_arena(FwSpellDict *d, const char *dict_path)
{
    FILE *fp;
    long sz;
    size_t nread;
    char *pool, *p;
    int count = 0, cap = 0, sorted = 1;
    const char *prev = NULL;

    fp = fopen(dict_path, "rb");
    if (!fp) return 0;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return 0; }
    sz = ftell(fp);
    if (sz <= 0 || sz > 8L * 1024L * 1024L) { fclose(fp); return 0; }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return 0; }

    pool = (char *)malloc((size_t)sz + 1);
    if (!pool) { fclose(fp); return 0; }
    nread = fread(pool, 1, (size_t)sz, fp);
    fclose(fp);
    pool[nread] = '\0';

    /* Estimate initial pointer array size */
    cap = 1024;
    if (nread > 4096) cap = (int)(nread / 6) + 256;
    d->words = (char **)malloc((size_t)cap * sizeof(char *));
    if (!d->words) { free(pool); return 0; }
    d->word_pool = pool;
    d->word_cap = cap;

    p = pool;
    while (*p) {
        char *start;
        char *dst;
        int len = 0;
        while (*p == '\r' || *p == '\n' || *p == ' ' || *p == '\t') p++;
        if (!*p) break;
        if (*p == '#') {
            while (*p && *p != '\r' && *p != '\n') p++;
            continue;
        }
        start = p;
        dst = p;
        while (*p && *p != '\r' && *p != '\n') {
            unsigned char ch = (unsigned char)*p++;
            if (len < 63) {
                if (ch >= 'A' && ch <= 'Z') {
                    *dst++ = (char)(ch | 0x20);
                    len++;
                } else if ((ch >= 'a' && ch <= 'z') || ch == '\'') {
                    *dst++ = (char)ch;
                    len++;
                }
            }
        }
        if (*p) *p++ = '\0';
        *dst = '\0';
        if (len == 0) continue;
        if (count >= d->word_cap) {
            int ncap = d->word_cap * 2;
            char **na = (char **)realloc(d->words, (size_t)ncap * sizeof(char *));
            if (!na) break;
            d->words = na;
            d->word_cap = ncap;
        }
        if (sorted && prev && strcmp(prev, start) > 0) sorted = 0;
        d->words[count++] = start;
        prev = start;
    }
    d->word_count = count;
    if (!sorted && d->word_count > 1) {
        qsort(d->words, (size_t)d->word_count, sizeof(char *), cmp_strptr);
    }
    return count > 0;
}

int fw_spell_load_files(FwSpellDict *d, const char *dict_path, const char *user_path, const char *thes_path)
{
    FILE *fp;
    char line[512];
    int loaded_any = 0;
    fw_spell_free(d);
    fw_spell_init(d);

    if (dict_path && load_dict_arena(d, dict_path)) {
        loaded_any = 1;
    }
    /* Ensure core fallback words are available if dictionary file was missing or tiny */
    if (d->word_count < 100) {
        if (d->word_pool) {
            free(d->word_pool);
            free(d->words);
            d->word_pool = NULL;
            d->words = NULL;
            d->word_count = 0;
            d->word_cap = 0;
        }
        load_core_fallback(d);
        if (d->word_count > 1) {
            qsort(d->words, (size_t)d->word_count, sizeof(char *), cmp_strptr);
        }
    }

    if (user_path) {
        fw_strlcpy(d->user_path, user_path, sizeof(d->user_path));
        if ((fp = fopen(user_path, "r")) != NULL) {
            while (fgets(line, sizeof(line), fp)) {
                char *nl = strpbrk(line, "\r\n");
                if (nl) *nl = '\0';
                if (line[0] && line[0] != '#') {
                    add_word_list(&d->user_words, &d->user_count, &d->user_cap, line);
                }
            }
            fclose(fp);
        }
    }

    if (thes_path && (fp = fopen(thes_path, "r")) != NULL) {
        while (fgets(line, sizeof(line), fp)) {
            char *nl = strpbrk(line, "\r\n");
            char *colon;
            if (nl) *nl = '\0';
            colon = strchr(line, ':');
            if (colon) {
                *colon++ = '\0';
                add_thes_entry(d, line, colon);
            }
        }
        fclose(fp);
    }
    if (d->thes_count == 0) {
        add_thes_entry(d, "document", "file,manuscript,paper,report,record,draft");
        add_thes_entry(d, "fast", "quick,rapid,swift,speedy,brisk");
        add_thes_entry(d, "clean", "clear,crisp,neat,pure,tidy");
        add_thes_entry(d, "write", "compose,draft,author,record,pen");
        add_thes_entry(d, "edit", "revise,modify,update,amend,polish");
    }
    d->loaded = 1;
    return loaded_any;
}

int fw_spell_load_default(FwSpellDict *d)
{
    static const char *const dict_cands[] = {
        "Dictionaries/English_UK.dict",
        "support/Dictionaries/English_UK.dict",
        "PROGDIR:Dictionaries/English_UK.dict",
        "Dictionaries/English.dict",
        "support/Dictionaries/English.dict",
        "PROGDIR:Dictionaries/English.dict",
        NULL
    };
    static const char *const user_cands[] = {
        "Dictionaries/User.dict",
        "support/Dictionaries/User.dict",
        "PROGDIR:Dictionaries/User.dict",
        NULL
    };
    static const char *const thes_cands[] = {
        "Dictionaries/Thesaurus.dat",
        "support/Dictionaries/Thesaurus.dat",
        "PROGDIR:Dictionaries/Thesaurus.dat",
        NULL
    };
    const char *dp = NULL, *up = "Dictionaries/User.dict", *tp = NULL;
    int i;
    for (i = 0; dict_cands[i]; i++) if (fw_plat_file_exists(dict_cands[i])) { dp = dict_cands[i]; break; }
    for (i = 0; user_cands[i]; i++) if (fw_plat_file_exists(user_cands[i])) { up = user_cands[i]; break; }
    for (i = 0; thes_cands[i]; i++) if (fw_plat_file_exists(thes_cands[i])) { tp = thes_cands[i]; break; }
    return fw_spell_load_files(d, dp, up, tp);
}

static int bsearch_word(char *const *arr, int cnt, const char *w)
{
    int lo = 0, hi = cnt - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        int c = fw_strcasecmp(arr[mid], w);
        if (c == 0) return 1;
        if (c < 0) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

static int check_base(const FwSpellDict *d, const char *w)
{
    if (!w[0]) return 0;
    if (is_us_only_word(w)) return 0;
    return bsearch_word(d->words, d->word_count, w);
}

int fw_spell_check_word(const FwSpellDict *d, const char *word)
{
    char clean[64];
    char stem[64];
    int n = 0, i;
    if (!d || !word || !*word) return 1;
    for (i = 0; word[i] && n < 63; i++) {
        if (isalpha((unsigned char)word[i]) || word[i] == '\'') clean[n++] = (char)tolower((unsigned char)word[i]);
    }
    while (n > 0 && clean[n - 1] == '\'') n--;
    clean[n] = '\0';
    if (n <= 1) return 1;
    if (n > 2 && clean[n - 2] == '\'' && clean[n - 1] == 's') {
        n -= 2;
        clean[n] = '\0';
    }
    /* User dictionary overrides everything (allows custom US or project terms) */
    for (i = 0; i < d->user_count; i++) {
        if (fw_strcasecmp(d->user_words[i], clean) == 0) return 1;
    }
    if (is_us_only_word(clean)) return 0;
    if (bsearch_word(d->words, d->word_count, clean)) return 1;

    /* Safe English morphological suffix checks */
    if (n > 3 && clean[n - 1] == 's') {
        fw_strlcpy(stem, clean, sizeof(stem));
        stem[n - 1] = '\0';
        if (check_base(d, stem)) return 1;
        if (n > 4 && clean[n - 2] == 'e') {
            stem[n - 2] = '\0';
            if (check_base(d, stem)) return 1;
        }
        if (n > 4 && clean[n - 3] == 'i' && clean[n - 2] == 'e') {
            stem[n - 3] = 'y';
            stem[n - 2] = '\0';
            if (check_base(d, stem)) return 1;
        }
    }
    if (n > 4 && clean[n - 2] == 'e' && clean[n - 1] == 'd') {
        fw_strlcpy(stem, clean, sizeof(stem));
        stem[n - 2] = '\0';
        if (check_base(d, stem)) return 1;
        stem[n - 1] = '\0'; /* drop just -d (keep -e) */
        stem[n - 2] = 'e';
        if (check_base(d, stem)) return 1;
        if (n > 5 && clean[n - 3] == 'i') {
            stem[n - 3] = 'y';
            stem[n - 2] = '\0';
            if (check_base(d, stem)) return 1;
        }
        if (n > 5 && clean[n - 3] == clean[n - 4]) {
            stem[n - 3] = '\0';
            if (check_base(d, stem)) return 1;
        }
    } else if (n > 3 && clean[n - 1] == 'd') {
        fw_strlcpy(stem, clean, sizeof(stem));
        stem[n - 1] = '\0';
        if (check_base(d, stem)) return 1;
    }
    if (n > 5 && clean[n - 3] == 'i' && clean[n - 2] == 'n' && clean[n - 1] == 'g') {
        fw_strlcpy(stem, clean, sizeof(stem));
        stem[n - 3] = '\0';
        if (check_base(d, stem)) return 1;
        stem[n - 3] = 'e';
        stem[n - 2] = '\0';
        if (check_base(d, stem)) return 1;
        if (n > 6 && clean[n - 4] == clean[n - 5]) {
            stem[n - 4] = '\0';
            if (check_base(d, stem)) return 1;
        }
    }
    if (n > 4 && clean[n - 2] == 'e' && clean[n - 1] == 'r') {
        fw_strlcpy(stem, clean, sizeof(stem));
        stem[n - 2] = '\0';
        if (check_base(d, stem)) return 1;
        stem[n - 2] = 'e';
        stem[n - 1] = '\0';
        if (check_base(d, stem)) return 1;
    }
    if (n > 5 && clean[n - 3] == 'e' && clean[n - 2] == 's' && clean[n - 1] == 't') {
        fw_strlcpy(stem, clean, sizeof(stem));
        stem[n - 3] = '\0';
        if (check_base(d, stem)) return 1;
        stem[n - 3] = 'e';
        stem[n - 2] = '\0';
        if (check_base(d, stem)) return 1;
    }
    if (n > 4 && clean[n - 2] == 'l' && clean[n - 1] == 'y') {
        fw_strlcpy(stem, clean, sizeof(stem));
        stem[n - 2] = '\0';
        if (check_base(d, stem)) return 1;
    }
    return 0;
}

int fw_spell_should_check_span(const char *text, int len, int start, int end)
{
    if (!text || start < 0 || end <= start || end > len) return 0;
    /* Skip dot-prefixed file extensions such as .fw, .docx, .rtf, .pdf, .library */
    if (start > 0 && text[start - 1] == '.') return 0;
    /* Skip tokens adjacent to digits such as 68060, v47, 4x4, 12pt, 25% */
    if (start > 0 && isdigit((unsigned char)text[start - 1])) return 0;
    if (end < len && isdigit((unsigned char)text[end])) return 0;
    /* Skip Amiga assign paths & compact UI labels such as SYS:Prefs, UK:Chk */
    if (start >= 2 && text[start - 1] == ':' && isalpha((unsigned char)text[start - 2])) return 0;
    return 1;
}

static int damerau_lev(const char *a, const char *b)
{
    int la = (int)strlen(a), lb = (int)strlen(b);
    int dp[36][36];
    int i, j;
    if (la > 34) la = 34;
    if (lb > 34) lb = 34;
    for (i = 0; i <= la; i++) dp[i][0] = i;
    for (j = 0; j <= lb; j++) dp[0][j] = j;
    for (i = 1; i <= la; i++) {
        for (j = 1; j <= lb; j++) {
            int cost = (tolower((unsigned char)a[i - 1]) == tolower((unsigned char)b[j - 1])) ? 0 : 1;
            int m = dp[i - 1][j] + 1;
            if (dp[i][j - 1] + 1 < m) m = dp[i][j - 1] + 1;
            if (dp[i - 1][j - 1] + cost < m) m = dp[i - 1][j - 1] + cost;
            if (i > 1 && j > 1 &&
                tolower((unsigned char)a[i - 1]) == tolower((unsigned char)b[j - 2]) &&
                tolower((unsigned char)a[i - 2]) == tolower((unsigned char)b[j - 1]) &&
                dp[i - 2][j - 2] + cost < m) {
                m = dp[i - 2][j - 2] + cost;
            }
            dp[i][j] = m;
        }
    }
    return dp[la][lb];
}

static int is_core_word(const char *w)
{
    int i;
    for (i = 0; fw_core_words[i]; i++) {
        if (fw_strcasecmp(fw_core_words[i], w) == 0) return 1;
    }
    return 0;
}

static int same_letter_multiset(const char *a, const char *b)
{
    int cnt[26] = {0};
    int i;
    for (i = 0; a[i]; i++) {
        unsigned char c = (unsigned char)tolower((unsigned char)a[i]);
        if (c >= 'a' && c <= 'z') cnt[c - 'a']++;
    }
    for (i = 0; b[i]; i++) {
        unsigned char c = (unsigned char)tolower((unsigned char)b[i]);
        if (c >= 'a' && c <= 'z') cnt[c - 'a']--;
    }
    for (i = 0; i < 26; i++) if (cnt[i] != 0) return 0;
    return 1;
}

int fw_spell_suggest(const FwSpellDict *d, const char *word, char out[][48], int max_out)
{
    int best_s[16];
    int cnt = 0, i, wl, j, big;
    int w0, w1;
    const char *uk_rep;
    if (!d || !word || !*word || max_out <= 0) return 0;
    if (max_out > 16) max_out = 16;
    wl = (int)strlen(word);
    w0 = tolower((unsigned char)word[0]);
    w1 = wl > 1 ? tolower((unsigned char)word[1]) : 0;
    big = (d->word_count > 2000);

    uk_rep = find_uk_replacement(word);
    if (uk_rep) {
        best_s[0] = 0;
        fw_strlcpy(out[0], uk_rep, 48);
        cnt = 1;
    }

    for (i = 0; i < d->word_count; i++) {
        const char *cand = d->words[i];
        int cl = (int)strlen(cand);
        int c0 = tolower((unsigned char)cand[0]);
        int c1 = cl > 1 ? tolower((unsigned char)cand[1]) : 0;
        int dist, score;
        if (abs(cl - wl) > 2) continue;
        if (big && wl > 4) {
            if (c0 != w0 && c1 != w1 && !(c0 == w1 && c1 == w0)) continue;
        }
        if (big && is_us_only_word(cand)) continue;
        dist = damerau_lev(word, cand);
        if (dist > 2) continue;
        score = dist * 8 + abs(cl - wl) * 2 + (c0 != w0 ? 1 : 0);
        if (dist == 1 && cl == wl && same_letter_multiset(word, cand)) score -= 2;
        if (is_core_word(cand)) score -= 3;
        if (score <= 0) score = 1; /* keep direct US->UK replacement strictly first */
        /* Avoid duplicates */
        {
            int dup = 0;
            for (j = 0; j < cnt; j++) if (fw_strcasecmp(out[j], cand) == 0) { dup = 1; break; }
            if (dup) continue;
        }
        if (cnt < max_out || score < best_s[cnt - 1]) {
            int pos = cnt < max_out ? cnt++ : max_out - 1;
            while (pos > 0 && best_s[pos - 1] > score) {
                best_s[pos] = best_s[pos - 1];
                fw_strlcpy(out[pos], out[pos - 1], 48);
                pos--;
            }
            best_s[pos] = score;
            fw_strlcpy(out[pos], cand, 48);
        }
    }
    return cnt;
}

int fw_spell_add_user(FwSpellDict *d, const char *word)
{
    FILE *fp;
    if (!d || !word || !*word) return 0;
    add_word_list(&d->user_words, &d->user_count, &d->user_cap, word);
    if (d->user_path[0]) {
        fp = fopen(d->user_path, "a");
        if (fp) { fprintf(fp, "%s\n", word); fclose(fp); }
    }
    return 1;
}

int fw_spell_find_next(const FwSpellDict *d, const FwDocument *doc, int start_p, int start_c,
                       int *out_p, int *out_c, int *out_len, char *out_word, size_t word_cap)
{
    const FwSection *sec = &doc->secs[doc->active_sec];
    int p;
    for (p = start_p < 0 ? 0 : start_p; p < sec->count; p++) {
        const FwParagraph *par = &sec->paras[p];
        int c = (p == start_p && start_c > 0) ? start_c : 0;
        while (c < par->len) {
            if (par->text[c] == FW_FIELD_START) {
                while (c < par->len && par->text[c] != FW_FIELD_END) c++;
                if (c < par->len) c++;
                continue;
            }
            if (isalpha((unsigned char)par->text[c])) {
                int s = c;
                char w[64];
                int wl = 0;
                while (c < par->len && (isalpha((unsigned char)par->text[c]) || par->text[c] == '\'')) {
                    if (wl < 63) w[wl++] = par->text[c];
                    c++;
                }
                w[wl] = '\0';
                if (fw_spell_should_check_span(par->text, par->len, s, c) &&
                    !fw_spell_check_word(d, w)) {
                    if (out_p) *out_p = p;
                    if (out_c) *out_c = s;
                    if (out_len) *out_len = c - s;
                    if (out_word && word_cap) fw_strlcpy(out_word, w, word_cap);
                    return 1;
                }
            } else {
                c++;
            }
        }
    }
    return 0;
}

int fw_spell_count_errors(const FwSpellDict *d, const FwDocument *doc)
{
    int p = 0, c = 0, len = 0, cnt = 0;
    if (!d || !doc) return 0;
    while (fw_spell_find_next(d, doc, p, c, &p, &c, &len, NULL, 0)) {
        cnt++;
        c += (len > 0) ? len : 1;
    }
    return cnt;
}

int fw_thesaurus_lookup(const FwSpellDict *d, const char *word, char out[][48], int max_out)
{
    int i, cnt = 0;
    if (!d || !word || !*word || max_out <= 0) return 0;
    for (i = 0; i < d->thes_count; i++) {
        if (fw_strcasecmp(d->thes_keys[i], word) == 0) {
            const char *p = d->thes_vals[i];
            while (*p && cnt < max_out) {
                int n = 0;
                while (*p == ' ') p++;
                while (*p && *p != ',' && n < 47) out[cnt][n++] = *p++;
                out[cnt][n] = '\0';
                if (n > 0) cnt++;
                if (*p == ',') p++;
            }
            return cnt;
        }
    }
    return 0;
}
