"""Clock-and-data (ABA Track 2) card reader on two GPIOs.

HID readers wired for clock-and-data use the Wiegand terminals: DATA on the
Data0/Data (green) wire and CLOCK on the Data1/Clock (white) wire (HID ProxPro
installation guide 5355-900 Rev N.1, section 3.1). A bit is read on each
falling clock edge; a low data line is a one (MagTek 99875148, section 1).
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation, pins
from esphome.const import CONF_ID, CONF_ON_TAG, CONF_TRIGGER_ID

CODEOWNERS = ["@romkey"]
MULTI_CONF = True

clock_data_ns = cg.esphome_ns.namespace("clock_data")
ClockData = clock_data_ns.class_("ClockData", cg.Component)
ClockDataTagTrigger = clock_data_ns.class_(
    "ClockDataTagTrigger", automation.Trigger.template(cg.std_string)
)
ClockDataRawTrigger = clock_data_ns.class_(
    "ClockDataRawTrigger", automation.Trigger.template(cg.std_string)
)

CONF_DATA_PIN = "data_pin"
CONF_CLOCK_PIN = "clock_pin"
CONF_FRAME_TIMEOUT = "frame_timeout"
CONF_MIN_BITS = "min_bits"
CONF_ON_RAW = "on_raw"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(ClockData),
        cv.Required(CONF_DATA_PIN): pins.internal_gpio_input_pin_schema,
        cv.Required(CONF_CLOCK_PIN): pins.internal_gpio_input_pin_schema,
        # HID ProxPro default bit time is 1.5 ms (5355-900 Rev N.1, section
        # 8.5); 25 ms of silence is over 16 bit times.
        cv.Optional(
            CONF_FRAME_TIMEOUT, default="25ms"
        ): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_MIN_BITS, default=10): cv.int_range(min=1, max=512),
        cv.Optional(CONF_ON_TAG): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(ClockDataTagTrigger)}
        ),
        cv.Optional(CONF_ON_RAW): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(ClockDataRawTrigger)}
        ),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    data_pin = await cg.gpio_pin_expression(config[CONF_DATA_PIN])
    cg.add(var.set_data_pin(data_pin))
    clock_pin = await cg.gpio_pin_expression(config[CONF_CLOCK_PIN])
    cg.add(var.set_clock_pin(clock_pin))
    cg.add(var.set_frame_timeout(config[CONF_FRAME_TIMEOUT].total_milliseconds))
    cg.add(var.set_min_bits(config[CONF_MIN_BITS]))

    for conf in config.get(CONF_ON_TAG, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID])
        cg.add(var.register_tag_trigger(trigger))
        await automation.build_automation(trigger, [(cg.std_string, "x")], conf)

    for conf in config.get(CONF_ON_RAW, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID])
        cg.add(var.register_raw_trigger(trigger))
        await automation.build_automation(trigger, [(cg.std_string, "x")], conf)
