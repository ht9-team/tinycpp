// Imports retain the declaring class and adjust this to the selected base.
struct Pad { long padding; };
template<class T> struct Source {
protected:
    operator T() const { return static_cast<T>(sizeof(T)); }
};
template<class... T> struct Values : private Source<T>... {
    using Source<T>::operator T...;
};
static_assert(sizeof(Values<>) == 1);

struct Integer {
    using result = int *;
    int value;
    operator int *() { return &value; }
};
struct Wide {
    using result = long *;
    long value;
    operator long *() { return &value; }
};
template<class... Base> struct Pointers : private Base... {
    using Base::operator typename Base::result...;
};

struct Locked {
protected:
    int value;
    operator int &() { return value; }
    explicit operator bool() const { return value != 0; }
};
class First : private Pad, private Locked {
protected:
    using Locked::operator int &, Locked::operator bool;
};
struct Open : private First {
    using First::operator int &, First::operator bool;
};
struct Visitor : Open {};
int calls;
Visitor &visit(Visitor &item) { ++calls; return item; }

template<class T> struct Slot {
    T value;
    operator const T &() const;
    explicit operator bool() const;
};
template<class U> Slot<U>::operator const U &() const { return value; }
template<class U> Slot<U>::operator bool() const { return value != 0; }

struct Number {
protected:
    int n;
    operator int() const { return n; }
    int operator+(int x) const { return n + x; }
    int operator+(long) const { return -1; }
    int operator-() const { return -n; }
};
struct Arithmetic : Pad, Number {
    using Number::operator int, Number::operator+, Number::operator-;
    void set(int x) { n = x; }
    int operator+(long x) const { return n - x; }
    int qualified() const { return Number::operator+(2); }
};
struct Small {
    int operator+(int x) const { return x + 1; }
    bool operator<(int x) const { return x > 1; }
};
struct Large {
    int operator+(long x) const { return x + 2; }
    bool operator<(long x) const { return x > 2; }
};
template<class... T> struct Combine : T... {
    using T::operator+...;
    using T::operator<...;
};
using Both = Combine<Small, Large>;

int main() {
    Values<int, long, char> values;
    int i = values;
    long l = values;
    char c = values;
    if (i != 4 || l != 8 || c != 1 || values.operator long() != 8) return 1;
    Pointers<Integer, Wide> ptrs{};
    int *a = ptrs;
    long *b = ptrs;
    *a = 19;
    *b = 23;
    if (*a + *b != 42 || ptrs.operator int *() != a) return 2;
    Visitor v{};
    int &ref = visit(v);
    ref = 42;
    const Visitor &cv = v;
    if (calls != 1 || !cv || v.operator int &() != 42) return 3;
    Arithmetic x{};
    x.set(40);
    int (Number::*read)() const = &Arithmetic::operator int;
    int (Number::*add)(int) const = &Arithmetic::operator+;
    int (Arithmetic::*subtract)(long) const = &Arithmetic::operator+;
    if ((x.*read)() != 40 || (x.*add)(2) != 42 || (x.*subtract)(1L) != 39) return 4;
    if (x + 2 != 42 || x + 1L != 39 || -x != -40 || x.qualified() != 42) return 5;
    Both both;
    int (Large::*plus)(long) const = &Both::operator+;
    if ((both.*plus)(40L) != 42 || both + 41 != 42 || both + 40L != 42) return 6;
    if (!(both < 2) || both < 2L || both.operator+(40L) != 42) return 7;
    Slot<int> slot{42};
    const int &bound = slot;
    if (&bound != &slot.value || bound != 42 || !slot.operator bool()) return 8;
    return 0;
}
