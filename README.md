# tclac — ESPHome External Component for TCL AC Units

ESPHome external component for controlling TCL air conditioners and compatible units via UART.

This is a fork of [I-am-nightingale/tclac](https://github.com/I-am-nightingale/tclac), rewritten to follow native ESPHome component conventions.

## Changes from upstream

- Removed packages-based configuration in favor of `external_components:` with a self-contained device YAML
- Reworked the runtime helper entities: dropped the upstream Force-config switch and swing selects; the beeper / display switches and the louver selects are back as optional `switch:` / `select:` platforms (see below), everything else is compile-time
- Removed LED wiring and screen management logic unrelated to the AC protocol
- Removed `force_mode` and `module_display` options
- Decode the packed room temperature in tenths of a degree and offer optional [status diagnostics](#experimental-diagnostic-entities)
- Fixed uninitialized enum members in constructor (undefined behavior)
- Added `initial_sync_done_` pattern: pushes compile-time `beeper` and `show_display` settings to the AC on the first UART response
- Converted `climate.py` to async `to_code()`, applied all airflow/swing compile-time options
- Fixed `VerticalSwingDirection` enum name mismatch between Python and C++ (`UPDOWN` -> `UP_DOWN`)
- Made the component framework-neutral: builds warning-free under both the Arduino and ESP-IDF frameworks; added a GitHub Actions matrix (`tests/test.esp32-*.yaml`) that compiles it on every push
- Added an optional `select:` platform exposing runtime **vertical/horizontal louver** entities; per axis the AC either sweeps (swing) or holds a fixed vane position — never both — and `takeControl()` now sends only the field that matches the current mode. The commanded positions and ranges are persisted to flash independently of any model-specific louver feedback
- Added an optional `switch:` platform with **Beeper** and **Display** toggles; `show_display` is also synced back from the AC when the physical remote changes it
- Fixed the `climate.tclac.set_{vertical,horizontal}_swing_direction` actions (Python called `set_swing_direction()`, the C++ `TEMPLATABLE_VALUE` macro exposes `set_direction()`)
- Split the C++ by concern: `tclac_protocol.h` (byte offsets / bit masks), `tclac_airflow.h` (louver enums), `tclac_frame.cpp` (UART read/build), `tclac.cpp` (entity behaviour)

## Hardware

Tested on **M5Stack ATOM S3 Lite** (ESP32-S3).

UART wiring on the ATOM S3 Lite:
- RX: GPIO7
- TX: GPIO8

The AC unit must expose a UART interface. Depending on the model, this may require soldering or using the native WiFi module connector. Even units with the same model number may differ in PCB revision and connector availability.

## Protocol

- Baud rate: 9600
- Data bits: 8
- Parity: EVEN
- Stop bits: 1
- RX status packet: 61, 65 or 68 bytes; the last byte is the XOR of all preceding bytes
- Poll packet sent every 5 seconds: `BB 00 01 04 02 01 00 BD`
- TX command packet: 38 bytes, same XOR checksum scheme

## Supported hardware

Verified on this fork:

- TCL TAC-09CHSD/TPG11 with a Seeed Studio XIAO ESP32-C3 (ESP-IDF)
- TCL TAC-12CHSD/UG11V3AH

Verified compatible units (from upstream):

- Axioma ASX09H1 / ASB09H1
- Ballu Discovery DC BSVI-07HN8, BSVI-09HN8, BSVI-12HN8
- Daichi AIR20AVQ1 / AIR20FV1
- Daichi AIR25AVQS1R-1 / AIR25FVS1R-1
- Daichi AIR35AVQS1R-1 / AIR35FVS1R-1
- Daichi DA35EVQ1-1 / DF35EV1-1
- Dantex RK-12SATI / RK-12SATIE
- Ecostar Radium KVS-RAD09CH
- Royal Clima Gloria Inverter
- TCL ELI ONF 12
- TCL Liferise ONF 09
- TCL TAC-CT09INV/R
- TCL One Inverter TACM-09HRID/E1
- TCL TAC-07CHSA/TPG-W
- TCL TAC-09CHSA/TPG
- TCL TAC-09CHSA/DSEI-W
- TCL TAC-09HRID/E1
- TCL TAC-12CHSA/TPG
- TCL TAC-12CHSA/TPGI
- TCL TAC-XAL24I
- TCL TPG31IHB

## Configuration

The examples keep the upstream `rozenofu/tclac` source and `master` ref.
To test features not yet upstream, point `external_components` at a checkout
of this branch (as in [the test config](tests/test.esp32-idf.yaml)) or use
its fork URL and ref. The component and the YAML options must match.

```yaml
esphome:
  name: tcl-ac
  friendly_name: TCL AC
  min_version: 2026.4.0

esp32:
  board: m5stack-atoms3
  variant: esp32s3
  framework:
    type: arduino

logger:
  level: DEBUG
  baud_rate: 0

api:
  encryption:
    key: !secret api_key

ota:
  - platform: esphome

wifi:
  ssid: !secret wifi_ssid
  password: !secret wifi_password

external_components:
  - source:
      url: https://github.com/rozenofu/tclac.git
      type: git
      ref: master
    components: [ tclac ]
    refresh: 30s

uart:
  id: ac_uart
  rx_pin: GPIO7
  tx_pin: GPIO8
  baud_rate: 9600
  data_bits: 8
  parity: EVEN
  stop_bits: 1

climate:
  - platform: tclac
    name: "TCL AC"
    uart_id: ac_uart
    beeper: false
    show_display: true
    supported_modes:
      - "OFF"
      - AUTO
      - COOL
      - HEAT
      - DRY
      - FAN_ONLY
    supported_fan_modes:
      - AUTO
      - QUIET
      - LOW
      - MIDDLE
      - MEDIUM
      - HIGH
      - FOCUS
      - DIFFUSE
    supported_swing_modes:
      - "OFF"
      - VERTICAL
      - HORIZONTAL
      - BOTH
```

### Climate options

| Option | Type | Default | Description |
|---|---|---|---|
| `beeper` | bool | `false` | Enable AC beeper on command |
| `show_display` | bool | `true` | Enable AC display panel |
| `half_degree_setpoints` | bool | `false` | Opt into 0.5 °C commands and readback on compatible Celsius units |
| `supported_modes` | list | all | Modes exposed in HA |
| `supported_fan_modes` | list | all | Fan speeds exposed in HA |
| `supported_swing_modes` | list | all | Swing modes exposed in HA |
| `supported_presets` | list | all | Presets exposed in HA (NONE, ECO, SLEEP, COMFORT) |
| `vertical_airflow` | enum | `CENTER` | Fixed vertical louver position (LAST, MAX_UP, UP, CENTER, DOWN, MAX_DOWN) |
| `horizontal_airflow` | enum | `CENTER` | Fixed horizontal louver position (LAST, MAX_LEFT, LEFT, CENTER, RIGHT, MAX_RIGHT) |
| `vertical_swing_mode` | enum | `UP_DOWN` | Vertical swing range (UP_DOWN, UPSIDE, DOWNSIDE) |
| `horizontal_swing_mode` | enum | `LEFT_RIGHT` | Horizontal swing range (LEFT_RIGHT, LEFTSIDE, CENTER, RIGHTSIDE) |

Note: `"OFF"` in `supported_modes` and `supported_swing_modes` must be quoted. YAML parses bare `OFF` as boolean false.

### Optional half-degree setpoints

The default is still whole degrees (16–31 °C). Set `half_degree_setpoints: true`
under `platform: tclac` **only on Celsius units** to try 0.5 °C steps. This
sets the default visual target step as well as enabling the wire encoding.
A `visual` override alone does not enable half-degree commands. Byte 11 bit 1
in a command corresponds to byte 9 bit 1 in a Celsius reply. See the
[stock firmware analysis](https://github.com/kralonur/tcl-ac-original-module-esphome/blob/main/docs/REVERSE_ENGINEERING.md#target-temperature).
Verify 21.5 °C survives the next status poll; the immediate HA change alone
is not proof. Not yet hardware-tested on the TAC-09. This does not implement
Fahrenheit lookup tables.

### Room temperature

The climate entity reads a 10-bit value from bytes 17–18, not a 16-bit Fahrenheit
reading. Only bits 2–3 of byte 18 belong to the temperature:
`((b[17] * 4 + ((b[18] >> 2) & 3)) - 200) / 10.0` °C. The default display step
is 0.1 °C for the measured temperature and 1 °C for the setpoint.

For example, `78 23` means **28.0 °C**. No room-specific offset is applied.
Compare against a thermometer at the indoor unit's air intake rather than in
the discharge air or across the room. To capture these bytes, enable
`diagnostic_hex` or add `debug: {direction: RX}` under `uart:` with DEBUG logging.

The indoor reading was a whole degree in every comparison frame below. The
TAC-09 reported 29 °C even after several hours off while the indoor coil was
26 °C. Compare the intake with the room in fan-only mode as well as when off
before assuming a fixed calibration error. A different displayed temperature
is not proof of external regulation: [mikesmitty's Pioneer tests](https://github.com/mikesmitty/esphome-components/blob/bd6f830/components/pioneer/FOLLOW_ME.md)
found that varying the remote reading by 14 °C moved the reported value by
only about 1 °C. This component does not inject a remote temperature.

### Experimental diagnostic entities

Add any subset of these keys to the `tclac` climate entry. See the
[sample configuration](tcl-ac-sample.yaml) for the status entities. Offsets count
from `0xBB` at index 0, not from the start of the payload. Verify the readings
on your model before using them in automations.

| Key | Frame byte(s) | Interpretation | TAC-09CHSD/TPG11 heating example |
|---|---|---|---|
| `indoor_coil_temperature` | 30, 18 bit 5 | Indoor heat exchanger estimate, `(4 * b30 + ((b18 >> 4) & 2) - 200) / 10` °C | 41.0 °C |
| `defrost_candidate` | 7, 34, 38–40, 50 | Possible reverse-cycle defrost, experimental capture trigger only | Off |
| `frost_protection` | 32 bit 7 | 8 °C heating setting, **not** an active defrost cycle | Off |
| `indoor_fan_speed` | 34 | Raw speed, scale unknown | 90 |
| `outdoor_temperature` | 35 | Outdoor air, `b - 20` °C | 2 °C |
| `outdoor_coil_temperature` | 36 | Outdoor heat exchanger, `b - 20` °C | 0 °C |
| `discharge_temperature` | 37 | Compressor discharge estimate, `b - 20` °C | 66 °C |
| `outdoor_fan_speed` | 38 | Raw speed, scale unknown | 83 |
| `compressor_frequency` | 39 | Hz; raw zero is `unknown` | 30 Hz |
| `compressor_running` | 39, 46 | Binary sensor: either byte nonzero | On |
| `outdoor_unit_status` | 40 | Low nibble 0: Idle; A: Heating if bit 6 is set, otherwise Running; other codes: Unknown | Heating (`CA`) |
| `error_flags` | 41–44 | Four flag bytes as hex, not a complete fault diagnosis | `00 00 00 00` |
| `error_codes` | 16, 41–44, 56–59, 65–66 if present | [Stock numeric codes](https://github.com/kralonur/tcl-ac-original-module-esphome/blob/75f9ec6/firmware/components/tcl_ac/ac_report.h#L33-L73), comma-separated in ascending order | `None` |
| `supply_voltage` | 45 | Supply voltage in V | 223 V |
| `supply_current` | 46 | Estimated current, one count per A (unconfirmed) | 2 A |
| `generator_mode` | 47 bits 0–1 | Reported power limit setting: Off, L1, L2, L3 | Off |
| `filter_blocked` | 50 bit 1 | Possible filter reminder, not a confirmed blockage | Off |
| `filter_alarm_enabled` | 50 bit 2 | Filter reminder setting | Off |
| `self_clean` | 50 bit 3 | Self-clean active | Off |
| `soft_wind` | 50 bit 5 | Soft wind setting | Off |
| `vertical_louver_status` | 51 | Reported position or swing range | Full swing |
| `horizontal_louver_status` | 52 | Reported position or swing range | Full swing |
| `diagnostic_hex` | 0–last | Full validated reply, from `BB` through the XOR checksum | 61 bytes |

`defrost_candidate` requires powered Heat mode, `8A` (running without the
heating bit), nonzero compressor frequency, both fans stopped and no reported
self-clean cycle. This is a more conservative variant of the [Pioneer heuristic](https://github.com/mikesmitty/esphome-components/blob/main/components/pioneer/wyt_climate.h).
No actual defrost event has been confirmed on the TAC-09. Use it to find
interesting frames, not to control the unit. Byte 19 bit 7 was set in both
heating and cooling captures, so it is **not** exposed as a four-way valve.

Feature flags are read-only and model-dependent; `FF` in the corresponding
byte is treated as unavailable, not as all features enabled. A zero does not
establish that a feature is supported. In particular, the `filter_blocked`
interpretation comes from the [Rheem decoder](https://github.com/bencatkinson/esphome-tcl-heatpump/blob/main/docs/byte-map.md)
and has not been verified on the TAC-09.

`error_codes` follows the WL6U firmware's reporting bits. Code 1 is only listed
once. Bit 7 masks each individual group in bytes 56–59. `None` means no mapped
code is set, not a clean bill of health. The numbers are not service-manual
fault descriptions and may differ on other models.

`diagnostic_hex` uses space-separated hex pairs. Depending on the model, it
contains 61, 65 or 68 bytes. The earlier 26-byte diagnostic block is now at
indices 34–59 of the full reply.

Byte 18 bit 5 contributes **0.2 °C** to the indoor coil, independently of
room temperature bits 2–3. This follows the [Pioneer WYT analysis](https://github.com/squidpickles/tuya-serial/blob/61e7653/tuya-response.ksy#L236-L276).
In 521 checksum-valid replies from Pioneer, ROVSUN, Hantech and AC-hack,
`b30 % 5` was always 2 with this bit set (233 replies) or 0 without it (288).
The [TAC-09 test frames](tests/test_status.cpp) exercise both cases. This
supports the encoding, not the physical accuracy or resolution of the sensor.

Bytes 35, 37 and 45 report `unknown` for a raw zero. A zero in byte 36 can
mean −20 °C unless all three outdoor temperature bytes are zero, in which
case the block is treated as missing. The conversion from raw fan readings to
RPM or percent is unknown.

In the [captured heating frame](tests/test_status.cpp), an independent outdoor
sensor read 2.9 °C and a Shelly Plus 2PM measured 2.522 A. The current byte is
reported unscaled. One comparison does not establish rounding or calibration;
use a power meter for consumption, not the product of these two bytes.

```yaml
climate:
  - platform: tclac
    # ...
    compressor_running:
      name: "TCL AC Compressor Running"
    compressor_frequency:
      name: "TCL AC Compressor Frequency"
    outdoor_temperature:
      name: "TCL AC Outdoor Temperature"
    supply_current:
      name: "TCL AC Supply Current (estimate)"
    diagnostic_hex:
      name: "TCL AC Diagnostic Hex"
```

The running sensor is published before frequency so filters see the same
frame. A positive frequency counts as running even when byte 46 reads zero;
nonzero byte 46 remains a fallback when frequency is unavailable. The sample
reports 0 Hz when both bytes are zero. Its persistent counter starts at zero
and counts only observed 0 Hz → positive transitions, not reboots.

#### Why byte 39 rather than 38?

Some [Pioneer](https://github.com/squidpickles/tuya-serial/blob/61e7653/tuya-response.ksy)
and [Rheem](https://github.com/bencatkinson/esphome-tcl-heatpump/blob/0973532/docs/byte-map.md)
maps reverse these two labels. Of 521 valid frames (305 distinct), 36 had
nonzero byte 38 with zero byte 39. In `PowerOffOn.sal`, byte 39 dropped from
18 to zero while byte 38 remained at 81–82. Ten frames had nonzero byte 39
with zero current; none had nonzero current with zero byte 39. In the five
Hantech cooling frames, byte 39 rose from 42 to 74 between 375 and 970 W,
while byte 38 stayed at 82 for the last three loads. This supports using
byte 39 for compressor activity; it does not prove Hz or a universal watts
per Hz conversion. Check running voltage against a meter as well: the idle
TAC-09 frame still reported 226 V when the meter read about 232 V.

Comparison sources (frame counts include repeats):
[Pioneer logic captures](https://github.com/squidpickles/tuya-serial/tree/61e7653/logic) (154),
[badfrogg's Pioneer power notes](https://github.com/badfrogg/WYT-UART/blob/17c01c1/bytes-n-bits.txt) (275),
[ROVSUN control pairs](https://github.com/pico-uart-decode/rovsun-tcl-local-control/blob/8ddc1c1/tests/fixtures/captured_control_pairs.json) (50),
[ROVSUN issue #21](https://github.com/lNikazzzl/tcl_ac_esphome/issues/21) (28),
[Hantech power measurements](https://github.com/Kannix2005/esphome-tcl-ac/issues/2) (5),
[AC-hack UART log](https://github.com/adaasch/AC-hack/blob/1ac84a1/AC_uart_Proto) (9).

### Extended diagnostic replies (experimental)

The 51-byte `0x0A` and `0x09` replies are separate from the normal status
frames. The optional text sensors `energy_hex` and `extended_status_hex` show
the respective validated replies. They never update the climate, start counter
or `diagnostic_hex`. Sensor declarations alone do not send extra queries.

To ask for a **single** sample, add at least one of the extended sensors
under your climate and use the following button. No button or automation is
required for the ordinary diagnostics.

```yaml
climate:
  - platform: tclac
    id: tcl_ac
    # ... existing UART and climate settings ...
    energy_hex:
      name: TCL AC Energy Hex
    extended_status_hex:
      name: TCL AC Extended Status Hex
    energy_sample:
      name: TCL AC Energy Sample
    report_ticks:
      name: TCL AC Report Ticks

button:
  - platform: template
    name: TCL AC Query Diagnostics
    on_press:
      - climate.tclac.query_diagnostics: tcl_ac
```

The action waits for the next regular `04` poll and a valid reply, then
sends `BB 00 01 0A 03 05 00 00 B6` after 180 ms. Only if `extended_status_hex`
is configured and `0A` replies does it send `BB 00 01 09 02 05 00 B4` about
190 ms later. No automatic retries or counter acknowledgements. A control
command, invalid reply or timeout cancels the sequence. A silent unit leaves
previous readings unchanged; verify the exchange in the UART log. Some
models may not support these queries. This is not tested on the TAC-09 yet.

For `0x0A`, `energy_sample` decodes the six packed decimal byte pairs as
`11 10 9 . 8 21 20` and `report_ticks` returns bytes 22–23 as a little-endian
integer. No data flag (byte 7 bit 3 clear) means unknown, not zero. Invalid
BCD also gives an unknown energy value. [AC-hack](https://github.com/adaasch/AC-hack#0x0a-diagnostics-energy)
observed outdoor kWh and roughly two-minute ticks, but [Pioneer captures](https://github.com/squidpickles/tuya-serial/blob/61e7653/tuya-response.ksy#L120-L158)
show statistics followed by a clearing acknowledgement. Do **not** sum samples,
interpret ticks as starts or confirmed runtime, or use these as HA Energy totals.
`0x09` is kept raw: all 31 Pioneer replies were identical. The possible
humidity field (bytes 28–29) was always zero. This does not establish an
installed humidity sensor. See [the extended reply tests](tests/test_diagnostics.cpp)
for packet examples and the no-acknowledgement query sequence.

### Louver select entities

The optional `select:` platform adds one dropdown entity per axis. Each has a
`Swing` option plus the fixed vane positions. Picking `Swing` re-enables that
axis on the climate entity's `swing_mode`; picking a fixed position clears it.
Changing `swing_mode` on the climate entity keeps the selects in sync.

```yaml
select:
  - platform: tclac
    tclac_id: ac            # id: of the climate entity
    vertical_louver:
      name: "TCL AC Vertical Louver"
    horizontal_louver:
      name: "TCL AC Horizontal Louver"
```

| Key | Options |
| --- | --- |
| `vertical_louver` | `Swing`, `Max up`, `Up`, `Center`, `Down`, `Max down` |
| `horizontal_louver` | `Swing`, `Max left`, `Left`, `Center`, `Right`, `Max right` |

The selects reflect the last command, persisted with the two swing ranges
across reboots. The optional louver status text sensors are separate readbacks:
byte 10 selects fixed position (bits 0–2) or swing range (bits 3–5) in bytes
51 and 52. Unsupported codes report `Unknown` and never overwrite saved settings.

### Beeper / display switches

The optional `switch:` platform exposes the AC beeper and front-panel display as
runtime toggles. The climate `beeper` / `show_display` options stay as the boot
defaults; the switches let you change them from HA afterwards.

```yaml
switch:
  - platform: tclac
    tclac_id: ac            # id: of the climate entity
    beeper:
      name: "TCL AC Beeper"
    display:
      name: "TCL AC Display"
```

`beeper` is optimistic (the AC never reports it back). `display` is synced from
the status frame, so it follows changes made with the physical remote.

### Automation actions

```yaml
# Beeper
- climate.tclac.beeper_on:
- climate.tclac.beeper_off:

# Display
- climate.tclac.display_on:
- climate.tclac.display_off:

# Louver position at runtime
- climate.tclac.set_vertical_airflow:
    vertical_airflow: DOWN
- climate.tclac.set_horizontal_airflow:
    horizontal_airflow: CENTER
- climate.tclac.set_vertical_swing_direction:
    vertical_swing_mode: UP_DOWN
- climate.tclac.set_horizontal_swing_direction:
    horizontal_swing_mode: LEFT_RIGHT
```

---

## Credits

Protocol reverse engineering and original implementation: [@I-am-nightingale](https://github.com/I-am-nightingale/tclac), [@xaxexa](https://github.com/xaxexa), [@junkfix](https://github.com/junkfix).

@Anaximelis identified the compressor fields on a TAC-12CHSD/HCI in
[sorz2122/tclac#1](https://github.com/sorz2122/tclac/pull/1). Additional references:

- [kralonur's original TCL module analysis](https://github.com/kralonur/tcl-ac-original-module-esphome/blob/main/docs/REVERSE_ENGINEERING.md) and [AC-hack](https://github.com/adaasch/AC-hack) for temperature packing and louver feedback.
- [georg90's telemetry measurements](https://github.com/georg90/tclac#telemetrie-sensoren) and [E-t0m's frequency measurements](https://github.com/E-t0m/esphome-local-ac-control#tcl-compressor-frequency-and-estimated-power) for coil, fan and compressor fields.
- [I-am-nightingale/tclac#30](https://github.com/I-am-nightingale/tclac/issues/30) for the outdoor operating status in byte 40.
