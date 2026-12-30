#include <measure.h>
#include <stdio.h>

Reading sample(int id, ...) {
    std::va_list args;
    va_start(args, id);
    std::va_list saved;
    va_copy(saved, args);
    Reading first = read_samples(saved);
    va_end(saved);
    Reading second = read_samples(args);
    va_end(args);
    return first == second ? first : invalid;
}

int main() {
    static_assert(sizeof(Reading) == 8 && sizeof(Channel) == 1);
    short expected = 42;
    Reading value = sample(1, Channel::primary, 10.5f, expected);
    if (sample(2, Channel::backup, 10.5f, expected) != invalid) return 1;
    if (classify(42) != 2 || classify(invalid) != 0) return 2;
    if (value == valid && classify(value) == 1) puts("calibrated");
    else if (value == invalid && classify(value) == 0) puts("out of range");
    else return 3;
    return 0;
}
