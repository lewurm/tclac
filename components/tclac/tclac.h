/**
 * TCL AC ESPHome component
 * Based on work by Miguel Ángel López, xaxexa, I-am-nightingale
 **/

#pragma once

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/climate/climate.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#ifdef USE_SELECT
#include "esphome/components/select/select.h"
#endif
#ifdef USE_SWITCH
#include "esphome/components/switch/switch.h"
#endif

#include "tclac_airflow.h"
#include "tclac_diagnostics.h"

namespace esphome {
namespace tclac {

using climate::ClimateCall;
using climate::ClimateMode;
using climate::ClimatePreset;
using climate::ClimateTraits;
using climate::ClimateFanMode;
using climate::ClimateSwingMode;

class TclacClimate : public climate::Climate, public esphome::uart::UARTDevice, public PollingComponent {

    private:
        uint8_t dataTX[38];
        uint8_t dataRX[68];
        DiagnosticProbe probe_;
        uint8_t poll[8] = {0xBB, 0x00, 0x01, 0x04, 0x02, 0x01, 0x00, 0xBD};
        bool half_degree_setpoints_{false};
        bool beeper_status_{false};
        bool display_status_{true};
        bool allow_take_control{false};
        bool initial_sync_done_{false};

    public:
        TclacClimate() : PollingComponent(5 * 1000) {
            mode = climate::CLIMATE_MODE_OFF;
            swing_mode = climate::CLIMATE_SWING_OFF;
            fan_mode = climate::CLIMATE_FAN_AUTO;
            preset = climate::ClimatePreset::CLIMATE_PRESET_NONE;
            vertical_direction_ = AirflowVerticalDirection::CENTER;
            horizontal_direction_ = AirflowHorizontalDirection::CENTER;
            vertical_swing_direction_ = VerticalSwingDirection::UP_DOWN;
            horizontal_swing_direction_ = HorizontalSwingDirection::LEFT_RIGHT;
        }

        void request_diagnostics();
        void readData();
        void takeControl();
        void setup() override;
        void loop() override;
        void update() override;
        void dump_config() override;
        void set_half_degree_setpoints(bool enabled) { half_degree_setpoints_ = enabled; }
        void set_beeper_state(bool state);
        void set_display_state(bool disp_state);
        bool get_beeper_state() const { return beeper_status_; }
        bool get_display_state() const { return display_status_; }
        void sendData(uint8_t *message, uint8_t size);
        static uint8_t getChecksum(const uint8_t *message, size_t size);
        void set_vertical_airflow(AirflowVerticalDirection v_airflow);
        void set_horizontal_airflow(AirflowHorizontalDirection h_airflow);
        void set_vertical_swing_direction(VerticalSwingDirection vs_direction);
        void set_horizontal_swing_direction(HorizontalSwingDirection hs_direction);
        void set_compressor_running_sensor(binary_sensor::BinarySensor *sensor) {
            compressor_running_sensor_ = sensor;
        }
        SUB_BINARY_SENSOR(defrost_candidate)
        SUB_BINARY_SENSOR(frost_protection)
        SUB_BINARY_SENSOR(filter_blocked)
        SUB_BINARY_SENSOR(filter_alarm_enabled)
        SUB_BINARY_SENSOR(self_clean)
        SUB_BINARY_SENSOR(soft_wind)
        SUB_SENSOR(compressor_frequency)
        SUB_SENSOR(indoor_coil_temperature)
        SUB_SENSOR(outdoor_temperature)
        SUB_SENSOR(outdoor_coil_temperature)
        SUB_SENSOR(discharge_temperature)
        SUB_SENSOR(indoor_fan_speed)
        SUB_SENSOR(outdoor_fan_speed)
        SUB_SENSOR(supply_voltage)
        SUB_SENSOR(supply_current)
        SUB_SENSOR(energy_sample)
        SUB_SENSOR(report_ticks)
        SUB_TEXT_SENSOR(energy_hex)
        SUB_TEXT_SENSOR(extended_status_hex)
        SUB_TEXT_SENSOR(outdoor_unit_status)
        SUB_TEXT_SENSOR(generator_mode)
        SUB_TEXT_SENSOR(error_flags)
        SUB_TEXT_SENSOR(error_codes)
        SUB_TEXT_SENSOR(vertical_louver_status)
        SUB_TEXT_SENSOR(horizontal_louver_status)
        SUB_TEXT_SENSOR(diagnostic_hex)

        AirflowVerticalDirection get_vertical_airflow() const { return vertical_direction_; }
        AirflowHorizontalDirection get_horizontal_airflow() const { return horizontal_direction_; }
        bool get_vertical_swing() const {
            return this->swing_mode == climate::CLIMATE_SWING_VERTICAL || this->swing_mode == climate::CLIMATE_SWING_BOTH;
        }
        bool get_horizontal_swing() const {
            return this->swing_mode == climate::CLIMATE_SWING_HORIZONTAL || this->swing_mode == climate::CLIMATE_SWING_BOTH;
        }
        // Toggle one swing axis without disturbing the other, then resync the AC.
        void set_vertical_swing(bool enabled);
        void set_horizontal_swing(bool enabled);

#ifdef USE_SELECT
        void set_vertical_louver_select(select::Select *s) { vertical_louver_select_ = s; }
        void set_horizontal_louver_select(select::Select *s) { horizontal_louver_select_ = s; }
#endif
#ifdef USE_SWITCH
        void set_beeper_switch(switch_::Switch *s) { beeper_switch_ = s; }
        void set_display_switch(switch_::Switch *s) { display_switch_ = s; }
#endif
        void set_supported_presets(climate::ClimatePresetMask presets);
        void set_supported_modes(climate::ClimateModeMask modes);
        void set_supported_fan_modes(climate::ClimateFanModeMask fan_modes);
        void set_supported_swing_modes(climate::ClimateSwingModeMask swing_modes);

    protected:
        ClimateTraits traits() override;
        climate::ClimateModeMask supported_modes_{};
        AirflowVerticalDirection vertical_direction_;
        climate::ClimatePresetMask supported_presets_{};
        AirflowHorizontalDirection horizontal_direction_;
        VerticalSwingDirection vertical_swing_direction_;
        climate::ClimateFanModeMask supported_fan_modes_{};
        HorizontalSwingDirection horizontal_swing_direction_;
        climate::ClimateSwingModeMask supported_swing_modes_{};
        void control(const climate::ClimateCall &call) override;
        void publish_diagnostics_(const StatusFrame &status);
        void publish_extended_reply_();
        // Push current state to the optional select / switch entities.
        // Each is a no-op unless its platform is compiled in.
        void publish_louver_selects_();
        void publish_switch_states_();
        // Persist commanded positions and ranges independently of model-specific feedback.
        void save_louver_prefs_();
        ESPPreferenceObject louver_pref_;
        bool louver_loaded_{false};
        binary_sensor::BinarySensor *compressor_running_sensor_{nullptr};
#ifdef USE_SELECT
        select::Select *vertical_louver_select_{nullptr};
        select::Select *horizontal_louver_select_{nullptr};
#endif
#ifdef USE_SWITCH
        switch_::Switch *beeper_switch_{nullptr};
        switch_::Switch *display_switch_{nullptr};
#endif
};

}  // namespace tclac
}  // namespace esphome
