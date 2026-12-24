#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE 1               /* sbrk (--stats) */
/* main.c -- v32cc driver.  The command line is a superset of the stock
 * Vircon32 `compile` tool's:  compile [options] file [-o out.asm]  */
#include "v32cc.h"
#include "v32build.h"
#include <errno.h>

#if defined(__linux__) || defined(V32CC_HAVE_REALPATH)
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#ifdef _WIN32
#include <windows.h>
#endif

/* V32CC_STAGE selects what this program is (docs/STAGES.md):
 *   0 v32cc   everything in one process (the default)
 *   1 v32cpp  the preprocessor: C source -> expanded text (-E)
 *   2 v32cc1  the front end and code generator: expanded text -> object (.v32o)
 *   3 v32ld   the linker: objects and archives -> assembly
 * The code of the other stages is left out of main(), so the linker's dead-code removal drops it. */
#ifndef V32CC_STAGE
#define V32CC_STAGE 0
#endif
#define WITH_CPP (V32CC_STAGE == 0 || V32CC_STAGE == 1)
#define WITH_CC1 (V32CC_STAGE == 0 || V32CC_STAGE == 2)
#define WITH_LD  (V32CC_STAGE == 0 || V32CC_STAGE == 3)

#if V32CC_STAGE == 4                    /* the driver: runs the others as processes (src/stages.c) */
int main(int argc, char **argv)
{
    return driver_main(argc, argv);
}
#else

#if V32CC_STAGE && V32CC_STAGE != 4
static void stage_check(const char *a)
{
    int mask = option_stages(a), mine = V32CC_STAGE == 1 ? S_CPP : V32CC_STAGE == 2 ? S_CC1 : S_LD;
    if (mask && !(mask & mine)) {
        char *owner = xformat("%s%s%s", mask & S_CPP ? "v32cpp" : "", (mask & S_CPP) && (mask & ~S_CPP) ? " or " : "",
                              (mask & S_CC1) && (mask & S_LD) ? "v32cc1 or v32ld" : mask & S_CC1 ? "v32cc1" : mask & S_LD ? "v32ld" : "");
        fatal("option '%s' is not accepted by %s (it belongs to %s)", a, prog_name, owner);
    }
}
#endif

#if defined(__unix__) || defined(__V32CC__)
#define HAVE_SBRK 1
#endif
static int opt_stats;

/* what a stage wrote, when the output can tell (a file; not a pipe) */
static void note_output(FILE *fp)
{
    long n = ftell(fp);
    if (n >= 0)
        stats_output = (stats_output < 0 ? 0 : stats_output) + n;
}
#ifdef HAVE_SBRK
static char *stats_brk0;
#endif

/* --stats: what this stage used, printed when it ends.  The allocation total counts every request; "peak live" is
 * the most that was in use at once (what was freed or released does not count: VM-7); the break is how far the C library moved the heap.  Units are bytes on a host and
 * words on the console, where the figure is the one to size a process with. */
static void print_stats(void)
{
#ifdef HAVE_SBRK
    long brk = (long)((char *)sbrk(0) - stats_brk0);
#else
    long brk = -1;
#endif
    fprintf(stderr, "%s: stats: input %ld, output %s, allocated %ld, peak live %ld, live at exit %ld, heap break +%ld\n", prog_name,
            stats_input, stats_output < 0 ? "?" : xformat("%ld", stats_output), stats_alloc, stats_peak, stats_live, brk);
    fprintf(stderr, "%s: buffer garbage %ld (%ld in the permanent arena); all small xfree %ld\n", prog_name, stats_garbage_buf, stats_garbage_perm, stats_garbage_other);
    fprintf(stderr, "%s: reused from freed blocks and chunk ends: %ld\n", prog_name, stats_reused);
    fprintf(stderr, "%s: arenas: permanent holds %ld (%ld used); chunks at most: functions %ld, declarations' tokens %ld, permanent %ld\n",
            prog_name, arena_held(arena_permanent()), arena_used(arena_permanent()), fn_arena.peak_chunks, tok_arena.peak_chunks,
            arena_permanent()->peak_chunks);
#ifdef __V32CC__
    {
        /* on the console: what the C library's allocator holds now (VC-9), to compare with the peak */
        int hs, he, used, freew, largest;
        v32_heap_info(&hs, &he, &used, &freew, &largest);
        fprintf(stderr, "%s: heap: %d words, in use %d, free %d, largest free block %d\n", prog_name, he - hs + 1, used,
                freew, largest);
    }
#endif
}

/* --help: each option is listed once, under its group.  A stage program (V32CC_STAGE 1..3) lists only the options it accepts
 * (option_stages tells which stages take an option; an option it does not know is listed everywhere). */
static const char *help_heading;

static void help_group(const char *title)
{
    help_heading = title;
}

/* The help text is written as "  OPTION  description", continuation lines indented; it is printed re-wrapped to fit an
 * 80-column terminal: the description starts at column HELP_COL (on the next line when the option is wider), and every
 * line breaks at a space before HELP_WIDTH. */
#define HELP_WIDTH 79
#define HELP_COL 18

static void help_words(const char *s, size_t len, int col, int indent)
{
    size_t i = 0;
    int first = 1;
    while (i < len) {
        size_t w;
        while (i < len && s[i] == ' ')
            i++;
        if (i == len)
            break;
        for (w = 0; i + w < len && s[i + w] != ' '; w++)
            ;
        if (!first && col + 1 + (int)w > HELP_WIDTH) {
            printf("\n%*s", indent, "");
            col = indent;
        } else if (!first) {
            putchar(' ');
            col++;
        }
        printf("%.*s", (int)w, s + i);
        col += (int)w;
        i += w;
        first = 0;
    }
    putchar('\n');
}

/* One entry: "  OPT  text" and the continuation lines that follow it (indented by HELP_COL or more). */
static const char *help_entry(const char *p)
{
    const char *eol = strchr(p, '\n'), *opt = p, *gap;
    char desc[2048];
    size_t dn = 0, ol;
    if (!eol)
        eol = p + strlen(p);
    while (*opt == ' ')
        opt++;
    for (gap = opt; gap < eol && !(gap[0] == ' ' && gap[1] == ' '); gap++)
        ;
    ol = (size_t)(gap - opt);
    for (;;) {                          /* the description: the rest of this line and the continuation lines */
        const char *d = gap, *e = eol;
        while (d < e && *d == ' ')
            d++;
        if (d < e && dn + (size_t)(e - d) + 2 < sizeof desc) {
            if (dn)
                desc[dn++] = ' ';
            memcpy(desc + dn, d, (size_t)(e - d));
            dn += (size_t)(e - d);
        }
        if (!*eol || strncmp(eol + 1, "                  ", HELP_COL) != 0)
            break;
        gap = eol + 1;
        eol = strchr(gap, '\n');
        if (!eol)
            eol = gap + strlen(gap);
    }
    printf("  %.*s", (int)ol, opt);
    if (dn) {
        if (2 + (int)ol + 2 <= HELP_COL)
            printf("%*s", HELP_COL - 2 - (int)ol, "");
        else
            printf("\n%*s", HELP_COL, "");
        help_words(desc, dn, HELP_COL, HELP_COL);
    } else
        putchar('\n');
    return *eol ? eol + 1 : eol;
}

static void help_opt(const char *key, const char *text)
{
#if V32CC_STAGE
    int mask = option_stages(key), mine = V32CC_STAGE == 1 ? S_CPP : V32CC_STAGE == 2 ? S_CC1 : S_LD;
    if (mask && !(mask & mine))
        return;
#else
    (void)key;
#endif
    if (help_heading) {
        printf("\n%s\n", help_heading);
        help_heading = NULL;
    }
    while (*text)
        text = help_entry(text);
}

static void help_para(const char *text)        /* an indented paragraph */
{
    printf("  ");
    help_words(text, strlen(text), 2, 2);
}

static void usage(void)
{
    printf("Usage: %s [options] file...\n", prog_name);
#if V32CC_STAGE == 1
    help_para("The preprocessor stage of v32cc: C source in, expanded text out (as v32cc -E).");
#elif V32CC_STAGE == 2
    help_para("The front-end stage of v32cc: expanded text (v32cpp output, or - for standard input) in, an object (.v32o) "
              "out.");
#elif V32CC_STAGE == 3
    help_para("The linker stage of v32cc: objects (.v32o) and archives (.v32a) in, assembly out.");
#endif
    help_para("An input of - is standard input, -o - is standard output (docs/STAGES.md).");
#if V32CC_STAGE == 0
    help_para("Inputs are C sources, .v32o objects and .v32a archives (docs/OBJECT-FORMAT.md); several inputs are compiled "
              "and linked into one program. man v32cc has the details of every option.");
#endif

    help_group("General:");
    help_opt("--help",    "  --help          Display this information");
    help_opt("--version", "  --version       Display the version");
#if V32CC_STAGE == 3
    help_opt("-v",        "  -v              Verbose: name each archive member as it is linked, on standard error");
#else
    help_opt("-v",        "  -v              Verbose: name each file as it is compiled, on standard error");
#endif
    help_opt("--stats",   "  --stats         At the end, print the input and output sizes and the memory used (bytes on a "
                          "host, words on the console)");

    help_group("Output:");
#if V32CC_STAGE == 1
    help_opt("-o",        "  -o <file>       Output file; the default is standard output");
#elif V32CC_STAGE == 2
    help_opt("-o",        "  -o <file>       Output file; the default is the input with the extension .v32o");
#else
    help_opt("-o",        "  -o <file>       Output file; the default is the first input with the extension .asm");
#endif
    help_opt("-c",        "  -c              Compile each C source to an object file (.v32o), without linking");
    help_opt("-E",        "  -E              Preprocess only: write the expanded source to standard output or -o");
    help_opt("--archive", "  --archive       Pack the .v32o inputs into an archive (.v32a, named with -o)");
    help_opt("-b",        "  -b              Compile the program as a BIOS (needs error_handler())");
    help_opt("-g",        "  -g              Debug info: ;@src / ;@var / ;@scope lines in the assembly and FILE.asm.debug "
                          "(docs/DEBUG.md)");
    help_opt("--standard",
             "  --standard      Write only what the stock `assemble` accepts (as --asm-syntax=standard)\n"
             "  --asm-syntax=<enhanced|standard>  Assembly dialect; the default, enhanced, needs v32as");
    help_opt("-O1",
             "  -O0 -O1 -O2 -O3  v32cc does not optimize at any level: -O1 and up only imply --emit-hints (-O0 is the "
             "default)");
    help_opt("--emit-hints",
             "  --emit-hints    Write ;@ comments for v32opt (calling convention, locals whose address is taken, volatile\n"
             "                  accesses; docs/HINTS.md); --no-emit-hints overrides -O. Give it to -c and to the link");
    help_opt("--yield-points",
             "  --yield-points[=N]  Scheduler checks (when the cycle counter has passed the deadline, call yield) at\n"
             "                  function entry, loop iterations and backward-goto targets, every Nth time with =N; not in\n"
             "                  no_yield functions or asm. =loops: only functions on a call cycle or making indirect calls,\n"
             "                  and loop back-edges (=all is the default). --yield-fn=NAME (default yield) and\n"
             "                  --yield-deadline=NAME (default v32_yield_deadline) name the symbols");
    help_opt("--embed-paths=",
             "  --embed-paths=<auto|absolute|relative|name>  How `embedded` files are named in the assembly: relative to\n"
             "                  the output file's directory when possible, else absolute (auto); name: as written in the "
             "source");

    help_group("Language and library:");
    help_opt("--hosted",
             "  --hosted        The C library: its headers come before the stock Vircon32 ones, and libc.v32a is linked");
    help_opt("--hosted-libc=",
             "  --hosted-libc=NAME  --hosted with a flavour of the library, libc-NAME.v32a (libc-NAME-std.v32a with\n"
             "                  --standard); v32nix is the one for programs run under the v32nix kernel");
    help_opt("--freestanding", "  --freestanding  Do not search the stock Vircon32 headers (--hosted still gives the C "
                               "library)");
    help_opt("--nostdinc",     "  --nostdinc      Do not search the compiler's include directories");
    help_opt("-I",             "  -I <dir>        Add a directory to the include search path");
    help_opt("-D",             "  -D name[=val]   Define a macro");
    help_opt("-U",             "  -U name         Undefine a macro");
    help_opt("--null",
             "  --null <value>  The value of NULL and of a constant 0 as a pointer; a pointer is true when it differs "
             "from it (default -1, as in the stock compiler)");
    help_opt("--long-long=",
             "  --long-long=64  long long is 64 bits, as C99 requires (two words; its arithmetic calls a small run-time\n"
             "                  library, libv32ll, linked in automatically).  Every file of a program must agree.\n"
             "                  --long-long=32 (the default) keeps it one 32-bit word, as in the stock compiler");
    help_opt("--malloc=",
             "  --malloc=tlsf   malloc, calloc, realloc and free are the constant-time <v32tlsf.h> heap (1 word per block,\n"
             "                  merges on free, double-free detection), linked from libv32tlsf; bare (misc.h) and --hosted.\n"
             "                  Give it when compiling (-c) and when linking.  --malloc=default keeps misc.h's / the C library's");
    help_opt("--stock-mode",
             "  --stock-mode    Behave as the stock `compile` (also when run under that name): its dialect where it\n"
             "                  differs from C (`int* a, b` declares two pointers, struct ==, run-time global initializers,\n"
             "                  logical >>, no octal, its escapes and float constants), its data layout, --standard, and\n"
             "                  -c ignored (v32cc(1), STOCK COMPATIBILITY)");
    help_opt("--target-compat=",
             "  --target-compat=<v32cxx|stock>  v32cxx: the conventions of v32c++ / V32DOS sources (NULL == 0); stock: "
             "v32cc's own defaults");

    help_group("Warnings:");
    help_opt("-w",    "  -w              Inhibit all warnings");
    help_opt("-pthread", "  -pthread -lpthread -lm -lc -lrt -lcurses  Accepted and ignored: all of it is in the one C library");
    help_opt("-W",    "  -Wkind, -Wno-kind  Switch one warning kind on or off; --list-warnings shows the kinds and which "
                      "are off by default");
    help_opt("-W",    "  -Wall, -Wextra  Both switch on unused-variable, unused-function, uninitialized, "
                      "missing-return and tag-as-type");
    help_opt("-Werror",
             "  -Werror         Treat warnings as errors (as --warn-error); -Werror=kind does it for one kind");
    help_opt("--warn-error",
             "  --warn-error[=list]  Make warnings errors: all of them, or the listed kinds (comma separated; -kind\n"
             "                  removes one: --warn-error=all,-long-long)");
    help_opt("--list-warnings", "  --list-warnings  Print the warning kinds and exit");

    help_group("Linking and program layout:");
    help_opt("-e",             "  -e <function>   Entry function (default: main)");
    help_opt("-k",
             "  -k <name>       Keep a definition even if nothing refers to it (like __attribute__((used)))\n"
             "  -k 'PREFIX*'    Keep every definition whose name starts with PREFIX");
    help_opt("--keep-data",    "  --keep-data     Keep all global variables, even unreferenced ones");
    help_opt("--data-base",    "  --data-base <n>  First RAM address used for globals (default 1: address 0 stays null)");
    help_opt("--allow-undefined", "  --allow-undefined  Do not fail on references to undefined symbols");
    help_opt("--print-kept",
             "  --print-kept    After linking, list the surviving functions (F, @label), variables (V, address) and ROM "
             "data (R) on standard output");
    help_opt("--pic-data",
             "  --pic-data      Write every address of a global as __data_base+N (datasym), so that `v32as -r` lists "
             "data relocations of kind D");
    help_opt("--ffi-c-heap=",
             "  --ffi-c-heap=WORDS  For C called from v32lua (its doc/V32FFI.md): write `;;FFI_MAX_MEM N` (N =\n"
             "                  __v32_data_end, the first RAM word after the globals) and `;;FFI_C_HEAP WORDS` (the C heap\n"
             "                  v32lua reserves) at the top of the linked assembly");
    help_opt("--data-after-text",
             "  --data-after-text  Place the globals right after the program, at __data_base+N with __data_base a\n"
             "                  label after the last word, and %define __V32X_DATAWORDS for `v32as --v32x` (one pass; no\n"
             "                  --data-base needed)");
    help_opt("--no-clear-globals",
             "  --no-clear-globals  Leave out the start code that sets the globals to zero (the console's RAM is zero\n"
             "                  at power-on, but a BIOS may have used it)");
    help_opt("--asm-objects",
             "  --asm-objects   Write `global`/`extern` lines so the output can be assembled with `v32as -C` and linked\n"
             "                  by `v32asld` with hand-written assembly modules: every C function and constant table is\n"
             "                  global and kept, and a function declared but not defined is `extern` (its label is\n"
             "                  __function_NAME). Implies --allow-undefined; not with --standard");

    help_group("Dependency files:");
    help_opt("-MD",
             "  -MD, -MMD       Also write a Makefile dependency file (the output name with .d) naming every file read\n"
             "                  (sources, headers, `embedded` and #embed files, maps, objects and archives); -MMD leaves out\n"
             "                  the compiler's own include directories\n"
             "  -MF <file>, -MT <target>  The name of the dependency file, and of the target in it");

    help_group("ROM definition and build scripts:");
    help_opt("--rom-xml",
             "  --rom-xml <file>  Write a packrom definition (#title, #version, the #texture and #sound files, and\n"
             "                  <output>.vbin as the binary)");
    help_opt("--rom-xml-ext",
             "  --rom-xml-ext   In --rom-xml, name converted resources by changing the extension of the source's path "
             "(x.png -> x.vtex, x.wav -> x.vsnd)");
    help_opt("--title-opt",
             "  --title-opt=TEXT  The title of the optimized cartridge's definition (default: <title> [optimized])\n"
             "  --no-diff-opt-title  Give the optimized cartridge the same title as the regular one");
    help_opt("--build-scripts",
             "  --build-scripts[=sh,bat,make]  Write Make.sh, Make.bat (and a Makefile with `make`) that rebuild the\n"
             "                  cartridge: compile, assemble, convert each #texture / #sound (png2vircon / wav2vircon for\n"
             "                  .png / .wav, MEDIAtoVIRCON for jpg, gif, mp3, ogg ...), packrom.\n"
             "                  Written whenever --rom-xml is (as sh,bat), next to the first source (or in its parent for\n"
             "                  a src/ + obj/ layout), to be run from there; never over a file v32cc did not write\n"
             "  --no-build-scripts  Do not write them\n"
             "  --build-script-dir=DIR  The directory to write them in (also: --build-script-dir DIR)\n"
             "  --assembler=CMD  The assembler the scripts run");

    help_group("Accepted for compatibility, no effect:");
    help_opt("-s", "  -s -S --debugmode");
}

/* The directory the executable lives in: absolute and free of symlinks wherever the host allows (VC-11).  Headers are named
 * from it, so a relative spelling ("bin/../inc") would name them relative to wherever the compiler happened to be started. */
static char *dir_of_path(const char *path)
{
    char buf[4096], *slash;
    size_t n = strlen(path);
    if (n > sizeof buf - 1)
        n = sizeof buf - 1;
    memcpy(buf, path, n);                   /* (strncpy would zero-fill all 4096 words: ~65 K cycles on the console) */
    buf[n] = 0;
    slash = strrchr(buf, '/');
#ifdef _WIN32
    if (strrchr(buf, '\\') && (!slash || strrchr(buf, '\\') > slash))
        slash = strrchr(buf, '\\');
#endif
    if (!slash)
        return xstrdup(".");
    if (slash == buf)
        slash++;                        /* "/v32cc": the directory is "/" */
    *slash = 0;
    return xstrdup(buf);
}

static char *exe_dir(const char *argv0)
{
    char buf[4096], real[4096];
    (void)real;                         /* unused on hosts with neither _NSGetExecutablePath nor realpath (Windows) */
#ifdef __linux__
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n > 0) {
        buf[n] = 0;
        return dir_of_path(buf);
    }
#endif
#ifdef _WIN32
    {
        DWORD wn = GetModuleFileNameA(NULL, buf, (DWORD)sizeof buf);
        if (wn > 0 && wn < sizeof buf)
            return dir_of_path(buf);
    }
#endif
#ifdef __APPLE__
    {
        uint32_t size = sizeof buf;
        if (_NSGetExecutablePath(buf, &size) == 0) {
            if (realpath(buf, real))
                return dir_of_path(real);
            return dir_of_path(buf);
        }
    }
#endif
#ifdef V32CC_HAVE_REALPATH
    if (!strchr(argv0, '/')) {          /* started through PATH: find the file the shell found */
        const char *path = getenv("PATH");
        while (path && *path) {
            const char *end = strchr(path, ':');
            size_t len = end ? (size_t)(end - path) : strlen(path);
            if (len && len + strlen(argv0) + 2 < sizeof buf) {
                snprintf(buf, sizeof buf, "%.*s/%s", (int)len, path, argv0);
                if (access(buf, X_OK) == 0 && realpath(buf, real))
                    return dir_of_path(real);
            }
            path = end ? end + 1 : NULL;
        }
    }
    if (realpath(argv0, real))
        return dir_of_path(real);
#endif
    return dir_of_path(argv0);
}

static char *replace_ext(const char *path, const char *ext)
{
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    int len = (int)strlen(path);
#ifdef _WIN32
    if (strrchr(path, '\\') && (!slash || strrchr(path, '\\') > slash))
        slash = strrchr(path, '\\');     /* C:\my.games\pong: no extension to replace */
#endif
    if (dot && (!slash || dot > slash))
        len = (int)(dot - path);
    return xformat("%.*s.%s", len, path, ext);
}

static const char *rom_title_opt;      /* --title-opt=TEXT */
static int rom_same_opt_title;         /* --no-diff-opt-title */

#if WITH_LD
/* Archive members are linked only when they define something that is used and
 * not defined yet; pulling one in can make further members necessary. */
static int defines_symbol(Obj *o)
{
    if (o->is_static || !o->name[0] || o->is_string)
        return 0;
    return o->is_function ? o->body != NULL : o->is_definition;
}

/* -k NAME keeps one definition, -k 'PREFIX*' every definition whose name starts with PREFIX. */
int keep_pattern_matches(const char *name)
{
    int i;
    for (i = 0; i < opt_keep.len; i++) {
        const char *k = opt_keep.data[i];
        size_t n = strlen(k);
        if (n && k[n - 1] == '*' && !strncmp(name, k, n - 1))
            return 1;
    }
    return 0;
}

static int is_wanted(Map *wanted, const char *name)
{
    return map_get(wanted, (char *)name) != NULL || keep_pattern_matches(name);
}

/* An archive member the link may pull in: already parsed (a V32A 1 archive is read whole), or only named in an index (V32A 2: parsed
 * when it is taken, so the linker holds the index and the members it uses, not the whole library) */
typedef struct ArMember {
    Program *prog;
    ArchiveIndex *ai;
    int m;
} ArMember;

static Vec ar_names_scratch;

static Vec *member_defs(ArMember *e)
{
    Obj *o;
    if (e->ai)
        return &e->ai->defs[e->m];
    ar_names_scratch.len = 0;
    for (o = e->prog->globals; o; o = o->next)
        if (defines_symbol(o))
            vec_push(&ar_names_scratch, o->name);
    return &ar_names_scratch;
}

static void pull_archive_members(Vec *progs, Vec *archives)
{
    Map defined, wanted;
    Vec taken;
    int pi, i, changed = 1;
    memset(&defined, 0, sizeof defined);
    memset(&wanted, 0, sizeof wanted);
    memset(&taken, 0, sizeof taken);
    for (i = 0; i < archives->len; i++)
        vec_push(&taken, NULL);
    map_put(&wanted, opt_entry, (void *)1);
    if (opt_bios)
        map_put(&wanted, "error_handler", (void *)1);
    for (i = 0; i < opt_keep.len; i++)
        map_put(&wanted, opt_keep.data[i], (void *)1);

    /* note the definitions and the references of every program linked so far */
    for (pi = 0; pi < progs->len; pi++) {
        Program *p = progs->data[pi];
        Obj *o;
        for (o = p->globals; o; o = o->next) {
            int k;
            if (defines_symbol(o))
                map_put(&defined, o->name, (void *)1);
            for (k = 0; k < o->refs.len; k++) {
                Obj *r = o->refs.data[k];
                if (!r->is_static && r->name[0] && !r->is_string && !defines_symbol(r))
                    map_put(&wanted, r->name, (void *)1);
            }
        }
    }
    while (changed) {
        changed = 0;
        for (i = 0; i < archives->len; i++) {
            ArMember *e = archives->data[i];
            Program *m;
            Vec *defs;
            Obj *o;
            int take = 0, k;
            if (taken.data[i])
                continue;
            defs = member_defs(e);
            for (k = 0; k < defs->len && !take; k++)
                if (is_wanted(&wanted, defs->data[k]) && !map_get(&defined, defs->data[k]))
                    take = 1;
            if (!take)
                continue;
            if (!e->prog)
                e->prog = read_object(archive_read_member(e->ai, e->m), xformat("%s(%s)", e->ai->path, e->ai->mname[e->m]));
            m = e->prog;
            if (opt_verbose && e->ai)
                fprintf(stderr, "member %s(%s): %ld\n", e->ai->path, e->ai->mname[e->m], e->ai->len[e->m]);
            taken.data[i] = (void *)1;
            changed = 1;
            vec_push(progs, m);
            for (o = m->globals; o; o = o->next) {
                int k;
                if (defines_symbol(o))
                    map_put(&defined, o->name, (void *)1);
                for (k = 0; k < o->refs.len; k++) {
                    Obj *r = o->refs.data[k];
                    if (!r->is_static && r->name[0] && !r->is_string && !defines_symbol(r))
                        map_put(&wanted, r->name, (void *)1);
                }
            }
        }
    }
}


/* The definition `packrom` reads: the program is assumed to be assembled to OUTPUT with .vbin as its extension. */
/* optimized: the twin for the v32opt build -- binary NAMEOpt.vbin, title "<title> [optimized]" */
static void write_rom_xml(const char *xml_path, const char *output, int optimized)
{
    FILE *fp = fopen_out(xml_path, "wb");      /* LF on every host, like the other outputs */
    char *vbin = replace_ext(output, "vbin");
    {
        /* packrom reads every path relative to the definition: name the binary as seen from the XML's own folder */
        char *vabs = path_absolute(vbin);
        char *rel = path_relative_to(path_absolute(path_dir(xml_path)), vabs);
        vbin = rel ? rel : vabs;
    }
    const char *base = strrchr(output, '/');
    char *title = replace_ext(base ? base + 1 : output, "");
    if (optimized) {
        size_t n = strlen(vbin);              /* NAME.vbin -> NAMEOpt.vbin */
        vbin = xformat("%.*sOpt.vbin", (int)(n - 5), vbin);
    }
    int i;
    if (!fp)
        fatal("cannot open output file \"%s\"", xml_path);
    title[strlen(title) - 1] = 0;           /* replace_ext(.., "") leaves the dot */
    if (rom_title)
        title = rom_title;
    if (optimized && rom_title_opt)
        title = xstrdup(rom_title_opt);
    else if (optimized && !rom_same_opt_title)
        title = xformat("%.51s [optimized]", title);
    if (strlen(title) > 63)
        title[63] = 0;
    fprintf(fp, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"no\" ?>\n<rom-definition version=\"1.0\">\n");
    fprintf(fp, "    <rom type=\"%s\" title=\"%s\" version=\"%s\" />\n", opt_bios ? "bios" : "cartridge", title, rom_version ? rom_version : "1.0");
    fprintf(fp, "    <binary path=\"%s\" />\n    <textures>\n", vbin);
    for (i = 0; i < rom_textures.len; i++)
        fprintf(fp, "        <texture path=\"%s\" />\n", resource_xml_name(1, i));
    fprintf(fp, "    </textures>\n    <sounds>\n");
    for (i = 0; i < rom_sounds.len; i++)
        fprintf(fp, "        <sound path=\"%s\" />\n", resource_xml_name(0, i));
    fprintf(fp, "    </sounds>\n</rom-definition>\n");
    fclose(fp);
}

#endif /* WITH_LD */

#if WITH_CPP
/* -E: the token stream as text.  A `# line "file"` marker (flag 1: a header) starts the output and is repeated
 * wherever the next token is not on the line the output has reached, so a later stage can report the original
 * file and line; nearby lines are kept by blank lines instead.  Tokens are separated by a space where
 * they had one or would otherwise read back differently.  The ROM resources #texture / #sound collected so far
 * follow as `#pragma v32cc texture "file"` lines. */
static void put_marker(FILE *fp, File *f, int line)
{
    const char *c;
    fprintf(fp, "# %d \"", line);
    for (c = f->name; *c; c++) {
        if (*c == '"' || *c == '\\')
            fputc('\\', fp);
        fputc(*c, fp);
    }
    fputc('"', fp);
    if (f->is_header)
        fputs(" 1", fp);
    fputc('\n', fp);
}

static void put_pragma_string(FILE *fp, const char *c)
{
    fputc('"', fp);
    for (; *c; c++) {
        if (*c == '"' || *c == '\\')
            fputc('\\', fp);
        fputc(*c, fp);
    }
    fputc('"', fp);
}

/* src: parallel to list (where each file was found, or NULL), or NULL itself; a place is a second string on the line */
static void put_rom_pragmas(FILE *fp, const char *kind, Vec *list, Vec *src, int from)
{
    for (; from < list->len; from++) {
        fprintf(fp, "#pragma v32cc %s ", kind);
        put_pragma_string(fp, list->data[from]);
        if (src && src->data[from]) {
            fputc(' ', fp);
            put_pragma_string(fp, src->data[from]);
        }
        fputc('\n', fp);
    }
}

static int pp_textures_done, pp_sounds_done, pp_hints_done;

/* The writer keeps what it needs between calls (the preprocessor streams its output in pieces and releases the tokens
 * behind it): the file and line the output has reached, whether the output line is empty, and a copy of the last token. */
typedef struct {
    FILE *fp;
    File *cur;                          /* points at cur_copy: the File a token names may be released with its line */
    File cur_copy;
    Token prev;
    char prevtext[64];
    int have_prev;
    int line;                           /* the source line of the output line being written */
    int fresh;                          /* nothing written on it yet */
    int any;
} Printer;

static void printer_init(Printer *p, FILE *fp)
{
    memset(p, 0, sizeof *p);
    p->fp = fp;
    p->fresh = 1;
}

static void printer_emit(Token *tok, void *ctx)
{
    Printer *p = ctx;
    FILE *fp = p->fp;
    for (; tok && tok->kind != TK_EOF; tok = tok->next) {
        Token *ot = tok;
        File *tf;
        int tl, n;
        while (ot->origin)                      /* a macro expansion sits where the program wrote the macro */
            ot = ot->origin;
        tf = ot->file ? ot->file : p->cur;
        tl = ot->file ? ot->line : p->line;
        if (p->cur && tf && tf->name[0] == '<') {  /* made by the compiler (<built-in>, <command-line>): where we are */
            tf = p->cur;
            tl = p->line;
        }
        if (!p->cur || !tf || strcmp(tf->name, p->cur->name)) {
            if (!p->fresh)
                fputc('\n', fp);
            if (tf)
                put_marker(fp, tf, tl);
            if (tf && tf != &p->cur_copy) {
                size_t nl = strlen(tf->name) + 1;
                char *nm = malloc(nl);
                if (!nm)
                    fatal("out of memory");
                memcpy(nm, tf->name, nl);
                free((void *)p->cur_copy.name);
                p->cur_copy = *tf;
                p->cur_copy.name = nm;
                p->cur = &p->cur_copy;
            } else if (!tf) {
                p->cur = NULL;
            }
            p->line = tl;
            p->fresh = 1;
        } else if (tl != p->line) {
            if (tl > p->line && tl - p->line <= 8) {
                int k;
                for (k = p->line; k < tl; k++)
                    fputc('\n', fp);
            } else {
                if (!p->fresh)
                    fputc('\n', fp);
                put_marker(fp, tf, tl);
            }
            p->line = tl;
            p->fresh = 1;
        }
        if (tok->ival && tok->kind == TK_IDENT &&
            (tok_equal(tok, "for") || tok_equal(tok, "while") || tok_equal(tok, "do"))) {
            /* loop hints from a pragma (docs/HINTS.md): a line of their own, then the line marker puts the count right */
            int h = LOOP_HINT_HEAT(tok->ival), u = LOOP_HINT_UNROLL(tok->ival);
            if (!p->fresh)
                fputc('\n', fp);
            fputs("#pragma v32cc loop", fp);
            if (h)
                fputs(h == LOOP_HEAT_HOT ? " hot" : " cold", fp);
            if (u == LOOP_UNROLL_NO)
                fputs(" nounroll", fp);
            else if (u == LOOP_UNROLL_FULL)
                fputs(" unroll full", fp);
            else if (u)
                fprintf(fp, " unroll %d", u);
            fputc('\n', fp);
            if (tf)
                put_marker(fp, tf, tl);
            p->line = tl;
            p->fresh = 1;
        }
        if (!p->fresh && (tok->has_space || tokens_would_join(p->have_prev ? &p->prev : NULL, tok)))
            fputc(' ', fp);
        fwrite(tok->loc, 1, (size_t)tok->len, fp);
        p->fresh = 0;
        p->any = 1;
        n = tok->len < (int)sizeof p->prevtext ? tok->len : (int)sizeof p->prevtext;
        p->prev = *tok;
        memcpy(p->prevtext, tok->loc + (tok->len - n), (size_t)n);
        p->prev.loc = p->prevtext;
        p->prev.len = n;
        p->have_prev = 1;
    }
}

static void printer_finish(Printer *p)
{
    if (!p->fresh || !p->any)
        fputc('\n', p->fp);
    if (!pp_hints_done) {                       /* #title / #version, once */
        Vec one;
        memset(&one, 0, sizeof one);
        if (rom_title) {
            vec_push(&one, rom_title);
            put_rom_pragmas(p->fp, "title", &one, NULL, 0);
            one.len = 0;
        }
        if (rom_version) {
            vec_push(&one, rom_version);
            put_rom_pragmas(p->fp, "version", &one, NULL, 0);
        }
        pp_hints_done = rom_title || rom_version;
    }
    put_rom_pragmas(p->fp, "texture", &rom_textures, &rom_texture_src, pp_textures_done);
    put_rom_pragmas(p->fp, "sound", &rom_sounds, &rom_sound_src, pp_sounds_done);
    pp_textures_done = rom_textures.len;
    pp_sounds_done = rom_sounds.len;
    free((void *)p->cur_copy.name);
    p->cur_copy.name = NULL;
    p->cur = NULL;
}

#if V32CC_STAGE != 1
static void print_preprocessed(Token *tok, FILE *fp)
{
    Printer p;
    printer_init(&p, fp);
    printer_emit(tok, &p);
    printer_finish(&p);
}
#endif

#if V32CC_STAGE == 1
/* -E to a file that is removed again when the run fails (the output is written as it is made, not at the end) */
static FILE *pp_out_file;
static const char *pp_out_path;
static int pp_out_busy;                 /* an input is being written: a failure removes the file */

static void pp_out_cleanup(void)
{
    if (pp_out_path && pp_out_busy) {
        fclose(pp_out_file);
        remove(pp_out_path);
    }
}
#endif
#endif /* WITH_CPP */

#if WITH_CPP || WITH_CC1
/* -MD / -MF: a Makefile rule `target: every file that was read` (like gcc -MD; paths as the compiler opened them). */
static void write_deps(const char *dep_path, const char *target, int skip_system, Vec *extra)
{
    FILE *fp = fopen_out(dep_path, "wb");
    char *cwd = path_cwd();
    int i, col;
    if (!fp) {
        fatal("cannot open dependency file \"%s\"", dep_path);
        return;
    }
    col = fprintf(fp, "%s:", target);
    for (i = 0; i < dep_count() + (extra ? extra->len : 0); i++) {
        const char *d = i < dep_count() ? dep_get(i) : extra->data[i - dep_count()];
        const char *c;
        if (skip_system && cpp_in_system_dir(d))
            continue;
        if (cwd && d[0] == '/' && !strncmp(d, cwd, strlen(cwd)) && d[strlen(cwd)] == '/')
            d += strlen(cwd) + 1;               /* under the current directory: as the Makefile writes it */
        if (col > 70) {
            fputs(" \\\n ", fp);
            col = 1;
        }
        fputc(' ', fp);
        col++;
        for (c = d; *c; c++, col++) {
            if (*c == ' ' || *c == '#')
                fputc('\\', fp);
            else if (*c == '$')
                fputc('$', fp);
            fputc(*c, fp);
        }
    }
    fputc('\n', fp);
    fclose(fp);
}
#endif /* WITH_CPP || WITH_CC1 */

#if WITH_LD
/* The globals must fit in the console's RAM (4M words, 0x000000..0x3FFFFF), below the stack (which starts at the top
 * and grows down) and, with the cartridge C library, below its heap (1M words up, unless v32_set_heap moves it; the
 * v32nix library's heap comes from sbrk).  With --data-after-text the addresses are not known until load time. */
#define V32_RAM_WORDS 0x400000
#define V32_STACK_ROOM 0x10000
#define V32_HOSTED_HEAP 0x100000

static void check_ram_fit(Image *img, int fixed_heap)
{
    long end = img->ram_end;
    if (opt_data_after_text)
        return;
    if (end > V32_RAM_WORDS)
        fatal("the globals end at word %ld (0x%lX), past the console's %d words of RAM", end, end, V32_RAM_WORDS);
    else if (end > V32_RAM_WORDS - V32_STACK_ROOM)
        warn_kind(NULL, "ram-size", "the globals end at word %ld (0x%lX): less than %d words of RAM are left for the stack",
                  end, end, V32_STACK_ROOM);
    else if (fixed_heap && end > V32_HOSTED_HEAP)
        warn_kind(NULL, "ram-size", "the globals end at word %ld (0x%lX), inside the C library's heap (from 0x%X): call "
                  "v32_set_heap before the first malloc (v32-heap(3))", end, end, V32_HOSTED_HEAP);
}
#endif

/* A numeric option's value: decimal, 0x hex or 0 octal, all of it a number, at least min and within a word. */
static long option_number(const char *opt, const char *s, long min)
{
    char *e;
    long v;
    errno = 0;
    v = strtol(s, &e, 0);
    if (!*s || *e || errno || v < min || v > 0x7fffffffL)
        fatal("%s needs a number%s, not \"%s\"", opt, min == 0 ? " of 0 or more" : min == 1 ? " of 1 or more" : "", s);
    return v;
}

/* do the two names (an input and the -o file) name one file?  Only a file that exists can be the same one. */
static int same_file(const char *a, const char *b)
{
#ifdef V32CC_HAVE_REALPATH
    char ra[4096], rb[4096];
    if (strcmp(a, "-") && realpath(a, ra) && realpath(b, rb))
        return !strcmp(ra, rb);
    return 0;
#else
    return strcmp(a, "-") && !strcmp(a, b);
#endif
}

/* A library archive of the compiler's: next to it in lib/, in ../lib, where it is installed, or in the install layouts */
static char *find_library(const char *dir, const char *name)
{
    char *cand[5];
    int c;
    cand[0] = xformat("%s/lib/%s", dir, name);
    cand[1] = xformat("%s/../lib/%s", dir, name);
    cand[2] = NULL;
#ifdef V32CC_LIBDIR
    cand[2] = xformat("%s/%s", V32CC_LIBDIR, name);   /* installed apart from the binary */
#endif
    cand[3] = xformat("%s/../Vircon32/v32tools/library/v32cc/%s", dir, name);
    cand[4] = xformat("%s/library/v32cc/%s", dir, name);   /* the Windows install layout, moved */
    for (c = 0; c < 5; c++) {
        FILE *t;
        if (!cand[c])
            continue;
        t = fopen(cand[c], "r");
        if (t) {
            fclose(t);
            return cand[c];
        }
    }
    return NULL;
}

/* Binary mode: objects and archives are read back with byte offsets (archive_read_member), which a Windows text-mode
 * stream would break by writing every \n as \r\n.  Assembly is LF-only on every host, as the stock tools accept. */
static FILE *open_output(const char *path)
{
    return !strcmp(path, "-") ? stdout : fopen_out(path, "wb");
}

#if WITH_CC1 || WITH_LD
static int close_output(FILE *fp)
{
    return fp == stdout ? fflush(fp) : fclose(fp);
}
#endif

int main(int argc, char **argv)
{
    Vec inputs, defines, includes;
    const char *output = NULL;
    int nostdinc = 0, i;
    int data_base_given;
    int compile_only = 0, make_archive = 0, opt_level = 0, stock_cli = 0;
    const char *rom_xml = NULL;
    FILE *pp_out = NULL;
    const char *hosted_libc = NULL;     /* --hosted-libc=NAME: libc-NAME.v32a, a flavour of the library (libc-v32nix for v32nix) */
    int null_given = 0, print_kept = 0, preprocess_only = 0, target_compat = 0;
    int build_scripts = 0;              /* 1: write them (also without --rom-xml); -1: never */
    const char *script_formats = "sh,bat", *script_dir_opt = NULL;
    int dep_mode = 0;                   /* -MD: every file read; -MMD: not the system headers */
    const char *dep_file = NULL, *dep_target = NULL;
    Vec archives;                       /* ArMember*: members not yet pulled in */
    Vec progs;
    Image *img;
    FILE *fp;
    char *dir;

    (void)rom_xml; (void)pp_out; (void)fp; (void)img; (void)script_formats; (void)script_dir_opt; (void)build_scripts;
    (void)opt_stats; (void)print_kept; (void)make_archive; (void)null_given; (void)dep_mode; (void)dep_file; (void)dep_target;
    memset(&inputs, 0, sizeof inputs);
    memset(&defines, 0, sizeof defines);
    memset(&includes, 0, sizeof includes);
    memset(&progs, 0, sizeof progs);
    memset(&archives, 0, sizeof archives);
    prog_name = V32CC_STAGE == 1 ? "v32cpp" : V32CC_STAGE == 2 ? "v32cc1" : V32CC_STAGE == 3 ? "v32ld" : "v32cc";
    opt_data_base = 1;
    data_base_given = 0;

#if V32CC_STAGE == 0
    {   /* Installed (or linked) as `compile`, the stock compiler's name: a drop-in for stock build scripts.  The
         * assembly is for the stock `assemble` (--standard; --asm-syntax=enhanced still overrides it), the globals are laid
         * out as the stock compiler lays them out (from address 0, unreferenced ones kept: --data-base 0 --keep-data;
         * --data-base still overrides it), and -c, which the stock compiler accepts and ignores, does not switch to
         * separate compilation. */
        const char *base = argv[0], *p;
        for (p = argv[0]; *p; p++)
            if (*p == '/' || *p == '\\')
                base = p + 1;
        for (i = 1; i < argc; i++)          /* --stock-mode: the same under any name (before the options it defaults) */
            if (!strcmp(argv[i], "--stock-mode"))
                stock_cli = 1;
        if (stock_cli || !strcmp(base, "compile") || !strcmp(base, "compile.exe") || !strcmp(base, "Compile.exe") ||
            !strcmp(base, "COMPILE.EXE")) {
            stock_cli = 1;
            opt_stock_dialect = 1;
            /* `embedded` paths: relative to the current directory, as the stock tools read them (gen.c) */
            opt_asm_standard = 1;
            opt_data_base = 0;
            opt_keep_data = 1;
        }
    }
#endif

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
#if V32CC_STAGE
        if (a[0] == '-' && a[1])
            stage_check(a);
#endif
        if (!strcmp(a, "--help")) {
            usage();
            return 0;
        }
        if (!strcmp(a, "--version")) {
            printf("v32cc %s\nVircon32 C compiler\n", V32CC_VERSION);
            return 0;
        }
        if (!strcmp(a, "-v")) { opt_verbose = 1; continue; }
        if (!strcmp(a, "--stats")) {
            opt_stats = 1;
#ifdef HAVE_SBRK
            stats_brk0 = (char *)sbrk(0);
#endif
            atexit(print_stats);
            continue;
        }
        if (!strcmp(a, "-w")) { opt_warn_disable = 1; continue; }
        if (!strcmp(a, "-pthread") || !strcmp(a, "-lpthread") || !strcmp(a, "-lm") || !strcmp(a, "-lc") ||
            !strcmp(a, "-lrt") || !strcmp(a, "-lcurses") || !strcmp(a, "-lncurses"))
            continue;                   /* the threads, the maths and the rest are all in the one C library */
        if (!strcmp(a, "-Werror") || !strcmp(a, "--warn-error")) { warn_error_list("all"); continue; }
        if (!strncmp(a, "--warn-error=", 13)) { warn_error_list(a + 13); continue; }
        if (!strcmp(a, "--list-warnings")) { puts("Warning kinds (-Wkind, -Wno-kind, --warn-error=kind):"); list_warnings(); return 0; }
        if (!strcmp(a, "-b")) { opt_bios = 1; continue; }
        if (!strcmp(a, "-g")) { opt_debug_info = 1; continue; }
        if (!strcmp(a, "--standard") || !strcmp(a, "--asm-syntax=standard")) { opt_asm_standard = 1; continue; }
        if (!strcmp(a, "--asm-syntax=enhanced")) { opt_asm_standard = 0; continue; }
        if (!strcmp(a, "--freestanding")) { opt_freestanding = 1; continue; }
        if (!strcmp(a, "--hosted")) { opt_hosted = 1; continue; }
        if (!strncmp(a, "--hosted-libc=", 14) && a[14]) { opt_hosted = 1; hosted_libc = a + 14; continue; }
        if (!strcmp(a, "--long-long=64")) { opt_ll64 = 1; continue; }
        if (!strcmp(a, "--long-long=32")) { opt_ll64 = 0; continue; }
        if (!strcmp(a, "--malloc=tlsf")) { opt_malloc_tlsf = 1; continue; }
        if (!strcmp(a, "--malloc=default")) { opt_malloc_tlsf = 0; continue; }
        if (!strncmp(a, "--malloc=", 9))
            fatal("--malloc= takes tlsf or default, not '%s'", a + 9);
        if (!strncmp(a, "--long-long=", 12)) fatal("--long-long takes 32 or 64");
        if (!strcmp(a, "--yield-points")) { opt_yield_points = 1; continue; }
        if (!strcmp(a, "--yield-points=all")) { opt_yield_points = 1; opt_yield_loops = 0; continue; }
        if (!strcmp(a, "--yield-points=loops")) { opt_yield_points = 1; opt_yield_loops = 1; continue; }
        if (!strncmp(a, "--yield-points=", 15)) {
            opt_yield_points = (int)option_number("--yield-points=", a + 15, 1);
            if (opt_yield_points < 1)
                fatal("--yield-points needs a count of 1 or more");
            continue;
        }
        if (!strncmp(a, "--yield-fn=", 11)) { opt_yield_fn = a + 11; continue; }
        if (!strncmp(a, "--yield-deadline=", 17)) { opt_yield_deadline = a + 17; continue; }
        if (!strncmp(a, "--embed-paths=", 14)) {
            const char *v = a + 14;
            if (!strcmp(v, "auto")) opt_embed_paths = 0;
            else if (!strcmp(v, "absolute")) opt_embed_paths = 1;
            else if (!strcmp(v, "relative")) opt_embed_paths = 2;
            else if (!strcmp(v, "name")) opt_embed_paths = 3;
            else fatal("--embed-paths takes absolute, relative, name or auto");
            continue;
        }
        if (!strcmp(a, "-MD") || !strcmp(a, "-MMD")) { dep_mode = a[2] == 'M' ? 2 : 1; continue; }
        if (!strcmp(a, "-MF") || !strcmp(a, "-MT")) {
            if (i + 1 >= argc)
                fatal("missing argument after '%s'", a);
            if (a[2] == 'F') dep_file = argv[++i]; else dep_target = argv[++i];
            continue;
        }
        if (!strcmp(a, "--asm-objects")) { opt_asm_objects = 1; opt_allow_undefined = 1; continue; }
        if (!strcmp(a, "--build-scripts")) { build_scripts = 1; continue; }
        if (!strncmp(a, "--build-scripts=", 16)) {
            int sh, bat, mk;
            const char *bad = v32b_formats(a + 16, &sh, &bat, &mk);
            if (bad)
                fatal("unknown build script format '%s' (use sh, bat and/or make)", bad);
            build_scripts = 1;
            script_formats = a + 16;
            continue;
        }
        if (!strcmp(a, "--no-build-scripts")) { build_scripts = -1; continue; }
        if (!strncmp(a, "--build-script-dir=", 19)) { script_dir_opt = a + 19; continue; }
        if (!strcmp(a, "--build-script-dir") && i + 1 < argc) { script_dir_opt = argv[++i]; continue; }
        if (!strncmp(a, "--title-opt=", 12)) { rom_title_opt = a + 12; continue; }
        if (!strcmp(a, "--title-opt") && i + 1 < argc) { rom_title_opt = argv[++i]; continue; }
        if (!strcmp(a, "--no-diff-opt-title")) { rom_same_opt_title = 1; continue; }
        if (!strncmp(a, "--assembler=", 12)) { opt_assembler = a + 12; continue; }
        if (!strcmp(a, "--nostdinc")) { nostdinc = 1; continue; }
        if (!strcmp(a, "--rom-xml") && i + 1 < argc) { rom_xml = argv[++i]; continue; }
        if (!strcmp(a, "--keep-data")) { opt_keep_data = 1; continue; }
        if (!strcmp(a, "--print-kept")) { print_kept = 1; continue; }
        if (!strncmp(a, "--ffi-c-heap=", 13)) {
            char *e;
            opt_ffi_c_heap = strtol(a + 13, &e, 0);
            if (!a[13] || *e || opt_ffi_c_heap < 0)
                fatal("--ffi-c-heap= needs a number of words, 0 or more");
            continue;
        }
        if (!strcmp(a, "--pic-data")) { opt_pic_data = 1; continue; }
        if (!strcmp(a, "--no-clear-globals")) { opt_clear_globals = 0; continue; }
        if (!strcmp(a, "--data-after-text")) { opt_data_after_text = opt_pic_data = 1; continue; }
        if (!strcmp(a, "--rom-xml-ext")) { opt_rom_xml_ext = 1; continue; }
        if (!strcmp(a, "-E")) { preprocess_only = 1; continue; }
        if (!strncmp(a, "--target-compat=", 16)) {
            const char *v = a + 16;
            if (!strcmp(v, "v32cxx") || !strcmp(v, "v32c++")) target_compat = 1;
            else if (!strcmp(v, "stock") || !strcmp(v, "v32cc")) target_compat = 0;
            else fatal("--target-compat takes v32cxx or stock");
            continue;
        }
        if (!strcmp(a, "--allow-undefined")) { opt_allow_undefined = 1; continue; }
        if (!strcmp(a, "-c")) { compile_only = !stock_cli; continue; }
        if (!strcmp(a, "--stock-mode")) continue;          /* read before the options */
        if (!strcmp(a, "--archive")) { make_archive = 1; continue; }
        if (!strcmp(a, "-O1") || !strcmp(a, "-O2") || !strcmp(a, "-O3")) { opt_level = 1; continue; }
        if (!strcmp(a, "-O0")) { opt_level = 0; continue; }
        if (!strcmp(a, "--emit-hints")) { opt_emit_hints = 1; continue; }
        if (!strcmp(a, "--no-emit-hints")) { opt_emit_hints = 0; continue; }
        if (!strcmp(a, "-s") || !strcmp(a, "-S") || !strcmp(a, "--debugmode"))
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
            else if (!strcmp(a, "--null")) { opt_null_value = (int)option_number(a, argv[i], -0x7fffffffL - 1); null_given = 1; }
            else { opt_data_base = option_number(a, argv[i], 0); data_base_given = 1; }
            continue;
        }
        if (!strncmp(a, "-I", 2) && a[2]) { vec_push(&includes, (void *)(a + 2)); continue; }
        if (!strncmp(a, "-D", 2) && a[2]) { vec_push(&defines, xformat("D%s", a + 2)); continue; }
        if (!strncmp(a, "-U", 2) && a[2]) { vec_push(&defines, xformat("U%s", a + 2)); continue; }
        if (!strncmp(a, "-e", 2) && a[2]) { opt_entry = a + 2; continue; }
        if (!strncmp(a, "-W", 2) && warn_option(a + 2))
            continue;
        if (a[0] == '-' && a[1])
            fatal("unrecognized command line option '%s'", a);
        vec_push(&inputs, (void *)a);
    }
    if (!inputs.len)
        fatal("no input file");
    if (output && strcmp(output, "-")) {        /* `v32cc a.c -o a.c` would truncate the source before reading it */
        for (i = 0; i < inputs.len; i++)
            if (same_file(inputs.data[i], output))
                fatal("output file \"%s\" is also an input file", output);
    }
    if (opt_emit_hints < 0)                 /* not given: the hints come with optimization (-O1 and up) */
        opt_emit_hints = opt_level > 0;
#if V32CC_STAGE == 1
    preprocess_only = 1;
#elif V32CC_STAGE == 2
    compile_only = 1;
#endif
#if WITH_LD
    if (make_archive) {
        Vec names, datas;
        memset(&names, 0, sizeof names);
        memset(&datas, 0, sizeof datas);
        if (!output)
            fatal("--archive needs the archive name: -o lib.v32a");
        for (i = 0; i < inputs.len; i++) {
            char *d = read_file(inputs.data[i]);
            if (!d)
                fatal("cannot open input file \"%s\"", (char *)inputs.data[i]);
            if (!objfile_is_object(d))
                fatal("\"%s\" is not an object file", (char *)inputs.data[i]);
            vec_push(&names, inputs.data[i]);
            vec_push(&datas, d);
        }
        fp = open_output(output);
        if (!fp)
            fatal("cannot open output file \"%s\"", output);
        write_archive(&names, &datas, fp);
        if (close_output(fp))
            fatal("error writing \"%s\"", output);
        return 0;
    }
#else
    (void)make_archive;
#endif
    if (target_compat == 1 && !null_given) {
        /* v32c++ and V32DOS sources: a null pointer is 0, tables are zero-filled */
        opt_null_value = 0;
        null_given = 1;
    }
    if (preprocess_only)
        compile_only = 0;
    if (opt_ll64 && opt_stock_dialect)
        fatal("--long-long=64 cannot be combined with --stock-mode: the stock compiler's long long is one word");
    if (opt_malloc_tlsf && opt_stock_dialect)
        fatal("--malloc=tlsf cannot be combined with --stock-mode: it is the stock compiler's dialect and library");
    if (opt_data_after_text && data_base_given)
        fatal("--data-after-text places the data itself: it cannot be combined with --data-base");
    if (opt_data_after_text)
        opt_data_base = 0;
    if (opt_pic_data && opt_asm_standard)
        fatal("--pic-data needs the enhanced assembly syntax (datasym is a v32as extension)");
    if (opt_pic_data && (opt_asm_objects || compile_only))
        fatal("--pic-data cannot be combined with -c or --asm-objects: the data base is known only when the program is linked");
    if (opt_ffi_c_heap >= 0 && compile_only)
        fatal("--ffi-c-heap= is a link option: FFI_MAX_MEM is known only when the program is linked");
    if (opt_ffi_c_heap >= 0 && opt_pic_data)
        fatal("--ffi-c-heap= needs the globals at fixed addresses: it cannot be combined with --pic-data or --data-after-text");
    if (opt_ffi_c_heap >= 0 && opt_asm_objects)
        fatal("--ffi-c-heap= cannot be combined with --asm-objects: the link does not see the data of hand-written modules");
    if (opt_asm_objects && opt_asm_standard)
        fatal("--asm-objects needs the enhanced assembly syntax (global/extern are v32as extensions)");
    if (compile_only && inputs.len > 1 && output)
        fatal("-o cannot be used with -c and several input files");
    if (!output && !compile_only && !preprocess_only) {
        if (!strcmp(inputs.data[0], "-"))
            fatal("-o is needed when the first input is standard input");
        output = replace_ext(inputs.data[0], "asm");
    }
    {
        /* standard input and output have no name to derive a dependency file, a debug file or a ROM definition from */
        int to_stdout = output && !strcmp(output, "-"), from_stdin = 0;
        for (i = 0; i < inputs.len; i++)
            if (!strcmp(inputs.data[i], "-"))
                from_stdin = 1;
        if (dep_mode && !dep_file && (to_stdout || from_stdin))
            fatal("-MD needs -MF when reading standard input or writing standard output");
        if (to_stdout && !compile_only && !preprocess_only && (opt_debug_info || rom_xml || build_scripts > 0 || print_kept))
            fatal("-o - cannot be combined with -g, --rom-xml, --build-scripts or --print-kept: they need a named output file");
    }

    dir = exe_dir(argv[0]);
    if (opt_malloc_tlsf && !compile_only && !preprocess_only) {
        /* --malloc=tlsf: the allocator entry points over <v32tlsf.h> (rtlib/tlsf_*.c), ahead of the C library,
         * so that libc's malloc.c member is not taken */
        const char *name;
        char *lib;
        if (opt_hosted) {
            if (null_given && opt_null_value != 0)
                fatal("--malloc=tlsf with --hosted needs NULL to be 0 (the C library's)");
            name = opt_asm_standard ? "libv32tlsf-hosted-std.v32a" : "libv32tlsf-hosted.v32a";
        } else {
            if (opt_null_value != 0 && opt_null_value != -1)
                fatal("--malloc=tlsf is built for NULL -1 (the default) and NULL 0, not --null %d", opt_null_value);
            name = xformat("libv32tlsf%s%s.v32a", opt_null_value == 0 ? "-null0" : "", opt_asm_standard ? "-std" : "");
        }
        lib = find_library(dir, name);
        if (!lib)
            fatal("--malloc=tlsf needs %s in lib/ or library/v32cc/ next to the compiler (in the source tree: `make libc`)", name);
        vec_push(&inputs, lib);
    }
    if (opt_hosted && !compile_only && !preprocess_only) {
        /* the ISO convention is NULL == 0; the library is the archive built for this assembly syntax, and returning
         * from main is exit() through the library's v32_main_exit */
        char *lib;
        /* libc[-NAME][-ll64][-std].v32a: --long-long=64 has a library of its own (printf's %lld, strtoll, ...) */
        const char *name = xformat("libc%s%s%s%s.v32a", hosted_libc ? "-" : "", hosted_libc ? hosted_libc : "",
                                   opt_ll64 ? "-ll64" : "", opt_asm_standard ? "-std" : "");
        if (!null_given)
            opt_null_value = 0;
        lib = find_library(dir, name);
        if (!lib)
            fatal("--hosted needs %s in lib/ or library/v32cc/ next to the compiler (in the source tree: `make libc`)", name);
        vec_push(&inputs, lib);
        vec_push(&opt_keep, "v32_main_exit");
    } else if (opt_hosted && !null_given) {
        opt_null_value = 0;
    }
    if (opt_ll64 && !compile_only && !preprocess_only) {
        /* --long-long=64: the run-time library of the long long operations (parse_wide.c, rtlib/v32ll.c) */
        const char *name = opt_asm_standard ? "libv32ll-std.v32a" : "libv32ll.v32a";
        char *lib = find_library(dir, name);
        if (!lib)
            fatal("--long-long=64 needs %s in lib/ or library/v32cc/ next to the compiler (in the source tree: `make libc`)", name);
        vec_push(&inputs, lib);
    }
    for (i = 0; i < includes.len; i++)
        cpp_add_include_path(includes.data[i], 0);
    if (!nostdinc) {
        cpp_add_include_path(xformat("%s/inc", dir), 1);
        cpp_add_include_path(xformat("%s/../inc", dir), 1);
#ifdef V32CC_INCDIR
        cpp_add_include_path(V32CC_INCDIR, 1);
#endif
        cpp_add_include_path(xformat("%s/../Vircon32/v32tools/include/v32cc", dir), 1);   /* the install layout, moved */
        cpp_add_include_path(xformat("%s/include/v32cc", dir), 1);   /* the Windows install layout, moved */
        if (opt_hosted) {
            cpp_add_include_path(xformat("%s/inc/hosted", dir), 1);
            cpp_add_include_path(xformat("%s/../inc/hosted", dir), 1);
#ifdef V32CC_INCDIR
            cpp_add_include_path(V32CC_INCDIR "/hosted", 1);
#endif
            cpp_add_include_path(xformat("%s/../Vircon32/v32tools/include/v32cc/hosted", dir), 1);
            cpp_add_include_path(xformat("%s/include/v32cc/hosted", dir), 1);
        }
        if (!opt_freestanding) {
            /* the headers of the stock Vircon32 tools, as `compile` has them */
            cpp_add_include_path(xformat("%s/inc/vircon32", dir), 1);
            cpp_add_include_path(xformat("%s/../inc/vircon32", dir), 1);
#ifdef V32CC_INCDIR
            cpp_add_include_path(V32CC_INCDIR "/vircon32", 1);
#endif
            cpp_add_include_path(xformat("%s/../Vircon32/v32tools/include/v32cc/vircon32", dir), 1);
            cpp_add_include_path(xformat("%s/include/v32cc/vircon32", dir), 1);
        }
    }

    parse_init();
    opt_release_functions = compile_only;     /* VM-3: each function is generated as soon as it is parsed */
    for (i = 0; i < inputs.len; i++) {
        const char *path = inputs.data[i];
#if V32CC_STAGE == 1
        File *stream_file = NULL;
#elif WITH_CPP
        Token *tok;
#endif
        int j;
        char *text;
#if WITH_CC1 && !WITH_CPP
        Lexer *lexer = NULL;
#endif
        int is_stdin = !strcmp(path, "-");
        {
            /* objects and archives are read, not compiled; an indexed archive only by its index (D44 of v32nix) */
            char *d;
#if WITH_LD
            ArchiveIndex *ai = is_stdin ? NULL : archive_open_index(path);
            if (ai) {
                int m;
                if (compile_only)
                    fatal("\"%s\" is already compiled; -c takes C sources", path);
                for (m = 0; m < ai->nmem; m++) {
                    ArMember *e = xalloc(sizeof(ArMember));
                    e->prog = NULL;
                    e->ai = ai;
                    e->m = m;
                    vec_push(&archives, e);
                }
                continue;
            }
#endif
            d = read_file(path);
            text = d;
            if (d && (objfile_is_object(d) || objfile_is_archive(d))) {
#if WITH_LD
                if (compile_only)
                    fatal("\"%s\" is already compiled; -c takes C sources", path);
                if (objfile_is_object(d)) {
                    vec_push(&progs, read_object(d, path));
                } else {
                    Vec mn, md;
                    int m;
                    memset(&mn, 0, sizeof mn);
                    memset(&md, 0, sizeof md);
                    read_archive(d, &mn, &md);
                    xfree(d, strlen(d) + 1);
                    for (m = 0; m < mn.len; m++) {
                        ArMember *e = xalloc(sizeof(ArMember));
                        e->prog = read_object(md.data[m], xformat("%s(%s)", path, (char *)mn.data[m]));
                        e->ai = NULL;
                        e->m = m;
                        vec_push(&archives, e);
                    }
                }
                continue;
#else
                fatal("\"%s\" is already compiled; %s takes C sources", path, prog_name);
#endif
            }
        }
#if V32CC_STAGE == 3
        (void)is_stdin;
        (void)text;
        fatal("\"%s\" is not an object or archive; %s links objects (compile C sources with v32cc1)", path, prog_name);
#endif
        if (opt_verbose)
            fprintf(stderr, "compiling %s\n", path);
#if WITH_CPP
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
#else
        (void)j;
#endif
#if V32CC_STAGE == 1
        stream_file = is_stdin ? new_file("<stdin>", text ? text : xstrdup("")) : open_source(path, text);
        if (is_stdin)
            stats_input += text ? (long)strlen(text) : 0;
        if (!stream_file)
            fatal("cannot open input file \"%s\"", path);
#elif WITH_CPP
        if (is_stdin)
            stats_input += text ? (long)strlen(text) : 0, tok = tokenize(new_file("<stdin>", text ? text : xstrdup("")));
        else
            tok = text ? tokenize_contents(path, text, NULL) : NULL;     /* the source read above: once (VM-1) */
        if (!tok)
            fatal("cannot open input file \"%s\"", path);
#elif WITH_CC1
        {
            /* v32cc1 reads text that is already expanded (nothing to preprocess; the tokenizer takes the line markers
             * and the parser the resource pragmas -E leaves) and takes it a declaration at a time (VM-4) */
            File *sf = is_stdin ? new_file("<stdin>", text ? text : xstrdup("")) : open_source(path, text);
            if (is_stdin)
                stats_input += text ? (long)strlen(text) : 0;
            if (!sf)
                fatal("cannot open input file \"%s\"", path);
            lexer = lexer_new(sf);
        }
#endif
#if V32CC_STAGE == 1
        {
            /* v32cpp: the text is read, expanded and written a line at a time (VM-5) */
            Printer pr;
            if (!pp_out) {
                pp_out = output ? open_output(output) : stdout;
                if (output && strcmp(output, "-") && pp_out) {
                    pp_out_file = pp_out;
                    pp_out_path = output;
                    atexit(pp_out_cleanup);
                }
            }
            if (!pp_out)
                fatal("cannot open output file \"%s\"", output);
            printer_init(&pr, pp_out);
            pp_out_busy = 1;
            preprocess_stream(stream_file, printer_emit, &pr);
            cpp_finish();
            printer_finish(&pr);
            if (error_count)
                fatal("preprocessor finished with errors");
            pp_out_busy = 0;
            fflush(pp_out);
            note_output(pp_out);
            if (dep_mode) {
                write_deps(dep_file ? dep_file : replace_ext(path, "d"), dep_target ? dep_target : path, dep_mode == 2, NULL);
                dep_reset();
            }
            continue;
        }
#elif WITH_CPP
        tok = preprocess(tok);
        cpp_finish();
        if (error_count)
            fatal("preprocessor finished with errors");
        if (preprocess_only) {
            if (!pp_out)
                pp_out = output ? open_output(output) : stdout;
            if (!pp_out)
                fatal("cannot open output file \"%s\"", output);
            print_preprocessed(tok, pp_out);
            fflush(pp_out);
            note_output(pp_out);
            if (dep_mode) {
                write_deps(dep_file ? dep_file : replace_ext(path, "d"), dep_target ? dep_target : path, dep_mode == 2, NULL);
                dep_reset();
            }
            continue;
        }
#endif
#if WITH_CC1
        {
#if WITH_CPP
            Program *prog = parse_program(tok, i);
#else
            Program *prog = parse_program_stream(lexer);
#endif
            if (error_count)
                fatal("parser finished with errors");
            if (compile_only) {
                const char *oname = output ? output : is_stdin ? "-" : replace_ext(path, "v32o");
                fp = open_output(oname);
                if (!fp)
                    fatal("cannot open output file \"%s\"", oname);
                write_object(prog, fp);
                note_output(fp);
                if (ferror(fp) || close_output(fp))
                    fatal("error writing \"%s\"", oname);
                if (error_count) {
                    if (strcmp(oname, "-"))
                        remove(oname);
                    fatal("code generation finished with errors");
                }
                if (dep_mode && (V32CC_STAGE == 0 || dep_count() > 0)) {
                    write_deps(dep_file ? dep_file : replace_ext(oname, "d"), dep_target ? dep_target : oname, dep_mode == 2, NULL);
                    dep_reset();
                }
            } else {
                vec_push(&progs, prog);
            }
        }
#endif
    }
#if WITH_CPP
    if (preprocess_only) {
        if (pp_out && pp_out != stdout)
            fclose(pp_out);
        else if (pp_out)
            fflush(pp_out);
        return error_count ? 1 : 0;
    }
#endif
    if (compile_only)
        return 0;
#if WITH_LD
    pull_archive_members(&progs, &archives);

    img = link_programs(&progs);
    check_ram_fit(img, opt_hosted && !(hosted_libc && !strcmp(hosted_libc, "v32nix")));
    if (error_count)
        fatal("linker finished with errors");
    if (print_kept)
        print_kept_symbols(img);

    fp = open_output(output);
    if (!fp)
        fatal("cannot open output file \"%s\"", output);
    gen_image(img, fp, output);
    note_output(fp);
    if (ferror(fp) || close_output(fp))
        fatal("error writing \"%s\"", output);
    if (build_scripts > 0 && !rom_xml)
        rom_xml = replace_ext(output, "xml");
    if (rom_xml) {
        /* the optimized twin (NAMEOpt.xml) is always written with the definition: the build scripts pack it when
         * v32opt is available, and what a script runs (with --no-build-scripts) must make every file it needs later */
        write_rom_xml(rom_xml, output, 0);
        if (strlen(rom_xml) > 4 && !strcmp(rom_xml + strlen(rom_xml) - 4, ".xml"))
            write_rom_xml(xformat("%.*sOpt.xml", (int)(strlen(rom_xml) - 4), rom_xml), output, 1);
        else
            write_rom_xml(xformat("%sOpt.xml", rom_xml), output, 1);
    }
    if (rom_xml && build_scripts >= 0) {
        Vec sargs, spath;
        const char *tool = strrchr(argv[0], '/') ? strrchr(argv[0], '/') + 1 : argv[0];
        char *tname = xstrdup(tool);
        int k;
        memset(&sargs, 0, sizeof sargs);
        memset(&spath, 0, sizeof spath);
        if (strlen(tname) > 4 && !strcmp(tname + strlen(tname) - 4, ".exe"))
            tname[strlen(tname) - 4] = 0;
        for (k = 1; k < argc; k++) {
            const char *a = argv[k];
            if (!strcmp(a, "-o") || !strcmp(a, "--rom-xml") || !strcmp(a, "-MF") || !strcmp(a, "-MT")) { k++; continue; }
            if (!strcmp(a, "-MD") || !strcmp(a, "-MMD") || !strncmp(a, "--build-scripts", 15) ||
                !strcmp(a, "--no-build-scripts") || !strncmp(a, "--build-script-dir=", 19) || !strncmp(a, "--assembler=", 12))
                continue;
            if (!strcmp(a, "--build-script-dir")) { k++; continue; }
            if (!strcmp(a, "-I") && k + 1 < argc) {
                vec_push(&sargs, (void *)a); vec_push(&spath, (void *)0);
                vec_push(&sargs, (void *)argv[++k]); vec_push(&spath, (void *)1);
                continue;
            }
            if (!strncmp(a, "-I", 2) && a[2]) {
                vec_push(&sargs, "-I"); vec_push(&spath, (void *)0);
                vec_push(&sargs, (void *)(a + 2)); vec_push(&spath, (void *)1);
                continue;
            }
            if ((!strcmp(a, "-D") || !strcmp(a, "-U") || !strcmp(a, "-e") || !strcmp(a, "-k") || !strcmp(a, "--null") ||
                 !strcmp(a, "--data-base") || !strcmp(a, "--title-opt")) && k + 1 < argc) {
                vec_push(&sargs, (void *)a); vec_push(&spath, (void *)0);
                vec_push(&sargs, (void *)argv[++k]); vec_push(&spath, (void *)0);
                continue;
            }
            vec_push(&sargs, (void *)a);
            vec_push(&spath, (a[0] == '-' && a[1]) ? (void *)0 : (void *)1);
        }
        emit_build_scripts(tname, output, rom_xml, inputs.data[0], opt_bios, opt_asm_standard, opt_debug_info,
                           &sargs, &spath, script_dir_opt, script_formats);
    }
#if V32CC_STAGE == 0
    if (dep_mode) {
        Vec objs;
        memset(&objs, 0, sizeof objs);
        for (i = 0; i < inputs.len; i++) {
            const char *in = inputs.data[i];
            size_t n = strlen(in);
            if (n > 5 && (!strcmp(in + n - 5, ".v32o") || !strcmp(in + n - 5, ".v32a")))
                vec_push(&objs, (void *)in);
        }
        write_deps(dep_file ? dep_file : replace_ext(output, "d"), dep_target ? dep_target : output, dep_mode == 2, &objs);
    }
#endif
    if (error_count) {
        if (strcmp(output, "-"))
            remove(output);
        fatal("code generation finished with errors");
    }
#endif /* WITH_LD */
    return 0;
}
#endif /* V32CC_STAGE != 4 */
