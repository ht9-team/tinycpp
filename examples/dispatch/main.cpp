#include "sensor.h"
#include <stdio.h>

int main() {
    if (factory_setting().target() != 42) return 3;
    Calibration *control = make_sensor(40);
    if (!control) return 1;
    Reading *meter = dynamic_cast<Reading *>(control);
    bool ok = meter && meter->value() == 40 &&
              &control->adjust(2) == control && meter->value() == 42;
    delete control;
    if (!ok) return 2;
    // Only the library knows the complete type, including its alignment.
    Calibration *spare = make_sensor(42);
    void *top = dynamic_cast<void *>(spare);
    bool aligned = top && reinterpret_cast<unsigned long>(top) % 64 == 0;
    ::delete spare;
    if (!aligned) return 4;
    puts("calibrated to 42");
    return 0;
}
