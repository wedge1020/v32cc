/* gen.c -- Vircon32 code generation.
 *
 * A tree walker with a register stack: gen_expr(n, r) leaves the value of n
 * in Rr and may use R(r+1)..R10 as scratch.  Calls save the live registers
 * R0..R(r-1) in frame temporaries, so no register survives a call and no
 * callee needs to save anything (this also makes hand-written asm blocks
 * safe to call from anywhere).
 *
 * Values of struct, union, array and function type are represented by their
 * address.
 *
 * Frame layout (words, relative to BP; the stack grows downwards):
 *     BP+2+i           argument i (stored there by the caller at [SP+i])
 *     BP+1             return address
 *     BP               saved BP
 *     BP-1 ..          locals
 *     below locals     temporaries (saved registers, early-evaluated arguments)
 *     SP .. SP+max_out outgoing argument area
 */
#include <ctype.h>
#include "v32cc.h"

int opt_debug_info;
#define STACKARGS_MARK "  ;@stackargs"   /* on our own `call Rn` and `push BP`: arguments are on the stack (docs/HINTS.md) */
int opt_emit_hints = -1;   /* ;@ hints for v32opt (docs/HINTS.md): -1 until main() decides from -O / --emit-hints */
int opt_yield_points;
int opt_yield_loops;       /* --yield-points=loops */
const char *opt_yield_fn = "yield";
const char *opt_yield_deadline = "v32_yield_deadline";
Obj *yield_fn_obj, *yield_deadline_obj, *yield_count_obj;
int opt_embed_paths;       /* 0 auto, 1 absolute, 2 relative, 3 name (as written) */
static const char *gen_out_path;   /* the -o file: embedded paths are written relative to its directory */
int opt_asm_standard;      /* --standard: only what the stock `assemble` reads (no .local labels) */
long opt_data_base;
int opt_no_crt;
Vec line_map;

#define LAST_REG 10

/* ----------------------------------------------------------------- output */

static Buf *out;
static Buf rodata;
static Obj *cur_fn;
static Image *img;
static int reg_base;
static int temp_cur, temp_max, max_out;
static int lbl_counter;

/* ------------------------------------------------------------ optimizer hints
 *
 * With opt_emit_hints the code carries comments for v32opt (docs/HINTS.md): `;@fn` before each function, `;@v` after
 * each volatile access.  `;@fn ... escapes=` lists the frame words whose address is formed somewhere in the function.
 * It is computed from what is emitted: emit() looks at every instruction (note_insn), so no code path that forms a
 * frame address can be missed; anything that cannot be attributed to a local, a parameter or a temporary with a known
 * size (and any raw reference to BP or SP in inline asm) turns the list into `escapes=all`. */
#define ESC_MAX 64
static int esc_active;              /* inside the body of a function */
static int esc_lo[ESC_MAX], esc_hi[ESC_MAX], esc_n;
static int esc_all;                 /* the list cannot be trusted: every word may be reached through a pointer */
static int fn_calls;                /* a call instruction was emitted (so the function is not a leaf) */
static int fn_asm;                  /* the body has an asm statement (it may leave a value in R0) */

static int obj_words(Obj *o)
{
    Type *t = o->ty;
    int w = t->kind == TY_ARRAY || t->kind == TY_STRUCT || t->kind == TY_UNION ? t->size : type_words(t);
    return w > 0 ? w : 1;
}

static void esc_range(int lo, int words)
{
    int hi = lo + (words > 0 ? words : 1) - 1, k;
    for (k = 0; k < esc_n; k++)
        if (esc_lo[k] <= lo && hi <= esc_hi[k])
            return;
    if (esc_n == ESC_MAX) {
        esc_all = 1;
        return;
    }
    esc_lo[esc_n] = lo;
    esc_hi[esc_n++] = hi;
}

/* the address of the frame word `off` was formed: the whole object it belongs to can be reached from it.  Stack slots
 * are shared between variables of disjoint scopes, so every variable that covers the word counts. */
static void esc_note(int off)
{
    Obj *o;
    int k, found = 0;
    for (o = cur_fn->locals; o; o = o->next)
        if (o->offset <= off && off < o->offset + obj_words(o)) {
            esc_range(o->offset, obj_words(o));
            found = 1;
        }
    for (o = cur_fn->params; o; o = o->next)
        if (o->offset <= off && off < o->offset + obj_words(o)) {
            esc_range(o->offset, obj_words(o));
            found = 1;
        }
    for (k = 0; !found && k < esc_n; k++)       /* a temporary whose size the generating code announced (esc_range) */
        if (esc_lo[k] <= off && off <= esc_hi[k])
            found = 1;
    if (!found)
        esc_all = 1;
}

static int ident_char(int c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

/* does the word w start at p (and end there)? */
static int word_at(const char *p, const char *w)
{
    size_t n = strlen(w);
    return !strncmp(p, w, n) && !ident_char((unsigned char)p[n]);
}

/* what an instruction (one line, as emitted) says about the frame */
static void note_insn(const char *s)
{
    const char *p = s, *q;
    if (!esc_active)
        return;
    while (*p == ' ' || *p == '\t')
        p++;
    if (word_at(p, "call"))
        fn_calls = 1;
    if (!strncmp(p, "lea ", 4)) {
        q = strstr(p, "[BP");
        if (q && (q[3] == ']' || q[3] == '+' || q[3] == '-'))
            esc_note(q[3] == ']' ? 0 : atoi(q + 3));
        else if (q)
            esc_all = 1;
    } else if (!strncmp(p, "mov ", 4) && p[4] == 'R') {
        q = strchr(p, ',');                 /* mov Rn, BP: the frame pointer itself */
        if (q) {
            q++;
            while (*q == ' ')
                q++;
            if (word_at(q, "BP"))
                esc_all = 1;
        }
    }
}

/* a line of user assembly: BP or SP used other than as a memory operand may do anything with the frame */
static void note_asm(const char *t)
{
    const char *p;
    if (!esc_active)
        return;
    for (p = t; *p; p++) {
        if (*p == ';')
            break;
        if ((p == t || !ident_char((unsigned char)p[-1])) && (word_at(p, "BP") || word_at(p, "SP")) &&
            !(p > t && p[-1] == '['))
            esc_all = 1;
    }
}

static const char *vt(int vol)
{
    return vol && opt_emit_hints ? "  ;@v" : "";
}

static void emit(const char *fmt, ...)
{
    char small[2048], *tmp = small;
    va_list ap, ap2;
    int need;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    need = vsnprintf(small, sizeof small, fmt, ap);
    va_end(ap);
    if (need >= (int)sizeof small) {            /* a very long name: do not cut the line off */
        tmp = xalloc((size_t)need + 1);
        vsnprintf(tmp, (size_t)need + 1, fmt, ap2);
    }
    va_end(ap2);
    if (opt_emit_hints)
        note_insn(tmp);
    buf_puts(out, "  ");
    buf_puts(out, tmp);
    buf_putc(out, '\n');
}

/* ---------------------------------------------------------- relocation markers
 *
 * Code is generated before addresses and final labels are known (it may even
 * be written to an object file first), so a reference to something that the
 * linker decides is written as a marker:  \x01 KIND KEY [+OFF] \x02
 *   F  label of a function            R  label of read-only data
 *   M  RAM operand: the %define'd name of a variable, or its address + OFF
 *   U  suffix that keeps this unit's local labels apart from other units'
 * KEY names the object: its name, or "~name" for a static, a string literal
 * or an anonymous object of the unit being compiled.  The link step replaces
 * every marker (see relocate() in link.c). */
char *sym_key(Obj *o)
{
    if (o->is_string)
        return xformat("~%s", o->skey ? o->skey : o->label);
    if (o->is_static || !o->name[0])
        return xformat("~%s", o->name);
    return o->name;
}

static char *mark(char kind, Obj *o, long off)
{
    if (off)
        return xformat("\x01%c%s+%ld\x02", kind, sym_key(o), off);
    return xformat("\x01%c%s\x02", kind, sym_key(o));
}

#define UNIT_MARK "\x01U\x02"

/* Is the data of o read-only?  Known from the definition when the unit has it
 * (or the link already found it); otherwise a const declaration is assumed to
 * refer to ROM, and the link checks that the definition agrees. */
static int sym_rom(Obj *o)
{
    Obj *c;
    if (!opt_asm_standard)
        return 0;               /* v32as: [label+N] works for ROM too, the link needs no ROM/RAM assumption */
    c = obj_canon(o);
    if (c->is_definition)
        return obj_in_rom(c);
    return is_const_object(c->ty);
}

/* The `;@loop` line before a loop's start label, when #pragma unroll / nounroll / v32cc loop hot|cold gave it hints
 * (kept in the node's begin = unroll, end_ = heat, see parse_stmt.c); docs/HINTS.md. */
static void loop_hint_line(Node *n)
{
    int u = (int)n->begin, h = (int)n->end_;
    if (!opt_emit_hints || (!u && !h))
        return;
    buf_puts(out, ";@loop");
    if (h)
        buf_puts(out, h == LOOP_HEAT_HOT ? " hot" : " cold");
    if (u == LOOP_UNROLL_NO)
        buf_puts(out, " nounroll");
    else if (u == LOOP_UNROLL_FULL)
        buf_puts(out, " unroll=full");
    else if (u)
        buf_printf(out, " unroll=%d", u);
    buf_putc(out, '\n');
}

static void emit_label(const char *name)
{
    buf_puts(out, name);
    buf_puts(out, ":\n");
}

/* The function being generated has an asm block with a label of its own that is not a .local one.  For v32as such a label
 * starts a new scope, and the .local labels on one side of it cannot be reached from the other: the function's labels are
 * then written the classic way, as global ones. */
static int fn_wide_labels;

/* the line defines a label without a dot ("again:") */
static int asm_line_label(AsmLine *ln)
{
    AsmSeg *sg = ln->segs.len ? ln->segs.data[0] : NULL;
    char *p = sg && !sg->var ? sg->text : NULL;
    if (!p)
        return 0;
    while (*p == ' ' || *p == '\t')
        p++;
    if (!isalpha((unsigned char)*p) && *p != '_')
        return 0;
    while (isalnum((unsigned char)*p) || *p == '_')
        p++;
    return *p == ':';
}

static int asm_labels_in(Node *n)
{
    int i;
    for (; n; n = n->next) {
        if (n->kind == ND_ASM)
            for (i = 0; i < n->asm_parts.len; i++)
                if (asm_line_label(n->asm_parts.data[i]))
                    return 1;
        if (asm_labels_in(n->lhs) || asm_labels_in(n->rhs) || asm_labels_in(n->cond) || asm_labels_in(n->then) ||
            asm_labels_in(n->els) || asm_labels_in(n->init) || asm_labels_in(n->inc) || asm_labels_in(n->body) ||
            asm_labels_in(n->args))
            return 1;
    }
    return 0;
}

/* A label inside a function.  Classic syntax: a global label, made unique across
 * units by the U marker.  Enhanced syntax (v32as): a .local label, which the
 * assembler scopes to the function by itself. */
static char *local_label(const char *name)
{
    if (opt_asm_standard || fn_wide_labels)
        return xformat("__%s" UNIT_MARK, name);
    return xformat(".%s", name);
}

static char *new_label(const char *kind)
{
    char buf[96];
    sprintf(buf, "%s_%d", kind, lbl_counter++);
    return local_label(buf);
}

static char *return_label(Obj *fn)
{
    return opt_asm_standard || fn_wide_labels ? xformat("%s_return", mark('F', fn, 0)) : xstrdup(".return");
}

static void fmt_imm(long long v, char *buf)
{
    unsigned u = (unsigned)v;
    int s = (int)u;
    if (s == (-2147483647 - 1))
        strcpy(buf, "0x80000000");
    else
        sprintf(buf, "%d", s);
}

static void fmt_bits(unsigned u, char *buf)
{
    sprintf(buf, "0x%08X", u);
}

static unsigned float_bits(double d)
{
    float f = (float)d;
    unsigned u;
    if (opt_stock_dialect && f == f && f - f == 0) {
        /* The stock compiler writes a float constant as C++ to_string does (printf's %f: six decimals) and its
         * assembler reads that text back (StaticValue.cpp), so 1.0/3 is 0.333333 and 1e-7 is 0.  The `compile` drop-in
         * does the same, so programs compute what they compute with the stock tools. */
        char buf[64];
        snprintf(buf, sizeof buf, "%f", (double)f);
        f = strtof(buf, NULL);
    }
    memcpy(&u, &f, sizeof u);
    return u;
}

int obj_in_rom(Obj *o)
{
    return o->is_string || o->is_embedded || (o->is_const_data && o->init != NULL);
}

static int is_unsigned_int(Type *t)
{
    return t->kind == TY_INT && t->is_unsigned;
}

static int is_agg_like(Type *t)
{
    return t->kind == TY_ARRAY || t->kind == TY_STRUCT || t->kind == TY_UNION || t->kind == TY_FUNC ||
           (t->kind == TY_INT && t->size == 2);         /* --long-long=64: a long long's value is its address */
}

static int need_udivmod;
static void gen_expr(Node *n, int r);
static void gen_expr_core(Node *n, int r);
static int regs_needed(Node *n);
static void gen_stmt(Node *n, int is_tail);
static void gen_yield_point(void);
static void gen_branch(Node *n, int r, const char *label, int jump_if);

static void check_reg(int r, Node *n)
{
    if (r > LAST_REG) {
        error_tok(n ? n->tok : NULL, "expression too complex (out of registers)");
        exit(1);
    }
}

/* ----------------------------------------------------------------- memory */

typedef enum { M_BP, M_GLOBAL, M_REG } MemKind;
typedef struct {
    MemKind kind;
    int reg;
    long off;
    Obj *obj;
    int vol;                    /* the access is to a volatile lvalue (hint ;@v) */
} Mem;

static char *mem_str(Mem *m, char *buf)
{
    switch (m->kind) {
    case M_BP:
        if (m->off == 0)
            strcpy(buf, "BP");
        else
            sprintf(buf, "BP%+ld", m->off);
        break;
    case M_GLOBAL:
        return mark('M', m->obj, m->off);       /* may be longer than any fixed buffer */
    case M_REG:
        if (m->off == 0)
            sprintf(buf, "R%d", m->reg);
        else
            sprintf(buf, "R%d%+ld", m->reg, m->off);
        break;
    }
    return buf;
}

static void mem_add(Mem *m, long k)
{
    m->off += k;
}

static void load(int r, Mem *m)
{
    char b[48];
    emit("mov R%d, [%s]%s", r, mem_str(m, b), vt(m->vol));
}

static void store(Mem *m, int r)
{
    char b[48];
    emit("mov [%s], R%d%s", mem_str(m, b), r, vt(m->vol));
}

/* address of the memory described by m, into register r */
static void mem_addr(Mem *m, int r)
{
    char s[48];
    switch (m->kind) {
    case M_BP:
        mem_str(m, s);
        emit("lea R%d, [%s]", r, s);
        break;
    case M_GLOBAL:
        emit("mov R%d, %s", r, mark('M', m->obj, m->off));
        break;
    case M_REG:
        if (m->off == 0) {
            if (m->reg != r)
                emit("mov R%d, R%d", r, m->reg);
        } else {
            mem_str(m, s);
            emit("lea R%d, [%s]", r, s);
        }
        break;
    }
}

/* address of an object (variable or function) into register r */
static void load_addr(Obj *o, int r)
{
    if (o->is_local) {
        if (o->offset)
            emit("lea R%d, [BP%+d]", r, o->offset);
        else
            emit("mov R%d, BP", r);
        return;
    }
    emit("mov R%d, %s", r, mark(o->is_function || obj_canon(o)->is_function ? 'F' : sym_rom(o) ? 'R' : 'M', o, 0));
}

static void lvalue_mem(Node *n, int r, Mem *m);

static int is_lvalue_kind(Node *n)
{
    return n->kind == ND_VAR || n->kind == ND_MEMBER || n->kind == ND_DEREF || n->kind == ND_COMMA;
}

/* memory designated by a pointer-valued expression */
static void addr_mem(Node *p, int r, Mem *m)
{
    if (p->kind == ND_ADDR) {
        lvalue_mem(p->lhs, r, m);
        return;
    }
    if ((p->ty->kind == TY_ARRAY || p->ty->kind == TY_FUNC) && is_lvalue_kind(p)) {
        lvalue_mem(p, r, m);
        return;
    }
    if (p->kind == ND_ADD && p->rhs->kind == ND_NUM && is_integer(p->rhs->ty)) {
        addr_mem(p->lhs, r, m);
        mem_add(m, (int)p->rhs->val);
        return;
    }
    if (p->kind == ND_SUB && p->rhs->kind == ND_NUM && is_integer(p->rhs->ty) && p->lhs->ty->base) {
        addr_mem(p->lhs, r, m);
        mem_add(m, -(int)p->rhs->val);
        return;
    }
    if (p->kind == ND_CAST && (is_pointer(p->lhs->ty) || p->lhs->ty->kind == TY_FUNC) && is_pointer(p->ty)) {
        addr_mem(p->lhs, r, m);
        return;
    }
    gen_expr(p, r);
    m->kind = M_REG;
    m->reg = r;
    m->off = 0;
}

static void lvalue_mem_core(Node *n, int r, Mem *m);

/* describe the memory of an lvalue; may use register r (and above).  An access through a volatile lvalue, or to a
 * member of one, is marked volatile. */
static void lvalue_mem(Node *n, int r, Mem *m)
{
    lvalue_mem_core(n, r, m);
    if (n->ty && n->ty->is_volatile)
        m->vol = 1;
}

static void lvalue_mem_core(Node *n, int r, Mem *m)
{
    memset(m, 0, sizeof *m);
    check_reg(r, n);
    switch (n->kind) {
    case ND_VAR: {
        Obj *o = n->var;
        if (o->is_local) {
            m->kind = M_BP;
            m->off = o->offset;
            return;
        }
        if (o->is_function || obj_canon(o)->is_function || sym_rom(o)) {
            load_addr(o, r);
            m->kind = M_REG;
            m->reg = r;
            return;
        }
        m->kind = M_GLOBAL;
        m->obj = o;
        return;
    }
    case ND_DEREF:
        addr_mem(n->lhs, r, m);
        return;
    case ND_MEMBER:
        lvalue_mem(n->lhs, r, m);
        mem_add(m, n->member->offset);
        return;
    case ND_COMMA:
        gen_expr(n->lhs, r);
        lvalue_mem(n->rhs, r, m);
        return;
    default:
        /* struct-valued expressions (calls, ?:, assignments) are addresses */
        gen_expr(n, r);
        m->kind = M_REG;
        m->reg = r;
        return;
    }
}

/* ------------------------------------------------------------- temporaries */

static int alloc_temp(int words)
{
    temp_cur += words;
    if (temp_cur > temp_max)
        temp_max = temp_cur;
    return -(cur_fn->stack_size + temp_cur);
}

/* ----------------------------------------------------------- struct copies */

/* copy `words` words from [Rsrc] to [Rdst]; tmp is a scratch register; vol: one side is volatile */
static void copy_words(int dst, int src, int words, int tmp, int vol)
{
    int k;
    if (words <= 4) {
        for (k = 0; k < words; k++) {
            if (k)
                emit("mov R%d, [R%d+%d]%s", tmp, src, k, vt(vol));
            else
                emit("mov R%d, [R%d]%s", tmp, src, vt(vol));
            if (k)
                emit("mov [R%d+%d], R%d%s", dst, k, tmp, vt(vol));
            else
                emit("mov [R%d], R%d%s", dst, tmp, vt(vol));
        }
        return;
    }
    emit("mov DR, R%d", dst);
    emit("mov SR, R%d", src);
    emit("mov CR, %d", words);
    emit("movs%s", vt(vol));
}

/* ------------------------------------------------------------ conversions */

/* wrap Rr to the bits of a narrow integer type (stdint.h's int8_t .. uint16_t) */
static void narrow(int r, Type *to)
{
    unsigned mask = (1u << to->bits) - 1u, sign = 1u << (to->bits - 1);
    emit("and R%d, 0x%X", r, mask);
    if (!to->is_unsigned) {
        emit("xor R%d, 0x%X", r, sign);
        emit("isub R%d, 0x%X", r, sign);
    }
}

static void convert(int r, Type *from, Type *to)
{
    if (to->kind == TY_VOID)
        return;
    if (to->kind == TY_BOOL) {
        if (from->kind == TY_BOOL)
            return;
        if (is_float(from))
            emit("cfb R%d", r);
        else if (from->kind == TY_PTR && opt_null_value != 0) {
            char ib[32];
            fmt_imm(opt_null_value, ib);
            emit("ine R%d, %s", r, ib);
        } else
            emit("cib R%d", r);
        return;
    }
    if (is_float(to)) {
        if (is_float(from))
            return;
        emit("cif R%d", r);
        if (is_unsigned_int(from)) {
            /* cif read the word as signed: an unsigned value >= 2^31 came out 2^32 too small */
            char *done = new_label("u2f_done");
            check_reg(r + 2, NULL);
            emit("mov R%d, R%d", r + 1, r);
            emit("fge R%d, 0", r + 1);              /* the 0 is converted to 0.0: non-negative, nothing to fix */
            emit("jt R%d, %s", r + 1, done);
            emit("mov R%d, 0x4F800000", r + 1);     /* 2^32 */
            emit("fadd R%d, R%d", r, r + 1);
            emit_label(done);
        }
        return;
    }
    if (to->kind == TY_INT && to->bits && !is_float(from) && !(from->kind == TY_INT && int_type_fits(from, to))) {
        narrow(r, to);
        return;
    }
    if (to->kind == TY_INT && to->bits && is_float(from)) {
        emit("cfi R%d", r);
        narrow(r, to);
        return;
    }
    if (is_float(from) && is_unsigned_int(to)) {
        /* cfi is signed: values >= 2^31 are converted as value - 2^31 and the top bit is put back */
        char *small = new_label("f2u_small"), *done = new_label("f2u_done");
        check_reg(r + 2, NULL);
        emit("mov R%d, 0x4F000000", r + 2);         /* 2^31 (a register: a literal operand would be converted) */
        emit("mov R%d, R%d", r + 1, r);
        emit("fge R%d, R%d", r + 1, r + 2);
        emit("jf R%d, %s", r + 1, small);
        emit("fsub R%d, R%d", r, r + 2);
        emit("cfi R%d", r);
        emit("xor R%d, 0x80000000", r);
        emit("jmp %s", done);
        emit_label(small);
        emit("cfi R%d", r);
        emit_label(done);
        return;
    }
    if (is_float(from) && (is_integer(to) || to->kind == TY_PTR))
        emit("cfi R%d", r);
}

/* --------------------------------------------------------------- operators */

static int is_boolish_node(Node *n)
{
    switch (n->kind) {
    case ND_EQ: case ND_NE: case ND_LT: case ND_LE: case ND_GT: case ND_GE:
    case ND_NOT: case ND_LOGAND: case ND_LOGOR:
        return 1;
    default:
        return 0;
    }
}

static int power_of_two(long long v)
{
    unsigned u = (unsigned)v;
    int k = 0;
    if (u == 0 || (u & (u - 1)))
        return -1;
    while (!(u & 1)) {
        u >>= 1;
        k++;
    }
    return k;
}

static const char *cmp_mnemonic(NodeKind k, int fl)
{
    switch (k) {
    case ND_EQ: return fl ? "feq" : "ieq";
    case ND_NE: return fl ? "fne" : "ine";
    case ND_LT: return fl ? "flt" : "ilt";
    case ND_LE: return fl ? "fle" : "ile";
    case ND_GT: return fl ? "fgt" : "igt";
    case ND_GE: return fl ? "fge" : "ige";
    default: return "?";
    }
}

/* unsigned division and modulo go through a runtime routine:
 * in R0 / R1 = dividend / divisor, out R0 = quotient, R1 = remainder (clobbers R2-R5) */
static void gen_udivmod(NodeKind op, int r, Node *rhs)
{
    int t0 = temp_cur, i;
    int saved[LAST_REG + 1];
    gen_expr(rhs, r + 1);
    for (i = 0; i < r; i++) {
        saved[i] = alloc_temp(1);
        emit("mov [BP%+d], R%d", saved[i], i);
    }
    if (r != 0) {
        emit("mov R0, R%d", r);
        emit("mov R1, R%d", r + 1);
    }
    emit("call __v32cc_udivmod");
    need_udivmod = 1;
    if (op == ND_DIV) {
        if (r != 0)
            emit("mov R%d, R0", r);
    } else {
        emit("mov R%d, R1", r);
    }
    for (i = 0; i < r; i++)
        emit("mov R%d, [BP%+d]", i, saved[i]);
    temp_cur = t0;
}

/* Rr = Rr (op) rhs, where rhs is evaluated here (immediates when possible).
 * t is the type the operation is done in. */
static void gen_binop_core(NodeKind op, Type *t, int r, Node *rhs)
{
    int fl = is_float(t);
    int uns = is_unsigned_int(t);
    int imm = 0;
    char ib[32];
    const char *mn = NULL;
    long long iv = 0;

    if (rhs->kind == ND_NUM && !fl) {
        imm = 1;
        iv = rhs->val;
        fmt_imm(iv, ib);
    }
    /* float instructions take integer literals as values to convert, so
     * float constants always go through a register (mov takes raw bits) */

    switch (op) {
    case ND_ADD: mn = fl ? "fadd" : "iadd"; break;
    case ND_SUB: mn = fl ? "fsub" : "isub"; break;
    case ND_MUL: mn = fl ? "fmul" : "imul"; break;
    case ND_DIV:
        if (fl) {
            mn = "fdiv";
        } else if (uns) {
            int k = imm ? power_of_two(iv) : -1;
            if (k >= 0) {
                if (k)
                    emit("shl R%d, %d", r, -k);
                return;
            }
            gen_udivmod(ND_DIV, r, rhs);
            return;
        } else {
            mn = "idiv";
        }
        break;
    case ND_MOD:
        if (uns) {
            int k = imm ? power_of_two(iv) : -1;
            if (k >= 0) {
                emit("and R%d, %lld", r, (long long)((1u << k) - 1u));
                return;
            }
            gen_udivmod(ND_MOD, r, rhs);
            return;
        }
        mn = "imod";
        break;
    case ND_BITAND: mn = "and"; break;
    case ND_BITOR: mn = "or"; break;
    case ND_BITXOR: mn = "xor"; break;
    case ND_SHL: mn = "shl"; break;
    case ND_SHR: {
        /* logical right shift is a negative left shift; the stock compiler's >> is logical for int too (stock dialect) */
        int sgn = !uns && !opt_stock_dialect;
        if (imm) {
            long long k = iv & 31;
            if (k == 0)
                return;
            if (sgn) {
                /* arithmetic: flip negatives, shift logically, flip back */
                emit("mov R%d, R%d", r + 1, r);
                emit("ilt R%d, 0", r + 1);
                emit("imul R%d, -1", r + 1);
                emit("xor R%d, R%d", r, r + 1);
                emit("shl R%d, %lld", r, -k);
                emit("xor R%d, R%d", r, r + 1);
            } else {
                emit("shl R%d, %lld", r, -k);
            }
            return;
        }
        gen_expr(rhs, r + 1);
        check_reg(r + 2, rhs);
        if (sgn) {
            emit("mov R%d, R%d", r + 2, r);
            emit("ilt R%d, 0", r + 2);
            emit("imul R%d, -1", r + 2);
            emit("xor R%d, R%d", r, r + 2);
        }
        emit("imul R%d, -1", r + 1);
        emit("shl R%d, R%d", r, r + 1);
        if (sgn)
            emit("xor R%d, R%d", r, r + 2);
        return;
    }
    case ND_EQ: case ND_NE: case ND_LT: case ND_LE: case ND_GT: case ND_GE: {
        const char *cm = cmp_mnemonic(op, fl);
        if (uns) {
            emit("xor R%d, 0x80000000", r);
            if (imm) {
                sprintf(ib, "%d", (int)((unsigned)iv ^ 0x80000000u));
                if ((unsigned)iv == 0u)
                    strcpy(ib, "0x80000000");
                emit("%s R%d, %s", cm, r, ib);
            } else {
                gen_expr(rhs, r + 1);
                emit("xor R%d, 0x80000000", r + 1);
                emit("%s R%d, R%d", cm, r, r + 1);
            }
            return;
        }
        if (imm) {
            emit("%s R%d, %s", cm, r, ib);
        } else {
            gen_expr(rhs, r + 1);
            emit("%s R%d, R%d", cm, r, r + 1);
        }
        return;
    }
    default:
        error_tok(rhs->tok, "internal error: bad binary operator %d", op);
        return;
    }

    if (imm) {
        emit("%s R%d, %s", mn, r, ib);
    } else {
        gen_expr(rhs, r + 1);
        emit("%s R%d, R%d", mn, r, r + 1);
    }
}

/* An upper bound of the registers evaluating n needs, counted from the one it is evaluated in: n at Rr touches Rr ..
 * R(r+need-1).  It is computed from the tree (each node holds the results of its earlier operands while it evaluates
 * the later ones, and has some scratch of its own) and cached in the node. */
static int regs_needed(Node *n)
{
    int m = 0, v;
    Node *a;
    if (!n)
        return 0;
    if (n->regs)
        return n->regs;
    switch (n->kind) {
    case ND_NUM: case ND_FNUM: case ND_VAR: case ND_PREG: case ND_FRAME: case ND_MEMZERO: case ND_NULL_EXPR:
    case ND_STMT_EXPR:                  /* the statements inside spill by themselves, at their own base */
        m = 1;
        break;
    case ND_COND:
        m = regs_needed(n->cond);
        v = regs_needed(n->then); if (v > m) m = v;
        v = regs_needed(n->els); if (v > m) m = v;
        if (m < 2) m = 2;
        break;
    case ND_COMMA: case ND_LOGAND: case ND_LOGOR:
        m = regs_needed(n->lhs);
        v = regs_needed(n->rhs); if (v > m) m = v;
        if (m < 2) m = 2;
        break;
    case ND_ASSIGN:
        m = regs_needed(n->lhs);
        v = 1 + regs_needed(n->rhs); if (v > m) m = v;
        if (m < 3) m = 3;
        break;
    case ND_OPASSIGN:
        m = regs_needed(n->lhs);
        v = 2 + regs_needed(n->rhs); if (v > m) m = v;
        if (m < 5) m = 5;
        break;
    case ND_INCDEC:
        m = regs_needed(n->lhs);
        if (m < 4) m = 4;
        break;
    case ND_FUNCALL:
        m = regs_needed(n->lhs) + 1;
        for (a = n->args; a; a = a->next) {
            v = regs_needed(a) + 1;
            if (v > m) m = v;
        }
        if (m < 4) m = 4;
        break;
    case ND_CAST: case ND_DEREF: case ND_MEMBER: case ND_ADDR: case ND_NOT: case ND_BITNOT: case ND_NEG:
        m = regs_needed(n->lhs);
        if (m < 3) m = 3;               /* conversions and struct copies use two more */
        break;
    default:
        /* binary operations and comparisons (division, shifts and comparisons of unsigned values use a third register) */
        m = regs_needed(n->lhs);
        v = regs_needed(n->rhs) + 1; if (v > m) m = v;
        if (m < 4) m = 4;
        break;
    }
    n->regs = m;
    return m;
}

/* lhs is in Rr; the right operand is evaluated into R(r+1).  When the right operand needs more registers than
 * are left, the left value goes to a frame temporary while the right one is computed in Rr, and they swap. */
static void gen_binop(NodeKind op, Type *t, int r, Node *rhs)
{
    int need = rhs->kind == ND_NUM || rhs->kind == ND_FNUM ? 0 : regs_needed(rhs);
    if (r + need > LAST_REG && r + 1 <= LAST_REG && rhs->kind != ND_PREG) {
        int t0 = temp_cur, tmp = alloc_temp(1);
        Node *pre = xalloc(sizeof(Node));
        emit("mov [BP%+d], R%d", tmp, r);
        gen_expr(rhs, r);
        emit("mov R%d, R%d", r + 1, r);
        emit("mov R%d, [BP%+d]", r, tmp);
        pre->kind = ND_PREG;
        pre->ty = rhs->ty;
        pre->tok = rhs->tok;
        pre->val = r + 1;
        gen_binop_core(op, t, r, pre);
        temp_cur = t0;
        return;
    }
    gen_binop_core(op, t, r, rhs);
}

/* ------------------------------------------------------------------ calls */

static int has_call(Node *n)
{
    Node *a;
    if (!n)
        return 0;
    if (n->kind == ND_FUNCALL || n->kind == ND_STMT_EXPR)
        return 1;
    if (has_call(n->lhs) || has_call(n->rhs) || has_call(n->cond) || has_call(n->then) || has_call(n->els) ||
        has_call(n->init) || has_call(n->inc))
        return 1;
    for (a = n->body; a; a = a->next)
        if (has_call(a))
            return 1;
    for (a = n->args; a; a = a->next)
        if (has_call(a))
            return 1;
    return 0;
}

static void gen_funcall(Node *n, int r)
{
    Type *rt = n->func_ty->return_ty;
    int hidden = is_byaddr(rt);
    int total = hidden ? 1 : 0;
    int t0 = temp_cur;
    int saved_off[LAST_REG + 2];
    int i, base, creg = -1;
    int direct = 0;
    Obj *callee = NULL;
    Node *a;
    int off;
    int *arg_tmp;
    int nargs = 0;

    for (a = n->args; a; a = a->next) {
        total += type_words(a->ty);
        nargs++;
    }
    if (total > max_out)
        max_out = total;

    /* protect the live registers */
    for (i = 0; i < r; i++) {
        saved_off[i] = alloc_temp(1);
        emit("mov [BP%+d], R%d", saved_off[i], i);
    }

    if (n->lhs->kind == ND_VAR && !n->lhs->var->is_local && n->lhs->var->is_function) {
        direct = 1;
        callee = n->lhs->var;
    } else if (n->lhs->kind == ND_ADDR && n->lhs->lhs->kind == ND_VAR && n->lhs->lhs->var->is_function) {
        direct = 1;
        callee = n->lhs->lhs->var;
    } else if (n->lhs->kind == ND_DEREF && n->lhs->lhs->ty->kind == TY_PTR && n->lhs->lhs->kind == ND_VAR &&
               n->lhs->lhs->var->is_function) {
        direct = 1;
        callee = n->lhs->lhs->var;
    }

    if (callee && opt_emit_hints && (!strcmp(callee->name, "setjmp") || !strcmp(callee->name, "_setjmp") ||
                                     !strcmp(callee->name, "sigsetjmp") || !strcmp(callee->name, "__builtin_setjmp")))
        esc_all = 1;                    /* returns twice: nothing of this frame may be kept in a register */
    base = r;
    if (!direct) {
        gen_expr(n->lhs, r);
        creg = r;
        base = r + 1;
    }
    check_reg(base + 2, n);

    /* arguments that contain calls are evaluated first, into temporaries,
     * because a nested call would overwrite the outgoing area */
    arg_tmp = xalloc(sizeof(int) * (size_t)(nargs ? nargs : 1));
    for (a = n->args, i = 0; a; a = a->next, i++) {
        if (!has_call(a))
            continue;
        if (is_byaddr(a->ty)) {
            int w = a->ty->size;
            gen_expr(a, base);
            arg_tmp[i] = alloc_temp(w);
            esc_range(arg_tmp[i], w);          /* a temporary: its size is known only here */
            emit("lea R%d, [BP%+d]", base + 1, arg_tmp[i]);
            copy_words(base + 1, base, w, base + 2, a->ty->is_volatile);
        } else {
            gen_expr(a, base);
            arg_tmp[i] = alloc_temp(1);
            emit("mov [BP%+d], R%d", arg_tmp[i], base);
        }
    }

    off = 0;
    if (hidden) {
        emit("lea R%d, [BP%+d]", base, n->var->offset);
        emit("mov [SP], R%d", base);
        off = 1;
    }
    for (a = n->args, i = 0; a; a = a->next, i++) {
        int w = type_words(a->ty);
        if (!has_call(a)) {
            if (is_byaddr(a->ty)) {
                int k;
                gen_expr(a, base);
                if (w <= 4) {
                    for (k = 0; k < w; k++) {
                        emit("mov R%d, [R%d%+d]%s", base + 1, base, k, vt(a->ty->is_volatile));
                        emit("mov [SP%+d], R%d", off + k, base + 1);
                    }
                } else {
                    emit("lea DR, [SP%+d]", off);
                    emit("mov SR, R%d", base);
                    emit("mov CR, %d", w);
                    emit("movs%s", vt(a->ty->is_volatile));
                }
            } else {
                gen_expr(a, base);
                if (off)
                    emit("mov [SP+%d], R%d", off, base);
                else
                    emit("mov [SP], R%d", base);
            }
        }
        off += w;
    }
    off = hidden ? 1 : 0;
    for (a = n->args, i = 0; a; a = a->next, i++) {
        int w = type_words(a->ty);
        if (has_call(a)) {
            int k;
            for (k = 0; k < w; k++) {
                emit("mov R%d, [BP%+d]", base, arg_tmp[i] + k);
                if (off + k)
                    emit("mov [SP+%d], R%d", off + k, base);
                else
                    emit("mov [SP], R%d", base);
            }
        }
        off += w;
    }

    if (direct) {
        emit("call %s", mark('F', callee, 0));
    } else {
        /* the mark goes into objects too (the library is compiled without hints); the link drops it when it writes
         * no hints.  A call through a register in an asm block does not have it: that one may pass anything. */
        emit("call R%d" STACKARGS_MARK, creg);
    }

    if (hidden)
        emit("lea R%d, [BP%+d]", r, n->var->offset);
    else if (r != 0)
        emit("mov R%d, R0", r);
    for (i = 0; i < r; i++)
        emit("mov R%d, [BP%+d]", i, saved_off[i]);
    temp_cur = t0;
}

/* ------------------------------------------------------------- expressions */

/* A condition as a value in Rr.  A pointer is true when it is not NULL, and NULL is whatever --null says (the stock
 * compiler's -1 by default); a float is converted to a bool. */
static void gen_truth(Node *n, int r)
{
    gen_expr(n, r);
    if (is_float(n->ty))
        emit("cfb R%d", r);
    else if (n->ty && n->ty->kind == TY_PTR && opt_null_value != 0) {
        char ib[32];
        fmt_imm(opt_null_value, ib);
        emit("ine R%d, %s", r, ib);
    }
}

static void gen_zero_obj(Obj *o)
{
    int w = o->ty->size;
    int k;
    if (w <= 0)
        return;
    if (w <= 4) {
        emit("mov R%d, 0", reg_base);
        for (k = 0; k < w; k++)
            emit("mov [BP%+d], R%d", o->offset + k, reg_base);
        return;
    }
    emit("mov SR, 0");
    emit("lea DR, [BP%+d]", o->offset);
    emit("mov CR, %d", w);
    emit("sets");
}

/* Evaluates n into Rr.  When n (as the estimate sees it) would run past the last register from r, the registers that
 * hold earlier results are saved in the frame and n is evaluated from R0, then moved into place. */
static void gen_expr(Node *n, int r)
{
    int need = regs_needed(n);
    if (r > 0 && r <= LAST_REG && r + need - 1 > LAST_REG) {
        int i, t0 = temp_cur, saved[LAST_REG + 1];
        for (i = 0; i < r; i++) {
            saved[i] = alloc_temp(1);
            emit("mov [BP%+d], R%d", saved[i], i);
        }
        gen_expr_core(n, 0);
        emit("mov R%d, R0", r);
        for (i = 0; i < r; i++)
            emit("mov R%d, [BP%+d]", i, saved[i]);
        temp_cur = t0;
        return;
    }
    gen_expr_core(n, r);
}

static void gen_expr_core(Node *n, int r)
{
    char ib[32];
    Mem m;
    check_reg(r, n);

    switch (n->kind) {
    case ND_NULL_EXPR:
        return;

    case ND_NUM:
        if (n->ty && n->ty->size == 2)
            error_tok(n->tok, "internal error: a 64-bit constant was not placed in memory");
        fmt_imm(n->val, ib);
        emit("mov R%d, %s", r, ib);
        return;

    case ND_PREG:
        if (n->val != r)
            emit("mov R%d, R%d", r, (int)n->val);
        return;

    case ND_FRAME:
        if (n->val)
            emit("mov R%d, [BP+1]", r);
        else
            emit("mov R%d, BP", r);
        return;

    case ND_FNUM:
        fmt_bits(float_bits(n->fval), ib);
        emit("mov R%d, %s", r, ib);
        return;

    case ND_VAR:
        if (is_agg_like(n->ty)) {
            load_addr(n->var, r);
            return;
        }
        lvalue_mem(n, r, &m);
        load(r, &m);
        return;

    case ND_DEREF:
    case ND_MEMBER:
        lvalue_mem(n, r, &m);
        if (is_agg_like(n->ty))
            mem_addr(&m, r);
        else
            load(r, &m);
        return;

    case ND_ADDR:
        if (n->lhs->kind == ND_VAR && n->lhs->var->is_function) {
            load_addr(n->lhs->var, r);
            return;
        }
        lvalue_mem(n->lhs, r, &m);
        mem_addr(&m, r);
        return;

    case ND_ASSIGN:
        if (is_byaddr(n->ty)) {
            Mem d;
            gen_expr(n->rhs, r);
            lvalue_mem(n->lhs, r + 1, &d);
            mem_addr(&d, r + 1);
            check_reg(r + 2, n);
            copy_words(r + 1, r, n->ty->size, r + 2, n->lhs->ty->is_volatile || n->rhs->ty->is_volatile);
            emit("mov R%d, R%d", r, r + 1);
            return;
        }
        gen_expr(n->rhs, r);
        lvalue_mem(n->lhs, r + 1, &m);
        store(&m, r);
        return;

    case ND_OPASSIGN: {
        Type *lt = n->lhs->ty;
        Type *ct = n->cty;
        int v;
        lvalue_mem(n->lhs, r, &m);
        v = (m.kind == M_REG && m.reg == r) ? r + 1 : r;
        check_reg(v + 1, n);
        load(v, &m);
        convert(v, lt, ct);
        gen_binop((NodeKind)n->val, ct, v, n->rhs);
        convert(v, ct, lt);
        store(&m, v);
        if (v != r)
            emit("mov R%d, R%d", r, v);
        return;
    }

    case ND_INCDEC: {
        Type *lt = n->lhs->ty;
        int v, step = (int)n->val;
        lvalue_mem(n->lhs, r, &m);
        v = (m.kind == M_REG && m.reg == r) ? r + 1 : r;
        check_reg(v + 2, n);
        load(v, &m);
        if (n->is_post) {
            emit("mov R%d, R%d", v + 1, v);
            if (is_float(lt)) {
                emit("mov R%d, %s", v + 2, step > 0 ? "0x3F800000" : "0xBF800000");
                emit("fadd R%d, R%d", v + 1, v + 2);
            } else if (step >= 0)
                emit("iadd R%d, %d", v + 1, step);
            else
                emit("isub R%d, %d", v + 1, -step);
            if (lt->kind == TY_INT && lt->bits)
                narrow(v + 1, lt);
            store(&m, v + 1);
        } else {
            if (is_float(lt)) {
                emit("mov R%d, %s", v + 1, step > 0 ? "0x3F800000" : "0xBF800000");
                emit("fadd R%d, R%d", v, v + 1);
            } else if (step >= 0)
                emit("iadd R%d, %d", v, step);
            else
                emit("isub R%d, %d", v, -step);
            if (lt->kind == TY_INT && lt->bits)
                narrow(v, lt);
            store(&m, v);
        }
        if (v != r)
            emit("mov R%d, R%d", r, v);
        return;
    }

    case ND_COND: {
        char *el = new_label("cond_else"), *en = new_label("cond_end");
        gen_branch(n->cond, r, el, 0);
        gen_expr(n->then, r);
        emit("jmp %s", en);
        emit_label(el);
        gen_expr(n->els, r);
        emit_label(en);
        return;
    }

    case ND_COMMA:
        gen_expr(n->lhs, r);
        gen_expr(n->rhs, r);
        return;

    case ND_NOT:
        gen_truth(n->lhs, r);
        emit("bnot R%d", r);
        return;

    case ND_BITNOT:
        gen_expr(n->lhs, r);
        emit("not R%d", r);
        return;

    case ND_NEG:
        gen_expr(n->lhs, r);
        if (is_float(n->ty))
            emit("xor R%d, 0x80000000", r);
        else
            emit("imul R%d, -1", r);
        return;

    case ND_LOGAND: {
        char *en = new_label("and_end");
        gen_truth(n->lhs, r);
        emit("jf R%d, %s", r, en);
        gen_truth(n->rhs, r);
        if (!is_boolish_node(n->rhs))
            emit("cib R%d", r);
        emit_label(en);
        return;
    }

    case ND_LOGOR: {
        char *en = new_label("or_end");
        gen_truth(n->lhs, r);
        if (!is_boolish_node(n->lhs))
            emit("cib R%d", r);
        emit("jt R%d, %s", r, en);
        gen_truth(n->rhs, r);
        if (!is_boolish_node(n->rhs))
            emit("cib R%d", r);
        emit_label(en);
        return;
    }

    case ND_CAST:
        gen_expr(n->lhs, r);
        convert(r, n->lhs->ty, n->ty);
        return;

    case ND_FUNCALL:
        gen_funcall(n, r);
        return;

    case ND_MEMZERO:
        gen_zero_obj(n->var);
        return;

    case ND_STMT_EXPR: {
        int saved = reg_base;
        Node *s;
        reg_base = r;
        for (s = n->body; s; s = s->next) {
            if (!s->next && s->kind == ND_EXPR_STMT && s->lhs)
                gen_expr(s->lhs, r);
            else
                gen_stmt(s, 0);
        }
        reg_base = saved;
        return;
    }

    case ND_ADD: case ND_SUB: case ND_MUL: case ND_DIV: case ND_MOD:
    case ND_BITAND: case ND_BITOR: case ND_BITXOR: case ND_SHL: case ND_SHR:
        gen_expr(n->lhs, r);
        gen_binop(n->kind, n->lhs->ty, r, n->rhs);
        return;

    case ND_EQ: case ND_NE: case ND_LT: case ND_LE: case ND_GT: case ND_GE:
        if (is_aggregate(n->lhs->ty)) {
            /* struct == struct (stock dialect, parse_expr.c): compare the words, as the stock compiler does; cmps
             * leaves 0 when the blocks are equal */
            gen_expr(n->lhs, r);
            check_reg(r + 1, n);
            gen_expr(n->rhs, r + 1);
            emit("mov DR, R%d", r);
            emit("mov SR, R%d", r + 1);
            emit("mov CR, %d", n->lhs->ty->size);
            emit("cmps R%d", r);
            emit("%s R%d", n->kind == ND_EQ ? "bnot" : "cib", r);
            return;
        }
        gen_expr(n->lhs, r);
        gen_binop(n->kind, n->lhs->ty, r, n->rhs);
        return;

    default:
        error_tok(n->tok, "internal error: cannot generate code for node kind %d", n->kind);
        return;
    }
}

/* jump to label when n is true (jump_if=1) or false (jump_if=0) */
static void gen_branch(Node *n, int r, const char *label, int jump_if)
{
    switch (n->kind) {
    case ND_NOT:
        gen_branch(n->lhs, r, label, !jump_if);
        return;
    case ND_LOGAND:
        if (!jump_if) {
            gen_branch(n->lhs, r, label, 0);
            gen_branch(n->rhs, r, label, 0);
        } else {
            char *skip = new_label("skip");
            gen_branch(n->lhs, r, skip, 0);
            gen_branch(n->rhs, r, label, 1);
            emit_label(skip);
        }
        return;
    case ND_LOGOR:
        if (jump_if) {
            gen_branch(n->lhs, r, label, 1);
            gen_branch(n->rhs, r, label, 1);
        } else {
            char *skip = new_label("skip");
            gen_branch(n->lhs, r, skip, 1);
            gen_branch(n->rhs, r, label, 0);
            emit_label(skip);
        }
        return;
    case ND_NUM: {
        int truth = n->ty && n->ty->kind == TY_PTR ? n->val != opt_null_value : n->val != 0;
        if (truth == (jump_if != 0))
            emit("jmp %s", label);
        return;
    }
    default:
        break;
    }
    gen_truth(n, r);
    emit("%s R%d, %s", jump_if ? "jt" : "jf", r, label);
}

/* -------------------------------------------------------------- statements */

static void loop_label(Node *target, const char *suffix, char *buf)
{
    const char *kind = target->kind == ND_DO ? "do" : target->kind == ND_SWITCH ? "switch" : "for";
    char name[80];
    sprintf(name, "%s_%d_%s", kind, target->id, suffix);
    strcpy(buf, local_label(name));
}

static void gen_asm(Node *n)
{
    fn_asm = 1;
    int i, k;
    for (i = 0; i < n->asm_parts.len; i++) {
        AsmLine *ln = n->asm_parts.data[i];
        Buf b;
        char *t;
        memset(&b, 0, sizeof b);
        for (k = 0; k < ln->segs.len; k++) {
            AsmSeg *sg = ln->segs.data[k];
            if (!sg->var) {
                if (sg->text)
                    buf_puts(&b, sg->text);
            } else if (sg->var->is_local && sg->want_addr) {
                /* mov Rn, {&local}: the whole line is replaced */
                b.len = 0;
                if (b.data)
                    b.data[0] = 0;
                buf_printf(&b, "lea %s, [BP%+d]", sg->text, sg->var->offset);
                break;
            } else if (sg->var->is_local) {
                buf_printf(&b, "[BP%+d]", sg->var->offset);
            } else {
                Obj *v = sg->var;
                char kind = v->is_function || obj_canon(v)->is_function ? 'F' : sym_rom(v) ? 'R' : 'M';
                buf_printf(&b, sg->want_addr ? "%s" : "[%s]", mark(kind, v, 0));
            }
        }
        t = buf_take(&b);
        if (opt_emit_hints)
            note_asm(t);
        emit("%s", t);
    }
}

/* A dense switch jumps through a table instead of comparing against every case: the value is range
 * checked, then used to index a table of code addresses that follows the jump in the function itself
 * (so function-local labels are in scope).  Returns 0 when a chain of comparisons is the better code. */
static int gen_switch_table(Node *n, int b, const char *end_label)
{
    Node *c;
    long long lo = 0, hi = 0, span;
    int ncases = 0, first = 1, k;
    int *slot;
    char *table, *deflt;
    for (c = n->case_next; c; c = c->case_next) {
        if (c->end_ - c->begin > 64)
            return 0;
        if (first || c->begin < lo) lo = c->begin;
        if (first || c->end_ > hi) hi = c->end_;
        first = 0;
        ncases++;
    }
    span = hi - lo + 1;
    if (ncases < 5 || span > 512 || span > 3LL * ncases)
        return 0;
    if (lo < -2147483647LL || hi > 2147483647LL)
        return 0;
    slot = xalloc(sizeof(int) * (size_t)span);
    for (k = 0; k < span; k++)
        slot[k] = -1;
    for (c = n->case_next; c; c = c->case_next) {
        long long v;
        for (v = c->begin; v <= c->end_; v++)
            slot[v - lo] = c->id;
    }
    deflt = n->default_case ? local_label(xformat("case_%d", n->default_case->id)) : xstrdup(end_label);
    table = new_label("jtab");
    if (lo)
        emit("isub R%d, %lld", b, lo);
    emit("mov R%d, R%d", b + 1, b);
    emit("ilt R%d, 0", b + 1);
    emit("jt R%d, %s", b + 1, deflt);
    emit("mov R%d, R%d", b + 1, b);
    emit("igt R%d, %lld", b + 1, span - 1);
    emit("jt R%d, %s", b + 1, deflt);
    emit("mov R%d, %s", b + 1, table);
    emit("iadd R%d, R%d", b + 1, b);
    emit("mov R%d, [R%d]", b + 1, b + 1);
    emit("jmp R%d", b + 1);
    emit_label(table);
    for (k = 0; k < span; k++)
        emit("pointer %s", slot[k] < 0 ? deflt : local_label(xformat("case_%d", slot[k])));
    return 1;
}

/* --yield-points: if the cycle counter has passed the deadline the scheduler left in memory, call the yield function.
 *     in Rs, TIM_CycleCounter / mov Rt, [deadline] / igt Rs, Rt / jf Rs, skip / call yield / skip:
 * With =N the whole check is only done every Nth time, counted in a variable of the compiler's.  The registers of an
 * enclosing statement expression are saved around the call, as for any call. */
static void gen_yield_point(void)
{
    int s = reg_base, t0 = temp_cur, i;
    int saved[LAST_REG + 2];
    char *skip = new_label("yield_skip"), *skip_n = NULL;
    check_reg(s + 1, NULL);
    if (opt_yield_points > 1) {
        skip_n = new_label("yield_count");
    }
    if (skip_n) {
        char *var = mark('M', yield_count_obj, 0);
        emit("mov R%d, [%s]", s, var);
        emit("iadd R%d, 1", s);
        emit("mov [%s], R%d", var, s);
        emit("ilt R%d, %d", s, opt_yield_points);
        emit("jt R%d, %s", s, skip_n);
        emit("mov R%d, 0", s);
        emit("mov [%s], R%d", var, s);
    }
    emit("in R%d, TIM_CycleCounter", s);
    emit("mov R%d, [%s]%s", s + 1, mark('M', yield_deadline_obj, 0), vt(1));   /* the scheduler writes it */
    emit("igt R%d, R%d", s, s + 1);
    emit("jf R%d, %s", s, skip);
    for (i = 0; i < s; i++) {
        saved[i] = alloc_temp(1);
        emit("mov [BP%+d], R%d", saved[i], i);
    }
    emit("call %s", mark('F', yield_fn_obj, 0));
    for (i = 0; i < s; i++)
        emit("mov R%d, [BP%+d]", i, saved[i]);
    temp_cur = t0;
    emit_label(skip);
    if (skip_n)
        emit_label(skip_n);
}

/* ---------------------------------------------------------------- debug markers (docs/DEBUG.md)
 * With -g the code carries comment lines for the debugger tools: `;@src FILE:LINE` before the instructions of each
 * statement, `;@var NAME loc=BP-3 type=int` where a variable comes into scope, `;@scope {` / `;@scope }` around the
 * blocks that declare some.  Nothing is keyed by assembly line number: the .asm.debug side file is made from the markers
 * of the finished file (write_with_debug), and v32opt / v32as read them. */

static const char *dbg_file;            /* the last ;@src written in this function (NULL: none yet) */
static int dbg_line;
static Node *dbg_body;                  /* the function's own block: its variables need no scope of their own */

/* SC-5: a statement written by a macro belongs to the line that uses the macro, not to the line of the macro's body (which may be
 * in a header): the outermost invocation is the token the expansion came from (Token.origin), and its line is where the program
 * says what it means.  A statement with no macro in it has no origin and keeps its own token's line. */
static Token *dbg_origin(Token *t)
{
    while (t && t->origin)
        t = t->origin;
    return t;
}

static void dbg_src(Node *n)
{
    Token *t = dbg_origin(n->tok);
    int line = t && t != n->tok ? t->line : n->line;
    const char *f = t && t->file && t->file->name ? t->file->name
                  : cur_fn && cur_fn->src_file ? cur_fn->src_file : "?";
    if (dbg_file && dbg_line == line && !strcmp(dbg_file, f))
        return;
    dbg_file = f;
    dbg_line = line;
    buf_printf(out, ";@src %s:%d\n", f, line);
}

/* The type of a variable as the debugger is told: int uint float bool ptr, T[N], and for a struct or union
 * struct:TAG:WORDS{NAME:TYPE@OFFSET;NAME:TYPE@OFFSET} / union:TAG:WORDS{...} (SC-3; the members of an anonymous member are
 * listed as the enclosing type's own, an offset is in words from the start; ';' because the .vars file is comma separated).
 * A nested aggregate is spelled out to a depth of DBG_DEPTH, deeper ones give only TAG:WORDS. */
#define DBG_DEPTH 6

static void dbg_type_depth(Type *t, Buf *b, int depth);

static void dbg_members(Type *t, int base, int depth, Buf *b, int *first)
{
    Member *m;
    for (m = t->members; m; m = m->next) {
        if (!m->name || !m->name[0]) {
            if (m->ty && (m->ty->kind == TY_STRUCT || m->ty->kind == TY_UNION))
                dbg_members(m->ty, base + m->offset, depth, b, first);     /* C11 anonymous struct / union */
            continue;
        }
        if (!*first)
            buf_putc(b, ';');
        *first = 0;
        buf_printf(b, "%s:", m->name);
        dbg_type_depth(m->ty, b, depth + 1);
        buf_printf(b, "@%d", base + m->offset);
    }
}

static void dbg_type_depth(Type *t, Buf *b, int depth)
{
    switch (t->kind) {
    case TY_BOOL:
        buf_puts(b, "bool");
        break;
    case TY_FLOAT:
        buf_puts(b, "float");
        break;
    case TY_PTR:
    case TY_FUNC:
        buf_puts(b, "ptr");
        break;
    case TY_ARRAY:
        dbg_type_depth(t->base, b, depth);
        if (t->array_len >= 0)
            buf_printf(b, "[%d]", t->array_len);
        else
            buf_puts(b, "[]");
        break;
    case TY_STRUCT:
    case TY_UNION:
        buf_printf(b, "%s:%s:%d", t->kind == TY_STRUCT ? "struct" : "union", t->tag && t->tag[0] ? t->tag : "-", t->size);
        if (t->members && !t->is_incomplete && depth < DBG_DEPTH) {
            int first = 1;
            buf_putc(b, '{');
            dbg_members(t, 0, depth, b, &first);
            buf_putc(b, '}');
        }
        break;
    case TY_INT:
        /* char, signed char, unsigned char and int8_t are `char` for the debugger (V32DBG: it shows the code and, when printable, the
         * character); short and int16_t stay int / uint: they are words of an int type (bits only wraps the value) */
        if (t->spell == SP_CHAR || t->bits == 8)
            buf_puts(b, "char");
        else
            buf_puts(b, t->is_unsigned ? "uint" : "int");
        break;
    default:                            /* enum, void */
        buf_puts(b, "int");
        break;
    }
}

static void dbg_type(Type *t, Buf *b)
{
    dbg_type_depth(t, b, 0);
}

char *dbg_type_string(Type *t)
{
    Buf b;
    memset(&b, 0, sizeof b);
    dbg_type(t, &b);
    return b.data ? b.data : xstrdup("int");
}

static void dbg_var(Obj *v)
{
    Buf ty;
    if (!v->name || !v->name[0] || !v->is_local)
        return;
    memset(&ty, 0, sizeof ty);
    dbg_type(v->ty, &ty);
    buf_printf(out, ";@var %s loc=BP%+d type=%s\n", v->name, v->offset, ty.data ? ty.data : "int");
}

/* does the block declare a variable of its own (directly, not in a nested block)? */
static int dbg_declares(Node *blk)
{
    Node *s, *t;
    for (s = blk ? blk->body : NULL; s; s = s->next) {
        if (s->kind == ND_NULL_EXPR && s->var)
            return 1;
        if (s->kind == ND_BLOCK && !s->end_)
            for (t = s->body; t; t = t->next)
                if (t->kind == ND_NULL_EXPR && t->var)
                    return 1;
    }
    return 0;
}

static void gen_stmt(Node *n, int is_tail)
{
    char l1[96], l2[96], l3[96];
    if (!n)
        return;
    if (opt_debug_info && n->line && n->kind != ND_BLOCK && n->kind != ND_NULL_EXPR)
        dbg_src(n);
    switch (n->kind) {
    case ND_NULL_EXPR:
        if (opt_debug_info && n->var)
            dbg_var(n->var);            /* a declaration (parse_decl.c) */
        return;

    case ND_BLOCK: {
        Node *s;
        int scope = opt_debug_info && n->end_ && n != dbg_body && dbg_declares(n);
        if (scope)
            buf_puts(out, ";@scope {\n");
        for (s = n->body; s; s = s->next)
            gen_stmt(s, is_tail && !s->next);
        if (scope)
            buf_puts(out, ";@scope }\n");
        return;
    }

    case ND_EXPR_STMT:
        if (n->lhs)
            gen_expr(n->lhs, reg_base);
        return;

    case ND_IF: {
        strcpy(l1, local_label(xformat("if_%d_else", n->id)));
        strcpy(l2, local_label(xformat("if_%d_end", n->id)));
        gen_branch(n->cond, reg_base, n->els ? l1 : l2, 0);
        gen_stmt(n->then, 0);
        if (n->els) {
            emit("jmp %s", l2);
            emit_label(l1);
            gen_stmt(n->els, 0);
        }
        emit_label(l2);
        return;
    }

    case ND_FOR:
        loop_label(n, "start", l1);
        loop_label(n, "continue", l2);
        loop_label(n, "end", l3);
        {
            int scope = opt_debug_info && n->init && n->init->kind == ND_BLOCK && !n->init->end_ && dbg_declares(n->init);
            if (scope)
                buf_puts(out, ";@scope {\n");      /* for (int i = ...): i is visible in the whole loop */
            if (n->init)
                gen_stmt(n->init, 0);
            loop_hint_line(n);
            emit_label(l1);
            if (n->cond)
                gen_branch(n->cond, reg_base, l3, 0);
            gen_stmt(n->then, 0);
            emit_label(l2);
            if (n->inc)
                gen_expr(n->inc, reg_base);
            if (cur_fn->yield_pts)              /* the back-edge: once per completed iteration */
                gen_yield_point();
            emit("jmp %s", l1);
            emit_label(l3);
            if (scope)
                buf_puts(out, ";@scope }\n");
        }
        return;

    case ND_DO:
        loop_label(n, "start", l1);
        loop_label(n, "continue", l2);
        loop_label(n, "end", l3);
        loop_hint_line(n);
        emit_label(l1);
        gen_stmt(n->then, 0);
        emit_label(l2);
        if (cur_fn->yield_pts)              /* before the test that may jump back */
            gen_yield_point();
        gen_branch(n->cond, reg_base, l1, 1);
        emit_label(l3);
        return;

    case ND_SWITCH: {
        Node *c;
        int b = reg_base;
        loop_label(n, "end", l3);
        gen_expr(n->cond, b);
        check_reg(b + 1, n);
        if (gen_switch_table(n, b, l3))
            goto switch_body;
        for (c = n->case_next; c; c = c->case_next) {
            char cl[64], vb[32], ve[32];
            strcpy(cl, local_label(xformat("case_%d", c->id)));
            fmt_imm(c->begin, vb);
            if (c->begin == c->end_) {
                emit("mov R%d, R%d", b + 1, b);
                emit("ieq R%d, %s", b + 1, vb);
                emit("jt R%d, %s", b + 1, cl);
            } else {
                char *skip = new_label("range_skip");
                fmt_imm(c->end_, ve);
                emit("mov R%d, R%d", b + 1, b);
                emit("ilt R%d, %s", b + 1, vb);
                emit("jt R%d, %s", b + 1, skip);
                emit("mov R%d, R%d", b + 1, b);
                emit("ile R%d, %s", b + 1, ve);
                emit("jt R%d, %s", b + 1, cl);
                emit_label(skip);
            }
        }
        if (n->default_case)
            emit("jmp %s", local_label(xformat("case_%d", n->default_case->id)));
        else
            emit("jmp %s", l3);
    switch_body:
        gen_stmt(n->then, 0);
        emit_label(l3);
        return;
    }

    case ND_CASE: {
        char cl[64];
        strcpy(cl, local_label(xformat("case_%d", n->id)));
        emit_label(cl);
        gen_stmt(n->lhs, is_tail);
        return;
    }

    case ND_LABEL:
        emit_label(local_label(n->unique_label + 2));
        if (n->backward_target && cur_fn->yield_pts)
            gen_yield_point();
        gen_stmt(n->lhs, is_tail);
        return;

    case ND_GOTO:
        if (n->unique_label)
            emit("jmp %s", local_label(n->unique_label + 2));
        return;

    case ND_BREAK:
        if (n->target) {
            loop_label(n->target, "end", l1);
            emit("jmp %s", l1);
        }
        return;

    case ND_CONTINUE:
        if (n->target) {
            loop_label(n->target, "continue", l1);
            emit("jmp %s", l1);
        }
        return;

    case ND_RETURN: {
        int b = reg_base;
        if (n->lhs) {
            if (is_byaddr(n->ty)) {
                gen_expr(n->lhs, b);
                emit("mov R%d, [BP%+d]", b + 1, cur_fn->retbuf->offset);
                check_reg(b + 2, n);
                copy_words(b + 1, b, n->ty->size, b + 2, n->lhs->ty->is_volatile);
                emit("mov R0, R%d", b + 1);
            } else {
                gen_expr(n->lhs, b);
                if (b != 0 && n->ty->kind != TY_VOID)
                    emit("mov R0, R%d", b);
            }
        }
        if (!is_tail)
            emit("jmp %s", return_label(cur_fn));
        return;
    }

    case ND_ASM:
        gen_asm(n);
        return;

    default:
        /* an expression used as a statement */
        gen_expr(n, reg_base);
        return;
    }
}

/* ---------------------------------------------------------------- functions */

/* code without the `;@stackargs` marks, in place (no hints wanted) */
static void drop_stackargs_marks(char *code)
{
    const size_t n = sizeof STACKARGS_MARK - 1;
    char *p = code;
    while ((p = strstr(p, STACKARGS_MARK)) != NULL)
        memmove(p, p + n, strlen(p + n) + 1);
}

/* The `;@fn` line of fn: the attributes v32opt can use (docs/HINTS.md).  Called when the body has been generated. */
static void hint_fn_line(Buf *text, Obj *fn)
{
    int order[ESC_MAX], i, j, n, first = 1, lo, hi;
    if (fn->main_args) {
        /* the link adds a call of v32_main_args that passes the addresses of argc and argv */
        fn_calls = 1;
        esc_note(fn->main_argc_off);
        esc_note(fn->main_argv_off);
        if (fn->main_envp_off)
            esc_note(fn->main_envp_off);
    }
    n = esc_n;
    buf_printf(text, ";@fn %s", mark('F', fn, 0));
    if (opt_debug_info && fn->line && fn->end_line >= fn->line)
        buf_printf(text, " lines=%d..%d", fn->line, fn->end_line);
    if (fn->is_noinline)
        buf_puts(text, " noinline");
    else if (fn->is_always_inline)
        buf_puts(text, " alwaysinline");
    else if (fn->is_inline)
        buf_puts(text, " inline");
    if (fn->is_cold)                    /* cold wins over hot, noinline over the inline requests */
        buf_puts(text, " cold");
    else if (fn->is_hot)
        buf_puts(text, " hot");
    if (fn->is_noreturn)
        buf_puts(text, " noreturn");
    if (fn->is_naked)
        buf_puts(text, " naked");
    else if (!fn_calls)
        buf_puts(text, " leaf");
    /* void: nothing comes back in R0, so v32opt can count R0 dead at its RET (what partial unrolling needs) */
    if (!fn->is_naked && !fn_asm && fn->ty->return_ty->kind == TY_VOID && !fn->main_args)
        buf_puts(text, " returns=0");
    if (fn->is_naked || fn->is_variadic || fn->body == NULL) {
        buf_puts(text, " escapes=all");     /* naked: no frame of ours; variadic: va_list walks the arguments */
    } else if (esc_all) {
        buf_puts(text, " escapes=all");
    } else if (!n) {
        buf_puts(text, " escapes=none");
    } else {
        for (i = 0; i < n; i++)
            order[i] = i;
        for (i = 1; i < n; i++) {               /* by first word */
            int k = order[i];
            for (j = i; j > 0 && esc_lo[order[j - 1]] > esc_lo[k]; j--)
                order[j] = order[j - 1];
            order[j] = k;
        }
        buf_puts(text, " escapes=");
        lo = esc_lo[order[0]];
        hi = esc_hi[order[0]];
        for (i = 1; i <= n; i++) {
            if (i < n && esc_lo[order[i]] <= hi + 1) {          /* overlapping or adjacent: one range */
                if (esc_hi[order[i]] > hi)
                    hi = esc_hi[order[i]];
                continue;
            }
            if (!first)
                buf_putc(text, ',');
            first = 0;
            if (lo == hi)
                buf_printf(text, "%+d", lo);
            else
                buf_printf(text, "%+d..%+d", lo, hi);
            if (i < n) {
                lo = esc_lo[order[i]];
                hi = esc_hi[order[i]];
            }
        }
    }
    buf_putc(text, '\n');
}

void gen_function_text(Obj *fn)
{
    Buf body, text;
    int frame;
    Obj *pend_main_var[3];
    int npend_main = 0;
    memset(&body, 0, sizeof body);
    memset(&text, 0, sizeof text);

    cur_fn = fn;
    fn_wide_labels = !opt_asm_standard && !fn->is_naked && asm_labels_in(fn->body);
    temp_cur = temp_max = max_out = 0;
    reg_base = 0;
    need_udivmod = 0;
    esc_n = esc_all = fn_calls = fn_asm = 0;
    esc_active = opt_emit_hints;
    out = &body;
    if (fn->yield_pts && opt_yield_loops && !fn->yield_decided) {
        /* compiled on its own (-c): the rest of the program is not known, so only a leaf function (it calls nothing,
         * so no call cycle passes through it) can do without the entry check */
        int k, leaf = !fn->makes_indirect_call;
        for (k = 0; leaf && k < fn->refs.len; k++) {
            Obj *r = fn->refs.data[k];
            if (r->is_function)
                leaf = 0;
        }
        fn->yield_entry = !leaf;
    }
    if (fn->yield_pts && (!opt_yield_loops || fn->yield_entry))
        gen_yield_point();
    dbg_file = NULL;
    dbg_line = 0;
    dbg_body = fn->body;
    gen_stmt(fn->body, 1);
    esc_active = 0;                     /* the prologue and epilogue below are not part of the body */
    if (fn->main_args && max_out < 2)
        max_out = 2;                    /* outgoing arguments of the v32_main_args call */
    frame = fn->stack_size + temp_max + max_out;
    fn->uses_udivmod = need_udivmod;
    fn->enhanced_asm = !opt_asm_standard;

    out = &text;
    if (opt_emit_hints)
        hint_fn_line(&text, fn);
    emit_label(mark('F', fn, 0));
    if (opt_debug_info)
        buf_printf(&text, ";@src %s:%d\n", fn->src_file ? fn->src_file : "?", fn->line);
    if (fn->is_naked) {
        /* no frame: the body is hand-written asm and supplies its own ret */
        buf_puts(&text, body.data ? body.data : "");
        buf_putc(&text, '\n');
    } else {
        emit("push BP" STACKARGS_MARK);
        emit("mov BP, SP");
        if (frame)
            emit("isub SP, %d", frame);
        if (fn->main_args) {
            /* argc = 0, argv = NULL, then whatever the program's v32_main_args makes of them (see relocate_text) */
            emit("mov R0, 0");
            emit("mov [BP%+d], R0", fn->main_argc_off);
            emit("mov R0, %d", opt_null_value);
            emit("mov [BP%+d], R0", fn->main_argv_off);
            if (fn->main_envp_off) {
                emit("mov R0, %d", opt_null_value);
                emit("mov [BP%+d], R0", fn->main_envp_off);
                buf_printf(&text, "\x01H%d,%d,%d\x02", fn->main_argc_off, fn->main_argv_off, fn->main_envp_off);
            } else
                buf_printf(&text, "\x01H%d,%d\x02", fn->main_argc_off, fn->main_argv_off);
        }
        if (opt_debug_info) {
            /* the parameters live at BP+2.. once the frame is set up; the entry function's are locals (argc, argv) */
            Obj *p;
            for (p = fn->params; p; p = p->next)
                dbg_var(p);
            if (fn->main_args)
                for (p = fn->locals; p; p = p->next)       /* newest first: the order is the reverse of the declaration */
                    if (npend_main < 3 && p->is_local && !p->is_param && (p->offset == fn->main_argc_off || p->offset == fn->main_argv_off || (fn->main_envp_off && p->offset == fn->main_envp_off)))
                        pend_main_var[npend_main++] = p;
            while (npend_main > 0)
                dbg_var(pend_main_var[--npend_main]);
        }
        buf_puts(&text, body.data ? body.data : "");
        if (opt_debug_info && fn->end_line)
            buf_printf(&text, ";@src %s:%d\n", fn->src_file ? fn->src_file : "?", fn->end_line);     /* the epilogue is the closing brace */
        buf_printf(&text, "%s:\n", return_label(fn));
        emit("mov SP, BP");
        emit("pop BP");
        emit("ret");
        buf_putc(&text, '\n');
    }
    fn->asm_text = buf_take(&text);
    cur_fn = NULL;
}

/* ------------------------------------------------------------- global data */

static unsigned cell_bits(InitCell *c)
{
    if (c->kind == IC_FLOAT)
        return float_bits(c->fval);
    return (unsigned)c->ival;
}

static char *ref_operand(InitCell *c)
{
    Obj *t = obj_canon(c->ref);
    if (!t->label)
        fatal("internal error: initializer refers to unlinked object '%s'", t->name);
    if (opt_pic_data && !obj_in_rom(t) && !t->is_function)
        return ram_operand(t, 0);
    return t->label;
}

/* The operand that holds the address a cell refers to, plus its addend.  A RAM target has a known
 * address; a label with an addend needs v32as's `label+N` (enhanced syntax), else a runtime iadd. */
static int ref_with_addend(InitCell *c, char **buf)
{
    Obj *t = obj_canon(c->ref);
    *buf = ref_operand(c);
    if (!c->addend)
        return 0;
    if (!obj_in_rom(t) && !t->is_function) {
        *buf = ram_operand(t, c->addend);
        return 0;
    }
    if (!opt_asm_standard) {
        *buf = xformat("%s%+d", *buf, c->addend);
        return 0;
    }
    return 1;
}

/* The operand for the RAM word OFF words after variable O.  In the enhanced syntax it stays an expression over the
 * variable's %define, so that `v32as -D global_NAME=ADDR` moves the whole variable. */
char *ram_operand(Obj *o, long off)
{
    if (opt_pic_data && !o->has_fixed_addr)            /* an offset from the data base: a data relocation for v32as -r */
        return xformat("__data_base+%ld", o->addr + off);
    if (opt_asm_standard)
        return xformat("%ld", o->addr + off);
    if (!off)
        return xstrdup(o->label);
    return xformat("%%eval(%s%+ld)", o->label, off);
}

static void gen_global_init(Obj *o, Buf *text)
{
    struct InitData *d = o->init;
    InitCell *c;
    int ncells = 0, last = 0;
    char ib[40];

    for (c = d->cells; c; c = c->next) {
        ncells++;
        if (c->offset + 1 > last)
            last = c->offset + 1;
    }
    if (!ncells)
        return;
    out = text;

    if (ncells > 4) {
        /* ROM image, block-copied */
        unsigned *words = xalloc(sizeof(unsigned) * (size_t)last);
        int k, col = 0;
        char *lbl = xformat("__init_%s", o->label);
        for (c = d->cells; c; c = c->next)
            if (c->kind != IC_REF)
                words[c->offset] = cell_bits(c);
        buf_printf(&rodata, "%s:\n", lbl);
        for (k = 0; k < last; k++) {
            if (col == 0)
                buf_puts(&rodata, "  integer ");
            sprintf(ib, "0x%08X", words[k]);
            buf_puts(&rodata, ib);
            col++;
            if (col == 8 || k == last - 1) {
                buf_putc(&rodata, '\n');
                col = 0;
            } else {
                buf_puts(&rodata, ", ");
            }
        }
        emit("mov SR, %s", lbl);
        emit("mov DR, %s", ram_operand(o, 0));
        emit("mov CR, %d", last);
        emit("movs");
        for (c = d->cells; c; c = c->next) {
            if (c->kind == IC_REF) {
                char *t;
                int add = ref_with_addend(c, &t);
                emit("mov R0, %s", t);
                if (add)
                    emit("iadd R0, %d", c->addend);
                emit("mov [%s], R0", ram_operand(o, c->offset));
            }
        }
        return;
    }
    for (c = d->cells; c; c = c->next) {
        if (c->kind == IC_REF) {
            char *t;
            int add = ref_with_addend(c, &t);
            emit("mov R0, %s", t);
            if (add)
                emit("iadd R0, %d", c->addend);
        } else {
            unsigned u = cell_bits(c);
            if (u == 0)
                continue;       /* RAM starts zeroed */
            if (c->kind == IC_FLOAT)
                fmt_bits(u, ib);
            else
                fmt_imm((long long)(int)u, ib);
            emit("mov R0, %s", ib);
        }
        emit("mov [%s], R0", ram_operand(o, c->offset));
    }
}

static int is_plain_ascii(int *d, int n)
{
    int i;
    for (i = 0; i < n; i++)
        if (d[i] < 32 || d[i] > 126 || d[i] == '"' || d[i] == '\\')
            return 0;
    return 1;
}

/* The name the assembler is given for an embedded file: it has to work from wherever the .asm ends up, so it is made
 * relative to the .asm's own directory (or absolute), never to the compiler's current directory. */
static char *embed_asm_path(Obj *o)
{
    char *abs, *odir, *rel;
    if (opt_stock_dialect && opt_embed_paths == 0 && o->embed_resolved) {   /* (an explicit --embed-paths wins) */
        /* the stock tools open the name from the directory they run in (compile and assemble alike): the file found,
         * relative to the current directory, with '/' and the real case (Windows spellings resolved; path_case_fold) */
        char *cwd = path_cwd();
        abs = path_absolute(o->embed_resolved);
        rel = cwd ? path_relative_to(path_normalize(cwd), abs) : NULL;
        return rel ? rel : abs;
    }
    if (opt_embed_paths == 3 || !o->embed_resolved)
        return o->embed_path;
    abs = path_absolute(o->embed_resolved);
    if (opt_embed_paths == 1 || !gen_out_path)
        return abs;
    odir = path_absolute(path_dir(gen_out_path));
    rel = path_relative_to(odir, abs);
    if (rel)
        return rel;
    return abs;
}

static void gen_rom_object(Obj *o)
{
    buf_printf(&rodata, "%s:\n", o->label);
    if (o->is_string) {
        if (is_plain_ascii(o->sdata, o->slen)) {
            int i;
            buf_puts(&rodata, "  string \"");
            for (i = 0; i < o->slen; i++)
                buf_putc(&rodata, o->sdata[i]);
            buf_puts(&rodata, "\"\n");
        } else {
            int i, col = 0;
            for (i = 0; i <= o->slen; i++) {
                int v = i < o->slen ? o->sdata[i] : 0;
                if (col == 0)
                    buf_puts(&rodata, "  integer ");
                if (v == (-2147483647 - 1))          /* (the stock assembler takes no -2147483648) */
                    buf_puts(&rodata, "0x80000000");
                else
                    buf_printf(&rodata, "%d", v);
                col++;
                if (col == 12 || i == o->slen) {
                    buf_putc(&rodata, '\n');
                    col = 0;
                } else {
                    buf_puts(&rodata, ", ");
                }
            }
        }
        return;
    }
    if (o->is_embedded) {
        buf_puts(&rodata, "  datafile \"");
        {
            const char *p;
            for (p = embed_asm_path(o); *p; p++) {
                if (*p == '"' || *p == '\\')
                    buf_putc(&rodata, '\\');
                buf_putc(&rodata, *p);
            }
        }
        buf_puts(&rodata, "\"\n");
        {
            /* `embedded T name[N] = "file"` with N larger than the file: the rest is zero */
            int pad = o->ty->size - o->embed_words, col = 0;
            while (pad > 0) {
                if (col == 0)
                    buf_puts(&rodata, "  integer ");
                buf_puts(&rodata, "0");
                pad--;
                col++;
                if (col == 12 || pad == 0) {
                    buf_putc(&rodata, '\n');
                    col = 0;
                } else {
                    buf_puts(&rodata, ", ");
                }
            }
        }
        return;
    }
    {
        /* initialised const data: a dense image */
        int size = o->ty->size > 0 ? o->ty->size : 1;
        InitCell *c;
        unsigned *words = xalloc(sizeof(unsigned) * (size_t)size);
        char **refs = xalloc(sizeof(char *) * (size_t)size);
        int k, col = 0;
        for (c = o->init->cells; c; c = c->next) {
            if (c->offset >= size)
                continue;
            if (c->kind == IC_REF) {
                Obj *t = obj_canon(c->ref);
                if (obj_in_rom(t) || t->is_function) {
                    if (c->addend && opt_asm_standard)
                        error_obj(o, "'%s': address plus offset in read-only data needs the enhanced assembly syntax (v32as)", o->name);
                    refs[c->offset] = c->addend ? xformat("%s%+d", t->label, c->addend) : t->label;
                } else {
                    if (opt_pic_data && !t->has_fixed_addr)
                        refs[c->offset] = ram_operand(t, c->addend);
                    else
                        words[c->offset] = (unsigned)(t->addr + c->addend);
                }
            } else {
                words[c->offset] = cell_bits(c);
            }
        }
        for (k = 0; k < size; k++) {
            if (refs[k]) {
                if (col) {
                    buf_putc(&rodata, '\n');
                    col = 0;
                }
                buf_printf(&rodata, "  pointer %s\n", refs[k]);
                continue;
            }
            if (col == 0)
                buf_puts(&rodata, "  integer ");
            buf_printf(&rodata, "0x%08X", words[k]);
            col++;
            if (col == 8 || k == size - 1 || refs[k + 1]) {
                buf_putc(&rodata, '\n');
                col = 0;
            } else {
                buf_puts(&rodata, ", ");
            }
        }
    }
}

static const char *udivmod_routine =
    "__v32cc_udivmod:\n"
    "  mov R2, R1\n"
    "  ilt R2, 0\n"
    "  jt R2, __v32cc_ud_big\n"
    "  mov R2, R0\n"
    "  ilt R2, 0\n"
    "  jt R2, __v32cc_ud_abig\n"
    "  mov R2, R0\n"
    "  idiv R0, R1\n"
    "  imod R2, R1\n"
    "  mov R1, R2\n"
    "  ret\n"
    "__v32cc_ud_big:\n"
    "  mov R2, R0\n"
    "  xor R2, 0x80000000\n"
    "  mov R3, R1\n"
    "  xor R3, 0x80000000\n"
    "  ige R2, R3\n"
    "  jt R2, __v32cc_ud_big1\n"
    "  mov R1, R0\n"
    "  mov R0, 0\n"
    "  ret\n"
    "__v32cc_ud_big1:\n"
    "  isub R0, R1\n"
    "  mov R1, R0\n"
    "  mov R0, 1\n"
    "  ret\n"
    "__v32cc_ud_abig:\n"
    "  mov R2, R0\n"
    "  shl R2, -1\n"
    "  idiv R2, R1\n"
    "  shl R2, 1\n"
    "  mov R3, R2\n"
    "  imul R3, R1\n"
    "  mov R4, R0\n"
    "  isub R4, R3\n"
    "  mov R5, R4\n"
    "  xor R5, 0x80000000\n"
    "  mov R3, R1\n"
    "  xor R3, 0x80000000\n"
    "  ige R5, R3\n"
    "  jf R5, __v32cc_ud_done\n"
    "  iadd R2, 1\n"
    "  isub R4, R1\n"
    "__v32cc_ud_done:\n"
    "  mov R0, R2\n"
    "  mov R1, R4\n"
    "  ret\n\n";

/* -------------------------------------------------------------- the image */

/* -g also writes NAME.asm.sym, one line per function, RAM variable and read-only datum:
 *     kind,name,address,words,cfile,cline         kind F function, V RAM variable, R ROM data
 * A RAM variable's address is final (unless the assembler is given -D global_NAME=ADDR); a function's or ROM datum's
 * address is not known before assembly, so it is the assembly label with a leading '@' and tools/v32sym.py turns it
 * into a number using v32as's -g output.  A function's size is 0 here for the same reason. */
static void symbols_to(Image *im, FILE *fp)
{
    int i;
    long rodata_total = 0;
    fputs("# v32cc symbols v1: kind,name,address,words,cfile,cline\n", fp);
    for (i = 0; i < im->funcs.len; i++) {
        Obj *o = im->funcs.data[i];
        fprintf(fp, "F,%s,@%s,0,%s,%d\n", o->name, o->label, o->src_file ? o->src_file : "", o->line);
    }
    for (i = 0; i < im->ram.len; i++) {
        Obj *o = im->ram.data[i];
        fprintf(fp, "V,%s,%ld,%d,%s,%d\n", o->name, o->addr, o->ty->size > 0 ? o->ty->size : 1,
                o->src_file ? o->src_file : "", o->line);
    }
    {
        long off = 0;
        for (i = 0; i < im->rom.len; i++) {
            Obj *o = im->rom.data[i];
            long words = o->is_string ? o->slen + 1
                       : o->is_embedded ? (o->ty->size > o->embed_words ? o->ty->size : o->embed_words)
                       : (o->ty->size > 0 ? o->ty->size : 1);
            if (!o->is_string && o->name[0])
                fprintf(fp, "R,%s,@rodata+%ld,%ld,%s,%d\n", o->name, off, words, o->src_file ? o->src_file : "", o->line);
            off += words;
        }
        rodata_total = off;
    }
    fprintf(fp, "# rodata-words %ld\n", rodata_total);
}

static void write_symbols(Image *im, const char *asm_path)
{
    char *path = xformat("%s.sym", asm_path);
    FILE *fp = fopen_out(path, "wb");
    if (!fp)
        fatal("cannot open symbol file \"%s\"", path);
    symbols_to(im, fp);
    fclose(fp);
}

/* --print-kept: the surviving functions, variables and ROM data, in the .sym format, on standard output */
void print_kept_symbols(Image *im)
{
    symbols_to(im, stdout);
}

/* The .debug side file (stock format: asmfile,asmline,cfile,cline[,function]) made from the ;@src markers of the
 * finished assembly text, so the line numbers are those of the file as written.  An entry goes to the first instruction
 * after a marker (labels, comments and blank lines do not count); the first entry after a function's label also names
 * the function.  The text is written as it is, markers included.  v32as -g reads the markers directly; this file is for
 * the tools that still want the old one. */
static void write_with_debug(char *s, FILE *fp, const char *asm_path, Image *im)
{
    char *dbg_path = xformat("%s.debug", asm_path);
    FILE *df = fopen_out(dbg_path, "wb");
    const char *base = strrchr(asm_path, '/');
    Map names;
    char *pfile = NULL;                 /* the marker waiting for an instruction (NULL: none, or ";@src -") */
    int pline = 0, outline = 0, i;
    const char *fname = NULL;           /* set by a function label, used by the next entry */
    char *p = s;
    memset(&names, 0, sizeof names);
    base = base ? base + 1 : asm_path;
    if (!df)
        fatal("cannot open debug file \"%s\"", dbg_path);
    for (i = 0; i < im->funcs.len; i++) {
        Obj *o = im->funcs.data[i];
        if (o->label)
            map_put(&names, o->label, o->name);
    }
    while (*p) {
        char *e = strchr(p, '\n');
        int len = e ? (int)(e - p) : (int)strlen(p);
        char *q = p;
        outline++;
        while (q < p + len && (*q == ' ' || *q == '\t'))
            q++;
        if (q < p + len && *q == ';') {
            if (!strncmp(q, ";@src ", 6)) {
                char *t = q + 6, *te = p + len, *colon = NULL, *c;
                for (c = t; c < te; c++)
                    if (*c == ':')
                        colon = c;
                pfile = NULL;
                if (te - t == 1 && *t == '-') {
                    /* no source for what follows */
                } else if (colon && colon > t) {
                    pfile = xstrndup(t, (int)(colon - t));
                    pline = atoi(colon + 1);
                }
            }
        } else if (q < p + len) {
            if (q[len - (int)(q - p) - 1] == ':' && !memchr(q, ' ', (size_t)(len - (int)(q - p)))) {
                /* a label; a function's tells the next entry whose function it is */
                char *lab = xstrndup(q, len - (int)(q - p) - 1);
                const char *nm = map_get(&names, lab);
                if (nm)
                    fname = nm;
            } else if (pfile) {
                fprintf(df, "%s,%d,%s,%d", base, outline, pfile, pline);
                if (fname)
                    fprintf(df, ",%s", fname);
                fputc('\n', df);
                fname = NULL;
                pfile = NULL;
            }
        }
        fwrite(p, 1, (size_t)len, fp);
        fputc('\n', fp);
        if (!e)
            break;
        p = e + 1;
    }
    fclose(df);
}

static Arena fn_scratch;               /* gen_image: one function at a time */

/* ";@src -" at the end of text (docs/DEBUG.md): it ends the variable ranges of the function before it, and says the code
 * after it has no source.  Not written twice in a row. */
static void dbg_no_source(Buf *b)
{
    static const char m[] = ";@src -\n";
    int n = (int)sizeof m - 1;
    if (b->len >= n && !memcmp(b->data + b->len - n, m, (size_t)n))
        return;
    buf_puts(b, m);
}

int opt_clear_globals = 1;

/* The globals start at zero, as C says: the console clears its RAM at power-on, but the BIOS runs first and may leave
 * its own variables there.  Not done when a loader places the data (it clears it), nor for C called from v32lua (the
 * start code is not what starts that program). */
static void emit_clear_globals(Image *im, Buf *b)
{
    long lo = -1, hi = 0;
    int i;
    if (!opt_clear_globals || opt_data_after_text || opt_pic_data || opt_ffi_c_heap >= 0)
        return;
    for (i = 0; i < im->ram.len; i++) {
        Obj *o = im->ram.data[i];
        if (o->has_fixed_addr || o->ty->size <= 0)
            continue;
        if (lo < 0 || o->addr < lo)
            lo = o->addr;
        if (o->addr + o->ty->size > hi)
            hi = o->addr + o->ty->size;
    }
    if (lo < 0)
        return;
    buf_puts(b, "  ; the globals start at zero, whatever the BIOS left in RAM\n");
    buf_printf(b, "  mov CR, %ld\n  mov DR, %ld\n  mov SR, 0\n  sets\n", hi - lo, lo);
}

void gen_image(Image *im, FILE *fp, const char *asm_path)
{
    Obj *img_exit_hook = im->exit_hook;
    Obj *img_start_hook = im->start_hook;
    Buf text;
    Buf pre;
    Buf init_fn;
    int i, any_init = 0, stream = !opt_debug_info;
    char *s;
    img = im;
    gen_out_path = asm_path;
    memset(&init_fn, 0, sizeof init_fn);
    memset(&text, 0, sizeof text);
    memset(&pre, 0, sizeof pre);
    memset(&rodata, 0, sizeof rodata);

    /* global initialisation function */
    {
        Buf initf;
        memset(&initf, 0, sizeof initf);
        out = &initf;
        for (i = 0; i < im->ram.len; i++) {
            Obj *o = im->ram.data[i];
            if (o->init) {
                Buf piece;
                memset(&piece, 0, sizeof piece);
                gen_global_init(o, &piece);
                if (piece.len) {
                    any_init = 1;
                    buf_puts(&initf, piece.data);
                }
            }
        }
        if (any_init) {
            buf_puts(&init_fn, "__global_scope_initialization:\n");
            buf_puts(&init_fn, "  push BP\n  mov BP, SP\n");
            buf_puts(&init_fn, initf.data);
            buf_puts(&init_fn, "  mov SP, BP\n  pop BP\n  ret\n\n");
        }
    }

    /* the start of the program: it does not depend on the code, so it is known first */
    if (opt_ffi_c_heap >= 0)            /* v32lua's FFI reads these two lines when it compiles the Lua side */
        buf_printf(&pre, ";;FFI_MAX_MEM %ld\n;;FFI_C_HEAP %ld\n", im->ram_end, opt_ffi_c_heap);
    if (opt_emit_hints) {
        /* every function here saves nothing for its caller (docs/HINTS.md); hand-written modules linked in with
         * --asm-objects are not ours to promise for */
        buf_puts(&pre, opt_asm_objects ? ";@hints 1\n" : ";@hints 1 abi=caller-save\n");
    }
    if (opt_debug_info) {               /* the source language, and no source for the startup code (docs/DEBUG.md) */
        buf_puts(&pre, ";@lang c\n;@src -\n");
        /* SC-2: the globals, one ;@var each outside any function (v32as keeps them to the end of the program).  The location is
         * the assembly symbol, so v32as -D global_NAME=ADDR and the link's layout are followed; under --data-after-text it is
         * __data_base+N; with --pic-data an address is a data relocation and none is written. */
        if (!opt_pic_data) {
            for (i = 0; i < im->ram.len; i++) {
                Obj *o = im->ram.data[i];
                const char *ty = o->dbg_type ? o->dbg_type : (o->dbg_type = dbg_type_string(o->ty));
                if (!o->name || !o->name[0] || !o->label)
                    continue;
                if (opt_data_after_text && !o->has_fixed_addr)
                    buf_printf(&pre, ";@var %s loc=__data_base+%ld", o->name, o->addr);
                else
                    buf_printf(&pre, ";@var %s loc=%s", o->name, o->label);
                if (ty[0])
                    buf_printf(&pre, " type=%s", ty);
                buf_putc(&pre, '\n');
            }
        }
    }
    if (opt_bios) {
        buf_puts(&pre, "; hardware error vector\n");
        buf_printf(&pre, "  call %s\n  wait\n  hlt\n\n", im->error_handler->label);
    }
    buf_puts(&pre, "; program start section\n");
    emit_clear_globals(im, &pre);
    if (any_init)
        buf_puts(&pre, "  call __global_scope_initialization\n");
    for (i = 0; i < im->dyn_inits.len; i++)         /* stock dialect: the initializers that run (parse_decl.c) */
        buf_printf(&pre, "  call %s\n", ((Obj *)im->dyn_inits.data[i])->label);
    if (img_start_hook)
        buf_printf(&pre, "  call %s\n", img_start_hook->label);
    if (img_exit_hook)
        buf_printf(&pre, "  call %s\n  push R0\n  call %s\n  hlt\n\n", im->entry->label, img_exit_hook->label);
    else
        buf_printf(&pre, "  call %s\n  hlt\n\n", im->entry->label);
    if (opt_asm_objects) {
        /* the labels another module (assembled with v32as -C and linked by v32ld) may use */
        buf_puts(&pre, "; symbols shared with other modules\n");
        for (i = 0; i < im->funcs.len; i++) {
            Obj *o = im->funcs.data[i];
            if (!o->is_static)
                buf_printf(&pre, "  global %s\n", o->label);
        }
        for (i = 0; i < im->rom.len; i++) {
            Obj *o = im->rom.data[i];
            if (!o->is_string && !o->is_static && o->name[0])
                buf_printf(&pre, "  global %s\n", o->label);
        }
        buf_putc(&pre, '\n');
    }
    if (opt_data_after_text) {
        long words = 0;
        for (i = 0; i < im->ram.len; i++) {
            Obj *o = im->ram.data[i];
            if (!o->has_fixed_addr && o->addr + o->ty->size > words)
                words = o->addr + o->ty->size;
        }
        buf_printf(&pre, "; the globals follow the program: __data_base is the label after its last word; %ld words, zeroed by the loader\n"
                         "  %%define __V32X_DATAWORDS %ld\n\n", words, words);
    } else if (opt_pic_data)
        buf_puts(&pre, "; the data base: addresses of globals are __data_base+N, data relocations for v32as -r\n  datasym __data_base\n\n");
    buf_puts(&pre, "; location of global variables\n");
    for (i = 0; i < im->ram.len; i++) {
        Obj *o = im->ram.data[i];
        if (opt_data_after_text && !o->has_fixed_addr)
            buf_printf(&pre, "  %%define %s __data_base+%ld\n", o->label, o->addr);
        else if (opt_asm_standard)
            buf_printf(&pre, "  %%define %s %ld\n", o->label, o->addr);
        else            /* v32as -D global_NAME=ADDR places a variable (the first definition wins) */
            buf_printf(&pre, "  %%ifndef %s\n  %%define %s %ld\n  %%endif\n", o->label, o->label, o->addr);
    }
    buf_putc(&pre, '\n');

    /* Without -g the text goes to the file as it is made (a big program is a megabyte or more, and so is every copy of
     * it); with -g it is collected, because the debug lines have to be interpreted and removed afterwards. */
    if (stream) {
        fputs(pre.data, fp);
        fputs(init_fn.data ? init_fn.data : "", fp);
    } else {
        if (init_fn.data)
            dbg_no_source(&text);
        buf_puts(&text, init_fn.data ? init_fn.data : "");
    }

    if (opt_emit_hints && !opt_asm_objects) {
        /* `;@fn F clobbers=` (clobbers.c): every function's list depends on its callees', so all the code is read
         * before the first function is written.  A function compiled here is generated now (the loop below then
         * finds its text); one from an object is unpacked twice. */
        clob_begin(&im->funcs);
        clob_scan_helper(udivmod_routine);
        for (i = 0; i < im->funcs.len; i++) {
            Obj *fn = im->funcs.data[i];
            Arena *save = cur_arena;
            ArenaMark mk;
            if (!fn->asm_text && !fn->asm_packed)
                gen_function_text(fn);
            mk = arena_mark(&fn_scratch);
            cur_arena = &fn_scratch;
            if (fn->asm_text)
                clob_scan(fn, fn->asm_text);
            else if (fn->asm_packed)
                clob_scan(fn, text_unpack(fn->asm_packed, fn->asm_len));
            cur_arena = save;
            arena_release(&fn_scratch, mk);
        }
        clob_close(&im->funcs);
    }

    {
        int any_udivmod = 0;
        for (i = 0; i < im->funcs.len; i++) {
            Obj *fn = im->funcs.data[i];
            char *code;
            size_t code_size;
            Arena *save = cur_arena;
            ArenaMark mk = arena_mark(&fn_scratch);
            /* a function read from an object is only unpacked, relocated and written: all of that is gone once written (the
             * code generator, for a function compiled here, may leave things behind, e.g. in rodata, so it keeps the arena) */
            int scratch = stream && fn->asm_packed && !fn->asm_text;
            if (scratch)
                cur_arena = &fn_scratch;
            if (!fn->asm_text && fn->asm_packed)
                fn->asm_text = text_unpack(fn->asm_packed, fn->asm_len);     /* a function from an object */
            if (!fn->asm_text)
                gen_function_text(fn);
            if (fn->uses_udivmod)
                any_udivmod = 1;
            code = relocate_text(fn, fn->asm_text);
            code_size = strlen(code) + 1;
            if (!opt_emit_hints)
                drop_stackargs_marks(code);
            if (opt_emit_hints && !opt_asm_objects)
                code = clob_annotate(fn, code), code_size = strlen(code) + 1;
            if (stream)
                fputs(code, fp);
            else {
                /* a function compiled without -g (the library's) has no markers of its own: it must not inherit a line */
                if (opt_debug_info && !strstr(code, ";@src "))
                    dbg_no_source(&text);
                buf_puts(&text, code);
                if (opt_debug_info)         /* ends the variables of this function (v32as -g), whatever comes next */
                    dbg_no_source(&text);
            }
            if (scratch) {
                cur_arena = save;
                arena_release(&fn_scratch, mk);
            } else {
                xfree(code, code_size);
                xfree(fn->asm_text, strlen(fn->asm_text) + 1);
            }
            fn->asm_text = NULL;
        }
        need_udivmod = any_udivmod;
    }

    if (need_udivmod) {
        const char *hl = opt_emit_hints && !opt_asm_objects ? clob_helper_line() : NULL;
        if (stream) {
            if (hl)
                fputs(hl, fp);
            fputs(udivmod_routine, fp);
        } else {
            if (opt_debug_info)
                dbg_no_source(&text);
            if (hl)
                buf_puts(&text, hl);
            buf_puts(&text, udivmod_routine);
        }
    }

    for (i = 0; i < im->rom.len; i++)
        gen_rom_object(im->rom.data[i]);

    if (opt_asm_objects && asm_externs.len) {
        buf_puts(&rodata, "; defined by other modules\n");
        for (i = 0; i < asm_externs.len; i++)
            buf_printf(&rodata, "  extern %s\n", (char *)asm_externs.data[i]);
    }

    if (rodata.len) {
        if (stream) {
            fputs("; read-only data\n", fp);
            fputs(rodata.data, fp);
        } else {
            buf_puts(&text, "; read-only data\n");
            buf_puts(&text, rodata.data);
        }
    }
    if (opt_data_after_text) {
        if (stream)
            fputs("; the end of the program: the globals start here\n__data_base:\n", fp);
        else
            buf_puts(&text, "; the end of the program: the globals start here\n__data_base:\n");
    }
    if (stream)
        return;
    buf_puts(&pre, text.data ? text.data : "");
    s = buf_take(&pre);
    write_with_debug(s, fp, asm_path, im);
    write_symbols(im, asm_path);
}
