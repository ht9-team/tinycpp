#include "destructor-spec.h"

template Envelope<Risk>::~Envelope();
template Envelope<Quiet>::~Envelope() noexcept;

unsigned long events;
int throw_at;
void note(int digit) noexcept { events = events * 10 + digit; }
void finish(int digit) {
    note(digit);
    if (throw_at == digit) {
        throw_at = 0;
        throw 100 + digit;
    }
}

Risk::~Risk() noexcept(false) { finish(id); }
Outside::~Outside() { finish(3); }
LateDefault::~LateDefault() = default;
VirtualRoot::~VirtualRoot() { note(7); }
VirtualRoot *make_child() { return new VirtualChild; }

void exercise(Scenario which) {
    if (which == Implicit) {
        Nested object;
    } else if (which == InClass) {
        Early object;
    } else if (which == ArrayMember) {
        Defaulted object;
        object.parts[1].id = 3;
    } else if (which == Base) {
        FromBase object;
    } else if (which == Specialization) {
        RiskBox object;
    } else if (which == SharedBase) {
        Join object;
    } else if (which == ExplicitSafe) {
        Strict object;
    } else if (which == ExplicitThrow) {
        Relaxed object;
    }
}
