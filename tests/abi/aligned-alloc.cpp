#include <cstdlib>
#include <stdint.h>
#include <stdlib.h>

#ifdef TCPP_CHECK_ALLOCATOR
extern "C" long __tcpp_syscall(long, long, long, long, long, long, long);
// Linux x86-64 mincore checks the mapping without dereferencing the address.
static long page_status(long address) {
    unsigned char resident;
    return __tcpp_syscall(27, address, 4096, (long)&resident, 0, 0, 0);
}
#endif

static int exercise(std::size_t alignment) {
    size_t bytes = alignment * 3;
    auto *p = static_cast<unsigned char *>(std::aligned_alloc(alignment, bytes));
    if (!p || reinterpret_cast<uintptr_t>(p) % alignment) return 1;
    for (size_t i = 0; i < bytes; ++i) p[i] = static_cast<unsigned char>(i + 17);
#ifdef TCPP_CHECK_ALLOCATOR
    // Grow past a complete page, even if the allocator kept spare space.
    // Only aligned_alloc requires the size to be a multiple of alignment.
    size_t larger = bytes + 8193;
    auto *q = static_cast<unsigned char *>(std::realloc(p, larger));
    if (!q || reinterpret_cast<uintptr_t>(q) % alignment) return 2;
    for (size_t i = 0; i < bytes; ++i)
        if (q[i] != static_cast<unsigned char>(i + 17)) return 3;
    q[larger - 1] = 42;
    if (std::realloc(q, SIZE_MAX) || q[larger - 1] != 42 || q[0] != 17) return 4;
    p = static_cast<unsigned char *>(std::realloc(q, bytes - 1));
    if (!p || reinterpret_cast<uintptr_t>(p) % alignment || p[0] != 17) return 5;
#endif
    std::free(p);
    return 0;
}

int main() {
    for (size_t a = 16; a <= 4096; a *= 2) {
        int result = exercise(a);
        if (result) return result;
    }
    void *page = ::aligned_alloc(4096, 4096);
    if (!page || reinterpret_cast<uintptr_t>(page) % 4096) return 6;
#ifdef TCPP_CHECK_ALLOCATOR
    long address = reinterpret_cast<long>(page);
    if (page_status(address - 4096) || page_status(address)) return 12;
#endif
    ::free(page);
#ifdef TCPP_CHECK_ALLOCATOR
    // Both the header and the payload must be unmapped (-ENOMEM).
    if (page_status(address - 4096) != -12 || page_status(address) != -12) return 13;
    for (size_t a = 1; a < 16; a *= 2) {
        int result = exercise(a);
        if (result) return result;
    }
    if (aligned_alloc(0, 1) || aligned_alloc(3, 12) || aligned_alloc(8192, 8192) ||
        aligned_alloc(128, 129) || aligned_alloc(4096, SIZE_MAX - 4095)) return 7;
    void *empty = std::aligned_alloc(4096, 0);
    if (!empty || reinterpret_cast<uintptr_t>(empty) % 4096) return 8;
    std::free(empty);
    auto *bytes = static_cast<unsigned char *>(std::calloc(64, 1));
    if (!bytes || reinterpret_cast<uintptr_t>(bytes) % 16 || bytes[0] || bytes[63]) return 9;
    bytes[63] = 42;
    bytes = static_cast<unsigned char *>(std::realloc(bytes, 8321));
    if (!bytes || bytes[63] != 42 || std::realloc(bytes, 0)) return 10;
    void *ordinary = std::realloc(nullptr, 32);
    if (!ordinary || reinterpret_cast<uintptr_t>(ordinary) % 16) return 11;
    free(ordinary);
    free(nullptr);
#endif
    return 0;
}
