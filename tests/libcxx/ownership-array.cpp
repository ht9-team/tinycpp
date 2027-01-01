#include <memory>
#include <utility>

struct Plain { int x, y; };

int attempts, live, destroyed, stop;
struct Element {
    int id;
    Element() : id(++attempts) {
        if (id == stop) throw id;
        ++live;
    }
    ~Element() { --live; destroyed = 10 * destroyed + id; }
};

int main() {
    auto zero = std::make_unique<int>();
    auto answer = std::make_unique<int>(42);
    if (*zero != 0 || *answer != 42) return 1;
    Plain source{19, 23};
    auto blank = std::make_unique<Plain>();
    auto copy = std::make_unique<Plain>(source);
    source.x = 0;
    if (blank->x || blank->y || copy->x != 19 || copy->y != 23) return 2;

    int n = 17;
    auto values = std::make_unique<int[]>(n);
    for (int i = 0; i < n; ++i) {
        if (values[i]) return 3;
        values[i] = i + 1;
    }
    int *address = values.get();
    std::unique_ptr<int[]> moved(std::move(values));
    if (values || moved.get() != address || moved[0] != 1 || moved[n - 1] != n) return 4;
    {
        auto objects = std::make_unique<Element[]>(3);
        if (live != 3 || objects[0].id != 1 || objects[2].id != 3) return 5;
        Element *raw = objects.release();
        if (objects || live != 3 || destroyed) return 6;
        objects.reset(raw);
    }
    if (live || destroyed != 321) return 7;

    // A failed third constructor leaves only two elements to destroy.
    attempts = destroyed = 0;
    stop = 3;
    try { auto partial = std::make_unique<Element[]>(5); return 8; }
    catch (int code) { if (code != 3 || attempts != 3) return 9; }
    return live || destroyed != 21 ? 10 : 0;
}
