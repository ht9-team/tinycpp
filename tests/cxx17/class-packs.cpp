#include <utility>
#include <type_traits>

template<class T> struct Box {
    using value_type = T;
    typedef value_type &reference;
    value_type value;
    value_type get() const { value_type copy = value; return copy; }
};
template<class B> using Value = typename B::value_type;
template<class T> using Ref = T &;
template<class T> using Wrapper = Box<T>;
template<unsigned long... Ns> using Indices = std::index_sequence<Ns...>;
template<class... T> constexpr int default_size(int n = sizeof...(T)) { return n; }
template<class T> constexpr T default_value(T n = 42) { return n; }
static_assert(default_size<>() == 0 && default_size<int, long>() == 2);
static_assert(default_size<int>(42) == 42 && default_value<long>() == 42);
static_assert(std::is_same_v<Wrapper<long>, Box<long>>);
static_assert(std::is_same_v<Value<Box<int>>, int>);
static_assert(std::is_same_v<Ref<int>, int &>);
static_assert(std::is_same_v<Box<int>::reference, int &>);
static_assert(std::is_same_v<Indices<>, std::integer_sequence<unsigned long>>);
static_assert(std::is_same_v<Indices<2, 3>, std::integer_sequence<unsigned long, 2, 3>>);
static_assert(Indices<2, 3, 5>::size() == 3);
static_assert(std::is_same_v<std::integer_sequence<int, 2>::value_type, int>);
static_assert(std::is_same_v<std::pair<int, long>::second_type, long>);
static_assert(std::is_same_v<std::true_type, std::integral_constant<bool, true>>);
static_assert(std::is_same_v<std::true_type::type::value_type, bool>);

template<class...> struct Layout;
template<class... T> struct Layout {
    static constexpr unsigned long count = sizeof...(T);
    static constexpr unsigned long bytes = (0UL + ... + sizeof(T));
    static constexpr long sum(T... xs) { return (0L + ... + xs); }
    long product(const T &... factors) const { return (1L * ... * factors); }
    void bump(T &... refs) const { (++refs, ...); }
};
template<class First, typename... Rest> struct Row {
    First head;
    static constexpr int tail = Layout<Rest...>::count;
    static constexpr int width = Layout<First, Rest...>::bytes;
};
template<int... N> struct Numbers {
    static constexpr int sum = (0 + ... + N);
    int add(int n) const { return (n + ... + N); }
};
template<auto... V> struct Constants {
    static constexpr unsigned long bytes = (0UL + ... + sizeof(V));
};
template<class T, unsigned... N> struct Offsets {
    static constexpr unsigned long bytes = (0UL + ... + (sizeof(T) * N));
};
template<class T, unsigned... N> using Prepend = Offsets<T, 1, N...>;
template<class T, auto... N> struct Typed {
    static constexpr unsigned long bytes = (sizeof(T) + ... + sizeof(N));
};
template<class T, unsigned long N> constexpr unsigned long capacity() { return sizeof(T) * N; }
static_assert(Prepend<int, 2, 3>::bytes == 24);
static_assert(Offsets<char, 4294967295U>::bytes == 4294967295UL);
static_assert(Typed<int, true, 2L, 3U>::bytes == 17);
static_assert(!std::is_same_v<Typed<int, 1>, Typed<int, 1U>>);
static_assert(capacity<short, 4294967296UL>() == 8589934592UL);
template<class T, T... N> struct Sequence {
    static constexpr T sum = (0 + ... + N);
    static constexpr unsigned long count = std::integer_sequence<T, N...>::size();
};
template<class T, T... N> constexpr auto sum_as() { return (T(0) + ... + N); }
template<class... T> constexpr auto sizes() { return Numbers<sizeof(T)...>::sum; }
template<int... N> constexpr auto twice() { return Numbers<(2 * N)...>::sum; }
template<typename... T> struct Tags {};
static_assert(Layout<>::count == 0 && Layout<>::bytes == 0);
static_assert(Layout<int, char, long>::bytes == 13);
static_assert(Layout<>::sum() == 0 && Layout<int, long>::sum(20, 22L) == 42);
static_assert(Row<int>::tail == 0 && Row<int, char, long>::width == 13);
static_assert(Numbers<>::sum == 0 && Numbers<44, -2>::sum == 42);
static_assert(Constants<1, true, 1L>::bytes == 13);
static_assert(Sequence<int, -2, 44>::sum == 42);
static_assert(Sequence<unsigned char, 1, 2, 3>::count == 3);
static_assert(Sequence<long>::count == 0);
static_assert(sum_as<int, 1, 41>() == 42 && sum_as<long>() == 0);
static_assert(sizes<int, long, char>() == 13 && sizes<>() == 0);
static_assert(twice<10, 11>() == 42 && twice<>() == 0);
static_assert(std::is_same_v<Numbers<40+2>, Numbers<42>>);
static_assert(!std::is_same_v<Constants<1>, Constants<true>>);
static_assert(!std::is_same_v<Tags<int, long>, Tags<long, int>>);
static_assert(!std::is_same_v<Tags<int &>, Tags<int &&>>);
static_assert(!std::is_same_v<Tags<>, Tags<Tags<>>>);
static_assert(std::is_same_v<std::make_index_sequence<3>, std::index_sequence<0, 1, 2>>);
static_assert(std::is_same_v<std::index_sequence_for<int, long>, Indices<0, 1>>);
static_assert(std::is_same_v<std::make_integer_sequence<int, 0>, std::integer_sequence<int>>);
static_assert(!std::is_same_v<std::make_index_sequence<3>, std::index_sequence<0, 2, 1>>);
static_assert(std::make_index_sequence<256>::size() == 256);
template<class T, class... Rest> int describe(Tags<T, Rest...>) {
    return sizeof(T) * 10 + sizeof...(Rest);
}
template<class... T> int list_size(const Tags<T...> &tags) { return sizeof...(T); }
template<unsigned long... I> int indexed(int *p, std::index_sequence<I...>) {
    return (0 + ... + p[I]);
}
template<class T, T... I> int count_values(std::integer_sequence<T, I...>) {
    return (0 + ... + I);
}
template<class...> struct Width;
template<> struct Width<> { static const int value = 0; };
template<class Head, class... Tail> struct Width<Head, Tail...> {
    static const int value = sizeof(Head) + Width<Tail...>::value;
};
template<class... Args> struct Match { static const int id = 0; };
template<class T> struct Match<T, T> { static const int id = 1; };
template<> struct Match<long, long> { static const int id = 2; };
template<int N> struct Special { static const int value = N; };
template<> struct Special<6 * 7> { static const int value = 7; };
static_assert(Width<>::value == 0 && Width<int, long, char>::value == 13);
static_assert(Match<int, long>::id == 0 && Match<int, int>::id == 1);
static_assert(Match<int &, int &&>::id == 0 && Match<long, long>::id == 2);
static_assert(Special<42>::value == 7 && Special<21>::value == 21);
// Match the primary container and each nested type, including reference categories.
template<class...> struct Other {};
template<class> struct Measure { static constexpr int n = -1; };
template<class... A> struct Measure<Tags<A...>> {
    static constexpr int n = sizeof...(A);
    static int bytes() { return (0 + ... + sizeof(A)); }
};
template<class, class> struct Align { static constexpr int n = -1; };
template<class... A> struct Align<Tags<A...>, Other<A...>> {
    static constexpr int n = sizeof...(A);
};
template<class, class> struct Extend;
template<class Head, class... Rest> struct Extend<Head, Tags<Rest...>> {
    using type = Tags<Rest..., Head>;
};
template<class Head, class... Rest> struct Extend<Other<Rest...>, Head> {
    using type = Other<Head, Rest...>;
};
static_assert(Measure<Tags<>>::n == 0 && Measure<Other<>>::n == -1);
static_assert(Measure<const Tags<int>>::n == -1 && Measure<Tags<int> &>::n == -1);
static_assert(Align<Tags<>, Other<>>::n == 0 && Align<Tags<>, Other<int>>::n == -1);
static_assert(Align<Tags<int, long>, Other<long, int>>::n == -1);
static_assert(Align<Tags<int &>, Other<int &&>>::n == -1);
static_assert(Align<Tags<int &>, Other<const int &>>::n == -1);
static_assert(Align<Tags<int, const long &>, Other<int, const long &>>::n == 2);
static_assert(Align<Tags<int>, Tags<int>>::n == -1);
static_assert(std::is_same_v<Extend<long &, Tags<int>>::type, Tags<int, long &>>);
static_assert(std::is_same_v<Extend<Other<char>, int &&>::type, Other<int &&, char>>);
static_assert(std::is_same_v<Extend<int, Tags<>>::type, Tags<int>>);

template<class T> struct ByPointer { using type = T *; };
template<class T> struct ByReference { using type = T &; };
template<class T> using AddConst = const T;
template<template<class> class... M> struct Models {
    static constexpr int count = sizeof...(M);
};
template<class T, template<class> typename... F> struct Apply {
    using types = Tags<typename F<T>::type...>;
    using models = Models<F...>;
    static int count() { return sizeof...(F); }
};
template<class T, template<class> class... M> using Map = Tags<M<T>...>;
using Applied = Apply<int, ByPointer, ByReference>;
static_assert(Models<>::count == 0 && Models<ByPointer, ByPointer>::count == 2);
static_assert(std::is_same_v<Apply<int>::types, Tags<>>);
static_assert(std::is_same_v<Applied::types, Tags<int *, int &>>);
static_assert(std::is_same_v<Applied::models, Models<ByPointer, ByReference>>);
static_assert(!std::is_same_v<Applied::models, Models<ByReference, ByPointer>>);
static_assert(std::is_same_v<Map<long, AddConst, ByPointer>, Tags<const long, ByPointer<long>>>);
static_assert(std::is_same_v<Map<long>, Tags<>>);

// A class need not be complete to bind its primary and arguments.
template<class> struct Deferred;
template<class> struct Pending;
template<class...> struct Uniform { static constexpr int count = -1; };
template<class T, template<class> class... M> struct Uniform<M<T>...> {
    using element = T;
    using templates = Models<M...>;
    static constexpr int count = sizeof...(M);
};
using PairOfModels = Uniform<Deferred<int &>, Pending<int &>>;
static_assert(Uniform<>::count == -1 && Uniform<int>::count == -1);
static_assert(PairOfModels::count == 2);
static_assert(std::is_same_v<PairOfModels::element, int &>);
static_assert(std::is_same_v<PairOfModels::templates, Models<Deferred, Pending>>);
static_assert(Uniform<Deferred<int>, Pending<long>>::count == -1);
static_assert(Uniform<Deferred<int &>, Deferred<int &&>>::count == -1);
static_assert(Uniform<Deferred<int>, const Pending<int>>::count == -1);
static_assert(Uniform<ByPointer<int>, Pending<int>>::count == 2);
static_assert(Uniform<Deferred<const int>, Pending<int>>::count == -1);
static_assert(Uniform<Pending<int>, Pending<int>>::count == 2);
Pending<long> *before_specialization;
const Deferred<long> *early;
template<class T> struct Deferred { T value; };
Deferred<long> complete{42};
static_assert(sizeof(*early) == sizeof(long));
template<> struct Pending<long> { long n; };
static_assert(sizeof(Pending<long>) == sizeof(long));
static_assert(sizeof(*before_specialization) == sizeof(long));

template<int... Values> struct Lookup {
    static constexpr int data[sizeof...(Values)] = {Values...};
    static constexpr int twice[2 + sizeof...(Values)] = {0, (2 * Values)..., -1};
};
static_assert(Lookup<19, 23>::data[0] + Lookup<19, 23>::data[1] == 42);
static_assert(Lookup<10, 11>::twice[1] + Lookup<10, 11>::twice[2] == 42);
template<int... A> struct Zip {
    template<int... B> static int *data() {
        static int result[] = {(A + B)..., -1};
        return result;
    }
};
template<class... A> struct Sizes {
    template<class... B> static unsigned long sum() {
        static constexpr unsigned long data[] = {0UL, (sizeof(A) + sizeof(B))...};
        return data[0] + data[sizeof...(B)];
    }
};
template<class... T> int total(T... args) {
    int a[] = {0, args..., (args + 1)...};
    int sum = 0;
    for (int x : a) sum += x;
    return sum;
}

int main() {
    if (total() != 0 || total(9, 11) != 42) return 15;
    int *p = Zip<10, 20>::data<9, 3>();
    if (p[0] + p[1] != 42 || p[2] != -1 || Zip<>::data<>()[0] != -1) return 16;
    ++p[0];
    if (Zip<10, 20>::data<9, 3>()[0] != 20 || Zip<10, 20>::data<9, 4>()[0] != 19) return 17;
    if (Sizes<int, long>::sum<char, short>() != 10 || Sizes<>::sum<>() != 0) return 18;
    early = &complete;
    if (early->value != 42) return 14;
    if (Applied::count() != 2 || Apply<int>::count() != 0) return 13;
    if (Measure<Tags<int, long>>::bytes() != 12 || Measure<Tags<>>::bytes() != 0) return 12;
    Tags<int, char, long> tags;
    if (describe(tags) != 42 || describe<int, char>(tags) != 42 || list_size(tags) != 3) return 7;
    if (describe<int, char, long>(Tags<int, char, long>()) != 42) return 8;
    int values[3] = {19, 11, 12};
    if (indexed(values, std::make_index_sequence<3>()) != 42) return 9;
    if (indexed(values, std::index_sequence<>()) != 0) return 10;
    if (count_values(std::make_integer_sequence<int, 5>()) != 10) return 11;
    Wrapper<int> box{40};
    Box<int>::reference ref = box.value;
    ref += 2;
    Value<Box<int>> answer = box.get();
    if (answer != 42) return 6;
    if (Width<long, short, int>::value != 14 || Match<char, char>::id != 1) return 5;
    Layout<> empty;
    empty.bump();
    if (empty.product() != 1) return 1;
    Layout<int, long> pair;
    int x = 5;
    long y = 6;
    pair.bump(x, y);
    if (x != 6 || y != 7 || pair.product(x, y) != 42) return 2;
    Numbers<1, 2, 3> seq;
    if (seq.add(36) != 42) return 3;
    Row<int, long, short> row{42};
    if (row.head != 42 || row.tail != 2) return 4;
    return 0;
}
