#include "exception.h"
static_assert(!noexcept(throw 1));
constexpr int select(bool ok) { return ok ? 42 : throw 1; }
static_assert(select(true) == 42);
int attempts;
int initialize() { return ++attempts == 1 ? throw 9 : 42; }
int cached() {
    static int value = initialize();
    return value;
}
int recover() noexcept {
    try { return through_call(); }
    catch (int n) { return n + 2; }
}

struct alignas(64) Packet { int code; };
int inspect_packet(Packet copy, int mode) {
    if (reinterpret_cast<unsigned long>(&copy) % 64) return -1;
    Guard local(6);
    ++copy.code;
    if (mode == 1) throw copy.code;
    if (mode == 2) return check(false);
    return copy.code;
}

int aligned_recovery() {
    Packet original{39};
    auto inspect = &inspect_packet;
    events = 0;
    try {
        Guard outer(7);
        inspect(original, 1);
        return 29;
    } catch (int code) {
        if (code != 40 || events != 67 || original.code != 39) return 30;
    }
    // The inner call throws through check() in the other translation
    // unit. Abandon the outer argument area and the pending addition.
    events = 0;
    int result = 0;
    try {
        Guard outer(8);
        result = 2 + inspect(original, inspect_packet(original, 2));
        return 31;
    } catch (int code) {
        if (code != 40 || events != 368 || result != 0) return 32;
    }
    events = 0;
    result = 2 + inspect(original, 0);
    if (result != 42 || events != 6 || original.code != 39) return 33;
    return 0;
}

int main() {
    if (check(true) != 42 || events != 3) return 1;
    events = 0;
    try {
        Guard outer(1);
        try {
            through_call();
            return 2;
        } catch (double) { return 3; }
        catch (int &value) {
            if (events != 32 || value != 40) return 4;
            value += 2;
            Guard local(4);
            try { repeat_throw(); }
            catch (int &same) { if (&same != &value || same != 42) return 5; }
            try { throw 1.5; } catch (double d) { if (d != 1.5) return 6; }
            throw;
        }
    } catch (const int &n) {
        if (events != 3241 || n != 42) return 7;
    }
    events = 0;
    if (recover() != 42 || events != 32) return 8;
    int score = 0;
    Problem item{};
    item.first = 11;
    item.code = 42;
    for (int i = 1; i <= 9; ++i) {
        try { raise_case(i, &item); return 9; }
        catch (double d) { if (i != 1 || d != 1.25) return 10; }
        catch (Error e) { if (i != 2 || e != Error::failed) return 11; }
        catch (const Detail &e) { if (i != 3 || e.code != 42) return 12; }
        catch (const Detail *p) {
            if (i == 4 && p != static_cast<Detail *>(&item)) return 13;
            if (i == 5 && p) return 14;
            if (i != 4 && i != 5) return 15;
        }
        catch (const char *p) { if (i != 8 || p[1] != 'e') return 16; }
        catch (int n) { if (i != 9 || n != 40) return 17; }
        catch (...) { if (i != 6 && i != 7) return 18; }
        ++score;
    }
    if (score != 9) return 19;
    try { raise_case(4, nullptr); return 20; }
    catch (void *p) { if (p) return 21; }
    try { cached(); return 22; } catch (int n) { if (n != 9) return 23; }
    if (cached() != 42 || cached() != 42 || attempts != 2) return 24;
    events = 0;
    for (int i = 1; i < 4; ++i) {
        try { throw i; }
        catch (...) {
            Guard g(i);
            if (i == 1) continue;
            break;
        }
    }
    if (events != 12) return 25;
    int x = 0;
    (score == 9 ? x : throw 3) = 42;
    if (x != 42) return 26;
    try {
        try { throw 31; } catch (double) { return 27; }
    } catch (int n) { if (n != 31) return 28; }
    return aligned_recovery();
}
