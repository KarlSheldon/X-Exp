/* Clean-room Multi-Language Syntax Highlighter for AmI x64 Dev IDE.
 * Supports: C, C++, Pascal/BP7, Fortran, Objective-C/C++, Modula-2, Ada, M68k ASM, Makefile, ARexx.
 */
#include "aixdev.h"
#include <ctype.h>
#include <string.h>
#include <strings.h>

aix_lang_t aix_detect_lang(const char *filename) {
    if (!filename || !filename[0]) return AIX_LANG_C;
    const char *base = strrchr(filename, '/');
    base = base ? base + 1 : filename;
    if (strcasecmp(base, "Makefile") == 0 || strcasecmp(base, "SMakefile") == 0 ||
        strcasecmp(base, "LMKFile") == 0 || strcasecmp(base, "DMakefile") == 0) {
        return AIX_LANG_MAKEFILE;
    }
    const char *ext = strrchr(base, '.');
    if (!ext) return AIX_LANG_TEXT;
    if (strcasecmp(ext, ".c") == 0 || strcasecmp(ext, ".h") == 0) return AIX_LANG_C;
    if (strcasecmp(ext, ".cpp") == 0 || strcasecmp(ext, ".cc") == 0 ||
        strcasecmp(ext, ".cxx") == 0 || strcasecmp(ext, ".hpp") == 0) return AIX_LANG_CPP;
    if (strcasecmp(ext, ".pas") == 0 || strcasecmp(ext, ".pp") == 0 || strcasecmp(ext, ".inc") == 0) return AIX_LANG_PASCAL;
    if (strcasecmp(ext, ".f") == 0 || strcasecmp(ext, ".f90") == 0 || strcasecmp(ext, ".f95") == 0) return AIX_LANG_FORTRAN;
    if (strcasecmp(ext, ".m") == 0) return AIX_LANG_OBJC;
    if (strcasecmp(ext, ".mm") == 0) return AIX_LANG_OBJCPP;
    if (strcasecmp(ext, ".mod") == 0 || strcasecmp(ext, ".def") == 0) return AIX_LANG_MODULA2;
    if (strcasecmp(ext, ".adb") == 0 || strcasecmp(ext, ".ads") == 0) return AIX_LANG_ADA;
    if (strcasecmp(ext, ".s") == 0 || strcasecmp(ext, ".asm") == 0) return AIX_LANG_ASM;
    if (strcasecmp(ext, ".mk") == 0) return AIX_LANG_MAKEFILE;
    if (strcasecmp(ext, ".rexx") == 0 || strcasecmp(ext, ".rx") == 0) return AIX_LANG_AREXX;
    return AIX_LANG_TEXT;
}

const char *aix_lang_label(aix_lang_t lang) {
    switch (lang) {
    case AIX_LANG_C:        return "C";
    case AIX_LANG_CPP:      return "C++";
    case AIX_LANG_PASCAL:   return "Pascal/BP7";
    case AIX_LANG_FORTRAN:  return "Fortran";
    case AIX_LANG_OBJC:     return "Obj-C";
    case AIX_LANG_OBJCPP:   return "Obj-C++";
    case AIX_LANG_MODULA2:  return "Modula-2";
    case AIX_LANG_ADA:      return "Ada";
    case AIX_LANG_ASM:      return "M68k ASM";
    case AIX_LANG_MAKEFILE: return "Makefile";
    case AIX_LANG_AREXX:    return "ARexx";
    default:                return "Text";
    }
}

uint32_t aix_tok_color(uint8_t cls) {
    switch (cls) {
    case AIX_TOK_KEYWORD:  return 0xFF569CD6U; /* vibrant blue */
    case AIX_TOK_TYPE:     return 0xFF4EC9B0U; /* teal */
    case AIX_TOK_PREPROC:  return 0xFFC586C0U; /* violet */
    case AIX_TOK_STRING:   return 0xFFCE9178U; /* warm amber */
    case AIX_TOK_COMMENT:  return 0xFF6A9955U; /* muted green */
    case AIX_TOK_NUMBER:   return 0xFFB5CEA8U; /* pale mint */
    case AIX_TOK_OPERATOR: return 0xFFD4D4D4U; /* light silver */
    default:               return 0xFFE6EBF2U; /* crisp white-blue */
    }
}

static int word_in(const char *w, int wl, const char *const *list, int ci) {
    for (int i = 0; list[i]; i++) {
        int ll = (int)strlen(list[i]);
        if (ll != wl) continue;
        if (ci ? (strncasecmp(w, list[i], (size_t)wl) == 0) : (strncmp(w, list[i], (size_t)wl) == 0)) {
            return 1;
        }
    }
    return 0;
}

static const char *const kw_c[] = {
    "if","else","for","while","do","switch","case","default","break","continue","return",
    "goto","sizeof","typedef","struct","union","enum","const","static","extern","volatile",
    "register","auto","inline","class","public","private","protected","virtual","template",
    "typename","namespace","using","new","delete","try","catch","throw","this","operator",
    "nullptr","true","false","@interface","@implementation","@end","@protocol","@property", NULL
};
static const char *const ty_c[] = {
    "void","char","short","int","long","float","double","signed","unsigned","size_t","ssize_t",
    "bool","BOOL","BYTE","UBYTE","WORD","UWORD","LONG","ULONG","APTR","STRPTR","IPTR","BPTR",
    "int8_t","uint8_t","int16_t","uint16_t","int32_t","uint32_t","int64_t","uint64_t","FILE","id", NULL
};
static const char *const kw_pas[] = {
    "program","unit","interface","implementation","uses","var","const","type","begin","end",
    "if","then","else","for","to","downto","do","while","repeat","until","case","of",
    "procedure","function","object","constructor","destructor","inherited","virtual","override",
    "and","or","not","xor","div","mod","nil","with","record","array","set","file","string", NULL
};
static const char *const ty_pas[] = {
    "integer","longint","shortint","byte","word","cardinal","boolean","char","real","single",
    "double","extended","pointer","pchar","text", NULL
};
static const char *const kw_ftn[] = {
    "program","end","subroutine","function","module","use","implicit","none","if","then","else",
    "elseif","endif","do","enddo","call","return","print","write","read","format","parameter",
    "integer","real","double","precision","character","logical","complex","dimension", NULL
};
static const char *const kw_m2[] = {
    "MODULE","DEFINITION","IMPLEMENTATION","IMPORT","EXPORT","FROM","BEGIN","END","PROCEDURE",
    "VAR","CONST","TYPE","RECORD","ARRAY","OF","IF","THEN","ELSIF","ELSE","WHILE","DO","FOR",
    "TO","BY","REPEAT","UNTIL","LOOP","EXIT","RETURN","CASE","WITH","NIL","TRUE","FALSE", NULL
};
static const char *const kw_ada[] = {
    "with","use","package","body","is","begin","end","procedure","function","return","if","then",
    "elsif","else","loop","for","in","while","exit","when","case","others","declare","type","subtype",
    "record","array","constant","task","entry","accept","select","null","and","or","not","mod", NULL
};
static const char *const kw_asm[] = {
    "move","moveq","movem","lea","pea","add","addq","sub","subq","muls","mulu","divs","divu",
    "cmp","cmpi","tst","beq","bne","blt","bgt","ble","bge","bra","bsr","jsr","rts","rte","nop",
    "and","or","eor","lsl","lsr","asl","asr","clr","ext","link","unlk","dc","ds","section","global", NULL
};
static const char *const kw_rx[] = {
    "say","if","then","else","do","end","parse","arg","pull","var","value","call","return",
    "exit","address","options","results","signal","procedure","expose","select","when","otherwise",
    "nop","leave","iterate","drop","interpret","numeric","digits", NULL
};

void aix_highlight_line(const char *line, int len, aix_lang_t lang, uint8_t *out_cls) {
    if (!line || !out_cls || len <= 0) return;
    memset(out_cls, AIX_TOK_NORMAL, (size_t)len);

    int i = 0;
    while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;

    /* Whole-line comments & preprocessor directives */
    if ((lang == AIX_LANG_C || lang == AIX_LANG_CPP || lang == AIX_LANG_OBJC || lang == AIX_LANG_OBJCPP) &&
        i < len && line[i] == '#') {
        memset(out_cls + i, AIX_TOK_PREPROC, (size_t)(len - i));
        return;
    }
    if ((lang == AIX_LANG_FORTRAN && (line[0] == 'c' || line[0] == 'C' || line[0] == '*' || (i < len && line[i] == '!'))) ||
        (lang == AIX_LANG_ASM && i < len && (line[i] == ';' || line[i] == '*')) ||
        (lang == AIX_LANG_MAKEFILE && i < len && line[i] == '#')) {
        memset(out_cls + i, AIX_TOK_COMMENT, (size_t)(len - i));
        return;
    }

    int ci = (lang == AIX_LANG_PASCAL || lang == AIX_LANG_FORTRAN || lang == AIX_LANG_ADA ||
              lang == AIX_LANG_ASM || lang == AIX_LANG_AREXX);
    const char *const *kws = kw_c;
    const char *const *tys = ty_c;
    if (lang == AIX_LANG_PASCAL) { kws = kw_pas; tys = ty_pas; }
    else if (lang == AIX_LANG_FORTRAN) { kws = kw_ftn; tys = NULL; }
    else if (lang == AIX_LANG_MODULA2) { kws = kw_m2; tys = ty_pas; }
    else if (lang == AIX_LANG_ADA) { kws = kw_ada; tys = ty_pas; }
    else if (lang == AIX_LANG_ASM) { kws = kw_asm; tys = NULL; }
    else if (lang == AIX_LANG_AREXX) { kws = kw_rx; tys = NULL; }

    for (i = 0; i < len; ) {
        char c = line[i];
        /* Inline comments */
        if ((c == '/' && i + 1 < len && line[i + 1] == '/') &&
            (lang == AIX_LANG_C || lang == AIX_LANG_CPP || lang == AIX_LANG_OBJC ||
             lang == AIX_LANG_OBJCPP || lang == AIX_LANG_PASCAL)) {
            memset(out_cls + i, AIX_TOK_COMMENT, (size_t)(len - i));
            return;
        }
        if ((c == '/' && i + 1 < len && line[i + 1] == '*') ||
            (c == '(' && i + 1 < len && line[i + 1] == '*' && (lang == AIX_LANG_PASCAL || lang == AIX_LANG_MODULA2))) {
            char close0 = (c == '/') ? '*' : '*';
            char close1 = (c == '/') ? '/' : ')';
            int j = i + 2;
            while (j + 1 < len && !(line[j] == close0 && line[j + 1] == close1)) j++;
            int end = (j + 1 < len) ? j + 2 : len;
            memset(out_cls + i, AIX_TOK_COMMENT, (size_t)(end - i));
            i = end; continue;
        }
        if (c == '-' && i + 1 < len && line[i + 1] == '-' && lang == AIX_LANG_ADA) {
            memset(out_cls + i, AIX_TOK_COMMENT, (size_t)(len - i));
            return;
        }
        if (c == '{' && lang == AIX_LANG_PASCAL) {
            int j = i + 1;
            while (j < len && line[j] != '}') j++;
            int end = (j < len) ? j + 1 : len;
            memset(out_cls + i, AIX_TOK_COMMENT, (size_t)(end - i));
            i = end; continue;
        }
        /* Strings */
        if (c == '"' || c == '\'') {
            int j = i + 1;
            while (j < len && line[j] != c) { if (line[j] == '\\' && j + 1 < len) j++; j++; }
            int end = (j < len) ? j + 1 : len;
            memset(out_cls + i, AIX_TOK_STRING, (size_t)(end - i));
            i = end; continue;
        }
        /* Numbers */
        if (isdigit((unsigned char)c) || (c == '$' && lang == AIX_LANG_ASM)) {
            int j = i + 1;
            while (j < len && (isalnum((unsigned char)line[j]) || line[j] == '.' || line[j] == '_')) j++;
            memset(out_cls + i, AIX_TOK_NUMBER, (size_t)(j - i));
            i = j; continue;
        }
        /* Identifiers / Keywords */
        if (isalpha((unsigned char)c) || c == '_' || c == '@') {
            int j = i + 1;
            while (j < len && (isalnum((unsigned char)line[j]) || line[j] == '_')) j++;
            int wl = j - i;
            if (word_in(line + i, wl, kws, ci)) memset(out_cls + i, AIX_TOK_KEYWORD, (size_t)wl);
            else if (tys && word_in(line + i, wl, tys, ci)) memset(out_cls + i, AIX_TOK_TYPE, (size_t)wl);
            i = j; continue;
        }
        /* Operators */
        if (strchr("+-*/%=<>!&|^~?:;,.()[]{}", c)) out_cls[i] = AIX_TOK_OPERATOR;
        i++;
    }
}
