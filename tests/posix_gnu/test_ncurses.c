/* Comprehensive MC68060 GNU ncurses 6.5 compliance test.
 * Tests:
 *   1. Terminfo/termcap API: setupterm(), tigetnum(), tigetflag(), tigetstr(), tparm(), tgetent()
 *   2. Screen lifecycle via newterm() over fmemopen()/open_memstream() + stdscr dimensions
 *   3. Colors & attributes: start_color(), init_pair(), wattron(), COLOR_PAIR(), A_BOLD/A_REVERSE
 *   4. Windows, subwindows, pads, borders/box, ACS line drawing, scrollok, mvprintw
 *   5. Panels library (libpanelw): new_panel(), top_panel(), bottom_panel(), update_panels()
 *   6. Menus library (libmenuw): new_item(), new_menu(), post_menu(), menu_driver(), REQ_DOWN_ITEM
 *   7. Forms library (libformw): new_field(), new_form(), post_form(), form_driver(), field_buffer()
 *   8. Wide-character support (ncursesw): setcchar(), add_wch(), addwstr()
 *   9. Clean endwin() teardown and curses_version() check
 */
#define _XOPEN_SOURCE_EXTENDED 1
#define _POSIX_C_SOURCE 200809L
#include <ncursesw/ncurses.h>
#include <ncursesw/panel.h>
#include <ncursesw/menu.h>
#include <ncursesw/form.h>
#include <ncursesw/term.h>
#include <ncursesw/termcap.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <locale.h>
#include <unistd.h>

static int g_pass = 0, g_fail = 0;

static void check(int cond, const char *label) {
    if (cond) {
        g_pass++;
        fprintf(stderr, "  [PASS] %s\n", label);
    } else {
        g_fail++;
        fprintf(stderr, "  [FAIL] %s\n", label);
    }
}

int main(void) {
    setlocale(LC_ALL, "");
    fprintf(stderr, "[NCURSES-TEST] version=%s\n", curses_version());
    check(curses_version() && strstr(curses_version(), "6.5") != NULL, "curses_version() reports 6.5");

    /* 1. terminfo & termcap */
    int errret = 0;
    int st_rc = setupterm("vt100", 1, &errret);
    check(st_rc == OK && errret == 1, "setupterm('vt100') succeeds");
    check(tigetnum("cols") >= 80 && tigetnum("lines") >= 24, "tigetnum cols>=80 lines>=24");
    const char *cup = tigetstr("cup");
    check(cup != NULL && cup != (const char *)-1, "tigetstr('cup') valid");
    if (cup && cup != (const char *)-1) {
        char *out = tparm((char *)cup, 5, 10, 0, 0, 0, 0, 0, 0, 0);
        check(out && strstr(out, "6;11") != NULL, "tparm(cup, 5, 10) -> 6;11");
    } else {
        check(0, "tparm(cup, 5, 10)");
    }
    char tcbuf[2048];
    check(tgetent(tcbuf, "vt100") == 1 && tgetnum("co") >= 80, "termcap tgetent/tgetnum('co') works");

    /* Check custom amiga-aix terminfo entry if installed */
    errret = 0;
    if (setupterm("amiga-aix", 1, &errret) == OK && errret == 1) {
        check(tigetnum("colors") >= 8, "amiga-aix terminfo installed with >=8 colors");
    } else {
        fprintf(stderr, "  [INFO] amiga-aix terminfo optional (err=%d)\n", errret);
    }

    /* 2. newterm() driven over real temp files (valid POSIX fds for read/write/fflush) */
    const char *in_path = "/tmp/.nc_test_in";
    const char *out_path = "/tmp/.nc_test_out";
    {
        FILE *seed = fopen(in_path, "wb");
        if (seed) { fputc('q', seed); fclose(seed); }
    }
    FILE *fout = fopen(out_path, "w+b");
    FILE *fin = fopen(in_path, "rb");
    check(fout != NULL && fin != NULL, "open temp streams for newterm()");
    if (!fout || !fin) {
        if (fout) fclose(fout);
        if (fin) fclose(fin);
        remove(in_path);
        remove(out_path);
        return 1;
    }
    SCREEN *scr = newterm("xterm-256color", fout, fin);
    check(scr != NULL, "newterm('xterm-256color') succeeds");
    if (!scr) {
        fclose(fout); fclose(fin);
        remove(in_path);
        remove(out_path);
        return 1;
    }
    set_term(scr);
    noecho();
    cbreak();
    keypad(stdscr, TRUE);
    nodelay(stdscr, TRUE);

    int maxy = 0, maxx = 0;
    getmaxyx(stdscr, maxy, maxx);
    check(maxy >= 20 && maxx >= 60, "getmaxyx(stdscr) returns valid dimensions");

    /* 3. Colors & attributes */
    int has_col = has_colors();
    check(has_col, "xterm-256color has_colors()");
    if (has_col) {
        start_color();
        check(init_pair(1, COLOR_CYAN, COLOR_BLACK) == OK, "init_pair(1, CYAN, BLACK)");
        check(COLORS >= 8 && COLOR_PAIRS >= 8, "COLORS/COLOR_PAIRS >= 8");
        wattron(stdscr, COLOR_PAIR(1) | A_BOLD);
    }
    mvwprintw(stdscr, 1, 2, "AmI x64 ncurses 6.5 MC68060");
    if (has_col) wattroff(stdscr, COLOR_PAIR(1) | A_BOLD);

    /* 4. Wide-character support */
    cchar_t cc;
    wchar_t wc[2] = { L'\u2500', L'\0' };
    check(setcchar(&cc, wc, A_NORMAL, 0, NULL) == OK && mvwadd_wch(stdscr, 2, 2, &cc) == OK,
          "widec setcchar()/mvwadd_wch()");
    check(mvwaddwstr(stdscr, 2, 4, L"UTF-8 OK") == OK, "widec mvwaddwstr()");

    /* 5. Windows, subwindows, pads & box */
    WINDOW *w1 = newwin(8, 30, 3, 2);
    WINDOW *w2 = newwin(8, 30, 5, 10);
    WINDOW *pad = newpad(20, 40);
    check(w1 && w2 && pad, "newwin() x2 + newpad()");
    box(w1, 0, 0);
    mvwprintw(w1, 1, 2, "Panel One");
    box(w2, 0, 0);
    mvwprintw(w2, 1, 2, "Panel Two");
    mvwprintw(pad, 0, 0, "Pad Content");

    /* 6. Panels (libpanelw) */
    PANEL *p1 = new_panel(w1);
    PANEL *p2 = new_panel(w2);
    check(p1 && p2, "new_panel() x2");
    check(top_panel(p1) == OK && panel_above(p2) == p1, "top_panel(p1) orders p1 above p2");
    update_panels();
    doupdate();
    check(bottom_panel(p1) == OK && panel_below(p2) == p1, "bottom_panel(p1) orders p1 below p2");
    update_panels();
    doupdate();
    del_panel(p2);
    del_panel(p1);

    /* 7. Menus (libmenuw) */
    ITEM *items[4];
    items[0] = new_item("Open",   "Open repository");
    items[1] = new_item("Commit", "Commit changes");
    items[2] = new_item("Push",   "Push to remote");
    items[3] = NULL;
    MENU *mnu = new_menu(items);
    WINDOW *mw = newwin(6, 28, 3, 42);
    check(mnu && mw && set_menu_win(mnu, mw) == E_OK, "new_menu()/set_menu_win()");
    check(post_menu(mnu) == E_OK, "post_menu()");
    check(menu_driver(mnu, REQ_DOWN_ITEM) == E_OK &&
          strcmp(item_name(current_item(mnu)), "Commit") == 0,
          "menu_driver(REQ_DOWN_ITEM) selects 'Commit'");
    unpost_menu(mnu);
    free_menu(mnu);
    for (int i = 0; i < 3; i++) free_item(items[i]);
    delwin(mw);

    /* 8. Forms (libformw) */
    FIELD *fields[2];
    fields[0] = new_field(1, 20, 1, 1, 0, 0);
    fields[1] = NULL;
    set_field_buffer(fields[0], 0, "main");
    FORM *frm = new_form(fields);
    WINDOW *fw = newwin(5, 28, 10, 42);
    check(frm && fw && set_form_win(frm, fw) == E_OK, "new_form()/set_form_win()");
    check(post_form(frm) == E_OK, "post_form()");
    check(form_driver(frm, '!') == E_OK && form_driver(frm, REQ_VALIDATION) == E_OK,
          "form_driver() + REQ_VALIDATION");
    unpost_form(frm);
    free_form(frm);
    free_field(fields[0]);
    delwin(fw);

    delwin(pad);
    delwin(w2);
    delwin(w1);

    /* Read scripted input char */
    int ch = getch();
    if (ch != 'q') fprintf(stderr, "    (getch returned %d)\n", ch);
    check(ch == 'q', "getch() reads scripted 'q'");

    /* 9. Teardown (non-TTY regular file causes tcsetattr ENOTTY -> ERR, while still setting isendwin()) */
    int ew = endwin();
    int ended = isendwin();
    check(ew == OK || (!isatty(fileno(fin)) && ended),
          "endwin() succeeds (or completes teardown on non-TTY stream)");
    delscreen(scr);
    fflush(fout);
    fseek(fout, 0, SEEK_END);
    long fsz = ftell(fout);
    char *outbuf = NULL;
    if (fsz > 0) {
        outbuf = (char *)malloc((size_t)fsz + 1);
        if (outbuf) {
            fseek(fout, 0, SEEK_SET);
            size_t nr = fread(outbuf, 1, (size_t)fsz, fout);
            outbuf[nr] = '\0';
        }
    }
    fclose(fout);
    fclose(fin);
    remove(in_path);
    remove(out_path);
    check(outbuf != NULL && fsz > 32 && strstr(outbuf, "AmI x64 ncurses 6.5") != NULL,
          "rendered escape stream contains expected screen output");
    free(outbuf);

    fprintf(stderr, "[NCURSES-TEST] SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
