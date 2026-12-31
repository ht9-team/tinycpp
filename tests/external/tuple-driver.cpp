#include "decomp28.C"

// Provide the definition missing from the compile-only test.
namespace std {
int seen;
int cell;
template<int I, typename... T> int &get(tuple<T...>) {
    seen += 1 + I;
    return cell;
}
}

// Leave the upstream main in place, including its nested lambda.
int check() {
    std::tuple<int> t;
    baz(t);
    if (std::seen != 2) __builtin_abort();
    return 0;
}
int checked = check();
