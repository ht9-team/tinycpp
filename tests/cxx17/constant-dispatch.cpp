// Static objects use the final table even when the primary base is not
// the first declared base. The second view needs a this-adjusting thunk.
struct Prefix {
    int offset;
    constexpr Prefix(int n) : offset(n) {}
};
struct Reader {
    virtual int read() const { return -1; }
};
struct Probe {
    virtual int inspect() const = 0;
};
struct Sample : Prefix, Reader, Probe {
    int value;
    constexpr Sample(int n) : Prefix(2), Reader(), Probe(), value(n) {}
    constexpr int result() const { return offset + value; }
    int read() const override { return result(); }
    int inspect() const override { return 2 * result(); }
};
constexpr Sample first(40);
constexpr Sample second = first;
static_assert(first.result() == 42 && second.value == 40);
static_assert(Sample{17}.result() == 19);
int read(const Reader &r) { return r.read(); }
int inspect(const Probe *p) { return p->inspect(); }
int main() {
    constexpr Sample local(19);
    static_assert(local.result() == 21);
    if (read(first) != 42 || inspect(&first) != 84) return 1;
    if (read(second) != 42 || inspect(&second) != 84) return 2;
    if (read(local) != 21 || inspect(&local) != 42) return 3;
    const Probe *p = &first;
    return dynamic_cast<const Sample *>(p) != &first || dynamic_cast<const Reader *>(p) != &first;
}
