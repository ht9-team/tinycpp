#include "sized-release.h"

alignas(128) static unsigned char region[2048];
void *pending;
Size requested, boundary;
int allocations, releases, errors, trace, release_trace;
bool array_request;

static void *reserve(Size n, Size alignment, bool array) {
    if (pending || n > sizeof(region) || alignment > 128) __builtin_abort();
    ++allocations;
    requested = n;
    boundary = alignment;
    array_request = array;
    pending = region;
    return pending;
}

static void release(void *p, Size n, Size alignment, bool array) {
    if (!pending || pending != p || n != requested || alignment != boundary || array != array_request)
        ++errors;
    ++releases;
    release_trace = trace;
    pending = nullptr;
}

void *operator new(Size n) { return reserve(n, 0, false); }
void *operator new[](Size n) { return reserve(n, 0, true); }
void *operator new(Size n, Alignment a) { return reserve(n, static_cast<Size>(a), false); }
void *operator new[](Size n, Alignment a) { return reserve(n, static_cast<Size>(a), true); }

void operator delete(void *p, Size n) noexcept { release(p, n, 0, false); }
void operator delete[](void *p, Size n) noexcept { release(p, n, 0, true); }
void operator delete(void *p, Size n, Alignment a) noexcept {
    release(p, n, static_cast<Size>(a), false);
}
void operator delete[](void *p, Size n, Alignment a) noexcept {
    release(p, n, static_cast<Size>(a), true);
}

// A fallback to an unsized operator would otherwise hide a missing size.
void operator delete(void *) noexcept { ++errors; }
void operator delete[](void *) noexcept { ++errors; }
void operator delete(void *, Alignment) noexcept { ++errors; }
void operator delete[](void *, Alignment) noexcept { ++errors; }

struct Primary {
    virtual ~Primary() { trace = trace * 10 + 1; }
};
struct Complete : Primary, Secondary {
    ~Complete() override { trace = trace * 10 + 3; }
};
Secondary *make_secondary() {
    Complete *p = new Complete;
    if ((void *)p != pending || requested != sizeof(Complete)) ++errors;
    return p;
}
