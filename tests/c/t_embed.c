/* C23 #embed: the bytes of a file as integers */
#include "check.h"

static const char data[] = {
#embed "embed_data.bin"
};
static const int part[] = {
#embed "embed_data.bin" limit(2) prefix(100, ) suffix(, 200)
};
static const int none[] = {
#embed "embed_data.bin" limit(0) if_empty(7)
};

int main(void)
{
    CHECK(sizeof(data) / sizeof(data[0]) == 3);
    CHECK(data[0] == 'a' && data[1] == 'b' && data[2] == 'c');
    CHECK(sizeof(part) / sizeof(part[0]) == 4);
    CHECK(part[0] == 100 && part[1] == 'a' && part[2] == 'b' && part[3] == 200);
    CHECK(sizeof(none) / sizeof(none[0]) == 1 && none[0] == 7);
    return 0;
}
