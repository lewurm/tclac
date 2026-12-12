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

// One explicit request piggybacks on the next normal poll. No independent
// polling loop, no retries and, importantly, no acknowledgement/reset command.
class DiagnosticProbe {
 public:
    static constexpr uint8_t ENERGY_QUERY[] = {0xBB, 0, 1, 0x0A, 3, 5, 0, 0, 0xB6};
    static constexpr uint8_t EXTRA_QUERY[] = {0xBB, 0, 1, 0x09, 2, 5, 0, 0xB4};

    void request() {
        if (stage_ == IDLE) stage_ = QUEUED;
    }
    void cancel() { stage_ = IDLE; }
    bool active() const { return stage_ != IDLE && stage_ != QUEUED; }
    void poll_sent(uint32_t now) {
        stage_ = stage_ == QUEUED ? WAIT_STATUS : IDLE;
        since_ = now;
    }
    void received(uint8_t command, bool want_extra, uint32_t now) {
        if (!active()) return;
        if (now - since_ >= TIMEOUT_MS) {
            cancel();
        } else if (stage_ == WAIT_STATUS && command == 0x04) {
            stage_ = DELAY_ENERGY;
        } else if (stage_ == WAIT_ENERGY && command == DiagnosticFrame::ENERGY && want_extra) {
            stage_ = DELAY_EXTRA;
        } else {
            cancel();
        }
        since_ = now;
    }
    // Called only while the UART has no pending input. Unsigned subtraction
    // handles millis() rolling over in the middle of an exchange.
    uint8_t due(uint32_t now) {
        const uint32_t age = now - since_;
        if (age >= TIMEOUT_MS) {
            cancel();
        } else if (stage_ == DELAY_ENERGY && age >= 180) {
            stage_ = WAIT_ENERGY;
            since_ = now;
            return DiagnosticFrame::ENERGY;
        } else if (stage_ == DELAY_EXTRA && age >= 190) {
            cancel();
            return DiagnosticFrame::EXTRA;
        }
        return 0;
    }

 private:
    static constexpr uint32_t TIMEOUT_MS = 1000;
    enum Stage : uint8_t { IDLE, QUEUED, WAIT_STATUS, DELAY_ENERGY, WAIT_ENERGY, DELAY_EXTRA };
    Stage stage_{IDLE};
    uint32_t since_{0};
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
