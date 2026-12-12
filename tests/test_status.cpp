// Standalone protocol checks: no ESPHome runtime or serial hardware required.
#include "../components/tclac/tclac_protocol.h"

#include <cassert>
#include <cstring>

using esphome::tclac::StatusFrame;

static void test_setpoints() {
    using esphome::tclac::normalize_setpoint;
    using esphome::tclac::encode_setpoint;
    uint8_t command[38]{};
    uint8_t frame[61]{};
    const StatusFrame status(frame);
    command[11] = 0x08;  // Horizontal swing stays on across changes.
    for (int twice = 32; twice <= 62; ++twice) {
        const float target = twice * 0.5f;
        encode_setpoint(command, normalize_setpoint(target, true));
        assert(command[9] == 31 - twice / 2);
        assert(command[11] == (twice % 2 ? 0x0A : 0x08));
        frame[8] = 0xD0 | (twice / 2 - 16);
        frame[9] = 0x04 | (twice % 2 ? 0x02 : 0);
        assert(status.target_temperature(true) == target);
        assert(status.target_temperature(false) == twice / 2);
    }
    frame[8] = 0xDF;
    frame[9] = 0x02;
    assert(status.target_temperature(true) == 31.0f);  // Respect the component's upper bound.
    frame[8] = 0xD5;
    frame[10] = 0x80;  // Not the Celsius encoding.
    assert(status.target_temperature(true) == 21.0f);
    assert(normalize_setpoint(21.5f, false) == 21.0f);
    assert(normalize_setpoint(21.49f, true) == 21.5f);
    assert(normalize_setpoint(NAN, true) == 24.0f);
    assert(normalize_setpoint(31.5f, true) == 24.0f);
    assert(normalize_setpoint(15.5f, true) == 24.0f);
}

static void test_idle_capture() {
    // TAC-09CHSD/TPG11, off for 2–3 hours. Both axes reported fixed center.
    const uint8_t frame[] = {
        0xBB, 0x01, 0x00, 0x04, 0x37, 0x04, 0x00, 0x00, 0x88, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7A, 0x0B, 0x08,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x73, 0xFF, 0x42, 0x00, 0x00, 0x18, 0x18, 0x1B, 0x00, 0x00,
        0x80, 0x00, 0x00, 0x00, 0x00, 0xE2, 0x00, 0x00, 0x00, 0x54,
        0x40, 0x03, 0x03, 0x00, 0x00, 0x7A, 0x00, 0x00, 0x00, 0x00,
        0xA5,
    };
    assert(StatusFrame::wire_size(frame[4]) == sizeof(frame));
    uint8_t checksum = 0;
    for (auto byte : frame)
        checksum ^= byte;
    assert(checksum == 0);
    const StatusFrame status(frame);
    assert(status.current_temperature() == 29.0f);
    assert(status.indoor_coil_temperature() == 26.0f);
    assert(status.outdoor_temperature() == 4.0f && status.outdoor_coil_temperature() == 4.0f);
    assert(status.discharge_temperature() == 7.0f);
    assert(status.error_codes() == "None");
    assert(status.indoor_fan_speed() == 0 && status.outdoor_fan_speed() == 0);
    assert(!status.compressor_running() && std::isnan(status.compressor_frequency()));
    assert(status.supply_voltage() == 226 && status.supply_current() == 0);
    assert(std::strcmp(status.outdoor_unit_status(), "Idle") == 0);
    assert(std::strcmp(status.vertical_louver_status(), "Center") == 0);
    assert(std::strcmp(status.horizontal_louver_status(), "Center") == 0);
}

static void test_defrost_candidate() {
    // Synthetic trigger, not a confirmed defrost capture.
    uint8_t frame[61]{};
    const StatusFrame status(frame);
    frame[7] = 0x34;
    frame[40] = 0x80;
    assert(status.defrost_candidate() == false);  // Idle, heat bit clear.
    frame[40] = 0x8A;
    assert(status.defrost_candidate() == false);  // No compressor speed yet.
    frame[39] = 30;
    assert(status.defrost_candidate() == true);
    frame[38] = 83;
    assert(status.defrost_candidate() == false);
    frame[38] = 0;
    frame[34] = 90;
    assert(status.defrost_candidate() == false);
    frame[34] = 0;
    frame[50] = 0x48;
    assert(status.defrost_candidate() == false);  // Cleaning.
    frame[50] = 0x40;
    frame[7] = 0x31;
    assert(status.defrost_candidate() == false);  // Ordinary cooling.
    frame[7] = 0x24;
    assert(status.defrost_candidate() == false);  // Off, last mode heat.
    frame[7] = 0x34;
    frame[40] = 0xCA;
    assert(status.defrost_candidate() == false);  // Normal heating.
    frame[40] = 0xFF;
    assert(!status.defrost_candidate().has_value());
}

static void test_feature_flags() {
    uint8_t frame[61]{};
    const StatusFrame status(frame);
    frame[32] = 0x42;
    frame[50] = 0x40;  // Capability bit alone does not mean cleaning.
    assert(status.frost_protection() == false && status.self_clean() == false);
    assert(status.filter_blocked() == false && status.filter_alarm_enabled() == false);
    assert(status.soft_wind() == false);
    assert(std::strcmp(status.generator_mode(), "Off") == 0);
    frame[32] = 0xC2;
    frame[47] = 0xA2;
    frame[50] = 0x06;
    assert(status.frost_protection() == true && status.self_clean() == false);
    assert(status.filter_blocked() == true && status.filter_alarm_enabled() == true);
    assert(std::strcmp(status.generator_mode(), "L2") == 0);
    frame[50] = 0x28;
    assert(status.filter_blocked() == false && status.self_clean() == true && status.soft_wind() == true);
    frame[32] = frame[47] = frame[50] = 0xFF;
    assert(!status.frost_protection().has_value() && !status.self_clean().has_value());
    assert(!status.filter_blocked().has_value() && !status.filter_alarm_enabled().has_value());
    assert(!status.soft_wind().has_value() && std::strcmp(status.generator_mode(), "Unknown") == 0);
}

static void test_error_codes() {
    uint8_t frame[68]{};
    const StatusFrame status(frame);
    frame[4] = 0x37;
    frame[16] = 0x08;
    assert(status.error_codes() == "1");
    frame[41] = 0x81;
    frame[42] = 0x01;
    frame[43] = 0x80;
    frame[44] = 0xD0;
    assert(status.error_codes() == "1,8,9,24,25,26,78");
    frame[56] = 0x41;
    frame[57] = 0xFF;  // masked
    frame[58] = 0x01;
    frame[59] = 0x18;
    frame[16] = 0xF3;
    assert(status.error_codes() == "1,8,9,24,25,26,27,33,41,51,52,53,54,55,56,57,64,78");

    std::memset(frame, 0, sizeof(frame));
    frame[59] = 0x9F;
    frame[65] = 0x40;
    frame[67] = 0x30;  // Checksum must not supply more fault bits.
    frame[4] = 0x3B;
    assert(status.error_codes() == "None");  // No stale tail on a shorter frame.
    frame[4] = 0x3E;
    assert(status.error_codes() == "80");
    frame[66] = 0x40;
    assert(status.error_codes() == "79,80");
}

int main() {
    test_setpoints();
    test_defrost_candidate();
    test_feature_flags();
    test_error_codes();
    test_idle_capture();
    // TAC-09CHSD/TPG11, heating, 24 °C setpoint, both axes swinging.
    uint8_t frame[] = {
        0xBB, 0x01, 0x00, 0x04, 0x37, 0x04, 0x00, 0x34, 0x88, 0x00,
        0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x78, 0x23, 0x88,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x98, 0xFF, 0x42, 0x00, 0x5A, 0x16, 0x14, 0x56, 0x53, 0x1E,
        0xCA, 0x00, 0x00, 0x00, 0x00, 0xDF, 0x02, 0x00, 0x00, 0x54,
        0x40, 0x08, 0x08, 0x00, 0x00, 0x7A, 0x00, 0x00, 0x00, 0x00,
        0x9D,
    };
    static_assert(sizeof(frame) == 61);
    assert(StatusFrame::wire_size(frame[4]) == sizeof(frame));  // Includes 0xBB and the final 0x9D.
    static_assert(StatusFrame::wire_size(0x3B) == 65);
    static_assert(StatusFrame::wire_size(0x3E) == 68);
    static_assert(StatusFrame::wire_size(0x38) == 0);
    static_assert(StatusFrame::wire_size(0xFF) == 0);
    uint8_t checksum = 0;
    for (auto byte : frame)
        checksum ^= byte;
    assert(checksum == 0);

    const StatusFrame status(frame);
    assert(status.current_temperature() == 28.0f);
    assert(status.indoor_coil_temperature() == 41.0f);
    assert(status.outdoor_temperature() == 2.0f);
    assert(status.outdoor_coil_temperature() == 0.0f);
    assert(status.discharge_temperature() == 66.0f);
    assert(status.indoor_fan_speed() == 90);
    assert(status.outdoor_fan_speed() == 83);
    assert(status.supply_voltage() == 223);
    assert(status.supply_current() == 2);
    assert(status.compressor_frequency() == 30);
    assert(status.compressor_running());
    assert(std::strcmp(status.outdoor_unit_status(), "Heating") == 0);
    assert(std::strcmp(status.vertical_louver_status(), "Full swing") == 0);
    assert(std::strcmp(status.horizontal_louver_status(), "Full swing") == 0);
    assert(status.error_flags() == frame + 41 && StatusFrame::ERROR_FLAGS_SIZE == 4);

    // Byte 18 carries separate fractions for the two temperatures.
    frame[18] = 0xDF;  // All bits except 5 set.
    assert(status.indoor_coil_temperature() == 40.8f);
    frame[18] = 0x20;
    assert(status.indoor_coil_temperature() == 41.0f);
    assert(status.current_temperature() == 28.0f);

    // Only bits 2 and 3 of byte 18 contribute to room temperature.
    frame[17] = 0x70;
    frame[18] = 0x08;
    assert(status.current_temperature() == 25.0f);
    frame[18] |= 0xF3;
    assert(status.current_temperature() == 25.0f);
    frame[18] = 0x0C;
    assert(status.current_temperature() == 25.1f);
    frame[17] = 49;
    assert(status.current_temperature() == -0.1f);

    // A sub-amp reading must not cause a false stop and a second start.
    frame[46] = 0;
    assert(status.compressor_running());
    frame[39] = 0;
    frame[40] = 0xC0;
    assert(!status.compressor_running());
    assert(std::isnan(status.compressor_frequency()));
    assert(std::strcmp(status.outdoor_unit_status(), "Idle") == 0);
    frame[46] = 1;
    assert(status.compressor_running());  // Original activity flag without Hz.
    frame[40] = 0x8A;
    assert(std::strcmp(status.outdoor_unit_status(), "Running") == 0);
    frame[40] = 0xFF;
    assert(std::strcmp(status.outdoor_unit_status(), "Unknown") == 0);

    frame[36] = 0;
    assert(status.outdoor_coil_temperature() == -20.0f);
    frame[35] = frame[37] = frame[45] = 0;
    assert(std::isnan(status.outdoor_temperature()));
    assert(std::isnan(status.outdoor_coil_temperature()));
    assert(std::isnan(status.discharge_temperature()));
    assert(std::isnan(status.supply_voltage()));

    frame[10] = SWING_HORIZONTAL;
    frame[51] = 0x13;  // Upper swing / fixed center.
    frame[52] = 0xA1;  // Right swing / fixed max left; ignore high bit.
    assert(std::strcmp(status.vertical_louver_status(), "Center") == 0);
    assert(std::strcmp(status.horizontal_louver_status(), "Right swing") == 0);
    frame[10] = SWING_VERTICAL;
    assert(std::strcmp(status.vertical_louver_status(), "Upper swing") == 0);
    assert(std::strcmp(status.horizontal_louver_status(), "Max left") == 0);
    frame[51] = frame[52] = 0xFF;
    assert(std::strcmp(status.vertical_louver_status(), "Unknown") == 0);
    assert(std::strcmp(status.horizontal_louver_status(), "Unknown") == 0);
}
