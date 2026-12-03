/* objfile.c -- .v32o object files and .v32a archives.
 *
 * An object holds one compiled translation unit in a line-oriented text form
 * (see docs/OBJECT-FORMAT.md): the code of every function as assembly text
 * with relocation markers, the initializers and sizes of the variables, the
 * string literals and embedded files, and the symbols each definition refers
 * to.  Nothing in it depends on where anything ends up, so objects can be
 * linked in any combination by `v32cc` itself.
 */
#include "parse.h"
#include <math.h>

static const char *hex_float(double v);

/* ---------------------------------------------------------------- writing */

static void put_flags(FILE *fp, const char *flags)
{
    fputs(flags[0] ? flags : "-", fp);
}

static void write_refs(FILE *fp, Obj *o)
{
    int i, n = 0;
    /* refs are in reference order, possibly with repeats: count each once */
    Map seen;
    memset(&seen, 0, sizeof seen);
    for (i = 0; i < o->refs.len; i++) {
        char *k = sym_key(o->refs.data[i]);
        if (!map_get(&seen, k)) {
            map_put(&seen, k, (void *)1);
            n++;
        }
    }
    fprintf(fp, " %d", n);
}

static void write_ref_lines(FILE *fp, Obj *o)
{
    int i;
    Map seen;
    memset(&seen, 0, sizeof seen);
    for (i = 0; i < o->refs.len; i++) {
        char *k = sym_key(o->refs.data[i]);
        if (!map_get(&seen, k)) {
            map_put(&seen, k, (void *)1);
            fprintf(fp, "ref %s\n", k);
        }
    }
}

static void write_func(FILE *fp, Obj *fn)
{
    char flags[24];
    char *f = flags;
    size_t n;
    if (!fn->asm_text && !fn->asm_packed)
        gen_function_text(fn);
    if (fn->is_static) *f++ = 's';
    if (fn->is_header) *f++ = 'h';
    if (fn->uses_udivmod) *f++ = 'u';
    if (fn->is_used) *f++ = 'k';
    if (fn->enhanced_asm) *f++ = 'e';
    if (fn->main_args) *f++ = 'a';
    *f = 0;
    n = fn->asm_packed ? (size_t)fn->asm_len : strlen(fn->asm_text);
    fprintf(fp, "func %s ", sym_key(fn));
    put_flags(fp, flags);
    fprintf(fp, " %d", fn->line);
    write_refs(fp, fn);
    fprintf(fp, " %lu %s\n", (unsigned long)n, fn->src_file ? fn->src_file : "");
    write_ref_lines(fp, fn);
    if (fn->asm_packed)
        text_write(fp, fn->asm_packed, fn->asm_len);
    else
        fwrite(fn->asm_text, 1, n, fp);
    fputc('\n', fp);
}

static void write_var(FILE *fp, Obj *o)
{
    char flags[16];
    char *f = flags;
    InitCell *c;
    int ncells = 0;
    if (o->is_static) *f++ = 's';
    if (o->is_tentative) *f++ = 't';
    if (o->is_const_data) *f++ = 'c';
    if (o->is_header) *f++ = 'h';
    if (o->is_embedded) *f++ = 'm';
    if (o->is_used) *f++ = 'k';
    if (o->has_fixed_addr) *f++ = 'x';
    if (opt_debug_info && o->ty) *f++ = 'g';       /* a dbgtype line follows (-g only) */
    *f = 0;
    if (o->init)
        for (c = o->init->cells; c; c = c->next)
            ncells++;
    fprintf(fp, "var %s ", sym_key(o));
    put_flags(fp, flags);
    fprintf(fp, " %d %d", o->ty->size, o->line);
    write_refs(fp, o);
    fprintf(fp, " %d %d %s\n", o->init ? 1 : 0, ncells, o->src_file ? o->src_file : "");
    write_ref_lines(fp, o);
    if (o->init) {
        fprintf(fp, "size %d\n", o->init->size);
        for (c = o->init->cells; c; c = c->next) {
            if (c->kind == IC_INT)
                fprintf(fp, "i %d %lld\n", c->offset, c->ival);
            else if (c->kind == IC_FLOAT)
                fprintf(fp, "f %d %s\n", c->offset, hex_float(c->fval));
            else
                fprintf(fp, "r %d %d %s\n", c->offset, c->addend, sym_key(c->ref));
        }
    }
    if (o->is_embedded) {
        fprintf(fp, "emb %d\n", o->embed_words);
        fprintf(fp, "path %s\n", o->embed_path);
        fprintf(fp, "resolved %s\n", o->embed_resolved ? o->embed_resolved : o->embed_path);
    }
    if (o->has_fixed_addr)
        fprintf(fp, "at %ld\n", o->fixed_addr);
    if (opt_debug_info && o->ty)
        fprintf(fp, "dbgtype %s\n", o->dbg_type ? o->dbg_type : dbg_type_string(o->ty));
}

static void write_string(FILE *fp, Obj *o)
{
    int i;
    fprintf(fp, "str %s %d\n", sym_key(o), o->slen);
    for (i = 0; i < o->slen; i++)
        fprintf(fp, i ? " %d" : "%d", o->sdata[i]);
    fputc('\n', fp);
}

/* A float constant as C99 hexadecimal (read back with strtod), spelled the same on every host: printf's %a is not (the
 * Windows runtime pads the fraction to 13 digits, glibc trims it), and objects are compared byte for byte across hosts. */
static const char *hex_float(double v)
{
    static char buf[48];
    char *p = buf;
    double m;
    int e, k;
    if (v != v)
        return "nan";
    if (v < 0 || (v == 0 && 1 / v < 0)) {
        *p++ = '-';
        v = -v;
    }
    if (v == 0) {
        strcpy(p, "0x0p+0");
        return buf;
    }
    if (v > 1.7976931348623157e308) {
        strcpy(p, "inf");
        return buf;
    }
    m = frexp(v, &e);                   /* v = m * 2^e, 0.5 <= m < 1 */
    m = m * 2 - 1;                      /* v = (1 + m) * 2^(e-1) */
    e -= 1;
    p += sprintf(p, "0x1");
    if (m > 0) {
        *p++ = '.';
        for (k = 0; k < 13 && m > 0; k++) {
            int d;
            m *= 16;
            d = (int)m;
            *p++ = "0123456789abcdef"[d];
            m -= d;
        }
    }
    sprintf(p, "p%+d", e);
    return buf;
}

void write_object(Program *prog, FILE *fp)
{
    Obj *o;
    int k;
    fprintf(fp, "%s\n", V32O_MAGIC);
    if (rom_title)                              /* #title / #version: carried to the link's ROM definition */
        fprintf(fp, "title %s\n", rom_title);
    if (rom_version)
        fprintf(fp, "version %s\n", rom_version);
    for (k = 0; k < rom_textures.len; k++) {
        fprintf(fp, "texture %s\n", (char *)rom_textures.data[k]);
        if (rom_texture_src.data[k])            /* where the file is (or would be): the link resolves it from there */
            fprintf(fp, "from %s\n", (char *)rom_texture_src.data[k]);
    }
    for (k = 0; k < rom_sounds.len; k++) {
        fprintf(fp, "sound %s\n", (char *)rom_sounds.data[k]);
        if (rom_sound_src.data[k])
            fprintf(fp, "from %s\n", (char *)rom_sound_src.data[k]);
    }
    for (o = prog->globals; o; o = o->next) {
        if (o->is_string)
            write_string(fp, o);
        else if (o->is_function) {
            if (o->is_definition && o->body)
                write_func(fp, o);
        } else if (o->is_definition) {
            write_var(fp, o);
        }
    }
    fprintf(fp, "end\n");
}

/* ---------------------------------------------------------------- reading */

typedef struct {
    char *p;
    const char *name;
} Rd;

static void bad(Rd *rd, const char *what)
{
    fatal("%s: malformed object file (%s)", rd->name, what);
}

/* next line, without its newline; NULL at the end */
static char *rd_line(Rd *rd)
{
    char *s = rd->p, *nl;
    if (!*s)
        return NULL;
    nl = strchr(s, '\n');
    if (nl) {
        *nl = 0;
        rd->p = nl + 1;
    } else {
        rd->p = s + strlen(s);
    }
    return s;
}

/* splits off the next space-separated field */
static char *field(char **s)
{
    char *f = *s, *sp;
    if (!f)
        return NULL;
    sp = strchr(f, ' ');
    if (sp) {
        *sp = 0;
        *s = sp + 1;
    } else {
        *s = NULL;
    }
    return f;
}

/* a field that the record must have: a truncated or damaged object is an error, not a null pointer */
static char *field_req(Rd *rd, char **s)
{
    char *f = field(s);
    if (!f)
        bad(rd, "record too short");
    return f;
}

typedef struct {
    Obj *o;
    Vec refkeys;                /* char* */
    Vec cells;                  /* InitCell*, with ref keys in cellkeys */
    Vec cellkeys;
} Pending;

static Obj *new_object(const char *key, int is_func)
{
    Obj *o = xalloc(sizeof(Obj));
    o->name = xstrdup(key[0] == '~' ? key + 1 : key);
    o->is_static = key[0] == '~';
    o->is_function = is_func;
    o->ty = ty_int;
    return o;
}

/* What read_object needs only while it reads (the pending records, the key lists, the two maps) is made in this arena and
 * released at the end; in the linker's permanent arena it was garbage that stayed (on the console, a third of the link's memory). */
static Arena obj_scratch;

static void s_vec_push(Vec *v, void *p)
{
    Arena *save = cur_arena;
    cur_arena = &obj_scratch;
    vec_push(v, p);
    cur_arena = save;
}

static void s_map_put(Map *m, const char *key, void *val)
{
    Arena *save = cur_arena;
    cur_arena = &obj_scratch;
    map_put(m, key, val);
    cur_arena = save;
}

Program *read_object(char *data, const char *name)
{
    char *buffer = data;
    size_t buffer_n = strlen(data) + 1;        /* before rd_line cuts it into lines */
    Rd rd;
    Program *prog = xalloc(sizeof(Program));
    Obj head, *tail = &head;
    Vec pend;
    Map local;                  /* "~key" -> Obj for the definitions of this unit */
    Map ext;                    /* external name -> stub Obj */
    char *line;
    int i, k;
    ArenaMark scratch_mark = arena_mark(&obj_scratch);

    memset(&head, 0, sizeof head);
    memset(&pend, 0, sizeof pend);
    memset(&local, 0, sizeof local);
    memset(&ext, 0, sizeof ext);
    rd.p = data;
    rd.name = name;
    line = rd_line(&rd);
    if (!line || strcmp(line, V32O_MAGIC))
        bad(&rd, "not a v32cc object, or an unsupported version");

    Vec *last_res_list = NULL;
    int last_res = -1;
    while ((line = rd_line(&rd)) != NULL) {
        char *cmd = field(&line);
        Pending *pd;
        Obj *o;
        if (!strcmp(cmd, "end"))
            break;
        if (!strcmp(cmd, "title") || !strcmp(cmd, "version")) {
            set_rom_hint(cmd[0] == 't', line ? line : "", NULL, rd.name);
            continue;
        }
        if (!strcmp(cmd, "texture") || !strcmp(cmd, "sound")) {
            Vec *rl = cmd[0] == 't' ? &rom_textures : &rom_sounds;
            int k;
            for (k = 0; k < rl->len; k++)
                if (!strcmp(rl->data[k], line ? line : ""))
                    break;
            if (k == rl->len) {                 /* the same file in two objects is one resource */
                vec_push(rl, xstrdup(line ? line : ""));
                vec_push(cmd[0] == 't' ? &rom_texture_src : &rom_sound_src, NULL);
            }
            last_res_list = cmd[0] == 't' ? &rom_texture_src : &rom_sound_src;
            last_res = k;
            continue;
        }
        if (!strcmp(cmd, "from")) {             /* the place of the texture / sound line before it (the first object's wins) */
            if (last_res_list && last_res >= 0 && line && !last_res_list->data[last_res])
                last_res_list->data[last_res] = xstrdup(line);
            continue;
        }
        pd = arena_alloc(&obj_scratch, sizeof(Pending));
        if (!strcmp(cmd, "str")) {
            char *key = field_req(&rd, &line);
            int len = atoi(line ? line : "0"), j;
            char *nums, *tok;
            o = new_object(key, 0);
            o->is_static = 1;
            o->name = xstrdup("");
            o->is_string = o->is_definition = o->is_const_data = 1;
            o->skey = xstrdup(key + 1);
            o->label = o->skey;
            o->slen = len;
            o->sdata = xalloc(sizeof(int) * (size_t)(len + 1));
            o->ty = array_of(ty_int, len + 1);
            nums = rd_line(&rd);
            if (!nums)
                bad(&rd, "string data missing");
            for (j = 0; j < len; j++) {
                tok = field(&nums);
                if (!tok)
                    bad(&rd, "string data too short");
                o->sdata[j] = atoi(tok);
            }
            s_map_put(&local, key, o);
            pd->o = o;
        } else if (!strcmp(cmd, "func") || !strcmp(cmd, "var")) {
            int is_func = cmd[0] == 'f';
            char *key = field_req(&rd, &line), *flags = field_req(&rd, &line), *f;
            int size = 0, nrefs, nbytes = 0, hasinit = 0, ncells = 0, has_dbgtype = 0;
            o = new_object(key, is_func);
            for (f = flags; *f; f++) {
                switch (*f) {
                case 's': o->is_static = 1; break;
                case 'h': o->is_header = 1; break;
                case 'u': o->uses_udivmod = 1; break;
                case 'k': o->is_used = 1; break;
                case 'e': o->enhanced_asm = 1; break;
                case 'a': o->main_args = 1; break;
                case 't': o->is_tentative = 1; break;
                case 'c': o->is_const_data = 1; break;
                case 'm': o->is_embedded = 1; break;
                case 'x': o->has_fixed_addr = 1; break;
                case 'g': has_dbgtype = 1; break;
                }
            }
            if (!is_func)
                size = atoi(field_req(&rd, &line));
            o->line = atoi(field_req(&rd, &line));
            nrefs = atoi(field_req(&rd, &line));
            if (is_func)
                nbytes = atoi(field_req(&rd, &line));
            else {
                hasinit = atoi(field_req(&rd, &line));
                ncells = atoi(field_req(&rd, &line));
            }
            o->src_file = line && line[0] ? xstrdup(line) : NULL;
            o->is_definition = 1;
            pd->o = o;
            for (k = 0; k < nrefs; k++) {
                char *r = rd_line(&rd);
                if (!r || strncmp(r, "ref ", 4))
                    bad(&rd, "reference list");
                s_vec_push(&pd->refkeys, r + 4);      /* in the buffer: it outlives the reading */
            }
            if (is_func) {
                char *code;
                if (nbytes < 0 || (size_t)nbytes > (size_t)(buffer + buffer_n - 1 - rd.p))     /* (not strlen: quadratic in the object) */
                    bad(&rd, "truncated code");
                /* kept four characters to a word until the code is written out: on the console a character is a word, and the
                 * functions a link pulls in were most of the linker's memory (docs/OBJECT-FORMAT.md) */
                o->asm_packed = text_pack(rd.p, nbytes);
                o->asm_len = nbytes;
                o->asm_text = NULL;
                (void)code;
                rd.p += nbytes;
                if (*rd.p == '\n')
                    rd.p++;
                o->body = new_node(ND_NULL_EXPR, NULL);     /* "has a body" for the linker */
                o->ty = ty_int;
            } else {
                o->ty = array_of(ty_int, size);
                if (hasinit) {
                    char *sl = rd_line(&rd);
                    struct InitData *d = xalloc(sizeof *d);
                    InitCell *cell, *ctail = NULL;
                    if (!sl || strncmp(sl, "size ", 5))
                        bad(&rd, "initializer size");
                    d->size = atoi(sl + 5);
                    o->init = d;
                    for (k = 0; k < ncells; k++) {
                        char *cl = rd_line(&rd), *kind, *offs;
                        if (!cl)
                            bad(&rd, "initializer cells");
                        kind = field_req(&rd, &cl);
                        offs = field_req(&rd, &cl);
                        cell = xalloc(sizeof(InitCell));
                        cell->offset = atoi(offs);
                        if (kind[0] == 'i') {
                            cell->kind = IC_INT;
                            cell->ival = strtoll(cl ? cl : "0", NULL, 10);
                        } else if (kind[0] == 'f') {
                            cell->kind = IC_FLOAT;
                            cell->fval = strtod(cl ? cl : "0", NULL);
                        } else {
                            cell->kind = IC_REF;
                            cell->addend = atoi(field_req(&rd, &cl));
                            if (!cl)
                                bad(&rd, "record too short");
                            s_vec_push(&pd->cellkeys, cl);
                        }
                        s_vec_push(&pd->cells, cell);
                        if (ctail)
                            ctail->next = cell;
                        else
                            d->cells = cell;
                        ctail = cell;
                    }
                }
                if (o->is_embedded) {
                    char *l1;
                    l1 = rd_line(&rd);              /* emb N */
                    if (!l1 || strncmp(l1, "emb ", 4))
                        bad(&rd, "embedded file");
                    o->embed_words = atoi(l1 + 4);
                    l1 = rd_line(&rd);
                    if (!l1 || strncmp(l1, "path ", 5))
                        bad(&rd, "embedded file path");
                    o->embed_path = xstrdup(l1 + 5);
                    l1 = rd_line(&rd);
                    if (!l1 || strncmp(l1, "resolved ", 9))
                        bad(&rd, "embedded file path");
                    o->embed_resolved = xstrdup(l1 + 9);
                }
                if (o->has_fixed_addr) {
                    char *l2 = rd_line(&rd);
                    if (!l2 || strncmp(l2, "at ", 3))
                        bad(&rd, "fixed address");
                    o->fixed_addr = strtol(l2 + 3, NULL, 10);
                }
                if (has_dbgtype) {
                    char *l3 = rd_line(&rd);
                    if (!l3 || strncmp(l3, "dbgtype ", 8))
                        bad(&rd, "debug type");
                    o->dbg_type = xstrdup(l3 + 8);
                } else
                    o->dbg_type = "";               /* made without -g: the type is not known */
            }
            s_map_put(&local, key, o);
        } else {
            bad(&rd, "unknown record");
            return NULL;
        }
        s_vec_push(&pend, pd);
        tail = tail->next = o;
    }

    /* second pass: resolve the symbols that definitions refer to */
    for (i = 0; i < pend.len; i++) {
        Pending *pd = pend.data[i];
        InitCell *c;
        int ci = 0;
        if (pd->refkeys.len && !pd->o->refs.cap) {
            pd->o->refs.data = xalloc(sizeof(void *) * (size_t)pd->refkeys.len);
            pd->o->refs.cap = pd->refkeys.len;
        }
        for (k = 0; k < pd->refkeys.len; k++) {
            char *key = pd->refkeys.data[k];
            Obj *t = map_get(&local, key);
            if (!t && key[0] != '~')
                t = map_get(&ext, key);
            if (!t) {
                if (key[0] == '~')
                    fatal("%s: reference to unknown local symbol '%s'", name, key + 1);
                t = new_object(key, 0);
                t->is_extern = 1;
                s_map_put(&ext, key, t);
                tail = tail->next = t;
            }
            vec_push(&pd->o->refs, t);
        }
        if (pd->o->init)
            for (c = pd->o->init->cells; c; c = c->next)
                if (c->kind == IC_REF) {
                    char *key = pd->cellkeys.data[ci++];
                    Obj *t = map_get(&local, key);
            if (!t && key[0] != '~')
                t = map_get(&ext, key);
                    if (!t) {
                        if (key[0] == '~')
                            fatal("%s: reference to unknown local symbol '%s'", name, key + 1);
                        t = new_object(key, 0);
                        t->is_extern = 1;
                        s_map_put(&ext, key, t);
                        tail = tail->next = t;
                    }
                    c->ref = t;
                }
    }
    prog->globals = head.next;
    arena_release(&obj_scratch, scratch_mark);  /* before the buffer: the scratch keys point into it */
    xfree(buffer, buffer_n);                  /* nothing kept points into it: names and code were copied */
    return prog;
}

int objfile_is_object(const char *data)
{
    return !strncmp(data, V32O_MAGIC, strlen(V32O_MAGIC));
}

int objfile_is_archive(const char *data)
{
    return !strncmp(data, V32A_MAGIC, strlen(V32A_MAGIC));
}

/* --------------------------------------------------------------- archives */

/* ------------------------------------------------- splitting an object for an archive
 * A translation unit's object is cut into the smallest pieces that can be linked on their own: records (functions, variables) that
 * refer to each other's unit-local symbols (statics: keys starting with '~') stay together; string literals are copied into every
 * piece that uses them (the link merges equal strings anyway).  A unit with a record that must be kept whatever happens ('k' flag)
 * stays whole.  The linker then takes only the pieces a program needs: for the C library, a hello world pulls ~11 whole files of
 * source (~316 K words of object text) but needs ~70 K words of code, and the parsed objects did not fit any v32nix process slot. */
typedef struct {
    int kind;                   /* 'f' func, 'v' var, 's' str */
    char *key;
    const char *start;          /* the record's text, header line included */
    int len;
    Vec refs;                   /* char* keys it refers to */
    int parent;                 /* union-find */
} SplitRec;

static int sr_find(SplitRec *r, int i)
{
    while (r[i].parent != i) {
        r[i].parent = r[r[i].parent].parent;
        i = r[i].parent;
    }
    return i;
}

static const char *sr_eol(const char *p)        /* the character after this line's newline */
{
    const char *nl = strchr(p, '\n');
    return nl ? nl + 1 : p + strlen(p);
}

/* the space-separated field number n (0-based) of the line at p, as a new string */
static char *sr_field(const char *p, int n)
{
    const char *e = strchr(p, '\n'), *q = p;
    int i;
    if (!e)
        e = p + strlen(p);
    for (i = 0; i < n && q < e; i++) {
        while (q < e && *q != ' ')
            q++;
        if (q < e)
            q++;
    }
    {
        const char *f = q;
        while (q < e && *q != ' ')
            q++;
        return xstrndup(f, (int)(q - f));
    }
}

/* the object text `obj` as one or more objects (pushed onto out); returns how many */
int split_object(const char *obj, const char *name, Vec *out)
{
    Vec recs, head;             /* SplitRec*, and the header lines (texture/sound) as char* */
    SplitRec *r;
    Map bykey;
    const char *p = obj, *obj_end = obj + strlen(obj);
    int i, k, n, keep = 0, made = 0;
    memset(&recs, 0, sizeof recs);
    memset(&head, 0, sizeof head);
    memset(&bykey, 0, sizeof bykey);
    if (strncmp(p, V32O_MAGIC "\n", strlen(V32O_MAGIC) + 1))
        fatal("%s: not a v32cc object", name);
    p = sr_eol(p);
    while (*p && strncmp(p, "end\n", 4) && strcmp(p, "end")) {
        SplitRec *x;
        const char *s = p;
        if (!strncmp(p, "texture ", 8) || !strncmp(p, "sound ", 6) || !strncmp(p, "title ", 6) ||
            !strncmp(p, "version ", 8) || !strncmp(p, "from ", 5)) {   /* "from" follows its texture / sound line */
            vec_push(&head, xstrndup(p, (int)(sr_eol(p) - p)));
            p = sr_eol(p);
            continue;
        }
        x = xalloc(sizeof(SplitRec));
        memset(x, 0, sizeof *x);
        x->key = sr_field(p, 1);
        if (!strncmp(p, "func ", 5)) {
            char *flags = sr_field(p, 2);
            int nrefs = atoi(sr_field(p, 4));
            long len = atol(sr_field(p, 5));
            x->kind = 'f';
            if (strchr(flags, 'k'))
                keep = 1;
            p = sr_eol(p);
            for (k = 0; k < nrefs && *p; k++) {            /* *p: a damaged count must not run past the end */
                vec_push(&x->refs, sr_field(p, 1));
                p = sr_eol(p);
            }
            if (len < 0 || (long)(obj_end - p) < len + 1)
                fatal("%s: truncated function text", name);
            p += len;
            if (*p == '\n')
                p++;
        } else if (!strncmp(p, "var ", 4)) {
            char *flags = sr_field(p, 2);
            int nrefs = atoi(sr_field(p, 5)), hasinit = atoi(sr_field(p, 6)), ncells = atoi(sr_field(p, 7));
            x->kind = 'v';
            if (strchr(flags, 'k'))
                keep = 1;
            p = sr_eol(p);
            for (k = 0; k < nrefs && *p; k++) {            /* *p: a damaged count must not run past the end */
                vec_push(&x->refs, sr_field(p, 1));
                p = sr_eol(p);
            }
            if (hasinit) {
                p = sr_eol(p);                  /* size */
                for (k = 0; k < ncells && *p; k++) {
                    if (!strncmp(p, "r ", 2))
                        vec_push(&x->refs, sr_field(p, 3));
                    p = sr_eol(p);
                }
            }
            if (strchr(flags, 'm'))
                p = sr_eol(sr_eol(sr_eol(p)));  /* emb, path, resolved */
            if (strchr(flags, 'x'))
                p = sr_eol(p);                  /* at */
            if (strchr(flags, 'g'))
                p = sr_eol(p);                  /* dbgtype */
        } else if (!strncmp(p, "str ", 4)) {
            x->kind = 's';
            p = sr_eol(sr_eol(p));
        } else {
            fatal("%s: unknown record in object", name);
        }
        x->start = s;
        x->len = (int)(p - s);
        x->parent = recs.len;
        map_put(&bykey, x->key, x);
        vec_push(&recs, x);
    }
    n = recs.len;
    if (keep || n == 0) {
        vec_push(out, xstrdup(obj));
        return 1;
    }
    r = xalloc(sizeof(SplitRec) * (size_t)n);
    for (i = 0; i < n; i++) {
        r[i] = *(SplitRec *)recs.data[i];
        r[i].parent = i;
        ((SplitRec *)recs.data[i])->parent = i;     /* the index, for the map's copies */
    }
    for (i = 0; i < n; i++) {
        if (r[i].kind == 's')
            continue;
        for (k = 0; k < r[i].refs.len; k++) {
            char *key = r[i].refs.data[k];
            SplitRec *t;
            if (key[0] != '~')
                continue;
            t = map_get(&bykey, key);
            if (!t)
                fatal("%s: reference to unknown local symbol '%s'", name, key + 1);
            if (t->kind == 's')
                continue;
            {
                int a = sr_find(r, i), b = sr_find(r, t->parent);
                if (a != b)
                    r[a > b ? a : b].parent = a > b ? b : a;
            }
        }
    }
    /* one object per component, records in their original order; each string it uses comes along (before its first user) */
    for (i = 0; i < n; i++) {
        Buf b;
        Map strs;
        int j;
        if (r[i].kind == 's' || sr_find(r, i) != i)
            continue;
        memset(&b, 0, sizeof b);
        memset(&strs, 0, sizeof strs);
        buf_puts(&b, V32O_MAGIC "\n");
        if (made == 0)
            for (k = 0; k < head.len; k++)
                buf_puts(&b, head.data[k]);
        for (j = 0; j < n; j++) {
            if (r[j].kind == 's' || sr_find(r, j) != i)
                continue;
            for (k = 0; k < r[j].refs.len; k++) {
                char *key = r[j].refs.data[k];
                SplitRec *t = key[0] == '~' ? map_get(&bykey, key) : NULL;
                if (t && t->kind == 's' && !map_get(&strs, key)) {
                    map_put(&strs, key, (void *)1);
                    int c;
                    for (c = 0; c < t->len; c++)
                        buf_putc(&b, t->start[c]);
                }
            }
            for (k = 0; k < r[j].len; k++)
                buf_putc(&b, r[j].start[k]);
        }
        buf_puts(&b, "end\n");
        buf_putc(&b, 0);
        vec_push(out, b.data);
        made++;
    }
    return made;
}

/* the definitions a member offers the linker: what main.c's defines_symbol accepts */
static int member_defines(Obj *o)
{
    if (o->is_static || !o->name[0] || o->is_string)
        return 0;
    return o->is_function ? o->body != NULL : o->is_definition;
}

/* V32A 2:
 *     V32A 2
 *     members M
 *     m OFFSET LENGTH NAME              M lines; OFFSET (10 digits) is where the member's text starts in the file
 *     symbols S
 *     s MEMBER NAME                     S lines: member MEMBER (0-based) defines NAME; per member in object order
 *     member LENGTH NAME                then the members exactly as in V32A 1
 *     ...TEXT...
 *     end
 * The part after the index is a V32A 1 body, so an old-style reader that skips to the first "member" line still works. */
void write_archive(Vec *names, Vec *datas, FILE *fp)
{
    Buf idx, syms;
    Vec heads;
    long pos;
    int i, nsym = 0;
    memset(&idx, 0, sizeof idx);
    memset(&syms, 0, sizeof syms);
    memset(&heads, 0, sizeof heads);
    Vec n2, d2;
    {
        /* every object is first cut into the pieces that can be linked alone (split_object) */
        memset(&n2, 0, sizeof n2);
        memset(&d2, 0, sizeof d2);
        for (i = 0; i < names->len; i++) {
            Vec parts;
            int k, np;
            memset(&parts, 0, sizeof parts);
            np = split_object((char *)datas->data[i], (char *)names->data[i], &parts);
            for (k = 0; k < np; k++) {
                vec_push(&n2, np == 1 ? (char *)names->data[i] : xformat("%s:%d", (char *)names->data[i], k));
                vec_push(&d2, parts.data[k]);
            }
        }
        names = &n2;
        datas = &d2;
    }
    for (i = 0; i < names->len; i++) {
        Program *p = read_object(xstrdup((char *)datas->data[i]), (char *)names->data[i]);
        Obj *o;
        for (o = p->globals; o; o = o->next)
            if (member_defines(o)) {
                buf_printf(&syms, "s %d %s\n", i, o->name);
                nsym++;
            }
        vec_push(&heads, xformat("member %lu %s\n", (unsigned long)strlen((char *)datas->data[i]), (char *)names->data[i]));
    }
    /* the index has a fixed length once the symbols are known: offsets are written with 10 digits */
    pos = (long)strlen(V32A_MAGIC2) + 1;
    pos += (long)strlen(xformat("members %d\n", names->len));
    for (i = 0; i < names->len; i++)
        pos += (long)strlen(xformat("m %010ld %010ld %s\n", 0L, 0L, (char *)names->data[i]));
    pos += (long)strlen(xformat("symbols %d\n", nsym)) + syms.len;
    fprintf(fp, "%s\nmembers %d\n", V32A_MAGIC2, names->len);
    for (i = 0; i < names->len; i++) {
        size_t n = strlen((char *)datas->data[i]);
        pos += (long)strlen((char *)heads.data[i]);
        fprintf(fp, "m %010ld %010ld %s\n", pos, (long)n, (char *)names->data[i]);
        pos += (long)n + 1;
    }
    fprintf(fp, "symbols %d\n", nsym);
    if (syms.len)
        fwrite(syms.data, 1, (size_t)syms.len, fp);
    for (i = 0; i < names->len; i++) {
        const char *d = datas->data[i];
        fputs((char *)heads.data[i], fp);
        fwrite(d, 1, strlen(d), fp);
        fputc('\n', fp);
    }
    fprintf(fp, "end\n");
}

/* a line of at most cap-1 characters, without its newline; NULL at end of file */
static char *idx_line(FILE *fp, char *buf, int cap, const char *path)
{
    int n;
    if (!fgets(buf, cap, fp))
        return NULL;
    n = (int)strlen(buf);
    if (n && buf[n - 1] == '\n')
        buf[--n] = 0;
    else if (n == cap - 1)
        fatal("%s: archive index line too long", path);
    return buf;
}

ArchiveIndex *archive_open_index(const char *path)
{
    FILE *fp = fopen(path, "rb");
    char line[1024], *e, *name;
    ArchiveIndex *ai;
    int i, nsym, m;
    if (!fp)
        return NULL;
    /* only the first 7 characters decide: any other input (a C source with a long first line) is not ours to judge */
    if (fread(line, 1, 7, fp) != 7 || strncmp(line, V32A_MAGIC2 "\n", 7)) {
        fclose(fp);
        return NULL;
    }
    ai = xalloc(sizeof(ArchiveIndex));
    memset(ai, 0, sizeof *ai);
    ai->path = xstrdup(path);
    if (!idx_line(fp, line, sizeof line, path) || strncmp(line, "members ", 8))
        fatal("%s: malformed archive index", path);
    ai->nmem = atoi(line + 8);
    ai->off = xalloc(sizeof(long) * (size_t)(ai->nmem + 1));
    ai->len = xalloc(sizeof(long) * (size_t)(ai->nmem + 1));
    ai->mname = xalloc(sizeof(char *) * (size_t)(ai->nmem + 1));
    ai->defs = xalloc(sizeof(Vec) * (size_t)(ai->nmem + 1));
    memset(ai->defs, 0, sizeof(Vec) * (size_t)(ai->nmem + 1));
    for (i = 0; i < ai->nmem; i++) {
        if (!idx_line(fp, line, sizeof line, path) || strncmp(line, "m ", 2))
            fatal("%s: malformed archive index (member %d)", path, i);
        ai->off[i] = strtol(line + 2, &e, 10);
        ai->len[i] = strtol(e, &name, 10);
        ai->mname[i] = xstrdup(name + 1);
    }
    if (!idx_line(fp, line, sizeof line, path) || strncmp(line, "symbols ", 8))
        fatal("%s: malformed archive index (symbols)", path);
    nsym = atoi(line + 8);
    for (i = 0; i < nsym; i++) {
        if (!idx_line(fp, line, sizeof line, path) || strncmp(line, "s ", 2))
            fatal("%s: malformed archive index (symbol %d)", path, i);
        m = (int)strtol(line + 2, &e, 10);
        if (m < 0 || m >= ai->nmem)
            fatal("%s: archive index names member %d of %d", path, m, ai->nmem);
        vec_push(&ai->defs[m], xstrdup(e + 1));
    }
    fclose(fp);
    return ai;
}

char *archive_read_member(ArchiveIndex *ai, int m)
{
    FILE *fp = fopen(ai->path, "rb");
    char *d;
    if (!fp)
        fatal("cannot open archive \"%s\"", ai->path);
    d = xalloc((size_t)ai->len[m] + 1);
    if (fseek(fp, ai->off[m], SEEK_SET) || fread(d, 1, (size_t)ai->len[m], fp) != (size_t)ai->len[m])
        fatal("%s: cannot read member %s", ai->path, ai->mname[m]);
    d[ai->len[m]] = 0;
    fclose(fp);
    return d;
}

void read_archive(const char *data, Vec *names, Vec *datas)
{
    const char *p = strchr(data, '\n');
    if (!p || !objfile_is_archive(data))
        fatal("not a v32cc archive");
    p++;
    while (*p && strncmp(p, "member ", 7) && strncmp(p, "end", 3)) {   /* a V32A 2 index: not needed when the whole file is read */
        const char *nl = strchr(p, '\n');
        if (!nl)
            break;
        p = nl + 1;
    }
    while (!strncmp(p, "member ", 7)) {
        char *end;
        unsigned long n = strtoul(p + 7, &end, 10);
        const char *nl = strchr(end, '\n');
        if (!nl || strlen(nl + 1) < n)
            fatal("malformed archive (truncated member)");
        vec_push(names, xstrndup(end + 1, (int)(nl - end - 1)));
        vec_push(datas, xstrndup(nl + 1, (int)n));
        p = nl + 1 + n;
        if (*p == '\n')
            p++;
    }
}
