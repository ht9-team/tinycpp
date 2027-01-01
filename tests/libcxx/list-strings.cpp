#include <algorithm>
#include <string>
#include <vector>

int main() {
    std::vector<std::string> words{"pear", "fig", "apple", "kiwi", "", "fig", "a"};
    if (words.size() != 7 || words.front() != "pear" || !words[4].empty()) return 1;

    // Two copies of the same lvalue must keep their own buffers and lengths.
    std::string source("A-B");
    source[1] = 0;
    std::vector<std::string> mixed{source, "end", source};
    source[0] = 'X';
    mixed[0][2] = 'Z';
    if (mixed[0][0] != 'A' || source[2] != 'B' || mixed[1] != "end") return 2;
    if (mixed[2].size() != 3 || mixed[2][0] != 'A' || mixed[2][1] || mixed[2][2] != 'B') return 3;

    int calls = 0;
    bool longest = true;
    auto by_length = [longest, &calls](const std::string &a, const std::string &b) {
        ++calls;
        if (a.size() == b.size()) return a < b;
        return longest ? a.size() > b.size() : a.size() < b.size();
    };
    longest = false;
    std::vector<std::string> empty;
    std::sort(empty.begin(), empty.end());
    std::sort(empty.begin(), empty.end(), by_length);
    std::sort(words.begin(), words.begin() + 1, by_length);
    if (calls || !empty.empty() || words.front() != "pear") return 4;

    std::vector<std::string> saved(words);
    std::sort(words.begin(), words.end(), by_length);
    const char *ranked[] = {"apple", "kiwi", "pear", "fig", "fig", "a", ""};
    if (!calls) return 5;
    for (int i = 0; i < 7; ++i)
        if (words[i] != ranked[i]) return 6;
    words.front()[0] = 'A';
    if (saved[2] != "apple" || saved.front() != "pear") return 7;

    std::sort(saved.begin(), saved.end());
    const char *alphabetical[] = {"", "a", "apple", "fig", "fig", "kiwi", "pear"};
    for (int i = 0; i < 7; ++i)
        if (saved[i] != alphabetical[i]) return 8;
    std::sort(saved.begin() + 1, saved.end() - 1, by_length);
    if (!saved.front().empty() || saved.back() != "pear" || saved[1] != "apple" ||
        saved[2] != "kiwi" || saved[3] != "fig" || saved[4] != "fig" || saved[5] != "a") return 9;
    return 0;
}
