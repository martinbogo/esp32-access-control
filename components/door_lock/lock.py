"""Door lock: drives a strike, maglock or relay, with door sensor, exit button and schedule.

The lock type, unlock time, sensor and exit button behaviour and the schedule
are settings kept in flash and changed from the admin panel; the YAML gives
the outputs, the optional door sensor and exit button, and the defaults.
Shows up in Home Assistant as a lock.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor, lock, output
from esphome.const import CONF_OUTPUT

from . import DoorLock

DEPENDENCIES = ["lock"]

CONF_OUTPUT_2 = "output_2"
CONF_DOOR_SENSOR = "door_sensor"
CONF_EXIT_BUTTON = "exit_button"
CONF_LOCK_TYPE = "lock_type"
CONF_UNLOCK_TIME = "unlock_time"
CONF_ACCESS_LOG_ID = "access_log_id"
CONF_OUTPUT_COUNT = "output_count"

LOCK_TYPES = {
    "strike_fail_secure": 0,
    "strike_fail_safe": 1,
    "maglock": 2,
    "pulse": 3,
}

CONFIG_SCHEMA = cv.All(
    lock.lock_schema(DoorLock)
    .extend(
        {
            cv.Required(CONF_OUTPUT): cv.use_id(output.BinaryOutput),
            # A second relay switched with the first (e.g. a second leaf).
            cv.Optional(CONF_OUTPUT_2): cv.use_id(output.BinaryOutput),
            # 1 ignores output_2, so a package can declare it either way.
            cv.Optional(CONF_OUTPUT_COUNT, default=2): cv.int_range(min=1, max=2),
            cv.Optional(CONF_DOOR_SENSOR): cv.use_id(binary_sensor.BinarySensor),
            cv.Optional(CONF_EXIT_BUTTON): cv.use_id(binary_sensor.BinarySensor),
            # Defaults until changed from the admin panel.
            cv.Optional(CONF_LOCK_TYPE, default="strike_fail_secure"): cv.enum(
                LOCK_TYPES, lower=True
            ),
            cv.Optional(CONF_UNLOCK_TIME, default="3s"): cv.All(
                # Rounded to whole seconds; ms accepted for door_relay_pulse_ms.
                cv.positive_time_period_milliseconds,
                cv.Range(min=cv.TimePeriod(seconds=1), max=cv.TimePeriod(seconds=600)),
            ),
            cv.Optional(CONF_ACCESS_LOG_ID): cv.use_id(
                cg.esphome_ns.namespace("access_log").class_("AccessLog")
            ),
        }
    )
    .extend(cv.COMPONENT_SCHEMA),
)


async def to_code(config):
    var = await lock.new_lock(config)
    await cg.register_component(var, config)
    out = await cg.get_variable(config[CONF_OUTPUT])
    cg.add(var.set_output(out))
    if CONF_OUTPUT_2 in config and config[CONF_OUTPUT_COUNT] == 2:
        cg.add(var.set_output_2(await cg.get_variable(config[CONF_OUTPUT_2])))
    if CONF_DOOR_SENSOR in config:
        cg.add(var.set_door_sensor(await cg.get_variable(config[CONF_DOOR_SENSOR])))
    if CONF_EXIT_BUTTON in config:
        cg.add(var.set_exit_button(await cg.get_variable(config[CONF_EXIT_BUTTON])))
    cg.add(var.set_default_lock_type(config[CONF_LOCK_TYPE]))
    cg.add(
        var.set_default_unlock_s(
            max(1, round(config[CONF_UNLOCK_TIME].total_milliseconds / 1000))
        )
    )
    if CONF_ACCESS_LOG_ID in config:
        cg.add(var.set_access_log(await cg.get_variable(config[CONF_ACCESS_LOG_ID])))
