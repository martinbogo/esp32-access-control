#pragma once

#include "esphome/core/component.h"

#include <cstdint>

namespace esphome {
namespace setup_window {

// A time after power-up when the device can be set up: the Wi-Fi fallback
// hotspot (and its captive portal) may start, and web_admin accepts the
// default login.
//
// - A device with no Wi-Fi network (never set up) stays open, so it can't be
//   stranded unreachable.
// - A device with a network gets `timeout` after boot, or after it first
//   joins a network during this boot, whichever is later. When the window
//   closes the fallback hotspot is turned off for the rest of the run, so
//   knocking the device off Wi-Fi no longer offers a portal that could point
//   it at another network. A restart opens the window again.
class SetupWindow : public Component {
 public:
  void set_timeout(uint32_t ms) { this->timeout_ms_ = ms; }

  void setup() override;
  void loop() override;
  void dump_config() override;
  // After Wi-Fi, which loads networks saved by the portal or Improv.
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  bool is_open() const { return !this->closed_; }

 protected:
  void close_();

  uint32_t timeout_ms_{15 * 60 * 1000};
  uint32_t deadline_ms_{0};
  bool has_network_{false};
  bool closed_{false};
};

extern SetupWindow *global_setup_window;  // NOLINT

}  // namespace setup_window
}  // namespace esphome
