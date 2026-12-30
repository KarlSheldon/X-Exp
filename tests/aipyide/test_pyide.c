#include "pyide.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_syntax_highlighting(void) {
    uint8_t kinds[256];
    int tq = 0;

    const char *l1 = "@staticmethod";
    memset(kinds, 0, sizeof(kinds));
    py_highlight_line(l1, (int)strlen(l1), &tq, kinds);
    assert(kinds[0] == PY_TOK_DECORATOR);
    assert(kinds[5] == PY_TOK_DECORATOR);

    const char *l2 = "def greet(self, x=42): # hi";
    memset(kinds, 0, sizeof(kinds));
    py_highlight_line(l2, (int)strlen(l2), &tq, kinds);
    assert(kinds[0] == PY_TOK_KEYWORD);   /* def */
    assert(kinds[4] == PY_TOK_DEFNAME);   /* greet */
    assert(kinds[10] == PY_TOK_SELF);     /* self */
    assert(kinds[18] == PY_TOK_NUMBER);   /* 42 */
    assert(kinds[23] == PY_TOK_COMMENT);  /* # hi */

    const char *l3 = "doc = \"\"\"start";
    memset(kinds, 0, sizeof(kinds));
    py_highlight_line(l3, (int)strlen(l3), &tq, kinds);
    assert(tq == 2);
    assert(kinds[6] == PY_TOK_STRING);

    const char *l4 = "continued docstring";
    memset(kinds, 0, sizeof(kinds));
    py_highlight_line(l4, (int)strlen(l4), &tq, kinds);
    assert(tq == 2);
    assert(kinds[0] == PY_TOK_STRING);

    const char *l5 = "end\"\"\" + len(s)";
    memset(kinds, 0, sizeof(kinds));
    py_highlight_line(l5, (int)strlen(l5), &tq, kinds);
    assert(tq == 0);
    assert(kinds[0] == PY_TOK_STRING);
    assert(kinds[9] == PY_TOK_BUILTIN);   /* len */
}

static void test_traceback_parser(void) {
    const char *tb =
        "Traceback (most recent call last):\n"
        "  File \"/tmp/pyide_run_tmp.py\", line 14, in <module>\n"
        "    main()\n"
        "  File \"/tmp/pyide_run_tmp.py\", line 9, in main\n"
        "    return 1 / 0\n"
        "ZeroDivisionError: division by zero\n";
    char f[128] = "";
    int ln = py_parse_traceback_line(tb, f, sizeof(f));
    assert(ln == 9);
    assert(strcmp(f, "/tmp/pyide_run_tmp.py") == 0);
}

static void test_help_db(void) {
    assert(py_help_topic_count() >= 8);
    assert(py_help_find_topic("arexx") >= 0);
    assert(py_help_find_topic("wheels") >= 0);
    assert(py_help_find_topic("amiga68k") >= 0);
    assert(py_help_find_topic("github") >= 0);
    char buf[1024];
    int hits = py_help_search_summary("sqlite", buf, sizeof(buf));
    assert(hits >= 1);
    assert(strstr(buf, "stdlib") != NULL || strstr(buf, "welcome") != NULL);
}

int main(void) {
    test_syntax_highlighting();
    test_traceback_parser();
    test_help_db();
    printf("PASS: test_pyide (syntax, triple-quotes, traceback, help db)\n");
    return 0;
}
