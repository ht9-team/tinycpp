#include "static-exit.h"

// Order the globals in one translation unit. Their middle constructor
// enters the other unit before its own destruction can be registered.
ExitLog first("first+", "first-");
struct Startup {
    ExitLog *address;
    Startup() {
        puts("startup begin");
        address = during_startup();
        puts("startup ready");
    }
    ~Startup() { puts("startup-"); }
};
Startup startup;
ExitLog last("last+", "last-");

ExitLog *startup_address() { return startup.address; }
ExitLog *library_log() { return shared_log(); }

static void nested() {
    static ExitLog log("nested+", "nested-");
}

struct Attempt {
    int value;
    Attempt(int n) : value(n) {
        puts("attempt begin");
        nested();
        if (n < 0) throw n;
        puts("attempt ready");
    }
    ~Attempt() { puts(value == 42 ? "attempt-" : "failed object destroyed"); }
};

int *attempt(bool abandon, int value) {
    if (abandon) {
        static Attempt item(value);
        return &item.value;
    }
    static Attempt item(value);
    return &item.value;
}
