/* HOSTED-LIBC=v32nix -- curses on a terminal (libc/curses_tty.c, the v32nix flavour of the library), on a fake kernel whose
 * console is an 80x24 grid that understands what v32nix's console will (ESC[y;xH, ESC[H, ESC[2J, ESC[J, ESC[K, ESC[0m,
 * ESC[7m, ESC[?25l/h) and swallows other sequences.  Checks the escape sequences curses writes, the termios it sets, the keys
 * it decodes, nodelay/halfdelay, EINTR, a refresh from a signal handler, endwin and the return to curses mode. */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <termios.h>
#include <poll.h>
#include <curses.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include "check.h"

void v32_set_syscall(int (*fn)(int n, int a, int b, int c));

/* ---------------------------------------------------------------------------------------- the fake console */
#define R 24
#define C 80

static int scr[R][C];
static int cy, cx;
static int esc_state, nparams, params[4], qmark, have_digits;
static int unknown_seq, cursor_visible = 1, saw_reverse_on, saw_reverse_off;
static int n_writes, last_write_len;
static int out_log[4096], out_len;          /* everything written since the last mark() */

static int inq[512], inq_r, inq_w;
static int eintr_once;
static int read_lflag;                      /* c_lflag as it was when the last read began */
static int last_poll_timeout = -2, last_poll_n = -2, n_polls;
static int flushes;
static int signal_at_write_end;             /* a "signal handler" to run when the next write returns */
static struct termios tio;

static void scroll_up(void)
{
    int y;

    for (y = 1; y < R; y++)
        memcpy(scr[y - 1], scr[y], C * sizeof(int));
    for (y = 0; y < C; y++)
        scr[R - 1][y] = ' ';
}

static void newline(void)
{
    cx = 0;
    if (cy == R - 1)
        scroll_up();
    else
        cy++;
}

static void csi_final(int c)
{
    int p0 = nparams > 0 ? params[0] : 0, p1 = nparams > 1 ? params[1] : 0, x;

    switch (c) {
    case 'H': case 'f':
        cy = (p0 ? p0 : 1) - 1;
        cx = (p1 ? p1 : 1) - 1;
        if (cy < 0) cy = 0;
        if (cy >= R) cy = R - 1;
        if (cx < 0) cx = 0;
        if (cx >= C) cx = C - 1;
        return;
    case 'J':
        if (p0 == 2) {
            for (cy = 0; cy < R; cy++)
                for (x = 0; x < C; x++)
                    scr[cy][x] = ' ';
            cy = 0;                         /* the cursor stays in a real terminal; ours does not matter: curses never relies on it */
            cx = 0;
        } else {
            for (x = cx; x < C; x++)
                scr[cy][x] = ' ';
            for (cy = cy + 1; cy < R; cy++)
                for (x = 0; x < C; x++)
                    scr[cy][x] = ' ';
            cy = R - 1;
        }
        return;
    case 'K':
        for (x = p0 == 2 ? 0 : cx; x < C; x++)
            scr[cy][x] = ' ';
        return;
    case 'm':
        if (p0 == 7)
            saw_reverse_on++;
        else if (p0 == 0)
            saw_reverse_off++;
        return;
    case 'l': case 'h':
        if (qmark && p0 == 25) {
            cursor_visible = c == 'h';
            return;
        }
        break;
    case 'A': cy -= p0 ? p0 : 1; if (cy < 0) cy = 0; return;
    case 'B': cy += p0 ? p0 : 1; if (cy >= R) cy = R - 1; return;
    case 'C': cx += p0 ? p0 : 1; if (cx >= C) cx = C - 1; return;
    case 'D': cx -= p0 ? p0 : 1; if (cx < 0) cx = 0; return;
    }
    unknown_seq++;
}

static void console_put(int c)
{
    if (out_len < 4096)
        out_log[out_len++] = c;
    if (esc_state == 1) {
        if (c == '[') {
            esc_state = 2;
            nparams = 0;
            params[0] = params[1] = params[2] = params[3] = 0;
            qmark = 0;
            have_digits = 0;
        } else
            esc_state = 0;
        return;
    }
    if (esc_state == 2) {
        if (c >= '0' && c <= '9') {
            params[nparams] = params[nparams] * 10 + c - '0';
            have_digits = 1;
        } else if (c == ';') {
            if (nparams < 3)
                nparams++;
            have_digits = 0;
        } else if (c == '?') {
            qmark = 1;
        } else if (c >= 0x40 && c <= 0x7e) {
            if (have_digits || nparams > 0)
                nparams++;
            csi_final(c);
            esc_state = 0;
        } else {
            esc_state = 0;                  /* a control character abandons the sequence */
        }
        return;
    }
    if (c == 27) {
        esc_state = 1;
        return;
    }
    if (c == '\n') {
        newline();
        return;
    }
    if (c == '\r') {
        cx = 0;
        return;
    }
    if (c == '\b') {
        if (cx > 0)
            cx--;
        return;
    }
    if (cx >= C)
        newline();                          /* the lazy wrap */
    scr[cy][cx++] = c;
}

static void mark(void)
{
    out_len = 0;
    n_writes = 0;
}

static int count_in_log(int ch)
{
    int i, n = 0;

    for (i = 0; i < out_len; i++)
        if (out_log[i] == ch)
            n++;
    return n;
}

static void feed(const char *s)
{
    while (*s)
        inq[inq_w++ % 512] = *s++;
}

static void (*write_hook)(void);

static int kernel(int n, int a, int b, int c)
{
    int i, pending;
    int *p;

    switch (n) {
    case SYS_write:
        if (a != 1 && a != 2)
            return -EBADF;
        n_writes++;
        last_write_len = c;
        p = (int *)b;
        for (i = 0; i < c; i++)
            console_put(p[i]);
        if (write_hook) {
            void (*h)(void) = write_hook;
            write_hook = NULL;
            h();                            /* the signal that arrives as the call returns */
        }
        return c;
    case SYS_read:
        if (a != 0)
            return -EBADF;
        read_lflag = tio.c_lflag;
        if (eintr_once) {
            eintr_once = 0;
            return -EINTR;
        }
        pending = inq_w - inq_r;
        if (pending <= 0)
            return 0;                       /* the end of the input */
        if (pending > c)
            pending = c;
        p = (int *)b;
        for (i = 0; i < pending; i++)
            p[i] = inq[inq_r++ % 512];
        return pending;
    case SYS_poll: {
        int *pf = (int *)a;
        last_poll_n = b;
        last_poll_timeout = c;
        n_polls++;
        if (b == 0)
            return 0;
        pf[2] = (inq_w > inq_r) ? 1 : 0;
        return pf[2] ? 1 : 0;
    }
    case SYS_ioctl:
        if (a < 0 || a > 2)
            return -ENOTTY;
        if (b == TCGETS) {
            *(struct termios *)c = tio;
            return 0;
        }
        if (b == TCSETS || b == TCSETSW || b == TCSETSF) {
            tio = *(struct termios *)c;
            return 0;
        }
        if (b == TIOCGWINSZ) {
            ((struct winsize *)c)->ws_row = R;
            ((struct winsize *)c)->ws_col = C;
            return 0;
        }
        if (b == FIONREAD) {
            *(int *)c = inq_w - inq_r;
            return 0;
        }
        if (b == TCFLSH) {
            flushes++;
            inq_r = inq_w;
            return 0;
        }
        return -EINVAL;
    case SYS_exit:
        return 0;
    }
    return -ENOSYS;
}

static int row_is(int y, int x, const char *s)
{
    while (*s)
        if (scr[y][x++] != *s++)
            return 0;
    return 1;
}

/* a "signal handler": draws and refreshes, as bounce's SIGALRM handler does */
static void handler(void)
{
    mvaddch(7, 0, 'Q');
    refresh();
}

int main(void)
{
    int y, x, c, i, writes, n;
    char buf[16];

    memset(&tio, 0, sizeof tio);
    tio.c_iflag = ICRNL | IXON;
    tio.c_oflag = OPOST | ONLCR;
    tio.c_lflag = ISIG | ICANON | ECHO;
    tio.c_cc[VMIN] = 1;
    for (y = 0; y < R; y++)
        for (x = 0; x < C; x++)
            scr[y][x] = 'x';                /* whatever was on the screen before */
    v32_set_syscall(kernel);

    /* ---- initscr: size from the console, echo off, the screen cleared ---- */
    printf("before");                       /* stdout is flushed before curses writes */
    initscr();
    CHECK(stdscr != NULL);
    CHECK(LINES == 24 && COLS == 80);
    CHECK(!(tio.c_lflag & ECHO));           /* curses echoes by itself */
    CHECK(tio.c_lflag & ICANON);            /* until cbreak() */
    CHECK(!isendwin());
    refresh();
    CHECK(scr[5][5] == ' ' && scr[23][79] == ' ');      /* ESC[2J */
    CHECK(unknown_seq == 0);
    CHECK(out_log[0] == 'b' && out_log[5] == 'e' && out_log[6] == 27 && out_log[7] == '[');     /* "before" came first */

    /* ---- modes ---- */
    cbreak();
    CHECK(!(tio.c_lflag & ICANON) && (tio.c_lflag & ISIG));
    nocbreak();
    CHECK(tio.c_lflag & ICANON);
    crmode();
    CHECK(!(tio.c_lflag & ICANON));
    raw();
    CHECK(!(tio.c_lflag & ISIG) && !(tio.c_iflag & IXON));
    noraw();
    CHECK((tio.c_lflag & ISIG) && (tio.c_iflag & IXON));
    nonl();
    CHECK(!(tio.c_iflag & ICRNL));
    nl();
    CHECK(tio.c_iflag & ICRNL);
    noecho();
    CHECK(!(tio.c_lflag & ECHO));

    /* ---- drawing: one write per refresh, only what changed ---- */
    mvaddstr(2, 3, "Hello");
    mark();
    refresh();
    CHECK(n_writes == 1);
    CHECK(row_is(2, 3, "Hello") && scr[2][2] == ' ' && scr[2][8] == ' ');
    CHECK(cy == 2 && cx == 8);              /* the cursor is where curses left it */
    CHECK(out_len < 30);

    mark();
    refresh();
    CHECK(n_writes == 0);                   /* nothing changed: nothing written */

    mvaddch(2, 3, 'J');
    mark();
    refresh();
    CHECK(n_writes == 1 && row_is(2, 3, "Jello"));
    CHECK(out_len < 16);

    mvaddch(10, 10, 'a');
    mvaddch(10, 13, 'b');                   /* a gap of two: written over, not skipped with another move */
    mark();
    refresh();
    CHECK(scr[10][10] == 'a' && scr[10][13] == 'b');
    CHECK(count_in_log('H') == 2);          /* one move to the run, one to leave the cursor where the window's is */
    mvaddch(12, 10, 'a');
    mvaddch(12, 40, 'b');                   /* a long gap: a move */
    mark();
    refresh();
    CHECK(scr[12][10] == 'a' && scr[12][40] == 'b');
    CHECK(count_in_log('H') == 3);

    attron(A_REVERSE);
    mvaddstr(14, 0, "rev");
    attroff(A_REVERSE);
    mvaddstr(14, 3, "ok");
    refresh();
    CHECK(row_is(14, 0, "revok"));
    CHECK(saw_reverse_on == 1 && saw_reverse_off >= 1);

    /* the last cell of the screen does not scroll it */
    mvaddch(23, 78, 'y');
    mvaddch(23, 79, 'z');
    refresh();
    CHECK(scr[23][78] == 'y' && scr[23][79] == 'z' && scr[0][0] != 'y');

    /* ---- a control character is shown, not sent ---- */
    mvaddch(16, 0, 1);
    refresh();
    CHECK(scr[16][0] == '^' && scr[16][1] == 'A');

    /* ---- cursor ---- */
    CHECK(curs_set(0) == 1 && !cursor_visible);
    CHECK(curs_set(1) == 0 && cursor_visible);
    CHECK(curs_set(5) == ERR);
    mvcur(0, 0, 4, 5);
    CHECK(cy == 4 && cx == 5);

    /* ---- keys ---- */
    feed("ab");
    CHECK(getch() == 'a');
    CHECK(getch() == 'b');
    CHECK(getch() == ERR);                  /* the end of the input */

    eintr_once = 1;
    feed("c");
    CHECK(getch() == 'c');                  /* a read interrupted by a signal is retried */

    echo();
    move(5, 0);
    feed("z");
    CHECK(getch() == 'z');
    CHECK(scr[5][0] == 'z');                /* curses echoed it */
    noecho();
    feed("y");
    CHECK(getch() == 'y' && scr[5][1] == ' ');

    /* ---- function keys: only with keypad() ---- */
    feed("\033[A");
    CHECK(getch() == 27 && getch() == '[' && getch() == 'A');
    keypad(stdscr, TRUE);
    feed("\033[A\033[B\033[C\033[D");
    CHECK(getch() == KEY_UP && getch() == KEY_DOWN && getch() == KEY_RIGHT && getch() == KEY_LEFT);
    feed("\033[H\033[F\033[2~\033[3~\033[5~\033[6~\033[1~\033[4~");
    CHECK(getch() == KEY_HOME && getch() == KEY_END && getch() == KEY_IC && getch() == KEY_DC);
    CHECK(getch() == KEY_PPAGE && getch() == KEY_NPAGE && getch() == KEY_HOME && getch() == KEY_END);
    feed("\033OP\033OQ\033OR\033OS");
    CHECK(getch() == KEY_F(1) && getch() == KEY_F(2) && getch() == KEY_F(3) && getch() == KEY_F(4));
    CHECK(KEY_F(4) == KEY_F0 + 4 && KEY_UP > 255);
    feed("\033");
    CHECK(getch() == 27);                   /* a bare ESC */
    feed("\033x");
    CHECK(getch() == 27 && getch() == 'x'); /* ESC and then an ordinary key */
    feed("\033[99Zk");
    CHECK(getch() == 'k');                  /* a sequence that means nothing is dropped */
    feed("\033[1;5A");
    CHECK(getch() == KEY_UP);               /* parameters after the first are ignored */
    keypad(stdscr, FALSE);

    /* ---- nodelay and halfdelay ---- */
    nodelay(stdscr, TRUE);
    n = n_polls;
    CHECK(getch() == ERR);
    CHECK(n_polls == n + 1 && last_poll_n == 1 && last_poll_timeout == 0);
    feed("n");
    CHECK(getch() == 'n');
    nodelay(stdscr, FALSE);

    CHECK(halfdelay(0) == ERR && halfdelay(256) == ERR);
    nocbreak();
    CHECK(halfdelay(5) == OK);
    CHECK(!(tio.c_lflag & ICANON));         /* halfdelay is a kind of cbreak */
    CHECK(getch() == ERR);
    CHECK(last_poll_timeout == 500);
    feed("h");
    CHECK(getch() == 'h');
    cbreak();
    n = n_polls;
    CHECK(getch() == ERR);                  /* cbreak() ends the time-out: this read is a plain one, and ends at the end of input */
    CHECK(n_polls == n);

    /* ---- napms, flushinp ---- */
    napms(100);
    CHECK(last_poll_n == 0 && last_poll_timeout == 100);
    feed("junk");
    flushinp();
    CHECK(flushes == 1);
    CHECK(getch() == ERR);

    /* ---- getnstr reads a line a key at a time, whatever the mode ---- */
    nocbreak();
    CHECK(tio.c_lflag & ICANON);
    feed("hi\n");
    move(18, 0);
    getnstr(buf, 10);
    CHECK(strcmp(buf, "hi") == 0);
    CHECK(!(read_lflag & ICANON));
    CHECK(tio.c_lflag & ICANON);            /* put back */
    CHECK(row_is(18, 0, "hi"));
    cbreak();

    /* ---- a refresh from a signal handler while one is under way ---- */
    mvaddch(8, 0, 'P');
    write_hook = handler;
    mark();
    refresh();
    CHECK(n_writes == 2);                   /* the nested one waited for the outer to finish */
    CHECK(scr[8][0] == 'P' && scr[7][0] == 'Q');

    /* and one from a handler while the program is only reading */
    mvaddch(9, 0, 'R');
    refresh();
    CHECK(scr[9][0] == 'R');

    /* ---- endwin: the terminal as it was, the cursor on the last line ---- */
    endwin();
    CHECK(isendwin());
    CHECK((tio.c_lflag & ECHO) && (tio.c_lflag & ICANON));
    CHECK(cy == R - 1 && cx == 0);
    CHECK(scr[22][78] == 'y');              /* the newline scrolled the picture up one line */
    CHECK(cursor_visible);

    /* the next refresh is a new beginning: modes again, and the whole picture */
    refresh();
    CHECK(!isendwin());
    CHECK(!(tio.c_lflag & ECHO));
    CHECK(row_is(2, 3, "Jello") && scr[23][79] == 'z');

    CHECK(unknown_seq == 0);
    v32_set_syscall(NULL);
    return 0;
}
