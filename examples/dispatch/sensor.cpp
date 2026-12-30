#include "sensor.h"

class Sensor final : public Reading, public Calibration {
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
