#include "static-exit.h"

ExitLog *during_startup() {
    static ExitLog log("early+", "early-");
    return &log;
}

// No dynamic initializer, but first use must still register destruction.
struct Tail {
    int value;
    ~Tail() { puts(value == 42 ? "tail-" : "bad tail"); }
};
static int *tail() {
    static Tail state;
    return &state.value;
}

int main(int argc, char **argv) {
    if (argc != 2 || argv[1][0] != 'X') {
        static ExitLog skipped("skipped+", "skipped-");
        return 1;
    }
    if (during_startup() != startup_address()) return 2;
    static ExitLog local("main+", "main-");
    try { attempt(false, -1); return 3; }
    catch (int n) { if (n != -1) return 4; puts("retry caught"); }
    try { attempt(true, -2); return 5; }
    catch (int n) { if (n != -2) return 6; puts("abandoned"); }

    // The nested object survived both throws. Only the successful retry
    // comes after shared_log in the construction order.
    ExitLog *shared = library_log();
    if (shared_log() != shared) return 7;
    int *saved = attempt(false, 42);
    if (*saved != 42 || saved != attempt(false, 0)) return 8;
    if (*tail() != 0) return 9;
    *tail() = 42;
    puts("return");
    return 42;
}
