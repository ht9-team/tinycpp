#include "sensor.h"

static bool check_reading(const Reading &meter, int expected, CalibrationCode status) {
    int sample = meter.value();
    if (sample != expected) return false;
    try {
        CalibrationCheck check(sample);
        static_assert(!noexcept(check.~CalibrationCheck()));
        return status == CalibrationCode::ok;
    } catch (CalibrationCode code) {
        return code == CalibrationCode::off_target && code == status;
    }
}

int main() {
    SensorConfig config;
    static_assert(noexcept(SensorConfig()) && !noexcept(SensorConfig(config)));
    SensorConfig saved(config);
    if (factory_setting().target() != 42 || saved.target.value != 42) return 3;
    config.target.value = -1;
    try { SensorConfig invalid(config); return 5; }
    catch (CalibrationCode code) { if (code != CalibrationCode::off_target) return 6; }
    Calibration *control = make_sensor(saved.target.value - 2);
    if (!control) return 1;
    Reading *meter = dynamic_cast<Reading *>(control);
    bool ok = meter && check_reading(*meter, 40, CalibrationCode::off_target) &&
              &control->adjust(2) == control && check_reading(*meter, 42, CalibrationCode::ok);
    delete control;
    if (!ok) return 2;
    // Only the library knows the complete type, including its alignment.
    Calibration *spare = make_sensor(42);
    void *top = dynamic_cast<void *>(spare);
    bool aligned = top && reinterpret_cast<unsigned long>(top) % 64 == 0;
    ::delete spare;
    if (!aligned) return 4;
    CalibrationReport &report = calibration_report();
    if (report.passed != 1) return 7;
    report.message = "calibrated to 42";
    return 0;
}
