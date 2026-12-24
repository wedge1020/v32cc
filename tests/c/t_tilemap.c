/* #tilemap: a layer of a Tiled map as a const array in ROM (tilemap.tmx: CSV and base64+zlib layers) */
#include "check.h"
#tilemap GROUND "tilemap.tmx"
#tilemap GROUND "tilemap.tmx"
#tilemap WALLS "tilemap.tmx" "walls & doors"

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
    {
#tilemap LOCAL "tilemap.tmx" "ground"
        CHECK(LOCAL[1][2] == 6);
    }
}
