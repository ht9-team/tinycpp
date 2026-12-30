// The runner's G++ rejects chained conditional bit-field updates.
// Clang accepts the syntax but cannot emit conditional bit-field stores.
struct Layout { unsigned a : 3, b : 9, c : 4; };
int evaluations;
bool choose() { ++evaluations; return true; }
int main() {
    unsigned ordinary = 4100;
    Layout row{0, 121, 11};
    (++(choose() ? row.c : ordinary)) += 1;
    if (evaluations != 1 || row.c != 13 || ordinary != 4100) return 1;
    unsigned input = 10;
    ((choose() ? row.a : row.b) = input) += 3;
    if (evaluations != 2 || row.a != 5 || row.b != 121 || row.c != 13) return 2;
    return 0;
}
