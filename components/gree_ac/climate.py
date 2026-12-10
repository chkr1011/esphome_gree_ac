from esphome.const import (
    CONF_ID,
    CONF_NAME,
    CONF_ICON,
    CONF_ENTITY_CATEGORY,
    ENTITY_CATEGORY_DIAGNOSTIC,
    UNIT_CELSIUS,
    DEVICE_CLASS_TEMPERATURE,
    STATE_CLASS_MEASUREMENT,
)
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import uart, climate, sensor, select, switch, text_sensor, button

AUTO_LOAD = ["switch", "sensor", "select", "text_sensor", "button"]
DEPENDENCIES = ["uart"]

gree_ac_ns = cg.esphome_ns.namespace("gree_ac")
GreeAC = gree_ac_ns.class_(
    "GreeAC", cg.Component, uart.UARTDevice, climate.Climate
)
gree_ac_cnt_ns = gree_ac_ns.namespace("CNT")
GreeACCNT = gree_ac_cnt_ns.class_("GreeACCNT", GreeAC, cg.Component)

GreeACSwitch = gree_ac_ns.class_(
    "GreeACSwitch", switch.Switch, cg.Component
)
GreeACSelect = gree_ac_ns.class_(
    "GreeACSelect", select.Select, cg.Component
)
GreeACButton = gree_ac_ns.class_(
    "GreeACButton", button.Button, cg.Component
)


CONF_HORIZONTAL_SWING_SELECT    = "horizontal_swing_select"
CONF_VERTICAL_SWING_SELECT      = "vertical_swing_select"
CONF_DISPLAY_SELECT             = "display_select"
CONF_DISPLAY_UNIT_SELECT        = "display_unit_select"
CONF_LIGHT_SELECT               = "light_select"

CONF_SHOW_ACTUAL_TEMP_BUTTON    = "show_actual_temperature_button"

CONF_IONIZER_SWITCH             = "ionizer_switch"
CONF_BEEPER_SWITCH              = "beeper_switch"
CONF_SLEEP_SWITCH               = "sleep_switch"
CONF_XFAN_SWITCH                = "xfan_switch"
CONF_POWERSAVE_SWITCH           = "powersave_switch"
CONF_TURBO_SWITCH               = "turbo_switch"
CONF_IFEEL_SWITCH               = "ifeel_switch"
CONF_ENABLE_TX_SWITCH           = "enable_tx_switch"
CONF_DUMP_PACKETS_SWITCH        = "dump_packets_switch"

CONF_QUIET_SELECT               = "quiet_select"

CONF_MODEL_ID_TEXT_SENSOR               = "model_id_text_sensor"

CONF_IFEEL_TEMPERATURE_SENSOR           = "ifeel_temperature_sensor"

CONF_INDOOR_RAW_TEMP_SENSOR             = "indoor_raw_temperature_sensor"
CONF_INDOOR_EVAPORATOR_TEMP_SENSOR      = "indoor_evaporator_temperature_sensor"
CONF_OUTDOOR_TEMP_SENSOR                = "outdoor_temperature_sensor"
CONF_OUTDOOR_COIL_TEMP_SENSOR           = "outdoor_coil_temperature_sensor"
CONF_COMPRESSOR_DISCHARGE_TEMP_SENSOR   = "compressor_discharge_temperature_sensor"
CONF_IFEEL_REPORTED_TEMP_SENSOR         = "ifeel_reported_temperature_sensor"

QUIET_OPTIONS = [
    "Off",
    "On",
    "Auto",
]

LIGHT_OPTIONS = [
    "Off",
    "On",
    "Auto",
]

HORIZONTAL_SWING_OPTIONS = [
    "Off",
    "Swing - Full",
    "Constant - Left",
    "Constant - Mid-Left",
    "Constant - Middle",
    "Constant - Mid-Right",
    "Constant - Right",
]


VERTICAL_SWING_OPTIONS = [
    "Off",
    "Swing - Full",
    "Swing - Down",
    "Swing - Mid-Down",
    "Swing - Middle",
    "Swing - Mid-Up",
    "Swing - Up",
    "Constant - Down",
    "Constant - Mid-Down",
    "Constant - Middle",
    "Constant - Mid-Up",
    "Constant - Up",
]

DISPLAY_OPTIONS = [
    "Set temperature",
    "Actual temperature",
]

DISPLAY_UNIT_OPTIONS = [
    "C",
    "F",
]

SCHEMA = climate.climate_schema(climate.Climate).extend(
    {
        cv.Optional(CONF_NAME, default="Thermostat"): cv.string_strict,
        cv.Optional(CONF_IFEEL_TEMPERATURE_SENSOR): cv.use_id(sensor.Sensor),
        cv.GenerateID(CONF_HORIZONTAL_SWING_SELECT): cv.declare_id(GreeACSelect),
        cv.GenerateID(CONF_VERTICAL_SWING_SELECT): cv.declare_id(GreeACSelect),
        cv.GenerateID(CONF_DISPLAY_SELECT): cv.declare_id(GreeACSelect),
        cv.GenerateID(CONF_SHOW_ACTUAL_TEMP_BUTTON): cv.declare_id(GreeACButton),
        cv.GenerateID(CONF_DISPLAY_UNIT_SELECT): cv.declare_id(GreeACSelect),
        cv.GenerateID(CONF_LIGHT_SELECT): cv.declare_id(GreeACSelect),
        cv.GenerateID(CONF_IONIZER_SWITCH): cv.declare_id(GreeACSwitch),
        cv.GenerateID(CONF_BEEPER_SWITCH): cv.declare_id(GreeACSwitch),
        cv.GenerateID(CONF_SLEEP_SWITCH): cv.declare_id(GreeACSwitch),
        cv.GenerateID(CONF_XFAN_SWITCH): cv.declare_id(GreeACSwitch),
        cv.GenerateID(CONF_POWERSAVE_SWITCH): cv.declare_id(GreeACSwitch),
        cv.GenerateID(CONF_TURBO_SWITCH): cv.declare_id(GreeACSwitch),
        cv.GenerateID(CONF_IFEEL_SWITCH): cv.declare_id(GreeACSwitch),
        cv.GenerateID(CONF_ENABLE_TX_SWITCH): cv.declare_id(GreeACSwitch),
        cv.GenerateID(CONF_DUMP_PACKETS_SWITCH): cv.declare_id(GreeACSwitch),
        cv.GenerateID(CONF_QUIET_SELECT): cv.declare_id(GreeACSelect),
        cv.GenerateID(CONF_MODEL_ID_TEXT_SENSOR): cv.declare_id(text_sensor.TextSensor),
        cv.GenerateID(CONF_INDOOR_RAW_TEMP_SENSOR): cv.declare_id(sensor.Sensor),
        cv.GenerateID(CONF_INDOOR_EVAPORATOR_TEMP_SENSOR): cv.declare_id(sensor.Sensor),
        cv.GenerateID(CONF_OUTDOOR_TEMP_SENSOR): cv.declare_id(sensor.Sensor),
        cv.GenerateID(CONF_OUTDOOR_COIL_TEMP_SENSOR): cv.declare_id(sensor.Sensor),
        cv.GenerateID(CONF_COMPRESSOR_DISCHARGE_TEMP_SENSOR): cv.declare_id(sensor.Sensor),
        cv.GenerateID(CONF_IFEEL_REPORTED_TEMP_SENSOR): cv.declare_id(sensor.Sensor),
    }
).extend(uart.UART_DEVICE_SCHEMA)

CONFIG_SCHEMA = cv.All(
    SCHEMA.extend(
        {
            cv.GenerateID(): cv.declare_id(GreeACCNT),
        }
    ),
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await climate.register_climate(var, config)
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)

    selects = [
        (
            CONF_HORIZONTAL_SWING_SELECT,
            "Horizontal swing",
            HORIZONTAL_SWING_OPTIONS,
            "set_horizontal_swing_select",
            "mdi:arrow-expand-horizontal",
        ),
        (
            CONF_VERTICAL_SWING_SELECT,
            "Vertical swing",
            VERTICAL_SWING_OPTIONS,
            "set_vertical_swing_select",
            "mdi:arrow-expand-vertical",
        ),
        (
            CONF_DISPLAY_SELECT,
            "Display mode",
            DISPLAY_OPTIONS,
            "set_display_select",
            "mdi:wrench-cog",
        ),
        (
            CONF_DISPLAY_UNIT_SELECT,
            "Display unit",
            DISPLAY_UNIT_OPTIONS,
            "set_display_unit_select",
            "mdi:wrench-cog",
        ),
        (
            CONF_QUIET_SELECT,
            "Quiet",
            QUIET_OPTIONS,
            "set_quiet_select",
            "mdi:headphones",
        ),
        (
            CONF_LIGHT_SELECT,
            "Light",
            LIGHT_OPTIONS,
            "set_light_select",
            "mdi:lightbulb-on-outline",
        ),
    ]

    for conf_key, name, options, setter, icon in selects:
        sel_id = config[conf_key]
        sel_conf = select.select_schema(GreeACSelect)(
            {CONF_ID: sel_id, CONF_NAME: name, CONF_ICON: icon}
        )
        sel_var = await select.new_select(sel_conf, options=options)
        await cg.register_component(sel_var, sel_conf)
        cg.add(getattr(var, setter)(sel_var))

    switches = [
        (CONF_IONIZER_SWITCH, "Ionizer", "set_ionizer_switch", "mdi:pine-tree"),
        (CONF_BEEPER_SWITCH, "Beeper", "set_beeper_switch", "mdi:bell-ring"),
        (CONF_SLEEP_SWITCH, "Sleep", "set_sleep_switch", "mdi:power-sleep"),
        (CONF_XFAN_SWITCH, "X-Fan", "set_xfan_switch", "mdi:fan"),
        (CONF_POWERSAVE_SWITCH, "Powersave", "set_powersave_switch", "mdi:leaf"),
        (CONF_TURBO_SWITCH, "Turbo", "set_turbo_switch", "mdi:car-turbocharger"),
        (CONF_IFEEL_SWITCH, "I-Feel", "set_ifeel_switch", "mdi:information-variant"),
        (CONF_ENABLE_TX_SWITCH, "Enable TX", "set_enable_tx_switch", "mdi:email-arrow-right"),
        (CONF_DUMP_PACKETS_SWITCH, "Dump packets", "set_dump_packets_switch", "mdi:details"),
    ]

    for conf_key, name, setter, icon in switches:
        sw_id = config[conf_key]
        sw_conf = {
            CONF_ID: sw_id,
            CONF_NAME: name,
            CONF_ICON: icon,
        }
        if conf_key in [CONF_ENABLE_TX_SWITCH, CONF_DUMP_PACKETS_SWITCH]:
            sw_conf[CONF_ENTITY_CATEGORY] = ENTITY_CATEGORY_DIAGNOSTIC

        sw_conf = switch.switch_schema(GreeACSwitch)(sw_conf)
        sw_var = await switch.new_switch(sw_conf)
        await cg.register_component(sw_var, sw_conf)
        cg.add(getattr(var, setter)(sw_var))

    btn_conf = button.button_schema(
        GreeACButton,
        icon="mdi:thermometer-lines",
    )({CONF_ID: config[CONF_SHOW_ACTUAL_TEMP_BUTTON], CONF_NAME: "Show actual temperature"})
    btn_var = await button.new_button(btn_conf)
    await cg.register_component(btn_var, btn_conf)
    cg.add(var.set_show_actual_temperature_button(btn_var))

    ts_id = config[CONF_MODEL_ID_TEXT_SENSOR]
    ts_conf = text_sensor.text_sensor_schema(
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        icon="mdi:information-outline",
    )({CONF_ID: ts_id, CONF_NAME: "Model ID"})
    ts_var = await text_sensor.new_text_sensor(ts_conf)
    cg.add(var.set_model_id_text_sensor(ts_var))

    sensors = [
        (
            CONF_INDOOR_RAW_TEMP_SENSOR,
            "Indoor raw temperature",
            "set_indoor_raw_temperature_sensor",
            UNIT_CELSIUS,
            1,
            DEVICE_CLASS_TEMPERATURE,
            "mdi:thermometer",
            ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        (
            CONF_INDOOR_EVAPORATOR_TEMP_SENSOR,
            "Indoor evaporator temperature",
            "set_indoor_evaporator_temperature_sensor",
            UNIT_CELSIUS,
            1,
            DEVICE_CLASS_TEMPERATURE,
            "mdi:coolant-temperature",
            ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        (
            CONF_OUTDOOR_TEMP_SENSOR,
            "Outdoor temperature",
            "set_outdoor_temperature_sensor",
            UNIT_CELSIUS,
            0,
            DEVICE_CLASS_TEMPERATURE,
            "mdi:thermometer",
            None,
        ),
        (
            CONF_OUTDOOR_COIL_TEMP_SENSOR,
            "Outdoor coil temperature",
            "set_outdoor_coil_temperature_sensor",
            UNIT_CELSIUS,
            0,
            DEVICE_CLASS_TEMPERATURE,
            "mdi:coolant-temperature",
            ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        (
            CONF_COMPRESSOR_DISCHARGE_TEMP_SENSOR,
            "Compressor discharge temperature",
            "set_compressor_discharge_temperature_sensor",
            UNIT_CELSIUS,
            0,
            DEVICE_CLASS_TEMPERATURE,
            "mdi:thermometer-high",
            ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        (
            CONF_IFEEL_REPORTED_TEMP_SENSOR,
            "I-Feel temperature",
            "set_ifeel_temperature_sensor",
            UNIT_CELSIUS,
            0,
            DEVICE_CLASS_TEMPERATURE,
            "mdi:thermometer-check",
            ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    ]

    for conf_key, name, setter, unit, decimals, device_class, icon, category in sensors:
        schema_kwargs = {
            "unit_of_measurement": unit,
            "accuracy_decimals": decimals,
            "device_class": device_class,
            "state_class": STATE_CLASS_MEASUREMENT,
            "icon": icon,
        }
        if category is not None:
            schema_kwargs["entity_category"] = category

        s_conf = sensor.sensor_schema(**schema_kwargs)(
            {CONF_ID: config[conf_key], CONF_NAME: name}
        )
        s_var = await sensor.new_sensor(s_conf)
        cg.add(getattr(var, setter)(s_var))

    if CONF_IFEEL_TEMPERATURE_SENSOR in config:
        ext_sensor = await cg.get_variable(config[CONF_IFEEL_TEMPERATURE_SENSOR])
        cg.add(var.set_ifeel_external_temperature_sensor(ext_sensor))
