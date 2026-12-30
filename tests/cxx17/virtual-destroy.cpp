#include <new>

int events, visits;
struct Root {
    virtual int read() { return 1; }
    virtual ~Root() { events = events * 10 + 1; }
};
struct Branch : virtual Root {
    int read() override { return 2; }
    ~Branch() override { events = events * 10 + 2; }
};
struct Leaf : Branch {
    int read() override { return 3; }
    int original() { return Branch::Root::read(); }
    ~Leaf() override { events = events * 10 + 3; }
};
struct Item {
    int n;
    Item(int v) : n(v) {}
    ~Item() { events = events * 10 + n; }
};
struct Items { Item a; Item b; Items() : a(4), b(5) {} };
Root *once(Root *p) { ++visits; return p; }
Items *once(Items *p) { ++visits; return p; }
int *once(int *p) { ++visits; return p; }
template<class T> void destroy(T *p) { p->~T(); }
using Number = int;
using Group = Items;
int main() {
    alignas(16) unsigned char buf[128] = {};
    buf[15] = 71;
    buf[112] = 93;
    void *storage = buf + 16;
    static_assert(sizeof(Leaf) <= 96 && sizeof(Items) <= 96);
    Leaf *leaf = new (storage) Leaf();
    Root *root = leaf;
    static_assert(noexcept(root->~Root()));
    if (leaf->original() != 1 || leaf->Branch::Root::read() != 1 || root->read() != 3) return 1;
    once(root)->~Root();
    if (events != 321 || visits != 1) return 2;
    events = 0;
    leaf = new (storage) Leaf;
    leaf->Root::~Root();
    if (events != 1) return 3;
    events = 0;
    Items *items = new (storage) Items;
    once(items)->~Group();
    if (events != 54 || visits != 2) return 4;
    events = 0;
    items = new (storage) Items;
    (*items).~Items();
    if (events != 54) return 5;
    int *number = new (storage) int(17);
    once(number)->~Number();
    if (visits != 3) return 6;
    events = 0;
    Item *single = new (storage) Item(7);
    destroy(single);
    if (events != 7 || buf[15] != 71 || buf[112] != 93) return 7;
    return 0;
}
