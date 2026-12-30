// Clang on the Linux runner accepts this as C++17 but cannot emit it.
struct Item { unsigned a : 3; int b : 5; };
struct Layout { unsigned a : 3, b : 9, c : 4; };
int calls;
bool select_first() { return ++calls == 1; }
int main() {
    Item x{3, -5}, y{7, -1};
    (select_first() ? x.b : y.b) -= 2;
    if (calls != 1 || x.b != -7 || x.a != 3 || y.b != -1) return 1;
    if ((select_first() ? x.b : y.b)++ != -1 || y.b || y.a != 7 || calls != 2) return 2;
    calls = 0;
    Layout row{7, 200, 11};
    if ((select_first() ? row.a : row.b)++ != 7 || row.a || row.b != 200 || calls != 1) return 3;
    (select_first() ? row.a : row.b) += 42;
    if (row.b != 242 || row.c != 11 || calls != 2) return 4;
    unsigned ordinary = 4000;
    (calls == 2 ? ordinary : row.c) += 100;
    if (ordinary != 4100 || row.c != 11) return 5;
    ++(calls == 2 ? row.c : ordinary);
    (calls == 2 ? row.c : ordinary) += 1;
    if (row.c != 13 || ordinary != 4100) return 6;
    (calls == 1 ? row.a : (calls == 2 ? row.b : row.c)) /= 2;
    if (row.b != 121 || row.c != 13 || row.a != 0) return 7;
    unsigned input = 10;
    (calls == 2 ? row.a : row.b) = input;
    (calls == 2 ? row.a : row.b) += 3;
    if (row.a != 5 || row.b != 121 || row.c != 13) return 8;
    return 0;
}
