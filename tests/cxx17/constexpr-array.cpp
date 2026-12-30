struct ShortRow {
    int data[3];
    constexpr ShortRow(int n, ...) : data{n, n+1} {}
};
constexpr int take_second(const int *p) { return p[1]; }
constexpr int read_temporary(int n) { return take_second(ShortRow(n, 7).data); }
static_assert(ShortRow(41).data[1] == 42 && ShortRow(2).data[2] == 0);
static_assert(read_temporary(41) == 42);
struct PlainRow { int data[2]; };
constexpr PlainRow make_row(int n) { return PlainRow{{n, n+1}}; }
static_assert(make_row(41).data[1] == 42 && PlainRow{{20,22}}.data[0] == 20);

using Numbers = int[];
typedef int TableRows[][2];
using Label = char[];
constexpr Numbers one_value{42}, two_values = {19, 23};
constexpr TableRows table_rows = {{7, 11}, {19, 23}};
constexpr Label greeting = "tiny";
static_assert(sizeof(one_value) == sizeof(int) && sizeof(two_values) == 2*sizeof(int));
static_assert(sizeof(table_rows) == 4*sizeof(int) && table_rows[1][1] == 23);
static_assert(sizeof(greeting) == 5 && greeting[4] == 0);

constexpr int weights[5] = {7, 11, 24};
constexpr char label[] = "abc";
constexpr int sequence[4] = {10, sequence[0] + 2, sequence[1] + 8};
static_assert(sequence[0] + sequence[1] + sequence[2] + sequence[3] == 42);
template<class T> struct Table {
    static constexpr int values[3] = {1, 40, 1};
    static constexpr char name[5] = "data";
    enum { total = values[0] + values[1] + values[2] };
};
struct Derived : Table<int> {};
static_assert(Derived::total == 42 && Derived::name[4] == 0);
static_assert(weights[0] == 7 && weights[2] == 24 && weights[4] == 0);
static_assert(label[1] == 'b' && label[3] == 0);
static_assert((weights + 5) - weights == 5);
static_assert(*(weights + 5 - 3) == 24 && 1[weights] == 11);

constexpr int sum(const int *p, const int *end) {
    int total = 0;
    while (p != end) {
        total += *p;
        ++p;
    }
    return total;
}
static_assert(sum(weights, weights + 5) == 42);
constexpr const int *offset(const int *p, int delta) { return p + delta; }
constexpr const int *select_item(bool last) {
    return last ? offset(weights, 5) : offset(weights, 1);
}
static_assert(select_item(true) - weights == 5 && *select_item(false) == 11);
static_assert(sum(offset(weights, 0), select_item(true)) == 42);
constexpr const int *middle = offset(weights, 1);
constexpr auto finish = middle + 4;
constexpr const char *tail = &label[2];
static_assert(*middle == 11 && finish[-3] == 24 && finish - middle == 4);
static_assert(tail[0] == 'c' && tail[-2] == 'a' && tail[1] == 0);

constexpr int answer = 42;
constexpr const int *single = &answer;
constexpr auto after_single = single + 1;
static_assert(*single == 42 && after_single[-1] == 42 && after_single - &answer == 1);
struct Entry {
    int tag, value;
    constexpr Entry(int n) : tag(1), value(n) {}
    constexpr const int *address() const { return &value; }
};
constexpr Entry entry(42);
constexpr auto member_ptr = entry.address();
static_assert(*member_ptr == 42 && member_ptr - &entry.value == 0);
static_assert(entry.address() + 1 - entry.address() == 1);
constexpr int length(const char *p) { return *p ? 1 + length(p + 1) : 0; }
constexpr const char *text = "tiny" "cpp";
constexpr auto piece = text + 4;
constexpr const char *embedded = "a\0b";
static_assert(length(text) == 7 && length(piece) == 3 && length("") == 0);
static_assert("abc"[1] == 'b' && "abc"[3] == '\0' && embedded[2] == 'b');
static_assert(piece[-1] == 'y' && piece[2] == 'p' && piece[3] == 0);
static_assert("a very long literal that forces the read-only section to grow"[0] == 'a');
static_assert(text[0] == 't' && *piece == 'c');

constexpr int grid[][3] = {{4, 6}, {12, 20}, {}};
constexpr int cube[2][2][2] = {{{2, 3}, {}}, {{5}, {7, 11}}};
constexpr bool flags[1][1] = {{true}};
typedef const char Word[6];
constexpr Word words[] = {"one", "two", "three"};
constexpr const char *suffix = (words + 2)[-1] + 1;
constexpr const int *row_at(int i) { return grid[i]; }
constexpr const int *last = row_at(1) + 1;
constexpr const int *corner = &cube[1][1][1];
static_assert(sizeof(grid) == 9 * sizeof(int) && flags[0][0]);
static_assert(grid[2][1] == 0 && cube[1][0][1] == 0 && cube[0][0][1] == 3);
static_assert(*corner == 11 && corner[-1] == 7 && corner - cube[1][1] == 1);
static_assert(last[-1] == 12 && last[0] == 20 && last[1] == 0);
static_assert(suffix[0] == 'w' && suffix[1] == 'o' && suffix[2] == 0);
static_assert(sum(grid[0], grid[0] + 3) + sum(row_at(1), grid[1] + 3) == 42);
enum Index { first_row, second_row };
template<Index R, Index C> constexpr int at_grid() { return grid[R][C]; }
static_assert(at_grid<first_row, second_row>() == 6);
static_assert(at_grid<second_row, first_row>() == 12);
template<int A, int B = A + 1> constexpr int combine() { return 10 * A + B; }
static_assert(combine<4, 2>() == 42 && combine<4>() == 45);
template<int R, int C = R + 1> struct Shape;
template<int X, int Y> struct Shape {
    static constexpr int area = X * Y;
};
static_assert(Shape<6>::area == 42 && Shape<6, 3>::area == 18);
template<auto A, auto B> constexpr int widths() { return sizeof(A) * 10 + sizeof(B); }
static_assert(widths<1, 1L>() == 48 && widths<1L, 1>() == 84);

struct Packet {
    int id;
    struct Word { char bytes[4]; } words[2];
    int status;
};
constexpr Packet packets[2] = {{7, {{"ab"}, {"xy"}}, 11}, {9, {{"cd"}}}};
constexpr const char *letter = packets[0].words[1].bytes + 1;
static_assert(letter[0] == 'y' && letter[-1] == 'x');
static_assert(packets[1].words[0].bytes[1] == 'd' && packets[1].words[1].bytes[0] == 0);
static_assert(packets[0].status == 11 && packets[1].status == 0);
struct WordList {
    struct Item { int n; } first, *next;
};
struct Cells {
    struct Val { int n; constexpr Val() : n(21) {} } parts[2];
    constexpr Cells() : parts{} {}
};
constexpr Cells two{};
static_assert(two.parts[0].n + two.parts[1].n == 42);
struct PairValues { int left, right; };
struct Cell {
    int tag;
    PairValues value = {19, 23};
    int samples[2];
};
constexpr Cell cells[2][2] = {{{7, {21, 13}, {3, 5}}}, {{9}}};
constexpr const int *second_sample = &cells[0][0].samples[1];
constexpr const int *last_value = &cells[1][1].value.right;
const int *selected_value = &cells[1][0].value.left;
static_assert(cells[1][0].tag == 9 && cells[0][1].tag == 0);
static_assert(cells[0][0].value.left + cells[0][0].value.right == 34);
static_assert(*last_value + cells[1][0].value.left == 42);
static_assert(*second_sample == 5 && second_sample[-1] == 3 && cells[1][1].samples[0] == 0);
struct DefaultAnswer {
    int answer;
    constexpr DefaultAnswer() : answer(42) {}
};
constexpr DefaultAnswer answers[2];
static_assert(answers[1].answer == 42);
constexpr int local_cells() {
    constexpr PairValues data[] = {{10, 12}, {8, 12}};
    int total = 0;
    for (int i = 0; i < 2; ++i) total += data[i].left + data[i].right;
    return total;
}
static_assert(local_cells() == 42);

constexpr int matrix_sum() {
    constexpr int data[2][3] = {{10, 12}, {1, 2, 17}};
    int total = 0;
    for (int i = 0; i < 2; ++i) {
        const int *p = offset(data[i], 0);
        while (p != data[i] + 3) total += *p++;
    }
    return total;
}
static_assert(matrix_sum() == 42);

constexpr int search(int key) {
    constexpr int data[] = {7, 12, 23, 42};
    const int *p = offset(data, 0);
    while (p != offset(data, 4)) {
        if (*p == key) return p - data;
        p = offset(p, 1);
    }
    return -1;
}
static_assert(search(42) == 3 && search(5) == -1);

constexpr int pick(const int (&items)[5], int i) { return items[i]; }
static_assert(pick(weights, 1) == 11);

constexpr int accumulate(int initial) {
    constexpr int data[] = {2, 4, 8, 16};
    static_assert(data[0] + data[3] == 18);
    int value = initial;
    for (int x : data) value += x;
    return value;
}
static_assert(accumulate(12) == 42);

constexpr int cursor() {
    constexpr int data[] = {1, 2, 4, 8};
    const int *p = data;
    int value = *p++;
    value += *++p;
    value += *p--;
    value += *--p;
    for (const auto &x : data) value += x;
    return value;
}
static_assert(cursor() == 25);

constexpr int nested() {
    constexpr int outer[] = {10, 12};
    const int *p = outer;
    int total = 0;
    for (int i = 0; i < 3; ++i) {
        constexpr int inner[] = {10, 0};
        if (i == 1) continue;
        total += inner[0];
    }
    return total + *p + p[1];
}
static_assert(nested() == 42);

template<class T> constexpr int captured() {
    constexpr T values[5] = {1, 2, 4, 8};
    int count = 0;
    int total = [&] {
        int running = 0;
        for (auto item : values) {
            running += item;
            ++count;
        }
        return running + values[2];
    }();
    return total + count;
}
static_assert(captured<int>() == 24 && captured<short>() == 24);

constexpr const int *maybe(bool enabled, const int *p) {
    if (enabled) return p;
    return nullptr;
}
constexpr const int *no_data = maybe(false, weights);
constexpr const int *empty_copy = no_data + 0;
constexpr bool nonempty = maybe(true, weights + 5);
static_assert(nonempty && !no_data && empty_copy == nullptr && nullptr == maybe(true, no_data));
constexpr bool reset(const int *p) {
    if (!p) return false;
    p = nullptr;
    return !p && p == no_data;
}
static_assert(reset(weights) && !reset(nullptr));
constexpr const int *optional_items[] = {maybe(false, weights), maybe(true, weights + 2)};
static_assert(optional_items[0] == nullptr && *optional_items[1] == 24);
int writable_data[2] = {19, 23};
constexpr const int *positions[7] = {
    writable_data, &writable_data[2], grid[1] + 1, weights + 2, nullptr, positions[2] - 1
};
constexpr auto measured = positions[1] - positions[0];
static_assert(measured == 2 && positions[1] != nullptr && (int*)0 != positions[0]);
static_assert(positions[4] == nullptr && nullptr == positions[6]);
static_assert(*positions[2] == 20 && positions[3][-1] == 11 && *positions[5] == 12);
static_assert(positions[2] - positions[5] == 1 && positions[5] == grid[1]);
bool constexpr present(unsigned i) { return positions[i] != 0; }
static_assert(present(0) && present(1) && !present(4) && !present(6));

struct Link { int value; const Link *next; };
constexpr Link end_link{23, nullptr};
constexpr Link first_link{19, &end_link};
constexpr const Link *chain = &first_link;
constexpr const int *linked_value = &chain->next->value;
static_assert(chain->value + *linked_value == 42 && !chain->next->next);
static_assert(chain + 1 - chain == 1 && (chain + 1)[-1].value == 19);
Link changing{3, nullptr};
constexpr Link *destination = &changing;
constexpr int *output_value = &destination->value;
static_assert(output_value == &changing.value && destination != nullptr);
void store_output(int n) { *output_value = n; }
int local_links() {
    static struct Item { int left, right; } pair = {19, 23};
    constexpr const Item *q = &pair;
    constexpr const int *p = &q->right;
    static_assert(p != nullptr && p == &pair.right);
    return q->left + *p;
}

struct Anchor {
    int value = 42;
    Anchor *self = this;
};
struct Anchors { int prefix = 7; Anchor entries[2][3]; };
struct Registry : Anchors { constexpr Registry() : Anchors() {} };
constexpr Registry registry;
static_assert(registry.prefix == 7);
static_assert(registry.entries[1][2].self == &registry.entries[1][2]);
static_assert(registry.entries[1][2].self - registry.entries[1] == 2);
static_assert(sizeof(registry.entries[1] - registry.entries[1][2].self) == sizeof(long));
static_assert(registry.entries[1] - registry.entries[1][2].self == -2);
long distance(const Anchor *a, Anchor *b) { return a - b; }
static_assert(registry.entries[1][1].self[-1].value == 42);
struct Owner {
    const Owner *where;
    constexpr Owner() : where(this) {}
};
constexpr Owner original;
constexpr Owner copied = original;
static_assert(original.where == &original && copied.where == &original);
int main() {
    if (distance(registry.entries[1], registry.entries[1][2].self) != -2) return 35;
    constexpr Numbers local_values = {11, 12, 19};
    static_assert(local_values[1] == 12 && sizeof(local_values) == 3*sizeof(int));
    Numbers writable{17, 24};
    ++writable[1];
    if (writable[0]+writable[1] != one_value[0] || two_values[1] != 23) return 36;
    if (local_values[2] + table_rows[1][1] != 42 || greeting[3]!='y') return 37;
    Registry automatic;
    for (int r=0; r<2; ++r) for (int c=0; c<3; ++c) {
        if (automatic.entries[r][c].self != &automatic.entries[r][c]) return 32;
        if (registry.entries[r][c].self != &registry.entries[r][c]) return 33;
    }
    if (original.where != &original || copied.where != &original) return 34;
    if (read_temporary(41) != 42 || make_row(19).data[1] != 20) return 31;
    if (chain->next != &end_link || *linked_value != 23 || local_links() != 42) return 29;
    chain->value == 19 ? store_output(42) : (void)0;
    changing.value == 42 ? (void)0 : store_output(0);
    if (*output_value != 42) return 30;
    constexpr const int *nothing = 0;
    static_assert(!nothing && nothing == empty_copy);
    if (!reset(weights) || maybe(false, weights) || no_data || !nonempty || optional_items[0]) return 27;
    if (*optional_items[1] != 24 || maybe(true, weights + 2) != optional_items[1]) return 28;
    if (positions[1] != writable_data + 2 || positions[0][0] + positions[1][-1] != 42) return 24;
    writable_data[0] = 42;
    if (*positions[0] != 42 || positions[2] != &grid[1][1] || *positions[5] != 12) return 25;
    if (!present(3) || present(4) || present(6)) return 26;
    WordList::Item following{23};
    WordList list{{19}, &following};
    if (list.first.n + list.next->n != 42) return 20;
    if (letter != &packets[0].words[1].bytes[1] || *letter != 'y') return 21;
    if (packets[1].words[0].bytes[1] != 'd' || packets[0].status != 11) return 22;
    Cells constructed;
    if (constructed.parts[0].n + two.parts[1].n != 42) return 23;
    if (selected_value != &cells[1][0].value.left || *selected_value != 19) return 16;
    if (second_sample != cells[0][0].samples + 1 || *second_sample != 5) return 17;
    if (last_value != &cells[1][1].value.right || *last_value != 23) return 18;
    if (local_cells() != 42 || answers[0].answer != 42 || answers[1].answer != 42) return 19;
    if (at_grid<second_row, second_row>() != 20 || combine<4,2>() != 42) return 14;
    if (Shape<6>::area != 42 || Shape<5,6>::area != 30 || widths<1,1L>() != 48) return 15;
    if (*single != 42 || after_single != &answer + 1) return 11;
    if (member_ptr != &entry.value || *entry.address() != 42) return 12;
    if (piece != text + 4 || length(piece) != 3 || embedded[2] != 'b') return 13;
    if (matrix_sum() != 42 || last != grid[1] + 1 || *last != 20) return 8;
    if (corner != cube[1][1] + 1 || *corner != 11 || suffix != words[1] + 1) return 9;
    if (!flags[0][0] || *suffix != 'w' || grid[2][1] != 0) return 10;
    constexpr auto local = finish - 3;
    static constexpr const int *saved = weights + 1;
    static_assert(local[0] == 24 && saved[0] == 11);
    if (local != weights + 2 || saved != middle || finish != weights + 5) return 6;
    if (tail != label + 2 || *tail != 'c' || *saved != 11) return 7;
    if (Derived::values[1] != 40 || Table<long>::name[0] != 'd' || sequence[2] != 20) return 5;
    if (search(42) != 3 || search(5) != -1 || select_item(true) != weights + 5) return 4;
    if (cursor() != 25 || nested() != 42) return 3;
    constexpr unsigned long wide[] = {4294967296UL, 3};
    static_assert(wide[0] + wide[1] == 4294967299UL);
    if (sum(weights, weights + 5) != 42 || pick(weights, 1) != 11) return 1;
    if (accumulate(12) != 42 || captured<int>() != 24 || captured<short>() != 24) return 2;
    return wide[0] != 4294967296UL || label[3] != 0;
}
