#include "enum.h"
template <typename T> struct Box { T data; };
constexpr auto high = Flag::high;
static_assert(sizeof(Code) == 1 && sizeof(Status) == 4);
static_assert(sizeof(Flag) == 8 && Flag::high > Flag::low);
static_assert(static_cast<int>(Status::done) == 7);
static_assert(static_cast<Code>(251) == Code::next);
static_assert(__cpp_enumerator_attributes == 201411L);
static_assert(initial == Code::ok && answer == Opaque::value);
static_assert(sizeof(Switch) == 1 && Switch{1} == Switch::on);
static_assert(Code{old_code} == initial && Code{255} > Code::next);
struct Message {
    unsigned char raw;
    Code value{raw};
    Code fallback{250};
};
Code from_byte(unsigned char n) { Code c{n}; return c; }

namespace input = wire::rx;
using Receive = wire::rx::Code;
enum wire::rx::Code receive_code{40};
using wire::rx::Bit;
template<Receive V> struct RxValue { static constexpr Receive value = V; };
template<auto V> struct EnumValue { static constexpr auto value = V; };
static_assert(RxValue<Receive::high>::value == wire::rx::Code{40});
static_assert(EnumValue<wire::tx::Code::high>::value == wire::tx::Code::high);
static_assert(EnumValue<wire::rx::Code{2}>::value == Receive{2});
static_assert(EnumValue<2>::value == 2);
static_assert(Receive::next == input::Code{41});
static_assert(flags::low == 10 && wire::tx::Code::low == wire::tx::Code{-1});
Switch as_switch(int n) { return Switch{static_cast<bool>(n)}; }
constexpr Mode preferred{41};
static_assert(preferred == Mode::safe_mode && next_mode == 42);
static_assert(Mode::off_mode == 0 && (safe_mode ? safe_mode : 1) == 41);
static_assert(high_bit > 0 && (high_bit >> 31) == 1);
static_assert(EnumValue<safe_mode>::value == preferred);
static_assert(wire::rx::cold == -3 && wire::rx::Temp::mild == 12);
static_assert(__is_enum(Legacy) && __is_enum(decltype(transfer::first)));
static_assert(transfer::second == 43 && Legacy::old_code == 250);
static_assert(Counter::past_edge == 2147483648U && sizeof(Threshold) == 8);
int main() {
    if (classify(old_code) != 252 || classify(+old_code) != 251) return 20;
    if (classify(past_edge) != 21 || classify(Counter::edge) != 22) return 21;
    if (opposite(upper) != -1 || opposite(below_zero) != 4294967296UL) return 22;
    if (transfer::next(transfer::waiting) != transfer::State::ready) return 23;
    if (as_switch(256) != Switch::on || as_switch(-2) != Switch::on || as_switch(0) != Switch::off) return 19;
    Mode mode{42};
    if (classify(mode) != 42 || classify(+mode) != 43) return 14;
    if (promoted(preferred) != 42 || promoted(+preferred) != 43) return 15;
    if (read_temp(wire::rx::Temp::mild) != -3) return 16;
    Size mask = high_bit;
    if ((mask >> 31) != 1 || mask <= 0) return 17;
    if (classify(true ? mode : safe_mode) != 42) return 18;
    enum wire::rx::Code a = wire::rx::Code::high;
    if (a != receive_code) return 13;
    auto b = wire::tx::Code::high;
    Receive c{input::Code::low};
    if (wire::rx::sum(a, c) != 41 || wire::tx::sum(b, b) != 4) return 9;
    if (route(a, b, c) != 43 || route(b, a, b) != -36) return 10;
    if (input::mixed(a, c, Bit::first) != 42) return 11;
    if ((Bit::first | Bit::second) != Bit{3}) return 12;
    constexpr Code empty = {};
    constexpr Code max{255,};
    static constexpr Code fixed{250};
    Code copy = {initial};
    Code other{copy};
    Message m{251};
    if (m.value != Code::next || m.fallback != initial || other != fixed) return 5;
    if (empty != Code{} || static_cast<int>(max) != 255 || from_byte(250) != initial) return 6;
    if (toggle(Switch::on) != Switch::off || toggle(Switch::off) != Switch::on) return 7;
    if (result(Code{251}) != 251 || result(initial) != 250) return 8;
    if (Status s = advance(Status::start); s != Status::ok) return 1;
    if (result(advance(Status::ok)) != 7 || result(Status::start) != -1) return 2;
    if (result(Code::next) != 251 || result(Code::ok) != 250) return 3;
    if (flip(high) != Flag::low || flip(Flag::low) != high) return 4;
    Box<long long> negative = {-1};
    Box<unsigned long long> largest = {18446744073709551615ULL};
    return negative.data >= 0 || largest.data < 1;
}
