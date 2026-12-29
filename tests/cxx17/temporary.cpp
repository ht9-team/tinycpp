struct Pair {
    int first, second;
    int sum() const { return first + second; }
};
template<class T> struct Box { T value; };
template<class T> int inner() { return sizeof(T); }
template<class T> int outer() { return inner<char>() + sizeof(T); }
template<class T> T zero() { return T(); }
template<class T> int extract() {
    auto [x] = Box<T>{42};
    return x;
}
int take(const Pair &pair) { return pair.sum(); }
using Byte = unsigned char;
static_assert(int() == 0 && int{} == 0);
static_assert(Byte(257) == 1 && Byte{255} == 255);
static_assert(sizeof(Pair{}) == 8);
int main() {
    int n(40);
    long v(n);
    if (bool(n) && long(2) + v != 42) return 1;
    if (Pair{22,20}.sum() != 42 || Pair().first) return 2;
    if (take(Pair{n,2}) != 42) return 3;
    auto [left, right] = Pair{21, 21};
    if (left + right != 42) return 4;
    auto &&[a,b] = Pair{12,30};
    a += b;
    if (a != 42) return 5;
    const auto &[x,y] = Pair();
    if (x || y) return 6;
    if (auto [u, w] = Pair{n,2}; u + w != 42) return 7;
    if (extract<int>() != 42 || zero<long>() || outer<long>() != 9) return 8;
    const Pair &ref = Pair{20,22};
    if (ref.sum() != 42) return 9;
    return 0;
}
