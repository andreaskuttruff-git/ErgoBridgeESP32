// ErgoBridge firmware entry point: the cockpit task (connect, poll, set power), Bluetooth LE (FTMS, Cycling Power,
// Heart Rate), the front panel (test button, LED) and a serial console.

#include <Arduino.h>
#include <Preferences.h>

#include <atomic>
#include <mutex>

#include "BleBridge.h"
#include "DaumBike.h"
#include "Panel.h"
#include "RideSimulator.h"
#include "RiderSettings.h"
#include "SimulatedCockpit.h"

namespace {

constexpr uint32_t ConsoleBaud = 115200;
constexpr int CockpitRxPin = 16;
constexpr int CockpitTxPin = 17;
constexpr uint32_t CockpitBaud = 9600;
constexpr uint32_t StatusEveryMs = 10000;
/// Test button to GND (internal pull-up). GPIO12 is a strapping pin (flash voltage): only ever pull it to GND.
constexpr int TestButtonPin = 12;
/// Shift buttons to GND (internal pull-ups) in a small box on a cable: red = heavier, blue = lighter. They change
/// the virtual gear of the simulation mode (routes); ERG ignores the gear.
constexpr int ShiftUpPin = 22;
constexpr int ShiftDownPin = 23;
/// Red panel LED to GND through 100 Ohm.
constexpr int LedPin = 2;
constexpr uint32_t SignalTestStatusEveryMs = 2000;

class ArduinoClock : public daum::Clock {
public:
    uint32_t nowMs() override { return millis(); }
    void sleepMs(uint32_t ms) override { delay(ms); }
};

/// The cockpit on a hardware UART (through a MAX3232 level shifter), 9600 8N1.
class UartCockpitPort : public daum::CockpitPort {
public:
    explicit UartCockpitPort(HardwareSerial& serial) : serial_(serial) {}

    void begin() { serial_.begin(CockpitBaud, SERIAL_8N1, CockpitRxPin, CockpitTxPin); }

    void discardInput() override {
        while (serial_.available() > 0)
            serial_.read();
    }

    void write(const uint8_t* data, size_t length) override {
        serial_.write(data, length);
        serial_.flush();
    }

    size_t read(uint8_t* buffer, size_t length, uint32_t timeoutMs) override {
        const uint32_t start = millis();
        while (serial_.available() == 0) {
            if (millis() - start >= timeoutMs)
                return 0;
            delay(1);
        }
        size_t n = 0;
        while (n < length && serial_.available() > 0)
            buffer[n++] = static_cast<uint8_t>(serial_.read());
        return n;
    }

private:
    HardwareSerial& serial_;
};

#ifdef ERGOBRIDGE_SIMULATED_COCKPIT
constexpr panel::Mode StartMode = panel::Mode::Simulated; // the board alone, without MAX3232 and cockpit
#else
constexpr panel::Mode StartMode = panel::Mode::Normal;
#endif
std::atomic<panel::Mode> mode{StartMode};

/// What DaumBike talks to, chosen by the mode: the UART, the simulated cockpit, or - in the signal test, which has the
/// UART for itself - nothing (no answers, so the bike reports the cockpit missing).
class ModePort : public daum::CockpitPort {
public:
    ModePort(UartCockpitPort& uart, daum::SimulatedCockpit& sim) : uart_(uart), sim_(sim) {}

    void discardInput() override {
        if (auto* p = current())
            p->discardInput();
    }
    void write(const uint8_t* data, size_t length) override {
        if (auto* p = current())
            p->write(data, length);
    }
    size_t read(uint8_t* buffer, size_t length, uint32_t timeoutMs) override {
        auto* p = current();
        return p ? p->read(buffer, length, timeoutMs) : 0;
    }

private:
    daum::CockpitPort* current() {
        switch (mode.load()) {
        case panel::Mode::Normal:
            return &uart_;
        case panel::Mode::Simulated:
            return &sim_;
        default:
            return nullptr;
        }
    }

    UartCockpitPort& uart_;
    daum::SimulatedCockpit& sim_;
};

ArduinoClock arduinoClock;
UartCockpitPort uartPort(Serial2);
daum::SimulatedCockpit simulatedCockpit;
ModePort cockpitPort(uartPort, simulatedCockpit);

void logLine(const char* line) {
    Serial.printf("[%7.1f] %s\n", millis() / 1000.0, line);
}

daum::DaumBike bike(cockpitPort, arduinoClock, logLine);

// ---- Weights for the simulation mode: rider + bike, kept in flash (NVS) across power cycles and firmware updates.
constexpr const char* SettingsNamespace = "ergobridge";
using ride::MaxBikeKg;
using ride::MaxRiderKg;
using ride::MinRiderKg;
const ride::RiderSettings DefaultSettings;
Preferences settings;
ride::RideSimulator rideSimulator;
std::atomic<float> riderKg{DefaultSettings.riderKg};
std::atomic<float> bikeKg{DefaultSettings.bikeKg};
std::atomic<int> startGear{DefaultSettings.startGear};
/// The rider's weight came from an app (User Data Service) and is not stored.
std::atomic<bool> riderKgFromApp{false};

/// Settings written over Bluetooth (ErgoBridgeSetup), stored by the main loop: NVS is not touched from the BLE task.
std::mutex pendingMutex;
bool settingsPending = false;
ride::RiderSettings pendingSettings;

ride::RiderSettings currentSettings() {
    ride::RiderSettings s;
    s.riderKg = riderKg.load();
    s.bikeKg = bikeKg.load();
    s.startGear = startGear.load();
    return s;
}

void applyWeights() {
    rideSimulator.setMassKg(riderKg.load() + bikeKg.load());
}

void onAppWeight(double kg) {
    if (kg < MinRiderKg || kg > MaxRiderKg)
        return;
    riderKg = static_cast<float>(kg);
    riderKgFromApp = true;
    applyWeights();
}

void onSettingsWritten(const ride::RiderSettings& s) {
    std::lock_guard<std::mutex> lock(pendingMutex);
    pendingSettings = s;
    settingsPending = true;
}

BleBridge ble(bike, rideSimulator, onAppWeight, onSettingsWritten);

/// Stores settings an app wrote; called from loop().
void applyPendingSettings() {
    ride::RiderSettings s;
    {
        std::lock_guard<std::mutex> lock(pendingMutex);
        if (!settingsPending)
            return;
        settingsPending = false;
        s = pendingSettings;
    }
    riderKg = s.riderKg;
    bikeKg = s.bikeKg;
    startGear = s.startGear;
    riderKgFromApp = false;
    settings.putFloat("riderKg", s.riderKg);
    settings.putFloat("bikeKg", s.bikeKg);
    settings.putInt("startGear", s.startGear);
    applyWeights();
    rideSimulator.setGear(s.startGear);
    ble.publishRiderWeight(s.riderKg);
    ble.publishSettings(s);
    Serial.printf("[%7.1f] settings from Bluetooth stored: rider %.1f kg, bike %.1f kg, start gear %d\n",
                  millis() / 1000.0, s.riderKg, s.bikeKg, s.startGear);
}
panel::Button testButton;
panel::RepeatButton shiftUpButton;
panel::RepeatButton shiftDownButton;
panel::EchoCheck echo;
std::atomic<bool> echoOk{false};

/// Signal test, one slice: keeps the UART's transmit buffer topped up with 0x55 (an unbroken square wave of
/// 4.8 kHz on pin 3) and checks what comes back on pin 2.
void signalTestStep() {
    static uint32_t lastReport = 0;
    uint8_t bytes[64];
    size_t n = 0;
    while (n < sizeof bytes && Serial2.available() > 0)
        bytes[n++] = static_cast<uint8_t>(Serial2.read());
    const uint32_t now = millis();
    echo.received(bytes, n, now);
    echoOk = echo.ok(now);

    size_t room = static_cast<size_t>(Serial2.availableForWrite());
    for (size_t i = 0; i < sizeof bytes; i++)
        bytes[i] = panel::EchoCheck::TestByte;
    while (room > 0) {
        const size_t chunk = room < sizeof bytes ? room : sizeof bytes;
        Serial2.write(bytes, chunk);
        room -= chunk;
    }

    if (now - lastReport >= SignalTestStatusEveryMs) {
        lastReport = now;
        Serial.printf("signal test: echo %s (%lu good, %lu wrong bytes so far)\n", echoOk ? "OK" : "missing",
                      static_cast<unsigned long>(echo.goodBytes()), static_cast<unsigned long>(echo.badBytes()));
    }
}

void cockpitTask(void*) {
    uint32_t bikeDueMs = 0;
    for (;;) {
        const bool signalTest = mode.load() == panel::Mode::SignalTest;
        if (static_cast<int32_t>(millis() - bikeDueMs) >= 0) {
            // In the signal test the bike gets no answers and reports the cockpit missing, like an unplugged one.
            const uint32_t wait = bike.step();
            bikeDueMs = millis() + (wait > 0 ? wait : 1);
        }
        if (signalTest) {
            signalTestStep();
            vTaskDelay(pdMS_TO_TICKS(10));
        } else {
            const int32_t wait = static_cast<int32_t>(bikeDueMs - millis());
            vTaskDelay(pdMS_TO_TICKS(wait > 0 ? wait : 1));
        }
    }
}

void setMode(panel::Mode next) {
    const panel::Mode previous = mode.exchange(next);
    if (previous == next)
        return;
    if (next == panel::Mode::SignalTest) {
        echo.reset();
        echoOk = false;
    }
    Serial.printf("[%7.1f] mode: %s\n", millis() / 1000.0, panel::modeName(next));
}

void shiftBy(int delta) {
    const int before = rideSimulator.gear();
    rideSimulator.shift(delta);
    if (rideSimulator.gear() != before)
        Serial.printf("[%7.1f] gear %d -> %d (button)\n", millis() / 1000.0, before, rideSimulator.gear());
}

/// Test button, shift buttons and LED; called from loop() every 20 ms.
void updatePanel() {
    const uint32_t now = millis();
    if (testButton.update(digitalRead(TestButtonPin) == LOW, now))
        setMode(panel::nextMode(mode.load()));
    if (shiftUpButton.update(digitalRead(ShiftUpPin) == LOW, now))
        shiftBy(+1);
    if (shiftDownButton.update(digitalRead(ShiftDownPin) == LOW, now))
        shiftBy(-1);
    const panel::Mode m = mode.load();
    const bool cockpit = m != panel::Mode::SignalTest && bike.snapshot().connected;
    digitalWrite(LedPin, panel::ledOn(m, cockpit, echoOk.load(), now) ? HIGH : LOW);
}

TaskHandle_t cockpitTaskHandle = nullptr;

void printSimulation() {
    ftms::SimulationParams p;
    const bool on = ble.simulation(p);
    Serial.printf("sim: %s, rider %.1f kg%s + bike %.1f kg, gear %d (start gear %d)", on ? "on" : "off",
                  riderKg.load(), riderKgFromApp.load() ? " (from the app)" : "", bikeKg.load(), rideSimulator.gear(),
                  startGear.load());
    if (on)
        Serial.printf(", grade %+.1f %%, wind %.1f m/s, crr %.4f, cw %.2f", p.grade * 100, p.windMps, p.crr, p.cw);
    Serial.println();
}

void printStatus() {
    Serial.printf("mode: %s\n", panel::modeName(mode.load()));
    // Free heap now and its low-water mark since start, plus the cockpit task's unused stack: a leak shows as a
    // steadily falling heap over hours.
    Serial.printf("memory: heap %lu free (min %lu), largest block %lu, cockpit stack %lu unused\n",
                  static_cast<unsigned long>(ESP.getFreeHeap()), static_cast<unsigned long>(ESP.getMinFreeHeap()),
                  static_cast<unsigned long>(ESP.getMaxAllocHeap()),
                  static_cast<unsigned long>(cockpitTaskHandle ? uxTaskGetStackHighWaterMark(cockpitTaskHandle) : 0));
    const uint16_t controller = ble.controller();
    if (controller == ftms::TrainerControl::NoConnection)
        Serial.printf("ble: %u connected, no app in control\n", ble.connectedCount());
    else
        Serial.printf("ble: %u connected, connection %u in control\n", ble.connectedCount(), controller);

    const daum::BikeSnapshot s = bike.snapshot();
    if (!s.connected) {
        Serial.printf("cockpit: not connected, target %d W\n", s.targetWatt);
    } else {
        Serial.printf("cockpit: %3u W (target %3d, max %d) %3u rpm %3u bpm  %5.1f km  %u s  program %u\n",
                      s.data.watt, s.targetWatt, s.maxWatt, s.data.rpm, s.data.pulse, s.data.distanceKm,
                      s.data.timeSeconds, s.data.program);
    }
    printSimulation();
}

/// Reads a number after the command letter; false when there is none.
bool numberAfter(const char* line, float& value) {
    char* end = nullptr;
    value = strtof(line + 1, &end);
    return end != line + 1;
}

void setWeight(const char* line, bool rider) {
    float kg = 0;
    const float min = rider ? MinRiderKg : 0;
    const float max = rider ? MaxRiderKg : MaxBikeKg;
    if (!numberAfter(line, kg) || kg < min || kg > max) {
        Serial.printf("%s weight: give %.0f-%.0f kg, e.g. \"%c %s\"\n", rider ? "rider" : "bike", min, max, line[0],
                      rider ? "130" : "12");
        return;
    }
    (rider ? riderKg : bikeKg) = kg;
    if (rider)
        riderKgFromApp = false;
    settings.putFloat(rider ? "riderKg" : "bikeKg", kg);
    applyWeights();
    if (rider)
        ble.publishRiderWeight(kg);
    ble.publishSettings(currentSettings());
    Serial.printf("%s weight %.1f kg stored, simulated mass %.1f kg\n", rider ? "rider" : "bike", kg,
                  rideSimulator.massKg());
}

/// Console commands (115200 baud): "w 150" sets 150 W, "s" prints the status, "t" = next mode (like the test button),
/// "m 130" / "b 12" store the rider's / bike's weight, "G 3" stores the start gear, "g 5" sets the gear, "+" / "-" shift.
void handleConsole() {
    static char line[32];
    static size_t length = 0;
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        if (c != '\n' && c != '\r') {
            if (length < sizeof line - 1)
                line[length++] = c;
            continue;
        }
        line[length] = '\0';
        length = 0;
        if (line[0] == 'w') {
            const int watt = atoi(line + 1);
            bike.setTargetWatt(watt);
            Serial.printf("target %d W\n", bike.targetWatt());
        } else if (line[0] == 's') {
            printStatus();
        } else if (line[0] == 't') {
            setMode(panel::nextMode(mode.load()));
        } else if (line[0] == 'm' || line[0] == 'b') {
            setWeight(line, line[0] == 'm');
        } else if (line[0] == 'G') {
            float gear = 0;
            if (numberAfter(line, gear) && gear >= ride::MinGear && gear <= ride::MaxGear) {
                startGear = static_cast<int>(gear);
                settings.putInt("startGear", startGear.load());
                rideSimulator.setGear(startGear.load());
                ble.publishSettings(currentSettings());
            }
            Serial.printf("start gear %d (stored), gear now %d\n", startGear.load(), rideSimulator.gear());
        } else if (line[0] == 'g') {
            float gear = 0;
            if (numberAfter(line, gear))
                rideSimulator.setGear(static_cast<int>(gear));
            Serial.printf("gear %d (%.2f m per crank revolution)\n", rideSimulator.gear(),
                          ride::metersPerRevolution(rideSimulator.gear()));
        } else if (line[0] == '+' || line[0] == '-') {
            rideSimulator.shift(line[0] == '+' ? 1 : -1);
            Serial.printf("gear %d\n", rideSimulator.gear());
        } else if (line[0] != '\0') {
            Serial.println("commands: w <watt> = set power, s = status, t = next mode, m <kg> = rider weight, "
                           "b <kg> = bike weight, G <1-28> = start gear, g <1-28> = gear, + / - = shift");
        }
    }
}

} // namespace

void setup() {
    Serial.begin(ConsoleBaud);
    delay(200);
    pinMode(TestButtonPin, INPUT_PULLUP);
    pinMode(ShiftUpPin, INPUT_PULLUP);
    pinMode(ShiftDownPin, INPUT_PULLUP);
    pinMode(LedPin, OUTPUT);
    digitalWrite(LedPin, LOW);
    simulatedCockpit.enableLive(arduinoClock);
    uartPort.begin();
    settings.begin(SettingsNamespace, false);
    riderKg = settings.getFloat("riderKg", DefaultSettings.riderKg);
    bikeKg = settings.getFloat("bikeKg", DefaultSettings.bikeKg);
    startGear = settings.getInt("startGear", DefaultSettings.startGear);
    if (!ride::validRiderSettings(currentSettings())) { // a damaged or foreign value: back to the defaults
        riderKg = DefaultSettings.riderKg;
        bikeKg = DefaultSettings.bikeKg;
        startGear = DefaultSettings.startGear;
    }
    applyWeights();
    rideSimulator.setGear(startGear.load());
    Serial.println("ErgoBridge - cockpit on UART2 (GPIO16 RX, GPIO17 TX), test button GPIO12, shift buttons GPIO22 (heavier) / GPIO23 (lighter), LED GPIO2");
    Serial.printf("mode: %s\n", panel::modeName(mode.load()));
    // Core 1: the cockpit; core 0 is left to the Bluetooth stack.
    xTaskCreatePinnedToCore(cockpitTask, "cockpit", 6144, nullptr, 2, &cockpitTaskHandle, 1);
    ble.begin();
    ble.publishRiderWeight(riderKg.load());
    ble.publishSettings(currentSettings());
    Serial.printf("simulation mode: rider %.1f kg + bike %.1f kg (set with \"m <kg>\" / \"b <kg>\"), gear %d\n",
                  riderKg.load(), bikeKg.load(), rideSimulator.gear());
}

void loop() {
    static uint32_t lastStatus = 0;
    handleConsole();
    applyPendingSettings();
    updatePanel();
    ble.update(millis());
    if (millis() - lastStatus >= StatusEveryMs) {
        lastStatus = millis();
        printStatus();
    }
    delay(20);
}
