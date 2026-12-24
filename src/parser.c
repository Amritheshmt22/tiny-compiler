/* Recursive-descent parser: tokens in, AST out.
 *
 * The grammar is deliberately small and the precedence ladder is one function
 * per level, so reading the parser tells you the grammar:
 *
 *   program := function+
 *   function := 'int' IDENT '(' params? ')' block
 *   block    := '{' stmt* '}'
 *   stmt     := 'return' expr ';' | 'if' '(' expr ')' stmt ('else' stmt)?
 *             | 'while' '(' expr ')' stmt | 'print' '(' expr ')' ';'
 *             | IDENT '=' expr ';' | expr ';' | block
 *   expr     := equality | relational | additive | multiplicative | unary | primary
 */
#include "tinyc.h"

typedef struct {
    Token *toks;
    int pos;
    int count;
} Parser;

static Token *cur(Parser *p) { return &p->toks[p->pos]; }
static Token *ahead(Parser *p, int n) {
    int i = p->pos + n;
    if (i >= p->count) i = p->count - 1;   /* always lands on TK_EOF */
    return &p->toks[i];
}
static void advance(Parser *p) { if (p->pos < p->count - 1) p->pos++; }

static int accept(Parser *p, TokenKind k) {
    if (cur(p)->kind == k) { advance(p); return 1; }
    return 0;
}

static Token *expect(Parser *p, TokenKind k, const char *what) {
    if (cur(p)->kind != k) {
        fatal_at(cur(p)->line, "expected %s but found %s", what, token_name(cur(p)->kind));
    }
    Token *t = cur(p);
    advance(p);
    return t;
}

static Node *new_node(NodeKind kind, int line) {
    Node *n = calloc(1, sizeof(Node));
    if (!n) { fprintf(stderr, "out of memory\n"); exit(1); }
    n->kind = kind;
    n->line = line;
    return n;
}

static Node *parse_expr(Parser *p);
static Node *parse_stmt(Parser *p);
static Node *parse_block(Parser *p);

/* primary := INT | IDENT | IDENT '(' args ')' | '(' expr ')' */
static Node *parse_primary(Parser *p) {
    Token *t = cur(p);
    if (accept(p, TK_LP)) {
        Node *n = parse_expr(p);
        expect(p, TK_RP, "')'");
        return n;
    }
    if (t->kind == TK_NUM) {
        advance(p);
        Node *n = new_node(ND_NUM, t->line);
        n->num = t->num;
        return n;
    }
    if (t->kind == TK_IDENT) {
        advance(p);
        if (accept(p, TK_LP)) {
            Node *n = new_node(ND_CALL, t->line);
            n->name = t->text;
            int cap = 0;
            if (!accept(p, TK_RP)) {
                do {
                    if (n->nargs == cap) {
                        cap = cap ? cap * 2 : 4;
                        n->args = realloc(n->args, sizeof(Node *) * cap);
                        if (!n->args) { fprintf(stderr, "out of memory\n"); exit(1); }
                    }
                    n->args[n->nargs++] = parse_expr(p);
                } while (accept(p, TK_COMMA));
                expect(p, TK_RP, "')' after call arguments");
            }
            return n;
        }
        Node *n = new_node(ND_VAR, t->line);
        n->name = t->text;
        return n;
    }
    fatal_at(t->line, "expected an expression but found %s", token_name(t->kind));
    return NULL;
}

static Node *parse_unary(Parser *p) {
    Token *t = cur(p);
    if (t->kind == TK_MINUS || t->kind == TK_BANG) {
        advance(p);
        Node *n = new_node(ND_UNARY, t->line);
        n->op = t->kind;
        n->lhs = parse_unary(p);
        return n;
    }
    return parse_primary(p);
}

/* One function per precedence level keeps the ladder visible. */
static Node *parse_multiplicative(Parser *p) {
    Node *lhs = parse_unary(p);
    for (;;) {
        TokenKind k = cur(p)->kind;
        if (k != TK_STAR && k != TK_SLASH && k != TK_PERCENT) return lhs;
        int line = cur(p)->line;
        advance(p);
        Node *n = new_node(ND_BINOP, line);
        n->op = k;
        n->lhs = lhs;
        n->rhs = parse_unary(p);
        lhs = n;
    }
}

static Node *parse_additive(Parser *p) {
    Node *lhs = parse_multiplicative(p);
    for (;;) {
        TokenKind k = cur(p)->kind;
        if (k != TK_PLUS && k != TK_MINUS) return lhs;
        int line = cur(p)->line;
        advance(p);
        Node *n = new_node(ND_BINOP, line);
        n->op = k;
        n->lhs = lhs;
        n->rhs = parse_multiplicative(p);
        lhs = n;
    }
}

static Node *parse_relational(Parser *p) {
    Node *lhs = parse_additive(p);
    for (;;) {
        TokenKind k = cur(p)->kind;
        if (k != TK_LT && k != TK_LE && k != TK_GT && k != TK_GE) return lhs;
        int line = cur(p)->line;
        advance(p);
        Node *n = new_node(ND_BINOP, line);
        n->op = k;
        n->lhs = lhs;
        n->rhs = parse_additive(p);
        lhs = n;
    }
}

static Node *parse_equality(Parser *p) {
    Node *lhs = parse_relational(p);
    for (;;) {
        TokenKind k = cur(p)->kind;
        if (k != TK_EQ && k != TK_NE) return lhs;
        int line = cur(p)->line;
        advance(p);
        Node *n = new_node(ND_BINOP, line);
        n->op = k;
        n->lhs = lhs;
        n->rhs = parse_relational(p);
        lhs = n;
    }
}

static Node *parse_expr(Parser *p) { return parse_equality(p); }

static Node *parse_stmt(Parser *p) {
    Token *t = cur(p);

    if (t->kind == TK_LB) return parse_block(p);

    if (t->kind == TK_RETURN) {
        advance(p);
        Node *n = new_node(ND_RETURN, t->line);
        n->lhs = parse_expr(p);
        expect(p, TK_SEMI, "';' after return value");
        return n;
    }

    if (t->kind == TK_PRINT) {
        advance(p);
        expect(p, TK_LP, "'(' after print");
        Node *n = new_node(ND_PRINT, t->line);
        n->lhs = parse_expr(p);
        expect(p, TK_RP, "')' after print value");
        expect(p, TK_SEMI, "';' after print");
        return n;
    }

    if (t->kind == TK_IF) {
        advance(p);
        expect(p, TK_LP, "'(' after if");
        Node *n = new_node(ND_IF, t->line);
        n->lhs = parse_expr(p);
        expect(p, TK_RP, "')' after if condition");
        n->body = parse_stmt(p);
        if (accept(p, TK_ELSE)) n->els = parse_stmt(p);
        return n;
    }

    if (t->kind == TK_WHILE) {
        advance(p);
        expect(p, TK_LP, "'(' after while");
        Node *n = new_node(ND_WHILE, t->line);
        n->lhs = parse_expr(p);
        expect(p, TK_RP, "')' after while condition");
        n->body = parse_stmt(p);
        return n;
    }

    /* A declaration is a statement too: `int x = 1;` or `int x;`. */
    if (t->kind == TK_INT && ahead(p, 1)->kind == TK_IDENT) {
        advance(p);
        Token *name = cur(p);
        advance(p);
        Node *n = new_node(ND_DECL, t->line);
        n->name = name->text;
        if (accept(p, TK_ASSIGN)) n->lhs = parse_expr(p);
        expect(p, TK_SEMI, "';' after declaration");
        return n;
    }

    /* Assignment is a statement, not an expression: `x = y = 1` is a syntax
     * error here, which removes a whole class of precedence questions. */
    if (t->kind == TK_IDENT && ahead(p, 1)->kind == TK_ASSIGN) {
        advance(p); advance(p);
        Node *n = new_node(ND_ASSIGN, t->line);
        n->name = t->text;
        n->lhs = parse_expr(p);
        expect(p, TK_SEMI, "';' after assignment");
        return n;
    }

    Node *n = new_node(ND_EXPRSTMT, t->line);
    n->lhs = parse_expr(p);
    expect(p, TK_SEMI, "';' after expression");
    return n;
}

static Node *parse_block(Parser *p) {
    Token *t = expect(p, TK_LB, "'{'");
    Node *block = new_node(ND_BLOCK, t->line);
    Node head = { 0 };
    Node *tail = &head;
    while (cur(p)->kind != TK_RB) {
        if (cur(p)->kind == TK_EOF) fatal_at(t->line, "unclosed '{'");
        Node *s = parse_stmt(p);
        tail->next = s;
        tail = s;
    }
    expect(p, TK_RB, "'}'");
    block->body = head.next;
    return block;
}

static Function *parse_function(Parser *p) {
    expect(p, TK_INT, "'int' to start a function");
    Token *name = expect(p, TK_IDENT, "a function name");
    Function *fn = calloc(1, sizeof(Function));
    if (!fn) { fprintf(stderr, "out of memory\n"); exit(1); }
    fn->name = name->text;
    fn->line = name->line;
    expect(p, TK_LP, "'(' after function name");
    if (!accept(p, TK_RP)) {
        int cap = 0;
        do {
            /* Parameters are declared like locals: `int n`, not just `n`. */
            expect(p, TK_INT, "'int' before a parameter name");
            Token *pt = expect(p, TK_IDENT, "a parameter name");
            if (fn->nparams == cap) {
                cap = cap ? cap * 2 : 4;
                fn->params = realloc(fn->params, sizeof(char *) * cap);
                if (!fn->params) { fprintf(stderr, "out of memory\n"); exit(1); }
            }
            fn->params[fn->nparams++] = pt->text;
        } while (accept(p, TK_COMMA));
        expect(p, TK_RP, "')' after parameters");
    }
    fn->body = parse_block(p);
    return fn;
}

Program *parse(TokenList tl) {
    Parser p = { tl.toks, 0, tl.count };
    Program *prog = calloc(1, sizeof(Program));
    if (!prog) { fprintf(stderr, "out of memory\n"); exit(1); }
    int cap = 0;
    while (cur(&p)->kind != TK_EOF) {
        Function *fn = parse_function(&p);
        if (prog->nfns == cap) {
            cap = cap ? cap * 2 : 8;
            prog->fns = realloc(prog->fns, sizeof(Function *) * cap);
            if (!prog->fns) { fprintf(stderr, "out of memory\n"); exit(1); }
        }
        prog->fns[prog->nfns++] = fn;
    }
    if (prog->nfns == 0) fatal_at(1, "a program needs at least one function");
    return prog;
}
