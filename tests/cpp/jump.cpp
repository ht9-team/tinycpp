int trace;
struct Guard {
    int id;
    Guard(int n) : id(n) {}
    ~Guard() { trace = trace * 10 + id; }
};
int jumps() {
    int round = 0;
again:
    Guard outer(1);
    {
        Guard inner(2);
        if (++round < 2) goto again;
        goto out;
    }
out:
    return trace;
}
int main() {
    if (jumps() != 212 || trace != 2121) return 1;
    int x = 0;
    switch (3) {
        while (x < 4) {
            x += 2;
            case 3: ++x;
        }
    }
    if (x != 4) return 2;
    int local = 9;
    {
        int local(int);
        if (local(7) != 8) return 3;
    }
    return local != 9;
}
int local(int n) { return n + 1; }
