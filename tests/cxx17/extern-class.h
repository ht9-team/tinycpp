#pragma once

template<class T> struct Ledger {
    static T total;
    static constexpr T twice(T n) { return n + n; }
    T add(T n) const;
    T unavailable() const;
    template<class U> T local(U n) const { return n + 1; }
private:
    static T adjust(T n) { return n + 2; }
};
extern template struct Ledger<int>;
extern template struct Ledger<int>;
template<class U> U Ledger<U>::total = 0;
template<class U> U Ledger<U>::add(U n) const {
    total += adjust(n);
    return total;
}
static_assert(Ledger<int>::twice(21) == 42);

template<class T> struct Storage { static T count; };
extern template int Storage<int>::count;

template<class T> struct Ticket {
    T value;
    Ticket(T n) : value(n) {}
    ~Ticket() { ++Storage<int>::count; }
    operator T() const { return value; }
    T operator()(T n) const { return value + n; }
    int unused() const { return T::missing; }
};
extern template Ticket<int>::Ticket(int);
extern template Ticket<int>::~Ticket();
extern template Ticket<int>::operator int() const;
extern template int Ticket<int>::operator()(int) const;

template<class T> union Code {
    T raw;
    T get() const { return raw; }
};
extern template union Code<int>;
int *shared_total();

// The client never sees these bodies. Only the selected overloads belong
// to the provider, so the unused dependent member must not be instantiated.
template<class T> struct Parcel {
    T data;
    T *output;
    Parcel(T, T *);
    ~Parcel();
    T &operator[](int);
    auto read() const -> T;
    int unavailable() { return T::missing; }
};
extern template Parcel<int>::Parcel(int, int *);
extern template Parcel<int>::~Parcel();
extern template int &Parcel<int>::operator[](int);
extern template int Parcel<int>::read() const;
