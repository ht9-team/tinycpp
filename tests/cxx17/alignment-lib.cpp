// The small prefix forces the following object to need section padding.
char prefix = 7;
alignas(64) extern int counter;
alignas(64) int counter = 19;
alignas(4096) unsigned char block[3] = {1, 2, 3};
alignas(128) auto detected = 23;
alignas(long) char one = 4, two = 5;

int *cached(int value) {
    alignas(256) static int result = value;
    return &result;
}

struct Parts { int x, y; };
Parts parts{20, 22};
alignas(32) auto [first, second] = parts;
int *binding_address() { return &first; }
int sum() { return first + second; }

#include "alignment.h"
alignas(256) int DataPage::number = 19;
alignas(64) unsigned char DataPage::bytes[3] = {0, 1, 23};
ShortRow shift(ShortRow r, int delta) {
    return ShortRow{r.value + delta};
}
RealRow scale(RealRow r, int factor) {
    return RealRow{r.value * factor};
}
long stack_row(int a, int b, int c, int d, int e, int f, int g, WideRow r, int last) {
    if (reinterpret_cast<unsigned long>(&r) % 16) return -1;
    return a + b + c + d + e + f + g + r.x + r.y + last;
}
int check_row(Row arg, int expected) {
    return arg.x + arg.y == expected && arg.tag == 7 &&
           reinterpret_cast<unsigned long>(&arg.x) % 16 == 0;
}

EmptyRow make_empty(int &calls) { ++calls; return EmptyRow{}; }
int empty_args(Tag, int x, EmptyRow e, int y, Flag f, int z) {
    if (reinterpret_cast<unsigned long>(&e) % 8 || reinterpret_cast<unsigned long>(&f) % 16)
        return -1;
    return x + 2 * y + 3 * z;
}
int empty_stack(int a, int b, int c, int d, int e, int f, Tag, int g, Flag, int h) {
    return a + b + c + d + e + f + g + h;
}

// The hidden result pointer shifts both of the last two arguments onto
// the caller's stack. Keep a separate page-aligned object across a call.
Row build_aligned(int a, int b, int c, int d, int e, long f, int g) {
    alignas(4096) int data[2] = {a + b + c + d + e, g};
    alignas(64) auto [x, y] = data;
    if (f < 6000000000L || reinterpret_cast<unsigned long>(data) % 4096 ||
        reinterpret_cast<unsigned long>(&x) % 64) return Row{};
    x += aligned_recursion(3, 1);
    return Row{7, x + data[1], y + (int)f};
}

int aligned_recursion(int depth, int seed) {
    alignas(32) alignas(256) int kept = seed;
    if (reinterpret_cast<unsigned long>(&kept) % 256) return -500;
    if (!depth) return kept;
    int tail = aligned_recursion(depth - 1, seed + 1);
    return kept + tail;
}

Batch128 original_batch = {7, {11, {6000000000L}}, 13};

Entry64 relabel_entry(Entry64 entry, int key) {
    if (reinterpret_cast<unsigned long>(&entry) % 64) return Entry64{};
    entry.key = key;
    return entry;
}

// The return buffer consumes the first GP register. The sixth integer
// and the scalars between records force three different padding gaps.
Batch128 revise_batch(int a, int b, int c, int d, int e, int f, Sample32 delta,
                      long stamp, Entry64 replacement, int version, Batch128 batch, int tail) {
    if (reinterpret_cast<unsigned long>(&delta) % 32 ||
        reinterpret_cast<unsigned long>(&replacement) % 64 ||
        reinterpret_cast<unsigned long>(&batch) % 128 ||
        reinterpret_cast<unsigned long>(&batch.entry) % 128) return Batch128{};
    if (a + b + c + d + e != 15 || f != 6 || stamp != 7000000000L ||
        version != 17 || tail != 19 || batch.origin != 7 || batch.entry.key != 11 ||
        batch.entry.sample.reading != 6000000000L || batch.revision != 13) return Batch128{};
    batch.entry = replacement;
    batch.entry.sample.reading += delta.reading;
    batch.revision = version + tail + f;
    return batch;
}

// A memory-class argument does not use up a GP or vector register.
Sample32 adjusted_sample(Entry64 entry, int key, double scale, Sample32 delta, long stamp, double bias) {
    if (reinterpret_cast<unsigned long>(&entry) % 64 || reinterpret_cast<unsigned long>(&delta) % 32 ||
        entry.key != key || stamp != 7000000000L || scale != 1.5 || bias != 0.5) return Sample32{};
    return Sample32{entry.sample.reading + delta.reading};
}

int stacked_entry(int a, int b, int c, int d, int e, int f, int g, Entry64 entry, int tail) {
    if (reinterpret_cast<unsigned long>(&entry) % 64 || entry.sample.reading != 6000000000L) return -1;
    return a + b + c + d + e + f + g + entry.key + tail;
}
