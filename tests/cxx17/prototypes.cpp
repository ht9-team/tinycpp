// All declarators share a base type, but only two return a pointer or reference.
namespace report {
extern int total, *address(), &current(), read(int);
extern void publish(int), reset();
int total = 3;
int *address() { return &total; }
int &current() { return total; }
int read(int n) { return total + n; }
void publish(int n) { total = n; }
void reset() { total = 0; }
}

struct Resource {
    int value;
    ~Resource() {}
};
constexpr int read_from(const Resource &r) { return r.value; }
constexpr bool present(const Resource *r) { return r != nullptr; }
static_assert(!present(nullptr));

int main() {
    Resource r{9};
    if (!present(&r) || read_from(r) != 9) return 1;
    report::publish(read_from(r));
    if (report::read(4) != 13 || report::address() != &report::current()) return 2;
    report::current() = 7;
    if (*report::address() != 7) return 3;
    report::reset();
    return report::total;
}
