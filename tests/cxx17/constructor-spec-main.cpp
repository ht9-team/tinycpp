#include "constructor-spec.h"

// Parentheses force value-initialization even for C++17 aggregates.
static_assert(noexcept(Constant()) && noexcept(SafeInit()));
static_assert(!noexcept(RiskyInit()) && !noexcept(Late()));
static_assert(noexcept(Strict()) && !noexcept(Relaxed()));
static_assert(noexcept(CopyBox()) && !noexcept(MoveBox()));
static_assert(noexcept(Batch()) && !noexcept(Derived()));

void transfer_specs(CopyBox &c, MoveBox &m, Derived &d, Batch &b, RiskyInit &r, Late &l) {
    static_assert(!noexcept(CopyBox(c)) && noexcept(CopyBox(static_cast<CopyBox &&>(c))));
    static_assert(noexcept(MoveBox(m)) && !noexcept(MoveBox(static_cast<MoveBox &&>(m))));
    static_assert(noexcept(Derived(d)) && !noexcept(Derived(static_cast<Derived &&>(d))));
    static_assert(!noexcept(Batch(b)) && noexcept(Batch(static_cast<Batch &&>(b))));
    // Neither transfer evaluates the potentially throwing member initializer.
    static_assert(noexcept(RiskyInit(r)) && noexcept(RiskyInit(static_cast<RiskyInit &&>(r))));
    static_assert(!noexcept(Late(l)) && !noexcept(Late(static_cast<Late &&>(l))));
}

struct Piece {
    int value = 0;
    Piece &operator=(const Piece &other) noexcept {
        safe_seed();
        value = other.value;
        return *this;
    }
    Piece &operator=(Piece &&other) {
        risky_seed();
        value = other.value;
        other.value = 0;
        return *this;
    }
};
struct Assigned {
    Piece part;
    Assigned &operator=(const Assigned &) = default;
    Assigned &operator=(Assigned &&) = default;
};
struct Explicit {
    Piece part;
    Explicit &operator=(const Explicit &) noexcept(false) = default;
    Explicit &operator=(Explicit &&) noexcept = default;
};

// Folding this call to 42 must preserve its exception specification.
constexpr int folded(bool known) { return known ? 42 : risky_seed(); }
int by_default(int n = folded(true)) noexcept { return n; }
static_assert(noexcept(by_default(1)) && !noexcept(by_default()));
struct Folded {
    int value = folded(true);
    Folded() = default;
};
struct Argument {
    int value;
    Argument(int n = risky_seed()) noexcept : value(n) {}
};
struct Omitted {
    Argument arg;
    Omitted() = default;
};
struct Inherited : Argument {
    using Argument::Argument;
    int stamp = safe_seed();
};
struct Additional : Argument {
    using Argument::Argument;
    RiskyMove extra;
};
static_assert(!noexcept(Folded()) && !noexcept(Omitted()));
static_assert(noexcept(Argument(1)) && !noexcept(Argument()));
static_assert(noexcept(Inherited(1)) && !noexcept(Additional(1)));

static int extra_checks() {
    trace = fault = 0;
    Assigned a, b;
    Explicit x, y;
    static_assert(noexcept(a = b) && !noexcept(a = static_cast<Assigned &&>(b)));
    static_assert(!noexcept(x = y) && noexcept(x = static_cast<Explicit &&>(y)));
    b.part.value = 19;
    a = b;
    if (trace != 7 || a.part.value != 19 || b.part.value != 19) return 10;
    fault = 8;
    try { a = static_cast<Assigned &&>(b); return 11; }
    catch (int code) { if (code != 108 || trace != 78 || b.part.value != 19) return 12; }
    trace = fault = 0;
    y.part.value = 23;
    x = y;
    x = static_cast<Explicit &&>(y);
    if (trace != 78 || x.part.value != 23 || y.part.value) return 13;

    trace = 0;
    Folded f;
    Omitted o;
    Inherited i(19);
    Additional j(23);
    if (trace != 874 || by_default() != 42 || f.value != 42 || o.arg.value != 42 || i.stamp != 42 ||
        i.value + j.value != 42 || j.extra.value != 42) return 14;
    trace = 0;
    fault = 8;
    try { Omitted missing; return 15; }
    catch (int code) { if (code != 108 || trace != 8) return 16; }
    fault = 4;
    try { Additional aborted(1); return 17; }
    catch (int code) { if (code != 104 || trace != 84) return 18; }
    return 0;
}

static bool check(int operation, bool throwing, int expected) {
    trace = 0;
    fault = throwing ? operation : 0;
    int result = 0;
    try {
        if (operation == 2) {
            CopyBox source;
            result = library_copy(source);
            if (source.part.value != 42) return false;
        } else if (operation == 4) {
            result = library_default();
        } else if (operation == 6) {
            MoveBox source;
            result = library_move(source);
            if (source.part.value != 0) return false;
        } else {
            RiskyInit source;
            source.value = 41;
            RiskyInit copy(source);
            RiskyInit moved(static_cast<RiskyInit &&>(copy));
            result = moved.value + 1;
        }
    } catch (int code) {
        return throwing && code == 100 + operation && trace == expected;
    }
    return !throwing && result == 42 && trace == expected;
}

int main() {
    if (!check(2, false, 12) || !check(2, true, 12)) return 1;
    if (!check(4, false, 4) || !check(4, true, 4)) return 2;
    if (!check(6, false, 46) || !check(6, true, 46)) return 3;
    if (!check(8, false, 8) || !check(8, true, 8)) return 4;

    trace = fault = 0;
    Batch b;
    b.items[1].value = 19;
    Batch copy(b);
    Batch moved(static_cast<Batch &&>(copy));
    if (trace != 112233 || moved.items[0].value != 42 || moved.items[1].value != 19) return 5;
    if (copy.items[0].value || copy.items[1].value || b.items[1].value != 19) return 6;

    trace = 0;
    Derived original;
    Derived duplicate(original);
    if (trace != 45 || duplicate.value != 42) return 7;
    trace = 0;
    Late late;
    late.value = 19;
    Late saved(late);
    Late last(static_cast<Late &&>(saved));
    if (trace != 7 || last.value != 19) return 8;

    trace = 0;
    Constant constant;
    SafeInit safe;
    Strict strict;
    Relaxed relaxed;
    if (trace != 787 || constant.value != 42 || safe.value != 42 ||
        strict.value != 42 || relaxed.value != 42) return 9;
    return extra_checks();
}
