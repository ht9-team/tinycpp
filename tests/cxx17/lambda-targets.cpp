struct Box { int value; };
using Int = int (*)(int);
using Long = long (*)(long);
int dispatch(Int f) { return f(40); }
int dispatch(Long f) { return f(21L); }
int extract(int (*f)(Box)) { return f(Box{42}); }
int extract(Int f) { return f(0); }
int select(int (*f)(int *)) { int n = 41; return f(&n); }
int select(Int f) { return f(0); }
int rank(int (*)(int) noexcept) { return 2; }
int rank(Int) { return 1; }
int borrow(int &(*f)(int &)) { int n = 40; f(n) += 2; return n; }
int borrow(Int) { return -1; }
int calls;
auto make() {
    ++calls;
    return [](auto x) -> long { return x * 2; };
}
int unlinked_target(int);
int ignore(Int) { return 0; }
template<class F> int ignore(F) { return 42; }

int main() {
    if (dispatch([](auto x) -> int { return x + 2; }) != 42) return 1;
    if (dispatch(make()) != 42 || calls != 1) return 2;
    if (extract([](auto x) -> decltype(x.value) { return x.value; }) != 42) return 3;
    if (select([](auto *p) { return *p + 1; }) != 42) return 4;
    if (rank([](auto n) noexcept { return n; }) != 2) return 5;
    if (rank([](auto n) -> int { return n; }) != 1) return 6;
    if (borrow([](auto &x) -> decltype(auto) { return (x); }) != 42) return 7;
    if (ignore([](auto x) -> int { return unlinked_target(x); }) != 42) return 8;
    return 0;
}
