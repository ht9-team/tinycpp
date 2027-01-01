#include <atcoder/scc>
#include <cstdio>
#include <vector>

using Groups = std::vector<std::vector<int>>;
struct Edge { int from, to; };

// Use transitive closure, independent of the library's depth-first search.
bool matches(const Groups &groups, const Edge *edges, int count) {
    bool reach[9][9] = {};
    for (int i = 0; i < 9; ++i) reach[i][i] = true;
    for (int i = 0; i < count; ++i) reach[edges[i].from][edges[i].to] = true;
    for (int k = 0; k < 9; ++k)
        for (int i = 0; i < 9; ++i)
            for (int j = 0; j < 9; ++j)
                if (reach[i][k] && reach[k][j]) reach[i][j] = true;

    int owner[9] = {};
    int number = 0;
    for (const auto &group : groups) {
        if (group.empty()) return false;
        ++number;
        for (int v : group) {
            if (v < 0 || v >= 9 || owner[v]) return false;
            owner[v] = number;
        }
    }
    for (int i = 0; i < 9; ++i) {
        if (!owner[i]) return false;
        for (int j = 0; j < 9; ++j) {
            if ((owner[i] == owner[j]) != (reach[i][j] && reach[j][i])) return false;
            if (reach[i][j] && owner[i] > owner[j]) return false;
        }
    }
    return true;
}

int main() {
    atcoder::scc_graph empty;
    if (!empty.scc().empty()) return 1;

    // Vertex 8 is isolated. The final edge closes a cycle through four SCCs
    // while the separate cycle on vertices 6 and 7 stays disconnected.
    const Edge edges[] = {{4, 1}, {1, 4}, {4, 1}, {1, 0}, {0, 0}, {0, 3},
                          {3, 2}, {2, 3}, {2, 5}, {6, 7}, {7, 6}, {7, 7}, {5, 4}};
    const int last = sizeof(edges) / sizeof(edges[0]) - 1;
    atcoder::scc_graph graph(9);
    Groups isolated = graph.scc();
    if (!matches(isolated, edges, 0)) return 2;
    for (int i = 0; i < last; ++i) graph.add_edge(edges[i].from, edges[i].to);
    Groups before = graph.scc();
    if (!matches(before, edges, last) || !matches(graph.scc(), edges, last)) return 3;
    graph.add_edge(edges[last].from, edges[last].to);
    Groups after = graph.scc();
    if (!matches(after, edges, last + 1) || !matches(before, edges, last)) return 4;
    std::printf("%d -> %d -> %d components\n", (int)isolated.size(), (int)before.size(), (int)after.size());
    return 0;
}
