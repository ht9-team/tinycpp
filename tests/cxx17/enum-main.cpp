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

int main() {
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
    Box<long long> a = {-1};
    Box<unsigned long long> b = {18446744073709551615ULL};
    return a.data >= 0 || b.data < 1;
}
