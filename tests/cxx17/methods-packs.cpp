#include <type_traits>

struct Meter {
    int n;
    int add(int x) const & noexcept { return n + x; }
    int sub(int x) && { return n - x; }
    int set(int x) & { return n = x; }
    int &ref() & { return n; }
    int count(int x, ...) const { return x; }
};

template<class...> struct Parts {};
template<class> struct Info { static constexpr int tag = -1; };
template<class C, class R, class... A, bool B>
struct Info<R(C::*)(A...) const & noexcept(B)> {
    using owner = C;
    using result = R;
    using args = Parts<A...>;
    static constexpr bool safe = B;
    static constexpr int tag = 1;
};
template<class R, class C, class... A>
struct Info<R(C::*)(A...) &&> {
    using owner = C;
    static constexpr int tag = 2;
};
using Add = Info<decltype(&Meter::add)>;
using Sub = Info<decltype(&Meter::sub)>;
static_assert(Add::tag == 1 && Add::safe && Sub::tag == 2);
static_assert(std::is_same_v<Add::owner, Meter> && std::is_same_v<Sub::owner, Meter>);
static_assert(std::is_same_v<Add::result, int> && std::is_same_v<Add::args, Parts<int>>);
static_assert(Info<decltype(&Meter::set)>::tag == -1 && Info<int Meter::*>::tag == -1);

template<class X, class Y, class... P> struct Bundle {
    using second = Y;
    static constexpr int count = sizeof...(P);
};
static_assert(Bundle<int, long>::count == 0 && Bundle<int, long, int, char>::count == 2);
static_assert(std::is_same_v<Bundle<int, long &, int>::second, long &>);

template<class C, class R, class... A, bool B>
R invoke(const C &m, R(C::*p)(A...) const & noexcept(B), A... xs) noexcept(B) {
    return (m.*p)(xs...);
}
template<class C, class R, class... A>
R read(C &m, R(C::*p)(A...) &, A... xs) { return (m.*p)(xs...); }
template<class R, class C, class... A> int kind(R(C::*)(A...) &) { return 1; }
template<class R, class C, class... A> int kind(R(C::*)(A...) &&) { return 2; }
template<class R, class C, class... A> int kind(R(C::*)(A...) const & noexcept) { return 3; }
template<class R, class... A> int arity(R(Meter::*)(A..., ...) const) { return sizeof...(A); }

struct Safe { static constexpr bool value = true; };
struct Unsafe { static constexpr bool value = false; };
struct Dynamic { static bool value; };
struct Missing {};
template<class T> int choose(void() noexcept(T::value)) { return 1; }
template<class T> int choose(...) { return 2; }
void normal() {}
void safe() noexcept {}
int direct(void(), int(int, ...)) { return 42; }
int va(int x, ...) { return x; }
template<class R, class... A> int arity(R(*)(A..., ...)) { return sizeof...(A); }

int main() {
    Meter m{20};
    static_assert(noexcept(invoke(m, &Meter::add, 22)));
    if (invoke(m, &Meter::add, 22) != 42 || invoke<Meter, int, int>(m, &Meter::add, 2) != 22) return 1;
    read(m, &Meter::ref) += 22;
    if (m.n != 42 || read(m, &Meter::set, 40) != 40 || m.n != 40) return 2;
    if (kind(&Meter::set) != 1 || kind(&Meter::sub) != 2 || kind(&Meter::add) != 3) return 3;
    if (arity(&Meter::count) != 1 || arity(va) != 1) return 4;
    if (choose<Safe>(safe) != 1 || choose<Safe>(normal) != 2 || choose<Unsafe>(normal) != 1) return 5;
    if (choose<Missing>(nullptr) != 2 || choose<Dynamic>(nullptr) != 2 || choose<Safe>(nullptr) != 1) return 6;
    return direct(normal, va) != 42;
}
