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

// The preprocessor removes line continuations before tokenization. Raw
// strings alone need their original spelling between the double quotes.
struct Arena;
struct Splices {
    Source original;
    size_t physical, logical;
    Arena *arena;
    const char *start; // token position before restoring the raw spelling
};
bool next_pp_token(Lexer *lexer, Token *token, Diagnostic *error, Splices *lines = nullptr);
bool next_token(Lexer *lexer, Token *token, Diagnostic *error);
#endif
