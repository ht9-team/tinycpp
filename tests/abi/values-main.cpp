#include "values.h"
int main() {
    Pair p = {1,2};
    Large big = {3,4,5};
    if (sum(p, big, {6,7,8}, 9) != 47 || p.left != 1 || big.y != 4) return 1;
    int v = spill(1,2,3,4,5, {9,3}, 4, {7,8,9});
    if (v != 74) return 2;
    return sum(p, big, {6,7,8}, spill(1,2,3,4,5,p,6,big)) != 103;
}
