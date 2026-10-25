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
                fprintf(fp, "f %d %a\n", c->offset, c->fval);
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
}

static void write_string(FILE *fp, Obj *o)
{
    int i;
    fprintf(fp, "str %s %d\n", sym_key(o), o->slen);
    for (i = 0; i < o->slen; i++)
        fprintf(fp, i ? " %d" : "%d", o->sdata[i]);
    fputc('\n', fp);
}

void write_object(Program *prog, FILE *fp)
{
    Obj *o;
    int k;
    fprintf(fp, "%s\n", V32O_MAGIC);
    for (k = 0; k < rom_textures.len; k++)
        fprintf(fp, "texture %s\n", (char *)rom_textures.data[k]);
    for (k = 0; k < rom_sounds.len; k++)
        fprintf(fp, "sound %s\n", (char *)rom_sounds.data[k]);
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

    memset(&head, 0, sizeof head);
    memset(&pend, 0, sizeof pend);
    memset(&local, 0, sizeof local);
    memset(&ext, 0, sizeof ext);
    rd.p = data;
    rd.name = name;
    line = rd_line(&rd);
    if (!line || strcmp(line, V32O_MAGIC))
        bad(&rd, "not a v32cc object, or an unsupported version");

    while ((line = rd_line(&rd)) != NULL) {
        char *cmd = field(&line);
        Pending *pd;
        Obj *o;
        if (!strcmp(cmd, "end"))
            break;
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
            continue;
        }
        pd = xalloc(sizeof(Pending));
        if (!strcmp(cmd, "str")) {
            char *key = field(&line);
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
            map_put(&local, key, o);
            pd->o = o;
        } else if (!strcmp(cmd, "func") || !strcmp(cmd, "var")) {
            int is_func = cmd[0] == 'f';
            char *key = field(&line), *flags = field(&line), *f;
            int size = 0, nrefs, nbytes = 0, hasinit = 0, ncells = 0;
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
                }
            }
            if (!is_func)
                size = atoi(field(&line));
            o->line = atoi(field(&line));
            nrefs = atoi(field(&line));
            if (is_func)
                nbytes = atoi(field(&line));
            else {
                hasinit = atoi(field(&line));
                ncells = atoi(field(&line));
            }
            o->src_file = line && line[0] ? xstrdup(line) : NULL;
            o->is_definition = 1;
            pd->o = o;
            for (k = 0; k < nrefs; k++) {
                char *r = rd_line(&rd);
                if (!r || strncmp(r, "ref ", 4))
                    bad(&rd, "reference list");
                vec_push(&pd->refkeys, xstrdup(r + 4));
            }
            if (is_func) {
                char *code;
                if ((size_t)nbytes > strlen(rd.p))
                    bad(&rd, "truncated code");
                code = xstrndup(rd.p, nbytes);
                rd.p += nbytes;
                if (*rd.p == '\n')
                    rd.p++;
                o->asm_text = code;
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
                        kind = field(&cl);
                        offs = field(&cl);
                        cell = xalloc(sizeof(InitCell));
                        cell->offset = atoi(offs);
                        if (kind[0] == 'i') {
                            cell->kind = IC_INT;
                            cell->ival = strtoll(cl, NULL, 10);
                        } else if (kind[0] == 'f') {
                            cell->kind = IC_FLOAT;
                            cell->fval = strtod(cl, NULL);
                        } else {
                            cell->kind = IC_REF;
                            cell->addend = atoi(field(&cl));
                            vec_push(&pd->cellkeys, xstrdup(cl));
                        }
                        vec_push(&pd->cells, cell);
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
            }
            map_put(&local, key, o);
        } else {
            bad(&rd, "unknown record");
            return NULL;
        }
        vec_push(&pend, pd);
        tail = tail->next = o;
    }

    /* second pass: resolve the symbols that definitions refer to */
    for (i = 0; i < pend.len; i++) {
        Pending *pd = pend.data[i];
        InitCell *c;
        int ci = 0;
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
                map_put(&ext, key, t);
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
                        map_put(&ext, key, t);
                        tail = tail->next = t;
                    }
                    c->ref = t;
                }
    }
    prog->globals = head.next;
    xfree(buffer, buffer_n);                  /* nothing points into it: names, code and keys were copied */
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

void write_archive(Vec *names, Vec *datas, FILE *fp)
{
    int i;
    fprintf(fp, "%s\n", V32A_MAGIC);
    for (i = 0; i < names->len; i++) {
        const char *d = datas->data[i];
        size_t n = strlen(d);
        fprintf(fp, "member %lu %s\n", (unsigned long)n, (char *)names->data[i]);
        fwrite(d, 1, n, fp);
        fputc('\n', fp);
    }
    fprintf(fp, "end\n");
}

void read_archive(const char *data, Vec *names, Vec *datas)
{
    const char *p = strchr(data, '\n');
    if (!p || !objfile_is_archive(data))
        fatal("not a v32cc archive");
    p++;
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
