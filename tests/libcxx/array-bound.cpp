#include <iterator>
#include <type_traits>

template<class T, T N> T bound(int (&)[N]) { return N; }
template<class T, T N> T first(T, int (&)[N]) { return N; }
template<class T, T N> T last(int (&)[N], T) { return N; }
template<int N> int common(int (&a)[N], int (&b)[N]) { return a[N-1] + b[N-1]; }
template<auto N> auto dimension(int (&)[N]) { return N; }
template<class T> int pick(T &) { return -1; }
template<class T, unsigned long N> int pick(T (&)[N]) { return N; }

int numbers[] = {1, 2, 3};
static_assert(std::size(numbers) == 3 && !std::empty(numbers));
static_assert(noexcept(std::size(numbers)));
static_assert(std::is_same_v<decltype(bound(numbers)), decltype(sizeof 0)>);
static_assert(std::is_same_v<decltype(dimension(numbers)), decltype(sizeof 0)>);
static_assert(std::is_same_v<decltype(std::cbegin(numbers)), const int *>);
int main() {
    int values[] = {10, 20, 38};
    const int other[] = {5, 9};
    static_assert(std::size(values) == 3);
    if (bound(values) != 3 || bound<int>(values) != 3 || dimension(values) != 3) return 1;
    if (first(1L, values) != 3 || last(values, 1L) != 3) return 2;
    if (pick(values) != 3 || pick(values[0]) != -1) return 3;
    if (std::end(values) - std::begin(values) != 3 || std::size(other) != 2) return 4;
    if (std::cend(values) - std::cbegin(values) != 3 || *std::begin(other) != 5) return 5;
    std::data(values)[2] += 1;
    return common(numbers, values) != 42;
}
