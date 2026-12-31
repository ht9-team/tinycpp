#include <type_traits>
template<class... F> struct Visit : F... { using F::operator()...; };

int main() {
    int n = 40, m = 2;
    long wide = 2;
    auto load = [](auto *p) noexcept -> decltype(auto) { return (*p); };
    static_assert(std::is_same_v<decltype(load(&n)), int &>);
    static_assert(noexcept(load(&n)));
    int &(*alias)(int *) noexcept = load;
    alias(&n) += m;
    if (&load(&n) != &n || n != 42) return 1;
    auto read = [](const auto *p) { return *p; };
    int data[] = {42, 12};
    if (read(data) != 42 || read(&wide) != 2) return 2;
    auto sum = [](const auto *... p) { return (0 + ... + *p); };
    if (sum() != 0 || sum(&m, &wide, &n) != 46) return 3;
    auto reset = [](auto *&p) { p = nullptr; };
    int *ptr = &n;
    reset(ptr);
    if (ptr) return 4;
    auto by_value = [](auto) { return 7; };
    auto by_pointer = [](auto *p) { return *p; };
    auto by_const = [](const auto *p) { return *p + 1; };
    const int c = 41;
    Visit<decltype(by_value), decltype(by_pointer), decltype(by_const)> visit{by_value, by_pointer, by_const};
    if (visit(42) != 7 || visit(&n) != 42 || visit(&c) != 42 || visit(nullptr) != 7) return 5;
    auto write = [](auto &x) -> decltype(auto) { return (x); };
    auto many = [](auto... xs) { return sizeof...(xs); };
    Visit<decltype(many), decltype(write)> refs{many, write};
    if (&refs(n) != &n || refs(1) != 1) return 6;
    int total = 0;
    auto count = [&total](volatile auto *p) { return total += *p; };
    volatile int source = 21;
    if (count(&source) != 21 || count.operator()(&source) != 42) return 7;
    return 0;
}
