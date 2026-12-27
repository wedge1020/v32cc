/* parse_decl.c -- scopes, declaration specifiers and declarators, struct /
 * union / enum, global declarations and function definitions.
 *
 * Dialect: besides standard C declarators this accepts the Vircon32 SDK
 * spellings, where the array and function parts come BEFORE the name:
 *     int[4] a;      int[2][3] m;      int(int, int)* fp;     int(int)*[2] t;
 * Both are handled by type_prefix(), which simply applies an abstract
 * declarator to the base type before the real declarator is read.
 */
#include "parse.h"
#include <ctype.h>

Scope *scope;
Obj *current_fn;
Obj *current_init_obj;
int next_label_id = 1;
int opt_strict_dialect;
int opt_stock_dialect;              /* the stock compiler's dialect where it differs from C (`compile` drop-in mode) */
int opt_tag_as_type = 1;

static Scope *file_scope;
static Obj *tu_head, *tu_tail;
static int cur_off, max_off;
static int anon_counter;
static Map string_map;
static Map warned;
static int string_counter;
static Node *pending_gotos, *pending_labels;

/* Apply the "type first" abstract declarator spellings:  int[4]  int(int)*  ... */
Type *type_prefix(Token **rest, Token *tok, Type *ty);

/* The prefix of one declarator in a list (`T *a, b`, `int[4] a, b`).  In C it belongs to that declarator alone; in the
 * stock compiler's dialect (opt_stock_dialect: v32cc run as `compile`, or --stock-mode) the first declarator's prefix is
 * part of the type, shared by every name in the list, so `Texture* a = NULL, b = NULL;` declares two pointers. */
static Type *list_prefix(Token **rest, Token *tok, Type **basety, int first)
{
    Type *t = type_prefix(rest, tok, *basety);
    if (opt_stock_dialect && first)
        *basety = t;
    return t;
}


/* a warning of kind `key`, once per translation unit */
void warn_once(Token *tok, const char *key, const char *msg)
{
    if (map_get(&warned, key))
        return;
    map_put(&warned, key, (void *)1);
    warn_kind(tok, key, "%s", msg);
}

/* ---------------------------------------------------------------- scopes */

void enter_scope(void)
{
    Scope *sc = xalloc(sizeof(Scope));
    sc->next = scope;
    scope = sc;
}

void leave_scope(void)
{
    scope = scope->next;
}

VarScope *find_var_name(const char *name)
{
    Scope *sc;
    for (sc = scope; sc; sc = sc->next) {
        VarScope *v = map_get(&sc->vars, name);
        if (v)
            return v;
    }
    return NULL;
}

VarScope *find_var(Token *tok)
{
    Scope *sc;
    if (tok->kind != TK_IDENT)
        return NULL;
    for (sc = scope; sc; sc = sc->next) {
        VarScope *v = map_get_n(&sc->vars, tok->loc, tok->len);
        if (v)
            return v;
    }
    return NULL;
}

Type *find_tag(Token *tok)
{
    Scope *sc;
    for (sc = scope; sc; sc = sc->next) {
        Type *t = map_get_n(&sc->tags, tok->loc, tok->len);
        if (t)
            return t;
    }
    return NULL;
}

Type *find_tag_here(Token *tok)
{
    return map_get_n(&scope->tags, tok->loc, tok->len);
}

Type *find_typedef(Token *tok)
{
    VarScope *sc;
    if (tok->kind != TK_IDENT)
        return NULL;
    sc = find_var(tok);
    if (sc)
        return sc->type_def;
    if (opt_tag_as_type)
        return find_tag(tok);
    return NULL;
}

/* A struct / union / enum tag used alone as a type name (`struct P {...}; P p;`) is not C.  It is accepted in every mode (the
 * stock headers and compiler do it); this says so where it is not expected: user code, with -Wtag-as-type (on with -Wall).
 * Quiet in the compiler's own headers and in the stock dialect. */
static void warn_tag_as_type(Token *tok)
{
    static Token *last;
    if (opt_stock_dialect || tok == last || (tok->file && cpp_in_system_dir(tok->file->name)))
        return;
    last = tok;
    warn_kind(tok, "tag-as-type", "'%.*s' is a struct, union or enum tag, not a type name in C: write 'struct %.*s' (accepted, "
              "as the stock compiler does)", tok->len, tok->loc, tok->len, tok->loc);
}

VarScope *push_scope(const char *name)
{
    VarScope *sc = xalloc(sizeof(VarScope));
    map_put(&scope->vars, name, sc);
    return sc;
}

void push_tag_scope(Token *tok, Type *ty)
{
    map_put_n(&scope->tags, tok->loc, tok->len, ty);
}

char *new_unique_name(void)
{
    return xformat("__v32cc_anon_%d", anon_counter++);
}

/* ------------------------------------------------------------ objects */

static Obj *new_obj_(const char *name, Type *ty)
{
    Obj *o = xalloc(sizeof(Obj));
    o->name = xstrdup(name);
    o->ty = ty;
    return o;
}

/* a local, a parameter or the hidden return pointer: dies with the function (VM-3) */
static Obj *new_local_obj(const char *name, Type *ty)
{
    Obj *o = fn_alloc(sizeof(Obj));
    int n = (int)strlen(name);
    o->name = memcpy(fn_alloc((size_t)n + 1), name, (size_t)n + 1);
    o->ty = ty;
    return o;
}

void note_ref(Obj *o)
{
    Vec *refs = NULL;
    if (current_fn)
        refs = &current_fn->refs;
    else if (current_init_obj)
        refs = &current_init_obj->refs;
    if (!refs || !o)
        return;
    if (refs->len && refs->data[refs->len - 1] == o)
        return;
    vec_push(refs, o);
}

Obj *new_lvar(const char *name, Type *ty)
{
    Obj *v = new_local_obj(name, ty);
    int sz = type_words(ty);
    if (ty->kind == TY_ARRAY || ty->kind == TY_STRUCT || ty->kind == TY_UNION)
        sz = ty->size;
    v->is_local = 1;
    cur_off += sz;
    v->offset = -cur_off;
    if (cur_off > max_off)
        max_off = cur_off;
    if (name && name[0])
        push_scope(name)->var = v;
    if (current_fn) {
        v->next = current_fn->locals;
        current_fn->locals = v;
    }
    return v;
}

/* An array of unknown length gets its size from its initializer: give the
 * local its real storage (the zero-sized slot it got at first stays unused). */
void resize_last_lvar(Obj *v, Type *newty)
{
    v->ty = newty;
    cur_off += newty->size;
    v->offset = -cur_off;
    if (cur_off > max_off)
        max_off = cur_off;
}

Obj *new_gvar(const char *name, Type *ty, int is_static)
{
    Obj *v = new_obj_(name, ty);
    v->is_static = is_static;
    v->file_no = 0;
    if (tu_tail)
        tu_tail = tu_tail->next = v;
    else
        tu_head = tu_tail = v;
    if (name && name[0])
        push_scope(name)->var = v;
    return v;
}

static Obj *new_global_nameless(const char *name, Type *ty)
{
    /* appended to the TU list but not entered in any scope */
    Obj *v = new_obj_(name, ty);
    v->is_static = 1;
    if (tu_tail)
        tu_tail = tu_tail->next = v;
    else
        tu_head = tu_tail = v;
    return v;
}

Obj *new_anon_gvar(Type *ty)
{
    Obj *v = new_global_nameless(new_unique_name(), ty);
    v->is_definition = 1;
    return v;
}

Obj *new_string_literal(int *data, int len)
{
    return new_string_literal_ty(data, len, ty_spelled(ty_int, SP_CHAR));
}

Obj *new_string_literal_ty(int *data, int len, Type *elem)
{
    Buf key;
    Obj *o;
    int i;
    char *k;
    memset(&key, 0, sizeof key);
    if (elem->is_unsigned)
        buf_puts(&key, "u:");
    for (i = 0; i < len; i++)
        buf_printf(&key, "%d,", data[i]);
    k = buf_take(&key);
    o = map_get(&string_map, k);
    if (o)
        return o;
    o = new_obj_("", array_of(elem, len + 1));
    o->is_static = 1;
    o->is_string = 1;
    o->is_definition = 1;
    o->is_const_data = 1;
    o->sdata = data;
    o->slen = len;
    o->label = xformat("__literal_string_%d", string_counter++);
    o->skey = o->label;
    map_put(&string_map, k, o);
    if (tu_tail)
        tu_tail = tu_tail->next = o;
    else
        tu_head = tu_tail = o;
    return o;
}

/* ------------------------------------------------------------- keywords */

static const char *keywords[] = {
    "void", "char", "short", "int", "long", "float", "double", "signed", "unsigned",
    "_Bool", "bool", "struct", "union", "enum", "typedef", "static", "extern", "const",
    "volatile", "register", "auto", "inline", "restrict", "__restrict", "__restrict__",
    "_Noreturn", "if", "else", "for", "while", "do", "switch", "case", "default", "break",
    "continue", "goto", "return", "sizeof", "_Alignof", "asm", "__asm__", "__asm", "embedded",
    "_Static_assert", "__attribute__", "__attribute", "__extension__", "__inline", "__inline__",
    "__volatile__", "__const", "__const__", "__signed__", "_Thread_local", "__thread", "_Atomic",
    "__alignof__", "__alignof", "__int8", "__int16", NULL
};

static Map keyword_map;

static void convert_keywords(Token *tok)
{
    int i;
    if (!keyword_map.cap)
        for (i = 0; keywords[i]; i++)
            map_put(&keyword_map, keywords[i], (void *)1);
    for (; tok->kind != TK_EOF; tok = tok->next)
        if (tok->kind == TK_IDENT && map_get_n(&keyword_map, tok->loc, tok->len))
            tok->kind = TK_KEYWORD;
}

/* Attributes seen since the last declaration was bound; declare_global()
 * and function_definition() move them onto the Obj. */
static struct { int naked, noinline, no_yield, used, noreturn, always_inline, hot, cold, has_addr, rom; long addr; } pend_attr;

/* Attributes that are accepted and have no effect here (nothing to warn about); anything else is reported. */
static const char *ignored_attrs[] = {
    "unused", "const", "pure", "deprecated", "format", "format_arg", "nonnull", "malloc",
    "fallthrough", "visibility", "warn_unused_result", "aligned", "packed", "nothrow", "leaf",
    "returns_nonnull", "optimize", "artificial", "gnu_inline", "flatten", "noclone", "may_alias", "externally_visible",
    NULL
};

/* Returns 1 for `address` (the caller reads its argument). */
static int note_attribute(Token *tok)
{
    const char *p = tok->loc;
    int len = tok->len;
    int i;
    if (len > 4 && p[0] == '_' && p[1] == '_' && p[len - 1] == '_' && p[len - 2] == '_') {
        p += 2;
        len -= 4;
    }
    if (len == 5 && !strncmp(p, "naked", 5)) pend_attr.naked = 1;
    else if (len == 8 && !strncmp(p, "noinline", 8)) pend_attr.noinline = 1;
    else if (len == 8 && !strncmp(p, "no_yield", 8)) pend_attr.no_yield = 1;
    else if (len == 4 && !strncmp(p, "used", 4)) pend_attr.used = 1;
    else if (len == 8 && !strncmp(p, "noreturn", 8)) pend_attr.noreturn = 1;
    else if (len == 13 && !strncmp(p, "always_inline", 13)) pend_attr.always_inline = 1;
    else if (len == 3 && !strncmp(p, "hot", 3)) pend_attr.hot = 1;
    else if (len == 4 && !strncmp(p, "cold", 4)) pend_attr.cold = 1;
    else if (len == 9 && !strncmp(p, "v32cc_rom", 9)) pend_attr.rom = 1;    /* (#tilemap's array) */
    else if (len == 7 && !strncmp(p, "address", 7)) return 1;
    else {
        for (i = 0; ignored_attrs[i]; i++)
            if ((int)strlen(ignored_attrs[i]) == len && !strncmp(ignored_attrs[i], p, (size_t)len))
                return 0;
        static const char *last_warned;          /* the parser probes ahead and may read one attribute twice */
        if (last_warned != tok->loc) {
            last_warned = tok->loc;
            warn_kind(tok, "unknown-attribute", "unknown attribute '%.*s' ignored", tok->len, tok->loc);
        }
    }
    return 0;
}

static void apply_pending_attrs(Obj *o)
{
    o->is_naked |= pend_attr.naked;
    o->is_noinline |= pend_attr.noinline;
    o->is_no_yield |= pend_attr.no_yield;
    o->is_used |= pend_attr.used;
    o->is_noreturn |= pend_attr.noreturn;
    o->is_always_inline |= pend_attr.always_inline;
    o->is_hot |= pend_attr.hot;
    o->is_cold |= pend_attr.cold;
    o->is_const_data |= pend_attr.rom;      /* in ROM in the stock dialect too */
    if (pend_attr.has_addr && !o->is_function) {
        o->has_fixed_addr = 1;
        o->fixed_addr = pend_attr.addr;
        o->is_extern = 0;
        o->is_definition = 1;
        o->is_tentative = 1;            /* every unit that names it may say so: they are merged */
    }
    memset(&pend_attr, 0, sizeof pend_attr);
}

/* Standard attribute names that need nothing from the compiler (C23 6.7.12; unprefixed). */
static const char *std_attrs[] = {
    "maybe_unused", "nodiscard", "deprecated", "fallthrough", "unsequenced", "reproducible", "unused", NULL
};

/* `[[ attribute-list ]]` (tok is the first '['); returns the token after the closing `]]`.  Unprefixed standard
 * attributes are accepted (noreturn also takes effect); gnu:: / __gnu__:: / v32cc:: names go the way of __attribute__. */
static Token *std_attribute_list(Token *tok)
{
    tok = tok->next->next;
    while (!tok_equal(tok, "]") && tok->kind != TK_EOF) {
        Token *name = tok;
        Token *prefix = NULL;
        int len, known = 0, i;
        const char *p;
        if (tok_equal(tok, ",")) {
            tok = tok->next;
            continue;
        }
        if (tok->kind != TK_IDENT && tok->kind != TK_KEYWORD) {
            error_tok(tok, "expected an attribute name");
            tok = tok->next;
            continue;
        }
        tok = tok->next;
        if (tok_equal(tok, ":") && tok_equal(tok->next, ":")) {
            prefix = name;
            name = tok->next->next;
            tok = name->next;
        }
        p = name->loc;
        len = name->len;
        if (len > 4 && p[0] == '_' && p[1] == '_' && p[len - 1] == '_' && p[len - 2] == '_') {
            p += 2;
            len -= 4;
        }
        if (prefix) {
            int pl = prefix->len;
            const char *pp = prefix->loc;
            if (pl > 4 && pp[0] == '_' && pp[1] == '_' && pp[pl - 1] == '_' && pp[pl - 2] == '_') {
                pp += 2;
                pl -= 4;
            }
            if ((pl == 3 && !strncmp(pp, "gnu", 3)) || (pl == 5 && !strncmp(pp, "v32cc", 5))) {
                if (note_attribute(name)) {
                    if (!tok_equal(tok, "(")) {
                        error_tok(name, "'address' needs an argument: address(N)");
                    } else {
                        long long v = const_expr(&tok, tok->next);
                        tok = tok_skip(tok, ")");
                        if (v < 0 || v > 0x3FFFFF)
                            error_tok(name, "address %lld is outside RAM (0 .. 0x3FFFFF)", v);
                        pend_attr.has_addr = 1;
                        pend_attr.addr = (long)v;
                    }
                }
                known = 1;
            }
        } else if ((len == 8 && !strncmp(p, "noreturn", 8)) || (len == 9 && !strncmp(p, "_Noreturn", 9))) {
            pend_attr.noreturn = 1;
            known = 1;
        } else {
            for (i = 0; std_attrs[i]; i++)
                if ((int)strlen(std_attrs[i]) == len && !strncmp(std_attrs[i], p, (size_t)len))
                    known = 1;
        }
        if (!known)
            warn_kind(name, "unknown-attribute", "unknown attribute '%.*s' ignored", name->len, name->loc);
        if (tok_equal(tok, "(")) {                  /* arguments: skipped, balanced */
            int depth = 0;
            do {
                if (tok_equal(tok, "("))
                    depth++;
                else if (tok_equal(tok, ")"))
                    depth--;
                tok = tok->next;
            } while (depth > 0 && tok->kind != TK_EOF);
        }
    }
    if (tok_equal(tok, "]") && tok_equal(tok->next, "]"))
        return tok->next->next;
    error_tok(tok, "expected ']]' at the end of the attribute list");
    return tok_equal(tok, "]") ? tok->next : tok;
}

void skip_attributes(Token **rest, Token *tok)
{
    while (tok_equal(tok, "__attribute__") || tok_equal(tok, "__attribute") || tok_equal(tok, "__extension__") ||
           (tok_equal(tok, "[") && tok_equal(tok->next, "["))) {
        int depth = 0;
        if (tok_equal(tok, "[")) {
            tok = std_attribute_list(tok);
            continue;
        }
        if (tok_equal(tok, "__extension__")) {
            tok = tok->next;
            continue;
        }
        tok = tok->next;
        if (!tok_equal(tok, "(")) {
            error_tok(tok, "expected '(' after __attribute__");
            break;
        }
        do {
            if (tok_equal(tok, "("))
                depth++;
            else if (tok_equal(tok, ")"))
                depth--;
            else if (depth == 2 && (tok->kind == TK_IDENT || tok->kind == TK_KEYWORD)) {
                if (note_attribute(tok)) {
                    /* address(N): N is a constant expression */
                    Token *a = tok->next;
                    if (!tok_equal(a, "(")) {
                        error_tok(tok, "'address' needs an argument: address(N)");
                    } else {
                        long long v = const_expr(&a, a->next);
                        if (!tok_equal(a, ")"))
                            error_tok(a, "expected ')' after the address");
                        else
                            a = a->next;
                        if (v < 0 || v > 0x3FFFFF)
                            error_tok(tok, "address %lld is outside RAM (0 .. 0x3FFFFF)", v);
                        pend_attr.has_addr = 1;
                        pend_attr.addr = (long)v;
                    }
                    tok = a;
                    continue;
                }
            }
            tok = tok->next;
        } while (depth > 0 && tok->kind != TK_EOF);
    }
    *rest = tok;
}

/* ----------------------------------------------------------- type names */

/* typeof / typeof_unqual are words only before a '(' (so a variable named typeof still works) */
static int is_typeof_tok(Token *tok)
{
    return tok->kind == TK_IDENT && tok_equal(tok->next, "(") &&
           (tok_equal(tok, "typeof") || tok_equal(tok, "__typeof__") || tok_equal(tok, "__typeof") ||
            tok_equal(tok, "typeof_unqual") || tok_equal(tok, "__typeof_unqual__"));
}

/* C23 constexpr: a word only when a type follows (`constexpr int n = 4;`) */
static int is_constexpr_tok(Token *tok)
{
    Token *n = tok->next;
    if (!(tok->kind == TK_IDENT && tok_equal(tok, "constexpr")))
        return 0;
    if (n->kind != TK_IDENT && n->kind != TK_KEYWORD)
        return 0;
    return tok_equal(n, "static") || tok_equal(n, "auto") || tok_equal(n, "const") || tok_equal(n, "unsigned") ||
           tok_equal(n, "signed") || tok_equal(n, "char") || tok_equal(n, "short") || tok_equal(n, "int") ||
           tok_equal(n, "long") || tok_equal(n, "float") || tok_equal(n, "double") || tok_equal(n, "bool") ||
           tok_equal(n, "_Bool") || tok_equal(n, "register") || tok_equal(n, "typeof") || tok_equal(n, "__typeof__") ||
           tok_equal(n, "enum") || tok_equal(n, "struct") || tok_equal(n, "union") || find_typedef(n) != NULL;
}

int is_typename(Token *tok)
{
    static const char *names[] = {
        "void", "_Bool", "bool", "char", "short", "int", "long", "float", "double", "struct",
        "union", "enum", "typedef", "static", "extern", "_Alignas", "signed", "unsigned",
        "const", "volatile", "auto", "register", "restrict", "__restrict", "__restrict__",
        "_Noreturn", "inline", "__inline", "__inline__", "_Thread_local", "__thread", "_Atomic",
        "embedded", "__attribute__", "__attribute", "__extension__", "__const", "__const__",
        "__volatile__", "__signed__", "__int8", "__int16", NULL
    };
    int i;
    if (tok_equal(tok, "[") && tok_equal(tok->next, "["))
        return 1;                           /* C23 [[attributes]] begin a declaration (an expression cannot start with '[') */
    if (tok->kind == TK_KEYWORD || tok->kind == TK_IDENT) {
        for (i = 0; names[i]; i++)
            if (tok_equal(tok, names[i]))
                return 1;
        if (is_typeof_tok(tok) || is_constexpr_tok(tok))
            return 1;
    }
    return find_typedef(tok) != NULL;
}

/* typeof(expression) / typeof(type-name); the operand is parsed and not evaluated (no code is generated for it) */
static Type *typeof_specifier(Token **rest, Token *tok)
{
    int unqual = tok_equal(tok, "typeof_unqual") || tok_equal(tok, "__typeof_unqual__");
    Type *ty;
    tok = tok_skip(tok->next, "(");
    if (is_typename(tok)) {
        ty = typename_(&tok, tok);
    } else {
        Node *e = expr(&tok, tok);
        ty = e->ty ? e->ty : ty_int;
    }
    *rest = tok_skip(tok, ")");
    if (unqual && (ty->is_const || ty->is_volatile)) {
        Type *c = copy_type(ty);
        c->is_const = c->is_volatile = 0;
        c->cq = NULL;
        ty = c;
    }
    return ty;
}

static Type *struct_union_decl(Token **rest, Token *tok, int is_union);
static Type *enum_specifier(Token **rest, Token *tok);
static Type *type_suffix(Token **rest, Token *tok, Type *ty);

static int implicit_int_ok;         /* set while a file-scope declaration starts: `f(...) { }` has the type int (old C) */

Type *declspec(Token **rest, Token *tok, VarAttr *attr)
{
    enum {
        VOID = 1 << 0, BOOL = 1 << 2, CHAR = 1 << 4, SHORT = 1 << 6, INT = 1 << 8,
        LONG = 1 << 10, FLOAT = 1 << 12, DOUBLE = 1 << 14, OTHER = 1 << 16,
        SIGNED = 1 << 17, UNSIGNED = 1 << 18, INT8 = 1 << 19, INT16 = 1 << 20
    };
    Type *ty = ty_int;
    int counter = 0;
    int is_const = 0, is_volatile = 0;
    Token *start = tok;
    int saw_any = 0;

    while (is_typename(tok)) {
        Type *ty2;
        saw_any = 1;

        if (tok_equal(tok, "typedef") || tok_equal(tok, "static") || tok_equal(tok, "extern") ||
            tok_equal(tok, "inline") || tok_equal(tok, "__inline") || tok_equal(tok, "__inline__") ||
            tok_equal(tok, "_Thread_local") || tok_equal(tok, "__thread") ||
            tok_equal(tok, "embedded") || tok_equal(tok, "_Noreturn")) {
            if (!attr) {
                error_tok(tok, "storage class specifier is not allowed in this context");
            } else {
                if (tok_equal(tok, "typedef")) attr->is_typedef = 1;
                else if (tok_equal(tok, "static")) attr->is_static = 1;
                else if (tok_equal(tok, "extern")) attr->is_extern = 1;
                else if (tok_equal(tok, "embedded")) attr->is_embedded = 1;
                else if (tok_equal(tok, "_Noreturn")) attr->is_noreturn = 1;
                else if (tok_equal(tok, "inline") || tok_equal(tok, "__inline") || tok_equal(tok, "__inline__"))
                    attr->is_inline = 1;
            }
            tok = tok->next;
            continue;
        }

        if (tok_equal(tok, "const") || tok_equal(tok, "__const") || tok_equal(tok, "__const__")) {
            is_const = 1;
            tok = tok->next;
            continue;
        }
        if (tok_equal(tok, "volatile") || tok_equal(tok, "__volatile__")) {
            is_volatile = 1;
            tok = tok->next;
            continue;
        }
        if (tok_equal(tok, "_Atomic") && tok_equal(tok->next, "(")) {
            /* _Atomic(type): the type itself (a word is read and written in one piece) */
            if (counter)
                break;
            tok = tok_skip(tok->next, "(");
            ty = typename_(&tok, tok);
            tok = tok_skip(tok, ")");
            counter += OTHER;
            continue;
        }
        if (is_typeof_tok(tok)) {
            if (counter)
                break;
            ty = typeof_specifier(&tok, tok);
            counter += OTHER;
            continue;
        }
        if (is_constexpr_tok(tok)) {
            if (attr)
                attr->is_constexpr = 1;
            is_const = 1;
            tok = tok->next;
            continue;
        }
        if (tok_equal(tok, "auto") || tok_equal(tok, "register") || tok_equal(tok, "restrict") ||
            tok_equal(tok, "__restrict") || tok_equal(tok, "__restrict__") || tok_equal(tok, "_Atomic") ||
            tok_equal(tok, "__signed__")) {
            if (tok_equal(tok, "__signed__"))
                counter += SIGNED;
            tok = tok->next;
            continue;
        }
        if (tok_equal(tok, "__attribute__") || tok_equal(tok, "__attribute") || tok_equal(tok, "__extension__") ||
            (tok_equal(tok, "[") && tok_equal(tok->next, "["))) {
            skip_attributes(&tok, tok);
            continue;
        }
        if (tok_equal(tok, "_Alignas")) {
            /* every object is a whole number of words: the alignment is checked (a type or a constant) and ignored */
            tok = tok_skip(tok->next, "(");
            if (is_typename(tok))
                (void)typename_(&tok, tok);
            else {
                long long v = const_expr(&tok, tok);
                if (v < 0)
                    error_tok(tok, "negative alignment");
            }
            tok = tok_skip(tok, ")");
            continue;
        }

        /* user-defined and tagged types */
        ty2 = find_typedef(tok);
        if (tok_equal(tok, "struct") || tok_equal(tok, "union") || tok_equal(tok, "enum") || ty2) {
            if (counter)
                break;
            if (tok_equal(tok, "struct"))
                ty = struct_union_decl(&tok, tok->next, 0);
            else if (tok_equal(tok, "union"))
                ty = struct_union_decl(&tok, tok->next, 1);
            else if (tok_equal(tok, "enum"))
                ty = enum_specifier(&tok, tok->next);
            else {
                ty = ty2;
                if (!find_var(tok))             /* no typedef: the tag itself is used as a type name (C++, and the stock headers) */
                    warn_tag_as_type(tok);
                tok = tok->next;
            }
            counter += OTHER;
            continue;
        }

        if (tok_equal(tok, "void")) counter += VOID;
        else if (tok_equal(tok, "_Bool") || tok_equal(tok, "bool")) counter += BOOL;
        else if (tok_equal(tok, "char")) counter += CHAR;
        else if (tok_equal(tok, "short")) counter += SHORT;
        else if (tok_equal(tok, "int")) counter += INT;
        else if (tok_equal(tok, "long")) counter += LONG;
        else if (tok_equal(tok, "float")) counter += FLOAT;
        else if (tok_equal(tok, "double")) counter += DOUBLE;
        else if (tok_equal(tok, "__int8")) counter += INT8;
        else if (tok_equal(tok, "__int16")) counter += INT16;
        else if (tok_equal(tok, "signed")) counter |= SIGNED;
        else if (tok_equal(tok, "unsigned")) counter |= UNSIGNED;
        else {
            error_tok(tok, "unexpected token in declaration specifiers");
            tok = tok->next;
            continue;
        }

        switch (counter) {
        case VOID:
            ty = ty_void;
            break;
        case BOOL:
            ty = ty_bool;
            break;
        case SIGNED + CHAR:
            ty = ty_int8;               /* explicit `signed char` wraps and sign-extends like int8_t; plain char stays a word */
            break;
        case SHORT: case SHORT + INT: case SIGNED + SHORT: case SIGNED + SHORT + INT:
            ty = ty_int16;              /* likewise short (int16_t) */
            break;
        case INT: case SIGNED: case SIGNED + INT:
            ty = ty_int;
            break;
        case CHAR:
            ty = ty_spelled(ty_int, SP_CHAR);
            break;
        case LONG: case LONG + INT: case SIGNED + LONG: case SIGNED + LONG + INT:
            ty = ty_spelled(ty_int, SP_LONG);
            break;
        case LONG + LONG: case LONG + LONG + INT: case SIGNED + LONG + LONG: case SIGNED + LONG + LONG + INT:
            ty = ty_spelled(ty_int, SP_LLONG);
            break;
        case UNSIGNED + CHAR:
            ty = ty_uint8;              /* unsigned char is uint8_t */
            break;
        case UNSIGNED + SHORT: case UNSIGNED + SHORT + INT:
            ty = ty_uint16;
            break;
        case UNSIGNED:
        case UNSIGNED + INT:
            ty = ty_uint;
            break;
        case UNSIGNED + LONG: case UNSIGNED + LONG + INT:
            ty = ty_spelled(ty_uint, SP_LONG);
            break;
        case UNSIGNED + LONG + LONG: case UNSIGNED + LONG + LONG + INT:
            ty = ty_spelled(ty_uint, SP_LLONG);
            break;
        case INT8: case SIGNED + INT8:
            ty = ty_int8;
            break;
        case UNSIGNED + INT8:
            ty = ty_uint8;
            break;
        case INT16: case SIGNED + INT16:
            ty = ty_int16;
            break;
        case UNSIGNED + INT16:
            ty = ty_uint16;
            break;
        case FLOAT:
            ty = ty_float;
            break;
        case DOUBLE:
            ty = ty_spelled(ty_float, SP_DOUBLE);
            break;
        case LONG + DOUBLE:
            ty = ty_spelled(ty_float, SP_LDOUBLE);
            break;
        default:
            if (counter & OTHER)
                break;
            error_tok(tok, "invalid type specifier combination");
            ty = ty_int;
            break;
        }
        if (!opt_ll64 && ((counter & ~(SIGNED | UNSIGNED)) == (LONG + LONG) || (counter & ~(SIGNED | UNSIGNED)) == (LONG + LONG + INT)))
            warn_once(tok, "long-long", "'long long' is a 32-bit word on Vircon32");
        tok = tok->next;
    }

    if (!saw_any) {
        if (implicit_int_ok && tok->kind == TK_IDENT && tok_equal(tok->next, "(")) {
            warn_kind(tok, "implicit-int", "'%.*s' has no return type, 'int' assumed", tok->len, tok->loc);
            ty = ty_int;
        } else {
            error_tok(start, "expected a type");
        }
    }
    if (is_const || is_volatile) {
        ty = qualify(ty, is_const, is_volatile);
        if (attr) {
            attr->is_const = is_const;
            attr->is_volatile = is_volatile;
        }
    }
    *rest = tok;
    return ty;
}

/* ----------------------------------------------------------- declarators */

/* the token after a parameter list says whether it can be a definition's (names needed) or not */
static int is_proto_end(Token *t)
{
    return tok_equal(t, ";") || tok_equal(t, ",") || tok_equal(t, "=");
}

static Type *func_params(Token **rest, Token *tok, Type *ret)
{
    Type head, *cur = &head;
    Type *fn;
    int variadic = 0;
    int oldstyle = 0;

    memset(&head, 0, sizeof head);
    if (tok_equal(tok, "void") && tok_equal(tok->next, ")")) {
        *rest = tok->next->next;
        if (cur_arena == arena_permanent() && is_proto_end(*rest))
            return intern_func(ret, NULL, 0, 0);
        fn = func_type(ret);
        return fn;
    }
    if (tok_equal(tok, ")")) {
        *rest = tok->next;
        if (cur_arena == arena_permanent() && is_proto_end(*rest))
            return intern_func(ret, NULL, 0, 1);
        fn = func_type(ret);
        fn->is_oldstyle = 1;
        return fn;
    }
    if (tok->kind == TK_IDENT && !is_typename(tok) && (tok_equal(tok->next, ",") || tok_equal(tok->next, ")"))) {
        /* K&R: a list of names; their types come from the declarations between ')' and '{' */
        while (!tok_equal(tok, ")")) {
            Type *p;
            if (cur != &head)
                tok = tok_skip(tok, ",");
            if (tok->kind != TK_IDENT) {
                error_tok(tok, "expected a parameter name");
                break;
            }
            p = copy_type(ty_int);
            p->name = keep_token(tok);
            p->next = NULL;
            cur = cur->next = p;
            tok = tok->next;
        }
        *rest = tok_skip(tok, ")");
        fn = func_type(ret);
        fn->params = head.next;
        fn->is_knr = 1;
        fn->is_oldstyle = 1;            /* callers see no prototype: no argument count check */
        return fn;
    }
    {
        Type *stack_tys[24];
        Token *stack_names[24];
        Type **tys = stack_tys;
        Token **names = stack_names;
        int n = 0, cap = 24, proto, k;
        Type *next = NULL;
        while (!tok_equal(tok, ")")) {
            Type *ty2;
            Token *name;
            VarAttr a;
            if (n)
                tok = tok_skip(tok, ",");
            if (tok_equal(tok, "...")) {
                variadic = 1;
                tok = tok->next;
                break;
            }
            memset(&a, 0, sizeof a);
            ty2 = declspec(&tok, tok, &a);
            ty2 = type_prefix(&tok, tok, ty2);
            ty2 = declarator(&tok, tok, ty2, &name);
            skip_attributes(&tok, tok);
            if (ty2->kind == TY_ARRAY)
                ty2 = pointer_to(ty2->base);
            else if (ty2->kind == TY_FUNC)
                ty2 = pointer_to(ty2);
            else if (ty2->kind == TY_VOID) {
                error_tok(name ? name : tok, "parameter has incomplete type 'void'");
                ty2 = ty_int;
            }
            if (n == cap) {
                Type **nt = xalloc(sizeof(Type *) * (size_t)cap * 2);
                Token **nn = xalloc(sizeof(Token *) * (size_t)cap * 2);
                memcpy(nt, tys, sizeof(Type *) * (size_t)n);
                memcpy(nn, names, sizeof(Token *) * (size_t)n);
                tys = nt;
                names = nn;
                cap *= 2;
            }
            tys[n] = ty2;
            names[n] = name;
            n++;
        }
        *rest = tok_skip(tok, ")");
        (void)oldstyle;
        /* The names are for the parameter objects of a definition.  A list followed by ';' ',' or '=' is a prototype
         * (or a function pointer): its names would only be Tokens kept for the whole run, a header's hundreds of them,
         * and its list can be shared with the others that end the same way (VM-6). */
        proto = is_proto_end(*rest);
        for (k = n - 1; k >= 0; k--) {
            Type *node;
            if (proto && cur_arena == arena_permanent()) {
                node = intern_param(tys[k], next);
            } else {
                node = copy_type(tys[k]);
                node->name = proto ? NULL : keep_token(names[k]);
                node->next = next;
            }
            next = node;
        }
        head.next = next;
    }
    if (cur_arena == arena_permanent() && is_proto_end(*rest))
        return intern_func(ret, head.next, variadic, 0);
    fn = func_type(ret);
    fn->params = head.next;
    fn->is_variadic = variadic;
    return fn;
}

static int array_len_expr(Token **rest, Token *tok, int *len)
{
    /* tok is after '[' ; returns 0 for [] */
    while (tok_equal(tok, "static") || tok_equal(tok, "const") || tok_equal(tok, "restrict") ||
           tok_equal(tok, "__restrict") || tok_equal(tok, "volatile"))
        tok = tok->next;
    if (tok_equal(tok, "]")) {
        *rest = tok->next;
        *len = -1;
        return 0;
    }
    {
        long long v = const_expr(&tok, tok);
        if (v < 0) {
            error_tok(tok, "array size is negative");
            v = 0;
        }
        *len = (int)v;
    }
    *rest = tok_skip(tok, "]");
    return 1;
}

static Type *type_suffix(Token **rest, Token *tok, Type *ty)
{
    if (tok_equal(tok, "("))
        return func_params(rest, tok->next, ty);
    if (tok_equal(tok, "[")) {
        int len;
        Token *start = tok;
        Type *inner;
        array_len_expr(&tok, tok->next, &len);
        inner = type_suffix(rest, tok, ty);
        if (inner->kind == TY_FUNC)
            error_tok(start, "array of functions is not allowed");
        if (inner->kind == TY_VOID)
            error_tok(start, "array of void is not allowed");
        if (inner->kind == TY_ARRAY && inner->array_len < 0)
            error_tok(start, "array has incomplete element type");
        return array_of(inner, len);
    }
    *rest = tok;
    return ty;
}

static int starts_prefix_func(Token *tok)
{
    /* tok is '(' : a Vircon-style function type has a type (or nothing) inside */
    Token *t = tok->next;
    if (tok_equal(t, ")"))
        return 1;
    if (tok_equal(t, "..."))
        return 1;
    return is_typename(t);
}

/* Apply the "type first" abstract declarator spellings:  int[4]  int(int)*  ... */
Type *type_prefix(Token **rest, Token *tok, Type *ty)
{
    for (;;) {
        if (tok_equal(tok, "*")) {
            tok = tok->next;
            ty = pointer_to(ty);
            for (;;) {
                if (tok_equal(tok, "const") || tok_equal(tok, "__const")) {
                    ty = qualify(ty, 1, 0);
                    tok = tok->next;
                } else if (tok_equal(tok, "volatile") || tok_equal(tok, "restrict") ||
                           tok_equal(tok, "__restrict") || tok_equal(tok, "__restrict__") ||
                           tok_equal(tok, "_Atomic")) {
                    tok = tok->next;
                } else
                    break;
            }
            continue;
        }
        if (tok_equal(tok, "[")) {
            /* the declaration's name follows, so this is the prefix spelling */
            int len;
            Token *start = tok;
            Type *inner;
            array_len_expr(&tok, tok->next, &len);
            if (tok_equal(tok, "[")) {
                Token *t2 = tok;
                inner = type_prefix(&t2, tok, ty);       /* int[2][3] : dims group right to left */
                /* type_prefix would also swallow trailing '*' or '(' parts; undo that by
                 * only taking consecutive '[' groups here */
                (void)inner;
            }
            {
                int dims[16], nd = 0, i;
                Type *t = ty;
                dims[nd++] = len;
                while (tok_equal(tok, "[") && nd < 16) {
                    int l2;
                    array_len_expr(&tok, tok->next, &l2);
                    dims[nd++] = l2;
                }
                for (i = nd - 1; i >= 0; i--) {
                    if (t->kind == TY_ARRAY && t->array_len < 0)
                        error_tok(start, "array has incomplete element type");
                    t = array_of(t, dims[i]);
                }
                ty = t;
            }
            continue;
        }
        if (tok_equal(tok, "(") && starts_prefix_func(tok)) {
            ty = func_params(&tok, tok->next, ty);
            continue;
        }
        break;
    }
    *rest = tok;
    return ty;
}

Type *declarator(Token **rest, Token *tok, Type *ty, Token **name_out)
{
    Token *name = NULL;
    *name_out = NULL;

    for (;;) {
        if (tok_equal(tok, "*")) {
            ty = pointer_to(ty);
            tok = tok->next;
            for (;;) {
                if (tok_equal(tok, "const") || tok_equal(tok, "__const")) {
                    ty = qualify(ty, 1, 0);
                    tok = tok->next;
                } else if (tok_equal(tok, "volatile") || tok_equal(tok, "restrict") ||
                           tok_equal(tok, "__restrict") || tok_equal(tok, "__restrict__") ||
                           tok_equal(tok, "_Atomic")) {
                    tok = tok->next;
                } else if (tok_equal(tok, "__attribute__")) {
                    skip_attributes(&tok, tok);
                } else
                    break;
            }
            continue;
        }
        break;
    }

    if (tok_equal(tok, "(")) {
        /* nested declarator: find where it ends by matching parentheses (parsing it to find out would double the work
         * at every level of nesting: 2^depth), then parse it with the type that the suffix builds */
        Token *start = tok;
        Token *t;
        int depth = 0;
        Type *r;
        for (t = start->next; t->kind != TK_EOF; t = t->next) {
            if (tok_equal(t, "("))
                depth++;
            else if (tok_equal(t, ")") && depth-- == 0)
                break;
        }
        tok = tok_skip(t, ")");
        ty = type_suffix(rest, tok, ty);
        r = declarator(&tok, start->next, ty, name_out);
        return r;
    }

    if (tok->kind == TK_IDENT) {
        name = tok;
        tok = tok->next;
    }
    skip_attributes(&tok, tok);
    *name_out = name;
    return type_suffix(rest, tok, ty);
}

Type *typename_(Token **rest, Token *tok)
{
    Type *ty;
    Token *name;
    ty = declspec(&tok, tok, NULL);
    ty = type_prefix(&tok, tok, ty);
    ty = declarator(&tok, tok, ty, &name);
    if (name)
        error_tok(name, "unexpected name in type");
    *rest = tok;
    return ty;
}

/* ------------------------------------------------------- struct / union */

static void struct_members(Token **rest, Token *tok, Type *ty)
{
    Member head, *cur = &head;
    memset(&head, 0, sizeof head);

    while (!tok_equal(tok, "}")) {
        VarAttr attr;
        Type *basety;
        int first = 1;
        if (tok->kind == TK_EOF)
            fatal_tok(tok, "unterminated struct or union");
        if (tok_equal(tok, "_Static_assert") || (tok_equal(tok, "static_assert") && tok_equal(tok->next, "("))) {
            long long v;
            tok = tok_skip(tok->next, "(");
            v = const_expr(&tok, tok);
            if (!v)
                error_tok(tok, "static assertion failed");
            while (!tok_equal(tok, ")") && tok->kind != TK_EOF)
                tok = tok->next;
            tok = tok_skip(tok, ")");
            tok = tok_skip(tok, ";");
            continue;
        }
        memset(&attr, 0, sizeof attr);
        basety = declspec(&tok, tok, &attr);

        /* anonymous struct / union member */
        if (is_aggregate(basety) && tok_equal(tok, ";")) {
            Member *mem = xalloc(sizeof(Member));
            mem->ty = basety;
            mem->tok = keep_token(tok);
            cur = cur->next = mem;
            tok = tok->next;
            continue;
        }

        while (!tok_equal(tok, ";")) {
            Member *mem;
            Token *name;
            Type *mty;
            if (!first)
                tok = tok_skip(tok, ",");
            mty = list_prefix(&tok, tok, &basety, first);
            first = 0;
            mty = declarator(&tok, tok, mty, &name);
            skip_attributes(&tok, tok);
            if (tok_equal(tok, ":")) {
                /* bit-field: stored as a whole word */
                (void)const_expr(&tok, tok->next);
                warn_once(tok, "bitfield", "bit-fields are stored as whole words; widths are not enforced");
            }
            mem = xalloc(sizeof(Member));
            mem->ty = mty;
            mem->tok = keep_token(name);
            mem->name = name ? tok_str(name) : NULL;
            if (!name && !is_aggregate(mty)) {
                if (!mty->is_incomplete)
                    error_tok(tok, "declaration does not declare anything");
                continue;
            }
            cur = cur->next = mem;
        }
        tok = tok_skip(tok, ";");
    }

    /* flexible array member: last, incomplete array */
    if (cur != &head && cur->ty->kind == TY_ARRAY && cur->ty->array_len < 0) {
        cur->ty = array_of(cur->ty->base, 0);
        ty->is_flexible = 1;
    }
    *rest = tok->next;
    ty->members = head.next;
}

static void layout_struct(Type *ty, int is_union)
{
    int off = 0;
    int maxsz = 0;
    Member *m;
    for (m = ty->members; m; m = m->next) {
        if (m->ty->is_incomplete && !(m->ty->kind == TY_ARRAY))
            error_tok(m->tok, "member has incomplete type");
        if (m->ty->kind == TY_VOID)
            error_tok(m->tok, "member declared void");
        if (is_union) {
            m->offset = 0;
            if (m->ty->size > maxsz)
                maxsz = m->ty->size;
        } else {
            m->offset = off;
            off = m->ty->size > 0x7fffffff - off ? 0x7fffffff : off + m->ty->size;     /* saturate */
        }
    }
    ty->size = is_union ? maxsz : off;
    ty->is_incomplete = 0;
    complete_qualified(ty);
}

static Type *struct_union_decl(Token **rest, Token *tok, int is_union)
{
    Token *tag = NULL;
    Type *ty;

    skip_attributes(&tok, tok);
    if (tok->kind == TK_IDENT) {
        tag = tok;
        tok = tok->next;
    }
    skip_attributes(&tok, tok);

    if (tag && !tok_equal(tok, "{")) {
        /* reference or forward declaration */
        Type *ty2;
        if (tok_equal(tok, ";"))
            ty2 = find_tag_here(tag);       /* struct S;  declares in this scope */
        else
            ty2 = find_tag(tag);
        if (ty2) {
            if ((ty2->kind == TY_UNION) != is_union && ty2->kind != TY_ENUM)
                error_tok(tag, "'%.*s' defined as wrong kind of tag", tag->len, tag->loc);
            *rest = tok;
            return ty2;
        }
        ty = struct_type();
        ty->kind = is_union ? TY_UNION : TY_STRUCT;
        ty->tag = tok_str(tag);
        push_tag_scope(tag, ty);
        *rest = tok;
        return ty;
    }

    tok = tok_skip(tok, "{");
    ty = struct_type();
    ty->kind = is_union ? TY_UNION : TY_STRUCT;
    if (tag)
        ty->tag = tok_str(tag);
    else
        ty->tag = NULL;

    /* a tag is visible inside its own body (self-referential members) */
    if (tag) {
        Type *prev = find_tag_here(tag);
        if (prev && prev->is_incomplete) {
            /* complete the forward-declared type in place */
            Type tmp;
            Type *pcq, *pptr;
            struct_members(rest, tok, ty);
            layout_struct(ty, is_union);
            pcq = prev->cq;             /* made while the members were read (`const struct S *` inside S): the copy below must not lose them */
            pptr = prev->ptr;
            tmp = *ty;
            *prev = tmp;
            prev->kind = is_union ? TY_UNION : TY_STRUCT;
            prev->cq = pcq;
            prev->ptr = pptr;
            complete_qualified(prev);
            return prev;
        }
        if (prev)
            error_tok(tag, "redefinition of '%.*s'", tag->len, tag->loc);
        push_tag_scope(tag, ty);
    }
    struct_members(rest, tok, ty);
    layout_struct(ty, is_union);
    return ty;
}

static Type *enum_specifier(Token **rest, Token *tok)
{
    Type *ty;
    Token *tag = NULL;
    long long val = 0;
    int first = 1;

    skip_attributes(&tok, tok);
    if (tok->kind == TK_IDENT) {
        tag = tok;
        tok = tok->next;
    }
    if (tok_equal(tok, ":") && is_typename(tok->next)) {
        /* C23: enum E : unsigned char { ... }  The enumerators are ints and the enum is one word either way, so the
         * underlying type is only checked to be a type. */
        Type *under = typename_(&tok, tok->next);
        if (!is_integer(under))
            error_tok(tok, "the underlying type of an enumeration must be an integer type");
    }
    if (tag && !tok_equal(tok, "{")) {
        Type *ty2 = find_tag(tag);
        if (!ty2) {
            /* forward reference to an enum: treat as an int-like enum */
            ty2 = enum_type();
            push_tag_scope(tag, ty2);
        } else if (ty2->kind != TY_ENUM) {
            error_tok(tag, "'%.*s' defined as wrong kind of tag", tag->len, tag->loc);
        }
        *rest = tok;
        return ty2;
    }

    tok = tok_skip(tok, "{");
    ty = tag ? find_tag_here(tag) : NULL;
    if (!ty || ty->kind != TY_ENUM) {
        ty = enum_type();
        if (tag)
            push_tag_scope(tag, ty);
    }
    while (!tok_equal(tok, "}")) {
        VarScope *sc;
        char *name;
        if (!first) {
            tok = tok_skip(tok, ",");
            if (tok_equal(tok, "}"))
                break;
        }
        first = 0;
        if (tok->kind != TK_IDENT) {
            if (tok->kind == TK_EOF)
                fatal_tok(tok, "expected '}' to end the enumeration");
            error_tok(tok, "expected an enumerator name");
            tok = tok->next;
            continue;
        }
        name = tok_str(tok);
        tok = tok->next;
        skip_attributes(&tok, tok);
        if (tok_equal(tok, "="))
            val = const_expr(&tok, tok->next);
        sc = push_scope(name);
        sc->enum_ty = ty;
        sc->enum_val = val;
        val++;
    }
    *rest = tok->next;
    return ty;
}

/* ------------------------------------------------------- declarations */

int is_const_object(Type *ty)
{
    while (ty->kind == TY_ARRAY)
        ty = ty->base;
    return ty->is_const && !ty->is_volatile;
}

/* A call to an undeclared function: `int f()` declared at file scope (as C89 does), so that a definition later in the
 * unit - static or not - is the same function, and a second call sees the declaration. */
Obj *declare_implicit_function(Token *tok)
{
    Scope *saved = scope;
    Type *fty = func_type(ty_int);
    Obj *fn;
    fty->is_oldstyle = 1;
    scope = file_scope;
    fn = new_gvar(tok_str(tok), fty, 0);
    scope = saved;
    fn->is_function = 1;
    fn->is_extern = 1;
    fn->tok = tok;
    return fn;
}

static void merge_decl(Obj *old, Type *ty, VarAttr *attr, Token *tok)
{
    /* complete an incomplete array, or take a prototype's parameters */
    if (old->ty->kind == TY_ARRAY && old->ty->array_len < 0 && ty->kind == TY_ARRAY && ty->array_len >= 0)
        old->ty = ty;
    else if (old->ty->kind == TY_FUNC && ty->kind == TY_FUNC) {
        if (old->ty->is_oldstyle && !ty->is_oldstyle)
            old->ty = ty;
        else if (!is_compatible(old->ty, ty))
            warn_kind(tok, "conflicting-types", "conflicting types for '%s'", old->name);
        else if (old->ty->params == NULL && ty->params)
            old->ty = ty;
    } else if (!is_compatible(old->ty, ty)) {
        if (!(old->ty->kind == TY_ARRAY && ty->kind == TY_ARRAY && is_compatible(old->ty->base, ty->base)))
            warn_kind(tok, "conflicting-types", "conflicting types for '%s'", old->name);
    }
    if (attr->is_static)
        old->is_static = 1;
    if (attr->is_inline)
        old->is_inline = 1;
}

/* The function (kind 1), the variable the deadline lives in (0) or the compiler's own counter (2) of --yield-points:
 * found by name, or declared here (a counter is a tentative definition, which the link merges). */
static Obj *yield_symbol(const char *name, int kind)
{
    VarScope *vs = map_get(&file_scope->vars, (char *)name);
    Scope *saved = scope;
    Obj *o;
    if (vs && vs->var && !vs->var->is_local)
        return vs->var;
    scope = file_scope;
    o = new_gvar(name, kind == 1 ? func_type(ty_void) : ty_int, 0);
    scope = saved;
    o->is_function = kind == 1;
    if (kind == 2) {
        o->is_definition = o->is_tentative = 1;
    } else {
        o->is_extern = 1;
    }
    o->line = 0;
    return o;
}

/* --long-long=64: a function of the run-time library libv32ll (parse_wide.c), found by name or declared here with type fty */
Obj *helper_symbol(const char *name, Type *fty)
{
    VarScope *vs = map_get(&file_scope->vars, (char *)name);
    Scope *saved = scope;
    Arena *sv;
    Obj *o;
    if (vs && vs->var && !vs->var->is_local && vs->var->is_function)
        return vs->var;
    sv = perm_enter();
    scope = file_scope;
    o = new_gvar(name, fty, 0);
    scope = saved;
    o->is_function = 1;
    o->is_extern = 1;
    o->line = 0;
    perm_leave(sv);
    return o;
}

/* C23 constexpr: an initializer is required; an integer object's value is remembered for constant expressions
 * (array bounds, case labels, enumerators, static initializers).  tok is at the '=' (or wherever the declarator ended). */
static void constexpr_note(VarAttr *attr, Obj *var, Token *tok, Token *name)
{
    if (!attr->is_constexpr)
        return;
    if (!tok_equal(tok, "=")) {
        error_tok(name, "constexpr object '%.*s' needs an initializer", name->len, name->loc);
        return;
    }
    if (is_integer(var->ty) && !tok_equal(tok->next, "{")) {
        Token *probe = tok->next;
        var->cval = const_expr(&probe, probe);
        var->has_cval = 1;
    }
}

/* Declares (or re-declares) a file-scope function or variable. */
static Obj *declare_global(Token *nametok, Type *ty, VarAttr *attr)
{
    char *name = tok_str(nametok);
    VarScope *vs = map_get(&file_scope->vars, name);
    Obj *o;

    if (vs && vs->var && !vs->var->is_local) {
        o = vs->var;
        merge_decl(o, ty, attr, nametok);
        if (!o->is_static && attr->is_static && o->is_definition)
            o->is_static = 1;
        apply_pending_attrs(o);
        if (attr->is_noreturn)
            o->is_noreturn = 1;
        return o;
    }
    {
        Scope *saved = scope;
        scope = file_scope;
        o = new_gvar(name, ty, attr->is_static);
        scope = saved;
    }
    o->tok = keep_token(nametok);
    o->is_function = ty->kind == TY_FUNC;
    o->is_inline = attr->is_inline;
    o->is_header = nametok->file && nametok->file->is_header;
    o->src_file = nametok->file ? nametok->file->name : NULL;
    o->line = nametok->line;
    apply_pending_attrs(o);
    o->is_noreturn |= attr->is_noreturn;
    return o;
}

/* `embedded T name[] = "file";` -- the file as ROM words (lookup rules: cpp_find_data_file; docs/TOOLS.md).
 * Every failure leaves the variable a usable one-word array, so that nothing after it reports a second, misleading error. */
static void embedded_data(Token **rest, Token *tok, Obj *var)
{
    char *fname;
    char *path;
    Buf nb;
    Vec searched;
    FILE *fp;
    long sz;
    int words, given = -1;
    Type *elem = var->ty;
    memset(&nb, 0, sizeof nb);
    memset(&searched, 0, sizeof searched);
    *rest = tok->next;
    while (elem->kind == TY_ARRAY && elem->base)        /* embedded int[2][3] m = "f": the elements are the innermost ones */
        elem = elem->base;
    if (var->ty->kind == TY_ARRAY)
        given = var->ty->base && var->ty->base->kind == TY_ARRAY ? var->ty->size : var->ty->array_len;
    if (var->ty->kind != TY_ARRAY || !var->ty->base || elem == var->ty || elem->size != 1) {
        error_tok(tok, "an embedded variable must be an array of one-word elements (int, float, ...)");
        var->ty = array_of(ty_int, 1);
        return;
    }
    if (tok->kind != TK_STR) {
        error_tok(tok, "expected a file name string after '=' in an embedded declaration");
        if (given < 0) var->ty = array_of(var->ty->base, 1);
        return;
    }
    {
        int i;
        for (i = 0; i < tok->slen; i++)
            buf_putc(&nb, tok->sdata[i]);
    }
    fname = buf_take(&nb);
    path = cpp_find_data_file(fname, 1, tok->file ? tok->file->name : NULL, &searched);
    if (!path) {
        error_tok(tok, "cannot open embedded file \"%s\" (searched %s)", fname, cpp_dir_list(&searched));
        if (given < 0) var->ty = array_of(var->ty->base, 1);
        return;
    }
    fp = fopen(path, "rb");
    if (!fp) {
        error_tok(tok, "cannot open embedded file \"%s\"", path);
        if (given < 0) var->ty = array_of(var->ty->base, 1);
        return;
    }
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fclose(fp);
    if (sz < 0 || sz > 0x7ffffff0L) {           /* a directory (ftell gives LONG_MAX) or an unseekable file */
        error_tok(tok, "cannot read embedded file \"%s\"", path);
        if (given < 0) var->ty = array_of(var->ty->base, 1);
        return;
    }
    dep_add(path);
    words = (int)((sz + 3) / 4);
    if (words == 0) {
        error_tok(tok, "embedded file \"%s\" is empty", fname);
        if (given < 0) var->ty = array_of(var->ty->base, 1);
        return;
    }
    if (given < 0) {
        var->ty = array_of(var->ty->base, words);
    } else if (given < words) {
        error_tok(tok, "embedded file \"%s\" is %d words, too big for an array of %d (it would be cut off)", fname, words, given);
        return;
    }
    var->is_embedded = 1;
    var->is_const_data = 1;
    var->is_definition = 1;
    var->embed_path = fname;
    var->embed_resolved = path;
    var->embed_words = words;
}

static void global_variable(Token **rest, Token *tok, Type *basety, VarAttr *attr)
{
    int first = 1;
    while (!tok_equal(tok, ";")) {
        Type *ty;
        Token *name;
        Obj *var;
        if (!first)
            tok = tok_skip(tok, ",");
        ty = list_prefix(&tok, tok, &basety, first);
        first = 0;
        ty = declarator(&tok, tok, ty, &name);
        skip_attributes(&tok, tok);
        if (!name) {
            error_tok(tok, "variable name omitted");
            break;
        }
        if (ty->kind == TY_VOID) {
            error_tok(name, "variable '%.*s' declared void", name->len, name->loc);
            ty = ty_int;
        }

        var = declare_global(name, ty, attr);
        var->is_extern = attr->is_extern && !tok_equal(tok, "=");
        if (attr->is_embedded) {
            if (!tok_equal(tok, "=")) {
                error_tok(tok, "an embedded declaration needs '= \"file\"'");
            } else {
                embedded_data(&tok, tok->next, var);
                continue;
            }
        }
        constexpr_note(attr, var, tok, name);
        if (var->has_fixed_addr && tok_equal(tok, "="))
            error_tok(tok, "'%s' is at a fixed address and cannot have an initializer", var->name);
        if (tok_equal(tok, "=")) {
            if (var->is_definition && !var->is_tentative)
                error_tok(name, "redefinition of '%s'", var->name);
            var->is_definition = 1;
            var->is_tentative = 0;
            current_init_obj = var;
            cur_off = max_off = 0;      /* temporaries: in the frame of __v32_dyninit, if it is one that runs */
            gvar_initializer(&tok, tok->next, var);
            current_init_obj = NULL;
            if (is_const_object(var->ty) && !opt_stock_dialect)    /* (stock: const data stays in RAM) */
                var->is_const_data = 1;
            continue;
        }
        if (!attr->is_extern) {
            if (var->ty->is_incomplete && !is_pointer(var->ty))
                error_tok(name, "variable '%s' has incomplete type", var->name);
            if (!var->is_definition) {
                var->is_definition = 1;
                var->is_tentative = 1;
            }
            if (var->ty->kind == TY_ARRAY && var->ty->array_len < 0) {
                /* tentative array of unknown size defaults to one element */
                var->ty = array_of(var->ty->base, 1);
            }
        }
    }
    *rest = tok_skip(tok, ";");
}

static void resolve_gotos(void)
{
    Node *g;
    for (g = pending_gotos; g; g = g->goto_next) {
        Node *l;
        for (l = pending_labels; l; l = l->goto_next) {
            if (!strcmp(g->label, l->label)) {
                g->unique_label = l->unique_label;
                /* a goto written after its label jumps backwards: that label is a place to yield */
                if (g->tok->line > l->tok->line || (g->tok->line == l->tok->line && g->tok->col > l->tok->col))
                    l->backward_target = 1;
                break;
            }
        }
        if (!g->unique_label)
            error_tok(g->tok->next, "use of undeclared label '%s'", g->label);
    }
    pending_gotos = pending_labels = NULL;
}

void register_goto(Node *g)
{
    g->goto_next = pending_gotos;
    pending_gotos = g;
}

void register_label(Node *l)
{
    l->goto_next = pending_labels;
    pending_labels = l;
}

/* The declarations of a K&R definition:  int a; char *b, c;  up to the '{'.  Parameters that are not declared stay int. */
static void knr_declarations(Token **rest, Token *tok, Type *fty)
{
    while (!tok_equal(tok, "{") && tok->kind != TK_EOF) {
        VarAttr a;
        Type *basety;
        int first = 1;
        if (!is_typename(tok)) {
            error_tok(tok, "expected a declaration of a parameter, or the function body");
            break;
        }
        memset(&a, 0, sizeof a);
        basety = declspec(&tok, tok, &a);
        while (!tok_equal(tok, ";") && tok->kind != TK_EOF) {
            Type *t, *p;
            Token *pname;
            if (!first)
                tok = tok_skip(tok, ",");
            t = list_prefix(&tok, tok, &basety, first);
            first = 0;
            t = declarator(&tok, tok, t, &pname);
            skip_attributes(&tok, tok);
            if (!pname) {
                error_tok(tok, "parameter name omitted");
                break;
            }
            if (t->kind == TY_ARRAY)
                t = pointer_to(t->base);
            else if (t->kind == TY_FUNC)
                t = pointer_to(t);
            for (p = fty->params; p; p = p->next)
                if (p->name && p->name->len == pname->len && !strncmp(p->name->loc, pname->loc, (size_t)pname->len))
                    break;
            if (!p) {
                error_tok(pname, "'%.*s' is declared as a parameter but is not in the parameter list", pname->len, pname->loc);
            } else {
                Type *np = copy_type(t), *nx = p->next;
                Token *nm = p->name;
                *p = *np;
                p->name = nm;
                p->next = nx;
            }
        }
        tok = tok_skip(tok, ";");
    }
    *rest = tok;
}

/* The function is parsed (VM-3): with -c, generate its code now and release its AST, its local objects and the
 * generator's temporaries.  What stays: the global Obj with its code, references and flags.  The body becomes a
 * placeholder node because the linker and the object writer only ask whether there is one. */
static Node *body_placeholder(void)
{
    static Node *n;
    if (!n)
        n = xalloc(sizeof(Node));       /* permanent (cur_arena is) */
    return n;
}

static void finish_region(Obj *fn, ArenaMark region)
{
    if (!opt_release_functions) {
        fn_arena_on = 0;
        return;
    }
    if (fn && !error_count) {
        Arena *save = cur_arena;
        char *text;
        cur_arena = &fn_arena;
        gen_function_text(fn);
        cur_arena = save;
        text = fn->asm_text;
        fn->asm_len = (int)strlen(text);
        fn->asm_packed = text_pack(text, fn->asm_len);          /* permanent copy, four characters to a word */
        fn->asm_text = NULL;
    }
    if (fn) {
        fn->body = body_placeholder();
        fn->locals = NULL;
        fn->params = NULL;
        fn->retbuf = NULL;
        fn->lint_tok = NULL;
    }
    arena_release(&fn_arena, region);
    fn_arena_on = 0;
}

/* --malloc=tlsf: the allocator functions defined in the stock header misc.h, which the archive replaces */
static int replaced_by_tlsf(Obj *fn)
{
    static const char *names[] = { "malloc", "free", "calloc", "realloc" };
    const char *path = fn->src_file;
    size_t len;
    int i;
    if (!opt_malloc_tlsf || !fn->is_header || fn->is_static || !path)
        return 0;
    len = strlen(path);
    if (len < 6 || strcmp(path + len - 6, "misc.h") || (len > 6 && path[len - 7] != '/' && path[len - 7] != '\\'))
        return 0;
    for (i = 0; i < 4; i++)
        if (!strcmp(fn->name, names[i]))
            return 1;
    return 0;
}

static void function_definition(Token **rest, Token *tok, Type *ty, Token *name, VarAttr *attr)
{
    Obj *fn = declare_global(name, ty, attr);
    Type *p;
    int off = 2;
    Obj head, *cur = &head;
    Node *body;
    ArenaMark region = arena_mark(&fn_arena);

    memset(&head, 0, sizeof head);
    fn_arena_on = opt_release_functions;
    fn->is_function = 1;
    if (fn->is_definition && !fn->is_tentative)
        error_tok(name, "redefinition of '%s'", fn->name);
    fn->is_definition = 1;
    fn->is_extern = 0;
    fn->ty = ty;
    fn->is_variadic = ty->is_variadic;
    fn->is_static = fn->is_static || attr->is_static;
    fn->line = name->line;
    fn->tok = keep_token(name);
    fn->is_header = name->file && name->file->is_header;
    fn->src_file = name->file ? name->file->name : NULL;
    fn->is_inline = attr->is_inline;

    current_fn = fn;
    current_fn->locals = NULL;
    cur_off = max_off = 0;
    pending_gotos = pending_labels = NULL;
    fn->refs.len = 0;
    if (opt_yield_points && !fn->is_naked && !fn->is_no_yield && strcmp(fn->name, opt_yield_fn)) {
        /* --yield-points: the function refers to the scheduler hook and to the deadline it checks against */
        fn->yield_pts = 1;
        yield_fn_obj = yield_symbol(opt_yield_fn, 1);
        yield_deadline_obj = yield_symbol(opt_yield_deadline, 0);
        note_ref(yield_fn_obj);
        note_ref(yield_deadline_obj);
        if (opt_yield_points > 1) {
            yield_count_obj = yield_symbol("__v32_yield_count", 2);
            note_ref(yield_count_obj);
        }
    }

    enter_scope();

    if (is_byaddr(ty->return_ty)) {
        Obj *rb = new_local_obj("__retbuf", pointer_to(ty->return_ty));
        rb->is_local = 1;
        rb->is_param = 1;
        rb->offset = off;
        off += 1;
        fn->ret_in_mem = 1;
        cur = cur->next = rb;
        fn->retbuf = rb;
    }
    if (ty->params && !strcmp(name->loc ? tok_str(name) : "", opt_entry)) {
        /* The start-up code is `call main`, which passes nothing: main's parameters are locals that
         * v32_main_args (if the program defines it) fills in, else argc is 0 and argv is NULL. */
        int k = 0;
        for (p = ty->params; p || k < 2; p = p ? p->next : NULL, k++) {
            Obj *po = new_lvar(p && p->name ? tok_str(p->name) : "", p ? p : (k == 0 ? ty_int : pointer_to(ty_int)));
            if (k == 0)
                fn->main_argc_off = po->offset;
            else if (k == 1)
                fn->main_argv_off = po->offset;
            else if (k == 2)
                fn->main_envp_off = po->offset;     /* a third parameter: envp, from v32_main_envp (docs/DESIGN.md) */
        }
        fn->main_args = 1;
        off = 2;
        fn->params = NULL;
        fn->param_words = 0;
    } else
    for (p = ty->params; p; p = p->next) {
        Obj *po;
        if (!p->name) {
            po = new_local_obj("", p);
        } else {
            po = new_local_obj(tok_str(p->name), p);
            push_scope(po->name)->var = po;
        }
        po->is_local = 1;
        po->is_param = 1;
        po->offset = off;
        off += type_words(p);
        cur = cur->next = po;
    }
    fn->params = head.next;
    fn->param_words = off - 2;

    if (!tok_equal(tok, "{")) {
        error_tok(tok, "expected a function body (old-style parameter declarations are not supported)");
        leave_scope();
        current_fn = NULL;
        *rest = tok;
        finish_region(fn, region);
        return;
    }
    body = compound_stmt(rest, tok->next);
    if (opt_ll64)
        wide_finish(body);              /* 64-bit long long constants become words in ROM (parse_wide.c) */
    if (replaced_by_tlsf(fn)) {
        /* --malloc=tlsf: misc.h's malloc, free, calloc and realloc stay declared; their bodies are dropped and the
         * definitions come from libv32tlsf.v32a (docs/TLSF.md) */
        fn->is_definition = 0;
        fn->is_extern = 1;
        fn->body = NULL;
        leave_scope();
        current_fn = NULL;
        finish_region(NULL, region);
        return;
    }
    fn->body = body;
    fn->end_line = body->end_;
    fn->stack_size = max_off;
    {
        Obj *po;
        for (po = fn->params; po; po = po->next)
            if (po->name[0] && strncmp(po->name, "__", 2) && !po->used)
                warn_kind(name, "unused-argument", "argument \"%s\" is not used", po->name);
    }
    resolve_gotos();
    lint_function(fn);
    leave_scope();
    current_fn = NULL;
    finish_region(fn, region);
}

Node *declaration(Token **rest, Token *tok, Type *basety, VarAttr *attr)
{
    Node head, *cur = &head;
    int first = 1;
    memset(&head, 0, sizeof head);

    while (!tok_equal(tok, ";")) {
        Type *ty;
        Token *name;
        Obj *var;
        if (!first)
            tok = tok_skip(tok, ",");
        ty = list_prefix(&tok, tok, &basety, first);
        first = 0;
        ty = declarator(&tok, tok, ty, &name);
        skip_attributes(&tok, tok);
        if (!name) {
            error_tok(tok, "variable name omitted");
            break;
        }

        if (attr->is_typedef) {
            push_scope(tok_str(name))->type_def = ty;
            continue;
        }

        if (ty->kind == TY_FUNC) {
            /* a prototype inside a function */
            Obj *fn;
            VarAttr a2 = *attr;
            Scope *saved = scope;
            a2.is_extern = 1;
            fn = declare_global(name, ty, &a2);
            fn->is_function = 1;
            fn->is_extern = !fn->is_definition;
            scope = saved;
            push_scope(fn->name)->var = fn;
            continue;
        }

        if (ty->kind == TY_VOID) {
            error_tok(name, "variable '%.*s' declared void", name->len, name->loc);
            ty = ty_int;
        }

        if (attr->is_extern) {
            VarAttr a2 = *attr;
            Obj *g = declare_global(name, ty, &a2);
            g->is_extern = !g->is_definition;
            push_scope(g->name)->var = g;
            continue;
        }

        if (attr->is_static || attr->is_embedded) {
            /* a static local lives in the global data area under a unique name */
            Obj *g;
            Scope *saved = scope;
            char *uname = xformat("%s.%d", tok_str(name), anon_counter++);
            Obj *saved_init = current_init_obj;
            scope = file_scope;
            g = new_gvar(uname, ty, 1);
            scope = saved;
            g->is_definition = 1;
            g->tok = keep_token(name);
            g->src_file = name->file ? name->file->name : NULL;
            g->is_const_data = pend_attr.rom;  /* #tilemap inside a function */
            pend_attr.rom = 0;
            push_scope(tok_str(name))->var = g;
            constexpr_note(attr, g, tok, name);
            if (attr->is_embedded && tok_equal(tok, "=")) {
                embedded_data(&tok, tok->next, g);
                continue;
            }
            if (tok_equal(tok, "=")) {
                Obj *saved_fn = current_fn;
                current_init_obj = g;
                current_fn = NULL;
                gvar_initializer(&tok, tok->next, g);
                current_fn = saved_fn;
                if (is_const_object(g->ty) && !opt_stock_dialect)  /* (stock: const data stays in RAM) */
                    g->is_const_data = 1;
            }
            current_init_obj = saved_init;
            if (g->ty->kind == TY_ARRAY && g->ty->array_len < 0)
                g->ty = array_of(g->ty->base, 1);
            continue;
        }

        if (ty->is_incomplete && !(ty->kind == TY_ARRAY)) {
            error_tok(name, "variable '%.*s' has incomplete type", name->len, name->loc);
            ty = ty_int;
        }
        var = new_lvar(tok_str(name), ty);
        var->tok = name;
        constexpr_note(attr, var, tok, name);
        if (opt_debug_info) {
            /* where the name comes into scope: gen.c writes its ;@var line here (docs/DEBUG.md) */
            cur = cur->next = new_node(ND_NULL_EXPR, name);
            cur->var = var;
        }
        if (tok_equal(tok, "=")) {
            Node *init = lvar_initializer(&tok, tok->next, var);
            cur = cur->next = new_unary(ND_EXPR_STMT, init, tok);
        } else if (var->ty->kind == TY_ARRAY && var->ty->array_len < 0) {
            error_tok(name, "array '%s' has incomplete type", var->name);
            var->ty = array_of(var->ty->base, 1);
        }
    }
    {
        Node *blk = new_node(ND_BLOCK, tok);
        blk->body = head.next;
        *rest = tok_skip(tok, ";");
        return blk;
    }
}

int get_struct_offset_dummy(void)
{
    return 0;
}

/* ----------------------------------------------------- scope for blocks */

int frame_cursor_get(void)
{
    return cur_off;
}

void frame_cursor_set(int v)
{
    cur_off = v;
}

/* ----------------------------------------------------------- top level */

static void static_assert_decl(Token **rest, Token *tok)
{
    long long v;
    Token *start = tok;
    char *msg = NULL;
    tok = tok_skip(tok->next, "(");
    v = const_expr(&tok, tok);
    if (tok_equal(tok, ",")) {
        tok = tok->next;
        if (tok->kind == TK_STR) {
            Buf b;
            int i;
            memset(&b, 0, sizeof b);
            for (i = 0; i < tok->slen; i++)
                buf_putc(&b, tok->sdata[i]);
            msg = buf_take(&b);
            tok = tok->next;
        }
    }
    tok = tok_skip(tok, ")");
    *rest = tok_skip(tok, ";");
    if (!v)
        error_tok(start, "static assertion failed%s%s", msg ? ": " : "", msg ? msg : "");
}

static void parse_begin(void)
{
    scope = NULL;
    enter_scope();
    file_scope = scope;
    push_scope("__builtin_va_list")->type_def = pointer_to(ty_int);
    tu_head = tu_tail = NULL;
    current_fn = NULL;
    current_init_obj = NULL;
    memset(&string_map, 0, sizeof string_map);
}

/* Stock dialect: the global initializers that must run (write_leaf in parse_init.c), in declaration order.  At the end of
 * the unit they become the body of a static `void __v32_dyninit(void)`, which the link calls before main (link.c, gen.c),
 * as the stock compiler runs them. */
static Node dyn_head, *dyn_tail;
static Vec dyn_vars;
static int dyn_size;        /* the frame of __v32_dyninit: what the initializers need for temporaries (a struct that a call returns) */

void add_dyn_init(Obj *var, Node *stmt)
{
    int k;
    if (!dyn_tail)
        dyn_tail = &dyn_head;
    dyn_tail = dyn_tail->next = stmt;
    if (max_off > dyn_size)
        dyn_size = max_off;
    for (k = 0; k < dyn_vars.len; k++)
        if (dyn_vars.data[k] == var)
            return;
    vec_push(&dyn_vars, var);
}

static void finish_dyn_init(void)
{
    Obj *fn, *save_fn = current_fn, *save_init = current_init_obj;
    Node *blk;
    int k, j;
    if (!dyn_tail)
        return;
    fn = new_global_nameless("__v32_dyninit", func_type(ty_void));
    fn->is_function = 1;
    fn->is_definition = 1;
    fn->ty = func_type(ty_void);
    fn->tok = dyn_head.next->tok ? keep_token(dyn_head.next->tok) : NULL;
    fn->line = dyn_head.next->tok ? dyn_head.next->tok->line : 0;
    fn->src_file = dyn_head.next->tok && dyn_head.next->tok->file ? dyn_head.next->tok->file->name : NULL;
    blk = new_node(ND_BLOCK, dyn_head.next->tok);
    blk->body = dyn_head.next;
    fn->body = blk;
    fn->stack_size = dyn_size;
    current_fn = fn;
    current_init_obj = NULL;
    for (k = 0; k < dyn_vars.len; k++) {            /* what the stores and the expressions refer to */
        Obj *v = dyn_vars.data[k];
        note_ref(v);
        for (j = 0; j < v->refs.len; j++)
            note_ref(v->refs.data[j]);
    }
    current_fn = save_fn;
    current_init_obj = save_init;
    finish_region(fn, arena_mark(&fn_arena));
    dyn_head.next = NULL;
    dyn_tail = NULL;
    dyn_vars.len = 0;
    dyn_size = 0;
}

static Program *parse_end(void)
{
    Program *prog = xalloc(sizeof(Program));
    finish_dyn_init();
    prog->globals = tu_head;
    prog->main_file = NULL;
    lint_unit(tu_head);
    return prog;
}

/* the external declarations in a token list that ends with TK_EOF */
static void parse_declarations(Token *tok)
{
    while (tok->kind != TK_EOF) {
        VarAttr attr;
        Type *basety;
        Token *start = tok;

        if (tok_equal(tok, ";")) {
            tok = tok->next;
            continue;
        }
        if (tok_equal(tok, "_Static_assert") || (tok_equal(tok, "static_assert") && tok_equal(tok->next, "("))) {
            static_assert_decl(&tok, tok);
            continue;
        }
        if (tok_equal(tok, "asm") || tok_equal(tok, "__asm__") || tok_equal(tok, "__asm")) {
            error_tok(tok, "file-scope asm is not supported");
            while (!tok_equal(tok, ";") && tok->kind != TK_EOF)
                tok = tok->next;
            continue;
        }

        memset(&attr, 0, sizeof attr);
        memset(&pend_attr, 0, sizeof pend_attr);
        implicit_int_ok = 1;
        basety = declspec(&tok, tok, &attr);
        implicit_int_ok = 0;

        /* a lone struct / enum declaration */
        if (tok_equal(tok, ";")) {
            tok = tok->next;
            continue;
        }

        if (attr.is_typedef) {
            int first = 1;
            while (!tok_equal(tok, ";")) {
                Type *ty;
                Token *name;
                if (!first)
                    tok = tok_skip(tok, ",");
                ty = list_prefix(&tok, tok, &basety, first);
                first = 0;
                ty = declarator(&tok, tok, ty, &name);
                skip_attributes(&tok, tok);
                if (!name) {
                    error_tok(tok, "typedef name omitted");
                    break;
                }
                push_scope(tok_str(name))->type_def = ty;
            }
            tok = tok_skip(tok, ";");
            continue;
        }

        /* function or variable? look at the first declarator */
        {
            Token *probe = tok;
            Type *ty;
            Token *name;
            ty = type_prefix(&probe, probe, basety);
            ty = declarator(&probe, probe, ty, &name);
            skip_attributes(&probe, probe);
            if (ty->kind == TY_FUNC && name) {
                if (ty->is_knr && !tok_equal(probe, "{") && !tok_equal(probe, ";") && !tok_equal(probe, ",")) {
                    knr_declarations(&probe, probe, ty);
                    if (tok_equal(probe, "{")) {
                        function_definition(&tok, probe, ty, name, &attr);
                        continue;
                    }
                }
                if (tok_equal(probe, "{")) {
                    function_definition(&tok, probe, ty, name, &attr);
                    continue;
                }
                /* prototypes, possibly several declarators in one line */
                {
                    int first = 1;
                    while (!tok_equal(tok, ";")) {
                        Type *t2;
                        Token *n2;
                        Obj *fn;
                        if (!first)
                            tok = tok_skip(tok, ",");
                        t2 = list_prefix(&tok, tok, &basety, first);
                        first = 0;
                        t2 = declarator(&tok, tok, t2, &n2);
                        skip_attributes(&tok, tok);
                        if (!n2) {
                            error_tok(tok, "function name omitted");
                            break;
                        }
                        if (t2->kind != TY_FUNC) {
                            /* e.g.  int f(void), x;  second declarator is a variable */
                            Obj *v = declare_global(n2, t2, &attr);
                            v->is_extern = attr.is_extern;
                            if (!attr.is_extern) {
                                v->is_definition = 1;
                                v->is_tentative = 1;
                            }
                            continue;
                        }
                        fn = declare_global(n2, t2, &attr);
                        fn->is_function = 1;
                        fn->is_extern = !fn->is_definition;
                    }
                    tok = tok_skip(tok, ";");
                }
                continue;
            }
        }

        global_variable(&tok, tok, basety, &attr);
        if (tok == start)
            tok = tok->next;        /* safety: always make progress */
    }

}

Program *parse_program(Token *tok, int file_no)
{
    (void)file_no;
    convert_keywords(tok);
    parse_begin();
    parse_declarations(tok);
    return parse_end();
}

/* The same, reading the text a declaration at a time and releasing its tokens when it is parsed (VM-4).  Only for
 * text with nothing left to preprocess (the tokens have no macro origins). */
Program *parse_program_stream(Lexer *L)
{
    Token *tok;
    ArenaMark mk;
    parse_begin();
    tok_arena_on = 1;
    for (;;) {
        mk = arena_mark(&tok_arena);
        tok = lex_decl(L);
        if (!tok) {
            arena_release(&tok_arena, mk);
            break;
        }
        tok = take_rom_pragmas(tok);
        convert_keywords(tok);
        parse_declarations(tok);
        arena_release(&tok_arena, mk);
    }
    tok_arena_on = 0;
    return parse_end();
}

void parse_init(void)
{
    memset(&warned, 0, sizeof warned);
}
