#include <type_traits>

struct Device {
    int n;
    int read() noexcept { return n; }
    void read(int x) noexcept { n = x; }
    long count() const { return n; }
};
template<class C, class F, F M> struct Entry { static constexpr int kind = 0; };
template<class R, class C, R(C::*M)()>
struct Entry<C, R(C::*)(), M> {
    using result = R;
    static constexpr int kind = 1;
    static R call(C &x) { return (x.*M)(); }
};
template<class C, class R, R(C::*M)() const>
struct Entry<C, R(C::*)() const, M> {
    static constexpr int kind = 2;
    static R call(const C &x) { return (x.*M)(); }
};
using Read = Entry<Device, int(Device::*)(), &Device::read>;
using Count = Entry<Device, long(Device::*)() const, &Device::count>;
static_assert(std::is_same_v<Read::result, int>);
static_assert(Read::kind == 1 && Count::kind == 2);
static_assert(Entry<Device, int(Device::*)() noexcept, &Device::read>::kind == 0);
static_assert(Entry<Device, void(Device::*)(int), &Device::read>::kind == 0);

template<class C, class R>
R query(C &x, R(C::*p)()) { return (x.*p)(); }
int main() {
    Device d{42};
    if (Read::call(d) != 42 || Count::call(d) != 42) return 1;
    return query(d, static_cast<int(Device::*)()>(&Device::read)) != 42;
}
