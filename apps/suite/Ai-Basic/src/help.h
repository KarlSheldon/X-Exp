#ifndef BASIC_HELP_H
#define BASIC_HELP_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HELP_MAX_RESULTS 256

typedef enum HelpCategory {
    HELP_CAT_ALL = 0,
    HELP_CAT_FLOW,    /* Flow Control & Structure */
    HELP_CAT_VARS,    /* Variables, Types & Arrays */
    HELP_CAT_MATH,    /* Math & Numeric */
    HELP_CAT_STRING,  /* String & Conversion */
    HELP_CAT_IO,      /* Console & File I/O */
    HELP_CAT_GFX,     /* Graphics, Screens & BOBs */
    HELP_CAT_AUDIO,   /* Audio & Speech */
    HELP_CAT_SYSTEM,  /* System, Memory & Debug */
    HELP_CAT_SYNTAX,  /* Syntax, Operators & IDE */
    HELP_CAT_COUNT
} HelpCategory;

typedef struct HelpEntry {
    const char  *name;
    HelpCategory cat;
    const char  *kind;    /* "Statement", "Function", "Command", "Syntax", "Operator", "IDE" */
    const char  *syntax;
    const char  *summary;
    const char  *details;
    const char  *example;
} HelpEntry;

int              help_count(void);
const HelpEntry *help_get(int index);
const char      *help_category_name(HelpCategory cat);
const char      *help_category_short(HelpCategory cat);
int              help_category_from_name(const char *name);
int              help_filter(HelpCategory cat, const char *query, int *out_indices, int max_out);
int              help_find_topic(const char *word);
void             help_extract_word_at(const char *line, int col, char *out, size_t cap);
void             help_format_entry(const HelpEntry *e, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* BASIC_HELP_H */
