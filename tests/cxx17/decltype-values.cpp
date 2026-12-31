#include <type_traits>

int probes, effects;
int choose() { ++probes; return 0; }
int next() { ++effects; return 21; }
struct Item {
    int n;
    int add(int x) const noexcept { return n + x; }
    static int scale(int x) { return 2 * x; }
    static constexpr int step = 2;
};
Item item(int);
template<class T> auto adjust(T value) {
    return decltype(value){value.n + decltype(value)::step};
}
int main() {
    Item a = decltype(item(choose())){40};
    int decltype(a)::*field = &decltype(a)::n;
    int (decltype(item(0))::*call)(int) const noexcept = &decltype(a)::add;
    static_assert(std::is_same_v<decltype(field), int Item::*>);
    static_assert(std::is_same_v<decltype(call), int (Item::*)(int) const noexcept>);
    if (a.*field != 40 || (a.*call)(2) != 42 || adjust(a).n != 42) return 1;
    int n = decltype(choose())(next());
    int &alias = decltype((n))(n);
    alias += 19;
    if (&alias != &n || n != 40 || effects != 1 || probes != 0) return 2;
    auto x = decltype(n){42};
    if (x != 42 || decltype(a)::scale(21) != 42) return 3;
    if (decltype(a){42}.n != 42 || decltype(a)(a).add(2) != 42) return 4;
    return probes || effects != 1;
}
