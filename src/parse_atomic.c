/* parse_atomic.c -- the GCC __atomic_* and __sync_* builtins.
 *
 * The console has one CPU and no interrupts, so a read-modify-write sequence cannot be interrupted: the
 * builtins are plain expressions built from temporaries, and the memory orders are evaluated and ignored.
 *     __atomic_fetch_add(p, v, mo)   ->   (t = p, old = *t, *t += v, old)
 */
#include "parse.h"

/* nodes are typed as they are built (there is no separate typing pass) */
#define add_type(n) ((void)0)

static Node *comma(Node *a, Node *b, Token *tok)
{
    Node *n = new_node(ND_COMMA, tok);
    n->lhs = a;
    n->rhs = b;
    n->ty = b->ty;
    return n;
}

static Node *deref(Obj *ptr, Token *tok)
{
    Node *n = new_unary(ND_DEREF, new_var_node(ptr, tok), tok);
    n->ty = ptr->ty->base;
    return n;
}

static Node *as_void(Node *n, Token *tok)
{
    (void)tok;
    return new_cast(n, ty_void);
}

/* t = e   for a hidden temporary t */
static Node *set(Obj *t, Node *e, Token *tok)
{
    Node *n = new_assign(new_var_node(t, tok), e, tok);
    add_type(n);
    return n;
}

static NodeKind op_of(const char *s, int len, int *nand)
{
    *nand = 0;
    if (len == 3 && !strncmp(s, "add", 3)) return ND_ADD;
    if (len == 3 && !strncmp(s, "sub", 3)) return ND_SUB;
    if (len == 3 && !strncmp(s, "and", 3)) return ND_BITAND;
    if (len == 2 && !strncmp(s, "or", 2)) return ND_BITOR;
    if (len == 3 && !strncmp(s, "xor", 3)) return ND_BITXOR;
    if (len == 4 && !strncmp(s, "nand", 4)) { *nand = 1; return ND_BITAND; }
    return ND_NULL_EXPR;
}

/* *ptr (op)= v, as an expression with the new value */
static Node *rmw(NodeKind op, int nand, Obj *ptr, Node *v, Token *tok)
{
    Node *n;
    if (nand) {
        Node *a = new_binary(ND_BITAND, deref(ptr, tok), v, tok);
        add_type(a);
        a = new_unary(ND_BITNOT, a, tok);
        a->ty = a->lhs->ty;
        n = new_assign(deref(ptr, tok), a, tok);
    } else {
        n = new_opassign(op, deref(ptr, tok), v, tok);
    }
    add_type(n);
    return n;
}

static Obj *temp_ptr(Node *e, Token *tok)
{
    add_type(e);
    if (!e->ty || (e->ty->kind != TY_PTR && e->ty->kind != TY_ARRAY)) {
        error_tok(tok, "atomic operations need a pointer argument");
        return new_lvar("", pointer_to(ty_int));
    }
    return new_lvar("", e->ty->kind == TY_ARRAY ? pointer_to(e->ty->base) : e->ty);
}

/* Returns the expression for an atomic builtin call at tok, or NULL when tok is not one. */
Node *parse_atomic_builtin(Token **rest, Token *tok)
{
    const char *name = tok_str(tok), *s;
    Token *start = tok;
    Node *a[6];
    int na = 0, len;
    int nand = 0;
    NodeKind op;

    if (!strncmp(name, "__atomic_", 9)) {
        s = name + 9;
    } else if (!strncmp(name, "__sync_", 7)) {
        s = name + 7;
    } else {
        return NULL;
    }
    if (!tok_equal(tok->next, "("))
        return NULL;
    if (!current_fn) {
        error_tok(tok, "atomic builtins can only be used inside a function");
        return NULL;
    }
    tok = tok->next->next;
    while (!tok_equal(tok, ")")) {
        if (na == 6)
            error_tok(tok, "too many arguments to '%s'", name);
        else
            a[na++] = assign(&tok, tok);
        if (tok_equal(tok, ","))
            tok = tok->next;
        else
            break;
    }
    tok = tok_skip(tok, ")");
    *rest = tok;
    len = (int)strlen(s);
#define NEED(n) do { if (na < (n)) { error_tok(start, "too few arguments to '%s'", name); return new_num(0, start); } } while (0)

    /* fences and queries */
    if (!strcmp(s, "thread_fence") || !strcmp(s, "signal_fence") || !strcmp(s, "synchronize"))
        return as_void(new_num(0, start), start);
    if (!strcmp(s, "always_lock_free") || !strcmp(s, "is_lock_free"))
        return new_num(1, start);

    if (!strcmp(s, "load_n") || !strcmp(s, "load")) {
        Obj *p;
        NEED(s[4] == '_' ? 1 : 2);
        p = temp_ptr(a[0], start);
        if (s[4] == '_')
            return comma(set(p, a[0], start), deref(p, start), start);
        /* __atomic_load(p, ret, mo): *ret = *p */
        {
            Obj *q = temp_ptr(a[1], start);
            Node *asg = new_assign(deref(q, start), deref(p, start), start);
            add_type(asg);
            return as_void(comma(set(p, a[0], start), comma(set(q, a[1], start), asg, start), start), start);
        }
    }
    if (!strcmp(s, "store_n") || !strcmp(s, "store")) {
        Obj *p;
        Node *asg;
        NEED(2);
        p = temp_ptr(a[0], start);
        if (s[5] == '_') {
            asg = new_assign(deref(p, start), a[1], start);
        } else {
            Obj *q = temp_ptr(a[1], start);
            asg = new_assign(deref(p, start), deref(q, start), start);
            asg = comma(set(q, a[1], start), asg, start);
        }
        add_type(asg);
        return as_void(comma(set(p, a[0], start), asg, start), start);
    }
    if (!strcmp(s, "exchange_n") || !strcmp(s, "lock_test_and_set")) {
        Obj *p, *old;
        Node *asg;
        NEED(2);
        p = temp_ptr(a[0], start);
        old = new_lvar("", p->ty->base);
        asg = new_assign(deref(p, start), a[1], start);
        add_type(asg);
        return comma(set(p, a[0], start), comma(set(old, deref(p, start), start), comma(asg, new_var_node(old, start), start), start), start);
    }
    if (!strcmp(s, "test_and_set")) {
        Obj *p, *old;
        Node *asg, *ne;
        NEED(1);
        p = temp_ptr(a[0], start);
        old = new_lvar("", p->ty->base);
        asg = new_assign(deref(p, start), new_num(1, start), start);
        add_type(asg);
        ne = new_binary(ND_NE, new_var_node(old, start), new_num(0, start), start);
        add_type(ne);
        return comma(set(p, a[0], start), comma(set(old, deref(p, start), start), comma(asg, ne, start), start), start);
    }
    if (!strcmp(s, "clear") || !strcmp(s, "lock_release")) {
        Obj *p;
        Node *asg;
        NEED(1);
        p = temp_ptr(a[0], start);
        asg = new_assign(deref(p, start), new_num(0, start), start);
        add_type(asg);
        return as_void(comma(set(p, a[0], start), asg, start), start);
    }
    if (!strcmp(s, "exchange")) {                   /* __atomic_exchange(p, vp, rp, mo): *rp = *p; *p = *vp */
        Obj *p, *v, *r;
        Node *g, *asg;
        NEED(3);
        p = temp_ptr(a[0], start);
        v = temp_ptr(a[1], start);
        r = temp_ptr(a[2], start);
        g = new_assign(deref(r, start), deref(p, start), start);
        add_type(g);
        asg = new_assign(deref(p, start), deref(v, start), start);
        add_type(asg);
        return as_void(comma(set(p, a[0], start), comma(set(v, a[1], start), comma(set(r, a[2], start), comma(g, asg, start), start), start), start), start);
    }
    if (!strcmp(s, "compare_exchange_n") || !strcmp(s, "compare_exchange")) {
        /* if (*p == *e) { *p = desired; 1 } else { *e = *p; 0 } */
        Obj *p, *e, *d = NULL;
        Node *eq, *yes, *no, *c, *desired;
        NEED(3);
        p = temp_ptr(a[0], start);
        e = temp_ptr(a[1], start);
        if (s[16] != '_') {                          /* the form with a pointer to the desired value */
            d = temp_ptr(a[2], start);
            desired = deref(d, start);
        } else {
            desired = a[2];
        }
        eq = new_binary(ND_EQ, deref(p, start), deref(e, start), start);
        add_type(eq);
        yes = new_assign(deref(p, start), desired, start);
        add_type(yes);
        yes = comma(yes, new_num(1, start), start);
        no = new_assign(deref(e, start), deref(p, start), start);
        add_type(no);
        no = comma(no, new_num(0, start), start);
        c = new_node(ND_COND, start);
        c->cond = eq;
        c->then = yes;
        c->els = no;
        c->ty = ty_int;
        c = comma(set(p, a[0], start), comma(set(e, a[1], start), c, start), start);
        if (d)
            c = comma(set(d, a[2], start), c, start);
        return c;
    }
    if (!strcmp(s, "val_compare_and_swap") || !strcmp(s, "bool_compare_and_swap")) {
        /* o = *p; if (o == expected) *p = desired;  value: o  /  o == expected */
        Obj *p, *o, *x;
        Node *eq, *asg, *sel, *res;
        NEED(3);
        p = temp_ptr(a[0], start);
        o = new_lvar("", p->ty->base);
        x = new_lvar("", p->ty->base);
        eq = new_binary(ND_EQ, new_var_node(o, start), new_var_node(x, start), start);
        add_type(eq);
        asg = new_assign(deref(p, start), a[2], start);
        add_type(asg);
        sel = new_node(ND_COND, start);
        sel->cond = eq;
        sel->then = asg;
        sel->els = new_num_typed(0, p->ty->base, start);
        sel->ty = p->ty->base;
        if (s[0] == 'v') {
            res = new_var_node(o, start);
        } else {
            res = new_binary(ND_EQ, new_var_node(o, start), new_var_node(x, start), start);
            add_type(res);
        }
        return comma(set(p, a[0], start), comma(set(x, a[1], start), comma(set(o, deref(p, start), start),
                     comma(as_void(sel, start), res, start), start), start), start);
    }

    /* fetch_OP / OP_fetch (and the __sync forms fetch_and_OP / OP_and_fetch) */
    {
        int fetch_first = 0;
        const char *opname = NULL;
        int oplen = 0;
        if (!strncmp(s, "fetch_and_", 10)) { fetch_first = 1; opname = s + 10; }
        else if (!strncmp(s, "fetch_", 6)) { fetch_first = 1; opname = s + 6; }
        else if (len > 10 && !strcmp(s + len - 10, "_and_fetch")) { opname = s; oplen = len - 10; }
        else if (len > 6 && !strcmp(s + len - 6, "_fetch")) { opname = s; oplen = len - 6; }
        if (opname) {
            Obj *p;
            if (fetch_first)
                oplen = (int)strlen(opname);
            op = op_of(opname, oplen, &nand);
            if (op != ND_NULL_EXPR) {
                NEED(2);
                p = temp_ptr(a[0], start);
                if (fetch_first) {
                    Obj *old = new_lvar("", p->ty->base);
                    return comma(set(p, a[0], start), comma(set(old, deref(p, start), start),
                                 comma(as_void(rmw(op, nand, p, a[1], start), start), new_var_node(old, start), start), start), start);
                }
                return comma(set(p, a[0], start), rmw(op, nand, p, a[1], start), start);
            }
        }
    }
    error_tok(start, "unsupported atomic builtin '%s'", name);
    return new_num(0, start);
}
