#pragma once

#include <cstddef>
#include <cstdint>

// The bridge's front panel: the green test button (GPIO12) and the red LED (GPIO2). Pure logic without Arduino
// calls, so the host unit tests cover it (pio test -e native).
namespace panel {

/// What the bridge does. A short press on the test button moves on to the next mode; it is not stored, so the bridge
/// always starts in Normal and can't stay in a test mode at the cockpit by mistake.
enum class Mode : uint8_t {
    /// Talks to the Daum cockpit on the RS232 port.
    Normal,
    /// A built-in simulated cockpit instead (cadence, pulse, power following the target) - Bluetooth tests without
    /// the ergometer.
    Simulated,
    /// Sends 0x55 non-stop on the RS232 port (a square wave for the scope) and checks whether it comes back
    /// (a jumper between pins 2 and 3 of the DB9).
    SignalTest,
};

Mode nextMode(Mode mode);
const char* modeName(Mode mode);

/// A push button to ground, debounced. Reports a press once, when it is let go.
class Button {
public:
    /// A level has to stay this long before it counts.
    static constexpr uint32_t DebounceMs = 40;

    /// Feed the raw level (true = pressed) regularly. True once per press, on the debounced release.
    bool update(bool pressed, uint32_t nowMs);

private:
    bool stable_ = false;
    bool raw_ = false;
    uint32_t rawSinceMs_ = 0;
};

/// A shift button to ground (GPIO22 heavier, GPIO23 lighter): one step when pressed, and while held after
/// RepeatDelayMs another step every RepeatEveryMs.
class RepeatButton {
public:
    static constexpr uint32_t DebounceMs = 30;
    static constexpr uint32_t RepeatDelayMs = 500;
    static constexpr uint32_t RepeatEveryMs = 300;

    /// Feed the raw level (true = pressed) regularly. True for each step.
    bool update(bool pressed, uint32_t nowMs);

private:
    bool stable_ = false;
    bool raw_ = false;
    uint32_t rawSinceMs_ = 0;
    uint32_t nextRepeatMs_ = 0;
};

/// The loopback check of the signal test: sent 0x55 bytes that come back unchanged.
class EchoCheck {
public:
    static constexpr uint8_t TestByte = 0x55;
    /// The echo counts as good while the last good byte is at most this old ...
    static constexpr uint32_t GoodForMs = 500;
    /// ... and no wrong byte came in this long.
    static constexpr uint32_t CleanForMs = 1000;

    void received(const uint8_t* data, size_t length, uint32_t nowMs);
    bool ok(uint32_t nowMs) const;
    void reset();

    uint32_t goodBytes() const { return good_; }
    uint32_t badBytes() const { return bad_; }

private:
    uint32_t good_ = 0;
    uint32_t bad_ = 0;
    bool anyGood_ = false;
    bool anyBad_ = false;
    uint32_t lastGoodMs_ = 0;
    uint32_t lastBadMs_ = 0;
};

/// Whether the LED is lit now:
///   Normal      - steady on with the cockpit answering, a short flash every 2 s while it is missing
///   Simulated   - slow blink (0.5 s on, 0.5 s off)
///   SignalTest  - fast blink (4 per second) without an echo, steady on with a good echo
bool ledOn(Mode mode, bool cockpitConnected, bool echoOk, uint32_t nowMs);

} // namespace panel
