#include "sum.h"
#include <tuple>

int main() {
    struct Row {
        int operator()(int a, int b) const { return sum_values(a, b); }
    };
    std::tuple input{19, 23};
    auto [left, right] = input;
    Row total;
    return total(left, right) != 42;
}
