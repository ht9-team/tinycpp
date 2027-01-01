#include "wordcount.h"

int main() {
    WordCounts counts;
    std::string word;
    while (std::cin >> word)
        ++counts[word];
    if (std::cin.bad() || !std::cin.eof()) return 1;

    write_counts(std::cout, counts);
    return std::cout.fail() ? 2 : 0;
}
