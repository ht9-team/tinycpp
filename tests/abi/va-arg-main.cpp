#include <cstdarg>

enum class Small : short { low = -301, high = 260 };
enum class Byte : unsigned char { large = 251 };
int consume(std::va_list);
int named_stack(int, int, int, int, int, int, int, ...);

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
    signed char tiny = -7;
    if (named_stack(1, 2, 3, 4, 5, 6, 7, 81, 3.5f)) return 8;
    return forward(0.25, 42, Small::low, tiny, 1.25f, Byte::large, 4000000000u,
                   &value, -5000000000LL, 2.25, 3.25f, 4.25, 5.25f, 6.25, 7.25f,
                   8.25, Small::high, 9.25f, 6000000000UL);
}
