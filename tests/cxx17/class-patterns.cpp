template<class, class> struct Equal;
template<class T> struct Equal<T, T> { static constexpr int width = sizeof(T); };
template<class, class> struct Pair { static constexpr int id = 0; };
template<class T> struct Pair<T, T> { static constexpr int id = 1; };
template<class T> struct Pair<int, T> { static constexpr int id = sizeof(T); };
template<class T> struct Pair<T, const long &> { static constexpr int id = sizeof(T) + 1; };
template<class T> struct Pair<T, long &&> { static constexpr int id = 12; };
template<> struct Pair<int, int> { static constexpr int id = 42; };
static_assert(Pair<float, double>::id == 0 && Pair<char, char>::id == 1);
static_assert(Pair<int, long>::id == 8 && Pair<char, const long &>::id == 2);
static_assert(Pair<float, long &>::id == 0 && Pair<char, long &&>::id == 12);
static_assert(Pair<int, int>::id == 42);

template<class> struct Form;
template<class T> struct Form<T *> { static constexpr int id = 1; };
template<class T> struct Form<const T> { static constexpr int id = 2; };
template<class T> struct Form<T *const> { static constexpr int id = 3; };
template<class T> struct Form<T &> { static constexpr int id = 4; };
template<class T> struct Form<T &&> { static constexpr int id = 5; };
template<class T> struct Form { static constexpr int id = 0; };
template<> struct Form<int *> { static constexpr int id = 6; };
static_assert(Form<int>::id == 0 && Form<char *>::id == 1);
static_assert(Form<const int>::id == 2 && Form<const int *const>::id == 3);
static_assert(Form<const int &>::id == 4 && Form<int *&&>::id == 5);
static_assert(Form<int *>::id == 6 && Form<const int *>::id == 1);

template<class> struct ArrayCase;
template<class U> struct ArrayCase<U[]>;
template<class T> struct ArrayCase<T[]> {
    using element_type = T;
    static constexpr int id = 1;
};
template<class> struct ArrayCase { static constexpr int id = 0; };
template<class T, T N> struct ArrayCase<int[N]> { static constexpr int id = N; };
using Open = int[];
struct Incomplete;
static_assert(ArrayCase<Open>::id == 1 && ArrayCase<int[4]>::id == 4);
static_assert(ArrayCase<Open &>::id == 0 && ArrayCase<Open &&>::id == 0);
static_assert(ArrayCase<Open *>::id == 0 && ArrayCase<long[3]>::id == 0);
static_assert(ArrayCase<Incomplete[]>::id == 1 && ArrayCase<Incomplete[3]>::id == 0);
static_assert(Equal<ArrayCase<const volatile int[]>::element_type, const volatile int>::width == sizeof(int));
static_assert(Equal<ArrayCase<const int[][3]>::element_type, const int[3]>::width == 3 * sizeof(int));

// Replaying a function returning a constructed class must not treat the
// first pack name as the expression initializing a global object.
template<class T> struct Result {
    T value;
    explicit Result(T n) : value(n) {}
};
template<class T, class... A> Result<T> result(A &&...args) {
    return Result<T>(T(args...));
}
template<class... A> auto &first_ref(A &...args) { return (args, ...); }

template<class... T> struct List { static constexpr int id = 0; };
template<class T> struct List<T *> { static constexpr int id = 1; };
static_assert(List<int *>::id == 1 && List<int *, char>::id == 0);
template<class> struct Later;
template<class T> struct Later { T item; };
template<int N> struct Number {
    static constexpr int value = N;
    int add(int n) const { return value + n; }
};
template<auto N> struct Constant {
    static constexpr int width = sizeof(N);
    static constexpr bool flag = N != 0;
};
template<class T, int N> struct Shift { static constexpr int step = N; };
template<int> int use_lambda() {
    auto [value] = []{ return Later<int>{42}; }();
    return value;
}
template<class> int anonymous() { return 42; }
auto wide() {
    if constexpr (sizeof(int) == 3) return 42;
    else return 42L;
}
static_assert(Equal<decltype(wide()), long>::width == 8);
static_assert(Number<-3>::value == -3);
static_assert(Constant<true>::width == sizeof(bool) && Constant<true>::flag);
static_assert(Constant<1L>::width == 8 && Constant<1>::width == 4);
static_assert(Shift<char, -4>::step == -4);
template<class T, T N> inline constexpr T number = N;
template<class T> constexpr auto bytes = sizeof(T);
template<auto V> constexpr auto twice = V + V;
template<class T, T N> constexpr T fetch() { return number<T, N>; }
static_assert(number<int, 42> == 42);
static_assert(bytes<long> == 8 && twice<21> == 42);
static_assert(fetch<unsigned char, 42>() == 42);
int predicate();
int predicate(int);
template<bool predicate> int param_shadow() {
    if constexpr (predicate) return 1;
    return 2;
}
template<class> int local_shadow() {
    constexpr bool predicate = false;
    if constexpr (predicate) return 3;
    return 4;
}
int main() {
    int x = 42;
    if (result<int>().value || result<int>(x).value != 42 || &first_ref(x) != &x) return 31;
    if (param_shadow<true>() != 1 || local_shadow<int>() != 4) return 3;
    if (&number<int, 40+2> != &number<int, 42>) return 4;
    if (&number<int, 1> == &number<int, 2>) return 5;
    Number<1 + 1> n;
    Number<2> &ref = n;
    if (ref.add(40) != 42 || anonymous<char>() != 42) return 1;
    return use_lambda<0>() != 42;
}
