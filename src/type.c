/* type.c -- the type system.  All sizes are in 32-bit words. */
#include "v32cc.h"

static Type t_void  = { TY_VOID,  1 };
static Type t_bool  = { TY_BOOL,  1 };
static Type t_int   = { TY_INT,   1 };
static Type t_uint  = { TY_INT,   1, 1 };
static Type t_float = { TY_FLOAT, 1 };

static Type t_llong  = { TY_INT,   2 };     /* --long-long=64 (spell is set in ty_spelled) */
static Type t_ullong = { TY_INT,   2, 1 };

static Type t_int8   = { TY_INT, 1, 0, 8 };
static Type t_uint8  = { TY_INT, 1, 1, 8 };
static Type t_int16  = { TY_INT, 1, 0, 16 };
static Type t_uint16 = { TY_INT, 1, 1, 16 };

Type *ty_void  = &t_void;
Type *ty_bool  = &t_bool;
Type *ty_int   = &t_int;
Type *ty_uint  = &t_uint;
Type *ty_float = &t_float;
Type *ty_int8 = &t_int8, *ty_uint8 = &t_uint8, *ty_int16 = &t_int16, *ty_uint16 = &t_uint16;

/* Does every value of integer type `from` also belong to `to`?  (No conversion code is needed then.) */
int int_type_fits(Type *from, Type *to)
{
    int fb, tb;
    if (from == to)
        return 1;
    if (from->kind != TY_INT || to->kind != TY_INT)
        return 0;
    fb = from->bits ? from->bits : 32;
    tb = to->bits ? to->bits : 32;
    if (from->is_unsigned)
        return to->is_unsigned ? tb >= fb : tb > fb;
    return !to->is_unsigned && tb >= fb;
}

/* char, long, long long, double and long double are as wide as int / float here and generate the same code, but are
 * different types to _Generic: each is one shared Type that differs from the plain one only in `spell`. */
Type *ty_spelled(Type *t, int spell)
{
    static Type *cache[3][6];
    int row = t->kind == TY_FLOAT ? 2 : (t->is_unsigned ? 1 : 0);
    Type *c;
    if (!spell || t->bits || (t->kind != TY_INT && t->kind != TY_FLOAT))
        return t;
    if (opt_ll64 && t->kind == TY_INT && (spell == SP_LLONG || t->size == 2)) {
        /* --long-long=64: long long is its own two-word type; long long spelled again stays itself */
        Type *w = t->is_unsigned ? &t_ullong : &t_llong;
        if (spell != SP_LLONG)
            return t;                   /* (no other spelling of a two-word integer) */
        w->spell = SP_LLONG;
        return qualify(w, t->is_const, t->is_volatile);
    }
    if (t->spell == spell && !t->is_const && !t->is_volatile)
        return t;
    if (t->is_const || t->is_volatile)
        return qualify(ty_spelled(t->origin ? t->origin : t, spell), t->is_const, t->is_volatile);
    c = cache[row][spell];
    if (!c) {
        Arena *saved = perm_enter();
        c = xalloc(sizeof(Type));
        *c = *t;
        c->ptr = NULL;
        c->cq = NULL;
        c->origin = NULL;
        c->spell = spell;
        perm_leave(saved);
        cache[row][spell] = c;
    }
    return c;
}

static int spell_rank(Type *t)
{
    return t->spell == SP_LLONG ? 3 : t->spell == SP_LONG ? 2 : t->spell == SP_LDOUBLE ? 5 : t->spell == SP_DOUBLE ? 4 : 0;
}

static Type *new_type(TypeKind kind, int size)
{
    Type *t = xalloc(sizeof(Type));
    t->kind = kind;
    t->size = size;
    return t;
}

int is_integer(Type *t)
{
    return t->kind == TY_BOOL || t->kind == TY_INT || t->kind == TY_ENUM;
}

int is_float(Type *t)
{
    return t->kind == TY_FLOAT;
}

int is_numeric(Type *t)
{
    return is_integer(t) || is_float(t);
}

int is_pointer(Type *t)
{
    return t->kind == TY_PTR || t->kind == TY_ARRAY;
}

int is_scalar(Type *t)
{
    return is_numeric(t) || t->kind == TY_PTR;
}

int is_aggregate(Type *t)
{
    return t->kind == TY_STRUCT || t->kind == TY_UNION;
}

int is_wide(Type *t)
{
    return t->kind == TY_INT && t->size == 2;
}

int is_byaddr(Type *t)
{
    return t->kind == TY_STRUCT || t->kind == TY_UNION || (t->kind == TY_INT && t->size == 2);
}

int type_words(Type *t)
{
    return t->kind == TY_VOID ? 1 : t->size;
}

Type *copy_type(Type *t)
{
    Type *c = xalloc(sizeof(Type));
    *c = *t;
    c->ptr = NULL;
    c->cq = NULL;
    c->origin = t->origin ? t->origin : t;
    return c;
}

Type *qualify(Type *t, int is_const, int is_volatile)
{
    Type *c;
    int shared;
    if ((!is_const || t->is_const) && (!is_volatile || t->is_volatile))
        return t;
    shared = cur_arena == arena_permanent() && is_const && !is_volatile && !t->is_volatile;
    if (shared && t->cq)
        return t->cq;
    c = copy_type(t);
    if (is_const)
        c->is_const = 1;
    if (is_volatile)
        c->is_volatile = 1;
    if (shared)
        t->cq = c;
    return c;
}

/* A struct or union is completed in place, but `const struct X *` written inside X's own body made a qualified copy (qualify above)
 * while X was still incomplete, and the copy kept saying so: `n->next->kind` was "member access on incomplete type const struct X".
 * Called when X has its members and its size: brings the shared const copy up to date (keeping what makes it a copy). */
void complete_qualified(Type *t)
{
    Type *q = t->cq, c;
    if (!q)
        return;
    c = *t;
    c.is_const = q->is_const;
    c.is_volatile = q->is_volatile;
    c.cq = NULL;
    c.ptr = q->ptr;
    c.origin = q->origin;
    *q = c;
}

/* The same for the function types themselves: `int (int)` is one Type however many functions have it. */
typedef struct { Type *ret, *params; int flags; Type *node; } FuncEnt;
static FuncEnt *func_tab;
static int func_cap, func_used;

Type *intern_func(Type *ret, Type *params, int is_variadic, int is_oldstyle)
{
    unsigned h;
    int flags = (is_variadic ? 1 : 0) | (is_oldstyle ? 2 : 0);
    Type *node;
    if (func_used * 2 >= func_cap) {
        FuncEnt *old = func_tab;
        int oc = func_cap, k;
        func_cap = oc ? oc * 2 : 64;
        func_tab = arena_alloc(arena_permanent(), sizeof(FuncEnt) * (size_t)func_cap);
        func_used = 0;
        for (k = 0; k < oc; k++) {
            if (!old[k].node)
                continue;
            h = (unsigned)((size_t)old[k].ret * 31u + (size_t)old[k].params * 7u + (unsigned)old[k].flags) % (unsigned)func_cap;
            while (func_tab[h].node)
                h = (h + 1) % (unsigned)func_cap;
            func_tab[h] = old[k];
            func_used++;
        }
        xfree(old, sizeof(FuncEnt) * (size_t)oc);
    }
    h = (unsigned)((size_t)ret * 31u + (size_t)params * 7u + (unsigned)flags) % (unsigned)func_cap;
    while (func_tab[h].node) {
        if (func_tab[h].ret == ret && func_tab[h].params == params && func_tab[h].flags == flags)
            return func_tab[h].node;
        h = (h + 1) % (unsigned)func_cap;
    }
    node = func_type(ret);
    node->params = params;
    node->is_variadic = is_variadic;
    node->is_oldstyle = is_oldstyle;
    func_tab[h].ret = ret;
    func_tab[h].params = params;
    func_tab[h].flags = flags;
    func_tab[h].node = node;
    func_used++;
    return node;
}

/* The parameter lists of prototypes are chains of Types (a Type per parameter, linked by `next`).  A header has
 * hundreds of prototypes and most of their parameter lists end the same way, so a node is made once for each pair
 * (parameter type, rest of the list) and shared. */
typedef struct { Type *src, *next, *node; } ParamEnt;
static ParamEnt *param_tab;
static int param_cap, param_used;

Type *intern_param(Type *src, Type *next)
{
    unsigned h;
    Type *node;
    if (param_used * 2 >= param_cap) {
        ParamEnt *old = param_tab;
        int oc = param_cap, k;
        param_cap = oc ? oc * 2 : 64;
        param_tab = arena_alloc(arena_permanent(), sizeof(ParamEnt) * (size_t)param_cap);
        param_used = 0;
        for (k = 0; k < oc; k++) {
            if (!old[k].node)
                continue;
            h = (unsigned)((size_t)old[k].src * 31u + (size_t)old[k].next) % (unsigned)param_cap;
            while (param_tab[h].node)
                h = (h + 1) % (unsigned)param_cap;
            param_tab[h] = old[k];
            param_used++;
        }
        xfree(old, sizeof(ParamEnt) * (size_t)oc);
    }
    h = (unsigned)((size_t)src * 31u + (size_t)next) % (unsigned)param_cap;
    while (param_tab[h].node) {
        if (param_tab[h].src == src && param_tab[h].next == next)
            return param_tab[h].node;
        h = (h + 1) % (unsigned)param_cap;
    }
    node = copy_type(src);
    node->name = NULL;
    node->next = next;
    param_tab[h].src = src;
    param_tab[h].next = next;
    param_tab[h].node = node;
    param_used++;
    return node;
}

/* Between declarations everything is permanent, so the pointer type to a type is made once and shared (a header's
 * prototypes ask for `char *` hundreds of times).  Inside a function body the types go with the function. */
Type *pointer_to(Type *base)
{
    Type *t;
    int shared = cur_arena == arena_permanent();
    if (shared && base->ptr)
        return base->ptr;
    t = new_type(TY_PTR, 1);
    t->base = base;
    t->is_unsigned = 1;
    if (shared)
        base->ptr = t;
    return t;
}

Type *func_type(Type *ret)
{
    Type *t = new_type(TY_FUNC, 1);
    t->return_ty = ret;
    return t;
}

Type *array_of(Type *base, int len)
{
    long long words = len < 0 ? 0 : (long long)base->size * len;     /* saturate: int overflow is undefined */
    Type *t = new_type(TY_ARRAY, words > 0x7fffffffLL ? 0x7fffffff : (int)words);
    t->base = base;
    t->array_len = len;
    return t;
}

Type *enum_type(void)
{
    return new_type(TY_ENUM, 1);
}

Type *struct_type(void)
{
    Type *t = new_type(TY_STRUCT, 0);
    t->is_incomplete = 1;
    return t;
}

/* the type both operands are converted to for arithmetic */
Type *get_common_type(Type *a, Type *b)
{
    int ra, rb, r;
    if (a->bits)                    /* integer promotion: the narrow types become int */
        a = ty_int;
    if (b->bits)
        b = ty_int;
    ra = spell_rank(a);
    rb = spell_rank(b);
    if (a->spell == SP_CHAR)
        ra = 0;
    if (b->spell == SP_CHAR)
        rb = 0;
    r = ra > rb ? ra : rb;
    if (opt_ll64 && !is_float(a) && !is_float(b) && (is_wide(a) || is_wide(b))) {
        /* C99 6.3.1.8: a long long can hold every unsigned int, so it is unsigned only if a long long operand is */
        int u = (is_wide(a) && a->is_unsigned) || (is_wide(b) && b->is_unsigned);
        return ty_spelled(u ? ty_uint : ty_int, SP_LLONG);
    }
    if (is_float(a) || is_float(b))
        return ty_spelled(ty_float, r >= SP_DOUBLE ? r : 0);
    if ((a->kind == TY_INT && a->is_unsigned) || (b->kind == TY_INT && b->is_unsigned))
        return ty_spelled(ty_uint, r);
    return ty_spelled(ty_int, r);
}

int type_same(Type *a, Type *b)
{
    if (a == b)
        return 1;
    if (a->kind == TY_ENUM && b->kind == TY_ENUM)
        return a == b || (a->origin && a->origin == (b->origin ? b->origin : b)) || (b->origin && b->origin == a);
    if (a->kind == TY_ENUM)
        a = ty_int;
    if (b->kind == TY_ENUM)
        b = ty_int;
    if (a->kind != b->kind)
        return 0;
    if (a->is_const != b->is_const || a->is_volatile != b->is_volatile)
        return 0;
    switch (a->kind) {
    case TY_VOID: case TY_BOOL:
        return 1;
    case TY_INT:
        return a->is_unsigned == b->is_unsigned && a->bits == b->bits && a->spell == b->spell;
    case TY_FLOAT:
        return a->spell == b->spell;
    case TY_PTR:
        return type_same(a->base, b->base);
    case TY_ARRAY:
        return type_same(a->base, b->base) && (a->array_len < 0 || b->array_len < 0 || a->array_len == b->array_len);
    case TY_FUNC: {
        Type *p, *q;
        if (!type_same(a->return_ty, b->return_ty))
            return 0;
        if (a->is_oldstyle || b->is_oldstyle)
            return 1;
        if (a->is_variadic != b->is_variadic)
            return 0;
        for (p = a->params, q = b->params; p && q; p = p->next, q = q->next)
            if (!type_same(p, q))
                return 0;
        return p == NULL && q == NULL;
    }
    default:
        return is_compatible(a, b);
    }
}

int is_compatible(Type *a, Type *b)
{
    if (a == b)
        return 1;
    if (a->origin && a->origin == b->origin)
        return 1;
    if (a->origin && a->origin == b)
        return 1;
    if (b->origin && b->origin == a)
        return 1;
    if (is_integer(a) && is_integer(b) && a->size != b->size)
        return 0;                       /* --long-long=64: a long long is not an int */
    if (a->kind != b->kind) {
        /* integers of every flavour are the same word */
        return is_integer(a) && is_integer(b);
    }
    switch (a->kind) {
    case TY_VOID: case TY_BOOL: case TY_INT: case TY_FLOAT: case TY_ENUM:
        return 1;
    case TY_PTR:
        return is_compatible(a->base, b->base);
    case TY_ARRAY:
        return is_compatible(a->base, b->base) &&
               (a->array_len < 0 || b->array_len < 0 || a->array_len == b->array_len);
    case TY_FUNC: {
        Type *p, *q;
        if (!is_compatible(a->return_ty, b->return_ty))
            return 0;
        if (a->is_oldstyle || b->is_oldstyle)
            return 1;
        if (a->is_variadic != b->is_variadic)
            return 0;
        for (p = a->params, q = b->params; p && q; p = p->next, q = q->next)
            if (!is_compatible(p, q))
                return 0;
        return p == NULL && q == NULL;
    }
    case TY_STRUCT: case TY_UNION:
        return a->tag && b->tag && !strcmp(a->tag, b->tag) && a->members == b->members;
    }
    return 0;
}

static void append_type_name(Buf *b, Type *t)
{
    if (t->is_const)
        buf_puts(b, "const ");
    switch (t->kind) {
    case TY_VOID: buf_puts(b, "void"); break;
    case TY_BOOL: buf_puts(b, "bool"); break;
    case TY_INT:
        if (t->size == 2)
            buf_puts(b, t->is_unsigned ? "unsigned long long" : "long long");
        else
            buf_puts(b, t->is_unsigned ? "unsigned int" : "int");
        break;
    case TY_FLOAT: buf_puts(b, "float"); break;
    case TY_ENUM: buf_puts(b, "enum"); break;
    case TY_PTR:
        append_type_name(b, t->base);
        buf_puts(b, "*");
        break;
    case TY_ARRAY:
        append_type_name(b, t->base);
        if (t->array_len >= 0)
            buf_printf(b, "[%d]", t->array_len);
        else
            buf_puts(b, "[]");
        break;
    case TY_STRUCT: buf_printf(b, "struct %s", t->tag ? t->tag : "<anonymous>"); break;
    case TY_UNION: buf_printf(b, "union %s", t->tag ? t->tag : "<anonymous>"); break;
    case TY_FUNC: {
        Type *p;
        append_type_name(b, t->return_ty);
        buf_puts(b, "(");
        for (p = t->params; p; p = p->next) {
            append_type_name(b, p);
            if (p->next)
                buf_puts(b, ", ");
        }
        if (t->is_variadic)
            buf_puts(b, p == t->params ? "..." : ", ...");
        buf_puts(b, ")");
        break;
    }
    }
}

char *type_name(Type *t)
{
    Buf b;
    memset(&b, 0, sizeof b);
    append_type_name(&b, t);
    return buf_take(&b);
}
