extern int scalar_in, scalar_out, array_in, array_out, wrong;
extern unsigned long bytes;
int destructors;
struct First { virtual ~First() { ++destructors; } int n; };
struct Second { virtual ~Second() { ++destructors; } int m; };
struct Both : First, Second { ~Both() override { ++destructors; } };
struct Counted {
    int value = 42;
    ~Counted() { ++destructors; }
};
int main() {
    int *x = new int(42);
    if (scalar_in != 1 || bytes != sizeof(int) || *x != 42) return 1;
    delete x;
    Second *secondary = ::new Both;
    if (scalar_in != 2 || scalar_out != 1 || bytes != sizeof(Both)) return 2;
    ::delete secondary;
    if (scalar_out != 2 || destructors != 3 || wrong) return 3;
    secondary = new Both;
    delete secondary;
    if (scalar_out != 3 || destructors != 6 || wrong) return 4;
    auto p = new Counted[2][3];
    if (array_in != 1 || bytes < sizeof(Counted) * 6 || p[1][2].value != 42) return 5;
    delete[] p;
    if (destructors != 12 || array_out != 1 || wrong) return 6;
    int *values = new int[4]{20,22};
    if (values[0]+values[1] != 42 || values[2] || values[3]) return 7;
    delete[] values;
    int *nil = nullptr;
    delete nil;
    delete[] nil;
    return wrong || scalar_in != 3 || scalar_out != 3 || array_in != 2 || array_out != 2;
}
