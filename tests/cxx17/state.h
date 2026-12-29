template<class T> T cell;
template<int N> inline int counter{N};
template<bool... B> bool all_true = (B && ...);
template<bool Head, bool... Tail> bool all_from = (Head && ... && Tail);
template<int Start, unsigned char... Tail> constexpr int total_from() {
    return (Start + ... + Tail);
}
template<int Start = 42, int... Tail> struct Numbers {
    static constexpr int sum = (Tail + ... + Start);
};
int *other_cell();
int *other_counter();
void update();
