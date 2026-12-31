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

struct alignas(32) Sample32 { long reading; };
struct alignas(64) Entry64 { int key; Sample32 sample; };
struct Batch128 { int origin; alignas(128) Entry64 entry; int revision; };
static_assert(alignof(Sample32) == 32 && sizeof(Sample32) == 32);
static_assert(alignof(Entry64) == 64 && sizeof(Entry64) == 64);
static_assert(alignof(Batch128) == 128 && sizeof(Batch128) == 256);
static_assert(alignof(decltype(Batch128::entry)) == 64);
extern Batch128 original_batch;
Entry64 relabel_entry(Entry64 entry, int key);
Batch128 revise_batch(int, int, int, int, int, int, Sample32, long, Entry64, int, Batch128, int);
Sample32 adjusted_sample(Entry64, int, double, Sample32, long, double);
int stacked_entry(int, int, int, int, int, int, int, Entry64, int);
