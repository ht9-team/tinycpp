extern int events, calls, first, second, seed, snapshot, changed;
int log_event(int n);
int from_closure();
int third = log_event(3);
int fourth = [] { return log_event(4); }();
const int observed = events;
int main(int argc, char **argv) {
    if (argc != 3 || argv[1][0] != 'A' || argv[2][0] != 'B') return 1;
    if (calls != 4 || events != 1234 || observed != 1234) return 2;
    if (first != 1 || second != 12 || third != 123 || fourth != 1234) return 3;
    if (snapshot != 40 || seed != 42 || changed != 42) return 4;
    if (from_closure() != 84 || calls != 4) return 5;
    return 0;
}
