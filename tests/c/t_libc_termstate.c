/* HOSTED -- the terminal's state is public: want/shown/dirty/palette, for programs that build on the terminal (V32DOS). */
#include <stdio.h>
#include <v32term.h>
#include "check.h"

int main(void)
{
    v32_stdio_terminal();
    v32_exit_prompt = NULL;
    v32term_clear();
    v32term_flush();
    CHECK(!v32term_dirty);
    CHECK(!v32term_changed(3, 4));

    v32term_set(3, 4, 'x');
    CHECK(v32term_dirty);
    CHECK(v32term_changed(3, 4));
    CHECK(!v32term_changed(3, 5));
    CHECK(v32term_want[3 * V32TERM_COLS + 4] == 'x');

    v32term_flush();
    CHECK(!v32term_dirty);
    CHECK(!v32term_changed(3, 4));
    CHECK(v32term_shown[3 * V32TERM_COLS + 4] == 'x');

    /* writing the state directly, then saying which cells */
    v32term_want[10 * V32TERM_COLS + 2] = 'q';
    v32term_want[10 * V32TERM_COLS + 7] = 'r';
    v32term_dirty_range(10 * V32TERM_COLS + 2, 10 * V32TERM_COLS + 7);
    CHECK(v32term_dirty && v32term_dirty_first == 10 * V32TERM_COLS + 2 && v32term_dirty_last == 10 * V32TERM_COLS + 7);
    CHECK(v32term_changed(10, 2) && v32term_changed(10, 7) && !v32term_changed(10, 3));
    v32term_flush();
    CHECK(!v32term_changed(10, 7));
    CHECK(v32term_find("q", 10, 10));

    /* a palette change repaints everything */
    CHECK(v32term_palette_get(V32INK_RED) == v32term_palette[V32INK_RED]);
    v32term_palette_set(V32INK_RED, 0xFF0000FF);
    CHECK(v32term_palette[V32INK_RED] == 0xFF0000FF);
    CHECK(v32term_dirty && v32term_changed(0, 0));
    v32term_flush();
    CHECK(!v32term_changed(0, 0));
    return 0;
}
