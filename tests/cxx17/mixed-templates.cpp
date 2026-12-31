struct Source {
    int bias;
    template<class T> static T &slot(T &n) { return n; }
    template<class T> static int eval(T n);
    template<class T> int eval(T *p) const;
    template<class T> int twice(T *p) const { return bias + *p; }
    static int twice(int n) { return n * 2; }
    int other(int n) const { return bias + n; }
    template<class T> static int other(T n) { return n * 2; }
    int implicit(int *p) const { return eval(p) + eval(21); }
};
template<class T> int Source::eval(T n) { return n * 2; }
template<class T> int Source::eval(T *p) const { return bias + *p; }
struct View : Source {
    using Source::slot, Source::eval, Source::twice, Source::other;
};
struct Secret {
protected:
    template<class T> static int convert(T n) noexcept { return n + 2; }
    template<class T> int convert(T *p) const & { return *p + 1; }
};
struct Open : Secret { using Secret::convert; };
struct Fixed {
    int f(int) const { return 42; }
    template<class T> int f(T) const { return 21; }
};
struct Choice : Fixed { using Fixed::f; };
int calls;
Source &access(Source &s) { ++calls; return s; }
int main() {
    int n = 2;
    Source s{40};
    if (&View::slot<int>(n) != &n || &View::slot(n) != &n) return 7;
    if (Source::eval(21) != 42 || s.eval(&n) != 42 || s.implicit(&n) != 84) return 1;
    if (access(s).eval(21) != 42 || calls != 1 || access(s).eval(&n) != 42 || calls != 2) return 2;
    if (Source::twice(21) != 42 || s.twice(&n) != 42 || s.other(2) != 42 || Source::other(21L) != 42) return 3;
    int (*eval)(int) = &Source::eval;
    int (Source::*apply)(int *) const = &View::eval;
    int (*twice)(int) = View::twice;
    if (eval(21) != 42 || (s.*apply)(&n) != 42 || twice(21) != 42) return 4;
    int (*first)(int) noexcept = &Open::convert<int>;
    int (*second)(int) = Open::convert;
    int (Secret::*third)(int *) const & = &Open::convert<int>;
    Open o;
    int x = 41;
    if (first(40) != 42 || second(40) != 42 || (o.*third)(&x) != 42) return 5;
    int (Fixed::*plain)(int) const = &Choice::f;
    int (Fixed::*explicit_id)(int) const = &Choice::f<int>;
    Choice c;
    if ((c.*plain)(0) != 42 || (c.*explicit_id)(0) != 21) return 6;
    return 0;
}
