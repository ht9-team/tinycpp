template<class U> U scale(U);
template<typename> int width();
template<class T = long, int N = sizeof(T)> int extent();
template<class... Ts> int sum(Ts...);
template<int *P> int get();
int value = 42;

int early() {
    if (scale(21) != 42 || scale(21L) != 42) return 1;
    if (width<int>() != 4 || width<char>() != 1) return 2;
    if (extent() != 8 || extent<short>() != 2) return 3;
    if (sum(10, 11L, 21) != 42 || sum() != 0) return 4;
    if (get<&value>() != 42) return 5;
    return 0;
}

template<typename X> X scale(X x) { return x * 2; }
template<class T> int width() { return sizeof(T); }
template<class S, int Size> int extent() { return Size; }
template<class... Args> int sum(Args... args) { return (0 + ... + args); }
template<int *A> int get() { return *A; }

int main() {
    int result = early();
    if (result) return result;
    if (extent<>() != 8 || scale(3) != 6 || sum(7, 8, 9) != 24) return 6;
    return 0;
}
