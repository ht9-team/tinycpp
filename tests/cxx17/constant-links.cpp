template<class T> struct Link {
    T head;
    constexpr Link() {}
    constexpr Link(T const &value) : head(value) {}
};
template<class T> constexpr Link<T> make_link(T const &v) { return Link<T>(v); }
constexpr Link<const char *> text_link(const char *p) { return make_link(p); }
constexpr auto empty = make_link(nullptr);
constexpr auto text = text_link("ABC" + 1);
static_assert(empty.head == nullptr);
static_assert(text.head[0] == 'B' && text.head[1] == 'C');
constexpr auto value = make_link(42);
static_assert(value.head == 42);

struct Pair {
    int first, second;
    constexpr Pair(int a, int b) : first(a), second(b) {}
};
struct Nested {
    int prefix;
    Pair inside;
    constexpr Nested(const Pair &p) : prefix(5), inside(p) { inside.second += 2; }
};
constexpr Nested changed(Pair{19, 21});
static_assert(changed.prefix == 5 && changed.inside.first == 19 && changed.inside.second == 23);
constexpr auto nested = make_link(make_link(Pair{20, 22}));
static_assert(nested.head.head.first == 20 && nested.head.head.second == 22);
constexpr auto nullable = make_link(make_link(nullptr));
static_assert(nullable.head.head == nullptr);
constexpr auto number = make_link(make_link(123.5));
static_assert(number.head.head == 123.5);
struct Record {
    Link<const char *> name;
    Nested details;
    Link<decltype(nullptr)> end;
    constexpr Record(const Link<const char *> &s, const Nested &v, const Link<decltype(nullptr)> &e)
        : name(s), details(v), end(e) {}
};
constexpr Record make_record() { return Record(text, changed, empty); }
constexpr Record full = make_record();
static_assert(full.details.inside.second == 23 && full.name.head[0] == 'B' && full.end.head == nullptr);
int main() {
    if (full.details.inside.first != 19 || full.name.head[1] != 'C') return 5;
    if (changed.inside.second != 23 || changed.prefix != 5) return 2;
    if (nested.head.head.first + nested.head.head.second != 42) return 3;
    if (nullable.head.head != nullptr || number.head.head != 123.5) return 4;
    if (text.head[2] != 0 || value.head != 42) return 1;
    return empty.head != nullptr;
}
