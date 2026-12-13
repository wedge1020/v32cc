/* parse_wide.c -- 64-bit long long (--long-long=64, docs/LONGLONG.md).
 *
 * A long long is two words, the low one first.  Like a struct, its value is carried by address in the code generator:
 * it is copied, passed, returned and assigned as two words (is_byaddr).  Every operation on it becomes a call of a
 * small function of the run-time library libv32ll (rtlib/v32ll.c), made here while the expression is parsed:
 *
 *     a + b      __v32ll_add(a, b)               a < b   __v32ll_cmp(a, b) < 0   (__v32ll_ucmp if unsigned)
 *     (int)a     the low word, read in place     -a      __v32ll_neg(a)
 *     (long long)i  __v32ll_from_i(i)            if (a)  __v32ll_test(a) != 0
 *
 * Constants are folded here in 64 bits; one left in a function body becomes two words in ROM (wide_finish).  Nothing
 * here runs with --long-long=32, so the default output does not change. */
#include "parse.h"

static Type *ty_ll(void)  { return ty_spelled(ty_int, SP_LLONG); }

/* the helper's function type: ret (a [, b]); b is a long long or an int */
static Type *helper_type(Type *ret, Type *a, Type *b)
{
    Arena *sv = perm_enter();
    Type *params = NULL, *fty;
    if (b)
        params = intern_param(b, NULL);
    if (a)
        params = intern_param(a, params);
    fty = intern_func(ret, params, 0, 0);
    perm_leave(sv);
    return fty;
}

/* a call of the helper `name`, with the arguments as they are (no conversion: the caller made them the right width) */
static Node *helper_call(const char *name, Type *ret, Node *a, Node *b, Token *tok)
{
    Type *fty = helper_type(ret, a ? (is_wide(a->ty) ? ty_ll() : a->ty) : NULL,
                            b ? (is_wide(b->ty) ? ty_ll() : b->ty) : NULL);
    Obj *fn = helper_symbol(name, fty);
    Node *n = new_node(ND_FUNCALL, tok);
    int words = 0;
    n->lhs = new_var_node(fn, tok);
    n->func_ty = fty;
    n->ty = ret;
    if (a) {
        a->next = b;
        if (b)
            b->next = NULL;
        n->args = a;
        words += type_words(a->ty) + (b ? type_words(b->ty) : 0);
    }
    if (is_byaddr(ret)) {
        if (!current_fn) {
            error_tok(tok, "a 64-bit long long operation here needs code to run: not a compile-time constant");
            return new_num_typed(0, ret, tok);
        }
        n->var = new_lvar("", ret);
        words += 1;
    }
    if (current_fn && words > current_fn->max_args)
        current_fn->max_args = words;
    return n;
}

/* the low word of a long long, read where it is: *(int *)&a (not an lvalue: a cast to int is around it) */
static Node *low_word(Node *e, Type *to)
{
    Node *c = new_node(ND_CAST, e->tok), *d;
    c->lhs = e;
    c->ty = pointer_to(e->ty->is_unsigned ? ty_uint : ty_int);
    d = new_unary(ND_DEREF, c, e->tok);
    d->ty = c->ty->base;
    c = new_node(ND_CAST, e->tok);
    c->lhs = d;
    c->ty = d->ty;
    return new_cast(c, to);
}

Node *wide_cast(Node *e, Type *ty)
{
    Type *from = e->ty;
    if (ty->kind == TY_VOID) {
        Node *n = new_node(ND_CAST, e->tok);
        n->lhs = e;
        n->ty = ty;
        return n;
    }
    if (is_wide(from) && is_wide(ty)) {
        /* signed <-> unsigned: the same two words */
        Node *n = new_node(ND_CAST, e->tok);
        n->lhs = e;
        n->ty = ty;
        return n;
    }
    if (is_wide(from)) {
        if (ty->kind == TY_BOOL)
            return new_cast(wide_bool(e), ty);
        if (is_float(ty))
            return new_cast(helper_call(from->is_unsigned ? "__v32ll_uto_f" : "__v32ll_to_f", ty_float, e, NULL, e->tok), ty);
        if (is_integer(ty) || ty->kind == TY_PTR)
            return low_word(e, ty);
        error_tok(e->tok, "cannot convert %s to %s", type_name(from), type_name(ty));
        return e;
    }
    /* to a long long */
    if (is_float(from))
        return new_cast(helper_call(ty->is_unsigned ? "__v32ll_ufrom_f" : "__v32ll_from_f", ty_ll(),
                                    new_cast(e, ty_float), NULL, e->tok), ty);
    if (is_integer(from) || from->kind == TY_PTR || from->kind == TY_ARRAY || from->kind == TY_FUNC) {
        int u = from->kind == TY_PTR || from->kind == TY_ARRAY || from->kind == TY_FUNC ||
                (from->kind == TY_INT && from->is_unsigned) || from->kind == TY_BOOL;
        Node *w = new_cast(e, u ? ty_uint : ty_int);
        return new_cast(helper_call(u ? "__v32ll_from_u" : "__v32ll_from_i", ty_ll(), w, NULL, e->tok), ty);
    }
    error_tok(e->tok, "cannot convert %s to %s", type_name(from), type_name(ty));
    return e;
}

Node *wide_bool(Node *e)
{
    if (e->kind == ND_NUM)
        return new_num(e->val != 0, e->tok);
    return helper_call("__v32ll_test", ty_int, e, NULL, e->tok);
}

/* lhs and rhs have the common type already (a shift: lhs is the long long, rhs an int); constants were folded */
Node *wide_binary(NodeKind kind, Node *lhs, Node *rhs, Token *tok)
{
    Type *ty = lhs->ty;
    int u = ty->is_unsigned;
    const char *name = NULL;
    switch (kind) {
    case ND_ADD: name = "__v32ll_add"; break;
    case ND_SUB: name = "__v32ll_sub"; break;
    case ND_MUL: name = "__v32ll_mul"; break;
    case ND_DIV: name = u ? "__v32ll_udiv" : "__v32ll_div"; break;
    case ND_MOD: name = u ? "__v32ll_umod" : "__v32ll_mod"; break;
    case ND_BITAND: name = "__v32ll_and"; break;
    case ND_BITOR: name = "__v32ll_or"; break;
    case ND_BITXOR: name = "__v32ll_xor"; break;
    case ND_SHL: name = "__v32ll_shl"; break;
    case ND_SHR: name = u ? "__v32ll_shr" : "__v32ll_sar"; break;
    case ND_EQ: case ND_NE: case ND_LT: case ND_LE: case ND_GT: case ND_GE: {
        Node *c = helper_call(u ? "__v32ll_ucmp" : "__v32ll_cmp", ty_int, lhs, rhs, tok);
        return new_binary(kind, c, new_num(0, tok), tok);
    }
    default:
        error_tok(tok, "operator not supported on long long");
        return lhs;
    }
    return helper_call(name, ty, lhs, rhs, tok);
}

Node *wide_unary(NodeKind kind, Node *e, Token *tok)
{
    return helper_call(kind == ND_NEG ? "__v32ll_neg" : "__v32ll_not", e->ty, e, NULL, tok);
}

/* an lvalue that can be named twice without evaluating anything twice: a plain variable */
static int simple_lvalue(Node *n)
{
    return n->kind == ND_VAR;
}

static Node *comma(Node *a, Node *b, Token *tok)
{
    Node *n = new_node(ND_COMMA, tok);
    n->lhs = a;
    n->rhs = b;
    n->ty = b->ty;
    return n;
}

/* lhs as an lvalue twice: a plain variable as it is, anything else through a pointer kept in a new local
 * (*pre is set to the store of that pointer, or NULL) */
static void twice(Node *lhs, Node **pre, Node **a, Node **b, Token *tok)
{
    Obj *p;
    Node *addr;
    if (simple_lvalue(lhs)) {
        *pre = NULL;
        *a = lhs;
        *b = new_var_node(lhs->var, tok);
        (*b)->ty = lhs->ty;
        return;
    }
    p = new_lvar("", pointer_to(lhs->ty));
    addr = new_unary(ND_ADDR, lhs, tok);
    addr->ty = pointer_to(lhs->ty);
    *pre = new_node(ND_ASSIGN, tok);
    (*pre)->lhs = new_var_node(p, tok);
    (*pre)->rhs = addr;
    (*pre)->ty = p->ty;
    *a = new_unary(ND_DEREF, new_var_node(p, tok), tok);
    (*a)->ty = lhs->ty;
    *b = new_unary(ND_DEREF, new_var_node(p, tok), tok);
    (*b)->ty = lhs->ty;
}

static Node *apply_op(NodeKind op, Node *l, Node *r, Token *tok)
{
    if (op == ND_ADD)
        return new_add(l, r, tok);
    if (op == ND_SUB)
        return new_sub(l, r, tok);
    return new_binary(op, l, r, tok);
}

/* a op= b, with a or the common type a long long:  a = a op b  (through a pointer when a is not a plain variable) */
Node *wide_opassign(NodeKind op, Node *lhs, Node *rhs, Token *tok)
{
    Node *pre, *a, *b, *n;
    twice(lhs, &pre, &a, &b, tok);
    n = new_assign(a, apply_op(op, b, rhs, tok), tok);
    return pre ? comma(pre, n, tok) : n;
}

Node *wide_incdec(Node *lhs, int delta, int is_post, Token *tok)
{
    Node *pre, *a, *b, *n;
    Obj *t;
    if (!is_post)
        return wide_opassign(ND_ADD, lhs, new_num_typed(delta, lhs->ty, tok), tok);
    /* (t = a, a = t + delta, t) */
    twice(lhs, &pre, &a, &b, tok);
    t = new_lvar("", lhs->ty);
    n = new_assign(new_var_node(t, tok), b, tok);
    n = comma(n, new_assign(a, new_add(new_var_node(t, tok), new_num_typed(delta, lhs->ty, tok), tok), tok), tok);
    n = comma(n, new_var_node(t, tok), tok);
    return pre ? comma(pre, n, tok) : n;
}

/* ------------------------------------------------------------ constants left in the code */

static void finish_node(Node *n);

static void finish_list(Node *n)
{
    for (; n; n = n->next)
        finish_node(n);
}

/* a long long constant the code needs: two words in ROM (shared, as string literals are), read by address */
static void to_rom(Node *n)
{
    Arena *sv = perm_enter();
    int *data = xalloc(sizeof(int) * 2);
    Obj *o;
    unsigned long long v = (unsigned long long)n->val;
    data[0] = (int)(unsigned)(v & 0xFFFFFFFFu);
    data[1] = (int)(unsigned)(v >> 32);
    o = new_string_literal_ty(data, 2, ty_uint);
    perm_leave(sv);
    n->kind = ND_VAR;
    n->var = o;
    o->used = 1;
    note_ref(o);
}

static void finish_node(Node *n)
{
    if (!n)
        return;
    if (n->kind == ND_NUM) {
        if (n->ty && is_wide(n->ty))
            to_rom(n);
        return;
    }
    finish_node(n->lhs);
    finish_node(n->rhs);
    finish_node(n->cond);
    finish_node(n->then);
    finish_node(n->els);
    finish_list(n->init);
    finish_node(n->inc);
    finish_list(n->body);
    finish_list(n->args);
}

void wide_finish(Node *body)
{
    finish_list(body);
}
