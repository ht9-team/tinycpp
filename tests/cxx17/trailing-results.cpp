// The declaration and definition use different names for both parameters.
struct Sample { int value; };
template<class T> auto field(T &x) noexcept -> decltype((x.value));
int before_definition(Sample &s) {
    static_assert(noexcept(field(s)));
    field(s) += 2;
    return &field(s) == &s.value;
}
template<class U> auto field(U &item) noexcept -> decltype((item.value)) {
    return item.value;
}

template<class T> constexpr auto twice(T x) -> decltype(x + x) { return x + x; }
static_assert(twice(21) == 42);

template<class T> auto zero(T) -> decltype(T{}.value);
template<class V> auto zero(V) -> decltype(V{}.value) { return V{}.value; }
template<class T> auto disabled(T) -> decltype(T{}.absent) = delete;
int disabled(...) { return 42; }

struct Receiver {
    int bias;
    template<class T> auto plus(T x) const -> decltype(this->bias + x);
};
template<class U> auto Receiver::plus(U n) const -> decltype(this->bias + n) {
    return bias + n;
}

int main() {
    Sample s{40};
    if (!before_definition(s) || s.value != 42) return 1;
    int &(*p)(Sample &) noexcept = &field<Sample>;
    if (&p(s) != &s.value || zero(s) != 0) return 2;
    if (disabled(s) != 42) return 3;
    Receiver receiver{40};
    return receiver.plus(2) != 42;
}
