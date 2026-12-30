#include "exception-objects.h"
int alive, destroyed, copied, moved, misplaced, trace;
Pinned::Pinned(int n) : self(this), value(n) {
    if (n < 0) throw 71;
    ++alive;
}
Pinned::~Pinned() {
    if (self != this) ++misplaced;
    --alive;
    ++destroyed;
}
PacketError::PacketError(int v) : n(v) { ++alive; }
PacketError::PacketError(const PacketError &other) : n(other.n) {
    if (n < 0) throw 72;
    ++alive;
    ++copied;
}
PacketError::PacketError(PacketError &&other) : n(other.n) {
    ++alive;
    ++moved;
    other.n = -1;
}
PacketError::~PacketError() { --alive; ++destroyed; }
struct Hidden : Reason {
    int read() const override { return 42; }
    ~Hidden() override { trace = trace * 10 + 2; }
};
Pinned make_pinned(int value) { return Pinned(value); }
void throw_pinned(int value) { throw make_pinned(value); }
void throw_local() { PacketError local(40); throw local; }
void throw_copy(const PacketError &p) { throw p; }
void throw_hidden() { throw Hidden(); }
int translate(int n) try {
    if (n == 1) throw 41;
    if (n) throw 2.5;
    return 42;
} catch (int error) {
    return error + n;
} catch (...) {
    return 40 + n;
}
