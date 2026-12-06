#include "RiderSettings.h"

#include <cmath>

#include "RideSimulator.h"

namespace ride {

namespace {

uint16_t tenths(float kg) {
    return static_cast<uint16_t>(std::lround(kg * 10));
}

} // namespace

bool validRiderSettings(const RiderSettings& s) {
    return s.riderKg >= MinRiderKg && s.riderKg <= MaxRiderKg && s.bikeKg >= MinBikeKg && s.bikeKg <= MaxBikeKg &&
           s.startGear >= MinGear && s.startGear <= MaxGear;
}

size_t encodeRiderSettings(const RiderSettings& s, uint8_t* out) {
    const uint16_t rider = tenths(s.riderKg);
    const uint16_t bike = tenths(s.bikeKg);
    out[0] = RiderSettingsVersion;
    out[1] = static_cast<uint8_t>(rider & 0xFF);
    out[2] = static_cast<uint8_t>(rider >> 8);
    out[3] = static_cast<uint8_t>(bike & 0xFF);
    out[4] = static_cast<uint8_t>(bike >> 8);
    out[5] = static_cast<uint8_t>(s.startGear);
    return RiderSettingsLength;
}

bool decodeRiderSettings(const uint8_t* data, size_t length, RiderSettings& out) {
    if (length != RiderSettingsLength || data[0] != RiderSettingsVersion)
        return false;
    RiderSettings s;
    s.riderKg = (data[1] | (data[2] << 8)) / 10.0f;
    s.bikeKg = (data[3] | (data[4] << 8)) / 10.0f;
    s.startGear = data[5];
    if (!validRiderSettings(s))
        return false;
    out = s;
    return true;
}

} // namespace ride
