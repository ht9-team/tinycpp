#include <string>
#include <map>
#include <algorithm>
#include <cstdio>
#include <cstring>

std::map<int, std::string> lines;
int main() {
    lines[10] = "seed";
    if (auto it = lines.find(10); it != lines.end()) {
        std::string copy = it->second;
        if (copy != "seed") return 1;
    } else return 2;
    if (char buf[12]; std::fgets(buf, 12, stdin)) lines[0] += buf;
    if (lines.size() != 2 || lines[0] != "while\n") return 3;
    const char *text = lines[0].c_str();
    if (auto keys = {"if\n", "for\n", "while\n"};
        std::any_of(keys.begin(), keys.end(),
                    [&text](const char *key) { return std::strcmp(text, key) == 0; })) return 0;
    return 4;
}
