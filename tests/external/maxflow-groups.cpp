#include <atcoder/maxflow>
#include <cstdio>

struct Arc { int from, to; long long cap; };
using Network = atcoder::mf_graph<long long>;

// Compute cut capacity from the original input, independently of residual edges.
long long capacity(const Arc *arcs, int count, int side) {
    long long total = 0;
    for (int i = 0; i < count; ++i) {
        const Arc &a = arcs[i];
        if ((side & (1 << a.from)) && !(side & (1 << a.to))) total += a.cap;
    }
    return total;
}

bool conserved(Network &graph, const Arc *arcs, int count, long long value) {
    auto edges = graph.edges();
    if ((int)edges.size() != count) return false;
    long long net[6] = {};
    for (int i = 0; i < count; ++i) {
        const auto &e = edges[i];
        if (e.from != arcs[i].from || e.to != arcs[i].to || e.cap != arcs[i].cap) return false;
        if (e.flow < 0 || e.flow > e.cap) return false;
        net[e.from] += e.flow;
        net[e.to] -= e.flow;
    }
    for (int v = 1; v < 5; ++v) if (net[v] != 0) return false;
    return net[0] == value && net[5] == -value;
}

int main() {
    // Include parallel, reverse, zero-capacity and self-loop edges.
    const Arc arcs[] = {
        {0, 1, 4000000009LL}, {0, 1, 2}, {0, 2, 3000000002LL},
        {1, 3, 3000000003LL}, {1, 4, 1000000001LL}, {2, 4, 3000000002LL},
        {3, 5, 5000000011LL}, {4, 5, 3000000005LL},
        {3, 1, 13}, {2, 2, 17}, {0, 5, 0}
    };
    const int count = sizeof(arcs) / sizeof(arcs[0]);
    Network graph(6);
    for (int i = 0; i < count; ++i)
        if (graph.add_edge(arcs[i].from, arcs[i].to, arcs[i].cap) != i) return 1;

    // Vertex 0 is always on the source side and vertex 5 never is.
    long long best = capacity(arcs, count, 1);
    for (int side = 3; side < 32; side += 2) {
        long long cost = capacity(arcs, count, side);
        if (cost < best) best = cost;
    }
    const long long limit = 4294967297LL;
    if (graph.flow(0, 5, 0) != 0 || !conserved(graph, arcs, count, 0)) return 2;
    long long first = graph.flow(0, 5, limit);
    if (first != limit || !conserved(graph, arcs, count, first)) return 3;
    long long total = first + graph.flow(0, 5);
    if (total != best || graph.flow(0, 5) != 0) return 4;
    if (!conserved(graph, arcs, count, total)) return 5;
    auto cut = graph.min_cut(0);
    if (cut.size() != 6 || !cut[0] || cut[5]) return 6;
    int side = 0;
    for (int v = 0; v < 6; ++v) if (cut[v]) side |= 1 << v;
    if (capacity(arcs, count, side) != best) return 7;
    std::printf("maximum flow %lld\n", total);
    return 0;
}
