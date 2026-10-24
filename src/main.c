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
    puts("  Inputs are C sources, .v32o objects and .v32a archives (see docs/OBJECT-FORMAT.md).");
    puts("Options:");
    puts("  --help          Displays this information");
    puts("  --version       Displays compiler version");
    puts("  -o <file>       Output file, default name is the first input with extension .asm");
    puts("  -c              Compile each C source to an object file (.v32o) without linking");
    puts("  --archive       Pack the .v32o inputs into an archive (.v32a, name given with -o)");
    puts("  -b              Compiles the program as a BIOS (needs error_handler())");
    puts("  -v              Displays additional information (verbose)");
    puts("  -g              Outputs an additional file with debug info");
    puts("  -w              Inhibit all warnings");
    puts("  -Werror         Treat warnings as errors (same as --warn-error)");
    puts("  --warn-error[=list]  Make warnings errors: all of them, or the listed kinds (comma separated; -kind removes one:");
    puts("                  --warn-error=all,-long-long); -Werror=kind is the same for one kind");
    puts("  -Wkind, -Wno-kind  Switch one warning kind on or off;  --list-warnings shows the kinds");
    puts("  -I <dir>        Add a directory to the include search path");
    puts("  -D name[=val]   Define a macro");
    puts("  -U name         Undefine a macro");
    puts("  -e <function>   Entry function (default: main)");
    puts("  -k <name>       Keep a definition even if nothing refers to it");
    puts("  --standard      Write only what the stock `assemble` accepts (same as --asm-syntax=standard)");
    puts("  --asm-syntax=<enhanced|standard>  Assembly dialect; default enhanced (needs v32as)");
    puts("  --rom-xml <file>  Write a packrom definition (#texture / #sound files, <output>.vbin as the binary)");
    puts("  --yield-points[=N]  Scheduler checks (if the cycle counter passed the deadline, call yield) at function entry, loop");
    puts("                  iterations and backward-goto targets, every Nth time with =N; skipped in no_yield functions and asm;");
    puts("                  --yield-fn=NAME (default yield) and --yield-deadline=NAME (default v32_yield_deadline) name the symbols");
    puts("  --hosted        ISO C library: its headers come before the stock Vircon32 ones, libc.v32a is linked");
    puts("  --freestanding  Neither the stock Vircon32 headers nor the ISO C library");
    puts("  --nostdinc      Do not search the compiler's include directory");
    puts("  --null <value>  Value of NULL and of the constant 0 as a pointer; a pointer is true when it differs from it (default -1, as in the stock compiler)");
    puts("  --keep-data     Keep all global variables even when unreferenced");
    puts("  --data-base <n> First RAM address used for globals (default 1: address 0 stays null)");
    puts("  --allow-undefined  Do not fail on references to undefined symbols");
    puts("Several input files are compiled and linked into one program.");
    puts("These are accepted for compatibility but have no effect:");
    puts("  -s -O1 -O2 -O3 -Wall --debugmode");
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

/* Archive members are linked only when they define something that is used and
 * not defined yet; pulling one in can make further members necessary. */
static int defines_symbol(Obj *o)
{
    if (o->is_static || !o->name[0] || o->is_string)
        return 0;
    return o->is_function ? o->body != NULL : o->is_definition;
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
            Program *m = archives->data[i];
            Obj *o;
            int take = 0;
            if (taken.data[i])
                continue;
            for (o = m->globals; o && !take; o = o->next)
                if (defines_symbol(o) && map_get(&wanted, o->name) && !map_get(&defined, o->name))
                    take = 1;
            if (!take)
                continue;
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
static void write_rom_xml(const char *xml_path, const char *output)
{
    FILE *fp = fopen(xml_path, "w");
    char *vbin = replace_ext(output, "vbin");
    {
        /* packrom reads paths relative to the definition: a binary next to it is named without its directory */
        const char *vs = strrchr(vbin, '/'), *xs = strrchr(xml_path, '/');
        size_t vd = vs ? (size_t)(vs - vbin) : 0, xd = xs ? (size_t)(xs - xml_path) : 0;
        if (vd == xd && !strncmp(vbin, xml_path, vd))
            vbin = xstrdup(vs ? vs + 1 : vbin);
    }
    const char *base = strrchr(output, '/');
    char *title = replace_ext(base ? base + 1 : output, "");
    int i;
    if (!fp)
        fatal("cannot open output file \"%s\"", xml_path);
    title[strlen(title) - 1] = 0;           /* replace_ext(.., "") leaves the dot */
    if (rom_title)
        title = rom_title;
    if (strlen(title) > 63)
        title[63] = 0;
    fprintf(fp, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"no\" ?>\n<rom-definition version=\"1.0\">\n");
    fprintf(fp, "    <rom type=\"%s\" title=\"%s\" version=\"%s\" />\n", opt_bios ? "bios" : "cartridge", title, rom_version ? rom_version : "1.0");
    fprintf(fp, "    <binary path=\"%s\" />\n    <textures>\n", vbin);
    for (i = 0; i < rom_textures.len; i++)
        fprintf(fp, "        <texture path=\"%s\" />\n", (char *)rom_textures.data[i]);
    fprintf(fp, "    </textures>\n    <sounds>\n");
    for (i = 0; i < rom_sounds.len; i++)
        fprintf(fp, "        <sound path=\"%s\" />\n", (char *)rom_sounds.data[i]);
    fprintf(fp, "    </sounds>\n</rom-definition>\n");
    fclose(fp);
}

int main(int argc, char **argv)
{
    Vec inputs, defines, includes;
    const char *output = NULL;
    int nostdinc = 0, i;
    int compile_only = 0, make_archive = 0;
    const char *rom_xml = NULL;
    int null_given = 0;
    Vec archives;                       /* Program* members not yet pulled in */
    Vec progs;
    Image *img;
    FILE *fp;
    char *dir;

    memset(&inputs, 0, sizeof inputs);
    memset(&defines, 0, sizeof defines);
    memset(&includes, 0, sizeof includes);
    memset(&progs, 0, sizeof progs);
    memset(&archives, 0, sizeof archives);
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
        if (!strcmp(a, "-Werror") || !strcmp(a, "--warn-error")) { warn_error_list("all"); continue; }
        if (!strncmp(a, "--warn-error=", 13)) { warn_error_list(a + 13); continue; }
        if (!strcmp(a, "--list-warnings")) { puts("Warning kinds (-Wkind, -Wno-kind, --warn-error=kind):"); list_warnings(); return 0; }
        if (!strcmp(a, "-b")) { opt_bios = 1; continue; }
        if (!strcmp(a, "-g")) { opt_debug_info = 1; continue; }
        if (!strcmp(a, "--standard") || !strcmp(a, "--asm-syntax=standard")) { opt_asm_standard = 1; continue; }
        if (!strcmp(a, "--asm-syntax=enhanced")) { opt_asm_standard = 0; continue; }
        if (!strcmp(a, "--freestanding")) { opt_freestanding = 1; continue; }
        if (!strcmp(a, "--hosted")) { opt_hosted = 1; continue; }
        if (!strcmp(a, "--yield-points")) { opt_yield_points = 1; continue; }
        if (!strncmp(a, "--yield-points=", 15)) {
            opt_yield_points = atoi(a + 15);
            if (opt_yield_points < 1)
                fatal("--yield-points needs a count of 1 or more");
            continue;
        }
        if (!strncmp(a, "--yield-fn=", 11)) { opt_yield_fn = a + 11; continue; }
        if (!strncmp(a, "--yield-deadline=", 17)) { opt_yield_deadline = a + 17; continue; }
        if (!strcmp(a, "--nostdinc")) { nostdinc = 1; continue; }
        if (!strcmp(a, "--rom-xml") && i + 1 < argc) { rom_xml = argv[++i]; continue; }
        if (!strcmp(a, "--keep-data")) { opt_keep_data = 1; continue; }
        if (!strcmp(a, "--allow-undefined")) { opt_allow_undefined = 1; continue; }
        if (!strcmp(a, "-c")) { compile_only = 1; continue; }
        if (!strcmp(a, "--archive")) { make_archive = 1; continue; }
        if (!strcmp(a, "-s") || !strcmp(a, "-S") || !strcmp(a, "-O0") || !strcmp(a, "-O1") ||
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
            else if (!strcmp(a, "--null")) { opt_null_value = (int)strtol(argv[i], NULL, 0); null_given = 1; }
            else opt_data_base = strtol(argv[i], NULL, 0);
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
        fp = fopen(output, "w");
        if (!fp)
            fatal("cannot open output file \"%s\"", output);
        write_archive(&names, &datas, fp);
        fclose(fp);
        return 0;
    }
    if (compile_only && inputs.len > 1 && output)
        fatal("-o cannot be used with -c and several input files");
    if (!output && !compile_only)
        output = replace_ext(inputs.data[0], "asm");

    dir = exe_dir(argv[0]);
    if (opt_hosted && !compile_only) {
        /* the ISO convention is NULL == 0; the library is the archive built for this assembly syntax, and returning
         * from main is exit() through the library's v32_main_exit */
        char *lib = NULL;
        const char *name = opt_asm_standard ? "libc-std.v32a" : "libc.v32a";
        char *cand[3];
        int c;
        if (!null_given)
            opt_null_value = 0;
        cand[0] = xformat("%s/lib/%s", dir, name);
        cand[1] = xformat("%s/../lib/%s", dir, name);
        cand[2] = NULL;
#ifdef V32CC_LIBDIR
        cand[2] = xformat("%s/%s", V32CC_LIBDIR, name);   /* installed apart from the binary */
#endif
        for (c = 0; c < 3 && !lib; c++) {
            if (!cand[c])
                continue;
            FILE *t = fopen(cand[c], "r");
            if (t) {
                fclose(t);
                lib = cand[c];
            }
        }
        if (!lib)
            fatal("--hosted needs %s next to the compiler (run `make -C src libc`)", name);
        vec_push(&inputs, lib);
        vec_push(&opt_keep, "v32_main_exit");
    } else if (opt_hosted && !null_given) {
        opt_null_value = 0;
    }
    for (i = 0; i < includes.len; i++)
        cpp_add_include_path(includes.data[i], 0);
    if (!nostdinc) {
        cpp_add_include_path(xformat("%s/include", dir), 1);
        cpp_add_include_path(xformat("%s/../include", dir), 1);
#ifdef V32CC_INCDIR
        cpp_add_include_path(V32CC_INCDIR, 1);
#endif
        if (opt_hosted) {
            cpp_add_include_path(xformat("%s/include/hosted", dir), 1);
            cpp_add_include_path(xformat("%s/../include/hosted", dir), 1);
#ifdef V32CC_INCDIR
            cpp_add_include_path(V32CC_INCDIR "/hosted", 1);
#endif
        }
        if (!opt_freestanding) {
            /* the headers of the stock Vircon32 tools, as `compile` has them */
            cpp_add_include_path(xformat("%s/include/vircon32", dir), 1);
            cpp_add_include_path(xformat("%s/../include/vircon32", dir), 1);
#ifdef V32CC_INCDIR
            cpp_add_include_path(V32CC_INCDIR "/vircon32", 1);
#endif
        }
    }

    parse_init();
    for (i = 0; i < inputs.len; i++) {
        const char *path = inputs.data[i];
        Token *tok;
        int j;
        {
            /* objects and archives are read, not compiled */
            char *d = read_file(path);
            if (d && (objfile_is_object(d) || objfile_is_archive(d))) {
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
                    free(d);
                    for (m = 0; m < mn.len; m++)
                        vec_push(&archives, read_object(md.data[m], xformat("%s(%s)", path, (char *)mn.data[m])));
                }
                continue;
            }
            free(d);                    /* a C source: the tokenizer reads it again */
        }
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
        {
            Program *prog = parse_program(tok, i);
            if (error_count)
                fatal("parser finished with errors");
            if (compile_only) {
                const char *oname = output ? output : replace_ext(path, "v32o");
                fp = fopen(oname, "w");
                if (!fp)
                    fatal("cannot open output file \"%s\"", oname);
                write_object(prog, fp);
                if (ferror(fp) || fclose(fp))
                    fatal("error writing \"%s\"", oname);
                if (error_count) {
                    remove(oname);
                    fatal("code generation finished with errors");
                }
            } else {
                vec_push(&progs, prog);
            }
        }
    }
    if (compile_only)
        return 0;
    pull_archive_members(&progs, &archives);

    img = link_programs(&progs);
    if (error_count)
        fatal("linker finished with errors");

    fp = fopen(output, "w");
    if (!fp)
        fatal("cannot open output file \"%s\"", output);
    gen_image(img, fp, output);
    if (ferror(fp) || fclose(fp))
        fatal("error writing \"%s\"", output);
    if (rom_xml)
        write_rom_xml(rom_xml, output);
    if (error_count) {
        remove(output);
        fatal("code generation finished with errors");
    }
    return 0;
}
