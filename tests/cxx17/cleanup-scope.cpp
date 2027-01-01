// Each digit identifies one destructor or handler. Disable the fault
// after its first throw so a duplicate cleanup is visible in the trace.
unsigned long events;
int failure, caught;
void mark(int digit) noexcept { events = events * 10 + digit; }
void reset(int digit) {
    events = 0;
    failure = digit;
    caught = 0;
}
struct Guard {
    int id;
    Guard(int n) : id(n) {}
    ~Guard() noexcept(false) {
        mark(id);
        if (failure == id) {
            failure = 0;
            throw id;
        }
    }
};

int early_return() {
    Guard outside(1);
    try {
        Guard middle(2);
        try {
            Guard inside(3);
            return 42;
        } catch (int n) { mark(4); return 40 + n; }
    } catch (int n) { mark(5); return 50 + n; }
}

// Both try blocks start with exactly the same set of live objects.
int shared_boundary() {
    Guard outside(1);
    try {
        try { return 42; }
        catch (...) { mark(4); return 4; }
    } catch (...) { mark(5); return 5; }
}

int leave_handler() {
    Guard outside(1);
    try {
        Guard middle(2);
        try { throw 9; }
        catch (int n) {
            Guard local(3);
            try { return n; }
            catch (...) { mark(4); return 4; }
        }
    } catch (int n) { mark(5); return 50 + n; }
}

int loop_exit(int mode) {
    Guard outside(1);
    try {
        Guard enclosing(2);
        for (int i = 0; i < 1; ++i) {
            Guard iteration(3);
            try {
                Guard inside(4);
                if (mode == 0) break;
                if (mode == 1) continue;
                goto after;
            } catch (int n) { mark(5); return 50 + n; }
        }
        mark(6);
    after:
        mark(7);
    } catch (int n) { mark(8); return 80 + n; }
    return 42;
}

struct Owner {
    Guard first;
    Guard last;
    Owner() : first(1), last(2) {}
    ~Owner() noexcept(false) try {
        Guard body(3);
        try {
            Guard inside(4);
            return;
        } catch (int n) { mark(5); caught = n; }
    } catch (int n) { mark(6); caught = n; return; }
};

int main() {
    reset(0);
    if (early_return() != 42 || events != 321) return 1;
    reset(3);
    if (early_return() != 43 || events != 3421) return 2;
    reset(2);
    if (early_return() != 52 || events != 3251) return 3;
    reset(1);
    try { early_return(); return 4; }
    catch (int n) { if (n != 1 || events != 321) return 5; }
    reset(1);
    try { shared_boundary(); return 6; }
    catch (int n) { if (n != 1 || events != 1) return 7; }
    reset(3);
    if (leave_handler() != 53 || events != 3251) return 8;
    reset(2);
    if (leave_handler() != 52 || events != 3251) return 9;

    for (int mode = 0; mode < 3; ++mode) {
        reset(0);
        if (loop_exit(mode) != 42 || events != (mode == 2 ? 43721 : 436721)) return 10 + mode;
        reset(4);
        if (loop_exit(mode) != 54 || events != 45321) return 13 + mode;
        reset(3);
        if (loop_exit(mode) != 83 || events != 43281) return 16 + mode;
    }

    // The normal try covers only 4. The destructor function-try-block
    // also covers body local 3 and the teardown of members 2 and 1.
    for (int id = 0; id <= 4; ++id) {
        reset(id);
        { Owner object; }
        if (caught != id || events != (id == 4 ? 45321 : id ? 43216 : 4321)) return 19 + id;
    }
    return 0;
}
