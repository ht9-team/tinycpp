// Defaults keep the parameter names visible at their point of declaration.
template<class A, class B, class C = B, class D = C> struct Table;
template<class X, class Y, class Z, class W> struct Table {
    W value;
    X read() const;
    static int width();
    int unused();
};
template<class A, class B, class C, class D>
int Table<A,B,C,D>::width() { return sizeof(D); }
template<class A, class B, class C, class D>
int Table<A,B,C,D>::unused() { return A::missing; }
template<class A, class B, class C = B, class D = C>
using Row = Table<A,B,C,D>;

struct Base {
    int n;
    virtual operator const int &() const { return n; }
    template<class U> operator const U &() const = delete;
};
template<class T> struct Derived : Base {
    operator const T &() const override {
        using Alias = T;
        return Base::operator const Alias &();
    }
};
template<class T> struct Box {
    T n;
    operator T() & { return n; }
    operator T() const & { return n + 1; }
    template<class U> operator U() const { return static_cast<U>(n + 2); }
};
struct Result { int n; };
template<class T> struct Factory {
    template<class U> operator Box<U>() const { return Box<U>{42}; }
};
template<class T> struct Count { static T total(T a); };
template<class U> U Count<U>::total(U n) { return n + 1; }
template struct Count<int>;

int main() {
    Row<int, short> a{41};
    Table<int, short, long> b{42};
    if (a.read() != 41 || b.read() != 42) return 1;
    if (a.width() != sizeof(short) || b.width() != sizeof(long)) return 2;
    int (Table<int,short>::*get)() const = &Table<int,short>::read;
    if ((a.*get)() != 41 || Count<int>::total(41) != 42) return 3;
    Box<int> box{40};
    int Box<int>::*field = &Box<int>::n;
    int (Box<int>::*plain)() & = &Box<int>::operator int;
    int (Box<int>::*fixed)() const & = &Box<int>::operator int;
    long (Box<int>::*wide)() const = &Box<int>::operator long;
    if (box.*field != 40 || (box.*plain)() != 40 || (box.*fixed)() != 41) return 4;
    if ((box.*wide)() != 42) return 5;
    Factory<Result> factory;
    Box<int> (Factory<Result>::*make)() const = &Factory<Result>::operator Box<int>;
    Box<int> result = (factory.*make)();
    if (result.n != 42) return 6;
    Derived<int> d;
    d.n = 42;
    const Base &base = d;
    const int &ref = base;
    if (&ref != &d.n || ref != 42) return 7;
    return 0;
}

// Both specializations were used before the definition was visible.
template<class A, class B, class C, class D>
A Table<A,B,C,D>::read() const { return value; }
