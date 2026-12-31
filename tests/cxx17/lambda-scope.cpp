constexpr int factor = 1;
class Scale {
    using Number = int;
    static constexpr int factor = 7;
    static constexpr int values[3] = {3, 6, 9};
public:
    static constexpr int product = [] {
        Number input = values[1];
        return input * factor;
    }();
    static constexpr int shadow = [](int factor) { return factor + values[0]; }(39);
    static constexpr int nested = [] { return [](auto n) { return n * factor; }(6); }();
    static int adjusted();
    static const int outside;
};
const int Scale::outside = [] { return values[1] * factor; }();
int Scale::adjusted() { return [] { return values[1] * factor; }(); }
static_assert(Scale::product == 42 && Scale::shadow == 42 && Scale::nested == 42);
int main() {
    return Scale::outside != 42 || Scale::adjusted() != 42 || factor != 1;
}
