#include <atcoder/twosat>
#include <cstdio>

// Bits 0..3 select the unit clauses x, !x, y, !y. Each of bits 4..7
// selects a binary clause excluding one assignment, with x in the low bit.
int solutions(int formula) {
    int mask = 0;
    for (int assignment = 0; assignment < 4; ++assignment) {
        int false_x = (assignment & 1) ? 2 : 1;
        int false_y = (assignment & 2) ? 8 : 4;
        int false_pair = 16 << assignment;
        if (!(formula & (false_x | false_y | false_pair))) mask |= 1 << assignment;
    }
    return mask;
}

int main() {
    int count = 0;
    for (int formula = 0; formula < 256; ++formula) {
        atcoder::two_sat solver(2);
        if (formula & 1) solver.add_clause(0, true, 0, true);
        if (formula & 2) solver.add_clause(0, false, 0, false);
        if (formula & 4) solver.add_clause(1, true, 1, true);
        if (formula & 8) solver.add_clause(1, false, 1, false);
        if (formula & 16) solver.add_clause(0, true, 1, true);
        if (formula & 32) solver.add_clause(0, false, 1, true);
        if (formula & 64) solver.add_clause(0, true, 1, false);
        if (formula & 128) solver.add_clause(0, false, 1, false);

        int expected = solutions(formula);
        if (solver.satisfiable() != (expected != 0)) {
            std::printf("wrong satisfiability for formula %d\n", formula);
            return 1;
        }
        if (!expected) continue;
        auto answer = solver.answer();
        if (answer.size() != 2) return 2;
        int assignment = (answer[0] ? 1 : 0) + (answer[1] ? 2 : 0);
        if (!(expected & (1 << assignment))) {
            std::printf("invalid assignment %d for formula %d\n", assignment, formula);
            return 3;
        }
        ++count;
    }
    std::printf("%d satisfiable, %d unsatisfiable\n", count, 256 - count);
    return 0;
}
