#ifndef TINYCPP_TOTALS_H
#define TINYCPP_TOTALS_H
#define SAMPLES 4

struct Batch {
    char category;
    int values[SAMPLES];
};

int total(Batch *batch);
int length(const char *name);
#endif
