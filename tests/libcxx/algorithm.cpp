#include <algorithm>
#include <numeric>

int main() {
    int a = 9, b = 9, c = 23;
    if (&std::min(a, b) != &a || &std::max(a, b) != &a) return 1;
    if (&std::clamp(a, b, c) != &a || std::clamp(42, a, c) != c) return 2;
    int values[33] = {};
    int backup[33] = {};
    for (int n = 0; n <= 33; ++n) {
        for (int i = 0; i < n; ++i) values[i] = (i * 73 + n * 11) % 17 - 8;
        if (std::copy(values, values + n, backup) != backup + n) return 3;
        std::sort(values, values + n);
        for (int i = 1; i < n; ++i)
            if (values[i - 1] > values[i]) return 4;
        for (int v = -8; v <= 8; ++v) {
            int count = 0;
            for (int i = 0; i < n; ++i) {
                if (backup[i] == v) ++count;
                if (values[i] == v) --count;
            }
            if (count) return 5;
        }
        std::reverse(values, values + n);
        for (int i = 1; i < n; ++i)
            if (values[i - 1] < values[i]) return 6;
    }
    long data[7] = {};
    std::iota(data, data + 7, 3L);
    if (std::accumulate(data, data + 7, 0LL) != 42) return 7;
    if (std::find(data, data + 7, 7) != data + 4) return 8;
    std::fill(data, data + 7, 2);
    if (std::find(data, data + 7, 7) != data + 7) return 9;
    using std::swap;
    swap(a, c);
    return a != 23 || c != 9;
}
