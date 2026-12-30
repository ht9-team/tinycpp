#include <algorithm>
#include <map>
#include <string>
#include <utility>

int live;
struct Tracked {
    int n;
    Tracked() : n(0) { ++live; }
    Tracked(const Tracked &other) : n(other.n) { ++live; }
    ~Tracked() { --live; }
};

int main() {
    using Table = std::map<int, std::string>;
    Table words;
    if (!words[3].empty()) return 1;
    words[3] += "three";
    words[1] = "one";
    Table::value_type value{2, "two"};
    auto added = words.insert(value);
    if (!added.second || added.first->second != "two") return 2;
    value.second = "other";
    auto duplicate = words.insert(value);
    if (duplicate.second || duplicate.first != added.first || words[2] != "two") return 3;
    const Table &view = words;
    if (view.cbegin()->first != 1 || view.find(9) != view.cend() ||
        view.lower_bound(2)->first != 2 || view.upper_bound(2)->first != 3) return 4;
    auto last = view.end();
    if ((--last)->second != "three") return 5;
    Table copy(words);
    words[1][0] = 'O';
    if (copy[1] != "one" || words[1] != "One") return 6;
    Table assigned;
    assigned = copy;
    copy.clear();
    if (assigned.size() != 3 || !copy.empty()) return 7;
    copy.swap(assigned);
    if (!assigned.empty() || copy.find(2)->second != "two") return 14;
    assigned.swap(copy);
    auto saved = assigned.find(2);
    Table moved(std::move(assigned));
    if (saved != moved.find(2) || (++saved)->first != 3) return 8;
    words = std::move(moved);
    if (words[1] != "one" || words.erase(2) != 1 || words.count(2)) return 9;
    std::map<std::string, int> index;
    std::string hi("alpha");
    std::string lo("a");
    index[hi] = 23;
    index[lo] = 19;
    hi[0] = 'Z';
    if (index.begin()->first != "a" || index[lo] != 19 || index.count(hi) != 0) return 10;
    {
        std::map<int, Tracked> nodes;
        for (int i = 0; i < 150; ++i) nodes[i].n = i;
        if (live != 150) return 11;
        for (int i = 0; i < 100; ++i) nodes.erase(i);
        if (live != 50 || nodes.begin()->second.n != 100) return 12;
        nodes.clear();
        if (live) return 13;
        nodes[42].n = 42;
    }
    return live != 0;
}
