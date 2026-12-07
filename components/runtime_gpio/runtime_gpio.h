#pragma once

#include "runtime_gpio_rules.h"

#include "esphome/components/esp32/gpio.h"
#include "esphome/components/output/binary_output.h"
#include "esphome/components/select/select.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"

#include <functional>
#include <string>
#include <vector>

namespace esphome {
namespace runtime_gpio {

class RuntimeGpioOutput;

// The select entity for the pin: options are "GPIO<n>" for each allowed pin.
class RuntimeGpioPinSelect : public select::Select, public Parented<RuntimeGpioOutput> {
 protected:
  void control(size_t index) override;
};

// A binary output on a pin chosen at run time. The pin is kept in flash; the
// YAML pin is the default. Changing it sets up the new pin with the current
// state and drives the old one to off, where it stays until a restart.
class RuntimeGpioOutput : public output::BinaryOutput, public Component {
 public:
  RuntimeGpioOutput();
  void set_default_pin(uint8_t pin) { this->default_pin_ = pin; }
  void set_pin_inverted(bool inverted) { this->pin_inverted_ = inverted; }
  void set_allowed_pins(std::vector<uint8_t> pins) { this->allowed_ = std::move(pins); }
  void set_pref_key(const char *key) { this->pref_key_ = key; }
  void set_select(RuntimeGpioPinSelect *s) { this->select_ = s; }
  // Pins the YAML uses elsewhere, generated at build time. Set once.
  static void set_used_pins(const PinUse *used, size_t count);

  // Before door_lock and other HARDWARE components that drive the output.
  float get_setup_priority() const override { return setup_priority::HARDWARE + 1.0f; }
  void setup() override;
  void dump_config() override;

  uint8_t pin() const { return this->pin_; }
  const std::vector<uint8_t> &allowed_pins() const { return this->allowed_; }
  std::string label() const;  // the select's name, else "GPIO<n> output"
  // Any thread. Empty if `pin` may be chosen now, else why not.
  std::string refusal(uint8_t pin) const;
  // Main loop. Checks, saves and moves the output to `pin`. Returns an empty
  // string on success, else why it was refused. who: for the log.
  std::string set_pin(uint8_t pin, const std::string &who);
  // Called on the main loop after the pin changes: new pin, who.
  void add_on_pin_change_callback(std::function<void(uint8_t, const std::string &)> &&cb) {
    this->change_callbacks_.add(std::move(cb));
  }

  // The runtime_gpio output behind a BinaryOutput pointer, or nullptr.
  static RuntimeGpioOutput *find(const output::BinaryOutput *out);

 protected:
  void write_state(bool state) override;
  uint8_t planned_pin_();  // the pin it will use, loading the saved one once
  // live: also refuse a pin that other code drives as an output (not at boot,
  // when the rest of the firmware hasn't set up its pins yet).
  std::string refusal_(uint8_t pin, bool live) const;
  void attach_(uint8_t pin);
  void publish_pin_();

  uint8_t default_pin_{0};
  bool pin_inverted_{false};
  std::vector<uint8_t> allowed_;
  const char *pref_key_{""};
  RuntimeGpioPinSelect *select_{nullptr};

  ESPPreferenceObject pref_;
  bool loaded_{false};
  uint8_t pin_{0};
  esp32::ESP32InternalGPIOPin *gpio_{nullptr};
  bool state_{false};
  CallbackManager<void(uint8_t, const std::string &)> change_callbacks_;
};

}  // namespace runtime_gpio
}  // namespace esphome
