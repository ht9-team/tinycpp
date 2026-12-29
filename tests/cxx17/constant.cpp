constexpr unsigned long long factorial(unsigned n) {
    return n < 2 ? 1ULL : n * factorial(n - 1);
}
constexpr int fibonacci(int n) {
    if (n < 2) return n;
    return fibonacci(n - 2) + fibonacci(n - 1);
}
constexpr int odd_sum(int n, int limit = 10) {
    int sum = 0;
    for (int i = 0; i < n; ++i) {
        if (i >= limit) break;
        if (!(i & 1)) continue;
        sum += i;
    }
    return sum;
}
constexpr int power(int base, int n) {
    int product{1};
    while (n > 0) {
        product *= base;
        --n;
    }
    return product;
}
constexpr int weighted(int a, int b, int c, int d, int e, int f, int g, int h) {
    return a + b*2 + c*3 + d*4 + e*5 + f*6 + g*7 + h*8;
}
constexpr int twice(int x) { return 2 * x; }
constexpr long twice(long x) { return 2L * x + 1; }
constexpr auto size = odd_sum(6);
static_assert(size == 9);
static_assert(factorial(20) == 2432902008176640000ULL);
static_assert(fibonacci(10) == 55);
static_assert(odd_sum(100) == 25 && odd_sum(100, 8) == 16);
static_assert(power(2, 10) == 1024);
static_assert(weighted(1, 2, 3, 4, 5, 6, 7, 8) == 204);
static_assert(twice(3) == 6 && twice(3L) == 7);
int storage[size];
int main(int argc, char **argv) {
    constexpr int index = fibonacci(6);
    static_assert(index == 8);
    storage[index] = power(argc + 1, 10);
    if (storage[8] != 1024 || factorial(argc + 4) != 120) return 1;
    if constexpr (odd_sum(4) == 4) return twice(argc + 2) != 6;
    return 2;
}
