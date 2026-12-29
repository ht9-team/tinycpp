int fib(int n) {
    if (n <= 1) return n;
    return fib(n-1) + fib(n-2);
}
int main() {
    if (fib(10) != 55) return 1;
    int x = 4, y = 2, sum = 0;
    if (x * -y + 3 * (8 - 1) != 13) return 2;
    if (-19 / 4 != -4 || -19 % 4 != -3) return 3;
    if (!(x >= y && y < 4 && x > 1 && x <= 4)) return 4;
    if ((x << 3 | y) != 34 || ((~x & 15) ^ 1) != 10) return 5;
    if ((0 && x++) || (1 || ++y) == 0) return 6;
    if (x != 4 || y != 2 || (x >> 1) != 2) return 7;
    for (int i = 0; i < 10; ++i) {
        if (i == 2 || i == 4) continue;
        if (i == 8) break;
        sum += i;
    }
    if (sum != 22) return 8;
    while (x > 0) {
        --x;
        int k = 0;
        while (true) {
            if (++k == 3) break;
            sum++;
        }
    }
    if (sum != 30) return 9;
    { int sum = 2; if (sum++ != 2 || sum != 3) return 10; }
    if (sum != 30) return 11;
    x = y = 3;
    if (x != y) return 12;
    if (y) if (x == 0) return 13; else x *= 2;
    return x == 6 ? 0 : 14;
}
