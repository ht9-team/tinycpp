#include <type_traits>

template<class> struct Box {};
template<class, class> struct Pair {};
template<class...> struct Types {};
template<class> struct Trait { static constexpr int value = 0; };
template<class U> struct Trait<Box<U>>;
Trait<Box<int>> *pending;
template<class T> struct Trait<Box<T>> { using type = T; };
template<class T> struct Trait<const Box<T>> { static constexpr int value = 1; };
template<class T> struct Trait<Pair<T,T>> { static constexpr int value = 2; };
template<class T, class U> struct Trait<Pair<T,U>> { static constexpr int value = 3; };
template<class H, class... T> struct Trait<Types<H,T...>> {
    using head = H;
    using tail = Types<T...>;
    static constexpr int value = 4 + sizeof...(T);
};
template<class... T> struct Trait<Types<T...>> { static constexpr int value = 8; };
template<int, class> struct Select;
template<class H, class... T> struct Select<0,Types<H,T...>> { using type = H; };
template<int I, class... T> struct Code { static constexpr int value = I + sizeof...(T); };
template<int I, class... T> int total(T... v) { return I + (0 + ... + v); }
template<int I, class... T> int grade(Types<T...>) { return I + sizeof...(T); }

template<class... T> int rank_list(Types<T...>) { return 0; }
template<class T> int rank_list(Types<T>) { return std::is_same_v<T,int&> ? 1 : 2; }
template<class A, class B> int rank_list(Types<B,A>) { return sizeof(B) * 10 + sizeof(A); }
template<class T> int one(Types<T>) { return sizeof(T); }

static_assert(Trait<int>::value == 0);
static_assert(std::is_same_v<Trait<Box<int&>>::type, int&>);
static_assert(std::is_same_v<Trait<Box<const int&&>>::type, const int&&>);
static_assert(Trait<const Box<int>>::value == 1);
static_assert(Trait<Pair<int&,int&>>::value == 2);
static_assert(Trait<Pair<int&,int>>::value == 3);
static_assert(Trait<Pair<int,long>>::value == 3);
static_assert(Trait<Types<>>::value == 8);
static_assert(Trait<Types<long>>::value == 4);
static_assert(Trait<Types<int,long,char>>::value == 6);
static_assert(std::is_same_v<Trait<Types<int,long,char>>::tail, Types<long,char>>);
static_assert(std::is_same_v<Select<0,Types<long&,char>>::type, long&>);
static_assert(Code<40,int,long>::value == 42 && Code<3>::value == 3);
static_assert(!std::is_same_v<Code<3,int>,Code<3,long>>);
int main() {
    Trait<Box<int>> complete;
    pending = &complete;
    Types<int,long> two;
    Types<> zero;
    Types<int&> ref;
    Types<short> single;
    Types<int,long,char> many;
    if (rank_list(zero) || rank_list(many) || rank_list(ref) != 1) return 1;
    if (rank_list(single) != 2 || rank_list(two) != 48 || one(single) != 2) return 2;
    return total<40>(1,1L) != 42 || total<42>() != 42 ||
           total<39,int,long>(1,2L) != 42 || grade<40>(two) != 42;
}
