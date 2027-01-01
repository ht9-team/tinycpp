// Use the real allocator except for a selected string buffer. The vector
// backing allocation and all deallocations use their normal paths.
#include <stdlib.h>
static bool refuse_buffer;
static void *string_alloc(size_t bytes) {
    if (refuse_buffer) return nullptr;
    return malloc(bytes);
}
#define malloc string_alloc
#include <string>
#undef malloc
#include <vector>

int main() {
    std::vector<std::string> source, target;
    std::string text("source");
    if (!source.reserve(1) || !source.push_back(text)) return 1;
    target.emplace_back("target");
    std::string *old = source.data();
    refuse_buffer = true;
    if (source.push_back(source.front()) || source.data() != old ||
        source.size() != 1 || source.front() != "source") return 2;
    if (target.copy_from(source) || target.size() != 1 || target[0] != "target") return 3;
    try { target = source; return 4; }
    catch (const std::bad_alloc &) {}
    if (target.size() != 1 || target.front() != "target") return 5;
    refuse_buffer = false;
    if (!target.copy_from(source) || target.front() != "source") return 6;
    return 0;
}
