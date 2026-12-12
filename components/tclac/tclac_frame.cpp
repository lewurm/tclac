/**
 * TCL AC ESPHome component — UART wire protocol.
 * Frame receive/parse (readData) and command build/send (takeControl).
 * Based on work by Miguel Ángel López, xaxexa, I-am-nightingale
 **/
#include <cmath>
#include <cstring>

#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "tclac.h"

namespace esphome {
namespace tclac {

static const char *const TAG = "tclac";

void TclacClimate::request_diagnostics() {
    if (this->energy_hex_text_sensor_ || this->extended_status_hex_text_sensor_ ||
        this->energy_sample_sensor_ || this->report_ticks_sensor_)
        this->probe_.request();
}

void TclacClimate::loop() {
    if (esphome::uart::UARTDevice::available() == 0) {
        if (!this->probe_.active()) return;
        const auto next = this->probe_.due(millis());
        if (next == DiagnosticFrame::ENERGY)
            this->write_array(DiagnosticProbe::ENERGY_QUERY, sizeof(DiagnosticProbe::ENERGY_QUERY));
        else if (next == DiagnosticFrame::EXTRA)
            this->write_array(DiagnosticProbe::EXTRA_QUERY, sizeof(DiagnosticProbe::EXTRA_QUERY));
        return;
    }

    dataRX[0] = esphome::uart::UARTDevice::read();
    if (dataRX[0] != 0xBB) {
        this->probe_.cancel();
        ESP_LOGD(TAG, "Sync lost: %02X", dataRX[0]);
        return;
    }
    if (!esphome::uart::UARTDevice::read_array(dataRX + 1, StatusFrame::HEADER_SIZE - 1)) {
        this->probe_.cancel();
        ESP_LOGW(TAG, "Header read timeout, dropped");
        return;
    }

    // Reject unsupported lengths before reading into the fixed RX buffer.
    const auto total_size = reply_size(dataRX);
    if (total_size == 0 || total_size > sizeof(dataRX)) {
        this->probe_.cancel();
        ESP_LOGW(TAG, "Unsupported reply command 0x%02X length 0x%02X, dropped", dataRX[3], dataRX[4]);
        return;
    }

    if (!esphome::uart::UARTDevice::read_array(dataRX + StatusFrame::HEADER_SIZE,
                                                total_size - StatusFrame::HEADER_SIZE)) {
        this->probe_.cancel();
        ESP_LOGW(TAG, "Frame read timeout, dropped");
        return;
    }

    const uint8_t check = getChecksum(dataRX, total_size);
    if (check != dataRX[total_size - 1]) {
        this->probe_.cancel();
        ESP_LOGD(TAG, "Bad checksum: calc=%02X got=%02X", check, dataRX[total_size - 1]);
        return;
    }
    this->probe_.received(dataRX[3], this->extended_status_hex_text_sensor_ != nullptr, millis());
    if (total_size == DiagnosticFrame::SIZE) {
        this->publish_extended_reply_();
        return;  // Never update the climate or compressor from a 09/0A reply.
    }
    if (this->diagnostic_hex_text_sensor_ != nullptr) {
        // Include the header and checksum, but not stale bytes from a longer reply.
        char hex[format_hex_pretty_size(sizeof(dataRX))];
        this->diagnostic_hex_text_sensor_->publish_state(format_hex_pretty_to(hex, dataRX, total_size, ' '));
    }
    this->readData();
}

void TclacClimate::update() {
    this->probe_.poll_sent(millis());
    this->esphome::uart::UARTDevice::write_array(poll, sizeof(poll));
}

void TclacClimate::readData() {
    const StatusFrame status(dataRX);
    current_temperature = status.current_temperature();
    target_temperature = status.target_temperature(this->half_degree_setpoints_);

    if (dataRX[MODE_POS] & (1 << 4)) {
        // The display can be toggled by the physical remote, bypassing the
        // module. Without syncing here, the next takeControl() would push
        // out the stale cached display_status_ and silently undo that.
        this->display_status_ = (dataRX[MODE_POS] & DISPLAY_BIT) != 0;

        uint8_t modeswitch    = MODE_MASK & dataRX[MODE_POS];
        uint8_t fanswitch     = FAN_SPEED_MASK & dataRX[FAN_SPEED_POS];
        uint8_t swingswitch   = SWING_MODE_MASK & dataRX[SWING_POS];

        switch (modeswitch) {
            case MODE_AUTO:     this->mode = climate::CLIMATE_MODE_AUTO;     break;
            case MODE_COOL:     this->mode = climate::CLIMATE_MODE_COOL;     break;
            case MODE_DRY:      this->mode = climate::CLIMATE_MODE_DRY;      break;
            case MODE_FAN_ONLY: this->mode = climate::CLIMATE_MODE_FAN_ONLY; break;
            case MODE_HEAT:     this->mode = climate::CLIMATE_MODE_HEAT;     break;
            default:            this->mode = climate::CLIMATE_MODE_AUTO;
        }

        if (dataRX[FAN_QUIET_POS] & FAN_QUIET) {
            fan_mode = climate::CLIMATE_FAN_QUIET;
        } else if (dataRX[MODE_POS] & FAN_DIFFUSE) {
            fan_mode = climate::CLIMATE_FAN_DIFFUSE;
        } else {
            switch (fanswitch) {
                case FAN_AUTO:   fan_mode = climate::CLIMATE_FAN_AUTO;   break;
                case FAN_LOW:    fan_mode = climate::CLIMATE_FAN_LOW;    break;
                case FAN_MIDDLE: fan_mode = climate::CLIMATE_FAN_MIDDLE; break;
                case FAN_MEDIUM: fan_mode = climate::CLIMATE_FAN_MEDIUM; break;
                case FAN_HIGH:   fan_mode = climate::CLIMATE_FAN_HIGH;   break;
                case FAN_FOCUS:  fan_mode = climate::CLIMATE_FAN_FOCUS;  break;
                default:         fan_mode = climate::CLIMATE_FAN_AUTO;
            }
        }

        switch (swingswitch) {
            case SWING_OFF:        swing_mode = climate::CLIMATE_SWING_OFF;        break;
            case SWING_HORIZONTAL: swing_mode = climate::CLIMATE_SWING_HORIZONTAL; break;
            case SWING_VERTICAL:   swing_mode = climate::CLIMATE_SWING_VERTICAL;   break;
            case SWING_BOTH:       swing_mode = climate::CLIMATE_SWING_BOTH;       break;
        }

        preset = ClimatePreset::CLIMATE_PRESET_NONE;
        if      (dataRX[7]  & (1 << 6)) preset = ClimatePreset::CLIMATE_PRESET_ECO;
        else if (dataRX[9]  & (1 << 2)) preset = ClimatePreset::CLIMATE_PRESET_COMFORT;
        else if (dataRX[19] & (1 << 0)) preset = ClimatePreset::CLIMATE_PRESET_SLEEP;

    } else {
        this->mode       = climate::CLIMATE_MODE_OFF;
        this->swing_mode = climate::CLIMATE_SWING_OFF;
        this->preset     = ClimatePreset::CLIMATE_PRESET_NONE;
    }

    this->publish_diagnostics_(status);

    this->publish_state();
    this->publish_louver_selects_();
    this->publish_switch_states_();

    // Push compile-time settings to AC on first contact
    if (!initial_sync_done_) {
        initial_sync_done_ = true;
        this->takeControl();
    } else {
        allow_take_control = true;
    }
}

static void publish_flag(binary_sensor::BinarySensor *sensor, std::optional<bool> value) {
    if (sensor == nullptr) return;
    if (value.has_value())
        sensor->publish_state(*value);
    else if (sensor->has_state())
        sensor->invalidate_state();
}

void TclacClimate::publish_diagnostics_(const StatusFrame &status) {
    // Frequency filters may consult the running state from this same frame.
    if (this->compressor_running_sensor_ != nullptr)
        this->compressor_running_sensor_->publish_state(status.compressor_running());
    if (this->compressor_frequency_sensor_ != nullptr)
        this->compressor_frequency_sensor_->publish_state(status.compressor_frequency());
    if (this->indoor_coil_temperature_sensor_ != nullptr)
        this->indoor_coil_temperature_sensor_->publish_state(status.indoor_coil_temperature());
    if (this->outdoor_temperature_sensor_ != nullptr)
        this->outdoor_temperature_sensor_->publish_state(status.outdoor_temperature());
    if (this->outdoor_coil_temperature_sensor_ != nullptr)
        this->outdoor_coil_temperature_sensor_->publish_state(status.outdoor_coil_temperature());
    if (this->discharge_temperature_sensor_ != nullptr)
        this->discharge_temperature_sensor_->publish_state(status.discharge_temperature());
    if (this->indoor_fan_speed_sensor_ != nullptr)
        this->indoor_fan_speed_sensor_->publish_state(status.indoor_fan_speed());
    if (this->outdoor_fan_speed_sensor_ != nullptr)
        this->outdoor_fan_speed_sensor_->publish_state(status.outdoor_fan_speed());
    if (this->supply_voltage_sensor_ != nullptr)
        this->supply_voltage_sensor_->publish_state(status.supply_voltage());
    if (this->supply_current_sensor_ != nullptr)
        this->supply_current_sensor_->publish_state(status.supply_current());
    publish_flag(this->defrost_candidate_binary_sensor_, status.defrost_candidate());
    publish_flag(this->frost_protection_binary_sensor_, status.frost_protection());
    publish_flag(this->filter_blocked_binary_sensor_, status.filter_blocked());
    publish_flag(this->filter_alarm_enabled_binary_sensor_, status.filter_alarm_enabled());
    publish_flag(this->self_clean_binary_sensor_, status.self_clean());
    publish_flag(this->soft_wind_binary_sensor_, status.soft_wind());
    if (this->generator_mode_text_sensor_ != nullptr)
        this->generator_mode_text_sensor_->publish_state(status.generator_mode());
    if (this->outdoor_unit_status_text_sensor_ != nullptr)
        this->outdoor_unit_status_text_sensor_->publish_state(status.outdoor_unit_status());
    if (this->vertical_louver_status_text_sensor_ != nullptr)
        this->vertical_louver_status_text_sensor_->publish_state(status.vertical_louver_status());
    if (this->horizontal_louver_status_text_sensor_ != nullptr)
        this->horizontal_louver_status_text_sensor_->publish_state(status.horizontal_louver_status());
    if (this->error_codes_text_sensor_ != nullptr)
        this->error_codes_text_sensor_->publish_state(status.error_codes());
    if (this->error_flags_text_sensor_ != nullptr) {
        char hex[format_hex_pretty_size(StatusFrame::ERROR_FLAGS_SIZE)];
        this->error_flags_text_sensor_->publish_state(
            format_hex_pretty_to(hex, status.error_flags(), StatusFrame::ERROR_FLAGS_SIZE, ' '));
    }
}

void TclacClimate::publish_extended_reply_() {
    const bool energy = dataRX[3] == DiagnosticFrame::ENERGY;
    auto *raw = energy ? this->energy_hex_text_sensor_ : this->extended_status_hex_text_sensor_;
    if (raw != nullptr) {
        char hex[format_hex_pretty_size(DiagnosticFrame::SIZE)];
        raw->publish_state(format_hex_pretty_to(hex, dataRX, DiagnosticFrame::SIZE, ' '));
    }
    if (!energy) return;
    const DiagnosticFrame report(dataRX);
    if (this->energy_sample_sensor_ != nullptr)
        this->energy_sample_sensor_->publish_state(report.energy_sample());
    if (this->report_ticks_sensor_ != nullptr)
        this->report_ticks_sensor_->publish_state(report.report_ticks());
}

void TclacClimate::takeControl() {
    memset(dataTX, 0, sizeof(dataTX));

    // Louver and switch commands can run before the first status reply.
    this->target_temperature = normalize_setpoint(this->target_temperature, this->half_degree_setpoints_);

    // Header
    dataTX[0] = 0xBB;
    dataTX[2] = 0x01;
    dataTX[3] = 0x03;
    dataTX[4] = 0x20;
    dataTX[5] = 0x03;
    dataTX[6] = 0x01;
    dataTX[13] = 0x01;

    if (beeper_status_)
        dataTX[7] |= 0b00100000;
    if (display_status_ && mode != climate::CLIMATE_MODE_OFF)
        dataTX[7] |= 0b01000000;

    switch (this->mode) {
        case climate::CLIMATE_MODE_OFF:      break;
        case climate::CLIMATE_MODE_AUTO:     dataTX[7] |= 0b00000100; dataTX[8] |= 0b00001000; break;
        case climate::CLIMATE_MODE_COOL:     dataTX[7] |= 0b00000100; dataTX[8] |= 0b00000011; break;
        case climate::CLIMATE_MODE_DRY:      dataTX[7] |= 0b00000100; dataTX[8] |= 0b00000010; break;
        case climate::CLIMATE_MODE_FAN_ONLY: dataTX[7] |= 0b00000100; dataTX[8] |= 0b00000111; break;
        case climate::CLIMATE_MODE_HEAT:     dataTX[7] |= 0b00000100; dataTX[8] |= 0b00000001; break;
        case climate::CLIMATE_MODE_HEAT_COOL:
            // Not in supported_modes (see climate.py) — TCLAC uses a
            // separate AUTO instead of HEAT_COOL.
            break;
    }

    if (this->fan_mode.has_value()) {
        switch (*this->fan_mode) {
            case climate::CLIMATE_FAN_AUTO:    break;
            case climate::CLIMATE_FAN_QUIET:   dataTX[8]  |= 0b10000000; break;
            case climate::CLIMATE_FAN_LOW:     dataTX[10] |= 0b00000001; break;
            case climate::CLIMATE_FAN_MIDDLE:  dataTX[10] |= 0b00000110; break;
            case climate::CLIMATE_FAN_MEDIUM:  dataTX[10] |= 0b00000011; break;
            case climate::CLIMATE_FAN_HIGH:    dataTX[10] |= 0b00000111; break;
            case climate::CLIMATE_FAN_FOCUS:   dataTX[10] |= 0b00000101; break;
            case climate::CLIMATE_FAN_DIFFUSE: dataTX[8]  |= 0b01000000; break;
            case climate::CLIMATE_FAN_ON:
            case climate::CLIMATE_FAN_OFF:
                // Not in supported_fan_modes — the TCLAC protocol doesn't distinguish these.
                break;
        }
    }

    switch (this->swing_mode) {
        case climate::CLIMATE_SWING_OFF:        break;
        case climate::CLIMATE_SWING_VERTICAL:   dataTX[10] |= 0b00111000; break;
        case climate::CLIMATE_SWING_HORIZONTAL: dataTX[11] |= 0b00001000; break;
        case climate::CLIMATE_SWING_BOTH:       dataTX[10] |= 0b00111000; dataTX[11] |= 0b00001000; break;
    }

    if (this->preset.has_value()) {
        switch (*this->preset) {
            case ClimatePreset::CLIMATE_PRESET_NONE:    break;
            case ClimatePreset::CLIMATE_PRESET_ECO:     dataTX[7]  |= 0b10000000; break;
            case ClimatePreset::CLIMATE_PRESET_SLEEP:   dataTX[19] |= 0b00000001; break;
            case ClimatePreset::CLIMATE_PRESET_COMFORT: dataTX[8]  |= 0b00010000; break;
            case ClimatePreset::CLIMATE_PRESET_HOME:
            case ClimatePreset::CLIMATE_PRESET_AWAY:
            case ClimatePreset::CLIMATE_PRESET_BOOST:
            case ClimatePreset::CLIMATE_PRESET_ACTIVITY:
                // Not in supported_presets — the TCLAC protocol doesn't support these.
                break;
        }
    }

    // Per axis the AC is either sweeping (swing) or parked at a fixed louver
    // position — never both. dataTX[32] (vertical) and dataTX[33] (horizontal)
    // carry the sweep-range selector in the high bits and the fixed-position
    // code in the low bits; only the field matching the current mode is sent.
    if (this->get_vertical_swing()) {
        switch (vertical_swing_direction_) {
            case VerticalSwingDirection::UP_DOWN:  dataTX[32] |= 0b00001000; break;
            case VerticalSwingDirection::UPSIDE:   dataTX[32] |= 0b00010000; break;
            case VerticalSwingDirection::DOWNSIDE: dataTX[32] |= 0b00011000; break;
        }
    } else {
        switch (vertical_direction_) {
            case AirflowVerticalDirection::LAST:     break;
            case AirflowVerticalDirection::MAX_UP:   dataTX[32] |= 0b00000001; break;
            case AirflowVerticalDirection::UP:       dataTX[32] |= 0b00000010; break;
            case AirflowVerticalDirection::CENTER:   dataTX[32] |= 0b00000011; break;
            case AirflowVerticalDirection::DOWN:     dataTX[32] |= 0b00000100; break;
            case AirflowVerticalDirection::MAX_DOWN: dataTX[32] |= 0b00000101; break;
        }
    }
    if (this->get_horizontal_swing()) {
        switch (horizontal_swing_direction_) {
            case HorizontalSwingDirection::LEFT_RIGHT: dataTX[33] |= 0b00001000; break;
            case HorizontalSwingDirection::LEFTSIDE:   dataTX[33] |= 0b00010000; break;
            case HorizontalSwingDirection::CENTER:     dataTX[33] |= 0b00011000; break;
            case HorizontalSwingDirection::RIGHTSIDE:  dataTX[33] |= 0b00100000; break;
        }
    } else {
        switch (horizontal_direction_) {
            case AirflowHorizontalDirection::LAST:      break;
            case AirflowHorizontalDirection::MAX_LEFT:  dataTX[33] |= 0b00000001; break;
            case AirflowHorizontalDirection::LEFT:      dataTX[33] |= 0b00000010; break;
            case AirflowHorizontalDirection::CENTER:    dataTX[33] |= 0b00000011; break;
            case AirflowHorizontalDirection::RIGHT:     dataTX[33] |= 0b00000100; break;
            case AirflowHorizontalDirection::MAX_RIGHT: dataTX[33] |= 0b00000101; break;
        }
    }

    encode_setpoint(dataTX, this->target_temperature);
    dataTX[37] = getChecksum(dataTX, sizeof(dataTX));

    this->sendData(dataTX, sizeof(dataTX));
    allow_take_control = false;
}

void TclacClimate::sendData(uint8_t *message, uint8_t size) {
    this->probe_.cancel();  // Control commands take priority over a pending query.
    this->esphome::uart::UARTDevice::write_array(message, size);
    ESP_LOGD(TAG, "Command sent");
}

uint8_t TclacClimate::getChecksum(const uint8_t *message, size_t size) {
    uint8_t crc = 0;
    for (size_t i = 0; i < size - 1; i++)
        crc ^= message[i];
    return crc;
}

}  // namespace tclac
}  // namespace esphome
