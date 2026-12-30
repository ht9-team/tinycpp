int serial;
int next_number() { return ++serial; }
struct Row {
    int first = next_number();
    int twice = first * 2;
    int *address = &first;
};
Row global;

struct Reading {
    virtual int read() const { return 11; }
    int base = read();
    virtual void consume() = 0;
};
struct Meter : Reading {
    int read() const override { return 22; }
    void consume() override {}
    int derived = this->read();
    int selected = next_number();
    Meter() : Reading(), selected(42) {}
    Meter(int n) : Reading{}, derived(n) {}
};
int choose() { return -1; }
struct Deferred {
    int n = 20;
    int a = choose(), b{this->choose()};
    int low = n < 42, high = n > 42;
    int &alias = last;
    int *address = &last;
    int size = sizeof(Deferred);
    int last = 42;
    int choose() { return n++; }
};
Deferred later;
template<class A, class B> struct PairSize {
    static constexpr int bytes = sizeof(A) + sizeof(B);
};
struct Commas {
    int pair = PairSize<int, int>::bytes, next = pair + 1;
    int combined = add(next, pair);
    static int add(int a, int b) { return a + b; }
};
int main() {
    if (serial != 1 || global.first != 1 || global.twice != 2 || global.address != &global.first) return 1;
    Row rows[2];
    if (serial != 3 || rows[0].twice != 4 || rows[1].twice != 6 || rows[1].address != &rows[1].first) return 2;
    Row explicit_value{42};
    if (serial != 3 || explicit_value.twice != 84 || explicit_value.address != &explicit_value.first) return 3;
    Row copy = rows[1];
    if (serial != 3 || copy.address != &rows[1].first) return 4;
    Meter first;
    if (first.base != 11 || first.derived != 22 || first.selected != 42 || serial != 3) return 5;
    Meter second(21);
    if (second.base != 11 || second.derived != 21 || second.selected != 4 || serial != 4) return 6;
    Row *dynamic = new Row[2];
    if (serial != 6 || dynamic[1].twice != 12 || dynamic[1].address != &dynamic[1].first) return 7;
    delete[] dynamic;
    if (later.a != 20 || later.b != 21 || later.n != 22 || later.size != sizeof(Deferred)) return 8;
    if (later.low != 1 || later.high || &later.alias != &later.last || later.address != &later.last) return 9;
    Deferred local{};
    local.alias = 7;
    if (local.last != 7 || *local.address != 7 || later.last != 42) return 10;
    Commas values;
    if (values.pair != 8 || values.next != 9 || values.combined != 17) return 11;
    return 0;
}
