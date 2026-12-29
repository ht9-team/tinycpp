extern "C" int puts(const char *);
struct Sentinel {
    ~Sentinel() { puts("last"); }
};
Sentinel sentinel;
struct Tracker {
    int value;
    Tracker(int n) : value(n) { puts(n == 1 ? "start1" : "start2"); }
    ~Tracker() { puts(value == 1 ? "stop1" : "stop2"); }
};
Tracker first(1);
Tracker second{[x = 2] { return x; }()};
struct Entry {
    int id;
    Entry(int n = 4) : id(n) { puts(n == 3 ? "start3" : "start4"); }
    ~Entry() { puts(id == 3 ? "stop3" : "stop4"); }
};
Entry entries[2] = {{3}};
struct Nest { int tag; Entry element; };
Nest nested{5, {3}};
int total() {
    return first.value + second.value + entries[0].id + entries[1].id + nested.tag + nested.element.id;
}
