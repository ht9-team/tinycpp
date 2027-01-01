extern "C" int puts(const char *);
int attempts, fail_at, live, order, phase;

// The first global initializes a local static before it is complete.
// That local must outlive even the first global.
struct Observer {
    ~Observer() {
        if (phase != 3) __builtin_abort();
        puts("static cleanup complete");
    }
};
void observe() { static Observer observer; }
struct Audit {
    Audit() { observe(); }
    ~Audit() {
        if (phase != 2 || live || order != 654321) __builtin_abort();
        phase = 3;
    }
};
Audit audit;

struct alignas(64) Slot {
    Slot *self;
    int id;
    Slot(int n) : self(this), id(n) {
        if (++attempts == fail_at) throw n;
        ++live;
    }
    ~Slot() {
        if (self != this || !live) __builtin_abort();
        order = 10 * order + id;
        --live;
    }
};
Slot *table(int base) {
    static Slot cells[3] = {{base}, {base+1}, {base+2}};
    return cells;
}
struct Bucket { Slot first; Slot pair[2]; };
Bucket &bucket() {
    static Bucket value = {{4}, {{5}, {6}}};
    return value;
}
struct Late {
    ~Late() {
        if (phase != 1 || live != 6) __builtin_abort();
        phase = 2;
    }
};
void last() { static Late late; }
struct Publish {
    ~Publish() {
        phase = 1;
        last();
    }
};
struct Key { int value; constexpr Key(int n) : value(n) {} };

int main() {
    static constexpr Key keys[2] = {{19}, {23}};
    static_assert(keys[0].value + keys[1].value == 42);
    if (keys[1].value != 23) return 1;
    fail_at = 3;
    try { table(1); return 2; }
    catch (int n) { if (n != 3 || live || order != 21) return 3; }
    order = 0;
    Slot *p = table(1);
    if (table(9) != p || p[2].id != 3 || p[1].self != p+1 || attempts != 6 || live != 3) return 4;
    if (reinterpret_cast<unsigned long>(p) % 64) return 5;
    fail_at = 9;
    try { bucket(); return 6; }
    catch (int n) { if (n != 6 || live != 3 || order != 54) return 7; }
    order = 0;
    Bucket &b = bucket();
    if (&b != &bucket() || b.first.self != &b.first || b.pair[1].self != &b.pair[1]) return 8;
    if (attempts != 12 || live != 6 || order) return 9;
    static Publish publish;
    return 0;
}
