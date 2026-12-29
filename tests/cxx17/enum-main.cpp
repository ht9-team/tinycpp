#include "enum.h"
template <typename T> struct Box { T data; };
constexpr auto high = Flag::high;
static_assert(sizeof(Code) == 1 && sizeof(Status) == 4);
static_assert(sizeof(Flag) == 8 && Flag::high > Flag::low);
static_assert(static_cast<int>(Status::done) == 7);
static_assert(static_cast<Code>(251) == Code::next);
int main() {
    if (Status s = advance(Status::start); s != Status::ok) return 1;
    if (result(advance(Status::ok)) != 7 || result(Status::start) != -1) return 2;
    if (result(Code::next) != 251 || result(Code::ok) != 250) return 3;
    if (flip(high) != Flag::low || flip(Flag::low) != high) return 4;
    Box<long long> a = {-1};
    Box<unsigned long long> b = {18446744073709551615ULL};
    return a.data >= 0 || b.data < 1;
}
