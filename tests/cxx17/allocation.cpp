// Ordinary allocation expressions require no standard library headers.
#ifdef TCPP_CHECK_SHORT_BOUND
#include <new>
#endif
int count, destroyed;
struct Ticket {
    int n;
    Ticket() : n(++count) {}
    explicit Ticket(int x) : n(x) { ++count; }
    ~Ticket() { destroyed = destroyed * 10 + n; }
};
using TicketRow = Ticket[2];
struct Defaults { int value = 42; };
struct Pair { int left, right; };
struct Child : Pair { int tag; };
struct Self { int value = 40; int &alias = value; };
struct Alias { int &link; };
int calls;
Pair make_pair(int x) { ++calls; return Pair{x, 42 - x}; }
struct A { static int *data; };
struct B { static int *data; };
int *A::data = new int{17};
int *B::data = new int{25};
int *global = new int[2]();
struct Sink {
    int take(const int *p) {
        int n = *p;
        delete p;
        return n;
    }
    template<class T> int take(T &n) { return take(new int(n)); }
    int array(const int *p) {
        int n = p[1];
        delete[] p;
        return n;
    }
    template<class T> int array(T &) { return -1; }
};
struct Later;
void discard(Later *p) { delete p; }
void discard_array(Later *p) { delete[] p; }
struct Later { int value; };
template<class... T> int *values(T... args) { return new int[4]{args...}; }
struct Code { int n; int read() const { return n; } };
using OpCode = int (Code::*)() const;
int main() {
    Code code{42};
    OpCode *ops = new OpCode[256]{&Code::read};
    if (!ops || (code.*ops[0])() != 42 || ops[1] || ops[255]) return 31;
    delete[] ops;
    discard(new Later{42});
    discard_array(new Later[2]());
    discard(nullptr);
    discard_array(nullptr);
    int length = 3, next = 19;
    int *data = new int[++length]{next++, next++, ++next,};
    if (length != 4 || next != 22 || data[0]!=19 || data[1]!=20 || data[2]!=22 || data[3]) return 24;
    const int *constant = new const int[3]{data[1], data[2]};
    if (constant[0] + constant[1] != 42 || constant[2]) return 25;
    int **pointers = new int*[3]{data, data + 1};
    if (*pointers[0]!=19 || *pointers[1]!=20 || pointers[2]) return 26;
    double *real = new double[3]{0.5, 1.5};
    if (real[0]+real[1]!=2.0 || real[2]!=0.0) return 27;
    int *expanded = values(19, 23);
    if (expanded[0]+expanded[1]!=42 || expanded[2] || expanded[3]) return 28;
    delete[] expanded;
    delete[] real;
    delete[] pointers;
    delete[] constant;
    delete[] data;
#ifdef TCPP_CHECK_SHORT_BOUND
    int short_bound = 1;
    try {
        int *rejected = new int[short_bound]{++next, ++next};
        delete[] rejected;
        return 29;
    } catch (const std::bad_array_new_length &) {
        if (next != 22) return 30;
    }
#endif
    Sink sink;
    int source = 42;
    if (sink.take(source) != 42 || sink.array(new int[2]{}) != 0) return 23;
    if (*A::data + *B::data != 42 || global[0] || global[1]) return 6;
    delete A::data;
    delete B::data;
    delete[] global;
    const int *fixed = new const int{42};
    const Pair *pairs = new const Pair[2]();
    if (*fixed != 42 || pairs[1].right) return 7;
    delete fixed;
    delete[] pairs;
    int *block = new (int[5]){};
    if (block[4]) return 8;
    delete[] block;
    int rows = 1;
    auto matrix = new int[++rows][3]{};
    matrix[1][2] = 42;
    if (rows != 2 || matrix[0][2] || matrix[1][2] != 42 || sizeof(*matrix) != 12) return 9;
    delete[] matrix;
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
    for (int i = 0; i < 2; ++i) {
        Pair *choice = new Pair(i ? make_pair(17) : make_pair(25));
        if (calls != i + 1 || choice->left != (i ? 17 : 25) ||
            choice->left + choice->right != 42) return 18;
        delete choice;
    }
    Child child{{19, 23}, 7};
    Pair *slice = new Pair(child);
    child.left = 0;
    if (slice->left != 19 || Pair(*slice).right != 23) return 19;
    using Ptr = Pair *;
    if ((Pair(*slice)).left != 19 || Ptr(&child)->right != 23) return 22;
    delete slice;
    Self *first = new Self();
    Self *second = new Self{41};
    if (&first->alias != &first->value || &second->alias != &second->value ||
        first->alias != 40 || second->alias != 41) return 20;
    delete first;
    delete second;
    int external = 41;
    Alias alias{external};
    Alias *copied = new Alias(alias);
    ++copied->link;
    if (external != 42 || &copied->link != &external) return 21;
    delete copied;
    Ticket *single = new Ticket(7);
    Ticket *list = new Ticket[2]{};
    if (count != 3 || single->n != 7 || list[0].n != 2 || list[1].n != 3) return 3;
    delete[] list;
    delete single;
    Ticket *none = nullptr;
    delete none;
    if (destroyed != 327) return 4;
    count = destroyed = 0;
    rows = 1;
    auto grid = new Ticket[++rows][3];
    if (rows != 2 || count != 6 || sizeof(*grid) != 3 * sizeof(Ticket) ||
        grid[0][2].n != 3 || grid[1][0].n != 4 || grid[1][2].n != 6) return 10;
    delete[] grid;
    if (destroyed != 654321) return 11;
    count = destroyed = 0;
    auto cube = new (Ticket[2][1][2]){};
    if (count != 4 || cube[1][0][1].n != 4) return 12;
    delete[] cube;
    if (destroyed != 4321) return 13;
    count = destroyed = 0;
    auto empty = new TicketRow[0];
    delete[] empty;
    TicketRow *nil = nullptr;
    delete[] nil;
    if (count || destroyed) return 14;
    auto batch = new TicketRow[2];
    if (batch[1][1].n != 4) return 15;
    delete[] batch;
    if (destroyed != 4321) return 16;
    auto defaults = new Defaults[2][3];
    if (defaults[0][0].value != 42 || defaults[1][2].value != 42) return 17;
    delete[] defaults;
    for (int i = 0; i < 256; ++i) {
        int *items = new int[i + 1]();
        if (!items || items[i]) return 5;
        items[i] = i;
        delete[] items;
    }
    return 0;
}
