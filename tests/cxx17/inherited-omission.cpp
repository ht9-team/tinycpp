// CWG 2504. The unused function and constructor have no definitions.
// No call, cleanup or unresolved relocation may survive in the object.
int unused_argument();
int defaults, expressions, members;
int side_effect() { ++expressions; return 13; }
struct Root {
    int value;
    Root() : value(40) { ++defaults; }
    Root(int n) : value(n) {}
    Root(long);
};
struct Extra {
    Extra() { ++members; }
};
struct Mid : virtual Root, Extra {
    using Root::Root;
    Mid() = delete;
    int result = value + 2;
};
struct Explicit : Mid {
    Explicit() : Mid(side_effect()) {}
};
struct Missing : Mid {
    Missing() : Mid(long(unused_argument())) {}
};
struct Outer : Explicit {};
int main() {
    Outer a;
    Missing b;
    if (a.result != 42 || b.result != 42 || defaults != 2 || members != 2 || expressions) return 1;
    Mid c(side_effect());
    return c.result != 15 || members != 3 || expressions != 1;
}
