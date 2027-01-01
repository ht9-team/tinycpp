#!/bin/sh
set -eu
root=$1
tcpp=$2

cat >stream-io.cpp <<'CPP'
#include <string.h>
#include <unistd.h>
int main() {
    unsigned char input[6] = {};
    unsigned char copy[6] = {};
    size_t pos = 0;
    while (pos < 5) {
        ssize_t n = read(0, input + pos, 5 - pos);
        if (n <= 0) return 1;
        pos += (size_t)n;
    }
    if (read(0, input + 5, 1) != 0 || read(-1, input, 1) >= 0) return 2;
    if (input[0] != 'A' || input[1] || input[2] != 255 || input[3] != 128 || input[4] != 'Z')
        return 3;
    if (memcpy(copy, input, 5) != copy || memcmp(input, copy, 5)) return 4;
    if (memcmp(copy + 3, copy + 4, 1) <= 0 || memcmp(copy + 4, copy + 3, 1) >= 0) return 5;
    if (strlen((const char *)copy) != 1 || strlen((const char *)copy + 2) != 3) return 6;
    if (memcpy(copy, input + 1, 0) != copy || memcmp(copy, input + 1, 0)) return 7;
    return write(1, copy, 5) == 5 ? 0 : 8;
}
CPP
"$tcpp" -I "$root/include" -c stream-io.cpp -o stream-io.o
PATH=/nonexistent "$tcpp" stream-io.o -o stream-minimal
"$tcpp" -I "$root/include" -DTCPP_FREESTANDING "$root/libc/linux.cpp" stream-io.o -o stream-full
cc -no-pie stream-io.o -o stream-host
printf 'A\000\377\200Z' >stream-expected
for exe in stream-minimal stream-full stream-host; do
    if test "$exe" != stream-host; then
        readelf -lWd "$exe" >stream-headers
        if grep -E 'INTERP|NEEDED' stream-headers; then exit 1; fi
    fi
    printf 'A\000\377\200Z' | timeout 5 "./$exe" >stream-output
    cmp stream-expected stream-output
done

# Keep the caller and its overrides in separate objects. Two byte operations
# must still come from the built-in runtime when strlen is already defined.
cat >stream-hooks.cpp <<'CPP'
#include <string.h>
#include <unistd.h>
ssize_t read(int fd, void *p, size_t n) {
    if (fd != 42 || n != 1) return -1;
    *(char *)p = 'x';
    return 1;
}
ssize_t write(int fd, const void *p, size_t n) {
    return fd == 42 && n == 1 && *(const char *)p == 'x' ? 1 : -1;
}
size_t strlen(const char *) { return 42; }
CPP
cat >stream-client.cpp <<'CPP'
#include <string.h>
#include <unistd.h>
int main() {
    char p[2] = {};
    if (read(42, p, 1) != 1 || p[0] != 'x' || strlen(p) != 42) return 1;
    if (memcpy(p + 1, p, 1) != p + 1 || memcmp(p, "xx", 2)) return 2;
    return write(42, p + 1, 1) != 1;
}
CPP
"$tcpp" -I "$root/include" -c stream-hooks.cpp -o stream-hooks.o
"$tcpp" -I "$root/include" -c stream-client.cpp -o stream-client.o
ar rcs stream-hooks.a stream-hooks.o
for provider in stream-hooks.o stream-hooks.a; do
    "$tcpp" stream-client.o "$provider" -o stream-override
    timeout 5 ./stream-override
done

# Even a declaration of every runtime entry should leave the image unchanged.
echo 'int main() { return 0; }' >stream-empty.cpp
printf '#include <string.h>\n#include <unistd.h>\n' >stream-decls.cpp
cat stream-empty.cpp >>stream-decls.cpp
"$tcpp" stream-empty.cpp -o stream-empty
"$tcpp" -I "$root/include" stream-decls.cpp -o stream-decls
cmp stream-empty stream-decls

# A real _start isolates unresolved symbols from missing startup code.
for call in 'read(0, p, 1)' 'write(1, p, 1)' 'memcpy(p, p + 1, 1)' \
            'memcmp(p, p + 1, 1)' 'strlen(p)'; do
    cat >stream-bare.cpp <<CPP
#include <string.h>
#include <unistd.h>
extern "C" long _start() { char p[2] = {}; return (long)$call; }
CPP
    if "$tcpp" -I "$root/include" -nostdlib stream-bare.cpp -o stream-bare 2>stream-error; then
        echo "unexpected built-in runtime for $call under -nostdlib" >&2
        exit 1
    fi
    grep -Fq 'undefined symbol' stream-error
done
echo 'Descriptor I/O, binary strings, runtime selection and -nostdlib OK'
