#include "destructor-try.h"

unsigned long events, before_handler;
int received;
static int failure;
static Handling response;
static bool leave_early;

static void record(int digit) noexcept { events = events * 10 + digit; }
static void finish(int digit) {
    record(digit);
    if (failure == digit) throw 100 + digit;
}

struct First {
    ~First() noexcept(false) { finish(1); }
};
struct Second {
    ~Second() noexcept(false) { finish(2); }
};
struct Part {
    int id;
    Part(int n) : id(n) {}
    ~Part() noexcept(false) { finish(id); }
};
struct Subject : First, Second {
    Part first;
    Part last;
    Subject() : first(3), last(4) {}
    ~Subject() noexcept(false);
};

Subject::~Subject() noexcept(false) try {
    Part local(5);
    record(6);
    if (failure == 6) throw 106;
    if (failure == 9) throw OtherError{109};
    if (leave_early) return;
    try { throw 9; }
    catch (int n) { record(n); }
} catch (int &code) {
    // The members and both bases have already been destroyed here.
    before_handler = events;
    received = code;
    record(7);
    Part handler_local(8);
    code += 100;
    if (response == Consume) return;
    if (response == Propagate) throw;
    if (response == Translate) throw OtherError{code + 1000};
}

void destroy_subject(int fault, Handling action, bool early) {
    events = before_handler = 0;
    received = 0;
    failure = fault;
    response = action;
    leave_early = early;
    Subject object;
}

// Exercise the in-class body scanner and the default noexcept boundary.
struct Quiet {
    ~Quiet() try { record(6); throw 81; }
    catch (...) { record(7); return; }
};
void swallow_default() {
    events = 0;
    Quiet object;
    static_assert(noexcept(object.~Quiet()));
}
