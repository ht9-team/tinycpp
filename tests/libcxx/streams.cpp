#include <iostream>
#include <string>

static bool recover() {
    if (std::cin || !std::cin.fail() || std::cin.eof()) return false;
    std::cin.clear();
    return std::cin.good();
}

int main() {
    int n = 0;
    long wide = 0;
    unsigned count = 0;
    char mark = '?';
    std::string text;
    if (!(std::cin >> n)) return 1;
    if (n == 7) {
        // A final digit sets eofbit alone. The next extraction also fails.
        if (!std::cin.eof() || std::cin.good() || std::cin.fail()) return 2;
        std::cin >> mark;
        return !std::cin.fail() || !std::cin.eof() || mark != '?';
    }
    std::cin >> wide >> count >> mark >> text;
    if (!std::cin.good() || text != "你好") return 3;
    std::cout << n << ' ' << wide << ' ' << count << ' ' << mark << ' ' << text
              << ' ' << true << false << std::endl;

    // Formatted input leaves the delimiter for getline. Check an empty
    // line, a custom separator and a line larger than a page.
    if (!std::getline(std::cin, text) || !text.empty()) return 4;
    if (!std::getline(std::cin, text, '|') || text != "A B") return 5;
    text[1] = 0;
    std::cout << text << '\n';
    if (!std::getline(std::cin, text) || text.size() != 8195) return 6;
    std::cout << text << std::endl;

    std::cin >> n;
    if (!recover() || n != 2147483647) return 7;
    std::cin >> n;
    if (!recover() || n != -2147483647 - 1) return 8;
    std::cin >> wide;
    if (!recover() || wide != 9223372036854775807L) return 9;
    std::cin >> wide;
    if (!recover() || wide != -9223372036854775807L - 1) return 10;
    std::cin >> count;
    if (!recover() || count != 4294967295u) return 11;

    // All overflowing digits must be consumed, but the non-digit remains.
    std::cin >> n;
    if (!recover()) return 12;
    std::cin >> mark >> n;
    if (!std::cin || mark != 'x' || n != -7) return 13;
    std::cerr << "retry " << mark << ' ' << n << std::endl;
    if (!std::getline(std::cin, text) || !text.empty()) return 14;
    if (!std::getline(std::cin, text) || !std::cin.eof() || std::cin.good()) return 15;
    std::cout << text << std::flush;
    if (std::getline(std::cin, text)) return 16;
    return !std::cin.eof() || !std::cin.fail();
}
