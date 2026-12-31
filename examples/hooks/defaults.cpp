#pragma weak adjust
extern "C" int adjust(int n) { return n; }
extern "C" int bonus();
#pragma weak bonus

int price(int n) {
    int (*extra)() = bonus;
    return adjust(n) + (extra ? extra() : 0);
}
