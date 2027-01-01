#include <vector>
#include <cstdlib>

struct Target { int id; };
struct Edge { int from; Target to; };

const Edge *edge_arg;
const int *int_arg;
int weight(const Edge &e) { edge_arg = &e; return -1; }
int weight(Edge &&e) { return e.from + e.to.id; }
int scalar(int &&value) { return value; }
int scalar(const int &value) { int_arg = &value; return -1; }
int rank(short) { return 1; }
int rank(int) { return 2; }
int default_number() { return {}; }
int increment(int n) { return {n + 1,}; }
int *default_pointer() { return {}; }
int &identity(int &n) { return {n}; }

struct Reader {
    int bias;
    int read(Edge &&e) const { return bias + e.from + e.to.id; }
    int read(const Edge &) const { return -1; }
};

unsigned order;
int mark(int digit) {
    order = order * 10 + digit;
    return digit;
}
int join(int, const Edge &, const Edge &) { return -1; }
int join(int base, Edge &&a, Edge &&b) {
    return base + 1000 * a.from + 100 * a.to.id + 10 * b.from + b.to.id;
}

int live, built;
struct Ticket {
    int sum;
    Ticket(int a, int b) : sum(a + b) { ++live; ++built; mark(3); }
    ~Ticket() { --live; mark(5); }
};
int inspect(const Ticket &) { return -1; }
int inspect(Ticket &&t) { mark(4); return live == 1 ? t.sum : -2; }

int main() {
    Edge e{20, {22}};
    Reader reader{2};
    if (weight(e) != -1 || reader.read(e) != -1) return 1;
    if (weight({20, {22}}) != 42 || weight({}) != 0) return 2;
    if (reader.read({19, {21}}) != 42 || reader.read({}) != 2) return 3;
    int value = 42;
    if (scalar(value) != -1 || scalar({42}) != 42 || scalar({}) != 0) return 4;

    int from = 19, to = 23;
    std::vector<Edge> edges;
    edges.push_back({from, {to}});
    edges.push_back({});
    edges.push_back(e);
    if (edges.size() != 3 || edges[0].from != 19 || edges[0].to.id != 23 ||
        edges[1].from || edges[1].to.id || edges[2].from != 20 || edges[2].to.id != 22) return 5;

    // Clauses within each list run left to right. Either argument may run first.
    order = 0;
    int result = join(10000, {mark(1), {mark(2)}}, {mark(3), {mark(4)}});
    if (result != 11234 || (order != 1234 && order != 3412)) return 6;
    order = 0;
    edges.push_back({mark(6), {mark(7)}});
    if (order != 67 || edges.back().from != 6 || edges.back().to.id != 7) return 7;

    order = 0;
    int sum = inspect({mark(1), mark(2)});
    if (sum != 3 || built != 1 || live || order != 12345) return 8;

    // A single reference-related lvalue still denotes the original object.
    edge_arg = nullptr;
    int_arg = nullptr;
    if (weight({e}) != -1 || edge_arg != &e) return 9;
    if (scalar({value}) != -1 || int_arg != &value) return 10;
    short small = 7;
    if (rank({small}) != 1 || rank({42}) != 2) return 11;
    if (default_number() || increment(41) != 42 || default_pointer()) return 12;
    if (&identity(value) != &value || scalar({small}) != 7) return 13;
    if (std::abs(-42) != 42 || std::abs(-5000000000L) != 5000000000L ||
        std::abs(-6000000000LL) != 6000000000LL) return 14;
    return 0;
}
