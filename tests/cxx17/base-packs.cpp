#include <type_traits>

struct Left { int a; };
struct Right { long b; };
struct Marker {};
struct Tail { int c; };

template<class... T> struct Chain : T... {};
template<class... T> struct Mixed : Marker, public T..., Tail {};
template<class... T> struct Group {};
template<class... T> struct Single : Group<T...> {};
template<class T> struct Box {
    T value;
    Box(T x) : value(x) {}
};
template<class... T> struct Boxes : Box<T>... {
    int count;
    Boxes(T... values) : count(sizeof...(T)), Box<T>(values)... {}
};
template<class T> struct Nest {};
template<class... T> struct Nested : Nest<Group<T>>... {};
template<int N> struct Index { int value; };
template<int... N> struct Indexed : Index<N>... {
    Indexed(int x) : Index<N>{x + N}... {}
};
template<class T> struct Direct : Box<T> {
    Direct(T x) : Box<T>(x) {}
};
using LeftAlias = Left;
struct Alias : Left { Alias(int n) : LeftAlias{n} {} };

static_assert(sizeof(Chain<>) == 1 && sizeof(Chain<Left>) == 4);
static_assert(sizeof(Chain<Left, Right>) == 16 && alignof(Chain<Left, Right>) == 8);
static_assert(sizeof(Mixed<>) == 4 && sizeof(Mixed<Left, Right>) == 24);
static_assert(std::is_base_of_v<Group<int, long>, Single<int, long>>);
static_assert(std::is_base_of_v<Nest<Group<int>>, Nested<int, long>>);
static_assert(!std::is_base_of_v<Nest<Group<int, long>>, Nested<int, long>>);
static_assert(std::is_base_of_v<Box<long>, Boxes<int, long>>);

int main() {
    Chain<Left, Right> pair{{19}, {23}};
    Right *r = &pair;
    if (pair.a + r->b != 42 || (char *)r - (char *)&pair != 8) return 1;
    Mixed<Left, Right> mix{{}, {10}, {12}, {20}};
    if (mix.a + mix.b + mix.c != 42) return 2;
    Mixed<> tail{{}, {42}};
    if (tail.c != 42) return 3;
    Boxes<> none;
    if (none.count != 0) return 4;
    Boxes<int, long> boxes(17, 25L);
    Box<int> &first = boxes;
    Box<long> &second = boxes;
    if (first.value + second.value != 42 || boxes.count != 2) return 5;
    Indexed<1, 3> offsets(19);
    Index<1> *one = &offsets;
    Index<3> *three = &offsets;
    if (one->value + three->value != 42) return 6;
    Direct<long> direct(20L);
    Alias other(22);
    if (direct.value + other.a != 42) return 7;
    return 0;
}
