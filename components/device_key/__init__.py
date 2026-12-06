"""The device's own API encryption key, generated on the device.

With `api: encryption:` and no `key:`, ESPHome accepts a key from the first
client that sets one. This component closes that gap: on first boot it makes
a random key with the hardware RNG and saves it as the API key. The logged-in
admin sees it at /admin (web_admin `device_key_id`) and enters it in Home
Assistant. It also makes OTA uploads require encryption with that key
(`esphome upload --prompt-ota-key`); ESPHome's own config can't express that
for a run-time key, so this sets USE_OTA_ENCRYPTION_REQUIRED itself.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.const import CONF_ENCRYPTION, CONF_ID, CONF_PLATFORM

CODEOWNERS = ["@romkey"]
DEPENDENCIES = ["api"]

device_key_ns = cg.esphome_ns.namespace("device_key")
DeviceKey = device_key_ns.class_("DeviceKey", cg.Component)

CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(DeviceKey),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on_esp32,
)


def _final_validate(config):
    full = fv.full_config.get()
    if CONF_ENCRYPTION not in (full.get("api") or {}):
        raise cv.Invalid("device_key needs `api: encryption:`")
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add_define("USE_DEVICE_KEY")
    from esphome.core import CORE

    ota = CORE.config.get("ota") or []
    if any(conf.get(CONF_PLATFORM) == "esphome" for conf in ota):
        # Refuse unencrypted uploads. ESPHome sets this only for `ota:
        # encryption:`, which it rejects with a key set at run time.
        cg.add_define("USE_OTA_ENCRYPTION_REQUIRED")
