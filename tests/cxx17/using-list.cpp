namespace lib::detail {
    using Count = long;
    int value = 19;
    int sum(int n) { return value + n; }
    long sum(long n) { return value + n + 1; }
    int pair[] = {1, 2};
    auto &[first, second] = pair;
}
namespace facade {
    using lib::detail::Count, lib::detail::value, lib::detail::sum;
    using lib::detail::first, lib::detail::second, lib::detail::first;
}
namespace facade {
    Count total() { return sum(22L); }
}
namespace adapter::api {
    using facade::first, facade::value, facade::Count;
}
namespace [[deprecated]] legacy { int unused; }
using facade::total, facade::second;
int main() {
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
    return 0;
}
