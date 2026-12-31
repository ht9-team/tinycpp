#include <type_traits>

static_assert(std::is_same_v<decltype(__null), long>);
struct Row { int n; int value() const { return n; } };
using Access = int (Row::*)() const;
int Row::*data = __null;
Access operation = __null;
int *empty = __null;
int which(long) { return 1; }
int which(int *) { return 2; }
int add(int *__restrict__ dest, const int &__restrict src) {
    *dest += src;
    return *dest;
}
int main() {
    if (data != nullptr || operation != nullptr || empty != nullptr) return 1;
    if (which(__null) != 1 || which(nullptr) != 2) return 2;
    int n = 19, more = 23;
    return add(&n, more) != 42;
}
