#include <algorithm>
#include <initializer_list>
#include <cstring>

int main() {
    int a[] = {1, 2, 3, 4, 5};
    int calls = 0;
    auto even = [&calls](int v) { ++calls; return v % 2 == 0; };
    if (std::any_of(a, a, even) || !std::all_of(a, a, even) || !std::none_of(a, a, even) || calls) return 1;
    if (!std::any_of(a, a + 5, even) || calls != 2) return 2;
    if (std::all_of(a, a + 5, even) || calls != 3) return 3;
    if (std::none_of(a, a + 5, even) || calls != 5) return 4;
    if (std::find_if(a, a + 5, even) != a + 1 || calls != 7) return 5;
    if (std::find_if_not(a + 1, a + 5, even) != a + 2 || calls != 9) return 6;
    if (std::count_if(a, a + 5, even) != 2 || calls != 14) return 7;
    const char *word = "for";
    if (auto keywords = {"if", "for", "while"};
        std::any_of(keywords.begin(), keywords.end(),
                    [&word](const char *kw) { return std::strcmp(word, kw) == 0; })) return 0;
    return 8;
}
