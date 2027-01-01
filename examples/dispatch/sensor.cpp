#include "sensor.h"
#include <stdio.h>

class alignas(64) Sensor final : public Reading, public Calibration {
    int sample;
public:
    explicit Sensor(int initial) : sample(initial) {}
    int value() const override { return sample; }
    Sensor &adjust(int delta) override {
        sample += delta;
        return *this;
    }
};

Calibration *make_sensor(int initial) {
    return new Sensor(initial);
}

struct Preset final : SetPoint {
    int limit;
    constexpr Preset(int value) : limit(value) {}
    int target() const override { return limit; }
};
constexpr Preset factory(42);
static_assert(factory.limit == 42);
const SetPoint &factory_setting() { return factory; }

Setting::Setting() noexcept : value(factory_setting().target()) {}
Setting::Setting(const Setting &source) : value(source.value) {
    if (value < 0) throw CalibrationCode::off_target;
}

CalibrationResult::~CalibrationResult() noexcept(false) {
    if (sample != factory_setting().target()) throw CalibrationCode::off_target;
    ++calibration_report().passed;
}
CalibrationCheck::~CalibrationCheck() = default;

CalibrationReport::~CalibrationReport() {
    if (message) puts(message);
}
