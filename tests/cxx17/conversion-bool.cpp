// C++17 [conv.bool] permits this conversion only in direct initialization.
int calls;
struct Nothing {
    operator decltype(nullptr)() const { ++calls; return nullptr; }
};
#ifdef PASS_ARGUMENT
void consume(bool);
void pass(Nothing n) { consume(n); }
#else
int main() {
    Nothing n;
    bool b(n);
    if (b || calls != 1) return 1;
    if (n) return 2;
    if (calls != 2) return 3;
    return static_cast<bool>(n) || calls != 3;
}
#endif
