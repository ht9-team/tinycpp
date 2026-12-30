#include "exception-allocation.h"
#include <new>

int tag_calls, released, wrong, placements;
void *initial;
int tag() { ++tag_calls; return 19; }
struct Placed {
    static void *operator new(unsigned long, void *where, int n) noexcept {
        ++placements;
        if (n != 19 || where != initial) ++wrong;
        return where;
    }
    static void operator delete(void *p, void *where, int n) noexcept {
        if (n != 19 || where != initial || p != initial) ++wrong;
        ++released;
    }
    static void operator delete(void *, void *, long) noexcept { ++wrong; }
    Placed(int n) { if (n) throw n; }
};
int fail() { throw 23; }

int main() {
    stopped = 4;
    try { make_grid(3); return 1; }
    catch (int n) { if (n != 42 || attempts != 4 || live || destroyed != 321 || ready) return 2; }
    attempts = destroyed = 0;
    stopped = 1;
    try { make_grid(2); return 3; }
    catch (int n) { if (n != 42 || attempts != 1 || destroyed || live) return 4; }
    attempts = 0;
    try { make_one(); return 5; }
    catch (int n) { if (n != 42 || destroyed || live) return 6; }
    attempts = 0;
    try { nested_failure(); return 7; }
    catch (int n) { if (n != 42 || ready || destroyed || live) return 8; }
    attempts = stopped = 0;
    make_grid(0);
    if (attempts || destroyed || ready) return 9;
    make_grid(2);
    if (attempts != 4 || live || destroyed != 4321 || ready != 4) return 10;

    ready = 0;
    try { make_invalid(1); return 11; }
    catch (const std::bad_alloc &e) { if (!e.what()[0] || ready) return 12; }
    try { int *p = new int[3]{++ready, fail(), ++ready}; delete[] p; return 13; }
    catch (int n) { if (n != 23 || ready != 1) return 14; }
    try { int *p = new int(fail()); delete p; return 15; }
    catch (int n) { if (n != 23) return 16; }

    alignas(16) unsigned char buf[32] = {};
    initial = buf;
    try { new (initial, tag()) Placed(42); return 17; }
    catch (int n) { if (n != 42 || released != 1 || tag_calls != 1 || placements != 1 || wrong) return 18; }
    Placed *p = new (initial, tag()) Placed(0);
    if ((void *)p != initial || released != 1 || placements != 2 || tag_calls != 2 || wrong) return 19;
    p->~Placed();
    try { ::new (initial) Placed(23); return 20; }
    catch (int n) { if (n != 23 || released != 1 || placements != 2 || wrong) return 21; }
    return 0;
}
