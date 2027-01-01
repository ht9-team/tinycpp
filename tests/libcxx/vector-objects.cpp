#include <utility>
#include <vector>

int live, copies, stop;
struct Item {
    int value;
    explicit Item(int n) : value(n) {
        if (n < 0) throw n;
        ++live;
    }
    Item(const Item &) = delete;
    Item &operator=(const Item &) = delete;
    Item(Item &&other) noexcept : value(other.value) {
        other.value = -1;
        ++live;
    }
    ~Item() { --live; }
};

struct Copy {
    int value;
    explicit Copy(int n) : value(n) { ++live; }
    Copy(const Copy &other) : value(other.value) {
        if (++copies == stop) throw copies;
        ++live;
    }
    ~Copy() { --live; }
};

int main() {
    {
        std::vector<Item> values;
        values.reserve(2);
        if (values.capacity() < 2 || !values.empty() || live) return 1;
        Item &first = values.emplace_back(40);
        values.push_back(Item(2));
        if (&first != values.data() || live != 2 || values.back().value != 2) return 2;
        // Force reallocation without assuming a particular growth factor.
        while (values.size() < values.capacity()) values.emplace_back(2);
        auto n = values.size();
        Item *data = values.data();
        try { values.emplace_back(-7); return 3; }
        catch (int code) { if (code != -7) return 4; }
        if (values.data() != data || values.size() != n || values.capacity() != n ||
            values.front().value != 40 || values.back().value != 2 || live != (int)n) return 5;

        // The argument aliases storage that the move constructor overwrites.
        Item &last = values.emplace_back(values.front().value);
        if (&last != &values.back() || last.value != 40 || live != (int)n + 1) return 6;
        values.pop_back();
        const std::vector<Item> &view = values;
        if (view.front().value != 40 || view.back().value != 2 || live != (int)n) return 7;
        data = values.data();
        std::vector<Item> moved(std::move(values));
        if (moved.data() != data || moved.size() != n) return 8;
        std::vector<Item> target;
        target.emplace_back(9);
        target = std::move(moved);
        if (target.data() != data || target.front().value != 40 || live != (int)n) return 9;
        target.clear();
        if (live || !target.empty()) return 10;
        target.emplace_back(3);
    }
    if (live) return 11;
    {
        std::vector<Copy> values;
        values.reserve(2);
        values.emplace_back(41);
        while (values.size() < values.capacity()) values.emplace_back(1);
        auto n = values.size();
        Copy *data = values.data();
        copies = 0;
        stop = 2;
        try { values.reserve(n + 1); return 12; }
        catch (int code) { if (code != 2) return 13; }
        if (values.data() != data || values.size() != n || values.capacity() != n ||
            values.front().value != 41 || values.back().value != 1 || live != (int)n) return 14;
        stop = 0;
        values.push_back(values.front());
        if (values.back().value != 41 || values.size() != n + 1 || live != (int)n + 1) return 15;
    }
    return live ? 16 : 0;
}
