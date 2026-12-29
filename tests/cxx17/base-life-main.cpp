#include "base-life.h"
struct BothBases : FirstBase, SecondBase {
    int sum;
    BothBases(int n) : sum(first + second), SecondBase{n + 1}, FirstBase(n) { note(sum); }
    ~BothBases() { note(4); }
};
struct Implicit : FirstBase, SecondBase { int n; };
struct MoreBases : Implicit {};
struct Mixed : EmptyBase, SecondBase {
    int n;
    Mixed() : n(second + 1), EmptyBase() { note(n); }
};
struct Plain { int n; };
struct Nonempty : Plain {
    int m;
    Nonempty(int v) : m(n+1), Plain{v} {}
};
static_assert(sizeof(Mixed) == 8);
int early() {
    BothBases object(1);
    if (object.sum == 3) return object.second;
    return 0;
}
int main() {
    events = 0;
    if (early() != 2 || events != 123465) return 1;
    events = 0;
    {
        Implicit value;
        if (value.first != 1 || value.second != 2) return 2;
    }
    if (events != 1265) return 3;
    events = 0;
    {
        Implicit value{{2}, {3}, 42};
        if (value.first != 2 || value.second != 3 || value.n != 42) return 4;
    }
    if (events != 2376) return 5;
    events = 0;
    {
        MoreBases value{};
        if (value.n != 0 || value.first != 1 || value.second != 2) return 6;
    }
    if (events != 1265) return 7;
    events = 0;
    {
        Mixed value;
        if (value.n != 3) return 8;
    }
    if (events != 12365) return 9;
    Nonempty plain(41);
    if (plain.m != 42) return 10;
    return 0;
}
