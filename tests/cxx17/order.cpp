int &pick(int &a, int &b, bool select);
int ignore(int, long, int);
int catch_all(...);
struct Box {
    int value;
    int &get();
    int read(int);
};
Box &before(Box &box);
int after();
int main() {
    int a = 5, b = 7;
    pick(a, b, false) = 42;
    if (a != 5 || b != 42) return 1;
    int &ref = (a += 2);
    if (&ref != &a || ref != 7) return 2;
    (a = 9) = 11;
    if (a != 11) return 3;
    Box box = {4};
    box.get() = 38;
    if (before(box).read(after()) != 42) return 4;
    if (ignore(1, 2, 3) != 3 || catch_all(0, 2, 3, 4, 5, 6, 7) != 42) return 5;
    typedef int (*Call)(int, long, int);
    Call call = ignore;
    if (call(0, 0L, call(0, 0L, 42)) != 42) return 6;
    return 0;
}
