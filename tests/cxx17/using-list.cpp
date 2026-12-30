// An alias declared after the template definition must not change the
// meaning of a nondependent type during instantiation.
using OuterWord = unsigned long;
namespace order {
    template<class T> struct Early {
        using Word = OuterWord;
        OuterWord value;
        OuterWord read() const { return value; }
    };
    template<class T> int width(T) { return sizeof(OuterWord); }
}
namespace order {
    using OuterWord = unsigned char;
    template<class T> struct Late { OuterWord value; };
}
static_assert(sizeof(order::Early<int>) == sizeof(unsigned long));
static_assert(sizeof(order::Late<int>) == 1);
using GlobalCount = long;
int global_offset = 20;
int global_add(int n) { return global_offset + n; }
long global_add(long n) { return global_offset + n + 1; }
namespace bridge {
    using ::GlobalCount, ::global_offset, ::global_add;
    using ::global_add;
}
namespace forwarder { using ::bridge::global_add, bridge::global_offset; }
namespace lib::detail {
    using Count = long;
    int value = 19;
    int sum(int n) { return value + n; }
    long sum(long n) { return value + n + 1; }
    int pair[] = {1, 2};
    auto &[first, second] = pair;
}
namespace short_name = lib::detail;
namespace access_path = short_name;
namespace short_name = ::lib::detail;
namespace facade {
    namespace impl = ::access_path;
    using impl::Count, impl::value, impl::sum;
    using lib::detail::first, lib::detail::second, lib::detail::first;
}
namespace facade {
    Count total() { return sum(22L); }
}
namespace adapter::api {
    using facade::first, facade::value, facade::Count;
}
namespace lib::detail {
    int later() { return value + 23; }
}
namespace [[deprecated]] legacy { int unused; }
using facade::total, facade::second;
int main() {
    order::Early<int> early{300};
    if (early.read() != 300 || order::width(1) != sizeof(unsigned long)) return 10;
    bridge::GlobalCount extra = 21;
    if (bridge::global_add(extra) != 42 || forwarder::global_add(22) != 42) return 7;
    if (&global_offset != &forwarder::global_offset) return 8;
    {
        using ::global_add;
        if (global_add(22) != 42) return 9;
    }
    if (total() != 42 || facade::sum(23) != 42) return 1;
    if (&adapter::api::value != &lib::detail::value) return 2;
    {
        using adapter::api::Count, facade::sum, adapter::api::first;
        Count n = 22;
        if (sum(n) != 42) return 3;
        first = 40;
    }
    int first = 1;
    if (first != 1 || lib::detail::pair[0] + second != 42) return 4;
    if (access_path::later() != 42 || facade::impl::later() != 42) return 5;
    short_name::value = 20;
    if (facade::impl::sum(22) != 42 || &short_name::value != &facade::value) return 6;
    return 0;
}
