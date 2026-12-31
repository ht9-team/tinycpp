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
    puts("calibrated to 42");
    return 0;
}
