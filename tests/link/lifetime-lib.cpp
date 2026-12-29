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
int total() { return first.value + second.value; }
