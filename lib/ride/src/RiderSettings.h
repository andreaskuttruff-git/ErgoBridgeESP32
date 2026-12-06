#pragma once

#include <cstddef>
#include <cstdint>

namespace ride {

/// What the simulation mode needs to know about the rider, kept in flash. Set on the serial console or over
/// Bluetooth (ErgoBridge settings characteristic, written by ErgoBridgeSetup).
struct RiderSettings {
    float riderKg = 75;
    float bikeKg = 10;
    /// Gear after power-on, 1..28.
    int startGear = 8;
};

constexpr float MinRiderKg = 20;
constexpr float MaxRiderKg = 220;
constexpr float MinBikeKg = 0;
constexpr float MaxBikeKg = 30;

/// Bluetooth layout, 6 bytes: layout version (1), rider weight in 0.1 kg (uint16), bike weight in 0.1 kg (uint16),
/// start gear (uint8). Little-endian.
constexpr size_t RiderSettingsLength = 6;
constexpr uint8_t RiderSettingsVersion = 1;

size_t encodeRiderSettings(const RiderSettings& settings, uint8_t* out);

/// False (and `out` untouched) for a wrong length or version, or a value out of range.
bool decodeRiderSettings(const uint8_t* data, size_t length, RiderSettings& out);

bool validRiderSettings(const RiderSettings& settings);

} // namespace ride
