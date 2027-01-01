#include <atcoder/dsu>
#include <cstdio>
#include <utility>
#include <vector>

using Groups = std::vector<std::vector<int>>;

// ACL does not promise an order for either the groups or their members.
// Check every member once and compare the partition with hand-written labels.
bool matches(const Groups &groups, const int *labels) {
    int owner[10] = {};
    int number = 0;
    for (const auto &group : groups) {
        if (group.empty()) return false;
        ++number;
        for (int member : group) {
            if (member < 0 || member >= 10 || owner[member]) return false;
            owner[member] = number;
        }
    }
    for (int i = 0; i < 10; ++i) {
        if (!owner[i]) return false;
        for (int j = 0; j < i; ++j)
            if ((owner[i] == owner[j]) != (labels[i] == labels[j])) return false;
    }
    return true;
}

int main() {
    atcoder::dsu empty(0);
    if (!empty.groups().empty()) return 1;

    atcoder::dsu sets(10);
    const int separate[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    if (!matches(sets.groups(), separate)) return 2;
    sets.merge(4, 2);
    sets.merge(2, 0);
    sets.merge(0, 5);
    sets.merge(6, 1);
    sets.merge(3, 6);
    sets.merge(8, 7);
    int root = sets.leader(4);
    if (sets.merge(5, 4) != root || sets.merge(2, 2) != root) return 3;

    const int partition[] = {0, 1, 0, 1, 0, 0, 1, 2, 2, 3};
    Groups original = sets.groups();
    if (!matches(original, partition)) return 4;
    Groups copy(original);
    Groups snapshot(std::move(copy));
    original[0][0] = -1;
    original.clear();
    if (!matches(snapshot, partition)) return 5;
    std::printf("%d groups, sizes", (int)snapshot.size());
    for (int i = 0; i < 10; ++i) std::printf(" %d", sets.size(i));
    std::printf("\n");

    sets.merge(5, 6);
    sets.merge(7, 9);
    sets.merge(1, 8);
    const int together[10] = {};
    Groups connected = sets.groups();
    if (!matches(connected, together) || !matches(snapshot, partition)) return 6;
    std::printf("%d group, size %d\n", (int)connected.size(), sets.size(9));
    return 0;
}
