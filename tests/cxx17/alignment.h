struct alignas(16) ShortRow;
struct alignas(16) ShortRow { int value; };
struct alignas(16) RealRow { double value; };
struct alignas(16) WideRow { long x, y; };
struct Row { char tag; alignas(16) int x; int y; };
struct alignas(long) EmptyRow {};
struct WithBase : EmptyRow { char tag; alignas(16) int x; };
static_assert(alignof(ShortRow) == 16 && sizeof(ShortRow) == 16);
static_assert(alignof(EmptyRow) == 8 && sizeof(EmptyRow) == 8);
static_assert(alignof(Row) == 16 && sizeof(Row) == 32);
static_assert(alignof(WithBase) == 16 && sizeof(WithBase) == 32);
static_assert(alignof(decltype(Row::x)) == alignof(int));

ShortRow shift(ShortRow r, int delta);
RealRow scale(RealRow r, int factor);
long stack_row(int, int, int, int, int, int, int, WideRow, int);
int check_row(Row arg, int expected);

struct Tag {};
struct alignas(16) Flag : Tag {};
EmptyRow make_empty(int &calls);
int empty_args(Tag, int, EmptyRow, int, Flag, int);
int empty_stack(int, int, int, int, int, int, Tag, int, Flag, int);

template<class... Ts> struct alignas(Ts...) Storage { char byte; };
template<class... Ts> struct Cell { alignas(alignof(Ts)...) char byte; };
static_assert(alignof(Storage<>) == 1);
static_assert(alignof(Storage<char, int, long>) == 8);
static_assert(sizeof(Storage<int, ShortRow>) == 16);
static_assert(alignof(Cell<>) == 1 && alignof(Cell<short, int, double>) == 8);
static_assert(alignof(int[]) == alignof(int) && alignof(long[][3]) == 8);

template<class... Outer> struct Matrix {
    template<class... Inner>
    struct alignas(alignof(Outer) * alignof(Inner)...) RowType { char byte; };
};
using BothEmpty = Matrix<>::RowType<>;
using Combined = Matrix<char, short>::RowType<int, long>;
static_assert(alignof(BothEmpty) == 1 && alignof(Combined) == 16);

Row build_aligned(int, int, int, int, int, long, int);
int aligned_recursion(int depth, int seed);


struct DataPage {
    char tag;
    alignas(256) static int number;
    alignas(64) static unsigned char bytes[3];
};
static_assert(sizeof(DataPage) == 1 && alignof(DataPage) == 1);
