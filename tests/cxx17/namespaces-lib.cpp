namespace calc {
    int offset = 0;
    using Wide = long;
    int add(int x) { return x + offset; }
}
namespace other {
    int add(int x) { return x + 1; }
}
namespace calc {
    Wide add(Wide x) { return x + offset; }
    int merge(int *x, int *y) { return *x + *y; }
}

namespace calc::detail {
    int bias = 2;
    Wide total(int *first, int *second) { return *first + *second + bias + offset; }
}
namespace calc {
    namespace detail {
        namespace nested {
            int scaled(int n) { return n * bias + offset; }
        }
    }
}
namespace calc::detail::nested {
    int total(int n) { return scaled(n) + 1; }
}
