struct Prefix { long padding; };
struct Core {
protected:
    using Count = int;
    inline static int shared = 3;
    static constexpr int factor = 2;
    static int scale(int n) { return n * factor; }
    int value;
    int *location() { return &value; }
    int read() { return value; }
    int read() const { return -1; }
    int pick(int n) const { return n + 1; }
};
class View : private Prefix, private Core {
public:
    using Core::value, Core::location, Core::read;
    using Core::Count, Core::scale, Core::factor;
    using Core::pick, Core::shared;
    int read() const { return value + 1; }
    int pick(long n) const { return (int)n + 2; }
};
struct More : View {
    void update(int n) { View::value = n; }
};
struct Integers {
    int choose(int) const { return 20; }
    int operator()(int i) const { return i + 1; }
};
struct Reals {
    int choose(double) const { return 22; }
    int operator()(double) const { return 22; }
};
struct Storage {
protected:
    int slots[2];
    int &operator[](int i) { return slots[i]; }
};
struct Buffer : private Storage {
    using Storage::operator[];
};
template<class... Base> struct Combine : private Base... {
    using Base::choose...;
    using Base::operator()...;
};
template<class T> struct Expose : private T {
    using typename T::Count;
    using T::value;
};
template<class T> struct Handler {
    int operator()(T) const { return sizeof(T); }
};
template<class... T> struct Dispatch : private Handler<T>... {
    using Handler<T>::operator()...;
};
struct Relay : private View {
protected:
    using View::value, View::location, View::scale;
};
struct Public : private Relay {
    using Relay::value, Relay::location, Relay::scale;
};
using Choices = Combine<Integers, Reals>;
struct Group : private Choices {
    using Choices::choose;
};
struct Table {
    template<class T = int> struct Cell { T x; };
    template<class T> struct Cell<T *> { T *ptr; };
protected:
    template<class T> using Ref = T &;
};
struct Visible : private Table {
    using Table::Cell, Table::Ref;
    using Default = Cell<>;
};
struct Again : private Visible {
    using Visible::Cell, Visible::Ref;
};
static_assert(sizeof(Dispatch<>) == 1);
static_assert(View::factor == 2 && sizeof(View::Count) == sizeof(int));
static_assert(sizeof(Combine<>) == 1);
int calls;
More &visit(More &v) { ++calls; return v; }
int main() {
    More item{};
    item.update(41);
    const View &cv = item;
    if (item.read() != 41 || cv.read() != 42) return 1;
    if (item.location() != &item.value || (char *)item.location() - (char *)&item != 8) return 2;
    if (cv.pick(41) != 42 || cv.pick(40L) != 42) return 3;
    if (View::scale(21) != 42 || visit(item).scale(3) != 6 || calls != 1) return 4;
    if (visit(item).read() != 41 || calls != 2) return 5;
    Combine<Integers, Reals> combined;
    if (combined.choose(0) + combined.choose(0.5) != 42) return 6;
    if (combined(19) + combined(0.5) != 42) return 7;
    Buffer buffer{};
    buffer[1] = 42;
    if (buffer[1] != 42) return 8;
    auto scale = &View::scale;
    int *shared = &View::shared;
    *shared = 21;
    if (scale(View::shared) != 42) return 9;
    Expose<Core> exposed;
    Expose<Core>::Count n = 42;
    exposed.value = n;
    if (exposed.value != 42) return 10;
    Dispatch<int, long> dispatch;
    if (dispatch(1) != 4 || dispatch(1L) != 8) return 11;
    Public pub{};
    pub.value = 21;
    if (pub.location() != &pub.value || Public::scale(*pub.location()) != 42) return 12;
    Group group;
    if (group.choose(0) + group.choose(0.5) != 42) return 13;
    Visible::Default cell{41};
    Again::Cell<int> *ptr = &cell;
    Table::Cell<int> *same = ptr;
    Again::Cell<int *> boxed{&same->x};
    Again::Ref<int> ref = *boxed.ptr;
    ++ref;
    return cell.x != 42;
}
