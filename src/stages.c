#define _POSIX_C_SOURCE 200809L
/* stages.c -- what the compiler's stages (docs/STAGES.md) share: which stage takes which option, and the driver
 * that runs them as separate processes (v32cpp | v32cc1, then v32ld).  Built into every program; only the driver
 * build (V32CC_STAGE=4, `make driver`) calls driver_main. */
#include "v32cc.h"

/* Which stages take an option (a bit mask), 0 for an unknown one. */
int option_stages(const char *a)
{
    static const struct { const char *s; int prefix; int mask; } t[] = {
        { "--help", 0, 7 }, { "--version", 0, 7 }, { "-v", 0, 7 }, { "--stats", 0, 7 }, { "-w", 0, 7 }, { "-W", 1, 7 },
        { "--warn-error", 1, 7 }, { "--list-warnings", 0, 7 }, { "--hosted", 0, 7 }, { "--hosted-libc=", 1, 7 }, { "-pthread", 0, 7 }, { "-lpthread", 0, 7 }, { "-lm", 0, 7 }, { "-lc", 0, 7 }, { "-lrt", 0, 7 }, { "-lcurses", 0, 7 }, { "-lncurses", 0, 7 }, { "--freestanding", 0, 7 },
        { "--null", 0, 7 }, { "--long-long=", 1, 7 }, { "--malloc=", 1, 7 }, { "--target-compat=", 1, 7 }, { "--standard", 0, 7 }, { "--asm-syntax=", 1, 7 },
        { "-o", 0, 7 }, { "-s", 0, 7 }, { "-S", 0, 7 }, { "-O", 1, 7 }, { "--debugmode", 0, 7 },
        { "-I", 1, S_CPP | S_CC1 }, { "-D", 1, S_CPP }, { "-U", 1, S_CPP }, { "-E", 0, S_CPP },
        { "-MD", 0, S_CPP | S_CC1 }, { "-MMD", 0, S_CPP | S_CC1 }, { "-MF", 0, S_CPP | S_CC1 }, { "-MT", 0, S_CPP | S_CC1 },
        { "--nostdinc", 0, S_CPP | S_CC1 },
        { "-c", 0, S_CC1 },
        { "-g", 0, S_CC1 | S_LD }, { "-b", 0, S_CC1 | S_LD }, { "-e", 1, S_CC1 | S_LD },
        { "--emit-hints", 0, S_CC1 | S_LD }, { "--no-emit-hints", 0, S_CC1 | S_LD },
        { "--yield-", 1, S_CC1 | S_LD }, { "--embed-paths=", 1, S_CC1 | S_LD },
        { "-k", 0, S_LD }, { "--data-base", 0, S_LD }, { "--keep-data", 0, S_LD }, { "--allow-undefined", 0, S_LD },
        { "--print-kept", 0, S_LD }, { "--rom-xml", 1, S_LD }, { "--build-script", 1, S_LD }, { "--no-build-scripts", 0, S_LD },
        { "--assembler=", 1, S_LD }, { "--pic-data", 0, S_LD }, { "--data-after-text", 0, S_LD }, { "--no-clear-globals", 0, S_LD }, { "--ffi-c-heap=", 1, S_LD }, { "--asm-objects", 0, S_LD }, { "--archive", 0, S_LD },
    };
    size_t i;
    for (i = 0; i < sizeof t / sizeof t[0]; i++)
        if (t[i].prefix ? !strncmp(a, t[i].s, strlen(t[i].s)) : !strcmp(a, t[i].s))
            return t[i].mask;
    return 0;
}


#if defined(__unix__) || defined(__APPLE__) || defined(__V32CC__)
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

static const char *stage_dir;           /* where v32cpp, v32cc1 and v32ld are, or NULL: search PATH */
static int verbose;
static Vec temp_files;

static void cleanup(void)
{
    int i;
    for (i = 0; i < temp_files.len; i++)
        remove(temp_files.data[i]);
    temp_files.len = 0;
}

static char *stage_path(const char *name)
{
    if (stage_dir) {
        char *p = xformat("%s/%s", stage_dir, name);
        if (access(p, X_OK) == 0)
            return p;
    }
    return xstrdup(name);
}

static void show(Vec *args)
{
    int i;
    if (!verbose)
        return;
    for (i = 0; i < args->len; i++)
        fprintf(stderr, "%s%s", i ? " " : "", (char *)args->data[i]);
    fputc('\n', stderr);
}

static int spawn(Vec *args, int in_fd, int out_fd, int other_fd)
{
    int pid;
    show(args);
    vec_push(args, NULL);
    args->len--;                        /* a NULL after the last argument for execvp, not counted */
    fflush(NULL);
    pid = (int)fork();
    if (pid < 0)
        fatal("cannot fork");
    if (pid == 0) {
        if (in_fd >= 0) { dup2(in_fd, 0); close(in_fd); }
        if (out_fd >= 0) { dup2(out_fd, 1); close(out_fd); }
        if (other_fd >= 0)
            close(other_fd);
        execvp(args->data[0], (char **)args->data);
        fprintf(stderr, "%s: cannot run %s\n", prog_name, (char *)args->data[0]);
        _exit(127);
    }
    return pid;
}

static int finish(int pid)
{
    int st = 0;
    if (waitpid(pid, &st, 0) < 0)
        return 1;
    if (WIFEXITED(st))
        return WEXITSTATUS(st);
    if (WIFSIGNALED(st))
        return 128 + WTERMSIG(st);
    return 1;
}

static int run_one(Vec *args)
{
    return finish(spawn(args, -1, -1, -1));
}

/* a | b: the exit code of the first stage that failed; a stage killed by SIGPIPE only because the next one stopped
 * reading is not the cause */
static int run_pipe(Vec *a, Vec *b)
{
    int fd[2], p1, p2, r1, r2;
    if (pipe(fd) < 0)
        fatal("cannot make a pipe");
    p1 = spawn(a, -1, fd[1], fd[0]);
    p2 = spawn(b, fd[0], -1, fd[1]);
    close(fd[0]);
    close(fd[1]);
    r1 = finish(p1);
    r2 = finish(p2);
    if (r1 == 128 + SIGPIPE && r2)
        r1 = 0;
    return r1 ? r1 : r2;
}

/* ---- dependency files: the rule each stage wrote, merged into one */

static void deps_collect(Vec *all, const char *path)
{
    char *d = read_file(path), *p;
    int seen_colon = 0;
    size_t dn;
    if (!d)
        return;
    dn = strlen(d) + 1;
    for (p = d; *p;) {
        char *s;
        while (*p == ' ' || *p == '\t' || *p == '\n' || (*p == '\\' && p[1] == '\n'))
            p += (*p == '\\') ? 2 : 1;
        if (!*p)
            break;
        s = p;
        while (*p && *p != '\n' && *p != ' ' && *p != '\t') {
            if (*p == '\\' && p[1] && p[1] != '\n')
                p++;                    /* an escaped space or # belongs to the name */
            else if (*p == ':' && !seen_colon && (p[1] == ' ' || p[1] == '\n' || !p[1])) {
                seen_colon = 1;
                p++;
                s = NULL;
                break;
            }
            p++;
        }
        if (s && seen_colon) {
            char *t = xstrndup(s, (int)(p - s));
            int k, dup = 0;
            for (k = 0; k < all->len; k++)
                if (!strcmp(all->data[k], t))
                    dup = 1;
            if (!dup)
                vec_push(all, t);
        }
    }
    xfree(d, dn);
}

static void deps_write(const char *path, const char *target, Vec *all)
{
    FILE *fp = fopen_out(path, "wb");
    int i, col;
    const char *c;
    if (!fp)
        fatal("cannot open dependency file \"%s\"", path);
    col = fprintf(fp, "%s:", target);
    for (i = 0; i < all->len; i++) {
        const char *d = all->data[i];
        if (col > 70) {
            fputs(" \\\n ", fp);
            col = 1;
        }
        fputc(' ', fp);
        col++;
        for (c = d; *c; c++, col++)
            fputc(*c, fp);
    }
    fputc('\n', fp);
    fclose(fp);
}

static int is_object_name(const char *n)
{
    size_t l = strlen(n);
    return l > 5 && (!strcmp(n + l - 5, ".v32o") || !strcmp(n + l - 5, ".v32a"));
}

static char *with_ext(const char *path, const char *ext)
{
    const char *dot = strrchr(path, '.'), *slash = strrchr(path, '/');
    int len = (int)strlen(path);
    if (dot && (!slash || dot > slash))
        len = (int)(dot - path);
    return xformat("%.*s.%s", len, path, ext);
}

static void driver_help(void)
{
    puts("USAGE: v32cc [options] file...");
    puts("  The driver: runs v32cpp | v32cc1 for every C source and v32ld for the program, as separate processes");
    puts("  (docs/STAGES.md).  The options are those of the all-in-one v32cc; each goes to the stage it belongs to.");
    puts("  -v              Print each stage's command line");
    puts("  -c, -E, -o <file>, --archive   Stop after compiling / preprocessing, name the output, pack objects");
    puts("  $V32CC_STAGE_DIR names the directory with v32cpp, v32cc1 and v32ld (default: this program's directory, then PATH).");
    puts("  The exit code is the first failing stage's.");
}

int driver_main(int argc, char **argv)
{
    Vec cpp, cc1, ld, inputs, deps;
    const char *output = NULL, *dep_file = NULL, *dep_target = NULL;
    int compile = 0, pp_only = 0, archive = 0, dep = 0, rom_xml = 0, no_scripts = 0;
    int i, rc = 0, nsrc = 0, ntemp = 0;
    const char *env;
    char *tmpdir, *slash;
    Vec objs;

    memset(&cpp, 0, sizeof cpp); memset(&cc1, 0, sizeof cc1); memset(&ld, 0, sizeof ld);
    memset(&inputs, 0, sizeof inputs); memset(&deps, 0, sizeof deps); memset(&objs, 0, sizeof objs);
    prog_name = "v32cc";
    env = getenv("V32CC_STAGE_DIR");
    if (env && *env) {
        stage_dir = env;
    } else if ((slash = strrchr(argv[0], '/')) != NULL) {
        stage_dir = xstrndup(argv[0], (int)(slash - argv[0]));
    }
    atexit(cleanup);

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        int mask;
        if (!strcmp(a, "--help")) { driver_help(); return 0; }
        if (!strcmp(a, "--version")) { printf("v32cc %s\nVircon32 C compiler (driver: v32cpp, v32cc1, v32ld)\n", V32CC_VERSION); return 0; }
        if (!strcmp(a, "-v")) { verbose = 1; continue; }
        if (!strcmp(a, "-c")) { compile = 1; continue; }
        if (!strcmp(a, "-E")) { pp_only = 1; continue; }
        if (!strcmp(a, "--archive")) { archive = 1; continue; }
        if (!strcmp(a, "-MD") || !strcmp(a, "-MMD")) { dep = a[2] == 'M' ? 2 : 1; continue; }
        if (!strcmp(a, "-o") || !strcmp(a, "-MF") || !strcmp(a, "-MT")) {
            if (i + 1 >= argc)
                fatal("missing argument after '%s'", a);
            if (a[1] == 'o') output = argv[++i];
            else if (a[2] == 'F') dep_file = argv[++i];
            else dep_target = argv[++i];
            continue;
        }
        if (!strncmp(a, "--build-script", 14) && strcmp(a, "--build-scripts=") && !strncmp(a, "--build-scripts", 15))
            fatal("%s is not supported by the staged driver: the scripts would name v32ld, not v32cc", a);
        if (!strcmp(a, "--no-build-scripts")) no_scripts = 1;
        if (a[0] == '-' && a[1]) {
            int takes = !strcmp(a, "-e") || !strcmp(a, "-k") || !strcmp(a, "-I") || !strcmp(a, "-D") || !strcmp(a, "-U") ||
                        !strcmp(a, "--null") || !strcmp(a, "--data-base") || !strcmp(a, "--rom-xml");
            mask = option_stages(a);
            if (!mask)
                fatal("unrecognized command line option '%s'", a);
            if (!strcmp(a, "--rom-xml")) rom_xml = 1;
            if (takes && i + 1 >= argc)
                fatal("missing argument after '%s'", a);
            if (mask & S_CPP) { vec_push(&cpp, (void *)a); if (takes) vec_push(&cpp, argv[i + 1]); }
            if (mask & S_CC1) { vec_push(&cc1, (void *)a); if (takes) vec_push(&cc1, argv[i + 1]); }
            if (mask & S_LD)  { vec_push(&ld, (void *)a);  if (takes) vec_push(&ld, argv[i + 1]); }
            if (takes)
                i++;
            continue;
        }
        vec_push(&inputs, (void *)a);
    }
    if (!inputs.len)
        fatal("no input file");
    if (pp_only)
        compile = 0;
    tmpdir = getenv("TMPDIR") && *getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";

    if (archive) {
        Vec a;
        memset(&a, 0, sizeof a);
        if (!output)
            fatal("--archive needs the archive name: -o lib.v32a");
        vec_push(&a, stage_path("v32ld"));
        for (i = 0; i < ld.len; i++) vec_push(&a, ld.data[i]);
        vec_push(&a, "--archive");
        vec_push(&a, "-o"); vec_push(&a, (void *)output);
        for (i = 0; i < inputs.len; i++) vec_push(&a, inputs.data[i]);
        return run_one(&a);
    }

    if (pp_only) {                      /* v32cpp -E does all the inputs itself */
        Vec a;
        memset(&a, 0, sizeof a);
        vec_push(&a, stage_path("v32cpp"));
        for (i = 0; i < cpp.len; i++) vec_push(&a, cpp.data[i]);
        if (dep) vec_push(&a, dep == 2 ? "-MMD" : "-MD");
        if (dep_file) { vec_push(&a, "-MF"); vec_push(&a, (void *)dep_file); }
        if (dep_target) { vec_push(&a, "-MT"); vec_push(&a, (void *)dep_target); }
        vec_push(&a, "-E");
        if (output) { vec_push(&a, "-o"); vec_push(&a, (void *)output); }
        for (i = 0; i < inputs.len; i++) vec_push(&a, inputs.data[i]);
        return run_one(&a);
    }

    for (i = 0; i < inputs.len; i++)
        if (!is_object_name(inputs.data[i]))
            nsrc++;
    if (compile && nsrc < inputs.len)
        fatal("\"%s\" is already compiled; -c takes C sources", (char *)inputs.data[0]);
    if (compile && nsrc > 1 && output)
        fatal("-o cannot be used with -c and several input files");
    if (!compile && !output) {
        if (!strcmp(inputs.data[0], "-"))
            fatal("-o is needed when the first input is standard input");
        output = with_ext(inputs.data[0], "asm");
    }
    if (dep && !dep_file && ((output && !strcmp(output, "-")) || !strcmp(inputs.data[0], "-")))
        fatal("-MD needs -MF when reading standard input or writing standard output");

    for (i = 0; i < inputs.len && !rc; i++) {
        const char *in = inputs.data[i];
        char *obj, *dtarget, *dfinal, *dcpp = NULL, *dcc1 = NULL;
        Vec a, b;
        int k;
        if (is_object_name(in)) {
            vec_push(&objs, (void *)in);
            continue;
        }
        if (compile) {
            obj = (char *)(output ? output : (!strcmp(in, "-") ? "-" : with_ext(in, "v32o")));
        } else {
            obj = xformat("%s/v32cc%d_%d.v32o", tmpdir, (int)getpid(), ntemp++);
            vec_push(&temp_files, obj);
        }
        vec_push(&objs, obj);
        dtarget = (char *)(dep_target ? dep_target : compile ? obj : output);
        dfinal = (char *)(dep_file ? dep_file : with_ext(compile ? obj : output, "d"));
        memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
        vec_push(&a, stage_path("v32cpp"));
        for (k = 0; k < cpp.len; k++) vec_push(&a, cpp.data[k]);
        if (dep) {
            dcpp = xformat("%s.cpp%d", dfinal, i);
            dcc1 = xformat("%s.cc1_%d", dfinal, i);
            vec_push(&temp_files, dcpp); vec_push(&temp_files, dcc1);
            vec_push(&a, dep == 2 ? "-MMD" : "-MD"); vec_push(&a, "-MF"); vec_push(&a, dcpp); vec_push(&a, "-MT"); vec_push(&a, dtarget);
        }
        vec_push(&a, "-E");
        vec_push(&a, (void *)in);
        vec_push(&b, stage_path("v32cc1"));
        for (k = 0; k < cc1.len; k++) vec_push(&b, cc1.data[k]);
        if (dep) {
            vec_push(&b, dep == 2 ? "-MMD" : "-MD"); vec_push(&b, "-MF"); vec_push(&b, dcc1); vec_push(&b, "-MT"); vec_push(&b, dtarget);
        }
        vec_push(&b, "-c"); vec_push(&b, "-"); vec_push(&b, "-o"); vec_push(&b, obj);
        rc = run_pipe(&a, &b);
        if (dep && !rc) {
            deps_collect(&deps, dcpp);
            deps_collect(&deps, dcc1);
            if (compile) {
                deps_write(dfinal, dtarget, &deps);
                memset(&deps, 0, sizeof deps);
            }
        }
        if (dep) { remove(dcpp); remove(dcc1); }
        if (rc && compile && output && strcmp(output, "-"))
            remove(output);
    }
    if (rc || compile)
        return rc;
    {
        Vec a;
        memset(&a, 0, sizeof a);
        vec_push(&a, stage_path("v32ld"));
        for (i = 0; i < ld.len; i++) vec_push(&a, ld.data[i]);
        if (rom_xml && !no_scripts)
            vec_push(&a, "--no-build-scripts");
        for (i = 0; i < objs.len; i++) vec_push(&a, objs.data[i]);
        vec_push(&a, "-o"); vec_push(&a, (void *)output);
        rc = run_one(&a);
    }
    if (dep && !rc) {
        /* the sources' files were collected per source; the objects and archives given on the command line follow */
        char *dfinal = (char *)(dep_file ? dep_file : with_ext(output, "d"));
        for (i = 0; i < inputs.len; i++)
            if (is_object_name(inputs.data[i])) {
                int k, dup = 0;
                for (k = 0; k < deps.len; k++)
                    if (!strcmp(deps.data[k], inputs.data[i]))
                        dup = 1;
                if (!dup)
                    vec_push(&deps, inputs.data[i]);
            }
        deps_write(dfinal, dep_target ? dep_target : output, &deps);
    }
    return rc;
}
#else
int driver_main(int argc, char **argv)
{
    (void)argc; (void)argv;
    fatal("the staged driver needs fork and pipe (a POSIX host, or the console's POSIX layer)");
    return 1;
}
#endif
