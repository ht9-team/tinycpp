template<class T> struct Cell {
    T value;
    T &operator[](int) &;
    const T &operator[](int) const &;
    T operator()(T) const;
    T operator+(T) const;
    bool operator==(const Cell &) const;
    Cell &operator+=(T);
    Cell &operator=(const Cell &);
    T operator-() const;
};

template<class U> U &Cell<U>::operator[](int) & { return value; }
template<class U> const U &Cell<U>::operator[](int) const & { return value; }
template<class U> U Cell<U>::operator()(U n) const { return value * n; }
template<class U> U Cell<U>::operator+(U n) const { return value + n; }
template<class U> bool Cell<U>::operator==(const Cell &other) const { return value == other.value; }
template<class U> Cell<U> &Cell<U>::operator+=(U n) { value += n; return *this; }
template<class U> Cell<U> &Cell<U>::operator=(const Cell &other) = default;
template<class U> U Cell<U>::operator-() const { return -value; }

int main() {
    Cell<int> a{20};
    a[0] = 21;
    const Cell<int> &b = a;
    if (b[0] != 21 || b(2) != 42 || b + 21 != 42 || -b != -21) return 1;
    int (Cell<int>::*call)(int) const = &Cell<int>::operator();
    if ((a.*call)(2) != 42) return 2;
    Cell<int> copy{0};
    copy = a;
    if (!(copy == a) || &(a += 21) != &a || a[0] != 42 || copy[0] != 21) return 3;
    Cell<long> big{4000000000L};
    return big(2) != 8000000000L || big + 2 != 4000000002L;
}
