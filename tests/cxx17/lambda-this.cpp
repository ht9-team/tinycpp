class Counter {
    int value;
    int read() const { return value; }
    void add(int n) { value += n; }
public:
    int exercise() {
        value = 40;
        auto live = [this] { this->add(2); return &value; };
        auto snapshot = [*this] { return &this->value; };
        auto mutable_copy = [*this](auto n) mutable { add(n); return read(); };
        if (live() != &value || value != 42) return 1;
        if (snapshot() == &value || *snapshot() != 40) return 2;
        if (mutable_copy(2) != 42 || mutable_copy(1) != 43 || value != 42) return 3;
        int extra = 2;
        auto copied = [=, *this] { return value + extra; };
        auto implicit = [=] { return read() + extra; };
        auto ref = [&] { return this->value + extra; };
        auto explicit_ref = [&, this] { return value + extra; };
        add(1);
        ++extra;
        if (copied() != 44 || implicit() != 45 || ref() != 46 || explicit_ref() != 46) return 4;
        auto nested = [*this]() mutable {
            [this] { ++value; }();
            return [*this] { return read(); }();
        };
        if (nested() != 44 || nested() != 45 || value != 43) return 5;
        auto independent = nested;
        if (independent() != 46 || nested() != 46 || value != 43) return 6;
        return 0;
    }
    auto saved() const { return [*this](int delta) { return read() + delta; }; }
    auto actual() { return [this](int delta) { add(delta); return value; }; }
};
int main() {
    Counter c;
    int result = c.exercise();
    if (result) return result;
    auto saved = c.saved();
    auto actual = c.actual();
    return actual(-1) != 42 || saved(-1) != 42;
}
