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
