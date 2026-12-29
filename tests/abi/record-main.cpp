#include "record.h"
int main() {
    if (sizeof(Cell) != 32 || alignof(Cell) != 8 || sizeof(int *) != 8) return 1;
    if (sizeof(root.data) != 12 || sizeof(numbers) != 16) return 2;
    if (root.next || root.value || numbers[2]) return 3;
    Cell cells[2];
    root.next = &cells[0];
    root.tag = -2;
    root.value = 21;
    cells[0].next = cells + 1;
    cells[1].next = 0;
    cells[1].data[2] = 19;
    if (advance(&root, 2)->data[2] != 19 || advance(&root, 3) != 0) return 4;
    if (inspect(root.tag, 1, 2, 3, -4, 5, &root) != 26) return 5;
    for (int i = 0; i < 4; ++i) numbers[i] = i + 1;
    int index = 1;
    numbers[index++] += 3;
    if (index != 2 || sum(numbers, 4) != 13) return 6;
    int *p = &numbers[3];
    if (p[-2] != 5 || distance(p, numbers) != -3) return 7;
    p -= 2;
    if (p != numbers + 1 || *p != 5) return 8;
    int **alias = &p;
    **alias = 10;
    if (numbers[1] != 10 || sizeof(*p++) != 4 || p != numbers + 1) return 9;
    return 0;
}
