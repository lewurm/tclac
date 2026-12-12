#pragma once

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

// Byte offsets and bit masks of the TCL UART protocol, shared by the frame
// decoder (readData) and encoder (takeControl) in tclac_frame.cpp.

#define SET_TEMP_MASK   0b00001111

#define MODE_POS        7
// Bit 0b00100000 in the mode byte is the AC's DISPLAY state, not part of the
// mode — it must not be included in MODE_MASK, otherwise turning the display
// off makes every mode read as unrecognized and fall back to default (AUTO).
#define DISPLAY_BIT     0b00100000
#define MODE_MASK       0b00001111

#define MODE_AUTO       0b00000101
#define MODE_COOL       0b00000001
#define MODE_DRY        0b00000011
#define MODE_FAN_ONLY   0b00000010
#define MODE_HEAT       0b00000100

#define FAN_SPEED_POS   8
#define FAN_QUIET_POS   33

#define FAN_AUTO        0b10000000
#define FAN_QUIET       0x80
#define FAN_LOW         0b10010000
#define FAN_MIDDLE      0b11000000
#define FAN_MEDIUM      0b10100000
#define FAN_HIGH        0b11010000
#define FAN_FOCUS       0b10110000
#define FAN_DIFFUSE     0b10000000
#define FAN_SPEED_MASK  0b11110000

#define SWING_POS           10
#define SWING_OFF           0b00000000
#define SWING_HORIZONTAL    0b00100000
#define SWING_VERTICAL      0b01000000
#define SWING_BOTH          0b01100000
#define SWING_MODE_MASK     0b01100000

namespace esphome::tclac {

// Celsius setpoints use different fields in commands and status replies.
// Invalid or not-yet-received temperatures must never reach an integer cast.
inline float normalize_setpoint(float value, bool allow_half) {
    if (!(value >= 16.0f && value <= 31.0f)) return 24.0f;
    return allow_half ? std::round(value * 2.0f) * 0.5f : std::floor(value);
}

inline void encode_setpoint(uint8_t *command, float normalized) {
    const auto whole = static_cast<uint8_t>(normalized);
    command[9] = 31 - whole;
    // Byte 11 also carries horizontal swing (bit 3).
    command[11] = (command[11] & ~0x02) | (normalized > whole ? 0x02 : 0);
}

// Read-only view of a length- and checksum-validated status reply. Offsets
// count from 0xBB; even the 61-byte variant has data through byte 59.
class StatusFrame {
 public:
    explicit StatusFrame(const uint8_t *frame) : data_(frame) {}

    // Byte 4 counts only the payload, not the header or trailing XOR byte.
    static constexpr unsigned HEADER_SIZE = 5;
    static constexpr unsigned wire_size(uint8_t payload_size) {
        return payload_size == 0x37 || payload_size == 0x3B || payload_size == 0x3E
                   ? HEADER_SIZE + payload_size + 1
                   : 0;
    }

    float target_temperature(bool allow_half) const {
        const int whole = (data_[FAN_SPEED_POS] & SET_TEMP_MASK) + 16;
        const bool celsius = !(data_[10] & 0x80);
        const bool half = allow_half && celsius && whole < 31 && (data_[9] & 0x02);
        return whole + (half ? 0.5f : 0.0f);
    }

    float current_temperature() const {
        // TCL packs tenths of a degree into ten bits. The other six bits of
        // byte 18 are unrelated flags, not the low byte of a 16-bit value.
        const int raw = (data_[17] << 2) | ((data_[18] >> 2) & 3);
        return (raw - 200) / 10.0f;
    }

    float indoor_coil_temperature() const {
        // A half-count (0.2 °C) lives in byte 18 bit 5. Bit 4 is unconfirmed.
        const int raw = (data_[30] << 2) | ((data_[18] >> 4) & 2);
        return (raw - 200) / 10.0f;
    }
    uint8_t indoor_fan_speed() const { return data_[34]; }
    float outdoor_temperature() const { return data_[35] == 0 ? NAN : data_[35] - 20.0f; }
    float outdoor_coil_temperature() const {
        // Zero can mean -20 °C at the coil, but an empty outdoor block
        // should not turn into a constant -20 °C reading.
        if (data_[35] == 0 && data_[36] == 0 && data_[37] == 0)
            return NAN;
        return data_[36] - 20.0f;
    }
    float discharge_temperature() const { return data_[37] == 0 ? NAN : data_[37] - 20.0f; }
    uint8_t outdoor_fan_speed() const { return data_[38]; }
    float compressor_frequency() const { return data_[39] == 0 ? NAN : data_[39]; }
    bool compressor_running() const {
        // Retain the original activity indication, but don't lose a positive
        // frequency when the coarse current reading drops below one count.
        return data_[39] != 0 || data_[46] != 0;
    }
    const char *outdoor_unit_status() const {
        switch (data_[40] & 0x0F) {
            case 0x00: return "Idle";
            case 0x0A: return (data_[40] & 0x40) ? "Heating" : "Running";
            default:   return "Unknown";
        }
    }
    float supply_voltage() const { return data_[45] == 0 ? NAN : data_[45]; }
    uint8_t supply_current() const { return data_[46]; }

    // A reversal while heating with both fans stopped is worth capturing.
    // Do not infer defrost from the heat bit alone (also clear during startup).
    std::optional<bool> defrost_candidate() const {
        if ((data_[MODE_POS] & (0x10 | MODE_MASK)) != (0x10 | MODE_HEAT)) return false;
        if (data_[40] == 0 || data_[40] == 0xFF || data_[34] == 0xFF || data_[38] == 0xFF || data_[39] == 0xFF)
            return std::nullopt;
        return data_[40] == 0x8A && data_[39] != 0 && data_[38] == 0 && data_[34] == 0 &&
               !self_clean().value_or(false);
    }
    std::optional<bool> frost_protection() const { return flag_(32, 0x80); }
    std::optional<bool> filter_blocked() const { return flag_(50, 0x02); }
    std::optional<bool> filter_alarm_enabled() const { return flag_(50, 0x04); }
    std::optional<bool> self_clean() const { return flag_(50, 0x08); }
    std::optional<bool> soft_wind() const { return flag_(50, 0x20); }
    const char *generator_mode() const {
        static constexpr const char *levels[] = {"Off", "L1", "L2", "L3"};
        return data_[47] == 0xFF ? "Unknown" : levels[data_[47] & 3];
    }

    // Range and fixed position are separate fields. Read the one selected
    // by the swing bits; never use feedback to overwrite saved commands.
    const char *vertical_louver_status() const {
        static constexpr const char *positions[] = {"Unknown", "Max up", "Up", "Center", "Down", "Max down"};
        static constexpr const char *ranges[] = {"Unknown", "Full swing", "Upper swing", "Lower swing"};
        return (data_[SWING_POS] & SWING_VERTICAL) ? lookup_(ranges, data_[51] >> 3) : lookup_(positions, data_[51]);
    }
    const char *horizontal_louver_status() const {
        static constexpr const char *positions[] = {"Unknown", "Max left", "Left", "Center", "Right", "Max right"};
        static constexpr const char *ranges[] = {"Unknown", "Full swing", "Left swing", "Center swing", "Right swing"};
        return (data_[SWING_POS] & SWING_HORIZONTAL) ? lookup_(ranges, data_[52] >> 3) : lookup_(positions, data_[52]);
    }

    static constexpr unsigned ERROR_FLAGS_SIZE = 4;
    const uint8_t *error_flags() const { return data_ + 41; }

    // Numeric reports from the stock WL6U module, not service-manual labels.
    // See kralonur's ac_report.h (its payload offsets start at frame byte 5).
    std::string error_codes() const {
        std::string codes;
        auto add = [&codes](unsigned code) {
            if (!codes.empty()) codes += ',';
            codes += std::to_string(code);
        };
        // Both the indoor and outdoor blocks can signal code 1.
        if ((data_[16] & 0x08) || (data_[41] & 1)) add(1);
        for (unsigned bit = 1; bit < 24; ++bit)
            if (data_[41 + bit / 8] & (1U << (bit % 8))) add(bit + 1);
        if (data_[44] & 0x10) add(25);
        if (data_[44] & 0x40) add(26);
        // Bit 7 disables the entire group, including code 64 in byte 59.
        for (unsigned bit = 0; bit < 25; ++bit) {
            const uint8_t group = data_[56 + bit / 7];
            if (!(group & 0x80) && (group & (1U << (bit % 7)))) add(27 + bit);
        }
        if (data_[16] & 0x40) add(52);
        if (data_[16] & 0x80) add(53);
        if (data_[16] & 0x10) add(54);
        if (data_[16] & 0x20) add(55);
        if (data_[16] & 0x01) add(56);
        if (data_[16] & 0x02) add(57);
        if ((data_[59] & 0x90) == 0x10) add(64);
        if (data_[44] & 0x80) add(78);
        if (data_[4] == 0x3E) {  // Only 68-byte replies have these two payload bytes.
            if (data_[66] & 0x40) add(79);
            if (data_[65] & 0x40) add(80);
        }
        return codes.empty() ? "None" : codes;
    }

 private:
    std::optional<bool> flag_(unsigned index, uint8_t mask) const {
        if (data_[index] == 0xFF) return std::nullopt;  // Unsupported on some variants.
        return (data_[index] & mask) != 0;
    }

    template<unsigned N> static const char *lookup_(const char *const (&options)[N], uint8_t field) {
        const unsigned code = field & 7;
        return code < N ? options[code] : "Unknown";
    }

    const uint8_t *data_;
};

}  // namespace esphome::tclac
