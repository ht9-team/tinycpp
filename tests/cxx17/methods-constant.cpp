struct Reading {
    int n;
    constexpr int plus(int x) const { return n + x; }
    constexpr int minus(int x) const { return n - x; }
    int runtime(int x) const { return x; }
};
using Reader = int (Reading::*)(int) const;
constexpr Reader choose(bool add) { return add ? &Reading::plus : &Reading::minus; }
constexpr Reader forward_reader(Reader p) { return p; }
constexpr Reader add = forward_reader(choose(true));
constexpr Reading data{40};
constexpr int apply(const Reading &r, Reader fn) { return (r.*fn)(2); }
constexpr int read_pointer(const Reading *r, Reader fn) { return (r->*fn)(2); }
constexpr int local(Reader fn) {
    Reader other = fn;
    if (other == nullptr) other = &Reading::plus;
    return (data.*other)(2);
}
static_assert(add == &Reading::plus && choose(false) != add);
static_assert(apply(data, add) == 42);
static_assert(read_pointer(&data, choose(false)) == 38);
static_assert(local(nullptr) == 42 && local(choose(false)) == 38);
static_assert((Reading{44}.*choose(false))(2) == 42);
struct Prefix { long prefix; };
struct Combined : Prefix, Reading {};
using CombinedReader = int (Combined::*)(int) const;
constexpr CombinedReader shifted = choose(true);
static_assert(shifted == &Reading::plus);
int main() {
    Combined c;
    c.prefix = 1;
    c.n = 40;
    if ((c.*shifted)(2) != 42 || c.prefix != 1) return 1;
    if (apply(data, choose(true)) != 42 || read_pointer(&data, add) != 42) return 2;
    return local(nullptr) != 42;
}
