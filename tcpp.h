#ifndef TCPP_H
#define TCPP_H

#include "tcppunit.h"

enum Kind {
    NUM, VAR, ADDR, DEREF, MEMBER, CALL, CONVERT, TEMPORARY, NEG, NOT, INV, PREINC, POSTINC,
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

bool preprocess(TCPPState *state, Source source, ObjectImage *out);
bool condition_value(Source source, bool *value);
bool parse_unit(TCPPState *state, Source source, Unit *unit);
bool x86_64_generate(Unit *unit, const Function *fn);
bool tcpp_compile(TCPPState *state, Source source, ObjectImage *out);

#endif
