#pragma once

extern unsigned long events;
extern int throw_at;
void note(int digit) noexcept;
void finish(int digit);

struct Quiet { ~Quiet() { note(1); } };
struct Risk {
    int id = 2;
    ~Risk() noexcept(false);
};

struct Inner { Quiet first; Risk last; };
struct Nested { Inner inner; };
struct Early {
    ~Early() { finish(4); }
    Quiet first;
    Risk last;
};
struct Outside {
    ~Outside();
    Quiet first;
    Risk last;
};
struct Defaulted {
    ~Defaulted() = default;
    Quiet first;
    Risk parts[2];
};
struct LateDefault {
    ~LateDefault();
    Risk part;
};
struct FromBase : Risk {
    Quiet part;
    ~FromBase() { note(6); }
};
struct References {
    Risk &ref;
    Risk *ptr;
    References(Risk &item) : ref(item), ptr(&item) {}
    ~References() {}
};
struct Strict {
    Risk part;
    ~Strict() noexcept { note(5); }
};
struct Relaxed {
    Quiet part;
    ~Relaxed() noexcept(false) { finish(8); }
};

template<class T> struct Envelope {
    ~Envelope() { note(5); }
    T part;
};
using QuietBox = Envelope<Quiet>;
using RiskBox = Envelope<Risk>;

struct VirtualRoot {
    virtual ~VirtualRoot();
    Risk part;
};
struct VirtualChild : VirtualRoot { Quiet last; };
struct Narrow : VirtualRoot { ~Narrow() noexcept override {} };

// Only the most-derived object destroys the shared virtual base. Neither
// direct base's explicit noexcept can hide that base from Join's deduction.
struct DirectVirtual : virtual Risk { ~DirectVirtual() {} };
struct Left : virtual Risk { ~Left() noexcept { note(7); } };
struct Right : virtual Risk { ~Right() noexcept { note(8); } };
struct Join : Left, Right { ~Join() { note(6); } };

enum Scenario {
    Implicit, InClass, OutOfLine, ArrayMember, Late, Base, Specialization,
    VirtualDelete, SharedBase, ExplicitSafe, ExplicitThrow
};
void exercise(Scenario which);
VirtualRoot *make_child();
