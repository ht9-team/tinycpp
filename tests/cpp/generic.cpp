namespace one {
struct Value { int x; };
template<class T> struct Box {
    T item;
    T *get() { return &item; }
    int width() const { return sizeof(T); }
};
}
namespace two {
struct Value { long y; };
}
int main() {
    one::Box<one::Value> a = {{23}};
    one::Box<two::Value> b = {{19}};
    one::Box<int> c = {42};
    one::Box<int> d = c;
    if (a.width() != 4 || b.width() != 8 || d.width() != 4) return 1;
    return a.get()->x + b.get()->y != *c.get();
}
