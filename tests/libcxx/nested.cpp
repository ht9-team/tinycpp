#include <array>
#include <string>
#include <utility>

std::array<std::string, 2> globals;
std::pair<int, std::string> named{42, {"held"}};

int main() {
    if (!globals[0].empty() || !globals[1].empty()) return 1;
    globals[0].assign("first");
    if (!globals[1].empty() || globals[0].size() != 5) return 2;
    if (named.first != 42 || named.second.size() != 4 || named.second[0] != 'h') return 3;
    for (int i = 0; i < 100; ++i) {
        std::pair<int, std::string> item;
        std::array<std::string, 2> values;
        if (!item.second.empty() || !values[0].empty() || !values[1].empty()) return 4;
        item.second.assign("item");
        values[1].assign("right");
        if (!values[0].empty() || item.second.size() != 4 || values[1][4] != 't') return 5;
    }
    return globals[0][0] != 'f';
}
