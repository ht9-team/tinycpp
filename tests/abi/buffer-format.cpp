#include <cstdio>
#include <cstring>
#include <stdarg.h>

int forward_buffer(char *p, unsigned long limit, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int count = std::vsnprintf(p, limit, fmt, args);
    va_end(args);
    return count;
}

int main() {
    char complete[128];
    int n = std::sprintf(complete, "%s/%d/%zu/%c/%%/%+.2f/%p", "row", -42, sizeof(int), 'Q', 1.25, (void *)0);
    if (n <= 0 || n != (int)std::strlen(complete)) return 1;
    if (std::snprintf(nullptr, 0, "%s", complete) != n) return 2;
    for (int size = 0; size <= n + 2; ++size) {
        char guarded[132];
        std::memset(guarded, 65, sizeof(guarded));
        int got = forward_buffer(guarded + 1, size, "%s/%d/%zu/%c/%%/%+.2f/%p",
                                 "row", -42, sizeof(int), 'Q', 1.25, nullptr);
        if (got != n || guarded[0] != 65) return 3;
        int kept = size <= n ? size - 1 : n;
        if (size && (guarded[kept+1] || std::memcmp(guarded + 1, complete, kept))) return 4;
        for (int i = kept + 2; i < 132; ++i)
            if (guarded[i] != 65) return 5;
    }
    char binary[4] = {};
    if (std::snprintf(binary, sizeof(binary), "a%cb", 0) != 3 ||
        binary[0] != 'a' || binary[1] || binary[2] != 'b' || binary[3]) return 6;
    char address[24];
    int k = std::snprintf(address, sizeof(address), "%p", (void *)0x1234);
    if (k != 6 || std::strcmp(address, "0x1234")) return 7;
    std::puts(complete);
    std::puts(address);
#ifdef TCPP_FREESTANDING
    if (std::snprintf(address, 4, "ab%*f", 4097, 1.) != -1 || std::strcmp(address, "ab")) return 8;
#endif
    return 0;
}
