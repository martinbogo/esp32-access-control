#include "runtime_gpio.h"

#include "esphome/core/log.h"

#include <driver/gpio.h>
#include <esp_idf_version.h>
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 2, 0)
#include <esp_private/esp_gpio_reserve.h>
#endif

#include <algorithm>
#include <cinttypes>

namespace esphome {
namespace runtime_gpio {

static const char *const TAG = "runtime_gpio";

// Every runtime_gpio output, so each can see the others' pins.
static std::vector<RuntimeGpioOutput *> &registry() {
  static std::vector<RuntimeGpioOutput *> outputs;
  return outputs;
}
static const PinUse *used_pins = nullptr;  // NOLINT
static size_t used_count = 0;              // NOLINT
// Pins these outputs left behind, still driven to off; free to choose again.
static std::vector<uint8_t> released_pins;  // NOLINT

static std::string pin_name(uint8_t pin) { return "GPIO" + std::to_string(pin); }

RuntimeGpioOutput::RuntimeGpioOutput() { registry().push_back(this); }

void RuntimeGpioOutput::set_used_pins(const PinUse *used, size_t count) {
  used_pins = used;
  used_count = count;
}

RuntimeGpioOutput *RuntimeGpioOutput::find(const output::BinaryOutput *out) {
  for (auto *o : registry()) {
    if (static_cast<const output::BinaryOutput *>(o) == out) {
      return o;
    }
  }
  return nullptr;
}

std::string RuntimeGpioOutput::label() const {
  if (this->select_ != nullptr) {
    return std::string(this->select_->get_name().c_str());
  }
  return pin_name(this->pin_) + " output";
}

uint8_t RuntimeGpioOutput::planned_pin_() {
  if (!this->loaded_) {
    this->loaded_ = true;
    this->pin_ = this->default_pin_;
    this->pref_ =
        global_preferences->make_preference<uint8_t>(fnv1_hash(std::string("runtime_gpio_") + this->pref_key_));
    uint8_t saved = 0;
    if (this->pref_.load(&saved) &&
        std::find(this->allowed_.begin(), this->allowed_.end(), saved) != this->allowed_.end()) {
      this->pin_ = saved;
    }
  }
  return this->pin_;
}

std::string RuntimeGpioOutput::refusal(uint8_t pin) const { return this->refusal_(pin, true); }

std::string RuntimeGpioOutput::refusal_(uint8_t pin, bool live) const {
  const char *owner = nullptr;
  switch (check_pin(pin, this->allowed_.data(), this->allowed_.size(), used_pins, used_count, &owner)) {
    case Refusal::NOT_ALLOWED:
      return pin_name(pin) + " isn't one of the allowed pins.";
    case Refusal::IN_USE:
      return pin_name(pin) + " is used by " + owner + ".";
    case Refusal::NONE:
      break;
  }
  for (auto *o : registry()) {
    if (o != this && (o->loaded_ ? o->pin_ : o->default_pin_) == pin) {
      return pin_name(pin) + " is used by " + o->label() + ".";
    }
  }
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 2, 0)
  if (esp_gpio_is_reserved(BIT64(pin))) {
    return pin_name(pin) + " is reserved (flash or PSRAM).";
  }
#endif
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 4, 0)
  // A pin set up as an output by code outside the YAML (a lambda, a library).
  // Inputs can't be told apart from unused pins this way.
  const bool ours =
      pin == this->pin_ || std::find(released_pins.begin(), released_pins.end(), pin) != released_pins.end();
  gpio_io_config_t io{};
  if (live && !ours && gpio_get_io_config(static_cast<gpio_num_t>(pin), &io) == ESP_OK && io.oe) {
    return pin_name(pin) + " is already driven by other code.";
  }
#endif
  return "";
}

void RuntimeGpioOutput::setup() {
  // Load every output's saved pin first, so the checks below see them.
  for (auto *o : registry()) {
    o->planned_pin_();
  }
  if (this->pin_ != this->default_pin_) {
    const std::string why = this->refusal_(this->pin_, false);
    if (!why.empty()) {
      ESP_LOGE(TAG, "%s: saved pin refused (%s) Using %s.", this->label().c_str(), why.c_str(),
               pin_name(this->default_pin_).c_str());
      this->status_set_warning();
      this->pin_ = this->default_pin_;
    }
  }
  this->attach_(this->pin_);
  this->publish_pin_();
}

void RuntimeGpioOutput::dump_config() {
  ESP_LOGCONFIG(TAG, "Runtime GPIO output '%s':", this->label().c_str());
  ESP_LOGCONFIG(TAG, "  Pin: GPIO%u (default GPIO%u)%s", this->pin_, this->default_pin_,
                this->pin_inverted_ ? ", inverted" : "");
  std::string allowed;
  for (uint8_t p : this->allowed_) {
    allowed += (allowed.empty() ? "" : ", ") + pin_name(p);
  }
  ESP_LOGCONFIG(TAG, "  Allowed: %s", allowed.c_str());
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 4, 0)
  ESP_LOGCONFIG(TAG, "  Refuses: pins in the config, reserved pins, pins other code drives");
#else
  ESP_LOGCONFIG(TAG, "  Refuses: pins in the config, reserved pins");
#endif
  LOG_BINARY_OUTPUT(this);
}

// Sets up `pin` with the current state, then drives the previous pin to off.
// The previous pin stays an output, off, until a restart, so a relay on it
// can't float on.
void RuntimeGpioOutput::attach_(uint8_t pin) {
  auto *gpio = new esp32::ESP32InternalGPIOPin();  // NOLINT(cppcoreguidelines-owning-memory)
  gpio->set_pin(static_cast<gpio_num_t>(pin));
  gpio->set_inverted(this->pin_inverted_);
  gpio->set_flags(gpio::FLAG_OUTPUT);
  gpio->setup();
  gpio->digital_write(this->state_);
  esp32::ESP32InternalGPIOPin *old = this->gpio_;
  const uint8_t old_pin = this->pin_;
  this->gpio_ = gpio;
  this->pin_ = pin;
  if (old != nullptr && old_pin != pin) {
    old->digital_write(false);
    released_pins.push_back(old_pin);
    delete old;  // NOLINT(cppcoreguidelines-owning-memory)
  }
  released_pins.erase(std::remove(released_pins.begin(), released_pins.end(), pin), released_pins.end());
}

std::string RuntimeGpioOutput::set_pin(uint8_t pin, const std::string &who) {
  if (pin == this->pin_) {
    return "";
  }
  const std::string why = this->refusal_(pin, true);
  if (!why.empty()) {
    ESP_LOGW(TAG, "%s: %s", this->label().c_str(), why.c_str());
    this->publish_pin_();  // put the select back
    return why;
  }
  this->pref_.save(&pin);
  global_preferences->sync();
  this->attach_(pin);
  this->status_clear_warning();
  ESP_LOGI(TAG, "%s: now %s%s%s", this->label().c_str(), pin_name(pin).c_str(), who.empty() ? "" : ", by ",
           who.c_str());
  this->publish_pin_();
  this->change_callbacks_.call(pin, who);
  return "";
}

void RuntimeGpioOutput::write_state(bool state) {
  this->state_ = state;
  if (this->gpio_ != nullptr) {
    this->gpio_->digital_write(state);
  }
}

void RuntimeGpioOutput::publish_pin_() {
  if (this->select_ == nullptr) {
    return;
  }
  auto it = std::find(this->allowed_.begin(), this->allowed_.end(), this->pin_);
  if (it != this->allowed_.end()) {
    this->select_->publish_state(static_cast<size_t>(it - this->allowed_.begin()));
  }
}

void RuntimeGpioPinSelect::control(size_t index) {
  const auto &allowed = this->parent_->allowed_pins();
  if (index < allowed.size()) {
    this->parent_->set_pin(allowed[index], "");
  }
}

}  // namespace runtime_gpio
}  // namespace esphome
