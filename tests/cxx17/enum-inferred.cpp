struct Limits {
    enum { base = 40, step = 2 };
    enum Count { first, last = base + step };
    enum Signed { negative = -2, positive = 1 };
    enum Unsigned { high = 2147483647, next };
    enum Wide { large = 4294967296UL, larger };
    enum Mixed { below = -1, above = 4294967296UL };
    enum Huge { top = 1ULL << 63 };
    struct Nested {
        enum { step = 3 };
        enum class Code : int;
    };
};
enum class Limits::Nested::Code : int { value = base + step };
static_assert(Limits::Nested::Code::value == Limits::Nested::Code{43});
static_assert(__is_enum(decltype(Limits::base)));
static_assert(sizeof(Limits::Count) == 4 && sizeof(Limits::Unsigned) == 4);
static_assert(sizeof(Limits::Wide) == 8 && sizeof(Limits::Mixed) == 8);
static_assert(sizeof(Limits::Huge) == 8 && (Limits::top >> 63) == 1);
static_assert(Limits::larger == 4294967297UL && Limits::below < 0);
static_assert(Limits::next == 2147483648U && Limits::last == 42);

constexpr int rank(int) { return 1; }
constexpr int rank(unsigned) { return 2; }
constexpr int rank(long) { return 3; }
constexpr int rank(unsigned long) { return 4; }
static_assert(rank(Limits::first) == 1 && rank(Limits::negative) == 1);
static_assert(rank(Limits::next) == 2 && rank(Limits::above) == 3);
static_assert(rank(Limits::top) == 4);
using UnsignedBase = __underlying_type(Limits::Count);
using SignedBase = __underlying_type(Limits::Signed);
static_assert(rank(UnsignedBase{}) == 2 && rank(SignedBase{}) == 1);

template<int N> struct Answer {
    enum Value { value = []{ return N + 2; }() };
};
static_assert(Answer<40>::value == 42);
int main() {
    enum { scale = 6, width = 7 };
    enum Product { total = scale * width };
    Product item = Product::total;
    if (item != 42 || rank(item) != 1) return 1;
    Limits::Count count = Limits::last;
    return rank(count) != 1 || count != item + 0;
}
