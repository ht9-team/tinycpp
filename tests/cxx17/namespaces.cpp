namespace calc {
    using Wide = long;
    extern int offset;
    int add(int);
    Wide add(Wide);
    int merge(int *, int *);
}
namespace other { int add(int); }
namespace calc {
    namespace detail {
        extern int bias;
        Wide total(int *, int *);
    }
}
namespace calc::detail::nested {
    int scaled(int);
    int total(int);
}
using calc::Wide;
int main() {
    Wide n = 39;
    int a = 20, b = 22;
    calc::offset = 3;
    {
        using calc::add;
        if (add(n) != 42 || add(39) != 42) return 1;
    }
    if (other::add(39) != 40) return 2;
    if (calc::merge(&a, &b) != 42) return 3;
    using calc::detail::total;
    if (total(&a, &b) != 47 || calc::detail::bias != 2) return 4;
    calc::detail::bias = 3;
    if (calc::detail::nested::scaled(13) != 42) return 5;
    if (calc::detail::nested::total(13) != 43) return 6;
    return 0;
}
