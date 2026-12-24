/* tinyc - a small compiler from a C-like language to x86-64 assembly.
 *
 * The whole language fits in this header: tokens, the AST, and the three
 * stages that turn source text into an assembly file.
 */
#ifndef TINYC_H
#define TINYC_H

/* strdup lives behind POSIX in glibc; without this it is implicitly declared
 * as returning int, which truncates the pointer on 64-bit. */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

/* ------------------------------------------------------------------ */
/* diagnostics                                                         */
/* ------------------------------------------------------------------ */

/* Print "file:line: error: ..." and exit. Compilation never continues
 * past a bad program: a half-compiled file would produce broken asm. */
void fatal_at(int line, const char *fmt, ...);

const char *source_name(void);
void set_source_name(const char *name);

/* ------------------------------------------------------------------ */
/* lexer                                                               */
/* ------------------------------------------------------------------ */

typedef enum {
    TK_EOF, TK_NUM, TK_IDENT,
    /* keywords */
    TK_RETURN, TK_IF, TK_ELSE, TK_WHILE, TK_PRINT, TK_INT,
    /* punctuation */
    TK_LP, TK_RP, TK_LB, TK_RB, TK_SEMI, TK_COMMA,
    /* operators */
    TK_ASSIGN, TK_EQ, TK_NE, TK_LT, TK_LE, TK_GT, TK_GE,
    TK_PLUS, TK_MINUS, TK_STAR, TK_SLASH, TK_PERCENT, TK_BANG
} TokenKind;

typedef struct {
    TokenKind kind;
    long num;       /* TK_NUM */
    char *text;     /* TK_IDENT: the name */
    int line;
} Token;

typedef struct {
    Token *toks;
    int count;
} TokenList;

/* Turn source text into a token array. Comments and whitespace are dropped;
 * an unknown character is a compile error, not a silent skip. */
TokenList lex(const char *src);

const char *token_name(TokenKind k);

/* ------------------------------------------------------------------ */
/* AST                                                                 */
/* ------------------------------------------------------------------ */

typedef enum {
    ND_NUM,       /* integer literal                 */
    ND_VAR,       /* variable read                   */
    ND_ASSIGN,    /* name = expr                     */
    ND_BINOP,     /* lhs op rhs                      */
    ND_UNARY,     /* op expr                         */
    ND_CALL,      /* name(args...)                   */
    ND_RETURN,    /* return expr;                    */
    ND_IF,        /* if (expr) body [else els]       */
    ND_WHILE,     /* while (expr) body               */
    ND_PRINT,     /* print(expr);                    */
    ND_DECL,      /* int name [= expr];              */
    ND_BLOCK,     /* { stmt* }                       */
    ND_EXPRSTMT   /* expr;                           */
} NodeKind;

typedef struct Node Node;
struct Node {
    NodeKind kind;
    int line;
    long num;          /* ND_NUM */
    char *name;        /* ND_VAR, ND_ASSIGN, ND_CALL */
    TokenKind op;      /* ND_BINOP, ND_UNARY */
    Node *lhs, *rhs;   /* binary operands, or ND_IF condition in lhs */
    Node **args;       /* ND_CALL */
    int nargs;
    Node *body;        /* ND_BLOCK/ND_IF/ND_WHILE body */
    Node *els;         /* ND_IF else branch */
    Node *next;        /* next statement in a block */
};

typedef struct {
    char *name;
    char **params;
    int nparams;
    Node *body;
    int line;
} Function;

typedef struct {
    Function **fns;
    int nfns;
} Program;

/* Parse a token list into functions. Reports syntax errors with line numbers. */
Program *parse(TokenList tl);

/* ------------------------------------------------------------------ */
/* codegen                                                             */
/* ------------------------------------------------------------------ */

/* Emit x86-64 assembly (AT&T syntax) for the program. */
void codegen(Program *p, FILE *out);

#endif /* TINYC_H */
