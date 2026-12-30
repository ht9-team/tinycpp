#include "exception-objects.h"
struct Part {
    int id;
    Part(int n) : id(n) { if (n < 0) throw 74; }
    ~Part() { trace = trace * 10 + id; }
};
struct Envelope : Part {
    Part first;
    Part last;
    Envelope(int mode) try : Part(1), first(2), last(mode == 1 ? -1 : 3) {
        try { throw 7; } catch (int) { if (trace) throw 75; }
        if (mode == 2) throw 76;
    } catch (int code) {
        trace = trace * 10 + 4;
        if (code == 76) throw 77;
    }
    ~Envelope() { trace = trace * 10 + 5; }
};
struct Retry {
    int read(int n) const try { throw n; } catch (int e) { return e + 1; }
};
template<class T> int recover_value(T value) try { throw value; }
catch (T n) { return n; }
int main() {
    const Pinned *seen = nullptr;
    try {
        try { throw_pinned(42); return 1; }
        catch (const Pinned &p) {
            if (alive != 1 || p.self != &p || p.value != 42) return 2;
            seen = &p;
            throw;
        }
    } catch (const Pinned &p) { if (seen != &p || destroyed) return 3; }
    if (alive || destroyed != 1 || misplaced) return 4;
    try { throw_pinned(-1); return 5; } catch (int n) { if (n != 71) return 6; }
    if (alive || destroyed != 1) return 7;
    try { throw_local(); return 8; }
    catch (const PacketError &e) { if (e.n != 40 || alive != 1 || copied) return 9; }
    if (alive || moved > 1) return 10;
    {
        PacketError p(42);
        try {
            try { throw_copy(p); return 11; }
            catch (PacketError copy) {
                if (copy.n != 42 || p.n != 42) return 12;
                copy.n = 0;
                throw;
            }
        } catch (const PacketError &original) {
            if (original.n != 42 || alive != 2 || &original == &p) return 13;
        }
        if (alive != 1 || copied != 2) return 14;
        p.n = -1;
        try { throw_copy(p); return 15; } catch (int n) { if (n != 72) return 16; }
    }
    if (alive) return 17;
    try { throw_hidden(); return 18; }
    catch (const Reason &r) { if (r.read() != 42 || trace) return 19; }
    if (trace != 21) return 20;
    trace = 0;
    try { Envelope bad(1); return 21; } catch (int n) { if (n != 74 || trace != 214) return 22; }
    trace = 0;
    try { Envelope bad(2); return 23; } catch (int n) { if (n != 77 || trace != 3214) return 24; }
    trace = 0;
    { Envelope good(0); if (trace) return 25; }
    if (trace != 5321) return 26;
    for (int i = 0; i < 3; ++i) if (translate(i) != 42) return 27;
    if (Retry().read(41) != 42 || recover_value(42) != 42) return 28;
    return 0;
}
