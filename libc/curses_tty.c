/* curses_tty.c -- curses' back end on a terminal: file descriptor 1 is written with cursor-addressing escape sequences,
 * file descriptor 0 is read through termios.  This is what v32nix's console is (an 80x24 grid that understands the ANSI
 * subset below); it is linked instead of curses_term.c in libc-v32nix.v32a and uses nothing of v32term.
 *
 *   output  ESC[y;xH  ESC[2J  ESC[0m  ESC[7m  ESC[?25l  ESC[?25h  and the characters.  Nothing else is ever sent, so a
 *           console that swallows any other sequence loses nothing.
 *   input   a key is a character; with keypad() on, ESC [ A..D, H, F, n~ and ESC O P..S become KEY_UP ... KEY_F(4).
 *
 * Words, not bytes: a char is a whole word on Vircon32 and so is each character written or read here.
 *
 * Colour (A_INK) is dropped.  A_REVERSE is sent as ESC[7m / ESC[0m, which the v32nix console accepts and ignores. */
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <curses.h>
#include "curses_be.h"

const int curses_be_echoes = 1;

static int rows, cols;
static int *want;                       /* what should be on screen, rows * cols cells */
static int *shown;                      /* what is: -1 unknown */
static int need_cls;                    /* the next flush starts with ESC[2J */
static int cursor_valid;                /* the terminal's cursor is where the last flush put it */
static int last_cy, last_cx;
static int active;                      /* between curses_be_resume and curses_be_end */
static int have_tio;                    /* stdin is a terminal and `saved` holds its modes */
static struct termios saved;

/* ---- output --------------------------------------------------------------------------------------------------------
 * Everything is collected in one buffer and written with write(); a refresh is one write unless it does not fit.  Only
 * wrefresh() (which never runs twice at once, see curses.c) and the calls below that build their own short buffers write. */
#define OBUF 1024
static int obuf[OBUF];
static int olen;

static void out_write(const int *p, int n)
{
    int r;

    while (n > 0) {
        r = write(1, p, n);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            return;
        }
        if (r == 0)
            return;
        p += r;
        n -= r;
    }
}

static void oflush(void)
{
    out_write(obuf, olen);
    olen = 0;
}

static void oput(int c)
{
    if (olen >= OBUF)
        oflush();
    obuf[olen++] = c;
}

static void onum(int n)
{
    if (n >= 10)
        onum(n / 10);
    oput('0' + n % 10);
}

static void ocsi(void)
{
    oput(27);
    oput('[');
}

static void ocup(int y, int x)
{
    ocsi();
    onum(y + 1);
    oput(';');
    onum(x + 1);
    oput('H');
}

/* a cell as the console will take it: a printable character, and whether it is reversed */
static int cell_norm(int cell)
{
    int c = cell & A_CHARTEXT;

    if (c < ' ' || c == 127)
        c = '?';
    return c | (cell & A_REVERSE);
}

int curses_be_init(void)
{
    struct winsize ws;
    int r = 24, c = 80, i;

    fflush(stdout);                     /* what the program printed before initscr comes first */
    if (ioctl(0, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 && ws.ws_col > 0) {
        r = (int)ws.ws_row;
        c = (int)ws.ws_col;
    }
    free(want);
    free(shown);
    want = (int *)malloc(r * c * sizeof(int));
    shown = (int *)malloc(r * c * sizeof(int));
    if (want == NULL || shown == NULL) {
        free(want);
        free(shown);
        want = shown = NULL;
        return -1;
    }
    rows = r;
    cols = c;
    LINES = r;
    COLS = c;
    for (i = 0; i < r * c; i++) {
        want[i] = ' ';
        shown[i] = -1;
    }
    return 0;
}

/* The termios a program asked for, on top of the modes the terminal had when curses started.  ECHO is always off: with
 * echo() on, getch() shows the key itself (curses.c), as every curses does.  A pending nodelay()/halfdelay() needs no
 * VMIN/VTIME: getkey() polls. */
static void apply_modes(void)
{
    struct termios t;

    if (!active || !have_tio)
        return;
    t = saved;
    t.c_lflag &= ~ECHO;
    if (curses_m_cbreak || curses_m_raw)
        t.c_lflag &= ~ICANON;
    if (curses_m_raw) {
        t.c_lflag &= ~ISIG;
        t.c_iflag &= ~IXON;
    }
    if (curses_m_nl == 1)
        t.c_iflag |= ICRNL;
    else if (curses_m_nl == 0)
        t.c_iflag &= ~ICRNL;
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    tcsetattr(0, TCSANOW, &t);
}

void curses_be_resume(void)
{
    int i;

    have_tio = tcgetattr(0, &saved) == 0;
    active = 1;
    apply_modes();
    for (i = 0; i < rows * cols; i++)
        shown[i] = -1;
    cursor_valid = 0;
}

void curses_be_end(void)
{
    fflush(stdout);
    if (!active)
        return;
    /* the last line, the cursor visible: what the shell's next output continues from */
    olen = 0;
    ocsi();
    oput('?');
    oput('2');
    oput('5');
    oput('h');
    ocup(rows - 1, 0);
    oput('\n');
    oflush();
    if (have_tio)
        tcsetattr(0, TCSANOW, &saved);
    active = 0;
    cursor_valid = 0;
}

void curses_be_clear(void)
{
    int i;

    for (i = 0; i < rows * cols; i++)
        want[i] = ' ';
    need_cls = 1;
}

void curses_be_redraw(void)
{
    int i;

    for (i = 0; i < rows * cols; i++)
        shown[i] = -1;
    cursor_valid = 0;
}

void curses_be_set(int y, int x, int cell)
{
    if (y < 0 || y >= rows || x < 0 || x >= cols)
        return;
    want[y * cols + x] = cell_norm(cell);
}

/* An unchanged cell between two changed ones this close is written again rather than moving the cursor over it. */
#define GAP 4

void curses_be_flush(int cy, int cx)
{
    int y, x, i, k, cur_y, cur_x, reverse = 0;

    olen = 0;
    if (need_cls) {
        ocsi();
        oput('2');
        oput('J');
        for (i = 0; i < rows * cols; i++)
            shown[i] = ' ';
        need_cls = 0;
        cursor_valid = 0;
    }
    cur_y = cur_x = -1;
    for (y = 0; y < rows; y++) {
        x = 0;
        while (x < cols) {
            i = y * cols + x;
            if (want[i] == shown[i]) {
                x++;
                continue;
            }
            if (cur_y != y || cur_x != x) {
                ocup(y, x);
                cur_y = y;
                cur_x = x;
            }
            while (x < cols) {
                i = y * cols + x;
                if (want[i] == shown[i]) {
                    /* the unchanged cells here: write them too when another change follows soon */
                    for (k = 0; x + k < cols && want[i + k] == shown[i + k]; k++)
                        ;
                    if (x + k >= cols || k > GAP)
                        break;
                }
                if ((want[i] & A_REVERSE) != reverse) {
                    reverse = want[i] & A_REVERSE;
                    ocsi();
                    oput(reverse ? '7' : '0');
                    oput('m');
                }
                oput(want[i] & A_CHARTEXT);
                shown[i] = want[i];
                x++;
                cur_x++;
            }
            if (cur_x >= cols)
                cur_x = -1;             /* the cursor waits at the last column: do not count on where it is */
        }
    }
    if (reverse) {
        ocsi();
        oput('0');
        oput('m');
    }
    if (cy < 0)
        cy = 0;
    if (cy >= rows)
        cy = rows - 1;
    if (cx < 0)
        cx = 0;
    if (cx >= cols)
        cx = cols - 1;
    if (olen > 0 || !cursor_valid || last_cy != cy || last_cx != cx) {
        ocup(cy, cx);
        last_cy = cy;
        last_cx = cx;
        cursor_valid = 1;
    }
    oflush();
}

/* a number as decimal characters at p; how many */
static int fmt_num(int *p, int v)
{
    int d = 1, n = 0;

    while (v / d >= 10)
        d *= 10;
    while (d > 0) {
        p[n++] = '0' + (v / d) % 10;
        d /= 10;
    }
    return n;
}

/* mvcur and curs_set may be called from a signal handler while a refresh is filling obuf: they use a buffer of their own */
void curses_be_goto(int y, int x)
{
    int local[24], n = 0;

    local[n++] = 27;
    local[n++] = '[';
    n += fmt_num(local + n, y + 1);
    local[n++] = ';';
    n += fmt_num(local + n, x + 1);
    local[n++] = 'H';
    out_write(local, n);
    cursor_valid = 0;
}

void curses_be_cursor(int visibility)
{
    int local[8], n = 0;

    local[n++] = 27;
    local[n++] = '[';
    local[n++] = '?';
    local[n++] = '2';
    local[n++] = '5';
    local[n++] = visibility == 0 ? 'l' : 'h';
    out_write(local, n);
}

void curses_be_modes(void)
{
    apply_modes();
}

void curses_be_wait(int ms)
{
    poll(NULL, 0, ms);
}

/* ---- input ----------------------------------------------------------------------------------------------------------- */

static int pushed[8];                   /* characters read ahead while telling an escape sequence from a bare ESC */
static int npushed;

void curses_be_flushinp(void)
{
    npushed = 0;
    tcflush(0, TCIFLUSH);
}

/* one character, waiting for it; a signal that interrupts the wait is not the end of it.  -1 at the end of the input. */
static int read1(void)
{
    int c, r;

    if (npushed > 0)
        return pushed[--npushed];
    for (;;) {
        r = read(0, &c, 1);
        if (r == 1)
            return c;
        if (r < 0 && errno == EINTR)
            continue;
        return -1;
    }
}

/* is a character waiting?  (FIONREAD counts what the console holds; a line's worth only once it is complete.) */
static int pending(void)
{
    int n = 0;

    if (npushed > 0)
        return 1;
    return ioctl(0, FIONREAD, &n) == 0 && n > 0;
}

/* Waits for input: timeout_ms < 0 for ever, 0 not at all.  1 when a character is there, 0 when not, -1 on error.  A
 * signal ends a timed wait (0): a program that ticks faster than its timeout would otherwise never see it run out. */
static int wait_input(int timeout_ms)
{
    struct pollfd p;
    int r;

    if (npushed > 0)
        return 1;
    for (;;) {
        p.fd = 0;
        p.events = POLLIN;
        p.revents = 0;
        r = poll(&p, 1, timeout_ms);
        if (r > 0)
            return 1;
        if (r == 0)
            return 0;
        if (errno == EINTR) {
            if (timeout_ms > 0)
                return 0;
            continue;
        }
        return -1;
    }
}

/* After an ESC: the key an escape sequence stands for, 27 for a bare ESC, -2 for a sequence that means nothing here. */
static int decode_escape(void)
{
    int c, p1 = 0, p2 = 0, second = 0, n = 0;

    if (!pending())
        return 27;
    c = read1();
    if (c == 'O') {
        if (!pending())
            return -2;
        c = read1();
        if (c >= 'P' && c <= 'S')
            return KEY_F(1 + c - 'P');
        return -2;
    }
    if (c != '[') {
        pushed[npushed++] = c;          /* ESC and then an ordinary key */
        return 27;
    }
    for (;;) {
        if (!pending() || n++ > 8)
            return -2;
        c = read1();
        if (c >= '0' && c <= '9') {
            if (second)
                p2 = p2 * 10 + c - '0';
            else
                p1 = p1 * 10 + c - '0';
        } else if (c == ';') {
            second = 1;
        } else if (c >= 0x40 && c <= 0x7e) {
            break;
        } else if (c != '?') {
            return -2;
        }
    }
    (void)p2;
    switch (c) {
    case 'A': return KEY_UP;
    case 'B': return KEY_DOWN;
    case 'C': return KEY_RIGHT;
    case 'D': return KEY_LEFT;
    case 'H': return KEY_HOME;
    case 'F': return KEY_END;
    case '~':
        switch (p1) {
        case 1: case 7: return KEY_HOME;
        case 2: return KEY_IC;
        case 3: return KEY_DC;
        case 4: case 8: return KEY_END;
        case 5: return KEY_PPAGE;
        case 6: return KEY_NPAGE;
        }
    }
    return -2;
}

int curses_be_getkey(void)
{
    int c, r;

    for (;;) {
        if (curses_m_nodelay) {
            if (wait_input(0) <= 0)
                return ERR;
        } else if (curses_m_delay > 0) {
            r = wait_input(curses_m_delay * 100);
            if (r <= 0)
                return ERR;
        }
        c = read1();
        if (c < 0)
            return ERR;
        if (c == 27 && curses_m_keypad) {
            c = decode_escape();
            if (c == -2)
                continue;
        }
        return c;
    }
}
