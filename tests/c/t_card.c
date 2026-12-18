/* CARD -- files on a real (emulated) memory card.  Run twice on the same card by tests/card.py: the first run finds a
 * blank card, the second the files the first one left. */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <v32card.h>
#include <v32term.h>
#include "check.h"

int phase;

int main(void)
{
    FILE *f;
    struct stat st;
    int i, ok, state;

    v32_exit_prompt = 0;
    state = v32_card_use("CARD TEST");

    if (state == V32CARD_BLANK) {
        phase = 1;
        CHECK(fopen("none", "r") == NULL && errno == ENOENT);
        f = fopen("data.bin", "w");
        CHECK(f != NULL);
        for (i = 0; i < 500; i++)
            fputc(i * 7 + 1, f);
        CHECK(fclose(f) == 0);
        f = fopen("a-name-that-is-rather-long-indeed", "w");
        fputs("long one", f);
        fclose(f);
        f = fopen("tmp", "w");
        fputs("temporary", f);
        fclose(f);
        CHECK(rename("tmp", "kept") == 0);
        f = fopen("gone", "w");
        fclose(f);                                      /* an empty file exists, too */
        CHECK(stat("gone", &st) == 0 && st.st_size == 0);
        CHECK(v32_card_state() == V32CARD_READY);
        CHECK(v32_card_free_words() < 262144 - 500);
        {
            char name[V32CARD_NAME_LEN];
            int n = 0, seen = 0;
            while (v32_card_file(n, name) >= 0) {
                struct stat fs;
                CHECK(stat(name, &fs) == 0 && fs.st_size == v32_card_file(n, NULL));
                seen += strcmp(name, "data.bin") == 0;
                n++;
            }
            CHECK(n > 0 && n <= V32CARD_MAX_FILES && seen == 1 && v32_card_file(-1, name) == -1);
        }
    } else {
        phase = 2;
        CHECK(state == V32CARD_READY);
        f = fopen("data.bin", "r");
        CHECK(f != NULL);
        for (i = 0, ok = 1; i < 500; i++)
            if (fgetc(f) != i * 7 + 1)
                ok = 0;
        CHECK(ok && fgetc(f) == EOF);
        fclose(f);
        f = fopen("kept", "r");
        CHECK(f != NULL);
        {
            char buf[20];
            CHECK(fgets(buf, 20, f) != NULL && strcmp(buf, "temporary") == 0);
        }
        fclose(f);
        CHECK(fopen("tmp", "r") == NULL);
        CHECK(stat("gone", &st) == 0 && st.st_size == 0);
        CHECK(stat("a-name-that-is-rather-long-indeed", &st) == 0 && st.st_size == 8);
        CHECK(remove("data.bin") == 0 && fopen("data.bin", "r") == NULL);
        f = fopen("data.bin", "w");                     /* the freed room is reused */
        fputs("again", f);
        CHECK(fclose(f) == 0);
        CHECK(stat("data.bin", &st) == 0 && st.st_size == 5);
    }
    return 0;
}
