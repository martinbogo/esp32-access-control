"""Setup window: how long after power-up the device can be set up.

While open, the Wi-Fi fallback hotspot (and captive portal) may start and
web_admin accepts the default login. A device with no Wi-Fi network stays open
until it has one; after that the window lasts `timeout` from boot, or from
first joining a network, and closing it turns the fallback hotspot off until
restart. Used instead of ESPHome's `provisioning:`, whose window closes only on
an unprovisioned device and leaves a provisioned one's hotspot available.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_TIMEOUT

CODEOWNERS = ["@romkey"]
DEPENDENCIES = ["wifi"]

setup_window_ns = cg.esphome_ns.namespace("setup_window")
SetupWindow = setup_window_ns.class_("SetupWindow", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(SetupWindow),
        cv.Optional(CONF_TIMEOUT, default="15min"): cv.positive_not_null_time_period,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    cg.add_define("USE_SETUP_WINDOW")
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_timeout(config[CONF_TIMEOUT].total_milliseconds))
