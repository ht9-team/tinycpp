using NullResult = decltype(nullptr);
struct Missing {
    int *calls;
    operator NullResult() const;
};
struct Measure {
    int n;
    operator long() const &;
    operator double() &&;
};
struct Address {
    int *p;
    operator int *() const;
};
