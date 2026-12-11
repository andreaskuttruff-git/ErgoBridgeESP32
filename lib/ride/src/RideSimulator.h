#pragma once

#include <atomic>
#include <cstdint>

// Simulation mode (routes in MyWhoosh and similar apps): the app sends the gradient, the Daum cockpit only knows a
// power. Cadence x gear gives a virtual speed; gradient, mass, rolling and air resistance at that speed give the
// power the cockpit must brake with. Port of ErgoWattControl's RouteSession (Route/RouteSession.cs), which is ridden
// on the same bike: same gear table, same look-ahead and hysteresis.

namespace ride {

constexpr int MinGear = 1;
constexpr int MaxGear = 28;
constexpr int DefaultGear = 8;

/// Distance per crank revolution in gear 1..28: the MTB table of ErgoWattControl, 2.0-7.4 m in linear steps
/// (about 32:42 to 32:11 on 29"), low enough for steep climbs at a low cadence.
double metersPerRevolution(int gear);

/// Power in W to ride at `speedMps` on `grade` (fraction) with `massKg` (rider + bike), rolling resistance `crr`,
/// wind resistance coefficient `cw` (kg/m) and head wind `windMps`. Negative downhill.
double powerFor(double grade, double speedMps, double massKg, double crr, double cw, double windMps);

/// What the app sends (FTMS Set Indoor Bike Simulation).
struct Conditions {
    double grade = 0;
    double windMps = 0;
    double crr = 0.004;
    double cw = 0.51;
};

/// Turns the app's conditions and the cockpit's cadence into target powers. update() runs in one thread (the main
/// loop); mass and gear may be set from any thread.
class RideSimulator {
public:
    /// The cockpit needs about this long to settle on a new power, so a new target goes out at most this often,
    /// as the average of the samples since the last one.
    static constexpr uint32_t ResponseTimeMs = 2000;
    static constexpr int WattStep = 5;
    /// Standing still the power is prepared for setting off at this cadence.
    static constexpr double StandingRpm = 60;
    static constexpr double DefaultMassKg = 85;
    static constexpr double MinMassKg = 30;
    static constexpr double MaxMassKg = 250;

    /// Rider + bike, limited to [30, 250] kg.
    void setMassKg(double kg);
    double massKg() const { return massKg_.load(); }

    void setGear(int gear);
    void shift(int delta) { setGear(gear() + delta); }
    int gear() const { return gear_.load(); }

    /// Virtual speed at `rpm` in the current gear.
    double speedKmh(double rpm) const;

    /// A new simulation run starts: the next update() sends a target at once.
    void restart();

    /// One sample. Returns the target power to send to the cockpit, or -1 when it should stay as it is. After a
    /// shift the new gear counts at once: no waiting for the averaging window, no hysteresis.
    int update(const Conditions& conditions, double rpm, uint32_t nowMs, int minWatt, int maxWatt);

    /// The last target sent (0 before the first one).
    int targetWatt() const { return target_; }

private:
    std::atomic<double> massKg_{DefaultMassKg};
    std::atomic<int> gear_{DefaultGear};

    bool started_ = false;
    uint32_t lastSendMs_ = 0;
    double windowSum_ = 0;
    int windowCount_ = 0;
    int target_ = 0;
    int lastGear_ = 0;
};

} // namespace ride
