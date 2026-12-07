"""Web login that can be changed at run time, with a forced change from the default.

The web server's digest login starts as the default (admin/admin) and the web
UI shows nothing but a set-password page until it is changed. With
`setup_window_id`, the default is accepted only while that window is open. The new login is
kept in flash; a factory reset restores the default. Needs `web_server` with
`auth: type: digest`, whose username and password this replaces at boot.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import binary_sensor, web_server
from esphome.components.device_key import DeviceKey
from esphome.components.setup_window import SetupWindow
from esphome.const import (
    CONF_AUTH,
    CONF_ID,
    CONF_TYPE,
    CONF_WEB_SERVER_ID,
    DEVICE_CLASS_PROBLEM,
    ENTITY_CATEGORY_DIAGNOSTIC,
)

CODEOWNERS = ["@romkey"]
DEPENDENCIES = ["web_server", "web_server_base", "json"]
AUTO_LOAD = ["binary_sensor"]

web_admin_ns = cg.esphome_ns.namespace("web_admin")
WebAdmin = web_admin_ns.class_("WebAdmin", cg.Component)

CONF_DEFAULT_USERNAME = "default_username"
CONF_DEFAULT_PASSWORD = "default_password"
CONF_DEFAULT_PASSWORD_SENSOR = "default_password_sensor"
CONF_SETUP_WINDOW_ID = "setup_window_id"
CONF_DEVICE_KEY_ID = "device_key_id"

CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(WebAdmin),
            cv.GenerateID(CONF_WEB_SERVER_ID): cv.use_id(web_server.WebServer),
            cv.Optional(CONF_DEFAULT_USERNAME, default="admin"): cv.All(
                cv.string, cv.Length(min=1, max=32)
            ),
            cv.Optional(CONF_DEFAULT_PASSWORD, default="admin"): cv.sensitive(
                cv.All(cv.string, cv.Length(min=1, max=64))
            ),
            # With a setup_window, the default login works only while it's open.
            cv.Optional(CONF_SETUP_WINDOW_ID): cv.use_id(SetupWindow),
            # Show this device key's API key to the logged-in admin.
            cv.Optional(CONF_DEVICE_KEY_ID): cv.use_id(DeviceKey),
            cv.Optional(
                CONF_DEFAULT_PASSWORD_SENSOR
            ): binary_sensor.binary_sensor_schema(
                device_class=DEVICE_CLASS_PROBLEM,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on_esp32,
)


def _final_validate(config):
    web = fv.full_config.get().get("web_server", {})
    auth = web.get(CONF_AUTH)
    if auth is None:
        raise cv.Invalid(
            "web_admin needs web_server: auth: so the web UI asks for a login"
        )
    if auth.get(CONF_TYPE) != "digest":
        raise cv.Invalid(
            "web_admin needs web_server: auth: type: digest; basic auth sends the "
            "password with every request"
        )
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    web = await cg.get_variable(config[CONF_WEB_SERVER_ID])
    cg.add(var.set_web_server(web))
    cg.add(var.set_default_username(config[CONF_DEFAULT_USERNAME]))
    cg.add(var.set_default_password(config[CONF_DEFAULT_PASSWORD]))
    if window_id := config.get(CONF_SETUP_WINDOW_ID):
        window = await cg.get_variable(window_id)
        cg.add(var.set_setup_window(window))
    if key_id := config.get(CONF_DEVICE_KEY_ID):
        key = await cg.get_variable(key_id)
        cg.add(var.set_device_key(key))
    if sensor_config := config.get(CONF_DEFAULT_PASSWORD_SENSOR):
        sens = await binary_sensor.new_binary_sensor(sensor_config)
        cg.add(var.set_default_password_sensor(sens))
