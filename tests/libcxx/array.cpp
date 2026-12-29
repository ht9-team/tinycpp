#include <array>
#include <utility>
#include <cstdint>
int main() {
    std::array<int, 3> a = {{1, 3, 5}};
    std::array<int, 2> b = {{7, 11}};
    std::pair<int, long> pair = {13, 2};
    std::pair<int, std::array<int, 2>> nested = {4, {{11, 12}}};
    if (a.size() != 3 || b.size() != 2 || sizeof(pair) != 16) return 1;
    a[1] = 3 + nested.second[1];
    uint32_t total = a.data()[1] + b[1] + pair.first + pair.second + a[0];
    return total != 42;
}
