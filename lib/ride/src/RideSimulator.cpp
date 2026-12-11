#include "RideSimulator.h"

#include <cmath>

namespace ride {

namespace {

constexpr double Gravity = 9.81;

int roundToStep(double watt, int step) {
    return static_cast<int>(std::lround(watt / step)) * step;
}

} // namespace

double metersPerRevolution(int gear) {
    constexpr double Lowest = 2.0;
    constexpr double Highest = 7.4;
    if (gear < MinGear) gear = MinGear;
    if (gear > MaxGear) gear = MaxGear;
    return Lowest + (gear - MinGear) * (Highest - Lowest) / (MaxGear - MinGear);
}

double powerFor(double grade, double speedMps, double massKg, double crr, double cw, double windMps) {
    const double angle = std::atan(grade);
    const double air = speedMps + windMps;
    const double force = massKg * Gravity * (std::sin(angle) + crr * std::cos(angle)) + cw * air * std::fabs(air);
    return force * speedMps;
}

void RideSimulator::setMassKg(double kg) {
    if (!(kg >= MinMassKg)) kg = MinMassKg; // also NaN
    if (kg > MaxMassKg) kg = MaxMassKg;
    massKg_.store(kg);
}

void RideSimulator::setGear(int gear) {
    if (gear < MinGear) gear = MinGear;
    if (gear > MaxGear) gear = MaxGear;
    gear_.store(gear);
}

double RideSimulator::speedKmh(double rpm) const {
    return rpm / 60.0 * metersPerRevolution(gear()) * 3.6;
}

void RideSimulator::restart() {
    started_ = false;
    lastGear_ = 0;
    windowSum_ = 0;
    windowCount_ = 0;
}

int RideSimulator::update(const Conditions& c, double rpm, uint32_t nowMs, int minWatt, int maxWatt) {
    const int gearNow = gear();
    const bool shifted = started_ && gearNow != lastGear_;
    lastGear_ = gearNow;
    if (shifted) { // the samples of the old gear no longer count
        windowSum_ = 0;
        windowCount_ = 0;
    }
    const double cadence = rpm > 0 ? rpm : StandingRpm;
    const double v = cadence / 60.0 * metersPerRevolution(gearNow);
    windowSum_ += powerFor(c.grade, v, massKg(), c.crr, c.cw, c.windMps);
    windowCount_++;

    if (started_ && !shifted && nowMs - lastSendMs_ < ResponseTimeMs)
        return -1;
    const double average = windowSum_ / windowCount_;
    windowSum_ = 0;
    windowCount_ = 0;
    lastSendMs_ = nowMs;

    double clamped = average;
    if (clamped < minWatt) clamped = minWatt;
    if (clamped > maxWatt) clamped = maxWatt;
    // Hysteresis: small changes add up until they make a full cockpit step, without flickering at a boundary.
    if (started_ && !shifted && std::fabs(clamped - target_) < WattStep)
        return -1;
    started_ = true;
    int watt = roundToStep(clamped, WattStep);
    if (watt < minWatt) watt = minWatt;
    if (watt > maxWatt) watt = maxWatt;
    target_ = watt;
    return watt;
}

} // namespace ride
