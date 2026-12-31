int calls;
int next() { ++calls; return 40; }
struct Sample { int first, second; };
Sample a = Sample{next(), 2};
struct Default { int n = next(); int *self = &n; };
Default b = Default();
int main() {
    return calls != 2 || a.first + a.second != 42 || b.n != 40 || b.self != &b.n;
}
