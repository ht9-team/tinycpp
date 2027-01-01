#include <string>

int main() {
    std::string bytes("a\0b", 3);
    if (bytes.length() != 3 || bytes[1] || bytes[2] != 'b') return 20;
    bytes.reserve(128);
    size_t reserved = bytes.capacity();
    if (reserved < 128 || bytes[2] != 'b') return 21;
    bytes.clear();
    for (int i = 0; i < 127; ++i) bytes.push_back('a');
    bytes += 'x';
    if (bytes.capacity() != reserved || bytes[127] != 'x' || bytes.c_str()[128]) return 22;
    std::string grown(static_cast<std::string &&>(bytes));
    bytes.push_back('z');
    if (bytes != "z" || grown[127] != 'x' || grown.capacity() < 128) return 23;
    std::string s = "alpha beta gamma";
    s.replace(0, 6, "").replace(s.find("gamma"), 5, "end");
    if (s != "beta end" || s.find("end", 6) != std::string::npos) return 1;
    if (s.find("", s.size()) != s.size() || s.find("", s.size() + 1) != std::string::npos) return 2;
    const char *suffix = s.c_str() + 5;
    if (&s.replace(0, 4, suffix) != &s || !(s == "end end")) return 3;
    s.replace(3, std::string::npos, "").replace(s.size(), 0, "!");
    if (s != "end!") return 4;
    std::string copy = s;
    copy += copy;
    if (copy != "end!end!" || s != "end!") return 5;
    s = copy;
    copy[1] = 0;
    if (s == copy || copy.find("end") != 4) return 6;
    std::string kept(copy);
    if (kept.size() != 8 || kept != copy || kept[2] != 'd') return 7;
    std::string moved(static_cast<std::string &&>(kept));
    if (moved != copy) return 8;
    kept = static_cast<std::string &&>(moved);
    if (kept != copy) return 9;
    for (int i = 0; i < 200; ++i) {
        s = "012345";
        s.replace(1, 1, s.c_str() + 2);
        if (s != "023452345") return 10;
        s += "!";
        if (s.find("!", 7) != 9) return 11;
    }
    s.clear();
    return !s.empty() || s.find("") != 0 || s.find("a") != std::string::npos;
}
