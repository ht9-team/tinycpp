namespace {
int count = 20;
int data[2] = {3, 4};
auto &[first, second] = data;
}
namespace {
int read() { return count; }
}
namespace detail {
namespace { int hidden = 9; }
int get() { return hidden; }
}
int other();
int main() {
    if (read() + other() != 42 || detail::get() != 9 || detail::hidden != 9) return 1;
    ++first;
    return count != 20 || first != second || &first != data;
}
