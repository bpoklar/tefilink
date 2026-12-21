#pragma once
#include <stdint.h>

enum class Gesture { None, Call, End, Restart, Setup };
void controlsBegin();
Gesture controlsTick(bool idle);
bool bootResetRequested();
uint32_t nowMs();
void requireFreshPress();

// Keep timing independent of GPIO so bounce, chords and wraparound are testable.
class ButtonState {
    int raw = 0, stable = 0, seen = 0;
    uint32_t changed = 0, started = 0, chordAt = 0;
    bool consumed = false, waitForRelease = false;
public:
    void requireRelease() { waitForRelease = true; }

    Gesture update(int b, uint32_t now, bool idle) {
        if (b != raw) {
            raw = b;
            changed = now;
        }
        if (waitForRelease) {
            if (raw == 0 && now - changed >= 30) {
                stable = seen = 0;
                consumed = false;
                waitForRelease = false;
            }
            return Gesture::None;
        }
        if (now - changed >= 30 && stable != raw) {
            const int old = stable;
            stable = raw;
            if (!old && stable) {
                started = now;
                seen = stable;
                consumed = false;
            }
            seen |= stable;
            if (stable == 3) chordAt = now;
            if (!stable && !consumed) {
                if (seen == 1) return Gesture::Call;
                if (seen == 2) return Gesture::End;
            }
        }
        if (idle && !consumed && stable == 3 && now - chordAt >= 5000) {
            consumed = true;
            return Gesture::Setup;
        }
        if (idle && !consumed && stable == 2 && seen == 2 && now - started >= 8000) {
            consumed = true;
            return Gesture::Restart;
        }
        return Gesture::None;
    }
};
