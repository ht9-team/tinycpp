#include "alignment.h"
using Address = unsigned long;
extern char prefix, one, two;
alignas(64) extern int counter;
extern int detected;
alignas(4096) extern unsigned char block[3];
int *cached(int);
int *binding_address();
int sum();
int main() {
    if (reinterpret_cast<Address>(&DataPage::number) % 256 ||
        reinterpret_cast<Address>(DataPage::bytes) % 64 ||
        DataPage::number + DataPage::bytes[2] != 42) return 15;
    if (prefix != 7 || one + two != 9 || counter + detected != 42) return 1;
    if (reinterpret_cast<Address>(&one) % alignof(long) ||
        reinterpret_cast<Address>(&two) % alignof(long)) return 2;
    if (reinterpret_cast<Address>(&counter) % 64 || reinterpret_cast<Address>(&detected) % 128)
        return 3;
    if (reinterpret_cast<Address>(&block[0]) % 4096 || block[2] != 3 ||
        sizeof(block) != 3 || alignof(decltype(counter)) != alignof(int)) return 4;
    int *p = cached(42);
    if (reinterpret_cast<Address>(p) % 256 || p != cached(1) || *p != 42) return 5;
    if (reinterpret_cast<Address>(binding_address()) % 32 || sum() != 42) return 6;
    ShortRow r = shift(ShortRow{19}, 23);
    if (r.value != 42 || reinterpret_cast<Address>(&r) % 16) return 7;
    if (scale(RealRow{10.5}, 4).value != 42.0) return 8;
    if (stack_row(1,2,3,4,5,6,7,WideRow{4,7},3) != 42) return 9;
    Row rows[2] = {{7,19,23}, {7,20,22}};
    if (!check_row(rows[1], 42) || reinterpret_cast<Address>(&rows[0].x) -
        reinterpret_cast<Address>(&rows[0]) != 16) return 10;
    WithBase item{{}, 3, 42};
    if (reinterpret_cast<Address>(&item.x) - reinterpret_cast<Address>(&item) != 16) return 11;
    int calls = 0;
    if (empty_args(Tag{}, 1, make_empty(calls), 4, Flag{}, 11) != 42 || calls != 1) return 12;
    if (empty_stack(1, 2, 3, 4, 5, 6, Tag{}, 7, Flag{}, 14) != 42) return 13;
    for (int i = 0; i < 32; ++i) {
        Row made = build_aligned(1, 2, 3, 4, 5, 6000000000L + i, 7);
        if (made.tag != 7 || made.x != 32 || made.y != (int)(6000000007L + i)) return 14;
    }
    return 0;
}
