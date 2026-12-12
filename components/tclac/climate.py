import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import binary_sensor, climate, sensor, text_sensor, uart
from esphome.const import (
    CONF_ID,
    CONF_BEEPER,
    CONF_VISUAL,
    CONF_MAX_TEMPERATURE,
    CONF_MIN_TEMPERATURE,
    CONF_SUPPORTED_MODES,
    CONF_TEMPERATURE_STEP,
    CONF_SUPPORTED_PRESETS,
    CONF_TARGET_TEMPERATURE,
    CONF_SUPPORTED_FAN_MODES,
    CONF_SUPPORTED_SWING_MODES,
)
from esphome.components.climate import (
    ClimateMode,
    ClimatePreset,
    ClimateSwingMode,
    CONF_CURRENT_TEMPERATURE,
)

from . import (
    tclac_ns,
    TclacClimate,
    AirflowVerticalDirection,
    AirflowHorizontalDirection,
    AIRFLOW_VERTICAL_DIRECTION_OPTIONS,
    AIRFLOW_HORIZONTAL_DIRECTION_OPTIONS,
)

AUTO_LOAD = ["binary_sensor", "climate", "sensor", "text_sensor"]
DEPENDENCIES = ["climate", "uart"]
FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    "tclac", baud_rate=9600, require_rx=True, require_tx=True,
    data_bits=8, parity="EVEN", stop_bits=1,
)

TCLAC_MIN_TEMPERATURE = 16.0
TCLAC_MAX_TEMPERATURE = 31.0
CONF_HALF_DEGREE_SETPOINTS = "half_degree_setpoints"
TCLAC_CURRENT_TEMPERATURE_STEP = 0.1

CONF_DISPLAY = "show_display"
CONF_VERTICAL_AIRFLOW = "vertical_airflow"
CONF_HORIZONTAL_AIRFLOW = "horizontal_airflow"
CONF_VERTICAL_SWING_MODE = "vertical_swing_mode"
CONF_HORIZONTAL_SWING_MODE = "horizontal_swing_mode"
CONF_COMPRESSOR_RUNNING = "compressor_running"


def temperature_schema(decimals=0):
    return sensor.sensor_schema(
        device_class="temperature",
        unit_of_measurement="°C",
        accuracy_decimals=decimals,
        state_class="measurement",
        entity_category="diagnostic",
    )


# Keys match the C++ SUB_*_SENSOR setters. Only create entities explicitly
# requested by the device configuration.
BINARY_SENSOR_SCHEMAS = {
    "defrost_candidate": binary_sensor.binary_sensor_schema(icon="mdi:snowflake-melt", entity_category="diagnostic"),
    "frost_protection": binary_sensor.binary_sensor_schema(icon="mdi:snowflake", entity_category="diagnostic"),
    "filter_blocked": binary_sensor.binary_sensor_schema(icon="mdi:air-filter", entity_category="diagnostic"),
    "filter_alarm_enabled": binary_sensor.binary_sensor_schema(icon="mdi:bell", entity_category="diagnostic"),
    "self_clean": binary_sensor.binary_sensor_schema(icon="mdi:spray-bottle", entity_category="diagnostic"),
    "soft_wind": binary_sensor.binary_sensor_schema(icon="mdi:weather-windy", entity_category="diagnostic"),
}

SENSOR_SCHEMAS = {
    "compressor_frequency": sensor.sensor_schema(
        unit_of_measurement="Hz", accuracy_decimals=0, state_class="measurement", icon="mdi:sine-wave",
    ),
    "indoor_coil_temperature": temperature_schema(decimals=1),
    "outdoor_temperature": temperature_schema(),
    "outdoor_coil_temperature": temperature_schema(),
    "discharge_temperature": temperature_schema(),
    "indoor_fan_speed": sensor.sensor_schema(
        accuracy_decimals=0, state_class="measurement", icon="mdi:fan", entity_category="diagnostic",
    ),
    "outdoor_fan_speed": sensor.sensor_schema(
        accuracy_decimals=0, state_class="measurement", icon="mdi:fan", entity_category="diagnostic",
    ),
    # Unverified interval/aggregate semantics: no energy device or state class.
    "energy_sample": sensor.sensor_schema(
        accuracy_decimals=6, icon="mdi:lightning-bolt", entity_category="diagnostic",
    ),
    "report_ticks": sensor.sensor_schema(
        accuracy_decimals=0, icon="mdi:counter", entity_category="diagnostic",
    ),
    "supply_voltage": sensor.sensor_schema(
        device_class="voltage", unit_of_measurement="V", accuracy_decimals=0,
        state_class="measurement", entity_category="diagnostic",
    ),
    "supply_current": sensor.sensor_schema(
        device_class="current", unit_of_measurement="A", accuracy_decimals=0,
        state_class="measurement", entity_category="diagnostic",
    ),
}

TEXT_SENSOR_SCHEMAS = {
    "generator_mode": text_sensor.text_sensor_schema(icon="mdi:transmission-tower", entity_category="diagnostic"),
    "outdoor_unit_status": text_sensor.text_sensor_schema(icon="mdi:heat-pump", entity_category="diagnostic"),
    "error_flags": text_sensor.text_sensor_schema(icon="mdi:alert-circle-outline", entity_category="diagnostic"),
    "error_codes": text_sensor.text_sensor_schema(icon="mdi:alert-circle", entity_category="diagnostic"),
    "vertical_louver_status": text_sensor.text_sensor_schema(icon="mdi:swap-vertical", entity_category="diagnostic"),
    "horizontal_louver_status": text_sensor.text_sensor_schema(icon="mdi:swap-horizontal", entity_category="diagnostic"),
    "diagnostic_hex": text_sensor.text_sensor_schema(icon="mdi:chip"),
    "energy_hex": text_sensor.text_sensor_schema(icon="mdi:chip", entity_category="diagnostic"),
    "extended_status_hex": text_sensor.text_sensor_schema(icon="mdi:chip", entity_category="diagnostic"),
}

SUPPORTED_FAN_MODES_OPTIONS = {
    "AUTO":    ClimateMode.CLIMATE_FAN_AUTO,
    "QUIET":   ClimateMode.CLIMATE_FAN_QUIET,
    "LOW":     ClimateMode.CLIMATE_FAN_LOW,
    "MIDDLE":  ClimateMode.CLIMATE_FAN_MIDDLE,
    "MEDIUM":  ClimateMode.CLIMATE_FAN_MEDIUM,
    "HIGH":    ClimateMode.CLIMATE_FAN_HIGH,
    "FOCUS":   ClimateMode.CLIMATE_FAN_FOCUS,
    "DIFFUSE": ClimateMode.CLIMATE_FAN_DIFFUSE,
}

SUPPORTED_SWING_MODES_OPTIONS = {
    "OFF":        ClimateSwingMode.CLIMATE_SWING_OFF,
    "VERTICAL":   ClimateSwingMode.CLIMATE_SWING_VERTICAL,
    "HORIZONTAL": ClimateSwingMode.CLIMATE_SWING_HORIZONTAL,
    "BOTH":       ClimateSwingMode.CLIMATE_SWING_BOTH,
}

SUPPORTED_CLIMATE_MODES_OPTIONS = {
    "OFF":      ClimateMode.CLIMATE_MODE_OFF,
    "AUTO":     ClimateMode.CLIMATE_MODE_AUTO,
    "COOL":     ClimateMode.CLIMATE_MODE_COOL,
    "HEAT":     ClimateMode.CLIMATE_MODE_HEAT,
    "DRY":      ClimateMode.CLIMATE_MODE_DRY,
    "FAN_ONLY": ClimateMode.CLIMATE_MODE_FAN_ONLY,
}

SUPPORTED_CLIMATE_PRESETS_OPTIONS = {
    "NONE":    ClimatePreset.CLIMATE_PRESET_NONE,
    "ECO":     ClimatePreset.CLIMATE_PRESET_ECO,
    "SLEEP":   ClimatePreset.CLIMATE_PRESET_SLEEP,
    "COMFORT": ClimatePreset.CLIMATE_PRESET_COMFORT,
}

VerticalSwingDirection = tclac_ns.enum("VerticalSwingDirection", True)
VERTICAL_SWING_DIRECTION_OPTIONS = {
    "UP_DOWN":  VerticalSwingDirection.UP_DOWN,
    "UPSIDE":   VerticalSwingDirection.UPSIDE,
    "DOWNSIDE": VerticalSwingDirection.DOWNSIDE,
}

HorizontalSwingDirection = tclac_ns.enum("HorizontalSwingDirection", True)
HORIZONTAL_SWING_DIRECTION_OPTIONS = {
    "LEFT_RIGHT": HorizontalSwingDirection.LEFT_RIGHT,
    "LEFTSIDE":   HorizontalSwingDirection.LEFTSIDE,
    "CENTER":     HorizontalSwingDirection.CENTER,
    "RIGHTSIDE":  HorizontalSwingDirection.RIGHTSIDE,
}


def validate_visual(config):
    visual = config.setdefault(CONF_VISUAL, {})
    min_temp = visual.setdefault(CONF_MIN_TEMPERATURE, TCLAC_MIN_TEMPERATURE)
    max_temp = visual.setdefault(CONF_MAX_TEMPERATURE, TCLAC_MAX_TEMPERATURE)
    if min_temp < TCLAC_MIN_TEMPERATURE:
        raise cv.Invalid(f"min_temperature {min_temp} is below AC minimum {TCLAC_MIN_TEMPERATURE}")
    if max_temp > TCLAC_MAX_TEMPERATURE:
        raise cv.Invalid(f"max_temperature {max_temp} exceeds AC maximum {TCLAC_MAX_TEMPERATURE}")
    visual.setdefault(CONF_TEMPERATURE_STEP, {
        CONF_TARGET_TEMPERATURE: 0.5 if config[CONF_HALF_DEGREE_SETPOINTS] else 1.0,
        CONF_CURRENT_TEMPERATURE: TCLAC_CURRENT_TEMPERATURE_STEP,
    })
    return config


CONFIG_SCHEMA = cv.All(
    climate.climate_schema(TclacClimate)
    .extend({
        cv.Optional(CONF_HALF_DEGREE_SETPOINTS, default=False): cv.boolean,
        cv.Optional(CONF_BEEPER,  default=False): cv.boolean,
        cv.Optional(CONF_DISPLAY, default=True):  cv.boolean,
        cv.Optional(CONF_VERTICAL_AIRFLOW,     default="CENTER"):     cv.ensure_list(cv.enum(AIRFLOW_VERTICAL_DIRECTION_OPTIONS,   upper=True)),
        cv.Optional(CONF_HORIZONTAL_AIRFLOW,   default="CENTER"):     cv.ensure_list(cv.enum(AIRFLOW_HORIZONTAL_DIRECTION_OPTIONS, upper=True)),
        cv.Optional(CONF_VERTICAL_SWING_MODE,  default="UP_DOWN"):    cv.ensure_list(cv.enum(VERTICAL_SWING_DIRECTION_OPTIONS,     upper=True)),
        cv.Optional(CONF_HORIZONTAL_SWING_MODE, default="LEFT_RIGHT"): cv.ensure_list(cv.enum(HORIZONTAL_SWING_DIRECTION_OPTIONS,  upper=True)),
        cv.Optional(CONF_SUPPORTED_PRESETS, default=["NONE", "ECO", "SLEEP", "COMFORT"]):
            cv.ensure_list(cv.enum(SUPPORTED_CLIMATE_PRESETS_OPTIONS, upper=True)),
        cv.Optional(CONF_SUPPORTED_SWING_MODES, default=["OFF", "VERTICAL", "HORIZONTAL", "BOTH"]):
            cv.ensure_list(cv.enum(SUPPORTED_SWING_MODES_OPTIONS, upper=True)),
        cv.Optional(CONF_SUPPORTED_MODES, default=["OFF", "AUTO", "COOL", "HEAT", "DRY", "FAN_ONLY"]):
            cv.ensure_list(cv.enum(SUPPORTED_CLIMATE_MODES_OPTIONS, upper=True)),
        cv.Optional(CONF_SUPPORTED_FAN_MODES, default=["AUTO", "QUIET", "LOW", "MIDDLE", "MEDIUM", "HIGH", "FOCUS", "DIFFUSE"]):
            cv.ensure_list(cv.enum(SUPPORTED_FAN_MODES_OPTIONS, upper=True)),
        cv.Optional(CONF_COMPRESSOR_RUNNING): binary_sensor.binary_sensor_schema(
            device_class="running",
        ),
        **{cv.Optional(key): schema for key, schema in BINARY_SENSOR_SCHEMAS.items()},
        **{cv.Optional(key): schema for key, schema in SENSOR_SCHEMAS.items()},
        **{cv.Optional(key): schema for key, schema in TEXT_SENSOR_SCHEMAS.items()},
    })
    .extend(uart.UART_DEVICE_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA),
    validate_visual,
)

QueryDiagnosticsAction = tclac_ns.class_("QueryDiagnosticsAction", automation.Action)
BeeperOnAction  = tclac_ns.class_("BeeperOnAction",  automation.Action)
BeeperOffAction = tclac_ns.class_("BeeperOffAction", automation.Action)
DisplayOnAction  = tclac_ns.class_("DisplayOnAction",  automation.Action)
DisplayOffAction = tclac_ns.class_("DisplayOffAction", automation.Action)
VerticalAirflowAction          = tclac_ns.class_("VerticalAirflowAction",          automation.Action)
HorizontalAirflowAction        = tclac_ns.class_("HorizontalAirflowAction",        automation.Action)
VerticalSwingDirectionAction   = tclac_ns.class_("VerticalSwingDirectionAction",   automation.Action)
HorizontalSwingDirectionAction = tclac_ns.class_("HorizontalSwingDirectionAction", automation.Action)

TCLAC_ACTION_BASE_SCHEMA = automation.maybe_simple_id({cv.GenerateID(CONF_ID): cv.use_id(TclacClimate)})


@automation.register_action("climate.tclac.query_diagnostics", QueryDiagnosticsAction, TCLAC_ACTION_BASE_SCHEMA, synchronous=True)
async def query_diagnostics_to_code(config, action_id, template_arg, args):
    paren = await cg.get_variable(config[CONF_ID])
    return cg.new_Pvariable(action_id, template_arg, paren)


@automation.register_action("climate.tclac.beeper_on",  BeeperOnAction,  TCLAC_ACTION_BASE_SCHEMA, synchronous=True)
@automation.register_action("climate.tclac.beeper_off", BeeperOffAction, TCLAC_ACTION_BASE_SCHEMA, synchronous=True)
async def beeper_action_to_code(config, action_id, template_arg, args):
    paren = await cg.get_variable(config[CONF_ID])
    return cg.new_Pvariable(action_id, template_arg, paren)


@automation.register_action("climate.tclac.display_on",  DisplayOnAction,  TCLAC_ACTION_BASE_SCHEMA, synchronous=True)
@automation.register_action("climate.tclac.display_off", DisplayOffAction, TCLAC_ACTION_BASE_SCHEMA, synchronous=True)
async def display_action_to_code(config, action_id, template_arg, args):
    paren = await cg.get_variable(config[CONF_ID])
    return cg.new_Pvariable(action_id, template_arg, paren)


@automation.register_action(
    "climate.tclac.set_vertical_airflow",
    VerticalAirflowAction,
    cv.Schema({
        cv.GenerateID(): cv.use_id(TclacClimate),
        cv.Required(CONF_VERTICAL_AIRFLOW): cv.templatable(cv.enum(AIRFLOW_VERTICAL_DIRECTION_OPTIONS, upper=True)),
    }),
    synchronous=True,
)
async def tclac_set_vertical_airflow_to_code(config, action_id, template_arg, args):
    paren = await cg.get_variable(config[CONF_ID])
    var = cg.new_Pvariable(action_id, template_arg, paren)
    template_ = await cg.templatable(config[CONF_VERTICAL_AIRFLOW], args, AirflowVerticalDirection)
    cg.add(var.set_direction(template_))
    return var


@automation.register_action(
    "climate.tclac.set_horizontal_airflow",
    HorizontalAirflowAction,
    cv.Schema({
        cv.GenerateID(): cv.use_id(TclacClimate),
        cv.Required(CONF_HORIZONTAL_AIRFLOW): cv.templatable(cv.enum(AIRFLOW_HORIZONTAL_DIRECTION_OPTIONS, upper=True)),
    }),
    synchronous=True,
)
async def tclac_set_horizontal_airflow_to_code(config, action_id, template_arg, args):
    paren = await cg.get_variable(config[CONF_ID])
    var = cg.new_Pvariable(action_id, template_arg, paren)
    template_ = await cg.templatable(config[CONF_HORIZONTAL_AIRFLOW], args, AirflowHorizontalDirection)
    cg.add(var.set_direction(template_))
    return var


@automation.register_action(
    "climate.tclac.set_vertical_swing_direction",
    VerticalSwingDirectionAction,
    cv.Schema({
        cv.GenerateID(): cv.use_id(TclacClimate),
        cv.Required(CONF_VERTICAL_SWING_MODE): cv.templatable(cv.enum(VERTICAL_SWING_DIRECTION_OPTIONS, upper=True)),
    }),
    synchronous=True,
)
async def tclac_set_vertical_swing_direction_to_code(config, action_id, template_arg, args):
    paren = await cg.get_variable(config[CONF_ID])
    var = cg.new_Pvariable(action_id, template_arg, paren)
    template_ = await cg.templatable(config[CONF_VERTICAL_SWING_MODE], args, VerticalSwingDirection)
    cg.add(var.set_direction(template_))
    return var


@automation.register_action(
    "climate.tclac.set_horizontal_swing_direction",
    HorizontalSwingDirectionAction,
    cv.Schema({
        cv.GenerateID(): cv.use_id(TclacClimate),
        cv.Required(CONF_HORIZONTAL_SWING_MODE): cv.templatable(cv.enum(HORIZONTAL_SWING_DIRECTION_OPTIONS, upper=True)),
    }),
    synchronous=True,
)
async def tclac_set_horizontal_swing_direction_to_code(config, action_id, template_arg, args):
    paren = await cg.get_variable(config[CONF_ID])
    var = cg.new_Pvariable(action_id, template_arg, paren)
    template_ = await cg.templatable(config[CONF_HORIZONTAL_SWING_MODE], args, HorizontalSwingDirection)
    cg.add(var.set_direction(template_))
    return var


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)
    await climate.register_climate(var, config)

    cg.add(var.set_half_degree_setpoints(config[CONF_HALF_DEGREE_SETPOINTS]))
    cg.add(var.set_beeper_state(config[CONF_BEEPER]))
    cg.add(var.set_display_state(config[CONF_DISPLAY]))
    cg.add(var.set_supported_modes(config[CONF_SUPPORTED_MODES]))
    cg.add(var.set_supported_presets(config[CONF_SUPPORTED_PRESETS]))
    cg.add(var.set_supported_fan_modes(config[CONF_SUPPORTED_FAN_MODES]))
    cg.add(var.set_supported_swing_modes(config[CONF_SUPPORTED_SWING_MODES]))
    cg.add(var.set_vertical_airflow(config[CONF_VERTICAL_AIRFLOW][0]))
    cg.add(var.set_horizontal_airflow(config[CONF_HORIZONTAL_AIRFLOW][0]))
    cg.add(var.set_vertical_swing_direction(config[CONF_VERTICAL_SWING_MODE][0]))
    cg.add(var.set_horizontal_swing_direction(config[CONF_HORIZONTAL_SWING_MODE][0]))

    if compressor_running := config.get(CONF_COMPRESSOR_RUNNING):
        sens = await binary_sensor.new_binary_sensor(compressor_running)
        cg.add(var.set_compressor_running_sensor(sens))
    for key in BINARY_SENSOR_SCHEMAS:
        if key in config:
            sens = await binary_sensor.new_binary_sensor(config[key])
            cg.add(getattr(var, f"set_{key}_binary_sensor")(sens))
    for key in SENSOR_SCHEMAS:
        if key in config:
            sens = await sensor.new_sensor(config[key])
            cg.add(getattr(var, f"set_{key}_sensor")(sens))
    for key in TEXT_SENSOR_SCHEMAS:
        if key in config:
            sens = await text_sensor.new_text_sensor(config[key])
            cg.add(getattr(var, f"set_{key}_text_sensor")(sens))
