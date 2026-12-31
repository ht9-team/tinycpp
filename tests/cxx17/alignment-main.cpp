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
    if (reinterpret_cast<Address>(&original_batch) % 128 ||
        reinterpret_cast<Address>(&original_batch.entry) - reinterpret_cast<Address>(&original_batch) != 128 ||
        reinterpret_cast<Address>(&original_batch.entry.sample) - reinterpret_cast<Address>(&original_batch) != 160)
        return 16;
    Sample32 delta{23};
    if (reinterpret_cast<Address>(&delta) % 32) return 17;
    auto revise = &revise_batch;
    for (int i = 0; i < 4; ++i) {
        // Keep the indirect target and staged arguments live across a
        // second call with a different stack alignment and result buffer.
        Batch128 result = revise(1, 2, 3, 4, 5, 6, delta, 7000000000L,
                                 relabel_entry(original_batch.entry, 20 + i), 17, original_batch, 19);
        if (reinterpret_cast<Address>(&result) % 128 || result.origin != 7 ||
            result.entry.key != 20 + i || result.entry.sample.reading != 6000000023L ||
            result.revision != 42) return 18;
    }
    if (original_batch.entry.key != 11 || original_batch.entry.sample.reading != 6000000000L ||
        original_batch.revision != 13) return 19;
    Sample32 adjusted = adjusted_sample(original_batch.entry, 11, 1.5, delta, 7000000000L, 0.5);
    if (reinterpret_cast<Address>(&adjusted) % 32 || adjusted.reading != 6000000023L) return 20;
    if (stacked_entry(1, 2, 3, 4, 5, 6, 7, original_batch.entry, 3) != 42) return 21;
    return 0;
}
