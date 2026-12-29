struct Point { int x, y; };
struct Frame { int id; Point position; };
Frame frame = {7, {20, 22}};
auto [a, b] = frame.position;
auto &[left, right] = frame.position;
const auto &[read_x, read_y] = frame.position;
int &alias = right;
auto &other = alias;
int *saved = &right;
int snapshot = b;
int calls;
Point factory() {
    ++calls;
    return {19, 23};
}
auto &&[start, finish] = factory();
int values[] = {11, 31};
auto [low, high] = values;
namespace view {
    auto &[first, last] = values;
    int sum() { return first + last; }
}
int &remember(int &n) {
    static int &ref = n;
    return ref;
}
int main() {
    if (a + b != 42 || snapshot != 22 || &a == &left) return 1;
    if (&right != &frame.position.y || saved != &right || &other != saved) return 2;
    other += 2;
    if (read_y != 24 || b != 22 || alias != 24 || read_x != 20) return 3;
    if (calls != 1 || start + finish != 42) return 4;
    if (view::sum() != 42 || &view::last != &values[1]) return 5;
    view::first = 12;
    if (low != 11 || high != 31 || view::sum() != 43) return 6;
    decltype(right) independent = right;
    decltype(alias) by_ref = right;
    ++by_ref;
    if (independent != 24 || right != 25) return 7;
    if (&remember(left) != &left || &remember(right) != &left) return 8;
    int a = 17;
    return a + right != 42;
}
