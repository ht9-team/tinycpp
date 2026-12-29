#ifndef TCPP_LEX_H
#define TCPP_LEX_H

#include <stddef.h>

struct Source {
    const char *data;
    size_t size;
};

struct Location {
    size_t line;
    size_t column;
};

struct Diagnostic {
    Location at;
    const char *message;
};

enum TokenKind {
    TK_END, TK_WORD, TK_DECIMAL, TK_QUOTED, TK_PUNCT
};

struct Token {
    TokenKind kind;
    Location at;
    const char *text;
    size_t length;
};

struct Lexer {
    Source source;
    size_t offset;
    Location at;
};

bool next_pp_token(Lexer *lexer, Token *token, Diagnostic *error);
bool next_token(Lexer *lexer, Token *token, Diagnostic *error);
#endif
