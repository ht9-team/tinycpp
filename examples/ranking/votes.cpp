#include "votes.h"
#include <algorithm>

Order rank_votes(const std::vector<std::string> &labels, const std::vector<int> &votes) {
    Order order;
    if (labels.size() != votes.size()) return order;

    // Sort indices so each ballot still refers to the same candidate.
    order.resize(labels.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&votes, &labels](std::size_t a, std::size_t b) {
        if (votes[a] != votes[b]) return votes[a] > votes[b];
        return labels[a] < labels[b];
    });
    return order;
}
