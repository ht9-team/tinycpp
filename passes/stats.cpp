#include "tcpp.h"

static void count_function(PassStats *stats, const Function *) {
    ++stats->functions;
}

static void count_code(PassStats *stats, const FunctionCode *code) {
    stats->text_bytes += code->size;
}

const Pass stats_pass = {count_function, count_code, nullptr};
