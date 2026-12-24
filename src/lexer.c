#include "tinyc.h"

static const char *g_source_name = "<input>";
const char *source_name(void) { return g_source_name; }
void set_source_name(const char *name) { g_source_name = name; }

void fatal_at(int line, const char *fmt, ...) {
    va_list ap;
    fprintf(stderr, "%s:%d: error: ", g_source_name, line);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

const char *token_name(TokenKind k) {
    switch (k) {
    case TK_EOF: return "end of file";
    case TK_NUM: return "number";
    case TK_IDENT: return "identifier";
    case TK_RETURN: return "return";
    case TK_IF: return "if";
    case TK_ELSE: return "else";
    case TK_WHILE: return "while";
    case TK_PRINT: return "print";
    case TK_INT: return "int";
    case TK_LP: return "(";
    case TK_RP: return ")";
    case TK_LB: return "{";
    case TK_RB: return "}";
    case TK_SEMI: return ";";
    case TK_COMMA: return ",";
    case TK_ASSIGN: return "=";
    case TK_EQ: return "==";
    case TK_NE: return "!=";
    case TK_LT: return "<";
    case TK_LE: return "<=";
    case TK_GT: return ">";
    case TK_GE: return ">=";
    case TK_PLUS: return "+";
    case TK_MINUS: return "-";
    case TK_STAR: return "*";
    case TK_SLASH: return "/";
    case TK_PERCENT: return "%";
    case TK_BANG: return "!";
    }
    return "?";
}

typedef struct {
    const char *src;
    int pos;
    int line;
    Token *toks;
    int count;
    int cap;
} Lexer;

static void push(Lexer *lx, Token t) {
    if (lx->count == lx->cap) {
        lx->cap = lx->cap ? lx->cap * 2 : 64;
        lx->toks = realloc(lx->toks, sizeof(Token) * lx->cap);
        if (!lx->toks) { fprintf(stderr, "out of memory\n"); exit(1); }
    }
    lx->toks[lx->count++] = t;
}

static int peekc(Lexer *lx) { return lx->src[lx->pos]; }
static int peekc2(Lexer *lx) { return lx->src[lx->pos] ? lx->src[lx->pos + 1] : 0; }

static void skip_space(Lexer *lx) {
    for (;;) {
        int c = peekc(lx);
        if (c == '\n') { lx->line++; lx->pos++; }
        else if (c == ' ' || c == '\t' || c == '\r') lx->pos++;
        else if (c == '/' && peekc2(lx) == '/') {
            while (peekc(lx) && peekc(lx) != '\n') lx->pos++;
        } else if (c == '/' && peekc2(lx) == '*') {
            lx->pos += 2;
            for (;;) {
                if (!peekc(lx)) fatal_at(lx->line, "unterminated /* comment");
                if (peekc(lx) == '*' && peekc2(lx) == '/') { lx->pos += 2; break; }
                if (peekc(lx) == '\n') lx->line++;
                lx->pos++;
            }
        } else return;
    }
}

static int is_ident_start(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int is_ident_char(int c) { return is_ident_start(c) || (c >= '0' && c <= '9'); }
static int is_digit(int c) { return c >= '0' && c <= '9'; }

TokenList lex(const char *src) {
    Lexer lx = { src, 0, 1, NULL, 0, 0 };
    for (;;) {
        skip_space(&lx);
        int c = peekc(&lx);
        int line = lx.line;
        Token t = { TK_EOF, 0, NULL, line };

        if (c == 0) { push(&lx, t); break; }

        if (is_digit(c)) {
            long v = 0;
            while (is_digit(peekc(&lx))) { v = v * 10 + (peekc(&lx) - '0'); lx.pos++; }
            if (is_ident_start(peekc(&lx))) fatal_at(line, "number followed by a letter");
            t.kind = TK_NUM; t.num = v;
            push(&lx, t);
            continue;
        }

        if (is_ident_start(c)) {
            int start = lx.pos;
            while (is_ident_char(peekc(&lx))) lx.pos++;
            int len = lx.pos - start;
            char *name = malloc(len + 1);
            memcpy(name, lx.src + start, len);
            name[len] = 0;
            if (!strcmp(name, "return")) t.kind = TK_RETURN;
            else if (!strcmp(name, "if")) t.kind = TK_IF;
            else if (!strcmp(name, "else")) t.kind = TK_ELSE;
            else if (!strcmp(name, "while")) t.kind = TK_WHILE;
            else if (!strcmp(name, "print")) t.kind = TK_PRINT;
            else if (!strcmp(name, "int")) t.kind = TK_INT;
            else { t.kind = TK_IDENT; t.text = name; }
            if (t.kind != TK_IDENT) free(name);
            push(&lx, t);
            continue;
        }

        /* two-character operators first, so <= is not read as < then = */
        int two = 0;
        if (c == '=' && peekc2(&lx) == '=') { t.kind = TK_EQ; two = 1; }
        else if (c == '!' && peekc2(&lx) == '=') { t.kind = TK_NE; two = 1; }
        else if (c == '<' && peekc2(&lx) == '=') { t.kind = TK_LE; two = 1; }
        else if (c == '>' && peekc2(&lx) == '=') { t.kind = TK_GE; two = 1; }
        if (two) { lx.pos += 2; push(&lx, t); continue; }

        switch (c) {
        case '(': t.kind = TK_LP; break;
        case ')': t.kind = TK_RP; break;
        case '{': t.kind = TK_LB; break;
        case '}': t.kind = TK_RB; break;
        case ';': t.kind = TK_SEMI; break;
        case ',': t.kind = TK_COMMA; break;
        case '=': t.kind = TK_ASSIGN; break;
        case '<': t.kind = TK_LT; break;
        case '>': t.kind = TK_GT; break;
        case '+': t.kind = TK_PLUS; break;
        case '-': t.kind = TK_MINUS; break;
        case '*': t.kind = TK_STAR; break;
        case '/': t.kind = TK_SLASH; break;
        case '%': t.kind = TK_PERCENT; break;
        case '!': t.kind = TK_BANG; break;
        default:
            if (c >= 32 && c < 127) fatal_at(line, "unexpected character '%c'", c);
            else fatal_at(line, "unexpected byte 0x%02x", c);
        }
        lx.pos++;
        push(&lx, t);
    }
    TokenList out = { lx.toks, lx.count };
    return out;
}
