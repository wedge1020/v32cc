/* HOSTED -- curses and the terminal under it.  The screen is a grid the program can read back (v32term_get/v32term_find). */
#include <stdio.h>
#include <string.h>
#include <curses.h>
#include "check.h"

static int keys[] = { 'a', 'b', '\n', 0 };
static int next;
static int src(void) { return keys[next++]; }

static int cell(int y, int x) { return v32term_get(y, x) & V32TERM_CHAR; }

int main(void)
{
    WINDOW *w, *sub;
    char buf[40];
    int y, x;

    v32_stdio_terminal();
    v32_exit_prompt = NULL;                         /* returning from main must not wait for START */

    /* plain stdio goes to the teletype */
    printf("hello %d\n", 42);
    fputs("second", stdout);
    fflush(stdout);
    CHECK(v32term_find("hello 42", 0, 3));
    CHECK(cell(0, 0) == 'h' && cell(1, 0) == 's' && cell(1, 5) == 'd');

    initscr();
    noecho();
    cbreak();
    keypad(stdscr, 1);
    CHECK(LINES == 24 && COLS == 80);
    CHECK(cell(0, 0) == ' ');                       /* initscr cleared the screen */

    mvaddstr(2, 3, "Rogue");
    mvprintw(3, 3, "HP %3d/%-3d", 12, 16);
    addch('!');
    CHECK(cell(2, 3) == ' ');                       /* not on the screen before the refresh */
    refresh();
    CHECK(cell(2, 3) == 'R' && cell(2, 7) == 'e');
    CHECK(v32term_find("HP  12/16 !", 3, 3));

    getyx(stdscr, y, x);
    CHECK(y == 3 && x == 14);
    CHECK((mvinch(2, 3) & A_CHARTEXT) == 'R');

    standout();
    mvaddstr(5, 0, "rev");
    standend();
    mvaddstr(5, 3, "norm");
    refresh();
    CHECK(v32term_get(5, 0) & V32TERM_REVERSE);
    CHECK(!(v32term_get(5, 3) & V32TERM_REVERSE));

    /* a window drawn over stdscr, and gone again */
    w = newwin(5, 20, 8, 10);
    CHECK(w != NULL);
    box(w, '|', '-');
    mvwaddstr(w, 2, 2, "inventory");
    wrefresh(w);
    CHECK(cell(8, 11) == '-' && cell(10, 12) == 'i' && cell(10, 10) == '|');
    sub = subwin(w, 2, 6, 11, 12);
    mvwaddstr(sub, 0, 0, "sub");
    touchwin(w);
    wrefresh(w);
    CHECK(cell(11, 12) == 's' && cell(11, 14) == 'b');
    delwin(sub);
    delwin(w);
    touchwin(stdscr);
    refresh();
    CHECK(cell(10, 12) == ' ');

    CHECK(strcmp(unctrl('a'), "a") == 0 && strcmp(unctrl(1), "^A") == 0 && strcmp(unctrl(127), "^?") == 0);

    /* a colour hook picks the ink of each character */
    curses_ink_hook = NULL;
    clear();
    mvaddch(0, 0, 'x' | A_INK(V32INK_RED));
    refresh();
    CHECK((v32term_get(0, 0) & V32TERM_COLOR) == V32TERM_INK(V32INK_RED));

    /* input comes from the key source */
    v32term_key_source = src;
    CHECK(getch() == 'a');
    wgetnstr(stdscr, buf, 40);
    CHECK(strcmp(buf, "b") == 0);

    endwin();
    CHECK(isendwin());
    return 0;
}
