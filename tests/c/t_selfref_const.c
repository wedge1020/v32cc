/* A `const struct S *` member inside S's own body: the const copy of S is made while S is incomplete and must be completed
 * with it (dereferencing it used to say "member access on incomplete type const struct S"; v32as 20261205's srcnote_t is this). */
#include "check.h"

typedef struct note { int kind; int n; const struct note *next; } note_t;

struct fw;                                                          /* forward declared, defined later */
struct fw { int v; const struct fw *next; const struct fw *prev; volatile int w; };

union un { int i; const union un *u; };

static int sum_notes(const note_t *n)
{
    int s = 0;
    for (; n != 0; n = n->next)
        s += n->kind * 10 + n->n;
    return s;
}

static int sum_fw(const struct fw *f)
{
    int s = 0;
    for (; f != 0; f = f->next)
        s += f->v + (f->prev ? f->prev->v : 0);
    return s;
}

void main(void)
{
    note_t c = { 3, 4, 0 }, b = { 2, 5, &c }, a = { 1, 6, &b };
    struct fw x = { 1, 0, 0, 0 }, y = { 2, 0, 0, 0 };
    union un u1, u2;

    CHECK(sum_notes(&a) == 16 + 25 + 34);
    CHECK(a.next->next->kind == 3);
    CHECK(sizeof(note_t) == 3);

    x.next = &y;
    y.prev = &x;
    CHECK(sum_fw(&x) == (1 + 0) + (2 + 1));
    CHECK(x.next->prev->v == 1);
    CHECK(sizeof(struct fw) == 4);

    u1.i = 42;
    u2.u = &u1;
    CHECK(u2.u->i == 42);
}
