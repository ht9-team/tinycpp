int &pick(int &a, int &b, bool select) { return select ? a : b; }
int ignore(int, long, int last) { return last; }
int catch_all(...) { return 42; }
struct Box {
    int value;
    int &get();
    int read(int);
};
int &Box::get() { return value; }
int Box::read(int x) { return value + x; }
int stage = 0;
Box &before(Box &box) {
    stage = 1;
    return box;
}
int after() { return stage == 1 ? 4 : 0; }
