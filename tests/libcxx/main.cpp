#include <string>
#include <vector>
#include <stdio.h>
int main() {
    std::vector<std::string> words;
    std::string first("Tiny");
    if (!first.append("CPP") || !words.push_back(first)) return 1;
    first[0] = 'X';
    if (words[0][0] != 'T') return 2;
    for (int i = 0; i < 64; ++i) {
        if (!words.push_back(words[0])) return 3;
    }
    if (words.size() != 65 || words.capacity() < 65) return 4;
    if (words.reserve(SIZE_MAX) || words.size() != 65) return 5;
    std::vector<std::string> copy, moved;
    if (!copy.copy_from(words)) return 6;
    words[0][1] = 'Q';
    moved.move_from(copy);
    if (!copy.empty() || moved[0][1] != 'i') return 7;
    moved.pop_back();
    if (moved.size() != 64) return 8;
    puts(moved[0].c_str());
    moved.clear();
    return !moved.empty();
}
