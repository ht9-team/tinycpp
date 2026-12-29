#ifndef TCPP_H
#define TCPP_H

#include <stddef.h>
#include <stdint.h>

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
    TK_END, TK_WORD, TK_DECIMAL, TK_PUNCT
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

enum ValueType { TY_I32 };

struct IntegerLiteral {
    ValueType type;
    int32_t value;
};

struct Function {
    const char *symbol;
    IntegerLiteral result;
};

// M0 has one leaf function and no relocations. The symbol outlives parsing.
struct FunctionCode {
    const char *symbol;
    unsigned char bytes[16];
    size_t size;
};

#ifdef TCPP_WITH_PASSES
#include "tcpppass.h"
#endif

struct TCPPState {
    Diagnostic error;
#ifdef TCPP_WITH_PASSES
    const Pass *pass;
    PassStats stats;
#endif
};

bool next_token(Lexer *lexer, Token *token, Diagnostic *error);
bool parse_function(Source source, Function *fn, Diagnostic *error);
void x86_64_generate(const Function *fn, FunctionCode *code);
struct ObjectImage {
    unsigned char data[1024];
    size_t size;
};

bool tcpp_compile(TCPPState *state, Source source, ObjectImage *out);
bool write_elf64(ObjectImage *out, const FunctionCode *code);

#endif
