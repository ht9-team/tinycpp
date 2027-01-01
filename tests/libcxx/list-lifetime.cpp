#include <initializer_list>

int live, attempts, copies, wrong, previous, last;

struct S {
    const S *self;
    int value, level;
    S(int n) : self(this), value(n), level(0) {
        ++attempts;
        if (n < 0) throw n;
        level = ++live;
    }
    S(const S &other) : self(this), value(other.value), level(++live) {
        if (other.self != &other) ++wrong;
        ++copies;
    }
    ~S() {
        // Check reverse completion order even when argument order varies.
        if (self != this || level != live) ++wrong;
        --live;
        previous = last;
        last = value;
        value = -1;
    }
};

using List = std::initializer_list<S>;

int sum(List items) {
    int result = 0;
    for (const S &s : items) {
        if (s.self != &s || s.level > live) ++wrong;
        result += s.value;
    }
    return result;
}
int by_reference(const List &items) { return sum(items); }
const S *first(List items) { return items.begin(); }
int combine(List a, List b) {
    if (live != 4) ++wrong;
    return sum(a) + sum(b);
}
void reject(List items) { throw sum(items); }
int tokens;
struct Token {
    Token() { ++tokens; }
    Token(const Token &) = delete;
    ~Token() { --tokens; }
};
void pending(List, Token) { ++wrong; }
void pending_other(Token, List) { ++wrong; }

struct Total {
    int value;
    Total(List items) : value(sum(items)) { if (live != 2) ++wrong; }
};

int main() {
    {
        S seed(20);
        List local{seed, 22};
        if (live != 3 || copies != 1 || local.begin() == &seed) return 1;
        {
            auto copy = local;
            if (copy.begin() != local.begin() || sum(copy) != 42) return 2;
        }
        if (live != 3 || by_reference(local) != 42 || copies != 1) return 3;
    }
    if (live || wrong) return 4;
    {
        auto values = {S(12), S(30)};
        const List &ref = List{20, 22};
        if (live != 4 || sum(values) != 42 || sum(ref) != 42) return 5;
    }
    if (live || wrong || previous != 30 || last != 12) return 6;

    int n = 0;
    for (const S &s : {S(20), S(22), S(7)}) {
        if (live != 3 || s.self != &s) return 7;
        n += s.value;
        if (n == 42) break;
    }
    if (n != 42 || live || wrong) return 8;
    n = sum({19, 23});
    if (n != 42 || live || wrong) return 9;
    n = by_reference({21, 21});
    if (n != 42 || live || wrong) return 10;
    Total total{20, 22};
    if (total.value != 42 || live || wrong) return 11;

    // Returning a pointer does not end the enclosing full-expression.
    bool held = List{S(42)}.begin()->value == 42 && live == 1;
    if (!held || live || wrong) return 12;
    held = first({S(42)})->value == 42 && live == 1;
    if (!held || live || wrong) return 13;
    for (int i = 0; i < 12; ++i) {
        int before = attempts;
        bool used = (i & 1) && sum({i, 1}) == i + 1;
        if (used != ((i & 1) != 0) || attempts != before + (used ? 2 : 0) || live || wrong)
            return 14;
    }

    {
        S outer(8);
        int before = attempts;
        try { List partial{1, 2, -7, 4}; return 15; }
        catch (int code) {
            if (code != -7 || live != 1 || wrong || attempts != before + 3 ||
                previous != 2 || last != 1) return 16;
        }
        try { reject({3, 4}); return 17; }
        catch (int code) {
            if (code != 7 || live != 1 || wrong || previous != 4 || last != 3) return 18;
        }
        if (outer.self != &outer || outer.value != 8) return 19;
    }
    n = combine({10, 11}, {12, 9});
    if (n != 42 || live || wrong) return 20;
    // Either argument may run first. Exercise failure on both sides.
    try { combine({1, 2}, {3, -5}); return 21; }
    catch (int code) { if (code != -5 || live || wrong) return 22; }
    try { combine({3, -5}, {1, 2}); return 23; }
    catch (int code) { if (code != -5 || live || wrong) return 24; }
    if (copies != 1) return 25;
    try { pending({3, -9}, Token{}); return 26; }
    catch (int code) { if (code != -9 || tokens || live || wrong) return 27; }
    try { pending_other(Token{}, {3, -9}); return 28; }
    catch (int code) { if (code != -9 || tokens || live || wrong) return 29; }
    {
        const List &bound = {20, 22};
        if (sum(bound) != 42 || live != 2) return 30;
    }
    return live || wrong ? 31 : 0;
}
