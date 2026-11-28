// ErgoBridge firmware entry point: the cockpit task (connect, poll, set power), Bluetooth LE (FTMS, Cycling Power,
// Heart Rate), the front panel (test button, LED) and a serial console.

#include <Arduino.h>

#include <atomic>

#include "BleBridge.h"
#include "DaumBike.h"
#include "Panel.h"
#include "SimulatedCockpit.h"

namespace {

constexpr uint32_t ConsoleBaud = 115200;
constexpr int CockpitRxPin = 16;
constexpr int CockpitTxPin = 17;
constexpr uint32_t CockpitBaud = 9600;
constexpr uint32_t StatusEveryMs = 10000;
/// Test button to GND (internal pull-up). GPIO12 is a strapping pin (flash voltage): only ever pull it to GND.
constexpr int TestButtonPin = 12;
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
BleBridge ble(bike);
panel::Button testButton;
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

/// Test button and LED; called from loop() every 20 ms.
void updatePanel() {
    const uint32_t now = millis();
    if (testButton.update(digitalRead(TestButtonPin) == LOW, now))
        setMode(panel::nextMode(mode.load()));
    const panel::Mode m = mode.load();
    const bool cockpit = m != panel::Mode::SignalTest && bike.snapshot().connected;
    digitalWrite(LedPin, panel::ledOn(m, cockpit, echoOk.load(), now) ? HIGH : LOW);
}

TaskHandle_t cockpitTaskHandle = nullptr;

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
        return;
    }
    Serial.printf("cockpit: %3u W (target %3d, max %d) %3u rpm %3u bpm  %5.1f km  %u s  program %u\n", s.data.watt,
                  s.targetWatt, s.maxWatt, s.data.rpm, s.data.pulse, s.data.distanceKm, s.data.timeSeconds,
                  s.data.program);
}

/// Console commands (115200 baud): "w 150" sets 150 W, "s" prints the status, "t" = next mode (like the test button).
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
        } else if (line[0] != '\0') {
            Serial.println("commands: w <watt> = set power, s = status, t = next mode");
        }
    }
}

} // namespace

void setup() {
    Serial.begin(ConsoleBaud);
    delay(200);
    pinMode(TestButtonPin, INPUT_PULLUP);
    pinMode(LedPin, OUTPUT);
    digitalWrite(LedPin, LOW);
    simulatedCockpit.enableLive(arduinoClock);
    uartPort.begin();
    Serial.println("ErgoBridge - cockpit on UART2 (GPIO16 RX, GPIO17 TX), test button GPIO12, LED GPIO2");
    Serial.printf("mode: %s\n", panel::modeName(mode.load()));
    // Core 1: the cockpit; core 0 is left to the Bluetooth stack.
    xTaskCreatePinnedToCore(cockpitTask, "cockpit", 6144, nullptr, 2, &cockpitTaskHandle, 1);
    ble.begin();
}

void loop() {
    static uint32_t lastStatus = 0;
    handleConsole();
    updatePanel();
    ble.update(millis());
    if (millis() - lastStatus >= StatusEveryMs) {
        lastStatus = millis();
        printStatus();
    }
    delay(20);
}
