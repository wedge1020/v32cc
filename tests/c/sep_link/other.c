#include "common.h"

/* control flow with the same statement numbers as in main.c: labels must not collide between units */
int classify(int x)
{
    int r = 0;
    if (x > 10)
        r = 1;
    else
        r = 2;
    switch (x) {
    case 1: r += 10; break;
    case 12: r += 20; break;
    default: r += 30;
    }
    while (x > 0) { x -= 5; r++; }
    return x < 0 ? r : -r;
}
