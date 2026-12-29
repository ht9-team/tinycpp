// Ordinary allocation expressions require no standard library headers.
int count, destroyed;
struct Ticket {
    int n;
    Ticket() : n(++count) {}
    explicit Ticket(int x) : n(x) { ++count; }
    ~Ticket() { destroyed = destroyed * 10 + n; }
};
struct Pair { int left, right; };
int main() {
    int arg = 40;
    int *zero = new int{};
    int *answer = new int(++arg);
    int *other = new int{++arg};
    if (!zero || *zero || *answer != 41 || *other != 42 || arg != 42) return 1;
    delete zero;
    delete answer;
    delete other;
    Pair *pair = new Pair{19, 23};
    if (pair->left + pair->right != 42) return 2;
    delete pair;
    Ticket *single = new Ticket(7);
    Ticket *list = new Ticket[2]{};
    if (count != 3 || single->n != 7 || list[0].n != 2 || list[1].n != 3) return 3;
    delete[] list;
    delete single;
    Ticket *none = nullptr;
    delete none;
    if (destroyed != 327) return 4;
    for (int i = 0; i < 256; ++i) {
        int *items = new int[i + 1]();
        if (!items || items[i]) return 5;
        items[i] = i;
        delete[] items;
    }
    return 0;
}
