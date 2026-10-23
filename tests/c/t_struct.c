#include "check.h"

struct P { int x, y; };
struct R { struct P a, b; int tag; };
union U { int i; float f; };

struct P gp = { 3, 4 };
struct R gr = { { 1, 2 }, { 3, 4 }, 5 };

struct P make(int x, int y)
{
    struct P p;
    p.x = x;
    p.y = y;
    return p;
}

int dot(struct P a, struct P b)
{
    return a.x * b.x + a.y * b.y;
}

struct R wrap(struct P a, struct P b, int t)
{
    struct R r;
    r.a = a;
    r.b = b;
    r.tag = t;
    return r;
}

void bump(struct P *p)
{
    p->x++;
    p->y += 2;
}

struct node { int v; struct node *next; };

void main(void)
{
    struct P a, b, c;
    struct R r;
    union U u;
    struct node n1, n2, n3, *it;
    int s;

    a.x = 1; a.y = 2;
    b = a;
    CHECK(b.x == 1 && b.y == 2);
    b.x = 10;
    CHECK(a.x == 1);
    c = make(7, 8);
    CHECK(c.x == 7 && c.y == 8);
    CHECK(dot(a, c) == 23);
    CHECK(dot(make(1, 1), make(2, 3)) == 5);
    r = wrap(a, c, 99);
    CHECK(r.a.x == 1 && r.a.y == 2 && r.b.x == 7 && r.b.y == 8 && r.tag == 99);
    CHECK(wrap(c, a, 5).b.y == 2);
    bump(&a);
    CHECK(a.x == 2 && a.y == 4);
    bump(&r.b);
    CHECK(r.b.x == 8 && r.b.y == 10);
    CHECK(sizeof(struct P) == 2);
    CHECK(sizeof(struct R) == 5);
    CHECK(sizeof(r.a) == 2);

    CHECK(gp.x == 3 && gp.y == 4);
    CHECK(gr.b.y == 4 && gr.tag == 5 && gr.a.x == 1);
    gr.b = gp;
    CHECK(gr.b.x == 3);

    u.i = 0x3F800000;
    CHECK(u.f == 1.0f);
    u.f = 2.0f;
    CHECK(u.i == 0x40000000);
    CHECK(sizeof(union U) == 1);

    n1.v = 1; n2.v = 2; n3.v = 3;
    n1.next = &n2; n2.next = &n3; n3.next = 0;
    s = 0;
    for (it = &n1; it; it = it->next)
        s = s * 10 + it->v;
    CHECK(s == 123);

    {
        struct P arr[3];
        int i;
        for (i = 0; i < 3; i++) {
            arr[i].x = i;
            arr[i].y = i * i;
        }
        CHECK(arr[2].y == 4);
        CHECK(arr[1].x + arr[2].x == 3);
        arr[0] = arr[2];
        CHECK(arr[0].y == 4);
    }
    {
        struct P q = { 5, 6 };
        struct P *pq = &q;
        CHECK((*pq).y == 6);
        CHECK(pq->x == 5);
        CHECK((&q)->y == 6);
    }
}
