/* parse_expr.c -- expressions: node construction with typing, constant
 * evaluation, and the expression grammar. */
#include "parse.h"
#include <ctype.h>
#include <math.h>

/* ---------------------------------------------------------------- nodes */

Node *new_node(NodeKind kind, Token *tok)
{
    Node *n = fn_alloc(sizeof(Node));
    n->kind = kind;
    n->tok = tok;
    n->line = tok ? tok->line : 0;
    return n;
}

static long long wrap(Type *ty, long long v)
{
    if (ty && ty->kind == TY_INT && ty->size == 2)
        return v;                       /* --long-long=64: all 64 bits (an unsigned one is kept as its bit pattern) */
    if (ty && ty->kind == TY_INT && ty->bits) {
        unsigned m = (1u << ty->bits) - 1u, u = (unsigned)v & m;
        if (!ty->is_unsigned && (u & (1u << (ty->bits - 1))))
            return (long long)(int)(u | ~m);
        return (long long)u;
    }
    if (ty && ty->kind == TY_INT && ty->is_unsigned)
        return (long long)(unsigned)v;
    if (ty && ty->kind == TY_BOOL)
        return v != 0;
    return (long long)(int)(unsigned)v;
}

Node *new_num(long long val, Token *tok)
{
    Node *n = new_node(ND_NUM, tok);
    n->val = val;
    n->ty = ty_int;
    return n;
}

Node *new_num_typed(long long val, Type *ty, Token *tok)
{
    Node *n = new_node(ND_NUM, tok);
    n->val = wrap(ty, val);
    n->ty = ty;
    return n;
}

Node *new_fnum(double v, Token *tok)
{
    Node *n = new_node(ND_FNUM, tok);
    n->fval = (double)(float)v;
    n->ty = ty_float;
    return n;
}

Node *new_var_node(Obj *var, Token *tok)
{
    Node *n = new_node(ND_VAR, tok);
    n->var = var;
    n->ty = var->ty;
    var->used = 1;
    if (!var->is_local)
        note_ref(var);
    return n;
}

Node *new_unary(NodeKind kind, Node *e, Token *tok)
{
    Node *n = new_node(kind, tok);
    n->lhs = e;
    return n;
}

static int is_num_node(Node *n)
{
    return n->kind == ND_NUM;
}

int is_boolish(Node *n)
{
    switch (n->kind) {
    case ND_EQ: case ND_NE: case ND_LT: case ND_LE: case ND_GT: case ND_GE:
    case ND_NOT: case ND_LOGAND: case ND_LOGOR:
        return 1;
    default:
        return 0;
    }
}

/* An implicit conversion between a pointer and an integer (assignment, initializer, argument, return): C requires a
 * diagnostic, and the stock compiler refuses it (even `int *p = 0`, which C allows: a null pointer constant). */
void check_int_conversion(Node *e, Type *to, Token *tok, const char *what)
{
    Type *from = e->ty;
    int from_ptr, to_ptr;
    if (!from || !to)
        return;
    from_ptr = from->kind == TY_PTR || from->kind == TY_ARRAY || from->kind == TY_FUNC;
    to_ptr = to->kind == TY_PTR;
    if (to_ptr && is_integer(from) && from->kind != TY_BOOL && !(e->kind == ND_NUM && e->val == 0))
        warn_kind(tok, "int-conversion", "%s makes a pointer (%s) from an integer (%s) without a cast", what,
                  type_name(to), type_name(from));
    else if (from_ptr && is_integer(to) && to->kind != TY_BOOL)
        warn_kind(tok, "int-conversion", "%s makes an integer (%s) from a pointer (%s) without a cast", what,
                  type_name(to), type_name(from));
}

Node *new_cast(Node *e, Type *ty)
{
    Node *n;

    /* the integer constant 0 is a null pointer constant: as a pointer it has the value of NULL */
    if (e->kind == ND_NUM && e->val == 0 && ty->kind == TY_PTR && e->ty && is_integer(e->ty) && opt_null_value != 0 &&
        !opt_stock_dialect)                 /* (the stock compiler's (int*)0 is address 0, which is not NULL) */
        return new_num_typed(opt_null_value, ty, e->tok);
    /* fold constants */
    if (e->kind == ND_NUM && (is_integer(ty) || ty->kind == TY_PTR)) {
        if (is_integer(e->ty) || e->ty->kind == TY_PTR) {
            Node *r = new_num_typed(e->val, ty, e->tok);
            return r;
        }
    }
    if (e->kind == ND_NUM && is_float(ty)) {
        Node *r = new_fnum(is_wide(e->ty) && e->ty->is_unsigned ? (double)(unsigned long long)e->val :
                           e->ty->is_unsigned ? (double)(unsigned)e->val : (double)e->val, e->tok);
        r->ty = ty;
        return r;
    }
    if (e->kind == ND_FNUM && is_float(ty)) {
        if (e->ty != ty) {
            Node *r = new_fnum(e->fval, e->tok);
            r->ty = ty;
            return r;
        }
        return e;
    }
    if (e->kind == ND_FNUM && (is_integer(ty) || ty->kind == TY_PTR)) {
        if (ty->kind == TY_BOOL)
            return new_num_typed(e->fval != 0, ty, e->tok);
        if (is_wide(ty) && ty->is_unsigned)
            return new_num_typed(e->fval <= 0 ? 0 : (long long)(unsigned long long)e->fval, ty, e->tok);
        return new_num_typed((long long)e->fval, ty, e->tok);
    }
    if (opt_ll64 && e->ty && (is_wide(e->ty) || is_wide(ty)) && e->ty != ty)
        return wide_cast(e, ty);        /* parse_wide.c */
    if (ty->kind == TY_BOOL && e->ty && is_boolish(e)) {
        e->ty = ty_int;         /* already 0/1 */
        return e;
    }

    n = new_node(ND_CAST, e->tok);
    n->lhs = e;
    n->ty = ty;
    return n;
}

int is_null_const(Node *n)
{
    if (n->kind == ND_NUM && n->val == 0 && !is_pointer(n->ty))
        return 1;
    if (n->kind == ND_CAST && n->ty->kind == TY_PTR && n->lhs->kind == ND_NUM && n->lhs->val == 0)
        return 1;
    return 0;
}

/* Convert an operand so it can be used as a condition: nothing to do in the
 * tree (the code generator tests for non-zero), but arrays decay and
 * structs are rejected. */
Node *to_bool(Node *n)
{
    if (!n->ty)
        return n;
    if (n->ty->kind == TY_STRUCT || n->ty->kind == TY_UNION)
        error_tok(n->tok, "used struct/union type value where scalar is required");
    if (is_wide(n->ty))
        return wide_bool(n);            /* --long-long=64 */
    return n;
}

static void usual_arith_conv(Node **lhs, Node **rhs)
{
    Type *ty = get_common_type((*lhs)->ty, (*rhs)->ty);
    *lhs = new_cast(*lhs, ty);
    *rhs = new_cast(*rhs, ty);
}

/* ------------------------------------------------------------ constants */

static Node *fold_binary(NodeKind kind, Node *lhs, Node *rhs, Token *tok)
{
    Type *ty = lhs->ty;
    if (is_num_node(lhs) && is_num_node(rhs) && is_wide(lhs->ty)) {
        /* --long-long=64: in 64 bits (a shift's count is an int) */
        unsigned long long a = (unsigned long long)lhs->val, b = (unsigned long long)rhs->val, r;
        long long sa = lhs->val, sb = rhs->val;
        int u = ty->is_unsigned;
        switch (kind) {
        case ND_ADD: r = a + b; break;
        case ND_SUB: r = a - b; break;
        case ND_MUL: r = a * b; break;
        case ND_DIV:
            if (b == 0) return NULL;
            r = u ? a / b : (sb == -1 ? 0 - a : (unsigned long long)(sa / sb));
            break;
        case ND_MOD:
            if (b == 0) return NULL;
            r = u ? a % b : (sb == -1 ? 0 : (unsigned long long)(sa % sb));
            break;
        case ND_BITAND: r = a & b; break;
        case ND_BITOR: r = a | b; break;
        case ND_BITXOR: r = a ^ b; break;
        case ND_SHL:
            if (sb < 0 || sb > 63) return NULL;
            r = a << sb;
            break;
        case ND_SHR:
            if (sb < 0 || sb > 63) return NULL;
            r = u ? a >> sb : (sa < 0 ? ~(~a >> sb) : a >> sb);
            break;
        case ND_EQ: return new_num_typed(a == b, ty_int, tok);
        case ND_NE: return new_num_typed(a != b, ty_int, tok);
        case ND_LT: return new_num_typed(u ? a < b : sa < sb, ty_int, tok);
        case ND_LE: return new_num_typed(u ? a <= b : sa <= sb, ty_int, tok);
        case ND_GT: return new_num_typed(u ? a > b : sa > sb, ty_int, tok);
        case ND_GE: return new_num_typed(u ? a >= b : sa >= sb, ty_int, tok);
        default: return NULL;
        }
        return new_num_typed((long long)r, ty, tok);
    }
    if (is_num_node(lhs) && is_num_node(rhs) && is_integer(lhs->ty) && is_integer(rhs->ty)) {
        long long a = lhs->val, b = rhs->val, r;
        int u = ty->kind == TY_INT && ty->is_unsigned;
        switch (kind) {
        case ND_ADD: r = a + b; break;
        case ND_SUB: r = a - b; break;
        case ND_MUL: r = (long long)((unsigned)a * (unsigned)b); break;
        case ND_DIV:
            if (b == 0) return NULL;
            r = u ? (long long)((unsigned)a / (unsigned)b) : (long long)((int)a / (int)b);
            if (!u && (int)a == (-2147483647 - 1) && (int)b == -1) r = a;
            break;
        case ND_MOD:
            if (b == 0) return NULL;
            r = u ? (long long)((unsigned)a % (unsigned)b) : (long long)((int)a % (int)b);
            if (!u && (int)a == (-2147483647 - 1) && (int)b == -1) r = 0;
            break;
        case ND_BITAND: r = a & b; break;
        case ND_BITOR: r = a | b; break;
        case ND_BITXOR: r = a ^ b; break;
        case ND_SHL:
            if (b < 0 || b > 31) return NULL;
            r = (long long)((unsigned)a << (unsigned)b);
            break;
        case ND_SHR:
            if (b < 0 || b > 31) return NULL;
            r = u || opt_stock_dialect ? (long long)((unsigned)a >> (unsigned)b) : (long long)((int)a >> (int)b);
            break;
        case ND_EQ: return new_num_typed(a == b, ty_int, tok);
        case ND_NE: return new_num_typed(a != b, ty_int, tok);
        case ND_LT: return new_num_typed(u ? (unsigned)a < (unsigned)b : (int)a < (int)b, ty_int, tok);
        case ND_LE: return new_num_typed(u ? (unsigned)a <= (unsigned)b : (int)a <= (int)b, ty_int, tok);
        case ND_GT: return new_num_typed(u ? (unsigned)a > (unsigned)b : (int)a > (int)b, ty_int, tok);
        case ND_GE: return new_num_typed(u ? (unsigned)a >= (unsigned)b : (int)a >= (int)b, ty_int, tok);
        default: return NULL;
        }
        return new_num_typed(r, ty, tok);
    }
    if (lhs->kind == ND_FNUM && rhs->kind == ND_FNUM) {
        double a = lhs->fval, b = rhs->fval;
        switch (kind) {
        case ND_ADD: return new_fnum(a + b, tok);
        case ND_SUB: return new_fnum(a - b, tok);
        case ND_MUL: return new_fnum(a * b, tok);
        case ND_DIV: return b == 0 ? NULL : new_fnum(a / b, tok);
        case ND_EQ: return new_num_typed(a == b, ty_int, tok);
        case ND_NE: return new_num_typed(a != b, ty_int, tok);
        case ND_LT: return new_num_typed(a < b, ty_int, tok);
        case ND_LE: return new_num_typed(a <= b, ty_int, tok);
        case ND_GT: return new_num_typed(a > b, ty_int, tok);
        case ND_GE: return new_num_typed(a >= b, ty_int, tok);
        default: return NULL;
        }
    }
    return NULL;
}

Node *new_binary(NodeKind kind, Node *lhs, Node *rhs, Token *tok)
{
    Node *n;
    switch (kind) {
    case ND_MUL: case ND_DIV: case ND_ADD: case ND_SUB:
        if (!is_numeric(lhs->ty) || !is_numeric(rhs->ty))
            error_tok(tok, "invalid operands to binary operator (%s and %s)",
                      type_name(lhs->ty), type_name(rhs->ty));
        usual_arith_conv(&lhs, &rhs);
        break;
    case ND_MOD: case ND_BITAND: case ND_BITOR: case ND_BITXOR:
        if (!is_integer(lhs->ty) || !is_integer(rhs->ty))
            error_tok(tok, "invalid operands to binary operator (%s and %s): integer required",
                      type_name(lhs->ty), type_name(rhs->ty));
        usual_arith_conv(&lhs, &rhs);
        break;
    case ND_SHL: case ND_SHR:
        if (!is_integer(lhs->ty) || !is_integer(rhs->ty))
            error_tok(tok, "invalid operands to shift (%s and %s): integer required",
                      type_name(lhs->ty), type_name(rhs->ty));
        if (!is_wide(lhs->ty))
            lhs = new_cast(lhs, lhs->ty->kind == TY_INT && lhs->ty->is_unsigned ? ty_uint : ty_int);
        rhs = new_cast(rhs, ty_int);
        break;
    case ND_EQ: case ND_NE: case ND_LT: case ND_LE: case ND_GT: case ND_GE:
        if (lhs->ty->kind == TY_FUNC)
            lhs = new_cast(lhs, pointer_to(lhs->ty));
        if (rhs->ty->kind == TY_FUNC)
            rhs = new_cast(rhs, pointer_to(rhs->ty));
        if (is_pointer(lhs->ty) || is_pointer(rhs->ty)) {
            /* pointers (or an integer compared with a pointer): plain word compare; a literal 0 means NULL */
            if (is_wide(lhs->ty))
                lhs = new_cast(lhs, ty_uint);
            if (is_wide(rhs->ty))
                rhs = new_cast(rhs, ty_uint);
            if (is_pointer(lhs->ty) && rhs->kind == ND_NUM && rhs->val == 0 && is_integer(rhs->ty))
                rhs = new_cast(rhs, lhs->ty->kind == TY_ARRAY ? pointer_to(lhs->ty->base) : lhs->ty);
            else if (is_pointer(rhs->ty) && lhs->kind == ND_NUM && lhs->val == 0 && is_integer(lhs->ty))
                lhs = new_cast(lhs, rhs->ty->kind == TY_ARRAY ? pointer_to(rhs->ty->base) : rhs->ty);
            if (!(is_pointer(lhs->ty) || is_integer(lhs->ty)) ||
                !(is_pointer(rhs->ty) || is_integer(rhs->ty)))
                error_tok(tok, "invalid operands to comparison (%s and %s)",
                          type_name(lhs->ty), type_name(rhs->ty));
        } else if (is_numeric(lhs->ty) && is_numeric(rhs->ty)) {
            usual_arith_conv(&lhs, &rhs);
        } else if (opt_stock_dialect && (kind == ND_EQ || kind == ND_NE) && is_aggregate(lhs->ty) &&
                   lhs->ty->kind != TY_ARRAY && is_aggregate(rhs->ty) && is_compatible(lhs->ty, rhs->ty)) {
            /* the stock dialect compares two structs or unions word by word (gen.c: cmps), as the stock compiler does */
        } else {
            error_tok(tok, "invalid operands to comparison (%s and %s)",
                      type_name(lhs->ty), type_name(rhs->ty));
        }
        break;
    default:
        break;
    }

    n = fold_binary(kind, lhs, rhs, tok);
    if (n)
        return n;
    if (lhs->ty && is_wide(lhs->ty) && kind != ND_LOGAND && kind != ND_LOGOR)
        return wide_binary(kind, lhs, rhs, tok);        /* --long-long=64: a call (parse_wide.c) */

    n = new_node(kind, tok);
    n->lhs = lhs;
    n->rhs = rhs;
    switch (kind) {
    case ND_EQ: case ND_NE: case ND_LT: case ND_LE: case ND_GT: case ND_GE:
        n->ty = ty_int;
        break;
    default:
        n->ty = lhs->ty;
        break;
    }
    return n;
}

Node *new_add(Node *lhs, Node *rhs, Token *tok)
{
    if (is_numeric(lhs->ty) && is_numeric(rhs->ty))
        return new_binary(ND_ADD, lhs, rhs, tok);

    if (lhs->ty->base && rhs->ty->base)
        error_tok(tok, "invalid operands: cannot add two pointers");

    /* canonicalise  num + ptr  to  ptr + num */
    if (!lhs->ty->base && rhs->ty->base) {
        Node *t = lhs;
        lhs = rhs;
        rhs = t;
    }
    if (!lhs->ty->base || !is_integer(rhs->ty)) {
        error_tok(tok, "invalid operands to '+' (%s and %s)", type_name(lhs->ty), type_name(rhs->ty));
        return lhs;
    }
    {
        int sz = type_words(lhs->ty->base);
        Node *n;
        if (lhs->ty->base->kind == TY_FUNC)
            sz = 1;
        rhs = new_cast(rhs, ty_int);
        if (sz != 1)
            rhs = new_binary(ND_MUL, rhs, new_num(sz, tok), tok);
        n = new_node(ND_ADD, tok);
        n->lhs = lhs;
        n->rhs = rhs;
        n->ty = lhs->ty->kind == TY_ARRAY ? pointer_to(lhs->ty->base) : lhs->ty;
        if (rhs->kind == ND_NUM && rhs->val == 0)
            return n->lhs->ty == n->ty ? lhs : n;
        return n;
    }
}

Node *new_sub(Node *lhs, Node *rhs, Token *tok)
{
    if (is_numeric(lhs->ty) && is_numeric(rhs->ty))
        return new_binary(ND_SUB, lhs, rhs, tok);

    /* ptr - num */
    if (lhs->ty->base && is_integer(rhs->ty)) {
        int sz = type_words(lhs->ty->base);
        Node *n;
        rhs = new_cast(rhs, ty_int);
        if (sz != 1)
            rhs = new_binary(ND_MUL, rhs, new_num(sz, tok), tok);
        n = new_node(ND_SUB, tok);
        n->lhs = lhs;
        n->rhs = rhs;
        n->ty = lhs->ty->kind == TY_ARRAY ? pointer_to(lhs->ty->base) : lhs->ty;
        return n;
    }

    /* ptr - ptr : number of elements */
    if (lhs->ty->base && rhs->ty->base) {
        int sz = type_words(lhs->ty->base);
        Node *n = new_node(ND_SUB, tok);
        n->lhs = lhs;
        n->rhs = rhs;
        n->ty = ty_int;
        if (sz != 1)
            return new_binary(ND_DIV, n, new_num(sz, tok), tok);
        return n;
    }

    error_tok(tok, "invalid operands to '-' (%s and %s)", type_name(lhs->ty), type_name(rhs->ty));
    return lhs;
}

static int lvalue_ok(Node *n)
{
    switch (n->kind) {
    case ND_VAR: case ND_DEREF: case ND_MEMBER:
        return 1;
    case ND_COMMA:
        return lvalue_ok(n->rhs);
    default:
        return 0;
    }
}

/* The stock dialect takes the result of an assignment as an lvalue, the variable assigned to: `(B += 17) = p` (the
 * stock compiler's Tests/ArrayPositions.c).  Only for a plain variable, so nothing is evaluated twice: it becomes
 * `((B += 17), B) = p`. */
static Node *stock_lvalue(Node *n)
{
    Node *v, *c;
    if (!opt_stock_dialect || (n->kind != ND_ASSIGN && n->kind != ND_OPASSIGN) || n->lhs->kind != ND_VAR)
        return n;
    v = xalloc(sizeof(Node));
    *v = *n->lhs;
    c = new_node(ND_COMMA, n->tok);
    c->lhs = n;
    c->rhs = v;
    c->ty = v->ty;
    return c;
}

int assign_to_const_ok;     /* set while a stock-dialect start-up initializer of a const global is built (parse_init.c) */

Node *new_assign(Node *lhs, Node *rhs, Token *tok)
{
    Node *n;
    lhs = stock_lvalue(lhs);
    if (!lvalue_ok(lhs)) {
        error_tok(tok, "expression is not assignable");
        return lhs;
    }
    if (lhs->ty->kind == TY_ARRAY) {
        error_tok(tok, "array type is not assignable");
        return lhs;
    }
    if (lhs->ty->kind == TY_FUNC) {
        error_tok(tok, "function is not assignable");
        return lhs;
    }
    if (lhs->ty->is_const && !assign_to_const_ok)
        error_tok(tok, "assignment to const-qualified object");
    if (is_aggregate(lhs->ty)) {
        if (!is_aggregate(rhs->ty) || !is_compatible(lhs->ty, rhs->ty))
            error_tok(tok, "cannot assign %s to %s", type_name(rhs->ty), type_name(lhs->ty));
    } else if (is_aggregate(rhs->ty)) {
        error_tok(tok, "cannot assign %s to %s", type_name(rhs->ty), type_name(lhs->ty));
    } else {
        if (rhs->ty->kind == TY_VOID)
            error_tok(tok, "cannot assign void to %s", type_name(lhs->ty));
        check_int_conversion(rhs, lhs->ty, tok, "assignment");
        rhs = new_cast(rhs, lhs->ty->kind == TY_ARRAY ? pointer_to(lhs->ty->base) : lhs->ty);
    }
    n = new_node(ND_ASSIGN, tok);
    n->lhs = lhs;
    n->rhs = rhs;
    n->ty = lhs->ty;
    return n;
}

/* a op= b : the operation is done in the common type, then converted back */
Node *new_opassign(NodeKind op, Node *lhs, Node *rhs, Token *tok)
{
    Node *n;
    lhs = stock_lvalue(lhs);
    if (!lvalue_ok(lhs)) {
        error_tok(tok, "expression is not assignable");
        return lhs;
    }
    if (lhs->ty->is_const)
        error_tok(tok, "assignment to const-qualified object");
    if (opt_ll64 && lhs->ty->kind != TY_PTR && rhs->ty && is_numeric(lhs->ty) && is_numeric(rhs->ty) &&
        (is_wide(lhs->ty) || is_wide(rhs->ty)))
        return wide_opassign(op, lhs, rhs, tok);        /* a = a op b (parse_wide.c) */
    n = new_node(ND_OPASSIGN, tok);
    n->val = op;
    n->lhs = lhs;
    n->ty = lhs->ty;

    if (lhs->ty->kind == TY_PTR && (op == ND_ADD || op == ND_SUB) && is_integer(rhs->ty)) {
        int sz = type_words(lhs->ty->base);
        rhs = new_cast(rhs, ty_int);
        if (sz != 1)
            rhs = new_binary(ND_MUL, rhs, new_num(sz, tok), tok);
        n->rhs = rhs;
        n->cty = ty_int;
        return n;
    }
    if (!is_numeric(lhs->ty) || !is_numeric(rhs->ty)) {
        if (lhs->ty->kind == TY_PTR && is_integer(rhs->ty)) {
            error_tok(tok, "invalid operands to compound assignment");
            return lhs;
        }
        error_tok(tok, "invalid operands to compound assignment (%s and %s)",
                  type_name(lhs->ty), type_name(rhs->ty));
        return lhs;
    }
    switch (op) {
    case ND_MOD: case ND_BITAND: case ND_BITOR: case ND_BITXOR: case ND_SHL: case ND_SHR:
        if (!is_integer(lhs->ty) || !is_integer(rhs->ty)) {
            error_tok(tok, "invalid operands to compound assignment: integer required");
            return lhs;
        }
        break;
    default:
        break;
    }
    if (op == ND_SHL || op == ND_SHR) {
        n->cty = lhs->ty->kind == TY_INT && lhs->ty->is_unsigned ? ty_uint : ty_int;
        n->rhs = new_cast(rhs, ty_int);
    } else {
        n->cty = get_common_type(lhs->ty, rhs->ty);
        n->rhs = new_cast(rhs, n->cty);
    }
    return n;
}

Node *new_incdec(Node *lhs, int delta, int is_post, Token *tok)
{
    Node *n;
    if (!lvalue_ok(lhs)) {
        error_tok(tok, "expression is not assignable");
        return lhs;
    }
    if (lhs->ty->is_const)
        error_tok(tok, "increment/decrement of const-qualified object");
    if (!is_scalar(lhs->ty)) {
        error_tok(tok, "invalid operand to increment/decrement (%s)", type_name(lhs->ty));
        return lhs;
    }
    if (is_wide(lhs->ty))
        return wide_incdec(lhs, delta, is_post, tok);   /* parse_wide.c */
    n = new_node(ND_INCDEC, tok);
    n->lhs = lhs;
    n->ty = lhs->ty;
    n->is_post = is_post;
    n->val = delta;
    if (lhs->ty->kind == TY_PTR)
        n->val = delta * type_words(lhs->ty->base);
    return n;
}

/* --------------------------------------------------------- struct members */

Member *get_struct_member(Type *ty, Token *tok)
{
    Member *mem;
    for (mem = ty->members; mem; mem = mem->next) {
        if (!mem->name && is_aggregate(mem->ty)) {
            if (get_struct_member(mem->ty, tok))
                return mem;
            continue;
        }
        if (mem->name && (int)strlen(mem->name) == tok->len && !strncmp(mem->name, tok->loc, (size_t)tok->len))
            return mem;
    }
    return NULL;
}

Node *struct_ref(Node *node, Token *tok)
{
    if (!node->ty || !is_aggregate(node->ty)) {
        error_tok(node->tok, "not a struct or union (%s)", node->ty ? type_name(node->ty) : "?");
        return node;
    }
    if (node->ty->is_incomplete) {
        error_tok(tok, "member access on incomplete type %s", type_name(node->ty));
        return node;
    }
    for (;;) {
        Member *mem = get_struct_member(node->ty, tok);
        Node *n;
        if (!mem) {
            error_tok(tok, "no member named '%.*s' in %s", tok->len, tok->loc, type_name(node->ty));
            return node;
        }
        n = new_unary(ND_MEMBER, node, tok);
        n->member = mem;
        n->ty = mem->ty;
        if (mem->ty->is_const || node->ty->is_const)
            n->ty = qualify(mem->ty, 1, 0);
        node = n;
        if (mem->name)
            break;
    }
    return node;
}

/* ------------------------------------------------------- constant evaluation */

static long long eval_rval(Node *node, Obj **label);

/* a const-qualified integer object (not an array): what the stock compiler lets a global initializer use */
static int is_const_integer_object(Obj *var)
{
    return !var->is_function && var->ty && var->ty->kind != TY_ARRAY && is_integer(var->ty) && is_const_object(var->ty);
}

double eval_double(Node *n)
{
    if (is_integer(n->ty)) {
        if (is_wide(n->ty) && n->ty->is_unsigned)
            return (double)(unsigned long long)eval(n);
        if (n->ty->is_unsigned)
            return (double)(unsigned)eval(n);
        return (double)eval(n);
    }
    switch (n->kind) {
    case ND_FNUM:
        return n->fval;
    case ND_ADD: return (double)(float)(eval_double(n->lhs) + eval_double(n->rhs));
    case ND_SUB: return (double)(float)(eval_double(n->lhs) - eval_double(n->rhs));
    case ND_MUL: return (double)(float)(eval_double(n->lhs) * eval_double(n->rhs));
    case ND_DIV: return (double)(float)(eval_double(n->lhs) / eval_double(n->rhs));
    case ND_NEG: return -eval_double(n->lhs);
    case ND_COND: return eval(n->cond) ? eval_double(n->then) : eval_double(n->els);
    case ND_COMMA: return eval_double(n->rhs);
    case ND_CAST:
        if (is_float(n->lhs->ty))
            return eval_double(n->lhs);
        if (n->lhs->ty->kind == TY_INT && n->lhs->ty->is_unsigned)
            return (double)(unsigned)eval(n->lhs);
        return (double)eval(n->lhs);
    default:
        break;
    }
    error_tok(n->tok, "not a compile-time constant");
    return 0;
}

long long eval(Node *node)
{
    return eval2(node, NULL);
}

long long eval2(Node *node, Obj **label)
{
    int u;
    if (!node->ty) {
        error_tok(node->tok, "not a compile-time constant");
        return 0;
    }
    if (is_float(node->ty)) {
        if (node->kind == ND_FNUM || node->kind == ND_CAST || node->kind == ND_ADD ||
            node->kind == ND_SUB || node->kind == ND_MUL || node->kind == ND_DIV ||
            node->kind == ND_NEG || node->kind == ND_COND || node->kind == ND_COMMA) {
            /* integer view of a float constant: truncate */
            return (long long)eval_double(node);
        }
    }
    u = node->ty->kind == TY_INT && node->ty->is_unsigned;
    switch (node->kind) {
    case ND_ADD: return wrap(node->ty, eval2(node->lhs, label) + eval(node->rhs));
    case ND_SUB: return wrap(node->ty, eval2(node->lhs, label) - eval(node->rhs));
    case ND_MUL: return wrap(node->ty, (long long)((unsigned)eval(node->lhs) * (unsigned)eval(node->rhs)));
    case ND_DIV: {
        long long a = eval(node->lhs), b = eval(node->rhs);
        if (b == 0) { error_tok(node->tok, "division by zero in constant expression"); return 0; }
        return wrap(node->ty, u ? (long long)((unsigned)a / (unsigned)b) : (long long)((int)a / (int)b));
    }
    case ND_MOD: {
        long long a = eval(node->lhs), b = eval(node->rhs);
        if (b == 0) { error_tok(node->tok, "division by zero in constant expression"); return 0; }
        return wrap(node->ty, u ? (long long)((unsigned)a % (unsigned)b) : (long long)((int)a % (int)b));
    }
    case ND_NEG: return wrap(node->ty, -eval(node->lhs));
    case ND_BITAND: return wrap(node->ty, eval(node->lhs) & eval(node->rhs));
    case ND_BITOR: return wrap(node->ty, eval(node->lhs) | eval(node->rhs));
    case ND_BITXOR: return wrap(node->ty, eval(node->lhs) ^ eval(node->rhs));
    case ND_SHL: return wrap(node->ty, (long long)((unsigned)eval(node->lhs) << (eval(node->rhs) & 31)));
    case ND_SHR:
        if (u || opt_stock_dialect)         /* the stock compiler's >> is logical for int too */
            return wrap(node->ty, (long long)((unsigned)eval(node->lhs) >> (eval(node->rhs) & 31)));
        return wrap(node->ty, (long long)((int)eval(node->lhs) >> (eval(node->rhs) & 31)));
    case ND_EQ: {
        Type *t = node->lhs->ty;
        if (is_float(t)) return eval_double(node->lhs) == eval_double(node->rhs);
        return eval(node->lhs) == eval(node->rhs);
    }
    case ND_NE: {
        Type *t = node->lhs->ty;
        if (is_float(t)) return eval_double(node->lhs) != eval_double(node->rhs);
        return eval(node->lhs) != eval(node->rhs);
    }
    case ND_LT: case ND_LE: case ND_GT: case ND_GE: {
        Type *t = node->lhs->ty;
        if (is_float(t)) {
            double a = eval_double(node->lhs), b = eval_double(node->rhs);
            return node->kind == ND_LT ? a < b : node->kind == ND_LE ? a <= b :
                   node->kind == ND_GT ? a > b : a >= b;
        }
        {
            long long a = eval(node->lhs), b = eval(node->rhs);
            if (t->kind == TY_INT && t->is_unsigned) {
                unsigned x = (unsigned)a, y = (unsigned)b;
                return node->kind == ND_LT ? x < y : node->kind == ND_LE ? x <= y :
                       node->kind == ND_GT ? x > y : x >= y;
            }
            return node->kind == ND_LT ? a < b : node->kind == ND_LE ? a <= b :
                   node->kind == ND_GT ? a > b : a >= b;
        }
    }
    case ND_COND:
        return eval(node->cond) ? eval2(node->then, label) : eval2(node->els, label);
    case ND_COMMA:
        return eval2(node->rhs, label);
    case ND_NOT:
        if (is_float(node->lhs->ty)) return !eval_double(node->lhs);
        return !eval(node->lhs);
    case ND_BITNOT: return wrap(node->ty, ~eval(node->lhs));
    case ND_LOGAND:
        return (is_float(node->lhs->ty) ? eval_double(node->lhs) != 0 : eval(node->lhs) != 0) &&
               (is_float(node->rhs->ty) ? eval_double(node->rhs) != 0 : eval(node->rhs) != 0);
    case ND_LOGOR:
        return (is_float(node->lhs->ty) ? eval_double(node->lhs) != 0 : eval(node->lhs) != 0) ||
               (is_float(node->rhs->ty) ? eval_double(node->rhs) != 0 : eval(node->rhs) != 0);
    case ND_CAST: {
        long long val;
        if (is_float(node->lhs->ty)) {
            double d = eval_double(node->lhs);
            if (node->ty->kind == TY_BOOL)
                return d != 0;
            val = (long long)d;
        } else {
            val = eval2(node->lhs, label);
        }
        if (is_integer(node->ty) || node->ty->kind == TY_PTR)
            return wrap(node->ty, val);
        return val;
    }
    case ND_ADDR:
        return eval_rval(node->lhs, label);
    case ND_MEMBER:
        if (!label) {
            error_tok(node->tok, "not a compile-time constant");
            return 0;
        }
        if (node->ty->kind != TY_ARRAY) {
            error_tok(node->tok, "invalid initializer");
            return 0;
        }
        return eval_rval(node->lhs, label) + node->member->offset;
    case ND_VAR:
        if (node->var->has_cval)
            return node->var->cval;
        if (!label) {
            if (is_const_integer_object(node->var))
                error_tok(node->tok, "'%s' is a const object, not a constant expression in C: use a #define or an enum "
                          "constant", node->var->name);
            else
                error_tok(node->tok, "not a compile-time constant");
            return 0;
        }
        if (node->var->ty->kind != TY_ARRAY && node->var->ty->kind != TY_FUNC) {
            if (is_const_integer_object(node->var))
                error_tok(node->tok, "initializer element is not a compile-time constant: '%s' is a const object, not a "
                          "constant expression in C (the stock compiler accepts this: --stock-mode runs the initializer "
                          "at start-up; or use a #define or an enum constant)", node->var->name);
            else
                error_tok(node->tok, "invalid initializer");
            return 0;
        }
        if (node->var->is_local) {
            error_tok(node->tok, "address of a local variable is not a constant");
            return 0;
        }
        *label = node->var;
        return 0;
    case ND_NUM:
        return node->val;
    case ND_FNUM:
        return (long long)node->fval;
    default:
        break;
    }
    error_tok(node->tok, "not a compile-time constant");
    return 0;
}

static long long eval_rval(Node *node, Obj **label)
{
    switch (node->kind) {
    case ND_VAR:
        if (node->var->is_local) {
            error_tok(node->tok, "address of a local variable is not a constant");
            return 0;
        }
        if (!label) {
            error_tok(node->tok, "not a compile-time constant");
            return 0;
        }
        *label = node->var;
        return 0;
    case ND_DEREF:
        return eval2(node->lhs, label);
    case ND_MEMBER:
        return eval_rval(node->lhs, label) + node->member->offset;
    default:
        break;
    }
    error_tok(node->tok, "invalid initializer");
    return 0;
}

int is_const_expr_node(Node *n)
{
    switch (n->kind) {
    case ND_NUM: case ND_FNUM:
        return 1;
    case ND_VAR:
        return n->var->has_cval;
    case ND_ADD: case ND_SUB: case ND_MUL: case ND_DIV: case ND_MOD:
    case ND_BITAND: case ND_BITOR: case ND_BITXOR: case ND_SHL: case ND_SHR:
    case ND_EQ: case ND_NE: case ND_LT: case ND_LE: case ND_GT: case ND_GE:
    case ND_LOGAND: case ND_LOGOR:
        return is_const_expr_node(n->lhs) && is_const_expr_node(n->rhs);
    case ND_NEG: case ND_NOT: case ND_BITNOT: case ND_CAST:
        return is_const_expr_node(n->lhs);
    case ND_COND:
        return is_const_expr_node(n->cond) && is_const_expr_node(n->then) && is_const_expr_node(n->els);
    case ND_COMMA:
        return is_const_expr_node(n->lhs) && is_const_expr_node(n->rhs);
    default:
        return 0;
    }
}

long long const_expr(Token **rest, Token *tok)
{
    Node *n = conditional(rest, tok);
    return eval(n);
}

/* --------------------------------------------------------- number literals */

Node *convert_number(Token *tok)
{
    char *s = tok_str(tok);
    char *p = s;
    int base = 10;
    {
        char *w = s, *r;                /* C23 digit separators: 1'000'000 */
        for (r = s; *r; r++)
            if (*r != '\'')
                *w++ = *r;
        *w = 0;
    }
    int is_hex_float;
    Node *n;

    if ((p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) && isxdigit((unsigned char)p[2])) {
        base = 16;
        p += 2;
    } else if ((p[0] == '0' && (p[1] == 'b' || p[1] == 'B')) && (p[2] == '0' || p[2] == '1')) {
        base = 2;
        p += 2;
    } else if (p[0] == '0' && isdigit((unsigned char)p[1]) && !opt_stock_dialect) {
        /* octal, unless it turns out to be a float like 012.5 (the stock compiler has no octal: 010 is ten) */
        base = 8;
        p += 1;
    }

    is_hex_float = base == 16 && (strchr(s, 'p') || strchr(s, 'P'));
    if (base != 16 || is_hex_float) {
        /* might be a floating literal */
        if (strpbrk(s, ".") || (base == 10 && strpbrk(s, "eE")) || (base == 8 && strpbrk(s, ".eE")) || is_hex_float) {
            char *end;
            double d = strtod(s, &end);
            int fsp = SP_DOUBLE;
            if (*end == 'f' || *end == 'F')
                fsp = SP_NONE;
            else if (*end == 'l' || *end == 'L')
                fsp = SP_LDOUBLE;
            if (*end == 'f' || *end == 'F' || *end == 'l' || *end == 'L')
                end++;
            if (end != s + (int)strlen(s)) {
                error_tok(tok, "invalid numeric constant '%s'", s);
                return new_num(0, tok);
            }
            n = new_fnum(d, tok);
            n->ty = ty_spelled(ty_float, fsp);
            return n;
        }
    }

    {
        unsigned long long v = 0;
        int overflow = 0;
        int digits = 0;
        int u_suffix = 0, l_count = 0;
        for (;; p++) {
            int d;
            if (*p >= '0' && *p <= '9') d = *p - '0';
            else if (*p >= 'a' && *p <= 'f' && base == 16) d = *p - 'a' + 10;
            else if (*p >= 'A' && *p <= 'F' && base == 16) d = *p - 'A' + 10;
            else break;
            if (d >= base) {
                error_tok(tok, "invalid digit '%c' in constant '%s'", *p, s);
                return new_num(0, tok);
            }
            if (v > (0xFFFFFFFFFFFFFFFFull - (unsigned)d) / (unsigned)base)
                overflow = 1;
            v = v * (unsigned)base + (unsigned)d;
            digits++;
        }
        if (base == 8 && digits == 0)
            digits = 1;
        while (*p) {
            if (*p == 'u' || *p == 'U') u_suffix++;
            else if (*p == 'l' || *p == 'L') l_count++;
            else {
                error_tok(tok, "invalid suffix on constant '%s'", s);
                return new_num(0, tok);
            }
            p++;
        }
        if (opt_ll64) {
            /* --long-long=64, C99 6.4.4.1: the first type of the list that holds the value (long is one word) */
            int dec = base == 10;
            Type *ty;
            if (overflow)
                warn_kind(tok, "constant-range", "integer constant '%s' is too large for 64 bits; truncated", s);
            if (l_count < 2 && !u_suffix && v <= 0x7FFFFFFFull)
                ty = ty_spelled(ty_int, l_count ? SP_LONG : 0);
            else if (l_count < 2 && (u_suffix || !dec) && v <= 0xFFFFFFFFull)
                ty = ty_spelled(ty_uint, l_count ? SP_LONG : 0);
            else if (!u_suffix && v <= 0x7FFFFFFFFFFFFFFFull)
                ty = ty_spelled(ty_int, SP_LLONG);
            else {
                if (!u_suffix && dec)
                    warn_kind(tok, "constant-range", "integer constant '%s' does not fit in 'long long'; treated as unsigned", s);
                ty = ty_spelled(ty_uint, SP_LLONG);
            }
            n = new_node(ND_NUM, tok);
            n->val = is_wide(ty) ? (long long)v : ty->is_unsigned ? (long long)(unsigned)v : (long long)v;
            n->ty = ty;
            return n;
        }
        if (overflow || v > 0xFFFFFFFFull) {
            warn_kind(tok, "constant-range", "integer constant '%s' is too large for a 32-bit word; truncated", s);
            v &= 0xFFFFFFFFull;
        }
        if (l_count > 1)
            warn_once(tok, "long-long", "'long long' is 32 bits on Vircon32");
        if (u_suffix || v > 0x7FFFFFFFull) {
            Type *ty = ty_spelled(ty_uint, l_count > 1 ? SP_LLONG : l_count ? SP_LONG : 0);
            if (!u_suffix && base == 10)
                warn_kind(tok, "constant-range", "integer constant '%s' does not fit in 'int'; treated as unsigned", s);
            n = new_node(ND_NUM, tok);
            n->val = (long long)(unsigned)v;
            n->ty = ty;
            return n;
        }
        n = new_num((long long)v, tok);
        n->ty = ty_spelled(ty_int, l_count > 1 ? SP_LLONG : l_count ? SP_LONG : 0);
        return n;
    }
}
