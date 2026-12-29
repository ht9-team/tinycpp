namespace units {
    struct Length { int n; };
    int operator+(const Length &x, int y) { return x.n + y; }
    int operator-(int x, const Length &y) { return x - y.n; }
}
enum class Flags : unsigned { one = 1, two = 2 };
unsigned operator|(Flags a, Flags b) { return (unsigned)a | (unsigned)b; }
struct Base {
    int number;
    int operator/(int x) const { return number / x; }
};
struct Derived : Base {};
struct Marker { int n; };
bool operator&&(Marker a, Marker b) { return a.n && b.n; }
int operator,(Marker a, Marker b) { return a.n + b.n; }
int seen;
Marker mark(int i) { seen = seen * 10 + i; return Marker{i}; }
int main() {
    units::Length l{20};
    if (l + 22 != 42 || 62 - l != 42) return 1;
    if ((Flags::one | Flags::two) != 3u) return 2;
    Derived d{{42}};
    if (d / 2 != 21) return 3;
    if (mark(0) && mark(2)) return 4;
    if (seen != 2) return 5;
    seen = 0;
    int x = (mark(1), mark(2));
    return x != 3 || seen != 12;
}
