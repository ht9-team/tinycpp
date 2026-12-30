#include <initializer_list>
#include <type_traits>

using Numbers = std::initializer_list<int>;
constexpr Numbers nothing{};
constexpr Numbers fixed{10, 12, 20};
constexpr auto pair_values = {20, 22};
constexpr auto middle = fixed.begin() + 1;
static_assert(*middle == 12 && middle[1] == 20);
static_assert(nothing.size() == 0);
static_assert(nothing.begin() == nothing.end());
static_assert(fixed.end() - fixed.begin() == 3);
static_assert(*(fixed.begin() + 3 - 2) == 12);
static_assert(*fixed.begin() == 10 && fixed.begin()[1] == 12 && fixed.end()[-1] == 20);
static_assert(*(pair_values.end() - 2) + pair_values.begin()[1] == 42);
static_assert(fixed.size() == 3 && pair_values.size() == 2);
static_assert(std::is_same_v<decltype(pair_values), const Numbers>);
auto inferred = {40, 2};
int first = 20, second = 22;
std::initializer_list<int *> pointers = {&first, &second};
std::initializer_list<double> fractions{20.5, 21.5};
std::initializer_list<const char *> words{"tiny", "cpp"};

Numbers local_values() {
    static constexpr auto saved = {17, 25};
    static_assert(saved.size() == 2 && saved.end()[-1] == 25);
    return saved;
}
constexpr int sum(Numbers xs) {
    int n = 0;
    for (int i : xs) n += i;
    return n;
}
static_assert(sum(fixed) == 42 && sum(pair_values) == 42 && sum(nothing) == 0);
template<class T> int valid(int value) {
    constexpr int width = sizeof(value);
    constexpr int n = sizeof(T);
    { constexpr int value = 2; static_assert(value == 2); }
    return width + n;
}
int main() {
    if (middle != fixed.begin() + 1 || *middle != 12) return 10;
    constexpr Numbers local_empty{};
    static_assert(local_empty.size() == 0);
    if (valid<int>(3) != 8) return 7;
    if (sum(fixed) != 42 || sum(pair_values) != 42 || sum(inferred) != 42) return 1;
    if (nothing.begin() != nothing.end() || sum(nothing) != 0) return 2;
    if (*pointers.begin()[0] + *pointers.begin()[1] != 42) return 3;
    if (fractions.begin()[0] + fractions.begin()[1] != 42.0) return 4;
    if (words.begin()[0][3] != 'y' || words.begin()[1][2] != 'p') return 5;
    Numbers copy = local_values();
    if (copy.begin() != local_values().begin() || sum(copy) != 42) return 6;
    static Numbers saved{42};
    static auto deduced = {10, 32};
    static Numbers empty;
    return sum(saved) != 42 || sum(deduced) != 42 || empty.size() != 0;
}
