#include <new>
#include "delete-aligned.h"

alignas(128) static unsigned char region[512];
static std::size_t allocated_size;
int plain_in, plain_out, aligned_in, aligned_out, member_out, errors;
int trace, fail_destruction;
void *complete;

void *operator new(std::size_t n) {
    if (complete || n > sizeof(region)) __builtin_abort();
    ++plain_in;
    allocated_size = n;
    complete = region;
    return complete;
}
void *operator new(std::size_t n, std::align_val_t a) {
    if (complete || n > sizeof(region)) __builtin_abort();
    if (static_cast<unsigned long>(a) != 128) ++errors;
    ++aligned_in;
    allocated_size = n;
    complete = region;
    return complete;
}
struct Prefix {
    virtual ~Prefix() noexcept(false) { trace = trace * 10 + 1; }
};
struct Plain : Prefix, View {
    ~Plain() noexcept(false) override { trace = trace * 10 + 3; }
};
struct alignas(128) Wide : Prefix, View {
    ~Wide() noexcept(false) override {
        trace = trace * 10 + 4;
        if (fail_destruction) throw 42;
    }
    void operator delete(void *, std::align_val_t) noexcept { ++member_out; }
};
static_assert(alignof(Plain) <= __STDCPP_DEFAULT_NEW_ALIGNMENT__);
static_assert(alignof(Wide) == 128 && sizeof(Wide) <= sizeof(region));

// The deleting translation unit sees only View. Both the allocation
// request and the actual most-derived type must agree with the release.
#ifdef TCPP_EXPECT_SIZED
void operator delete(void *) noexcept { ++errors; }
void operator delete(void *, std::align_val_t) noexcept { ++errors; }
void operator delete(void *p, std::size_t n) noexcept {
    if (n != allocated_size || n != sizeof(Plain)) ++errors;
#else
void operator delete(void *p) noexcept {
#endif
    if (!complete || p != complete || trace != 321) ++errors;
    ++plain_out;
    complete = nullptr;
}
#ifdef TCPP_EXPECT_SIZED
void operator delete(void *p, std::size_t n, std::align_val_t a) noexcept {
    if (n != allocated_size || n != sizeof(Wide)) ++errors;
#else
void operator delete(void *p, std::align_val_t a) noexcept {
#endif
    if (!complete || p != complete || trace != 421 || static_cast<unsigned long>(a) != 128)
        ++errors;
    ++aligned_out;
    complete = nullptr;
}

View *acquire(bool wide) {
    if (wide) return ::new Wide;
    return ::new Plain;
}
