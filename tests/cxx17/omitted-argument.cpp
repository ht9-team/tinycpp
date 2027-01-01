// N4659 [except.spec] includes default arguments of subobject initializers.
static int attempts;
int seed() { ++attempts; throw 42; }
struct Argument {
    int value;
    Argument(int n = seed()) noexcept : value(n) {}
};
struct Omitted {
    Argument member;
    Omitted() = default;
};
static_assert(noexcept(Argument(1)) && !noexcept(Argument()));

int main() {
    // A host reporting a non-throwing constructor could terminate on the throw.
    if (noexcept(Omitted())) return 3;
    try { Omitted object; return 1; }
    catch (int code) { return code == 42 && attempts == 1 ? 0 : 2; }
}
