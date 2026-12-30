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
