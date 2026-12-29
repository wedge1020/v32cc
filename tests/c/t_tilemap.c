/* #tilemap: a layer of a Tiled map as a const array in ROM (tilemap.tmx: CSV and base64+zlib layers; tilemap.vmap: 8 words) */
#include "check.h"
#tilemap GROUND "tilemap.tmx"
#tilemap GROUND "tilemap.tmx"
#tilemap WALLS "tilemap.tmx" "walls & doors"
#tilemap CONV "tilemap.vmap" 4          // one flip mark, dropped with a warning

int sum(int *p, int n) { int s = 0; while (n--) s += *p++; return s; }

void main(void)
{
    int x, y, n = 0;
    CHECK(GROUND_WIDTH == 4 && GROUND_HEIGHT == 3);
    CHECK(GROUND_TILE_WIDTH == 16 && GROUND_TILE_HEIGHT == 8);
    CHECK(sizeof GROUND == 12 && sizeof GROUND[0] == 4);
    for (y = 0; y < GROUND_HEIGHT; y++)
        for (x = 0; x < GROUND_WIDTH; x++)
            if (GROUND[y][x] == (y * 4 + x < 11 ? y * 4 + x : 0)) n++;
    CHECK(n == 12);
    CHECK(WALLS[0][1] == 4 && WALLS[1][2] == 6 && WALLS[2][0] == 15 && WALLS[2][3] == 1);
    CHECK(sum((int *)WALLS, 12) == 26);
    CHECK(CONV_WIDTH == 4 && CONV_HEIGHT == 2);
    CHECK(CONV[0][0] == 1 && CONV[0][1] == 0 && CONV[0][2] == -1 && CONV[0][3] == 5 && CONV[1][3] == 10);
    {
#tilemap LOCAL "tilemap.tmx" "ground"
        CHECK(LOCAL[1][2] == 6);
    }
}
