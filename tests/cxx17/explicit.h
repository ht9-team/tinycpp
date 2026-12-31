template<class U> U twice(U);
template<class V> V &identity(V &);
template<class X> X from_pointer(const X *);
template<int (*Callback)()> int select_value();
int answer();
template<class T> struct Box {
    T value;
    T get() const { return value; }
};

template<class T> struct Select {
    T value;
    template<class U> T pick(const U &n) & { return value + n; }
    template<class U> T pick(const U &n) const & { return value - n; }
    template<class U> T pick(const U &n) && { return value * n; }
    template<class U> int rank(U n) const { return value + n; }
    template<class U> int rank(U *p) const { return value - *p; }
    template<int N> static int add(int n) { return n + N; }
    int get() const & { return value; }
    int get() && { return -value; }
    static constexpr int bonus(T n) { return n + 2; }
    int never() const { return T::missing; }
};
