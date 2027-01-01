#pragma once
#include <cstddef>
#include <string>
#include <vector>

using Order = std::vector<std::size_t>;

Order rank_votes(const std::vector<std::string> &labels, const std::vector<int> &votes);
