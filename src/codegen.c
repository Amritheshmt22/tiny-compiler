/* x86-64 code generation (AT&T syntax).
 *
 * The strategy is a stack machine: every expression leaves its value in %rax,
 * and a binary operator pushes the left value, computes the right one, then
 * pops the left back and combines. That is not the fastest code a compiler can
 * emit, but it is easy to read and easy to prove correct, which is what this
 * project is for.
 *
 * Stack alignment is tracked in cg->depth. The System V ABI wants %rsp to be a
 * multiple of 16 at the moment of a `call`, and glibc's printf really does
 * crash without it, so every call site pads to alignment.
 */
#include "tinyc.h"

#define MAX_REG_ARGS 6

static const char *ARG_REGS[MAX_REG_ARGS] = { "%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9" };

typedef struct {
    char *name;
    int offset;      /* from %rbp, always negative */
} Local;

/* Every call is checked against the definition before any asm is emitted.
 * Without this, a call with the wrong number of arguments compiles and then
 * silently reads whatever happens to be in a register, and a call to a name
 * that does not exist only fails later, in the linker. */
typedef struct {
    const char *name;
    int nparams;
    int line;
} FnSig;

typedef struct {
    Function *fn;
    FILE *out;
    Local *locals;
    int nlocals;
    int label;       /* label counter */
    int depth;       /* bytes pushed below the frame base */
} CG;

static void emit(CG *cg, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(cg->out, fmt, ap);
    va_end(ap);
}

static void push_rax(CG *cg) {
    emit(cg, "  pushq %%rax\n");
    cg->depth += 8;
}

static void pop_reg(CG *cg, const char *reg) {
    emit(cg, "  popq %s\n", reg);
    cg->depth -= 8;
}

/* ------------------------------------------------------------------ */
/* locals                                                             */
/* ------------------------------------------------------------------ */

static int add_local(CG *cg, const char *name) {
    for (int i = 0; i < cg->nlocals; i++)
        if (!strcmp(cg->locals[i].name, name)) return i;
    cg->locals = realloc(cg->locals, sizeof(Local) * (cg->nlocals + 1));
    if (!cg->locals) { fprintf(stderr, "out of memory\n"); exit(1); }
    cg->locals[cg->nlocals].name = strdup(name);
    cg->locals[cg->nlocals].offset = -8 * (cg->nlocals + 1);
    return cg->nlocals++;
}

/* Walk the function body once and give every variable a stack slot. Doing this
 * before emitting means a variable used before its first assignment in the
 * source still gets the same slot everywhere, and the frame size is known up
 * front instead of being patched afterwards. */
static void collect_locals(CG *cg, Node *n) {
    for (; n; n = n->next) {
        switch (n->kind) {
        case ND_ASSIGN:
        case ND_DECL:
            add_local(cg, n->name);
            collect_locals(cg, n->lhs);
            break;
        case ND_BINOP:
            collect_locals(cg, n->lhs);
            collect_locals(cg, n->rhs);
            break;
        case ND_UNARY:
        case ND_RETURN:
        case ND_PRINT:
        case ND_EXPRSTMT:
            collect_locals(cg, n->lhs);
            break;
        case ND_CALL:
            for (int i = 0; i < n->nargs; i++) collect_locals(cg, n->args[i]);
            break;
        case ND_IF:
            collect_locals(cg, n->lhs);
            collect_locals(cg, n->body);
            collect_locals(cg, n->els);
            break;
        case ND_WHILE:
            collect_locals(cg, n->lhs);
            collect_locals(cg, n->body);
            break;
        case ND_BLOCK:
            collect_locals(cg, n->body);
            break;
        case ND_NUM:
        case ND_VAR:
            break;
        }
    }
}

static Local *find_local(CG *cg, const char *name) {
    for (int i = 0; i < cg->nlocals; i++)
        if (!strcmp(cg->locals[i].name, name)) return &cg->locals[i];
    return NULL;
}

static int local_offset(CG *cg, const char *name, int line) {
    Local *l = find_local(cg, name);
    if (!l) fatal_at(line, "variable '%s' is used before it is assigned", name);
    return l->offset;
}

/* ------------------------------------------------------------------ */
/* expressions                                                        */
/* ------------------------------------------------------------------ */

static FnSig *g_fns;
static int g_nfns;

static FnSig *find_fn(const char *name) {
    for (int i = 0; i < g_nfns; i++)
        if (!strcmp(g_fns[i].name, name)) return &g_fns[i];
    return NULL;
}

static void gen_expr(CG *cg, Node *n);

/* Emit a call with %rsp aligned. The arguments are already on the stack, the
 * first one deepest. Registers are loaded before %rsp is adjusted. */
static void emit_call(CG *cg, const char *target, int nargs, int line) {
    if (nargs > MAX_REG_ARGS)
        fatal_at(line, "a call can pass at most %d arguments", MAX_REG_ARGS);

    for (int i = 0; i < nargs; i++)
        emit(cg, "  movq %d(%%rsp), %s\n", 8 * (nargs - 1 - i), ARG_REGS[i]);

    if (nargs) {
        emit(cg, "  addq $%d, %%rsp\n", 8 * nargs);
        cg->depth -= 8 * nargs;
    }

    int pad = (cg->depth % 16) ? 8 : 0;
    if (pad) { emit(cg, "  subq $8, %%rsp\n"); cg->depth += 8; }
    emit(cg, "  call %s\n", target);
    if (pad) { emit(cg, "  addq $8, %%rsp\n"); cg->depth -= 8; }
}

static void gen_compare(CG *cg, TokenKind op) {
    const char *set = "sete";
    switch (op) {
    case TK_EQ: set = "sete"; break;
    case TK_NE: set = "setne"; break;
    case TK_LT: set = "setl"; break;
    case TK_LE: set = "setle"; break;
    case TK_GT: set = "setg"; break;
    case TK_GE: set = "setge"; break;
    default: break;
    }
    emit(cg, "  cmpq %%rcx, %%rax\n");
    emit(cg, "  %s %%al\n", set);
    emit(cg, "  movzbq %%al, %%rax\n");
}

static void gen_expr(CG *cg, Node *n) {
    switch (n->kind) {
    case ND_NUM:
        emit(cg, "  movq $%ld, %%rax\n", n->num);
        return;

    case ND_VAR:
        emit(cg, "  movq %d(%%rbp), %%rax\n", local_offset(cg, n->name, n->line));
        return;

    case ND_ASSIGN:
        gen_expr(cg, n->lhs);
        emit(cg, "  movq %%rax, %d(%%rbp)\n", local_offset(cg, n->name, n->line));
        return;

    case ND_UNARY:
        gen_expr(cg, n->lhs);
        if (n->op == TK_MINUS) {
            emit(cg, "  negq %%rax\n");
        } else {                       /* ! */
            emit(cg, "  cmpq $0, %%rax\n");
            emit(cg, "  sete %%al\n");
            emit(cg, "  movzbq %%al, %%rax\n");
        }
        return;

    case ND_BINOP:
        gen_expr(cg, n->lhs);
        push_rax(cg);
        gen_expr(cg, n->rhs);
        emit(cg, "  movq %%rax, %%rcx\n");
        pop_reg(cg, "%rax");
        switch (n->op) {
        case TK_PLUS:  emit(cg, "  addq %%rcx, %%rax\n"); return;
        case TK_MINUS: emit(cg, "  subq %%rcx, %%rax\n"); return;
        case TK_STAR:  emit(cg, "  imulq %%rcx, %%rax\n"); return;
        case TK_SLASH:
        case TK_PERCENT:
            /* idiv divides the 128-bit pair %rdx:%rax, so sign-extend first.
             * A zero divisor raises SIGFPE at run time, exactly like C. */
            emit(cg, "  cqto\n");
            emit(cg, "  idivq %%rcx\n");
            if (n->op == TK_PERCENT) emit(cg, "  movq %%rdx, %%rax\n");
            return;
        case TK_EQ: case TK_NE: case TK_LT: case TK_LE: case TK_GT: case TK_GE:
            gen_compare(cg, n->op);
            return;
        default:
            fatal_at(n->line, "internal: unknown binary operator %s", token_name(n->op));
        }
        return;

    case ND_CALL: {
        FnSig *sig = find_fn(n->name);
        if (!sig) fatal_at(n->line, "call to undefined function '%s'", n->name);
        if (sig->nparams != n->nargs)
            fatal_at(n->line, "function '%s' takes %d argument%s but %d %s given",
                     n->name, sig->nparams, sig->nparams == 1 ? "" : "s",
                     n->nargs, n->nargs == 1 ? "was" : "were");
        for (int i = 0; i < n->nargs; i++) {
            gen_expr(cg, n->args[i]);
            push_rax(cg);
        }
        emit_call(cg, n->name, n->nargs, n->line);
        return;
    }

    default:
        fatal_at(n->line, "internal: not an expression");
    }
}

/* ------------------------------------------------------------------ */
/* statements                                                         */
/* ------------------------------------------------------------------ */

static void gen_stmt(CG *cg, Node *n) {
    for (; n; n = n->next) {
        switch (n->kind) {
        case ND_RETURN:
            gen_expr(cg, n->lhs);
            emit(cg, "  leave\n");
            emit(cg, "  ret\n");
            break;

        case ND_PRINT:
            gen_expr(cg, n->lhs);
            emit(cg, "  movq %%rax, %%rsi\n");
            emit(cg, "  leaq .Lfmt(%%rip), %%rdi\n");
            emit(cg, "  xorl %%eax, %%eax\n");
            emit_call(cg, "printf@PLT", 0, n->line);
            break;

        case ND_ASSIGN:
            gen_expr(cg, n->lhs);
            emit(cg, "  movq %%rax, %d(%%rbp)\n", local_offset(cg, n->name, n->line));
            break;

        case ND_DECL:
            /* An uninitialised declaration is zeroed, so a program cannot read
             * whatever the previous call left on the stack. */
            if (n->lhs) {
                gen_expr(cg, n->lhs);
                emit(cg, "  movq %%rax, %d(%%rbp)\n", local_offset(cg, n->name, n->line));
            } else {
                emit(cg, "  movq $0, %d(%%rbp)\n", local_offset(cg, n->name, n->line));
            }
            break;

        case ND_EXPRSTMT:
            gen_expr(cg, n->lhs);
            break;

        case ND_IF: {
            int id = cg->label++;
            gen_expr(cg, n->lhs);
            emit(cg, "  cmpq $0, %%rax\n");
            emit(cg, "  je .Lelse%d\n", id);
            gen_stmt(cg, n->body);
            emit(cg, "  jmp .Lend%d\n", id);
            emit(cg, ".Lelse%d:\n", id);
            gen_stmt(cg, n->els);
            emit(cg, ".Lend%d:\n", id);
            break;
        }

        case ND_WHILE: {
            int id = cg->label++;
            emit(cg, ".Lbegin%d:\n", id);
            gen_expr(cg, n->lhs);
            emit(cg, "  cmpq $0, %%rax\n");
            emit(cg, "  je .Lend%d\n", id);
            gen_stmt(cg, n->body);
            emit(cg, "  jmp .Lbegin%d\n", id);
            emit(cg, ".Lend%d:\n", id);
            break;
        }

        case ND_BLOCK:
            gen_stmt(cg, n->body);
            break;

        default:
            fatal_at(n->line, "internal: not a statement");
        }
    }
}

/* ------------------------------------------------------------------ */
/* functions                                                          */
/* ------------------------------------------------------------------ */

static void gen_function(CG *cg, Function *fn) {
    cg->fn = fn;
    cg->nlocals = 0;
    cg->locals = NULL;
    cg->depth = 0;

    if (fn->nparams > MAX_REG_ARGS)
        fatal_at(fn->line, "a function can take at most %d parameters", MAX_REG_ARGS);

    for (int i = 0; i < fn->nparams; i++) add_local(cg, fn->params[i]);
    collect_locals(cg, fn->body);

    int frame = 8 * cg->nlocals;
    frame = (frame + 15) / 16 * 16;      /* keep %rsp 16-byte aligned */

    emit(cg, "\n.text\n");
    emit(cg, ".globl %s\n", fn->name);
    emit(cg, ".type %s, @function\n", fn->name);
    emit(cg, "%s:\n", fn->name);
    emit(cg, "  pushq %%rbp\n");
    emit(cg, "  movq %%rsp, %%rbp\n");
    if (frame) emit(cg, "  subq $%d, %%rsp\n", frame);

    /* Parameters arrive in registers and live in the frame from here on. */
    for (int i = 0; i < fn->nparams; i++) {
        Local *l = find_local(cg, fn->params[i]);
        emit(cg, "  movq %s, %d(%%rbp)\n", ARG_REGS[i], l->offset);
    }

    gen_stmt(cg, fn->body);

    /* Falling off the end returns 0, like C's main. */
    emit(cg, "  movl $0, %%eax\n");
    emit(cg, "  leave\n");
    emit(cg, "  ret\n");
    emit(cg, ".size %s, .-%s\n", fn->name, fn->name);

    free(cg->locals);
    cg->locals = NULL;
}

void codegen(Program *p, FILE *out) {
    CG cg = { 0 };
    cg.out = out;

    /* Collect signatures first, so a function may be called before the
     * function that defines it appears in the file. */
    /* g_nfns counts only the entries actually filled in. Sizing it to the
     * final count up front made the duplicate check strcmp against the NULL
     * names of the slots not yet written, which crashed the compiler on every
     * program. */
    g_fns = calloc((size_t)p->nfns, sizeof(FnSig));
    if (!g_fns) { fprintf(stderr, "out of memory\n"); exit(1); }
    g_nfns = 0;
    for (int i = 0; i < p->nfns; i++) {
        Function *fn = p->fns[i];
        if (find_fn(fn->name))
            fatal_at(fn->line, "function '%s' is defined more than once", fn->name);
        g_fns[g_nfns].name = fn->name;
        g_fns[g_nfns].nparams = fn->nparams;
        g_fns[g_nfns].line = fn->line;
        g_nfns++;
    }

    for (int i = 0; i < p->nfns; i++) gen_function(&cg, p->fns[i]);

    emit(&cg, "\n.section .rodata\n");
    emit(&cg, ".Lfmt:\n");
    emit(&cg, "  .string \"%%ld\\n\"\n");
    emit(&cg, "\n.section .note.GNU-stack,\"\",@progbits\n");
}
