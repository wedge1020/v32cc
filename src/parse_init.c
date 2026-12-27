/* parse_init.c -- initializers: parsing into a tree, then either lowering to
 * assignments (locals) or flattening into a constant image (globals). */
#include "parse.h"

typedef struct Designator Designator;
struct Designator {
    Designator *next;
    int idx;                /* array element */
    Member *member;         /* struct member (when non-NULL) */
    Obj *var;               /* root variable (innermost, next == NULL) */
};

static void initializer2(Token **rest, Token *tok, Initializer *init);

static int member_count(Type *ty)
{
    int n = 0;
    Member *m;
    for (m = ty->members; m; m = m->next)
        n++;
    return n;
}

static int member_index(Type *ty, Member *mem)
{
    int n = 0;
    Member *m;
    for (m = ty->members; m; m = m->next, n++)
        if (m == mem)
            return n;
    return 0;
}

static Initializer *new_initializer(Type *ty, int is_flexible)
{
    Initializer *init = xalloc(sizeof(Initializer));
    init->ty = ty;
    if (ty->kind == TY_ARRAY) {
        int i;
        if (is_flexible && ty->array_len < 0) {
            init->is_flexible = 1;
            return init;
        }
        init->children = xalloc(sizeof(Initializer *) * (size_t)(ty->array_len > 0 ? ty->array_len : 1));
        for (i = 0; i < ty->array_len; i++)
            init->children[i] = new_initializer(ty->base, 0);
        return init;
    }
    if (is_aggregate(ty)) {
        int n = member_count(ty), i = 0;
        Member *m;
        init->children = xalloc(sizeof(Initializer *) * (size_t)(n ? n : 1));
        for (m = ty->members; m; m = m->next, i++)
            init->children[i] = new_initializer(m->ty, 0);
    }
    return init;
}

static int is_end(Token *tok)
{
    return tok_equal(tok, "}") || (tok_equal(tok, ",") && tok_equal(tok->next, "}"));
}

static int consume_end(Token **rest, Token *tok)
{
    if (tok_equal(tok, "}")) {
        *rest = tok->next;
        return 1;
    }
    if (tok_equal(tok, ",") && tok_equal(tok->next, "}")) {
        *rest = tok->next->next;
        return 1;
    }
    return 0;
}

static void skip_excess_element(Token **rest, Token *tok)
{
    if (tok_equal(tok, "{")) {
        int depth = 0;
        do {
            if (tok_equal(tok, "{"))
                depth++;
            else if (tok_equal(tok, "}"))
                depth--;
            tok = tok->next;
        } while (depth > 0 && tok->kind != TK_EOF);
        *rest = tok;
        return;
    }
    (void)assign(&tok, tok);
    *rest = tok;
}

static void string_initializer(Token **rest, Token *tok, Initializer *init)
{
    int len, i, total = 0, n = 0;
    int *data;
    Token *t;
    /* adjacent string literals are one literal */
    for (t = tok; t->kind == TK_STR; t = t->next)
        total += t->slen;
    data = xalloc(sizeof(int) * (size_t)(total + 1));
    for (t = tok; t->kind == TK_STR; t = t->next) {
        memcpy(data + n, t->sdata, sizeof(int) * (size_t)t->slen);
        n += t->slen;
    }
    if (init->is_flexible) {
        Initializer *ni = new_initializer(array_of(init->ty->base, total + 1), 0);
        *init = *ni;
    }
    len = init->ty->array_len;
    if (len < total + 1 && len != total)
        warn_kind(tok, "excess-initializer", "initializer-string for array of %d is too long", len);
    for (i = 0; i < len && i <= total; i++)
        init->children[i]->expr = new_num(i < total ? data[i] : 0, tok);
    *rest = t;
}

static int count_array_init_elements(Token *tok, Type *ty)
{
    Initializer *dummy = new_initializer(ty->base, 0);
    int i = 0, max = 0;
    while (!consume_end(&tok, tok)) {
        if (i > 0)
            tok = tok_skip(tok, ",");
        if (tok_equal(tok, "[")) {
            i = (int)const_expr(&tok, tok->next);
            if (tok_equal(tok, "...")) {
                i = (int)const_expr(&tok, tok->next);       /* the range ends here; the element below is its last */
            }
            tok = tok_skip(tok, "]");
            if (tok_equal(tok, "="))
                tok = tok->next;
        }
        initializer2(&tok, tok, dummy);
        if (i < 0x7fffffff)                     /* [2147483647] = ... : do not overflow */
            i++;
        if (i > max)
            max = i;
    }
    return max;
}

static void designation(Token **rest, Token *tok, Initializer *init);

/* GNU `[lo ... hi] = v`: the elements lo+1 .. hi get the same tree as element lo */
static void copy_initializer(Initializer *dst, Initializer *src)
{
    int i, n = 0;
    dst->expr = src->expr;
    dst->mem = src->mem;
    dst->tok = src->tok;
    if (!src->children || !dst->children)
        return;
    if (src->ty->kind == TY_ARRAY)
        n = src->ty->array_len;
    else if (is_aggregate(src->ty))
        n = member_count(src->ty);
    for (i = 0; i < n; i++)
        copy_initializer(dst->children[i], src->children[i]);
}

/* After `[`: reads `lo ]` or `lo ... hi ]`.  Returns 0 and reports when the range is outside the array. */
static int index_or_range(Token **rest, Token *tok, Initializer *init, long long *lo, long long *hi)
{
    *lo = const_expr(&tok, tok);
    *hi = *lo;
    if (tok_equal(tok, "...")) {
        *hi = const_expr(&tok, tok->next);
        if (*hi < *lo) {
            error_tok(tok, "empty range specified");
            *hi = *lo;
        }
    }
    *rest = tok_skip(tok, "]");
    if (*lo < 0 || *hi >= init->ty->array_len) {
        error_tok(*rest, "array designator index (%lld) exceeds array bounds", *lo < 0 ? *lo : *hi);
        return 0;
    }
    return 1;
}

static void array_initializer1(Token **rest, Token *tok, Initializer *init)
{
    int i = 0;
    tok = tok_skip(tok, "{");
    if (init->is_flexible) {
        int len = count_array_init_elements(tok, init->ty);
        Initializer *n = new_initializer(array_of(init->ty->base, len), 0);
        *init = *n;
    }
    while (!consume_end(&tok, tok)) {
        if (i > 0)
            tok = tok_skip(tok, ",");
        if (tok_equal(tok, "[")) {
            long long lo, hi, k;
            if (!index_or_range(&tok, tok->next, init, &lo, &hi)) {
                skip_excess_element(&tok, tok_equal(tok, "=") ? tok->next : tok);
                i++;
                continue;
            }
            designation(&tok, tok, init->children[lo]);
            for (k = lo + 1; k <= hi; k++)
                copy_initializer(init->children[k], init->children[lo]);
            i = (int)hi + 1;
            continue;
        }
        if (i < init->ty->array_len) {
            initializer2(&tok, tok, init->children[i]);
        } else {
            warn_kind(tok, "excess-initializer", "excess elements in array initializer");
            skip_excess_element(&tok, tok);
        }
        i++;
    }
    *rest = tok;
}

/* elided braces: `int a[2][2] = {1,2,3,4}` */
static void array_initializer2(Token **rest, Token *tok, Initializer *init)
{
    int i;
    if (init->is_flexible) {
        int len = count_array_init_elements(tok, init->ty);
        Initializer *n = new_initializer(array_of(init->ty->base, len), 0);
        *init = *n;
    }
    for (i = 0; i < init->ty->array_len && !is_end(tok); i++) {
        Token *start = tok;
        if (i > 0)
            tok = tok_skip(tok, ",");
        if (tok_equal(tok, "[") || tok_equal(tok, ".")) {
            *rest = start;
            return;
        }
        initializer2(&tok, tok, init->children[i]);
    }
    *rest = tok;
}

static void struct_initializer1(Token **rest, Token *tok, Initializer *init)
{
    Member *mem = init->ty->members;
    int first = 1;
    tok = tok_skip(tok, "{");
    while (!consume_end(&tok, tok)) {
        if (!first)
            tok = tok_skip(tok, ",");
        first = 0;
        if (tok_equal(tok, ".")) {
            Member *m = get_struct_member(init->ty, tok->next);
            if (!m) {
                error_tok(tok->next, "no member named '%.*s'", tok->next->len, tok->next->loc);
                skip_excess_element(&tok, tok_equal(tok->next->next, "=") ? tok->next->next->next : tok->next->next);
                continue;
            }
            designation(&tok, tok, init);
            mem = m->next;
            continue;
        }
        if (mem) {
            initializer2(&tok, tok, init->children[member_index(init->ty, mem)]);
            mem = mem->next;
        } else {
            warn_kind(tok, "excess-initializer", "excess elements in struct initializer");
            skip_excess_element(&tok, tok);
        }
    }
    *rest = tok;
}

static void struct_initializer2(Token **rest, Token *tok, Initializer *init, Member *mem)
{
    int first = 1;
    for (; mem && !is_end(tok); mem = mem->next) {
        Token *start = tok;
        if (!first)
            tok = tok_skip(tok, ",");
        first = 0;
        if (tok_equal(tok, "[") || tok_equal(tok, ".")) {
            *rest = start;
            return;
        }
        initializer2(&tok, tok, init->children[member_index(init->ty, mem)]);
    }
    *rest = tok;
}

static void union_initializer(Token **rest, Token *tok, Initializer *init)
{
    if (tok_equal(tok, "{") && tok_equal(tok->next, ".")) {
        Member *m = get_struct_member(init->ty, tok->next->next);
        if (!m) {
            error_tok(tok->next->next, "no member named '%.*s'", tok->next->next->len, tok->next->next->loc);
            skip_excess_element(rest, tok);
            return;
        }
        init->mem = m;
        designation(&tok, tok->next, init);
        /* designation() consumed up to the closing structure; eat `}` */
        if (!consume_end(&tok, tok))
            tok = tok_skip(tok, "}");
        *rest = tok;
        return;
    }
    if (!init->ty->members) {
        skip_excess_element(rest, tok);
        return;
    }
    init->mem = init->ty->members;
    if (tok_equal(tok, "{")) {
        initializer2(&tok, tok->next, init->children[0]);
        if (tok_equal(tok, ","))
            tok = tok->next;
        *rest = tok_skip(tok, "}");
    } else {
        initializer2(rest, tok, init->children[0]);
    }
}

/* .x = ..., [i] = ..., .a.b[2] = ... : tok is at the designator */
static void designation(Token **rest, Token *tok, Initializer *init)
{
    if (tok_equal(tok, "[")) {
        long long idx;
        if (init->ty->kind != TY_ARRAY) {
            error_tok(tok, "array index in non-array initializer");
            skip_excess_element(rest, tok);
            return;
        }
        {
            long long hi, k;
            if (!index_or_range(&tok, tok->next, init, &idx, &hi)) {
                skip_excess_element(rest, tok_equal(tok, "=") ? tok->next : tok);
                return;
            }
            designation(rest, tok, init->children[idx]);
            for (k = idx + 1; k <= hi; k++)
                copy_initializer(init->children[k], init->children[idx]);
        }
        return;
    }
    if (tok_equal(tok, ".")) {
        Member *mem;
        if (!is_aggregate(init->ty)) {
            error_tok(tok, "field name not in struct or union initializer");
            skip_excess_element(rest, tok);
            return;
        }
        mem = get_struct_member(init->ty, tok->next);
        if (!mem) {
            error_tok(tok->next, "no member named '%.*s'", tok->next->len, tok->next->loc);
            skip_excess_element(rest, tok);
            return;
        }
        /* a member of an anonymous aggregate: descend through it */
        {
            Member *direct = mem;
            Member *m;
            if (!mem->name || (int)strlen(mem->name) != tok->next->len ||
                strncmp(mem->name, tok->next->loc, (size_t)tok->next->len)) {
                /* get_struct_member returned the anonymous holder */
                direct = mem;
            }
            for (m = init->ty->members; m; m = m->next)
                if (m == direct)
                    break;
            if (init->ty->kind == TY_UNION)
                init->mem = direct;
            if (!direct->name) {
                /* descend: keep the same designator token for the inner lookup */
                designation(rest, tok, init->children[member_index(init->ty, direct)]);
                return;
            }
            designation(rest, tok->next->next, init->children[member_index(init->ty, direct)]);
            return;
        }
    }
    if (tok_equal(tok, "="))
        tok = tok->next;
    initializer2(rest, tok, init);
}

static void initializer2(Token **rest, Token *tok, Initializer *init)
{
    Type *ty = init->ty;

    if (ty->kind == TY_ARRAY && tok->kind == TK_STR && ty->base->kind != TY_ARRAY && !is_aggregate(ty->base) &&
        ty->base->kind != TY_PTR) {
        string_initializer(rest, tok, init);
        return;
    }
    if (ty->kind == TY_ARRAY && tok_equal(tok, "{") && tok->next->kind == TK_STR && ty->base->kind != TY_PTR &&
        !is_aggregate(ty->base) && ty->base->kind != TY_ARRAY && tok_equal(tok->next->next, "}")) {
        string_initializer(&tok, tok->next, init);
        *rest = tok_skip(tok, "}");
        return;
    }
    if (ty->kind == TY_ARRAY) {
        if (tok_equal(tok, "{"))
            array_initializer1(rest, tok, init);
        else
            array_initializer2(rest, tok, init);
        return;
    }
    if (ty->kind == TY_STRUCT) {
        if (tok_equal(tok, "{")) {
            struct_initializer1(rest, tok, init);
            return;
        }
        {
            /* an expression of the same struct type initialises the whole thing */
            Token *rest2;
            Node *e = assign(&rest2, tok);
            if (e->ty && is_aggregate(e->ty) && is_compatible(e->ty, ty)) {
                init->expr = e;
                *rest = rest2;
                return;
            }
        }
        struct_initializer2(rest, tok, init, ty->members);
        return;
    }
    if (ty->kind == TY_UNION) {
        if (!tok_equal(tok, "{")) {
            Token *rest2;
            Node *e = assign(&rest2, tok);
            if (e->ty && is_aggregate(e->ty) && is_compatible(e->ty, ty)) {
                init->expr = e;
                *rest = rest2;
                return;
            }
        }
        union_initializer(rest, tok, init);
        return;
    }
    if (tok_equal(tok, "{")) {
        /* scalar in braces */
        initializer2(&tok, tok->next, init);
        if (tok_equal(tok, ","))
            tok = tok->next;
        *rest = tok_skip(tok, "}");
        return;
    }
    {
        Node *e = assign(rest, tok);
        check_int_conversion(e, ty, tok, "initialization");    /* locals and globals alike */
        init->expr = e;
        init->tok = tok;
    }
}

static Initializer *initializer(Token **rest, Token *tok, Type *ty, Type **new_ty)
{
    Initializer *init = new_initializer(ty, 1);
    initializer2(rest, tok, init);
    *new_ty = init->ty;
    return init;
}

/* ------------------------------------------------------------- locals */

static Node *init_assign(Node *lhs, Node *rhs, Token *tok)
{
    Node *n = new_node(ND_ASSIGN, tok);
    if (!is_aggregate(lhs->ty))
        rhs = new_cast(rhs, lhs->ty);
    n->lhs = lhs;
    n->rhs = rhs;
    n->ty = lhs->ty;
    return n;
}

static Node *desg_expr(Designator *desg, Token *tok)
{
    Node *n;
    if (desg->var)
        return new_var_node(desg->var, tok);
    if (desg->member) {
        n = new_unary(ND_MEMBER, desg_expr(desg->next, tok), tok);
        n->member = desg->member;
        n->ty = desg->member->ty;
        return n;
    }
    {
        Node *a = desg_expr(desg->next, tok);
        Node *p = new_add(a, new_num(desg->idx, tok), tok);
        n = new_unary(ND_DEREF, p, tok);
        n->ty = p->ty->base;
        return n;
    }
}

static Node *new_comma_void(Node *l, Node *r, Token *tok)
{
    Node *n;
    if (!l)
        return r;
    if (!r)
        return l;
    n = new_node(ND_COMMA, tok);
    n->lhs = l;
    n->rhs = r;
    n->ty = ty_void;
    return n;
}

static Node *create_lvar_init(Initializer *init, Type *ty, Designator *desg, Token *tok)
{
    Node *n = NULL;
    if (ty->kind == TY_ARRAY) {
        int i;
        for (i = 0; i < ty->array_len; i++) {
            Designator d;
            Node *r;
            memset(&d, 0, sizeof d);
            d.next = desg;
            d.idx = i;
            r = create_lvar_init(init->children[i], ty->base, &d, tok);
            n = new_comma_void(n, r, tok);
        }
        return n;
    }
    if (is_aggregate(ty) && !init->expr) {
        if (ty->kind == TY_STRUCT) {
            Member *m;
            int i = 0;
            for (m = ty->members; m; m = m->next, i++) {
                Designator d;
                Node *r;
                memset(&d, 0, sizeof d);
                d.next = desg;
                d.member = m;
                r = create_lvar_init(init->children[i], m->ty, &d, tok);
                n = new_comma_void(n, r, tok);
            }
            return n;
        }
        {
            Member *m = init->mem ? init->mem : ty->members;
            Designator d;
            if (!m)
                return NULL;
            memset(&d, 0, sizeof d);
            d.next = desg;
            d.member = m;
            return create_lvar_init(init->children[member_index(ty, m)], m->ty, &d, tok);
        }
    }
    if (!init->expr)
        return NULL;
    return init_assign(desg_expr(desg, tok), init->expr, tok);
}

/* does every scalar of the object get an explicit value? (then no zero fill) */
static int fully_initialized(Initializer *init, Type *ty)
{
    if (ty->kind == TY_ARRAY) {
        int i;
        for (i = 0; i < ty->array_len; i++)
            if (!fully_initialized(init->children[i], ty->base))
                return 0;
        return 1;
    }
    if (ty->kind == TY_STRUCT && !init->expr) {
        Member *m;
        int i = 0;
        for (m = ty->members; m; m = m->next, i++)
            if (!fully_initialized(init->children[i], m->ty))
                return 0;
        return 1;
    }
    if (ty->kind == TY_UNION && !init->expr)
        return 0;
    return init->expr != NULL;
}

Node *lvar_initializer(Token **rest, Token *tok, Obj *var)
{
    Type *newty;
    Initializer *init = initializer(rest, tok, var->ty, &newty);
    Designator d;
    Node *zero = NULL, *body;
    Token *at = tok;

    if (newty != var->ty) {
        /* an array whose length came from its initializer */
        if (var->ty->kind == TY_ARRAY && var->ty->array_len < 0)
            resize_last_lvar(var, newty);
        else
            var->ty = newty;
    }
    memset(&d, 0, sizeof d);
    d.var = var;
    if (!fully_initialized(init, var->ty)) {
        zero = new_node(ND_MEMZERO, at);
        zero->var = var;
        zero->ty = ty_void;
    }
    body = create_lvar_init(init, var->ty, &d, at);
    if (!zero && !body) {
        zero = new_node(ND_NULL_EXPR, at);
        zero->ty = ty_void;
    }
    return new_comma_void(zero, body, at);
}

/* ------------------------------------------------------------- globals */

static void add_cell(struct InitData *d, InitCell *c)
{
    InitCell **p = &d->cells;
    while (*p)
        p = &(*p)->next;
    *p = c;
}

static InitCell *last_cell_hint;

static void emit_cell(struct InitData *d, InitCell *c)
{
    if (last_cell_hint && !last_cell_hint->next)
        last_cell_hint->next = c;
    else
        add_cell(d, c);
    last_cell_hint = c;
}

/* Does a global's initializer need running (stock dialect)?  It calls a function or reads memory, other than to take an
 * address: `int b = a;`, `int c = make_color_rgb(1, 2, 3);`.  The stock compiler runs such initializers at start-up. */
static int needs_runtime(Node *n)
{
    if (!n)
        return 0;
    switch (n->kind) {
    case ND_ADDR:
        return 0;
    case ND_FUNCALL: case ND_ASSIGN: case ND_OPASSIGN: case ND_DEREF: case ND_MEMBER: case ND_STMT_EXPR:
        return 1;
    case ND_VAR:
        return !n->var->has_cval && n->ty && n->ty->kind != TY_ARRAY && n->ty->kind != TY_FUNC;
    default:
        return needs_runtime(n->lhs) || needs_runtime(n->rhs) || needs_runtime(n->cond) || needs_runtime(n->then) ||
               needs_runtime(n->els);
    }
}

static void write_leaf(struct InitData *d, Initializer *init, Type *ty, int off)
{
    InitCell *c;
    Node *e;
    if (!init->expr)
        return;
    if (opt_stock_dialect && current_init_obj && needs_runtime(init->expr)) {
        /* the word (of a struct copied from another: the words) stays 0 in the image; the unit's __v32_dyninit stores the
         * value before main (parse_decl.c) */
        Obj *var = current_init_obj;
        Token *t = init->expr->tok;
        Node *lv;
        if (ty == var->ty)              /* the whole object, not its first element or member */
            lv = new_var_node(var, t);
        else {
            Node *a = new_unary(ND_ADDR, new_var_node(var, t), t);
            a->ty = pointer_to(ty_int);
            a = new_cast(new_add(a, new_num(off, t), t), pointer_to(ty));
            lv = new_unary(ND_DEREF, a, t);
            lv->ty = ty;
        }
        {
            Node *as;
            assign_to_const_ok = 1;         /* `const int b = f();`: the initializer is the one store a const object gets */
            as = new_assign(lv, init->expr, t);
            assign_to_const_ok = 0;
            add_dyn_init(var, new_unary(ND_EXPR_STMT, as, t));
        }
        return;
    }
    c = xalloc(sizeof(InitCell));
    c->offset = off;
    e = init->expr;
    if (is_aggregate(ty)) {
        error_tok(e->tok, "initializer element is not a compile-time constant");
        return;
    }
    if (e->ty && e->ty->kind != TY_ARRAY && e->ty->kind != TY_FUNC)
        e = new_cast(e, ty);
    if (is_wide(ty)) {
        /* --long-long=64: two words, the low one first */
        Obj *label = NULL;
        unsigned long long v = (unsigned long long)eval2(e, &label);
        InitCell *h;
        if (label)
            error_tok(e->tok, "an address does not fit a long long initializer here: initialize it at run time");
        c->kind = IC_INT;
        c->ival = (long long)(int)(unsigned)(v & 0xFFFFFFFFu);
        emit_cell(d, c);
        h = xalloc(sizeof(InitCell));
        h->offset = off + 1;
        h->kind = IC_INT;
        h->ival = (long long)(int)(unsigned)(v >> 32);
        emit_cell(d, h);
        return;
    }
    if (ty->kind == TY_FLOAT) {
        c->kind = IC_FLOAT;
        c->fval = eval_double(e);
    } else {
        Obj *label = NULL;
        long long v = eval2(e, &label);
        if (label) {
            c->kind = IC_REF;
            c->ref = label;
            c->addend = (int)v;
        } else {
            c->kind = IC_INT;
            c->ival = v;
        }
    }
    emit_cell(d, c);
}

static void write_gvar(struct InitData *d, Initializer *init, Type *ty, int off)
{
    if (ty->kind == TY_ARRAY) {
        int i;
        for (i = 0; i < ty->array_len; i++)
            write_gvar(d, init->children[i], ty->base, off + i * ty->base->size);
        return;
    }
    if (is_aggregate(ty) && !init->expr) {
        if (ty->kind == TY_STRUCT) {
            Member *m;
            int i = 0;
            for (m = ty->members; m; m = m->next, i++)
                write_gvar(d, init->children[i], m->ty, off + m->offset);
            return;
        }
        {
            Member *m = init->mem ? init->mem : ty->members;
            if (m)
                write_gvar(d, init->children[member_index(ty, m)], m->ty, off + m->offset);
        }
        return;
    }
    write_leaf(d, init, ty, off);
}

void gvar_initializer(Token **rest, Token *tok, Obj *var)
{
    Initializer *init = initializer(rest, tok, var->ty, &var->ty);
    struct InitData *d = xalloc(sizeof(struct InitData));
    d->size = var->ty->size;
    last_cell_hint = NULL;
    write_gvar(d, init, var->ty, 0);
    last_cell_hint = NULL;
    var->init = d;
    var->init_size = d->size;
}
