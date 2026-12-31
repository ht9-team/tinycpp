struct Empty {};
struct Pair { int first, second; };
struct Table { Pair head; int tail[3]; };
Pair factory();
const Empty empty = Empty();
const Pair fixed = decltype(factory()){40, 2};
Pair writable = Pair{20, 21};
Pair zero = Pair();
Table table = Table{{20, 1}, {1, 2, 18}};
constexpr int numbers[] = {11, 42};
struct Cursor { const int *p; };
Cursor cursor = Cursor{numbers + 1};
struct Op { int plus(int n) const { return n + 2; } };
struct Dispatch { int (Op::*call)(int) const; };
Dispatch dispatch = Dispatch{&Op::plus};

int main() {
    if (sizeof(empty) != 1 || fixed.first + fixed.second != 42) return 1;
    ++writable.first;
    if (writable.first + writable.second != 42 || zero.first || zero.second) return 2;
    if (table.head.first + table.head.second + table.tail[0] + table.tail[1] + table.tail[2] != 42) return 3;
    if (cursor.p != numbers + 1 || *cursor.p != 42) return 4;
    Op op;
    return (op.*dispatch.call)(40) != 42;
}
