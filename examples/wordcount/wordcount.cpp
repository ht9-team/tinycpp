#include "wordcount.h"

void write_counts(std::ostream &out, const WordCounts &counts) {
    for (const auto &entry : counts)
        out << entry.first << ' ' << entry.second << '\n';
}
