#include <cstdarg>
#include "va-records.h"

enum class Small : short { low = -301, high = 260 };
enum class Byte : unsigned char { large = 251 };
int consume(std::va_list);
int named_stack(int, int, int, int, int, int, int, ...);
int null_arguments(int, ...);

constexpr decltype(nullptr) count_null(int &calls) {
    ++calls;
    return nullptr;
}
constexpr int ignore_arguments(int tag, ...) { return tag; }
constexpr bool check_nulls() {
    int calls = 0;
    decltype(nullptr) n = nullptr;
    return ignore_arguments(42, nullptr, n, count_null(calls)) == 42 && calls == 1;
}
static_assert(check_nulls());

int forward(double first, int mark, ...) {
    std::va_list ap;
    va_start(ap, mark);
    std::va_list copy;
    va_copy(copy, ap);
    int result = consume(copy);
    va_end(copy);
    if (!result) result = consume(ap);
    va_end(ap);
    return first != 0.25 || mark != 42 ? 7 : result;
}

int main() {
    int value = 43;
    int calls = 0;
    decltype(nullptr) n = nullptr;
    if (null_arguments(1, nullptr, &value, 0, n, nullptr, count_null(calls), n, 42) ||
        calls != 1) return 27;
    int status = records(1, Single{42}, IntReal{41, 1.25}, RealInt{2.5, 4000000000L},
                         Reals{3.75, -4.25}, Words{21, 22}, IntReal{15, 9.5}, 8.25,
                         Large{31, 32, 33}, 34);
    if (status) return status;
    status = rollback(2, 0.5, 1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5, RealInt{9.5, 30},
                      10, 11, 12, 13, Words{31, 32}, 14, 15, Aligned{41, 42}, 43);
    if (status) return status;
    VaPage page{71, 72};
    auto check = &aligned_va;
    for (int i = 0; i < 3; ++i) {
        // Keep the indirect target and page-aligned outgoing area live
        // across a nested variadic call with a different alignment.
        status = check(1, 2, 3, 4, 5, 6, nested_va(7, VaEntry{7, {23, 1.5}}, 23, 1.5),
                       1.25, 2.25, 3.25, 4.25, 5.25, 6.25, 7.25, 8.25,
                       VaPair{31, 3.25}, 9.25, VaEdge{41}, 42,
                       VaGroup{51, {52, {53, 5.25}}}, 7000000000L, page, 73,
                       VaEntry{81, {82, 8.5}}, 10.25);
        if (status) return status;
    }
    Large result = named_registers(IntReal{11, 1.25}, Words{21, 22}, Reals{3.25, 3.5},
                                   RealInt{4.25, 41}, IntReal{51, 5.25}, RealInt{6.25, 61}, 7.25);
    if (result.a != 41 || result.b != 51 || result.c != 61) return 35;
    auto named = &named_records;
    status = named(Words{11, 12}, Words{21, 22}, 30, Words{41, 42}, VaEntry{51, {52, 5.25}},
                   IntReal{61, 6.25}, Large{71, 72, 73}, VaGroup{81, {82, {83, 8.25}}}, 90);
    if (status) return status;
    VaIndirect source(41);
    if (named_indirect(source, Words{19, 23}) || source.value != 41) return 39;
    auto lambda = [](IntReal last, ...) {
        std::va_list ap;
        va_start(ap, last);
        RealInt next = va_arg(ap, RealInt);
        va_end(ap);
        return last.n == 19 && last.x == 1.25 && next.n == 23 && next.x == 2.5;
    };
    if (!lambda(IntReal{19, 1.25}, RealInt{2.5, 23})) return 40;
    signed char tiny = -7;
    if (named_stack(1, 2, 3, 4, 5, 6, 7, 81, 3.5f)) return 8;
    return forward(0.25, 42, Small::low, tiny, 1.25f, Byte::large, 4000000000u,
                   &value, -5000000000LL, 2.25, 3.25f, 4.25, 5.25f, 6.25, 7.25f,
                   8.25, Small::high, 9.25f, 6000000000UL);
}
