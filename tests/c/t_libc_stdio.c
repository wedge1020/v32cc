/* HOSTED: <stdio.h>: in-memory files and the stdout/stdin hooks */
#include "check.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>

static char captured[200];
static int ncaptured;
static const char *input = "typed\nline 2";
static int input_pos;

static void put_hook(int c)
{
    if (ncaptured < 199)
        captured[ncaptured++] = (char)c;
    captured[ncaptured] = 0;
}

static int get_hook(void)
{
    return input[input_pos] ? input[input_pos++] : EOF;
}

static const int preset[6] = { 'a', 'b', '\n', 'c', 'd', '\n' };

int main(void)
{
    FILE *f, *g;
    char line[40];
    int c, n;
    const int *data;

    v32_set_stdout(put_hook);
    v32_set_stdin(get_hook);
    printf("hello %d\n", 42);
    CHECK(strcmp(captured, "hello 42\n") == 0);
    puts("two");
    putchar('!');
    fputs("x", stdout);
    fprintf(stderr, "[%s]", "err");
    CHECK(strcmp(captured, "hello 42\ntwo\n!x[err]") == 0);
    CHECK(fgets(line, sizeof line, stdin) && strcmp(line, "typed\n") == 0);
    CHECK(getchar() == 'l' && ungetc('L', stdin) == 'L' && getchar() == 'L');
    CHECK(fgets(line, sizeof line, stdin) && strcmp(line, "ine 2") == 0);
    CHECK(fgets(line, sizeof line, stdin) == NULL && feof(stdin));

    /* files */
    CHECK(fopen("missing.txt", "r") == NULL && errno == ENOENT);
    f = fopen("out.txt", "w");
    CHECK(f != NULL);
    CHECK(fprintf(f, "line %d\n", 1) == 7);
    fputs("second\n", f);
    fputc('Z', f);
    CHECK(ftell(f) == 7 + 7 + 1);
    CHECK(fclose(f) == 0);
    data = v32_file_data("out.txt", &n);
    CHECK(data && n == 15 && data[0] == 'l' && data[14] == 'Z');

    f = fopen("out.txt", "r");
    CHECK(f && fgets(line, sizeof line, f) && strcmp(line, "line 1\n") == 0);
    CHECK(fgets(line, 5, f) && strcmp(line, "seco") == 0);
    CHECK(ftell(f) == 11);
    CHECK(fgetc(f) == 'n' && fgetc(f) == 'd' && fgetc(f) == '\n' && fgetc(f) == 'Z' && fgetc(f) == EOF && feof(f));
    rewind(f);
    CHECK(!feof(f) && fgetc(f) == 'l');
    CHECK(fseek(f, -1, SEEK_END) == 0 && fgetc(f) == 'Z');
    CHECK(fseek(f, 2, SEEK_SET) == 0 && fgetc(f) == 'n');
    CHECK(fseek(f, 2, SEEK_CUR) == 0 && fgetc(f) == '1');
    CHECK(fseek(f, -100, SEEK_SET) == -1);
    CHECK(fputc('x', f) == EOF && ferror(f));                  /* opened read-only */
    clearerr(f);
    CHECK(!ferror(f));
    fclose(f);

    f = fopen("out.txt", "a");
    fputs("++", f);
    fclose(f);
    data = v32_file_data("out.txt", &n);
    CHECK(n == 17 && data[15] == '+' && data[16] == '+');

    f = fopen("out.txt", "w");                                  /* truncates */
    fclose(f);
    v32_file_data("out.txt", &n);
    CHECK(n == 0);

    f = fopen("rw.bin", "w+");
    { int words[5] = { 10, 20, 30, 40, 50 }, back[5];
      CHECK(fwrite(words, 1, 5, f) == 5);
      rewind(f);
      CHECK(fread(back, 1, 5, f) == 5 && back[0] == 10 && back[4] == 50);
      CHECK(fread(back, 1, 5, f) == 0 && feof(f));
      rewind(f);
      CHECK(fread(back, 2, 3, f) == 2);                         /* two whole elements of two words */
      CHECK(back[3] == 40);
    }
    fclose(f);
    f = fopen("minus.bin", "w+");
    { int words[5] = { 1, -1, -1, 4, -1 }, back[6];             /* a word of -1 is not EOF */
      CHECK(fwrite(words, 1, 5, f) == 5 && !ferror(f));
      rewind(f);
      CHECK(fread(back, 1, 6, f) == 5 && feof(f) && !ferror(f));
      CHECK(back[1] == -1 && back[3] == 4 && back[4] == -1);
      CHECK(fread(back, 1, 1, f) == 0);
    }
    fclose(f);

    /* fwrite and fread move whole blocks: over the end of what is there, past it, at the end only, and after ungetc */
    f = fopen("block.bin", "w+");
    { static int big[300], back[400]; int k, bad = 0;
      for (k = 0; k < 300; k++) big[k] = k - 5;
      CHECK(fwrite(big, 1, 300, f) == 300 && ftell(f) == 300);
      CHECK(fseek(f, 290, SEEK_SET) == 0 && fwrite(big, 2, 10, f) == 10 && ftell(f) == 310);
      CHECK(fseek(f, 320, SEEK_SET) == 0 && fwrite(big, 1, 3, f) == 3);
      rewind(f);
      CHECK(fread(back, 1, 400, f) == 323 && feof(f) && !ferror(f));
      for (k = 0; k < 323; k++)
          if (back[k] != (k < 290 ? k - 5 : k < 310 ? k - 295 : k < 320 ? 0 : k - 325)) bad++;
      CHECK(bad == 0);
      rewind(f);
      CHECK(fgetc(f) == -5 && ungetc('u', f) == 'u' && fread(back, 1, 3, f) == 3 && back[0] == 'u' && back[1] == -4 && back[2] == -3 && !feof(f));
      fclose(f);
      f = fopen("block.bin", "a");
      CHECK(fwrite(big, 1, 2, f) == 2 && fread(back, 1, 1, f) == 0 && ferror(f));
      fclose(f);
      f = fopen("block.bin", "r");
      CHECK(fwrite(big, 1, 2, f) == 0 && ferror(f));
      CHECK(fseek(f, 322, SEEK_SET) == 0 && fread(back, 1, 9, f) == 3 && back[0] == -3 && back[1] == -5 && back[2] == -4);
    }
    fclose(f);

    /* a file the environment provides */
    v32_file_add("input.txt", preset, 6);
    f = fopen("input.txt", "r");
    CHECK(f && fgets(line, sizeof line, f) && strcmp(line, "ab\n") == 0 && fgets(line, sizeof line, f) && strcmp(line, "cd\n") == 0);
    CHECK(fgets(line, sizeof line, f) == NULL);
    fclose(f);
    g = fopen("input.txt", "r+");                               /* writing copies it: the environment's data is not touched */
    fputc('Q', g);
    fclose(g);
    data = v32_file_data("input.txt", &n);
    CHECK(n == 6 && data[0] == 'Q' && preset[0] == 'a');

    CHECK(rename("input.txt", "moved.txt") == 0 && fopen("input.txt", "r") == NULL && v32_file_data("moved.txt", 0) != NULL);
    CHECK(remove("moved.txt") == 0 && v32_file_data("moved.txt", 0) == NULL && remove("moved.txt") == -1);

    /* too many open files */
    { FILE *fs[20]; int opened = 0, i;
      for (i = 0; i < 20; i++) { fs[i] = fopen("many.txt", "w"); if (fs[i]) opened++; }
      CHECK(opened == 16 && errno == EMFILE);
      for (i = 0; i < 20; i++) if (fs[i]) fclose(fs[i]);
      CHECK(fopen("many.txt", "r") != NULL);
    }
    CHECK(fopen("x", "q") == NULL && errno == EINVAL);
    c = fprintf(stdout, "%s", "");
    CHECK(c == 0);
    return 0;
}
