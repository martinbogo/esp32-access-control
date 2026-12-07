"""Setup window: when the device can be set up.

While open, the Wi-Fi fallback hotspot (and captive portal) may start and
web_admin accepts the default login. It never closes before the device has
joined a network during this boot; after that it lasts `timeout` from boot or
from joining, whichever is later, and closing it turns the fallback hotspot
off. Only a power-up or a reset from the button or USB opens it again, so a
restart the device does itself (e.g. Wi-Fi reboot timeout) doesn't. Used
instead of ESPHome's `provisioning:`, whose window closes only on an
unprovisioned device and leaves a provisioned one's hotspot available.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_TIMEOUT

CODEOWNERS = ["@romkey"]
DEPENDENCIES = ["wifi"]

setup_window_ns = cg.esphome_ns.namespace("setup_window")
SetupWindow = setup_window_ns.class_("SetupWindow", cg.Component)

CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(SetupWindow),
            cv.Optional(
                CONF_TIMEOUT, default="15min"
            ): cv.positive_not_null_time_period,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    # Reads the ESP32 reset reason.
    cv.only_on_esp32,
)


async def to_code(config):
    cg.add_define("USE_SETUP_WINDOW")
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_timeout(config[CONF_TIMEOUT].total_milliseconds))
