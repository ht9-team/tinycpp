#include <tuple>
#include <type_traits>

int order;
struct Entry {
    int value;
    template<unsigned long I> int &get() {
        order = 10 * order + 1 + I;
        return value;
    }
};
template<> struct std::tuple_size<Entry> { static constexpr unsigned long value = 2; };
template<unsigned long I> struct std::tuple_element<I, Entry> { using type = int; };

Entry original{21};
auto [one, two] = original;
int &alias = one;
int initial = two;
int *saved = &one;
namespace nested {
auto &[left, right] = original;
}
static_assert(std::is_same_v<decltype(one), int>);
static_assert(std::is_same_v<decltype((one)), int &>);
static_assert(std::is_same_v<decltype(alias), int &>);

struct Reading {
    int value;
    template<unsigned long I> int get() { return value + I; }
};
template<> struct std::tuple_size<Reading> { static constexpr unsigned long value = 2; };
template<unsigned long I> struct std::tuple_element<I, Reading> { using type = int; };
Reading sample{20};
auto [low, high] = sample;

int check(int expected) {
    static int &ref = one;
    static int snapshot = two;
    static int *pointer = &two;
    return &ref != saved || snapshot != 22 || pointer != saved || ref != expected;
}

int main() {
    if (order != 1212 || initial != 21 || &one != &two || &one == &original.value) return 1;
    if (&alias != saved || &two != saved || &nested::left != &original.value) return 2;
    ++alias;
    if (check(22) || two != 22 || nested::right != 21) return 3;
    ++one;
    if (check(23) || initial != 21) return 4;
    ++nested::right;
    if (original.value != 22 || nested::left != 22) return 5;
    ++low;
    return low + high != 42 || &low == &high || sample.value != 20;
}
