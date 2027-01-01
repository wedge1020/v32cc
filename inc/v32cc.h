/*
 * v32cc.h -- shared declarations for the v32cc C compiler for Vircon32.
 *
 * v32cc reads C (standard C plus the Vircon32 SDK dialect) and writes
 * Vircon32 assembly.  It is plain C, with no flex/bison, so that it can
 * eventually compile itself on v32nix.
 *
 * Target facts that shape everything here:
 *   - memory is word addressed; char, short, int, long, pointers, float and
 *     bool are all ONE 32-bit word, so every size below is in words;
 *   - there are no condition flags: comparisons write 0/1 into a register.
 */
#ifndef V32CC_H
#define V32CC_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

/* hosts with realpath(): the same file reached by two spellings (symlinks, "..") is recognised as one (VC-10, VC-11) */
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || \
    defined(__HAIKU__)
#define V32CC_HAVE_REALPATH 1
#endif

#define V32CC_VERSION "20270101-release"

typedef struct Type Type;
typedef struct Node Node;
typedef struct Member Member;
typedef struct Obj Obj;
typedef struct Token Token;
typedef struct File File;
typedef struct Hideset Hideset;
typedef struct Buf Buf;

/* ------------------------------------------------------------------ util.c */

struct Buf {
    char *data;
    int len;
    int cap;
};

void *xalloc(size_t n);                 /* zeroed; never fails; from the current arena (below) */
void xfree(void *p, size_t n);          /* give back a block of n bytes (words) that xalloc made; counts only, unless it was large */

/* Arenas (VM-2): small blocks are bumped out of chunks (no per-block header, no calloc per block); a block over
 * ARENA_BIG is malloc'd, on a list of its arena so that releasing a region frees it too.  arena_release(a, m)
 * frees everything a made since arena_mark(a) returned m; memory is zeroed again for reuse. */
typedef struct Arena Arena;
typedef struct ArenaChunk ArenaChunk;
typedef struct ArenaBig ArenaBig;
struct Arena {
    ArenaChunk *chunk;          /* the chunk being filled (newest first) */
    ArenaBig *big;              /* large blocks, newest first */
    ArenaChunk *spare;          /* zeroed chunks kept for reuse (a few: the rest go back, so another arena can use them) */
    int nspare;
    long peak_chunks;           /* most chunks held at once (--stats) */
    long nchunks;
};
typedef struct { ArenaChunk *chunk; size_t used; ArenaBig *big; } ArenaMark;
Arena *perm_enter(void);        /* xalloc takes from the permanent arena until perm_leave(the value returned) */
void perm_leave(Arena *saved);
extern Arena *cur_arena;        /* what xalloc allocates from; the permanent arena unless a region switched it */
void *arena_alloc(Arena *a, size_t n);
ArenaMark arena_mark(Arena *a);
int *text_pack(const char *s, int len);                 /* 4 characters to a word, for text that is kept a long time */
char *text_unpack(const int *packed, int len);          /* back to a string (a new one) */
void text_write(FILE *fp, const int *packed, int len);  /* fwrite() of the unpacked text */
void arena_free(Arena *a);
int xresize_last(void *p, size_t oldn, size_t newn);   /* grow/shrink the newest block in place; 0 when it is not the newest */
long arena_used(Arena *a);
extern long stats_garbage_buf, stats_garbage_perm, stats_garbage_other, stats_reused;
long arena_held(Arena *a);              /* words the arena holds from malloc (--stats) */
void arena_release(Arena *a, ArenaMark m);
Arena *arena_permanent(void);
/* The region of one function (VM-3): while fn_arena_on, fn_alloc takes from fn_arena, which function_definition()
 * releases when the function's code has been generated.  Only what dies with the function goes there: its AST and its
 * local objects. */
extern Arena fn_arena;
extern int fn_arena_on;
extern int opt_release_functions;   /* -c: generate each function as soon as it is parsed and release its AST */
void *fn_alloc(size_t n);
extern long stats_live, stats_peak;     /* --stats: words live now (allocated and not freed or released), and the highest */
char *xstrdup(const char *s);
char *xstrndup(const char *s, int n);
char *xformat(const char *fmt, ...);
void buf_putc(Buf *b, int c);
void buf_puts(Buf *b, const char *s);
void buf_printf(Buf *b, const char *fmt, ...);
char *buf_take(Buf *b);                 /* NUL-terminated copy, resets b */

/* growable array of pointers */
typedef struct {
    void **data;
    int len;
    int cap;
    int perm;                   /* the array lives in the permanent arena whatever xalloc is using (VM-5) */
} Vec;
void vec_push(Vec *v, void *p);

/* string -> pointer hash map (open addressing, no delete needed beyond tombstone) */
typedef struct {
    char **keys;
    void **vals;
    int cap;
    int used;
    int perm;                   /* as for Vec */
} Map;
void *map_get(Map *m, const char *key);
void *map_get_n(Map *m, const char *key, int len);
void map_put(Map *m, const char *key, void *val);
void map_put_n(Map *m, const char *key, int len, void *val);
void map_delete(Map *m, const char *key);

extern const char *prog_name;           /* "v32cc" or "compile" */
extern int opt_warn_disable;
extern int opt_verbose;
extern long stats_alloc, stats_input, stats_output;   /* --stats: bytes (words on the console) allocated; source read; output written */
extern int error_count;
extern int warning_count;

void error_at(File *f, int line, int col, const char *fmt, ...);
void warn_at(File *f, int line, int col, const char *fmt, ...);   /* kind stock-escape */
void error_tok(Token *t, const char *fmt, ...);
void warn_kind(Token *t, const char *kind, const char *fmt, ...);   /* a warning of a named kind: see util.c */
int warn_option(const char *what);          /* the part after -W; 0 if not recognised */
int warn_error_list(const char *list);      /* --warn-error=LIST */
void list_warnings(void);
void fatal_tok(Token *t, const char *fmt, ...);   /* does not return */
void fatal(const char *fmt, ...);                 /* does not return */
char *read_file(const char *path);                /* NULL if unreadable */
int file_exists(const char *path);
FILE *fopen_out(const char *path, const char *mode);   /* fopen for an output file; creates its missing folders */
char *path_dir(const char *path);                 /* dirname, "." if none */
char *path_join(const char *dir, const char *name);
char *path_normalize(const char *path);
char *path_cwd(void);                           /* NULL when unknown */
char *path_absolute(const char *path);          /* absolute and normalized */
char *path_relative_to(const char *from_dir, const char *target);   /* both absolute; NULL if only the root is shared */
void dep_add(const char *path);                 /* record a file read, for -MD/-MF */
void dep_reset(void);
int dep_count(void);
const char *dep_get(int i);

/* --------------------------------------------------------------- tokenize.c */

typedef enum {
    TK_IDENT,       /* identifiers (keywords too until convert_keywords) */
    TK_PUNCT,
    TK_KEYWORD,
    TK_STR,         /* string literal: data in sdata/slen */
    TK_NUM,
    TK_PPNUM,       /* number before the parser has looked at it */
    TK_EOF
} TokenKind;

struct File {
    char *name;         /* path as given / found */
    char *contents;
    int file_no;
    int is_header;      /* came from #include */
    int inc_nesting;    /* #include depth: 0 for the main file */
    int once;           /* #pragma once seen */
};

struct Hideset {
    Hideset *next;
    char *name;
};

struct Token {
    TokenKind kind;
    Token *next;
    long long ival;             /* TK_NUM integer value */
    double fval;                /* TK_NUM float value */
    Type *ty;                   /* TK_NUM type */
    char *loc;                  /* start in file contents */
    int len;
    File *file;
    int line;
    int col;
    int at_bol;
    int has_space;
    Hideset *hideset;
    Token *origin;              /* for macro-expanded tokens */
    int *sdata;                 /* TK_STR: decoded characters (one per word) */
    int slen;                   /* TK_STR: number of words, excluding the final 0 */
    int strpfx;                 /* TK_STR: 0 none, 1 L, 2 u8, 3 u, 4 U */
};

Token *tokenize_file(const char *path, File **out);
Token *tokenize_contents(const char *path, char *contents, File **out);   /* contents as read_file gave them */
Token *tokenize(File *f);
typedef struct Lexer Lexer;                 /* reads the same text token by token */
Lexer *lexer_new(File *f);
File *open_source(const char *path, char *contents);    /* the File for a source read with read_file (NULL if contents is) */
Token *lex_line(Lexer *L, File **file_out);   /* the next line's tokens (the preprocessor streams), NULL at the end */
Token *lex_decl(Lexer *L);                  /* the tokens of the next external declaration, ending with TK_EOF; NULL at the end */
extern Arena tok_arena;                     /* tokens go here while tok_arena_on: released declaration by declaration (VM-4) */
extern int tok_arena_on;
extern int tok_stream_on;
Token *keep_token(Token *t);                /* a permanent copy of a token that outlives its declaration */
File *new_file(const char *name, char *contents);
File *new_temp_file(const char *name, char *contents);
int tok_equal(Token *t, const char *op);
Token *tok_skip(Token *t, const char *op);
int tok_consume(Token **rest, Token *t, const char *op);
char *tok_str(Token *t);                /* text of a token, newly allocated */
Token *new_eof(Token *at);
Token *copy_token(Token *t);

/* ------------------------------------------------------------------ stages.c */

#define S_CPP 1                         /* the stages (docs/STAGES.md): v32cpp, v32cc1, v32ld */
#define S_CC1 2
#define S_LD  4
int option_stages(const char *a);       /* which stages take an option (bit mask), 0 if unknown */
int driver_main(int argc, char **argv); /* v32cc as a driver of v32cpp | v32cc1 and v32ld */

int tokens_would_join(Token *a, Token *b);   /* printing b right after a would read back differently */
/* Loop hints (docs/HINTS.md): `#pragma unroll [N|full]`, `#pragma nounroll`, `#pragma GCC unroll N` and
 * `#pragma v32cc loop hot|cold|unroll [N|full]|nounroll` apply to the `for`, `while` or `do` that follows.  The
 * preprocessor stores them in the `ival` of that token (a keyword has no value of its own), -E writes them back as
 * `#pragma v32cc loop ...` and the front end reads them from there; the parser moves them to the loop node's
 * begin/end_ (which only case labels use) and gen.c writes a `;@loop` line.  Encoding: LOOP_HINT(heat, unroll). */
#define LOOP_UNROLL_NO    1             /* nounroll, or unroll 1 */
#define LOOP_UNROLL_FULL  0xFFFFFF      /* unroll full */
#define LOOP_UNROLL_MAXN  1024          /* unroll N: larger counts are clamped */
#define LOOP_HEAT_HOT     1
#define LOOP_HEAT_COLD    2
#define LOOP_HINT(heat, unroll)  (((long long)(heat) << 24) | (long long)(unroll))
#define LOOP_HINT_UNROLL(h)      ((int)((h) & 0xFFFFFF))
#define LOOP_HINT_HEAT(h)        ((int)(((h) >> 24) & 0xFF))
extern long long loop_pending;              /* hints read from a pragma, waiting for the next token */
Token *loop_pragma_line(Token *t);          /* t: the first word after `unroll` / `loop`...: parse the line; returns the next line */
void loop_pragma_apply(Token *t);           /* give loop_pending to t if t is for/while/do (else drop it) */
Token *rom_pragma_line(Token *t);            /* #pragma v32cc texture/sound "file": t follows `v32cc`; returns the next line */
Token *take_rom_pragmas(Token *tok);         /* remove those lines from a token list that skipped preprocess() */

/* ------------------------------------------------------------- preprocess.c */

void cpp_init(void);
void cpp_add_include_path(const char *dir, int system);
char *cpp_find_data_file(const char *name, int quoted, const char *from, Vec *searched);
char *cpp_dir_list(Vec *dirs);
int cpp_in_system_dir(const char *path);   /* under one of the compiler's own include directories */
void cpp_define(const char *name, const char *value);
void cpp_undef(const char *name);
Token *preprocess(Token *tok);
void preprocess_stream(File *f, void (*emit)(Token *list, void *ctx), void *ctx);   /* -E a line at a time (VM-5) */
void cpp_finish(void);
extern int opt_null_value;      /* NULL expands to this (default -1) */
extern int opt_ll64;            /* --long-long=64: long long is two words (docs/LONGLONG.md) */
extern int opt_malloc_tlsf;     /* --malloc=tlsf: malloc is the <v32tlsf.h> heap (docs/TLSF.md) */
extern int opt_freestanding;
extern int opt_hosted;
extern int opt_yield_points;       /* --yield-points[=N]: 0 off, 1 at every point, N at every Nth */
extern const char *opt_yield_fn, *opt_yield_deadline;
extern Obj *yield_fn_obj, *yield_deadline_obj, *yield_count_obj;             /* --hosted: the ISO C library (inc/hosted, libc.v32a) */

/* ------------------------------------------------------------------- type.c */

typedef enum {
    TY_VOID, TY_BOOL, TY_INT, TY_FLOAT, TY_ENUM,
    TY_PTR, TY_ARRAY, TY_STRUCT, TY_UNION, TY_FUNC
} TypeKind;

struct Type {
    TypeKind kind;
    int size;           /* in words (arrays: len * base->size) */
    int is_unsigned;
    int bits;           /* 8 or 16 for __int8 / __int16 (stdint.h's int8_t .. uint16_t): the value is kept wrapped to that many bits; 0 = a whole word */
    int is_const;
    int is_volatile;
    Type *base;         /* pointer target, array element, function return type */
    int array_len;      /* arrays; -1 when incomplete */
    int is_flexible;    /* array with no length at the end of a struct */
    Token *name;        /* declarator name token (parameters, members) */
    Token *name_pos;
    /* struct / union */
    Member *members;
    char *tag;
    int is_incomplete;
    /* function */
    Type *return_ty;
    Type *params;       /* linked through ->next */
    int is_variadic;
    int is_oldstyle;    /* f() : unspecified parameters */
    int is_knr;         /* f(a, b) int a; int b; { } : K&R parameter list; the declarations after it give the types */
    Type *next;
    Type *ptr;          /* the pointer type made for this one while parsing declarations (shared, VM-6) */
    Type *cq;           /* the const-qualified copy made while parsing declarations (shared) */
    /* the struct/union definition this one is a copy of (qualified copies) */
    Type *origin;
    int spell;          /* which of the same-width spellings an int/float type is (SP_*): a distinct type for _Generic, the same code */
};

struct Member {
    Member *next;
    Type *ty;
    Token *tok;
    char *name;
    int offset;         /* words from the start of the struct */
};

extern Type *ty_void, *ty_bool, *ty_int, *ty_uint, *ty_float;
extern Type *ty_int8, *ty_uint8, *ty_int16, *ty_uint16;
enum { SP_NONE, SP_CHAR, SP_LONG, SP_LLONG, SP_DOUBLE, SP_LDOUBLE };
Type *ty_spelled(Type *t, int spell);   /* the shared int / unsigned / float type that is spelled char, long, long long, double or long double */
int type_same(Type *a, Type *b);        /* the same type for _Generic and __builtin_types_compatible_p (qualifiers count) */
int int_type_fits(Type *from, Type *to);      /* every value of `from` is a value of `to` (integers) */

int is_integer(Type *t);                /* bool, int, enum */
int is_float(Type *t);
int is_numeric(Type *t);
int is_pointer(Type *t);                /* pointer or array */
int is_scalar(Type *t);
int is_aggregate(Type *t);              /* struct/union */
int is_wide(Type *t);                   /* a 64-bit long long (--long-long=64): an integer of two words */
int is_byaddr(Type *t);                 /* passed, returned and copied by address: struct, union, 64-bit long long */
int is_compatible(Type *a, Type *b);
Type *copy_type(Type *t);
Type *intern_func(Type *ret, Type *params, int is_variadic, int is_oldstyle);   /* the shared function type (prototypes) */
Type *intern_param(Type *src, Type *next);   /* the parameter-list node for a prototype's parameter of type src followed by next (shared) */
Type *pointer_to(Type *base);
Type *func_type(Type *ret);
Type *array_of(Type *base, int len);
Type *enum_type(void);
Type *struct_type(void);
Type *qualify(Type *t, int is_const, int is_volatile);
void complete_qualified(Type *t);       /* a struct/union has just been completed: update its const copy made while it was incomplete */
int is_const_object(Type *ty);          /* const-qualified (or array of const) */
Type *get_common_type(Type *a, Type *b);
char *type_name(Type *t);               /* for diagnostics */
int type_words(Type *t);                /* size, 1 for void */
char *dbg_type_string(Type *t);         /* the type= text of a ;@var line (gen.c; docs/DEBUG.md) */

/* -------------------------------------------------------------------- AST */

typedef enum {
    ND_NULL_EXPR,
    ND_ADD, ND_SUB, ND_MUL, ND_DIV, ND_MOD,
    ND_BITAND, ND_BITOR, ND_BITXOR, ND_SHL, ND_SHR,
    ND_EQ, ND_NE, ND_LT, ND_LE, ND_GT, ND_GE,
    ND_ASSIGN,
    ND_OPASSIGN,    /* lhs op= rhs ; val = ND_ADD..ND_SHR ; cty = type the op is done in */
    ND_INCDEC,      /* lhs++ etc ; val = signed step (words for pointers) ; is_post */
    ND_COND,
    ND_COMMA,
    ND_MEMBER,
    ND_ADDR,
    ND_DEREF,
    ND_NOT,
    ND_BITNOT,
    ND_NEG,
    ND_LOGAND, ND_LOGOR,
    ND_RETURN,
    ND_IF,
    ND_FOR,         /* also while */
    ND_DO,
    ND_SWITCH,
    ND_CASE,
    ND_BLOCK,
    ND_GOTO,
    ND_LABEL,
    ND_BREAK,
    ND_CONTINUE,
    ND_FUNCALL,
    ND_EXPR_STMT,
    ND_STMT_EXPR,
    ND_VAR,
    ND_NUM,
    ND_FNUM,
    ND_CAST,
    ND_MEMZERO,     /* zero a local object: var */
    ND_ASM,
    ND_PREG,        /* value already in register val (used when a binary operation spills) */
    ND_FRAME,       /* __builtin_frame_address (val 0) / __builtin_return_address (val 1) */
    ND_VA_START_PLACEHOLDER
} NodeKind;

typedef struct AsmLine AsmLine;
struct AsmLine {
    Vec segs;                   /* AsmSeg* in order: literal text or a {var} / {&sym} reference */
};
typedef struct AsmSeg AsmSeg;
struct AsmSeg {
    char *text;                 /* literal text (when var is NULL) */
    Obj *var;                   /* referenced object */
    int want_addr;              /* {&sym}: the address (label) instead of the contents [..] */
};

struct Node {
    NodeKind kind;
    Node *next;
    Type *ty;
    Token *tok;

    Node *lhs, *rhs;

    /* if / for / do / switch / ternary */
    Node *cond, *then, *els;
    Node *init, *inc;
    int id;                     /* unique id for labels */

    /* block / statement expression */
    Node *body;

    /* break/continue/goto/case/label */
    Node *target;               /* loop or switch node for break/continue */
    char *label;                /* goto / label name */
    Node *goto_next;
    char *unique_label;
    Node *case_next;            /* switch: chain of cases */
    Node *default_case;
    long long begin, end_;      /* case range */
    long long case_val;

    /* member */
    Member *member;

    /* function call */
    Type *func_ty;
    Node *args;
    int ret_buf_off;            /* temp area offset for struct returns, 0 if none */

    /* variables */
    Obj *var;

    /* constants */
    long long val;
    double fval;

    int is_post;
    Type *cty;                  /* computation type for OPASSIGN */

    Vec asm_parts;              /* ND_ASM: AsmLine* entries */
    int line;                   /* source line, for debug info */
    int regs;                   /* registers an expression needs (gen.c's estimate, cached; 0 = not computed) */
    int backward_target;        /* ND_LABEL: a goto after it jumps back here (a --yield-points site) */
};

struct Obj {
    Obj *next;
    char *name;
    Type *ty;
    Token *tok;
    int is_local;
    int is_function;
    int is_definition;
    int is_static;
    int is_extern;              /* declared extern / prototype only */
    int is_inline;
    int has_fixed_addr;         /* __attribute__((address(N))): a variable at RAM address fixed_addr, never allocated */
    long fixed_addr;
    int is_naked;               /* no prologue/epilogue: body is hand-written asm */
    int is_noinline, is_no_yield, is_used, is_noreturn;
    int is_always_inline, is_hot, is_cold;   /* __attribute__((always_inline / hot / cold)): hints for v32opt (docs/HINTS.md) */
    int is_embedded;            /* `embedded` : data comes from a file */
    int has_cval;               /* C23 constexpr integer object: cval is its value, folded in constant expressions */
    long long cval;
    int is_const_data;          /* lives in ROM */
    int is_string;              /* string literal object */
    int is_header;              /* defined in a header (linked once) */
    int is_tentative;

    /* locals / params */
    int offset;                 /* words relative to BP (locals negative, params positive) */
    int is_param;
    int used;                   /* referenced somewhere (parameters: for -Wunused-argument) */

    /* globals */
    char *dbg_type;             /* -g: the debugger type string of a global ("int", "struct:pt:2{x:int@0;y:int@1}"); "" = not known (an object without it) */
    long addr;                  /* RAM address once laid out */
    int placed;
    char *label;                /* assembler label for functions and ROM data */
    struct InitData *init;      /* constant initializer image */
    int init_size;

    /* functions */
    Obj *params;
    Node *body;
    Obj *locals;                /* all locals (for layout) */
    int stack_size;
    int max_args;               /* words of outgoing argument area */
    int has_asm;
    int lint_reads, lint_writes, lint_state, lint_addr;   /* lint.c: how a local variable is used */
    Token *lint_tok;
    int makes_indirect_call;    /* calls through a function pointer (--yield-points=loops needs it) */
    int yield_entry;            /* --yield-points=loops: this function keeps its entry check */
    int yield_decided;
    int scc_idx, scc_low, scc_on;   /* link-time call graph walk */
    int yield_pts;              /* --yield-points: this function gets scheduler checks */
    int is_variadic;
    int ret_in_mem;             /* struct return through hidden pointer */
    int line;
    int end_line;               /* functions: the line of the closing brace (-g: ;@fn lines=A..B) */

    /* reachability / linking */
    Vec refs;                   /* Objs this one refers to */
    int live;
    Obj *def;                   /* canonical definition after linking */
    int file_no;
    char *src_file;
    Obj *static_locals;         /* unused */
    Obj *retbuf;                /* hidden struct-return pointer parameter */
    int param_words;
    int *sdata;                 /* string literal contents */
    int slen;
    char *embed_path;
    char *embed_resolved;
    int embed_words;

    /* separate compilation */
    char *skey;                 /* unit-local key of a string literal (its label as first assigned) */
    char *asm_text;             /* generated code of a function, with relocation markers (see gen.c) */
    int *asm_packed;            /* the same, kept four characters to a word once the function is released (VM-3) */
    int asm_len;
    int uses_udivmod;           /* the code calls the __v32cc_udivmod helper */
    int main_args;              /* entry function with parameters: they are locals, filled in by v32_main_args */
    int main_argc_off, main_argv_off;
    int main_envp_off;          /* main(argc, argv, envp): the third parameter's slot (0: main has none); filled in by v32_main_envp */
    int enhanced_asm;           /* the code uses v32as .local labels (not for the stock assembler) */
    int clob_state;             /* clobbers.c: 0 not scanned, 1 clob_mask is its clobbers= list, 2 no list */
    unsigned clob_mask;         /* ... the registers (bit n = Rn) a call to it may change */
    Vec clob_calls;             /* ... the functions its code calls (or jumps to) */
};

void error_obj(Obj *o, const char *fmt, ...);   /* error located at a definition, also for linked objects */

/* An initializer image for a global: flat list of cells covering [0,size).
 * Cells not listed are zero. */
typedef struct InitCell InitCell;
struct InitCell {
    InitCell *next;
    int offset;
    enum { IC_INT, IC_FLOAT, IC_REF } kind;
    long long ival;
    double fval;
    Obj *ref;                   /* IC_REF: address of this object */
    int addend;                 /* IC_REF: plus this many words (needs a runtime add) */
};
struct InitData {
    InitCell *cells;
    int size;
};

/* ---------------------------------------------------------------- parse.c */

typedef struct Program {
    Obj *globals;               /* functions and variables in declaration order */
    char *main_file;
} Program;

Program *parse_program(Token *tok, int file_no);
Program *parse_program_stream(Lexer *L);   /* the same, a declaration at a time: for already-expanded text (v32cc1) */
long long const_expr_value(Node *n);       /* for diagnostics/inits */
void parse_init(void);

/* ---------------------------------------------------------------- link.c */

typedef struct Image Image;
struct Image {
    Vec funcs;                  /* live functions (Obj*) in output order */
    Vec ram;                    /* live RAM variables, laid out in order */
    Vec rom;                    /* live ROM objects: const data, strings, embedded files */
    Obj *entry;
    Obj *error_handler;
    Vec dyn_inits;              /* every unit's __v32_dyninit (stock dialect: run-time global initializers), in link order */
    Obj *start_hook;            /* v32_startup(), called before main whatever its parameters are (a main(void) gets no v32_main_args call) */
    Obj *exit_hook;             /* v32_main_exit(status), called with main's value instead of halting */
    long ram_end;               /* first free RAM address after the globals */
};

Obj *obj_canon(Obj *o);         /* the linked definition of an object */
int obj_in_rom(Obj *o);         /* const data, strings and embedded files live in ROM */
extern const char *opt_entry;
void set_rom_hint(int is_title, const char *val, Token *tok, const char *where);  /* link.c */
extern char *rom_title, *rom_version;   /* #title "text" / #version 1.2: for the ROM definition (NULL: not given) */
extern Vec rom_textures, rom_sounds;
extern const char *opt_assembler;       /* --assembler=CMD, for the build scripts */
char *resource_xml_name(int texture, int i);   /* what packrom is told for texture/sound i (png/wav become vtex/vsnd) */
void emit_build_scripts(const char *tool, const char *output, const char *xml_path, const char *first_source,
                        int is_bios, int standard, int debug, Vec *args, Vec *is_path, const char *dir_override,
                        const char *formats);
extern Vec rom_texture_src, rom_sound_src;   /* parallel to them: where the hint was found (absolute), or NULL */
extern Vec rom_textures, rom_sounds;   /* #texture / #sound: files for the ROM definition (packrom) */
extern int opt_allow_undefined;
extern int opt_bios;
extern Vec opt_keep;
void print_kept_symbols(Image *im);
Obj *declare_implicit_function(Token *tok);
extern int opt_rom_xml_ext;
extern int opt_pic_data;
extern long opt_ffi_c_heap;          /* --ffi-c-heap=WORDS: ;;FFI_MAX_MEM / ;;FFI_C_HEAP lines for v32lua's FFI, -1 = off */
extern int opt_clear_globals;       /* --no-clear-globals: 0; the start code does not zero the globals */
extern int opt_data_after_text;     /* --data-after-text: globals at __data_base+N, the label after the last word of the image (D45 of v32nix) */
int keep_pattern_matches(const char *name);
extern int opt_keep_data;      /* keep all global variables even if unreferenced */

Image *link_programs(Vec *programs);

/* ----------------------------------------------------------------- gen.c */

extern int opt_debug_info;
extern int opt_asm_standard;
extern int opt_emit_hints;        /* ;@ hints for v32opt (docs/HINTS.md) */
extern int opt_asm_objects;       /* --asm-objects */
extern Vec asm_externs;
extern int opt_yield_loops;       /* --yield-points=loops: entry checks only where a call cycle is possible */
char *path_case_fold(const char *path);      /* util.c: the file a name means ignoring case (stock dialect) */
extern int opt_stock_dialect;   /* the stock compiler's dialect where it differs from C (`compile` / --stock-mode; parse_decl.c) */
extern int opt_embed_paths;     /* --embed-paths=: 0 auto, 1 absolute, 2 relative, 3 name */
extern long opt_data_base;
extern int opt_no_crt;
typedef struct { int asm_line; File *file; int src_line; char *func; } LineMapEntry;
extern Vec line_map;
void lint_function(Obj *fn);                    /* lint.c: warnings for one parsed function */
void lint_unit(Obj *globals);                  /* lint.c: static functions nothing uses */
void link_decide_yield_entries(Image *img);    /* --yield-points=loops: which functions keep the entry check */
char *ram_operand(Obj *o, long off);        /* operand text for the RAM word off words after o */
void gen_image(Image *img, FILE *out, const char *asm_path);
void gen_function_text(Obj *fn);        /* generate fn->asm_text (markers unresolved) */
char *sym_key(Obj *o);                  /* key naming o inside its unit; "~..." when unit-local */

/* --------------------------------------------------------------- objfile.c */

#define V32O_MAGIC "V32O 1"
#define V32A_MAGIC "V32A "          /* "V32A 1": members only; "V32A 2": an index first (members on demand) */
#define V32A_MAGIC2 "V32A 2"
int objfile_is_object(const char *data);
int objfile_is_archive(const char *data);
void write_object(Program *prog, FILE *fp);
Program *read_object(char *data, const char *name);   /* takes the buffer: parses it in place and frees it */
void write_archive(Vec *names, Vec *datas, FILE *fp);
void read_archive(const char *data, Vec *names, Vec *datas);
/* An indexed archive (V32A 2) read on demand: the index only, then one member at a time (the linker on the console cannot hold
 * a whole C library, docs/OBJECT-FORMAT.md) */
typedef struct ArchiveIndex {
    char *path;
    int nmem;
    long *off, *len;            /* where each member's text is in the file, and its length */
    char **mname;
    Vec *defs;                  /* per member: the names it defines (the linker's defines_symbol), in object order */
} ArchiveIndex;
ArchiveIndex *archive_open_index(const char *path);  /* NULL if the file is not an indexed archive */
char *archive_read_member(ArchiveIndex *ai, int m);  /* the member's text (for read_object), or fatal */

/* link.c: resolve a marker key as seen from unit `unit` (NULL when undefined) */
Obj *link_lookup(int unit, const char *key);
char *relocate_text(Obj *fn, const char *text);   /* resolve the markers of fn's code */
Obj *link_def(const char *name);                  /* the canonical definition of an external name, or NULL */

/* --------------------------------------------------------------- clobbers.c: `;@fn F clobbers=` (docs/HINTS.md) */
void clob_begin(Vec *funcs);                       /* the program's functions, by label */
void clob_scan_helper(const char *text);           /* the __v32cc_udivmod helper */
const char *clob_helper_line(void);                /* ... its `;@fn` line, or NULL */
void clob_scan(Obj *fn, const char *text);         /* fn's own writes and calls, from its code (markers unresolved) */
void clob_close(Vec *funcs);                       /* the lists, closed over the call graph */
char *clob_annotate(Obj *fn, char *code);          /* relocated code with the list on fn's ;@fn line (takes code) */

#endif
