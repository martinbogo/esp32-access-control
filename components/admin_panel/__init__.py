"""Admin panel at /admin, next to ESPHome's own page at /.

A page and a JSON API under /admin/api/, behind the web server's digest
login: status, event log (and CSV), readers and learn mode, door settings
and schedule, card list look-up, network, security and system. web_admin
keeps /admin until the default password has been changed.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import button, text
from esphome.const import CONF_ID

CODEOWNERS = ["@romkey"]
DEPENDENCIES = [
    "web_admin",
    "access_log",
    "lock",
    "access_db",
    "access_site",
    "access_syslog",
    "wifi",
    "json",
]

admin_panel_ns = cg.esphome_ns.namespace("admin_panel")
AdminPanel = admin_panel_ns.class_("AdminPanel", cg.Component)


def _cls(ns, name):
    return cg.esphome_ns.namespace(ns).class_(name)


CONF_WEB_ADMIN_ID = "web_admin_id"
CONF_ACCESS_LOG_ID = "access_log_id"
CONF_DOOR_LOCK_ID = "door_lock_id"
CONF_ACCESS_DB_ID = "access_db_id"
CONF_ACCESS_SITE_ID = "access_site_id"
CONF_ACCESS_SYSLOG_ID = "access_syslog_id"
CONF_PUSH_TOKEN_TEXT_ID = "push_token_text_id"
CONF_SYSLOG_SERVER_TEXT_ID = "syslog_server_text_id"
CONF_SAFE_MODE_BUTTON_ID = "safe_mode_button_id"
CONF_FACTORY_RESET_BUTTON_ID = "factory_reset_button_id"
CONF_DOOR_OUTPUT_LABEL = "door_output_label"
CONF_NTP_SERVER = "ntp_server"

CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(AdminPanel),
            cv.GenerateID(CONF_WEB_ADMIN_ID): cv.use_id(_cls("web_admin", "WebAdmin")),
            cv.Required(CONF_ACCESS_LOG_ID): cv.use_id(_cls("access_log", "AccessLog")),
            cv.Required(CONF_DOOR_LOCK_ID): cv.use_id(_cls("door_lock", "DoorLock")),
            cv.Required(CONF_ACCESS_DB_ID): cv.use_id(_cls("access_db", "AccessDb")),
            cv.Required(CONF_ACCESS_SITE_ID): cv.use_id(
                _cls("access_site", "AccessSite")
            ),
            cv.Required(CONF_ACCESS_SYSLOG_ID): cv.use_id(
                _cls("access_syslog", "AccessSyslog")
            ),
            cv.Optional(CONF_PUSH_TOKEN_TEXT_ID): cv.use_id(text.Text),
            cv.Optional(CONF_SYSLOG_SERVER_TEXT_ID): cv.use_id(text.Text),
            cv.Optional(CONF_SAFE_MODE_BUTTON_ID): cv.use_id(button.Button),
            cv.Optional(CONF_FACTORY_RESET_BUTTON_ID): cv.use_id(button.Button),
            # Shown on the door page, e.g. "relay 1 (GPIO38)".
            cv.Optional(CONF_DOOR_OUTPUT_LABEL, default=""): cv.string,
            # Used until one is set from the panel.
            cv.Optional(CONF_NTP_SERVER, default="pool.ntp.org"): cv.All(
                cv.string, cv.Length(max=63)
            ),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on_esp32,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_web_admin(await cg.get_variable(config[CONF_WEB_ADMIN_ID])))
    cg.add(var.set_access_log(await cg.get_variable(config[CONF_ACCESS_LOG_ID])))
    cg.add(var.set_door(await cg.get_variable(config[CONF_DOOR_LOCK_ID])))
    cg.add(var.set_access_db(await cg.get_variable(config[CONF_ACCESS_DB_ID])))
    cg.add(var.set_site(await cg.get_variable(config[CONF_ACCESS_SITE_ID])))
    cg.add(var.set_syslog(await cg.get_variable(config[CONF_ACCESS_SYSLOG_ID])))
    if CONF_PUSH_TOKEN_TEXT_ID in config:
        cg.add(
            var.set_push_token_text(
                await cg.get_variable(config[CONF_PUSH_TOKEN_TEXT_ID])
            )
        )
    if CONF_SYSLOG_SERVER_TEXT_ID in config:
        cg.add(
            var.set_syslog_server_text(
                await cg.get_variable(config[CONF_SYSLOG_SERVER_TEXT_ID])
            )
        )
    if CONF_SAFE_MODE_BUTTON_ID in config:
        cg.add(
            var.set_safe_mode_button(
                await cg.get_variable(config[CONF_SAFE_MODE_BUTTON_ID])
            )
        )
    if CONF_FACTORY_RESET_BUTTON_ID in config:
        cg.add(
            var.set_factory_reset_button(
                await cg.get_variable(config[CONF_FACTORY_RESET_BUTTON_ID])
            )
        )
    cg.add(var.set_door_output_label(config[CONF_DOOR_OUTPUT_LABEL]))
    cg.add(var.set_default_ntp(config[CONF_NTP_SERVER]))
