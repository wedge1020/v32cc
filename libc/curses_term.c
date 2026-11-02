/* curses_term.c -- curses' back end on the v32term screen: for a bare cartridge, where the program owns the frame buffer
 * and the keys come from the gamepad.  Under v32nix the kernel owns the console: that library has curses_tty.c instead. */
#include <curses.h>
#include "curses_be.h"

const int curses_be_echoes = 0;

int curses_be_init(void)
{
    v32term_init();
    return 0;
}

void curses_be_resume(void)
{
}

/* like a terminal leaving curses mode: the picture stays, and plain output continues from the bottom line */
void curses_be_end(void)
{
    v32term_goto(V32TERM_ROWS - 1, 0);
    v32term_attr(0);
    v32term_flush();
}

void curses_be_clear(void)
{
    v32term_clear();
}

void curses_be_redraw(void)
{
    v32term_redraw();
}

void curses_be_set(int y, int x, int cell)
{
    v32term_set(y, x, cell);
}

void curses_be_flush(int cy, int cx)
{
    (void)cy;
    (void)cx;
    v32term_flush();
}

int curses_be_getkey(void)
{
    return v32term_getkey();
}

void curses_be_modes(void)
{
}

void curses_be_cursor(int visibility)
{
    (void)visibility;
}

void curses_be_goto(int y, int x)
{
    v32term_goto(y, x);
}

void curses_be_wait(int ms)
{
    int frames = (ms * 60 + 999) / 1000;
    while (frames-- > 0)
        v32term_frame();
}

void curses_be_flushinp(void)
{
}
