#include "totals.h"

int total(Batch *batch) {
    int result = 0;
    for (int i = 0; i < SAMPLES; ++i)
        result += batch->values[i];
    return result;
}

int length(const char *name) {
    int n = 0;
    while (name[n] != '\0')
        ++n;
    return n;
}
