#pragma once
#include <iostream>
#include <map>
#include <string>

using WordCounts = std::map<std::string, int>;

void write_counts(std::ostream &out, const WordCounts &counts);
