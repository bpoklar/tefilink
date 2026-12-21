#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

// An ESP event may be one chunk of one WebSocket frame. A message may itself
// span several frames, with continuation opcode 0 and FIN only on the last.
struct Frame {
    uint8_t opcode;
    size_t len;
    uint8_t data[2048];
};

struct FrameAssembler {
    enum class Result { More, Complete, Invalid };
    Frame message{};
    size_t offset = 0;
    bool continuing = false;

    void reset() {
        message.len = 0;
        offset = 0;
        continuing = false;
    }

    Result append(uint8_t opcode, bool fin, int total, int start, int size, const char* data) {
        if (total < 0 || start < 0 || size < 0 || start > total || size > total - start ||
            (size && !data) || static_cast<size_t>(start) != offset) {
            return Result::Invalid;
        }
        if (start == 0) {
            if (continuing) {
                if (opcode != 0) return Result::Invalid;
            } else {
                if (opcode != 1 && opcode != 2) return Result::Invalid;
                message.opcode = opcode;
                message.len = 0;
            }
            if (static_cast<size_t>(total) > sizeof(message.data) - message.len) {
                return Result::Invalid;
            }
        }
        if (static_cast<size_t>(size) > sizeof(message.data) - message.len) {
            return Result::Invalid;
        }
        if (size) std::memcpy(message.data + message.len, data, size);
        message.len += size;
        offset += size;
        if (offset != static_cast<size_t>(total)) return Result::More;
        offset = 0;
        continuing = !fin;
        return fin ? Result::Complete : Result::More;
    }
};

// One audio block equals one DMA descriptor. Discard a full ring and one
// in-flight block after each call boundary before releasing captured audio.
constexpr unsigned DMA_BLOCKS = 4;
class CaptureGate {
    unsigned remaining = DMA_BLOCKS + 1;
public:
    void reset() { remaining = DMA_BLOCKS + 1; }
    bool allow(bool active, bool complete) {
        if (!active) reset();
        if (!active || !complete) return false;
        if (remaining == 0) return true;
        --remaining;
        return false;
    }
};
