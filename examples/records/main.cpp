#include "sum.h"
#include "policy.h"
#include <stdio.h>
#include <tuple>

// Successful rows contain a sum. Invalid rows retain the offending column.
struct Report {
    unsigned columns : 7;
    unsigned valid : 1;
    union { int total; int invalid_column; };
    constexpr Report(int count, int sum) : columns(count), valid(1), total(sum) {}
    constexpr explicit Report(int column) : columns(0), valid(0), invalid_column(column) {}
};

constexpr Report invalid(3);
static_assert(!invalid.valid && invalid.invalid_column == 3);

int main() {
    struct Row {
        int operator()(int a, int b) const { return sum_values(a, b); }
    };
    std::tuple input{19, 23};
    auto [left, right] = input;
    Row total;
    Report row(2, total(left, right));
    if (!row.valid || row.columns != 2 || row.total != 42) return 1;
    if (row.total <= Policy::limit) puts("within limit");
    else puts("over limit");
    return 0;
}
