// Clang on the Linux runner accepts this as C++17 but cannot emit it.
struct Item { unsigned a : 3; int b : 5; };
int calls;
bool select_first() { return ++calls == 1; }
int main() {
    Item x{3, -5}, y{7, -1};
    (select_first() ? x.b : y.b) -= 2;
    if (calls != 1 || x.b != -7 || x.a != 3 || y.b != -1) return 1;
    if ((select_first() ? x.b : y.b)++ != -1 || y.b || y.a != 7 || calls != 2) return 2;
    return 0;
}
