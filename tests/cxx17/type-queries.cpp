#include <type_traits>

int calls;
int &identity(int &x) noexcept { ++calls; return x; }
int &&move_ref(int &x) noexcept { return static_cast<int &&>(x); }
using Lvalue = int &(int &p) noexcept(noexcept(++p));
using Rvalue = int &&(int &p) noexcept(noexcept(identity(p)));
typedef int &(*RefPtr)(int &) noexcept;
int &(*global_fn)(int &) noexcept = identity;
struct Hooks {
    typedef int &(*Action)(int &n) noexcept(noexcept(identity(n)));
    typedef int &Signature(int &p) noexcept(noexcept(p));
    int &(*slot)(int &) noexcept;
};
static_assert(std::is_same_v<Hooks::Action, RefPtr>);
static_assert(std::is_same_v<Hooks::Signature, Lvalue>);
static_assert(std::is_same_v<Lvalue, decltype(identity)>);
static_assert(std::is_same_v<Rvalue, decltype(move_ref)>);
static_assert(!std::is_same_v<Lvalue, Rvalue>);
using Nested = int &(int &(*f)(int &) noexcept, int &n) noexcept(noexcept(f(n)));
int &apply(int &(*f)(int &) noexcept, int &n) noexcept(noexcept(f(n))) { return f(n); }
static_assert(std::is_same_v<Nested, decltype(apply)>);

struct Base { long stamp; };
struct Row : Base {
    int value;
    mutable int cache;
    using Field = decltype(value);
    using View = decltype((value));
    using Check = void(int p, decltype(p) q) noexcept(noexcept(p + q + value));
    auto access() noexcept(noexcept(++value)) -> decltype((this->value)) { return value; }
    auto read() const noexcept(noexcept(this->value)) -> decltype((value)) { return value; }
    static int width() { return sizeof(value) + sizeof(stamp); }
};
static_assert(noexcept(Row::stamp));
static_assert(sizeof(Row::value) == sizeof(int));
static_assert(std::is_same_v<Row::Field, int>);
static_assert(std::is_same_v<Row::View, int &>);
static_assert(std::is_same_v<Row::Check, void(int, int) noexcept>);
static_assert(std::is_same_v<decltype(Row::stamp), long>);
static_assert(std::is_same_v<decltype((Row::stamp)), long &>);
int sum(int first, decltype(first) second, int bytes = sizeof(first)) {
    return first + second + bytes;
}
template<bool Safe> struct Gate {
    int data;
    static constexpr bool flag = Safe;
    template<class T> using Call = T(int p) noexcept(flag && noexcept(p + data));
};
using Verified = Gate<true>::Call<int>;
using Unchecked = Gate<false>::Call<int>;
static_assert(std::is_same_v<Verified, int(int) noexcept>);
static_assert(std::is_same_v<Unchecked, int(int)>);

using RowPointer = int (*)[3];
static_assert(sizeof(int (*)[3]) == sizeof(void *));
static_assert(sizeof(int (&)[3]) == 3 * sizeof(int));
static_assert(alignof(int (&&)[3]) == alignof(int));
static_assert(alignof(int (*const)[3]) == alignof(void *));
static_assert(sizeof(int (*)(long) noexcept) == sizeof(void *));
static_assert(alignof(int (*)(int)) == alignof(void *));
static_assert(alignof(int[][3]) == alignof(int));

int main() {
    alignas(int (*)[3]) char marker = 0;
    int matrix[2][3] = {};
    RowPointer base = matrix;
    base[1][2] = 42;
    if (matrix[1][2] != 42 || reinterpret_cast<unsigned long>(&marker) % alignof(RowPointer)) return 5;
    Row row{};
    const Row &view = row;
    static_assert(std::is_same_v<decltype(view.read()), const int &>);
    static_assert(noexcept(row.access()));
    row.access() = 37;
    int &(*local_fn)(int &) noexcept = identity;
    Hooks hooks{identity};
    Lvalue *p = local_fn;
    Rvalue *q = move_ref;
    Nested *outer = apply;
    static_assert(noexcept(outer(p, row.value)));
    static_assert(std::is_same_v<decltype(q(row.value)), int &&>);
    if (calls || Row::width() != 12 || sum(20, 18) != 42) return 1;
    ++p(row.value);
    ++global_fn(row.value);
    ++hooks.slot(row.value);
    ++outer(identity, row.value);
    int &&link = q(row.value);
    ++link;
    return view.read() != 42 || calls != 4 || &link != &row.value;
}
