"""A GPIO output whose pin can be changed on the running board.

The `runtime_gpio` output platform drives one pin like ESPHome's `gpio`
output, but the pin is chosen at run time from a list allowed in YAML, with a
select entity in ESPHome's web UI, Home Assistant and the admin panel. The
YAML pin is the default. A pin already used elsewhere in the config, reserved
by the chip (flash, PSRAM) or set up by other code is refused.
"""

import esphome.codegen as cg
from esphome.components import output, select

CODEOWNERS = ["@romkey"]
AUTO_LOAD = ["select"]

runtime_gpio_ns = cg.esphome_ns.namespace("runtime_gpio")
RuntimeGpioOutput = runtime_gpio_ns.class_(
    "RuntimeGpioOutput", output.BinaryOutput, cg.Component
)
RuntimeGpioPinSelect = runtime_gpio_ns.class_("RuntimeGpioPinSelect", select.Select)
