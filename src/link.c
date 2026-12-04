#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE 1               /* realpath: XSI, hidden by a bare _POSIX_C_SOURCE under -std=c99 on glibc */
/* link.c -- whole-program linking inside the compiler.
 *
 * Every translation unit is parsed into its own list of objects.  Linking
 *   - picks one canonical definition for each external name (header-defined
 *     objects that show up in several units are linked once),
 *   - removes everything not reachable from the entry point,
 *   - gives every live object its assembler label, and every RAM object its
 *     address.
 */
#include "v32cc.h"

const char *opt_entry = "main";
Vec rom_textures, rom_sounds;
Vec rom_texture_src, rom_sound_src;
char *rom_title, *rom_version;

/* #title / #version, from a source (tok) or an object (where): the last one wins, as it always did in a whole-program
 * build; a different one is a warning, there and at a link alike (the same text in several units, e.g. from a shared
 * header, is fine). */
void set_rom_hint(int is_title, const char *val, Token *tok, const char *where)
{
    char **slot = is_title ? &rom_title : &rom_version;
    if (!is_title && *val && !strchr(val, '.') && !(*slot && !strcmp(*slot, val)))
        warn_kind(tok, "rom-hint", "%s#version \"%s\" has no '.': packrom wants major.minor (\"%s.0\", for example)",
                  where ? xformat("%s: ", where) : "", val, val);
    if (*slot && strcmp(*slot, val)) {
        if (where)
            warn_kind(tok, "rom-hint", "%s: #%s \"%s\" replaces the earlier \"%s\"", where,
                      is_title ? "title" : "version", val, *slot);
        else
            warn_kind(tok, "rom-hint", "#%s \"%s\" replaces the earlier \"%s\"", is_title ? "title" : "version", val,
                      *slot);
    }
    {
        Arena *sv = perm_enter();
        *slot = xstrdup(val);
        perm_leave(sv);
    }
}
int opt_allow_undefined;
int opt_bios;
Vec opt_keep;
int opt_keep_data;
int opt_rom_xml_ext;
int opt_pic_data;
int opt_data_after_text;
long opt_ffi_c_heap = -1;
int opt_asm_objects;           /* --asm-objects: global/extern lines, for v32as -C and v32ld */
Vec asm_externs;               /* function labels the program calls but does not define (with --asm-objects) */

static Map defs;                /* external name -> canonical definition */
static Map str_defs;            /* string contents -> canonical literal */
static Map reported;
static Map *unit_maps;          /* per unit: key -> unit-local object (statics, strings, anonymous) */
static int n_units;
static Obj *data_end;           /* the built-in __v32_data_end (VH-2), or NULL when the program defines the name */

Obj *obj_canon(Obj *o)
{
    return o->def ? o->def : o;
}

static int is_strong(Obj *o)
{
    if (o->is_function)
        return o->is_definition && o->body != NULL;
    return o->is_definition && !o->is_tentative;
}

/* The part of a header's name below the include directory (VC-11): "vircon32/video.h", "hosted/stdio.h".  The library is
 * built against the source tree's headers (<tree>/inc/...) and a program against the installed copy
 * (<prefix>/.../include/v32cc/...): the same text in two files, so no path comparison can make them equal. */
static const char *header_key(const char *path)
{
    const char *p, *key = NULL;
    for (p = path; *p; p++) {
        if (!strncmp(p, "/include/v32cc/", 15))
            key = p + 15;
        else if (!strncmp(p, "/inc/", 5))
            key = p + 5;
    }
    return key;
}

/* The same header, whichever way it was reached (VC-10): two objects built through a symlinked include directory and the
 * directory itself name it differently, but it is one file.  Equal spellings are the common case and cost nothing.
 * Failing that, two copies of the include directory (the source tree's and the installed one) are told apart by the name
 * below it (VC-11); the caller also requires the same function name and line. */
static int same_source(const char *a, const char *b)
{
    const char *ka, *kb;
    if (!strcmp(a, b))
        return 1;
#ifdef V32CC_HAVE_REALPATH
    {
        char ra[4096], rb[4096];
        if (realpath(a, ra) && realpath(b, rb) && !strcmp(ra, rb))
            return 1;
    }
#endif
    ka = header_key(a);
    kb = header_key(b);
    return ka && kb && !strcmp(ka, kb);
}

static void register_def(Obj *o)
{
    Obj *old = map_get(&defs, o->name);
    if (!old) {
        map_put(&defs, o->name, o);
        return;
    }
    if (is_strong(old) && is_strong(o)) {
        /* the same header included from several files: link it once */
        if (old->is_header && o->is_header && old->src_file && o->src_file &&
            same_source(old->src_file, o->src_file) && old->line == o->line)
            return;
        error_obj(o, "duplicate definition of '%s' (first defined in %s:%d)", o->name,
                  old->src_file ? old->src_file : "?", old->line);
        return;
    }
    if (is_strong(o) && !is_strong(old)) {
        map_put(&defs, o->name, o);
        return;
    }
    /* both tentative (or one weak, one strong already kept): keep the larger */
    if (!is_strong(old) && !is_strong(o) && o->ty->size > old->ty->size)
        map_put(&defs, o->name, o);
}

static char *sanitize(const char *s)
{
    char *r = xstrdup(s);
    char *p;
    for (p = r; *p; p++)
        if (!((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '_'))
            *p = '_';
    return r;
}

static void mark_live(Obj *o, Vec *work)
{
    if (!o || o->live)
        return;
    o->live = 1;
    vec_push(work, o);
}

static Obj *resolve_ref(Obj *r)
{
    Obj *c = obj_canon(r);
    if (c->is_function ? (c->body == NULL) : !c->is_definition) {
        /* not defined in its own unit: look for the external definition */
        Obj *d = (!c->is_static && c->name[0]) ? map_get(&defs, c->name) : NULL;
        if (d)
            return d;
        return NULL;
    }
    return c;
}

static void report_undefined(Obj *r, Obj *from)
{
    if (opt_allow_undefined || map_get(&reported, r->name))
        return;
    map_put(&reported, r->name, (void *)1);
    if (r->tok)
        error_tok(r->tok, "undefined reference to '%s'", r->name);
    else if (from)
        error_obj(from, "undefined reference to '%s' (in '%s')", r->name, from->name);
    else
        fatal("undefined reference to '%s'", r->name);
}

/* --yield-points=loops: a function keeps its entry check only if it can be part of a call cycle (it is in a strongly
 * connected component with a call edge back to itself) or calls through a pointer; every loop and backward goto of the
 * program has its check anyway, so between two checks execution is bounded along any acyclic call chain.  Any
 * reference to a function counts as an edge (a taken address included); a cycle through an indirect call always
 * contains the function that makes that call, which keeps its check. */
static Vec scc_stack;
static int scc_counter;

static void scc_visit(Obj *f)
{
    int k;
    f->scc_idx = f->scc_low = ++scc_counter;
    vec_push(&scc_stack, f);
    f->scc_on = 1;
    for (k = 0; k < f->refs.len; k++) {
        Obj *r = obj_canon(f->refs.data[k]);
        if (!r->is_function || !r->body || !r->live)
            continue;
        if (!r->scc_idx) {
            scc_visit(r);
            if (r->scc_low < f->scc_low)
                f->scc_low = r->scc_low;
        } else if (r->scc_on && r->scc_idx < f->scc_low) {
            f->scc_low = r->scc_idx;
        }
    }
    if (f->scc_low == f->scc_idx) {
        Obj *m;
        int n = 0, i, start = scc_stack.len;
        do {
            m = scc_stack.data[--start];
            m->scc_on = 0;
            n++;
        } while (m != f);
        for (i = start; i < scc_stack.len; i++) {
            Obj *x = scc_stack.data[i];
            int selfref = 0;
            for (k = 0; k < x->refs.len; k++)
                if (obj_canon(x->refs.data[k]) == x)
                    selfref = 1;
            if (n > 1 || selfref)
                x->yield_entry = 1;
        }
        scc_stack.len = start;
    }
}

void link_decide_yield_entries(Image *img)
{
    int i;
    if (!opt_yield_loops)
        return;
    scc_stack.len = 0;
    scc_counter = 0;
    for (i = 0; i < img->funcs.len; i++) {
        Obj *f = img->funcs.data[i];
        f->scc_idx = f->scc_low = f->scc_on = 0;
        f->yield_entry = 0;
    }
    for (i = 0; i < img->funcs.len; i++) {
        Obj *f = img->funcs.data[i];
        if (!f->scc_idx && f->body)
            scc_visit(f);
    }
    for (i = 0; i < img->funcs.len; i++) {
        Obj *f = img->funcs.data[i];
        if (f->makes_indirect_call)
            f->yield_entry = 1;
        /* a function compiled earlier (from an object) has its text already: nothing to decide */
        f->yield_decided = (f->asm_text || f->asm_packed) ? 0 : 1;
    }
}

Image *link_programs(Vec *programs)
{
    Image *img = xalloc(sizeof(Image));
    Vec work;
    int pi, i;
    long addr = opt_data_base;
    int string_labels = 0;
    int string_ok = 0;
    (void)string_ok;
    memset(&work, 0, sizeof work);

    /* ---- pass 1: file numbers, canonical definitions */
    n_units = programs->len;
    unit_maps = xalloc(sizeof(Map) * (size_t)(n_units ? n_units : 1));
    for (pi = 0; pi < programs->len; pi++) {
        Program *p = programs->data[pi];
        Obj *o;
        for (o = p->globals; o; o = o->next) {
            o->file_no = pi;
            if (o->is_string || o->is_static || !o->name[0])
                map_put(&unit_maps[pi], o->is_string ? o->skey : o->name, o);
            if (o->is_string) {
                Buf key;
                char *k;
                Obj *c;
                memset(&key, 0, sizeof key);
                for (i = 0; i < o->slen; i++)
                    buf_printf(&key, "%d,", o->sdata[i]);
                k = buf_take(&key);
                c = map_get(&str_defs, k);
                if (c)
                    o->def = c;
                else
                    map_put(&str_defs, k, o);
                continue;
            }
            if (o->is_static || !o->name[0])
                continue;
            if (o->is_definition)
                register_def(o);
        }
    }
    /* VH-2: __v32_data_end, the first RAM word after all the program's globals (archive members' included), when the
     * program does not define the name itself.  It takes no RAM; its address is fixed in pass 3. */
    data_end = NULL;
    if (!map_get(&defs, "__v32_data_end")) {
        data_end = xalloc(sizeof(Obj));
        data_end->name = "__v32_data_end";
        data_end->ty = array_of(ty_int, 0);
        data_end->is_definition = 1;
        data_end->file_no = -1;
        map_put(&defs, data_end->name, data_end);
    }
    /* external declarations resolve to the canonical definition */
    for (pi = 0; pi < programs->len; pi++) {
        Program *p = programs->data[pi];
        Obj *o;
        for (o = p->globals; o; o = o->next) {
            if (o->is_string || o->is_static || !o->name[0])
                continue;
            o->def = map_get(&defs, o->name);
            if (o->def == o)
                o->def = NULL;
        }
    }

    /* ---- pass 2: reachability */
    img->entry = map_get(&defs, opt_entry);
    if (!img->entry) {
        fatal("undefined reference to entry function '%s'", opt_entry);
    }
    mark_live(img->entry, &work);
    /* hooks of the start-up code: main's parameters come from v32_main_args, and its value goes to v32_main_exit */
    if (img->entry->main_args) {
        Obj *h = map_get(&defs, "v32_main_args");
        if (h && h->is_function && h->body)
            mark_live(h, &work);
        h = map_get(&defs, "v32_main_envp");        /* main(argc, argv, envp): where envp comes from */
        if (h && h->is_function && h->body)
            mark_live(h, &work);
    }
    img->start_hook = map_get(&defs, "v32_startup");
    if (img->start_hook && !(img->start_hook->is_function && img->start_hook->body))
        img->start_hook = NULL;
    mark_live(img->start_hook, &work);
    img->exit_hook = map_get(&defs, "v32_main_exit");
    if (img->exit_hook && !(img->exit_hook->is_function && img->exit_hook->body))
        img->exit_hook = NULL;
    mark_live(img->exit_hook, &work);
    /* stock dialect: each unit's run-time global initializers (parse_decl.c), called in link order before main */
    for (pi = 0; pi < programs->len; pi++) {
        Program *p = programs->data[pi];
        Obj *o;
        for (o = p->globals; o; o = o->next)
            if (o->is_function && o->is_static && o->is_definition && o->name && !strcmp(o->name, "__v32_dyninit")) {
                vec_push(&img->dyn_inits, o);
                mark_live(o, &work);
            }
    }
    if (opt_bios) {
        img->error_handler = map_get(&defs, "error_handler");
        if (!img->error_handler)
            fatal("a BIOS program needs a function named 'error_handler'");
        mark_live(img->error_handler, &work);
    }
    for (i = 0; i < opt_keep.len; i++) {
        const char *pat = opt_keep.data[i];
        size_t pn = strlen(pat);
        if (pn && pat[pn - 1] == '*') {
            int found = 0;
            for (pi = 0; pi < programs->len; pi++) {
                Program *p = programs->data[pi];
                Obj *o;
                for (o = p->globals; o; o = o->next)
                    if (!o->is_string && !o->is_static && o->name[0] && !strncmp(o->name, pat, pn - 1) &&
                        (!o->def || o->def == o) && (o->is_function ? o->body != NULL : o->is_definition)) {
                        mark_live(o, &work);
                        found++;
                    }
            }
            if (!found)
                fatal("cannot keep '%s': no definition starts with that prefix", pat);
            continue;
        }
        {
            Obj *k = map_get(&defs, (char *)pat);
            if (!k)
                fatal("cannot keep '%s': no such definition", pat);
            mark_live(k, &work);
        }
    }
    if (opt_asm_objects) {
        /* the assembly modules may call any C function and read any constant table: keep all of them */
        for (pi = 0; pi < programs->len; pi++) {
            Program *p = programs->data[pi];
            Obj *o;
            for (o = p->globals; o; o = o->next)
                if (!o->is_string && !o->is_static && o->name[0] && (!o->def || o->def == o) &&
                    (o->is_function ? o->body != NULL : (o->is_definition && (o->is_const_data || o->is_embedded))))
                    mark_live(o, &work);
        }
    }
    if (opt_keep_data) {
        for (pi = 0; pi < programs->len; pi++) {
            Program *p = programs->data[pi];
            Obj *o;
            for (o = p->globals; o; o = o->next)
                if (!o->is_function && !o->is_string && !o->is_static && o->is_definition && o->name[0] &&
                    (!o->def || o->def == o))
                    mark_live(o, &work);
        }
    }
    /* __attribute__((used)) keeps a definition, static or not */
    for (pi = 0; pi < programs->len; pi++) {
        Program *p = programs->data[pi];
        Obj *o;
        for (o = p->globals; o; o = o->next)
            if (o->is_used && o->is_definition && !o->is_string && (!o->def || o->def == o))
                mark_live(o, &work);
    }
    while (work.len) {
        Obj *o = work.data[--work.len];
        for (i = 0; i < o->refs.len; i++) {
            Obj *r = o->refs.data[i];
            Obj *c;
            if (r->is_string)
                c = obj_canon(r);
            else
                c = resolve_ref(r);
            if (!c) {
                report_undefined(obj_canon(r), o);
                continue;
            }
            /* make the reference point at the definition from now on */
            if (c != r && !r->is_string)
                r->def = c;
            mark_live(c, &work);
        }
    }

    /* ---- pass 3: labels, addresses, output order */
    for (pi = 0; pi < programs->len; pi++) {
        Program *p = programs->data[pi];
        Obj *o;
        for (o = p->globals; o; o = o->next) {
            char *nm;
            if (!o->live)
                continue;
            if (o->def && o->def != o)
                continue;               /* not canonical */
            if (o->is_string) {
                o->label = xformat("__literal_string_%d", string_labels++);
                vec_push(&img->rom, o);
                continue;
            }
            nm = sanitize(o->name);
            if (o->is_function) {
                o->label = o->is_static ? xformat("__function_%s_s%d", nm, o->file_no)
                                        : xformat("__function_%s", nm);
                vec_push(&img->funcs, o);
                continue;
            }
            if (o->is_embedded) {
                o->label = o->is_static ? xformat("__embedded_%s_s%d", nm, o->file_no)
                                        : xformat("__embedded_%s", nm);
                vec_push(&img->rom, o);
                continue;
            }
            if (o->is_const_data && o->init) {
                o->label = o->is_static ? xformat("__const_%s_s%d", nm, o->file_no)
                                        : xformat("__const_%s", nm);
                vec_push(&img->rom, o);
                continue;
            }
            o->label = o->is_static ? xformat("global_%s_s%d", nm, o->file_no) : xformat("global_%s", nm);
            if (o->has_fixed_addr) {
                /* a variable at a fixed address takes no RAM of the program's own */
                o->addr = o->fixed_addr;
                o->placed = 1;
                vec_push(&img->ram, o);
                continue;
            }
            o->addr = addr;
            o->placed = 1;
            addr += o->ty->size > 0 ? o->ty->size : 1;
            vec_push(&img->ram, o);
        }
    }
    img->ram_end = addr;
    if (data_end && data_end->live) {
        data_end->label = "global___v32_data_end";
        data_end->addr = addr;
        data_end->placed = 1;
        vec_push(&img->ram, data_end);
    }
    link_decide_yield_entries(img);
    return img;
}

/* ------------------------------------------------------------- relocation */

Obj *link_def(const char *name)
{
    return map_get(&defs, name);
}

Obj *link_lookup(int unit, const char *key)
{
    if (key[0] == '~') {
        Obj *o = map_get(&unit_maps[unit], key + 1);
        return o ? obj_canon(o) : NULL;
    }
    return map_get(&defs, key);
}

/* Replaces the markers that gen.c leaves in the code of fn (see there). */
char *relocate_text(Obj *fn, const char *text)
{
    Buf b;
    const char *p;
    if (opt_asm_standard && fn->enhanced_asm)
        error_obj(fn, "'%s' was compiled with the enhanced assembler syntax; recompile it with --standard", fn->name);
    memset(&b, 0, sizeof b);
    for (p = text; *p; p++) {
        const char *end;
        char kind, *body, *plus;
        long off = 0;
        Obj *o;
        if (!opt_debug_info && p[0] == ';' && p[1] == '@' && (p == text || p[-1] == '\n') &&
            (!strncmp(p + 2, "src ", 4) || !strncmp(p + 2, "var ", 4) || !strncmp(p + 2, "scope ", 6))) {
            /* debug lines recorded by `-c -g` are only wanted when linking with -g */
            while (p[1] && p[1] != '\n')
                p++;
            if (p[1])
                p++;
            continue;
        }
        if (*p != '\x01') {
            buf_putc(&b, *p);
            continue;
        }
        end = strchr(p, '\x02');
        if (!end)
            fatal("internal error: unterminated relocation marker in '%s'", fn->name);
        kind = p[1];
        if (kind == 'H') {
            /* the v32_main_args call of main's prologue: nothing when the program has no such function */
            Obj *h = map_get(&defs, "v32_main_args");
            int argc_off = atoi(p + 2), argv_off = 0, envp_off = 0;
            const char *comma = strchr(p + 2, ',');
            if (comma) {
                const char *comma2;
                argv_off = atoi(comma + 1);
                comma2 = strchr(comma + 1, ',');
                if (comma2)
                    envp_off = atoi(comma2 + 1);
            }
            if (h && h->is_function && h->body && h->label)
                buf_printf(&b,
                           "  lea R0, [BP%+d]\n  mov [SP], R0\n  mov R0, [BP%+d]\n  mov [SP+1], R0\n"
                           "  call %s\n  mov [BP%+d], R0\n",
                           argc_off, argv_off, h->label, argv_off);
            if (envp_off) {
                Obj *he = map_get(&defs, "v32_main_envp");
                if (he && he->is_function && he->body && he->label)
                    buf_printf(&b, "  call %s\n  mov [BP%+d], R0\n", he->label, envp_off);
            }
            p = end;
            continue;
        }
        if (kind == 'U') {
            if (fn->file_no)
                buf_printf(&b, "_u%d", fn->file_no);
            p = end;
            continue;
        }
        body = xstrndup(p + 2, (int)(end - p - 2));
        plus = strrchr(body, '+');
        if (plus) {
            off = strtol(plus + 1, NULL, 10);
            *plus = 0;
        }
        o = link_lookup(fn->file_no, body);
        if (!o || (o->is_function ? o->body == NULL : !o->is_definition)) {
            /* undefined: reported while marking, or allowed by --allow-undefined */
            const char *nm = body[0] == '~' ? body + 1 : body;
            if (opt_allow_undefined) {
                if (kind == 'F') {
                    buf_printf(&b, "__function_%s", sanitize(nm));
                    if (opt_asm_objects) {
                        static Map seen;
                        Arena *sv = perm_enter();       /* kept: gen_image may be running in a scratch arena */
                        char *lbl = xformat("__function_%s", sanitize(nm));
                        if (!map_get(&seen, lbl)) {
                            map_put(&seen, lbl, (void *)1);
                            vec_push(&asm_externs, lbl);
                        }
                        perm_leave(sv);
                    }
                }
                else
                    buf_puts(&b, "0");
            } else {
                Obj dummy;
                memset(&dummy, 0, sizeof dummy);
                dummy.name = (char *)nm;
                report_undefined(&dummy, fn);
            }
            p = end;
            continue;
        }
        if (kind == 'F' && !o->is_function)
            error_obj(fn, "'%s' is used as a function in '%s' but is defined as data", o->name, fn->name);
        else if (kind == 'R' && !obj_in_rom(o))
            error_obj(fn,
                      "'%s' is declared const in '%s' but defined as writable data (declare it the same way everywhere)",
                      o->name, fn->name);
        else if (kind == 'M' && (o->is_function || (obj_in_rom(o) && !fn->enhanced_asm)))
            error_obj(fn,
                      "'%s' is read-only data but '%s' treats it as writable (declare it const there too)",
                      o->name, fn->name);
        if (!o->label)
            fatal("internal error: '%s' has no label (it was not linked)", o->name);
        if (kind == 'M' && off && obj_in_rom(o))
            buf_printf(&b, "%s%+ld", o->label, off);        /* enhanced syntax: label+N */
        else if (kind == 'M' && (off || (opt_pic_data && !obj_in_rom(o))))
            buf_puts(&b, ram_operand(o, off));
        else
            buf_puts(&b, o->label);
        p = end;
    }
    return buf_take(&b);
}
