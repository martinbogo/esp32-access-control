"""Event log, reader registry and learn mode.

Keeps the last 500 events in PSRAM and the last 250 to 500 in flash, on the
access database's LittleFS partition, and sends each to syslog. Reader
packages register themselves (port, name, type, polarity, beep);
access-grant.yaml reports every tag and its result. Learn mode reports the
next card read in detail. The admin panel reads all three.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

CODEOWNERS = ["@romkey"]
DEPENDENCIES = ["access_db"]

CONF_ACCESS_DB_ID = "access_db_id"
CONF_SYSLOG_ID = "syslog_id"

access_log_ns = cg.esphome_ns.namespace("access_log")
AccessLog = access_log_ns.class_("AccessLog", cg.Component)
access_db_ns = cg.esphome_ns.namespace("access_db")
AccessDb = access_db_ns.class_("AccessDb")
access_syslog_ns = cg.esphome_ns.namespace("access_syslog")
AccessSyslog = access_syslog_ns.class_("AccessSyslog")

CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(AccessLog),
            cv.Required(CONF_ACCESS_DB_ID): cv.use_id(AccessDb),
            cv.Optional(CONF_SYSLOG_ID): cv.use_id(AccessSyslog),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on_esp32,
)


async def to_code(config):
    cg.add_define("USE_ACCESS_LOG")
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_access_db(await cg.get_variable(config[CONF_ACCESS_DB_ID])))
    if CONF_SYSLOG_ID in config:
        cg.add_define("USE_ACCESS_SYSLOG")
        cg.add(var.set_syslog(await cg.get_variable(config[CONF_SYSLOG_ID])))
