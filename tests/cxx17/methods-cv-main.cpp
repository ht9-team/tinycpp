#include "methods-cv.h"
#include <type_traits>

using Row = int[3];
using Read = int (Gauge::*)() const volatile;
static_assert(std::is_same_v<volatile Row, volatile int[3]>);
static_assert(std::is_same_v<std::remove_const_t<const volatile Row>, volatile Row>);
static_assert(std::is_same_v<std::remove_cv_t<const volatile Row>, Row>);
static_assert(std::is_same_v<int(volatile int), int(int)>);
static_assert(!std::is_same_v<int(volatile int &), int(int &)>);
static_assert(!std::is_same_v<Read, int (Gauge::*)() const>);
static_assert(std::is_same_v<unsigned volatile long int, volatile unsigned long>);
static_assert(std::is_same_v<decltype(&Gauge::peek), Read>);
static_assert(std::is_same_v<decltype(&Gauge::add), Update>);

template<class T> struct Flags { static constexpr int id = 0; };
template<class T> struct Flags<const T> { static constexpr int id = 1; };
template<class T> struct Flags<volatile T> { static constexpr int id = 2; };
template<class T> struct Flags<const volatile T> { static constexpr int id = 3; };
static_assert(Flags<int>::id == 0 && Flags<const int>::id == 1);
static_assert(Flags<volatile int>::id == 2 && Flags<volatile const int>::id == 3);
template<class T> int inspect(T &) { return Flags<T>::id; }
template<class T> int by_value(T) { return Flags<T>::id; }
template<class R, class C, class... A> int kind(R(C::*)(A...) const volatile) { return 1; }
template<class R, class C, class... A> int kind(R(C::*)(A...) volatile & noexcept) { return 2; }

struct BaseCV { virtual int get() const volatile { return 1; } };
struct ChildCV : BaseCV { int get() volatile const override { return 42; } };
int via_base(const volatile BaseCV &b) { return b.get(); }

int main() {
    Gauge g{20};
    const Gauge &c = g;
    volatile Gauge &v = g;
    const volatile Gauge &cv = v;
    static_assert(std::is_same_v<decltype((cv.value)), const volatile int &>);
    if (g.mode() != 1 || c.mode() != 2 || v.mode() != 3 || cv.mode() != 4) return 1;
    if (route(g.value) != 1 || route(c.value) != 2 || route(v.value) != 3 || route(cv.value) != 4) return 2;
    if (inspect(cv.value) != 3 || inspect(v.value) != 2 || by_value(v.value) != 0) return 3;
    auto copy = v.value;
    auto &ref = v.value;
    volatile auto local = copy;
    static_assert(std::is_same_v<decltype(copy), int>);
    static_assert(std::is_same_v<decltype(ref), volatile int &>);
    static_assert(std::is_volatile_v<decltype(local)>);
    if (read_pair(&ref, &local) != 40 || increment(local) != 21) return 4;
    int *p = &g.value;
    volatile int *const *nested = &p;
    if (**nested != 20) return 5;
    if (update(v, &Gauge::add, 22) != 42 || cv.peek() != 42) return 6;
    if (kind(&Gauge::peek) != 1 || kind(&Gauge::add) != 2) return 7;
    int Gauge::*member = &Gauge::value;
    static_assert(std::is_same_v<decltype((v.*member)), volatile int &>);
    v.*member = 17;
    if (cv.peek() != 17) return 8;
    ChildCV child;
    return via_base(child) != 42;
}
