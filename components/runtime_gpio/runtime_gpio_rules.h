#pragma once

// Pin choice rules with no ESPHome dependencies, so
// tests/test_runtime_gpio_rules.py can compile them on the host.

#include <cstddef>
#include <cstdint>

namespace esphome {
namespace runtime_gpio {

// A pin the YAML config uses, from ESPHome's pin registry at build time.
struct PinUse {
  uint8_t pin;
  const char *owner;  // e.g. "binary_sensor Door Contact"
};

enum class Refusal : uint8_t {
  NONE = 0,
  NOT_ALLOWED,  // not in this output's allowed_pins
  IN_USE,       // the config uses it elsewhere; *owner says where
};

// Whether `pin` may be chosen: it must be in `allowed` and not in `used`.
// Run-time checks (reserved pins, pins set up by other code, other
// runtime_gpio outputs) are made by the caller.
inline Refusal check_pin(uint8_t pin, const uint8_t *allowed, size_t allowed_count, const PinUse *used,
                         size_t used_count, const char **owner) {
  bool ok = false;
  for (size_t i = 0; i < allowed_count; i++) {
    if (allowed[i] == pin) {
      ok = true;
      break;
    }
  }
  if (!ok) {
    return Refusal::NOT_ALLOWED;
  }
  for (size_t i = 0; i < used_count; i++) {
    if (used[i].pin == pin) {
      if (owner != nullptr) {
        *owner = used[i].owner;
      }
      return Refusal::IN_USE;
    }
  }
  return Refusal::NONE;
}

}  // namespace runtime_gpio
}  // namespace esphome
