#pragma once

#include "esphome/core/component.h"

#include <string>

namespace esphome {
namespace device_key {

// The device's own API encryption key. On first boot (or after a factory
// reset, or if a client clears the key) it makes a random 32-byte key with
// the hardware RNG and saves it as the API key, so nobody on the network can
// set one first. OTA uploads then need the same key. The key is shown to the
// logged-in admin (web_admin) for entering in Home Assistant and for
// `esphome upload --prompt-ota-key`; it is never logged.
class DeviceKey : public Component {
 public:
  void setup() override;
  void dump_config() override;
  // After the API server, which loads any saved key in its setup().
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI - 1.0f; }

  // The key in base64, as Home Assistant and ESPHome expect it; empty if the
  // device has none.
  std::string key_base64() const;

 protected:
  void ensure_key_();
};

}  // namespace device_key
}  // namespace esphome
