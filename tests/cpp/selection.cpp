int trace;
struct Cleanup {
    ~Cleanup() { ++trace; }
};
int choose(int x) {
    int value = 0;
    switch (x++) {
    case -1:
    case 0: value = 1; break;
    case 1: value = 2;
    default: value += 4; break;
    case 2: {
        Cleanup c;
        switch (x) {
        case 3: value = 10; break;
        default: return -1;
        }
        break;
    }
    }
    return value + x;
}
int main() {
    if (choose(-1) != 1 || choose(0) != 2 || choose(1) != 8 ||
        choose(2) != 13 || trace != 1 || choose(3) != 8) return 1;
    int total = 0;
    for (int i = 0; i < 4; ++i) {
        switch (i) {
        case 1: { Cleanup c; continue; }
        case 2: break;
        }
        total += i;
    }
    return trace != 2 || total != 5;
}
