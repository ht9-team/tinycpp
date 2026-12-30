#include "enum.h"
Status advance(Status s) {
    return s == Status::start ? Status::ok : Status::done;
}
int result(Status s) {
    switch (s) {
        case Status::start: return -1;
        case Status::ok: return 0;
        default: return 7;
    }
}
int result(Code c) { return static_cast<int>(c); }
Flag flip(Flag f) { return f == Flag::high ? Flag::low : Flag::high; }
Switch toggle(Switch s) { return Switch{!static_cast<bool>(s)}; }

namespace wire::rx {
    int sum(Code a, Code b) { return static_cast<int>(a) + static_cast<int>(b); }
    Bit operator|(Bit a, Bit b) {
        return static_cast<Bit>(static_cast<int>(a) | static_cast<int>(b));
    }
    int mixed(const Code &a, const Code &b, Bit bit) {
        return sum(a, b) + static_cast<int>(bit);
    }
}
namespace wire::tx {
    int sum(Code a, Code b) { return static_cast<int>(a) + static_cast<int>(b); }
}
int route(wire::rx::Code a, wire::tx::Code b, wire::rx::Code c) {
    return wire::rx::sum(a, c) + static_cast<int>(b);
}
int route(wire::tx::Code a, wire::rx::Code b, wire::tx::Code c) {
    return wire::tx::sum(a, c) - static_cast<int>(b);
}

int classify(Mode mode) { return mode; }
int classify(int n) { return n + 1; }
int promoted(unsigned char n) { return n + 1; }
int promoted(int n) { return n + 2; }
wire::rx::Temp read_temp(wire::rx::Temp t) {
    return t == wire::rx::mild ? wire::rx::cold : t;
}

int classify(Legacy value) { return value + 2; }
int classify(Counter value) { return value == past_edge ? 21 : 22; }
Threshold opposite(Threshold n) { return n == upper ? below_zero : upper; }
namespace transfer {
    State next(State n) { return n == waiting ? ready : waiting; }
}
