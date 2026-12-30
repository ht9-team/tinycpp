#include <cstddef>
int select_null(int) { return 1; }
int select_null(int *) { return 2; }
int select_null(std::nullptr_t) { return 42; }
int null_pair(std::nullptr_t, std::nullptr_t) { return 3; }
int null_ref(const std::nullptr_t &value) { return value == nullptr; }
std::nullptr_t next_null(int &calls) { ++calls; return nullptr; }
