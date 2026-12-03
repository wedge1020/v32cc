/* lint.c -- the warnings that help a learner: unused-variable, uninitialized, unused-function, missing-return.
 * They are conservative: each one reports only the plain cases, so that -Wall can be turned on for a course's programs
 * without false alarms.  All four are off unless -Wall (or -Wkind) asks for them.
 *
 * The walk visits a function's tree in evaluation order (the right side of an assignment before its target) and
 * records for every scalar local variable how it is first met: written (or its address taken), or read. */
#include "v32cc.h"
#include "parse.h"

static void walk(Node *n);

static int lint_local(Obj *v)
{
    return v && v->is_local && !v->is_param && v->name[0] && strncmp(v->name, "__", 2) && v->tok &&
           v->ty->kind != TY_ARRAY && v->ty->kind != TY_STRUCT && v->ty->kind != TY_UNION;
}

static void walk_list(Node *n)
{
    for (; n; n = n->next)
        walk(n);
}

static void note_read(Node *n)
{
    Obj *v = n->var;
    if (!v || !v->is_local)
        return;
    v->lint_reads++;
    if (!v->lint_state) {
        v->lint_state = 2;
        v->lint_tok = n->tok;
    }
}

static void note_write(Node *n)
{
    Obj *v = n->var;
    if (!v || !v->is_local)
        return;
    v->lint_writes++;
    if (!v->lint_state)
        v->lint_state = 1;
}

static void walk_target(Node *t)
{
    if (t && t->kind == ND_VAR)
        note_write(t);
    else
        walk(t);
}

static void walk(Node *n)
{
    int k;
    if (!n)
        return;
    switch (n->kind) {
    case ND_VAR:
        note_read(n);
        return;
    case ND_ASSIGN:
        walk(n->rhs);
        walk_target(n->lhs);
        return;
    case ND_ADDR:
        if (n->lhs && n->lhs->kind == ND_VAR && n->lhs->var && n->lhs->var->is_local) {
            n->lhs->var->lint_addr = 1;
            n->lhs->var->lint_reads++;
            if (!n->lhs->var->lint_state)
                n->lhs->var->lint_state = 1;
            return;
        }
        walk(n->lhs);
        return;
    case ND_MEMZERO:
        if (n->var) {
            n->var->lint_writes++;
            if (!n->var->lint_state)
                n->var->lint_state = 1;
        }
        return;
    case ND_ASM:
        for (k = 0; k < n->asm_parts.len; k++) {
            AsmLine *l = n->asm_parts.data[k];
            int j;
            for (j = 0; j < l->segs.len; j++) {
                AsmSeg *s = l->segs.data[j];
                if (s->var && s->var->is_local) {
                    s->var->lint_addr = 1;      /* inline assembly may do anything with it */
                    s->var->lint_reads++;
                    if (!s->var->lint_state)
                        s->var->lint_state = 1;
                }
            }
        }
        return;
    case ND_FOR:
        walk(n->init);
        walk(n->cond);
        walk(n->then);
        walk(n->inc);
        return;
    case ND_DO:
        walk(n->then);
        walk(n->cond);
        return;
    case ND_IF:
    case ND_COND:
        walk(n->cond);
        walk(n->then);
        walk(n->els);
        return;
    case ND_FUNCALL:
        walk(n->lhs);
        walk_list(n->args);
        return;
    case ND_BLOCK:
    case ND_STMT_EXPR:
        walk_list(n->body);
        return;
    case ND_GOTO:
    case ND_BREAK:
    case ND_CONTINUE:
    case ND_NUM:
    case ND_FNUM:
    case ND_FRAME:
        return;
    default:
        walk(n->lhs);
        walk(n->rhs);
        walk(n->cond);
        walk(n->then);
        walk(n->els);
        walk_list(n->body);
        return;
    }
}

/* Does a `break` somewhere inside n leave the statement `target`? */
static int has_break(Node *n, Node *target)
{
    if (!n)
        return 0;
    if (n->kind == ND_BREAK && n->target == target)
        return 1;
    if (has_break(n->lhs, target) || has_break(n->rhs, target) || has_break(n->then, target) ||
        has_break(n->els, target) || has_break(n->init, target) || has_break(n->inc, target))
        return 1;
    if (n->kind == ND_BLOCK || n->kind == ND_STMT_EXPR) {
        Node *s;
        for (s = n->body; s; s = s->next)
            if (has_break(s, target))
                return 1;
    }
    return 0;
}

/* A function written in `asm { }` leaves its value in R0 itself (the stock headers and the C library do this). */
static int has_asm(Node *n)
{
    Node *s;
    if (!n)
        return 0;
    if (n->kind == ND_ASM)
        return 1;
    if (has_asm(n->lhs) || has_asm(n->rhs) || has_asm(n->then) || has_asm(n->els) || has_asm(n->init) ||
        has_asm(n->inc) || has_asm(n->cond))
        return 1;
    if (n->kind == ND_BLOCK || n->kind == ND_STMT_EXPR)
        for (s = n->body; s; s = s->next)
            if (has_asm(s))
                return 1;
    return 0;
}

static int always_true(Node *c)
{
    return c && c->kind == ND_NUM && c->val != 0;
}

/* Can execution run off the end of statement n?  (Errs towards "no": a false answer only silences the warning.) */
static int falls_through(Node *n)
{
    if (!n)
        return 1;
    switch (n->kind) {
    case ND_RETURN:
    case ND_GOTO:
        return 0;
    case ND_BLOCK: {
        Node *s, *last = NULL;
        for (s = n->body; s; s = s->next)
            last = s;
        return falls_through(last);
    }
    case ND_IF:
        if (!n->els)
            return 1;
        return falls_through(n->then) || falls_through(n->els);
    case ND_FOR:
        if (!n->cond || always_true(n->cond))
            return has_break(n->then, n);
        return 1;
    case ND_DO:
        if (always_true(n->cond))
            return has_break(n->then, n);
        return 1;
    case ND_SWITCH:
        if (n->default_case && !has_break(n->then, n))
            return falls_through(n->then);
        return 1;
    case ND_CASE:
    case ND_LABEL:
        return falls_through(n->lhs);
    case ND_EXPR_STMT:
        if (n->lhs && n->lhs->kind == ND_FUNCALL && n->lhs->lhs && n->lhs->lhs->kind == ND_VAR &&
            n->lhs->lhs->var && n->lhs->lhs->var->is_noreturn)
            return 0;
        return 1;
    default:
        return 1;
    }
}

/* Called when a function definition has been parsed. */
void lint_function(Obj *fn)
{
    Obj *v;
    if (!fn->body)
        return;
    walk(fn->body);
    for (v = fn->locals; v; v = v->next) {
        if (!v->tok || !v->name[0] || !v->is_local || v->is_param || !strncmp(v->name, "__", 2))
            continue;
        if (lint_local(v)) {
            if (v->lint_state == 2 && !v->lint_addr)
                warn_kind(v->lint_tok, "uninitialized", "'%s' is used uninitialized", v->name);
            if (v->lint_reads == 0 && !v->lint_addr)
                warn_kind(v->tok, "unused-variable", v->lint_writes ? "variable '%s' is set but never used"
                                                                    : "unused variable '%s'", v->name);
        } else if (!v->used && v->ty->kind != TY_VOID) {
            warn_kind(v->tok, "unused-variable", "unused variable '%s'", v->name);
        }
    }
    if (fn->ty && fn->ty->return_ty && fn->ty->return_ty->kind != TY_VOID && !fn->is_noreturn && !fn->is_naked &&
        strcmp(fn->name, opt_entry) && !has_asm(fn->body) && falls_through(fn->body))
        warn_kind(fn->tok, "missing-return", "control reaches the end of non-void function '%s'", fn->name);
}

/* Called once the whole translation unit is parsed: static functions nothing refers to. */
void lint_unit(Obj *globals)
{
    Obj *o;
    for (o = globals; o; o = o->next)
        if (o->is_function && o->is_static && o->body && !o->used && !o->is_used && !o->is_header && o->tok && strncmp(o->name, "__v32_", 6))
            warn_kind(o->tok, "unused-function", "static function '%s' is defined but not used", o->name);
}
