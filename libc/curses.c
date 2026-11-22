/* curses.c -- curses: windows of characters over a back end (curses_be.h); see inc/hosted/curses.h.  Linked only by
 * programs that use it. */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <curses.h>
#include "curses_be.h"
#include "v32lock.h"

WINDOW *stdscr = NULL;
WINDOW *curscr = NULL;
int LINES = V32TERM_ROWS;
int COLS = V32TERM_COLS;

int (*curses_ink_hook)(WINDOW *win, int y, int x, int ch) = NULL;
WINDOW *curses_shown = NULL;

/* the terminal modes (curses_be.h): the calls below set them, the back end applies them */
int curses_m_cbreak = 0;
int curses_m_raw = 0;
int curses_m_echo = 1;
int curses_m_nl = -1;
int curses_m_nodelay = 0;
int curses_m_delay = 0;
int curses_m_keypad = 0;
static int curses_cursor = 1;

static int curses_ended = 1;
static int curses_clear_next = 0;       /* clearok(curscr): wipe the screen at the next refresh */

static void curses_touch_all(WINDOW *win)
{
    int y;

    for (y = 0; y < win->_maxy; y++)
        win->_dirty[y] = 1;
}

static void curses_blank(WINDOW *win)
{
    int y, x;

    for (y = 0; y < win->_maxy; y++) {
        for (x = 0; x < win->_maxx; x++)
            win->_cells[y * win->_stride + x] = ' ';
        win->_dirty[y] = 1;
    }
}

WINDOW *newwin(int lines, int cols, int begin_y, int begin_x)
{
    WINDOW *win;

    if (lines <= 0)
        lines = LINES - begin_y;
    if (cols <= 0)
        cols = COLS - begin_x;
    win = (WINDOW *) malloc(sizeof(WINDOW));
    if (win == NULL)
        return NULL;
    win->_cury = 0;
    win->_curx = 0;
    win->_maxy = lines;
    win->_maxx = cols;
    win->_begy = begin_y;
    win->_begx = begin_x;
    win->_attrs = 0;
    win->_clear = 0;
    win->_stride = cols;
    win->_owner = 1;
    win->_cells = (chtype *) malloc(lines * cols * sizeof(chtype));
    win->_dirty = (int *) malloc(lines * sizeof(int));
    curses_blank(win);
    return win;
}

/* A window onto part of `parent`: it shares the parent's characters. */
WINDOW *subwin(WINDOW *parent, int lines, int cols, int begin_y, int begin_x)
{
    WINDOW *win;
    int off_y = begin_y - parent->_begy;
    int off_x = begin_x - parent->_begx;

    if (off_y < 0 || off_x < 0 || off_y + lines > parent->_maxy || off_x + cols > parent->_maxx)
        return NULL;
    win = (WINDOW *) malloc(sizeof(WINDOW));
    if (win == NULL)
        return NULL;
    win->_cury = 0;
    win->_curx = 0;
    win->_maxy = lines;
    win->_maxx = cols;
    win->_begy = begin_y;
    win->_begx = begin_x;
    win->_attrs = 0;
    win->_clear = 0;
    win->_stride = parent->_stride;
    win->_owner = 0;
    win->_cells = parent->_cells + off_y * parent->_stride + off_x;
    win->_dirty = parent->_dirty + off_y;
    return win;
}

int delwin(WINDOW *win)
{
    if (win == NULL)
        return ERR;
    if (win == curscr) {
        /* curscr is the screen itself, not storage of its own */
        curscr = NULL;
        free(win);
        return OK;
    }
    if (win->_owner) {
        free(win->_cells);
        free(win->_dirty);
    }
    if (win == stdscr)
        stdscr = NULL;
    free(win);
    return OK;
}

int mvwin(WINDOW *win, int y, int x)
{
    if (y < 0 || x < 0 || y + win->_maxy > LINES || x + win->_maxx > COLS)
        return ERR;
    win->_begy = y;
    win->_begx = x;
    curses_touch_all(win);
    return OK;
}

static WINDOW *initscr_u(void)
{
    if (curses_be_init() < 0)
        return NULL;
    curses_be_resume();
    curses_be_clear();
    if (stdscr == NULL)
        stdscr = newwin(LINES, COLS, 0, 0);
    if (curscr == NULL) {
        /* curscr stands for "what is on the screen": only its cursor and
         * its clearok() flag are ever used */
        curscr = (WINDOW *) malloc(sizeof(WINDOW));
        curscr->_cury = 0;
        curscr->_curx = 0;
        curscr->_maxy = LINES;
        curscr->_maxx = COLS;
        curscr->_begy = 0;
        curscr->_begx = 0;
        curscr->_attrs = 0;
        curscr->_clear = 0;
        curscr->_stride = COLS;
        curscr->_owner = 0;
        curscr->_cells = NULL;
        curscr->_dirty = NULL;
    }
    curses_ended = 0;
    curses_clear_next = 1;
    return stdscr;
}

static int endwin_u(void)
{
    curses_ended = 1;
    curses_be_end();
    return OK;
}

int isendwin(void)
{
    return curses_ended;
}

int wmove(WINDOW *win, int y, int x)
{
    if (y < 0 || y >= win->_maxy || x < 0 || x >= win->_maxx)
        return ERR;
    win->_cury = y;
    win->_curx = x;
    return OK;
}

static void curses_put(WINDOW *win, int y, int x, chtype cell)
{
    chtype *p = win->_cells + y * win->_stride + x;

    if (*p != cell) {
        *p = cell;
        win->_dirty[y] = 1;
    }
}

int waddch(WINDOW *win, chtype ch)
{
    int c = ch & A_CHARTEXT;
    int attrs = (ch & A_ATTRIBUTES) | win->_attrs;
    int y = win->_cury;
    int x = win->_curx;

    if (c == '\n') {
        wclrtoeol(win);
        x = 0;
        y++;
    } else if (c == '\r') {
        x = 0;
    } else if (c == '\b') {
        if (x > 0)
            x--;
    } else if (c == '\t') {
        do {
            curses_put(win, y, x, ' ' | attrs);
            x++;
        } while (x < win->_maxx && (x & 7) != 0);
    } else {
        if (c < ' ') {
            /* a control character shows as ^X, as curses does */
            curses_put(win, y, x, '^' | attrs);
            x++;
            if (x >= win->_maxx) {
                x = 0;
                y++;
            }
            c += '@';
        }
        if (y < win->_maxy) {
            curses_put(win, y, x, c | attrs);
            x++;
        }
    }
    if (x >= win->_maxx) {
        x = 0;
        y++;
    }
    if (y >= win->_maxy) {
        /* no scrolling: stay on the last cell */
        y = win->_maxy - 1;
        x = win->_maxx - 1;
        win->_cury = y;
        win->_curx = x;
        return ERR;
    }
    win->_cury = y;
    win->_curx = x;
    return OK;
}

int waddstr(WINDOW *win, const char *s)
{
    while (*s != '\0') {
        if (waddch(win, (chtype)(*s & A_CHARTEXT)) == ERR)
            return ERR;
        s++;
    }
    return OK;
}

static char curses_printw_buf[2048];

int wprintw(WINDOW *win, const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vsnprintf(curses_printw_buf, 2048, fmt, args);
    va_end(args);
    return waddstr(win, curses_printw_buf);
}

int mvwprintw(WINDOW *win, int y, int x, const char *fmt, ...)
{
    va_list args;

    if (wmove(win, y, x) == ERR)
        return ERR;
    va_start(args, fmt);
    vsnprintf(curses_printw_buf, 2048, fmt, args);
    va_end(args);
    return waddstr(win, curses_printw_buf);
}

int printw(const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vsnprintf(curses_printw_buf, 2048, fmt, args);
    va_end(args);
    return waddstr(stdscr, curses_printw_buf);
}

int mvprintw(int y, int x, const char *fmt, ...)
{
    va_list args;

    if (wmove(stdscr, y, x) == ERR)
        return ERR;
    va_start(args, fmt);
    vsnprintf(curses_printw_buf, 2048, fmt, args);
    va_end(args);
    return waddstr(stdscr, curses_printw_buf);
}

chtype winch(WINDOW *win)
{
    return win->_cells[win->_cury * win->_stride + win->_curx];
}

int werase(WINDOW *win)
{
    curses_blank(win);
    win->_cury = 0;
    win->_curx = 0;
    return OK;
}

int wclear(WINDOW *win)
{
    werase(win);
    win->_clear = 1;
    return OK;
}

int wclrtoeol(WINDOW *win)
{
    int x;

    for (x = win->_curx; x < win->_maxx; x++)
        curses_put(win, win->_cury, x, ' ');
    return OK;
}

int wclrtobot(WINDOW *win)
{
    int y, x;

    wclrtoeol(win);
    for (y = win->_cury + 1; y < win->_maxy; y++)
        for (x = 0; x < win->_maxx; x++)
            curses_put(win, y, x, ' ');
    return OK;
}

int wstandout(WINDOW *win)
{
    win->_attrs |= A_STANDOUT;
    return OK;
}

int wstandend(WINDOW *win)
{
    win->_attrs = 0;
    return OK;
}

int wattron(WINDOW *win, int attrs)
{
    if (attrs & V32TERM_COLOR)
        win->_attrs &= ~V32TERM_COLOR;
    win->_attrs |= attrs;
    return OK;
}

int wattroff(WINDOW *win, int attrs)
{
    win->_attrs &= ~attrs;
    return OK;
}

int touchwin(WINDOW *win)
{
    if (win != NULL && win != curscr)
        curses_touch_all(win);
    return OK;
}

int clearok(WINDOW *win, int flag)
{
    if (win == curscr)
        curses_clear_next = flag;
    else
        win->_clear = flag;
    return OK;
}

/* Makes the screen match the window. Only rows changed since the last
 * refresh are copied -- which is why a program must touchwin() a window
 * that another one was drawn over, exactly as on a real terminal. */
static void curses_refresh_one(WINDOW *win)
{
    int y, x, cell, ink;
    chtype *row;

    if (win == curscr) {
        /* "redraw the screen as curses believes it is" */
        curses_be_redraw();
        curses_be_flush(curscr->_cury, curscr->_curx);
        return;
    }
    if (curses_clear_next || win->_clear) {
        if (curses_clear_next || (win->_maxy == LINES && win->_maxx == COLS))
            curses_be_clear();
        curses_clear_next = 0;
        win->_clear = 0;
        curses_touch_all(win);
        curses_be_redraw();
    }
    for (y = 0; y < win->_maxy; y++) {
        if (!win->_dirty[y])
            continue;
        win->_dirty[y] = 0;
        curses_shown = win;
        row = win->_cells + y * win->_stride;
        for (x = 0; x < win->_maxx; x++) {
            cell = row[x];
            if (curses_ink_hook != NULL) {
                ink = curses_ink_hook(win, y, x, cell & A_CHARTEXT);
                if (ink >= 0)
                    cell = (cell & ~V32TERM_COLOR) | V32TERM_INK(ink);
            }
            curses_be_set(win->_begy + y, win->_begx + x, cell);
        }
    }
    if (curscr != NULL) {
        curscr->_cury = win->_begy + win->_cury;
        curscr->_curx = win->_begx + win->_curx;
    }
    curses_be_flush(win->_begy + win->_cury, win->_begx + win->_curx);
}

/* A signal handler may call refresh() while the program is inside one (bounce draws from SIGALRM).  The state a refresh
 * builds -- the back end's picture, the rows' dirty flags -- is not re-entrant, so a refresh that arrives during another is
 * only noted, and the outer one performs it when it has finished.  (A handler runs when a system call returns, which is
 * inside curses_refresh_one, never between the check of the queue and the clearing of in_refresh.) */
#define CURSES_PENDING 4
static int curses_in_refresh;
static WINDOW *curses_pending[CURSES_PENDING];
static int curses_pending_head, curses_pending_tail;

static int wrefresh_u(WINDOW *win)
{
    int k;

    if (win == NULL)
        return ERR;
    if (curses_in_refresh) {
        for (k = curses_pending_head; k != curses_pending_tail; k = (k + 1) % CURSES_PENDING)
            if (curses_pending[k] == win)
                return OK;
        if ((curses_pending_tail + 1) % CURSES_PENDING != curses_pending_head) {
            curses_pending[curses_pending_tail] = win;
            curses_pending_tail = (curses_pending_tail + 1) % CURSES_PENDING;
        }
        /* a full queue loses nothing: the rows stay dirty for the next refresh */
        return OK;
    }
    curses_in_refresh = 1;
    if (curses_ended) {
        curses_ended = 0;
        curses_be_resume();
    }
    curses_refresh_one(win);
    while (curses_pending_head != curses_pending_tail) {
        win = curses_pending[curses_pending_head];
        curses_pending_head = (curses_pending_head + 1) % CURSES_PENDING;
        curses_refresh_one(win);
    }
    curses_in_refresh = 0;
    return OK;
}

int box(WINDOW *win, chtype vertical, chtype horizontal)
{
    int y, x;

    if (vertical == 0)
        vertical = '|';
    if (horizontal == 0)
        horizontal = '-';
    for (x = 0; x < win->_maxx; x++) {
        curses_put(win, 0, x, horizontal);
        curses_put(win, win->_maxy - 1, x, horizontal);
    }
    for (y = 0; y < win->_maxy; y++) {
        curses_put(win, y, 0, vertical);
        curses_put(win, y, win->_maxx - 1, vertical);
    }
    return OK;
}

int mvwaddch(WINDOW *win, int y, int x, chtype ch)
{
    if (wmove(win, y, x) == ERR)
        return ERR;
    return waddch(win, ch);
}

int mvwaddstr(WINDOW *win, int y, int x, const char *s)
{
    if (wmove(win, y, x) == ERR)
        return ERR;
    return waddstr(win, s);
}

chtype mvwinch(WINDOW *win, int y, int x)
{
    if (wmove(win, y, x) == ERR)
        return (chtype) ERR;
    return winch(win);
}

static int curses_getkey(WINDOW *win)
{
    wrefresh(win);
    return curses_be_getkey();
}

int wgetch(WINDOW *win)
{
    int c = curses_getkey(win);

    /* a terminal back end has switched the terminal's echo off: curses shows the key itself, as it does everywhere */
    if (curses_be_echoes && curses_m_echo && c >= 0 && c < 256 && c != 8 && c != 127) {
        waddch(win, (chtype)c);
        wrefresh(win);
    }
    return c;
}

/* Reads a line into buf, echoing it in the window. Backspace edits.  Keys arrive one at a time while it runs, and the
 * function keys are decoded (and ignored), whatever the program set. */
int wgetnstr(WINDOW *win, char *buf, int n)
{
    int len = 0;
    int c;
    int cbreak_was = curses_m_cbreak, nodelay_was = curses_m_nodelay, delay_was = curses_m_delay, keypad_was = curses_m_keypad;

    curses_m_cbreak = 1;
    curses_m_nodelay = 0;
    curses_m_delay = 0;
    curses_m_keypad = 1;
    curses_be_modes();
    for (;;) {
        c = curses_getkey(win);
        if (c == ERR || c == '\n' || c == '\r' || c == V32KEY_ESC)
            break;
        if (c == KEY_BACKSPACE || c == 127) {
            if (len > 0 && win->_curx > 0) {
                len--;
                win->_curx--;
                curses_put(win, win->_cury, win->_curx, ' ');
            }
            continue;
        }
        if (len < n - 1 && c >= ' ' && c < 127) {
            buf[len++] = (char)c;
            waddch(win, (chtype)c);
        }
    }
    buf[len] = '\0';
    curses_m_cbreak = cbreak_was;
    curses_m_nodelay = nodelay_was;
    curses_m_delay = delay_was;
    curses_m_keypad = keypad_was;
    curses_be_modes();
    wrefresh(win);
    return OK;
}

static char curses_unctrl_buf[4];

char *unctrl(chtype ch)
{
    int c = ch & A_CHARTEXT;

    if (c < ' ') {
        curses_unctrl_buf[0] = '^';
        curses_unctrl_buf[1] = (char)(c + '@');
        curses_unctrl_buf[2] = '\0';
    } else if (c == 127) {
        curses_unctrl_buf[0] = '^';
        curses_unctrl_buf[1] = '?';
        curses_unctrl_buf[2] = '\0';
    } else {
        curses_unctrl_buf[0] = (char)c;
        curses_unctrl_buf[1] = '\0';
    }
    return curses_unctrl_buf;
}

static int mvcur_u(int old_y, int old_x, int new_y, int new_x)
{
    old_y = old_y;
    old_x = old_x;
    curses_be_goto(new_y, new_x);
    return OK;
}

int beep(void)
{
    return OK;
}

int flushinp(void)
{
    curses_be_flushinp();
    return OK;
}

int baudrate(void)
{
    return 38400;
}

int erasechar(void)
{
    return KEY_BACKSPACE;
}

int killchar(void)
{
    return 21;      /* ^U */
}

int flash(void)
{
    return OK;
}

int napms(int ms)
{
    curses_be_wait(ms);
    return OK;
}

int waddnstr(WINDOW *win, const char *s, int n)
{
    while (*s != '\0' && n-- != 0)
        if (waddch(win, (chtype)(*s++ & A_CHARTEXT)) == ERR)
            return ERR;
    return OK;
}

/* insert a character at the cursor: the rest of the line moves right */
int winsch(WINDOW *win, chtype ch)
{
    int x;

    for (x = win->_maxx - 1; x > win->_curx; x--)
        curses_put(win, win->_cury, x, win->_cells[win->_cury * win->_stride + x - 1]);
    curses_put(win, win->_cury, win->_curx, ch | win->_attrs);
    return OK;
}

/* delete the character at the cursor: the rest of the line moves left */
int wdelch(WINDOW *win)
{
    int x;

    for (x = win->_curx; x < win->_maxx - 1; x++)
        curses_put(win, win->_cury, x, win->_cells[win->_cury * win->_stride + x + 1]);
    curses_put(win, win->_cury, win->_maxx - 1, ' ');
    return OK;
}

/* ---- terminal modes -------------------------------------------------------------------------------------------- */

int cbreak(void)
{
    curses_m_cbreak = 1;
    curses_m_delay = 0;
    curses_be_modes();
    return OK;
}

int nocbreak(void)
{
    curses_m_cbreak = 0;
    curses_m_delay = 0;
    curses_be_modes();
    return OK;
}

int crmode(void)
{
    return cbreak();
}

int nocrmode(void)
{
    return nocbreak();
}

int raw(void)
{
    curses_m_raw = 1;
    curses_be_modes();
    return OK;
}

int noraw(void)
{
    curses_m_raw = 0;
    curses_be_modes();
    return OK;
}

int echo(void)
{
    curses_m_echo = 1;
    return OK;
}

int noecho(void)
{
    curses_m_echo = 0;
    return OK;
}

int nl(void)
{
    curses_m_nl = 1;
    curses_be_modes();
    return OK;
}

int nonl(void)
{
    curses_m_nl = 0;
    curses_be_modes();
    return OK;
}

int nodelay(WINDOW *win, int flag)
{
    (void)win;
    curses_m_nodelay = flag != 0;
    return OK;
}

int halfdelay(int tenths)
{
    if (tenths < 1 || tenths > 255)
        return ERR;
    curses_m_cbreak = 1;
    curses_m_delay = tenths;
    curses_be_modes();
    return OK;
}

int keypad(WINDOW *win, int flag)
{
    (void)win;
    curses_m_keypad = flag != 0;
    return OK;
}

static int curs_set_u(int visibility)
{
    int was = curses_cursor;

    if (visibility < 0 || visibility > 2)
        return ERR;
    curses_cursor = visibility;
    curses_be_cursor(visibility);
    return was;
}

/* Once there are threads, what writes to the terminal holds __v32_curses_lock (lock.c), so two threads' refreshes do not mix their
 * output.  Drawing into the windows needs no lock: it makes no system call, and the library has no safe points.  wgetch does not hold
 * the lock while it waits for a key (one thread reads the keyboard while another animates the screen). */
#define CLOCKED(type, call) { type r_; int t_ = V32_RLOCK(__v32_curses_lock); r_ = call; V32_RUNLOCK(__v32_curses_lock, t_); return r_; }
WINDOW *initscr(void) CLOCKED(WINDOW *, initscr_u())
int endwin(void) CLOCKED(int, endwin_u())
int wrefresh(WINDOW *win) CLOCKED(int, wrefresh_u(win))
int mvcur(int old_y, int old_x, int new_y, int new_x) CLOCKED(int, mvcur_u(old_y, old_x, new_y, new_x))
int curs_set(int visibility) CLOCKED(int, curs_set_u(visibility))
