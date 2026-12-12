#pragma once

#include "tclac_protocol.h"

namespace esphome::tclac {

// The 45-byte diagnostic payloads do not share the climate status layout.
// As for StatusFrame, only construct this view after validating the reply.
class DiagnosticFrame {
 public:
    static constexpr uint8_t EXTRA = 0x09;
    static constexpr uint8_t ENERGY = 0x0A;
    static constexpr unsigned SIZE = 51;

    explicit DiagnosticFrame(const uint8_t *frame) : data_(frame) {}

    bool has_sample() const {
        return data_[3] == ENERGY && data_[5] == 0x04 && (data_[7] & 0x08);
    }

    // Packed decimal pairs, most significant first. This is the appliance's
    // report, NOT a total to accumulate: consecutive samples can overlap.
    double energy_sample() const {
        if (!has_sample()) return NAN;
        static constexpr uint8_t order[] = {11, 10, 9, 8, 21, 20};
        double value = 0;
        for (auto index : order) {
            const uint8_t high = data_[index] >> 4;
            const uint8_t low = data_[index] & 0x0F;
            if (high > 9 || low > 9) return NAN;
            value = value * 100 + high * 10 + low;
        }
        return value / 1000000.0;
    }

    float report_ticks() const {
        return has_sample() ? static_cast<float>(data_[22] | (data_[23] << 8)) : NAN;
    }

 private:
    const uint8_t *data_;
};

// Inspect only the five-byte header. Reject unknown combinations before
// reading the rest of the packet, even when the length alone looks valid.
inline unsigned reply_size(const uint8_t *header) {
    if (header[0] != 0xBB || header[1] != 0x01 || header[2] != 0) return 0;
    switch (header[3]) {
        case 0x03:
        case 0x04: return StatusFrame::wire_size(header[4]);
        case DiagnosticFrame::EXTRA:
        case DiagnosticFrame::ENERGY: return header[4] == 0x2D ? DiagnosticFrame::SIZE : 0;
        default: return 0;
    }
}

}  // namespace esphome::tclac
