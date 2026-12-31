struct Input {
    virtual int get() const { return 1; }
};
struct Default : Input {
    int level = 42;
    int get() const override { return level; }
};
struct Item : Input {
    int count;
    constexpr Item(int n) : count(n) {}
    int get() const override { return count; }
};
struct Pair {
    Item first, second;
    constexpr Pair(int n) : first(n), second(n+1) {}
};
constexpr Input plain{};
constexpr Default preset{};
constexpr Pair groups[2] = {{20}, {41}};
static_assert(preset.level == 42);
static_assert(groups[0].second.count == 21 && groups[1].first.count == 41);
int fetch(const Input &source) { return source.get(); }
int main() {
    if (fetch(plain) != 1 || fetch(preset) != 42) return 1;
    if (fetch(groups[0].first) != 20 || fetch(groups[0].second) != 21) return 2;
    return fetch(groups[1].first) != 41 || fetch(groups[1].second) != 42;
}
