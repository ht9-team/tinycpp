#pragma once

extern int trace, fault;
int safe_seed() noexcept;
int risky_seed();

// Opposite signatures make it observable which overload a wrapper selects.
struct RiskyCopy {
    int value;
    RiskyCopy() noexcept;
    RiskyCopy(const RiskyCopy &);
    RiskyCopy(RiskyCopy &&) noexcept;
};
struct RiskyMove {
    int value;
    RiskyMove();
    RiskyMove(const RiskyMove &) noexcept;
    RiskyMove(RiskyMove &&);
};

template<class T> struct Box {
    Box() = default;
    Box(const Box &) = default;
    Box(Box &&) = default;
    T part;
};
using CopyBox = Box<RiskyCopy>;
using MoveBox = Box<RiskyMove>;

struct Derived : RiskyMove {
    Derived() = default;
    Derived(const Derived &) = default;
    Derived(Derived &&) = default;
};
struct Batch {
    static constexpr int count = 2;
    RiskyCopy items[count];
    Batch() = default;
    Batch(const Batch &) = default;
    Batch(Batch &&) = default;
};

struct Constant {
    static constexpr int seed = 42;
    int value = seed;
    Constant() = default;
};
struct SafeInit {
    int value = safe_seed();
    SafeInit() = default;
};
struct RiskyInit {
    int value = risky_seed();
    RiskyInit() = default;
    RiskyInit(const RiskyInit &) = default;
    RiskyInit(RiskyInit &&) = default;
};
struct Strict {
    int value = risky_seed();
    Strict() noexcept = default;
};
struct Relaxed {
    int value = safe_seed();
    Relaxed() noexcept(false) = default;
};
struct Late {
    int value = safe_seed();
    Late();
    Late(const Late &);
    Late(Late &&);
};

int library_copy(const CopyBox &source);
int library_move(MoveBox &source);
int library_default();
