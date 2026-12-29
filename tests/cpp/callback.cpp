struct Request {
    int (*operation)(int, int);
    int run(int x, int y) { return operation(x, y); }
};
int add(int x, int y) { return x + y; }
int main() {
    Request q = {};
    if (q.operation) return 1;
    q.operation = add;
    if (q.run(1, 2) != 3 || q.operation(add(2, 4), 3) != 9) return 2;
    q.operation = nullptr;
    return q.operation != nullptr;
}
