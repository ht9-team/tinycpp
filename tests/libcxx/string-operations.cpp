#include <string>
#include <stdexcept>

int main() {
    const std::string text("a\0ba\0ba", 7);
    const std::string key("a\0b", 3);
    const std::string empty;
    const auto none = std::string::npos;
    if (text.substr() != text || text.substr(3, 3) != key) return 1;
    if (text.substr(5, 99) != "ba" || !text.substr(text.size()).empty()) return 2;
    if (!text.substr(3, 0).empty() || !empty.substr().empty()) return 3;

    // The C-string overload stops at zero. The counted overload includes it.
    if (text.find(key) != 0 || text.find(key, 1) != 3 || text.find(key, 4) != none) return 4;
    if (text.rfind(key) != 3 || text.rfind(key, 2) != 0 || text.rfind(key, 3) != 3) return 5;
    if (text.find('\0') != 1 || text.find('\0', 2) != 4 || text.find('a', 7) != none) return 6;
    if (text.rfind('\0') != 4 || text.rfind('\0', 3) != 1 || text.rfind('b', 1) != none) return 7;
    if (text.find("ba") != 2 || text.find("ba", 3) != 5 || text.rfind("ba", 4) != 2) return 8;
    if (text.rfind(key.c_str()) != 6 || text.rfind(key.c_str(), none, 3) != 3) return 9;
    if (text.find("\0ba", 1, 3) != 1 || text.rfind("\0ba", 6, 3) != 4) return 10;
    if (text.find(text.c_str() + 2, 3, 2) != 5 || text.rfind(text, 0) != 0) return 11;
    if (text.find(empty, 7) != 7 || text.find(empty, 8) != none || text.find(key, none) != none) return 12;
    if (text.rfind("") != 7 || text.rfind(empty, 2) != 2 || text.rfind("a", 0, 0) != 0) return 13;
    if (empty.rfind(empty) != 0 || empty.rfind('a') != none || empty.find(key) != none) return 14;
    if (key.rfind(text) != none || key.find(text) != none || key.rfind("xyz") != none) return 15;

    if (key.compare(text) >= 0 || text.compare(key) <= 0 || text.compare(text) != 0) return 16;
    if (key.compare("a") <= 0 || key.compare(std::string("a\0c", 3)) >= 0) return 17;
    if (text.compare(3, 3, key) || text.compare(5, none, "ba")) return 18;
    if (text.compare(1, 3, "\0ba", 3) || text.compare(0, 3, text, 3, 3)) return 19;
    if (text.compare(7, 0, empty) || text.compare(3, 2, key) >= 0) return 20;

    std::string edit = text.substr(2, 4);
    edit.front() = 'x';
    edit.back() = 'y';
    const std::string &view = edit;
    if (view.front() != 'x' || view.back() != 'y' || text[2] != 'b') return 21;
    edit.resize(80, edit.front());
    if (edit.size() != 80 || edit[2] || edit[3] != 'y' || edit.back() != 'x' || edit.c_str()[80]) return 22;
    edit.resize(4);
    edit.pop_back();
    if (edit.size() != 3 || edit.back() || edit.c_str()[3]) return 23;
    edit.resize(7);
    if (edit != std::string("xa\0\0\0\0\0", 7) || edit.c_str()[7]) return 24;
    edit.resize(0);
    if (!edit.empty() || edit.c_str()[0]) return 25;

    edit = text;
    if (&edit.erase(1, 3) != &edit || edit != std::string("a\0ba", 4)) return 26;
    if (edit.erase(edit.size(), 1).erase(2, 0).size() != 4) return 27;
    if (edit.erase(2, none) != std::string("a\0", 2) || edit.c_str()[2]) return 28;
    edit.pop_back();
    edit.pop_back();
    if (!edit.empty() || edit.c_str()[0]) return 29;

    std::string joined = key + key;
    if (joined != std::string("a\0ba\0b", 6) || key.size() != 3) return 30;
    if ("<" + key + ">" != std::string("<a\0b>", 5)) return 31;
    if ('[' + key + ']' != std::string("[a\0b]", 5)) return 32;
    if (key + '\0' != std::string("a\0b\0", 4) || '\0' + key != std::string("\0a\0b", 4)) return 33;
    joined = joined + joined.c_str() + '\0';
    if (joined.size() != 8 || joined[6] != 'a' || joined[7]) return 34;
    joined = joined.substr(0, 3) + joined;
    if (joined.size() != 11 || joined.find(key, 6) != 6 || joined.c_str()[11]) return 35;
    try { text.substr(8); return 36; }
    catch (const std::out_of_range &e) { if (!e.what()[0]) return 37; }
    try { edit.erase(none); return 38; }
    catch (const std::logic_error &) { if (!edit.empty()) return 39; }
    try { key.compare(0, 1, text, 8, 0); return 40; }
    catch (const std::out_of_range &) {}
    try { edit.resize(none); return 41; }
    catch (const std::length_error &) { if (!edit.empty()) return 42; }
    std::logic_error kept("before");
    {
        char input[] = "after";
        std::logic_error message(input);
        input[0] = 'X';
        std::logic_error copy(message);
        kept = copy;
    }
    if (std::string(kept.what()) != "after") return 43;
    if (std::string(5, 'x') != "xxxxx") return 44;
    return 0;
}
