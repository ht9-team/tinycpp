struct Item {
    unsigned long count;
    long value;
};

static void update(Item *out, long delta = -2) {
    Item copy = *out;
    *out = {copy.count + 1, copy.value + delta};
}
static unsigned long divide(unsigned long a, unsigned long b) {
    return a / b;
}
static long shifted(long x, int by) {
    return x << by;
}
int main() {
    long one = 1;
    long large = shifted(one, 40);
    Item a = {one << 35, large};
    Item b = {};
    b = a;
    update(&a);
    update(&b, 7);
    if (a.value != large - 2 || b.value != large + 7) return 1;
    if ((a.count >> 35) != 1 || a.count % 8 != 1) return 2;
    unsigned long all = -1;
    if (divide(all, 2) != (all >> 1)) return 3;
    if ((-large) / 4 != -(one << 38) || (-large - 3) % 4 != -3) return 4;
    return 0;
}
