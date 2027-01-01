#pragma once
#include <new>

using Size = std::size_t;
using Alignment = std::align_val_t;

extern void *pending;
extern Size requested, boundary;
extern int allocations, releases, errors, trace, release_trace;
extern bool array_request;

// The complete derived type is visible only to the allocating TU.
struct Secondary {
    virtual ~Secondary() { trace = trace * 10 + 2; }
};
Secondary *make_secondary();
