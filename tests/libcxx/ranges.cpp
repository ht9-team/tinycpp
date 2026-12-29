#include <array>
#include <vector>
#include <string>
#include <algorithm>
#include <numeric>

int main() {
    std::array<int, 4> seed = {{41, -3, 2, 2}};
    std::vector<int> numbers;
    for (int v : numbers) return v + 1;
    for (auto &&v : seed) numbers.push_back(v);
    for (int i = 0; i < 130; ++i) numbers.push_back(numbers[0]);
    if (numbers.size() != 134 || numbers[133] != 41) return 2;
    for (int i = 0; i < 130; ++i) numbers.pop_back();
    std::sort(numbers.begin(), numbers.end());
    const auto &view = numbers;
    if (view[0] != -3 || view[3] != 41) return 3;
    if (std::accumulate(view.begin(), view.end(), 0) != 42) return 4;
    for (auto &v : numbers) ++v;
    if (numbers.data()[3] != 42) return 5;
    numbers.clear();
    if (!numbers.empty()) return 6;
    const auto &source = seed;
    if (source[1] != -3 || source.data()[0] != 41) return 7;
    std::string text("Bcd");
    for (char &c : text) --c;
    const auto &word = text;
    int total = 0;
    for (char c : word) total += c;
    if (word[0] != 'A' || total != 'A' + 'b' + 'c') return 8;
    return 0;
}
