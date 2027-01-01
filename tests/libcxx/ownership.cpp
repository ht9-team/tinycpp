#include <memory>
#include <utility>

int live, attempts, destroyed;
struct Item {
    int id;
    explicit Item(int n) : id(n) {
        ++attempts;
        if (n < 0) throw n;
        ++live;
    }
    Item(const Item &) = delete;
    Item &operator=(const Item &) = delete;
    ~Item() { --live; destroyed = destroyed * 10 + id; }
};

int main() {
    std::unique_ptr<Item> empty;
    std::unique_ptr<Item> none(nullptr);
    if (empty || none != nullptr || empty.release() != nullptr) return 1;
    {
        int id = 1;
        auto first = std::make_unique<Item>(id);
        Item *address = first.get();
        if (!first || first->id != 1 || &*first != address || live != 1) return 2;
        std::unique_ptr<Item> second(new Item(2));
        second = std::move(first);
        if (first != nullptr || second.get() != address || live != 1 || destroyed != 2) return 3;
        std::unique_ptr<Item> owner(std::move(second));
        if (second || owner.get() != address || destroyed != 2) return 4;

        auto other = std::make_unique<Item>(3);
        owner.swap(other);
        if (owner->id != 3 || other.get() != address || live != 2) return 5;
        Item *released = other.release();
        if (other || released != address || live != 2 || destroyed != 2) return 6;
        other.reset(released);
        owner.reset(new Item(4));
        if (owner->id != 4 || other->id != 1 || live != 2 || destroyed != 23) return 7;
        other = nullptr;
        if (other != nullptr || live != 1 || destroyed != 231) return 8;
        owner.reset();
        if (!(owner == nullptr) || live || destroyed != 2314) return 9;
    }
    {
        auto kept = std::make_unique<Item>(5);
        // A failed right-hand side must leave the old owner intact.
        try { kept = std::make_unique<Item>(-8); return 10; }
        catch (int n) { if (n != -8 || !kept || kept->id != 5) return 11; }
        if (live != 1 || destroyed != 2314) return 12;
        try {
            auto local = std::make_unique<Item>(6);
            throw 7;
        } catch (int n) {
            if (n != 7 || live != 1 || destroyed != 23146) return 13;
        }
    }
    if (live || attempts != 7 || destroyed != 231465) return 14;
    return 0;
}
