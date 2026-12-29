struct Row { char name[4]; int value; };
static const Row rows[] = {{"a", 11}, {"b", 4}, {"c", 31},};
int twice(int n, int factor) { return n * factor; }
int main() {
    int n[] = {twice(1,2), 3};
    if (sizeof(n) != 8 || n[0] != 2 || sizeof(rows) != 24) return 1;
    int i = 0, sum = 0;
    do {
        ++i;
        if (i == 2) continue;
        sum += rows[i-1].value;
    } while (i < 3);
    do { ++i; } while (false);
    return sum != 42 || i != 4;
}
