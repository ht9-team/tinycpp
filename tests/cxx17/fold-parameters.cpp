template<int N> struct Tag {
    int extra;
    int read() const { return N + extra; }
};
template<int... N> int left(Tag<(... - N)> x) { return x.read(); }
template<int... N> int right(Tag<(N - ...)> x) { return x.read(); }
template<int... N> int seeded_left(Tag<(42 - ... - N)> x) { return x.read(); }
template<int... N> int seeded_right(Tag<(N - ... - 42)> x) { return x.read(); }
template<int N> int twice(Tag<2 * N> x) { return x.read(); }

int main() {
    if (left<10, 3, 2>({}) != 5 || right<10, 3, 2>({}) != 9) return 1;
    if (seeded_left<10, 3, 2>({}) != 27 || seeded_right<10, 3, 2>({}) != -33) return 2;
    if (seeded_left<>({}) != 42 || seeded_right<>({}) != 42) return 3;
    if (left<10, 3, 2>(Tag<5>{37}) != 42 || twice<20>({2}) != 42) return 4;
    int (*fn)(Tag<9>) = &right<10, 3, 2>;
    return fn(Tag<9>{33}) != 42;
}
