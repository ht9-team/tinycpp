int events;
int calls;
int log_event(int n) {
    events = events * 10 + n;
    ++calls;
    return events;
}
int first = log_event(1);
int second = log_event(2);
int seed = 40;
int snapshot = [x = seed] { return x; }();
auto changed = [&r = seed, x = seed + 1]() -> int {
    r += 2;
    return x + 1;
}();
auto add = [n = seed](auto x) { return x + n; };
int from_closure() { return add(1) + add(-1L); }
