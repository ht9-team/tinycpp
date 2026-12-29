int made, lost;
struct Part {
    int id;
    Part(int n = 3) : id(n) { made = made * 10 + id; }
    ~Part() { lost = lost * 10 + id; }
};
struct Owner {
    Part first;
    Part middle[2];
    Part last;
    Owner(int n) : last{n + 1}, first(n) { made = made * 10 + 8; }
    ~Owner() { lost = lost * 10 + 9; }
};
struct Wrap { Part data[2]; };
struct Derived : Wrap { Part tail; };
int early() {
    Owner local(1);
    if (made != 13328 || local.last.id != 2 || local.middle[1].id != 3) return 1;
    return 0;
}
int main() {
    if (early() || lost != 92331) return 1;
    made = lost = 0;
    {
        Part grid[2][2] = {{{1}, 2}, {{4}}};
        if (made != 1243 || grid[1][0].id != 4) return 2;
    }
    if (lost != 3421) return 3;
    made = lost = 0;
    {
        Derived d;
        if (made != 333 || d.data[1].id != 3 || d.tail.id != 3) return 4;
    }
    if (lost != 333) return 5;
    made = lost = 0;
    for (int i = 0; i < 2; ++i) {
        Wrap w{{{i + 1}}};
        if (w.data[0].id != i + 1) return 6;
        if (!i) continue;
        break;
    }
    return made != 1323 || lost != 3132;
}
