#include <type_traits>

struct alignas(64) Block { char byte; };
struct alignas(4096) Page { int number; };
Page global_page{19};
using Rows = const Block[][3];
using Size = decltype(sizeof(0));
static_assert(std::alignment_of<int>::value == alignof(int));
static_assert(std::alignment_of_v<const volatile short> == alignof(short));
static_assert(std::alignment_of<Block[2]>::value == 64);
static_assert(std::alignment_of_v<Rows> == 64);
static_assert(std::alignment_of_v<const Block &> == 64);
static_assert(std::alignment_of_v<Block &&> == 64);
static_assert(std::alignment_of_v<Block *> == alignof(void *));
static_assert(std::is_same_v<decltype(std::alignment_of<Block>::value), const Size>);
static_assert(std::is_same_v<decltype(std::alignment_of_v<Block>), const Size>);

constexpr std::integral_constant<int, 42> answer{};
constexpr int converted = answer;
static_assert(converted == 42 && answer() == 42);
static_assert(noexcept(answer()));

// The argument supplies a size, never the template parameter T.
template<class T> bool fits(decltype(alignof(T)) n) {
    return n != 0 && n % std::alignment_of_v<T> == 0;
}
template bool fits<Block>(Size);

// Deduce T solely from the second argument, then substitute the first.
template<class T> bool aligned(decltype(alignof(T)) n, const T *p) {
    return fits<T>(n) && reinterpret_cast<Size>(p) % n == 0;
}

Page make_page(int n) { return Page{n}; }
int read_page(const Page &page = make_page(23)) {
    return aligned(4096, &page) ? page.number : -1;
}
int default_page() { return read_page(); }

int main() {
    Block blocks[2] = {};
    if (!fits<Block>(128) || fits<Block>(32)) return 1;
    if (!aligned(64, &blocks[1]) || aligned(32, &blocks[0]) || aligned(0, &blocks[0])) return 2;
    if (!aligned(alignof(char), &blocks[1].byte)) return 3;
    Page pages[2] = {{19}, {23}};
    if (!aligned(4096, &global_page) || !aligned(4096, &pages[1])) return 4;
    if (default_page() + read_page(global_page) != 42 || read_page(Page{42}) != 42) return 5;
    // Implicit allocation declarations are available without <new>.
    auto *heap = new Page[2]();
    if (!aligned(4096, &heap[1]) || heap[1].number) return 6;
    delete[] heap;
    return 0;
}
