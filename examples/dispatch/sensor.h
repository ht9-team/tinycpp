#pragma once

struct Reading {
    virtual int value() const = 0;
    virtual ~Reading() = default;
};

struct Calibration {
    virtual Calibration &adjust(int delta) = 0;
    virtual ~Calibration() = default;
};

Calibration *make_sensor(int initial);

// A borrowed reference to a constant, never owned by the client.
struct SetPoint {
    virtual int target() const = 0;
};
const SetPoint &factory_setting();

enum class CalibrationCode { ok, off_target = 17 };
struct Setting {
    int value;
    Setting() noexcept;
    Setting(const Setting &source);
};
struct SensorConfig {
    Setting target;
    SensorConfig() = default;
    SensorConfig(const SensorConfig &) = default;
};

struct CalibrationResult {
    int sample;
    ~CalibrationResult() noexcept(false);
};

// The library counts successful checks. The client commits the final
// message only after every sensor has been released.
struct CalibrationReport {
    int passed = 0;
    const char *message = nullptr;
    ~CalibrationReport();
};
inline CalibrationReport &calibration_report() {
    static CalibrationReport report;
    return report;
}

// Validate one snapshot when its scope ends. Only one object owns the check.
class CalibrationCheck {
    CalibrationResult result;
public:
    explicit CalibrationCheck(int sample) noexcept : result{sample} {}
    CalibrationCheck(const CalibrationCheck &) = delete;
    CalibrationCheck &operator=(const CalibrationCheck &) = delete;
    ~CalibrationCheck();
};
