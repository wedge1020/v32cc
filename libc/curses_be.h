/* curses_be.h -- what libc/curses.c (the windows) asks of the screen under it.  Two implementations, never both in one library:
 *   curses_term.c  the v32term screen, gamepad keys: a bare cartridge (libc.v32a, libc-std.v32a)
 *   curses_tty.c   a terminal on file descriptors 0 and 1 that understands cursor addressing: v32nix (libc-v32nix*.v32a)
 * The core keeps the mode flags below; a back end that has a terminal to set applies them in curses_be_modes(). */
#ifndef V32_CURSES_BE_H
#define V32_CURSES_BE_H

extern int curses_m_cbreak;     /* cbreak() or raw(): keys arrive one at a time */
extern int curses_m_raw;        /* raw(): also no signal keys and no flow control */
extern int curses_m_echo;       /* echo(): getch() shows the key (1 at start, as in curses) */
extern int curses_m_nl;         /* nl() 1, nonl() 0, -1 not asked: leave the terminal's own setting */
extern int curses_m_nodelay;    /* getch() does not wait */
extern int curses_m_delay;      /* halfdelay(): tenths of a second getch() waits, 0 = forever */
extern int curses_m_keypad;     /* getch() decodes the function keys */

/* 1 when getch() must echo the key itself (the terminal's own echo is off), 0 when there is nothing to echo with */
extern const int curses_be_echoes;

int  curses_be_init(void);                      /* once per initscr: sets LINES and COLS; 0, or -1 when out of memory */
void curses_be_resume(void);                    /* entering curses mode (initscr, and the first refresh after endwin) */
void curses_be_end(void);                       /* endwin: leave curses mode, cursor on the bottom line */
void curses_be_clear(void);                     /* blank the screen */
void curses_be_redraw(void);                    /* forget what is on the screen: the next flush paints it all */
void curses_be_set(int y, int x, int cell);     /* what should be at (y, x) */
void curses_be_flush(int cy, int cx);           /* make the screen so, the cursor at (cy, cx) */
int  curses_be_getkey(void);                    /* one key, or ERR (-1) */
void curses_be_modes(void);                     /* the curses_m_* flags changed */
void curses_be_cursor(int visibility);          /* curs_set */
void curses_be_goto(int y, int x);              /* mvcur */
void curses_be_wait(int ms);                    /* napms */
void curses_be_flushinp(void);                  /* throw away typeahead */

#endif
