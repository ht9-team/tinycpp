#include "totals.h"
extern "C" int puts(const char *);

Batch baseline = {'A', {7, 2 * 5, 3}};
int main() {
    Batch current = {'B', {11, 6, 5}};
    char label[12] = "Total: 42";
    const int sum = total(&baseline) + total(&current);
    if (sum != 42 || baseline.category != 'A' || current.values[3]) return 1;
    if (length(label) != 9 || label[11] || length("a\tb") != 3) return 2;
    if (sizeof("TinyCPP") != 8 || sizeof('A') != 1) return 3;
    puts(label);
    puts("Done");
    return 0;
}
