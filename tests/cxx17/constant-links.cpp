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
int main() {
    if (text.head[2] != 0 || value.head != 42) return 1;
    return empty.head != nullptr;
}
