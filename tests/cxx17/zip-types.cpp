#include <type_traits>

template<class A, class B> struct Link {};
template<class... T> struct List { static constexpr int tag = sizeof...(T); };
template<class V> struct List<Link<char,V>> { static constexpr int tag = 10; };
template<> struct List<Link<char,int>> { static constexpr int tag = 20; };
template<class A, class B> struct List<Link<A,B>,Link<A,B>> {
    static constexpr int tag = 30;
};
template<class... A> struct Zip {
    template<class... B> struct With {
        using type = List<Link<A,B>...>;
    };
};
using Empty = Zip<>::With<>::type;
using Mixed = Zip<short,int>::With<long,char>::type;
using Equal = Zip<int,int>::With<long,long>::type;
static_assert(std::is_same_v<Empty,List<>>);
static_assert(std::is_same_v<Mixed,List<Link<short,long>,Link<int,char>>>);
static_assert(Zip<char>::With<long>::type::tag == 10);
static_assert(Zip<char>::With<int>::type::tag == 20);
static_assert(Zip<int,int>::With<short,long>::type::tag == 2);
static_assert(Zip<int,long>::With<short,short>::type::tag == 2);
int main() { return Empty::tag || Mixed::tag != 2 || Equal::tag != 30; }
