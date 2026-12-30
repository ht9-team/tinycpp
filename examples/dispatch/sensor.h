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
