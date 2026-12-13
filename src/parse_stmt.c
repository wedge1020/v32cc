/* parse_stmt.c -- statements, including the Vircon `asm { "..." }` block. */
#include "parse.h"


static Node *cur_switch;       /* innermost switch (case labels attach here) */
static Node *cur_brk;          /* target of `break` */
static Node *cur_cont;         /* target of `continue` */

static Node *new_expr_stmt(Node *e, Token *tok)
{
    Node *n = new_node(ND_EXPR_STMT, tok);
    n->lhs = e;
    return n;
}

/* "  mov R3 ,  " -> "R3": the destination of a mov whose source is a {&local} */
static int mov_dest_reg(const char *t, char *reg)
{
    int n = 0;
    while (*t == ' ' || *t == '\t') t++;
    if ((t[0] | 32) != 'm' || (t[1] | 32) != 'o' || (t[2] | 32) != 'v')
        return 0;
    t += 3;
    if (*t != ' ' && *t != '\t')
        return 0;
    while (*t == ' ' || *t == '\t') t++;
    if (*t != 'R' && *t != 'r')
        return 0;
    reg[n++] = 'R';
    t++;
    while (*t >= '0' && *t <= '9' && n < 3)
        reg[n++] = *t++;
    reg[n] = 0;
    if (n == 1)
        return 0;
    while (*t == ' ' || *t == '\t') t++;
    if (*t++ != ',')
        return 0;
    while (*t == ' ' || *t == '\t') t++;
    return *t == 0;
}

static int blank(const char *t)
{
    while (*t == ' ' || *t == '\t') t++;
    return *t == 0;
}

static int asm_tmp_counter;

static Node *asm_block(Token **rest, Token *tok)
{
    Node *n = new_node(ND_ASM, tok);
    Node pre_head, *pre = &pre_head;    /* statements that run before the block: the hidden copies for {*p} */
    int paren = 0;
    memset(&pre_head, 0, sizeof pre_head);
    tok = tok->next;                   /* consume asm */
    if (tok_equal(tok, "volatile") || tok_equal(tok, "__volatile__"))
        tok = tok->next;
    if (tok_equal(tok, "(")) {
        paren = 1;
        tok = tok->next;
    } else {
        tok = tok_skip(tok, "{");
    }
    if (current_fn)
        current_fn->has_asm = 1;
    for (;;) {
        AsmLine *ln;
        char *text;
        Buf b;
        int i;
        char *close;
        if (tok->kind == TK_EOF) {
            error_tok(tok, "assembly block is not closed (unexpected end of file)");
            break;
        }
        if (!paren && tok_equal(tok, "}")) {
            tok = tok->next;
            break;
        }
        if (paren && tok_equal(tok, ")")) {
            tok = tok_skip(tok->next, ";");
            break;
        }
        if (tok->kind != TK_STR) {
            error_tok(tok, "assembly blocks can only contain text strings");
            tok = tok->next;
            continue;
        }
        memset(&b, 0, sizeof b);
        for (i = 0; i < tok->slen; i++)
            buf_putc(&b, tok->sdata[i]);
        text = buf_take(&b);
        ln = xalloc(sizeof(AsmLine));
        {
            char *p = text;
            for (;;) {
                AsmSeg *sg = xalloc(sizeof(AsmSeg));
                char *open = strchr(p, '{');
                if (!open) {
                    sg->text = xstrdup(p);
                    vec_push(&ln->segs, sg);
                    break;
                }
                sg->text = xstrndup(p, (int)(open - p));
                vec_push(&ln->segs, sg);
                close = strchr(open, '}');
                if (!close) {
                    error_tok(tok, "brace in assembly string is not closed");
                    break;
                }
                {
                    char *name = xstrndup(open + 1, (int)(close - open - 1));
                    AsmSeg *rs = xalloc(sizeof(AsmSeg));
                    VarScope *vs;
                    while (*name == ' ')
                        name++;
                    if (*name == '&') {
                        rs->want_addr = 1;
                        name++;
                        while (*name == ' ')
                            name++;
                    }
                    if (*name == '*') {
                        /* {*p}: the word p points to, copied into a hidden local before the block */
                        VarScope *pv;
                        name++;
                        while (*name == ' ')
                            name++;
                        pv = find_var_name(name);
                        if (!pv || !pv->var) {
                            error_tok(tok, "unknown symbol '%s' in assembly braces", name);
                        } else if (!pv->var->ty->base || pv->var->ty->kind == TY_ARRAY || type_words(pv->var->ty->base) != 1) {
                            error_tok(tok, "'%s' in {*%s} must be a pointer to a one-word type", name, name);
                        } else {
                            Obj *tmp = new_lvar(xformat("__asm_d%d", asm_tmp_counter++), pv->var->ty->base);
                            Node *d = new_unary(ND_DEREF, new_var_node(pv->var, tok), tok);
                            d->ty = pv->var->ty->base;
                            pre = pre->next = new_unary(ND_EXPR_STMT, new_assign(new_var_node(tmp, tok), d, tok), tok);
                            pv->var->used = 1;
                            rs->var = tmp;
                        }
                        vec_push(&ln->segs, rs);
                        p = close + 1;
                        continue;
                    }
                    vs = find_var_name(name);
                    if (vs && vs->var)
                        vs->var->used = 1;
                    if (!vs || !vs->var) {
                        error_tok(tok, "unknown symbol '%s' in assembly braces", name);
                    } else if (rs->want_addr) {
                        Obj *v = vs->var;
                        if (v->is_local) {
                            /* a stack slot has no label: "mov Rn, {&x}" becomes "lea Rn, [BP+off]" */
                            AsmSeg *prev = ln->segs.len ? ln->segs.data[ln->segs.len - 1] : NULL;
                            char reg[8];
                            if (!prev || prev->var || !prev->text || !mov_dest_reg(prev->text, reg) || !blank(close + 1)) {
                                error_tok(tok, "the address of local '%s' can only be loaded with a line of the form "
                                          "\"mov Rn, {&%s}\"", name, name);
                            } else {
                                rs->var = v;
                                rs->text = xstrdup(reg);
                            }
                        } else {
                            rs->var = v;
                            note_ref(v);
                        }
                    } else if (vs->var->is_function) {
                        error_tok(tok, "braces in assembly only accept variables ('%s'); use {&%s} for the address", name, name);
                    } else {
                        Obj *v = vs->var;
                        if (type_words(v->ty) != 1)
                            error_tok(tok, "variable in braces must be of size 1");
                        rs->var = v;
                        if (!v->is_local)
                            note_ref(v);
                    }
                    vec_push(&ln->segs, rs);
                }
                p = close + 1;
            }
        }
        vec_push(&n->asm_parts, ln);
        tok = tok->next;
    }
    *rest = tok;
    if (pre_head.next) {
        Node *blk = new_node(ND_BLOCK, n->tok);
        pre->next = n;
        blk->body = pre_head.next;
        return blk;
    }
    return n;
}

/* the statement after a label; a label may be the last thing in a block */
static Node *labeled_body(Token **rest, Token *tok)
{
    if (tok_equal(tok, "}")) {
        *rest = tok;
        return new_node(ND_BLOCK, tok);
    }
    {
        Token *after = tok;
        if (tok_equal(tok, "[") && tok_equal(tok->next, "["))
            skip_attributes(&after, tok);
        if (!is_typename(after) || tok_equal(after, "[") || tok_equal(after->next, ":"))
            return stmt(rest, tok);
    }
    {
        /* C23: a label may come directly before a declaration */
        VarAttr attr;
        Type *basety;
        memset(&attr, 0, sizeof attr);
        basety = declspec(&tok, tok, &attr);
        if (tok_equal(tok, ";")) {
            *rest = tok->next;
            return new_node(ND_BLOCK, tok);
        }
        return declaration(rest, tok, basety, &attr);
    }
    return stmt(rest, tok);
}

static Node *loop_node(NodeKind kind, Token *tok)
{
    Node *n = new_node(kind, tok);
    n->id = next_label_id++;
    if ((kind == ND_FOR || kind == ND_DO) && tok->ival) {   /* #pragma unroll / hot / cold: kept in begin/end_ (unused by loops) */
        n->begin = LOOP_HINT_UNROLL(tok->ival);
        n->end_ = LOOP_HINT_HEAT(tok->ival);
    }
    return n;
}

static Node *stmt_impl(Token **rest, Token *tok);
static int stmt_nesting;
static int block_item;      /* the statement being parsed is an item of a compound statement (see `case` below) */

/* nested statements and blocks: a limit instead of a stack overflow */
Node *stmt(Token **rest, Token *tok)
{
    Node *n;
    if (++stmt_nesting > 8000)          /* (8000 nested blocks took the pre-audit compiler) */
        fatal_tok(tok, "statements nested too deeply (limit 8000)");
    n = stmt_impl(rest, tok);
    stmt_nesting--;
    return n;
}

static Node *stmt_impl(Token **rest, Token *tok)
{
    Token *start;
    Node *n;
    int flat = block_item;
    block_item = 0;

    if (tok_equal(tok, "[") && tok_equal(tok->next, "["))
        skip_attributes(&tok, tok);         /* C23 [[attributes]] on a statement: [[fallthrough]]; */
    start = tok;

    if (tok_equal(tok, "return")) {
        Type *rt;
        n = new_node(ND_RETURN, tok);
        rt = current_fn ? current_fn->ty->return_ty : ty_void;
        n->ty = rt;
        if (tok_consume(&tok, tok->next, ";")) {
            if (rt->kind != TY_VOID)
                warn_kind(start, "return-type", "non-void function should return a value");
            *rest = tok;
            return n;
        }
        {
            Node *e = expr(&tok, tok);
            tok = tok_skip(tok, ";");
            if (rt->kind == TY_VOID) {
                if (e->ty && e->ty->kind != TY_VOID)
                    warn_kind(start, "return-type", "void function should not return a value");
            } else if (is_aggregate(rt)) {
                if (!e->ty || !is_aggregate(e->ty) || !is_compatible(e->ty, rt))
                    error_tok(start, "returning %s from a function returning %s",
                              e->ty ? type_name(e->ty) : "?", type_name(rt));
            } else {
                if (e->ty && (is_aggregate(e->ty) || e->ty->kind == TY_VOID))
                    error_tok(start, "returning %s from a function returning %s", type_name(e->ty), type_name(rt));
                else {
                    check_int_conversion(e, rt, start, "return");
                    e = new_cast(e, rt);
                }
            }
            n->lhs = e;
        }
        *rest = tok;
        return n;
    }

    if (tok_equal(tok, "if")) {
        n = loop_node(ND_IF, tok);
        tok = tok_skip(tok->next, "(");
        n->cond = to_bool(expr(&tok, tok));
        tok = tok_skip(tok, ")");
        n->then = stmt(&tok, tok);
        if (tok_equal(tok, "else"))
            n->els = stmt(&tok, tok->next);
        *rest = tok;
        return n;
    }

    if (tok_equal(tok, "switch")) {
        Node *sv_sw = cur_switch, *sv_brk = cur_brk;
        n = loop_node(ND_SWITCH, tok);
        tok = tok_skip(tok->next, "(");
        n->cond = expr(&tok, tok);
        if (n->cond->ty && !is_integer(n->cond->ty))
            error_tok(start, "switch quantity is not an integer");
        else if (is_wide(n->cond->ty))
            error_tok(start, "switch on a 64-bit long long is not supported: cast it to int or compare it with if / else");
        else
            n->cond = new_cast(n->cond, n->cond->ty && n->cond->ty->is_unsigned ? ty_uint : ty_int);
        tok = tok_skip(tok, ")");
        cur_switch = cur_brk = n;
        n->then = stmt(&tok, tok);
        cur_switch = sv_sw;
        cur_brk = sv_brk;
        *rest = tok;
        return n;
    }

    if (tok_equal(tok, "case")) {
        Node *c;
        if (!cur_switch) {
            error_tok(tok, "'case' outside of a switch");
        }
        n = new_node(ND_CASE, tok);
        n->id = next_label_id++;
        n->begin = const_expr(&tok, tok->next);
        if (tok_equal(tok, "...")) {
            n->end_ = const_expr(&tok, tok->next);
            if (n->end_ < n->begin)
                error_tok(tok, "empty case range");
        } else {
            n->end_ = n->begin;
        }
        tok = tok_skip(tok, ":");
        if (flat && (tok_equal(tok, "case") || tok_equal(tok, "default"))) {
            /* `case 1: case 2: ...` in a block: this label marks an empty statement and the next label is the block's
             * next item, so a long run of labels (generated code) does not nest one level per label */
            n->lhs = new_node(ND_BLOCK, tok);
            *rest = tok;
        } else
            n->lhs = labeled_body(rest, tok);
        if (cur_switch) {
            for (c = cur_switch->case_next; c; c = c->case_next) {
                if (n->begin <= c->end_ && c->begin <= n->end_)
                    error_tok(start, "duplicate case value %lld", n->begin);
                if (!c->case_next)
                    break;
            }
            if (c)
                c->case_next = n;
            else
                cur_switch->case_next = n;
        }
        return n;
    }

    if (tok_equal(tok, "default")) {
        n = new_node(ND_CASE, tok);
        n->id = next_label_id++;
        if (!cur_switch) {
            error_tok(tok, "'default' outside of a switch");
        } else if (cur_switch->default_case) {
            error_tok(tok, "multiple default labels in one switch");
        } else {
            cur_switch->default_case = n;
        }
        n->is_post = 1;                /* marks the default case */
        tok = tok_skip(tok->next, ":");
        if (flat && (tok_equal(tok, "case") || tok_equal(tok, "default"))) {
            n->lhs = new_node(ND_BLOCK, tok);
            *rest = tok;
        } else
            n->lhs = labeled_body(rest, tok);
        return n;
    }

    if (tok_equal(tok, "for")) {
        Node *sv_brk = cur_brk, *sv_cont = cur_cont;
        int sv_off = frame_cursor_get();
        n = loop_node(ND_FOR, tok);
        tok = tok_skip(tok->next, "(");
        enter_scope();
        cur_brk = cur_cont = n;
        if (is_typename(tok)) {
            VarAttr attr;
            Type *basety;
            memset(&attr, 0, sizeof attr);
            basety = declspec(&tok, tok, &attr);
            n->init = declaration(&tok, tok, basety, &attr);
        } else if (tok_equal(tok, ";")) {
            tok = tok->next;
        } else {
            n->init = new_expr_stmt(expr(&tok, tok), tok);
            tok = tok_skip(tok, ";");
        }
        if (!tok_equal(tok, ";"))
            n->cond = to_bool(expr(&tok, tok));
        tok = tok_skip(tok, ";");
        if (!tok_equal(tok, ")"))
            n->inc = expr(&tok, tok);
        tok = tok_skip(tok, ")");
        n->then = stmt(rest, tok);
        leave_scope();
        frame_cursor_set(sv_off);
        cur_brk = sv_brk;
        cur_cont = sv_cont;
        return n;
    }

    if (tok_equal(tok, "while")) {
        Node *sv_brk = cur_brk, *sv_cont = cur_cont;
        n = loop_node(ND_FOR, tok);
        tok = tok_skip(tok->next, "(");
        n->cond = to_bool(expr(&tok, tok));
        tok = tok_skip(tok, ")");
        cur_brk = cur_cont = n;
        n->then = stmt(rest, tok);
        cur_brk = sv_brk;
        cur_cont = sv_cont;
        return n;
    }

    if (tok_equal(tok, "do")) {
        Node *sv_brk = cur_brk, *sv_cont = cur_cont;
        n = loop_node(ND_DO, tok);
        cur_brk = cur_cont = n;
        n->then = stmt(&tok, tok->next);
        cur_brk = sv_brk;
        cur_cont = sv_cont;
        tok = tok_skip(tok, "while");
        tok = tok_skip(tok, "(");
        n->cond = to_bool(expr(&tok, tok));
        tok = tok_skip(tok, ")");
        *rest = tok_skip(tok, ";");
        return n;
    }

    if (tok_equal(tok, "goto")) {
        n = new_node(ND_GOTO, tok);
        if (tok->next->kind != TK_IDENT) {
            error_tok(tok->next, "computed goto is not supported");
            while (!tok_equal(tok, ";") && tok->kind != TK_EOF)
                tok = tok->next;
            *rest = tok_consume(&tok, tok, ";") ? tok : tok;
            return n;
        }
        n->label = tok_str(tok->next);
        register_goto(n);
        *rest = tok_skip(tok->next->next, ";");
        return n;
    }

    if (tok_equal(tok, "break")) {
        n = new_node(ND_BREAK, tok);
        if (!cur_brk)
            error_tok(tok, "'break' outside of a loop or switch");
        n->target = cur_brk;
        *rest = tok_skip(tok->next, ";");
        return n;
    }

    if (tok_equal(tok, "continue")) {
        n = new_node(ND_CONTINUE, tok);
        if (!cur_cont)
            error_tok(tok, "'continue' outside of a loop");
        n->target = cur_cont;
        *rest = tok_skip(tok->next, ";");
        return n;
    }

    if (tok_equal(tok, "asm") || tok_equal(tok, "__asm__") || tok_equal(tok, "__asm")) {
        n = asm_block(&tok, tok);
        *rest = tok;
        return n;
    }

    if (tok->kind == TK_IDENT && tok_equal(tok->next, ":")) {
        n = new_node(ND_LABEL, tok);
        n->label = tok_str(tok);
        n->id = next_label_id++;
        n->unique_label = xformat("__user_label_%d", n->id);
        register_label(n);
        n->lhs = labeled_body(rest, tok->next->next);
        return n;
    }

    if (tok_equal(tok, "{"))
        return compound_stmt(rest, tok->next);

    if (tok_equal(tok, ";")) {
        n = new_node(ND_BLOCK, tok);
        *rest = tok->next;
        return n;
    }

    n = new_expr_stmt(expr(&tok, tok), tok);
    *rest = tok_skip(tok, ";");
    return n;
}

Node *compound_stmt(Token **rest, Token *tok)
{
    Node *n = new_node(ND_BLOCK, tok);
    Node head, *cur = &head;
    int sv_off = frame_cursor_get();
    memset(&head, 0, sizeof head);

    enter_scope();
    while (!tok_equal(tok, "}")) {
        if (tok->kind == TK_EOF) {
            error_tok(tok, "unterminated block (missing '}')");
            break;
        }
        if (tok_equal(tok, "_Static_assert") || (tok_equal(tok, "static_assert") && tok_equal(tok->next, "("))) {
            long long v;
            Token *s = tok;
            tok = tok_skip(tok->next, "(");
            v = const_expr(&tok, tok);
            while (!tok_equal(tok, ")") && tok->kind != TK_EOF)
                tok = tok->next;
            tok = tok_skip(tok, ")");
            tok = tok_skip(tok, ";");
            if (!v)
                error_tok(s, "static assertion failed");
            continue;
        }
        if (tok_equal(tok, "[") && tok_equal(tok->next, "[")) {
            Token *after;
            skip_attributes(&after, tok);
            if (!is_typename(after) || tok_equal(after->next, ":")) {
                tok = after;            /* attributes of a statement or label: the statement follows */
                if (tok_equal(tok, "}"))
                    continue;
                if (!(is_typename(tok) && !tok_equal(tok->next, ":"))) {
                    block_item = 1;
            cur = cur->next = stmt(&tok, tok);
                    continue;
                }
            }
        }
        if (is_typename(tok) && !tok_equal(tok->next, ":")) {
            VarAttr attr;
            Type *basety;
            memset(&attr, 0, sizeof attr);
            basety = declspec(&tok, tok, &attr);
            if (tok_equal(tok, ";")) {
                tok = tok->next;
                continue;
            }
            cur = cur->next = declaration(&tok, tok, basety, &attr);
        } else {
            block_item = 1;
            cur = cur->next = stmt(&tok, tok);
        }
    }
    leave_scope();
    frame_cursor_set(sv_off);
    n->body = head.next;
    n->end_ = tok->kind == TK_EOF ? 0 : tok->line;     /* the line of the '}': also what tells a compound statement from a declaration's block (-g) */
    *rest = tok->kind == TK_EOF ? tok : tok->next;
    return n;
}
