"""Door lock: drives a strike, maglock or relay; the `door_lock` lock platform."""

import esphome.codegen as cg
from esphome.components import lock

CODEOWNERS = ["@romkey"]
AUTO_LOAD = ["lock"]

door_lock_ns = cg.esphome_ns.namespace("door_lock")
DoorLock = door_lock_ns.class_("DoorLock", lock.Lock, cg.Component)
