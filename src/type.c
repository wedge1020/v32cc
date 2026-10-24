/* type.c -- the type system.  All sizes are in 32-bit words. */
#include "v32cc.h"

static Type t_void  = { TY_VOID,  1 };
static Type t_bool  = { TY_BOOL,  1 };
static Type t_int   = { TY_INT,   1 };
static Type t_uint  = { TY_INT,   1, 1 };
static Type t_float = { TY_FLOAT, 1 };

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

int type_words(Type *t)
{
    return t->kind == TY_VOID ? 1 : t->size;
}

Type *copy_type(Type *t)
{
    Type *c = xalloc(sizeof(Type));
    *c = *t;
    c->origin = t->origin ? t->origin : t;
    return c;
}

Type *qualify(Type *t, int is_const, int is_volatile)
{
    Type *c;
    if ((!is_const || t->is_const) && (!is_volatile || t->is_volatile))
        return t;
    c = copy_type(t);
    if (is_const)
        c->is_const = 1;
    if (is_volatile)
        c->is_volatile = 1;
    return c;
}

Type *pointer_to(Type *base)
{
    Type *t = new_type(TY_PTR, 1);
    t->base = base;
    t->is_unsigned = 1;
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
    Type *t = new_type(TY_ARRAY, len < 0 ? 0 : base->size * len);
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
    if (a->bits)                    /* integer promotion: the narrow types become int */
        a = ty_int;
    if (b->bits)
        b = ty_int;
    if (is_float(a) || is_float(b))
        return ty_float;
    if ((a->kind == TY_INT && a->is_unsigned) || (b->kind == TY_INT && b->is_unsigned))
        return ty_uint;
    return ty_int;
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
    case TY_INT: buf_puts(b, t->is_unsigned ? "unsigned int" : "int"); break;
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
