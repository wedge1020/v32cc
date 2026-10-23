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
int opt_allow_undefined;
int opt_bios;
Vec opt_keep;
int opt_keep_data;

static Map defs;                /* external name -> canonical definition */
static Map str_defs;            /* string contents -> canonical literal */
static Map reported;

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
            !strcmp(old->src_file, o->src_file) && old->line == o->line)
            return;
        error_tok(o->tok, "duplicate definition of '%s' (first defined in %s:%d)", o->name,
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

static void report_undefined(Obj *r)
{
    if (opt_allow_undefined || map_get(&reported, r->name))
        return;
    map_put(&reported, r->name, (void *)1);
    if (r->tok)
        error_tok(r->tok, "undefined reference to '%s'", r->name);
    else
        fatal("undefined reference to '%s'", r->name);
}

Image *link_programs(Vec *programs)
{
    Image *img = xalloc(sizeof(Image));
    Vec work;
    int pi, i;
    long addr = opt_data_base;
    int string_ok = 0;
    (void)string_ok;
    memset(&work, 0, sizeof work);

    /* ---- pass 1: file numbers, canonical definitions */
    for (pi = 0; pi < programs->len; pi++) {
        Program *p = programs->data[pi];
        Obj *o;
        for (o = p->globals; o; o = o->next) {
            o->file_no = pi;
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
    if (opt_bios) {
        img->error_handler = map_get(&defs, "error_handler");
        if (!img->error_handler)
            fatal("a BIOS program needs a function named 'error_handler'");
        mark_live(img->error_handler, &work);
    }
    for (i = 0; i < opt_keep.len; i++) {
        Obj *k = map_get(&defs, (char *)opt_keep.data[i]);
        if (!k)
            fatal("cannot keep '%s': no such definition", (char *)opt_keep.data[i]);
        mark_live(k, &work);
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
                report_undefined(obj_canon(r));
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
                /* label was assigned by the parser */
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
            o->addr = addr;
            o->placed = 1;
            addr += o->ty->size > 0 ? o->ty->size : 1;
            vec_push(&img->ram, o);
        }
    }
    img->ram_end = addr;
    return img;
}
