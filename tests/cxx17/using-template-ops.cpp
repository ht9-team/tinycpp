#include <tuple>

struct Storage {
    int x;
    int y;
protected:
    template<class T> int operator+(T n) const { return x + n; }
    template<class T> int operator()(T n) const { return x - n; }
    template<class T> int &operator[](T n) { return n ? y : x; }
    template<unsigned long I> int &get() & { return I ? y : x; }
    template<unsigned long I> const int &get() const & { return I ? y : x; }
};
struct View : Storage {
    using Storage::operator+, Storage::operator(), Storage::operator[], Storage::get;
    int operator()(int n) const { return x + n; }
    template<class T> int operator+(T *p) const { return y + *p; }
};
template<> struct std::tuple_size<View> { static constexpr unsigned long value = 2; };
template<> struct std::tuple_size<const View> { static constexpr unsigned long value = 2; };
template<unsigned long I> struct std::tuple_element<I, View> { using type = int; };
template<unsigned long I> struct std::tuple_element<I, const View> { using type = const int; };
struct Overload {
    template<class T> int operator()(T *p) const { return *p + 2; }
};
template<class... F> struct Visit : F... { using F::operator()...; };
int main() {
    View v{};
    v[0] = 40;
    v[1L] = 21;
    int n = 21;
    if (v + 2 != 42 || v + &n != 42 || v(2) != 42 || v(-2L) != 42) return 1;
    if (v.operator()<int>(-2) != 42 || v.operator+<int>(2) != 42) return 2;
    int (Storage::*add)(long) const = &View::operator+;
    if ((v.*add)(2) != 42) return 3;
    auto &[a, b] = v;
    a += 2;
    b *= 2;
    const auto &[p, q] = v;
    if (p != 42 || q != 42 || &p != &v.x || &q != &v.y) return 4;
    auto any = [](auto x) { return x + 1; };
    Visit<Overload, decltype(any)> select{Overload{}, any};
    n = 40;
    return select(&n) != 42 || select(41) != 42;
}
