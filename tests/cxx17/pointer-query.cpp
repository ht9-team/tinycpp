#include <typeinfo>
template<class T> struct Storage {
    T value;
};
template<class T> struct Derived : T {
    T member;
};
struct Key { int code; };

static_assert(sizeof(Storage<void> *) == sizeof(void *));
static_assert(alignof(const Storage<void> *) == alignof(void *));
static_assert(sizeof(Derived<int> **) == sizeof(int **));

int main() {
    const std::type_info &invalid = typeid(Derived<void> **);
    if (invalid != typeid(Derived<void> **) || invalid == typeid(Derived<int> **)) return 1;
    const std::type_info &before = typeid(Storage<Key> *);
    Storage<Key> item{{42}};
    if (item.value.code != 42 || before != typeid(&item)) return 2;
    if (typeid(const Storage<Key> *) == before) return 3;
    return sizeof(Storage<Key>) != sizeof(Key);
}
