"""The `runtime_gpio` output platform; see __init__.py."""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import pins
from esphome.components import output, select
from esphome.const import CONF_ID, CONF_INVERTED, CONF_NUMBER, CONF_PIN
from esphome.core import CORE
from esphome.cpp_generator import RawStatement
from esphome.helpers import cpp_string_escape

from . import RuntimeGpioOutput, RuntimeGpioPinSelect

AUTO_LOAD = ["select"]

CONF_ALLOWED_PINS = "allowed_pins"
CONF_PIN_SELECT = "pin_select"

# Pins that are never a safe choice on the ESP32-S3: USB D-/D+, and the flash
# pins. PSRAM pins are refused on the board, where it is known which are used.
NEVER_ALLOWED = {19, 20, *range(22, 33)}
_USED_TABLE_DONE = "runtime_gpio_used_table"


def pin_number(value):
    """GPIO<n> or <n>, as a number; no pin schema, so no pin-use entry."""
    if isinstance(value, str) and value.upper().startswith("GPIO"):
        value = value[4:]
    number = cv.int_range(min=0, max=48)(value)
    if number in NEVER_ALLOWED:
        raise cv.Invalid(f"GPIO{number} can't be used (USB or flash)")
    return number


def _default_is_allowed(config):
    default = config[CONF_PIN][CONF_NUMBER]
    if default not in config[CONF_ALLOWED_PINS]:
        config[CONF_ALLOWED_PINS] = [default, *config[CONF_ALLOWED_PINS]]
    return config


CONFIG_SCHEMA = cv.All(
    output.BINARY_OUTPUT_SCHEMA.extend(
        {
            cv.Required(CONF_ID): cv.declare_id(RuntimeGpioOutput),
            # The default, until one is chosen. Its `inverted` applies to
            # every pin.
            cv.Required(CONF_PIN): pins.internal_gpio_output_pin_schema,
            cv.Optional(CONF_ALLOWED_PINS, default=[]): cv.All(
                cv.ensure_list(pin_number), cv.Length(max=16)
            ),
            cv.Optional(CONF_PIN_SELECT): select.select_schema(
                RuntimeGpioPinSelect, entity_category="config"
            ),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    _default_is_allowed,
    cv.only_on_esp32,
)


def _owner(path):
    """Name the config entry at `path`, e.g. "binary_sensor Door Contact"."""
    node = CORE.config
    best = None
    for key in path:
        try:
            node = node[key]
        except (KeyError, IndexError, TypeError):
            break
        if isinstance(node, dict):
            name = node.get("name")
            ident = node.get(CONF_ID)
            if name or ident:
                best = str(name) if name else str(ident.id)
    domain = str(path[0]) if path else "?"
    return (f"{domain} {best}" if best else domain)[:47]


def _runtime_paths():
    """Config paths of the runtime_gpio outputs, which manage their own pins."""
    return [
        ["output", i]
        for i, conf in enumerate(CORE.config.get("output", []))
        if conf.get("platform") == "runtime_gpio"
    ]


def _emit_used_table():
    """Once per build: a table of the pins the rest of the config uses."""
    if CORE.data.get(_USED_TABLE_DONE):
        return
    CORE.data[_USED_TABLE_DONE] = True
    own = _runtime_paths()
    rows = {}
    for (key, _, number), uses in pins.PIN_SCHEMA_REGISTRY.pins_used.items():
        if key != CORE.target_platform:
            continue  # a pin on an I/O expander, not the chip
        for path, _, _ in uses:
            path = list(path)
            if any(path[: len(p)] == p for p in own):
                continue
            rows.setdefault(number, _owner(path))
    body = ", ".join(
        f"{{{n}, {cpp_string_escape(owner)}}}" for n, owner in sorted(rows.items())
    )
    cg.add_global(
        RawStatement(
            "static const esphome::runtime_gpio::PinUse RUNTIME_GPIO_USED[] = "
            f"{{{body or '{0, nullptr}'}}};"
        )
    )
    cg.add(
        RawStatement(
            "esphome::runtime_gpio::RuntimeGpioOutput::set_used_pins("
            f"RUNTIME_GPIO_USED, {len(rows)});"
        )
    )


async def to_code(config):
    cg.add_define("USE_RUNTIME_GPIO")
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await output.register_output(var, config)
    cg.add(var.set_default_pin(config[CONF_PIN][CONF_NUMBER]))
    cg.add(var.set_pin_inverted(config[CONF_PIN][CONF_INVERTED]))
    cg.add(var.set_allowed_pins(config[CONF_ALLOWED_PINS]))
    cg.add(var.set_pref_key(str(config[CONF_ID].id)))
    if CONF_PIN_SELECT in config:
        sel = await select.new_select(
            config[CONF_PIN_SELECT],
            options=[f"GPIO{n}" for n in config[CONF_ALLOWED_PINS]],
        )
        cg.add(sel.set_parent(var))
        cg.add(var.set_select(sel))
    _emit_used_table()
