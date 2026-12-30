#include "methods.h"
#include <type_traits>
template<auto F> struct Tag {};
static_assert(!std::is_same_v<Tag<&Counter::add>, Tag<&Counter::subtract>>);
constexpr Operation fixed = &Counter::add;
static_assert(std::is_same_v<Tag<fixed>, Tag<&Counter::add>>);
template<auto F> int invoke(Counter &c) { return (c.*F)(22); }
template<int (Counter::*F)(int)> int run(Counter &c) {
    if constexpr (F != nullptr) return (c.*F)(2);
    else return 0;
}
struct Overload {
    int value(int x) { return x; }
    int value(int x) const noexcept { return x + 2; }
    int value(double) const { return 0; }
};
using Read = int (Overload::*)(int) const noexcept;
using Write = int (Overload::*)(int);
int read(const Overload &o, Read fn) { return (o.*fn)(40); }
int main() {
    Counter c{20};
    if (invoke<fixed>(c) != 42 || run<&Counter::subtract>(c) != 18 || run<nullptr>(c)) return 1;
    Overload o;
    Read selected = &Overload::value;
    Write other = static_cast<Write>(&Overload::value);
    if ((o.*selected)(40) != 42 || (o.*other)(42) != 42) return 2;
    if (read(o, &Overload::value) != 42) return 3;
    return 0;
}
