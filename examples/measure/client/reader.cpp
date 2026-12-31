#include <measure.h>
#include <stdio.h>

Reading sample(int id, ...) {
    std::va_list args;
    va_start(args, id);
    std::va_list saved;
    va_copy(saved, args);
    Reading first = read_samples(saved);
    va_end(saved);
    Reading second = read_samples(args);
    va_end(args);
    return first == second ? first : invalid;
}

int main() {
    static_assert(sizeof(Reading) == 8 && sizeof(Channel) == 1);
    if (weighted<2, 4, 8, 12>(4) != 42 || weighted<2, 4L, 8, 12>(4) != 46) return 13;
    if (visit_sample(40, 2) != 42) return 15;
    Measured measured(40);
    int (decltype(measured)::*read)() const = &decltype(measured)::read;
    if ((measured.*read)() != 42) return 19;
    SampleWindow window(40);
    if (window.value != 41 || window.end != 42) return 17;
    SharedWindow shared(40L);
    Lower &lo = shared;
    Upper &hi = shared;
    if (shared.low != 40 || shared.high != 42 || &lo.value != &hi.value) return 18;
    Monitor monitor{};
    monitor.limit = 40;
    int input = 2;
    int (*normalize)(int) = &Monitor::normalize;
    if (normalize(21) != 42 || monitor.normalize(&input) != 42) return 16;
    Meter meter{};
    meter.offset = 40;
    int (*convert)(int) = &Meter::convert;
    if (convert(21) != 42 || meter.convert(2L) != 42) return 14;
    Calibration<int> calibration;
    if (calibration.apply(40) != 42) return 12;
    int last = 0;
    {
        Interval<int> range(40, &last);
        if (range(82) != 42 || last) return 10;
    }
    if (last != 40) return 11;
    RunningSum<int>::value = 40;
    if (RunningSum<int>::append(2) != 42 || RunningSum<int>::value != 42) return 9;
    Raw<int> raw{41};
    if (reading_value(raw) != 41) return 20;
    Scaled<int> scaled{21, 2};
    if (adjusted(raw) != 41 || adjusted(scaled) != 42) return 8;
    Range<int> range{42};
    if (!range.allows(42L) || range.allows(43L)) return 7;
    Threshold threshold{41};
    int reading = 42;
    if (!threshold.above(reading) || !threshold.above(&reading)) return 4;
    reading = 41;
    if (threshold.above(reading) || threshold.above(&reading)) return 5;
    int *missing = nullptr;
    if (threshold.above(missing) || !threshold.above(42L)) return 6;
    short expected = 42;
    Reading value = sample(1, Channel::primary, 10.5f, expected);
    if (sample(2, Channel::backup, 10.5f, expected) != invalid) return 1;
    if (classify(42) != 2 || classify(invalid) != 0) return 2;
    if (value == valid && classify(value) == 1) puts("calibrated");
    else if (value == invalid && classify(value) == 0) puts("out of range");
    else return 3;
    return 0;
}
