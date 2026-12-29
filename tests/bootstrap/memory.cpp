#include "tcppmem.h"
#include <stdio.h>
#include <string.h>

int main() {
    Arena arena = {};
    fprintf(stderr, "checking arena sizes and alignment\n");
    for (size_t i = 0; i < 3000; ++i) {
        size_t size = i * 7 % 513 + 1;
        unsigned char *bytes = (unsigned char *)arena.alloc(size);
        if (!bytes || (uintptr_t)bytes % 8)
            return 1;
        for (size_t j = 0; j < size; ++j)
            if (bytes[j])
                return 2;
        memset(bytes, 0xab, size);
        if (i % 257 == 0)
            arena.clear();
    }
    if (arena.alloc(SIZE_MAX))
        return 3;
    fprintf(stderr, "checking growth and reallocation\n");
    ObjectImage out = {};
    for (size_t i = 1; i <= 4097; ++i) {
        if (!out.resize(i) || !out.data || out.size != i || out.capacity < i)
            return 4;
        if (out.data[i - 1] || (i > 1 && out.data[i - 2] != 42))
            return 5;
        out.data[i - 1] = 42;
    }
    if (!out.resize(1) || !out.resize(255) || out.data[1] ||
        out.resize((size_t)INT32_MAX + 1))
        return 6;
    fprintf(stderr, "memory module OK\n");
    return 0;
}
