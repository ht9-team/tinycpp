int trace;
int alive;

struct Guard {
    int id;
    int next;
    Guard(int n = 4) : next(id + 1), id{n} { ++alive; }
    ~Guard() {
        trace = trace * 10 + id;
        --alive;
    }
};

struct Part {
    int id;
    ~Part() { trace = trace * 10 + id; }
};

struct Bundle {
    Part fields[2];
    ~Bundle() { trace = trace * 10 + 7; }
};

int early(int n) {
    Guard a(n);
    {
        Guard b{n + 1};
        if (n)
            return a.next * 10 + b.id + alive;
    }
    return 0;
}

void loops() {
    int i = 0;
    for (Guard init; i < 3; ++i) {
        Guard g(i + 1);
        if (!i) continue;
        break;
    }
    Guard end(5);
    return;
}

int main() {
    if (early(2) != 35 || trace != 32 || alive != 0) return 1;
    trace = 0;
    loops();
    if (trace != 1245 || alive != 0) return 2;
    trace = 0;
    {
        Bundle b = {{{8}, {9}}};
        if (b.fields[1].id != 9) return 3;
    }
    return trace != 798;
}
