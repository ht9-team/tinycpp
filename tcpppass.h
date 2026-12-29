#ifndef TCPP_PASS_H
#define TCPP_PASS_H

#include <stddef.h>

struct Unit;
struct Function;
struct FunctionCode;

struct PassStats {
    size_t functions;
    size_t text_bytes;
    size_t split;
};

// Borrowed inputs are valid only for the duration of the callback.
struct Pass {
    void (*on_function)(PassStats *, const Function *);
    void (*on_x86_64_code)(PassStats *, const FunctionCode *);
    bool (*finish_x86_64)(PassStats *, Unit *, size_t seed);
};

extern const Pass stats_pass;
extern const Pass layout_pass;

#endif
