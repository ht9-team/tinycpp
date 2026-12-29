struct Choice {
    int tag;
    explicit Choice(int n) : tag(n + 1) {}
    Choice(long n) : tag(n + 10) {}
};
struct Holder {
    Choice a;
    Choice b;
    Holder() : a{1}, b(2) {}
};
struct Counting {
    int value;
    explicit Counting() : value(42) {}
};
struct Digits {
    int lo;
    int hi;
    Digits(int a, int b, int c, int d, int e, int f, int g)
        : lo(100 * a + 10 * b + c), hi(1000 * d + 100 * e + 10 * f + g) {}
};
int step;
int next() { return ++step; }
Digits digits{next(), next(), next(), next(), next(), next(), next()};
Choice first = 2;
Choice second{2};
int main() {
    if (step != 7 || digits.lo != 123 || digits.hi != 4567) return 1;
    if (first.tag != 12 || second.tag != 3) return 2;
    int i = 0;
    Digits local{++i, ++i, ++i, ++i, ++i, ++i, ++i};
    if (local.lo != 123 || local.hi != 4567 || i != 7) return 3;
    Holder h;
    if (h.a.tag != 2 || h.b.tag != 3) return 4;
    Choice implicit = 4;
    Choice list = {5L};
    Choice array[2] = {6, {7L}};
    if (implicit.tag != 14 || list.tag != 15 || array[0].tag != 16 || array[1].tag != 17) return 5;
    Counting counters[2];
    return counters[0].value != 42 || counters[1].value != 42;
}
