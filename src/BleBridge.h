#pragma once

#include <cstdint>
#include <functional>

#include "DaumBike.h"
#include "FtmsCodec.h"
#include "RideSimulator.h"
#include "RiderSettings.h"
#include "TrainerControl.h"

class NimBLEServer;
class NimBLECharacteristic;

/// Offers the bike over Bluetooth LE: Fitness Machine (FTMS, ERG mode = target power, simulation mode = gradient),
/// Cycling Power, Heart Rate, Device Information, User Data (the rider's weight), plus a small ErgoBridge status
/// service (is the cockpit connected, which type).
class BleBridge {
public:
    static constexpr const char* DeviceName = "ErgoBridge";
    static constexpr const char* FirmwareVersion = "0.3.1";
    /// Live values go out this often (FTMS recommends 1 Hz).
    static constexpr uint32_t NotifyEveryMs = 1000;

    /// Called (from the BLE task) when an app writes the rider's weight to the User Data Service.
    using WeightWritten = std::function<void(double kg)>;
    /// Called (from the BLE task) when valid settings were written to the ErgoBridge settings characteristic.
    using SettingsWritten = std::function<void(const ride::RiderSettings&)>;

    BleBridge(daum::DaumBike& bike, ride::RideSimulator& simulator, WeightWritten weightWritten,
              SettingsWritten settingsWritten);

    void begin();
    /// Call from the main loop: sends live values, applies the disconnect fallback, refreshes ranges and status.
    void update(uint32_t nowMs);

    uint8_t connectedCount() const;
    uint16_t controller() const { return control_.controller(); }
    /// True while an app rides in simulation mode; `params` then gets its latest conditions.
    bool simulation(ftms::SimulationParams& params) const { return control_.simulation(params); }
    /// Shows the rider's weight in the User Data Service.
    void publishRiderWeight(double kg);
    /// Shows the stored settings in the ErgoBridge settings characteristic.
    void publishSettings(const ride::RiderSettings& settings);

    // Called from the NimBLE callbacks.
    void onConnect(uint16_t conn);
    void onDisconnect(uint16_t conn, int reason);
    void onControlPointWrite(uint16_t conn, const uint8_t* data, size_t length);
    void onWeightWrite(const uint8_t* data, size_t length);
    void onSettingsWrite(const uint8_t* data, size_t length);

private:
    void sendLiveValues(const daum::BikeSnapshot& s, uint32_t nowMs);
    void refreshPowerRange(const daum::BikeSnapshot& s);
    void refreshStatus(const daum::BikeSnapshot& s);
    void runSimulation(const daum::BikeSnapshot& s, uint32_t nowMs);

    daum::DaumBike& bike_;
    ride::RideSimulator& simulator_;
    WeightWritten weightWritten_;
    SettingsWritten settingsWritten_;
    ftms::TrainerControl control_;
    ftms::CrankRevolutions crank_;

    NimBLEServer* server_ = nullptr;
    NimBLECharacteristic* indoorBikeData_ = nullptr;
    NimBLECharacteristic* powerRange_ = nullptr;
    NimBLECharacteristic* controlPoint_ = nullptr;
    NimBLECharacteristic* machineStatus_ = nullptr;
    NimBLECharacteristic* powerMeasurement_ = nullptr;
    NimBLECharacteristic* heartRate_ = nullptr;
    NimBLECharacteristic* bridgeStatus_ = nullptr;
    NimBLECharacteristic* weight_ = nullptr;
    NimBLECharacteristic* settings_ = nullptr;

    /// Simulation mode was on at the last update.
    bool simulating_ = false;

    uint32_t lastNotifyMs_ = 0;
    bool notifiedBefore_ = false;
    int publishedTargetLimit_ = -1;
    uint8_t publishedStatus_[9] = {};
    bool statusPublished_ = false;
};
