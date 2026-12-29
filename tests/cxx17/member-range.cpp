struct Row { int key; long value; };
int visits;
struct Table {
    Row rows[3];
    Row *begin() { visits = visits * 10 + 2; return rows; }
    Row *end() { visits = visits * 10 + 3; return rows + 3; }
    const Row *begin() const { return rows; }
    const Row *end() const { return rows + 3; }
};
Table &get(Table &t) {
    visits = visits * 10 + 1;
    return t;
}
static_assert(__is_class(Table) && __is_trivial(Row));
static_assert(!__is_class(int) && !__is_trivial(void));
int main() {
    Table t = {{{1, 10}, {2, 11}, {3, 15}}};
    for (auto &&[k, v] : get(t)) v += k;
    if (visits != 123 || t.rows[2].value != 18) return 1;
    long sum = 0;
    const Table &view = t;
    for (auto &&item : view) sum += item.value;
    if (sum != 42 || visits != 123) return 2;
    auto &&alias = t;
    for (auto item : alias) item.key = 9;
    if (visits != 12323 || t.rows[1].key != 2) return 3;
}
