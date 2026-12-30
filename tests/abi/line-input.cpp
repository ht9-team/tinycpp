#include <cstdio>
#include <cstring>

// Input consists of a split line, an empty line, 0xff, a zero byte,
// and an unterminated final line.
int main() {
    char buf[8] = {};
    buf[4] = '!';
    if (!std::fgets(buf, 4, stdin) || std::strcmp(buf, "abc") || buf[4] != '!') return 1;
    if (std::getchar() != 'd' || std::fgetc(stdin) != 'e') return 2;
    if (std::fgets(buf, 8, stdin) != buf || std::strcmp(buf, "f\n")) return 3;
    if (std::fgets(buf, 8, stdin) != buf || std::strcmp(buf, "\n")) return 4;
    if (std::fgetc(stdin) != 255 || std::fread(buf, 1, 1, stdin) != 1 || buf[0]) return 5;
    if (std::fgets(buf, 8, stdin) != buf || std::strcmp(buf, "tail")) return 6;
    if (std::fgets(buf, 8, stdin) || std::strcmp(buf, "tail") || std::getchar() != EOF) return 7;
    return 0;
}
