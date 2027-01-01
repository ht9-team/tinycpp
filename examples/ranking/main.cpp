#include "votes.h"
#include <iostream>

int main() {
    std::vector<std::string> labels{"Pine", "Elm", "Ash", "Oak", "Fir"};
    std::vector<int> votes(labels.size(), 0);
    const int ballots[] = {0, 1, 2, 0, 3, 1, 3, 2, 0, 3};
    for (int id : ballots) ++votes[id];

    Order order = rank_votes(labels, votes);
    if (order.size() != labels.size()) return 1;
    int place = 1;
    for (std::size_t id : order)
        std::cout << place++ << ' ' << labels[id] << ' ' << votes[id] << '\n';
    return std::cout.fail() ? 2 : 0;
}
