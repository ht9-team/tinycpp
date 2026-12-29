#include "function-types.h"
#include <type_traits>

template<class... T> using Callback = int (*)(T...);
static_assert(std::is_same_v<Signature<int>::type, int()>);
static_assert(std::is_same_v<Signature<int>::varargs, int(...)>);
static_assert(std::is_same_v<Signature<int, long, float>::refs, int(const long &, float const &)>);
static_assert(std::is_same_v<Variadic, int(int, ...)>);
static_assert(std::is_same_v<Callback<int>, Unary *>);
static_assert(std::is_same_v<Unary, int(const int)>);
static_assert(std::is_same_v<Safe, int(int) noexcept(true)>);
static_assert(std::is_same_v<Unary, int(int) noexcept(false)>);
static_assert(!std::is_same_v<Unary, Safe>);
static_assert(!std::is_same_v<Unary, Unary *>);
static_assert(!std::is_same_v<int(int &), int(int &&)>);
static_assert(!std::is_same_v<int(int &), int(const int &)>);
static_assert(!std::is_same_v<int(float), int(double)>);
static_assert(!std::is_same_v<int(int), int(int, ...)>);
static_assert(std::is_same_v<std::remove_pointer_t<Safe *>, Safe>);
static_assert(std::is_function_v<Safe> && !std::is_function_v<Safe *>);
static_assert(!std::is_function_v<Unary &> && std::is_pointer_v<Unary *>);
static_assert(!std::is_trivial_v<Unary> && std::is_trivial_v<Unary *>);

int plus_one(int x) { return x + 1; }
int plus_two(int x) noexcept { return x + 2; }
int add(int &x, const int &y) { x += y; return x; }
double product(int n, double x) { return n * x; }
int first(int n, ...) { return n; }

int last;
void record(int n) { last = n; }
struct Callbacks { int (*items[2])(int); };
Callbacks handlers = {{plus_one, &plus_two}};
int (*const fixed)(int) = &plus_one;
struct Data { int x; int y; };
Data global_data = {19, 23};
int *delta = &global_data.y;
const char *label = "ok";
static_assert(std::is_same_v<decltype(plus_one), Unary>);
static_assert(std::is_same_v<decltype(&plus_one), Unary *>);
static_assert(std::is_same_v<decltype((plus_one)), Unary &>);
static_assert(std::is_same_v<decltype(*fixed), int (&)(int)>);
static_assert(std::is_same_v<decltype(fixed), int (*const)(int)>);
int main() {
    Unary *p = plus_one;
    Safe *q = plus_two;
    if (apply(p, 41) != 42 || apply(q, 39) != 42) return 1;
    if (twice(p, q, 39) != 42) return 2;
    int n = 22;
    if (adjust(add, n) != 42 || n != 42) return 3;
    if (mix(product, 10.5) != 42.0 || vararg(first) != 42) return 4;
    Callback<int> step = q;
    if (step(40) != 42) return 5;
    if (indirect(&plus_one, 41) != 42 || by_name(plus_one, 41) != 42) return 6;
    if (by_ref(plus_one, 41) != 42 || by_ref(*p, 41) != 42) return 7;
    if (operations[1](40) != 42 || select_step(0)(41) != 42) return 8;
    if (handlers.items[0](41) != 42 || handlers.items[1](40) != 42) return 9;
    if (indirect(fixed, 41) != 42 || (*fixed)(41) != 42) return 10;
    int (&alias)(int) = plus_one;
    auto &again = alias;
    if (again(41) != 42 || &alias != p) return 11;
    notify(record, 42);
    if (last != 42 || global_data.x + *delta != 42 || label[1] != 'k') return 12;
    return 0;
}
