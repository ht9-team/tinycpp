#include <type_traits>

int events, calls;
struct Root {
    virtual ~Root() { events = events * 10 + value(); }
    virtual int value() const { return 1; }
};
struct Middle : Root {
    int id = 2;
    int value() const override { return id; }
    ~Middle() override { events = events * 10 + value(); }
};
struct End : Middle {
    int value() const override { return 3; }
};
struct Pure {
    virtual ~Pure() = 0;
};
Pure::~Pure() { ++calls; }
struct Concrete final : Pure {};
struct Plain { ~Plain() {} };
static_assert(std::has_virtual_destructor_v<Root> && std::has_virtual_destructor_v<End>);
static_assert(!std::has_virtual_destructor_v<Plain> && !std::has_virtual_destructor_v<int>);
static_assert(std::is_abstract_v<Pure> && !std::is_abstract_v<Concrete>);

Root *get(Root *p) { ++calls; return p; }
int main() {
    Root *first = new End;
    if (!first || first->value() != 3) return 1;
    delete get(first);
    if (events != 21 || calls != 1) return 2;
    first = nullptr;
    delete get(first);
    if (events != 21 || calls != 2) return 3;
    {
        End local;
        Root &r = local;
        if (r.value() != 3) return 4;
    }
    if (events != 2121) return 5;
    events = 0;
    Middle *rows = new Middle[2];
    if (rows[1].value() != 2) return 6;
    rows[0].id = 5;
    rows[1].id = 4;
    delete[] rows;
    if (events != 4151) return 7;
    rows = nullptr;
    delete[] rows;
    if (events != 4151) return 8;
    Pure *p = new Concrete;
    delete p;
    return calls != 3;
}
