#include <algorithm>
#include <memory>
#include <vector>

int live, destroyed, assigned, fault;
struct Item {
    int id;
    explicit Item(int n) : id(n) { ++live; }
    Item(const Item &) = delete;
    Item &operator=(const Item &) = delete;
    Item(Item &&other) noexcept : id(other.id) { other.id = -1; ++live; }
    Item &operator=(Item &&other) {
        if (++assigned == fault) throw 42;
        id = other.id;
        other.id = -1;
        return *this;
    }
    ~Item() { --live; ++destroyed; }
};

int main() {
    std::vector<int> empty;
    int calls = 0;
    auto none = std::remove_if(empty.begin(), empty.end(), [&calls](int) { ++calls; return true; });
    if (calls || none != empty.end() || std::remove(empty.begin(), empty.end(), 1) != none) return 1;
    if (empty.erase(empty.cbegin(), empty.cend()) != empty.end()) return 2;

    std::vector<int> numbers{7, 3, 7, 9, 7, 2, 7};
    auto cut = std::remove(numbers.begin(), numbers.end(), 7);
    if (numbers.size() != 7 || cut != numbers.begin() + 3) return 3;
    auto tail = numbers.erase(cut, numbers.end());
    if (tail != numbers.end() || numbers.size() != 3 ||
        numbers[0] != 3 || numbers[1] != 9 || numbers[2] != 2) return 4;
    auto next = numbers.erase(numbers.cbegin() + 1);
    if (next != numbers.begin() + 1 || *next != 2) return 5;
    tail = numbers.erase(numbers.cend() - 1);
    if (tail != numbers.end() || numbers.size() != 1 || numbers.front() != 3) return 6;
    numbers.erase(std::remove(numbers.begin(), numbers.end(), 3), numbers.end());
    if (!numbers.empty()) return 7;

    // Discard empty groups without changing the order of groups or members.
    std::vector<std::vector<int>> result(6);
    result[1].push_back(5);
    result[1].push_back(1);
    result[3].push_back(4);
    result[5].push_back(2);
    result.erase(std::remove_if(result.begin(), result.end(),
                 [&](const std::vector<int> &v) { return v.empty(); }), result.end());
    if (result.size() != 3 || result[0].size() != 2 || result[0][0] != 5 ||
        result[0][1] != 1 || result[1][0] != 4 || result[2][0] != 2) return 8;

    {
        std::vector<std::unique_ptr<Item>> owners;
        for (int i = 1; i <= 6; ++i) owners.push_back(std::make_unique<Item>(i));
        int divisor = 2;
        auto end = std::remove_if(owners.begin(), owners.end(),
            [divisor, &calls](const std::unique_ptr<Item> &p) {
                ++calls;
                return p->id % divisor == 0;
            });
        if (calls != 6 || end != owners.begin() + 3 || owners.size() != 6) return 9;
        owners.erase(end, owners.end());
        if (live != 3 || destroyed != 3 || owners[0]->id != 1 ||
            owners[1]->id != 3 || owners[2]->id != 5) return 10;
    }
    if (live || destroyed != 6) return 11;
    destroyed = 0;
    {
        std::vector<Item> items;
        items.reserve(6);
        for (int i = 0; i < 6; ++i) items.emplace_back(i);
        Item *saved = items.data();
        auto cap = items.capacity();
        auto same = std::remove_if(items.begin(), items.end(), [](const Item &x) { return x.id < 0; });
        if (same != items.end() || assigned) return 12;
        auto pos = items.erase(items.cbegin() + 1, items.cbegin() + 1);
        if (pos != items.begin() + 1 || assigned || destroyed) return 13;
        pos = items.erase(items.cbegin() + 1, items.cbegin() + 3);
        if (pos != items.begin() + 1 || pos->id != 3 || items.back().id != 5 ||
            assigned != 3 || destroyed != 2 || live != 4) return 14;

        // A partial shift may change values, but all four objects remain live.
        fault = assigned + 2;
        try { items.erase(items.begin()); return 15; }
        catch (int code) { if (code != 42 || assigned != fault) return 16; }
        if (items.size() != 4 || items.capacity() != cap || items.data() != saved ||
            destroyed != 2 || live != 4) return 17;
        items.erase(items.cbegin(), items.cend());
        if (!items.empty() || live || destroyed != 6) return 18;
    }
    return live || destroyed != 6 ? 19 : 0;
}
