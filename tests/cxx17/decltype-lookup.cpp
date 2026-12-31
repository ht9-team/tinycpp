struct Entry {
    int number;
    static int inc(int x) { return x + 1; }
    using Value = int;
    template<class T> static T plus(T x, T y) { return x + y; }
};
Entry source();
struct Box : decltype(source()) {
    using decltype(source())::inc;
    using decltype(source())::number;
    int inc() const { return inc(number); }
};
template<class T> int combine(T object) {
    typename decltype(object)::Value n = object.number;
    return decltype(object)::template plus<int>(n, 2);
}
enum class Mode { off, on };
int main() {
    Mode mode = Mode::off;
    mode = decltype(mode)::on;
    Box box{};
    box.number = 40;
    int (*increment)(int) = &decltype(box)::inc;
    if (box.inc() != 41 || increment(41) != 42 || combine(box) != 42) return 1;
    decltype(box)::Value n = 40;
    return mode != Mode::on || decltype(box)::inc(n) != 41;
}
