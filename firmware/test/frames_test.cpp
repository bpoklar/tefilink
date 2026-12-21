// Build on a laptop with a C++17 compiler. No ESP headers, board, or Wi-Fi required.
#include "frames.h"
#include <cassert>
#include <string>

int main() {
    FrameAssembler frames;
    using Result = FrameAssembler::Result;
    assert(frames.append(1, false, 4, 0, 2, "ab") == Result::More);
    assert(frames.append(1, false, 4, 2, 2, "cd") == Result::More);
    assert(frames.append(0, true, 2, 0, 2, "ef") == Result::Complete);
    assert(frames.message.opcode == 1 && frames.message.len == 6);
    assert(std::memcmp(frames.message.data, "abcdef", 6) == 0);
    assert(frames.append(0, true, 1, 0, 1, "x") == Result::Invalid);

    frames.reset();
    std::string audio(640, 's');
    assert(frames.append(2, true, 640, 0, 640, audio.data()) == Result::Complete);
    assert(frames.message.opcode == 2 && frames.message.len == 640);
    assert(frames.append(2, true, 2049, 0, 1, "x") == Result::Invalid);
    frames.reset();
    assert(frames.append(2, false, 640, 0, 640, audio.data()) == Result::More);
    assert(frames.append(0, true, 1500, 0, 2, "ab") == Result::Invalid);
    frames.reset();
    assert(frames.append(1, true, 8, 2, 1, "x") == Result::Invalid);
    frames.reset();
    assert(frames.append(1, true, 1, 0, -1, nullptr) == Result::Invalid);
    frames.reset();
    assert(frames.append(1, true, 0, 0, 0, nullptr) == Result::Complete);

    CaptureGate capture;
    for (int call = 0; call < 2; ++call) {
        assert(!capture.allow(false, true));
        for (unsigned i = 0; i < DMA_BLOCKS + 1; ++i) {
            assert(!capture.allow(true, false)); // Failed reads cannot consume the guard.
            assert(!capture.allow(true, true));
        }
        assert(capture.allow(true, true));
        capture.reset();
        assert(!capture.allow(true, true));
    }
}
