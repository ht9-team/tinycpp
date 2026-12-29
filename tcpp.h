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

enum TypeKind { INT_TYPE, CHAR_TYPE, POINTER, ARRAY, RECORD };

struct Type;
struct Field {
    Token name;
    Type *type;
    int offset;
    Field *next;
};

struct Type {
    TypeKind kind;
    int size, align;
    Type *base;
    Token name;
    Field *fields;
    Type *next;
    bool read_only;
};

struct Parameter {
    Type *type;
    Parameter *next;
};

extern Type int_type, char_type, const_int_type, const_char_type;
bool same_type(Type *a, Type *b);
bool pointer_like(Type *type);
bool compatible(Type *dst, Type *src);
int align_to(int bytes, int alignment);

struct Symbol {
    Token name;
    const char *link_name;
    Type *type;
    Parameter *params;
    int arity; // -1 for objects
    bool defined, literal;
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
    Type *records;
    Relocation *relocs;
    ObjectImage text, data, rodata;
};

enum Kind {
    NUM, VAR, ADDR, DEREF, MEMBER, CALL, NEG, NOT, INV, PREINC, POSTINC,
    MUL, DIVIDE, MOD, ADD, SUB, SHL, SHR, LT, LE, GT, GE, EQ, NE,
    BAND, BXOR, BOR, LAND, LOR, CHOOSE, ASSIGN, COMPOUND,
    BLOCK, RETURN, IF, LOOP, BREAK, CONTINUE, EXPR, ZERO_FILL
};

struct Node {
    Kind kind;
    Type *type;
    int32_t value; // immediate, local slot or increment
    Symbol *symbol;
    Node *left, *right, *third, *fourth, *next;
    unsigned height;
};

struct Function {
    Symbol *symbol;
    Node *body;
    int frame;
};

struct FunctionCode {
    const char *symbol;
    const unsigned char *bytes;
    size_t size;
};

#ifdef TCPP_WITH_PASSES
#include "tcpppass.h"
#endif

struct IncludeFile {
    const char *path;
    Source contents;
};

struct PPOptions {
    const char *input;
    const char **defines;
    size_t define_count;
    void *context;
    bool (*include)(void *, Arena *, const char *, const char *, bool, IncludeFile *);
};

struct TCPPState {
    PPOptions pp;
    char error_file[1024];
    Diagnostic error;
#ifdef TCPP_WITH_PASSES
    const Pass *pass;
    PassStats stats;
#endif
};

bool next_token(Lexer *lexer, Token *token, Diagnostic *error);
bool preprocess(TCPPState *state, Source source, ObjectImage *out);
bool condition_value(Source source, bool *value);
char *linkage_name(Arena *a, Symbol *symbol, bool mangle);
bool parse_unit(TCPPState *state, Source source, Unit *unit);
bool x86_64_generate(Unit *unit, const Function *fn);
bool tcpp_compile(TCPPState *state, Source source, ObjectImage *out);
bool write_elf64(ObjectImage *out, Unit *unit);

#endif
