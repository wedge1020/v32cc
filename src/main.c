#define _POSIX_C_SOURCE 200809L
/* main.c -- v32cc driver.  The command line is a superset of the stock
 * Vircon32 `compile` tool's:  compile [options] file [-o out.asm]  */
#include "v32cc.h"

#ifdef __linux__
#include <unistd.h>
#endif

static void usage(void)
{
    puts("USAGE: v32cc [options] file...");
    puts("Options:");
    puts("  --help          Displays this information");
    puts("  --version       Displays compiler version");
    puts("  -o <file>       Output file, default name is the first input with extension .asm");
    puts("  -b              Compiles the program as a BIOS (needs error_handler())");
    puts("  -v              Displays additional information (verbose)");
    puts("  -g              Outputs an additional file with debug info");
    puts("  -w              Inhibit all warnings");
    puts("  -Werror         Treat warnings as errors");
    puts("  -I <dir>        Add a directory to the include search path");
    puts("  -D name[=val]   Define a macro");
    puts("  -U name         Undefine a macro");
    puts("  -e <function>   Entry function (default: main)");
    puts("  -k <name>       Keep a definition even if nothing refers to it");
    puts("  --freestanding  Freestanding environment (no hosted library)");
    puts("  --nostdinc      Do not search the compiler's include directory");
    puts("  --null <value>  Value of NULL (default -1, as in the stock compiler)");
    puts("  --keep-data     Keep all global variables even when unreferenced");
    puts("  --data-base <n> First RAM address used for globals (default 1: address 0 stays null)");
    puts("  --allow-undefined  Do not fail on references to undefined symbols");
    puts("Several input files are compiled and linked into one program.");
    puts("These are accepted for compatibility but have no effect:");
    puts("  -c -s -O1 -O2 -O3 -Wall --debugmode");
}

static char *exe_dir(const char *argv0)
{
    char buf[4096];
    char *slash;
#ifdef __linux__
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n > 0) {
        buf[n] = 0;
        slash = strrchr(buf, '/');
        if (slash) {
            *slash = 0;
            return xstrdup(buf);
        }
    }
#endif
    strncpy(buf, argv0, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    slash = strrchr(buf, '/');
    if (!slash)
        return xstrdup(".");
    *slash = 0;
    return xstrdup(buf);
}

static char *replace_ext(const char *path, const char *ext)
{
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    int len = (int)strlen(path);
    if (dot && (!slash || dot > slash))
        len = (int)(dot - path);
    return xformat("%.*s.%s", len, path, ext);
}

int main(int argc, char **argv)
{
    Vec inputs, defines, includes;
    const char *output = NULL;
    int nostdinc = 0, i;
    Vec progs;
    Image *img;
    FILE *fp;
    char *dir;

    memset(&inputs, 0, sizeof inputs);
    memset(&defines, 0, sizeof defines);
    memset(&includes, 0, sizeof includes);
    memset(&progs, 0, sizeof progs);
    prog_name = "v32cc";
    opt_data_base = 1;

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--help")) {
            usage();
            return 0;
        }
        if (!strcmp(a, "--version")) {
            printf("v32cc %s\nVircon32 C compiler\n", V32CC_VERSION);
            return 0;
        }
        if (!strcmp(a, "-v")) { opt_verbose = 1; continue; }
        if (!strcmp(a, "-w")) { opt_warn_disable = 1; continue; }
        if (!strcmp(a, "-Werror")) { opt_werror = 1; continue; }
        if (!strcmp(a, "-b")) { opt_bios = 1; continue; }
        if (!strcmp(a, "-g")) { opt_debug_info = 1; continue; }
        if (!strcmp(a, "--freestanding")) { opt_freestanding = 1; continue; }
        if (!strcmp(a, "--nostdinc")) { nostdinc = 1; continue; }
        if (!strcmp(a, "--keep-data")) { opt_keep_data = 1; continue; }
        if (!strcmp(a, "--allow-undefined")) { opt_allow_undefined = 1; continue; }
        if (!strcmp(a, "-c") || !strcmp(a, "-s") || !strcmp(a, "-S") || !strcmp(a, "-O0") || !strcmp(a, "-O1") ||
            !strcmp(a, "-O2") || !strcmp(a, "-O3") || !strcmp(a, "-Wall") || !strcmp(a, "--debugmode"))
            continue;
        if (!strcmp(a, "-o") || !strcmp(a, "-e") || !strcmp(a, "-k") || !strcmp(a, "-I") || !strcmp(a, "-D") ||
            !strcmp(a, "-U") || !strcmp(a, "--null") || !strcmp(a, "--data-base")) {
            if (i + 1 >= argc)
                fatal("missing argument after '%s'", a);
            i++;
            if (!strcmp(a, "-o")) output = argv[i];
            else if (!strcmp(a, "-e")) opt_entry = argv[i];
            else if (!strcmp(a, "-k")) vec_push(&opt_keep, argv[i]);
            else if (!strcmp(a, "-I")) vec_push(&includes, argv[i]);
            else if (!strcmp(a, "-D")) vec_push(&defines, xformat("D%s", argv[i]));
            else if (!strcmp(a, "-U")) vec_push(&defines, xformat("U%s", argv[i]));
            else if (!strcmp(a, "--null")) opt_null_value = (int)strtol(argv[i], NULL, 0);
            else opt_data_base = strtol(argv[i], NULL, 0);
            continue;
        }
        if (!strncmp(a, "-I", 2) && a[2]) { vec_push(&includes, (void *)(a + 2)); continue; }
        if (!strncmp(a, "-D", 2) && a[2]) { vec_push(&defines, xformat("D%s", a + 2)); continue; }
        if (!strncmp(a, "-U", 2) && a[2]) { vec_push(&defines, xformat("U%s", a + 2)); continue; }
        if (!strncmp(a, "-e", 2) && a[2]) { opt_entry = a + 2; continue; }
        if (a[0] == '-' && a[1])
            fatal("unrecognized command line option '%s'", a);
        vec_push(&inputs, (void *)a);
    }
    if (!inputs.len)
        fatal("no input file");
    if (!output)
        output = replace_ext(inputs.data[0], "asm");

    dir = exe_dir(argv[0]);
    for (i = 0; i < includes.len; i++)
        cpp_add_include_path(includes.data[i], 0);
    if (!nostdinc) {
        cpp_add_include_path(xformat("%s/include", dir), 1);
        cpp_add_include_path(xformat("%s/../include", dir), 1);
        if (!opt_freestanding) {
            cpp_add_include_path(xformat("%s/include/hosted", dir), 1);
            cpp_add_include_path(xformat("%s/../include/hosted", dir), 1);
        }
    }

    parse_init();
    for (i = 0; i < inputs.len; i++) {
        const char *path = inputs.data[i];
        Token *tok;
        int j;
        if (opt_verbose)
            fprintf(stderr, "compiling %s\n", path);
        cpp_init();
        for (j = 0; j < defines.len; j++) {
            char *d = defines.data[j];
            if (d[0] == 'U') {
                cpp_undef(d + 1);
            } else {
                char *eq = strchr(d + 1, '=');
                if (eq) {
                    char *name = xstrndup(d + 1, (int)(eq - d - 1));
                    cpp_define(name, eq + 1);
                } else {
                    cpp_define(d + 1, "1");
                }
            }
        }
        tok = tokenize_file(path, NULL);
        if (!tok)
            fatal("cannot open input file \"%s\"", path);
        tok = preprocess(tok);
        cpp_finish();
        if (error_count)
            fatal("preprocessor finished with errors");
        vec_push(&progs, parse_program(tok, i));
        if (error_count)
            fatal("parser finished with errors");
    }

    img = link_programs(&progs);
    if (error_count)
        fatal("linker finished with errors");

    fp = fopen(output, "w");
    if (!fp)
        fatal("cannot open output file \"%s\"", output);
    gen_image(img, fp, output);
    fclose(fp);
    if (error_count) {
        remove(output);
        fatal("code generation finished with errors");
    }
    return 0;
}
