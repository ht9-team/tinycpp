#include <map>
#include <functional>
#include <utility>

int comparisons;
struct Counting {
    bool operator()(int a, int b) const { ++comparisons; return a < b; }
};

int main() {
    std::map<int, int, Counting> data;
    if (!data.empty() || data.begin() != data.end()) return 1;
    for (int i = 0; i < 2048; ++i) data[i * 2] = i + 1;
    // A linear search per insertion would take over two million comparisons.
    if (comparisons > 100000 || data.size() != 2048) return 2;
    auto keep = data.find(2046);
    if (keep == data.end()) return 3;
    int *address = &keep->second;
    auto it = data.begin();
    for (int i = 0; i < 2048; ++i) {
        if (it == data.end() || it->first != i * 2 || it->second != i + 1) return 4;
        if (data.lower_bound(i * 2 - 1) != it || data.upper_bound(i * 2 - 1) != it) return 5;
        ++it;
    }
    if (it != data.end() || data.upper_bound(4094) != it) return 6;
    for (int i = 2048; i > 0; --i) if ((--it)->second != i) return 7;
    for (int i = 0; i < 2048; ++i) {
        int key = ((i * 997) % 2048) * 2;
        if (key == 2046) continue;
        if (data.erase(key) != 1 || data.erase(key) != 0 || data.count(key)) return 8;
        if (&keep->second != address || data.find(2046) != keep || *address != 1024) return 9;
    }
    if (data.size() != 1 || data.erase(data.begin()) != data.end() || !data.empty()) return 10;
    std::map<int, int, std::greater<int>> descending;
    for (int i = 0; i < 127; ++i) descending[(i * 31) % 127] = i;
    int expected = 126;
    for (auto &item : descending) if (item.first != expected--) return 11;
    if (expected != -1 || descending.lower_bound(70)->first != 70 ||
        descending.upper_bound(70)->first != 69) return 12;
    return 0;
}
