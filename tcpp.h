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

// Zero-filled blocks. No pointer into the function arena may outlive codegen.
struct Block;
struct Arena {
    Block *head;
    void *alloc(size_t bytes);
    void clear();
    ~Arena() { clear(); }
};

struct ObjectImage {
    unsigned char *data;
    size_t size, capacity;
    bool resize(size_t length);
    ~ObjectImage();
};

struct Symbol {
    Token name;
    const char *link_name;
    int arity; // -1 for objects
    bool defined;
    size_t offset, size, index;
    Symbol *next;
};

struct Relocation {
    size_t offset;
    Symbol *symbol;
    unsigned type;
    Relocation *next;
};

struct Unit {
    Arena persistent;
    Symbol *symbols;
    Relocation *relocs;
    ObjectImage text, data;
};

enum Kind {
    NUM, VAR, CALL, NEG, NOT, INV, PREINC, POSTINC,
    MUL, DIVIDE, MOD, ADD, SUB, SHL, SHR, LT, LE, GT, GE, EQ, NE,
    BAND, BXOR, BOR, LAND, LOR, CHOOSE, ASSIGN,
    BLOCK, RETURN, IF, LOOP, BREAK, CONTINUE, EXPR
};

struct Node {
    Kind kind;
    int32_t value; // immediate, local slot or increment
    Symbol *symbol;
    Node *left, *right, *third, *fourth, *next;
    unsigned height;
};

struct Function {
    Symbol *symbol;
    Node *body;
    int slots;
};

struct FunctionCode {
    const char *symbol;
    const unsigned char *bytes;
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
bool parse_unit(TCPPState *state, Source source, Unit *unit);
bool x86_64_generate(Unit *unit, const Function *fn);
bool tcpp_compile(TCPPState *state, Source source, ObjectImage *out);
bool write_elf64(ObjectImage *out, Unit *unit);

#endif
