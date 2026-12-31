using Narrow = int (*)(int);
using Wide = long (*)(long);
int apply(Narrow f) { return f(40); }
int apply(Wide f) { return f(21L); }
int rank(Narrow) { return 1; }
int rank(int (*)(int) noexcept) { return 2; }
int prefer(Narrow) { return -1; }
template<class T> int prefer(T fn) { return fn(2); }
int calls;
auto factory() {
    ++calls;
    return [](long x) { return 2 * x; };
}
int plus(int x) { return x + 1; }
int main() {
    if (apply([](int x) { return x + 2; }) != 42) return 1;
    if (apply(factory()) != 42 || calls != 1) return 2;
    if (rank([](int x) noexcept { return x; }) != 2) return 3;
    if (rank([](int x) { return x; }) != 1) return 4;
    if (prefer([](int x) { return x * 21; }) != 42) return 5;
    Narrow fn = plus;
    return fn({}) != 1 || fn({41,}) != 42;
}
