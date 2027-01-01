#include "constructor-spec.h"

int trace, fault;
static void mark(int digit) noexcept { trace = trace * 10 + digit; }
static void probe(int digit) {
    mark(digit);
    if (fault == digit) throw 100 + digit;
}

RiskyCopy::RiskyCopy() noexcept : value(42) { mark(1); }
RiskyCopy::RiskyCopy(const RiskyCopy &other) : value(other.value) { probe(2); }
RiskyCopy::RiskyCopy(RiskyCopy &&other) noexcept : value(other.value) {
    mark(3);
    other.value = 0;
}
RiskyMove::RiskyMove() : value(42) { probe(4); }
RiskyMove::RiskyMove(const RiskyMove &other) noexcept : value(other.value) { mark(5); }
RiskyMove::RiskyMove(RiskyMove &&other) : value(other.value) {
    probe(6);
    other.value = 0;
}
int safe_seed() noexcept { mark(7); return 42; }
int risky_seed() { probe(8); return 42; }

Late::Late() = default;
Late::Late(const Late &) = default;
Late::Late(Late &&) = default;

int library_copy(const CopyBox &source) {
    CopyBox target(source);
    return target.part.value;
}
int library_move(MoveBox &source) {
    MoveBox target(static_cast<MoveBox &&>(source));
    return target.part.value;
}
int library_default() {
    Derived target;
    return target.value;
}
