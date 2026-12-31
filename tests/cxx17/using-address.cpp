struct Base {
protected:
    static int choose(int n) noexcept { return n + 2; }
    int choose(long n) const { return value + n; }
    int value;
};
struct Second {
    static int choose(double n) { return (int)n * 2; }
    static int &slot() { static int storage = 42; return storage; }
    int slot(int n) const { return n - 1; }
};
struct View : Base, Second {
    using Base::choose, Second::choose, Second::slot;
    void set(int n) { value = n; }
    int choose(char n) const { return value - n; }
};
struct Again : View {
    using View::choose;
    int choose(long n) const { return View::choose(n) + 1; }
    static int convert() {
        int (*fn)(int) = choose;
        return fn(40);
    }
};
int main() {
    int (*first)(int) noexcept = &View::choose;
    int (*second)(double) = View::choose;
    int (Base::*third)(long) const = &View::choose;
    int (View::*fourth)(char) const = &View::choose;
    int (*fifth)(int) = &Again::choose;
    int (Again::*sixth)(long) const = &Again::choose;
    Again obj{};
    obj.set(40);
    if (first(40) != 42 || second(21.0) != 42 || (obj.*third)(2L) != 42) return 1;
    if ((obj.*fourth)(-2) != 42 || fifth(40) != 42 || (obj.*sixth)(1L) != 42) return 2;
    int *slot = &View::slot();
    return *slot != 42 || Again::convert() != 42;
}
