/*
 * parse.h -- private interface shared by the parser's source files
 * (parse_decl.c, parse_expr.c, parse_init.c, parse_stmt.c).
 */
#ifndef V32CC_PARSE_H
#define V32CC_PARSE_H

#include "v32cc.h"

/* ---- scopes -------------------------------------------------------------- */

typedef struct VarScope VarScope;
struct VarScope {
    Obj *var;
    Type *type_def;
    Type *enum_ty;
    long long enum_val;
};

typedef struct Scope Scope;
struct Scope {
    Scope *next;
    Map vars;                   /* ordinary identifiers: variables, typedefs, enumerators */
    Map tags;                   /* struct / union / enum tags */
};

extern Scope *scope;
extern Obj *current_fn;
extern Obj *current_init_obj;   /* global being initialised (for reference tracking) */

void enter_scope(void);
void leave_scope(void);
VarScope *find_var(Token *tok);
VarScope *find_var_name(const char *name);
Type *find_typedef(Token *tok);
Type *find_tag(Token *tok);
Type *find_tag_here(Token *tok);
VarScope *push_scope(const char *name);
void push_tag_scope(Token *tok, Type *ty);

/* ---- declarations ---------------------------------------------------------- */

typedef struct {
    int is_typedef;
    int is_static;
    int is_extern;
    int is_inline;
    int is_embedded;
    int is_const;
    int is_volatile;
    int is_noreturn;
    int is_constexpr;           /* C23 constexpr: const, and the initializer must be a constant */
} VarAttr;

int is_typename(Token *tok);
Type *declspec(Token **rest, Token *tok, VarAttr *attr);
Type *type_prefix(Token **rest, Token *tok, Type *ty);
Type *declarator(Token **rest, Token *tok, Type *ty, Token **name_out);
Type *typename_(Token **rest, Token *tok);
Node *declaration(Token **rest, Token *tok, Type *basety, VarAttr *attr);
Node *compound_stmt(Token **rest, Token *tok);
Node *stmt(Token **rest, Token *tok);
Obj *new_lvar(const char *name, Type *ty);
void resize_last_lvar(Obj *v, Type *newty);
Obj *new_gvar(const char *name, Type *ty, int is_static);
Obj *new_anon_gvar(Type *ty);
Obj *new_string_literal(int *data, int len);
Obj *new_string_literal_ty(int *data, int len, Type *elem);   /* elem: char, or unsigned int for u"" / U"" */
void note_ref(Obj *o);
char *new_unique_name(void);
int get_struct_offset_dummy(void);
int frame_cursor_get(void);
void frame_cursor_set(int v);
void register_goto(Node *g);
void register_label(Node *l);
void skip_attributes(Token **rest, Token *tok);
void warn_once(Token *tok, const char *key, const char *msg);

/* ---- expressions ------------------------------------------------------------ */

Node *parse_atomic_builtin(Token **rest, Token *tok);   /* __atomic_* / __sync_*, NULL if tok is not one */
Node *new_node(NodeKind kind, Token *tok);
Node *new_num(long long val, Token *tok);
Node *new_fnum(double v, Token *tok);
Node *new_binary(NodeKind kind, Node *lhs, Node *rhs, Token *tok);
Node *new_unary(NodeKind kind, Node *expr, Token *tok);
Node *new_var_node(Obj *var, Token *tok);
Node *new_cast(Node *expr, Type *ty);
void add_dyn_init(Obj *var, Node *stmt);
void check_int_conversion(Node *e, Type *to, Token *tok, const char *what);
Node *new_add(Node *lhs, Node *rhs, Token *tok);
Node *new_sub(Node *lhs, Node *rhs, Token *tok);
extern int assign_to_const_ok;            /* a stock-dialect start-up initializer may store into a const global (parse_init.c) */
Node *new_assign(Node *lhs, Node *rhs, Token *tok);
Node *to_bool(Node *n);
Node *expr(Token **rest, Token *tok);
Node *assign(Token **rest, Token *tok);
Node *conditional(Token **rest, Token *tok);
Node *cast_expr(Token **rest, Token *tok);
Node *unary(Token **rest, Token *tok);
Node *primary(Token **rest, Token *tok);
long long eval(Node *n);
long long eval2(Node *n, Obj **label);
double eval_double(Node *n);
long long const_expr(Token **rest, Token *tok);
int is_const_expr_node(Node *n);
Node *fold_const(Node *n);
void add_type(Node *n);
int is_null_const(Node *n);
Node *convert_number(Token *tok);
Node *new_opassign(NodeKind op, Node *lhs, Node *rhs, Token *tok);
Node *new_incdec(Node *lhs, int delta, int is_post, Token *tok);
Node *new_num_typed(long long val, Type *ty, Token *tok);
int is_boolish(Node *n);

/* ---- 64-bit long long, --long-long=64 (parse_wide.c) -------------------------- */

Obj *helper_symbol(const char *name, Type *fty);
Node *wide_cast(Node *e, Type *ty);                     /* a conversion to or from long long, not a constant */
Node *wide_binary(NodeKind kind, Node *lhs, Node *rhs, Token *tok);
Node *wide_unary(NodeKind kind, Node *e, Token *tok);   /* ND_NEG, ND_BITNOT */
Node *wide_bool(Node *e);                               /* e != 0, as an int */
Node *wide_opassign(NodeKind op, Node *lhs, Node *rhs, Token *tok);
Node *wide_incdec(Node *lhs, int delta, int is_post, Token *tok);
void wide_finish(Node *body);                           /* the constants left in a function body go to ROM */

/* ---- initializers ------------------------------------------------------------ */

typedef struct Initializer Initializer;
struct Initializer {
    Initializer *next;
    Type *ty;
    Token *tok;
    int is_flexible;
    Node *expr;
    Initializer **children;
    Member *mem;                /* union: which member was initialised */
};

Node *lvar_initializer(Token **rest, Token *tok, Obj *var);
void gvar_initializer(Token **rest, Token *tok, Obj *var);
Node *struct_ref(Node *lhs, Token *tok);
Member *get_struct_member(Type *ty, Token *tok);

/* ---- misc ------------------------------------------------------------------ */

extern int opt_strict_dialect;

extern int next_label_id;

#endif
