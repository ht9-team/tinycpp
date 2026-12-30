int total = 10;
using Number = decltype(total);
using Ref = decltype((total));
Ref identity(Ref x) { return x; }
auto forward_int(int &x) noexcept(noexcept(++x)) -> decltype((x)) { return x; }
decltype(auto) by_reference(int &x) { return (x); }
decltype(auto) by_value(int &x) { return +x; }
template<class T> auto project(T &x) -> decltype((x.field)) { return x.field; }
template<class T> decltype(auto) copy_field(T &x) { return x.field; }
struct Item {
    int field;
    decltype(auto) copy() const { return field; }
    decltype(auto) ref() { return (field); }
};
constexpr decltype(auto) width = 9LL;
static_assert(sizeof(width) == 8);
static_assert(noexcept(forward_int(total)));
auto main() -> int {
    Number n = 10;
    decltype(n) copy = n;
    decltype((n)) alias = n;
    decltype(alias) other = n;
    decltype(++n) inc = n;
    decltype(n++) saved = n;
    if (n != 10 || saved != 10 || &copy == &n || &alias != &n || &other != &n || &inc != &n) return 1;
    decltype(auto) named = n;
    decltype(auto) paren = (n);
    paren += 2;
    if (named != 10 || n != 12) return 2;
    identity(n) = 19;
    by_reference(n) += 2;
    forward_int(n) *= 2;
    if (by_value(n) != 42 || n != 42) return 3;
    Item item = {12};
    int snapshot = item.copy();
    item.ref() = 20;
    if (snapshot != 12 || item.field != 20 || &item.ref() != &item.field) return 5;
    item.ref() = 12;
    const Item &view = item;
    decltype(view.field) value = 7;
    ++value;
    decltype((view.field)) field = view.field;
    project(item) = 27;
    if (value != 8 || field != 27 || copy_field(item) != 27) return 4;
    int data[2] = {3, 4};
    decltype(data) array = {7, 8};
    static_assert(sizeof(decltype((data))) == 2 * sizeof(int));
    auto &[a, b] = data;
    decltype(a) first = a;
    decltype((b)) second = b;
    second = array[1];
    ++first;
    return a != 3 || b != 8 || first != 4;
}
