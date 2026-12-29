"""Deterministic C++17 cross-products, kept separate from upstream case counts."""
from itertools import product


def generate(directory):
    directory.mkdir(exist_ok=True)
    types = ("short", "signed char", "unsigned short", "unsigned char")
    updates = ("x + i", "x - i", "x ^ (i + 1)", "x * 2 + i")
    exits = ("continue", "break", "goto done", "return state")
    for seed, (kind, update, branch) in enumerate(product(types, updates, exits)):
        # Values stored in signed narrow fields stay in range. Accumulation
        # is unsigned and the operands of every shift have bounded widths.
        source = f'''
extern "C" int puts(const char *);
unsigned trace;
struct Guard {{
    int id;
    Guard(int i) : id(i) {{ trace = trace * 17 + id; }}
    ~Guard() {{ trace = trace * 31 + id; }}
}};
template<class T, int N> struct Buffer {{
    T data[N];
    T &operator[](int i) {{ return data[i]; }}
}};
void change(unsigned &value, int number) {{
    value = (value << 3) ^ (value >> 5) ^ (unsigned)number;
}}
unsigned compute(int start) {{
    unsigned state = start;
    Buffer<{kind}, {3 + seed % 5}> values = {{}};
    Guard enclosing(9);
    for (int i = 0; i < 15; ++i) {{
        Guard current(i);
        int index = i % {3 + seed % 5};
        int x = (start + i * 7) % 39 - 18;
        values[index] = {update};
        change(state, values[index]);
        if (i == {3 + seed % 8}) {branch};
        state += (unsigned)values[0];
    }}
done:
    return state;
}}
int main() {{
    unsigned result = compute({seed + 2});
    result ^= trace;
    const char *digits = "0123456789abcdef";
    char text[9] = {{}};
    for (int i = 7; i >= 0; --i) {{
        text[i] = digits[result & 15];
        result >>= 4;
    }}
    puts(text);
    return 0;
}}
'''
        target = directory / f"case-{seed:02d}.cpp"
        target.write_text(source)
        yield "generated/" + target.name, [target]
