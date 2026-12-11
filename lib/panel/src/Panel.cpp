#include "Panel.h"

namespace panel {

Mode nextMode(Mode mode) {
    switch (mode) {
    case Mode::Normal:
        return Mode::Simulated;
    case Mode::Simulated:
        return Mode::SignalTest;
    default:
        return Mode::Normal;
    }
}

const char* modeName(Mode mode) {
    switch (mode) {
    case Mode::Normal:
        return "normal (cockpit)";
    case Mode::Simulated:
        return "test 1: simulated cockpit";
    default:
        return "test 2: signal test (0x55, loopback 2-3)";
    }
}

bool Button::update(bool pressed, uint32_t nowMs) {
    if (pressed != raw_) {
        raw_ = pressed;
        rawSinceMs_ = nowMs;
    }
    if (raw_ == stable_ || nowMs - rawSinceMs_ < DebounceMs)
        return false;
    stable_ = raw_;
    return !stable_; // released
}

bool RepeatButton::update(bool pressed, uint32_t nowMs) {
    if (pressed != raw_) {
        raw_ = pressed;
        rawSinceMs_ = nowMs;
    }
    if (raw_ != stable_ && nowMs - rawSinceMs_ >= DebounceMs) {
        stable_ = raw_;
        if (stable_) {
            nextRepeatMs_ = nowMs + RepeatDelayMs;
            return true; // pressed
        }
        return false;
    }
    if (stable_ && static_cast<int32_t>(nowMs - nextRepeatMs_) >= 0) {
        nextRepeatMs_ += RepeatEveryMs;
        return true; // held
    }
    return false;
}

void EchoCheck::received(const uint8_t* data, size_t length, uint32_t nowMs) {
    for (size_t i = 0; i < length; i++) {
        if (data[i] == TestByte) {
            good_++;
            anyGood_ = true;
            lastGoodMs_ = nowMs;
        } else {
            bad_++;
            anyBad_ = true;
            lastBadMs_ = nowMs;
        }
    }
}

bool EchoCheck::ok(uint32_t nowMs) const {
    if (!anyGood_ || nowMs - lastGoodMs_ > GoodForMs)
        return false;
    return !anyBad_ || nowMs - lastBadMs_ >= CleanForMs;
}

void EchoCheck::reset() { *this = EchoCheck(); }

bool ledOn(Mode mode, bool cockpitConnected, bool echoOk, uint32_t nowMs) {
    switch (mode) {
    case Mode::Normal:
        return cockpitConnected || nowMs % 2000 < 100;
    case Mode::Simulated:
        return nowMs % 1000 < 500;
    default:
        return echoOk || nowMs % 250 < 125;
    }
}

} // namespace panel
