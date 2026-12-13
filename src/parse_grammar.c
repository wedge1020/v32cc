/* parse_grammar.c -- the expression grammar (precedence climbing by levels). */
#include "parse.h"

static Node *funcall(Token **rest, Token *tok, Node *fn);
static Node *postfix(Token **rest, Token *tok);
static Node *unary_impl(Token **rest, Token *tok);

static Node *new_comma(Node *l, Node *r, Token *tok)
{
    Node *n = new_node(ND_COMMA, tok);
    n->lhs = l;
    n->rhs = r;
    n->ty = r->ty;
    return n;
}

/* right-recursive chains (a, b, c, ... and a ? b : c ? d : ...) are not bounded by unary(): their own limit */
#define MAX_NESTING 10000   /* unary() levels: prefix operators (- * ! ~ & casts, sizeof) nested in one another */
#define MAX_CHAIN 12000     /* expr() / conditional() levels, two per parenthesis: 6000 nested parentheses (the host
                             * stack holds about 7000; the pre-audit compiler took 4000) */
static int chain_nesting;
static Node *expr_impl(Token **rest, Token *tok);
static Node *conditional_impl(Token **rest, Token *tok);

Node *expr(Token **rest, Token *tok)
{
    Node *n;
    if (++chain_nesting > MAX_CHAIN)
        fatal_tok(tok, "expression too long or nested too deeply (limit %d)", MAX_CHAIN);
    n = expr_impl(rest, tok);
    chain_nesting--;
    return n;
}

Node *conditional(Token **rest, Token *tok)
{
    Node *n;
    if (++chain_nesting > MAX_CHAIN)
        fatal_tok(tok, "expression too long or nested too deeply (limit %d)", MAX_CHAIN);
    n = conditional_impl(rest, tok);
    chain_nesting--;
    return n;
}

static Node *expr_impl(Token **rest, Token *tok)
{
    Node *n = assign(&tok, tok);
    if (tok_equal(tok, ",")) {
        Token *start = tok;
        Node *r = expr(&tok, tok->next);
        n = new_comma(n, r, start);
    }
    *rest = tok;
    return n;
}

Node *assign(Token **rest, Token *tok)
{
    Node *n = conditional(&tok, tok);
    static const struct { const char *s; NodeKind k; } ops[] = {
        {"+=", ND_ADD}, {"-=", ND_SUB}, {"*=", ND_MUL}, {"/=", ND_DIV},
        {"%=", ND_MOD}, {"&=", ND_BITAND}, {"|=", ND_BITOR}, {"^=", ND_BITXOR},
        {"<<=", ND_SHL}, {">>=", ND_SHR}, {NULL, 0}
    };
    int i;
    if (tok_equal(tok, "=")) {
        Token *start = tok;
        Node *r = assign(&tok, tok->next);
        *rest = tok;
        return new_assign(n, r, start);
    }
    for (i = 0; ops[i].s; i++) {
        if (tok_equal(tok, ops[i].s)) {
            Token *start = tok;
            Node *r = assign(&tok, tok->next);
            *rest = tok;
            return new_opassign(ops[i].k, n, r, start);
        }
    }
    *rest = tok;
    return n;
}

static Node *conditional_impl(Token **rest, Token *tok)
{
    Node *c = NULL;
    Node *logor(Token **, Token *);
    Node *n;
    c = logor(&tok, tok);
    if (!tok_equal(tok, "?")) {
        *rest = tok;
        return c;
    }
    {
        Token *start = tok;
        Node *a, *b;
        Type *ty;
        if (tok_equal(tok->next, ":")) {
            /* GNU  a ?: b  : evaluate a once -- only supported for simple operands */
            a = c;
            tok = tok->next;
            b = conditional(&tok, tok->next);
            n = new_node(ND_COND, start);
            n->cond = c;
            n->then = a;
            n->els = b;
            n->ty = is_numeric(a->ty) && is_numeric(b->ty) ? get_common_type(a->ty, b->ty) : a->ty;
            if (is_numeric(n->ty)) {
                n->then = new_cast(a, n->ty);
                n->els = new_cast(b, n->ty);
            }
            *rest = tok;
            return n;
        }
        a = expr(&tok, tok->next);
        tok = tok_skip(tok, ":");
        b = conditional(&tok, tok);
        *rest = tok;

        c = to_bool(c);
        if (c->kind == ND_NUM && is_integer(c->ty) && a->ty && b->ty &&
            is_numeric(a->ty) && is_numeric(b->ty)) {
            /* fold  const ? a : b  while keeping the common type */
            ty = get_common_type(a->ty, b->ty);
            return new_cast(c->val ? a : b, ty);
        }

        if (a->ty->kind == TY_FUNC)
            a = new_cast(a, pointer_to(a->ty));
        if (b->ty->kind == TY_FUNC)
            b = new_cast(b, pointer_to(b->ty));
        if (a->ty->kind == TY_VOID || b->ty->kind == TY_VOID) {
            ty = ty_void;
        } else if (is_numeric(a->ty) && is_numeric(b->ty)) {
            ty = get_common_type(a->ty, b->ty);
            a = new_cast(a, ty);
            b = new_cast(b, ty);
        } else if (is_pointer(a->ty) || is_pointer(b->ty)) {
            if (is_null_const(a) && is_pointer(b->ty))
                ty = b->ty->kind == TY_ARRAY ? pointer_to(b->ty->base) : b->ty;
            else if (is_null_const(b) && is_pointer(a->ty))
                ty = a->ty->kind == TY_ARRAY ? pointer_to(a->ty->base) : a->ty;
            else if (is_pointer(a->ty))
                ty = a->ty->kind == TY_ARRAY ? pointer_to(a->ty->base) : a->ty;
            else
                ty = b->ty->kind == TY_ARRAY ? pointer_to(b->ty->base) : b->ty;
            if (is_null_const(a)) a = new_cast(a, ty);
            if (is_null_const(b)) b = new_cast(b, ty);
        } else if (is_aggregate(a->ty) && is_compatible(a->ty, b->ty)) {
            ty = a->ty;
        } else {
            error_tok(start, "incompatible operand types in conditional expression (%s and %s)",
                      type_name(a->ty), type_name(b->ty));
            ty = a->ty;
        }
        n = new_node(ND_COND, start);
        n->cond = c;
        n->then = a;
        n->els = b;
        n->ty = ty;
        return n;
    }
}

Node *logor(Token **rest, Token *tok);
Node *logand(Token **rest, Token *tok);
static Node *bitor_(Token **rest, Token *tok);
static Node *bitxor_(Token **rest, Token *tok);
static Node *bitand_(Token **rest, Token *tok);
static Node *equality(Token **rest, Token *tok);
static Node *relational(Token **rest, Token *tok);
static Node *shift(Token **rest, Token *tok);
static Node *add(Token **rest, Token *tok);
static Node *mul(Token **rest, Token *tok);

static Node *new_logic(NodeKind kind, Node *l, Node *r, Token *tok)
{
    Node *n;
    l = to_bool(l);
    r = to_bool(r);
    if (l->kind == ND_NUM && r->kind == ND_NUM && is_integer(l->ty) && is_integer(r->ty)) {
        return new_num(kind == ND_LOGAND ? (l->val != 0 && r->val != 0) : (l->val != 0 || r->val != 0), tok);
    }
    n = new_node(kind, tok);
    n->lhs = l;
    n->rhs = r;
    n->ty = ty_int;
    return n;
}

Node *logor(Token **rest, Token *tok)
{
    Node *n = logand(&tok, tok);
    while (tok_equal(tok, "||")) {
        Token *start = tok;
        n = new_logic(ND_LOGOR, n, logand(&tok, tok->next), start);
    }
    *rest = tok;
    return n;
}

Node *logand(Token **rest, Token *tok)
{
    Node *n = bitor_(&tok, tok);
    while (tok_equal(tok, "&&")) {
        Token *start = tok;
        n = new_logic(ND_LOGAND, n, bitor_(&tok, tok->next), start);
    }
    *rest = tok;
    return n;
}

static Node *bitor_(Token **rest, Token *tok)
{
    Node *n = bitxor_(&tok, tok);
    while (tok_equal(tok, "|")) {
        Token *start = tok;
        n = new_binary(ND_BITOR, n, bitxor_(&tok, tok->next), start);
    }
    *rest = tok;
    return n;
}

static Node *bitxor_(Token **rest, Token *tok)
{
    Node *n = bitand_(&tok, tok);
    while (tok_equal(tok, "^")) {
        Token *start = tok;
        n = new_binary(ND_BITXOR, n, bitand_(&tok, tok->next), start);
    }
    *rest = tok;
    return n;
}

static Node *bitand_(Token **rest, Token *tok)
{
    Node *n = equality(&tok, tok);
    while (tok_equal(tok, "&")) {
        Token *start = tok;
        n = new_binary(ND_BITAND, n, equality(&tok, tok->next), start);
    }
    *rest = tok;
    return n;
}

static Node *equality(Token **rest, Token *tok)
{
    Node *n = relational(&tok, tok);
    for (;;) {
        Token *start = tok;
        if (tok_equal(tok, "==")) {
            n = new_binary(ND_EQ, n, relational(&tok, tok->next), start);
            continue;
        }
        if (tok_equal(tok, "!=")) {
            n = new_binary(ND_NE, n, relational(&tok, tok->next), start);
            continue;
        }
        *rest = tok;
        return n;
    }
}

static Node *relational(Token **rest, Token *tok)
{
    Node *n = shift(&tok, tok);
    for (;;) {
        Token *start = tok;
        if (tok_equal(tok, "<")) {
            n = new_binary(ND_LT, n, shift(&tok, tok->next), start);
            continue;
        }
        if (tok_equal(tok, "<=")) {
            n = new_binary(ND_LE, n, shift(&tok, tok->next), start);
            continue;
        }
        if (tok_equal(tok, ">")) {
            n = new_binary(ND_GT, n, shift(&tok, tok->next), start);
            continue;
        }
        if (tok_equal(tok, ">=")) {
            n = new_binary(ND_GE, n, shift(&tok, tok->next), start);
            continue;
        }
        *rest = tok;
        return n;
    }
}

static Node *shift(Token **rest, Token *tok)
{
    Node *n = add(&tok, tok);
    for (;;) {
        Token *start = tok;
        if (tok_equal(tok, "<<")) {
            n = new_binary(ND_SHL, n, add(&tok, tok->next), start);
            continue;
        }
        if (tok_equal(tok, ">>")) {
            n = new_binary(ND_SHR, n, add(&tok, tok->next), start);
            continue;
        }
        *rest = tok;
        return n;
    }
}

static Node *add(Token **rest, Token *tok)
{
    Node *n = mul(&tok, tok);
    for (;;) {
        Token *start = tok;
        if (tok_equal(tok, "+")) {
            n = new_add(n, mul(&tok, tok->next), start);
            continue;
        }
        if (tok_equal(tok, "-")) {
            n = new_sub(n, mul(&tok, tok->next), start);
            continue;
        }
        *rest = tok;
        return n;
    }
}

static Node *mul(Token **rest, Token *tok)
{
    Node *n = cast_expr(&tok, tok);
    for (;;) {
        Token *start = tok;
        if (tok_equal(tok, "*")) {
            n = new_binary(ND_MUL, n, cast_expr(&tok, tok->next), start);
            continue;
        }
        if (tok_equal(tok, "/")) {
            n = new_binary(ND_DIV, n, cast_expr(&tok, tok->next), start);
            continue;
        }
        if (tok_equal(tok, "%")) {
            n = new_binary(ND_MOD, n, cast_expr(&tok, tok->next), start);
            continue;
        }
        *rest = tok;
        return n;
    }
}

/* (type) expr   and   (type){ initializer } */
Node *cast_expr(Token **rest, Token *tok)
{
    if (tok_equal(tok, "(") && is_typename(tok->next)) {
        Token *start = tok;
        Type *ty = typename_(&tok, tok->next);
        tok = tok_skip(tok, ")");

        if (tok_equal(tok, "{"))
            return unary(rest, start);          /* compound literal: handled in unary */

        {
            Node *e = cast_expr(rest, tok);
            if (ty->kind == TY_VOID) {
                Node *n = new_cast(e, ty_void);
                return n;
            }
            if (is_aggregate(ty) || ty->kind == TY_ARRAY || ty->kind == TY_FUNC) {
                error_tok(start, "cannot cast to %s", type_name(ty));
                return e;
            }
            if (is_aggregate(e->ty)) {
                error_tok(start, "cannot cast a %s to %s", type_name(e->ty), type_name(ty));
                return e;
            }
            {
                Node *c = new_cast(e, ty);
                c->tok = start;
                return c;
            }
        }
    }
    return unary(rest, tok);
}

static Node *new_cond_neg(Node *e, Token *tok)
{
    Node *n;
    if (!is_numeric(e->ty)) {
        error_tok(tok, "invalid operand to unary '-' (%s)", type_name(e->ty));
        return e;
    }
    if (e->ty->kind == TY_BOOL || e->ty->kind == TY_ENUM || e->ty->bits)
        e = new_cast(e, ty_int);
    if (e->kind == ND_NUM)
        return new_num_typed(-e->val, e->ty, tok);
    if (e->kind == ND_FNUM)
        return new_fnum(-e->fval, tok);
    if (is_wide(e->ty))
        return wide_unary(ND_NEG, e, tok);
    n = new_unary(ND_NEG, e, tok);
    n->ty = e->ty;
    return n;
}

/* every level of parentheses, unary operators, casts and sizeof goes through here: a limit turns a runaway
 * nesting (10000 '(' ...) into a diagnostic instead of a stack overflow */
static int expr_nesting;

Node *unary(Token **rest, Token *tok)
{
    Node *n;
    if (++expr_nesting > MAX_NESTING)
        fatal_tok(tok, "expression nested too deeply (limit %d)", MAX_NESTING);
    n = unary_impl(rest, tok);
    expr_nesting--;
    return n;
}

static Node *unary_impl(Token **rest, Token *tok)
{
    Token *start = tok;

    if (tok_equal(tok, "+")) {
        Node *e = cast_expr(rest, tok->next);
        if (!is_numeric(e->ty)) {
            error_tok(start, "invalid operand to unary '+' (%s)", type_name(e->ty));
            return e;
        }
        if (e->ty->kind == TY_BOOL || e->ty->kind == TY_ENUM)
            return new_cast(e, ty_int);
        return e;
    }
    if (tok_equal(tok, "-"))
        return new_cond_neg(cast_expr(rest, tok->next), start);
    if (tok_equal(tok, "&&") && tok->next->kind == TK_IDENT) {
        /* GNU labels as values: say so, rather than "expected an expression" (goto * says the same in parse_stmt.c) */
        error_tok(tok, "label addresses (&&%.*s, computed goto) are not supported", tok->next->len, tok->next->loc);
        *rest = tok->next->next;
        return new_num(0, tok);
    }
    if (tok_equal(tok, "&")) {
        Node *e = cast_expr(rest, tok->next);
        Node *n;
        if (e->kind == ND_COMMA && e->rhs->kind == ND_VAR) {
            /* &(compound literal) */
        }
        if (e->kind == ND_DEREF && e->lhs->ty && e->lhs->ty->kind != TY_FUNC) {
            /* &*p == p */
            return e->lhs;
        }
        if (e->kind != ND_VAR && e->kind != ND_DEREF && e->kind != ND_MEMBER && e->kind != ND_COMMA) {
            error_tok(start, "cannot take the address of this expression");
            return e;
        }
        n = new_unary(ND_ADDR, e, start);
        n->ty = pointer_to(e->ty);
        return n;
    }
    if (tok_equal(tok, "*")) {
        Node *e = cast_expr(rest, tok->next);
        Node *n;
        if (e->ty->kind == TY_FUNC)
            return e;           /* *f is f */
        if (!e->ty->base) {
            error_tok(start, "invalid dereference of non-pointer (%s)", type_name(e->ty));
            return e;
        }
        if (e->ty->base->kind == TY_VOID) {
            error_tok(start, "dereferencing a void pointer");
            return e;
        }
        n = new_unary(ND_DEREF, e, start);
        n->ty = e->ty->base;
        return n;
    }
    if (tok_equal(tok, "!")) {
        Node *e = cast_expr(rest, tok->next);
        Node *n;
        e = to_bool(e);
        if (e->kind == ND_NUM && is_integer(e->ty))
            return new_num(e->val == 0, start);
        n = new_unary(ND_NOT, e, start);
        n->ty = ty_int;
        return n;
    }
    if (tok_equal(tok, "~")) {
        Node *e = cast_expr(rest, tok->next);
        Node *n;
        if (!is_integer(e->ty)) {
            error_tok(start, "invalid operand to '~' (%s)", type_name(e->ty));
            return e;
        }
        if (e->ty->kind == TY_BOOL || e->ty->kind == TY_ENUM || e->ty->bits)
            e = new_cast(e, ty_int);
        if (e->kind == ND_NUM)
            return new_num_typed(~e->val, e->ty, start);
        if (is_wide(e->ty))
            return wide_unary(ND_BITNOT, e, start);
        n = new_unary(ND_BITNOT, e, start);
        n->ty = e->ty;
        return n;
    }
    if (tok_equal(tok, "++"))
        return new_incdec(unary(rest, tok->next), 1, 0, start);
    if (tok_equal(tok, "--"))
        return new_incdec(unary(rest, tok->next), -1, 0, start);

    if (tok_equal(tok, "sizeof")) {
        if (tok_equal(tok->next, "(") && is_typename(tok->next->next)) {
            Type *ty = typename_(&tok, tok->next->next);
            *rest = tok_skip(tok, ")");
            if (ty->kind == TY_ARRAY && ty->array_len < 0)
                error_tok(start, "sizeof applied to an incomplete array type");
            if (ty->is_incomplete)
                error_tok(start, "sizeof applied to an incomplete type");
            return new_num(type_words(ty), start);
        } else {
            Node *e = unary(rest, tok->next);
            if (!e->ty) {
                error_tok(start, "invalid sizeof operand");
                return new_num(1, start);
            }
            if (e->ty->kind == TY_ARRAY && e->ty->array_len < 0)
                error_tok(start, "sizeof applied to an incomplete array type");
            if (opt_stock_dialect && e->kind == ND_VAR && e->var->is_string)
                return new_num(1, start);   /* the stock compiler takes a string literal as a pointer: sizeof "abc" is 1 */
            return new_num(type_words(e->ty), start);
        }
    }
    if (tok_equal(tok, "_Alignof") || tok_equal(tok, "__alignof__") || tok_equal(tok, "__alignof")) {
        if (tok_equal(tok->next, "(") && is_typename(tok->next->next)) {
            (void)typename_(&tok, tok->next->next);
            *rest = tok_skip(tok, ")");
        } else {
            (void)unary(rest, tok->next);
        }
        return new_num(1, start);
    }

    return postfix(rest, tok);
}

static Node *postfix(Token **rest, Token *tok)
{
    Node *n = primary(&tok, tok);
    for (;;) {
        Token *start = tok;
        if (tok_equal(tok, "(")) {
            n = funcall(&tok, tok->next, n);
            continue;
        }
        if (tok_equal(tok, "[")) {
            Node *idx = expr(&tok, tok->next);
            Node *d;
            tok = tok_skip(tok, "]");
            if (!n->ty->base && !(idx->ty && idx->ty->base)) {
                error_tok(start, "subscripted value is not an array or pointer (%s)", type_name(n->ty));
                continue;
            }
            d = new_add(n, idx, start);
            if (!d->ty->base || d->ty->base->kind == TY_VOID) {
                error_tok(start, "cannot subscript a void pointer");
                continue;
            }
            n = new_unary(ND_DEREF, d, start);
            n->ty = d->ty->base;
            continue;
        }
        if (tok_equal(tok, ".")) {
            n = struct_ref(n, tok->next);
            tok = tok->next->next;
            continue;
        }
        if (tok_equal(tok, "->")) {
            Node *d;
            if (!n->ty->base) {
                error_tok(start, "'->' applied to a non-pointer (%s)", type_name(n->ty));
                tok = tok->next->next;
                continue;
            }
            d = new_unary(ND_DEREF, n, start);
            d->ty = n->ty->base;
            n = struct_ref(d, tok->next);
            tok = tok->next->next;
            continue;
        }
        if (tok_equal(tok, "++")) {
            n = new_incdec(n, 1, 1, start);
            tok = tok->next;
            continue;
        }
        if (tok_equal(tok, "--")) {
            n = new_incdec(n, -1, 1, start);
            tok = tok->next;
            continue;
        }
        *rest = tok;
        return n;
    }
}

static Node *funcall(Token **rest, Token *tok, Node *fn)
{
    Type *fty;
    Type *param;
    Node head, *cur = &head;
    Node *n;
    int nargs = 0, words = 0;
    Token *start = tok;

    memset(&head, 0, sizeof head);
    if (fn->ty->kind == TY_FUNC)
        fty = fn->ty;
    else if (fn->ty->kind == TY_PTR && fn->ty->base->kind == TY_FUNC)
        fty = fn->ty->base;
    else {
        error_tok(fn->tok, "called object is not a function or function pointer (%s)", type_name(fn->ty));
        fty = func_type(ty_int);
        fty->is_oldstyle = 1;
    }
    param = fty->params;

    while (!tok_equal(tok, ")")) {
        Node *arg;
        if (cur != &head)
            tok = tok_skip(tok, ",");
        arg = assign(&tok, tok);

        if (param) {
            if (is_aggregate(param)) {
                if (!is_aggregate(arg->ty) || !is_compatible(param, arg->ty))
                    error_tok(arg->tok, "incompatible argument: cannot pass %s as %s",
                              type_name(arg->ty), type_name(param));
            } else if (is_aggregate(arg->ty)) {
                error_tok(arg->tok, "incompatible argument: cannot pass %s as %s",
                          type_name(arg->ty), type_name(param));
            } else {
                check_int_conversion(arg, param, arg->tok, "passing the argument");
                arg = new_cast(arg, param);
            }
            param = param->next;
        } else {
            if (!fty->is_variadic && !fty->is_oldstyle)
                error_tok(arg->tok, "too many arguments to function");
            if (arg->ty->kind == TY_ARRAY)
                arg = new_cast(arg, pointer_to(arg->ty->base));
            else if (arg->ty->kind == TY_FUNC)
                arg = new_cast(arg, pointer_to(arg->ty));
            else if (arg->ty->kind == TY_BOOL || arg->ty->kind == TY_ENUM)
                arg = new_cast(arg, ty_int);
            else if (arg->ty->kind == TY_VOID)
                error_tok(arg->tok, "void expression used as an argument");
        }
        words += type_words(arg->ty);
        nargs++;
        cur = cur->next = arg;
    }
    if (param)
        error_tok(start, "too few arguments to function");
    *rest = tok_skip(tok, ")");

    if (current_fn && !(fn->kind == ND_VAR && fn->var && fn->var->is_function))
        current_fn->makes_indirect_call = 1;
    n = new_node(ND_FUNCALL, start);
    n->lhs = fn;
    n->func_ty = fty;
    n->args = head.next;
    n->ty = fty->return_ty;
    if (is_byaddr(fty->return_ty)) {
        n->var = new_lvar("", fty->return_ty);
        words += 1;
    }
    if (current_fn && words > current_fn->max_args)
        current_fn->max_args = words;
    (void)nargs;
    return n;
}

/* -------------------------------------------------------------- primary */

static Node *stmt_expr(Token **rest, Token *tok)
{
    /* ({ ... }) : tok is the '{' */
    Node *n = new_node(ND_STMT_EXPR, tok);
    Node *last;
    n->body = compound_stmt(rest, tok->next)->body;
    for (last = n->body; last && last->next; last = last->next)
        ;
    if (last && last->kind == ND_EXPR_STMT && last->lhs->ty)
        n->ty = last->lhs->ty;
    else
        n->ty = ty_void;
    return n;
}

static Node *builtin_offsetof(Token **rest, Token *tok)
{
    /* __builtin_offsetof(type, member-designator) */
    Token *start = tok;
    Type *ty;
    int off = 0;
    tok = tok_skip(tok->next, "(");
    ty = typename_(&tok, tok);
    tok = tok_skip(tok, ",");
    for (;;) {
        if (tok->kind == TK_IDENT && !tok_equal(tok, "[")) {
            Member *m;
            Type *cur = ty;
            if (!is_aggregate(cur)) {
                error_tok(tok, "offsetof of a non-struct type");
                break;
            }
            m = get_struct_member(cur, tok);
            if (!m) {
                error_tok(tok, "no member named '%.*s'", tok->len, tok->loc);
                break;
            }
            /* anonymous members: walk into them */
            while (!m->name) {
                off += m->offset;
                cur = m->ty;
                m = get_struct_member(cur, tok);
                if (!m)
                    break;
            }
            if (!m)
                break;
            off += m->offset;
            ty = m->ty;
            tok = tok->next;
        } else if (tok_equal(tok, ".") && tok->next->kind == TK_IDENT) {
            tok = tok->next;
            continue;
        } else if (tok_equal(tok, "[")) {
            long long idx = const_expr(&tok, tok->next);
            tok = tok_skip(tok, "]");
            if (ty->kind != TY_ARRAY) {
                error_tok(tok, "subscript of a non-array in offsetof");
                break;
            }
            ty = ty->base;
            off += (int)idx * type_words(ty);
        } else {
            break;
        }
    }
    *rest = tok_skip(tok, ")");
    return new_num(off, start);
}

/* the type without its top-level qualifiers */
static Type *unqualified(Type *t)
{
    if (t->is_const || t->is_volatile) {
        Type *c = copy_type(t);
        c->is_const = c->is_volatile = 0;
        c->cq = NULL;
        c->origin = t->origin;
        return c;
    }
    return t;
}

/* _Generic ( assignment-expression , type-name : assignment-expression , ... , default : assignment-expression ).
 * The controlling expression is parsed for its type only; of the associated expressions the selected one is the
 * result and the others are dropped (their code is never generated). */
static Node *generic_selection(Token **rest, Token *tok)
{
    Token *start = tok;
    Node *ctrl, *sel = NULL, *dflt = NULL;
    Type *cty;
    tok = tok_skip(tok->next, "(");
    ctrl = assign(&tok, tok);
    cty = ctrl->ty ? ctrl->ty : ty_int;
    if (cty->kind == TY_ARRAY)
        cty = pointer_to(cty->base);
    else if (cty->kind == TY_FUNC)
        cty = pointer_to(cty);
    cty = unqualified(cty);
    while (tok_equal(tok, ",")) {
        tok = tok->next;
        if (tok_equal(tok, "default")) {
            Node *e;
            tok = tok_skip(tok->next, ":");
            e = assign(&tok, tok);
            if (dflt)
                error_tok(start, "_Generic has more than one default association");
            dflt = e;
        } else {
            Token *tt = tok;
            Type *aty = typename_(&tok, tok);
            Node *e;
            tok = tok_skip(tok, ":");
            e = assign(&tok, tok);
            if (type_same(cty, aty)) {
                if (sel)
                    error_tok(tt, "_Generic: more than one association matches '%s'", type_name(cty));
                sel = e;
            }
        }
    }
    *rest = tok_skip(tok, ")");
    if (sel)
        return sel;
    if (dflt)
        return dflt;
    error_tok(start, "_Generic: no association matches '%s' and there is no default", type_name(cty));
    return new_num(0, start);
}

Node *primary(Token **rest, Token *tok)
{
    Token *start = tok;

    /* compound literal:  (type){ initializer }  */
    if (tok_equal(tok, "(") && is_typename(tok->next)) {
        Token *t2 = tok;
        Type *ty = typename_(&t2, tok->next);
        t2 = tok_skip(t2, ")");
        if (tok_equal(t2, "{")) {
            Obj *var;
            Node *n;
            if (!current_fn) {
                var = new_anon_gvar(ty);
                gvar_initializer(&t2, t2, var);
                n = new_var_node(var, start);
            } else {
                Node *init;
                var = new_lvar("", ty);
                init = lvar_initializer(&t2, t2, var);
                n = new_comma(init, new_var_node(var, start), start);
            }
            *rest = t2;
            return n;
        }
    }

    if (tok_equal(tok, "(") && tok_equal(tok->next, "{")) {
        Node *n = stmt_expr(&tok, tok->next);
        *rest = tok_skip(tok, ")");
        return n;
    }

    if (tok_equal(tok, "(")) {
        Node *n = expr(&tok, tok->next);
        *rest = tok_skip(tok, ")");
        return n;
    }

    if (tok->kind == TK_PPNUM) {
        Node *n = convert_number(tok);
        *rest = tok->next;
        return n;
    }

    if (tok->kind == TK_NUM) {
        Node *n;
        if (tok->ty && is_float(tok->ty))
            n = new_fnum(tok->fval, tok);
        else {
            n = new_num(tok->ival, tok);
            n->ty = tok->ty ? tok->ty : ty_int;
        }
        *rest = tok->next;
        return n;
    }

    if (tok->kind == TK_STR) {
        /* adjacent literals are joined */
        int cap = 0, len = 0;
        int *data = NULL;
        Token *t;
        Obj *var;
        Type *elem = ty_spelled(ty_int, SP_CHAR);
        for (t = tok; t->kind == TK_STR; t = t->next) {
            cap += t->slen;
            if (t->strpfx == 3 || t->strpfx == 4)
                elem = ty_uint;
        }
        data = xalloc(sizeof(int) * (size_t)(cap + 1));
        for (t = tok; t->kind == TK_STR; t = t->next) {
            memcpy(data + len, t->sdata, sizeof(int) * (size_t)t->slen);
            len += t->slen;
        }
        var = new_string_literal_ty(data, len, elem);
        *rest = t;
        return new_var_node(var, start);
    }

    if (tok->kind == TK_KEYWORD || tok->kind == TK_IDENT) {
        VarScope *sc;

        if (tok_equal(tok, "__builtin_offsetof"))
            return builtin_offsetof(rest, tok);
        {
            Node *an = parse_atomic_builtin(rest, tok);
            if (an)
                return an;
        }
        if (tok_equal(tok, "_Generic") && tok_equal(tok->next, "("))
            return generic_selection(rest, tok);
        if (tok_equal(tok, "__builtin_types_compatible_p")) {
            Type *a, *b;
            tok = tok_skip(tok->next, "(");
            a = typename_(&tok, tok);
            tok = tok_skip(tok, ",");
            b = typename_(&tok, tok);
            *rest = tok_skip(tok, ")");
            return new_num(type_same(unqualified(a), unqualified(b)), start);
        }
        if (tok_equal(tok, "__builtin_va_start_args") && tok_equal(tok->next, "(") && current_fn) {
            /* the first variable argument: the word after the last named parameter (stdarg.h's va_start) */
            Obj *po, *last = NULL;
            Node *a;
            tok = tok_skip(tok->next, "(");
            *rest = tok_skip(tok, ")");
            for (po = current_fn->params; po; po = po->next)
                if (strcmp(po->name, "__retbuf"))
                    last = po;
            if (!last || !current_fn->ty->is_variadic) {
                error_tok(start, "va_start in a function that is not variadic or has no named parameter");
                return new_num(0, start);
            }
            a = new_unary(ND_ADDR, new_var_node(last, start), start);
            a->ty = pointer_to(last->ty);
            a = new_cast(a, pointer_to(ty_int));
            return new_add(a, new_num(type_words(last->ty), start), start);
        }
        if (tok_equal(tok, "nullptr") && !find_var(tok)) {
            *rest = tok->next;
            return new_cast(new_num(0, start), pointer_to(ty_void));
        }
        if (tok_equal(tok, "__builtin_expect")) {
            Node *e;
            tok = tok_skip(tok->next, "(");
            e = assign(&tok, tok);
            tok = tok_skip(tok, ",");
            (void)assign(&tok, tok);
            *rest = tok_skip(tok, ")");
            return e;
        }
        if (tok_equal(tok, "__builtin_constant_p")) {
            Node *e;
            tok = tok_skip(tok->next, "(");
            e = assign(&tok, tok);
            *rest = tok_skip(tok, ")");
            return new_num(is_const_expr_node(e), start);
        }
        if (tok_equal(tok, "__builtin_frame_address") || tok_equal(tok, "__builtin_return_address")) {
            Node *n = new_node(ND_FRAME, start);
            Node *lvl;
            n->val = tok_equal(tok, "__builtin_return_address");
            tok = tok_skip(tok->next, "(");
            lvl = assign(&tok, tok);
            if (!is_const_expr_node(lvl) || eval(lvl) != 0)
                error_tok(start, "only level 0 is supported for frame and return addresses");
            *rest = tok_skip(tok, ")");
            n->ty = pointer_to(ty_void);
            return n;
        }
        if (tok_equal(tok, "__builtin_unreachable") || tok_equal(tok, "__builtin_trap")) {
            tok = tok_skip(tok->next, "(");
            *rest = tok_skip(tok, ")");
            return new_cast(new_num(0, start), ty_void);
        }
        if (tok_equal(tok, "__func__") || tok_equal(tok, "__FUNCTION__") || tok_equal(tok, "__PRETTY_FUNCTION__")) {
            if (current_fn) {
                int n = (int)strlen(current_fn->name), i;
                int *d = xalloc(sizeof(int) * (size_t)(n + 1));
                for (i = 0; i < n; i++)
                    d[i] = (unsigned char)current_fn->name[i];
                *rest = tok->next;
                return new_var_node(new_string_literal(d, n), start);
            }
        }

        sc = find_var(tok);
        if (sc) {
            *rest = tok->next;
            if (sc->var)
                return new_var_node(sc->var, start);
            if (sc->enum_ty) {
                Node *n = new_num(sc->enum_val, start);
                return n;
            }
            error_tok(start, "'%.*s' is a type name, not a value", tok->len, tok->loc);
            return new_num(0, start);
        }

        if (tok->kind == TK_IDENT && tok_equal(tok->next, "(")) {
            /* implicit declaration: int f() */
            char *name = tok_str(tok);
            Obj *fn;
            warn_kind(tok, "implicit-function", "implicit declaration of function '%s'", name);
            fn = declare_implicit_function(tok);
            *rest = tok->next;
            return new_var_node(fn, start);
        }
        error_tok(tok, "'%.*s' undeclared", tok->len, tok->loc);
        *rest = tok->next;
        return new_num(0, start);
    }

    error_tok(tok, "expected an expression");
    *rest = tok->next ? tok->next : tok;
    if (tok->kind == TK_EOF)
        fatal_tok(tok, "unexpected end of file");
    return new_num(0, start);
}
