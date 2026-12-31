#include <measure.h>
#include "calibration.h"

Origin::Origin(int n, int bias) : value(n + bias) {}
Origin::Origin(long n) : value(int(n) + 1) {}

int Measured::read() const {
    int decltype(sample_origin())::*field = &decltype(sample_origin())::value;
    return this->*field;
}

Reading read_samples(std::va_list args) {
    Channel channel = va_arg(args, Channel);
    double input = va_arg(args, double);
    int expected = va_arg(args, int);
    return channel == Channel::primary && input * scale == expected ? valid : invalid;
}

int classify(Reading value) { return value == valid ? 1 : 0; }
int classify(int value) { return value > 0 ? 2 : 0; }
