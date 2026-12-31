template<class T> int first(T &&v...) { return v; }
template<class T> int width(T...) { return sizeof(T); }

template<bool Equal> struct Choice {
    template<class T> static constexpr int apply(T &&v...) { return Equal ? 2 * v : v; }
};
template<int... I> struct Indices {};
template<int... I, class... Args> int evaluate(Indices<I...>, Args &&... args) {
    return (0 + ... + Choice<I == sizeof...(args)>::apply(args));
}
int sum(int a...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, a);
    int b = __builtin_va_arg(ap, int);
    __builtin_va_end(ap);
    return a + b;
}
int main() {
    int x = 10;
    if (first(x, 2, 3) != 10 || first(42, 0) != 42) return 1;
    if (width(1L, 1, 2) != 8 || width('x') != 1) return 2;
    if (evaluate(Indices<0, 3, 2>{}, x, 15L, 2) != 42) return 3;
    return sum(19, 23) != 42;
}
